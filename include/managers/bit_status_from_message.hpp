#pragma once

#include <optional>

#include "faults/bit_status.hpp"

namespace cvc::managers {

// Converts the BitStatus signal of a unit's status message (EEngineBitStatus, EBrakeBitStatus,
// ELightBitStatus, all with the values Running, Passed and Failed) to the manager base's EBitStatus.
// A value the ICD does not allow (SW_CODEC_003) counts as Failed: the unit's self-test result cannot be trusted.
template <typename TMessageBitStatus>
[[nodiscard]]
faults::EBitStatus toBitStatus(const std::optional<TMessageBitStatus>& status) noexcept {
    if (!status.has_value()) {
        return faults::EBitStatus::kFailed;
    }
    switch (*status) {
        case TMessageBitStatus::kRunning:
            return faults::EBitStatus::kRunning;
        case TMessageBitStatus::kPassed:
            return faults::EBitStatus::kPassed;
        case TMessageBitStatus::kFailed:
            return faults::EBitStatus::kFailed;
    }
    return faults::EBitStatus::kFailed;
}

}  // namespace cvc::managers
