"""Photo-real eye-level view of a generated forest (Blender 5.3 Cycles).

  blender -b --python scene_real.py -- <forest.json> <out.jpg> <view> [spp] [width]

Every plant, prop, floor patch and path comes from colony::forest's own JSON; this file only swaps in scanned
models and lights them. Views are named below. Preview only: Unreal draws the game its own way.
"""
import json
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "render"))
import assetlib as A
import treegen as T

argv = sys.argv[sys.argv.index("--") + 1:]
SRC, OUT, VIEW = argv[:3]
SPP = int(argv[3]) if len(argv) > 3 else 64
WIDTH = int(argv[4]) if len(argv) > 4 else 1600

VIEWS = {
    # cam x,y  target x,y  eye height, target height, lens, hdri, hdri yaw, strength, sun dir, sun strength, haze, exposure
    "trail": dict(near=46, hdri="kloofendal_48d_partly_cloudy_puresky", sky=1.5, sun=(-0.35, 0.55, -0.75), sunk=6.5, haze=0.006, exp=1.5),
    "mangrove": dict(near=46, hdri="kloofendal_48d_partly_cloudy_puresky", sky=1.1, sun=(0.55, 0.35, -0.62), sunk=4.5, haze=0.004, exp=0.35, water=True),
    "bamboo": dict(near=40, hdri="kloofendal_48d_partly_cloudy_puresky", sky=1.5, sun=(-0.5, 0.45, -0.72), sunk=6.0, haze=0.010, exp=0.9, water=True),
    "cloud": dict(near=46, hdri="kloofendal_overcast_puresky", sky=1.1, sun=(-0.35, 0.45, -0.8), sunk=0.6, haze=0.030, exp=0.7),
    "river": dict(near=46, hdri="kloofendal_48d_partly_cloudy_puresky", sky=1.2, sun=(0.45, 0.5, -0.7), sunk=5.0, haze=0.005, exp=0.45, water=True),
}
V = VIEWS[VIEW]
cam_xy = [float(x) for x in os.environ["CAM"].split(",")]  # x,y,eye,tx,ty,tz_above_ground,lens
J = json.load(open(SRC))
W, H = J["region"]["w"], J["region"]["h"]
elev = np.array(J["elevation"], dtype=np.float32).reshape(H, W)
terr = np.array(J["terrain"]).reshape(H, W)
stand = np.array(J["stand"]).reshape(H, W)
path = np.array(J["path"], dtype=np.float32).reshape(H, W)
R = random.Random(7)
A.reset()


def bil(a, x, y):
    x, y = np.clip(np.asarray(x) - 0.5, 0, W - 1.001), np.clip(np.asarray(y) - 0.5, 0, H - 1.001)
    i, j = x.astype(int), y.astype(int)
    fx, fy = x - i, y - j
    return (a[j, i] * (1 - fx) + a[j, i + 1] * fx) * (1 - fy) + (a[j + 1, i] * (1 - fx) + a[j + 1, i + 1] * fx) * fy


def blur(a, n=2):
    for _ in range(n):
        p = np.pad(a, 1, mode="edge")
        a = (p[:-2, 1:-1] + p[2:, 1:-1] + p[1:-1, :-2] + p[1:-1, 2:] + 2 * p[1:-1, 1:-1]) / 6
    return a


elev_s = blur(elev, 2)
path_s = blur(path, 2)
cx, cy = cam_xy[0], cam_xy[1]


def gz(x, y):
    return float(bil(elev_s, np.array([x]), np.array([y]))[0])


