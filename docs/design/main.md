# Detailed design — Start-up and shutdown (`main`)

The executable `central_vehicle_computer` (`apps/central_vehicle_computer/main.cpp`) builds every component, starts them in a fixed order, and runs the cycle until `SIGINT` or `SIGTERM`. It holds no logic of its own.

## Usage

```bash
./build/apps/central_vehicle_computer          # on vcan0
./build/apps/central_vehicle_computer vcan1    # on another interface
./build/apps/central_vehicle_computer vcan0 /var/lib/cvc/dtcs.txt   # with another DTC file (default cvc_dtcs.txt)
```

## Start-up

1. **Construct** every component. Constructors only store their dependencies (ADR 0009).
2. **Load the stored DTCs** from the DTC file (`SW_DIAG_004`); a damaged file is reported and not used (`SW_DIAG_005`). Then **initialise** the diagnostic server, which registers `0x7E5`, and the managers in execution order: health monitor, engine, brakes, the vehicle state manager (after adding the fault entries of the health monitor and the three units), lighting, then the dashboard manager and the DTC recorder (after adding the same fault entries with their DTCs). Each `init()` registers its status identifier with the dispatcher, which accepts registrations only before its first `step()` (`SW_CANRX_015`). If any `init()` fails, the program exits with an error.
3. **Register the tasks** with the scheduler: dispatcher, diagnostic server, health monitor, engine manager, brakes manager, vehicle state manager, lighting manager, dashboard manager, DTC recorder. The dispatcher runs first (`SW_CANRX_014`), then the diagnostic server, so a clear takes effect in the same cycle; the reporting managers (engine, brakes) run before the vehicle state manager, which uses their faults of the same cycle, and before the lighting manager, which reads the brake unit status of the same cycle (ADR 0002, `SW_LGT_001`). The dashboard manager and the DTC recorder run last, after every fault of the cycle is published.
4. **Open the bus**, then **start the receive thread** (the bus is opened before the thread starts, `sw_can_rx.sdoc`) and the **DTC writer thread**.
5. **Run** the scheduler. The signal handler only calls `requestStop()`, which stores an atomic flag.

## Shutdown

After `run()` returns: stop the receive thread, close the bus, stop the DTC writer and write the stored DTCs once more, then print the scheduler statistics, the receive, E2E and send counts (with the failed DASHBOARD_STATUS sends), the vehicle state, the active faults of each unit, and the stored DTCs.

## Memory

The receive queue (512 frames) has static storage, so it does not depend on the stack size. Every other component lives in `main`'s frame and outlives the scheduler run. Each component states its own no-allocation requirement (ADR 0005).
