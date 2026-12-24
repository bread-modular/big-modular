"""FreeCAD generator for push-on knobs for RV09 tall trimmer pots and their puller.

Run TZ=UTC mechanical/knobs/tools/build_knobs.sh from the repository root.
All widths and styles share one blind bore. Its 20 teeth engage alternate grooves
of the 40-tooth knurl. The tips close in first, the round wall follows, then both
stay parallel for the final 2 mm so the shaft can stop short of the roof.

Each style folder gets all four widths, in print orientation (top on the bed,
shaft opening up, pointer toward -Y). The plain knob has a paint pocket. The
two-color STLs share coordinates for a multipart print. Glue-up and solid-pointer
pairs are bedded separately for assembly after printing. The puller lies on its side.
"""

import json
import math
import os
import zipfile
from functools import lru_cache
from pathlib import Path

import FreeCAD as App
import MeshPart
import Part

V = App.Vector
KNOB = Path(os.environ.get('KNOB_DIR', Path(__file__).resolve().parents[1]))
REFERENCE = KNOB / 'tools/reference'
GEO = json.loads((REFERENCE / 'panel.json').read_text())
POT_MODEL = REFERENCE / 'RV09_proxy.step'
OUT = KNOB
RESEARCH = KNOB / 'research'
NAME = 'knob'

# Shell (knob frame: Z0 = open end facing the panel, Z = KNOB_H top face, pointer toward +Y)
# The key identifies the same width in every style folder.
SIZES = {
    'wide': {'d_base': 16.0, 'd_top': 15.0, 'flutes': 20, 'flute_depth': 0.4},
    'slim': {'d_base': 13.0, 'd_top': 12.2, 'flutes': 16, 'flute_depth': 0.3},
    'slimmer': {'d_base': 11.5, 'd_top': 10.8, 'flutes': 14, 'flute_depth': 0.25},
    'slimmest': {'d_base': 10.0, 'd_top': 9.4, 'flutes': 12, 'flute_depth': 0.2},
}
KNOB_H = 13.5            # = BORE_DEPTH + 2.0 mm roof
BASE_CHAMFER = 0.4
TOP_CHAMFER = 0.6
FLUTE_R = 1.2
SHELL_WALL_MIN = 1.35    # solid wall between the bore and a flute, the hoop behind the teeth: three printed lines

# Shaft grip
SHAFT_D = 6.0            # RV09 shaft, over the knurl too (asserted against the proxy model)
SHAFT_D_MIN = 5.9        # Song Huei R0904N drawing R09N-003: 6.0 +0/-0.1
KNURL_TEETH = 40         # shaft type KQ (Song Huei shaft-type sheet; Thonk sells R0904N-...-KQ)
KNURL_L = 7.0            # knurl length from the shaft tip (KQ, L = 25)
KNURL_DEPTH = 0.2        # assumed V groove depth: not on the drawing, not measured
POT_BODY_H = 6.8         # carrier to the pot body top (proxy model, nominal)
SHAFT_L = 18.0           # shaft above the pot body top (user, measured 2026-11-10; proxy: 16.0)
SHAFT_PAST_PANEL = 13.0  # shaft tip above the panel front (user, "about 13 mm")
SHAFT_PANEL_TOL = 0.3    # allowed between that and POT_BODY_H + SHAFT_L on either panel
BORE_DEPTH = 11.5        # shaft tip stops on the bore roof: SHAFT_PAST_PANEL - 1.5 mm under the knob
BORE_D = 6.2             # round bore at the start of the teeth
SPLINES = 20             # teeth in the bore: one for every second knurl groove
SPLINE_L = 6.0           # teeth from the bore roof down; they stay on the knurl
SPLINE_LEAD = 0.6        # below that the teeth run out to nothing
TOOTH_ANGLE = 90.0       # included angle of a tooth
TOOTH_GAP_MIN = 0.18     # bore wall between neighbouring teeth, mm
GUIDE_DRAFT = 0.1        # increase in diameter at the mouth
MOUTH_CHAMFER = 0.3
LINE_W = 0.45            # nominal printed line width

# Depth from the open end. The tips converge from 5.5 to 9.5 mm; the wall
# converges only from 8.5 to 9.5 mm. Tooth height is constant from 8.5 mm on.
WALL_START = 8.5
WALL_END = 9.5
GRIP_D = 6.10            # round bore from WALL_END to the roof
TIP_START_D = 5.75       # first full tooth, just after the lead-in
TOOTH_H = 0.375          # radial height where the teeth follow the wall

# Pointer pocket on the top face
POINTER_W = 1.6
POINTER_DEPTH = 0.6
POINTER_R0 = 1.5         # inner end (pocket centreline radius)
POINTER_RIM = 0.8        # wall left between the pocket and the top chamfer

# Two-colour knob: a pointer inlay in a second filament instead of the pocket, flush with the top face
INLAY_W = 1.8            # user, 2026-11-12: 2.4 printed "too wide"
INLAY_R0 = 0.0           # inner end from the knob centre
INLAY_RIM = 1.0          # body left between the outer end and the top chamfer: two first-layer lines (user: "don't go close to the edge")
FIRST_LAYER_H = 0.2      # Bambu Lab P2S, 0.4 mm nozzle: first layer height of every process profile
FIRST_LAYER_LINE_W = 0.48    # and its first layer line width (120 % of the nozzle)
LAYER_H = 0.2            # layer height the pointer depth is cut for (0.20 mm Standard)
INLAY_LAYERS = 5         # user, 2026-11-12: five layers of the second colour (was one, then three)
INLAY_DEPTH = round(FIRST_LAYER_H + (INLAY_LAYERS - 1) * LAYER_H, 6)
INLAY_LINES_MIN = 3      # whole first-layer lines across the pointer
INLAY_AREA_MIN = 4.5     # mm2 of pointer on the bed, so the small island sticks
INLAY_ROOF_MIN = 0.8     # solid roof left between the pointer and the bore: four layers

