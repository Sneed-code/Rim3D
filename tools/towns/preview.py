"""Pictures of a faction's town (docs/design/faction-towns.md), in Blender (Cycles, CPU).

  ./build/townplan ClanFierce 5 --tier 1 --json > plan.json
  python3 tools/towns/preview.py plan.json out.jpg --kit <kit.py's out> --sheets <sheets> --scans <scans> --eye X Y Z --look X Y Z

Everything stands where the game's own rules put it, in the kit's own models; walls are the game's thin ones. East is to the
left when one looks north, as in the game. Things that have a model of their own in the game and none here (campfires,
torches, turrets) are plain stand-ins, and plants are Poly Haven's. Only a preview: nothing in the game reads it.
"""
import argparse
import json
import math
import os
import random

import bpy
import numpy as np
from mathutils import Vector

P = argparse.ArgumentParser()
P.add_argument("plan")
P.add_argument("out")
for a in ("--kit", "--sheets", "--scans"):
    P.add_argument(a, required=True)
P.add_argument("--eye", type=float, nargs=3)
P.add_argument("--look", type=float, nargs=3)
P.add_argument("--lens", type=float, default=24)
P.add_argument("--size", default="1280x720")
P.add_argument("--samples", type=int, default=48)
P.add_argument("--sky", default="kloofendal_48d_partly_cloudy_puresky")
P.add_argument("--turn", type=float, default=0)
P.add_argument("--light", type=float, default=1.0)
P.add_argument("--exposure", type=float, default=0.0)
P.add_argument("--glow", type=float, default=3.0)
P.add_argument("--plants", type=float, default=1.0)
A = P.parse_args()
D = json.load(open(A.plan))
N = D["size"][0]
CLAN = D["style"].startswith("Clan")
bpy.ops.wm.read_factory_settings(use_empty=True)
SC = bpy.context.scene
COL = SC.collection


# ---- materials ----
def pictures(name, base, normal, arm, metres=None, tint=(1, 1, 1)):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    t = m.node_tree
    p = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")

    def tex(path, data):
        n = t.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(path, check_existing=True)
        if data:
            n.image.colorspace_settings.name = "Non-Color"
        if metres:  # laid over the world
            g, s = t.nodes.new("ShaderNodeNewGeometry"), t.nodes.new("ShaderNodeVectorMath")
            s.operation = "SCALE"
            s.inputs["Scale"].default_value = 1 / metres
            t.links.new(g.outputs["Position"], s.inputs[0])
            t.links.new(s.outputs[0], n.inputs[0])
            n.projection, n.projection_blend = "BOX", 0.1
        return n.outputs[0]
    c = tex(base, False)
    if tint != (1, 1, 1):
        x = t.nodes.new("ShaderNodeMix")
        x.data_type, x.blend_type = "RGBA", "MULTIPLY"
        x.inputs[0].default_value = 1
        x.inputs[7].default_value = (*tint, 1)
        t.links.new(c, x.inputs[6])
        c = x.outputs[2]
    t.links.new(c, p.inputs["Base Color"])
    o = t.nodes.new("ShaderNodeSeparateColor")
    t.links.new(tex(arm, True), o.inputs[0])
    t.links.new(o.outputs[1], p.inputs["Roughness"])
    t.links.new(o.outputs[2], p.inputs["Metallic"])
    nm = t.nodes.new("ShaderNodeNormalMap")
    t.links.new(tex(normal, True), nm.inputs["Color"])
    t.links.new(nm.outputs[0], p.inputs["Normal"])
    return m


SHEETS = {}


def sheet(name):
    if name not in SHEETS:
        if name.endswith("_Glow"):
            m = bpy.data.materials.new(name)
            m.use_nodes = True
            p = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
            col = (1.0, 0.33, 0.07, 1) if "Fire" in name else (1.0, 0.62, 0.28, 1)
            p.inputs["Base Color"].default_value = col
            p.inputs["Emission Color"].default_value = col
            p.inputs["Emission Strength"].default_value = A.glow * (3 if "Fire" in name else 1)
            SHEETS[name] = m
        else:
            f = os.path.join(A.sheets, f"T_{name}_")
            SHEETS[name] = pictures(name, f + "BaseColor.png", f + "Normal.png", f + "ORM.png")
    return SHEETS[name]


