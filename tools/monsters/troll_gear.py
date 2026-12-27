"""What the troll wears (docs/design/troll.md): a worn hide loincloth, hung from a twisted rope under its belly, draped by a cloth simulation over the body itself.

  python3 tools/monsters/troll_gear.py <troll shape.npz> <out.npz>"""
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Euler, Vector
from mathutils.bvhtree import BVHTree
from scipy.ndimage import gaussian_filter1d

G, OUT = np.load(sys.argv[1]), sys.argv[2]
R = random.Random(3)
P, F = G["P"].astype(float), G["F"]
near = (P[F].mean(1)[:, 2] > 0.35) & (P[F].mean(1)[:, 2] < 1.95) & (abs(P[F].mean(1)[:, 0]) < 0.80)
tree = BVHTree.FromPolygons(P.tolist(), F[near].tolist())
NA, NZ = 150, 34
A = np.linspace(-math.pi, math.pi, NA, endpoint=False)


def hit(a, z, most=0.66):
    """Outermost skin round its hips at height z; a 0 is ahead."""
    c = Vector((0, 0.10, z))
    d = Vector((math.sin(a), -math.cos(a), 0))
    p, *_ = tree.ray_cast(c + d * most, -d)
    return np.array(p) if p else np.array(c + d * 0.3)


high = 1.355 + 0.205 * (1 - np.cos(A)) / 2                                                  # under the belly in front, over the rump behind
belt = np.stack([hit(a, z) for a, z in zip(A, high)])
r = np.linalg.norm(belt[:, :2] - (0, 0.10), axis=1)
r = gaussian_filter1d(np.maximum(r, gaussian_filter1d(r, 4, mode="wrap")), 3, mode="wrap") + 0.022
belt = np.stack([np.sin(A) * r, 0.10 - np.cos(A) * r, high], 1)

# the hide: two old pelts, one before and one behind, their edges torn, more slit than sewn at the sides
q = np.random.RandomState(5)
wob = gaussian_filter1d(q.normal(size=NA), 2.0, mode="wrap") * 1.6 + gaussian_filter1d(q.normal(size=NA), 7, mode="wrap") * 2.2
front, back = np.exp(-(A / 0.86) ** 4), np.exp(-((np.abs(A) - math.pi) / 1.05) ** 4)
long = 0.13 + 0.62 * front + 0.46 * back + 0.05 * wob
long = np.maximum(long, 0.10)
rest = np.stack([belt + np.stack([np.sin(A) * 0.09 * t, -np.cos(A) * 0.09 * t, -long * t], 1) for t in np.linspace(0, 1, NZ)])
idx = np.arange(NA * NZ).reshape(NZ, NA)
TORN = {int(c): int(d) for c, d in zip(q.choice(NA, 11, replace=False), q.randint(4, 13, 11))}                    # torn up from the hem
quads = [(idx[j, i], idx[j, (i + 1) % NA], idx[j + 1, (i + 1) % NA], idx[j + 1, i]) for j in range(NZ - 1) for i in range(NA) if not (j > 5 and abs(abs(A[i]) - 1.20) < 0.035) and not (i in TORN and j > NZ - TORN[i])]

bpy.ops.wm.read_factory_settings(use_empty=True)
S = bpy.context.scene


def obj(name, p, f):
    me = bpy.data.meshes.new(name)
    me.from_pydata(np.asarray(p).tolist(), [], np.asarray(f).tolist() if not isinstance(f, list) else f)
    o = bpy.data.objects.new(name, me)
    S.collection.objects.link(o)
    return o


