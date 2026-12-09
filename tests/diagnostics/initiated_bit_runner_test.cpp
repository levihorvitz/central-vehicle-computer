#include <chrono>
#include <cstddef>

#include <gtest/gtest.h>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/e2e_receiver.hpp"
#include "comm/interface_status.hpp"
#include "comm/message_codec.hpp"
#include "diagnostics/initiated_bit.hpp"
#include "diagnostics/initiated_bit_runner.hpp"
#include "fakes/fake_can_bus.hpp"
#include "fakes/fake_clock.hpp"
#include "faults/bit_status.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"
#include "support/allocation_counter.hpp"

using namespace std::chrono_literals;
using cvc::comm::CE2eReceiver;
using cvc::comm::CInterfaceStatus;
using cvc::comm::EBitTarget;
using cvc::comm::EBusMode;
using cvc::comm::EE2eResult;
using cvc::comm::EOpenResult;
using cvc::comm::SBitRequest;
using cvc::comm::SCanFrame;
using cvc::diagnostics::CInitiatedBitRunner;
using cvc::diagnostics::EInitiatedBitResult;
using cvc::diagnostics::EInitiatedBitStart;
using cvc::faults::EBitStatus;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::CStatusWriter;
using cvc::shared_buffer::SUnitFaults;
using cvc::test::allocationCount;
using cvc::test::CFakeCanBus;
using cvc::test::CFakeClock;

namespace {

class CInitiatedBitRunnerTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(bus_.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
        ASSERT_TRUE(runner_.addUnit(EBitTarget::kEngine, engine_.reader()));
        ASSERT_TRUE(runner_.addUnit(EBitTarget::kDoors, doors_.reader()));
        ASSERT_TRUE(runner_.init());
        report(engineWriter_, EBitStatus::kPassed);
        report(doorsWriter_, EBitStatus::kPassed);
    }

    static void report(CStatusWriter<SUnitFaults>& faultsWriter, EBitStatus status, bool silent = false) {
        SUnitFaults faults;
        faults.powerOnBitPassed = true;
        faults.bitStatus = status;
        faults.silenceFaultActive = silent;
        faultsWriter.publish(faults);
    }

    // Runs one cycle, 20 ms after the last, and returns the unit BIT_REQUEST named.
    EBitTarget runCycle() {
        clock_.advance(20ms);
        runner_.step();
        SCanFrame frame;
        EXPECT_TRUE(bus_.takeTransmitted(frame));
        EXPECT_EQ(frame.id, SBitRequest::kId);
        EXPECT_EQ(receiver_.check(frame.data), EE2eResult::kOk);
        SBitRequest request;
        cvc::comm::decode(frame.data, request);
        return request.bitTarget.value_or(EBitTarget::kNone);
    }

    CFakeClock clock_;
    CFakeCanBus bus_{clock_};
    CInterfaceStatus interfaceStatus_;
    CStatusEntry<SUnitFaults> engine_;
    CStatusEntry<SUnitFaults> doors_;
    CStatusWriter<SUnitFaults> engineWriter_ = engine_.writer();
    CStatusWriter<SUnitFaults> doorsWriter_ = doors_.writer();
    CInitiatedBitRunner runner_{clock_, bus_, interfaceStatus_};
    CE2eReceiver receiver_{SBitRequest::kId};
};

}  // namespace

// SW_IBIT_001
TEST_F(CInitiatedBitRunnerTest, NamesNoUnitWhenIdle) {
    EXPECT_EQ(runCycle(), EBitTarget::kNone);
    EXPECT_EQ(runCycle(), EBitTarget::kNone);
}

// SW_IBIT_001
TEST_F(CInitiatedBitRunnerTest, NamesTheUnitUntilItReportsRunning) {
    ASSERT_EQ(runner_.start(EBitTarget::kDoors), EInitiatedBitStart::kStarted);

    EXPECT_EQ(runCycle(), EBitTarget::kDoors);
    EXPECT_EQ(runCycle(), EBitTarget::kDoors);

    report(doorsWriter_, EBitStatus::kRunning);
    EXPECT_EQ(runCycle(), EBitTarget::kNone);
}

// SW_IBIT_002
TEST_F(CInitiatedBitRunnerTest, TheResultIsTheStatusAfterRunning) {
    ASSERT_EQ(runner_.start(EBitTarget::kEngine), EInitiatedBitStart::kStarted);
    static_cast<void>(runCycle());
    report(engineWriter_, EBitStatus::kRunning);
    static_cast<void>(runCycle());
    EInitiatedBitResult result = EInitiatedBitResult::kNoResponse;
    EXPECT_FALSE(runner_.takeResult(result));

    report(engineWriter_, EBitStatus::kFailed);
    static_cast<void>(runCycle());

    ASSERT_TRUE(runner_.takeResult(result));
    EXPECT_EQ(result, EInitiatedBitResult::kFailed);
    EXPECT_FALSE(runner_.takeResult(result));  // Given once.
}

