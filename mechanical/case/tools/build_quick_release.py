"""Quick-release 70-degree stand for two 42 HP (single) or 84 HP (double/long) skiffs.

Build only this variant: mechanical/case/tools/build_quick_release.sh.
Original case, middle-frame, and bolt-on angle-joiner exports are never overwritten.

Design:
- Four identical extended-neck 45-degree dovetail cleats bolt ONCE onto the four outer
  side panels using the existing 78.5 x 20 mm M3 spacer sockets and existing M3x8 screws
  (same screw seats; 4 mm longer neck moves the original stands outboard). Each cleat
  has a clean 2.5 mm deep 45-degree conical detent pocket at its centre — zero nuts,
  zero glue, zero tiny inserts.
- Two mirrored skeletal stand plates slide onto the lower case cleats from behind
  (hard stop at the rear) and accept the upper case sliding straight down the 70-deg
  dovetail channels onto lower hard stops, with ~51 mm clear space between cases
  (24 mm setback, 45 mm vertical lift) while still printing as one rigid piece on a
  256 x 256 mm Bambu Lab P2S bed.
- Four 100% 3D-printed thumbscrews (solder-arm 45-degree stub thread style: Ø12 mm,
  3.0 mm pitch, 0.35 mm radial clearance, Ø24 mm 6-lobe ergonomic knob, 45-degree
  tapered pushing nose) thread directly into integral right-handed tapped holes in the
  stand plates' 9.3 mm back walls (printed vertical along Z for crisp, support-free
  threads). Tightening pushes the screw nose into the cleat's 45-degree detent pocket:
  positively locking the slide axis while wedging the 45-degree dovetail flanks dead-tight
  with zero wiggle — zero new metal hardware, zero nuts, zero glue.

All coordinates are original build_case assembly axes (X along the rails).
This is a CAD-checked prototype, not a tested lifting bracket or rated stand.
"""
import hashlib
import itertools
import json
import math
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_case as base
import build_middle_frame as common
import build_angle_joiner as aj
import FreeCAD as App
import Mesh
import MeshPart
import Part

V = App.Vector
CASE = base.CASE
TOL = 1e-3
FZ = 1e-4  # OCC fuzzy tolerance for helical thread booleans (same as solder-arm)

# --- Case stance (70-deg high-clearance stance, one-piece on 256 mm P2S bed) ---
ANGLE = 70.0                 # upper case tilt above horizontal (deg)
GAP_Y = 24.0                 # horizontal setback behind lower back-top edge (mm)
GAP_Z = 45.0                 # vertical lift above lower top face (mm) -> ~51 mm gap
MOUNT_Y, MOUNT_Z = base.STAND_MOUNT_Y, base.STAND_MOUNT_Z   # (25, 103.5), (25, 45)
Y_MID = sum(MOUNT_Y) / 2     # 64.25 mm
Z_MID = sum(MOUNT_Z) / 2     # 35.0 mm

# --- Cleat (permanent on case outer side panel, u = 0..H_CLEAT outward) ----
CLEAT_Y0 = 16.5              # symmetric about Y_MID = 64.25 (length 95.5 mm)
CLEAT_Y1 = 112.0
CLEAT_LEAD = 1.2             # end lead-in taper length at both Y ends
CLEAT_LEAD_INSET = 1.0       # Z narrowing at the very tip of each lead-in
# Keep the original receiver in its own coordinates. Extend only the straight
# neck toward the case; neither the screw seats nor the mating profiles scale.
STANDOFF = 4.0
SHOE_H = 6.5                 # original dovetail face in receiver coordinates
SHOE_NECK = 2.0              # start of 45-degree flank in receiver coordinates
H_CLEAT = STANDOFF + SHOE_H
CLEAT_NECK_H = STANDOFF + SHOE_NECK
CLEAT_RAMP_H = 3.5
CLEAT_RIM_CHAMFER = 0.4
CLEAT_NECK_HALF_Z = 15.0     # Z = 20..50 at neck (30 mm)
CLEAT_OUTER_HALF_Z = CLEAT_NECK_HALF_Z + CLEAT_RAMP_H   # 18.5 -> Z = 16.5..53.5 (37 mm)
CLEAT_SCREW_L = 8.0          # existing M3x8 socket head screws
CLEAT_GRIP = 2.0             # under-head bearing wall (4.2 mm engagement in spacer)
CLEAT_CB_DEPTH = H_CLEAT - CLEAT_GRIP  # 8.5 mm (3 mm head sits 5.5 mm recessed)

# 45-deg conical detent pocket on cleat outer face at (Y_MID, Z_MID)
DETENT_DEPTH = 2.5           # 8 mm solid wall behind pocket
DETENT_FLOOR_R = 3.5         # Ø7.0 mm flat floor (0.3 mm radial play over Ø6.4 mm screw tip)
DETENT_MOUTH_R = DETENT_FLOOR_R + DETENT_DEPTH  # 6.0 mm (Ø12.0 mm 45-deg funnel mouth)

# --- Stand plate (outer print bed face at u = PLATE_T) ---------------------
DOVETAIL_CLR = float(os.environ.get("QUICK_DOVETAIL_CLEARANCE", "0.20"))  # normal clearance per face
assert 0.15 <= DOVETAIL_CLR <= 0.45, "dovetail clearance must be 0.15..0.45 mm"
DOVETAIL_Z_CLR = DOVETAIL_CLR * math.sqrt(2.0)  # horizontal Z offset for 45-deg faces

STAND_INNER_U = 0.50         # receiver lip; add STANDOFF for assembled panel gap
CAVITY_BACK_U = SHOE_H + DOVETAIL_CLR  # 6.70 mm (inner floor of dovetail channel)
PLATE_T = 16.0               # outer flat print bed face at u = 16.0 (= FOOT_WIDTH, 16 mm tall)
BACK_WALL_T = PLATE_T - CAVITY_BACK_U   # 9.30 mm tapped thread land (>3 pitches!)
FRAME_T = 10.5               # 10.5 mm thick structural frame (no base-relief thinning notch!)
FRAME_INNER_U = PLATE_T - FRAME_T       # 5.50 mm before assembly offset

RECV_Z0 = 10.0               # receiver Z_local span: 50 mm tall
RECV_Z1 = 60.0
RECV_STOP_T = 6.5            # hard stop wall thickness behind cleat end
RECV_STOP_GAP = 0.05         # nominal clearance at hard stop for exact CAD boolean check
RECV_MOUTH_CHAMFER = 1.5     # flared entry chamfer at open dovetail mouth
BASE_RELIEF = aj.BASE_RELIEF # 3.65 mm (clears 3.15 mm base lip by 0.50 mm)
RELIEF_CLR = aj.RELIEF_CLR   # 0.50 mm

# Frame member sizes (reinforced for heavy double-width long cases)
CHORD_R = 5.5                # 11 mm wide chords between lower and upper receivers
CHORD_CLEAR = 9.0            # upper chord centre to joint rail screw axes (head r 2.75)
LEG_R = (9.0, 6.0)           # 18 mm -> 12 mm tapered rear leg (10.5 mm thick)
STRUT_R = 5.5                # 11 mm diagonal strut
JOINT_R = 4.0
ROUND = 2.0
FOOT = (258.0, 8.0)          # rear foot pad centre Y=258 (7.7 mm rear CoM margin, <252 mm P2S bed)
FOOT_WIDTH = aj.FOOT_WIDTH   # 16.0 mm
FOOT_LENGTH = aj.FOOT_LENGTH # 20.0 mm
FOOT_HEIGHT = aj.FOOT_HEIGHT # 8.0 mm
FOOT_ANCHOR = (FOOT[0] - 2.5, 4.0)  # (255.5, 4.0) so leg & strut blend cleanly onto foot top
RUBBER_PAD_SIZE = aj.RUBBER_PAD_SIZE
FRONT_PAD_Y = aj.FRONT_PAD_Y