# ---- ground ----------------------------------------------------------------------------------------------------
def ground_material():
    m = bpy.data.materials.new("ForestGround")
    n = A.Nodes(m)
    geo = n.new("ShaderNodeNewGeometry")
    pos = geo.outputs["Position"]
    att = n.new("ShaderNodeVertexColor", layer_name="mask")
    sep = n.new("ShaderNodeSeparateColor")
    n.link(att.outputs[0], sep.inputs[0])
    pathm, wetm, mossm = sep.outputs
    layers = {"cloud": ["wdjkeed", "vktfeilaw", "sfjmafua", "tjckaf3g"], "mangrove": ["sb0oaalp", "peDhI20", "pjEw30", "tkkncg0o"],
              "bamboo": ["pcjnD2", "tjzocdto", "pcjne2", "tfqgdckk"]}.get(VIEW, ["tjzocdto", "wdjkeed", "tfqgdckk", "vktfeilaw"])

    def scan(i, tile, rot):
        mp = n.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (1 / tile,) * 3
        mp.inputs["Rotation"].default_value = (0, 0, rot)
        n.link(pos, mp.inputs[0])
        mm = A.maps_of(A.ms_dir(i))
        return (n.tex(mm["BaseColor"], vec=mp.outputs[0]), n.tex(mm["Roughness"], True, mp.outputs[0]), n.tex(mm["Displacement"], True, mp.outputs[0]))

    col, rough, hgt = scan(layers[0], 2.1, 0.0)
    for k, i in enumerate(layers[1:]):
        c2, r2, h2 = scan(i, 2.0 + 0.23 * k, 0.7 + k * 1.1)
        nz = n.noise(0.23 + 0.13 * k, 5, pos)
        f = n.ramp(n.math("ADD", nz, n.math("MULTIPLY", n.math("SUBTRACT", h2, hgt), 0.35)), 0.47, 0.57)
        col, rough, hgt = n.mix(f, col, c2), n.mix(f, rough, r2), n.mix(f, hgt, h2)
    # trodden trail
    c2, r2, h2 = scan("xdhhdgd", 2.4, 0.4)
    f = n.ramp(n.math("ADD", pathm, n.math("MULTIPLY", n.noise(1.3, 6, pos), 0.5)), 0.80, 1.15)
    f = n.math('MULTIPLY', f, 0.85)
    col, rough, hgt = n.mix(f, col, n.hsv(c2, 0.5, 0.85, 0.34)), n.mix(f, rough, r2), n.mix(f, hgt, h2)
    # moss cushions
    f = n.ramp(n.math("ADD", n.math("MULTIPLY", mossm, 0.55), n.noise(0.9, 8, pos)), 0.86, 0.98)
    moss = n.mix(n.noise(45, 3, pos), (0.022, 0.036, 0.006), (0.085, 0.12, 0.02))
    col = n.mix(f, col, moss)
    # damp and wet
    wet = n.ramp(n.math("ADD", wetm, n.math("MULTIPLY", n.noise(0.6, 5, pos), 0.45)), 0.35, 1.15)
    col = n.hsv(col, 0.5, 1.08, n.math("SUBTRACT", 1.0, n.math("MULTIPLY", wet, 0.5)))
    rough = n.math("MULTIPLY", rough, n.math("SUBTRACT", 1.0, n.math("MULTIPLY", wet, 0.62)))
    p = n.new("ShaderNodeBsdfPrincipled")
    n.link(col, p.inputs["Base Color"])
    n.link(rough, p.inputs["Roughness"])
    bp = n.new("ShaderNodeBump")
    bp.inputs["Distance"].default_value = 0.05
    n.link(hgt, bp.inputs["Height"])
    n.link(bp.outputs[0], p.inputs["Normal"])
    n.link(p.outputs[0], n.out.inputs[0])
    return m


