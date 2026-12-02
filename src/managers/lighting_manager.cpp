#include "managers/lighting_manager.hpp"

#include <cstddef>

#include "managers/bit_status_from_message.hpp"

#include "comm/can_frame.hpp"
#include "comm/message_codec.hpp"

namespace cvc::managers {

using shared_buffer::EBrakePedal;
using shared_buffer::SBrakeUnitStatus;

CLightingManager::CLightingManager(core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
                                   const shared_buffer::CStatusEntry<SBrakeUnitStatus>& brakeUnit, comm::ICanBus& bus,
                                   comm::CInterfaceStatus& interfaceStatus,
                                   shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>& faults) noexcept
    : CManagerBase(clock, dispatcher, comm::SLightStatus::kId, faults, kSilenceSeverity, kFaultSeverities),
      brakeUnit_(brakeUnit),
      bus_(bus),
      interfaceStatus_(interfaceStatus),
      commandE2e_(comm::SLightCommand::kId) {}

std::uint64_t CLightingManager::failedSends() const noexcept {
    return failedSends_;
}

bool CLightingManager::onInit() noexcept {
    commandE2e_ = comm::CE2eSender(comm::SLightCommand::kId);
    failedSends_ = 0U;
    latest_ = comm::SLightStatus{};
    hasMessage_ = false;
    lastRequested_ = true;
    return true;
}

void CLightingManager::onMessage(const comm::TPayload& payload) noexcept {
    comm::decode(payload, latest_);
    hasMessage_ = true;
    reportPowerOnBit(toBitStatus(latest_.lightBitStatus));
}

void CLightingManager::onCycle() noexcept {
    lastRequested_ = brakeLightsRequested();
    sendCommand(lastRequested_);
}

bool CLightingManager::brakeLightsRequested() const noexcept {
    // Unknown pedal state turns the lights on: a missed brake light is the dangerous failure (SW_LGT_002).
    return !brakeUnit_.hasValue() || brakeUnit_.value().pedal != EBrakePedal::kReleased;
}

void CLightingManager::sendCommand(bool brakeLightsOn) noexcept {
    comm::SLightCommand command;
    command.brakeLightsRequest = brakeLightsOn;

    comm::SCanFrame frame;
    frame.id = comm::SLightCommand::kId;
    frame.dlc = comm::kMaxCanDlc;
    if (comm::encode(command, frame.data) != comm::EEncodeResult::kOk) {
        ++failedSends_;
        return;
    }
    commandE2e_.protect(frame.data);

    switch (bus_.send(frame)) {
        case comm::ESendResult::kAccepted:
            return;
        case comm::ESendResult::kInterfaceLost:
            interfaceStatus_.markLost();
            break;
        case comm::ESendResult::kNotOpen:
        case comm::ESendResult::kInvalidFrame:
        case comm::ESendResult::kNotPermitted:
        case comm::ESendResult::kBufferFull:
            break;
    }
    ++failedSends_;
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
