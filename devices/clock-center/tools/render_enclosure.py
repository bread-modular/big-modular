"""Headless technical views of the Clock Center enclosure (Blender workbench, no GUI). P7: no LEDs, the lid screws come
from under the floor (group lid_screw), so the lid-off views keep them. P6: the realistic product
views (UI on the LCD) are tools/render_product.py (Cycles); this script keeps the exploded / inside / harness / USB /
section views. Every label is geometry since P6 (lid_print, base_print), so scene.json carries no text labels.

  blender -b --python devices/clock-center/tools/render_enclosure.py -- \
    devices/clock-center/research/render/enclosure devices/clock-center/research/render/png \
    devices/clock-center/docs/renders

Input: the STLs + scene.json that tools/build_enclosure.py writes. Output: the PNGs below in the second
folder; the ones in DOCS are also written, 256-colour, to the optional third folder (docs/renders).
Labels (key legends, wall and lid print, LCD mock-up) are Blender text. Groups are named '<group>__<wall>'; the socket,
harness and IDC plug of one socket are '<group>__pull' (P4) and are pulled out of the box in the enclosure-harness view.
"""
import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

args = sys.argv[sys.argv.index('--') + 1:]
SRC, OUT = Path(args[0]), Path(args[1])
ONLY = set(args[3].split(',')) if len(args) > 3 else set()   # optional: render only these views (no docs copy)
OUT.mkdir(parents=True, exist_ok=True)
SCENE = json.loads((SRC / 'scene.json').read_text())
W, D, HR, HF = SCENE['box']
MM = 0.001

COL = {
    'base': (0.11, 0.11, 0.12), 'lid': (0.14, 0.14, 0.15), 'feet': (0.05, 0.05, 0.05),
    'lid_print': (0.80, 0.80, 0.77), 'base_print': (0.80, 0.80, 0.77), 'insert': (0.80, 0.66, 0.30),
    'lid_insert': (0.80, 0.66, 0.30),
    'screw_main': (0.62, 0.63, 0.66), 'screw_panel': (0.62, 0.63, 0.66), 'lid_screw': (0.25, 0.25, 0.27),
    'main_pcb': (0.05, 0.33, 0.17), 'panel_pcb': (0.05, 0.33, 0.17),
    'din_flange': (0.70, 0.71, 0.73), 'din_body': (0.08, 0.08, 0.09), 'din_insert': (0.16, 0.16, 0.17),
    'din_pins': (0.80, 0.62, 0.22), 'pins': (0.80, 0.62, 0.22), 'lcd_pins': (0.80, 0.62, 0.22), 'din_screw': (0.55, 0.56, 0.58),
    'din_nut': (0.62, 0.63, 0.66), 'wire': (0.72, 0.22, 0.16),
    'usb': (0.76, 0.77, 0.80), 'idc': (0.09, 0.09, 0.10), 'idc_plug': (0.33, 0.34, 0.36),
    'ribbon': (0.78, 0.78, 0.74), 'smd': (0.10, 0.10, 0.11), 'smd_panel': (0.55, 0.45, 0.30),
    'mx': (0.13, 0.13, 0.14), 'mx_stem': (0.45, 0.27, 0.14), 'standoffs': (0.80, 0.62, 0.22),
    'usb_pcb': (0.10, 0.20, 0.45), 'preci_socket': (0.12, 0.12, 0.13), 'preci_header': (0.20, 0.20, 0.22),
    'standoff': (0.80, 0.66, 0.30), 'screw': (0.62, 0.63, 0.66), 'screw_top': (0.62, 0.63, 0.66),
    'smd_usb': (0.10, 0.10, 0.11), 'preci_pins': (0.85, 0.68, 0.25),
    'lcd_pcb': (0.10, 0.22, 0.55), 'lcd_glass': (0.03, 0.03, 0.04), 'lcd_active': (0.02, 0.06, 0.14),
    'keycap_play': (0.80, 0.80, 0.77), 'keycap_': (0.17, 0.17, 0.18),
}
TEXT_COL = {'ink': (0.10, 0.10, 0.11), 'print': (0.92, 0.92, 0.90), 'lcd': (0.55, 0.92, 1.0)}
LID_GROUPS = ('lid', 'panel_pcb', 'lcd_', 'mx', 'keycap_', 'standoffs', 'smd_panel', 'screw_panel')
USB_GROUPS = ('usb', 'usb_pcb', 'preci_header', 'preci_pins', 'smd_usb', 'screw_top')   # lifted together in the USB-board view


