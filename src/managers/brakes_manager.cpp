#include "managers/brakes_manager.hpp"

#include <cstddef>
#include <utility>

#include "managers/bit_status_from_message.hpp"

namespace cvc::managers {

using shared_buffer::EBrakePedal;
using shared_buffer::SBrakeUnitStatus;

CBrakesManager::CBrakesManager(
    core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
    shared_buffer::CStatusWriter<SBrakeUnitStatus> statusWriter,
    shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter,
    shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader) noexcept
    : CManagerBase(clock, dispatcher, comm::SBrakeStatus::kId, std::move(faultsWriter), std::move(clearRequestsReader),
                   kSilenceSeverity, kFaultSeverities),
      statusWriter_(std::move(statusWriter)) {}

bool CBrakesManager::onInit() noexcept {
    latest_ = comm::SBrakeStatus{};
    hasMessage_ = false;
    return true;
}

void CBrakesManager::onMessage(const comm::TPayload& payload) noexcept {
    comm::decode(payload, latest_);
    hasMessage_ = true;
    reportBitStatus(toBitStatus(latest_.brakeBitStatus));
}

void CBrakesManager::onCycle() noexcept {
    SBrakeUnitStatus status;
    status.unitSilent = isUnitSilent();
    if (!hasMessage_ || status.unitSilent) {
        status.pedal = EBrakePedal::kUnknown;
    } else {
        status.pedal = latest_.brakePedalPressed ? EBrakePedal::kPressed : EBrakePedal::kReleased;
        status.vehicleSpeedKmh = latest_.vehicleSpeedKmh;
    }
    statusWriter_.publish(status);
}

// Only a message from a unit that is reporting counts: a silent unit is the silence fault instead (SW_BRK_003).
bool CBrakesManager::isFaultConditionPresent(std::size_t fault) const noexcept {
    const bool reporting = hasMessage_ && !isUnitSilent();
    switch (fault) {
        case kAbsFault:
            return reporting && latest_.absFault;
        case kImplausiblePressure: {
            if (!reporting || !latest_.brakePressureBar.has_value()) {
                return false;
            }
            const float pressureBar = *latest_.brakePressureBar;
            return latest_.brakePedalPressed ? pressureBar < kPressedMinPressureBar
                                             : pressureBar > kReleasedMaxPressureBar;
        }
        default:
            return false;
    }
}

}  // namespace cvc::managers
