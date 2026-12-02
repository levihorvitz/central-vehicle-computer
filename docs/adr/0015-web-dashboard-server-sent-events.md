# 0015. Web dashboard: the dashboard unit serves the browser with Server-Sent Events

- **Status:** Accepted
- **Date:** 2026-12-02

## Context

The dashboard must show warning lamps, an alert, the active faults and live values (`SYS_DISP_001` to `SYS_DISP_004`) on a phone in the car mount, in its web browser and without installing anything (`SYS_DISP_005`). The system must keep working with no dashboard connected (`SYS_DISP_006`). The architecture planned a WebSocket stream from the central computer to the web dashboard.

Two choices are open: where the browser gets its data from, and how.

## Decision

- **Where:** the dashboard is a unit on the CAN bus, like in the architecture diagram. The central computer sends what the dashboard needs in DASHBOARD_STATUS (lamps, alert, active fault list; ICD 1.2.0), and the dashboard processes (`terminal_dashboard`, `web_dashboard`) only listen to the bus. The central computer has no network code and no knowledge of whether a dashboard exists.
- **How:** `web_dashboard` serves the browser over plain HTTP: the page at `/`, and a [Server-Sent Events](https://html.spec.whatwg.org/multipage/server-sent-events.html) stream at `/events` with one JSON event every 50 ms. The server is a small single-threaded, non-blocking server with a fixed number of clients and fixed buffers (`CEventStreamServer`).

## Alternatives considered

- **WebSocket.** Two-way, but the dashboard needs only one way: it takes no input from the driver (`SYS_SAFE_003`). A WebSocket server needs the upgrade handshake (SHA-1 and Base64) and frame encoding, more code to write and test for nothing the dashboard uses. Server-Sent Events is a plain HTTP response that stays open, and the browser's `EventSource` reconnects by itself.
- **Polling with repeated HTTP requests.** Simple, but a request every 50 ms from every phone costs a connection setup each time and adds the request time to every update.
- **The central computer serving the browser.** Fewer processes, but it puts network I/O and a client that may stall next to the 50 Hz logic, and makes the central computer depend on the display, against `SYS_DISP_006`. On the bus, the dashboard is one more listener.
- **An HTTP library (for example cpp-httplib).** Less code of our own, but it allocates strings for every request and serves clients from a pool of worker threads, against ADR 0005 and ADR 0001; the two requests the page needs do not justify a dependency.

## Consequences

- The central computer sends one more message every cycle; it does not know or care whether a dashboard listens (`SYS_DISP_006`).
- The active fault list reaches the dashboard one entry per message, so a list of n faults is complete within n cycles (n × 20 ms; at most 32 entries, 640 ms). The lamps arrive in every message.
- The page needs one tap before the browser lets it play the alert sound; the lamps and the fault list work without it.
- A phone reaches the dashboard at `http://<computer address>:8080/` on the same network. Under WSL 2 the Linux address is not reachable from the phone by default, so the port has to be forwarded from Windows or WSL run in mirrored networking mode (`docs/design/dashboard.md`).
- No encryption or authentication: the dashboard is read-only and meant for the car's own network.
