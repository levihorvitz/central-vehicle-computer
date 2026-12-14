# Detailed design — Diagnostics

Requirements: `docs/requirements/sw_diagnostics.sdoc`, `SW_MGR_012`, `SW_HLT_006`. Architecture: [ADR 0013](../adr/0013-dtc-storage.md) (storage), [ADR 0014](../adr/0014-diagnostics-over-can.md) (diagnostic requests).

## Files

| File | Contents |
| --- | --- |
| `include/diagnostics/dtc.hpp` | `TDtcCode` (2-byte OBD-II DTC), `makeDtc()`, `formatDtc()`, `parseDtc()`, `SDtcRecord` |
| `include/app/dtc_assignments.hpp` | The DTC and description of every fault (`SW_DIAG_001`) |
| `include/app/detail/unit_fault_dtcs.hpp` | The DTC of each fault of each unit, by fault index (`SUnitDtcs`), for `CCentralVehicleComputer` |
| `include/diagnostics/dtc_store.hpp` | `CDtcStore` and `SDtcSnapshot` (32 records) |
| `include/diagnostics/dtc_recorder.hpp` | `CDtcRecorder`: stores the DTC of each fault that becomes active |
| `include/diagnostics/dtc_file.hpp` | `CDtcFile`: file format, atomic save, load; `crc32()` |
| `include/diagnostics/dtc_sink.hpp`, `dtc_writer.hpp` | `IDtcSink`; `CDtcWriter`, the writer thread |
| `include/diagnostics/wall_clock.hpp`, `system_wall_clock.hpp` | `IWallClock` (UTC milliseconds); `CSystemWallClock` |
| `include/diagnostics/iso_tp.hpp` | ISO 15765-2 frame types and helpers |
| `include/diagnostics/diagnostic_server.hpp` | `CDiagnosticServer`: services 03, 04 and 31 on `0x7E5`/`0x7ED` |
| `include/diagnostics/initiated_bit.hpp`, `initiated_bit_runner.hpp` | `IInitiatedBit`; `CInitiatedBitRunner`, which runs a unit's self-test through BIT_REQUEST (ADR 0016) |
| `include/diagnostics/diagnostic_client.hpp` | `CDiagnosticClient`, the tester side, for `diagnostic_tool` |
| `include/shared_buffer/clear_faults_request.hpp` | `SClearFaultsRequest`, `TClearFaultsRequests`: the event entry of clear requests (ADR 0022) |
| `apps/diagnostic_tool/main.cpp` | `diagnostic_tool read|clear [interface]`, `diagnostic_tool selftest <unit> [interface]` |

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
    SRV -- "publish(SClearFaultsRequest)" --> CLR[("TClearFaultsRequests<br/>event entry")]
    CLR -- "tryTake(), in each step()" --> MGR
```

## Cycle order

`app::CCentralVehicleComputer` registers: dispatcher, **diagnostic server**, health monitor, engine, brakes, battery, doors, vehicle state, lighting, air conditioning, dashboard, **initiated self-test runner**, **DTC recorder**. The server runs first, so a clear (service 04) makes the faults inactive before the managers publish them in that cycle. The runner and the recorder run last, so they see every fault and self-test status published in the cycle; the server sends a self-test result the cycle after the runner has it.

## Storing DTCs

Each unit is added to the recorder with an `SUnitDtcs`: the DTC of its silence fault, of its self-test fault, and of each bit of its fault table (`kNoDtc` for none). Each cycle the recorder compares each unit's `SUnitFaults` with the previous cycle's; every fault that went from inactive to active stores its DTC with `IWallClock::nowUtcMs()` (`SW_DIAG_002`). The store keeps one record per code (first time, last time, count); when full, new codes are counted and dropped (`SW_DIAG_003`).

When the store's version differs from the last one the writer accepted, the recorder offers a copy (`SW_DIAG_004`). `offer()` only `try_lock`s, so the logic thread never waits; a refused offer is repeated in the next cycle (`SW_DIAG_010`).

## The file

```
CVC-DTC 1
P0217 1733140000123 1733140005000 2
U0121 1733140001000 1733140001000 1
END b2940b8d
```

The writer formats it into a fixed 4 KB buffer, writes `<file>.tmp`, `fsync`s it, renames it over the file and `fsync`s the directory (ADR 0013). At start-up `app::CCentralVehicleComputer` loads it: a missing file means no DTCs; a damaged one (header, line format or CRC-32) is reported and not used (`SW_DIAG_005`). At shutdown the writer is stopped and the final content is written once more.

## Diagnostic requests

The server is an ISO-TP state machine with three states: idle, waiting for flow control, sending consecutive frames.

| Request (single frame on `0x7E5`) | Response on `0x7ED` |
| --- | --- |
| `01 03` | `43 <n> <DTC 1 high> <DTC 1 low> ...`; single frame up to 2 DTCs, else first frame + consecutive frames (`SW_DIAG_006`, `SW_DIAG_008`) |
| `01 04` | clears the store, publishes one `SClearFaultsRequest`, answers `44` (`SW_DIAG_007`) |
| `04 31 01 02 0n` | starts the self-test of unit n of BitTarget (1 engine to 6 air conditioning), answers `7F 31 78` at once, then `71 01 02 0n <status>` when it ends: `00` passed, `01` failed, `02` no response (`SW_DIAG_011`) |
| `31` refused | `7F 31 13` wrong length, `7F 31 12` sub-function not `01`, `7F 31 31` no such unit, `7F 31 21` a self-test is running (`SW_DIAG_012`) |
| other service | `7F <service> 11` (`SW_DIAG_009`) |

For a long response the server sends the first frame and waits up to 1 s for flow control: CTS sets the block size and STmin, WAIT restarts the timer, OVERFLOW or a timeout abandons the response. Consecutive frames go out at most 8 per cycle, or 1 per cycle when STmin is not 0, so the server never waits in the cycle (`SW_DIAG_010`). A request that arrives while a response is in progress is ignored.

## Initiated self-test

`CInitiatedBitRunner` (ADR 0016) holds the published faults of each unit that can be tested; `SUnitFaults::bitStatus` carries the self-test status of the unit's last accepted message (`SW_MGR_013`).

```mermaid
sequenceDiagram
    participant T as diagnostic_tool
    participant S as CDiagnosticServer
    participant R as CInitiatedBitRunner
    participant U as Unit
    T->>S: 31 01 02 02 (brakes)
    S->>R: start(kBrakes)
    S-->>T: 7F 31 78 (pending)
    loop every cycle until Running
        R->>U: BIT_REQUEST BitTarget = Brakes
    end
    U-->>R: BRAKE_STATUS BrakeBitStatus Running (200 ms)
    R->>U: BIT_REQUEST BitTarget = None
    U-->>R: BRAKE_STATUS BrakeBitStatus Passed
    S->>R: takeResult() = Passed
    S-->>T: 71 01 02 02 00
