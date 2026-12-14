#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <gtest/gtest.h>
#include <unistd.h>

#include "diagnostics/checksummed_text.hpp"
#include "diagnostics/dtc.hpp"
#include "diagnostics/dtc_file.hpp"
#include "diagnostics/dtc_store.hpp"

using cvc::diagnostics::CDtcFile;
using cvc::diagnostics::crc32;
using cvc::diagnostics::ELoadResult;
using cvc::diagnostics::makeDtc;
using cvc::diagnostics::SDtcRecord;
using cvc::diagnostics::SDtcSnapshot;

namespace {

SDtcSnapshot twoRecords() {
    SDtcSnapshot snapshot;
    snapshot.records[0] = SDtcRecord{makeDtc('P', 0x0217U), 1733140000123, 1733140005000, 2U};
    snapshot.records[1] = SDtcRecord{makeDtc('U', 0x0121U), 1733140001000, 1733140001000, 1U};
    snapshot.count = 2U;
    return snapshot;
}

void expectEqual(const SDtcSnapshot& actual, const SDtcSnapshot& expected) {
    ASSERT_EQ(actual.count, expected.count);
    for (std::size_t i = 0U; i < expected.count; ++i) {
        EXPECT_EQ(actual.records[i].code, expected.records[i].code) << i;
        EXPECT_EQ(actual.records[i].firstConfirmedUtcMs, expected.records[i].firstConfirmedUtcMs) << i;
        EXPECT_EQ(actual.records[i].lastConfirmedUtcMs, expected.records[i].lastConfirmedUtcMs) << i;
        EXPECT_EQ(actual.records[i].occurrences, expected.records[i].occurrences) << i;
    }
}

std::string formatted(const SDtcSnapshot& snapshot) {
    std::array<char, CDtcFile::kMaxFileSize> text{};
    const std::size_t length = CDtcFile::format(snapshot, text.data(), text.size());
    return std::string(text.data(), length);
}

// A directory of its own for each test, removed at the end.
class CDtcFileTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::array<char, 64> pattern{};
        std::snprintf(pattern.data(), pattern.size(), "/tmp/cvc_dtc_test_XXXXXX");
        ASSERT_NE(::mkdtemp(pattern.data()), nullptr);
        directory_ = pattern.data();
        path_ = directory_ + "/dtcs.txt";
    }

    void TearDown() override {
        std::remove(path_.c_str());
        std::remove((path_ + ".tmp").c_str());
        ::rmdir(directory_.c_str());
    }

    void writeFile(const std::string& content) const {
        std::FILE* const file = std::fopen(path_.c_str(), "wb");
        ASSERT_NE(file, nullptr);
        std::fwrite(content.data(), 1U, content.size(), file);
        std::fclose(file);
    }

    std::string directory_;
    std::string path_;
};

}  // namespace

// SW_DIAG_004
TEST(Crc32Test, MatchesTheStandardCheckValue) {
    EXPECT_EQ(crc32("123456789", 9U), 0xCBF43926U);
}

// SW_DIAG_004
TEST(DtcFileFormatTest, IsReadableText) {
    const std::string text = formatted(twoRecords());

    EXPECT_EQ(
        text.rfind("CVC-DTC 1\nP0217 1733140000123 1733140005000 2\nU0121 1733140001000 1733140001000 1\nEND ", 0), 0U)
        << text;
}

// SW_DIAG_004
TEST(DtcFileFormatTest, ParsesWhatItFormats) {
    const std::string text = formatted(twoRecords());
    SDtcSnapshot parsed;

    ASSERT_TRUE(CDtcFile::parse(text.data(), text.size(), parsed));

    expectEqual(parsed, twoRecords());
}

// SW_DIAG_005
TEST(DtcFileFormatTest, RejectsAChangedByte) {
    std::string text = formatted(twoRecords());
    text[12] = '3';  // P0217 -> P0317; the CRC no longer matches.
    SDtcSnapshot parsed;

    EXPECT_FALSE(CDtcFile::parse(text.data(), text.size(), parsed));
}

// SW_DIAG_005
TEST(DtcFileFormatTest, RejectsATruncatedFileAndAWrongHeader) {
    const std::string text = formatted(twoRecords());
    SDtcSnapshot parsed;

    EXPECT_FALSE(CDtcFile::parse(text.data(), text.size() - 3U, parsed));
    std::string wrongHeader = text;
    wrongHeader[8] = '2';  // "CVC-DTC 2"
    EXPECT_FALSE(CDtcFile::parse(wrongHeader.data(), wrongHeader.size(), parsed));
}

// SW_DIAG_004
TEST(DtcFileFormatTest, AnEmptyStoreIsAValidFile) {
    const std::string text = formatted(SDtcSnapshot{});
    SDtcSnapshot parsed = twoRecords();

    ASSERT_TRUE(CDtcFile::parse(text.data(), text.size(), parsed));

    EXPECT_EQ(parsed.count, 0U);
}

// SW_DIAG_004
TEST_F(CDtcFileTest, LoadsWhatItSaved) {
    const CDtcFile file(path_.c_str());

    ASSERT_TRUE(file.save(twoRecords()));
    SDtcSnapshot loaded;
    ASSERT_EQ(file.load(loaded), ELoadResult::kLoaded);

    expectEqual(loaded, twoRecords());
    EXPECT_NE(::access((path_ + ".tmp").c_str(), F_OK), 0);  // Renamed over the file.
}

// SW_DIAG_004
TEST_F(CDtcFileTest, ASaveReplacesTheContent) {
    const CDtcFile file(path_.c_str());
    ASSERT_TRUE(file.save(twoRecords()));

    ASSERT_TRUE(file.save(SDtcSnapshot{}));
    SDtcSnapshot loaded;
    ASSERT_EQ(file.load(loaded), ELoadResult::kLoaded);

    EXPECT_EQ(loaded.count, 0U);
}

// SW_DIAG_005
TEST_F(CDtcFileTest, ReportsAMissingFile) {
    const CDtcFile file(path_.c_str());
    SDtcSnapshot loaded;

    EXPECT_EQ(file.load(loaded), ELoadResult::kNoFile);
}

// SW_DIAG_005
TEST_F(CDtcFileTest, ReportsADamagedFileAndKeepsTheSnapshot) {
    writeFile("CVC-DTC 1\nP0217 garbage\nEND 00000000\n");
    const CDtcFile file(path_.c_str());
    SDtcSnapshot loaded = twoRecords();

    EXPECT_EQ(file.load(loaded), ELoadResult::kCorrupted);
    expectEqual(loaded, twoRecords());
}

// SW_DIAG_005
TEST_F(CDtcFileTest, ATooLongPathIsInvalid) {
    const std::string longPath(400U, 'a');
    const CDtcFile file(longPath.c_str());

    EXPECT_FALSE(file.isValid());
    EXPECT_FALSE(file.save(twoRecords()));
}
