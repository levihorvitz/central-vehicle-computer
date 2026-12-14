# Software Architecture

This document describes how the car central computer is built: its components, how they talk to each other, and how they run. It sits between the requirements (`docs/requirements/`) and the detailed design of each component (`docs/design/`). The reasons behind each major decision are recorded as Architecture Decision Records in `docs/adr/`.

## System overview

The system is a Central Vehicle Computer (CVC) for a car. It monitors seven vehicle units over a CAN bus, detects and handles faults, decides one vehicle state, and shows the car's state on a dashboard.

During development, every vehicle unit is a separate simulated process on a virtual CAN bus (`vcan0`). In the car, a drive logger built from the same libraries runs on a Raspberry Pi and reads the real vehicle through its OBD-II port (`can0`), read-only, with a GPS receiver ([ADR 0017](adr/0017-car-stage-drive-logger.md)).

```mermaid
flowchart TB
    subgraph SIM["Simulated car (test environment)"]
        U1[Engine]
        U2[Brakes / ABS]
        U3[Battery]
        U4[Doors]
        U5[Lighting]
        U6[A/C]
        FI[Fault injection]
    end

    BUS(["vcan0 — CAN bus, DBC messages with E2E<br/>(can0 on the real car, read-only OBD-II)"])

    subgraph CC["Central computer"]
        IO["I/O threads<br/>read the bus, push frames into queues"]
        subgraph LOOP["50 Hz cyclic loop — one logic thread"]
            REP["Reporting managers<br/>Engine, Brakes, Battery, Doors"]
            VEH["Vehicle manager<br/>Normal / Limited / Safe"]
            REA["Reacting managers<br/>Lighting, A/C, Dashboard"]
            REP --> VEH --> REA
        end
        BUF[("Shared buffer<br/>status + events")]
        IO --> LOOP
        LOOP <--> BUF
    end

    subgraph DASH["Dashboard unit (separate processes)"]
        TERM[Terminal view]
        WEB[Web dashboard]
    end

    SIM <--> BUS
    BUS <--> CC
    BUS --> DASH
```

## Components

| Component | Responsibility | Requirements |
| --- | --- | --- |
| Central vehicle computer | Owns every component, wires them together, starts them in a fixed order and runs the cycle; the program only brings it up | [design](design/main.md) |
| Cyclic scheduler | Runs every task at 50 Hz in a fixed order; measures its own timing; signals liveness | `docs/requirements/sw_scheduler.sdoc` |
| Clock | Provides the current time and sleeps until a deadline; a fake clock is injected in tests | via the scheduler |
| Bus interface | Abstracts the CAN bus: `vcan0`, `can0`, or an in-memory bus in unit tests | `docs/requirements/sw_can_bus.sdoc`, [design](design/communication.md) |
| I/O threads and queues | Read frames from the bus and hand them to the logic thread without blocking it | `docs/requirements/sw_can_rx.sdoc`, [design](design/communication.md) |
| Message codec and E2E | Encodes and decodes messages as defined in the DBC file; adds and checks E2E protection | `docs/requirements/sw_codec.sdoc`, `docs/requirements/sw_e2e.sdoc`, [design](design/communication.md) |
| Shared buffer | Holds the latest status of every unit, and the events and commands between managers | `docs/requirements/sw_shared_buffer.sdoc` |
| Manager base | Common logic every manager runs each cycle: read messages, liveness, E2E, change detection, fault handling, write status | `docs/requirements/sw_manager_base.sdoc`, [design](design/manager_base.md) |
| Unit managers | One per vehicle unit; implement only what is unique to that unit | `docs/requirements/sw_engine_manager.sdoc`, `sw_brakes_manager.sdoc`, `sw_battery_manager.sdoc`, `sw_doors_manager.sdoc`, `sw_lighting_manager.sdoc`, `sw_air_conditioning_manager.sdoc`; [design](design/body_units.md) for battery, doors and A/C |
| Vehicle manager | Reads all unit faults and decides the vehicle state | `docs/requirements/sw_vehicle_state_manager.sdoc`, [design](design/vehicle_state_manager.md) |
| Fault handling and BIT | Debounce, severity, latching, DTC storage; power-on, continuous and initiated BIT | `docs/requirements/sw_fault_handling.sdoc`, `docs/requirements/sw_health_monitor.sdoc`, `docs/requirements/sw_initiated_bit.sdoc`, [design](design/fault_handling.md), [ADR 0016](adr/0016-initiated-self-test.md) |
| Fault configuration | The severity of every fault, by DTC: defaults in the code, changed by a file read at start-up | `docs/requirements/sw_fault_configuration.sdoc`, [design](design/fault_configuration.md), [ADR 0023](adr/0023-fault-configuration-file.md) |
| Diagnostics | DTC storage across restarts; reading and clearing DTCs, and running a unit's self-test, from a diagnostic tool over the CAN bus | `docs/requirements/sw_diagnostics.sdoc`, [design](design/diagnostics.md) |
| Dashboard manager | Decides the warning lamps and the alert, and sends them with the active fault list to the dashboard | `docs/requirements/sw_dashboard_manager.sdoc`, [design](design/dashboard.md) |
| Dashboard unit | Listens to the bus; terminal view for development, and a web dashboard for a phone's browser over Server-Sent Events | `docs/requirements/sw_dashboard.sdoc`, [design](design/dashboard.md), [ADR 0015](adr/0015-web-dashboard-server-sent-events.md) |
| Car stage | On the Raspberry Pi in the car: OBD-II poller within 20 requests per second, GPS (NMEA), gear estimation, drive log; supervised by the systemd watchdog | `sw_obd.sdoc`, `sw_gps.sdoc`, `sw_gear.sdoc`, `sw_drive_log.sdoc`, `sw_watchdog.sdoc`; [design](design/drive_logger.md), [ADR 0017](adr/0017-car-stage-drive-logger.md), [ADR 0018](adr/0018-systemd-watchdog.md) |
| Simulated car | Simulated vehicle units and the fault-injection interface (test environment) | engine, brake, lighting, battery, door and A/C units with keys to inject faults: [design](design/simulation_and_dashboard.md); scripted fault injection planned |

