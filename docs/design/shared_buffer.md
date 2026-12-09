# Detailed design — Shared buffer

Requirements: `docs/requirements/sw_shared_buffer.sdoc`. Architecture: [ADR 0003](../adr/0003-shared-buffer-status-and-events.md), [ADR 0021](../adr/0021-status-entry-reader-writer.md).

This version covers status entries only. Event entries come with the fault handling.

## Files

| File | Contents |
| --- | --- |
| `include/shared_buffer/status_entry.hpp` | `CStatusEntry<T>`, one status entry: stores the value, hands out the access |
| `include/shared_buffer/status_writer.hpp` | `CStatusWriter<T>`, the one write access to an entry |
| `include/shared_buffer/status_reader.hpp` | `CStatusReader<T>`, a read access to an entry |

All three are header only.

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

## Usage

```cpp
// The owner (app::CCentralVehicleComputer), before the scheduler runs:
cvc::shared_buffer::CStatusEntry<SBrakeUnitStatus> brakeUnit;
CBrakesManager brakes(clock, dispatcher, brakeUnit.writer(), brakeFaults.writer());
CLightingManager lighting(clock, dispatcher, brakeUnit.reader(), bus, interfaceStatus, lightingFaults.writer());

// Brakes manager, every cycle:
statusWriter_.publish(current);

// Lighting manager, later in the same cycle:
if (brakeUnitReader_.hasValue() && brakeUnitReader_.value().pedal == EBrakePedal::kPressed) { /* brake lights on */ }
```

Each entry has one writer: the manager of the unit the signal belongs to. The entries are created in `app::CCentralVehicleComputer` before the managers, so they outlive the writers and readers that point into them.

## Memory and threads

- The value is stored inside the entry; nothing is allocated (`SW_BUF_007`, ADR 0005).
- Entries are used only on the logic thread, so they have no atomics or locks (`SW_BUF_006`, ADR 0001). Copy and move of the entry are deleted, so the writer and readers never point into a moved-from entry.
- The publish count is 64-bit; at 50 publishes per second it does not wrap.

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_BUF_001` Status entry | `CStatusEntry<T>`, `CStatusWriter<T>`, `CStatusReader<T>` |
| `SW_BUF_002` Publishing replaces the value | `CStatusWriter<T>::publish()` |
| `SW_BUF_003` Reading consumes nothing | `CStatusReader<T>` has only `const` functions |
| `SW_BUF_004` No value yet | constructor `initial`, `CStatusReader<T>::hasValue()` |
| `SW_BUF_005` Publish count | `CStatusReader<T>::publishCount()` |
| `SW_BUF_006` Logic thread only | inspection: no atomics or locks; used by managers only |
| `SW_BUF_007` No allocation | value stored in the entry; writer and reader hold pointers |
| `SW_BUF_008` One writer, any number of readers | `CStatusEntry<T>::writer()`, `reader()`; the writer is move-only |