# --- 100% 3D-printed thumbscrew (solder-arm 45-deg stub thread family) -----
THREAD = dict(r=6.0, depth=1.0, pitch=3.0, crest=0.5)   # Ø12.0 OD, Ø10.0 root, 3.0 mm pitch
THREAD_CLR = float(os.environ.get("QUICK_THREAD_CLEARANCE", "0.35"))  # proven on P2S solder-arm
assert 0.20 <= THREAD_CLR <= 0.55, "thread clearance must be 0.20..0.55 mm"
THREAD_LEAD_SLOPE = 0.70     # ~35 deg from vertical (prints support-free, clear of 45-deg flanks)
KNOB_R = 12.0                # Ø24.0 mm ergonomic 6-lobe grip
KNOB_H = 8.0                 # knob thickness (bed-contact head)
KNOB_LOBES = 6
KNOB_SCALLOP_R = 4.0
KNOB_CHAMFER = 0.8
COLLAR_H = 0.8               # 45-deg root reinforcement collar at knob shoulder
COLLAR_R = THREAD['r'] + 0.15  # 6.15 mm (clears tapped lead-in mouth even when screwed flush)
SHAFT_L = 14.5               # shoulder to flat pushing tip (total screw height = 22.5 mm)
TIP_FACE_R = 3.2             # Ø6.4 mm flat bearing face (32.2 mm^2)
TIP_CONE_H = THREAD['r'] - TIP_FACE_R  # 2.8 mm 45-deg nose taper from Ø12.0 OD to Ø6.4 tip
UNLOCK_TURNS = 1.5           # 1.5 turns = 4.5 mm retraction (hides tip 1.85 mm inside channel!)


def bounds(shape):
    b = shape.optimalBoundingBox(False, False)
    return [round(v, 6) for v in (b.XMin, b.XMax, b.YMin, b.YMax, b.ZMin, b.ZMax)]


def assert_solid(shape, label):
    assert shape.isValid() and len(shape.Solids) == 1, label
    return shape


def one(shape, label):
    s = shape.removeSplitter()
    if not s.isValid():
        s = shape
    assert s.isValid() and len(s.Solids) == 1, f'{label}: invalid or {len(s.Solids)} solids'
    return s.Solids[0]


def clear(a, b, label):
    return common.no_collision(a, b, label)


def rev_z(points):
    """Revolve polygon of (r, z) points 360 deg around +Z."""
    wire = Part.makePolygon([V(r, 0, z) for r, z in points] + [V(points[0][0], 0, points[0][1])])
    return Part.Face(wire).revolve(V(0, 0, 0), V(0, 0, 1), 360)


def cyl_z(r, z0, z1):
    return Part.makeCylinder(r, z1 - z0, V(0, 0, z0))


def frame(origin, x_axis, z_axis):
    """Proper right-handed placement (det = +1) with given origin, X and Z axes."""
    x = V(*x_axis).normalize()
    z = V(*z_axis).normalize()
    y = z.cross(x)
    return App.Placement(App.Matrix(
        x.x, y.x, z.x, origin[0],
        x.y, y.y, z.y, origin[1],
        x.z, y.z, z.z, origin[2],
        0, 0, 0, 1,
    ))


def place(shape, pl):
    return shape.transformed(pl.toMatrix(), True)


def thread_rod(spec, z0, z1, clr=0.0):
    """Right-handed 45-deg stub thread along +Z from z0 to z1 (identical to solder-arm).

    Ridge centre lies on +X at every z that is a multiple of pitch, so shifting by dz and
    rotating by +360*dz/pitch keeps mating threads perfectly phase-locked.
    """
    rM, d, p, c = spec['r'] + clr, spec['depth'], spec['pitch'], spec['crest']
    rm = rM - d
    start = (math.floor(z0 / p) - 1) * p
    height = (math.ceil(z1 / p) + 1) * p - start
    helix = Part.makeHelix(p, height, rm)
    helix.translate(V(0, 0, start))
    hw, e = c / 2 + d, 0.3
    pts = [
        V(rm - e, 0, start - hw - e),
        V(rm, 0, start - hw),
        V(rM, 0, start - c / 2),
        V(rM, 0, start + c / 2),
        V(rm, 0, start + hw),
        V(rm - e, 0, start + hw + e),
    ]
    ridge = Part.Wire(helix).makePipeShell([Part.makePolygon(pts + [pts[0]])], True, True)
    rod = cyl_z(rm, start - hw - 1, start + height + hw + 1).fuse(ridge, FZ)
    rod = rod.common(cyl_z(rM + 1, z0, z1), FZ)
    assert rod.isValid() and len(rod.Solids) == 1, 'thread rod boolean'
    ridge_area = d * (c + d)
    centroid = rm + d * (3 * c + 2 * d) / (3 * (2 * c + 2 * d))
    expected = math.pi * rm * rm * (z1 - z0) + ridge_area * 2 * math.pi * centroid * (z1 - z0) / p
    assert abs(rod.Volume - expected) / expected < 0.002, ('thread volume', rod.Volume, expected)
    return rod.Solids[0]


def tap_cutter(spec, clr, z0, z1):
    """Single-solid internal thread cutter along +Z from z0 to z1 with a support-free lead-in cone at z0."""
    rM, d = spec['r'] + clr, spec['depth']
    rm = rM - d
    cutter = thread_rod(spec, z0 - 1.0, z1 + 1.0, clr)
    lead_r = rM + 0.35
    # 35-deg cone from z0 (mouth) inward: avoids 45-deg thread flank tangency and prints support-free
    cone_depth = (lead_r - (rm - 0.15)) / THREAD_LEAD_SLOPE
    cone = rev_z([
        (0, z0 - 1.0),
        (lead_r + 1.0 * THREAD_LEAD_SLOPE, z0 - 1.0),
        (rm - 0.15, z0 + cone_depth),
        (0, z0 + cone_depth),
    ])
    cutter = cutter.fuse(cone, FZ)
    assert cutter.isValid() and len(cutter.Solids) == 1, 'tap cutter'
    return cutter.Solids[0], cone_depth


def lobed_z(r, h, lobes, scallop_r, chamfer=0.8):
    """Ergonomic chamfered disc with finger scallops, axis along +Z from 0 to h."""
    body = rev_z([
        (0, 0), (r - chamfer, 0), (r, chamfer),
        (r, h - chamfer), (r - chamfer, h), (0, h),
    ])
    for i in range(lobes):
        a = 2 * math.pi * i / lobes
        cut = cyl_z(scallop_r, -1, h + 1)
        cut.translate(V((r + scallop_r * 0.55) * math.cos(a), (r + scallop_r * 0.55) * math.sin(a), 0))
        body = body.cut(cut)
    return body


def overhangs_area(shape, max_deg=45.0):
    """Downward-facing mesh area steeper than max_deg from vertical (ignoring Z=0 bed contact)."""
    mesh = MeshPart.meshFromShape(Shape=shape, LinearDeflection=0.04, AngularDeflection=0.2)
    lim = -math.sin(math.radians(max_deg))
    area = 0.0
    for f in mesh.Facets:
        if f.Normal.z < lim - 1e-4 and max(p[2] for p in f.Points) > 0.05:
            area += f.Area
    return round(area, 2)


class Layout:
    """Case placement for the quick-release stand (0-deg lower, ANGLE-deg upper)."""

    def __init__(self, d):
        a = math.radians(ANGLE)
        self.c, self.s = math.cos(a), math.sin(a)
        self.ty = d.y0 + d.ylen + GAP_Y - (d.y0 * self.c - d.case_top * self.s)
        self.tz = d.case_top + GAP_Z - (d.y0 * self.s + d.case_top * self.c)

    def point(self, y, z, upper=False):
        if not upper:
            return y, z
        return y * self.c - z * self.s + self.ty, y * self.s + z * self.c + self.tz

    def place(self, shape, upper=False):
        s = shape.copy()
        if upper:
            s.rotate(V(0, 0, 0), V(1, 0, 0), ANGLE)
            s.translate(V(0, self.ty, self.tz))
        return s

    def mounts(self, upper=False):
        return [self.point(y, z, upper) for y in MOUNT_Y for z in MOUNT_Z]


def lock_frame(d, layout, left, upper, offset=STANDOFF):
    """Right-handed local thread frame at stand plate outer face (s=0), +Z pointing inward into plate."""
    x_outer = -d.T - PLATE_T - offset if left else d.L + d.T + PLATE_T + offset
    ly, lz = layout.point(Y_MID, Z_MID, upper)
    z_axis = (1, 0, 0) if left else (-1, 0, 0)
    x_axis = (0, layout.c, layout.s) if upper else (0, 1, 0)
    return frame((x_outer, ly, lz), x_axis, z_axis)


def hex_prism(x, y, z, length, direction, af=5.5):
    """Hexagonal prism along X with flats along Y."""
    r = af / math.sqrt(3.0)
    pts = [V(x, y + r * math.cos(math.radians(30 + 60 * i)),
             z + r * math.sin(math.radians(30 + 60 * i))) for i in range(6)]
    return Part.Face(Part.makePolygon(pts + [pts[0]])).extrude(V(direction * length, 0, 0))


