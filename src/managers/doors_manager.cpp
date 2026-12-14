#include "managers/doors_manager.hpp"

#include <cstdint>
#include <utility>

#include "managers/bit_status_from_message.hpp"

namespace cvc::managers {

using shared_buffer::SDoorUnitStatus;

namespace {

std::uint8_t openDoors(const comm::SDoorStatus& message) noexcept {
    return static_cast<std::uint8_t>((message.driverDoorOpen ? 0x1U : 0U) | (message.passengerDoorOpen ? 0x2U : 0U) |
                                     (message.rearLeftDoorOpen ? 0x4U : 0U) | (message.rearRightDoorOpen ? 0x8U : 0U));
}

}  // namespace

CDoorsManager::CDoorsManager(
    core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
    shared_buffer::CStatusReader<shared_buffer::SBrakeUnitStatus> brakeUnitReader,
    shared_buffer::CStatusWriter<SDoorUnitStatus> statusWriter,
    shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter,
    shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader) noexcept
    : CManagerBase(clock, dispatcher, comm::SDoorStatus::kId, std::move(faultsWriter), std::move(clearRequestsReader),
                   kSilenceSeverity, kFaultSeverities),
      brakeUnitReader_(brakeUnitReader),
      statusWriter_(std::move(statusWriter)) {}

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
    statusWriter_.publish(current_);
}

// Unknown doors or an unknown speed are not a fault condition: the silence faults of the two units cover them.
bool CDoorsManager::isFaultConditionPresent(std::size_t fault) const noexcept {
    if (fault != kDoorOpenWhileMoving || !current_.openDoors.has_value() || !brakeUnitReader_.hasValue()) {
        return false;
    }
    const std::optional<float>& speedKmh = brakeUnitReader_.value().vehicleSpeedKmh;
    return *current_.openDoors != 0U && speedKmh.has_value() && *speedKmh > kMovingSpeedKmh;
}

}  // namespace cvc::managers
