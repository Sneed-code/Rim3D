"""
Eye-level picture of a real piece of the start map, plants placed as the game places them (mapdump.cpp).

  python3 map_view.py <dump prefix> <x0> <y0> <w> <h> <library> <hdri folder> out.jpg --cam X Y EYE --look X Y UP [--lens 24 --size 1600 900 --spp 48 --sun ...]
Map metres, y grows south; the picture is mirrored back, so left and right are as in the game. Blender only: the game has its own light.
"""
import argparse
import json
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import bpy  # noqa: E402
import numpy as np  # noqa: E402

import kit  # noqa: E402
import render as R  # noqa: E402

ap = argparse.ArgumentParser()
for a in ("dump", "x0", "y0", "w", "h", "library", "hdri", "out"):
    ap.add_argument(a)
ap.add_argument("--cam", nargs=3, type=float, required=True)
ap.add_argument("--look", nargs=3, type=float, required=True)
ap.add_argument("--lens", type=float, default=24)
ap.add_argument("--size", nargs=2, type=int, default=(1600, 900))
ap.add_argument("--spp", type=int, default=48)
ap.add_argument("--far", type=float, default=150)
ap.add_argument("--sky", default="kloofendal_48d_partly_cloudy_puresky_2k")
ap.add_argument("--env", type=float, default=1.3)
ap.add_argument("--sun", nargs=5, type=float, default=(-0.5, -0.45, -0.75, 4.5, 0.8), help="direction x y z, power, softness in degrees")
ap.add_argument("--exposure", type=float, default=0.5)
ap.add_argument("--floor", default="brown_mud_leaves_01", help="under trees")
ap.add_argument("--open", default="forrest_ground_01", help="where no tree stands")
ap.add_argument("--wind", type=float, default=0, help="strength; --time says when")
ap.add_argument("--time", type=float, default=0)
ap.add_argument("--film", type=int, default=0, help="this many pictures, 1/12 s apart, out0000.jpg and on; needs --wind")
ap.add_argument("--texture", default="2048")
ap.add_argument("--person", nargs=2, type=float, help="a 1.75 m post figure for size at this spot")
o = ap.parse_args()
x0, y0, w, h = (float(v) for v in (o.x0, o.y0, o.w, o.h))
Z = np.fromfile(o.dump + ".f32", np.float32).reshape(int(2 * h) + 1, int(2 * w) + 1)


def ground(x, y):
    fx, fy = np.clip((np.asarray(x, float) - x0) * 2, 0, Z.shape[1] - 1.001), np.clip((np.asarray(y, float) - y0) * 2, 0, Z.shape[0] - 1.001)
    i, j = fx.astype(int), fy.astype(int)
    a, b = fx - i, fy - j
    return Z[j, i] * (1 - a) * (1 - b) + Z[j, i + 1] * a * (1 - b) + Z[j + 1, i] * (1 - a) * b + Z[j + 1, i + 1] * a * b


cam = np.array([o.cam[0], o.cam[1], ground(o.cam[0], o.cam[1]) + o.cam[2]])
look = np.array([o.look[0], o.look[1], ground(o.cam[0], o.cam[1]) + o.look[2]])
R.scene(o.size[0], o.size[1], o.spp, f"{o.hdri}/{o.sky}.hdr", o.env, o.exposure)
sc = bpy.context.scene
sc.render.use_simplify = True
sc.cycles.texture_limit_render = o.texture
sc.cycles.max_bounces = 5
sc.cycles.transparent_max_bounces = 24

WIND = None
if o.wind:
    sys.path.insert(0, os.path.dirname(HERE))
    import wind_check as WIND  # noqa: E402
    LIB = json.load(open(os.path.join(HERE, "../../../data/defs/Rules/PlantModels.json")))[0]["species"]
    INFO = {e["mesh"]: (s["attach"], e, "still" in s) for s in LIB.values() for a in s["ages"].values() for e in a}

CACHE = {}
SWAYS = []  # mesh, its still vertices in cm, which are leaf, delay, wind settings


