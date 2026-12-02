#pragma once

#include <cstdint>

namespace cvc::faults {

// The result of a unit's power-on self-test, as its manager passes it to the manager base (ADR 0012).
// [SW_MGR_011]
enum class EBitStatus : std::uint8_t {
    kRunning,
    kPassed,
    kFailed,
};

}  // namespace cvc::faults
