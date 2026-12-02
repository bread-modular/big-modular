"""Generate the printed LINE IN 6 backer (idea B) with FreeCAD.

Run headless from modules/line-in-6:
  freecadcmd panels/backer/build_backer.py

The backer sits behind the 12HP panel. The eight jack nuts clamp its plate to the panel (each
jack frame sits on a 1.2 mm land in a round pocket), a 10 mm deep rib grid stiffens it, and three
bosses with M3 heat-set inserts carry the side board (H1..H3): H1 / H3 near the panel edge of the
board on a post beside the slot and on the right spine rib, H2 at the board's deep edge on a fin
that runs back between the first and second jack rows. Every position is read from
docs/geometry.json (written by tools/build_layout.py), so the print follows the board.

Assembly frame (as tools/build_concepts.py): X across the panel seen from the front (0 = left edge),
Y up (Y = 128.5 - panel y), Z out of the panel front (FR4 panel rear Z = -1.6). The exports are in
print orientation: front face (Z = -1.6) on the bed, ribs up; the H1 / H3 bosses stand on solid
posts from the bed, the H2 boss has a 45 degree support under its overhang. Checks: one valid solid,
the boss axes on the board holes, no overlap with the jack envelopes (R9.5), the slot opening, the
board body or any part courtyard (as a prism of the part's height; the box headers with a plugged
IDC socket, 17 mm), closed manifold STL. Nominal geometry only; not
test-printed, no strength claim.
"""
import json
import math
from pathlib import Path

import FreeCAD as App
import MeshPart
import Part

V = App.Vector
HERE = Path(__file__).resolve().parent
MODULE = HERE.parents[1]
NAME = 'line-in-6-backer'
G = json.loads((MODULE / 'docs/geometry.json').read_text())
PW, PH = G['panel_mm']
PT = G['panel_fr4_t_mm']
BK = G['backer']
PLATE_T, LAND, RIB_D = BK['plate_t_mm'], BK['land_t_mm'], BK['rib_depth_mm']
BRD = G['board_in_panel_frame_mm']
BX = BRD['board_F_X']                         # board F face
JACKS = G['jacks_XY_mm']
FRAME_R = G['jack']['frame_R_mm']
JACK_DEPTH = G['jack']['depth_behind_panel_mm']
SLOT = G['pigtail_slot']
RAIL_BAND = G['rail_clear_gap_Y_mm']

XA, XB = 0.6, BX - 2.8                         # plate X span: 2.8 mm air to the board face (parts 1.75 mm)
YA = SLOT['XY'][1] + SLOT['size_mm'][1] / 2 + 0.5   # plate top (panel y), under the slot
YB = RAIL_BAND[1] - 1.2                        # plate bottom, inside the rail band
Z0, Z1 = -PT, -PT - PLATE_T                    # plate faces
ZR = Z1 - RIB_D                                # rib ends
T = 2.0                                        # rib thickness
POCKET_R, BORE_R = FRAME_R + 0.5, 5.0          # jack frame pocket, bushing hole (3/8 inch + 0.24)
BOSS_R, INSERT_R, POST_X0 = 3.5, 2.0, 50.5     # boss, M3 heat-set insert bore (4.0), boss inner end
FIN = (41.0, 3.0)                              # H2 fin: X start, thickness


def W(x, y):
    return x, PH - y


def pbox(x0, y0, x1, y1, z0, z1):
    xa, xb = sorted((x0, x1))
    ya, yb = sorted((PH - y0, PH - y1))
    za, zb = sorted((z0, z1))
    return Part.makeBox(xb - xa, yb - ya, zb - za, V(xa, ya, za))


def cyl(r, h, p, d=(0, 0, 1)):
    return Part.makeCylinder(r, h, V(*p), V(*d))


def bosses():
    """(panel y, Z) of each board hole, from the board frame."""
    out = {}
    for ref, h in BK['board_holes'].items():
        out[ref] = (h['panel_Y'], -PT - h['depth'])
    return out


