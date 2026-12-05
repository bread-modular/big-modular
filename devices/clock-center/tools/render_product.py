"""Realistic product renders of the Clock Center (P6, user 2026-11-29: "make the case look solid ... add some nice
modern UI for the screen ... get some realistic UI with different angles"; P7: "not professional ... design inspirations
from Torso S-4": matte black slab, dark keycaps with one light PLAY key, light grey lowercase print, no LEDs).
Blender Cycles, headless:

  python3 -B tools/render_ui.py                         # UI textures first (research/render/ui/)
  blender -b --python tools/render_product.py -- research/render/enclosure research/render/product [view,view]
  python3 -B -c "..."   # README: the docs copies are JPEGs of research/render/product/*.png

Input: the STLs + scene.json from tools/build_enclosure.py (FreeCAD) and the 240 x 240 RGB565 UI screens from
tools/render_ui.py. The keycaps (blank DSA 1u) are modelled here, the UI is an emissive texture on the LCD's active
area. Materials are matte PLA (black case, light grey two-colour printed labels), PBT caps (dark grey, PLAY light grey),
nickel DIN shells, steel screws. Output PNGs go to the second folder (docs/renders keeps JPEG copies: 256 colours would band
the gradients).
"""
import json
import math
import os
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Matrix, Vector

args = sys.argv[sys.argv.index('--') + 1:]
SRC, OUT = Path(args[0]), Path(args[1])
ONLY = set(args[2].split(',')) if len(args) > 2 else set()
DEV = Path(__file__).resolve().parents[1]
UI = DEV / 'research/render/ui'
OUT.mkdir(parents=True, exist_ok=True)
SCENE = json.loads((SRC / 'scene.json').read_text())
W, D, HR, HF = SCENE['box']
MM = 0.001
HDRI = sorted(Path('/usr/share/blender').glob('*/datafiles/studiolights/world/studio.exr'))[-1]


