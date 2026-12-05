"""Generate the LINE IN 6 board (placement, nets, outline, holes) from the native schematic netlist.

Run from modules/line-in-6 with KiCad's Python (pcbnew 10), after tools/build_schematic.py:
  python3 -B tools/build_layout.py

Writes hardware/line-in-6.kicad_pcb: P2 placement with schematic nets, no copper. The
routing is drawn afterwards by tools/route.py (manual, batch by batch). Re-running this
script discards the routing; once the board is accepted the native PCB is the source of
truth (see Code.md).

P2 (S2, 12HP module): 58 x 100 mm, 2 layers, every part on F. The board stands 30 mm behind
the 12HP panel on three M3 x 30 F-F hex standoffs with its F side facing back (away from the
panel), so the F view is the panel front view mirrored left to right. Pigtail pads along the
top edge (behind the panel cable slot), six input rows (top row = IN6, bottom row = IN1) at a
12 mm pitch, out bus right of the rows, the line-out group / power entry / power header in the
right column, the two jack-ribbon box headers (J2 LINE IN 16-pin, J3 LINE OUT 10-pin) along
the bottom edge (ribbons fold round the bottom edge to the jacks). Input lines run from J2 up
a B.Cu lane along the left edge. docs/geometry.json records the result.
"""
import hashlib
import json
import os
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

import pcbnew

MODULE = Path(__file__).resolve().parents[1]
LIBNAME = 'LineIn6'
LIB = MODULE / f'hardware/{LIBNAME}.pretty'
PCB = MODULE / 'hardware/line-in-6.kicad_pcb'
IO = pcbnew.PCB_IO_MGR.FindPlugin(pcbnew.PCB_IO_MGR.KICAD_SEXP)
OX, OY = 100.0, 50.0                       # KiCad origin of the board's top-left corner
W, H = 44.0, 110.0                         # x = across the board (0 deep edge .. 44 panel edge), y = down the panel
CHANNELS = 6
ROW0, PITCH = 33.4, 12.2                   # IN1 row centre (top row), row pitch
HOLES = [(39.5, 4.5), (6.0, 39.0), (39.5, 105.5)]   # M3 (H1..H3) into the printed backer's heat-set inserts

# 12HP front panel (front view, origin top-left, Y down). P3: the board stands on edge at the right
# side of the module, at right angles to the panel, its F side facing the jacks (-X). Board x runs
# away from the panel: x = 44 is the front edge, 1.0 mm behind the panel rear; board y runs down the
# panel from panel Y 9.0. So board (x, y) is panel (X = BOARD_F_X, Y = 9.0 + y) at a depth of
# 45.0 - x behind the panel rear.
PANEL_W, PANEL_H, HP, PANEL_T = 60.6, 128.5, 12, 1.6
BOARD_Y0, BOARD_GAP = 9.0, 1.0                     # board top at panel Y 9.0, front edge 1.0 mm behind the panel
BOARD_F_X = 55.2                                   # panel X of the board's F face (B face 56.8)
RAIL_HOLES = [(12.58, 3.0), (53.22, 3.0), (12.58, 125.5), (53.22, 125.5)]
RAIL_CLEAR_Y = (8.0, 120.5)
JACK_D = 9.7                                       # 3/8" (9.53 mm) bushing of the Switchcraft #11 style mono jack
JACK_NUT_R = 7.35                                  # 1/2" hex nut across corners / 2
JACK_FRAME_R = 9.5                                 # 3/4" frame / lug width / 2, behind the panel
JACK_DEPTH = 27.0                                  # behind the panel rear (1-5/16" overall - 1/4" thread)
JACK_COLS, JACK_ROWS = (13.5, 37.5), (36.5, 59.5, 82.5, 105.5)
JACKS = {'IN1': (13.5, 36.5), 'IN2': (37.5, 36.5), 'IN3': (13.5, 59.5), 'IN4': (37.5, 59.5),
         'IN5': (13.5, 82.5), 'IN6': (37.5, 82.5), 'OUT L': (13.5, 105.5), 'OUT R': (37.5, 105.5)}
