#!/usr/bin/env bash
#
# compile.sh — build a 32bit firmware (polysynth, fxrack, tessera, master or noop) for one board and JP1 setting.
#
# Usage (board, firmware and JP1 in any order; menus ask for the board and JP1 if missing):
#   ./compile.sh                  # pick the board; master on s4, polysynth on s3 / es1
#   ./compile.sh s4               # S4 board (CS4272): master
#   ./compile.sh s4 noop          # S4: the noop firmware (noise check)
#   ./compile.sh s3 p             # polysynth for S3, JP1 = p
#   ./compile.sh es1 fxrack p     # fxrack for ES1 (also: p fxrack es1, ...)
#   ./compile.sh s3 master        # master on an ES8388 board (no MIDI: no JP1 setting)
#
set -euo pipefail

source "$(dirname "${BASH_SOURCE[0]}")/../../../opt/checkout-owner.sh"
require_checkout_owner "$@"

source "$(dirname "${BASH_SOURCE[0]}")/jumper.sh" "${1:-}" "${2:-}" "${3:-}"
exec "$TOOLS_DIR/compile.sh"
