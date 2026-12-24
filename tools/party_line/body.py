"""Makes the game's body out of the Guess (docs/design/party-line.md): a light mesh, one picture sheet for the skin and one for
the hard parts, a skeleton and its skin weights.

  python3 tools/party_line/body.py <folder with Guess.npz> [--sheet 4096] [--tris 46000] [--no-bake]

Writes Body.npz (points, triangles, corners' places on the sheets, bones, weights) and T_Guess_*.png beside it. moves.py makes
its movements from Body.npz, pack.py puts all of it in one GLB."""
import argparse
import json
import math
import os
import sys

import bpy
import numpy as np
import xatlas
from scipy.sparse import coo_matrix, diags, identity
from scipy.sparse.linalg import splu

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from flesh import hard, skin  # noqa: E402

P = argparse.ArgumentParser()
P.add_argument("folder"), P.add_argument("--sheet", type=int, default=4096), P.add_argument("--tris", type=int, default=46000)
P.add_argument("--no-bake", action="store_true")
A = P.parse_args()
G = np.load(A.folder + "/Guess.npz")
LIMBS = {1: "FrontR", 4: "FrontL", 3: "BackR", 2: "BackL", 5: "Fifth"}           # faces -Y, so its left is +X
FINGERS = {1: 7, 2: 7, 3: 7, 4: 7, 5: 6}
bpy.ops.wm.read_factory_settings(use_empty=True)
SC = bpy.context.scene


# ---- the skeleton: every bone from its joint to the next, `size` the thickness of the flesh round it, `soft` how far a bend spreads ----
BONES = []           # name, parent, head, tail, size at head, size at tail, soft


def bone(name, parent, head, tail, r0, r1, soft):
    BONES.append((name, parent, np.array(head, float), np.array(tail, float), r0, r1, soft))


sp, neck = G["J_spine"], G["J_neck"]
at = lambda line, t: line[int(round(t * (len(line) - 1)))]
bone("Body", "", at(sp, 0.50), at(sp, 0.62), 0.18, 0.20, 0.12)
bone("Hind1", "Body", at(sp, 0.50), at(sp, 0.25), 0.18, 0.16, 0.10)
bone("Hind2", "Hind1", at(sp, 0.25), at(sp, 0.0), 0.16, 0.10, 0.08)
bone("Chest1", "Body", at(sp, 0.62), at(sp, 0.80), 0.20, 0.23, 0.10)
bone("Chest2", "Chest1", at(sp, 0.80), at(sp, 1.0), 0.23, 0.13, 0.08)
for i, (a, b) in enumerate(((0.0, 0.34), (0.34, 0.67), (0.67, 1.0))):
    bone(f"Neck{i + 1}", f"Neck{i}" if i else "Chest2", at(neck, a), at(neck, b), (0.118, 0.066, 0.072)[i], (0.066, 0.072, 0.085)[i], 0.045)
mid, right, up, front = G["J_mouth"]
bone("Ear", "Neck3", at(neck, 1.0), at(neck, 1.0) + (0, 0, 0.36), 0.12, 0.16, 0.05)
for name, way in (("LipR", right - mid), ("LipL", mid - right), ("LipT", up - mid), ("LipB", mid - up)):
    bone(name, "Ear", mid + way * 0.75 - (front - mid) * 0.35, mid + way * 1.15, 0.015, 0.015, 0.014)
for k, name in LIMBS.items():
    j = G[f"J_limb{k}"]
    small = 0.62 if k == 5 else 1.0
    top = "Chest2" if k in (1, 4, 5) else "Hind1"
    for i, part in enumerate(("Upper", "Mid", "Fore")):
        bone(f"{name}_{part}", f"{name}_{('Upper', 'Mid', 'Fore')[i - 1]}" if i else top, j[i], j[i + 1], (0.080, 0.056, 0.048)[i] * small, (0.056, 0.048, 0.034)[i] * small, (0.055, 0.038, 0.034)[i] * small)
    knuckles = np.mean([G[f"J_finger{k}_{i}"][0] for i in range(FINGERS[k])], 0)
    bone(f"{name}_Hand", f"{name}_Fore", j[3], knuckles, 0.036 * small, 0.040, 0.022)
    for i in range(FINGERS[k]):
        f = G[f"J_finger{k}_{i}"]
        bone(f"{name}_F{i}a", f"{name}_Hand", f[0], f[1], 0.0165, 0.0150, 0.009)
        bone(f"{name}_F{i}b", f"{name}_F{i}a", f[1], f[3], 0.0150, 0.0120, 0.007)
cord = G["J_cord"]
CUTS = np.linspace(0, len(cord) - 1, 8).round().astype(int)
for i in range(7):
    bone(f"Cord{i + 1}", f"Cord{i}" if i else "Fifth_Hand", cord[CUTS[i]], cord[CUTS[i + 1]], 0.006, 0.006, 0.010)
