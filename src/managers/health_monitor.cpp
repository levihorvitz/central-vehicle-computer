#include "managers/health_monitor.hpp"

#include <cassert>
#include <optional>
#include <utility>

namespace cvc::managers {

using faults::EFaultSeverity;

CHealthMonitor::CHealthMonitor(
    core::IClock& clock, const IHealthCounters& counters,
    shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter,
    shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader) noexcept
    : clock_(clock),
      counters_(counters),
      faultsWriter_(std::move(faultsWriter)),
      clearRequestsReader_(std::move(clearRequestsReader)) {}

bool CHealthMonitor::setFaultSeverities(const faults::SUnitFaultSeverities& severities) noexcept {
    if (initialized_) {
        return false;
    }
    severities_ = severities;
    severitiesSet_ = true;
    return true;
}

void CHealthMonitor::reportInvalidConfiguration() noexcept {
    invalidConfiguration_ = true;
}

bool CHealthMonitor::init() noexcept {
    initialized_ = false;
    if (!severitiesSet_ || !clearRequestsReader_.isConnected()) {
        return false;
    }
    shared_buffer::SClearFaultsRequest request{};
    while (clearRequestsReader_.tryTake(request)) {
        // Requests from before this init(): every fault becomes inactive anyway.
    }
    resetFaults();
    windowStart_ = clock_.now();
    overrunsAtWindowStart_ = counters_.overruns();
    lossesAtWindowStart_ = counters_.receiveLosses();
    overrunCondition_ = false;
    lossCondition_ = false;
    initialized_ = true;
    return true;
}

void CHealthMonitor::resetFaults() noexcept {
    for (std::size_t i = 0U; i < debouncers_.size(); ++i) {
        debouncers_[i].reset(severities_.faults[i] == EFaultSeverity::kCritical);
    }
}

void CHealthMonitor::step() noexcept {
    assert(initialized_ && "step() called before init() (ADR 0020)");

    // A clear requested by a diagnostic tool takes effect before this cycle's faults are updated (SW_HLT_006).
    shared_buffer::SClearFaultsRequest request{};
    while (clearRequestsReader_.tryTake(request)) {
        resetFaults();
    }

    const core::TTimePoint now = clock_.now();
    updateWindow(now);

    const std::array<bool, kFaultCount> conditions{counters_.interfaceLost(), overrunCondition_, lossCondition_,
                                                   invalidConfiguration_, counters_.busOff()};
    shared_buffer::SUnitFaults published;
    published.powerOnBitPassed = true;  // The central computer has no power-on BIT of its own yet.
    for (std::size_t i = 0U; i < debouncers_.size(); ++i) {
        debouncers_[i].update(conditions[i], now);
        if (!debouncers_[i].isActive()) {
            continue;
        }
        published.activeFaults |= std::uint32_t{1U} << i;
        shared_buffer::addActiveSeverity(published, severities_.faults[i]);
    }
    faultsWriter_.publish(published);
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
