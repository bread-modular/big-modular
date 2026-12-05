"""Workbench renders of the LINE IN 6 assembly (research only).

kicad-cli pcb export glb --force --user-origin 100x50mm --include-tracks --include-pads \
    --include-silkscreen --include-soldermask -o research/assembly/board.glb hardware/line-in-6.kicad_pcb
blender -b --python tools/render_assembly.py -- research/assembly research/assembly/renders

STLs from tools/build_assembly.py (panel frame: X across, Y up, Z out of the front) plus the routed
board GLB, placed with the board frame of docs/geometry.json.
"""
import json
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

args = sys.argv[sys.argv.index('--') + 1:]
src, out = Path(args[0]), Path(args[1])
out.mkdir(parents=True, exist_ok=True)
G = json.loads((Path(__file__).resolve().parents[1] / 'docs/geometry.json').read_text())
BRD = G['board_in_panel_frame_mm']
PT = G['panel_fr4_t_mm']
WB = G['board_mm'][0]

COLORS = {
    'panel': (0.10, 0.10, 0.11), 'jack-metal': (0.78, 0.79, 0.80), 'jack-ins': (0.92, 0.70, 0.25),
    'plug-body': (0.15, 0.15, 0.16), 'plug-ring': (0.80, 0.80, 0.82), 'plug-cable': (0.20, 0.20, 0.22),
    'pig-cable': (0.25, 0.45, 0.80), 'pig-plug': (0.12, 0.12, 0.13), 'pig-tip': (0.80, 0.80, 0.82),
    'screw': (0.25, 0.26, 0.28), 'print': (0.93, 0.40, 0.10), 'idc': (0.20, 0.20, 0.22),
    'ribbon': (0.62, 0.64, 0.68),
}


def setup(res):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    sh = scene.display.shading
    sh.light = 'STUDIO'
    sh.color_type = 'MATERIAL'
    sh.show_cavity = True
    sh.cavity_type = 'BOTH'
    sh.show_shadows = True
    sh.show_object_outline = True
    sh.object_outline_color = (0.12, 0.14, 0.16)
    sh.background_type = 'WORLD'
    scene.world = bpy.data.worlds.new('Background')
    scene.world.color = (0.90, 0.92, 0.94)
    scene.render.resolution_x, scene.render.resolution_y = res
    scene.render.image_settings.file_format = 'PNG'
    scene.view_settings.view_transform = 'Standard'
    return scene


def board():
    """GLB (m; x board x, y = -board y, z above the B face) -> panel frame -> Blender (X, -Z, Y)."""
    before = set(bpy.context.scene.objects)
    bpy.ops.import_scene.gltf(filepath=str(src / 'board.glb'))
    new = [o for o in bpy.context.scene.objects if o not in before]
    tx = BRD['board_B_X'] / 1000
    ty = (BRD['board_gap'] + WB + PT) / 1000
    tz = (G['panel_mm'][1] - BRD['board_Y0']) / 1000
    M = Matrix(((0, 0, -1, tx), (-1, 0, 0, ty), (0, 1, 0, tz), (0, 0, 0, 1)))
    for o in new:
        if o.parent is None:
            o.matrix_world = M @ o.matrix_world
        if o.type == 'MESH':
            for slot in o.material_slots:
                if slot.material:
                    try:
                        c = slot.material.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value
                        slot.material.diffuse_color = c
                    except (KeyError, AttributeError):
                        pass


def render(variant, name, target, direction, scale, skip=(), res=(1400, 1400), with_board=True):
    scene = setup(res)
    for path in sorted((src / variant).glob('*.stl')):
        if path.stem in skip:
            continue
        bpy.ops.wm.stl_import(filepath=str(path))
        obj = bpy.context.selected_objects[0]
        obj.scale = (0.001,) * 3
        obj.rotation_euler = (1.5707963, 0, 0)
        m = bpy.data.materials.new(path.stem)
        m.diffuse_color = (*COLORS[path.stem], 1)
        obj.data.materials.append(m)
    if with_board:
        board()
    cam = bpy.data.objects.new('Camera', bpy.data.cameras.new('Camera'))
    scene.collection.objects.link(cam)
    scene.camera = cam
    t = Vector((target[0], -target[2], target[1])) * 0.001
    d = Vector((direction[0], -direction[2], direction[1])).normalized()
    cam.location = t + d * 1.0
    cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
    cam.data.type = 'ORTHO'
    cam.data.ortho_scale = scale * 0.001
    cam.data.clip_start = 0.01
    cam.data.clip_end = 5
    scene.render.filepath = str(out / f'{name}.png')
    bpy.ops.render.render(write_still=True)


C = (30.0, 64.0, -20.0)
render('plugs', 'rear', C, (-0.75, 0.45, -1.0), 170)
render('plugs', 'front', (30, 64, 5), (0.55, 0.35, 1.0), 175)
render('noplug', 'rear-open', C, (-0.9, 0.35, -1.0), 170, skip=('pig-cable', 'pig-plug', 'pig-tip', 'idc', 'ribbon'))
render('noplug', 'board-face', (55, 64, -23), (-1.0, 0.0, 0.0001), 125, res=(1000, 1400),
       skip=('pig-cable', 'pig-plug', 'pig-tip', 'idc', 'ribbon', 'print', 'jack-metal', 'jack-ins'))
render('noplug', 'top', (30, 100, -22), (0.0001, 1.0, 0.0), 80, skip=('pig-cable', 'pig-plug', 'pig-tip'),
       res=(1400, 1100))
render('noplug', 'side', (30, 64, -22), (1.0, 0.0, 0.0001), 140, res=(1100, 1400), with_board=False,
       skip=('pig-cable', 'pig-plug', 'pig-tip'))
render('noplug', 'backer', (28, 64, -20), (-0.6, 0.5, -1.0), 150, with_board=False,
       skip=('pig-cable', 'pig-plug', 'pig-tip', 'idc', 'ribbon', 'jack-metal', 'jack-ins', 'screw'))
