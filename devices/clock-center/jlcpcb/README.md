# clock-center — manufacturing export (main S6 / P10, USB S4 / P9, panel S5 / P8)

Three separate prototype PCB orders, two with top-side assembly. The main and USB packages were regenerated
on 2026-12-02 with the shared exporter. The unchanged panel package was verified against its sources.
Use the upload map below; never edit the production files by hand.

Nothing is built or measured. This is not an order approval: the JLCPCB previews (part matches, pin 1,
rotations, DFM) are still to be checked by hand.

## Contents

| Path | Data |
|---|---|
| `main/clock-center-gerbers.zip` | Main board Gerber / drill ZIP (upload this) |
| `main/assembly/bom.csv`, `main/assembly/positions.csv` | Main board BOM and CPL (upload these) |
| `main/board/` | Main board export: ZIP unpacked (F / B copper, masks, silk, paste, edge, PTH / NPTH drills), BOM, CPL, export report |
| `main/source-sha256.json` | Main board sources and export SHA-256 |
| `usb/clock-center-usb-gerbers.zip` | USB board Gerber / drill ZIP (upload this) |
| `usb/assembly/bom.csv`, `usb/assembly/positions.csv` | USB board BOM and CPL (upload these) |
| `usb/board/`, `usb/source-sha256.json` | USB board export unpacked + report, hashes |
| `panel/clock-center-panel-gerbers.zip` | Panel board Gerber / drill ZIP (upload this, **no assembly**) |
| `panel/board/`, `panel/source-sha256.json` | Panel export unpacked (empty BOM / CPL) + report, hashes |

The ZIPs beside each `board/` and the `assembly/` CSVs are byte-identical copies of the files in `board/`.
Each manifest is declared as `source_manifest` in `tools/kicad-project*.json`.

## Upload map

| Order | Files | Options |
|---|---|---|
| Main board PCB | `main/clock-center-gerbers.zip` | **2 layers**, FR4, 1.6 mm, **158.0 x 121.5 mm**, 1 oz copper, HASL, **tented vias**, no via-in-pad / POFV (no via in an SMD pad except the nine thermal vias in the RP2350B exposed pad, part of the footprint). **Smallest hole 0.3 mm** (77 vias 0.3 / 0.6 mm + the nine 0.3 / 0.5 mm thermal vias); other holes 1.0 mm (header pins), 8 NPTH 3.2 mm (M3). Over JLCPCB's 100 x 100 mm special price |
| Main board assembly | `main/assembly/bom.csv`, `main/assembly/positions.csv` | **Assembly side: Top.** 130 parts in 32 BOM rows, all SMD on the front. Smallest parts: 0402 passives and the RP2350B (QFN-80, 0.4 mm pitch). 30 codes: the 4.7u 0402 C23733 is two BOM rows (C21 / C23 and C22 use two land patterns of the same part) and so is the TS-1088 switch C720477 (RESET, BOOT) |
| USB board PCB | `usb/clock-center-usb-gerbers.zip` | 2 layers, FR4, 1.6 mm, 40.0 x 30.0 mm, 1 oz, HASL, tented vias. Smallest hole 0.3 mm (14 vias 0.3 / 0.6 mm); eight plated slots 0.6 mm wide (USB-C shell legs), four NPTH 0.65 mm (USB-C pegs), two NPTH 3.2 mm |
| USB board assembly | `usb/assembly/bom.csv`, `usb/assembly/positions.csv` | **Assembly side: Top.** 12 parts in 9 BOM rows (8 codes: the two USB-C receptacles are two rows), both receptacles included. The receptacles sit at the board edge (their shells overhang it by design) |
| Panel board PCB | `panel/clock-center-panel-gerbers.zip` | 2 layers, FR4, 1.6 mm, 162.0 x 69.0 mm, **bare PCB, no assembly**. No vias; holes 1.0 / 1.5 mm plated, 1.7 / 2.2 / 3.2 / 4.0 mm NPTH (Cherry MX, M2 spacers, M3) |

Economic or Standard PCBA is JLCPCB's call at the order form (board size, QFN pitch); it was **not**
checked here. Every part is flagged Economic-eligible in the catalog (`componentProductType` 0), and all
assembled parts are on one side.

### Hand-soldered after delivery (not in any BOM / CPL)

