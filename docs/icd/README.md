# Interface Control Document (ICD)

`icd/central_vehicle_computer.dbc` is the communication matrix of the system: every message on the CAN bus, who sends it, who receives it, how often, and the layout of every signal. It is the contract between the central computer, the vehicle units, the simulated car and the dashboard.

## Rules

- The DBC file is the single source of truth. Code that encodes or decodes messages is generated from it or checked against it, never written from memory.
- Every change starts as a change request: a GitHub issue titled `CR: <summary>`, stating what changes, why, and which units are affected. Both developers agree in the issue before the pull request is opened.
- The pull request changes the DBC file and bumps its `VERSION`, and needs the approval of both developers.
- CI checks every change with `cantools`: the file must load, no signals may overlap, and every signal must fit in its message.

## Versioning

The `VERSION` line in the DBC file follows semantic versioning:

| Change | Version part | Example |
| --- | --- | --- |
| A signal or message is removed, moved, resized or rescaled, or a message ID is changed | Major | `0.1.0` to `1.0.0` |
| A new message or a new signal in free bits | Minor | `0.1.0` to `0.2.0` |
| Comments or attributes only | Patch | `0.1.0` to `0.1.1` |

A major change breaks every receiver of the affected message, so its change request lists them all.

## Conventions

- 500 kbit/s, standard 11-bit IDs, little-endian (Intel) signals.
- Lower IDs win arbitration, so IDs are grouped by criticality, not by sender: `0x1xx` for the brake lights chain (BRAKE_STATUS, LIGHT_COMMAND), `0x2xx` for vehicle state, control and driver warnings (VEHICLE_STATE, DASHBOARD_STATUS, AC_COMMAND, BIT_REQUEST), `0x3xx` for monitoring (ENGINE_STATUS, LIGHT_STATUS, BATTERY_STATUS, DOOR_STATUS, AC_STATUS).
- Every message reserves the alive counter and the CRC in bytes 6 and 7 (ADR 0007).

## Tools

```bash
pipx install cantools
cantools dump icd/central_vehicle_computer.dbc
```

`cantools dump` prints every message with a diagram of its bit layout. The DBC file is plain text and can be edited directly, or in a graphical editor such as SavvyCAN or the Kvaser Database Editor.

## Diagnostics

Diagnostic requests are not in the DBC: they are ISO-TP messages, not signals (ADR 0014).

| Identifier | Sender | Content |
| --- | --- | --- |
| `0x7E5` | Diagnostic tool | Request to the central computer: OBD-II service `03` (read DTCs) or `04` (clear DTCs), or UDS service `31` routine `0x0201`–`0x0206` (a unit's self-test, ADR 0016); flow control frames |
| `0x7ED` | Central computer | Response; long responses as ISO-TP first and consecutive frames |

Both are in the OBD-II diagnostic range `0x7DF`–`0x7EF` of ISO 15765-4, outside the IDs the units use. The DTCs are listed in `docs/requirements/sw_diagnostics.sdoc`.
