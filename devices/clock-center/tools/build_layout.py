"""Generate the Clock Center P7 boards from docs/geometry.json and the native schematic netlists.

Run from devices/clock-center with KiCad's Python (pcbnew 10), after tools/build_schematic.py:
  python3 -B tools/build_layout.py

Writes hardware/clock-center.kicad_pcb (main board, 4 copper layers), hardware/clock-center-panel.kicad_pcb (panel
board) and hardware/clock-center-usb.kicad_pcb (USB board), both 2 layers: outline, the hand-soldered THT parts,
connectors and mounting holes placed from the geometry contract; references, values, fields, symbol links and pad nets
from the netlist that kicad-cli exports from each schematic (what "Update PCB from Schematic" would do). No routing.

P4 (user 2026-11-29: "for DIN sockets we don't need PCB", one 6-pin (2x3) IDC per socket): the 17 panel-mount HOOYA
DIN-512H sockets are wired on 6-way ribbon harnesses, so the S2 wall and IN boards are gone. The main board keeps its
P3 outline and carries the 17 shrouded 2x3 headers (J10 IN, J11..J26 OUT 1..16) along the edge that faces each
socket's wall, long axis along the wall (main_tht); the USB board still stacks over the main rear edge on two Preci-Dip
1x5 links and two M3 x 8 standoffs (usb_pcb), its link headers asserted over the main-board sockets pin for pin.
Main-board SMD parts are parked on F in a grid below the board, so the ratsnest shows all nets; the Dwgs.User
rectangles mark where each SMD group is planned. Parts move group by group with the manual routing (root AGENTS.md);
once that starts the native PCB owns placement and this script refuses to overwrite a board with tracks.

The panel board also gets four board-only NPTH holes for the LCD module's M2 spacers (module dependent, not in the
schematic). P5 (2026-11-29): the panel LCD area is drawn for the user's 1.54" 240 x 240 ST7789 module (lcd), and the
footprints of DNP symbols (hand-soldered with the user's own parts) get the DNP and exclude-from-position-files
attributes, as Update PCB from Schematic would. P6 (2026-11-29): the three panel LEDs move to a row above the LCD
(the key legends are printed on the lid above / below the keys); S4 swaps the main-board RESET / BOOT footprint.
P7 (2026-11-29, user: no LEDs, the LCD above the keys, left-aligned, the logo to its right, TAP right-most): S5 drops the
panel LEDs (and main R48..R50); the panel board is 162 x 69 mm with one row of six keys, the LCD module above the first
key and the two IDC headers on B under the logo area, straight over main J5 / J4 (main board placement unchanged).

3D models are vendored into hardware/_kicad_models/<sha256>/<name> and bound via ${KIPRJMOD}.
"""
import hashlib
import json
import os
import shutil
import subprocess
import tempfile
import uuid
import xml.etree.ElementTree as ET
from pathlib import Path

import pcbnew

MODULE = Path(__file__).resolve().parents[1]
HW = MODULE / 'hardware'
GEO = json.loads((MODULE / 'docs/geometry.json').read_text())
LIBNAME = 'CLOCK'
LIB = HW / f'{LIBNAME}.pretty'
STOCK = Path('/usr/share/kicad/footprints')
IO = pcbnew.PCB_IO_MGR.FindPlugin(pcbnew.PCB_IO_MGR.KICAD_SEXP)
MODEL_VARS = {'KICAD10_3DMODEL_DIR': '/usr/share/kicad/3dmodels', 'KIPRJMOD': str(HW)}


class Frame:
    def __init__(self, origin):
        self.ox, self.oy = origin

    def pt(self, x, y):
        return pcbnew.VECTOR2I(pcbnew.FromMM(self.ox + x), pcbnew.FromMM(self.oy + y))

    def mm(self, v):
        return pcbnew.ToMM(v.x) - self.ox, pcbnew.ToMM(v.y) - self.oy


def new_board(path, title, comments, rev='P8'):
    board = pcbnew.NewBoard(str(path))
    tb = board.GetTitleBlock()
    tb.SetTitle(title)
    tb.SetRevision(rev)
    tb.SetCompany('Big Modular')
    for i, t in enumerate(comments):
        tb.SetComment(i, t)
    ds = board.GetDesignSettings()
    ds.m_FillVias = False  # no vias in SMD pads (root AGENTS.md): plain tented vias
    ds.m_CapVias = False
    return board


