#include "managers/engine_manager.hpp"

#include <optional>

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

CEngineManager::CEngineManager(core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
                               shared_buffer::CStatusEntry<SEngineUnitStatus>& status) noexcept
    : CManagerBase(clock, dispatcher, comm::SEngineStatus::kId), status_(status) {}

bool CEngineManager::onInit() noexcept {
    latest_ = comm::SEngineStatus{};
    hasMessage_ = false;
    return true;
}

void CEngineManager::onMessage(const comm::TPayload& payload) noexcept {
    comm::decode(payload, latest_);
    hasMessage_ = true;
}

void CEngineManager::onCycle() noexcept {
    SEngineUnitStatus status;
    status.unitSilent = isUnitSilent();
    if (hasMessage_ && !status.unitSilent) {
        status.state = toEngineState(latest_.engineState);
        status.engineSpeedRpm = latest_.engineSpeedRpm;
        status.coolantTempDegC = latest_.coolantTempDegC;
    }
    status_.publish(status);
}

}  // namespace cvc::managers
