# 0016. Initiated self-test: UDS RoutineControl from the tool, BIT_REQUEST to the unit

- **Status:** Accepted
- **Date:** 2026-12-02

## Context

A diagnostic tool must be able to run the self-test of a vehicle unit and get the result within 1 s (`SYS_DIAG_003`, initiated BIT). The tool talks to the central computer over ISO-TP on `0x7E5`/`0x7ED` (ADR 0014), and every unit already reports its self-test status, Running, Passed or Failed, in its status message (ADR 0012). Three choices are open: how the tool asks, how the central computer asks the unit, and how the result comes back.

## Decision

- **Tool to central computer:** UDS service `31` RoutineControl, sub-function `01` startRoutine (ISO 14229-1), with routine identifier `0x0200 + n` for the unit with value n in the ICD's BitTarget (`0x0201` engine to `0x0206` air conditioning; `0x0200`–`0xDFFF` is the vehicle-manufacturer range). The server answers at once with response pending (`7F 31 78`), then with `71 01 <routine> <status>` when the self-test ends: `00` passed, `01` failed, `02` no response. One self-test at a time; another request meanwhile gets `7F 31 21` (busy).
- **Central computer to unit:** a new message, BIT_REQUEST (`0x240`, ICD 1.3.0), sent every cycle like every other message. Its BitTarget names the unit to test, or None. The central computer names the unit until the unit reports Running; the unit restarts its self-test when it is first named, not in every message.
- **Result:** the unit reports through the same BitStatus signal as its power-on self-test. The manager base publishes the latest status with the unit's faults (`SW_MGR_013`); `CInitiatedBitRunner` waits for Running, then takes the first status that is not Running. No Running, or no end, within 900 ms is no response. A failed initiated self-test raises the same self-test fault as a failed power-on self-test (`SW_MGR_011`): the unit is as unusable either way.

## Alternatives considered

- **OBD-II service 08** (request control of an on-board system, test or component). Its test IDs are defined for emission systems such as the evaporative system leak test; it has no standard way to say "test this unit" or to return a pass or fail, so each use would be a private convention inside a standard service.
- **UDS `31 01` answered at once, and `31 03` (requestRoutineResults) polled by the tool.** Standard too, but the tool must poll and the server must keep the result until it is asked for. Response pending makes the tool simply wait, and the result arrives within 1 s, far inside the tester's 5 s wait after a response pending (P2*, ISO 14229-2).
- **A self-test request bit in each unit's command message.** Only the lighting and A/C units receive commands; the engine, brake, battery and door units would need a new message each. One BIT_REQUEST for all units is one message, and every unit filters it by BitTarget.
- **A separate result signal for the initiated self-test.** The unit runs the same self-test either way; one status signal keeps the ICD and the managers simple. The cost: during an initiated self-test the status reads Running, so the vehicle state manager reads "power-on BIT passed" from a separate flag that stays set (`powerOnBitPassed`), and Starting is not entered again.

## Consequences

- The central computer sends one more message every cycle, and every unit receives it. Engine and brake units, which only sent before, now also read the bus.
- The diagnostic tool gets `diagnostic_tool selftest <unit>`.
- The self-test fault is now named for any self-test (`selfTestFaultActive`, DTCs "unit self-test failed"), not only the power-on one.
- A unit whose self-test fails on request raises its self-test fault, with the severity of its silence fault: a failed engine or brake self-test puts the vehicle in Safe, as at power-on.
