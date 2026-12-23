#!/usr/bin/env bash
#
# jumper.sh — sourced by compile.sh / flash.sh. Resolves the board (= the audio
# codec), the firmware (polysynth|fxrack|tessera|master|noop) and the JP1 MIDI input setting,
# and exports them for opt/esp32-tools.
#
# Board, firmware and JP1 setting may come in any order as the first arguments
# (`s4 master`, `s3 p fxrack`, `fxrack p`), or from $BOARD / $FIRMWARE / $JP1.
# Whatever is not given is picked from a menu: first the board, then the
# firmware (only those the board can run), then JP1 (only for a MIDI firmware).
# compile.sh skips the firmware menu (default: master on s4, polysynth on the
# ES8388 boards). JUMPER_ARGC = how many arguments were consumed (flash.sh
# passes the rest on as the port).
#
#   s4   CS4272 carrier (S4, hardware/s4/): codec = I2S clock master on its 24.576 MHz
#        oscillator, 48 kHz. No MIDI, no CV inputs: master, and noop (inputs passed
#        to the outputs with no processing: for finding where noise comes from).
#   s3   ES8388 carrier (S3, hardware/s3/): the ESP32-S3 makes MCLK on GPIO21, 44.1 kHz.
#   es1  ES8388 carrier with its own clock (ES1, hardware/es1/): Y2 11.2896 MHz,
#        ES8388 = I2S master, 44.1 kHz.
#
#   p   JP1 1-2 (protected NPN front end): RX inverted (UART_SIGNAL_RXD_INV)
#   d   JP1 2-3 (direct, as Bread Modular): no inversion
#
# master and noop have no MIDI: they need no JP1 setting (`./compile.sh s4 master`),
# and one given anyway is ignored.

FW_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TOOLS_DIR="$FW_DIR/../../../opt/esp32-tools"
BOARDS=(s4 s3 es1)
DEFAULT_BOARD=s4
FIRMWARES=(polysynth fxrack tessera master noop)
NO_MIDI_FIRMWARES=(master noop)
SETTINGS=(p d)

board_info() {
  case "$1" in
    s4) echo "CS4272 carrier (S4, latest), 48 kHz" ;;
    s3) echo "ES8388 carrier (S3), ESP32-S3 makes MCLK, 44.1 kHz" ;;
    es1) echo "ES8388 carrier with its own clock (ES1), 44.1 kHz" ;;
  esac
}
board_firmwares() {
  case "$1" in
    s4) echo "master noop" ;;
    *) echo "polysynth fxrack tessera master" ;;  # noop: S4 only
  esac
}
board_default_firmware() { case "$1" in s4) echo master ;; *) echo polysynth ;; esac; }

in_list() { local x="$1"; shift; [[ -n "$x" ]] && case " $* " in *" $x "*) true ;; *) false ;; esac; }
uses_midi() { ! in_list "${1:-}" "${NO_MIDI_FIRMWARES[@]}"; }
is_firmware() { in_list "${1:-}" "${FIRMWARES[@]}"; }
is_setting() { in_list "${1:-}" "${SETTINGS[@]}"; }
is_board() { in_list "${1:-}" "${BOARDS[@]}"; }
board_runs() { in_list "$2" $(board_firmwares "$1"); }

