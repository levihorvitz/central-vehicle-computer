# Architecture Decision Records

Each file in this folder records one significant design decision: the context, the decision, the alternatives that were considered, and the consequences. When someone asks "why did we do it this way?", the answer is here.

## Rules

- One decision per file, named `NNNN-short-title.md`, numbered in order.
- A new ADR starts as **Proposed** and becomes **Accepted** when its pull request is merged. Set it to Accepted, here and in the index, as the last change before merging: CI (`scripts/check_adr_status.py`) fails while any ADR is Proposed or differs from the index.
- An accepted ADR is never edited to change the decision. To change a decision, write a new ADR and mark the old one **Superseded by NNNN**.

## Index

| ADR | Decision | Status |
| --- | --- | --- |
| [0001](0001-cyclic-executive-single-logic-thread.md) | Cyclic executive at 50 Hz with one logic thread | Accepted |
| [0002](0002-template-method-managers.md) | Managers share one base class (Template Method) | Accepted |
| [0003](0003-shared-buffer-status-and-events.md) | Shared buffer with status and event entries | Accepted |
| [0004](0004-e2e-protection.md) | End-to-end protection on every message | Accepted |
| [0005](0005-no-dynamic-allocation-after-init.md) | No dynamic memory allocation after initialisation | Accepted |
| [0006](0006-cpp17.md) | C++17 | Accepted |
| [0007](0007-e2e-profile.md) | E2E profile: 4-bit alive counter and CRC-8 SAE J1850 | Accepted |
| [0008](0008-cycle-period.md) | Cycle period of 20 ms | Accepted |
| [0009](0009-manager-initialization.md) | Manager initialization with init(), power-on BIT inside the cycle | Superseded by 0020 |
| [0010](0010-fault-timing.md) | Fault timing measured in elapsed clock time | Accepted |
| [0011](0011-generated-message-codec.md) | Message codec generated from the DBC by our own generator | Accepted |
| [0012](0012-power-on-bit-in-status-messages.md) | Power-on BIT result reported in each unit's status message | Accepted |
| [0013](0013-dtc-storage.md) | Stored DTCs: one text file, replaced atomically, written by a thread of its own | Accepted |
| [0014](0014-diagnostics-over-can.md) | Diagnostics: OBD-II services 03 and 04 over ISO-TP on the CAN bus | Accepted |
| [0015](0015-web-dashboard-server-sent-events.md) | Web dashboard: the dashboard unit serves the browser with Server-Sent Events | Accepted |
| [0016](0016-initiated-self-test.md) | Initiated self-test: UDS RoutineControl from the tool, BIT_REQUEST to the unit | Accepted |
| [0017](0017-car-stage-drive-logger.md) | Car stage: a drive logger on the Raspberry Pi, read-only OBD-II | Accepted |
| [0018](0018-systemd-watchdog.md) | Watchdog: the systemd service watchdog, fed by the scheduler's liveness signal | Accepted |
| [0019](0019-versioning-and-releases.md) | Versioning and releases: one version in CMake, released by CI from a tag | Accepted |
| [0020](0020-task-initialization.md) | Every task has init(), called by its owner from one table of tasks; power-on BIT inside the cycle | Accepted |
| [0021](0021-status-entry-reader-writer.md) | Status entries are accessed through a writer and readers | Accepted |
| [0022](0022-event-entries-and-clear-requests.md) | Event entries with a fixed number of readers; a fault clear is an event | Accepted |
| [0023](0023-fault-configuration-file.md) | Fault severities come from a configuration file loaded at start-up | Accepted |
| [0024](0024-fault-table-generated-from-xml.md) | The fault table, the DTCs and the default fault configuration are generated from one XML file | Accepted |
| [0025](0025-can-bus-off.md) | CAN bus-off: followed from the kernel's error frames, restarted by the kernel | Accepted |

## Template

```markdown
# NNNN. Title

- **Status:** Proposed
- **Date:** YYYY-MM-DD

## Context
What problem or force makes this decision necessary?

## Decision
What we decided, in one or two sentences, then any detail.

## Alternatives considered
Each alternative and why it was not chosen.

## Consequences
What becomes easier, what becomes harder, and what we must now do.
```