def scan(name, metres, tint=(1, 1, 1)):
    f = os.path.join(A.scans, "t", name)
    return pictures(name + str(tint), f + "_Diffuse.jpg", f + "_nor_gl.jpg", f + "_arm.jpg", metres, tint)


# ---- the kit's models, each once ----
MODELS = {}


def model(name):
    if name not in MODELS:
        path = os.path.join(A.kit, name, name + ".glb")
        if not os.path.exists(path):
            MODELS[name] = None
            return None
        had = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=path)
        new = [o for o in bpy.data.objects if o not in had]
        me = next(o.data for o in new if o.type == "MESH")
        me.transform(next(o for o in new if o.type == "MESH").matrix_world)
        for o in new:
            bpy.data.objects.remove(o)
        for i, m in enumerate(me.materials):
            me.materials[i] = sheet(m.name.split(".")[0])
        MODELS[name] = me
    return MODELS[name]


def put(me, x, y, z=0.0, yaw=0.0, scale=1.0, tall=1.0):
    """East is left: the picture is mirrored once, here."""
    o = bpy.data.objects.new(me.name, me)
    o.location = (-x, y, z)
    o.rotation_euler = (0, 0, math.radians(-yaw))
    o.scale = (scale, scale, scale * tall)
    COL.objects.link(o)
    return o


for mesh, x, y, z, yaw, scale, tall in D["dress"]:
    me = model(mesh)
    if me is not None:
        put(me, x, y, z, yaw, scale, tall)
    else:
        print("NO MODEL", mesh)


# ---- walls, floors, doors, as the game draws them ----
def cube(lo, hi, material):
    x0, x1 = -hi[0], -lo[0]
    v = [(x, y, z) for x in (x0, x1) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])]
    me = bpy.data.meshes.new("cube")
    me.from_pydata(v, [], [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)])
    me.materials.append(material)
    o = bpy.data.objects.new("cube", me)
    COL.objects.link(o)


G = D["ground"]
WALLS = {"TW_WallMud": "TN_Mud", "TW_WallMat": "TN_Mat", "TW_WallBamboo": "TN_Cane", "TW_WallScrap": "TN_Iron", "TW_WallContainer": "TN_Box", "TW_WallPlank": "TN_Wood", "TW_WallConcord": "TN_White",
         "TW_Palisade": "TN_Bark", "TW_RampartScrap": "TN_Rust", "TW_RampartConcord": "TN_Concrete"}


def cell(x, y):
    return G[y][x] if 0 <= x < N and 0 <= y < N else " "


WORLD = {}
for y in range(N):
    for x in range(N):
        w = D["walls"][y * N + x]
        if w:
            s = WALLS[w]
            if s not in WORLD:
                f = os.path.join(A.sheets, f"T_{s}_")
                WORLD[s] = pictures("wall" + s, f + "BaseColor.png", f + "Normal.png", f + "ORM.png", 2.0)
            same = "=" if G[y][x] == "=" else "#+"
            h = 0.1
            cube((x + 0.5 - h, y + 0.5 - h, 0), (x + 0.5 + h, y + 0.5 + h, 2.98), WORLD[s])
            for dx, dy in ((1, 0), (0, 1), (-1, 0), (0, -1)):
                if cell(x + dx, y + dy) in same:
                    a, b = (x + 0.5 + dx * h, y + 0.5 + dy * h), (x + 0.5 + dx * 0.5, y + 0.5 + dy * 0.5)
                    cube((min(a[0], b[0]) - abs(dy) * h, min(a[1], b[1]) - abs(dx) * h, 0), (max(a[0], b[0]) + abs(dy) * h, max(a[1], b[1]) + abs(dx) * h, 2.98), WORLD[s])
        elif G[y][x] == "+":
            along = cell(x - 1, y) in "#+"
            d = (0.42, 0.05) if along else (0.05, 0.42)
            cube((x + 0.5 - d[0], y + 0.5 - d[1], 0), (x + 0.5 + d[0], y + 0.5 + d[1], 2.2), sheet({"C": "TN_Wood", "P": "TN_Rust", "O": "TN_Grey"}["C" if CLAN else "P" if D["style"] == "Pirate" else "O"]))

