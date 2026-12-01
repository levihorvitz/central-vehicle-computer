#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/can_rx_queue.hpp"
#include "comm/e2e.hpp"
#include "comm/e2e_sender.hpp"
#include "core/clock.hpp"
#include "fakes/fake_clock.hpp"
#include "managers/manager_base.hpp"
#include "support/allocation_counter.hpp"

using namespace std::chrono_literals;
using cvc::comm::CCanRxDispatcher;
using cvc::comm::CE2eSender;
using cvc::comm::kCrcByte;
using cvc::comm::SReceivedFrame;
using cvc::comm::TCanRxQueue;
using cvc::comm::TMessageId;
using cvc::comm::TPayload;
using cvc::core::TTimePoint;
using cvc::managers::CManagerBase;
using cvc::test::allocationCount;
using cvc::test::CFakeClock;

namespace {

constexpr TMessageId kStatusId = 0x100U;
constexpr std::size_t kMaxRecorded = 16U;

// Records what the base passes to the unit-specific hooks, in order.
class CFakeManager final : public CManagerBase {
public:
    enum class ECall : std::uint8_t { kMessage, kCycle };

    using CManagerBase::CManagerBase;

    bool initResult = true;
    std::size_t initCalls = 0U;
    std::size_t cycleCalls = 0U;
    std::size_t messageCount = 0U;
    std::array<std::uint8_t, kMaxRecorded> firstBytes{};  // Byte 0 of each payload passed on.
    std::size_t callCount = 0U;
    std::array<ECall, kMaxRecorded> calls{};
    bool silentSeenInCycle = false;

private:
    bool onInit() noexcept override {
        ++initCalls;
        messageCount = 0U;
        return initResult;
    }

    void onMessage(const TPayload& payload) noexcept override {
        if (messageCount < firstBytes.size()) {
            firstBytes[messageCount] = payload[0];
        }
        ++messageCount;
        record(ECall::kMessage);
    }

    void onCycle() noexcept override {
        ++cycleCalls;
        silentSeenInCycle = isUnitSilent();
        record(ECall::kCycle);
    }

    void record(ECall call) noexcept {
        if (callCount < calls.size()) {
            calls[callCount] = call;
        }
        ++callCount;
    }
};

// A frame as the unit sends it: signal in byte 0, protected with the sender's next alive counter.
SReceivedFrame protectedFrame(CE2eSender& sender, std::uint8_t signal, TTimePoint timestamp) {
    SReceivedFrame received;
    received.frame.id = kStatusId;
    received.frame.dlc = 8U;
    received.frame.data[0] = signal;
    sender.protect(received.frame.data);
    received.timestamp = timestamp;
    return received;
}

class CManagerBaseTest : public ::testing::Test {
protected:
    SReceivedFrame nextFrame(std::uint8_t signal) { return protectedFrame(sender_, signal, clock_.now()); }

    // Puts frames in the receive queue; the manager's step() sees them after the dispatcher's step().
    void deliver(const SReceivedFrame& received) { ASSERT_TRUE(rxQueue_.tryPush(received)); }

    void runCycle() {
        dispatcher_.step();
        manager_.step();
    }

    CFakeClock clock_;
    TCanRxQueue rxQueue_;
    CCanRxDispatcher dispatcher_{rxQueue_};
    CFakeManager manager_{clock_, dispatcher_, kStatusId};
    CE2eSender sender_{kStatusId};
};

}  // namespace

// SW_MGR_002
TEST_F(CManagerBaseTest, InitRegistersTheStatusIdentifier) {
    ASSERT_TRUE(manager_.init());
    EXPECT_EQ(manager_.initCalls, 1U);

    deliver(nextFrame(1U));
    runCycle();

    EXPECT_EQ(dispatcher_.unregisteredFrames(), 0U);
    EXPECT_EQ(manager_.messageCount, 1U);
}

// SW_MGR_002
TEST_F(CManagerBaseTest, InitFailsWhenTheIdentifierCannotBeRegistered) {
    ASSERT_TRUE(dispatcher_.registerId(kStatusId));  // Already taken by another component.

    EXPECT_FALSE(manager_.init());
    EXPECT_EQ(manager_.initCalls, 0U);
}

