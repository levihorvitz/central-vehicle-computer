#include "dashboard/terminal_view.hpp"

#include <cstddef>

#include "dashboard/view_text.hpp"
#include "diagnostics/dtc.hpp"

namespace cvc::dashboard {

namespace {

const char* onOff(bool on) noexcept {
    return on ? "ON " : "off";
}

const char* pedal(bool pressed) noexcept {
    return pressed ? "PRESSED" : "released";
}

void renderLamps(const CDashboardModel& model, core::TTimePoint now, CTextBuffer& text) noexcept {
    const EFreshness freshness = CDashboardModel::freshness(model.dashboardStatus(), now);
    text.append("Warning lamps   %-14s %-14s %-14s %s\n\n", model.amberLamp(now) ? "[AMBER]" : "amber off",
                model.redLamp(now) ? "[RED]" : "red off", model.alert(now) ? "ALERT" : "", freshnessText(freshness));
}

void renderMessages(const CDashboardModel& model, core::TTimePoint now, CTextBuffer& text) noexcept {
    const auto& engine = model.engineStatus();
    const auto& brakes = model.brakeStatus();
    const auto& command = model.lightCommand();
    const auto& lights = model.lightStatus();
    const auto& vehicle = model.vehicleState();
    const auto& battery = model.batteryStatus();

    text.append("Unit            Message         Content                              State\n");
    text.append("Engine          ENGINE_STATUS   %-7s %4.0f rpm coolant %4.0f degC   %s\n",
                engine.seen ? engineStateText(engine.message.engineState) : "-",
                static_cast<double>(engine.message.engineSpeedRpm.value_or(0.0F)),
                static_cast<double>(engine.message.coolantTempDegC),
                freshnessText(CDashboardModel::freshness(engine, now)));
    text.append("Brakes          BRAKE_STATUS    pedal %-8s %5.1f bar %5.1f km/h %s\n",
                brakes.seen ? pedal(brakes.message.brakePedalPressed) : "-",
                static_cast<double>(brakes.message.brakePressureBar.value_or(0.0F)),
                static_cast<double>(brakes.message.vehicleSpeedKmh.value_or(0.0F)),
                freshnessText(CDashboardModel::freshness(brakes, now)));
    text.append("Battery         BATTERY_STATUS  %5.2f V                              %s\n",
                static_cast<double>(battery.message.batteryVoltageV.value_or(0.0F)),
                freshnessText(CDashboardModel::freshness(battery, now)));
    text.append("Central comp.   LIGHT_COMMAND   brake lights %s                     %s\n",
                command.seen ? onOff(command.message.brakeLightsRequest) : "-  ",
                freshnessText(CDashboardModel::freshness(command, now)));
    text.append("Lighting        LIGHT_STATUS    brake lights %s                     %s\n",
                lights.seen ? onOff(lights.message.brakeLightsOn) : "-  ",
                freshnessText(CDashboardModel::freshness(lights, now)));
    text.append("Central comp.   VEHICLE_STATE   state %-8s                       %s\n",
                vehicle.seen ? vehicleStateText(vehicle.message.vehicleState) : "-",
                freshnessText(CDashboardModel::freshness(vehicle, now)));
}

void renderFaults(const CDashboardModel& model, core::TTimePoint now, CTextBuffer& text) noexcept {
    const std::size_t count = model.faultCount(now);
    text.append("\nActive faults: %zu\n", count);
    for (std::size_t i = 0U; i < count; ++i) {
        const diagnostics::TDtcCode code = model.fault(i);
        if (code == diagnostics::kNoDtc) {
            text.append("  ...\n");  // Not received yet; it arrives within one cycle per entry.
            continue;
        }
        diagnostics::TDtcText dtc{};
        diagnostics::formatDtc(code, dtc);
        text.append("  %s  %s\n", dtc.data(), faultDescription(code));
    }
}

}  // namespace

void renderTerminal(const CDashboardModel& model, core::TTimePoint now, CTextBuffer& text) noexcept {
    text.clear();
    renderLamps(model, now, text);
    renderMessages(model, now, text);
    renderFaults(model, now, text);
}

}  // namespace cvc::dashboard
