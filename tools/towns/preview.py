"""Pictures of a faction's town (docs/design/faction-towns.md), in Blender (Cycles, CPU).

  ./build/townplan ClanFierce 5 --tier 1 --json > plan.json
  python3 tools/towns/preview.py plan.json out.jpg --kit <kit.py's out> --sheets <sheets> --scans <scans> --eye X Y Z --look X Y Z

Everything stands where the game's own rules put it, in the kit's own models; walls are the game's thin ones. East is to the
left when one looks north, as in the game. Things that have a model of their own in the game and none here (campfires,
torches, turrets) are plain stand-ins, and plants are Poly Haven's. Only a preview: nothing in the game reads it.
"""
import argparse
import glob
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
P.add_argument("--person", nargs=4, action="append", default=[], metavar=("BLEND", "X", "Y", "YAW"), help="somebody for size, from a .blend with a figure standing at 0")
P.add_argument("--near", type=float, default=1e9, help="leaves out what is further from the eye than this (a room needs no town)")
P.add_argument("--storey", type=int, default=9, help="the highest storey shown, as when the game hides roofs and floors: 0 the ground floors")
P.add_argument("--cut", type=float, default=-1e9, help="leaves out everything south of this Y, to look into a house as into a doll's house")
P.add_argument("--fill", type=float, default=0, help="watts of soft light above the eye's room, for the light that comes in at its windows and door")
P.add_argument("--island", help="the mountain under a town in the air: townplan's --island file")
A = P.parse_args()
D = json.load(open(A.plan))
N = D["size"][0]
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "data", "defs", "Rules", "TownStyles.json"), encoding="utf-8") as f:
    STYLES = json.load(f)[0]["styles"]
    STYLE = {**STYLES.get(STYLES.get(D["style"], {}).get("base", ""), {}), **STYLES.get(D["style"], {})}
RACE = D["style"] in ("ThirdShift", "NinthDock", "Stokehold", "Ropewalk", "Gamekeepers", "OverlandPost", "SixpennyFair", "SluiceBoard", "Pantiles", "WeatherOffice")
CLAN = D["style"].startswith("Clan") or RACE and D["style"] not in ("ThirdShift", "NinthDock", "Stokehold", "SixpennyFair", "Pantiles")  # things grow between the houses
bpy.ops.wm.read_factory_settings(use_empty=True)
SC = bpy.context.scene
COL = SC.collection


