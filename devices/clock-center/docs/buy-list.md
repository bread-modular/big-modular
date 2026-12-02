# Clock Center: parts to buy (S5 / P7, 2026-11-29)

Everything the user buys and fits by hand, per box, with alternatives that fit the **same footprint / envelope**
(dimension evidence from the data sheets). The JLCPCB-assembled SMD parts come with the board order (section A).
Prices and stock were read on 2026-11-29 (DigiKey pages, the live JLCPCB / LCSC catalog via
`opt/kicad-tools/jlcpcb/catalog.py`); "not read" = not seen on a primary page. **Recheck stock right before ordering**;
an LCSC part is only usable if its free stock (`canPresaleNumber`) covers the order and `minPurchaseNum` is 1 (root
`AGENTS.md`). Raw research: `research/buy/report.md` (ignored).

## A. With the board order (JLCPCB)

| Board | Order | Notes |
|---|---|---|
| Main board (2 layers since P8) | PCB + PCBA, SMD only, bottom side none (all on F) | 130 placements, 30 LCSC codes in 32 BOM rows (export 2026-12-02, `jlcpcb/main/`; S5: the three 470R LED resistors and their C23179 row are gone); Extended types (S4): RP2350B, ABM8-272-T3, FTC201610S3R3MBCA, H11L1SM, 74HCT125D (5, was 7: R9 / R10 27R moved to C25190 Preferred Extended, SW1 / SW2 to TS-1088 C720477 Basic) |
| USB board (2 layers) | PCB + PCBA, 12 SMD on F (8 LCSC codes) | Extended: TYPE-C-31-M-12, nSMD075, SMAJ5.0A, USBLC6-2SC6 |
| Panel board (2 layers) | **bare PCB**, nothing assembled | every part below is hand-fitted |

All 36 assembled LCSC codes of S4 were live-checked on 2026-11-29: none pre-order, all `minPurchaseNum` 1 (lowest free
stock H11L1SM C899473 1,736, L1 C5832345 6,291, RP2350B C42415655 7,177). S5 only removes a row (35 codes now), so there
is no new code to check. Not routed yet, so no Gerbers / CPL exist.

## B. Hand-fitted parts and hardware (per box)

### B1. DIN sockets (fixed by the user)

| Qty | Pick | Source | Price / stock |
|---|---|---|---|
| 17 | **HOOYA DIN-512H**, panel mount, 5,000 cycles | LCSC **C20611698** | $0.36 at 10+; 237 free, min 1 (enough for 13 boxes) |

### B2. Shrouded IDC box headers, 2.54 mm, vertical, keyed

Footprints `IDC-Header_2x03 / 2x05 / 2x08_P2.54mm_Vertical`: 2.54 grid, Ø1.0 holes (clears the 0.64 mm square pin,
0.905 mm diagonal), body 8.9 mm wide, length rows x 2.54 + 7.6 = 15.2 / 20.3 / 27.9 mm.

| Qty | Where | Pick (LCSC) | Pick (DigiKey) | Same-footprint alternatives |
|---|---|---|---|---|
| 17 x 2x3 | main J10..J26 (MIDI IN + OUT 1..16) | **BOOMELE C11214**: 15.22 x 8.8 x 8.8 mm, Ø1.0; $0.10, 45,729 free | **Würth 61200621621** (732-5394-ND): 15.28 x 8.85; $0.50, 28,889 | HanElectricity HY2541WV-N-2x3P (LCSC C17179450, 15.22 x 8.8, 2,838 free); CNC Tech 3020-06-0100-00 (15.24 x 9.0, not stocked) |
| 2 x 2x5 | main J4, panel J1 (LCD ribbon) | **BOOMELE C5665** (same series sheet; 173,183 free) | **Würth 61201021621** (732-2094-ND): 20.36 mm; $0.45, 58,366 | On Shore 302-S101 (ED1543-ND, 20.36 x 8.85; $0.27, 212,946); CNC Tech 3020-10-0100-00 (20.32 x 9.0) |
| 2 x 2x8 | main J5, panel J2 (controls ribbon) | **BOOMELE C3406**: 27.92 mm; 33,857 free | **Würth 61201621621** (732-2095-ND): 27.98 mm; $0.60, 6,308 | On Shore 302-S161 (ED10523-ND, $0.37, 25,463); HanElectricity HY2541WV-N-2x8P (LCSC C17179455, 166 free) |

