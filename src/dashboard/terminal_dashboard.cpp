#include "dashboard/terminal_dashboard.hpp"

#include <cstdio>

namespace cvc::dashboard {

namespace {

const char* onOff(bool on) noexcept {
    return on ? "ON " : "off";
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
        case comm::SBrakeStatus::kId:
            update(brakeStatus_, received);
            break;
        case comm::SLightCommand::kId:
            update(lightCommand_, received);
            break;
        case comm::SLightStatus::kId:
            update(lightStatus_, received);
            break;
        default:
            break;
    }
}

std::size_t CTerminalDashboard::render(core::TTimePoint now, TText& text) const noexcept {
    const float pressure = brakeStatus_.message.brakePressureBar.value_or(0.0F);
    const int written = std::snprintf(
        text.data(), text.size(),
        "Unit            Message         Content                              State\n"
        "Brakes          BRAKE_STATUS    pedal %-8s pressure %5.1f bar      %s\n"
        "Central comp.   LIGHT_COMMAND   brake lights %s                      %s\n"
        "Lighting        LIGHT_STATUS    brake lights %s                      %s\n",
        brakeStatus_.seen ? (brakeStatus_.message.brakePedalPressed ? "PRESSED" : "released") : "-",
        static_cast<double>(pressure), state(brakeStatus_, now),
        lightCommand_.seen ? onOff(lightCommand_.message.brakeLightsRequest) : "-  ", state(lightCommand_, now),
        lightStatus_.seen ? onOff(lightStatus_.message.brakeLightsOn) : "-  ", state(lightStatus_, now));
    if (written < 0) {
        text[0] = '\0';
        return 0U;
    }
    const auto length = static_cast<std::size_t>(written);
    return length < text.size() ? length : text.size() - 1U;
}

}  // namespace cvc::dashboard
