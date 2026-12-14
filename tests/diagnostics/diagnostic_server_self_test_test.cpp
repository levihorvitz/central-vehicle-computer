// Service 31 (RoutineControl) of the diagnostic server: the initiated self-test (ADR 0016).

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include <gtest/gtest.h>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/can_rx_queue.hpp"
#include "comm/interface_status.hpp"
#include "comm/message_codec.hpp"
#include "diagnostics/diagnostic_server.hpp"
#include "diagnostics/dtc_store.hpp"
#include "diagnostics/initiated_bit.hpp"
#include "fakes/fake_can_bus.hpp"
#include "fakes/fake_clock.hpp"
#include "shared_buffer/clear_faults_request.hpp"

using cvc::comm::CCanRxDispatcher;
using cvc::comm::CInterfaceStatus;
using cvc::comm::EBitTarget;
using cvc::comm::EBusMode;
using cvc::comm::EOpenResult;
using cvc::comm::SCanFrame;
using cvc::comm::SReceivedFrame;
using cvc::comm::TCanRxQueue;
using cvc::diagnostics::CDiagnosticServer;
using cvc::diagnostics::CDtcStore;
using cvc::diagnostics::EInitiatedBitResult;
using cvc::diagnostics::EInitiatedBitStart;
using cvc::diagnostics::IInitiatedBit;
using cvc::test::CFakeCanBus;
using cvc::test::CFakeClock;

namespace {

class CFakeInitiatedBit final : public IInitiatedBit {
public:
    EInitiatedBitStart startResult = EInitiatedBitStart::kStarted;
    std::vector<EBitTarget> started;
    bool hasResult = false;
    EInitiatedBitResult result = EInitiatedBitResult::kPassed;

    EInitiatedBitStart start(EBitTarget unit) noexcept override {
        started.push_back(unit);
        return startResult;
    }

    bool takeResult(EInitiatedBitResult& taken) noexcept override {
        if (!hasResult) {
            return false;
        }
        hasResult = false;
        taken = result;
        return true;
    }
};

class CDiagnosticServerSelfTestTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(bus_.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
        ASSERT_TRUE(server_.setInitiatedBit(initiatedBit_));
        ASSERT_TRUE(server_.init());
    }

    void deliver(std::initializer_list<std::uint8_t> bytes) {
        SReceivedFrame received;
        received.frame.id = CDiagnosticServer::kRequestId;
        received.frame.dlc = 8U;
        std::size_t i = 0U;
        for (const std::uint8_t byte : bytes) {
            received.frame.data[i++] = byte;
        }
        received.timestamp = clock_.now();
        ASSERT_TRUE(rxQueue_.tryPush(received));
    }

    // Runs one cycle and returns the single frame the server sent, or a frame of zeros if none.
    SCanFrame runCycle() {
        dispatcher_.step();
        server_.step();
        SCanFrame frame{};
        if (bus_.takeTransmitted(frame)) {
            EXPECT_EQ(frame.id, CDiagnosticServer::kResponseId);
            SCanFrame extra;
            EXPECT_FALSE(bus_.takeTransmitted(extra));
        }
        return frame;
    }

    static void expectNegative(const SCanFrame& frame, std::uint8_t code) {
        EXPECT_EQ(frame.data[0], 0x03);
        EXPECT_EQ(frame.data[1], 0x7F);
        EXPECT_EQ(frame.data[2], 0x31);
        EXPECT_EQ(frame.data[3], code);
    }

    CFakeClock clock_;
    CFakeCanBus bus_{clock_};
    CInterfaceStatus interfaceStatus_;
    TCanRxQueue rxQueue_;
    CCanRxDispatcher dispatcher_{rxQueue_};
    CDtcStore store_;
    CFakeInitiatedBit initiatedBit_;
    cvc::shared_buffer::TClearFaultsRequests clearRequests_;
    CDiagnosticServer server_{clock_, dispatcher_, bus_, interfaceStatus_, store_, clearRequests_.writer()};
};

}  // namespace

// SW_DIAG_011
TEST_F(CDiagnosticServerSelfTestTest, StartsTheSelfTestAndAnswersResponsePending) {
    deliver({0x04, 0x31, 0x01, 0x02, 0x02});  // Routine 0x0202: the brakes.

    expectNegative(runCycle(), 0x78);

    ASSERT_EQ(initiatedBit_.started.size(), 1U);
    EXPECT_EQ(initiatedBit_.started[0], EBitTarget::kBrakes);
}

