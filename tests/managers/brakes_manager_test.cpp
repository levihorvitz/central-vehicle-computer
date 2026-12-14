#include <chrono>
#include <cstddef>
#include <optional>

#include <gtest/gtest.h>

#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/can_rx_queue.hpp"
#include "comm/e2e_sender.hpp"
#include "comm/message_codec.hpp"
#include "fakes/fake_clock.hpp"
#include "faults/fault_severity.hpp"
#include "managers/brakes_manager.hpp"
#include "shared_buffer/brake_unit_status.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"
#include "support/allocation_counter.hpp"
#include "support/fault_severities.hpp"

using namespace std::chrono_literals;
using cvc::comm::CCanRxDispatcher;
using cvc::comm::CE2eSender;
using cvc::comm::EEncodeResult;
using cvc::comm::SBrakeStatus;
using cvc::comm::SReceivedFrame;
using cvc::comm::TCanRxQueue;
using cvc::faults::EFaultSeverity;
using cvc::managers::CBrakesManager;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::EBrakePedal;
using cvc::shared_buffer::SBrakeUnitStatus;
using cvc::shared_buffer::SUnitFaults;
using cvc::test::allocationCount;
using cvc::test::CFakeClock;

namespace {

class CBrakesManagerTest : public ::testing::Test {
protected:
    void SetUp() override { ASSERT_TRUE(manager_.init()); }

    // Puts a BRAKE_STATUS frame, as the brake unit sends it, in the receive queue.
    void deliverBrakeStatus(bool pedalPressed, bool absFault = false,
                            cvc::comm::EBrakeBitStatus bitStatus = cvc::comm::EBrakeBitStatus::kPassed,
                            std::optional<float> pressureBar = std::nullopt) {
        SBrakeStatus message;
        message.brakePedalPressed = pedalPressed;
        message.absFault = absFault;
        message.brakeBitStatus = bitStatus;
        message.brakePressureBar = pressureBar.value_or(pedalPressed ? 40.0F : 0.0F);
        message.vehicleSpeedKmh = vehicleSpeedKmh_;
        SReceivedFrame received;
        received.frame.id = SBrakeStatus::kId;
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

    CFakeClock clock_;
    TCanRxQueue rxQueue_;
    CCanRxDispatcher dispatcher_{rxQueue_};
    CStatusEntry<SBrakeUnitStatus> status_;
    CStatusEntry<SUnitFaults> faults_;
    cvc::shared_buffer::TClearFaultsRequests clearRequests_;
    CBrakesManager manager_{clock_, dispatcher_, status_.writer(), faults_.writer(), clearRequests_.reader()};
    const bool severitiesSet_ = manager_.setFaultSeverities(
        cvc::test::unitSeverities(cvc::faults::EFaultSeverity::kCritical, cvc::faults::EFaultSeverity::kCritical,
                                  {cvc::faults::EFaultSeverity::kDegraded, cvc::faults::EFaultSeverity::kWarning}));
    CE2eSender sender_{SBrakeStatus::kId};
    float vehicleSpeedKmh_ = 0.0F;  // Sent in every BRAKE_STATUS.
};

}  // namespace

// SW_BRK_001
TEST_F(CBrakesManagerTest, PublishesPedalPressed) {
    deliverBrakeStatus(true);

    runCycle();

    ASSERT_TRUE(status_.reader().hasValue());
    EXPECT_EQ(status_.reader().value().pedal, EBrakePedal::kPressed);
    EXPECT_FALSE(status_.reader().value().unitSilent);
}

// SW_BRK_001
TEST_F(CBrakesManagerTest, PublishesPedalReleased) {
    deliverBrakeStatus(true);
    runCycle();
    deliverBrakeStatus(false);

    runCycle();

    EXPECT_EQ(status_.reader().value().pedal, EBrakePedal::kReleased);
}

// SW_BRK_001
TEST_F(CBrakesManagerTest, PublishesTheLastMessageOfTheCycle) {
    deliverBrakeStatus(false);
    deliverBrakeStatus(true);

    runCycle();

    EXPECT_EQ(status_.reader().value().pedal, EBrakePedal::kPressed);
}

// SW_BRK_007
TEST_F(CBrakesManagerTest, PublishesTheVehicleSpeed) {
    vehicleSpeedKmh_ = 87.5F;
    deliverBrakeStatus(false);

    runCycle();

    ASSERT_TRUE(status_.reader().value().vehicleSpeedKmh.has_value());
    EXPECT_FLOAT_EQ(*status_.reader().value().vehicleSpeedKmh, 87.5F);
}

// SW_BRK_007
TEST_F(CBrakesManagerTest, TheSpeedIsUnknownWhenTheUnitIsSilent) {
    deliverBrakeStatus(false);
    runCycle();

    clock_.advance(70ms);
    runCycle();

    EXPECT_FALSE(status_.reader().value().vehicleSpeedKmh.has_value());
}

// SW_BRK_001
TEST_F(CBrakesManagerTest, PedalIsUnknownBeforeTheFirstMessage) {
    runCycle();

    ASSERT_TRUE(status_.reader().hasValue());
    EXPECT_EQ(status_.reader().value().pedal, EBrakePedal::kUnknown);
    EXPECT_FALSE(status_.reader().value().unitSilent);
}

// SW_BRK_001
TEST_F(CBrakesManagerTest, PedalIsUnknownWhenTheUnitIsSilent) {
    deliverBrakeStatus(true);
    runCycle();

    clock_.advance(70ms);
    runCycle();

    EXPECT_EQ(status_.reader().value().pedal, EBrakePedal::kUnknown);
    EXPECT_TRUE(status_.reader().value().unitSilent);
}

// SW_BRK_001
TEST_F(CBrakesManagerTest, PedalIsKnownAgainWhenTheUnitReportsAgain) {
    clock_.advance(1s);  // Start-up time: nothing received since init (SW_MGR_005).
    runCycle();
    ASSERT_TRUE(status_.reader().value().unitSilent);

    deliverBrakeStatus(false);
    runCycle();

    EXPECT_EQ(status_.reader().value().pedal, EBrakePedal::kReleased);
    EXPECT_FALSE(status_.reader().value().unitSilent);
}

// SW_BRK_001
TEST_F(CBrakesManagerTest, PublishesInEveryCycle) {
    runCycle();
    deliverBrakeStatus(true);
    runCycle();
    runCycle();

    EXPECT_EQ(status_.reader().publishCount(), 3U);
}

// SW_BRK_001
TEST_F(CBrakesManagerTest, InitAgainForgetsThePedal) {
    deliverBrakeStatus(true);
    runCycle();

    ASSERT_TRUE(manager_.init());
    runCycle();

    EXPECT_EQ(status_.reader().value().pedal, EBrakePedal::kUnknown);
}

// SW_BRK_002
TEST_F(CBrakesManagerTest, DoesNotAllocateWhileRunningACycle) {
    deliverBrakeStatus(true);
    dispatcher_.step();

    const std::size_t before = allocationCount();
    manager_.step();
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
    EXPECT_EQ(status_.reader().value().pedal, EBrakePedal::kPressed);
}

// SW_BRK_003
TEST_F(CBrakesManagerTest, ASilentBrakeUnitIsACriticalFault) {
    clock_.advance(1s);  // Start-up time: nothing received since init (SW_MGR_005).
    runCycle();
    clock_.advance(60ms);
    runCycle();

    EXPECT_TRUE(faults_.reader().value().silenceFaultActive);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kCritical);
}

