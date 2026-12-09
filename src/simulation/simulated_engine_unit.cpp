#include "simulation/simulated_engine_unit.hpp"

#include "comm/can_frame.hpp"

namespace cvc::simulation {

CSimulatedEngineUnit::CSimulatedEngineUnit(comm::ICanBus& bus) noexcept : bus_(bus), e2e_(comm::SEngineStatus::kId) {}

void CSimulatedEngineUnit::setEngineState(comm::EEngineState state) noexcept {
    state_ = state;
}

comm::EEngineState CSimulatedEngineUnit::engineState() const noexcept {
    return state_;
}

void CSimulatedEngineUnit::setEngineSpeedRpm(float speedRpm) noexcept {
    speedRpm_ = speedRpm;
}

float CSimulatedEngineUnit::engineSpeedRpm() const noexcept {
    return speedRpm_;
}

void CSimulatedEngineUnit::setCoolantTempDegC(float temperatureDegC) noexcept {
    coolantTempDegC_ = temperatureDegC;
}

float CSimulatedEngineUnit::coolantTempDegC() const noexcept {
    return coolantTempDegC_;
}

void CSimulatedEngineUnit::setSending(bool sending) noexcept {
    sending_ = sending;
}

bool CSimulatedEngineUnit::isSending() const noexcept {
    return sending_;
}

void CSimulatedEngineUnit::setSelfTestFailing(bool failing) noexcept {
    selfTest_.setFailing(failing);
}

bool CSimulatedEngineUnit::isSelfTestFailing() const noexcept {
    return selfTest_.isFailing();
}

std::uint64_t CSimulatedEngineUnit::failedSends() const noexcept {
    return failedSends_;
}

bool CSimulatedEngineUnit::init() noexcept {
    return true;
}

void CSimulatedEngineUnit::step() noexcept {
    selfTest_.advance();
    readFrames(bus_, bitListener_, selfTest_, [](const comm::SCanFrame& /*frame*/) noexcept {});
    if (!sending_) {
        return;
    }

    comm::SEngineStatus message;
    message.engineState = state_;
    message.engineSpeedRpm = speedRpm_;
    message.coolantTempDegC = coolantTempDegC_;
    message.engineBitStatus = selfTest_.messageStatus<comm::EEngineBitStatus>();

    comm::SCanFrame frame;
    frame.id = comm::SEngineStatus::kId;
    frame.dlc = comm::kMaxCanDlc;
    if (comm::encode(message, frame.data) != comm::EEncodeResult::kOk) {
        ++failedSends_;
        return;
    }
    e2e_.protect(frame.data);
    if (bus_.send(frame) != comm::ESendResult::kAccepted) {
        ++failedSends_;
    }
}

}  // namespace cvc::simulation
