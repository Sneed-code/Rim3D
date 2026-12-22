"""Photo-real eye-level view of generated highways (Blender 5.3 Cycles).

  CAM=x,y,eye,tx,ty,tz,lens blender -b --python scene_real.py -- <out.json> <mesh.json> <pic.jpg> [spp] [width] [day|dusk|night]

Decks, parapets and paint are the C++ swept meshes; piers, stalls, lamps and wear come from HighwayGen's records. This
file only dresses them with photo scans and free scanned models. Preview only.
"""
import json
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "render"))
import assetlib as A

argv = sys.argv[sys.argv.index("--") + 1:]
SRC, MESH, OUT = argv[:3]
SPP = int(argv[3]) if len(argv) > 3 else 24
WIDTH = int(argv[4]) if len(argv) > 4 else 1280
TIME = argv[5] if len(argv) > 5 else "dusk"
P, M = json.load(open(SRC)), json.load(open(MESH))["meshes"]
C = [float(v) for v in os.environ["CAM"].split(",")]
EYE = Vector(C[:3])
NEAR = float(os.environ.get("NEAR", "75"))
R = random.Random(7)
A.reset()


def near(x, y, d=NEAR):
    return math.hypot(x - EYE.x, y - EYE.y) < d


# ---- materials -------------------------------------------------------------------------------------------------
def blend(name, a, b, tile_a, tile_b, uv=True, streaks=0.0, wet=0.0, val=1.0, moss=0.0, tracks=False, tint=(1, 1, 1)):
    """Two scans mixed in ragged patches, plus rain streaks, damp and tyre wear."""
    if name in A._mats:
        return A._mats[name]
    m = bpy.data.materials.new(name)
    n = A.Nodes(m)
    pos = n.new("ShaderNodeNewGeometry").outputs["Position"]

    def coord(tile):
        mp = n.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (1 / tile,) * 3
        n.link(n.new("ShaderNodeUVMap").outputs[0] if uv else pos, mp.inputs["Vector"])
        return mp.outputs[0]
    ca, cb = coord(tile_a), coord(tile_b)
    f = n.ramp(n.noise(0.13, 9, pos), 0.44, 0.58)
    kw = dict(box=not uv)
    col = n.mix(f, n.tex(a["BaseColor"], vec=ca, **kw), n.tex(b["BaseColor"], vec=cb, **kw))
    rough = n.mix(f, n.tex(a["Roughness"], True, ca, **kw), n.tex(b["Roughness"], True, cb, **kw))
    if tint != (1, 1, 1) or val != 1.0:
        col = n.mix(1.0, col, tuple(t * val for t in tint), "MULTIPLY")
    big = n.ramp(n.noise(0.05, 6, pos), 0.35, 0.7)
    col = n.mix(n.math("MULTIPLY", big, 0.35), col, n.mix(1.0, col, (0.62, 0.60, 0.56), "MULTIPLY"))
    if tracks:  # tyres polish and darken two bands per 3.5 m lane; v runs across the road
        sep = n.new("ShaderNodeSeparateXYZ")
        n.link(n.new("ShaderNodeUVMap").outputs[0], sep.inputs[0])
        w = n.math("ABSOLUTE", n.math("SINE", n.math("MULTIPLY", sep.outputs[1], math.pi / 1.75)))
        w = n.math("MULTIPLY", n.ramp(w, 0.5, 1.0), n.ramp(n.noise(0.3, 5, pos), 0.3, 0.6))
        col = n.mix(n.math("MULTIPLY", w, 0.45), col, n.mix(1.0, col, (0.55, 0.55, 0.56), "MULTIPLY"))
        rough = n.math("SUBTRACT", rough, n.math("MULTIPLY", w, 0.12), clamp=True)
    if streaks:
        mp = n.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (2.6, 2.6, 0.10)
        n.link(pos, mp.inputs["Vector"])
        st = n.math("MULTIPLY", n.ramp(n.noise(1.0, 8, mp.outputs[0]), 0.48, 0.72), streaks)
        nz = n.new("ShaderNodeSeparateXYZ")
        n.link(n.new("ShaderNodeNewGeometry").outputs["Normal"], nz.inputs[0])
        side = n.math("SUBTRACT", 1.0, n.math("ABSOLUTE", nz.outputs[2]), clamp=True)
        st = n.math("MULTIPLY", st, side)
        col = n.mix(st, col, (0.045, 0.043, 0.036))
    if moss:
        g = n.math("MULTIPLY", n.ramp(n.noise(0.7, 9, pos), 0.52, 0.66), moss)
        col = n.mix(g, col, (0.05, 0.075, 0.025))
    if wet:
        pud = n.math("MULTIPLY", n.ramp(n.noise(0.22, 5, pos), 0.47, 0.60), wet)
        col = n.mix(pud, col, n.mix(1.0, col, (0.45, 0.45, 0.47), "MULTIPLY"))
        rough = n.mix(pud, rough, 0.06)
    p = n.new("ShaderNodeBsdfPrincipled")
    n.link(col, p.inputs["Base Color"])
    n.link(rough, p.inputs["Roughness"])
    nm = n.new("ShaderNodeNormalMap")
    n.link(n.mix(f, n.tex(a["Normal"], True, ca, **kw), n.tex(b["Normal"], True, cb, **kw)), nm.inputs["Color"])
    if uv:
        if wet:
            n.link(n.math("SUBTRACT", 1.0, n.math("MULTIPLY", pud, 0.92)), nm.inputs["Strength"])
        n.link(nm.outputs[0], p.inputs["Normal"])
    else:  # box mapping has no tangent frame: use the luminance as a gentle bump
        bp = n.new("ShaderNodeBump")
        bp.inputs["Strength"].default_value = 0.35
        bp.inputs["Distance"].default_value = 0.02
        n.link(n.tex(a["Roughness"], True, ca, box=True), bp.inputs["Height"])
        n.link(bp.outputs[0], p.inputs["Normal"])
    n.link(p.outputs[0], n.out.inputs[0])
    A._mats[name] = m
    return m


