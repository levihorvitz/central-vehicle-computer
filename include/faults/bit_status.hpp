#pragma once

#include <cstdint>

namespace cvc::faults {

// The status of a unit's latest self-test, power-on or initiated, as its manager passes it to the manager base
// (ADR 0012, ADR 0016).
// [SW_MGR_011]
enum class EBitStatus : std::uint8_t {
    kRunning,
    kPassed,
    kFailed,
};

}  // namespace cvc::faults
