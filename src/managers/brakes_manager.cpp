#include "managers/brakes_manager.hpp"

namespace cvc::managers {

using shared_buffer::EBrakePedal;
using shared_buffer::SBrakeUnitStatus;

CBrakesManager::CBrakesManager(core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
                               shared_buffer::CStatusEntry<SBrakeUnitStatus>& status) noexcept
    : CManagerBase(clock, dispatcher, comm::SBrakeStatus::kId), status_(status) {}

bool CBrakesManager::onInit() noexcept {
    latest_ = comm::SBrakeStatus{};
    hasMessage_ = false;
    return true;
}

void CBrakesManager::onMessage(const comm::TPayload& payload) noexcept {
    comm::decode(payload, latest_);
    hasMessage_ = true;
}

void CBrakesManager::onCycle() noexcept {
    SBrakeUnitStatus status;
    status.unitSilent = isUnitSilent();
    if (!hasMessage_ || status.unitSilent) {
        status.pedal = EBrakePedal::kUnknown;
    } else {
        status.pedal = latest_.brakePedalPressed ? EBrakePedal::kPressed : EBrakePedal::kReleased;
    }
    status_.publish(status);
}

}  // namespace cvc::managers
