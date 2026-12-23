#!/usr/bin/env bash
#
# flash.sh — build and flash the MCC firmware of a 32bit app (tessera) via UPDI.
#
# Usage:
#   ./flash.sh                          # pick JP1 and the UPDI port
#   ./flash.sh p|d                      # pick the UPDI port
#   ./flash.sh p /dev/ttyACM0           # explicit port
#   ./flash.sh p tessera [port]         # name the sketch (default: tessera)
#   PROGRAMMER=serialupdi ./flash.sh d  # see opt/attiny1616-tools/flash.sh
#
set -euo pipefail

source "$(dirname "${BASH_SOURCE[0]}")/../../../../opt/checkout-owner.sh"
require_checkout_owner "$@"

source "$(dirname "${BASH_SOURCE[0]}")/jumper.sh" "${1:-}" "${2:-}"
exec "$TOOLS_DIR/flash.sh" "${@:$((JUMPER_ARGC + 1))}"
