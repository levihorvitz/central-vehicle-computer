#pragma once

#include <optional>

namespace cvc::vehicle {

// The values read from the real vehicle with OBD-II, published by the OBD poller every cycle (SW_OBD_005).
// A value is empty when unknown: never read, or not read again within CObdPoller::kValueMaxAge.
struct SVehicleValues {
    std::optional<float> vehicleSpeedKmh{};
    std::optional<float> engineSpeedRpm{};
    std::optional<float> coolantTempDegC{};
    std::optional<float> moduleVoltageV{};
};

}  // namespace cvc::vehicle
