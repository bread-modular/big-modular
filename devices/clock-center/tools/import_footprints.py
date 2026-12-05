"""Import the pinned clock-center footprints into hardware/CLOCK.pretty (one-time, reviewable).

Run from devices/clock-center:
  python3 -B tools/import_footprints.py

The library is rebuilt from scratch: footprints no longer listed are removed. Every file is a byte
copy except the one recorded edit below; hardware/CLOCK.pretty/PROVENANCE.json records the source
path and SHA-256 of every input and output.

Sources (read-only):
- the installed KiCad 10 stock library for most parts;
- modules/16bit's pinned 16BIT.pretty for the parts the 16bit RP2350 board already proves: the
  core-regulator inductor L_pol_2016 and the small-pad 0402 VREG capacitors (Bread Modular 16bit
  footprints, copper unedited, KiCad 10 model proxies), the K2-1808SN-A4SW-01 RESET / BOOT switch
  (courtyard added there) and the HRO TYPE-C-31-M-12 USB-C (model proxy there).

Edit: QFN-80-1EP_10x10mm_P0.4mm_EP3.4x3.4mm_ThermalVias (RP2350B) has nine 0.2 mm thermal-via
holes; root AGENTS.md allows no hole under 0.3 mm, so they are drilled 0.3 mm (pads 0.5 mm kept,
inside the exposed pad), as modules/32bit THERMAL_VIA_DRILL.

Drawn here (KiCad 10 ships no 5-pin DIN audio/MIDI socket): three right-angle PCB DIN-5 (180 deg)
female sockets, each from its manufacturer's recommended PCB layout (top view, component side), origin
at pin 2, mating face toward +Y (the board edge). The two ground / shell legs are numbered "2" too, so
the shell takes the DIN pin 2 net (MIDI OUT: shield to GND; MIDI IN: pin 2 and shell left open).
- DIN-5_180deg_Legion_DIN-504_Horizontal (S1 choice, replaced in S1.1: LCSC C23689428, in stock): Legion / HAOYU DIN-504
  drawing rev A 2010-01-12: 7 x 1.8 mm holes; pins 3 / 2 / 1 14.6 mm behind the front face at -7.5 / 0 /
  +7.5, pins 5 / 4 12.5 mm behind it at -5 / +5, shell legs 2.5 mm behind it at -5 / +5; body 21.0 wide,
  19.0 deep, 19.5 tall.
- DIN-5_180deg_CUI_SDS-50J_Horizontal (sturdier alternative with two locating pegs, LCSC C6216157, low
  stock): CUI SDS-J series datasheet 2022-08-05: 7 x 1.3 mm holes; pins 3 / 2 / 1 12.5 mm behind the
  front face at -7.5 / 0 / +7.5, pins 5 / 4 15.0 mm behind it at -5 / +5, shell legs 2.5 mm behind it
  at -2.5 / +2.5, two 2.4 mm peg holes 7.5 mm behind it at -7.5 / +7.5; body 20.0 wide, 15.8 deep.
- DIN-5_180deg_Lumberg_0105-05_Horizontal (S1.1 choice, user 2026-11-29: long-lasting sockets from DigiKey, hand-
  soldered): Lumberg 0105 data sheet 04/2026 (5,000 mating cycles, shielding contact): 1.5 mm holes; pins 3 / 2 / 1
  12.4 mm behind the front face at -7.5 / 0 / +7.5, pins 5 / 4 2.5 mm further back at -5 / +5, the two shielding-
  contact pins 2.5 mm behind the front face at -2.5 / +2.5; body 21.0 wide, 18.9 deep, 19.5 tall. The Switchcraft
  57PC5F and Same Sky SDS-50J drawings use the same grid within 0.1 mm (row 12.5 mm behind their face, shell legs
  +-2.5) plus two 2.4 mm locating pegs at -7.5 / +7.5, 5.0 mm in front of the pin row: those two NPTH holes are added
  (they sit under the Lumberg body, which has no pegs), so any of the three fits. S1.2 (user 2026-11-29: cheaper LCSC
  sockets): the HOOYA DIN-504B-M5 drawing (LCSC C20611696) puts pins 3 / 2 / 1 12.3 mm and pins 5 / 4 14.8 mm behind
  its face and the shell legs +-2.5 at 2.5 mm, 1.5 mm holes: the same grid within 0.1 mm, so it fits too.
Neither is checked against a physical socket yet (docs/spec.md section 9).

S3 / P4 (user 2026-11-29: "for DIN sockets we don't need PCB"): the DIN-512H sockets are wired on 6-way harnesses to
IDC-Header_2x03 headers on the main board, so no board uses a DIN footprint any more. The four drawn DIN footprints are
kept for the record (and the DIN-512H one documents the terminal / tab positions the enclosure model uses).

S2 / P3 (user 2026-11-29: panel-mount HOOYA DIN-512H on small wall boards instead of sockets on the main-board edge):
- DIN-5_180deg_HOOYA_DIN-512H_PanelMount (LCSC C20611698, 5,000 cycles, iron shell, phosphor-bronze springs): drawn from
  the HOOYA drawing DIN-512H rev A2 2023-11-28, "P.C.B LAYOUT": five 2.3 x 0.8 mm slots for the flat terminals on a 7 mm
  circle (DIN 180 deg: 0 / +-45 / +-90 deg, radial), two 1.5 mm holes 4.95 mm apart and 4.0 mm off the centre for the
  1.2 mm plastic pegs, and a 5 x 1.5 mm slot 6.15 mm off the centre for the shell tab, on the other side. The terminals
  point straight back, so the board sits parallel to the wall, 13.2 mm behind the socket face (flange 1.5 mm, body 10.1 mm,
  back plate 1.6 mm; terminals 17.5 mm from the face). Origin = socket axis; top view = F = the socket side, i.e. the
  view into the socket face: arc of pins at the bottom, read left to right 3-5-2-4-1 (female, facing the holes, arc down;
  the shell tab and pegs on top, toward the key). Slots drilled 0.1 mm over the drawing (2.4 x 0.9, tab 5.1 x 1.6) for
  hand soldering; plated, pads 3.0 x 1.5 (tab 6.1 x 2.5). The shell tab is numbered "2" like the DIN symbol pin 2.
"""
import hashlib
import json
import re
import shutil
from pathlib import Path

