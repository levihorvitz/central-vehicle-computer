// Test-environment code: no software requirements to trace (docs/design/simulation_and_dashboard.md).

#include <cstddef>

#include <gtest/gtest.h>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/e2e_receiver.hpp"
#include "comm/e2e_sender.hpp"
#include "comm/message_codec.hpp"
#include "fakes/fake_can_bus.hpp"
#include "fakes/fake_clock.hpp"
#include "simulation/simulated_air_conditioning_unit.hpp"
#include "simulation/simulated_battery_unit.hpp"
#include "simulation/simulated_bit_listener.hpp"
#include "simulation/simulated_brakes_unit.hpp"
#include "simulation/simulated_doors_unit.hpp"
#include "simulation/simulated_self_test.hpp"

using cvc::comm::CE2eReceiver;
using cvc::comm::CE2eSender;
using cvc::comm::EBitTarget;
using cvc::comm::EBusMode;
using cvc::comm::EE2eResult;
using cvc::comm::EEncodeResult;
using cvc::comm::EOpenResult;
using cvc::comm::SAcCommand;
using cvc::comm::SAcStatus;
using cvc::comm::SBatteryStatus;
using cvc::comm::SBitRequest;
using cvc::comm::SBrakeStatus;
using cvc::comm::SCanFrame;
using cvc::comm::SDoorStatus;
using cvc::simulation::CSimulatedAirConditioningUnit;
using cvc::simulation::CSimulatedBatteryUnit;
using cvc::simulation::CSimulatedBitListener;
using cvc::simulation::CSimulatedBrakesUnit;
using cvc::simulation::CSimulatedDoorsUnit;
using cvc::simulation::CSimulatedSelfTest;
using cvc::test::CFakeCanBus;
using cvc::test::CFakeClock;

namespace {

class CSimulatedUnitsTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(bus_.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
    }

    SCanFrame bitRequest(EBitTarget target) {
        SBitRequest message;
        message.bitTarget = target;
        SCanFrame frame;
        frame.id = SBitRequest::kId;
        frame.dlc = 8U;
        EXPECT_EQ(cvc::comm::encode(message, frame.data), EEncodeResult::kOk);
        bitRequests_.protect(frame.data);
        return frame;
    }

    SCanFrame acCommand(bool allowed) {
        SAcCommand message;
        message.compressorAllowed = allowed;
        SCanFrame frame;
        frame.id = SAcCommand::kId;
        frame.dlc = 8U;
        EXPECT_EQ(cvc::comm::encode(message, frame.data), EEncodeResult::kOk);
        acCommands_.protect(frame.data);
        return frame;
    }

    template <typename TMessage>
    TMessage take() {
        SCanFrame frame;
        TMessage message;
        EXPECT_TRUE(bus_.takeTransmitted(frame));
        EXPECT_EQ(frame.id, TMessage::kId);
        cvc::comm::decode(frame.data, message);
        return message;
    }

    CFakeClock clock_;
    CFakeCanBus bus_{clock_};
    CE2eSender bitRequests_{SBitRequest::kId};
    CE2eSender acCommands_{SAcCommand::kId};
};

void runSelfTest(CSimulatedSelfTest& selfTest) {
    for (std::size_t step = 0U; step < CSimulatedSelfTest::kRunningSteps; ++step) {
        selfTest.advance();
    }
}

}  // namespace

TEST_F(CSimulatedUnitsTest, TheListenerRestartsTheSelfTestOnceWhenTheUnitIsNamed) {
    CSimulatedSelfTest selfTest;
    runSelfTest(selfTest);
    ASSERT_EQ(selfTest.status(), cvc::faults::EBitStatus::kPassed);
    CSimulatedBitListener listener(EBitTarget::kDoors);

    EXPECT_TRUE(listener.onFrame(bitRequest(EBitTarget::kDoors), selfTest));
    EXPECT_EQ(selfTest.status(), cvc::faults::EBitStatus::kRunning);

    runSelfTest(selfTest);
    EXPECT_TRUE(listener.onFrame(bitRequest(EBitTarget::kDoors), selfTest));  // Still named: no restart.
    EXPECT_EQ(selfTest.status(), cvc::faults::EBitStatus::kPassed);
}

