#include "dashboard/web_view.hpp"

#include <cstddef>

#include "dashboard/view_text.hpp"
#include "diagnostics/dtc.hpp"

namespace cvc::dashboard {

namespace {

const char* boolText(bool value) noexcept {
    return value ? "true" : "false";
}

void renderFaults(const CDashboardModel& model, core::TTimePoint now, CTextBuffer& text) noexcept {
    const std::size_t count = model.faultCount(now);
    text.append(R"("faults":[)");
    for (std::size_t i = 0U; i < count; ++i) {
        text.append(i == 0U ? "" : ",");
        const diagnostics::TDtcCode code = model.fault(i);
        if (code == diagnostics::kNoDtc) {
            text.append(R"({"dtc":null,"text":null})");
            continue;
        }
        diagnostics::TDtcText dtc{};
        diagnostics::formatDtc(code, dtc);
        text.append(R"({"dtc":"%s","text":)", dtc.data());
        text.appendJsonString(faultDescription(code));
        text.append("}");
    }
    text.append("]");
}

}  // namespace

void renderJson(const CDashboardModel& model, core::TTimePoint now, CTextBuffer& text) noexcept {
    const auto& engine = model.engineStatus();
    const auto& brakes = model.brakeStatus();
    const auto& command = model.lightCommand();
    const auto& lights = model.lightStatus();
    const auto& vehicle = model.vehicleState();
    const auto& battery = model.batteryStatus();

    text.clear();
    text.append(R"({"central":"%s","amber":%s,"red":%s,"alert":%s,)",
                freshnessText(CDashboardModel::freshness(model.dashboardStatus(), now)), boolText(model.amberLamp(now)),
                boolText(model.redLamp(now)), boolText(model.alert(now)));
    text.append(R"("state":"%s","stateFresh":"%s",)",
                vehicle.seen ? vehicleStateText(vehicle.message.vehicleState) : "-",
                freshnessText(CDashboardModel::freshness(vehicle, now)));
    text.append(R"("engine":{"fresh":"%s","state":"%s","rpm":%.0f,"coolant":%.0f},)",
                freshnessText(CDashboardModel::freshness(engine, now)),
                engine.seen ? engineStateText(engine.message.engineState) : "-",
                static_cast<double>(engine.message.engineSpeedRpm.value_or(0.0F)),
                static_cast<double>(engine.message.coolantTempDegC));
    text.append(R"("brakes":{"fresh":"%s","pedal":%s,"pressure":%.1f,"speed":%.1f},)",
                freshnessText(CDashboardModel::freshness(brakes, now)), boolText(brakes.message.brakePedalPressed),
                static_cast<double>(brakes.message.brakePressureBar.value_or(0.0F)),
                static_cast<double>(brakes.message.vehicleSpeedKmh.value_or(0.0F)));
    text.append(R"("battery":{"fresh":"%s","voltage":%.2f},)", freshnessText(CDashboardModel::freshness(battery, now)),
                static_cast<double>(battery.message.batteryVoltageV.value_or(0.0F)));
    text.append(R"("lights":{"fresh":"%s","command":%s,"on":%s},)",
                freshnessText(CDashboardModel::freshness(lights, now)),
                boolText(command.seen && command.message.brakeLightsRequest), boolText(lights.message.brakeLightsOn));
    renderFaults(model, now, text);
    text.append("}");
}

}  // namespace cvc::dashboard
