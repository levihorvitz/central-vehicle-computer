#include <chrono>
#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

#include "fakes/fake_clock.hpp"
#include "faults/fault_severity.hpp"
#include "managers/health_counters.hpp"
#include "managers/health_monitor.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"
#include "support/allocation_counter.hpp"
#include "support/fault_severities.hpp"

using namespace std::chrono_literals;
using cvc::faults::EFaultSeverity;
using cvc::managers::CHealthMonitor;
using cvc::managers::IHealthCounters;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::SUnitFaults;
using cvc::test::allocationCount;
using cvc::test::CFakeClock;

namespace {

class CFakeHealthCounters final : public IHealthCounters {
public:
    std::uint64_t overrunCount = 0U;
    std::uint64_t lossCount = 0U;
    bool lost = false;
    bool off = false;

    std::uint64_t overruns() const noexcept override { return overrunCount; }
    std::uint64_t receiveLosses() const noexcept override { return lossCount; }
    bool interfaceLost() const noexcept override { return lost; }
    bool busOff() const noexcept override { return off; }
};

class CHealthMonitorTest : public ::testing::Test {
protected:
    void SetUp() override { ASSERT_TRUE(monitor_.init()); }

    // Runs one cycle every 20 ms for the given time, the first one now.
    void runFor(std::chrono::milliseconds duration) {
        for (std::chrono::milliseconds elapsed{0}; elapsed <= duration; elapsed += 20ms) {
            monitor_.step();
            clock_.advance(20ms);
        }
    }

    CFakeClock clock_;
    CFakeHealthCounters counters_;
    CStatusEntry<SUnitFaults> faults_;
    cvc::shared_buffer::TClearFaultsRequests clearRequests_;
    cvc::shared_buffer::CEventWriter<cvc::shared_buffer::SClearFaultsRequest> clearRequestsWriter_ =
        clearRequests_.writer();
    CHealthMonitor monitor_{clock_, counters_, faults_.writer(), clearRequests_.reader()};
    const bool severitiesSet_ = monitor_.setFaultSeverities(
        cvc::test::unitSeverities(cvc::faults::EFaultSeverity::kInfo, cvc::faults::EFaultSeverity::kInfo,
                                  {cvc::faults::EFaultSeverity::kCritical, cvc::faults::EFaultSeverity::kDegraded,
                                   cvc::faults::EFaultSeverity::kWarning, cvc::faults::EFaultSeverity::kWarning,
                                   cvc::faults::EFaultSeverity::kCritical}));
};

}  // namespace

// SW_HLT_004
TEST_F(CHealthMonitorTest, PublishesNoFaultWhenHealthy) {
    runFor(2s);

    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);
    EXPECT_FALSE(faults_.reader().value().highestSeverity.has_value());
    EXPECT_TRUE(faults_.reader().value().powerOnBitPassed);
}

// SW_HLT_001
TEST_F(CHealthMonitorTest, ALostInterfaceIsACriticalFault) {
    counters_.lost = true;

    runFor(60ms);

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CHealthMonitor::kInterfaceLost);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kCritical);
}

// SW_HLT_008
TEST_F(CHealthMonitorTest, ABusOffIsACriticalFaultConfirmedAfter60ms) {
    counters_.off = true;
    runFor(40ms);
    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);  // Not confirmed yet.

    runFor(40ms);

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CHealthMonitor::kBusOff);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kCritical);
}

// SW_HLT_008, SW_FLT_004: the controller restarted, but a Critical fault stays until a clear or a restart.
TEST_F(CHealthMonitorTest, TheBusOffFaultStaysAfterTheControllerRestarts) {
    counters_.off = true;
    runFor(100ms);
    counters_.off = false;

    runFor(2s);

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CHealthMonitor::kBusOff);
}

// SW_HLT_008: shorter than the confirmation time, a bus-off is not a fault (SYS_FAULT_002).
TEST_F(CHealthMonitorTest, ABusOffShorterThan60msIsNotAFault) {
    counters_.off = true;
    runFor(20ms);
    counters_.off = false;

    runFor(200ms);

    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);
}

