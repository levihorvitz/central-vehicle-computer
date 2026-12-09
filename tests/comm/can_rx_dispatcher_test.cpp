#include <chrono>
#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/can_rx_queue.hpp"
#include "core/clock.hpp"
#include "core/scheduler.hpp"
#include "core/task.hpp"
#include "fakes/fake_clock.hpp"
#include "support/allocation_counter.hpp"
#include "support/can_test_utils.hpp"

using namespace std::chrono_literals;
using cvc::comm::CCanRxDispatcher;
using cvc::comm::SReceivedFrame;
using cvc::comm::TCanRxQueue;
using cvc::comm::TMessageId;
using cvc::core::CCyclicScheduler;
using cvc::core::ITask;
using cvc::core::TTimePoint;
using cvc::test::allocationCount;
using cvc::test::CFakeClock;
using cvc::test::makeFrame;
using cvc::test::sameFrame;

namespace {

constexpr TMessageId kBrakeId = 0x100U;
constexpr TMessageId kLightId = 0x310U;
constexpr TMessageId kOtherId = 0x555U;
constexpr std::size_t kRequiredIdentifierQueueCapacity = 4U;
constexpr std::size_t kRequiredFramesPerCycle = 256U;
constexpr std::size_t kRequiredMaxIdentifiers = 32U;

// Each frame gets a distinct timestamp and first data byte, so order and content can be checked.
SReceivedFrame makeReceived(std::uint32_t id, std::uint8_t sequence) {
    SReceivedFrame received;
    received.frame = makeFrame(id);
    received.frame.data[0] = sequence;
    received.timestamp = TTimePoint{} + std::chrono::milliseconds(sequence);
    return received;
}

void push(TCanRxQueue& queue, const SReceivedFrame& received) {
    ASSERT_TRUE(queue.tryPush(received));
}

class CCanRxDispatcherTest : public ::testing::Test {
protected:
    TCanRxQueue rxQueue_;
    CCanRxDispatcher dispatcher_{rxQueue_};
};

// Takes one frame in the same cycle as the dispatcher and records whether it got one.
class CTakeRecorder final : public ITask {
public:
    CTakeRecorder(CCanRxDispatcher& dispatcher, CCyclicScheduler& scheduler, TMessageId id)
        : dispatcher_(dispatcher), scheduler_(scheduler), id_(id) {}

    [[nodiscard]]
    bool init() noexcept override {
        return true;
    }

    void step() override {
        took_ = dispatcher_.tryTake(id_, frame_);
        scheduler_.requestStop();
    }

    [[nodiscard]]
    bool took() const {
        return took_;
    }
    [[nodiscard]]
    const SReceivedFrame& frame() const {
        return frame_;
    }

private:
    CCanRxDispatcher& dispatcher_;
    CCyclicScheduler& scheduler_;
    TMessageId id_;
    bool took_ = false;
    SReceivedFrame frame_{};
};

}  // namespace

// SW_CANRX_015
TEST_F(CCanRxDispatcherTest, RegisterAcceptsNewIdentifier) {
    EXPECT_TRUE(dispatcher_.registerId(kBrakeId));
}

// SW_CANRX_015
TEST_F(CCanRxDispatcherTest, RegisterRejectsDuplicateWithoutSideEffects) {
    ASSERT_TRUE(dispatcher_.registerId(kBrakeId));

    EXPECT_FALSE(dispatcher_.registerId(kBrakeId));

    // The failed call did not use a slot: 31 more identifiers still fit.
    for (TMessageId id = 1U; id < kRequiredMaxIdentifiers; ++id) {
        EXPECT_TRUE(dispatcher_.registerId(id)) << "id " << id;
    }
}

// SW_CANRX_015
TEST_F(CCanRxDispatcherTest, RegisterRejectsIdentifierAbove0x7FF) {
    EXPECT_FALSE(dispatcher_.registerId(0x800U));
    EXPECT_FALSE(dispatcher_.registerId(0xFFFFU));
    EXPECT_TRUE(dispatcher_.registerId(0x7FFU));
}

