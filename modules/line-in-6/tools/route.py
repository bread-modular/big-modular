"""LINE IN 6 R3 routing, drawn by hand in batches (root AGENTS.md: manual, divide and conquer).

Run from modules/line-in-6 with KiCad's Python (pcbnew 10), after tools/build_layout.py:
  python3 -B tools/route.py --upto N

Every track and via below is a path chosen and checked by hand; nothing is searched or
autorouted. The script clears the copper it owns (all tracks, vias and zones), then draws
batches 1..N on hardware/line-in-6.kicad_pcb, refills the zones and saves:

  1  power entry: J1 -> D1 / D2 -> C1 / C2, B feeds along the bottom to the two rail trunks
  2  the six input rows: input vias, receiver, gain stage, decoupling, GND vias, B rail stubs
  3  J2 -> B.Cu input lanes beside the header pins -> row input vias (nested, no crossings)
  4  out bus: each row's 1k -> bus column at the panel edge -> top band -> pigtail pad
  5  line-out group: pigtails -> dividers -> U7 -> output caps -> LO lines -> J3, U7 supplies
  6  rail trunks on B, GND pours on F and B, stitching vias

P3 / R3 board: 44 x 110 mm side board (x = 0 deep edge .. 44 panel edge, y down the panel).
Coordinates are board mm (top-left corner = 0, 0); P(ref, pad) is a pad centre. Back up
the board before a run (cp hardware/line-in-6.kicad_pcb /tmp/...); check with
tools/drc_summary.py and tools/check_board.py after every batch.
"""
import argparse
from pathlib import Path

import pcbnew

MODULE = Path(__file__).resolve().parents[1]
PCB = MODULE / 'hardware/line-in-6.kicad_pcb'
OX, OY = 100.0, 50.0
W, H = 44.0, 110.0
ROW0, PITCH, CHANNELS = 33.4, 12.2, 6
SIG, PWR = 0.25, 0.4
VIA, DRILL = 0.6, 0.3
XP12, XM12 = 25.2, 28.6          # B rail trunks: +12 V under the U left pins, -12 V right of the U
XIN = 14.15                      # row input vias (B lane -> F): sleeve at yc, tip at yc + 2.0
YP12B, YM12B = 101.7, 104.3      # B feeds from the power parts to the trunks


def row_y(n):
    """Channel n row centre: IN1 on top (as tools/build_layout.py)."""
    return ROW0 + (n - 1) * PITCH


def lane(n):
    """B lane X of channel n: (tip, sleeve). IN1 / IN2 go up, IN3..IN6 down; farther rows inner."""
    return {1: (9.95, 9.5), 2: (10.85, 10.4), 3: (12.2, 12.65), 4: (11.3, 11.75),
            5: (10.4, 10.85), 6: (9.5, 9.95)}[n]


def bus(n):
    """Out bus X of channel n (IN1 inner) and its top-band level (IN6 highest)."""
    return round(38.5 + 0.45 * (n - 1), 3), round(12.25 - 0.45 * (n - 1), 3)


