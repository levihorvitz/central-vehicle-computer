# Detailed design — Brakes and lighting managers

Requirements: `docs/requirements/sw_brakes_manager.sdoc`, `docs/requirements/sw_lighting_manager.sdoc`. Both managers derive from `CManagerBase` ([manager base design](manager_base.md)).

This version covers the brake lights chain (brake pedal on BRAKE_STATUS, brake lights request on LIGHT_COMMAND) and the faults of both units ([fault handling design](fault_handling.md)).

## Files

| File | Contents |
| --- | --- |
| `include/shared_buffer/brake_unit_status.hpp` | `SBrakeUnitStatus` and `EBrakePedal`, the brake unit status in the shared buffer |
| `include/managers/brakes_manager.hpp`, `src/managers/brakes_manager.cpp` | `CBrakesManager` |
| `include/managers/lighting_manager.hpp`, `src/managers/lighting_manager.cpp` | `CLightingManager` |

## Data flow in one cycle

```mermaid
flowchart LR
    RX[CCanRxDispatcher] -- BRAKE_STATUS --> BRK[CBrakesManager]
    BRK -- publish --> BUF[("Brake unit status entry")]
    BUF -- read --> LGT[CLightingManager]
    RX -- LIGHT_STATUS --> LGT
    LGT -- LIGHT_COMMAND --> BUS([ICanBus])
```

`app::CCentralVehicleComputer` registers the tasks in this order: dispatcher, brakes manager, lighting manager. The lighting manager therefore reads the brake unit status of the same cycle (`SW_LGT_001`).

## Brakes manager

- `onMessage()` decodes BRAKE_STATUS with `comm::decode()` and keeps the last one.
- `onCycle()` publishes `SBrakeUnitStatus` every cycle (`SW_BRK_001`): `unitSilent` from the base, and `pedal` as `kPressed` or `kReleased`, or `kUnknown` before the first accepted message or while the unit is silent.
- `isFaultConditionPresent()`, only while the unit is reporting: `kAbsFault` when the last accepted message reports AbsFault (`SW_BRK_004`); `kImplausiblePressure` when the pedal is pressed below 1 bar or released above 5 bar (`SW_BRK_006`, Warning). The silence fault is Critical (`SW_BRK_003`).
- `onMessage()` passes BrakeBitStatus to the base with `reportPowerOnBit()` (`SW_BRK_005`).
- `onInit()` forgets the last message.

`SBrakeUnitStatus` is a status entry, not an event (ADR 0003): only the latest pedal state matters.

## Lighting manager

- `onCycle()` sends LIGHT_COMMAND every cycle (`SW_LGT_003`): `BrakeLightsRequest` is off only when the pedal is `kReleased`; pressed, unknown, or no status published yet turns it on (`SW_LGT_001`, `SW_LGT_002`).
- The frame is built, protected and sent by a `comm::CMessageSender<SLightCommand>`: `comm::encode()`, then its own E2E counter and CRC, then sent directly from the logic thread (`SW_CANRX_011`, no transmit queue). The vehicle state and dashboard managers send the same way.
- A failed send is counted in `failedSends()`; `kInterfaceLost` also marks the shared `CInterfaceStatus` as lost (`SW_LGT_004`). There is no retry: the next cycle sends again.
- `onMessage()` decodes LIGHT_STATUS and keeps the last one.
- `isFaultConditionPresent()`, only while the unit is reporting: `kBrakeLightBulbFault` when the last accepted message reports BrakeLightBulbFault (`SW_LGT_007`); `kCommandNotFollowed` when it reports the brake lights in a state other than the last request (`SW_LGT_009`). The unit reports a new command one or two cycles later, inside the 60 ms confirmation. The silence fault is Degraded (`SW_LGT_006`).
- `onMessage()` passes LightBitStatus to the base with `reportPowerOnBit()` (`SW_LGT_008`).
- `onInit()` restarts the E2E counter of LIGHT_COMMAND, zeroes the failed-send count and forgets the last LIGHT_STATUS.

## Memory and threads

Both managers run only on the logic thread and allocate nothing in a cycle (`SW_BRK_002`, `SW_LGT_005`). They hold references to the dispatcher, the status entry, the bus and the interface status; their owner, `app::CCentralVehicleComputer`, holds them as members declared before the managers.

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_BRK_001` Brake unit status | `CBrakesManager::onCycle()` |
| `SW_BRK_002` No allocation | `CBrakesManager` |
| `SW_BRK_003` Silent brake unit | `CBrakesManager::kSilenceSeverity` |
| `SW_BRK_004` ABS fault | `CBrakesManager::isFaultConditionPresent()`, `kAbsFault` |
| `SW_BRK_005` Brake unit self-test | `CBrakesManager::onMessage()` |
| `SW_BRK_006` Implausible brake pressure | `CBrakesManager::isFaultConditionPresent()`, `kImplausiblePressure` |
| `SW_LGT_001` Brake lights follow the pedal | `CLightingManager::brakeLightsRequested()` |
| `SW_LGT_002` Unknown pedal | `CLightingManager::brakeLightsRequested()` |
| `SW_LGT_003` Command every cycle | `CLightingManager::onCycle()`, `sendCommand()`, `comm::CMessageSender` |
| `SW_LGT_004` Failed send | `comm::CMessageSender::send()`, `failedSends()` |
| `SW_LGT_005` No allocation | `CLightingManager` |
| `SW_LGT_006` Silent lighting unit | `CLightingManager::kSilenceSeverity` |
| `SW_LGT_007` Brake light bulb fault | `CLightingManager::isFaultConditionPresent()`, `kBrakeLightBulbFault` |
| `SW_LGT_008` Lighting unit self-test | `CLightingManager::onMessage()` |
| `SW_LGT_009` Command not followed | `CLightingManager::isFaultConditionPresent()`, `kCommandNotFollowed` |
