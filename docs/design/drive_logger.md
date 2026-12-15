# Detailed design — Car stage: the drive logger

`drive_logger` runs on the Raspberry Pi in the car ([ADR 0017](../adr/0017-car-stage-drive-logger.md)). It reads the car with OBD-II through the CAN interface in real-vehicle mode, reads the GPS receiver, estimates the gear and logs every drive. systemd supervises it with its service watchdog ([ADR 0018](../adr/0018-systemd-watchdog.md)).

Requirements: `sw_obd.sdoc` (`SW_OBD_*`), `sw_gps.sdoc` (`SW_GPS_*`), `sw_gear.sdoc` (`SW_GEAR_*`), `sw_drive_log.sdoc` (`SW_LOG_*`), `sw_watchdog.sdoc` (`SW_WDG_*`).

```mermaid
flowchart LR
    CAN(["can0<br/>OBD-II port"]) --> RX["Receive thread<br/>+ dispatcher"]
    RX --> OBD["CObdPoller<br/>01 0D/0C/05/42 on 0x7DF<br/>≤ 20 per second"]
    OBD -->|"requests"| CAN
    GPSDEV(["/dev/serial0<br/>NMEA"]) --> GPS["CGpsReceiver<br/>RMC"]
    OBD --> V[("SVehicleValues")]
    GPS --> G[("SGpsStatus")]
    V --> LOG["CDriveLogger<br/>+ CGearEstimator"]
    G --> LOG
    LOG -->|"SPSC queue"| W["CDriveLogWriter<br/>thread"]
    W --> FILES[("drives/drive_*.csv<br/>drive_*.summary.txt")]
    SCH["Scheduler 50 Hz"] -.->|"onAlive()"| WD["CSystemdWatchdog"] -.->|"WATCHDOG=1"| SD["systemd"]
```

## Cycle

Tasks in order: dispatcher, OBD poller, GPS receiver, drive logger. Nothing in the cycle waits: the poller sends a request in one cycle and takes its answer in a later one, the GPS port is non-blocking, and files are written by the writer thread.

## OBD poller (`CObdPoller`)

- **Requests:** `02 01 <PID>` on `0x7DF`, PIDs `0D`, `0C`, `05`, `42` in turn, one outstanding at a time, at most one per cycle (`SW_OBD_001`).
- **Rate:** `CRequestRateLimiter` keeps the times of the last 20 requests and allows another only when the oldest is at least 1 s old: a sliding window, so no second, wherever it starts, has more than 20 (`SW_OBD_002`). With answers in time, each value is read five times a second.
- **Answers:** the dispatcher holds `0x7E8`–`0x7EF`. The first single frame `41 <PID> <data>` of the right length for the outstanding PID is taken and decoded (`SW_OBD_004`):

| PID | Value | Formula (SAE J1979) |
| --- | --- | --- |
| `0D` | vehicle speed | A km/h |
| `0C` | engine speed | (256 A + B) / 4 rpm |
| `05` | coolant temperature | A − 40 °C |
| `42` | control-module voltage | (256 A + B) / 1000 V |

- `7F 01 <code>` (PID not supported) ends the request; no answer within 100 ms is a timeout (`SW_OBD_003`).
- **Published:** `SVehicleValues` every cycle; a value not read again for 1 s is unknown (`SW_OBD_005`).
- **The car's fault codes:** `diagnostic_tool vehicle-dtcs` sends `03` to `0x7E0` and lists the answer from `0x7E8` (`SW_OBD_007`), with the bus in real-vehicle mode too.

## GPS (`CGpsReceiver`)

`CNmeaLineReader` assembles sentences from the bytes read in each cycle (at most 512); `hasValidChecksum()` and `parseRmc()` take the fix of RMC sentences from any talker with status A: UTC, latitude, longitude, speed over ground in km/h (knots × 1.852) (`SW_GPS_001`, `SW_GPS_002`). The numbers are parsed by hand rather than with `strtod`, which depends on the locale. The fix is published with the monotonic time its sentence was read, and dropped after 2 s without a new one (`SW_GPS_003`).

**Time** (`gps::timestampNow()`, `SW_GPS_005`): with a fix, UTC of the fix plus the monotonic time since it was read, marked synchronised; without, the system clock, marked not synchronised. Its error is the latency of the RMC sentence after the second it reports; the 1 ms of `SYS_TIME_001` needs the PPS pulse, planned with the hardware.

## Gear (`CGearEstimator`)

Engine speed over vehicle speed is fixed in each gear of a manual car. The estimator takes the gear whose configured rpm per km/h is nearest to the measured one, if within 8 %; below 10 km/h or 600 rpm it gives none (`SW_GEAR_001`, `SW_GEAR_002`).

The ratios in `include/app/vehicle_config.hpp` are **placeholders**. To measure them, drive at steady speed for a while in each gear, then take the median of `engine_speed_rpm / vehicle_speed_kmh` over the samples of each stretch of the CSV file. Gears of a 5-speed box differ by 20 % or more, well apart for an 8 % tolerance.

