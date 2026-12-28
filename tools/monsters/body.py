"""Makes the game's body out of a shape (docs/design/monster-making.md): a light mesh, one picture sheet for the skin and one for the
hard parts, its skeleton and skin weights.

  python3 tools/monsters/body.py <who> <folder with Shape.npz> [--sheet 4096] [--tris 60000] [--hard-sheet 2048] [--hard-tris 0] [--no-bake] [--coats bog,ash]

--coats: the same body in other colours too (look.py has them by name): T_<name>_<coat>_*, only what differs. --only-coats: the first pictures are there already. --go-on: leaves every picture that is there.
--slot skin|hard: only that one's sheets.

Writes Body.npz and T_<name>_*.png beside it. The skeleton comes with the shape (sculpt.py), so any new monster goes through here as it is.
One made of hard pieces (pieces.py) is stiff where they are: each point goes with the bone its piece hangs on. Without a skin, its most common piece stands in for one."""
import argparse
import os
import sys

import bpy
import numpy as np
import xatlas
from PIL import Image, ImageDraw
from scipy.sparse import coo_matrix, diags, identity
from scipy.sparse.linalg import splu
from scipy.spatial import cKDTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import look  # noqa: E402
import look_den  # noqa: E402
import look_undead  # noqa: E402
import made_of  # noqa: E402
import stuff  # noqa: E402

P = argparse.ArgumentParser()
P.add_argument("who"), P.add_argument("folder"), P.add_argument("--sheet", type=int, default=4096), P.add_argument("--tris", type=int, default=60000)
P.add_argument("--no-bake", action="store_true"), P.add_argument("--go-on", action="store_true"), P.add_argument("--only-coats", action="store_true"), P.add_argument("--coats", default=""), P.add_argument("--slot", default=""), P.add_argument("--hard-sheet", type=int, default=0), P.add_argument("--hard-tris", type=int, default=0)
A = P.parse_args()
G = np.load(A.folder + "/Shape.npz")
NAME = [str(n) for n in G["names"]]
HEAD, TAIL, SIZE, SOFT = G["head"].astype(float), G["tail"].astype(float), G["size"].astype(float), G["soft"].astype(float)
KINDS = [str(k) for k in G["kinds"]]
MARKS = ["M_" + str(m) for m in G["marks"]]
STIFF = A.who in made_of.SKIN and "B" in G.files or "P" not in G.files      # hard pieces, not flesh
G = {k: G[k] for k in G.files}
PIECE = look_undead.WHO.get(A.who) or ((lambda k, coat="": look_den.part(A.who, k, coat)) if A.who in look_den.WHO else look.hard)      # its hard parts, by kind and coat
MADE = lambda k: stuff.made(A.who, k) if A.who in stuff.WHO else made_of.HARD[k]() if A.who in made_of.WHO else PIECE(k)
LARGE = {"Hogshead": ("timber", "hoop")}
BONES = A.who in look_undead.WHO and "P" not in G              # bones stand in for the skin, and all of it says itself how it hangs and what is left of it for the game
if BONES:
    KINDS.remove("bone")
    G["P"], G["F"], MARKS = G["H_bone_P"], G["H_bone_F"], [k[len("H_bone_"):] for k in G if k.startswith("H_bone_M_")]
    G.update({k: G["H_bone_" + k] for k in MARKS})
    SKIN = lambda coat=None: PIECE("bone", *([coat] if coat else []))
elif "P" not in G:
    top = max(KINDS, key=lambda k: len(G[f"H_{k}_F"]))
    KINDS.remove(top)
    G["P"], G["F"], MARKS = G[f"H_{top}_P"], G[f"H_{top}_F"], [k[len(f"H_{top}_"):] for k in G if k.startswith(f"H_{top}_M_")]
    G.update({k: G[f"H_{top}_{k}"] for k in MARKS})
    G["PI"], G["PW"] = G[f"H_{top}_I"], G[f"H_{top}_W"]
    SKIN = lambda: MADE(top)
    # What is as large as its most common piece shares the great sheet with it: beams and hoops came out blurred and jagged among the pegs.
    OF_PIECE = [np.zeros(len(G["F"]), np.int32)]
    for k in LARGE.get(A.who, ()):
        KINDS.remove(k)
        n, f, g = len(G["P"]), G[f"H_{k}_F"], G["F"]
        wide = max(f.shape[1], g.shape[1])
        f, g = (np.pad(q, ((0, 0), (0, wide - q.shape[1])), constant_values=-1) for q in (f, g))
        G["F"] = np.concatenate([g, np.where(f >= 0, f + n, -1)])
        G["P"] = np.concatenate([G["P"], G[f"H_{k}_P"]])
        G["PI"], G["PW"] = np.concatenate([G["PI"], G[f"H_{k}_I"]]), np.concatenate([G["PW"], G[f"H_{k}_W"]])
        own = [m[len(f"H_{k}_"):] for m in G if m.startswith(f"H_{k}_M_")]
        for m in dict.fromkeys(MARKS + own):
            G[m] = np.concatenate([G[m] if m in MARKS else np.zeros(n, np.float32), G[f"H_{k}_{m}"] if m in own else np.zeros(len(G["P"]) - n, np.float32)])
        MARKS = list(dict.fromkeys(MARKS + own))
        OF_PIECE.append(np.full(len(f), len(OF_PIECE), np.int32))
