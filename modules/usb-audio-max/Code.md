# USB-AUDIO-MAX contract (carrier S3 / R2, 12HP, clock link; MCU board S2 / R1)

| | |
|---|---|
| KiCad projects | `hardware/usb-audio-max.kicad_{pro,sch,pcb}` (carrier), `hardware/usb-audio-max-mcu.kicad_{pro,sch,pcb}` (MCU board); one shared `USBAUDIOMAX` symbol/footprint library; 3D models vendored in `hardware/_kicad_models/` |
| Panel | `panels/front-pcb/usb-audio-max-panel.kicad_{pro,pcb}` (12HP FR4, NPTH only; 10HP until S3) |
| Generators, profiles | `tools/` (`build_schematic.py`, `circuit_carrier.py`, `circuit_mcu.py`, `build_project.py`, `build_layout.py`, `import_footprints.py`, `check_edges.py`, `fit_density.py`, `render_fit.py`, `sexp.py`, `kicad-project.json`, `kicad-project-mcu.json`) |
| Placement / stack contract | `docs/geometry.json` |
| Circuit intent and decisions | `docs/research.md` |
| Evidence | `docs/erc/` (native ERC JSON), `docs/fit/` (native DRC JSON, renders), `docs/*-schematic.pdf`, `docs/schematic-symbols.json`, `hardware/USBAUDIOMAX.pretty/PROVENANCE.json`; power simulations summarised in `docs/research.md` 2a / D11 (decks in the ignored `research/buck/sim/`) |

## Fixed by the brief (user, 2026-11-05)

- PCM3168A, 6 in / 8 out, up to 96 kHz, DC coupled, no level controls (no pots).
- Same style as modules/usb-audio: CH32V307RCT6 + USB-C on a second PCB soldered to the carrier
  with 2.54 mm strips; JLC assembles the SMD; jacks and strips are hand-soldered.
- Panel (user, 2026-11-06): USB-C at the top; IN 1-6 in two rows of three, OUT 1-8 in three rows of
  three below (ninth spot empty); 10HP because 8HP does not fit without schematic changes
  (`docs/research.md` section 5). No schematic changes for space.

## Design rules

- Carrier: all SMD on B; MCU board: all SMD on F (each board single-sided assembly). Both 4 layers.
- J2/J3 (carrier) and J102/J103 (MCU board) share XY and pin nets: change them together. The strips
  are in the carrier BOM; J102/J103 are copper only (excluded from BOM/CPL).
- Stack (`docs/geometry.json` `stack_Z_mm`, as modules/usb-audio): header plastic 2.5 mm, MCU board
  1.6 mm, USB-C 8.8 mm, panel rear at 10 mm; the USB-C mouth must stay at or in front of the panel
  front minus 0.3 mm. Jacks stay outside the MCU board outline.
- Interface nets (same names on both schematics): `+3V3`, `GND`, `SWDIO`, `SWCLK`, `NRST`, `BOOT0`,
  `I2C_SCL`, `I2C_SDA`, `CODEC_RST`, `I2S_SCLK`, `I2S_LRCK`, `I2S_ADC1`, `I2S_ADC2`, `I2S_DAC1`,
  `I2S_DAC2`. Carrier J2/J3 = MCU board J102/J103: change them together.
- Firmware-visible pins (CH32V307): PB6/PB7 USBHS, PB13/PB12/PB15 I2S2 RX (DOUT1), PB3/PA15/PB5
  I2S3 TX (DIN1), PA5/PA4/PA7/PA6 SPI1 SCK/NSS/MOSI/MISO (DOUT2/DIN2), PB10/PB11 I2C2 (codec 0x44),
  PB14 codec RST, PA9 VBUS sense. Log any change in `docs/research.md`.
- Codec: ADC = TDM clock master, DAC slave on the tied BCK/LRCK; SCKI 24.576 MHz. Firmware must set
  SEAD (single-ended), BYP (HPF off) and REVAD (inverting drivers) for the analog chain to be right.
- Clock link (S3, user 2026-11-19: same sockets, pinout and ribbon as modules/multi-mix, 48 kHz only):
  CLK OUT J6 (left edge) / CLK IN J7 (right edge), 2x5 pin headers on B, pin 1 at the top. Keep the
  circuit, references and pinout equal to modules/multi-mix (`docs/research.md` section 8); the one
  difference is the link detect: codec ADR0 = +3V3_C, ADR1 = buffered LINK_N, so the I2C address is
  0x47 (CLK IN open, clock master), 0x45 (linked, clock slave) or 0x44 (S2 carrier). Firmware must
  never make the ADC a master on 0x45. Silk "CLK OUT - NOT POWER" / "CLK IN - NOT POWER" and the pin 1 markers (triangle + "1") stay.