class Router:
    def __init__(self, board):
        self.b = board
        self.fps = {fp.GetReference(): fp for fp in board.GetFootprints()}
        self.n_tracks = self.n_vias = 0

    def pad(self, ref, num):
        pads = [p for p in self.fps[ref].Pads() if p.GetNumber() == num]
        assert pads, (ref, num)
        return pads[0]

    def P(self, ref, num):
        v = self.pad(ref, num).GetPosition()
        return (round(pcbnew.ToMM(v.x) - OX, 4), round(pcbnew.ToMM(v.y) - OY, 4))

    def net(self, name):
        n = self.b.FindNet(name)
        if n is None or n.GetNetCode() <= 0:
            n = self.b.FindNet('/' + name)       # local schematic labels carry the root sheet path
        assert n is not None and n.GetNetCode() > 0, name
        return n

    def track(self, net, layer, width, *pts):
        net = self.net(net)
        for a, b in zip(pts, pts[1:]):
            assert a != b, ('zero-length', net.GetNetname(), a)
            t = pcbnew.PCB_TRACK(self.b)
            t.SetStart(pcbnew.VECTOR2I(pcbnew.FromMM(OX + a[0]), pcbnew.FromMM(OY + a[1])))
            t.SetEnd(pcbnew.VECTOR2I(pcbnew.FromMM(OX + b[0]), pcbnew.FromMM(OY + b[1])))
            t.SetWidth(pcbnew.FromMM(width))
            t.SetLayer(layer)
            t.SetNet(net)
            self.b.Add(t)
            t.thisown = 0
            self.n_tracks += 1

    def F(self, net, *pts, w=SIG):
        self.track(net, pcbnew.F_Cu, w, *pts)

    def B(self, net, *pts, w=SIG):
        self.track(net, pcbnew.B_Cu, w, *pts)

    def via(self, net, x, y):
        v = pcbnew.PCB_VIA(self.b)
        v.SetPosition(pcbnew.VECTOR2I(pcbnew.FromMM(OX + x), pcbnew.FromMM(OY + y)))
        v.SetWidth(pcbnew.FromMM(VIA))
        v.SetDrill(pcbnew.FromMM(DRILL))
        v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
        v.SetNet(self.net(net))
        self.b.Add(v)
        v.thisown = 0
        self.n_vias += 1

    def zone(self, net, layer, priority=0):
        z = pcbnew.ZONE(self.b)
        z.SetLayer(layer)
        z.SetNet(self.net(net))
        z.SetAssignedPriority(priority)
        z.SetLocalClearance(pcbnew.FromMM(0.3))
        z.SetMinThickness(pcbnew.FromMM(0.25))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
        z.SetThermalReliefGap(pcbnew.FromMM(0.3))
        z.SetThermalReliefSpokeWidth(pcbnew.FromMM(0.4))
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
        z.SetIsFilled(False)
        poly = z.Outline()
        poly.NewOutline()
        for x, y in ((0, 0), (W, 0), (W, H), (0, H)):
            poly.Append(pcbnew.FromMM(OX + x), pcbnew.FromMM(OY + y))
        self.b.Add(z)
        z.thisown = 0


def batch1_power(r):
    """J1 (pin 1 -12 V on top, +12 V pins 9 / 10 at the bottom) -> D1 / D2 -> C1 / C2 below it.
    +12V_IN on F down the left edge; -12V_IN on B down the left edge to a via beside D2.
    +12 V via under D1 / C1 -> B feed Y 100.5 to the +12 V trunk; -12 V via under D2 / C2 -> B feed
    Y 104.3 to the -12 V trunk (the trunk X order keeps the two feeds from crossing)."""
    P = r.P
    p1, p2, p9, p10 = P('J1', '1'), P('J1', '2'), P('J1', '9'), P('J1', '10')
    r.F('+12V_IN', p10, p9, (2.35, p9[1] + 2.4), P('D1', '2'), w=PWR)
    r.F('-12V_IN', p2, p1, w=PWR)
    r.B('-12V_IN', p1, (2.6, p1[1] + 2.15), (2.6, 100.5), w=PWR)
    r.via('-12V_IN', 2.6, 100.5)
    r.F('-12V_IN', (2.6, 100.5), P('D2', '1'), w=PWR)
    r.F('+12V', P('D1', '1'), P('C1', '1'), w=PWR)
    r.F('+12V', (6.8, 98.6), (6.8, YP12B), w=PWR)
    r.via('+12V', 6.8, YP12B)
    r.B('+12V', (6.8, YP12B), (XP12, YP12B), w=PWR)
    r.F('-12V', P('D2', '2'), (6.8, 103.4), P('C2', '2'), w=PWR)
    r.F('-12V', (6.8, 103.4), (6.8, YM12B), w=PWR)
    r.via('-12V', 6.8, YM12B)
    r.B('-12V', (6.8, YM12B), (XM12, YM12B), w=PWR)
    for ref, pad, v in (('C1', '2', (10.9, 99.4)), ('C2', '1', (10.9, 102.4))):
        r.F('GND', P(ref, pad), v)
        r.via('GND', *v)