def colour(name):
    name = name.split('__')[0]
    for key, c in COL.items():
        if name == key or (key.endswith('_') and name.startswith(key)):
            return c
    raise KeyError(name)


def setup(res, ortho=False):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sh = sc.display.shading
    sh.light = 'STUDIO'
    sh.color_type = 'MATERIAL'
    sh.show_cavity = True
    sh.cavity_type = 'BOTH'
    sh.show_shadows = not ortho
    sh.shadow_intensity = 0.35
    sh.show_object_outline = True
    sh.object_outline_color = (0.10, 0.11, 0.12)
    sh.show_specular_highlight = True
    sh.background_type = 'WORLD'
    sc.world = bpy.data.worlds.new('bg')
    sc.world.color = (0.90, 0.91, 0.93)
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.resolution_percentage = 100
    sc.render.film_transparent = False
    sc.view_settings.view_transform = 'Standard'
    sc.render.image_settings.file_format = 'PNG'
    sc.render.image_settings.color_mode = 'RGB'
    sc.render.image_settings.compression = 100
    sc.display.render_aa = '16'
    return sc


def material(obj, c):
    m = bpy.data.materials.new(obj.name)
    m.diffuse_color = (*c, 1)
    m.roughness = 0.6
    obj.data.materials.append(m)


def load(path, name, lift=0.0):
    bpy.ops.wm.stl_import(filepath=str(path))
    obj = bpy.context.selected_objects[0]
    obj.name = name
    obj.scale = (MM, MM, MM)
    obj.location.z = lift * MM
    material(obj, colour(name))
    return obj


def label(spec, lift=0.0):
    cu = bpy.data.curves.new('t', type='FONT')
    cu.body = spec['text']
    cu.size = spec['size'] * MM
    cu.align_x, cu.align_y = 'CENTER', 'CENTER'
    cu.extrude = 0.02 * MM
    obj = bpy.data.objects.new('t_' + spec['text'], cu)
    bpy.context.collection.objects.link(obj)
    r, u = Vector(spec['read']).normalized(), Vector(spec['up']).normalized()
    n = r.cross(u).normalized()
    m = Matrix((r, u, n)).transposed().to_4x4()
    m.translation = Vector(spec['at']) * MM + Vector((0, 0, lift * MM))
    obj.matrix_world = m
    mat = bpy.data.materials.new('tm')
    mat.diffuse_color = (*TEXT_COL[spec['color']], 1)
    obj.data.materials.append(mat)
    return obj


def camera(loc, target, lens=50, ortho=None):
    cam = bpy.data.cameras.new('cam')
    if ortho:
        cam.type = 'ORTHO'
        cam.ortho_scale = ortho * MM
    else:
        cam.lens = lens
    cam.clip_start, cam.clip_end = 0.001, 20
    obj = bpy.data.objects.new('cam', cam)
    bpy.context.collection.objects.link(obj)
    obj.location = Vector(loc) * MM
    d = (Vector(target) - Vector(loc)).normalized()
    obj.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    bpy.context.scene.camera = obj


