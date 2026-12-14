#include <chrono>
#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/can_rx_queue.hpp"
#include "comm/e2e_sender.hpp"
#include "comm/message_codec.hpp"
#include "fakes/fake_clock.hpp"
#include "faults/fault_severity.hpp"
#include "managers/engine_manager.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/engine_unit_status.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"
#include "support/allocation_counter.hpp"
#include "support/fault_severities.hpp"

using namespace std::chrono_literals;
using cvc::comm::CCanRxDispatcher;
using cvc::comm::CE2eSender;
using cvc::comm::EEncodeResult;
using cvc::comm::SEngineStatus;
using cvc::comm::SReceivedFrame;
using cvc::comm::TCanRxQueue;
using cvc::comm::TPayload;
using cvc::faults::EFaultSeverity;
using cvc::managers::CEngineManager;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::EEngineState;
using cvc::shared_buffer::SEngineUnitStatus;
using cvc::shared_buffer::SUnitFaults;
using cvc::test::allocationCount;
using cvc::test::CFakeClock;

namespace {

// ENGINE_STATUS layout in DBC 1.0.0: EngineSpeed bits 0-15, CoolantTemp bits 16-23, EngineState bits 24-25.
constexpr std::size_t kEngineStateByte = 3U;
constexpr std::uint8_t kInvalidEngineStateRaw = 3U;  // The value table names only 0 to 2.

SEngineStatus engineStatus(cvc::comm::EEngineState state, float speedRpm, float coolantTempDegC,
                           cvc::comm::EEngineBitStatus bitStatus = cvc::comm::EEngineBitStatus::kPassed) {
    SEngineStatus message;
    message.engineBitStatus = bitStatus;
    message.engineState = state;
    message.engineSpeedRpm = speedRpm;
    message.coolantTempDegC = coolantTempDegC;
    return message;
}

class CEngineManagerTest : public ::testing::Test {
protected:
    void SetUp() override { ASSERT_TRUE(manager_.init()); }

    // Puts an ENGINE_STATUS frame, as the engine unit sends it, in the receive queue.
    void deliver(const SEngineStatus& message) {
        TPayload payload{};
        ASSERT_EQ(cvc::comm::encode(message, payload), EEncodeResult::kOk);
        deliverPayload(payload);
    }

    // Protects the payload as the engine unit does and puts the frame in the receive queue.
    void deliverPayload(TPayload payload) {
        sender_.protect(payload);
        SReceivedFrame received;
        received.frame.id = SEngineStatus::kId;
        received.frame.dlc = 8U;
        received.frame.data = payload;
        received.timestamp = clock_.now();
        ASSERT_TRUE(rxQueue_.tryPush(received));
    }

    void runCycle() {
        dispatcher_.step();
        manager_.step();
    }

    // Runs 4 cycles, 20 ms apart, with the message in each: the last one is 60 ms after the first.
    void runCyclesFor60ms(const SEngineStatus& message) {
        for (int cycle = 0; cycle < 4; ++cycle) {
            if (cycle > 0) {
                clock_.advance(20ms);
            }
            deliver(message);
            runCycle();
        }
    }

    CFakeClock clock_;
    TCanRxQueue rxQueue_;
    CCanRxDispatcher dispatcher_{rxQueue_};
    CStatusEntry<SEngineUnitStatus> status_;
    CStatusEntry<SUnitFaults> faults_;
    cvc::shared_buffer::TClearFaultsRequests clearRequests_;
    CEngineManager manager_{clock_, dispatcher_, status_.writer(), faults_.writer(), clearRequests_.reader()};
    const bool severitiesSet_ = manager_.setFaultSeverities(
        cvc::test::unitSeverities(cvc::faults::EFaultSeverity::kCritical, cvc::faults::EFaultSeverity::kCritical,
                                  {cvc::faults::EFaultSeverity::kCritical, cvc::faults::EFaultSeverity::kDegraded,
                                   cvc::faults::EFaultSeverity::kWarning}));
    CE2eSender sender_{SEngineStatus::kId};
};

void expectAllUnknown(const SEngineUnitStatus& status) {
    EXPECT_EQ(status.state, EEngineState::kUnknown);
    EXPECT_FALSE(status.engineSpeedRpm.has_value());
    EXPECT_FALSE(status.coolantTempDegC.has_value());
}

}  // namespace

