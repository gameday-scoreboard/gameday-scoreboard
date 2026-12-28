"""The stock car on the NASCAR page, modelled and rendered for painting later.

    blender -b --python-exit-code 3 -P stock_car.py -- <render folder>

A car of our own design, of no real make and with no markings. Each view is
rendered in linear light three times: with black paint, with the body white
and with the trim white. What the paint adds is the difference, so pack.py can
store the car once and the panel can paint it in any two colors. Writes
<view>-rest.npy, -body.npy and -trim.npy, and info.json with where the door
is, for the number. Made with Blender 5.3.
"""
import bpy, bmesh, math, sys, json
from mathutils import Vector
OUT = sys.argv[sys.argv.index("--") + 1]
S = bpy.context.scene
bpy.ops.object.select_all(action="SELECT"); bpy.ops.object.delete()

def mat(name, col, rough=.5, metal=0, spec=.5, emit=None, coat=0):
    m = bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*col, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    b.inputs["Specular IOR Level"].default_value = spec
    b.inputs["Coat Weight"].default_value = coat
    b.inputs["Coat Roughness"].default_value = .08
    if emit:
        b.inputs["Emission Color"].default_value = (*emit, 1); b.inputs["Emission Strength"].default_value = 1
    return m
BODY = mat("body", (0, 0, 0), .45, coat=.6)
TRIM = mat("trim", (0, 0, 0), .45, coat=.6)
GLASS = mat("glass", (.012, .016, .025), .08, spec=.8)
BLACK = mat("black", (.012, .012, .014), .6)
TIRE = mat("tire", (.02, .02, .022), .8)
RIM = mat("rim", (.55, .56, .6), .3, metal=.7)
LAMP = mat("lamp", (.9, .9, .8), .3, emit=(.75, .72, .55))
TAIL = mat("tail", (.6, .02, .02), .3, emit=(.7, .03, .02))

def mesh(name, verts, faces, m, smooth=True, bevel=0, sub=0):
    me = bpy.data.meshes.new(name); me.from_pydata(verts, [], faces); me.update()
    o = bpy.data.objects.new(name, me); S.collection.objects.link(o)
    for x in (m if isinstance(m, list) else [m]): me.materials.append(x)
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    if bevel:
        b = o.modifiers.new("b", "BEVEL"); b.width = bevel; b.segments = 3; b.limit_method = "ANGLE"
    if sub:
        s = o.modifiers.new("s", "SUBSURF"); s.levels = s.render_levels = sub
    if smooth:
        for p in me.polygons: p.use_smooth = True
    return o

def loft(name, stations, m, **k):
    """stations: (x, [(y, z), ...] half profile from bottom centre to top centre)"""
    n = len(stations[0][1]); ring = 2 * n - 2
    v = []
    for x, half in stations:
        full = half + [(-y, z) for y, z in reversed(half[1:-1])]
        v += [(x, y, z) for y, z in full]
    f = []
    for i in range(len(stations) - 1):
        for j in range(ring):
            a, b = i * ring + j, i * ring + (j + 1) % ring
            f.append((a, b, b + ring, a + ring))
    f.append(tuple(range(ring))); f.append(tuple(range((len(stations) - 1) * ring, len(stations) * ring)))
    return mesh(name, v, f, m, **k)

def sec(x, w, zb, zm, zs, zt, crown=.03):
    return (x, [(0, zb), (w * .9, zb), (w, zb + .10), (w * 1.0, zm), (w * .96, zs), (w * .80, zt), (0, zt + crown)])
# x forward. A long low nose, square shoulders, a tall tail.
body = loft("body", [
    sec(-2.46, .92, .30, .55, .90, .99), sec(-2.38, .97, .22, .55, .94, 1.04), sec(-1.90, 1.00, .17, .55, .95, 1.05),
    sec(-1.35, 1.01, .15, .55, .94, 1.03), sec(-.60, .99, .15, .53, .92, 1.00), sec(.30, .99, .15, .52, .91, .99),
    sec(1.00, 1.00, .15, .52, .91, .985), sec(1.45, 1.01, .15, .52, .89, .955), sec(1.95, 1.00, .15, .50, .83, .90),
    sec(2.28, .98, .15, .47, .75, .82), sec(2.44, .94, .16, .44, .66, .73), sec(2.52, .88, .18, .40, .56, .61)], [BODY, TRIM, BLACK, LAMP, TAIL], sub=3)
