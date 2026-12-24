# 32bit agent entry point

Read root `AGENTS.md`, then this module's `Code.md`, `README.md` and `docs/research.md`.
Module paths are module-relative.

## Current state

- **fxrack 0.2.0 (2026-12-24, uncommitted, built for S3 and ES1; not bench-tested yet)**: `firmware/fxrack/`;
  `firmware/README.md` section fxrack. Replaced the right-channel short comb resonator (CC 22/23) with the
  true SSB frequency shifter ported from 16bit `freqshift_fx.h` (`main/src/audio/bm_freq_shift.c`): CC 22 =
  bipolar shift (-2000..+2000 Hz, signed quadratic, center deadzone CC 62..65 = 0 Hz), CC 23 = feedback
  (0..0.85 internal, DC-blocked + soft-limited), no fine tune, fixed full wet (clean pass-through at 0 Hz +
  0 % feedback). Host tests (ASan + UBSan) pass (-67.97 dB worst image rejection across 50 Hz..16 kHz); S3
  (`p`) and ES1 (`p`) build with 0 warnings (`0x462f0` bytes). Open: bench test by ear (and ES1 codec start
  sequence still applies on ES1).
- **tessera 0.3.0 (2026-12-24, uncommitted, built for S3 and ES1; not bench-tested yet)**: `firmware/tessera/`, `firmware/mcc/tessera_mcc/`;
  `firmware/README.md` section tessera. User wants something like the Torso S-4 with one MCC and the 32bit, MODE kept as the
  motion recorder, and a filter as on CPX4. It replaces an earlier granular firmware whose sound the user disliked
  (removed 2026-12-23 at the user's request). User: 0.1.0 "works really well"; 0.2.0 makes LOCK 4 bars (was 2;
  2 under 81 BPM), user: "keep this for now"; 0.3.0 removes the dim 32bit LED for LOCK (MCC LEDs handle it),
  keeps unmoved controls live during playback (actual values, ignoring 1-step MCC flicker and CV noise),
  shortens the post-take settle guard to 1 beat before recorded curves shift with the current knob position,
  and adds a 1-step CC deadband on overdub/offset.
  Host tests 1329 pass, S3 / ES1 build with 0 warnings. Block time on ES1 (0.1.0):
  max 1.33 of 1.45 ms at the densest settings, 0 overflows, load limit holds ~15..20 grains there. 0.2.0 boots cleanly
  and follows the MIDI clock (0 overflows at a light setting; dense settings not re-measured). Open: 4-bar LOCK and 0.3.0 motion recorder by ear.
- **The bench board is ES1, and its codec needs a start sequence (measured 2026-12-22)**: Y2 11.2896 MHz drives the
  ES8388 MCLK, GPIO21 is open; an `s3` build on it gives 0.3 Hz clock-slip glitches. Master mode needs the I2S0
  slave GPIOs configured first, `MASTERMODE 0x84` before pulsing `CHIPPOWER 0xF3 -> 0x00` (resets STM + DEM + DLL),
  then waiting for SCLK on GPIO14 (27..125 ms); otherwise SCLK stays stuck high on ~50 % of boots. Done in
  `firmware/tessera/main/src/bm_audio.c`; the ES1 builds of `master`, `fxrack` and `polysynth` still need the same.
  Also use 24-bit words in 32-bit I2S slots (64 fs BCLK): 16-bit slots gave DAC glitches. 8 MB octal PSRAM works
  at 80 MHz. Open: U8 / +3V3 heat check.
- **The original S3 has the best noise handling, despite being the simplest (user, 2026-12-07)**: the CS4272
  of S4 did not fix the noise, which comes mostly from `master`; the software fixes (master 0.6.0: idle `spin`,
  parallel-bus expander) cure most of it on the original S3. By ear on the user's S3 board, not measured on S3
  (the bench figures below are from S4). Noted in `README.md` (versions table) and `Code.md` (S3).
