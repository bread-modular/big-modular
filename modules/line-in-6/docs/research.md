# LINE IN 6 — research and circuit intent

## 00. P3 / R3 brief (user, 2026-12-02) — side board and printed backer; supersedes S2 / S6 / S7 / S8 below

"Make the cut out big there we can send a 3.5mm jack with cascading wires from this. Also, when the
1/4 inch jacks goes in, they might touch with the PCB part. May be we need to move it to a side and
there won't be any sockets behind. [...] Use 2 layers." Then, after the concept study
(`tools/build_concepts.py`, ideas A brackets / B printed backer / C cage): "Let's do B and finish
routing too."

| # | Decision (P3 / R3) | Why |
|---|---|---|
| P1 | Board stands on edge at the right side of the module, at right angles to the panel, F side (all parts) toward the jacks; 44 x 110 mm, 2 layers | Nothing behind the jacks. The board spans panel Y 9..119 (inside the rail band 8..120.5), its panel edge 1.0 mm behind the panel rear, its deep edge 45 mm behind it |
| P2 | Jacks in two columns X 13.5 / 37.5, rows Y 36.5 / 59.5 / 82.5 / 105.5 (24 x 23 mm) | Jack frame (R9.5, worst orientation) to the board's tallest SMD (1.75 mm SOIC): 6.45 mm |
| P3 | Pigtail slot 46 x 13 mm obround at X 27 Y 16 | A 3.5 mm plug (about Ø7 with strain relief) passes with its cable; 6.65 mm web to the top jack nuts; rail screw heads clear |
| P4 | J1 / J2 / J3 vertical box headers along the deep edge (pins at X 4.75 / 7.29) | The IDC plugs stand about 15 mm off the F face; behind the 27 mm jack lugs they cannot touch them (plugs start about 34 mm behind the panel, lugs end at 29.8 mm) |
| P5 | Printed backer (idea B): 2.4 mm plate under the panel, each jack frame on a 1.2 mm land in a Ø20 pocket, 10 mm rib grid, three M3 heat-set insert bosses for the board (H1 / H3 near the panel edge, H2 at the deep edge on a fin between jack rows 1 and 2) | The jack nuts clamp plate + panel (grip 2.8 mm FR4, 3.2 mm printed); H2 takes the IDC plug push where it happens. Fin 3 x 11.4 mm section: about 0.9 mm deflection / 19 MPa for a 30 N push at the deep edge (PETG, beam estimate) |
| P6 | Pigtail pads along the top edge, deep -> front L R 1 2 3 4 5 6 (3.4 mm pitch, same SolderWire footprint) | The cables leave the F face toward the slot right above; dressed in pad order they read L R 1..6 left to right through the slot |
| P7 | Rows IN1 (top) .. IN6 at 12.2 mm, flow from the deep edge (B lanes from J2, vias at X 14.15) to the panel edge (1k, out bus X 38.5..40.75 up to a top band) | J2 sits in the middle of the deep edge: IN1 / IN2 lanes go up, IN3..IN6 down, nested so nothing crosses |
| P8 | Line-out group (U7 turned 180°: L half left, R half right) between the pigtail band and the IN1 row, J3 beside it on the deep edge | Short LO lines; LOL enters J3 between the pin rows, LOR along Y 27.5 under the group |
| P9 | Rails on B: +12 V trunk X 25.2, -12 V trunk X 28.6, fed along the bottom edge from D1 / C1 and D2 / C2 under J1 | The trunk order keeps the two bottom feeds from crossing; every op-amp has its own 100n at the pin with its own GND via |

Numbers (calculated, not measured): module depth below the panel rear 45 mm (board deep edge); jack
frame to SMD 6.45 mm; slot web 6.65 mm; backer 54.6 x 109.3 x 42.5 mm print, about 20 cm3. The
S2 circuit, BOM and gains are unchanged.

## 0. S2 brief (user, 2026-12-02) — supersedes the S1 internal board below where they differ