# arches
for x in (-1.40, 1.42):
    bpy.ops.mesh.primitive_cylinder_add(radius=.415, depth=2.4, location=(x, 0, .34), rotation=(math.pi / 2, 0, 0), vertices=48)
    c = bpy.context.object; c.data.materials.append(BLACK); c.hide_render = True; c.display_type = "WIRE"
    b = body.modifiers.new("arch", "BOOLEAN"); b.object = c; b.operation = "DIFFERENCE"; b.solver = "EXACT"
    bpy.ops.mesh.primitive_cylinder_add(radius=.41, depth=1.35, location=(x, 0, .36), rotation=(math.pi / 2, 0, 0), vertices=32)
    bpy.context.object.data.materials.append(BLACK)
# greenhouse: glass block, painted roof and pillars
def slab(name, base, top, zb, zt, m, **k):
    v = [(x, y, zb) for x, y in base] + [(x, y, zt) for x, y in top]
    n = len(base); f = [tuple(range(n)), tuple(range(n, 2 * n))] + [(i, (i + 1) % n, (i + 1) % n + n, i + n) for i in range(n)]
    return mesh(name, v, f, m, **k)
R = lambda x0, x1, y0, y1: [(x0, -y0), (x1, -y1), (x1, y1), (x0, y0)]
slab("glass", R(-1.70, 1.12, .80, .82), R(-.90, .24, .60, .61), .97, 1.355, GLASS, bevel=.05)
slab("roof", R(-.95, .29, .63, .64), R(-.85, .18, .56, .56), 1.335, 1.40, BODY, bevel=.03)
def bar(a, b, w, m, d=.03):
    a, b = Vector(a), Vector(b); o = bpy.data.curves.new("c", "CURVE"); o.dimensions = "3D"; s = o.splines.new("POLY"); s.points.add(1)
    s.points[0].co = (*a, 1); s.points[1].co = (*b, 1); o.bevel_depth = w; ob = bpy.data.objects.new("bar", o); S.collection.objects.link(ob); o.materials.append(m)
for s in (-1, 1):
    bar((1.10, .82 * s, .97), (.26, .61 * s, 1.36), .036, BODY)      # A pillar
    bar((-.40, .82 * s, .98), (-.40, .61 * s, 1.36), .034, BODY)     # B pillar
    # sail panel behind the side window
    y0, y1 = .835 * s, .62 * s
    mesh("sail", [(-1.78, y0 * .985, .99), (-.98, y0, .99), (-.74, y1, 1.365), (-.95, y1, 1.365)], [(0, 1, 2, 3)], BODY, smooth=False)
# spoiler, splitter, skirts
mesh("spoiler", [(-2.36, -.88, 1.03), (-2.36, .88, 1.03), (-2.47, .86, 1.21), (-2.47, -.86, 1.21)], [(0, 1, 2, 3)], TRIM, smooth=False).modifiers.new("t", "SOLIDIFY").thickness = .025
slab("splitter", R(1.9, 2.66, .98, .72), R(1.9, 2.64, .98, .70), .10, .15, BLACK)
slab("skirt", R(-1.0, 1.0, 1.005, 1.005), R(-1.0, 1.0, 1.005, 1.005), .09, .18, BLACK)
bpy.context.view_layer.objects.active = body; bpy.ops.object.select_all(action="DESELECT"); body.select_set(True)
bpy.ops.object.convert(target="MESH")
for p in body.data.polygons:
    p.use_smooth = True; x, y, z = p.center; y = abs(y)
    wedge = .33 + max(0, x - .95) * .42          # trim: a band along the sill that climbs over the nose
    m = 1 if z < wedge else 0
    if x > 2.28 and .52 < y < .97 and .56 < z < .70: m = 3
    if x > 2.40 and y < .56 and .22 < z < .44: m = 2
    if x < -2.36 and .45 < y and .70 < z < .86: m = 4
    p.material_index = m
