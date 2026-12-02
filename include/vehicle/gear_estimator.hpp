#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace cvc::vehicle {

// The engine speed per vehicle speed in each gear, rpm per km/h: the gear ratio times the final drive ratio,
// over the wheel circumference. Measured on the car from a logged drive: rpm / speed at steady speed in each
// gear (docs/design/drive_logger.md).
struct SGearRatios {
    static constexpr std::size_t kMaxGears = 6U;

    std::array<float, kMaxGears> rpmPerKmh{};  // Gear 1 first; ratios[i] for gear i + 1, decreasing.
    std::size_t gears = 0U;
};

// Estimates the engaged gear of a manual car from engine speed and vehicle speed (SYS_VEH_003): the gear
// whose rpm per km/h is nearest to the measured one, if it is within kTolerance of it. No gear while the
// clutch slips, in neutral, or too slow to tell.
class CGearEstimator final {
public:
    static constexpr float kMinSpeedKmh = 10.0F;         // [SW_GEAR_002]
    static constexpr float kMinEngineSpeedRpm = 600.0F;  // [SW_GEAR_002]
    static constexpr float kTolerance = 0.08F;           // [SW_GEAR_001]

    explicit CGearEstimator(const SGearRatios& ratios) noexcept;

    // The gear, 1 to the number of gears, or empty when it cannot be told.
    // [SW_GEAR_001] [SW_GEAR_002]
    [[nodiscard]]
    std::optional<std::uint8_t> estimate(const std::optional<float>& vehicleSpeedKmh,
                                         const std::optional<float>& engineSpeedRpm) const noexcept;

private:
    SGearRatios ratios_;
};

}  // namespace cvc::vehicle
