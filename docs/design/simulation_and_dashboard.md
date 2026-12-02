# Detailed design — Simulated car

The simulated units are the test environment around the central computer: each runs as its own process on `vcan0`, exactly as a real unit would sit on the bus (`docs/architecture.md`). They are development tools, so they have no software requirements; their behaviour follows the ICD (`icd/central_vehicle_computer.dbc`). The dashboards that show them are in the [dashboard design](dashboard.md).

## Processes

| Executable | Sends | Receives | Terminal |
| --- | --- | --- | --- |
| `simulated_engine_unit` | ENGINE_STATUS every 20 ms | — | `e`: start or stop the engine; `+`/`-`: engine speed in 500 rpm steps (800 to 7000); `h`: coolant 120 °C or 90 °C; `f`: report an engine fault or clear it; `b`: make the power-on self-test fail or pass; `s`: stop or resume sending; `q`: quit |
| `simulated_brakes_unit` | BRAKE_STATUS every 20 ms | — | space: press or release the pedal; `b`: make the power-on self-test fail or pass; `s`: stop or resume sending; `q`: quit |
| `simulated_lighting_unit` | LIGHT_STATUS every 20 ms | LIGHT_COMMAND | prints each change of the brake lights |
| `terminal_dashboard` | — | ENGINE_STATUS, BRAKE_STATUS, LIGHT_COMMAND, LIGHT_STATUS, VEHICLE_STATE, DASHBOARD_STATUS | redraws every 50 ms |
| `web_dashboard` | — | the same | serves the browser; prints its port |
| `central_vehicle_computer` | LIGHT_COMMAND, VEHICLE_STATE and DASHBOARD_STATUS every 20 ms | ENGINE_STATUS, BRAKE_STATUS, LIGHT_STATUS | summary on exit |

Each takes the CAN interface as its first argument (default `vcan0`); `web_dashboard` takes the port as its second (default 8080), and `central_vehicle_computer` the DTC file ([main design](main.md)).

## Simulated units

`CSimulatedEngineUnit`, `CSimulatedBrakesUnit` and `CSimulatedLightingUnit` (`include/simulation/`, namespace `cvc::simulation`) are `ITask`s run by `CCyclicScheduler` every 20 ms, with the same `ICanBus`, codec and E2E components as the central computer. The logic has no terminal I/O, so it is unit tested with `CFakeCanBus`.

- **Engine unit:** each step encodes ENGINE_STATUS from the values last set (state, speed, coolant temperature), adds the E2E counter and CRC, and sends it. A value outside the DBC range is not sent and counts as a failed send. The executable starts with the engine off at 20 °C; starting it sets 800 rpm and 90 °C.
- **Brakes unit:** each step encodes BRAKE_STATUS (pedal; 40 bar when pressed, 0 when released), adds the E2E counter and CRC, and sends it. Stopping the sending makes the unit silent, which shows the central computer's reaction: the pedal becomes unknown and the brake lights turn on.
- **Lighting unit:** each step reads up to 64 waiting frames without waiting (receive timeout 0), applies every LIGHT_COMMAND that passes the E2E check, then sends LIGHT_STATUS with its brake lights. Without commands it keeps the last commanded state.

Each unit runs a simulated power-on self-test (`CSimulatedPowerOnBit`): its status message reports Running for its first 10 steps (200 ms), then Passed, or Failed while `b` injects a failure (ADR 0012).

The keyboards of the engine and brakes units are read in the cycle, from a terminal in non-canonical mode without echo (`CRawTerminal`, `apps/common/raw_terminal.hpp`), so a key press needs no Enter. The previous terminal mode is restored on exit.

## Demo

On `vcan0` (`scripts/setup_vcan.sh`), in five terminals: `terminal_dashboard` (or `web_dashboard`, then open `http://localhost:8080/`), `simulated_lighting_unit`, `simulated_engine_unit` and `simulated_brakes_unit`, then `central_vehicle_computer` last. A unit has 1 s after the central computer starts to send its first message; a unit started later is a silence fault, Critical and latched for the engine and the brakes, and the vehicle state stays Safe until the central computer is restarted. Pressing space turns the brake lights on, and pressing it again turns them off; `s` stops the brake unit, and the central computer turns the brake lights on until it reports again. In the engine unit, `e`, `+`, `-` and `h` change the engine row of the dashboard, and `s` turns it SILENT. The VEHICLE_STATE row follows the faults: `h` (coolant 120 °C) turns it LIMITED after 60 ms and back to Normal 1 s after `h` again; `f` (engine fault) or `s` on the engine or brake unit turns it SAFE until the central computer restarts. Pressing `b` on the engine or brake unit makes its self-test report Failed: a Critical fault, so SAFE. The lamps and the fault list follow: `h` lights the amber lamp and lists P0217; `f`, `s` or `b` lights the red lamp, rings the bell and lists the fault's DTC.
