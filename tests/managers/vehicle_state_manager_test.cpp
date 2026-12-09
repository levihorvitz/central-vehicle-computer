#include <chrono>
#include <cstddef>
#include <optional>

#include <gtest/gtest.h>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/e2e.hpp"
#include "comm/e2e_receiver.hpp"
#include "comm/interface_status.hpp"
#include "comm/message_codec.hpp"
#include "fakes/fake_can_bus.hpp"
#include "fakes/fake_clock.hpp"
#include "faults/fault_severity.hpp"
#include "managers/vehicle_state_manager.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"
#include "shared_buffer/vehicle_state.hpp"
#include "support/allocation_counter.hpp"

using namespace std::chrono_literals;
using cvc::comm::CE2eReceiver;
using cvc::comm::CInterfaceStatus;
using cvc::comm::EBusMode;
using cvc::comm::EE2eResult;
using cvc::comm::EInterfaceStatus;
using cvc::comm::EOpenResult;
using cvc::comm::SCanFrame;
using cvc::comm::SVehicleState;
using cvc::faults::EFaultSeverity;
using cvc::managers::CVehicleStateManager;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::CStatusWriter;
using cvc::shared_buffer::EVehicleState;
using cvc::shared_buffer::SUnitFaults;
using cvc::test::allocationCount;
using cvc::test::CFakeCanBus;
using cvc::test::CFakeClock;

namespace {

SUnitFaults faultsWith(std::optional<EFaultSeverity> highest) {
    SUnitFaults faults;
    faults.powerOnBitPassed = true;
    faults.activeFaults = highest.has_value() ? 1U : 0U;
    faults.highestSeverity = highest;
    return faults;
}

class CVehicleStateManagerTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(bus_.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
        ASSERT_TRUE(manager_.addUnit(engine_.reader()));
        ASSERT_TRUE(manager_.addUnit(brakes_.reader()));
        ASSERT_TRUE(manager_.init());
    }

    // Runs one cycle and takes the VEHICLE_STATE it sent; fails the test if there is none.
    EVehicleState runCycle() {
        manager_.step();
        SCanFrame frame;
        EXPECT_TRUE(bus_.takeTransmitted(frame));
        EXPECT_EQ(frame.id, SVehicleState::kId);
        EXPECT_EQ(frame.dlc, 8U);
        EXPECT_NE(unitReceiver_.check(frame.data), EE2eResult::kCorrupted);
        SVehicleState message;
        cvc::comm::decode(frame.data, message);
        EXPECT_EQ(static_cast<int>(message.vehicleState), static_cast<int>(state_.reader().value()));
        return state_.reader().value();
    }

    void endStartup() { clock_.advance(1080ms); }

    CFakeClock clock_;
    CFakeCanBus bus_{clock_};
    CInterfaceStatus interfaceStatus_;
    CStatusEntry<SUnitFaults> engine_;
    CStatusWriter<SUnitFaults> engineWriter_ = engine_.writer();
    CStatusEntry<SUnitFaults> brakes_;
    CStatusWriter<SUnitFaults> brakesWriter_ = brakes_.writer();
    CStatusEntry<EVehicleState> state_;
    CVehicleStateManager manager_{clock_, state_.writer(), bus_, interfaceStatus_};
    CE2eReceiver unitReceiver_{SVehicleState::kId};
};

}  // namespace

// SW_VSM_002
TEST_F(CVehicleStateManagerTest, StartingDuringTheStartupTime) {
    EXPECT_EQ(runCycle(), EVehicleState::kStarting);

    clock_.advance(1079ms);
    EXPECT_EQ(runCycle(), EVehicleState::kStarting);
}

// SW_VSM_001 SW_VSM_002
TEST_F(CVehicleStateManagerTest, NormalAfterTheStartupTimeWithoutFaults) {
    endStartup();

    EXPECT_EQ(runCycle(), EVehicleState::kNormal);
}

// SW_VSM_001
TEST_F(CVehicleStateManagerTest, InfoAndWarningFaultsKeepNormal) {
    endStartup();
    engineWriter_.publish(faultsWith(EFaultSeverity::kInfo));
    brakesWriter_.publish(faultsWith(EFaultSeverity::kWarning));

    EXPECT_EQ(runCycle(), EVehicleState::kNormal);
}

// SW_VSM_001
TEST_F(CVehicleStateManagerTest, LimitedInTheCycleADegradedFaultIsActive) {
    endStartup();
    ASSERT_EQ(runCycle(), EVehicleState::kNormal);

    brakesWriter_.publish(faultsWith(EFaultSeverity::kDegraded));

    EXPECT_EQ(runCycle(), EVehicleState::kLimited);
}

// SW_VSM_001
TEST_F(CVehicleStateManagerTest, SafeInTheCycleACriticalFaultIsActive) {
    endStartup();
    engineWriter_.publish(faultsWith(EFaultSeverity::kCritical));
    brakesWriter_.publish(faultsWith(EFaultSeverity::kDegraded));

    EXPECT_EQ(runCycle(), EVehicleState::kSafe);
}