# Glue-up: leave the grip's roof at its calibrated height above the bed. Only the face disc
# adds height; its two integral keys enter blind sockets, not the shaft bore.
CAP_T = 0.8             # shallow enough to see the body through the pointer window
KEY_R = 0.9             # round key radius; same end radius on the longer key
KEY_SPAN = 1.4          # centre distance of the longer key's round ends
KEY_H = 1.0
KEY_GAP = 0.20          # per side, slip fit
KEY_END_GAP = 0.20      # space for glue; disc seats on the flat face, not the key tips

# Solid pointer: the grip stands on the rim and its integral spoke. Recess the background,
# not the mark. Leave two layers of headroom above the disc for glue and slight bridge sag.
FACE_RIM = 1.0          # flat ring on the bed, inside the top chamfer
FACE_DEPTH = 1.2        # from the tip of the pointer to the hidden glue surface
FACE_T = 0.8            # four layers, flat on either side
FACE_GAP = 0.20         # lateral clearance at both the circular seat and the open notch
SPOKE_TIP_Y = 0.5       # centre of rounded end; reaches slightly across centre on small knobs

# Puller: spring tongs (tool frame: X across the legs, Y = width, Z0 = panel front)
PULL_W = 10.0            # leg width = print height
PULL_T = 2.8             # leg and arch thickness (the spring)
PULL_OPEN_R = 9.0        # hook tips when free: drops over the wide knob
PULL_LIP = 2.0           # hook length from the leg inner face
PULL_HOOK_T = 0.8        # two 0.4 mm perimeters; has to pass under the knob base
PULL_NOSE = (0.6, 0.4)   # lead-in on the hook tip: length, tip thickness
PULL_ROOT = 0.4          # 45 deg hook root, clear of the knob base chamfer
PULL_HEEL = 1.0          # chamfer on the outer bottom corner
PULL_LEG = 44.0          # straight leg below the arch
PULL_GRIP = (18.0, 34.0)   # ridged zone on the legs; squeezed at its middle
PULL_RIDGE = (2.0, 0.5)    # pitch, height
PULL_TIP_R = {'wide': 6.2, 'slim': 4.7, 'slimmer': 3.95, 'slimmest': 3.5}   # hook tips closed under the knob base
PULL_E = 2500.0          # MPa, nominal PLA: squeeze force only (the strain does not depend on it)
PULL_STRAIN_MAX = 0.015  # hook tips squeezed together, no knob between them
PULL_HOOK_CLEAR_MIN = 0.2    # hook top to the knob base, tongs seated on the panel
PULL_OVERLAP_MIN = 8.0       # mm2 of knob base over the two hooks
PULL_SPACE_MIN = 1.5

# Panel context
SCREW_HEAD_R = 3.0       # M3 pan head on the rails (the standoff head radius is in reference/panel.json)
PRINT_PANEL_T = 2.0      # 3D-printed front panel


def radius_at(size, z):
    return (size['d_base'] - (size['d_base'] - size['d_top']) * z / KNOB_H) / 2


def tooth():
    """Triangular rib on +X. Extend the final straight section past the roof for a clean cut."""
    wall = BORE_D / 2
    back = wall + 0.2                      # root inside the knob wall
    flank = math.tan(math.radians(TOOTH_ANGLE / 2))
    z_s = BORE_DEPTH - SPLINE_L
    profile = [(z_s - SPLINE_LEAD, wall), (z_s, TIP_START_D / 2),
               (WALL_START, wall - TOOTH_H), (WALL_END, GRIP_D / 2 - TOOTH_H),
               (BORE_DEPTH + 0.5, GRIP_D / 2 - TOOTH_H)]
    wires = []
    for z, tip in profile:
        half = (back - tip) * flank
        wires.append(Part.makePolygon([V(tip, 0, z), V(back, half, z), V(back, -half, z), V(tip, 0, z)]))
    solid = Part.makeLoft(wires, True, True)
    assert solid.isValid() and solid.Volume > 0
    return solid


@lru_cache(maxsize=1)
def bore():
    """One shared cutter in the knob frame (open end at Z0). Never transform it in place."""
    wall = BORE_D / 2
    z0, z_g = -1.0, BORE_DEPTH - SPLINE_L - SPLINE_LEAD

    def guide(z):
        return wall + GUIDE_DRAFT / 2 * (z_g - z) / z_g

    cut = Part.makeCylinder(wall, WALL_START - z_g, V(0, 0, z_g))
    cut = cut.fuse(Part.makeCone(wall, GRIP_D / 2, WALL_END - WALL_START, V(0, 0, WALL_START)))
    cut = cut.fuse(Part.makeCylinder(GRIP_D / 2, BORE_DEPTH - WALL_END, V(0, 0, WALL_END)))
    cut = cut.fuse(Part.makeCone(guide(z0), wall, z_g - z0, V(0, 0, z0)))
    cut = cut.fuse(Part.makeCone(guide(MOUTH_CHAMFER) + MOUTH_CHAMFER - z0, guide(MOUTH_CHAMFER),
                                 MOUTH_CHAMFER - z0, V(0, 0, z0))).removeSplitter()
    teeth = []
    for k in range(SPLINES):
        teeth.append(tooth())
        teeth[-1].rotate(V(0, 0, 0), V(0, 0, 1), k * 360 / SPLINES)
    cut = cut.cut(teeth)
    assert cut.isValid() and len(cut.Solids) == 1, 'bore must be one valid solid'
    return cut


def check_grip(body):
    """Check the actual bore sections in every finished body, just inside the roof at the end."""
    mid = (BORE_D + GRIP_D) / 2
    sections = [(BORE_DEPTH - SPLINE_L, BORE_D, TIP_START_D),
                (WALL_START, BORE_D, BORE_D - 2 * TOOTH_H),
                ((WALL_START + WALL_END) / 2, mid, mid - 2 * TOOTH_H),
                (WALL_END, GRIP_D, GRIP_D - 2 * TOOTH_H),
                (BORE_DEPTH - 1e-4, GRIP_D, GRIP_D - 2 * TOOTH_H)]
    for depth, wall, tip in sections:
        wires = body.slice(V(0, 0, 1), depth)
        assert len(wires) == 2, (depth, len(wires))
        inner = min(wires, key=lambda w: w.BoundBox.XLength)
        ds = [2 * math.hypot(v.X, v.Y) for v in inner.Vertexes]
        assert abs(max(ds) - wall) < 1e-4 and abs(min(ds) - tip) < 1e-4, (depth, min(ds), max(ds))
        assert sum(abs(d - tip) < 1e-4 for d in ds) == SPLINES, depth


