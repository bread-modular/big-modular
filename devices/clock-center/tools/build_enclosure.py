"""Clock Center enclosure + fit model (P7 print-ready concept, user 2026-11-29). FreeCAD 1.1 headless:

  freecadcmd devices/clock-center/tools/build_enclosure.py

P2 (user 2026-11-29): one side under 240 mm so the box prints on the P2S, DIN sockets on all four sides, and the two
USB-C on their own board, plugged into the main board on two Preci-Dip 1x5 links and held by two M3 hex standoffs.
P3: panel-mount HOOYA DIN-512H sockets, flanges screwed to the outer wall face (plug forces go flange -> wall).
P4 (user 2026-11-29: "for DIN sockets we don't need PCB", wires soldered to the socket lugs, one 6-pin (2x3) IDC per
socket): no wall boards. Each socket sits in a round hole in its wall (M3 x 8 + nut through the flange); a 6-way ribbon
harness is soldered to its lugs (wire 1 DIN 4, 2 DIN 2, 3 DIN 5, 4 shell tab, 5 / 6 cut back) and plugs into its own
2x3 header on the main board, which sits along the edge facing that wall. The finished harness's IDC plug passes
through the wall hole, so a socket and its harness go in and come out from outside (lid off, unplug, two screws).
P5 (user 2026-11-29, their LCD): the 1.54" 240 x 240 ST7789 module (32 x 43.7 mm) on the panel board, header to the
rear, on 4 x M2 x 3 spacers with M2 screws and nuts; the lid window follows its 27.72 mm active area.
P6 (user 2026-11-29: "make the case look solid and print cap labels on the bottom and top on the plate"): R8 corners,
filleted lid edge, chamfered seam and bottom, a lid lip, corner pillars with M3 heat-set inserts for four countersunk
lid screws, inserts in the floor bosses and panel standoffs, rubber-foot recesses, a key deck under the lid (20 mm wells
down to an MX switch plate), chamfered window; the key / LED legends and the logo as a 0.6 mm two-colour inlay in the
lid top (Inter Bold), the socket numbers debossed in the walls; print set in enclosure/print/ (two-colour 3MF + STL).
P7 (user 2026-11-29: "NO LEDs needed ... looks like a childish design. Not professional ... put the LCD on top of the
keys, align it to the left of the keys, add the logo right to the LCD ... TAP to the right most place ... realistic fonts
... inspirations from Torso S-4"): a Torso-style slab: R4 corners, 1 mm lid edge, no LED holes, and no screws on the top
(four M3 socket-head screws from under the floor through counterbored corner pillars into heat-set inserts in lid
bosses). One row of six keys, the LCD window above the first key on the same left edge, the logo lockup (dial mark +
lowercase wordmark + descriptor) to its right; lowercase Inter SemiBold key labels left-aligned under each well, lowercase
socket labels ("out 1", "midi in", "usb", "power") and a small brand line debossed in the walls.

Reads docs/geometry.json (the same contract tools/build_layout.py places the boards from) and builds:
- a sloped desktop box 220 x 156 mm: base tray (floor, 3 mm walls with a round hole + two screw holes per socket, two
  USB-C slots in the back wall, floor bosses, feet, counterbored corner pillars) + lid (LCD window, six key wells,
  four bosses that carry the panel board, four corner bosses with the inserts for the bottom screws);
- stand-ins for everything inside: the main, USB and panel boards, 17 DIN-512H (flange, body, bore, terminals), screws
  and nuts, the 17 harnesses (ribbon from the header plug to behind the socket, four wires to the lugs), the USB board
  stack, the IDC headers with plugged sockets and the panel ribbons, the LCD module, six MX switches with 1u keycaps,
  and the larger SMD packages at their planned (Dwgs.User) group spots.

Checks (research/render/enclosure/report.json): no volume shared between the assemblies (panel, main + USB, the socket
groups, the harness ribbons), or between any part and the enclosure; the smallest clearances; the Preci-Dip stack;
the IDC plug against the wall hole; the harness lengths; print size.

Outputs:
- enclosure/concept/clock-center-enclosure.FCStd + .step (base and lid only): rough cut, both parts fit the P2S bed;
- research/render/enclosure/*.stl + scene.json for tools/render_enclosure.py (Blender). Groups are named
  '<group>__<wall>' per wall; the socket, harness and plug of one socket (harness.pull_socket) are '<group>__pull' so
  the renderer can pull it out of the box.

Box frame: x = the user's right, y = away from the user (y 0 = front face, y D = rear face), z up from the bottom of
the floor. KiCad boards are drawn with +Y toward the user, so board Y maps to -y. Wall frame (one per wall): X = along
the wall, the viewer's right seen from outside; Y = depth into the box from the wall's outer face; Z = z.
"""
import json
import math
from pathlib import Path

import FreeCAD as App
import MeshPart
import Part

V = App.Vector
DEV = Path(__file__).resolve().parents[1]
GEO = json.loads((DEV / 'docs/geometry.json').read_text())
OUT = DEV / 'research/render/enclosure'
CAD = DEV / 'enclosure/concept'
OUT.mkdir(parents=True, exist_ok=True)
CAD.mkdir(parents=True, exist_ok=True)
for old in OUT.glob('*.stl'):
    old.unlink()

E = GEO['enclosure']
W, D = E['outer_mm']['width'], E['outer_mm']['depth']
HR, HF = E['outer_mm']['height_rear'], E['outer_mm']['height_front']
TS, TF, TR, TB, TL = (E['walls_mm'][k] for k in ('side', 'front', 'rear', 'floor', 'lid'))
assert TS == TF == TR, 'the wall frame assumes one wall thickness'
TW = TS
TH = math.atan2(HR - HF, D)                      # lid slope
N = V(0, -math.sin(TH), math.cos(TH))            # lid normal (up, toward the user)
CUT_TOP = TL / math.cos(TH)                      # vertical depth of the lid slab


def lid_under(y):
    """z of the lid underside plane at box y."""
    return HF - CUT_TOP + (HR - HF) * y / D


M = GEO['main_pcb']
MX0, MY0, MZ0 = M['box_x0_mm'], M['box_y0_mm'], M['bottom_z_mm']
PCB_T = M['thickness_mm']
MZT = MZ0 + PCB_T                                # main board top
BW, BH = M['outline_mm'][2], M['outline_mm'][3]


def mb(x, y, z=0.0):
    """Main board KiCad (X, Y) + height above the board top -> box frame."""
    return V(MX0 + x, D - MY0 - y, MZT + z)


P = GEO['panel_pcb']
ST = GEO['panel_stack_Z_mm']
PX, PY = P['over_main_XY_mm']
PX0 = MX0 + PX
# slope distance from the lid's rear top edge that puts the panel's KiCad origin over main (PX, PY) in plan
S0 = (MY0 + PY + ST['lid_top'] * math.sin(TH)) / math.cos(TH)
P_ORIGIN = V(PX0, D - S0 * math.cos(TH), HR - S0 * math.sin(TH)) - N * ST['lid_top']
P_ROT = App.Rotation(V(1, 0, 0), math.degrees(TH))
P_PL = App.Placement(P_ORIGIN, P_ROT)

U = GEO['usb_pcb']
UX, UY = U['over_main_XY_mm']
USTK = U['stack']
UZB = MZT + USTK['standoff']                      # USB board bottom
UZT = UZB + U['thickness_mm']                     # USB board top


def ub(x, y, z=0.0):
    """USB board KiCad (X, Y) + height above its top -> box frame."""
    return mb(UX + x, UY + y, UZT - MZT + z)


