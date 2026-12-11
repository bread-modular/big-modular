#!/usr/bin/env python3
"""Generate the signal-flow copper + silkscreen front panel for multi-mix (20HP).

Reads the canonical panel (outline and all NPTH holes / USB-C slot untouched),
replaces the front silkscreen with the boxed signal-flow layout inspired by the
hand-drawn prototype, and adds exposed F.Cu + F.Mask artwork for the gold/metal
summing buses (SEND A, SEND B, MAIN/M, RETURN summing) and row labels (A, B, M).

White silkscreen lines automatically pause around every exposed-copper crossing
so native KiCad DRC reports zero silk_over_copper warnings and fabrication stays
crisp.

Candidates go to the module's ignored research/panel-art/ by default; pass
--apply to write to the canonical panels/front-pcb/multi-mix-panel.kicad_pcb.

    python3 -B panels/front-pcb/art/build_panel_art.py
    python3 -B panels/front-pcb/art/build_panel_art.py --finish "HAL lead-free"
    python3 -B panels/front-pcb/art/build_panel_art.py --apply
"""
import argparse
import math
import os
import pathlib
import re

import pcbnew
from fontTools.pens.basePen import BasePen
from fontTools.pens.boundsPen import BoundsPen
from fontTools.ttLib import TTFont
from shapely.affinity import scale as shp_scale, translate as shp_translate
from shapely.geometry import MultiPolygon, Polygon, box as shp_box
from shapely.ops import unary_union

HERE = pathlib.Path(__file__).resolve().parent
FONT_PATH = HERE / "Michroma-Regular.ttf"
SRC = HERE.parent / "multi-mix-panel.kicad_pcb"
OUT = HERE.parents[2] / "research" / "panel-art"

# Panel origin in KiCad board coordinates (docs/geometry.json)
OX, OY = 100.0, 50.0
PW, PH = 101.3, 128.5

# Channel column X coordinates (panel frame, mm)
COLS = (17.9, 39.7, 61.5, 83.3)

# Row Y coordinates (panel frame, mm)
Y_TOP_JACK = 16.6
Y_TOP_POT = 30.0
Y_IN = 47.0
Y_A = 65.5
Y_B = 84.0
Y_M = 106.0

# Exposed-copper bus coordinates (panel frame, mm)
# Both SEND A and SEND B buses run in the open band between A (65.5) and B (84.0)
# so the white dashed M -> B signal paths below B are completely unobstructed.
Y_BUS_A = 73.1
Y_BUS_B = 76.4
Y_BUS_M = 117.6
X_RISER_A = 6.6    # aligned straight with SEND A jack J1 (X=6.6)
X_RISER_B = 8.8    # rises parallel to A, jogs right to SEND B jack J2 (X=18.1)
X_RISER_M = 89.5   # straight vertical channel between CH4 knobs (88.8) and MIDI/USB nuts (90.25)

# Artwork styling (mm)
CU_W = 0.55        # exposed copper bus line width
MASK_EXP = 0.05    # solder-mask opening expansion per side
SILK_BOX_W = 0.32  # section box border stroke
SILK_SOLID_W = 0.38
SILK_DASH_W = 0.34
BRIDGE_GAP = 0.85  # half-gap in white silkscreen around any gold copper crossing
TEXT_TRACKING_EM = 0.25  # extra letter spacing (fraction of cap height) for crisp silkscreen legibility


class _FlatPolyPen(BasePen):
    """Flatten TrueType quadratic/cubic glyph contours to dense polylines."""

    def __init__(self, glyph_set, scale=1.0, steps=14):
        super().__init__(glyph_set)
        self.scale = scale
        self.steps = steps
        self.contours = []
        self.cur = []

    def _moveTo(self, p0):
        if self.cur:
            self.contours.append(self.cur)
        self.cur = [(p0[0] * self.scale, -p0[1] * self.scale)]

    def _lineTo(self, p1):
        self.cur.append((p1[0] * self.scale, -p1[1] * self.scale))

    def _qCurveToOne(self, p1, p2):
        p0 = self._getCurrentPoint()
        x0, y0 = p0[0] * self.scale, -p0[1] * self.scale
        x1, y1 = p1[0] * self.scale, -p1[1] * self.scale
        x2, y2 = p2[0] * self.scale, -p2[1] * self.scale
        for i in range(1, self.steps + 1):
            t = i / self.steps
            mt = 1.0 - t
            self.cur.append((
                mt * mt * x0 + 2.0 * mt * t * x1 + t * t * x2,
                mt * mt * y0 + 2.0 * mt * t * y1 + t * t * y2,
            ))

    def _curveToOne(self, p1, p2, p3):
        p0 = self._getCurrentPoint()
        x0, y0 = p0[0] * self.scale, -p0[1] * self.scale
        x1, y1 = p1[0] * self.scale, -p1[1] * self.scale
        x2, y2 = p2[0] * self.scale, -p2[1] * self.scale
        x3, y3 = p3[0] * self.scale, -p3[1] * self.scale
        for i in range(1, self.steps + 1):
            t = i / self.steps
            mt = 1.0 - t
            self.cur.append((
                mt**3 * x0 + 3.0 * mt**2 * t * x1 + 3.0 * mt * t**2 * x2 + t**3 * x3,
                mt**3 * y0 + 3.0 * mt**2 * t * y1 + 3.0 * mt * t**2 * y2 + t**3 * y3,
            ))

    def _closePath(self):
        if self.cur:
            self.contours.append(self.cur)
            self.cur = []


