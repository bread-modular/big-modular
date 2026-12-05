"""Generate the S2 LINE IN 6 schematic (hardware/line-in-6.kicad_sch) and its pinned symbols.

Run from modules/line-in-6:
  python3 -B tools/build_schematic.py

LINE IN 6 (S2) is a 12HP module for modules/multi-mix: six 1/4" mono panel jacks on a 16-pin
ribbon (J2) -> ground-sense balanced receiver -> gain stage with two solder jumpers -> 1k ->
3.5 mm patch-cable pigtails at Eurorack level; two pigtails from Eurorack outputs -> divider
(level jumper) -> follower -> 10-pin ribbon (J3) -> two 1/4" line-out jacks. Circuit intent:
docs/research.md.

Writes hardware/LineIn6.kicad_sym (stock KiCad 10 symbols, derived symbols flattened,
renamed into the LineIn6 library), hardware/sym-lib-table and the flat root schematic,
then lets `kicad-cli sch upgrade --force` re-save it natively. Every part is placed by
one of its pins (anchor), the wires are drawn between pin positions, and build()
exports the native netlist and asserts it equals the circuit table, so a misdrawn wire
fails the build. The generic machinery (symbol pinning, wire splitting, junctions,
netlist check) is modules/line-in's.

The PCB never reads this table: tools/build_layout.py takes nets, values and
footprints from the native netlist that kicad-cli exports from this schematic.
"""
import copy
import hashlib
import json
import math
import subprocess
import uuid
from pathlib import Path

from sexp import parse, dump, nodes, one, walk, atom

MODULE = Path(__file__).resolve().parents[1]
HW = MODULE / 'hardware'
STOCK = Path('/usr/share/kicad/symbols')
PROJECT = 'line-in-6'
LIBNAME = 'LineIn6'
CHANNELS = 6
OPAMPS = 7          # U1..U6 line inputs, U7 the two line outputs (B half = L, A half = R)
LINE_OUTS = (('L', 7, 2), ('R', 8, 1))   # side, channel number (refs n0x), U7 unit (L = B half, R = A half)

# lib symbol -> (stock library, stock name)
SYMBOLS = {
    'R': ('Device', 'R'), 'C': ('Device', 'C'), 'D_Schottky': ('Device', 'D_Schottky'),
    'NE5532': ('Amplifier_Operational', 'NE5532'),
    'SolderJumper_2_Open': ('Jumper', 'SolderJumper_2_Open'),
    'Conn_01x02': ('Connector_Generic', 'Conn_01x02'),
    'Conn_02x05_Odd_Even': ('Connector_Generic', 'Conn_02x05_Odd_Even'),
    'Conn_02x08_Odd_Even': ('Connector_Generic', 'Conn_02x08_Odd_Even'),
    'PWR_FLAG': ('power', 'PWR_FLAG'), 'MountingHole': ('Mechanical', 'MountingHole'),
    'GND': ('power', 'GND'), '+12V': ('power', '+12V'), '-12V': ('power', '-12V'),
}

FP = {
    'R0603': 'R_0603_1608Metric', 'R1206': 'R_1206_3216Metric',
    'C0603': 'C_0603_1608Metric', 'C0805': 'C_0805_2012Metric',
    'SOD123': 'D_SOD-123', 'SOIC8': 'SOIC-8_3.9x4.9mm_P1.27mm',
    'SJ2': 'SolderJumper-2_P1.3mm_Open_RoundedPad1.0x1.5mm',
    'WIRE2': 'SolderWire-0.5sqmm_1x02_P4.8mm_D0.9mm_OD2.3mm',
    'IDC10': 'IDC-Header_2x05_P2.54mm_Vertical', 'IDC16': 'IDC-Header_2x08_P2.54mm_Vertical',
    'MH': 'MountingHole_3.2mm_M3',
}

# Footprint filters of these stock symbols are qualified with stock library names; the
# pinned footprints live in the LineIn6 library, so the copies drop the library part.
FILTER_EDITS = {
    'Conn_01x02': '*_1x??_*', 'Conn_02x05_Odd_Even': '*_2x??_*', 'Conn_02x08_Odd_Even': '*_2x??_*',
}

# Copper-only parts (no BOM row, no CPL row): the solder jumpers, the pigtail solder pads, the holes.
NOT_ASSEMBLED_SYMS = {'SolderJumper_2_Open', 'MountingHole', 'Conn_01x02'}

# JLCPCB parts for every assembled SMD part, keyed (symbol, value, footprint). All Basic;
# live-checked 2026-12-01 / 2026-12-02 (free stock >= need, minimum purchase 1, docs/research.md section 5).
# THT box headers, the solder-wire pads and the solder jumpers carry no LCSC field.
SOURCING = {
    ('NE5532', 'NE5532DR', 'SOIC8'): dict(LCSC='C7426', MPN='NE5532DR', Manufacturer='Texas Instruments'),
    ('R', '10k', 'R0603'): dict(LCSC='C25804', MPN='0603WAF1002T5E', Manufacturer='UNI-ROYAL'),
    ('R', '1M', 'R0603'): dict(LCSC='C22935', MPN='0603WAF1004T5E', Manufacturer='UNI-ROYAL'),
    ('R', '10', 'R0603'): dict(LCSC='C22859', MPN='0603WAF100JT5E', Manufacturer='UNI-ROYAL'),
    ('R', '68k', 'R0603'): dict(LCSC='C23231', MPN='0603WAF6802T5E', Manufacturer='UNI-ROYAL'),
    ('R', '33k', 'R0603'): dict(LCSC='C4216', MPN='0603WAF3302T5E', Manufacturer='UNI-ROYAL'),
    ('R', '100', 'R1206'): dict(LCSC='C17901', MPN='1206W4F1000T5E', Manufacturer='UNI-ROYAL'),
    ('R', '100k', 'R0603'): dict(LCSC='C25803', MPN='0603WAF1003T5E', Manufacturer='UNI-ROYAL'),
    ('R', '3.3k', 'R0603'): dict(LCSC='C22978', MPN='0603WAF3301T5E', Manufacturer='UNI-ROYAL'),
    ('R', '1.5k', 'R0603'): dict(LCSC='C22843', MPN='0603WAF1501T5E', Manufacturer='UNI-ROYAL'),
    ('R', '1k', 'R1206'): dict(LCSC='C4410', MPN='1206W4F1001T5E', Manufacturer='UNI-ROYAL'),
    ('C', '100p', 'C0603'): dict(LCSC='C14858', MPN='CL10C101JB8NNNC', Manufacturer='Samsung'),
    ('C', '100n', 'C0603'): dict(LCSC='C14663', MPN='CC0603KRX7R9BB104', Manufacturer='YAGEO'),
    ('C', '10u', 'C0805'): dict(LCSC='C15850', MPN='CL21A106KAYNNNE', Manufacturer='Samsung'),
    ('D_Schottky', 'B5819W', 'SOD123'): dict(LCSC='C8598', MPN='B5819W SL', Manufacturer='CJ (Jiangsu Changjing)'),
}

