#!/usr/bin/env bash
# managed-os.sh — managed-OS detection for the opt/*-tools flash and setup scripts
# (sourced, not run).
#
# A managed OS ships the firmware toolchains as OS packages under
# /opt/big-modular/<family> together with the udev rules for every probe and
# bootloader these scripts open (the USB nodes and the serial ports belong to
# the uucp group), and gives its user no sudo. There the scripts never call
# sudo and never install udev rules or change groups; a device they cannot
# open is reported in one line. Detected the same way each common.sh selects
# the OS toolchains: /opt/big-modular exists. BIG_MODULAR_MANAGED_OS=1 / 0
# forces it on / off. Elsewhere (Ubuntu, macOS) nothing changes.

BIG_MODULAR_OS_ROOT=/opt/big-modular

managed_os() {
  case "${BIG_MODULAR_MANAGED_OS:-}" in
    1) return 0 ;;
    0) return 1 ;;
  esac
  [[ -d "$BIG_MODULAR_OS_ROOT" ]]
}

# Managed OS only: one line on stderr and status 1 when USB device vid[:pid] is
# on the bus but none of its nodes is read/writable by this user. Status 0 when
# one is, when none is attached (the flash tool reports that) and on other hosts.
managed_os_usb_access() { # vid[:pid]
  local vid="${1%%:*}" pid="" dev node found=()
  [[ "$1" != *:* ]] || pid="${1##*:}"
  managed_os || return 0
  for dev in /sys/bus/usb/devices/*; do
    [[ -f "$dev/idVendor" && -f "$dev/busnum" && -f "$dev/devnum" ]] || continue
    [[ "$(<"$dev/idVendor")" == "$vid" ]] || continue
    [[ -z "$pid" || "$(<"$dev/idProduct")" == "$pid" ]] || continue
    node="$(printf '/dev/bus/usb/%03d/%03d' "$(<"$dev/busnum")" "$(<"$dev/devnum")")"
    [[ -r "$node" && -w "$node" ]] && return 0
    found+=("$vid:$(<"$dev/idProduct") ($node)")
  done
  [[ ${#found[@]} -gt 0 ]] || return 0
  echo "Error: USB device ${found[*]} is not accessible to $(id -un); the managed OS udev rules (group uucp) should cover it: replug it, or ask the operator (no sudo on a managed OS)." >&2
  return 1
}