// SW_CANRX_015
TEST_F(CCanRxDispatcherTest, RegisterRejectsIdentifierBeyond32) {
    static_assert(CCanRxDispatcher::kMaxIdentifiers == kRequiredMaxIdentifiers);

    for (TMessageId id = 0U; id < kRequiredMaxIdentifiers; ++id) {
        ASSERT_TRUE(dispatcher_.registerId(id)) << "id " << id;
    }

    EXPECT_FALSE(dispatcher_.registerId(kOtherId));

    // The rejected identifier was not registered: its frames count as unregistered.
    push(rxQueue_, makeReceived(kOtherId, 1U));
    dispatcher_.step();
    EXPECT_EQ(dispatcher_.unregisteredFrames(), 1U);
}

// SW_CANRX_015
TEST_F(CCanRxDispatcherTest, RegisterRejectsAfterDispatchingStarted) {
    ASSERT_TRUE(dispatcher_.registerId(kBrakeId));
    dispatcher_.step();

    EXPECT_FALSE(dispatcher_.registerId(kLightId));

    push(rxQueue_, makeReceived(kLightId, 1U));
    push(rxQueue_, makeReceived(kBrakeId, 2U));
    dispatcher_.step();
    SReceivedFrame taken;
    EXPECT_FALSE(dispatcher_.tryTake(kLightId, taken));
    EXPECT_EQ(dispatcher_.unregisteredFrames(), 1U);
    EXPECT_TRUE(dispatcher_.tryTake(kBrakeId, taken));
}

// SW_CANRX_013
TEST_F(CCanRxDispatcherTest, DispatchedFrameIsUnchanged) {
    ASSERT_TRUE(dispatcher_.registerId(kBrakeId));
    SReceivedFrame pushed = makeReceived(kBrakeId, 7U);
    pushed.frame.dlc = 3U;
    push(rxQueue_, pushed);

    dispatcher_.step();

    SReceivedFrame taken;
    ASSERT_TRUE(dispatcher_.tryTake(kBrakeId, taken));
    EXPECT_TRUE(sameFrame(taken.frame, pushed.frame));
    EXPECT_EQ(taken.timestamp, pushed.timestamp);
}

// SW_CANRX_013
TEST_F(CCanRxDispatcherTest, EachFrameGoesToItsIdentifierInOrder) {
    ASSERT_TRUE(dispatcher_.registerId(kBrakeId));
    ASSERT_TRUE(dispatcher_.registerId(kLightId));
    push(rxQueue_, makeReceived(kBrakeId, 1U));
    push(rxQueue_, makeReceived(kLightId, 2U));
    push(rxQueue_, makeReceived(kBrakeId, 3U));
    push(rxQueue_, makeReceived(kLightId, 4U));

    dispatcher_.step();

    SReceivedFrame taken;
    ASSERT_TRUE(dispatcher_.tryTake(kBrakeId, taken));
    EXPECT_EQ(taken.frame.data[0], 1U);
    ASSERT_TRUE(dispatcher_.tryTake(kBrakeId, taken));
    EXPECT_EQ(taken.frame.data[0], 3U);
    EXPECT_FALSE(dispatcher_.tryTake(kBrakeId, taken));

    ASSERT_TRUE(dispatcher_.tryTake(kLightId, taken));
    EXPECT_EQ(taken.frame.data[0], 2U);
    ASSERT_TRUE(dispatcher_.tryTake(kLightId, taken));
    EXPECT_EQ(taken.frame.data[0], 4U);
    EXPECT_FALSE(dispatcher_.tryTake(kLightId, taken));
}

