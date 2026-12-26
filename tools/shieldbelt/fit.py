"""Checks the belt's rule (ColonySim/BeltWear.h, BeltFit.h) on test bodies: python3 fit.py <belt.so> <MH> <RIG> <out dir> [body ...]

For each body and pose: how deep anything of the body or its clothes goes into the strap or the units (mm), and the drawn
pieces for look.py (one .npz a body and pose). Fails above LIMIT. The game's WornBelt.cpp runs the same code.
"""
import ctypes
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bodies as Q  # noqa: E402

N, THICK = 72, 0.0052       # as in BeltWear.h
LIMIT = 6.0                 # mm: cloth a strap presses in
TRUNK = ("pelvis", "spine_01", "spine_02", "spine_03", "thigh_l", "thigh_r")
SIZES = ("light", "ordinary", "heavy")
HIGH = (0.036, 0.046, 0.056)
# The two fattest bodies fold belly over thighs and into themselves there, belt or no belt; no place at the waist is free then.
KNOWN = {(b, p): 65 for b in ("obese", "obesewoman") for p in ("bend", "sit", "lunge")} | {("obesewoman", "twist"): 8}
# as beltSpec() has them: model, width, height, depth
POD = ("ShieldBeltPod", 0.050, 0.062, 0.031); BIG = ("ShieldBeltGenHeavy", 0.118, 0.108, 0.057)
UNITS = ((("ShieldBeltGenLight", 0.098, 0.064, 0.036),), (("ShieldBeltGen", 0.146, 0.086, 0.045), POD, POD), (BIG, BIG, POD, POD))
CABLES = (0, 2, 3)


class Rule:
    """The game's own code (BeltWear.h): wear once, pose for every pose."""
    def __init__(self, so):
        d = self.d = ctypes.CDLL(so)
        V, D, I = ctypes.c_void_p, ctypes.c_double, ctypes.c_int
        d.belt_wear.restype = V; d.belt_wear.argtypes = [V, V, V, V, I, I, D]
        d.belt_facts.restype = D; d.belt_facts.argtypes = [V, V, V]
        d.belt_pose.argtypes = [V, V, I, V, V, V]; d.belt_free.argtypes = [V]


def fit(rule, b, size):
    """The belt on a body in its rest pose."""
    trunk = np.isin(b.bones, TRUNK); legs = np.isin(b.bones, ("thigh_l", "thigh_r"))
    P = np.concatenate([b.p[:Q.B.SKIN], b.g]); W = np.concatenate([b.w[:Q.B.SKIN], b.gw])
    keep = np.ones(len(P), bool); keep[b.cut[b.cut < Q.B.SKIN]] = False
    keep &= W[:, trunk].sum(1) > 0.6
    P, W = P[keep], W[keep]
    o = np.array([0, b.joint["pelvis"][1], b.joint["spine_02"][2]])
    L = np.ascontiguousarray(np.stack([-(P[:, 1] - o[1]), P[:, 0], P[:, 2] - o[2]], 1), float)  # x forward, y left, z up
    k = (b.joint["head"][2] - b.joint["pelvis"][2]) / 0.60        # the body's size, as gear is sized (docs/design/gear-size.md)
    top = np.argsort(-W, 1)[:, :4]; share = np.take_along_axis(W, top, 1); share = np.ascontiguousarray(share / share.sum(1, keepdims=True), np.float32)
    bone = np.ascontiguousarray(np.where(share > 0, top, -1), np.int32); th = np.ascontiguousarray(W[:, legs].sum(1), np.float32)
    A = lambda x: x.ctypes.data
    h = rule.d.belt_wear(A(L), A(bone), A(share), A(th), len(L), size, k)
    n = np.zeros(4, np.int32); used = np.zeros(len(b.bones), np.int32); length = rule.d.belt_facts(h, A(n), A(used))
    k = float(np.clip(k, 0.8, 1.2)); F = np.array([[0, 1, 0, o[0]], [-1, 0, 0, o[1]], [0, 0, 1, o[2]], [0, 0, 0, 1.0]])
    return dict(h=h, n=n, used=used[:n[0]], k=k, high=HIGH[size] * k, length=length, F=F)