cell = np.floor(P / 0.022).astype(np.int64) @ (1, 100003, 10000600009)                    # the body thinned to 2 cm: cloth feels no finer, and it is a hundred times quicker
_, first, back_to = np.unique(cell, return_index=True, return_inverse=True)
cnt = np.bincount(back_to.ravel())
LP = np.stack([np.bincount(back_to.ravel(), P[:, k]) / cnt for k in range(3)], 1)
LF = np.unique(back_to.ravel()[F[near]], axis=0)
LF = LF[(LF[:, 0] != LF[:, 1]) & (LF[:, 1] != LF[:, 2]) & (LF[:, 0] != LF[:, 2])]
used, LF = np.unique(LF, return_inverse=True)
body = obj("body", LP[used], LF.reshape(-1, 3))
print("body to drape over:", len(LF.reshape(-1, 3)), flush=True)
body.modifiers.new("c", "COLLISION")
body.collision.thickness_outer, body.collision.cloth_friction = 0.010, 12
cloth = obj("cloth", rest.reshape(-1, 3), quads)
pin = cloth.vertex_groups.new(name="pin")
pin.add(idx[0].tolist() + idx[1].tolist(), 1.0, "REPLACE")
m = cloth.modifiers.new("cloth", "CLOTH")
s = m.settings
s.quality, s.mass, s.vertex_group_mass = 6, 1.1, "pin"
s.tension_stiffness = s.compression_stiffness = 40
s.shear_stiffness, s.bending_stiffness, s.air_damping = 15, 3.0, 2.0
m.collision_settings.collision_quality, m.collision_settings.distance_min = 3, 0.008
m.point_cache.frame_end = 45
for fr in range(1, 46):
    S.frame_set(fr)
ev = cloth.evaluated_get(bpy.context.evaluated_depsgraph_get())
X = np.array([v.co for v in ev.data.vertices])
print("cloth settled, lowest", X[:, 2].min().round(3), flush=True)

# finer, thick, its edge worn
fine = obj("fine", X, quads)
for kind, v in (("SUBSURF", dict(levels=2, render_levels=2)), ("SOLIDIFY", dict(thickness=0.009, offset=1.0)), ("BEVEL", dict(width=0.0022, segments=2, limit_method="ANGLE"))):
    mo = fine.modifiers.new(kind, kind)
    for k, x in v.items():
        setattr(mo, k, x)
fine.data.attributes.new("edge", "FLOAT", "POINT").data.foreach_set("value", np.clip((np.repeat(np.linspace(0, 1, NZ), NA) - 0.80) / 0.2, 0, 1).astype(np.float32))
me = fine.evaluated_get(bpy.context.evaluated_depsgraph_get()).data
CP = np.array([v.co for v in me.vertices])
CF = np.array([[*p.vertices] + [-1] * (4 - len(p.vertices)) for p in me.polygons if len(p.vertices) <= 4])
E = np.zeros(len(CP), np.float32)
me.attributes["edge"].data.foreach_get("value", E)
used, CF_ = np.unique(CF, return_inverse=True)                                              # threads the tears left hanging on nothing fell to the floor: gone
CF_ = CF_.reshape(CF.shape) - (used[0] < 0)
used = used[used >= 0]
CP, E, CF = CP[used], E[used], CF_
out = {"H_hide_P": CP.astype(np.float32), "H_hide_F": CF.astype(np.int32), "H_hide_M_edge": E}

# the rope that holds it, three strands, and a knot with long ends at its side
sys.argv = [sys.argv[0]]
import anatomy  # noqa: E402
import sculpt  # noqa: E402

t = np.arange(NA + 1) % NA
line = belt[t] + np.stack([np.sin(A[t]), -np.cos(A[t]), np.zeros(NA + 1)], 1) * 0.012
u = np.repeat(np.linspace(0, 1, 5)[:-1], 1)
dense = np.concatenate([[line[i] * (1 - w) + line[i + 1] * w for w in u] for i in range(NA)] + [line[-1:]])
way = np.gradient(dense, axis=0)
way /= np.linalg.norm(way, axis=1, keepdims=True)
outw = np.stack([dense[:, 0], dense[:, 1] - 0.10, 0 * dense[:, 0]], 1)
outw /= np.linalg.norm(outw, axis=1, keepdims=True)
upw = np.cross(way, outw)
for k in range(3):
    g = np.arange(len(dense)) * 0.42 + k * 2 * math.pi / 3
    sculpt.tube("rope", dense + (outw * np.cos(g)[:, None] + upw * np.sin(g)[:, None]) * 0.0125, 0.0135, 8, "")
knot = belt[int(NA * 0.5 + 24)] + np.array((0.02, -0.03, 0))
sculpt.lathe("rope", knot - (0.03, 0, 0), (1, -0.3, 0.1), [(0.004, -0.01), (0.030, 0.004), (0.038, 0.026), (0.030, 0.050), (0.004, 0.064)], 14)
for k, (dx, l) in enumerate(((-0.015, 0.26), (0.02, 0.34))):
    for h in range(3):
        g = np.linspace(0, 22, 40) + h * 2.1
        z = np.linspace(0, 1, 40)
        sculpt.tube("rope", np.stack([knot[0] + dx * (1 + z) + 0.008 * np.cos(g) + 0.012 * np.sin(5 * z + k), knot[1] - 0.030 - 0.02 * z + 0.008 * np.sin(g), knot[2] - 0.02 - l * z], 1), 0.0085, 7, "", 0.8)