// SW_MGR_002
TEST_F(CManagerBaseTest, InitFailsWhenTheUnitPartFails) {
    manager_.initResult = false;

    EXPECT_FALSE(manager_.init());
}

// SW_MGR_001
TEST_F(CManagerBaseTest, PassesAcceptedMessagesInOrderThenRunsTheCycleOnce) {
    ASSERT_TRUE(manager_.init());
    deliver(nextFrame(11U));
    deliver(nextFrame(12U));
    deliver(nextFrame(13U));

    runCycle();

    ASSERT_EQ(manager_.messageCount, 3U);
    EXPECT_EQ(manager_.firstBytes[0], 11U);
    EXPECT_EQ(manager_.firstBytes[1], 12U);
    EXPECT_EQ(manager_.firstBytes[2], 13U);
    EXPECT_EQ(manager_.cycleCalls, 1U);
    ASSERT_EQ(manager_.callCount, 4U);
    EXPECT_EQ(manager_.calls[3], CFakeManager::ECall::kCycle);
}

// SW_MGR_001
TEST_F(CManagerBaseTest, RunsTheCycleEvenWithoutMessages) {
    ASSERT_TRUE(manager_.init());

    runCycle();
    runCycle();

    EXPECT_EQ(manager_.cycleCalls, 2U);
    EXPECT_EQ(manager_.messageCount, 0U);
}

// SW_MGR_003
TEST_F(CManagerBaseTest, IgnoresAndCountsACorruptedMessage) {
    ASSERT_TRUE(manager_.init());
    SReceivedFrame corrupted = nextFrame(1U);
    corrupted.frame.data[0] ^= 0x01U;  // Signal changed after the CRC was computed.

    deliver(corrupted);
    runCycle();

    EXPECT_EQ(manager_.messageCount, 0U);
    EXPECT_EQ(manager_.corruptedMessages(), 1U);
    EXPECT_EQ(manager_.repeatedMessages(), 0U);
}

// SW_MGR_003
TEST_F(CManagerBaseTest, IgnoresAndCountsAFrameWithAWrongDlc) {
    ASSERT_TRUE(manager_.init());
    SReceivedFrame shortFrame = nextFrame(1U);
    shortFrame.frame.dlc = 6U;

    deliver(shortFrame);
    runCycle();

    EXPECT_EQ(manager_.messageCount, 0U);
    EXPECT_EQ(manager_.corruptedMessages(), 1U);
}

// SW_MGR_003
TEST_F(CManagerBaseTest, IgnoresAndCountsARepeatedMessage) {
    ASSERT_TRUE(manager_.init());
    const SReceivedFrame first = nextFrame(1U);

    deliver(first);
    deliver(first);
    runCycle();

    EXPECT_EQ(manager_.messageCount, 1U);
    EXPECT_EQ(manager_.repeatedMessages(), 1U);
    EXPECT_EQ(manager_.corruptedMessages(), 0U);
}

// SW_MGR_004
TEST_F(CManagerBaseTest, PassesAMessageAfterLostOnesAndCountsTheLost) {
    ASSERT_TRUE(manager_.init());
    deliver(nextFrame(1U));
    nextFrame(2U);  // Never delivered.
    nextFrame(3U);  // Never delivered.
    deliver(nextFrame(4U));

    runCycle();

    ASSERT_EQ(manager_.messageCount, 2U);
    EXPECT_EQ(manager_.firstBytes[1], 4U);
    EXPECT_EQ(manager_.lostMessages(), 2U);
}

// SW_MGR_005
TEST_F(CManagerBaseTest, NotSilentWhileMessagesArriveEveryCycle) {
    ASSERT_TRUE(manager_.init());

    for (int cycle = 0; cycle < 10; ++cycle) {
        deliver(nextFrame(1U));
        runCycle();
        EXPECT_FALSE(manager_.isUnitSilent()) << "cycle " << cycle;
        clock_.advance(20ms);
    }
}

// SW_MGR_005
TEST_F(CManagerBaseTest, SilentAt70msAfterTheLastAcceptedMessage) {
    ASSERT_TRUE(manager_.init());
    deliver(nextFrame(1U));
    runCycle();

    clock_.advance(69ms);
    runCycle();
    EXPECT_FALSE(manager_.isUnitSilent());

    clock_.advance(1ms);
    runCycle();
    EXPECT_TRUE(manager_.isUnitSilent());
    EXPECT_TRUE(manager_.silentSeenInCycle);  // Updated before the unit-specific work.
}

