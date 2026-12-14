#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#include "shared_buffer/event_entry.hpp"
#include "shared_buffer/event_reader.hpp"
#include "shared_buffer/event_writer.hpp"
#include "support/allocation_counter.hpp"

using cvc::shared_buffer::CEventEntry;
using cvc::shared_buffer::CEventReader;
using cvc::shared_buffer::CEventWriter;
using cvc::test::allocationCount;

namespace {

// An event that carries a value, so the order of the events can be checked.
struct SRequest {
    std::uint32_t number = 0U;
};

constexpr std::size_t kCapacity = 4U;
constexpr std::size_t kMaxReaders = 3U;

using TEntry = CEventEntry<SRequest, kCapacity, kMaxReaders>;

}  // namespace

// SW_BUF_009
TEST(CEventEntryTest, AReaderTakesTheEventsInTheOrderPublished) {
    TEntry entry;
    CEventWriter<SRequest> writer = entry.writer();
    CEventReader<SRequest> reader = entry.reader();

    writer.publish(SRequest{1U});
    writer.publish(SRequest{2U});
    writer.publish(SRequest{3U});

    SRequest taken;
    ASSERT_TRUE(reader.tryTake(taken));
    EXPECT_EQ(taken.number, 1U);
    ASSERT_TRUE(reader.tryTake(taken));
    EXPECT_EQ(taken.number, 2U);
    ASSERT_TRUE(reader.tryTake(taken));
    EXPECT_EQ(taken.number, 3U);
    EXPECT_FALSE(reader.tryTake(taken));
}

// SW_BUF_009
TEST(CEventEntryTest, AnEventIsTakenOnce) {
    TEntry entry;
    CEventWriter<SRequest> writer = entry.writer();
    CEventReader<SRequest> reader = entry.reader();
    writer.publish(SRequest{1U});

    SRequest taken;
    ASSERT_TRUE(reader.tryTake(taken));

    EXPECT_FALSE(reader.tryTake(taken));
}

// SW_BUF_009
TEST(CEventEntryTest, NothingToTakeBeforeThePublish) {
    TEntry entry;
    CEventReader<SRequest> reader = entry.reader();

    SRequest taken;
    EXPECT_FALSE(reader.tryTake(taken));
}

// SW_BUF_009: the positions wrap around the capacity.
TEST(CEventEntryTest, KeepsTheOrderAcrossManyPublishes) {
    TEntry entry;
    CEventWriter<SRequest> writer = entry.writer();
    CEventReader<SRequest> reader = entry.reader();

    for (std::uint32_t number = 1U; number <= 3U * kCapacity; ++number) {
        writer.publish(SRequest{number});
        SRequest taken;
        ASSERT_TRUE(reader.tryTake(taken));
        EXPECT_EQ(taken.number, number);
    }
    EXPECT_EQ(reader.missedEvents(), 0U);
}

// SW_BUF_010
TEST(CEventEntryTest, EveryReaderTakesEveryEventAtItsOwnPace) {
    TEntry entry;
    CEventWriter<SRequest> writer = entry.writer();
    CEventReader<SRequest> first = entry.reader();
    CEventReader<SRequest> second = entry.reader();
    writer.publish(SRequest{1U});

    SRequest taken;
    ASSERT_TRUE(first.tryTake(taken));
    EXPECT_EQ(taken.number, 1U);
    writer.publish(SRequest{2U});
    ASSERT_TRUE(first.tryTake(taken));
    EXPECT_EQ(taken.number, 2U);
    EXPECT_FALSE(first.tryTake(taken));

    // The second reader takes both later, unaffected by the first.
    ASSERT_TRUE(second.tryTake(taken));
    EXPECT_EQ(taken.number, 1U);
    ASSERT_TRUE(second.tryTake(taken));
    EXPECT_EQ(taken.number, 2U);
    EXPECT_FALSE(second.tryTake(taken));
}

// SW_BUF_010
TEST(CEventEntryTest, ANewReaderTakesOnlyLaterEvents) {
    TEntry entry;
    CEventWriter<SRequest> writer = entry.writer();
    writer.publish(SRequest{1U});

    CEventReader<SRequest> reader = entry.reader();
    writer.publish(SRequest{2U});

    SRequest taken;
    ASSERT_TRUE(reader.tryTake(taken));
    EXPECT_EQ(taken.number, 2U);
    EXPECT_FALSE(reader.tryTake(taken));
}

