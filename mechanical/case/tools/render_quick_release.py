"""Headless previews of the quick-release 70-degree stand via OpenSCAD + Xvfb.

python3 -B mechanical/case/tools/render_quick_release.py \
  mechanical/case/research/quick-release mechanical/case/renders/stands/quick-release

Assembly previews use actual exported solids plus plain display sheets for module faces.
"""
import math
import subprocess
import sys
import tempfile
from pathlib import Path

src = Path(sys.argv[1]).resolve()
out = Path(sys.argv[2]).resolve()
out.mkdir(parents=True, exist_ok=True)

ORANGE = (0.86, 0.34, 0.12)     # stand plates (with integral printed threads)
TEAL = (0.14, 0.56, 0.54)       # permanent cleats (with 45-deg detent pocket)
AMBER = (0.92, 0.62, 0.14)      # 100% 3D-printed thumbscrews
BLUE = (0.31, 0.42, 0.54)       # case side panels
DARK = (0.20, 0.24, 0.29)       # rails & middle frame
GREY = (0.58, 0.63, 0.68)       # bottom plates
SHEET = (0.76, 0.79, 0.82)      # module panel placeholder sheets
STEEL = (0.15, 0.17, 0.20)      # existing M3x8 cleat mounting screws
BRASS = (0.80, 0.65, 0.28)      # existing M3x10 side-panel hex spacers


def color_for(stem):
    if 'stand' in stem:
        return ORANGE
    if 'thumbscrew' in stem:
        return AMBER
    if 'spacer' in stem:
        return BRASS
    if 'cleat' in stem:
        return TEAL
    if 'screw' in stem:
        return STEEL
    if 'side_panel' in stem or stem == 'section-panel':
        return BLUE
    if 'rail' in stem or 'middle_frame' in stem:
        return DARK
    if 'display' in stem:
        return SHEET
    return GREY


def render_scad(name, items, target, eye, size=(1500, 1100)):
    """Render list of (path, rgb, translate_xyz) via OpenSCAD orthographic camera."""
    lines = []
    for path, rgb, offset in items:
        if not path.exists():
            continue
        p = str(path.resolve())
        r, g, b = rgb
        ox, oy, oz = offset
        if (ox, oy, oz) != (0, 0, 0):
            lines.append(f'translate([{ox:.3f},{oy:.3f},{oz:.3f}]) color([{r:.3f},{g:.3f},{b:.3f}]) import("{p}");')
        else:
            lines.append(f'color([{r:.3f},{g:.3f},{b:.3f}]) import("{p}");')

    ex, ey, ez = eye
    tx, ty, tz = target
    cam = f'{ex:.2f},{ey:.2f},{ez:.2f},{tx:.2f},{ty:.2f},{tz:.2f}'
    with tempfile.NamedTemporaryFile('w', suffix='.scad', delete=False) as f:
        f.write('\n'.join(lines) + '\n')
        scad_path = Path(f.name)
    try:
        cmd = [
            'xvfb-run', '-a', 'openscad',
            '--imgsize', f'{size[0]},{size[1]}',
            '--projection=o',
            '--colorscheme=Tomorrow',
            '--camera', cam,
            '-o', str(out / f'{name}.png'),
            str(scad_path),
        ]
        subprocess.run(cmd, check=True)
    finally:
        scad_path.unlink(missing_ok=True)
    print(f'rendered {name}.png', flush=True)


def eye_from_dir(target, direction, distance):
    dx, dy, dz = direction
    mag = math.sqrt(dx * dx + dy * dy + dz * dz)
    return (target[0] + dx / mag * distance,
            target[1] + dy / mag * distance,
            target[2] + dz / mag * distance)


# 1. Double-width (long case) assembly 3/4 view
double_items = [(p, color_for(p.stem), (0, 0, 0)) for p in sorted(src.glob('double-*.stl'))]
target_d = (234, 138, 112)
render_scad('double-assembly', double_items, target_d, eye_from_dir(target_d, (-1.1, -1.35, 0.70), 1520))

# 2. Side elevation (single assembly for clean profile)
single_items = [(p, color_for(p.stem), (0, 0, 0)) for p in sorted(src.glob('single-*.stl'))]
for p in sorted(src.glob('double-display-*-left.stl')):
    single_items.append((p, SHEET, (0, 0, 0)))
target_s = (109, 136, 112)
render_scad('side', single_items, target_s, eye_from_dir(target_s, (-1.0, -0.02, 0.04), 940))

