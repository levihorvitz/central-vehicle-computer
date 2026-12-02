#pragma once

#include <cmath>

#include "drive_log/drive_record.hpp"

namespace cvc::drive_log {

// Accumulates GPS speed minus vehicle speed over a drive (SYS_LOC_002), from samples where both are known
// and the vehicle moves at kMinSpeedKmh or more: below it, GPS speed is mostly noise.
// [SW_LOG_004]
class CSpeedComparison final {
public:
    static constexpr float kMinSpeedKmh = 10.0F;

    void reset() noexcept { *this = CSpeedComparison{}; }

    void add(float gpsSpeedKmh, float vehicleSpeedKmh) noexcept {
        if (vehicleSpeedKmh < kMinSpeedKmh) {
            return;
        }
        const double difference = static_cast<double>(gpsSpeedKmh) - static_cast<double>(vehicleSpeedKmh);
        ++samples_;
        sum_ += difference;
        sumAbs_ += std::fabs(difference);
        if (std::fabs(difference) > maxAbs_) {
            maxAbs_ = std::fabs(difference);
        }
    }

    [[nodiscard]]
    SSpeedDifference result() const noexcept {
        SSpeedDifference result;
        result.samples = samples_;
        if (samples_ > 0U) {
            result.meanKmh = sum_ / samples_;
            result.meanAbsKmh = sumAbs_ / samples_;
            result.maxAbsKmh = maxAbs_;
        }
        return result;
    }

private:
    std::uint32_t samples_ = 0U;
    double sum_ = 0.0;
    double sumAbs_ = 0.0;
    double maxAbs_ = 0.0;
};

}  // namespace cvc::drive_log