def u_to_x_left(d, u):
    """Convert outward distance u from left side panel face (-d.T) to assembly X."""
    return -d.T - u


def cleat_profile_uz(inset_z=0.0):
    """Cleat (u, Z_local) cross-section polygon points (u=0 at side panel, u=H_CLEAT outer)."""
    n = CLEAT_NECK_HALF_Z - inset_z
    o = CLEAT_OUTER_HALF_Z - inset_z
    c = CLEAT_RIM_CHAMFER
    u_ramp_end = CLEAT_NECK_H + CLEAT_RAMP_H
    return [
        (0.0, Z_MID - n),
        (CLEAT_NECK_H, Z_MID - n),
        (u_ramp_end, Z_MID - o),
        (H_CLEAT - c, Z_MID - o),
        (H_CLEAT, Z_MID - (o - c)),
        (H_CLEAT, Z_MID + (o - c)),
        (H_CLEAT - c, Z_MID + o),
        (u_ramp_end, Z_MID + o),
        (CLEAT_NECK_H, Z_MID + n),
        (0.0, Z_MID + n),
    ]


def wire_at_y(d, pts_uz, y):
    pts = [V(u_to_x_left(d, u), y, z) for u, z in pts_uz]
    return Part.makePolygon(pts + [pts[0]])


def build_cleat(d):
    """Extended-neck permanent dovetail cleat on the LEFT lower side panel (X = -d.T..-d.T-H_CLEAT).

    Symmetric about Y_MID and Z_MID: the same printed part fits all four case sides.
    No hex nut pocket, no backing plug — just a clean 2.5 mm deep 45-deg conical detent pocket
    on the outer face (prints upward with 0.0 mm^2 overhangs).
    """
    full = cleat_profile_uz(0.0)
    tip = cleat_profile_uz(CLEAT_LEAD_INSET)
    y0, y1 = CLEAT_Y0, CLEAT_Y1
    lo_lead = Part.makeLoft([wire_at_y(d, tip, y0), wire_at_y(d, full, y0 + CLEAT_LEAD)], True, True)
    mid = Part.Face(wire_at_y(d, full, y0 + CLEAT_LEAD)).extrude(V(0, (y1 - y0) - 2 * CLEAT_LEAD, 0))
    hi_lead = Part.makeLoft([wire_at_y(d, full, y1 - CLEAT_LEAD), wire_at_y(d, tip, y1)], True, True)
    body = mid.fuse([lo_lead, hi_lead]).removeSplitter()
    assert_solid(body, 'cleat raw')

    cuts = []
    xo = -d.T  # side panel outer face (u = 0)
    # 4 x M3x8 mounting holes + recessed counterbores
    for y in MOUNT_Y:
        for z in MOUNT_Z:
            cuts.append(base.cyl(base.M3_CLEAR / 2, H_CLEAT + 2, (xo - H_CLEAT - 1, y, z), (1, 0, 0)))
            cuts.append(base.cyl(base.M3_CB_D / 2, CLEAT_CB_DEPTH + 1,
                                 (xo - H_CLEAT - 1, y, z), (1, 0, 0)))

    # 45-deg conical detent pocket at (Y_MID, Z_MID), u = H_CLEAT - DETENT_DEPTH .. H_CLEAT
    detent_cone = Part.makeCone(
        DETENT_MOUTH_R, DETENT_FLOOR_R, DETENT_DEPTH,
        V(u_to_x_left(d, H_CLEAT), Y_MID, Z_MID), V(1, 0, 0),
    )
    detent_ext = base.cyl(DETENT_MOUTH_R + 0.5, 0.5,
                          (u_to_x_left(d, H_CLEAT + 0.5), Y_MID, Z_MID), (1, 0, 0))
    cuts.append(detent_cone.fuse(detent_ext))

    shape = base.cut_all(body, cuts)
    return assert_solid(shape, 'cleat finished')


def cavity_profile_uz(extra_z=0.0):
    """Dovetail cavity cross-section in (u, Z_local) for cutting into the stand plate."""
    n = CLEAT_NECK_HALF_Z + DOVETAIL_Z_CLR + extra_z
    o = CLEAT_OUTER_HALF_Z + DOVETAIL_Z_CLR + extra_z
    u_ramp_end = SHOE_NECK + CLEAT_RAMP_H
    return [
        (-1.0, Z_MID - n),
        (SHOE_NECK, Z_MID - n),
        (u_ramp_end, Z_MID - o),
        (CAVITY_BACK_U, Z_MID - o),
        (CAVITY_BACK_U, Z_MID + o),
        (u_ramp_end, Z_MID + o),
        (SHOE_NECK, Z_MID + n),
        (-1.0, Z_MID + n),
    ]


def dovetail_cavity(d, upper):
    """Cut solid for one dovetail channel (lower open at -Y, upper open at +Y_local)."""
    full = cavity_profile_uz(0.0)
    flare = cavity_profile_uz(RECV_MOUTH_CHAMFER)
    if not upper:
        y_mouth = CLEAT_Y0
        y_stop = CLEAT_Y1 + RECV_STOP_GAP
        main = Part.Face(wire_at_y(d, full, y_mouth - 5.0)).extrude(V(0, y_stop - (y_mouth - 5.0), 0))
        mouth = Part.makeLoft([wire_at_y(d, flare, y_mouth),
                               wire_at_y(d, full, y_mouth + RECV_MOUTH_CHAMFER)], True, True)
        lead_ext = Part.Face(wire_at_y(d, flare, y_mouth - 5.0)).extrude(V(0, 5.0, 0))
        return main.fuse([mouth, lead_ext]).removeSplitter()
    else:
        y_stop = CLEAT_Y0 - RECV_STOP_GAP
        y_mouth = CLEAT_Y1
        main = Part.Face(wire_at_y(d, full, y_stop)).extrude(V(0, (y_mouth + 5.0) - y_stop, 0))
        mouth = Part.makeLoft([wire_at_y(d, full, y_mouth - RECV_MOUTH_CHAMFER),
                               wire_at_y(d, flare, y_mouth)], True, True)
        lead_ext = Part.Face(wire_at_y(d, flare, y_mouth)).extrude(V(0, 5.0, 0))
        return main.fuse([mouth, lead_ext]).removeSplitter()


def receiver_block_2d(d, upper, x0, length):
    """Outer rectangular block of one receiver (before rounding & cavity cut)."""
    if not upper:
        y0, y1 = CLEAT_Y0, CLEAT_Y1 + RECV_STOP_T
    else:
        y0, y1 = CLEAT_Y0 - RECV_STOP_T, CLEAT_Y1
    return base.box((x0, y0, RECV_Z0), (length, y1 - y0, RECV_Z1 - RECV_Z0))


def blend_outline(shape, x_face):
    """Blend a planar X=x_face silhouette: JOINT_R inside, ROUND outside (same as angle-joiner)."""
    face = max((f for f in shape.Faces if f.BoundBox.XLength < TOL and abs(f.BoundBox.XMin - x_face) < TOL),
               key=lambda f: f.Area)
    for step in (JOINT_R, -JOINT_R, -ROUND, ROUND):
        face = face.makeOffset2D(step, join=0, fill=False, openResult=False, intersection=True)
        assert face.isValid() and len(face.Faces) == 1, ('outline blend', step)
    short = min(face.Edges, key=lambda e: e.Length)
    assert short.Length > 0.4, ('sliver edge in outline', short.Length, short.CenterOfMass)
    return face.Faces[0]


def upper_chord_pts(d, layout):
    """Upper chord joining lower receiver top-rear to upper receiver top-front, clear of rail screws."""
    p, q = aj.rail_axes(d, layout)[1:3]
    dist = math.hypot(q[0] - p[0], q[1] - p[1])
    ny, nz = -(q[1] - p[1]) / dist * CHORD_CLEAR, (q[0] - p[0]) / dist * CHORD_CLEAR
    a, b = (p[0] + ny, p[1] + nz), (q[0] + ny, q[1] + nz)
    rail_z = RECV_Z1 - CHORD_R
    return tuple(aj.meet(a, b, layout.point(0, rail_z, upper), layout.point(100, rail_z, upper))
                 for upper in (False, True))