// SW_BUF_010
TEST(CEventEntryTest, GivesAtMostTheMaximumNumberOfReaders) {
    TEntry entry;
    CEventReader<SRequest> first = entry.reader();
    CEventReader<SRequest> second = entry.reader();
    CEventReader<SRequest> third = entry.reader();

    const CEventReader<SRequest> fourth = entry.reader();

    EXPECT_TRUE(first.isConnected());
    EXPECT_TRUE(second.isConnected());
    EXPECT_TRUE(third.isConnected());
    EXPECT_FALSE(fourth.isConnected());
    EXPECT_EQ(entry.readerCount(), kMaxReaders);
}

// SW_BUF_011
TEST(CEventEntryTest, AReaderThatFellBehindCountsTheMissedEvents) {
    TEntry entry;
    CEventWriter<SRequest> writer = entry.writer();
    CEventReader<SRequest> reader = entry.reader();

    for (std::uint32_t number = 1U; number <= kCapacity + 2U; ++number) {
        writer.publish(SRequest{number});  // Never waits for the reader.
    }

    SRequest taken;
    ASSERT_TRUE(reader.tryTake(taken));
    EXPECT_EQ(taken.number, 3U);  // Events 1 and 2 were overwritten.
    EXPECT_EQ(reader.missedEvents(), 2U);
    for (std::uint32_t number = 4U; number <= kCapacity + 2U; ++number) {
        ASSERT_TRUE(reader.tryTake(taken));
        EXPECT_EQ(taken.number, number);
    }
    EXPECT_FALSE(reader.tryTake(taken));
    EXPECT_EQ(reader.missedEvents(), 2U);
}

// SW_BUF_011
TEST(CEventEntryTest, ASlowReaderDoesNotAffectTheOthers) {
    TEntry entry;
    CEventWriter<SRequest> writer = entry.writer();
    CEventReader<SRequest> fast = entry.reader();
    CEventReader<SRequest> slow = entry.reader();

    SRequest taken;
    for (std::uint32_t number = 1U; number <= kCapacity + 1U; ++number) {
        writer.publish(SRequest{number});
        ASSERT_TRUE(fast.tryTake(taken));
        EXPECT_EQ(taken.number, number);
    }

    EXPECT_EQ(fast.missedEvents(), 0U);
    ASSERT_TRUE(slow.tryTake(taken));
    EXPECT_EQ(taken.number, 2U);
    EXPECT_EQ(slow.missedEvents(), 1U);
}

// SW_BUF_007
TEST(CEventEntryTest, DoesNotAllocate) {
    TEntry entry;

    const std::size_t before = allocationCount();
    CEventWriter<SRequest> writer = entry.writer();
    CEventReader<SRequest> reader = entry.reader();
    writer.publish(SRequest{1U});
    SRequest taken;
    const bool tookOne = reader.tryTake(taken);
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
    EXPECT_TRUE(tookOne);
}

// SW_BUF_012: neither access can be copied, so the one writer and each reader's position stay single.
TEST(CEventEntryTest, AccessCannotBeCopied) {
    EXPECT_FALSE(std::is_copy_constructible_v<CEventWriter<SRequest>>);
    EXPECT_FALSE(std::is_copy_assignable_v<CEventWriter<SRequest>>);
    EXPECT_FALSE(std::is_copy_constructible_v<CEventReader<SRequest>>);
    EXPECT_FALSE(std::is_copy_assignable_v<CEventReader<SRequest>>);
}

// SW_BUF_012
TEST(CEventEntryTest, MovingTheAccessHandsItOver) {
    TEntry entry;
    CEventWriter<SRequest> firstWriter = entry.writer();
    CEventReader<SRequest> firstReader = entry.reader();

    CEventWriter<SRequest> writer = std::move(firstWriter);
    CEventReader<SRequest> reader = std::move(firstReader);
    writer.publish(SRequest{7U});

    EXPECT_FALSE(firstReader.isConnected());  // NOLINT(bugprone-use-after-move): checks the moved-from state.
    SRequest taken;
    ASSERT_TRUE(reader.tryTake(taken));
    EXPECT_EQ(taken.number, 7U);
}

// SW_BUF_012
TEST(CEventEntryTest, ASecondWriterIsAProgrammingError) {
#ifdef NDEBUG
    GTEST_SKIP() << "the check is an assert";
#else
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    TEntry entry;
    CEventWriter<SRequest> writer = entry.writer();

    EXPECT_DEATH({ CEventWriter<SRequest> second = entry.writer(); }, "one writer");
    writer.publish(SRequest{1U});
#endif
}

TEST(CEventEntryTest, ADefaultReaderIsNotConnected) {
    const CEventReader<SRequest> reader;

    EXPECT_FALSE(reader.isConnected());
}
