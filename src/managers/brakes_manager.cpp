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
                   kFaultCount),
      statusWriter_(std::move(statusWriter)) {}

bool CBrakesManager::onInit() noexcept {
    lastMessage_ = comm::SBrakeStatus{};
    return true;
}

void CBrakesManager::onMessage(const comm::TPayload& payload) noexcept {
    comm::decode(payload, lastMessage_);
    reportBitStatus(toBitStatus(lastMessage_.brakeBitStatus));
}

void CBrakesManager::onCycle() noexcept {
    SBrakeUnitStatus status;
    status.unitSilent = isUnitSilent();
    if (!hasAcceptedMessage() || status.unitSilent) {
        status.pedal = EBrakePedal::kUnknown;
    } else {
        status.pedal = lastMessage_.brakePedalPressed ? EBrakePedal::kPressed : EBrakePedal::kReleased;
        status.vehicleSpeedKmh = lastMessage_.vehicleSpeedKmh;
    }
    statusWriter_.publish(status);
}

// Only a message from a unit that is reporting counts: a silent unit is the silence fault instead (SW_BRK_003).
bool CBrakesManager::isFaultConditionPresent(std::size_t fault) const noexcept {
    const bool reporting = hasAcceptedMessage() && !isUnitSilent();
    switch (fault) {
        case kAbsFault:
            return reporting && lastMessage_.absFault;
        case kImplausiblePressure: {
            if (!reporting || !lastMessage_.brakePressureBar.has_value()) {
                return false;
            }
            const float pressureBar = *lastMessage_.brakePressureBar;
            return lastMessage_.brakePedalPressed ? pressureBar < kPressedMinPressureBar
                                                  : pressureBar > kReleasedMaxPressureBar;
        }
        default:
            return false;
    }
}

}  // namespace cvc::managers