# ---- materials ----
def weathered(t, colour, rough):
    """What the game's base wear (docs/design/base-wear.md) lays over every piece that stands outside: tones that drift from
    metre to metre, mud splashed up from the ground, streaks running down. By place, so that no two metres are alike."""
    def node(kind, **values):
        n = t.nodes.new(kind)
        for k, v in values.items():
            n.inputs[k].default_value = v
        return n

    def maths(what, a, b, clamp=True):
        n = t.nodes.new("ShaderNodeMath")
        n.operation, n.use_clamp = what, clamp
        for i, v in enumerate((a, b)):
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                t.links.new(v, n.inputs[i])
        return n.outputs[0]

    def noise(scale, stretch, detail=4.0):
        g, m = t.nodes.new("ShaderNodeNewGeometry"), t.nodes.new("ShaderNodeVectorMath")
        m.operation = "MULTIPLY"
        m.inputs[1].default_value = stretch
        t.links.new(g.outputs["Position"], m.inputs[0])
        n = node("ShaderNodeTexNoise", Scale=scale, Detail=detail, Roughness=0.62)
        t.links.new(m.outputs[0], n.inputs["Vector"])
        return n.outputs[0]

    def mix(f, a, b, how="MIX"):
        x = t.nodes.new("ShaderNodeMix")
        x.data_type, x.blend_type = "RGBA", how
        t.links.new(f, x.inputs[0])
        t.links.new(a, x.inputs[6])
        if isinstance(b, tuple):
            x.inputs[7].default_value = (*b, 1)
        else:
            t.links.new(b, x.inputs[7])
        return x.outputs[2]
    xyz = t.nodes.new("ShaderNodeSeparateXYZ")
    t.links.new(t.nodes.new("ShaderNodeNewGeometry").outputs["Position"], xyz.inputs[0])
    z = xyz.outputs[2]
    drift = maths("MULTIPLY", maths("SUBTRACT", noise(0.55, (1, 1, 1)), 0.38), 1.9)
    colour = mix(drift, colour, (0.60, 0.57, 0.53), "MULTIPLY")
    streak = maths("MULTIPLY", maths("SUBTRACT", noise(5.5, (1, 1, 0.055), 5.0), 0.53), 5.0)
    streak = maths("MULTIPLY", streak, maths("MULTIPLY", maths("SUBTRACT", noise(0.9, (1, 1, 0.6)), 0.40), 3.2))
    colour = mix(maths("MULTIPLY", streak, 0.75), colour, (0.36, 0.30, 0.25), "MULTIPLY")
    mud = maths("SUBTRACT", maths("ADD", 0.62, maths("MULTIPLY", noise(2.6, (1, 1, 1), 6.0), 0.75, False), False), maths("MULTIPLY", z, 1.55, False))
    mud = maths("MULTIPLY", maths("SUBTRACT", mud, 0.30), 1.3)
    f = os.path.join(A.scans, "t", "brown_mud_dry_Diffuse.jpg")
    im = t.nodes.new("ShaderNodeTexImage")
    im.image, im.projection, im.projection_blend = bpy.data.images.load(f, check_existing=True), "BOX", 0.2
    t.links.new(t.nodes.new("ShaderNodeNewGeometry").outputs["Position"], im.inputs[0])
    mud = maths("MULTIPLY", mud, 0.82)
    colour = mix(mud, colour, im.outputs[0])
    return colour, maths("ADD", rough, maths("MULTIPLY", maths("ADD", mud, streak), 0.35))


def pictures(name, base, normal, arm, metres=None, tint=(1, 1, 1), worn=False):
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
    o = t.nodes.new("ShaderNodeSeparateColor")
    t.links.new(tex(arm, True), o.inputs[0])
    r = o.outputs[1]
    if worn:
        c, r = weathered(t, c, r)
    t.links.new(c, p.inputs["Base Color"])
    t.links.new(r, p.inputs["Roughness"])
    t.links.new(o.outputs[2], p.inputs["Metallic"])
    nm = t.nodes.new("ShaderNodeNormalMap")
    t.links.new(tex(normal, True), nm.inputs["Color"])
    t.links.new(nm.outputs[0], p.inputs["Normal"])
    return m


SHEETS = {}


def sheet(name, indoors=False):
    """`indoors`: no rain on it and no mud, so none of the game's base wear."""
    if (name, indoors) not in SHEETS:
        if name.endswith("_Glow"):
            m = bpy.data.materials.new(name)
            m.use_nodes = True
            p = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
            col = (1.0, 0.33, 0.07, 1) if "Fire" in name else (0.62, 0.80, 0.42, 1) if "Door" in name else (1.0, 0.62, 0.28, 1)
            p.inputs["Base Color"].default_value = col
            p.inputs["Emission Color"].default_value = col
            p.inputs["Emission Strength"].default_value = A.glow * (3 if "Fire" in name else 1)
            SHEETS[name, indoors] = m
        else:
            f = os.path.join(A.sheets, f"T_{name}_")
            SHEETS[name, indoors] = pictures(name, f + "BaseColor.png", f + "Normal.png", f + "ORM.png", worn=not indoors and name not in ("TN_Leaf", "TN_Rubber"))
    return SHEETS[name, indoors]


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
        parts = [o for o in new if o.type == "MESH"]  # a door is two
        me = parts[0].data
        me.transform(parts[0].matrix_world)
        if len(parts) > 1:
            import bmesh
            bm, slots = bmesh.new(), []
            for o in parts:
                n = len(bm.faces)
                m = o.data if o is parts[0] else o.data.copy()
                if o is not parts[0]:
                    m.transform(o.matrix_world)
                bm.from_mesh(m)
                bm.faces.ensure_lookup_table()
                at = len(slots)
                slots += [x for x in m.materials]
                for f in bm.faces[n:]:
                    f.material_index += at
            me = bpy.data.meshes.new(name)
            bm.to_mesh(me)
            for x in slots:
                me.materials.append(x)
        for o in new:
            bpy.data.objects.remove(o)
        for i, m in enumerate(me.materials):
            me.materials[i] = sheet(m.name.split(".")[0], "_I_" in name or name.startswith(("TW_Bed", "TW_Table", "TW_Seat")))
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


