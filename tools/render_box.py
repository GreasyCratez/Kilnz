"""Optional art bake (Blender 5.x): blender -b -P tools/render_box.py -- --page=face|flow|fx1|fx2|fx3|env|lfo|desk [--draft]
after python tools/desk_wood.py. Results are checked in under tools/chassis/; the MPC build never calls Blender. All
geometry, materials and lighting are original. Print, lamps, screen pictures and knob dots are drawn by make_skin.py.
"""
import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import face_geom as G  # noqa: E402
import pages as PG     # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []


def sarg(name, default):
    return next((a.split("=", 1)[1] for a in ARGS if a.startswith("--%s=" % name)), default)


PAGE, DRAFT = sarg("page", "face"), "--draft" in ARGS
OUT = TOOLS / "chassis"
T = math.radians(G.TILT)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.samples = 24 if DRAFT else 220
scene.cycles.use_denoising = True
prefs = bpy.context.preferences.addons["cycles"].preferences
for backend in ("OPTIX", "CUDA", "HIP", "METAL"):
    try:
        prefs.compute_device_type = backend
        prefs.refresh_devices()
        if any(dev.type == backend for dev in prefs.devices):
            for dev in prefs.devices:
                dev.use = dev.type == backend
            scene.cycles.device = "GPU"
            break
    except (TypeError, RuntimeError):
        continue
scene.render.resolution_x, scene.render.resolution_y = G.W, G.H
scene.render.resolution_percentage = 100
scene.render.image_settings.color_mode = "RGB"
scene.world = bpy.data.worlds.new("Soft studio")
scene.world.use_nodes = True
scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.42, 0.43, 0.46, 1)
scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.45
scene.view_settings.view_transform = "Standard"
scene.view_settings.look = "None"


def srgb(c):
    return tuple(((v / 255.0) / 12.92) if v / 255.0 <= 0.04045 else (((v / 255.0) + 0.055) / 1.055) ** 2.4 for v in c)


def material(name, color, metal=0.0, rough=0.4, coat=0.0, spec=None):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*color, 1)
    p.inputs["Metallic"].default_value = metal
    p.inputs["Roughness"].default_value = rough
    if coat:
        p.inputs["Coat Weight"].default_value = coat
        p.inputs["Coat Roughness"].default_value = 0.15
    if spec is not None:
        p.inputs["Specular IOR Level"].default_value = spec
    return m


def grain(mat, scale, strength, dist=0.004):
    nt = mat.node_tree
    n, b = nt.nodes.new("ShaderNodeTexNoise"), nt.nodes.new("ShaderNodeBump")
    n.inputs["Scale"].default_value = scale
    n.inputs["Detail"].default_value = 3
    b.inputs["Strength"].default_value = strength
    b.inputs["Distance"].default_value = dist
    nt.links.new(n.outputs["Fac"], b.inputs["Height"])
    nt.links.new(b.outputs["Normal"], nt.nodes["Principled BSDF"].inputs["Normal"])
    return mat


lid = grain(material("Satin black lid", srgb((30, 32, 36)), 0.35, 0.50, 0.05, 0.35), 90.0, 0.35, 0.002)
shell = grain(material("Dark slate case", srgb((58, 62, 72)), 0.35, 0.45, 0.10), 60.0, 0.30)
cap = grain(material("Slate rubber", srgb((70, 82, 101)), 0.0, 0.55, 0.0, 0.4), 120.0, 0.25, 0.002)
captop = material("Slate rubber top", srgb((62, 72, 90)), 0.0, 0.48, 0.0, 0.4)
grey = grain(material("Light grey knob", srgb((122, 128, 138)), 0.15, 0.52, 0.10), 80.0, 0.2, 0.002)
greytop = material("Light grey top", srgb((140, 146, 156)), 0.2, 0.46, 0.10)
rubber = material("Key rubber", srgb((30, 31, 34)), 0.0, 0.58, 0.0, 0.35)
well = material("Well", (0.003, 0.003, 0.004), 0.0, 0.7)
bezel = material("Screen surround", srgb((48, 52, 60)), 0.2, 0.34, 0.3)
glass = material("Screen glass", srgb((12, 20, 40)), 0.0, 0.10, 0.5, 0.25)
steel = material("Screw", (0.10, 0.10, 0.11), 1.0, 0.42)
lamp = material("Lamp", srgb((118, 112, 108)), 0.0, 0.18, 0.6)
foot = material("Foot", (0.008, 0.008, 0.009), 0.0, 0.6)


