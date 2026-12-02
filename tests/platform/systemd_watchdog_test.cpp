#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

#include <gtest/gtest.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "fakes/fake_clock.hpp"
#include "platform/systemd_watchdog.hpp"

using namespace std::chrono_literals;
using cvc::platform::CSystemdWatchdog;
using cvc::test::CFakeClock;

namespace {

// Plays systemd: a datagram socket in the abstract namespace that collects what the service sends.
class CNotifySocket final {
public:
    explicit CNotifySocket(const std::string& name) : name_("@" + name) {
        fd_ = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK, 0);
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        name.copy(&address.sun_path[1], name.size());  // sun_path[0] stays 0: abstract.
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): bind() takes the generic sockaddr type.
        bound_ = ::bind(fd_, reinterpret_cast<const sockaddr*>(&address),
                        static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + 1U + name.size())) == 0;
    }

    CNotifySocket(const CNotifySocket&) = delete;
    CNotifySocket& operator=(const CNotifySocket&) = delete;
    CNotifySocket(CNotifySocket&&) = delete;
    CNotifySocket& operator=(CNotifySocket&&) = delete;
    ~CNotifySocket() { ::close(fd_); }

    [[nodiscard]]
    bool bound() const {
        return bound_;
    }

    [[nodiscard]]
    const std::string& name() const {
        return name_;
    }

    // The next message, or "" if none is waiting.
    std::string receive() const {
        std::array<char, 64> buffer{};
        const ssize_t received = ::recv(fd_, buffer.data(), buffer.size(), 0);
        return received > 0 ? std::string(buffer.data(), static_cast<std::size_t>(received)) : std::string();
    }

private:
    std::string name_;
    int fd_ = -1;
    bool bound_ = false;
};

std::string uniqueName() {
    return "cvc_watchdog_test_" + std::to_string(::getpid());
}

}  // namespace

// SW_WDG_001
TEST(CSystemdWatchdogTest, SendsAKeepAliveAtMostEveryHalfInterval) {
    CNotifySocket systemd(uniqueName());
    ASSERT_TRUE(systemd.bound());
    CFakeClock clock;
    CSystemdWatchdog watchdog(clock, systemd.name().c_str(), 10000000U);  // WatchdogSec=10.
    ASSERT_TRUE(watchdog.enabled());

    watchdog.onAlive();
    EXPECT_EQ(systemd.receive(), "WATCHDOG=1");
    clock.advance(4980ms);
    watchdog.onAlive();
    EXPECT_EQ(systemd.receive(), "");

    clock.advance(20ms);  // 5 s, half of 10 s.
    watchdog.onAlive();

    EXPECT_EQ(systemd.receive(), "WATCHDOG=1");
    EXPECT_EQ(watchdog.keepAlivesSent(), 2U);
}

// SW_WDG_001
TEST(CSystemdWatchdogTest, NoCompletedCycleNoKeepAlive) {
    CNotifySocket systemd(uniqueName() + "_b");
    ASSERT_TRUE(systemd.bound());
    CFakeClock clock;
    CSystemdWatchdog watchdog(clock, systemd.name().c_str(), 10000000U);
    watchdog.onAlive();
    static_cast<void>(systemd.receive());

    clock.advance(60s);  // The cycle hangs: onAlive() is not called.

    EXPECT_EQ(systemd.receive(), "");
}

// SW_WDG_002
TEST(CSystemdWatchdogTest, TellsSystemdItIsReadyAndStopping) {
    CNotifySocket systemd(uniqueName() + "_c");
    ASSERT_TRUE(systemd.bound());
    CFakeClock clock;
    CSystemdWatchdog watchdog(clock, systemd.name().c_str(), 10000000U);

    watchdog.notifyReady();
    watchdog.notifyStopping();

    EXPECT_EQ(systemd.receive(), "READY=1");
    EXPECT_EQ(systemd.receive(), "STOPPING=1");
}

// SW_WDG_001
TEST(CSystemdWatchdogTest, DoesNothingWithoutSystemd) {
    CFakeClock clock;
    CSystemdWatchdog withoutSocket(clock, nullptr, 10000000U);
    CSystemdWatchdog withoutWatchdog(clock, "@cvc_none", 0U);

    withoutSocket.onAlive();
    withoutWatchdog.onAlive();
    withoutSocket.notifyReady();

    EXPECT_FALSE(withoutSocket.enabled());
    EXPECT_FALSE(withoutWatchdog.enabled());
    EXPECT_EQ(withoutSocket.keepAlivesSent(), 0U);
    EXPECT_EQ(withoutWatchdog.keepAlivesSent(), 0U);
}
