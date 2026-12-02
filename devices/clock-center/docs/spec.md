# Clock Center: project spec (S6 / P10)

A standalone MIDI clock and transport hub built around an RP2350B. It generates MIDI clock and
transport itself, or follows a computer over USB or a DIN MIDI controller, and sends the result to
16 DIN MIDI outputs. Stability comes first.

- **Current PCB fabrication set:** main S6/P10 (C27 at the MCU supply bend), USB S4/P9 (connector silk inset), panel S5/P8. See [fabrication review and upload map](../jlcpcb/README.md). No schematic or enclosure geometry changes.
- **S6 / P9 + first JLCPCB export (2026-12-02; user: the capacitors away from the pins and the +1V1 run on the
  back "are easily fixable ... do the JLC stock check and adapt and re-export"):** main board re-worked round the RP2350B,
  schematic unchanged.
  - **100n at the pins:** C11 at pin 24, C13 at pin 41, C14 at pin 50 (0.5..1.3 mm pad to pad); C19 / C15 on the feed
    3.3 / 5.2 mm from pins 59 / 60 behind C20; C18 beside C16 at pin 76. Pins 64 (VREG_VIN), 68 (USB_OTP_VDD) and 69
    (QSPI_IOVDD) still have none at the pin: on one layer LX, FB, USB and QSPI leave on both sides; they are fed by the
    +3V3 ring, pin 64 by a 0.9 mm wide link from pin 60 / C20 (~5.7 mm of path).
  - **+1V1:** a 0.4 mm ring on F under the package + 22.6 mm on B in four straight 0.5 mm links (regulator output to the
    pin 51 via 8.3 mm, then 4.85 / 4.25 / 5.25 mm under the pin rows to the ring); it was 42.5 mm round the chip. The
    path to pin 51 is 8 mm (was 10); the paths to pins 10 and 32 are about 24 mm (were 20 / 23) and pass four vias
    instead of two. So the rail is not electrically shorter: what changed is the ground side, with half the copper cut
    out of the B plane and nothing under the flash, USB or LCD lines.
  - **Also:** crystal turned (XIN ~4 mm, was 11), DBG_RX beside DBG_TX, no F pour under the package.
  - **Checks:** ERC 0; DRC 0 / unconnected 0 / parity 0 (main, panel), USB 4 accepted silk warnings; 698 tracks (32 on
    B, 132 mm) / 77 vias. Models / data-sheet practice only, nothing measured.
  - **JLCPCB export** in `jlcpcb/` (its `README.md`): main 130 parts / 32 rows, USB 12 / 9, panel bare; all 36 codes
    live-checked 2026-12-02, none pre-order, nothing swapped. Not supplier-accepted, not built.
