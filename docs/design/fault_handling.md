# Detailed design — Fault handling

Requirements: `docs/requirements/sw_fault_handling.sdoc`, and `SW_MGR_009`, `SW_MGR_010` in `docs/requirements/sw_manager_base.sdoc`. Architecture: [ADR 0002](../adr/0002-template-method-managers.md), [ADR 0010](../adr/0010-fault-timing.md).

Every manager has a fault table. The manager base checks each fault once per cycle and publishes the unit's active faults to the shared buffer, where the [vehicle state manager](vehicle_state_manager.md) reads them. Every fault that becomes active is stored as a DTC, and a diagnostic tool can read and clear them ([diagnostics design](diagnostics.md)).

## Built-in test

| Kind | What runs it | Faults |
| --- | --- | --- |
| Power-on BIT (`SYS_BOOT_001`) | Each unit tests itself when it starts and reports Running, Passed or Failed in its status message (ADR 0012); the manager base turns the result into a fault (`SW_MGR_011`) | self-test failed, or not passed within 1 s |
| Continuous BIT of the units | Every cycle: E2E and silence in the manager base, the unit's own fault flags, plausibility between signals, and actuator feedback | silence, reported faults, implausible values, command not followed |
| Continuous BIT of the central computer | The [health monitor](health_monitor.md) | interface lost, bus-off, repeated overruns, received frames lost |
| Initiated BIT (`SYS_DIAG_003`) | A diagnostic tool asks with UDS service 31; `CInitiatedBitRunner` names the unit in BIT_REQUEST, the unit runs the same self-test and reports it in the same signal (ADR 0016, [diagnostics design](diagnostics.md)) | the same self-test fault |

The dashboard lamp test of `SYS_BOOT_001` comes with the dashboard warning lamps.

## Files

| File | Contents |
| --- | --- |
| `include/faults/fault_severity.hpp` | `EFaultSeverity`: Info, Warning, Degraded, Critical, in increasing order |
| `include/faults/fault_debouncer.hpp`, `src/faults/fault_debouncer.cpp` | `CFaultDebouncer`: one fault's confirmation, clearing and latching |
| `include/shared_buffer/unit_faults.hpp` | `SUnitFaults`, the faults of one unit in the shared buffer |
| `include/app/system_config.hpp` | `kFaultConfirmTime` (60 ms), `kFaultClearTime` (1 s) |

Library `cvc_faults`, namespace `cvc::faults`.

## One fault: `CFaultDebouncer`

`update(conditionPresent, now)` is called once per cycle with the fault's condition:

```mermaid
stateDiagram-v2
    [*] --> Inactive
    Inactive --> Confirming: present (firstPresent = now)
    Confirming --> Inactive: absent
    Confirming --> Active: present and now - firstPresent >= 60 ms
    Active --> Clearing: absent (firstAbsent = now), not latching
    Clearing --> Active: present
    Clearing --> Inactive: absent and now - firstAbsent >= 1 s
```

- Time comes from the injected `IClock`, so skipped cycles do not change the durations (ADR 0010), and tests drive the fake clock to the millisecond.
- Both durations count from the **first check** that saw the new condition, so the condition really lasted at least 60 ms, or was really absent for at least 1 s, whenever between two checks it changed (`SW_FLT_002`, `SW_FLT_003`). ADR 0010 words the clearing as "now − lastSeen", where lastSeen is the last check with the condition present; that could clear up to one cycle before the 1 s of `SYS_FAULT_003`, so this design counts from the first absent check instead.
- `reset(latching)` makes the fault inactive. A latching fault never leaves Active until the next `reset()` (`SW_FLT_004`). The base makes every Critical fault latching.
- Plain members only; nothing is allocated (`SW_FLT_005`).

## Faults of a manager

The derived manager gives the base the number of its unit-specific faults in the constructor (`kFaultCount`, at most `kMaxUnitFaults` = 8). The severities come from the fault configuration: the owner calls `setFaultSeverities()` with the severity of the silence fault, of the self-test fault and of each unit-specific fault before `init()`, which fails without them ([fault configuration](fault_configuration.md), ADR 0023). The derived manager implements one more private hook:

| Hook | Called | Returns |
| --- | --- | --- |
| `isFaultConditionPresent(i)` | after `onCycle()`, once per fault per cycle | whether the condition of fault i is present now |

Each cycle, after `onCycle()`, the base (`SW_MGR_009`, `SW_MGR_010`):

1. Updates the silence fault with `isUnitSilent()`.
2. Updates fault i with `isFaultConditionPresent(i)`, for every fault of the table.
3. Updates the self-test fault (`SW_MGR_011`), for the power-on or an initiated self-test: the unit is not silent and its last result is Failed, or it has not reported Passed and 1 s has passed since `init()`. The derived manager passes the result from each accepted message with `reportBitStatus()`. It has its own configured severity; by default the same as the silence fault.
4. Publishes `SUnitFaults`: `powerOnBitPassed`, `selfTestFaultActive`, `bitStatus` (the status in the last accepted message, `SW_MGR_013`), `silenceFaultActive`, `activeFaults` (bit i for fault i), `highestSeverity`, empty when no fault is active, and `activeSeverities` (bit s when a fault of severity s is active, for the dashboard lamps). Both severities are set with `addActiveSeverity()`, which the health monitor uses too.

