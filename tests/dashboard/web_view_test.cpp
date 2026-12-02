#include <chrono>
#include <cstddef>
#include <string_view>

#include <gtest/gtest.h>

#include "comm/message_codec.hpp"
#include "core/clock.hpp"
#include "dashboard/dashboard_frames.hpp"
#include "dashboard/dashboard_model.hpp"
#include "dashboard/text_buffer.hpp"
#include "dashboard/web_view.hpp"
#include "diagnostics/dtc.hpp"
#include "support/allocation_counter.hpp"

using namespace std::chrono_literals;
using cvc::core::TTimePoint;
using cvc::dashboard::CDashboardModel;
using cvc::dashboard::CTextBuffer;
using cvc::diagnostics::makeDtc;
using cvc::test::CDashboardFrames;

namespace {

const TTimePoint kStart = TTimePoint{} + 1s;

bool contains(std::string_view text, std::string_view part) {
    return text.find(part) != std::string_view::npos;
}

class CWebViewTest : public ::testing::Test {
protected:
    std::string_view render(TTimePoint now) {
        renderJson(model_, now, text_);
        return std::string_view(text_.data(), text_.size());
    }

    CDashboardModel model_;
    CDashboardFrames frames_;
    CTextBuffer text_;
};

}  // namespace

// SW_DSP_002
TEST_F(CWebViewTest, NoDataBeforeAnyFrame) {
    const std::string_view json = render(kStart);

    EXPECT_EQ(json.front(), '{');
    EXPECT_EQ(json.back(), '}');
    EXPECT_TRUE(contains(json, R"("central":"no data","amber":false,"red":false,"alert":false)")) << json;
    EXPECT_TRUE(contains(json, R"("faults":[])")) << json;
}

// SW_DSP_002
TEST_F(CWebViewTest, ShowsTheLamps) {
    model_.onFrame(frames_.frame(CDashboardFrames::status(false, true, 0U, 0U, 0U), kStart));

    const std::string_view json = render(kStart + 10ms);

    EXPECT_TRUE(contains(json, R"("central":"ok","amber":false,"red":true,"alert":true)")) << json;
}

// SW_DSP_003
TEST_F(CWebViewTest, ListsTheActiveFaults) {
    model_.onFrame(frames_.frame(CDashboardFrames::status(true, false, 2U, 1U, makeDtc('C', 0x1001)), kStart));

    const std::string_view json = render(kStart + 10ms);

    EXPECT_TRUE(contains(json, R"("faults":[{"dtc":null,"text":null},{"dtc":"C1001","text":")")) << json;
}

// SW_DSP_001
TEST_F(CWebViewTest, ShowsTheLiveValues) {
    cvc::comm::SEngineStatus engine;
    engine.engineState = cvc::comm::EEngineState::kRunning;
    engine.engineSpeedRpm = 2500.0F;
    engine.coolantTempDegC = 90.0F;
    engine.engineBitStatus = cvc::comm::EEngineBitStatus::kPassed;
    model_.onFrame(frames_.frame(engine, kStart));
    cvc::comm::SVehicleState vehicle;
    vehicle.vehicleState = cvc::comm::EVehicleState::kNormal;
    model_.onFrame(frames_.frame(vehicle, kStart));

    const std::string_view json = render(kStart + 10ms);

    EXPECT_TRUE(contains(json, R"("engine":{"fresh":"ok","state":"running","rpm":2500,"coolant":90})")) << json;
    EXPECT_TRUE(contains(json, R"("state":"Normal","stateFresh":"ok")")) << json;
    EXPECT_TRUE(contains(json, R"("brakes":{"fresh":"no data")")) << json;
}

// SW_DSP_009
TEST_F(CWebViewTest, DoesNotAllocateWhenRendering) {
    model_.onFrame(frames_.frame(CDashboardFrames::status(true, false, 1U, 0U, makeDtc('C', 0x1001)), kStart));

    const std::size_t before = cvc::test::allocationCount();
    renderJson(model_, kStart + 10ms, text_);
    const std::size_t after = cvc::test::allocationCount();

    EXPECT_EQ(after - before, 0U);
}

// SW_DSP_010
TEST_F(CWebViewTest, ShowsTheSpeedAndTheBatteryVoltage) {
    cvc::comm::SBrakeStatus brakes;
    brakes.brakePressureBar = 0.0F;
    brakes.vehicleSpeedKmh = 87.0F;
    brakes.brakeBitStatus = cvc::comm::EBrakeBitStatus::kPassed;
    model_.onFrame(frames_.frame(brakes, kStart));
    cvc::comm::SBatteryStatus battery;
    battery.batteryVoltageV = 12.6F;
    battery.batteryBitStatus = cvc::comm::EBatteryBitStatus::kPassed;
    model_.onFrame(frames_.frame(battery, kStart));

    const std::string_view json = render(kStart + 10ms);

    EXPECT_TRUE(contains(json, R"("speed":87.0})")) << json;
    EXPECT_TRUE(contains(json, R"("battery":{"fresh":"ok","voltage":12.60})")) << json;
}