def far(x, y):
    return math.hypot(x - A.eye[0], y - A.eye[1]) > A.near or y < A.cut


# Every model before the first is stood anywhere: Blender goes over the whole scene at each import.
for mesh in sorted({m for m, x, y, *_ in D["dress"] if not far(x, y)} | {t["thing"] for t in D["things"] + D.get("inside", []) if not far(*t["at"][:2])} | {d[0] for d in D.get("doors", [])}):
    model(mesh)
for mesh, x, y, z, yaw, scale, tall, storey, overhead in D["dress"]:
    if far(x, y) or storey > A.storey or (overhead and storey == A.storey):
        continue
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
         "TW_Palisade": "TN_Bark", "TW_RampartScrap": "TN_Rust", "TW_RampartConcord": "TN_Concrete",
         "TW_WallTar": "TN_Tar", "TW_WallTile": "TN_Tile", "TW_RampartLine": "TN_Concrete",
         "TW_WallRubble": "TN_Rubble", "TW_WallLogs": "TN_Bark", "TW_WallBrick": "TN_Brick", "TW_WallFramed": "TN_Lime", "TW_WallBoards": "TN_Silver", "TW_WallShow": "TN_PaintRed",
         "TW_WallSilt": "TN_Silt", "TW_RampartRubble": "TN_Rubble", "TW_RampartLogs": "TN_Bark", "TW_RampartBrick": "TN_Brick", "TW_RampartPark": "TN_Beam", "TW_RampartShow": "TN_Wood",
         "TW_RampartDyke": "TN_Field", "TW_WallLime": "TN_Lime", "TW_WallShingle": "TN_Silver"}


def cell(x, y):
    return G[y][x] if 0 <= x < N and 0 <= y < N else " "


WORLD = {}
DOORS = set()
for leaf, x, y, along in D.get("doors", []):
    if model(leaf) is not None:
        put(model(leaf), x + 0.5, y + 0.5, 0, 90 if along else 0)
        DOORS.add((x, y))
for y in range(N):
    for x in range(N):
        w = D["walls"][y * N + x]
        if y + 0.5 < A.cut:
            continue
        if w:
            s = WALLS[w]
            if s not in WORLD:
                f = os.path.join(A.sheets, f"T_{s}_")
                WORLD[s] = pictures("wall" + s, f + "BaseColor.png", f + "Normal.png", f + "ORM.png", 2.0, worn=True)
            same = "=" if G[y][x] == "=" else "#+"
            h = 0.1
            cube((x + 0.5 - h, y + 0.5 - h, 0), (x + 0.5 + h, y + 0.5 + h, 2.98), WORLD[s])
            for dx, dy in ((1, 0), (0, 1), (-1, 0), (0, -1)):
                if cell(x + dx, y + dy) in same:
                    a, b = (x + 0.5 + dx * h, y + 0.5 + dy * h), (x + 0.5 + dx * 0.5, y + 0.5 + dy * 0.5)
                    cube((min(a[0], b[0]) - abs(dy) * h, min(a[1], b[1]) - abs(dx) * h, 0), (max(a[0], b[0]) + abs(dy) * h, max(a[1], b[1]) + abs(dx) * h, 2.98), WORLD[s])
        elif G[y][x] == "+" and (x, y) not in DOORS:
            along = cell(x - 1, y) in "#+"
            d = (0.42, 0.05) if along else (0.05, 0.42)
            cube((x + 0.5 - d[0], y + 0.5 - d[1], 0), (x + 0.5 + d[0], y + 0.5 + d[1], 2.2), sheet({"C": "TN_Wood", "P": "TN_Rust", "O": "TN_Grey"}["C" if CLAN else "P" if D["style"] == "Pirate" else "O"]))

