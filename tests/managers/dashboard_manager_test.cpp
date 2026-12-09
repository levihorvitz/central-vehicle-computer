#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/e2e.hpp"
#include "comm/e2e_receiver.hpp"
#include "comm/interface_status.hpp"
#include "comm/message_codec.hpp"
#include "diagnostics/dtc.hpp"
#include "diagnostics/unit_dtcs.hpp"
#include "fakes/fake_can_bus.hpp"
#include "fakes/fake_clock.hpp"
#include "faults/fault_severity.hpp"
#include "managers/dashboard_manager.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"
#include "support/allocation_counter.hpp"

using cvc::comm::CE2eReceiver;
using cvc::comm::CInterfaceStatus;
using cvc::comm::EBusMode;
using cvc::comm::EE2eResult;
using cvc::comm::EInterfaceStatus;
using cvc::comm::EOpenResult;
using cvc::comm::SCanFrame;
using cvc::comm::SDashboardStatus;
using cvc::diagnostics::makeDtc;
using cvc::diagnostics::SUnitDtcs;
using cvc::diagnostics::TDtcCode;
using cvc::faults::EFaultSeverity;
using cvc::managers::CDashboardManager;
using cvc::shared_buffer::addActiveSeverity;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::CStatusWriter;
using cvc::shared_buffer::SUnitFaults;
using cvc::test::allocationCount;
using cvc::test::CFakeCanBus;
using cvc::test::CFakeClock;

namespace {

const TDtcCode kEngineSilent = makeDtc('U', 0x0100);
const TDtcCode kEngineBit = makeDtc('P', 0x1001);
const TDtcCode kCoolant = makeDtc('P', 0x0217);
const TDtcCode kEngineFault = makeDtc('P', 0x1002);
const TDtcCode kAbs = makeDtc('C', 0x1001);

SUnitDtcs engineDtcs() {
    SUnitDtcs dtcs;
    dtcs.silence = kEngineSilent;
    dtcs.selfTest = kEngineBit;
    dtcs.faults[0] = kEngineFault;
    dtcs.faults[1] = kCoolant;
    return dtcs;  // Fault 2 has no DTC.
}

SUnitDtcs brakesDtcs() {
    SUnitDtcs dtcs;
    dtcs.faults[0] = kAbs;
    return dtcs;
}

// Faults with the given bits active, each of the given severity.
SUnitFaults faultsWith(std::uint32_t bits, EFaultSeverity severity) {
    SUnitFaults faults;
    faults.powerOnBitPassed = true;
    faults.activeFaults = bits;
    if (bits != 0U) {
        addActiveSeverity(faults, severity);
    }
    return faults;
}

class CDashboardManagerTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(bus_.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
        ASSERT_TRUE(manager_.addUnit(engine_.reader(), engineDtcs()));
        ASSERT_TRUE(manager_.addUnit(brakes_.reader(), brakesDtcs()));
        ASSERT_TRUE(manager_.init());
        engineWriter_.publish(SUnitFaults{});
        brakesWriter_.publish(SUnitFaults{});
    }

    // Runs one cycle and takes the DASHBOARD_STATUS it sent; fails the test if there is none.
    SDashboardStatus runCycle() {
        manager_.step();
        SCanFrame frame;
        EXPECT_TRUE(bus_.takeTransmitted(frame));
        EXPECT_EQ(frame.id, SDashboardStatus::kId);
        EXPECT_EQ(frame.dlc, 8U);
        EXPECT_EQ(dashboardReceiver_.check(frame.data), EE2eResult::kOk);
        SDashboardStatus message;
        cvc::comm::decode(frame.data, message);
        return message;
    }

    // The DTCs of count cycles, in the order they are sent.
    std::vector<TDtcCode> sentDtcs(std::size_t count) {
        std::vector<TDtcCode> dtcs;
        for (std::size_t i = 0U; i < count; ++i) {
            const SDashboardStatus message = runCycle();
            EXPECT_EQ(static_cast<std::size_t>(message.faultIndex), i % static_cast<std::size_t>(*message.faultCount));
            dtcs.push_back(static_cast<TDtcCode>(message.faultDtc));
        }
        return dtcs;
    }

