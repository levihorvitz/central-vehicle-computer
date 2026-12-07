# Detailed design — Dashboard

The dashboard has two sides. In the central computer, the **dashboard manager** decides the warning lamps and the alert from the faults of the cycle and sends them with the active fault list in DASHBOARD_STATUS. On the bus, the **dashboard unit** listens and shows them: `terminal_dashboard` for development and `web_dashboard` for a phone's browser. The unit never sends, so the central computer works the same with or without it (`SYS_DISP_006`, ADR 0015).

Requirements: `docs/requirements/sw_dashboard_manager.sdoc` (`SW_DSH_*`) and `docs/requirements/sw_dashboard.sdoc` (`SW_DSP_*`).

```mermaid
flowchart LR
    subgraph CC["Central computer (50 Hz cycle)"]
        F[("SUnitFaults<br/>of every unit")] --> DM["CDashboardManager"]
        DTC["SUnitDtcs<br/>(DTC table)"] --> DM
    end
    DM -- "DASHBOARD_STATUS<br/>every 20 ms, E2E" --> BUS(["vcan0"])
    BUS --> TD["terminal_dashboard"]
    BUS --> WD["web_dashboard"]
    WD -- "GET / : page<br/>GET /events : SSE, every 50 ms" --> PH["Phone browser"]
```

## DASHBOARD_STATUS (ICD 1.2.0)

| Signal | Bits | Meaning |
| --- | --- | --- |
| `AmberLamp` | 0 | A Warning or Degraded fault is active |
| `RedLamp` | 1 | A Critical fault is active |
| `Alert` | 2 | Sound the alert (the same as `RedLamp` today; separate so the sound can change without changing the lamp) |
| `FaultCount` | 8–13 | Number of active faults with a DTC, 0 to 32 |
| `FaultIndex` | 16–20 | Which entry of the list this message carries |
| `FaultDtc` | 24–39 | That entry's DTC in its 2-byte form (SAE J1979) |
| `AliveCounter`, `Crc` | 48–51, 56–63 | E2E (ADR 0007) |

## Dashboard manager (`CDashboardManager`)

`include/managers/dashboard_manager.hpp`. A reacting task after the vehicle state manager; like it, a plain `ITask`, because it has no status message of its own.

- **Inputs.** `addUnit(faultsReader, dtcs)` before the first step, up to 8 units (`SW_DSH_005`): the `SUnitFaults` status entry of each unit and the DTC of each of its faults (`diagnostics::SUnitDtcs`, the same table the DTC recorder uses). `app::CCentralVehicleComputer` adds the health monitor and the three units.
- **Lamps** (`SW_DSH_001`). From `SUnitFaults::activeSeverities`, a bit per severity that the manager base and the health monitor set with `addActiveSeverity()`. `highestSeverity` alone is not enough: with a Critical fault active, a Warning would be hidden, and both lamps should show.
- **Fault list** (`SW_DSH_003`). Every cycle the active DTCs are collected into a fixed array of 32, in unit order and in each unit silence, self-test, then the fault table by bit; faults without a DTC are skipped. Each message carries the count and the entry at `nextIndex_`, which then moves on and wraps; when the list becomes shorter than `nextIndex_`, the turn starts again from 0.
- **Sending** (`SW_DSH_002`, `SW_DSH_004`). `comm::CMessageSender<SDashboardStatus>`: encodes, adds the E2E counter and CRC, sends, counts a failed send and marks the interface lost when the bus reports it. The lighting and vehicle state managers send through the same template.
- **Timing.** A fault confirmed in cycle k is published by its manager in cycle k, and the dashboard manager, which runs after every manager, sends the lamps in cycle k. The lamps reach the dashboard within one cycle (20 ms).

## Dashboard unit

`include/dashboard/`, library `cvc_dashboard`.

| Part | Role |
| --- | --- |
| `CDashboardModel` | Latest content and receive time of each message it shows; the active fault list |
| `renderTerminal()` | The model as a text table (`terminal_view`) |
| `renderJson()` | The model as one JSON object, the data of one event (`web_view`) |
| `CTextBuffer` | Fixed 8 KiB text buffer the views write into, with JSON string escaping |
| `view_text` | The words both views use (states, SILENT, fault descriptions) |
| `CEventStreamServer` | Minimal HTTP server: the page and the Server-Sent Events stream |
| `webPage()` | The page: HTML, CSS and JavaScript in one constant |

