# Clock Center: 16-out MIDI clock and transport hub (RP2350B)

A standalone desktop device, not a Eurorack module. It generates MIDI clock and transport,
or follows a computer (USB-MIDI) or a DIN MIDI controller, and drives 16 DIN MIDI outputs. A
separate front panel board carries the LCD and six Cherry MX key switches, both USB-C sit on a
small replaceable USB board, and the 17 panel-mount DIN sockets (HOOYA DIN-512H) are screwed into the walls and wired:
each has its own 6-way ribbon harness to a 2x3 IDC header on the main board. Stability is the first requirement. The full spec is in `docs/spec.md`.

| Connector | Circuit |
|---|---|
| **USB-C POWER** (USB board J1) | Power only, 5 V. A 0.75 A PTC and an SMAJ5.0A TVS on the USB board, then main J6 -> +5V -> AMS1117-3.3 -> +3V3 |
| **USB-C PC** (USB board J2) | USB-MIDI (class compliant) and UF2 firmware updates. USBLC6 ESD on the USB board, main J7, 27R at the MCU. VBUS is sensed only and never powers the box |
| **USB board link** (main J6 / J7) | Two Preci-Dip 1x5 machined sockets for the USB board's pin headers; two M3 x 8 standoffs (H7 / H8) hold it, so a worn USB-C is a two-screw swap |
| **MIDI IN** (HOOYA DIN-512H on the rear wall; main J10 2x3 IDC) | DIN 4 / 5 on its 6-way harness to the H11L1 opto on the main board, then UART0 RX. DIN 2 and the shell stay open. The controller's clock and transport can drive the box |
| **MIDI OUT 1..16** (16 x HOOYA DIN-512H; main J11..J26 2x3 IDC) | One stream on GPIO12 (S6; one PIO lane) through R27 220R into all 16 gates of 4 x 74HCT125 at 5 V (one chip per wall), then a 220R pair per port on the main board (MIDI 1.0 current loop) and the port's own harness. All outputs are high-Z (idle) until the firmware enables them |
| **LCD** (J4, 2x5 IDC) | To the panel board and its 1.54" 240 x 240 ST7789 module: SPI0 with 33R terminations, a backlight high-side switch with a 1k pull-down, 10u supply bulk |
| **PANEL** (J5, 2x8 IDC) | To the panel board: PLAY, STOP, TEMPO−, TEMPO+, TAP, SOURCE buttons, three spares (S5: no LEDs, pins 9..11 not connected) |
| **DEBUG** (J3, 1x5) | SWD and a UART1 console. Optional |

**Status: prototype fab files ready for supplier review (2026-12-02); P7 enclosure concept, not built.**

- **S5 / P7 (user: no LEDs, integer BPM, "not professional", LCD above the keys with the logo to its right, TAP
  right-most, Torso S-4 as the reference):** panel LEDs and their resistors removed (ERC 0, parity 0); one row of six
  keys (SOURCE, STOP, PLAY, TEMPO −, TEMPO +, TAP), the LCD above the first key on the same left edge, the dial mark +
  "clock center" lockup to its right; a matte black slab with no top screws (four socket-head screws from below), dark
  caps with one light PLAY cap, lowercase Inter SemiBold labels; a monochrome UI with an integer tempo. Fit check PASS.
  The S4 / P6 notes below are history where they differ.

- **Schematics S4, final (frozen for routing):** pin-by-pin review, two Extended parts consolidated (27R 0603, TS-1088
  RESET / BOOT), MPN / Alt fields on every hand-fitted part; ERC 0 on all three boards, netlists and DNP sets asserted,
  all 36 assembled LCSC codes live-checked (none pre-order).
- **Buy list:** `docs/buy-list.md`: everything you fit by hand, with DigiKey / LCSC numbers and same-footprint
  alternatives.
- **Assembly split:** JLCPCB assembles only the SMD parts of the main and USB boards; every hand-soldered part is DNP
  and the panel board is a bare PCB.
- **Enclosure P6:** a 220 x 156 mm sloped desktop box that prints in two pieces on the P2S (`enclosure/print/`): R8
  corners, chamfered seam, four countersunk lid screws into heat-set inserts, a key deck with an MX switch plate, key
  legends printed on the lid above the top row and below the bottom row (two-colour inlay), socket numbers in the walls.
  Fit check PASS. Not test-printed.
- **LCD UI:** `docs/ui/` (source chip with the clock icon + INTERNAL, big tempo, a full-width green / amber / dark
  transport bar). Product renders with the UI on the screen: `docs/renders/product-*.jpg`.