def build_shape():
    s = pbox(XA, YA, XB, YB, Z0, Z1)
    ribs = [pbox(XA, YA, XA + T, YB, Z1, ZR),                         # left
            pbox(XA, YA, XB, YA + T, Z1, ZR),                         # top
            pbox(XA, YB - T, XB, YB, Z1, ZR),                         # bottom
            pbox(XB - T, YA, XB, YB, Z1, ZR)]                         # right spine
    cols = sorted({x for x, _ in JACKS.values()})
    rows = sorted({y for _, y in JACKS.values()})
    for a, b in zip(cols, cols[1:]):
        xm = (a + b) / 2
        ribs.append(pbox(xm - T / 2, YA, xm + T / 2, YB, Z1, ZR))
    for a, b in zip(rows, rows[1:]):
        ym = (a + b) / 2
        ribs.append(pbox(XA, ym - T / 2, XB, ym + T / 2, Z1, ZR))
    s = s.multiFuse(ribs)
    holes = bosses()
    parts = []
    for ref, (py, z) in holes.items():
        Y = PH - py
        parts.append(cyl(BOSS_R, BX - POST_X0, (POST_X0, Y, z), (1, 0, 0)))
        if z < ZR:                                                     # H2: fin back to the deep edge
            parts.append(pbox(FIN[0], py - FIN[1] / 2, XB, py + FIN[1] / 2, Z1, z))
            parts.append(pbox(POST_X0, py - BOSS_R, XB, py + BOSS_R, z + BOSS_R, z - BOSS_R))
            # 45 degree support under the part of the boss beyond the fin (print: front face down).
            o = BX - XB
            tri = Part.makePolygon([V(XB, PH - py - BOSS_R, z), V(BX, PH - py - BOSS_R, z),
                                    V(BX, PH - py - BOSS_R, z + BOSS_R), V(XB, PH - py - BOSS_R, z + BOSS_R + o),
                                    V(XB, PH - py - BOSS_R, z)])
            parts.append(Part.Face(tri).extrude(V(0, 2 * BOSS_R, 0)))
        else:                                                          # H1 post beside the slot / H3 on the spine:
            top = YA + T if py < YA else py + BOSS_R                   # solid from the panel rear to the axis
            parts.append(pbox(POST_X0, py - BOSS_R, XB, top, Z0, z - BOSS_R))
            parts.append(pbox(XB, py - BOSS_R, BX, py + BOSS_R, Z0, z))
    s = s.multiFuse(parts).removeSplitter()
    cuts = []
    for x, y in JACKS.values():
        X, Y = W(x, y)
        cuts.append(cyl(BORE_R, 80, (X, Y, -70)))
        cuts.append(cyl(POCKET_R, 80, (X, Y, Z0 - LAND - 80)))
    for ref, (py, z) in holes.items():
        cuts.append(cyl(INSERT_R, 20, (POST_X0 - 5, PH - py, z), (1, 0, 0)))
    cutter = cuts[0].multiFuse(cuts[1:])
    return s.cut(cutter).removeSplitter(), holes


