#include "managers/health_monitor.hpp"

#include <cassert>
#include <optional>

namespace cvc::managers {

using faults::EFaultSeverity;

CHealthMonitor::CHealthMonitor(core::IClock& clock, const IHealthCounters& counters,
                               shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>& faults) noexcept
    : clock_(clock), counters_(counters), faults_(faults) {}

bool CHealthMonitor::init() noexcept {
    clearFaults();
    windowStart_ = clock_.now();
    overrunsAtWindowStart_ = counters_.overruns();
    lossesAtWindowStart_ = counters_.receiveLosses();
    overrunCondition_ = false;
    lossCondition_ = false;
    initialized_ = true;
    return true;
}

void CHealthMonitor::clearFaults() noexcept {
    for (std::size_t i = 0U; i < debouncers_.size(); ++i) {
        debouncers_[i].reset(kFaultSeverities[i] == EFaultSeverity::kCritical);
    }
}

void CHealthMonitor::step() noexcept {
    assert(initialized_ && "step() called before init() (ADR 0009)");
    const core::TTimePoint now = clock_.now();
    updateWindow(now);

    const std::array<bool, kFaultSeverities.size()> conditions{counters_.interfaceLost(), overrunCondition_,
                                                               lossCondition_};
    shared_buffer::SUnitFaults published;
    published.powerOnBitPassed = true;  // The central computer has no power-on BIT of its own yet.
    for (std::size_t i = 0U; i < debouncers_.size(); ++i) {
        debouncers_[i].update(conditions[i], now);
        if (!debouncers_[i].isActive()) {
            continue;
        }
        published.activeFaults |= std::uint32_t{1U} << i;
        if (!published.highestSeverity.has_value() || kFaultSeverities[i] > *published.highestSeverity) {
            published.highestSeverity = kFaultSeverities[i];
        }
    }
    faults_.publish(published);
}

// A condition decided at the end of a window holds until the end of the next one, long enough to be
// confirmed (SW_FLT_002); a window without growth makes it absent again.
void CHealthMonitor::updateWindow(core::TTimePoint now) noexcept {
    if (now - windowStart_ < kWindow) {
        return;
    }
    const std::uint64_t overruns = counters_.overruns();
    const std::uint64_t losses = counters_.receiveLosses();
    overrunCondition_ = overruns - overrunsAtWindowStart_ > kMaxOverrunsPerWindow;
    lossCondition_ = losses > lossesAtWindowStart_;
    windowStart_ = now;
    overrunsAtWindowStart_ = overruns;
    lossesAtWindowStart_ = losses;
}

}  // namespace cvc::managers
