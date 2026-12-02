#pragma once

#include <cstdint>

#include "faults/bit_status.hpp"

namespace cvc::simulation {

// The power-on self-test of a simulated unit: Running for its first kRunningSteps steps (200 ms at 20 ms),
// then Passed, or Failed while a failure is injected (ADR 0012).
class CSimulatedPowerOnBit final {
public:
    static constexpr std::uint32_t kRunningSteps = 10U;

    CSimulatedPowerOnBit() = default;

    // Call once per step of the unit.
    void advance() noexcept {
        if (steps_ < kRunningSteps) {
            ++steps_;
        }
    }

    void setFailing(bool failing) noexcept { failing_ = failing; }

    [[nodiscard]]
    bool isFailing() const noexcept {
        return failing_;
    }

    [[nodiscard]]
    faults::EBitStatus status() const noexcept {
        if (steps_ < kRunningSteps) {
            return faults::EBitStatus::kRunning;
        }
        return failing_ ? faults::EBitStatus::kFailed : faults::EBitStatus::kPassed;
    }

    // The status as the BitStatus signal of a status message (EEngineBitStatus, EBrakeBitStatus, ELightBitStatus).
    template <typename TMessageBitStatus>
    [[nodiscard]]
    TMessageBitStatus messageStatus() const noexcept {
        switch (status()) {
            case faults::EBitStatus::kRunning:
                return TMessageBitStatus::kRunning;
            case faults::EBitStatus::kPassed:
                return TMessageBitStatus::kPassed;
            case faults::EBitStatus::kFailed:
                return TMessageBitStatus::kFailed;
        }
        return TMessageBitStatus::kFailed;
    }

private:
    std::uint32_t steps_ = 0U;
    bool failing_ = false;
};

}  // namespace cvc::simulation