# Gain stage: G = 1 + RF / (Rg of every closed jumper in parallel).
RF, RG1, RG2 = '10k', '3.3k', '1.5k'


def part(ref, sym, value, fp, rot, pins, anchor, unit=1, mirror=None, text=None, **fields):
    """`anchor` = (pin number, (x, y)): the part is placed so that pin lands on (x, y)."""
    return dict(ref=ref, sym=sym, value=value, fp=fp, rot=rot, pins=pins, unit=unit,
                mirror=mirror, text=text, anchor=anchor, fields=fields)


def r(v):
    return round(v, 2)


def xform(px, py, rot, mirror=None):
    """Library XY (Y up) -> schematic offset (Y down) for a CCW symbol rotation;
    `(mirror x)` flips about the horizontal axis, `(mirror y)` about the vertical one."""
    x, y = (-px if mirror == 'y' else px), (py if mirror == 'x' else -py)
    a = math.radians(rot)
    return (round(x * math.cos(a) + y * math.sin(a), 4), round(-x * math.sin(a) + y * math.cos(a), 4))


class Sheet:
    """Parts placed by anchor pin; P(ref, pin) gives a placed pin's schematic position."""

    def __init__(self, lib_syms):
        self.lib, self.parts, self.pwr = lib_syms, [], 0

    def add(self, p):
        assert p['mirror'] is None or p['rot'] == 0, (p['ref'], 'mirror only with rot 0')
        pins = pin_table(self.lib[p['sym']], p['unit'])
        pin, (ax, ay) = p['anchor']
        ox, oy = xform(*pins[pin][:2], p['rot'], p['mirror']) if pin else (0, 0)
        p['at'] = (r(ax - ox), r(ay - oy))
        p['pin_xy'] = {n: (r(p['at'][0] + xform(*v[:2], p['rot'], p['mirror'])[0]),
                           r(p['at'][1] + xform(*v[:2], p['rot'], p['mirror'])[1])) for n, v in pins.items()}
        self.parts.append(p)
        return p

    def P(self, ref, pin):
        for p in self.parts:
            if p['ref'] == ref and pin in p['pin_xy'] and pin in p['pins']:
                return p['pin_xy'][pin]
        raise KeyError((ref, pin))

    def gnd(self, at, rot=0):
        """GND symbol, pin at `at`. rot 0 points down."""
        self.psym('GND', at, rot)

    def psym(self, net, at, rot=0):
        self.pwr += 1
        self.add(part(f'#PWR{self.pwr:02d}', net, net, None, rot, {'1': net}, ('1', at)))


C_RIGHT = ((5.08, -1.27), (5.08, 1.27))     # texts beside a vertical part, right
H_TEXT = ((0, -2.54), (0, 2.54))            # texts above / below a horizontal part
OPAMP_TEXT = ((0, -6.35), (0, 6.35))
BX = (63.5, 254.0, 444.5)                 # channel block origins (cold row, coupling-cap column)
BY = (152.4, 254.0)
OPAMP_X0, OPAMP_DX, RAIL_Y = (124.46, 38.1, (45.72, 71.12))


def power(s):
    """Eurorack power (modules/line-in): keyed 2x5 IDC header -> B5819W per rail -> +12V / -12V,
    10u bulk per rail, one 100n per op-amp supply pin beside each op-amp's power unit."""
    s.add(part('J1', 'Conn_02x05_Odd_Even', 'Eurorack_2x5', 'IDC10', 180,
               {'1': '-12V_IN', '2': '-12V_IN', '3': 'GND', '4': 'GND', '5': 'GND', '6': 'GND',
                '7': 'GND', '8': 'GND', '9': '+12V_IN', '10': '+12V_IN'}, ('1', (50.8, 63.5)),
               text=((-1.27, -8.89), (-1.27, 8.89)),
               Note='Shrouded (keyed) 2x5 box header, Eurorack 10-pin power; pin 1 = -12 V (red stripe)'))
    s.gnd((33.02, 59.69), 270)
    s.gnd((55.88, 59.69), 90)
    s.add(part('D1', 'D_Schottky', 'B5819W', 'SOD123', 180, {'1': '+12V', '2': '+12V_IN'},
               ('2', (67.31, 45.72)), Note='Series reverse-polarity protection, +12 V rail'))
    s.add(part('D2', 'D_Schottky', 'B5819W', 'SOD123', 0, {'1': '-12V_IN', '2': '-12V'},
               ('1', (67.31, 71.12)), Note='Series reverse-polarity protection, -12 V rail'))
    s.add(part('C1', 'C', '10u', 'C0805', 0, {'1': '+12V', '2': 'GND'}, ('1', (86.36, 45.72)),
               text=C_RIGHT, Voltage='25V', Note='+12 V bulk'))
    s.add(part('C2', 'C', '10u', 'C0805', 0, {'1': 'GND', '2': '-12V'}, ('2', (86.36, 71.12)),
               text=C_RIGHT, Voltage='25V', Note='-12 V bulk'))
    s.add(part('#FLG01', 'PWR_FLAG', 'PWR_FLAG', None, 0, {'1': 'GND'}, ('1', (91.44, 58.42))))
    s.gnd((91.44, 58.42))
    s.add(part('#FLG02', 'PWR_FLAG', 'PWR_FLAG', None, 0, {'1': '+12V'}, ('1', (96.52, 45.72))))
    s.add(part('#FLG03', 'PWR_FLAG', 'PWR_FLAG', None, 0, {'1': '-12V'}, ('1', (96.52, 71.12))))
    s.psym('+12V', (106.68, 45.72))
    s.psym('-12V', (106.68, 71.12), 180)
    for n in range(1, OPAMPS + 1):
        x = OPAMP_X0 + (n - 1) * OPAMP_DX
        s.add(part(f'U{n}', 'NE5532', 'NE5532DR', 'SOIC8', 0, {'4': '-12V', '8': '+12V'},
                   ('8', (x - 2.54, 50.8)), unit=3, text=((3.81, -1.27), (3.81, 1.27)),
                   Note='Low-noise dual op-amp on +/-12 V (after D1/D2)'))
        s.add(part(f'C{n}06', 'C', '100n', 'C0603', 0, {'1': '+12V', '2': 'GND'}, ('1', (x + 10.16, 53.34)),
                   text=C_RIGHT, Voltage='50V', Note=f'U{n} V+ (pin 8) decoupling'))
        s.add(part(f'C{n}07', 'C', '100n', 'C0603', 0, {'1': 'GND', '2': '-12V'}, ('2', (x + 10.16, 71.12)),
                   text=C_RIGHT, Voltage='50V', Note=f'U{n} V- (pin 4) decoupling'))
        s.gnd((x + 15.24, 62.23))
    for i, x in enumerate((388.62, 403.86, 419.1), 1):
        s.add(part(f'H{i}', 'MountingHole', 'M3', 'MH', 0, {}, (None, (x, 58.42)),
                   Note='M3 hole for an M3 x 30 F-F hex standoff to the front panel, NPTH, no net'))
    ribbon_headers(s)