SLOT = {'XY': (27.0, 16.0), 'size_mm': (46.0, 13.0)}  # pigtail slot, obround: a 3.5 mm plug passes
BACKER = {'plate_t_mm': 2.4, 'land_t_mm': 1.2, 'rib_depth_mm': 10.0}


def depth(x):
    """Board x -> depth behind the panel rear."""
    return round(BOARD_GAP + W - x, 3)


def panel_y(y):
    return round(BOARD_Y0 + y, 3)


PANEL_LABELS = [('LINE IN 6', (30.3, 6.2), 2.5), ('L  R  1  2  3  4  5  6', (27.0, 25.4), 1.4)] + \
    [(k, (x, y + 10.5), 1.8) for k, (x, y) in JACKS.items()]


def row_y(n):
    """Channel n (1..6) row centre: IN1 on top."""
    return ROW0 + (n - 1) * PITCH


# Channel row template: ref suffix -> (x, dy, (pad, side)). Flow from the deep edge (inputs from the
# J2 lane vias at X 14.15) to the panel edge (1k output, out bus at X 38.5..40.75).
ROW = {
    'R{n}02': (13.7, -1.9, ('1', 'B')),          # sleeve 10R to GND
    'R{n}01': (13.7, 3.9, ('1', 'T')),           # tip bleed 1M
    'C{n}02': (16.5, 0.0, ('1', 'L')),           # sleeve coupling
    'C{n}01': (16.5, 2.54, ('1', 'L')),          # tip coupling
    'R{n}03': (19.8, 0.0, ('1', 'L')),           # sleeve -> (-)
    'R{n}05': (19.8, 2.54, ('1', 'L')),          # tip -> (+)
    'R{n}04': (21.3, -2.6, ('1', 'L')),          # receiver feedback
    'C{n}03': (21.3, -4.3, ('1', 'L')),
    'R{n}06': (22.15, 4.85, ('1', 'T')),         # (+) leg to GND
    'C{n}04': (23.75, 4.85, ('1', 'T')),
    'U{n}': (26.6, 0.0, ('1', 'L')),
    'C{n}07': (26.8, 3.55, ('2', 'L')),          # -12 V decoupling below pin 4
    'C{n}06': (29.6, -3.55, ('1', 'L')),         # +12 V decoupling above pin 8
    'R{n}07': (31.2, 0.0, ('1', 'B')),           # RF
    'C{n}05': (32.85, 0.0, ('1', 'B')),          # CF
    'R{n}08': (32.5, 3.0, ('1', 'L')),           # RG1
    'JP{n}01': (35.8, 3.0, ('1', 'L')),
    'R{n}09': (32.5, 5.2, ('1', 'L')),           # RG2
    'JP{n}02': (35.8, 5.6, ('1', 'L')),
    'R{n}10': (33.8, -4.0, ('1', 'L')),          # output 1k
}

# Pigtail pads along the top edge, pad 1 (signal) at Y 7.8, pad 2 (GND) at Y 3.0; deep -> front:
# L R 1 2 3 4 5 6 (the order the cables are dressed through the panel slot, left to right).
PIG_X0, PIG_PITCH, PIG_Y1 = 2.9, 3.4, 7.8
PIG_ORDER = ['J701', 'J801'] + [f'J{n}02' for n in range(1, CHANNELS + 1)]
PIGTAILS = {ref: round(PIG_X0 + i * PIG_PITCH, 3) for i, ref in enumerate(PIG_ORDER)}

