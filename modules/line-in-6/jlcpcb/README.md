# line-in-6 — manufacturing export (S2 / P3 / R3 side board, P2 12HP panel)

Generated from the accepted sources with the shared `opt/kicad-tools/jlcpcb/export.py`. Never
hand-edit these files: change the sources, then re-export with the commands below. The R2 set
(58 x 100 mm board on standoffs) and the S1 set (46 x 99.5 mm internal board) are replaced and were
never committed. The printed backer that carries the board is in `../panels/backer/` (print, not a
JLCPCB part).

| Path | Data |
|---|---|
| `line-in-6-gerbers.zip` | Carrier Gerber / drill ZIP (upload this) |
| `assembly/bom.csv`, `assembly/positions.csv` | Carrier BOM and CPL (upload these) |
| `line-in-6-panel-gerbers.zip` | 12HP FR4 front panel Gerber / drill ZIP (separate order, no assembly) |
| `carrier/`, `panel/` | Export: ZIP unpacked (copper, masks, silks, pastes, edge, PTH / NPTH drills), BOM, CPL, report |
| `source-sha256.json` | PCB / project / schematic + panel sources and export SHA-256 (checked by `check`) |

The top-level ZIPs and `assembly/` CSVs are byte-identical copies of the files in `carrier/` / `panel/`.

## Upload map

| Order | Files | Options |
|---|---|---|
| Carrier PCB | `line-in-6-gerbers.zip` | 2 layers, FR4, 1.6 mm, **44.0 x 110.0 mm**, 1 oz, HASL (lead-free fine), any mask colour. Drills (from the PTH / NPTH files): **smallest 0.3 mm** (77 vias), 1.0 mm (36 header pins), 1.15 mm (16 pigtail pads); NPTH 3.2 mm (3 mounting holes H1..H3). No `JLCJLCJLCJLC` marker: pick the order-number option deliberately |
| Carrier assembly | `assembly/bom.csv`, `assembly/positions.csv` | **Economic PCBA, assembly side: Top.** 129 parts in 15 BOM rows, all Basic (no Extended feeder fee) |
| Front panel | `line-in-6-panel-gerbers.zip` | 2 layers, FR4, 1.6 mm, **60.6 x 128.5 mm**, no assembly; NPTH only: 4 x 3.2 mm (rail), 8 x 9.7 mm (jacks), one 46 x 13 mm slot. Black or white mask, silk labels |

### Hand-fitted after delivery (not in the BOM / CPL)

| Refs | Part | Note |
|---|---|---|
| J1 | 2x5 2.54 mm shrouded box header, vertical | Eurorack 10-pin power; pin 1 (-12 V) at the top end (toward J2), `-12V` silk |
| J2 | 2x8 2.54 mm shrouded box header, vertical | LINE IN ribbon (16-way); pin 1 = IN1 tip (square pad, triangle). Not a power header |
| J3 | 2x5 2.54 mm shrouded box header, vertical | LINE OUT ribbon (10-way); 3 = L tip, 7 = R tip. Not a power header |
| J102..J602, J701, J801 | Pigtail solder pads | 3.5 mm patch cable: core to the square pad, shield to the round pad |
| H1..H3 | 3 x M3 x 6 screw into the printed backer's heat-set inserts | Board on edge at right angles to the panel, parts side (F) toward the jacks (`../panels/backer/`) |

The exporter excluded J1..J3 (THT), the eight pigtail pads and the 14 solder jumpers (copper only);
H1..H3 are NPTH holes with no BOM / CPL row. Any standard 2.54 mm box header fits (no part number
chosen or checked).

## Jumpers

Bridge with solder after assembly. Inputs: A (JPn01) x4.0, B (JPn02) x7.7, both x10.7; open = x1.
Line outs: JP701 (L) / JP801 (R) bridged = consumer -10 dBV, open = pro +4 dBu. See `../README.md`.

## Checks at export (2026-12-02, R3)

