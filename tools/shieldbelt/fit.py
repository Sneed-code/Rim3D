"""Checks the belt's rule (ColonySim/BeltFit.h) on test bodies: python3 fit.py <belt.so> <MH> <RIG> <out dir> [body ...]

For each body and pose: how deep anything of the body or its clothes goes into the strap or the units (mm), and the drawn
pieces for look.py (one .npz a body and pose). Fails above LIMIT. What it does with the fit is what WornBelt.cpp does.
"""
import ctypes
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bodies as Q  # noqa: E402

N = 72                      # spots round the strap
THICK, GAP = 0.0052, 0.002  # the strap's thickness, its distance from what it lies on
CELL, MOST = 0.018, 0.08    # the points it gives way to, one a cell; and how far at most
LIMIT = 6.0                 # mm: cloth a strap presses in
TRUNK = ("pelvis", "spine_01", "spine_02", "spine_03", "thigh_l", "thigh_r")
# size: strap height, then units (model, along the strap in metres from the front's middle, width, height, depth)
SIZES = {
    "light": (0.036, [("ShieldBeltGenLight", 0.0, 0.098, 0.064, 0.036)]),
    "ordinary": (0.046, [("ShieldBeltGen", 0.0, 0.146, 0.086, 0.045), ("ShieldBeltPod", 0.122, 0.050, 0.062, 0.031), ("ShieldBeltPod", -0.122, 0.050, 0.062, 0.031)]),
    "heavy": (0.056, [("ShieldBeltGenHeavy", 0.074, 0.118, 0.108, 0.057), ("ShieldBeltGenHeavy", -0.074, 0.118, 0.108, 0.057),
                      ("ShieldBeltPod", 0.163, 0.050, 0.062, 0.031), ("ShieldBeltPod", -0.163, 0.050, 0.062, 0.031)]),
}


def ptr(a):
    return a.ctypes.data_as(ctypes.POINTER(ctypes.c_double))


class Rule:
    def __init__(self, so):
        d = ctypes.CDLL(so)
        D, P, I = ctypes.c_double, ctypes.POINTER(ctypes.c_double), ctypes.c_int
        d.belt_strap.argtypes, d.belt_strap.restype = [P, I, D, D, I, P], D
        d.belt_box.argtypes = [P, I, P, I, D, D, D, D, D, D, P]
        IP = ctypes.POINTER(I)
        d.belt_give_box.argtypes, d.belt_give_box.restype = [P, I, P, D, D, D, D, D], D
        d.belt_lift_box.argtypes, d.belt_lift_box.restype = [P, I, P, D, D, D, D, D], D
        d.belt_give_strap.argtypes = [P, IP, I, P, I, D, D, D, P]
        d.belt_sample.argtypes, d.belt_sample.restype = [P, I, D, D, IP], I
        self.d = d

    def sample(self, p, half, cell=CELL):
        i = np.zeros(len(p), np.int32); p = np.ascontiguousarray(p, float)
        return i[:self.d.belt_sample(ptr(p), len(p), half, cell, i.ctypes.data_as(ctypes.POINTER(ctypes.c_int)))]

    def give(self, p, of, legs, f, spots, outs, ups, units):
        """The belt gives way to the body as it is posed."""
        p = np.ascontiguousarray(p, float); of = of.astype(np.int32); fr = np.ascontiguousarray(np.concatenate([spots - outs * THICK / 2, outs, ups], 1), float); g = np.zeros(N)
        self.d.belt_give_strap(ptr(p), of.ctypes.data_as(ctypes.POINTER(ctypes.c_int)), len(p), ptr(fr), N, f["high"], GAP, MOST, ptr(g))
        new = []
        legs = np.ascontiguousarray(legs, float); lift = 0.0
        for name, q, (w, h, d) in units:
            q = np.ascontiguousarray(q, float).copy()
            lift = max(lift, self.d.belt_lift_box(ptr(legs), len(legs), ptr(q), w, h, d, GAP, MOST * 1.5))
        up = ups.mean(0); spots = spots + up * lift; units = [(a, np.concatenate([q[:1] + up * lift, q[1:]]), c) for a, q, c in units]
        for name, q, (w, h, d) in units:
            q = np.ascontiguousarray(q, float).copy()
            q[0] += q[1] * self.d.belt_give_box(ptr(p), len(p), ptr(q), w, h, d, GAP, MOST)
            new.append((name, q, (w, h, d)))
        return spots + outs * g[:, None], outs, ups, new

    def strap(self, p, half):
        s = np.zeros((N, 4)); p = np.ascontiguousarray(p, float)
        return self.d.belt_strap(ptr(p), len(p), half, GAP + THICK / 2, N, ptr(s)), s

    def box(self, p, s, length, at, w, h):
        o = np.zeros((4, 3)); p = np.ascontiguousarray(p, float)
        self.d.belt_box(ptr(p), len(p), ptr(s), N, length, at, w, h, GAP, THICK / 2, ptr(o))
        return o