def plain(name, col, rough=0.5, metal=0.0, emit=0.0, through=0.0):
    if name in A._mats:
        return A._mats[name]
    m = bpy.data.materials.new(name)
    n = A.Nodes(m)
    p = n.new("ShaderNodeBsdfPrincipled")
    pos = n.new("ShaderNodeNewGeometry").outputs["Position"]
    d = n.math("MULTIPLY", n.ramp(n.noise(3, 9, pos), 0.45, 0.7), 0.5)
    n.link(n.mix(d, col, tuple(c * 0.5 for c in col)), p.inputs["Base Color"])
    p.inputs["Roughness"].default_value, p.inputs["Metallic"].default_value = rough, metal
    if emit:
        p.inputs["Emission Color"].default_value = (*col, 1)
        p.inputs["Emission Strength"].default_value = emit
    last = p.outputs[0]
    if through:  # cloth and paper let some light through
        t = n.new("ShaderNodeBsdfTranslucent")
        t.inputs[0].default_value = (*col, 1)
        mx = n.new("ShaderNodeMixShader")
        mx.inputs[0].default_value = through
        n.link(last, mx.inputs[1]); n.link(t.outputs[0], mx.inputs[2])
        last = mx.outputs[0]
    n.link(last, n.out.inputs[0])
    A._mats[name] = m
    return m


T = A.ph_tex_maps
WET = 0.9 if TIME != "day" else 0.5
ASPHALT = blend("asphalt", T("asphalt_02"), T("clean_asphalt"), 3.0, 2.4, wet=WET * 0.8, tracks=True, val=0.9)
STREET = blend("street", T("asphalt_01"), T("worn_asphalt"), 3.0, 3.0, wet=WET, val=0.85)
CONC = blend("conc", T("concrete_wall_006"), T("brushed_concrete"), 3.0, 2.6, streaks=0.65, moss=0.12)
PIER = blend("pier", T("concrete_wall_008"), T("concrete_wall_003"), 3.0, 3.0, uv=False, streaks=0.75, moss=0.35)
RAIL = blend("rail", T("concrete_wall_003"), T("brushed_concrete"), 2.4, 2.0, streaks=0.7, moss=0.18)
PAVE = blend("pave", T("concrete_pavement_02"), T("damaged_concrete_floor"), 2.4, 3.0, wet=WET, val=0.8)
STEEL = plain("steel", (0.30, 0.31, 0.32), 0.42, 0.9)
DARK = plain("dark", (0.03, 0.03, 0.033), 0.4)
GALV = plain("galv", (0.40, 0.42, 0.43), 0.5, 0.8)
RUST = A.solid_material("rust", T("rusty_metal_02"), box=1.0)
WOODT = A.solid_material("woodt", T("wood_table_worn"), box=1.0, val=0.9)


def paint_mat():
    m = bpy.data.materials.new("paint")
    n = A.Nodes(m)
    pos = n.new("ShaderNodeNewGeometry").outputs["Position"]
    p, t, mx = n.new("ShaderNodeBsdfPrincipled"), n.new("ShaderNodeBsdfTransparent"), n.new("ShaderNodeMixShader")
    n.link(n.mix(n.ramp(n.noise(1.5, 8, pos), 0.4, 0.75), (0.72, 0.71, 0.66), (0.42, 0.41, 0.38)), p.inputs["Base Color"])
    p.inputs["Roughness"].default_value = 0.55
    n.link(n.ramp(n.noise(5.0, 12, pos, 0.75), 0.36, 0.44), mx.inputs[0])
    n.link(t.outputs[0], mx.inputs[1]); n.link(p.outputs[0], mx.inputs[2]); n.link(mx.outputs[0], n.out.inputs[0])
    return m


# ---- mesh helpers ----------------------------------------------------------------------------------------------
def raw_mesh(name, pos, uv, idx, mat):
    pos = np.asarray(pos, "f").reshape(-1, 3)
    idx = np.asarray(idx, "i4")
    me = bpy.data.meshes.new(name)
    me.vertices.add(len(pos)); me.vertices.foreach_set("co", pos.reshape(-1))
    me.loops.add(len(idx)); me.loops.foreach_set("vertex_index", idx)
    n = len(idx) // 3
    me.polygons.add(n)
    me.polygons.foreach_set("loop_start", np.arange(n, dtype="i4") * 3)
    l = me.uv_layers.new(name="UVMap")
    l.data.foreach_set("uv", np.asarray(uv, "f").reshape(-1, 2)[idx].reshape(-1))
    me.materials.append(mat)
    me.update(calc_edges=True)
    return A.place(me, (0, 0, 0), name=name)


