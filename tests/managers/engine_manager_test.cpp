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
#include "managers/engine_manager.hpp"
#include "shared_buffer/engine_unit_status.hpp"
#include "shared_buffer/status_entry.hpp"
#include "support/allocation_counter.hpp"

using namespace std::chrono_literals;
using cvc::comm::CCanRxDispatcher;
using cvc::comm::CE2eSender;
using cvc::comm::EEncodeResult;
using cvc::comm::SEngineStatus;
using cvc::comm::SReceivedFrame;
using cvc::comm::TCanRxQueue;
using cvc::comm::TPayload;
using cvc::managers::CEngineManager;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::EEngineState;
using cvc::shared_buffer::SEngineUnitStatus;
using cvc::test::allocationCount;
using cvc::test::CFakeClock;

namespace {

// ENGINE_STATUS layout in DBC 1.0.0: EngineSpeed bits 0-15, CoolantTemp bits 16-23, EngineState bits 24-25.
constexpr std::size_t kEngineStateByte = 3U;
constexpr std::uint8_t kInvalidEngineStateRaw = 3U;  // The value table names only 0 to 2.

SEngineStatus engineStatus(cvc::comm::EEngineState state, float speedRpm, float coolantTempDegC) {
    SEngineStatus message;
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

    CFakeClock clock_;
    TCanRxQueue rxQueue_;
    CCanRxDispatcher dispatcher_{rxQueue_};
    CStatusEntry<SEngineUnitStatus> status_;
    CEngineManager manager_{clock_, dispatcher_, status_};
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

    ASSERT_TRUE(status_.hasValue());
    const SEngineUnitStatus& status = status_.value();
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
    EXPECT_EQ(status_.value().state, EEngineState::kOff);

    deliver(engineStatus(cvc::comm::EEngineState::kFault, 800.0F, 20.0F));
    runCycle();
    EXPECT_EQ(status_.value().state, EEngineState::kFault);
}

// SW_ENG_001
TEST_F(CEngineManagerTest, PublishesTheLastMessageOfTheCycle) {
    deliver(engineStatus(cvc::comm::EEngineState::kRunning, 1000.0F, 80.0F));
    deliver(engineStatus(cvc::comm::EEngineState::kRunning, 3000.0F, 85.0F));

    runCycle();

    ASSERT_TRUE(status_.value().engineSpeedRpm.has_value());
    EXPECT_FLOAT_EQ(*status_.value().engineSpeedRpm, 3000.0F);
}

// SW_ENG_001
TEST_F(CEngineManagerTest, EverythingIsUnknownBeforeTheFirstMessage) {
    runCycle();

    ASSERT_TRUE(status_.hasValue());
    expectAllUnknown(status_.value());
    EXPECT_FALSE(status_.value().unitSilent);
}

// SW_ENG_001
TEST_F(CEngineManagerTest, EverythingIsUnknownWhenTheUnitIsSilent) {
    deliver(engineStatus(cvc::comm::EEngineState::kRunning, 2000.0F, 90.0F));
    runCycle();

    clock_.advance(70ms);
    runCycle();

    expectAllUnknown(status_.value());
    EXPECT_TRUE(status_.value().unitSilent);
}

// SW_ENG_001
TEST_F(CEngineManagerTest, StatusIsKnownAgainWhenTheUnitReportsAgain) {
    clock_.advance(70ms);
    runCycle();
    ASSERT_TRUE(status_.value().unitSilent);

    deliver(engineStatus(cvc::comm::EEngineState::kOff, 0.0F, 20.0F));
    runCycle();

    EXPECT_EQ(status_.value().state, EEngineState::kOff);
    EXPECT_FALSE(status_.value().unitSilent);
}

// SW_ENG_001
TEST_F(CEngineManagerTest, InvalidEngineStateIsUnknown) {
    TPayload payload{};
    ASSERT_EQ(cvc::comm::encode(engineStatus(cvc::comm::EEngineState::kRunning, 2000.0F, 90.0F), payload),
              EEncodeResult::kOk);
    payload[kEngineStateByte] = static_cast<std::uint8_t>(payload[kEngineStateByte] | kInvalidEngineStateRaw);
    deliverPayload(payload);

    runCycle();

    EXPECT_EQ(status_.value().state, EEngineState::kUnknown);
    EXPECT_TRUE(status_.value().engineSpeedRpm.has_value());
    EXPECT_TRUE(status_.value().coolantTempDegC.has_value());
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

    EXPECT_FALSE(status_.value().engineSpeedRpm.has_value());
    EXPECT_EQ(status_.value().state, EEngineState::kRunning);
}

// SW_ENG_001
TEST_F(CEngineManagerTest, PublishesInEveryCycle) {
    runCycle();
    deliver(engineStatus(cvc::comm::EEngineState::kRunning, 2000.0F, 90.0F));
    runCycle();
    runCycle();

    EXPECT_EQ(status_.publishCount(), 3U);
}

// SW_ENG_001
TEST_F(CEngineManagerTest, InitAgainForgetsTheStatus) {
    deliver(engineStatus(cvc::comm::EEngineState::kRunning, 2000.0F, 90.0F));
    runCycle();

    ASSERT_TRUE(manager_.init());
    runCycle();

    expectAllUnknown(status_.value());
}

// SW_ENG_002
TEST_F(CEngineManagerTest, DoesNotAllocateWhileRunningACycle) {
    deliver(engineStatus(cvc::comm::EEngineState::kRunning, 2000.0F, 90.0F));
    dispatcher_.step();

    const std::size_t before = allocationCount();
    manager_.step();
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
    EXPECT_EQ(status_.value().state, EEngineState::kRunning);
}