def shell(size):
    rb, rt = size['d_base'] / 2, size['d_top'] / 2
    prof = [(0, 0), (rb - BASE_CHAMFER, 0), (radius_at(size, BASE_CHAMFER), BASE_CHAMFER),
            (radius_at(size, KNOB_H - TOP_CHAMFER), KNOB_H - TOP_CHAMFER), (rt - TOP_CHAMFER, KNOB_H), (0, KNOB_H)]
    pts = [V(r, 0, z) for r, z in prof]
    body = Part.Face(Part.makePolygon(pts + pts[:1])).revolve(V(0, 0, 0), V(0, 0, 1), 360)
    # flutes follow the taper
    axis = V(rt - rb, 0, KNOB_H)
    axis.normalize()
    start = V(rb + FLUTE_R - size['flute_depth'], 0, 0) - axis * 2
    for k in range(size['flutes']):
        cutter = Part.makeCylinder(FLUTE_R, KNOB_H + 4, start, axis)
        cutter.rotate(V(0, 0, 0), V(0, 0, 1), (k + 0.5) * 360 / size['flutes'])
        body = body.cut(cutter)
    return body


def pointer_pocket(size):
    r1 = size['d_top'] / 2 - TOP_CHAMFER - POINTER_RIM - POINTER_W / 2
    z = KNOB_H - POINTER_DEPTH
    slot = Part.makeBox(POINTER_W, r1 - POINTER_R0, POINTER_DEPTH + 1, V(-POINTER_W / 2, POINTER_R0, z))
    for y in (POINTER_R0, r1):
        slot = slot.fuse(Part.makeCylinder(POINTER_W / 2, POINTER_DEPTH + 1, V(0, y, z)))
    return slot.removeSplitter(), r1 + POINTER_W / 2


def knob(size):
    """Knob in the knob frame (open end at Z0)."""
    body = shell(size).cut(bore())
    pocket, _ = pointer_pocket(size)
    body = body.cut(pocket).removeSplitter()
    assert body.isValid() and len(body.Solids) == 1, 'knob must be one valid solid'
    return body


def pointer_inlay(size):
    """Second-colour pointer (knob frame): a bar with round ends in the top INLAY_DEPTH of the
    knob, from INLAY_R0 out to INLAY_RIM short of the top chamfer, so the body closes around it
    in every layer."""
    z = KNOB_H - INLAY_DEPTH
    y0 = INLAY_R0 + INLAY_W / 2
    y1 = size['d_top'] / 2 - TOP_CHAMFER - INLAY_RIM - INLAY_W / 2
    assert y1 > y0, 'no room for the pointer'
    inlay = Part.makeBox(INLAY_W, y1 - y0, INLAY_DEPTH, V(-INLAY_W / 2, y0, z))
    for y in (y0, y1):
        inlay = inlay.fuse(Part.makeCylinder(INLAY_W / 2, INLAY_DEPTH, V(0, y, z)))
    inlay = inlay.removeSplitter()
    assert inlay.isValid() and len(inlay.Solids) == 1, 'pointer inlay must be one valid solid'
    assert math.isclose(inlay.common(shell(size)).Volume, inlay.Volume, abs_tol=1e-6), 'pointer inlay must be inside the knob'
    return inlay


def to_print(shape):
    """Knob frame -> print frame: top face down on the bed."""
    out = shape.copy()
    out.rotate(V(0, 0, 0), V(1, 0, 0), 180)
    out.translate(V(0, 0, KNOB_H))
    return out


def puller_flex():
    """Half tongs per newton of squeeze at the grip middle (crown fixed by symmetry, bending only):
    toe-in rotation, inward and downward shift at the squeeze point, peak strain. The leg below
    the squeeze point carries no moment, so it moves as a rigid body."""
    xc, zp = PULL_OPEN_R + PULL_LIP + PULL_T / 2, sum(PULL_GRIP) / 2
    ei = PULL_E * PULL_W * PULL_T ** 3 / 12
    n = 2000
    pts = [(xc, zp + (PULL_LEG - zp) * (i + 0.5) / n, (PULL_LEG - zp) / n) for i in range(n)]
    pts += [(xc * math.cos(a), PULL_LEG + xc * math.sin(a), xc * math.pi / 2 / n)
            for a in ((i + 0.5) * math.pi / 2 / n for i in range(n))]
    return {'pivot': (xc, zp),
            'theta': sum((z - zp) * ds for x, z, ds in pts) / ei,
            'dx': sum((z - zp) ** 2 * ds for x, z, ds in pts) / ei,
            'dz': sum((z - zp) * (xc - x) * ds for x, z, ds in pts) / ei,
            'strain': (PULL_LEG + xc - zp) * PULL_T / 2 / ei}


def puller_tip_r(flex, force):
    """Hook tip radius at a squeeze force."""
    (xc, zp), a = flex['pivot'], flex['theta'] * force
    return xc - flex['dx'] * force + (PULL_OPEN_R - xc) * math.cos(a) - zp * math.sin(a)


def puller_force(flex, tip_r):
    """Squeeze force that brings the hook tips to a radius."""
    lo, hi = 0.0, 100.0
    for _ in range(60):
        mid = (lo + hi) / 2
        lo, hi = (mid, hi) if puller_tip_r(flex, mid) > tip_r else (lo, mid)
    return (lo + hi) / 2


