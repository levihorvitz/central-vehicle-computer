#include "platform/systemd_watchdog.hpp"

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <cstring>

namespace cvc::platform {

CSystemdWatchdog::CSystemdWatchdog(core::IClock& clock, const char* notifySocket, std::uint64_t watchdogUsec) noexcept
    : clock_(clock) {
    const std::size_t length = notifySocket != nullptr ? std::strlen(notifySocket) : 0U;
    if (length == 0U || length >= path_.size()) {
        return;
    }
    std::memcpy(path_.data(), notifySocket, length);
    if (path_[0] == '@') {
        path_[0] = '\0';  // Abstract namespace.
    }
    pathLength_ = length;
    interval_ = std::chrono::duration_cast<core::TDuration>(std::chrono::microseconds(watchdogUsec / 2U));
    fd_ = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
}

CSystemdWatchdog CSystemdWatchdog::fromEnvironment(core::IClock& clock) noexcept {
    // NOLINTNEXTLINE(concurrency-mt-unsafe): read once at start-up, before any other thread runs.
    const char* const socket = std::getenv("NOTIFY_SOCKET");
    // NOLINTNEXTLINE(concurrency-mt-unsafe): as above.
    const char* const usec = std::getenv("WATCHDOG_USEC");
    const std::uint64_t watchdogUsec = usec != nullptr ? std::strtoull(usec, nullptr, 10) : 0U;
    return {clock, socket, watchdogUsec};
}

CSystemdWatchdog::~CSystemdWatchdog() {
    if (fd_ >= 0) {
        ::close(fd_);
    }
}

bool CSystemdWatchdog::enabled() const noexcept {
    return fd_ >= 0 && interval_ > core::TDuration::zero();
}

void CSystemdWatchdog::notifyReady() noexcept {
    static_cast<void>(send("READY=1"));
}

void CSystemdWatchdog::notifyStopping() noexcept {
    static_cast<void>(send("STOPPING=1"));
}

void CSystemdWatchdog::onAlive() {
    if (!enabled()) {
        return;
    }
    const core::TTimePoint now = clock_.now();
    if (sentOnce_ && now - lastSent_ < interval_) {
        return;
    }
    if (send("WATCHDOG=1")) {
        sentOnce_ = true;
        lastSent_ = now;
        ++keepAlivesSent_;
    }
}

std::uint64_t CSystemdWatchdog::keepAlivesSent() const noexcept {
    return keepAlivesSent_;
}

bool CSystemdWatchdog::send(const char* message) noexcept {
    if (fd_ < 0) {
        return false;
    }
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    std::memcpy(&address.sun_path[0], path_.data(), pathLength_);
    const auto addressLength = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + pathLength_);
    const std::size_t length = std::strlen(message);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): sendto() takes the generic sockaddr type.
    const auto* const target = reinterpret_cast<const sockaddr*>(&address);
    const ssize_t sent = ::sendto(fd_, message, length, MSG_NOSIGNAL | MSG_DONTWAIT, target, addressLength);
    return sent == static_cast<ssize_t>(length);
}

}  // namespace cvc::platform
