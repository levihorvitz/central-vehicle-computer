#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <utility>

#include <gtest/gtest.h>

#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/can_rx_queue.hpp"
#include "comm/e2e.hpp"
#include "comm/e2e_sender.hpp"
#include "core/clock.hpp"
#include "fakes/fake_clock.hpp"
#include "faults/bit_status.hpp"
#include "faults/fault_severity.hpp"
#include "managers/manager_base.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"
#include "support/allocation_counter.hpp"
#include "support/fault_severities.hpp"

using namespace std::chrono_literals;
using cvc::comm::CCanRxDispatcher;
using cvc::comm::CE2eSender;
using cvc::comm::kCrcByte;
using cvc::comm::SReceivedFrame;
using cvc::comm::TCanRxQueue;
using cvc::comm::TMessageId;
using cvc::comm::TPayload;
using cvc::core::TTimePoint;
using cvc::faults::EBitStatus;
using cvc::faults::EFaultSeverity;
using cvc::managers::CManagerBase;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::CStatusWriter;
using cvc::shared_buffer::SUnitFaults;
using cvc::test::allocationCount;
using cvc::test::CFakeClock;

namespace {

constexpr TMessageId kStatusId = 0x100U;
constexpr std::size_t kMaxRecorded = 16U;

// Severities of the fake: fault 0 Warning, fault 1 Degraded; the silence and self-test faults Critical.
const cvc::faults::SUnitFaultSeverities kSeverities = cvc::test::unitSeverities(
    EFaultSeverity::kCritical, EFaultSeverity::kCritical, {EFaultSeverity::kWarning, EFaultSeverity::kDegraded});

// Records what the base passes to the unit-specific hooks, in order.
class CFakeManager final : public CManagerBase {
public:
    enum class ECall : std::uint8_t { kMessage, kCycle };

    static constexpr std::size_t kFaultCount = 2U;

    CFakeManager(cvc::core::IClock& clock, CCanRxDispatcher& dispatcher, TMessageId statusId,
                 CStatusWriter<SUnitFaults> faultsWriter,
                 cvc::shared_buffer::CEventReader<cvc::shared_buffer::SClearFaultsRequest> clearRequestsReader)
        : CManagerBase(clock, dispatcher, statusId, std::move(faultsWriter), std::move(clearRequestsReader),
                       kFaultCount) {}

    std::array<bool, 2U> faultConditions{};
    EBitStatus bitToReport = EBitStatus::kPassed;  // Reported with every message.
    mutable std::size_t faultChecks = 0U;          // Fault conditions checked so far.
    std::size_t faultChecksInCycle = 0U;           // faultChecks when onCycle() last ran.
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
        reportBitStatus(bitToReport);
        record(ECall::kMessage);
    }

    void onCycle() noexcept override {
        ++cycleCalls;
        silentSeenInCycle = isUnitSilent();
        faultChecksInCycle = faultChecks;
        record(ECall::kCycle);
    }