def glb(mesh, lod, key=None):
    if (mesh, lod, key) in CACHE:
        return CACHE[(mesh, lod, key)]
    d = open(f"{o.library}/meshes/{mesh}_LOD{lod}.glb", "rb").read()
    n = struct.unpack("<I", d[12:16])[0]
    js, b = json.loads(d[20:20 + n]), d[28 + n:]

    def read(i):
        q = js["accessors"][i]
        c = {"VEC3": 3, "VEC2": 2, "SCALAR": 1}[q["type"]]
        return np.frombuffer(b, np.uint32 if q["componentType"] == 5125 else np.float32, q["count"] * c, js["bufferViews"][q["bufferView"]]["byteOffset"]).reshape(-1, c)
    V, N, U, F, M, mats, base = [], [], [], [], [], [], 0
    for p in js["meshes"][0]["primitives"]:
        q = read(p["attributes"]["POSITION"])
        V.append(np.stack([q[:, 0], -q[:, 2], q[:, 1]], -1))
        q = read(p["attributes"]["NORMAL"])
        N.append(np.stack([q[:, 0], -q[:, 2], q[:, 1]], -1))
        t = read(p["attributes"]["TEXCOORD_0"])
        U.append(np.stack([t[:, 0], 1 - t[:, 1]], -1))
        f = read(p["indices"]).reshape(-1, 3).astype(int) + base
        F.append(f)
        M.append(np.full(len(f), len(mats)))
        kind, rest = js["materials"][p["material"]]["name"].split("_", 1)
        for tint in kit.TINTS:
            if rest.endswith("_" + tint):
                rest = rest[: -len(tint) - 1] + ":" + tint
                break
        mats.append(kind + ":" + rest)
        base += len(q)
    if WIND and mesh in INFO:
        attach, e, still = INFO[mesh]
        s = WIND.settings((e["top"] - e["bottom"] if attach == "CanopyHang" else e["top"]) * 100, attach, still)
        leaf = np.concatenate([np.full(len(v), m.startswith("leaf")) for v, m in zip(V, mats)])
        still_cm = np.concatenate(V) * 100
        V = [(still_cm + WIND.offset(still_cm, leaf, o.time + (key or 0) * 1.7, s, o.wind)) / 100]

    class B:
        pass
    B.mats, arrays = mats, tuple(np.concatenate(q) for q in (V, N, U, F, M))
    B.arrays = staticmethod(lambda: arrays)
    CACHE[(mesh, lod, key)] = R.mesh(B, o.library + "/textures", mesh)
    if WIND and mesh in INFO:
        SWAYS.append((CACHE[(mesh, lod, key)], still_cm, leaf, (key or 0) * 1.7, s))
    return CACHE[(mesh, lod, key)]


MODELS = {e["mesh"]: e for s in json.load(open(os.path.join(HERE, "../../../data/defs/Rules/PlantModels.json")))[0]["species"].values() for a in s["ages"].values() for e in a}
facing = math.atan2(look[1] - cam[1], look[0] - cam[0])
half = math.atan(18 / o.lens) + 0.12
tris = made = 0
stems = []
for line in open(o.dump + ".txt"):
    mesh, *num, how = line.split()
    x, y, z, yaw, s, sz = map(float, num)
    d = math.hypot(x - cam[0], y - cam[1])
    e = MODELS[mesh]
    if how == "plant" and e["top"] * s > 4:
        stems.append((x, y))
    size = max(e["top"] - min(e["bottom"], 0), e["radius"]) * s
    if d > (60 if how == "cover" else 96 if how == "edge" else o.far) or d < 0.35 or (how in ("cover", "edge") and d < 0.7):
        continue
    turn = (math.atan2(y - cam[1], x - cam[0]) - facing + math.pi) % (2 * math.pi) - math.pi
    if abs(turn) > half + math.atan2(e["radius"] * s, max(d, 0.1)) and d > 14:
        continue
    r = d / (size + 0.35)
    lod = 0 if r < 9 or d < 8 else 1 if r < 45 else 2  # Nanite keeps far more than the four levels do
    yaw = math.radians(yaw) - (math.pi / 2 if how == "side" else 0)
    # Mirrored: y south becomes -y, and a turn runs the other way. What faces +Y keeps facing outward.
    turned = -yaw + (math.pi if how == "side" else 0)
    ob = R.place(glb(mesh, lod, int(x * 3 + y * 5) % 3 if WIND else None), x, -y, z, turned, s)
    ob.scale[2] = sz
    tris += len(ob.data.polygons)
    made += 1

step = 0.5
nx, ny = Z.shape[1], Z.shape[0]
gx, gy = np.meshgrid(x0 + np.arange(nx) * step, y0 + np.arange(ny) * step)
V = np.stack([gx, -gy, Z], -1).reshape(-1, 3)
I = np.arange(nx * ny).reshape(ny, nx)
F = np.stack([I[:-1, :-1], I[1:, :-1], I[1:, 1:], I[:-1, 1:]], -1).reshape(-1, 4)
me = bpy.data.meshes.new("ground")
me.from_pydata(V.tolist(), [], F.tolist())
me.polygons.foreach_set("use_smooth", [True] * len(F))
m = bpy.data.materials.new("ground")
m.use_nodes = True
t = m.node_tree
p = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")
geo = t.nodes.new("ShaderNodeNewGeometry")


