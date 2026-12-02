"""Mechanical concept study (not a release output): side-mounted board + reinforcement ideas.

Run headless from modules/line-in-6:
  freecadcmd tools/build_concepts.py
then render with tools/render_concepts.py (Blender). Writes STLs to research/concepts/<concept>/.

World frame (mm): X across the panel seen from the front (0 = left edge), Y up (Y = 128.5 - panel y),
Z out of the panel front (front face Z = 0, panel rear Z = -1.6, the module is at Z < 0).
Jack data are the Switchcraft #11 drawing values used since P1 (frame R9.5, 27 mm behind the panel),
not measured on the user's jacks. Concept geometry only: no fit or strength claim.
"""
import json
import math
from pathlib import Path

import FreeCAD as App
import MeshPart
import Part

V = App.Vector
MODULE = Path(__file__).resolve().parents[1]
OUT = MODULE / 'research/concepts'

PW, PH, PT = 60.6, 128.5, 1.6
RAIL_HOLES = [(12.58, 3.0), (53.22, 3.0), (12.58, 125.5), (53.22, 125.5)]
RAIL_BAND = (8.0, 120.5)            # case rails behind the panel above / below this (panel y)
JACK_D, NUT_AF, NUT_T, FRAME_R, JACK_DEPTH = 9.7, 12.7, 2.4, 9.5, 27.0
COLS = (13.5, 37.5)
ROWS = (36.5, 59.5, 82.5, 105.5)
JACKS = {'IN1': (COLS[0], ROWS[0]), 'IN2': (COLS[1], ROWS[0]), 'IN3': (COLS[0], ROWS[1]),
         'IN4': (COLS[1], ROWS[1]), 'IN5': (COLS[0], ROWS[2]), 'IN6': (COLS[1], ROWS[2]),
         'OUTL': (COLS[0], ROWS[3]), 'OUTR': (COLS[1], ROWS[3])}
SLOT = (4.0, 9.5, 50.0, 22.5)       # x0, y0, x1, y1 panel coords: 46 x 13 mm, passes a 3.5 mm plug
# side board: F face toward the jacks (-X), parts on F
BX = 55.2                           # F face X
BT = 1.6
BY = (10.0, 118.0)                  # panel y span (inside the rail band)
BZ = (-2.6, -42.0)                  # 1.0 mm behind the panel rear .. deep edge
BRACKET_Y = (16.0, 64.0, 112.0)
LAND = 1.2                          # backer thickness under each jack frame (grip = PT + LAND)
BACKER_T = 2.4
RIB_D = 10.0


def W(x, y):
    """panel (x, y down) -> world (X, Y up)"""
    return x, PH - y


def box(x0, y0, z0, x1, y1, z1):
    """world box between two corners"""
    xa, xb = sorted((x0, x1))
    ya, yb = sorted((y0, y1))
    za, zb = sorted((z0, z1))
    return Part.makeBox(xb - xa, yb - ya, zb - za, V(xa, ya, za))


def pbox(x0, y0, x1, y1, z0, z1):
    """box from panel coords"""
    return box(x0, PH - y0, z0, x1, PH - y1, z1)


def cyl(r, h, p, d=(0, 0, 1)):
    return Part.makeCylinder(r, h, V(*p), V(*d))


def hexagon(af, h, p):
    r = af / math.sqrt(3)
    pts = [V(p[0] + r * math.cos(math.radians(30 + 60 * i)), p[1] + r * math.sin(math.radians(30 + 60 * i)), p[2])
           for i in range(7)]
    return Part.Face(Part.makePolygon(pts)).extrude(V(0, 0, h))


def rod(a, b, r):
    a, b = V(*a), V(*b)
    d = b - a
    return Part.makeCylinder(r, d.Length, a, d)


def path(points, r):
    s = None
    for a, b in zip(points, points[1:]):
        seg = rod(a, b, r)
        s = seg if s is None else s.fuse(seg)
    for p in points[1:-1]:
        s = s.fuse(Part.makeSphere(r, V(*p)))
    return s


def union(shapes):
    s = shapes[0]
    for t in shapes[1:]:
        s = s.fuse(t)
    return s


def compound(shapes):
    return Part.makeCompound(shapes)


def obround(x0, y0, x1, y1, z0, z1):
    """slot through Z between panel corners, round ends left / right"""
    r = (y1 - y0) / 2
    yc = (y0 + y1) / 2
    X, Y = W(x0 + r, yc)
    core = pbox(x0 + r, y0, x1 - r, y1, z0, z1)
    a = cyl(r, z1 - z0, (X, Y, z0))
    b = cyl(r, z1 - z0, (W(x1 - r, yc)[0], Y, z0))
    return core.fuse(a).fuse(b)