// SW_VSM_001 SW_VSM_002
TEST_F(CVehicleStateManagerTest, FaultsDecideTheStateDuringTheStartupTime) {
    brakesWriter_.publish(faultsWith(EFaultSeverity::kDegraded));
    EXPECT_EQ(runCycle(), EVehicleState::kLimited);

    engineWriter_.publish(faultsWith(EFaultSeverity::kCritical));
    EXPECT_EQ(runCycle(), EVehicleState::kSafe);
}

// SW_VSM_001
TEST_F(CVehicleStateManagerTest, BackToNormalWhenNoDegradedFaultIsActive) {
    endStartup();
    brakesWriter_.publish(faultsWith(EFaultSeverity::kDegraded));
    ASSERT_EQ(runCycle(), EVehicleState::kLimited);

    brakesWriter_.publish(faultsWith(std::nullopt));

    EXPECT_EQ(runCycle(), EVehicleState::kNormal);
}

// SW_VSM_001
TEST_F(CVehicleStateManagerTest, StaysSafeWhileTheCriticalFaultIsActive) {
    endStartup();
    engineWriter_.publish(faultsWith(EFaultSeverity::kCritical));
    ASSERT_EQ(runCycle(), EVehicleState::kSafe);

    brakesWriter_.publish(faultsWith(std::nullopt));
    clock_.advance(10s);

    EXPECT_EQ(runCycle(), EVehicleState::kSafe);
}

// SW_VSM_003
TEST_F(CVehicleStateManagerTest, PublishesInEveryCycle) {
    static_cast<void>(runCycle());
    static_cast<void>(runCycle());

    EXPECT_EQ(state_.reader().publishCount(), 2U);
}

// SW_VSM_004
TEST_F(CVehicleStateManagerTest, SendsOneProtectedFramePerCycle) {
    for (int cycle = 0; cycle < 20; ++cycle) {
        manager_.step();
        SCanFrame frame;
        ASSERT_TRUE(bus_.takeTransmitted(frame)) << "cycle " << cycle;
        EXPECT_EQ(unitReceiver_.check(frame.data), EE2eResult::kOk) << "cycle " << cycle;
    }
    EXPECT_EQ(manager_.failedSends(), 0U);
}

// SW_VSM_004
TEST_F(CVehicleStateManagerTest, CountsAFailedSend) {
    bus_.close();

    manager_.step();

    EXPECT_EQ(manager_.failedSends(), 1U);
    EXPECT_EQ(interfaceStatus_.get(), EInterfaceStatus::kAvailable);
}

// SW_VSM_004
TEST_F(CVehicleStateManagerTest, MarksTheInterfaceLostWhenTheBusReportsIt) {
    bus_.loseInterface();

    manager_.step();

    EXPECT_EQ(manager_.failedSends(), 1U);
    EXPECT_EQ(interfaceStatus_.get(), EInterfaceStatus::kLost);
}

// SW_VSM_006
TEST_F(CVehicleStateManagerTest, AcceptsAtMostEightUnits) {
    CStatusEntry<SUnitFaults> more;
    for (std::size_t unit = 2U; unit < CVehicleStateManager::kMaxUnits; ++unit) {
        EXPECT_TRUE(manager_.addUnit(more.reader())) << "unit " << unit;
    }

    EXPECT_FALSE(manager_.addUnit(more.reader()));
}

// SW_VSM_006
TEST_F(CVehicleStateManagerTest, RefusesUnitsAfterTheFirstCycle) {
    manager_.step();
    CStatusEntry<SUnitFaults> late;

    EXPECT_FALSE(manager_.addUnit(late.reader()));
}

// SW_VSM_002
TEST_F(CVehicleStateManagerTest, InitAgainRestartsTheStartupTime) {
    endStartup();
    ASSERT_EQ(runCycle(), EVehicleState::kNormal);

    ASSERT_TRUE(manager_.init());
    unitReceiver_ = CE2eReceiver(SVehicleState::kId);  // The E2E counter starts again.

    EXPECT_EQ(runCycle(), EVehicleState::kStarting);
}

// SW_VSM_005
TEST_F(CVehicleStateManagerTest, DoesNotAllocateWhileRunningACycle) {
    engineWriter_.publish(faultsWith(EFaultSeverity::kDegraded));

    const std::size_t before = allocationCount();
    manager_.step();
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
    EXPECT_EQ(state_.reader().value(), EVehicleState::kLimited);
}

// SW_VSM_002
TEST_F(CVehicleStateManagerTest, LeavesStartingWhenEveryUnitPassedItsPowerOnBit) {
    engineWriter_.publish(faultsWith(std::nullopt));
    EXPECT_EQ(runCycle(), EVehicleState::kStarting);  // The brakes have not passed yet.

    brakesWriter_.publish(faultsWith(std::nullopt));

    EXPECT_EQ(runCycle(), EVehicleState::kNormal);
}