class VectorFont:
    """Render TrueType text to exact centered Shapely polygons (mm)."""

    def __init__(self, ttf_path: pathlib.Path):
        self.tt = TTFont(str(ttf_path))
        self.cmap = self.tt.getBestCmap()
        self.gset = self.tt.getGlyphSet()
        self.hmtx = self.tt["hmtx"]
        bp = BoundsPen(self.gset)
        self.gset[self.cmap[ord("H")]].draw(bp)
        self.cap_h = float(bp.bounds[3] - bp.bounds[1])
        self._glyph_cache = {}

    def _unit_glyph(self, ch: str):
        """Return (geometry normalized to cap_h=1.0, advance normalized to cap_h=1.0)."""
        if ch in self._glyph_cache:
            return self._glyph_cache[ch]
        gname = self.cmap[ord(ch)]
        adv, _ = self.hmtx[gname]
        s = 1.0 / self.cap_h
        pen = _FlatPolyPen(self.gset, scale=s)
        self.gset[gname].draw(pen)
        geom = None
        for c in pen.contours:
            if len(c) < 3:
                continue
            p = Polygon(c).buffer(0)
            if p.is_empty:
                continue
            geom = p if geom is None else geom.symmetric_difference(p)
        res = (geom, adv * s)
        self._glyph_cache[ch] = res
        return res

    def layout(self, text: str, size: float, tracking: float = 0.0):
        """Build raw Shapely geometry for `text` at cap height `size` mm, centered at (0, 0).

        Horizontally centered on visual ink bounds; vertically centered on the
        cap-height box [0 .. size] so all labels align cleanly on one baseline.
        """
        parts = []
        cx = 0.0
        for idx, ch in enumerate(text):
            if ch == " ":
                cx += 0.45 * size
                continue
            geom, adv = self._unit_glyph(ch)
            if geom is not None and not geom.is_empty:
                g = shp_scale(geom, xfact=size, yfact=size, origin=(0.0, 0.0))
                g = shp_translate(g, xoff=cx, yoff=0.0)
                parts.append(g)
            cx += adv * size + (tracking if idx + 1 < len(text) else 0.0)
        if not parts:
            return Polygon()
        merged = unary_union(parts)
        minx, _, maxx, _ = merged.bounds
        # Note: y is inverted in _FlatPolyPen, so baseline is y=0 and cap top is y=-size
        return shp_translate(merged, xoff=-(minx + maxx) / 2.0, yoff=size / 2.0)

    def measure(self, text: str, size: float, tracking: float = 0.0):
        g = self.layout(text, size, tracking=tracking)
        if g.is_empty:
            return (0.0, 0.0)
        minx, miny, maxx, maxy = g.bounds
        return (maxx - minx, maxy - miny)


def _iter_polygons(geom):
    if geom is None or geom.is_empty:
        return
    if isinstance(geom, Polygon):
        yield geom
    elif isinstance(geom, MultiPolygon):
        for p in geom.geoms:
            if not p.is_empty:
                yield p
    elif hasattr(geom, "geoms"):
        for sub in geom.geoms:
            yield from _iter_polygons(sub)


def _split_hole_free(poly: Polygon, overlap: float = 0.004):
    """Recursively split a polygon with holes into simple hole-free polygons.

    Simple hole-free `(gr_poly ...)` outlines render and export identically
    across KiCad PCB editor, 3D raytracer, and JLCPCB Gerber CAM with zero
    keyhole self-intersection or winding artifacts.
    """
    if poly.is_empty:
        return
    if not poly.interiors:
        yield poly
        return
    minx, miny, maxx, maxy = poly.bounds
    pad = 1.0
    # Cut through the centroid of the first hole (try vertical cut, else horizontal)
    hole_poly = Polygon(poly.interiors[0])
    hx, hy = hole_poly.centroid.x, hole_poly.centroid.y
    eps = overlap / 2.0
    cuts = [
        (
            shp_box(minx - pad, miny - pad, hx + eps, maxy + pad),
            shp_box(hx - eps, miny - pad, maxx + pad, maxy + pad),
        ),
        (
            shp_box(minx - pad, miny - pad, maxx + pad, hy + eps),
            shp_box(minx - pad, hy - eps, maxx + pad, maxy + pad),
        ),
    ]
    for box_a, box_b in cuts:
        pieces = []
        for clip_box in (box_a, box_b):
            pieces.extend(_iter_polygons(poly.intersection(clip_box)))
        if pieces and all(len(p.interiors) < len(poly.interiors) for p in pieces):
            for p in pieces:
                yield from _split_hole_free(p, overlap=overlap)
            return
    # Fallback: emit pieces from vertical cut anyway
    for clip_box in cuts[0]:
        for p in _iter_polygons(poly.intersection(clip_box)):
            yield p
def pt(x, y):
    """Convert panel-frame (x, y) mm to KiCad board coordinates."""
    return (round(OX + x, 3), round(OY + y, 3))


