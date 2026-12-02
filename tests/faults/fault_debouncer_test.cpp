#include <chrono>
#include <cstddef>

#include <gtest/gtest.h>

#include "core/clock.hpp"
#include "faults/fault_debouncer.hpp"
#include "support/allocation_counter.hpp"

using namespace std::chrono_literals;
using cvc::core::TDuration;
using cvc::core::TTimePoint;
using cvc::faults::CFaultDebouncer;
using cvc::test::allocationCount;

namespace {

const TTimePoint kStart = TTimePoint{} + 1s;
constexpr TDuration kCycle = 20ms;

class CFaultDebouncerTest : public ::testing::Test {
protected:
    // Checks the condition once per cycle from now_ until now_ + duration, both included.
    void checkFor(TDuration duration, bool conditionPresent) {
        const TTimePoint end = now_ + duration;
        for (; now_ <= end; now_ += kCycle) {
            fault_.update(conditionPresent, now_);
        }
        now_ -= kCycle;  // now_ is the time of the last check.
    }

    void checkAt(TTimePoint at, bool conditionPresent) {
        now_ = at;
        fault_.update(conditionPresent, now_);
    }

    CFaultDebouncer fault_;
    TTimePoint now_ = kStart;
};

}  // namespace

// SW_FLT_002
TEST_F(CFaultDebouncerTest, IsInactiveAfterReset) {
    fault_.reset(false);

    EXPECT_FALSE(fault_.isActive());
}

// SW_FLT_002
TEST_F(CFaultDebouncerTest, BecomesActiveWhenTheConditionLasts60ms) {
    fault_.reset(false);

    checkAt(kStart, true);
    checkAt(kStart + 40ms, true);
    EXPECT_FALSE(fault_.isActive());
    checkAt(kStart + 59ms, true);
    EXPECT_FALSE(fault_.isActive());
    checkAt(kStart + 60ms, true);
    EXPECT_TRUE(fault_.isActive());
}

// SW_FLT_002
TEST_F(CFaultDebouncerTest, AnAbsentCheckRestartsTheConfirmation) {
    fault_.reset(false);

    checkAt(kStart, true);
    checkAt(kStart + 40ms, false);
    checkAt(kStart + 60ms, true);
    checkAt(kStart + 100ms, true);
    EXPECT_FALSE(fault_.isActive());
    checkAt(kStart + 120ms, true);
    EXPECT_TRUE(fault_.isActive());
}

// SW_FLT_002
TEST_F(CFaultDebouncerTest, ConfirmationUsesElapsedTimeNotChecks) {
    fault_.reset(false);

    checkAt(kStart, true);
    checkAt(kStart + 60ms, true);  // Skipped cycles in between (SW_SCHED_006).

    EXPECT_TRUE(fault_.isActive());
}

// SW_FLT_003
TEST_F(CFaultDebouncerTest, ClearsWhenTheConditionIsAbsentFor1s) {
    fault_.reset(false);
    checkFor(60ms, true);
    ASSERT_TRUE(fault_.isActive());
    const TTimePoint firstAbsent = now_ + kCycle;

    checkAt(firstAbsent, false);
    checkAt(firstAbsent + 999ms, false);
    EXPECT_TRUE(fault_.isActive());
    checkAt(firstAbsent + 1s, false);
    EXPECT_FALSE(fault_.isActive());
}

// SW_FLT_003
TEST_F(CFaultDebouncerTest, APresentCheckRestartsTheClearing) {
    fault_.reset(false);
    checkFor(60ms, true);
    const TTimePoint firstAbsent = now_ + kCycle;

    checkAt(firstAbsent, false);
    checkAt(firstAbsent + 500ms, true);
    checkAt(firstAbsent + 520ms, false);
    checkAt(firstAbsent + 1s, false);
    EXPECT_TRUE(fault_.isActive());
    checkAt(firstAbsent + 1520ms, false);
    EXPECT_FALSE(fault_.isActive());
}

// SW_FLT_002 SW_FLT_003
TEST_F(CFaultDebouncerTest, NeedsANewConfirmationAfterClearing) {
    fault_.reset(false);
    checkFor(60ms, true);
    checkAt(now_ + kCycle, false);
    checkAt(now_ + 1s, false);
    ASSERT_FALSE(fault_.isActive());

    checkAt(now_ + kCycle, true);
    EXPECT_FALSE(fault_.isActive());
    checkAt(now_ + 60ms, true);
    EXPECT_TRUE(fault_.isActive());
}

// SW_FLT_004
TEST_F(CFaultDebouncerTest, ALatchingFaultStaysActive) {
    fault_.reset(true);
    checkFor(60ms, true);
    ASSERT_TRUE(fault_.isActive());

    checkAt(now_ + kCycle, false);
    checkAt(now_ + 10s, false);

    EXPECT_TRUE(fault_.isActive());
}

// SW_FLT_004
TEST_F(CFaultDebouncerTest, ResetMakesALatchedFaultInactive) {
    fault_.reset(true);
    checkFor(60ms, true);
    ASSERT_TRUE(fault_.isActive());

    fault_.reset(true);

    EXPECT_FALSE(fault_.isActive());
}

// SW_FLT_004
TEST_F(CFaultDebouncerTest, ALatchingFaultAlsoNeeds60msToBecomeActive) {
    fault_.reset(true);

    checkAt(kStart, true);
    checkAt(kStart + 40ms, true);

    EXPECT_FALSE(fault_.isActive());
}

// SW_FLT_005
TEST_F(CFaultDebouncerTest, DoesNotAllocate) {
    fault_.reset(false);

    const std::size_t before = allocationCount();
    checkFor(2s, true);
    checkFor(2s, false);
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
}
