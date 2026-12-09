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
#include "fakes/fake_can_bus.hpp"
#include "fakes/fake_clock.hpp"
#include "shared_buffer/status_entry.hpp"
#include "simulation/simulated_obd_ecu.hpp"
#include "support/allocation_counter.hpp"
#include "vehicle/gear_estimator.hpp"
#include "vehicle/obd_poller.hpp"
#include "vehicle/vehicle_values.hpp"

using namespace std::chrono_literals;
using cvc::comm::CCanRxDispatcher;
using cvc::comm::EBusMode;
using cvc::comm::EOpenResult;
using cvc::comm::SCanFrame;
using cvc::comm::SReceivedFrame;
using cvc::comm::TCanRxQueue;
using cvc::shared_buffer::CStatusEntry;
using cvc::simulation::CSimulatedObdEcu;
using cvc::test::CFakeCanBus;
using cvc::test::CFakeClock;
using cvc::vehicle::CObdPoller;
using cvc::vehicle::SVehicleValues;

namespace {

class CObdPollerTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(bus_.open(CFakeCanBus::kInterfaceName, EBusMode::kRealVehicle), EOpenResult::kOpened);
        ASSERT_TRUE(poller_.init());
    }

    void runCycle() {
        clock_.advance(20ms);
        dispatcher_.step();
        poller_.step();
    }

    // The request the poller sent in the last cycle; fails the test if there is not exactly one.
    SCanFrame takeRequest() {
        SCanFrame frame{};
        EXPECT_TRUE(bus_.takeTransmitted(frame));
        SCanFrame extra;
        EXPECT_FALSE(bus_.takeTransmitted(extra));
        return frame;
    }

    void answer(cvc::comm::TMessageId id, std::initializer_list<std::uint8_t> bytes) {
        SReceivedFrame received;
        received.frame.id = id;
        received.frame.dlc = 8U;
        std::size_t i = 0U;
        for (const std::uint8_t byte : bytes) {
            received.frame.data[i++] = byte;
        }
        received.timestamp = clock_.now();
        ASSERT_TRUE(rxQueue_.tryPush(received));
    }

    CFakeClock clock_;
    CFakeCanBus bus_{clock_};
    TCanRxQueue rxQueue_;
    CCanRxDispatcher dispatcher_{rxQueue_};
    CStatusEntry<SVehicleValues> values_;
    CObdPoller poller_{clock_, dispatcher_, bus_, values_.writer()};
};

}  // namespace

// SW_OBD_001
TEST_F(CObdPollerTest, RequestsTheFourPidsInTurnOnTheFunctionalAddress) {
    std::vector<std::uint8_t> pids;
    for (int i = 0; i < 4; ++i) {
        runCycle();
        const SCanFrame request = takeRequest();
        EXPECT_EQ(request.id, 0x7DFU);
        EXPECT_EQ(request.data[0], 0x02);
        EXPECT_EQ(request.data[1], 0x01);
        pids.push_back(request.data[2]);
        answer(0x7E8U, {0x03, 0x7F, 0x01, 0x12});  // Ends the request; the next one follows.
    }
    EXPECT_EQ(pids, (std::vector<std::uint8_t>{0x0D, 0x0C, 0x05, 0x42}));
}

// SW_OBD_001
TEST_F(CObdPollerTest, OneRequestAtATime) {
    runCycle();
    static_cast<void>(takeRequest());

    runCycle();

    SCanFrame frame;
    EXPECT_FALSE(bus_.takeTransmitted(frame));  // Still waiting for the answer.
}

// SW_OBD_004 SW_OBD_005
TEST_F(CObdPollerTest, PublishesTheValueOfTheAnswer) {
    runCycle();
    static_cast<void>(takeRequest());  // 0D, the speed.
    answer(0x7E8U, {0x03, 0x41, 0x0D, 0x58});

    runCycle();

    ASSERT_TRUE(values_.reader().value().vehicleSpeedKmh.has_value());
    EXPECT_FLOAT_EQ(*values_.reader().value().vehicleSpeedKmh, 88.0F);
    EXPECT_FALSE(values_.reader().value().engineSpeedRpm.has_value());
}

// SW_OBD_004
TEST_F(CObdPollerTest, TakesTheFirstAnswerFromAnyEngineControlUnit) {
    runCycle();
    static_cast<void>(takeRequest());
    answer(0x7E9U, {0x03, 0x41, 0x0D, 0x32});
    answer(0x7E8U, {0x03, 0x41, 0x0D, 0x58});  // A second answer to the same request.

    runCycle();

    EXPECT_FLOAT_EQ(values_.reader().value().vehicleSpeedKmh.value_or(0.0F), 88.0F);  // 0x7E8 is taken first.
}

// SW_OBD_004
TEST_F(CObdPollerTest, IgnoresAnAnswerForAnotherPid) {
    runCycle();
    static_cast<void>(takeRequest());  // 0D.
    answer(0x7E8U, {0x04, 0x41, 0x0C, 0x1A, 0xF8});

    runCycle();

    EXPECT_FALSE(values_.reader().value().engineSpeedRpm.has_value());
    EXPECT_FALSE(values_.reader().value().vehicleSpeedKmh.has_value());
}