// SW_ENG_001
TEST_F(CEngineManagerTest, PublishesTheEngineStatus) {
    deliver(engineStatus(cvc::comm::EEngineState::kRunning, 2000.0F, 90.0F));

    runCycle();

    ASSERT_TRUE(status_.reader().hasValue());
    const SEngineUnitStatus status = status_.reader().value();
    EXPECT_EQ(status.state, EEngineState::kRunning);
    ASSERT_TRUE(status.engineSpeedRpm.has_value());
    EXPECT_FLOAT_EQ(*status.engineSpeedRpm, 2000.0F);
    ASSERT_TRUE(status.coolantTempDegC.has_value());
    EXPECT_FLOAT_EQ(*status.coolantTempDegC, 90.0F);
    EXPECT_FALSE(status.unitSilent);
}

// SW_ENG_001
TEST_F(CEngineManagerTest, PublishesEveryEngineState) {
    deliver(engineStatus(cvc::comm::EEngineState::kOff, 0.0F, 20.0F));
    runCycle();
    EXPECT_EQ(status_.reader().value().state, EEngineState::kOff);

    deliver(engineStatus(cvc::comm::EEngineState::kFault, 800.0F, 20.0F));
    runCycle();
    EXPECT_EQ(status_.reader().value().state, EEngineState::kFault);
}

// SW_ENG_001
TEST_F(CEngineManagerTest, PublishesTheLastMessageOfTheCycle) {
    deliver(engineStatus(cvc::comm::EEngineState::kRunning, 1000.0F, 80.0F));
    deliver(engineStatus(cvc::comm::EEngineState::kRunning, 3000.0F, 85.0F));

    runCycle();

    ASSERT_TRUE(status_.reader().value().engineSpeedRpm.has_value());
    EXPECT_FLOAT_EQ(*status_.reader().value().engineSpeedRpm, 3000.0F);
}

// SW_ENG_001
TEST_F(CEngineManagerTest, EverythingIsUnknownBeforeTheFirstMessage) {
    runCycle();

    ASSERT_TRUE(status_.reader().hasValue());
    expectAllUnknown(status_.reader().value());
    EXPECT_FALSE(status_.reader().value().unitSilent);
}

// SW_ENG_001
TEST_F(CEngineManagerTest, EverythingIsUnknownWhenTheUnitIsSilent) {
    deliver(engineStatus(cvc::comm::EEngineState::kRunning, 2000.0F, 90.0F));
    runCycle();

    clock_.advance(70ms);
    runCycle();

    expectAllUnknown(status_.reader().value());
    EXPECT_TRUE(status_.reader().value().unitSilent);
}

// SW_ENG_001
TEST_F(CEngineManagerTest, StatusIsKnownAgainWhenTheUnitReportsAgain) {
    clock_.advance(1s);  // Start-up time: nothing received since init (SW_MGR_005).
    runCycle();
    ASSERT_TRUE(status_.reader().value().unitSilent);

    deliver(engineStatus(cvc::comm::EEngineState::kOff, 0.0F, 20.0F));
    runCycle();

    EXPECT_EQ(status_.reader().value().state, EEngineState::kOff);
    EXPECT_FALSE(status_.reader().value().unitSilent);
}

// SW_ENG_001
TEST_F(CEngineManagerTest, InvalidEngineStateIsUnknown) {
    TPayload payload{};
    ASSERT_EQ(cvc::comm::encode(engineStatus(cvc::comm::EEngineState::kRunning, 2000.0F, 90.0F), payload),
              EEncodeResult::kOk);
    payload[kEngineStateByte] = static_cast<std::uint8_t>(payload[kEngineStateByte] | kInvalidEngineStateRaw);
    deliverPayload(payload);

    runCycle();

    EXPECT_EQ(status_.reader().value().state, EEngineState::kUnknown);
    EXPECT_TRUE(status_.reader().value().engineSpeedRpm.has_value());
    EXPECT_TRUE(status_.reader().value().coolantTempDegC.has_value());
}

// SW_ENG_001
TEST_F(CEngineManagerTest, InvalidEngineSpeedIsUnknown) {
    TPayload payload{};
    ASSERT_EQ(cvc::comm::encode(engineStatus(cvc::comm::EEngineState::kRunning, 2000.0F, 90.0F), payload),
              EEncodeResult::kOk);
    payload[0] = 0xFFU;  // Raw speed 0xFFFF: 16383.75 rpm, above the 8000 rpm in the DBC.
    payload[1] = 0xFFU;
    deliverPayload(payload);

    runCycle();

    EXPECT_FALSE(status_.reader().value().engineSpeedRpm.has_value());
    EXPECT_EQ(status_.reader().value().state, EEngineState::kRunning);
}

