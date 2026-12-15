#include "managers/engine_manager.hpp"

#include "managers/bit_status_from_message.hpp"

#include <cstddef>
#include <optional>
#include <utility>

namespace cvc::managers {

using shared_buffer::EEngineState;
using shared_buffer::SEngineUnitStatus;

namespace {

// An empty optional is a value the ICD does not allow (SW_CODEC_003).
[[nodiscard]]
EEngineState toEngineState(const std::optional<comm::EEngineState>& state) noexcept {
    if (!state.has_value()) {
        return EEngineState::kUnknown;
    }
    switch (*state) {
        case comm::EEngineState::kOff:
            return EEngineState::kOff;
        case comm::EEngineState::kRunning:
            return EEngineState::kRunning;
        case comm::EEngineState::kFault:
            return EEngineState::kFault;
    }
    return EEngineState::kUnknown;
}

}  // namespace

CEngineManager::CEngineManager(
    core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
    shared_buffer::CStatusWriter<SEngineUnitStatus> statusWriter,
    shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter,
    shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader) noexcept
    : CManagerBase(clock, dispatcher, comm::SEngineStatus::kId, std::move(faultsWriter), std::move(clearRequestsReader),
                   kFaultCount),
      statusWriter_(std::move(statusWriter)) {}

bool CEngineManager::onInit() noexcept {
    unitStatus_ = SEngineUnitStatus{};
    lastMessage_ = comm::SEngineStatus{};
    return true;
}

void CEngineManager::onMessage(const comm::TPayload& payload) noexcept {
    comm::decode(payload, lastMessage_);
    reportBitStatus(toBitStatus(lastMessage_.engineBitStatus));
}

void CEngineManager::onCycle() noexcept {
    unitStatus_ = SEngineUnitStatus{};
    unitStatus_.unitSilent = isUnitSilent();
    if (hasAcceptedMessage() && !unitStatus_.unitSilent) {
        unitStatus_.state = toEngineState(lastMessage_.engineState);
        unitStatus_.engineSpeedRpm = lastMessage_.engineSpeedRpm;
        unitStatus_.coolantTempDegC = lastMessage_.coolantTempDegC;
    }
    statusWriter_.publish(unitStatus_);
}

// The conditions use the status published in this cycle, so a value that is unknown is never a fault
// condition: a silent unit is the silence fault instead (SW_ENG_003).
bool CEngineManager::isFaultConditionPresent(std::size_t fault) const noexcept {
    switch (fault) {
        case kEngineFaultReported:
            return unitStatus_.state == EEngineState::kFault;
        case kCoolantTempHigh:
            return unitStatus_.coolantTempDegC.has_value() && *unitStatus_.coolantTempDegC > kCoolantTempHighDegC;
        case kImplausibleSpeed: {
            if (!unitStatus_.engineSpeedRpm.has_value()) {
                return false;
            }
            const float speedRpm = *unitStatus_.engineSpeedRpm;
            return (unitStatus_.state == EEngineState::kOff && speedRpm > 0.0F) ||
                   (unitStatus_.state == EEngineState::kRunning && speedRpm <= 0.0F);
        }
        default:
            return false;
    }
}

}  // namespace cvc::managers
