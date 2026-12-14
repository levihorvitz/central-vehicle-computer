# Detailed design — The central vehicle computer and its start-up and shutdown

The system is one class, `app::CCentralVehicleComputer` (`include/app/central_vehicle_computer.hpp`, library `cvc_app`). It owns every component and wires them together, starts them in a fixed order, runs the cycle until `requestStop()`, shuts them down and prints a summary, all in `run()`.

The program `central_vehicle_computer` (`apps/central_vehicle_computer/main.cpp`) only brings the system up: it reads the arguments, creates the system clock, the SocketCAN bus and the system, sends `SIGINT` and `SIGTERM` to `requestStop()`, and calls `run()`. It holds no logic of its own. The clock and the bus are injected, so the same system can run on another clock and bus. An optional liveness listener is notified at the end of every cycle; the [software-in-the-loop test](sil_test.md) uses it to run the simulated units around the computer, on the fake clock and in-memory buses.

## Usage

```bash
./build/apps/central_vehicle_computer          # on vcan0
./build/apps/central_vehicle_computer vcan1    # on another interface
./build/apps/central_vehicle_computer vcan0 /var/lib/cvc/dtcs.txt   # with another DTC file (default cvc_dtcs.txt)
./build/apps/central_vehicle_computer vcan0 cvc_dtcs.txt /etc/cvc/faults.cfg   # with another fault configuration
```

The fault configuration defaults to `config/faults.cfg`, relative to the directory the program is started from: the repository's root in development. Without the file the default severities are used ([fault configuration](fault_configuration.md)).

## Start-up

1. **Construct** every component. Constructors only store their dependencies (ADR 0020).
2. **Load the stored DTCs** from the DTC file (`SW_DIAG_004`); a damaged file is reported and not used (`SW_DIAG_005`). **Load the fault configuration** (`SW_CFG_003`); a rejected file is reported, the defaults are used and the health monitor raises P0602 (`SW_CFG_002`, `SW_HLT_007`). Give the health monitor and each unit manager the severities of its faults, by their DTCs (`setFaultSeverities()`, ADR 0023). Then add the fault entries of the health monitor and the six units, from one table (`SFaultSource`), to every component that reads them: the vehicle state manager, the dashboard manager and the DTC recorder (with their DTCs), and, for the six units, the initiated self-test runner. Then connect the initiated self-test runner to the diagnostic server, and **initialise** every task in execution order (ADR 0020). Each manager's `init()` registers its status identifier with the dispatcher (the diagnostic server registers `0x7E5`), which accepts registrations only before its first `step()` (`SW_CANRX_015`). If any `init()` fails, the program prints the name of the task and exits with an error.
3. **Register the tasks** with the scheduler, in the same order. Both steps walk one table of tasks (`STask`: name and `ITask*`), so the order is stated once: dispatcher, diagnostic server, health monitor, engine, brakes, battery and doors managers, vehicle state manager, lighting and air conditioning managers, dashboard manager, initiated self-test runner, DTC recorder. The dispatcher runs first (`SW_CANRX_014`), then the diagnostic server, so a clear takes effect in the same cycle; the reporting managers run before the vehicle state manager, which uses their faults of the same cycle, the doors manager after the brakes manager, for the vehicle speed of the same cycle (`SW_DOR_003`), and the reacting managers after it: lighting reads the brake unit status (`SW_LGT_001`) and air conditioning the vehicle state (`SW_AC_001`) of the same cycle (ADR 0002). The dashboard manager, the self-test runner and the DTC recorder run last, after every fault of the cycle is published.
4. **Open the bus**, then **start the receive thread** (the bus is opened before the thread starts, `sw_can_rx.sdoc`) and the **DTC writer thread**.
5. **Run** the scheduler. The signal handler only calls `requestStop()`, which stores an atomic flag.

## Shutdown

After the scheduler stops, still in `run()`: stop the receive thread, close the bus, stop the DTC writer and write the stored DTCs once more, then print the scheduler statistics, the receive counts, for each unit its E2E counts and active faults (from the `SFaultSource` table), the vehicle state, the failed sends of every message the central computer sends, and the stored DTCs.

## Memory

The system holds the receive queue (512 frames) and the DTC store, so `main` gives it static storage, with the clock and the bus: it does not depend on the stack size. The three are built in that order, so the system is destroyed before the bus and the clock it refers to. Each component states its own no-allocation requirement (ADR 0005).
