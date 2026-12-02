#include "faults/fault_debouncer.hpp"

#include "app/system_config.hpp"

namespace cvc::faults {

void CFaultDebouncer::reset(bool latching) noexcept {
    latching_ = latching;
    active_ = false;
    confirming_ = false;
    clearing_ = false;
}

// Both durations are measured from the first check that saw the new condition, so the condition has
// lasted at least that long, whenever between two checks it really started (SW_FLT_002, SW_FLT_003).
void CFaultDebouncer::update(bool conditionPresent, core::TTimePoint now) noexcept {
    if (!active_) {
        if (!conditionPresent) {
            confirming_ = false;
            return;
        }
        if (!confirming_) {
            confirming_ = true;
            firstPresent_ = now;
        }
        if (now - firstPresent_ >= app::kFaultConfirmTime) {
            active_ = true;
            confirming_ = false;
        }
        return;
    }

    if (latching_ || conditionPresent) {
        clearing_ = false;
        return;
    }
    if (!clearing_) {
        clearing_ = true;
        firstAbsent_ = now;
    }
    if (now - firstAbsent_ >= app::kFaultClearTime) {
        active_ = false;
        clearing_ = false;
    }
}

bool CFaultDebouncer::isActive() const noexcept {
    return active_;
}

}  // namespace cvc::faults
