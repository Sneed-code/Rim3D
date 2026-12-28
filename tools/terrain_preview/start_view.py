"""Eye-level picture, or a map from above, of the whole start map with its shore, from the game's own land and plants
(docs/design/start-location.md). A preview: the game has its own light, water and materials.

  mapdump <data> 42 0 0 1000 1000 OUT <cover x0 y0 w h>       (tools/plants/preview/mapdump.cpp)
  python3 start_view.py OUT PLANTLIBRARY TEXTURES MODELS picture.jpg --cam X Y EYE --look X Y UP [--lens 24 --size 1600 900 --spp 48]
  python3 start_view.py OUT PLANTLIBRARY TEXTURES MODELS map.jpg --above 1000 --size 1600 1600
Map metres, y grows south. EYE and UP are over the ground (or the water) at the camera. TEXTURES: Poly Haven 2k maps (LAYERS, BARKS) and the sky;
MODELS: Poly Haven grass and fern folders, and the shore rocks as <kind>.glb. A plant kind the library folder lacks gets a stand-in.
"""
import argparse
import json
import math
import os
import random
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "../plants"))
import bpy  # noqa: E402
import numpy as np  # noqa: E402

import kit  # noqa: E402
import render as R  # noqa: E402

ap = argparse.ArgumentParser()
for a in ("dump", "library", "tex", "models", "out"):
    ap.add_argument(a)
ap.add_argument("--cam", nargs=3, type=float)
ap.add_argument("--look", nargs=3, type=float)
ap.add_argument("--above", type=float, help="metres across, straight down on the middle")
ap.add_argument("--lens", type=float, default=24)
ap.add_argument("--size", nargs=2, type=int, default=(1600, 900))
ap.add_argument("--spp", type=int, default=48)
ap.add_argument("--sun", nargs=5, type=float, default=(0.62, 0.35, -0.7, 4.2, 0.6), help="direction x, y (map), z, power, softness in degrees")
ap.add_argument("--exposure", type=float, default=0.55)
o = ap.parse_args()
SKY = "kloofendal_48d_partly_cloudy_puresky_2k"
info = json.load(open(o.dump + ".json"))
WATER = info["water"]
low = np.fromfile(o.dump + ".f32", np.float32)
S = int(round((len(low) ** 0.5 - 1) / 2))
low = low.reshape(2 * S + 1, 2 * S + 1)
top = np.fromfile(o.dump + ".top.f32", np.float32).reshape(2 * S + 1, 2 * S + 1)
kind = np.fromfile(o.dump + ".kind", np.uint8).reshape(S, S)
stony, kind = kind >= 64, kind % 64
WET, SAND, ROCK, ROUGH, SHALLOW, MARSH, MUD = 0, 1, 3, 4, 7, 8, 9


def ground(x, y):
    fx, fy = min(max(x * 2, 0), 2 * S - 0.01), min(max(y * 2, 0), 2 * S - 0.01)
    i, j = int(fx), int(fy)
    a, b = fx - i, fy - j
    return float(low[j, i] * (1 - a) * (1 - b) + low[j, i + 1] * a * (1 - b) + low[j + 1, i] * (1 - a) * b + low[j + 1, i + 1] * a * b)


R.scene(o.size[0], o.size[1], o.spp, f"{o.tex}/{SKY}.hdr", 1.1, o.exposure)
sc = bpy.context.scene
sc.render.use_simplify = True
sc.cycles.texture_limit_render = "2048"
sc.cycles.max_bounces, sc.cycles.transparent_max_bounces = 5, 24
if o.above:
    cam, look = np.array([S / 2, S / 2, 900.0]), np.array([S / 2, S / 2, 0.0])
else:
    foot = max(ground(*o.cam[:2]), WATER)
    cam, look = np.array([o.cam[0], o.cam[1], foot + o.cam[2]]), np.array([o.look[0], o.look[1], foot + o.look[2]])