def header_pins(s, ref, x, y):
    """Short wire out of every connected header pin: odd pins (left) to the left, even (right) to the
    right; a label or a GND symbol at the wire end. Returns the wires and labels."""
    W, L = [], []
    p = next(q for q in s.parts if q['ref'] == ref)
    for pin, net in p['pins'].items():
        if net is None:
            continue
        px, py = p['pin_xy'][pin]
        end = (r(px - 2.54), py) if int(pin) % 2 else (r(px + 2.54), py)
        W.append([(px, py), end])
        if net == 'GND':
            s.gnd(end, 270 if int(pin) % 2 else 90)
        else:
            L.append((net, end, 180 if int(pin) % 2 else 0))
    return W, L


RIBBON = {}


def ribbon_headers(s):
    """J2 LINE IN (2x8) and J3 LINE OUT (2x5) box headers: ribbon cables to the panel 1/4" jacks.
    J2: pin 2k-1 = jack k tip, pin 2k = jack k sleeve (k = 1..6), 13..16 GND (spare / shield).
    J3: 3 = OUT L tip, 4 = OUT L sleeve, 5 / 6 GND, 7 = OUT R tip, 8 = OUT R sleeve; 1, 2, 9, 10 not
    connected, so a Eurorack 10-pin power cable plugged in by mistake only meets GND / open pins."""
    j2 = {}
    for k in range(1, CHANNELS + 1):
        j2[str(2 * k - 1)], j2[str(2 * k)] = f'IN{k}_TIP', f'IN{k}_SLV'
    for k in range(13, 17):
        j2[str(k)] = 'GND'
    s.add(part('J2', 'Conn_02x08_Odd_Even', 'LINE_IN_2x8', 'IDC16', 0, j2, ('1', (467.36, 40.64)),
               text=((1.27, -12.7), (1.27, 15.24)),
               Note='LINE IN ribbon (16-pin IDC, keyed box header) to the six 1/4" mono panel jacks: '
                    'pin 2k-1 = jack k tip, pin 2k = jack k sleeve; 13-16 GND spare. Not a power header'))
    j3 = {'1': None, '2': None, '3': 'LOL_OUT', '4': 'GND', '5': 'GND', '6': 'GND', '7': 'LOR_OUT', '8': 'GND',
          '9': None, '10': None}
    s.add(part('J3', 'Conn_02x05_Odd_Even', 'LINE_OUT_2x5', 'IDC10', 0, j3, ('1', (523.24, 40.64)),
               text=((1.27, -7.62), (1.27, 12.7)),
               Note='LINE OUT ribbon (10-pin IDC, keyed box header) to the two 1/4" mono panel jacks: '
                    '3 / 4 = OUT L tip / sleeve, 7 / 8 = OUT R tip / sleeve, 5 / 6 GND; 1, 2, 9, 10 open'))
    for ref, x, y in (('J2', 467.36, 40.64), ('J3', 523.24, 40.64)):
        RIBBON[ref] = header_pins(s, ref, x, y)


