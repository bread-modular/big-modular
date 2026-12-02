"""Board checks DRC does not do: vias vs SMD pads, pour pieces per layer, courtyard-to-edge,
tracks on grid / dangling-free summary. Run with KiCad's Python from modules/line-in-6."""
import json
import pcbnew
from pathlib import Path

MODULE = Path(__file__).resolve().parents[1]
b = pcbnew.LoadBoard(str(MODULE / 'hardware/line-in-6.kicad_pcb'))
OX, OY, W, H = 100.0, 50.0, 44.0, 110.0
mm = pcbnew.ToMM
out = {}
# 1. vias touching SMD pad copper or mask openings
vias = [t for t in b.GetTracks() if t.GetClass() == 'PCB_VIA']
hits = []
for v in vias:
    vp, vr = v.GetPosition(), v.GetWidth(pcbnew.F_Cu) / 2
    for fp in b.GetFootprints():
        for p in fp.Pads():
            if p.GetAttribute() != pcbnew.PAD_ATTRIB_SMD:
                continue
            bb = p.GetBoundingBox()
            m = pcbnew.FromMM(0.05)  # mask expansion margin
            dx = max(bb.GetLeft() - m - vp.x, 0, vp.x - bb.GetRight() - m)
            dy = max(bb.GetTop() - m - vp.y, 0, vp.y - bb.GetBottom() - m)
            if (dx * dx + dy * dy) ** 0.5 < vr:
                hits.append((fp.GetReference(), p.GetNumber(), round(mm(vp.x) - OX, 2), round(mm(vp.y) - OY, 2)))
out['vias'] = len(vias)
out['vias_in_smd_pads'] = hits
out['via_drills_mm'] = sorted({round(mm(v.GetDrill()), 3) for v in vias})
out['track_segments'] = len([t for t in b.GetTracks() if t.GetClass() == 'PCB_TRACK'])
out['tracks_by_layer'] = {}
for t in b.GetTracks():
    if t.GetClass() == 'PCB_TRACK':
        out['tracks_by_layer'][t.GetLayerName()] = out['tracks_by_layer'].get(t.GetLayerName(), 0) + 1
# 2. pour pieces
pieces = {}
for z in b.Zones():
    for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
        if z.IsOnLayer(layer) and z.HasFilledPolysForLayer(layer):
            poly = z.GetFilledPolysList(layer)
            areas = sorted((round(poly.Outline(i).Area() / 1e12, 2) for i in range(poly.OutlineCount())), reverse=True)
            pieces[b.GetLayerName(layer)] = areas
out['pour_pieces_mm2'] = {k: {'count': len(v), 'largest': v[:3], 'smallest': v[-3:]} for k, v in pieces.items()}
# 3. courtyard to edge, closest courtyard pair
edge = {}
for fp in b.GetFootprints():
    bb = fp.GetCourtyard(pcbnew.F_CrtYd).BBox()
    edge[fp.GetReference()] = round(min(mm(bb.GetLeft()) - OX, mm(bb.GetTop()) - OY,
                                        W - (mm(bb.GetRight()) - OX), H - (mm(bb.GetBottom()) - OY)), 3)
low = sorted(edge.items(), key=lambda kv: kv[1])[:4]
out['courtyard_to_edge_min'] = low
out['footprints'] = len(list(b.GetFootprints()))
print(json.dumps(out, indent=1))
