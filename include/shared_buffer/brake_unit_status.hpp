#pragma once

#include <cstdint>
#include <optional>

namespace cvc::shared_buffer {

enum class EBrakePedal : std::uint8_t {
    kUnknown,  // No message accepted since init, or the brake unit is silent.
    kReleased,
    kPressed,
};

// Published by the brakes manager every cycle. A status, not an event (ADR 0003): only the
// latest pedal state matters, and a lost update is corrected in the next cycle.
// [SW_BRK_001] [SW_BRK_007]
struct SBrakeUnitStatus {
    EBrakePedal pedal = EBrakePedal::kUnknown;
    // From the wheel speed sensors; empty when unknown, for the same reasons as the pedal, or out of range.
    std::optional<float> vehicleSpeedKmh{};
    bool unitSilent = false;
};

}  // namespace cvc::shared_buffer
