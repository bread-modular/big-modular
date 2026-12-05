# multi-mix agent entry point

Read the root `AGENTS.md`, then this module's `Code.md`, `README.md` and `docs/research.md`. Paths here
are relative to the module.

## Current state

- **S3 schematics** (2026-11-10, `docs/research.md` sections 5 and 9), ERC 0 both: carrier
  `hardware/multi-mix.kicad_sch`, 232 parts (modules/usb-audio-max power and PCM3168A at 48 kHz; 4 channel +
  2 return inputs, AC-coupled; SEND A / SEND B / MAIN outputs on U7 and host-assigned USB 1 / USB 2 outputs
  (DAC4/DAC5, J9/J10) on U8 (OPA1678, NE5532DR since 2026-11-19); 15 RV09 pots on a 74HC4067, RV1-RV3 on their own R65/C50 +3V3_POTB filter;
  NORM patch-detect probe; CLK OUT (J6) / CLK IN (J7) 2x5 IDC daisy-chain clock link, clock only; MCU strips
  J12/J13, 2 x 1x12) and MCU board `hardware/multi-mix-mcu.kicad_sch`, 27 parts (usb-audio-max MCU board with
  the mux, probe and LINK_N pins, I2C pull-ups and the DIN1 series resistor; strips J112/J113). Jack and pot
  references are modules/4mix's.
- **R1 routing, both boards** (2026-11-10, manual divide and conquer, batches in `research/route/`): carrier
  and MCU board native DRC 0 / unconnected 0 / parity 0, no exclusions, no vias in SMD pads (codec thermal vias
  only), no In1 tracks, courtyards >= 1.00 mm from the edge, SMD >= 2 mm from pot/jack pads. Carrier: all 200
  SMD parts on B, In1 GND, In2 +3V3 with a +5VA island (codec, input drivers, finger to the regulator) and two
  +3V3_C islands. MCU board: single-sided (every part on F, user), outline extended to the carrier top with a
  notch for MS3 and the IN4-jack notch, USB-C unchanged (X84.1 Y21), 3225 crystal. J15 SWD and SW1/SW2 moved on
  the carrier B side (`docs/geometry.json`). Through-hole positions are P3's and fixed (user).
- **R2 fab-review fixes** (2026-11-11, `docs/research.md` section 10, batches in the ignored `research/fab-fix/`):
  carrier schematic S4 (C21/C27 1 uF 0402 C52923; nets `REF_NR`, `CODEC_ADR1` labelled), codec supply caps at
  their pins and VREF 10 uF caps under pins 59/60, MCU USB per modules/usb-audio (`tools/check_usb.py` passes,
  In2 GND island, stackup recorded), SCKI 52 mm, Q1 B tab pour + thermal vias, no right-angle corners,
  1.0 mm service silk + J15 legend. Both boards ERC 0 / DRC 0 / unconnected 0 / parity 0; shared `check`
  ref/pin/net equal on both (standoffs: blank reference + `MechanicalID`, as usb-audio-max).
- **Datasheet review** (`docs/research.md` 6a): CH32V307 I2S rated 8 MHz < 12.288 MHz BCK -> SPI-slave fallback
  pins tied on the MCU board (PB14 on PB15, PA15/PB3 on PB12/PB13); PCM3168A slave BCK duty margin 5.7 ns
  (4-unit limit), no SCKI phase rule, ADC/DAC reset to slave, SEAD resets to differential.
- **MIDI IN: carrier S5 / R3, MCU board S4 / R3, panel P4** (2026-11-11, user, `docs/research.md` section 11,
  batches in the ignored `research/midi/`): TS jack J11 above USB 1 (X94.85 Y67.9, panel hole H35), R85 100k
  pull-up, R86 10k + D4 BAT54S clamp -> `MIDI_RX` -> J13.11 / J113.11 (was a third GND) -> PA10 = USART1_RX,
  not inverted; the firmware is to forward it as USB-MIDI. CLK IN J7 is now an unshrouded 2x5 pin header
  4.42 mm higher on the same edge (pin 1 X95.82 Y48.5); J8 power did not move. Carrier 236 parts, MCU board 27.
  Both boards ERC 0 / DRC 0 / unconnected 0 / parity 0, shared `check` ref/pin/net and source manifests equal,
  `tools/check_usb.py` passes, new SMD >= 2.20 mm from pot/jack pads.
- **Carrier R4 + panel P5** (2026-11-19, `docs/research.md` section 12): B.Cu GND pour for the codec heat and the
  USB-C slot 1.5 mm longer downwards, both from the first modules/usb-audio-max board. MCU board unchanged (R3).
- **Panel P6** (2026-11-23, user, from the modules/32bit fab review; uncommitted): USB-C slot 9.5 -> 11.0 x 5.2 mm,
  same centre, top and bottom edge (the 9.5 mm slot's round ends cut 0.034 mm into the shell's rounded upper
  corners; now 0.27 mm round the upper half; MS3 hole 3.8 mm and the USB label 1.8 mm away, as before). FR4 panel
  (DRC 0), `docs/geometry.json`, printed panel and the `jlcpcb/main/` panel set regenerated; carrier set untouched,
  manifests equal.
- **Pin 1 silk at the clock headers** (2026-11-20, user, `docs/research.md` 12c; as modules/usb-audio-max): B silk
  filled triangle + `1` east of J7 pin 1 (CLK IN, unshrouded), `1` beside the J6 footprint triangle (CLK OUT);
  `CLK IN - NOT POWER` 4.85 mm lower. Silk only, still R4: DRC 0 / unconnected 0 / parity 0, shared `check` equal,
  `main/carrier` re-exported (only the B silk Gerber changed).