```

- **Phases:** Idle, Requested (BIT_REQUEST names the unit), Running (the unit reported Running), Done (the result waits for the server). `start()` is refused as busy in Requested and Running, and as unknown for a unit not added.
- **Result:** the first status after Running that is not Running. The status before Running is from an earlier self-test, so it never counts (`SW_IBIT_002`).
- **No response:** no Running, or no end, within 900 ms of `start()`, or a silent unit (its last status is not trusted) (`SW_IBIT_003`). With the server's cycle and the bus, the tool has its answer within 1 s (`SYS_DIAG_003`).
- **Server:** it takes a waiting result before it reads new requests, so a new request cannot take the result of the pending one; while a self-test is pending it answers a new service 31 request with busy itself. The final response waits while another response (a long 03 answer) is being sent.
- **Client:** after `7F <service> 78` it keeps waiting for the final response, up to 5 s (P2*, ISO 14229-2).
- **Units:** a unit restarts its self-test when BIT_REQUEST first names it (`CSimulatedBitListener`); a failed result raises the unit's self-test fault, as at power-on (`SW_MGR_011`).

## Clearing faults

The server publishes a clear request to an event entry (ADR 0022) and knows nothing of the components that own faults. Each of them, the six unit managers and the health monitor, holds a reader of the entry and takes the requests at the start of its `step()`. The server runs right after the dispatcher, before all of them, so they clear in the same cycle as the request.

For each request taken, the component resets every `CFaultDebouncer` of its own, latched Critical faults included (`SW_MGR_012`, `SW_HLT_006`); the self-test status is kept. A condition still present confirms its fault again after 60 ms, and its DTC is stored again. Two requests before one cycle clear once; neither is kept for a later cycle.

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_DIAG_001` DTC of every fault | `app::dtc`, `SUnitDtcs` in `app::CCentralVehicleComputer` |
| `SW_DIAG_002` Storing a confirmed fault | `CDtcRecorder::step()`, `CDtcStore::add()` |
| `SW_DIAG_003` Store capacity | `SDtcSnapshot::kCapacity`, `CDtcStore::notStored()` |
| `SW_DIAG_004` Persistence | `CDtcFile::save()`, `load()`, `CDtcWriter`, `CDtcRecorder::step()` |
| `SW_DIAG_005` Damaged storage | `CDtcFile::parse()`, `ELoadResult::kCorrupted`, `app::CCentralVehicleComputer` |
| `SW_DIAG_006` Reading DTCs | `CDiagnosticServer::handleRequest()` |
| `SW_DIAG_007` Clearing DTCs | `CDiagnosticServer::handleRequest()`, `TClearFaultsRequests` |
| `SW_DIAG_008` Long responses | `CDiagnosticServer::startResponse()`, `handleFlowControl()`, `sendConsecutiveFrames()` |
| `SW_DIAG_009` Unsupported request | `CDiagnosticServer::handleRequest()` |
| `SW_DIAG_010` No waiting in the cycle | `CDtcWriter::offer()`, `CDiagnosticServer::sendConsecutiveFrames()` |
| `SW_DIAG_011` Self-test on request | `CDiagnosticServer::handleRoutineControl()`, `answerSelfTest()`; `CDiagnosticClient` (response pending) |
| `SW_DIAG_012` Self-test request refused | `CDiagnosticServer::handleRoutineControl()` |
| `SW_DIAG_013` Answer to the tool's request | `CDiagnosticClient::answers()`, `receiveAnswer()` |
| `SW_IBIT_001` Request | `CInitiatedBitRunner::start()`, `step()` |
| `SW_IBIT_002` Result | `CInitiatedBitRunner::step()`, `takeResult()` |
| `SW_IBIT_003` No response | `CInitiatedBitRunner::step()`, `bitStatus()`, `kTimeout` |
| `SW_IBIT_004` Sending without allocation | `comm::CMessageSender`, `failedSends()` |
| `SW_IBIT_005` Units | `CInitiatedBitRunner::addUnit()` |
| `SW_MGR_013` Self-test status published | `CManagerBase::step()` |
| `SW_MGR_012` Clearing faults | `CManagerBase::step()`, `resetFaults()` |
| `SW_HLT_006` Clearing faults | `CHealthMonitor::step()`, `resetFaults()` |
