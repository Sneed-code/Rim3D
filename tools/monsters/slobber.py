"""Gives a finished monster a mouth that lives (docs/design/monster-making.md "A wet mouth"): takes out any spit that was modelled, puts four small
bones in its lips so they can curl, sees to it that the tongue goes with its own bones, and finds the places its drool comes from: the tips of its teeth, the pairs of teeth that a thread can hang
between, and the edge of its lower lip. The drool itself is worked out while it moves (ColonySim/Drool.h), never modelled.

  python3 tools/monsters/slobber.py <who> <folder with Shape.npz> <folder with Body.npz>     changes Body.npz, writes Drool.json beside it"""
import json
import os
import sys

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

WHO, SHAPE, FOLDER = sys.argv[1:4]
S = np.load(os.path.join(SHAPE, "Shape.npz"))
B = dict(np.load(os.path.join(FOLDER, "Body.npz")))
NAMES = [str(n) for n in B["names"]]
OVER = "Head" if "Head" in NAMES else "Body"             # what its upper teeth are fixed in; one with a face of its own (cheeks, brows, nose) gets no lip bones


def pieces(P, F):
    """The loose pieces of a mesh, a number for each point."""
    _, same = np.unique(np.round(P, 5), axis=0, return_inverse=True)
    G = same.ravel()[F]
    a, b = np.r_[G[:, 0], G[:, 1]], np.r_[G[:, 1], G[:, 2]]
    n = same.max() + 1
    return connected_components(coo_matrix((np.ones(len(a)), (a, b)), shape=(n, n)), False)[1][same.ravel()]


def no_spit():
    if "H_spit_P" not in S.files:
        return
    lab = pieces(B["P"], B["F"])
    d = cKDTree(S["H_spit_P"]).query(B["P"])[0]
    many = np.bincount(lab)
    keep = (np.bincount(lab, d) / many > 0.004)[lab[B["F"][:, 0]]]
    print("modelled spit taken out:", int((~keep).sum()), "triangles")
    used = np.unique(B["F"][keep])
    to = np.full(len(B["P"]), -1)
    to[used] = np.arange(len(used))
    B["F"], B["slot"] = to[B["F"][keep]].astype(np.int32), B["slot"][keep]
    for k in ("P", "UV", "I", "W"):
        B[k] = B[k][used]


def short_teeth():
    """The upper teeth right over the tongue are worn down to stumps, or it could never lift."""
    P = B["P"]
    lab, tongue_ = pieces(P, B["F"]), P[np.isin(B["I"][:, 0], [i for i, n in enumerate(NAMES) if n.startswith("Tongue")])]
    if not len(tongue_):
        return
    lo, hi = tongue_.min(0), tongue_.max(0)
    jaw, count = NAMES.index("Jaw"), 0
    for c in np.unique(lab[np.unique(B["F"][B["slot"] == 1])]):
        v = np.nonzero(lab == c)[0]
        q = P[v]
        tip = q[q[:, 2].argmin()]
        if len(v) < 12 or np.ptp(q[:, 2]) > 0.25 or B["I"][v[0], B["W"][v[0]].argmax()] == jaw:
            continue
        if lo[0] - 0.03 < tip[0] < hi[0] + 0.03 and lo[1] + 0.02 < tip[1] < hi[1] and lo[2] < tip[2] < hi[2] + 0.09:
            root = q[q[:, 2] > q[:, 2].max() - 0.15 * np.ptp(q[:, 2])].mean(0)
            P[v] = root + (q - root) * (0.85, 0.85, 0.52)
            count += 1
    print("teeth over the tongue made shorter:", count)


def teeth():
    """Every tooth: its tip, whether it is an upper one, how long it is."""
    P, F = S["H_fang_P"], S["H_fang_F"]
    lab = np.arange(len(P))
    a = np.concatenate([F[:, k] for k in range(9)])
    b = np.concatenate([F[:, k + 1] for k in range(9)])
    ok = (a >= 0) & (b >= 0)
    lab = connected_components(coo_matrix((np.ones(ok.sum()), (a[ok], b[ok])), shape=(len(P),) * 2), False)[1]
    jaw, out = NAMES.index("Jaw"), []
    for c in range(lab.max() + 1):
        q = P[lab == c]
        if len(q) < 8:
            continue
        up = int(np.median(S["H_fang_B"][lab == c])) != 10 and S["H_fang_B"][lab == c].max() < 0
        tip = q[q[:, 2].argmin() if up else q[:, 2].argmax()]
        out.append((tip.astype(float), up, float(np.ptp(q[:, 2]))))
    assert jaw >= 0
    return out


