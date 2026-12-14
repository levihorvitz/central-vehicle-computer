#pragma once

#include <array>
#include <cstddef>

#include "faults/fault_severity.hpp"

namespace cvc::faults {

// The severity of each fault of one fault source, a unit's manager or the health monitor, as the fault
// configuration gives them (ADR 0023). faults[i] is the severity of fault i of the source's fault table.
// [SW_MGR_009] [SW_MGR_010]
struct SUnitFaultSeverities {
    static constexpr std::size_t kMaxFaults = 8U;  // As CManagerBase::kMaxUnitFaults and SUnitDtcs::kMaxFaults.

    EFaultSeverity silence = EFaultSeverity::kInfo;
    EFaultSeverity selfTest = EFaultSeverity::kInfo;
    std::array<EFaultSeverity, kMaxFaults> faults{};
};

}  // namespace cvc::faults
