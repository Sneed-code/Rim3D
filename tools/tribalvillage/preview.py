"""Renders a clan village laid by the tribal village generator (village_cli) in Blender, with its procedural textures.

    python3 tools/tribalvillage/preview.py --village v.json --tex TEXDIR --out shot.png
            [--view aerial|plaza|street|low] [--size 1280x720] [--samples 64]

Runs with Blender's Python (the PyPI `bpy` package, or `blender -b -P preview.py -- ...`). Every piece is a stand-in
shape from its "shape" and "size", textured with its "material" maps from TEXDIR (<Mat>_BaseColor/_Normal/_ORM/_Mask,
box-projected in world space at the material's real tile size) and tinted by the mask's red channel.
"""
import json
import math
import os
import sys

import bpy
from mathutils import Euler, Vector


def tvArgs():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    out = {"village": None, "tex": "", "out": "shot.png", "view": "aerial", "size": "1280x720", "samples": "64"}
    key = None
    for a in argv:
        if a.startswith("--"):
            key = a[2:]
            continue
        if key:
            out[key] = a
            key = None
    return out


A = tvArgs()
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
village = json.load(open(A["village"], encoding="utf-8"))

# Real-world tile sizes (m) per material; overridden by TEXDIR/tile_sizes.json if the texture script writes one.
TILE = {"TV_Thatch": 1.0, "TV_Bamboo": 0.5, "TV_BambooSlat": 1.0, "TV_Mud": 2.0, "TV_CarvedWood": 1.0,
        "TV_WovenMat": 1.0}
ts = os.path.join(A["tex"], "tile_sizes.json")
if os.path.exists(ts):
    TILE.update(json.load(open(ts)))
FLAT = {"Ground": (0.32, 0.24, 0.16, 0.95), "Plant": (0.10, 0.26, 0.06, 0.7), "Water": (0.05, 0.12, 0.12, 0.05),
        "Stone": (0.35, 0.33, 0.30, 0.8)}
MATS = {}


def tvImage(path, colour):
    if not os.path.exists(path):
        return None
    img = bpy.data.images.load(path, check_existing=True)
    img.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    return img


def tvMaterial(name):
    if name in MATS:
        return MATS[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    base = os.path.join(A["tex"], name)
    col = tvImage(base + "_BaseColor.png", True)
    if col is None:
        rgb = FLAT.get(name, (0.5, 0.45, 0.4, 0.8))
        info = nt.nodes.new("ShaderNodeObjectInfo")
        if name in FLAT:
            bsdf.inputs["Base Color"].default_value = (*rgb[:3], 1)
        else:
            nt.links.new(info.outputs["Color"], bsdf.inputs["Base Color"])
        bsdf.inputs["Roughness"].default_value = rgb[3]
        if name == "Water":
            bsdf.inputs["Roughness"].default_value = 0.05
        MATS[name] = m
        return m
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    s = 1.0 / TILE.get(name, 1.0)
    mp.inputs["Scale"].default_value = (s, s, s)
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])

    def tex(img):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = img
        n.projection = "BOX"
        n.projection_blend = 0.15
        nt.links.new(mp.outputs["Vector"], n.inputs["Vector"])
        return n

    c = tex(col)
    mask = tvImage(base + "_Mask.png", False)
    info = nt.nodes.new("ShaderNodeObjectInfo")
    if mask is not None:  # tint = mix(1, objectColour, mask.R)
        mk = tex(mask)
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(mk.outputs["Color"], sep.inputs["Color"])
        mixT = nt.nodes.new("ShaderNodeMix")
        mixT.data_type = "RGBA"
        mixT.inputs["A"].default_value = (1, 1, 1, 1)
        nt.links.new(sep.outputs["Red"], mixT.inputs["Factor"])
        nt.links.new(info.outputs["Color"], mixT.inputs["B"])
        mul = nt.nodes.new("ShaderNodeMix")
        mul.data_type = "RGBA"
        mul.blend_type = "MULTIPLY"
        mul.inputs["Factor"].default_value = 1.0
        nt.links.new(c.outputs["Color"], mul.inputs["A"])
        nt.links.new(mixT.outputs["Result"], mul.inputs["B"])
        nt.links.new(mul.outputs["Result"], bsdf.inputs["Base Color"])
    else:
        nt.links.new(c.outputs["Color"], bsdf.inputs["Base Color"])
    orm = tvImage(base + "_ORM.png", False)
    if orm is not None:
        o = tex(orm)
        sep2 = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(o.outputs["Color"], sep2.inputs["Color"])
        nt.links.new(sep2.outputs["Green"], bsdf.inputs["Roughness"])
        nt.links.new(sep2.outputs["Blue"], bsdf.inputs["Metallic"])
    nrm = tvImage(base + "_Normal.png", False)
    if nrm is not None:
        nn = tex(nrm)
        nm = nt.nodes.new("ShaderNodeNormalMap")
        nt.links.new(nn.outputs["Color"], nm.inputs["Color"])
        nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    MATS[name] = m
    return m


