#include "managers/doors_manager.hpp"

#include <cstdint>

#include "managers/bit_status_from_message.hpp"

namespace cvc::managers {

using shared_buffer::SDoorUnitStatus;

namespace {

std::uint8_t openDoors(const comm::SDoorStatus& message) noexcept {
    return static_cast<std::uint8_t>((message.driverDoorOpen ? 0x1U : 0U) | (message.passengerDoorOpen ? 0x2U : 0U) |
                                     (message.rearLeftDoorOpen ? 0x4U : 0U) | (message.rearRightDoorOpen ? 0x8U : 0U));
}

}  // namespace

CDoorsManager::CDoorsManager(core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
                             const shared_buffer::CStatusEntry<shared_buffer::SBrakeUnitStatus>& brakeUnit,
                             shared_buffer::CStatusEntry<SDoorUnitStatus>& status,
                             shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>& faults) noexcept
    : CManagerBase(clock, dispatcher, comm::SDoorStatus::kId, faults, kSilenceSeverity, kFaultSeverities),
      brakeUnit_(brakeUnit),
      status_(status) {}

bool CDoorsManager::onInit() noexcept {
    current_ = SDoorUnitStatus{};
    latest_ = comm::SDoorStatus{};
    hasMessage_ = false;
    return true;
}

void CDoorsManager::onMessage(const comm::TPayload& payload) noexcept {
    comm::decode(payload, latest_);
    hasMessage_ = true;
    reportBitStatus(toBitStatus(latest_.doorBitStatus));
}

void CDoorsManager::onCycle() noexcept {
    current_ = SDoorUnitStatus{};
    current_.unitSilent = isUnitSilent();
    if (hasMessage_ && !current_.unitSilent) {
        current_.openDoors = openDoors(latest_);
    }
    status_.publish(current_);
}

// Unknown doors or an unknown speed are not a fault condition: the silence faults of the two units cover them.
bool CDoorsManager::isFaultConditionPresent(std::size_t fault) const noexcept {
    if (fault != kDoorOpenWhileMoving || !current_.openDoors.has_value() || !brakeUnit_.hasValue()) {
        return false;
    }
    const std::optional<float>& speedKmh = brakeUnit_.value().vehicleSpeedKmh;
    return *current_.openDoors != 0U && speedKmh.has_value() && *speedKmh > kMovingSpeedKmh;
}

}  // namespace cvc::managers
