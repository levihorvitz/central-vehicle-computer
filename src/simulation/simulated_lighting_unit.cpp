#include "simulation/simulated_lighting_unit.hpp"

#include <chrono>

#include "comm/e2e.hpp"
#include "comm/message_codec.hpp"

namespace cvc::simulation {

CSimulatedLightingUnit::CSimulatedLightingUnit(comm::ICanBus& bus) noexcept
    : bus_(bus), commandE2e_(comm::SLightCommand::kId), statusE2e_(comm::SLightStatus::kId) {}

bool CSimulatedLightingUnit::brakeLightsOn() const noexcept {
    return brakeLightsOn_;
}

std::uint64_t CSimulatedLightingUnit::rejectedCommands() const noexcept {
    return rejectedCommands_;
}

void CSimulatedLightingUnit::setPowerOnBitFailing(bool failing) noexcept {
    powerOnBit_.setFailing(failing);
}

bool CSimulatedLightingUnit::isPowerOnBitFailing() const noexcept {
    return powerOnBit_.isFailing();
}

std::uint64_t CSimulatedLightingUnit::failedSends() const noexcept {
    return failedSends_;
}

void CSimulatedLightingUnit::step() noexcept {
    powerOnBit_.advance();
    comm::SReceivedFrame received{};
    for (std::size_t read = 0U; read < kMaxFramesPerStep; ++read) {
        if (bus_.receive(received, std::chrono::milliseconds(0)) != comm::EReceiveResult::kReceived) {
            break;
        }
        if (received.frame.id == comm::SLightCommand::kId) {
            handleCommand(received.frame);
        }
    }
    sendStatus();
}

void CSimulatedLightingUnit::handleCommand(const comm::SCanFrame& frame) noexcept {
    if (frame.dlc != comm::kMaxCanDlc) {
        ++rejectedCommands_;
        return;
    }
    const comm::EE2eResult result = commandE2e_.check(frame.data);
    if (result == comm::EE2eResult::kCorrupted || result == comm::EE2eResult::kRepeated) {
        ++rejectedCommands_;
        return;
    }
    comm::SLightCommand command;
    comm::decode(frame.data, command);
    brakeLightsOn_ = command.brakeLightsRequest;
}

void CSimulatedLightingUnit::sendStatus() noexcept {
    comm::SLightStatus status;
    status.brakeLightsOn = brakeLightsOn_;
    status.lightBitStatus = powerOnBit_.messageStatus<comm::ELightBitStatus>();

    comm::SCanFrame frame;
    frame.id = comm::SLightStatus::kId;
    frame.dlc = comm::kMaxCanDlc;
    if (comm::encode(status, frame.data) != comm::EEncodeResult::kOk) {
        ++failedSends_;
        return;
    }
    statusE2e_.protect(frame.data);
    if (bus_.send(frame) != comm::ESendResult::kAccepted) {
        ++failedSends_;
    }
}

}  // namespace cvc::simulation