- 12HP since S3: the KiCad origin moved 5.05 mm left instead of the copper (`docs/geometry.json`
  `kicad_origin_note`); jacks, USB-C, standoffs and the MCU board are centred on the 60.6 mm panel.
  The four link lines cross the board in the B band Y37.5..38.7 between the codec and the IN jack row:
  it is full (4 lanes at 0.4 mm pitch between the ADC_IN5 and ADC_IN1 bridges).
- Two M3x10 F-F hex standoffs MS1/MS2 (carrier F to panel rear = 10 mm) at the top corners beside the USB-C
  (10HP frame X5.0 / X45.5, 12HP frame X10.05 / X50.55, Y13.75) hold the carrier against USB-C plug forces; carrier and panel holes coaxial (`mount_standoffs`), M3x6 screws.
  Keep F copper out of R3.3 and B copper / SMD out of R3.5 around them (B courtyard R3.4).
- Courtyards >= 1.0 mm from `Edge.Cuts`, SMD pads >= 2.0 mm from jack pads, manual
  divide-and-conquer routing, no vias in SMD pads (the codec footprint's own PowerPAD thermal vias
  are the allowed exception) (root `AGENTS.md`).

## Sources and generators

- `tools/build_schematic.py` + the two circuit tables own both schematics, `USBAUDIOMAX.kicad_sym`
  and `sym-lib-table` (modules/usb-audio's engine, plus drawn symbols, property edits and per-unit
  mirroring). The build asserts nothing dangles and that each native netlist equals its circuit table.
- `tools/import_footprints.py` builds `USBAUDIOMAX.pretty` (stock KiCad, Bread Modular jack/K2,
  the HRO USB-C land from modules/usb-audio) and `fp-lib-table`.
- `tools/build_project.py` writes both `.kicad_pro` (modules/32bit settings, 1.0 mm copper-to-edge,
  Power class = rails + power-path nets) and the panel `.kicad_pro`.
