#include <chrono>
#include <cstddef>
#include <string>

#include <gtest/gtest.h>

#include "fakes/fake_clock.hpp"
#include "gps/gps_receiver.hpp"
#include "gps/gps_status.hpp"
#include "gps/gps_time.hpp"
#include "platform/serial_port.hpp"
#include "shared_buffer/status_entry.hpp"

using namespace std::chrono_literals;
using cvc::gps::CGpsReceiver;
using cvc::gps::SGpsStatus;
using cvc::gps::STimestamp;
using cvc::shared_buffer::CStatusEntry;
using cvc::test::CFakeClock;

namespace {

constexpr const char* kFix = "$GNRMC,140509.25,A,3247.6100,N,03459.4150,E,0.50,,021226,,,A*5E\r\n";
constexpr std::int64_t kFixUtcMs = 1796220309250;

class CFakeSerialPort final : public cvc::platform::ISerialPort {
public:
    std::string pending;
    bool failed = false;

    long read(char* buffer, std::size_t capacity) noexcept override {
        if (failed) {
            return -1;
        }
        const std::size_t count = pending.size() < capacity ? pending.size() : capacity;
        pending.copy(buffer, count);
        pending.erase(0U, count);
        return static_cast<long>(count);
    }
};

class CFakeWallClock final : public cvc::diagnostics::IWallClock {
public:
    std::int64_t nowUtcMs() const noexcept override { return 1000; }
};

class CGpsReceiverTest : public ::testing::Test {
protected:
    CFakeClock clock_;
    CFakeSerialPort port_;
    CStatusEntry<SGpsStatus> status_;
    CGpsReceiver receiver_{clock_, &port_, status_.writer()};
};

}  // namespace

// SW_GPS_003
TEST_F(CGpsReceiverTest, PublishesTheLatestFix) {
    port_.pending = kFix;

    receiver_.step();

    ASSERT_TRUE(status_.reader().value().fix.has_value());
    EXPECT_EQ(status_.reader().value().fix->utcMs, kFixUtcMs);
    EXPECT_EQ(status_.reader().value().receivedAt, clock_.now());
    EXPECT_EQ(receiver_.validFixes(), 1U);
}

// SW_GPS_001
TEST_F(CGpsReceiverTest, TakesASentenceSplitAcrossReads) {
    const std::string fix = kFix;
    port_.pending = fix.substr(0U, 20U);
    receiver_.step();
    EXPECT_FALSE(status_.reader().value().fix.has_value());

    port_.pending = fix.substr(20U);
    receiver_.step();

    EXPECT_TRUE(status_.reader().value().fix.has_value());
}

// SW_GPS_001
TEST_F(CGpsReceiverTest, CountsABadChecksum) {
    port_.pending = "$GNRMC,140509.25,A,3247.6100,N,03459.4150,E,0.50,,021226,,,A*00\r\n";

    receiver_.step();

    EXPECT_FALSE(status_.reader().value().fix.has_value());
    EXPECT_EQ(receiver_.badSentences(), 1U);
}

// SW_GPS_003
TEST_F(CGpsReceiverTest, NoFixAfterTwoSecondsWithout) {
    port_.pending = kFix;
    receiver_.step();

    clock_.advance(1999ms);
    receiver_.step();
    EXPECT_TRUE(status_.reader().value().fix.has_value());

    clock_.advance(1ms);
    receiver_.step();
    EXPECT_FALSE(status_.reader().value().fix.has_value());
}

// SW_GPS_003
TEST_F(CGpsReceiverTest, AVoidFixKeepsNoFix) {
    port_.pending = "$GPRMC,140509.00,V,,,,,,,021226,,,N*71\r\n";

    receiver_.step();

    EXPECT_FALSE(status_.reader().value().fix.has_value());
}

// SW_GPS_004
TEST_F(CGpsReceiverTest, StopsReadingAFailedPort) {
    port_.failed = true;

    receiver_.step();

    EXPECT_TRUE(receiver_.portFailed());
    EXPECT_TRUE(status_.reader().hasValue());
    EXPECT_FALSE(status_.reader().value().fix.has_value());
}

// SW_GPS_004
TEST(CGpsReceiverWithoutPortTest, PublishesNoFix) {
    CFakeClock clock;
    CStatusEntry<SGpsStatus> status;
    CGpsReceiver receiver(clock, nullptr, status.writer());

    receiver.step();

    EXPECT_TRUE(status.reader().hasValue());
    EXPECT_FALSE(status.reader().value().fix.has_value());
}

// SW_GPS_005
TEST_F(CGpsReceiverTest, TimestampsFromGpsTimeWhileThereIsAFix) {
    port_.pending = kFix;
    receiver_.step();
    clock_.advance(340ms);

    const STimestamp timestamp = cvc::gps::timestampNow(status_.reader().value(), clock_.now(), CFakeWallClock{});

    EXPECT_TRUE(timestamp.synchronised);
    EXPECT_EQ(timestamp.utcMs, kFixUtcMs + 340);
}

// SW_GPS_005
TEST_F(CGpsReceiverTest, TimestampsFromTheSystemClockWithoutAFix) {
    receiver_.step();

    const STimestamp timestamp = cvc::gps::timestampNow(status_.reader().value(), clock_.now(), CFakeWallClock{});

    EXPECT_FALSE(timestamp.synchronised);
    EXPECT_EQ(timestamp.utcMs, 1000);
}
