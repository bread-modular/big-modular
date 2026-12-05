# clock-center agent entry point

Read the root `AGENTS.md` first, then this device's `Code.md`, `README.md` and `docs/spec.md`.
Paths here are relative to `devices/clock-center/`.

## Current state

- **S1 schematics (2026-11-28, user: "create the schematics and initial project specs", new root
  folder `devices/`):**
  - **Main board** (`hardware/clock-center.kicad_sch`): RP2350B, USB-C power (J1), USB-C to the PC
    (J2, USB-MIDI), DIN MIDI IN (J10, H11L1), 16 x DIN MIDI OUT (J11..J26, 4 x 74HCT125 on one
    PIO lane each, MIDI_OE_N gate), 2x5 IDC LCD (J4), 2x8 IDC panel (J5), debug header (J3).
    169 parts (S1.1), 141 nets.
  - **Front panel board** (`hardware/clock-center-panel.kicad_sch`): passive. LCD module, six key
    switches, three 3 mm LEDs, two IDC headers and a spare header. 19 parts, 20 nets.
  - **Generated** by `tools/build_schematic.py` from `tools/circuit_main.py` and
    `tools/circuit_panel.py`.
  - **Checks:** native ERC 0 on both boards with every check on (`tools/build_project.py` turns back
    on the four checks the template ignored), and both netlists asserted. Every LCSC code was
    live-checked on 2026-11-28 with no pre-order part (`docs/spec.md` §10).
- **S1.1 + P1 (2026-11-29, mechanics superseded by P2 below; user: keyboard switches as the buttons, long-lasting DIN sockets from DigiKey,
  hand-soldered; "rough through-hole placement and a rough-cut enclosure, show me"):**
  - Schematic field changes only (nets unchanged, netlists asserted, ERC 0 both): J10..J26 = **Lumberg 0105 05**
    (5,000 mating cycles), panel SW1..SW6 = **Cherry MX2A-G1NW** (PCB mount), LCD module header soldered
    straight into J3, **H1..H8** on the main board (four added for the long board), mounting holes out of the BOM.
  - **P1 boards** (`tools/build_layout.py` from `docs/geometry.json`): main 422 x 72 mm, 4 layers, all parts on
    F; all 17 DIN + 2 USB-C in one row on the rear edge (from the back: 5V, PC, IN, OUT 1..16; 22.5 mm pitch,
    +2.5 mm between groups of four); J4 / J5 / J3 at the front edge right of the panel; SMD parked below the
    board, planned groups drawn on Dwgs.User. Panel 168 x 66 mm, 2 layers: LCD left, 2 x 3 keys at 24 mm,
    LEDs above, IDC headers on B. Native DRC: panel 0, main 4 (USB-C stock silk at the edge); parity 0 both;
    unrouted (417 / 41 unconnected). The edge connectors' courtyards cross the rear edge by 0.5 mm by design
    (copper >= 1.25 mm); user to accept.
  - **Rough-cut enclosure** (`tools/build_enclosure.py` FreeCAD -> `enclosure/concept/`, `tools/render_enclosure.py`
    Blender -> `docs/renders/`): 432 x 118 mm, 50 mm rear / 30 mm front, 9.6 deg lid; fit checks PASS (no
    overlaps, panel to main board >= 4.5 mm, keycaps 9.7 mm above the lid). Too wide for the P2S in one piece.
  - The shared `doctor` stops on two stock 3D models this host does not have (QFN-80, Cherry MX); not stripped.
