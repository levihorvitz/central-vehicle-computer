#pragma once

#include <cstddef>
#include <initializer_list>

#include "faults/fault_severity.hpp"
#include "faults/unit_fault_severities.hpp"

namespace cvc::test {

// The fault severities of one source, as the fault configuration gives them (ADR 0023); tests use the
// default severities that the managers' requirements state.
inline faults::SUnitFaultSeverities unitSeverities(faults::EFaultSeverity silence, faults::EFaultSeverity selfTest,
                                                   std::initializer_list<faults::EFaultSeverity> unitFaults) {
    faults::SUnitFaultSeverities severities;
    severities.silence = silence;
    severities.selfTest = selfTest;
    std::size_t i = 0U;
    for (const faults::EFaultSeverity severity : unitFaults) {
        severities.faults.at(i) = severity;
        ++i;
    }
    return severities;
}

}  // namespace cvc::test