## Drive log

- **Drives** (`CDriveLogger`, `SW_LOG_001`): a drive starts when the engine speed is known and above 0, and ends 30 s after the engine stops, or when the logger stops (`finish()`).
- **Samples** (`SW_LOG_002`): every 200 ms, the timestamp, the position and GPS speed, the four values and the gear. `CSpeedComparison` adds GPS speed minus vehicle speed for samples with both and the car at 10 km/h or more (`SW_LOG_004`).
- **Files** (`CDriveLogWriter`, `SW_LOG_003`): the records go through a lock-free queue of 256 to the writer thread. Each drive is `drives/drive_<start UTC>.csv`, created with `O_EXCL` so an earlier drive is never overwritten, a line per sample; at the end the file is synced and `drive_<start UTC>.summary.txt` written:

```
utc,synchronised,latitude_deg,longitude_deg,gps_speed_kmh,vehicle_speed_kmh,engine_speed_rpm,coolant_temp_degc,module_voltage_v,gear
2026-12-02T14:05:09.250Z,1,32.793500,34.990250,51.2,50,2350,88,14.19,3
```

An unknown value is an empty field. The text is formatted with `snprintf` into fixed buffers and written with `write(2)` (ADR 0005).

## Watchdog (`CSystemdWatchdog`)

The scheduler calls `onAlive()` after each completed cycle; the feeder sends `WATCHDOG=1` to `NOTIFY_SOCKET` at most every half `WATCHDOG_USEC` (`SW_WDG_001`), `READY=1` after start-up and `STOPPING=1` on a clean stop (`SW_WDG_002`). `deploy/drive_logger.service` sets `WatchdogSec=10`, `Restart=always`, `RestartSec=2` (`SW_WDG_003`).

## Running it

At the desk, without the car (`scripts/setup_vcan.sh` first):

```bash
./build/apps/simulated_obd_ecu                 # e: engine, +/-: speed, 1-5: gear
mkdir -p drives && ./build/apps/drive_logger vcan0 none drives
./build/apps/diagnostic_tool vehicle-dtcs vcan0  # the simulated ECU's P0420 and P0171
```

In the car: a CAN HAT on the Pi, wired to the OBD-II port (CAN high on pin 6, CAN low on pin 14). The bit rate of the diagnostic CAN is usually 500 kbit/s (ISO 15765-4 allows 250 or 500); check it first listen-only, so the adapter transmits nothing ([development setup](../development-setup.md#a-real-can-adapter)):

```bash
scripts/setup_can.sh --listen-only    # candump can0: clean frames, or a quiet bus
scripts/setup_can.sh                  # normal mode, no automatic restart after a bus-off
./build/apps/drive_logger can0 /dev/serial0 drives 9600
```

If the adapter goes bus-off, the bus refuses the requests (`kBusOff`, counted as failed sends), the values become unknown after 1 s, and the summary at shutdown gives the number of bus-offs. The adapter stays off until it is restarted by hand ([ADR 0025](../adr/0025-can-bus-off.md)).

Then install the service (`deploy/drive_logger.service`).

## Requirement coverage

| Requirement | Where |
| --- | --- |
| `SW_OBD_001` Requests | `CObdPoller::sendNextRequest()`, `kPids` |
| `SW_OBD_002` Rate limit | `CRequestRateLimiter`, `CObdPoller::step()` |
| `SW_OBD_003` No answer | `CObdPoller::step()`, `kResponseTimeout` |
| `SW_OBD_004` Answers | `CObdPoller::handleResponse()`, `decodePid()` |
| `SW_OBD_005` Published values | `CObdPoller::publish()`, `kValueMaxAge` |
| `SW_OBD_006` Sending without waiting | `CObdPoller` |
| `SW_OBD_007` Vehicle fault codes | `diagnostic_tool vehicle-dtcs` |
| `SW_GPS_001` NMEA sentences | `CNmeaLineReader`, `hasValidChecksum()` |
| `SW_GPS_002` Fix | `parseRmc()` |
| `SW_GPS_003` Published fix | `CGpsReceiver::step()`, `kFixMaxAge` |
| `SW_GPS_004` Reading without waiting | `CGpsReceiver::step()`, `CPosixSerialPort` |
| `SW_GPS_005` Timestamps | `gps::timestampNow()` |
| `SW_GEAR_001`, `SW_GEAR_002` Gear | `CGearEstimator::estimate()` |
| `SW_LOG_001` Drives | `CDriveLogger::step()`, `finish()` |
| `SW_LOG_002` Samples | `CDriveLogger::sample()`, `formatSample()` |
| `SW_LOG_003` Files | `CDriveLogWriter` |
| `SW_LOG_004` Speed comparison | `CSpeedComparison`, `formatSummary()` |
| `SW_WDG_001`, `SW_WDG_002` Watchdog | `CSystemdWatchdog` |
| `SW_WDG_003` Service | `deploy/drive_logger.service` |