def panel(extra_holes=()):
    p = box(0, 0, -PT, PW, PH, 0)
    cuts = [cyl(1.6, 4, (*W(x, y), -3)) for x, y in RAIL_HOLES]
    cuts += [cyl(JACK_D / 2, 4, (*W(x, y), -3)) for x, y in JACKS.values()]
    cuts += [cyl(1.6, 4, (*W(x, y), -3)) for x, y in extra_holes]
    cuts.append(obround(*SLOT, -3, 1))
    return p.cut(compound(cuts))


def jack(name, grip, plug=False):
    """open-frame mono jack; parts: metal (nut, bushing, frame, lugs), insulators"""
    X, Y = W(*JACKS[name])
    zb = -grip                  # frame face = rear of the clamped stack
    ze = -PT - JACK_DEPTH - (grip - PT)   # far end of the lugs
    metal = [hexagon(NUT_AF, NUT_T, (X, Y, 0.5)),
             cyl(7.5, 0.5, (X, Y, 0)),                                   # washer
             cyl(4.75, 3.6 + grip, (X, Y, zb)).cut(cyl(3.3, 10, (X, Y, zb - 1))),
             cyl(8.0, 0.8, (X, Y, zb - 1.8))]                            # frame plate
    ins = [cyl(9.5, 1.0, (X, Y, zb - 1.0)), cyl(9.5, 1.0, (X, Y, zb - 2.8))]
    z0 = zb - 2.8
    # sleeve lug (top) with its solder hole, tip spring (bottom) bent in to the axis
    sleeve = box(X - 3, Y + 6.5, z0, X + 3, Y + 7.1, z0 - 13).cut(cyl(1.3, 3, (X, Y + 5, z0 - 10), (0, 1, 0)))
    spring = box(X - 3, Y - 8.0, z0, X + 3, Y - 7.4, ze + 7)
    spring = spring.fuse(rod((X, Y - 7.7, ze + 7), (X, Y - 2.3, ze + 3), 0.5))
    spring = spring.fuse(box(X - 3, Y - 2.6, ze + 3, X + 3, Y - 2.0, ze + 0.5))
    tiplug = box(X - 2.5, Y - 8.6, ze + 7, X + 2.5, Y - 8.0, ze).cut(cyl(1.1, 3, (X, Y - 9, ze + 3), (0, 1, 0)))
    parts = {'jack-metal': metal + [sleeve, spring, tiplug], 'jack-ins': ins}
    if plug:
        p = [cyl(5.2, 3.0, (X, Y, 3.6)), cyl(6.2, 34, (X, Y, 6.6)), cyl(4.8, 10, (X, Y, 40.6))]
        parts['plug-body'] = p
        parts['plug-cable'] = [path([(X, Y, 50), (X, Y, 62), (X, Y - 8, 70), (X, Y - 70, 74)], 3.0)]
        parts['plug-ring'] = [cyl(6.25, 1.5, (X, Y, 12))]
    return parts


def board(cutouts=()):
    """side board: FR4 slab + simplified parts on F (toward -X)"""
    y0, y1 = BY
    slab = box(BX, PH - y0, BZ[0], BX + BT, PH - y1, BZ[1])
    for c in cutouts:
        slab = slab.cut(c)
    parts = {'pcb': [slab], 'ic': [], 'passive': [], 'header': [], 'pad': [], 'pin': []}
    # six channel strips + line-out block, U at z -14, passives around it
    for i in range(7):
        yc = 30.0 + i * 12.2
        X, Y = BX, PH - yc
        parts['ic'].append(box(X, Y - 2.45, -11.5, X - 1.75, Y + 2.45, -15.4))
        for k in range(6):
            for j in range(2):
                yy = Y - 4.6 + k * 1.85
                zz = -5.0 - j * 2.2 if k % 2 else -19.0 - j * 2.2
                parts['passive'].append(box(X, yy - 0.6, zz, X - 0.9, yy + 0.6, zz - 1.4))
        for k in range(3):
            parts['passive'].append(box(X, Y - 3.6 + k * 2.8, -23.5, X - 1.2, Y - 2.6 + k * 2.8, -25.5))
    # box headers on the deep strip, vertical (shroud toward -X): J2 16p, J3 10p, J1 power 10p
    for ya, n in ((24.0, 8), (55.0, 5), (84.0, 5)):
        L = n * 2.54 + 5.6
        Y = PH - ya
        shell = box(BX, Y, -31.0, BX - 9.0, Y - L, -39.9)
        shell = shell.cut(box(BX - 0.8, Y - 0.8, -31.8, BX - 9.5, Y - L + 0.8, -39.1))
        shell = shell.cut(box(BX - 4.0, Y - L / 2 - 2.2, -38.9, BX - 9.5, Y - L / 2 + 2.2, -40.5))
        parts['header'].append(shell)
        for k in range(n):
            for zz in (-34.18, -36.72):
                parts['pin'].append(box(BX - 0.8, Y - 2.8 - k * 2.54 - 0.32, zz - 0.32,
                                        BX - 6.8, Y - 2.8 - k * 2.54 + 0.32, zz + 0.32))
                parts['pin'].append(box(BX + BT, Y - 2.8 - k * 2.54 - 0.32, zz - 0.32,
                                        BX + BT + 1.5, Y - 2.8 - k * 2.54 + 0.32, zz + 0.32))
    # eight pigtail pad pairs near the top / front corner
    for i in range(8):
        Y = PH - (12.0 + i * 1.0)
        z = -6.0 - i * 2.6
        parts['pad'] += [box(BX, Y - 0.1, z, BX - 0.05, Y - 1.6, z - 1.6)]
    return parts