# Line-out group (U7) between the pigtail band and the IN1 row. (x, y, (pad, side)).
LINE_OUT = {
    'U7': (25.0, 20.4, ('1', 'R')),             # rot 180: L half (pins 5-7) on the left column, R half on the right
    'R701': (14.0, 15.0, ('1', 'L')), 'R702': (17.5, 15.0, ('1', 'L')), 'C701': (15.75, 17.3, ('1', 'T')),
    'R703': (17.5, 17.3, ('1', 'T')), 'JP701': (17.5, 21.0, ('1', 'T')),
    'C702': (20.2, 22.2, ('1', 'T')), 'R705': (20.2, 25.6, ('1', 'T')), 'R704': (16.2, 24.4, ('1', 'R')),
    'R801': (31.0, 14.2, ('1', 'L')), 'R802': (34.5, 14.2, ('1', 'L')), 'C801': (32.75, 16.5, ('1', 'T')),
    'R803': (34.5, 16.5, ('1', 'T')), 'JP801': (34.5, 20.2, ('1', 'T')),
    'C802': (31.0, 22.4, ('1', 'L')), 'R805': (33.6, 25.0, ('1', 'T')), 'R804': (28.6, 25.4, ('1', 'R')),
    'C706': (24.6, 24.0, ('1', 'L')),           # U7 +12 V decoupling below pin 8
    'C707': (26.0, 16.4, ('2', 'R')),           # U7 -12 V decoupling above pin 4
}
POWER = {
    'D1': (4.0, 98.6, ('2', 'L')),               # anode (+12V_IN) left, cathode (+12V) right
    'C1': (8.9, 98.6, ('1', 'L')),               # +12V left, GND right
    'D2': (4.0, 102.4, ('1', 'L')),              # cathode (-12V_IN) left, anode (-12V) right
    'C2': (8.9, 102.4, ('2', 'L')),              # -12V left, GND right
}
J3_PIN1 = (4.75, 18.645)       # rot 0: odd pins at X 4.75, courtyard Y 13.0 .. 34.45
J2_PIN1 = (4.75, 48.645)       # rot 0: courtyard Y 43.0 .. 72.07
J1_PIN1 = (4.75, 80.145)       # rot 0: pin 1 (-12 V) on top, +12 V pins 9/10 at the bottom; courtyard 74.5 .. 95.95

SILK = [  # F.SilkS texts (x, y, text, size)
    (24.0, 103.4, 'LINE IN 6  S2/R3', 0.8),
    (24.0, 105.0, 'GAIN A +12dB  B +18dB  A+B +20.6dB', 0.8),
    (24.0, 106.6, 'J2 LINE IN 1 = IN1 TIP  NOT POWER', 0.8),
    (24.0, 108.2, 'J3 LINE OUT 3 L, 7 R  NOT POWER', 0.8),
    (6.0, 12.4, 'J3 OUT 3L 7R', 0.8),
    (3.0, 73.6, '-12V', 0.8),
    (27.0, 12.9, 'LVL bridged = -10dBV', 0.8), (14.6, 21.0, 'L', 0.8), (36.6, 20.2, 'R', 0.8),
] + [(x, 9.8, ('L' if r == 'J701' else 'R' if r == 'J801' else r[1]), 0.8) for r, x in PIGTAILS.items()] \
  + [(37.6, row_y(n) + 1.6, 'A', 0.8) for n in range(1, CHANNELS + 1)] \
  + [(37.6, row_y(n) + 6.6, 'B', 0.8) for n in range(1, CHANNELS + 1)]


def pt(x, y):
    return pcbnew.VECTOR2I(pcbnew.FromMM(OX + x), pcbnew.FromMM(OY + y))


def mm_xy(v):
    return round(pcbnew.ToMM(v.x) - OX, 4), round(pcbnew.ToMM(v.y) - OY, 4)


def schematic_netlist():
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / 'n.xml'
        subprocess.run(['kicad-cli', 'sch', 'export', 'netlist', '--format', 'kicadxml', '-o', str(out),
                        str(MODULE / 'hardware/line-in-6.kicad_sch')], check=True, stdout=subprocess.DEVNULL)
        root = ET.parse(out).getroot()
    comps = {}
    for c in root.find('components'):
        fields = {f.get('name'): f.text or '' for f in c.find('fields') if f.get('name') not in ('Footprint',)}
        props = {p.get('name'): p.get('value') for p in c.findall('property')}
        comps[c.get('ref')] = {'value': c.findtext('value'), 'footprint': c.findtext('footprint'),
                               'uuid': c.findtext('tstamps').split()[0], 'fields': fields, 'props': props}
    nets = {n.get('name'): [(d.get('ref'), d.get('pin')) for d in n.findall('node')]
            for n in root.find('nets')}
    return comps, nets


MODEL_VARS = {'KICAD10_3DMODEL_DIR': '/usr/share/kicad/3dmodels', 'KIPRJMOD': str(MODULE / 'hardware')}