def channel(s, n, bx, by):
    """One line input. Rows: cold y = by (to the receiver's (-)), hot y = by + 12.7 (to (+)).
    Receiver U{n}A: G = 1 difference amplifier (four 10k), out = hot - cold.
    Gain stage U{n}B: non-inverting, RF 10k; JP{n}01 adds RG1 3.3k, JP{n}02 adds RG2 1.5k."""
    sfx = str(n)
    yc, yh = by, by + 12.7
    W, L = [], []
    # ---- Inputs from the J2 ribbon (labels IN{n}_TIP / IN{n}_SLV), output to the J{n}02 pigtail pads.
    # Sleeve row: the jack sleeve wire is sensed by the receiver (-) and tied to GND through 10R
    # (ground-sense input: a ground-loop voltage between the source and this board is rejected).
    # Tip row: coupling cap -> 10k into (+); 1M bleed on the jack side.
    for row, y, cc, rb, rin, net in (('SLV', yc, f'C{n}02', f'R{n}02', f'R{n}03', 'ACC'),
                                     ('TIP', yh, f'C{n}01', f'R{n}01', f'R{n}05', 'ACH')):
        s.add(part(cc, 'C', '10u', 'C0805', 90, {'1': f'IN{n}_{row}', '2': net + sfx}, ('1', (bx + 8.89, y)),
                   text=H_TEXT, Voltage='25V',
                   Note=f'{row.lower()} input coupling: 1.6 Hz with the 10k receiver input, blocks source DC'))
        if row == 'SLV':
            s.add(part(rb, 'R', '10', 'R0603', 0, {'1': f'IN{n}_{row}', '2': 'GND'}, ('1', (bx + 3.81, y)),
                       text=C_RIGHT, Note='Jack sleeve to GND (ground-sense): the receiver rejects the voltage '
                                          'a ground loop drops across it'))
        else:
            s.add(part(rb, 'R', '1M', 'R0603', 0, {'1': f'IN{n}_{row}', '2': 'GND'}, ('1', (bx + 3.81, y)),
                       text=C_RIGHT, Note=f'tip bleed: holds the jack side of {cc} at 0 V (no plug-in thump)'))
        s.gnd(s.P(rb, '2'))
        W.append([(bx, y), s.P(cc, '1')])
        L.append((f'IN{n}_{row}', (bx, y), 180))
        x1 = s.P(cc, '2')[0] + 7.62
        s.add(part(rin, 'R', '10k', 'R0603', 90,
                   {'1': net + sfx, '2': ('NIA' if row == 'SLV' else 'PIA') + sfx}, ('1', (x1, y)),
                   text=H_TEXT, Note=f'Receiver {row.lower()} input resistor (difference amplifier, 1 %)'))
        W.append([s.P(cc, '2'), s.P(rin, '1')])
        L.append((net + sfx, (s.P(cc, '2')[0] + 1.27, y), 0))
    xr = s.P(f'R{n}03', '2')[0]                 # = R{n}05 pin 2 column
    xp, xfb = xr + 2.54, xr + 5.08
    # ---- Receiver U{n}A (mirror x: (-) on top).
    s.add(part(f'U{n}', 'NE5532', 'NE5532DR', 'SOIC8', 0,
               {'2': 'NIA' + sfx, '3': 'PIA' + sfx, '1': 'BAL' + sfx}, ('2', (xfb + 2.54, yc)),
               unit=1, mirror='x', text=OPAMP_TEXT, Note=f'IN {n} balanced receiver, G = 1'))
    W.append([s.P(f'R{n}03', '2'), s.P(f'U{n}', '2')])
    L.append(('NIA' + sfx, (xr + 1.27, yc), 0))
    # (+) node: R{n}06 || C{n}04 to GND.
    s.add(part(f'R{n}06', 'R', '10k', 'R0603', 0, {'1': 'PIA' + sfx, '2': 'GND'}, ('1', (xp + 2.54, yh)),
               text=C_RIGHT, Note='Receiver (+) leg to GND (difference amplifier, 1 %)'))
    s.gnd(s.P(f'R{n}06', '2'))
    s.add(part(f'C{n}04', 'C', '100p', 'C0603', 0, {'1': 'PIA' + sfx, '2': 'GND'}, ('1', (xp + 12.7, yh)),
               text=C_RIGHT, Voltage='50V', Note='Matches C{n}03 on the (+) leg: RF roll-off, keeps HF CMRR'))
    s.gnd(s.P(f'C{n}04', '2'))
    up = s.P(f'U{n}', '3')
    W += [[s.P(f'R{n}05', '2'), (xp, yh), (xp + 12.7, yh)],
          [(xp, yh), (xp, up[1]), up]]
    L.append(('PIA' + sfx, (xp, up[1] + 2.54), 90))
    # Receiver feedback R{n}04 || C{n}03 above the op-amp.
    out = s.P(f'U{n}', '1')
    xo = out[0] + 2.54
    for ref, sym, val, y, note in ((f'R{n}04', 'R', '10k', yc - 10.16, 'Receiver feedback (1 %)'),
                                   (f'C{n}03', 'C', '100p', yc - 17.78, 'Receiver feedback cap: 159 kHz')):
        extra = {'Voltage': '50V'} if sym == 'C' else {}
        s.add(part(ref, sym, val, 'C0603' if sym == 'C' else 'R0603', 90,
                   {'1': 'NIA' + sfx, '2': 'BAL' + sfx}, ('1', (xfb + 3.81, y)), text=H_TEXT, Note=note, **extra))
        W += [[(xfb, y), s.P(ref, '1')], [s.P(ref, '2'), (xo, y)]]
    W += [[(xfb, yc), (xfb, yc - 17.78)], [(xo, yc - 17.78), (xo, out[1])]]
    # ---- Gain stage U{n}B (no mirror: (+) on top), (+) on the BAL line.
    s.add(part(f'U{n}', 'NE5532', 'NE5532DR', 'SOIC8', 0,
               {'5': 'BAL' + sfx, '6': 'NIB' + sfx, '7': 'AMP' + sfx}, ('5', (xo + 7.62, out[1])),
               unit=2, text=OPAMP_TEXT, Note=f'IN {n} gain stage: x1 / x4.0 / x7.7 / x10.7 by JP{n}01 / JP{n}02'))
    W.append([out, s.P(f'U{n}', '5')])
    L.append(('BAL' + sfx, (xo + 2.54, out[1]), 0))
    nm, ao = s.P(f'U{n}', '6'), s.P(f'U{n}', '7')
    xn, xa = nm[0] - 2.54, ao[0] + 2.54
    W.append([nm, (xn, nm[1]), (xn, yc + 25.4)])
    L.append(('NIB' + sfx, (xn, nm[1] + 2.54), 90))
    for ref, sym, val, y, note in ((f'R{n}07', 'R', RF, yc + 17.78, 'Gain stage feedback RF (1 %)'),
                                   (f'C{n}05', 'C', '100p', yc + 25.4, 'Gain stage feedback cap: 159 kHz with RF')):
        extra = {'Voltage': '50V'} if sym == 'C' else {}
        s.add(part(ref, sym, val, 'C0603' if sym == 'C' else 'R0603', 90,
                   {'1': 'NIB' + sfx, '2': 'AMP' + sfx}, ('1', (xn + 5.08, y)), text=H_TEXT, Note=note, **extra))
        W += [[(xn, y), s.P(ref, '1')], [s.P(ref, '2'), (xa, y)]]
    W += [[(xa, yc + 25.4), (xa, ao[1])]]
    # RG1 + JP{n}01 and RG2 + JP{n}02 from (-) to GND.
    yg = yc + 30.48
    W.append([(xn, yc + 25.4), (xn, yg)])
    for k, (xg, rg) in enumerate(((xn - 12.7, RG1), (xn, RG2)), 1):
        rref, jref, net = f'R{n}0{7 + k}', f'JP{n}0{k}', f'GJ{n}' + 'AB'[k - 1]
        gain = {1: 'x4.0 (+12 dB) alone', 2: 'x7.7 (+18 dB) alone'}[k]
        s.add(part(rref, 'R', rg, 'R0603', 0, {'1': 'NIB' + sfx, '2': net}, ('1', (xg, yg)), text=C_RIGHT,
                   Note=f'Gain resistor {k}, active when JP{n}0{k} is bridged: {gain}; both x10.7 (+20.6 dB)'))
        s.add(part(jref, 'SolderJumper_2_Open', f'GAIN{k}', 'SJ2', 270, {'1': net, '2': 'GND'},
                   ('1', s.P(rref, '2')), text=((3.81, -1.27), (3.81, 1.27)),
                   Note=f'Bridge with solder to add gain ({gain}; both x10.7). Open = x1'))
        s.gnd(s.P(jref, '2'))
        L.append((net, s.P(rref, '2'), 180))
    W.append([(xn - 12.7, yg), (xn, yg)])
    # ---- Output: 1k -> socket.
    s.add(part(f'R{n}10', 'R', '1k', 'R1206', 90, {'1': 'AMP' + sfx, '2': f'OUT{n}'}, ('1', (xa + 5.08, ao[1])),
               text=H_TEXT, Note='Output series resistor: cable capacitance isolation, short-circuit limit '
                                 '(10.5 V / 1k = 10.5 mA, 0.11 W in a 0.25 W 1206)'))
    W.append([ao, s.P(f'R{n}10', '1')])
    L.append(('AMP' + sfx, (xa + 1.27, ao[1]), 0))
    po = s.P(f'R{n}10', '2')
    s.add(part(f'J{n}02', 'Conn_01x02', f'PIGTAIL {n}', 'WIRE2', 0, {'1': f'OUT{n}', '2': 'GND'},
               ('1', (po[0] + 7.62, po[1])), text=((2.54, -3.81), (2.54, 6.35)),
               Note=f'IN {n} at Eurorack level: solder pads for a 3.5 mm patch-cable pigtail (1 = tip / core, '
                    '2 = sleeve / shield) that leaves through the panel slot to a modules/multi-mix input'))
    W.append([po, s.P(f'J{n}02', '1')])
    L.append((f'OUT{n}', (po[0] + 2.54, po[1]), 0))
    g = s.P(f'J{n}02', '2')
    W.append([g, (g[0] - 2.54, g[1])])
    s.gnd((g[0] - 2.54, g[1]))
    return W, L


