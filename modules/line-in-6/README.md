# line-in-6 — 12HP: six 1/4" line inputs to Eurorack level, two Eurorack-to-line outputs

A 12HP module for modules/multi-mix. Eight 1/4" mono panel jacks (six LINE IN, two LINE OUT) are
wired to the board with IDC ribbons; the Eurorack side leaves through a slot at the top of the
panel as eight 3.5 mm patch-cable pigtails (one end soldered to the board, a 3.5 mm plug on the
other). No MCU.

**Status: S2 schematic + P3 side board with R3 manual routing + P2 12HP panel (FR4 + printed) +
printed backer; JLCPCB export in `jlcpcb/` (carrier top Economic, 129 parts / 15 rows, all Basic;
panel Gerbers). Not supplier-accepted, not built, not measured; the backer is not printed and the jack
depth and fit are from the Switchcraft #11 drawing, not checked on the user's jacks.**

- Schematic: ERC 0; the generator asserts the native netlist equals its circuit table.
- Board: 44 x 110 mm, 2 layers, 1.6 mm, every part on F. It stands on edge at the right side of the
  module, at right angles to the panel, so nothing sits behind the jacks. DRC 0 (all severities) /
  unconnected 0 / parity 0, no exclusions; 479 tracks / 77 vias (0.3 / 0.6 mm), no via in an SMD
  pad, courtyards >= 1.0 mm from the edge.
- Shared `check`: ERC 0, DRC 0, unconnected 0, native and independent parity equal, source manifest equal.

## Signal path

- **LINE IN n (n = 1..6):** jack tip and sleeve on two ribbon wires -> 10u each (1M bleed on the
  tip) -> NE5532 A difference amplifier (out = tip - sleeve, G = 1). The sleeve wire is tied to GND
  through 10R on the board, so a ground-loop voltage between the source and the Eurorack ground is
  rejected (about 35 dB). -> NE5532 B gain stage (jumpers below) -> 1k -> pigtail n.
- **LINE OUT L / R:** pigtail (from a Eurorack output, 101k input) -> 68k / 33k divider -> NE5532
  follower -> 10u -> 100R -> ribbon -> 1/4" jack (unbalanced, TS).

## Jumpers (bridge with solder)

| Input gain, per channel: JPn01 (A) | JPn02 (B) | Gain | Use |
|---|---|---|---|
| open | open | x1 (0 dB) | +4 dBu pro line, hot sources |
| closed | open | x4.0 (+12 dB) | consumer gear at full volume (~1 Vrms) |
| open | closed | x7.7 (+18 dB) | weak portable outputs |
| closed | closed | x10.7 (+20.6 dB) | -10 dBV consumer nominal -> ~10 Vpp |

| Output level: JP701 (L) / JP801 (R) | Gain | 10 Vpp Eurorack becomes |
|---|---|---|
| open | x0.327 (-9.7 dB) | 3.3 Vpp, about +3.5 dBu (pro line) |
| closed | x0.101 (-19.9 dB) | 1.0 Vpp, about -9 dBV (consumer line) |

## Wiring

| Connector | Pins | Connect |
|---|---|---|
| J2 LINE IN (2x8 box header, deep edge, middle) | 2n-1 = IN n tip, 2n = IN n sleeve (n = 1..6), 13..16 GND (spare) | 16-way ribbon; split each adjacent wire pair to its jack: tip lug, sleeve lug. Pin 1 = IN1 tip (triangle, square pad) |
| J3 LINE OUT (2x5 box header, deep edge, top) | 3 / 4 = OUT L tip / sleeve, 7 / 8 = OUT R tip / sleeve, 5 / 6 GND, 1, 2, 9, 10 open | 10-way ribbon; wires 3-4 to OUT L, 7-8 to OUT R |
| J1 power (2x5 box header, deep edge, bottom) | 1 / 2 = -12 V (top end, silk `-12V`) | Eurorack 10-pin power cable |
| Pigtail pads (top edge) | square pad = tip / core, round pad = sleeve / shield | Deep edge -> panel edge: L R 1 2 3 4 5 6; dress them through the slot in that order, left to right seen from the front |