- Shared `check` (`tools/kicad-project.json`): ERC 0, DRC 0 (all severities, refilled), unconnected 0,
  native parity 0, independent ref / pin / net parity equal, no exclusions, source manifest equal.
- `tools/check_board.py`: no via in an SMD pad or its mask opening; via drill 0.3 mm only (77);
  courtyards >= 1.0 mm from the edge (closest 1.002 mm, H1 / H3); no B copper under the three M3
  screw heads.
- Panel native DRC: 0 violations, 0 opens. Panel generator: label / nut / rail screw head / slot gaps
  (closest 1.62 mm), slot web 6.65 mm, jack frame to board parts 6.45 mm (Switchcraft #11 dimensions,
  not measured). Backer checks (`../panels/backer/checks.json`): no overlap with jacks, slot, board or
  part courtyards; sliced without warnings.
- BOM / CPL: 129 Top parts, 15 rows, every part has an LCSC code (`--require-part-numbers`).
- Assembly audit (strict live 04:41 UTC, 5 boards, `../docs/jlcpcb-audit-requirements.json`): every
  code matched, all 15 Basic, Economy-eligible; 2078 checks pass, none fail. It still returns failure
  for the human review attestations (land pattern, pin mapping, capacitor ESR / DC bias, 796 unknown)
  and the exporter's standard warning, as on the other modules; nothing waived.
- Pre-order check (`canPresaleNumber` / `minPurchaseNum`, 2026-12-02 04:34 UTC): all fifteen codes
  have free stock far above the need and minimum purchase 1 (lowest: NE5532DR C7426, 193,409 free
  for 35; `../docs/research.md` section 5). Recheck right before ordering.

## Reproduce

From `modules/line-in-6`:

```sh
python3 -B ../../opt/kicad-tools/kicad_tools.py check \
  --config tools/kicad-project.json --reports research/native

python3 -B ../../opt/kicad-tools/jlcpcb/export.py hardware \
  --board line-in-6 --schematic line-in-6.kicad_sch --side top --require-part-numbers \
  --manifest jlcpcb/source-sha256.json --overwrite -o jlcpcb/carrier
python3 -B ../../opt/kicad-tools/jlcpcb/export.py panels/front-pcb \
  --board line-in-6-panel --pcb-only --manifest jlcpcb/source-sha256.json --overwrite -o jlcpcb/panel
unzip -o jlcpcb/carrier/line-in-6-gerbers.zip -d jlcpcb/carrier
unzip -o jlcpcb/panel/line-in-6-panel-gerbers.zip -d jlcpcb/panel
cp jlcpcb/carrier/bom.csv jlcpcb/carrier/positions.csv jlcpcb/assembly/
cp jlcpcb/carrier/line-in-6-gerbers.zip jlcpcb/panel/line-in-6-panel-gerbers.zip jlcpcb/

kicad-cli sch export netlist --format kicadxml -o /tmp/line-in-6-symbols.xml hardware/line-in-6.kicad_sch
(cd ../.. && python3 -B opt/kicad-tools/jlcpcb/assembly.py audit \
  --project-dir modules/line-in-6/hardware --board line-in-6.kicad_pcb --symbols-xml /tmp/line-in-6-symbols.xml \
  --cpl modules/line-in-6/jlcpcb/carrier/positions.csv --export-report modules/line-in-6/jlcpcb/carrier/export-report.json \
  --requirements modules/line-in-6/docs/jlcpcb-audit-requirements.json --boards 5 --side top --strict-live)
```

## Before ordering (user)

Check the JLCPCB placement preview: U1..U6 pin 1 (dot, top-left), U7 pin 1 (bottom-right, the part
is turned 180°), D1 cathode bar on the right, D2 cathode bar on the left, and the Gerber viewer. Measure one of your 1/4"
jacks (bushing, thread length, depth behind the panel, frame width) against `../docs/geometry.json`
before ordering the panel or printing the backer. Recheck stock. Nothing is supplier-accepted, built or measured.