`init()` resets every fault, and so does a clear request taken at the start of `step()`, published when a diagnostic tool clears the DTCs (ADR 0022); a latched Critical fault clears only then (`SW_MGR_007`, `SW_MGR_012`, `SW_FLT_004`).

A condition that depends on a message is checked only while the unit is reporting: while it is silent, the silence fault stands for every fault of the unit, and a value from its last message is not used.

## The fault tables

The severities are the defaults (`app::kFaultDefinitions`); a fault configuration file can change them, never below the minimum ([fault configuration](fault_configuration.md)).

| Manager | Fault | Condition | Default severity | Requirement |
| --- | --- | --- | --- | --- |
| Engine | silence | unit silent | Critical | `SW_ENG_003` |
| Engine | self-test | EngineBitStatus Failed, or not Passed within 1 s | Critical | `SW_ENG_006`, `SW_MGR_011` |
| Engine | 0 `kEngineFaultReported` | engine state Fault | Critical | `SW_ENG_004` |
| Engine | 1 `kCoolantTempHigh` | coolant above 110 °C | Degraded | `SW_ENG_005` |
| Engine | 2 `kImplausibleSpeed` | Off with speed, or Running at 0 rpm | Warning | `SW_ENG_007` |
| Brakes | silence | unit silent | Critical | `SW_BRK_003` |
| Brakes | self-test | BrakeBitStatus Failed, or not Passed within 1 s | Critical | `SW_BRK_005`, `SW_MGR_011` |
| Brakes | 0 `kAbsFault` | AbsFault reported | Degraded | `SW_BRK_004` |
| Brakes | 1 `kImplausiblePressure` | pressed below 1 bar, or released above 5 bar | Warning | `SW_BRK_006` |
| Lighting | silence | unit silent | Degraded | `SW_LGT_006` |
| Lighting | self-test | LightBitStatus Failed, or not Passed within 1 s | Degraded | `SW_LGT_008`, `SW_MGR_011` |
| Lighting | 0 `kBrakeLightBulbFault` | BrakeLightBulbFault reported | Degraded | `SW_LGT_007` |
| Lighting | 1 `kCommandNotFollowed` | brake lights reported differ from the last command | Degraded | `SW_LGT_009` |
| Battery | silence | unit silent | Warning | `SW_BAT_002` |
| Battery | self-test | BatteryBitStatus Failed, or not Passed within 1 s | Warning | `SW_BAT_005`, `SW_MGR_011` |
| Battery | 0 `kVoltageLow` | below 11.8 V | Warning | `SW_BAT_003` |
| Battery | 1 `kVoltageHigh` | above 15.0 V | Degraded | `SW_BAT_004` |
| Doors | silence | unit silent | Warning | `SW_DOR_002` |
| Doors | self-test | DoorBitStatus Failed, or not Passed within 1 s | Warning | `SW_DOR_004`, `SW_MGR_011` |
| Doors | 0 `kDoorOpenWhileMoving` | a door open above 5 km/h | Warning | `SW_DOR_003` |
| Air conditioning | silence | unit silent | Warning | `SW_AC_003` |
| Air conditioning | self-test | AcBitStatus Failed, or not Passed within 1 s | Warning | `SW_AC_005`, `SW_MGR_011` |
| Air conditioning | 0 `kCompressorNotAllowed` | compressor on while not allowed | Warning | `SW_AC_004` |

## Timing

A unit that stops sending is silent 70 to 91 ms after its last message (`SW_MGR_005`), and its silence fault is active 60 to 80 ms later. A unit that never reports is silent 1 s after `init()`, so units may start a little after the central computer. Any other fault is active 60 to 80 ms after its condition first appears at a check. The vehicle state manager runs after the reporting managers (engine, brakes) and before the reacting ones (lighting) (ADR 0002): it sees a fault of a reporting unit in the cycle the fault becomes active, and a fault of the lighting unit one cycle later.

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_FLT_001` Fault severity | `EFaultSeverity`, `app::kFaultDefinitions`, `CFaultConfiguration` |
| `SW_FLT_002` Fault confirmation | `CFaultDebouncer::update()`, `kFaultConfirmTime` |
| `SW_FLT_003` Fault clearing | `CFaultDebouncer::update()`, `kFaultClearTime` |
| `SW_FLT_004` Critical fault latching | `CFaultDebouncer::reset()`, `CManagerBase::init()` |
| `SW_FLT_005` No allocation | `CFaultDebouncer` |
| `SW_MGR_009` Unit faults | `CManagerBase` constructor, `updateFaults()` |
| `SW_MGR_010` Unit faults published | `CManagerBase::updateFaults()`, `SUnitFaults` |
| `SW_MGR_011` Power-on BIT | `CManagerBase::reportPowerOnBit()`, `updateFaults()`, `toBitStatus()` |
