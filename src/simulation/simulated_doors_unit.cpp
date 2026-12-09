#include "simulation/simulated_doors_unit.hpp"

#include "comm/can_frame.hpp"

namespace cvc::simulation {

CSimulatedDoorsUnit::CSimulatedDoorsUnit(comm::ICanBus& bus) noexcept : bus_(bus), sender_(bus) {}

void CSimulatedDoorsUnit::setDoorOpen(std::size_t door, bool open) noexcept {
    if (door >= kDoorCount) {
        return;
    }
    const auto bit = static_cast<std::uint8_t>(1U << door);
    openDoors_ = static_cast<std::uint8_t>(open ? (openDoors_ | bit) : (openDoors_ & ~bit));
}

bool CSimulatedDoorsUnit::isDoorOpen(std::size_t door) const noexcept {
    return door < kDoorCount && (openDoors_ & (1U << door)) != 0U;
}

void CSimulatedDoorsUnit::setSelfTestFailing(bool failing) noexcept {
    selfTest_.setFailing(failing);
}

bool CSimulatedDoorsUnit::isSelfTestFailing() const noexcept {
    return selfTest_.isFailing();
}

std::uint64_t CSimulatedDoorsUnit::failedSends() const noexcept {
    return sender_.failedSends();
}

bool CSimulatedDoorsUnit::init() noexcept {
    return true;
}

void CSimulatedDoorsUnit::step() noexcept {
    selfTest_.advance();
    readFrames(bus_, bitListener_, selfTest_, [](const comm::SCanFrame& /*frame*/) noexcept {});

    comm::SDoorStatus message;
    message.driverDoorOpen = isDoorOpen(0U);
    message.passengerDoorOpen = isDoorOpen(1U);
    message.rearLeftDoorOpen = isDoorOpen(2U);
    message.rearRightDoorOpen = isDoorOpen(3U);
    message.doorBitStatus = selfTest_.messageStatus<comm::EDoorBitStatus>();
    sender_.send(message);
}

}  // namespace cvc::simulation