- **S6 / P8 (2026-12-02, base of P9; user: "review the schematics and update as needed, then do the routing; see if you
  can do a 2 layer board"):** all three boards are **routed, the main board on 2 layers** (was 4).
  - **Schematic review S6 (main board; no part added or removed):** the GPIO map is re-assigned by package side so the
    fan-out is planar on one layer (§5 is the new map; **pin numbers quoted in the older sections below are superseded
    by §5**); R27 33R 0402 -> **220R 0603** (edge ~20 ns on the long MIDI_TX trace round the 2-layer board, bits are
    32 us); each 74HCT125 gate drives the port its pin faces (OUT 4k+1 gate 3, 4k+2 gate 4, 4k+3 gate 1, 4k+4 gate 2);
    J3 pin order GND, SWDIO, SWCLK, DBG_RX, DBG_TX; C20 4.7u 0402 -> 0603 C19666 (Basic). ERC 0 on all three, no
    ignored checks (`research/erc/*-s6.json`); netlists, no-connects and DNP asserted.
  - **Routing P8 (manual, by `research/route/route_{main,usb,panel}.py`; the native PCBs own placement and copper):**
    main DRC 0 / unconnected 0 / parity 0, 686 tracks (35 short ones on B, 152 mm) / 77 vias, B GND pour one piece;
    USB board DRC 4 (the accepted stock USB-C silk at the edge) / 0 / 0, 67 tracks / 14 vias; panel board DRC 0 / 0 / 0,
    119 tracks, no vias (`research/drc/*-p8.json`). No via in an SMD pad, no hole under 0.3 mm, courtyards >= 1.0 mm
    from the edge (USB-C excepted, D17), no SMD pad within 2 mm of a hand-soldered pad.
  - **2-layer compromises (models / data-sheet practice, nothing measured):** IOVDD pins 24 / 41 / 50 / 64 have no
    capacitor at the pin; they share the 0.5 mm +3V3 ring under the package and C11 / C13 / C14 / C15 / C18 / C19 are
    grouped on the +3V3 feed 8-12 mm away. +1V1 runs as ~45 mm of 0.4 mm track on B under the MCU. The +5V ring of the
    MIDI outputs is fed at one end (about 0.43 ohm end to end). Five short hops on B (U11 enable 5.8 mm, +3V3 to R15
    7 mm, LCD_BL to J4.10 5 mm, the VBUS_PC links on the USB board).
  - **Not done:** firmware, enclosure fit re-run for P8 / P9 (header centres and outlines unchanged), any build or
    measurement.
- **Status (2026-11-28):** S1 schematics for the main board and the front panel board, both with
  native ERC 0 (every check on, warnings included) and the generated netlist asserted against the
  circuit tables. Every LCSC code was live-checked on 2026-11-28 with no pre-order parts.
- **S1.1 / P1 (2026-11-29):** Cherry MX2A key switches, Lumberg 0105 05 DIN sockets, eight main-board
  mounting holes (field changes only, nets unchanged, ERC 0 both). Rough P1 placement of the
  through-hole parts on both boards and a rough-cut enclosure with fit checks (§9). Unrouted, nothing
  built, no firmware.
- **S1.2 / P2 (2026-11-29, user: "keep one side under 240 mm so the cover prints", DIN sockets on all
  four sides, USB-C on a replaceable board on Preci-Dip 5-pin links + two M3 hex spacers, LCSC / Asian
  alternatives for the keys and sockets):** a third board (USB board) takes both USB-C and their protection;
  the main board gets the two Preci-Dip sockets J6 / J7 and the standoff holes H7 / H8. A 220 x 156 mm box
  with the 17 DIN sockets on all four walls (§9). ERC 0 on all three boards, DRC parity 0, fit check PASS.
  Its mechanics are superseded by P3.
- **S2 / P3 (2026-11-29, user: "use these parts" = panel-mount HOOYA DIN-512H sockets on small boards behind the
  walls, keep the Cherry keys (Chinese alternatives as a suggestion only), and "the RP2350 does the clocking once"):**
  - **One MIDI stream:** GPIO0 (one PIO lane, or UART0 TX) -> R27 33R -> all 16 gates of the four 74HCT125, which stay
    on the main board; GPIO1..15 are freed (§4.4).
  - **Two new boards:** the **wall board** (4 x DIN-512H + 8 x 220R + 100n, fitted on all four walls) and the **IN
    board** (DIN-512H MIDI IN), each on a 10-way ribbon to the main board's J11..J14 / J10 (§4.7).
  - **Main board:** the 17 PCB DIN sockets and 32 220R are gone; 158 x 121.5 mm, inset from the left / front / right
    walls (§9).
  - **Box:** same 220 x 156 mm, 3 mm walls; each wall module (board + 4 soldered sockets) drops into U-slots from
    above, the flanges are screwed to the outer wall face, lid teeth close the slots (§9).
  - **Checks:** ERC 0 on all five boards (every check on), netlists asserted, DRC parity 0 on all five, fit check PASS;
    the new LCSC codes live-checked (§10).
  Its wall and IN boards, 10-way links and U-slot walls are retired by S3 / P4 (sources kept in the ignored
  `research/retired-s2/`).
- **S3 / P4 (2026-11-29, user: "for DIN sockets we don't need PCB. Let's solder it to the pins ... then we will use
  6p (2x3) IDC sockets to connect each DIN socket"):**
  - **No wall / IN boards.** The 17 DIN-512H sit in round holes in the walls (flange outside, two M3 screws), and each
    has its own **6-way ribbon harness** soldered to its lugs (the terminals have solder eyelets) with a 2x3 IDC
    socket on the other end.
  - **Main board S3:** 17 shrouded **2x3 IDC headers** (J10 MIDI IN, J11..J26 OUT 1..16) and the 32 x 220R of the
    current loops (R101..R132) are back on the main board, one pair beside each OUT header (§4.4, §4.7). 161 parts,
    121 nets.
  - **One harness for every socket** (wire 1 DIN 4, 2 DIN 2, 3 DIN 5, 4 shell tab, 5 / 6 cut back), so any harness
    fits any header and a swap harms nothing (§4.7).
  - **P4 mechanics:** box, socket positions, main / USB / panel boards as P3; the headers sit along the board edge facing
    their wall; a socket and its harness come out through the wall hole (lid off, unplug, two screws) (§9).
  - **Checks:** ERC 0 on the three boards (every check on), netlist asserted; DRC main 0 / panel 0 / USB 4 (stock
    USB-C silk), parity 0 on all three; fit check PASS.
- **S3.1 / P5 (2026-11-29, user: "2x3 box headers: I will hand solder them with my sourcing. Keep them as DNP. Also do
  the same for Preci-Dip. Keep the USB as is. In the LCD PCB make sure there is no assembly, it needs to be pure PCB",
  and the LCD they use: a 1.54" 240 x 240 ST7789 SPI module):**
  - **DNP = hand-soldered with the user's own parts** (native KiCad DNP, out of the position files; the shared JLCPCB
    exporter leaves DNP parts out of both CSVs): main J3 / J4 / J5 / J6 / J7 / J10..J26 (22 connectors), USB board J3 /
    J4, and every part of the panel board. The generator asserts the DNP set in each netlist (§11).
  - **Panel board S1.2 = bare PCB:** its two SMD caps are gone (main **C45 10u** at J4 now; the module has its own
    decoupling), so nothing on it is assembled (§6).
  - **LCD = the user's 1.54" 240 x 240 IPS ST7789 module** (§6): header order = J3 pin for pin, 3.3 V. Main **R28 1k**
    pulls LCD_BL low while Q1 is off, so the backlight really turns off and dims on modules that pull BL up inside (§4.6).
    Main board 163 parts, 121 nets; panel 17 parts, 20 nets; USB board unchanged in nets (S1.3).
  - **P5:** the panel LCD area is drawn for the real module (portrait, header to the rear, four M2 x 3 spacers); main
    and USB boards placed as P4. USB board kept as is, its USB-C edge exception accepted (O1 closed).
- **S4 final + P6 (2026-11-29, user: "make the case look solid and print cap labels on the bottom and top on the
  plate. Add some nice modern UI for the screen ... the play state should need to see better ... realistic UI with
  different angles. Also finalize the schematics and show me a list of components to buy with their alternatives (with
  exact matching footprints). I think we fixed on the DIN socket"):**
  - **Schematics S4, final (frozen for routing):** a pin-by-pin review (all 81 RP2350B pins checked by name against the
    KiCad symbol; 74HCT125, H11L1, AMS1117, AO3401A, W25Q128, crystal pin-outs against their data sheets), two Extended
    parts consolidated (O5: R9 / R10 27R -> 0603 C25190 Preferred Extended; SW1 / SW2 -> XUNPU TS-1088-AR02016 C720477
    Basic), MPN / Manufacturer / Alt fields on every hand-fitted part. Nets unchanged; ERC 0 on all three; all 36
    assembled LCSC codes live-checked, none pre-order (§10).
  - **Buy list** with same-footprint alternatives: `docs/buy-list.md` (§10.2).
  - **P6 enclosure, solid and print-ready** (§9): R8 corners, chamfered seam, lid lip, four countersunk lid screws into
    heat-set inserts, inserts in every boss, rubber-foot recesses, a key deck with six wells down to an MX switch plate
    (no view into the box), chamfered LCD window. **Printed labels:** key legends on the lid above the top row (TAP,
    − TEMPO +) and below the bottom row (SOURCE, ■ STOP, ▶ PLAY), LED labels and the logo as a two-colour 0.6 mm inlay,
    socket numbers debossed in the walls (`enclosure/print/`). Keycaps are blank DSA.
  - **Panel P6:** the three LEDs move to a row above the LCD (PLAY, BEAT, LOCK), so the key legends fit above / below
    the keys. Panel board otherwise unchanged; DRC 0, parity 0.
  - **LCD UI** (§7.6): source chip (clock icon + INTERNAL, USB MIDI, DIN MIDI) with sync state, an 88 px tempo, beat
    segments and a full-width transport bar (bright green PLAYING, amber PAUSED, dark STOPPED with a red square);
    `tools/render_ui.py` -> `docs/ui/`. Realistic Cycles renders with the UI on the screen from six angles:
    `tools/render_product.py` -> `docs/renders/product-*.jpg`.
- **S5 + P7 (2026-11-29, user: "NO LEDs needed. Panel is enough. BPM should be an int. No floats here. This looks like a
  childish design. Not professional. Put the LCD on top of the keys. Align it to the left of the keys. Add the logo
  right to the LCD to take that space. Put TAP to the right most place. Add some realistic fonts and get design
  inspirations from Torso S-4"):**
  - **S5 schematics:** the three panel LEDs (panel D1..D3) and their 470R (main R48..R50) are gone; GPIO30..32 and the
    panel ribbon's pins 9..11 are not connected (no-connect flags on both boards). Main 160 parts / 115 nets, panel
    14 / 17, USB board unchanged (S4). ERC 0 on all three, netlists and DNP sets asserted (§11).
  - **Integer tempo:** 20..300 BPM in 1 BPM steps everywhere; an external clock's tempo is shown rounded to the nearest
    integer (the clock itself still follows the source exactly) (§7).
  - **P7 panel, one row of keys:** left to right **SOURCE, STOP, PLAY, TEMPO −, TEMPO +, TAP** (TAP right-most) at 24 mm;
    the LCD sits above the first key, its window's left edge on the key-well edge; the logo lockup (a 16-tick dial mark
    + the lowercase wordmark "clock center" + "midi clock · 16 out") fills the space right of the LCD, right-aligned to
    the key row. An LCD stacked over the old 2 x 3 key block would be ~92 mm deep; only ~76 mm is free between the front
    and rear socket harnesses, so the six keys became one row (§6, §9).
  - **P7 case, Torso S-4 as the reference:** a matte black slab with R4 corners and a crisp 1 mm lid edge, **no screws
    on the top** (four M3 socket-head screws from under the floor into heat-set inserts in lid bosses), dark keycaps with
    one light-grey PLAY cap, lowercase **Inter SemiBold** labels left-aligned under the keys, lowercase socket labels on
    the walls (`out 1`, `midi in`, `usb`, `power`) and a small brand line on the rear wall (§9).
  - **P7 UI:** monochrome and instrument-like: JetBrains Mono labels, a 116 px Inter Display Light integer tempo, a
    16-step bar, and the transport block as the only solid white element when playing (§7.6).
- **Sources:** `tools/circuit_main.py`, `tools/circuit_panel.py` and `tools/circuit_usb.py` (circuit tables, values,
  sourcing), `tools/build_schematic.py` (generator), and `hardware/*.kicad_sch` (generated).
- **PDFs:** `docs/clock-center-schematic.pdf`, `docs/clock-center-panel-schematic.pdf` and
  `docs/clock-center-usb-schematic.pdf`.

## 1. Requirements and decisions

These come from the user conversation of 2026-11-28.

| # | Requirement / decision | Where |
|---|---|---|
| R1 | Send MIDI clock and transport (Start / Stop / Continue, Song Position) generated by the device itself | firmware §7 |
| R2 | Follow clock and transport from a computer (USB) | J2, §4.2 |
| R3 | Follow clock and transport from an external DIN MIDI controller | DIN-512H + harness, main J10, §4.5 |
| R4 | **16 DIN MIDI outputs** | 16 x DIN-512H + harness, main J11..J26, §4.4 |
| R5 | **Stability is the number 1 requirement** | §3 |
| R6 | External front panel (buttons + LCD) on its own board, connected through **10-pin and 16-pin IDC** sockets on the main PCB | J4 / J5, §6 |
| R7 | LCD shows transport and tempo; tempo set with **+ / − buttons** | §6, §7.5 |
| R8 | Clock source chosen on the LCD with **one SOURCE button**. All controls are tactile buttons: no encoder, no switch | §7.5 |
| R9 | Powered from USB, on its **own USB-C**; a second USB-C connects to the PC for MIDI | USB board J1 / J2 |
| R10 | RP2350-based | U3 RP2350B |
| D1 | No per-port mutes or dividers (all 16 outputs carry the same stream) | §4.4 |
| D1a | One MIDI stream from one RP2350 pin, copied to the 16 outputs by hardware buffers (user 2026-11-29: "the RP2350 does the clocking once", reliability first) | §4.4 |
| D2 | No USB isolator (ADuM3160). One opto, on DIN IN only | §4.2, §4.5 |
| D3 | Enclosure is custom and decided later | §9 |
| D4 | Lives in the new root folder `devices/` (not a Eurorack module) | — |
| D5 | Keyboard key switches as the buttons (user 2026-11-29): Cherry MX2A, PCB mount, 1u MX keycaps | §6 |
| D6 | ~~Long-lasting DIN sockets from DigiKey, hand-soldered: Lumberg 0105 05~~ replaced by D11 | — |
| D7 | ~~P1 concept: one row of 17 DIN + 2 USB-C on the back of a 432 mm box~~ replaced by D8 (user 2026-11-29: the cover was not printable) | — |
| D8 | P2 box: every side under 240 mm (one-piece prints on the P2S), DIN sockets on all four sides (user 2026-11-29) | §9 |
| D9 | Both USB-C on a separate, replaceable USB board: Preci-Dip 5-pin links on both sides + two M3 hex standoffs and screws (user 2026-11-29) | §4.1, §4.2 |
| D10 | LCSC (Asian) alternatives for the DIN sockets and key switches next to the DigiKey picks; Cherry on DigiKey stays the key pick (user 2026-11-29) | §10 |
| D11 | Panel-mount **HOOYA DIN-512H** (LCSC C20611698, metal shell, 5,000 cycles) instead of PCB sockets on the main-board edge (user 2026-11-29: "use these parts"); S2 put them on wall boards, S3 wires them (D13) | §4.4, §4.7, §9 |
| D12 | Keys stay **Cherry MX2A**; Chinese switches of similar life only as a suggestion (user 2026-11-29: "not a hard rule") | §10.1 |
| D13 | **No PCB behind the DIN sockets** (user 2026-11-29): wires soldered to the DIN-512H lugs, one **6-pin (2x3) IDC** per socket to the main board; replaces D11's wall / IN boards (the DIN-512H stays) | §4.4, §4.7, §9 |
| D14 | **Hand-soldered connectors are DNP** (user 2026-11-29: "I will hand solder them with my sourcing. Keep them as DNP", also the Preci-Dips): the 2x3 headers, both Preci-Dip pairs and the other hand-fitted headers; JLCPCB assembles SMD only | §10 |
| D15 | **Panel board = bare PCB, no assembly** (user 2026-11-29: "it needs to be pure PCB") | §6, §10 |
| D16 | **LCD = the user's 1.54" 240 x 240 IPS ST7789 SPI module** (GND VCC SCL SDA RST DC CS BL, 32 x 43.7 mm, 4 x M2) | §4.6, §6 |
| D17 | USB board kept as is; its two USB-C courtyards cross the board edge by 0.5 mm by design (user 2026-11-29: "keep the USB as is") | §9 |
| D18 | Case looks solid; key labels printed on the lid ("on the bottom and top on the plate"): top row above, bottom row below the keys; blank keycaps (user 2026-11-29) | §6, §9 |
| D19 | Modern LCD UI: BPM, a clock logo with INTERNAL next to it, a play state that is easy to see (user 2026-11-29) | §7.6 |
| D20 | Schematics finalised (S4) and a buy list with same-footprint alternatives; the DIN socket (DIN-512H) is fixed (user 2026-11-29) | §10 |
| D21 | **No LEDs** on the panel: the LCD shows the state (user 2026-11-29: "NO LEDs needed. Panel is enough"); S5 | §4.6, §6 |
| D22 | **Tempo is an integer** (user 2026-11-29: "BPM should be an int. No floats here"): 20..300 BPM, 1 BPM steps | §7 |
| D23 | **LCD above the keys, left-aligned to them; the logo to its right; TAP right-most** (user 2026-11-29); P7 makes it one row of six keys (the 2 x 3 block plus the LCD would not fit between the harnesses) | §6, §9 |
| D24 | **Professional look, Torso S-4 as the design reference, realistic fonts** (user 2026-11-29: "this looks like a childish design"): black slab, no top screws, dark caps + one light PLAY cap, lowercase Inter labels, monochrome UI | §7.6, §9 |

## 2. System overview

```
 USB board (replaceable, 2 x Preci-Dip 1x5 + 2 x M3 x 8 standoffs)
 ┌──────────────────────────────────────────────┐
 │ J1 USB-C POWER ─ F1 PTC ─ D1 TVS ─ +5V ─ J3 ──┼── main J6 ─ +5V ─┬─ U1 AMS1117-3.3 ─ +3V3 (MCU, flash, panel, LCD)
 │ (power only)                                  │                  ├─ U11..U14 74HCT125 + the 16 loop supplies (220R to DIN 4)
 │                                               │                  └─ U9 H11L1 (MIDI IN opto)
 │ J2 USB-C PC ─ U1 USBLC6 ─────────────── J4 ───┼── main J7 ─ 27R ─ RP2350B USB (USB-MIDI, UF2; VBUS sensed only)
 └──────────────────────────────────────────────┘

 MIDI IN: DIN-512H (rear wall) ═ 6-way harness ═ main J10 (2x3) ─ 220R ─ U9 H11L1 ─ GPIO17 (UART0 RX)

                ┌──────────────── U3 RP2350B ─────────────────┐
                │ core 1: clock engine (SRAM, hardware timer) │── GPIO0 ─ R27 ─ MIDI_TX ─┬─ U11 (4 gates) ─ 4 x 220R pair ─ J11..J14 ═ rear  OUT 1-4
                │ core 0: USB-MIDI, LCD, buttons, settings    │   (one PIO lane)         ├─ U12 (4 gates) ─ 4 x 220R pair ─ J15..J18 ═ left  OUT 5-8
                └──────┬──────────────────────────┬───────────┘                          ├─ U13 (4 gates) ─ 4 x 220R pair ─ J19..J22 ═ front OUT 9-12
                       │      GPIO16 MIDI_OE_N (all 16 buffer enables)                    └─ U14 (4 gates) ─ 4 x 220R pair ─ J23..J26 ═ right OUT 13-16
                  J4 2x5 IDC (LCD, SPI0)     J5 2x8 IDC (6 buttons, 3 spares)                (each J: 2x3 IDC ═ its own 6-way harness ═ one DIN-512H)
                       │  10-way ribbon            │  16-way ribbon
                ┌──────┴──────── front panel board ─┴──────────┐
                │ J3 LCD 1.54" (ST7789, 240x240)   logo         │
                │ SW6 SW2 SW1 SW3 SW4 SW5 (one row, no LEDs)    │
                └───────────────────────────────────────────────┘
```

## 3. Stability design

Every choice below favours a clock that never stutters, never drifts, and never puts garbage on
an output.

- **Crystal timebase.** The 12 MHz crystal (±20 ppm) is the only tempo reference. At 120 BPM,
  20 ppm is 0.0024 BPM.
- **A dedicated clock core.** Core 1 runs only the clock engine. Its code, ISR and data live in SRAM,
  and it is driven by a hardware timer alarm. USB, LCD, buttons and flash writes stay on core 0, so
  they cannot delay a tick.
- **One stream, copied by hardware (S2).** The RP2350 sends the MIDI stream once, on GPIO0 (one PIO state machine;
  UART0 TX works on the same pin). R27 and one trace carry it to all 16 gates of the four 74HCT125, so every port
  switches within the buffers' ~15 ns of each other, and no firmware loop or per-port lane can make one port differ
  from another. A PIO lane starts the start bit on the PIO clock after the FIFO write, so tick jitter stays set by the
  alarm ISR entry (sub-µs from SRAM). For comparison, USB-MIDI from a computer jitters by about 1 ms.
- **Every port has its own driver.** Each output is its own buffer gate with its own 220R pair, so a shorted, miswired
  or hot-plugged cable only loads its own gate through 440R; the other 15 ports and the MCU pin never see it.
- **Real-time traffic only.** The outputs carry clock (F8), Start / Continue / Stop (FA / FB / FC)
  and Song Position (F2). No note or CC traffic queues in front of a clock byte. A byte takes
  320 µs; at 300 BPM a tick comes every 8.33 ms.
- **Hardware-gated outputs.** All 16 buffer enables are on MIDI_OE_N (GPIO16, R18 4.7k pull-up).
  While the MCU is in reset, booting, being flashed or recovering from a watchdog reset, every
  output is high-Z. High-Z means no loop current, which is an idle MIDI line, so receivers never see
  a break or a garbage byte. The firmware sets the stream pin idle-high first, then enables them.
- **Power isolation from the PC.** The box is powered only from the USB board's J1. Its J2 VBUS feeds the
  USBLC6 reference and the main board's sense divider, nothing else. Plugging in, unplugging or rebooting the computer
  cannot reset the box. Power comes in through a 0.75 A PTC and a 400 W TVS, with 132 µF of bulk
  on +5V for the 16 loops switching together.
- **External clock smoothing.** Incoming USB or DIN ticks are timestamped. A PLL locks the internal
  clock to them, and the outputs are always generated internally. USB jitter therefore never
  reaches the DIN outputs. A THRU mode is available as a setting.
- **Flywheel.** If the selected external clock disappears without a Stop, the box keeps running at
  the last tempo, blinks LOCK and shows "SOURCE LOST". It never stops or stutters on its own.
- **Safe persistence.** Settings are written to flash only while stopped. They are stored in two
  copies (A/B) with a sequence number and CRC, so a power cut mid-write keeps the older copy.
  Core 1 keeps ticking during writes because it never touches flash (no multicore lockout).
- **Supervision.** The RP2350 hardware watchdog runs at about 500 ms. Core 0 feeds it only while
  core 1's heartbeat is alive. Brown-out reset is on, and the LCD warns when the +5V monitor
  (ADC0) reads below 4.5 V.
- **Robust inputs.** Every panel input has a 1k series resistor, a 10k pull-up and a 10n filter on
  the main board, so a long ribbon or an ESD hit cannot glitch it. The RP2350 internal pull-downs
  are unused (erratum E9). RUN has a 10k pull-up and 100n.

## 4. Main board circuit (`hardware/clock-center.kicad_sch`)

### 4.1 Power (USB board J1 -> main J6)

The USB board (`hardware/clock-center-usb.kicad_sch`, S1.2) carries both USB-C receptacles and everything
that belongs at a connector, so a worn or broken socket is a two-screw swap. Values are unchanged from S1.1.

- **USB board J1 USB-C** (HRO TYPE-C-31-M-12): power only. R1 / R2 5.1k are the sink Rd (5 V default
  current). D+ / D- are unused. The shell is tied to GND.
- **F1 nSMD075:** 0.75 A hold / 1.5 A trip PTC.
- **D1 SMAJ5.0A:** 400 W TVS, after F1, so F1 trips on a sustained overvoltage. C1 10u at the connector.
- **Link J3 -> main J6** (Preci-Dip 1x5): 1, 2 = +5V; 3, 4, 5 = GND (two pins carry the < 0.35 A, rated 3 A
  each).
- **Main board:** C1 22u + C2 100u on +5V at J6; **U1 AMS1117-3.3** makes +3V3 from +5V, with C3 10u in and
  C4 22u + C5 100n out; **D2** power LED (red 0603, 1k) on +3V3; **+5V monitor** R4 / R5 10k / 10k and C6
  into ADC0 (GPIO40).
- **Mechanics of the link:** Preci-Dip **350-10-105-00-006101** machined pin headers (3.5 mm insulator,
  0.47 mm gold pins) on the USB board's underside plug into Preci-Dip **310-87-105-41-001101** sockets
  (4.2 mm, gold four-finger clips) on the main board: 7.7 mm mated. Two **M3 x 8 hex standoffs** (H1 / H2 on
  the USB board over main H7 / H8, M3 screws from above and below) set the gap to 8.0 mm, so the pins are
  3.3 of 3.6 mm engaged and never carry the plug forces: pushing a USB-C plug in loads the standoffs and the
  back wall, not the pins. Machined sockets are rated 500 cycles, far more than a replacement now and then.

### 4.2 PC USB (USB board J2 -> main J7, USB-MIDI)

- **USB board J2 USB-C** (same part as J1), with R3 / R4 5.1k Rd.
- **U1 USBLC6-2SC6** ESD protection at the connector (C2 100n on its VBUS reference). Shell to GND through
  C3 10n (AC only).
- **Link J4 -> main J7** (Preci-Dip 1x5): 1 VBUS_PC, 2 GND, 3 D+, 4 D-, 5 GND: the pair side by side between
  grounds, about 10 mm of 2.54 mm-pitch connector at 12 Mbit/s full speed.
- **Main board:** **R9 / R10 27R** (0603, S4) in series into the RP2350 USB pins, right at the MCU. **VBUS_PC** feeds only
  the R11 / R12 22k / 33k divider (3.0 V) on GPIO38 for attach detection.
- **No isolator (D2).** MIDI DIN inputs are opto-isolated at every receiver, and the box carries
  no audio, so a PC ground loop has nothing to disturb.
- **Retired refs (S1.2):** main J1, J2, R1, R2, R6, R7, F1, D1, U2, C7, C8 moved to the USB board (renumbered
  there); main C1 / C2 / U1 / R3..R5 / C3..C6 keep their refs.

### 4.3 RP2350B core

This is the RP2350 minimal design, as on modules/16bit, with the 80-pin package.

- **Supply decoupling:** 100n on each of the eight IOVDD pins, QSPI_IOVDD, USB_OTP_VDD and
  ADC_AVDD. VREG_VIN gets 4.7u, VREG_AVDD gets 33R + 4.7u, and there is a 10u bulk cap.
- **Core regulator:** internal, through **L1 3.3u** (cjiang FTC201610S3R3MBCA, as modules/16bit,
  with no polarity mark; check the core regulator at bring-up). DVDD gets 4.7u + 4.7u + 3 x 100n.
- **Crystal:** **Y1 12 MHz ABM8-272-T3**, with R14 1k on XOUT and C28 / C29 15p loads.
- **Flash:** **U4 W25Q128JVSIQ** 16 MB QSPI flash, with C31.
- **Buttons:** **SW1 RESET** (RUN, through R16 1k) and **SW2 BOOT** (QSPI_SS, through R17 1k), XUNPU TS-1088 4 x 3 mm
  (S4, JLCPCB Basic; was the Extended K2-1808SN). For
  the UF2 bootloader on J2, hold BOOT and press RESET.
- **Debug header J3** (1x5): GND, SWCLK, SWDIO, DBG_TX, DBG_RX (UART1). It matches the Raspberry Pi
  Debug Probe and is optional.

### 4.4 MIDI OUT 1..16 (S2: one stream, hardware fan-out; S3: loop resistors back on the main board)

- **Signal path:** GPIO0 (MIDI_TX_M) → **R27 33R** (source termination for the trace that visits the four chips) →
  MIDI_TX → the A input of all 16 gates (U11..U14 74HCT125) → MIDI_OUTn → **220R** (R(100+2n)) → header pin 3 → harness
  wire 3 → DIN pin 5. DIN pin 4 gets **220R from +5V** (R(99+2n)) on header pin 1 / wire 1, and DIN pin 2 plus the shell
  tab go to GND on pins 2 / 4. This is the MIDI 1.0 5 V current loop. OUT 1 = R101 / R102 + J11, ..., OUT 16 = R131 /
  R132 + J26.
- **Why 5 V buffers:** the 74HCT125 runs at 5 V. Its TTL input threshold (V<sub>IH</sub> 2.0 V)
  accepts the 3.3 V GPIO directly.
- **Four ports per chip, one chip per wall:** U11 rear OUT 1-4 (J11..J14), U12 left 5-8 (J15..J18), U13 front 9-12
  (J19..J22), U14 right 13-16 (J23..J26); each chip and its 220R pairs sit beside their headers.
- **Current per chip.** With real receivers each loop draws about 5.3 mA, so a chip
  sees at most about 21 mA. A shorted cable draws 11 mA. The loop current leaves through the port's source 220R and
  comes back on its own drive line, both on the same harness (wires 1 and 3, a ground wire between them).
- **Enable line:** each gate's OE goes to MIDI_OE_N (see §3).
- **Decoupling:** C40..C43 100n per chip plus C44 10u bulk (S2's wall-board 100n is gone with the wall boards).
- **Same stream on every port (D1, D1a).** S1 kept 16 per-port PIO lanes for possible later per-port features; the
  user does not want them (2026-11-29), so S2 drives all ports from one pin. GPIO1..15 are free (§5).
- **Refs:** S3 brings back R101..R132 (the S1 refs of the same 220R pairs) and uses J10..J26 for the 2x3 headers (S1:
  the DIN sockets; S2: J10..J14 2x5 links, J15..J26 retired).

### 4.5 MIDI IN (DIN-512H on the rear wall, harness to J10)

- **J10 (2x3 IDC):** pin 1 = DIN 4 (MIDI_IN_4), pin 3 = DIN 5 (MIDI_IN_5). Pins 2 / 4 (the harness's DIN 2 and shell
  wires) and 5 / 6 are not connected: MIDI spec, no ground link to the sender, so the IN socket's shell floats in the
  plastic wall. The IN harness is the same as the outputs'.
- **Main board:** MIDI_IN_4 → **R19 220R** → **U9 H11L1SM** LED → MIDI_IN_5, with **D3 1N4148W** as a reverse clamp.
- **Supply and output:** U9 runs from +5V (its threshold is specified there). Its open-collector
  Schmitt output has **R20 1k to +3V3** and goes to GPIO17 (UART0 RX), which idles high.
- **A swapped harness harms nothing:** an OUT socket's harness on J10 makes that socket the input; the IN harness on an OUT
  header makes the IN socket an output (440R in the loop). Nothing drives a supply or ground into a wrong place.

### 4.6 Front panel interface

- **J4 (2x5 IDC, LCD):** SPI0 runs through **R21..R25 33R** source terminations.
- **Backlight:** the LCD backlight supply (LCD_BL) is switched high-side by **Q1 AO3401A**. R26 4.7k
  keeps it off until GPIO23 drives low, and PWM dims it. **R28 1k (S3.1)** pulls LCD_BL to GND while Q1 is off: many
  1.54" modules feed BL into their own transistor with a pull-up, and a floating BL would leave the backlight on. With
  R28, BL is a driven 0 / 3.3 V level, which works with modules that switch the backlight themselves (BL = enable) and
  with those whose BL is the LED supply (3.3 mA in R28 while on).
- **LCD supply (S3.1):** **C45 10u** at J4 (moved from the panel board, which is a bare PCB now); the module carries
  its own decoupling (and on most of these modules a small LDO).
- **J5 (2x8 IDC, controls):** the six buttons and three spares each have **1k series + 10k pull-up**,
  and the buttons also get **10n** (100 µs with the pull-up). **S5:** no panel LEDs (D21): the S4 LED drivers (R48..R50
  470R from GPIO30..32) are gone and J5 pins 9..11 are not connected.
- **Mounting:** H1..H6 are M3 holes into floor bosses (the two rear corners, H3 / H4 16 mm in from the front corners
  (P4), two in the front half); H7 / H8 carry the USB board's M3 x 8 standoffs. All are out of the BOM and placement
  files.

### 4.7 Socket harnesses (S3)

- **No board behind the sockets (D13).** Each HOOYA DIN-512H's five flat terminals and its shell tab end in solder
  eyelets (HOOYA drawing rev A2; eyelet size not dimensioned). A 6-way 1.27 mm flat ribbon (28 AWG) is soldered to them
  on the bench; its other end carries a 2x3 IDC socket (FC-6P type) that plugs into the socket's own header on the main
  board.
- **Harness wiring (all 17 the same):**

```
 ribbon wire / header pin     DIN-512H lug       OUT header (J11..J26)        IN header (J10)
 1 (red stripe)               pin 4              220R to +5V (source)         MIDI_IN_4 -> 220R -> opto
 2                            pin 2 (shield)     GND                          not connected
 3                            pin 5              220R from its 74HCT125 gate  MIDI_IN_5
 4                            shell tab          GND                          not connected
 5, 6                         cut back           not connected                not connected
```

- **Why this order:** on the socket the arc pins run 1-4-2-5-3, so wires 1..3 land on 4-2-5 side by side without
  crossing, wire 4 goes over to the shell tab, and the loop pair (wires 1 / 3) has a ground wire between them. On the
  2x3 header pins 1 / 3 are the signals in one row and 2 / 4 the grounds in the other.
- **Every harness fits every header,** so there is one harness to make 17 times and a mix-up cannot damage anything
  (§4.5). The shrouded headers are keyed, so a plug cannot go on reversed or offset.
- **Length:** the CAD path from the plug top to the lugs is 26-34 mm; cut every ribbon to about **60 mm** from the IDC
  plug to the lugs, which leaves enough slack to plug it in while the socket is still outside its hole (§9).
- **Soldering:** tin the eyelets and the wire ends, hook each wire through its eyelet, solder, and slide 1.5-2 mm heat
  shrink over each joint (the arc lugs are about 2.7 mm apart on the Ø7 circle). Cut wires 5 / 6 flush at the ribbon end.
- **Retired (S3):** the S2 wall board (4 x DIN-512H + 8 x 220R + 100n + 2x5 link) and IN board, their 10-way ribbons and
  the 2x5 links J10..J14; the U-slots and lid teeth of the P3 box.

## 5. RP2350B GPIO map

| GPIO (pin) | Net | Function |
|---|---|---|
| 4 (1) | PC_VBUS_DET | PC USB attached (22k / 33k divider) |
| 12 (11) | MIDI_TX_M | the one MIDI stream (PIO lane, or UART0 TX), via R27 220R to all 16 buffer gates |
| 13 (12) | MIDI_OE_N | 74HCT125 enables (low = outputs on) |
| 20 / 21 (20 / 21) | DBG_TX / DBG_RX | UART1 debug console (J3) |
| 28 / 29 / 30 (36..38) | SPARE3_M / SPARE2_M / SPARE1_M | spare panel inputs (1k + 10k) |
| 31..36 (39, 40, 42..45) | BTN_SOURCE / TAP / TEMPO_UP / TEMPO_DN / STOP / PLAY _M | panel buttons (active low) |
| 37 (46) | LCD_BL_N | PWM10B, Q1 gate (low = backlight on) |
| 38 / 39 (47 / 48) | LCD_SCK_M / LCD_MOSI_M | SPI0 SCK / TX |
| 40 / 41 / 42 (49 / 52 / 53) | LCD_DC_M / LCD_CS_M / LCD_RST_M | LCD control (plain outputs) |
| 45 (56) | MIDI_RX | UART0 RX, DIN MIDI IN |
| 46 (57) | V5_SENSE | ADC6, +5V / 2 |
| every other GPIO | — | not connected (26 spare GPIO) |
| USB_DP / USB_DM | USB_DP / USB_DM | USB-MIDI device |

## 6. Front panel board (`hardware/clock-center-panel.kicad_sch`) and ribbons

- **A passive, bare PCB (S1.2, user 2026-11-29: "no assembly, pure PCB").** It holds J1 (2x5) and J2 (2x8) shrouded
  IDC box headers (on B, toward the main board), the LCD module soldered on its own 8-pin header in J3, SW1..SW6
  Cherry MX2A key switches, J4 spare-input header (optional) and H1..H4 (S1.3 / S5: the S4 LEDs D1..D3 are gone, D21).
  **Every part is DNP and
  hand-soldered by the user; nothing is assembled**, so it is a Gerber-only order. Every resistor, the backlight switch
  and the LCD supply bulk cap (main C45; the S1.1 C1 / C2 SMD caps are gone) are on the main board.
- **Keys (S1.1, user: keyboard switches).** Cherry **MX2A-G1NW** (Brown, tactile, PCB mount with
  5 pins, gold crosspoint contacts, > 100 million presses, bounce typ. < 1 ms per Cherry). They
  are SPST to GND like the tacts, so the main-board pull-up / RC and the firmware debounce stay.
  24 mm key pitch (keyboards use 19.05) to make a wrong key less likely. **P6:** each key sits in a 20 mm well of the
  lid whose floor is a printed MX switch plate (14.0 mm holes, 1.5 mm, top on the 5.0 mm plate line), so the switches
  clip into the lid and nothing inside the box shows through. **P7: one row** at panel Y 59, X 21 / 45 / 69 / 93 / 117 /
  141 = **SOURCE (SW6), STOP (SW2), PLAY (SW1), TEMPO − (SW3), TEMPO + (SW4), TAP (SW5)**: SOURCE sits under the LCD
  (which shows the source), the transport keys next to it, the tempo keys on the right with TAP right-most (D23).
  **Blank DSA 1u keycaps** (18.6 x 18.6 x 6.4 mm): **black** (Adafruit 4997) x 5 and **light grey** (Adafruit 4999) for
  PLAY, the one light key. The legends are printed on the lid under each key, left-aligned to its well edge, lowercase:
  `source`, `□ stop`, `▷ play`, `− tempo`, `+ tempo`, `tap`. Keycaps stand 8.2 mm above the lid; pressed, they stay
  0.7 mm clear of the wells.
  LCSC alternative (user 2026-11-29: Asian options): Shihao CPG151101D06 Brown, plate mount, 50 M cycles
  (§10.1).
- **LCD module (S1.2, the user's pick, D16):** 1.54" 240 x 240 IPS TFT, **ST7789**, 4-wire SPI with CS, from the
  seller's drawing: board **32 x 43.7 mm**, LCM 31.52 x 33.72 mm, active area **27.72 x 27.72 mm** (centred left-right,
  1.45 mm below the LCM top, LCM 5 mm below the board top), **4 x Ø2 holes** 2.5 mm in from the edges (27 x 38.7 mm),
  **8-pin 2.54 mm header** 1.5 mm from the top edge, centred: **GND, VCC, SCL, SDA, RST, DC, CS, BL = J3 pin 1..8**.
  - **It works with this design:** the pin order is J3's; VCC is our +3V3 (the ST7789 runs at 3.3 V, and the
    RP2350's 3.3 V SPI drives it directly); SCL / SDA = SPI0 SCK / MOSI at up to 20 MHz over the ribbon (the ST7789
    takes 62.5 MHz); CS, DC and RST are on their own GPIOs; BL gets the main board's switched, pulled-down +3V3 (§4.6).
    The module has a CS pin, so plain SPI mode 0 works (CS-less 240 x 240 modules need mode 3).
  - **Firmware notes:** 240 x 240 = 115 kB per full 16-bit frame, ~46 ms at 20 MHz, so the BPM and transport fields
    are redrawn as partial windows. The ST7789's RAM is 240 x 320: in the native orientation (header at the top, as
    mounted here) there is no offset; a 180 deg rotation needs the 80-row offset.
  - **Position (P7):** module board at panel (9.86, 3.0)..(41.86, 46.7), active area (12.0, 9.45)..(39.72, 37.17): the
    lid window (active area + 1 mm) starts at X 11.0, the left edge of the first key well, so the LCD and the key row
    share their left edge (D23). J3 pin 1 at (16.97, 4.5), M2 holes at (12.36 / 39.36, 5.5 / 44.2).
  - **Mounting (P5):** portrait, header toward the rear, so the user reads the controller's native orientation. The
    module's header is soldered straight into J3 and the module rests on **4 x M2 x 3 mm round spacers** on M2 x 8 screws
    with nuts under the panel board (board-only Ø2.2 NPTH at the module holes). Stack: module board 3.0..4.6 mm above
    the panel board, glass top ~6.8 mm (LCM + tape assumed 2.2 mm), 1.15 mm under the lid; the header's long pins
    stick out ~4 mm under the panel board (trim them; 9 mm clear of the main board anyway). The lid window is the
    active area + 1 mm. Thickness and holes to measure on the real module (O3).
- **Ribbons:** straight flat cables with IDC sockets crimped the same way (pin 1 to pin 1), keyed
  by the shrouds, at most 30 cm long. SPI runs at 20 MHz or less over the ribbon.
- **Spare inputs:** the three spares give room for a later encoder or footswitch without changing
  the main board.
- **No LEDs (S5 / P7, D21).** The P6 row of three LEDs above the LCD is gone; the LCD shows play state, beat, lock and
  source.
- **Board (P7):** 162 x 69 mm, 2 layers. J2 (2x8) and J1 (2x5) on B at (110, 17) / (136, 17), long axis along X, under
  the logo area and straight over main J5 / J4 (16 mm in front of them in plan); J4 spare header on B at (157.5, 33);
  M3 holes H1..H4 at (4.5 / 157.5, 6 / 59): the top pair beside the LCD module and the logo, the bottom pair left / right
  of the key deck. Placed centred left-right in the box over main (-2, 34).

**J4 / J1 (10-pin, LCD)**

```
 1 +3V3      2 GND
 3 LCD_SCK   4 GND
 5 LCD_MOSI  6 GND
 7 LCD_CS    8 LCD_DC
 9 LCD_RST  10 LCD_BL (switched +3V3 backlight supply)
```

SCK and MOSI each run between ground wires.

**J5 / J2 (16-pin, controls)**

```
 1 +3V3          2 GND
 3 BTN_PLAY      4 BTN_STOP
 5 BTN_TEMPO_DN  6 BTN_TEMPO_UP
 7 BTN_TAP       8 BTN_SOURCE
 9 (NC)         10 (NC)
11 (NC)         12 GND
13 SPARE1       14 SPARE2
15 SPARE3       16 GND
```

- **Buttons** short to GND (active low).
- **Pins 9..11** (S5) are not connected on either board (were the LEDs).
- **LCD module:** the user's 1.54" 240 x 240 ST7789 SPI module (see above); its pin order **GND, VCC, SCL, SDA, RST,
  DC, CS, BL** matches J3.

## 7. Firmware architecture (to be written; Pico SDK via `opt/rp2350-tools`)

### 7.1 Cores

- **Core 1, the clock engine.** It runs entirely from SRAM, with no flash access and no
  multicore lockout.
  - **Tick timing:** a hardware timer alarm fires at each tick time. The tick period comes from a
    64-bit fixed-point phase accumulator (24 PPQN), so rounding never accumulates. **The internal tempo is an
    integer, 20..300 BPM in 1 BPM steps (S5 / P7, D22)**; there is no fractional tempo anywhere in the UI.
  - **Output:** the ISR pushes the next real-time byte into the PIO TX FIFO. One PIO state machine
    shifts 10 bits at 31250 baud onto GPIO0; the buffers copy it to all 16 ports (UART0 TX on GPIO0 is the
    fallback; its start bit may wait up to one bit time, 32 µs).
  - **Queue:** a small real-time queue lets transport bytes and Song Position share the line, and
    F8 has priority.
- **Core 0, everything else:** TinyUSB (class-compliant USB-MIDI 1.0), the UART0 MIDI IN parser,
  the button scan and debounce, the LCD (SPI DMA, partial redraws), settings, and the watchdog. It
  talks to core 1 through lock-free FIFOs (commands in, events and position out).

### 7.2 Sources

| Source | Clock | Transport accepted from |
|---|---|---|
| **INT** | internal tempo (buttons, TAP) | panel |
| **USB** | PLL locked to F8 from the PC | panel, plus the PC if "USB transport" is on |
| **DIN** | PLL locked to F8 on DIN IN | panel, plus DIN if "DIN transport" is on (also MMC Play / Stop) |

- **PLL:** timestamps every incoming F8, filters the period over a window (1 beat by default), and
  corrects phase gently. It locks after a few ticks (the LCD shows ● LOCKED). The outputs follow the source's real
  period; the LCD shows its tempo rounded to the nearest integer (D22), and switching to INT keeps that integer.
- **THRU mode** (setting) re-times each incoming tick directly instead, for minimum latency. Its
  jitter is lower than the source but not crystal-clean.
- **Switching sources keeps the clock running.** Going to INT keeps the tempo that was locked (rounded to an integer).
  Going
  to USB or DIN takes over only once that source is sending clock, so there is never a gap.
- **Mirror to the PC:** the box also sends its output stream to the PC over USB-MIDI, so a DAW can
  follow the box. Open item O7.

### 7.3 Transport rules

- **PLAY:** sends Start (FA) if the position is 0, otherwise Continue (FB). It is aligned to the
  tick grid, and the first F8 follows one tick period later.
- **STOP:** the first press sends Stop (FC). A second press while stopped returns to 1.1.1 and sends
  Song Position 0 (F2 00 00).
- **Clock while stopped:** on by default (many devices follow tempo only with a running clock).
  It is a setting.
- **External Stop vs. dropout:** an external Stop stops the box. An external clock that simply
  disappears triggers the flywheel (§3).

### 7.4 Watchdog and recovery

- **Normal reset:** after any reset, MIDI_OE_N keeps the outputs idle. The firmware restores the
  saved source and tempo and starts in STOP.
- **Watchdog reset:** after a watchdog reset during a run, the box comes back stopped and shows the
  event on the LCD. It never auto-starts.

### 7.5 Panel behaviour

| Button | Action |
|---|---|
| PLAY | Start / Continue (see 7.3) |
| STOP | Stop; again = back to 1.1.1 |
| TEMPO − / + | tap = 1 BPM; hold = auto-repeat at 1 BPM, then 5 BPM per step (S5 / P7: integer tempo, D22) |
| TAP | tap tempo, averaged over the last 4 taps and rounded to an integer (INT source) |
| SOURCE | tap = step INT → USB → DIN (the choice blinks on the LCD); **hold 1 s = apply**; no hold within 3 s = cancel |
| SOURCE + TAP, hold 2 s while stopped | settings menu: ± move, PLAY change, SOURCE exit |

- **TEMPO in external modes:** TEMPO / TAP are ignored in USB / DIN (the LCD says so).
- **Settings:** USB transport on/off, DIN transport on/off, clock while stopped, sync mode
  (PLL / THRU), mirror to USB, LCD brightness.
- **LCD:** large integer BPM (e.g. `120`), transport state, source (pending source boxed), LOCKED /
  LOST, the bar as 16 steps, bar.beat position, and a low-supply warning.
- **No LEDs (S5, D21):** the LCD carries play state, beat and lock.

### 7.6 LCD user interface (P7, `tools/render_ui.py` -> `docs/ui/`)

The screen contract for the firmware: 240 x 240, RGB565, native orientation (header at the top), anti-aliased glyphs
from 4-bit atlases, partial redraws per zone. **P7 (D24, Torso S-4 as the reference):** monochrome (warm white and three
greys on black, no hue), one technical mono for every label (**JetBrains Mono**, SIL OFL 1.1, Medium / SemiBold / Bold)
and one light display face for the tempo (**Inter Display Light**, SIL OFL 1.1). Square corners, 1 px hairlines.

| Zone (y px) | Content |
|---|---|
| 8..32 | **Source**: icon + name in caps: the clock center dial mark (16 ticks, the lid logo) + **INTERNAL**, USB trident + **USB MIDI**, DIN-5 + **DIN MIDI**. A pending choice (SOURCE tapped) is boxed. Right: MASTER (INT), ● LOCKED, ○ SEARCHING, **LOST** (the one inverted chip), SELECT |
| 38 | hairline |
| 46..56 | label line: `TEMPO` left, `BPM` right (dim), or a hint in white: `HOLD SOURCE TO SWITCH`, `HOLDING LAST TEMPO` |
| 62..146 | **Tempo**: three digit slots, **integer only** (20..300), 116 px Inter Display Light, tabular figures, right-aligned; unused leading slots drawn as dim zeros (`098`), so the digits never move |
| 158..168 | **One bar as 16 steps** (sixteenths): played steps grey, the current step white, the four downbeats taller; all dim while stopped |
| 182..228 | **Transport block**, full width: **PLAYING** = solid white block, black ▶ and text (the only solid white element, readable across a room without colour); **PAUSED** (stopped mid-song, PLAY = Continue) = white outline with ‖; **STOPPED** = dim outline, grey ■ and text. Position `bar.beat` (`017.3`) on the right |

- Readable from a distance: the transport block is 25 x 5.3 mm, the tempo digits 9.8 mm tall (cap height 84 px).
- States drawn: `int-playing`, `int-stopped`, `int-paused`, `usb-locked`, `din-lost`, `select-usb` (`docs/ui/ui-states.png`).
- A full 16-bit frame is 115 kB (fits the RP2350 SRAM); the zones are redrawn only when they change.
- This host renders JetBrains Mono from its Nerd Font build (same Latin glyphs, OFL); the firmware atlases are cut from
  upstream JetBrains Mono and Inter.

## 8. Power budget (worst case, estimates from datasheets)

| Load | Rail | mA |
|---|---|---|
| RP2350B (both cores, USB) + flash | +3V3 | ≤ 80 |
| LCD logic + backlight (module dependent) + R28 3.3 mA while lit | +3V3 | ≤ 63 |
| Power LED, opto pull-up, pull-ups (S5: no panel LEDs) | +3V3 | ≤ 7 |
| **+3V3 total** (U1 drops 1.7 V: ≤ 0.26 W) | | **≤ 150** |
| 16 MIDI loops, all low into real receivers (5.3 mA each) | +5V | 85 |
| same with every cable shorted pin 4 to pin 5 (11.4 mA each) | +5V | 182 |
| 74HCT125 x 4, H11L1 | +5V | ≤ 10 |
| **+5V total** (normal / every cable shorted) | | **≈ 250 / 350** |

- **Supply:** any USB-C 5 V supply rated at 500 mA or more. F1 holds 0.75 A.
- **Peaks only:** the loop currents flow only during low bits, so the averages are much lower.

## 9. Mechanics (P7 print-ready concept, 2026-11-29) and open items

Geometry contract: `docs/geometry.json`. Boards: `tools/build_layout.py`. Enclosure and fit checks:
`tools/build_enclosure.py` (FreeCAD) -> `enclosure/concept/` and `research/render/enclosure/report.json`;
renders `tools/render_enclosure.py` (Blender) and board plots `tools/plot_boards.py` -> `docs/renders/`.

- **Box (P2 size kept):** **220 x 156 mm**, 52 mm high at the back and 36 mm at the front (5.9 deg lid). Base tray and
  lid each print in one piece on the P2S (256 mm bed); every side is under the user's 240 mm. **Walls 3 mm** (they carry
  the plug forces), floor and lid 2.5 mm.
- **P7, Torso S-4 as the reference (D24, user: "this looks like a childish design. Not professional"):** a matte black
  slab: **R4** vertical corners (was R8), the lid top edge rounded **1.0 mm** (was 1.5), 0.6 mm seam chamfers, 0.8 mm
  bottom chamfer. **No screws on the top:** the four corner pillars of the base (Ø11) are counterbored from under the
  floor (Ø6.5) and carry **M3 socket-head screws (ISO 4762) up into M3 heat-set inserts in four Ø8 x 7 mm bosses under
  the lid**; each pillar stops 0.2 mm under its boss, so the screw pulls the lid onto the wall tops. The lid slopes, so
  the build picks per corner the longest standard screw that keeps the head recessed and 4.5..6.3 mm of thread in the
  insert: **2 x M3 x 30 at the front** (6.2 mm in the insert, head 0.5 mm recessed) and **2 x M3 x 40 at the rear**
  (4.5 mm, head 3.2 mm recessed). No LED holes. Everything below that P7 did not change is as P6.
- **P6, solid and print-ready (user: "make the case look solid"):** R8 vertical corners; lid top edge rounded 1.5 mm and
  a 0.6 mm chamfer on both sides of the seam (a shadow line instead of a raw joint); 1 mm chamfer round the bottom; a
  3 mm lip under the lid, 0.25 mm inside the walls, locates it; four **corner pillars** (Ø11 on the inner corner arcs)
  with M3 heat-set inserts take **4 x M3 x 10 countersunk** screws through the lid; the six floor bosses (Ø8) and the four
  panel standoffs (Ø8) carry M3 inserts too (Ø4.0 x 6.8 holes, CNC Kitchen / ruthex M3 x 5.7); four Ø13.5 x 1 mm
  recesses for 3M SJ5012 feet (the box stands 2.5 mm up). The lid has one **key deck** under it: six 20 mm wells down
  to a 1.5 mm MX switch plate (14.0 mm holes, top on the 5.0 mm plate line), so the keys clip into the lid and no board
  shows through; the LCD window and the wells have a 0.8 mm chamfer.
- **Printed labels, P7 (D23, D24):** **Inter SemiBold** (SIL OFL 1.1), lowercase, Torso style. Under each key, left-aligned
  to its well edge, 4.0 mm (stems 0.51 mm for a 0.4 mm nozzle): `source`, `□ stop`, `▷ play`, `− tempo`, `+ tempo`, `tap`
  (the stop / play outline icons are drawn with 0.6 / 0.5 mm strokes; Inter's own outline glyphs are 0.41 mm at 4 mm).
  The **logo lockup** right of the LCD window, centred on its height and right-aligned to the last key well (panel X
  57.4..151, Y 12.3..34.3): the **dial mark** (Ø22, 16 radial ticks = the 16 outputs, the one at twelve longer = the
  downbeat, one hand, a hub; the screen uses the same mark for INTERNAL), the wordmark **clock center** (9.0 mm) and
  **midi clock · 16 out** (4.0 mm) under it. Walls: lowercase 4.0 mm, debossed 0.6 mm with an optional fill part: `out 5`..
  `out 16` above the flanges (left / front / right), `out 1`..`out 4` under the rear-row flanges, `midi in` beside the IN
  socket, `usb` / `power` under the two USB-C, and a brand line (`clock center` / `big modular`) at the free end of the
  rear wall. Colours: matte black (charcoal) PLA case, light grey PLA labels. Print set `enclosure/print/`, not
  test-printed. The P6 paragraph below is history.
- **Printed labels (P6, user: "print cap labels on the bottom and top on the plate"):** Inter Bold 4.0 mm (strokes
  ~0.57 mm for a 0.4 mm nozzle), symbols 5.0 mm. Lid: TAP and − TEMPO + above the top row, SOURCE, ■ STOP and ▶ PLAY
  below the bottom row, PLAY / BEAT / LOCK under the LEDs, the clock logo + CLOCK CENTER above them; a 0.6 mm flush
  two-colour inlay (the lid prints top face down, so only the first three layers change colour). Walls: socket numbers
  (5 mm) above the flanges (left / front / right), under them on the rear row, IN beside the IN socket, 5V / PC under
  the USB-C; debossed 0.6 mm, with an optional colour-fill part. Print set: `enclosure/print/` (`lid-2color.3mf`,
  `lid.stl`, `base-2color.3mf`, `base.stl`, README); not test-printed.
- **DIN-512H panel mount (D11, D13):** the 28 x 19 x 1.5 mm flange sits on the **outer** wall face, so a plug seats
  fully; the Ø15.2 body passes through a **Ø16.0 round hole** (0.4 mm all round); two **M3 x 8 pan-head screws** through
  the flange holes (22.2 mm apart) and the wall into **M3 nuts** on the inner face. Plug forces go flange → wall; the
  solder joints only carry the light ribbon. The P3 U-slots and lid teeth are gone, so the walls are solid around each
  socket and the lid is a plain lid again.
- **Fitting and replacing a socket:** the made-up harness's IDC plug (modelled 12.8 x 6.6 mm, diagonal 14.4 mm) passes
  through the Ø16 hole, so a socket goes in from outside with its harness already soldered: thread the plug in, plug it
  onto its header (lid off), push the socket into the hole, two screws. To replace one: lid off, unplug, two screws, pull
  the socket and harness out through the hole; no soldering inside the box.
- **Socket rows, 30 mm pitch (2 mm between flanges, about 9 mm between plug bodies), numbers counter-clockwise seen
  from above and rising left to right seen from outside (unchanged from P3):**
  - **Rear**, bore 36 mm above the desk: OUT 1-4 (x 140 / 110 / 80 / 50) and **IN** (x 170); the two USB-C (5V, PC) sit
    below IN / OUT 1 at 21 mm.
  - **Left** OUT 5-8, **front** OUT 9-12, **right** OUT 13-16, bore 17 mm above the desk, each row centred on its wall.
- **Main board, P4:** P3 outline (158 x 121.5 mm, 4 layers, every part on F; 28 mm in from the left / front / right
  walls, 0.25 mm from the rear wall). The 17 2x3 headers sit along the edge facing their wall, long axis along it, so
  every ribbon leaves the plug toward its socket:
  - rear row Y 28 (OUT 4 / 3 / 2 / 1 at X 21 / 49 / 79 / 102, left of the USB board), **J10 IN** at (136, 37) just in
    front of the USB board with the opto group behind it;
  - left column X 7 and right column X 152 at Y 34 / 60 / 86 / 110 (right: OUT 16 at Y 40, clear of the USB board);
  - front row Y 115 at X 34 / 64 / 94 / 124 (under their sockets).
  - J3 (debug) moved to (38, 46); H3 / H4 moved in to X 16 / 142 so OUT 8 / 13 sit near their sockets.
  - Courtyards: right column 1.005 mm from the edge (the closest), front row 1.505, left 2.005; native DRC checks the
    courtyard overlaps (0).
- **USB board:** unchanged (40 x 30 mm, Preci-Dip links over main J6 / J7, standoffs over H7 / H8, asserted pin for pin).
- **Panel board, P7 (D23):** **162 x 69 mm**, one row of six keys at Y 59, the LCD module above the first key (window
  left edge = key-well edge), J2 / J1 on B under the logo area over main J5 / J4, M3 holes at the four corners of the
  key / LCD block (§6); placed centred left-right over main (-2, 34), its visual cluster (LCD window to the key labels)
  centred front-to-back on the lid (box y ~45..110). Main board placement unchanged. The P5 / P6 text below is history.
- **Panel board (P6):** outline, keys and headers unchanged (P6: the LEDs in a row above the LCD, §6), centred left-right, 45 mm from the front face. **P5:** the
  LCD area is the user's 1.54" module (§6): board at panel (37, 18)..(69, 61.7), active area (39.14, 24.45)..(66.86,
  52.17) (its centre where the P4 window was), J3 a row at Y 19.5 with pin 1 (GND) at X 44.11 (the generator asserts
  all eight pads), four Ø2.2 NPTH at (39.5 / 66.5, 20.5 / 59.2) for the M2 spacers. The lid window shrinks to
  29.7 x 29.7 mm.
- **Fit checks P7 (`report.json`): PASS.** No shared volume between any of the assemblies, the lid and the base, the
  four bottom screws and any part; panel to main **2.5 mm** (H3 screw head over the OUT 7 header plug; P6 1.48 mm),
  harness ribbons to other parts 1.87 mm, to the lid 5.28 mm; sockets to the panel 12.0 mm, to the main / USB parts 4.81
  mm, to the lid / lip 2.39 mm; LCD glass 1.15 mm under the lid, its M2 heads 1.3 mm, its trimmed pins and nuts 4.06 mm
  above the main-board parts; lid bosses 11.5 mm from any part; keycaps 8.2 mm above the lid, 0.7 mm clear of the
  wells when pressed; base and lid one valid solid each, 76 lid and 110 wall glyph solids, none touching. The P6 values
  below are history.
- **Fit checks (FreeCAD, `report.json`): PASS (P6 values below where they changed: panel to main 1.48 mm, harness
  ribbons to other parts 1.27 mm, sockets to the lid / lip 2.39 mm, LCD glass
  1.15 mm under the lid, keycaps 0.7 mm clear of the wells when pressed, MX switches in the plate 0 overlap, base and
  lid one valid solid each, no two label glyphs touch).** No shared volume between the panel, the main + USB assembly, the 17
  sockets (with screws and nuts), the 17 harness ribbons and the base / lid; harness ribbons to any other part >= 1.27 mm
  and to the lid >= 3.8 mm, to each other no overlap; sockets to the main / USB parts >= 4.81 mm, to the panel >= 9.7 mm,
  corner sockets 2.0 mm apart, to the lid >= 2.4 mm; panel to main >= 1.48 mm; LCD glass 1.15 mm under the lid, its M2
  screw heads 2.0 mm, its trimmed-length header pins and M2 nuts 9.04 mm above the main-board parts; keycaps 8.2 mm above
  the lid (P6 DSA caps); Preci-Dip pins 3.3 mm engaged. The ribbons are modelled as flat strips
  (S-bend from the plug top to 20 mm behind the socket face, four wires to the lugs). Stand-ins from datasheet sizes,
  not measured parts.
- **Board rules:** no hole under 0.3 mm (`min_through_hole_diameter` 0.3) and 1 mm copper-to-edge clearance on all three
  `.kicad_pro`; every courtyard >= 1 mm from its edge except the USB board's two USB-C (unchanged edge connectors, accepted
  by the user, D17).