def puller(tilt):
    """Free tongs in the tool frame. The hooks hang down by `tilt` (rad) so they are level once
    the legs have toed in onto the wide knob."""
    xi = PULL_OPEN_R + PULL_LIP
    xo = xi + PULL_T
    slope, thick = math.tan(tilt), PULL_HOOK_T / math.cos(tilt)

    def foot(x):
        return (x - PULL_OPEN_R) * slope

    outer = [(PULL_OPEN_R, 0), (xo - PULL_HEEL, foot(xo - PULL_HEEL)), (xo, foot(xo) + PULL_HEEL)]
    pitch, height = PULL_RIDGE
    for k in range(int((PULL_GRIP[1] - PULL_GRIP[0]) / pitch)):
        z = PULL_GRIP[0] + k * pitch
        outer += [(xo, z), (xo + height, z + pitch / 2)]
    outer += [(xo, PULL_GRIP[1]), (xo, PULL_LEG)]
    inner = [(xi, PULL_LEG), (xi, foot(xi) + thick + PULL_ROOT), (xi - PULL_ROOT, foot(xi - PULL_ROOT) + thick),
             (PULL_OPEN_R + PULL_NOSE[0], foot(PULL_OPEN_R + PULL_NOSE[0]) + thick),
             (PULL_OPEN_R, PULL_NOSE[1]), (PULL_OPEN_R, 0)]

    def line(pts, side):
        return Part.makePolygon([V(side * x, 0, z) for x, z in pts]).Edges

    top = PULL_LEG
    edges = line(outer, 1) + line(outer, -1) + line(inner, 1) + line(inner, -1)
    edges += [Part.Arc(V(r, 0, top), V(0, 0, top + r), V(-r, 0, top)).toShape() for r in (xi, xo)]
    face = Part.Face(Part.Wire(Part.__sortEdges__(edges)))
    body = face.extrude(V(0, PULL_W, 0))
    body.translate(V(0, -PULL_W / 2, 0))
    assert body.isValid() and len(body.Solids) == 1 and body.Volume > 0, 'puller must be one valid solid'
    return body


def puller_closed(body, flex, force):
    """Both legs below the squeeze point at a squeeze force, seated on the panel."""
    xc, zp = flex['pivot']
    leg = body.common(Part.makeBox(40, 40, zp + 5, V(0, -20, -5)))
    leg.rotate(V(xc, 0, zp), V(0, 1, 0), math.degrees(flex['theta'] * force))
    leg.translate(V(-flex['dx'] * force, 0, -flex['dz'] * force))
    legs = Part.makeCompound([leg, leg.mirror(V(0, 0, 0), V(1, 0, 0))])
    legs.translate(V(0, 0, -legs.BoundBox.ZMin))
    return legs


def puller_space():
    """Free tongs on each big knob, one leg above and one below it (panel Y): plan gap, mm."""
    big = GEO['big_knob']
    pots = {p['ref']: p['shaft_XY'] for p in GEO['pots']}
    knob_r = max(size['d_base'] for size in SIZES.values()) / 2
    reach = PULL_OPEN_R + PULL_LIP + PULL_T + PULL_RIDGE[1]
    out = {}
    for ref in big['refs']:
        cx, cy = pots[ref]
        others = {
            'to_small_knob': [(xy, big['small_knob_R_mm']) for r, xy in pots.items() if r not in big['refs']],
            'to_big_knob': [(pots[r], knob_r) for r in big['refs'] if r != ref],
            'to_jack_nut': [(j['XY'], big['jack_nut_R_mm']) for j in GEO['jacks']],
            'to_standoff_screw_head': [(xy, GEO['mount_standoffs']['panel_bolt_head_R_mm'])
                                       for xy in GEO['mount_standoffs']['XY_mm']],
            'to_rail_screw_head': [(h[:2], SCREW_HEAD_R) for h in GEO['rail_holes_mm']],
        }
        for key, circles in others.items():
            for (x, y), r in circles:
                # legs: |dx| <= PULL_W / 2, PULL_OPEN_R <= |dy| <= reach
                gap = math.hypot(max(abs(x - cx) - PULL_W / 2, 0),
                                 max(PULL_OPEN_R - abs(y - cy), abs(y - cy) - reach, 0)) - r
                out[key] = min(out.get(key, gap), gap)
        out['to_panel_end'] = min(out.get('to_panel_end', 1e9), cy - reach, GEO['panel_mm'][1] - cy - reach)
        out['to_panel_side'] = min(out.get('to_panel_side', 1e9), cx - PULL_W / 2, GEO['panel_mm'][0] - cx - PULL_W / 2)
    assert min(out.values()) >= PULL_SPACE_MIN, out
    return {k: round(v, 3) for k, v in out.items()}