# 3. Loading / quick-release slide-in action (upper double case lifted +65 mm along 70 deg)
ang = math.radians(70.0)
shift_up = (0.0, 65.0 * math.cos(ang), 65.0 * math.sin(ang))
loading_items = []
for p in sorted(src.glob('double-*.stl')):
    stem = p.stem
    # Keep upper printed thumbscrews threaded in the stand; lift upper case + cleats
    is_upper_case = (
        ('upper_' in stem or 'display-upper' in stem)
        and 'thumbscrew' not in stem
    )
    offset = shift_up if is_upper_case else (0, 0, 0)
    loading_items.append((p, color_for(stem), offset))
target_l = (234, 146, 136)
render_scad('loading', loading_items, target_l, eye_from_dir(target_l, (-1.15, -1.25, 0.62), 1720))

# 4. Stand plate inside & outside
render_scad('plate-inside', [(src / 'part-stand-left.stl', ORANGE, (0, 0, 0))],
            (-19, 142, 108), eye_from_dir((-19, 142, 108), (1.0, -0.32, 0.28), 900))
render_scad('plate-outside', [(src / 'part-stand-left.stl', ORANGE, (0, 0, 0))],
            (-19, 142, 108), eye_from_dir((-19, 142, 108), (-1.0, -0.32, 0.28), 900))

# 5. Permanent cleat mounted on side panel (showing clean 45-deg conical detent pocket)
cleat_items = [
    (src / 'part-side-panel-left.stl', BLUE, (0, 0, 0)),
    (src / 'part-cleat.stl', TEAL, (0, 0, 0)),
    (src / 'single-lower_bottom_plate.stl', GREY, (0, 0, 0)),
]
for i in range(2):
    cleat_items.append((src / f'single-lower_left_rail_screw_head_{i}.stl', STEEL, (0, 0, 0)))
for i in range(4):
    cleat_items.append((src / f'single-lower_left_screw_{i}.stl', STEEL, (0, 0, 0)))
render_scad('cleat-detail', cleat_items, (-12, 64, 35),
            eye_from_dir((-12, 64, 35), (-1.0, -0.65, 0.45), 370))

# 6. Cutaway cross-section through the printed thumbscrew + 45-deg detent lock (Y = 64.25 mm)
sec_lines = []
for filename, rgb in (
    ('single-lower_side_panel_left.stl', BLUE),
    ('single-lower_bottom_plate.stl', GREY),
    ('single-lower_cleat_left.stl', TEAL),
    ('single-stand_left.stl', ORANGE),
    ('single-lower_left_thumbscrew.stl', AMBER),
):
    p = src / filename
    if p.exists():
        r, g, b = rgb
        sec_lines.append(
            f'color([{r:.3f},{g:.3f},{b:.3f}]) render() intersection() {{ '
            f'import("{p.resolve()}"); translate([-100, 64.25, -10]) cube([200, 100, 90]); }}'
        )
eye_sec = eye_from_dir((-18, 66, 34), (-0.38, -1.0, 0.25), 185)
cam_sec = f'{eye_sec[0]:.2f},{eye_sec[1]:.2f},{eye_sec[2]:.2f},-18.00,66.00,34.00'
with tempfile.NamedTemporaryFile('w', suffix='.scad', delete=False) as f:
    f.write('\n'.join(sec_lines) + '\n')
    scad_sec = Path(f.name)
try:
    subprocess.run([
        'xvfb-run', '-a', 'openscad',
        '--imgsize', '1500,1100',
        '--projection=o',
        '--colorscheme=Tomorrow',
        '--camera', cam_sec,
        '-o', str(out / 'lock-section.png'),
        str(scad_sec),
    ], check=True)
finally:
    scad_sec.unlink(missing_ok=True)
print('rendered lock-section.png', flush=True)

# 7. Exploded view of one quick-lock joint (left lower) — ONLY 3 PRINTED PARTS!
#    side-panel <- cleat (4x M3x8) <- stand-left (integral thread) <- printed thumbscrew
exp_items = [
    (src / 'part-side-panel-left.stl', BLUE, (22, 0, 0)),
    (src / 'part-cleat.stl', TEAL, (0, 0, 0)),
    (src / 'part-stand-left.stl', ORANGE, (-32, 0, 0)),
    (src / 'single-lower_left_thumbscrew.stl', AMBER, (-68, 0, 0)),
]
for i in range(4):
    exp_items.append((src / f'single-lower_left_screw_{i}.stl', STEEL, (-10, 0, 0)))
render_scad('parts-exploded', exp_items, (-28, 68, 36),
            eye_from_dir((-28, 68, 36), (-0.70, -1.15, 0.45), 470))
