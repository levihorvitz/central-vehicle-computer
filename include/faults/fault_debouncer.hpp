#pragma once

#include "core/clock.hpp"

namespace cvc::faults {

// Decides whether one fault is active from its condition, checked once per cycle: time-based
// debouncing on the system clock (ADR 0010), and latching for faults that must not clear by themselves.
class CFaultDebouncer final {
public:
    CFaultDebouncer() = default;

    CFaultDebouncer(const CFaultDebouncer&) = delete;
    CFaultDebouncer& operator=(const CFaultDebouncer&) = delete;
    CFaultDebouncer(CFaultDebouncer&&) = delete;
    CFaultDebouncer& operator=(CFaultDebouncer&&) = delete;
    ~CFaultDebouncer() = default;

    // Makes the fault inactive. A latching fault, once active, stays active until the next reset().
    // [SW_FLT_004]
    void reset(bool latching) noexcept;

    // [SW_FLT_002] [SW_FLT_003] [SW_FLT_004] [SW_FLT_005]
    void update(bool conditionPresent, core::TTimePoint now) noexcept;

    [[nodiscard]]
    bool isActive() const noexcept;

private:
    bool latching_ = false;
    bool active_ = false;
    bool confirming_ = false;  // Inactive, and the condition was present at every check since firstPresent_.
    bool clearing_ = false;    // Active, and the condition was absent at every check since firstAbsent_.
    core::TTimePoint firstPresent_{};
    core::TTimePoint firstAbsent_{};
};

}  // namespace cvc::faults