def vendor_model(token):
    """Copy a footprint's model into hardware/_kicad_models/<sha256>/ and return its ${KIPRJMOD} token."""
    path = token
    for var, val in MODEL_VARS.items():
        path = path.replace('${%s}' % var, os.environ.get(var, val))
    src = Path(path)
    if src.suffix.lower() == '.wrl' and not src.is_file():
        src = src.with_suffix('.step')
    if not src.is_file():
        step = src.with_suffix('.step')
        if not step.is_file():
            assert 'Connector_Wire.3dshapes/SolderWire' in token, f'missing 3D model {token}'
            return None
        src = step
    digest = hashlib.sha256(src.read_bytes()).hexdigest()
    dest = MODULE / 'hardware/_kicad_models' / digest / src.name
    if not dest.is_file():
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dest)
    return '${KIPRJMOD}/_kicad_models/%s/%s' % (digest, src.name)


def pad_xy(fp, num):
    pads = [p for p in fp.Pads() if p.GetNumber() == num]
    assert pads, (fp.GetReference(), num)
    return mm_xy(pads[0].GetPosition())


def place(board, ref, comp):
    lib, name = comp['footprint'].split(':')
    assert lib == LIBNAME, (ref, comp['footprint'])
    fp = IO.FootprintLoad(str(LIB), name)
    fp.SetFPID(pcbnew.LIB_ID(LIBNAME, name))
    fp.SetReference(ref)
    fp.SetValue(comp['value'])
    fp.SetPath(pcbnew.KIID_PATH('/' + comp['uuid']))
    fp.SetSheetname('/')
    fp.SetSheetfile('line-in-6.kicad_sch')
    for key, val in comp['fields'].items():
        fp.SetField(key, val)
        fp.GetField(key).SetVisible(False)
    if ref.startswith('JP') or name.startswith('SolderWire'):
        fp.SetExcludedFromBOM(True)
        fp.SetExcludedFromPosFiles(True)
    board.Add(fp)
    fp.thisown = 0
    # Designators on F.Fab: the dense rows leave no clean silk room (labels: SILK + row legends).
    fp.Reference().SetLayer(pcbnew.F_Fab)
    fp.Value().SetLayer(pcbnew.F_Fab)
    models = fp.Models()
    drop = []
    for i in range(len(models)):
        token = vendor_model(models[i].m_Filename)
        if token is None:          # KiCad ships no model for this footprint (SolderWire pads)
            drop.append(i)
        else:
            models[i].m_Filename = token     # edited in place: clearing the vector would drop every model
    for i in reversed(drop):
        del models[i]
    return fp


def orient(fp, x, y, pad, side):
    """Centre the footprint at (x, y) and rotate it so `pad` sits on `side`."""
    want = {'L': (-1, 0), 'R': (1, 0), 'T': (0, -1), 'B': (0, 1)}[side]
    for rot in (0, 90, 180, 270):
        fp.SetOrientationDegrees(rot)
        fp.SetPosition(pt(x, y))
        px, py = pad_xy(fp, pad)
        dx, dy = px - x, py - y
        if (dx * want[0] + dy * want[1]) > 0.3:
            return
    raise AssertionError((fp.GetReference(), pad, side))


def text(board, s, x, y, size, layer=pcbnew.F_SilkS):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(s)
    t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(pcbnew.FromMM(size), pcbnew.FromMM(size)))
    t.SetTextThickness(pcbnew.FromMM(max(0.15, size * 0.15)))
    t.SetPosition(pt(x, y))
    board.Add(t)
    t.thisown = 0


def hole(board, ref, comp, x, y):
    fp = place(board, ref, comp)
    fp.Reference().SetVisible(False)
    fp.Value().SetVisible(False)
    fp.SetExcludedFromBOM(True)
    fp.SetExcludedFromPosFiles(True)
    fp.SetPosition(pt(x, y))
    return fp


def place_pin1(fp, rot, x, y):
    """Rotate, then put pad 1 on (x, y)."""
    fp.SetOrientationDegrees(rot)
    fp.SetPosition(pt(0, 0))
    px, py = pad_xy(fp, '1')
    fp.SetPosition(pt(x - px, y - py))


