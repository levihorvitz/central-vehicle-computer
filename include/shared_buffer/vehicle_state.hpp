#pragma once

#include <cstdint>

namespace cvc::shared_buffer {

// The vehicle state, published by the vehicle state manager every cycle (SW_VSM_003). The same values
// as the VehicleState signal in the ICD; kept separate so that readers do not depend on the ICD.
enum class EVehicleState : std::uint8_t {
    kStarting,  // Start-up time not over yet, and no Degraded or Critical fault (SW_VSM_002).
    kNormal,
    kLimited,
    kSafe,
};

}  // namespace cvc::shared_buffer
