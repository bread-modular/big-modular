# 32bit contract: three versions (S4, S3, ES1)

Each version has its own folder in `hardware/`, `jlcpcb/` and `panels/` (user, 2026-12-07: "keep the original"
S3 next to S4 and ES1). Change a version only in its own folders; they share no KiCad file.

| Version | KiCad sources | Panel | Generators, profile | Docs | Export |
|---|---|---|---|---|---|
| **S4** (CS4272 carrier S4 / R2 + MCU board S1 / R2, panel P2) | `hardware/s4/32bit.kicad_{pro,sch,pcb}` (carrier), `hardware/s4/32bit-mcu.kicad_{pro,sch,pcb}` (MCU board) | `panels/s4/front-pcb/32bit-panel.kicad_{pro,pcb}`, `panels/s4/front-cad/` | `tools/*.py` (below), `tools/kicad-project.json` (carrier + panel), `tools/kicad-project-mcu.json` | `docs/geometry.json`, `docs/fit/`, `docs/32bit{,-mcu}-schematic.pdf`, `docs/research.md` section 9 | `jlcpcb/s4/` |
| **S3** (the original ES8388 board, S3 / R3) | `hardware/s3/32bit.kicad_{pro,sch,pcb}` | `panels/s3/front-pcb/32bit-panel.kicad_{pro,pcb}`, `panels/s3/front-cad/` | `tools/s3/` (`build_schematic.py`, `circuit32.py`, `build_layout.py`, `import_footprints.py`), `tools/s3/kicad-project.json` | `docs/s3/` (`geometry.json`, `fit/`, schematic PDF), `docs/research.md` sections 1-8 | `jlcpcb/s3/` |
| **ES1** (S3 + own codec supply and clock) | `hardware/es1/32bit-es.kicad_{pro,sch,pcb}` | `panels/es1/front-pcb/32bit-es-panel.kicad_{pro,pcb}`, `panels/es1/front-cad/` | `tools/es1/` (`build_schematic.py`, `circuit_es.py`, `import_footprints.py`), `tools/es1/kicad-project.json` | `docs/es1/`, `docs/research.md` section 10 | `jlcpcb/es1/` |

Shared by all three: `tools/sexp.py`, `docs/firmware-pins.md` (GPIO maps of every version), `firmware/`
(`./flash.sh s4|s3|es1`). The S4 generators also read `docs/geometry.json` and `docs/research.md`.

Moved on 2026-12-07: S4 from `hardware/`, `panels/front-*`, `jlcpcb/main|mcu/`; ES1 from `hardware/es/`,
`panels/es/`, `jlcpcb/es/`, `tools/es/`, `docs/es/`; S3 restored from git history (the tree before commit
`ccb3bfc`, i.e. the S3 / R3 state of 2026-11-15 to 2026-11-23). No KiCad or fabrication file changed; the
export manifests and reports carry the new paths, the tools' path constants follow. Strings the generators
write into generated files (title blocks, `sym-lib-table` descriptions, the `schematic-symbols.json` note)
were left as they were, so a rerun reproduces the current files.

## S3 (the original, ES8388, one board)

- Bread Modular `32bit-5v` on one 4-layer 6HP carrier: ESP32-S3R8 + W25Q128JVSIQ + 40 MHz crystal (S3, replacing
  the WROOM module of S2), ES8388 codec, TS MIDI in (JP1), two audio in (TL074 followers, IN R not normalled),
  two CV in with 50k attenuator pots, TL072 +/-5 V outputs, MODE button + LED, USB-C and BOOT / RESET on the
  back (top edge). All SMD on B.
- The ESP32-S3 is the I2S master and makes MCLK on GPIO21 from its PLL; the codec shares the ESP32-S3's +3V3
  (AMS1117-3.3) behind R5. Firmware `BOARD=s3` (`./flash.sh s3 ...`): polysynth, fxrack, master.