# The storeys above: a slab of 0.2 m, its boards laid on it, and walls on the walls.
UP = {(x, y, f): w for w, x, y, f in D.get("upstairs", [])}
for (x, y, f), w in UP.items():
    if far(x + 0.5, y + 0.5) or f > A.storey:
        continue
    z = 3.0 * f
    if not w:
        cube((x, y, z - 0.2), (x + 1, y + 1, z - 0.02), sheet("TN_Beam", True))
        for i in range(5):
            cube((x + i * 0.2 + 0.001, y, z - 0.02), (x + i * 0.2 + 0.199, y + 1, z), sheet("TN_White" if STYLE.get("floorUp") == "SterileTile" else "TN_Wood", True))
        continue
    s = WALLS[w]
    if s not in WORLD:
        n = os.path.join(A.sheets, f"T_{s}_")
        WORLD[s] = pictures("wall" + s, n + "BaseColor.png", n + "Normal.png", n + "ORM.png", 2.0, worn=True)
    h = 0.1
    cube((x + 0.5 - h, y + 0.5 - h, z - 0.02), (x + 0.5 + h, y + 0.5 + h, z + 2.98), WORLD[s])
    for dx, dy in ((1, 0), (0, 1), (-1, 0), (0, -1)):
        if UP.get((x + dx, y + dy, f)):
            a, b = (x + 0.5 + dx * h, y + 0.5 + dy * h), (x + 0.5 + dx * 0.5, y + 0.5 + dy * 0.5)
            cube((min(a[0], b[0]) - abs(dy) * h, min(a[1], b[1]) - abs(dx) * h, z - 0.02), (max(a[0], b[0]) + abs(dy) * h, max(a[1], b[1]) + abs(dx) * h, z + 2.98), WORLD[s])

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
rough = sum(w * (lambda a: (a - a.mean()) / a.std())(blur(blur(rng.random(mask.shape), r), r)) for r, w in ((1, 0.35), (3, 0.6), (8, 0.8)))  # borders wander at every size
hard = D["style"] == "Concord"
# How trodden it is: lanes and square, and a little round every house and thing.
trod = np.isin(mask, (1, 2)).astype(np.float32)
near = blur(np.isin(mask, (1, 2, 4, 5)).astype(np.float32), 2 * RES if CLAN else 5 * RES)
earth = trod if hard else np.clip(blur(trod, 3) * 1.25 + near * (0.75 if CLAN else 1.1) + rough * 0.22 - 0.22, 0, 1)
square = (mask == 2).astype(np.float32) if hard else np.clip((blur((mask == 2).astype(np.float32), 5) - 0.5) * 2.2 + 0.5 + rough * 0.3, 0, 1)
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
    if RACE:
        lies = {"RoadGravel": ("gravel_ground_01", 2.6), "PackedDirt": ("brown_mud_dry", 3.0), "Concrete": ("concrete_floor_02", 3.0), "FlagstoneTile": ("stone_floor", 2.4)}
        way, plaza = lies[STYLE["laneFloor"]], lies[STYLE["squareFloor"]]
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
if not A.island:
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


if A.island:
    import sys
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import island
    island.build(A.island, A.scans, N, ground_material(), haven, free, A.eye, COL,
                 [(z["rect"][0] + z["rect"][2] / 2, z["rect"][1] + z["rect"][3] / 2) for z in D["zones"] if z["kind"] == "landing"])
elif A.plants > 0:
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