def build():
    comps, nets = schematic_netlist()
    board = pcbnew.NewBoard(str(PCB))
    tb = board.GetTitleBlock()
    tb.SetTitle('Big Modular - LINE IN 6')
    tb.SetRevision('S2/R3')
    tb.SetCompany('Big Modular')
    tb.SetComment(0, '12HP: six 1/4 inch line inputs to Eurorack level, two Eurorack-to-line outputs')
    tb.SetComment(1, 'Side board at right angles to the panel, all parts on F (faces the jacks); headers / pigtails hand-soldered')
    board.SetCopperLayerCount(2)
    rect = pcbnew.PCB_SHAPE(board, pcbnew.SHAPE_T_RECT)
    rect.SetLayer(pcbnew.Edge_Cuts)
    rect.SetWidth(pcbnew.FromMM(0.05))
    rect.SetStart(pt(0, 0))
    rect.SetEnd(pt(W, H))
    board.Add(rect)
    rect.thisown = 0
    fps = {}
    for n in range(1, CHANNELS + 1):
        yc = row_y(n)
        for key, (x, dy, how) in ROW.items():
            ref = key.format(n=n)
            fp = fps[ref] = place(board, ref, comps[ref])
            orient(fp, x, yc + dy, *how)
    for ref, x in PIGTAILS.items():
        fp = fps[ref] = place(board, ref, comps[ref])
        place_pin1(fp, 90, x, PIG_Y1)            # pad 1 (signal) at Y 7.8, pad 2 (GND) 4.8 mm above
    for ref, (x, y, how) in {**LINE_OUT, **POWER}.items():
        fp = fps[ref] = place(board, ref, comps[ref])
        orient(fp, x, y, *how)
    for ref, xy in (('J1', J1_PIN1), ('J2', J2_PIN1), ('J3', J3_PIN1)):
        fps[ref] = place(board, ref, comps[ref])
        place_pin1(fps[ref], 0, *xy)
    for i, (x, y) in enumerate(HOLES, 1):
        fps[f'H{i}'] = hole(board, f'H{i}', comps[f'H{i}'], x, y)
    assert set(fps) == set(comps), set(fps) ^ set(comps)
    for name, members in nets.items():
        net = pcbnew.NETINFO_ITEM(board, name)
        board.Add(net)
        net.thisown = 0
        for ref, pin in members:
            pads = [p for p in fps[ref].Pads() if p.GetNumber() == pin]
            assert pads, (ref, pin)
            for p in pads:
                p.SetNet(net)
    for s_ in SILK:
        text(board, s_[2], s_[0], s_[1], s_[3])
    pcbnew.SaveBoard(str(PCB), board)
    pcbnew.SaveBoard(str(PCB), pcbnew.LoadBoard(str(PCB)))
    geometry(pcbnew.LoadBoard(str(PCB)))
    print(PCB)