## Runtime view

**Threads.** Dedicated I/O threads read the bus and push received frames into queues. All logic runs in one thread, the cyclic loop, which reads those queues without blocking. Inside the logic thread no locks are needed, and the order of execution is the same in every cycle. See [ADR 0001](adr/0001-cyclic-executive-single-logic-thread.md).

**One cycle (every 20 ms).** First the receive dispatcher hands the frames received since the last cycle to the managers that registered their identifiers ([communication design](design/communication.md)). Then the loop calls `step()` on every manager in this order:

1. Reporting managers: Engine, Brakes and ABS, Battery, Doors.
2. Vehicle manager.
3. Reacting managers: Lighting, Air conditioning, Dashboard.

With this order, a reaction happens in the same cycle as its cause. Each manager runs the same sequence of steps, defined once in the manager base class. See [ADR 0002](adr/0002-template-method-managers.md).

**Timing.** Each cycle starts at an absolute planned time, so the rate does not drift. The loop measures start delay, execution time and overruns. On the Raspberry Pi, the first cycle of each second is aligned to the GPS PPS pulse.

## Interfaces

| Interface | Between | Defined in |
| --- | --- | --- |
| CAN messages (ICD) | Vehicle units, central computer, dashboard | `icd/central_vehicle_computer.dbc`, [ICD rules](icd/README.md) |
| `ITask` | Scheduler and every task (`init()`, `step()`, ADR 0020) | scheduler detailed design |
| `IClock` | Scheduler and the system or fake clock | scheduler detailed design |
| Bus interface | I/O threads and `vcan0` / `can0` / in-memory bus | [communication design](design/communication.md) |
| Shared buffer | All managers | shared buffer detailed design |
| Diagnostic requests | Diagnostic tool and central computer: OBD-II services 03 and 04 and UDS service 31 over ISO-TP, `0x7E5`/`0x7ED` | [ADR 0014](adr/0014-diagnostics-over-can.md), [ADR 0016](adr/0016-initiated-self-test.md), [ICD rules](icd/README.md) |
| Dashboard page and event stream | Web dashboard and the browser: HTTP page at `/`, Server-Sent Events at `/events` | [ADR 0015](adr/0015-web-dashboard-server-sent-events.md), [dashboard design](design/dashboard.md) |
| Fault injection | Test scenarios and dashboard buttons, and the simulated car | planned |

A change to the DBC file or to a shared interface needs the approval of both developers, because it affects both sides.

## Data exchange between managers

Managers exchange data through a shared buffer with two kinds of entries. **Status** entries hold the latest value; each write overwrites the last, and reading consumes nothing. **Event and command** entries go through a ring buffer with a read position per reader, sequence numbers and acknowledgement, for things that must not be missed. See [ADR 0003](adr/0003-shared-buffer-status-and-events.md).

Every message on the bus carries an alive counter and a CRC. See [ADR 0004](adr/0004-e2e-protection.md).

## Deployment

| Where | Platform | Bus |
| --- | --- | --- |
| Development | Ubuntu 24.04 (WSL2 or virtual machine) | `vcan0` with simulated units |
| CI | GitHub Actions, Ubuntu | `vcan0` where available, otherwise the in-memory bus |
| Car | Raspberry Pi, Raspberry Pi OS; `drive_logger` as a systemd service | `can0` through a CAN HAT and the OBD-II port, read-only; GPS on the serial port |

The same source code builds for x86 (development) and ARM (Raspberry Pi).

## Cross-cutting rules

- No dynamic memory allocation after initialisation. See [ADR 0005](adr/0005-no-dynamic-allocation-after-init.md).
- C++17. See [ADR 0006](adr/0006-cpp17.md).
- On the real vehicle, the system sends only standard OBD-II diagnostic requests (`SYS_SAFE_001`).

## Open decisions

These decisions are still open; each gets an ADR when it is made:

- Use of C++ exceptions.