- Routing R3 by hand (`docs/research.md` sections 6-8); shared `check` 2026-12-07 in `hardware/s3/`: ERC 0,
  DRC 0 / 0 / 0, manifest equal.
- **Older than three repository rules, kept as built:** 18 footprint thermal vias (U1, U4) drilled 0.2 mm
  (`min_through_hole_diameter` 0.2 in its `.kicad_pro`; root `AGENTS.md`: bring them to 0.3 mm when this board
  is next changed), courtyards under 1 mm from the edge and four user-accepted parts under 2 mm from jack /
  pot pads (R2, `docs/research.md` section 7), and an export without the pre-order check. Re-export (and
  recheck those) before ordering it again: `jlcpcb/s3/README.md`.
- **This is the built board** (user, 2026-12-07: "it's the ESP32 chip version. Not the wroom"): commit `ea2fb5e`
  (2026-11-15), unchanged until `ccb3bfc`. It boots from U2 at 40 MHz and takes firmware over USB-C (runs
  master 0.6.0); PSRAM not exercised by master.
- **Best noise handling of the three, though the simplest** (user, 2026-12-07): the CS4272 of S4 did not fix
  the noise (it comes mostly from `master`), master 0.6.0's software fixes (idle `spin`, parallel-bus expander)
  cure most of it on S3. By ear on the built board, not measured on S3.
- Its old contract is in git history (`Code.md` before commit `ccb3bfc`).

## ES1 (S3 + own codec supply and clock)

User, 2026-11-23: keep the CS4272 S4, add an ES8388 board with its own clock and supply to order both. ES1 is
the S3 generator + U10 / C49 / C50 / Y2 / C51 (`tools/es1/circuit_es.py`); decisions and result in
`docs/research.md` section 10. Its contract is the S3 one plus: the codec supply comes only from U10 (never
from +3V3), the ES8388 is the I2S master on Y2's 11.2896 MHz (firmware `BOARD=es1`), GPIO21 stays open, no
hole under 0.3 mm. Not built yet.

# S4 contract (carrier S4 / R2, MCU board S1 / R2, panel P2)

Paths in this part are S4's: `hardware/` = `hardware/s4/`, `panels/front-*` = `panels/s4/front-*`,
`jlcpcb/` = `jlcpcb/s4/`.

## Fixed by the brief (user, 2026-11-23)

- 32bit runs `master` in front of PA systems, so it takes the audio path of modules/usb-audio S5: **CS4272**
  with its own 24.576 MHz oscillator, NE5532 stages, AMS1117-5.0 +5VA. Two in, two out, DC-coupled.
- **Two boards as modules/usb-audio**: the analog carrier and a separate **ESP32-S3 MCU board** (ESP32-S3R8 +
  W25Q128JVSIQ + 40 MHz crystal) on two 1x10 strips over the carrier F side, vertical **USB-C through the
  panel**. Not the CH32V307 board (CPU load, 8 MHz I2S limit).
- **No CV inputs, no MIDI.** Two 50k pots, a MODE button and an LED are firmware controls on ESP32 GPIOs,
  not in the audio path.
- ESP32-S3 current decided from datasheets (about 130 mA typical, 180 mA design maximum): R1 22R 1 W.
- Two M3x10 standoffs above the MCU board, as modules/usb-audio P2.
- Two separate JLCPCB orders, no panelization (the boards share no part code).

## Design rules

- The carrier keeps the reference designators and the routed copper of the usb-audio S5 carrier. Changes
  to that circuit are listed at the top of `tools/circuit_carrier.py`.
- Link: J6 = 1 +3V3, 2 GND, 3 EN, 4 BOOT, 5 MODE, 6 LED, 7 I2C_SDA, 8 I2C_SCL, 9 POT1, 10 POT2; J7 as
  usb-audio (+3V3, GND, SCLK, GND, LRCK, ADC, DAC, CODEC_RST, GND, GND). J6 differs from usb-audio: the two
  MCU boards are not interchangeable (B silk on both boards).