else:
    SKIN = stuff.SKIN.get(A.who) or made_of.SKIN.get(A.who) or (lambda coat="": look_den.part(A.who, "skin", coat)) if A.who in look_den.WHO else made_of.SKIN.get(A.who) or look.SKIN[A.who]
bpy.ops.wm.read_factory_settings(use_empty=True)
SC = bpy.context.scene


def stood(p):
    """Its toes and fingers rest on the ground, not in it."""
    q = p.astype(float).copy()
    low = q[:, 2] < 0.012
    q[low, 2] = 0.012 * np.exp((q[low, 2] - 0.012) / 0.012)
    return q


def made(name, p, f, mat, marks=(), of=""):
    me = bpy.data.meshes.new(name)
    f = np.asarray(f)
    count = (f >= 0).sum(1)
    me.vertices.add(len(p)), me.loops.add(int(count.sum())), me.polygons.add(len(f))
    me.vertices.foreach_set("co", np.asarray(p, np.float32).ravel())
    me.loops.foreach_set("vertex_index", f[f >= 0].astype(np.int32))
    me.polygons.foreach_set("loop_start", np.r_[0, np.cumsum(count)[:-1]].astype(np.int32))
    me.update(calc_edges=True)
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    for k in marks:
        me.attributes.new(k, "FLOAT", "POINT").data.foreach_set("value", G[of + k].astype(np.float32))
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
high = made("high", HP, G["F"], SKIN(), MARKS)
for k in LARGE.get(A.who, ()):
    high.data.materials.append(MADE(k))
if A.who in LARGE:
    high.data.polygons.foreach_set("material_index", np.concatenate(OF_PIECE))
thin = [i for i in range(len(NAME)) if SIZE[i].min() < 0.024]
spots = np.concatenate([HEAD[thin] * (1 - t) + TAIL[thin] * t for t in np.linspace(0, 1, 5)])
keep = np.clip(1.2 - cKDTree(spots).query(HP)[0] / 0.05, 0, 1) * 0.6 + 0.15
for k in ("M_lids", "M_lips", "M_lip", "M_gum", "M_tongue", "M_fungus", "M_pane"):
    if k in G:
        keep = np.maximum(keep, 0.15 + 0.35 * np.clip(G[k], 0, 1))
less = high.vertex_groups.new(name="keep")
for lvl in range(1, 21):
    sel = np.nonzero(np.round(keep * 20) == lvl)[0]
    if len(sel):
        less.add(sel.tolist(), lvl / 20, "REPLACE")
