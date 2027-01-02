"""Puts things made apart (Astra's, or anybody's) on a finished monster: `Gear_<bone>` objects of a GLB in the body's own rest space. A thing goes with the skin under it, all of it alike (iron
stays stiff); those named after `--soft` (nets, ropes, belts) give with the skin from place to place, and what hangs on them stays whole.

  python3 tools/monsters/wear_gear.py <folder with Body.npz, Moves.npz and T_<who>_*> <who> <gear.glb> <new folder> [--soft Chest,ShoulderR] [--hide bog]

`--hide`: which of the body's coats it has under it all.

The new folder is a monster's like the first, with a third material, Gear; `pack.py <who> <new folder> <out.glb> --as TrollWar` packs it under its own name. Says how deep gear goes into the
body, in rest and in every move."""
import glob
import io
import json
import os
import struct
import sys

import numpy as np
from PIL import Image
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

FOLDER, WHO, GEAR, OUT = sys.argv[1:5]
SOFT = sys.argv[sys.argv.index("--soft") + 1].split(",") if "--soft" in sys.argv else []
HIDE = sys.argv[sys.argv.index("--hide") + 1] if "--hide" in sys.argv else ""
os.makedirs(OUT, exist_ok=True)
raw = open(GEAR, "rb").read()
size = struct.unpack("<I", raw[12:16])[0]
J, blob = json.loads(raw[20:20 + size]), raw[28 + size:]


def get(i):
    a = J["accessors"][i]
    v = J["bufferViews"][a["bufferView"]]
    kind, n = {5126: "<f4", 5125: "<u4", 5123: "<u2", 5121: "u1"}[a["componentType"]], {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
    at, step = v.get("byteOffset", 0) + a.get("byteOffset", 0), v.get("byteStride", 0)
    if step and step != np.dtype(kind).itemsize * n:
        return np.ndarray((a["count"], n), kind, blob, at, (step, np.dtype(kind).itemsize)).copy()
    return np.frombuffer(blob, kind, a["count"] * n, at).reshape(-1, n)


def picture(texture):
    v = J["bufferViews"][J["images"][J["textures"][texture["index"]]["source"]]["bufferView"]]
    return Image.open(io.BytesIO(blob[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]]))


B = dict(np.load(FOLDER + "/Body.npz"))
names = [str(n) for n in B["names"]]
P, F, UV, I, W, at, used, THING = [B["P"]], [B["F"]], [B["UV"]], [B["I"]], [B["W"]], len(B["P"]), set(), []


SKIN = np.unique(B["F"][B["slot"] == 0])
FULL = np.zeros((len(SKIN), len(names)))
for k in range(4):
    np.add.at(FULL, (np.arange(len(SKIN)), B["I"][SKIN, k]), B["W"][SKIN, k])
TREE = cKDTree(B["P"][SKIN])


def ride(p, f, soft):
    """Which bones it goes with: those of the skin nearest to it."""
    near, k = TREE.query(p, k=60)
    full = FULL[k].mean(1)
    if soft:
        same = np.unique(np.round(p, 5), axis=0, return_inverse=True)[1].ravel()           # (a seam in the picture is no gap)
        n = same.max() + 1
        g = same[f]
        part = connected_components(coo_matrix((np.ones(2 * len(g)), (np.r_[g[:, 0], g[:, 1]], np.r_[g[:, 1], g[:, 2]])), (n, n)), directed=False)[1][same]
        for q in range(part.max() + 1):
            on = part == q
            if np.ptp(p[on], axis=0).max() < 0.25:
                full[on] = full[on].mean(0)
    else:
        w = np.exp(-(near[:, 0] - near[:, 0].min()) / 0.03)
        full[:] = (full * w[:, None]).sum(0) / w.sum()
    top = np.argsort(-full, axis=1)[:, :4]
    w = np.take_along_axis(full, top, 1)
    return top, w / w.sum(1, keepdims=True)


def walk(i, m):
    global at
    n = J["nodes"][i]
    q = np.eye(4)
    if "matrix" in n:
        q = np.array(n["matrix"], float).reshape(4, 4).T
    else:
        x, y, z, w = n.get("rotation", (0, 0, 0, 1))
        q[:3, :3] = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                              [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]) * np.array(n.get("scale", (1, 1, 1)), float)
        q[:3, 3] = n.get("translation", (0, 0, 0))
    m = m @ q
    if "mesh" in n and n["name"].startswith("Gear_"):
        bone = names.index(n["name"][5:].split(".")[0])
        for prim in J["meshes"][n["mesh"]]["primitives"]:
            p = get(prim["attributes"]["POSITION"]).astype(float) @ m[:3, :3].T + m[:3, 3]
            uv = get(prim["attributes"]["TEXCOORD_0"]).astype(float)
            P.append(np.c_[p[:, 0], -p[:, 2], p[:, 1]].astype(np.float32))                 # (the file has y up)
            F.append((get(prim["indices"]).reshape(-1, 3).astype(np.int64) + at).astype(np.int32))
            UV.append(np.c_[uv[:, 0], 1 - uv[:, 1]].astype(np.float32))
            i, w = ride(P[-1], F[-1] - at, names[bone] in SOFT)
            I.append(i.astype(B["I"].dtype))
            W.append(w.astype(B["W"].dtype))
            THING.extend([n["name"][5:]] * len(p))
            used.add(prim["material"])
            at += len(p)
        print(n["name"], sum(len(q) for q in F[1:]), "triangles so far", np.round(P[-1].min(0), 2), np.round(P[-1].max(0), 2))
    for c in n.get("children", []):
        walk(c, m)


for root in J["scenes"][J.get("scene", 0)]["nodes"]:
    walk(root, np.eye(4))
