#pragma once

#include <cstdint>

namespace cvc::diagnostics {

// Calendar time, for the time a DTC was confirmed (SW_DIAG_002). Unlike core::IClock it is not monotonic:
// it can be set, so it is never used to measure durations.
class IWallClock {
public:
    virtual ~IWallClock() = default;

    // UTC, in milliseconds since 1970-01-01.
    [[nodiscard]]
    virtual std::int64_t nowUtcMs() const noexcept = 0;
};

}  // namespace cvc::diagnostics