class PanelArt:
    def __init__(self, board):
        self.b = board
        self.cu_segments = []  # panel-frame ((x1, y1), (x2, y2), w) for silk-gap clipping
        self.font = VectorFont(FONT_PATH)

    def _shape(self, shape_t, layer, width, fill, setup):
        s = pcbnew.PCB_SHAPE(self.b, shape_t)
        s.SetLayer(layer)
        s.SetWidth(pcbnew.FromMM(width))
        s.SetFilled(fill)
        setup(s)
        self.b.Add(s)
        return s

    def _add_shapely_geom(self, geom, layer, stroke=0.0):
        """Emit a Shapely Polygon/MultiPolygon as simple hole-free KiCad polygons."""
        for poly in _iter_polygons(geom):
            for simple in _split_hole_free(poly):
                coords = list(simple.exterior.coords)[:-1]
                if len(coords) < 3:
                    continue
                ps = pcbnew.SHAPE_POLY_SET()
                ps.NewOutline()
                for x, y in coords:
                    bx, by = pt(x, y)
                    ps.Append(pcbnew.FromMM(bx), pcbnew.FromMM(by))
                self._shape(
                    pcbnew.SHAPE_T_POLY,
                    layer,
                    stroke,
                    True,
                    lambda s, ps=ps: s.SetPolyShape(ps),
                )

    # ---- Exposed copper (F.Cu + F.Mask) -------------------------------------
    def cu_seg(self, a, b, w=CU_W, record=True):
        if math.hypot(b[0] - a[0], b[1] - a[1]) < 1e-4:
            return
        if record:
            self.cu_segments.append((a, b, w))
        pa, pb = pt(*a), pt(*b)
        for layer, ww in ((pcbnew.F_Cu, w), (pcbnew.F_Mask, w + 2 * MASK_EXP)):
            self._shape(
                pcbnew.SHAPE_T_SEGMENT,
                layer,
                ww,
                False,
                lambda s, pa=pa, pb=pb: (
                    s.SetStart(pcbnew.VECTOR2I_MM(*pa)),
                    s.SetEnd(pcbnew.VECTOR2I_MM(*pb)),
                ),
            )

    def cu_poly(self, pts, w=CU_W):
        for a, b in zip(pts, pts[1:]):
            self.cu_seg(a, b, w)

    def cu_dot(self, c, d=2.0):
        pc = pt(*c)
        for layer, dd in ((pcbnew.F_Cu, d), (pcbnew.F_Mask, d + 2 * MASK_EXP)):
            self._shape(
                pcbnew.SHAPE_T_CIRCLE,
                layer,
                0.0,
                True,
                lambda s, pc=pc, dd=dd: (
                    s.SetCenter(pcbnew.VECTOR2I_MM(*pc)),
                    s.SetEnd(pcbnew.VECTOR2I_MM(pc[0] + dd / 2.0, pc[1])),
                ),
            )

    def cu_fill_poly(self, pts, stroke=0.18):
        for layer, ww in ((pcbnew.F_Cu, stroke), (pcbnew.F_Mask, stroke + 2 * MASK_EXP)):
            ps = pcbnew.SHAPE_POLY_SET()
            ps.NewOutline()
            for x, y in pts:
                bx, by = pt(x, y)
                ps.Append(pcbnew.FromMM(bx), pcbnew.FromMM(by))
            self._shape(
                pcbnew.SHAPE_T_POLY, layer, ww, True, lambda s, ps=ps: s.SetPolyShape(ps)
            )

    def cu_arrow(self, tip, direction, length=1.8, half_w=0.85):
        """Filled exposed-copper triangle pointing along unit vector `direction`."""
        dx, dy = direction
        n = math.hypot(dx, dy)
        dx, dy = dx / n, dy / n
        px, py = -dy, dx
        base = (tip[0] - dx * length, tip[1] - dy * length)
        p1 = tip
        p2 = (base[0] + px * half_w, base[1] + py * half_w)
        p3 = (base[0] - px * half_w, base[1] - py * half_w)
        self.cu_fill_poly([p1, p2, p3])

    def _resolve_tracking(self, size, tracking):
        return TEXT_TRACKING_EM * size if tracking is None else tracking

    def measure_text(self, text, size, tracking=None):
        return self.font.measure(text, size, tracking=self._resolve_tracking(size, tracking))

    def cu_text(self, text, pos, size=2.8, expand=0.02, tracking=None):
        """Exposed-copper Michroma text: F.Cu polygons + F.Mask expanded by MASK_EXP."""
        g = self.font.layout(text, size, tracking=self._resolve_tracking(size, tracking))
        if g.is_empty:
            return
        g = shp_translate(g, xoff=pos[0], yoff=pos[1])
        cu_g = g.buffer(expand, resolution=8) if expand else g
        mask_g = cu_g.buffer(MASK_EXP, resolution=8)
        self._add_shapely_geom(cu_g, pcbnew.F_Cu, stroke=0.0)
        self._add_shapely_geom(mask_g, pcbnew.F_Mask, stroke=0.0)

    # ---- White silkscreen (F.SilkS) -----------------------------------------
    def _clip_against_copper(self, a, b, gap=BRIDGE_GAP):
        """Split a panel-frame segment into subsegments clear of all recorded copper."""
        ax, ay = a
        bx, by = b
        dx, dy = bx - ax, by - ay
        L = math.hypot(dx, dy)
        if L < 1e-4:
            return []
        ux, uy = dx / L, dy / L
        blocked = []

        for c1, c2, cw in self.cu_segments:
            c1x, c1y = c1
            c2x, c2y = c2
            cdx, cdy = c2x - c1x, c2y - c1y
            cL = math.hypot(cdx, cdy)
            if cL < 1e-4:
                continue
            r = gap + cw / 2.0 + MASK_EXP
            # Quick AABB reject
            if (
                max(ax, bx) + r < min(c1x, c2x)
                or min(ax, bx) - r > max(c1x, c2x)
                or max(ay, by) + r < min(c1y, c2y)
                or min(ay, by) - r > max(c1y, c2y)
            ):
                continue

            # Solve intersection or near-perpendicular proximity
            denom = dx * cdy - dy * cdx
            if abs(denom) > 1e-6:
                t = ((c1x - ax) * cdy - (c1y - ay) * cdx) / denom
                u = ((c1x - ax) * dy - (c1y - ay) * dx) / denom
                if -r / cL <= u <= 1.0 + r / cL:
                    sin_theta = abs(denom) / (L * cL)
                    half_dt = (r / max(sin_theta, 0.25)) / L
                    t0, t1 = max(0.0, t - half_dt), min(1.0, t + half_dt)
                    if t1 > t0:
                        blocked.append((t0, t1))

        if not blocked:
            return [(a, b)]
        blocked.sort()
        merged = [blocked[0]]
        for t0, t1 in blocked[1:]:
            if t0 <= merged[-1][1]:
                merged[-1] = (merged[-1][0], max(merged[-1][1], t1))
            else:
                merged.append((t0, t1))

        pieces = []
        cur = 0.0
        for idx, (t0, t1) in enumerate(merged):
            # Suppress short stub ticks (< 1.15 mm) trapped between closely-spaced
            # parallel copper rails (such as the twin A/B bus band).
            min_len = 1.15 if idx > 0 else 0.15
            if (t0 - cur) * L > min_len:
                pieces.append(
                    (
                        (ax + dx * cur, ay + dy * cur),
                        (ax + dx * t0, ay + dy * t0),
                    )
                )
            cur = max(cur, t1)
        if 1.0 - cur > 0.15 / L:
            pieces.append(((ax + dx * cur, ay + dy * cur), b))
        return pieces

    def silk_seg_raw(self, a, b, w=SILK_SOLID_W):
        if math.hypot(b[0] - a[0], b[1] - a[1]) < 0.05:
            return
        pa, pb = pt(*a), pt(*b)
        self._shape(
            pcbnew.SHAPE_T_SEGMENT,
            pcbnew.F_SilkS,
            w,
            False,
            lambda s: (
                s.SetStart(pcbnew.VECTOR2I_MM(*pa)),
                s.SetEnd(pcbnew.VECTOR2I_MM(*pb)),
            ),
        )

    def silk_seg(self, a, b, w=SILK_SOLID_W, clip=True):
        pieces = self._clip_against_copper(a, b) if clip else [(a, b)]
        for p1, p2 in pieces:
            self.silk_seg_raw(p1, p2, w)

    def silk_poly(self, pts, w=SILK_SOLID_W, closed=False, clip=True):
        pairs = list(zip(pts, pts[1:]))
        if closed:
            pairs.append((pts[-1], pts[0]))
        for a, b in pairs:
            self.silk_seg(a, b, w, clip=clip)

    def silk_rounded_box(
        self,
        x0,
        y0,
        x1,
        y1,
        r=0.8,
        w=SILK_BOX_W,
        top_gap=None,
        side_gap=None,
        left_side_gap=None,
        right_side_gap=None,
    ):
        """Chamfered/rounded section box, auto-clipped around copper crossings.

        Optional `top_gap=(gx0, gx1)` leaves an opening along the top edge for a
        centered section title sitting inline with the border.
        Optional `side_gap=(gy0, gy1)` (or per-side `left_side_gap` /
        `right_side_gap`) removes the middle section of the vertical side walls,
        turning the box into clean top & bottom bracket caps clear of nuts/knobs.
        """
        lgap = side_gap if left_side_gap is None else left_side_gap
        rgap = side_gap if right_side_gap is None else right_side_gap
        if lgap is not None or rgap is not None:
            lgy0, lgy1 = lgap if lgap is not None else (y1 - r, y1 - r)
            rgy0, rgy1 = rgap if rgap is not None else (y1 - r, y1 - r)
            if top_gap is None:
                self.silk_poly(
                    [
                        (x0, lgy0),
                        (x0, y0 + r),
                        (x0 + r, y0),
                        (x1 - r, y0),
                        (x1, y0 + r),
                        (x1, rgy0),
                    ],
                    w=w,
                    closed=False,
                    clip=True,
                )
            else:
                gx0, gx1 = top_gap
                self.silk_poly(
                    [(x0, lgy0), (x0, y0 + r), (x0 + r, y0), (gx0, y0)],
                    w=w,
                    closed=False,
                    clip=True,
                )
                self.silk_poly(
                    [(gx1, y0), (x1 - r, y0), (x1, y0 + r), (x1, rgy0)],
                    w=w,
                    closed=False,
                    clip=True,
                )
            bot_pts = []
            if lgy1 < y1 - r:
                bot_pts.append((x0, lgy1))
            bot_pts.extend([(x0, y1 - r), (x0 + r, y1), (x1 - r, y1), (x1, y1 - r)])
            if rgy1 < y1 - r:
                bot_pts.append((x1, rgy1))
            self.silk_poly(bot_pts, w=w, closed=False, clip=True)
            return

        if top_gap is None:
            pts = [
                (x0 + r, y0),
                (x1 - r, y0),
                (x1, y0 + r),
                (x1, y1 - r),
                (x1 - r, y1),
                (x0 + r, y1),
                (x0, y1 - r),
                (x0, y0 + r),
            ]
            self.silk_poly(pts, w=w, closed=True, clip=True)
        else:
            gx0, gx1 = top_gap
            pts = [
                (gx1, y0),
                (x1 - r, y0),
                (x1, y0 + r),
                (x1, y1 - r),
                (x1 - r, y1),
                (x0 + r, y1),
                (x0, y1 - r),
                (x0, y0 + r),
                (x0 + r, y0),
                (gx0, y0),
            ]
            self.silk_poly(pts, w=w, closed=False, clip=True)

    def silk_io_arrow(self, start, tip, w=0.38, head_len=1.35, half_w=0.72):
        """Simple socket direction arrow (stem + filled head) from `start` to `tip`."""
        dx, dy = tip[0] - start[0], tip[1] - start[1]
        L = math.hypot(dx, dy)
        if L < 1e-4:
            return
        ux, uy = dx / L, dy / L
        # Stop stem just inside the arrowhead base so tip stays sharp
        stem_end = (tip[0] - ux * (head_len * 0.7), tip[1] - uy * (head_len * 0.7))
        self.silk_seg(start, stem_end, w=w)
        self.silk_arrow(tip, (ux, uy), length=head_len, half_w=half_w)

    def silk_dashed_seg(self, a, b, w=SILK_DASH_W, dash=1.5, gap=1.25):
        """Dashed white silkscreen segment, clipped cleanly around copper buses."""
        for p1, p2 in self._clip_against_copper(a, b):
            dx, dy = p2[0] - p1[0], p2[1] - p1[1]
            L = math.hypot(dx, dy)
            if L < 0.35:
                continue
            ux, uy = dx / L, dy / L
            s = 0.0
            while s < L - 0.25:
                e = min(L, s + dash)
                if e - s >= 0.35:
                    self.silk_seg_raw(
                        (p1[0] + ux * s, p1[1] + uy * s),
                        (p1[0] + ux * e, p1[1] + uy * e),
                        w,
                    )
                s += dash + gap

    def silk_arrow(self, tip, direction, length=1.5, half_w=0.82, w=0.34):
        """Crisp filled-look white silkscreen arrowhead (chevron + base)."""
        dx, dy = direction
        n = math.hypot(dx, dy)
        dx, dy = dx / n, dy / n
        px, py = -dy, dx
        base = (tip[0] - dx * length, tip[1] - dy * length)
        p2 = (base[0] + px * half_w, base[1] + py * half_w)
        p3 = (base[0] - px * half_w, base[1] - py * half_w)
        ps = pcbnew.SHAPE_POLY_SET()
        ps.NewOutline()
        for x, y in (tip, p2, p3):
            bx, by = pt(x, y)
            ps.Append(pcbnew.FromMM(bx), pcbnew.FromMM(by))
        self._shape(pcbnew.SHAPE_T_POLY, pcbnew.F_SilkS, 0.12, True, lambda s: s.SetPolyShape(ps))

    def silk_text(self, text, pos, size=1.8, expand=0.02, tracking=None, layer=pcbnew.F_SilkS, mirror=False):
        """Render Michroma text to crisp filled silkscreen polygons."""
        g = self.font.layout(text, size, tracking=self._resolve_tracking(size, tracking))
        if g.is_empty:
            return
        if mirror:
            g = shp_scale(g, xfact=-1.0, yfact=1.0, origin=(0.0, 0.0))
        g = shp_translate(g, xoff=pos[0], yoff=pos[1])
        if expand:
            g = g.buffer(expand, resolution=8)
        self._add_shapely_geom(g, layer, stroke=0.0)

    def silk_text_native(self, text, pos, size=1.2, thickness=0.20, layer=pcbnew.B_SilkS, mirror=False):
        t = pcbnew.PCB_TEXT(self.b)
        t.SetText(text)
        t.SetLayer(layer)
        t.SetPosition(pcbnew.VECTOR2I_MM(*pt(*pos)))
        t.SetTextSize(pcbnew.VECTOR2I_MM(size, size))
        t.SetTextThickness(pcbnew.FromMM(thickness))
        t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_CENTER)
        t.SetVertJustify(pcbnew.GR_TEXT_V_ALIGN_CENTER)
        if mirror:
            t.SetMirrored(True)
        self.b.Add(t)


