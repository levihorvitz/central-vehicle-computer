#include "managers/air_conditioning_manager.hpp"

#include <optional>
#include <utility>

#include "managers/bit_status_from_message.hpp"

namespace cvc::managers {

using shared_buffer::EEngineState;
using shared_buffer::EVehicleState;

CAirConditioningManager::CAirConditioningManager(
    core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
    shared_buffer::CStatusReader<EVehicleState> vehicleStateReader,
    shared_buffer::CStatusReader<shared_buffer::SEngineUnitStatus> engineUnitReader,
    shared_buffer::CStatusReader<shared_buffer::SBatteryUnitStatus> batteryUnitReader, comm::ICanBus& bus,
    comm::CInterfaceStatus& interfaceStatus, shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter,
    shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader) noexcept
    : CManagerBase(clock, dispatcher, comm::SAcStatus::kId, std::move(faultsWriter), std::move(clearRequestsReader),
                   kSilenceSeverity, kFaultSeverities),
      vehicleStateReader_(vehicleStateReader),
      engineUnitReader_(engineUnitReader),
      batteryUnitReader_(batteryUnitReader),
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
    if (!vehicleStateReader_.hasValue() || vehicleStateReader_.value() != EVehicleState::kNormal) {
        return false;
    }
    if (!engineUnitReader_.hasValue() || engineUnitReader_.value().state != EEngineState::kRunning) {
        return false;
    }
    if (!batteryUnitReader_.hasValue()) {
        return false;
    }
    const std::optional<float>& voltageV = batteryUnitReader_.value().voltageV;
    return voltageV.has_value() && *voltageV >= kMinBatteryVoltageV;
}

// Only a message from a unit that is reporting counts: a silent unit is the silence fault instead (SW_AC_003).
// The unit applies a command one or two cycles after it is sent, shorter than the 60 ms confirmation.
bool CAirConditioningManager::isFaultConditionPresent(std::size_t fault) const noexcept {
    const bool reporting = hasMessage_ && !isUnitSilent();
    return fault == kCompressorNotAllowed && reporting && latest_.compressorOn && !lastAllowed_;
}

}  // namespace cvc::managers