def build_puller(pot, pot_top):
    """Export the puller; check it closed on each knob width on both panels."""
    flex = puller_flex()
    force = {key: puller_force(flex, r) for key, r in PULL_TIP_R.items()}
    tilt = flex['theta'] * force['wide']
    body = puller(tilt)
    seat = GEO['panel_rear_seat_Z_mm']
    gaps = {'fr4': pot_top - BORE_DEPTH - seat - GEO['panel_pcb_thickness_mm'],
            'print': pot_top - BORE_DEPTH - seat - PRINT_PANEL_T}
    flat = PULL_LIP - PULL_ROOT       # level part of the hook top
    report = {'file': f'{NAME}-puller',
              'tongs_mm': {'w': PULL_W, 'leg_t': PULL_T, 'height': round(body.BoundBox.ZLength, 3),
                           'width': round(body.BoundBox.XLength, 3), 'opening': 2 * PULL_OPEN_R,
                           'hook_t': PULL_HOOK_T, 'hook_len': PULL_LIP,
                           'hook_hang_deg': round(math.degrees(tilt), 2)},
              'strain_tips_together': round(flex['strain'] * puller_force(flex, 0.0), 4),
              'space_mm': puller_space(), 'on': {}}
    assert report['strain_tips_together'] <= PULL_STRAIN_MAX, report
    for key, size in SIZES.items():
        tip = PULL_TIP_R[key]
        legs = puller_closed(body, flex, force[key])
        hooks = legs.common(Part.makeBox(2 * (tip + flat), 40, 5, V(-tip - flat, -20, -1)))
        tip_cad = min(abs(v.X) for v in hooks.Vertexes)
        assert math.isclose(tip_cad, tip, abs_tol=0.02), (key, tip_cad)
        hook_top = hooks.BoundBox.ZMax
        on = {'hook_tip_r': round(tip_cad, 3), 'squeeze_N': round(force[key], 2),
              'strain': round(flex['strain'] * force[key], 4),
              'hook_tip_up_deg': round(math.degrees(flex['theta'] * force[key] - tilt), 2),
              'hook_top_above_panel': round(hook_top, 3), 'panel': {}}
        for panel, gap in gaps.items():
            fitted = knob(size)
            fitted.translate(V(0, 0, gap))
            shaft = pot.copy()
            shaft.translate(V(0, 0, gap))
            assert legs.common(fitted).Volume < 1e-6 and legs.common(shaft).Volume < 1e-6, (key, panel)
            pads = [Part.makeBox(flat, PULL_W, 0.05, V(x, -PULL_W / 2, gap)) for x in (tip, -tip - flat)]
            overlap = sum(fitted.common(p).Volume for p in pads) / 0.05
            on['panel'][panel] = {
                'hook_under_knob_base': round(gap - hook_top, 3),
                'to_knob': round(legs.distToShape(fitted)[0], 3),
                'to_pot_shaft': round(legs.distToShape(shaft)[0], 3),
                'hook_overlap_mm2': round(overlap, 2)}
            assert on['panel'][panel]['hook_under_knob_base'] >= PULL_HOOK_CLEAR_MIN, (key, panel, on)
            assert on['panel'][panel]['hook_overlap_mm2'] >= PULL_OVERLAP_MIN, (key, panel, on)
            if panel == 'fr4':
                # half legs in the knob frame, beside build()'s section-knob / section-pot
                half = legs.cut(Part.makeBox(40, 40, 80, V(-20, -40, -10)))
                half.rotate(V(0, 0, 0), V(0, 0, 1), 90)
                half.translate(V(0, 0, -gap))
                MeshPart.meshFromShape(Shape=half, LinearDeflection=0.01, AngularDeflection=0.1).write(
                    str(RESEARCH / f'section-puller-{key}.stl'))
        report['on'][key] = on
    flat_print = body.copy()
    flat_print.rotate(V(0, 0, 0), V(1, 0, 0), -90)
    flat_print.translate(V(0, 0, PULL_W / 2))
    assert abs(flat_print.BoundBox.ZMin) < 1e-6 and math.isclose(flat_print.BoundBox.ZMax, PULL_W, abs_tol=1e-6)
    report['facets'] = export(flat_print, 'puller', report['file'])
    bb = flat_print.BoundBox
    report['print_bbox'] = [round(v, 3) for v in (bb.XMin, bb.YMin, bb.ZMin, bb.XMax, bb.YMax, bb.ZMax)]
    return report


def export(shape, folder, name):
    (OUT / folder).mkdir(parents=True, exist_ok=True)
    mesh = MeshPart.meshFromShape(Shape=shape, LinearDeflection=0.01, AngularDeflection=0.1)
    assert mesh.isSolid() and not mesh.hasNonManifolds(), name
    mesh.write(str(OUT / folder / f'{name}.stl'))
    return mesh.CountFacets


TMF_TYPES = """<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
 <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
 <Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>
 <Default Extension="config" ContentType="text/xml"/>
</Types>
"""
TMF_RELS = """<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
 <Relationship Target="/3D/3dmodel.model" Id="rel-1" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>
</Relationships>
"""


