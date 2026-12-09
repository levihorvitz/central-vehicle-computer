#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

#include "diagnostics/dtc.hpp"
#include "diagnostics/dtc_recorder.hpp"
#include "diagnostics/dtc_sink.hpp"
#include "diagnostics/dtc_store.hpp"
#include "diagnostics/wall_clock.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"
#include "support/allocation_counter.hpp"

using cvc::diagnostics::CDtcRecorder;
using cvc::diagnostics::CDtcStore;
using cvc::diagnostics::IDtcSink;
using cvc::diagnostics::IWallClock;
using cvc::diagnostics::makeDtc;
using cvc::diagnostics::SDtcSnapshot;
using cvc::diagnostics::SUnitDtcs;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::CStatusWriter;
using cvc::shared_buffer::SUnitFaults;
using cvc::test::allocationCount;

namespace {

constexpr auto kSilent = makeDtc('U', 0x0100U);
constexpr auto kPowerOnBit = makeDtc('P', 0x1002U);
constexpr auto kOverheat = makeDtc('P', 0x0217U);

class CFakeWallClock final : public IWallClock {
public:
    std::int64_t now = 1000;
    std::int64_t nowUtcMs() const noexcept override { return now; }
};

class CFakeSink final : public IDtcSink {
public:
    bool accept = true;
    std::size_t offers = 0U;
    SDtcSnapshot last{};

    bool offer(const SDtcSnapshot& snapshot) noexcept override {
        if (!accept) {
            return false;
        }
        ++offers;
        last = snapshot;
        return true;
    }
};

SUnitDtcs engineDtcs() {
    SUnitDtcs dtcs;
    dtcs.silence = kSilent;
    dtcs.selfTest = kPowerOnBit;
    dtcs.faults[1] = kOverheat;
    return dtcs;
}

class CDtcRecorderTest : public ::testing::Test {
protected:
    void SetUp() override { ASSERT_TRUE(recorder_.addUnit(engine_.reader(), engineDtcs())); }

    void publish(bool silent, bool selfTest, std::uint32_t faults) {
        SUnitFaults published;
        published.silenceFaultActive = silent;
        published.selfTestFaultActive = selfTest;
        published.activeFaults = faults;
        engineWriter_.publish(published);
    }

    CFakeWallClock wallClock_;
    CDtcStore store_;
    CFakeSink sink_;
    CStatusEntry<SUnitFaults> engine_;
    CStatusWriter<SUnitFaults> engineWriter_ = engine_.writer();
    CDtcRecorder recorder_{wallClock_, store_, sink_};
};

}  // namespace

// SW_DIAG_002
TEST_F(CDtcRecorderTest, StoresTheDtcOfAFaultThatBecomesActive) {
    recorder_.step();
    publish(false, false, 0b10U);
    wallClock_.now = 5000;

    recorder_.step();

    ASSERT_EQ(store_.snapshot().count, 1U);
    EXPECT_EQ(store_.snapshot().records[0].code, kOverheat);
    EXPECT_EQ(store_.snapshot().records[0].firstConfirmedUtcMs, 5000);
}

// SW_DIAG_002
TEST_F(CDtcRecorderTest, StoresTheSilenceAndPowerOnBitFaults) {
    publish(true, true, 0U);

    recorder_.step();

    ASSERT_EQ(store_.snapshot().count, 2U);
    EXPECT_EQ(store_.snapshot().records[0].code, kSilent);
    EXPECT_EQ(store_.snapshot().records[1].code, kPowerOnBit);
}

// SW_DIAG_002
TEST_F(CDtcRecorderTest, StoresOneConfirmationWhileTheFaultStaysActive) {
    publish(false, false, 0b10U);
    recorder_.step();
    recorder_.step();
    recorder_.step();

    EXPECT_EQ(store_.snapshot().records[0].occurrences, 1U);
}

// SW_DIAG_002
TEST_F(CDtcRecorderTest, CountsANewConfirmationAfterTheFaultCleared) {
    publish(false, false, 0b10U);
    recorder_.step();
    publish(false, false, 0U);
    recorder_.step();
    publish(false, false, 0b10U);
    wallClock_.now = 9000;

    recorder_.step();

    ASSERT_EQ(store_.snapshot().count, 1U);
    EXPECT_EQ(store_.snapshot().records[0].occurrences, 2U);
    EXPECT_EQ(store_.snapshot().records[0].lastConfirmedUtcMs, 9000);
}

// SW_DIAG_001
TEST_F(CDtcRecorderTest, IgnoresAFaultWithoutADtc) {
    publish(false, false, 0b01U);  // Fault 0 has no DTC in engineDtcs().

    recorder_.step();

    EXPECT_EQ(store_.snapshot().count, 0U);
}

// SW_DIAG_004
TEST_F(CDtcRecorderTest, OffersTheStoreWhenItChanges) {
    recorder_.step();
    const std::size_t offersAtStart = sink_.offers;
    recorder_.step();
    EXPECT_EQ(sink_.offers, offersAtStart);  // Nothing changed.

    publish(false, false, 0b10U);
    recorder_.step();

    EXPECT_EQ(sink_.offers, offersAtStart + 1U);
    EXPECT_EQ(sink_.last.count, 1U);
}

// SW_DIAG_004
TEST_F(CDtcRecorderTest, OffersAgainWhenTheSinkWasBusy) {
    recorder_.step();
    sink_.accept = false;
    publish(false, false, 0b10U);
    recorder_.step();

    sink_.accept = true;
    recorder_.step();

    EXPECT_EQ(sink_.last.count, 1U);
}

// SW_DIAG_004 SW_DIAG_007
TEST_F(CDtcRecorderTest, OffersTheStoreAfterAClear) {
    publish(false, false, 0b10U);
    recorder_.step();

    store_.clear();
    recorder_.step();

    EXPECT_EQ(sink_.last.count, 0U);
}

// SW_DIAG_001
TEST_F(CDtcRecorderTest, RefusesUnitsAfterTheFirstStep) {
    recorder_.step();
    CStatusEntry<SUnitFaults> late;

    EXPECT_FALSE(recorder_.addUnit(late.reader(), SUnitDtcs{}));
}

// SW_DIAG_010
TEST_F(CDtcRecorderTest, DoesNotAllocateWhileRunningACycle) {
    recorder_.step();
    publish(true, false, 0b10U);

    const std::size_t before = allocationCount();
    recorder_.step();
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
    EXPECT_EQ(store_.snapshot().count, 2U);
}
