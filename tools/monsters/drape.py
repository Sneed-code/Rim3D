"""Hangs the mindleech's clothes on it: each piece starts as a plain cut of cloth and is let fall over the body and over what is under it, so
every fold comes from its weight. Then its collar, belt and clasps. Reads a shape and writes it again with the cloth in it.

  python3 tools/monsters/drape.py <thinker|elder|husk> <shape.npz> <out.npz>"""
import math
import os
import random
import sys

import bpy
import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sculpt import V, bend, unit  # noqa: E402

KIND, SRC, OUT = sys.argv[1:4]
g = dict(np.load(SRC))
TAU = 2 * math.pi
R = random.Random(3)
Q = np.random.RandomState(3)
bpy.ops.wm.read_factory_settings(use_empty=True)
S = bpy.context.scene
S.gravity = (0, 0, -9.81)
PARTS = {}
ease = lambda x, a, b: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))


def obj(name, P, F):
    me = bpy.data.meshes.new(name)
    me.from_pydata(np.asarray(P, float).tolist(), [], np.asarray(F).tolist() if not isinstance(F, list) else F)
    o = bpy.data.objects.new(name, me)
    S.collection.objects.link(o)
    return o


def solid(o, thick=0.006, rub=8):
    o.modifiers.new("c", "COLLISION")
    o.collision.thickness_outer, o.collision.cloth_friction, o.collision.use_culling = thick, rub, False


def cloth(name, P, wrap, pins, tri=False, frames=46, stiff=12.0, weight=0.35, self_=True, out=0.003, tear=None, sub=1, shrink=0.0):
    """P: rows x columns of points; `wrap`: the columns close into a ring. `pins`: how firmly each point is held (0..1). `tear`: rows eaten off at each column."""
    n, m = P.shape[:2]
    idx = np.arange(n * m).reshape(n, m)
    c = m if wrap else m - 1
    f = [(int(idx[i, j]), int(idx[i, (j + 1) % m]), int(idx[i + 1, (j + 1) % m]), int(idx[i + 1, j])) for i in range(n - 1) for j in range(c)]
    if tear is not None:
        f = [q for q in f if q[2] // m < n - tear[q[2] % m]]
    u = np.zeros((n, m))
    d = np.linalg.norm(np.diff(P, axis=1), axis=2)
    u[:, 1:] = np.cumsum(d.mean(0))[None]
    v = np.zeros((n, m))
    v[1:] = np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=2), 0)
    o = obj(name, P.reshape(-1, 3), f)
    for k, w in (("M_u", u), ("M_v", v), ("M_hem", np.clip(1 - (v[-1:] - v) / 0.09, 0, 1)), ("M_edge", np.zeros_like(u) if wrap else np.clip(1 - np.minimum(u, u.max() - u) / 0.05, 0, 1))):
        o.data.attributes.new(k, "FLOAT", "POINT").data.foreach_set("value", w.astype(np.float32).ravel())
    vg = o.vertex_groups.new(name="pin")
    for i, w in enumerate(np.broadcast_to(pins, (n, m)).ravel()):
        if w > 0:
            vg.add([i], float(w), "REPLACE")
    md = o.modifiers.new("cloth", "CLOTH")
    s = md.settings
    s.quality, s.mass, s.air_damping = 4, weight * 0.02, 1.4
    s.tension_stiffness = s.compression_stiffness = stiff
    s.shear_stiffness, s.bending_stiffness, s.bending_damping = stiff * 0.45, 0.25, 0.6
    s.vertex_group_mass = "pin"
    s.pin_stiffness = 1.0
    s.shrink_min = shrink
    k = md.collision_settings
    k.collision_quality, k.distance_min, k.use_self_collision, k.self_distance_min = 2, out, self_, 0.004
    md.point_cache.frame_start, md.point_cache.frame_end = 1, frames
    for i in range(1, frames + 1):
        S.frame_set(i)
    dep = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(o.evaluated_get(dep))
    bpy.data.objects.remove(o)
    o = bpy.data.objects.new(name, me)
    S.collection.objects.link(o)
    S.frame_set(1)
    print(name, "hung", len(me.vertices), flush=True)
    return o