MODULE = Path(__file__).resolve().parents[1]
REPO = MODULE.parents[1]
STOCK = Path('/usr/share/kicad/footprints')
LIBNAME = 'CLOCK'
PINNED_16BIT = REPO / 'modules/16bit/hardware/16BIT.pretty'

STOCK_FOOTPRINTS = [
    ('Resistor_SMD', 'R_0402_1005Metric'), ('Resistor_SMD', 'R_0603_1608Metric'),
    ('Capacitor_SMD', 'C_0402_1005Metric'), ('Capacitor_SMD', 'C_0603_1608Metric'),
    ('Capacitor_SMD', 'C_0805_2012Metric'), ('Capacitor_SMD', 'C_1206_3216Metric'),
    ('Fuse', 'Fuse_1206_3216Metric'), ('LED_SMD', 'LED_0603_1608Metric'), ('LED_THT', 'LED_D3.0mm'),
    ('Diode_SMD', 'D_SOD-123'), ('Diode_SMD', 'D_SMA'),
    ('Package_TO_SOT_SMD', 'SOT-23'), ('Package_TO_SOT_SMD', 'SOT-23-6'), ('Package_TO_SOT_SMD', 'SOT-223-3_TabPin2'),
    ('Package_DFN_QFN', 'QFN-80-1EP_10x10mm_P0.4mm_EP3.4x3.4mm_ThermalVias'),
    ('Crystal', 'Crystal_SMD_3225-4Pin_3.2x2.5mm'),
    ('Package_SO', 'SOIC-8_5.3x5.3mm_P1.27mm'), ('Package_SO', 'SOIC-14_3.9x8.7mm_P1.27mm'),
    ('Package_DIP', 'SMDIP-6_W9.53mm'),
    ('Connector_IDC', 'IDC-Header_2x03_P2.54mm_Vertical'), ('Connector_IDC', 'IDC-Header_2x05_P2.54mm_Vertical'), ('Connector_IDC', 'IDC-Header_2x08_P2.54mm_Vertical'),
    ('Connector_PinHeader_2.54mm', 'PinHeader_1x05_P2.54mm_Vertical'),
    ('Connector_PinSocket_2.54mm', 'PinSocket_1x08_P2.54mm_Vertical'),
    ('Connector_PinSocket_2.54mm', 'PinSocket_1x05_P2.54mm_Vertical'),  # S1.2: USB board link (Preci-Dip 310 socket)
    ('Button_Switch_THT', 'SW_PUSH-12mm'), ('MountingHole', 'MountingHole_3.2mm_M3'),
    ('Button_Switch_Keyboard', 'SW_Cherry_MX_1.00u_PCB'),
    ('Button_Switch_SMD', 'SW_SPST_TS-1088-xR020'),   # S4: RESET / BOOT = XUNPU TS-1088-AR02016 (LCSC C720477, Basic)
]
FROM_16BIT = ['L_pol_2016', 'C_0402_1005Metric_small_pads', 'USB_C_Receptacle_HRO_TYPE-C-31-M-12']   # S4: K2-1808SN retired

