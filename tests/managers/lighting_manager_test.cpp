#include <chrono>
#include <cstddef>

#include <gtest/gtest.h>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/can_rx_queue.hpp"
#include "comm/e2e.hpp"
#include "comm/e2e_receiver.hpp"
#include "comm/e2e_sender.hpp"
#include "comm/interface_status.hpp"
#include "comm/message_codec.hpp"
#include "fakes/fake_can_bus.hpp"
#include "fakes/fake_clock.hpp"
#include "managers/brakes_manager.hpp"
#include "managers/lighting_manager.hpp"
#include "shared_buffer/brake_unit_status.hpp"
#include "shared_buffer/status_entry.hpp"
#include "support/allocation_counter.hpp"

using namespace std::chrono_literals;
using cvc::comm::CCanRxDispatcher;
using cvc::comm::CE2eReceiver;
using cvc::comm::CE2eSender;
using cvc::comm::CInterfaceStatus;
using cvc::comm::EBusMode;
using cvc::comm::EE2eResult;
using cvc::comm::EEncodeResult;
using cvc::comm::EInterfaceStatus;
using cvc::comm::EOpenResult;
using cvc::comm::SBrakeStatus;
using cvc::comm::SCanFrame;
using cvc::comm::SLightCommand;
using cvc::comm::SReceivedFrame;
using cvc::comm::TCanRxQueue;
using cvc::managers::CBrakesManager;
using cvc::managers::CLightingManager;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::EBrakePedal;
using cvc::shared_buffer::SBrakeUnitStatus;
using cvc::test::allocationCount;
using cvc::test::CFakeCanBus;
using cvc::test::CFakeClock;

namespace {

SBrakeUnitStatus brakeUnit(EBrakePedal pedal) {
    SBrakeUnitStatus status;
    status.pedal = pedal;
    status.unitSilent = false;
    return status;
}

class CLightingManagerTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(bus_.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
        ASSERT_TRUE(manager_.init());
    }

    void runCycle() {
        dispatcher_.step();
        manager_.step();
    }

    // Takes the next LIGHT_COMMAND the manager sent; fails the test if there is none.
    SCanFrame takeCommand() {
        SCanFrame frame;
        EXPECT_TRUE(bus_.takeTransmitted(frame));
        EXPECT_EQ(frame.id, SLightCommand::kId);
        EXPECT_EQ(frame.dlc, 8U);
        return frame;
    }

    static bool requested(const SCanFrame& frame) {
        SLightCommand command;
        cvc::comm::decode(frame.data, command);
        return command.brakeLightsRequest;
    }

    CFakeClock clock_;
    CFakeCanBus bus_{clock_};
    CInterfaceStatus interfaceStatus_;
    TCanRxQueue rxQueue_;
    CCanRxDispatcher dispatcher_{rxQueue_};
    CStatusEntry<SBrakeUnitStatus> brakeUnit_;
    CLightingManager manager_{clock_, dispatcher_, brakeUnit_, bus_, interfaceStatus_};
};

}  // namespace

// SW_LGT_001
TEST_F(CLightingManagerTest, RequestsBrakeLightsOnWhenThePedalIsPressed) {
    brakeUnit_.publish(brakeUnit(EBrakePedal::kPressed));

    runCycle();

    EXPECT_TRUE(requested(takeCommand()));
}

// SW_LGT_001
TEST_F(CLightingManagerTest, RequestsBrakeLightsOffWhenThePedalIsReleased) {
    brakeUnit_.publish(brakeUnit(EBrakePedal::kReleased));

    runCycle();

    EXPECT_FALSE(requested(takeCommand()));
}

// SW_LGT_002
TEST_F(CLightingManagerTest, RequestsBrakeLightsOnWhenThePedalIsUnknown) {
    SBrakeUnitStatus silent = brakeUnit(EBrakePedal::kUnknown);
    silent.unitSilent = true;
    brakeUnit_.publish(silent);

    runCycle();

    EXPECT_TRUE(requested(takeCommand()));
}

