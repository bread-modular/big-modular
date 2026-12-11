# MULTI-MIX contract (carrier S5 / MCU S4 schematics; carrier R4, MCU board R3 routing; panel P7)

| | |
|---|---|
| KiCad projects | `hardware/multi-mix.kicad_{pro,sch,pcb}` (carrier), `hardware/multi-mix-mcu.kicad_{pro,sch,pcb}` (MCU board), `panels/front-pcb/multi-mix-panel.kicad_{pro,pcb}` (20HP panel); one shared `MULTIMIX` symbol/footprint library |
| Generators, profiles, checks | `tools/` (`build_schematic.py`, `circuit_carrier.py`, `circuit_mcu.py`, `build_project.py`, `build_layout.py`, `import_footprints.py`, `sexp.py`, `kicad-project.json`, `kicad-project-mcu.json`; `check_usb.py` = modules/usb-audio's USB routing check) |
| Geometry contract | `docs/geometry.json` (panel frame, 20HP; S5/R3, hand-edited since routing) |
| Circuit intent and decisions | `docs/research.md` (MCU pins and strip maps: section 5; datasheet review: 6a; placement: 8; S2/S3 changes and R1 routing: 9; fab-review fixes S4/R2: 10; MIDI IN S5/R3: 11; R4 / P5 usb-audio-max carry-over: 12) |
| Fabrication outputs | `jlcpcb/` (`main/` carrier + panel, `mcu/` MCU board; `jlcpcb/README.md`), one manifest per board set, declared as `source_manifest` in the two profiles |
| Evidence | `docs/erc/` (native ERC JSON), `docs/*-schematic.pdf`, `docs/schematic-symbols.json`, `hardware/MULTIMIX.pretty/PROVENANCE.json` |

## Fixed by the brief (user, 2026-11-09)

- Digital mixer: analog I/O through a PCM3168A, mixing, sends and returns in the CH32V307.
- 4 channel inputs, 2 returns, SEND A / SEND B outputs (+ MAIN OUT, mono, as modules/4mix) and two host-assigned
  USB 1 / USB 2 outputs (DAC4/DAC5, bottom-right corner, user 2026-11-09); returns can come
  from USB. To the host: the 4 inputs and 2 returns, no master. VOL as MIDI CC7, the other knobs as CCs; MAIN has no
  CC, turning it sends all the others (user, 2026-12-03).
- Knobs through a mux. modules/4mix's panel layout (jack/pot references kept), widened to 20HP (user,
  2026-11-09): the MCU board takes 4MIX's MAIN/OUT spot, OUT stacks over MAIN.
