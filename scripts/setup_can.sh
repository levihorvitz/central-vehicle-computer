#!/usr/bin/env bash
# Sets up a real CAN interface, such as a USB-CAN adapter: its bit rate, listen-only mode, and whether the
# kernel restarts the controller by itself after a bus-off (ADR 0025). Safe to run more than once.
#
# Usage: scripts/setup_can.sh [--interface can0] [--bitrate 500000] [--listen-only] [--restart-ms 0]
#
#   --listen-only   The controller never transmits: no frame, no acknowledgement, no error frame. Use it for
#                   the first connection to a bus, to check the bit rate without disturbing the bus.
#   --restart-ms N  Restart the controller N ms after a bus-off. 0, the default, leaves it bus-off until it is
#                   restarted by hand with: sudo ip link set <interface> type can restart
#                   Keep 0 in the car: a controller that went bus-off there has a cause to find first.
set -euo pipefail

usage() {
    sed -n '5,11p' "$0" | sed 's/^# \{0,1\}//'
}

interface=can0
bitrate=500000
listen_only=off
restart_ms=0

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

if ! [[ "${bitrate}" =~ ^[0-9]+$ && "${restart_ms}" =~ ^[0-9]+$ ]]; then
    echo "--bitrate and --restart-ms take a number" >&2
    exit 2
fi

# The kernel changes these settings only while the interface is down.
sudo ip link set "${interface}" down
sudo ip link set "${interface}" type can bitrate "${bitrate}" restart-ms "${restart_ms}" listen-only "${listen_only}"
sudo ip link set "${interface}" up
ip -details link show "${interface}"