def build_stand_plate(d, layout, left=True, cutter=None):
    """One quick-release stand plate (outer flat bed face at u = PLATE_T = 16.0 mm).

    IMPORTANT: Mirrors BEFORE cutting internal threads so BOTH stand-left and stand-right
    receive genuine right-handed threads matching the single printed thumbscrew!
    """
    x_outer = u_to_x_left(d, PLATE_T)
    low_recv_f = receiver_block_2d(d, False, x_outer, FRAME_T)
    up_recv_f = layout.place(receiver_block_2d(d, True, x_outer, FRAME_T), True)
    foot_2d = base.box((x_outer, FOOT[0] - FOOT_LENGTH / 2, -10),
                       (FRAME_T, FOOT_LENGTH, FOOT_HEIGHT + 10))

    low_rear_bot = (CLEAT_Y1 + RECV_STOP_T - CHORD_R - 4.0, RECV_Z0 + CHORD_R + 2.0)
    up_bot_bot = layout.point(CLEAT_Y0 - RECV_STOP_T + CHORD_R + 4.0, RECV_Z0 + CHORD_R + 2.0, True)
    up_leg_anchor = layout.point(CLEAT_Y1 - 14.0, RECV_Z0 + LEG_R[0] + 2.0, True)
    up_strut_anchor = layout.point(CLEAT_Y0 - 1.5, RECV_Z0 + STRUT_R + 2.5, True)

    members = [
        up_recv_f, foot_2d,
        aj.capsule(low_rear_bot, up_bot_bot, CHORD_R, x_outer, FRAME_T),
        aj.capsule(*upper_chord_pts(d, layout), CHORD_R, x_outer, FRAME_T),
        aj.capsule(up_leg_anchor, FOOT_ANCHOR, LEG_R, x_outer, FRAME_T),
        aj.capsule(up_strut_anchor, FOOT_ANCHOR, STRUT_R, x_outer, FRAME_T),
    ]
    skeleton = low_recv_f.fuse(members).removeSplitter()
    assert_solid(skeleton, 'stand skeleton raw')
    outline = blend_outline(skeleton, x_outer)

    frame_solid = outline.extrude(V(FRAME_T, 0, 0))
    land = outline.common(base.box((x_outer - 1, FOOT[0] - FOOT_LENGTH / 2, -10),
                                   (2, FOOT_LENGTH, FOOT_HEIGHT + 10)))
    assert len(land.Faces) == 1, 'foot profile'
    foot_solid = land.Faces[0].extrude(V(FOOT_WIDTH, 0, 0))

    recv_h = PLATE_T - STAND_INNER_U
    recv_solids = []
    for upper in (False, True):
        mask = receiver_block_2d(d, upper, x_outer - 1, 2)
        if upper:
            mask = layout.place(mask, True)
        r_face = outline.common(mask)
        assert len(r_face.Faces) == 1, ('receiver outline clip', upper)
        recv_solids.append(r_face.Faces[0].extrude(V(recv_h, 0, 0)))

    shape = frame_solid.fuse([foot_solid, *recv_solids]).removeSplitter()
    shape = shape.cut(base.box((x_outer - 1, -100, -100), (FOOT_WIDTH + 4, 500, 100))).removeSplitter()
    assert_solid(shape, 'stand pre-cut')

    # Cut dovetail channels and base-overhang reliefs (in left coordinates)
    cuts = []
    for upper in (False, True):
        cav = dovetail_cavity(d, upper)
        cuts.append(layout.place(cav, upper))
        y_rel0 = d.y0 - RELIEF_CLR - (0 if upper else 150)
        y_rel_len = d.ylen + 2 * RELIEF_CLR + 150
        relief = base.box((-d.T - BASE_RELIEF, y_rel0, -RELIEF_CLR),
                          (BASE_RELIEF + 1.0, y_rel_len, d.P + d.socket_h + 2 * RELIEF_CLR))
        cuts.append(layout.place(relief, upper))

    shape = base.cut_all(shape, cuts)
    if not left:
        shape = shape.mirror(V(d.L / 2, 0, 0), V(1, 0, 0))

    # Cut genuine RIGHT-HANDED internal threads AFTER mirroring!
    if cutter is None:
        cutter, _ = tap_cutter(THREAD, THREAD_CLR, 0.0, BACK_WALL_T)
    for upper in (False, True):
        pl = lock_frame(d, layout, left, upper, offset=0)
        vol_before = shape.Volume
        shape = shape.cut(place(cutter, pl), FZ)
        assert shape.isValid() and len(shape.Solids) == 1, ('tapped stand', left, upper)
        removed = vol_before - shape.Volume
        rm = THREAD['r'] + THREAD_CLR - THREAD['depth']
        assert math.pi * rm * rm * BACK_WALL_T - 1.0 < removed < math.pi * (THREAD['r'] + 1.5) ** 2 * BACK_WALL_T, (
            'tapped volume sanity', left, upper, removed
        )

    return one(shape, 'stand finished')


def build_thumbscrew():
    """One-piece 100% 3D-printed thumbscrew in print frame (knob back at z=0, tip at z=KNOB_H+SHAFT_L).

    Zero metal hardware, zero nuts, zero glue. Prints upright on its flat knob face with 0.0 mm^2
    overhangs > 45 deg (same proven 45-deg stub thread family as solder-arm).
    """
    r, d = THREAD['r'], THREAD['depth']
    rm = r - d
    z_tip = KNOB_H + SHAFT_L
    knob = lobed_z(KNOB_R, KNOB_H, KNOB_LOBES, KNOB_SCALLOP_R, KNOB_CHAMFER)
    # 45-deg root reinforcement collar at the knob shoulder (fits inside tapped lead-in cone)
    collar = rev_z([
        (0, KNOB_H - 0.5),
        (COLLAR_R, KNOB_H - 0.5),
        (COLLAR_R, KNOB_H),
        (rm, KNOB_H + COLLAR_H),
        (0, KNOB_H + COLLAR_H),
    ])
    rod = thread_rod(THREAD, KNOB_H - 0.8, z_tip)
    # Trim the tip with a true 45-deg conical taper down to the Ø6.4 mm flat bearing face
    envelope = rev_z([
        (0, KNOB_H - 1.0),
        (r + 1.0, KNOB_H - 1.0),
        (r + 1.0, z_tip - TIP_CONE_H - 1.0),
        (TIP_FACE_R, z_tip),
        (0, z_tip),
    ])
    rod = rod.common(envelope, FZ)
    screw = knob.fuse(collar, FZ).fuse(rod, FZ)
    return one(screw, 'thumbscrew')


def place_thumbscrew(d, layout, screw, left, upper, tip_depth_s):
    """Place one printed thumbscrew in assembly coordinates, phase-locked to the tapped hole.

    tip_depth_s: distance along inward +s from stand outer face (s=0) to the screw's flat tip.
      - Nominal locked CAD pose: tip_depth_s = BACK_WALL_T + DOVETAIL_CLR + DETENT_DEPTH - 0.05
      - Clamped pose (stand pushed out by DOVETAIL_Z_CLR): BACK_WALL_T + DOVETAIL_CLR + DOVETAIL_Z_CLR + DETENT_DEPTH
      - Unlocked (1.5 turns out): tip_depth_s - UNLOCK_TURNS * THREAD['pitch']
    """
    pl = lock_frame(d, layout, left, upper)
    dz = tip_depth_s - (KNOB_H + SHAFT_L)
    # Keep thread ridge perfectly phase-locked with the internal thread cut at lock_frame!
    local_pl = App.Placement(V(0, 0, dz), App.Rotation(V(0, 0, 1), 360.0 * dz / THREAD['pitch']))
    return place(screw, pl.multiply(local_pl))


def cleat_fasteners(d, layout, left, upper):
    """Existing 4 x M3x8 screws + 4 x M3x10 side-panel hex spacers per cleat."""
    sgn = 1 if left else -1
    outer = -d.T if left else d.L + d.T
    shoulder = d.T - base.SPACER_SOCKET_DEPTH
    result = {}
    for i, (y, z) in enumerate(layout.mounts(upper)):
        seat = outer - sgn * CLEAT_GRIP
        shaft = base.cyl(1.5, CLEAT_SCREW_L, (seat, y, z), (sgn, 0, 0))
        head = base.cyl(2.75, 3.0, (seat - sgn * 3, y, z), (sgn, 0, 0))
        spacer = hex_prism(outer + sgn * shoulder, y, z, base.SPACER_L, sgn)
        spacer = spacer.cut(base.cyl(base.M3_CLEAR / 2, base.SPACER_L + 2,
                                     (outer + sgn * (shoulder - 1), y, z), (sgn, 0, 0)))
        if upper:
            spacer.rotate(V(0, y, z), V(1, 0, 0), ANGLE)
        result[f'screw_{i}'] = shaft.fuse(head).removeSplitter()
        result[f'spacer_{i}'] = spacer
    return result


