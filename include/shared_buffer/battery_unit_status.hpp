#pragma once

#include <optional>

namespace cvc::shared_buffer {

// Published by the battery manager every cycle. A status, not an event (ADR 0003). The voltage is empty
// when unknown: no message accepted since init, the battery unit silent, or a value the ICD does not allow.
// [SW_BAT_001]
struct SBatteryUnitStatus {
    std::optional<float> voltageV{};
    bool unitSilent = false;
};

}  // namespace cvc::shared_buffer
