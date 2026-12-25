"""Makes the game's body out of a shape (docs/design/monster-making.md): a light mesh, one picture sheet for the skin and one for the
hard parts, its skeleton and skin weights.

  python3 tools/monsters/body.py <PorchLight|Cradle|Undertow> <folder with Shape.npz> [--sheet 4096] [--tris 60000] [--no-bake]

Writes Body.npz and T_<name>_*.png beside it. The skeleton comes with the shape (sculpt.py), so any new monster goes through here as it is."""
import argparse
import os
import sys

import bpy
import numpy as np
import xatlas
from scipy.sparse import coo_matrix, diags, identity
from scipy.sparse.linalg import splu
from scipy.spatial import cKDTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import look  # noqa: E402

P = argparse.ArgumentParser()
P.add_argument("who"), P.add_argument("folder"), P.add_argument("--sheet", type=int, default=4096), P.add_argument("--tris", type=int, default=60000)
P.add_argument("--no-bake", action="store_true")
A = P.parse_args()
G = np.load(A.folder + "/Shape.npz")
NAME = [str(n) for n in G["names"]]
HEAD, TAIL, SIZE, SOFT = G["head"].astype(float), G["tail"].astype(float), G["size"].astype(float), G["soft"].astype(float)
KINDS = [str(k) for k in G["kinds"]]
MARKS = ["M_" + str(m) for m in G["marks"]]
bpy.ops.wm.read_factory_settings(use_empty=True)
SC = bpy.context.scene


def stood(p):
    """Its toes and fingers rest on the ground, not in it."""
    q = p.astype(float).copy()
    low = q[:, 2] < 0.012
    q[low, 2] = 0.012 * np.exp((q[low, 2] - 0.012) / 0.012)
    return q


def made(name, p, f, mat, marks=()):
    me = bpy.data.meshes.new(name)
    me.from_pydata(p.tolist(), [], [[int(i) for i in q if i >= 0] for q in f])
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    for k in marks:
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


# ---- a lighter mesh: the triangles go where things are thin ----
HP = stood(G["P"])
high = made("high", HP, G["F"], look.SKIN[A.who](), MARKS)
thin = [i for i in range(len(NAME)) if SIZE[i].min() < 0.024]
spots = np.concatenate([HEAD[thin] * (1 - t) + TAIL[thin] * t for t in np.linspace(0, 1, 5)])
keep = np.clip(1.2 - cKDTree(spots).query(HP)[0] / 0.05, 0, 1) * 0.6 + 0.15
for k in ("M_lips", "M_lip", "M_gum", "M_tongue", "M_fungus", "M_pane"):
    if k in G.files:
        keep = np.maximum(keep, 0.15 + 0.35 * np.clip(G[k], 0, 1))
less = high.vertex_groups.new(name="keep")
for lvl in range(1, 21):
    sel = np.nonzero(np.round(keep * 20) == lvl)[0]
    if len(sel):
        less.add(sel.tolist(), lvl / 20, "REPLACE")
mod = high.modifiers.new("less", "DECIMATE")
mod.ratio, mod.vertex_group, mod.vertex_group_factor, mod.use_collapse_triangulate = A.tris / len(G["F"]), "keep", 2.0, True
lowP, lowF = arrays(high)
high.modifiers.remove(mod)
print("skin", len(G["F"]), "->", len(lowF), "triangles")
hards = [made(k, stood(G[f"H_{k}_P"]), G[f"H_{k}_F"], look.hard(k)) for k in KINDS]
GROWS = ("moss", "weed", "shell", "mussel", "cord", "float")   # sits on the skin and goes with the very spot it sits on
hp, hf, hb, hn, n, parts = [], [], [], [], 0, 0
for k, o in zip(KINDS, hards):
    p, f = arrays(o)
    hp.append(p), hf.append(f + n), hb.append(G[f"H_{k}_B"] * 0 - 1 if k in GROWS else G[f"H_{k}_B"]), hn.append(G[f"H_{k}_N"] + parts)
    n += len(p)
    parts += int(G[f"H_{k}_N"].max()) + 1
hardP, hardF, hardB, hardN = (np.concatenate(q) for q in (hp, hf, hb, hn))


def unwrap(p, f, size, pad):
    a = xatlas.Atlas()
    a.add_mesh(p.astype(np.float32), f.astype(np.uint32))
    c, k = xatlas.ChartOptions(), xatlas.PackOptions()
    c.max_cost, c.normal_deviation_weight, c.max_iterations = 6.0, 1.2, 2
    k.resolution, k.padding, k.bilinear, k.blockAlign = size, pad, True, True
    a.generate(c, k)
    points, corners, uv = a[0]
    uv = uv * np.array([a.width, a.height]) / max(a.width, a.height)
    print("sheet", a.width, a.height, "charts", a.chart_count, "full", round(float(a.utilization), 2), flush=True)
    return points, corners.astype(np.int32), uv