# ---------- unit meshes, origin at the bottom centre, size 1 x 1 x 1 ----------
MESH = {}


def tvMesh(shape):
    if shape in MESH:
        return MESH[shape]
    if shape in ("cylinder", "cylinder_x", "disc"):
        bpy.ops.mesh.primitive_cylinder_add(vertices=20 if shape != "disc" else 40, radius=0.5, depth=1,
                                            location=(0, 0, 0.5))
    elif shape == "cone":
        bpy.ops.mesh.primitive_cone_add(vertices=32, radius1=0.5, depth=1, location=(0, 0, 0.5))
    elif shape == "pyramid":
        bpy.ops.mesh.primitive_cone_add(vertices=4, radius1=math.sqrt(0.5), depth=1, location=(0, 0, 0.5),
                                        rotation=(0, 0, math.pi / 4))
    elif shape == "gable":
        me = bpy.data.meshes.new("gable")
        v = [(-0.5, -0.5, 0), (-0.5, 0.5, 0), (-0.5, 0, 1), (0.5, -0.5, 0), (0.5, 0.5, 0), (0.5, 0, 1)]
        f = [(0, 1, 2), (5, 4, 3), (0, 3, 4, 1), (0, 2, 5, 3), (1, 4, 5, 2)]
        me.from_pydata(v, [], f)
        me.update()
        ob = bpy.data.objects.new("gable_src", me)
        bpy.context.collection.objects.link(ob)
        bpy.context.view_layer.objects.active = ob
    elif shape == "plane":
        bpy.ops.mesh.primitive_plane_add(size=1, location=(0, 0, 0))
    else:
        bpy.ops.mesh.primitive_cube_add(size=1, location=(0, 0, 0.5))
    ob = bpy.context.active_object
    if shape != "gable":
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    me = ob.data
    if shape == "cylinder_x":  # axis along local X, still bottom-centred: rotate about the centre at z 0.5
        import bmesh
        bm = bmesh.new()
        bm.from_mesh(me)
        bmesh.ops.rotate(bm, verts=bm.verts, cent=(0, 0, 0.5), matrix=Euler((0, math.pi / 2, 0)).to_matrix())
        bm.to_mesh(me)
        bm.free()
    for p in me.polygons:
        p.use_smooth = shape in ("cylinder", "cylinder_x", "cone", "disc")
    bpy.data.objects.remove(ob)
    me.name = "unit_" + shape
    MESH[shape] = me
    return me


lo = Vector((1e9, 1e9, 1e9))
hi = Vector((-1e9, -1e9, -1e9))
count = 0
for b in village["buildings"]:
    for p in b["pieces"]:
        if p.get("hp", 1) <= 0:
            continue
        shape = p.get("shape", "box")
        sx, sy, sz = p["size"]
        if shape in ("plane",):
            sz = 1.0
        ob = bpy.data.objects.new(p.get("mesh", "piece"), tvMesh(shape))
        lift = (count % 97) * 0.0004 if shape in ("plane", "disc") else 0.0  # no coplanar overlaps (black in Cycles)
        ob.location = (p["x"], p["y"], p["z"] + lift)
        ob.rotation_euler = (math.radians(p.get("tilt", 0)), 0, math.radians(p.get("yaw", 0)))
        ob.scale = (max(sx, 0.01), max(sy, 0.01), max(sz, 0.01))
        t = p.get("tint", [1, 1, 1])
        ob.color = (t[0], t[1], t[2], 1)
        slot_mat = tvMaterial(p.get("material", "Ground"))
        if not ob.data.materials:
            ob.data.materials.append(None)
        ob.material_slots[0].link = "OBJECT"
        ob.material_slots[0].material = slot_mat
        scene.collection.objects.link(ob)
        count += 1
        for c in (Vector((p["x"] - sx, p["y"] - sx, p["z"])), Vector((p["x"] + sx, p["y"] + sx, p["z"] + sz))):
            lo = Vector((min(lo.x, c.x), min(lo.y, c.y), min(lo.z, c.z)))
            hi = Vector((max(hi.x, c.x), max(hi.y, c.y), max(hi.z, c.z)))
print("pieces drawn", count)

# site bounds from the buildings (not the water strip), then a grassy backdrop and the water carried past the site
lo = Vector((1e9, 1e9, 0))
hi = Vector((-1e9, -1e9, 0))
for b in village["buildings"]:
    if b.get("kind") == "Water" or "originX" not in b:
        continue
    lo.x, lo.y = min(lo.x, b["originX"]), min(lo.y, b.get("originY", 0))
    hi.x, hi.y = max(hi.x, b["originX"] + b.get("width", 0)), max(hi.y, b.get("originY", 0) + b.get("depth", 0))
