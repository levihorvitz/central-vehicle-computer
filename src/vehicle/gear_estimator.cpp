#include "vehicle/gear_estimator.hpp"

#include <cmath>

namespace cvc::vehicle {

CGearEstimator::CGearEstimator(const SGearRatios& ratios) noexcept : ratios_(ratios) {}

std::optional<std::uint8_t> CGearEstimator::estimate(const std::optional<float>& vehicleSpeedKmh,
                                                     const std::optional<float>& engineSpeedRpm) const noexcept {
    if (!vehicleSpeedKmh.has_value() || !engineSpeedRpm.has_value() || *vehicleSpeedKmh < kMinSpeedKmh ||
        *engineSpeedRpm < kMinEngineSpeedRpm) {
        return std::nullopt;
    }
    const float measured = *engineSpeedRpm / *vehicleSpeedKmh;
    std::optional<std::uint8_t> best{};
    float bestError = kTolerance;
    for (std::size_t i = 0U; i < ratios_.gears && i < SGearRatios::kMaxGears; ++i) {
        const float expected = ratios_.rpmPerKmh[i];
        if (expected <= 0.0F) {
            continue;
        }
        const float error = std::fabs(measured - expected) / expected;
        if (error <= bestError) {
            bestError = error;
            best = static_cast<std::uint8_t>(i + 1U);
        }
    }
    return best;
}

}  // namespace cvc::vehicle