- `tools/build_layout.py` places from `docs/geometry.json`, parks the rest and takes nets/values/fields
  from the native netlists (auto net names with a `/` get KiCad's `{slash}` escape). Once SMD
  placement starts by hand, the boards own placement: do not rerun it.
- `tools/check_edges.py` (courtyard to edge >= 1 mm, SMD to jack pads >= 2 mm), `tools/fit_density.py`
  (section 5 fit study), `tools/render_fit.py` (`docs/fit/*.png`).

## Verification (S2, 2026-11-05)

- Native ERC `--severity-all`: 0 (carrier), 0 (MCU board); netlists equal the circuit tables.
- Live JLCPCB lookups of every LCSC code (49, `docs/research.md` section 6).
- ngspice: +3V3 buck ripple and USB load bursts against +12V_F, +5VA, the outputs and the ADC inputs;
  +5VA regulator loop, output impedance, PSRR and current limit (`docs/research.md` 2a, D11). Models,
  not measurements.
- Not done (at S2): panel, placement, routing, DRC, JLCPCB export, firmware, bench.

## Verification (S1 placement, 2026-11-06)

- Schematics unchanged; native ERC `--severity-all` still 0 on both.
- Native DRC `--severity-all --schematic-parity --refill-zones`: 0 violations, parity 0 on both
  boards; unconnected 432 (carrier) / 88 (MCU board): nothing routed. Panel DRC 0.
- Shared `kicad_tools.py check`, both profiles: ERC 0, DRC 0 violations, parity 0, only the unrouted
  items. Its XML ref/pin/net comparison lists only the cosmetic `{slash}` escape on
  `Net-(U9-Trim/NR)` (C17.1, U9.5) and `Net-(U3B-MDO/ADR1/MD1)` (R15.1, U3.44), as modules/usb-power-45w;
  MCU board equal.
- `tools/check_edges.py`: courtyards >= 1.28 mm (carrier) / 1.06 mm (MCU board) from the edges;
  closest SMD pad to a jack pad 5.14 mm (SW2 to J11).
- Panel: 50.5 x 128.5 x 1.6 mm, rail holes X12.58 / X43.06 (2HP case grid phase as
  `mechanical/case/tools/build_case.py` asserts).
- Not done: SMD placement, routing, JLCPCB export / assembly audit, firmware, bench.

## Verification (fab-review fixes + export, 2026-11-08)

- Review `research/fab-review-2026-11-08/REVIEW.md` (F1-F3); fixes and raw reports in `research/fab-fix/`.
- Shared `kicad_tools.py check`, both profiles: ERC 0, DRC 0 including warnings (no
  `lib_footprint_mismatch` on the edited U3), unconnected 0, native parity 0. Carrier exits 1 only for
  the known `{slash}` escape on 4 pins (C17.1, U9.5, R15.1, U3.44); MCU board passes.
- Native DRC on the **saved** fills (`kicad-cli pcb drc --schematic-parity --severity-all`, no
  refill): 0 / 0 / 0 on both boards (MCU was 48 errors before the refill + save). Panel DRC 0.
- `research/fab-fix/verify.py`: no vias in SMD pads or their mask openings, no In1/In2 tracks, no
  zero-length segments; carrier In1 GND one main piece + the same 8 small pad pieces as before, In2
  islands one piece each; MCU planes one piece each. Q1 tab-connected `/V5_IN` fill 164.7 mm2 (F 131.4 +
  B 33.3, one piece each) with 10 vias beside the tab. U3: mask 7.4 x 7.4, 25 x 1.15 mm paste
  (26.0 mm2), >= 0.094 mm from every thermal-hole annulus, 36 holes solid.
- `tools/check_edges.py`: courtyards >= 1.0 mm (carrier) / 1.03 mm (MCU) from the edges; closest SMD
  pad to a jack pad 2.03 mm (R8-J28).
- JLCPCB export + strict-live audit: `jlcpcb/README.md`.
- Not done: Q1 / U3 temperature and +5VA loop on the bench, 96 kHz SPI1 path.

## Verification (S3 / R2 clock link, 2026-11-20)

- Carrier schematic S3 regenerated from `tools/circuit_carrier.py`; native ERC `--severity-all` 0
  (`docs/erc/carrier-erc.json`), netlist equal to the circuit table: 220 parts, 144 nets. `REF_NR` and
  `CODEC_ADR1` are named nets now, so the old `{slash}` escape difference is gone.
- Manual routing, batches `research/clk/b01..b16` (notes `research/clk/NOTES.md`). Native DRC
  `--severity-all --schematic-parity`, refilled and on the saved fills: 0 violations, 0 unconnected,
  parity 0, no exclusions. Shared `kicad_tools.py check`, both profiles: no findings, source manifests
  equal.
- `research/clk/check_all.py` + `tools/check_edges.py`: 253 vias, none in an SMD pad or its mask
  opening; no tracks on In1 / In2; In2 +5VA, +12V_F and both +3V3_C islands one piece each; In1 GND one
  piece + 10 spoke-tied fragments (the 8 of S2 + 2 inside J6 / J7 between the ground pins); courtyards
  >= 1.0 mm from the edge (C29 1.00, J6 1.05); closest SMD pad to a jack pad 2.03 mm (R8-J28, as S2).
- 12HP FR4 panel DRC 0, its 14 jack holes coaxial with the carrier jacks; printed panel regenerated.
- JLCPCB `main/` set re-exported, strict-live audit and free-stock check: `jlcpcb/README.md`.
- Firmware 1.1.0 (codec address probing, no start as a link slave) compiled, not flashed.
- Firmware 1.1.1 (2026-12-02: the modules/multi-mix 0.4.3 codec I2C fix on 1.1.0, `firmware/README.md`)
  compiled, not flashed.
- Not done: nothing of S3 is built; link signal quality, the slave-mode TDM start, JLCPCB part /
  rotation preview. The MCU board files are unchanged.

## Firmware (first board, 2026-11-19)

- `firmware/` (README there): modules/usb-audio's DFU bootloader with USB IDs 1209:0003 / 0004;
  `flash.sh` updates over the panel USB-C without BOOT / RESET.
- Bring-up (no jacks, then jacks + loops OUT n -> IN n, OUT 7/8 -> IN 1/2): PCM3168A at 0x44,
  registers read back; 48 kHz TDM, slot 1 at stream bit 129 in 5 of 5 starts; all 8 DAC slots and
  6 ADC slots mapped right, no crosstalk; loop gain 0.946 .. 0.964 uncalibrated, linear to
  +/-5.5 V, offsets -19 .. -38 mV.
- **Firmware 1.0.0 "Bread Modular 6x8"**: UAC2 8 out / 6 in, 24-bit, 48 kHz, async with explicit
  feedback (modules/usb-audio's stream / feedback / USB driver design), CDC console. Per-channel
  calibration: `cal in` (input offsets, inputs unpatched), `cal out` (output offsets + loop gains,
  any OUT -> IN pairing found from the data), optional `cal ref` (meter reading); full scale
  +/-5.87 V in and out after it; saved in the settings page.
- Bench 2026-11-19 (OUT 3-6 -> IN 3-6, OUT 7 -> IN 1, OUT 8 -> IN 2): `cal out` + `looptest` PASS
  (gain 0.9997 .. 1.0000, +/-4 V within 1 mV). 1 hour of all 8 outputs
  -> 6 inputs on 1.0.0: residual -96 dBFS, but 6 clicks, each a lost OUT packet behind console
  output; **1.0.1** takes those NAK-flagged OUT packets (bytes verified fresh) and debounces
  the VBUS sense: no console clicks since. Open: host-side USB disconnects without an MCU reset
  or VBUS dip (13:46, 13:49, 14:25 x6 on 2026-11-19), cause not found.
- Not done: `cal in` / `cal ref` on the board, OUT 1/2 calibration, macOS / Windows, 96 kHz SPI1 path.