- The codec is the I2S clock master, the ESP32-S3 the slave. The codec leaves reset as a slave, so
  R14 / R16 / R48 hold the I2S lines low until the firmware has set it up.
- ESP32-S3 circuit after the Espressif hardware design guidelines: decoupling per supply pin, VDD_SPI =
  3.3 V out of the chip for the flash, 10k + 1u on EN, 10k on GPIO0, strapping pins GPIO3 / 45 / 46 open,
  GPIO33-37 and SPICS1 open (PSRAM inside the package), LNA_IN open: the radio is never started.
- USB: data only, VBUS powers nothing. Full speed, so the pair is routed without the high-speed rules
  (`tools/check_usb.py` reports them as failed; judged in `jlcpcb/README.md`).
- Carrier: all SMD on B, jacks / pots / LED / MODE / strips on F, power header upright at the left edge on
  B. MCU board: all SMD on F (faces the panel), nothing on B.
- 4 layers each: F signal / In1 GND / In2 +3V3 (carrier: + a +5VA island) / B signal. No tracks on the
  inner layers. No vias in SMD pads (the ESP32-S3 land's own nine thermal vias are the exception; they are
  drilled 0.3 mm, not KiCad's 0.2 mm: no hole under 0.3 mm on either board, root `AGENTS.md`).
- Heat: U2 AMS1117-3.3 drops 0.7 to 0.8 W. Its tab has a +3V3 patch on B and F and seven vias beside the
  tab into the In2 plane (R2). Keep them when touching that corner.
- Panel: USB-C slot 11.0 x 5.2 mm at X15 Y24.75 (P2). The slot ends must stay over the shell's rounded
  ends; a narrower slot of this height pinches the shell corners.
- Root `AGENTS.md` rules hold: 1 mm edge keep-out, 2 mm from pot / jack pads, manual routing, no
  pre-order parts.

## Sources and generators

- `tools/build_schematic.py` writes both schematics, `32BIT.kicad_sym` and `sym-lib-table` from the two
  circuit tables and asserts the native netlists against them.
- Both boards are routed: the board files own placement and copper. `tools/build_layout.py` is only run
  as `build_layout.py panel` (from `docs/geometry.json`); `build_layout.py mcu` and
  `carrier_from_usb_audio.py --write` would discard the routing.
- After a sourcing change, rebuild the schematic and copy the fields onto the board footprints
  (`jlcpcb/README.md`, Reproduce).
- `panels/front-cad/build_front_panel.py` (FreeCAD, headless) makes the printed panel from the panel PCB.
- `tools/render_fit.py` renders the stack into `docs/fit/`; `tools/check_edges.py` measures courtyards to
  the edge and SMD pads to pot / jack pads.

## Verification (fab review, 2026-11-23)

- Shared `kicad_tools.py check`, both profiles: ERC 0, DRC 0 (all severities), 0 unconnected, parity 0,
  no exclusions, manifests equal after the export; `order_ready: false` as always.
- Native DRC with saved fills and `--refill-zones`: 0 / 0 / 0 on the carrier after R2; panel DRC 0.
- Independent: native netlists equal the board pads (carrier 283 pins / 100 parts, MCU board 152 / 27),
  LCSC fields equal; J6 / J7 equal J102 / J103 in net and position; panel holes on their parts.
- Carrier 753 tracks / 124 vias, MCU board 239 / 41; no via in or touching an SMD pad; In1 one piece (+ two
  pad-tied 1 mm2 slivers on the carrier), In2 +3V3 and +5VA one piece each.
- Courtyards >= 1.02 mm (carrier) / 1.06 mm (MCU board) from the edge; SMD >= 2.03 mm from pot / jack pads.
- All 46 LCSC codes live on 2026-11-23: MPN and package equal, free stock above the need, minimum
  purchase 1.
- Not done then: JLCPCB preview (rotations, pin 1), supplier acceptance, build, any measurement. Since
  2026-12-07 the first S4 board is built and runs `master` (bench results in `firmware/README.md`).