def posed(rule, f, M, giving=1):
    """Where strap (at, out, up), units (at, out, left, up) and cables lie, in the body's space."""
    F = f["F"]; m = np.ascontiguousarray((np.linalg.inv(F) @ M[f["used"]] @ F)[:, :3].reshape(-1, 12), float)
    s, u, c = np.zeros((N, 3, 3)), np.zeros((f["n"][3], 4, 3)), np.zeros((3, 13, 3))
    rule.d.belt_pose(f["h"], m.ctypes.data, giving, s.ctypes.data, u.ctypes.data, c.ctypes.data)
    R = F[:3, :3]; at = lambda v: v @ R.T + F[:3, 3]; way = lambda v: v @ R.T
    units = [(UNITS[f["size"]][i][0], np.stack([at(q[0]), way(q[1]), way(q[2]), way(q[3])]), tuple(x * f["k"] for x in UNITS[f["size"]][i][1:])) for i, q in enumerate(u)]
    return at(s[:, 0]), way(s[:, 1]), way(s[:, 2]), units, at(c[:CABLES[f["size"]]])


def depth(b, M, f, spots, outs, ups, units):
    """Worst depth (mm) of body or cloth in the strap, and in a unit."""
    trunk = np.isin(b.bones, TRUNK)
    P = np.concatenate([Q.skin(b.p[:Q.B.SKIN], b.w[:Q.B.SKIN], M), Q.skin(b.g, b.gw, M)])
    keep = np.ones(len(P), bool); keep[b.cut[b.cut < Q.B.SKIN]] = False
    keep &= np.concatenate([b.w[:Q.B.SKIN], b.gw])[:, trunk].sum(1) > 0.6
    P = P[keep]
    thigh = np.concatenate([b.w[:Q.B.SKIN], b.gw])[keep][:, np.isin(b.bones, ("thigh_l", "thigh_r"))].sum(1) > 0.35
    i = np.argmin(((P[:, None] - spots[None]) ** 2).sum(2), 1)
    d = P - spots[i]; z = (d * ups[i]).sum(1); a = (d * outs[i]).sum(1)
    near = ~thigh & (np.abs(z) < f["high"] / 2) & (np.linalg.norm(d, axis=1) < 0.08)
    strap = max(0.0, (a[near] + THICK / 2).max(initial=-1)) * 1000
    worst = 0.0
    for _, q, (w, h, dd) in units:
        e = P - q[0]; x, y, zz = e @ q[1], e @ q[2], e @ q[3]
        inside = (np.abs(y) < w / 2) & (np.abs(zz) < h / 2) & (x > 0) & (x < dd)
        worst = max(worst, x[inside].max(initial=0) * 1000)
    return strap, worst


if __name__ == "__main__":
    so, MH, RIG, out = sys.argv[1:5]
    os.makedirs(out, exist_ok=True)
    rule, (h, rig) = Rule(so), Q.load(MH, RIG)
    bad = 0
    for name in sys.argv[5:] or Q.CAST:
        b = Q.Body(h, rig, name)
        for i, size in enumerate(SIZES):
            f = fit(rule, b, i); f["size"] = i
            line = []
            for pose, turns in Q.POSES.items():
                M = b.pose(turns)
                s, o, u, units, cables = posed(rule, f, M)
                st, un = depth(b, M, f, s, o, u, units)
                bad += max(st, un) > max(LIMIT, KNOWN.get((name, pose), 0))
                line.append(f"{pose} {st:.0f}/{un:.0f}")
                np.savez(os.path.join(out, f"{name}_{size}_{pose}.npz"), p=Q.skin(b.p, b.w, M), f=b.shown, allf=h.faces,
                         cut=b.cut, g=Q.skin(b.g, b.gw, M), gf=b.gf, gt=b.gt, guv=b.guv, gtex=b.gtex, spots=s, outs=o, ups=u, k=f["k"], high=f["high"], length=f["length"],
                         cables=cables, units=np.array([q for _, q, _ in units]), names=[n for n, _, _ in units])
            print(f"{name:11s} {size:8s} {f['n'][1]}+{f['n'][2]} points, {f['n'][0]} bones, strap {f['length'] * 100:.0f} cm, size {f['k']:.2f}, in strap/units mm: " + ", ".join(line), flush=True)
            rule.d.belt_free(f["h"])
    print("FAIL" if bad else "ok", bad)
    sys.exit(1 if bad else 0)
