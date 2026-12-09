#include "drive_log/drive_logger.hpp"

namespace cvc::drive_log {

namespace {

[[nodiscard]]
bool engineRunning(const vehicle::SVehicleValues& values) noexcept {
    return values.engineSpeedRpm.has_value() && *values.engineSpeedRpm > 0.0F;
}

}  // namespace

CDriveLogger::CDriveLogger(core::IClock& clock, const diagnostics::IWallClock& systemClock,
                           const shared_buffer::CStatusEntry<vehicle::SVehicleValues>& valuesReader,
                           const shared_buffer::CStatusEntry<gps::SGpsStatus>& gpsReader,
                           const vehicle::CGearEstimator& gearEstimator, IDriveRecordSink& sink) noexcept
    : clock_(clock),
      systemClock_(systemClock),
      valuesReader_(valuesReader),
      gpsReader_(gpsReader),
      gearEstimator_(gearEstimator),
      sink_(sink) {}

bool CDriveLogger::init() noexcept {
    return true;
}

void CDriveLogger::step() noexcept {
    const core::TTimePoint now = clock_.now();
    const bool running = valuesReader_.hasValue() && engineRunning(valuesReader_.value());
    if (running) {
        engineLastRunning_ = now;
    }
    if (!inDrive_) {
        if (running) {
            startDrive(now);
        }
        return;
    }
    if (!running && now - engineLastRunning_ >= kDriveEndTime) {
        endDrive(now);
        return;
    }
    if (now >= nextSample_) {
        sample(now);
        nextSample_ += kSamplePeriod;
        if (nextSample_ <= now) {
            nextSample_ = now + kSamplePeriod;  // After a long stall, no burst of samples.
        }
    }
}

void CDriveLogger::finish() noexcept {
    if (inDrive_) {
        endDrive(clock_.now());
    }
}

bool CDriveLogger::inDrive() const noexcept {
    return inDrive_;
}

std::uint32_t CDriveLogger::drives() const noexcept {
    return drives_;
}

std::uint64_t CDriveLogger::lostRecords() const noexcept {
    return lostRecords_;
}

gps::STimestamp CDriveLogger::timestamp(core::TTimePoint now) const noexcept {
    return gps::timestampNow(gpsReader_.hasValue() ? gpsReader_.value() : gps::SGpsStatus{}, now, systemClock_);
}

void CDriveLogger::startDrive(core::TTimePoint now) noexcept {
    inDrive_ = true;
    ++drives_;
    summary_ = SDriveSummary{};
    summary_.start = timestamp(now);
    speedComparison_.reset();
    nextSample_ = now;

    record_.kind = SDriveRecord::EKind::kStart;
    record_.summary = summary_;
    push(record_);
    sample(now);
    nextSample_ = now + kSamplePeriod;
}

void CDriveLogger::sample(core::TTimePoint now) noexcept {
    record_.kind = SDriveRecord::EKind::kSample;
    SDriveSample& current = record_.sample;
    current.time = timestamp(now);
    current.values = valuesReader_.hasValue() ? valuesReader_.value() : vehicle::SVehicleValues{};
    current.position = gpsReader_.hasValue() ? gpsReader_.value().fix : std::nullopt;
    current.gear = gearEstimator_.estimate(current.values.vehicleSpeedKmh, current.values.engineSpeedRpm);
    if (current.position.has_value() && current.values.vehicleSpeedKmh.has_value()) {
        speedComparison_.add(current.position->speedKmh, *current.values.vehicleSpeedKmh);
    }
    ++summary_.samples;
    push(record_);
}

void CDriveLogger::endDrive(core::TTimePoint now) noexcept {
    inDrive_ = false;
    summary_.end = timestamp(now);
    summary_.speedDifference = speedComparison_.result();
    record_.kind = SDriveRecord::EKind::kEnd;
    record_.summary = summary_;
    push(record_);
}

void CDriveLogger::push(const SDriveRecord& record) noexcept {
    if (!sink_.push(record)) {
        ++lostRecords_;
    }
}

}  // namespace cvc::drive_log
