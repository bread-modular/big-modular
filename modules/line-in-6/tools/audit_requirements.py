"""Write docs/jlcpcb-audit-requirements.json: circuit stress per assembled part for the shared
`assembly.py audit` (docs/research.md section 4). Run from modules/line-in-6: python3 -B tools/audit_requirements.py"""
import json
from pathlib import Path

MODULE = Path(__file__).resolve().parents[1]
RAIL = 12.6        # Eurorack rail, worst case
SWING = 10.5       # NE5532 output swing on +/-11.6 V (after the B5819W)
c = {}


def cap(ref, tol, diel, role, v=RAIL):
    c[ref] = {'kind': 'C', 'tolerance_fraction': tol, 'min_voltage_v': round(v / 0.8, 2), 'operating_voltage_v': v,
              'voltage_derating': 0.8, 'polarity': 'nonpolar', 'dielectrics': diel, 'role': role, 'reviews': {}}


def res(ref, ohms, v, note, derate=0.5):
    p = v * v / ohms
    c[ref] = {'kind': 'R', 'tolerance_fraction': 0.01, 'min_voltage_v': round(v / 0.8, 2), 'operating_voltage_v': v,
              'voltage_derating': 0.8, 'min_power_w': round(p / derate, 5), 'operating_current_a': v / ohms,
              'power_derating': derate, 'note': note, 'reviews': {}}


cap('C1', 0.2, ['X7R', 'X5R'], '+12V bulk after D1 (rail <= 12.6 V)')
cap('C2', 0.2, ['X7R', 'X5R'], '-12V bulk after D2 (rail <= 12.6 V)')
c['D1'] = {'note': 'B5819W +12 V series reverse-polarity diode, <= 112 mA (7 x NE5532 at 16 mA max), '
                   '24 V reverse on a reversed cable (40 V rating)', 'reviews': {}}
c['D2'] = {'note': 'B5819W -12 V series reverse-polarity diode, as D1', 'reviews': {}}
c['J1'] = {'assembly': 'manual', 'reason': 'Shrouded 2x5 IDC box header (Eurorack 10-pin power), THT, hand-soldered'}
c['J2'] = {'assembly': 'manual', 'reason': 'Shrouded 2x8 IDC box header (LINE IN ribbon to the six 1/4 inch jacks), THT, hand-soldered'}
c['J3'] = {'assembly': 'manual', 'reason': 'Shrouded 2x5 IDC box header (LINE OUT ribbon to the two 1/4 inch jacks), THT, hand-soldered'}
for ref, what in (('J701', 'LINE OUT L'), ('J801', 'LINE OUT R')):
    c[ref] = {'assembly': 'manual', 'reason': f'Solder pads for the {what} 3.5 mm patch-cable pigtail (copper only)'}
c['U7'] = {'note': 'NE5532DR SOIC-8 on +/-11.6 V: LINE OUT R (A half) and L (B half) unity-gain buffers', 'reviews': {}}
cap('C706', 0.2, ['X7R', 'X5R'], 'U7 V+ decoupling 100n')
cap('C707', 0.2, ['X7R', 'X5R'], 'U7 V- decoupling 100n')
for m, side in ((7, 'L'), (8, 'R')):
    cap(f'C{m}01', 0.05, ['C0G', 'NP0'], f'LINE OUT {side} RF filter 100p at the follower input (<= 4.2 V)')
    cap(f'C{m}02', 0.2, ['X7R', 'X5R'], f'LINE OUT {side} output DC block 10u: follower DC (<= 4.2 V from a DC-offset '
                                         'Eurorack source x0.327) on one side, 0 V (bleed) on the other')
    res(f'R{m}01', 6.8e4, RAIL, f'LINE OUT {side} divider top 68k: up to a 12.6 V Eurorack source across it')
    res(f'R{m}02', 3.3e4, 4.2, f'LINE OUT {side} divider bottom 33k: <= 12.6 V x 0.327')
    res(f'R{m}03', 1e4, 4.2, f'LINE OUT {side} level resistor 10k behind JP{m}01: <= 4.2 V')
    res(f'R{m}04', 100.0, 2.83, f'LINE OUT {side} build-out 100R 1206. Worst case a shorted output at full level: the '
                                'NE5532 limits to ~40 mA peak, 28 mA / 2.83 V RMS across it = 0.08 W (0.25 W part)')
    res(f'R{m}05', 1e5, 4.2, f'LINE OUT {side} bleed 100k on the jack side of the output cap')
for n in range(1, 7):
    c[f'U{n}'] = {'note': f'NE5532DR SOIC-8 on +/-11.6 V (+/-22 V max supply): IN {n} receiver (A) + gain stage (B)',
                  'reviews': {}}
    for ref, row in ((f'C{n}01', 'hot'), (f'C{n}02', 'cold')):
        cap(ref, 0.2, ['X7R', 'X5R'], f'IN {n} {row} DC block: up to +/-12.6 V DC if a Eurorack signal is wired in')
    cap(f'C{n}03', 0.05, ['C0G', 'NP0'], f'U{n}A feedback 100p (receiver output swing <= rail); C0G for audio linearity')
    cap(f'C{n}04', 0.05, ['C0G', 'NP0'], f'U{n}A (+) leg 100p to GND, matches C{n}03; C0G')
    cap(f'C{n}05', 0.05, ['C0G', 'NP0'], f'U{n}B feedback 100p across RF; C0G')
    cap(f'C{n}06', 0.2, ['X7R', 'X5R'], f'U{n} V+ decoupling 100n')
    cap(f'C{n}07', 0.2, ['X7R', 'X5R'], f'U{n} V- decoupling 100n')
    res(f'R{n}01', 1e6, RAIL, 'tip bleed to GND on the jack side of the coupling cap')
    res(f'R{n}02', 10.0, 0.3, 'jack sleeve to GND (ground-sense input): only the ground-loop voltage between the source '
                              'and the Eurorack GND drops across it (tens of mV; 0.3 V = 9 mW assumed). A signal wired onto '
                              'a sleeve pin would overload it')
    for ref, what in ((f'R{n}03', 'cold input'), (f'R{n}04', 'feedback'), (f'R{n}05', 'hot input'),
                      (f'R{n}06', '(+) leg')):
        res(ref, 1e4, RAIL, f'Difference-amplifier {what} 10k 1 % (CMRR needs matched values); <= 12.6 V across')
    res(f'R{n}07', 1e4, SWING, 'Gain stage RF 10k 1 %; <= output swing across')
    res(f'R{n}08', 3.3e3, round(SWING * 3.3 / 13.3, 2), 'RG1 3.3k behind JP n01: (-) input = out x RG / (RF + RG) <= 2.6 V')
    res(f'R{n}09', 1.5e3, round(SWING * 1.5 / 11.5, 2), 'RG2 1.5k behind JP n02: (-) input <= 1.37 V')
    res(f'R{n}10', 1e3, SWING, 'Output 1k 1206: short to GND 10.5 V / 10.5 mA = 0.11 W (0.25 W part). Internal board '
                                'to modules/multi-mix inputs; not rated for a +/-12 V source on the output')
    c[f'J{n}02'] = {'assembly': 'manual', 'reason': f'Solder pads for the IN {n} 3.5 mm patch-cable pigtail (copper only)'}
(MODULE / 'docs/jlcpcb-audit-requirements.json').write_text(
    json.dumps({'defaults': {}, 'components': dict(sorted(c.items()))}, indent=1) + '\n')
print(len(c), 'entries')