# The ground: one sheet of land whose colour is painted by what lies in each cell, its borders ragged.
RES = 6
key = {"_": 1, "o": 2, "~": 3, ".": 4, "+": 4, "#": 4, "=": 5}
mask = np.array([[key.get(c, 0) for c in row] for row in G], np.uint8)
mask = np.kron(mask, np.ones((RES, RES), np.uint8))
rng = np.random.default_rng(3)
wob = [np.kron(rng.random((N // 2 + 2, N // 2 + 2)), np.ones((2 * RES, 2 * RES)))[: N * RES, : N * RES] for _ in range(2)]


def blur(a, r):
    k = np.ones(2 * r + 1) / (2 * r + 1)
    a = np.apply_along_axis(lambda v: np.convolve(np.pad(v, r, "edge"), k, "valid"), 0, a)
    return np.apply_along_axis(lambda v: np.convolve(np.pad(v, r, "edge"), k, "valid"), 1, a)


fine = blur(rng.random(mask.shape), 1)
hard = D["style"] == "Concord"
# How trodden it is: lanes and square, and a little round every house and thing.
trod = np.isin(mask, (1, 2)).astype(np.float32)
near = blur(np.isin(mask, (1, 2, 4, 5)).astype(np.float32), 2 * RES if CLAN else 5 * RES)
earth = trod if hard else np.clip(blur(trod, 3) * 1.25 + near * (0.75 if CLAN else 1.1) + (fine - 0.5) * 1.1 + (blur(wob[0], 5) - 0.5) * 0.5 - 0.25, 0, 1)
square = (mask == 2).astype(np.float32)
field = blur((mask == 3).astype(np.float32), 2)
pic = bpy.data.images.new("mask", N * RES, N * RES, float_buffer=True)
pic.colorspace_settings.name = "Non-Color"
pic.pixels.foreach_set(np.dstack([earth, square, field, np.ones_like(earth)]).astype(np.float32)[:, ::-1].ravel())


def ground_material():
    m = bpy.data.materials.new("ground")
    m.use_nodes = True
    t = m.node_tree
    p = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")
    geo = t.nodes.new("ShaderNodeNewGeometry")

    def tex(name, part, metres):
        s = t.nodes.new("ShaderNodeVectorMath")
        s.operation = "SCALE"
        s.inputs["Scale"].default_value = 1 / metres
        t.links.new(geo.outputs["Position"], s.inputs[0])
        n = t.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(os.path.join(A.scans, "t", f"{name}_{part}.jpg"), check_existing=True)
        if part != "Diffuse":
            n.image.colorspace_settings.name = "Non-Color"
        t.links.new(s.outputs[0], n.inputs[0])
        return n.outputs[0]

    def mix(f, a, b):
        x = t.nodes.new("ShaderNodeMix")
        x.data_type = "RGBA"
        t.links.new(f, x.inputs[0])
        t.links.new(a, x.inputs[6])
        t.links.new(b, x.inputs[7])
        return x.outputs[2]
    at = t.nodes.new("ShaderNodeTexImage")
    at.image = pic
    at.extension = "EXTEND"
    mp = t.nodes.new("ShaderNodeVectorMath")
    mp.operation = "MULTIPLY_ADD"
    mp.inputs[1].default_value = (1 / N, 1 / N, 0)
    mp.inputs[2].default_value = (1, 0, 0)
    t.links.new(geo.outputs["Position"], mp.inputs[0])
    t.links.new(mp.outputs[0], at.inputs[0])
    sep = t.nodes.new("ShaderNodeSeparateColor")
    t.links.new(at.outputs[0], sep.inputs[0])
    wild, way, plaza = ("aerial_grass_rock", 5.0), ("dirt_floor", 3.0), ("dirt_floor", 3.0)
    if D["style"] == "Pirate":
        wild, way, plaza = ("aerial_grass_rock", 5.0), ("brown_mud_dry", 3.0), ("dirt_floor", 3.0)
    if hard:
        wild, way, plaza = ("aerial_grass_rock", 5.0), ("concrete_tiles_02", 3.2), ("marble_01", 3.0)
    out = {}
    for part in ("Diffuse", "nor_gl", "arm"):
        a = mix(sep.outputs[2], tex(*wild[:1], part, wild[1]), tex("brown_mud_dry", part, 2.4))
        b = mix(sep.outputs[1], tex(way[0], part, way[1]), tex(plaza[0], part, plaza[1]))
        out[part] = mix(sep.outputs[0], a, b)
    tone = t.nodes.new("ShaderNodeHueSaturation")
    tone.inputs["Saturation"].default_value, tone.inputs["Value"].default_value = 0.85, 0.72
    t.links.new(out["Diffuse"], tone.inputs["Color"])
    t.links.new(tone.outputs[0], p.inputs["Base Color"])
    o = t.nodes.new("ShaderNodeSeparateColor")
    t.links.new(out["arm"], o.inputs[0])
    t.links.new(o.outputs[1], p.inputs["Roughness"])
    nm = t.nodes.new("ShaderNodeNormalMap")
    t.links.new(out["nor_gl"], nm.inputs["Color"])
    t.links.new(nm.outputs[0], p.inputs["Normal"])
    return m


R = 260
me = bpy.data.meshes.new("ground")
me.from_pydata([(-N / 2 - R, N / 2 - R, 0), (-N / 2 + R, N / 2 - R, 0), (-N / 2 + R, N / 2 + R, 0), (-N / 2 - R, N / 2 + R, 0)], [], [(0, 1, 2, 3)])
me.materials.append(ground_material())
COL.objects.link(bpy.data.objects.new("ground", me))


# ---- plants ----
def haven(name, biggest=False):
    with bpy.data.libraries.load(os.path.join(A.scans, "m", name, name + ".blend")) as (src, dst):
        dst.objects = src.objects
    objs = [o for o in dst.objects if o is not None and o.type == "MESH" and not any(k in o.name for k in (("LOD0", "LOD2", "leaves", "branches", "geometry") if "tree" in name else ("LOD0", "LOD2", "LOD3", "geometry", "tiny")))]
    out = []
    for o in objs:
        me = o.data
        lo = np.array([v.co[:] for v in me.vertices]).min(0)
        hi = np.array([v.co[:] for v in me.vertices]).max(0)
        off = Vector((-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, -lo[2]))
        for v in me.vertices:
            v.co += off
        out.append((me, float(hi[2] - lo[2])))
    return out


rnd = random.Random(7)
blocked = np.isin(mask[::RES, ::RES], (1, 2, 4, 5))
things = {(t["at"][0], t["at"][1]) for t in D["things"]}
gate = next(p["rect"] for p in D["plots"] if p["id"] == "gate")


def free(x, y, room):
    for dy in range(-room, room + 1):
        for dx in range(-room, room + 1):
            cx, cy = int(x) + dx, int(y) + dy
            if 0 <= cx < N and 0 <= cy < N and (blocked[cy, cx] or G[cy][cx] == "~" or (cx, cy) in things):
                return False
    return not (abs(x - gate[0] - 2.5) < 3 + room and y < 4)


if A.plants > 0:
    eye = A.eye
    kinds = [("grass_medium_01", 7000, 0, (0.7, 1.2)), ("fern_02", 700 if CLAN else 60, 0, (0.8, 1.6)), ("shrub_02", 260 if CLAN else 120, 1, (0.6, 1.3)), ("anthurium_botany_01", 260 if CLAN else 0, 0, (0.9, 1.6))]
    wall = D["wall"]["rect"]
    for name, count, room, sizes in kinds:
        ms = haven(name)
        n = 0
        for _ in range(int(count * A.plants) * 12):
            if n >= count * A.plants:
                break
            d = abs(rnd.gauss(0, 24)) + 1.0
            a = rnd.uniform(0, 6.283)
            x, y = eye[0] + math.cos(a) * d, eye[1] + math.sin(a) * d
            inside = wall[0] < x < wall[0] + wall[2] and wall[1] < y < wall[1] + wall[3]
            if inside and not CLAN and (hard or rnd.random() > 0.25):
                continue
            if inside and CLAN and rnd.random() < 0.35:
                continue
            if free(x, y, room):
                me, _ = rnd.choice(ms)
                put(me, x, y, 0, rnd.uniform(0, 360), rnd.uniform(*sizes))
                n += 1
    trees = [m for m in haven("island_tree_02") if m[1] > 1.5]
    n = 0
    for _ in range(3000):
        if n >= (150 if CLAN else 60):
            break
        x, y = rnd.uniform(-45, N + 45), rnd.uniform(-30, N + 45)
        inside = -3 < x < N + 3 and -3 < y < N + 3
        if (inside and not (CLAN and free(x, y, 4) and rnd.random() < 0.6)) or math.hypot(x - eye[0], y - eye[1]) < 9:
            continue
        if abs(x - gate[0]) < 9 and y < 4:
            continue
        me, h = rnd.choice(trees)
        put(me, x, y, -0.1, rnd.uniform(0, 360), rnd.uniform(7, 14) / h)
        n += 1
    crops = haven("fern_02") if CLAN else haven("shrub_02")
    for z in D["zones"]:
        if z["kind"] == "field":
            x0, y0, w, h = z["rect"]
            for i in range(w * 2):
                for j in range(h):
                    me, _ = rnd.choice(crops)
                    put(me, x0 + 0.25 + i / 2, y0 + 0.5 + j, 0, rnd.uniform(0, 360), rnd.uniform(0.9, 1.3))


# ---- things ----
def lampx(x, y, z, watts, colour, size=0.1):
    l = bpy.data.lights.new("l", "POINT")
    l.energy, l.color, l.shadow_soft_size = watts, colour, size
    o = bpy.data.objects.new("l", l)
    o.location = (-x, y, z)
    COL.objects.link(o)


SIZE = {"TW_WatchTower": 2, "TW_WatchScrap": 2, "TW_WatchConcord": 2, "TW_Monument": 3}
warm = (1.0, 0.55, 0.22)
for t in D["things"]:
    name, (x, y) = t["thing"], t["at"]
    w = SIZE.get(name, 1)
    cx, cy = x + w / 2, y + (4 if name == "TW_Wreck" else w) / 2
    if name == "TW_Wreck":
        cx = x + 1.0
    me = model(name)
    if name == "Barricade":
        continue  # the game's own model, not one of ours
    if me is not None:
        put(me, cx, cy, 0, 90 * t.get("rot", 0))
        if name == "TW_BurnBarrel":
            lampx(cx, cy, 1.3, 60 * A.glow, (1, 0.4, 0.1))
        elif name == "TW_LampPylon":
            lampx(cx, cy, 3.7, 40 * A.glow, (1, 0.7, 0.4))
    elif name == "Campfire":
        for i in range(8):
            a = i * 0.785
            cube((cx + math.cos(a) * 0.4 - 0.09, cy + math.sin(a) * 0.4 - 0.09, 0), (cx + math.cos(a) * 0.4 + 0.09, cy + math.sin(a) * 0.4 + 0.09, 0.14), sheet("TN_Concrete"))
        for i in range(3):
            cube((cx - 0.25 + 0.12 * i, cy - 0.28, 0.02 + 0.08 * i), (cx - 0.15 + 0.12 * i, cy + 0.28, 0.12 + 0.08 * i), sheet("TN_Bark"))
        cube((cx - 0.12, cy - 0.12, 0.2), (cx + 0.12, cy + 0.12, 0.42), sheet("TN_Fire_Glow"))
        lampx(cx, cy, 0.8, 90 * A.glow, (1, 0.42, 0.12))
    elif name == "TorchLamp":
        cube((cx - 0.035, cy - 0.035, 0), (cx + 0.035, cy + 0.035, 1.5), sheet("TN_Bark"))
        cube((cx - 0.06, cy - 0.06, 1.5), (cx + 0.06, cy + 0.06, 1.72), sheet("TN_Fire_Glow"))
        lampx(cx, cy, 1.9, 25 * A.glow, warm)
    elif name.startswith("Turret"):
        cube((cx - 0.35, cy - 0.35, 0), (cx + 0.35, cy + 0.35, 0.5), sheet("TN_Grey"))
        cube((cx - 0.22, cy - 0.3, 0.5), (cx + 0.22, cy + 0.3, 0.95), sheet("TN_White" if hard else "TN_Rust"))
        cube((cx - 0.05, cy - 1.0, 0.68), (cx + 0.05, cy - 0.3, 0.78), sheet("TN_Dark"))
    elif name in ("Barricade", "StreetPalletStack", "StreetCratesMarket"):
        cube((cx - 0.45, cy - (0.2 if name == "Barricade" else 0.4), 0), (cx + 0.45, cy + (0.2 if name == "Barricade" else 0.4), 0.6), sheet("TN_Rust" if name == "Barricade" else "TN_Wood"))
    elif name in ("Skullspike", "GibbetCage"):
        cube((cx - 0.03, cy - 0.03, 0), (cx + 0.03, cy + 0.03, 1.6), sheet("TN_Bark"))
        cube((cx - 0.08, cy - 0.1, 1.55), (cx + 0.08, cy + 0.1, 1.76), sheet("TN_Bone"))

# ---- light and camera ----
SC.render.engine = "CYCLES"
c = SC.cycles
c.device, c.samples, c.use_denoising, c.denoiser = "CPU", A.samples, True, "OPENIMAGEDENOISE"
c.use_adaptive_sampling, c.adaptive_threshold, c.max_bounces, c.transparent_max_bounces = True, 0.04, 6, 16
c.sample_clamp_indirect = 6
SC.render.resolution_x, SC.render.resolution_y = (int(v) for v in A.size.split("x"))
SC.view_settings.view_transform, SC.view_settings.look, SC.view_settings.exposure = "AgX", "AgX - Medium High Contrast", A.exposure
world = bpy.data.worlds.new("W")
SC.world = world
world.use_nodes = True
t = world.node_tree
env = t.nodes.new("ShaderNodeTexEnvironment")
env.image = bpy.data.images.load(os.path.join(A.scans, "h", A.sky + ".hdr"))
mp, co = t.nodes.new("ShaderNodeMapping"), t.nodes.new("ShaderNodeTexCoord")
mp.inputs["Rotation"].default_value = (0, 0, math.radians(A.turn))
bg = next(n for n in t.nodes if n.type == "BACKGROUND")
bg.inputs[1].default_value = A.light
t.links.new(co.outputs["Generated"], mp.inputs[0])
t.links.new(mp.outputs[0], env.inputs[0])
t.links.new(env.outputs[0], bg.inputs[0])
cam = bpy.data.cameras.new("Cam")
cam.lens, cam.clip_end, cam.clip_start = A.lens, 2000, 0.05
o = bpy.data.objects.new("Cam", cam)
a, b = (Vector((-v[0], v[1], v[2])) for v in (A.eye, A.look))
o.location = a
o.rotation_euler = (b - a).to_track_quat("-Z", "Y").to_euler()
COL.objects.link(o)
SC.camera = o
SC.render.image_settings.file_format = "JPEG"
SC.render.image_settings.quality = 92
SC.render.filepath = os.path.abspath(A.out)
print("objects", len(bpy.data.objects), flush=True)
bpy.ops.render.render(write_still=True)