def box(size, loc, mat, yaw=0.0, bevel=0.0, parent=None, taper=1.0):
    x, y, z = (s / 2 for s in size)
    t = taper  # lower face scale across (hammerheads)
    me = bpy.data.meshes.new("box")
    me.from_pydata([(-x, -y * t, -z), (x, -y * t, -z), (x, y * t, -z), (-x, y * t, -z), (-x, -y, z), (x, -y, z), (x, y, z), (-x, y, z)], [],
                   [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)])
    me.uv_layers.new(name="UVMap")
    for poly in me.polygons:
        ax = max(range(3), key=lambda i: abs(poly.normal[i]))
        for li in poly.loop_indices:
            c = me.vertices[me.loops[li].vertex_index].co
            me.uv_layers[0].data[li].uv = (c.y, c.z) if ax == 0 else (c.x, c.z) if ax == 1 else (c.x, c.y)
    me.materials.append(mat)
    o = A.place(me, loc, yaw)
    if bevel:
        b = o.modifiers.new("b", "BEVEL")
        b.width, b.segments, b.limit_method = bevel, 2, "ANGLE"
    if parent:
        o.parent = parent
    return o


def tube(pts, r, mat, parent=None, segs=8):
    cu = bpy.data.curves.new("tube", "CURVE")
    cu.dimensions, cu.bevel_depth, cu.bevel_resolution = "3D", r, max(1, segs // 4)
    sp = cu.splines.new("POLY")
    sp.points.add(len(pts) - 1)
    for q, p in zip(sp.points, pts):
        q.co = (*p, 1)
    cu.materials.append(mat)
    o = bpy.data.objects.new("tube", cu)
    bpy.context.scene.collection.objects.link(o)
    if parent:
        o.parent = parent
    return o


def lathe(profile, loc, mat, parent=None, segs=24):
    vs = [(math.cos(2 * math.pi * k / segs) * r, math.sin(2 * math.pi * k / segs) * r, z) for r, z in profile for k in range(segs)]
    fs = [(i * segs + k, i * segs + (k + 1) % segs, (i + 1) * segs + (k + 1) % segs, (i + 1) * segs + k) for i in range(len(profile) - 1) for k in range(segs)]
    me = bpy.data.meshes.new("lathe")
    me.from_pydata(vs, [], fs)
    for p in me.polygons:
        p.use_smooth = True
    me.materials.append(mat)
    o = A.place(me, loc)
    if parent:
        o.parent = parent
    return o


def lamp(loc, lumens, col, size=0.12, kind="POINT", aim=None, spot=120):
    if TIME == "day":
        return
    ld = bpy.data.lights.new("l", kind)
    ld.color, ld.energy, ld.shadow_soft_size = col, lumens / 683 * 14, size
    o = bpy.data.objects.new("l", ld)
    o.location = loc
    if kind == "SPOT":
        ld.spot_size, ld.spot_blend = math.radians(spot), 0.7
    bpy.context.scene.collection.objects.link(o)


def kelvin(k):
    t = k / 100
    v = (255 if t <= 66 else 329.7 * (t - 60) ** -0.1332, 99.47 * math.log(t) - 161.1 if t <= 66 else 288.1 * (t - 60) ** -0.0755,
         255 if t >= 66 else 0 if t <= 19 else 138.5 * math.log(t - 10) - 305)
    return [0.75 * max(0.0, min(1.0, c / 255)) ** 2.2 + 0.25 for c in v]


# ---- roads -----------------------------------------------------------------------------------------------------
PAINT = paint_mat()
ROLE = {"asphalt": ASPHALT, "concrete": CONC, "barrier": RAIL, "paint": PAINT, "steel": STEEL}
for rm in M:
    for role, d in rm["parts"].items():
        raw_mesh(f"{rm['routeId']}.{role}", d["positions"], d["uvs"], d["indices"], ROLE[role])


def ground_z(x, y):
    return np.interp(0, [0], [GZ])


GZ = float(np.median([p["groundZ"] for p in P["pieces"] if near(p["x"], p["y"], 60)] or [0.3]))
cells = [(c["x"], c["y"], c["groundZ"]) for c in P["walkableCells"] if near(c["x"], c["y"], 160)]
GC = np.array(cells) if cells else np.zeros((1, 3))


def gz(x, y):
    d = (GC[:, 0] - x) ** 2 + (GC[:, 1] - y) ** 2
    k = np.argpartition(d, min(6, len(d) - 1))[:6]
    w = 1 / (d[k] + 4)
    f = float((GC[k, 2] * w).sum() / w.sum())
    far = min(1.0, math.sqrt(d.min()) / 40)
    return f * (1 - far) + GZ * far


def sheet(x0, y0, x1, y1, step, dz, mat):
    nx, ny = max(1, int((x1 - x0) / step)), max(1, int((y1 - y0) / step))
    X, Y = np.meshgrid(np.linspace(x0, x1, nx + 1), np.linspace(y0, y1, ny + 1))
    Z = np.array([gz(a, b) for a, b in zip(X.ravel(), Y.ravel())]) + dz
    v = np.stack([X.ravel(), Y.ravel(), Z], 1)
    i = (np.arange(ny)[:, None] * (nx + 1) + np.arange(nx)[None]).ravel()
    tri = np.stack([i, i + 1, i + nx + 2, i, i + nx + 2, i + nx + 1], 1).ravel()
    return raw_mesh("sheet", v, v[:, :2], tri, mat)


sheet(EYE.x - 170, EYE.y - 170, EYE.x + 170, EYE.y + 170, 5.0, -0.02, PAVE)
for st in P["streets"]:
    (ax, ay), (bx, by) = st["points"][0], st["points"][-1]
    h = st["widthM"] / 2
    if abs(ax - bx) < 1:
        if abs(ax - EYE.x) < 170:
            sheet(ax - h, max(min(ay, by), EYE.y - 170), ax + h, min(max(ay, by), EYE.y + 170), 4.0, 0.012, STREET)
            for s in (-1, 1):
                for k in range(-34, 34):
                    y = round(EYE.y / 4) * 4 + k * 4
                    box((0.18, 3.98, 0.16), (ax + s * (h + 0.09), y, gz(ax, y) + 0.06), RAIL, 0, 0.015)
            for k in range(-28, 28):
                y = round(EYE.y / 6) * 6 + k * 6
                box((0.14, 2.6, 0.004), (ax, y, gz(ax, y) + 0.016), PAINT)
    elif abs(ay - EYE.y) < 170:
        sheet(max(min(ax, bx), EYE.x - 170), ay - h, min(max(ax, bx), EYE.x + 170), ay + h, 4.0, 0.016, STREET)

# ---- structure -------------------------------------------------------------------------------------------------
for p in P["pieces"]:
    if not near(p["x"], p["y"], 260):
        continue
    x, y, z, h, yaw = p["x"], p["y"], p["z"], p["heightM"], p["yawDeg"]
    k, w = p["kind"], p["widthM"]
    if k == "Pier":
        pk = p["pierKind"]
        if pk == "SingleColumn":
            o = lathe([(0.95, 0), (0.95, h - 1.6), (1.5, h - 0.4), (1.5, h), (0, h)], (x, y, z), PIER, segs=40)
        elif pk == "PortalFrame":
            o = box((1.5, 1.5, h), (x, y, z + h / 2), PIER, yaw, 0.12)
        else:
            o = box((2.0, 3.2, h), (x, y, z + h / 2), PIER, yaw, 0.28)
        # the pour joints every lift, and a kerb of patched concrete at the foot
        if near(x, y, 90):
            for lift in range(1, int(h / 2.4)):
                if pk != "SingleColumn":
                    s = (1.515, 1.515) if pk == "PortalFrame" else (2.012, 3.212)
                    box((s[0], s[1], 0.02), (x, y, z + lift * 2.4), DARK, yaw, 0)
            box((2.9, 4.0, 0.34) if pk != "PortalFrame" else (2.2, 2.2, 0.34), (x, y, p["groundZ"] + 0.1), RAIL, yaw, 0.04)
    elif k == "HammerheadCap":
        box((2.3, max(6, w * 0.80), max(1.4, h)), (x, y, z + max(1.4, h) / 2), PIER, yaw, 0.1, taper=0.42)
        for s in (-1, 1):
            a = math.radians(yaw)
            box((0.7, 0.7, 0.16), (x - math.sin(a) * s * w * 0.2, y + math.cos(a) * s * w * 0.2, z + max(1.4, h) + 0.06), DARK, yaw)
    elif k == "PortalBeam":
        box((1.7, w, h), (x, y, z + h / 2), PIER, yaw, 0.1)
    elif k == "Abutment":
        box((0.8, w, h), (x, y, z + h / 2), PIER, yaw, 0.05)
    elif k == "NoiseWall" and near(x, y, 200):
        cm = A.solid_material("noise", T("corrugated_iron"), box=2.0, val=0.8, tint=(0.75, 0.9, 0.85))
        box((p["lengthM"] - 0.16, 0.10, h), (x, y, z + h / 2), cm, yaw, 0)
        box((0.16, 0.2, h + 0.1), (x + math.cos(math.radians(yaw)) * p["lengthM"] / 2, y + math.sin(math.radians(yaw)) * p["lengthM"] / 2, z + h / 2), GALV, yaw, 0.01)
    elif k == "Gantry":
        a = math.radians(yaw)
        for s in (-1, 1):
            box((0.4, 0.4, 6.4), (x - math.sin(a) * s * (w / 2 + 0.2), y + math.cos(a) * s * (w / 2 + 0.2), z + 3.2), GALV, yaw, 0.03)
        for zz in (5.4, 6.3):
            box((0.3, w + 0.6, 0.18), (x, y, z + zz), GALV, yaw, 0.02)
        sign = plain("signgreen", (0.008, 0.10, 0.05), 0.35, 0, 0.5 if TIME != "day" else 0.0)
        for s in (-1, 1):
            c = (x - math.sin(a) * s * w * 0.24 - math.cos(a) * 0.25, y + math.cos(a) * s * w * 0.24 - math.sin(a) * 0.25, z + 5.9)
            box((0.08, w * 0.34, 2.3), c, sign, yaw, 0.03)
            white = plain("signwhite", (0.75, 0.75, 0.72), 0.4, 0, 0.6 if TIME != "day" else 0.0)
            for q, (dy, dz2, ww, hh) in enumerate(((0, 0.55, 0.22, 0.28), (0.02, 0.0, 0.17, 0.24), (-0.03, -0.55, 0.10, 0.34))):
                box((0.09, w * ww, hh), (c[0], c[1], c[2] + dz2), white, yaw, 0.01)

# ---- street furniture under and on the deck ----------------------------------------------------------------------
CLOTHS = [plain(f"cloth{i}", c, 0.8, 0, 0, 0.45) for i, c in enumerate(((0.45, 0.06, 0.04), (0.05, 0.16, 0.30), (0.50, 0.33, 0.06), (0.06, 0.24, 0.12), (0.55, 0.50, 0.42)))]
PAPER = [plain(f"paper{i}", c, 0.7, 0, 0.9 if TIME != "day" else 0.0, 0.5) for i, c in enumerate(((1.0, 0.16, 0.04), (1.0, 0.42, 0.10), (1.0, 0.62, 0.28)))]
FOOD = ["food_apple_01", "food_avocado_01", "food_lime_01", "food_lychee_01", "food_pomegranate_01", "food_kiwi_01"]


def hub(loc, yaw):
    o = bpy.data.objects.new("hub", None)
    bpy.context.scene.collection.objects.link(o)
    o.location, o.rotation_euler = loc, (0, 0, math.radians(yaw))
    return o


def put(me, h, loc, yaw=0.0, s=1.0, tilt=(0, 0)):
    o = A.place(me, loc, yaw, s, tilt)
    o.parent = h
    return o


def one(n):
    return A.ph_model(n, split=False)[0]


def pick(n, r):
    ms = A.ph_model(n)
    return ms[r.randrange(len(ms))]


def heap(h, x, y, z, w, d, kind, r, layers=3):
    """Fruit piled in a tray: jittered hexagonal rows that shrink upward."""
    ms = A.ph_model(kind)
    me = max(ms, key=lambda q: len(q.polygons))
    s = max(A.dims(me)) * 0.93
    for l in range(layers):
        nx, ny = int((w - l * s) / s), int((d - l * s) / s)
        for i in range(nx):
            for j in range(ny):
                put(me, h, (x + (i - (nx - 1) / 2) * s + r.uniform(-.1, .1) * s, y + (j - (ny - 1) / 2) * s + r.uniform(-.1, .1) * s, z + l * s * 0.72),
                    r.uniform(0, 360), r.uniform(0.9, 1.06), (r.uniform(-50, 50), r.uniform(-50, 50)))


def awning(h, w, d, z, r, mat):
    """Sagging tarpaulin on a pipe frame."""
    nx, ny = 24, 14
    vs = [(-w / 2 + w * i / nx, -d / 2 + d * j / ny,
           z + 0.42 * (j / ny) - 0.10 * math.sin(math.pi * i / nx) * math.sin(math.pi * j / ny) - 0.03 * math.sin(i * 1.9) * math.sin(math.pi * j / ny))
          for j in range(ny + 1) for i in range(nx + 1)]
    vs += [(-w / 2 + w * i / nx, -d / 2 - 0.03 + 0.015 * math.sin(i * 2.1), z - 0.22 - 0.03 * math.sin(i * 1.3)) for i in range(nx + 1)]
    fs = [(j * (nx + 1) + i, j * (nx + 1) + i + 1, (j + 1) * (nx + 1) + i + 1, (j + 1) * (nx + 1) + i) for j in range(ny) for i in range(nx)]
    b = (ny + 1) * (nx + 1)
    fs += [(b + i, b + i + 1, i + 1, i) for i in range(nx)]
    me = bpy.data.meshes.new("awn")
    me.from_pydata(vs, [], fs)
    for p in me.polygons:
        p.use_smooth = True
    me.materials.append(mat)
    A.place(me, (0, 0, 0)).parent = h
    for sx in (-1, 1):
        for sy, zz in ((-1, z), (1, z + 0.42)):
            tube([(sx * (w / 2 - 0.05), sy * (d / 2 - 0.05), 0), (sx * (w / 2 - 0.05), sy * (d / 2 - 0.05), zz)], 0.022, GALV, h)
        tube([(sx * (w / 2 - 0.05), -d / 2 + 0.05, z), (sx * (w / 2 - 0.05), d / 2 - 0.05, z + 0.42)], 0.018, GALV, h)
    for sy, zz in ((-1, z), (1, z + 0.42)):
        tube([(-w / 2, sy * (d / 2 - 0.05), zz), (w / 2, sy * (d / 2 - 0.05), zz)], 0.018, GALV, h)


def stall(h, r, w=2.6, d=1.0, food=True):
    """Market counter with a slatted front, trays and whatever is for sale. The seller's side is +Y."""
    skin = r.choice((WOODT, RUST, A.solid_material("corr2", T("corrugated_iron_02"), box=1.6)))
    box((w, d, 0.05), (0, 0, 0.86), WOODT, 0, 0.008, h)
    box((w - 0.1, 0.04, 0.74), (0, -d / 2 + 0.05, 0.45), skin, 0, 0.005, h)
    for s in (-1, 1):
        box((0.05, d - 0.1, 0.82), (s * (w / 2 - 0.05), 0, 0.42), WOODT, 0, 0.005, h)
    n = int(w / 0.62)
    for i in range(n):
        x = (i - (n - 1) / 2) * 0.62
        kind = r.random()
        if food and kind < 0.72:
            tray = plain(f"tray{r.randrange(3)}", r.choice(((0.05, 0.15, 0.35), (0.4, 0.05, 0.04), (0.42, 0.4, 0.36))), 0.5)
            for s in (-1, 1):
                box((0.56, 0.015, 0.12), (x, s * 0.36, 0.94), tray, 0, 0.003, h)
                box((0.015, 0.72, 0.12), (x + s * 0.28, 0, 0.94), tray, 0, 0.003, h)
            heap(h, x, 0, 0.93, 0.52, 0.68, r.choice(FOOD), r)
        elif kind < 0.88:
            put(one(r.choice(("pot_enamel_01", "brass_pot_01", "jug_01"))), h, (x, 0.05, 0.885), r.uniform(0, 360))
        else:
            put(one("wine_bottles_01"), h, (x, 0, 0.885), r.uniform(0, 90))


LIT = {"UR_Counter", "CT_P_NoodleBar", "CT_P_FoodCart"}
counts = {}
for q in P["props"]:
    x, y, z = q["x"], q["y"], q["z"]
    if not near(x, y):
        continue
    r = random.Random(int(x * 97 + y * 13))
    h = hub((x, y, z), q["yawDeg"] + 180)  # generator: a stall's customers stand on +Y; these models face -Y
    n = q["propId"]
    counts[n] = counts.get(n, 0) + 1
    close = near(x, y, 45)
    if n == "UR_Counter":
        stall(h, r, food=close)
        lamp((x, y, z + 2.35), 900, kelvin(3000))
        lathe([(0, 2.42), (0.05, 2.42), (0.06, 2.36), (0, 2.30)], (0, 0, 0), plain("bulb", (1, 0.82, 0.55), 0.3, 0, 30.0 if TIME != "day" else 0), h, 16)
        back = one(r.choice(("steel_frame_shelves_01", "worn_metal_rack")))
        put(back, h, (0.3, 1.15, 0), 0, 0.8)
    elif n in ("TC_Awning", "UR_Fly"):
        h.location.z = z - (2.65 if n == "TC_Awning" else 2.5)
        awning(h, r.uniform(3.4, 4.2), 2.6, r.uniform(2.35, 2.6), r, r.choice(CLOTHS))
    elif n == "CT_P_NoodleBar":
        stall(h, r, 3.2, 0.8, food=False)
        awning(h, 3.6, 2.4, 2.5, r, r.choice(CLOTHS))
        for i in range(3):
            put(one(r.choice(("wooden_stool_01", "wooden_stool_02", "metal_stool_01"))), h, ((i - 1) * 0.8, -0.95, 0), r.uniform(0, 360))
        lamp((x, y, z + 2.3), 900, kelvin(2700))
    elif n == "CT_P_FoodCart":
        if r.random() < 0.5:
            put(one("CoffeeCart_01"), h, (0, 0, 0), 0)
        else:
            stall(h, r, 2.4, 0.9, food=close)
            awning(h, 2.8, 1.9, 2.3, r, r.choice(CLOTHS))
        lamp((x, y, z + 2.1), 900, kelvin(2700))
    elif n == "CT_P_LanternString":
        w = 7.6
        pts = [((i / 20 - 0.5) * 0.4, (i / 20 - 0.5) * w, 0.9 - 0.9 * math.sin(math.pi * i / 20)) for i in range(21)]
        tube(pts, 0.012, DARK, h)
        for i in range(2, 20, 3):
            px, py, pz = pts[i]
            m = PAPER[r.randrange(3)]
            lathe([(0.05, -0.02), (0.13, -0.07), (0.17, -0.17), (0.16, -0.27), (0.11, -0.35), (0.05, -0.38)], (px, py, pz - 0.05), m, h, 20)
        lamp((x, y, z + 0.1), 1500, kelvin(2300), 0.6)
    elif n == "CT_P_BladeSign":
        c = r.choice(((1.0, 0.25, 0.12), (0.2, 0.75, 0.6), (1.0, 0.7, 0.25)))
        box((0.75, 0.16, 2.0), (0, 0, 1.0), DARK, 0, 0.02, h)
        box((0.66, 0.18, 1.9), (0, 0, 1.0), plain(f"sign{c[0]}{c[1]}", c, 0.4, 0, 0.6 if TIME != "day" else 0), 0, 0.01, h)
        for i in range(4):  # abstract glyph strokes, our own marks
            for _ in range(3):
                box((r.uniform(0.08, 0.4), 0.2, 0.05) if r.random() < 0.6 else (0.05, 0.2, r.uniform(0.1, 0.3)), (r.uniform(-0.14, 0.14), 0, 0.3 + i * 0.46 + r.uniform(-0.1, 0.1)), plain("ink", (0.02, 0.015, 0.012), 0.5), 0, 0, h)
    elif n in ("TC_Stool", "UR_Bench"):
        put(one(r.choice(("wooden_stool_01", "folding_wooden_stool", "plastic_monobloc_chair_01")) if n == "TC_Stool" else "modular_street_seating" if False else "wooden_stool_02"), h, (0, 0, 0), r.uniform(0, 360))
    elif n in ("TC_Produce", "TC_Stockpot"):
        put(one("pot_enamel_01" if n == "TC_Stockpot" else "brass_pan_01"), h, (0, 0, 0), r.uniform(0, 360))
    elif n in ("UR_Crates", "CT_P_FishCrates", "MsPlasticCrateTeal"):
        for i in range(r.randrange(2, 6)):
            me = one(r.choice(("plastic_crate_01", "plastic_crate_02", "wooden_crate_02", "cardboard_box_01")))
            dm = A.dims(me)
            put(me, h, ((i % 2) * (dm.x + 0.05) - 0.3, r.uniform(-0.05, 0.05), (i // 2) * dm.z), r.uniform(-9, 9))
    elif n == "PH_CafeRoundTable":
        put(one("round_wooden_table_01"), h, (0, 0, 0), 0, 0.6)
        for i in range(3):
            a = i * 2.1 + r.uniform(0, 1)
            put(one("plastic_monobloc_chair_01"), h, (math.cos(a) * 0.95, math.sin(a) * 0.95, 0), math.degrees(a) + 90 + 180)
    elif n == "HW_DrainDownspout":
        tube([(0, 0, 0.1), (0, 0, min(q["sizeM"][2], 9.0))], 0.075, GALV, h)
    elif n == "HW_CableTray":
        tube([(-14, 0.3, 0.35), (14, 0.3, 0.35)], 0.05, DARK, h)
        tube([(-14, 0.45, 0.35), (14, 0.45, 0.30)], 0.03, DARK, h)
    elif n == "TC_UnderLight":
        box((1.2, 0.18, 0.08), (0, 0, 0.1), plain("tubeglow", (1, 0.92, 0.78), 0.4, 0, 9.0 if TIME != "day" else 0), 0, 0.01, h)
    elif n in ("MsRustyBarrel", "PH_BarrelBrazier"):
        for i in range(r.randrange(1, 4)):
            put(one(r.choice(("Barrel_01", "barrel_03"))) if n[0] == "M" else one("barrel_stove"), h, (i * 0.7, r.uniform(-.2, .2), 0), r.uniform(0, 360))
            if n[0] != "M":
                break
    elif n == "PH_PortableGenerator":
        put(one("portable_generator"), h, (0, 0, 0), 0)
    elif n == "MsConcretePipe":
        for me in A.ms_model("vjrgcds")[:1]:
            put(me, h, (0, 0, 0), 0)
    elif n in ("MsTarpedPallet", "MsTarpedCrate"):
        put(A.ms_model("xiwcfassc" if n.endswith("Pallet") else "vh3lbfy")[0], h, (0, 0, 0), 0)
    elif n == "MsCableReel":
        put(A.ms_model("uldhdhdva")[0], h, (0, 0, 0), 0)
    elif n == "MsLeatherFern":
        ms = A.ms_model("vmkpdbeia")
        for i in range(4):
            put(ms[r.randrange(len(ms))], h, (r.gauss(0, .3), r.gauss(0, .3), 0), r.uniform(0, 360), 1.2)
    elif n == "MsHangingVine":
        ms = A.ms_model("uchmfdyia")
        for i in range(5):
            put(ms[r.randrange(len(ms))], h, (r.gauss(0, .5), r.gauss(0, .15), q["sizeM"][2] - 0.4), r.uniform(0, 360), 1.3, (r.uniform(150, 200), 0))
    elif n in ("TC_Kiosk", "TC_CallBox"):
        put(one("utility_box_01" if n == "TC_CallBox" else "power_box_01"), h, (0, 0, 0), 0)
    elif n in ("TC_Shelter", "HW_UnderDeckShelter"):
        cm = A.solid_material("corr2", T("corrugated_iron_02"), box=1.6)
        box((3.4, 0.05, 2.2), (0, 0.8, 1.1), cm, 0, 0, h)
        box((3.6, 1.9, 0.05), (0, 0, 2.25), cm, 0, 0, h)
        for s in (-1, 1):
            tube([(s * 1.65, -0.8, 0), (s * 1.65, -0.8, 2.25)], 0.03, RUST, h)
        box((2.6, 0.4, 0.06), (0, 0.5, 0.45), WOODT, 0, 0.01, h)
print("props", counts, flush=True)

for l in P["lights"]:
    if l["channel"] in ("highway", "ramp", "underdeck") and near(l["x"], l["y"], 120):
        lamp((l["x"], l["y"], l["z"] - 0.2), l["lumens"] * (0.8 if l["channel"] != "underdeck" else 0.5), kelvin(l["kelvin"]), 0.2)
        if l["channel"] != "underdeck":
            dz = 6.0
            a = math.radians(l["yawDeg"])
            h = hub((l["x"], l["y"], l["z"] - dz), l["yawDeg"])
            # a curved mast on the parapet, its head reaching over the road
            side = 1.0
            tube([(0, 0, 0.9), (0, 0, dz - 0.6), (0, -0.35, dz - 0.15), (0, -1.0, dz), (0, -1.6, dz)], 0.06, GALV, h)
            box((0.26, 0.62, 0.09), (0, -1.75, dz - 0.02), GALV, 0, 0.02, h)
            box((0.18, 0.45, 0.02), (0, -1.75, dz - 0.075), plain("led", (1, 0.86, 0.62), 0.4, 0, 40.0 if TIME != "day" else 0.5), 0, 0, h)

# ---- a city around it --------------------------------------------------------------------------------------------
fac = os.environ.get("CITY", "1") == "1"
heading = Vector((C[3] - C[0], C[4] - C[1], 0)).normalized()
if fac:
    ms = A.ph_model("modular_urban_apartments_facade", split=False)[0]
    fd = A.dims(ms)
    print("facade", tuple(round(v, 1) for v in fd), flush=True)
    side = Vector((-heading.y, heading.x, 0))
    skins = [A.solid_material(f"bld{i}", T(t), box=3.0, val=v, tint=c) for i, (t, v, c) in enumerate((("concrete_wall_003", .9, (1, .95, .85)), ("concrete_slab_wall", .8, (.9, .95, 1)), ("concrete_wall_006", 1, (1, .86, .72)), ("concrete_panels", .8, (1, 1, 1))))]
    glow = plain("winlit", (1.0, 0.74, 0.42), 0.4, 0, 0.5 if TIME != "day" else 0)
    glass = plain("windark", (0.02, 0.028, 0.035), 0.08)
    trim = plain("wintrim", (0.35, 0.34, 0.32), 0.6)
    roads = [(p["x"], p["y"], p["widthM"]) for p in P["pieces"] if p["kind"] in ("Deck", "Ramp", "ExpansionJoint")]

    def tower(cx, cy, w, d, floors, yaw, r):
        h = hub((cx, cy, gz(cx, cy)), yaw)
        H = floors * 3.1 + 1
        box((w, d, H), (0, 0, H / 2), r.choice(skins), 0, 0.03, h)
        vs = {glow: [], glass: [], trim: []}

        def pane(m, x0, x1, z0, z1, y):
            vs[m] += [(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)]
        for face in (0, 1, 2, 3):
            L = w if face % 2 == 0 else d
            off = (d if face % 2 == 0 else w) / 2
            nb = int(L / 3.0)
            hf = hub((0, 0, 0), face * 90)
            hf.parent = h
            for m in vs:
                vs[m] = []
            for f in range(floors):
                for i in range(nb):
                    x = (i - (nb - 1) / 2) * 3.0
                    z = f * 3.1 + 1.15
                    m = glow if r.random() < 0.34 else glass
                    pane(m, x - 0.62, x + 0.62, z, z + 1.5, -off - 0.004)
                    pane(trim, x - 0.03, x + 0.03, z, z + 1.5, -off - 0.02)
                    if near(cx, cy, 130):
                        box((1.5, 0.22, 0.09), (x, -off - 0.1, z - 0.05), trim, 0, 0, hf)
                        if f and r.random() < 0.45:  # balcony with a rail and washing
                            box((2.3, 1.0, 0.12), (x, -off - 0.5, z - 1.0), CONC, 0, 0.01, hf)
                            box((2.3, 0.04, 0.95), (x, -off - 0.98, z - 0.45), r.choice((RUST, trim, GALV)), 0, 0, hf)
                        elif r.random() < 0.3:  # air conditioner on the wall
                            box((0.8, 0.32, 0.55), (x + 0.1, -off - 0.17, z - 0.55), trim, 0, 0.02, hf)
            for m, v in vs.items():
                if v:
                    me = bpy.data.meshes.new("win")
                    me.from_pydata(v, [], [(i, i + 1, i + 2, i + 3) for i in range(0, len(v), 4)])
                    me.materials.append(m)
                    A.place(me, (0, 0, 0)).parent = hf
        for _ in range(3):
            box((r.uniform(1.5, 4), r.uniform(1.5, 4), r.uniform(1, 3)), (r.uniform(-w / 3, w / 3), r.uniform(-d / 3, d / 3), H + 1), r.choice(skins), 0, 0.02, h)

    tries = 0
    done = []
    rr = random.Random(int(os.environ.get("CITYSEED", "3")))
    while len(done) < 26 and tries < 1500:
        tries += 1
        a, q = rr.uniform(-1.0, 1.0), rr.uniform(38, 165)
        v = EYE + (heading * math.cos(a) + side * math.sin(a)) * q
        w, d = rr.uniform(14, 26), rr.uniform(12, 18)
        rad = math.hypot(w, d) / 2
        if any(math.hypot(v.x - x, v.y - y) < rad + ww / 2 + 3 for x, y, ww in roads) or any(math.hypot(v.x - x, v.y - y) < rad + r2 + 2 for x, y, r2 in done):
            continue
        if any((abs(v.x - s["points"][0][0]) if abs(s["points"][0][0] - s["points"][-1][0]) < 1 else abs(v.y - s["points"][0][1])) < rad + s["widthM"] / 2 for s in P["streets"]):
            continue
        done.append((v.x, v.y, rad))
        tower(v.x, v.y, w, d, rr.randrange(4, 14) if q > 60 else rr.randrange(3, 8), rr.choice((0, 90)), rr)
    # street trees and weeds soften the ground
    trees = A.ph_model("tree_small_02", split=False) + A.ph_model("jacaranda_tree", split=False)
    for _ in range(400):
        a, q = rr.uniform(-1.1, 1.1), rr.uniform(14, 130)
        v = EYE + (heading * math.cos(a) + side * math.sin(a)) * q
        if any(math.hypot(v.x - x, v.y - y) < ww / 2 + (17 if EYE.z > 6 else 9) for x, y, ww in roads) or any(math.hypot(v.x - x, v.y - y) < r2 + 2 for x, y, r2 in done):
            continue
        if any((abs(v.x - s["points"][0][0]) if abs(s["points"][0][0] - s["points"][-1][0]) < 1 else abs(v.y - s["points"][0][1])) < s["widthM"] / 2 + 1.5 for s in P["streets"]):
            continue
        A.place(rr.choice(trees), (v.x, v.y, gz(v.x, v.y)), rr.uniform(0, 360), rr.uniform(0.35, 0.8))
        done.append((v.x, v.y, 5))
        if len(done) > 60:
            break
for i, (dx, dy, yaw) in enumerate(json.loads(os.environ.get("CARS", "[]"))):
    A.place(one("covered_car"), (dx, dy, gz(dx, dy)), yaw)
# litter and weeds near the camera
for i in range(70):
    a, q = R.uniform(-0.9, 0.9), R.uniform(3, 26)
    v = EYE + (heading * math.cos(a) + Vector((-heading.y, heading.x, 0)) * math.sin(a)) * q
    if EYE.z > 6:
        break
    ms = A.ms_model("tfcnacapa") if i % 3 == 0 else A.ms_model("rbtnz")
    A.place(ms[R.randrange(len(ms))], (v.x, v.y, gz(v.x, v.y)), R.uniform(0, 360), R.uniform(0.25, 0.5) if i % 3 == 0 else 0.8)

# ---- light -----------------------------------------------------------------------------------------------------
sky = {"day": ("kloofendal_48d_partly_cloudy_puresky", 1.0), "dusk": ("belfast_sunset_puresky", 0.28), "night": ("belfast_sunset_puresky", 0.05)}[TIME]
A.setup_render(WIDTH, WIDTH * 9 // 16, SPP, sky[0], sky[1], hdri_yaw=float(os.environ.get("SKYYAW", "0")))
if TIME == "day":
    A.sun((0.5, 0.45, -0.7), 4.0, 0.6)
A.camera(C[:3], C[3:6], C[6])
A.auto_expose(float(os.environ.get("BRIGHT", {"day": "0.36", "dusk": "0.30", "night": "0.20"}[TIME])))
A.render(OUT)