| Board | Refs | Part |
|---|---|---|
| Main | J10, J11..J26 | 17 x shrouded 2x3 2.54 mm box header (MIDI IN, OUT 1..16; Würth 61200621621 or BOOMELE, `../docs/buy-list.md`) |
| Main | J4, J5 | 2x5 and 2x8 shrouded box headers (LCD, PANEL ribbons) |
| Main | J6, J7 | Preci-Dip 310-87-105-41-001101 1x5 sockets (USB board links) |
| Main | J3 | 1x5 2.54 mm pin header (debug: GND, SWDIO, SWCLK, RX, TX) |
| USB | J3, J4 | Preci-Dip 350-10-105-00-006101 1x5 headers, on the back |
| Panel | SW1..SW6 | Cherry MX2A-G1NW key switches |
| Panel | J1, J2 | 2x5 and 2x8 box headers, on the back |
| Panel | J3, J4 | 1x8 socket for the 1.54" ST7789 LCD module, 1x5 spare header |

The exporter excluded exactly these refs as "Do not populate": 22 on the main board, 2 on the USB board,
10 on the panel (`*/board/export-report.json`). Mounting holes carry no reference in the BOM.

## Current fabrication review — main P10, USB P9, panel P8 (2026-12-02)

- **Main:** C27 is the 10 µF bulk capacitor across the RP2350B's +3V3 supply, not its +1V1 regulator output.
  Pad 1 now sits at the bend of the supply feed; the front-copper path from pad centre to U3 pin 60 is
  **7.7 mm instead of 19.8 mm**. The GND pad has its own 1.25 mm connection to a via outside the pad. The
  pin decouplers and regulator loop were left alone. C3 stays at the LDO input, C44 at the MIDI buffers and
  C45 at the LCD header. No schematic, BOM, connector placement or outline change. 699 tracks / 77 vias.
- **USB:** inset the edge-facing silkscreen of J1/J2 by 0.7 mm in the pinned footprint and board. No changes
  to shell position, lands, slots or copper. **Panel:** no changes.
- **All three:** native KiCad 10.0.8 ERC, DRC (including refill, warnings and exclusions), opens and schematic
  parity all zero, including on a check copy with the five inherited optional rules enabled. Independent
  XML/pad comparison: USB exact; main has only three escaped slashes in NC names (U3 pins 54/55/58);
  panel adds only the four board-only, netless NPTH LCD mounting holes MH1–MH4. No electrical differences.
- Main: one bottom GND contour, closest component courtyard to edge 1.005 mm, closest SMD copper to a hand-
  soldered connector pad 2.05 mm. No routed via overlaps an SMD pad. The footprint's own thermal holes remain.
- Verified the three source/export manifests, upload ZIP copies and all 11 members of each ZIP against the
  unpacked files. Drill and paste counts match the boards; BOM refs, part counts, positions, rotations and
  assembly sides match the PCB footprints. Only C27 moved in the CPL. The two missing stock 3D models still
  prevent the shared full-project check on this host; no enclosure fit or bench test is claimed.
- **Stock rechecked at export, 10:09 UTC:** all 36 exact BOM codes/MPNs have free stock for five sets, minimum
  purchase 1. Lowest free stock: 1,681 H11L1SM (five fitted). Recheck stock, attrition, Gerbers, drill/slots,
  pin 1 and rotations in the supplier preview before ordering. On first articles, check +3V3/+1V1 start-up
  and ripple under load; the pin 64/68/69 placement compromise described below is unchanged.

## Changes in P9 (historical main-board layout)

- **100n capacitors at the RP2350B pins.** C11 at pin 24, C13 at pin 41 and C14 at pin 50 now sit 0.5..1.3 mm
  from their pin (they were grouped 8..12 mm away on the +3V3 feed). C19 and C15 are on the feed 3.3 and
  5.2 mm from pins 59 / 60, behind the regulator's 4.7u C20; C18 is beside C16 at pin 76.
- **Pins 64 (regulator input), 68 and 69 still have no capacitor at the pin.** On one layer there is no
  room: LX, FB and the USB / QSPI lines leave on both sides. They are fed through the +3V3 ring under the
  package; pin 64 has a wider link (0.9 mm of copper) to pin 60 and C20, about 5.7 mm of path.
- **+1V1: a ring on the front under the chip.** The back carries 22.6 mm of +1V1 in four straight links
  (regulator output to pin 51 8.3 mm, then 4.85 / 4.25 / 5.25 mm under the pin rows to the ring), instead
  of 42.5 mm round the chip. No +1V1 on the back under the flash, USB or LCD lines any more.
- Crystal turned so XIN is about 4 mm (was 11 mm); DBG_RX runs beside DBG_TX; no F ground pour under the package.
- Copper: 698 tracks (32 on B, 132 mm) / 77 vias. Schematic unchanged (S6): same 160 parts, 115 nets.

## Parts (live catalog check, 2026-12-02 09:41..09:43 UTC, 5 boards each)