    bool isFaultConditionPresent(std::size_t fault) const noexcept override {
        ++faultChecks;
        return faultConditions.at(fault);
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
    CStatusEntry<SUnitFaults> faults_;
    cvc::shared_buffer::TClearFaultsRequests clearRequests_;
    cvc::shared_buffer::CEventWriter<cvc::shared_buffer::SClearFaultsRequest> clearRequestsWriter_ =
        clearRequests_.writer();
    CFakeManager manager_{clock_, dispatcher_, kStatusId, faults_.writer(), clearRequests_.reader()};
    const bool severitiesSet_ = manager_.setFaultSeverities(kSeverities);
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

// SW_MGR_002 SW_BUF_010: a manager given a reader beyond the entry's reader places fails at start-up.
TEST_F(CManagerBaseTest, InitFailsWithoutAConnectedClearRequestsReader) {
    CStatusEntry<SUnitFaults> faults;
    CFakeManager manager{clock_, dispatcher_, kStatusId, faults.writer(),
                         cvc::shared_buffer::CEventReader<cvc::shared_buffer::SClearFaultsRequest>{}};
    ASSERT_TRUE(manager.setFaultSeverities(kSeverities));

    EXPECT_FALSE(manager.init());
    EXPECT_EQ(manager.initCalls, 0U);
}

// SW_MGR_002 ADR 0023: a manager is initialised only once its fault severities are set.
TEST_F(CManagerBaseTest, InitFailsWithoutFaultSeverities) {
    CStatusEntry<SUnitFaults> faults;
    cvc::shared_buffer::TClearFaultsRequests clearRequests;
    CFakeManager manager{clock_, dispatcher_, kStatusId, faults.writer(), clearRequests.reader()};

    EXPECT_FALSE(manager.init());
    EXPECT_EQ(manager.initCalls, 0U);
}

// ADR 0023: the severities are set once, before the manager runs.
TEST_F(CManagerBaseTest, FaultSeveritiesCannotChangeOnceInitialised) {
    ASSERT_TRUE(manager_.init());

    EXPECT_FALSE(manager_.setFaultSeverities(kSeverities));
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
TEST_F(CManagerBaseTest, SilentAt1sAfterInitWhenNothingArrives) {
    ASSERT_TRUE(manager_.init());

    clock_.advance(999ms);
    runCycle();
    EXPECT_FALSE(manager_.isUnitSilent());

    clock_.advance(1ms);
    runCycle();
    EXPECT_TRUE(manager_.isUnitSilent());
}

// SW_MGR_005
TEST_F(CManagerBaseTest, AfterTheFirstMessageSilenceTakes70ms) {
    ASSERT_TRUE(manager_.init());
    deliver(nextFrame(1U));
    runCycle();

    clock_.advance(70ms);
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
    clock_.advance(1s);  // Start-up time: nothing received since init (SW_MGR_005).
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

// SW_MGR_009
TEST_F(CManagerBaseTest, ChecksTheFaultsAfterTheUnitWorkOfTheCycle) {
    ASSERT_TRUE(manager_.init());

    runCycle();
    runCycle();

    EXPECT_EQ(manager_.faultChecksInCycle, 2U);  // Both faults of the first cycle were checked after onCycle().
    EXPECT_EQ(manager_.faultChecks, 4U);
}

// SW_MGR_009 SW_MGR_010
TEST_F(CManagerBaseTest, AFaultBecomesActiveWhenItsConditionLasts60ms) {
    ASSERT_TRUE(manager_.init());
    manager_.faultConditions[1] = true;

    for (int cycle = 0; cycle < 3; ++cycle) {
        deliver(nextFrame(1U));
        runCycle();
        EXPECT_EQ(faults_.reader().value().activeFaults, 0U) << "cycle " << cycle;
        clock_.advance(20ms);
    }
    deliver(nextFrame(1U));
    runCycle();  // 60 ms after the first check.

    EXPECT_EQ(faults_.reader().value().activeFaults, 0b10U);
    EXPECT_FALSE(faults_.reader().value().silenceFaultActive);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kDegraded);
}

// SW_MGR_010
TEST_F(CManagerBaseTest, PublishesTheHighestSeverityOfTheActiveFaults) {
    ASSERT_TRUE(manager_.init());
    manager_.faultConditions = {true, true};

    for (int cycle = 0; cycle <= 3; ++cycle) {
        deliver(nextFrame(1U));
        runCycle();
        clock_.advance(20ms);
    }

    EXPECT_EQ(faults_.reader().value().activeFaults, 0b11U);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kDegraded);
    EXPECT_TRUE(hasActiveSeverity(faults_.reader().value(), EFaultSeverity::kWarning));
    EXPECT_TRUE(hasActiveSeverity(faults_.reader().value(), EFaultSeverity::kDegraded));
    EXPECT_FALSE(hasActiveSeverity(faults_.reader().value(), EFaultSeverity::kCritical));
}

// SW_MGR_010
TEST_F(CManagerBaseTest, PublishesNoSeverityWithoutActiveFaults) {
    ASSERT_TRUE(manager_.init());
    deliver(nextFrame(1U));

    runCycle();

    ASSERT_TRUE(faults_.reader().hasValue());
    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);
    EXPECT_FALSE(faults_.reader().value().highestSeverity.has_value());
    EXPECT_EQ(faults_.reader().value().activeSeverities, 0U);
    EXPECT_EQ(faults_.reader().publishCount(), 1U);
}

// SW_MGR_009
TEST_F(CManagerBaseTest, ASilentUnitBecomesASilenceFault60msLater) {
    ASSERT_TRUE(manager_.init());

    clock_.advance(1s);  // Start-up time: nothing received since init (SW_MGR_005).
    runCycle();
    ASSERT_TRUE(manager_.isUnitSilent());
    EXPECT_FALSE(faults_.reader().value().silenceFaultActive);

    clock_.advance(60ms);
    runCycle();

    EXPECT_TRUE(faults_.reader().value().silenceFaultActive);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kCritical);
}

// SW_MGR_009 SW_FLT_004
TEST_F(CManagerBaseTest, ACriticalFaultStaysActiveAfterTheUnitReportsAgain) {
    ASSERT_TRUE(manager_.init());
    clock_.advance(1s);  // Start-up time: nothing received since init (SW_MGR_005).
    runCycle();
    clock_.advance(60ms);
    runCycle();
    ASSERT_TRUE(faults_.reader().value().silenceFaultActive);

    for (int cycle = 0; cycle < 100; ++cycle) {
        clock_.advance(20ms);
        deliver(nextFrame(1U));
        runCycle();
    }

    EXPECT_FALSE(manager_.isUnitSilent());
    EXPECT_TRUE(faults_.reader().value().silenceFaultActive);
}

