#include <chrono>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include "diagnostics/wall_clock.hpp"
#include "drive_log/drive_logger.hpp"
#include "drive_log/drive_record.hpp"
#include "drive_log/drive_record_sink.hpp"
#include "fakes/fake_clock.hpp"
#include "gps/gps_status.hpp"
#include "shared_buffer/status_entry.hpp"
#include "support/allocation_counter.hpp"
#include "vehicle/gear_estimator.hpp"
#include "vehicle/vehicle_values.hpp"

using namespace std::chrono_literals;
using cvc::drive_log::CDriveLogger;
using cvc::drive_log::IDriveRecordSink;
using cvc::drive_log::SDriveRecord;
using cvc::gps::SGpsFix;
using cvc::gps::SGpsStatus;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::CStatusWriter;
using cvc::test::CFakeClock;
using cvc::vehicle::CGearEstimator;
using cvc::vehicle::SGearRatios;
using cvc::vehicle::SVehicleValues;
using EKind = cvc::drive_log::SDriveRecord::EKind;

namespace {

constexpr SGearRatios kRatios{{130.0F, 70.0F, 47.0F, 36.0F, 29.0F, 0.0F}, 5U};

class CFakeSink final : public IDriveRecordSink {
public:
    std::vector<SDriveRecord> records;
    bool full = false;

    bool push(const SDriveRecord& record) noexcept override {
        if (full) {
            return false;
        }
        records.push_back(record);
        return true;
    }

    [[nodiscard]]
    std::size_t count(EKind kind) const {
        std::size_t n = 0U;
        for (const SDriveRecord& record : records) {
            n += record.kind == kind ? 1U : 0U;
        }
        return n;
    }
};

class CFakeWallClock final : public cvc::diagnostics::IWallClock {
public:
    std::int64_t nowUtcMs() const noexcept override { return 5000; }
};

class CDriveLoggerTest : public ::testing::Test {
protected:
    void SetUp() override {
        valuesWriter_.publish(SVehicleValues{});
        gpsWriter_.publish(SGpsStatus{});
    }

    void setDriving(float speedKmh, float rpm) {
        SVehicleValues values;
        values.vehicleSpeedKmh = speedKmh;
        values.engineSpeedRpm = rpm;
        valuesWriter_.publish(values);
    }

    void setEngineOff() {
        SVehicleValues values;
        values.vehicleSpeedKmh = 0.0F;
        values.engineSpeedRpm = 0.0F;
        valuesWriter_.publish(values);
    }

    void setGpsSpeed(float speedKmh) {
        SGpsStatus status;
        SGpsFix fix;
        fix.utcMs = 1796220309000;
        fix.speedKmh = speedKmh;
        status.fix = fix;
        status.receivedAt = clock_.now();
        gpsWriter_.publish(status);
    }

    void runFor(std::chrono::milliseconds duration) {
        const auto end = clock_.now() + duration;
        while (clock_.now() < end) {
            clock_.advance(20ms);
            logger_.step();
        }
    }

    CFakeClock clock_;
    CFakeWallClock wallClock_;
    CStatusEntry<SVehicleValues> values_;
    CStatusWriter<SVehicleValues> valuesWriter_ = values_.writer();
    CStatusEntry<SGpsStatus> gps_;
    CStatusWriter<SGpsStatus> gpsWriter_ = gps_.writer();
    CGearEstimator gearEstimator_{kRatios};
    CFakeSink sink_;
    CDriveLogger logger_{clock_, wallClock_, values_.reader(), gps_.reader(), gearEstimator_, sink_};
};

}  // namespace

// SW_LOG_001
TEST_F(CDriveLoggerTest, NoDriveWhileTheEngineIsOff) {
    setEngineOff();

    runFor(2s);

    EXPECT_TRUE(sink_.records.empty());
    EXPECT_FALSE(logger_.inDrive());
}

