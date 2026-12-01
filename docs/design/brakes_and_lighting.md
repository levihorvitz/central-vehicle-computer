# Detailed design — Brakes and lighting managers

Requirements: `docs/requirements/sw_brakes_manager.sdoc`, `docs/requirements/sw_lighting_manager.sdoc`. Both managers derive from `CManagerBase` ([manager base design](manager_base.md)).

This version covers the brake lights chain: brake pedal on BRAKE_STATUS, brake lights request on LIGHT_COMMAND.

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

`main` registers the tasks in this order: dispatcher, brakes manager, lighting manager. The lighting manager therefore reads the brake unit status of the same cycle (`SW_LGT_001`).

## Brakes manager

- `onMessage()` decodes BRAKE_STATUS with `comm::decode()` and keeps the last one.
- `onCycle()` publishes `SBrakeUnitStatus` every cycle (`SW_BRK_001`): `unitSilent` from the base, and `pedal` as `kPressed` or `kReleased`, or `kUnknown` before the first accepted message or while the unit is silent.
- `onInit()` forgets the last message.

`SBrakeUnitStatus` is a status entry, not an event (ADR 0003): only the latest pedal state matters.

## Lighting manager

- `onCycle()` sends LIGHT_COMMAND every cycle (`SW_LGT_003`): `BrakeLightsRequest` is off only when the pedal is `kReleased`; pressed, unknown, or no status published yet turns it on (`SW_LGT_001`, `SW_LGT_002`).
- The frame is built with `comm::encode()` and protected with its own `CE2eSender`, then sent directly from the logic thread (`SW_CANRX_011`, no transmit queue).
- A failed send is counted in `failedSends()`; `kInterfaceLost` also marks the shared `CInterfaceStatus` as lost (`SW_LGT_004`). There is no retry: the next cycle sends again.
- `onMessage()` does nothing yet: the base already checks LIGHT_STATUS and detects a silent lighting unit, and the content is used by the fault handling later.
- `onInit()` restarts the E2E counter of LIGHT_COMMAND and zeroes the failed-send count.

## Memory and threads

Both managers run only on the logic thread and allocate nothing in a cycle (`SW_BRK_002`, `SW_LGT_005`). They hold references to the dispatcher, the status entry, the bus and the interface status; their owners in `main` must outlive them.

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_BRK_001` Brake unit status | `CBrakesManager::onCycle()` |
| `SW_BRK_002` No allocation | `CBrakesManager` |
| `SW_LGT_001` Brake lights follow the pedal | `CLightingManager::brakeLightsRequested()` |
| `SW_LGT_002` Unknown pedal | `CLightingManager::brakeLightsRequested()` |
| `SW_LGT_003` Command every cycle | `CLightingManager::onCycle()`, `sendCommand()` |
| `SW_LGT_004` Failed send | `CLightingManager::sendCommand()`, `failedSends()` |
| `SW_LGT_005` No allocation | `CLightingManager` |
