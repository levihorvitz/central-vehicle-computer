# 0020. Every task has init(), called by its owner from one table of tasks; power-on BIT inside the cycle

- **Status:** Accepted
- **Date:** 2026-12-09

Supersedes [ADR 0009](0009-manager-initialization.md). The power-on BIT part of ADR 0009 is carried over unchanged; only the place of `init()` changes.

## Context

ADR 0009 gave `init()` to the manager base class and kept it out of `ITask`, so that simple tasks would not have to implement it. The system grew: of the 13 tasks of the central computer, 11 now have an `init()` of their own (6 through `CManagerBase`, 5 directly), with no common type. `app::CCentralVehicleComputer` therefore kept two lists of the same tasks in the same order, one chain of `init()` calls and one of `registerTask()` calls; a new task had to be added to both, and a failing `init()` could not be named, although ADR 0009 requires it.

## Decision

**Initialization.** `ITask` declares `[[nodiscard]] virtual bool init() noexcept = 0`, next to `step()`:

- Every task implements it. A task with nothing to prepare returns `true`.
- The owner of the tasks constructs them, then calls `init()` on each of them, in execution order, before `CCyclicScheduler::run()`, and registers them with the scheduler in the same order. In `app::CCentralVehicleComputer` both come from one table of tasks (name and `ITask*`), walked by two loops.
- If any `init()` returns `false`, the system does not start, and the failing task is logged by name.
- Calling `step()` on a task whose `init()` has not succeeded is a programming error, caught by an `assert` in every task that has state to prepare.
- `init()` may be called again on a stopped system to bring a task back to its initial state.
- `CManagerBase::init()` is `final`, like `step()`: managers prepare their own part in `onInit()` (ADR 0002).

Constructors only receive and store dependencies (clock, shared buffer, bus); they do no work that can fail.

The scheduler does not call `init()`: start-up policy (order, what to do on failure) stays with the owner.

**Power-on BIT** (unchanged from ADR 0009). It does not run in `init()`. The vehicle manager starts in the `Starting` state; while in it, every manager runs its power-on self-test inside its normal `step()`, over as many cycles as it needs, and reports the result. The vehicle manager moves to `Normal` when every manager has passed.

## Alternatives considered

- **Keep ADR 0009: `init()` only where needed, called one by one.** Two lists of the same tasks to keep in step, and no name for a failing task.
- **A separate interface for initialisation (`IInitializable`), implemented only by the tasks that need it.** No trivial `init()` in simple tasks, but two interfaces per task, and the table would need a second pointer per task, or a cast, for `init()`.
- **`init()` in `ITask` with a default implementation that returns `true`.** No trivial overrides, but `ITask` would no longer be an interface of pure virtual functions only (coding guidelines), and a task that needs `init()` and forgets it compiles silently.
- **`init()` called by the scheduler.** Puts start-up policy into a generic component, and the scheduler would have to report which task failed.
- **Power-on BIT inside `init()`.** The test sends messages and waits for answers; doing it in `init()` would block start-up and need its own timeouts outside the cycle.

## Consequences

- Every task has two phases: constructed, then initialised. Adding a task to the central computer is one row in its table of tasks.
- Simple tasks (the dispatcher, the DTC recorder, the simulated units, the drive logger's tasks, and tasks in tests and demo programs) have an `init()` that returns `true`. Every program calls `init()` on its tasks before registering them.
- Start-up order is explicit, in one place per program.
- `Starting` is a real vehicle state (`VEHICLE_STATE` in the ICD), visible on the dashboard during the power-on self-test.