def export_two_color(parts, name):
    """Optional 3MF with one object made of one part per colour, in the same print frame (body first,
    then the pointer). The parts are components of the one build item, and
    Metadata/model_settings.config (Bambu Studio / OrcaSlicer) names them and gives part N
    filament N. Two build items load as two objects in OrcaSlicer, the pointer (2 to 5 mm3) as a
    tiny object of its own. Returns the facet counts."""
    model = ['<?xml version="1.0" encoding="UTF-8"?>',
             '<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">',
             ' <metadata name="Application">big-modular mechanical/knobs/tools/build_knobs.py</metadata>',
             ' <resources>']
    config = ['<?xml version="1.0" encoding="UTF-8"?>', '<config>', f'  <object id="{len(parts) + 1}">',
              f'    <metadata key="name" value="{name}"/>', '    <metadata key="extruder" value="1"/>']
    facets = {}
    for i, (label, shape) in enumerate(parts, 1):
        mesh = MeshPart.meshFromShape(Shape=shape, LinearDeflection=0.01, AngularDeflection=0.1)
        assert mesh.isSolid() and not mesh.hasNonManifolds(), (name, label)
        points, tris = mesh.Topology
        model += [f'  <object id="{i}" name="{label}" type="model">', '   <mesh>', '    <vertices>']
        model += [f'     <vertex x="{p.x:.6g}" y="{p.y:.6g}" z="{p.z:.6g}"/>' for p in points]
        model += ['    </vertices>', '    <triangles>']
        model += [f'     <triangle v1="{a}" v2="{b}" v3="{c}"/>' for a, b, c in tris]
        model += ['    </triangles>', '   </mesh>', '  </object>']
        config += [f'    <part id="{i}" subtype="normal_part">', f'      <metadata key="name" value="{label}"/>',
                   f'      <metadata key="extruder" value="{i}"/>', '    </part>']
        facets[label] = len(tris)
    model += [f'  <object id="{len(parts) + 1}" name="{name}" type="model">', '   <components>']
    model += [f'    <component objectid="{i}"/>' for i in range(1, len(parts) + 1)]
    model += ['   </components>', '  </object>', ' </resources>', ' <build>',
              f'  <item objectid="{len(parts) + 1}"/>', ' </build>', '</model>']
    config += ['  </object>', '</config>']
    with zipfile.ZipFile(RESEARCH / f'{name}.3mf', 'w') as archive:
        for path, text in (('[Content_Types].xml', TMF_TYPES), ('_rels/.rels', TMF_RELS),
                           ('3D/3dmodel.model', '\n'.join(model) + '\n'),
                           ('Metadata/model_settings.config', '\n'.join(config) + '\n')):
            # fixed date: a rebuild writes the same bytes
            info = zipfile.ZipInfo(path, (2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            archive.writestr(info, text)
    return facets


def pot_on_knob():
    """RV09 proxy in the knob frame: shaft on the Z axis, shaft tip on the bore roof. The proxy
    shaft is stretched to the measured SHAFT_L; returns the pot and its tip height above the carrier."""
    pot = Part.read(str(POT_MODEL))
    sx, sy = GEO['pot_shaft_offset_mm'][0], -GEO['pot_shaft_offset_mm'][1]
    top = pot.BoundBox.ZMax
    tip = pot.common(Part.makeBox(40, 40, 2, V(-20, -20, top - 2))).BoundBox
    assert math.isclose(tip.XLength, SHAFT_D, abs_tol=1e-3) and math.isclose(tip.YLength, SHAFT_D, abs_tol=1e-3)
    assert math.isclose(tip.Center.x, sx, abs_tol=1e-3) and math.isclose(tip.Center.y, sy, abs_tol=1e-3)
    # body top = where the section drops from the body to the shaft collar
    below, above = (pot.common(Part.makeBox(40, 40, 0.1, V(-20, -20, POT_BODY_H + dz))).BoundBox.XLength
                    for dz in (-0.2, 0.1))
    assert below > 9.0 > above, 'pot body top is not at POT_BODY_H'
    grow = POT_BODY_H + SHAFT_L - top
    assert grow >= 0, 'the proxy shaft is longer than the measured one'
    if grow:
        pot = pot.fuse(Part.makeCylinder(SHAFT_D / 2, grow, V(sx, sy, top))).removeSplitter()
        top += grow
    assert pot.isValid() and len(pot.Solids) == 1 and math.isclose(pot.BoundBox.ZMax, top, abs_tol=1e-6)
    pot.translate(V(-sx, -sy, BORE_DEPTH - top))
    return pot, top


def space(size, pot_top):
    """Clearances on the panel front (panel frame, mm) and above it."""
    big = GEO['big_knob']
    r = size['d_base'] / 2
    pots = {p['ref']: p['shaft_XY'] for p in GEO['pots']}
    bigs = [pots[ref] for ref in big['refs']]
    others = [xy for ref, xy in pots.items() if ref not in big['refs']]

    def gap(pts, rad):
        return min(math.dist(a, b) for a in bigs for b in pts) - r - rad

    def rnd(v):
        return {k: rnd(x) for k, x in v.items()} if isinstance(v, dict) else round(v, 3)

    assert size['d_base'] <= big['reserve_D_mm'], 'knob must stay inside the big-knob reserve'
    seat = GEO['panel_rear_seat_Z_mm']
    front = {'fr4': seat + GEO['panel_pcb_thickness_mm'], 'print': seat + PRINT_PANEL_T}
    out = {
        'inside_reserve_radial': (big['reserve_D_mm'] - size['d_base']) / 2,
        'knob_to_knob': min(math.dist(a, b) for a in bigs for b in bigs if a != b) - 2 * r,
        'to_bare_pot_shaft': gap(others, SHAFT_D / 2),
        'to_small_knob': gap(others, big['small_knob_R_mm']),
        'to_jack_nut': gap([j['XY'] for j in GEO['jacks']], big['jack_nut_R_mm']),
        'to_standoff_screw_head': gap(GEO['mount_standoffs']['XY_mm'], GEO['mount_standoffs']['panel_bolt_head_R_mm']),
        'to_rail_screw_head': gap([h[:2] for h in GEO['rail_holes_mm']], SCREW_HEAD_R),
        'to_panel_side': min(min(x, GEO['panel_mm'][0] - x) for x, _ in bigs) - r,
        'shaft_past_panel_front': {k: pot_top - z for k, z in front.items()},
        'knob_base_above_panel': {k: pot_top - BORE_DEPTH - z for k, z in front.items()},
        'knob_top_above_panel': {k: pot_top - BORE_DEPTH + KNOB_H - z for k, z in front.items()},
    }
    flat = [v for v in out.values() if not isinstance(v, dict)] + list(out['knob_base_above_panel'].values())
    assert min(flat) >= 1.0, out
    # the two shaft measurements have to agree through the nominal stack, on either panel
    assert all(abs(v - SHAFT_PAST_PANEL) <= SHAFT_PANEL_TOL + 1e-9 for v in out['shaft_past_panel_front'].values()), out
    out['shaft_past_panel_measured'] = SHAFT_PAST_PANEL
    return rnd(out)


def cap_keys(radius, clearance, depth):
    """Round and oblong keys at the top of the grip. Enlarge the same profiles for the sockets."""
    x, y = radius - 1.8, -0.6
    r = KEY_R + clearance
    z = KNOB_H - depth
    pin = Part.makeCylinder(r, depth, V(-x, y, z))
    long = Part.makeBox(2 * r, KEY_SPAN, depth, V(x - r, y - KEY_SPAN / 2, z))
    for end in (-1, 1):
        long = long.fuse(Part.makeCylinder(r, depth, V(x, y + end * KEY_SPAN / 2, z)))
    return [pin, long.removeSplitter()]


def export_pair(folder, base, body, accent, label, offset):
    """Bed both parts independently. Offset is the accent's face height relative to the grip."""
    check_grip(body)
    parts = {}
    for suffix, part, dz in (('body', body, 0), (label, accent, offset)):
        bed = to_print(part)
        bed.translate(V(0, 0, dz))
        assert abs(bed.BoundBox.ZMin) < 1e-5, 'each part must sit flat on the bed'
        name = f'{base}-{suffix}'
        parts[name] = {'volume_mm3': round(part.Volume, 2), 'facets': export(bed, folder, name)}
    return parts


def build_glue_up(key, size):
    """Two single-colour jobs. Make and check the joint in assembly coordinates, then bed each part."""
    radius = size['d_top'] / 2 - TOP_CHAMFER
    depth = KEY_H + KEY_END_GAP
    roof = KNOB_H - depth - BORE_DEPTH
    assert roof >= INLAY_ROOF_MIN - 1e-6 and KEY_GAP > 0 and KEY_END_GAP > 0
    assert 3 * LAYER_H <= CAP_T <= INLAY_DEPTH and 2 * KEY_R >= 3 * LINE_W
    keys = cap_keys(radius, 0, KEY_H)
    sockets = cap_keys(radius, KEY_GAP, depth)
    blank = shell(size).cut(bore())
    body = blank.cut(sockets).removeSplitter()
    # The same rounded pointer as the AMS part, but a through-window, not a third print.
    window = pointer_inlay(size)
    window.translate(V(0, 0, CAP_T))
    disc = Part.makeCylinder(radius, CAP_T, V(0, 0, KNOB_H)).cut(window)
    cap = disc.fuse(keys).removeSplitter()
    for part in (body, cap):
        assert part.isValid() and len(part.Solids) == 1 and part.Volume > 0, key
    # The flat mates all the way around the window. No pocket can break into it, the bore or the side.
    landing = disc.Volume / CAP_T
    for pin, pocket in zip(keys, sockets):
        assert math.isclose(pin.common(pocket).Volume, pin.Volume, abs_tol=1e-6)
        assert math.isclose(pocket.common(blank).Volume, pocket.Volume, abs_tol=1e-6)
        assert pocket.distToShape(window)[0] >= 0.4, 'socket too close to the pointer'
        landing -= pocket.Volume / depth
    assert landing > 35 and body.common(cap).Volume < 1e-6, key
    assert len(body.fuse(cap).Solids) == 1, 'cap must sit on the body'
    reversed_cap = cap.copy()
    reversed_cap.rotate(V(), V(0, 0, 1), 180)
    assert body.common(reversed_cap).Volume > 1, 'keys should reject a backwards cap'

    parts = export_pair('glue-up', f'{NAME}-{key}', body, cap, 'cap', CAP_T)
    return {'height_mm': KNOB_H + CAP_T, 'disc_d_mm': 2 * radius,
            'landing_mm2': round(landing, 2), 'min_roof_mm': round(roof, 2), 'parts': parts}


def build_solid_pointer(key, size):
    """Cut the background out of the grip, then print it as a flat, slip-fit insert."""
    seat_r = size['d_top'] / 2 - TOP_CHAMFER - FACE_RIM
    floor = KNOB_H - FACE_DEPTH
    proud = FACE_DEPTH - FACE_T
    assert floor - BORE_DEPTH >= INLAY_ROOF_MIN - 1e-6 and proud >= LAYER_H
    assert FACE_T >= 4 * LAYER_H and FACE_GAP > 0 and FACE_RIM >= 2 * FIRST_LAYER_LINE_W
    assert INLAY_W >= INLAY_LINES_MIN * FIRST_LAYER_LINE_W

    def background(gap, height):
        # The notch opens to the edge. Offset the arc and both straight sides as well as the OD.
        r = INLAY_W / 2 + gap
        disc = Part.makeCylinder(seat_r - gap, height, V(0, 0, floor))
        end = Part.makeCylinder(r, height, V(0, SPOKE_TIP_Y, floor))
        slot = Part.makeBox(2 * r, seat_r, height, V(-r, SPOKE_TIP_Y, floor))
        notch = slot.fuse(end)
        return disc.cut(notch).removeSplitter(), notch

    seat, spoke = background(0, FACE_DEPTH)
    insert, _ = background(FACE_GAP, FACE_T)
    body = shell(size).cut(bore()).cut(seat).removeSplitter()
    for part in (body, insert):
        assert part.isValid() and len(part.Solids) == 1 and part.Volume > 0, key
    assert math.isclose(insert.common(seat).Volume, insert.Volume, abs_tol=1e-6)
    assert body.common(insert).Volume < 1e-6 and len(body.fuse(insert).Solids) == 1
    # The mark is solid all the way from the seat floor to the bed, joined to the rim.
    assert math.isclose(body.common(spoke).Volume, spoke.Volume, abs_tol=1e-6)
    assert insert.distToShape(spoke)[0] >= FACE_GAP - 1e-6

    parts = export_pair('solid-pointer', f'{NAME}-{key}-solid', body, insert, 'insert', -proud)
    return {'height_mm': KNOB_H, 'insert_d_mm': round(2 * (seat_r - FACE_GAP), 2),
            'pointer_above_insert_mm': round(proud, 2), 'min_roof_mm': round(floor - BORE_DEPTH, 2),
            'landing_mm2': round(insert.Volume / FACE_T, 2), 'parts': parts}


def build(key, size, pot, pot_top):
    """Export the plain and multipart knobs for this width in their respective style folders."""
    inlay = pointer_inlay(size)
    shaft = Part.makeCylinder(SHAFT_D / 2, BORE_DEPTH)
    wall = {'bore_to_flute_min': round(radius_at(size, BORE_DEPTH) - size['flute_depth'] - BORE_D / 2, 3),
            'base_face': round(size['d_base'] / 2 - BASE_CHAMFER - (BORE_D + GUIDE_DRAFT) / 2 - MOUTH_CHAMFER, 3),
            'top_over_bore': round(KNOB_H - BORE_DEPTH, 3),
            'top_under_pocket': round(KNOB_H - BORE_DEPTH - POINTER_DEPTH, 3)}
    assert wall['bore_to_flute_min'] >= SHELL_WALL_MIN, wall
    report = {'knob_mm': {'d_base': size['d_base'], 'd_top': size['d_top'], 'h': KNOB_H,
                          'flutes': size['flutes'], 'flute_depth': size['flute_depth']},
              'pointer_pocket_mm': {'w': POINTER_W, 'depth': POINTER_DEPTH,
                                    'r': [POINTER_R0 - POINTER_W / 2, round(pointer_pocket(size)[1], 3)]},
              'wall_mm': wall, 'space_mm': space(size, pot_top)}
    base = f'{NAME}-{key}'
    # the pointer: a rim of body around it, a solid roof under it, wide enough for whole lines, a
    # big enough island on the bed
    on_bed = to_print(inlay).common(Part.makeBox(40, 40, 1e-3, V(-20, -20, 0))).Volume / 1e-3
    report['two_color'] = {
        'pointer_mm': {'w': INLAY_W, 'depth': INLAY_DEPTH, 'layers': INLAY_LAYERS, 'layer_h': LAYER_H,
                       'r': [INLAY_R0, round(inlay.BoundBox.YMax, 3)],
                       'to_top_face_edge': round(size['d_top'] / 2 - TOP_CHAMFER - inlay.BoundBox.YMax, 3),
                       'first_layer_lines': round(INLAY_W / FIRST_LAYER_LINE_W, 2), 'on_bed_mm2': round(on_bed, 2),
                       'volume_mm3': round(inlay.Volume, 2)},
        'top_under_pointer': round(KNOB_H - BORE_DEPTH - INLAY_DEPTH, 3)}
    assert INLAY_RIM >= 2 * FIRST_LAYER_LINE_W and INLAY_W >= INLAY_LINES_MIN * FIRST_LAYER_LINE_W, report['two_color']
    assert on_bed >= INLAY_AREA_MIN and report['two_color']['top_under_pointer'] >= INLAY_ROOF_MIN, report['two_color']

    # The proxy shaft is a plain nominal cylinder, without knurl grooves. Only teeth may enter it.
    body = knob(size)
    check_grip(body)
    in_shaft = body.common(shaft).Volume
    assert body.common(pot).Volume - in_shaft < 1e-6, 'only the shaft may touch the knob'
    assert body.distToShape(Part.makeCylinder(SHAFT_D / 2, BORE_DEPTH - KNURL_L))[0] > 0, 'plain shaft must be free'
    printed = to_print(body)
    report['plain'] = {'file': base, 'in_nominal_plain_shaft_mm3': round(in_shaft, 3),
                       'volume_mm3': round(body.Volume, 1), 'facets': export(printed, 'plain', base)}
    bb = printed.optimalBoundingBox(False, False)
    assert abs(bb.ZMin) < 1e-5 and math.isclose(bb.ZMax, KNOB_H, abs_tol=1e-5), bb
    report['print_bbox'] = [round(v, 3) for v in (bb.XMin, bb.YMin, bb.ZMin, bb.XMax, bb.YMax, bb.ZMax)]

    # Use the SAME print transform for the two STLs: load together as parts, not independent objects.
    filled = shell(size).cut(bore())
    body2 = filled.cut(inlay).removeSplitter()
    assert body2.isValid() and len(body2.Solids) == 1, 'two-color body must be one valid solid'
    check_grip(body2)
    assert body2.common(inlay).Volume < 1e-6, 'pointer inlay overlaps the knob'
    assert math.isclose(body2.Volume + inlay.Volume, filled.Volume, abs_tol=1e-4), 'pointer inlay leaves a gap'
    assert len(body2.fuse(inlay).removeSplitter().Solids) == 1, 'pointer inlay must touch the knob'
    parts = [('body', to_print(body2)), ('pointer', to_print(inlay))]
    name = f'{base}-two-color'
    report['two_color']['parts'] = {label: export(part, 'two-color', f'{name}-{label}') for label, part in parts}
    if os.environ.get('KNOB_3MF') == '1':
        facets = export_two_color(parts, name)
        assert facets == report['two_color']['parts']

    half = Part.makeBox(40, 40, 40, V(0, -20, -10))
    for part, shape in (('knob', body.cut(half)), ('pot', pot.cut(half))):
        MeshPart.meshFromShape(Shape=shape, LinearDeflection=0.01, AngularDeflection=0.1).write(
            str(RESEARCH / f'section-{part}-{key}.stl'))
    return report


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    RESEARCH.mkdir(parents=True, exist_ok=True)
    builders = {'glue_up': (build_glue_up, 'KNOB_GLUE_ONLY'), 'solid_pointer': (build_solid_pointer, 'KNOB_SOLID_ONLY')}
    selected = [name for name, (_, flag) in builders.items() if os.environ.get(flag) == '1']
    variants = {name: {key: builders[name][0](key, size) for key, size in SIZES.items()}
                for name in selected or builders}
    if selected:
        print('knob report', json.dumps(variants))
        return
    pot, pot_top = pot_on_knob()
    # Each tooth has a groove to drop into. Check the tightest wall and largest tooth together.
    assert KNURL_TEETH % SPLINES == 0 and SPLINE_L + SPLINE_LEAD < KNURL_L
    assert BORE_DEPTH - SPLINE_L < WALL_START < WALL_END < BORE_DEPTH
    assert SHAFT_D < GRIP_D < BORE_D and BORE_D - 2 * TOOTH_H < TIP_START_D < BORE_D
    pitch = math.pi * GRIP_D / SPLINES
    flank = math.tan(math.radians(TOOTH_ANGLE / 2))
    gap = pitch - 2 * TOOTH_H * flank
    assert pitch > 2 * LINE_W and gap >= TOOTH_GAP_MIN, (pitch, gap)
    # Even allowing for the rounded tip of a printed line, the teeth reach into the knurl.
    rounded_tip = GRIP_D / 2 - TOOTH_H + LINE_W / 2 * (1 / math.sin(math.radians(TOOTH_ANGLE / 2)) - 1)
    assert SHAFT_D_MIN / 2 - rounded_tip >= KNURL_DEPTH / 2
    grip_report = {'knurl': {'teeth': KNURL_TEETH, 'length': KNURL_L, 'depth_assumed': KNURL_DEPTH,
                             'pitch': round(math.pi * SHAFT_D / KNURL_TEETH, 3)},
                   'teeth': SPLINES, 'tooth_angle_deg': TOOTH_ANGLE, 'tooth_length': SPLINE_L, 'tooth_lead': SPLINE_LEAD,
                   'tooth_pitch_min': round(pitch, 3), 'between_teeth_min': round(gap, 3),
                   'wall_taper_depths': [WALL_START, WALL_END], 'bore_d': [BORE_D, GRIP_D],
                   'tip_d': [TIP_START_D, BORE_D - 2 * TOOTH_H, GRIP_D - 2 * TOOTH_H], 'guide_draft_d': GUIDE_DRAFT}
    report = {'grip': grip_report, **variants,
              'sizes': {key: build(key, size, pot, pot_top) for key, size in SIZES.items()}}
    report['puller'] = build_puller(pot, pot_top)
    (RESEARCH / 'report.json').write_text(json.dumps(report, indent=2) + '\n')
    print('knob report', json.dumps(report))


main()