- **The built S3 board is the bare-chip S3 (user, 2026-12-07: "it's the ESP32 chip version. Not the wroom")**:
  the restored `hardware/s3/` (commit `ea2fb5e`, 2026-11-15; no hardware change until the S4 commit `ccb3bfc`)
  is the board in the user's rack, so S2 (WROOM-1U) is not restored. On it the bare-chip circuit boots from
  U2 (W25Q128) on the 40 MHz crystal and takes firmware over its USB-C (master 0.4.2 earlier, 0.6.0 flashed by
  the user). Not shown by that: PSRAM (master does not enable it; fxrack's delay buffers would), and U8 /
  +3V3 heat.
- **One folder per version (2026-12-07, uncommitted; `Code.md` top, `jlcpcb/README.md`, `panels/README.md`)**:
  user: master 0.6.0 flashed on their S3 board, "it's way way better" (by ear, against 0.4.2; not measured, U8 /
  +3V3 heat with idle `spin` not checked); no ES1 board yet; "keep the original" and make S4 / S3 / ES1
  directories with their own version in hardware, JLCPCB and panels. Now `hardware/{s4,s3,es1}/`,
  `jlcpcb/{s4,s3,es1}/` (S4 keeps `main/` + `mcu/` inside `s4/`; `jlcpcb/README.md` is an index),
  `panels/{s4,s3,es1}/front-{pcb,cad}/`; tools `tools/` (S4), `tools/s3/`, `tools/es1/` (was `tools/es/`);
  docs `docs/` (S4), `docs/s3/`, `docs/es1/` (was `docs/es/`). S3 restored byte-exact from git (tree before
  `ccb3bfc`: S3 / R3 sources, its 2026-11-15 export, panel, generators, geometry, fit evidence). No KiCad or
  fab file changed; manifests and export reports carry the new paths (hashes re-verified; S3's absolute
  workspace paths now repo-relative). Shared `check` on S4 carrier, S4 MCU, S3, ES1: ERC 0, DRC 0 / 0 / 0, no
  exclusions, manifests equal; panel DRC 0 x 3; `check_edges.py` S4 as before; the three printed-panel scripts
  run in a scratch copy give byte-identical STLs (`research/split-2026-12-07/`). Outside the module, three
  template / source paths follow the move (path only): `devices/clock-center/tools/build_project.py`,
  `modules/multi-mix/tools/build_project.py`, `modules/4mix/tools/import_footprints.py`.
  **S3 holes:** its 18 footprint thermal vias (U1, U4) are 0.2 mm and its `.kicad_pro` minimum hole is 0.2
  (exported before the 0.3 mm rule): bring them to 0.3 mm when S3 is next changed, and re-export with the
  pre-order check before ordering it again (`jlcpcb/s3/README.md`). Entries below use the paths of their day
  (`hardware/` = now `hardware/s4/` from S4 on, `hardware/s3/` before; `*/es/` = now `*/es1/`).
- **master 0.6.0 on the ES8388 boards (2026-12-07, uncommitted; `firmware/README.md` master State and
  Steady supply current)**: user: "make all these changes to the other two" was meant as master on the
  ES8388 boards (S3 / ES1), not polysynth / fxrack: "Undo those". The polysynth 0.1.1 / fxrack 0.2.0 port
  (idle spin; fxrack input expander on CC 27) is reverted, both back to HEAD 0.1.0 (rebuilt S3 `p`, host
  tests pass). master needs no port: one source for S4 / S3 / ES1, so the S3 / ES1 builds already have
  the `test` / `noise` commands, idle `spin` (block rate 2756 Hz there), the expander and the page; only
  codec setup, pins and 44.1 kHz differ. Built S3 / ES1 / S4 0 warnings, host tests 1016 pass (they run at
  44.1 kHz), web check 110 pass. **Not flashed on an ES8388 board** (only the S4 board connected): flash
  with `./flash.sh s3 master`. Open: +3V3 regulator heat with `spin` on an ES8388 board; whether the
  user's S3 board (master 0.4.2, sleeping cores, 2756 Hz block rate) is the source of the 689 / 2756 Hz
  tone family on the S4 board's inputs.
- **master 0.6.0 (2026-12-07, uncommitted; `firmware/README.md` section Parallel bus expander)**: user: "the most
  [noise is] coming from Parallel", "add the expander FX before the compressor. We can turn it on if needed."
  Downward expander on the parallel bus before its compressor (`par_exp_*`: threshold -60, 1:4, range 40,
  attack 0.5 ms, hold 30 ms, release 150 ms; **off by default**), meter `gr_exp`, page slot Expander on the
  PARALLEL strip. Host tests 1016 pass, S4 + ES1 build 0 warnings. **Flashed on the first S4 board**
  (`hello|master|0.6.0`). Real output (user patched it to B2X2 IN1, live sources in, nothing playing): on
  0.5.2 -58.7 dBFS rms (half of it tones: 689 / 2756 / 5513 / 11025 Hz from a 44.1 kHz device, 2349 Hz,
  200 Hz family); on 0.6.0 with the user's settings **expander off -54.2 / on -65.8 dBFS rms** (A -55.9 /
  -67.3; gr_exp 40 dB in silence; `research/master/expander-2026-12-07/exp_ab.py`), left off (not saved).
  Page (user: "update the web UI", "show me how to run it"): phone strip-header padding fix (web check 110
  pass, no failure left), Firefox named as a Web Serial browser (the user's Firefox 161 drives the module).
  Run: `firmware/master/web/run.sh`, open `http://localhost:3000`, Connect.
- **master 0.5.2 (2026-12-07, uncommitted; `firmware/README.md` section Noise check switches)**: user: noop
  "way way quieter" than master, "when the ESP is getting busy, it adds noise". 0.5.1 added the bench `noise`
  command (LED PWM / steady, knob reads, idle cores, chain / sum / mute; not saved). Measured through the usb-audio
  2x2 (silence in): master -55 dBFS out vs noop's sum path -83; the difference is the chain's gain at the user's
  saved settings (**+35 dB below -40 dBFS in**), lifting the usb-audio board's -91 dBFS input noise; the busy CPU
  only adds a 3 kHz block-rate tone (-67 dBFS out after the gain; `mute` with full load is as quiet as idle).
  0.5.2: `noise idle sleep|spin1|spin`, **default `spin`** (both idle cores keep running): 3 kHz -67 -> -87 dBFS.
  Built (0 warnings), flashed on the first S4 board, default verified after power-up. Open: input gate /
  expander (proposed to the user), +3V3 current / U2 heat with `spin`, USB ground loop test (32bit USB-C out).
- **noop 0.3.0 (2026-12-07, uncommitted; `firmware/README.md` section noop)**: user on 0.2.0: "a bit" of noise,
  then "input 1 and 2 together and send the result [to] both outs". MCU pass now sums IN1 + IN2 per frame (64-bit,
  clipped at full scale, unity per input) to OUT1 and OUT2; codec loop stays stereo (the CS4272 loop can't mix).
  Flashed on the first S4 board: `noop_0.3.0`, 240 MHz, `CS4272 up`, 2999 blocks in the first second, 0 I2S
  overflows; not heard by me (no usb-audio board connected). 0.2.0 below is the unmixed version.
- **noop 0.2.0 (2026-12-07, replaced by 0.3.0)**: user: noop 0.1.0 (codec on, DAC
  fed zeros, MCU idle at 80 MHz) "produce no noise at all", now "a noise passover without doing any processing".
  `firmware/noop/` (S4 only; `./flash.sh s4 noop`): master's CS4272 driver and master's I2S unchanged (slave,
  16-frame blocks, 3 DMA buffers, core-1 task at top priority, 240 MHz, 1000 Hz tick); the task reads a block and
  writes the same buffer out, nothing else. MODE = MCU pass (LED on, boot) / codec loop (LED off: CS4272 LOOP bit,
  `CS4272_MODE2_LOOP` added to `bm_cs4272.h`, ESP32-S3 I2S stopped). Flashed on the first S4 board: 240 MHz,
  `CS4272 up`, 2999 blocks in the first second, 0 I2S overflows. Open: listening / measuring MCU pass vs codec loop
  vs master (usb-audio board not connected), MODE not pressed yet. The board runs noop now: flash master again to
  go back (its saved settings stay in NVS). 0.1.0 (silent, user) is replaced; its result is in the README.
- **S4 first bring-up + master 0.5.0 (2026-12-07, uncommitted; `firmware/README.md` sections Board and master /
  Bench test)**: user: first S4 board (CS4272) on USB, "allow to select the audio codec when flashing", master only
  for this board. `flash.sh` / `compile.sh` ask for the board first (`s4` default, `s3`, `es1`; also on the command
  line in any order), then the firmwares that board runs (s4: master only). master: CS4272 driver
  (`bm_cs4272.c`), S4 pins, 48 kHz, S4 pots / MODE / LED; `test` bench commands (tone / quiet / latency /
  capture over a loop cable). Flashed on the board: the MCU board boots (ESP32-S3R8, 16 MB flash, 40 MHz), the
  CS4272 answers and runs as clock master at 48 kHz. Loop OUT -> IN: gain -0.6 dB, flat to -0.27 dB at 22 kHz,
  THD+N -93..-97 dB (50 Hz..20 kHz, -6..-0.1 dBFS), noise -107 dBFS, crosstalk -108 dB, in -> out 2.19 ms; chain
  34 % / 37 % CPU. Host tests 964 pass; S3 / ES1 master, polysynth, fxrack still build. **Through a usb-audio
  board (crossed, same day; `firmware/README.md` Bench test):** the chain on the module equals `ms_render`
  (tone steps within 0.36 dB, demo loop envelopes within 0.36 dB, meters = render), 60 s tone with no click or
  dropout; noise in silence: -91 dBFS arriving from the usb-audio outputs (module's own loop -107), -84.5 out
  in bypass, -78.6 (-79.9 A) out with the factory chain (parallel make-up lifts it ~6 dB); a 3 kHz tone (the
  module's block rate) at -96 dBFS couples through the ground between the boards. Open: pots / MODE / LED on
  S4, levels in volts at the jacks, U2 heat, noise with the module's USB unplugged and with the live sources,
  listening.
- **ES1 variant (2026-11-23, uncommitted; docs/research.md section 10, `jlcpcb/es/README.md`)**: user: keep the
  CS4272 S4 and add the ES8388 board "with the PLL and the separate power supply" to order both and compare.
  `hardware/es/32bit-es.*` = S3 / R3 + U10 LP5907MFX-3.3 (+5V -> +3V3_A -> R5 10R -> +3V3_8388; the codec no
  longer shares the ESP32-S3 +3V3) + Y2 11.2896 MHz oscillator -> R23 -> MCLK (ES8388 = I2S master, ESP32-S3
  = slave, GPIO21 open; firmware `BOARD=es1`, all three firmwares compile, not bench-tested). 121 parts /
  83 nets, ERC 0; hand-placed + routed in three batches (`research/es/`), 779 tracks / 136 vias, DRC 0 /
  unconnected 0 / parity 0, no exclusions, no vias in SMD pads, U1 / U4 thermal vias now 0.3 mm (no hole
  under 0.3 mm); +3V3_A is a 43 mm 0.3 mm run from U10 (between the CV jacks) to R5. JLCPCB export
  `jlcpcb/es/` (108 parts / 45 rows bottom Economic + the S3 panel as `panels/es/`, printed panel
  regenerated); every code live 2026-11-23, no pre-order part, U10 C80670 and Y2 C2831381 Extended. Open:
  JLC preview, build, bench comparison against S4.
- **S4 (2026-11-23; docs/research.md sections 9.1, 9.2)**: the board pair below replaces S3 in
  `hardware/`: **carrier S4 / R2** `hardware/32bit.kicad_{sch,pcb}` (modules/usb-audio S5 carrier with its routed
  copper: CS4272 clock master, NE5532 stages, AMS1117-5.0 +5VA; volume pots out of the audio path; RV1 / RV2
  control pots, MODE button + LED; R1 22R for the ESP32-S3 +3V3 budget; MS1 / MS2 M3x10 standoffs as usb-audio
  P2) and the **ESP32-S3 MCU board S1 / R2** `hardware/32bit-mcu.kicad_{sch,pcb}` (ESP32-S3R8 + W25Q128 + 40 MHz,
  USB-C on the panel, soldered on J6 / J7). Both hand-routed (`research/s4/`), ERC 0 / DRC 0 / unconnected 0 /
  parity 0, no exclusions, no vias in SMD pads; shared `check` clean, manifests equal.
  S4 GPIO map in `docs/firmware-pins.md`. **S4 JLCPCB export in `jlcpcb/` (2026-11-23, `jlcpcb/README.md`)**:
  two orders, no panel (`main/` carrier 88 parts / 33 rows bottom Economic + FR4 panel, `mcu/` 25 / 14 top
  Economic), every code live-checked, no pre-order part; not supplier-accepted.
  **Fab review 2026-11-23 (uncommitted, research.md 9.2, `jlcpcb/README.md`):** two fixes, `main/` re-exported
  (BOM / CPL unchanged). **Carrier R2**: U2 AMS1117-3.3 drops 0.71..0.79 W with the ESP32-S3
  load and sat on a bare tab pad; seven +3V3 vias beside the tab into In2 + a 35 mm2 B patch and 45 mm2 on F
  (`research/fab-review/t01.py`; 753 tracks / 124 vias, DRC 0 / unconnected 0 / parity 0). **Panel P2**: USB-C
  slot 9.5 -> 11.0 x 5.2 mm (the 9.5 slot's round ends cut 0.034 mm into the shell's upper corners); FR4 +
  printed panel regenerated. **MCU board R2 (user: no extra PCB cost)**: the nine thermal vias in the U101
  exposed pad drilled 0.3 mm instead of KiCad's 0.2 mm (0.5 mm pads and positions kept; library footprint,
  `tools/import_footprints.py` and the project's 0.3 mm minimum-hole rule updated, `research/fab-review/t02.py`),
  so no hole on either board is under 0.3 mm; ERC 0 / DRC 0 / unconnected 0 / parity 0, `mcu/` re-exported
  (BOM / CPL unchanged). `docs/fit/` (assembly renders, ERC / DRC JSON), the schematic PDFs, `Code.md` and
  `README.md` now describe S4. Open: JLCPCB preview, bench (U2 heat first; CS4272 driver in `master` since 0.5.0, see the top entry). **Everything from here down describes S3 (ES8388) and is history once S4 is accepted.**
- **S3 schematic** (2026-11-15, `hardware/32bit.kicad_sch`, ERC 0, netlist asserted, 116 parts / 118 nets):
  the ESP32-S3-WROOM-1U-N16R8 module (JLCPCB Standard PCBA only) is replaced by its contents, all
  Economic: **U1 ESP32-S3R8** (QFN-56, 8 MB octal PSRAM inside, C2913194), **U2 W25Q128JVSIQ** 16 MB
  flash on VDD_SPI (C97521, Basic; R7 0R on the clock, C17), **Y1 40 MHz** 3225 crystal (C5210647; R6 0R,
  C9 / C10 12p), supply decoupling C5 / C12 / C13 (+3V3_ESP32 behind FB1, C6), C14 / C15 (+3V3), C16
  (VDD_SPI), R8 BOOT pull-up. Same GPIOs and memory map as S2, same firmware. LNA_IN open: the radio is
  never used. Everything else is S2: Bread Modular 32bit-5v on Eurorack 6HP, TS MIDI in (16bit NPN front
  end, JP1), two audio inputs (TL074 followers, no IN R normal), two CV inputs with 50k attenuators,
  TL072 +/-5 V outputs, MODE button (GPIO8) + LED (GPIO18), USB-C data + BOOT/RESET, AMS1117-5.0/-3.3.
  Firmware-visible pin changes since Bread Modular are in `docs/firmware-pins.md` (none in S3).
- **R3 routed carrier** (2026-11-15, `hardware/32bit.kicad_pcb`, 4 layers: F signal / In1 GND / In2 +3V3 /
  B signal): the MCU area re-placed and re-routed by hand (root `AGENTS.md` divide and conquer; batch
  scripts and DRC reports in `research/s3/`), the rest is R2 copper. U1 at X109.3 Y134.6 on B, flash above
  it, crystal and VDDA caps on its right, VDD3P3 caps below, FB1 + C6 left of them. I2S data/clocks and USB
  wrap around the flash on F to via staircases beside the left pin column; MCLK stays on B; EN, BOOT and
  the CV ADC lines enter from the south. Native DRC 0 / unconnected 0 / parity 0, no exclusions; 760
  tracks / 130 vias, none in or touching SMD pads; In1 GND and In2 +3V3 one piece each (saved fills), no
  new inner-layer tracks. 2 mm hand-solder clearance kept: new parts FB1 2.005 mm, C6 2.006 mm from J4;
  the four user-accepted R2 parts (R5 1.33, C27 1.62, R55 1.63, C46 1.75 mm) are unchanged.
- S3 / R3 JLCPCB export (2026-11-15, carrier only; 103 parts / 43 rows, bottom, **Economic PCBA**; not
  supplier-accepted): replaced by the S4 set, in git history.
- **Firmware (2026-10-31)**: `firmware/polysynth` (ESP-IDF v5.5.1), 9-voice MIDI polysynth after
  the BM 16bit polysynth on the BM 32bit-5v drivers with the R1 pins; CV1 = release, CV2 = one-knob
  filter (0 = bypass), MODE = saw + 7 build-time wavetables (saved in NVS, LED brightness shows it).
  `firmware/setup.sh|compile.sh|flash.sh p|d` over the shared `opt/esp32-tools`.
  Builds and host DSP tests pass; not bench-tested. See `firmware/README.md`.
- **fxrack firmware (2026-11-04)**: `firmware/fxrack`, the BM 32bit-5v fxrack app (L: delay CV1 time /
  CV2 feedback -> hall reverb on MIDI CC 20 decay 0.3..20 s / CC 21 mix (2026-11-06: diffuser + 8-line modulated FDN replaces BM's
  classic comb reverb; host render/analysis in `firmware/fxrack/tools`, outputs in `research/fxrack-reverb/`); R: short comb on CC 22/23; no pipe delay; MODE press = 4-bar CV1/CV2 + CC 20..23 motion
  recorder on MIDI clock, as 8bit/16bit) on the
  32bit drivers; PSRAM on for the delay buffers; BM all-pass buffer overrun fixed. `./compile.sh p|d fxrack`; `./flash.sh [p|d] [fxrack|polysynth] [port]` asks for the firmware (Enter = polysynth) when none is given, as the 16bit `flash.sh`.
  Builds (p, d) and host tests (ASan) pass; not bench-tested. See `firmware/README.md` section fxrack.
- **master firmware (2026-11-22, 0.3.0 2026-11-23)**: `firmware/master`, end-of-chain processor for a live
  set in place of the user's DAW chain: IN L kick (filter, look-ahead limiter), IN R mix (filter, 3-band
  dynamics keyed by the kick's bands), parallel compressor fed from both, then glue compressor (circuit
  model of the analog VCA bus compressor since 0.2.0: feedback detector, RC timing with the G series
  two-capacitor release A, gain cell colour) -> filter -> look-ahead limiter -> mono on both outputs.
  **0.3.0 (user, 2026-11-23)**: the sub cut / low cut / main cuts are one filter device per strip (low cut +
  high cut, each on / off, 10 Hz..20 kHz, resonance 0.5..6, 12 / 24 / 48 dB/oct; 0.2.x names `k_hp_*`,
  `m_hp_*`, `eq_*` still load, also over `set`); the effects of each strip run in any order (`k_order`,
  `m_order`, `o_order`, all six master orders; the multiband key stays at the kick limiter's input);
  both limiters have auto release (two-stage program-dependent: fast 30 ms to a slow stage with 100 ms
  attack / 1 s release; Ableton does not publish theirs). 95 settings in one table
  (`main/include/ms_params.h`), set from `firmware/master/web/index.html` over the USB-C port (Web Serial,
  text protocol `ms_proto.h`; demo mode without the module) and saved in NVS on request. **Page (0.3.0)**:
  mixer of four strips on top, the selected effect in a fixed 400 px panel under it (graph + Ableton-style
  knobs: filter response with draggable L / H points, limiter / compressor reduction history, static
  curves with the working point, glue reduction needle, multiband bands with draggable splits and live
  reduction), connection and settings buttons in a side panel on the right, slots dragged up / down to
  reorder, grey surfaces + one amber accent. Ranges and names come from `desc`, the page's `STRIPS` table
  places them; `web/run.sh` serves it on port 3000 and stops whatever listens there first. New in the
  drivers: 24-bit codec words, 16-frame I2S blocks, 240 MHz. No MIDI / JP1: `./compile.sh master`,
  `./flash.sh master [port]`. Latency about 4.8 ms as shipped (buffers 1.1..1.45 ms + ~1 ms assumed for
  the codec + 1.0 / 1.5 ms look-aheads), not measured. Builds (0.3.0, 332 KB), host tests pass (778
  checks), page checked in headless Chromium (`firmware/master/tests/web_check.mjs`, not part of `make`),
  QEMU count 1165 / 1735 instructions per sample (factory / all on); the demo loop run through the chain
  in QEMU (`firmware/master/tools/cpu-bench/audio.sh`) equals the host render within 8 steps of 24 bits;
  0.2.0 was heard on the built board (noise at high volume, see the bench notes), **0.3.0 not flashed,
  not heard**. **0.4.0 (2026-11-24, user: use the CV knobs, MODE and LED)**: CV1 / CV2 each move up
  to 8 settings between their own two values, MODE switches up to 8 on / off
  settings (0.4.1: one list, worked one way picked on the page: click, hold or push; `mode_act`), LED modes (status, output / kick level, gain reduction, MODE, off); channel off / solo on
  kick / mix / parallel and master off (gains only, never saved); set up on the page's Panel tab (drag a
  control's name onto CV / MODE; touch: hold it), saved as `map` lines with the settings; protocol 2.
  Settings only: polled on core 0 every 10 ms (`ms_io.c`), nothing new per sample (QEMU 1166 / 1736, was
  1165 / 1735). S3 / ES1 pins (GPIO1 / 2 / 8 / 18). 0.4.1: 963 host checks, 97 page checks pass, protocol 3; not flashed. `tools/ms_render` runs the chain over WAV files. See `firmware/README.md` section master.
- Open: JLCPCB preview (U1 QFN pin 1, U2, Y1 rotation), bench (first power-up of the bare-chip circuit:
  40 MHz start-up, flash boot, PSRAM; U8 thermal, codec levels, firmware). master on the module: 24-bit
  codec words + 16-frame blocks, CPU load and U8 heat at 240 MHz, measured latency, port open / close
  resets. The back USB-C is blocked by the case rail: the printed 8HP riser
  `mechanical/case/print/accessories/usb-riser/` lifts the module 18 mm so a plug passes over the back rail
  (2026-11-22, CAD + slicer checked against a stand-in of this module, not printed; the module sits 7.5 mm
  from the riser's left edge, the plug overmold ends 0.15 mm from the carrier's top edge in the model). Radio never used; firmware must
  not start Wi-Fi / BT.

## Boundaries

Shared tools stay in `../../opt/`. Use the version's profile for doctor/check: `tools/kicad-project.json`
(S4 carrier + panel), `tools/kicad-project-mcu.json` (S4 MCU board), `tools/s3/kicad-project.json`,
`tools/es1/kicad-project.json`.
Raw reports and caches go in the ignored `research/`. Bread Modular is read-only.
No merges, pushes, orders or uploads.
