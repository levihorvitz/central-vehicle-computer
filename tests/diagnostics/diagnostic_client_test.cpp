#include <array>
#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "diagnostics/diagnostic_client.hpp"
#include "fakes/fake_can_bus.hpp"
#include "fakes/fake_clock.hpp"

using cvc::comm::EBusMode;
using cvc::comm::EOpenResult;
using cvc::comm::SCanFrame;
using cvc::diagnostics::CDiagnosticClient;
using cvc::diagnostics::ERequestResult;
using cvc::test::CFakeCanBus;
using cvc::test::CFakeClock;

namespace {

constexpr std::uint32_t kRequestId = 0x7E5U;
constexpr std::uint32_t kResponseId = 0x7EDU;

SCanFrame frame(std::uint32_t id, std::initializer_list<std::uint8_t> bytes) {
    SCanFrame result;
    result.id = id;
    result.dlc = 8U;
    std::size_t i = 0U;
    for (const std::uint8_t byte : bytes) {
        result.data[i++] = byte;
    }
    return result;
}

class CDiagnosticClientTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(bus_.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
    }

    ERequestResult read() {
        const std::array<std::uint8_t, 1> request{0x03};
        return client_.request(request.data(), request.size(), response_, length_);
    }

    CFakeClock clock_;
    CFakeCanBus bus_{clock_};
    CDiagnosticClient client_{bus_, kRequestId, kResponseId};
    CDiagnosticClient::TResponse response_{};
    std::size_t length_ = 0U;
};

}  // namespace

// SW_DIAG_006
TEST_F(CDiagnosticClientTest, SendsTheRequestAndReadsASingleFrameResponse) {
    bus_.deliver(frame(0x100U, {0x01}));  // Another unit's frame is skipped.
    bus_.deliver(frame(kResponseId, {0x02, 0x43, 0x00}));

    ASSERT_EQ(read(), ERequestResult::kOk);

    EXPECT_EQ(length_, 2U);
    EXPECT_EQ(response_[0], 0x43);
    SCanFrame sent;
    ASSERT_TRUE(bus_.takeTransmitted(sent));
    EXPECT_EQ(sent.id, kRequestId);
    EXPECT_EQ(sent.data[0], 0x01);
    EXPECT_EQ(sent.data[1], 0x03);
}

// SW_DIAG_008
TEST_F(CDiagnosticClientTest, SendsFlowControlAndCollectsAMultiFrameResponse) {
    bus_.deliver(frame(kResponseId, {0x10, 0x0C, 0x43, 0x05, 0x10, 0x00, 0x10, 0x01}));
    bus_.deliver(frame(kResponseId, {0x21, 0x10, 0x02, 0x10, 0x03, 0x10, 0x04}));

    ASSERT_EQ(read(), ERequestResult::kOk);

    EXPECT_EQ(length_, 12U);
    EXPECT_EQ(response_[1], 5U);
    EXPECT_EQ(response_[11], 0x04);
    SCanFrame sent;
    ASSERT_TRUE(bus_.takeTransmitted(sent));  // The request.
    ASSERT_TRUE(bus_.takeTransmitted(sent));  // The flow control.
    EXPECT_EQ(sent.data[0], 0x30);
}

// SW_DIAG_008
TEST_F(CDiagnosticClientTest, RejectsAWrongSequenceNumber) {
    bus_.deliver(frame(kResponseId, {0x10, 0x0C, 0x43, 0x05, 0x10, 0x00, 0x10, 0x01}));
    bus_.deliver(frame(kResponseId, {0x22, 0x10, 0x02, 0x10, 0x03, 0x10, 0x04}));

    EXPECT_EQ(read(), ERequestResult::kInvalidResponse);
}

// SW_DIAG_006
TEST_F(CDiagnosticClientTest, TimesOutWithoutAResponse) {
    EXPECT_EQ(read(), ERequestResult::kTimeout);
}

// SW_DIAG_011
TEST_F(CDiagnosticClientTest, WaitsForTheFinalResponseAfterResponsePending) {
    bus_.deliver(frame(kResponseId, {0x03, 0x7F, 0x31, 0x78}));
    bus_.deliver(frame(kResponseId, {0x05, 0x71, 0x01, 0x02, 0x01, 0x00}));
    const std::array<std::uint8_t, 4> request{0x31, 0x01, 0x02, 0x01};

    ASSERT_EQ(client_.request(request.data(), request.size(), response_, length_), ERequestResult::kOk);

    EXPECT_EQ(length_, 5U);
    EXPECT_EQ(response_[0], 0x71);
    EXPECT_EQ(response_[4], 0x00);
}

// SW_DIAG_009
TEST_F(CDiagnosticClientTest, GivesAnotherNegativeResponseAsTheResponse) {
    bus_.deliver(frame(kResponseId, {0x03, 0x7F, 0x31, 0x21}));
    const std::array<std::uint8_t, 4> request{0x31, 0x01, 0x02, 0x01};

    ASSERT_EQ(client_.request(request.data(), request.size(), response_, length_), ERequestResult::kOk);

    EXPECT_EQ(length_, 3U);
    EXPECT_EQ(response_[2], 0x21);
}

// On the vehicle the drive logger polls the same engine control unit, whose answers to it come on the same
// identifier while the tool waits for its own.
// SW_DIAG_013
TEST_F(CDiagnosticClientTest, IgnoresTheAnswersToAnotherTestersRequests) {
    bus_.deliver(frame(kResponseId, {0x04, 0x41, 0x0D, 0x32, 0x00}));                    // 41 0D: vehicle speed.
    bus_.deliver(frame(kResponseId, {0x03, 0x7F, 0x01, 0x12}));                          // A refusal of service 01.
    bus_.deliver(frame(kResponseId, {0x10, 0x14, 0x49, 0x02, 0x01, 0x57, 0x30, 0x4C}));  // The start of a VIN.
    bus_.deliver(frame(kResponseId, {0x21, 0x30, 0x30, 0x30, 0x30, 0x34, 0x33, 0x4D}));
    bus_.deliver(frame(kResponseId, {0x02, 0x43, 0x00}));

    ASSERT_EQ(read(), ERequestResult::kOk);

    EXPECT_EQ(length_, 2U);
    EXPECT_EQ(response_[0], 0x43);
    SCanFrame sent;
    ASSERT_TRUE(bus_.takeTransmitted(sent));   // The request.
    EXPECT_FALSE(bus_.takeTransmitted(sent));  // No flow control for another tester's VIN.
}

// SW_DIAG_013
TEST_F(CDiagnosticClientTest, TimesOutWhenOnlyAnotherTesterGetsAnswers) {
    for (int i = 0; i < 20; ++i) {
        bus_.deliver(frame(kResponseId, {0x04, 0x41, 0x0D, 0x32, 0x00}));
    }

    EXPECT_EQ(read(), ERequestResult::kTimeout);
}