- **S1.2 + P2 (2026-11-29, user: "the cover is not 3D printable, keep one side under 240 mm", DIN sockets on
  all four sides, both USB-C on an external board screwed to the main board with Preci-Dip 5-pin connectors on
  both sides and two M3 hex spacers, LCSC / Asian alternatives for keys and sockets):**
  - **USB board** (`hardware/clock-center-usb.kicad_sch`, `tools/circuit_usb.py`, third project): J1 USB-C POWER
    (5.1k Rd, F1 PTC, D1 TVS, C1), J2 USB-C PC (5.1k Rd, U1 USBLC6, C2, shell C3), J3 / J4 Preci-Dip
    350-10-105-00-006101 1x5 headers on B, H1 / H2 for M3 x 8 standoffs. 16 parts, 11 nets.
  - **Main board** S1.2: those parts (old refs J1, J2, R1, R2, R6, R7, F1, D1, U2, C7, C8) removed; J6 (power:
    +5V x 2, GND x 3) and J7 (VBUS_PC, GND, D+, D-, GND) Preci-Dip 310-87-105-41-001101 sockets; H1..H6 box,
    H7 / H8 USB standoffs. 160 parts, 135 nets. Panel board unchanged (S1.1).
  - **Checks:** ERC 0 on all three (every check on), netlists asserted; USB board codes live-checked 2026-11-29.
  - **P2 boards** (`tools/build_layout.py`): main 215.5 x 151.5 mm, DIN sockets on all four edges (rear: IN + OUT
    1-4 next to the USB board; left 5-8; front 9-12; right 13-16; 25 mm pitch); USB board 40 x 30 mm over the rear
    edge, its headers asserted over J6 / J7 pin for pin; J4 / J5 / J3 behind the panel. DRC main 0 / panel 0 /
    USB 4 (stock USB-C silk at the edge); parity 0 on all three; unrouted (387 / 41 / 47 unconnected). Edge
    connector courtyards cross their edge by 0.5 mm by design; user to accept.
  - **Rough-cut enclosure** 220 x 156 mm, 52 / 36 mm (5.9 deg lid), base and lid each print in one piece on the
    P2S; fit checks PASS (no overlaps, panel to main / USB >= 4.85 mm, Preci-Dip pins 3.3 mm engaged with 0.3 mm
    float). Renders in `docs/renders/` (incl. `enclosure-usb.png`, board plots `*-board-p2.png`).
  - **Sourcing alternatives** (`docs/spec.md` §10.1): DIN HOOYA DIN-504B-M5 (LCSC, drop-in on the Lumberg
    footprint) and Minlenda MLD-DS-5-01-08 (LCSC, 5,000 cycles, needs extra holes); keys Shihao CPG151101D06
    (LCSC, plate mount, 50 M cycles). Not chosen yet.
- **S2 + P3 (2026-11-29; wall / IN boards and U-slot box superseded by S3 + P4 below; user: "use these parts" = HOOYA DIN-512H panel-mount sockets on boards behind the walls,
  keep the Cherry keys (Chinese alternatives only as a suggestion), "the RP2350 does the clocking once"):**
  - **Main board S2** (`tools/circuit_main.py`): one MIDI stream, GPIO0 (MIDI_TX_M, PIO lane or UART0 TX) -> R27 33R ->
    MIDI_TX into all 16 gates of U11..U14 74HCT125 (GPIO1..15 now NC); outputs MIDI_OUT1..16 to four 2x5 IDC wall
    links J11 (rear OUT 1-4) / J12 (left 5-8) / J13 (front 9-12) / J14 (right 13-16): 1 / 10 +5V, even pins GND,
    3 / 5 / 7 / 9 the four drive lines; J10 = 2x5 IDC MIDI IN link (pin 3 DIN 4, pin 4 DIN 5, nothing else). The 17
    DIN sockets and R101..R132 are gone (J15..J26 retired). 117 parts, 89 nets.
  - **Wall board** (`hardware/clock-center-wall.kicad_sch`, `tools/circuit_wall.py`, fitted four times): J1..J4
    DIN-512H (A..D left to right seen from outside), R1..R8 220R, C1 100n, J5 2x5 IDC on B. 14 parts, 14 nets, all SMD
    Basic. **IN board** (`hardware/clock-center-in.kicad_sch`, `tools/circuit_in.py`): J1 DIN-512H + J2 2x5 IDC, no
    supply / ground.
  - **Checks:** ERC 0 on all five boards (every check on), netlists asserted; C25105 / C22962 / C14663 / C20611698
    live-checked 2026-11-29 (DIN-512H 237 free).
  - **P3 boards:** main 158 x 121.5 mm, inset 28 mm from the left / front / right walls, the five links right behind
    their wall links; wall board 110 x 24 mm (sockets at X 10 / 40 / 70 / 100, row 1 mm above centre, J5 between B and
    C); IN board 28 x 24 mm; USB board unchanged (over main X 111); panel unchanged (over main (-5, 42)). DRC main 0 /
    panel 0 / wall 0 / IN 0 / USB 4 (stock USB-C silk); parity 0 on all five; unrouted (314 / 41 / 30 / 3 / 47).
  - **Rough-cut enclosure P3:** same 220 x 156 mm, 52 / 36 mm, 3 mm walls; per socket a 16.5 mm U-slot open to the wall
    top + two M3 holes (flange outside, M3 x 8 + nut), one lid tooth per slot; rear row (IN + OUT 1-4) bore at 36 mm
    above the USB-C, other rows at 17 mm. Fit check PASS (`research/render/enclosure/report.json`). Renders + board
    plots (`tools/plot_boards.py`) in `docs/renders/` (incl. `enclosure-module.png`: the front module lifted out).
