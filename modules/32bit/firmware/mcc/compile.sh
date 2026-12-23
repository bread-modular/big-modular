#!/usr/bin/env bash
#
# compile.sh — build the MCC firmware of a 32bit app (tessera) for one JP1 setting.
#
# Usage:
#   ./compile.sh            # pick JP1 interactively
#   ./compile.sh p|d        # p = JP1 1-2 (protected), d = JP1 2-3 (direct)
#   ./compile.sh p tessera  # name the sketch (default: tessera)
#
set -euo pipefail

source "$(dirname "${BASH_SOURCE[0]}")/../../../../opt/checkout-owner.sh"
require_checkout_owner "$@"

source "$(dirname "${BASH_SOURCE[0]}")/jumper.sh" "${1:-}" "${2:-}"
exec "$TOOLS_DIR/compile.sh"