"We use these wall mounted 1/4 inch jacks [open-frame mono jacks, Switchcraft #11 style, SKU
YQP8693]. They will connect to the front panel of the module. Also add two line outs where they
convert Eurorack to standard. Add a cutout on the top of the module where it will add space to put
8 3.5mm audio wires. Where those wires have 3.5mm jack on one ends and other end solder to these ins
and outs (except for the ones for 1/4 inch jacks). We have 16pin and 10pin IDC sockets. Carry the
cables related to 1/4 inches for those."

Read as: LINE IN 6 becomes a Eurorack module with its own front panel carrying the eight 1/4" jacks;
the jacks reach the board on a 16-pin (six inputs) and a 10-pin (two outputs) IDC ribbon; the eight
Eurorack-level points (six input-channel outputs, two line-out sources) are solder pads for 3.5 mm
patch-cable pigtails that leave through a slot at the top of the panel.

| # | Decision (S2) | Why |
|---|---|---|
| S1 | 12HP panel, 2 x 4 jacks at 22 x 24 mm, Ø9.7 holes | Switchcraft #11: 3/8" bushing, 1/2" nut (R7.35), 3/4" frame; 22 mm leaves room for molded plugs and keeps the frames clear of the standoffs |
| S2 | Board parallel to the panel, 30 mm behind it on three M3 x 30 F-F standoffs, all parts on F facing back | The jacks stand ~27 mm behind the panel (1-5/16" overall - 1/4" thread); the board's B side faces them with only trimmed THT leads. Standoffs at the panel corners / edge where no jack frame is (checked by the panel generator) |
| S3 | Mono jacks -> tip + sleeve per jack on adjacent ribbon wires; the receiver's (-) senses the sleeve wire, tied to GND by 10R on the board | The jacks are TS. Ground-sense input: a ground-loop voltage between a mains-powered source and the Eurorack ground drops across the 10R and is rejected by the difference amplifier (~35 dB, 1 % resistors) instead of being amplified |
| S4 | J2 2x8: pin 2n-1 tip, 2n sleeve, 13..16 GND; J3 2x5: 3 / 4 L, 7 / 8 R, 5 / 6 GND, 1, 2, 9, 10 open | One adjacent wire pair per jack. J3 avoids the Eurorack power pin positions, so a 10-pin power cable on it only meets GND / open pins. J2 cannot (12 signal pins): silk NOT POWER |
| S5 | Line out: 68k / 33k divider + NE5532 follower + 10u + 100R; level jumper adds 10k across 33k | 101k load on the Eurorack source; 10 Vpp -> 3.3 Vpp (+3.5 dBu, pro) or 1.0 Vpp (-9 dBV, consumer); AC-coupled, bleed on the jack side; the follower drives cables. Unbalanced (TS jacks) |
| S6 | Pigtail pads: KiCad SolderWire 0.5 mm2, 4.8 mm pitch, Ø1.15 drill, top edge right behind the slot | Core + twisted shield of a 3.5 mm patch cable fit; the cable goes straight from the slot to the pads. Panel order L R 1..6 |
| S7 | J2 / J3 vertical box headers along the bottom edge; ribbons fold round the bottom edge | The board edge is 10 mm inside the rail gap there; the side edges are 1.3 mm from the neighbours |
| S8 | 58 x 100 mm, 2 layers (still in the 100 x 100 price class) | Rows at 12 mm, input lines on a nested B lane, out bus + top band on F |

Numbers (calculated, not measured): line out x0.327 / x0.101, input impedance 101k / 75.7k, output
100R, 1.6 Hz into 10k; supply 7 x NE5532 <= 112 mA per rail; module depth below the panel rear about
45 mm (30 + 1.6 + box header + ribbon plug). Sourcing: section 5.


## 1. Brief (user, 2026-12-01)