// SW_CANRX_013
TEST_F(CCanRxDispatcherTest, FramesStayUntilTaken) {
    ASSERT_TRUE(dispatcher_.registerId(kBrakeId));
    push(rxQueue_, makeReceived(kBrakeId, 1U));
    dispatcher_.step();
    push(rxQueue_, makeReceived(kBrakeId, 2U));
    dispatcher_.step();
    dispatcher_.step();

    SReceivedFrame taken;
    ASSERT_TRUE(dispatcher_.tryTake(kBrakeId, taken));
    EXPECT_EQ(taken.frame.data[0], 1U);
    ASSERT_TRUE(dispatcher_.tryTake(kBrakeId, taken));
    EXPECT_EQ(taken.frame.data[0], 2U);
    EXPECT_FALSE(dispatcher_.tryTake(kBrakeId, taken));
}

// SW_CANRX_013
TEST_F(CCanRxDispatcherTest, TakeFromUnregisteredIdentifierFails) {
    SReceivedFrame taken;
    EXPECT_FALSE(dispatcher_.tryTake(kOtherId, taken));
    EXPECT_FALSE(dispatcher_.tryTake(0xFFFFU, taken));
}

// SW_CANRX_005
TEST_F(CCanRxDispatcherTest, TakesAtMost256FramesPerCycleAndLeavesTheRest) {
    static_assert(CCanRxDispatcher::kMaxFramesPerCycle == kRequiredFramesPerCycle);
    constexpr std::size_t kWaiting = 300U;
    for (std::size_t i = 0U; i < kWaiting; ++i) {
        push(rxQueue_, makeReceived(kOtherId, static_cast<std::uint8_t>(i)));
    }

    dispatcher_.step();
    EXPECT_EQ(dispatcher_.unregisteredFrames(), kRequiredFramesPerCycle);

    dispatcher_.step();
    EXPECT_EQ(dispatcher_.unregisteredFrames(), kWaiting);

    SReceivedFrame left;
    EXPECT_FALSE(rxQueue_.tryPop(left));
}

// SW_CANRX_016
TEST_F(CCanRxDispatcherTest, IdentifierQueueHoldsFourFrames) {
    static_assert(CCanRxDispatcher::kIdentifierQueueCapacity >= kRequiredIdentifierQueueCapacity);
    ASSERT_TRUE(dispatcher_.registerId(kBrakeId));
    for (std::uint8_t i = 1U; i <= kRequiredIdentifierQueueCapacity; ++i) {
        push(rxQueue_, makeReceived(kBrakeId, i));
    }

    dispatcher_.step();

    SReceivedFrame taken;
    for (std::uint8_t i = 1U; i <= kRequiredIdentifierQueueCapacity; ++i) {
        ASSERT_TRUE(dispatcher_.tryTake(kBrakeId, taken));
        EXPECT_EQ(taken.frame.data[0], i);
    }
    EXPECT_EQ(dispatcher_.discardedFrames(kBrakeId), 0U);
}

// SW_CANRX_016
TEST_F(CCanRxDispatcherTest, IdentifierQueueWrapsAround) {
    ASSERT_TRUE(dispatcher_.registerId(kBrakeId));
    SReceivedFrame taken;
    std::uint8_t sequence = 0U;

    for (int cycle = 0; cycle < 3; ++cycle) {
        push(rxQueue_, makeReceived(kBrakeId, ++sequence));
        push(rxQueue_, makeReceived(kBrakeId, ++sequence));
        push(rxQueue_, makeReceived(kBrakeId, ++sequence));
        dispatcher_.step();
        for (auto expected = static_cast<std::uint8_t>(sequence - 2U); expected <= sequence; ++expected) {
            ASSERT_TRUE(dispatcher_.tryTake(kBrakeId, taken));
            EXPECT_EQ(taken.frame.data[0], expected);
        }
    }
    EXPECT_EQ(dispatcher_.discardedFrames(kBrakeId), 0U);
}