def rect(board, f, layer, x0, y0, x1, y1, width=0.05):
    s = pcbnew.PCB_SHAPE(board, pcbnew.SHAPE_T_RECT)
    s.SetLayer(layer)
    s.SetWidth(pcbnew.FromMM(width))
    s.SetStart(f.pt(x0, y0))
    s.SetEnd(f.pt(x1, y1))
    board.Add(s)
    s.thisown = 0


def text(board, f, layer, s, x, y, size, mirrored=False, angle=0):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(s)
    t.SetTextAngleDegrees(angle)
    t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(pcbnew.FromMM(size), pcbnew.FromMM(size)))
    t.SetTextThickness(pcbnew.FromMM(max(0.12, size * 0.15)))
    t.SetMirrored(mirrored)
    t.SetPosition(f.pt(x, y))
    board.Add(t)
    t.thisown = 0


def schematic_netlist(sch):
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / 'n.xml'
        subprocess.run(['kicad-cli', 'sch', 'export', 'netlist', '--format', 'kicadxml', '-o', str(out), str(sch)],
                       check=True, stdout=subprocess.DEVNULL)
        root = ET.parse(out).getroot()
    comps = {}
    for c in root.find('components'):
        fields = {fl.get('name'): fl.text or '' for fl in c.find('fields') if fl.get('name') != 'Footprint'}
        props = {pr.get('name') for pr in c.findall('property')}
        comps[c.get('ref')] = {'value': c.findtext('value'), 'footprint': c.findtext('footprint'),
                               'uuid': c.findtext('tstamps').split()[0], 'fields': fields,
                               'dnp': 'dnp' in props, 'no_bom': 'exclude_from_bom' in props}
    nets = {n.get('name'): [(d.get('ref'), d.get('pin')) for d in n.findall('node')] for n in root.find('nets')}
    return comps, nets


def vendor_model(token):
    path = token
    for var, val in MODEL_VARS.items():
        path = path.replace('${%s}' % var, os.environ.get(var, val))
    src = Path(path)
    if not src.is_file():
        return None
    digest = hashlib.sha256(src.read_bytes()).hexdigest()
    dest = HW / '_kicad_models' / digest / src.name
    if not dest.is_file():
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dest)
    return '${KIPRJMOD}/_kicad_models/%s/%s' % (digest, src.name)


def save_canonical(path, board):
    pcbnew.SaveBoard(str(path), board)
    pcbnew.SaveBoard(str(path), pcbnew.LoadBoard(str(path)))