def line_out(s, side, m, unit, bx, by):
    """Eurorack -> line level, one U7 half. Pigtail J{m}01 (Eurorack signal in) -> R{m}01 68k / R{m}02 33k
    divider (x0.327; JP{m}01 adds R{m}03 10k across R{m}02: x0.101) with C{m}01 100p -> U7 follower
    -> C{m}02 10u -> R{m}04 100R -> LO{side}_OUT (J3 ribbon), R{m}05 100k bleed on the jack side of C{m}02."""
    W, L = [], []
    y, tag = by, side
    pins = {1: ('3', '2', '1'), 2: ('5', '6', '7')}[unit]     # (+), (-), out
    s.add(part(f'J{m}01', 'Conn_01x02', f'PIGTAIL {side}', 'WIRE2', 0, {'1': f'LO{tag}_IN', '2': 'GND'},
               ('1', (bx - 12.7, y)), mirror='y', text=((-2.54, -3.81), (-2.54, 6.35)),
               Note=f'LINE OUT {side} source: solder pads for a 3.5 mm patch-cable pigtail (1 = tip / core, '
                    '2 = sleeve / shield) from a Eurorack output, through the panel slot'))
    g = s.P(f'J{m}01', '2')
    W.append([g, (g[0] + 2.54, g[1])])
    s.gnd((g[0] + 2.54, g[1]))
    s.add(part(f'R{m}01', 'R', '68k', 'R0603', 90, {'1': f'LO{tag}_IN', '2': f'LDIV{tag}'}, ('1', (bx, y)),
               text=H_TEXT, Note='Input divider top: 101k input impedance with R{m}02'.replace('{m}', str(m))))
    W.append([s.P(f'J{m}01', '1'), s.P(f'R{m}01', '1')])
    L.append((f'LO{tag}_IN', (bx - 5.08, y), 0))
    xd = s.P(f'R{m}01', '2')[0]
    xs = [xd + 5.08, xd + 15.24, xd + 25.4]
    s.add(part(f'R{m}02', 'R', '33k', 'R0603', 0, {'1': f'LDIV{tag}', '2': 'GND'}, ('1', (xs[0], y + 3.81)),
               text=C_RIGHT, Note='Input divider bottom: x0.327 (10 Vpp Eurorack -> 3.3 Vpp, about +3.5 dBu)'))
    s.gnd(s.P(f'R{m}02', '2'))
    s.add(part(f'C{m}01', 'C', '100p', 'C0603', 0, {'1': f'LDIV{tag}', '2': 'GND'}, ('1', (xs[1], y + 3.81)),
               text=C_RIGHT, Voltage='50V', Note='RF filter at the follower input: 72 kHz with the 22k divider'))
    s.gnd(s.P(f'C{m}01', '2'))
    s.add(part(f'R{m}03', 'R', '10k', 'R0603', 0, {'1': f'LDIV{tag}', '2': f'LJ{tag}'}, ('1', (xs[2], y + 3.81)),
               text=C_RIGHT, Note=f'Consumer level, active when JP{m}01 is bridged: x0.101 (10 Vpp -> 1 Vpp, about -9 dBV)'))
    s.add(part(f'JP{m}01', 'SolderJumper_2_Open', 'LEVEL', 'SJ2', 270, {'1': f'LJ{tag}', '2': 'GND'},
               ('1', s.P(f'R{m}03', '2')), text=((3.81, -1.27), (3.81, 1.27)),
               Note='Bridge with solder for consumer (-10 dBV) line level; open = pro (+4 dBu) level'))
    s.gnd(s.P(f'JP{m}01', '2'))
    L.append((f'LJ{tag}', s.P(f'R{m}03', '2'), 180))
    xu = xs[2] + 7.62
    s.add(part('U7', 'NE5532', 'NE5532DR', 'SOIC8', 0,
               {pins[0]: f'LDIV{tag}', pins[1]: f'LAMP{tag}', pins[2]: f'LAMP{tag}'}, (pins[0], (xu, y)),
               unit=unit, text=OPAMP_TEXT, Note=f'LINE OUT {side} unity-gain buffer'))
    W.append([s.P(f'R{m}01', '2'), (xu, y)])
    for x in xs:
        W.append([(x, y), (x, y + 3.81)])
    L.append((f'LDIV{tag}', (xd + 2.54, y), 0))
    neg, out = s.P('U7', pins[1]), s.P('U7', pins[2])
    xo = out[0] + 2.54
    W += [[neg, (neg[0] - 2.54, neg[1]), (neg[0] - 2.54, neg[1] + 5.08), (xo, neg[1] + 5.08), (xo, out[1])],
          [out, (xo, out[1])]]
    s.add(part(f'C{m}02', 'C', '10u', 'C0805', 90, {'1': f'LAMP{tag}', '2': f'LAC{tag}'}, ('1', (xo + 5.08, out[1])),
               text=H_TEXT, Voltage='25V', Note='Output DC block: 1.6 Hz into a 10k line input'))
    W.append([(xo, out[1]), s.P(f'C{m}02', '1')])
    L.append((f'LAMP{tag}', (xo, out[1]), 0))
    xc = s.P(f'C{m}02', '2')[0] + 5.08
    s.add(part(f'R{m}05', 'R', '100k', 'R0603', 0, {'1': f'LAC{tag}', '2': 'GND'}, ('1', (xc, out[1] + 3.81)),
               text=C_RIGHT, Note='Bleed: holds the jack side of the output cap at 0 V'))
    s.gnd(s.P(f'R{m}05', '2'))
    s.add(part(f'R{m}04', 'R', '100', 'R1206', 90, {'1': f'LAC{tag}', '2': f'LO{tag}_OUT'},
               ('1', (xc + 5.08, out[1])), text=H_TEXT,
               Note='Output build-out 1206: cable capacitance isolation; a shorted output (NE5532 limit ~40 mA) '
                    'drops <= 0.07 W average in it (0.25 W part)'))
    W += [[s.P(f'C{m}02', '2'), s.P(f'R{m}04', '1')], [(xc, out[1]), (xc, out[1] + 3.81)]]
    L.append((f'LAC{tag}', (xc, out[1]), 0))
    po = s.P(f'R{m}04', '2')
    W.append([po, (po[0] + 2.54, po[1])])
    L.append((f'LO{tag}_OUT', (po[0] + 2.54, po[1]), 0))
    return W, L