All 36 codes of both BOMs were looked up live on the JLCPCB catalog endpoint of
`opt/kicad-tools/jlcpcb/catalog.py` (`research/jlc-p9/free_stock.py`, snapshot
`research/jlc-p9/free-stock-2026-12-02.json` + raw responses, ignored folder). For every code the free
stock (`canPresaleNumber`) is above the need (placements x 5 + attrition), `minPurchaseNum` is 1 and the
catalog MPN equals the BOM MPN: **no pre-order part, nothing had to be swapped.**

- **Main board, Extended (5 part types):** RP2350B C42415655 (free 6,951), H11L1SM C899473 (free 1,681, the
  lowest), FTC201610S3R3MBCA 3.3u C5832345 (free 6,194), ABM8-272-T3 12 MHz C20625731 (free 10,760),
  74HCT125D C5962 (free 80,170). R9 / R10 27R C25190 is Preferred Extended (no feeder fee).
- **USB board, Extended (4):** TYPE-C-31-M-12 C165948 (free 354,241), USBLC6-2SC6 C7519 (free 7,439),
  nSMD075 C70078 (free 9,317), SMAJ5.0A C83329 (free 33,526).
- Everything else is Basic, including the new C20 4.7u 0603 C19666 (free 1,976,804) and W25Q128JVSIQ
  C97521 (free 67,296).

Public stock is not a reservation: check again right before ordering.

## Checks at the first (P9 main / P8 USB) export (2026-12-02)

- Native `kicad-cli` ERC, every check on: 0 on all three schematics (`research/erc/*-p9.json`).
- Native DRC, all severities, with schematic parity, fresh refill and saved fills: main 0 / unconnected 0 /
  parity 0; panel 0 / 0 / 0; USB 4 warnings (stock USB-C silkscreen at the board edge, accepted) / 0 / 0
  (`research/drc/*-p9*.json`). The project files ignore five DRC checks inherited from the template
  (courtyard missing, track not centred on via, footprint filters / type, tuning profile); a run with all
  five switched on gave no extra finding.
- **The shared `check` / `doctor` did not run:** they stop on two stock 3D models this host does not have
  (QFN-80, Cherry MX), as before. `research/jlc-p9/verify_export.py` did the manifest part instead: every
  recorded source and export hash equals the files.
- Same script: BOM refs = CPL refs = the assembled SMD footprints (130 / 12 / 0), CPL coordinates equal
  the boards, excluded refs = the DNP refs, drill hits = vias + pad holes (main 229 + 8 NPTH; USB 32 incl.
  8 slots + 6 NPTH; panel 51 + 26 NPTH), one paste opening per SMD pad (426 / 56 / 0).
- `research/route/audit.py` on the main board: no via in an SMD pad, smallest drill 0.3 mm, courtyards
  >= 1.0 mm from the edge, no SMD pad within 2 mm of a hand-soldered pad, B ground pour one piece.
- No Gerber viewer was run: look at the JLCPCB preview. CPL rotations are KiCad's; JLCPCB's preview
  decides. Polarised parts to look at: main U1, U3, U4, U9, U11..U14, Q1, D2, D3, L1, Y1; USB J1, J2, U1, D1.

## Reproduce from the repository root

```sh
# Start with the checked-in, routed hardware/*.kicad_pcb files. Do not rebuild the unrouted bases.

for s in main:clock-center usb:clock-center-usb panel:clock-center-panel; do
  d=${s%%:*}; b=${s##*:}
  python3 -B opt/kicad-tools/jlcpcb/export.py devices/clock-center/hardware \
    --board $b --schematic $b.kicad_sch --side top $([ $d = panel ] || echo --require-part-numbers) \
    --manifest devices/clock-center/jlcpcb/$d/source-sha256.json --overwrite \
    -o devices/clock-center/jlcpcb/$d/board
  unzip -o -q devices/clock-center/jlcpcb/$d/board/$b-gerbers.zip -d devices/clock-center/jlcpcb/$d/board
  cp devices/clock-center/jlcpcb/$d/board/$b-gerbers.zip devices/clock-center/jlcpcb/$d/
done
for d in main usb; do
  mkdir -p devices/clock-center/jlcpcb/$d/assembly
  cp devices/clock-center/jlcpcb/$d/board/bom.csv devices/clock-center/jlcpcb/$d/board/positions.csv \
     devices/clock-center/jlcpcb/$d/assembly/
done

```

The prior P9 routing script and one-off research checks are not part of a fresh checkout. The routed
native boards are authoritative. `tools/build_layout.py` only makes the unrouted bases.
