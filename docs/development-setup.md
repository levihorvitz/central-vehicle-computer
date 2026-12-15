# Development environment setup

Everything needed to build, test and contribute to this repository, from a Windows laptop to green tests. Follow the steps in order. If a step does not work as written, fix this document in your first pull request.

## The one rule

**Everything happens inside Linux. Windows is only the window.**

- The repository lives in your Linux home folder (`~/central-vehicle-computer`). Never edit its files through Windows File Explorer.
- Run every command in the Ubuntu terminal. If your prompt starts with `PS`, you are in Windows PowerShell: switch to Ubuntu.
- VS Code must be connected to WSL: the bottom-left corner shows **WSL: Ubuntu**.

## 1. WSL and Ubuntu 24.04

In **PowerShell as administrator**:

```powershell
wsl --install -d Ubuntu-24.04
```

Restart the computer, open **Ubuntu** from the Start menu, and choose a Linux user name and password. Then update the system:

```bash
sudo apt update && sudo apt upgrade -y
```

## 2. Base tools

```bash
sudo apt install -y build-essential cmake git can-utils pipx unzip clang-format-18 clang-tidy-18 gcovr
pipx ensurepath
```

Close the terminal and open a new one, so that `~/.local/bin` is on your `PATH`.

## 3. GitHub CLI (official repository)

Do not use the `gh` from Ubuntu's own archive: versions 2.45 and 2.46 are broken against the current GitHub API.

```bash
(type -p wget >/dev/null || (sudo apt update && sudo apt install wget -y)) \
  && sudo mkdir -p -m 755 /etc/apt/keyrings \
  && out=$(mktemp) && wget -nv -O$out https://cli.github.com/packages/githubcli-archive-keyring.gpg \
  && cat $out | sudo tee /etc/apt/keyrings/githubcli-archive-keyring.gpg > /dev/null \
  && sudo chmod go+r /etc/apt/keyrings/githubcli-archive-keyring.gpg \
  && echo "deb [arch=$(dpkg --print-architecture) signed-by=/etc/apt/keyrings/githubcli-archive-keyring.gpg] https://cli.github.com/packages stable main" | sudo tee /etc/apt/sources.list.d/github-cli.list > /dev/null \
  && sudo apt update \
  && sudo apt install gh -y
gh --version
```

Log in, and choose: **GitHub.com**, **HTTPS**, **Yes** (authenticate Git), **Login with a web browser**. Open the URL it prints in your Windows browser and enter the code.

```bash
gh auth login
```

## 4. Git settings

```bash
git config --global user.name "Your Name"
git config --global user.email "you@example.com"
git config --global core.pager "less -FRX"
git config --global fetch.prune true
```

- `core.pager "less -FRX"`: short output is printed directly; long output opens a pager, which you leave with **q** (not Ctrl+Z).
- `fetch.prune true`: every fetch and pull removes references to branches deleted on GitHub.

## 5. Clone the repository

```bash
gh repo clone levihorvitz/central-vehicle-computer ~/central-vehicle-computer
cd ~/central-vehicle-computer
```

## 6. Python tools

```bash
pipx install strictdoc
pipx install cantools
```

- `strictdoc` manages the requirements (`docs/requirements/`).
- `cantools` checks and displays the communication matrix (`icd/central_vehicle_computer.dbc`).

## 7. Build and test

