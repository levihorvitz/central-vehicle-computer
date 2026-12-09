#include "simulation/simulated_air_conditioning_unit.hpp"

#include <algorithm>

#include "comm/e2e.hpp"

namespace cvc::simulation {

CSimulatedAirConditioningUnit::CSimulatedAirConditioningUnit(comm::ICanBus& bus) noexcept : bus_(bus), sender_(bus) {}

void CSimulatedAirConditioningUnit::setSwitchedOn(bool on) noexcept {
    switchedOn_ = on;
}

bool CSimulatedAirConditioningUnit::isSwitchedOn() const noexcept {
    return switchedOn_;
}

void CSimulatedAirConditioningUnit::setCompressorForced(bool forced) noexcept {
    compressorForced_ = forced;
}

bool CSimulatedAirConditioningUnit::isCompressorForced() const noexcept {
    return compressorForced_;
}

bool CSimulatedAirConditioningUnit::compressorOn() const noexcept {
    return compressorOn_;
}

bool CSimulatedAirConditioningUnit::compressorAllowed() const noexcept {
    return compressorAllowed_;
}

float CSimulatedAirConditioningUnit::cabinTempDegC() const noexcept {
    return cabinTempDegC_;
}

void CSimulatedAirConditioningUnit::setSelfTestFailing(bool failing) noexcept {
    selfTest_.setFailing(failing);
}

bool CSimulatedAirConditioningUnit::isSelfTestFailing() const noexcept {
    return selfTest_.isFailing();
}

std::uint64_t CSimulatedAirConditioningUnit::failedSends() const noexcept {
    return sender_.failedSends();
}

bool CSimulatedAirConditioningUnit::init() noexcept {
    return true;
}

void CSimulatedAirConditioningUnit::step() noexcept {
    selfTest_.advance();
    readFrames(bus_, bitListener_, selfTest_, [this](const comm::SCanFrame& frame) noexcept {
        if (frame.id == comm::SAcCommand::kId) {
            handleCommand(frame);
        }
    });

    compressorOn_ = compressorForced_ || (switchedOn_ && compressorAllowed_);
    cabinTempDegC_ = compressorOn_ ? std::max(kCoolCabinDegC, cabinTempDegC_ - kCabinStepDegC)
                                   : std::min(kWarmCabinDegC, cabinTempDegC_ + kCabinStepDegC);

    comm::SAcStatus message;
    message.compressorOn = compressorOn_;
    message.cabinTempDegC = cabinTempDegC_;
    message.acBitStatus = selfTest_.messageStatus<comm::EAcBitStatus>();
    sender_.send(message);
}

void CSimulatedAirConditioningUnit::handleCommand(const comm::SCanFrame& frame) noexcept {
    if (frame.dlc != comm::kMaxCanDlc) {
        return;
    }
    const comm::EE2eResult result = commandE2e_.check(frame.data);
    if (result == comm::EE2eResult::kCorrupted || result == comm::EE2eResult::kRepeated) {
        return;
    }
    comm::SAcCommand command;
    comm::decode(frame.data, command);
    compressorAllowed_ = command.compressorAllowed;
}

}  // namespace cvc::simulation