**Model** (`SW_DSP_001` to `SW_DSP_003`). Each message has its own `CE2eReceiver`: corrupted and repeated frames are dropped, a frame after lost ones is taken (the terminal dashboard used to show frames without the check; a lamp must not light from a corrupted frame). A message not received for 100 ms is SILENT. While DASHBOARD_STATUS is silent the lamps read as off and the list as empty, and both views show the central computer as not reporting instead. The fault list keeps the entries received since the count last changed; an entry not received yet is `kNoDtc` and is shown as `...` (terminal) or `null` (JSON). The description of each DTC comes from `app::dtc::describe()`: the dashboard has the same DTC table as the central computer, as a real dashboard would.

**Terminal dashboard.** Redraws every 50 ms with ANSI escape codes; rings the terminal bell (`\a`) when the alert starts (`SW_DSP_008`).

**Web dashboard.** One thread runs the loop: poll the server, then wait for a frame for at most 5 ms, and every 50 ms render the JSON and publish it (`SW_DSP_004`).

- `CEventStreamServer` listens on every interface (port 8080 by default). Non-blocking sockets, up to 4 clients in a fixed array, a 1 KiB request buffer each; a fifth connection is closed at once (`SW_DSP_005`, `SW_DSP_006`).
- `GET /` answers the page with `Content-Length` and closes. `GET /events` answers `text/event-stream` with `retry: 1000`, and the client then receives every published event as `data: <json>\n\n`. Anything else gets 404 or 400 and is closed.
- A client that cannot take a whole event at once is disconnected, never waited for: part of an event would break the stream, and waiting would delay the bus. The browser's `EventSource` reconnects after 1 s.
- The page draws the vehicle speed, the lamps, the vehicle state, engine speed, coolant, brake pressure, battery voltage, brake lights and the fault list (`SW_DSP_010`). With no event for 1 s it shows "not connected" and greys out the values, so old values are not taken as current. It needs no input (`SW_DSP_007`); one optional tap turns on the sound, because browsers do not play sound before the user touches the page. The alert start plays three beeps (`SW_DSP_008`).

## Opening the web dashboard

```bash
./build/apps/web_dashboard            # vcan0, port 8080
```

On the same computer open `http://localhost:8080/`. From a phone on the same Wi-Fi, open `http://<computer address>:8080/`. Under WSL 2 the Linux side has its own address behind NAT, so a phone cannot reach it by default: either turn on mirrored networking (`networkingMode=mirrored` in `%UserProfile%\.wslconfig`, Windows 11 22H2 or later) or forward the port from Windows (`netsh interface portproxy`), and allow port 8080 in the Windows firewall.

## Memory and threads

No allocation after start-up (`SW_DSH_006`, `SW_DSP_009`): fixed arrays for units, DTCs, clients and text; the page is a constant. The dashboard manager runs on the logic thread; each dashboard process has one thread.

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_DSH_001` Warning lamps and alert | `CDashboardManager::step()`, `addActiveSeverity()` |
| `SW_DSH_002` DASHBOARD_STATUS every cycle | `step()`, `comm::CMessageSender` |
| `SW_DSH_003` Active fault list | `collectActiveDtcs()`, `step()` |
| `SW_DSH_004` Failed send | `comm::CMessageSender::send()`, `failedSends()` |
| `SW_DSH_005` Units watched | `addUnit()`, `kMaxUnits` |
| `SW_DSH_006` No allocation while running | `CDashboardManager` |
| `SW_DSH_007` No dependency on the dashboard | the manager only sends; nothing in the central computer receives from the dashboard |
| `SW_DSP_001` Received messages | `CDashboardModel::onFrame()` |
| `SW_DSP_002` Lamps, alert and silence | `CDashboardModel`, both views |
| `SW_DSP_003` Active fault list | `updateFaultList()`, both views |
| `SW_DSP_004` Update rate | `kRefreshPeriod` (terminal), `kPublishPeriod` (web) |
| `SW_DSP_005` Web access | `CEventStreamServer`, `parseRequest()` |
| `SW_DSP_006` Browsers do not hold the dashboard | `CEventStreamServer::publish()`, `accept()` |
| `SW_DSP_007` No driver input | `webPage()` |
| `SW_DSP_008` Alert sound | terminal `main()`, `webPage()` |
| `SW_DSP_009` No allocation while running | `CDashboardModel`, `CTextBuffer`, `CEventStreamServer` |
| `SW_DSP_010` Live values | `CDashboardModel` (BRAKE_STATUS, ENGINE_STATUS, BATTERY_STATUS), both views |
