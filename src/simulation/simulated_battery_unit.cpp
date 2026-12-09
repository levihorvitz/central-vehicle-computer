#include "simulation/simulated_battery_unit.hpp"

#include "comm/can_frame.hpp"

namespace cvc::simulation {

CSimulatedBatteryUnit::CSimulatedBatteryUnit(comm::ICanBus& bus) noexcept : bus_(bus), sender_(bus) {}

void CSimulatedBatteryUnit::setVoltageV(float voltageV) noexcept {
    voltageV_ = voltageV;
}

float CSimulatedBatteryUnit::voltageV() const noexcept {
    return voltageV_;
}

void CSimulatedBatteryUnit::setSelfTestFailing(bool failing) noexcept {
    selfTest_.setFailing(failing);
}

bool CSimulatedBatteryUnit::isSelfTestFailing() const noexcept {
    return selfTest_.isFailing();
}

std::uint64_t CSimulatedBatteryUnit::failedSends() const noexcept {
    return sender_.failedSends();
}

bool CSimulatedBatteryUnit::init() noexcept {
    return true;
}

void CSimulatedBatteryUnit::step() noexcept {
    selfTest_.advance();
    readFrames(bus_, bitListener_, selfTest_, [](const comm::SCanFrame& /*frame*/) noexcept {});

    comm::SBatteryStatus message;
    message.batteryVoltageV = voltageV_;
    message.batteryBitStatus = selfTest_.messageStatus<comm::EBatteryBitStatus>();
    sender_.send(message);
}

}  // namespace cvc::simulation
