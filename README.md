# Central Vehicle Computer

[![Build and test](https://github.com/levihorvitz/central-vehicle-computer/actions/workflows/build.yml/badge.svg)](https://github.com/levihorvitz/central-vehicle-computer/actions/workflows/build.yml)
[![Requirements](https://github.com/levihorvitz/central-vehicle-computer/actions/workflows/requirements.yml/badge.svg)](https://github.com/levihorvitz/central-vehicle-computer/actions/workflows/requirements.yml)
[![ICD](https://github.com/levihorvitz/central-vehicle-computer/actions/workflows/icd.yml/badge.svg)](https://github.com/levihorvitz/central-vehicle-computer/actions/workflows/icd.yml)
[![Lint](https://github.com/levihorvitz/central-vehicle-computer/actions/workflows/lint.yml/badge.svg)](https://github.com/levihorvitz/central-vehicle-computer/actions/workflows/lint.yml)
[![Coverage](https://github.com/levihorvitz/central-vehicle-computer/actions/workflows/coverage.yml/badge.svg)](https://github.com/levihorvitz/central-vehicle-computer/actions/workflows/coverage.yml)

A Central Vehicle Computer (CVC) for a car, in C++17 on Linux. It runs a 50 Hz cyclic scheduler, monitors the vehicle units over a CAN bus, detects and handles faults, decides one vehicle state, and shows the car's state on a dashboard.

During development every vehicle unit is a simulated process on a virtual CAN bus. In the final phase the same code runs on a Raspberry Pi in a 2015 Peugeot 208, reading the real car through its OBD-II port, read-only.

The project follows an industry-style process: requirements with traceability, architecture decision records, an interface control document under change control, test-driven development, and code review and CI on every change.

## Architecture

```mermaid
flowchart LR
    SIM["Simulated car<br/>engine, brakes, lighting,<br/>battery, doors, A/C"] <-->|"CAN (vcan0)<br/>E2E-protected messages"| IO
    subgraph CC["Central computer"]
        IO["I/O threads"] --> LOOP["50 Hz cyclic scheduler<br/>unit managers, vehicle manager"]
        LOOP <--> BUF[("Shared buffer")]
    end
    CC --> DASH["Dashboard<br/>terminal and web"]
    CAR["Peugeot 208<br/>OBD-II, read-only"] -.->|"phase 3"| IO
```

All logic runs in one thread, in a fixed order, at a fixed rate: no locks, the same behaviour on every run, and every timing case can be reproduced in a test with a fake clock. Details in [docs/architecture.md](docs/architecture.md).

## Status

**Phase 2 — full simulation** (release `v0.2.0`). The six simulated units, the central computer and the dashboard run end to end on `vcan0`, each its own process, with built-in test, fault injection and diagnostics; [scripts/smoke_test.sh](scripts/smoke_test.sh) checks the whole chain in one run. The car-stage code is written and tested against fakes, but has not yet run in the car.

| Done | Next |
| --- | --- |
| 40 system requirements and 211 software requirements across 26 components, managed in StrictDoc with traceability | The first drive in the car: measure the gear ratios, check the bit rate and the timestamps |
| Software architecture and ADRs 0001–0025 | GPS PPS for 1 ms timestamps; a dashboard in the car |
| Cyclic scheduler at 50 Hz with timing statistics and overrun handling | |
| Communication layer: SocketCAN bus with bus-off detection, receive thread with a lock-free queue, receive dispatcher, E2E protection, message codec generated from the DBC | |
| Shared buffer: status entries, and event entries with a fixed number of readers (fault clear requests); manager base with E2E checks and silent-unit detection | |
| Engine, brakes, battery, doors, lighting and air conditioning managers: brake lights follow the pedal and turn on when the brake unit falls silent; the A/C compressor is shed in Limited and Safe, with the engine off or a low battery | |
| Fault handling: severity, time-based confirmation and clearing, latching of Critical faults; faults of all six units | |
| Fault configuration: the severity of every fault, by DTC, from a file read at start-up (`config/faults.cfg`), checked whole with a CRC; safety faults never below Critical; the fault table, the DTCs and the default file generated from one XML source (`config/faults.xml`) | |
| Vehicle state manager: Normal, Limited and Safe from the active faults, sent to the units in VEHICLE_STATE | |
| Built-in test: power-on BIT of every unit, continuous BIT of the units (plausibility, actuator feedback) and of the central computer (interface, bus-off, overruns, lost frames), and initiated BIT of any unit from the diagnostic tool (UDS RoutineControl) | |
| Diagnostics: every confirmed fault stored as an OBD-II DTC, kept across restarts and power loss; read and cleared with OBD-II services 03 and 04 over ISO-TP | |
| Dashboard: vehicle speed, engine speed, coolant and battery voltage; amber and red warning lamps, alert sound and the active fault list with DTCs and descriptions; a web dashboard for a phone's browser (Server-Sent Events) and a terminal dashboard | |
| Simulated engine, brake, lighting, battery, door and A/C units, with keys to inject faults | |
| Communication matrix (ICD) v1.3.0 for six units and the dashboard | |
| Car stage, tested against fakes: drive logger reading OBD-II read-only within 20 requests per second, GPS (NMEA), gear estimation, a CSV log per drive with the GPS against speedometer comparison, systemd watchdog; a simulated OBD-II ECU and the car's fault codes from the diagnostic tool | |
| 641 unit tests, and a software-in-the-loop test of the whole central computer with the six simulated units against the system requirements' reaction times, in virtual time; CI builds with AddressSanitizer, UBSan and ThreadSanitizer, runs the smoke test on `vcan0`, and checks requirements, ICD, generated code, formatting (clang-format), static analysis (clang-tidy) and ADR status; coverage report on every change | |

Next phase: the first drives in the Peugeot 208, then release `v1.0.0`. Work is tracked on the project board.

## Engineering practices

| Practice | Where |
| --- | --- |
| System and software requirements with parent links and a traceability matrix | [docs/requirements](docs/requirements) (StrictDoc) |
| Architecture decision records | [docs/adr](docs/adr) |
| Interface control document under change requests and semantic versioning | [icd/central_vehicle_computer.dbc](icd/central_vehicle_computer.dbc), [docs/icd](docs/icd) |
| Detailed design before implementation | [docs/design](docs/design) |
| Test-driven development; injected clock for deterministic timing tests | [tests](tests) |
| Software-in-the-loop test: the whole central computer against the system requirements, in virtual time | [design](docs/design/sil_test.md), [tests/sil](tests/sil) |
| No dynamic allocation after initialisation; strict warnings as errors; clang-format and clang-tidy in CI | [docs/coding-guidelines.md](docs/coding-guidelines.md), [.clang-tidy](.clang-tidy) |
| Protected `main`: pull request, review and green CI for every change | `.github/workflows` |
| Semantic versioning: the version set once in CMake and printed by every program (`--version`); releases built, tested and packaged by CI from a tag | [ADR 0019](docs/adr/0019-versioning-and-releases.md), [release workflow](.github/workflows/release.yml) |

## Quick start

On Ubuntu 24.04 (native or WSL). Full setup: [docs/development-setup.md](docs/development-setup.md).

```bash
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure

./build/apps/scheduler_demo 5          # the scheduler on the real clock, with live timing stats
./build/apps/central_vehicle_computer   # the central computer on vcan0 (scripts/setup_vcan.sh first)
strictdoc server .                     # browse the requirements at http://127.0.0.1:5111
cantools dump icd/central_vehicle_computer.dbc      # the communication matrix, with bit layouts
```

## Demo

The six simulated units, the vehicle state and the dashboard on `vcan0`, after `scripts/setup_vcan.sh`. Run each line in its own terminal, the central computer last (a unit has 1 s after it starts to report):

```bash
./build/apps/web_dashboard            # then open http://localhost:8080/ (or ./build/apps/terminal_dashboard)
./build/apps/simulated_lighting_unit
./build/apps/simulated_engine_unit     # e: start/stop, +/-: speed, h: hot coolant, f: fault, b: fail self-test, s: stop sending, q: quit
./build/apps/simulated_brakes_unit     # space: press or release the pedal, +/-: speed, b: fail self-test, s: stop sending, q: quit
./build/apps/simulated_body_units      # v: battery voltage, 1-4: doors, a: A/C, c: force compressor, b: fail self-tests, q: quit
./build/apps/central_vehicle_computer
./build/apps/diagnostic_tool read      # the stored DTCs; "clear" clears them and the faults
./build/apps/diagnostic_tool selftest brakes   # runs the brake unit's self-test (engine, lighting, battery, doors, aircon too)
```

Pressing space turns the brake lights on and off. Pressing `s` silences the brake unit: the central computer no longer knows the pedal state, so it turns the brake lights on until the unit reports again, and the silent brake unit is a Critical fault, so the vehicle state turns Safe until the central computer restarts. In the engine unit, `h` (coolant 120 °C) turns the vehicle state Limited, and pressing it again returns it to Normal after 1 s. Every fault is stored as a DTC in `cvc_dtcs.txt`: `diagnostic_tool read` lists them, and `diagnostic_tool clear` clears them and the faults, which takes the vehicle out of Safe once the cause is gone. The dashboard shows each fault as it is confirmed: the amber lamp for a Warning or Degraded fault, the red lamp and an alert for a Critical one, and the list of active DTCs with their descriptions. A door open above 5 km/h lights the amber lamp; a high battery voltage turns the vehicle Limited, and the A/C compressor stops whenever the vehicle is not in Normal. `diagnostic_tool selftest brakes` runs the brake unit's self-test and prints the result within 1 s. Details: [docs/design/simulation_and_dashboard.md](docs/design/simulation_and_dashboard.md).

The car stage at the desk, with a simulated engine control unit instead of the car ([docs/design/drive_logger.md](docs/design/drive_logger.md)):

```bash
./build/apps/simulated_obd_ecu         # e: engine on/off, +/-: speed, 1-5: gear
mkdir -p drives && ./build/apps/drive_logger vcan0 none drives   # a CSV file per drive in drives/
./build/apps/diagnostic_tool vehicle-dtcs vcan0                  # the fault codes of the (simulated) car
```

## Repository layout

```
cmake/           Version header template (the version is set in CMakeLists.txt)
config/          Faults (faults.xml, the source) and the default fault configuration (faults.cfg)
apps/            Executables: central vehicle computer, drive logger, simulated units and ECU, terminal and web dashboards,
                 diagnostic tool, scheduler demo
docs/            Architecture, ADRs, requirements, design notes, ICD rules, guidelines
icd/             Communication matrix (DBC)
include/         Public headers, by area (core, comm, faults, shared_buffer, managers, diagnostics, dashboard,
                 vehicle, gps, drive_log, platform, simulation, app)
src/             Implementation, by area
tests/           Unit tests, fakes and test support
tools/           Code generators: message codec from the DBC, fault table from config/faults.xml
deploy/          systemd unit for the drive logger in the car
.github/         CI workflows and issue templates
```

## Team

- **Levi Hurvitz** — design and implementation
- **Reut Sofer** — code review and development
- **Sapir Solomon** — documentation review