# Drawn DIN-5 sockets: name -> (description, source, signal pads {num: (x, y)}, shell pads [(x, y)],
#   peg holes [(x, y)], hole, pad, peg hole, body (x0, y0, x1, y1), front face y)
DIN = {
    'DIN-5_180deg_Legion_DIN-504_Horizontal': (
        'MIDI / DIN-5 180 deg female socket, right angle, PCB mount, Legion (HAOYU) DIN-504 (LCSC C23689428)',
        'Legion DIN-504 drawing rev A 2010-01-12 (LCSC datasheet C23689428), PCB layout top view',
        {'1': (7.5, 0.0), '2': (0.0, 0.0), '3': (-7.5, 0.0), '4': (5.0, 2.1), '5': (-5.0, 2.1)},
        [(-5.0, 12.1), (5.0, 12.1)], [], 1.8, 2.6, None, (-10.5, -4.4, 10.5, 14.6), 14.6),
    'DIN-5_180deg_CUI_SDS-50J_Horizontal': (
        'MIDI / DIN-5 180 deg female socket, right angle, PCB mount, CUI Devices SDS-50J (LCSC C6216157)',
        'CUI Devices SDS-J series datasheet 2022-08-05, SDS-50J recommended PCB layout top view',
        {'1': (7.5, 0.0), '2': (0.0, 0.0), '3': (-7.5, 0.0), '4': (5.0, -2.5), '5': (-5.0, -2.5)},
        [(-2.5, 10.0), (2.5, 10.0)], [(-7.5, 5.0), (7.5, 5.0)], 1.3, 2.2, 2.4, (-10.0, -3.3, 10.0, 12.5), 12.5),
    'DIN-5_180deg_Lumberg_0105-05_Horizontal': (
        'MIDI / DIN-5 180 deg female socket, right angle, PCB mount, shielding contact, Lumberg 0105 05 (5,000 mating '
        'cycles); the same holes take Switchcraft 57PC5F and Same Sky SDS-50J (locating-peg holes included) and HOOYA '
        'DIN-504B-M5 (LCSC C20611696)',
        'Lumberg 0105 data sheet 04/2026, PCB layout (solder side view, mirrored here to the top view); Switchcraft '
        '57PC5F and Same Sky SDS-J drawings for the peg holes',
        {'1': (7.5, 0.0), '2': (0.0, 0.0), '3': (-7.5, 0.0), '4': (5.0, -2.5), '5': (-5.0, -2.5)},
        [(-2.5, 9.9), (2.5, 9.9)], [(-7.5, 5.0), (7.5, 5.0)], 1.5, 2.5, 2.4, (-10.5, -6.5, 10.5, 12.4), 12.4),
}