def place_cleat(d, layout, cleat_left, left, upper):
    s = cleat_left.copy()
    if not left:
        s = s.mirror(V(d.L / 2, 0, 0), V(1, 0, 0))
    return layout.place(s, upper)


def build_coupons(d, cleat_left, stand_left):
    """Compact test coupons: 32 mm cleat slice + 36 mm dovetail & tapped-thread channel slice."""
    y_lo, y_hi = Y_MID - 16.0, Y_MID + 16.0
    fit_cleat = cleat_left.common(base.box((-d.T - H_CLEAT - 2, y_lo, RECV_Z0 - 2),
                                           (H_CLEAT + 4, y_hi - y_lo, RECV_Z1 - RECV_Z0 + 4)))
    y_lo_c, y_hi_c = Y_MID - 18.0, Y_MID + 18.0
    fit_channel = stand_left.common(base.box((-d.T - PLATE_T - 2, y_lo_c, RECV_Z0 - 1),
                                             (PLATE_T + 4, y_hi_c - y_lo_c, RECV_Z1 - RECV_Z0 + 2)), FZ)
    return {
        'fit-cleat': one(fit_cleat, 'fit-cleat'),
        'fit-channel': one(fit_channel, 'fit-channel'),
    }


def single_assembly(d, layout, source, parts):
    asm = {
        'stand_left': parts['stand-left'],
        'stand_right': parts['stand-right'],
    }
    for upper, label in ((False, 'lower'), (True, 'upper')):
        for name in ('bottom_plate', 'rail_front', 'rail_back'):
            asm[f'{label}_{name}'] = layout.place(source[name], upper)
        for side, left in (('left', True), ('right', False)):
            asm[f'{label}_side_panel_{side}'] = layout.place(source[f'side_panel_{side}'], upper)
            asm[f'{label}_cleat_{side}'] = place_cleat(d, layout, parts['cleat'], left, upper)
    return asm


def double_assembly(d, j, layout, source, middle_frame, parts):
    """Two double-width (84 HP long) cases mounted on the quick-release stand."""
    asm = {
        'stand_left': parts['stand-left'],
        'stand_right': common.moved(parts['stand-right'], dx=j.offset),
    }
    for upper, label in ((False, 'lower'), (True, 'upper')):
        asm[f'{label}_middle_frame'] = layout.place(common.moved(middle_frame, dx=d.L), upper)
        for bay, dx, outer in (('left', 0.0, 'side_panel_left'),
                               ('right', j.offset, 'side_panel_right')):
            for name in ('bottom_plate', 'rail_front', 'rail_back', outer):
                asm[f'{label}_{bay}_{name}'] = layout.place(common.moved(source[name], dx=dx), upper)
        asm[f'{label}_cleat_left'] = place_cleat(d, layout, parts['cleat'], True, upper)
        asm[f'{label}_cleat_right'] = common.moved(
            place_cleat(d, layout, parts['cleat'], False, upper), dx=j.offset)
    return asm


