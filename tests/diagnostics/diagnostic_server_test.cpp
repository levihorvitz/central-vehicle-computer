#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/can_rx_queue.hpp"
#include "comm/interface_status.hpp"
#include "diagnostics/diagnostic_server.hpp"
#include "diagnostics/dtc.hpp"
#include "diagnostics/dtc_store.hpp"
#include "fakes/fake_can_bus.hpp"
#include "fakes/fake_clock.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/event_reader.hpp"
#include "support/allocation_counter.hpp"

using namespace std::chrono_literals;
using cvc::comm::CCanRxDispatcher;
using cvc::comm::CInterfaceStatus;
using cvc::comm::EBusMode;
using cvc::comm::EOpenResult;
using cvc::comm::SCanFrame;
using cvc::comm::SReceivedFrame;
using cvc::comm::TCanRxQueue;
using cvc::diagnostics::CDiagnosticServer;
using cvc::diagnostics::CDtcStore;
using cvc::diagnostics::makeDtc;
using cvc::shared_buffer::CEventReader;
using cvc::shared_buffer::SClearFaultsRequest;
using cvc::shared_buffer::TClearFaultsRequests;
using cvc::test::allocationCount;
using cvc::test::CFakeCanBus;
using cvc::test::CFakeClock;

namespace {

class CDiagnosticServerTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(bus_.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
        ASSERT_TRUE(server_.init());
    }

    // Puts a frame from the tester on kRequestId in the receive queue.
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

    void runCycle() {
        dispatcher_.step();
        server_.step();
    }

    std::vector<SCanFrame> sentFrames() {
        std::vector<SCanFrame> frames;
        SCanFrame frame;
        while (bus_.takeTransmitted(frame)) {
            EXPECT_EQ(frame.id, CDiagnosticServer::kResponseId);
            EXPECT_EQ(frame.dlc, 8U);
            frames.push_back(frame);
        }
        return frames;
    }

    void storeDtcs(std::size_t count) {
        for (std::size_t i = 0U; i < count; ++i) {
            ASSERT_TRUE(store_.add(makeDtc('P', static_cast<std::uint16_t>(0x1000U + i)), 1000));
        }
    }

    CFakeClock clock_;
    CFakeCanBus bus_{clock_};
    CInterfaceStatus interfaceStatus_;
    TCanRxQueue rxQueue_;
    CCanRxDispatcher dispatcher_{rxQueue_};
    CDtcStore store_;
    TClearFaultsRequests clearRequests_;
    CEventReader<SClearFaultsRequest> clearRequestsReader_ = clearRequests_.reader();
    CDiagnosticServer server_{clock_, dispatcher_, bus_, interfaceStatus_, store_, clearRequests_.writer()};
};

}  // namespace

// SW_DIAG_006
TEST_F(CDiagnosticServerTest, ReadsNoDtcsInASingleFrame) {
    deliver({0x01, 0x03});

    runCycle();

    const std::vector<SCanFrame> frames = sentFrames();
    ASSERT_EQ(frames.size(), 1U);
    EXPECT_EQ(frames[0].data[0], 0x02);  // Single frame, 2 bytes.
    EXPECT_EQ(frames[0].data[1], 0x43);
    EXPECT_EQ(frames[0].data[2], 0x00);
}

// SW_DIAG_006
TEST_F(CDiagnosticServerTest, ReadsTwoDtcsInASingleFrame) {
    ASSERT_TRUE(store_.add(makeDtc('P', 0x0217U), 1000));
    ASSERT_TRUE(store_.add(makeDtc('U', 0x0121U), 1000));
    deliver({0x01, 0x03});

    runCycle();

    const std::vector<SCanFrame> frames = sentFrames();
    ASSERT_EQ(frames.size(), 1U);
    const std::array<std::uint8_t, 8> expected{0x06, 0x43, 0x02, 0x02, 0x17, 0xC1, 0x21, 0x00};
    EXPECT_EQ(frames[0].data, expected);
}

// SW_DIAG_006 SW_DIAG_008
TEST_F(CDiagnosticServerTest, SendsALongResponseAfterTheFlowControl) {
    storeDtcs(5U);  // 2 + 10 = 12 bytes: a first frame and one consecutive frame.
    deliver({0x01, 0x03});
    runCycle();

    std::vector<SCanFrame> frames = sentFrames();
    ASSERT_EQ(frames.size(), 1U);
    EXPECT_EQ(frames[0].data[0], 0x10);  // First frame,
    EXPECT_EQ(frames[0].data[1], 12U);   // 12 bytes.
    EXPECT_EQ(frames[0].data[2], 0x43);
    EXPECT_EQ(frames[0].data[3], 5U);

    deliver({0x30, 0x00, 0x00});  // Continue to send, no limits.
    runCycle();

    frames = sentFrames();
    ASSERT_EQ(frames.size(), 1U);
    EXPECT_EQ(frames[0].data[0], 0x21);  // Consecutive frame 1,
    EXPECT_EQ(frames[0].data[1], 0x10);  // the 3rd DTC, P1002.
    EXPECT_EQ(frames[0].data[2], 0x02);
}

