# 0012. Power-on BIT result reported in each unit's status message

- **Status:** Accepted
- **Date:** 2026-12-02

## Context

Every vehicle unit must pass a power-on self-test before the system enters normal operation (`SYS_BOOT_001`). ADR 0009 decided that the power-on BIT runs inside the normal cycle, that the vehicle state is `Starting` meanwhile, and that it moves to `Normal` when every unit has passed. It did not decide how a unit's result reaches the central computer. A unit's self-test checks its own hardware (sensors, actuators, memory), which only the unit itself can do.

## Decision

- Each unit runs its power-on self-test by itself when it starts, and reports the result in its periodic status message, in a 2-bit signal at start bit 40: `0 Running`, `1 Passed`, `2 Failed`. The signal is named after the unit (`EngineBitStatus`, `BrakeBitStatus`, `LightBitStatus`), because the codec generator emits one enum per signal name (ADR 0011). ICD 1.1.0.
- The unit keeps reporting the result in every status message, every 20 ms, like every other signal.
- The manager base turns it into a fault of the unit, with the severity of the unit's silence fault: the condition is a reported `Failed`, or no `Passed` by the end of the unit's start-up time (1 s, `SW_MGR_005`). A silent unit is the silence fault instead.
- The vehicle state manager reports `Starting` until every unit has reported `Passed`, at most until the start-up time and the fault confirmation are over (`SW_VSM_002`).

## Alternatives considered

- **A BIT request and a BIT result message.** The central computer would command each test and wait for the answer. It is the path an initiated BIT (`SYS_DIAG_003`) needs, but for the power-on BIT it adds two messages per unit and a request–response protocol with its own timeouts, while each unit runs the test at power-up anyway.
- **The central computer tests the units itself**, for example by checking that values are in range. That is plausibility checking, part of the continuous BIT; it cannot test a unit's hardware.
- **One signal name, `BitStatus`, in every message.** Cleaner in the DBC, but the generator would need to merge identical value tables of different messages into one enum.

## Consequences

- Every unit's status message carries its BIT result; the ICD change is minor (new signals in free bits).
- The start of operation follows the units' real self-tests instead of a fixed time.
- A unit that restarts during operation reports `Running` again; unless it passes within the fault confirmation time, that is a power-on BIT fault, and usually a silence fault as well.
- The initiated BIT (`SYS_DIAG_003`) still needs a request path to the unit, decided with the diagnostics. The dashboard lamp test of `SYS_BOOT_001` comes with the dashboard warning lamps.
