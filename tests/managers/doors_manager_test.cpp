#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>

#include <gtest/gtest.h>

#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/can_rx_queue.hpp"
#include "comm/e2e_sender.hpp"
#include "comm/message_codec.hpp"
#include "fakes/fake_clock.hpp"
#include "faults/fault_severity.hpp"
#include "managers/doors_manager.hpp"
#include "shared_buffer/brake_unit_status.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/door_unit_status.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"
#include "support/fault_severities.hpp"

using namespace std::chrono_literals;
using cvc::comm::CCanRxDispatcher;
using cvc::comm::CE2eSender;
using cvc::comm::EDoorBitStatus;
using cvc::comm::EEncodeResult;
using cvc::comm::SDoorStatus;
using cvc::comm::SReceivedFrame;
using cvc::comm::TCanRxQueue;
using cvc::faults::EFaultSeverity;
using cvc::managers::CDoorsManager;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::CStatusWriter;
using cvc::shared_buffer::SBrakeUnitStatus;
using cvc::shared_buffer::SDoorUnitStatus;
using cvc::shared_buffer::SUnitFaults;
using cvc::test::CFakeClock;

namespace {

class CDoorsManagerTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_TRUE(manager_.init());
        setSpeed(0.0F);
    }

    void setSpeed(std::optional<float> speedKmh) {
        SBrakeUnitStatus brakes;
        brakes.vehicleSpeedKmh = speedKmh;
        brakeUnitWriter_.publish(brakes);
    }

    void deliver(bool driverOpen, bool rearRightOpen = false, EDoorBitStatus bitStatus = EDoorBitStatus::kPassed) {
        SDoorStatus message;
        message.driverDoorOpen = driverOpen;
        message.rearRightDoorOpen = rearRightOpen;
        message.doorBitStatus = bitStatus;
        SReceivedFrame received;
        received.frame.id = SDoorStatus::kId;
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

    void runCyclesFor60ms(bool driverOpen, EDoorBitStatus bitStatus = EDoorBitStatus::kPassed) {
        for (int cycle = 0; cycle < 4; ++cycle) {
            if (cycle > 0) {
                clock_.advance(20ms);
            }
            deliver(driverOpen, false, bitStatus);
            runCycle();
        }
    }

    CFakeClock clock_;
    TCanRxQueue rxQueue_;
    CCanRxDispatcher dispatcher_{rxQueue_};
    CStatusEntry<SBrakeUnitStatus> brakeUnit_;
    CStatusWriter<SBrakeUnitStatus> brakeUnitWriter_ = brakeUnit_.writer();
    CStatusEntry<SDoorUnitStatus> status_;
    CStatusEntry<SUnitFaults> faults_;
    cvc::shared_buffer::TClearFaultsRequests clearRequests_;
    CDoorsManager manager_{clock_,           dispatcher_,      brakeUnit_.reader(),
                           status_.writer(), faults_.writer(), clearRequests_.reader()};
    const bool severitiesSet_ = manager_.setFaultSeverities(
        cvc::test::unitSeverities(cvc::faults::EFaultSeverity::kWarning, cvc::faults::EFaultSeverity::kWarning,
                                  {cvc::faults::EFaultSeverity::kWarning}));
    CE2eSender sender_{SDoorStatus::kId};
};

}  // namespace

// SW_DOR_001
TEST_F(CDoorsManagerTest, PublishesTheOpenDoors) {
    deliver(true, true);

    runCycle();

    EXPECT_EQ(status_.reader().value().openDoors, std::uint8_t{0b1001U});
}

// SW_DOR_001
TEST_F(CDoorsManagerTest, TheDoorsAreUnknownBeforeTheFirstMessage) {
    runCycle();

    EXPECT_FALSE(status_.reader().value().openDoors.has_value());
}

// SW_DOR_001 SW_DOR_002
TEST_F(CDoorsManagerTest, ASilentUnitIsAWarningAndItsDoorsUnknown) {
    deliver(false);
    runCycle();
    clock_.advance(70ms);
    runCycle();
    clock_.advance(60ms);
    runCycle();

    EXPECT_FALSE(status_.reader().value().openDoors.has_value());
    EXPECT_TRUE(faults_.reader().value().silenceFaultActive);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kWarning);
}

// SW_DOR_003
TEST_F(CDoorsManagerTest, ADoorOpenWhileMovingIsAWarning) {
    setSpeed(6.0F);

    runCyclesFor60ms(true);

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CDoorsManager::kDoorOpenWhileMoving);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kWarning);
}

// SW_DOR_003
TEST_F(CDoorsManagerTest, ADoorOpenAt5KmhIsNotAFault) {
    setSpeed(5.0F);

    runCyclesFor60ms(true);

    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);
}

// SW_DOR_003
TEST_F(CDoorsManagerTest, ClosedDoorsWhileMovingAreNotAFault) {
    setSpeed(100.0F);

    runCyclesFor60ms(false);

    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);
}

// SW_DOR_003
TEST_F(CDoorsManagerTest, AnUnknownSpeedIsNotAFault) {
    setSpeed(std::nullopt);

    runCyclesFor60ms(true);

    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);
}

// SW_DOR_004
TEST_F(CDoorsManagerTest, AFailedSelfTestIsAWarning) {
    runCyclesFor60ms(false, EDoorBitStatus::kFailed);

    EXPECT_TRUE(faults_.reader().value().selfTestFaultActive);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kWarning);
}