// SW_DIAG_011
TEST_F(CDiagnosticServerSelfTestTest, SendsTheResultWhenTheSelfTestEnds) {
    deliver({0x04, 0x31, 0x01, 0x02, 0x01});
    static_cast<void>(runCycle());
    EXPECT_EQ(runCycle().data[0], 0x00);  // Nothing while the self-test runs.

    initiatedBit_.hasResult = true;
    initiatedBit_.result = EInitiatedBitResult::kFailed;
    const SCanFrame frame = runCycle();

    EXPECT_EQ(frame.data[0], 0x05);
    EXPECT_EQ(frame.data[1], 0x71);
    EXPECT_EQ(frame.data[2], 0x01);
    EXPECT_EQ(frame.data[3], 0x02);
    EXPECT_EQ(frame.data[4], 0x01);
    EXPECT_EQ(frame.data[5], CDiagnosticServer::kSelfTestFailed);
}

// SW_DIAG_011
TEST_F(CDiagnosticServerSelfTestTest, SendsEveryResult) {
    const std::initializer_list<std::pair<EInitiatedBitResult, std::uint8_t>> cases{
        {EInitiatedBitResult::kPassed, CDiagnosticServer::kSelfTestPassed},
        {EInitiatedBitResult::kFailed, CDiagnosticServer::kSelfTestFailed},
        {EInitiatedBitResult::kNoResponse, CDiagnosticServer::kSelfTestNoResponse}};
    for (const auto& [result, status] : cases) {
        deliver({0x04, 0x31, 0x01, 0x02, 0x06});
        static_cast<void>(runCycle());
        initiatedBit_.hasResult = true;
        initiatedBit_.result = result;
        EXPECT_EQ(runCycle().data[5], status);
    }
}

// SW_DIAG_012
TEST_F(CDiagnosticServerSelfTestTest, IsBusyWhileASelfTestIsPending) {
    deliver({0x04, 0x31, 0x01, 0x02, 0x01});
    static_cast<void>(runCycle());

    deliver({0x04, 0x31, 0x01, 0x02, 0x02});

    expectNegative(runCycle(), 0x21);
    EXPECT_EQ(initiatedBit_.started.size(), 1U);
}

// SW_DIAG_012
TEST_F(CDiagnosticServerSelfTestTest, IsBusyWhenTheRunnerIs) {
    initiatedBit_.startResult = EInitiatedBitStart::kBusy;
    deliver({0x04, 0x31, 0x01, 0x02, 0x01});

    expectNegative(runCycle(), 0x21);
}

// SW_DIAG_012
TEST_F(CDiagnosticServerSelfTestTest, RejectsAnUnknownRoutine) {
    for (const std::uint8_t low : {std::uint8_t{0x00}, std::uint8_t{0x07}}) {
        deliver({0x04, 0x31, 0x01, 0x02, low});
        expectNegative(runCycle(), 0x31);
    }
    deliver({0x04, 0x31, 0x01, 0x03, 0x01});
    expectNegative(runCycle(), 0x31);

    initiatedBit_.startResult = EInitiatedBitStart::kUnknownUnit;
    deliver({0x04, 0x31, 0x01, 0x02, 0x05});
    expectNegative(runCycle(), 0x31);
}

// SW_DIAG_012
TEST_F(CDiagnosticServerSelfTestTest, RejectsAnotherSubFunction) {
    deliver({0x04, 0x31, 0x03, 0x02, 0x01});  // requestRoutineResults

    expectNegative(runCycle(), 0x12);
}

// SW_DIAG_012
TEST_F(CDiagnosticServerSelfTestTest, RejectsAWrongLength) {
    deliver({0x03, 0x31, 0x01, 0x02});

    expectNegative(runCycle(), 0x13);
}

// SW_DIAG_011
TEST(CDiagnosticServerWithoutSelfTestTest, DoesNotSupportService31) {
    CFakeClock clock;
    CFakeCanBus bus{clock};
    ASSERT_EQ(bus.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
    CInterfaceStatus interfaceStatus;
    TCanRxQueue rxQueue;
    CCanRxDispatcher dispatcher{rxQueue};
    CDtcStore store;
    cvc::shared_buffer::TClearFaultsRequests clearRequests;
    CDiagnosticServer server{clock, dispatcher, bus, interfaceStatus, store, clearRequests.writer()};
    ASSERT_TRUE(server.init());
    SReceivedFrame received;
    received.frame.id = CDiagnosticServer::kRequestId;
    received.frame.dlc = 8U;
    received.frame.data = {0x04, 0x31, 0x01, 0x02, 0x01, 0x00, 0x00, 0x00};
    ASSERT_TRUE(rxQueue.tryPush(received));

    dispatcher.step();
    server.step();

    SCanFrame frame;
    ASSERT_TRUE(bus.takeTransmitted(frame));
    EXPECT_EQ(frame.data[3], 0x11);
}