def pigtails():
    """eight 3.5 mm cables from the board pads out through the slot, plugs hanging in front"""
    cables, plugs, tips = [], [], []
    for i in range(8):
        pad = (BX - 0.4, PH - 12.8 - i * 1.0, -6.8 - i * 2.6)
        xs = SLOT[0] + 9.0 + i * 4.2
        ys = PH - (SLOT[1] + SLOT[3]) / 2
        top = (xs, PH + 26 + 3 * (i % 2), 9.0 + 2.0 * (i % 3))
        cables.append(path([pad, (BX - 6, pad[1], pad[2]), (xs + 2, ys - 1, -9.0), (xs, ys, -3.0),
                            (xs, ys, 4.0), (xs, ys + 8, top[2]), (xs, top[1] - 16, top[2])], 1.6))
        plugs.append(cyl(3.6, 16, (xs, top[1] - 16, top[2]), (0, 1, 0)).fuse(
            cyl(2.4, 6, (xs, top[1] - 20, top[2]), (0, 1, 0))))
        tips.append(cyl(1.75, 14, (xs, top[1], top[2]), (0, 1, 0)))
    return {'pig-cable': cables, 'pig-plug': plugs, 'pig-tip': tips}


def l_bracket(yc):
    """steel right-angle bracket: one leg on the panel rear, one on the board F face"""
    Y = PH - yc
    leg_p = box(BX - 9.0, Y - 4.0, -PT, BX - 0.2, Y + 4.0, -PT - 1.2)
    leg_b = box(BX - 1.4, Y - 4.0, -PT, BX - 0.2, Y + 4.0, -PT - 9.0)
    s = leg_p.fuse(leg_b)
    s = s.cut(cyl(1.6, 5, (BX - 5.0, Y, -PT - 3)))
    s = s.cut(cyl(1.6, 5, (BX - 3, Y, -PT - 5.0), (1, 0, 0)))
    screws = [hexagon(5.5, 1.6, (BX - 5.0, Y, -PT - 1.2 - 2.4)).fuse(cyl(1.5, 6, (BX - 5.0, Y, -PT - 1.2 - 2.4))),
              cyl(2.75, 1.7, (BX - 5.0, Y, 0)),
              cyl(2.75, 1.7, (BX + BT, Y, -PT - 5.0), (1, 0, 0))]
    return s, screws


def backer(walls=False):
    """printed backer: plate under the jack frames (thin lands), rib grid, board-mount blocks.
    walls=True adds full-depth left / top / bottom walls (the cage)."""
    xa, xb = 0.6, BX - 0.4
    ya, yb = SLOT[3] + 0.5, RAIL_BAND[1] - 1.2
    z0, z1 = -PT, -PT - BACKER_T
    s = pbox(xa, ya, xb, yb, z0, z1)
    depth = -PT - (40.0 if walls else RIB_D + BACKER_T)
    t = 2.0
    ribs = [pbox(xa, ya, xa + t, yb, z1, depth),                      # left
            pbox(xa, ya, xb, ya + t, z1, depth),                      # top
            pbox(xa, yb - t, xb, yb, z1, depth),                      # bottom
            pbox(25.5 - t / 2, ya, 25.5 + t / 2, yb, z1, -PT - RIB_D - BACKER_T),   # between columns
            pbox(xb - 5.0, ya, xb - 3.0, yb, z1, -PT - RIB_D - BACKER_T)]           # right spine rib
    for r in (48.0, 71.0, 94.0):                                      # between jack rows
        ribs.append(pbox(xa, r - t / 2, xb - 3.0, r + t / 2, z1, -PT - RIB_D - BACKER_T))
    s = s.fuse(compound(ribs))
    # blocks the board screws into (heat-set inserts along X)
    for yc in BRACKET_Y[1:] + (30.0,):
        s = s.fuse(pbox(xb - 6.0, yc - 4.0, BX, yc + 4.0, z1, -PT - 16.0))
    # jack clearance: through hole + counterbore from the rear down to the LAND
    cuts = []
    for x, y in JACKS.values():
        X, Y = W(x, y)
        cuts.append(cyl(5.0, 60, (X, Y, -50)))
        cuts.append(cyl(10.0, 60, (X, Y, -PT - LAND - 60)))
    for yc in BRACKET_Y[1:] + (30.0,):
        cuts.append(cyl(2.0, 12, (BX - 9, PH - yc, -PT - 9.0), (1, 0, 0)))       # insert bore
    for x, y in ((52.0, 26.0), (52.0, 116.0)):
        cuts.append(cyl(2.0, 8, (*W(x, y), -PT - 7)))                       # panel screw inserts
    s = s.cut(compound(cuts))
    return s


