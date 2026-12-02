# Detailed design — Diagnostics

Requirements: `docs/requirements/sw_diagnostics.sdoc`, `SW_MGR_012`, `SW_HLT_006`. Architecture: [ADR 0013](../adr/0013-dtc-storage.md) (storage), [ADR 0014](../adr/0014-diagnostics-over-can.md) (diagnostic requests).

## Files

| File | Contents |
| --- | --- |
| `include/diagnostics/dtc.hpp` | `TDtcCode` (2-byte OBD-II DTC), `makeDtc()`, `formatDtc()`, `parseDtc()`, `SDtcRecord` |
| `include/app/dtc_assignments.hpp` | The DTC and description of every fault (`SW_DIAG_001`) |
| `include/diagnostics/dtc_store.hpp` | `CDtcStore` and `SDtcSnapshot` (32 records) |
| `include/diagnostics/dtc_recorder.hpp` | `CDtcRecorder`: stores the DTC of each fault that becomes active |
| `include/diagnostics/dtc_file.hpp` | `CDtcFile`: file format, atomic save, load; `crc32()` |
| `include/diagnostics/dtc_sink.hpp`, `dtc_writer.hpp` | `IDtcSink`; `CDtcWriter`, the writer thread |
| `include/diagnostics/wall_clock.hpp`, `system_wall_clock.hpp` | `IWallClock` (UTC milliseconds); `CSystemWallClock` |
| `include/diagnostics/iso_tp.hpp` | ISO 15765-2 frame types and helpers |
| `include/diagnostics/diagnostic_server.hpp` | `CDiagnosticServer`: services 03 and 04 on `0x7E5`/`0x7ED` |
| `include/diagnostics/diagnostic_client.hpp` | `CDiagnosticClient`, the tester side, for `diagnostic_tool` |
| `include/faults/fault_clearable.hpp` | `IFaultClearable`, implemented by `CManagerBase` and `CHealthMonitor` |
| `apps/diagnostic_tool/main.cpp` | `diagnostic_tool read|clear [interface]` |

Sources in `src/diagnostics/`, library `cvc_diagnostics`, namespace `cvc::diagnostics`.

## Data flow

```mermaid
flowchart LR
    MGR["Managers and health monitor<br/>SUnitFaults"] --> REC[CDtcRecorder]
    REC -- "add()" --> STORE[("CDtcStore")]
    REC -- "offer(), try_lock" --> WR["CDtcWriter<br/>(own thread)"]
    WR -- "save(): tmp, fsync, rename" --> FILE[("cvc_dtcs.txt")]
    TOOL["diagnostic_tool"] -- "0x7E5: 03 / 04" --> SRV[CDiagnosticServer]
    SRV -- "0x7ED: 43 ... / 44" --> TOOL
    SRV -- "read, clear()" --> STORE
    SRV -- "clearFaults()" --> MGR
```

## Cycle order

`main` registers: dispatcher, **diagnostic server**, health monitor, engine, brakes, vehicle state, lighting, **DTC recorder**. The server runs first, so a clear (service 04) makes the faults inactive before the managers publish them in that cycle. The recorder runs last, so it sees every fault published in the cycle.

## Storing DTCs

Each unit is added to the recorder with an `SUnitDtcs`: the DTC of its silence fault, of its power-on BIT fault, and of each bit of its fault table (`kNoDtc` for none). Each cycle the recorder compares each unit's `SUnitFaults` with the previous cycle's; every fault that went from inactive to active stores its DTC with `IWallClock::nowUtcMs()` (`SW_DIAG_002`). The store keeps one record per code (first time, last time, count); when full, new codes are counted and dropped (`SW_DIAG_003`).

When the store's version differs from the last one the writer accepted, the recorder offers a copy (`SW_DIAG_004`). `offer()` only `try_lock`s, so the logic thread never waits; a refused offer is repeated in the next cycle (`SW_DIAG_010`).

## The file

```
CVC-DTC 1
P0217 1733140000123 1733140005000 2
U0121 1733140001000 1733140001000 1
END b2940b8d
```

The writer formats it into a fixed 4 KB buffer, writes `<file>.tmp`, `fsync`s it, renames it over the file and `fsync`s the directory (ADR 0013). At start-up `main` loads it: a missing file means no DTCs; a damaged one (header, line format or CRC-32) is reported and not used (`SW_DIAG_005`). At shutdown the writer is stopped and the final content is written once more.

## Diagnostic requests

The server is an ISO-TP state machine with three states: idle, waiting for flow control, sending consecutive frames.

| Request (single frame on `0x7E5`) | Response on `0x7ED` |
| --- | --- |
| `01 03` | `43 <n> <DTC 1 high> <DTC 1 low> ...`; single frame up to 2 DTCs, else first frame + consecutive frames (`SW_DIAG_006`, `SW_DIAG_008`) |
| `01 04` | clears the store, calls `clearFaults()` on every component added with `addClearable()`, answers `44` (`SW_DIAG_007`) |
| other service | `7F <service> 11` (`SW_DIAG_009`) |

For a long response the server sends the first frame and waits up to 1 s for flow control: CTS sets the block size and STmin, WAIT restarts the timer, OVERFLOW or a timeout abandons the response. Consecutive frames go out at most 8 per cycle, or 1 per cycle when STmin is not 0, so the server never waits in the cycle (`SW_DIAG_010`). A request that arrives while a response is in progress is ignored.

## Clearing faults

`clearFaults()` resets every `CFaultDebouncer` of the component, latched Critical faults included (`SW_MGR_012`, `SW_HLT_006`); the power-on BIT result is kept. A condition still present confirms its fault again after 60 ms, and its DTC is stored again.

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_DIAG_001` DTC of every fault | `app::dtc`, `SUnitDtcs` in `main` |
| `SW_DIAG_002` Storing a confirmed fault | `CDtcRecorder::step()`, `CDtcStore::add()` |
| `SW_DIAG_003` Store capacity | `SDtcSnapshot::kCapacity`, `CDtcStore::notStored()` |
| `SW_DIAG_004` Persistence | `CDtcFile::save()`, `load()`, `CDtcWriter`, `CDtcRecorder::step()` |
| `SW_DIAG_005` Damaged storage | `CDtcFile::parse()`, `ELoadResult::kCorrupted`, `main` |
| `SW_DIAG_006` Reading DTCs | `CDiagnosticServer::handleRequest()` |
| `SW_DIAG_007` Clearing DTCs | `CDiagnosticServer::handleRequest()`, `IFaultClearable` |
| `SW_DIAG_008` Long responses | `CDiagnosticServer::startResponse()`, `handleFlowControl()`, `sendConsecutiveFrames()` |
| `SW_DIAG_009` Unsupported request | `CDiagnosticServer::handleRequest()` |
| `SW_DIAG_010` No waiting in the cycle | `CDtcWriter::offer()`, `CDiagnosticServer::sendConsecutiveFrames()` |
| `SW_MGR_012` Clearing faults | `CManagerBase::clearFaults()` |
| `SW_HLT_006` Clearing faults | `CHealthMonitor::clearFaults()` |