def below(p, solid):
    """How far straight down from p the body itself is, metres."""
    a, b, c = (B["P"][solid[:, k]].astype(float) - p for k in range(3))

    def side(u, v):
        return u[:, 0] * v[:, 1] - u[:, 1] * v[:, 0]
    w = np.stack([side(b, c), side(c, a), side(a, b)], 1)
    hit = (w > 0).all(1) | (w < 0).all(1)
    z = (w * np.stack([a[:, 2], b[:, 2], c[:, 2]], 1)).sum(1)[hit] / w[hit].sum(1)
    z = -z[z < -0.004]
    return float(z.min()) if len(z) else 9.0


def edge_at(lower, x):
    """The rim of the lower lip there: as high and as far out as it gets."""
    q = lower[np.abs(lower[:, 0] - x) < 0.025]
    return q[(0.8 * q[:, 2] - q[:, 1]).argmax()].astype(float)


def lips():
    """Four bones, each with the soft skin round it: the middle of either lip and the corners."""
    P, skin = B["P"].astype(float), np.zeros(len(B["P"]), bool)
    skin[np.unique(B["F"][B["slot"] == 0])] = True
    up = S["P"][S["M_lips"] > 0.35].astype(float)
    jaw_ = NAMES.index("Jaw")
    own = B["W"] * (B["I"] == jaw_)
    jawed = own.sum(1)
    lower = P[skin & (jawed > 0.75) & (P[:, 2] < up[:, 2].min() - 0.02)]
    if OVER == "Head":
        return lower
    at = {"LipU": up[(np.abs(up[:, 0]) < 0.05)].mean(0), "LipD": edge_at(lower, 0.0),
          "LipL": up[up[:, 0] > np.percentile(up[:, 0], 96)].mean(0), "LipR": up[up[:, 0] < np.percentile(up[:, 0], 4)].mean(0)}
    for name, c in at.items():
        n, parent = len(B["names"]), jaw_ if name == "LipD" else 0
        reach = np.array((0.19, 0.16, 0.085) if name in ("LipU", "LipD") else (0.10, 0.13, 0.12))
        d = np.linalg.norm((P - c) / reach, axis=1)
        much = 0.92 * np.clip(1 - d * d, 0, 1) ** 2 * skin
        if name in ("LipU", "LipD"):
            much = much * (jawed if name == "LipD" else 1 - jawed)          # neither pulls at the other lip
        go = much > 0.01
        I, W = np.c_[B["I"], np.full(len(P), n)], np.c_[B["W"] * (1 - much)[:, None], much]
        order = np.argsort(-W, 1)[:, :4]
        I4, W4 = np.take_along_axis(I, order, 1), np.take_along_axis(W, order, 1)
        W4 /= W4.sum(1, keepdims=True)
        B["I"] = np.where(go[:, None], I4, B["I"]).astype(np.int32)
        B["W"] = np.where(go[:, None], W4, B["W"]).astype(np.float32)
        B["names"] = np.append(B["names"], name)
        B["parents"] = np.append(B["parents"], parent)
        B["head"] = np.vstack([B["head"], c]).astype(np.float32)
        B["tail"] = np.vstack([B["tail"], c + (0, -0.03, 0)]).astype(np.float32)
        B["size"] = np.vstack([B["size"], (0.02, 0.02)]).astype(np.float32)
        print(name, np.round(c, 3), int(go.sum()), "points")
    return lower


