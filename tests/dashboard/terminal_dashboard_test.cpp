// Test-environment code: no software requirements to trace (docs/design/simulation_and_dashboard.md).

#include <chrono>
#include <cstddef>
#include <string_view>

#include <gtest/gtest.h>

#include "comm/can_frame.hpp"
#include "comm/message_codec.hpp"
#include "core/clock.hpp"
#include "dashboard/terminal_dashboard.hpp"

using namespace std::chrono_literals;
using cvc::comm::EEncodeResult;
using cvc::comm::SBrakeStatus;
using cvc::comm::SEngineStatus;
using cvc::comm::SLightCommand;
using cvc::comm::SReceivedFrame;
using cvc::core::TTimePoint;
using cvc::dashboard::CTerminalDashboard;

namespace {

const TTimePoint kStart = TTimePoint{} + 1s;

SReceivedFrame brakeStatus(bool pressed, TTimePoint at) {
    SBrakeStatus message;
    message.brakePedalPressed = pressed;
    message.brakePressureBar = pressed ? 40.0F : 0.0F;
    message.brakeBitStatus = cvc::comm::EBrakeBitStatus::kPassed;
    SReceivedFrame received;
    received.frame.id = SBrakeStatus::kId;
    received.frame.dlc = 8U;
    EXPECT_EQ(cvc::comm::encode(message, received.frame.data), EEncodeResult::kOk);
    received.timestamp = at;
    return received;
}

SReceivedFrame engineStatus(cvc::comm::EEngineState state, float speedRpm, TTimePoint at) {
    SEngineStatus message;
    message.engineState = state;
    message.engineSpeedRpm = speedRpm;
    message.coolantTempDegC = 90.0F;
    message.engineBitStatus = cvc::comm::EEngineBitStatus::kPassed;
    SReceivedFrame received;
    received.frame.id = SEngineStatus::kId;
    received.frame.dlc = 8U;
    EXPECT_EQ(cvc::comm::encode(message, received.frame.data), EEncodeResult::kOk);
    received.timestamp = at;
    return received;
}

SReceivedFrame lightCommand(bool on, TTimePoint at) {
    SLightCommand message;
    message.brakeLightsRequest = on;
    SReceivedFrame received;
    received.frame.id = SLightCommand::kId;
    received.frame.dlc = 8U;
    EXPECT_EQ(cvc::comm::encode(message, received.frame.data), EEncodeResult::kOk);
    received.timestamp = at;
    return received;
}

// The rendered line that starts with prefix, or an empty view if there is none.
std::string_view line(std::string_view text, std::string_view prefix) {
    const std::size_t start = text.find(prefix);
    if (start == std::string_view::npos) {
        return {};
    }
    const std::size_t end = text.find('\n', start);
    return text.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
}

class CTerminalDashboardTest : public ::testing::Test {
protected:
    std::string_view render(TTimePoint now) {
        const std::size_t length = dashboard_.render(now, text_);
        return std::string_view(text_.data(), length);
    }

    CTerminalDashboard dashboard_;
    CTerminalDashboard::TText text_{};
};

}  // namespace

TEST_F(CTerminalDashboardTest, ShowsNoDataBeforeAnyFrame) {
    const std::string_view brakes = line(render(kStart), "Brakes");

    EXPECT_NE(brakes.find("no data"), std::string_view::npos) << brakes;
}

TEST_F(CTerminalDashboardTest, ShowsThePedalAndTheCommand) {
    dashboard_.onFrame(brakeStatus(true, kStart));
    dashboard_.onFrame(lightCommand(true, kStart));

    const std::string_view text = render(kStart + 10ms);

    EXPECT_NE(line(text, "Brakes").find("PRESSED"), std::string_view::npos) << text;
    EXPECT_NE(line(text, "Brakes").find("ok"), std::string_view::npos) << text;
    EXPECT_NE(line(text, "Central").find("ON"), std::string_view::npos) << text;
}

TEST_F(CTerminalDashboardTest, ShowsTheLatestFrame) {
    dashboard_.onFrame(brakeStatus(true, kStart));
    dashboard_.onFrame(brakeStatus(false, kStart + 20ms));

    EXPECT_NE(line(render(kStart + 30ms), "Brakes").find("released"), std::string_view::npos);
}

TEST_F(CTerminalDashboardTest, ShowsSilentAfter100ms) {
    dashboard_.onFrame(brakeStatus(true, kStart));

    EXPECT_EQ(line(render(kStart + 99ms), "Brakes").find("SILENT"), std::string_view::npos);
    EXPECT_NE(line(render(kStart + 100ms), "Brakes").find("SILENT"), std::string_view::npos);
}

TEST_F(CTerminalDashboardTest, IgnoresFramesWithAWrongDlc) {
    SReceivedFrame shortFrame = brakeStatus(true, kStart);
    shortFrame.frame.dlc = 4U;

    dashboard_.onFrame(shortFrame);

    EXPECT_NE(line(render(kStart), "Brakes").find("no data"), std::string_view::npos);
}

TEST_F(CTerminalDashboardTest, ShowsTheEngine) {
    dashboard_.onFrame(engineStatus(cvc::comm::EEngineState::kRunning, 2500.0F, kStart));

    const std::string_view engine = line(render(kStart + 10ms), "Engine");

    EXPECT_NE(engine.find("running"), std::string_view::npos) << engine;
    EXPECT_NE(engine.find("2500 rpm"), std::string_view::npos) << engine;
    EXPECT_NE(engine.find("90 degC"), std::string_view::npos) << engine;
    EXPECT_NE(engine.find("ok"), std::string_view::npos) << engine;
}

TEST_F(CTerminalDashboardTest, ShowsTheVehicleState) {
    cvc::comm::SVehicleState message;
    message.vehicleState = cvc::comm::EVehicleState::kLimited;
    SReceivedFrame received;
    received.frame.id = cvc::comm::SVehicleState::kId;
    received.frame.dlc = 8U;
    ASSERT_EQ(cvc::comm::encode(message, received.frame.data), EEncodeResult::kOk);
    received.timestamp = kStart;
    dashboard_.onFrame(received);

    const std::string_view vehicle = line(render(kStart + 10ms), "VEHICLE_STATE");

    EXPECT_NE(vehicle.find("LIMITED"), std::string_view::npos) << vehicle;
    EXPECT_NE(vehicle.find("ok"), std::string_view::npos) << vehicle;
}
