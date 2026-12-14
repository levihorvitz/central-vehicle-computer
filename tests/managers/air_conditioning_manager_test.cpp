#include <chrono>
#include <optional>

#include <gtest/gtest.h>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/can_rx_queue.hpp"
#include "comm/e2e_receiver.hpp"
#include "comm/e2e_sender.hpp"
#include "comm/interface_status.hpp"
#include "comm/message_codec.hpp"
#include "fakes/fake_can_bus.hpp"
#include "fakes/fake_clock.hpp"
#include "faults/fault_severity.hpp"
#include "managers/air_conditioning_manager.hpp"
#include "shared_buffer/battery_unit_status.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/engine_unit_status.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"
#include "shared_buffer/vehicle_state.hpp"
#include "support/fault_severities.hpp"

using namespace std::chrono_literals;
using cvc::comm::CCanRxDispatcher;
using cvc::comm::CE2eReceiver;
using cvc::comm::CE2eSender;
using cvc::comm::CInterfaceStatus;
using cvc::comm::EAcBitStatus;
using cvc::comm::EBusMode;
using cvc::comm::EE2eResult;
using cvc::comm::EEncodeResult;
using cvc::comm::EOpenResult;
using cvc::comm::SAcCommand;
using cvc::comm::SAcStatus;
using cvc::comm::SCanFrame;
using cvc::comm::SReceivedFrame;
using cvc::comm::TCanRxQueue;
using cvc::faults::EFaultSeverity;
using cvc::managers::CAirConditioningManager;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::CStatusWriter;
using cvc::shared_buffer::EEngineState;
using cvc::shared_buffer::EVehicleState;
using cvc::shared_buffer::SBatteryUnitStatus;
using cvc::shared_buffer::SEngineUnitStatus;
using cvc::shared_buffer::SUnitFaults;
using cvc::test::CFakeCanBus;
using cvc::test::CFakeClock;

namespace {

class CAirConditioningManagerTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(bus_.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
        ASSERT_TRUE(manager_.init());
        setConditions(EVehicleState::kNormal, EEngineState::kRunning, 14.0F);
    }

    void setConditions(EVehicleState state, EEngineState engine, std::optional<float> batteryV) {
        vehicleStateWriter_.publish(state);
        SEngineUnitStatus engineStatus;
        engineStatus.state = engine;
        engineUnitWriter_.publish(engineStatus);
        SBatteryUnitStatus battery;
        battery.voltageV = batteryV;
        batteryUnitWriter_.publish(battery);
    }

    void deliver(bool compressorOn, EAcBitStatus bitStatus = EAcBitStatus::kPassed) {
        SAcStatus message;
        message.compressorOn = compressorOn;
        message.cabinTempDegC = 25.0F;
        message.acBitStatus = bitStatus;
        SReceivedFrame received;
        received.frame.id = SAcStatus::kId;
        received.frame.dlc = 8U;
        ASSERT_EQ(cvc::comm::encode(message, received.frame.data), EEncodeResult::kOk);
        unit_.protect(received.frame.data);
        received.timestamp = clock_.now();
        ASSERT_TRUE(rxQueue_.tryPush(received));
    }

    // Runs one cycle and returns whether the AC_COMMAND it sent allows the compressor.
    bool runCycle() {
        dispatcher_.step();
        manager_.step();
        SCanFrame frame;
        EXPECT_TRUE(bus_.takeTransmitted(frame));
        EXPECT_EQ(frame.id, SAcCommand::kId);
        EXPECT_EQ(commandReceiver_.check(frame.data), EE2eResult::kOk);
        SAcCommand command;
        cvc::comm::decode(frame.data, command);
        return command.compressorAllowed;
    }

    void runCyclesFor60ms(bool compressorOn) {
        for (int cycle = 0; cycle < 4; ++cycle) {
            if (cycle > 0) {
                clock_.advance(20ms);
            }
            deliver(compressorOn);
            static_cast<void>(runCycle());
        }
    }