- **S3 + P4 (2026-11-29, user: "for DIN sockets we don't need PCB. Let's solder it to the pins ... then we will use
  6p (2x3) IDC sockets to connect each DIN socket"; base of S3.1 below):**
  - **Wall and IN boards retired** (projects, circuit tables, PDFs and plots moved to the ignored `research/retired-s2/`).
    The 17 DIN-512H are wired: each socket's lugs (solder eyelets) take a 6-way ribbon harness with a 2x3 IDC socket.
  - **Main board S3** (`tools/circuit_main.py`): J10 MIDI IN + J11..J26 OUT 1..16 = shrouded 2x3 IDC headers
    (`IDC-Header_2x03_P2.54mm_Vertical`); R101..R132 220R (C22962, Basic) back on the main board, R(99+2n) +5V -> DIN 4,
    R(100+2n) MIDI_OUTn -> DIN 5. OUT header 1 DIN 4 / 2 GND / 3 DIN 5 / 4 GND (shell) / 5, 6 NC; IN header 1 / 3 only.
    One harness for all 17 (wire 1 DIN 4, 2 DIN 2, 3 DIN 5, 4 shell tab, 5 / 6 cut back). 161 parts, 121 nets.
  - **Checks:** ERC 0 on the three boards (every check on), netlist asserted; DRC main 0 / panel 0 / USB 4 (stock USB-C
    silk), parity 0 on all three (`research/drc/*-p4.json`; run kicad-cli with absolute paths, a relative path trips a
    KiCad assert); C22962 / C20611698 re-checked 2026-11-29.
  - **P4 boards:** main outline as P3; headers along the edge facing their wall (rear row Y 28, J10 at (136, 37), left
    X 7 / right X 152 at Y 34 / 60 / 86 / 110 (OUT 16 Y 40), front row Y 115), J3 to (38, 46), H3 / H4 to X 16 / 142.
    USB and panel boards unchanged (rev P4 in the title block only).
  - **Enclosure P4:** same box; Ø16 round hole + two M3 holes per socket, no U-slots, no lid teeth; harnesses modelled
    (S-bend ribbon from the plug top to 20 mm behind the socket face, four wires to the lugs). Fit check PASS
    (harness ribbons >= 1.55 mm from other parts, panel to main 1.58 mm, CAD harness path 26-34 mm -> cut 60 mm, IDC plug
    diagonal 14.4 mm through the Ø16 hole). Renders incl. `enclosure-harness.png` (OUT 10 pulled out) and
    `enclosure-lugs.png`; board plots `*-board-p4.png`.
  - **2x3 box header source closed by S3.1** (user-sourced, DNP); FC-2.54-6P C5258890 for the plug.
- **S3.1 + P5 (2026-11-29, base of S4 / P6 below; user: "2x3 box headers: I will hand solder them with my sourcing. Keep them as
  DNP. Also do the same for Preci-Dip. Keep the USB as is. In the LCD PCB make sure there are no assembly. It needs to
  be pure PCB", plus their LCD: a 1.54" 240 x 240 ST7789 SPI module, "LCD works right?"):**
  - **DNP = hand-soldered with the user's parts:** `HAND_FITTED` in each circuit table -> native `dnp yes`, `in_pos_files
    no` (still in the KiCad BOM); `build_schematic.py` asserts the netlist's DNP set, `build_layout.py` gives those
    footprints `dnp` + `exclude_from_pos_files`. Main J3 / J4 / J5 / J6 / J7 / J10..J26 (22), USB J3 / J4, every panel part.
  - **Main board S3.1:** + **R28 1k** LCD_BL -> GND (BL a driven level with Q1 off: backlight off / PWM also on modules
    that pull BL up inside) + **C45 10u** +3V3 at J4 (moved from the panel). 163 parts, 121 nets. R28 C21190 / C45
    C15850 live-checked 2026-11-29 (Basic, existing BOM rows).
  - **Panel board S1.2 = bare PCB:** C1 / C2 removed, every part DNP; 17 parts, 20 nets. LCD notes for the 1.54" module
    (pin order GND VCC SCL SDA RST DC CS BL = J3).
  - **USB board S1.3:** J3 / J4 DNP only; its USB-C edge exception accepted (O1 closed, D17).
  - **P5:** geometry `lcd` = the seller's drawing (board 32 x 43.7, LCM 31.52 x 33.72, active 27.72 sq, holes Ø2 on 27 x
    38.7, header 1.5 mm from the top, centred); portrait, header to the rear; module at panel (37, 18), J3 row Y 19.5,
    pin 1 X 44.11 (asserted), Ø2.2 board-only NPTH for 4 x M2 x 3 spacers; stack 3.0 / 4.6 / glass 6.8 mm (LCM + tape
    2.2 assumed). Main / USB placement = P4. ERC 0 all three; DRC main 0 / panel 0 / USB 4 (stock USB-C silk), parity 0
    all three (`research/drc/*-p5.json`); fit PASS (LCD glass 1.14 mm under the lid, M2 heads 1.98 mm, header pins +
    nuts 9.04 mm above main parts). Renders + `*-board-p5.png` regenerated (P4 plots removed).
- **S4 final + P6 (2026-11-29, base of S5 / P7 below; user: "make the case look solid and print cap labels on the bottom and top on
  the plate. Add some nice modern UI for the screen. Show the BPM and clock logo and internal next to it. And the
  transport play state ... should need to see better. Get some realistic UI with different angles. Also finalize the
  schematics and show me a list of components to buy with their alternatives (with exact matching footprints). I think we
  fixed on the DIN socket"):**
  - **Schematics S4 = final, frozen for routing** (all three boards rev S4): nets unchanged; all 81 RP2350B pins checked by
    pin name against the symbol; O5 swaps R9 / R10 27R 0402 C25100 -> 0603 C25190 (Preferred Extended) and SW1 / SW2
    K2-1808SN -> XUNPU TS-1088-AR02016 C720477 (Basic, stock footprint `SW_SPST_TS-1088-xR020`, 3D model missing on this
    host -> O8); MPN / Manufacturer / Alt fields on every hand-fitted part. ERC 0 all three (`research/erc/*-s4.json`),
    netlists + DNP asserted, all 36 assembled codes live-checked (none pre-order; main 5 Extended types, USB 4).
  - **Buy list** `docs/buy-list.md` (raw research in the ignored `research/buy/report.md`): picks + same-footprint
    alternatives with data-sheet dimensions (BOOMELE C11214 / C5665 / C3406 box headers on LCSC or Würth 6120xx21621,
    BOOMELE C33344 IDC sockets, Kingbright WP710A10L*D LEDs, blank DSA caps, Preci-Dip 350 header only as a cut strip).
  - **P6 geometry** (`docs/geometry.json`): LEDs D1 PLAY / D2 BEAT / D3 LOCK in a row above the LCD at panel X 33 / 53 /
    73, Y 10.5 (flange stops under the lid, dome 1.1 mm proud, Ø3.1 hole); key legends (`keys.list[].legend`, TEMPO as a
    group label), `enclosure` corner radius / lip / key well + switch plate / inserts / lid screws / feet / `print`
    (Inter Bold 4.0 mm labels, 0.6 mm inlay). DSA caps 18.6 x 6.4 in the stack.
  - **Enclosure P6** (`tools/build_enclosure.py`): solid print-ready base + lid, labels as geometry (`lid_print` inlay,
    `base_print` deboss fill), print set `enclosure/print/` (two-colour 3MF + STL, lid top face down), fit PASS with the
    new checks (pressed keycaps 0.7 mm clear, switches in the plate, lip, one valid solid each, no touching glyphs).
  - **Boards P6:** panel LEDs moved, S4 footprints; DRC main 0 / panel 0 / USB 4 (stock USB-C silk), parity 0 all three
    (`research/drc/*-p6.json`); plots `docs/renders/*-board-p6.png`.
  - **UI** `tools/render_ui.py` -> `docs/ui/` (six states, Inter OFL, RGB565), contract `docs/spec.md` §7.6. **Product
    renders** `tools/render_product.py` (Cycles, OptiX) -> `research/render/product/`, JPEG copies
    `docs/renders/product-*.jpg`; `render_enclosure.py` keeps only the technical views.
- **S5 + P7 (2026-11-29, current state; user: "NO LEDs needed. Panel is enough. BPM should be an int. No floats here.
  This looks like a childish design. Not professional. Put the LCD on top of the keys. Align it to the left of the keys.
  Add the logo right to the LCD to take that space. Put TAP to the right most place. Add some realistic fonts and get
  design inspirations from Torso S-4"):**
  - **Schematics S5** (main + panel; USB stays S4): panel D1..D3 and main R48..R50 470R removed, GPIO30..32 and J5 / panel
    J2 pins 9..11 no-connect. Main 160 parts / 115 nets (130 assembled placements, 29 LCSC codes; no new code), panel
    14 / 17. ERC 0 on all three, no ignored checks (`research/erc/*-s5.json`); netlists, no-connects and DNP asserted.
  - **Integer tempo** (20..300 BPM, 1 BPM steps; external tempo shown rounded): `docs/spec.md` §7.
  - **P7 panel** (`docs/geometry.json`): 162 x 69 mm over main (-2, 34); one key row at Y 59, X 21..141 step 24 =
    SOURCE SW6, STOP SW2, PLAY SW1, TEMPO- SW3, TEMPO+ SW4, TAP SW5 (TAP right-most); LCD module at (9.86, 3.0) so the
    window's left edge = the first well edge (X 11); J2 / J1 on B at (110 / 136, 17) over main J5 / J4 (main board
    placement unchanged); H1..H4 at (4.5 / 157.5, 6 / 59). The LCD over the old 2 x 3 block would be ~92 mm deep vs
    ~76 mm free between the front and rear harnesses, hence one row (told to the user). DRC main 0 / panel 0 / USB 4
    (stock USB-C silk), parity 0 all three (`research/drc/*-p7.json`); plots `docs/renders/*-board-p7.png`.
  - **P7 enclosure** (`tools/build_enclosure.py`): Torso-style slab, R4 corners, 1 mm lid edge, no LED holes, **no top
    screws** (corner pillars counterbored from below, 2 x M3 x 30 front + 2 x M3 x 40 rear socket head into inserts in Ø8
    lid bosses; the build picks the lengths), lowercase **Inter SemiBold** labels left-aligned under the wells, logo
    lockup (16-tick dial mark + "clock center" 9 mm + "midi clock · 16 out" 4 mm) right of the window, right-aligned to
    the key row; walls `out n` / `midi in` / `usb` / `power` + a rear brand line. Fit PASS (panel to main 2.5 mm, new
    base / lid / screw / boss checks). Print set regenerated (matte black + light grey PLA).
  - **P7 UI** (`tools/render_ui.py`): monochrome, JetBrains Mono labels + Inter Display Light integer tempo (3 slots,
    dim leading zeros), 16-step bar, PLAYING = the only solid white block; `docs/spec.md` §7.6. Product renders (Cycles):
    black case, black DSA caps x 5 + light grey PLAY (Adafruit 4997 / 4999), seven views incl. `product-side`.
- **Footprints** (`hardware/CLOCK.pretty`, `tools/import_footprints.py`): KiCad stock (incl. the Cherry MX
  PCB footprint and, S1.2, PinSocket_1x05) + four from modules/16bit; RP2350B thermal vias drilled 0.3 mm; three
  drawn DIN-5 sockets (Lumberg 0105 05 = S1.1 choice, its holes also take Switchcraft 57PC5F / Same Sky SDS-50J /
  HOOYA DIN-504B-M5; Legion DIN-504 and SDS-50J kept). S2: `DIN-5_180deg_HOOYA_DIN-512H_PanelMount` drawn from the
  HOOYA drawing rev A2 (origin = socket axis, plated slots 2.4 x 0.9, tab 5.1 x 1.6, pegs NPTH 1.5). None checked
  against a physical socket. S3: `IDC-Header_2x03_P2.54mm_Vertical` (stock) added; no board uses a DIN footprint now.
- **Current prototype fab package (2026-12-02): main S6/P10, USB S4/P9, panel S5/P8.** C27 moved onto the MCU supply bend (19.8 → 7.7 mm along the rail to U3 pin 60); J1/J2 silk inset on USB. All three native ERC/DRC/opens/parity zero. See `jlcpcb/README.md` for verification, remaining model/bench/preview gates and upload files.
- **S6 + P9 + first JLCPCB export (2026-12-02, superseded by P10; user: the IOVDD caps away from the pins and the +1V1 run
  on the back "are easily fixable ... Once you fix them, do the JLC stock check and adapt and re-export"):**
  - **Main board P9** (schematic unchanged, S6; `research/route/route_main.py`, base unchanged): C11 at pin 24, C13 at pin 41,
    C14 at pin 50 (pad gap 0.46 / 0.6 / 1.27 mm), C19 + C15 on the feed 3.3 / 5.2 mm from pins 59 / 60, C18 beside C16 at
    pin 76; pin 64 gets a 0.9 mm wide link to pin 60 / C20 (~5.7 mm of path). **Pins 64, 68, 69 still have no capacitor at
    the pin** (LX / FB / USB / QSPI on both sides; fed by the +3V3 ring). **+1V1 = a 0.4 mm ring on F under the package**
    (half-side 2.35 mm, between the +3V3 ring and the exposed pad) + 22.6 mm on B in four straight 0.5 mm links (regulator
    via at C22 -> pin 51 via 8.3 mm, then 4.85 / 4.25 / 5.25 mm to three vias on the ring; P8: 42.5 mm round the chip).
    Bottom-left re-laid: crystal turned 180 deg (XIN ~4 mm, was 11), C28 / C29 at the crystal pads, DBG_RX beside DBG_TX;
    RST / CS lanes 0.15 mm up, the four right-side key lanes turn 0.45 mm later; F pour kept out from under the package
    (rule area). DRC 0 / unconnected 0 / parity 0 (fresh refill and saved fills, also with the five template-ignored DRC
    checks switched on), ERC 0, 698 tracks (32 on B, 132 mm) / 77 vias, `audit.py` clean (`research/drc/*-p9*.json`,
    `research/erc/*-p9.json`). USB / panel boards: copper unchanged (P8), title blocks corrected. Plot
    `docs/renders/main-board-p9.png`.
  - **Live stock check** (`research/jlc-p9/free_stock.py`, 2026-12-02 09:41..09:43 UTC, 5 boards): all 36 codes (main 30,
    USB 8, two shared) have free stock above the need, `minPurchaseNum` 1, Economic flag, catalog MPN = BOM MPN: no
    pre-order part, **nothing swapped**. Lowest free: H11L1SM C899473 1,681.
  - **JLCPCB export `jlcpcb/`** (shared `export.py`; read `jlcpcb/README.md`): `main/` 130 parts / 32 rows top + Gerbers
    (2 layers, 158 x 121.5 mm, smallest hole 0.3 mm), `usb/` 12 parts / 9 rows top, `panel/` bare PCB; manifests declared
    as `source_manifest` in `tools/kicad-project*.json`. `research/jlc-p9/verify_export.py`: BOM = CPL = assembled SMD
    footprints, CPL = board, drills = board, paste per pad, manifest hashes equal. **The shared `check` still stops on
    the two missing stock 3D models (O8)**, so native kicad-cli ERC / DRC + that script stand in. Economic vs Standard
    PCBA not checked; no JLCPCB preview; not supplier-accepted; not built.
- **S6 + P8 (2026-12-02, base of P9 above; user: "review the schematics and update as needed. Then do the routing. See if
  you can do a 2 layer board"):**
  - **Schematic S6** (main; panel note only; USB stays S4): GPIO map by package side (GPIO4 PC_VBUS_DET, 12 MIDI stream,
    13 MIDI_OE_N, 20 / 21 debug, 28..30 SPARE3..1, 31..36 SOURCE TAP T+ T- STOP PLAY, 37 LCD_BL_N, 38 SCK, 39 MOSI, 40 DC,
    41 CS, 42 RST, 45 MIDI_RX, 46 V5_SENSE = ADC6; `docs/spec.md` §5), R27 220R 0603, gate per port by pin side
    (`GATE_OF`), J3 order GND SWDIO SWCLK DBG_RX DBG_TX, C20 0603 C19666. Same 160 parts / 115 nets. ERC 0 all three
    (`research/erc/*-s6.json`). C19666 taken from the catalog 2026-12-02, its free stock / pre-order status not recorded; no code re-checked
    since S4: check all at the export.
  - **P8 geometry:** main board **2 layers**; left-column and front-row 2x3 headers turned 180 deg (same centres /
    shrouds), so the signal pins 1 / 3 / 5 are the inner row on all four walls.
  - **All three boards routed by hand** (`research/route/route_main.py`, `route_usb.py`, `route_panel.py` on `rlib.py`;
    every position / track / via written out there; bases `research/route/base-*.kicad_pcb`, `rebase.sh` after a
    schematic or geometry change; notes in `research/route/STATE.md`). **The native PCBs own placement and copper now:
    `tools/build_layout.py` only makes the unrouted bases.**
    Main: DRC 0 / unconnected 0 / parity 0, 686 tracks (35 on B, 152 mm) / 77 vias, B GND pour one piece, F pour 29
    tied pieces. USB: DRC 4 (accepted stock USB-C silk) / 0 / 0, 67 tracks / 14 vias. Panel: DRC 0 / 0 / 0, 119 tracks,
    no vias (LCD + +3V3 on F, keys / spares on B). Reports `research/drc/*-p8.json`; `research/route/audit.py`: no via
    in an SMD pad, smallest hole 0.3 mm, courtyards >= 1.0 mm from the edge (USB-C excepted), no SMD pad within 2 mm of a
    hand-soldered pad.
  - **2-layer compromises, not measured (P8; the first two are reworked in P9 above):** no capacitor right at IOVDD
    pins 24 / 41 / 50 / 64 (six 100n grouped on the feed leg at X 83.9), +1V1 as ~45 mm of track on B under the MCU.
    Still true: the +5V MIDI ring fed at one end, short B hops (U11 enable, +3V3 to R15, LCD_BL to J4.10, USB-board
    VBUS_PC), and the LCD / key +3V3 strap fed through the ring and pin 41 by a 0.2 mm lane.
  - **Stale after S6 / P8:** pin numbers in the older parts of `docs/spec.md` (§5 and the S6 block are current),
    `README.md`, `Code.md`, `docs/buy-list.md` (R27 33R), and the enclosure fit report (not re-run for P8 / P9).
- **Not started:** firmware. Enclosure fit check not re-run since P7 (header centres and outlines unchanged).
- **Open:** `docs/spec.md` §9.

## Boundaries

- Shared tools stay in `../../opt/`.
- Raw reports, catalog caches, STLs and the full render set go in the ignored `research/`; only the
  curated renders in `docs/renders/`.
- Bread Modular is read-only.
- No commits unless the user asks. No merges, pushes, orders or uploads.
- Routing follows root `AGENTS.md`: manual, divide and conquer, no autorouters, no vias in SMD pads,
  1 mm edge keep-out, no hole under 0.3 mm.
