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
#include "simulation/simulated_engine_unit.hpp"
#include "simulation/simulated_power_on_bit.hpp"

using cvc::comm::CE2eReceiver;
using cvc::comm::EBusMode;
using cvc::comm::EE2eResult;
using cvc::comm::EEngineState;
using cvc::comm::EOpenResult;
using cvc::comm::SCanFrame;
using cvc::comm::SEngineStatus;
using cvc::simulation::CSimulatedEngineUnit;
using cvc::test::CFakeCanBus;
using cvc::test::CFakeClock;

namespace {

class CSimulatedEngineUnitTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(bus_.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
    }

    // Takes the next frame the unit sent and decodes it; fails the test if there is none.
    SEngineStatus takeEngineStatus() {
        SCanFrame frame;
        SEngineStatus message;
        EXPECT_TRUE(bus_.takeTransmitted(frame));
        EXPECT_EQ(frame.id, SEngineStatus::kId);
        EXPECT_EQ(frame.dlc, 8U);
        EXPECT_NE(centralComputer_.check(frame.data), EE2eResult::kCorrupted);
        cvc::comm::decode(frame.data, message);
        return message;
    }

    CFakeClock clock_;
    CFakeCanBus bus_{clock_};
    CSimulatedEngineUnit unit_{bus_};
    CE2eReceiver centralComputer_{SEngineStatus::kId};
};

}  // namespace

TEST_F(CSimulatedEngineUnitTest, SendsEngineOffAtStart) {
    unit_.step();

    const SEngineStatus message = takeEngineStatus();
    EXPECT_EQ(message.engineState, EEngineState::kOff);
    EXPECT_EQ(message.engineSpeedRpm, 0.0F);
}

TEST_F(CSimulatedEngineUnitTest, SendsTheValuesSet) {
    unit_.setEngineState(EEngineState::kRunning);
    unit_.setEngineSpeedRpm(2500.0F);
    unit_.setCoolantTempDegC(95.0F);

    unit_.step();

    const SEngineStatus message = takeEngineStatus();
    EXPECT_EQ(message.engineState, EEngineState::kRunning);
    EXPECT_EQ(message.engineSpeedRpm, 2500.0F);
    EXPECT_EQ(message.coolantTempDegC, 95.0F);
}

TEST_F(CSimulatedEngineUnitTest, SendsOneProtectedFramePerStep) {
    for (int step = 0; step < 20; ++step) {
        unit_.step();
        SCanFrame frame;
        ASSERT_TRUE(bus_.takeTransmitted(frame)) << "step " << step;
        EXPECT_EQ(centralComputer_.check(frame.data), EE2eResult::kOk) << "step " << step;
        EXPECT_FALSE(bus_.takeTransmitted(frame)) << "step " << step;
    }
    EXPECT_EQ(unit_.failedSends(), 0U);
}

TEST_F(CSimulatedEngineUnitTest, SendsNothingWhileSendingIsStopped) {
    unit_.setSending(false);

    unit_.step();

    SCanFrame frame;
    EXPECT_FALSE(bus_.takeTransmitted(frame));
}

TEST_F(CSimulatedEngineUnitTest, DoesNotSendAValueOutsideTheDbcRange) {
    unit_.setEngineSpeedRpm(9000.0F);  // The DBC allows 0 to 8000 rpm.

    unit_.step();

    SCanFrame frame;
    EXPECT_FALSE(bus_.takeTransmitted(frame));
    EXPECT_EQ(unit_.failedSends(), 1U);
}

TEST_F(CSimulatedEngineUnitTest, CountsFailedSends) {
    bus_.close();

    unit_.step();

    EXPECT_EQ(unit_.failedSends(), 1U);
}

TEST_F(CSimulatedEngineUnitTest, ReportsThePowerOnBitRunningThenPassed) {
    for (std::uint32_t step = 0U; step < cvc::simulation::CSimulatedPowerOnBit::kRunningSteps - 1U; ++step) {
        unit_.step();
        EXPECT_EQ(takeEngineStatus().engineBitStatus, cvc::comm::EEngineBitStatus::kRunning) << "step " << step;
    }
    unit_.step();
    EXPECT_EQ(takeEngineStatus().engineBitStatus, cvc::comm::EEngineBitStatus::kPassed);
}

TEST_F(CSimulatedEngineUnitTest, ReportsAFailingPowerOnBitAsFailed) {
    unit_.setPowerOnBitFailing(true);
    for (std::uint32_t step = 0U; step < cvc::simulation::CSimulatedPowerOnBit::kRunningSteps; ++step) {
        unit_.step();
        static_cast<void>(takeEngineStatus());
    }

    unit_.step();

    EXPECT_EQ(takeEngineStatus().engineBitStatus, cvc::comm::EEngineBitStatus::kFailed);
}