def verify(d, j, layout, source, middle_frame, parts, asm, double_asm, lead_cone_depth):
    checks = {}
    for name, shape in {**parts, **asm}.items():
        assert_solid(shape, name)

    # 1. All single-width structural pairs interference-free
    checked = 0
    for (an, a), (bn, b) in itertools.combinations(asm.items(), 2):
        clear(a, b, f'single {an}/{bn}')
        checked += 1
    checks['single_assembly_pairs_no_interference'] = checked

    # 2. All double-width (long case) structural pairs interference-free
    d_checked = 0
    for (an, a), (bn, b) in itertools.combinations(double_asm.items(), 2):
        clear(a, b, f'double {an}/{bn}')
        d_checked += 1
    checks['double_assembly_pairs_no_interference'] = d_checked

    # 3. Envelopes, covers, and 10 mm above-face clearance
    envelope = base.box((d.plate_x0, d.y0, 0), (d.plate_len, d.ylen, d.case_top))
    lo_env, hi_env = envelope, layout.place(envelope, True)
    clear(lo_env, hi_env, 'case envelopes')
    checks['case_envelope_min_distance_mm'] = round(lo_env.distToShape(hi_env)[0], 3)
    above = []
    for upper in (False, True):
        panel = layout.place(base.box((d.row_x0, 0, d.top), (d.hp * base.HP, base.PANEL_H, d.panel_t)), upper)
        controls = layout.place(base.box((d.row_x0, 0, d.case_top), (d.hp * base.HP, base.PANEL_H, 10)), upper)
        above.append(controls)
        for i in (0, 1):
            cover = layout.place(base.cover_blank(d, i), upper)
            for name, part in asm.items():
                clear(cover, part, f'cover{upper}/{i}/{name}')
        for name, part in asm.items():
            clear(panel, part, f'module/{upper}/{name}')
            clear(controls, part, f'10mm-above/{upper}/{name}')
    clear(above[0], above[1], '10mm above-face envelopes')
    checks['above_face_10mm_envelopes_min_distance_mm'] = round(above[0].distToShape(above[1])[0], 3)

    # 4. Seated tool access alone misses the rear/front rail heads crossing the
    # receiver on insertion. Sweep conservative head and lip envelopes along the
    # full relative stroke, including the inward float of the unlocked plate.
    hardware = {}
    stroke = 140.0
    head_h, head_r = 3.0, 2.75
    lip = -d.T - source['bottom_plate'].BoundBox.XMin
    receiver_gap = STANDOFF + STAND_INNER_U
    min_gap = receiver_gap - DOVETAIL_CLR
    assert min_gap - max(head_h, lip) >= 0.8, 'insufficient sliding clearance'
    for left in (True, False):
        side = 'left' if left else 'right'
        sg = 1 if left else -1
        xo = -d.T if left else d.L + d.T
        cheek = parts['stand-left' if left else 'stand-right']
        for upper, label in ((False, 'lower'), (True, 'upper')):
            cleat = asm[f'{label}_cleat_{"left" if left else "right"}']
            # In the fixed plate frame the lower case travels toward -Y,
            # the upper toward +Y_local. Check the entire path, not just samples.
            start = 0 if upper else -stroke
            def sweep(y0, y1, z0, z1, label):
                reach = receiver_gap - 0.01  # leave OCC a small gap at the receiver face
                box = base.box((min(xo, xo - sg * reach), y0 + start, z0),
                               (reach, y1 - y0 + stroke, z1 - z0))
                clear(layout.place(box, upper), cheek, label)

            sweep(d.y0, d.y0 + d.ylen, 0, d.P + d.socket_h, 'bottom lip sweep')
            rz = d.top - d.rail_h / 2
            for i, ry in enumerate(d.hole_y):
                sweep(ry - head_r, ry + head_r, rz - head_r, rz + head_r, 'rail head sweep')
                y, z = layout.point(ry, rz, upper)
                head = base.cyl(head_r, head_h, (xo - sg * head_h, y, z), (sg, 0, 0))
                hardware[f'{label}_{side}_rail_screw_head_{i}'] = head
                tool = base.cyl(2.5, 50, (xo - sg * 50, y, z), (sg, 0, 0))
                clear(head, cheek, 'rail screw head vs stand')
                clear(tool, cheek, 'rail screw driver vs stand')
                clear(head, cleat, 'rail screw head vs cleat')
                clear(tool, cleat, 'rail screw driver vs cleat')
    checks['existing_rail_head_and_driver_access'] = True
    checks['insertion_clearance_mm'] = {
        'continuous_sweep_length': stroke,
        'receiver_to_panel_nominal': receiver_gap,
        'rail_head_projection': head_h,
        'bottom_lip_projection': round(lip, 3),
        'nominal_past_heads': round(receiver_gap - head_h, 3),
        'nominal_past_lip': round(receiver_gap - lip, 3),
        'inward_float': DOVETAIL_CLR,
        'swept_margin_after_float_and_boolean_tolerance': round(min_gap - max(head_h, lip) - 0.01, 3),
    }

    # 5. Slide-in / quick-release paths
    lower_obstacles = [v for k, v in asm.items() if k.startswith('lower_')]
    stand_both = [parts['stand-left'], parts['stand-right']]
    lower_steps = [0.2, 1, 3, 10, 25, 50, 75, 95, 115, 140]
    for dy in lower_steps:
        for st in stand_both:
            moved_st = common.moved(st, dy=dy)
            for obs in lower_obstacles:
                clear(moved_st, obs, f'lower slide dy={dy}')
    for st, sg in ((parts['stand-left'], 1), (parts['stand-right'], -1)):
        for dx in (5, 25):
            clear(common.moved(st, dx=-sg * dx, dy=140),
                  asm['lower_cleat_left' if sg == 1 else 'lower_cleat_right'],
                  'lower disengaged lateral clear')

    upper_parts = [v for k, v in asm.items() if k.startswith('upper_')]
    static_obstacles = [v for k, v in asm.items() if not k.startswith('upper_')]
    upper_steps = [0.2, 1, 3, 10, 25, 50, 75, 95, 115, 140]
    for ds in upper_steps:
        dy, dz = ds * layout.c, ds * layout.s
        for up in upper_parts:
            moved_up = common.moved(up, dy=dy, dz=dz)
            for obs in static_obstacles:
                clear(moved_up, obs, f'upper slide ds={ds}')

    capture = {}
    for label, shift in (
        ('lower_splay_out_X', (-1.5, 0, 0)),
        ('lower_push_in_X', (1.5, 0, 0)),
        ('lower_lift_Z', (0, 0, 1.5)),
        ('lower_drop_Z', (0, 0, -1.5)),
        ('lower_past_hard_stop', (0, -1.5, 0)),
    ):
        vol = common.moved(parts['stand-left'], *shift).common(asm['lower_cleat_left']).Volume
        assert vol > 1.0, (label, vol)
        capture[label] = round(vol, 3)
    for label, shift in (
        ('upper_splay_out_X', (-1.5, 0, 0)),
        ('upper_perp_up', (0, -1.5 * layout.s, 1.5 * layout.c)),
        ('upper_perp_down', (0, 1.5 * layout.s, -1.5 * layout.c)),
        ('upper_past_hard_stop', (0, -1.5 * layout.c, -1.5 * layout.s)),
    ):
        vol = common.moved(asm['upper_cleat_left'], *shift).common(parts['stand-left']).Volume
        assert vol > 1.0, (label, vol)
        capture[label] = round(vol, 3)
    checks['slide_paths'] = {
        'lower_stand_backward_slide_samples_mm': lower_steps,
        'upper_case_70deg_slide_samples_mm': upper_steps,
        'dovetail_capture_interference_mm3': capture,
    }

    # 6. Printed thumbscrew thread, detent lock, and travel checks on ALL 4 locks (left & right!)
    s_cleat_face_nom = BACK_WALL_T + DOVETAIL_CLR                     # 9.50 mm
    s_detent_floor_nom = s_cleat_face_nom + DETENT_DEPTH              # 12.00 mm
    s_tip_locked_nom = s_detent_floor_nom - 0.05                      # 11.95 mm (0.05 mm CAD gap)
    s_detent_floor_clamped = s_detent_floor_nom + DOVETAIL_Z_CLR      # 12.283 mm (dovetail wedged)
    knob_gap_clamped = (KNOB_H + SHAFT_L) - KNOB_H - s_detent_floor_clamped  # 2.217 mm > 0
    s_tip_unlocked = s_tip_locked_nom - UNLOCK_TURNS * THREAD['pitch']  # 7.45 mm
    s_tip_packed = SHAFT_L - 0.05                                     # 14.45 mm (knob flush)
    full_thread_len = BACK_WALL_T - lead_cone_depth
    assert knob_gap_clamped >= 1.5, ('knob bottoms out before clamping', knob_gap_clamped)
    assert s_tip_unlocked <= BACK_WALL_T - 1.0, ('unlocked tip does not clear channel', s_tip_unlocked)
    assert s_tip_unlocked >= lead_cone_depth + THREAD['pitch'], ('unlocked screw falls out', s_tip_unlocked)
    assert s_tip_packed <= PLATE_T - 1.0, ('packed screw pokes past plate inner face', s_tip_packed)

    flank_gaps = {}
    detent_slide_lock = {}
    for left in (True, False):
        side = 'left' if left else 'right'
        stand = parts[f'stand-{side}']
        for upper, label in ((False, 'lower'), (True, 'upper')):
            cleat = asm[f'{label}_cleat_{side}']
            panel = asm[f'{label}_side_panel_{side}']
            # Existing cleat mounting M3x8 screws + spacers
            cf = cleat_fasteners(d, layout, left, upper)
            for fname, shape in cf.items():
                clear(shape, panel, f'{label}_{side}_{fname}/panel')
                clear(shape, cleat, f'{label}_{side}_{fname}/cleat')
                clear(shape, stand, f'{label}_{side}_{fname}/stand')
                hardware[f'{label}_{side}_{fname}'] = shape

            # 6a. Locked pose: phase-locked right-handed thumbscrew in stand + seated in cleat detent
            ts_locked = place_thumbscrew(d, layout, parts['thumbscrew'], left, upper, s_tip_locked_nom)
            clear(ts_locked, stand, f'locked {label}_{side} thumbscrew/stand')
            clear(ts_locked, cleat, f'locked {label}_{side} thumbscrew/cleat')
            clear(ts_locked, panel, f'locked {label}_{side} thumbscrew/panel')
            # Verify flank gap between mating 45-deg threads (expect ~0.247 mm = THREAD_CLR/sqrt(2))
            gap = ts_locked.Shells[0].distToShape(stand.Shells[0])[0]
            assert 0.18 < gap < 0.35, ('thread flank gap', label, side, gap)
            flank_gaps[f'{label}_{side}'] = round(gap, 4)

            # 6b. Negative control 1: axial push without turning MUST catch the thread flanks!
            # (Proves both left and right plates have genuine right-handed internal threads.)
            pl = lock_frame(d, layout, left, upper)
            ts_pushed = place(ts_locked, App.Placement(pl.Rotation.multVec(V(0, 0, 1.0)), App.Rotation()))
            # Check material point overlap inside thread zone (s = 3.5..8.5, r = 5.4..5.9)
            r_probe = THREAD['r'] - THREAD['depth'] / 2.0  # 5.5 mm (mid-flank)
            caught = False
            for s_p in (4.0, 5.0, 6.0, 7.0, 8.0):
                for deg in (0, 90, 180, 270):
                    a = math.radians(deg)
                    pt = pl.multVec(V(r_probe * math.cos(a), r_probe * math.sin(a), s_p))
                    if stand.isInside(pt, 1e-4, False) and ts_pushed.isInside(pt, 1e-4, False):
                        caught = True
                        break
                if caught:
                    break
            assert caught, ('thread does not catch axial load!', label, side)

            # 6c. Negative control 2: when locked, trying to slide the cleat out MUST hit the screw nose!
            if not upper:
                slid_cleat = common.moved(cleat, dy=-3.0)
            else:
                slid_cleat = common.moved(cleat, dy=3.0 * layout.c, dz=3.0 * layout.s)
            hit_vol = slid_cleat.common(ts_locked).Volume
            assert hit_vol > 10.0, ('detent fails to block slide-out', label, side, hit_vol)
            detent_slide_lock[f'{label}_{side}'] = round(hit_vol, 2)

            # 6d. Unlocked pose (1.5 turns out): thread clear, tip hidden inside channel, cleat glides past!
            ts_unlocked = place_thumbscrew(d, layout, parts['thumbscrew'], left, upper, s_tip_unlocked)
            clear(ts_unlocked, stand, f'unlocked {label}_{side} thumbscrew/stand')
            clear(ts_unlocked, cleat, f'unlocked {label}_{side} thumbscrew/cleat')
            if not upper:
                for dy in (10, 40, 80):
                    clear(common.moved(ts_unlocked, dy=dy), cleat, 'unlocked lower slide clear')
            else:
                for ds in (10, 40, 80):
                    clear(ts_unlocked, common.moved(cleat, dy=ds * layout.c, dz=ds * layout.s),
                          'unlocked upper slide clear')

            # 6e. Travel-packed pose (knob flush against empty stand plate): thread & collar clear stand!
            ts_packed = place_thumbscrew(d, layout, parts['thumbscrew'], left, upper, s_tip_packed)
            clear(ts_packed, stand, f'packed {label}_{side} thumbscrew/stand')

            hardware[f'{label}_{side}_thumbscrew'] = ts_locked

    shoulder = d.T - base.SPACER_SOCKET_DEPTH
    cleat_engagement = CLEAT_SCREW_L - CLEAT_GRIP - shoulder
    assert abs(cleat_engagement - 4.2) < TOL, 'original M3x8 engagement changed'
    checks['fasteners_and_lock'] = {
        'cleat_counterbore_depth_mm': CLEAT_CB_DEPTH,
        'cleat_grip_mm': CLEAT_GRIP,
        'new_metal_hardware_required': 0,
        'cleat_M3x8_screws_reused': 16,
        'cleat_M3x10_hex_spacers_reused': 16,
        'cleat_thread_engagement_mm': round(cleat_engagement, 3),
        'cleat_protrusion_past_base_lip_mm': round(H_CLEAT - (d.wall + d.socket_clr / 2), 3),
        'printed_thumbscrews': 4,
        'thread_spec_mm': {**THREAD, 'radial_clearance': THREAD_CLR},
        'tapped_wall_thickness_mm': round(BACK_WALL_T, 3),
        'lead_in_cone_depth_mm': round(lead_cone_depth, 3),
        'full_thread_engagement_mm': round(full_thread_len, 3),
        'full_thread_turns': round(full_thread_len / THREAD['pitch'], 2),
        'dovetail_normal_clearance_mm': DOVETAIL_CLR,
        'cleat_detent_depth_mm': DETENT_DEPTH,
        'cleat_wall_behind_detent_mm': round(H_CLEAT - DETENT_DEPTH, 3),
        'clamped_knob_clearance_to_plate_mm': round(knob_gap_clamped, 3),
        'unlock_turns': UNLOCK_TURNS,
        'unlocked_tip_retraction_inside_wall_mm': round(BACK_WALL_T - s_tip_unlocked, 3),
        'unlocked_shaft_remaining_in_plate_mm': round(s_tip_unlocked, 3),
        'thread_flank_gaps_mm': flank_gaps,
        'right_handed_thread_load_catch_all_4': True,
        'detent_slide_block_interference_mm3': detent_slide_lock,
        'all_poses_clear_locked_unlocked_packed': True,
    }

    # 7. Rubber pad lands (4 x 12x12 mm coplanar on Z=0) + static CoM screen
    left_x = -d.T - STANDOFF - PLATE_T + FOOT_WIDTH / 2
    pads = {
        'rear_left': (left_x, FOOT[0]),
        'rear_right': (d.L - left_x, FOOT[0]),
        'front_left': (d.plate_x0 + 7, FRONT_PAD_Y),
        'front_right': (d.plate_x0 + d.plate_len - 7, FRONT_PAD_Y),
    }
    pad_checks = {}
    for name, (cx, cy) in pads.items():
        side = name.rsplit('_', 1)[1]
        rear = name.startswith('rear')
        support = parts['stand-' + side] if rear else source['bottom_plate']
        thickness = 3.0 if rear else 1.0
        for margin in ((0, 1.0) if rear else (0,)):
            edge = RUBBER_PAD_SIZE + 2 * margin
            gauge = base.box((cx - edge / 2, cy - edge / 2, 0.001), (edge, edge, thickness))
            assert gauge.cut(support).Volume < TOL, (name, 'unsupported adhesive patch', margin)
        below = base.box((cx - RUBBER_PAD_SIZE / 2, cy - RUBBER_PAD_SIZE / 2, -2),
                         (RUBBER_PAD_SIZE, RUBBER_PAD_SIZE, 2))
        for partname, shape in asm.items():
            clear(below, shape, f'{name} pad placement/{partname}')
        pad_checks[name] = {
            'centre_xyz_mm': [round(cx, 3), round(cy, 3), 0.0],
            'full_square_bonding_area_mm2': RUBBER_PAD_SIZE ** 2,
            'verified_solid_depth_mm': thickness,
            'placement_margin_verified_mm': 1.0 if rear else 0.0,
        }
    checks['rubber_pad_lands'] = {
        'pad_size_mm': [RUBBER_PAD_SIZE, RUBBER_PAD_SIZE],
        'quantity': 4,
        'rear_plinth_size_mm': [FOOT_WIDTH, FOOT_LENGTH, FOOT_HEIGHT],
        'coplanar_bonding_z_mm': 0,
        'positions': pad_checks,
    }
    com_samples = [layout.point(y, z, upper)[0]
                   for upper in (False, True)
                   for y in (d.y0 + 0.1 * d.ylen, d.y0 + 0.9 * d.ylen)
                   for z in (6.5, d.case_top)]
    support_margin = min(min(com_samples) - FRONT_PAD_Y, FOOT[0] - max(com_samples))
    assert support_margin >= 4.0, ('support margin', support_margin)
    checks['support_geometry'] = {
        'front_rubber_pad_centre_y_mm': FRONT_PAD_Y,
        'rear_rubber_pad_centre_y_mm': FOOT[0],
        'central_80pct_case_pointload_y_range_mm': [round(min(com_samples), 3), round(max(com_samples), 3)],
        'min_pointload_margin_to_pad_centres_mm': round(support_margin, 3),
    }
    checks['native_single_solids'] = True
    return checks, hardware, pads


