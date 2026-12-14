#include <chrono>
#include <cstddef>

#include <gtest/gtest.h>

#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/can_rx_queue.hpp"
#include "comm/e2e_sender.hpp"
#include "comm/message_codec.hpp"
#include "fakes/fake_clock.hpp"
#include "faults/bit_status.hpp"
#include "faults/fault_severity.hpp"
#include "managers/battery_manager.hpp"
#include "shared_buffer/battery_unit_status.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"
#include "support/allocation_counter.hpp"
#include "support/fault_severities.hpp"

using namespace std::chrono_literals;
using cvc::comm::CCanRxDispatcher;
using cvc::comm::CE2eSender;
using cvc::comm::EBatteryBitStatus;
using cvc::comm::EEncodeResult;
using cvc::comm::SBatteryStatus;
using cvc::comm::SReceivedFrame;
using cvc::comm::TCanRxQueue;
using cvc::faults::EBitStatus;
using cvc::faults::EFaultSeverity;
using cvc::managers::CBatteryManager;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::SBatteryUnitStatus;
using cvc::shared_buffer::SUnitFaults;
using cvc::test::allocationCount;
using cvc::test::CFakeClock;

namespace {

class CBatteryManagerTest : public ::testing::Test {
protected:
    void SetUp() override { ASSERT_TRUE(manager_.init()); }

    void deliver(float voltageV, EBatteryBitStatus bitStatus = EBatteryBitStatus::kPassed) {
        SBatteryStatus message;
        message.batteryVoltageV = voltageV;
        message.batteryBitStatus = bitStatus;
        SReceivedFrame received;
        received.frame.id = SBatteryStatus::kId;
        received.frame.dlc = 8U;
        ASSERT_EQ(cvc::comm::encode(message, received.frame.data), EEncodeResult::kOk);
        sender_.protect(received.frame.data);
        received.timestamp = clock_.now();
        ASSERT_TRUE(rxQueue_.tryPush(received));
    }

    void runCycle() {
        dispatcher_.step();
        manager_.step();
    }

    // Runs 4 cycles, 20 ms apart, with the voltage in each: the last one is 60 ms after the first.
    void runCyclesFor60ms(float voltageV, EBatteryBitStatus bitStatus = EBatteryBitStatus::kPassed) {
        for (int cycle = 0; cycle < 4; ++cycle) {
            if (cycle > 0) {
                clock_.advance(20ms);
            }
            deliver(voltageV, bitStatus);
            runCycle();
        }
    }

    CFakeClock clock_;
    TCanRxQueue rxQueue_;
    CCanRxDispatcher dispatcher_{rxQueue_};
    CStatusEntry<SBatteryUnitStatus> status_;
    CStatusEntry<SUnitFaults> faults_;
    cvc::shared_buffer::TClearFaultsRequests clearRequests_;
    CBatteryManager manager_{clock_, dispatcher_, status_.writer(), faults_.writer(), clearRequests_.reader()};
    const bool severitiesSet_ = manager_.setFaultSeverities(
        cvc::test::unitSeverities(cvc::faults::EFaultSeverity::kWarning, cvc::faults::EFaultSeverity::kWarning,
                                  {cvc::faults::EFaultSeverity::kWarning, cvc::faults::EFaultSeverity::kDegraded}));
    CE2eSender sender_{SBatteryStatus::kId};
};

}  // namespace

// SW_BAT_001
TEST_F(CBatteryManagerTest, PublishesTheVoltage) {
    deliver(12.6F);

    runCycle();

    ASSERT_TRUE(status_.reader().value().voltageV.has_value());
    EXPECT_NEAR(*status_.reader().value().voltageV, 12.6F, 0.01F);
    EXPECT_FALSE(status_.reader().value().unitSilent);
}

// SW_BAT_001
TEST_F(CBatteryManagerTest, TheVoltageIsUnknownBeforeTheFirstMessage) {
    runCycle();

    EXPECT_TRUE(status_.reader().hasValue());
    EXPECT_FALSE(status_.reader().value().voltageV.has_value());
}

// SW_BAT_001 SW_BAT_002
TEST_F(CBatteryManagerTest, ASilentUnitIsAWarningAndItsVoltageUnknown) {
    deliver(12.6F);
    runCycle();
    clock_.advance(70ms);
    runCycle();
    clock_.advance(60ms);
    runCycle();

    EXPECT_TRUE(status_.reader().value().unitSilent);
    EXPECT_FALSE(status_.reader().value().voltageV.has_value());
    EXPECT_TRUE(faults_.reader().value().silenceFaultActive);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kWarning);
}

// SW_BAT_003
TEST_F(CBatteryManagerTest, BelowTheLowLimitIsAWarning) {
    runCyclesFor60ms(11.7F);

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CBatteryManager::kVoltageLow);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kWarning);
}

// SW_BAT_003 SW_BAT_004
TEST_F(CBatteryManagerTest, JustInsideTheLimitsIsNotAFault) {
    runCyclesFor60ms(11.82F);  // One step of the signal (0.02 V) above the limit.
    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);

    runCyclesFor60ms(14.98F);
    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);
}

// SW_BAT_004
TEST_F(CBatteryManagerTest, AboveTheHighLimitIsADegradedFault) {
    runCyclesFor60ms(15.1F);

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CBatteryManager::kVoltageHigh);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kDegraded);
}

// SW_BAT_005
TEST_F(CBatteryManagerTest, AFailedSelfTestIsAWarning) {
    runCyclesFor60ms(12.6F, EBatteryBitStatus::kFailed);

    EXPECT_TRUE(faults_.reader().value().selfTestFaultActive);
    EXPECT_EQ(faults_.reader().value().bitStatus, EBitStatus::kFailed);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kWarning);
}

// SW_BAT_001
TEST_F(CBatteryManagerTest, InitAgainForgetsTheVoltage) {
    deliver(12.6F);
    runCycle();

    ASSERT_TRUE(manager_.init());
    runCycle();

    EXPECT_FALSE(status_.reader().value().voltageV.has_value());
}

// SW_MGR_008
TEST_F(CBatteryManagerTest, DoesNotAllocateWhileRunningACycle) {
    deliver(12.6F);

    const std::size_t before = allocationCount();
    runCycle();
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
}
