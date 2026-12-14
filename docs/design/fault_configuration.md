# Detailed design — Fault configuration

Requirements: `docs/requirements/sw_fault_configuration.sdoc`, `SW_HLT_007`, `tool_fault_table_generator.sdoc`. Architecture: [ADR 0023](../adr/0023-fault-configuration-file.md), [ADR 0024](../adr/0024-fault-table-generated-from-xml.md).

The managers and the health monitor decide when the condition of a fault is present. How serious the fault is comes from the fault configuration: a table of defaults in the code, which a file read at start-up can change.

## Files

| File | Contents |
| --- | --- |
| `config/faults.xml` | The one source of every fault: DTC, description, default and minimum severity, requirement |
| `tools/fault_table_generator/` | Generates the next three files from `config/faults.xml` (ADR 0024) |
| `include/app/dtc_assignments.hpp` | Generated: the DTC constant and description of every fault |
| `include/app/fault_table.hpp` | Generated: `kFaultDefinitions`, every configurable fault by DTC, with its default and minimum severity; `kInvalidConfigurationSeverity` |
| `include/diagnostics/fault_configuration.hpp`, `src/diagnostics/fault_configuration.cpp` | `CFaultConfiguration`: loads and checks a file, holds the severity of every configurable fault |
| `include/diagnostics/checksummed_text.hpp`, `src/diagnostics/checksummed_text.cpp` | CRC-32, the END line and reading a small file; shared with the DTC file (`CDtcFile`) |
| `include/faults/unit_fault_severities.hpp` | `SUnitFaultSeverities`: the silence, self-test and fault severities of one source |
| `config/faults.cfg` | Generated: the configuration of the repository, every default (`SW_CFG_005`) |
| `scripts/update_checksum.py` | Writes the END line of a file edited by hand |

## File format

```
CVC-FAULTS 1
# Lost communication with ABS control module (at least Critical)
U0121 Critical
# ABS fault reported
C1001 Degraded
...
END 4cc63c2e
```

- One line `<DTC> <severity>` for every configurable fault, in any order. The severity is `Info`, `Warning`, `Degraded` or `Critical`.
- Lines starting with `#` are comments.
- The last line is `END` and the CRC-32 of everything before it, as in the DTC file (ADR 0013).

## Loading

`CFaultConfiguration` is built from `kFaultDefinitions`: every severity starts as its default. `load(path)` reads the file into a fixed buffer of 4 KB and calls `apply()`, which checks the whole text before it changes anything (`SW_CFG_002`):

| Rejected when | `EConfigurationError` |
| --- | --- |
| the file cannot be read, or is larger than 4 KB | `kUnreadable` |
| the first line is not `CVC-FAULTS 1` | `kWrongHeader` |
| the END line is missing or its CRC does not match | `kWrongChecksum` |
| a line is not `<DTC> <severity>` | `kMalformedLine` |
| a DTC that is not in `kFaultDefinitions` | `kUnknownFault` |
| a DTC listed twice | `kDuplicateFault` |
| a severity that does not exist | `kUnknownSeverity` |
| a severity below the fault's minimum (`SW_CFG_004`) | `kBelowMinimum` |
| a configurable fault not listed | `kMissingFault` |

`error()` and `errorLine()` tell the reason and the line; the central computer prints them.

## Start-up

In `app::CCentralVehicleComputer::startUp()`, after the stored DTCs and before the tasks are initialised (`SW_CFG_003`):

1. `loadFaultConfiguration()`: no file, the defaults; a rejected file, the defaults, a warning and `CHealthMonitor::reportInvalidConfiguration()`, which makes P0602 a Warning fault for the rest of the run (`SW_HLT_007`).
2. `setFaultSeverities()`: for each fault source (`SFaultSource`), the severity of each of its faults, looked up by the DTC that `detail::unitDtcs()` gives it, is passed to the manager's or the health monitor's `setFaultSeverities()`.

A manager or the health monitor whose severities were not set fails `init()`, and the severities cannot change once it is initialised.

## Minimum severities

| Fault | DTC | Default | Minimum |
| --- | --- | --- | --- |
| Engine unit silent | U0100 | Critical | Critical |
| Engine unit self-test failed | P1002 | Critical | Critical |
| Brake unit silent | U0121 | Critical | Critical |
| Brake unit self-test failed | C1002 | Critical | Critical |
| Every other configurable fault | | as its requirement | Info |

The minimum is in `kFaultDefinitions`, in the code, so a file changed in the field cannot lower it.

## Changing a default, or adding a fault

1. Edit `config/faults.xml`: a fault is one `<fault>` element, in its unit.
2. Run `PYTHONPATH=tools python3 -m fault_table_generator`. It checks the XML and writes `dtc_assignments.hpp`, `fault_table.hpp` and `faults.cfg`; on an error it names the fault and writes nothing.
3. For a new fault, give it its place in the manager (`app/detail/unit_fault_dtcs.cpp`) and the code that detects it.
4. Commit the XML with the three generated files; CI fails if they differ from the generator's output.

## Changing a severity on a delivered system

1. Edit the line in the installed `faults.cfg`, the file given as the third argument.
2. `scripts/update_checksum.py <file>` writes the new END line.
3. Start the central computer: it prints `Loaded the fault configuration from <file>`, or why the file was rejected.

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_CFG_001` Configured severity | `CFaultConfiguration::apply()`, `severityOf()`; `app::kFaultDefinitions` |
| `SW_CFG_002` Default severities | `CFaultConfiguration` (constructor, `apply()` whole or nothing) |
| `SW_CFG_003` Loaded at start-up | `app::CCentralVehicleComputer::loadFaultConfiguration()`, `setFaultSeverities()`; `CManagerBase::setFaultSeverities()`, `CHealthMonitor::setFaultSeverities()` |
| `SW_CFG_004` Minimum severity | `SFaultDefinition::minimumSeverity`, `apply()` |
| `SW_CFG_005` Shipped configuration | `config/faults.cfg`, `FaultTableTest.TheShippedConfigurationHoldsTheDefaults` |