| # | Open item |
|---|---|
| O1 | ~~Confirm the P4 concept and accept the USB board's edge-connector courtyard exception~~ closed 2026-11-29: the user went on with the wired sockets and 2x3 headers and said "keep the USB as is" (D13, D17) |
| O2 | DIN-512H: check the 15.2 mm body against the Ø16 hole, the terminal / tab eyelets (size not dimensioned by HOOYA) and the lug spacing for 28 AWG + heat shrink on a real socket before printing the base; LCSC stock 237 free on 2026-11-29 for 17 per box |
| O3 | LCD picked (D16, the user's 1.54" ST7789; pin order = J3). Still to check on the real module: its thickness (LCM + tape assumed 2.2 mm), the hole and header positions against the seller's drawing, and whether BL is an enable input or the LED supply (R28 covers both) |
| O4 | ~~Keycaps and LED colours~~ closed 2026-11-29 (P7): blank DSA caps, black x 5 + light grey PLAY (Adafruit 4997 / 4999); no LEDs (D21); switch feel (MX2A Brown) still to try |
| O5 | ~~Extended part consolidation~~ done in S4: main board 5 Extended types (RP2350B, ABM8-272-T3 as the RP2350 reference, L1, H11L1SM, 74HCT125D: no Basic / Preferred equivalent in stock) + USB board 4 (USB-C, PTC, TVS, USBLC6) |
| O6 | L1 has no polarity mark (as modules/16bit): check the core regulator at bring-up |
| O7 | Firmware: confirm "mirror the clock to the PC over USB" (proposed on) and the settings list; PIO lane vs UART0 TX on GPIO0 |
| O8 | Shared `doctor` stops on stock 3D models this host lacks (QFN-80, Cherry MX, S4: TS-1088); resolve before routing (vendored models), not by stripping |
| O9 | Preci-Dip parts are DNP and user-sourced (D14). If the 350-10-105-00-006101 header is hard to get, the 4.0 mm 350-10-105-00-001101 needs 8.2 mm, i.e. a 0.2 mm washer on each M3 x 8 standoff |
| O10 | ~~Lid fixing~~ closed 2026-11-29 (P7): no top screws; 2 x M3 x 30 + 2 x M3 x 40 socket head from under the floor into inserts in lid bosses (P6 had 4 x M3 x 10 countersunk through the lid); main board screwed down from the top into floor inserts (lid off) |
| O11 | ~~2x3 header source~~ closed 2026-11-29: the user hand-solders the 17 2x3 box headers with their own parts; they are DNP (D14). Any keyed 2.54 mm 2x3 box header fits the KiCad IDC-Header_2x03 land |
| O12 | Key (pin 1) side of each header and the harness ribbon fold to set at routing, so every ribbon leaves its plug toward its wall without a twist |
| O13 | Test print (P7): switch-plate clip fit (14.0 mm holes), well clearance of the DSA caps, the insert holes (lid bosses, floor bosses, panel bosses) and the screw counterbores, the two-colour inlay of the lowercase 4 mm labels and the logo; Preci-Dip 350 header source (strip to cut, `docs/buy-list.md` B4) |

## 10. Sourcing (live checks 2026-11-28 and 2026-11-29)

- **Evidence:** `research/catalog/lookups.json` (ignored), using the shared
  `opt/kicad-tools/jlcpcb/catalog.py`.
- **Assembled parts:** every code has free stock (`canPresaleNumber`) far above the need and
  `minPurchaseNum` 1, so there is no pre-order part. Main board (2026-11-28): lowest free stocks H11L1SM C899473
  (1,733), Y1 C20625731 (4,880), L1 C5832345 (6,290), RP2350B C42415655 (7,354). USB board (re-checked
  2026-11-29): USB-C C165948 (374,531), nSMD075 C70078 (9,775), SMAJ5.0A C83329 (39,794), USBLC6-2SC6 C7519
  (41,847), 5.1k C23186, 10u C15850, 100n C14663, 10n C15195 (all Basic).
- **S2 codes (live-checked 2026-11-29):** R27 33R C25105 (Basic, 2,863,609 free), 220R C22962 (Basic) and 100n C14663
  (Basic, 24,435,779 free), all `minPurchaseNum` 1; HOOYA DIN-512H C20611698 (Extended, hand-soldered, 237 free, $0.46
  at 1 / $0.36 at 10+ / $0.32 at 30+).
- **S3 re-check (2026-11-29):** 220R C22962 free 2,117,235, `minPurchaseNum` 1 (32 per board, Basic); DIN-512H
  C20611698 free 237, `minPurchaseNum` 1 (17 per box, hand-soldered, not assembled).
- **S3.1 codes (live-checked 2026-11-29):** R28 1k C21190 (Basic, 28,948,775 free) and C45 10u C15850 (Basic, 7,180,523
  free), both `minPurchaseNum` 1 and already rows of the main-board BOM (no new row).
- **Main board totals (S3.1):** 163 refs, 121 nets. **133 SMD placements in 32 BOM rows are assembled** (the 32 x 220R
  share the C22962 row; R28 / C45 join the 1k / 10u rows). **DNP, hand-soldered with the user's own parts (D14):** 22
  connectors: 17 x 2x3 box header J10..J26, J4 2x5, J5 2x8, the two Preci-Dip sockets J6 / J7 and the debug header J3;
  8 mounting holes.
- **Off-board (S3):** 17 x DIN-512H with 17 harnesses (6-way ribbon + 2x3 IDC socket), 34 x M3 x 8 + nut; no PCB.
- **USB board totals (S1.3):** 16 refs. 12 SMD parts assembled on F (2 x USB-C, 4 x 5.1k, PTC, TVS, 10u, 100n, 10n,
  USBLC6); the two Preci-Dip headers J3 / J4 are **DNP**, hand-soldered on B by the user; 2 standoff holes.
- **Panel board totals (S1.3 / S5):** 14 refs, **nothing assembled: a bare PCB order** (D15). Every part is DNP and
  hand-soldered by the user: 6 keys, J1 / J2 IDC headers, J3 (the LCD module's own header), J4 spare header;
  4 M3 holes + 4 board-only M2 holes for the LCD spacers (S1.2 had 3 LEDs, D21).
- **Main board totals (S5):** 160 refs, 115 nets; **130 SMD placements in 29 LCSC codes** (S3.1: 133 / 30; S5 drops
  R48..R50 470R C23179 and with them that row). No new code, so nothing to re-check for S5.
- **How DNP is carried:** native KiCad `dnp` on the symbol (still listed in the KiCad BOM, out of the position files),
  synced to the footprints (`dnp`, `exclude_from_pos_files`); the shared JLCPCB exporter leaves DNP parts out of both
  CSVs and lists them with the reason "Do not populate".

### 10.1 Hand-soldered parts: DigiKey picks and LCSC alternatives

DigiKey stock and prices were not read (pages not machine-readable here) except where noted; LCSC values
are the live JLCPCB catalog of 2026-11-29 (unit price at 1 pc, free stock).

**DIN-5 socket (17 per box): HOOYA DIN-512H** (user 2026-11-29, D11; wired since S3, D13): panel mount, iron Ni-plated
shell, phosphor-bronze springs, 5,000-cycle life test, 10-50 N insertion force, 100 V / 2 A, terminals and shell tab with
solder eyelets; LCSC C20611698. No board uses its footprint any more (`DIN-5_180deg_HOOYA_DIN-512H_PanelMount` stays in
`CLOCK.pretty` as the record of its terminal positions).
The P2 PCB-socket candidates below are kept for the record:

| Part | Source | Price, stock | Life rating | Fits the P2 footprint |
|---|---|---|---|---|
| **Lumberg 0105 05** | DigiKey | — | 5,000 cycles, shielding contact | yes (drawn for it) |
| Switchcraft 57PC5F / Same Sky SDS-50J | DigiKey | — | 57PC5F —, SDS-50J 1,000 | yes (peg holes included) |
| **HOOYA DIN-504B-M5** | LCSC C20611696 | $0.33, 548 | not stated | **yes**: pins 12.3 / 14.8 mm and shell legs +-2.5 at 2.5 mm behind the face, 1.5 mm holes (Lumberg 12.4 / 14.9) |
| **Minlenda MLD-DS-5-01-08** | LCSC C53056238 | $0.23, 135 | **>= 5,000 cycles**, 10-60 N | no: shell legs at +-5 and pins 4 / 5 0.4 mm further forward; needs two more holes and slotted 4 / 5 |
| HOOYA DIN-504D-M5 (shield plate) | LCSC C2939347 | $0.35, 166 | not stated | no (pin rows swapped) |
| Legion DIN-504 | LCSC C23689428 | $0.34, 4,112 | not stated | no (own footprint in `CLOCK.pretty`) |

- All four LCSC sockets are plastic PBT bodies with tinned brass contacts (drawings on LCSC); only Minlenda
  states a life rating. (P2: Lumberg was the long-life pick, HOOYA DIN-504B-M5 the drop-in budget option.)
- S3 wires the panel-mount DIN-512H on harnesses; the HOOYA DIN-513H (M18 nut, 5,000 cycles, $0.80) is the nut-mount
  alternative (one round hole, no screws).

**Key switch (6 per box):**

| Part | Source | Price, stock | Notes |
|---|---|---|---|
| **Cherry MX2A-G1NW** (Brown) | DigiKey | — | PCB mount (5 pins), gold crosspoint, > 100 M presses (user pick) |
| Shihao CPG151101D06 Brown, 45 gf | LCSC C49234237 (brand "HanElectricity") | $0.11, 4,545 | 50 M cycles, bounce <= 5 ms, nickel-plated contacts, plate mount (3 pins, no plastic pegs) |
| same, D01 Black 60 gf linear / D05 Red 45 gf linear / D13 Blue 50 gf clicky | LCSC C49234238 / C49234236 / C49234235 | $0.11, 1,110-7,126 | same series |

- The LCSC switches drop into the same Cherry MX footprint; without the two plastic pegs they are held by their
  solder joints only, so a 1.5 mm printed switch plate under the lid is worth adding if they are used.
- **Chinese switches with a life close to the MX2A's 100 M (suggestion only, D12; not on LCSC: the JLCPCB / LCSC
  catalog lists Kailh switches with 0 stock on 2026-11-29):** all MX-stem, 5-pin PCB mount, so they fit the same
  footprint and keycaps.
  - **Kailh BOX V2 Brown** (tactile): rated 80 M, double dust-proof BOX stem (dust is the usual killer of desk and
    stage switches). Sold by Kailh's own stores and keyboard shops.
  - **TTC Gold Brown V3** (tactile): 80 M for the Brown V3 (TTC's other Gold switches 100 M), gold contacts.
  - **Gateron G Pro 3.0** (Brown / Blue): 50 M by some sellers, 80 M by others; the weakest claim of the three.
  - Vendor life ratings are not comparable test to test; the Cherry MX2A stays the pick.

**Other hand-fitted parts:**

| Part | MPN | Source |
|---|---|---|
| 2 x 1x5 machined socket (main J6 / J7) | Preci-Dip **310-87-105-41-001101** (4.2 mm, gold clips) | DigiKey 1212-1094-ND, $0.64, 5,240 in stock (2026-11-29) |
| 2 x 1x5 machined pin header (USB board J3 / J4) | Preci-Dip **350-10-105-00-006101** (3.5 mm insulator) | DigiKey / Mouser / Arrow (stock not read, O9) |
| 2 x M3 x 8 hex standoff, female-female | e.g. Shuntian M3*8 brass | LCSC C551328, $0.04, 2,016 |
| 34 x M3 x 8 pan-head screw + 34 x M3 nut | DIN-512H flanges to the walls (2 per socket) | any |
| 17 x 2x3 shrouded box header (main J10..J26) | user-sourced (DNP, D14), e.g. Würth WR-BHD **61200621621** | any keyed 2.54 mm 2x3 box header fits the KiCad IDC-Header_2x03 land |
| 17 x 2x3 IDC socket (harness plug) | ZHOURI **FC-2.54-6P** (with strain-relief cover) | LCSC C5258890, $0.077, 622 free, `minPurchaseNum` 1 (2026-11-29) |
| ~1.1 m 6-way 1.27 mm flat ribbon (17 x 60 mm + waste), 28 AWG | or peeled from 10-way | any |
| ~70 x 1.5-2 mm heat shrink (4 joints per socket) | over each lug joint | any |
| 6 x 1u keycap | blank DSA: **Adafruit 4997** black x 5, **4999** light grey x 1 (PLAY) (P7) | Adafruit / DigiKey |
| 1 x LCD module | the user's 1.54" 240 x 240 IPS ST7789 SPI module (D16) | AliExpress |
| 4 x M2 x 3 mm round spacer + 4 x M2 x 8 screw + 4 x M2 nut | LCD module on the panel board | any (nylon spacers) |
| Shrouded IDC 2x5 (x 2: main J4, panel J1) + 2x8 (x 2: main J5, panel J2), IDC sockets, ribbon | any 2.54 mm | any |

- **Recheck** every code at the JLCPCB export and again right before ordering (root `AGENTS.md`).

### 10.2 S4 final sourcing and the buy list (2026-11-29)

- **S4 swaps (O5):** R9 / R10 27R 0402 C25100 (Extended) -> 0603 **C25190** 0603WAF270JT5E (Preferred Extended, 582,952
  free); SW1 / SW2 K2-1808SN C92589 (Extended) -> **C720477** XUNPU TS-1088-AR02016 (Basic, 596,510 free), KiCad stock
  footprint `SW_SPST_TS-1088-xR020`.
- **Live check of every assembled code (36, main + USB board, 11:08-11:10 UTC):** all `minPurchaseNum` 1, none
  pre-order; lowest free stock H11L1SM 1,736, L1 6,291, RP2350B 7,177, nSMD075 9,775, ABM8-272-T3 13,539.
- **Main board:** 133 placements, 30 LCSC codes, Extended types 5 (RP2350B, ABM8-272-T3, FTC201610S3R3MBCA, H11L1SM,
  74HCT125D); USB board 12 placements, 8 codes, Extended 4.
- **Hand-fitted parts:** every one has MPN / Manufacturer / Alt fields in the schematics (DNP, in the KiCad BOM) and a
  row in **`docs/buy-list.md`** with the pick, DigiKey / LCSC numbers, stock read on 2026-11-29 and alternatives that
  fit the same footprint (dimension evidence from the data sheets). Changes from §10.1: 2x3 / 2x5 / 2x8 box headers
  BOOMELE C11214 / C5665 / C3406 on LCSC (in stock; an earlier keyword search missed them) or Würth 6120xx21621; 6-way
  IDC socket BOOMELE C33344 (with strain relief; 12.32 x 6.90 mm, through the Ø16 hole); LEDs Kingbright WP710A10L*D;
  blank DSA keycaps; the Preci-Dip 350 header is not stocked, a 64-way strip cut to length is the same part; M3 heat-set
  inserts, lid screws and 3M SJ5012 feet for the P6 case.

## 11. Verification so far

- **S5 / P7 (2026-11-29):** `build_schematic.py` asserts the netlists, no-connects and DNP sets (main 115 nets / 160
  parts, panel 17 / 14; USB board unchanged 11 / 16); native ERC 0 errors / 0 warnings on all three, no ignored checks
  (`research/erc/*-s5.json`); P7 boards DRC main 0 / panel 0 / USB 4 (stock USB-C silk, D17), **parity 0 on all three**
  (`research/drc/*-p7.json`), unconnected 364 / 31 / 47 (unrouted); panel courtyards >= 1.005 mm from the edge;
  enclosure fit PASS with the P7 checks (base / lid, bottom screws, lid bosses, logo clear of the LCD window); UI states,
  board plots, product and technical renders regenerated.

- **Generator:** `python3 -B tools/build_schematic.py` asserts that each exported native netlist
  equals its circuit table: net names, pins, no-connects and (S3.1) the DNP set. Main board 121 nets / 163 parts,
  panel board 20 / 17, USB board 11 / 16.
- **Native ERC:** `kicad-cli sch erc --severity-all` reports **0 errors and 0 warnings on all three boards**.
  Every ERC check is on; `tools/build_project.py` turns back on the four checks the template ignored. Reports
  are in `research/erc/`.
- **P5 boards (2026-11-29):** `tools/build_layout.py` places from `docs/geometry.json` and the native netlists, asserts
  the USB board headers / holes over main J6 / J7 / H7 / H8 (pin positions and nets), that every socket's header is
  placed and (P5) the eight J3 pads on the LCD module's header row; DNP symbols get DNP + exclude-from-position-files
  footprints (main 22, USB 2, panel 13; every other main / USB part is a plain SMD footprint). Native DRC with parity
  (`research/drc/*-p5.json`, run with absolute paths): main 0, panel 0, USB board 4 (`silk_edge_clearance`: the stock
  USB-C silk at the rear edge); **parity 0 on all three**; unconnected 374 / 37 / 47 (unrouted, expected).
- **Enclosure fit:** `research/render/enclosure/report.json` PASS (§9).
- **S4 / P6 (2026-11-29):** `build_schematic.py` asserts the three netlists and DNP sets (main 121 nets / 163 parts,
  panel 20 / 17, USB 11 / 16); all 81 RP2350B pins checked by pin name against the symbol; native ERC 0 errors / 0
  warnings on all three (`research/erc/*-s4.json`); P6 boards DRC main 0 / panel 0 / USB 4 (stock USB-C silk), parity 0
  on all three (`research/drc/*-p6.json`); enclosure fit PASS with the P6 checks; UI states and product renders
  regenerated.
- **Shared tools:** profiles `tools/kicad-project.json` (main), `tools/kicad-project-panel.json`,
  `tools/kicad-project-usb.json`; `doctor` stops on two stock 3D models missing on this host (O8).
- **Not done:** routing, final placement of the SMD parts, a physical fit (no DIN-512H in hand), a prototype, and
  firmware.
