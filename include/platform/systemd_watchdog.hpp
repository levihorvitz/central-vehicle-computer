#pragma once

#include <array>
#include <cstdint>

#include "core/clock.hpp"
#include "core/liveness.hpp"

namespace cvc::platform {

// Feeds the systemd service watchdog from the scheduler's liveness signal (SYS_ROB_001, ADR 0018): after a
// completed cycle it sends WATCHDOG=1 to systemd's notification socket, at most once every half watchdog
// interval, as sd_notify(3) advises. If the cycle stops completing, the keep-alives stop, and systemd kills
// and restarts the service. The protocol is a datagram to the socket named in NOTIFY_SOCKET, so no
// libsystemd is needed. Without NOTIFY_SOCKET (not run by systemd) it does nothing.
class CSystemdWatchdog final : public core::ILivenessListener {
public:
    // notifySocket: the value of NOTIFY_SOCKET, or nullptr; a leading '@' names an abstract socket.
    // watchdogUsec: the value of WATCHDOG_USEC, or 0 when systemd has no watchdog for the service.
    CSystemdWatchdog(core::IClock& clock, const char* notifySocket, std::uint64_t watchdogUsec) noexcept;

    // Reads NOTIFY_SOCKET and WATCHDOG_USEC from the environment (C++17 guarantees the copy is elided).
    [[nodiscard]]
    static CSystemdWatchdog fromEnvironment(core::IClock& clock) noexcept;

    CSystemdWatchdog(const CSystemdWatchdog&) = delete;
    CSystemdWatchdog& operator=(const CSystemdWatchdog&) = delete;
    CSystemdWatchdog(CSystemdWatchdog&&) = delete;
    CSystemdWatchdog& operator=(CSystemdWatchdog&&) = delete;
    ~CSystemdWatchdog() override;

    // Whether systemd is watching: a notification socket and a watchdog interval.
    [[nodiscard]]
    bool enabled() const noexcept;

    // READY=1: start-up is done (Type=notify). [SW_WDG_002]
    void notifyReady() noexcept;

    // STOPPING=1: a clean shutdown has begun.
    void notifyStopping() noexcept;

    // [SW_WDG_001]
    void onAlive() override;

    [[nodiscard]]
    std::uint64_t keepAlivesSent() const noexcept;

private:
    [[nodiscard]]
    bool send(const char* message) noexcept;

    core::IClock& clock_;
    std::array<char, 108> path_{};  // sockaddr_un::sun_path.
    std::size_t pathLength_ = 0U;
    core::TDuration interval_{};  // Half the watchdog interval; zero when there is no watchdog.
    int fd_ = -1;
    bool sentOnce_ = false;
    core::TTimePoint lastSent_{};
    std::uint64_t keepAlivesSent_ = 0U;
};

}  // namespace cvc::platform
