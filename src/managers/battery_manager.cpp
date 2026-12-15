#include "managers/battery_manager.hpp"

#include <utility>

#include "managers/bit_status_from_message.hpp"

namespace cvc::managers {

using shared_buffer::SBatteryUnitStatus;

CBatteryManager::CBatteryManager(
    core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
    shared_buffer::CStatusWriter<SBatteryUnitStatus> statusWriter,
    shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter,
    shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader) noexcept
    : CManagerBase(clock, dispatcher, comm::SBatteryStatus::kId, std::move(faultsWriter),
                   std::move(clearRequestsReader), kFaultCount),
      statusWriter_(std::move(statusWriter)) {}

bool CBatteryManager::onInit() noexcept {
    unitStatus_ = SBatteryUnitStatus{};
    lastMessage_ = comm::SBatteryStatus{};
    return true;
}

void CBatteryManager::onMessage(const comm::TPayload& payload) noexcept {
    comm::decode(payload, lastMessage_);
    reportBitStatus(toBitStatus(lastMessage_.batteryBitStatus));
}

void CBatteryManager::onCycle() noexcept {
    unitStatus_ = SBatteryUnitStatus{};
    unitStatus_.unitSilent = isUnitSilent();
    if (hasAcceptedMessage() && !unitStatus_.unitSilent) {
        unitStatus_.voltageV = lastMessage_.batteryVoltageV;
    }
    statusWriter_.publish(unitStatus_);
}

// An unknown voltage is never a fault condition: a silent unit is the silence fault instead (SW_BAT_002).
bool CBatteryManager::isFaultConditionPresent(std::size_t fault) const noexcept {
    if (!unitStatus_.voltageV.has_value()) {
        return false;
    }
    switch (fault) {
        case kVoltageLow:
            return *unitStatus_.voltageV < kVoltageLowV;
        case kVoltageHigh:
            return *unitStatus_.voltageV > kVoltageHighV;
        default:
            return false;
    }
}

}  // namespace cvc::managers