def keep(kind, o, sub=2, thick=0.0035):
    """Finer, with two sides and a rolled edge, and into the shape."""
    a = o.modifiers.new("s", "SUBSURF")
    a.levels, a.subdivision_type = sub, "CATMULL_CLARK"
    b = o.modifiers.new("t", "SOLIDIFY")
    b.thickness, b.offset = thick, 0
    me = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    o.modifiers.clear()
    P = np.zeros(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", P)
    me.polygons.foreach_get("loop_total", n := np.zeros(len(me.polygons), np.int32))
    F = np.full((len(n), 10), -1, np.int32)
    L = np.zeros(len(me.loops), np.int32)
    me.loops.foreach_get("vertex_index", L)
    at = np.r_[0, np.cumsum(n)[:-1]]
    for k in range(4):
        ok = n > k
        F[ok, k] = L[at[ok] + k]
    marks = {}
    for k in ("M_u", "M_v", "M_hem", "M_edge"):
        w = np.zeros(len(me.vertices), np.float32)
        me.attributes[k].data.foreach_get("value", w)
        marks[k] = w
    put(kind, P.reshape(-1, 3), F, marks)


def put(kind, P, F, marks=None, bone=-1):
    P = np.asarray(P, np.float32)
    if isinstance(F, list):
        F = V([list(f) + [-1] * (10 - len(f)) for f in F], np.int32)
    PARTS.setdefault(kind, []).append((P, F, {k: np.broadcast_to(np.asarray(v, np.float32), len(P)) for k, v in (marks or {}).items()}, bone))


body = obj("body", g["P"], g["F"])
mod = body.modifiers.new("d", "DECIMATE")
mod.ratio = min(1.0, 6000 / len(g["F"]))
low = bpy.data.meshes.new_from_object(body.evaluated_get(bpy.context.evaluated_depsgraph_get()))
body.modifiers.clear()
body.data = low
solid(body)
floor = obj("floor", [(-3, -3, 0), (3, -3, 0), (3, 3, 0), (-3, 3, 0)], [(0, 1, 2, 3)])
solid(floor, 0.004, 25)
W0 = 1.105                                                                # its waist
MIDY = 0.045

# ---- the skirt of its robe: gathered at the belt, longer than it is tall, so it lies on the ground behind it ----
n, m = 54, 168
P = np.zeros((n, m, 3))
for j in range(m):
    a = TAU * j / m
    back = 0.5 - 0.5 * math.cos(a - math.pi)                              # a = 0 is ahead
    back = 0.5 - 0.5 * math.cos(a)
    long = 1.125 + 0.20 * back ** 2
    for i in range(n):
        t = i / (n - 1)
        fold = math.sin(a * 21 + 1.3 * math.sin(3 * a)) * (0.008 + 0.030 * t ** 0.8)
        rx, ry = 0.106 + 0.235 * t ** 0.85 + fold, 0.088 + (0.215 + 0.12 * back) * t ** 0.85 + fold
        z = W0 - long * t * 0.99
        over = max(0.0, 0.014 - z)                                        # what is too long lies on the floor, outwards, not in a heap
        P[i, j] = (math.sin(a) * (rx + over), MIDY - math.cos(a) * (ry + over), max(z, 0.014))
pins = np.zeros((n, m))
pins[:2] = 1
tear = np.clip((ndimage.gaussian_filter1d(Q.normal(size=m), 3, mode="wrap") * 3 + (3 if KIND == "husk" else 0)).astype(int), 0, 12)
skirt = cloth("robe", P, True, pins, frames=42, tear=tear)
keep("robe", skirt)
solid(skirt, 0.005)

# ---- the bodice, close to its ribs, creased where it is pulled tight ----
tp, tf = [], []
T = cKDTree(g["P"])
n, m = 60, 150
Z = np.linspace(W0 - 0.02, 1.505, n)
P = np.zeros((n, m, 3))
trunk = g["P"][(g["M_feel"] < 0.05) & (g["P"][:, 1] > -0.090) & (np.abs(g["P"][:, 0]) < 0.185) & (g["P"][:, 2] > 1.0) & (g["P"][:, 2] < 1.53) & (np.hypot(g["P"][:, 0], g["P"][:, 1] - MIDY) < 0.172)]
ta = np.arctan2(trunk[:, 0], -(trunk[:, 1] - MIDY))
tr = np.hypot(trunk[:, 0], trunk[:, 1] - MIDY)
for i, z in enumerate(Z):
    ok = np.abs(trunk[:, 2] - z) < 0.012
    reach = np.array([tr[ok][np.abs(np.angle(np.exp(1j * (ta[ok] - TAU * j / m)))) < 0.09].max(initial=0.06) for j in range(m)])
    reach = ndimage.gaussian_filter1d(ndimage.maximum_filter1d(reach, 5, mode="wrap"), 3, mode="wrap")
    for j in range(m):
        a = TAU * j / m
        wr = 0.0038 * math.sin(z * 150 + 5 * math.sin(a * 2 + z * 9) + a * 3) * math.exp(-((z - 1.16) / 0.07) ** 2)      # drawn in by the belt
        wr += 0.0030 * math.sin(a * 7 + 9 * math.sin(z * 6.5 + math.sin(a * 2)) + z * 22) * (0.4 + 0.6 * math.sin(a * 1.5 + z * 5) ** 2)      # and pulled across its ribs
        wr -= 0.0040 * math.exp(-(min(a, TAU - a) / 0.030) ** 2)            # it opens down the front
        r_ = reach[j] + 0.013 + wr
        P[i, j] = (math.sin(a) * r_, MIDY - math.cos(a) * r_, z)
idx = np.arange(n * m).reshape(n, m)
bod = obj("bodice", P.reshape(-1, 3), [(int(idx[i, j]), int(idx[i, (j + 1) % m]), int(idx[i + 1, (j + 1) % m]), int(idx[i + 1, j])) for i in range(n - 1) for j in range(m)])
u, v = np.meshgrid(np.arange(m) / m * 0.78, Z)
for k, w in (("M_u", u), ("M_v", v), ("M_hem", u * 0), ("M_edge", np.clip((v - 1.47) / 0.03, 0, 1))):
    bod.data.attributes.new(k, "FLOAT", "POINT").data.foreach_set("value", w.astype(np.float32).ravel())
keep("robe", bod, 1)
solid(bod, 0.004)

# ---- sleeves: close at the shoulder, wide as a bell at the wrist ----
for k, (sh, el, wr) in enumerate(np.asarray(g["arms"], float)):
    s = 1 if k == 0 else -1
    path = bend([sh - V((0.050 * s, 0, -0.006)), sh, (sh + el) / 2 + (0, 0.004, 0), el, (el * 0.35 + wr * 0.65)], 8)
    n, m = len(path), 44
    d = np.gradient(path, axis=0)
    d /= np.linalg.norm(d, axis=1, keepdims=True)
    x = unit(np.cross(d[0], (0, 0, 1)))
    P = np.zeros((n, m, 3))
    for i in range(n):
        x = unit(x - d[i] * (x @ d[i]))
        y = np.cross(d[i], x)
        t = i / (n - 1)
        r_ = 0.062 + 0.012 * t + 0.105 * max(0, t - 0.42) ** 1.2 * 1.9
        for j in range(m):
            a = TAU * j / m
            P[i, j] = path[i] + (x * math.cos(a) + y * math.sin(a)) * (r_ + 0.004 * math.sin(9 * a) * t)
    pins = np.zeros((n, m))
    pins[:3] = 1
    pins[3:5] = 0.4
    o = cloth(f"sleeve{k}", P, True, pins, frames=32, stiff=9)
    keep("robe", o)
    solid(o, 0.004)

# ---- a long panel down its front, stiff with thread ----
n, m = 60, 13
P = np.zeros((n, m, 3))
for i in range(n):
    t = i / (n - 1)
    for j in range(m):
        x = (j / (m - 1) - 0.5) * (0.135 + 0.070 * t)
        z = W0 + 0.02 - 1.00 * t
        y = MIDY - 0.118 - 0.265 * t ** 0.85 + 0.6 * x * x
        P[i, j] = (x, y, z)
pins = np.zeros((n, m))
pins[:3] = 1
keep("panel", cloth("panel", P, False, pins, frames=36, stiff=30, weight=0.8, self_=False), 2, 0.005)

# ---- the mantle: from its shoulders down its back to the ground ----
n, m = 66, 88
P = np.zeros((n, m, 3))
for j in range(m):
    a0 = math.radians(-128 + 256 * j / (m - 1))                            # 0 is straight behind
    for i in range(n):
        t = i / (n - 1)
        run = 1.52 * t
        a = a0 * (1 - 0.54 * ease(run, 0.06, 0.30))                       # over its shoulders and down behind its arms: they are never under it
        ca, sa = math.cos(a), math.sin(a)
        shoulder = 0.170 + 0.045 * ease(abs(a), 0.6, 1.0)
        over = min(run, shoulder)
        r_ = 0.074 + over * 0.93
        z = 1.555 - 0.20 * over - max(0, run - shoulder) * 0.955
        flare = max(0, run - shoulder) * 0.20 + 0.020 * math.sin(a0 * 9 + 1.1 * math.sin(4 * a0)) * min(1, max(0, run - 0.12) * 1.6)
        P[i, j] = (sa * (r_ * 1.02 + flare), MIDY + 0.012 + ca * (r_ * 0.76 + flare * 1.35) + (0.055 if abs(a) > 1.6 else 0) * max(0, abs(a) - 1.6) * -1, max(z, 0.014))
pins = np.zeros((n, m))
pins[:3] = 1
tear = np.clip((ndimage.gaussian_filter1d(Q.normal(size=m), 2.2) * 3 + (2 if KIND != "husk" else 9)).astype(int), 0, 26)
man = cloth("mantle", P, False, pins, frames=46, stiff=14, weight=0.6, tear=tear, out=0.004)
keep("mantle", man, 2, 0.005)


# ---------------------------------------------------------------- hard things
def tube(kind, line, rad, n=8, flat=1.0, side=None, marks=None):
    line = V(line, float)
    d = np.gradient(line, axis=0)
    d /= np.linalg.norm(d, axis=1, keepdims=True)
    x = unit(side if side is not None else np.cross(d[0], (0.31, 0.2, 0.9)))
    rad = np.broadcast_to(rad, len(line))
    pts = []
    for i, p in enumerate(line):
        x = unit(x - d[i] * (x @ d[i]))
        y = np.cross(d[i], x)
        pts += [p + x * math.cos(a) * rad[i] + y * math.sin(a) * rad[i] * flat for a in np.linspace(0, TAU, n, endpoint=False)]
    put(kind, pts, [(i * n + k, i * n + (k + 1) % n, i * n + n + (k + 1) % n, i * n + n + k) for i in range(len(line) - 1) for k in range(n)] + [tuple(range(min(n, 10)))[::-1], tuple((len(line) - 1) * n + k for k in range(min(n, 10)))],
        {"M_t": np.repeat(np.linspace(0, 1, len(line)), n), "M_u": np.tile(np.arange(n) / n * 0.1, len(line)), "M_v": np.repeat(np.linspace(0, 0.3, len(line)), n), **(marks or {})})


def lathe(kind, at, axis, prof, n=26, wide=(1, 1)):
    d = unit(axis)
    x = unit(np.cross((0, 0, 1) if abs(d[2]) < 0.9 else (1, 0, 0), d))
    y = np.cross(d, x)
    pts = [V(at, float) + d * z + (x * math.cos(a) * wide[0] + y * math.sin(a) * wide[1]) * r for r, z in prof for a in np.linspace(0, TAU, n, endpoint=False)]
    put(kind, pts, [(j * n + k, j * n + (k + 1) % n, j * n + n + (k + 1) % n, j * n + n + k) for j in range(len(prof) - 1) for k in range(n)], {"M_t": np.repeat(np.linspace(0, 1, len(prof)), n)})


# the collar: long ribs of bone that stand up behind its head like an open hand, skin stretched between them
ribs = []
count = 11
for i in range(count):
    a = math.radians(-118 + 236 * i / (count - 1))
    o = V((math.sin(a), math.cos(a) * 0.86, 0))
    high = (0.40 if KIND == "elder" else 0.345) * (0.42 + 0.58 * math.cos(a * 0.62) ** 1.5) * R.uniform(0.96, 1.04)
    base = V((0, MIDY + 0.008, 1.500)) + o * 0.092
    line = bend([base - V((0, 0, 0.035)) - o * 0.004, base + o * 0.028 + V((0, 0, high * 0.30)), base + o * (0.075 + 0.10 * high) + V((0, 0, high * 0.68)), base + o * (0.125 + 0.36 * high) + V((0, 0, high * 0.98))], 8)
    ribs.append(line)
    tube("horn", line, np.interp(np.linspace(0, 1, len(line)), (0, 0.15, 0.8, 1), (0.0085, 0.0075, 0.0042, 0.0012)), 10)
grid = []
for i in range(count - 1):
    for k in range(7):
        q = k / 7
        l = ribs[i] * (1 - q) + ribs[i + 1] * q
        top = int(len(l) * (0.93 - 0.17 * math.sin(math.pi * q)))         # its edge hangs between them
        cut_ = np.stack([np.interp(np.linspace(0, top - 1, 26), np.arange(len(l)), l[:, c]) for c in range(3)], 1)
        o = cut_ - V((0, MIDY, 0)) * 1.0
        o[:, 2] = 0
        cut_ -= o / np.linalg.norm(o, axis=1, keepdims=True) * 0.007 * math.sin(math.pi * q)
        grid.append(cut_)
grid.append(ribs[-1][:int(len(ribs[-1]) * 0.93)][np.linspace(0, int(len(ribs[-1]) * 0.93) - 1, 26).astype(int)])
grid = np.stack(grid, 1)
gn, gm = grid.shape[:2]
idx = np.arange(gn * gm).reshape(gn, gm)
co = obj("collar", grid.reshape(-1, 3), [(int(idx[i, j]), int(idx[i, j + 1]), int(idx[i + 1, j + 1]), int(idx[i + 1, j])) for i in range(gn - 1) for j in range(gm - 1)])
u, v = np.meshgrid(np.arange(gm) * 0.011, np.linspace(0, 0.3, gn))
for k, w in (("M_u", u), ("M_v", v), ("M_hem", np.clip((v - 0.27) / 0.03, 0, 1)), ("M_edge", u * 0)):
    co.data.attributes.new(k, "FLOAT", "POINT").data.foreach_set("value", w.astype(np.float32).ravel())
keep("web", co, 1, 0.0028)
# a band of metal the ribs stand in
ring = [V((math.sin(a) * 0.098, MIDY + 0.008 + math.cos(a) * 0.086, 1.500 + 0.012 * math.cos(a) - 0.010)) for a in np.linspace(math.radians(-132), math.radians(132), 60)]
tube("gold", ring, 0.0125, 12, 0.45, (0, 0, 1))
tube("gold", V(ring) + (0, 0, 0.014), 0.0032, 8)
tube("gold", V(ring) - (0, 0, 0.014), 0.0032, 8)
for s in (-1, 1):                                                          # clasps that hold the mantle, a chain across
    c = V((0.082 * s, MIDY - 0.082, 1.478))
    w = unit(V((0.30 * s, -1, 0.15)))
    lathe("gold", c, w, [(0.0005, 0.010), (0.010, 0.010), (0.0125, 0.006), (0.020, 0.006), (0.0225, 0.0035), (0.0235, 0.0), (0.020, -0.006)], 30)
    lathe("gem", c + w * 0.007, w, [(0.0095, 0.0), (0.0088, 0.0045), (0.0060, 0.0078), (0.0025, 0.0092), (0.0002, 0.0095)], 20)
    for k in range(10):
        a = TAU * k / 10
        x = unit(np.cross(w, (0, 0, 1)))
        lathe("gold", c + w * 0.0055 + (x * math.cos(a) + np.cross(w, x) * math.sin(a)) * 0.0165, w, [(0.0023, 0), (0.002, 0.0014), (0.0003, 0.0022)], 8)
for drop, ln in ((0.055, 19), (0.100, 25)):
    for i in range(ln):
        q = i / (ln - 1)
        p = lambda q: V((0.082 - 0.164 * q, MIDY - 0.098 - 0.018 * math.sin(math.pi * q), 1.466 - drop * 4 * q * (1 - q)))
        d = unit(p(q + 0.01) - p(q - 0.01))
        x = unit(np.cross(d, (0, 1, 0))) if i % 2 else V((0, 1, 0))
        tube("gold", [p(q) + d * math.cos(a) * 0.0062 + x * math.sin(a) * 0.0036 for a in np.linspace(0, TAU, 13)], 0.00125, 6)

for i in range(8):                                                         # toggles down the front of it, each in its loop of cord
    z = 1.17 + 0.036 * i
    near = PARTS["robe"][1][0]
    ok = (np.abs(near[:, 0]) < 0.02) & (np.abs(near[:, 2] - z) < 0.012)
    c = V((0, near[ok][:, 1].min() - 0.002, z + R.uniform(-0.0015, 0.0015)))
    tilt = R.uniform(-0.12, 0.12)
    d = V((math.cos(tilt), 0, math.sin(tilt)))
    lathe("horn", c - d * 0.017, d, [(0.0004, 0.0), (0.0030, 0.002), (0.0046, 0.008), (0.0036, 0.0145), (0.0034, 0.0195), (0.0046, 0.026), (0.0030, 0.032), (0.0004, 0.034)], 12)
    for s in (-1, 1):
        tube("gold", bend([c + (0.030 * s, 0.006, 0.004), c + (0.016 * s, 0.000, 0.0035), c + (0.001 * s, -0.0050, 0.0), c + (0.016 * s, 0.000, -0.0035), c + (0.030 * s, 0.006, -0.004)], 5), 0.0011, 6)

# belt: broad leather, a plate of the same metal, small dry things hanging from it
belt = [V((math.sin(a) * 0.123, MIDY - math.cos(a) * 0.108, W0 + 0.004 * math.sin(2 * a))) for a in np.linspace(0, TAU, 80)]
tube("leather", belt, 0.031, 14, 0.17, (0, 0, 1))
for dz in (-0.026, 0.026):
    tube("gold", V(belt) * (1.02, 1.0, 1) + (0, 0, dz), 0.0030, 8)
for i in range(26):
    a = TAU * (i + 0.5) / 26
    if abs(math.sin(a / 2)) > 0.3:
        w = V((math.sin(a), -math.cos(a), 0))
        lathe("gold", V((w[0] * 0.128, MIDY + w[1] * 0.113, W0)), w, [(0.0062, 0), (0.0055, 0.0025), (0.003, 0.0042), (0.0003, 0.0048)], 12)
c = V((0, MIDY - 0.112, W0))
lathe("gold", c, (0, -1, 0), [(0.0005, 0.013), (0.020, 0.013), (0.023, 0.009), (0.036, 0.009), (0.040, 0.005), (0.042, -0.002)], 40, (1.15, 0.98))
lathe("gem", c + (0, -0.010, 0), (0, -1, 0), [(0.0185, 0.0), (0.0170, 0.0060), (0.0110, 0.0110), (0.0045, 0.0132), (0.0003, 0.0136)], 28, (1.15, 0.98))
for k in range(16):
    a = TAU * k / 16
    lathe("gold", c + V((math.cos(a) * 0.0345, -0.0085, math.sin(a) * 0.0290)), (0, -1, 0), [(0.0034, 0), (0.003, 0.002), (0.0004, 0.0032)], 8)

# ---- what nobody can ever see of it is not there: nothing under its robe can come through it ----
P_, F_ = g["P"], g["F"]
gone = (P_[:, 1] > -0.115) & (P_[:, 2] > 0.36) & (P_[:, 2] < 1.31) & (np.abs(P_[:, 0]) < 0.165 + 0.10 * np.clip((1.02 - P_[:, 2]) / 0.1, 0, 1))
F_ = F_[~gone[F_].any(1)]
used = np.zeros(len(P_), bool)
used[F_] = True
new = np.cumsum(used) - 1
g["P"], g["F"] = P_[used], new[F_].astype(g["F"].dtype)
for k in [k for k in g if k.startswith("M_")]:
    g[k] = g[k][used]

# ---------------------------------------------------------------- what carries it
# Skirt, panel and mantle hang on one net of chains round its hips, so none of them can swing through another; the sleeves have a weight in their bell.
ROUND, DEEP = 14, (W0 - 0.05, 0.80, 0.53, 0.28, 0.075)
NAMES = [str(n) for n in g["names"]]
bones = {k: list(g[k]) for k in ("parents", "head", "tail", "size", "soft")}


def add(name, parent, a, b, r):
    NAMES.append(name)
    for k, v in zip(("parents", "head", "tail", "size", "soft"), (NAMES.index(parent), a, b, (r, r), 0.02)):
        bones[k].append(v)


def around(p):
    return np.mod(np.arctan2(p[:, 0], -(p[:, 1] - MIDY)), TAU) / TAU * ROUND


hung = PARTS["robe"][0][0]
here, z_ = around(hung), hung[:, 2]
lines = []
for j in range(ROUND):
    near = np.abs((here - j + ROUND / 2) % ROUND - ROUND / 2) < 0.45
    pts = [hung[near & (np.abs(z_ - z) < min(0.035, z * 0.4))].mean(0) for z in DEEP]
    low = hung[near & (z_ < 0.09)]
    way = V((math.sin(TAU * j / ROUND), -math.cos(TAU * j / ROUND), 0))
    out_ = (low - (0, MIDY, 0)) @ way
    end = low[out_ > np.quantile(out_, 0.8)].mean(0) + (0, 0, 0.010)
    lines.append([*pts, end if np.linalg.norm(end - pts[-1]) > 0.05 else pts[-1] + unit(end - pts[-1] + way * 0.03) * 0.05])      # the last of them lies on the floor
for k in range(5):
    for j in range(ROUND):
        add(f"Cloth{j:02}_{k + 1}", f"Cloth{j:02}_{k}" if k else "Hips", lines[j][k], lines[j][k + 1], 0.012)
arms_ = np.asarray(g["arms"], float)
for q, side in enumerate("LR"):
    bell = PARTS["robe"][2 + q][0]
    a = arms_[q][1] * 0.45 + arms_[q][2] * 0.55
    end = bell[bell[:, 2] < np.quantile(bell[:, 2], 0.03)].mean(0)
    add(f"ClothSleeve{side}", f"Arm{side}_Fore", a, end, 0.012)
at = {n: i for i, n in enumerate(NAMES)}


def share(s, last):
    """s: how far down a chain, in bones. How much each bone of it has there, softly at the joints; bone -1 is what the chain hangs on."""
    w = np.zeros((len(s), last + 2))
    for k in range(-1, last + 1):
        lo = ease(s, k - 0.38, k + 0.38) if k >= 0 else 1.0
        hi = 1 - ease(s, k + 1 - 0.38, k + 1 + 0.38) if k < last else 1.0
        w[:, k + 1] = lo * hi
    return w


def skirted(p):
    s = np.interp(-p[:, 2], [-DEEP[0] - 0.2, *(-z for z in DEEP), 0.0], [-1, 0, 1, 2, 3, 4, 5.0])
    down, c = share(s, 4), around(p)
    j, f = np.floor(c).astype(int), c - np.floor(c)
    w = np.zeros((len(p), len(NAMES)))
    w[:, at["Hips"]] = down[:, 0]
    for k in range(5):
        for d, much in ((0, 1 - f), (1, f)):
            np.add.at(w, (np.arange(len(p)), np.array([at[f"Cloth{q % ROUND:02}_{k + 1}"] for q in range(ROUND + 1)])[(j + d) % ROUND]), down[:, k + 1] * much)
    return w


def draped(p):
    """The mantle: its shoulders carry it above its waist."""
    w, up = skirted(p), ease(p[:, 2], 1.00, 1.27)
    w *= 1 - up[:, None]
    w[:, at["Chest"]] += up
    for side, k in (("L", 1), ("R", -1)):
        q = 0.45 * ease(p[:, 0] * k, 0.09, 0.19) * ease(p[:, 2], 1.30, 1.42)
        w *= 1 - q[:, None]
        w[:, at[f"Collar{side}"]] += q
        sh, el, _ = arms_["LR".index(side)]                                     # an elbow that goes back takes what hangs behind it along
        near = np.clip((p - sh) @ (el - sh) / ((el - sh) @ (el - sh)), 0, 1.15)
        q = 0.9 * (1 - ease(np.linalg.norm(p - sh - near[:, None] * (el - sh), axis=1), 0.10, 0.26)) * ease(near, 0.12, 0.6)
        w *= 1 - q[:, None]
        w[:, at[f"Arm{side}_Upper"]] += q
    return w


def bodice(p):
    w, z = np.zeros((len(p), len(NAMES))), p[:, 2]
    belly, chest = ease(z, 1.06, 1.17), ease(z, 1.20, 1.34)
    w[:, at["Hips"]], w[:, at["Belly"]], w[:, at["Chest"]] = 1 - belly, belly * (1 - chest), belly * chest
    for side, k in (("L", 1), ("R", -1)):
        q = 0.5 * ease(p[:, 0] * k, 0.10, 0.17) * ease(z, 1.38, 1.46)
        w *= 1 - q[:, None]
        w[:, at[f"Collar{side}"]] += q
    return w


def sleeve(q):
    side, (sh, el, wr) = "LR"[q], arms_[q]

    def fn(p):
        w = np.zeros((len(p), len(NAMES)))
        a, b = unit(el - sh), unit(wr - el)
        along = np.where((p - el) @ (a + b) < 0, (p - el) @ a, (p - el) @ b)
        upper, fore = ease((p - sh) @ a, -0.035, 0.045), ease(along, -0.055, 0.055)
        w[:, at[f"Collar{side}"]], w[:, at[f"Arm{side}_Upper"]] = 1 - upper, upper * (1 - fore)
        off = np.linalg.norm(p - el - np.clip((p - el) @ b, 0, 1)[:, None] * b, axis=1)
        loose = ease(off, 0.045, 0.150) * ease(along, 0.05, 0.16)
        w[:, at[f"Arm{side}_Fore"]], w[:, at[f"ClothSleeve{side}"]] = upper * fore * (1 - loose), upper * fore * loose
        return w
    return fn


HOLD = {"robe": [skirted, bodice, sleeve(0), sleeve(1)], "panel": [skirted], "mantle": [draped]}
for k, fns in HOLD.items():
    w = np.concatenate([fn(p[0]) for fn, p in zip(fns, PARTS[k], strict=True)])
    I = np.argsort(-w, 1)[:, :4]
    W = np.take_along_axis(w, I, 1)
    g[f"H_{k}_I"], g[f"H_{k}_W"] = I.astype(np.int32), (W / W.sum(1, keepdims=True)).astype(np.float32)
for k, ps in PARTS.items():                                                # what is hard sits still on what is under it
    if k not in HOLD:
        PARTS[k] = [(p, f, m, at["Chest" if p[:, 2].mean() > 1.3 else "Hips"]) for p, f, m, _ in ps]
for k, v in bones.items():
    g[k] = np.array(v, dtype=g[k].dtype)
g["names"] = np.array(NAMES)
for k, n in (("robe", 26000), ("mantle", 10000), ("panel", 1400), ("gold", 7000), ("web", 1500), ("horn", 1700)):   # how many triangles each gets in the game
    g[f"H_{k}_TRIS"] = n

kinds = [str(k) for k in g["kinds"]]
for k, ps in PARTS.items():
    n, P, F, M, N_, B = 0, [], [], {}, [], []
    keys = sorted({q for p in ps for q in p[2]})
    for i, (p, f, mk, b) in enumerate(ps):
        P.append(p), F.append(np.where(f >= 0, f + n, -1)), N_.append(np.full(len(p), i)), B.append(np.full(len(p), b))
        for q in keys:
            M.setdefault(q, []).append(mk.get(q, np.zeros(len(p), np.float32)))
        n += len(p)
    g[f"H_{k}_P"], g[f"H_{k}_F"], g[f"H_{k}_N"], g[f"H_{k}_B"] = np.concatenate(P), np.concatenate(F), np.concatenate(N_), np.concatenate(B)
    for q in keys:
        g[f"H_{k}_{q}"] = np.concatenate(M[q]).astype(np.float32)
    kinds.append(k)
g["kinds"] = np.array(sorted(set(kinds)))
np.savez_compressed(OUT, **g)
print("DRESSED", OUT, {k: len(g[f"H_{k}_P"]) for k in g["kinds"]})
