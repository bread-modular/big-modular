"""Assembly models for review renders (research only, not a release output).

Run headless from modules/line-in-6 after tools/build_layout.py and panels/backer/build_backer.py:
  freecadcmd tools/build_assembly.py
then tools/render_assembly.py (Blender) adds the routed board (KiCad GLB export).

Writes STLs to research/assembly/ in the panel frame of docs/geometry.json (X across the panel seen
from the front, Y up = 128.5 - panel y, Z out of the panel front). Jack, plug and cable shapes are
simplified stand-ins (Switchcraft #11 drawing values, not the user's jacks); the panel and backer
positions and the board holes come from geometry.json.
"""
import json
import math
from pathlib import Path

import FreeCAD as App
import MeshPart
import Part

V = App.Vector
MODULE = Path(__file__).resolve().parents[1]
OUT = MODULE / 'research/assembly'
G = json.loads((MODULE / 'docs/geometry.json').read_text())
PW, PH = G['panel_mm']
PT = G['panel_fr4_t_mm']
LAND = G['backer']['land_t_mm']
JACKS = G['jacks_XY_mm']
JACK_DEPTH = G['jack']['depth_behind_panel_mm']
BRD = G['board_in_panel_frame_mm']
BX = BRD['board_F_X']
SLOT = G['pigtail_slot']
PINS = G['connector_pins_mm']
NUT_AF, NUT_T = 12.7, 2.4


def to_world(x, y, up=0.0):
    """Board (x, y) and height above the F face -> panel frame."""
    return (BX - up, PH - (BRD['board_Y0'] + y), -PT - (BRD['board_gap'] + G['board_mm'][0] - x))


def box(x0, y0, z0, x1, y1, z1):
    xa, xb = sorted((x0, x1))
    ya, yb = sorted((y0, y1))
    za, zb = sorted((z0, z1))
    return Part.makeBox(xb - xa, yb - ya, zb - za, V(xa, ya, za))


def cyl(r, h, p, d=(0, 0, 1)):
    return Part.makeCylinder(r, h, V(*p), V(*d))


def hexagon(af, h, p):
    r = af / math.sqrt(3)
    pts = [V(p[0] + r * math.cos(math.radians(30 + 60 * i)), p[1] + r * math.sin(math.radians(30 + 60 * i)), p[2])
           for i in range(7)]
    return Part.Face(Part.makePolygon(pts)).extrude(V(0, 0, h))


def rod(a, b, r):
    a, b = V(*a), V(*b)
    return Part.makeCylinder(r, (b - a).Length, a, b - a)


def path(points, r):
    s = rod(points[0], points[1], r)
    for a, b in zip(points[1:], points[2:]):
        s = s.fuse(rod(a, b, r))
    for p in points[1:-1]:
        s = s.fuse(Part.makeSphere(r, V(*p)))
    return s


def W(x, y):
    return x, PH - y


def panel():
    p = box(0, 0, -PT, PW, PH, 0)
    cuts = [cyl(1.6, 4, (*W(x, y), -3)) for x, y, _ in G['rail_holes_mm']]
    cuts += [cyl(G['jack']['panel_hole_d_mm'] / 2, 4, (*W(x, y), -3)) for x, y in JACKS.values()]
    sw, sh = SLOT['size_mm']
    sx, sy = SLOT['XY']
    r = sh / 2
    cuts.append(box(sx - sw / 2 + r, PH - sy - r, -3, sx + sw / 2 - r, PH - sy + r, 1))
    cuts += [cyl(r, 4, (sx + s * (sw / 2 - r), PH - sy, -3)) for s in (-1, 1)]
    return p.cut(cuts[0].multiFuse(cuts[1:]))


def jack(name, plug=False):
    X, Y = W(*JACKS[name])
    grip = PT + LAND
    zb = -grip
    ze = -PT - LAND - JACK_DEPTH
    metal = [hexagon(NUT_AF, NUT_T, (X, Y, 0.5)), cyl(7.5, 0.5, (X, Y, 0)),
             cyl(4.75, 3.6 + grip, (X, Y, zb)).cut(cyl(3.3, 10, (X, Y, zb - 1))),
             cyl(8.0, 0.8, (X, Y, zb - 1.8))]
    ins = [cyl(9.5, 1.0, (X, Y, zb - 1.0)), cyl(9.5, 1.0, (X, Y, zb - 2.8))]
    z0 = zb - 2.8
    sleeve = box(X - 3, Y + 6.5, z0, X + 3, Y + 7.1, z0 - 13).cut(cyl(1.3, 3, (X, Y + 5, z0 - 10), (0, 1, 0)))
    spring = box(X - 3, Y - 8.0, z0, X + 3, Y - 7.4, ze + 7)
    spring = spring.fuse(rod((X, Y - 7.7, ze + 7), (X, Y - 2.3, ze + 3), 0.5))
    spring = spring.fuse(box(X - 3, Y - 2.6, ze + 3, X + 3, Y - 2.0, ze + 0.5))
    tiplug = box(X - 2.5, Y - 8.6, ze + 7, X + 2.5, Y - 8.0, ze).cut(cyl(1.1, 3, (X, Y - 9, ze + 3), (0, 1, 0)))
    parts = {'jack-metal': metal + [sleeve, spring, tiplug], 'jack-ins': ins}
    if plug:
        parts['plug-body'] = [cyl(5.2, 3.0, (X, Y, 3.6)), cyl(6.2, 34, (X, Y, 6.6)), cyl(4.8, 10, (X, Y, 40.6))]
        parts['plug-cable'] = [path([(X, Y, 50), (X, Y, 62), (X, Y - 8, 70), (X, Y - 70, 74)], 3.0)]
        parts['plug-ring'] = [cyl(6.25, 1.5, (X, Y, 12))]
    return parts


