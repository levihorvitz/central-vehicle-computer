#include <array>
#include <string_view>

#include <gtest/gtest.h>

#include "drive_log/drive_log_format.hpp"
#include "drive_log/drive_record.hpp"

using cvc::drive_log::formatDriveName;
using cvc::drive_log::formatSample;
using cvc::drive_log::formatSummary;
using cvc::drive_log::formatUtc;
using cvc::drive_log::SDriveSample;
using cvc::drive_log::SDriveSummary;
using cvc::drive_log::TFileName;
using cvc::drive_log::TLine;

namespace {

constexpr std::int64_t k20261202T140509_250 = 1796220309250;

}  // namespace

// SW_LOG_002
TEST(DriveLogFormatTest, WritesUtcInIso8601) {
    std::array<char, 32> text{};

    ASSERT_GT(formatUtc(k20261202T140509_250, text.data(), text.size()), 0U);

    EXPECT_STREQ(text.data(), "2026-12-02T14:05:09.250Z");
    ASSERT_GT(formatUtc(0, text.data(), text.size()), 0U);
    EXPECT_STREQ(text.data(), "1970-01-01T00:00:00.000Z");
    ASSERT_GT(formatUtc(951782400000, text.data(), text.size()), 0U);  // A leap day.
    EXPECT_STREQ(text.data(), "2000-02-29T00:00:00.000Z");
}

// SW_LOG_003
TEST(DriveLogFormatTest, NamesTheDriveByItsStart) {
    TFileName name{};

    ASSERT_GT(formatDriveName(k20261202T140509_250, name), 0U);

    EXPECT_STREQ(name.data(), "drive_20261202T140509Z");
}

// SW_LOG_002
TEST(DriveLogFormatTest, WritesASampleLine) {
    SDriveSample sample;
    sample.time.utcMs = k20261202T140509_250;
    sample.time.synchronised = true;
    cvc::gps::SGpsFix fix;
    fix.latitudeDeg = 32.7935;
    fix.longitudeDeg = 34.99025;
    fix.speedKmh = 51.25F;
    sample.position = fix;
    sample.values.vehicleSpeedKmh = 50.0F;
    sample.values.engineSpeedRpm = 2350.0F;
    sample.values.coolantTempDegC = 88.0F;
    sample.values.moduleVoltageV = 14.19F;
    sample.gear = 3U;
    TLine line{};

    ASSERT_GT(formatSample(sample, line), 0U);

    EXPECT_STREQ(line.data(), "2026-12-02T14:05:09.250Z,1,32.793500,34.990250,51.2,50,2350,88,14.19,3\n");
}

// SW_LOG_002
TEST(DriveLogFormatTest, AnUnknownValueIsAnEmptyField) {
    SDriveSample sample;
    sample.time.utcMs = 0;
    TLine line{};

    ASSERT_GT(formatSample(sample, line), 0U);

    EXPECT_STREQ(line.data(), "1970-01-01T00:00:00.000Z,0,,,,,,,,\n");
}

// SW_LOG_001 SW_LOG_004
TEST(DriveLogFormatTest, WritesTheSummary) {
    SDriveSummary summary;
    summary.start.utcMs = k20261202T140509_250;
    summary.start.synchronised = true;
    summary.end.utcMs = k20261202T140509_250 + 600000;
    summary.samples = 3000U;
    summary.speedDifference.samples = 2500U;
    summary.speedDifference.meanKmh = -1.5;
    summary.speedDifference.meanAbsKmh = 1.75;
    summary.speedDifference.maxAbsKmh = 4.0;
    std::array<char, 512> text{};

    ASSERT_GT(formatSummary(summary, text), 0U);

    const std::string_view written(text.data());
    EXPECT_NE(written.find("start=2026-12-02T14:05:09.250Z\nstart_synchronised=1\n"), std::string_view::npos);
    EXPECT_NE(written.find("end=2026-12-02T14:15:09.250Z\nend_synchronised=0\n"), std::string_view::npos);
    EXPECT_NE(written.find("samples=3000\n"), std::string_view::npos);
    EXPECT_NE(written.find("speed_difference_mean_kmh=-1.50\n"), std::string_view::npos);
    EXPECT_NE(written.find("speed_difference_max_abs_kmh=4.00\n"), std::string_view::npos);
}
