# Detailed design — Engine manager

Requirements: `docs/requirements/sw_engine_manager.sdoc`. The manager derives from `CManagerBase` ([manager base design](manager_base.md)), which takes ENGINE_STATUS from the dispatcher, checks its E2E protection and detects a silent engine unit.

It publishes the engine unit's status and has the engine's faults ([fault handling design](fault_handling.md)).

## Files

| File | Contents |
| --- | --- |
| `include/shared_buffer/engine_unit_status.hpp` | `SEngineUnitStatus` and `EEngineState`, the engine unit status in the shared buffer |
| `include/managers/engine_manager.hpp`, `src/managers/engine_manager.cpp` | `CEngineManager` |

## Engine unit status

`SEngineUnitStatus` is a status entry, not an event (ADR 0003): only the latest values matter.

| Field | Unknown when |
| --- | --- |
| `state` (`EEngineState`: `kUnknown`, `kOff`, `kRunning`, `kFault`) | no message accepted since `init()`, the unit is silent, or the signal is invalid |
| `engineSpeedRpm` (`std::optional<float>`) | the same; empty |
| `coolantTempDegC` (`std::optional<float>`) | no message, or the unit is silent; empty. Every raw value of CoolantTemp is valid, so the codec never rejects it |
| `unitSilent` | never unknown |

`shared_buffer::EEngineState` is separate from `comm::EEngineState`, the enum generated from the DBC: the shared buffer adds `kUnknown`, and readers do not depend on the ICD. The same pattern as `EBrakePedal` ([brakes and lighting design](brakes_and_lighting.md)).

## Each cycle

- `onMessage()` decodes ENGINE_STATUS with `comm::decode()` and keeps the last one. An invalid signal stays an empty `std::optional` (`SW_CODEC_003`).
- `onCycle()` publishes `SEngineUnitStatus` every cycle (`SW_ENG_001`): `unitSilent` from the base; the three values from the last message, or unknown as in the table above.
- `isFaultConditionPresent()` reads the status published in this cycle: `kEngineFaultReported` when `state` is `kFault` (`SW_ENG_004`), `kCoolantTempHigh` when `coolantTempDegC` is above `kCoolantTempHighDegC`, 110 °C (`SW_ENG_005`). `kImplausibleSpeed` when the engine is Off with a speed above 0 rpm, or Running at 0 rpm (`SW_ENG_007`, Warning). Unknown values are never a condition; the silence fault, Critical (`SW_ENG_003`), covers a silent unit.
- `onMessage()` also passes EngineBitStatus to the base with `reportPowerOnBit()`; an invalid value counts as Failed (`SW_ENG_006`).
- `onInit()` forgets the last message.

No other manager reads the engine status yet; the vehicle state manager reads its faults. `app::CCentralVehicleComputer` runs the engine manager first among the managers, as the first reporting manager (ADR 0002).

## Memory and threads

Only on the logic thread; no allocation in a cycle (`SW_ENG_002`). It holds references to the dispatcher and the status entry; their owner, `app::CCentralVehicleComputer`, holds them as members declared before the manager.

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_ENG_001` Engine unit status | `CEngineManager::onCycle()`, `toEngineState()` |
| `SW_ENG_002` No allocation | `CEngineManager` |
| `SW_ENG_003` Silent engine unit | `app::kFaultDefinitions` (U0100) |
| `SW_ENG_004` Engine fault reported | `isFaultConditionPresent()`, `kEngineFaultReported` |
| `SW_ENG_005` Coolant temperature high | `isFaultConditionPresent()`, `kCoolantTempHigh`, `kCoolantTempHighDegC` |
| `SW_ENG_006` Engine self-test | `onMessage()`, `toBitStatus()` |
| `SW_ENG_007` Implausible engine speed | `isFaultConditionPresent()`, `kImplausibleSpeed` |