    CFakeClock clock_;
    CFakeCanBus bus_{clock_};
    CInterfaceStatus interfaceStatus_;
    TCanRxQueue rxQueue_;
    CCanRxDispatcher dispatcher_{rxQueue_};
    CStatusEntry<EVehicleState> vehicleState_;
    CStatusWriter<EVehicleState> vehicleStateWriter_ = vehicleState_.writer();
    CStatusEntry<SEngineUnitStatus> engineUnit_;
    CStatusWriter<SEngineUnitStatus> engineUnitWriter_ = engineUnit_.writer();
    CStatusEntry<SBatteryUnitStatus> batteryUnit_;
    CStatusWriter<SBatteryUnitStatus> batteryUnitWriter_ = batteryUnit_.writer();
    CStatusEntry<SUnitFaults> faults_;
    cvc::shared_buffer::TClearFaultsRequests clearRequests_;
    CAirConditioningManager manager_{
        clock_, dispatcher_,      vehicleState_.reader(), engineUnit_.reader(),   batteryUnit_.reader(),
        bus_,   interfaceStatus_, faults_.writer(),       clearRequests_.reader()};
    const bool severitiesSet_ = manager_.setFaultSeverities(
        cvc::test::unitSeverities(cvc::faults::EFaultSeverity::kWarning, cvc::faults::EFaultSeverity::kWarning,
                                  {cvc::faults::EFaultSeverity::kWarning}));
    CE2eSender unit_{SAcStatus::kId};
    CE2eReceiver commandReceiver_{SAcCommand::kId};
};

}  // namespace

// SW_AC_001 SW_AC_002
TEST_F(CAirConditioningManagerTest, AllowsTheCompressorInNormalWithTheEngineRunningAndTheBatteryCharged) {
    EXPECT_TRUE(runCycle());
}

// SW_AC_001
TEST_F(CAirConditioningManagerTest, ShedsTheCompressorInLimitedAndSafe) {
    for (const EVehicleState state : {EVehicleState::kStarting, EVehicleState::kLimited, EVehicleState::kSafe}) {
        setConditions(state, EEngineState::kRunning, 14.0F);
        EXPECT_FALSE(runCycle()) << static_cast<int>(state);
    }
}

// SW_AC_001
TEST_F(CAirConditioningManagerTest, ShedsTheCompressorWithoutTheEngineRunning) {
    for (const EEngineState engine : {EEngineState::kUnknown, EEngineState::kOff, EEngineState::kFault}) {
        setConditions(EVehicleState::kNormal, engine, 14.0F);
        EXPECT_FALSE(runCycle()) << static_cast<int>(engine);
    }
}

// SW_AC_001
TEST_F(CAirConditioningManagerTest, ShedsTheCompressorWithALowOrUnknownBattery) {
    setConditions(EVehicleState::kNormal, EEngineState::kRunning, 11.9F);
    EXPECT_FALSE(runCycle());

    setConditions(EVehicleState::kNormal, EEngineState::kRunning, std::nullopt);
    EXPECT_FALSE(runCycle());

    setConditions(EVehicleState::kNormal, EEngineState::kRunning, 12.0F);
    EXPECT_TRUE(runCycle());
}

// SW_AC_002
TEST_F(CAirConditioningManagerTest, CountsAFailedSend) {
    bus_.close();

    dispatcher_.step();
    manager_.step();

    EXPECT_EQ(manager_.failedSends(), 1U);
}

// SW_AC_003
TEST_F(CAirConditioningManagerTest, ASilentUnitIsAWarning) {
    deliver(false);
    static_cast<void>(runCycle());
    clock_.advance(70ms);
    static_cast<void>(runCycle());
    clock_.advance(60ms);
    static_cast<void>(runCycle());

    EXPECT_TRUE(faults_.reader().value().silenceFaultActive);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kWarning);
}

// SW_AC_004
TEST_F(CAirConditioningManagerTest, TheCompressorRunningWhileNotAllowedIsAWarning) {
    setConditions(EVehicleState::kLimited, EEngineState::kRunning, 14.0F);

    runCyclesFor60ms(true);

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CAirConditioningManager::kCompressorNotAllowed);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kWarning);
}

// SW_AC_004
TEST_F(CAirConditioningManagerTest, TheCompressorOffWhileAllowedIsNotAFault) {
    runCyclesFor60ms(false);  // The driver switched the A/C off.

    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);
}

// SW_AC_004
TEST_F(CAirConditioningManagerTest, TheCompressorRunningWhileAllowedIsNotAFault) {
    runCyclesFor60ms(true);

    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);
}

// SW_AC_005
TEST_F(CAirConditioningManagerTest, AFailedSelfTestIsAWarning) {
    for (int cycle = 0; cycle < 4; ++cycle) {
        if (cycle > 0) {
            clock_.advance(20ms);
        }
        deliver(false, EAcBitStatus::kFailed);
        static_cast<void>(runCycle());
    }

    EXPECT_TRUE(faults_.reader().value().selfTestFaultActive);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kWarning);
}
