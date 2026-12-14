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
                   kSilenceSeverity, kFaultSeverities),
      statusWriter_(std::move(statusWriter)) {}

bool CEngineManager::onInit() noexcept {
    current_ = SEngineUnitStatus{};
    latest_ = comm::SEngineStatus{};
    hasMessage_ = false;
    return true;
}

void CEngineManager::onMessage(const comm::TPayload& payload) noexcept {
    comm::decode(payload, latest_);
    hasMessage_ = true;
    reportBitStatus(toBitStatus(latest_.engineBitStatus));
}

void CEngineManager::onCycle() noexcept {
    current_ = SEngineUnitStatus{};
    current_.unitSilent = isUnitSilent();
    if (hasMessage_ && !current_.unitSilent) {
        current_.state = toEngineState(latest_.engineState);
        current_.engineSpeedRpm = latest_.engineSpeedRpm;
        current_.coolantTempDegC = latest_.coolantTempDegC;
    }
    statusWriter_.publish(current_);
}

// The conditions use the status published in this cycle, so a value that is unknown is never a fault
// condition: a silent unit is the silence fault instead (SW_ENG_003).
bool CEngineManager::isFaultConditionPresent(std::size_t fault) const noexcept {
    switch (fault) {
        case kEngineFaultReported:
            return current_.state == EEngineState::kFault;
        case kCoolantTempHigh:
            return current_.coolantTempDegC.has_value() && *current_.coolantTempDegC > kCoolantTempHighDegC;
        case kImplausibleSpeed: {
            if (!current_.engineSpeedRpm.has_value()) {
                return false;
            }
            const float speedRpm = *current_.engineSpeedRpm;
            return (current_.state == EEngineState::kOff && speedRpm > 0.0F) ||
                   (current_.state == EEngineState::kRunning && speedRpm <= 0.0F);
        }
        default:
            return false;
    }
}

}  // namespace cvc::managers