def draw_panel(art: PanelArt):
    # =========================================================================
    # 1. GOLD EXPOSED COPPER: BUSES, SUMMING & ROW LABELS (draw FIRST so white
    #    silkscreen automatically clips cleanly around every copper crossing!)
    # =========================================================================

    # --- Gold row labels on the left margin (A, B, M) ------------------------
    # Michroma is an extended font; size=2.8 mm keeps >= 1.35 mm from left edge
    # and >= 0.9 mm from X_RISER_A (6.6) while looking bold and wide.
    art.cu_text("A", (3.45, Y_A), size=2.8, expand=0.025)
    art.cu_text("B", (3.45, Y_B), size=2.8, expand=0.025)
    art.cu_text("M", (3.65, Y_M), size=2.8, expand=0.025)

    # --- SEND A gold bus (below all four A knobs -> straight up to SEND A) ---
    art.cu_poly([
        (COLS[3], Y_BUS_A),
        (X_RISER_A, Y_BUS_A),
        (X_RISER_A, 27.9),
    ])
    art.cu_arrow((X_RISER_A, 27.1), (0, -1))
    for i, cx in enumerate(COLS):
        art.cu_seg((cx, Y_A + 4.6), (cx, Y_BUS_A))
        if i < 3:
            art.cu_dot((cx, Y_BUS_A), d=1.9)

    # --- SEND B gold bus (above all four B knobs, paired with A bus in the
    #     band between A and B -> rises parallel, hops over A bus with clean
    #     gap, turns right to SEND B at X=18.1) -------------------------------
    art.cu_seg((COLS[3], Y_BUS_B), (X_RISER_B, Y_BUS_B))
    # Lower riser up to just below A bus crossing (clean 0.95 mm half-gap)
    art.cu_seg((X_RISER_B, Y_BUS_B), (X_RISER_B, Y_BUS_A + 0.95))
    # Upper riser from above A bus crossing up to Y=32.0 -> right to X=18.1 -> up into SEND B
    art.cu_poly([
        (X_RISER_B, Y_BUS_A - 0.95),
        (X_RISER_B, 32.0),
        (18.1, 32.0),
        (18.1, 27.9),
    ])
    art.cu_arrow((18.1, 27.1), (0, -1))
    for i, cx in enumerate(COLS):
        art.cu_seg((cx, Y_B - 4.6), (cx, Y_BUS_B))
        if i < 3:
            art.cu_dot((cx, Y_BUS_B), d=1.9)

    # --- MAIN (M) gold bus (below all four M knobs -> straight up right
    #     channel X=89.5 -> left under USB-C straight into MAIN) --------------
    art.cu_poly([
        (COLS[0], Y_BUS_M),
        (X_RISER_M, Y_BUS_M),
        (X_RISER_M, Y_TOP_POT),
        (70.5, Y_TOP_POT),
    ])
    art.cu_arrow((69.3, Y_TOP_POT), (-1, 0))
    for i, cx in enumerate(COLS):
        art.cu_seg((cx, Y_M + 4.6), (cx, Y_BUS_M))
        if i > 0:
            art.cu_dot((cx, Y_BUS_M))

    # --- RETURN internal gold signal path -> sums into MAIN pot (RV1) --------
    # RTN A jack (35.5, 16.6) -> left drop (29.4) -> into RV2 (35.5, 30.0)
    art.cu_poly([
        (30.9, Y_TOP_JACK),
        (29.4, Y_TOP_JACK),
        (29.4, Y_TOP_POT),
        (30.5, Y_TOP_POT),
    ])
    art.cu_arrow((29.4, 24.4), (0, 1), length=1.5, half_w=0.72)

    # RTN B jack (49.5, 16.6) -> center drop (42.5) -> into RV3 (49.5, 30.0)
    art.cu_poly([
        (44.9, Y_TOP_JACK),
        (42.5, Y_TOP_JACK),
        (42.5, Y_TOP_POT),
        (44.5, Y_TOP_POT),
    ])
    art.cu_arrow((42.5, 24.4), (0, 1), length=1.5, half_w=0.72)

    # RV2 + RV3 bottoms -> horizontal gold return sum (Y=36.1) -> into MAIN pot RV1
    y_rtn_sum = 36.1
    art.cu_seg((35.5, Y_TOP_POT + 4.8), (35.5, y_rtn_sum))
    art.cu_seg((49.5, Y_TOP_POT + 4.8), (49.5, y_rtn_sum))
    art.cu_dot((49.5, y_rtn_sum), d=1.85)
    art.cu_poly([
        (35.5, y_rtn_sum),
        (63.5, y_rtn_sum),
        (63.5, Y_TOP_POT + 4.8),
    ])
    art.cu_arrow((59.6, y_rtn_sum), (1, 0), length=1.5, half_w=0.72)

    # MAIN pot RV1 (63.5, 30.0) -> upward gold arrow into OUT jack J5 (63.5, 16.6)
    art.cu_seg((63.5, Y_TOP_POT - 5.2), (63.5, 22.8))
    art.cu_arrow((63.5, 21.6), (0, -1), length=1.5, half_w=0.72)

    # =========================================================================
    # 2. WHITE SILKSCREEN: SECTION BOXES, LABELS & CHANNEL SIGNAL FLOW
    # =========================================================================

    # --- Top row boxes: SEND, RETURN, MAIN (titles inline with top border) ---
    title_sz = 1.80
    title_pad = 0.85

    # SEND box (OUT jacks J1, J2 -> upward OUT arrows above jacks)
    # Open side walls across the jack nuts (side_gap 11.6..21.6) so borders never touch nuts.
    w_send, _ = art.measure_text("SEND", title_sz)
    art.silk_rounded_box(
        1.4, 7.2, 23.6, 26.4, r=0.8,
        top_gap=(12.35 - w_send / 2.0 - title_pad, 12.35 + w_send / 2.0 + title_pad),
        side_gap=(11.6, 21.6),
    )
    art.silk_text("SEND", (12.35, 7.2), size=title_sz)
    art.silk_io_arrow((6.6, 11.4), (6.6, 8.7))
    art.silk_io_arrow((18.1, 11.4), (18.1, 8.7))
    art.silk_text("A", (6.6, 23.8), size=2.0)
    art.silk_text("B", (18.1, 23.8), size=2.0)

    # RETURN box (IN jacks J3, J4 -> downward IN arrows above jacks)
    # Right side stops below the gold return-sum bus so no stray tick floats above it.
    w_ret, _ = art.measure_text("RETURN", title_sz)
    art.silk_rounded_box(
        27.6, 7.2, 55.8, 37.8, r=0.8,
        top_gap=(42.5 - w_ret / 2.0 - title_pad, 42.5 + w_ret / 2.0 + title_pad),
        left_side_gap=(11.6, 33.0),
        right_side_gap=(11.6, 37.0),
    )
    art.silk_text("RETURN", (42.5, 7.2), size=title_sz)
    art.silk_io_arrow((35.5, 8.8), (35.5, 11.5))
    art.silk_io_arrow((49.5, 8.8), (49.5, 11.5))
    art.silk_text("A", (35.5, 22.65), size=1.65)
    art.silk_text("B", (49.5, 22.65), size=1.65)

    # MAIN box (OUT jack J5 -> upward OUT arrow above jack)
    w_main, _ = art.measure_text("MAIN", title_sz)
    art.silk_rounded_box(
        56.6, 7.2, 70.4, 37.8, r=0.75,
        top_gap=(63.5 - w_main / 2.0 - 0.65, 63.5 + w_main / 2.0 + 0.65),
        left_side_gap=(11.6, 37.05),
        right_side_gap=(11.6, 33.0),
    )
    art.silk_text("MAIN", (63.5, 7.2), size=title_sz)
    art.silk_io_arrow((63.5, 11.5), (63.5, 9.0), head_len=1.25, half_w=0.68)

    # --- Left margin IN label ------------------------------------------------
    art.silk_text("IN", (3.45, Y_IN), size=1.85)

    # --- Channel numbers: TOP (bigger, beside IN arrow) AND BOTTOM (bigger) --
    for idx, cx in enumerate(COLS, start=1):
        # Top channel number + simple downward IN arrow right above each IN jack
        art.silk_text(str(idx), (cx - 1.9, 40.1), size=2.45)
        art.silk_io_arrow((cx + 2.3, 38.7), (cx + 2.3, 41.5))
        # Bottom channel number right below each channel M knob & gold M bus
        art.silk_text(str(idx), (cx, 122.6), size=2.55)

    # --- Solid white lines: IN jack -> Channel M (VOL) knob ------------------
    # Symmetric paired corridors: CH1|CH2 (X=27.8 / 29.8), CH3|CH4 (X=71.4 / 73.4)
    # Connect cleanly into the M pot with the arrow on the vertical line.
    solid_lanes = [
        (COLS[0], +1, 27.8),  # CH1 exits right -> down 27.8 -> left into M
        (COLS[1], -1, 29.8),  # CH2 exits left  -> down 29.8 -> right into M
        (COLS[2], +1, 71.4),  # CH3 exits right -> down 71.4 -> left into M
        (COLS[3], -1, 73.4),  # CH4 exits left  -> down 73.4 -> right into M
    ]
    for cx, side, lane_x in solid_lanes:
        jack_edge_x = cx + side * 4.8
        knob_entry_x = cx + side * 4.5  # extends cleanly under the small M knob skirt
        art.silk_poly([
            (jack_edge_x, Y_IN),
            (lane_x, Y_IN),
            (lane_x, Y_M),
            (knob_entry_x, Y_M),
        ], w=SILK_SOLID_W)
        # Downward arrow on the vertical line (just below jack row)
        art.silk_arrow((lane_x, 53.5), (0, 1))

    # --- Dashed white lines: Post-fader M -> B (centered straight up at cx) --
    # Completely clear path between M and B with no gold bus crossing; upward
    # arrow centered cleanly at Y=95.0 with symmetric dashes tucking under both
    # the B and M knob skirts (R=4.7 mm).
    for cx in COLS:
        art.silk_seg((cx, Y_B + 4.7), (cx, 90.7), w=SILK_DASH_W)
        art.silk_seg((cx, 91.9), (cx, 93.4), w=SILK_DASH_W)
        art.silk_arrow((cx, 94.25), (0, -1), length=1.50, half_w=0.78)
        art.silk_seg((cx, 96.6), (cx, 98.1), w=SILK_DASH_W)
        art.silk_seg((cx, 99.3), (cx, Y_M - 4.7), w=SILK_DASH_W)

    # --- Dashed white lines: Post-fader M -> A (side lanes) ------------------
    # Extend cleanly under the small M knob skirt (R=4.5 mm on 45-deg diagonal),
    # run straight up with upward arrow beside B row, and enter A pot.
    # CH1 left (10.6), CH2|CH3 center corridor (49.4 / 51.8), CH4 left (75.8)
    dash_lanes = [
        (COLS[0], -1, 10.6, COLS[0] - 3.2, 98.7, Y_M - 3.2),
        (COLS[1], +1, 49.4, COLS[1] + 3.2, 96.3, Y_M - 3.2),
        (COLS[2], -1, 51.8, COLS[2] - 3.2, 96.3, Y_M - 3.2),
        (COLS[3], -1, 75.8, COLS[3] - 3.2, 98.5, Y_M - 3.2),
    ]
    for cx, side, lane_x, knob_x, y_elbow, y_knob in dash_lanes:
        # Clean 45-degree exit from M knob up to vertical lane
        art.silk_dashed_seg((knob_x, y_knob), (lane_x, y_elbow))
        # Vertical dashed run up to A row (split around upward arrow beside B row)
        art.silk_dashed_seg((lane_x, y_elbow), (lane_x, 84.4))
        art.silk_arrow((lane_x, 82.8), (0, -1), length=1.5, half_w=0.78)
        art.silk_dashed_seg((lane_x, 82.8), (lane_x, Y_A))
        # Horizontal dashed stub connecting cleanly into A knob (drawn from corner inward)
        art.silk_dashed_seg((lane_x, Y_A), (cx + side * 4.5, Y_A))

    # --- Right-edge MIDI IN and USB 1 / USB 2 (borderless, simple I/O arrows) -
    # MIDI + downward IN arrow on the SAME horizontal line above J11 (94.85, 67.9)
    y_midi = 60.2
    midi_sz = 1.60
    w_midi, _ = art.measure_text("MIDI", midi_sz)
    midi_arrow_gap = 1.05
    midi_arrow_hw = 0.65
    midi_group_w = w_midi + midi_arrow_gap + 2.0 * midi_arrow_hw
    midi_group_cx = 95.35  # centered cleanly between X_RISER_M (89.4) and right edge (101.3)
    midi_x0 = midi_group_cx - midi_group_w / 2.0
    art.silk_text("MIDI", (midi_x0 + w_midi / 2.0, y_midi), size=midi_sz)
    midi_arrow_x = midi_x0 + w_midi + midi_arrow_gap + midi_arrow_hw
    art.silk_io_arrow(
        (midi_arrow_x, y_midi - 1.25),
        (midi_arrow_x, y_midi + 1.25),
        w=0.34,
        head_len=1.15,
        half_w=midi_arrow_hw,
    )

    # USB outs (OUT jacks J9 at 94.85, 82.1 and J10 at 94.85, 96.3)
    # Upper-right 45-deg OUT arrows point cleanly away from each jack rim
    art.silk_text("USB", (94.85, 75.0), size=1.60)
    art.silk_io_arrow((98.45, 78.50), (100.35, 76.60), head_len=1.25, half_w=0.68)
    art.silk_text("1", (94.85, 89.0), size=2.0)
    art.silk_io_arrow((98.45, 92.70), (100.35, 90.80), head_len=1.25, half_w=0.68)
    art.silk_text("2", (95.5, 103.3), size=2.0)

    # --- Back silkscreen revision mark (unobtrusive, mirrored) ---------------
    art.silk_text_native(
        "MULTI-MIX P7 SIGNAL-FLOW",
        (50.65, 122.0),
        size=1.2,
        thickness=0.20,
        layer=pcbnew.B_SilkS,
        mirror=True,
    )