// SW_MGR_009 SW_FLT_003
TEST_F(CManagerBaseTest, ANonCriticalFaultClears1sAfterItsCondition) {
    ASSERT_TRUE(manager_.init());
    manager_.faultConditions[0] = true;
    for (int cycle = 0; cycle <= 3; ++cycle) {
        deliver(nextFrame(1U));
        runCycle();
        clock_.advance(20ms);
    }
    ASSERT_EQ(faults_.reader().value().activeFaults, 0b01U);

    manager_.faultConditions[0] = false;
    for (int cycle = 0; cycle < 50; ++cycle) {  // 0 to 980 ms after the first absent check.
        deliver(nextFrame(1U));
        runCycle();
        clock_.advance(20ms);
    }
    EXPECT_EQ(faults_.reader().value().activeFaults, 0b01U);
    deliver(nextFrame(1U));
    runCycle();  // 1 s after the first absent check.

    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);
}

// SW_MGR_007
TEST_F(CManagerBaseTest, InitAgainMakesEveryFaultInactive) {
    ASSERT_TRUE(manager_.init());
    clock_.advance(1s);  // Start-up time: nothing received since init (SW_MGR_005).
    runCycle();
    clock_.advance(60ms);
    runCycle();
    ASSERT_TRUE(faults_.reader().value().silenceFaultActive);

    ASSERT_TRUE(manager_.init());
    deliver(nextFrame(1U));
    runCycle();

    EXPECT_FALSE(faults_.reader().value().silenceFaultActive);
    EXPECT_FALSE(faults_.reader().value().highestSeverity.has_value());
}

// SW_MGR_011
TEST_F(CManagerBaseTest, PublishesThatThePowerOnBitPassed) {
    ASSERT_TRUE(manager_.init());
    manager_.bitToReport = EBitStatus::kRunning;
    deliver(nextFrame(1U));
    runCycle();
    EXPECT_FALSE(faults_.reader().value().powerOnBitPassed);

    manager_.bitToReport = EBitStatus::kPassed;
    deliver(nextFrame(1U));
    runCycle();

    EXPECT_TRUE(faults_.reader().value().powerOnBitPassed);
    EXPECT_FALSE(faults_.reader().value().selfTestFaultActive);
}

// SW_MGR_013
TEST_F(CManagerBaseTest, PublishesTheSelfTestStatusOfTheLastMessage) {
    ASSERT_TRUE(manager_.init());
    runCycle();
    EXPECT_FALSE(faults_.reader().value().bitStatus.has_value());  // No message yet.

    manager_.bitToReport = EBitStatus::kPassed;
    deliver(nextFrame(1U));
    runCycle();
    EXPECT_EQ(faults_.reader().value().bitStatus, EBitStatus::kPassed);

    manager_.bitToReport = EBitStatus::kRunning;  // An initiated self-test.
    deliver(nextFrame(2U));
    runCycle();
    EXPECT_EQ(faults_.reader().value().bitStatus, EBitStatus::kRunning);
    EXPECT_TRUE(faults_.reader().value().powerOnBitPassed);  // The power-on result is kept.
}

// SW_MGR_011
TEST_F(CManagerBaseTest, AFailedPowerOnBitIsAFaultWithTheSelfTestSeverity) {
    ASSERT_TRUE(manager_.setFaultSeverities(cvc::test::unitSeverities(
        EFaultSeverity::kCritical, EFaultSeverity::kWarning, {EFaultSeverity::kWarning, EFaultSeverity::kDegraded})));
    ASSERT_TRUE(manager_.init());
    manager_.bitToReport = EBitStatus::kFailed;

    for (int cycle = 0; cycle <= 3; ++cycle) {  // 0, 20, 40 and 60 ms.
        deliver(nextFrame(1U));
        runCycle();
        clock_.advance(20ms);
    }

    EXPECT_TRUE(faults_.reader().value().selfTestFaultActive);
    EXPECT_EQ(faults_.reader().value().highestSeverity, EFaultSeverity::kWarning);  // Not the silence severity.
}

// SW_MGR_011
TEST_F(CManagerBaseTest, RunningDuringTheStartupTimeIsNotAFault) {
    ASSERT_TRUE(manager_.init());
    manager_.bitToReport = EBitStatus::kRunning;

    for (int cycle = 0; cycle < 50; ++cycle) {  // 0 to 980 ms.
        deliver(nextFrame(1U));
        runCycle();
        clock_.advance(20ms);
    }

    EXPECT_FALSE(faults_.reader().value().selfTestFaultActive);
}

