// CMessageSender is how the managers send their messages, so its tests trace to their send requirements.

#include <cstddef>

#include <gtest/gtest.h>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/e2e.hpp"
#include "comm/e2e_receiver.hpp"
#include "comm/interface_status.hpp"
#include "comm/message_codec.hpp"
#include "comm/message_sender.hpp"
#include "fakes/fake_can_bus.hpp"
#include "fakes/fake_clock.hpp"
#include "support/allocation_counter.hpp"

using cvc::comm::CE2eReceiver;
using cvc::comm::CInterfaceStatus;
using cvc::comm::CMessageSender;
using cvc::comm::EBusMode;
using cvc::comm::EE2eResult;
using cvc::comm::EInterfaceStatus;
using cvc::comm::EOpenResult;
using cvc::comm::SCanFrame;
using cvc::comm::SDashboardStatus;
using cvc::comm::SVehicleState;
using cvc::test::allocationCount;
using cvc::test::CFakeCanBus;
using cvc::test::CFakeClock;

namespace {

SDashboardStatus validStatus() {
    SDashboardStatus message;
    message.faultCount = 0.0F;
    return message;
}

class CMessageSenderTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(bus_.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
    }

    CFakeClock clock_;
    CFakeCanBus bus_{clock_};
    CInterfaceStatus interfaceStatus_;
    CMessageSender<SVehicleState> sender_{bus_, interfaceStatus_};
    CE2eReceiver receiver_{SVehicleState::kId};
};

}  // namespace

// SW_VSM_004 SW_LGT_003 SW_DSH_004
TEST_F(CMessageSenderTest, SendsTheEncodedMessageWithE2eProtection) {
    SVehicleState message;
    message.vehicleState = cvc::comm::EVehicleState::kLimited;

    for (int i = 0; i < 20; ++i) {
        sender_.send(message);
        SCanFrame frame;
        ASSERT_TRUE(bus_.takeTransmitted(frame)) << "send " << i;
        EXPECT_EQ(frame.id, SVehicleState::kId);
        EXPECT_EQ(frame.dlc, 8U);
        EXPECT_EQ(receiver_.check(frame.data), EE2eResult::kOk) << "send " << i;
        SVehicleState decoded;
        cvc::comm::decode(frame.data, decoded);
        EXPECT_EQ(decoded.vehicleState, cvc::comm::EVehicleState::kLimited);
    }
    EXPECT_EQ(sender_.failedSends(), 0U);
}

// SW_VSM_004 SW_LGT_004 SW_DSH_004
TEST_F(CMessageSenderTest, CountsAFailedSendWithoutMarkingTheInterfaceLost) {
    bus_.close();

    sender_.send(SVehicleState{});

    EXPECT_EQ(sender_.failedSends(), 1U);
    EXPECT_EQ(interfaceStatus_.get(), EInterfaceStatus::kAvailable);
}

// SW_VSM_004 SW_LGT_004 SW_DSH_004
TEST_F(CMessageSenderTest, MarksTheInterfaceLostWhenTheBusReportsIt) {
    bus_.loseInterface();

    sender_.send(SVehicleState{});

    EXPECT_EQ(sender_.failedSends(), 1U);
    EXPECT_EQ(interfaceStatus_.get(), EInterfaceStatus::kLost);
}

// SW_DSH_004
TEST_F(CMessageSenderTest, AMessageThatCannotBeEncodedIsAFailedSendAndNotSent) {
    CMessageSender<SDashboardStatus> sender(bus_, interfaceStatus_);
    SDashboardStatus message = validStatus();
    message.faultCount = 33.0F;  // Above the range in the ICD.

    sender.send(message);

    SCanFrame frame;
    EXPECT_FALSE(bus_.takeTransmitted(frame));
    EXPECT_EQ(sender.failedSends(), 1U);
}

// SW_VSM_004
TEST_F(CMessageSenderTest, ResetRestartsTheAliveCounterAndTheCount) {
    bus_.close();
    sender_.send(SVehicleState{});  // Fails, with alive counter 0.
    ASSERT_EQ(bus_.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
    SCanFrame frame;
    sender_.send(SVehicleState{});
    ASSERT_TRUE(bus_.takeTransmitted(frame));
    ASSERT_EQ(frame.data[cvc::comm::kCounterByte] & cvc::comm::kCounterMask, 1);
    ASSERT_EQ(sender_.failedSends(), 1U);

    sender_.reset();
    sender_.send(SVehicleState{});

    ASSERT_TRUE(bus_.takeTransmitted(frame));
    EXPECT_EQ(frame.data[cvc::comm::kCounterByte] & cvc::comm::kCounterMask, 0);
    EXPECT_EQ(sender_.failedSends(), 0U);
}

// SW_VSM_005 SW_LGT_005 SW_DSH_006
TEST_F(CMessageSenderTest, DoesNotAllocateWhenSending) {
    const std::size_t before = allocationCount();
    sender_.send(SVehicleState{});
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
}
