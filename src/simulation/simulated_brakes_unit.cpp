#include "simulation/simulated_brakes_unit.hpp"

#include "comm/can_frame.hpp"
#include "comm/message_codec.hpp"

namespace cvc::simulation {

CSimulatedBrakesUnit::CSimulatedBrakesUnit(comm::ICanBus& bus) noexcept : bus_(bus), e2e_(comm::SBrakeStatus::kId) {}

void CSimulatedBrakesUnit::setPedalPressed(bool pressed) noexcept {
    pedalPressed_ = pressed;
}

bool CSimulatedBrakesUnit::pedalPressed() const noexcept {
    return pedalPressed_;
}

void CSimulatedBrakesUnit::setSending(bool sending) noexcept {
    sending_ = sending;
}

bool CSimulatedBrakesUnit::isSending() const noexcept {
    return sending_;
}

void CSimulatedBrakesUnit::setSelfTestFailing(bool failing) noexcept {
    selfTest_.setFailing(failing);
}

bool CSimulatedBrakesUnit::isSelfTestFailing() const noexcept {
    return selfTest_.isFailing();
}

void CSimulatedBrakesUnit::setSpeedKmh(float speedKmh) noexcept {
    speedKmh_ = speedKmh;
}

float CSimulatedBrakesUnit::speedKmh() const noexcept {
    return speedKmh_;
}

std::uint64_t CSimulatedBrakesUnit::failedSends() const noexcept {
    return failedSends_;
}

bool CSimulatedBrakesUnit::init() noexcept {
    return true;
}

void CSimulatedBrakesUnit::step() noexcept {
    selfTest_.advance();
    readFrames(bus_, bitListener_, selfTest_, [](const comm::SCanFrame& /*frame*/) noexcept {});
    if (!sending_) {
        return;
    }

    comm::SBrakeStatus message;
    message.brakePedalPressed = pedalPressed_;
    message.brakePressureBar = pedalPressed_ ? kPressedPressureBar : 0.0F;
    message.vehicleSpeedKmh = speedKmh_;
    message.brakeBitStatus = selfTest_.messageStatus<comm::EBrakeBitStatus>();

    comm::SCanFrame frame;
    frame.id = comm::SBrakeStatus::kId;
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
