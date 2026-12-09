# 0021. Status entries are accessed through a writer and readers

- **Status:** Accepted
- **Date:** 2026-12-09

## Context

A status entry has one publisher and any number of readers (ADR 0003). Until now every component received the entry itself: a reader as `const CStatusEntry<T>&`, the publisher as `CStatusEntry<T>&`, and the role was stated by a name suffix (`Reader`, `Writer`). The compiler kept readers from publishing, but nothing kept two components from publishing to one entry, and the publisher could also read. In the industry the two roles are separate types: a `DataWriter` and a `DataReader` in DDS (the middleware of ROS 2 and of AUTOSAR Adaptive), a sender port and a receiver port in AUTOSAR Classic.

## Decision

- `CStatusEntry<T>` only stores the value. It has no read or publish functions; its owner (`app::CCentralVehicleComputer`, a program's `main`, a test) hands out the access.
- `entry.writer()` returns a `CStatusWriter<T>`, which can only `publish()`. An entry gives one writer: a second call is a programming error, caught by an `assert` at start-up. The writer cannot be copied; moving it hands the access over.
- `entry.reader()` returns a `CStatusReader<T>`, which can only read (`value()`, `hasValue()`, `publishCount()`). Readers are small handles, copied freely; a default-constructed reader is not connected, for arrays of readers filled before the cycle runs.
- Components take a writer or a reader by value and keep it as a member. The name suffixes stay (`statusWriter_`, `faultsReader`).
- Writer and reader point into the entry, so the entry must outlive them; the owner creates the entries before the components, as before.

## Alternatives considered

- **Keep `const CStatusEntry<T>&` and `CStatusEntry<T>&` with name suffixes.** Readers already could not publish, but a second publisher compiled and ran, and the publisher could read.
- **Ports in an RTE generated from a configuration, as in AUTOSAR Classic.** The same separation, checked by a tool before compiling; worth it only with the wiring generator, which may come later.
- **One-writer check at compile time.** C++ cannot count, at compile time, how many times a function is called on one object; the check would need the generator above.

## Consequences

- The role of every component towards every entry is in its type, and the compiler enforces it.
- A second writer of one entry stops the program at start-up in a debug build, instead of a silent overwrite in the cycle. Release builds have no check, as for every `assert`.
- Tests take the writer of an entry they publish to (`brakeUnitWriter_ = brakeUnit_.writer()`), and read through `entry.reader()`.
- A value read through a temporary reader is copied, not bound to a reference (`const auto status = entry.reader().value()`), because GCC warns of a possibly dangling reference.
