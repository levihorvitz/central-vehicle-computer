#!/usr/bin/env bash
# End-to-end smoke test on vcan0: runs the real programs together, as separate processes on the real
# SocketCAN bus and the real clock, and checks what the unit tests with fakes cannot: the main() of each
# program, start-up and shutdown, and the processes talking to each other.
#
#   1. Simulation stage: the six simulated units and the central computer. The vehicle state must be
#      Normal with no lamp, no DTC stored, and the self-test of every unit must pass.
#   2. The web dashboard: the page and the event stream (needs curl; skipped without it).
#   3. Car stage: the simulated OBD-II ECU and the drive logger. A drive must be logged with the vehicle's
#      values, and the diagnostic tool must read the ECU's fault codes.
#
# Usage: scripts/smoke_test.sh [build directory, default build]
# Needs vcan0 (scripts/setup_vcan.sh). Exits 0 if every check passes.
set -uo pipefail

BUILD_DIR="${1:-build}"
APPS="${BUILD_DIR}/apps"
INTERFACE="vcan0"
DASHBOARD_PORT=18080
WORK_DIR="$(mktemp -d)"
PIDS=()
FAILURES=0

cleanup() {
    for pid in "${PIDS[@]}"; do
        kill -TERM "${pid}" 2> /dev/null
    done
    wait 2> /dev/null
    rm -rf "${WORK_DIR}"
}
trap cleanup EXIT

pass() { echo "PASS  $1"; }
fail() {
    echo "FAIL  $1"
    FAILURES=$((FAILURES + 1))
}

# check <description> <command...>: passes when the command succeeds.
check() {
    local description="$1"
    shift
    if "$@" > /dev/null 2>&1; then pass "${description}"; else fail "${description}"; fi
}

# start <name> <program> [arguments...]: runs a program in the background, without a terminal, so the
# simulated units read no keys. Its output goes to <name>.log in the work directory.
start() {
    local name="$1"
    shift
    "$@" < /dev/null > "${WORK_DIR}/${name}.log" 2>&1 &
    PIDS+=("$!")
    eval "PID_${name}=$!"
}

# stop <name>: SIGTERM, as systemd stops a service, then waits for the program to exit.
stop() {
    local pid_var="PID_$1"
    kill -TERM "${!pid_var}" 2> /dev/null
    wait "${!pid_var}" 2> /dev/null
}

running() {
    local pid_var="PID_$1"
    kill -0 "${!pid_var}" 2> /dev/null
}

if ! ip link show "${INTERFACE}" > /dev/null 2>&1; then
    echo "${INTERFACE} is not up: run scripts/setup_vcan.sh first" >&2
    exit 2
fi
for program in central_vehicle_computer simulated_engine_unit simulated_brakes_unit simulated_lighting_unit \
    simulated_body_units web_dashboard diagnostic_tool simulated_obd_ecu drive_logger; do
    if [[ ! -x "${APPS}/${program}" ]]; then
        echo "${APPS}/${program} not found: build first (cmake --build ${BUILD_DIR})" >&2
        exit 2
    fi
done

echo "== Simulation stage on ${INTERFACE}"
start lighting "${APPS}/simulated_lighting_unit" "${INTERFACE}"
start engine "${APPS}/simulated_engine_unit" "${INTERFACE}"
start brakes "${APPS}/simulated_brakes_unit" "${INTERFACE}"
start body "${APPS}/simulated_body_units" "${INTERFACE}"
sleep 0.5
start cvc "${APPS}/central_vehicle_computer" "${INTERFACE}" "${WORK_DIR}/dtcs.txt"
start dashboard "${APPS}/web_dashboard" "${INTERFACE}" "${DASHBOARD_PORT}"
sleep 2 # The units' start-up (1 s) and power-on self-tests (200 ms), with a margin.

for name in lighting engine brakes body cvc dashboard; do
    check "${name} is running" running "${name}"
done

read_output="$("${APPS}/diagnostic_tool" read "${INTERFACE}" 2>&1)"
if [[ "${read_output}" == *"0 stored DTCs"* ]]; then
    pass "no DTC stored"
else
    fail "no DTC stored: ${read_output}"
fi

for unit in engine brakes lighting battery doors aircon; do
    output="$("${APPS}/diagnostic_tool" selftest "${unit}" "${INTERFACE}" 2>&1)"
    if [[ "${output}" == *"self-test passed"* ]]; then
        pass "self-test of ${unit} passes"
    else
        fail "self-test of ${unit} passes: ${output}"
    fi
done

if command -v curl > /dev/null 2>&1; then
    page="$(curl -s --max-time 2 "http://127.0.0.1:${DASHBOARD_PORT}/")"
    if [[ "${page}" == *"CENTRAL VEHICLE COMPUTER"* ]]; then pass "dashboard page served"; else fail "dashboard page served"; fi
    events="$(curl -s --max-time 1 "http://127.0.0.1:${DASHBOARD_PORT}/events")"
    for expected in '"central":"ok"' '"amber":false,"red":false' '"state":"Normal"' '"battery":{"fresh":"ok"'; do
        if [[ "${events}" == *"${expected}"* ]]; then
            pass "dashboard event has ${expected}"
        else
            fail "dashboard event has ${expected}"
        fi
    done
else
    echo "SKIP  dashboard checks: curl not installed"
fi

stop dashboard
stop cvc
check "the central computer saved its DTC file" test -f "${WORK_DIR}/dtcs.txt"
for name in body brakes engine lighting; do
    stop "${name}"
done

echo "== Car stage on ${INTERFACE}"
mkdir -p "${WORK_DIR}/drives"
start ecu "${APPS}/simulated_obd_ecu" "${INTERFACE}"
sleep 0.5
start logger "${APPS}/drive_logger" "${INTERFACE}" none "${WORK_DIR}/drives"
sleep 3
check "drive logger is running" running logger

vehicle_dtcs="$("${APPS}/diagnostic_tool" vehicle-dtcs "${INTERFACE}" 2>&1)"
if [[ "${vehicle_dtcs}" == *"P0420"* && "${vehicle_dtcs}" == *"P0171"* ]]; then
    pass "the vehicle's DTCs are read"
else
    fail "the vehicle's DTCs are read: ${vehicle_dtcs}"
fi

stop logger
stop ecu
csv="$(ls "${WORK_DIR}"/drives/drive_*.csv 2> /dev/null | head -n 1)"
if [[ -n "${csv}" ]]; then
    pass "a drive was logged"
    samples=$(($(wc -l < "${csv}") - 1))
    if ((samples >= 10)); then pass "the drive has ${samples} samples"; else fail "the drive has ${samples} samples, want 10 or more"; fi
    # The second sample on: coolant (field 8) and module voltage (field 9) read from the ECU.
    if awk -F, 'NR > 2 && $8 != "" && $9 != "" { found = 1 } END { exit !found }' "${csv}"; then
        pass "the samples have the vehicle's values"
    else
        fail "the samples have the vehicle's values"
    fi
    check "the drive has a summary" test -f "${csv%.csv}.summary.txt"
else
    fail "a drive was logged"
fi
if grep -q "failed writes 0" "${WORK_DIR}/logger.log"; then pass "no failed write"; else fail "no failed write"; fi

echo
if ((FAILURES == 0)); then
    echo "All checks passed."
    exit 0
fi
echo "${FAILURES} check(s) failed. Logs are in ${WORK_DIR} (kept)."
trap - EXIT
for pid in "${PIDS[@]}"; do kill -TERM "${pid}" 2> /dev/null; done
exit 1
