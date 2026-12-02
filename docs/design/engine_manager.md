# Detailed design — Engine manager

Requirements: `docs/requirements/sw_engine_manager.sdoc`. The manager derives from `CManagerBase` ([manager base design](manager_base.md)), which takes ENGINE_STATUS from the dispatcher, checks its E2E protection and detects a silent engine unit.

This version publishes the engine unit's status. Engine faults (a high coolant temperature, the engine reporting a fault) come with the fault handling (#24, #25).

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
- `onInit()` forgets the last message.

No other manager reads the engine status yet; the Vehicle State Manager (#27) and the fault handling will. `main` runs the engine manager first among the managers, as the first reporting manager (ADR 0002).

## Memory and threads

Only on the logic thread; no allocation in a cycle (`SW_ENG_002`). It holds references to the dispatcher and the status entry; their owners in `main` must outlive it.

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_ENG_001` Engine unit status | `CEngineManager::onCycle()`, `toEngineState()` |
| `SW_ENG_002` No allocation | `CEngineManager` |
