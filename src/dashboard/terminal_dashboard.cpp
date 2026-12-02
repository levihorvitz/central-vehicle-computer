#include "dashboard/terminal_dashboard.hpp"

#include <cstdio>
#include <optional>

namespace cvc::dashboard {

namespace {

const char* onOff(bool on) noexcept {
    return on ? "ON " : "off";
}

const char* pedal(bool pressed) noexcept {
    return pressed ? "PRESSED" : "released";
}

const char* engineStateText(const std::optional<comm::EEngineState>& state) noexcept {
    if (!state.has_value()) {
        return "invalid";
    }
    switch (*state) {
        case comm::EEngineState::kOff:
            return "off";
        case comm::EEngineState::kRunning:
            return "running";
        case comm::EEngineState::kFault:
            return "FAULT";
    }
    return "invalid";
}

const char* vehicleStateText(comm::EVehicleState state) noexcept {
    switch (state) {
        case comm::EVehicleState::kStarting:
            return "Starting";
        case comm::EVehicleState::kNormal:
            return "Normal";
        case comm::EVehicleState::kLimited:
            return "LIMITED";
        case comm::EVehicleState::kSafe:
            return "SAFE";
    }
    return "?";
}

}  // namespace

template <typename TMessage>
void CTerminalDashboard::update(SLatest<TMessage>& latest, const comm::SReceivedFrame& received) noexcept {
    comm::decode(received.frame.data, latest.message);
    latest.receivedAt = received.timestamp;
    latest.seen = true;
}

template <typename TMessage>
const char* CTerminalDashboard::state(const SLatest<TMessage>& latest, core::TTimePoint now) noexcept {
    if (!latest.seen) {
        return "no data";
    }
    return now - latest.receivedAt >= kSilentAfter ? "SILENT" : "ok";
}

void CTerminalDashboard::onFrame(const comm::SReceivedFrame& received) noexcept {
    if (received.frame.dlc != comm::kMaxCanDlc) {
        return;
    }
    switch (received.frame.id) {
        case comm::SEngineStatus::kId:
            update(engineStatus_, received);
            break;
        case comm::SBrakeStatus::kId:
            update(brakeStatus_, received);
            break;
        case comm::SLightCommand::kId:
            update(lightCommand_, received);
            break;
        case comm::SLightStatus::kId:
            update(lightStatus_, received);
            break;
        case comm::SVehicleState::kId:
            update(vehicleState_, received);
            break;
        default:
            break;
    }
}

std::size_t CTerminalDashboard::render(core::TTimePoint now, TText& text) const noexcept {
    const char* const engineText = engineStatus_.seen ? engineStateText(engineStatus_.message.engineState) : "-";
    const float speed = engineStatus_.message.engineSpeedRpm.value_or(0.0F);
    const float coolant = engineStatus_.message.coolantTempDegC;
    const float pressure = brakeStatus_.message.brakePressureBar.value_or(0.0F);
    const char* const pedalText = brakeStatus_.seen ? pedal(brakeStatus_.message.brakePedalPressed) : "-";
    const char* const commandText = lightCommand_.seen ? onOff(lightCommand_.message.brakeLightsRequest) : "-  ";
    const char* const lightsText = lightStatus_.seen ? onOff(lightStatus_.message.brakeLightsOn) : "-  ";
    const char* const vehicleText = vehicleState_.seen ? vehicleStateText(vehicleState_.message.vehicleState) : "-";
    const int written = std::snprintf(text.data(), text.size(),
                                      "Unit            Message         Content                              State\n"
                                      "Engine          ENGINE_STATUS   %-7s %4.0f rpm coolant %4.0f degC   %s\n"
                                      "Brakes          BRAKE_STATUS    pedal %-8s pressure %5.1f bar    %s\n"
                                      "Central comp.   LIGHT_COMMAND   brake lights %s                     %s\n"
                                      "Lighting        LIGHT_STATUS    brake lights %s                     %s\n"
                                      "Central comp.   VEHICLE_STATE   state %-8s                       %s\n",
                                      engineText, static_cast<double>(speed), static_cast<double>(coolant),  //
                                      state(engineStatus_, now),                                             //
                                      pedalText, static_cast<double>(pressure), state(brakeStatus_, now),    //
                                      commandText, state(lightCommand_, now),                                //
                                      lightsText, state(lightStatus_, now),                                  //
                                      vehicleText, state(vehicleState_, now));
    if (written < 0) {
        text[0] = '\0';
        return 0U;
    }
    const auto length = static_cast<std::size_t>(written);
    return length < text.size() ? length : text.size() - 1U;
}

}  // namespace cvc::dashboard