    CFakeClock clock_;
    CFakeCanBus bus_{clock_};
    CInterfaceStatus interfaceStatus_;
    CStatusEntry<SUnitFaults> engine_;
    CStatusWriter<SUnitFaults> engineWriter_ = engine_.writer();
    CStatusEntry<SUnitFaults> brakes_;
    CStatusWriter<SUnitFaults> brakesWriter_ = brakes_.writer();
    CDashboardManager manager_{bus_, interfaceStatus_};
    CE2eReceiver dashboardReceiver_{SDashboardStatus::kId};
};

}  // namespace

// SW_DSH_001 SW_DSH_003
TEST_F(CDashboardManagerTest, NoLampAndAnEmptyListWithoutFaults) {
    const SDashboardStatus message = runCycle();

    EXPECT_FALSE(message.amberLamp);
    EXPECT_FALSE(message.redLamp);
    EXPECT_FALSE(message.alert);
    EXPECT_EQ(message.faultCount, 0.0F);
    EXPECT_EQ(message.faultIndex, 0.0F);
    EXPECT_EQ(message.faultDtc, 0.0F);
}

// SW_DSH_001
TEST_F(CDashboardManagerTest, AmberForAWarningFault) {
    brakesWriter_.publish(faultsWith(0b1U, EFaultSeverity::kWarning));

    const SDashboardStatus message = runCycle();

    EXPECT_TRUE(message.amberLamp);
    EXPECT_FALSE(message.redLamp);
    EXPECT_FALSE(message.alert);
}

// SW_DSH_001
TEST_F(CDashboardManagerTest, AmberForADegradedFaultInTheCycleItIsPublished) {
    ASSERT_FALSE(runCycle().amberLamp);

    engineWriter_.publish(faultsWith(0b10U, EFaultSeverity::kDegraded));

    EXPECT_TRUE(runCycle().amberLamp);
}

// SW_DSH_001
TEST_F(CDashboardManagerTest, RedAndAlertForACriticalFault) {
    engineWriter_.publish(faultsWith(0b1U, EFaultSeverity::kCritical));

    const SDashboardStatus message = runCycle();

    EXPECT_FALSE(message.amberLamp);
    EXPECT_TRUE(message.redLamp);
    EXPECT_TRUE(message.alert);
}

// SW_DSH_001
TEST_F(CDashboardManagerTest, BothLampsWhenAWarningAndACriticalFaultAreActive) {
    engineWriter_.publish(faultsWith(0b1U, EFaultSeverity::kCritical));
    brakesWriter_.publish(faultsWith(0b1U, EFaultSeverity::kWarning));

    const SDashboardStatus message = runCycle();

    EXPECT_TRUE(message.amberLamp);
    EXPECT_TRUE(message.redLamp);
}

// SW_DSH_001
TEST_F(CDashboardManagerTest, AnInfoFaultLightsNoLamp) {
    brakesWriter_.publish(faultsWith(0b1U, EFaultSeverity::kInfo));

    const SDashboardStatus message = runCycle();

    EXPECT_FALSE(message.amberLamp);
    EXPECT_FALSE(message.redLamp);
    EXPECT_EQ(message.faultCount, 1.0F);  // Still in the list.
}

// SW_DSH_001
TEST_F(CDashboardManagerTest, LampsGoOutWhenTheFaultsClear) {
    engineWriter_.publish(faultsWith(0b1U, EFaultSeverity::kCritical));
    ASSERT_TRUE(runCycle().redLamp);

    engineWriter_.publish(SUnitFaults{});

    const SDashboardStatus message = runCycle();
    EXPECT_FALSE(message.redLamp);
    EXPECT_FALSE(message.alert);
}

// SW_DSH_003
TEST_F(CDashboardManagerTest, SendsTheActiveFaultListOneEntryPerCycleInTurn) {
    SUnitFaults engine = faultsWith(0b110U, EFaultSeverity::kDegraded);  // Fault 2 has no DTC.
    engine.silenceFaultActive = true;
    engine.selfTestFaultActive = true;
    engineWriter_.publish(engine);
    brakesWriter_.publish(faultsWith(0b1U, EFaultSeverity::kCritical));

    const std::vector<TDtcCode> sent = sentDtcs(8U);

    const std::vector<TDtcCode> expected{kEngineSilent, kEngineBit, kCoolant, kAbs,
                                         kEngineSilent, kEngineBit, kCoolant, kAbs};
    EXPECT_EQ(sent, expected);
}