// SW_CANRX_017
TEST_F(CCanRxDispatcherTest, FullIdentifierQueueDiscardsNewFramesAndCountsThem) {
    ASSERT_TRUE(dispatcher_.registerId(kBrakeId));
    ASSERT_TRUE(dispatcher_.registerId(kLightId));
    for (std::uint8_t i = 1U; i <= 6U; ++i) {
        push(rxQueue_, makeReceived(kBrakeId, i));
    }

    dispatcher_.step();

    EXPECT_EQ(dispatcher_.discardedFrames(kBrakeId), 2U);
    EXPECT_EQ(dispatcher_.discardedFrames(kLightId), 0U);
    SReceivedFrame taken;
    for (std::uint8_t i = 1U; i <= 4U; ++i) {
        ASSERT_TRUE(dispatcher_.tryTake(kBrakeId, taken));
        EXPECT_EQ(taken.frame.data[0], i);
    }
    EXPECT_FALSE(dispatcher_.tryTake(kBrakeId, taken));
}

// SW_CANRX_017
TEST_F(CCanRxDispatcherTest, DiscardedCountOfUnregisteredIdentifierIsZero) {
    EXPECT_EQ(dispatcher_.discardedFrames(kOtherId), 0U);
    EXPECT_EQ(dispatcher_.discardedFrames(0xFFFFU), 0U);
}

// SW_CANRX_018
TEST_F(CCanRxDispatcherTest, UnregisteredFramesAreDiscardedAndCounted) {
    ASSERT_TRUE(dispatcher_.registerId(kBrakeId));
    push(rxQueue_, makeReceived(kOtherId, 1U));
    push(rxQueue_, makeReceived(0x1FFFFFFFU, 2U));  // Above every registrable identifier.
    push(rxQueue_, makeReceived(kBrakeId, 3U));

    dispatcher_.step();

    EXPECT_EQ(dispatcher_.unregisteredFrames(), 2U);
    EXPECT_EQ(dispatcher_.discardedFrames(kBrakeId), 0U);
    SReceivedFrame taken;
    ASSERT_TRUE(dispatcher_.tryTake(kBrakeId, taken));
    EXPECT_EQ(taken.frame.data[0], 3U);
}

// SW_CANRX_014
TEST(CCanRxDispatcherSchedulingTest, FrameIsUsableInTheSameCycleWhenDispatcherRunsFirst) {
    TCanRxQueue rxQueue;
    CCanRxDispatcher dispatcher(rxQueue);
    ASSERT_TRUE(dispatcher.registerId(kBrakeId));
    CFakeClock clock;
    CCyclicScheduler scheduler(clock, 20ms);
    CTakeRecorder manager(dispatcher, scheduler, kBrakeId);
    ASSERT_TRUE(scheduler.registerTask(dispatcher));
    ASSERT_TRUE(scheduler.registerTask(manager));
    const SReceivedFrame pushed = makeReceived(kBrakeId, 9U);
    push(rxQueue, pushed);

    scheduler.run();

    EXPECT_EQ(scheduler.stats().cycles, 1U);
    ASSERT_TRUE(manager.took());
    EXPECT_TRUE(sameFrame(manager.frame().frame, pushed.frame));
}

// SW_CANRX_019
TEST_F(CCanRxDispatcherTest, DoesNotAllocateWhileDispatching) {
    ASSERT_TRUE(dispatcher_.registerId(kBrakeId));
    for (std::uint8_t i = 1U; i <= 6U; ++i) {
        push(rxQueue_, makeReceived(kBrakeId, i));
    }
    push(rxQueue_, makeReceived(kOtherId, 7U));
    SReceivedFrame taken;

    const std::size_t before = allocationCount();
    dispatcher_.step();
    const bool took = dispatcher_.tryTake(kBrakeId, taken);
    const std::uint64_t discarded = dispatcher_.discardedFrames(kBrakeId);
    const std::uint64_t unregistered = dispatcher_.unregisteredFrames();
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
    EXPECT_TRUE(took);
    EXPECT_EQ(discarded, 2U);
    EXPECT_EQ(unregistered, 1U);
}