def fit(rule, b, size):
    """The belt on a body in its rest pose: the strap's frames and the units', each with its bone weights."""
    high, units = SIZES[size]
    trunk = np.isin(b.bones, TRUNK)
    P = np.concatenate([b.p[:Q.B.SKIN], b.g]); W = np.concatenate([b.w[:Q.B.SKIN], b.gw])
    keep = np.ones(len(P), bool); keep[b.cut[b.cut < Q.B.SKIN]] = False
    keep &= W[:, trunk].sum(1) > 0.6
    P, W = P[keep], W[keep]
    o = np.array([0, b.joint["pelvis"][1], b.joint["spine_02"][2]])
    L = np.stack([-(P[:, 1] - o[1]), P[:, 0], P[:, 2] - o[2]], 1)  # x forward, y left, z up
    k = (b.joint["head"][2] - b.joint["pelvis"][2]) / 0.60        # the body's size, as gear is sized (docs/design/gear-size.md)
    k = float(np.clip(k, 0.8, 1.2))
    length, s = rule.strap(L, high * k * 0.62)
    band = np.abs(L[:, 2]) < 0.05
    LB, WB = L[band], W[band]
    ws = np.stack([WB[np.argsort(((LB[:, :2] - q[:2]) ** 2).sum(1) + LB[:, 2] ** 2)[:12]].mean(0) for q in s])
    ws = (np.roll(ws, 2, 0) + np.roll(ws, 1, 0) + ws + np.roll(ws, -1, 0) + np.roll(ws, -2, 0)) / 5
    back = lambda v, at=True: np.stack([v[..., 1], -v[..., 0], v[..., 2]], -1) + (o if at else 0)
    out = dict(k=k, high=high * k, length=length, spots=back(np.c_[s[:, :2], np.zeros(N)]), outs=back(np.c_[s[:, 2:], np.zeros(N)], False), ws=ws, units=[])
    pick = rule.sample(L, high * k * 0.5 + 0.11)
    of = np.argmin(((L[pick][:, None, :2] - s[None, :, :2]) ** 2).sum(2), 1)
    thigh = W[pick][:, np.isin(b.bones, ("thigh_l", "thigh_r"))].sum(1) > 0.35
    out["live"] = (P[pick], W[pick], np.where(thigh, -1, of))
    legs = (W[:, np.isin(b.bones, ("thigh_l", "thigh_r"))].sum(1) > 0.35) & (np.abs(L[:, 2] + 0.14 * k) < 0.20 * k) & (L[:, 0] > 0)
    low = L[legs] + (0, 0, 0.14 * k); side = rule.sample(low, 0.20 * k, 0.024)
    out["legs"] = (P[legs][side], W[legs][side])
    for name, at, w, h, d in units:
        q = rule.box(L, s, length, at * k, w * k, h * k)
        i = int(round(at * k / length * N)); r = int(np.ceil(w * k / length * N / 2))
        out["units"].append((name, np.stack([back(q[0]), back(q[1], False), back(q[2], False), back(q[3], False)]), ws[np.arange(i - r, i + r + 1) % N].mean(0), (w * k, h * k, d * k)))
    return out