def channel(r, n):
    """One input row, centre yc. Pad positions come from the board."""
    yc = row_y(n)
    P = lambda ref, pad: r.P(ref.format(n=n), pad)
    N = lambda name: name.format(n=n)
    o = lambda dx, dy: (round(dx, 3), round(yc + dy, 3))
    # Inputs: vias from the B lane -> coupling caps, bleed / sense resistors beside them.
    sv, tv = o(XIN, 0.0), o(XIN, 2.0)
    r.via(N('IN{n}_SLV'), *sv)
    r.F(N('IN{n}_SLV'), P('R{n}02', '1'), sv, P('C{n}02', '1'))
    r.via(N('IN{n}_TIP'), *tv)
    r.F(N('IN{n}_TIP'), P('R{n}01', '1'), tv, P('C{n}01', '1'))
    for ref, pad, v in (('R{n}02', '2', o(13.7, -3.8)), ('R{n}01', '2', o(13.7, 5.8))):
        r.F('GND', P(ref, pad), v)
        r.via('GND', *v)
    r.F(N('ACC{n}'), P('C{n}02', '2'), P('R{n}03', '1'))
    r.F(N('ACH{n}'), P('C{n}01', '2'), P('R{n}05', '1'))
    # Receiver (-): R03 -> pin 2, with R04 / C03 straight above R03's right pad.
    u = {k: P('U{n}', k) for k in '12345678'}
    r3 = P('R{n}03', '2')
    r.F(N('NIA{n}'), r3, o(21.3, u['2'][1] - yc), u['2'])
    r.F(N('NIA{n}'), r3, (20.5, r3[1] - 0.6), P('R{n}04', '1'), P('C{n}03', '1'))
    r.F(N('BAL{n}'), P('C{n}03', '2'), P('R{n}04', '2'), o(22.8, u['1'][1] - yc), u['1'])
    # Receiver (+): R05 -> pin 3 past pin 4, R06 / C04 to GND below.
    r5 = P('R{n}05', '2')
    r.F(N('PIA{n}'), r5, o(21.6, 2.54), o(22.6, 1.54), o(22.6, u['3'][1] - yc), u['3'])
    r.F(N('PIA{n}'), o(21.6, 2.54), o(22.15, 3.1), P('R{n}06', '1'), P('C{n}04', '1'))
    gv = o(22.95, 6.5)
    r.F('GND', P('R{n}06', '2'), gv, P('C{n}04', '2'))
    r.via('GND', *gv)
    # Supplies: pin 4 -> C07 -> via -> B stub to the -12 V trunk; pin 8 -> C06 -> via -> +12 V trunk.
    c7m, c7g = P('C{n}07', '2'), P('C{n}07', '1')
    mv = o(26.0, 4.85)
    r.F('-12V', u['4'], o(25.3, u['4'][1] - yc), c7m, mv, w=PWR)
    r.via('-12V', *mv)
    r.B('-12V', mv, o(26.6, 5.45), o(XM12, 5.45), w=PWR)
    r.F('GND', c7g, o(27.6, 4.6))
    r.via('GND', *o(27.6, 4.6))
    c6p, c6g = P('C{n}06', '1'), P('C{n}06', '2')
    pv = o(27.6, -4.85)
    r.F('+12V', u['8'], (c6p[0], u['8'][1]), c6p, pv, w=PWR)
    r.via('+12V', *pv)
    r.B('+12V', pv, o(XP12, -4.85), w=PWR)
    r.F('GND', c6g, o(30.4, -4.85))
    r.via('GND', *o(30.4, -4.85))
    # Receiver out (pin 1) -> under the body -> gain stage (+) pin 5.
    r.F(N('BAL{n}'), u['1'], (u['1'][0] + 1.475, u['1'][1]), (u['5'][0] - 1.475, u['5'][1]), u['5'])
    # Gain stage: pin 6 -> RF / CF / RG1 / RG2; pin 7 -> RF / CF -> 1k.
    rf1, rf2, cf1, cf2 = P('R{n}07', '1'), P('R{n}07', '2'), P('C{n}05', '1'), P('C{n}05', '2')
    g1, g2 = P('R{n}08', '1'), P('R{n}09', '1')
    r.F(N('NIB{n}'), u['6'], (rf1[0], u['6'][1]), rf1, cf1)
    r.F(N('NIB{n}'), rf1, o(g1[0], 1.9), g1, g2)
    r10 = P('R{n}10', '1')
    r.F(N('AMP{n}'), u['7'], (rf2[0], u['7'][1]), rf2, cf2, (cf2[0], r10[1] + 0.6), r10)
    r.F(N('GJ{n}A'), P('R{n}08', '2'), P('JP{n}01', '1'))
    r.F(N('GJ{n}B'), P('R{n}09', '2'), P('JP{n}02', '1'))
    jv = o(37.45, 4.3)
    r.F('GND', P('JP{n}01', '2'), jv, P('JP{n}02', '2'))
    r.via('GND', *jv)