Not usable: Würth on LCSC (C4354917 / C5364137 pre-order, C4355000 1 free); LCSC "2x3P box header" keyword hits are
plain pin headers; BOOMELE C9136 is a 2x6.

### B3. IDC ribbon sockets (crimp) and ribbon

| Qty | Pick | Fit evidence | Alternatives |
|---|---|---|---|
| 17 (+3 spare) x 6-way | **BOOMELE 2.54-2*3P, LCSC C33344** (body + crimp bar + strain relief), $0.14, 2,923 free | 12.32 x 6.90 mm, diagonal 14.1 mm: passes the Ø16 wall hole with the harness made up (modelled 12.8 x 6.6) | ZHOURI FC-2.54-6P C5258890 ($0.08, 622 free; listed as 2 pieces, strain relief not confirmed); Würth 61200623021 (DigiKey 732-5443-ND, 12.3 x 7.0, $1.88). No 3M 6-way exists |
| 2 x 10-way | **BOOMELE C8373** ($0.11) or **Würth 61201023021** (732-2102-ND, $0.46) | mates the 2x5 headers | 3M 89110-0103 (3M11964-ND); On Shore 101-106 + 101-10-S |
| 2 x 16-way | **BOOMELE C8372** ($0.11) or **Würth 61201623021** (732-2103-ND, $0.75) | mates the 2x8 headers | 3M 89116-0103 (3M11965-ND) |
| 1.5 m 6-way, 0.6 m 10-way, 0.6 m 16-way | **3M 3365/06, /10, /16** grey flat cable, 1.27 mm, 28 AWG (DigiKey by the foot: 3365/06-ND $0.61/ft, 3M157849-100-ND, 19-3365/16-DS-ND) | 1.27 mm pitch for the IDC sockets | 3M 3302 colour-coded (not read) |

Harness: 17 identical 60 mm ribbons, wire 1 (red stripe) DIN 4, 2 DIN 2, 3 DIN 5, 4 shell tab, 5 / 6 cut back
(`docs/spec.md` §4.7).

### B4. USB board link (Preci-Dip, stack 7.7 mm on 8.0 mm standoffs)

| Qty | Part | Pick | Status | Same-stack alternatives |
|---|---|---|---|---|
| 2 | 1x5 machined socket (main J6 / J7) | **Preci-Dip 310-87-105-41-001101** (DigiKey 1212-1094-ND) | $0.64, 5,240 in stock. Data sheet: 4.2 mm high, 3.7 mm cavity, takes Ø0.40-0.56 pins, Ø1.0 hole | Mill-Max 310-43-164-41-001000 64-way strip cut to 5 (ED6264-64-ND, $11.60): 4.19 mm, stack -0.01 mm |
| 2 | 1x5 machined pin header (USB board J3 / J4) | **Preci-Dip 350-10-105-00-006101** | **not stocked at DigiKey** (42 marketplace units); LCSC pre-order. Data sheet: 3.5 mm insulator, 3.6 mm Ø0.47 pin | **Preci-Dip 350-10-164-00-006101** 64-way strip cut to 5 (1212-1141-ND, $18.10, 222): identical dimensions; Mill-Max 350-10-164-00-006000 strip (ED6864-64-ND, $15.40): 3.61 mm, stack +0.11 mm, still 3.42 mm engaged (cavity 3.7) |

Not a fit: Preci-Dip 350-10-105-00-001101 (4.0 mm: needs 8.2 mm standoffs, its 3.96 mm pin bottoms out); plain
0.64 mm square-pin headers (too thick for the machined clips). Machined strips lose about one position per cut.

### B5. Front panel

