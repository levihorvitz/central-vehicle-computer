// The initiated self-test end to end, on fake buses: diagnostic request, server, runner, BIT_REQUEST, the
// simulated brake unit, BRAKE_STATUS, brakes manager, and the final response (ADR 0016).

#include <chrono>
#include <cstdint>

#include <gtest/gtest.h>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/can_rx_queue.hpp"
#include "comm/interface_status.hpp"
#include "comm/message_codec.hpp"
#include "diagnostics/diagnostic_server.hpp"
#include "diagnostics/dtc_store.hpp"
#include "diagnostics/initiated_bit_runner.hpp"
#include "fakes/fake_can_bus.hpp"
#include "fakes/fake_clock.hpp"
#include "managers/brakes_manager.hpp"
#include "shared_buffer/brake_unit_status.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"
#include "simulation/simulated_brakes_unit.hpp"
#include "support/fault_severities.hpp"

using namespace std::chrono_literals;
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
using cvc::diagnostics::CInitiatedBitRunner;
using cvc::managers::CBrakesManager;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::SBrakeUnitStatus;
using cvc::shared_buffer::SUnitFaults;
using cvc::simulation::CSimulatedBrakesUnit;
using cvc::test::CFakeCanBus;
using cvc::test::CFakeClock;

namespace {

class CInitiatedBitChainTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(centralBus_.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
        ASSERT_EQ(unitBus_.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
        ASSERT_TRUE(runner_.addUnit(EBitTarget::kBrakes, brakeFaults_.reader()));
        ASSERT_TRUE(server_.setInitiatedBit(runner_));
        ASSERT_TRUE(server_.init());
        ASSERT_TRUE(brakes_.init());
        ASSERT_TRUE(runner_.init());
    }

    // One 20 ms cycle of the unit and of the central computer, with the frames each sent carried across.
    // Returns a diagnostic response the central computer sent, if any (data[0] is 0 otherwise).
    SCanFrame runCycle() {
        clock_.advance(20ms);
        unit_.step();
        SCanFrame frame;
        while (unitBus_.takeTransmitted(frame)) {
            push(frame);
        }
        dispatcher_.step();
        server_.step();
        brakes_.step();
        runner_.step();
        SCanFrame response{};
        while (centralBus_.takeTransmitted(frame)) {
            if (frame.id == CDiagnosticServer::kResponseId) {
                response = frame;
            } else {
                unitBus_.deliver(frame);
            }
        }
        return response;
    }

    void push(const SCanFrame& frame) {
        SReceivedFrame received;
        received.frame = frame;
        received.timestamp = clock_.now();
        ASSERT_TRUE(rxQueue_.tryPush(received));
    }

    // Requests the brake unit's self-test and returns the final status byte, or -1 if none within 1 s.
    int selfTest() {
        SCanFrame request{};
        request.id = CDiagnosticServer::kRequestId;
        request.dlc = 8U;
        request.data = {0x04, 0x31, 0x01, 0x02, 0x02, 0x00, 0x00, 0x00};
        push(request);
        for (int cycle = 0; cycle < 50; ++cycle) {
            const SCanFrame response = runCycle();
            if (response.data[0] == 0x05 && response.data[1] == 0x71) {
                return response.data[5];
            }
        }
        return -1;
    }

    CFakeClock clock_;
    CFakeCanBus centralBus_{clock_};
    CFakeCanBus unitBus_{clock_};
    CInterfaceStatus interfaceStatus_;
    TCanRxQueue rxQueue_;
    CCanRxDispatcher dispatcher_{rxQueue_};
    CStatusEntry<SBrakeUnitStatus> brakeUnit_;
    CStatusEntry<SUnitFaults> brakeFaults_;
    cvc::shared_buffer::TClearFaultsRequests clearRequests_;
    CBrakesManager brakes_{clock_, dispatcher_, brakeUnit_.writer(), brakeFaults_.writer(), clearRequests_.reader()};
    const bool severitiesSet_ = brakes_.setFaultSeverities(
        cvc::test::unitSeverities(cvc::faults::EFaultSeverity::kCritical, cvc::faults::EFaultSeverity::kCritical,
                                  {cvc::faults::EFaultSeverity::kDegraded, cvc::faults::EFaultSeverity::kWarning}));
    CInitiatedBitRunner runner_{clock_, centralBus_, interfaceStatus_};
    CDtcStore store_;
    CDiagnosticServer server_{clock_, dispatcher_, centralBus_, interfaceStatus_, store_, clearRequests_.writer()};
    CSimulatedBrakesUnit unit_{unitBus_};
};

}  // namespace

// SW_DIAG_011 SW_IBIT_001 SW_IBIT_002
TEST_F(CInitiatedBitChainTest, ThePassedSelfTestOfTheUnitWithin1s) {
    for (int cycle = 0; cycle < 15; ++cycle) {
        static_cast<void>(runCycle());  // The power-on self-test passes.
    }
    ASSERT_TRUE(brakeFaults_.reader().value().powerOnBitPassed);

    EXPECT_EQ(selfTest(), CDiagnosticServer::kSelfTestPassed);
}

// SW_DIAG_011 SW_IBIT_002 SW_MGR_011
TEST_F(CInitiatedBitChainTest, AFailedSelfTestIsReportedAndRaisesTheSelfTestFault) {
    for (int cycle = 0; cycle < 15; ++cycle) {
        static_cast<void>(runCycle());
    }
    unit_.setSelfTestFailing(true);

    EXPECT_EQ(selfTest(), CDiagnosticServer::kSelfTestFailed);
    for (int cycle = 0; cycle < 4; ++cycle) {
        static_cast<void>(runCycle());  // 60 ms to confirm.
    }
    EXPECT_TRUE(brakeFaults_.reader().value().selfTestFaultActive);
}

// SW_IBIT_003
TEST_F(CInitiatedBitChainTest, ASilentUnitIsNoResponse) {
    for (int cycle = 0; cycle < 15; ++cycle) {
        static_cast<void>(runCycle());
    }
    unit_.setSending(false);

    EXPECT_EQ(selfTest(), CDiagnosticServer::kSelfTestNoResponse);
}