def print_pose(shape, mode):
    """Put part flat in its intended support-free print orientation on Z=0."""
    s = shape.copy()
    if mode == 'stand-left':
        s.rotate(V(0, 0, 0), V(0, 1, 0), -90)
    elif mode == 'stand-right':
        s.rotate(V(0, 0, 0), V(0, 1, 0), 90)
    elif mode in ('cleat', 'fit-cleat'):
        s.rotate(V(0, 0, 0), V(0, 1, 0), 90)
    elif mode == 'fit-channel':
        s.rotate(V(0, 0, 0), V(0, 1, 0), -90)
    elif mode == 'thumbscrew':
        # Already built with knob back face on Z=0 and threaded shaft upright along +Z
        pass
    else:
        raise ValueError(mode)

    b = bounds(s)
    angle = 0
    if max(b[1] - b[0], b[3] - b[2]) > base.BED - 10:
        candidates = []
        for deg in range(0, 180):
            p = s.copy()
            p.rotate(V(0, 0, 0), V(0, 0, 1), deg)
            pb = bounds(p)
            candidates.append((max(pb[1] - pb[0], pb[3] - pb[2]), deg))
        _, angle = min(candidates)
        s.rotate(V(0, 0, 0), V(0, 0, 1), angle)
        b = bounds(s)
    s.translate(V(-b[0], -b[2], -b[4]))
    return s, angle


def export_part(shape, path, mode):
    posed, angle = print_pose(shape, mode)
    b = bounds(posed)
    dims = [round(b[i + 1] - b[i], 3) for i in (0, 2, 4)]
    assert max(dims) <= base.BED - 4, (path.name, 'exceeds bed', dims)
    ovh = overhangs_area(posed, 50.0)
    assert ovh == 0.0, (path.name, 'overhang > 50 deg', ovh)
    result = base.export(posed, path)
    for ext in ('.stl', '.3mf'):
        m = Mesh.Mesh(str(path.with_suffix(ext)))
        assert m.isSolid() and not m.hasNonManifolds() and not m.hasSelfIntersections(), path.name + ext
        assert abs(m.Volume - posed.Volume) / posed.Volume < 0.002, path.name + ext + ' volume'
        mb = m.BoundBox
        assert -1e-5 <= mb.XMin < 0.006 and -1e-5 <= mb.YMin < 0.006, (path.name, 'XY origin', mb)
        assert abs(mb.ZMin) < 1e-5, (path.name, 'not touching bed', mb.ZMin)
    saved = Part.Shape()
    saved.read(str(path.with_suffix('.step')))
    assert_solid(saved, path.name + ' STEP readback')
    assert abs(saved.Volume - posed.Volume) / posed.Volume < 1e-4 and abs(saved.Area - posed.Area) / posed.Area < 1e-3, (
        path.name, 'STEP vol/area', saved.Volume, posed.Volume, saved.Area, posed.Area
    )
    assert max(abs(a - c) for a, c in zip(bounds(saved), b)) < 0.01, path.name + ' STEP bounds'
    return {
        'print_bounds_mm': dims,
        'in_plane_print_rotation_deg': angle,
        'solid_volume_cm3': round(posed.Volume / 1000, 3),
        'overhang_gt50deg_mm2': ovh,
        'STEP_STL_3MF_readback': 'PASS',
        **result,
    }


