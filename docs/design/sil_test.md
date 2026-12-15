# Detailed design — Software-in-the-loop test

The software-in-the-loop (SIL) test runs the whole central computer against the system requirements on a development machine, in virtual time. It sits between the unit tests (one component, with fakes) and the smoke test (separate processes on `vcan0` and the real clock):

| Level | What runs | Time and bus | Where |
| --- | --- | --- | --- |
| Unit tests | One component | Fake clock, fake bus | `tests/<area>` |
| **SIL** | **The whole central computer: the real `CCentralVehicleComputer::run()` with the six simulated units** | **Fake clock, in-memory buses** | **`tests/sil`, target `sil_tests`** |
| Smoke test | Every program as its own process | Real clock, `vcan0` | `scripts/smoke_test.sh` |

It checks what neither of the others can: the reaction times of the system requirements (for example 40 ms from the brake pedal to the brake lights), exactly and in every run, through the same start-up, receive thread, tasks, DTC writer and shutdown as the program.

## How it runs

The test thread calls `CCentralVehicleComputer::run()`, so the test thread is the computer's logic thread. The scheduler uses the fake clock: it never waits, and every cycle starts 20 ms after the previous one in virtual time.

`CSilVehicle` is the scheduler's liveness listener (`core::ILivenessListener`), so it is called at the end of every cycle, on the logic thread. In each call it:

1. carries the frames the computer sent to every unit, and records `VEHICLE_STATE` and `DASHBOARD_STATUS` with the time they were sent;
2. calls the test's scenario, which may change a unit (press the pedal, stop a unit sending, overheat the engine) or the computer's bus (bus-off and restart);
3. steps the six simulated units (`CSimulatedEngineUnit` and the others, each on its own `CFakeCanBus`), records when the lighting unit turns its brake lights on or off, and carries the frames the units sent to the computer;
4. waits until the computer's receive thread has queued those frames, so they are dispatched in the next cycle;
5. asks the computer to stop after the number of cycles the test asked for.

## The computer's bus: `CSilCanBus`

The computer's receive thread is a real thread, so its bus is used from two threads. `CSilCanBus` is thread-safe (one mutex) and keeps the fake clock on the logic thread:

- `receive()` waits in real time on a condition variable and never reads the clock.
- `deliver()` timestamps a frame with the fake clock when it is delivered, on the logic thread, as the socket timestamps a frame when it arrives. The managers' silence detection uses these timestamps.
- `enterBusOff()` and `restartAfterBusOff()` play the computer's CAN controller: while bus-off, `send()` returns `kBusOff` and delivered frames are lost.
- `waitUntilReceived()` returns once every delivered frame has been taken and the receive thread has called `receive()` again. The thread pushes a frame into the receive queue before it calls `receive()` again, so the frame is in the queue. The wait is limited to 5 s of real time; if it runs out, the test fails.

`CFakeCanBus` cannot be used here: its `receive()` waits by calling `sleepUntil()` on the clock, which would move the fake clock from the receive thread.

## Scenarios

Each test asserts the budgets of the system requirements it names, in whole milliseconds of virtual time:

| Test | System requirements | Measured |
| --- | --- | --- |
| Every unit healthy: Normal, no lamp, no DTC | `SYS_STATE_001`, `SYS_BOOT_001`, `SYS_BOOT_002` | Normal after 220 ms |
| Brake lights follow the pedal | `SYS_LIGHT_001`, `SYS_LIGHT_002` | 20 ms on, 20 ms off (budget 40 ms) |
| Silent brake unit: Safe, brake lights on, red lamp, DTC U0121 stored | `SYS_MON_002`, `SYS_FAULT_002`, `SYS_STATE_003`, `SYS_STATE_005`, `SYS_DISP_003`, `SYS_FAULT_004` | Safe 140 ms after the last message (budget 100 + 60 + 40 ms) |
| Engine coolant over 110 °C: Limited, amber lamp, DTC P0217 stored | `SYS_FAULT_002`, `SYS_STATE_002`, `SYS_DISP_002`, `SYS_FAULT_004` | Limited 80 ms after the unit sent it (budget 20 + 60 + 40 ms) |
| Computer's CAN controller bus-off for 200 ms, then restarted: Safe, red lamp, DTC U0073 stored | `SYS_FAULT_002`, `SYS_STATE_003`, `SYS_STATE_005`, `SYS_DISP_003`, `SYS_FAULT_004`, `SYS_FAULT_005` | Safe is first sent after the restart: nothing leaves during the bus-off ([ADR 0025](../adr/0025-can-bus-off.md)) |

A reaction time counts from the cycle in which a unit sent the frame to the cycle in which the computer sent its answer, or in which the lighting unit acted on it. It does not include the time on the bus or of the lamps themselves.

## Limits

- Virtual time measures the design's timing, not the execution time on the target: that is the scheduler's statistics on the Raspberry Pi (`SW_SCHED_008`).
- The units are the simulated ones; the vehicle's own units are tested in the car.