def box(x0, y0, z0, x1, y1, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


def cyl(r, h, base, d=V(0, 0, 1)):
    return Part.makeCylinder(r, h, base, d)


def hexagon(cx, cy, z0, h, af, axis='z'):
    r = af / math.sqrt(3)
    pts = [V(cx + r * math.cos(math.radians(60 * i)), cy + r * math.sin(math.radians(60 * i)), 0) for i in range(6)]
    prism = Part.Face(Part.makePolygon(pts + [pts[0]])).extrude(V(0, 0, h))
    prism.translate(V(0, 0, z0))
    return prism


def panel_local(shape):
    """Shape built in the panel's right-handed local frame (X, -Y_kicad, Z) -> box frame."""
    s = shape.copy()
    s.Placement = P_PL.multiply(s.Placement)
    return s


def pbox(x0, y0, z0, x1, y1, z1):
    """Box in panel KiCad coordinates (Y toward the user) -> local right-handed frame."""
    return box(x0, -y1, z0, x1, -y0, z1)


def frustum(cx, cy, z0, w0, z1, w1):
    """Square frustum (keycap-like) in panel local frame, KiCad centre (cx, cy)."""
    def sq(z, w):
        h = w / 2
        pts = [V(cx - h, -cy - h, z), V(cx + h, -cy - h, z), V(cx + h, -cy + h, z), V(cx - h, -cy + h, z)]
        return Part.makePolygon(pts + [pts[0]])
    return Part.makeLoft([sq(z0, w0), sq(z1, w1)], True)


# ------------------------------------------------------------------ wall frames
# wall -> (rotation about z in degrees, function pos -> box point of (X 0, Y 0) on the outer face)
WALL_FRAME = {'front': (0.0, lambda p: V(p, 0, 0)), 'rear': (180.0, lambda p: V(p, D, 0)),
              'left': (-90.0, lambda p: V(0, p, 0)), 'right': (90.0, lambda p: V(W, p, 0))}


def wall_pl(wall, pos):
    rot, origin = WALL_FRAME[wall]
    return App.Placement(origin(pos), App.Rotation(V(0, 0, 1), rot))


def on_wall(shape, wall, pos):
    s = shape.copy()
    s.Placement = wall_pl(wall, pos).multiply(s.Placement)
    return s


def wpt(wall, pos, x, y, z):
    return wall_pl(wall, pos).multVec(V(x, y, z))


def wall_dir(wall, x, y):
    return App.Rotation(V(0, 0, 1), WALL_FRAME[wall][0]).multVec(V(x, y, 0))


parts = {}
IDC_MAIN, IDC_PANEL, USB_ASM, MAIN_SOCKETS = [], [], [], []
WALL_ASM = {}                                     # wall -> shapes of its sockets (flanges, bodies, terminals, screws, nuts)
HARNESS = {}                                      # socket label -> (ribbon shapes, wire shapes, length mm)


def add(group, shape, tag=None):
    parts.setdefault(group, []).append(shape)
    if tag is not None:
        tag.append(shape)
    return shape


# ------------------------------------------------------------------ enclosure: shell (P6: solid, print-ready)
R_C = E['corner_radius_mm']


def rounded_prism(x0, y0, x1, y1, r, z0, h):
    """Box with its four vertical edges rounded (radius r)."""
    b = box(x0, y0, z0, x1, y1, z0 + h)
    if r < 0.1:                                   # P7: R4 outer corners, so offsets past the radius are sharp
        return b
    return b.makeFillet(r, [e for e in b.Edges if abs(abs(e.tangentAt(e.FirstParameter).z) - 1) < 1e-9])


def halfspace_above(dz=0.0):
    """Everything above the lid underside plane shifted by dz (vertical)."""
    y0, y1 = -20.0, D + 20.0
    return Part.Face(Part.makePolygon([V(-20, y0, lid_under(y0) + dz), V(-20, y1, lid_under(y1) + dz),
                                       V(-20, y1, HR + 80), V(-20, y0, HR + 80), V(-20, y0, lid_under(y0) + dz)])
                     ).extrude(V(W + 40, 0, 0))


def halfspace_below_top():
    y0, y1 = -20.0, D + 20.0
    top = lambda y: HF + (HR - HF) * y / D  # noqa: E731
    return Part.Face(Part.makePolygon([V(-20, y0, -20), V(-20, y1, -20), V(-20, y1, top(y1)), V(-20, y0, top(y0)),
                                       V(-20, y0, -20)])).extrude(V(W + 40, 0, 0))


def planar_edges(shape, pred):
    """Edges of the planar faces whose normal passes pred (outer boundary of a top / bottom face)."""
    out = []
    for f in shape.Faces:
        if f.Surface.TypeId == 'Part::GeomPlane' and pred(f.normalAt(0, 0)):
            out += f.Edges
    return out


outer = rounded_prism(0, 0, W, D, R_C, 0, HR + 10).common(halfspace_below_top())
above = halfspace_above()
lid = outer.common(above)
lid = lid.makeFillet(E['lid_top_fillet_mm'], planar_edges(lid, lambda n: n.z > 0.9))
lid = lid.makeChamfer(E['seam_chamfer_mm'], planar_edges(lid, lambda n: n.z < -0.9))
base = outer.cut(above)
base = base.makeChamfer(E['seam_chamfer_mm'], planar_edges(base, lambda n: n.z > 0.9))
base = base.makeChamfer(E['base_bottom_chamfer_mm'], planar_edges(base, lambda n: n.z < -0.9))
base = base.cut(rounded_prism(TW, TW, W - TW, D - TW, R_C - TW, TB, HR + 20))
# lid lip: a ring just inside the walls under the lid (locates the lid, hides the seam from inside light)
LIP = E['lip']
c0, c1 = TW + LIP['clearance_mm'], TW + LIP['clearance_mm'] + LIP['thickness_mm']
lip = rounded_prism(c0, c0, W - c0, D - c0, R_C - c0, -5, HR + 40).cut(
    rounded_prism(c1, c1, W - c1, D - c1, R_C - c1, -10, HR + 60))
lip = lip.common(halfspace_above(-LIP['height_mm'])).cut(above)
# P7: no screws on the top. Corner pillars of the base (counterbored from under the floor) carry four M3 socket-head
# screws up into heat-set inserts in four bosses under the lid; each pillar stops LF gap under its boss, so the screw
# pulls the lid down onto the wall tops. Per corner the longest standard screw that keeps the head recessed and
# engage_mm of thread in the insert (the lid slopes, so the front and rear pairs differ).
LF = E['lid_fix']
INS = E['insert']
CORNERS = [(LF['xy_from_corner_mm'], LF['xy_from_corner_mm']), (W - LF['xy_from_corner_mm'], LF['xy_from_corner_mm']),
           (LF['xy_from_corner_mm'], D - LF['xy_from_corner_mm']), (W - LF['xy_from_corner_mm'], D - LF['xy_from_corner_mm'])]
HEAD_D, HEAD_H = LF['head_mm']
LID_BOSSES, LID_SCREWS = [], []
for cx_, cy_ in CORNERS:
    zb = lid_under(cy_) - LF['boss_h_mm']                    # boss bottom = where the insert starts
    zt = zb - LF['gap_mm']                                    # pillar top
    LID_BOSSES.append(cyl(LF['boss_d_mm'] / 2, LF['boss_h_mm'] + 1.0, V(cx_, cy_, zb)).cut(
        cyl(INS['hole_d_mm'] / 2, INS['hole_depth_mm'] + 0.01, V(cx_, cy_, zb - 0.01))))
    lo, hi = LF['engage_mm']
    pick = None
    for L_ in sorted(LF['lengths_mm'], reverse=True):        # longest first: the shoulder stays low, near the floor
        z_cb = max(HEAD_H + 0.5, zb + lo - L_)
        e_ = z_cb + L_ - zb
        if lo - 1e-6 <= e_ <= hi + 1e-6 and z_cb < zt - 4.0:
            pick = (L_, z_cb, e_)
            break
    assert pick, ('no standard screw for the corner', cx_, cy_)
    L_, z_cb, e_ = pick
    pillar = cyl(LF['pillar_d_mm'] / 2, zt - (TB - 0.5), V(cx_, cy_, TB - 0.5))
    base = base.fuse(pillar)
    base = base.cut(cyl(LF['hole_d_mm'] / 2, zt + 2, V(cx_, cy_, -1)))
    base = base.cut(cyl(LF['counterbore_d_mm'] / 2, z_cb + 0.01, V(cx_, cy_, -0.01)))
    lip = lip.cut(cyl(LF['pillar_d_mm'] / 2 + 0.4, HR + 20, V(cx_, cy_, -5)))
    LID_SCREWS.append({'xy': [cx_, cy_], 'screw': f'M3 x {L_} ISO 4762', 'thread_in_insert_mm': round(e_, 2),
                       'head_recess_mm': round(z_cb - HEAD_H, 2), 'counterbore_depth_mm': round(z_cb, 2),
                       'pillar_top_z': round(zt, 2), 'z_cb': z_cb, 'L': L_})
lid = lid.fuse(lip)
for b_ in LID_BOSSES:
    lid = lid.fuse(b_)

DN = GEO['din512h']
HN = GEO['harness']
FL_W, FL_H, FL_T = DN['flange_mm']
FL_HOLE = DN['flange_holes_mm']['pitch'] / 2
BODY_R = DN['body_diameter_mm'] / 2
BORE_R = DN['bore_diameter_mm'] / 2
Y_FACE = -FL_T                                   # socket face: the flange front, outside the wall
Y_BP = Y_FACE + DN['face_to_back_plate_end_mm']  # end of the back plate, where the terminals come out (wall frame Y)
Y_TERM = Y_FACE + DN['face_to_terminal_end_mm']
Y_TAB = Y_FACE + DN['face_to_tab_end_mm']
HOLE_R = E['din_hole_mm'] / 2
SOCKETS = []                                     # (wall edge, pos, z, label, wall key, header ref)
WALLS = GEO['walls']
for wall in ('rear', 'left', 'front', 'right'):
    w_ = WALLS[wall]
    for i, pos in enumerate(w_['pos']):
        SOCKETS.append((wall, pos, w_['z'], f"{w_['first_out'] + i}", wall, w_['headers'][i]))
for pos, hdr in zip(WALLS['in']['pos'], WALLS['in']['headers']):
    SOCKETS.append((WALLS['in']['edge'], pos, WALLS['in']['z'], 'IN', 'in', hdr))
PULL = HN['pull_socket']                         # this socket + harness is pulled out in one render
PULL_HDR = next(s[5] for s in SOCKETS if s[3] == PULL)


def tag_of(wallkey, label):
    return 'pull' if label == PULL else wallkey


wall_cuts = []
for wall, pos, zb, label, mod, hdr in SOCKETS:
    hole = cyl(HOLE_R, TW + 2, V(0, -1, zb), V(0, 1, 0))
    for sx in (-1, 1):
        hole = hole.fuse(cyl(E['din_screw_hole_mm'] / 2, TW + 2, V(sx * FL_HOLE, -1, zb), V(0, 1, 0)))
    wall_cuts.append(on_wall(hole, wall, pos))
ub_ = GEO['usb']['body_mm']
usb_zc = UZT + ub_['height'] / 2
for p in U['parts']:
    if p['kind'] != 'usb':
        continue
    sw, sh = E['usb_slot_mm']
    mg = E['usb_pocket_margin_mm']
    x = MX0 + UX + p['XY'][0]
    slot = box(x - sw / 2, D - TW - 1, usb_zc - sh / 2, x + sw / 2, D + 1, usb_zc + sh / 2)
    slot = slot.makeFillet(1.5, [e for e in slot.Edges if abs(e.tangentAt(0).y) > 0.99])
    pocket = box(x - sw / 2 - mg, D - E['usb_pocket_depth_mm'], usb_zc - sh / 2 - mg, x + sw / 2 + mg, D + 1,
                 usb_zc + sh / 2 + mg)
    wall_cuts.append(slot.fuse(pocket))
for h in wall_cuts:
    base = base.cut(h)
# floor bosses under the main board holes (not under the USB standoffs H7 / H8: their screw heads sit there), P6: each
# with an M3 heat-set insert; the main board is screwed down from the top (M3 x 6 pan head)
MAIN_SCREWS = []
for h in GEO['main_holes']:
    p = mb(*h['XY'])
    if h.get('usb_standoff'):
        continue
    boss = cyl(INS['boss_d_mm'] / 2, MZ0 - TB + 0.5, V(p.x, p.y, TB - 0.5))
    base = base.fuse(boss.cut(cyl(INS['hole_d_mm'] / 2, INS['hole_depth_mm'] + 0.01, V(p.x, p.y, MZ0 - INS['hole_depth_mm']))))
    add('insert', cyl(2.3, 5.7, V(p.x, p.y, MZ0 - 5.7)))
    MAIN_SCREWS.append(add('screw_main', cyl(2.75, 2.0, V(p.x, p.y, MZT))))
FT = E['feet']
for fx in (FT['xy_from_corner_mm'], W - FT['xy_from_corner_mm']):
    for fy in (FT['xy_from_corner_mm'], D - FT['xy_from_corner_mm']):
        base = base.cut(cyl(FT['recess_d_mm'] / 2, FT['recess_depth_mm'] + 0.01, V(fx, fy, -0.01)))
        add('feet', cyl(FT['foot_d_mm'] / 2, FT['foot_h_mm'], V(fx, fy, FT['recess_depth_mm'] - FT['foot_h_mm'])))
for sc_ in LID_SCREWS:                       # insert in the lid boss, socket-head screw from below
    cx_, cy_ = sc_['xy']
    zb = lid_under(cy_) - LF['boss_h_mm']
    add('lid_insert', cyl(2.3, 5.7, V(cx_, cy_, zb)))      # P7: lid inserts are their own group (exploded views)
    add('lid_screw', cyl(HEAD_D / 2, HEAD_H, V(cx_, cy_, sc_['z_cb'] - HEAD_H)).fuse(
        cyl(1.45, sc_['L'], V(cx_, cy_, sc_['z_cb']))))
base = base.removeSplitter()


def pfrustum(x0, y0, x1, y1, z0, grow, z1):
    """Rectangle (panel KiCad coordinates) at z0 lofted to the same rectangle grown by `grow` at z1 (local frame)."""
    def sq(z, g):
        pts = [V(x0 - g, -y1 - g, z), V(x1 + g, -y1 - g, z), V(x1 + g, -y0 + g, z), V(x0 - g, -y0 + g, z)]
        return Part.makePolygon(pts + [pts[0]])
    return Part.makeLoft([sq(z0, 0.0), sq(z1, grow)], True)


# ------------------------------------------------------------------ lid cut-outs, key wells + switch plate, standoffs
lid_cuts = []
lcd = GEO['lcd']
mg = E['lcd_window_margin_mm']
ax0, ay0, ax1, ay1 = lcd['active_mm']
ch = E['window_chamfer_mm']
lid_cuts.append(panel_local(pbox(ax0 - mg, ay0 - mg, ST['lid_under'] - 1, ax1 + mg, ay1 + mg, ST['lid_top'] + 1)))
lid_cuts.append(panel_local(pfrustum(ax0 - mg, ay0 - mg, ax1 + mg, ay1 + mg, ST['lid_top'] - ch, ch + 1.0, ST['lid_top'] + 1.0)))
kh = E['key_hole_mm'] / 2
SP = E['switch_plate']
PLATE_TOP = ST['mx_plate_line']
PLATE_BOT = PLATE_TOP - SP['thickness_mm']
kxs = [k['centre_XY'][0] for k in GEO['keys']['list']]
kys = [k['centre_XY'][1] for k in GEO['keys']['list']]
kw = E['key_well_wall_mm']
# one key deck under the lid: six wells down to an MX switch plate (14 mm holes, 1.5 mm thick, top on the plate line)
KEY_DECK = pbox(min(kxs) - kh - kw, min(kys) - kh - kw, PLATE_BOT, max(kxs) + kh + kw, max(kys) + kh + kw,
                ST['lid_under'] + 0.5)
lid = lid.fuse(panel_local(KEY_DECK))
for k in GEO['keys']['list']:
    kx, ky = k['centre_XY']
    lid_cuts.append(panel_local(pbox(kx - kh, ky - kh, PLATE_TOP, kx + kh, ky + kh, ST['lid_top'] + 1)))
    lid_cuts.append(panel_local(pfrustum(kx - kh, ky - kh, kx + kh, ky + kh, ST['lid_top'] - ch, ch + 1.0, ST['lid_top'] + 1.0)))
    hp = SP['hole_mm'] / 2
    lid_cuts.append(panel_local(pbox(kx - hp, ky - hp, PLATE_BOT - 1, kx + hp, ky + hp, PLATE_TOP + 0.5)))
for h in GEO['panel_holes']:                  # P6: 8 mm bosses with M3 heat-set inserts, screws from under the board
    hx, hy = h['XY']
    so = cyl(INS['boss_d_mm'] / 2, ST['lid_under'] + 0.5, V(hx, -hy, 0)).cut(
        cyl(INS['hole_d_mm'] / 2, INS['hole_depth_mm'] + 0.01, V(hx, -hy, -0.01)))
    lid = lid.fuse(panel_local(so))
    add('lid_insert', panel_local(cyl(2.3, 5.7, V(hx, -hy, 0))))
    add('screw_panel', panel_local(cyl(2.75, 2.0, V(hx, -hy, -PCB_T - 2.0))))
for c_ in lid_cuts:
    lid = lid.cut(c_)
lid = lid.removeSplitter()

# ------------------------------------------------------------------ printed labels (P6: two-colour inlay flush in the lid
# top, socket labels debossed in the walls). P7 (Torso S-4 as the reference): lowercase Inter SemiBold, every key label
# left-aligned under its well, the logo lockup right of the LCD window, lowercase socket labels and a brand line.
PR = E['print']
FONT = OUT / 'Inter-SemiBold.ttf'
if not FONT.exists():                         # Inter SemiBold (SIL OFL 1.1) out of the system Inter collection
    from fontTools.ttLib import TTCollection
    TTCollection('/usr/share/fonts/inter/Inter.ttc').fonts[12].save(str(FONT))
CAP = 0.728                                   # Inter cap height / em


def text_faces(s, size, track=0.0):
    faces = []
    for ch_ in Part.makeWireString(s, str(FONT), size, track):
        if ch_:
            faces.append(Part.makeFace(ch_, 'Part::FaceMakerBullseye'))
    return faces


def rect_face(x0, y0, x1, y1):
    return Part.Face(Part.makePolygon([V(x0, y0, 0), V(x1, y0, 0), V(x1, y1, 0), V(x0, y1, 0), V(x0, y0, 0)]))


def mark_faces(d, ticks):
    """The clock center mark, centre (0, 0), diameter d: `ticks` radial ticks (the 16 outputs; the one at twelve longer
    = the downbeat), one hand at twelve and a hub."""
    r = d / 2
    out = []
    for k in range(ticks):
        long_ = k == 0
        t = rect_face(-0.5, r - (4.4 if long_ else 3.0), 0.5, r)
        t.rotate(V(0, 0, 0), V(0, 0, 1), -360.0 * k / ticks)
        out.append(t)
    hand = rect_face(-0.6, 0.0, 0.6, r - 6.0).fuse(Part.Face(Part.Wire(Part.makeCircle(1.5, V(0, 0, 0)))))
    out.append(hand.removeSplitter())
    return out


def solid_of(faces, z0, depth):
    solids = [f.extrude(V(0, 0, depth)) for f in faces]
    for s_ in solids:
        s_.translate(V(0, 0, z0))
    out = solids[0]
    for s_ in solids[1:]:
        out = out.fuse(s_)
    return out.removeSplitter()


def place_faces(faces, dx, dy):
    out = []
    for f in faces:
        f = f.copy()
        f.translate(V(dx, dy, 0))
        out.append(f)
    return out


def label_solid(s, size, x, y, z0, depth, align='m', track=0.0):
    """Text in the XY plane, baseline at y, ink aligned l / m / r on x, z0..z0 + depth."""
    tf = text_faces(s, size, track)
    bb = Part.makeCompound(tf).BoundBox
    dx = x - {'l': bb.XMin, 'm': (bb.XMin + bb.XMax) / 2, 'r': bb.XMax}[align]
    return solid_of(place_faces(tf, dx, y), z0, depth)


LIDZ0 = ST['lid_top'] - PR['inlay_depth_mm']
DEPTH = 1.0 + PR['inlay_depth_mm']
size, gap = PR['lid_label_mm'], PR['label_gap_mm']
lid_labels = []
ICON_STROKE = PR['icon_stroke_mm']             # Inter's own outline glyphs are 0.41 mm at 4 mm: drawn thicker here


def icon_faces(kind, cap):
    """Outline stop square / play triangle (Torso style), cap high, left edge x 0, on the baseline."""
    if kind == '\u25a1':
        pts = [V(0, 0, 0), V(cap, 0, 0), V(cap, cap, 0), V(0, cap, 0)]
        t = ICON_STROKE
    else:                                         # a little larger, thinner stroke: the hole stays open
        h = cap * 1.25
        pts = [V(0, (cap - h) / 2, 0), V(h * 0.87, cap / 2, 0), V(0, (cap + h) / 2, 0)]
        t = ICON_STROKE - 0.1
    outer = Part.Face(Part.makePolygon(pts + [pts[0]]))
    inner = outer.makeOffset2D(-t, join=2)
    return [outer.cut(inner)], outer.BoundBox.XMax


def key_label(legend, size, x, y):
    """A key legend left-aligned at x, baseline y; a leading outline glyph is drawn as an icon."""
    faces, x_text = [], 0.0
    if legend[0] in ('\u25a1', '\u25b7'):
        f_, w_ = icon_faces(legend[0], size * CAP)
        faces += f_
        x_text = w_ + PR['icon_gap_mm']
        legend = legend[1:].lstrip()
    tf = text_faces(legend, size, PR['label_tracking_mm'])
    tx0 = Part.makeCompound(tf).BoundBox.XMin
    faces += place_faces(tf, x_text - tx0, 0.0)
    return solid_of(place_faces(faces, x, y), LIDZ0, DEPTH)


for k in GEO['keys']['list']:                     # under the well, left-aligned to its edge (Torso style)
    kx, ky = k['centre_XY']
    yb = ky + kh + gap + size * CAP               # baseline (KiCad Y): ascenders start `gap` under the well
    lid_labels.append(key_label(k['legend'], size, kx - kh, -yb))
# logo lockup right of the LCD window: mark + wordmark over a descriptor, right edge on the last key well, centred on
# the window height
LG = PR['logo']
wx0, wy0, wx1, wy1 = ax0 - mg, ay0 - mg, ax1 + mg, ay1 + mg   # LCD window (panel KiCad)
right = max(kxs) + kh
mk = mark_faces(LG['mark_d_mm'], LG['mark_ticks'])
wm = text_faces(LG['wordmark'], LG['wordmark_mm'], LG['wordmark_tracking_mm'])
ds = text_faces(LG['descriptor'], LG['descriptor_mm'], PR['label_tracking_mm'])
bw, bd = Part.makeCompound(wm).BoundBox, Part.makeCompound(ds).BoundBox
text_w = max(bw.XLength, bd.XLength)
x_text = right - text_w                           # text block left edge (ink)
x_mark = x_text - LG['mark_gap_mm'] - LG['mark_d_mm'] / 2
yc = -(wy0 + wy1) / 2                             # window centre, local frame (Y up)
line_gap = LG['descriptor_mm'] * 1.15             # wordmark baseline -> descriptor cap top
block_h = LG['wordmark_mm'] * CAP + line_gap + LG['descriptor_mm'] * CAP
y_wm = yc + block_h / 2 - LG['wordmark_mm'] * CAP  # wordmark baseline
y_ds = y_wm - line_gap - LG['descriptor_mm'] * CAP
logo_faces = (place_faces(mk, x_mark, yc) + place_faces(wm, x_text - bw.XMin, y_wm) +
              place_faces(ds, x_text - bd.XMin, y_ds))
LOGO_BOX = Part.makeCompound(logo_faces).BoundBox
assert LOGO_BOX.XMin > wx1 + 6.0, ('logo too close to the LCD window', LOGO_BOX.XMin, wx1)
lid_labels.append(solid_of(logo_faces, LIDZ0, DEPTH))
LID_PRINT = []
for s_ in lid_labels:
    s_ = panel_local(s_)
    LID_PRINT.append(s_.common(lid))
    lid = lid.cut(s_)
lid = lid.removeSplitter()


def wall_text(wall, pos, x, zb_, s, size_, align='m'):
    """Debossed text on a wall's outer face (wall frame: X along the wall, Y into the box), baseline at z zb_."""
    t = label_solid(s, size_, x, 0.0, -PR['wall_deboss_mm'], PR['wall_deboss_mm'] + 1.0, align=align,
                    track=PR['label_tracking_mm'])
    t.rotate(V(0, 0, 0), V(1, 0, 0), 90)        # text plane XY -> XZ, depth -Z -> +Y (into the wall)
    t.translate(V(0, 0, zb_))
    return on_wall(t, wall, pos)


wall_texts = []
nsz, tsz = PR['wall_label_mm'], PR['wall_text_mm']
for wall, pos, zb, label, mod, hdr in SOCKETS:
    if mod == 'in':                             # beside the IN socket, away from OUT 1
        txt = 'midi in'
        w_in = Part.makeCompound(text_faces(txt, nsz)).BoundBox.XLength
        wall_texts.append(wall_text(wall, pos, -(FL_W / 2 + 2.0 + w_in / 2), zb - nsz * CAP / 2, txt, nsz))
    elif wall == 'rear':                        # rear row sits high: label under the flange
        wall_texts.append(wall_text(wall, pos, 0.0, zb - FL_H / 2 - 1.5 - nsz * CAP, f'out {label}', nsz))
    else:
        wall_texts.append(wall_text(wall, pos, 0.0, zb + FL_H / 2 + 1.5, f'out {label}', nsz))
ub_ = GEO['usb']['body_mm']
USB_WORD = {'PC': 'usb', '5V': 'power'}
for p_ in U['parts']:
    if p_['kind'] == 'usb':
        x = MX0 + UX + p_['XY'][0]
        sw, sh = E['usb_slot_mm']
        zb_ = usb_zc - sh / 2 - E['usb_pocket_margin_mm'] - 1.4 - tsz * CAP
        wall_texts.append(wall_text('rear', x, 0.0, zb_, USB_WORD[p_['label']], tsz))
BR = PR['wall_brand']
for line_, z_ in zip(BR['lines'], BR['z_mm']):
    wall_texts.append(wall_text('rear', BR['box_x_mm'], 0.0, z_, line_, tsz))
BASE_PRINT = []
for s_ in wall_texts:
    BASE_PRINT.append(s_.common(base))
    base = base.cut(s_)
base = base.removeSplitter()
GLYPHS = {}
for name_, sol in (('lid_print', LID_PRINT), ('base_print', BASE_PRINT)):
    ss = [s for sh in sol for s in sh.Solids]
    touch = [(i, j, [round(v, 1) for v in (ss[i].BoundBox.XMin, ss[i].BoundBox.YMin)]) for i in range(len(ss))
             for j in range(i + 1, len(ss)) if ss[i].BoundBox.intersect(ss[j].BoundBox) and ss[i].distToShape(ss[j])[0] < 0.05]
    assert not touch, (name_, 'glyphs touch', touch)
    GLYPHS[name_] = len(ss)


# ------------------------------------------------------------------ IDC header + plug (box frame / wall frame)
def idc_shapes(n, length_axis, up_axis, side_axis, centre, z_dir=1.0):
    """Shrouded 2 x n/2 IDC header (8.9 high) + plugged socket (+6.6): long axis, mating axis (away from the board),
    third axis; centre = header centre on the board surface. Returns (header, plug)."""
    L = n / 2 * 2.54 + 7.6

    def blk(a0, a1, w0, w1, h0, h1):
        pts = []
        for a in (a0, a1):
            for w in (w0, w1):
                for h in (h0, h1):
                    pts.append(centre + length_axis * a + side_axis * w + up_axis * h)
        xs, ys, zs = [p.x for p in pts], [p.y for p in pts], [p.z for p in pts]
        return box(min(xs), min(ys), min(zs), max(xs), max(ys), max(zs))
    hdr = blk(-L / 2, L / 2, -4.45, 4.45, 0, 8.9).cut(blk(-L / 2 + 1.0, L / 2 - 1.0, -3.45, 3.45, 1.5, 9.0))
    plug = blk(-L / 2 + 1.2, L / 2 - 1.2, -3.3, 3.3, 2.5, 15.5)
    return hdr, plug


# ------------------------------------------------------------------ main board and its parts
mpcb = box(MX0, D - MY0 - BH, MZ0, MX0 + BW, D - MY0, MZT)
for h in GEO['main_holes']:
    p = mb(*h['XY'])
    mpcb = mpcb.cut(cyl(1.6, 5, V(p.x, p.y, MZ0 - 1)))
add('main_pcb', mpcb)


def strip(cx, cy, n, z0, h, along_y=True):
    """1 x n 2.54 mm strip body centred on (cx, cy) in the box frame."""
    lx, ly = (1.27, n * 1.27) if along_y else (n * 1.27, 1.27)
    return box(cx - lx, cy - ly, z0, cx + lx, cy + ly, z0 + h)


MAIN_PLUG_TOP = {}
IDC_WAYS = {'2x03': 6, '2x05': 10, '2x08': 16}
for t in GEO['main_tht']:
    X, Y = t['XY']
    p = mb(X, Y)
    if t['ref'] == 'J3':
        add('idc', box(p.x - 6.35, p.y - 1.27, MZT, p.x + 6.35, p.y + 1.27, MZT + 2.5))
        add('pins', box(p.x - 6.0, p.y - 0.3, MZT, p.x + 6.0, p.y + 0.3, MZT + 8.5))
    elif t['ref'] in ('J6', 'J7'):               # Preci-Dip 310 socket strips (4.2 mm) under the USB board headers
        add('preci_socket', strip(p.x, p.y, 5, MZT, USTK['main_socket_height']), MAIN_SOCKETS)
    else:
        n = next(v for k, v in IDC_WAYS.items() if k in t['footprint'])
        along = V(1, 0, 0) if t['rot'] in (90, 270) else V(0, 1, 0)
        side = V(0, 1, 0) if t['rot'] in (90, 270) else V(1, 0, 0)
        hdr, plug = idc_shapes(n, along, V(0, 0, 1), side, V(p.x, p.y, MZT))
        add('idc', hdr, IDC_MAIN)
        add('idc_plug__pull' if t['ref'] == PULL_HDR else 'idc_plug', plug, IDC_MAIN)
        MAIN_PLUG_TOP[t['ref']] = (V(p.x, p.y, MZT + 15.5), along)
# larger SMD packages at their planned group spots (Dwgs.User on the P4 board): (X, Y, w, h, t) in main KiCad mm
SMD = [(64.0, 37.0, 8.7, 3.9, 1.6), (20.5, 75.0, 3.9, 8.7, 1.6), (79.0, 106.8, 8.7, 3.9, 1.6),   # 74HCT125 x 4
       (141.0, 92.0, 3.9, 8.7, 1.6),
       (134.0, 48.0, 7.6, 6.5, 3.6),                                   # H11L1SM under J10
       (72.0, 72.0, 10.0, 10.0, 0.9), (60.0, 72.0, 5.3, 5.3, 1.8),     # RP2350B, W25Q128
       (84.0, 72.0, 3.2, 2.5, 0.9),                                    # crystal
       (132.0, 10.0, 6.5, 3.5, 1.8), (132.0, 17.0, 3.2, 1.6, 1.6),     # AMS1117 + 100u under the USB board
       (119.0, 34.5, 2.9, 1.6, 1.1)]                                   # 27R / sense block
for x, y, w, h, t in SMD:
    p = mb(x, y)
    add('smd', box(p.x - w / 2, p.y - h / 2, MZT, p.x + w / 2, p.y + h / 2, MZT + t))

# ------------------------------------------------------------------ USB board stack (P2, re-positioned in P3, unchanged in P4)
ux0, uy0, ux1, uy1 = U['outline_mm']
a, b = ub(ux0, uy1, -U['thickness_mm']), ub(ux1, uy0, 0)
upcb = box(a.x, a.y, a.z, b.x, b.y, b.z)
for h in U['holes']:
    p = ub(*h['XY'])
    upcb = upcb.cut(cyl(1.6, 5, V(p.x, p.y, UZB - 1)))
add('usb_pcb', upcb, USB_ASM)
for p in U['parts']:
    if p['kind'] == 'usb':
        q = ub(p['XY'][0], 0)
        shell = box(q.x - ub_['width'] / 2, q.y - ub_['depth'], UZT, q.x + ub_['width'] / 2, q.y, UZT + ub_['height'])
        shell = shell.makeFillet(1.0, [e for e in shell.Edges if abs(e.tangentAt(0).y) > 0.99])
        shell = shell.cut(box(q.x - 4.17, q.y - 6.0, UZT + 0.35, q.x + 4.17, q.y + 1, UZT + ub_['height'] - 0.35))
        add('usb', shell, USB_ASM)
    else:                                        # Preci-Dip 350 pin header on B: 3.5 mm insulator, pins into the socket
        q = ub(*p['XY'])
        add('preci_header', strip(q.x, q.y, 5, UZB - USTK['header_insulator'], USTK['header_insulator']), USB_ASM)
        for k in range(5):
            yk = q.y + (2 - k) * 2.54
            add('preci_pins', box(q.x - 0.235, yk - 0.235, UZB - USTK['header_insulator'] - USTK['header_pin_engaged'],
                                q.x + 0.235, yk + 0.235, UZB - USTK['header_insulator']))
for x, y, w, h, t in ((14.0, 15.0, 2.9, 1.6, 1.1), (24.0, 13.0, 3.2, 1.6, 1.0), (24.0, 18.5, 4.3, 2.6, 2.3),
                      (30.0, 15.0, 2.0, 1.25, 1.25)):   # USBLC6, PTC, SMAJ, 10u
    q = ub(x, y)
    add('smd_usb', box(q.x - w / 2, q.y - h / 2, UZT, q.x + w / 2, q.y + h / 2, UZT + t), USB_ASM)
for h in U['holes']:                             # M3 x 8 hex standoffs (5.5 AF) + pan-head screws above and below
    q = ub(*h['XY'])
    add('standoff', hexagon(q.x, q.y, MZT, USTK['standoff'], 5.5))
    add('screw_top', cyl(2.75, 2.2, V(q.x, q.y, UZT)), USB_ASM)
    add('screw', cyl(2.75, 2.2, V(q.x, q.y, MZ0 - 2.2)))


# ------------------------------------------------------------------ DIN-512H sockets (wall frame), no boards (P4)
def flange_shape():
    """28 x 19 flange (centre disc + two lobes around the holes), Y from the socket face to the wall."""
    ax = V(0, 1, 0)
    s = cyl(FL_H / 2, FL_T, V(0, Y_FACE, 0), ax)
    lobe_x = FL_W / 2 - DN['flange_lobe_radius_mm']
    s = s.fuse(box(-lobe_x, Y_FACE, -DN['flange_lobe_radius_mm'], lobe_x, 0, DN['flange_lobe_radius_mm']))
    for sx in (-1, 1):
        s = s.fuse(cyl(DN['flange_lobe_radius_mm'], FL_T, V(sx * lobe_x, Y_FACE, 0), ax))
    for sx in (-1, 1):
        s = s.cut(cyl(DN['flange_holes_mm']['diameter'] / 2, FL_T + 2, V(sx * FL_HOLE, Y_FACE - 1, 0), ax))
    return s.cut(cyl(BORE_R, FL_T + 2, V(0, Y_FACE - 1, 0), ax)).removeSplitter()


FLANGE = flange_shape()
# footprint pads (KiCad X, Y down) -> wall frame (X, Z up): pin 1 on the right, the arc below the bore
PINS = {'1': (3.5, 0.0), '4': (2.475, 2.475), '2': (0.0, 3.5), '5': (-2.475, 2.475), '3': (-3.5, 0.0)}


def socket(zb):
    """One DIN-512H in the wall frame of its socket (X 0 = axis), bore at z zb. Returns {group: shape}."""
    ax = V(0, 1, 0)
    out = {}
    fl = FLANGE.copy()
    fl.translate(V(0, 0, zb))
    out['din_flange'] = fl
    body = cyl(BODY_R, Y_BP - 1.6, V(0, 0, zb), ax)                                       # wall face -> back plate
    body = body.fuse(box(-5.55, Y_BP - 1.6, zb - 5.55, 5.55, Y_BP, zb + 5.55))            # back plate
    body = body.cut(cyl(BORE_R, 10.5, V(0, Y_FACE - 0.5, zb), ax))
    out['din_body'] = body
    ins = cyl(5.85, 3.0, V(0, 8.0, zb), ax)
    for k, (px, py) in PINS.items():
        ins = ins.fuse(cyl(0.6, 6.5, V(px, 1.5, zb - py), ax))
    out['din_insert'] = ins
    term = None
    for k, (px, py) in PINS.items():           # flat terminals (solder lugs) straight out of the back plate
        a = math.atan2(-py, px)
        t = box(-1.15, Y_BP, -0.4, 1.15, Y_TERM, 0.4)
        t.rotate(V(0, 0, 0), V(0, 1, 0), -math.degrees(a))
        t.translate(V(px, 0, zb - py))
        term = t if term is None else term.fuse(t)
    term = term.fuse(box(-2.25, Y_BP, zb + 6.15 - 0.3, 2.25, Y_TAB, zb + 6.15 + 0.3))     # shell tab
    out['din_pins'] = term
    screws, nuts = None, None
    for sx in (-1, 1):                         # M3 x 8 pan head through flange + wall, nut on the inner face
        s = cyl(2.75, 2.0, V(sx * FL_HOLE, Y_FACE - 2.0, zb), ax).fuse(
            cyl(1.45, 8.0, V(sx * FL_HOLE, Y_FACE, zb), ax))
        n = hexagon(0, 0, 0, 2.4, 5.5)
        n.rotate(V(0, 0, 0), V(1, 0, 0), -90)
        n.rotate(V(0, 0, 0), V(0, 1, 0), 30)
        n.translate(V(sx * FL_HOLE, TW, zb))
        n = n.cut(cyl(1.5, 3.0, V(sx * FL_HOLE, TW - 0.2, zb), ax))
        screws = s if screws is None else screws.fuse(s)
        nuts = n if nuts is None else nuts.fuse(n)
    out['din_screw'] = screws
    out['din_nut'] = nuts
    return out


for wall, pos, zb, label, mod, hdr in SOCKETS:
    asm = WALL_ASM.setdefault(mod, [])
    for g, shp in socket(zb).items():
        add(f'{g}__{tag_of(mod, label)}', on_wall(shp, wall, pos), asm)


# ------------------------------------------------------------------ panel board and its parts (local frame)
px0, py0, px1, py1 = P['outline_mm']
ppcb = pbox(px0, py0, -PCB_T, px1, py1, 0)
for h in GEO['panel_holes']:
    hx, hy = h['XY']
    ppcb = ppcb.cut(cyl(1.6, 5, V(hx, -hy, -3)))
for hx, hy in lcd['standoff_holes_mm']:     # P5: M2 holes of the 1.54" module
    ppcb = ppcb.cut(cyl(lcd['standoff_hole_d_mm'] / 2, 5, V(hx, -hy, -3)))
add('panel_pcb', panel_local(ppcb))
lp = lcd['pcb_mm']
lcd_pcb = pbox(lp[0], lp[1], ST['lcd_pcb_bottom'], lp[2], lp[3], ST['lcd_pcb_top'])
for hx, hy in lcd['standoff_holes_mm']:
    lcd_pcb = lcd_pcb.cut(cyl(1.0, 5, V(hx, -hy, 0)))
add('lcd_pcb', panel_local(lcd_pcb))
gl = lcd['glass_mm']
add('lcd_glass', panel_local(pbox(gl[0], gl[1], ST['lcd_pcb_top'], gl[2], gl[3], ST['lcd_glass_top'] - 0.05)))
add('lcd_active', panel_local(pbox(ax0, ay0, ST['lcd_glass_top'] - 0.05, ax1, ay1, ST['lcd_glass_top'])))
# P5: the module's 8-pin header in its row: plastic under the module, long pins through the panel board (trim them),
# short pins through the module board
(hx1, hy1), (hsx, hsy) = lcd['header_pin1_XY_mm'], lcd['header_step_XY_mm']
hx8, hy8 = hx1 + 7 * hsx, hy1 + 7 * hsy
rx0, ry0, rx1, ry1 = min(hx1, hx8) - 1.27, min(hy1, hy8) - 1.27, max(hx1, hx8) + 1.27, max(hy1, hy8) + 1.27
add('lcd_pins', panel_local(pbox(rx0, ry0, ST['lcd_pcb_bottom'] - 2.5, rx1, ry1, ST['lcd_pcb_bottom'])))
for i in range(8):
    px_, py_ = hx1 + i * hsx, hy1 + i * hsy
    add('lcd_pins', panel_local(pbox(px_ - 0.32, py_ - 0.32, -PCB_T - ST['lcd_pins_below_pcb'], px_ + 0.32, py_ + 0.32,
                                     ST['lcd_pcb_top'] + 1.4)))
# 4 x M2 x 3 round spacers under the module, M2 x 8 pan-head screws from the top, nuts under the panel board
for hx, hy in lcd['standoff_holes_mm']:
    add('standoffs', panel_local(cyl(2.0, ST['lcd_pcb_bottom'], V(hx, -hy, 0)).cut(cyl(1.1, 5, V(hx, -hy, -1)))))
    add('standoffs', panel_local(cyl(1.9, 1.3, V(hx, -hy, ST['lcd_pcb_top']))))
    add('standoffs', panel_local(cyl(2.3, 1.6, V(hx, -hy, -PCB_T - 1.6))))
    add('standoffs', panel_local(cyl(1.0, ST['m2_nut_below_pcb'] - 1.6, V(hx, -hy, -PCB_T - ST['m2_nut_below_pcb']))))
for k in GEO['keys']['list']:
    kx, ky = k['centre_XY']
    sw = pbox(kx - 6.95, ky - 6.95, 0, kx + 6.95, ky + 6.95, ST['mx_plate_line'])   # 13.9: clips into the 14.0 plate
    sw = sw.fuse(pbox(kx - 7.8, ky - 7.8, ST['mx_plate_line'], kx + 7.8, ky + 7.8, ST['mx_plate_line'] + 1.0))
    sw = sw.fuse(frustum(kx, ky, ST['mx_plate_line'] + 1.0, 14.6, ST['mx_housing_top'], 11.0))
    sw = sw.fuse(pbox(kx - 1.0, ky - 1.0, -ST['mx_pins_below_pcb'] - PCB_T, kx + 1.0, ky + 1.0, 0))   # centre post / pins
    add('mx', panel_local(sw))
    add('mx_stem', panel_local(pbox(kx - 2.0, ky - 2.0, ST['mx_housing_top'], kx + 2.0, ky + 2.0, ST['keycap_bottom'] + 0.5)))
    cap = frustum(kx, ky, ST['keycap_bottom'], ST['keycap_size'], ST['keycap_top'], 14.5)
    add('keycap_' + k['label'].lower().replace('+', 'up').replace('-', 'dn'), panel_local(cap))
for t in GEO['panel_tht']:
    if t['ref'] not in ('J1', 'J2'):
        continue
    cx, cy = t['centre_XY']
    n = 16 if t['ref'] == 'J2' else 10
    hdr, plug = idc_shapes(n, V(1, 0, 0), V(0, 0, -1), V(0, 1, 0), V(cx, -cy, -PCB_T))
    add('idc', panel_local(hdr), IDC_PANEL)
    add('idc_plug', panel_local(plug), IDC_PANEL)
for c_ in GEO['panel_smd']:
    cx, cy = c_['XY']
    add('smd_panel', panel_local(pbox(cx - 1.0, cy - 0.65, 0, cx + 1.0, cy + 0.65, 1.0)))


# ------------------------------------------------------------------ ribbons (lofts between plug faces)
def section(c, width_axis, thick_axis, w):
    pts = [c + width_axis * (-w / 2) + thick_axis * -0.45, c + width_axis * (w / 2) + thick_axis * -0.45,
           c + width_axis * (w / 2) + thick_axis * 0.45, c + width_axis * (-w / 2) + thick_axis * 0.45]
    return Part.makePolygon(pts + [pts[0]])


def loft(sections):
    return Part.makeLoft(sections, True)


def panel_ribbon(main_ref, panel_ref, ways):
    w = ways * 1.27
    a, along = MAIN_PLUG_TOP[main_ref]
    a = a + V(0, 0, 0.45)
    pt_ = next(t for t in GEO['panel_tht'] if t['ref'] == panel_ref)
    cx, cy = pt_['centre_XY']
    b = P_PL.multVec(V(cx, -cy, -PCB_T - 15.5 - 0.45))
    mid = (a + b) * 0.5 + V(0, 0, -2.0)
    return loft([section(a, along, V(0, 0, 1), w), section(mid, along, V(0, 0, 1), w), section(b, along, V(0, 0, 1), w)])


# lug of each harness wire: wire -> (DIN pin key in PINS or 'tab'); wires 5 / 6 are cut back at the ribbon end
WIRE_LUG = {1: '4', 2: '2', 3: '5', 4: 'tab'}


def bezier(p0, p1, p2, p3, t):
    u = 1 - t
    return p0 * (u ** 3) + p1 * (3 * u * u * t) + p2 * (3 * u * t * t) + p3 * (t ** 3)


def bezier_d(p0, p1, p2, p3, t):
    u = 1 - t
    return (p1 - p0) * (3 * u * u) + (p2 - p1) * (6 * u * t) + (p3 - p2) * (3 * t * t)


def harness(wall, pos, zb, ref):
    """6-way ribbon from the main-board plug of `ref` to behind the socket, plus four wires to the lugs.
    The ribbon lies across the plug top, leaves it toward the wall at the plug edge (horizontal), and an S-bend takes it
    to the ribbon end behind the socket (horizontal again, toward the wall); its width stays along the wall."""
    ways = HN['ways']
    w = ways * HN['pitch_mm']
    nrm = wall_dir(wall, 0, 1)                    # into the box
    tan = wall_dir(wall, 1, 0)                    # along the wall
    top, along = MAIN_PLUG_TOP[ref]
    assert abs(abs(along.dot(tan)) - 1) < 1e-6, (ref, wall)
    half = HN['plug_mm'][1] / 2
    zr = top.z + 0.45
    a_in = V(top.x, top.y, zr) + nrm * half       # far edge of the plug top
    b = V(top.x, top.y, zr) - nrm * half          # wall-side edge: the ribbon leaves here
    a = wpt(wall, pos, 0, HN['ribbon_end_Y_mm'], zb)
    zax = V(0, 0, 1)
    shapes = [loft([section(a_in, tan, zax, w), section(b, tan, zax, w)])]
    d = (b - a).dot(nrm)                          # horizontal run from the plug edge to the ribbon end
    k = max(0.45 * d, 3.0)
    p0, p1, p2, p3 = b, b - nrm * k, a + nrm * k, a
    secs, length, prev = [], 0.0, None
    for i in range(9):
        t = i / 8
        c = bezier(p0, p1, p2, p3, t)
        dv = bezier_d(p0, p1, p2, p3, t)
        dv.normalize()
        th = dv.cross(tan)                         # width stays along the wall (no twist), thickness across the path
        th.normalize()
        secs.append(section(c, tan, th, w))
        if prev is not None:
            length += (c - prev).Length
        prev = c
    try:
        shapes.append(Part.makeLoft(secs, True, False))
    except Exception:                              # a smooth loft that fails is replaced by a ruled one, never hidden
        shapes.append(Part.makeLoft(secs, True, True))
    wires, wlen = [], 0.0
    for k_, lug in WIRE_LUG.items():
        xw = (ways / 2 + 0.5 - k_) * HN['pitch_mm']
        s0 = wpt(wall, pos, xw, HN['ribbon_end_Y_mm'], zb)
        if lug == 'tab':
            s1 = wpt(wall, pos, 0.0, Y_TAB - 1.0, zb + 6.15)
        else:
            px, py = PINS[lug]
            s1 = wpt(wall, pos, px, Y_TERM - 1.0, zb - py)
        v = s1 - s0
        wires.append(cyl(0.45, v.Length, s0, v))
        wlen = max(wlen, v.Length)
    return shapes, wires, half * 2 + length + wlen


for wall, pos, zb, label, mod, hdr in SOCKETS:
    rib, wires, length = harness(wall, pos, zb, hdr)
    tag = tag_of(mod, label)
    for s_ in rib:
        add(f'ribbon__{tag}', s_)
    for s_ in wires:
        add(f'wire__{tag}', s_)
    HARNESS[label] = (rib, wires, length)

add('ribbon', panel_ribbon('J5', 'J2', 16))
add('ribbon', panel_ribbon('J4', 'J1', 10))


# ------------------------------------------------------------------ fit checks
def overlap(a_list, b_list):
    vol = 0.0
    for a_ in a_list:
        for b_ in b_list:
            if a_.BoundBox.intersect(b_.BoundBox):
                vol += a_.common(b_).Volume
    return vol


def near(a_, b_, margin=15.0):
    A, B = a_.BoundBox, b_.BoundBox
    return (A.XMin - margin < B.XMax and B.XMin - margin < A.XMax and A.YMin - margin < B.YMax and
            B.YMin - margin < A.YMax and A.ZMin - margin < B.ZMax and B.ZMin - margin < A.ZMax)


def min_gap(a_list, b_list):
    dist, worst = 99.0, None
    for a_ in a_list:
        for b_ in b_list:
            if near(a_, b_):
                d0 = a_.distToShape(b_)[0]
                if d0 < dist:
                    dist, worst = d0, (a_.BoundBox, b_.BoundBox)
    return dist, worst


panel_groups = [g for g in parts if g in ('panel_pcb', 'lcd_pcb', 'lcd_glass', 'lcd_active', 'lcd_pins', 'mx', 'mx_stem',
                                          'screw_panel',
                                          'standoffs', 'smd_panel') or g.startswith('keycap_')]
panel_all = [s for g in panel_groups for s in parts[g]] + IDC_PANEL
main_only = [s for g in ('main_pcb', 'smd', 'screw_main') for s in parts[g]] + IDC_MAIN + MAIN_SOCKETS
usb_all = USB_ASM + parts['standoff'] + parts['screw']
main_all = main_only + usb_all
sockets_all = [s for v in WALL_ASM.values() for s in v]
ribbons_h = [s for v in HARNESS.values() for s in v[0]]
wires_h = [s for v in HARNESS.values() for s in v[1]]
plugs = [s for s in IDC_MAIN if s in parts['idc_plug'] or s in parts.get('idc_plug__pull', [])]
report = {'box_outer_mm': [W, D, HR, HF], 'lid_slope_deg': round(math.degrees(TH), 2),
          'panel_slope_s0_mm': round(S0, 2), 'checks': {}}
ck = report['checks']
ck['panel_vs_main_overlap_mm3'] = round(overlap(panel_all, main_all), 4)
dist, worst = min_gap(panel_all, main_all)
ck['panel_to_main_min_gap_mm'] = round(dist, 2)
ck['panel_to_main_min_gap_where'] = [str(worst[0]), str(worst[1])] if worst else None
ck['usb_board_vs_main_parts_overlap_mm3'] = round(overlap(USB_ASM, main_only), 4)
ck['usb_board_to_main_parts_min_gap_mm'] = round(min_gap(USB_ASM, [s for s in main_only if s not in MAIN_SOCKETS])[0], 2)
ck['preci_dip_header_to_socket_gap_mm'] = round(USTK['standoff'] - USTK['main_socket_height'] - USTK['header_insulator'], 2)
ck['preci_dip_pin_engaged_mm'] = USTK['header_pin_engaged']
ck['sockets_vs_main_and_usb_overlap_mm3'] = round(overlap(sockets_all, main_all), 4)
dist_s, worst_s = min_gap(sockets_all, main_all)
ck['sockets_to_main_and_usb_min_gap_mm'] = round(dist_s, 2)
ck['sockets_to_main_min_gap_where'] = [str(worst_s[0]), str(worst_s[1])] if worst_s else None
ck['sockets_vs_panel_overlap_mm3'] = round(overlap(sockets_all, panel_all), 4)
ck['sockets_to_panel_min_gap_mm'] = round(min_gap(sockets_all, panel_all)[0], 2)
mods = list(WALL_ASM)
ck['socket_walls_vs_each_other_overlap_mm3'] = round(sum(overlap(WALL_ASM[a_], WALL_ASM[b_]) for i, a_ in enumerate(mods)
                                                           for b_ in mods[i + 1:]), 4)
ck['corner_sockets_min_gap_mm'] = round(min(min_gap(WALL_ASM[a_], WALL_ASM[b_])[0] for i, a_ in enumerate(mods)
                                            for b_ in mods[i + 1:]), 2)
inside = panel_all + main_all + sockets_all
ck['parts_vs_base_overlap_mm3'] = round(overlap(inside, [base]), 4)
ck['parts_vs_lid_overlap_mm3'] = round(overlap([s for s in inside if s not in parts['mx']], [lid]), 4)
ck['mx_vs_lid_overlap_mm3'] = round(overlap(parts['mx'], [lid]), 4)
# harnesses: nothing but their own plug top (touching) and their own lugs (soldered) may meet them
ck['harness_vs_base_lid_overlap_mm3'] = round(overlap(ribbons_h + wires_h, [base, lid]), 4)
ck['harness_ribbons_vs_parts_overlap_mm3'] = round(overlap(ribbons_h, [s for s in inside if s not in plugs]), 4)
ck['harness_ribbons_vs_each_other_overlap_mm3'] = round(sum(overlap(HARNESS[a_][0], HARNESS[b_][0])
                                                            for i, a_ in enumerate(HARNESS) for b_ in list(HARNESS)[i + 1:]), 4)
ck['harness_ribbons_to_parts_min_gap_mm'] = round(min_gap(ribbons_h, [s for s in inside if s not in plugs])[0], 2)
ck['harness_wires_vs_boards_panel_overlap_mm3'] = round(overlap(wires_h, main_all + panel_all), 4)
ck['panel_ribbons_vs_base_lid_overlap_mm3'] = round(overlap(parts['ribbon'], [base, lid]), 4)
ck['panel_ribbons_vs_panel_overlap_mm3_info'] = {k: round(overlap([r], panel_all), 3) for k, r in
                                                 [('J5-J2', parts['ribbon'][0]), ('J4-J1', parts['ribbon'][1])]}
lengths = {k: round(v[2], 1) for k, v in HARNESS.items()}
ck['harness_length_mm'] = lengths
ck['harness_cut_length_mm'] = int(math.ceil((max(lengths.values()) + 25.0) / 10.0) * 10)   # + slack to plug in
pl, pw = HN['plug_mm'][0], HN['plug_mm'][1]
ck['idc_plug_diagonal_vs_wall_hole_mm'] = [round(math.hypot(pl, pw), 2), E['din_hole_mm']]
ck['lcd_glass_to_lid_mm'] = round(min(lid.distToShape(s)[0] for s in parts['lcd_glass']), 2)
ck['lcd_screws_to_lid_mm'] = round(min(lid.distToShape(s)[0] for s in parts['standoffs'] if near(lid, s, 5.0)), 2)
ck['lcd_pins_and_nuts_to_main_mm'] = round(min_gap(parts['lcd_pins'] + parts['standoffs'], main_all)[0], 2)
ck['keycap_above_lid_mm'] = round(ST['keycap_top'] - ST['lid_top'], 2)
# P6: the keycaps pressed to the bottom (4 mm travel) stay clear of the wells, the switches clip into the plate
caps = [s for g in parts if g.startswith('keycap_') for s in parts[g]]
pressed = []
for s in caps:
    s2 = s.copy()
    s2.translate(N * -4.0)
    pressed.append(s2)
ck['keycaps_pressed_vs_lid_overlap_mm3'] = round(overlap(pressed, [lid]), 4)
ck['keycaps_pressed_to_lid_min_mm'] = round(min_gap(pressed, [lid])[0], 2)
ck['keycaps_to_well_side_mm'] = round((E['key_hole_mm'] - ST['keycap_size']) / 2, 2)
ck['switch_plate'] = {'hole_mm': SP['hole_mm'], 'thickness_mm': SP['thickness_mm'], 'top_above_panel_mm': PLATE_TOP}
ck['lid_lip_vs_parts_overlap_mm3'] = round(overlap([lip], inside), 4)
# P7: screws from below, inserts in the lid bosses; the lid and the base only touch at the seam
ck['base_vs_lid_overlap_mm3'] = round(overlap([base], [lid]), 4)
ck['lid_screws_vs_parts_overlap_mm3'] = round(overlap(parts['lid_screw'], inside + ribbons_h + wires_h), 4)
ck['lid_screws_vs_lid_overlap_mm3'] = round(overlap(parts['lid_screw'], [lid]), 4)
ck['lid_screws_vs_base_overlap_mm3'] = round(overlap(parts['lid_screw'], [base]), 4)
ck['lid_bosses_to_parts_min_mm'] = round(min_gap(LID_BOSSES, inside + ribbons_h + wires_h)[0], 2)
ck['lid_screws'] = [{k_: v_ for k_, v_ in sc_.items() if k_ not in ('z_cb', 'L')} for sc_ in LID_SCREWS]
ck['logo_bbox_panel_mm'] = [round(LOGO_BOX.XMin, 2), round(-LOGO_BOX.YMax, 2), round(LOGO_BOX.XMax, 2),
                            round(-LOGO_BOX.YMin, 2)]
ck['lid_lip_to_parts_min_mm'] = round(min_gap([lip], sockets_all + ribbons_h + wires_h)[0], 2)
ck['lid_print_volume_mm3'] = round(sum(s.Volume for s in LID_PRINT), 1)
ck['base_print_volume_mm3'] = round(sum(s.Volume for s in BASE_PRINT), 1)
ck['lid_print_inside_lid'] = all(s.isValid() and s.Volume > 0.5 for s in LID_PRINT)
ck['print_glyphs'] = GLYPHS
ck['solids'] = {'base': len(base.Solids), 'lid': len(lid.Solids), 'base_valid': base.isValid(), 'lid_valid': lid.isValid()}
ck['din_body_to_wall_hole_mm'] = round(HOLE_R - BODY_R, 2)
ck['sockets_to_lid_min_mm'] = round(min(lid.distToShape(s)[0] for s in sockets_all if near(lid, s, 5.0)), 2)
ck['harness_to_lid_min_mm'] = round(min(lid.distToShape(s)[0] for s in ribbons_h + wires_h if near(lid, s, 5.0)), 2)
ck['usb_board_top_to_lid_mm'] = round(min(lid.distToShape(s)[0] for s in USB_ASM), 2)
ck['usb_screw_under_main_to_floor_mm'] = round(MZ0 - 2.2 - TB, 2)
ck['print_fit'] = {'base_xy_mm': [round(base.BoundBox.XLength, 1), round(base.BoundBox.YLength, 1)],
                   'lid_xy_mm': [round(lid.BoundBox.XLength, 1), round(lid.BoundBox.YLength, 1)],
                   'p2s_bed_mm': 256, 'user_limit_mm': 240}
fails = [k for k, v in ck.items() if k.endswith('overlap_mm3') and v > 0.01]
if dist <= 1.0:
    fails.append('panel_to_main gap')
if ck['idc_plug_diagonal_vs_wall_hole_mm'][0] >= E['din_hole_mm'] - 0.5:
    fails.append('IDC plug through the wall hole')
if max(ck['print_fit']['base_xy_mm'] + ck['print_fit']['lid_xy_mm']) >= 240:
    fails.append('print size')
if ck['solids']['base'] != 1 or ck['solids']['lid'] != 1 or not (ck['solids']['base_valid'] and ck['solids']['lid_valid']):
    fails.append('base / lid not one valid solid')
if not ck['lid_print_inside_lid']:
    fails.append('lid labels')
report['result'] = 'PASS' if not fails else 'CHECK: ' + ', '.join(fails)
(OUT / 'report.json').write_text(json.dumps(report, indent=1) + '\n')
print(json.dumps(report, indent=1))

# ------------------------------------------------------------------ exports
groups = dict(parts)
groups['base'] = [base]
groups['lid'] = [lid]
groups['lid_print'] = LID_PRINT
groups['base_print'] = BASE_PRINT
for g, shapes in groups.items():
    c = Part.makeCompound(shapes)
    mesh = MeshPart.meshFromShape(Shape=c, LinearDeflection=0.05, AngularDeflection=0.25, Relative=False)
    mesh.write(str(OUT / f'{g}.stl'))
# P7: section through the rear OUT 4 axis: its socket, harness and header, the SOURCE key and the LCD module
xs = WALLS['rear']['pos'][3]
half = box(xs, -10, -10, W + 10, D + 10, HR + 40)
sec = OUT / 'section'
sec.mkdir(exist_ok=True)
for f in sec.glob('*.stl'):
    f.unlink()
for g, shapes in groups.items():
    cut = [s.cut(half) for s in shapes if s.BoundBox.XMin < xs]
    cut = [s for s in cut if s.Volume > 1e-6]
    if cut:
        mesh = MeshPart.meshFromShape(Shape=Part.makeCompound(cut), LinearDeflection=0.05, AngularDeflection=0.3, Relative=False)
        mesh.write(str(sec / f'{g}.stl'))

# scene for the renderers (P6: every label is geometry now; the LCD and the keycaps are placed by the renderer)
up_slope = V(0, math.cos(TH), math.sin(TH))


def bx(x, y, z):
    return list(P_PL.multVec(V(x, -y, z)))


scene = {'box': [W, D, HR, HF], 'slope_deg': math.degrees(TH), 'labels': [], 'section_x': xs,
         'lid_normal': list(N), 'lid_up': list(up_slope),
         'panel_centre': list(P_PL.multVec(V((px0 + px1) / 2, -(py0 + py1) / 2, 0))),
         'usb_centre': list(ub((ux0 + ux1) / 2, (uy0 + uy1) / 2)),
         'lcd_active': [bx(ax0, ay0, ST['lcd_glass_top'] + 0.02), bx(ax1, ay0, ST['lcd_glass_top'] + 0.02),
                        bx(ax1, ay1, ST['lcd_glass_top'] + 0.02), bx(ax0, ay1, ST['lcd_glass_top'] + 0.02)],
         'keys': [{'ref': k['ref'], 'legend': k['legend'], 'cap': k.get('cap', 'dark'),
                   'bottom_centre': bx(*k['centre_XY'], ST['keycap_bottom']),
                   'size_bottom': ST['keycap_size'], 'size_top': 14.5, 'height': ST['keycap_top'] - ST['keycap_bottom']}
                  for k in GEO['keys']['list']],
         'walls': {w: {'z': WALLS[w]['z'], 'pos': WALLS[w]['pos'], 'edge': WALLS[w].get('edge', w)} for w in WALLS
                   if w != 'note'},
         'pull': {'socket': PULL, 'out_dir': list(wall_dir(next(s[0] for s in SOCKETS if s[3] == PULL), 0, -1))}}
(OUT / 'scene.json').write_text(json.dumps(scene, indent=1) + '\n')

# CAD (base, lid and their print parts)
doc = App.newDocument('clock_center_enclosure')
cad = (('base', base), ('lid', lid), ('lid_print', Part.makeCompound(LID_PRINT)), ('base_print', Part.makeCompound(BASE_PRINT)))
for name, shp in cad:
    o = doc.addObject('Part::Feature', name)
    o.Shape = shp
doc.recompute()
(CAD / 'clock-center-enclosure.FCStd').unlink(missing_ok=True)  # no .FCBak backups
doc.saveAs(str(CAD / 'clock-center-enclosure.FCStd'))
Part.export([doc.getObject(n) for n, _ in cad], str(CAD / 'clock-center-enclosure.step'))

# print set (P6): lid top face down, base floor down, both centred on the 256 mm P2S bed
PRINT = DEV / 'enclosure/print'
PRINT.mkdir(parents=True, exist_ok=True)
for f in PRINT.glob('*.3mf'):
    f.unlink()
for f in PRINT.glob('*.stl'):
    f.unlink()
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


def print_mesh(shape):
    mesh = MeshPart.meshFromShape(Shape=shape, LinearDeflection=0.02, AngularDeflection=0.2, Relative=False)
    assert mesh.isSolid() and not mesh.hasNonManifolds(), ('print mesh not a closed manifold', len(shape.Solids))
    return mesh



def export_two_color(parts_, name):
    """One 3MF, one object made of one part per colour in the same print frame (as mechanical/knobs): the
    Metadata/model_settings.config (Bambu Studio / OrcaSlicer) gives part N filament N."""
    import zipfile
    model = ['<?xml version="1.0" encoding="UTF-8"?>',
             '<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">',
             ' <metadata name="Application">big-modular devices/clock-center/tools/build_enclosure.py</metadata>',
             ' <resources>']
    config = ['<?xml version="1.0" encoding="UTF-8"?>', '<config>', f'  <object id="{len(parts_) + 1}">',
              f'    <metadata key="name" value="{name}"/>', '    <metadata key="extruder" value="1"/>']
    facets = {}
    for i, (label, shape) in enumerate(parts_, 1):
        points, tris = print_mesh(shape).Topology
        model += [f'  <object id="{i}" name="{label}" type="model">', '   <mesh>', '    <vertices>']
        model += [f'     <vertex x="{q.x:.5f}" y="{q.y:.5f}" z="{q.z:.5f}"/>' for q in points]
        model += ['    </vertices>', '    <triangles>']
        model += [f'     <triangle v1="{a}" v2="{b}" v3="{c}"/>' for a, b, c in tris]
        model += ['    </triangles>', '   </mesh>', '  </object>']
        config += [f'    <part id="{i}" subtype="normal_part">', f'      <metadata key="name" value="{label}"/>',
                   f'      <metadata key="extruder" value="{i}"/>', '    </part>']
        facets[label] = len(tris)
    model += [f'  <object id="{len(parts_) + 1}" name="{name}" type="model">', '   <components>']
    model += [f'    <component objectid="{i}"/>' for i in range(1, len(parts_) + 1)]
    model += ['   </components>', '  </object>', ' </resources>', ' <build>',
              f'  <item objectid="{len(parts_) + 1}"/>', ' </build>', '</model>']
    config += ['  </object>', '</config>']
    with zipfile.ZipFile(PRINT / f'{name}.3mf', 'w') as archive:
        for path, text in (('[Content_Types].xml', TMF_TYPES), ('_rels/.rels', TMF_RELS),
                           ('3D/3dmodel.model', '\n'.join(model) + '\n'),
                           ('Metadata/model_settings.config', '\n'.join(config) + '\n')):
            info = zipfile.ZipInfo(path, (2026, 1, 1, 0, 0, 0))     # fixed date: a rebuild writes the same bytes
            info.compress_type = zipfile.ZIP_DEFLATED
            archive.writestr(info, text)
    return facets


def to_bed(shapes, flip_lid):
    out = [s.copy() for s in shapes]
    if flip_lid:                               # top face (normal N) down: rotate 180 deg - slope about X
        for s in out:
            s.rotate(V(0, 0, 0), V(1, 0, 0), 180.0 - math.degrees(TH))
    bb = out[0].optimalBoundingBox()           # tight box (BoundBox is loose around the fillets)
    for s in out:
        s.translate(V(128 - bb.Center.x, 128 - bb.Center.y, -bb.ZMin))
    return out


lid_p = to_bed([lid, Part.makeCompound(LID_PRINT)], True)
base_p = to_bed([base, Part.makeCompound(BASE_PRINT)], False)
flat = [f for f in lid_p[0].Faces if f.Surface.TypeId == 'Part::GeomPlane' and abs(abs(f.normalAt(0, 0).z) - 1) < 1e-6]
big = max(flat, key=lambda f: f.Area)
assert big.Area > 20000 and big.BoundBox.ZLength < 1e-3 and abs(big.BoundBox.ZMin) < 1e-3, \
    ('lid top face not flat on the bed', big.Area, big.BoundBox)
ib = lid_p[1].optimalBoundingBox()
assert abs(ib.ZMin) < 1e-3 and ib.ZMax <= PR['inlay_depth_mm'] + 1e-3, ib
prints = {'lid-2color.3mf': export_two_color([('lid', lid_p[0]), ('labels', lid_p[1])], 'lid-2color'),
          'base-2color.3mf': export_two_color([('base', base_p[0]), ('numbers', base_p[1])], 'base-2color')}
for name, shp in (('lid.stl', lid_p[0]), ('base.stl', base_p[0])):
    print_mesh(shp).write(str(PRINT / name))
report['print_set'] = {'files': sorted(p_.name for p_ in PRINT.iterdir() if p_.suffix in ('.3mf', '.stl')),
                       'facets': prints,
                       'lid_bbox_mm': [round(v, 1) for v in (lid_p[0].optimalBoundingBox().XLength,
                                                              lid_p[0].optimalBoundingBox().YLength,
                                                              lid_p[0].optimalBoundingBox().ZLength)],
                       'base_bbox_mm': [round(v, 1) for v in (base_p[0].optimalBoundingBox().XLength,
                                                               base_p[0].optimalBoundingBox().YLength,
                                                               base_p[0].optimalBoundingBox().ZLength)],
                       'lid_inlay_layers_mm': [0.0, PR['inlay_depth_mm']]}
(OUT / 'report.json').write_text(json.dumps(report, indent=1) + '\n')
print('ENCLOSURE_BUILD_DONE', report['result'])
