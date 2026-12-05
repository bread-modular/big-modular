# line-in-6 — circuit / release contract

## Circuit (S2)

- Channel n (1..6): J2 pin 2n-1 = IN{n}_TIP (jack tip), pin 2n = IN{n}_SLV (jack sleeve wire).
  Cn01 / Cn02 10u X5R in series; Rn01 1M tip bleed to GND; Rn02 10R sleeve to GND (ground-sense:
  the receiver measures tip - sleeve at the board, so a ground-loop voltage across Rn02 is rejected).
  Un A difference amplifier: Rn05 10k tip -> (+), Rn06 10k || Cn04 100p (+) -> GND, Rn03 10k sleeve
  -> (-), Rn04 10k || Cn03 100p (-) -> out (BALn).
- Un B non-inverting: (+) = BALn, Rn07 10k || Cn05 100p out -> (-), Rn08 3.3k + JPn01 and
  Rn09 1.5k + JPn02 from (-) to GND. Gain x1 / x4.0 / x7.7 / x10.7. Rn10 1k 1206 -> Jn02 pigtail
  pad 1 (tip), pad 2 GND.
- LINE OUT L / R (refs 7xx / 8xx; L = U7 B half pins 5-7, R = U7 A half pins 1-3): J701 / J801
  pigtail pad 1 -> R{m}01 68k -> LDIV -> R{m}02 33k, C{m}01 100p C0G, R{m}03 10k + JP{m}01 to GND
  -> U7 follower -> C{m}02 10u -> R{m}04 100R 1206 -> J3 (pin 3 L, pin 7 R); R{m}05 100k bleed on
  the jack side of C{m}02. x0.327 open, x0.101 with JP{m}01 bridged.
- J3: 1, 2, 9, 10 not connected; 3..8 signal / GND only (power-cable mis-plug meets GND or nothing).
- Power: J1 2x5 box header (pin 1/2 -12 V, 3-8 GND, 9/10 +12 V) -> D1 / D2 B5819W -> +12V / -12V,
  C1 / C2 10u, Cn06 / Cn07 100n at Un pins 8 / 4 (U1..U7). +5 V not used.
- Values must stay 1 % for the receiver (CMRR) and C0G for the 100p parts.

## Board (P3 / R3)

- 44 x 110 mm, 2 layers, all parts on F. The board stands on edge at the right side of the module, at
  right angles to the panel, F side toward the jacks (F face at panel X 55.2). Board x runs away from
  the panel (x = 44 is 1.0 mm behind the panel rear, x = 0 is 45 mm behind it), board y runs down
  the panel from panel Y 9.0: board (x, y) = panel Y 9 + y, depth 45 - x.
- Held by the printed backer (`panels/backer/`): M3 screws from the B side through H1 (39.5, 4.5),
  H2 (6.0, 39.0), H3 (39.5, 105.5) into heat-set inserts in its bosses. The boss faces (Ø7) touch F
  only inside the hole courtyards; no B copper within 3.05 mm of a hole (screw head).
- Deep edge (X 4.75 / 7.29 pin columns, rot 0): J3 LINE OUT (pin 1 Y 18.645), H2, J2 LINE IN (pin 1
  Y 48.645), J1 power (pin 1 -12 V on top, Y 80.145); D1 / C1 (+12 V) and D2 / C2 (-12 V) below J1.
- Top edge: pigtail pads, pad 1 (signal) Y 7.8, pad 2 (GND) Y 3.0, deep -> front L R 1 2 3 4 5 6 at
  X 2.9 + 3.4 k. Line-out group (U7 rot 180) between them and the IN1 row.
- Rows IN1 (Y 33.4) .. IN6 (Y 94.4), 12.2 mm pitch: input vias X 14.15 (sleeve yc, tip yc + 2.0),
  U at X 26.6, 1k at the panel-edge side; out bus X 38.5 + 0.45 (n - 1) up to the top band
  Y 12.25 - 0.45 (n - 1).
- B.Cu: GND plane, the input lanes beside the header pins (X 9.5..12.65, IN1 / IN2 up, IN3..IN6 down,
  nested), +12 V trunk X 25.2 and -12 V trunk X 28.6 (0.4 mm) with per-row stubs, bottom feeds
  Y 101.7 (+12 V) / 104.3 (-12 V), -12V_IN down the left edge. F.Cu: signals + GND pour.
  Signals 0.25 mm, power 0.4 mm, vias 0.3 / 0.6 mm (`min_through_hole_diameter` 0.3).
- `min_copper_edge_clearance` 1.0 mm; courtyards >= 1.0 mm from the edge (measured).
- Pour pieces: one main piece per layer; pad / via-tied pieces between header pins and, on B, one
  21.7 mm2 piece between the trunks per row (tied by the C{n}07 GND via).
- Designators on F.Fab; F silk carries the pigtail order, jumper letters, LVL L / R, `-12V`, the
  gain legend and the NOT POWER header legends.

## Panel (P2) and backer

- 12HP, 60.6 x 128.5 mm, FR4 1.6 mm (`panels/front-pcb/`) and 2.0 mm print (`panels/front-cad/`):
  rail holes X 12.58 / 53.22; jacks Ø9.7 at X 13.5 / 37.5, Y 36.5 / 59.5 / 82.5 / 105.5; pigtail slot
  46 x 13 mm at X 27 Y 16. `tools/build_layout.py --panel` asserts the front gaps (labels, nuts, rail
  screw heads, slot) and, behind the panel, jack frame (R9.5) to board parts >= 5 mm.
- Backer (`panels/backer/build_backer.py`, from `docs/geometry.json`): plate 2.4 mm, land 1.2 mm,
  ribs 10 mm, bosses on the board holes; it asserts no overlap with the jack envelopes, the slot or
  the board's parts outside the boss faces.

## Release gates

Shared `check` with `tools/kicad-project.json` (ERC/DRC/parity + source manifest), `tools/check_board.py`,
panel native DRC, the backer checks, the assembly audit (`jlcpcb/README.md`), then the user's JLCPCB preview and order.
Nothing is accepted by a supplier, built or measured.