- **Boards (2026-12-02):** all three routed by hand, the main board on 2 layers (P10: 10 µF C27 at the MCU rail entry; 100n capacitors at the RP2350B
  pins, +1V1 ring under the chip). JLCPCB export in `jlcpcb/` (main and USB board with assembly, panel bare; every
  part in stock on 2026-12-02, none pre-order). Not supplier-accepted.
- **Not done yet:** firmware. Nothing is built. Open items: `docs/spec.md` section 9.

| Path | Contents |
|---|---|
| `hardware/clock-center.kicad_{pro,sch}` | Main board (generated) |
| `hardware/clock-center-panel.kicad_{pro,sch}` | Front panel board (generated) |
| `hardware/clock-center-usb.kicad_{pro,sch}` | USB board (generated, S1.2) |
| `hardware/CLOCK.kicad_sym`, `CLOCK.pretty/` (+ `PROVENANCE.json`), `sym-lib-table`, `fp-lib-table` | Pinned symbols and footprints, shared by the three boards |
| `docs/spec.md` | Requirements, stability design, circuit, socket harness wiring, GPIO map, IDC pinouts, firmware architecture, LCD UI, power budget, sourcing, open items |
| `docs/buy-list.md` | Parts to buy for one box, with same-footprint alternatives (S5 / P7) |
| `docs/ui/` | LCD UI states (240 x 240 RGB565 mock-ups, 3x, P7 monochrome) and `ui-states.png` |
| `docs/clock-center{,-panel,-usb}-schematic.pdf` | Schematic PDFs |
| `docs/schematic-symbols.json` | Provenance of the pinned symbols |
| `hardware/clock-center{,-panel,-usb}.kicad_pcb`, `hardware/_kicad_models/` | Main board P10, USB P9, panel P8 (S6; **routed by hand, main board 2 layers**, see `AGENTS.md`) and their vendored 3D models |
| `jlcpcb/` | JLCPCB upload sets (`main/`, `usb/`, `panel/`) + `README.md` (upload map, stock check, checks) |
| `docs/geometry.json` | Placement / enclosure / harness / LCD / label contract (P7) |
| `docs/renders/` | Product renders (`product-*.jpg`, Cycles), technical enclosure views, P7 board plots |
| `enclosure/concept/` | Enclosure CAD (FreeCAD + STEP: base, lid and their label parts) |
| `enclosure/print/` | Print set: `lid-2color.3mf`, `lid.stl`, `base-2color.3mf`, `base.stl` + README |
| `tools/` | `build_schematic.py` (engine), `circuit_{main,panel,usb}.py` (circuit tables), `import_footprints.py`, `build_project.py`, `sexp.py`, `build_layout.py` (P7 boards), `build_enclosure.py` (FreeCAD), `render_ui.py` (LCD UI), `render_product.py` (Cycles product views), `render_enclosure.py` (Blender technical views), `plot_boards.py` (board PNGs), `kicad-project*.json` (shared-tool profiles) |
| `research/` (ignored) | ERC / DRC reports, catalog lookups, enclosure STLs, fit report, full render set; `retired-s2/` (S2 wall / IN boards) |

Rebuild (from `devices/clock-center`):

```sh
python3 -B tools/import_footprints.py      # hardware/CLOCK.pretty + fp-lib-table
python3 -B tools/build_schematic.py       # all three schematics + CLOCK.kicad_sym (asserts the netlists)
python3 -B tools/build_project.py         # all three .kicad_pro (all ERC checks on)
for b in clock-center clock-center-panel clock-center-usb; do
  kicad-cli sch erc --severity-all --format json -o $PWD/research/erc/$b-s5.json $PWD/hardware/$b.kicad_sch
  kicad-cli sch export pdf -o docs/$b-schematic.pdf hardware/$b.kicad_sch
done
python3 -B tools/build_layout.py          # P7 boards (refuses once a board has tracks)
for b in clock-center clock-center-panel clock-center-usb; do   # absolute paths: a relative one trips a KiCad assert
  kicad-cli pcb drc --severity-all --schematic-parity --format json -o $PWD/research/drc/$b-p7.json $PWD/hardware/$b.kicad_pcb
done
freecadcmd tools/build_enclosure.py       # enclosure + fit report (run from the repository root or here)
python3 -B tools/render_ui.py             # docs/ui/*.png + research/render/ui (LCD textures)
blender -b --python tools/render_product.py -- research/render/enclosure research/render/product   # Cycles, GPU
# docs/renders/product-*.jpg = JPEG copies of research/render/product/*.png (quality 88)
blender -b --python tools/render_enclosure.py -- research/render/enclosure research/render/png docs/renders
python3 -B tools/plot_boards.py           # docs/renders/*-board-p7.png
```

Once the boards are being placed, they own placement and copper. From then on, the schematic is
changed through the generator with an explicit PCB update.