mod = high.modifiers.new("less", "DECIMATE")
mod.ratio, mod.vertex_group, mod.vertex_group_factor, mod.use_collapse_triangulate = min(1.0, A.tris / (len(G["F"]) if G["F"].shape[1] == 3 else int((G["F"] >= 0).sum()) - 2 * len(G["F"]))), "keep", 2.0, True
lowP, lowF = (stood(G["H_bone_LP"]).astype(np.float32), G["H_bone_LF"]) if BONES else arrays(high)
high.modifiers.remove(mod)
print("skin", len(G["F"]), "->", len(lowF), "triangles")
GROWS = ("moss", "weed", "shell", "mussel", "cord", "float")   # sits on the skin and goes with the very spot it sits on
hards = [made(k, stood(G[f"H_{k}_P"]), G[f"H_{k}_F"], MADE(k), [m[len(f"H_{k}_"):] for m in G if m.startswith(f"H_{k}_M_")], f"H_{k}_") for k in KINDS]
hp, hf, hb, hn, hw, n, parts = [], [], [], [], [], 0, 0
for k, o in zip(KINDS, hards):
    p, f = arrays(o)
    b, own, hold = G[f"H_{k}_B"] * 0 - 1 if k in GROWS else G[f"H_{k}_B"], G[f"H_{k}_N"], np.zeros((len(p), len(NAME)), np.float32)
    if f"H_{k}_W" in G:                                    # it says itself how it hangs
        for q in range(4):
            np.add.at(hold, (np.arange(len(p)), G[f"H_{k}_I"][:, q].astype(int)), G[f"H_{k}_W"][:, q])
    if k == "petal":                                        # each is a sheet of 4 rows of 3: thinned like the rest they shrink to specks, so they keep foot, sides and tip
        q = (np.arange(0, len(p), 12)[:, None] + (1, 6, 8, 10)).ravel()
        p, b, own, hold = p[q], b[q], own[q], hold[q]
        f = (np.arange(0, len(p), 4)[:, None, None] + ((0, 2, 1), (1, 2, 3))).reshape(-1, 3)
    most = int(G[f"H_{k}_TRIS"]) if f"H_{k}_TRIS" in G else 0   # how many triangles its shape asks for
    if k != "petal" and (most and len(f) > most or not most and A.hard_tris and len(f) > 3000):       # small things there are thousands of
        all_ = sum(int((G[f"H_{i}_F"] >= 0).sum()) - 2 * len(G[f"H_{i}_F"]) for i in KINDS if i != "petal")
        fewer = o.modifiers.new("less", "DECIMATE")
        fewer.ratio, fewer.use_collapse_triangulate = most / len(f) if most else min(1.0, max(A.hard_tris / all_, 7000 / len(f))), True        # (a coin or a helmet keeps its shape beside a whole skeleton)
        q, f = arrays(o)
        o.modifiers.remove(fewer)
        near = cKDTree(p).query(q)[1]
        p, b, own, hold = q, b[near], own[near], hold[near]
    if f"H_{k}_LP" in G:                                    # it brings its own light version
        q, f = stood(G[f"H_{k}_LP"]).astype(np.float32), G[f"H_{k}_LF"]
        near = cKDTree(p).query(q)[1]
        p, b, own, hold = q, b[near], own[near], hold[near]
        if f"H_{k}_LI" in G:
            own, hold = G[f"H_{k}_LN"], np.zeros((len(p), len(NAME)), np.float32)
            for q in range(4):
                np.add.at(hold, (np.arange(len(p)), G[f"H_{k}_LI"][:, q].astype(int)), G[f"H_{k}_LW"][:, q])
    hp.append(p), hf.append(f + n), hb.append(b), hn.append(own + parts), hw.append(hold)
    n += len(p)
    parts += int(G[f"H_{k}_N"].max()) + 1
if not hp:                                                 # nothing but its first piece: a grain in the middle of it, so there are always two sheets
    hp, hf, hb, hn, hw = [HEAD[0] + 0.002 * np.array([(0, 0, 0), (1, 0, 0), (0, 1, 0), (0, 0, 1)])], [np.array([(0, 2, 1), (0, 1, 3), (1, 2, 3), (0, 3, 2)])], [np.zeros(4, int)], [np.zeros(4, int)], [np.zeros((4, len(NAME)), np.float32)]