FLAT["Grass"] = (0.07, 0.13, 0.035, 0.9)
bpy.ops.mesh.primitive_plane_add(size=1, location=((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, -0.03))
g = bpy.context.active_object
g.scale = ((hi.x - lo.x) * 6 + 200, (hi.y - lo.y) * 6 + 200, 1)
g.data.materials.append(tvMaterial("Grass"))
for b in village["buildings"]:
    if b.get("kind") != "Water":
        continue
    for p in b["pieces"]:
        sx, sy = p["size"][0], p["size"][1]
        far = 400.0
        cxw, cyw = p["x"], p["y"]
        if sx >= sy:  # strip along X: extend along X and away from the site in Y
            away = -1 if cyw < (lo.y + hi.y) / 2 else 1
            bpy.ops.mesh.primitive_plane_add(size=1, location=(cxw, cyw + away * (far / 2 - sy / 2), -0.015))
            bpy.context.active_object.scale = (far * 2, far + 0.0, 1)
        else:
            away = -1 if cxw < (lo.x + hi.x) / 2 else 1
            bpy.ops.mesh.primitive_plane_add(size=1, location=(cxw + away * (far / 2 - sx / 2), cyw, -0.015))
            bpy.context.active_object.scale = (far, far * 2, 1)
        bpy.context.active_object.data.materials.append(tvMaterial("Water"))

# ---------- world + light: humid tropical afternoon ----------
world = bpy.data.worlds.new("sky")
scene.world = world
world.use_nodes = True
sky = world.node_tree.nodes.new("ShaderNodeTexSky")
sky.sky_type = "MULTIPLE_SCATTERING" if hasattr(sky, "sky_type") and "MULTIPLE_SCATTERING" in [
    e.identifier for e in sky.bl_rna.properties["sky_type"].enum_items] else sky.sky_type
try:
    sky.sun_elevation = math.radians(38)
    sky.sun_rotation = math.radians(215)
    sky.air_density = 1.2
    sky.aerosol_density = 2.5
except AttributeError:
    pass
world.node_tree.links.new(sky.outputs["Color"], world.node_tree.nodes["Background"].inputs["Color"])
world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.35
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
sun.data.energy = 3.2
sun.data.angle = math.radians(1.5)
sun.rotation_euler = Euler((math.radians(52), 0, math.radians(215 - 180)))
scene.collection.objects.link(sun)

# ---------- camera ----------
cx, cy = (lo.x + hi.x) / 2, (lo.y + hi.y) / 2
span = max(hi.x - lo.x, hi.y - lo.y)
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
scene.collection.objects.link(cam)
scene.camera = cam
view = A["view"]
if view == "aerial":
    eye = Vector((cx + span * 0.62, cy - span * 0.95, span * 0.62))
    look = Vector((cx, cy, 0))
    cam.data.lens = 35
elif view == "low":
    eye = Vector((cx - span * 0.6, cy - span * 0.6, 6))
    look = Vector((cx, cy, 2))
    cam.data.lens = 28
else:  # plaza / street: eye height from the plaza's edge looking across
    plaza, rad = None, 4.0
    for b in village["buildings"]:
        if b.get("kind", "").lower() in ("plaza", "fireground", "danceground"):
            plaza = Vector((b.get("originX", cx) + b.get("width", 0) / 2, b.get("originY", cy) + b.get("depth", 0) / 2, 0))
            rad = min(b.get("width", 8), b.get("depth", 8)) / 2
    plaza = plaza or Vector((cx, cy, 0))
    d = Vector((-1, -1.3, 0)).normalized()
    eye = Vector((plaza.x + d.x * rad * 0.8, plaza.y + d.y * rad * 0.8, 1.7))
    look = Vector((plaza.x - d.x * rad * 2.5, plaza.y - d.y * rad * 2.5, 2.6))
    cam.data.lens = 20
cam.location = eye
cam.rotation_euler = (look - eye).to_track_quat("-Z", "Y").to_euler()

w, h = (int(v) for v in A["size"].split("x"))
scene.render.resolution_x, scene.render.resolution_y = w, h
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = int(A["samples"])
scene.cycles.use_denoising = True
scene.view_settings.view_transform = "AgX"
scene.view_settings.exposure = -2.2
scene.view_settings.look = "AgX - Medium High Contrast" if "AgX - Medium High Contrast" in [
    i.identifier for i in scene.view_settings.bl_rna.properties["look"].enum_items] else "None"
scene.render.filepath = os.path.abspath(A["out"])
bpy.ops.render.render(write_still=True)
print("wrote", A["out"])
