#!/usr/bin/env bash
#
# flash.sh — build and flash a 32bit firmware (polysynth, fxrack, tessera, master or noop) over the USB-C port.
#
# Usage (board, firmware and JP1 in any order; menus ask for what is missing, see jumper.sh):
#   ./flash.sh                               # menus: board (audio codec), firmware, JP1, port
#   ./flash.sh s4 [port]                     # S4 board (CS4272): pick master or noop
#   ./flash.sh s4 noop [port]                # S4: IN -> OUT, no processing (noise check)
#   ./flash.sh s3|es1 p|d fxrack|tessera|polysynth [port]   # an ES8388 board, a MIDI firmware
#   ./flash.sh s3|es1 master [port]          # master on an ES8388 board (no JP1 setting)
#   ./flash.sh s4 master /dev/ttyACM0        # explicit port (macOS: /dev/cu.usbmodemXXXX)
#   MONITOR=1 ./flash.sh s3 p fxrack         # open the serial monitor after flashing
#
set -euo pipefail

source "$(dirname "${BASH_SOURCE[0]}")/../../../opt/checkout-owner.sh"
require_checkout_owner "$@"

ASK_FIRMWARE=1 source "$(dirname "${BASH_SOURCE[0]}")/jumper.sh" "${1:-}" "${2:-}" "${3:-}"
exec "$TOOLS_DIR/flash.sh" "${@:$((JUMPER_ARGC + 1))}"
