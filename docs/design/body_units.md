# Detailed design — Battery, doors and air conditioning managers

Three managers for the body units, built on the [manager base](manager_base.md) like the engine, brakes and lighting managers. Requirements: `docs/requirements/sw_battery_manager.sdoc` (`SW_BAT_*`), `sw_doors_manager.sdoc` (`SW_DOR_*`), `sw_air_conditioning_manager.sdoc` (`SW_AC_*`). Messages: BATTERY_STATUS (`0x320`), DOOR_STATUS (`0x330`), AC_STATUS (`0x340`) and AC_COMMAND (`0x230`), ICD 1.3.0.

| Manager | Kind | Reads | Publishes / sends |
| --- | --- | --- | --- |
| `CBatteryManager` | reporting | BATTERY_STATUS | `SBatteryUnitStatus`: voltage, or unknown |
| `CDoorsManager` | reporting, after brakes | DOOR_STATUS; the vehicle speed in `SBrakeUnitStatus` | `SDoorUnitStatus`: open doors as bits, or unknown |
| `CAirConditioningManager` | reacting, after the vehicle state manager | AC_STATUS; vehicle state, engine state, battery voltage | AC_COMMAND every cycle |

The vehicle speed comes from the brake unit: the ABS measures the wheel speeds, so BRAKE_STATUS carries VehicleSpeed (`SW_BRK_007`).

## Faults

| Manager | Fault | Condition | Severity |
| --- | --- | --- | --- |
| Battery | silence / self-test | unit silent / self-test Failed or not Passed in 1 s | Warning |
| Battery | `kVoltageLow` | below 11.8 V | Warning |
| Battery | `kVoltageHigh` | above 15.0 V | Degraded |
| Doors | silence / self-test | | Warning |
| Doors | `kDoorOpenWhileMoving` | a door open and the speed above 5 km/h | Warning |
| Air conditioning | silence / self-test | | Warning |
| Air conditioning | `kCompressorNotAllowed` | the compressor on while AC_COMMAND does not allow it | Warning |

None of these units makes the car unsafe when it is lost, so their silence and self-test faults are Warnings; only a battery overvoltage, which damages the electronics, moves the vehicle to Limited. An unknown value is never a fault condition: the silence fault of the unit that should report it stands for it.

## Load shedding

The air conditioning manager allows the compressor only in Normal, with the engine Running and the battery known and at least 12.0 V (`SW_AC_001`). This is what the A/C unit does in Limited and Safe: it stops, so that the electrical and engine load goes to what keeps the car safe. Anything unknown sheds the load. The unit may still keep its compressor off while allowed (the driver's switch, a cool cabin), so only "on while not allowed" is a fault (`SW_AC_004`).

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_BAT_001` Battery status | `CBatteryManager::onCycle()` |
| `SW_BAT_002` Battery unit silent | `CBatteryManager::kSilenceSeverity` |
| `SW_BAT_003` Voltage low | `CBatteryManager::isFaultConditionPresent()` |
| `SW_BAT_004` Voltage high | `CBatteryManager::isFaultConditionPresent()` |
| `SW_BAT_005` Self-test | `CBatteryManager::onMessage()` |
| `SW_DOR_001` Door status | `CDoorsManager::onCycle()` |
| `SW_DOR_002` Door unit silent | `CDoorsManager::kSilenceSeverity` |
| `SW_DOR_003` Door open while moving | `CDoorsManager::isFaultConditionPresent()` |
| `SW_DOR_004` Self-test | `CDoorsManager::onMessage()` |
| `SW_AC_001` Compressor allowed | `CAirConditioningManager::compressorAllowed()` |
| `SW_AC_002` AC_COMMAND every cycle | `CAirConditioningManager::onCycle()`, `comm::CMessageSender` |
| `SW_AC_003` A/C unit silent | `CAirConditioningManager::kSilenceSeverity` |
| `SW_AC_004` Compressor not allowed | `CAirConditioningManager::isFaultConditionPresent()` |
| `SW_AC_005` Self-test | `CAirConditioningManager::onMessage()` |
| `SW_BRK_007` Vehicle speed | `CBrakesManager::onCycle()` |
