"""Workbench renders of the concept study (tools/build_concepts.py output).

blender -b --python tools/render_concepts.py -- research/concepts research/concepts/renders
"""
import sys
from pathlib import Path

import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index('--') + 1:]
src, out = Path(args[0]), Path(args[1])
out.mkdir(parents=True, exist_ok=True)

COLORS = {
    'panel': (0.10, 0.10, 0.11), 'pcb': (0.08, 0.32, 0.18), 'ic': (0.06, 0.06, 0.07),
    'passive': (0.55, 0.45, 0.30), 'header': (0.12, 0.12, 0.13), 'pin': (0.85, 0.72, 0.35),
    'pad': (0.85, 0.72, 0.35), 'jack-metal': (0.78, 0.79, 0.80), 'jack-ins': (0.92, 0.70, 0.25),
    'plug-body': (0.15, 0.15, 0.16), 'plug-ring': (0.80, 0.80, 0.82), 'plug-cable': (0.20, 0.20, 0.22),
    'pig-cable': (0.25, 0.45, 0.80), 'pig-plug': (0.12, 0.12, 0.13), 'pig-tip': (0.80, 0.80, 0.82),
    'bracket': (0.70, 0.72, 0.74), 'screw': (0.25, 0.26, 0.28), 'print': (0.93, 0.40, 0.10),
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


def render(concept, name, target, direction, scale, skip=(), res=(1400, 1400)):
    scene = setup(res)
    for path in sorted((src / concept).glob('*.stl')):
        if path.stem in skip:
            continue
        bpy.ops.wm.stl_import(filepath=str(path))
        obj = bpy.context.selected_objects[0]
        obj.scale = (0.001,) * 3
        obj.rotation_euler = (1.5707963, 0, 0)      # model Y (up) -> Blender Z
        m = bpy.data.materials.new(path.stem)
        m.diffuse_color = (*COLORS[path.stem], 1)
        obj.data.materials.append(m)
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
    scene.render.filepath = str(out / f'{concept}-{name}.png')
    bpy.ops.render.render(write_still=True)


C = (30.0, 64.0, -15.0)
for c in ('a-brackets', 'b-backer', 'c-cage'):
    render(c, 'rear', C, (-0.75, 0.45, -1.0), 165)
render('a-brackets', 'front', (30, 64, 5), (0.55, 0.35, 1.0), 175)
render('b-backer-noplug', 'rear-open', C, (-0.9, 0.35, -1.0), 165, skip=('pig-cable', 'pig-plug', 'pig-tip'))
render('b-backer-noplug', 'top', (30, 100, -18), (0.0001, 1.0, 0.0), 80,
       skip=('pig-cable', 'pig-plug', 'pig-tip'), res=(1400, 1000))
render('b-backer-noplug', 'side', (30, 64, -18), (-1.0, 0.0, 0.0001), 140, res=(1100, 1400))