sm, sf, suv = unwrap(lowP, lowF, A.sheet, 6)
km, kf, kuv = unwrap(hardP, hardF, A.sheet // 2, 3)


# ---- weights: nearest bone, then let run over the skin as far as the joint there is soft ----
def off(p, i):
    """How far p is outside the flesh of bone i, in metres."""
    ab = TAIL[i] - HEAD[i]
    t = np.clip((p - HEAD[i]) @ ab / max(ab @ ab, 1e-9), 0, 1)
    return np.linalg.norm(p - HEAD[i] - t[:, None] * ab, axis=1) - (SIZE[i, 0] + (SIZE[i, 1] - SIZE[i, 0]) * t)


def weigh(p, f):
    d = np.stack([off(p, i) for i in range(len(NAME))], 1)
    e = np.unique(np.sort(np.concatenate([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 0]]]), 1), axis=0)
    long = np.maximum(np.linalg.norm(p[e[:, 0]] - p[e[:, 1]], axis=1), 1e-4)
    n = len(p)
    both = lambda v: coo_matrix((np.r_[v, v], (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), shape=(n, n)).tocsr()
    own = d.argmin(1)
    # A patch that a bone holds across the air (a hand lying on somebody else's arm) goes to what it grows on.
    from scipy.sparse.csgraph import connected_components
    for _ in range(4):
        same = own[e[:, 0]] == own[e[:, 1]]
        s = coo_matrix((np.ones(same.sum()), (e[same, 0], e[same, 1])), shape=(n, n))
        _, part = connected_components(s, directed=False)
        many = np.bincount(part)
        bone = np.zeros(len(many), int)
        bone[part] = own
        main = np.zeros(len(NAME), int)                     # each bone's biggest patch is its own, however small: a finger's end has few points
        np.maximum.at(main, bone, many)
        main[[i for i, k in enumerate(NAME) if k.startswith("Bell")]] = n + 1   # what hangs on the skin has none of its own
        stray = ((many < 60) & ((many < main[bone]) | (many < 6)))[part]
        if not stray.any():
            break
        ring = both(np.ones(len(e)))
        votes = np.zeros((n, len(NAME)), np.float32)
        votes[np.arange(n), own] = ~stray
        got = votes
        for _ in range(12):
            got = ring @ got + votes * 50
            got = got / np.maximum(got.sum(1, keepdims=True), 1e-9)
        sure = stray & (got.sum(1) > 0)
        own[sure] = got[sure].argmax(1)
    w = np.zeros((n, len(NAME)))
    w[np.arange(n), own] = 1
    soft = SOFT[own]
    ring = both(np.ones(len(e)))
    deg = np.maximum(np.asarray(ring.sum(1)).ravel(), 1)
    for _ in range(12):                                    # how soft it is changes smoothly too
        soft = (soft + ring @ soft) / (1 + deg)
    W = both(1 / long ** 2)
    L = diags(np.asarray(W.sum(1)).ravel()) - W
    M = splu((identity(n) + diags(soft ** 2 * 2 / deg) @ L).tocsc())
    used = np.unique(own)
    w[:, used] = M.solve(w[:, used])
    return np.clip(w, 0, 1)


def four(w):
    order = np.argsort(-w, 1)[:, :4]
    v = np.take_along_axis(w, order, 1)
    v[v < 0.02] = 0
    return order.astype(np.int32), (v / v.sum(1, keepdims=True)).astype(np.float32)


W = weigh(lowP.astype(float), lowF)
KW = np.zeros((len(hardP), len(NAME)))
tree = cKDTree(lowP)
PARENT = G["parents"]
for q in np.unique(hardN):                                 # one piece, one hold, so nothing hard bends: that of the skin it sits in, or a nail comes off its finger
    at = np.nonzero(hardN == q)[0]
    b = int(hardB[at[0]])
    far, i = tree.query(hardP[at])
    bed = W[i[far.argmin()]]
    on = int(bed.argmax())
    if b < 0 or not NAME[b].startswith("Bell") and (on == b or PARENT[on] == b or PARENT[b] == on):
        KW[at] = bed
    else:
        KW[at, b] = 1
I0, V0 = four(W)
I1, V1 = four(KW)
np.savez_compressed(A.folder + "/Body.npz", names=NAME, parents=G["parents"], head=HEAD.astype(np.float32), tail=TAIL.astype(np.float32), size=SIZE.astype(np.float32), legs=G["legs"],
                    P=np.concatenate([lowP[sm], hardP[km]]), F=np.concatenate([sf, kf + len(sm)]), UV=np.concatenate([suv, kuv]).astype(np.float32), slot=np.r_[np.zeros(len(sf), np.int32), np.ones(len(kf), np.int32)],
                    I=np.concatenate([I0[sm], I1[km]]), W=np.concatenate([V0[sm], V1[km]]), **{k: G[k] for k in G.files if k.endswith("_at")})
print(len(NAME), "bones,", len(sf), "+", len(kf), "triangles", flush=True)
if A.no_bake:
    sys.exit()

# ---- the pictures ----
SC.render.engine = "CYCLES"
SC.cycles.use_denoising = False


def flat(name, p, f, uv):
    me = bpy.data.meshes.new(name)
    me.from_pydata(p.tolist(), [], f.tolist())
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    me.uv_layers.new(name="UV").data.foreach_set("uv", uv[f.ravel()].astype(np.float32).ravel())
    o = bpy.data.objects.new(name, me)
    SC.collection.objects.link(o)
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    me.materials.append(m)
    node = m.node_tree.nodes.new("ShaderNodeTexImage")
    m.node_tree.nodes.active = node
    return o, node


INPUT = {"BaseColor": "Base Color", "Rough": "Roughness", "Metal": "Metallic", "Glow": "Emission Color"}


def bake(srcs, low, node, tag, size, far):
    for s in bpy.data.objects:
        s.hide_render = s not in srcs and s is not low
        s.select_set(s in srcs or s is low)
    bpy.context.view_layer.objects.active = low
    glows = any(next(x for x in s.data.materials[0].node_tree.nodes if x.type == "BSDF_PRINCIPLED").inputs["Emission Strength"].is_linked for s in srcs)
    for what, kind in (("BaseColor", "EMIT"), ("Rough", "EMIT"), ("Metal", "EMIT"), ("Glow", "EMIT"), ("Normal", "NORMAL"), ("AO", "AO")):
        if what == "Metal" and "brass" not in [s.name for s in srcs] or what == "Glow" and not glows:
            continue
        side = size // 2 if what in ("AO", "Glow") else size
        im = bpy.data.images.new(f"{tag}_{what}", side, side, float_buffer=what == "Normal")
        im.colorspace_settings.name = "sRGB" if what in ("BaseColor", "Glow") else "Non-Color"
        node.image = im
        undo = []
        if kind == "EMIT":
            for m in {s.data.materials[0] for s in srcs}:
                t = m.node_tree
                p = next(x for x in t.nodes if x.type == "BSDF_PRINCIPLED")
                out = next(x for x in t.nodes if x.type == "OUTPUT_MATERIAL")
                e = t.nodes.new("ShaderNodeEmission")
                i = p.inputs[INPUT[what]]
                if i.is_linked:
                    t.links.new(i.links[0].from_socket, e.inputs[0])
                else:
                    v = i.default_value
                    e.inputs[0].default_value = tuple(v) if hasattr(v, "__len__") else (v, v, v, 1)
                if what == "Glow" and p.inputs["Emission Strength"].is_linked:    # full scale is look.GLOW
                    k = t.nodes.new("ShaderNodeMath")
                    k.operation = "DIVIDE"
                    k.inputs[1].default_value = look.GLOW
                    t.links.new(p.inputs["Emission Strength"].links[0].from_socket, k.inputs[0])
                    t.links.new(k.outputs[0], e.inputs[1])
                t.links.new(e.outputs[0], out.inputs[0])
                undo.append((t, p, out, e))
        SC.cycles.samples = 16 if what == "AO" else 2
        bpy.ops.object.bake(type=kind, use_selected_to_active=True, cage_extrusion=far, max_ray_distance=far * 2.2, margin=8, normal_space="TANGENT")
        for t, p, out, e in undo:
            t.links.new(p.outputs[0], out.inputs[0])
            t.nodes.remove(e)
        im.filepath_raw, im.file_format = f"{A.folder}/T_{A.who}_{tag}_{what}.png", "PNG"
        im.save()
        print("baked", tag, what, flush=True)


low, node = flat("Low_Skin", lowP[sm], sf, suv)
bake([high], low, node, "Skin", A.sheet, 0.008)
low.hide_render = True
kit, node = flat("Low_Hard", hardP[km], kf, kuv)
bake(hards, kit, node, "Hard", A.sheet // 2, 0.0006)