| Qty | Part | Pick | Same-footprint alternatives |
|---|---|---|---|
| 6 | Key switch (`SW_Cherry_MX_1.00u_PCB`: Ø4.0 centre, Ø1.7 pegs ±5.08, Ø1.5 pins) | **Cherry MX2A-G1NW** Brown, 5-pin PCB mount, > 100 M (DigiKey 1644-MX2A-G1NW-ND, $1.75, 309) | Cherry MX2A-11NW Black, 5-pin, > 100 M (1644-MX2A-11NW-ND, 1,889); Kailh BOX V2 Brown CPG1511F01S109, 5-pin, 80 M, same hole drawing (Kailh store). Near: Gateron G Pro 3.0 5-pin (peg size not on its drawing); MX2A-G1NN is 3-pin plate mount (fits, pegs unused; the P6 lid plate holds it) |
| 6 | Keycap, blank DSA 1u (legends are printed on the lid) | **P7: Adafruit 4997 black x 5** (SOURCE, STOP, TEMPO − / +, TAP) **+ Adafruit 4999 light grey x 1** (PLAY, the one light key); 10-packs, same DSA series as the P6 pick, 18.6 x 18.6 x 6.4 mm (modelled: 0.7 mm to the well side, 0.7 mm clear when pressed). Price and stock not read for 4997 | Adafruit 5008 translucent smoke (same series); YMDK DSA 1u PBT black / grey (height not stated); Adafruit 5662 black relegendable (flat top, about DSA size, not modelled) |
| 1 | LCD | the user's 1.54" 240 x 240 ST7789 SPI module (AliExpress) | no exact alternative checked (other 1.54" modules differ in size / holes) |
| 4 + 4 + 4 | LCD mounting | M2 x 3 nylon spacer OD 4 (Würth 960030010), M2 x 8 pan head (B&F MPMS 002 0008 PH, H739-ND), M2 nut (B&F MHNZ 002 4, H761-ND) | any |
| 1 | Spare-input header (panel J4) | not fitted | any 1x5 2.54 mm header |

No LEDs (S5 / P7, user: "NO LEDs needed. Panel is enough"): the P6 LEDs (Kingbright WP710A10L*D) are off the list.

### B6. Enclosure hardware and print

| Qty | Part | Pick | Notes |
|---|---|---|---|
| 14 | M3 heat-set insert | **CNC Kitchen TC-M3x5.7** or **ruthex RX-M3x5.7** (L 5.7, OD 4.6) | holes are Ø4.0 x 6.8 deep (vendor: ≥ L + 1); P7: 4 lid corner bosses, 6 floor bosses, 4 panel bosses |
| 2 + 2 | M3 socket head, ISO 4762: **2 x M3 x 30** (front corners) + **2 x M3 x 40** (rear corners) | any A2, black oxide to match | P7: from under the floor through the counterbored corner pillars into the lid inserts (no screws on the top); the lid slopes, so front and rear differ |
| 14 | M3 x 6 pan head, ISO 7045 | any A2 | 6 main board, 4 panel board, 4 USB standoffs |
| 2 | M3 x 8 F-F hex standoff | **Keystone 24402** (36-24402-ND, 5.5 AF, $0.90) | LCSC C551328 works too (8 mm, 4.7 AF) |
| 34 + 34 | M3 x 8 pan head + M3 hex nut 5.5 AF | B&F MPMS 003 0008 PH (H743-ND) + MHNZ 003 (H762-ND) | DIN-512H flanges (two per socket) |
| 4 | Rubber foot | **3M Bumpon SJ5012** Ø12.7 x 3.5 black (SJ5012-0-ND) | in the Ø13.5 x 1 mm floor recesses; SJ5001 (concave) also fits. SJ5382 is only Ø6.4 |
| 2 sticks | Heat-shrink 1/16" 2:1 | **TE RNF-100-1/16-0-STK** (484-RNF-100-1/16-0-STK-ND, $1.51) | ~70 joints; alt Alpha Wire F2211/16 CL103 |
| 1 | Debug header (optional, main J3) | LCSC **C32713271** or Sullins PRPC005SAAN-RC | any 1x5 2.54 mm pin header |
| ~330 g + a few g | PLA, **matte black / charcoal** (case) + **light grey** (labels) | P2S with AMS for the two-colour lid | `enclosure/print/`; a textured PEI plate gives the lid top (printed face down) a matte finish |

## C. Still to check on real parts

- DIN-512H body against the Ø16 hole and the lug eyelets for 28 AWG + heat-shrink (O2).
- LCD module thickness, holes and header position (O3).
- Keycap fit in the 20 mm wells and the 14.0 mm plate holes on a test print (switches clip into a printed plate).
- Insert holes (lid, floor and panel bosses) and the screw counterbores on a test print (printed holes come out
  undersize); the lowercase 4 mm two-colour labels.