def srgb(h):
    """'#rrggbb' -> linear RGB."""
    c = [int(h[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    return tuple(v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c)


MAT = {   # name -> (base colour, roughness, metallic, extra)
    'case': ('#111112', 0.74, 0.0, {'bump': 0.25}),
    'print': ('#c8c8c2', 0.62, 0.0, {}),
    'cap': ('#232325', 0.62, 0.0, {}),
    'cap_light': ('#c9c9c4', 0.6, 0.0, {}),
    'nickel': ('#c9cbce', 0.28, 1.0, {}),
    'steel_dark': ('#2a2b2d', 0.38, 1.0, {}),
    'steel': ('#a9abaf', 0.32, 1.0, {}),
    'brass': ('#c7a252', 0.35, 1.0, {}),
    'gold': ('#d6ac4e', 0.3, 1.0, {}),
    'black': ('#111214', 0.55, 0.0, {}),
    'plastic_dark': ('#1b1c1f', 0.5, 0.0, {}),
    'stem': ('#7a4a24', 0.45, 0.0, {}),
    'pcb': ('#0f5a2c', 0.45, 0.0, {}),
    'pcb_blue': ('#13306e', 0.45, 0.0, {}),
    'ribbon': ('#b9b9b2', 0.6, 0.0, {}),
    'wire': ('#b5372a', 0.5, 0.0, {}),
    'rubber': ('#0c0c0d', 0.9, 0.0, {}),
    'glass': ('#050506', 0.06, 0.0, {'coat': 1.0}),
    'floor': ('#d7dade', 0.85, 0.0, {}),
}
GROUP_MAT = {
    'base': 'case', 'lid': 'case', 'lid_print': 'print', 'base_print': 'print', 'feet': 'rubber',
    'din_flange': 'nickel', 'din_body': 'nickel', 'din_insert': 'black', 'din_pins': 'gold', 'din_screw': 'steel',
    'din_nut': 'steel', 'lid_screw': 'steel_dark', 'insert': 'brass', 'lid_insert': 'brass', 'screw': 'steel', 'screw_main': 'steel',
    'screw_panel': 'steel', 'screw_top': 'steel', 'usb': 'steel', 'usb_pcb': 'pcb_blue', 'main_pcb': 'pcb',
    'panel_pcb': 'pcb', 'lcd_pcb': 'pcb_blue', 'lcd_glass': 'glass', 'lcd_pins': 'gold', 'pins': 'gold',
    'preci_pins': 'gold', 'preci_socket': 'black', 'preci_header': 'black', 'standoff': 'brass', 'standoffs': 'black',
    'idc': 'black', 'idc_plug': 'plastic_dark', 'ribbon': 'ribbon', 'wire': 'wire', 'smd': 'black', 'smd_usb': 'black',
    'smd_panel': 'black', 'mx': 'plastic_dark', 'mx_stem': 'stem',
}


def material(name, emit=None, strength=0.0, image=None):
    key = f'{name}|{emit}|{strength}|{image}'
    if key in bpy.data.materials:
        return bpy.data.materials[key]
    m = bpy.data.materials.new(key)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes['Principled BSDF']
    col, rough, metal, extra = MAT[name]
    bsdf.inputs['Base Color'].default_value = (*srgb(col), 1)
    bsdf.inputs['Roughness'].default_value = rough
    bsdf.inputs['Metallic'].default_value = metal
    if not metal:
        bsdf.inputs['Specular IOR Level'].default_value = 0.35
    if extra.get('coat'):
        bsdf.inputs['Coat Weight'].default_value = extra['coat']
        bsdf.inputs['Coat Roughness'].default_value = 0.02
    if extra.get('bump'):                                 # fine print texture on the matte PLA
        tex = nt.nodes.new('ShaderNodeTexNoise')
        tex.inputs['Scale'].default_value = 1800.0
        tex.inputs['Detail'].default_value = 2.0
        bump = nt.nodes.new('ShaderNodeBump')
        bump.inputs['Strength'].default_value = extra['bump']
        bump.inputs['Distance'].default_value = 0.00004
        nt.links.new(tex.outputs['Fac'], bump.inputs['Height'])
        nt.links.new(bump.outputs['Normal'], bsdf.inputs['Normal'])
    if emit:
        bsdf.inputs['Emission Color'].default_value = (*srgb(emit), 1)
        bsdf.inputs['Emission Strength'].default_value = strength
    if image:
        img = bpy.data.images.load(str(image))
        tex = nt.nodes.new('ShaderNodeTexImage')
        tex.image = img
        tex.interpolation = 'Closest'
        nt.links.new(tex.outputs['Color'], bsdf.inputs['Emission Color'])
        bsdf.inputs['Base Color'].default_value = (0.0, 0.0, 0.0, 1)
        bsdf.inputs['Emission Strength'].default_value = strength
        bsdf.inputs['Roughness'].default_value = 0.25            # anti-glare film: no mirror of the soft boxes
        bsdf.inputs['Specular IOR Level'].default_value = 0.05
        bsdf.inputs['Coat Weight'].default_value = 0.0
    return m


def setup(res, samples):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    prefs = bpy.context.preferences.addons['cycles'].preferences
    prefs.compute_device_type = 'OPTIX'
    prefs.get_devices()
    for d in prefs.devices:
        d.use = d.type == 'OPTIX'
    sc.cycles.device = 'GPU'
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    sc.cycles.denoiser = 'OPTIX'
    sc.cycles.max_bounces = 8
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.resolution_percentage = 100
    sc.render.film_transparent = False
    sc.view_settings.view_transform = 'AgX'
    sc.view_settings.look = 'AgX - Medium High Contrast'
    sc.view_settings.exposure = 0.0
    sc.render.image_settings.file_format = 'PNG'
    sc.render.image_settings.color_mode = 'RGB'
    w = bpy.data.worlds.new('w')
    sc.world = w
    w.use_nodes = True
    nt = w.node_tree
    env = nt.nodes.new('ShaderNodeTexEnvironment')
    env.image = bpy.data.images.load(str(HDRI))
    mapping = nt.nodes.new('ShaderNodeMapping')
    mapping.inputs['Rotation'].default_value = (0, 0, math.radians(110))
    coord = nt.nodes.new('ShaderNodeTexCoord')
    nt.links.new(coord.outputs['Generated'], mapping.inputs['Vector'])
    nt.links.new(mapping.outputs['Vector'], env.inputs['Vector'])
    bg = nt.nodes['Background']
    bg.inputs['Strength'].default_value = 0.12
    nt.links.new(env.outputs['Color'], bg.inputs['Color'])
    return sc


def area_light(name, loc, target, size, energy, color=(1, 1, 1)):
    ld = bpy.data.lights.new(name, 'AREA')
    ld.shape = 'RECTANGLE'
    ld.size, ld.size_y = size
    ld.energy = energy
    ld.color = color
    ob = bpy.data.objects.new(name, ld)
    bpy.context.collection.objects.link(ob)
    ob.location = Vector(loc) * MM
    ob.rotation_euler = (Vector(target) * MM - ob.location).to_track_quat('-Z', 'Y').to_euler()


def studio():
    cx, cy = W / 2, D / 2
    area_light('key', (cx - 420, -380, 620), (cx, cy, 20), (0.9, 0.6), 14)
    area_light('fill', (cx + 520, -160, 260), (cx, cy, 20), (0.6, 0.6), 5, (0.92, 0.95, 1.0))
    area_light('rim', (cx + 150, D + 520, 420), (cx, cy, 30), (0.8, 0.3), 16, (1.0, 0.97, 0.92))
    # seamless backdrop: floor curving up far behind
    bm = bmesh.new()
    s = 3.0
    prof = [(-s, -1.5, 0.0)] + [(-s, 0.9 + 0.35 * math.sin(a), 0.35 - 0.35 * math.cos(a))
                                for a in [i * math.pi / 2 / 12 for i in range(13)]] + [(-s, 1.25, 1.6)]
    verts = [bm.verts.new((x, y, z)) for x, y, z in prof]
    verts2 = [bm.verts.new((s, y, z)) for x, y, z in prof]
    for i in range(len(prof) - 1):
        bm.faces.new((verts[i], verts[i + 1], verts2[i + 1], verts2[i]))
    me = bpy.data.meshes.new('floor')
    bm.to_mesh(me)
    ob = bpy.data.objects.new('floor', me)
    bpy.context.collection.objects.link(ob)
    ob.location = (cx * MM, cy * MM, -0.0025)   # the case stands on its 2.5 mm rubber feet
    ob.data.materials.append(material('floor'))
    for p in me.polygons:
        p.use_smooth = True


def load(path, mat):
    bpy.ops.wm.stl_import(filepath=str(path))
    ob = bpy.context.selected_objects[0]
    ob.name = path.stem
    ob.scale = (MM, MM, MM)
    ob.data.materials.clear()
    ob.data.materials.append(mat)
    return ob


def keycap(spec, mat):
    """Blank DSA 1u keycap: frustum with rounded edges and a shallow dish, on the switch axis."""
    b, t, h = spec['size_bottom'], 12.7, 6.4
    bm = bmesh.new()
    res = 6
    grid = []
    for k, (z, s) in enumerate(((0.0, b), (h, t))):
        ring = []
        for j in range(res + 1):
            for i in range(res + 1):
                if k == 0 and 0 < i < res and 0 < j < res:
                    continue
                x, y = (i / res - 0.5) * s, (j / res - 0.5) * s
                dz = 0.0
                if k == 1:                                         # spherical dish, 0.5 mm deep
                    r2 = (x * x + y * y) / (t / 2) ** 2
                    dz = -0.5 * max(0.0, 1 - r2)
                ring.append(((i, j), bm.verts.new((x * MM, y * MM, (z + dz) * MM))))
        grid.append(dict(ring))
    bm.verts.ensure_lookup_table()
    top, bot = grid[1], grid[0]
    for j in range(res):
        for i in range(res):
            bm.faces.new((top[(i, j)], top[(i + 1, j)], top[(i + 1, j + 1)], top[(i, j + 1)]))
    edge = [(i, 0) for i in range(res)] + [(res, j) for j in range(res)] + [(i, res) for i in range(res, 0, -1)] + \
           [(0, j) for j in range(res, 0, -1)]
    for a, c in zip(edge, edge[1:] + edge[:1]):
        bm.faces.new((bot[a], bot[c], top[c], top[a]))
    bm.faces.new([bot[e] for e in reversed(edge)])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new('cap')
    bm.to_mesh(me)
    ob = bpy.data.objects.new('cap_' + spec['ref'], me)
    bpy.context.collection.objects.link(ob)
    bev = ob.modifiers.new('bev', 'BEVEL')
    bev.width = 0.9 * MM
    bev.segments = 4
    bev.limit_method = 'ANGLE'
    bev.angle_limit = math.radians(35)
    bev.harden_normals = True
    for p in me.polygons:
        p.use_smooth = True
    x = Vector((1, 0, 0))
    y = Vector(SCENE['lid_up']).normalized()
    z = Vector(SCENE['lid_normal']).normalized()
    m = Matrix((x, y, z)).transposed().to_4x4()
    m.translation = Vector(spec['bottom_centre']) * MM
    ob.matrix_world = m
    ob.data.materials.append(mat)


def lcd(state):
    pts = [Vector(p) * MM + Vector(SCENE['lid_normal']) * 0.00002 for p in SCENE['lcd_active']]
    me = bpy.data.meshes.new('lcd')
    me.from_pydata(pts, [], [(3, 2, 1, 0)])
    uv = me.uv_layers.new()
    loops = me.polygons[0].loop_indices
    coords = {3: (0, 0), 2: (1, 0), 1: (1, 1), 0: (0, 1)}
    for li in loops:
        uv.data[li].uv = coords[me.loops[li].vertex_index]
    ob = bpy.data.objects.new('lcd_ui', me)
    bpy.context.collection.objects.link(ob)
    ob.data.materials.append(material('glass', image=UI / f'{state}@4x.png', strength=2.0))


def camera(loc, target, lens, fstop=None, focus=None):
    cam = bpy.data.cameras.new('cam')
    cam.lens = lens
    cam.clip_start, cam.clip_end = 0.005, 30
    if fstop:
        cam.dof.use_dof = True
        cam.dof.aperture_fstop = fstop
        cam.dof.focus_distance = ((Vector(focus or target) - Vector(loc)) * MM).length
    ob = bpy.data.objects.new('cam', cam)
    bpy.context.collection.objects.link(ob)
    ob.location = Vector(loc) * MM
    ob.rotation_euler = ((Vector(target) - Vector(loc)).normalized()).to_track_quat('-Z', 'Y').to_euler()
    bpy.context.scene.camera = ob


SKIP_GROUPS = ('keycap_', 'lcd_active')
INSIDE_ONLY = ('ribbon', 'wire', 'harness', 'idc_plug', 'smd', 'smd_usb', 'preci', 'standoff', 'screw_main', 'main_pcb',
               'idc')


def render(name, cam, ui='int-playing', res=(1800, 1200), samples=256):
    if ONLY and name not in ONLY:
        return
    if os.environ.get('CC_PREVIEW'):
        res, samples = (res[0] // 2, res[1] // 2), 48
    setup(res, samples)
    studio()
    for stl in sorted(SRC.glob('*.stl')):
        g = stl.stem.split('__')[0]
        if g.startswith(SKIP_GROUPS):
            continue
        key = next((k for k in GROUP_MAT if g == k), None)
        if key is None:
            raise KeyError(g)
        load(stl, material(GROUP_MAT[key]))
    for k in SCENE['keys']:
        keycap(k, material('cap_light' if k.get('cap') == 'light' else 'cap'))
    lcd(ui)
    camera(**cam)
    bpy.context.scene.render.filepath = str(OUT / f'{name}.png')
    bpy.ops.render.render(write_still=True)
    print('wrote', OUT / f'{name}.png')


cx, cy = W / 2, D / 2
lcd_c = [sum(p[i] for p in SCENE['lcd_active']) / 4 for i in range(3)]
pc = SCENE['panel_centre']
VIEWS = {
    'product-hero': (dict(loc=(cx - 250, -260, 250), target=(cx + 8, cy - 2, 18), lens=58), 'int-playing'),
    'product-top': (dict(loc=(cx + 4, cy - 120, 480), target=(cx + 4, cy + 6, 30), lens=62), 'int-playing'),
    'product-screen': (dict(loc=(lcd_c[0] - 20, lcd_c[1] - 110, lcd_c[2] + 80), target=(lcd_c[0] + 34, lcd_c[1] - 4, lcd_c[2]),
                            lens=62, fstop=5.6, focus=lcd_c), 'int-playing'),
    'product-low': (dict(loc=(cx + 270, -290, 85), target=(cx - 8, cy - 5, 20), lens=48), 'usb-locked'),
    'product-rear': (dict(loc=(cx + 230, D + 260, 220), target=(cx - 10, cy + 10, 20), lens=55), 'int-stopped'),
    'product-paused': (dict(loc=(lcd_c[0] + 175, lcd_c[1] - 165, lcd_c[2] + 110), target=(lcd_c[0] + 52, lcd_c[1] - 6, lcd_c[2]),
                            lens=66, fstop=4.0, focus=lcd_c), 'int-paused'),
    'product-side': (dict(loc=(cx - 340, -230, 62), target=(cx - 25, cy + 5, 22), lens=52), 'din-lost'),
}
for name, (cam, ui) in VIEWS.items():
    render(name, cam, ui)

print('PRODUCT_RENDERS_DONE')