NAME = [b[0] for b in BONES]


# ---- a lighter mesh ----
def made(name, p, f, mat, attrs=()):
    me = bpy.data.meshes.new(name)
    me.from_pydata(p.tolist(), [], [[int(i) for i in q if i >= 0] for q in f])
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    for k in attrs:
        me.attributes.new(k, "FLOAT", "POINT").data.foreach_set("value", G[k].astype(np.float32))
    me.materials.append(mat)
    o = bpy.data.objects.new(name, me)
    SC.collection.objects.link(o)
    return o


def arrays(o):
    me = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    me.calc_loop_triangles()
    p = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", p)
    t = np.empty(len(me.loop_triangles) * 3, np.int32)
    me.loop_triangles.foreach_get("vertices", t)
    return p.reshape(-1, 3), t.reshape(-1, 3)


def stood(p):
    """Its fingers rest on the ground, not in it."""
    q = p.copy()
    low = q[:, 2] < 0.014
    q[low, 2] = 0.014 * np.exp((q[low, 2] - 0.014) / 0.014)
    return q


high = made("high", stood(G["P"]), G["F"], skin(), ("red", "wet", "tongue", "mouth", "ear", "lips"))
fine = high.vertex_groups.new(name="keep")                 # where the triangles go: fingers, the ear, the mouth; the trunk is round
nearest = np.full(len(G["P"]), 9.0)
for k in LIMBS:
    for i in range(FINGERS[k]):
        for q in G[f"J_finger{k}_{i}"]:
            nearest = np.minimum(nearest, np.linalg.norm(G["P"] - q, axis=1))
keep = np.clip(1.15 - nearest / 0.05, 0, 1) * 0.55 + np.clip(G["lips"] + G["mouth"], 0, 1) * 0.35 + 0.15
for lvl in range(1, 21):
    sel = np.nonzero(np.round(keep * 20) == lvl)[0]
    if len(sel):
        fine.add(sel.tolist(), lvl / 20, "REPLACE")
mod = high.modifiers.new("less", "DECIMATE")
mod.ratio, mod.vertex_group, mod.vertex_group_factor, mod.use_collapse_triangulate = A.tris / len(G["F"]), "keep", 2.0, True
lowP, lowF = arrays(high)
high.modifiers.remove(mod)
print("skin", len(G["F"]), "->", len(lowF), "triangles")

HARDS = ("nail", "tooth", "brass", "cord", "hair")
hards = [made(k, stood(G[k + "_P"]), G[k + "_F"], hard(k)) for k in HARDS]
hp, hf, kind, n = [], [], [], 0
for k, o in zip(HARDS, hards):
    p, f = arrays(o)
    hp.append(p), hf.append(f + n), kind.append(np.full(len(p), HARDS.index(k)))
    n += len(p)
hardP, hardF, kind = np.concatenate(hp), np.concatenate(hf), np.concatenate(kind)


# ---- places on the sheets ----
def unwrap(p, f, size, pad):
    a = xatlas.Atlas()
    a.add_mesh(p, f.astype(np.uint32))
    c, k = xatlas.ChartOptions(), xatlas.PackOptions()
    c.max_cost, c.normal_deviation_weight, c.max_iterations = 6.0, 1.2, 2
    k.resolution, k.padding, k.bilinear, k.blockAlign = size, pad, True, True
    a.generate(c, k)
    points, corners, uv = a[0]
    uv = uv * np.array([a.width, a.height]) / max(a.width, a.height)
    print("sheet", a.width, a.height, "charts", a.chart_count, "full", round(float(a.utilization), 2))
    return points, corners.astype(np.int32), uv