def check(shape, holes):
    out = {}
    assert shape.isValid() and len(shape.Solids) == 1, 'one valid solid'
    # Jack envelopes (frame R9.5 from the land down to the lug ends) and bushings.
    env = []
    for x, y in JACKS.values():
        X, Y = W(x, y)
        env.append(cyl(FRAME_R, JACK_DEPTH, (X, Y, Z0 - LAND - JACK_DEPTH)))   # land face .. lug ends
        env.append(cyl(4.77, 10, (X, Y, -9)))
    out['jack_overlap_mm3'] = round(shape.common(env[0].multiFuse(env[1:])).Volume, 4)
    assert out['jack_overlap_mm3'] < 1e-6, out
    # Slot opening, projected through the backer.
    sw, sh = SLOT['size_mm']
    sx, sy = SLOT['XY']
    r = sh / 2
    slot = pbox(sx - sw / 2 + r, sy - r, sx + sw / 2 - r, sy + r, 0, -60)
    for ex in (sx - sw / 2 + r, sx + sw / 2 - r):
        slot = slot.fuse(cyl(r, 60, (ex, PH - sy, -60)))
    out['slot_overlap_mm3'] = round(shape.common(slot).Volume, 4)
    assert out['slot_overlap_mm3'] < 1e-6
    # Board parts: every courtyard as a prism of its part height above the F face; none may touch.
    prisms = []
    for ref, (x0, y0, x1, y1, h) in G['courtyards_mm'].items():
        if ref in ('J1', 'J2', 'J3'):
            h = 17.0                     # box header + plugged IDC socket + ribbon bend
        d0 = BRD['board_gap'] + G['board_mm'][0] - x1
        d1 = BRD['board_gap'] + G['board_mm'][0] - x0
        prisms.append(pbox(BX - h, BRD['board_Y0'] + y0, BX, BRD['board_Y0'] + y1, -PT - d0, -PT - d1))
    near = shape.common(pbox(BX - 18.0, 0, BX, PH, 0, -60))       # the backer within 18 mm of the F face
    hits = [p for p in prisms if p.BoundBox.intersect(near.BoundBox)]
    out['part_courtyard_overlap_mm3'] = round(sum(near.common(p).Volume for p in hits
                                                  if any(b.BoundBox.intersect(p.BoundBox) for b in near.Solids)), 4)
    assert out['part_courtyard_overlap_mm3'] < 1e-6, out
    # Nothing behind the board face.
    y0, y1 = BRD['panel_Y_span']
    d0, d1 = BRD['depth_span']
    out['board_body_overlap_mm3'] = round(shape.common(pbox(BX, y0, BX + 1.6, y1, -PT - d0, -PT - d1)).Volume, 4)
    assert out['board_body_overlap_mm3'] < 1e-6
    # Boss axes on the board holes: the insert bore is open at the board face.
    for ref, (py, z) in holes.items():
        p = V(BX - 0.05, PH - py, z)
        assert not shape.isInside(p, 1e-4, True), (ref, 'bore not on the hole axis')
        q = V(BX - 0.05, PH - py, z + INSERT_R + 0.6)
        assert shape.isInside(q, 1e-4, True), (ref, 'no boss face round the bore')
    out['boss_holes_panel_y_depth'] = {ref: [py, round(-PT - z, 3)] for ref, (py, z) in holes.items()}
    bb = shape.BoundBox
    out['envelope_mm'] = [round(bb.XLength, 2), round(bb.YLength, 2), round(bb.ZLength, 2)]
    out['volume_cm3'] = round(shape.Volume / 1000, 2)
    return out


def build():
    shape, holes = build_shape()
    report = check(shape, holes)
    doc = App.newDocument(NAME.replace('-', '_'))
    obj = doc.addObject('Part::Feature', 'BackerAssemblyFrame')
    obj.Shape = shape
    printed = shape.copy()
    printed.rotate(V(0, 0, 0), V(1, 0, 0), 180)          # front face down, ribs up
    printed.translate(V(0, 0, -printed.BoundBox.ZMin))
    pobj = doc.addObject('Part::Feature', 'BackerPrintOrientation')
    pobj.Shape = printed
    doc.recompute()
    doc.saveAs(str(HERE / f'{NAME}.FCStd'))
    printed.exportStep(str(HERE / f'{NAME}.step'))
    mesh = MeshPart.meshFromShape(Shape=printed, LinearDeflection=0.02, AngularDeflection=0.15)
    assert mesh.isSolid() and not mesh.hasNonManifolds()
    mesh.write(str(HERE / f'{NAME}.stl'))
    # Assembly-frame mesh for renders (research only).
    asm = MODULE / 'research/assembly'
    asm.mkdir(parents=True, exist_ok=True)
    MeshPart.meshFromShape(Shape=shape, LinearDeflection=0.04, AngularDeflection=0.25).write(str(asm / 'print.stl'))
    report['print_bed_footprint_mm'] = [round(printed.BoundBox.XLength, 2), round(printed.BoundBox.YLength, 2)]
    report['print_height_mm'] = round(printed.BoundBox.ZLength, 2)
    report['mesh_facets'] = mesh.CountFacets
    (HERE / 'checks.json').write_text(json.dumps(report, indent=1) + '\n')
    print(json.dumps(report, indent=1))


build()
