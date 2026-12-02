#pragma once

#include <array>
#include <cstddef>

#include "diagnostics/dtc.hpp"

namespace cvc::diagnostics {

// The DTC of each fault of one unit, as published in its SUnitFaults; kNoDtc for a fault without one.
struct SUnitDtcs {
    static constexpr std::size_t kMaxFaults = 8U;  // As CManagerBase::kMaxUnitFaults.

    TDtcCode silence = kNoDtc;
    TDtcCode powerOnBit = kNoDtc;
    std::array<TDtcCode, kMaxFaults> faults{};  // faults[i] for bit i of SUnitFaults::activeFaults.
};

}  // namespace cvc::diagnostics