```bash
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

The first `cmake` downloads GoogleTest. The last line must end with `100% tests passed`.

Before opening a pull request, run `scripts/build_and_test.sh`. It builds and tests the release, AddressSanitizer + UBSan and ThreadSanitizer configurations with warnings as errors, as CI does.

Then run `scripts/lint.sh`. It checks the formatting of every C++ file with clang-format (`.clang-format`), checks that no ADR is still Proposed (`scripts/check_adr_status.py`), and runs clang-tidy (`.clang-tidy`) on `src/` and `apps/`, as CI does. To fix the formatting of a file: `clang-format-18 -i <file>`.

`ctest` also runs the software-in-the-loop test (`sil_tests`): the whole central computer with the six simulated units in virtual time, checked against the reaction times of the system requirements ([design](design/sil_test.md)).

Finally run `scripts/smoke_test.sh` (vcan0 up first). The unit tests run against fakes; the smoke test runs the real programs together on vcan0 and the real clock: the six simulated units with the central computer (vehicle state Normal, no DTC, every unit's self-test passes), the web dashboard (with `curl`), and the drive logger with the simulated OBD-II ECU (a drive logged with the vehicle's values, the vehicle's DTCs read). It prints PASS or FAIL for each check and keeps the programs' logs when a check fails.

## 8. Virtual CAN

The simulated car runs on a virtual CAN bus, `vcan0`:

```bash
sudo modprobe vcan
sudo ip link add dev vcan0 type vcan
sudo ip link set up vcan0
```

Check it with two terminals: run `candump vcan0` in the first and `cansend vcan0 123#DEADBEEF` in the second. The frame must appear in the first terminal.

`vcan0` disappears on every restart. If `modprobe vcan` fails, the kernel has no virtual CAN module; the unit tests do not need it, so continue and raise it with the team.

### A real CAN adapter

A USB-CAN adapter appears as `can0`. Set its bit rate, and whether the kernel restarts it after a bus-off, with `scripts/setup_can.sh` ([ADR 0025](adr/0025-can-bus-off.md)). The first time on a bus, connect listen-only: the adapter then transmits nothing at all, not even acknowledgements or error frames, and `candump can0` shows whether the bit rate is right:

```bash
scripts/setup_can.sh --listen-only    # can0 at 500 kbit/s; candump can0 must show clean frames
scripts/setup_can.sh                  # then normal mode; no automatic restart after a bus-off
```

Some cars keep the OBD-II port's bus quiet until a tester sends a request; then listen-only shows nothing, which does not mean the bit rate is wrong. In listen-only mode run only `candump`, not the drive logger: depending on the kernel and the driver, frames sent in that mode may be dropped without an error. After a bus-off, `ip -details link show can0` shows the state, and `sudo ip link set can0 type can restart` restarts the controller once the cause is fixed. On a bench with real units, `--restart-ms 100` restarts it automatically.

## 9. VS Code

1. Install VS Code on **Windows**, and its **WSL** extension (Microsoft).
2. From the Ubuntu terminal: `cd ~/central-vehicle-computer && code .`
3. Check the bottom-left corner shows **WSL: Ubuntu**.
4. In the Extensions view, install these **in WSL** (button **Install in WSL: Ubuntu**):
   - **C/C++** (Microsoft)
   - **CMake Tools** (Microsoft) — select the **GCC 13** kit when asked
   - **Git Graph**
   - **Markdown Preview Mermaid Support**
5. Settings: enable **Files: Trim Trailing Whitespace**.

If you use Claude Code, read `CLAUDE.md` first: it never commits, pushes or opens pull requests in this repository.

## 10. Everyday commands

