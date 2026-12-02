# Detailed design — Fault handling

Requirements: `docs/requirements/sw_fault_handling.sdoc`, and `SW_MGR_009`, `SW_MGR_010` in `docs/requirements/sw_manager_base.sdoc`. Architecture: [ADR 0002](../adr/0002-template-method-managers.md), [ADR 0010](../adr/0010-fault-timing.md).

Every manager has a fault table. The manager base checks each fault once per cycle and publishes the unit's active faults to the shared buffer, where the [vehicle state manager](vehicle_state_manager.md) reads them. Storing faults as DTCs and BIT come later.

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

The derived manager gives the base its fault table in the constructor: the severity of the unit-silent fault, and a `std::array<EFaultSeverity, N>` with the severity of each unit-specific fault (N at most `kMaxUnitFaults` = 8, checked at compile time). It implements one more private hook:

| Hook | Called | Returns |
| --- | --- | --- |
| `isFaultConditionPresent(i)` | after `onCycle()`, once per fault per cycle | whether the condition of fault i is present now |

Each cycle, after `onCycle()`, the base (`SW_MGR_009`, `SW_MGR_010`):

1. Updates the silence fault with `isUnitSilent()`.
2. Updates fault i with `isFaultConditionPresent(i)`, for every fault of the table.
3. Publishes `SUnitFaults`: `silenceFaultActive`, `activeFaults` (bit i for fault i), and `highestSeverity`, empty when no fault is active.

`init()` resets every fault, so a latched Critical fault clears only on a restart (`SW_MGR_007`, `SW_FLT_004`).

A condition that depends on a message is checked only while the unit is reporting: while it is silent, the silence fault stands for every fault of the unit, and a value from its last message is not used.

## The fault tables

| Manager | Fault | Condition | Severity | Requirement |
| --- | --- | --- | --- | --- |
| Engine | silence | unit silent | Critical | `SW_ENG_003` |
| Engine | 0 `kEngineFaultReported` | engine state Fault | Critical | `SW_ENG_004` |
| Engine | 1 `kCoolantTempHigh` | coolant above 110 °C | Degraded | `SW_ENG_005` |
| Brakes | silence | unit silent | Critical | `SW_BRK_003` |
| Brakes | 0 `kAbsFault` | AbsFault reported | Degraded | `SW_BRK_004` |
| Lighting | silence | unit silent | Degraded | `SW_LGT_006` |
| Lighting | 0 `kBrakeLightBulbFault` | BrakeLightBulbFault reported | Degraded | `SW_LGT_007` |

## Timing

A unit that stops sending is silent 70 to 91 ms after its last message (`SW_MGR_005`), and its silence fault is active 60 to 80 ms later. A unit that never reports is silent 1 s after `init()`, so units may start a little after the central computer. Any other fault is active 60 to 80 ms after its condition first appears at a check. The vehicle state manager runs after the reporting managers (engine, brakes) and before the reacting ones (lighting) (ADR 0002): it sees a fault of a reporting unit in the cycle the fault becomes active, and a fault of the lighting unit one cycle later.

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_FLT_001` Fault severity | `EFaultSeverity`, the fault tables |
| `SW_FLT_002` Fault confirmation | `CFaultDebouncer::update()`, `kFaultConfirmTime` |
| `SW_FLT_003` Fault clearing | `CFaultDebouncer::update()`, `kFaultClearTime` |
| `SW_FLT_004` Critical fault latching | `CFaultDebouncer::reset()`, `CManagerBase::init()` |
| `SW_FLT_005` No allocation | `CFaultDebouncer` |
| `SW_MGR_009` Unit faults | `CManagerBase` constructor, `updateFaults()` |
| `SW_MGR_010` Unit faults published | `CManagerBase::updateFaults()`, `SUnitFaults` |
