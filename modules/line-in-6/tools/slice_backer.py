"""Slice the printed backer (panels/backer/line-in-6-backer.stl) as a printability check.

Run from modules/line-in-6:  python3 -B tools/slice_backer.py
Toolpaths go to research/slice/ (never into panels/). Uses the shared OrcaSlicer profile resolver of
mechanical/desk-cable-holder (set ORCA_BBL_PROFILES to an unpacked BBL profile folder if the OS package
ships packed profiles). Writes panels/backer/slice.json.
"""
import hashlib
import json
import os
import re
import subprocess
import sys
from pathlib import Path

MODULE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(MODULE.parents[1] / 'mechanical/desk-cable-holder/tools'))
from orca_profile import profile  # noqa: E402

STL = MODULE / 'panels/backer/line-in-6-backer.stl'
WALLS = 3


def main():
    work = MODULE / 'research/slice'
    work.mkdir(parents=True, exist_ok=True)
    for kind, name in [('machine', 'Bambu Lab P2S 0.4 nozzle'), ('filament', 'Generic PETG @BBL P2S'),
                       ('process', '0.20mm Standard @BBL P2S')]:
        data = profile(kind, name)
        if kind == 'process':
            data.update(curr_bed_type='Textured PEI Plate', enable_support='0', brim_type='no_brim',
                        wall_loops=str(WALLS), sparse_infill_density='25%')
        (work / f'{kind}.json').write_text(json.dumps(data))
    with (work / 'slice.log').open('w') as log:
        subprocess.run([os.environ.get('ORCASLICER', 'orca-slicer'), '--load-settings',
                        f'{work}/machine.json;{work}/process.json', '--load-filaments', str(work / 'filament.json'),
                        '--slice', '0', '--outputdir', str(work), str(STL)],
                       stdout=log, stderr=log, check=True, cwd=work)
    result = json.loads((work / 'result.json').read_text())
    assert result['return_code'] == 0 and len(result['sliced_plates']) == 1, result
    warnings = result['sliced_plates'][0]['warning_message']
    gcode = (work / 'plate_1.gcode').read_text(errors='replace')
    assert '; enable_support = 0' in gcode
    report = {'file': STL.name, 'profile': 'Bambu Lab P2S / 0.4 mm / Generic PETG / textured PEI / 0.20 mm / '
              f'{WALLS} walls / 25% infill / no supports or brim',
              'time': re.search(r'total estimated time: ([^\r\n]+)', gcode)[1],
              'filament_g': float(re.search(r'; filament used \[g\] = ([0-9.]+)', gcode)[1]),
              'plate_warnings': warnings, 'sha256': hashlib.sha256(STL.read_bytes()).hexdigest()}
    (STL.parent / 'slice.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=1))


if __name__ == '__main__':
    main()
