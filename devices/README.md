# devices/

These are standalone devices: hardware that is not a Eurorack module (desktop or rack boxes with
their own power). Each one is self-contained, like a `modules/<name>/` folder:

- `hardware/`: KiCad sources and pinned libraries
- `docs/`
- `tools/`: generators and shared-tool profiles
- `research/`: ignored
- later `jlcpcb/` and `firmware/`

Devices use the same shared tooling in `../opt/` and the same repository rules as the modules (root
`AGENTS.md`).

| Device | Description | Status |
|---|---|---|
| `clock-center/` | 16-out DIN MIDI clock and transport hub: RP2350B (one MIDI stream fanned out by 4 x 74HCT125), USB-MIDI to the PC, DIN MIDI IN, separate LCD + 6-key (Cherry MX) panel board on 10 / 16-pin IDC ribbons, both USB-C on a replaceable USB board (Preci-Dip 1x5 links, M3 x 8 standoffs), 17 panel-mount HOOYA DIN-512H wired on one 6-way harness each to 2x3 IDC headers on the main board | S3.1 schematics + P5 rough placement and rough-cut 220 x 156 mm enclosure with screwed-on sockets on all four walls (2026-11-29): hand-soldered connectors DNP, the panel board a bare PCB, the user's 1.54" 240 x 240 ST7789 LCD; ERC 0 / parity 0 on all three boards, fit check PASS; unrouted, not built, no firmware |