// SW_MGR_005
TEST_F(CManagerBaseTest, SilentAt70msAfterInitWhenNothingArrives) {
    ASSERT_TRUE(manager_.init());

    clock_.advance(69ms);
    runCycle();
    EXPECT_FALSE(manager_.isUnitSilent());

    clock_.advance(1ms);
    runCycle();
    EXPECT_TRUE(manager_.isUnitSilent());
}

// SW_MGR_005
TEST_F(CManagerBaseTest, SilenceIsMeasuredFromTheReceiveTimestamp) {
    ASSERT_TRUE(manager_.init());
    clock_.advance(100ms);
    SReceivedFrame late = nextFrame(1U);
    late.timestamp = clock_.now() - 70ms;  // Received long before this cycle took it.

    deliver(late);
    runCycle();

    EXPECT_EQ(manager_.messageCount, 1U);
    EXPECT_TRUE(manager_.isUnitSilent());
}

// SW_MGR_005
TEST_F(CManagerBaseTest, RejectedFramesDoNotKeepTheUnitAlive) {
    ASSERT_TRUE(manager_.init());
    deliver(nextFrame(1U));
    runCycle();

    for (int cycle = 0; cycle < 4; ++cycle) {
        clock_.advance(20ms);
        SReceivedFrame corrupted = nextFrame(1U);
        corrupted.frame.data[kCrcByte] ^= 0xFFU;
        deliver(corrupted);
        runCycle();
    }

    EXPECT_EQ(manager_.corruptedMessages(), 4U);
    EXPECT_TRUE(manager_.isUnitSilent());
}

// SW_MGR_006
TEST_F(CManagerBaseTest, AcceptedMessageEndsSilenceInTheSameCycle) {
    ASSERT_TRUE(manager_.init());
    clock_.advance(100ms);
    runCycle();
    ASSERT_TRUE(manager_.isUnitSilent());

    deliver(nextFrame(1U));
    runCycle();

    EXPECT_FALSE(manager_.isUnitSilent());
    EXPECT_FALSE(manager_.silentSeenInCycle);
}

// SW_MGR_007
TEST_F(CManagerBaseTest, InitAgainResetsTheBase) {
    ASSERT_TRUE(manager_.init());
    deliver(nextFrame(1U));
    SReceivedFrame corrupted = nextFrame(2U);
    corrupted.frame.data[kCrcByte] ^= 0xFFU;
    deliver(corrupted);
    runCycle();
    deliver(nextFrame(3U));
    dispatcher_.step();  // Waiting in the identifier queue when init() runs again.
    clock_.advance(100ms);

    ASSERT_TRUE(manager_.init());

    EXPECT_EQ(manager_.initCalls, 2U);
    EXPECT_EQ(manager_.corruptedMessages(), 0U);
    EXPECT_EQ(manager_.repeatedMessages(), 0U);
    EXPECT_EQ(manager_.lostMessages(), 0U);
    EXPECT_FALSE(manager_.isUnitSilent());

    // A restarted unit sends counter 0 again: the old E2E state would call it repeated.
    CE2eSender restartedSender(kStatusId);
    deliver(protectedFrame(restartedSender, 4U, clock_.now()));
    runCycle();

    ASSERT_EQ(manager_.messageCount, 1U);  // The frame waiting from before was discarded.
    EXPECT_EQ(manager_.firstBytes[0], 4U);
    EXPECT_EQ(manager_.lostMessages(), 0U);
    EXPECT_EQ(manager_.repeatedMessages(), 0U);
}

// SW_MGR_008
TEST_F(CManagerBaseTest, DoesNotAllocateWhileRunningACycle) {
    ASSERT_TRUE(manager_.init());
    deliver(nextFrame(1U));
    SReceivedFrame corrupted = nextFrame(2U);
    corrupted.frame.data[kCrcByte] ^= 0xFFU;
    deliver(corrupted);
    dispatcher_.step();

    const std::size_t before = allocationCount();
    manager_.step();
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
    EXPECT_EQ(manager_.messageCount, 1U);
    EXPECT_EQ(manager_.corruptedMessages(), 1U);
}