assert len(used) == 1, "one set of sheets for all of it"
mat = J["materials"][used.pop()]
stem = f"{OUT}/T_{WHO}_Gear_"


def weather(im):
    """Worn on a troll: dyes gone dull, weed gone olive, cork and rope grey-brown, shell and enamel yellowed, dirt in patches. Bare iron stays."""
    h, s, v = (np.asarray(c, np.float32) / 255 for c in im.convert("HSV").split())
    out = [h, s, v]
    for lo, hi, to, keep, ks, kv in ((0.0, 0.10, 0.075, 0.35, 0.62, 0.66), (0.10, 0.17, 0.115, 0.6, 0.75, 0.66), (0.20, 0.45, 0.17, 0.25, 0.62, 0.55), (0.50, 0.72, 0.58, 0.8, 0.6, 0.62)):
        w = np.clip((s - 0.28) / 0.12, 0, 1) * ((h >= lo) & (h < hi))
        out = [out[0] + w * (1 - keep) * (to - h), out[1] * (1 - w * (1 - ks)), out[2] * (1 - w * (1 - kv))]
    pale = np.clip((v - 0.55) / 0.2, 0, 1) * np.clip((0.3 - s) / 0.1, 0, 1) * (metal < 0.5)
    rgb = np.asarray(Image.merge("HSV", [Image.fromarray((np.clip(c, 0, 1) * 255).astype(np.uint8)) for c in out]).convert("RGB"), np.float32)
    rgb *= 1 - pale[..., None] * (1 - np.array([0.76, 0.71, 0.61], np.float32))
    R, dirt = np.random.default_rng(3), 0
    for cells, part in ((110, 0.3), (420, 0.35), (1300, 0.35)):
        dirt = dirt + part * np.asarray(Image.fromarray(R.random((cells, cells), np.float32)).resize(im.size, Image.BICUBIC))
    dirt = np.clip((dirt - 0.38) / 0.34, 0, 1)[..., None] * np.where(metal < 0.5, 0.6, 0.2)[..., None]
    return Image.fromarray(np.clip(rgb * (1 - dirt) + dirt * np.array([52, 43, 31], np.float32), 0, 255).astype(np.uint8))


metal = np.asarray(picture(mat["pbrMetallicRoughness"]["metallicRoughnessTexture"]).convert("RGB").getchannel("B"), np.float32) / 255
weather(picture(mat["pbrMetallicRoughness"]["baseColorTexture"]).convert("RGB")).save(stem + "BaseColor.png", compress_level=1)
picture(mat["normalTexture"]).convert("RGB").save(stem + "Normal.png", compress_level=1)
orm = picture(mat["pbrMetallicRoughness"]["metallicRoughnessTexture"]).convert("RGB")
for k, what in enumerate(("AO", "Rough", "Metal")):
    orm.getchannel(k).save(stem + what + ".png", compress_level=1)
B.update(slot=np.r_[B["slot"], np.full(sum(len(f) for f in F[1:]), 2, B["slot"].dtype)], P=np.concatenate(P), F=np.concatenate(F), UV=np.concatenate(UV), I=np.concatenate(I), W=np.concatenate(W))
np.savez_compressed(OUT + "/Body.npz", **B)
for file in [FOLDER + "/Moves.npz", *glob.glob(FOLDER + "/Drool.json"), *glob.glob(f"{FOLDER}/T_{WHO}_[SH]*_*.png")]:
    name = os.path.basename(file)
    own = f"{FOLDER}/{name.replace(f'T_{WHO}_', f'T_{WHO}_{HIDE}_')}"
    if os.path.lexists(f"{OUT}/{name}"):
        os.remove(f"{OUT}/{name}")
    os.symlink(os.path.abspath(own if HIDE and os.path.exists(own) else file), f"{OUT}/{name}")

# how deep it goes in: against the nearest skin and which way that looks
moves, skin = np.load(FOLDER + "/Moves.npz"), np.unique(B["F"][B["slot"] == 0])
mine = np.arange(len(P[0]), len(B["P"]))[::5]
tri = B["F"][B["slot"] == 0]


def deep(X):
    n = np.zeros_like(X)
    c = np.cross(X[tri[:, 1]] - X[tri[:, 0]], X[tri[:, 2]] - X[tri[:, 0]])
    for k in range(3):
        np.add.at(n, tri[:, k], c)
    d, k = cKDTree(X[skin]).query(X[mine], distance_upper_bound=0.25)
    ok = d < 0.2
    s = skin[k[ok]]
    v = -((X[mine][ok] - X[s]) * n[s]).sum(1) / np.maximum(np.linalg.norm(n[s], axis=1), 1e-9)
    j = int(v.argmax())
    return float(v[j]), THING[mine[ok][j] - len(P[0])], float((v > 0.03).sum() / len(mine))


rest = B["P"].astype(float)
print("rest: deepest %.0f mm at %s" % (deep(rest)[0] * 1000, deep(rest)[1]))
for clip in moves["names"]:
    G, Jt, worst = moves[f"{clip}_G"], moves[f"{clip}_J"], (0.0, "", 0.0, 0)
    for f in range(0, len(G), max(1, len(G) // 12)):
        X = sum(B["W"][:, k, None] * (np.einsum("nij,nj->ni", G[f][B["I"][:, k]], rest - B["head"][B["I"][:, k]]) + Jt[f][B["I"][:, k]]) for k in range(4))
        worst = max(worst, (*deep(X), f))
    print(f"{clip}: deepest {worst[0] * 1000:.0f} mm at {worst[1]} frame {worst[3]}, {worst[2]:.1%} of it over 30 mm in")
