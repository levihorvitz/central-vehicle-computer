#pragma once

#include <cstdint>

#include "faults/bit_status.hpp"

namespace cvc::simulation {

// The self-test of a simulated unit: Running for kRunningSteps steps (200 ms at 20 ms) after power-on or
// after restart(), then Passed, or Failed while a failure is injected (ADR 0012, ADR 0016).
class CSimulatedSelfTest final {
public:
    static constexpr std::uint32_t kRunningSteps = 10U;

    CSimulatedSelfTest() = default;

    // Call once per step of the unit.
    void advance() noexcept {
        if (steps_ < kRunningSteps) {
            ++steps_;
        }
    }

    // Runs the self-test again, as for an initiated self-test (BIT_REQUEST).
    void restart() noexcept { steps_ = 0U; }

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
