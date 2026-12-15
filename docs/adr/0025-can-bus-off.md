# 0025. CAN bus-off: followed from the kernel's error frames, restarted by the kernel

- **Status:** Accepted
- **Date:** 2026-12-15

## Context

A CAN controller that makes too many transmit errors goes bus-off: by the CAN standard it stops taking part on the bus, sending nothing and receiving nothing, until it is restarted. A wrong bit rate, a missing termination or a wiring fault leads there, and the first connection to the car or to real units is where these happen. On `vcan0` a controller never goes bus-off, so the communication requirements left it to the hardware stage (issue #63).

Until now a bus-off was invisible to the central computer: the socket stays open and no call fails, so it would only see every unit fall silent, while its sends could still succeed: the kernel queues or drops the frames, depending on the driver, and a queued frame leaves after the restart, out of date. The drive logger would see its OBD-II requests time out.

On Linux the CAN driver reports bus-off to the kernel, which, if asked, sends error frames to the sockets: `CAN_ERR_BUSOFF` when the controller goes bus-off, `CAN_ERR_RESTARTED` when the kernel restarts it, and `CAN_ERR_CRTL` with `CAN_ERR_CRTL_ACTIVE` when a controller that recovers by itself is error active again. The kernel restarts the controller `restart-ms` after a bus-off, or when told to with `ip link set <interface> type can restart` if `restart-ms` is 0, which is the default.

## Decision

- **The bus component follows the controller.** `CSocketCanBus` asks for those error frames (`CAN_RAW_ERR_FILTER`) and reads them in `receive()`, on the receive thread, without delivering them (`SW_CAN_011`). Bus-off starts with `CAN_ERR_BUSOFF` and ends only with `CAN_ERR_RESTARTED` or `CAN_ERR_CRTL_ACTIVE` (`SW_CAN_019`, `SW_CAN_021`). A received frame does not end it: some controllers keep receiving while bus-off. `ICanBus` gives `isBusOff()` and `busOffCount()` (`SW_CAN_022`), atomics read on the logic thread.
- **Nothing is sent while bus-off.** `send()` returns `kBusOff` without passing the frame to the kernel (`SW_CAN_020`). The senders count it as a failed send; the next cycle sends again.
- **A Critical fault of the central computer.** The health monitor has a fault U0073 (control module communication bus off), Critical by default, confirmed after 60 ms like every fault (`SW_HLT_008`). As a Critical fault it stays after the restart, until a diagnostic tool clears it or the computer restarts.
- **The kernel restarts the controller, not the program.** Restarting needs `CAP_NET_ADMIN` and netlink; the kernel already does it, and the setting belongs to the installation like the bit rate. `scripts/setup_can.sh` sets the bit rate, listen-only mode and `restart-ms`.
- **In the car, no automatic restart.** `setup_can.sh` sets `restart-ms` only when given `--restart-ms`, so the kernel's default, off, stays. A controller that went bus-off on the car's bus has a cause, and restarting it automatically would put it back to cause errors on the car's bus again and again (`SYS_SAFE_001`). It stays off until restarted by hand. On a bench with real units, `--restart-ms 100` restarts it.
- **The first connection is listen-only.** With `--listen-only` the controller transmits nothing, not even acknowledgements or error frames: `candump` shows whether the bit rate is right without any risk to the car. Only then is the interface set up again without it, to run the drive logger.

## Alternatives considered

- **Restart from the program through netlink.** More code, root rights for the program, and a restart policy in two places.
- **Treat bus-off as interface lost (U0001).** The interface is still there, the cause is different, and the latched "lost" state of the bus component (`SW_CAN_018`) would never end after a restart.
- **Leave sending to the kernel during bus-off.** The sender would not know its frame did not leave, and a queued frame would leave after the restart with old content, such as a brake light command from before the bus-off.
- **End the bus-off on any received frame,** as a fallback for a driver that reports no restart. Some controllers keep receiving while bus-off, so the bus would report itself recovered at once while the controller still cannot send, and the fault would never be confirmed.
- **Report error-passive and error-warning too.** They show a bus with errors before it goes bus-off, but how drivers report the return from them differs; left until the first adapter shows what it reports.
- **Query the controller's state with netlink at `open()`.** Would show a bus-off from before the program started. Not done: with the car's setting, the controller is set up by `setup_can.sh` before the program starts.

## Consequences

- Bus-off is tested against the fake bus, the SIL bus, and on `vcan0` with error frames sent by a peer socket, as the kernel would send them. The real controller's error frames are first seen with the USB-CAN adapter.
- A bus-off that started before `open()` is not seen; the bus learns only the restart that ends it.
- A driver that recovers without reporting a restart or error active would leave the bus reporting bus-off, and refusing to send, until the interface is set up again. The first adapter shows whether its driver reports them.
- The central computer and the drive logger print the number of bus-offs at shutdown; the kernel also logs each bus-off (`dmesg`).
- With `restart-ms` at 0, a bus-off in the car ends the drive's OBD-II readings until the controller is restarted by hand.
- A driver that cannot restart its controller refuses `restart-ms` (some kernels refuse even 0, which is why `setup_can.sh` passes it only when asked); its controller recovers, if at all, by itself.
