# Detailed design — Start-up and shutdown (`main`)

The executable `central_vehicle_computer` (`apps/central_vehicle_computer/main.cpp`) builds every component, starts them in a fixed order, and runs the cycle until `SIGINT` or `SIGTERM`. It holds no logic of its own.

## Usage

```bash
./build/apps/central_vehicle_computer          # on vcan0
./build/apps/central_vehicle_computer vcan1    # on another interface
```

## Start-up

1. **Construct** every component. Constructors only store their dependencies (ADR 0009).
2. **Initialise** the managers in execution order: health monitor, engine, brakes, the vehicle state manager (after adding the fault entries of the health monitor and the three units), then lighting. Each `init()` registers its status identifier with the dispatcher, which accepts registrations only before its first `step()` (`SW_CANRX_015`). If any `init()` fails, the program exits with an error.
3. **Register the tasks** with the scheduler: dispatcher, health monitor, engine manager, brakes manager, vehicle state manager, lighting manager. The dispatcher runs first (`SW_CANRX_014`); the reporting managers (engine, brakes) run before the vehicle state manager, which uses their faults of the same cycle, and before the lighting manager, which reads the brake unit status of the same cycle (ADR 0002, `SW_LGT_001`).
4. **Open the bus**, then **start the receive thread**: the bus is opened before the thread starts (`sw_can_rx.sdoc`).
5. **Run** the scheduler. The signal handler only calls `requestStop()`, which stores an atomic flag.

## Shutdown

After `run()` returns: stop the receive thread, then close the bus, then print the scheduler statistics, the receive, E2E and send counts, the vehicle state, and the active faults of each unit.

## Memory

The receive queue (512 frames) has static storage, so it does not depend on the stack size. Every other component lives in `main`'s frame and outlives the scheduler run. Each component states its own no-allocation requirement (ADR 0005).