// SW_HLT_002
TEST_F(CHealthMonitorTest, FiveOverrunsInASecondAreADegradedFault) {
    counters_.overrunCount = 5U;

    runFor(1100ms);  // The window ends at 1 s; the fault is confirmed 60 ms later.

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CHealthMonitor::kOverruns);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kDegraded);
}

// SW_HLT_002
TEST_F(CHealthMonitorTest, FourOverrunsInASecondAreNotAFault) {
    counters_.overrunCount = 4U;

    runFor(1100ms);

    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);
}

// SW_HLT_002
TEST_F(CHealthMonitorTest, OverrunsBeforeInitDoNotCount) {
    counters_.overrunCount = 10U;
    ASSERT_TRUE(monitor_.init());

    runFor(1100ms);

    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);
}

// SW_HLT_002
TEST_F(CHealthMonitorTest, TheOverrunFaultClearsAfterAQuietSecond) {
    counters_.overrunCount = 5U;
    runFor(1100ms);
    ASSERT_NE(faults_.reader().value().activeFaults, 0U);

    runFor(2s);  // The next window has no overruns; the fault clears 1 s after that.

    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);
}

// SW_HLT_003
TEST_F(CHealthMonitorTest, ALostReceivedFrameIsAWarning) {
    counters_.lossCount = 1U;

    runFor(1100ms);

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CHealthMonitor::kReceiveLosses);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kWarning);
    EXPECT_TRUE(hasActiveSeverity(faults_.reader().value(), EFaultSeverity::kWarning));
}

// SW_HLT_005
TEST_F(CHealthMonitorTest, DoesNotAllocateWhileRunningACycle) {
    counters_.lost = true;

    const std::size_t before = allocationCount();
    runFor(1100ms);
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
}

// ADR 0020, ADR 0022: a monitor given a reader beyond the entry's reader places fails at start-up.
TEST(CHealthMonitorStartUpTest, InitFailsWithoutAConnectedClearRequestsReader) {
    CFakeClock clock;
    CFakeHealthCounters counters;
    CStatusEntry<SUnitFaults> faults;
    CHealthMonitor monitor{clock, counters, faults.writer(),
                           cvc::shared_buffer::CEventReader<cvc::shared_buffer::SClearFaultsRequest>{}};
    ASSERT_TRUE(monitor.setFaultSeverities(cvc::faults::SUnitFaultSeverities{}));

    EXPECT_FALSE(monitor.init());
}

// ADR 0020, ADR 0023: a monitor is initialised only once its fault severities are set.
TEST(CHealthMonitorStartUpTest, InitFailsWithoutFaultSeverities) {
    CFakeClock clock;
    CFakeHealthCounters counters;
    CStatusEntry<SUnitFaults> faults;
    cvc::shared_buffer::TClearFaultsRequests clearRequests;
    CHealthMonitor monitor{clock, counters, faults.writer(), clearRequests.reader()};

    EXPECT_FALSE(monitor.init());
}

// SW_HLT_007
TEST_F(CHealthMonitorTest, ARejectedConfigurationIsAWarningFaultForTheRun) {
    monitor_.reportInvalidConfiguration();
    runFor(40ms);
    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);  // Not confirmed yet.

    runFor(40ms);

    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CHealthMonitor::kInvalidConfiguration);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kWarning);
    clearRequestsWriter_.publish(cvc::shared_buffer::SClearFaultsRequest{});
    runFor(100ms);
    EXPECT_EQ(faults_.reader().value().activeFaults, 1U << CHealthMonitor::kInvalidConfiguration);  // Still true.
}

// SW_HLT_006
TEST_F(CHealthMonitorTest, ClearingFaultsMakesTheLatchedInterfaceFaultInactive) {
    counters_.lost = true;
    runFor(60ms);
    ASSERT_NE(faults_.reader().value().activeFaults, 0U);
    counters_.lost = false;
    runFor(2s);
    ASSERT_NE(faults_.reader().value().activeFaults, 0U);  // Critical: latched.

    clearRequestsWriter_.publish(cvc::shared_buffer::SClearFaultsRequest{});
    runFor(20ms);

    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);
}