def din_footprint(name, spec):
    descr, source, pads, shell, pegs, hole, pad, peg, (x0, y0, x1, y1), front = spec
    q = lambda v: f'{v:g}'  # noqa: E731
    font = '(effects (font (size 1 1) (thickness 0.15)))'
    out = [f'(footprint "{name}"', '\t(version 20260206)', '\t(generator "clock-center-import_footprints")',
           '\t(layer "F.Cu")', f'\t(descr "{descr}. Drawn from: {source}")', '\t(tags "DIN-5 MIDI socket THT")',
           f'\t(property "Reference" "REF**" (at 0 {q(y0 - 1.5)} 0) (layer "F.SilkS") {font})',
           f'\t(property "Value" "{name}" (at 0 {q(front + 2)} 0) (layer "F.Fab") {font})',
           '\t(attr through_hole)', '\t(duplicate_pad_numbers_are_jumpers no)']
    def rect(layer, a, b, c, d, w):
        return (f'\t(fp_rect (start {q(a)} {q(b)}) (end {q(c)} {q(d)}) (stroke (width {w}) (type solid)) '
                f'(fill no) (layer "{layer}"))')
    out.append(rect('F.Fab', x0, y0, x1, y1, 0.1))
    out.append(f'\t(fp_line (start {q(x0)} {q(front - 1.8)}) (end {q(x1)} {q(front - 1.8)}) '
               '(stroke (width 0.1) (type solid)) (layer "F.Fab"))')
    # silk on three sides only, stopping 0.3 mm short of the front face: the face sits on the board edge
    sx0, sy0, sx1, sy1 = x0 - 0.12, y0 - 0.12, x1 + 0.12, front - 0.3
    for (a, b), (c_, d) in (((sx0, sy1), (sx0, sy0)), ((sx0, sy0), (sx1, sy0)), ((sx1, sy0), (sx1, sy1))):
        out.append(f'\t(fp_line (start {q(a)} {q(b)}) (end {q(c_)} {q(d)}) (stroke (width 0.12) (type solid)) '
                   '(layer "F.SilkS"))')
    out.append(rect('F.CrtYd', round(x0 - 0.5, 2), round(y0 - 0.5, 2), round(x1 + 0.5, 2), round(y1 + 0.5, 2), 0.05))
    out.append(f'\t(fp_text user "front face" (at 0 {q(front - 0.9)} 0) (layer "F.Fab") '
               '(effects (font (size 0.8 0.8) (thickness 0.12))))')
    for num, (x, y) in list(pads.items()) + [('2', xy) for xy in shell]:
        shape = 'rect' if num == '1' and (x, y) == pads['1'] else 'circle'
        out.append(f'\t(pad "{num}" thru_hole {shape} (at {q(x)} {q(y)}) (size {q(pad)} {q(pad)}) (drill {q(hole)}) '
                   '(layers "*.Cu" "*.Mask") (remove_unused_layers no))')
    for x, y in pegs:
        out.append(f'\t(pad "" np_thru_hole circle (at {q(x)} {q(y)}) (size {q(peg)} {q(peg)}) (drill {q(peg)}) '
                   '(layers "*.Cu" "*.Mask"))')
    out.append(')')
    return '\n'.join(out) + '\n'


# HOOYA DIN-512H panel-mount socket on a board behind the wall (S2 / P3). Origin = socket axis, F = socket side.
DIN512H = 'DIN-5_180deg_HOOYA_DIN-512H_PanelMount'
DIN512H_SRC = 'HOOYA (Dongguan Haoyu) DIN-512H drawing rev A2 2023-11-28 (LCSC datasheet C20611698), P.C.B LAYOUT'


