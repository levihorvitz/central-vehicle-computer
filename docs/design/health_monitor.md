# Detailed design — Health monitor

Requirements: `docs/requirements/sw_health_monitor.sdoc`. The continuous BIT of the central computer itself ([fault handling design](fault_handling.md)).

## Files

| File | Contents |
| --- | --- |
| `include/managers/health_counters.hpp` | `IHealthCounters`: overruns, received frames lost, interface lost, bus-off |
| `include/managers/system_health_counters.hpp`, `src/managers/system_health_counters.cpp` | `CSystemHealthCounters`, over the scheduler, the bus, the receive thread and the interface status |
| `include/managers/health_monitor.hpp`, `src/managers/health_monitor.cpp` | `CHealthMonitor` |

`CHealthMonitor` is a `core::ITask` that reads `IHealthCounters`; tests give it a fake, `app::CCentralVehicleComputer` gives it `CSystemHealthCounters`. Namespace `cvc::managers`.

## Each cycle

1. At the end of each 1 s window, compare the counters with their values at the window's start: overruns grew by 5 or more → overrun condition; frames lost grew → loss condition. Each condition holds until the next window ends.
2. Update one `CFaultDebouncer` per fault with its condition (`SW_FLT_002` to `SW_FLT_004`).
3. Publish `SUnitFaults`, with `powerOnBitPassed` true (`SW_HLT_004`).

| Fault | Condition | Severity | Requirement |
| --- | --- | --- | --- |
| 0 `kInterfaceLost` | interface status Lost | Critical (latched) | `SW_HLT_001` |
| 1 `kOverruns` | 5 or more overruns in the last window | Degraded | `SW_HLT_002` |
| 2 `kReceiveLosses` | a frame lost by the bus or the receive thread in the last window | Warning | `SW_HLT_003` |
| 3 `kInvalidConfiguration` | the fault configuration file was rejected at start-up (`reportInvalidConfiguration()`) | Warning, not configurable | `SW_HLT_007` |
| 4 `kBusOff` | the bus is bus-off (`ICanBus::isBusOff()`, [ADR 0025](../adr/0025-can-bus-off.md)) | Critical (latched) | `SW_HLT_008` |

The severities above are the defaults; they come from the fault configuration through `setFaultSeverities()`, called by the owner before `init()` ([fault configuration](fault_configuration.md), ADR 0023). `init()` fails without them.

`init()` takes the current counters as the start of the first window, so counts from before do not become faults.

`app::CCentralVehicleComputer` registers the health monitor right after the dispatcher, before the unit managers, and adds its faults to the vehicle state manager like a unit's.

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_HLT_001` CAN interface lost | `step()`, `kInterfaceLost` |
| `SW_HLT_002` Repeated overruns | `updateWindow()`, `kMaxOverrunsPerWindow` |
| `SW_HLT_003` Received frames lost | `updateWindow()`, `CSystemHealthCounters::receiveLosses()` |
| `SW_HLT_004` Health faults published | `step()` |
| `SW_HLT_005` No allocation while running | `CHealthMonitor` |
| `SW_HLT_006` Clearing faults | `step()`, `resetFaults()` |
| `SW_HLT_007` Rejected fault configuration | `reportInvalidConfiguration()`, `kInvalidConfiguration`; `app::kInvalidConfigurationSeverity` |
| `SW_HLT_008` CAN bus-off | `step()`, `kBusOff`, `CSystemHealthCounters::busOff()` |