// SW_BRK_004
TEST_F(CBrakesManagerTest, AnAbsFaultIsADegradedFault) {
    for (int cycle = 0; cycle < 4; ++cycle) {  // 0, 20, 40 and 60 ms.
        if (cycle > 0) {
            clock_.advance(20ms);
        }
        deliverBrakeStatus(false, true);
        runCycle();
    }

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CBrakesManager::kAbsFault);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kDegraded);
}

// SW_BRK_005
TEST_F(CBrakesManagerTest, AFailedPowerOnBitIsACriticalFault) {
    for (int cycle = 0; cycle < 4; ++cycle) {  // 0, 20, 40 and 60 ms.
        if (cycle > 0) {
            clock_.advance(20ms);
        }
        deliverBrakeStatus(false, false, cvc::comm::EBrakeBitStatus::kFailed);
        runCycle();
    }

    EXPECT_TRUE(faults_.reader().value().selfTestFaultActive);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kCritical);
}

// SW_BRK_006
TEST_F(CBrakesManagerTest, PressureWithThePedalReleasedIsAWarning) {
    for (int cycle = 0; cycle < 4; ++cycle) {
        if (cycle > 0) {
            clock_.advance(20ms);
        }
        deliverBrakeStatus(false, false, cvc::comm::EBrakeBitStatus::kPassed, 6.0F);
        runCycle();
    }

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CBrakesManager::kImplausiblePressure);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kWarning);
}

// SW_BRK_006
TEST_F(CBrakesManagerTest, NoPressureWithThePedalPressedIsAWarning) {
    for (int cycle = 0; cycle < 4; ++cycle) {
        if (cycle > 0) {
            clock_.advance(20ms);
        }
        deliverBrakeStatus(true, false, cvc::comm::EBrakeBitStatus::kPassed, 0.5F);
        runCycle();
    }

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CBrakesManager::kImplausiblePressure);
}

// SW_BRK_006
TEST_F(CBrakesManagerTest, PressureWithinTheLimitsIsNotAFault) {
    for (int cycle = 0; cycle < 4; ++cycle) {
        if (cycle > 0) {
            clock_.advance(20ms);
        }
        deliverBrakeStatus(false, false, cvc::comm::EBrakeBitStatus::kPassed, 5.0F);
        runCycle();
    }

    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);
}
