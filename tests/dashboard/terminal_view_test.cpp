#include <chrono>
#include <cstddef>
#include <string_view>

#include <gtest/gtest.h>

#include "comm/message_codec.hpp"
#include "core/clock.hpp"
#include "dashboard/dashboard_frames.hpp"
#include "dashboard/dashboard_model.hpp"
#include "dashboard/terminal_view.hpp"
#include "dashboard/text_buffer.hpp"
#include "diagnostics/dtc.hpp"

using namespace std::chrono_literals;
using cvc::comm::SBrakeStatus;
using cvc::comm::SEngineStatus;
using cvc::comm::SLightCommand;
using cvc::core::TTimePoint;
using cvc::dashboard::CDashboardModel;
using cvc::dashboard::CTextBuffer;
using cvc::diagnostics::makeDtc;
using cvc::test::CDashboardFrames;

namespace {

const TTimePoint kStart = TTimePoint{} + 1s;

// The rendered line that starts with prefix, or an empty view if there is none.
std::string_view line(std::string_view text, std::string_view prefix) {
    const std::size_t start = text.find(prefix);
    if (start == std::string_view::npos) {
        return {};
    }
    const std::size_t end = text.find('\n', start);
    return text.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
}

bool contains(std::string_view text, std::string_view part) {
    return text.find(part) != std::string_view::npos;
}

class CTerminalViewTest : public ::testing::Test {
protected:
    std::string_view render(TTimePoint now) {
        renderTerminal(model_, now, text_);
        return std::string_view(text_.data(), text_.size());
    }

    CDashboardModel model_;
    CDashboardFrames frames_;
    CTextBuffer text_;
};

}  // namespace

TEST_F(CTerminalViewTest, ShowsNoDataBeforeAnyFrame) {
    const std::string_view text = render(kStart);

    EXPECT_TRUE(contains(line(text, "Brakes"), "no data")) << text;
    EXPECT_TRUE(contains(line(text, "Warning lamps"), "no data")) << text;
}

TEST_F(CTerminalViewTest, ShowsThePedalAndTheCommand) {
    SBrakeStatus brakes;
    brakes.brakePedalPressed = true;
    brakes.brakePressureBar = 40.0F;
    brakes.vehicleSpeedKmh = 0.0F;
    brakes.brakeBitStatus = cvc::comm::EBrakeBitStatus::kPassed;
    model_.onFrame(frames_.frame(brakes, kStart));
    SLightCommand command;
    command.brakeLightsRequest = true;
    model_.onFrame(frames_.frame(command, kStart));

    const std::string_view text = render(kStart + 10ms);

    EXPECT_TRUE(contains(line(text, "Brakes"), "PRESSED")) << text;
    EXPECT_TRUE(contains(line(text, "Brakes"), "ok")) << text;
    EXPECT_TRUE(contains(line(text, "Central comp.   LIGHT"), "ON")) << text;
}

TEST_F(CTerminalViewTest, ShowsTheEngine) {
    SEngineStatus engine;
    engine.engineState = cvc::comm::EEngineState::kRunning;
    engine.engineSpeedRpm = 2500.0F;
    engine.coolantTempDegC = 90.0F;
    engine.engineBitStatus = cvc::comm::EEngineBitStatus::kPassed;
    model_.onFrame(frames_.frame(engine, kStart));

    const std::string_view engineLine = line(render(kStart + 10ms), "Engine");

    EXPECT_TRUE(contains(engineLine, "running")) << engineLine;
    EXPECT_TRUE(contains(engineLine, "2500 rpm")) << engineLine;
    EXPECT_TRUE(contains(engineLine, "90 degC")) << engineLine;
}

TEST_F(CTerminalViewTest, ShowsTheVehicleState) {
    cvc::comm::SVehicleState vehicle;
    vehicle.vehicleState = cvc::comm::EVehicleState::kLimited;
    model_.onFrame(frames_.frame(vehicle, kStart));

    const std::string_view vehicleLine = line(render(kStart + 10ms), "Central comp.   VEHICLE_STATE");

    EXPECT_TRUE(contains(vehicleLine, "LIMITED")) << vehicleLine;
    EXPECT_TRUE(contains(vehicleLine, "ok")) << vehicleLine;
}

// SW_DSP_002
TEST_F(CTerminalViewTest, ShowsTheLampsAndTheAlert) {
    model_.onFrame(frames_.frame(CDashboardFrames::status(true, true, 0U, 0U, 0U), kStart));

    const std::string_view lamps = line(render(kStart + 10ms), "Warning lamps");

    EXPECT_TRUE(contains(lamps, "[AMBER]")) << lamps;
    EXPECT_TRUE(contains(lamps, "[RED]")) << lamps;
    EXPECT_TRUE(contains(lamps, "ALERT")) << lamps;
}

// SW_DSP_002
TEST_F(CTerminalViewTest, ShowsASilentCentralComputer) {
    model_.onFrame(frames_.frame(CDashboardFrames::status(true, false, 0U, 0U, 0U), kStart));

    const std::string_view lamps = line(render(kStart + 100ms), "Warning lamps");

    EXPECT_TRUE(contains(lamps, "SILENT")) << lamps;
    EXPECT_FALSE(contains(lamps, "[AMBER]")) << lamps;
}

// SW_DSP_003
TEST_F(CTerminalViewTest, ShowsEachActiveFaultWithItsCodeAndDescription) {
    model_.onFrame(frames_.frame(CDashboardFrames::status(true, false, 2U, 0U, makeDtc('P', 0x0217)), kStart));

    const std::string_view text = render(kStart + 10ms);

    EXPECT_TRUE(contains(text, "Active faults: 2")) << text;
    EXPECT_TRUE(contains(line(text, "  P0217"), "oolant")) << text;
    EXPECT_TRUE(contains(text, "  ...")) << text;  // The second entry has not arrived yet.
}

// SW_DSP_010
TEST_F(CTerminalViewTest, ShowsTheSpeedAndTheBatteryVoltage) {
    SBrakeStatus brakes;
    brakes.brakePressureBar = 0.0F;
    brakes.vehicleSpeedKmh = 87.0F;
    brakes.brakeBitStatus = cvc::comm::EBrakeBitStatus::kPassed;
    model_.onFrame(frames_.frame(brakes, kStart));
    cvc::comm::SBatteryStatus battery;
    battery.batteryVoltageV = 12.6F;
    battery.batteryBitStatus = cvc::comm::EBatteryBitStatus::kPassed;
    model_.onFrame(frames_.frame(battery, kStart));

    const std::string_view text = render(kStart + 10ms);

    EXPECT_TRUE(contains(line(text, "Brakes"), "87.0 km/h")) << text;
    EXPECT_TRUE(contains(line(text, "Battery"), "12.60 V")) << text;
}
