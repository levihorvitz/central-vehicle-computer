#pragma once

#include <cstdint>

namespace cvc::shared_buffer {

enum class EBrakePedal : std::uint8_t {
    kUnknown,  // No message accepted since init, or the brake unit is silent.
    kReleased,
    kPressed,
};

// Published by the brakes manager every cycle. A status, not an event (ADR 0003): only the
// latest pedal state matters, and a lost update is corrected in the next cycle.
// [SW_BRK_001]
struct SBrakeUnitStatus {
    EBrakePedal pedal = EBrakePedal::kUnknown;
    bool unitSilent = false;
};

}  // namespace cvc::shared_buffer