def batch3_lane(r):
    """J2 (pin 2n-1 tip at X 4.75, pin 2n sleeve at X 7.29, IN1 on top) -> B lanes beside
    the header pins (X 9.5..12.65, clear of the J2 GND pins for the pour). IN1 / IN2 go up (sleeve inner), IN3..IN6 down (tip inner); farther rows inner.
    Each tip leaves its pin between the sleeve pins (Y + 1.27)."""
    for n in range(1, CHANNELS + 1):
        yc = row_y(n)
        xt, xs = lane(n)
        pt_, ps = r.P('J2', str(2 * n - 1)), r.P('J2', str(2 * n))
        ty = round(pt_[1] + 1.27, 3)
        r.B(f'IN{n}_TIP', pt_, (6.02, ty), (xt, ty), (xt, yc + 2.0), (XIN, yc + 2.0))
        r.B(f'IN{n}_SLV', ps, (xs, ps[1]), (xs, yc), (XIN, yc))
    # J2 GND pins 13..16: the lanes box them in on B, so tie them on both layers.
    g13, g14, g15, g16 = (r.P('J2', k) for k in ('13', '14', '15', '16'))
    for layer in (r.F, r.B):
        layer('GND', g15, g13, g14, g16, g15, w=PWR)


def batch4_bus(r):
    """Each row's 1k (pad 2) -> its bus column -> top band level -> pigtail pad 1 (signal)."""
    for n in range(1, CHANNELS + 1):
        xb, lv = bus(n)
        o, pg = r.P(f'R{n}10', '2'), r.P(f'J{n}02', '1')
        r.F(f'OUT{n}', o, (xb, o[1]), (xb, lv), (pg[0], lv), pg)