def pigtails():
    """Each 3.5 mm cable: core on pad 1, shield on pad 2, out along the F face, forward to the slot,
    through it and up; plugs hang in front of the panel."""
    order = SLOT['pads_deep_to_front']
    refs = ['J701', 'J801'] + [f'J{n}02' for n in range(1, 7)]
    sw, sh = SLOT['size_mm']
    sx, sy = SLOT['XY']
    cables, plugs, tips = [], [], []
    for i, ref in enumerate(refs):
        px, py = PINS[ref]['1']
        a = to_world(px, py + 0.0, 0.0)
        b = to_world(px, py - 2.4, 0.0)
        xs = sx - sw / 2 + 5.0 + i * 5.0
        ys = PH - sy
        start = (a[0] - 1.6, (a[1] + b[1]) / 2, a[2])
        cables.append(path([start, (a[0] - 6.0, start[1], start[2]), (xs + 3, ys + 0.5, -9.0 - 0.4 * i),
                            (xs, ys, -2.0), (xs, ys, 5.0), (xs, ys + 9, 11.0 + 1.5 * (i % 3)),
                            (xs, ys + 22, 11.0 + 1.5 * (i % 3))], 1.6))
        top = (xs, ys + 22, 11.0 + 1.5 * (i % 3))
        plugs.append(cyl(3.6, 16, top, (0, 1, 0)).fuse(cyl(2.4, 6, (top[0], top[1] - 4, top[2]), (0, 1, 0))))
        tips.append(cyl(1.75, 14, (top[0], top[1] + 16, top[2]), (0, 1, 0)))
    assert len(order) == len(refs)
    return {'pig-cable': cables, 'pig-plug': plugs, 'pig-tip': tips}


def idc_plugs():
    """IDC sockets in the three box headers (body 9.5 mm above the F face to 15 mm) + ribbon stubs."""
    out, ribbons = [], []
    for ref in ('J1', 'J2', 'J3'):
        pins = PINS[ref]
        xs = [p[0] for p in pins.values()]
        ys = [p[1] for p in pins.values()]
        xc = (min(xs) + max(xs)) / 2
        y0, y1 = min(ys) - 3.6, max(ys) + 3.6
        a = to_world(xc - 3.0, y0, 6.0)
        b = to_world(xc + 3.0, y1, 15.0)
        out.append(box(*a, *b))
        r0 = to_world(xc - 0.6, y0 + 1.0, 15.0)
        r1 = to_world(xc + 0.6, y1 - 1.0, 24.0)
        ribbons.append(box(*r0, *r1))
    return {'idc': out, 'ribbon': ribbons}


def screws():
    out = []
    for ref, h in G['backer']['board_holes'].items():
        X0, Y, Z = to_world(*h['board_xy'], 0.0)
        out.append(cyl(2.75, 1.7, (X0 + 1.6, Y, Z), (1, 0, 0)))
        out.append(cyl(1.5, 6.0, (X0 + 1.6 - 6.0, Y, Z), (1, 0, 0)))
    return {'screw': out}


def mesh(shapes, p):
    s = Part.makeCompound(shapes)
    MeshPart.meshFromShape(Shape=s, LinearDeflection=0.04, AngularDeflection=0.25, Relative=False).write(str(p))


def merge(*ds):
    out = {}
    for d in ds:
        for k, v in d.items():
            out.setdefault(k, []).extend(v)
    return out


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for variant, plugs in (('plugs', ('IN1', 'IN4', 'OUT R')), ('noplug', ())):
        d = OUT / variant
        d.mkdir(exist_ok=True)
        for old in d.glob('*.stl'):
            old.unlink()
        groups = merge({'panel': [panel()]}, pigtails(), idc_plugs(), screws(),
                       *[jack(n, n in plugs) for n in JACKS])
        for name, shapes in groups.items():
            mesh(shapes, d / f'{name}.stl')
        (d / 'print.stl').write_bytes((OUT / 'print.stl').read_bytes())
    print('assembly STLs in', OUT)


main()