# and what is left of the last people who came to see about it: a skull and two arm bones on strings
bones = np.load(os.path.join(anatomy.DATA, "Skeleton.npz"))
SKULL = "ethmoid frontal maxilla_L maxilla_R nasal_L nasal_R palatine_L palatine_R parietal_L parietal_R temporal_L temporal_R zygomatic_L zygomatic_R occipital sphenoid vomer".split() + [f"tooth_U{i}_{s}" for i in (1, 3, 4, 6, 7) for s in "LR"]


def trophy(names, at, turn, keep, up=1):
    """Bones of a person, thinned to `keep` of their faces, hung by their top at `at`, turned (x, y, z degrees)."""
    p, f, k = [], [], 0
    for b in names:
        p.append(bones["P_" + b]), f.append(bones["F_" + b] + k)
        k += len(p[-1])
    o = obj("b", np.concatenate(p), np.concatenate(f))
    mo = o.modifiers.new("d", "DECIMATE")
    mo.ratio = keep
    e = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).data
    p = np.array([v.co for v in e.vertices])
    p -= (p.max(0) + p.min(0)) / 2
    p = p @ np.array(Euler([math.radians(a) for a in turn]).to_matrix()).T * 1.08
    p += np.array(at) - (0, 0, p[:, 2].max())
    sculpt.HARD.append(("bone", p, [tuple(t.vertices) for t in e.polygons], ""))
    bpy.data.objects.remove(o)


def string(a, b, r=0.0045):
    t = np.linspace(0, 1, 9)[:, None]
    sculpt.tube("rope", np.asarray(a) * (1 - t) + np.asarray(b) * t + np.stack([0 * t[:, 0], -0.012 * np.sin(t[:, 0] * math.pi), 0 * t[:, 0]], 1), r, 6, "")


def outside(a, z, off):
    d = np.array((math.sin(a), -math.cos(a), 0))
    p = [x for x in (tree.ray_cast(Vector((0, 0.10, w)) + Vector(d) * 0.75, -Vector(d))[0] for w in np.linspace(z - 0.06, z + 0.06, 5)) if x]
    far = max([np.linalg.norm((np.array(x) - (0, 0.10, 0))[:2]) for x in p] + [0.3])
    c = CP[(np.abs(CP[:, 2] - z) < 0.08) & (np.abs(np.arctan2(CP[:, 0], 0.10 - CP[:, 1]) - a) < 0.25)]
    if len(c):
        far = max(far, np.linalg.norm((c - (0, 0.10, 0))[:, :2], axis=1).max())
    return np.array((0, 0.10, z)) + d * (far + off)


for names, a, drop, off, turn, keep in ((SKULL, -0.86, 0.09, 0.085, (12, 6, -50), 0.16), (["humerus_R"], -1.22, 0.07, 0.020, (4, 8, 20), 0.5), (["ulna_L"], -1.36, 0.06, 0.020, (-6, -9, 0), 0.8), (["mandible"], 0.98, 0.16, 0.045, (50, 10, 40), 0.35)):
    i = int((a + math.pi) / (2 * math.pi) * NA) % NA
    top = belt[i]
    at = outside(a, top[2] - drop - 0.10, off)
    at[2] = top[2] - drop
    trophy(names, at, turn, keep)
    for dx in (-0.012, 0.012):
        string(top + np.array((dx, 0, 0)) + (at - top) * (1, 1, 0) * 0.6, at + np.array((-dx, 0, -0.012)))
for want in ("rope", "bone"):
    ps, fs, n = [], [], 0
    for kind, p, f, b in sculpt.HARD:
        if kind == want:
            ps.append(p)
            fs += [[x + n for x in face] + [-1] * (8 - len(face)) for face in f]
            n += len(p)
    out[f"H_{want}_P"], out[f"H_{want}_F"] = np.concatenate(ps).astype(np.float32), np.array(fs, np.int32)
np.savez_compressed(OUT, kinds=["hide", "rope", "bone"], belt=belt, **out)
print("GEAR", OUT, len(CP), "points of hide")
