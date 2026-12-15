# Detailed design — Manager base

Requirements: `docs/requirements/sw_manager_base.sdoc`. Architecture: [ADR 0002](../adr/0002-template-method-managers.md), [ADR 0020](../adr/0020-task-initialization.md), [ADR 0010](../adr/0010-fault-timing.md).

This version covers the unit's status message, its E2E check, silence detection and the unit's faults ([fault handling design](fault_handling.md)). BIT comes later.

## Files

| File | Contents |
| --- | --- |
| `include/managers/manager_base.hpp` | `CManagerBase`, the abstract base of every manager |
| `src/managers/manager_base.cpp` | Its implementation |
| `include/app/system_config.hpp` | `kUnitSilenceTime` (70 ms), `kUnitStartupTime` (1 s) |

All production code is in the namespace `cvc::managers`.

## Template method

`step()` is `final`, so every manager runs the same sequence (`SW_MGR_001`):

1. Take every waiting frame of the unit's status message from `CCanRxDispatcher`.
2. For each frame: a DLC other than 8 counts as corrupted; otherwise `CE2eReceiver::check()` decides. Corrupted and repeated frames are counted and dropped (`SW_MGR_003`); a frame after lost messages adds to the lost count and is accepted (`SW_MGR_004`).
3. For each accepted frame: record its receive timestamp and call `onMessage(payload)`.
4. Set the silent flag: at least `kUnitSilenceTime` (70 ms) since the last accepted timestamp, or, if no message has been accepted since `init()`, at least `kUnitStartupTime` (1 s) since `init()` (`SW_MGR_005`, `SW_MGR_006`).
5. Call `onCycle()` once.
6. Check every fault of the manager and publish the unit's faults (`SW_MGR_009`, `SW_MGR_010`; [fault handling design](fault_handling.md)).

A derived manager implements four private virtual hooks (non-virtual interface idiom):

| Hook | Called | Typical work |
| --- | --- | --- |
| `onInit()` | from `init()` | reset unit state; return `false` if it cannot start |
| `onMessage(payload)` | step 3, once per accepted message | `comm::decode()` into `lastMessage_`; `reportBitStatus()` with the unit's BitStatus |
| `onCycle()` | step 5, once per cycle | publish status to the shared buffer, react, send |
| `isFaultConditionPresent(i)` | step 6, once per fault | whether the condition of fault i of the fault table is present |

Inside `onCycle()` the derived manager reads `isUnitSilent()` and the counts, which are already updated for this cycle. `hasAcceptedMessage()` tells whether `lastMessage_` holds a message at all: a unit's values count only when it is true and the unit is not silent. A manager that publishes a status keeps it in `unitStatus_`, which its fault conditions read.

## Initialisation

`init()` (`SW_MGR_002`, `SW_MGR_007`):

1. Registers the status identifier with the dispatcher, the first time only; a later `init()` keeps the registration.
2. Discards frames waiting from before, restarts the E2E check, zeroes the counts, makes every fault inactive, and takes `clock.now()` as the start of the silence measurement.
3. Calls `onInit()`.

`app::CCentralVehicleComputer` registers the dispatcher with the scheduler before every manager, and calls `init()` on every task before `run()` (ADR 0020). `step()` before a successful `init()` is a programming error, caught by an `assert`.

## Silence timing

Before the first message, a unit has `kUnitStartupTime` (1 s), because units start at different moments; a unit that starts a little later than the central computer must not become a (latched) fault. After that, silence is measured from the frame's receive timestamp, which comes from the same `IClock` as the scheduler (`SW_CAN_012`), not from the time the manager processed it. Checked once per cycle, silence is reported at most 70 + 20 + 1 = 91 ms after the last valid message, within the 100 ms of `SYS_MON_002` (ADR 0008).

## Memory and threads

- Only on the logic thread. No allocation in `step()` (`SW_MGR_008`): frames are copied into a local `SReceivedFrame`, and the state is plain members.
- The base holds references to the clock and the dispatcher; their owners must outlive it. Copy and move are deleted.

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_MGR_001` Cycle sequence | `step()` |
| `SW_MGR_002` Initialisation | `init()` |
| `SW_MGR_003` Rejected messages | `handleFrame()`, `corruptedMessages()`, `repeatedMessages()` |
| `SW_MGR_004` Lost messages | `handleFrame()`, `lostMessages()` |
| `SW_MGR_005` Silent unit | `step()` step 4, `kUnitSilenceTime`, `isUnitSilent()` |
| `SW_MGR_006` End of silence | `step()` step 4 |
| `SW_MGR_007` Initialising again | `init()` |
| `SW_MGR_008` No allocation while running | `step()` |
| `SW_MGR_009` Unit faults | constructor, `updateFaults()` |
| `SW_MGR_010` Unit faults published | `updateFaults()` |
| `SW_MGR_011` Power-on BIT | `reportPowerOnBit()`, `updateFaults()` |