// SW_LGT_002
TEST_F(CLightingManagerTest, RequestsBrakeLightsOnBeforeAnyBrakeStatus) {
    ASSERT_FALSE(brakeUnit_.hasValue());

    runCycle();

    EXPECT_TRUE(requested(takeCommand()));
}

// SW_LGT_003
TEST_F(CLightingManagerTest, SendsOneProtectedCommandInEveryCycle) {
    brakeUnit_.publish(brakeUnit(EBrakePedal::kReleased));
    CE2eReceiver lightingUnit(SLightCommand::kId);

    for (int cycle = 0; cycle < 20; ++cycle) {
        runCycle();
        const SCanFrame frame = takeCommand();
        EXPECT_EQ(lightingUnit.check(frame.data), EE2eResult::kOk) << "cycle " << cycle;
        SCanFrame extra;
        EXPECT_FALSE(bus_.takeTransmitted(extra)) << "cycle " << cycle;
    }
    EXPECT_EQ(manager_.failedSends(), 0U);
}

// SW_LGT_004
TEST_F(CLightingManagerTest, InterfaceLostOnSendMarksTheInterfaceLost) {
    bus_.loseInterface();

    runCycle();

    EXPECT_EQ(interfaceStatus_.get(), EInterfaceStatus::kLost);
    EXPECT_EQ(manager_.failedSends(), 1U);
}

// SW_LGT_004
TEST_F(CLightingManagerTest, CountsOtherFailedSendsWithoutMarkingTheInterfaceLost) {
    bus_.close();

    runCycle();
    runCycle();

    EXPECT_EQ(manager_.failedSends(), 2U);
    EXPECT_EQ(interfaceStatus_.get(), EInterfaceStatus::kAvailable);
}

// SW_LGT_004
TEST_F(CLightingManagerTest, InitAgainResetsTheFailedSendCount) {
    bus_.close();
    runCycle();

    ASSERT_TRUE(manager_.init());

    EXPECT_EQ(manager_.failedSends(), 0U);
}

// SW_LGT_001
TEST(CBrakeLightsChainTest, BrakeStatusReachesTheCommandInTheSameCycle) {
    CFakeClock clock;
    CFakeCanBus bus(clock);
    ASSERT_EQ(bus.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
    CInterfaceStatus interfaceStatus;
    TCanRxQueue rxQueue;
    CCanRxDispatcher dispatcher(rxQueue);
    CStatusEntry<SBrakeUnitStatus> brakeUnit;
    CBrakesManager brakes(clock, dispatcher, brakeUnit);
    CLightingManager lighting(clock, dispatcher, brakeUnit, bus, interfaceStatus);
    ASSERT_TRUE(brakes.init());
    ASSERT_TRUE(lighting.init());

    SBrakeStatus message;
    message.brakePedalPressed = true;
    message.brakePressureBar = 40.0F;
    SReceivedFrame received;
    received.frame.id = SBrakeStatus::kId;
    received.frame.dlc = 8U;
    ASSERT_EQ(cvc::comm::encode(message, received.frame.data), EEncodeResult::kOk);
    CE2eSender brakeUnitSender(SBrakeStatus::kId);
    brakeUnitSender.protect(received.frame.data);
    received.timestamp = clock.now();
    ASSERT_TRUE(rxQueue.tryPush(received));

    // One cycle, in the order main registers the tasks.
    dispatcher.step();
    brakes.step();
    lighting.step();

    SCanFrame frame;
    ASSERT_TRUE(bus.takeTransmitted(frame));
    SLightCommand command;
    cvc::comm::decode(frame.data, command);
    EXPECT_TRUE(command.brakeLightsRequest);
}

// SW_LGT_005
TEST_F(CLightingManagerTest, DoesNotAllocateWhileRunningACycle) {
    brakeUnit_.publish(brakeUnit(EBrakePedal::kPressed));
    dispatcher_.step();

    const std::size_t before = allocationCount();
    manager_.step();
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
    EXPECT_TRUE(requested(takeCommand()));
}