// SW_DSH_003
TEST_F(CDashboardManagerTest, StartsTheListAgainWhenItShrinks) {
    engineWriter_.publish(faultsWith(0b11U, EFaultSeverity::kDegraded));
    brakesWriter_.publish(faultsWith(0b1U, EFaultSeverity::kWarning));
    static_cast<void>(sentDtcs(2U));  // The next entry to send is index 2.

    brakesWriter_.publish(SUnitFaults{});

    const SDashboardStatus message = runCycle();
    EXPECT_EQ(message.faultCount, 2.0F);
    EXPECT_EQ(message.faultIndex, 0.0F);
    EXPECT_EQ(static_cast<TDtcCode>(message.faultDtc), kEngineFault);
}

// SW_DSH_003
TEST_F(CDashboardManagerTest, SendsAtMost32Entries) {
    std::array<CStatusEntry<SUnitFaults>, 6U> more;
    SUnitDtcs dtcs;
    dtcs.silence = makeDtc('U', 0x0200);
    dtcs.selfTest = makeDtc('U', 0x0201);
    for (std::size_t i = 0U; i < SUnitDtcs::kMaxFaults; ++i) {
        dtcs.faults[i] = makeDtc('U', static_cast<std::uint16_t>(0x0210U + i));
    }
    SUnitFaults all = faultsWith(0xFFU, EFaultSeverity::kWarning);
    all.silenceFaultActive = true;
    all.selfTestFaultActive = true;
    for (CStatusEntry<SUnitFaults>& faults : more) {
        ASSERT_TRUE(manager_.addUnit(faults.reader(), dtcs));
        faults.writer().publish(all);  // 10 DTCs each: 60 in all.
    }

    const SDashboardStatus message = runCycle();

    EXPECT_EQ(message.faultCount, 32.0F);
    EXPECT_EQ(manager_.failedSends(), 0U);
}

// SW_DSH_002
TEST_F(CDashboardManagerTest, SendsOneProtectedFramePerCycle) {
    for (int cycle = 0; cycle < 20; ++cycle) {
        static_cast<void>(runCycle());
    }
    SCanFrame frame;
    EXPECT_FALSE(bus_.takeTransmitted(frame));
    EXPECT_EQ(manager_.failedSends(), 0U);
}

// SW_DSH_004
TEST_F(CDashboardManagerTest, CountsAFailedSend) {
    bus_.close();

    manager_.step();

    EXPECT_EQ(manager_.failedSends(), 1U);
    EXPECT_EQ(interfaceStatus_.get(), EInterfaceStatus::kAvailable);
}

// SW_DSH_004
TEST_F(CDashboardManagerTest, MarksTheInterfaceLostWhenTheBusReportsIt) {
    bus_.loseInterface();

    manager_.step();

    EXPECT_EQ(manager_.failedSends(), 1U);
    EXPECT_EQ(interfaceStatus_.get(), EInterfaceStatus::kLost);
}

// SW_DSH_005
TEST_F(CDashboardManagerTest, AcceptsAtMostEightUnits) {
    CStatusEntry<SUnitFaults> more;
    for (std::size_t unit = 2U; unit < CDashboardManager::kMaxUnits; ++unit) {
        EXPECT_TRUE(manager_.addUnit(more.reader(), SUnitDtcs{})) << "unit " << unit;
    }

    EXPECT_FALSE(manager_.addUnit(more.reader(), SUnitDtcs{}));
}

// SW_DSH_005
TEST_F(CDashboardManagerTest, RefusesUnitsAfterTheFirstCycle) {
    manager_.step();
    CStatusEntry<SUnitFaults> late;

    EXPECT_FALSE(manager_.addUnit(late.reader(), SUnitDtcs{}));
}

// SW_DSH_002 SW_DSH_003
TEST_F(CDashboardManagerTest, InitAgainRestartsTheListAndTheAliveCounter) {
    engineWriter_.publish(faultsWith(0b11U, EFaultSeverity::kDegraded));
    ASSERT_EQ(runCycle().faultIndex, 0.0F);

    ASSERT_TRUE(manager_.init());
    dashboardReceiver_ = CE2eReceiver(SDashboardStatus::kId);  // The E2E counter starts again.

    EXPECT_EQ(runCycle().faultIndex, 0.0F);
}

// SW_DSH_006
TEST_F(CDashboardManagerTest, DoesNotAllocateWhileRunningACycle) {
    engineWriter_.publish(faultsWith(0b11U, EFaultSeverity::kCritical));

    const std::size_t before = allocationCount();
    manager_.step();
    const std::size_t after = allocationCount();

    EXPECT_EQ(after - before, 0U);
}
