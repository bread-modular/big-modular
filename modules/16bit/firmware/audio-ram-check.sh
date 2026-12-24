#!/usr/bin/env bash
#
# audio-ram-check.sh — check that a built app runs from RAM (copy_to_ram).
#
# The sampler, polysynth and cpx4 overrun the audio core when their code runs
# from flash: both cores then share the 16 KB XIP cache and the QSPI bus, also
# used by the PSRAM samples, and e.g. the P4 knob maths on core 0 stalled the
# sampler's audio core past the DAC FIFO (pops, 1.7.1). This script
# fails when code or constants of such an app are back in flash, or when less than
# HEAP_MIN bytes of RAM are left for the heap.
#
# Usage:
#   ./audio-ram-check.sh <app> [elf]    # elf default: 16bit/.build/16bit.elf
#
set -euo pipefail

FW_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
APP="${1:-}"
ELF="${2:-$FW_DIR/16bit/.build/16bit.elf}"
HEAP_MIN=$((128 * 1024))
[[ -n "$APP" ]] || { echo "Usage: ./audio-ram-check.sh <app> [elf]" >&2; exit 1; }
[[ -f "$ELF" ]] || { echo "No ELF at $ELF (build first)" >&2; exit 1; }

case "$APP" in
  sampler|polysynth|cpx4) ;;
  *) echo "==> RAM check: $APP runs from flash, nothing to check"; exit 0 ;;
esac

# shellcheck source=../../../opt/rp2350-tools/common.sh
source "$FW_DIR/../../../opt/rp2350-tools/common.sh"
BIN="$(find_toolchain)/bin" || { echo "No ARM toolchain (run ./setup.sh)" >&2; exit 1; }

SECTIONS="$("$BIN/arm-none-eabi-readelf" -SW "$ELF" | sed 's/\[ */[/')"
# The polysynth keeps its 1.1 MB of wavetables in flash (copied to RAM per table).
CHECK_SECTIONS=(.text .rodata)
[[ "$APP" != polysynth ]] || CHECK_SECTIONS=(.text)
# readelf: [Nr] Name Type Address Offset Size ... (an empty .rodata may stay in flash)
for section in "${CHECK_SECTIONS[@]}"; do
  read -r addr size <<< "$(awk -v s="$section" '$2 == s { print $4, $6 }' <<< "$SECTIONS")"
  if [[ ! "$addr" =~ ^20 && ! "$size" =~ ^0+$ ]]; then
    echo "==> RAM check FAILED for $APP: $section at 0x${addr:-?}, not in RAM" >&2
    exit 1
  fi
done

symbol() { "$BIN/arm-none-eabi-nm" "$ELF" | awk -v s="$1" '$3 == s { print $1 }'; }
free=$((0x$(symbol __HeapLimit) - 0x$(symbol end)))
if ((free < HEAP_MIN)); then
  echo "==> RAM check FAILED for $APP: only $free B left for the heap" >&2
  exit 1
fi
echo "==> RAM check OK for $APP (code and constants in RAM, $free B left for the heap)"