sm, sf, suv = unwrap(lowP, lowF, A.sheet, 6)
km, kf, kuv = unwrap(hardP, hardF, A.sheet // 2, 3)


# ---- weights: nearest bone, then let run over the skin as far as the joint there is soft ----
def off(p, b):
    """How far p is outside the flesh of bone b, in metres."""
    ab = b[3] - b[2]
    t = np.clip((p - b[2]) @ ab / max(ab @ ab, 1e-9), 0, 1)
    d = np.linalg.norm(p - b[2] - t[:, None] * ab, axis=1)
    return d - (b[4] + (b[5] - b[4]) * t)


def weigh(p, f, some):
    d = np.stack([off(p, BONES[i]) for i in some], 1)
    own = np.array(some)[d.argmin(1)]
    w = np.zeros((len(p), len(BONES)))
    w[np.arange(len(p)), own] = 1
    e = np.unique(np.sort(np.concatenate([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 0]]]), 1), axis=0)
    long = np.linalg.norm(p[e[:, 0]] - p[e[:, 1]], axis=1)
    soft = np.array([b[6] for b in BONES])[own]
    for _ in range(12):                                    # how soft it is changes smoothly too
        s2 = np.zeros(len(p)) + soft
        c = np.ones(len(p))
        for a, b in ((0, 1), (1, 0)):
            np.add.at(s2, e[:, a], soft[e[:, b]]), np.add.at(c, e[:, a], 1)
        soft = s2 / c
    g = 1 / np.maximum(long, 1e-4) ** 2
    deg = np.bincount(np.r_[e[:, 0], e[:, 1]], minlength=len(p))
    n = len(p)
    W = coo_matrix((np.r_[g, g], (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), shape=(n, n)).tocsr()
    L = diags(np.asarray(W.sum(1)).ravel()) - W
    M = splu((identity(n) + diags(soft ** 2 * 2 / np.maximum(deg, 1)) @ L).tocsc())
    used = np.unique(own)
    w[:, used] = M.solve(w[:, used])
    return own, np.clip(w, 0, 1)


def four(w):
    order = np.argsort(-w, 1)[:, :4]
    v = np.take_along_axis(w, order, 1)
    v[v < 0.02] = 0
    return order.astype(np.int32), (v / v.sum(1, keepdims=True)).astype(np.float32)


fleshy = [i for i, b in enumerate(BONES) if not b[0].startswith(("Cord", "Lip"))]
own, W = weigh(lowP.astype(float), lowF, fleshy)
# The lips: which way from the middle of the mouth, fading out over the ear.
right_, up_ = (right - mid) / np.linalg.norm(right - mid), (up - mid) / np.linalg.norm(up - mid)
fwd_ = np.cross(right_, up_)
fwd_ *= np.sign(fwd_ @ (front - mid))


def lips(p, w, teeth=False):
    d = p - mid
    x, y, z = d @ right_, d @ up_, d @ fwd_
    r = np.hypot(x, y)
    much = np.clip((0.165 - r) / 0.075, 0, 1) * np.clip((0.10 - np.abs(z + 0.02)) / 0.05, 0, 1) * np.clip(r / 0.045, 0, 1)
    much = np.ones(len(p)) if teeth else much * much * (3 - 2 * much)
    much = much * (w[:, NAME.index("Ear")] > 0.5)
    c, s = x / np.maximum(r, 1e-6), y / np.maximum(r, 1e-6)
    ways = np.stack([np.maximum(c, 0) ** 2, np.maximum(-c, 0) ** 2, np.maximum(s, 0) ** 2, np.maximum(-s, 0) ** 2], 1)
    w *= (1 - much)[:, None]
    for i, q in enumerate(("LipR", "LipL", "LipT", "LipB")):
        w[:, NAME.index(q)] += much * ways[:, i]


tongue = np.zeros(len(lowP), bool)
from scipy.spatial import cKDTree  # noqa: E402
_, ix = cKDTree(stood(G["P"])).query(lowP)
hold = W.copy()
lips(lowP, W)
t = G["tongue"][ix][:, None]
W = hold * t + W * (1 - t)

# Hard parts go with one bone each, or as the skin under them: a nail with its finger, a tooth with its lip.
KW = np.zeros((len(hardP), len(BONES)))
of = lambda k: kind == HARDS.index(k)
tips = [i for i, b in enumerate(BONES) if b[0][-1] == "b" and "_F" in b[0]]
j = np.nonzero(of("nail"))[0]
for g in j.reshape(-1, 42):
    KW[g, min(tips, key=lambda i: off(hardP[g].mean(0)[None], BONES[i])[0])] = 1
ears = of("tooth") | of("hair")
KW[ears, NAME.index("Ear")] = 1
teeth = np.nonzero(of("tooth"))[0].reshape(-1, 50)
q = KW[teeth[:, 0]].copy()
lips(hardP[teeth].mean(1), q, True)
KW[teeth] = q[:, None]
q = KW[of("hair")]
root = hardP[of("hair")].reshape(-1, 12, 3)[:, :3].mean(1)
q0 = q[::12].copy()
lips(root, q0)
KW[of("hair")] = np.repeat(q0, 12, 0)
b = np.nonzero(of("brass"))[0]                            # in the order guess.py made them: the receiver, the torn wires, the rings
part = np.arange(len(b))
KW[b, np.where(part < 11 * 28, NAME.index("Fifth_Hand"), np.where(part < 11 * 28 + 9 * 10, NAME.index("Cord7"), NAME.index("Ear")))] = 1
c = np.nonzero(of("cord"))[0]
step = np.linalg.norm(np.diff(cord, axis=0), axis=1)
run = np.r_[0, np.cumsum(step)]
d = np.linalg.norm(hardP[c][:, None] - cord[None], axis=2).argmin(1)
mids = [(run[CUTS[i]] + run[CUTS[i + 1]]) / 2 for i in range(7)]
for g, v in zip(c, run[d]):
    x = np.interp(v, mids, np.arange(7.0))
    lo = min(int(x), 5)
    KW[g, NAME.index(f"Cord{lo + 1}")] += 1 - (x - lo)
    KW[g, NAME.index(f"Cord{lo + 2}")] += x - lo

I0, V0 = four(W)
I1, V1 = four(KW)
np.savez_compressed(A.folder + "/Body.npz", names=NAME, parents=[NAME.index(b[1]) if b[1] else -1 for b in BONES], head=np.array([b[2] for b in BONES], np.float32), tail=np.array([b[3] for b in BONES], np.float32),
                    size=np.array([(b[4], b[5]) for b in BONES], np.float32),
                    P=np.concatenate([lowP[sm], hardP[km]]), F=np.concatenate([sf, kf + len(sm)]), UV=np.concatenate([suv, kuv]).astype(np.float32), slot=np.r_[np.zeros(len(sf), np.int32), np.ones(len(kf), np.int32)],
                    I=np.concatenate([I0[sm], I1[km]]), W=np.concatenate([V0[sm], V1[km]]), mid=mid, right=right_, up=up_, front=fwd_)
print(len(BONES), "bones,", len(sf) + len(kf), "triangles")
if A.no_bake:
    sys.exit()

# ---- the pictures ----
SC.render.engine, SC.cycles.samples = "CYCLES", 4


def flat(name, p, f, uv, mat_name, size):
    me = bpy.data.meshes.new(name)
    me.from_pydata(p.tolist(), [], f.tolist())
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    me.uv_layers.new(name="UV").data.foreach_set("uv", uv[f.ravel()].astype(np.float32).ravel())
    o = bpy.data.objects.new(name, me)
    SC.collection.objects.link(o)
    m = bpy.data.materials.new(mat_name)
    m.use_nodes = True
    me.materials.append(m)
    node = m.node_tree.nodes.new("ShaderNodeTexImage")
    m.node_tree.nodes.active = node
    return o, node


def bake(srcs, low, node, tag, size, far):
    for s in bpy.data.objects:
        s.hide_render = s not in srcs and s is not low
        s.select_set(s in srcs or s is low)
    bpy.context.view_layer.objects.active = low
    for what, kind_ in (("BaseColor", "EMIT"), ("Rough", "EMIT"), ("Metal", "EMIT"), ("Normal", "NORMAL"), ("AO", "AO")):
        if what == "Metal" and tag == "Skin":
            continue
        im = bpy.data.images.new(f"{tag}_{what}", size // 2 if what == "AO" else size, size // 2 if what == "AO" else size, float_buffer=what == "Normal")
        im.colorspace_settings.name = "sRGB" if what == "BaseColor" else "Non-Color"
        node.image = im
        undo = []
        if kind_ == "EMIT":
            for m in {s.data.materials[0] for s in srcs}:
                t = m.node_tree
                p = next(x for x in t.nodes if x.type == "BSDF_PRINCIPLED")
                out = next(x for x in t.nodes if x.type == "OUTPUT_MATERIAL")
                e = t.nodes.new("ShaderNodeEmission")
                i = p.inputs[{"BaseColor": "Base Color", "Rough": "Roughness", "Metal": "Metallic"}[what]]
                if i.is_linked:
                    t.links.new(i.links[0].from_socket, e.inputs[0])
                else:
                    v = i.default_value
                    e.inputs[0].default_value = tuple(v) if hasattr(v, "__len__") else (v, v, v, 1)
                t.links.new(e.outputs[0], out.inputs[0])
                undo.append((t, p, out, e))
        SC.cycles.samples = 24 if what == "AO" else 4
        bpy.ops.object.bake(type=kind_, use_selected_to_active=True, cage_extrusion=far, max_ray_distance=far * 2.2, margin=8, normal_space="TANGENT")
        for t, p, out, e in undo:
            t.links.new(p.outputs[0], out.inputs[0])
            t.nodes.remove(e)
        im.filepath_raw, im.file_format = f"{A.folder}/T_Guess_{tag}_{what}.png", "PNG"
        im.save()
        print("baked", tag, what, flush=True)


low, node = flat("low", lowP[sm], sf, suv, "Low_Skin", A.sheet)
bake([high], low, node, "Skin", A.sheet, 0.010)
low.hide_render = True
kit, node = flat("kit", hardP[km], kf, kuv, "Low_Hard", A.sheet // 2)
bake(hards, kit, node, "Hard", A.sheet // 2, 0.0006)
