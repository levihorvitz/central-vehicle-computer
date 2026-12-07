# Detailed design — Vehicle state manager

Requirements: `docs/requirements/sw_vehicle_state_manager.sdoc`. Architecture: [ADR 0002](../adr/0002-template-method-managers.md), [ADR 0009](../adr/0009-manager-initialization.md). Input: the unit faults of the [fault handling](fault_handling.md).

## Files

| File | Contents |
| --- | --- |
| `include/shared_buffer/vehicle_state.hpp` | `EVehicleState`: Starting, Normal, Limited, Safe |
| `include/managers/vehicle_state_manager.hpp`, `src/managers/vehicle_state_manager.cpp` | `CVehicleStateManager` |
| `include/app/system_config.hpp` | `kVehicleStartupTime` (1080 ms) |

`CVehicleStateManager` is a `core::ITask`, not a `CManagerBase`: it has no unit and no status message of its own. Namespace `cvc::managers`.

## Usage

```cpp
CVehicleStateManager vehicle(clock, vehicleState, bus, interfaceStatus);
vehicle.addUnit(healthFaults);    // up to kMaxUnits (8), before the first step() (SW_VSM_006)
vehicle.addUnit(engineFaults);
vehicle.addUnit(brakeFaults);
vehicle.addUnit(lightingFaults);
vehicle.init();                   // starts the start-up time (ADR 0009)
scheduler.registerTask(vehicle);  // after the reporting managers, before the reacting ones
```

## Each cycle

1. Take the highest severity of the active faults over every unit (`SUnitFaults::highestSeverity`).
2. Decide (`SW_VSM_001`, `SW_VSM_002`):

| Highest active severity | State |
| --- | --- |
| Critical | Safe |
| Degraded | Limited |
| Warning, Info or none, a unit has not passed its power-on BIT, less than `kVehicleStartupTime` after `init()` | Starting |
| Warning, Info or none, otherwise | Normal |

3. Publish the state to the shared buffer (`SW_VSM_003`).
4. Encode VEHICLE_STATE, protect it with its own `CE2eSender`, and send it from the logic thread (`SW_VSM_004`). A failed send is counted; `kInterfaceLost` also marks the interface status as lost.

The state is decided again from the faults in every cycle; there is no transition table to get out of step with the faults. The behaviour the system requirements ask for follows from the fault handling: Limited is left once no Degraded fault is active, 1 s after its condition ended (`SW_FLT_003`), and Safe lasts until a restart, because a Critical fault latches (`SW_FLT_004`).

## Start-up

The state is Starting until every unit has reported its power-on BIT passed (`SW_MGR_011`, ADR 0009, ADR 0012); the health monitor always reports passed. An initiated self-test later does not bring Starting back: `powerOnBitPassed` stays set while the unit reports Running (ADR 0016). A unit has `kUnitStartupTime` (1 s) after `init()` to report and pass (`SW_MGR_005`, `SW_MGR_011`). A unit that has not is a silence or self-test fault condition at 1 s, an active fault at 1060 ms, and, for the lighting and air conditioning managers, which run after the vehicle state manager, seen one cycle later. So Starting lasts at most `kVehicleStartupTime` = 1000 + 60 + 20 ms; from then on the faults decide the state. A Degraded or Critical fault that is active earlier decides the state at once.

## Timing

The engine and brakes managers run before the vehicle state manager, so their faults change the state in the cycle in which they become active; the lighting manager runs after it, so its faults change the state one cycle later. Either way the state is decided and sent within 40 ms of the fault being confirmed (`SYS_STATE_002`, `SYS_STATE_003`).

## Memory and threads

Only on the logic thread; no allocation in `step()` (`SW_VSM_005`): the units are a fixed array of pointers to status entries. The entries, the bus and the interface status are owned by `app::CCentralVehicleComputer` and outlive the manager.

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_VSM_001` Vehicle state from the active faults | `decide()` |
| `SW_VSM_002` Start-up | `decide()`, `init()`, `kVehicleStartupTime` |
| `SW_VSM_003` Vehicle state published | `step()` |
| `SW_VSM_004` VEHICLE_STATE every cycle | `step()`, `comm::CMessageSender`, `failedSends()` |
| `SW_VSM_005` No allocation while running | `CVehicleStateManager` |
| `SW_VSM_006` Units | `addUnit()`, `kMaxUnits` |