def tongue():
    """The tongue goes with its own bones: a sheet thinner than its bones are thick had been bound to the jaw round it, so it lay there like wood."""
    chain = [i for i, n in enumerate(NAMES) if n.startswith("Tongue")]
    if not chain:
        return
    P = B["P"].astype(float)
    m = S["M_tongue"][cKDTree(S["P"]).query(P)[1]]
    line = np.vstack([B["head"][chain], B["tail"][chain[-1]]]).astype(float)
    s = np.zeros(len(P))                                    # how far along it, in bones
    best = np.full(len(P), 9.0)
    for k in range(len(chain)):
        a, way = line[k], line[k + 1] - line[k]
        t = (P - a) @ way / (way @ way)
        d = np.linalg.norm(P - a - np.clip(t, 0, 1)[:, None] * way, axis=1)
        s, best = np.where(d < best, k + np.clip(t, 0 if k else -0.5, 1), s), np.minimum(best, d)

    def step(x, a, b):
        x = np.clip((x - a) / (b - a), 0, 1)
        return x * x * (3 - 2 * x)
    much = step(m, 0.24, 0.42) * step(s, -0.35, 0.35)
    much[np.unique(B["F"][B["slot"] == 1])] = 0
    share = np.stack([np.clip(1 - np.abs(s - 0.5 - k), 0, 1) for k in range(len(chain))], 1)
    share[s < 0.5, 0], share[s > len(chain) - 0.5, -1] = 1, 1
    share /= share.sum(1, keepdims=True)
    go = much > 0.02
    old = np.where(np.isin(B["I"], chain), 0, B["W"])       # what it had of the tongue goes, the rest makes room
    old = old / np.maximum(old.sum(1, keepdims=True), 1e-6)
    I, W = np.c_[B["I"], np.tile(chain, (len(P), 1))], np.c_[old * (1 - much)[:, None], share * much[:, None]]
    order = np.argsort(-W, 1)[:, :4]
    W4 = np.take_along_axis(W, order, 1)
    B["I"] = np.where(go[:, None], np.take_along_axis(I, order, 1), B["I"]).astype(np.int32)
    B["W"] = np.where(go[:, None], W4 / W4.sum(1, keepdims=True), B["W"]).astype(np.float32)
    print("tongue", int(go.sum()), "points")


def ours(p):
    return [round(float(q), 4) for q in (-p[1], p[0], p[2])]


def places(lower):
    """Where it hangs: [bone, from that bone's joint (ahead, to its left, up; metres at size 1), how much wetter than another, how far down it is free]."""
    skin, found = B["F"], []
    head = {str(n): h.astype(float) for n, h in zip(B["names"], B["head"])}
    bite = teeth()
    ups = sorted([t for t in bite if t[1]], key=lambda t: -t[2])
    downs = [t for t in bite if not t[1]]
    out, threads = [], []

    def put(bone, p, wet, free, way):
        out.append({"bone": bone, "at": ours(p - head[bone]), "wet": round(wet, 2), "free": round(free, 3), "out": ours(way)})
        found.append(p)
        return len(out) - 1
    for tip, _, long in ups:
        if long < 0.05 or any(np.linalg.norm(tip - q) < 0.045 for q in found):
            continue
        way = tip * (1, 1, 0) - (0, 0.05, 0)
        i = put(OVER, tip, min(1.0, long / 0.09), below(tip, skin), way / np.linalg.norm(way))
        near = sorted(downs, key=lambda t: np.linalg.norm(t[0] - tip))[:1]
        for t in near:
            if np.linalg.norm(t[0] - tip) < 0.16:
                threads.append((i, t[0], t[2]))
        if len(out) >= 12:
            break
    twice = {}
    for i, tip, long in threads:
        if tuple(tip) in twice:
            out[i]["with"] = twice[tuple(tip)]
            continue
        way = tip * (1, 1, 0) - (0, 0.05, 0)
        out[i]["with"] = twice[tuple(tip)] = put("Jaw", tip, 0.0, 0.0, way / np.linalg.norm(way))
    for x in (-0.21, -0.11, 0.01, 0.13, 0.22):
        p = edge_at(lower, x)                                              # it runs down from the rim and lets go where the chin stands out furthest
        chin = lower[(np.abs(lower[:, 0] - x) < 0.025) & (lower[:, 2] < p[2] + 0.01) & (lower[:, 2] > p[2] - 0.16)]
        p = chin[(chin @ (p * (1, 1, 0) / np.linalg.norm(p[:2]))).argmax()].astype(float)
        way = p * (1, 1, 0) - (0, 0.05, 0)
        way /= np.linalg.norm(way)
        free = below(p + way * 0.012, skin)
        print("lip", np.round(p, 3), "free", round(free, 3))
        put("Jaw", p, 1.0, free, way)
    return out


no_spit()
tongue()
short_teeth()
PLACES = places(lips())
json.dump({"places": PLACES}, open(os.path.join(FOLDER, "Drool.json"), "w"), indent=1)
print(len(PLACES), "places,", sum("with" in p for p in PLACES), "of them with a thread to the tooth below")
for p in PLACES:
    print(p)
np.savez(os.path.join(FOLDER, "Body.npz"), **B)