// SW_IBIT_002
TEST_F(CInitiatedBitRunnerTest, APassedSelfTestPasses) {
    ASSERT_EQ(runner_.start(EBitTarget::kEngine), EInitiatedBitStart::kStarted);
    report(engineWriter_, EBitStatus::kRunning);
    static_cast<void>(runCycle());
    report(engineWriter_, EBitStatus::kPassed);
    static_cast<void>(runCycle());

    EInitiatedBitResult result = EInitiatedBitResult::kNoResponse;
    ASSERT_TRUE(runner_.takeResult(result));
    EXPECT_EQ(result, EInitiatedBitResult::kPassed);
}

// SW_IBIT_002
TEST_F(CInitiatedBitRunnerTest, TheOldPassedStatusIsNotTheResult) {
    ASSERT_EQ(runner_.start(EBitTarget::kEngine), EInitiatedBitStart::kStarted);

    for (int cycle = 0; cycle < 10; ++cycle) {
        static_cast<void>(runCycle());  // Still Passed from the power-on self-test.
    }

    EInitiatedBitResult result = EInitiatedBitResult::kNoResponse;
    EXPECT_FALSE(runner_.takeResult(result));
}

// SW_IBIT_003
TEST_F(CInitiatedBitRunnerTest, NoRunningWithinTheTimeoutIsNoResponse) {
    ASSERT_EQ(runner_.start(EBitTarget::kEngine), EInitiatedBitStart::kStarted);
    EInitiatedBitResult result = EInitiatedBitResult::kPassed;
    for (int cycle = 0; cycle < 44; ++cycle) {  // 880 ms.
        static_cast<void>(runCycle());
    }
    EXPECT_FALSE(runner_.takeResult(result));

    static_cast<void>(runCycle());  // 900 ms.

    ASSERT_TRUE(runner_.takeResult(result));
    EXPECT_EQ(result, EInitiatedBitResult::kNoResponse);
}

// SW_IBIT_003
TEST_F(CInitiatedBitRunnerTest, NoEndWithinTheTimeoutIsNoResponse) {
    ASSERT_EQ(runner_.start(EBitTarget::kEngine), EInitiatedBitStart::kStarted);
    report(engineWriter_, EBitStatus::kRunning);
    for (int cycle = 0; cycle < 45; ++cycle) {
        static_cast<void>(runCycle());
    }

    EInitiatedBitResult result = EInitiatedBitResult::kPassed;
    ASSERT_TRUE(runner_.takeResult(result));
    EXPECT_EQ(result, EInitiatedBitResult::kNoResponse);
}

// SW_IBIT_003
TEST_F(CInitiatedBitRunnerTest, ASilentUnitIsNoResponse) {
    ASSERT_EQ(runner_.start(EBitTarget::kEngine), EInitiatedBitStart::kStarted);
    report(engineWriter_, EBitStatus::kRunning, true);  // Its last message said Running.
    for (int cycle = 0; cycle < 45; ++cycle) {
        static_cast<void>(runCycle());
    }

    EInitiatedBitResult result = EInitiatedBitResult::kPassed;
    ASSERT_TRUE(runner_.takeResult(result));
    EXPECT_EQ(result, EInitiatedBitResult::kNoResponse);
}

// SW_IBIT_001
TEST_F(CInitiatedBitRunnerTest, OneSelfTestAtATime) {
    ASSERT_EQ(runner_.start(EBitTarget::kEngine), EInitiatedBitStart::kStarted);

    EXPECT_EQ(runner_.start(EBitTarget::kDoors), EInitiatedBitStart::kBusy);
}

// SW_IBIT_001
TEST_F(CInitiatedBitRunnerTest, AnUnknownUnitIsRefused) {
    EXPECT_EQ(runner_.start(EBitTarget::kBattery), EInitiatedBitStart::kUnknownUnit);
    EXPECT_EQ(runner_.start(EBitTarget::kNone), EInitiatedBitStart::kUnknownUnit);
}

// SW_IBIT_005
TEST_F(CInitiatedBitRunnerTest, RefusesAUnitTwiceNoneAndUnitsAfterTheFirstCycle) {
    CStatusEntry<SUnitFaults> other;
    EXPECT_FALSE(runner_.addUnit(EBitTarget::kEngine, other.reader()));
    EXPECT_FALSE(runner_.addUnit(EBitTarget::kNone, other.reader()));

    static_cast<void>(runCycle());

    EXPECT_FALSE(runner_.addUnit(EBitTarget::kBattery, other.reader()));
}

// SW_IBIT_004
TEST_F(CInitiatedBitRunnerTest, CountsAFailedSend) {
    bus_.close();

    runner_.step();

    EXPECT_EQ(runner_.failedSends(), 1U);
}

// SW_IBIT_004
TEST_F(CInitiatedBitRunnerTest, DoesNotAllocateWhileRunningACycle) {
    ASSERT_EQ(runner_.start(EBitTarget::kEngine), EInitiatedBitStart::kStarted);

    const std::size_t before = allocationCount();
    runner_.step();
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
}