def render(name, loc, target, lens=50, ortho=None, res=(1800, 1000), skip=(), explode=0.0, folder=SRC, labels=True,
           usb_lift=0.0, pull=0.0):
    if ONLY and name not in ONLY:
        return
    setup(res, ortho=bool(ortho))
    for stl in sorted(folder.glob('*.stl')):
        g = stl.stem
        g0 = g.split('__')[0]
        if g0 in skip or any(g0.startswith(s) for s in skip if s.endswith('_')) or ('__' in g and '__walls' in skip):
            continue
        lift = explode if g.startswith(LID_GROUPS) and not g.startswith('lid_screw') else \
            (usb_lift if g in USB_GROUPS else 0.0)   # P7: the lid screws come from under the floor
        if pull and g in ('din_screw__pull', 'din_nut__pull'):
            continue
        obj = load(stl, g, lift)
        if pull and g.endswith('__pull'):        # the socket + its harness + plug, out through the wall hole
            d = Vector(SCENE['pull']['out_dir'])
            obj.location = obj.location + d * pull * MM
    if labels:
        for spec in SCENE['labels']:
            on_lid = spec['color'] in ('ink', 'lcd') or (spec['color'] == 'print' and spec['up'][2] < 0.9)
            if 'lid' in skip and spec['color'] == 'print' and on_lid:
                continue
            label(spec, explode if on_lid else 0.0)
    camera(loc, target, lens, ortho)
    bpy.context.scene.render.filepath = str(OUT / f'{name}.png')
    bpy.ops.render.render(write_still=True)
    print('wrote', OUT / f'{name}.png')


cx = W / 2
# front-left and rear-right 3/4 views between them show all four walls
render('enclosure-exploded', (cx - 300, -330, 470), (cx, D / 2, 50), lens=50, explode=95.0)
render('enclosure-inside', (cx, -250, 420), (cx, D / 2 + 5, 5), lens=45, skip=('lid', 'lid_print', 'lid_insert'), labels=False)
render('enclosure-harness', (cx - 150, -200, 190), (cx - 25, 10, 18), lens=45,
       skip=('lid', 'lid_print', 'lid_insert', 'panel_pcb', 'lcd_', 'mx', 'mx_stem', 'keycap_', 'standoffs',
             'smd_panel', 'screw_panel'), labels=False, pull=75.0)
render('enclosure-lugs', (92, 58, 70), (6, 76, 15), lens=36,
       skip=('lid', 'lid_print', 'lid_insert', 'panel_pcb', 'lcd_', 'mx', 'mx_stem', 'keycap_', 'standoffs',
             'smd_panel', 'screw_panel', 'pins'), labels=False)
render('enclosure-wall-inside', (cx + 20, D / 2 - 10, 120), (cx - 15, 8, 18), lens=35,
       skip=('lid', 'lid_print', 'lid_insert', 'panel_pcb', 'lcd_', 'mx', 'mx_stem', 'keycap_', 'standoffs',
             'smd_panel', 'screw_panel'), labels=False)
uc = SCENE['usb_centre']
render('enclosure-usb', (uc[0] + 70, uc[1] - 95, 80), (uc[0] - 6, uc[1] + 4, 24), lens=40,
       skip=('base', 'base_print', 'lid', 'lid_print', 'lid_insert', 'lid_screw', 'feet', 'panel_pcb', 'lcd_', 'mx', 'mx_stem',
             'keycap_', 'standoffs', 'smd_panel', 'screw_panel', 'ribbon', 'idc_plug', 'insert', '__walls'),
       labels=False, usb_lift=16.0)
render('enclosure-top', (cx, D / 2, 600), (cx, D / 2 + 0.01, 0), ortho=W + 20, res=(1600, 1200))
xs = SCENE['section_x']
render('enclosure-section', (xs + 400, D / 2, 30), (xs, D / 2, 30), ortho=D + 30, res=(1500, 760),
       folder=SRC / 'section', labels=False)

DOCS = ('enclosure-exploded', 'enclosure-harness', 'enclosure-lugs', 'enclosure-wall-inside', 'enclosure-usb', 'enclosure-inside',
        'enclosure-section')
if len(args) > 2 and not ONLY:
    from PIL import Image  # Blender's Python may lack PIL: then copy as is
    dst = Path(args[2])
    dst.mkdir(parents=True, exist_ok=True)
    for name in DOCS:
        Image.open(OUT / f'{name}.png').convert('RGB').quantize(colors=256).save(dst / f'{name}.png', optimize=True)