def geometry(board):
    """docs/geometry.json: outline, holes, connector pins, courtyard-to-edge margins and the module frame."""
    fps = {fp.GetReference(): fp for fp in board.GetFootprints()}
    edge, yards = {}, {}
    for ref, fp in fps.items():
        bb = fp.GetCourtyard(pcbnew.F_CrtYd).BBox()
        x0, y0 = mm_xy(bb.GetOrigin())
        x1, y1 = mm_xy(bb.GetEnd())
        edge[ref] = round(min(x0, y0, W - x1, H - y1), 3)
        if not ref.startswith('H'):
            h = 9.1 if ref in ('J1', 'J2', 'J3') else 3.0 if ref in PIGTAILS else 0.1 if ref.startswith('JP') else 1.75
            yards[ref] = [x0, y0, x1, y1, h]
    yards = dict(sorted(yards.items()))
    conns = {ref: {p.GetNumber(): list(mm_xy(p.GetPosition())) for p in fps[ref].Pads()}
             for ref in sorted(fps) if ref.startswith('J')}
    out = {
        'note': 'Generated by tools/build_layout.py (P3). Board frame: top-left corner = (0, 0), '
                f'KiCad origin ({OX}, {OY}) mm, x = 0 deep edge .. {W} panel edge, y down the panel. All parts on F.',
        'board_mm': [W, H], 'kicad_origin_mm': [OX, OY], 'layers': 2,
        'mounting_holes_M3_mm': [list(h) for h in HOLES],
        'row_centres_Y_mm': {f'IN{n}': round(row_y(n), 3) for n in range(1, CHANNELS + 1)},
        'connector_pins_mm': conns,
        'courtyards_mm': yards,
        'courtyards_note': '[x0, y0, x1, y1, height above F]: box headers 9.1, pigtail pads 3.0 (wire stubs), '
                           'solder jumpers 0.1, other parts 1.75 (SOIC, the tallest SMD)',
        'min_courtyard_to_edge_mm': {'value': min(edge.values()), 'ref': min(edge, key=edge.get)},
        'hp': HP, 'panel_mm': [PANEL_W, PANEL_H], 'panel_fr4_t_mm': PANEL_T,
        'panel_note': 'Panel frame: origin at the panel upper-left corner seen from the front, Y down, Z out of the '
                      'front face (rear face Z = -1.6). The board stands on edge at right angles to the panel, F side '
                      'toward the jacks: board (x, y) is panel X = board_F_X, Y = board_Y0 + y, depth behind the '
                      'panel rear = board_gap + W - x.',
        'board_in_panel_frame_mm': {'board_F_X': BOARD_F_X, 'board_B_X': round(BOARD_F_X + 1.6, 2),
                                    'board_Y0': BOARD_Y0, 'board_gap': BOARD_GAP,
                                    'panel_Y_span': [BOARD_Y0, BOARD_Y0 + H],
                                    'depth_span': [BOARD_GAP, BOARD_GAP + W]},
        'rail_holes_mm': [[x, y, 3.2] for x, y in RAIL_HOLES], 'rail_clear_gap_Y_mm': list(RAIL_CLEAR_Y),
        'jack': {'type': '1/4 inch open-frame mono jack, Switchcraft #11 style (user stock, SKU YQP8693)',
                 'panel_hole_d_mm': JACK_D, 'nut_R_mm': JACK_NUT_R, 'frame_R_mm': JACK_FRAME_R,
                 'depth_behind_panel_mm': JACK_DEPTH,
                 'note': 'Nominal from the Switchcraft #11: 3/8-32 bushing (3/8 inch hole), 1/4 inch thread, 1-5/16 x 3/4 inch '
                         'overall. Clones vary: measure before drilling / printing.'},
        'jacks_XY_mm': {k: list(v) for k, v in JACKS.items()},
        'pigtail_slot': {'XY': list(SLOT['XY']), 'size_mm': list(SLOT['size_mm']),
                         'pads_deep_to_front': [('L' if r == 'J701' else 'R' if r == 'J801' else 'OUT' + r[1])
                                                for r in PIG_ORDER],
                         'pad_depth_mm': {r: depth(x) for r, x in PIGTAILS.items()}},
        'backer': {'note': 'Printed backer (panels/backer/): plate behind the panel clamped by the jack nuts, rib grid, '
                           'three M3 heat-set insert bosses that carry the board (H1..H3)', **BACKER,
                   'board_holes': {f'H{i}': {'board_xy': list(h), 'panel_Y': panel_y(h[1]), 'depth': depth(h[0])}
                                   for i, h in enumerate(HOLES, 1)},
                   'hardware': '3 x M3 heat-set insert (M3 x 4 x 4.5), 3 x M3 x 6 pan / socket head screw from the B side'},
        'module_depth_below_panel_rear_mm': round(BOARD_GAP + W, 1),
        'panel_labels': [{'text': t, 'XY': list(xy), 'size': sz} for t, xy, sz in PANEL_LABELS],
        'panel_print_thickness_mm': 2.0,
    }
    (MODULE / 'docs/geometry.json').write_text(json.dumps(out, indent=1) + '\n')