STACKUP_TMPL = """\t\t(stackup
\t\t\t(layer "F.SilkS"
\t\t\t\t(type "Top Silk Screen")
\t\t\t\t(color "White")
\t\t\t)
\t\t\t(layer "F.Paste"
\t\t\t\t(type "Top Solder Paste")
\t\t\t)
\t\t\t(layer "F.Mask"
\t\t\t\t(type "Top Solder Mask")
\t\t\t\t(color "Black")
\t\t\t\t(thickness 0.01)
\t\t\t)
\t\t\t(layer "F.Cu"
\t\t\t\t(type "copper")
\t\t\t\t(thickness 0.035)
\t\t\t)
\t\t\t(layer "dielectric 1"
\t\t\t\t(type "core")
\t\t\t\t(thickness 1.51)
\t\t\t\t(material "FR4")
\t\t\t\t(epsilon_r 4.5)
\t\t\t\t(loss_tangent 0.02)
\t\t\t)
\t\t\t(layer "B.Cu"
\t\t\t\t(type "copper")
\t\t\t\t(thickness 0.035)
\t\t\t)
\t\t\t(layer "B.Mask"
\t\t\t\t(type "Bottom Solder Mask")
\t\t\t\t(color "Black")
\t\t\t\t(thickness 0.01)
\t\t\t)
\t\t\t(layer "B.Paste"
\t\t\t\t(type "Bottom Solder Paste")
\t\t\t)
\t\t\t(layer "B.SilkS"
\t\t\t\t(type "Bottom Silk Screen")
\t\t\t\t(color "White")
\t\t\t)
\t\t\t(copper_finish "{finish}")
\t\t\t(dielectric_constraints no)
\t\t)
"""


