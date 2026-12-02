"""Run native DRC (all severities, refill in memory) and print a compact summary.
Usage: python3 -B tools/drc_summary.py <report.json>"""
import json, subprocess, sys
from collections import Counter
out = sys.argv[1]
subprocess.run(['kicad-cli', 'pcb', 'drc', '--severity-all', '--schematic-parity', '--refill-zones',
                '--format', 'json', '-o', out, str(__import__('pathlib').Path('hardware/line-in-6.kicad_pcb').resolve())], check=True, stdout=subprocess.DEVNULL)
d = json.load(open(out))
v = d['violations']
print('violations', len(v), Counter(x['type'] for x in v))
print('unconnected', len(d['unconnected_items']), 'parity', len(d['schematic_parity']))
for x in v[:int(sys.argv[2]) if len(sys.argv) > 2 else 15]:
    print(' ', x['type'], x['severity'], '|', ' / '.join(i['description'] for i in x['items']))
for x in d['schematic_parity'][:10]:
    print('  parity', x['type'], x['description'], [i['description'] for i in x['items']])