def npth(board, mech_id, x, y, d, slot=None):
    """Panel NPTH (modules/multi-mix build_layout.npth): round hole or obround slot, MechanicalID field."""
    fp = pcbnew.FOOTPRINT(board)
    fp.SetReference(mech_id)
    fp.SetValue('MECHANICAL_NPTH')
    fp.Reference().SetVisible(False)
    fp.Value().SetVisible(False)
    fp.SetAttributes(pcbnew.FP_EXCLUDE_FROM_POS_FILES | pcbnew.FP_EXCLUDE_FROM_BOM | pcbnew.FP_BOARD_ONLY)
    fp.SetField('MechanicalID', mech_id)
    fp.GetField('MechanicalID').SetVisible(False)
    pad = pcbnew.PAD(fp)
    pad.SetAttribute(pcbnew.PAD_ATTRIB_NPTH)
    w, h = slot or (d, d)
    pad.SetShape(pcbnew.PADSTACK.ALL_LAYERS, pcbnew.PAD_SHAPE_OVAL if slot else pcbnew.PAD_SHAPE_CIRCLE)
    size = pcbnew.VECTOR2I(pcbnew.FromMM(w), pcbnew.FromMM(h))
    pad.SetSize(pcbnew.PADSTACK.ALL_LAYERS, size)
    if slot:
        pad.SetDrillShape(pcbnew.PAD_DRILL_SHAPE_OBLONG)
    pad.SetDrillSize(size)
    pad.SetLayerSet(pad.UnplatedHoleMask())
    fp.Add(pad)
    pad.thisown = 0
    if slot:
        yard = pcbnew.PCB_SHAPE(fp, pcbnew.SHAPE_T_RECT)
        yard.SetStart(pcbnew.VECTOR2I(pcbnew.FromMM(-w / 2 - 0.25), pcbnew.FromMM(-h / 2 - 0.25)))
        yard.SetEnd(pcbnew.VECTOR2I(pcbnew.FromMM(w / 2 + 0.25), pcbnew.FromMM(h / 2 + 0.25)))
    else:
        yard = pcbnew.PCB_SHAPE(fp, pcbnew.SHAPE_T_CIRCLE)
        yard.SetCenter(pcbnew.VECTOR2I(0, 0))
        yard.SetEnd(pcbnew.VECTOR2I(pcbnew.FromMM(d / 2 + 0.25), 0))
    yard.SetLayer(pcbnew.F_CrtYd)
    yard.SetWidth(pcbnew.FromMM(0.05))
    fp.Add(yard)
    yard.thisown = 0
    board.Add(fp)
    fp.thisown = 0
    fp.SetPosition(pt(x, y))