J2 and J3 are **not power headers**. A 10-pin power cable on J3 only meets GND or open pins, but a
16-pin power cable on J2 would put ±12 V on jack wires and burn the 10R sleeve resistors.

## Mechanics

- 12HP panel (60.6 x 128.5 mm): jacks Ø9.7 (3/8" bushing) at X 13.5 / 37.5, Y 36.5 / 59.5 / 82.5 /
  105.5 (IN1 IN2 / IN3 IN4 / IN5 IN6 / OUT L OUT R); pigtail slot 46 x 13 mm at X 27 Y 16 (a 3.5 mm
  plug passes), cable order printed below it; rail holes X 12.58 / 53.22. No other holes.
- **Printed backer** (`panels/backer/`): a 2.4 mm plate behind the panel with a 10 mm rib grid. Each
  jack frame sits on a 1.2 mm land, so the jack nut clamps backer and panel together (thread grip
  2.8 mm on FR4, 3.2 mm on the printed panel). Three bosses take M3 heat-set inserts; the board is
  screwed to them from its B side (H1 top and H3 bottom near the panel, H2 at the deep edge on a fin
  between the first two jack rows, where the IDC plugs push).
- Board on edge at panel X 55.2 (F face) .. 56.8 (B face), panel Y 9..119, from 1.0 mm to 45 mm
  behind the panel rear. Jack frames end 6.45 mm before the board's parts; the box headers sit at
  the deep edge, so the IDC plugs are behind the jack lugs.
- **Module depth: 45 mm below the panel rear.** Keep it clear of the busboard headers in the case.
- Assembly: insert the heat-set inserts; panel + backer + jacks (nuts tight); ribbons on the jack
  lugs; board onto the bosses (3 x M3 x 6); plug the ribbons and the power cable; pigtails out
  through the slot.
- The jack geometry (27 mm behind the panel, 19 mm frame, 1/4" thread) is the Switchcraft #11
  drawing; the user's clones (SKU YQP8693) are not measured. Measure one before ordering or printing.

## Files

| Path | Contents |
|---|---|
| `hardware/line-in-6.kicad_{pro,sch,pcb}` | Schematic S2, board P3 / R3 (routed) |
| `hardware/LineIn6.kicad_sym`, `LineIn6.pretty` | Pinned stock symbols / footprints (`docs/schematic-symbols.json`, `PROVENANCE.json`) |
| `panels/` | 12HP FR4 panel (`front-pcb/`), printed panel (`front-cad/`), printed backer (`backer/`), see `panels/README.md` |
| `jlcpcb/` | Carrier Gerbers + BOM / CPL, panel Gerbers, source manifest (`jlcpcb/README.md`) |
| `docs/research.md` | Brief, decisions, numbers, sourcing |
| `docs/line-in-6-schematic.pdf`, `docs/fit/` | Schematic PDF, ERC / DRC JSON, renders |
| `docs/geometry.json` | Board + panel frame, board holes / backer bosses, jacks, slot, connector pins |
| `docs/jlcpcb-audit-requirements.json` | Circuit stress per part for the assembly audit |
| `tools/` | Footprint import, schematic / layout / panel generators, `route.py` (the hand-drawn R3 copper), checks, `build_assembly.py` + `render_assembly.py` (review renders), `build_concepts.py` (the A / B / C study) |

Rebuild from `modules/line-in-6` (the board is generated, then routed by `route.py`):

```sh
python3 -B tools/import_footprints.py
python3 -B tools/build_schematic.py
python3 -B tools/build_layout.py          # placement, discards copper
python3 -B tools/route.py --upto 6        # R3 routing batches 1..6
python3 -B tools/build_layout.py --panel  # 12HP FR4 panel
freecadcmd panels/front-cad/build_front_panel.py
freecadcmd panels/backer/build_backer.py
python3 -B tools/check_board.py           # vias vs SMD pads, pour pieces, courtyard to edge
python3 -B ../../opt/kicad-tools/kicad_tools.py check --config tools/kicad-project.json --reports research/native
```
