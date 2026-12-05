#!/usr/bin/env bash
#
# flash.sh [fw.elf] — build (unless an image is given) and write it over SWD
# with an ST-Link and OpenOCD (target/stm32g0x.cfg): program, verify, reset.
#
# Wire the probe to the module's 1x5 SWD header (+3V3 = VTref sense, SWDIO,
# SWCLK, GND, NRST) and power the module from its Eurorack header.
# OPENOCD_INTERFACE overrides the probe config (default interface/stlink.cfg;
# interface/cmsis-dap.cfg for a DAPLink).
#
set -euo pipefail

TOOLS_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=../checkout-owner.sh
source "$TOOLS_DIR/../checkout-owner.sh"
require_checkout_owner "$@"
source "$TOOLS_DIR/common.sh"
source "$TOOLS_DIR/../managed-os.sh"

if [[ -n "${1:-}" ]]; then
  IMAGE="$1"
  [[ -f "$IMAGE" ]] || die "$IMAGE not found"
else
  "$TOOLS_DIR/compile.sh"
  activate_stm32
  IMAGE="$STM32_BUILD_DIR/$STM32_TARGET.elf"
fi

OPENOCD="$(find_openocd)" || die "openocd not found. Run ./setup.sh first.$(os_hint)"
echo "==> openocd: $OPENOCD"

INTERFACE="${OPENOCD_INTERFACE:-interface/stlink.cfg}"
case "$INTERFACE" in
  *cmsis-dap*) USB_VID=0d28 ;;   # DAPLink / CMSIS-DAP (ARM mbed)
  *) USB_VID=0483 ;;             # ST-Link
esac

# Never sudo on a managed OS: its udev rules cover the probe; a probe that is still
# not accessible is reported in one line.
SUDO=()
if managed_os; then
  managed_os_usb_access "$USB_VID" || exit 1
elif [[ "$(uname -s)" == Linux ]] && ! grep -qs "$USB_VID" /etc/udev/rules.d/*.rules /lib/udev/rules.d/*.rules; then
  SUDO=(sudo)   # no udev rule for the probe (see setup.sh)
fi

# A blank STM32G0 latches FLASH_ACR.EMPTY at power-on and keeps booting the
# system bootloader after the first program + reset; clear it before the reset.
"${SUDO[@]}" "$OPENOCD" -f "$INTERFACE" -f target/stm32g0x.cfg \
  -c "program {$IMAGE} verify" -c "mmw 0x40022000 0 0x10000" -c "reset run" -c "exit"
