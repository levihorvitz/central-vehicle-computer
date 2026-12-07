# Detailed design — Shared buffer

Requirements: `docs/requirements/sw_shared_buffer.sdoc`. Architecture: [ADR 0003](../adr/0003-shared-buffer-status-and-events.md).

This version covers status entries only. Event entries come with the fault handling.

## Files

| File | Contents |
| --- | --- |
| `include/shared_buffer/status_entry.hpp` | `CStatusEntry<T>`, one status entry (header only) |

All production code is in the namespace `cvc::shared_buffer`.

## Status entry

`CStatusEntry<T>` holds the latest value of one signal of type `T`:

- `publish(value)` replaces the value and adds one to the publish count (`SW_BUF_002`, `SW_BUF_005`).
- `value()` returns the latest value, or the initial value given to the constructor before the first publish (`SW_BUF_004`). Reading changes nothing (`SW_BUF_003`).
- `hasValue()` is false until the first publish, so a reader can tell "not reported yet" from a reported value (`SW_BUF_004`).
- `publishCount()` lets a reader see whether the entry was published since the previous cycle, even when the value did not change (`SW_BUF_005`).

`T` is a plain struct with the fields one manager publishes together, for example the brake pedal state and pressure. It must be nothrow copyable; the header checks this with `static_assert`.

## Usage

```cpp
cvc::shared_buffer::CStatusEntry<SBrakeStatus> brakeStatus;  // created before the scheduler runs

// Brakes manager, every cycle:
brakeStatus.publish(current);

// Lighting manager, later in the same cycle:
if (brakeStatus.hasValue() && brakeStatus.value().pedalPressed) { /* turn the brake lights on */ }
```

Each entry has one publisher: the manager of the unit the signal belongs to. Readers receive the entry as a `const` reference, so only the publisher can call `publish()`. The entries are grouped into one struct, created in `app::CCentralVehicleComputer` and passed to the managers, when the managers are written.

## Memory and threads

- The value is stored inside the entry; nothing is allocated (`SW_BUF_007`, ADR 0005).
- Entries are used only on the logic thread, so they have no atomics or locks (`SW_BUF_006`, ADR 0001). Copy and move are deleted, so an entry cannot be copied by mistake into a manager.
- The publish count is 64-bit; at 50 publishes per second it does not wrap.

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_BUF_001` Status entry | `CStatusEntry<T>` |
| `SW_BUF_002` Publishing replaces the value | `publish()` |
| `SW_BUF_003` Reading consumes nothing | `value()`, `hasValue()`, `publishCount()` are `const` |
| `SW_BUF_004` No value yet | constructor `initial`, `hasValue()` |
| `SW_BUF_005` Publish count | `publishCount()` |
| `SW_BUF_006` Logic thread only | inspection: no atomics or locks; used by managers only |
| `SW_BUF_007` No allocation | value stored in the entry |
