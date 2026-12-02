#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>

#include <gtest/gtest.h>
#include <unistd.h>

#include "drive_log/drive_log_writer.hpp"
#include "drive_log/drive_record.hpp"

using cvc::drive_log::CDriveLogWriter;
using cvc::drive_log::SDriveRecord;
using EKind = cvc::drive_log::SDriveRecord::EKind;

namespace {

constexpr std::int64_t kStartUtcMs = 1796220309250;  // 2026-12-02T14:05:09.250Z

std::string readFile(const std::string& path) {
    std::ifstream file(path);
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

class CDriveLogWriterTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::string pattern = ::testing::TempDir() + "drive_log_XXXXXX";
        ASSERT_NE(::mkdtemp(pattern.data()), nullptr);
        directory_ = pattern;
    }

    void TearDown() override {
        std::error_code error;
        std::filesystem::remove_all(directory_, error);
    }

    static SDriveRecord start() {
        SDriveRecord record;
        record.kind = EKind::kStart;
        record.summary.start.utcMs = kStartUtcMs;
        return record;
    }

    static SDriveRecord sample(float speedKmh) {
        SDriveRecord record;
        record.kind = EKind::kSample;
        record.sample.time.utcMs = kStartUtcMs;
        record.sample.values.vehicleSpeedKmh = speedKmh;
        return record;
    }

    static SDriveRecord end(std::uint32_t samples) {
        SDriveRecord record;
        record.kind = EKind::kEnd;
        record.summary.start.utcMs = kStartUtcMs;
        record.summary.end.utcMs = kStartUtcMs + 1000;
        record.summary.samples = samples;
        return record;
    }

    std::string directory_;
};

}  // namespace

// SW_LOG_003
TEST_F(CDriveLogWriterTest, WritesTheCsvAndTheSummaryOfADrive) {
    CDriveLogWriter writer(directory_.c_str());
    ASSERT_TRUE(writer.push(start()));
    ASSERT_TRUE(writer.push(sample(10.0F)));
    ASSERT_TRUE(writer.push(sample(20.0F)));
    ASSERT_TRUE(writer.push(end(2U)));

    writer.drain();

    const std::string csv = readFile(directory_ + "/drive_20261202T140509Z.csv");
    EXPECT_EQ(csv.rfind("utc,synchronised,", 0U), 0U) << csv;
    EXPECT_NE(csv.find(",10,"), std::string::npos) << csv;
    EXPECT_NE(csv.find(",20,"), std::string::npos) << csv;
    const std::string summary = readFile(directory_ + "/drive_20261202T140509Z.summary.txt");
    EXPECT_NE(summary.find("samples=2\n"), std::string::npos) << summary;
    EXPECT_EQ(writer.failedWrites(), 0U);
}

// SW_LOG_003
TEST_F(CDriveLogWriterTest, NeverOverwritesAnEarlierDrive) {
    CDriveLogWriter writer(directory_.c_str());
    ASSERT_TRUE(writer.push(start()));
    ASSERT_TRUE(writer.push(sample(10.0F)));
    ASSERT_TRUE(writer.push(end(1U)));
    writer.drain();

    ASSERT_TRUE(writer.push(start()));  // The same second.
    ASSERT_TRUE(writer.push(sample(99.0F)));
    writer.drain();

    const std::string csv = readFile(directory_ + "/drive_20261202T140509Z.csv");
    EXPECT_EQ(csv.find(",99,"), std::string::npos);
    EXPECT_EQ(writer.failedWrites(), 1U);
}

// SW_LOG_003
TEST_F(CDriveLogWriterTest, CountsADirectoryThatCannotBeWritten) {
    CDriveLogWriter writer("/nonexistent_cvc_directory");
    ASSERT_TRUE(writer.push(start()));

    writer.drain();

    EXPECT_EQ(writer.failedWrites(), 1U);
}

// SW_LOG_003
TEST_F(CDriveLogWriterTest, RefusesARecordWhenTheQueueIsFull) {
    CDriveLogWriter writer(directory_.c_str());
    for (std::size_t i = 0U; i < CDriveLogWriter::kQueueCapacity; ++i) {
        ASSERT_TRUE(writer.push(sample(1.0F)));
    }

    EXPECT_FALSE(writer.push(sample(1.0F)));
}

// SW_LOG_003
TEST_F(CDriveLogWriterTest, TheThreadWritesAndStopWritesWhatIsLeft) {
    CDriveLogWriter writer(directory_.c_str());
    ASSERT_TRUE(writer.start());
    ASSERT_TRUE(writer.push(start()));
    ASSERT_TRUE(writer.push(sample(10.0F)));
    ASSERT_TRUE(writer.push(end(1U)));

    writer.stop();

    EXPECT_NE(readFile(directory_ + "/drive_20261202T140509Z.summary.txt").find("samples=1"), std::string::npos);
}
