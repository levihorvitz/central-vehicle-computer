# Detailed design — Shared buffer

Requirements: `docs/requirements/sw_shared_buffer.sdoc`. Architecture: [ADR 0003](../adr/0003-shared-buffer-status-and-events.md), [ADR 0021](../adr/0021-status-entry-reader-writer.md), [ADR 0022](../adr/0022-event-entries-and-clear-requests.md).

The buffer has two kinds of entries: a status entry holds the latest value of a signal; an event entry carries occurrences that must reach each of its readers once, in order.

## Files

| File | Contents |
| --- | --- |
| `include/shared_buffer/status_entry.hpp` | `CStatusEntry<T>`, one status entry: stores the value, hands out the access |
| `include/shared_buffer/status_writer.hpp` | `CStatusWriter<T>`, the one write access to an entry |
| `include/shared_buffer/status_reader.hpp` | `CStatusReader<T>`, a read access to an entry |
| `include/shared_buffer/event_entry.hpp` | `CEventEntry<T, kCapacity, kMaxReaders>`, one event entry: stores the events and each reader's position, hands out the access |
| `include/shared_buffer/event_writer.hpp` | `CEventWriter<T>`, the one write access to an event entry |
| `include/shared_buffer/event_reader.hpp` | `CEventReader<T>`, the read access of one reader to an event entry |
| `include/shared_buffer/clear_faults_request.hpp` | `SClearFaultsRequest` and `TClearFaultsRequests`, the first event entry |

All are header only.

All production code is in the namespace `cvc::shared_buffer`.

## Status entry

`CStatusEntry<T>` stores the latest value of one signal of type `T` and its publish count. It has no read or publish functions of its own: its owner hands out the access (ADR 0021).

- `writer()` returns the entry's one `CStatusWriter<T>`. A second call is a programming error, caught by an `assert` (`SW_BUF_008`). The writer cannot be copied; moving it hands the access over.
- `reader()` returns a `CStatusReader<T>`; there may be any number (`SW_BUF_008`).

`CStatusWriter<T>::publish(value)` replaces the value and adds one to the publish count (`SW_BUF_002`, `SW_BUF_005`).

`CStatusReader<T>` only reads (`SW_BUF_003`):

- `value()` returns the latest value, or the initial value given to the entry's constructor before the first publish (`SW_BUF_004`).
- `hasValue()` is false until the first publish, so a reader can tell "not reported yet" from a reported value (`SW_BUF_004`).
- `publishCount()` lets a reader see whether the entry was published since the previous cycle, even when the value did not change (`SW_BUF_005`).
- A default-constructed reader is not connected (`isConnected()` is false), for arrays of readers filled before the cycle runs; reading through it is a programming error, caught by an `assert`.

`T` is a plain struct with the fields one manager publishes together, for example the brake pedal state and pressure. It must be nothrow copyable; the header checks this with `static_assert`.

## Event entry

`CEventEntry<T, kCapacity, kMaxReaders>` holds the last `kCapacity` events in a ring, a write count, and for each of up to `kMaxReaders` readers the number of events it has taken and the number it missed. Each event is stored once, whatever the number of readers. Both sizes are template arguments, so the memory is fixed when the entry is declared (`SW_BUF_009`, `SW_BUF_010`).

- `writer()` returns the entry's one `CEventWriter<T>`; a second call is a programming error, caught by an `assert` (`SW_BUF_012`).
- `reader()` returns a new `CEventReader<T>`, which takes the events published from then on. After `kMaxReaders` readers it returns a reader that is not connected (`isConnected()` false); a component given one fails its `init()`, so the count is checked at start-up (`SW_BUF_010`, ADR 0020).
- Neither access can be copied: a reader's position is its own. Moving hands it over (`SW_BUF_012`).

`CEventWriter<T>::publish(event)` stores the event at `writeCount % kCapacity` and adds one to the write count. It never waits for a reader (`SW_BUF_011`).

