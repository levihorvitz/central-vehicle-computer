# 0014. Diagnostics: OBD-II services 03 and 04 over ISO-TP on the CAN bus

- **Status:** Accepted
- **Date:** 2026-12-02

## Context

A diagnostic tool must be able to read the stored DTCs (`SYS_DIAG_001`) and clear them (`SYS_DIAG_002`), and clearing must also release latched Critical faults (`SYS_FAULT_005`). The central computer is a node on the CAN bus, like the units, and in phase 3 it reads the car's own DTCs with OBD-II requests (`SYS_VEH_002`), which needs ISO-TP anyway.

## Decision

- The central computer answers diagnostic requests on the CAN bus as an OBD-II ECU: physical request identifier `0x7E5`, response `0x7ED` (ISO 15765-4).
- Services: `03` returns every stored DTC, with the count byte SAE J1979 uses on CAN; `04` clears the stored DTCs and every fault. Any other service gets the negative response `7F <service> 11`.
- Transport: ISO 15765-2 with normal addressing and 8-byte padded frames. Requests are single frames; long responses use first and consecutive frames with flow control (block size, separation time, 1 s N_Bs timeout).
- The server runs in the cycle, right after the receive dispatcher, and never waits: at most 8 consecutive frames per cycle, or one per cycle when the tool asks for a separation time.
- A command-line `diagnostic_tool` is the tester for development.

## Alternatives considered

- **A local socket or a file for the diagnostic tool.** Simpler, but not how a vehicle is diagnosed, and it would not exercise the ISO-TP code that phase 3 needs.
- **UDS (ISO 14229) services 19 and 14.** The modern standard, with more detail per DTC, but larger; OBD-II services 03 and 04 are what every generic scan tool speaks, and the requirements ask for nothing more.
- **Answering functional requests on `0x7DF`.** Every ECU on the car answers them; the central computer is not an emissions ECU, so it answers only its physical address.

## Consequences

- Any ISO-TP-capable tool on `vcan0` can read and clear the DTCs, and the ISO-TP code is shared with the phase 3 OBD-II client.
- In real-vehicle mode the bus component refuses to transmit on `0x7ED` (`SW_CAN_009`), so on the car the central computer is not diagnosable over the car's bus; diagnostics there go through the dashboard, later.
- The initiated self-test (`SYS_DIAG_003`) needs a way to command a unit's self-test and is decided with it.