def din512h_footprint():
    q = lambda v: f'{v:g}'  # noqa: E731
    r = 3.5                                      # terminal circle radius (drawing: 7 mm)
    d45 = round(r / 2 ** 0.5, 3)                 # the two 45 deg terminals: 2.475 off each axis
    font = '(effects (font (size 1 1) (thickness 0.15)))'
    out = [f'(footprint "{DIN512H}"', '\t(version 20260206)', '\t(generator "clock-center-import_footprints")',
           '\t(layer "F.Cu")',
           '\t(descr "MIDI / DIN-5 180 deg female socket, panel mount (28 x 19 mm flange, 2 x 3.5 mm holes 22.2 apart), '
           'terminals straight back into a board 13.2 mm behind the socket face, HOOYA DIN-512H (LCSC C20611698, 5,000 '
           f'cycles). Drawn from: {DIN512H_SRC}")',
           '\t(tags "DIN-5 MIDI socket THT panel mount")',
           f'\t(property "Reference" "REF**" (at 0 -10 0) (layer "F.SilkS") {font})',
           f'\t(property "Value" "{DIN512H}" (at 0 10 0) (layer "F.Fab") {font})',
           '\t(attr through_hole)', '\t(duplicate_pad_numbers_are_jumpers no)',
           '\t(fp_circle (center 0 0) (end 7.6 0) (stroke (width 0.1) (type solid)) (fill no) (layer "F.Fab"))',
           '\t(fp_rect (start -14 -9.5) (end 14 9.5) (stroke (width 0.1) (type dash)) (fill no) (layer "F.Fab"))',
           '\t(fp_text user "flange 28 x 19, 13.2 mm in front of the board" (at 0 -8.6 0) (layer "F.Fab") '
           '(effects (font (size 0.7 0.7) (thickness 0.1))))',
           '\t(fp_circle (center 0 0) (end 8.5 0) (stroke (width 0.12) (type solid)) (fill no) (layer "F.SilkS"))',
           '\t(fp_rect (start -8.75 -8.75) (end 8.75 8.75) (stroke (width 0.05) (type solid)) (fill no) (layer "F.CrtYd"))']
    # terminals: (number, x, y, pad angle); arc at the bottom (+Y), 3-5-2-4-1 from left to right facing the holes
    pins = [('1', r, 0, 0), ('4', d45, d45, -45), ('2', 0, r, 90), ('5', -d45, d45, 45), ('3', -r, 0, 0)]
    for num, x, y, a in pins:
        shape = 'roundrect' if num == '1' else 'oval'
        rr = ' (roundrect_rratio 0.25)' if num == '1' else ''
        out.append(f'\t(pad "{num}" thru_hole {shape} (at {q(x)} {q(y)} {q(a)}) (size 3 1.5) (drill oval 2.4 0.9) '
                   f'(layers "*.Cu" "*.Mask"){rr} (remove_unused_layers no))')
    out.append('\t(pad "2" thru_hole oval (at 0 -6.15) (size 6.1 2.5) (drill oval 5.1 1.6) (layers "*.Cu" "*.Mask") '
               '(remove_unused_layers no))')
    for x in (-2.475, 2.475):                    # peg holes 4.95 apart, 4.0 above the centre
        out.append(f'\t(pad "" np_thru_hole circle (at {q(x)} -4) (size 1.5 1.5) (drill 1.5) (layers "*.Cu" "*.Mask"))')
    out.append(')')
    return '\n'.join(out) + '\n'


THERMAL_VIA_DRILL = {'QFN-80-1EP_10x10mm_P0.4mm_EP3.4x3.4mm_ThermalVias': (0.2, 0.3, 9)}


def inset_usb_silk(data, instances=1):
    # At the rear wall local y=3.65 is Edge.Cuts. Keep the shell outline
    # on Fab; pull only its three front silkscreen strokes onto the PCB.
    pattern = rb'(\((?:start|end) -?4\.7 )3\.9(\))'
    data, n = re.subn(pattern, rb'\g<1>3.2\2', data)
    assert n == 4 * instances, n
    return data