`CEventReader<T>::tryTake(event)` returns false when the reader has taken every event. Otherwise it copies the oldest event the reader has not taken and moves its position on (`SW_BUF_009`). If the writer got more than `kCapacity` events ahead, the overwritten ones are added to `missedEvents()` and the reader goes on with the oldest event still held (`SW_BUF_011`).

An example with capacity 4: the writer publishes events 1 to 6 before a reader runs. Events 1 and 2 were overwritten, so the reader's first `tryTake()` returns event 3 and `missedEvents()` is 2; the next calls return 4, 5 and 6.

### Clear requests

The first event entry is `TClearFaultsRequests`: `SClearFaultsRequest` (no fields; the event itself is the request), capacity 4, up to 8 readers. The diagnostic server is its writer; the six unit managers and the health monitor are its readers, one place is spare (ADR 0022).

## Usage

```cpp
// The owner (app::CCentralVehicleComputer), before the scheduler runs:
cvc::shared_buffer::CStatusEntry<SBrakeUnitStatus> brakeUnit;
cvc::shared_buffer::TClearFaultsRequests clearRequests;
CBrakesManager brakes(clock, dispatcher, brakeUnit.writer(), brakeFaults.writer(), clearRequests.reader());
CLightingManager lighting(clock, dispatcher, brakeUnit.reader(), bus, interfaceStatus, lightingFaults.writer(),
                          clearRequests.reader());
CDiagnosticServer diagnostics(clock, dispatcher, bus, interfaceStatus, dtcStore, clearRequests.writer());

// Brakes manager, every cycle:
statusWriter_.publish(current);

// Lighting manager, later in the same cycle:
if (brakeUnitReader_.hasValue() && brakeUnitReader_.value().pedal == EBrakePedal::kPressed) { /* brake lights on */ }

// Diagnostic server, on service 04:
clearRequestsWriter_.publish(SClearFaultsRequest{});

// Every manager, at the start of its step(), in the same cycle:
while (clearRequestsReader_.tryTake(request)) { resetFaults(); }
```

Each entry has one writer: the manager of the unit the signal belongs to. The entries are created in `app::CCentralVehicleComputer` before the managers, so they outlive the writers and readers that point into them.

## Memory and threads

- The value, or the ring of events, is stored inside the entry; nothing is allocated (`SW_BUF_007`, ADR 0005).
- Entries are used only on the logic thread, so they have no atomics or locks (`SW_BUF_006`, ADR 0001). Copy and move of the entry are deleted, so the writer and readers never point into a moved-from entry.
- The publish count and the event counts are 64-bit; at 50 publishes per second they do not wrap.

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_BUF_001` Status entry | `CStatusEntry<T>`, `CStatusWriter<T>`, `CStatusReader<T>` |
| `SW_BUF_002` Publishing replaces the value | `CStatusWriter<T>::publish()` |
| `SW_BUF_003` Reading consumes nothing | `CStatusReader<T>` has only `const` functions |
| `SW_BUF_004` No value yet | constructor `initial`, `CStatusReader<T>::hasValue()` |
| `SW_BUF_005` Publish count | `CStatusReader<T>::publishCount()` |
| `SW_BUF_006` Logic thread only | inspection: no atomics or locks; used on the logic thread only |
| `SW_BUF_007` No allocation | values and events stored in the entry; writers and readers hold pointers |
| `SW_BUF_008` One writer, any number of readers | `CStatusEntry<T>::writer()`, `reader()`; the writer is move-only |
| `SW_BUF_009` Event entry | `CEventEntry`, `CEventWriter<T>::publish()`, `CEventReader<T>::tryTake()` |
| `SW_BUF_010` Fixed number of event readers | `CEventEntry::reader()`, `CEventReader<T>::isConnected()`, the readers' `init()` |
| `SW_BUF_011` The writer never waits | `CEventWriter<T>::publish()`, `CEventReader<T>::tryTake()`, `missedEvents()` |
| `SW_BUF_012` One event writer | `CEventEntry::writer()`; writer and readers are move-only |