// SW_OBD_004
TEST_F(CObdPollerTest, ANegativeAnswerEndsTheRequest) {
    runCycle();
    static_cast<void>(takeRequest());
    answer(0x7E8U, {0x03, 0x7F, 0x01, 0x12});

    runCycle();

    EXPECT_EQ(poller_.negativeResponses(), 1U);
    EXPECT_EQ(takeRequest().data[2], 0x0C);  // The next PID at once.
}

// SW_OBD_003
TEST_F(CObdPollerTest, GivesUpOnAnAnswerAfter100ms) {
    runCycle();
    static_cast<void>(takeRequest());
    for (int i = 0; i < 4; ++i) {
        runCycle();  // 80 ms.
    }
    SCanFrame frame;
    EXPECT_FALSE(bus_.takeTransmitted(frame));

    runCycle();  // 100 ms.

    EXPECT_EQ(poller_.timeouts(), 1U);
    EXPECT_EQ(takeRequest().data[2], 0x0C);
}

// SW_OBD_005
TEST_F(CObdPollerTest, AValueNotReadAgainFor1sIsUnknown) {
    runCycle();
    static_cast<void>(takeRequest());
    answer(0x7E8U, {0x03, 0x41, 0x0D, 0x58});
    runCycle();
    ASSERT_TRUE(values_.reader().value().vehicleSpeedKmh.has_value());

    for (int i = 0; i < 48; ++i) {
        runCycle();  // No more answers; 980 ms after the answer was read.
    }
    EXPECT_TRUE(values_.reader().value().vehicleSpeedKmh.has_value());

    runCycle();
    EXPECT_FALSE(values_.reader().value().vehicleSpeedKmh.has_value());
}

// SW_OBD_002
TEST_F(CObdPollerTest, SendsNoMoreThan20RequestsPerSecondWhenEveryAnswerIsImmediate) {
    std::vector<cvc::core::TTimePoint> sent;
    for (int cycle = 0; cycle < 500; ++cycle) {  // 10 s.
        runCycle();
        SCanFrame request;
        if (bus_.takeTransmitted(request)) {
            sent.push_back(clock_.now());
            answer(0x7E8U, {0x03, 0x7F, 0x01, 0x12});  // Answered within the cycle.
        }
    }

    for (std::size_t i = 20U; i < sent.size(); ++i) {
        EXPECT_GE(sent[i] - sent[i - 20U], 1s) << i;
    }
    EXPECT_GE(sent.size(), 195U);
}

// SW_OBD_006
TEST_F(CObdPollerTest, CountsAFailedSend) {
    bus_.close();

    runCycle();

    EXPECT_EQ(poller_.failedSends(), 1U);
    EXPECT_EQ(poller_.requestsSent(), 0U);
}

// SW_OBD_006
TEST_F(CObdPollerTest, DoesNotAllocateWhileRunningACycle) {
    runCycle();
    static_cast<void>(takeRequest());
    answer(0x7E8U, {0x03, 0x41, 0x0D, 0x58});

    const std::size_t before = cvc::test::allocationCount();
    runCycle();
    const std::size_t after = cvc::test::allocationCount();

    EXPECT_EQ(after - before, 0U);
}

// SW_OBD_001 SW_OBD_004 SW_OBD_005
TEST(CObdPollerChainTest, ReadsTheFourValuesFromTheSimulatedEcu) {
    CFakeClock clock;
    CFakeCanBus loggerBus{clock};
    CFakeCanBus ecuBus{clock};
    ASSERT_EQ(loggerBus.open(CFakeCanBus::kInterfaceName, EBusMode::kRealVehicle), EOpenResult::kOpened);
    ASSERT_EQ(ecuBus.open(CFakeCanBus::kInterfaceName, EBusMode::kSimulation), EOpenResult::kOpened);
    TCanRxQueue rxQueue;
    CCanRxDispatcher dispatcher{rxQueue};
    CStatusEntry<SVehicleValues> values;
    CObdPoller poller{clock, dispatcher, loggerBus, values.writer()};
    ASSERT_TRUE(poller.init());
    const cvc::vehicle::SGearRatios ratios{{130.0F, 70.0F, 47.0F, 36.0F, 29.0F, 0.0F}, 5U};
    CSimulatedObdEcu ecu{ecuBus, ratios};
    ecu.setSpeedKmh(50.0F);
    ecu.setGear(3U);

    for (int cycle = 0; cycle < 25; ++cycle) {  // 0.5 s.
        clock.advance(20ms);
        SCanFrame frame;
        while (loggerBus.takeTransmitted(frame)) {
            ecuBus.deliver(frame);
        }
        ecu.step();
        while (ecuBus.takeTransmitted(frame)) {
            SReceivedFrame received;
            received.frame = frame;
            received.timestamp = clock.now();
            ASSERT_TRUE(rxQueue.tryPush(received));
        }
        dispatcher.step();
        poller.step();
    }

    EXPECT_FLOAT_EQ(values.reader().value().vehicleSpeedKmh.value_or(0.0F), 50.0F);
    EXPECT_FLOAT_EQ(values.reader().value().engineSpeedRpm.value_or(0.0F), 50.0F * 47.0F);
    ASSERT_TRUE(values.reader().value().coolantTempDegC.has_value());
    EXPECT_NEAR(values.reader().value().moduleVoltageV.value_or(0.0F), 14.2F, 0.001F);
    EXPECT_EQ(poller.timeouts(), 0U);
}