- **JLCPCB export** (2026-11-11, `jlcpcb/README.md`): `jlcpcb/main/` (carrier bottom Economic, 203 parts / 46
  rows, + panel) and `jlcpcb/mcu/` (top Economic, 25 parts / 13 rows); strict-live audit 34 Basic / 22
  Extended / C1562 unresolved by the tool (user checked JLCPCB 2026-11-19: 1,770,712 in stock). Not supplier-accepted, not built. Re-export after any source change (the shared
  `check` fails on manifest drift).
- C211-C216 = C107043 since 2026-11-19 (C33353 was pre-order only; `docs/research.md` 12b). No pre-order parts:
  every code needs free stock (`canPresaleNumber`) >= need and minimum purchase 1.
- J101 courtyard 0.53 mm to the MS3 notch and MS3 courtyard 0.98 mm to the edge: user OK for the prototype
  (2026-11-19). Open: the 10 Extended R/C placements (user decision); firmware steps 3-7, bench. Do not rerun
  `tools/build_layout.py` (it would park the SMD parts again).
- **Firmware 0.1.0** (2026-12-01, `firmware/README.md`, plan steps 1-2): modules/usb-audio-max 1.1.0 ported to the
  MCU board's pins (bring-up in the ignored `research/bringup/`); USB `1209:0005` (DFU `1209:0006`), UAC2 6 in /
  4 out, USB-MIDI ports Knobs / MIDI IN (USART1 forwarding PC-tested, not with a source), console; codec HPF on, no
  DC calibration. Flashed on the first board (SMD assembled, jacks and pots not soldered): streams clean, jack ->
  DAC mapping checked by the zero flags.
- **Firmware 0.2.0** (2026-12-01, uncommitted, plan step 3 + the knob part of step 4): mixer (`src/mixer.c`, as
  modules/4mix: SEND A / B post-fader, OUT = MAIN x (channels + returns), linear gains, 5.3 ms gain smoothing,
  clipped and counted, nominal 7.07 / 7.2 V trim, not calibrated; RTN = jack + host channel until patch detect),
  15 knobs through the mux as MIDI CCs (CC7 / CC91 / CC93, channels 1-5), `knob` console override. PC test 24
  checks and `tools/mixtest.py` 28 checks on the board pass (knobs from the console), 3 min streaming clean. Not
  tried with pots or at the jacks; patch detect and the clock-slave start open.
- **Firmware 0.3.0 + `firmware/monitor/`** (2026-12-01, uncommitted; user: show the 6 inputs, all CCs and the
  levels, and send a mix out of the USB jacks): SysEx `F0 7D 4D 4D 01 F7` on the Knobs port sends all 15 knob CCs;
  a changed knob waits as one (latest) value while no program reads the port and MIDI IN messages are dropped
  after 100 ms unread, so nothing old piles up (0.2.0 queued ~260 CCs). The monitor (`monitor/run.sh`, web page on
  localhost:3010, Python + numpy, ALSA via ctypes) shows in / post meters, the 15 knobs, a Knobs and a decoded
  MIDI IN log, and plays the firmware's mix law computed on the PC from the inputs + CCs to USB 1 / USB 2 (or a
  send, an input, a 1 kHz 1 V tone); host RTN feeds silent. Bench (pots / jacks soldered, user audio): dump and
  no-backlog checked with `amidi`; PC OUT on USB 1 / 2 within 0.5 % of the module's OUT peak (7-bit CCs), tone
  1.000 V, IN 2 straight 1:1; streaming clean. MIDI IN still not tried with a source.

- **Firmware 0.4.3** (2026-12-02, uncommitted, `firmware/README.md`; 0.4.0-0.4.2 are described there too): fixes
  the click + about 0.7 s of silence the user had in a set (about every 20-30 min of USB streaming). It was the
  firmware restarting the codec after one failed read of its once-a-second I2C check; the read failed because
  `CTLR1` was written while a STOP was pending, which left a second STOP request behind (an interrupt race, so
  only under USB streaming load). `src/codec.c` I2C transfers rewritten (ACK never enabled, `STAR2` read only to
  clear ADDR, bus clear + peripheral reset after a failed transfer), the restart needs 3 failed checks in a row,
  `status` has an `I2C:` line, `i2cfail <n>` is the bench test. Flashed on the first board: 164,207 reads while
  streaming, 0 failed (0.4.1: 9 in 18,693); then 30 min with the user playing into it: 0 restarts, every counter 0,
  no gap in the recording. Ported to modules/usb-audio-max 1.1.1 (same code and check) and
  modules/usb-audio 1.1.1 (same read, no check): both compiled only, not flashed.
- **Firmware 0.4.4** (2026-12-03, uncommitted, flashed on the first board; user: sync the DAW to the knobs): MAIN sends no CC any
  more; turning it (every 1/64 of the travel) sends the other 14 knobs' CCs. Port open and the SysEx request send 14
  too; the monitor's PC mix takes MAIN as fully up. PC tests pass; on the board
  33 sends of 14 CCs while MAIN went from 85 to 100 % (counters, `firmware/README.md`); CC contents and a DAW open.

## Boundaries

Shared tools stay in `../../opt/`. `tools/kicad-project.json` / `kicad-project-mcu.json` are the shared-tool
profiles of the two boards (shared `check` runs since P1).
Raw reports go in the ignored `research/`. Placement and routing are manual, group by
group, straight on the boards (root `AGENTS.md`); the through-hole parts stay where they are. No merges, pushes, orders or uploads.

Holes under 0.3 mm on the carrier: the 36 x 0.2 / 0.5 mm PCM3168A thermal holes and ten 0.2 / 0.5 mm routed
vias at the codec. Exported before the root 0.3 mm hole rule and inside JLCPCB's free range
(4-layer, >= 0.5 mm pads): do not re-route just for this, bring them to 0.3 mm when the board is next changed.
