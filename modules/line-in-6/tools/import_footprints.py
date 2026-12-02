"""Import the pinned LINE IN 6 footprints into hardware/LineIn6.pretty (one-time, reviewable).

The library is rebuilt from scratch: footprints no longer listed are removed.

Run from modules/line-in-6 with KiCad's Python (pcbnew 10):
  python3 -B tools/import_footprints.py

Every footprint is a stock KiCad 10 footprint, loaded and saved natively by pcbnew
(no edits). 3D models stay ${KICAD10_3DMODEL_DIR} references; tools/build_layout.py
vendors them into hardware/_kicad_models/ when it places the parts.
hardware/LineIn6.pretty/PROVENANCE.json records source paths and SHA-256.
"""
import hashlib
import json
from pathlib import Path

import pcbnew

MODULE = Path(__file__).resolve().parents[1]
HW = MODULE / 'hardware'
LIBNAME = 'LineIn6'
LIB = HW / f'{LIBNAME}.pretty'
STOCK = Path('/usr/share/kicad/footprints')

STOCK_FOOTPRINTS = [
    ('Package_SO', 'SOIC-8_3.9x4.9mm_P1.27mm'),
    ('Diode_SMD', 'D_SOD-123'),
    ('Resistor_SMD', 'R_0603_1608Metric'),
    ('Resistor_SMD', 'R_1206_3216Metric'),
    ('Capacitor_SMD', 'C_0603_1608Metric'),
    ('Capacitor_SMD', 'C_0805_2012Metric'),
    ('Jumper', 'SolderJumper-2_P1.3mm_Open_RoundedPad1.0x1.5mm'),
    ('Connector_Wire', 'SolderWire-0.5sqmm_1x02_P4.8mm_D0.9mm_OD2.3mm'),
    ('Connector_IDC', 'IDC-Header_2x05_P2.54mm_Vertical'),
    ('Connector_IDC', 'IDC-Header_2x08_P2.54mm_Vertical'),
    ('MountingHole', 'MountingHole_3.2mm_M3'),
]


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def main():
    LIB.mkdir(exist_ok=True)
    for old in LIB.glob('*.kicad_mod'):
        old.unlink()
    record = {'footprints': {}}
    io = pcbnew.PCB_IO_MGR.FindPlugin(pcbnew.PCB_IO_MGR.KICAD_SEXP)
    for lib, name in STOCK_FOOTPRINTS:
        src = STOCK / f'{lib}.pretty' / f'{name}.kicad_mod'
        fp = io.FootprintLoad(str(src.parent), name)
        fp.SetFPID(pcbnew.LIB_ID(LIBNAME, name))
        edits = 'none (native load/save only)'
        if lib == 'Connector_Wire':
            # KiCad 10 ships no 3D model for the SolderWire pads; drop the dangling model reference.
            fp.Models().clear()
            edits = '3D model reference removed (KiCad ships no Connector_Wire model); pads unchanged'
        io.FootprintSave(str(LIB), fp)
        record['footprints'][name] = {'source': str(src), 'source_sha256': sha(src),
                                      'license': 'KiCad library CC-BY-SA-4.0-with-exception',
                                      'edits': edits}
    for name in record['footprints']:
        record['footprints'][name]['output_sha256'] = sha(LIB / f'{name}.kicad_mod')
    (LIB / 'PROVENANCE.json').write_text(json.dumps(record, indent=2) + '\n')
    (HW / 'fp-lib-table').write_text(
        f'(fp_lib_table (version 7) (lib (name "{LIBNAME}") (type "KiCad") (uri "${{KIPRJMOD}}/{LIBNAME}.pretty") '
        f'(options "") (descr "LINE IN 6 pinned footprints; see {LIBNAME}.pretty/PROVENANCE.json")))\n')
    print(json.dumps(sorted(record['footprints']), indent=2))


if __name__ == '__main__':
    main()
