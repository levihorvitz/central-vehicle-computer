# 0022. Event entries with a fixed number of readers; a fault clear is an event

- **Status:** Proposed
- **Date:** 2026-12-14

## Context

ADR 0003 decided that the shared buffer has event entries for occurrences that must not be missed, but only status entries were built (ADR 0021). The first such occurrence is the clear of a diagnostic tool (OBD-II service 04, `SW_DIAG_007`): every component that owns faults, the six unit managers and the health monitor, must clear them once. Until now the diagnostic server kept a list of these components behind an interface of their own, `IFaultClearable`, and called `clearFaults()` on each, so the server knew every manager and changed their state from its own task.

A status entry does not fit: two clears published before a reader runs would read as one value, and a reader cannot tell a new request from the one it already handled without a counter of its own.

## Decision

- **Event entry.** `CEventEntry<T, kCapacity, kMaxReaders>` holds the last `kCapacity` events in a ring and, for each of up to `kMaxReaders` readers, how many events that reader has taken. Each event is stored once, whatever the number of readers. Both sizes are fixed when the entry is declared, so the memory is known at build time (ADR 0005).
- **One writer, a fixed number of readers.** As for status entries (ADR 0021), the owner hands out the access: `writer()` once, an assert catches a second call; `reader()` up to `kMaxReaders` times. A reader asked beyond that is not connected, and the component given it fails its `init()`, so a wrong reader count stops the system at start-up (ADR 0020). Writer and readers cannot be copied, since a reader's position is its own; moving hands them over.
- **Each reader at its own pace, the writer never waits.** `tryTake()` returns the oldest event the reader has not taken. A reader that fell behind by more than the capacity counts the overwritten events as missed (`missedEvents()`) and goes on with the oldest event still held. The acknowledgement of ADR 0003 is not built: the writer must never wait for a reader in the cycle, and a reader's missed count already shows that it fell behind.
- **A fault clear is an event.** The diagnostic server publishes `SClearFaultsRequest` to `TClearFaultsRequests` (capacity 4, 8 readers); `CManagerBase` and `CHealthMonitor` each take the requests at the start of their `step()` and clear their own faults. The server runs before them in the cycle (ADR 0020), so the clear takes effect in the same cycle as before. `IFaultClearable` and `CDiagnosticServer::addClearable()` are removed.

## Alternatives considered

- **Keep `IFaultClearable`.** It works, but the server knows every component that owns faults and changes their state from its own task.
- **A clear counter in a status entry.** Each reader would keep the last count it saw. It works for one kind of request, but every reader repeats the same bookkeeping, and nothing limits or counts the readers.
- **A queue per reader**, as in AUTOSAR queued sender-receiver communication. Each event is copied to every reader's queue, and the writer must know the queues. The ring with a position per reader stores each event once.
- **A writer that waits for the slowest reader**, as in the LMAX Disruptor. No event is ever lost, but a stuck reader would stop the writer, which a cyclic system cannot accept.

## Consequences

- The diagnostic server no longer knows the managers; each component clears its own state in its own task.
- A component that needs a clear takes a reader in its constructor; adding one more than `kMaxClearFaultsReaders` fails at start-up, not in the cycle.
- The number of readers of each event entry is fixed in one place, next to the event type.
- Tests publish a clear request through a writer instead of calling `clearFaults()`.
