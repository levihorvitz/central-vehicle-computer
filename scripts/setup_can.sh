#!/usr/bin/env bash
# Sets up a real CAN interface, such as a USB-CAN adapter: its bit rate, listen-only mode, and whether the
# kernel restarts the controller by itself after a bus-off (ADR 0025). Safe to run more than once.
#
# Usage: scripts/setup_can.sh [--interface can0] [--bitrate 500000] [--listen-only] [--restart-ms N]
#
#   --listen-only   The controller never transmits: no frame, no acknowledgement, no error frame. Use it for
#                   the first connection to a bus, to check the bit rate without disturbing the bus.
#   --restart-ms N  Restart the controller N ms after a bus-off; 0 turns it off. Without the option the
#                   setting is left as it is: off unless set before, so the controller stays bus-off until
#                   restarted by hand with: sudo ip link set <interface> type can restart
#                   Leave it off in the car: a controller that went bus-off there has a cause to find first.
set -euo pipefail

usage() {
    sed -n '5,12p' "$0" | sed 's/^# \{0,1\}//'
}

interface=can0
bitrate=500000
listen_only=off
restart_ms=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        --interface) interface="$2"; shift 2 ;;
        --bitrate) bitrate="$2"; shift 2 ;;
        --listen-only) listen_only=on; shift ;;
        --restart-ms) restart_ms="$2"; shift 2 ;;
        -h | --help) usage; exit 0 ;;
        *) echo "unknown option: $1" >&2; usage >&2; exit 2 ;;
    esac
done

if ! [[ "${bitrate}" =~ ^[0-9]+$ && "${restart_ms}" =~ ^[0-9]*$ ]]; then
    echo "--bitrate and --restart-ms take a number" >&2
    exit 2
fi

# restart-ms only when asked for: some kernels refuse even 0 for a driver that cannot restart its controller.
settings=(bitrate "${bitrate}" listen-only "${listen_only}")
if [[ -n "${restart_ms}" ]]; then
    settings+=(restart-ms "${restart_ms}")
fi

# The kernel changes these settings only while the interface is down.
sudo ip link set "${interface}" down
sudo ip link set "${interface}" type can "${settings[@]}"
sudo ip link set "${interface}" up
ip -details link show "${interface}"
