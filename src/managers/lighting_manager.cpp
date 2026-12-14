#include "managers/lighting_manager.hpp"

#include <cstddef>
#include <utility>

#include "managers/bit_status_from_message.hpp"

#include "comm/message_codec.hpp"

namespace cvc::managers {

using shared_buffer::EBrakePedal;
using shared_buffer::SBrakeUnitStatus;

CLightingManager::CLightingManager(
    core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
    shared_buffer::CStatusReader<SBrakeUnitStatus> brakeUnitReader, comm::ICanBus& bus,
    comm::CInterfaceStatus& interfaceStatus, shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter,
    shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader) noexcept
    : CManagerBase(clock, dispatcher, comm::SLightStatus::kId, std::move(faultsWriter), std::move(clearRequestsReader),
                   kSilenceSeverity, kFaultSeverities),
      brakeUnitReader_(brakeUnitReader),
      commandSender_(bus, interfaceStatus) {}

std::uint64_t CLightingManager::failedSends() const noexcept {
    return commandSender_.failedSends();
}

bool CLightingManager::onInit() noexcept {
    commandSender_.reset();
    latest_ = comm::SLightStatus{};
    hasMessage_ = false;
    lastRequested_ = true;
    return true;
}

void CLightingManager::onMessage(const comm::TPayload& payload) noexcept {
    comm::decode(payload, latest_);
    hasMessage_ = true;
    reportBitStatus(toBitStatus(latest_.lightBitStatus));
}

void CLightingManager::onCycle() noexcept {
    lastRequested_ = brakeLightsRequested();
    sendCommand(lastRequested_);
}

bool CLightingManager::brakeLightsRequested() const noexcept {
    // Unknown pedal state turns the lights on: a missed brake light is the dangerous failure (SW_LGT_002).
    return !brakeUnitReader_.hasValue() || brakeUnitReader_.value().pedal != EBrakePedal::kReleased;
}

void CLightingManager::sendCommand(bool brakeLightsOn) noexcept {
    comm::SLightCommand command;
    command.brakeLightsRequest = brakeLightsOn;
    commandSender_.send(command);
}

// Only a message from a unit that is reporting counts: a silent unit is the silence fault instead (SW_LGT_006).
bool CLightingManager::isFaultConditionPresent(std::size_t fault) const noexcept {
    const bool reporting = hasMessage_ && !isUnitSilent();
    switch (fault) {
        case kBrakeLightBulbFault:
            return reporting && latest_.brakeLightBulbFault;
        // The unit applies a command one or two cycles after it is sent, shorter than the 60 ms confirmation.
        case kCommandNotFollowed:
            return reporting && latest_.brakeLightsOn != lastRequested_;
        default:
            return false;
    }
}

}  // namespace cvc::managers
