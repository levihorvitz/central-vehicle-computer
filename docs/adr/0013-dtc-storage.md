# 0013. Stored DTCs: one text file, replaced atomically, written by a thread of its own

- **Status:** Accepted
- **Date:** 2026-12-02

## Context

Every confirmed fault is stored as an OBD-II DTC with its time (`SYS_FAULT_004`), and the stored DTCs must survive restarts and power loss (`SYS_ROB_002`). On the Raspberry Pi the storage is an SD card: writes can take tens of milliseconds, longer than a cycle, and power can be cut at any moment. The architecture listed the format on disk as an open decision.

## Decision

- **Format.** One small text file: a header line `CVC-DTC 1`, one line per DTC (`P0217 <first UTC ms> <last UTC ms> <count>`), and a last line `END <crc32>` with the CRC-32 of everything before it. At most 32 DTCs, so at most a few kilobytes.
- **Atomic replace.** Each write goes to `<file>.tmp`, is synced, renamed over the file, and the directory is synced. On POSIX the rename replaces the file in one step, so a power loss leaves either the old or the new file.
- **Damage.** A file that fails the header, the line format or the CRC is not used; the system starts with no stored DTCs and reports it.
- **Threads.** The DTC store lives on the logic thread. After a change, the recorder hands a copy to a writer thread through a slot guarded by a mutex that the logic thread only `try_lock`s: it never waits, and offers again in the next cycle if the writer holds the slot. The writer copies the snapshot and writes the file without the lock.
- **Time.** DTC times are UTC from the system's calendar clock, which unlike the monotonic clock means the same across restarts. Without a GPS fix or network time the Raspberry Pi's calendar clock can be wrong; marking such times (`SYS_TIME_002`) comes with the GPS.

## Alternatives considered

- **A binary file of fixed-size records.** Smaller and faster to parse, but needs a tool to read; the text file can be read with `cat` during development and in a bug report.
- **An embedded database such as SQLite.** Atomic and robust, but a large dependency that allocates, for 32 records.
- **Writing in place, or only at shutdown.** Writing in place can leave a half-written file after a power loss; writing at shutdown loses everything on a power loss, which is when it matters.
- **Writing from the logic thread.** Simplest, but a slow SD card would make cycles overrun.

## Consequences

- The DTCs survive restarts and power loss; at worst the last change before a power cut is lost.
- The file path is a start-up argument of the central computer (default `cvc_dtcs.txt`).
- Each change rewrites the whole file, a few kilobytes. A DTC is stored once per confirmation, and a fault must be inactive before it can be confirmed again, so writes are rare and the SD card wear is negligible.