hardP, hardF, hardB, hardN, hardW = (np.concatenate(q) for q in (hp, hf, hb, hn, hw))
HARD_SHEET = A.hard_sheet or A.sheet // 2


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
hair = KINDS.index("hair") if "hair" in KINDS and "H_hair_SA" in G else -1
# Hair: every one of them on the same strip down the side of the sheet (across: which hair, down: root to tip), and each held by the skin at its root.
HAIR, hair_root = [], []
n = 0
for k, p in zip(KINDS, hp):
    if k in ("bristle",):
        HAIR.append(np.arange(n, n + len(p)))
        hair_root.append(n + np.arange(len(p)) // 4 * 4)
    n += len(p)
if HAIR:
    HAIR, hair_root = np.concatenate(HAIR), np.concatenate(hair_root)
    of_hair = np.isin(hardF[:, 0], HAIR)
    a, b, c = unwrap(hardP, hardF[~of_hair], HARD_SHEET, 3)
    t, one = (np.concatenate([G[f"H_{k}_M_{m}"] for k in KINDS if k == "bristle"]) for m in ("t", "one"))
    order = np.full(len(hardP), -1)
    order[HAIR] = np.arange(len(HAIR)) + len(a)
    side = (np.arange(len(HAIR)) % 4 - 1) * 0.0004
    km, kf = np.r_[a, HAIR], np.concatenate([b, order[hardF[of_hair]].astype(np.int32)])
    kuv = np.concatenate([c * 0.955, np.stack([0.962 + 0.034 * one + side * (t < 0.5), 0.02 + 0.96 * t], 1)])
elif hair < 0:
    km, kf, kuv = unwrap(hardP, hardF, HARD_SHEET, 3)
else:                                                      # thousands of strands of a few makes: they share the paint of a few dozen
    a = sum(len(q) for q in hp[:hair])
    z = a + len(hp[hair])
    start = a + np.nonzero(np.r_[True, np.diff(hardN[a:z]) != 0])[0]
    count = np.diff(np.r_[start, z])
    first = {int(c): start[count == c][:24] for c in np.unique(count)}
    shown = np.ones(len(hardP), bool)
    shown[a:z] = False
    for c, s in first.items():
        shown[(s[:, None] + np.arange(c)).ravel()] = True
    km0, kf0, kuv0 = unwrap(hardP, hardF[shown[hardF[:, 0]]], HARD_SHEET, 3)
    of, m, f, uv, n = np.full(len(hardP), -1), [km0], [kf0], [kuv0], len(km0)
    for c, s in first.items():
        for q, b in enumerate(s):
            of[b:b + c] = b
            mine = np.nonzero(of[km0] == b)[0]
            back = np.full(len(km0), -1)
            back[mine] = np.arange(len(mine))
            tri = back[kf0[np.isin(kf0[:, 0], mine)]]
            for t in start[count == c][24:][q::len(s)]:
                m.append(km0[mine] - b + t), f.append(tri + n), uv.append(kuv0[mine])
                n += len(mine)
    km, kf, kuv = np.concatenate(m), np.concatenate(f), np.concatenate(uv)
if hair < 0:
    km0, kf0, kuv0 = km, kf, kuv


# ---- weights: nearest bone, then let run over the skin as far as the joint there is soft ----
def off(p, i):
    """How far p is outside the flesh of bone i, in metres."""
    ab = TAIL[i] - HEAD[i]
    t = np.clip((p - HEAD[i]) @ ab / max(ab @ ab, 1e-9), 0, 1)
    return np.linalg.norm(p - HEAD[i] - t[:, None] * ab, axis=1) - (SIZE[i, 0] + (SIZE[i, 1] - SIZE[i, 0]) * t)


WORN = ("Cloth", "Hang", "Mane", "Hair")                     # bones for what is worn or grows on it: they hold no skin


def weigh(p, f):
    d = np.stack([off(p, i) for i in range(len(NAME))], 1)
    d[:, [n.startswith(WORN) for n in NAME]] = 99.0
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


if BONES:
    W = np.zeros((len(lowP), len(NAME)))
    for q in range(4):
        np.add.at(W, (np.arange(len(lowP)), G["H_bone_LI"][:, q].astype(int)), G["H_bone_LW"][:, q])
elif STIFF:
    near = cKDTree(HP).query(lowP)[1]
    W = np.zeros((len(lowP), len(NAME)))
    if "PW" in G:
        for q in range(4):
            np.add.at(W, (np.arange(len(lowP)), G["PI"][near, q].astype(int)), G["PW"][near, q])
    else:
        # A triangle goes with one block, so no point is shared by two.
        W[np.arange(len(lowP)), G["B"][near]] = 1
else:
    W = weigh(lowP.astype(float), lowF)
holds = [k for k in G if k.startswith("HOLD_")]              # what a bone has by where it lies, not by its own girth: a lid, a jaw (its shape says how much)
if holds:
    near = cKDTree(HP).query(lowP)[1]
    much = np.stack([G[k][near] for k in holds], 1).astype(float)
    much /= np.maximum(much.sum(1, keepdims=True), 1)
    W = W / np.maximum(W.sum(1, keepdims=True), 1e-9) * (1 - much.sum(1, keepdims=True))
    for q, k in enumerate(holds):
        W[:, NAME.index(k[5:])] += much[:, q]
KW = np.zeros((len(hardP), len(NAME)))
TEETH = range(*((lambda a: (a, a + len(hp[KINDS.index("fang")])))(sum(len(q) for q in hp[:KINDS.index("fang")])) if "fang" in KINDS else (0, 0)))
tree = cKDTree(lowP)
PARENT = G["parents"]
if len(HAIR):
    KW[HAIR] = W[tree.query(hardP[hair_root])[1]]
for q in () if BONES else np.unique(np.delete(hardN, HAIR) if len(HAIR) else hardN):                                 # one piece, one hold, so nothing hard bends: that of the skin it sits in, or a nail comes off its finger. An eye turns by itself
    at = np.nonzero(hardN == q)[0]
    b = int(hardB[at[0]])
    if hardW[at[0]].any():
        KW[at] = hardW[at]
        continue
    far, i = tree.query(hardP[at])
    if A.who.startswith("Mimic") and "_F" not in NAME[b]:      # boards, iron, teeth: each on its own bone, whatever flesh is near
        KW[at, b] = 1
        continue
    bed = W[i[far.argmin()]]
    on = int(bed.argmax())
    if b >= 0 and on == b and at[0] in TEETH:              # a tooth sits in bone, not in lip
        KW[at, b] = 1
    elif b < 0 or not STIFF and not NAME[b].startswith("Bell") and not NAME[b].endswith("Eye") and (on == b or PARENT[on] == b or PARENT[b] == on):
        KW[at] = bed
    else:
        KW[at, b] = 1
if BONES:
    KW = hardW.astype(float)
for k in [k for k in KINDS if f"H_{k}_SA" in G]:              # hair: its roots go with the skin, its ends (as much as SA) with a bone that swings
    at = np.arange(len(KW))[sum(len(q) for q in hp[:KINDS.index(k)]):][:len(hp[KINDS.index(k)])]
    assert len(at) == len(G[f"H_{k}_SA"]), "hair that swings can't be thinned"
    KW[at] *= 1 - G[f"H_{k}_SA"][:, None]
    KW[at, G[f"H_{k}_SB"].astype(int)] += G[f"H_{k}_SA"]
I0, V0 = four(W)
I1, V1 = four(KW)
np.savez_compressed(A.folder + "/Body.npz", names=NAME, parents=G["parents"], head=HEAD.astype(np.float32), tail=TAIL.astype(np.float32), size=SIZE.astype(np.float32), legs=G["legs"],
                    P=np.concatenate([lowP[sm], hardP[km]]), F=np.concatenate([sf, kf + len(sm)]), UV=np.concatenate([suv, kuv]).astype(np.float32), slot=np.r_[np.zeros(len(sf), np.int32), np.ones(len(kf), np.int32)],
                    I=np.concatenate([I0[sm], I1[km]]), W=np.concatenate([V0[sm], V1[km]]), **{k: G[k] for k in G if k.endswith("_at") or k.startswith("eye")})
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


def metal(o):
    all_ = [next(x for x in m.node_tree.nodes if x.type == "BSDF_PRINCIPLED").inputs["Metallic"] for m in o.data.materials]
    return any(i.is_linked or i.default_value > 0 for i in all_)


def pixels(im):
    a = np.empty(len(im.pixels), np.float32)
    im.pixels.foreach_get(a)
    return a.reshape(im.size[1], im.size[0], 4)


def covered(low, side):
    """The pixels that a body's faces use."""
    uv = np.empty(len(low.data.loops) * 2, np.float32)
    low.data.uv_layers[0].data.foreach_get("uv", uv)
    pic = Image.new("1", (side, side))
    draw = ImageDraw.Draw(pic)
    for t in (uv.reshape(-1, 6) * side - 0.5).tolist():
        draw.polygon(t, fill=1)
    return np.array(pic)


def bake(srcs, low, node, tag, size, far, only=(), more=()):
    """`more`: other (sources, light mesh, its node, reach) on the same sheet: cloth and bones thinned a lot lie further from what they are painted from."""
    missed = None
    turns = [(srcs, low, node, far), *more]
    srcs = [s for q in turns for s in q[0]]
    glows = any(next(x for x in m.node_tree.nodes if x.type == "BSDF_PRINCIPLED").inputs["Emission Strength"].is_linked for s in srcs for m in s.data.materials)
    for what, kind in (("BaseColor", "EMIT"), ("Rough", "EMIT"), ("Metal", "EMIT"), ("Glow", "EMIT"), ("Normal", "NORMAL"), ("AO", "AO")):
        if what == "Metal" and not any(metal(s) for s in srcs) or what == "Glow" and not glows:
            continue
        if only and what not in only:
            continue
        path = f"{A.folder}/T_{A.who}_{tag}_{what}.png"
        if A.go_on and os.path.exists(path):
            continue
        quick = A.who in stuff.WHO                              # twenty-seven of them: one look a texel, and the soft shade a quarter the size
        side = size // (4 if quick and what == "AO" and size > 2048 else 2) if what in ("AO", "Glow") else size
        im = bpy.data.images.new(f"{tag}_{what}", side, side, float_buffer=what == "Normal")
        im.colorspace_settings.name = "sRGB" if what in ("BaseColor", "Glow") else "Non-Color"
        for q in turns:
            q[2].image = im
        undo = []
        if kind == "EMIT":
            for m in {m for s in srcs for m in s.data.materials}:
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
                elif what == "Glow":                                              # what has no light of its own is black, whatever colour it would have
                    e.inputs[1].default_value = p.inputs["Emission Strength"].default_value / look.GLOW
                t.links.new(e.outputs[0], out.inputs[0])
                undo.append((t, p, out, e))
        SC.cycles.samples = 16 if what == "AO" else 1 if quick else 2

        def run(times=1.0):
            for k, (from_, onto, _, reach) in enumerate(turns):
                for s in bpy.data.objects:
                    s.hide_render = s not in from_ and s is not onto
                    s.select_set(s in from_ or s is onto)
                bpy.context.view_layer.objects.active = onto
                bpy.ops.object.bake(type=kind, use_selected_to_active=True, cage_extrusion=reach * times, max_ray_distance=reach * times * 2.2, margin=8 if len(turns) == 1 else 3, normal_space="TANGENT", use_clear=k == 0)
        run()
        if quick:                                                # theirs are thinned out, so they lie farther off
            near = pixels(im)
            if what == "BaseColor":                                 # where a thinned-out face lies too far from what it stands for, that patch is looked up again from farther off
                missed = (near[..., :3].max(2) <= 0) & np.any([covered(q[1], side) for q in turns], 0)
                missed = missed if missed.sum() > 200 else None
            if missed is not None:
                run(6.0)
                again, here = pixels(im), missed
                if side != len(missed):
                    by = len(missed) // side
                    here = missed[:side * by, :side * by].reshape(side, by, side, by).any((1, 3))
                near[here] = again[here]
                im.pixels.foreach_set(near.ravel())
                im.update()
        for t, p, out, e in undo:
            t.links.new(p.outputs[0], out.inputs[0])
            t.nodes.remove(e)
        if what == "AO" and tag.endswith("Hard") and {"leaf", "petal"} & {s.name for s in srcs}:   # leaves and petals let light through: a crown isn't black inside
            a = pixels(im)
            a[..., :3] = 0.5 + 0.5 * a[..., :3]
            im.pixels.foreach_set(a.ravel())
            im.update()
        im.filepath_raw, im.file_format = path, "PNG"
        im.save()
        print("baked", tag, what, flush=True)


skin, skin_node = flat("Low_Skin", lowP[sm], sf, suv)
FAR = {"hide": 0.010, "rope": 0.006, "bone": 0.005, "cloth": 0.010, "cloth2": 0.010, "shroud": 0.010, "void": 0.003, "metal": 0.006, "leather": 0.008, "gold": 0.0025, "steel": 0.004, "iron": 0.0025, "wood": 0.004, "tooth": 0.002}
NEAR = 0.0025 if A.who in stuff.WHO else 0.0006                # theirs are thinned out, so they lie farther off
kind_of = np.concatenate([np.full(len(q), i) for i, q in enumerate(hp)])[km0]
kits = []
for reach in sorted({FAR.get(k, NEAR) for k in KINDS}):
    mine = [i for i, k in enumerate(KINDS) if FAR.get(k, NEAR) == reach]
    f = kf0[np.isin(kind_of[kf0[:, 0]], mine)]
    kits.append(([hards[i] for i in mine], *flat(f"Low_Hard{len(kits)}", hardP[km0], f, kuv0), reach))


def paint(coat, only=()):
    if coat:
        high.data.materials[0] = SKIN(coat)
        for k, o in zip(KINDS, hards):
            o.data.materials[0] = PIECE(k, coat)
    tag = coat + "_" if coat else ""
    if A.slot != "hard":
        bake([high], skin, skin_node, tag + "Skin", A.sheet, 0.004 if BONES else 0.008, only)
    if A.slot != "skin":
        bake(*kits[0][:3], tag + "Hard", HARD_SHEET, kits[0][3], only, kits[1:])


if not A.only_coats:
    paint("")
for other in A.coats.split(",") if A.coats else ():
    paint(other, ("BaseColor", "Glow") if A.who in ("Lich", "Wraith", "Skeleton", "DeadGuard", "DeadKnight") else ("BaseColor",))   # (their light is of another colour too)
