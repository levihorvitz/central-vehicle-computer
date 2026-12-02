#pragma once

#include <cstdint>

namespace cvc::managers {

// The counters of the central computer's own health that the health monitor watches (SW_HLT_001 to SW_HLT_003).
class IHealthCounters {
public:
    virtual ~IHealthCounters() = default;

    // Cycles that overran, since the start.
    [[nodiscard]]
    virtual std::uint64_t overruns() const noexcept = 0;

    // Received frames lost before the logic thread took them, since the start.
    [[nodiscard]]
    virtual std::uint64_t receiveLosses() const noexcept = 0;

    [[nodiscard]]
    virtual bool interfaceLost() const noexcept = 0;
};

}  // namespace cvc::managers