def circuit(lib_syms):
    s = Sheet(lib_syms)
    power(s)
    W, L = [], []
    for ref in ('J2', 'J3'):
        W += RIBBON[ref][0]
        L += RIBBON[ref][1]
    for n in range(1, CHANNELS + 1):
        w, l = channel(s, n, BX[(n - 1) % 3], BY[(n - 1) // 3])
        W += w
        L += l
    for (side, m, unit), bx in zip(LINE_OUTS, (88.9, 279.4)):
        w, l = line_out(s, side, m, unit, bx, 355.6)
        W += w
        L += l
    W += power_wiring()
    for p in s.parts:
        if not p['ref'].startswith('#'):
            p['fields'].update(SOURCING.get((p['sym'], p['value'], p['fp']), {}))
    W = [[(r(x), r(y)) for x, y in line] for line in W]
    L = [(nm, (r(x), r(y)), a) for nm, (x, y), a in L]
    L += [('+12V_IN', (40.64, 45.72), 0), ('-12V_IN', (40.64, 71.12), 0)]
    return s.parts, [(a, b) for line in W for a, b in zip(line, line[1:])], L


def power_wiring():
    """modules/line-in power entry, rails extended over the six op-amp power units."""
    w = []
    for x0, x1, xg in ((38.1, 35.56, 33.02), (50.8, 53.34, 55.88)):
        w += [[(x0, yy), (x1, yy)] for yy in (55.88, 58.42, 60.96)]
        w += [[(x1, 55.88), (x1, 60.96)], [(x1, 59.69), (xg, 59.69)]]
    w += [[(38.1, 53.34), (30.48, 53.34), (30.48, 45.72), (67.31, 45.72)],
          [(50.8, 53.34), (60.96, 53.34), (60.96, 45.72)],
          [(38.1, 63.5), (30.48, 63.5), (30.48, 71.12), (67.31, 71.12)],
          [(50.8, 63.5), (60.96, 63.5), (60.96, 71.12)]]
    xe = OPAMP_X0 + (OPAMPS - 1) * OPAMP_DX + 10.16
    w += [[(74.93, 45.72), (xe, 45.72)], [(74.93, 71.12), (xe, 71.12)],
          [(86.36, 53.34), (86.36, 63.5)], [(86.36, 58.42), (91.44, 58.42)]]
    for n in range(OPAMPS):
        x = OPAMP_X0 + n * OPAMP_DX
        xc = x + 10.16
        w += [[(xc, 45.72), (xc, 53.34)], [(xc, 60.96), (xc, 63.5)], [(xc, 62.23), (xc + 5.08, 62.23)],
              [(x - 2.54, 45.72), (x - 2.54, 50.8)], [(x - 2.54, 66.04), (x - 2.54, 71.12)]]
    return w


# Reference / value text offsets from the symbol origin (default: just above/below).
TEXT_AT = {
    'PWR_FLAG': ((0, -5.08), (0, -2.54)),
    '+12V': ((0, -6.35), (0, -3.81)),
    '-12V': ((0, 6.35), (0, 3.81)),
}
SHOW_VALUE = {'+12V', '-12V'}

TEXTS = [
    ((20.32, 20.32), 'BIG MODULAR LINE IN 6 - S2 schematic: 12HP module, six 1/4" mono line inputs to Eurorack level '
                     'and two Eurorack-to-line outputs. Panel jacks on ribbons (J2 16-pin, J3 10-pin); Eurorack side '
                     'on eight 3.5 mm patch-cable pigtails through the panel slot. Circuit intent: docs/research.md', 2.0),
    ((20.32, 30.48), 'POWER: Eurorack +12V / -12V (keyed 10-pin box header) -> B5819W per rail -> +12V / -12V '
                     '(about +/-11.6 V). C1/C2 10u bulk, Cn06/Cn07 100n at every op-amp supply pin (U1..U7).', 1.4),
    ((20.32, 86.36), 'PWR_FLAG: #FLG01 marks the Eurorack GND; #FLG02/#FLG03 mark the +12V/-12V rails, '
                     'fed from the header only through D1/D2, which ERC cannot see through.', 1.1),
    ((444.5, 86.36), 'J2 / J3: shrouded (keyed) box headers for the jack ribbons, not power. J3 pins 1, 2, 9, 10 open\n'
                     'and 3..8 signal / GND only, so a 10-pin power cable on J3 meets GND or nothing.', 1.1),
    ((20.32, 304.8), 'CHANNEL n (1..6): J2 tip -> 10u + 1M bleed -> (+); J2 sleeve wire -> 10u -> (-), and 10R to GND at '
                      'the board (ground-sense input). Un A difference amplifier (four 10k, 100p across the feedback and '
                      'the (+) leg): out = tip - sleeve, G = 1, so a ground-loop voltage between source and Eurorack is rejected.\n'
                      'Un B non-inverting gain stage, RF 10k || 100p: JPn01 bridged adds RG1 3.3k, JPn02 bridged adds RG2 1.5k.\n'
                      'Gain: both open x1 (0 dB, +4 dBu pro line / hot sources) | JPn01 x4.0 (+12 dB, consumer gear at '
                      'full volume, ~1 Vrms) | JPn02 x7.7 (+18 dB) | both x10.7 (+20.6 dB, -10 dBV consumer nominal '
                      '-> ~10 Vpp).\n'
                      'Rn10 1k -> Jn02 pigtail pads (1 = tip, 2 = sleeve) -> modules/multi-mix input (100k, AC-coupled, '
                      '+/-7.07 V full scale: 10 Vpp = -3 dBFS).', 1.4),
    ((20.32, 337.82), 'LINE OUT L / R: J701 / J801 pigtail (Eurorack signal) -> 68k / 33k divider (101k in) -> U7 follower '
                      '-> 10u -> 100R -> J3 ribbon -> 1/4" mono jack. Open: x0.327, 10 Vpp -> 3.3 Vpp (about +3.5 dBu, pro). '
                      'JP701 / JP801 bridged add 10k across the 33k: x0.101, 10 Vpp -> 1 Vpp (about -9 dBV, consumer).', 1.4),
]


def uid(key):
    return str(uuid.uuid5(uuid.NAMESPACE_URL, f'big-modular/{PROJECT}/schematic/' + key))


def stock_symbol(lib, name):
    tree = parse((STOCK / f'{lib}.kicad_sym').read_text())
    syms = {s[1]: s for s in nodes(tree, 'symbol')}
    sym = copy.deepcopy(syms[name])
    ext = one(sym, 'extends')
    if ext:  # flatten: parent body/pins, child properties
        parent = copy.deepcopy(syms[ext[1]])
        props = {p[1]: p for p in nodes(sym, 'property')}
        for i, item in enumerate(parent):
            if isinstance(item, list) and item[0] == 'property' and item[1] in props:
                parent[i] = props.pop(item[1])
            elif isinstance(item, list) and item[0] == 'symbol':
                item[1] = item[1].replace(ext[1], name, 1)
        parent[1] = name
        insert = max(i for i, item in enumerate(parent) if isinstance(item, list) and item[0] == 'property') + 1
        parent[insert:insert] = list(props.values())
        sym = parent
    return sym, (STOCK / f'{lib}.kicad_sym'), ext[1] if ext else None


def pin_table(sym, unit):
    """Pins of one unit: sub-symbols NAME_<unit>_<style>, plus the common NAME_0_<style>."""
    out = {}
    for sub in nodes(sym, 'symbol'):
        u = int(sub[1].rsplit('_', 2)[1])
        if u not in (0, unit):
            continue
        for p in walk(sub, 'pin'):
            at = one(p, 'at')
            out[one(p, 'number')[1]] = (float(at[1]), float(at[2]), float(at[3]), p[1])
    return out


def on_seg(pt, a, b):
    """pt strictly inside the axis-aligned segment a-b."""
    (x, y), (x1, y1), (x2, y2) = pt, a, b
    if x1 == x2 == x:
        return min(y1, y2) < y < max(y1, y2)
    if y1 == y2 == y:
        return min(x1, x2) < x < max(x1, x2)
    return False


def split(segs, points):
    """Split segments at any wire end, pin or label lying strictly inside them."""
    for a, b in segs:
        assert a[0] == b[0] or a[1] == b[1], ('diagonal wire', a, b)
        assert a != b, ('zero-length wire', a)
    out = list(segs)
    for pt in points:
        nxt = []
        for a, b in out:
            nxt += [(a, pt), (pt, b)] if on_seg(pt, a, b) else [(a, b)]
        out = nxt
    return out


def netlist_nets(sch):
    """{net name: {ref/pin}} from the native kicad-cli netlist, power/flag refs dropped."""
    tmp = MODULE / 'research' / 'schematic-netlist.net'
    tmp.parent.mkdir(exist_ok=True)
    subprocess.run(['kicad-cli', 'sch', 'export', 'netlist', '-o', str(tmp), str(sch)], check=True,
                   stdout=subprocess.DEVNULL)
    out = {}
    for net in walk(parse(tmp.read_text()), 'net'):
        refs = {f"{one(nd, 'ref')[1]}/{one(nd, 'pin')[1]}" for nd in nodes(net, 'node')
                if not one(nd, 'ref')[1].startswith('#')}
        if refs:
            out[one(net, 'name')[1].lstrip('/')] = refs
    return out


def build():
    lib_syms, sources = {}, {}
    for key, (lib, name) in SYMBOLS.items():
        sym, src, parent = stock_symbol(lib, name)
        edit = None
        if key in FILTER_EDITS:
            prop = next(pp for pp in nodes(sym, 'property') if pp[1] == 'ki_fp_filters')
            edit = f'ki_fp_filters {prop[2]!r} -> {FILTER_EDITS[key]!r}'
            prop[2] = FILTER_EDITS[key]
        lib_syms[key] = sym
        sources[key] = {'library': f'{lib}:{name}', 'source': str(src),
                        'source_sha256': hashlib.sha256(src.read_bytes()).hexdigest(),
                        'flattened_from': parent, 'edits': edit}
    stock_header = parse((STOCK / 'Device.kicad_sym').read_text())
    lib = [atom('kicad_symbol_lib'), one(stock_header, 'version'),
           [atom('generator'), 'kicad_symbol_editor'], [atom('generator_version'), '10.0']]
    lib += [copy.deepcopy(lib_syms[k]) for k in sorted(lib_syms)]
    (HW / f'{LIBNAME}.kicad_sym').write_text(dump(lib) + '\n')
    (HW / 'sym-lib-table').write_text(
        f'(sym_lib_table (version 7) (lib (name "{LIBNAME}") (type "KiCad") (uri "${{KIPRJMOD}}/{LIBNAME}.kicad_sym") '
        '(options "") (descr "LINE IN 6 pinned stock symbols; see tools/build_schematic.py")))\n')

    root = uid('root')
    q = json.dumps
    sch = parse(f'''(kicad_sch (version 20260306) (generator "eeschema") (generator_version "10.0")
      (uuid {q(root)}) (paper "A2")
      (title_block (title "Big Modular - LINE IN 6") (rev "S2") (company "Big Modular")
        (comment 1 "S2 - 12HP: six 1/4 inch line inputs to Eurorack level, two Eurorack-to-line outputs - not released")
        (comment 2 "Circuit intent: docs/research.md"))
      (lib_symbols))''')
    embedded = one(sch, 'lib_symbols')
    for k in sorted(lib_syms):
        s = copy.deepcopy(lib_syms[k])
        s[1] = f'{LIBNAME}:' + k
        embedded.append(s)

    parts, segs, labels = circuit(lib_syms)
    items, nets, pin_pts = [], {}, []
    for p in parts:
        sym = lib_syms[p['sym']]
        unit = p['unit']
        pins = pin_table(sym, unit)
        assert set(p['pins']) == set(pins), (p['ref'], unit, sorted(pins), sorted(p['pins']))
        x, y = p['at']
        is_flag = p['ref'].startswith('#')
        dr, dv = p['text'] or TEXT_AT.get(p['ref'], TEXT_AT.get(p['sym'], ((0, -3.81), (0, 3.81))))
        props = [('Reference', p['ref'], (x + dr[0], y + dr[1]), is_flag),
                 ('Value', p['value'], (x + dv[0], y + dv[1]), is_flag and p['sym'] not in SHOW_VALUE),
                 ('Footprint', f"{LIBNAME}:{FP[p['fp']]}" if p['fp'] else '', (x, y), True),
                 ('Datasheet', next((pp[2] for pp in nodes(sym, 'property') if pp[1] == 'Datasheet'), ''), (x, y), True),
                 ('Description', next((pp[2] for pp in nodes(sym, 'property') if pp[1] == 'Description'), ''), (x, y), True)]
        props += [(k, v, (x, y), True) for k, v in p['fields'].items()]
        fang = 90 if p['rot'] in (90, 270) else 0
        key = p['ref'] if unit == 1 else f"{p['ref']}/u{unit}"
        bare = p['sym'] in NOT_ASSEMBLED_SYMS
        node = [atom('symbol'), [atom('lib_id'), f'{LIBNAME}:' + p['sym']], [atom('at'), x, y, p['rot']]]
        if p['mirror']:
            node.append([atom('mirror'), atom(p['mirror'])])
        node += [[atom('unit'), unit], [atom('exclude_from_sim'), atom('no')],
                 [atom('in_bom'), atom('no' if is_flag or bare else 'yes')],
                 [atom('on_board'), atom('no' if is_flag else 'yes')],
                 [atom('in_pos_files'), atom('no' if is_flag or bare else 'yes')], [atom('dnp'), atom('no')],
                 [atom('uuid'), uid('sym/' + key)]]
        for name, value, (px, py), hide in props:
            prop = [atom('property'), name, value, [atom('at'), r(px), r(py), fang],
                    [atom('effects'), [atom('font'), [atom('size'), 1.27, 1.27]]]]
            if hide:
                prop[-1].append([atom('hide'), atom('yes')])
            node.append(prop)
        node += [[atom('pin'), n, [atom('uuid'), uid(f"pin/{key}/{n}")]] for n in sorted(pins)]
        node.append([atom('instances'), [atom('project'), PROJECT,
                     [atom('path'), '/' + root, [atom('reference'), p['ref']], [atom('unit'), unit]]]])
        items.append(node)
        for n, net in sorted(p['pins'].items()):
            ex, ey = p['pin_xy'][n]
            pin_pts.append((ex, ey))
            if net is None:
                items.append([atom('no_connect'), [atom('at'), ex, ey], [atom('uuid'), uid(f"nc/{p['ref']}/{n}")]])
            elif not is_flag:
                nets.setdefault(net, set()).add(f"{p['ref']}/{n}")
    ends = [pt for seg in segs for pt in seg]
    segs = split(segs, ends + pin_pts + [at for _, at, _ in labels])
    segs = sorted(set(segs))
    degree = {}
    for pt in [pt for seg in segs for pt in seg] + pin_pts:
        degree[pt] = degree.get(pt, 0) + 1
    for a, b in segs:
        items.append([atom('wire'), [atom('pts'), [atom('xy'), *a], [atom('xy'), *b]],
                      [atom('stroke'), [atom('width'), 0], [atom('type'), atom('default')]],
                      [atom('uuid'), uid(f'wire/{a}/{b}')]])
    for pt in sorted(pt for pt, k in degree.items() if k >= 3):
        items.append([atom('junction'), [atom('at'), *pt], [atom('diameter'), 0],
                      [atom('color'), 0, 0, 0, 0], [atom('uuid'), uid(f'junction/{pt}')]])
    for net, (lx, ly), ang in labels:
        items.append([atom('label'), net, [atom('at'), lx, ly, ang],
                      [atom('effects'), [atom('font'), [atom('size'), 1.27, 1.27]],
                       [atom('justify'), atom('right' if ang == 180 else 'left'), atom('bottom')]],
                      [atom('uuid'), uid(f'label/{net}/{lx}/{ly}')]])
    single = {n: k for n, k in nets.items() if len(k) < 2}
    assert not single, f'single-pin nets: {single}'
    for i, ((x, y), s, size) in enumerate(TEXTS):
        items.append([atom('text'), s, [atom('exclude_from_sim'), atom('no')], [atom('at'), x, y, 0],
                      [atom('effects'), [atom('font'), [atom('size'), size, size]], [atom('justify'), atom('left')]],
                      [atom('uuid'), uid(f'text/{i}')]])
    sch += items
    sch.append([atom('sheet_instances'), [atom('path'), '/', [atom('page'), '1']]])
    sch.append([atom('embedded_fonts'), atom('no')])
    out = HW / f'{PROJECT}.kicad_sch'
    out.write_text(dump(sch) + '\n')
    subprocess.run(['kicad-cli', 'sch', 'upgrade', '--force', str(out)], check=True,
                   stdout=subprocess.DEVNULL)
    (MODULE / 'docs/schematic-symbols.json').write_text(json.dumps(
        {'note': f'Pinned stock KiCad 10 symbols in hardware/{LIBNAME}.kicad_sym (generated by tools/build_schematic.py)',
         'symbols': sources}, indent=2) + '\n')
    native = netlist_nets(out)
    native = {n: k for n, k in native.items() if not n.startswith('unconnected-')}
    assert native == nets, ('native netlist differs from circuit()',
                            {n: (native.get(n), nets.get(n)) for n in set(native) | set(nets)
                             if native.get(n) != nets.get(n)})
    print(out, f'{len(nets)} nets, native netlist equals circuit()')


if __name__ == '__main__':
    build()
