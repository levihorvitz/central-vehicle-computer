#include "diagnostics/initiated_bit_runner.hpp"

#include <cassert>

#include "faults/bit_status.hpp"

namespace cvc::diagnostics {

using faults::EBitStatus;

CInitiatedBitRunner::CInitiatedBitRunner(core::IClock& clock, comm::ICanBus& bus,
                                         comm::CInterfaceStatus& interfaceStatus) noexcept
    : clock_(clock), sender_(bus, interfaceStatus) {}

bool CInitiatedBitRunner::addUnit(comm::EBitTarget unit,
                                  shared_buffer::CStatusReader<shared_buffer::SUnitFaults> faultsReader) noexcept {
    if (started_ || unit == comm::EBitTarget::kNone || unitCount_ == kMaxUnits || find(unit) != nullptr) {
        return false;
    }
    units_[unitCount_].unit = unit;
    units_[unitCount_].faultsReader = faultsReader;
    ++unitCount_;
    return true;
}

bool CInitiatedBitRunner::init() noexcept {
    sender_.reset();
    testing_ = nullptr;
    phase_ = EPhase::kIdle;
    initialized_ = true;
    return true;
}

EInitiatedBitStart CInitiatedBitRunner::start(comm::EBitTarget unit) noexcept {
    if (phase_ == EPhase::kRequested || phase_ == EPhase::kRunning) {
        return EInitiatedBitStart::kBusy;
    }
    const SUnit* const found = find(unit);
    if (found == nullptr) {
        return EInitiatedBitStart::kUnknownUnit;
    }
    testing_ = found;
    phase_ = EPhase::kRequested;  // A result not taken is dropped: only the latest request is answered.
    startTime_ = clock_.now();
    return EInitiatedBitStart::kStarted;
}

bool CInitiatedBitRunner::takeResult(EInitiatedBitResult& result) noexcept {
    if (phase_ != EPhase::kDone) {
        return false;
    }
    result = result_;
    phase_ = EPhase::kIdle;
    testing_ = nullptr;
    return true;
}

void CInitiatedBitRunner::step() noexcept {
    assert(initialized_ && "step() called before init() (ADR 0020)");
    started_ = true;

    if (phase_ == EPhase::kRequested || phase_ == EPhase::kRunning) {
        const std::optional<EBitStatus> status = bitStatus();
        if (phase_ == EPhase::kRequested && status == EBitStatus::kRunning) {
            phase_ = EPhase::kRunning;
        } else if (phase_ == EPhase::kRunning && status.has_value() && *status != EBitStatus::kRunning) {
            finish(*status == EBitStatus::kPassed ? EInitiatedBitResult::kPassed : EInitiatedBitResult::kFailed);
        }
        if ((phase_ == EPhase::kRequested || phase_ == EPhase::kRunning) && clock_.now() - startTime_ >= kTimeout) {
            finish(EInitiatedBitResult::kNoResponse);
        }
    }

    comm::SBitRequest request;
    request.bitTarget = phase_ == EPhase::kRequested ? testing_->unit : comm::EBitTarget::kNone;
    sender_.send(request);
}

std::uint64_t CInitiatedBitRunner::failedSends() const noexcept {
    return sender_.failedSends();
}

const CInitiatedBitRunner::SUnit* CInitiatedBitRunner::find(comm::EBitTarget unit) const noexcept {
    for (std::size_t i = 0U; i < unitCount_; ++i) {
        if (units_[i].unit == unit) {
            return &units_[i];
        }
    }
    return nullptr;
}

// The status in the unit's last accepted message; empty while the unit is silent, so a silent unit is no
// response rather than the result of an old message.
std::optional<EBitStatus> CInitiatedBitRunner::bitStatus() const noexcept {
    const shared_buffer::SUnitFaults& faults = testing_->faultsReader.value();
    if (faults.silenceFaultActive) {
        return std::nullopt;
    }
    return faults.bitStatus;
}

void CInitiatedBitRunner::finish(EInitiatedBitResult result) noexcept {
    result_ = result;
    phase_ = EPhase::kDone;
}

}  // namespace cvc::diagnostics
