#include <chrono>

#include <gtest/gtest.h>

#include "comm/can_frame.hpp"
#include "comm/message_codec.hpp"
#include "core/clock.hpp"
#include "dashboard/dashboard_frames.hpp"
#include "dashboard/dashboard_model.hpp"
#include "diagnostics/dtc.hpp"
#include "support/allocation_counter.hpp"

using namespace std::chrono_literals;
using cvc::comm::SBrakeStatus;
using cvc::comm::SReceivedFrame;
using cvc::core::TTimePoint;
using cvc::dashboard::CDashboardModel;
using cvc::dashboard::EFreshness;
using cvc::diagnostics::kNoDtc;
using cvc::diagnostics::makeDtc;
using cvc::test::CDashboardFrames;

namespace {

const TTimePoint kStart = TTimePoint{} + 1s;
const std::uint16_t kCoolant = makeDtc('P', 0x0217);
const std::uint16_t kAbs = makeDtc('C', 0x1001);

class CDashboardModelTest : public ::testing::Test {
protected:
    SBrakeStatus brakes(bool pressed) {
        SBrakeStatus message;
        message.brakePedalPressed = pressed;
        message.brakePressureBar = pressed ? 40.0F : 0.0F;
        message.vehicleSpeedKmh = 0.0F;
        message.brakeBitStatus = cvc::comm::EBrakeBitStatus::kPassed;
        return message;
    }

    void status(bool amber, bool red, unsigned int count, unsigned int index, std::uint16_t dtc, TTimePoint at) {
        model_.onFrame(frames_.frame(CDashboardFrames::status(amber, red, count, index, dtc), at));
    }

    CDashboardModel model_;
    CDashboardFrames frames_;
};

}  // namespace

// SW_DSP_001
TEST_F(CDashboardModelTest, NoDataBeforeAnyFrame) {
    EXPECT_EQ(CDashboardModel::freshness(model_.brakeStatus(), kStart), EFreshness::kNoData);
    EXPECT_FALSE(model_.amberLamp(kStart));
    EXPECT_EQ(model_.faultCount(kStart), 0U);
}

// SW_DSP_001
TEST_F(CDashboardModelTest, KeepsTheLatestMessage) {
    model_.onFrame(frames_.frame(brakes(true), kStart));
    model_.onFrame(frames_.frame(brakes(false), kStart + 20ms));

    EXPECT_FALSE(model_.brakeStatus().message.brakePedalPressed);
    EXPECT_EQ(CDashboardModel::freshness(model_.brakeStatus(), kStart + 20ms), EFreshness::kOk);
}

// SW_DSP_002
TEST_F(CDashboardModelTest, SilentAfter100ms) {
    model_.onFrame(frames_.frame(brakes(true), kStart));

    EXPECT_EQ(CDashboardModel::freshness(model_.brakeStatus(), kStart + 99ms), EFreshness::kOk);
    EXPECT_EQ(CDashboardModel::freshness(model_.brakeStatus(), kStart + 100ms), EFreshness::kSilent);
}

// SW_DSP_001
TEST_F(CDashboardModelTest, IgnoresAFrameWithAWrongDlc) {
    SReceivedFrame shortFrame = frames_.frame(brakes(true), kStart);
    shortFrame.frame.dlc = 4U;

    model_.onFrame(shortFrame);

    EXPECT_FALSE(model_.brakeStatus().seen);
}

// SW_DSP_001
TEST_F(CDashboardModelTest, IgnoresACorruptedFrame) {
    SReceivedFrame corrupted = frames_.frame(brakes(true), kStart);
    corrupted.frame.data[0] ^= 0x01U;

    model_.onFrame(corrupted);

    EXPECT_FALSE(model_.brakeStatus().seen);
}

// SW_DSP_001
TEST_F(CDashboardModelTest, IgnoresARepeatedFrame) {
    const SReceivedFrame first = frames_.frame(brakes(true), kStart);
    model_.onFrame(first);

    SReceivedFrame repeated = first;  // The same alive counter again.
    repeated.timestamp = kStart + 20ms;
    model_.onFrame(repeated);

    EXPECT_EQ(model_.brakeStatus().receivedAt, kStart);
}

// SW_DSP_001
TEST_F(CDashboardModelTest, AcceptsAFrameAfterLostOnes) {
    model_.onFrame(frames_.frame(brakes(true), kStart));
    static_cast<void>(frames_.frame(brakes(true), kStart + 20ms));  // Lost on the bus.

    model_.onFrame(frames_.frame(brakes(false), kStart + 40ms));

    EXPECT_FALSE(model_.brakeStatus().message.brakePedalPressed);
}

// SW_DSP_002
TEST_F(CDashboardModelTest, ShowsTheLampsAndTheAlertAsReceived) {
    status(true, true, 0U, 0U, 0U, kStart);

    EXPECT_TRUE(model_.amberLamp(kStart + 10ms));
    EXPECT_TRUE(model_.redLamp(kStart + 10ms));
    EXPECT_TRUE(model_.alert(kStart + 10ms));
}

// SW_DSP_002
TEST_F(CDashboardModelTest, NoLampFromASilentCentralComputer) {
    status(true, true, 1U, 0U, kCoolant, kStart);

    EXPECT_FALSE(model_.amberLamp(kStart + 100ms));
    EXPECT_FALSE(model_.redLamp(kStart + 100ms));
    EXPECT_FALSE(model_.alert(kStart + 100ms));
    EXPECT_EQ(model_.faultCount(kStart + 100ms), 0U);
}

// SW_DSP_003
TEST_F(CDashboardModelTest, BuildsTheFaultListFromTheEntries) {
    status(true, false, 2U, 0U, kCoolant, kStart);
    EXPECT_EQ(model_.faultCount(kStart), 2U);
    EXPECT_EQ(model_.fault(0U), kCoolant);
    EXPECT_EQ(model_.fault(1U), kNoDtc);  // Not received yet.

    status(true, false, 2U, 1U, kAbs, kStart + 20ms);

    EXPECT_EQ(model_.fault(0U), kCoolant);
    EXPECT_EQ(model_.fault(1U), kAbs);
}

// SW_DSP_003
TEST_F(CDashboardModelTest, DropsTheEntriesWhenTheCountChanges) {
    status(true, false, 2U, 0U, kCoolant, kStart);
    status(true, false, 2U, 1U, kAbs, kStart + 20ms);

    status(true, false, 1U, 0U, kAbs, kStart + 40ms);

    EXPECT_EQ(model_.faultCount(kStart + 40ms), 1U);
    EXPECT_EQ(model_.fault(0U), kAbs);
    EXPECT_EQ(model_.fault(1U), kNoDtc);
}

// SW_DSP_003
TEST_F(CDashboardModelTest, AnEmptyListAfterTheFaultsClear) {
    status(true, false, 1U, 0U, kCoolant, kStart);

    status(false, false, 0U, 0U, 0U, kStart + 20ms);

    EXPECT_EQ(model_.faultCount(kStart + 20ms), 0U);
    EXPECT_EQ(model_.fault(0U), kNoDtc);
}

// SW_DSP_009
TEST_F(CDashboardModelTest, DoesNotAllocateWhenTakingAFrame) {
    const SReceivedFrame frame = frames_.frame(CDashboardFrames::status(true, false, 1U, 0U, kCoolant), kStart);

    const std::size_t before = cvc::test::allocationCount();
    model_.onFrame(frame);
    const std::size_t after = cvc::test::allocationCount();

    EXPECT_EQ(after - before, 0U);
}