// SW_MGR_011
TEST_F(CManagerBaseTest, NotPassedByTheEndOfTheStartupTimeIsAFault) {
    ASSERT_TRUE(manager_.init());
    manager_.bitToReport = EBitStatus::kRunning;

    for (int cycle = 0; cycle <= 53; ++cycle) {  // 0 to 1060 ms.
        deliver(nextFrame(1U));
        runCycle();
        if (cycle < 53) {
            clock_.advance(20ms);
        }
    }

    EXPECT_TRUE(faults_.reader().value().selfTestFaultActive);
}

// SW_MGR_011
TEST_F(CManagerBaseTest, ASilentUnitIsNotAPowerOnBitFault) {
    ASSERT_TRUE(manager_.init());

    clock_.advance(1s);
    runCycle();
    clock_.advance(60ms);
    runCycle();

    EXPECT_TRUE(faults_.reader().value().silenceFaultActive);
    EXPECT_FALSE(faults_.reader().value().selfTestFaultActive);
}

// SW_MGR_007 SW_MGR_011
TEST_F(CManagerBaseTest, InitAgainForgetsThePowerOnBit) {
    ASSERT_TRUE(manager_.init());
    deliver(nextFrame(1U));
    runCycle();
    ASSERT_TRUE(faults_.reader().value().powerOnBitPassed);

    ASSERT_TRUE(manager_.init());
    runCycle();

    EXPECT_FALSE(faults_.reader().value().powerOnBitPassed);
}

// SW_MGR_012
TEST_F(CManagerBaseTest, ClearingFaultsMakesALatchedCriticalFaultInactive) {
    ASSERT_TRUE(manager_.init());
    clock_.advance(1s);
    runCycle();
    clock_.advance(60ms);
    runCycle();
    ASSERT_TRUE(faults_.reader().value().silenceFaultActive);
    deliver(nextFrame(1U));  // The unit reports again; the latched fault stays.
    runCycle();
    ASSERT_TRUE(faults_.reader().value().silenceFaultActive);

    clearRequestsWriter_.publish(cvc::shared_buffer::SClearFaultsRequest{});
    deliver(nextFrame(1U));
    runCycle();

    EXPECT_FALSE(faults_.reader().value().silenceFaultActive);
    EXPECT_FALSE(faults_.reader().value().highestSeverity.has_value());
    EXPECT_TRUE(faults_.reader().value().powerOnBitPassed);  // The power-on BIT result is kept.
}

// SW_MGR_012
TEST_F(CManagerBaseTest, AFaultWhoseConditionRemainsIsConfirmedAgainAfterAClear) {
    ASSERT_TRUE(manager_.init());
    manager_.faultConditions[1] = true;
    for (int cycle = 0; cycle <= 3; ++cycle) {
        deliver(nextFrame(1U));
        runCycle();
        clock_.advance(20ms);
    }
    ASSERT_EQ(faults_.reader().value().activeFaults, 0b10U);

    clearRequestsWriter_.publish(cvc::shared_buffer::SClearFaultsRequest{});
    deliver(nextFrame(1U));
    runCycle();
    EXPECT_EQ(faults_.reader().value().activeFaults, 0U);

    for (int cycle = 0; cycle < 3; ++cycle) {
        clock_.advance(20ms);
        deliver(nextFrame(1U));
        runCycle();
    }
    EXPECT_EQ(faults_.reader().value().activeFaults, 0b10U);
}

// SW_MGR_012: two clear requests before one cycle clear once; neither is lost or kept for a later cycle.
TEST_F(CManagerBaseTest, SeveralClearRequestsInOneCycleClearTheFaults) {
    ASSERT_TRUE(manager_.init());
    clock_.advance(1s);
    runCycle();
    clock_.advance(60ms);
    runCycle();
    ASSERT_TRUE(faults_.reader().value().silenceFaultActive);

    clearRequestsWriter_.publish(cvc::shared_buffer::SClearFaultsRequest{});
    clearRequestsWriter_.publish(cvc::shared_buffer::SClearFaultsRequest{});
    deliver(nextFrame(1U));
    runCycle();
    EXPECT_FALSE(faults_.reader().value().silenceFaultActive);

    // The unit falls silent again: the fault is confirmed again, not cleared by an old request.
    clock_.advance(70ms);
    runCycle();
    clock_.advance(60ms);
    runCycle();
    EXPECT_TRUE(faults_.reader().value().silenceFaultActive);
}