def build_ground():
    step = 0.25
    xs = np.arange(0, W + 1e-3, step)
    ys = np.arange(0, H + 1e-3, step)
    X, Y = np.meshgrid(xs, ys)
    Z = bil(elev_s, X, Y).astype(np.float64)
    rng = np.random.default_rng(3)
    for span, amp in ((2.4, 0.07), (0.9, 0.035), (0.5, 0.018)):
        g = rng.random((int(H / span) + 3, int(W / span) + 3))
        u, v = X / span, Y / span
        i, j = u.astype(int), v.astype(int)
        fx, fy = u - i, v - j
        fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
        Z += amp * ((g[j, i] * (1 - fx) + g[j, i + 1] * fx) * (1 - fy) + (g[j + 1, i] * (1 - fx) + g[j + 1, i + 1] * fx) * fy - 0.5) * 2
    P = bil(path_s, X, Y)
    Z -= 0.10 * np.clip(P * 1.5, 0, 1)
    wetg = blur(np.isin(terr, (0, 5, 6, 7)).astype(np.float32), 3)
    mossg = blur(np.isin(stand, (9, 4, 7)).astype(np.float32), 3)
    r, c = X.shape
    me = bpy.data.meshes.new("ground")
    me.vertices.add(r * c)
    me.vertices.foreach_set("co", np.stack([X, Y, Z], -1).astype(np.float32).reshape(-1))
    idx = np.arange(r * c).reshape(r, c)
    q = np.stack([idx[:-1, :-1], idx[:-1, 1:], idx[1:, 1:], idx[1:, :-1]], -1).reshape(-1)
    me.loops.add(len(q))
    me.loops.foreach_set("vertex_index", q.astype(np.int32))
    me.polygons.add(len(q) // 4)
    me.polygons.foreach_set("loop_start", np.arange(0, len(q), 4, dtype=np.int32))
    me.polygons.foreach_set("use_smooth", np.ones(len(q) // 4, dtype=bool))
    me.update(calc_edges=True)
    ca = me.color_attributes.new("mask", "FLOAT_COLOR", "POINT")
    rgba = np.stack([P, bil(wetg, X, Y), bil(mossg, X, Y), np.ones_like(P)], -1).astype(np.float32)
    ca.data.foreach_set("color", rgba.reshape(-1))
    me.materials.append(ground_material())
    A.place(me, (0, 0, 0), name="Ground")


def water(level):
    m = bpy.data.materials.new("Water")
    n = A.Nodes(m)
    pos = n.new("ShaderNodeNewGeometry").outputs["Position"]
    p = n.new("ShaderNodeBsdfPrincipled")
    p.inputs["Base Color"].default_value = (0.055, 0.060, 0.026, 1) if VIEW != "mangrove" else (0.05, 0.075, 0.05, 1)
    p.inputs["Roughness"].default_value = 0.03
    p.inputs["IOR"].default_value = 1.33
    p.inputs["Transmission Weight"].default_value = 0.45
    bp = n.new("ShaderNodeBump")
    bp.inputs["Distance"].default_value = 0.02
    n.link(n.math("ADD", n.noise(1.6, 3, pos), n.math("MULTIPLY", n.noise(7.0, 2, pos), 0.25)), bp.inputs["Height"])
    n.link(bp.outputs[0], p.inputs["Normal"])
    n.link(p.outputs[0], n.out.inputs[0])
    me = bpy.data.meshes.new("water")
    me.from_pydata([(-300, -300, level), (W + 300, -300, level), (W + 300, H + 300, level), (-300, H + 300, level)], [], [(0, 1, 2, 3)])
    me.materials.append(m)
    A.place(me, (0, 0, 0), name="Water")


# ---- plants ----------------------------------------------------------------------------------------------------
def ms(i, pick=None, **kw):
    out = A.ms_model(i, **kw)
    return [out[k] for k in pick if k < len(out)] if pick else [m for m in out if A.dims(m).z > 0.12]


used = {p["def"] for p in J["plants"]}
kit = {}


def need(d, fn):
    if d in used:
        kit[d] = [(m, A.dims(m).z) for m in fn()]


G = dict(val=1.0, sat=0.92)
wh = T.whorl_protos("teak")
ws = T.whorl_protos("kapok", 2, length=0.13, ratio=0.4, tint=(0.62, 0.74, 0.42))
wm = T.whorl_protos("mang", 3, length=0.10, ratio=0.5, tint=(0.42, 0.62, 0.34))
wo = T.whorl_protos("oak", 4, length=0.12, ratio=0.42, tint=(0.44, 0.60, 0.36), val=0.5)
wy = T.whorl_protos("young", 5, length=0.22, ratio=0.42, tint=(0.75, 0.86, 0.45), val=0.62)
lt = T.twig_protos([("island_tree_01", [1, 2])])
MOSSY = 0.45 if VIEW == "cloud" else 0.0  # cloud forest trunks are furred with moss
bark0 = T.bark
T.bark = lambda name, tex, moss=0.0, **k: bark0(name, tex, moss=min(1.0, moss + MOSSY), **k)
bp = T.bark("plat", "bark_platanus", moss=0.45, val=0.62)
bc = T.bark("camphor", "japanese_camphor_bark", moss=0.35, val=0.40, tint=(0.95, 0.88, 0.80))
bh = T.bark("hack", "japanese_hackberry_bark", moss=0.45, val=0.62)
bs = T.bark("syc", "japanese_sycamore", moss=0.30, val=0.60)
bw = T.bark("wil", "bark_willow", moss=0.55, val=0.7)
bo = T.bark("oak", "jolcham_oak_bark_01", moss=0.5, val=0.62)
need("Plant_TreeKapok", lambda: [
    T.broadleaf(1, "kapok_a", 46, 13, 12, 0.72, bp, ws, 2.6, buttress=6, but_reach=2.0, but_height=3.8, pads=34, attract=2000, step=0.85, leaves=6000),
    T.broadleaf(12, "kapok_b", 43, 11, 12, 0.66, bs, ws, 2.6, buttress=5, but_reach=1.6, but_height=3.0, pads=30, attract=1800, step=0.85, leaves=5200, wobble=0.16)])
need("Plant_TreeTeak", lambda: [
    T.broadleaf(2, "teak_a", 24, 5.6, 9, 0.36, bc, wh + wh + lt, 2.2, pads=26, attract=1100, leaves=2200, buttress=4, but_reach=0.55, but_height=1.3),
    T.broadleaf(22, "teak_b", 21, 5.0, 8, 0.32, bh, wh, 2.2, pads=24, attract=1000, leaves=2000, wobble=0.17),
    T.broadleaf(23, "teak_c", 25, 6.0, 9, 0.38, bs, wh, 2.3, pads=26, attract=1100, leaves=2300, buttress=5, but_reach=0.8, but_height=1.8)])
need("Plant_TreeOak", lambda: [
    T.broadleaf(31, "oak_a", 21, 6.0, 9, 0.38, bo, wo, 2.0, pads=28, attract=1200, leaves=2600, wobble=0.2),
    T.broadleaf(32, "oak_b", 18, 5.2, 8, 0.34, bw, wo, 2.0, pads=26, attract=1000, leaves=2300, wobble=0.24)])
need("Plant_TreeCecropia", lambda: [
    T.broadleaf(41, "cec_a", 15, 3.6, 5.5, 0.19, bs, wy, 2.0, pads=16, attract=500, leaves=750, wobble=0.12),
    T.broadleaf(42, "cec_b", 13, 3.2, 5.0, 0.17, bp, wy, 2.0, pads=14, attract=450, leaves=650, wobble=0.15)])
need("Plant_TreePoplar", lambda: [T.broadleaf(51, "pop_a", 17, 2.6, 9, 0.20, bs, wh, 1.7, pads=20, attract=700, leaves=1300, flat=0.0)])
need("Plant_TreeWillow", lambda: [
    T.broadleaf(61, "wil_a", 11, 4.6, 6, 0.30, bw, wo, 1.7, pads=24, attract=900, leaves=2200, wobble=0.25, step=0.45, up=-0.1),
    T.broadleaf(62, "wil_b", 9.5, 4.2, 5.5, 0.27, bw, wm, 1.7, pads=22, attract=800, leaves=2200, wobble=0.28, step=0.45, up=0.0)])
need("Plant_TreeCloudLaurel", lambda: [
    T.broadleaf(70 + k, f"laurel_{k}", 9 + k, 4.0, 5.6, 0.28, bw if k % 2 else bo, wm, 1.35, pads=22, attract=750, leaves=2400, wobble=0.30, step=0.4) for k in range(3)])
need("Plant_TreePine", lambda: [T.broadleaf(80, "pine_a", 20, 3.4, 12, 0.27, T.bark("pine", "pine_bark", val=0.8, moss=0.2), wo, 1.6, pads=26, attract=1000, leaves=2200, flat=0.0)])
need("Plant_TreeMangrove", lambda: [T.mangrove(90 + k, f"mang_{k}", 7.5 + k * 0.8, 3.4, wm, 15 + 2 * k) for k in range(3)])
need("Plant_Bamboo", lambda: [T.bamboo_clump(100 + k, f"bamboo_{k}", 10 + 4 * k, 10 + k, 0.45 + 0.15 * k) for k in range(4)])
need("Plant_TreePalm", lambda: [T.palm(110 + k, f"palm_{k}", 8 + 1.5 * k, T.proto(A.ms_model("rkqjj", val=0.95)[k]), 0.05 + 0.05 * k) for k in range(3)])
need("Plant_TreeFern", lambda: [T.tree_fern(120 + k, f"tfern_{k}", 1.6 + 0.7 * k, 20 + 2 * k, 1.8 + 0.12 * k) for k in range(4)] + ([T.banana(130 + k, f"banana_{k}", 1.7 + 0.5 * k, 8 + k) for k in range(2)] if VIEW != "cloud" else []))
need("Plant_Alocasia", lambda: ms("sjli7", **G) + ms("siroZ", **G) + A.ph_model("anthurium_botany_01")[3:] + ms("ud4geejja", [2, 3, 6], **G))
need("Plant_Bush", lambda: ms("tjejafeia", **G) + ms("shqke", **G) + ms("sesmJ", **G) + ms("ukgkcilia", **G) + A.ph_model("pachira_aquatica_01")[:6] + ms("sklku", **G))
need("Plant_Chokevine", lambda: A.ph_model("pachira_aquatica_01")[1:6] + ms("siroZ", **G) + ms("rmAsg", **G))
need("Plant_Brambles", lambda: ms("sklku", **G) + A.ph_model("searsia_lucida")[2:5] + ms("seEoW", **G))
need("Plant_Berry", lambda: A.ph_model("searsia_lucida")[1:5] + ms("sklku", **G))
need("Plant_Healroot", lambda: A.ph_model("calathea_orbifolia_01")[2:] + A.ph_model("anthurium_botany_01")[2:])
need("Plant_Fern", lambda: ms("rhDso", **G) + ms("rmAsg", **G) + ms("sbslY", **G) + ms("wdvlditia", **G) + ms("vmkpdbeia", [0, 3, 4, 5, 6], **G) + ms("seEoW", **G) + A.ph_model("fern_02"))
need("Plant_SwampReed", lambda: ms("vdtmcbeia", **G) + ms("tbdpec3r", **G))
need("Plant_TallGrass", lambda: ms("tbdpec3r", **G) + ms("vczndjqja", **G))
need("Plant_Grass", lambda: ms("wiljearqx", **G) + ms("vlkhcbxia", **G))
MOSS = [A.ms_model("sjBby")[0]]


def fix(d, fallback):
    if d in kit and not kit[d]:
        kit[d] = kit.get(fallback, [])


print("KIT", {k: len(v) for k, v in kit.items()}, flush=True)

near = V["near"]
climb = [(T.climber(140 + k, f"climb_{k}", 1.0, 5 + 1.6 * k, 60 + 18 * k), 5 + 1.6 * k) for k in range(4)]
lianas = [T.liana(150 + k, f"liana_{k}", 16) for k in range(5)]
loops = [T.liana(160 + k, f"loop_{k}", 9, True) for k in range(3)]
view = Vector((cam_xy[3] - cx, cam_xy[4] - cy, 0)).normalized()
counts = {}
for p in J["plants"]:
    d = p["def"]
    x, y = p["x"], p["y"]
    dx, dy = x - cx, y - cy
    dist = math.hypot(dx, dy)
    if d not in kit or not kit[d]:
        continue
    ahead = dx * view.x + dy * view.y
    big = p["tree"] or d == "Plant_TreeFern"
    if not big and (dist > near or ahead < -2.5 or dist < 0.9):
        continue
    if big and (dist < (4.0 if d == 'Plant_TreeFern' else 2.2) or ahead < -30):
        continue
    if VIEW == "mangrove" and not big and terr[int(y), int(x)] in (0, 5, 6, 7) and d not in ("Plant_SwampReed", "Plant_TallGrass"):
        continue  # leafy shade plants do not stand in salt water
    if d == "Plant_Bamboo" and dist < 3.0:
        continue
    r = random.Random(int(x * 1000) * 7919 + int(y * 1000))
    me, h0 = kit[d][r.randrange(len(kit[d]))]
    tall = p["th"] + p["ch"]
    if d == "Plant_Bamboo":  # one sim bamboo stands for a culm or two; draw every third as a clump
        if r.random() > 0.34:
            continue
        tall = max(tall, 7.5)
    if not big:
        tall = max(0.16, tall * 1.15)
        if d in ("Plant_Bush", "Plant_Alocasia"):
            tall *= r.uniform(0.9, 1.5)
    s = tall / max(h0, 0.1)
    if not big:
        s = min(s, 1.6)
    if d == "Plant_TreeFern":
        s = max(0.75, min(s, 1.35))
    sw = s * (0.9 + 0.2 * r.random())
    z = gz(x, y)
    A.place(me, (x, y, z - 0.03), p["yaw"], (sw, sw, s), (p["lean"], 0))
    counts[d] = counts.get(d, 0) + 1
    # climbers and hanging vines on trunks near the camera
    wetland = VIEW == "mangrove"
    if p["tree"] and dist < 34 and p["tr"] > 0.16 and d not in ("Plant_TreePalm", "Plant_Bamboo", "Plant_TreeMangrove"):
        if r.random() < 0.55:
            c, ch = climb[r.randrange(4)]
            rr = p["tr"] * (1.12 if d != "Plant_TreeKapok" else 1.0)
            k = 0.85 + 0.4 * r.random()
            o = A.place(c, (x, y, z + (0.0 if d != "Plant_TreeKapok" else 2.5)), r.uniform(0, 360), (1, 1, k))
            # keep leaves their own size: move the climber ring in or out instead of scaling it
            o.location.x += (rr - 1.0) * math.cos(o.rotation_euler.z)
            o.location.y += (rr - 1.0) * math.sin(o.rotation_euler.z)
        for _ in range(r.choice((0, 1, 1, 2, 3)) if not wetland else 0):
            a, q = r.uniform(0, 6.28), r.uniform(1.0, 3.2)
            if math.hypot(x + math.cos(a) * q - cx, y + math.sin(a) * q - cy) > 3:
                A.place(lianas[r.randrange(5)], (x + math.cos(a) * q, y + math.sin(a) * q, z - 0.2), r.uniform(0, 360), r.uniform(0.9, 1.25))
        if r.random() < 0.18:
            A.place(loops[r.randrange(3)], (x, y, z + r.uniform(4, 9)), r.uniform(0, 360), r.uniform(0.7, 1.2))

# ---- dressing props --------------------------------------------------------------------------------------------
PR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "data", "defs", "Rules", "ForestRules.json")
cat = next(d for d in json.load(open(PR)) if d["defName"] == "ForestProps")
cat = {q["kind"]: q for q in (cat["props"] if isinstance(cat, dict) else cat)}
LOG = dict(moss=0.5, val=0.8)
cache = {}


def prop_mesh(kind):
    if kind in cache:
        return cache[kind]
    src = cat[kind]["source"]
    out = None
    try:
        if src.startswith("megascans:"):
            i = src.split(":")[1]
            out = A.ms_model(i, **({} if cat[kind]["group"] in ("understory_accent", "epiphyte", "leaf_litter_decal", "liana_vine", "coastal_drift") else LOG))
        elif src.startswith("polyhaven:") and os.path.isdir(f"{A.PH}/m/{src.split(':')[1]}"):
            out = A.ph_model(src.split(":")[1])
        elif "polyhaven:rock_moss" in src:
            out = A.ph_model(src.split("polyhaven:")[1].rstrip(")"))
    except Exception as e:
        print("no prop", kind, repr(e))
    cache[kind] = out
    return out


for q in J["props"]:
    dist = math.hypot(q["x"] - cx, q["y"] - cy)
    if dist > near or dist < 1.6 or q["kind"].startswith("Forest_Mangrove") or q["group"] in ("liana_vine", "epiphyte", "trunk_moss", "bracket_fungi"):
        continue
    if VIEW == "mangrove" and q["group"] == "understory_accent":
        continue
    if q["group"] == "buttress_root" or "surface" in q["kind"].lower():
        continue
    ms_ = prop_mesh(q["kind"])
    if not ms_:
        continue
    r = random.Random(int(q["x"] * 997) + int(q["y"] * 3571))
    me = ms_[r.randrange(len(ms_))]
    sz, dm = cat[q["kind"]]["sizeM"], A.dims(me)
    k = max(sz) / max(dm) * (q["sx"] + q["sy"]) / 2
    if q["group"] == "fallen_log":  # logs are stretched along their length only
        k = tuple(k0 * f / max(d0, 0.02) for k0, f, d0 in zip(sz, (q["sx"], q["sy"], q["sz"]), dm))
    z = gz(q["x"], q["y"])
    A.place(me, (q["x"], q["y"], z - dm.z * (k[2] if isinstance(k, tuple) else k) * 0.18), q["yaw"], k, (q["lean"] * 0.3, 0))
    counts[q["group"]] = counts.get(q["group"], 0) + 1

# ---- fine litter close to the camera ---------------------------------------------------------------------------
if VIEW != "mangrove":
    leaves = [m for i in ("rbrkA", "rbtnZ", "rbtpO") for m in A.ms_model(i)]
    sticks = [m for i in ("vdqjfjhiw", "vdsvfcliw", "vbuldjbjw", "vcthciziw", "vcwkfhziw") for m in A.ms_model(i)]
    clumps = A.ms_model("xdbccj1") + A.ms_model("xdboaji") + A.ms_model("tkwqbbofa")
    for _ in range(2600):
        a = math.atan2(view.y, view.x) + R.uniform(-0.75, 0.75)
        q = 1.2 + 15 * R.random() ** 1.3
        x, y = cx + math.cos(a) * q, cy + math.sin(a) * q
        if not (1 < x < W - 1 and 1 < y < H - 1) or terr[int(y), int(x)] in (0, 5):
            continue
        on = float(bil(path_s, np.array([x]), np.array([y]))[0])
        if R.random() < on * 0.45:
            continue
        me = R.choice(leaves if R.random() < 0.72 else sticks)
        A.place(me, (x, y, gz(x, y) + 0.015), R.uniform(0, 360), R.uniform(0.7, 1.3), (R.uniform(-9, 9), R.uniform(-9, 9)))
    for _ in range(26):
        a = math.atan2(view.y, view.x) + R.uniform(-0.8, 0.8)
        q = R.uniform(3, 20)
        x, y = cx + math.cos(a) * q, cy + math.sin(a) * q
        if 1 < x < W - 1 and 1 < y < H - 1 and terr[int(y), int(x)] == 2 and float(bil(path_s, np.array([x]), np.array([y]))[0]) < 0.1:
            A.place(R.choice(clumps), (x, y, gz(x, y) - 0.05), R.uniform(0, 360), R.uniform(0.6, 1.0))
else:
    pn = [T.pneumatophores(170 + k, f"pn_{k}") for k in range(4)]
    for p in J["plants"]:
        if p["def"] == "Plant_TreeMangrove" and math.hypot(p["x"] - cx, p["y"] - cy) < 30:
            for _ in range(5):
                a, q = R.uniform(0, 6.28), R.uniform(0.8, 3.2)
                x, y = p["x"] + math.cos(a) * q, p["y"] + math.sin(a) * q
                A.place(R.choice(pn), (x, y, gz(x, y)), R.uniform(0, 360), R.uniform(0.8, 1.3))

build_ground()
if V.get("water"):
    lvl = {"mangrove": float(os.environ.get("WATER", "0.12")), "bamboo": -0.05, "river": -0.05}[VIEW]
    water(lvl)
print("PLACED", counts, len(bpy.data.objects), flush=True)

# ---- light and camera ------------------------------------------------------------------------------------------
s = A.setup_render(WIDTH, WIDTH * 9 // 16, SPP, V["hdri"], V["sky"], float(os.environ.get("HDRYAW", "0")), exposure=V["exp"])
A.sun(V["sun"], V["sunk"], 0.53)
if V["haze"]:
    m = bpy.data.materials.new("Haze")
    n = A.Nodes(m)
    vs = n.new("ShaderNodeVolumeScatter")
    vs.inputs["Color"].default_value = (0.86, 0.95, 0.88, 1)
    vs.inputs["Density"].default_value = V["haze"]
    vs.inputs["Anisotropy"].default_value = 0.55
    n.link(vs.outputs[0], n.out.inputs["Volume"])
    bpy.ops.mesh.primitive_cube_add(size=1, location=(cx, cy, gz(cx, cy) + 22))
    o = bpy.context.object
    o.scale = (190, 190, 60)
    o.data.materials.append(m)
z0 = gz(cx, cy) if not V.get("water") else max(gz(cx, cy), lvl)
A.camera((cx, cy, z0 + cam_xy[2]), (cam_xy[3], cam_xy[4], gz(cam_xy[3], cam_xy[4]) + cam_xy[5]), cam_xy[6])
A.auto_expose(float(os.environ.get('BRIGHT', '0.30')))
A.render(OUT)