def stick(a, b, rad, what):
    a, b = (Vector((-v[0], v[1], v[2])) for v in (a, b))
    d, turn = b - a, (b - a).to_track_quat("Z", "Y").to_matrix()  # by hand: Blender's operators go over the whole scene each time
    round_ = [turn @ Vector((math.cos(i * math.tau / 10) * rad, math.sin(i * math.tau / 10) * rad, 0)) for i in range(10)]
    me = bpy.data.meshes.new("stick")
    me.from_pydata([a + q for q in round_] + [a + d + q for q in round_], [], [(i, (i + 1) % 10, 10 + (i + 1) % 10, 10 + i) for i in range(10)] + [tuple(range(9, -1, -1)), tuple(range(10, 20))])
    me.materials.append(sheet(what))
    COL.objects.link(bpy.data.objects.new("stick", me))


def lump(x, y, z, size, what, seed):
    import bmesh
    bm, me = bmesh.new(), bpy.data.meshes.new("lump")
    bmesh.ops.create_icosphere(bm, subdivisions=2, radius=1)
    bm.to_mesh(me)
    o = bpy.data.objects.new("lump", me)
    o.location, o.rotation_euler, o.scale = (-x, y, z), (0, 0, seed), size
    COL.objects.link(o)
    for v in o.data.vertices:
        v.co *= 1 + 0.22 * math.sin(v.co.x * 5 + seed) * math.cos(v.co.y * 4 + seed * 2)
    o.data.materials.append(sheet(what))


FLOORS = {"Pirate": ("TN_Concrete", {"shack": "TN_Wood", "bar": "TN_Wood"}), "Concord": ("TN_White", {"command": "TN_Marble"})}  # as the style's `floor` and `floorOf`
for p in D["plots"]:
    x, y, w, h = p["rect"]
    if w > 5 and h > 3 and not far(x + w / 2, y + h / 2):
        plain, own = FLOORS.get(D["style"], ("TN_Mud", {"hall": "TN_Wood", "trade": "TN_Wood"}))
        if RACE:
            plain, own = {"WoodFloor": "TN_Wood", "Concrete": "TN_Concrete"}.get(STYLE.get("floor"), "TN_Mud"), {}
        what = own.get(p["id"].split("_")[0], plain)
        f = os.path.join(A.sheets, f"T_{what}_")
        m = pictures("floor" + what, f + "BaseColor.png", f + "Normal.png", f + "ORM.png", 1.6 if what == "TN_White" else 2.0, tint=(0.5, 0.47, 0.43) if what == "TN_Concrete" else (0.62, 0.64, 0.66) if what == "TN_White" else (1, 1, 1))
        cube((x + 0.45, y + 0.45, -0.05), (x + w - 0.45, y + h - 0.45, 0.002), m)

SIZE = {}  # from the defs
for f in glob.glob(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "data", "defs", "Things", "*.json")):
    SIZE.update({d["defName"]: d["size"] for d in json.load(open(f, encoding="utf-8")) if "size" in d and "defName" in d})
warm = (1.0, 0.55, 0.22)
for mesh, x, y, *_ in D["dress"]:
    if "_I_Hung_Lamp" in mesh and not far(x, y):
        lampx(x, y, 2.2, 9 * A.glow, warm if CLAN else (1, 0.72, 0.42))
    elif mesh == "CR_I_Beam" and not far(x, y):
        lampx(x, y, 2.66, 5 * A.glow, (1, 0.82, 0.6), 0.3)
if A.fill:
    l = bpy.data.lights.new("fill", "AREA")
    l.energy, l.size, l.color = A.fill, 5, (0.86, 0.93, 1.0)
    o = bpy.data.objects.new("fill", l)
    o.location = (-A.eye[0], A.eye[1], 2.6)
    COL.objects.link(o)