TEST_F(CSimulatedUnitsTest, TheListenerIgnoresRequestsForOtherUnitsAndOtherFrames) {
    CSimulatedSelfTest selfTest;
    runSelfTest(selfTest);
    CSimulatedBitListener listener(EBitTarget::kDoors);

    EXPECT_TRUE(listener.onFrame(bitRequest(EBitTarget::kEngine), selfTest));
    EXPECT_FALSE(listener.onFrame(acCommand(true), selfTest));

    EXPECT_EQ(selfTest.status(), cvc::faults::EBitStatus::kPassed);
}

TEST_F(CSimulatedUnitsTest, TheBrakeUnitSendsTheSpeed) {
    CSimulatedBrakesUnit unit(bus_);
    unit.setSpeedKmh(50.0F);

    unit.step();

    const SBrakeStatus message = take<SBrakeStatus>();
    ASSERT_TRUE(message.vehicleSpeedKmh.has_value());
    EXPECT_FLOAT_EQ(*message.vehicleSpeedKmh, 50.0F);
}

TEST_F(CSimulatedUnitsTest, TheBatteryUnitSendsItsVoltageAndRunsItsSelfTestOnRequest) {
    CSimulatedBatteryUnit unit(bus_);
    for (std::size_t step = 0U; step < CSimulatedSelfTest::kRunningSteps; ++step) {
        unit.step();
        static_cast<void>(take<SBatteryStatus>());
    }
    unit.setVoltageV(11.2F);

    bus_.deliver(bitRequest(EBitTarget::kBattery));
    unit.step();

    const SBatteryStatus message = take<SBatteryStatus>();
    ASSERT_TRUE(message.batteryVoltageV.has_value());
    EXPECT_NEAR(*message.batteryVoltageV, 11.2F, 0.02F);
    EXPECT_EQ(message.batteryBitStatus, cvc::comm::EBatteryBitStatus::kRunning);
}

TEST_F(CSimulatedUnitsTest, TheDoorUnitSendsTheOpenDoors) {
    CSimulatedDoorsUnit unit(bus_);
    unit.setDoorOpen(1U, true);
    unit.setDoorOpen(3U, true);
    unit.setDoorOpen(3U, false);
    unit.setDoorOpen(7U, true);  // Not a door: ignored.

    unit.step();

    const SDoorStatus message = take<SDoorStatus>();
    EXPECT_FALSE(message.driverDoorOpen);
    EXPECT_TRUE(message.passengerDoorOpen);
    EXPECT_FALSE(message.rearLeftDoorOpen);
    EXPECT_FALSE(message.rearRightDoorOpen);
}

TEST_F(CSimulatedUnitsTest, TheCompressorRunsOnlyWhenAllowed) {
    CSimulatedAirConditioningUnit unit(bus_);
    unit.step();
    EXPECT_FALSE(take<SAcStatus>().compressorOn);  // Not allowed before a command.

    bus_.deliver(acCommand(true));
    unit.step();
    EXPECT_TRUE(take<SAcStatus>().compressorOn);

    unit.setSwitchedOn(false);
    unit.step();
    EXPECT_FALSE(take<SAcStatus>().compressorOn);
}

TEST_F(CSimulatedUnitsTest, AForcedCompressorIgnoresTheCommand) {
    CSimulatedAirConditioningUnit unit(bus_);
    unit.setCompressorForced(true);
    bus_.deliver(acCommand(false));

    unit.step();

    EXPECT_TRUE(take<SAcStatus>().compressorOn);
}

TEST_F(CSimulatedUnitsTest, TheCabinCoolsWhileTheCompressorRuns) {
    CSimulatedAirConditioningUnit unit(bus_);
    bus_.deliver(acCommand(true));
    unit.step();
    const float first = unit.cabinTempDegC();

    unit.step();

    EXPECT_LT(unit.cabinTempDegC(), first);
}