- Units daisy-chain on an internal 2x5 IDC clock link (CLK OUT -> next unit's CLK IN) that shares the codec
  clocks only, for sample-locked USB multitrack recording; each unit keeps its own USB and its own outputs
  (no audio or control on the link, user 2026-11-09).
- TS MIDI input above the two USB outs (user, 2026-11-11): the rack's internal MIDI (controller modules) goes
  to the DAW as USB-MIDI. One-way, jack -> USB.

## Design rules

- Carrier: all SMD on B (as modules/4mix and usb-audio-max); MCU board: every part on F, nothing on B (user,
  2026-11-10). 4 layers both.
- J12/J13 (carrier) and J112/J113 (MCU board), 2 x 1x12, share XY and pin nets: change them together.
- Interface nets (same names on both schematics): `+3V3`, `GND`, `SWDIO`, `SWCLK`, `NRST`, `BOOT0`, `I2C_SCL`,
  `I2C_SDA`, `CODEC_RST`, `I2S_SCLK`, `I2S_LRCK`, `I2S_ADC1`, `I2S_DAC1`, `POT_ADC`, `MUX_S0`-`MUX_S3`,
  `NORM_PROBE`, `LINK_N`, `MIDI_RX` (J13.11 / J113.11, S5). No spare strip pins.
- Firmware-visible pins: `docs/research.md` section 5. 48 kHz only (DOUT1/DIN1). LINK_N low = clock slave: the
  codec ADC must stay in slave mode then (its reset default). PB14 and PB15 share the DAC1 source node (I2S or
  SPI-slave TX, `docs/research.md` 6a F1): only one may drive. PA15/PB3 are tied to PB12/PB13 (LRCK/BCK) on the
  MCU board. Log any pin change in `docs/research.md`.
- Placement: `docs/geometry.json` records the panel-located parts (jacks, pots, J6/J7/J8, J12/J13 = J112/J113,
  J15/SW1/SW2, MS1-MS3, USB-C, notched MCU outline). **`tools/build_layout.py` must not be rerun**: both boards
  are placed and routed by hand (it still describes P3 and would park every SMD part).
- Routed boards: the through-hole parts are fixed (user); SMD parts and copper may move with a reason. Carrier
  In1 is GND with no tracks; In2 is +3V3 with a +5VA island and two +3V3_C islands: a +3V3 via inside the +5VA
  island has no plane and needs a track. F carries the E-W analog fan and CLK OUT bus, B the N-S mux lanes.
- MIDI IN (J11, `docs/research.md` section 11): tip -> R85 100k pull-up to +3V3 -> R86 10k + D4 BAT54S clamp ->
  `MIDI_RX` -> PA10 = USART1_RX, **not inverted** (the CH32V307 USART cannot invert RX; do not copy the NPN
  stage of the 8-bit modules here). Keep the 10k + clamp: the jack must survive a +/-12 V patch.
- J7 CLK IN is an unshrouded 2x5 pin header since S5 (the box header does not fit above the MIDI IN jack); its
  safety is the pinout, not keying. J6 CLK OUT stays a keyed box header. Pin 1 is marked on B silk at both
  (2026-11-20: filled triangle + `1` east of J7 pin 1, outside the ribbon socket; `1` beside the J6 triangle).
- CLK OUT (J6) / CLK IN (J7) pinout (`docs/research.md` section 4) must stay Eurorack-power-cable safe:
  only the 4.7k/10k-protected DET on pins 1-2, GND or buffered + 150R clocks on 3-8, nothing on 9-10.
- Root `AGENTS.md` placement/routing rules (1 mm edge keep-out, 2 mm hand-solder clearance, no vias in SMD
  pads except the codec's own thermal vias, manual divide-and-conquer routing).
- R2 (fab review): codec supply caps at their pins (C21/C27 0402), VREF 10 uF caps in the filter row under
  pins 59/60; MCU USB per modules/usb-audio (USB_HS widths, 2 vias per connector path, In2 GND island
  `USB_HS_GND_REFERENCE`, length-matched; `python3 -B modules/multi-mix/tools/check_usb.py` from the repo root
  must pass); both PCBs record the JLC04161H-7628 stackup; no right-angle track corners; standoffs keep blank
  references + `MechanicalID` (a reference absent from the schematic breaks the shared ref/pin/net check).

## Sources and generators

- `tools/build_schematic.py` + the two circuit tables own both schematics, `MULTIMIX.kicad_sym` and
  `sym-lib-table` (modules/usb-audio-max's engine). The build asserts nothing dangles and that each native
  netlist equals its circuit table.
- `tools/import_footprints.py` builds `MULTIMIX.pretty` (stock KiCad, Bread Modular jack/RV09/K2, the PCM3168A
  land and HRO USB-C from usb-audio-max) and `fp-lib-table`.
- `tools/build_project.py` writes both `.kicad_pro` (modules/32bit settings, 1.0 mm copper-to-edge, Power class).

## Verification (S1 + P1, 2026-11-09)

- Native ERC `--severity-all`: 0 (carrier, 212 parts / 140 nets), 0 (MCU board, 26 parts / 32 nets); netlists
  equal the circuit tables (build assertion). Re-run after the clock-only link change (D11 dropped).
- Live JLCPCB lookups of the new codes and the key reused ones (`docs/research.md` section 6).
- Rendered and inspected (`docs/*-schematic.pdf`).
- P1 placement (`docs/research.md` section 8): build assertions (1 mm edge keep-out, closest 1.075 mm; nothing
  under the MCU board; SMD >= 2 mm from pot/jack pads, 4.18 mm; panel label/knob clearances); native DRC with
  parity: carrier and MCU board 0 violations / parity 0 (opens only: unrouted), panel 0; shared `check` ERC 0 /
  DRC 0 / parity 0 + the same opens. Datasheet review (`docs/research.md` 6a) added PB4 to the MCU board (ERC 0).
- P2 rework (`docs/research.md` section 8, P2a-P2e): same checks plus no through-hole pad under the B box
  headers; closest edge 1.025 mm, SMD to pot/jack pad 2.13 mm; carrier 0 / parity 0 / 496 opens, MCU board
  0 / 0 / 93, panel 0; shared `check` ERC 0 / DRC 0 / parity 0.
- P3 rework (`docs/research.md` section 8, P3a-P3c): one MS3 above the USB-C, MCU board 7.7 mm lower with a
  notch over IN4, USB 1/2 jacks + U8; ERC 0 both (carrier 233 parts / 152 nets); closest edge 1.025 mm; carrier
  0 / parity 0 / 499 opens, MCU board 0 / 0 / 93, panel 0; shared `check` ERC 0 / DRC 0 / parity 0.
- **S3 + R1 (2026-11-10, `docs/research.md` section 9):** single-sided MCU board extended to the carrier top
  (MS3 notch), two 1x12 strips, J15/SW1/SW2 moved, R65/C50 +3V3_POTB; all SMD placed and both boards routed by
  hand. Native ERC 0 both (carrier 232 parts, MCU board 27). Native DRC `--severity-all` with parity, zones
  refilled: carrier 0 violations / 0 unconnected / parity 0, MCU board 0 / 0 / 0, no exclusions. No vias in SMD
  pads, no In1 tracks, courtyards >= 1.00 mm from the edge, SMD >= 2 mm from pot/jack pads, MCU outline clear of
  the carrier's F courtyards (MS3 0.45 mm, IN4 0.505 mm, RV1 0.645 mm). Planes one piece each apart from
  spoke-tied header-pin fragments and two track-fed +3V3 via pads inside the +5VA island. Shared `check`
  (`research/check-r1-*`): MCU board no findings; carrier ERC/DRC/parity 0 plus four name-only `/` vs `{slash}`
  differences on two pin-named nets and the three reference-less standoffs (present since P1, not waived).
- Not done: fab review, JLCPCB export, panel re-check, firmware, bench.
- **Carrier S4 / MCU S3, R2 fab-review fixes (2026-11-11, `docs/research.md` section 10):** C21/C27 1 uF 0402
  (C52923), nets `REF_NR` / `CODEC_ADR1` labelled; codec caps 1.9-2.1 mm (supplies) / 4.0-4.4 mm (VREF 10 uF)
  from their pins; USB check pass (pair mismatch 0.27 / 0.02 mm); SCKI 68.3 -> 52.4 mm; Q1 B tab pour + 11
  thermal vias; 56 corners chamfered; service silk 1.0 mm + J15 legend. ERC 0 both; native DRC 0 / unconnected
  0 / parity 0 both; shared `check` ref/pin/net equal on both. Open: J101 courtyard 0.53 mm to the MS3 notch and MS3
  courtyard 0.98 mm to the edge (user decision), JLCPCB export, firmware, bench.
- **Carrier S5 / MCU S4, R3 + panel P4: MIDI IN jack (2026-11-11, `docs/research.md` section 11):** J11 above
  USB 1 with R85/R86/D4, J13.11 = `MIDI_RX` -> PA10; J7 an unshrouded 2x5 header 4.42 mm higher; local re-route
  on both boards; panel hole H35 + `MIDI IN` label. ERC 0 both (carrier 236 parts / 182 nets, MCU board 27 / 60);
  native DRC 0 / unconnected 0 / parity 0 both, no exclusions; shared `check` ref/pin/net equal and source
  manifests equal on both; `check_usb.py` pass; no vias in SMD pads, no In1 tracks, new SMD >= 2.20 mm from
  pot/jack pads, courtyards >= 1.025 mm from the edge apart from the two open items; panel DRC 0, jack holes
  coaxial. JLCPCB export + strict-live audit in `jlcpcb/` (audit exits 1 by design; gates in its README).
  J101 / MS3 courtyards user-accepted for the prototype (2026-11-19); C211-C216 = C107043 (C33353 was pre-order only, `docs/research.md` 12b). Open: the 10 Extended R/C placements, firmware, bench (C1562: user-checked on JLCPCB 2026-11-19, 1,770,712 in stock).
- **Carrier R4 + panel P5 (2026-11-19, `docs/research.md` section 12):** lessons of the first modules/usb-audio-max
  board: B.Cu GND pour `B_GND_SPREAD` (SMD pads solid, THT on spokes; two B-only no-pour areas at RV303.1 / J6.3)
  to spread the PCM3168A heat behind the MCU board; USB-C slot 9.5 x 5.2 at X84.1 Y21.75 (1.5 mm longer downwards; **P6, 2026-11-23: 11.0 x 5.2**, the 9.5 mm slot's round ends cut 0.034 mm into the shell's upper corners),
  USB label Y27.1. No part, track or via moved; BOM/CPL identical. Shared `check` 0 / equal; `main/` re-exported.
- **Panel P7 (2026-12-11):** signal-flow exposed `F.Cu` + `F.Mask` buses & `A`/`B`/`M` labels + white Michroma
  `F.SilkS` artwork (`panels/front-pcb/art/build_panel_art.py`), `min_copper_edge_clearance` 1.0 mm; outline and all
  35 NPTH holes unchanged from P6. Native panel DRC 0; shared `check` 0 / manifest equal; `jlcpcb/main/` panel set
  re-exported (carrier and MCU sets untouched).