def mesh(shape, path_):
    m = MeshPart.meshFromShape(Shape=shape, LinearDeflection=0.04, AngularDeflection=0.25, Relative=False)
    m.write(str(path_))


def write(concept, groups):
    d = OUT / concept
    d.mkdir(parents=True, exist_ok=True)
    for old in d.glob('*.stl'):
        old.unlink()
    for name, shapes in groups.items():
        shapes = [s for s in shapes if s is not None]
        if shapes:
            mesh(compound(shapes), d / f'{name}.stl')


def merge(*dicts):
    out = {}
    for d in dicts:
        for k, v in d.items():
            out.setdefault(k, []).extend(v)
    return out


def assemble(concept, plugs=('IN1', 'IN4', 'OUTR')):
    grip = PT + (0.0 if concept.startswith('a-') else LAND)
    holes = []
    groups = {}
    if concept.startswith('a-'):
        br, sc = [], []
        for yc in BRACKET_Y:
            b, s = l_bracket(yc)
            br.append(b)
            sc += s
            holes.append((BX - 5.0, yc))
        groups = {'bracket': br, 'screw': sc}
    else:
        groups = {'print': [backer(walls=concept.startswith('c-'))],
                  'screw': [cyl(2.75, 1.7, (BX + BT, PH - yc, -PT - 9.0), (1, 0, 0)) for yc in BRACKET_Y[1:] + (30.0,)]
                  + [cyl(2.75, 1.0, (*W(x, y), 0)) for x, y in ((52.0, 26.0), (52.0, 116.0))]}
        holes = [(52.0, 26.0), (52.0, 116.0)]
    jacks = merge(*[jack(n, grip, plug=n in plugs) for n in JACKS])
    groups = merge({'panel': [panel(holes)]}, board(), pigtails(), jacks, groups)
    write(concept, groups)


def checks():
    """numbers for the report: clearances in the concept frame"""
    out = {}
    jx = max(x for x, _ in JACKS.values()) + FRAME_R
    out['jack_frame_right_X'] = jx
    out['board_F_X'] = BX
    out['smd_top_X'] = BX - 1.75
    out['jack_to_smd_gap'] = round(BX - 1.75 - jx, 2)
    out['jack_to_header_shroud'] = 'headers at Z -31..-40, jacks end at Z %.1f' % (-PT - JACK_DEPTH)
    out['header_shroud_X'] = BX - 9.0
    out['board_B_pins_X'] = BX + BT + 1.5
    out['panel_right_X'] = PW
    ys = [y for _, y in JACKS.values()]
    out['jack_frames_y'] = (min(ys) - FRAME_R, max(ys) + FRAME_R)
    out['rail_band_y'] = RAIL_BAND
    out['slot_mm'] = (SLOT[2] - SLOT[0], SLOT[3] - SLOT[1])
    out['slot_web_to_jack_frame_y'] = round(min(ys) - FRAME_R - SLOT[3], 2)
    out['slot_web_to_nut_y'] = round(min(ys) - NUT_AF / math.sqrt(3) - SLOT[3], 2)
    out['rail_screw_head_to_slot'] = round(SLOT[1] - 3.0 - 2.75, 2)
    out['depth_below_panel_rear'] = round(-BZ[1] - PT, 1)
    out['board_mm'] = (BY[1] - BY[0], round(-BZ[1] + BZ[0], 1))
    assert out['jack_to_smd_gap'] > 5
    assert RAIL_BAND[0] < out['jack_frames_y'][0] and out['jack_frames_y'][1] < RAIL_BAND[1]
    assert RAIL_BAND[0] < BY[0] and BY[1] < RAIL_BAND[1]
    (OUT / 'checks.json').write_text(json.dumps(out, indent=1))
    print(json.dumps(out, indent=1))


OUT.mkdir(parents=True, exist_ok=True)
for c in ('a-brackets', 'b-backer', 'c-cage'):
    assemble(c)
assemble('b-backer-noplug', plugs=())
checks()