def sha(data):
    return hashlib.sha256(data).hexdigest()


def rel(path):
    text = str(path).replace(str(REPO) + '/', '', 1)
    if '/bread-modular/' in text:  # upstream checkout -> host-neutral 'bread-modular/...'
        return 'bread-modular/' + text.split('/bread-modular/', 1)[1]
    return text.replace(str(Path.home()), '~', 1)


def main():
    out = MODULE / 'hardware' / f'{LIBNAME}.pretty'
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    prov = {}
    pinned = json.loads((PINNED_16BIT / 'PROVENANCE.json').read_text())['footprints']
    sources = [(STOCK / f'{lib}.pretty' / f'{name}.kicad_mod', name, 'KiCad 10 stock library (CC-BY-SA 4.0 with '
                'the KiCad library exception)') for lib, name in STOCK_FOOTPRINTS]
    sources += [(PINNED_16BIT / f'{name}.kicad_mod', name, pinned[name].get('license', 'see modules/16bit '
                 'PROVENANCE.json')) for name in FROM_16BIT]
    for src, name, lic in sources:
        data = src.read_bytes()
        edit = 'byte copy, unedited'
        if src.parent == PINNED_16BIT:
            edit = f'byte copy of the modules/16bit pinned footprint (its edits: {pinned[name].get("edits")})'
        if name == 'USB_C_Receptacle_HRO_TYPE-C-31-M-12':
            data = inset_usb_silk(data)
            edit += '; Clock Center: inset the three front silkscreen lines by 0.7 mm; connector lands and shell geometry unchanged'
        if name in THERMAL_VIA_DRILL:
            old, new, count = THERMAL_VIA_DRILL[name]
            text, n = re.subn(rf'\(drill {old}\)', f'(drill {new})', data.decode())
            assert n == count, (name, n)
            data = text.encode()
            edit = (f'{count} thermal-via holes drilled {new} mm instead of {old} mm (root AGENTS.md: no hole under '
                    '0.3 mm); pads, positions and everything else unedited')
        (out / f'{name}.kicad_mod').write_bytes(data)
        prov[name] = {'source': rel(src), 'source_sha256': sha(src.read_bytes()), 'license': lic,
                      'edits': edit, 'output_sha256': sha(data)}
    for name, spec in DIN.items():
        data = din_footprint(name, spec).encode()
        (out / f'{name}.kicad_mod').write_bytes(data)
        prov[name] = {'source': spec[1], 'source_sha256': None, 'license': 'drawn for this project (MIT, repository LICENSE)',
                      'edits': 'drawn from the manufacturer recommended PCB layout by tools/import_footprints.py; '
                               'not yet checked against a physical socket; no 3D model', 'output_sha256': sha(data)}
    data = din512h_footprint().encode()
    (out / f'{DIN512H}.kicad_mod').write_bytes(data)
    prov[DIN512H] = {'source': DIN512H_SRC, 'source_sha256': None, 'license': 'drawn for this project (MIT, repository LICENSE)',
                     'edits': 'drawn from the manufacturer PCB layout by tools/import_footprints.py (slots 0.1 mm over the '
                              'drawing for hand soldering); not yet checked against a physical socket; no 3D model',
                     'output_sha256': sha(data)}
    (out / 'PROVENANCE.json').write_text(json.dumps({'footprints': prov}, indent=1) + '\n')
    (MODULE / 'hardware' / 'fp-lib-table').write_text(
        f'(fp_lib_table (version 7) (lib (name "{LIBNAME}") (type "KiCad") (uri "${{KIPRJMOD}}/{LIBNAME}.pretty") '
        '(options "") (descr "clock-center pinned footprints; see CLOCK.pretty/PROVENANCE.json")))\n')
    print(out, len(prov), 'footprints')


if __name__ == '__main__':
    main()