def tex(name, scale, data, turn=0.0):
    mp = t.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (scale,) * 3
    mp.inputs["Rotation"].default_value = (0, 0, turn)
    t.links.new(geo.outputs["Position"], mp.inputs["Vector"])
    im = t.nodes.new("ShaderNodeTexImage")
    im.image = R.image(f"{o.hdri}/{name}_2k.jpg", data)
    t.links.new(mp.outputs[0], im.inputs[0])
    return im.outputs[0]


def mix(kind, a, b, f=1.0):
    n = t.nodes.new("ShaderNodeMix")
    n.data_type, n.blend_type = "RGBA", kind
    for sock, v in ((n.inputs[0], f), (n.inputs[6], a), (n.inputs[7], b)):
        if isinstance(v, bpy.types.NodeSocket):
            t.links.new(v, sock)
        else:
            sock.default_value = v
    return n.outputs[2]


from scipy.spatial import cKDTree  # noqa: E402
near = cKDTree(stems).query(np.stack([gx.ravel(), gy.ravel()], -1), k=2)[0].mean(1) if len(stems) > 2 else np.full(gx.size, 99.0)
att = me.attributes.new("under", "FLOAT", "POINT")
att.data.foreach_set("value", np.clip((9 - near) / 6, 0, 1).astype(np.float32))
under = t.nodes.new("ShaderNodeAttribute")
under.attribute_name = "under"
noise = t.nodes.new("ShaderNodeTexNoise")
noise.inputs["Scale"].default_value = 0.6
noise.inputs["Detail"].default_value = 8
t.links.new(geo.outputs["Position"], noise.inputs["Vector"])
add = t.nodes.new("ShaderNodeMath")
add.inputs[1].default_value = -0.5
t.links.new(noise.outputs[0], add.inputs[0])
add2 = t.nodes.new("ShaderNodeMath")
t.links.new(add.outputs[0], add2.inputs[0])
t.links.new(under.outputs["Fac"], add2.inputs[1])
ramp = t.nodes.new("ShaderNodeMapRange")
ramp.inputs[1].default_value, ramp.inputs[2].default_value = 0.35, 0.6
t.links.new(add2.outputs[0], ramp.inputs[0])
col = mix("MIX", mix("MULTIPLY", tex(o.open + "_diff", 0.5, False, 0.7), (0.24, 0.31, 0.15, 1)), mix("MULTIPLY", tex(o.floor + "_diff", 0.55, False), (0.45, 0.40, 0.33, 1)), ramp.outputs[0])
t.links.new(col, p.inputs["Base Color"])
nm = t.nodes.new("ShaderNodeNormalMap")
nm.inputs["Strength"].default_value = 1.4
t.links.new(mix("MIX", tex(o.open + "_nor_gl", 0.5, True, 0.7), tex(o.floor + "_nor_gl", 0.55, True), ramp.outputs[0]), nm.inputs["Color"])
t.links.new(nm.outputs[0], p.inputs["Normal"])
p.inputs["Roughness"].default_value = 0.9
me.materials.append(m)
R.place(me)
if o.person:
    px, py = o.person
    import mathutils  # noqa: F401
    z = float(ground(px, py))
    b = kit.Builder(0)
    b.tube([(0, 0, 0), (0, 0, 1.75)], 0.02, "bark:bark_willow", 8)
    R.place(R.mesh(b, o.library + "/textures", "post"), px, -py, z)
R.sun((o.sun[0], -o.sun[1], o.sun[2]), o.sun[3], angle=o.sun[4])
R.camera((cam[0], -cam[1], cam[2]), (look[0], -look[1], look[2]), lens=o.lens)
print("plants", made, "Mtris", round(tris / 1e6, 1), "meshes", len(CACHE), flush=True)
if o.film:
    sc.render.use_persistent_data = True
    for i in range(o.film):
        for me, still_cm, leaf, late, s in SWAYS:
            moved = (still_cm + WIND.offset(still_cm, leaf, o.time + i / 12 + late, s, o.wind)) / 100
            me.vertices.foreach_set("co", moved.astype(np.float32).ravel())
            me.update()
        R.shoot(f"{os.path.abspath(o.out)[:-4]}{i:04d}.jpg")
else:
    R.shoot(os.path.abspath(o.out))
