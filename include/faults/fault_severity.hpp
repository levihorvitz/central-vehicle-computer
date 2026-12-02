#pragma once

#include <cstdint>

namespace cvc::faults {

// In increasing order, so the highest severity of several faults is the greatest value.
// [SW_FLT_001]
enum class EFaultSeverity : std::uint8_t {
    kInfo,
    kWarning,
    kDegraded,
    kCritical,
};

}  // namespace cvc::faults
