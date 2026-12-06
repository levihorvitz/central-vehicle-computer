#include "managers/dashboard_manager.hpp"

#include <cassert>

#include "faults/fault_severity.hpp"

namespace cvc::managers {

using faults::EFaultSeverity;

CDashboardManager::CDashboardManager(comm::ICanBus& bus, comm::CInterfaceStatus& interfaceStatus) noexcept
    : sender_(bus, interfaceStatus) {}

bool CDashboardManager::addUnit(const shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>& faultsReader,
                                const diagnostics::SUnitDtcs& dtcs) noexcept {
    if (started_ || unitCount_ == kMaxUnits) {
        return false;
    }
    units_[unitCount_].faultsReader = &faultsReader;
    units_[unitCount_].dtcs = dtcs;
    ++unitCount_;
    return true;
}

bool CDashboardManager::init() noexcept {
    sender_.reset();
    activeDtcCount_ = 0U;
    nextIndex_ = 0U;
    initialized_ = true;
    return true;
}

void CDashboardManager::step() noexcept {
    assert(initialized_ && "step() called before init() (ADR 0009)");
    started_ = true;

    comm::SDashboardStatus message;
    for (std::size_t u = 0U; u < unitCount_; ++u) {
        const shared_buffer::SUnitFaults& faults = units_[u].faultsReader->value();
        message.amberLamp = message.amberLamp || hasActiveSeverity(faults, EFaultSeverity::kWarning) ||
                            hasActiveSeverity(faults, EFaultSeverity::kDegraded);
        message.redLamp = message.redLamp || hasActiveSeverity(faults, EFaultSeverity::kCritical);
    }
    message.alert = message.redLamp;

    // One entry per message, in turn: the whole list reaches the dashboard within one cycle per entry.
    collectActiveDtcs();
    message.faultCount = static_cast<float>(activeDtcCount_);
    if (activeDtcCount_ > 0U) {
        if (nextIndex_ >= activeDtcCount_) {
            nextIndex_ = 0U;
        }
        message.faultIndex = static_cast<float>(nextIndex_);
        message.faultDtc = static_cast<float>(activeDtcs_[nextIndex_]);
        ++nextIndex_;
    } else {
        nextIndex_ = 0U;
    }
    sender_.send(message);
}

std::uint64_t CDashboardManager::failedSends() const noexcept {
    return sender_.failedSends();
}

// In the order the units were added, and in each unit the silence fault, the power-on BIT fault, then the
// faults by bit. A fault without a DTC is not in the list.
void CDashboardManager::collectActiveDtcs() noexcept {
    activeDtcCount_ = 0U;
    for (std::size_t u = 0U; u < unitCount_; ++u) {
        const shared_buffer::SUnitFaults& faults = units_[u].faultsReader->value();
        const diagnostics::SUnitDtcs& dtcs = units_[u].dtcs;
        if (faults.silenceFaultActive) {
            addActiveDtc(dtcs.silence);
        }
        if (faults.selfTestFaultActive) {
            addActiveDtc(dtcs.selfTest);
        }
        for (std::size_t i = 0U; i < diagnostics::SUnitDtcs::kMaxFaults; ++i) {
            if ((faults.activeFaults & (std::uint32_t{1U} << i)) != 0U) {
                addActiveDtc(dtcs.faults[i]);
            }
        }
    }
}

void CDashboardManager::addActiveDtc(diagnostics::TDtcCode code) noexcept {
    if (code != diagnostics::kNoDtc && activeDtcCount_ < kMaxActiveDtcs) {
        activeDtcs_[activeDtcCount_] = code;
        ++activeDtcCount_;
    }
}

}  // namespace cvc::managers
