# 0018. Watchdog: the systemd service watchdog, fed by the scheduler's liveness signal

- **Status:** Accepted
- **Date:** 2026-12-02

## Context

In the car nobody can restart the Raspberry Pi's software, so it must restart itself within 30 s if it stops responding (`SYS_ROB_001`). The scheduler already signals liveness after every completed cycle (`ILivenessListener`); how that signal reaches a watchdog was an open decision in the architecture.

## Decision

The drive logger runs as a systemd service with `Type=notify`, `WatchdogSec=10`, `Restart=always` and `RestartSec=2` (`deploy/drive_logger.service`). `CSystemdWatchdog` implements `ILivenessListener`: after a completed cycle it sends `WATCHDOG=1` to the socket in `NOTIFY_SOCKET`, at most every half watchdog interval, as sd_notify(3) advises. It sends `READY=1` after start-up and `STOPPING=1` on a clean shutdown. The notification is a datagram on a Unix socket, written directly; libsystemd is not needed.

If the cycle stops completing (a deadlock, an endless loop, a task that blocks), the keep-alives stop; after 10 s systemd kills the service with SIGABRT and starts it again 2 s later. The logger is running again about 12 s after the hang plus its start-up of under a second, inside the 30 s.

## Alternatives considered

- **The hardware watchdog (`/dev/watchdog`, the BCM2835 watchdog of the Pi).** It also covers a kernel hang, but it reboots the whole Pi, which takes far longer than restarting one program, and only one process can own it. systemd can feed the hardware watchdog for the whole system (`RuntimeWatchdogSec` in system.conf) as a second layer; that is configuration, not code.
- **A watchdog thread inside the program.** It can only see what the program itself still does; if the process is stuck in a way that stops that thread too, nothing restarts it. A supervisor outside the process is needed.
- **libsystemd's `sd_notify()`.** The same protocol, but one more library to build against on both platforms for a few lines of code.

## Consequences

- The scheduler's liveness, not any one task, is what is watched: a task that blocks the cycle stops the keep-alives.
- Run outside systemd (at the desk), `NOTIFY_SOCKET` is not set and the feeder does nothing.
- The central computer of the simulation stage can use the same feeder if it is ever run as a service.