def inject_stackup(pcb_path: pathlib.Path, finish: str):
    txt = pcb_path.read_text()
    # Replace existing stackup if present, otherwise insert right after (setup\n
    if "\t\t(stackup\n" in txt:
        txt = re.sub(
            r'\t\t\(stackup\n.*?\t\t\)\n',
            STACKUP_TMPL.format(finish=finish),
            txt,
            count=1,
            flags=re.S,
        )
    else:
        txt = txt.replace("\t(setup\n", "\t(setup\n" + STACKUP_TMPL.format(finish=finish), 1)
    # Update title block comment/rev
    txt = re.sub(r'\(rev "[^"]*"\)', '(rev "S5/P7")', txt, count=1)
    pcb_path.write_text(txt)


def build(finish: str, apply: bool = False):
    b = pcbnew.LoadBoard(str(SRC))
    # Strip existing silkscreen text and any prior F.Cu / F.Mask / F.SilkS / B.SilkS artwork
    # Keep Edge.Cuts, Dwgs.User (big-knob guides), and every NPTH footprint untouched!
    for d in list(b.GetDrawings()):
        cls = d.GetClass()
        lyr = d.GetLayer()
        if cls in ("PCB_SHAPE", "PCB_TEXT") and lyr in (
            pcbnew.F_Cu,
            pcbnew.F_Mask,
            pcbnew.F_SilkS,
            pcbnew.B_SilkS,
        ):
            b.Remove(d)

    draw_panel(PanelArt(b))

    OUT.mkdir(parents=True, exist_ok=True)
    dst = SRC if apply else OUT / "multi-mix-panel-signal-flow.kicad_pcb"
    b.Save(str(dst))
    inject_stackup(dst, finish)

    pro_src = SRC.with_suffix(".kicad_pro")
    pro = pro_src.read_text()
    # Enforce 1.0 mm copper-to-edge clearance per root AGENTS.md
    pro = re.sub(
        r'"min_copper_edge_clearance":\s*[0-9.]+',
        '"min_copper_edge_clearance": 1.0',
        pro,
    )
    dst.with_suffix(".kicad_pro").write_text(pro)

    return dst


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument(
        "--finish",
        default="ENIG",
        help='KiCad 3D copper finish (e.g. "ENIG" for gold, "HAL lead-free" for silver)',
    )
    ap.add_argument(
        "--apply",
        action="store_true",
        help="Write directly to canonical panels/front-pcb/multi-mix-panel.kicad_pcb",
    )
    a = ap.parse_args()
    out = build(a.finish, a.apply)
    print(out, flush=True)
    os._exit(0)  # avoid pcbnew teardown segfault after Save


if __name__ == "__main__":
    main()