// SW_DIAG_008
TEST_F(CDiagnosticServerTest, SendsAtMostEightConsecutiveFramesPerCycle) {
    storeDtcs(32U);  // 66 bytes: a first frame and 9 consecutive frames.
    deliver({0x01, 0x03});
    runCycle();
    static_cast<void>(sentFrames());

    deliver({0x30, 0x00, 0x00});
    runCycle();
    EXPECT_EQ(sentFrames().size(), 8U);

    runCycle();
    const std::vector<SCanFrame> last = sentFrames();
    ASSERT_EQ(last.size(), 1U);
    EXPECT_EQ(last[0].data[0], 0x29);  // Sequence number 9.
}

// SW_DIAG_008
TEST_F(CDiagnosticServerTest, WaitsForAnotherFlowControlAfterABlock) {
    storeDtcs(32U);
    deliver({0x01, 0x03});
    runCycle();
    static_cast<void>(sentFrames());

    deliver({0x30, 0x02, 0x00});  // Block size 2.
    runCycle();
    EXPECT_EQ(sentFrames().size(), 2U);
    runCycle();
    EXPECT_EQ(sentFrames().size(), 0U);

    deliver({0x30, 0x02, 0x00});
    runCycle();
    EXPECT_EQ(sentFrames().size(), 2U);
}

// SW_DIAG_008
TEST_F(CDiagnosticServerTest, SendsOneFramePerSeparationTime) {
    storeDtcs(32U);
    deliver({0x01, 0x03});
    runCycle();
    static_cast<void>(sentFrames());

    deliver({0x30, 0x00, 0x14});  // STmin 20 ms.
    runCycle();
    EXPECT_EQ(sentFrames().size(), 1U);
    clock_.advance(10ms);
    runCycle();
    EXPECT_EQ(sentFrames().size(), 0U);
    clock_.advance(10ms);
    runCycle();
    EXPECT_EQ(sentFrames().size(), 1U);
}

// SW_DIAG_008
TEST_F(CDiagnosticServerTest, AbortsWithoutFlowControlWithin1s) {
    storeDtcs(5U);
    deliver({0x01, 0x03});
    runCycle();
    static_cast<void>(sentFrames());

    clock_.advance(1s);
    runCycle();
    deliver({0x30, 0x00, 0x00});
    runCycle();

    EXPECT_EQ(server_.abortedResponses(), 1U);
    EXPECT_TRUE(sentFrames().empty());
}

// SW_DIAG_008
TEST_F(CDiagnosticServerTest, AbortsOnOverflow) {
    storeDtcs(5U);
    deliver({0x01, 0x03});
    runCycle();

    deliver({0x32, 0x00, 0x00});
    runCycle();

    EXPECT_EQ(server_.abortedResponses(), 1U);
}

// SW_DIAG_007
TEST_F(CDiagnosticServerTest, ClearRemovesTheDtcsAndClearsEveryFault) {
    storeDtcs(3U);
    deliver({0x01, 0x04});

    runCycle();

    EXPECT_EQ(store_.snapshot().count, 0U);
    SClearFaultsRequest request;
    EXPECT_TRUE(clearRequestsReader_.tryTake(request));  // One clear request, published for every fault owner.
    EXPECT_FALSE(clearRequestsReader_.tryTake(request));
    const std::vector<SCanFrame> frames = sentFrames();
    ASSERT_EQ(frames.size(), 1U);
    EXPECT_EQ(frames[0].data[0], 0x01);
    EXPECT_EQ(frames[0].data[1], 0x44);
}

// SW_DIAG_009
TEST_F(CDiagnosticServerTest, AnswersAnUnsupportedServiceNegatively) {
    deliver({0x02, 0x01, 0x0C});  // Service 01 (current data), PID 0C.

    runCycle();

    const std::vector<SCanFrame> frames = sentFrames();
    ASSERT_EQ(frames.size(), 1U);
    EXPECT_EQ(frames[0].data[0], 0x03);
    EXPECT_EQ(frames[0].data[1], 0x7F);
    EXPECT_EQ(frames[0].data[2], 0x01);
    EXPECT_EQ(frames[0].data[3], 0x11);
}

// SW_DIAG_006
TEST_F(CDiagnosticServerTest, IgnoresAnEmptySingleFrame) {
    deliver({0x00, 0x03});

    runCycle();

    EXPECT_TRUE(sentFrames().empty());
}

// SW_DIAG_010
TEST_F(CDiagnosticServerTest, DoesNotAllocateWhileRunningACycle) {
    storeDtcs(32U);
    deliver({0x01, 0x03});
    dispatcher_.step();

    const std::size_t before = allocationCount();
    server_.step();
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
}