def batch5_line_out(r):
    """U7 group (rot 180: L half on the left column, R half on the right). Pigtail L / R pads -> 68k
    dividers left / right of U7 -> (+) pins; follower outputs -> 10u -> 100R -> J3 (pin 3 L entered
    between the pin rows at Y 19.915, pin 7 R along Y 27.535 under the group). Supplies from the
    trunks: +12 V via below pin 8, -12 V via right of C707."""
    P = r.P
    u = {k: P('U7', k) for k in '12345678'}
    # Inputs.
    r.F('LOL_IN', P('J701', '1'), (2.9, 15.0), P('R701', '1'))
    r.F('LOR_IN', P('J801', '1'), (6.3, 13.4), (29.4, 13.4), P('R801', '1'))
    # L divider -> pin 5.
    r.F('LDIVL', P('R701', '2'), P('R702', '1'), P('R703', '1'), (19.6, 16.475), (21.0, 17.875), (21.6, 18.495), u['5'])
    r.F('LDIVL', (15.75, 15.0), P('C701', '1'))
    r.F('LJL', P('R703', '2'), P('JP701', '1'))
    # R divider -> pin 3.
    r.F('LDIVR', P('R801', '2'), P('R802', '1'), P('R803', '1'))
    r.F('LDIVR', (32.75, 14.2), P('C801', '1'))
    r.F('LDIVR', P('R801', '2'), (31.2, 15.6), (30.2, 15.6), (30.2, 19.2), (29.635, 19.765), u['3'])
    r.F('LJR', P('R803', '2'), P('JP801', '1'))
    # GND vias of the divider legs and jumpers.
    for ref, pad, via in (('R702', '2', (19.3, 15.0)), ('C701', '2', (15.75, 19.4)), ('JP701', '2', (15.9, 22.3)),
                          ('R802', '2', (36.4, 14.2)), ('C801', '2', (32.75, 18.4)), ('JP801', '2', (34.5, 22.3)),
                          ('R705', '2', (21.3, 26.2)), ('R805', '2', (33.6, 26.9)), ('C707', '1', (24.2, 16.4)),
                          ('C706', '2', (26.2, 23.4))):
        r.F('GND', P(ref, pad), via)
        r.via('GND', *via)
    # Followers and outputs.
    r.F('LAMPL', u['7'], u['6'])
    r.F('LAMPL', u['7'], P('C702', '1'))
    r.F('LACL', P('C702', '2'), P('R705', '1'))
    r.F('LACL', P('C702', '2'), (18.4, 23.15), P('R704', '1'))
    r.F('LOL_OUT', P('R704', '2'), (13.6, 23.3), (12.4, 19.915), (6.02, 19.915), P('J3', '3'))
    r.F('GND', P('J3', '4'), P('J3', '6'), P('J3', '8'))          # feeds the F pour round the J3 GND pins
    r.F('LAMPR', u['1'], u['2'])
    r.F('LAMPR', u['1'], P('C802', '1'))
    r.F('LACR', P('C802', '2'), (31.95, 23.4), (33.6, 23.4), P('R805', '1'))
    r.F('LACR', (31.95, 23.4), (31.0, 24.35), P('R804', '1'))
    r.F('LOR_OUT', P('R804', '2'), (25.1, 27.535), (6.02, 27.535), P('J3', '7'))
    # Supplies.
    r.via('-12V', 28.2, 16.4)
    r.F('-12V', P('C707', '2'), (28.2, 16.4), (28.2, 18.1), (27.9, 18.495), u['4'], w=PWR)
    r.B('-12V', (28.2, 16.4), (XM12, 16.8), w=PWR)
    r.via('+12V', XP12, 25.6)
    r.F('+12V', (XP12, 25.6), (24.3, 24.7), P('C706', '1'), (23.825, 22.7), (23.5, u['8'][1]), u['8'], w=PWR)


# GND stitching vias tying the F pour to the B plane (checked against every pad / track).
STITCH = []


def batch6_trunks_pours(r):
    r.B('+12V', (XP12, 25.6), (XP12, YP12B), w=PWR)
    r.B('-12V', (XM12, 16.8), (XM12, YM12B), w=PWR)
    for x, y in STITCH:
        r.via('GND', x, y)
    r.zone('GND', pcbnew.F_Cu)
    r.zone('GND', pcbnew.B_Cu)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--upto', type=int, default=6)
    args = ap.parse_args()
    board = pcbnew.LoadBoard(str(PCB))
    for item in list(board.GetTracks()):
        board.Delete(item)
    for z in list(board.Zones()):
        board.Delete(z)
    r = Router(board)
    steps = [lambda: batch1_power(r), lambda: [channel(r, n) for n in range(1, CHANNELS + 1)],
             lambda: batch3_lane(r), lambda: batch4_bus(r), lambda: batch5_line_out(r),
             lambda: batch6_trunks_pours(r)]
    for step in steps[:args.upto]:
        step()
    filler = pcbnew.ZONE_FILLER(board)
    filler.Fill(board.Zones())
    pcbnew.SaveBoard(str(PCB), board)
    pcbnew.SaveBoard(str(PCB), pcbnew.LoadBoard(str(PCB)))
    print(f'batches 1..{args.upto}: {r.n_tracks} track segments, {r.n_vias} vias')


if __name__ == '__main__':
    main()
