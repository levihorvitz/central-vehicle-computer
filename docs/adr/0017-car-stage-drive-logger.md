# 0017. Car stage: a drive logger on the Raspberry Pi, read-only OBD-II

- **Status:** Accepted
- **Date:** 2026-12-02

## Context

In the car (a 2015 Peugeot 208), the system must read vehicle speed, engine speed, coolant temperature and control-module voltage with standard OBD-II requests (`SYS_VEH_001`), read the car's fault codes (`SYS_VEH_002`), estimate the gear (`SYS_VEH_003`), log each drive with its route (`SYS_VEH_004`, `SYS_LOC_001`), compare GPS speed with the car's (`SYS_LOC_002`), timestamp with GPS time (`SYS_TIME_001`, `SYS_TIME_002`), never send more than 20 requests a second or anything but OBD-II requests (`SYS_SAFE_001`, `SYS_SAFE_002`), and recover from a hang (`SYS_ROB_001`).

The central computer of the simulation stage monitors the units of the ICD, each sending its status every 20 ms with E2E protection. The real car has none of these units on the OBD-II port: it only answers diagnostic requests.

## Decision

- **A separate program, `drive_logger`**, runs on the Raspberry Pi in the car. It reuses the libraries of the central computer: the cyclic scheduler, the SocketCAN bus, the receive thread and dispatcher, the shared buffer, ISO-TP frame helpers and the wall clock. Its tasks are the dispatcher, the OBD poller, the GPS receiver and the drive logger, at 50 Hz.
- **Read-only bus:** the bus is opened in real-vehicle mode, where the bus component itself refuses any identifier but `0x7DF` and `0x7E0`–`0x7E7` (`SW_CAN_009`). The OBD poller sends one request at a time, within a sliding window of 20 per second (`SW_OBD_002`).
- **OBD-II:** service 01 on the functional address `0x7DF`, answers on `0x7E8`–`0x7EF`; the car's fault codes with service 03 to `0x7E0` from `diagnostic_tool vehicle-dtcs`, which also opens the bus in real-vehicle mode.
- **GPS:** the receiver's NMEA output is read from the serial port in the cycle, without waiting; the RMC sentence gives the fix, the speed and UTC. A timestamp is GPS time while there is a fix, and the system clock, marked not synchronised, without one.
- **Drive log:** one CSV file per drive, and a summary file with the speed comparison, written by a thread of its own.
- **Supervision:** systemd runs the logger with its service watchdog (ADR 0018).
- **Without the car:** `simulated_obd_ecu` answers OBD-II requests on `vcan0`, so the logger runs the same way at the desk; GPS can be `none`.

## Alternatives considered

- **The central computer reads OBD-II and feeds its managers.** The managers expect the ICD's status messages with E2E and BIT, which the car does not send; faking them from four OBD values would show silent or invented units. The car stage needs different components, and keeping them in their own program keeps the central computer as it is tested.
- **gpsd for the GPS.** It handles many receivers and gives the PPS time to chrony, but it is another daemon to install and configure, and its JSON interface needs a parser. RMC from the serial port is 100 lines and testable with a fake port. If PPS timing is added, gpsd and chrony are the standard way and can replace the receiver.
- **Python with python-can for the logger.** Faster to write, but the project is about embedded C++, and the bus layer, the rate limit and the read-only mode are already written and tested in C++.

## Consequences

- The dashboard does not run in the car yet: the central computer must not send its DASHBOARD_STATUS on the car's bus (`SYS_SAFE_001`). A dashboard in the car needs the logger's values on a second, internal bus or a direct feed; a later decision.
- Timestamps are as accurate as the latency of the RMC sentence after the second it reports, which depends on the receiver (often tens of milliseconds, and roughly constant). The 1 ms of `SYS_TIME_001` needs the receiver's PPS pulse on a GPIO, planned with the hardware.
- The gear ratios are placeholders until measured from a logged drive (`docs/design/drive_logger.md`).
- Everything is tested on fake buses, a fake serial port and a fake clock; the first drive in the car is the acceptance test of `SYS_VEH_*`, `SYS_LOC_*` and `SYS_TIME_*`.