# wheels
for x in (-1.40, 1.42):
    for s in (-1, 1):
        e = bpy.data.objects.new("hub", None); S.collection.objects.link(e); e.location = (x, .87 * s, .345)
        def cyl(r, d, y, m, v=48):
            bpy.ops.mesh.primitive_cylinder_add(radius=r, depth=d, location=(0, y * s, 0), rotation=(math.pi / 2, 0, 0), vertices=v)
            o = bpy.context.object; o.data.materials.append(m); o.parent = e; return o
        cyl(.345, .28, 0, TIRE); cyl(.235, .02, .142, RIM); cyl(.20, .02, .150, BLACK)
        for k in range(5):
            bpy.ops.mesh.primitive_cube_add(size=1, location=(0, .163 * s, 0)); o = bpy.context.object
            o.scale = (.075, .02, .42); o.rotation_euler = (0, k * math.pi / 5, 0); o.data.materials.append(RIM); o.parent = e
        cyl(.06, .05, .165, BLACK, 16)
# ground catches the shadow only
bpy.ops.mesh.primitive_plane_add(size=60); g = bpy.context.object; g.is_shadow_catcher = True
# night lights: long soft boxes make the streaks on the paint
def area(loc, look, sx, sy, p, col=(1, 1, 1)):
    l = bpy.data.lights.new("a", "AREA"); l.shape = "RECTANGLE"; l.size = sx; l.size_y = sy; l.energy = p; l.color = col
    o = bpy.data.objects.new("a", l); S.collection.objects.link(o); o.location = loc
    o.rotation_euler = (Vector(look) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
area((.5, -7, 5.5), (0, 0, .5), 8, 1.2, 900, (1, .97, .92))
area((0, 1, 6), (0, 0, .5), 9, 1.0, 500, (.85, .92, 1))
area((-3, 6, 2.5), (0, 0, .7), 5, 1, 500, (.6, .75, 1))
area((8, -3, 2.0), (1.5, 0, .5), 3, 1, 260, (1, .95, .85))
w = bpy.data.worlds.new("w"); S.world = w; w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = (.05, .07, .12, 1); w.node_tree.nodes["Background"].inputs[1].default_value = .6

S.render.engine = "CYCLES"; S.cycles.samples = 64; S.cycles.use_denoising = True; S.render.film_transparent = True
p = bpy.context.preferences.addons["cycles"].preferences
try:
    p.compute_device_type = "OPTIX"; p.get_devices()
    for d in p.devices: d.use = d.type == "OPTIX"
    S.cycles.device = "GPU"
except Exception as e: print("CPU", e)
S.view_settings.view_transform = "Raw"
S.render.image_settings.file_format = "OPEN_EXR"; S.render.image_settings.color_mode = "RGBA"; S.render.image_settings.color_depth = "16"
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); S.collection.objects.link(cam); S.camera = cam

from bpy_extras.object_utils import world_to_camera_view as w2c
VIEWS = {  # eye, look, lens or ortho width, pixels
    "side": ((1.1, -13, 2.6), (0, 0, .66), dict(lens=80), (960, 400)),
    "hero": ((5.6, -5.0, 1.55), (.10, 0, .55), dict(lens=46), (1200, 640)),
}
info = {}
for name, (eye, look, c, px) in VIEWS.items():
    cam.location = eye; cam.rotation_euler = (Vector(look) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
    cam.data.lens = c["lens"]; S.render.resolution_x, S.render.resolution_y = px
    bpy.context.view_layer.update()
    P = lambda q: [w2c(S, cam, Vector(q)).x * px[0], (1 - w2c(S, cam, Vector(q)).y) * px[1]]
    info[name] = dict(door=[P(q) for q in ((-.80, -1.01, .92), (.80, -1.01, .92), (.80, -1.01, .20), (-.80, -1.01, .20))],
                      ground=P((0, -1, 0)), size=px)
    for pas, a, b in (("rest", 0, 0), ("body", 1, 0), ("trim", 0, 1)):
        BODY.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (a, a, a, 1)
        TRIM.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (b, b, b, 1)
        S.render.filepath = f"{OUT}/{name}-{pas}.exr"; bpy.ops.render.render(write_still=True)
import numpy as np, glob
for f in glob.glob(OUT + "/*.exr"):
    i = bpy.data.images.load(f); i.colorspace_settings.name = "Non-Color"; W, H = i.size
    a = np.empty(W * H * 4, np.float32); i.pixels.foreach_get(a); np.save(f[:-4], a.reshape(H, W, 4)[::-1])
json.dump(info, open(f"{OUT}/info.json", "w"))
