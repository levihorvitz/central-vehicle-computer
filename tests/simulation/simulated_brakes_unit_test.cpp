// Test-environment code: no software requirements to trace (docs/design/simulation_and_dashboard.md).

#include <cstdint>

#include <gtest/gtest.h>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/e2e.hpp"
#include "comm/e2e_receiver.hpp"
#include "comm/message_codec.hpp"
#include "fakes/fake_can_bus.hpp"
#include "fakes/fake_clock.hpp"
#include "simulation/simulated_brakes_unit.hpp"
#include "simulation/simulated_power_on_bit.hpp"

using cvc::comm::CE2eReceiver;
using cvc::comm::EBusMode;
using cvc::comm::EE2eResult;
using cvc::comm::EOpenResult;
using cvc::comm::SBrakeStatus;
using cvc::comm::SCanFrame;
using cvc::simulation::CSimulatedBrakesUnit;
using cvc::test::CFakeCanBus;
using cvc::test::CFakeClock;

namespace {

class CSimulatedBrakesUnitTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(bus_.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
    }

    // Takes the next frame the unit sent and decodes it; fails the test if there is none.
    SBrakeStatus takeBrakeStatus() {
        SCanFrame frame;
        SBrakeStatus message;
        EXPECT_TRUE(bus_.takeTransmitted(frame));
        EXPECT_EQ(frame.id, SBrakeStatus::kId);
        EXPECT_EQ(frame.dlc, 8U);
        EXPECT_NE(centralComputer_.check(frame.data), EE2eResult::kCorrupted);
        cvc::comm::decode(frame.data, message);
        return message;
    }

    CFakeClock clock_;
    CFakeCanBus bus_{clock_};
    CSimulatedBrakesUnit unit_{bus_};
    CE2eReceiver centralComputer_{SBrakeStatus::kId};
};

}  // namespace

TEST_F(CSimulatedBrakesUnitTest, SendsPedalReleasedAtStart) {
    unit_.step();

    const SBrakeStatus message = takeBrakeStatus();
    EXPECT_FALSE(message.brakePedalPressed);
}

TEST_F(CSimulatedBrakesUnitTest, SendsPedalPressedWithPressure) {
    unit_.setPedalPressed(true);

    unit_.step();

    const SBrakeStatus message = takeBrakeStatus();
    EXPECT_TRUE(message.brakePedalPressed);
    ASSERT_TRUE(message.brakePressureBar.has_value());
    EXPECT_GT(*message.brakePressureBar, 0.0F);
}

TEST_F(CSimulatedBrakesUnitTest, SendsOneProtectedFramePerStep) {
    for (int step = 0; step < 20; ++step) {
        unit_.step();
        SCanFrame frame;
        ASSERT_TRUE(bus_.takeTransmitted(frame)) << "step " << step;
        EXPECT_EQ(centralComputer_.check(frame.data), EE2eResult::kOk) << "step " << step;
        EXPECT_FALSE(bus_.takeTransmitted(frame)) << "step " << step;
    }
    EXPECT_EQ(unit_.failedSends(), 0U);
}

TEST_F(CSimulatedBrakesUnitTest, SendsNothingWhileSendingIsStopped) {
    unit_.setSending(false);

    unit_.step();

    SCanFrame frame;
    EXPECT_FALSE(bus_.takeTransmitted(frame));
}

TEST_F(CSimulatedBrakesUnitTest, CountsFailedSends) {
    bus_.close();

    unit_.step();

    EXPECT_EQ(unit_.failedSends(), 1U);
}

TEST_F(CSimulatedBrakesUnitTest, ReportsThePowerOnBitRunningThenPassed) {
    for (std::uint32_t step = 0U; step < cvc::simulation::CSimulatedPowerOnBit::kRunningSteps - 1U; ++step) {
        unit_.step();
        EXPECT_EQ(takeBrakeStatus().brakeBitStatus, cvc::comm::EBrakeBitStatus::kRunning) << "step " << step;
    }
    unit_.step();
    EXPECT_EQ(takeBrakeStatus().brakeBitStatus, cvc::comm::EBrakeBitStatus::kPassed);
}

TEST_F(CSimulatedBrakesUnitTest, ReportsAFailingPowerOnBitAsFailed) {
    unit_.setPowerOnBitFailing(true);
    for (std::uint32_t step = 0U; step < cvc::simulation::CSimulatedPowerOnBit::kRunningSteps; ++step) {
        unit_.step();
        static_cast<void>(takeBrakeStatus());
    }

    unit_.step();

    EXPECT_EQ(takeBrakeStatus().brakeBitStatus, cvc::comm::EBrakeBitStatus::kFailed);
}
