#include "managers/lighting_manager.hpp"

#include "comm/can_frame.hpp"
#include "comm/message_codec.hpp"

namespace cvc::managers {

using shared_buffer::EBrakePedal;
using shared_buffer::SBrakeUnitStatus;

CLightingManager::CLightingManager(core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
                                   const shared_buffer::CStatusEntry<SBrakeUnitStatus>& brakeUnit, comm::ICanBus& bus,
                                   comm::CInterfaceStatus& interfaceStatus) noexcept
    : CManagerBase(clock, dispatcher, comm::SLightStatus::kId),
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
    return true;
}

void CLightingManager::onMessage(const comm::TPayload& /*payload*/) noexcept {
    // The content (lights on, bulb fault) is used by the fault handling, which comes later.
    // Until then the lighting unit is monitored for silence and E2E by the base only.
}

void CLightingManager::onCycle() noexcept {
    sendCommand(brakeLightsRequested());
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

}  // namespace cvc::managers