class Nodes:
    """The few shader nodes this needs, by name."""

    def __init__(self, name):
        self.m = bpy.data.materials.new(name)
        self.m.use_nodes = True
        self.t = self.m.node_tree
        self.p = next(n for n in self.t.nodes if n.type == "BSDF_PRINCIPLED")
        self.pos = self.t.nodes.new("ShaderNodeNewGeometry")

    def link(self, value, sock):
        if isinstance(value, bpy.types.NodeSocket):
            self.t.links.new(value, sock)
        else:
            sock.default_value = value

    def math(self, op, a, b=0.0, c=0.0):
        n = self.t.nodes.new("ShaderNodeMath")
        n.operation = op
        for v, s in zip((a, b, c), n.inputs):
            self.link(v, s)
        return n.outputs[0]

    def ramp(self, v, a, b, to0=0.0, to1=1.0):
        n = self.t.nodes.new("ShaderNodeMapRange")
        n.interpolation_type = "SMOOTHSTEP"
        for i, x in enumerate((v, a, b, to0, to1)):
            self.link(x, n.inputs[i])
        return n.outputs[0]

    def noise(self, scale, detail=5.0, stretch=None):
        n = self.t.nodes.new("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value, n.inputs["Detail"].default_value = scale, detail
        self.link(self.scaled(stretch) if stretch else self.pos.outputs["Position"], n.inputs["Vector"])
        return n.outputs[0]

    def scaled(self, by):
        n = self.t.nodes.new("ShaderNodeMapping")
        n.inputs["Scale"].default_value = by if isinstance(by, tuple) else (by,) * 3
        self.link(self.pos.outputs["Position"], n.inputs["Vector"])
        return n.outputs[0]

    def mix(self, kind, a, b, f=1.0):
        n = self.t.nodes.new("ShaderNodeMix")
        n.data_type, n.blend_type = "RGBA", kind
        for v, s in ((f, n.inputs[0]), (a, n.inputs[6]), (b, n.inputs[7])):
            self.link(v, s)
        return n.outputs[2]

    def scan(self, name, metres, tint=(1, 1, 1), box=False):
        """A photo-scanned surface at real size: colour, roughness, normal. A second, bigger and turned copy breaks the repeat."""
        out = []
        blend = self.ramp(self.noise(0.31, 3.0), 0.42, 0.58)
        for k, data in (("diff", False), ("rough", True), ("nor_gl", True)):
            pair = []
            for size, turn in ((1.0, 0.0), (1.7, 1.1)):
                mp = self.t.nodes.new("ShaderNodeMapping")
                mp.inputs["Scale"].default_value = (1 / (metres * size),) * 3
                mp.inputs["Rotation"].default_value = (0, 0, turn)
                self.link(self.pos.outputs["Position"], mp.inputs["Vector"])
                im = self.t.nodes.new("ShaderNodeTexImage")
                im.image = R.image(f"{o.tex}/{name}_{k}_2k.jpg", data)
                if box:
                    im.projection, im.projection_blend = "BOX", 0.35
                self.link(mp.outputs[0], im.inputs[0])
                pair.append(im.outputs[0])
            out.append(self.mix("MIX", pair[0], pair[1], blend))
        out[0] = self.mix("MULTIPLY", out[0], (*tint, 1))
        return out

    def attr(self, name):
        n = self.t.nodes.new("ShaderNodeAttribute")
        n.attribute_name = name
        return n.outputs["Fac"]

    def finish(self, layers, strength=1.3):
        self.link(layers[0], self.p.inputs["Base Color"])
        self.link(layers[1], self.p.inputs["Roughness"])
        nm = self.t.nodes.new("ShaderNodeNormalMap")
        nm.inputs["Strength"].default_value = strength
        self.link(layers[2], nm.inputs["Color"])
        self.link(nm.outputs[0], self.p.inputs["Normal"])


def over(n, below, above, f):
    return [n.mix("MIX", a, b, f) for a, b in zip(below, above)]


def greyed(n, layers, by=0.6):
    g = n.t.nodes.new("ShaderNodeHueSaturation")
    g.inputs["Saturation"].default_value = 1 - by
    n.link(layers[0], g.inputs["Color"])
    return [g.outputs[0], *layers[1:]]


def haze(n, colour, near=700.0, far=12000.0, most=0.62):
    """The air between: far land goes pale blue."""
    d = n.t.nodes.new("ShaderNodeCameraData").outputs["View Distance"]
    return n.mix("MIX", colour, (0.50, 0.62, 0.74, 1), n.ramp(d, near, far, 0.0, most))


def grid(xs, ys, z, name):
    gx, gy = np.meshgrid(xs, ys)
    nx, ny = len(xs), len(ys)
    me = bpy.data.meshes.new(name)
    v = np.stack([gx, -gy, z], -1).reshape(-1, 3).astype(np.float32)
    i = np.arange(nx * ny, dtype=np.int32).reshape(ny, nx)
    f = np.stack([i[:-1, :-1], i[1:, :-1], i[1:, 1:], i[:-1, 1:]], -1).reshape(-1, 4)
    me.vertices.add(len(v))
    me.vertices.foreach_set("co", v.ravel())
    me.loops.add(f.size)
    me.loops.foreach_set("vertex_index", f.ravel())
    me.polygons.add(len(f))
    me.polygons.foreach_set("loop_start", np.arange(0, f.size, 4, dtype=np.int32))
    me.polygons.foreach_set("use_smooth", np.ones(len(f), bool))
    me.update(calc_edges=True)
    return me


def paint(me, name, values):
    me.attributes.new(name, "FLOAT", "POINT").data.foreach_set("value", np.asarray(values, np.float32).ravel())


def soften(a, r):
    a = np.pad(a.astype(np.float32), r, mode="edge")
    for ax in (0, 1):
        c = np.cumsum(np.insert(a, 0, 0, axis=ax), axis=ax)
        a = (np.take(c, range(2 * r + 1, c.shape[ax]), ax) - np.take(c, range(0, c.shape[ax] - 2 * r - 1), ax)) / (2 * r + 1)
    return a


# ---- plants ------------------------------------------------------------------------------------------------------------
BARK = {"thzleddu": "bark_brown_02", "tfhjaeju": "bark_platanus"}


def leaf_or_bark(name):
    kind_, rest = name.split(":", 1)
    base = rest.split(":")[0]
    if kind_ == "leaf":
        for tail in ("_young", "_orange", "_yellow", "_lichen"):
            if not os.path.exists(f"{o.library}/textures/{base}_diff.png") and base.endswith(tail):
                base = base[: -len(tail)]
        if all(os.path.exists(f"{o.library}/textures/{base}_{q}") for q in ("diff.png", "rough.jpg", "nor.jpg")):
            return R.material(":".join([kind_, base] + rest.split(":")[1:]), o.library + "/textures")
        return None  # moss, orchids and the like on the trunk: left out where their scan is missing
    if name not in R.CACHE:
        base = BARK.get(base.rstrip("m") if base.endswith("m") else base, base[:-1] if base.endswith("m") and base != "" else base)
        n = Nodes(name)
        n.finish(n.scan(base, 1.4, (0.8, 0.82, 0.72) if rest.endswith("m") else (1, 1, 1), True))
        R.CACHE[name] = n.m
    return R.CACHE[name]


MESHES = {}


def glb(mesh, lod):
    if (mesh, lod) in MESHES:
        return MESHES[(mesh, lod)]
    d = open(f"{o.library}/meshes/{mesh}_LOD{lod}.glb", "rb").read()
    n = struct.unpack("<I", d[12:16])[0]
    js, b = json.loads(d[20:20 + n]), d[28 + n:]

    def read(i):
        q = js["accessors"][i]
        c = {"VEC3": 3, "VEC2": 2, "SCALAR": 1}[q["type"]]
        return np.frombuffer(b, np.uint32 if q["componentType"] == 5125 else np.float32, q["count"] * c, js["bufferViews"][q["bufferView"]]["byteOffset"]).reshape(-1, c)
    V, N, U, F, M, mats, base = [], [], [], [], [], [], 0
    for p in js["meshes"][0]["primitives"]:
        k, rest = js["materials"][p["material"]]["name"].split("_", 1)
        for tint in kit.TINTS:
            if rest.endswith("_" + tint):
                rest = rest[: -len(tint) - 1] + ":" + tint
                break
        if leaf_or_bark(k + ":" + rest) is None:
            continue
        q, w, t = (read(p["attributes"][a]) for a in ("POSITION", "NORMAL", "TEXCOORD_0"))
        V.append(np.stack([q[:, 0], -q[:, 2], q[:, 1]], -1))
        N.append(np.stack([w[:, 0], -w[:, 2], w[:, 1]], -1))
        U.append(np.stack([t[:, 0], 1 - t[:, 1]], -1))
        f = read(p["indices"]).reshape(-1, 3).astype(int) + base
        F.append(f)
        M.append(np.full(len(f), len(mats)))
        mats.append(k + ":" + rest)
        base += len(q)

    class B:
        pass
    B.mats, arrays = [], tuple(np.concatenate(q) for q in (V, N, U, F, M))
    B.arrays = staticmethod(lambda: arrays)
    me = R.mesh(B, o.library + "/textures", mesh)
    for x in mats:
        me.materials.append(leaf_or_bark(x))
    MESHES[(mesh, lod)] = me
    return me


def palm(seed):
    """A coconut palm ten metres tall: a leaning ringed trunk, fronds of bent leaflets. A stand-in for the library's."""
    if ("palm", seed) in MESHES:
        return MESHES[("palm", seed)]
    r = random.Random(seed)
    v, f, m, bend = [], [], [], r.uniform(0.8, 2.2)
    at = lambda t: (bend * math.sin(t * math.pi / 2) ** 1.5, 0.0, 9.0 * t)
    for k in range(41):
        c, w = at(k / 40), (0.15 + 0.14 * math.exp(-k / 3)) * (1 - 0.25 * k / 40) + (0.008 if k % 2 else 0)
        v += [(c[0] + w * math.cos(a * math.pi / 5), c[1] + w * math.sin(a * math.pi / 5), c[2]) for a in range(10)]
        if k:
            for a in range(10):
                i, j = (k - 1) * 10 + a, (k - 1) * 10 + (a + 1) % 10
                f.append((i, j, j + 10, i + 10))
                m.append(0)
    tip = at(1.0)
    for q in range(24):
        az, el, long_ = q * 2.39996, r.uniform(-0.45, 1.3), r.uniform(3.6, 4.6)
        p, pts = np.array(tip), []
        for k in range(25):
            pts.append(p.copy())
            e = el - 1.5 * (k / 24) ** 1.3
            p = p + np.array([math.cos(az) * math.cos(e), math.sin(az) * math.cos(e), math.sin(e)]) * long_ / 24
        side = np.array([-math.sin(az), math.cos(az), 0])
        dry = 2 if el < -0.3 else 1
        for k in range(24):  # the rib
            b = len(v)
            w = side * 0.035 * (1 - k / 26)
            v += [tuple(pts[k] - w), tuple(pts[k] + w), tuple(pts[k + 1] + w), tuple(pts[k + 1] - w)]
            f.append((b, b + 1, b + 2, b + 3))
            m.append(3)
        for k in range(8, 96):
            u = k / 96
            i = min(23, int(u * 24))
            d = pts[i + 1] - pts[i]
            root, d = pts[i] + d * (u * 24 - i), d / np.linalg.norm(d)
            up = np.cross(d, side) if np.cross(d, side)[2] > 0 else -np.cross(d, side)
            for s in (-1, 1):
                ln = 0.82 * math.sin(math.pi * (0.12 + 0.8 * u)) ** 0.6 * r.uniform(0.85, 1.1)
                out = side * s + d * (0.7 + 0.6 * u) + up * r.uniform(0.15, 0.5)
                out /= np.linalg.norm(out)
                a, e = root + out * ln * 0.5, root + out * ln - np.array([0, 0, ln * r.uniform(0.25, 0.55)])
                w, b = d * 0.022, len(v)
                v += [tuple(root - w), tuple(root + w), tuple(a + w * 1.2), tuple(a - w * 1.2), tuple(e)]
                f += [(b, b + 1, b + 2, b + 3), (b + 3, b + 2, b + 4)]
                m += [dry, dry]
    me = bpy.data.meshes.new("palm")
    me.from_pydata([tuple(map(float, x)) for x in v], [], f)
    n = Nodes("palmTrunk")
    n.finish(n.scan("palm_bark", 1.0, (1, 1, 1), True))
    me.materials.append(n.m)
    for name, c in (("palmLeaf", (0.075, 0.15, 0.025, 1)), ("palmDry", (0.23, 0.14, 0.06, 1)), ("palmRib", (0.17, 0.2, 0.06, 1))):
        n = Nodes(name)
        n.link(n.mix("MULTIPLY", c, n.mix("MIX", (0.55, 0.6, 0.5, 1), (1.45, 1.35, 1.2, 1), n.noise(2.3, 6.0))), n.p.inputs["Base Color"])
        n.p.inputs["Roughness"].default_value = 0.42
        n.p.inputs["Subsurface Weight"].default_value = 0.0
        me.materials.append(n.m)
    me.polygons.foreach_set("material_index", m)
    MESHES[("palm", seed)] = me
    return me


def gltf(path):
    """The meshes of a file, each moved to its foot."""
    if path in MESHES:
        return MESHES[path]
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    bpy.context.view_layer.update()
    got = []
    for ob in sorted(set(bpy.data.objects) - before, key=lambda q: q.name):
        if ob.type == "MESH":
            ob.data.transform(ob.matrix_world)
            c = np.empty(len(ob.data.vertices) * 3, np.float32)
            ob.data.vertices.foreach_get("co", c)
            c = c.reshape(-1, 3)
            c -= [*(c.min(0)[:2] + c.max(0)[:2]) / 2, c.min(0)[2]]
            ob.data.vertices.foreach_set("co", c.ravel())
            got.append((ob.data, float(c[:, 2].max())))
        bpy.data.objects.remove(ob)
    MESHES[path] = got
    return got


MODELS = {}
for name, s in json.load(open(os.path.join(HERE, "../../data/defs/Rules/PlantModels.json")))[0]["species"].items():
    for a in s["ages"].values():
        for e in a:
            MODELS[e["mesh"]] = (name, e)
HAVE = {m for m in MODELS if os.path.exists(f"{o.library}/meshes/{m}_LOD2.glb")}
PALMS = ("Palm", "Pandanus")
GRASS = ("Grass", "Rush", "Reed", "SpiderPlant", "BroadBlade")
NONE = ("Lily", "Litter", "Fungi", "Lichen", "Mushrooms", "Vine", "Ivy", "Liana", "Hanging", "Climbing", "Log", "Trunk", "Stump", "Chunk", "Branch", "Snag", "Roots", "Orchid", "BirdsNest")
bushes = sorted((m for m in HAVE if MODELS[m][0] in ("ThicketShrub", "ShrubRoundleaf", "SeaHibiscus") and "dead" not in m and "dying" not in m), key=lambda m: MODELS[m][1]["top"])
herbs = sorted(m for m in HAVE if MODELS[m][0] in ("MeadowHerbs", "SeedlingCarpet") and "dead" not in m and "dying" not in m)
facing = math.atan2(look[1] - cam[1], look[0] - cam[0])
half = math.atan(18 / o.lens) + 0.12
count, stood = {}, {}
cols = bpy.context.scene.collection.objects


def put(me, x, y, z, turn, s, sz=None):
    ob = bpy.data.objects.new("p", me)
    ob.location, ob.rotation_euler, ob.scale = (x, -y, z), (0, 0, turn), (s, s, sz or s)
    cols.link(ob)


crowns = np.zeros((S, S), np.float32)
for line in open(o.dump + ".txt"):
    mesh, *num, how = line.split()
    x, y, z, yaw, s, sz = map(float, num)
    name, e = MODELS[mesh]
    tall = e["top"] * s
    if how == "plant" and tall > 4:
        crowns[min(S - 1, int(y)), min(S - 1, int(x))] = 1
    d = math.hypot(x - cam[0], y - cam[1])
    if o.above:
        if tall < 2.5 or how in ("cover", "hang", "side"):
            continue
        lod = 2
    else:
        if d < 0.5 or d > (45 if how == "cover" else 90 if tall < 1.5 else 260 if tall < 4 else 1500):
            continue
        turn = (math.atan2(y - cam[1], x - cam[0]) - facing + math.pi) % (2 * math.pi) - math.pi
        if abs(turn) > half + math.atan2(e["radius"] * s, max(d, 0.1)) and d > 20:
            continue
        r = d / (max(tall, e["radius"] * s) + 0.35)
        lod = 0 if r < 6 else 1 if r < 14 else 2 if r < 40 else 3
    roll = int(x * 97 + y * 193)
    a = -math.radians(yaw)
    if mesh in HAVE:
        put(glb(mesh, lod), x, y, z, a + (math.pi * 1.5 if how == "side" else 0), s, sz)
    elif name.endswith(PALMS) or name in PALMS:
        put(palm(roll % 5), x, y, z - 0.05, a, max(tall, 1.0) / 11.0)
    elif any(q in name for q in NONE):
        stood[name] = stood.get(name, 0) + 1
        continue
    elif any(q in name for q in GRASS):
        got = gltf(f"{o.models}/{('grass_medium_01', 'grass_medium_02')[roll % 2]}/{('grass_medium_01', 'grass_medium_02')[roll % 2]}.gltf")
        me, h = got[roll // 2 % len(got)]
        put(me, x, y, z, a, min(max(tall, 0.25) / max(h, 0.1), 2.2))
    elif "Fern" in name and tall < 2:
        got = gltf(f"{o.models}/fern_02/fern_02.gltf")
        me, h = got[roll % len(got)]
        put(me, x, y, z, a, min(max(tall, 0.3) / max(h, 0.1), 2.5))
    elif tall < 0.8:
        m = herbs[roll % len(herbs)]
        put(glb(m, max(lod, 1)), x, y, z, a, s)
    else:
        m = bushes[roll % len(bushes)]
        put(glb(m, max(lod, 1)), x, y, z, a, tall / MODELS[m][1]["top"])
    count[name] = count.get(name, 0) + 1
print("plants", sum(count.values()), "left out", stood, flush=True)

# ---- the shore's rocks and driftwood --------------------------------------------------------------------------------------
for line in open(o.dump + ".props"):
    name, *num = line.split()
    if name.startswith("CliffPlant"):  # the green on the ledges
        x, y, z, yaw, s = map(float, num[:5])
        if int(x * 31 + y * 57) % 5 > 2 or not o.above and not 3 < math.hypot(x - cam[0], y - cam[1]) < 700:
            continue
        tree = "Tree" in name
        m = bushes[int(x * 97 + y * 193) % len(bushes)]
        put(glb(m, 3), x, y, z - 0.3, -math.radians(yaw), (6.0 if tree else 1.6) * s / MODELS[m][1]["top"])
        continue
    path = f"{o.models}/{name}.glb"
    if os.path.exists(path):
        x, y, z, yaw, sx, sy, sz_, lean = map(float, num)
        for me, _ in gltf(path):
            ob = bpy.data.objects.new("rock", me)
            ob.location, ob.rotation_euler, ob.scale = (x, -y, z), (0, 0, -math.radians(yaw)), (sx, sy, sz_)
            cols.link(ob)

# ---- the ground ------------------------------------------------------------------------------------------------------------
step = 1
z = top[::2 * step, ::2 * step]
bare = low[::2 * step, ::2 * step]
axis = np.arange(0, S + 1, step, dtype=np.float32)
corner = lambda a: soften(np.pad(a.astype(np.float32), ((0, 1), (0, 1)), mode="edge"), 1)
me = grid(axis, axis, z, "ground")
paint(me, "sand", corner(np.isin(kind, (WET, SAND, SHALLOW))))
paint(me, "rock", corner(kind == ROCK))
paint(me, "rough", corner((kind == ROUGH) | (stony & (kind != ROCK))))
paint(me, "mud", corner(np.isin(kind, (MARSH, MUD))))
paint(me, "under", np.clip(soften(np.pad(crowns, ((0, 1), (0, 1))), 6) * 45, 0, 1))
n = Nodes("land")
up = n.t.nodes.new("ShaderNodeSeparateXYZ")
n.link(n.pos.outputs["True Normal"], up.inputs[0])
high = n.t.nodes.new("ShaderNodeSeparateXYZ")
n.link(n.pos.outputs["Position"], high.inputs[0])
wob = n.math("SUBTRACT", n.noise(0.45, 7.0), 0.5)
edge = lambda name: n.ramp(n.math("ADD", n.attr(name), n.math("MULTIPLY", wob, 0.8)), 0.38, 0.62)
land = over(n, n.scan("leafy_grass", 2.4, (0.34, 0.55, 0.20)), n.scan("aerial_grass_rock", 5.0, (0.36, 0.55, 0.24)), n.ramp(n.noise(0.05, 4.0), 0.45, 0.6))
land = over(n, land, n.scan("brown_mud_leaves_01", 1.9, (0.75, 0.70, 0.60)), edge("under"))
land = over(n, land, n.scan("coral_mud_01", 2.5, (0.6, 0.55, 0.45)), edge("mud"))
dry = over(n, n.scan("coast_sand_01", 2.6, (1.34, 1.20, 0.98)), n.scan("coast_sand_03", 3.1, (1.30, 1.17, 0.95)), n.ramp(n.noise(0.09, 4.0), 0.42, 0.6))
damp = n.scan("damp_beach_sand", 2.4, (1.0, 0.88, 0.70))
damp[1] = n.math("MULTIPLY", damp[1], 0.45)
beach = over(n, damp, dry, n.ramp(n.math("ADD", high.outputs[2], n.math("MULTIPLY", wob, 0.35)), WATER + 0.12, WATER + 0.42))
line = n.math("ADD", high.outputs[2], n.math("MULTIPLY", n.math("SUBTRACT", n.noise(0.07, 5.0), 0.5), 0.35))
wrack = n.math("MULTIPLY", n.math("MULTIPLY", n.ramp(line, WATER + 0.40, WATER + 0.47), n.ramp(line, WATER + 0.62, WATER + 0.50)), n.ramp(n.noise(2.6, 9.0), 0.50, 0.60))
beach = over(n, beach, n.scan("brown_mud_leaves_01", 1.1, (0.8, 0.68, 0.5)), wrack)
beach[0] = n.mix("MULTIPLY", beach[0], n.mix("MIX", (0.82, 0.80, 0.77, 1), (1.12, 1.10, 1.08, 1), n.noise(0.5, 9.0)))
land = over(n, land, beach, edge("sand"))
stone = over(n, greyed(n, n.scan("rock_face_03", 5.5, (0.75, 0.80, 0.84), True)), n.scan("mossy_rock", 7.0, (0.8, 0.8, 0.76), True), n.ramp(n.noise(0.06, 4.0), 0.42, 0.58))
stone[0] = n.mix("MULTIPLY", stone[0], n.mix("MIX", (0.6, 0.62, 0.58, 1), (1.15, 1.1, 1.02, 1), n.noise(0.35, 8.0, (1, 1, 0.12))))  # rain streaks
green = n.scan("leafy_grass", 3.0, (0.42, 0.55, 0.28))
moss = over(n, stone, green, n.math("MULTIPLY", n.ramp(n.math("ADD", up.outputs[2], n.math("MULTIPLY", wob, 0.7)), 0.55, 0.85), 0.92))
land = over(n, land, n.scan("coast_land_rocks_01", 4.0, (0.8, 0.78, 0.72), True), edge("rough"))
land = over(n, land, moss, edge("rock"))
n.finish(land)
lump = n.t.nodes.new("ShaderNodeBump")
lump.inputs["Strength"].default_value, lump.inputs["Distance"].default_value = 0.5, 0.12
n.link(n.math("ADD", n.noise(2.2, 3.0), n.math("MULTIPLY", n.noise(5.0, 2.0, (1, 2.6, 1)), 0.5)), lump.inputs["Height"])
n.link(n.p.inputs["Normal"].links[0].from_socket, lump.inputs["Normal"])
n.link(lump.outputs[0], n.p.inputs["Normal"])
me.materials.append(n.m)
R.place(me, name="ground")
fine = bpy.data.textures.new("lumps", "CLOUDS")
fine.noise_scale, fine.noise_depth = 6.0, 5
ob = bpy.context.scene.objects["ground"]
group = ob.vertex_groups.new(name="rock")
hard = corner(kind == ROCK).ravel()
group.add(np.nonzero(hard > 0.3)[0].tolist(), 1.0, "REPLACE")
for scale, strength in ((14.0, 3.0), (3.5, 1.4)):  # the game lays scanned cliffs over these faces; here they are roughened
    tx = bpy.data.textures.new("lumps", "CLOUDS")
    tx.noise_scale, tx.noise_depth = scale, 4
    dp = ob.modifiers.new("lumps", "DISPLACE")
    dp.texture, dp.strength, dp.vertex_group, dp.texture_coords, dp.direction = tx, strength, "rock", "GLOBAL", "NORMAL"

# ---- the land past the map ---------------------------------------------------------------------------------------------------
far = np.fromfile(o.dump + ".far.f32", np.float32).reshape(601, 601, 2)
fx = 500.0 + 40.0 * np.arange(-300, 301)
fz = far[:, :, 0].copy()
inside = (fx > 0) & (fx < S)
fz[np.ix_(inside, inside)] = -60  # the map itself is drawn above
def finer(a, k):
    """Bent, not flat, between the 40 m points."""
    from_ = np.arange(a.shape[0], dtype=np.float32)
    to = np.linspace(0, a.shape[0] - 1, (a.shape[0] - 1) * k + 1)
    a = np.stack([np.interp(to, from_, c) for c in a.T], 1)
    return np.stack([np.interp(to, from_, c) for c in a], 0).astype(np.float32)


sharp = finer(fz, 4)
round_ = np.where(sharp > -50, soften(sharp, 3), sharp)
fine_x = np.linspace(fx[0], fx[-1], len(sharp))
rough_ = finer(np.random.default_rng(3).normal(size=(601, 601)), 4) * 5 + np.random.default_rng(4).normal(size=sharp.shape) * 1.8
me = grid(fine_x, fine_x, round_ + np.where(round_ > WATER + 6, rough_ * np.clip((round_ - WATER) / 40, 0, 1.6), 0), "far")
n = Nodes("far")
up = n.t.nodes.new("ShaderNodeSeparateXYZ")
n.link(n.pos.outputs["True Normal"], up.inputs[0])
wob = n.math("SUBTRACT", n.noise(0.006, 9.0), 0.5)
crown = n.mix("MIX", (0.006, 0.017, 0.006, 1), (0.024, 0.048, 0.015, 1), n.noise(0.09, 6.0))
rocky = n.mix("MIX", (0.07, 0.07, 0.062, 1), (0.20, 0.195, 0.175, 1), n.noise(0.02, 10.0, (1, 1, 0.25)))
col = n.mix("MIX", rocky, crown, n.ramp(n.math("ADD", up.outputs[2], n.math("MULTIPLY", wob, 0.6)), 0.38, 0.56))
high = n.t.nodes.new("ShaderNodeSeparateXYZ")
n.link(n.pos.outputs["Position"], high.inputs[0])
col = n.mix("MIX", (0.55, 0.47, 0.34, 1), col, n.ramp(high.outputs[2], WATER + 0.8, WATER + 2.5))
n.link(haze(n, col), n.p.inputs["Base Color"])
n.p.inputs["Roughness"].default_value = 0.95
bump = n.t.nodes.new("ShaderNodeBump")
bump.inputs["Strength"].default_value, bump.inputs["Distance"].default_value = 0.9, 14.0
n.link(n.noise(0.07, 7.0), bump.inputs["Height"])
n.link(bump.outputs[0], n.p.inputs["Normal"])
me.materials.append(n.m)
R.place(me, name="far")

# ---- the water ---------------------------------------------------------------------------------------------------------------
def water(me, depth):
    paint(me, "depth", depth)
    if "sea" not in bpy.data.materials:
        n = Nodes("sea")
        d = n.attr("depth")
        deep = 0.22 if o.above else 1.0  # from above the sky does not shine off it
        body = n.mix("MIX", (0.05 * deep, 0.44 * deep, 0.40 * deep, 1), (0.004, 0.07 * deep, 0.12 * deep, 1), n.ramp(d, 0.4, 6.0))
        foam = n.math("MULTIPLY", n.ramp(d, 0.17, 0.01), n.ramp(n.noise(0.9, 12.0, (1, 1, 1)), 0.46, 0.60))
        n.link(n.mix("MIX", body, (0.85, 0.88, 0.88, 1), foam), n.p.inputs["Base Color"])
        if o.above:
            n.p.inputs["Specular IOR Level"].default_value = 0.1
        clear = n.math("SUBTRACT", 1.0, n.math("POWER", 2.718, n.math("MULTIPLY", d, -1.5)))
        n.link(n.math("MAXIMUM", n.math("MULTIPLY", n.math("ADD", clear, 0.06), n.ramp(d, 0.0, 0.03)), foam), n.p.inputs["Alpha"])
        n.link(n.mix("MIX", (0.06, 0.06, 0.06, 1), (0.7, 0.7, 0.7, 1), foam), n.p.inputs["Roughness"])
        n.p.inputs["IOR"].default_value = 1.33
        bump = n.t.nodes.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value, bump.inputs["Distance"].default_value = 0.55, 0.35
        n.link(n.math("ADD", n.noise(0.16, 6.0, (0.6, 1.6, 1)), n.math("MULTIPLY", n.noise(1.6, 5.0), 0.16)), bump.inputs["Height"])
        n.link(bump.outputs[0], n.p.inputs["Normal"])
    me.materials.append(bpy.data.materials["sea"])
    R.place(me, name="water")


depth = WATER - bare
wet = soften(depth > 0, 2) > 0
water(grid(axis, axis, np.where(wet, WATER, -80.0), "near water"), np.maximum(depth, 0))
fz = np.where(far[:, :, 1] > -900, far[:, :, 1], -80.0)
fd = np.where(far[:, :, 1] > -900, np.maximum(far[:, :, 1] - far[:, :, 0], 0.3), 0)
spread = np.isfinite(fz) & (soften(far[:, :, 1] > -900, 1) > 0)
fz = np.where(spread, WATER - 0.03, -80.0)
fz[np.ix_((fx > 60) & (fx < S - 60), (fx > 60) & (fx < S - 60))] = -80
water(grid(fx, fx, fz, "far water"), fd)

R.sun((o.sun[0], -o.sun[1], o.sun[2]), o.sun[3], angle=o.sun[4])
R.camera((cam[0], -cam[1], cam[2]), (look[0], -look[1] + (1e-3 if o.above else 0), look[2]), lens=o.lens)
c = bpy.context.scene.camera
c.data.clip_end = 40000
if o.above:
    c.data.type, c.data.ortho_scale = "ORTHO", o.above
    c.rotation_euler = (0, 0, 0)
R.shoot(os.path.abspath(o.out))
