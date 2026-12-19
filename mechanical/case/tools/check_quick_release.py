"""Independent STL/3MF topology, pose and current-output hash checks (stdlib only).

python3 -B mechanical/case/tools/check_quick_release.py
Does not build CAD. Writes print/stands/quick-release/mesh-verification.json only after PASS.
"""
import hashlib
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_angle_joiner as chk

CASE = Path(__file__).resolve().parents[1]
OUT = CASE / 'print' / 'stands' / 'quick-release'


def main():
    (OUT / 'mesh-verification.json').unlink(missing_ok=True)
    report = json.loads((OUT / 'verification.json').read_text())
    assert report['status'] == 'PASS'
    for path, expected in report['export_sha256'].items():
        assert hashlib.sha256((CASE / path).read_bytes()).hexdigest() == expected, path + ' stale output'
    results = {name: chk.check_mesh(name, out=OUT / info['folder'])
               for name, info in report['print'].items()}
    text = json.dumps({'status': 'PASS', 'output_hashes_verified': len(report['export_sha256']),
                       'meshes': results}, indent=2) + '\n'
    (OUT / 'mesh-verification.json').write_text(text)
    print(text)


if __name__ == '__main__':
    main()