def save_native(path, objects):
    doc = App.newDocument(path.stem.replace('-', '_'))
    for name, shape in objects.items():
        obj = doc.addObject('Part::Feature', name.replace('-', '_'))
        obj.Shape = shape
        obj.Label = name.replace('_', ' ').replace('-', ' ').title()
        for prop, value in (
            ('UpperAngleDegrees', ANGLE),
            ('DovetailClearance', DOVETAIL_CLR),
            ('ThreadClearance', THREAD_CLR),
            ('CleatHeight', H_CLEAT),
            ('PlateThickness', PLATE_T),
            ('FrameThickness', FRAME_T),
        ):
            obj.addProperty('App::PropertyFloat', prop, 'Build metadata')
            setattr(obj, prop, value)
            obj.setEditorMode(prop, 1)
        obj.addProperty('App::PropertyString', 'Regenerate', 'Build metadata')
        obj.Regenerate = 'mechanical/case/tools/build_quick_release.sh; dimensions in build_quick_release.py'
    doc.recompute()
    tmp = path.with_name('.' + path.name)
    doc.saveAs(str(tmp))
    App.closeDocument(doc.Name)
    check = App.openDocument(str(tmp))
    for name, expected in objects.items():
        got = check.getObject(name.replace('-', '_')).Shape
        assert_solid(got, name + ' FCStd reload')
        assert abs(got.Volume - expected.Volume) / expected.Volume < 1e-4 and abs(got.Area - expected.Area) / expected.Area < 1e-3, (
            name, 'FCStd vol/area', got.Volume, expected.Volume, got.Area, expected.Area
        )
        assert max(abs(a - c) for a, c in zip(bounds(got), bounds(expected))) < 0.01, name + ' FCStd bounds'
    App.closeDocument(check.Name)
    tmp.replace(path)


def load_middle_frame():
    doc = App.openDocument(str(CASE / 'cad' / 'middle-frame.FCStd'))
    mf = doc.getObject('middle_frame').Shape.copy()
    App.closeDocument(doc.Name)
    return assert_solid(mf, 'source middle_frame')


PART_FOLDERS = {
    'stand-left': 'parts/stand-plates',
    'stand-right': 'parts/stand-plates',
    'cleat': 'parts/cleats-and-locks',
    'thumbscrew': 'parts/cleats-and-locks',
    'fit-cleat': 'fit-check',
    'fit-channel': 'fit-check',
}


def main():
    d = base.Dims(42, 60, 0.5, base.module_panels())
    j = common.Join(d)
    layout = Layout(d)
    source, differences = common.source_parts(d)
    middle_frame = load_middle_frame()

    cutter, lead_cone_depth = tap_cutter(THREAD, THREAD_CLR, 0.0, BACK_WALL_T)
    print_parts = {
        'stand-left': build_stand_plate(d, layout, True, cutter=cutter),
        'stand-right': build_stand_plate(d, layout, False, cutter=cutter),
        'cleat': build_cleat(d),
        'thumbscrew': build_thumbscrew(),
    }
    coupons = build_coupons(d, print_parts['cleat'], print_parts['stand-left'])
    # Place the unmodified plates as rigid bodies for assemblies and checks.
    parts = dict(print_parts)
    for name, dx in (('stand-left', -STANDOFF), ('stand-right', STANDOFF)):
        parts[name] = common.moved(print_parts[name], dx=dx)

    asm = single_assembly(d, layout, source, parts)
    d_asm = double_assembly(d, j, layout, source, middle_frame, parts)
    checks, hardware, pads = verify(d, j, layout, source, middle_frame, parts, asm, d_asm, lead_cone_depth)

    double_hardware = {}
    for k, s in hardware.items():
        double_hardware[k] = common.moved(s, dx=j.offset) if '_right_' in k else s

    out = CASE / 'print' / 'stands' / 'quick-release'
    research = CASE / 'research' / 'quick-release'
    subfolders = {out / f for f in PART_FOLDERS.values()} | {out / 'reference'}
    for folder in (out, research, CASE / 'cad', *subfolders):
        folder.mkdir(parents=True, exist_ok=True)
    # Clean stale research meshes from previous variants
    for old in research.glob('*.stl'):
        old.unlink()

    save_native(CASE / 'cad' / 'quick-release-parts.FCStd', parts)
    save_native(CASE / 'cad' / 'quick-release-assembly.FCStd', {**asm, **hardware})
    save_native(CASE / 'cad' / 'quick-release-double-assembly.FCStd', {**d_asm, **double_hardware})

    report = {
        'status': 'PASS',
        'source': 'cad/assembly.FCStd + cad/middle-frame.FCStd',
        'source_difference_mm3': differences,
        'geometry': {
            'lower_angle_deg': 0,
            'upper_angle_deg': ANGLE,
            'panel_included_angle_deg': 180 - ANGLE,
            'gap_y_mm': GAP_Y,
            'gap_z_mm': GAP_Z,
            'cleat_size_xyz_mm': [H_CLEAT, round(CLEAT_Y1 - CLEAT_Y0, 3), round(2 * CLEAT_OUTER_HALF_Z, 3)],
            'cleat_extra_standoff_mm': STANDOFF,
            'plate_thickness_mm': PLATE_T,
            'frame_thickness_mm': FRAME_T,
            'dovetail_normal_clearance_mm': DOVETAIL_CLR,
            'thumbscrew_od_height_mm': [round(2 * KNOB_R, 2), round(KNOB_H + SHAFT_L, 2)],
            'double_case_outer_width_mm': round(j.offset + d.L + 2 * (d.T + STANDOFF + PLATE_T), 3),
        },
        'checks': checks,
        'print': {},
        'prototype': 'not printed, load-tested or rated; do not carry by plates',
    }

    for name, shape in {**print_parts, **coupons}.items():
        folder = PART_FOLDERS[name]
        info = export_part(shape, out / folder / name, name)
        report['print'][name] = {'folder': folder, **info}

    # Multi-solid STEP reference previews (single and double/long) — do not print
    ref_dir = out / 'reference'
    for stem, objs in (('assembly-preview.step', asm), ('double-assembly-preview.step', d_asm)):
        comp = Part.makeCompound(list(objs.values()))
        comp.exportStep(str(ref_dir / stem))
        rb = Part.Shape()
        rb.read(str(ref_dir / stem))
        assert rb.isValid() and len(rb.Solids) == len(objs), stem
        assert abs(rb.Volume - comp.Volume) / comp.Volume < 1e-4, stem

    # Export render meshes to research/
    def write_stl(shape, filename, lin=0.03):
        MeshPart.meshFromShape(Shape=shape, LinearDeflection=lin,
                               AngularDeflection=0.15).write(str(research / filename))

    for name, shape in {**asm, **hardware}.items():
        write_stl(shape, f'single-{name}.stl')
    for name, shape in {**d_asm, **double_hardware}.items():
        write_stl(shape, f'double-{name}.stl')
    for name, shape in parts.items():
        write_stl(shape, f'part-{name}.stl', lin=0.02)
    write_stl(source['side_panel_left'], 'part-side-panel-left.stl', lin=0.025)

    for upper, label in ((False, 'lower'), (True, 'upper')):
        for bay, dx in (('left', 0.0), ('right', j.offset)):
            disp = base.box((dx + d.row_x0, 0, d.top), (d.hp * base.HP, base.PANEL_H, d.panel_t))
            write_stl(layout.place(disp, upper), f'double-display-{label}-{bay}.stl')

    # Cross-section solids right through the lower-left lock plane (Y = Y_MID) for cutaway render
    sec_box = base.box((-100, Y_MID, -10), (200, 100, 90))
    sec_items = {
        'panel': source['side_panel_left'],
        'bottom': source['bottom_plate'],
        'cleat': asm['lower_cleat_left'],
        'stand': parts['stand-left'],
        'thumbscrew': hardware['lower_left_thumbscrew'],
    }
    for name, shape in sec_items.items():
        sliced = shape.common(sec_box, FZ)
        if sliced.Volume > TOL:
            write_stl(sliced, f'section-{name}.stl', lin=0.015)

    report['single_assembly_bounds_xyz_mm'] = common.size(Part.makeCompound(list(asm.values())))
    report['double_assembly_bounds_xyz_mm'] = common.size(Part.makeCompound(list(d_asm.values())))

    files = list(out.rglob('*.step')) + list(out.rglob('*.stl')) + list(out.rglob('*.3mf'))
    files += [
        CASE / 'cad' / 'quick-release-parts.FCStd',
        CASE / 'cad' / 'quick-release-assembly.FCStd',
        CASE / 'cad' / 'quick-release-double-assembly.FCStd',
    ]
    report['export_sha256'] = {str(p.relative_to(CASE)): hashlib.sha256(p.read_bytes()).hexdigest()
                               for p in sorted(files)}
    data = json.dumps(report, indent=2) + '\n'
    (out / 'verification.json').write_text(data)
    (research / 'build-report.json').write_text(data)
    print('QUICK_RELEASE_BUILD_PASS', flush=True)


if __name__ == '__main__' or any(Path(a).resolve() == Path(__file__).resolve() for a in sys.argv[1:]):
    main()
