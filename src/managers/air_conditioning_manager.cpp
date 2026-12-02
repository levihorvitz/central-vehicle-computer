#include "managers/air_conditioning_manager.hpp"

#include <optional>

#include "managers/bit_status_from_message.hpp"

namespace cvc::managers {

using shared_buffer::EEngineState;
using shared_buffer::EVehicleState;

CAirConditioningManager::CAirConditioningManager(
    core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
    const shared_buffer::CStatusEntry<EVehicleState>& vehicleState,
    const shared_buffer::CStatusEntry<shared_buffer::SEngineUnitStatus>& engineUnit,
    const shared_buffer::CStatusEntry<shared_buffer::SBatteryUnitStatus>& batteryUnit, comm::ICanBus& bus,
    comm::CInterfaceStatus& interfaceStatus, shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>& faults) noexcept
    : CManagerBase(clock, dispatcher, comm::SAcStatus::kId, faults, kSilenceSeverity, kFaultSeverities),
      vehicleState_(vehicleState),
      engineUnit_(engineUnit),
      batteryUnit_(batteryUnit),
      commandSender_(bus, interfaceStatus) {}

std::uint64_t CAirConditioningManager::failedSends() const noexcept {
    return commandSender_.failedSends();
}

bool CAirConditioningManager::onInit() noexcept {
    commandSender_.reset();
    latest_ = comm::SAcStatus{};
    hasMessage_ = false;
    lastAllowed_ = false;
    return true;
}

void CAirConditioningManager::onMessage(const comm::TPayload& payload) noexcept {
    comm::decode(payload, latest_);
    hasMessage_ = true;
    reportBitStatus(toBitStatus(latest_.acBitStatus));
}

void CAirConditioningManager::onCycle() noexcept {
    lastAllowed_ = compressorAllowed();
    comm::SAcCommand command;
    command.compressorAllowed = lastAllowed_;
    commandSender_.send(command);
}

// The compressor is a comfort load: it is shed in Limited and Safe, when the engine is not running (it drives
// the compressor), and when the battery is low or unknown. Anything unknown sheds it.
bool CAirConditioningManager::compressorAllowed() const noexcept {
    if (!vehicleState_.hasValue() || vehicleState_.value() != EVehicleState::kNormal) {
        return false;
    }
    if (!engineUnit_.hasValue() || engineUnit_.value().state != EEngineState::kRunning) {
        return false;
    }
    if (!batteryUnit_.hasValue()) {
        return false;
    }
    const std::optional<float>& voltageV = batteryUnit_.value().voltageV;
    return voltageV.has_value() && *voltageV >= kMinBatteryVoltageV;
}

// Only a message from a unit that is reporting counts: a silent unit is the silence fault instead (SW_AC_003).
// The unit applies a command one or two cycles after it is sent, shorter than the 60 ms confirmation.
bool CAirConditioningManager::isFaultConditionPresent(std::size_t fault) const noexcept {
    const bool reporting = hasMessage_ && !isUnitSilent();
    return fault == kCompressorNotAllowed && reporting && latest_.compressorOn && !lastAllowed_;
}

}  // namespace cvc::managers
