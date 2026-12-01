// Test-environment code: no software requirements to trace (docs/design/simulation_and_dashboard.md).

#include <gtest/gtest.h>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/e2e.hpp"
#include "comm/e2e_receiver.hpp"
#include "comm/e2e_sender.hpp"
#include "comm/message_codec.hpp"
#include "fakes/fake_can_bus.hpp"
#include "fakes/fake_clock.hpp"
#include "simulation/simulated_lighting_unit.hpp"

using cvc::comm::CE2eReceiver;
using cvc::comm::CE2eSender;
using cvc::comm::EBusMode;
using cvc::comm::EE2eResult;
using cvc::comm::EEncodeResult;
using cvc::comm::EOpenResult;
using cvc::comm::SCanFrame;
using cvc::comm::SLightCommand;
using cvc::comm::SLightStatus;
using cvc::simulation::CSimulatedLightingUnit;
using cvc::test::CFakeCanBus;
using cvc::test::CFakeClock;

namespace {

class CSimulatedLightingUnitTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(bus_.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
    }

    // A LIGHT_COMMAND as the central computer sends it.
    SCanFrame command(bool brakeLightsOn) {
        SLightCommand message;
        message.brakeLightsRequest = brakeLightsOn;
        SCanFrame frame;
        frame.id = SLightCommand::kId;
        frame.dlc = 8U;
        EXPECT_EQ(cvc::comm::encode(message, frame.data), EEncodeResult::kOk);
        centralComputer_.protect(frame.data);
        return frame;
    }

    // Takes the next LIGHT_STATUS the unit sent; fails the test if there is none.
    SLightStatus takeLightStatus() {
        SCanFrame frame;
        SLightStatus message;
        EXPECT_TRUE(bus_.takeTransmitted(frame));
        EXPECT_EQ(frame.id, SLightStatus::kId);
        EXPECT_NE(statusCheck_.check(frame.data), EE2eResult::kCorrupted);
        cvc::comm::decode(frame.data, message);
        return message;
    }

    CFakeClock clock_;
    CFakeCanBus bus_{clock_};
    CSimulatedLightingUnit unit_{bus_};
    CE2eSender centralComputer_{SLightCommand::kId};
    CE2eReceiver statusCheck_{SLightStatus::kId};
};

}  // namespace

TEST_F(CSimulatedLightingUnitTest, BrakeLightsAreOffAtStart) {
    unit_.step();

    EXPECT_FALSE(unit_.brakeLightsOn());
    EXPECT_FALSE(takeLightStatus().brakeLightsOn);
}

TEST_F(CSimulatedLightingUnitTest, FollowsTheCommand) {
    bus_.deliver(command(true));
    unit_.step();
    EXPECT_TRUE(takeLightStatus().brakeLightsOn);

    bus_.deliver(command(false));
    unit_.step();
    EXPECT_FALSE(takeLightStatus().brakeLightsOn);
}

TEST_F(CSimulatedLightingUnitTest, KeepsTheLastStateWithoutCommands) {
    bus_.deliver(command(true));
    unit_.step();
    static_cast<void>(takeLightStatus());

    unit_.step();

    EXPECT_TRUE(takeLightStatus().brakeLightsOn);
}

TEST_F(CSimulatedLightingUnitTest, IgnoresACorruptedCommand) {
    SCanFrame corrupted = command(true);
    corrupted.data[cvc::comm::kCrcByte] ^= 0xFFU;
    bus_.deliver(corrupted);

    unit_.step();

    EXPECT_FALSE(unit_.brakeLightsOn());
    EXPECT_EQ(unit_.rejectedCommands(), 1U);
}

TEST_F(CSimulatedLightingUnitTest, IgnoresOtherMessages) {
    SCanFrame other = command(true);
    other.id = 0x100U;
    bus_.deliver(other);

    unit_.step();

    EXPECT_FALSE(unit_.brakeLightsOn());
    EXPECT_EQ(unit_.rejectedCommands(), 0U);
}

TEST_F(CSimulatedLightingUnitTest, SendsOneProtectedStatusPerStep) {
    for (int step = 0; step < 20; ++step) {
        unit_.step();
        SCanFrame frame;
        ASSERT_TRUE(bus_.takeTransmitted(frame)) << "step " << step;
        EXPECT_EQ(statusCheck_.check(frame.data), EE2eResult::kOk) << "step " << step;
        EXPECT_FALSE(bus_.takeTransmitted(frame)) << "step " << step;
    }
    EXPECT_EQ(unit_.failedSends(), 0U);
}