def finish(o, name, mat, bevel=0.0, segments=4):
    o.name = name
    o.data.materials.append(mat)
    if bevel:
        mod = o.modifiers.new("Rolled edge", "BEVEL")
        mod.width, mod.segments = bevel, segments
        o.modifiers.new("Machined normals", "WEIGHTED_NORMAL").keep_sharp = True
    return o


def box(name, loc, dims, mat, bevel=0.035, segments=4):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    o = bpy.context.object
    o.dimensions = dims
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(o, name, mat, bevel, segments)


def cyl(name, loc, r, h, mat, bevel=0.012, n=64):
    bpy.ops.mesh.primitive_cylinder_add(vertices=n, radius=r, depth=h, location=loc)
    o = bpy.context.object
    for f in o.data.polygons:
        f.use_smooth = len(f.vertices) == 4
    return finish(o, name, mat, bevel)


def lathe(name, x, y, z0, profile, mat, seg=72, flutes=0, depth=0.0):
    """Turned part; with flutes, the radius is scalloped on every ring but the last (the top stays round)."""
    seg = flutes * 8 if flutes else seg
    bm = bmesh.new()
    loops = []
    for n, (z, r) in enumerate(profile):
        ring = []
        for i in range(seg):
            a = i * math.tau / seg
            k = 1.0 - (depth * max(0.0, math.cos(flutes * a)) ** 3 if flutes and n < len(profile) - 1 else 0.0)
            ring.append(bm.verts.new((r * k * math.cos(a), r * k * math.sin(a), z)))
        loops.append(ring)
    for la, lb in zip(loops, loops[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((la[i], la[j], lb[j], lb[i]))
    bm.faces.new(loops[-1])
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for f in me.polygons:
        f.use_smooth = len(f.vertices) == 4
    me.set_sharp_from_angle(angle=math.radians(42))
    o = bpy.data.objects.new(name, me)
    o.location = (x, y, z0)
    scene.collection.objects.link(o)
    me.materials.append(mat)
    return o


ZT = G.BOX_H


def mx(px):
    return (px - G.W / 2.0) / G.PPI


def my(py):
    """Screen y of a point on the top face -> model y."""
    return (G.H / 2.0 - py) / (G.PPI * math.cos(T))


def lifted(py, h):
    """The face y of something whose top, h inches above the face, is seen at screen y py."""
    return py + h * math.sin(T) * G.PPI


# ---- the desk (tools/desk_wood.py)
wood = bpy.data.materials.new("Butcher block")
wood.use_nodes = True
wn = wood.node_tree
wb = wn.nodes["Principled BSDF"]
wtc, wmp = wn.nodes.new("ShaderNodeTexCoord"), wn.nodes.new("ShaderNodeMapping")
wmp.inputs["Location"].default_value = (0.5, 0.5, 0)
wmp.inputs["Scale"].default_value = (1 / 18.0, 1 / 10.0, 1)
wcol, whgt = wn.nodes.new("ShaderNodeTexImage"), wn.nodes.new("ShaderNodeTexImage")
wcol.image = bpy.data.images.load(str(OUT / "desk_albedo.png"))
whgt.image = bpy.data.images.load(str(OUT / "desk_height.png"))
whgt.image.colorspace_settings.name = "Non-Color"
wbump = wn.nodes.new("ShaderNodeBump")
wbump.inputs["Strength"].default_value = 0.22
wbump.inputs["Distance"].default_value = 0.012
wn.links.new(wtc.outputs["Object"], wmp.inputs["Vector"])
wn.links.new(wmp.outputs["Vector"], wcol.inputs["Vector"])
wn.links.new(wmp.outputs["Vector"], whgt.inputs["Vector"])
wn.links.new(wcol.outputs["Color"], wb.inputs["Base Color"])
wn.links.new(whgt.outputs["Color"], wbump.inputs["Height"])
wn.links.new(wbump.outputs["Normal"], wb.inputs["Normal"])
wb.inputs["Roughness"].default_value = 0.56
wb.inputs["Coat Weight"].default_value = 0.10
bpy.ops.mesh.primitive_plane_add(size=80, location=(0, 0, 0))
bpy.context.object.data.materials.append(wood)


def slab(name, r, z, h, mat, bevel=0.02, seg=4):
    a, b, c, d = r
    return box(name, ((mx(a) + mx(c)) / 2, (my(b) + my(d)) / 2, z + h / 2), (mx(c) - mx(a), my(b) - my(d), h), mat, bevel, seg)


def chassis(name, r):
    """A slate case with a black lid let into its top, on four feet."""
    x0, y0, x1, y1 = r
    slab(name, r, 0.07, ZT - 0.07 - 0.012, shell, 0.07, 6)
    slab(name + " lid", (x0 + 3, y0 + 3, x1 - 3, y1 - 3), ZT - 0.05, 0.05, lid, 0.012, 3)
    for fx in (x0 + 50, x1 - 50):
        for fy in (y0 + 40, y1 - 40):
            cyl("Foot", (mx(fx), my(fy), 0.04), 0.28, 0.09, foot)


def screw(px, py):
    cyl("Screw", (mx(px), my(py), ZT + 0.008), 0.072, 0.02, steel, 0.006, 32)
    cyl("Socket", (mx(px), my(py), ZT + 0.020), 0.030, 0.006, well, 0.0, 6)


def knob(px, py, r, h):
    """A tall rubber cap: a shadow gap, a slightly waisted body, a dished top. (px, py) is where its top is seen."""
    x, y, R = mx(px), my(lifted(py, h)), r / G.PPI
    lathe("Gap", x, y, ZT, [(0, R * 1.10), (0.012, R * 1.08), (0.014, 0.01)], well)
    lathe("Cap", x, y, ZT + 0.012, [(0, R * 1.04), (0.03, R * 1.05), (h * 0.55, R * 0.985), (h - 0.035, R * 0.965), (h - 0.012, R * 0.915), (h - 0.012, R * 0.86)], cap)
    lathe("Top", x, y, ZT, [(h - 0.02, R * 0.90), (h, R * 0.82), (h + 0.002, R * 0.5), (h - 0.002, 0.004)], captop)


def selector(px, py, r, h):
    x, y, R = mx(px), my(lifted(py, h)), r / G.PPI
    lathe("Gap", x, y, ZT, [(0, R * 1.08), (0.012, R * 1.06), (0.014, 0.01)], well)
    lathe("Flange", x, y, ZT + 0.01, [(0, R * 1.03), (0.05, R * 1.02), (0.065, R * 0.94)], grey)
    lathe("Grip", x, y, ZT + 0.05, [(0, R * 0.95), (h - 0.12, R * 0.90), (h - 0.07, R * 0.87), (h - 0.055, R * 0.80)], grey, flutes=16, depth=0.11)
    lathe("Face", x, y, ZT, [(h - 0.03, R * 0.79), (h - 0.008, R * 0.74), (h, R * 0.70), (h - 0.006, R * 0.3), (h - 0.008, 0.004)], greytop)


def key(k, lift=0.085):
    px, py, w, h = k
    r = (px, py + lift * math.sin(T) * G.PPI, px + w, py + h + lift * math.sin(T) * G.PPI)
    slab("Well", (r[0] - 3, r[1] - 3, r[2] + 3, r[3] + 3), ZT - 0.03, 0.036, well, 0.008)
    slab("Key", r, ZT - 0.02, lift + 0.02, rubber, 0.035, 4)


def lamp_dot(px, py, r=6.0):
    x, y, R = mx(px), my(py), r / G.PPI
    lathe("Bezel", x, y, ZT, [(0, R * 1.25), (0.012, R * 1.2), (0.013, R)], well, 32)
    lathe("Lens", x, y, ZT, [(0, R), (0.018, R * 0.9), (0.032, R * 0.55), (0.036, 0.003)], lamp, 32)


def deck(columns):
    chassis("Deck", G.DECK)
    for px, py in ((G.DECK[0] + 10, G.DECK[1] + 10), (G.DECK[2] - 10, G.DECK[1] + 10), (G.DECK[0] + 10, G.DECK[3] - 10), (G.DECK[2] - 10, G.DECK[3] - 10)):
        screw(px, py)
    for c, col in enumerate(columns):
        for r, (kind, _, _) in enumerate(col):
            x, y = G.knob_centre(c, r)
            if kind == "knob":
                knob(x, y, G.DECK_R, G.KNOB_H)
            else:
                key((int(x) - 32, int(y) - 22, 64, 44))


if PAGE != "desk":
    columns = next(cols for n, _, _, cols in PG.PAGES if PG.PLATE[n] == PAGE)
    deck(columns)
    if PAGE == "face":
        chassis("Machine", G.FACE)
        for p in G.SCREWS:
            screw(*p)
        for p in G.FACE_KNOBS:
            knob(p[0], p[1], G.KNOB_R, G.KNOB_H)
        selector(G.SEL[0], G.SEL[1], G.SEL_R, G.SEL_H)
        for k in [G.GEAR, G.ACTIVE] + G.PAGE_KEYS + G.YES_NO + G.ARROWS:
            key(k)
        for p in G.LAMPS:
            lamp_dot(*p)
        for p in G.FILTER_LAMPS:
            lamp_dot(p[0], p[1], 4.6)
        a, b, c, d = G.SCREEN
        slab("Surround", (a, b, c, d), ZT - 0.02, 0.045, bezel, 0.012)
        slab("Glass", G.GLASS, ZT - 0.02, 0.052, glass, 0.004)
    else:
        chassis("Screen case", G.BIG)
        x0, y0, x1, y1 = G.BIG
        for p in ((x0 + 14, y0 + 14), (x1 - 14, y0 + 14), (x0 + 14, y1 - 14), (x1 - 14, y1 - 14)):
            screw(*p)
        slab("Surround", G.BIG_SCREEN, ZT - 0.02, 0.045, bezel, 0.016)
        slab("Glass", G.BIG_GLASS, ZT - 0.02, 0.052, glass, 0.004)


def area(name, loc, power, color, size, height, aim=(0, 0, 1.0)):
    bpy.ops.object.light_add(type="AREA", location=loc)
    ob = bpy.context.object
    ob.name = name
    ob.rotation_euler = (Vector(aim) - ob.location).to_track_quat("-Z", "Y").to_euler()
    ob.data.energy, ob.data.color = power, color
    ob.data.shape, ob.data.size, ob.data.size_y = "RECTANGLE", size, height


area("Key softbox", (-8.5, 6.0, 11), 1900, (1.0, 0.96, 0.90), 7, 5)
area("Front fill", (1.5, -10, 7.0), 560, (1.0, 0.98, 0.95), 12, 3)
area("Right edge", (11, 1, 5.5), 520, (0.84, 0.91, 1.0), 3, 6)
area("Back strip", (0, 11, 6.0), 560, (1.0, 0.92, 0.82), 12, 1.2)

target = Vector((0, 0, ZT))
bpy.ops.object.camera_add(location=target + Vector((0, -math.sin(T) * 30, math.cos(T) * 30)))
cam = bpy.context.object
cam.rotation_euler = (T, 0, 0)
cam.data.type = "ORTHO"
cam.data.ortho_scale = G.W / G.PPI
scene.camera = cam
scene.render.filepath = str(OUT / ("plate_%s.png" % PAGE))
bpy.ops.render.render(write_still=True)