def placed(f, M):
    spots = Q.skin(f["spots"], f["ws"], M); outs = Q.skin(f["spots"] + f["outs"] * 0.01, f["ws"], M) - spots; ups = Q.skin(f["spots"] + [0, 0, 0.01], f["ws"], M) - spots
    n = lambda v: v / np.linalg.norm(v, axis=-1, keepdims=True)
    units = []
    for name, q, w, dim in f["units"]:
        m = np.einsum("j,jkl->kl", w, M)
        at = m[:3, :3] @ q[0] + m[:3, 3]; up = n(m[:3, :3] @ q[3]); o = n(m[:3, :3] @ q[1]); o = n(o - up * (o @ up))
        units.append((name, np.stack([at, o, np.cross(up, o), up]), dim))
    outs, ups = n(outs), n(ups)
    return spots, n(outs - ups * (outs * ups).sum(1, keepdims=True)), ups, units


# Where the cables leave the units: from (unit, side, up, off the body) to the same, and over how many ways.
CABLES = {"light": [], "ordinary": [((0, 0.085, -0.0255, 0.026), (1, -0.034, -0.023, 0.011)), ((0, -0.085, -0.0255, 0.026), (2, 0.034, -0.023, 0.011))],
          "heavy": [((0, 0.076, -0.024, 0.030), (2, -0.034, -0.023, 0.011)), ((1, -0.076, -0.024, 0.030), (3, 0.034, -0.023, 0.011)), ((1, 0.074, -0.024, 0.030), (0, -0.074, -0.024, 0.030))]}


def cables(size, k, units):
    """Each cable's line: out of one boot, sagging a little, into the next."""
    out = []
    for a, b in CABLES[size]:
        p, d = [], []
        for u, side, up, off in (a, b):
            q = units[u][1]
            p.append(q[0] + k * (q[2] * side + q[3] * up + q[1] * off)); d.append(q[2] * np.sign(side))
        span = np.linalg.norm(p[1] - p[0]); t = np.linspace(0, 1, 13)[:, None]
        c0, c1 = p[0] + d[0] * span * 0.45, p[1] + d[1] * span * 0.45
        line = (1 - t) ** 3 * p[0] + 3 * t * (1 - t) ** 2 * c0 + 3 * t * t * (1 - t) * c1 + t ** 3 * p[1]
        out.append(line - units[a[0]][1][3] * (np.sin(np.pi * t) * min(0.006, span * 0.15)))
    return np.array(out)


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
        for size in SIZES:
            f = fit(rule, b, size)
            line = []
            for pose, turns in Q.POSES.items():
                M = b.pose(turns)
                s, o, u, units = rule.give(Q.skin(*f["live"][:2], M), f["live"][2], Q.skin(*f["legs"], M), f, *placed(f, M))
                st, un = depth(b, M, f, s, o, u, units)
                bad += max(st, un) > LIMIT
                line.append(f"{pose} {st:.0f}/{un:.0f}")
                np.savez(os.path.join(out, f"{name}_{size}_{pose}.npz"), p=Q.skin(b.p, b.w, M), f=b.shown, allf=h.faces,
                         cut=b.cut, g=Q.skin(b.g, b.gw, M), gf=b.gf, gt=b.gt, guv=b.guv, gtex=b.gtex, spots=s, outs=o, ups=u, k=f["k"], high=f["high"], length=f["length"],
                         cables=cables(size, f["k"], units), units=np.array([q for _, q, _ in units]), names=[n for n, _, _ in units])
            print(f"{name:11s} {size:8s} {len(f['live'][0])}+{len(f['legs'][0])} points, strap {f['length'] * 100:.0f} cm, size {f['k']:.2f}, in strap/units mm: " + ", ".join(line), flush=True)
    print("FAIL" if bad else "ok", bad)
    sys.exit(1 if bad else 0)
