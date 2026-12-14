# Coding guidelines

Rules for all C++ code in this repository. A change to these rules goes through a pull request, like any other change.

## Naming

Every type name starts with a letter that says what kind of type it is.

| Kind | Prefix | Example |
| --- | --- | --- |
| Interface (abstract class, pure virtual functions only) | `I` | `IClock`, `ITask` |
| Class | `C` | `CCyclicScheduler`, `CSystemClock` |
| Struct (plain data, no behaviour) | `S` | `SSchedulerStats` |
| Enum (always `enum class`) | `E` | `EVehicleState` |
| Type alias (`using`) | `T` | `TDuration`, `TTimePoint` |

| Other names | Style | Example |
| --- | --- | --- |
| Functions | camelCase | `registerTask()`, `requestStop()` |
| Variables and parameters | camelCase | `taskCount`, `deadline` |
| Private member variables | camelCase with a trailing `_` | `taskCount_`, `clock_` |
| Constants and enum values | `k` + PascalCase | `kMaxTasks`, `kLimited` |
| Namespaces | lower case | `cvc::core` |
| Files | snake_case | `system_clock.hpp`, `scheduler_test.cpp` |

A component reaches a status entry only through a `shared_buffer::CStatusWriter<T>` or a `shared_buffer::CStatusReader<T>` (ADR 0021), taken by value and kept as a member. The name says the role too:

- `CStatusReader<T>`: the component only reads the entry. The name ends in `Reader`: `brakeUnitReader_`, `faultsReader`.
- `CStatusWriter<T>`: the component publishes through it; an entry has one. The name ends in `Writer`: `statusWriter_`, `faultsWriter`.
- An array of readers gets a plural name: `unitFaultsReaders_`.
- The same holds for event entries (ADR 0022): `CEventWriter<T>` ends in `Writer` (`clearRequestsWriter_`), `CEventReader<T>` in `Reader` (`clearRequestsReader_`).

The entries themselves (`CStatusEntry<T>`), where they are created (`app::CCentralVehicleComputer`, test fixtures), have neither suffix: their owner is neither the reader nor the writer. A value read through a temporary reader is copied, not bound to a reference: `const auto status = entry.reader().value();`.

## Files and folders

- Headers use `.hpp`, sources use `.cpp`.
- Public headers live in `include/<area>/`, their sources in `src/<area>/`, with the same file name.
- Each interface has its own header, separate from every implementation.
- One class per header and source pair.
- Every header starts with `#pragma once` and includes everything it uses.
- The namespace matches the folder: `include/core/` is `cvc::core`.
- Test-only code lives under `tests/`, in the namespace `cvc::test`.
- Never write `using namespace` in a header.

## Language rules

- C++17 (ADR 0006), no compiler extensions.
- No dynamic memory allocation after initialisation (ADR 0005).
- Functions whose result must be checked are `[[nodiscard]]`.
- Time is always a `std::chrono` type, never a plain integer.
- Classes that hold references or run-time state delete their copy and move operations.
- The code builds without warnings; CI treats warnings as errors.

## Formatting and static analysis

- Code is formatted with clang-format 18 and `.clang-format`. CI fails on any difference.
- clang-tidy 18 runs on `src/` and `apps/` with `.clang-tidy`; every finding is an error. The reason for each disabled check is written in `.clang-tidy`.
- A `// NOLINT` comment names the check and gives the reason, for example `// NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): bind() takes the generic sockaddr type.`
- Run both with `scripts/lint.sh` before a pull request.

## Traceability

- Every test names the requirement it verifies, for example `// SW_SCHED_006`.
