#include "diagnostics/dtc_recorder.hpp"

namespace cvc::diagnostics {

CDtcRecorder::CDtcRecorder(const IWallClock& wallClock, CDtcStore& store, IDtcSink& sink) noexcept
    : wallClock_(wallClock), store_(store), sink_(sink) {}

bool CDtcRecorder::addUnit(const shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>& faultsReader,
                           const SUnitDtcs& dtcs) noexcept {
    if (started_ || unitCount_ == kMaxUnits) {
        return false;
    }
    units_[unitCount_].faultsReader = &faultsReader;
    units_[unitCount_].dtcs = dtcs;
    ++unitCount_;
    return true;
}

bool CDtcRecorder::init() noexcept {
    return true;
}

void CDtcRecorder::step() noexcept {
    started_ = true;
    const std::int64_t nowUtcMs = wallClock_.nowUtcMs();

    for (std::size_t u = 0U; u < unitCount_; ++u) {
        SUnit& unit = units_[u];
        const shared_buffer::SUnitFaults& current = unit.faultsReader->value();
        record(unit.dtcs.silence, unit.previous.silenceFaultActive, current.silenceFaultActive, nowUtcMs);
        record(unit.dtcs.selfTest, unit.previous.selfTestFaultActive, current.selfTestFaultActive, nowUtcMs);
        for (std::size_t i = 0U; i < SUnitDtcs::kMaxFaults; ++i) {
            const std::uint32_t bit = std::uint32_t{1U} << i;
            record(unit.dtcs.faults[i], (unit.previous.activeFaults & bit) != 0U, (current.activeFaults & bit) != 0U,
                   nowUtcMs);
        }
        unit.previous = current;
    }

    // A change, including a clear by the diagnostic server, is handed over until the sink takes it.
    if (!hasOffered_ || store_.version() != offeredVersion_) {
        if (sink_.offer(store_.snapshot())) {
            offeredVersion_ = store_.version();
            hasOffered_ = true;
        }
    }
}

// A DTC is stored once per confirmation: in the cycle its fault goes from inactive to active (SW_DIAG_002).
void CDtcRecorder::record(TDtcCode code, bool wasActive, bool isActive, std::int64_t nowUtcMs) noexcept {
    if (code != kNoDtc && isActive && !wasActive) {
        static_cast<void>(store_.add(code, nowUtcMs));
    }
}

}  // namespace cvc::diagnostics