def pads_centre(fp):
    boxes = [p.GetBoundingBox() for p in fp.Pads() if p.GetNumber()]
    return pcbnew.VECTOR2I((min(b.GetLeft() for b in boxes) + max(b.GetRight() for b in boxes)) // 2,
                           (min(b.GetTop() for b in boxes) + max(b.GetBottom() for b in boxes)) // 2)


def place(board, f, project, ref, comp, x, y, rot=0, back=False, anchor='origin'):
    lib, name = comp['footprint'].split(':')
    assert lib == LIBNAME, (ref, comp['footprint'])
    fp = IO.FootprintLoad(str(LIB), name)
    fp.SetFPID(pcbnew.LIB_ID(LIBNAME, name))
    fp.SetReference(ref)
    fp.SetValue(comp['value'])
    fp.SetPath(pcbnew.KIID_PATH('/' + comp['uuid']))
    fp.SetSheetname('/')
    fp.SetSheetfile(f'{project}.kicad_sch')
    for key, val in comp['fields'].items():
        fp.SetField(key, val)
        fp.GetField(key).SetVisible(False)
    for i, pad in enumerate(fp.Pads()):
        pad.SetUuid(pcbnew.KIID(str(uuid.uuid5(uuid.NAMESPACE_URL,
                                               f'big-modular/{project}/pcb/pad/{ref}/{pad.GetNumber()}/{i}'))))
    if comp.get('dnp'):     # S3.1: hand-soldered by the user = DNP, out of the position files (as the schematic)
        fp.SetDNP(True)
        fp.SetExcludedFromPosFiles(True)
    if comp.get('no_bom'):
        fp.SetExcludedFromBOM(True)
    board.Add(fp)
    fp.thisown = 0
    fp.SetPosition(f.pt(x, y))
    fp.SetOrientationDegrees(rot)
    if back:
        fp.Flip(fp.GetPosition(), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)
    if anchor == 'centre':
        c, t = pads_centre(fp), f.pt(x, y)
        fp.Move(pcbnew.VECTOR2I(t.x - c.x, t.y - c.y))
    fp.Reference().SetLayer(pcbnew.B_Fab if back else pcbnew.F_Fab)
    fp.Value().SetLayer(pcbnew.B_Fab if back else pcbnew.F_Fab)
    models = fp.Models()
    for i in range(len(models)):
        m = models[i]
        tok = vendor_model(m.m_Filename)
        if tok:
            m.m_Filename = tok
            models[i] = m
    return fp


def npth(board, f, mech_id, x, y, d):
    fp = pcbnew.FOOTPRINT(board)
    fp.SetReference(mech_id)
    fp.SetValue('MECHANICAL_NPTH')
    fp.Reference().SetVisible(False)
    fp.Value().SetVisible(False)
    fp.SetAttributes(pcbnew.FP_EXCLUDE_FROM_POS_FILES | pcbnew.FP_EXCLUDE_FROM_BOM | pcbnew.FP_BOARD_ONLY)
    pad = pcbnew.PAD(fp)
    pad.SetAttribute(pcbnew.PAD_ATTRIB_NPTH)
    pad.SetShape(pcbnew.PADSTACK.ALL_LAYERS, pcbnew.PAD_SHAPE_CIRCLE)
    size = pcbnew.VECTOR2I(pcbnew.FromMM(d), pcbnew.FromMM(d))
    pad.SetSize(pcbnew.PADSTACK.ALL_LAYERS, size)
    pad.SetDrillSize(size)
    pad.SetLayerSet(pad.UnplatedHoleMask())
    fp.Add(pad)
    pad.thisown = 0
    yard = pcbnew.PCB_SHAPE(fp, pcbnew.SHAPE_T_CIRCLE)
    yard.SetLayer(pcbnew.F_CrtYd)
    yard.SetWidth(pcbnew.FromMM(0.05))
    yard.SetCenter(pcbnew.VECTOR2I(0, 0))
    yard.SetEnd(pcbnew.VECTOR2I(pcbnew.FromMM(d / 2 + 0.25), 0))
    fp.Add(yard)
    yard.thisown = 0
    board.Add(fp)
    fp.thisown = 0
    fp.SetPosition(f.pt(x, y))


def assign_nets(board, comps, nets):
    fps = {fp.GetReference(): fp for fp in board.GetFootprints() if fp.GetValue() != 'MECHANICAL_NPTH'}
    assert set(fps) == set(comps), f'board / schematic refs differ: {sorted(set(fps) ^ set(comps))}'
    for name, members in nets.items():
        if name.startswith('unconnected-('):  # KiCad escapes the '/' of a pin name (GPIO41/ADC1) in the net name
            name = name.replace('/', '{slash}')
        net = pcbnew.NETINFO_ITEM(board, name)
        board.Add(net)
        net.thisown = 0
        for ref, pin in members:
            pads = [p for p in fps[ref].Pads() if p.GetNumber() == pin]
            assert pads, f'{ref} has no pad {pin}'
            for p in pads:
                p.SetNet(net)
    # Pads without a symbol pin: only the USB-C SBU pads (the 14-pin USB 2.0 symbol has no SBU pins; USB board).
    bare = {(fp.GetReference(), p.GetNumber()) for fp in fps.values() for p in fp.Pads()
            if p.GetNumber() and not p.GetNetname()}
    assert all(r in ('J1', 'J2') and n in ('A8', 'B8') for r, n in bare), f'pads without a net: {sorted(bare)}'
    return fps


def edge_report(fps, f, outline, refs):
    """Copper-to-edge and courtyard-to-edge distances (mm) of the given refs."""
    x0, y0, x1, y1 = outline
    rows = []
    for ref in refs:
        fp = fps[ref]
        cu = min(min(f.mm(pcbnew.VECTOR2I(b.GetLeft(), b.GetTop()))[0] - x0,
                     f.mm(pcbnew.VECTOR2I(b.GetLeft(), b.GetTop()))[1] - y0,
                     x1 - f.mm(pcbnew.VECTOR2I(b.GetRight(), b.GetBottom()))[0],
                     y1 - f.mm(pcbnew.VECTOR2I(b.GetRight(), b.GetBottom()))[1])
                 for b in (p.GetBoundingBox() for p in fp.Pads() if p.GetAttribute() != pcbnew.PAD_ATTRIB_NPTH))\
            if any(p.GetAttribute() != pcbnew.PAD_ATTRIB_NPTH for p in fp.Pads()) else 99.0
        cy = fp.GetCourtyard(pcbnew.B_CrtYd if fp.IsFlipped() else pcbnew.F_CrtYd).BBox()
        (cx0, cy0), (cx1, cy1) = f.mm(pcbnew.VECTOR2I(cy.GetLeft(), cy.GetTop())), f.mm(pcbnew.VECTOR2I(cy.GetRight(), cy.GetBottom()))
        rows.append((ref, round(cu, 3), round(min(cx0 - x0, cy0 - y0, x1 - cx1, y1 - cy1), 3)))
    return rows


def refuse_routed(path, what):
    if path.exists() and list(pcbnew.LoadBoard(str(path)).GetTracks()):
        raise RuntimeError(f'Refusing to overwrite a routed {what}; edit it in KiCad.')


def build_main():
    path = HW / 'clock-center.kicad_pcb'
    refuse_routed(path, 'main board')
    comps, nets = schematic_netlist(HW / 'clock-center.kicad_sch')
    m = GEO['main_pcb']
    f = Frame(m['kicad_origin_mm'])
    board = new_board(path, 'Big Modular - Clock Center main board', [
        'S6 schematic / P8, 2 layers: THT placed from docs/geometry.json, SMD parked (start of the manual routing) - not released',
        'Inset from the left / front / right walls; J10 IN + J11..J26 OUT 1..16: 2x3 IDC, one 6-way harness per DIN-512H',
        'Geometry contract: docs/geometry.json; nets: hardware/clock-center.kicad_sch; Dwgs.User = planned SMD groups',
    ])
    board.SetCopperLayerCount(m['copper_layers'])
    x0, y0, x1, y1 = m['outline_mm']
    rect(board, f, pcbnew.Edge_Cuts, x0, y0, x1, y1)
    labels = {'J4': 'LCD', 'J5': 'PANEL', 'J3': 'DEBUG'}
    for p in GEO['main_tht']:
        place(board, f, 'clock-center', p['ref'], comps[p['ref']], *p['XY'], p['rot'], anchor='centre')
        label = p.get('label', labels.get(p['ref']))
        if label and p['rot'] == 270:   # front row (P8): the port resistors sit on the inner side, label past the end
            text(board, f, pcbnew.F_SilkS, label, p['XY'][0] - 9.6, p['XY'][1], 1.0, angle=90)
        elif label:                     # beside the shroud (rows) / past its end (upright columns)
            dy = -6.0 if p['rot'] == 90 else (9.7 if '2x03' in p['footprint'] else 12.5)
            text(board, f, pcbnew.F_SilkS, label, p['XY'][0], p['XY'][1] + dy, 1.2 if len(label) < 6 else 1.0)
    for wall, w_ in GEO['walls'].items():   # every socket has its header on the board
        if wall != 'note':
            assert all(any(t['ref'] == h for t in GEO['main_tht']) for h in w_['headers']), wall
    for h in GEO['main_holes']:
        place(board, f, 'clock-center', h['ref'], comps[h['ref']], *h['XY'])
    u = GEO['usb_pcb']
    ux, uy = u['over_main_XY_mm']
    rect(board, f, pcbnew.Dwgs_User, ux + u['outline_mm'][0], uy + u['outline_mm'][1], ux + u['outline_mm'][2],
         uy + u['outline_mm'][3], 0.15)
    text(board, f, pcbnew.Dwgs_User, 'USB BOARD (8 mm above, M3 x 8 standoffs on H7 / H8)', ux + 20.0, uy + 28.0, 1.0)
    for g in GEO['smd_groups']:
        gx0, gy0, gx1, gy1 = g['rect']
        rect(board, f, pcbnew.Dwgs_User, gx0, gy0, gx1, gy1, 0.15)
        text(board, f, pcbnew.Dwgs_User, g['name'], (gx0 + gx1) / 2, (gy0 + gy1) / 2, 0.8,
             angle=90 if gy1 - gy0 > 3 * (gx1 - gx0) else 0)
    placed = {fp.GetReference() for fp in board.GetFootprints()}
    park = GEO['smd_parking']
    (px, py), (dx, dy), ncol = park['origin_XY'], park['pitch_XY'], park['columns']
    key = lambda r: (''.join(ch for ch in r if ch.isalpha()), int(''.join(ch for ch in r if ch.isdigit())))  # noqa: E731
    for i, ref in enumerate(sorted(set(comps) - placed, key=key)):
        place(board, f, 'clock-center', ref, comps[ref], px + (i % ncol) * dx, py + (i // ncol) * dy)
    text(board, f, pcbnew.Dwgs_User, 'SMD PARKING (P7): placed group by group with the manual routing', 79.0, py - 8.0, 1.5)
    fps = assign_nets(board, comps, nets)
    save_canonical(path, board)
    return path, edge_report(fps, f, m['outline_mm'], [p['ref'] for p in GEO['main_tht']] +
                             [h['ref'] for h in GEO['main_holes']]), fps


def build_usb(main_fps):
    path = HW / 'clock-center-usb.kicad_pcb'
    refuse_routed(path, 'USB board')
    comps, nets = schematic_netlist(HW / 'clock-center-usb.kicad_sch')
    u = GEO['usb_pcb']
    f = Frame(u['kicad_origin_mm'])
    board = new_board(path, 'Big Modular - Clock Center USB board', [
        'S4 schematic / P7 (= P4 placement; J3 / J4 Preci-Dip DNP): rough placement, SMD parked, UNROUTED - not released',
        'Rear edge = main rear edge: USB-C PC (J2) + POWER (J1). J3 / J4 Preci-Dip pins on B into main J6 / J7',
        'Two M3 x 8 hex standoffs (H1 / H2 over main H7 / H8). Geometry contract: docs/geometry.json usb_pcb',
    ])
    board.SetCopperLayerCount(u['copper_layers'])
    x0, y0, x1, y1 = u['outline_mm']
    rect(board, f, pcbnew.Edge_Cuts, x0, y0, x1, y1)
    for p in u['parts']:
        if p['kind'] == 'usb':
            place(board, f, 'clock-center-usb', p['ref'], comps[p['ref']], *p['XY'], p['rot'])
            text(board, f, pcbnew.F_SilkS, p['label'], p['XY'][0], 11.0, 1.2)
        else:
            place(board, f, 'clock-center-usb', p['ref'], comps[p['ref']], *p['XY'], p['rot'], back=True,
                  anchor='centre')
    for h in u['holes']:
        place(board, f, 'clock-center-usb', h['ref'], comps[h['ref']], *h['XY'])
    rect(board, f, pcbnew.Dwgs_User, 6.0, 9.0, 34.0, 22.0, 0.15)
    text(board, f, pcbnew.Dwgs_User, 'SMD: R1-R4, F1, D1, C1-C3, U1', 20.0, 15.5, 1.0)
    placed = {fp.GetReference() for fp in board.GetFootprints()}
    for i, ref in enumerate(sorted(set(comps) - placed)):
        place(board, f, 'clock-center-usb', ref, comps[ref], 4.0 + (i % 6) * 7.0, 40.0 + (i // 6) * 7.0)
    fps = assign_nets(board, comps, nets)
    # the link headers sit over the main-board sockets pin for pin, the standoff holes over H7 / H8
    ox, oy = u['over_main_XY_mm']
    fm = Frame(GEO['main_pcb']['kicad_origin_mm'])
    for p in u['parts']:
        if p['kind'] != 'header':
            continue
        for pad in fps[p['ref']].Pads():
            ux_, uy_ = f.mm(pad.GetPosition())
            mpad = next(q for q in main_fps[p['main_ref']].Pads() if q.GetNumber() == pad.GetNumber())
            mx, my = fm.mm(mpad.GetPosition())
            assert abs(ux_ + ox - mx) < 1e-3 and abs(uy_ + oy - my) < 1e-3, (p['ref'], pad.GetNumber(), (ux_, uy_), (mx, my))
            assert pad.GetNetname().split('/')[-1] == mpad.GetNetname().split('/')[-1], \
                (p['ref'], pad.GetNumber(), pad.GetNetname(), mpad.GetNetname())
    for h in u['holes']:
        hx, hy = f.mm(fps[h['ref']].GetPosition())
        mx, my = fm.mm(main_fps[h['main_ref']].GetPosition())
        assert abs(hx + ox - mx) < 1e-3 and abs(hy + oy - my) < 1e-3, h
    text(board, f, pcbnew.B_SilkS, 'CLOCK CENTER USB S4 / P7', 20.0, 18.0, 1.0, mirrored=True)
    save_canonical(path, board)
    return path, edge_report(fps, f, u['outline_mm'], [p['ref'] for p in u['parts']] + [h['ref'] for h in u['holes']])


def build_panel():
    path = HW / 'clock-center-panel.kicad_pcb'
    refuse_routed(path, 'panel board')
    comps, nets = schematic_netlist(HW / 'clock-center-panel.kicad_sch')
    m = GEO['panel_pcb']
    f = Frame(m['kicad_origin_mm'])
    board = new_board(path, 'Big Modular - Clock Center panel board', [
        'S5 schematic / P7: one key row, LCD above the first key (no LEDs), UNROUTED - not released. Bare PCB, nothing assembled',
        'F faces the lid: 1.54" LCD module, 6 x Cherry MX2A keys; B: the two IDC headers. All hand-soldered (DNP)',
        'Geometry contract: docs/geometry.json (LCD from the seller drawing; thickness assumed, open item O3)',
    ], rev='P8')
    board.SetCopperLayerCount(m['copper_layers'])
    x0, y0, x1, y1 = m['outline_mm']
    rect(board, f, pcbnew.Edge_Cuts, x0, y0, x1, y1)
    lcd = GEO['lcd']
    (hx1, hy1), (sx, sy) = lcd['header_pin1_XY_mm'], lcd['header_step_XY_mm']
    j3 = place(board, f, 'clock-center-panel', 'J3', comps['J3'], hx1, hy1, 90 if sx > 0 else 0)
    for pad in j3.Pads():   # P5: the header row of the user's module, pin 1 (GND) at its left end
        n = int(pad.GetNumber()) - 1
        got = f.mm(pad.GetPosition())
        assert abs(got[0] - (hx1 + n * sx)) < 1e-3 and abs(got[1] - (hy1 + n * sy)) < 1e-3, ('J3', n + 1, got)
    for name, layer in (('pcb_mm', pcbnew.F_Fab), ('glass_mm', pcbnew.F_Fab), ('active_mm', pcbnew.Dwgs_User)):
        rect(board, f, layer, *lcd[name], 0.1)
    rect(board, f, pcbnew.F_SilkS, *lcd['pcb_mm'], 0.12)
    lx0, ly0, lx1, ly1 = lcd['pcb_mm']
    text(board, f, pcbnew.F_SilkS, 'LCD 1.54" ST7789', (lx0 + lx1) / 2, (ly0 + ly1) / 2 - 1.2, 1.0)
    text(board, f, pcbnew.F_SilkS, '4 x M2 x 3 SPACER', (lx0 + lx1) / 2, (ly0 + ly1) / 2 + 1.2, 1.0)
    for i, (hx, hy) in enumerate(lcd['standoff_holes_mm']):
        npth(board, f, f'MH{i + 1}', hx, hy, lcd['standoff_hole_d_mm'])
    cx, cy = GEO['keys']['centre_from_origin_mm']
    for k in GEO['keys']['list']:
        kx, ky = k['centre_XY']
        place(board, f, 'clock-center-panel', k['ref'], comps[k['ref']], kx - cx, ky - cy)
        text(board, f, pcbnew.F_SilkS, k['label'], kx, ky + 7.7, 1.0)
    for p in GEO['panel_tht']:
        place(board, f, 'clock-center-panel', p['ref'], comps[p['ref']], *p['centre_XY'], p['rot'],
              back=p['side'] == 'B', anchor='centre')
    for p in GEO['panel_smd']:
        place(board, f, 'clock-center-panel', p['ref'], comps[p['ref']], *p['XY'], p['rot'], anchor='centre')
    for h in GEO['panel_holes']:
        place(board, f, 'clock-center-panel', h['ref'], comps[h['ref']], *h['XY'])
    fps = assign_nets(board, comps, nets)
    for k in GEO['keys']['list']:  # switch centre = the 4 mm NPTH
        fp = fps[k['ref']]
        big = [p for p in fp.Pads() if p.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH and pcbnew.ToMM(p.GetDrillSize().x) > 3.9]
        got = f.mm(big[0].GetPosition())
        assert abs(got[0] - k['centre_XY'][0]) < 1e-3 and abs(got[1] - k['centre_XY'][1]) < 1e-3, (k['ref'], got)
    text(board, f, pcbnew.B_SilkS, 'CLOCK CENTER PANEL S5 / P7', 60.0, 30.0, 1.0, mirrored=True)
    save_canonical(path, board)
    return path, edge_report(fps, f, m['outline_mm'], sorted(fps))


if __name__ == '__main__':
    main_path, main_rows, main_fps = build_main()
    results = [(main_path, main_rows), build_panel(), build_usb(main_fps)]
    for p, rows in results:
        print(p)
        for ref, cu, cy in rows:
            flag = '' if cu >= 1.0 and cy >= 1.0 else '   <-- edge'
            print(f'  {ref:5s} copper-edge {cu:7.3f}  courtyard-edge {cy:7.3f}{flag}')
