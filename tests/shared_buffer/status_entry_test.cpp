#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

#include "shared_buffer/status_entry.hpp"
#include "support/allocation_counter.hpp"

using cvc::shared_buffer::CStatusEntry;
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

    entry.publish(kPressed);

    EXPECT_TRUE(entry.value().pedalPressed);
    EXPECT_EQ(entry.value().pressure, kPressed.pressure);
}

// SW_BUF_002
TEST(CStatusEntryTest, PublishReplacesPreviousValue) {
    CStatusEntry<SBrakeStatus> entry;
    entry.publish(kPressed);

    entry.publish(kReleased);

    EXPECT_FALSE(entry.value().pedalPressed);
    EXPECT_EQ(entry.value().pressure, kReleased.pressure);
}

// SW_BUF_003
TEST(CStatusEntryTest, ReadingDoesNotChangeTheEntry) {
    CStatusEntry<SBrakeStatus> entry;
    entry.publish(kPressed);

    const SBrakeStatus first = entry.value();
    const SBrakeStatus second = entry.value();
    const bool hasValue = entry.hasValue();
    const std::uint64_t count = entry.publishCount();

    EXPECT_TRUE(first.pedalPressed);
    EXPECT_TRUE(second.pedalPressed);
    EXPECT_EQ(first.pressure, second.pressure);
    EXPECT_TRUE(hasValue);
    EXPECT_EQ(count, 1U);
    EXPECT_TRUE(entry.value().pedalPressed);
    EXPECT_EQ(entry.publishCount(), 1U);
}

// SW_BUF_004
TEST(CStatusEntryTest, HasNoValueBeforeFirstPublish) {
    const CStatusEntry<SBrakeStatus> entry;

    EXPECT_FALSE(entry.hasValue());
}

// SW_BUF_004
TEST(CStatusEntryTest, ReadBeforeFirstPublishReturnsInitialValue) {
    const CStatusEntry<SBrakeStatus> entry(kPressed);

    EXPECT_FALSE(entry.hasValue());
    EXPECT_TRUE(entry.value().pedalPressed);
    EXPECT_EQ(entry.value().pressure, kPressed.pressure);
}

// SW_BUF_004
TEST(CStatusEntryTest, HasValueAfterPublishingTheInitialValue) {
    CStatusEntry<SBrakeStatus> entry(kReleased);

    entry.publish(kReleased);

    EXPECT_TRUE(entry.hasValue());
}

// SW_BUF_005
TEST(CStatusEntryTest, CountsEveryPublish) {
    CStatusEntry<SBrakeStatus> entry;
    EXPECT_EQ(entry.publishCount(), 0U);

    entry.publish(kPressed);
    entry.publish(kPressed);  // The same value still counts.
    entry.publish(kReleased);

    EXPECT_EQ(entry.publishCount(), 3U);
}

// SW_BUF_007
TEST(CStatusEntryTest, DoesNotAllocate) {
    CStatusEntry<SBrakeStatus> entry;

    const std::size_t before = allocationCount();
    entry.publish(kPressed);
    const bool pressed = entry.value().pedalPressed;
    const bool hasValue = entry.hasValue();
    const std::uint64_t count = entry.publishCount();
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
    EXPECT_TRUE(pressed);
    EXPECT_TRUE(hasValue);
    EXPECT_EQ(count, 1U);
}