// SW_ENG_001
TEST_F(CEngineManagerTest, PublishesInEveryCycle) {
    runCycle();
    deliver(engineStatus(cvc::comm::EEngineState::kRunning, 2000.0F, 90.0F));
    runCycle();
    runCycle();

    EXPECT_EQ(status_.reader().publishCount(), 3U);
}

// SW_ENG_001
TEST_F(CEngineManagerTest, InitAgainForgetsTheStatus) {
    deliver(engineStatus(cvc::comm::EEngineState::kRunning, 2000.0F, 90.0F));
    runCycle();

    ASSERT_TRUE(manager_.init());
    runCycle();

    expectAllUnknown(status_.reader().value());
}

// SW_ENG_002
TEST_F(CEngineManagerTest, DoesNotAllocateWhileRunningACycle) {
    deliver(engineStatus(cvc::comm::EEngineState::kRunning, 2000.0F, 90.0F));
    dispatcher_.step();

    const std::size_t before = allocationCount();
    manager_.step();
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
    EXPECT_EQ(status_.reader().value().state, EEngineState::kRunning);
}

// SW_ENG_003
TEST_F(CEngineManagerTest, ASilentEngineUnitIsACriticalFault) {
    clock_.advance(1s);  // Start-up time: nothing received since init (SW_MGR_005).
    runCycle();
    clock_.advance(60ms);
    runCycle();

    EXPECT_TRUE(faults_.reader().value().silenceFaultActive);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kCritical);
}

// SW_ENG_004
TEST_F(CEngineManagerTest, AReportedEngineFaultIsACriticalFault) {
    runCyclesFor60ms(engineStatus(cvc::comm::EEngineState::kFault, 800.0F, 90.0F));

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CEngineManager::kEngineFaultReported);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kCritical);
}

// SW_ENG_005
TEST_F(CEngineManagerTest, CoolantAbove110DegCIsADegradedFault) {
    runCyclesFor60ms(engineStatus(cvc::comm::EEngineState::kRunning, 2000.0F, 111.0F));

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CEngineManager::kCoolantTempHigh);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kDegraded);
}

// SW_ENG_005
TEST_F(CEngineManagerTest, CoolantAt110DegCIsNotAFault) {
    runCyclesFor60ms(engineStatus(cvc::comm::EEngineState::kRunning, 2000.0F, 110.0F));

    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);
}

// SW_ENG_004
TEST_F(CEngineManagerTest, AFaultInTheLastMessageOfASilentUnitIsNotAFaultCondition) {
    deliver(engineStatus(cvc::comm::EEngineState::kFault, 800.0F, 90.0F));
    runCycle();
    clock_.advance(70ms);
    runCycle();
    clock_.advance(60ms);
    runCycle();

    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);  // The silence fault covers it.
    EXPECT_TRUE(faults_.reader().value().silenceFaultActive);
}

// SW_ENG_006
TEST_F(CEngineManagerTest, AFailedPowerOnBitIsACriticalFault) {
    runCyclesFor60ms(engineStatus(cvc::comm::EEngineState::kOff, 0.0F, 20.0F, cvc::comm::EEngineBitStatus::kFailed));

    EXPECT_TRUE(faults_.reader().value().selfTestFaultActive);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kCritical);
}

// SW_ENG_006
TEST_F(CEngineManagerTest, PublishesThatThePowerOnBitPassed) {
    deliver(engineStatus(cvc::comm::EEngineState::kOff, 0.0F, 20.0F));

    runCycle();

    EXPECT_TRUE(faults_.reader().value().powerOnBitPassed);
}

// SW_ENG_007
TEST_F(CEngineManagerTest, SpeedWithTheEngineOffIsAWarning) {
    runCyclesFor60ms(engineStatus(cvc::comm::EEngineState::kOff, 800.0F, 20.0F));

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CEngineManager::kImplausibleSpeed);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kWarning);
}

// SW_ENG_007
TEST_F(CEngineManagerTest, NoSpeedWithTheEngineRunningIsAWarning) {
    runCyclesFor60ms(engineStatus(cvc::comm::EEngineState::kRunning, 0.0F, 90.0F));

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CEngineManager::kImplausibleSpeed);
}