def stand_in(name, x, y, w, h, yaw, up=0.0):
    """Furniture the game has its own model for and we have not here: its bulk in the right stuff."""
    had = set(bpy.data.objects)
    metal = sheet("TN_Grey" if hard or D["style"] == "Pirate" else "TN_Wood")
    if "Shelf" in name:
        for z in (0.05, 0.5, 0.95):
            cube((-w / 2 + 0.04, -h / 2 + 0.05, z), (w / 2 - 0.04, h / 2 - 0.05, z + 0.04), metal)
            for i in range(int(w * 3)):
                a = -w / 2 + 0.2 + i * 0.32
                cube((a, -0.2, z + 0.04), (a + 0.26, 0.2, z + 0.2 + 0.05 * (i % 3)), sheet(("TN_Wood", "TN_Cloth", "TN_Peel")[i % 3]))
        for i in (-1, 1):
            cube((i * (w / 2 - 0.06) - 0.02, -h / 2 + 0.05, 0), (i * (w / 2 - 0.06) + 0.02, h / 2 - 0.05, 1.35), metal)
    elif name in ("StandingLamp",):
        cube((-0.15, -0.15, 0), (0.15, 0.15, 0.03), sheet("TN_Dark"))
        cube((-0.015, -0.015, 0), (0.015, 0.015, 1.6), sheet("TN_Gold"))
        cube((-0.12, -0.12, 1.55), (0.12, 0.12, 1.85), sheet("TN_Linen"))
    elif "chair" in name:
        cube((-0.36, -0.34, 0.1), (0.36, 0.36, 0.44), sheet("TN_Hide"))
        cube((-0.36, 0.2, 0.44), (0.36, 0.38, 0.95), sheet("TN_Hide"))
        for i in (-1, 1):
            cube((i * 0.36 - 0.07, -0.34, 0.1), (i * 0.36 + 0.07, 0.36, 0.62), sheet("TN_Hide"))
    elif "Bench" in name or name in ("ButcherTable", "FueledSmithy", "ElectricSmithy", "MachiningTable"):
        for i in (-1, 1):
            for j in (-1, 1):
                cube((i * (w / 2 - 0.12) - 0.05, j * (h / 2 - 0.12) - 0.05, 0), (i * (w / 2 - 0.12) + 0.05, j * (h / 2 - 0.12) + 0.05, 0.84), sheet("TN_Beam"))
        for i in range(max(2, int(h * 5))):
            a = -h / 2 + 0.03 + i * (h - 0.06) / max(2, int(h * 5))
            cube((-w / 2 + 0.03, a, 0.84), (w / 2 - 0.03, a + (h - 0.06) / max(2, int(h * 5)) - 0.006, 0.9), sheet("TN_Wood" if i % 3 else "TN_Silver"))
        cube((-w / 2 + 0.1, -h / 2 + 0.1, 0.3), (w / 2 - 0.1, h / 2 - 0.1, 0.34), sheet("TN_Wood"))
        if "Smithy" in name:
            cube((-0.45, -0.35, 0.9), (0.45, 0.35, 1.2), sheet("TN_Brick"))
            for i in range(9):
                lump(-(rnd.uniform(-0.3, 0.3)), rnd.uniform(-0.2, 0.2), 1.2, (0.07, 0.06, 0.05), "TN_Fire_Glow" if i % 3 == 0 else "TN_Burnt", i)
        for i in range(int(w * 3)):
            a = rnd.uniform(-w / 2 + 0.2, w / 2 - 0.2)
            cube((a, -0.15, 0.9), (a + rnd.uniform(0.05, 0.25), 0.05, 0.93 + rnd.uniform(0, 0.12)), sheet(("TN_Iron", "TN_Wood", "TN_Cloth", "TN_Rust")[i % 4]))
    elif name not in ("CraftingSpot",):
        tall = {"ServerRack": 2.0, "Dresser": 1.0, "ToolCabinet": 1.1, "PokerTable": 0.8, "FermentingBarrel": 0.95, "PlanterLong": 0.5}.get(name, 0.9)
        cube((-w / 2 + 0.06, -h / 2 + 0.06, 0), (w / 2 - 0.06, h / 2 - 0.06, tall - 0.04), metal)
        cube((-w / 2 + 0.03, -h / 2 + 0.03, tall - 0.04), (w / 2 - 0.03, h / 2 - 0.03, tall), sheet("TN_Dark" if hard else "TN_Wood"))
    for o in bpy.data.objects:
        if o not in had:
            o.location, o.rotation_euler = (-x, y, up), (0, 0, math.radians(-yaw))