| Task | Command |
| --- | --- |
| Build and run all tests | `cmake --build build -j && ctest --test-dir build --output-on-failure` |
| Build and test all CI configurations (before a pull request) | `scripts/build_and_test.sh` |
| Run the programs together on vcan0 (before a pull request) | `scripts/smoke_test.sh` |
| Check formatting, ADR status and clang-tidy (before a pull request) | `scripts/lint.sh` |
| Change a fault, or add one: edit `config/faults.xml`, then generate the fault table and `config/faults.cfg` | `PYTHONPATH=tools python3 -m fault_table_generator` |
| Test the fault table generator | `(cd tools && python3 -m unittest discover -s fault_table_generator/tests -t .)` |
| Change a severity in an installed `faults.cfg` by hand, then rewrite its END line | `scripts/update_checksum.py <file>` |
| Coverage report (needs `vcan0`) | `scripts/coverage.sh`, then open `build-coverage/report/index.html` |
| Browse the requirements | `strictdoc server .`, then open http://127.0.0.1:5111 |
| Show the communication matrix | `cantools dump icd/central_vehicle_computer.dbc` |
| Run the scheduler demo | `./build/apps/scheduler_demo 5` |
| Run the central computer on `vcan0` | `./build/apps/central_vehicle_computer` |
| Run the simulated units | `./build/apps/simulated_engine_unit`, `./build/apps/simulated_brakes_unit`, `./build/apps/simulated_lighting_unit`, `./build/apps/simulated_body_units` (battery, doors, A/C) |
| Watch the bus on the terminal dashboard | `./build/apps/terminal_dashboard` |
| Open the web dashboard | `./build/apps/web_dashboard`, then `http://localhost:8080/`; from a phone see [the dashboard design](design/dashboard.md) |
| Read or clear the central computer's DTCs | `./build/apps/diagnostic_tool read`, `./build/apps/diagnostic_tool clear` |
| Set up a real CAN adapter (bit rate, listen-only, restart after bus-off) | `scripts/setup_can.sh --help` |
| Run the car stage at the desk | `./build/apps/simulated_obd_ecu`, then `./build/apps/drive_logger vcan0 none drives` ([design](design/drive_logger.md)) |
| Read the car's fault codes | `./build/apps/diagnostic_tool vehicle-dtcs` (`can0`; or `vcan0` with the simulated ECU) |
| Run a unit's self-test | `./build/apps/diagnostic_tool selftest engine` (or `brakes`, `lighting`, `battery`, `doors`, `aircon`) |
| See local and GitHub branches | `git branch -vv` |

## 11. How we work

- Every change goes through a branch and a pull request; `main` is protected.
- Pull requests need one approval and green CI, and are merged with **Squash and merge**.
- Work is tracked as GitHub issues on the project board; changes to the ICD or approved requirements start as a change request.
- Read before your first change: `docs/coding-guidelines.md`, `docs/architecture.md`, `docs/adr/`, `docs/requirements/README.md`, `docs/icd/README.md`.

After a pull request is merged:

```bash
git switch main && git pull
git branch -D <branch>
```

### Making a release

Releases follow semantic versioning and are built by CI from a tag ([ADR 0019](adr/0019-versioning-and-releases.md)).

1. In a pull request, set the new version in `project(central_vehicle_computer VERSION x.y.z)` in `CMakeLists.txt`, and merge it.
2. Tag `main` with an annotated tag and push the tag:

   ```bash
   git switch main && git pull
   git tag -a vx.y.z -m "vx.y.z — <what it brings>"
   git push origin vx.y.z
   ```

3. The release workflow builds, tests and packages the tagged commit and attaches `central_vehicle_computer-x.y.z-linux-x86_64.tar.gz` and `SHA256SUMS` to the release, creating it if needed. To give the release a title of your own, create it right after pushing the tag, before the workflow ends: `gh release create vx.y.z --verify-tag --title "<title>" --generate-notes`.

Every program prints its version: `./build/apps/central_vehicle_computer --version`.

## Troubleshooting

| Symptom | Cause and fix |
| --- | --- |
| Prompt starts with `PS` | You are in PowerShell. Open the Ubuntu terminal, or reopen VS Code in WSL (`WSL: Reopen Folder in WSL`). |
| Files named `...:Zone.Identifier` appear | Files were copied from Windows through File Explorer. Delete them, and move downloads with `mv /mnt/c/Users/<you>/Downloads/<file> .` instead. |
| `Permission denied` on a script | Run `chmod +x <script>` once. |
| `[1]+ Stopped` after a git command | You left the pager with Ctrl+Z. Use **q**; clean up with `jobs` and `kill %1`. |
| `gh` prints a GraphQL "Projects (classic)" error | Old `gh` from Ubuntu's archive. Install it from the official repository (step 3). |
| VS Code shows errors but the build passes | IntelliSense is out of date: run `Developer: Reload Window`. |