# menu <title> <default or ""> <items...>: sets MENU_PICK.
menu() {
  local title="$1" default="$2" i mark sel
  shift 2
  local items=("$@")
  echo "==> $title"
  for i in "${!items[@]}"; do
    mark=""
    [[ "${items[$i]}" == "$default" ]] && mark="  (default)"
    echo "  $((i + 1))) ${MENU_LABELS[$i]:-${items[$i]}}$mark"
  done
  while true; do
    if [[ -n "$default" ]]; then
      printf "Enter number (1-%d, Enter = %s): " "${#items[@]}" "$default"
    else
      printf "Enter number (1-%d): " "${#items[@]}"
    fi
    if ! read -r sel; then
      echo >&2
      echo "No input: give the choice on the command line (see the usage above)." >&2
      exit 1
    fi
    if [[ -z "$sel" && -n "$default" ]]; then
      MENU_PICK="$default"
      return
    elif [[ "$sel" =~ ^[0-9]+$ ]] && (( sel >= 1 && sel <= ${#items[@]} )); then
      MENU_PICK="${items[$((sel - 1))]}"
      return
    fi
    echo "Invalid selection. Try again." >&2
  done
}

JUMPER_ARGC=0
ARG_BOARD=""
ARG_FIRMWARE=""
ARG_JP1=""
for arg in "${1:-}" "${2:-}" "${3:-}"; do
  if [[ -z "$ARG_BOARD" ]] && is_board "$arg"; then
    ARG_BOARD="$arg"
  elif [[ -z "$ARG_FIRMWARE" ]] && is_firmware "$arg"; then
    ARG_FIRMWARE="$arg"
  elif [[ -z "$ARG_JP1" ]] && is_setting "$arg"; then
    ARG_JP1="$arg"
  else
    break
  fi
  JUMPER_ARGC=$((JUMPER_ARGC + 1))
done
# An unknown first argument that is not a port is a typo, not a port.
if [[ $JUMPER_ARGC -eq 0 && -n "${1:-}" && "${1}" != /* ]]; then
  echo "Unknown argument '$1' (expected a board: ${BOARDS[*]}, a firmware: ${FIRMWARES[*]}," \
    "a JP1 setting: ${SETTINGS[*]}, or a port)" >&2
  exit 1
fi

BOARD="${ARG_BOARD:-${BOARD:-}}"
FIRMWARE="${ARG_FIRMWARE:-${FIRMWARE:-}}"
JP1="${ARG_JP1:-${JP1:-}}"

if [[ -n "$FIRMWARE" ]] && ! is_firmware "$FIRMWARE"; then
  echo "Unknown firmware '$FIRMWARE' (expected: ${FIRMWARES[*]})" >&2
  exit 1
fi

# 1) Board = audio codec. A firmware given first limits the menu to the boards that run it.
if [[ -z "$BOARD" ]]; then
  CHOICES=()
  for b in "${BOARDS[@]}"; do
    [[ -z "$FIRMWARE" ]] || board_runs "$b" "$FIRMWARE" && CHOICES+=("$b")
  done
  DEFAULT="$DEFAULT_BOARD"
  in_list "$DEFAULT" "${CHOICES[@]}" || DEFAULT="${CHOICES[0]}"
  MENU_LABELS=()
  for b in "${CHOICES[@]}"; do MENU_LABELS+=("$(printf '%-4s %s' "$b" "$(board_info "$b")")"); done
  menu "Select the board (audio codec):" "$DEFAULT" "${CHOICES[@]}"
  MENU_LABELS=()
  BOARD="$MENU_PICK"
fi
if ! is_board "$BOARD"; then
  echo "Unknown BOARD '$BOARD' (expected: ${BOARDS[*]})" >&2
  exit 1
fi

# 2) Firmware, from those the board runs.
read -r -a BOARD_FIRMWARES <<< "$(board_firmwares "$BOARD")"
if [[ -z "$FIRMWARE" ]]; then
  if [[ ${#BOARD_FIRMWARES[@]} -eq 1 ]]; then
    FIRMWARE="${BOARD_FIRMWARES[0]}"
    echo "==> Firmware: $FIRMWARE (the only one for $BOARD)"
  elif [[ "${ASK_FIRMWARE:-0}" == 1 ]]; then
    menu "Select the firmware to flash:" "$(board_default_firmware "$BOARD")" "${BOARD_FIRMWARES[@]}"
    FIRMWARE="$MENU_PICK"
  else
    FIRMWARE="$(board_default_firmware "$BOARD")"
  fi
fi
if ! board_runs "$BOARD" "$FIRMWARE"; then
  echo "Firmware '$FIRMWARE' does not run on board $BOARD (it runs: ${BOARD_FIRMWARES[*]})" >&2
  exit 1
fi

# 3) JP1, for the MIDI firmwares only.
if ! uses_midi "$FIRMWARE"; then
  JP1=""
elif [[ -z "$JP1" ]]; then
  MENU_LABELS=("p  (JP1 1-2 = protected input)" "d  (JP1 2-3 = direct input)")
  menu "Select the JP1 MIDI input setting on the board:" "" "${SETTINGS[@]}"
  MENU_LABELS=()
  JP1="$MENU_PICK"
fi

case "$JP1" in
  "") MIDI_DEFINES="" ;;
  p) MIDI_DEFINES="MIDI_RX_INVERT=1" ;;
  d) MIDI_DEFINES="MIDI_RX_INVERT=0" ;;
  *)
    echo "Unknown JP1 setting '$JP1' (expected: ${SETTINGS[*]})" >&2
    exit 1
    ;;
esac

# CODEC_CS4272: the S4 board (CS4272 driver, S4 pins, 48 kHz). CODEC_CLOCK_MASTER: the codec makes
# the I2S clocks and the ESP32-S3 is a slave (S4, ES1); 0 = the ESP32-S3 makes MCLK (S3).
case "$BOARD" in
  s4) CODEC_DEFINES="CODEC_CS4272=1 CODEC_CLOCK_MASTER=1" ;;
  s3) CODEC_DEFINES="CODEC_CS4272=0 CODEC_CLOCK_MASTER=0" ;;
  es1) CODEC_DEFINES="CODEC_CS4272=0 CODEC_CLOCK_MASTER=1" ;;
esac
# Only master and noop know CODEC_CS4272 (polysynth / fxrack never run on S4).
case "$FIRMWARE" in master | noop) ;; *) CODEC_DEFINES="${CODEC_DEFINES#CODEC_CS4272=0 }" ;; esac

if [[ -n "$JP1" ]]; then
  echo "==> 32bit $FIRMWARE firmware, board $BOARD, JP1=$JP1 ($MIDI_DEFINES $CODEC_DEFINES)"
else
  echo "==> 32bit $FIRMWARE firmware, board $BOARD ($CODEC_DEFINES)"
fi
export BOARD FIRMWARE
export ESP32_PROJECT_ROOT="$FW_DIR/$FIRMWARE"
export ESP32_DEFINES="${MIDI_DEFINES:+$MIDI_DEFINES }$CODEC_DEFINES"
