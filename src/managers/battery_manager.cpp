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
                   std::move(clearRequestsReader), kSilenceSeverity, kFaultSeverities),
      statusWriter_(std::move(statusWriter)) {}

bool CBatteryManager::onInit() noexcept {
    current_ = SBatteryUnitStatus{};
    latest_ = comm::SBatteryStatus{};
    hasMessage_ = false;
    return true;
}

void CBatteryManager::onMessage(const comm::TPayload& payload) noexcept {
    comm::decode(payload, latest_);
    hasMessage_ = true;
    reportBitStatus(toBitStatus(latest_.batteryBitStatus));
}

void CBatteryManager::onCycle() noexcept {
    current_ = SBatteryUnitStatus{};
    current_.unitSilent = isUnitSilent();
    if (hasMessage_ && !current_.unitSilent) {
        current_.voltageV = latest_.batteryVoltageV;
    }
    statusWriter_.publish(current_);
}

// An unknown voltage is never a fault condition: a silent unit is the silence fault instead (SW_BAT_002).
bool CBatteryManager::isFaultConditionPresent(std::size_t fault) const noexcept {
    if (!current_.voltageV.has_value()) {
        return false;
    }
    switch (fault) {
        case kVoltageLow:
            return *current_.voltageV < kVoltageLowV;
        case kVoltageHigh:
            return *current_.voltageV > kVoltageHighV;
        default:
            return false;
    }
}

}  // namespace cvc::managers
