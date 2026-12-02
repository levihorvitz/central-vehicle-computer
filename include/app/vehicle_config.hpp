#pragma once

#include "vehicle/gear_estimator.hpp"

// The configuration of the car stage for the target vehicle, a 2015 Peugeot 208 with a 5-speed manual
// gearbox (SYS_VEH_003).
namespace cvc::app {

// Engine speed per vehicle speed in each gear, rpm per km/h. PLACEHOLDERS, typical of a small car with a
// 5-speed gearbox, until they are measured on the car: drive at steady speed in each gear and take the
// median of engine_speed_rpm / vehicle_speed_kmh from the drive log (docs/design/drive_logger.md).
inline constexpr vehicle::SGearRatios kGearRatios{{130.0F, 70.0F, 47.0F, 36.0F, 29.0F, 0.0F}, 5U};

}  // namespace cvc::app
