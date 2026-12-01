#!/bin/sh
# Multi-Mix monitor: the 6 inputs, the 15 knobs and the MIDI IN jack on a web page, and a
# mix made on the PC played to the USB 1 / USB 2 jacks (monitor.py). Linux, Python 3 + numpy.
# Whatever listens on the port is stopped first (an earlier monitor).
#
#   ./run.sh                 then open http://localhost:3010
#   ./run.sh --lan           also from other machines (http://<this machine>:3010)
#   PORT=3011 ./run.sh       another port
#   ./run.sh --help          more options (--usb1 / --usb2 sources, --latency-ms)
set -eu
port=${PORT:-3010}
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)

listeners() {
    if command -v lsof >/dev/null 2>&1; then
        lsof -nP -t -iTCP:"$port" -sTCP:LISTEN 2>/dev/null || true
    elif command -v ss >/dev/null 2>&1; then
        ss -H -ltnp "sport = :$port" 2>/dev/null | grep -o 'pid=[0-9]*' | cut -d= -f2 | sort -u || true
    fi
}

pids=$(listeners)
if [ -n "$pids" ]; then
    echo "Port $port is in use: stopping PID $(echo $pids | tr '\n' ' ')"
    kill $pids 2>/dev/null || true
    n=0
    while [ -n "$(listeners)" ] && [ "$n" -lt 30 ]; do sleep 0.1; n=$((n + 1)); done
    if [ -n "$(listeners)" ]; then
        echo "Could not free port $port (another user's process?)." >&2
        exit 1
    fi
fi
exec python3 -B "$here/monitor.py" --port "$port" "$@"