"A Line into Eurorack level conversion PCB with components. Audio only. Six of these in, 2.54 mm
sockets for both in and out. An internal board for converting line ins (1/4") into our multi-mix
project. Two solder jumpers per channel to increase the gain. Design and route." Then: "make it
JLCPCB FAB ready".

- Internal board, no front panel: the user wires six panel-mounted 1/4" jacks to the input sockets
  and the output sockets to the six modules/multi-mix inputs (4 IN + 2 RTN).
- modules/multi-mix inputs (its `docs/research.md` D3): 100k, AC-coupled (10u), full scale
  +/-7.07 V (14.1 Vpp), so 10 Vpp Eurorack audio sits at -3 dBFS.

## 2. Decisions

| # | Decision | Why |
|---|---|---|
| D1 | Balanced receiver per channel (difference amplifier, four 10k, G = 1), then a non-inverting gain stage | 1/4" line sources are TRS balanced (pro gear) or TS unbalanced (consumer). A receiver takes both: a TS jack grounds the ring (wire ring to sleeve on a TS panel jack). Out = tip - ring, in phase |
| D2 | Gain stage G = 1 + RF / RG, RF 10k; JPn01 bridges RG1 3.3k, JPn02 bridges RG2 1.5k (parallel) | "Two jumpers to increase gain": open = x1, every closed jumper adds gain. Four settings: x1 / x4.0 / x7.7 / x10.7 (0 / +12.1 / +17.7 / +20.6 dB) |
| D3 | Gain targets | Open: +4 dBu pro line (3.5 Vpp sine) and hot synth / Eurorack-level sources; peaks clip at the multi-mix full scale (~+17 dBu). A: consumer gear at full volume (~1 Vrms -> 11 Vpp). B: weak portable outputs (~0.5 Vrms -> 11 Vpp). A+B: -10 dBV consumer nominal (0.89 Vpp sine -> 9.6 Vpp) |
| D4 | NE5532DR (C7426, Basic) | 5 nV/rtHz, low distortion, drives the 1k + cable easily, unity-gain stable, Basic part (no feeder fee); the repo already uses it (modules/usb-audio, multi-mix) |
| D5 | 10u X5R 0805 coupling on both legs + 1M bleed on the jack side | Blocks source DC (1.6 Hz corner with 10k); the bleed holds the jack side at 0 V so plugging in does not thump. modules/multi-mix is AC-coupled too |
| D6 | 100p C0G across the receiver feedback and its (+) leg, 100p across RF | RF roll-off at 159 kHz; the matched pair keeps the receiver's HF common-mode rejection |
| D7 | 1k 1206 output resistor | Isolates the op-amp from cable capacitance; a short to GND is 10.5 mA / 0.11 W (0.25 W part) |
| D8 | Power: keyed (shrouded) 2x5 box header, B5819W series diode per rail, 10u bulk per rail, 100n per op-amp supply pin | modules/line-in power entry; the box header prevents a reversed cable on an internal board |
| D9 | 2-layer, everything on F, one channel per 13 mm row: input socket left, output socket right | Fits 46 x 99.5 mm (under 100 x 100). B is a GND plane with two rail trunks |

## 3. Numbers (calculated, not measured)

- Gain: x1 open; JPn01 1 + 10/3.3 = 4.03; JPn02 1 + 10/1.5 = 7.67; both 1 + 3.03 + 6.67 = 10.7.
- Input impedance: hot 20k, cold 10k (to the receiver's virtual node), 1M bleed in parallel.
- Bandwidth: 1.6 Hz (10u x 10k) .. 159 kHz (100p x 10k) per stage; NE5532 GBW 10 MHz at G = 10.7 -> ~900 kHz.
- Output swing: about +/-10.5 V on +/-11.6 V (after the diodes); multi-mix clips first (+/-7.07 V).
- Output DC offset: NE5532 Vos + Ib x 10k, x10.7 at most: tens of mV worst case; multi-mix is AC-coupled.
- Supply: 6 x NE5532 at 8 mA typ / 16 mA max -> <= 100 mA per rail.
- CMRR (common-mode rejection): 1 % resistors limit it to >= 34 dB worst case (typically 40+ dB).
  The two coupling caps see 20k and 10k (corners 0.8 / 1.6 Hz), a ~0.9 deg phase mismatch at 50 Hz
  worth about 36 dB. Fine for short internal wiring and unbalanced sources; not a studio balanced input.

## 4. Protection limits

- Inputs: 10u in series + 10k; a +/-12 V DC mis-wire only passes as a step. No clamp diodes (line
  inputs on an internal board).
- Outputs: 1k into the multi-mix input; not rated for another output or a +/-12 V source wired onto it.
- Power: series Schottky per rail; the box header is keyed.

## 5. Sourcing (S2, live-checked 2026-12-02 01:41-01:42 UTC and again for R3 04:34 UTC, JLCPCB catalog endpoint used by `opt/kicad-tools/jlcpcb`)

All fifteen codes Basic, minimum purchase 1, free stock (`canPresaleNumber`) far above 5 boards; no
pre-order part. The R3 recheck (same BOM; `research/catalog-r3/`) gave the same picture: lowest free
stock NE5532DR C7426 193,409 for 35 needed; every `minPurchaseNum` 1.

| Part | LCSC | Per board | Free stock |
|---|---|---|---|
| NE5532DR | C7426 | 7 | 197,139 |
| 10u 25V X5R 0805 (CL21A106KAYNNNE) | C15850 | 16 | 4,748,072 |
| 100p 50V C0G 0603 (CL10C101JB8NNNC) | C14858 | 20 | 4,432,748 |
| 100n 50V X7R 0603 (CC0603KRX7R9BB104) | C14663 | 14 | 26,352,982 |
| 10k 1 % 0603 | C25804 | 32 | 27,141,317 |
| 1M 1 % 0603 | C22935 | 6 | 4,024,813 |
| 10R 1 % 0603 (0603WAF100JT5E) | C22859 | 6 | 3,583,674 |
| 3.3k 1 % 0603 | C22978 | 6 | 2,452,867 |
| 1.5k 1 % 0603 | C22843 | 6 | 1,691,154 |
| 68k 1 % 0603 | C23231 | 2 | 773,081 |
| 33k 1 % 0603 | C4216 | 2 | 2,268,856 |
| 100k 1 % 0603 | C25803 | 2 | 13,745,206 |
| 1k 1 % 1206 | C4410 | 6 | 1,417,272 |
| 100R 1 % 1206 | C17901 | 2 | 1,321,586 |
| B5819W SOD-123 | C8598 | 2 | 1,877,450 |

Hand-fitted (not in the BOM / CPL): J1 2x5 and J3 2x5 shrouded box headers, J2 2x8 shrouded box
header (any standard 2.54 mm part), eight pigtail solder pads (copper only), 14 solder jumpers (copper
only), the printed backer (`panels/backer/`) with three M3 heat-set inserts (M3 x 4, OD about 4.5)
and three M3 x 6 screws, the eight 1/4" jacks (user stock).

(S1, 2026-12-01: the ten S1 codes, same results; replaced by the table above.)

## 6. Open

- Not built, not measured: noise, THD, CMRR and gain are datasheet / calculation values.
- The user's jacks (SKU YQP8693) are not measured: hole size, depth behind the panel (27 mm assumed),
  thread length (the backer adds a 1.2 mm land: grip 2.8 mm on FR4, 3.2 mm on the printed panel) and
  frame width (19 mm) come from the Switchcraft #11 drawing.
- Module depth 45 mm below the panel rear (board deep edge): check against the case floor and keep
  the module away from the busboard headers.
- The backer is not printed or load-tested; the fin numbers are beam estimates.
- A 16-pin Eurorack power cable plugged into J2 would burn the 10R sleeve resistors (silk NOT POWER).