// SW_LOG_001 SW_LOG_002
TEST_F(CDriveLoggerTest, ADriveStartsWhenTheEngineRunsAndIsSampledFiveTimesASecond) {
    setDriving(0.0F, 800.0F);

    runFor(1s);

    ASSERT_FALSE(sink_.records.empty());
    EXPECT_EQ(sink_.records.front().kind, EKind::kStart);
    EXPECT_EQ(sink_.count(EKind::kSample), 5U);
    EXPECT_TRUE(logger_.inDrive());
}

// SW_LOG_002
TEST_F(CDriveLoggerTest, ASampleHasTheValuesTheGearAndThePosition) {
    setDriving(50.0F, 50.0F * 47.0F);
    setGpsSpeed(52.0F);

    runFor(20ms);

    const SDriveRecord& sample = sink_.records.back();
    ASSERT_EQ(sample.kind, EKind::kSample);
    EXPECT_EQ(sample.sample.gear, std::uint8_t{3});
    EXPECT_FLOAT_EQ(sample.sample.values.vehicleSpeedKmh.value_or(0.0F), 50.0F);
    ASSERT_TRUE(sample.sample.position.has_value());
    EXPECT_TRUE(sample.sample.time.synchronised);
}

// SW_LOG_002 SW_GPS_005
TEST_F(CDriveLoggerTest, WithoutGpsTheTimeIsNotSynchronised) {
    setDriving(50.0F, 2000.0F);

    runFor(20ms);

    EXPECT_FALSE(sink_.records.back().sample.time.synchronised);
    EXPECT_EQ(sink_.records.back().sample.time.utcMs, 5000);
}

// SW_LOG_001
TEST_F(CDriveLoggerTest, ADriveEnds30sAfterTheEngineStops) {
    setDriving(30.0F, 1500.0F);
    runFor(1s);
    setEngineOff();

    runFor(29980ms);
    EXPECT_TRUE(logger_.inDrive());

    runFor(20ms);
    EXPECT_FALSE(logger_.inDrive());
    EXPECT_EQ(sink_.records.back().kind, EKind::kEnd);
}

// SW_LOG_001
TEST_F(CDriveLoggerTest, AShortStopIsTheSameDrive) {
    setDriving(30.0F, 1500.0F);
    runFor(1s);
    setEngineOff();
    runFor(10s);

    setDriving(30.0F, 1500.0F);
    runFor(1s);

    EXPECT_EQ(sink_.count(EKind::kStart), 1U);
    EXPECT_EQ(logger_.drives(), 1U);
}

// SW_LOG_001
TEST_F(CDriveLoggerTest, FinishEndsTheDriveInProgress) {
    setDriving(30.0F, 1500.0F);
    runFor(1s);

    logger_.finish();

    EXPECT_EQ(sink_.records.back().kind, EKind::kEnd);
    EXPECT_EQ(sink_.records.back().summary.samples, 5U);
}

// SW_LOG_004
TEST_F(CDriveLoggerTest, TheEndHasTheSpeedComparison) {
    setDriving(50.0F, 2000.0F);
    setGpsSpeed(48.0F);
    runFor(1s);

    logger_.finish();

    const auto& difference = sink_.records.back().summary.speedDifference;
    EXPECT_EQ(difference.samples, 5U);
    EXPECT_NEAR(difference.meanKmh, -2.0, 1e-6);  // The speedometer reads 2 km/h high.
    EXPECT_NEAR(difference.maxAbsKmh, 2.0, 1e-6);
}

// SW_LOG_003
TEST_F(CDriveLoggerTest, CountsTheRecordsTheWriterCouldNotTake) {
    sink_.full = true;
    setDriving(30.0F, 1500.0F);

    runFor(200ms);

    EXPECT_EQ(logger_.lostRecords(), 2U);  // The start and the first sample.
}

// SW_LOG_002
TEST_F(CDriveLoggerTest, DoesNotAllocateWhileRunningACycle) {
    setDriving(30.0F, 1500.0F);
    sink_.records.reserve(16U);
    runFor(20ms);

    const std::size_t before = cvc::test::allocationCount();
    clock_.advance(200ms);
    logger_.step();
    const std::size_t after = cvc::test::allocationCount();

    EXPECT_EQ(after - before, 0U);
}
