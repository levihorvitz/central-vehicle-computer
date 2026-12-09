#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/status_reader.hpp"
#include "shared_buffer/status_writer.hpp"
#include "support/allocation_counter.hpp"

using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::CStatusReader;
using cvc::shared_buffer::CStatusWriter;
using cvc::test::allocationCount;

namespace {

// A status of the shape a manager publishes: several fields copied together.
struct SBrakeStatus {
    bool pedalPressed = false;
    std::uint16_t pressure = 0U;
};

constexpr SBrakeStatus kPressed{true, 120U};
constexpr SBrakeStatus kReleased{false, 0U};

}  // namespace

// SW_BUF_001
TEST(CStatusEntryTest, ReadReturnsPublishedValue) {
    CStatusEntry<SBrakeStatus> entry;
    CStatusWriter<SBrakeStatus> writer = entry.writer();
    const CStatusReader<SBrakeStatus> reader = entry.reader();

    writer.publish(kPressed);

    EXPECT_TRUE(reader.value().pedalPressed);
    EXPECT_EQ(reader.value().pressure, kPressed.pressure);
}

// SW_BUF_002
TEST(CStatusEntryTest, PublishReplacesPreviousValue) {
    CStatusEntry<SBrakeStatus> entry;
    CStatusWriter<SBrakeStatus> writer = entry.writer();
    const CStatusReader<SBrakeStatus> reader = entry.reader();
    writer.publish(kPressed);

    writer.publish(kReleased);

    EXPECT_FALSE(reader.value().pedalPressed);
    EXPECT_EQ(reader.value().pressure, kReleased.pressure);
}

// SW_BUF_003
TEST(CStatusEntryTest, ReadingDoesNotChangeTheEntry) {
    CStatusEntry<SBrakeStatus> entry;
    CStatusWriter<SBrakeStatus> writer = entry.writer();
    const CStatusReader<SBrakeStatus> first = entry.reader();
    const CStatusReader<SBrakeStatus> second = entry.reader();
    writer.publish(kPressed);

    const SBrakeStatus firstValue = first.value();
    const SBrakeStatus secondValue = second.value();
    const bool hasValue = first.hasValue();
    const std::uint64_t count = second.publishCount();

    EXPECT_TRUE(firstValue.pedalPressed);
    EXPECT_TRUE(secondValue.pedalPressed);
    EXPECT_EQ(firstValue.pressure, secondValue.pressure);
    EXPECT_TRUE(hasValue);
    EXPECT_EQ(count, 1U);
    EXPECT_TRUE(first.value().pedalPressed);
    EXPECT_EQ(first.publishCount(), 1U);
}

// SW_BUF_004
TEST(CStatusEntryTest, HasNoValueBeforeFirstPublish) {
    const CStatusEntry<SBrakeStatus> entry;

    EXPECT_FALSE(entry.reader().hasValue());
}

// SW_BUF_004
TEST(CStatusEntryTest, ReadBeforeFirstPublishReturnsInitialValue) {
    const CStatusEntry<SBrakeStatus> entry(kPressed);
    const CStatusReader<SBrakeStatus> reader = entry.reader();

    EXPECT_FALSE(reader.hasValue());
    EXPECT_TRUE(reader.value().pedalPressed);
    EXPECT_EQ(reader.value().pressure, kPressed.pressure);
}

// SW_BUF_004
TEST(CStatusEntryTest, HasValueAfterPublishingTheInitialValue) {
    CStatusEntry<SBrakeStatus> entry(kReleased);
    CStatusWriter<SBrakeStatus> writer = entry.writer();

    writer.publish(kReleased);

    EXPECT_TRUE(entry.reader().hasValue());
}

// SW_BUF_005
TEST(CStatusEntryTest, CountsEveryPublish) {
    CStatusEntry<SBrakeStatus> entry;
    CStatusWriter<SBrakeStatus> writer = entry.writer();
    const CStatusReader<SBrakeStatus> reader = entry.reader();
    EXPECT_EQ(reader.publishCount(), 0U);

    writer.publish(kPressed);
    writer.publish(kPressed);  // The same value still counts.
    writer.publish(kReleased);

    EXPECT_EQ(reader.publishCount(), 3U);
}

// SW_BUF_007
TEST(CStatusEntryTest, DoesNotAllocate) {
    CStatusEntry<SBrakeStatus> entry;

    const std::size_t before = allocationCount();
    CStatusWriter<SBrakeStatus> writer = entry.writer();
    const CStatusReader<SBrakeStatus> reader = entry.reader();
    writer.publish(kPressed);
    const bool pressed = reader.value().pedalPressed;
    const bool hasValue = reader.hasValue();
    const std::uint64_t count = reader.publishCount();
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
    EXPECT_TRUE(pressed);
    EXPECT_TRUE(hasValue);
    EXPECT_EQ(count, 1U);
}

// SW_BUF_008: a reader has no publish(), and a writer cannot be copied, so the one writer cannot be duplicated.
TEST(CStatusEntryTest, AccessIsSplitIntoOneWriterAndReaders) {
    EXPECT_FALSE(std::is_copy_constructible_v<CStatusWriter<SBrakeStatus>>);
    EXPECT_FALSE(std::is_copy_assignable_v<CStatusWriter<SBrakeStatus>>);
    EXPECT_TRUE(std::is_copy_constructible_v<CStatusReader<SBrakeStatus>>);
}

// SW_BUF_008
TEST(CStatusEntryTest, MovingTheWriterHandsTheAccessOver) {
    CStatusEntry<SBrakeStatus> entry;
    CStatusWriter<SBrakeStatus> first = entry.writer();

    CStatusWriter<SBrakeStatus> second = std::move(first);
    second.publish(kPressed);

    EXPECT_TRUE(entry.reader().value().pedalPressed);
    EXPECT_EQ(entry.reader().publishCount(), 1U);
}

// SW_BUF_008
TEST(CStatusEntryTest, ManyReadersSeeTheSamePublish) {
    CStatusEntry<SBrakeStatus> entry;
    CStatusWriter<SBrakeStatus> writer = entry.writer();
    const CStatusReader<SBrakeStatus> lighting = entry.reader();
    const CStatusReader<SBrakeStatus> doors = entry.reader();

    writer.publish(kPressed);

    EXPECT_TRUE(lighting.value().pedalPressed);
    EXPECT_TRUE(doors.value().pedalPressed);
}

// SW_BUF_008
TEST(CStatusEntryTest, ASecondWriterIsAProgrammingError) {
#ifdef NDEBUG
    GTEST_SKIP() << "the check is an assert";
#else
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    CStatusEntry<SBrakeStatus> entry;
    CStatusWriter<SBrakeStatus> writer = entry.writer();

    EXPECT_DEATH({ CStatusWriter<SBrakeStatus> second = entry.writer(); }, "one writer");
    writer.publish(kPressed);
#endif
}

// A default-constructed reader is not connected; it is filled in later, as in an array of readers.
TEST(CStatusEntryTest, ADefaultReaderIsNotConnected) {
    const CStatusEntry<SBrakeStatus> entry;
    CStatusReader<SBrakeStatus> reader;
    EXPECT_FALSE(reader.isConnected());

    reader = entry.reader();

    EXPECT_TRUE(reader.isConnected());
}