for t in D["things"] + D.get("inside", []):
    name, (x, y) = t["thing"], t["at"]
    up = 3.0 * t.get("storey", 0)
    if far(x, y) or t.get("storey", 0) > A.storey:
        continue
    w, h = SIZE.get(name, (1, 1))
    full = w, h
    if t.get("rot", 0) % 2:
        w, h = h, w
    cx, cy = x + w / 2, y + h / 2
    me = model(name)
    if name == "Barricade":
        continue  # the game's own model, not one of ours
    if me is not None:
        put(me, cx, cy, up, 90 * t.get("rot", 0) + 180)  # a thing's front is the game's north (codex_prep.py)
        if name == "TW_BurnBarrel":
            lampx(cx, cy, 1.3, 14 * A.glow, (1, 0.4, 0.1))
        elif name == "TW_DrumGrill":
            lampx(cx, cy, 0.95, 3 * A.glow, (1, 0.35, 0.1))
        elif name == "TW_LampPylon":
            lampx(cx, cy, 3.7, 3 * A.glow, (1, 0.7, 0.4))
    elif name == "Campfire":
        for i in range(11):
            a, r_ = i * 0.571, rnd.uniform(0.07, 0.11)
            lump(cx + math.cos(a) * 0.44, cy + math.sin(a) * 0.44, 0.03, (r_, r_ * 0.8, r_ * 0.75), "TN_Stone", i)
        for i in range(7):
            a = i * 0.9
            stick((cx + math.cos(a) * 0.36, cy + math.sin(a) * 0.36, 0.05), (cx - math.cos(a) * 0.05, cy - math.sin(a) * 0.05, 0.34), 0.035, "TN_Burnt" if i % 2 else "TN_Bark")
        for i in range(9):
            lump(cx + rnd.gauss(0, 0.13), cy + rnd.gauss(0, 0.13), 0.05, (0.05, 0.05, 0.03), "TN_Fire_Glow" if i % 3 == 0 else "TN_Burnt", i)
        lampx(cx, cy, 0.6, 25 * A.glow, (1, 0.42, 0.12))
    elif name == "TorchLamp":
        stick((cx, cy, up), (cx + 0.02, cy, up + 1.6), 0.03, "TN_Bark")
        lump(cx + 0.02, cy, up + 1.66, (0.07, 0.07, 0.13), "TN_Burnt", 1)
        lampx(cx, cy, up + 1.95, 6 * A.glow, warm)
    elif name.startswith("Turret"):
        cube((cx - 0.35, cy - 0.35, 0), (cx + 0.35, cy + 0.35, 0.5), sheet("TN_Grey"))
        cube((cx - 0.22, cy - 0.3, 0.5), (cx + 0.22, cy + 0.3, 0.95), sheet("TN_White" if hard else "TN_Rust"))
        cube((cx - 0.05, cy - 1.0, 0.68), (cx + 0.05, cy - 0.3, 0.78), sheet("TN_Dark"))
    elif name in ("Barricade", "StreetPalletStack", "StreetCratesMarket"):
        cube((cx - 0.45, cy - (0.2 if name == "Barricade" else 0.4), 0), (cx + 0.45, cy + (0.2 if name == "Barricade" else 0.4), 0.6), sheet("TN_Rust" if name == "Barricade" else "TN_Wood"))
    elif name in ("Skullspike", "GibbetCage"):
        cube((cx - 0.03, cy - 0.03, 0), (cx + 0.03, cy + 0.03, 1.6), sheet("TN_Bark"))
        cube((cx - 0.08, cy - 0.1, 1.55), (cx + 0.08, cy + 0.1, 1.76), sheet("TN_Bone"))

    elif name == "UtilityPole":
        stick((cx, cy, 0), (cx + 0.05, cy, 7.4), 0.12, "TN_Bark")
        for z_, w_ in ((6.9, 1.1), (6.2, 0.8)):
            cube((cx - w_, cy - 0.06, z_), (cx + w_, cy + 0.06, z_ + 0.12), sheet("TN_Beam"))
            for i in (-0.9, -0.45, 0.45, 0.9):
                stick((cx + i * w_, cy, z_ + 0.1), (cx + i * w_, cy, z_ + 0.28), 0.04, "TN_Linen")
        cube((cx + 0.1, cy - 0.2, 4.6), (cx + 0.5, cy + 0.2, 5.3), sheet("TN_Grey"))
    elif name in ("Brazier", "Drum"):
        for i in range(3):
            a = i * 2.09
            stick((cx + math.cos(a) * 0.3, cy + math.sin(a) * 0.3, 0), (cx + math.cos(a) * 0.12, cy + math.sin(a) * 0.12, 0.7), 0.02, "TN_Iron" if name == "Brazier" else "TN_Beam")
        if name == "Drum":  # staves round, a hide over the top
            for i in range(18):
                a = i * math.tau / 18
                stick((cx + math.cos(a) * 0.22, cy + math.sin(a) * 0.22, 0.5), (cx + math.cos(a) * 0.27, cy + math.sin(a) * 0.27, 0.98), 0.05, "TN_Beam")
            lump(cx, cy, 0.98, (0.33, 0.33, 0.05), "TN_Hide", 3)
        else:
            stick((cx, cy, 0.62), (cx, cy, 0.82), 0.3, "TN_Rust")
        if name == "Brazier":
            for i in range(8):
                lump(cx + rnd.gauss(0, 0.1), cy + rnd.gauss(0, 0.1), 0.84, (0.06, 0.05, 0.05), "TN_Fire_Glow" if i % 3 == 0 else "TN_Burnt", i)
            lampx(cx, cy, 1.3, 14 * A.glow, (1, 0.4, 0.1))
    elif name in ("WoodFiredGenerator", "ChemfuelGenerator"):
        cube((cx - 0.92, cy - 0.7, 0), (cx + 0.92, cy + 0.7, 0.12), sheet("TN_Concrete"))
        stick((cx - 0.8, cy, 0.75), (cx + 0.35, cy, 0.75), 0.5, "TN_Rust")
        for i in range(5):
            stick((cx - 0.75 + i * 0.26, cy, 0.75), (cx - 0.70 + i * 0.26, cy, 0.75), 0.53, "TN_Iron")
        cube((cx + 0.4, cy - 0.45, 0.12), (cx + 0.88, cy + 0.45, 1.05), sheet("TN_Grey"))
        stick((cx - 0.55, cy, 1.1), (cx - 0.55, cy, 2.9), 0.12, "TN_Rust")
        for i in range(3):
            stick((cx + 0.64, cy - 0.3 + i * 0.3, 1.05), (cx + 0.64, cy - 0.3 + i * 0.3, 1.25), 0.05, "TN_Linen")
    elif name == "Cistern":
        stick((cx, cy, 0), (cx, cy, 1.5), w * 0.45, "TN_Iron")
        stick((cx, cy, 1.5), (cx, cy, 1.58), w * 0.47, "TN_Rust")
    elif "house" in t:
        stand_in(name, cx, cy, *full, 90 * t.get("rot", 0) + 180, up)
        if name == "StandingLamp":
            lampx(cx, cy, up + 1.95, 7 * A.glow, (1, 0.8, 0.55))

for blend, x, y, yaw in A.person:
    with bpy.data.libraries.load(blend) as (src, dst):
        dst.objects = src.objects
    for o in dst.objects:
        o.location, o.rotation_euler = (-float(x), float(y), 0.02), (0, 0, math.radians(float(yaw)))
        COL.objects.link(o)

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
cam.lens, cam.clip_end, cam.clip_start = A.lens, 9000 if A.island else 2000, 0.05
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
if A.island:
    SC.view_layers[0].use_pass_z = True
bpy.ops.render.render(write_still=True)
if A.island:
    island.haze(SC, os.path.abspath(A.out))
