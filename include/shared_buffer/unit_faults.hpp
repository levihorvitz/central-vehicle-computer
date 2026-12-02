#pragma once

#include <cstdint>
#include <optional>

#include "faults/bit_status.hpp"
#include "faults/fault_severity.hpp"

namespace cvc::shared_buffer {

// The faults and the self-test status of one vehicle unit, published by its manager every cycle
// (SW_MGR_010). A status, not an event (ADR 0003): the vehicle state manager needs the faults active now.
struct SUnitFaults {
    bool powerOnBitPassed = false;     // The unit has reported its power-on self-test passed (SW_MGR_011).
    bool selfTestFaultActive = false;  // The self-test fault: power-on or initiated self-test (SW_MGR_011).
    // The self-test status in the unit's last accepted message; empty before the first one (SW_MGR_013).
    std::optional<faults::EBitStatus> bitStatus{};
    bool silenceFaultActive = false;                          // The unit-silent fault (SW_MGR_009).
    std::uint32_t activeFaults = 0U;                          // Bit i: fault i of the manager's fault table.
    std::optional<faults::EFaultSeverity> highestSeverity{};  // Empty when no fault is active.
    std::uint8_t activeSeverities = 0U;  // Bit s: a fault of severity s is active (the dashboard lamps).
};

// Adds one active fault of the given severity to the published faults.
inline void addActiveSeverity(SUnitFaults& faults, faults::EFaultSeverity severity) noexcept {
    if (!faults.highestSeverity.has_value() || severity > *faults.highestSeverity) {
        faults.highestSeverity = severity;
    }
    faults.activeSeverities =
        static_cast<std::uint8_t>(faults.activeSeverities | (1U << static_cast<unsigned>(severity)));
}

// Whether a fault of the given severity is active.
[[nodiscard]]
inline bool hasActiveSeverity(const SUnitFaults& faults, faults::EFaultSeverity severity) noexcept {
    return (faults.activeSeverities & (1U << static_cast<unsigned>(severity))) != 0U;
}

}  // namespace cvc::shared_buffer