def build_panel():
    """panels/front-pcb/line-in-6-panel.kicad_pcb: passive 12HP FR4 panel, NPTH + F silk only.
    H1..H4 rail holes, H5..H12 jacks (IN1..IN6, OUT L, OUT R), H13 pigtail slot. Asserts the front
    clearances (labels, nuts, rail screw heads, slot) and, behind the panel, that the jack frames clear
    the rail band, the side board's parts and the printed backer's board bosses."""
    import math
    path = MODULE / 'panels/front-pcb/line-in-6-panel.kicad_pcb'
    board = pcbnew.NewBoard(str(path))
    tb = board.GetTitleBlock()
    tb.SetTitle(f'Big Modular - LINE IN 6 {HP}HP front panel')
    tb.SetRevision('S2/P2')
    tb.SetCompany('Big Modular')
    tb.SetComment(0, 'Passive panel, NPTH only (rail holes, 1/4 inch jacks, pigtail slot), no copper')
    tb.SetComment(1, 'Geometry contract: ../../docs/geometry.json; printed backer behind it: ../backer/')
    rect = pcbnew.PCB_SHAPE(board, pcbnew.SHAPE_T_RECT)
    rect.SetLayer(pcbnew.Edge_Cuts)
    rect.SetWidth(pcbnew.FromMM(0.05))
    rect.SetStart(pt(0, 0))
    rect.SetEnd(pt(PANEL_W, PANEL_H))
    board.Add(rect)
    rect.thisown = 0
    n = 0
    for n, (x, y) in enumerate(RAIL_HOLES, 1):
        npth(board, f'H{n}', x, y, 3.2)
    for k, (x, y) in enumerate(JACKS.values(), n + 1):
        npth(board, f'H{k}', x, y, JACK_D)
    npth(board, f'H{len(RAIL_HOLES) + len(JACKS) + 1}', *SLOT['XY'], min(SLOT['size_mm']), slot=SLOT['size_mm'])
    texts = []
    for t, (x, y), size in PANEL_LABELS:
        tx = pcbnew.PCB_TEXT(board)
        tx.SetText(t)
        tx.SetLayer(pcbnew.F_SilkS)
        tx.SetTextSize(pcbnew.VECTOR2I(pcbnew.FromMM(size), pcbnew.FromMM(size)))
        tx.SetTextThickness(pcbnew.FromMM(max(0.15, size * 0.15)))
        tx.SetPosition(pt(x, y))
        board.Add(tx)
        tx.thisown = 0
        bb = tx.GetBoundingBox()
        texts.append((t, (pcbnew.ToMM(bb.GetLeft()) - OX, pcbnew.ToMM(bb.GetTop()) - OY,
                          pcbnew.ToMM(bb.GetRight()) - OX, pcbnew.ToMM(bb.GetBottom()) - OY)))
    # Front clearances: labels vs nuts / rail screw heads / slot.
    rounds = [(k, xy, JACK_NUT_R) for k, xy in JACKS.items()]
    rounds += [(f'rail{i}', xy, 3.0) for i, xy in enumerate(RAIL_HOLES, 1)]
    sw, sh = SLOT['size_mm']
    sx, sy = SLOT['XY']

    def box_point(b, x, y):
        return math.hypot(min(max(x, b[0]), b[2]) - x, min(max(y, b[1]), b[3]) - y)

    gaps = []
    for t, b in texts:
        assert b[0] >= 1.0 and b[2] <= PANEL_W - 1.0, ('label off the panel', t)
        for ref, (x, y), rr in rounds:
            gaps.append((round(box_point(b, x, y) - rr, 2), t, ref))
        assert b[1] > sy + sh / 2 + 0.5 or b[3] < sy - sh / 2 - 0.5, ('label on the slot', t)
    assert min(gaps)[0] > 0.3, min(gaps)
    for i, (x, y) in enumerate(RAIL_HOLES, 1):
        ex = min(max(x, sx - sw / 2 + sh / 2), sx + sw / 2 - sh / 2)
        g = math.hypot(x - ex, y - sy) - sh / 2 - 3.0
        assert g > 0.5, ('rail screw head on the slot', i, round(g, 2))
        gaps.append((round(g, 2), 'slot', f'rail{i}'))
    names = list(JACKS)
    for i, a in enumerate(names):
        for b_ in names[i + 1:]:
            d = math.dist(JACKS[a], JACKS[b_])
            assert d - 2 * JACK_NUT_R > 5.0, ('jack nuts too close', a, b_)
    slot_web = min(y for _, y in JACKS.values()) - JACK_NUT_R - (sy + sh / 2)
    assert slot_web > 3.0, ('slot to top nuts web', slot_web)
    # Behind the panel: jack frames (R9.5, worst case) vs the rail band, the board parts and the bosses.
    behind = []
    for k, (x, y) in JACKS.items():
        assert RAIL_CLEAR_Y[0] < y - JACK_FRAME_R and y + JACK_FRAME_R < RAIL_CLEAR_Y[1], ('jack frame in rail band', k)
        behind.append((round(BOARD_F_X - 1.75 - (x + JACK_FRAME_R), 2), k, 'board parts (1.75 mm SOIC)'))
    assert min(behind)[0] > 5.0, min(behind)
    assert RAIL_CLEAR_Y[0] < BOARD_Y0 and BOARD_Y0 + H < RAIL_CLEAR_Y[1], 'board in the rail band'
    pcbnew.SaveBoard(str(path), board)
    pcbnew.SaveBoard(str(path), pcbnew.LoadBoard(str(path)))
    pro = path.with_suffix('.kicad_pro')
    if not pro.exists():
        tmpl = json.loads((MODULE.parent / 'usb-audio-max/panels/front-pcb/usb-audio-max-panel.kicad_pro').read_text())
        tmpl['meta']['filename'] = pro.name
        pro.write_text(json.dumps(tmpl, indent=2) + '\n')
    print(path, 'closest front gap', min(gaps), 'jack frame to board parts', min(behind), 'slot web', round(slot_web, 2))


if __name__ == '__main__':
    import sys
    build_panel() if '--panel' in sys.argv else build()
