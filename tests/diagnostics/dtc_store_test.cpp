#include <cstddef>
#include <cstring>

#include <gtest/gtest.h>

#include "diagnostics/dtc.hpp"
#include "diagnostics/dtc_store.hpp"

using cvc::diagnostics::CDtcStore;
using cvc::diagnostics::formatDtc;
using cvc::diagnostics::makeDtc;
using cvc::diagnostics::parseDtc;
using cvc::diagnostics::SDtcSnapshot;
using cvc::diagnostics::TDtcCode;
using cvc::diagnostics::TDtcText;

// SW_DIAG_001
TEST(DtcTest, EncodesTheTwoByteFormOfSaeJ1979) {
    EXPECT_EQ(makeDtc('P', 0x0217U), TDtcCode{0x0217U});
    EXPECT_EQ(makeDtc('C', 0x1001U), TDtcCode{0x5001U});
    EXPECT_EQ(makeDtc('B', 0x1003U), TDtcCode{0x9003U});
    EXPECT_EQ(makeDtc('U', 0x0100U), TDtcCode{0xC100U});
}

// SW_DIAG_001
TEST(DtcTest, FormatsAndParsesTheText) {
    for (const char* text : {"P0217", "C1001", "B1003", "U0100", "U3FFF"}) {
        TDtcCode code = 0U;
        ASSERT_TRUE(parseDtc(text, code)) << text;
        TDtcText formatted{};
        formatDtc(code, formatted);
        EXPECT_STREQ(formatted.data(), text);
    }
}

// SW_DIAG_005
TEST(DtcTest, RejectsInvalidText) {
    TDtcCode code = 0U;
    for (const char* text : {"X0217", "P4217", "P02G7", "P02", ""}) {
        EXPECT_FALSE(parseDtc(text, code)) << text;
    }
}

// SW_DIAG_002
TEST(DtcStoreTest, StoresTheFirstConfirmation) {
    CDtcStore store;

    ASSERT_TRUE(store.add(makeDtc('P', 0x0217U), 1000));

    const SDtcSnapshot& stored = store.snapshot();
    ASSERT_EQ(stored.count, 1U);
    EXPECT_EQ(stored.records[0].code, makeDtc('P', 0x0217U));
    EXPECT_EQ(stored.records[0].firstConfirmedUtcMs, 1000);
    EXPECT_EQ(stored.records[0].lastConfirmedUtcMs, 1000);
    EXPECT_EQ(stored.records[0].occurrences, 1U);
}

// SW_DIAG_002
TEST(DtcStoreTest, CountsAnotherConfirmationOfTheSameCode) {
    CDtcStore store;
    ASSERT_TRUE(store.add(makeDtc('P', 0x0217U), 1000));

    ASSERT_TRUE(store.add(makeDtc('P', 0x0217U), 5000));

    const SDtcSnapshot& stored = store.snapshot();
    ASSERT_EQ(stored.count, 1U);
    EXPECT_EQ(stored.records[0].firstConfirmedUtcMs, 1000);
    EXPECT_EQ(stored.records[0].lastConfirmedUtcMs, 5000);
    EXPECT_EQ(stored.records[0].occurrences, 2U);
}

// SW_DIAG_003
TEST(DtcStoreTest, KeepsTheStoredCodesWhenFull) {
    CDtcStore store;
    for (std::size_t i = 0U; i < SDtcSnapshot::kCapacity; ++i) {
        ASSERT_TRUE(store.add(makeDtc('P', static_cast<std::uint16_t>(0x1000U + i)), 1));
    }

    EXPECT_FALSE(store.add(makeDtc('U', 0x0100U), 2));
    EXPECT_TRUE(store.add(makeDtc('P', 0x1000U), 3));  // A stored code is still counted.

    EXPECT_EQ(store.snapshot().count, SDtcSnapshot::kCapacity);
    EXPECT_EQ(store.notStored(), 1U);
}

// SW_DIAG_007
TEST(DtcStoreTest, ClearRemovesEveryCode) {
    CDtcStore store;
    ASSERT_TRUE(store.add(makeDtc('P', 0x0217U), 1000));

    store.clear();

    EXPECT_EQ(store.snapshot().count, 0U);
}

// SW_DIAG_004
TEST(DtcStoreTest, VersionChangesWithEveryChange) {
    CDtcStore store;
    const auto initial = store.version();

    ASSERT_TRUE(store.add(makeDtc('P', 0x0217U), 1000));
    const auto afterAdd = store.version();
    store.clear();

    EXPECT_NE(afterAdd, initial);
    EXPECT_NE(store.version(), afterAdd);
}
