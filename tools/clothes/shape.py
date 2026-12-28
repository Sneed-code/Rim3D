"""Everyday clothes made on any body by rules (docs/design/casual-clothes.md): the shapes. numpy only.

A garment is a line in CUTS (cuts.py): which parts it has and where its edges run on the plain body. This file turns that line
into cloth on whatever body the garment pipeline (tools/makehuman/mh_garments.py) builds, with the same points in the same order
for every body, so any slider, build and race gets it as morphs like any other garment.

    build(points, tris, joints, arms, uv, name)  the garment as {"p", "f", "uv", "weights", "own"}

Three kinds of parts:
    cut     the skin's own surface cut along smooth lines, lifted off and pulled taut, or let fall straight from what it hangs on
    skirt   a tube round the hips that falls from its waist, with flare, gathers or pleats
    strap   a ribbon over the shoulder

Metres, z up, the body faces -y, its left is +x.
"""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
KEY = 20000
ARMS = ("upperarm", "lowerarm", "hand_", "arm_soft", "index_", "middle_", "ring_", "pinky_", "thumb_")
ANGLES = 72                    # directions round the body in the measured hulls
_plain = {}


# ---- the plain body: where every spot of the skin's picture lies on it ------------------------------------------------------
def plain(sex):
    if sex not in _plain:
        with open(os.path.join(HERE, "plain_%s.json" % sex), encoding="utf-8") as f:
            d = json.load(f)
        a = np.array(d["points"], float)
        _plain[sex] = a[:, :2] / KEY, a[:, 2:5] / 1000.0, {k: np.array(v) for k, v in d["joints"].items()}
    return _plain[sex]


def on_plain(uv, sex):
    """Where each point of a body (by its place on the skin's picture) lies on the plain body: exact where the picture has that
    point, else between the nearest three. Points far from any (the head, the feet) are put out of reach."""
    known, place, _ = plain(sex)
    order = np.argsort(known[:, 0])
    ku, kp = known[order], place[order]
    out = np.full((len(uv), 3), 9.0)
    for i, q in enumerate(np.asarray(uv, float)):
        a, b = np.searchsorted(ku[:, 0], (q[0] - 0.012, q[0] + 0.012))
        if a == b:
            continue
        far = np.hypot(ku[a:b, 0] - q[0], ku[a:b, 1] - q[1])
        k = np.argsort(far)[:3]
        if far[k[0]] < 1.0 / KEY:
            out[i] = kp[a + k[0]]
        elif far[k[0]] < 0.010:
            near = k[np.linalg.norm(kp[a + k] - kp[a + k[0]], axis=1) < 0.05]
            w = 1.0 / np.maximum(far[near], 1e-6)
            out[i] = (kp[a + near] * w[:, None]).sum(0) / w.sum()
    return out


# ---- small tools ------------------------------------------------------------------------------------------------------------
def smin(a, b, k):
    """The smaller of the two, the corner between them rounded over about k metres."""
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def ease(a, b, x):
    t = np.clip((np.asarray(x, float) - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


class Mesh:
    """Points that lie on one place count as one; their neighbours; what is spread from one to the next."""

    def __init__(self, p, f):
        _, one = np.unique(np.round(p, 5), axis=0, return_inverse=True)
        self.one = one.ravel()
        self.m = self.one.max() + 1
        self.f = self.one[f]
        self.share = np.maximum(np.bincount(self.one, minlength=self.m), 1)
        e = np.concatenate([self.f[:, [0, 1]], self.f[:, [1, 2]], self.f[:, [2, 0]]])
        self.pairs = np.unique(np.sort(e, axis=1), axis=0)
        self.count = np.maximum(np.bincount(self.pairs.ravel(), minlength=self.m), 1)

    def pull(self, v):
        v = np.asarray(v, float)
        if v.ndim == 1:
            return np.bincount(self.one, v, self.m) / self.share
        return np.stack([self.pull(v[:, k]) for k in range(v.shape[1])], 1)

    def around(self, v):
        a, b = self.pairs[:, 0], self.pairs[:, 1]
        if v.ndim == 1:
            return (np.bincount(a, v[b], self.m) + np.bincount(b, v[a], self.m)) / self.count
        return np.stack([self.around(v[:, k]) for k in range(v.shape[1])], 1)

    def span(self, v, on):
        """The points picked by `on` moved to where a film stretched between all the others would lie (conjugate gradients)."""
        def pull(x):
            return np.where(on[:, None], x * self.count[:, None] - self.around(x) * self.count[:, None], 0)
        x = np.where(on[:, None], 0, v)
        r = -pull(x)
        x, p, rr = x.copy(), r.copy(), (r * r).sum(0)
        for _ in range(400):
            if rr.max() < 1e-14:
                break
            q = pull(p)
            a = rr / np.maximum((p * q).sum(0), 1e-30)
            x, r = x + p * a, r - q * a
            new = (r * r).sum(0)
            p, rr = r + p * (new / np.maximum(rr, 1e-30)), new
        return x

    def widest(self, v):
        r = v.copy()
        np.maximum.at(r, self.pairs[:, 0], v[self.pairs[:, 1]])
        np.maximum.at(r, self.pairs[:, 1], v[self.pairs[:, 0]])
        return r

    def normals(self, p):
        n = np.cross(p[self.f[:, 1]] - p[self.f[:, 0]], p[self.f[:, 2]] - p[self.f[:, 0]])
        out = np.stack([sum(np.bincount(self.f[:, k], n[:, j], self.m) for k in range(3)) for j in range(3)], 1)
        return unit(out)


# ---- the body, measured -----------------------------------------------------------------------------------------------------
class Body:
    """A body of any build, and beside each of its points the same spot on the plain one."""

    def __init__(self, P, T, J, arms, X, sex):
        self.P, self.T, self.J, self.X, self.sex = P, T, J, X, sex
        self.J0 = plain(sex)[2]
        self.arms = np.asarray(arms, bool)
        near = X[:, 0] < 5
        self.trunk = near & ~self.arms          # and the legs
        self.worn = np.zeros((0, 3))            # what a skirt lies over: its lining, a dress's top
        self.t0, self.tp = X[self.trunk], P[self.trunk]
        self.turn = np.arange(ANGLES) * 2 * np.pi / ANGLES
        self.dirs = np.stack([np.sin(self.turn), -np.cos(self.turn)], 1)          # 0 is the front, a quarter turn its left
        self.lift = np.linspace(self.t0[:, 2].min() + .005, self.t0[:, 2].max() - .005, 160)
        # How high the plain body's heights lie on this one.
        rows = np.abs(self.t0[None, :, 2] - self.lift[:, None])
        w = np.exp(-(rows / .012) ** 2)
        self.height = (w @ self.tp[:, 2]) / np.maximum(w.sum(1), 1e-9)

    def z(self, z0):
        """This body's height for one of the plain body."""
        return np.interp(z0, self.lift, self.height)

    def hull(self, heights, who=None, middle=None, thick=.012):
        """The body's outline at these heights as if a string were pulled round it (both legs together): distance from the middle
        for each direction. Rows x ANGLES, and the middles."""
        p = np.concatenate([self.tp, self.worn]) if who is None else self.P[who]
        out, mids = np.zeros((len(heights), ANGLES)), np.zeros((len(heights), 2))
        last = None
        for i, h in enumerate(heights):
            q = p[np.abs(p[:, 2] - h) < np.broadcast_to(thick, len(heights))[i]]
            if len(q) < 6:
                out[i], mids[i] = last if last else (out[i], mids[i])
                continue
            c = np.array([0.0, (q[:, 1].min() + q[:, 1].max()) / 2]) if middle is None else np.asarray(middle(h))
            reach = ((q[:, :2] - c) @ self.dirs.T).max(0)
            gap = (self.turn[:, None] - self.turn[None] + np.pi) % (2 * np.pi) - np.pi
            cos = np.where(np.abs(gap) < 1.45, np.cos(gap), np.nan)
            with np.errstate(invalid="ignore", divide="ignore"):
                r = np.nanmin(np.where(cos > .1, reach[None] / cos, np.nan), axis=1)
            out[i], mids[i] = r, c
            last = out[i], mids[i]
        return out, mids


def round_off(a, across, along=0):
    """Smooths a rows x directions table: round and (not the first and last row) down."""
    for _ in range(across):
        a = .5 * a + .25 * (np.roll(a, 1, 1) + np.roll(a, -1, 1))
    for _ in range(along):
        b = a.copy()
        b[1:-1] = .5 * a[1:-1] + .25 * (a[:-2] + a[2:])
        a = b
    return a


def at_turn(row, turn):
    """A table's rows read at any direction: rows x len(turn)."""
    k = (np.asarray(turn) / (2 * np.pi) * ANGLES) % ANGLES
    i = np.floor(k).astype(int)
    f = k - i
    return row[:, i % ANGLES] * (1 - f) + row[:, (i + 1) % ANGLES] * f


def look_up(table, tops, z, turn):
    """The table's value at each point's own height and direction (tops: its rows' heights, falling)."""
    k = np.interp(-np.asarray(z), -np.asarray(tops), np.arange(len(tops)))
    i = np.clip(np.floor(k).astype(int), 0, len(tops) - 2)
    f = k - i
    j = (np.asarray(turn) / (2 * np.pi) * ANGLES) % ANGLES
    a = np.floor(j).astype(int)
    g = j - a
    a, b = a % ANGLES, (a + 1) % ANGLES
    return (table[i, a] * (1 - g) + table[i, b] * g) * (1 - f) + (table[i + 1, a] * (1 - g) + table[i + 1, b] * g) * f


def swell(seed, turn, z, waves, tall):
    """Soft uneven folds round a hem: sums of waves that wander sideways on their way down."""
    r = np.random.default_rng(seed)
    out = 0
    for n in waves:
        a, b, c = r.uniform(0, 2 * np.pi, 3)
        out = out + r.uniform(.6, 1.0) * np.sin(n * turn + a + .5 * np.sin(z / tall * 2.2 + b)) * (.75 + .25 * np.sin(2 * turn + c))
    return out / len(waves) ** .5


def split(T, value, *fields):
    """Cuts the triangles where a value of their points passes 0; every field gets the new points' values. Points almost on the line are taken as on it."""
    value = np.where(np.abs(value) < .0008, 0.0, value)
    new, faces, n = {}, [], len(value)

    def between(i, j):
        k = (min(i, j), max(i, j))
        return new.setdefault(k, n + len(new))
    sign = np.sign(value[T])
    crossed = (sign.min(1) < 0) & (sign.max(1) > 0)
    for t in T[crossed].tolist():
        for want in (1, -1):
            poly = []
            for a, b in zip(t, t[1:] + t[:1]):
                if value[a] * want >= 0:
                    poly.append(a)
                if value[a] * value[b] < 0:
                    poly.append(between(a, b))
            faces += [(poly[0], poly[q], poly[q + 1]) for q in range(1, len(poly) - 1)]
    a, b = np.array(list(new), int).reshape(-1, 2).T
    k = value[a] / np.where(value[a] == value[b], 1, value[a] - value[b])
    out = []
    for f in fields:
        w = k[:, None] if f.ndim > 1 else k
        out.append(np.concatenate([f, f[a] * (1 - w) + f[b] * w]))
    return (*out, np.concatenate([T[~crossed], np.array(faces, int).reshape(-1, 3)]))


# ---- parts ------------------------------------------------------------------------------------------------------------------
def cut_part(body, spec, seed):
    """The skin cut along the part's lines. spec: inside(X, arms, J0, along) -> metres inside each point lies; gap, taut (rounds of smoothing),
    loose: how far it falls away from what it hangs on; hem: how much the gap grows towards its lowest edge."""
    P, T, X, arms = body.P, body.T, body.X, body.arms
    S0, E0 = body.J0["upperarm_l"], body.J0["lowerarm_l"]
    way = unit(E0 - S0)
    along = np.where(arms, (np.stack([np.abs(X[:, 0]), X[:, 1], X[:, 2]], 1) - S0) @ way, -.05)
    d = np.where(X[:, 0] < 5, spec["inside"](X, arms, body.J0, along), -1.0)
    hipz = body.J0["thigh_l"][2]
    # The seams first, straight through the skin's triangles: down each side, along each sleeve and round it at the shoulder.
    side_y = np.where(arms, S0[1] + along * way[1], np.interp(X[:, 2], (S0[2] - .20, S0[2] - .09), (spec.get("middle", -.03), S0[1])))
    if spec.get("legs"):
        side_y = np.full(len(X), spec.get("middle", -.03))
    arms = arms * 1.0
    use = T[(d[T] > -.03).any(1)]
    P, X, arms, along, d, side_y, T = split(use, X[:, 1] - side_y, P, X, arms, along, d, side_y)
    if spec.get("sleeve"):
        P, X, arms, along, d, side_y, T = split(T, along - .035, P, X, arms, along, d, side_y)
    # Which piece of the pattern a triangle belongs to: front, back, and each sleeve's front and back.
    C = X[T].mean(1)
    sleeve = (along[T].mean(1) > .035) & bool(spec.get("sleeve"))
    piece = np.where(sleeve, np.where(C[:, 0] > 0, 2, 4), 0) + (C[:, 1] > side_y[T].mean(1))
    points, where, faces = [], {}, []

    def own(i, k):
        if (i, i, k) not in where:
            where[i, i, k] = len(points)
            points.append((i, i, 0.0, k))
        return where[i, i, k]

    def between(i, j, k):
        a, b = min(i, j), max(i, j)
        if (a, b, k) not in where:
            where[a, b, k] = len(points)
            points.append((a, b, d[a] / (d[a] - d[b]), k))
        return where[a, b, k]
    for n in np.nonzero((d[T] > 0).any(1) & (d[T] > -.5).all(1))[0]:
        tri, k, poly = T[n], int(piece[n]), []
        for a, b in zip(tri, np.roll(tri, -1)):
            if d[a] > 0:
                poly.append(own(int(a), k))
            if (d[a] > 0) != (d[b] > 0):
                poly.append(between(int(a), int(b), k))
        faces += [(poly[0], poly[q], poly[q + 1]) for q in range(1, len(poly) - 1)]
    A, B, t, K = (np.array([q[i] for q in points]) for i in range(4))
    F, t = np.array(faces), t[:, None]
    skin, plain_ = P[A] * (1 - t) + P[B] * t, X[A] * (1 - t) + X[B] * t
    deep = np.where(A != B, 0.0, np.maximum(d[A], 0))
    arm = arms[A] * (1 - t[:, 0]) + arms[B] * t[:, 0]
    alongs = np.maximum(along[A], -.05) * (1 - t[:, 0]) + np.maximum(along[B], -.05) * t[:, 0]
    # (one place on every body: joined by the plain body's places, or two builds would join differently)
    M = Mesh(plain_, F)
    S, D, Xo, Ar, Al = M.pull(skin), M.pull(deep), M.pull(plain_), M.pull(arm), M.pull(alongs)
    if spec.get("legs"):
        # Taut across the lap, whatever lies under it: the skin there is not drawn under trousers and skirts (cover bit 31).
        wide = .030 if body.sex == "f" else .036
        rise = Xo[:, 2] - spec["crotch"]
        S = M.span(S, (D > .002) & ((np.abs(Xo[:, 0]) < wide) & (np.abs(rise - .020) < .055) & (Xo[:, 1] < .012)
                                    | (np.abs(Xo[:, 0]) < .018) & (rise > -.01) & (rise < wide * 5) & (Xo[:, 1] > .02)))
    cap = np.zeros(M.m)
    size = np.bincount(M.f.ravel(), np.repeat(np.linalg.norm(np.cross(Xo[M.f[:, 1]] - Xo[M.f[:, 0]], Xo[M.f[:, 2]] - Xo[M.f[:, 0]]), axis=1), 3), M.m)
    def bridge(S, on, tight, reach, wide, over=0.0, foot=-9.0):
        """Cloth lies over what stands out furthest forward among `on` in one soft curve, nothing small under it shows: a film within
        `tight` of it, rounded off by distance (`wide`) out to `reach` and not below `foot`. Also how far that has to lift off the skin around it (over)."""
        tip = Xo[on[np.argmin(Xo[on, 1])]]
        r = np.linalg.norm(Xo - tip, axis=1)
        soft = M.span(S, (r < tight) & (D > .002))
        # By distance, not by neighbours: the skin's triangles are tiny here.
        at, near = np.nonzero((r < reach) & (D > .002))[0], np.nonzero(r < reach + 2 * wide)[0]
        w = np.exp(-(((Xo[at, None] - Xo[None, near]) / wide) ** 2).sum(2)) * size[near]
        for _ in range(2):
            soft[at] += ((w @ soft[near]) / w.sum(1, keepdims=True) - soft[at]) * (ease(reach, reach * .55, r[at]) * ease(foot, foot + .025, Xo[at, 2]))[:, None]
        up = unit(S[on[np.argmin(r[on])]] - S[on].mean(0))
        high = max(0.0, float(((S - soft)[at] @ up).max()))
        return soft, high * (1 - ease(tight, over, r)) if over else np.zeros(M.m)
    if spec.get("legs"):
        front = np.nonzero((np.abs(Xo[:, 0]) < .02) & (np.abs(Xo[:, 2] - spec["crotch"] - .035) < .045) & (Xo[:, 1] < .0))[0]
        if len(front):
            S, _ = bridge(S, front, .030, .085, .024, foot=spec["crotch"] + .004)
    else:
        chest, tight, reach, wide, over = (1.115, .038, .085, .031, .130) if body.sex == "f" else (1.28, .022, .055, .020, .090)
        for s in (1, -1):
            on = np.nonzero((s * Xo[:, 0] > .03) & (np.abs(Xo[:, 2] - chest) < .05) & (Ar < .5))[0]
            if len(on) >= 20:
                S, lift = bridge(S, on, tight, reach, wide, over)
                cap = np.maximum(cap, lift)
    N = M.normals(S)
    legs = (Xo[:, 2] < hipz - .02) & (Ar < .5) & spec.get("legs", False)
    gap = spec.get("gap", .003) + cap
    out = N.copy()
    if spec.get("legs"):
        # Each leg hangs from the seat and the thigh, looser towards its hem; between the legs there is no room.
        low = spec["low"]
        down = np.clip((hipz + .02 - Xo[:, 2]) / max(hipz + .02 - low, .05), 0, 1)
        c = np.stack([np.sign(Xo[:, 0]) * np.interp(Xo[:, 2], (body.J0["calf_l"][2], hipz), (abs(body.J["calf_l"][0]), abs(body.J["thigh_l"][0]))),
                      np.interp(Xo[:, 2], (body.J0["calf_l"][2], hipz), (body.J["calf_l"][1], body.J["thigh_l"][1]))], 1)
        away = np.zeros_like(S)
        away[:, :2] = S[:, :2] - c
        away = unit(away)
        inner = np.clip(-away[:, 0] * np.sign(Xo[:, 0]), 0, 1)
        gap = gap + spec.get("hem", 0) * down ** 1.3 * (1 - .75 * inner)
        k = (down ** .7)[:, None] * legs[:, None]
        out = unit(N * (1 - k) + away * k)
    if spec.get("sleeve"):
        w = ease(0, .06, Al) * (Ar > .5)
        gap = gap + spec["sleeve"] * w * np.clip(Al / spec["sleeve_long"], 0, 1)
    Q = S + out * gap[:, None]
    free = np.clip(D / .012, 0, 1)
    least = spec.get("least", .0018)
    if spec.get("loose") is not None:
        # Falls straight from the bust and the shoulder blades instead of following the waist.
        tops = np.linspace(body.z(spec["from"]), S[Ar < .5][:, 2].min() - .005, 40)
        H, mids = body.hull(tops)
        G = H.copy()
        for i in range(1, len(tops)):
            G[i] = np.maximum(H[i], G[i - 1] - spec.get("taper", .25) * (tops[i - 1] - tops[i]))
        G = round_off(G, 4, 4) + spec["loose"] * np.linspace(0, 1, len(tops))[:, None] ** .8
        turn = np.arctan2(Q[:, 0], -(Q[:, 1] - np.interp(-Q[:, 2], -tops, mids[:, 1])))
        r = np.hypot(Q[:, 0], Q[:, 1] - np.interp(-Q[:, 2], -tops, mids[:, 1]))
        want = look_up(G, tops, Q[:, 2], turn)
        drop = np.clip((tops[0] - Q[:, 2]) / max(tops[0] - tops[-1], .02), 0, 1)
        want = want + spec.get("folds", .004) * drop * swell(seed, turn, Q[:, 2], (5, 7, 11), .3)
        w = ease(0, .10, tops[0] - Q[:, 2]) * (1 - ease(.02, .30, Ar))
        more = np.maximum(want - r, 0) * w
        Q[:, 0] += np.sin(turn) * more
        Q[:, 1] -= np.cos(turn) * more
        out = unit(out * (1 - w[:, None]) + np.stack([np.sin(turn), -np.cos(turn), 0 * turn], 1) * w[:, None])
    for _ in range(3 * spec.get("taut", 10)):
        Q = Q + (M.around(Q) - Q) * (.6 * free)[:, None]
    for _ in range(6):
        push = np.maximum(cap + least * np.clip(D / .004, .3, 1) - ((Q - S) * N).sum(1), 0)
        for _ in range(3 if spec.get("legs") else 12):
            push = M.widest(push)
        for _ in range(6 if spec.get("legs") else 40):
            push = np.maximum(M.around(push), push * .5)
        Q = Q + N * push[:, None]
    if spec.get("legs"):
        # A leg's inside stays on its own side.
        s = np.where(Xo[:, 0] >= 0, 1, -1)
        low = legs & (Xo[:, 2] < spec["crotch"] - .012)
        Q[low, 0] = s[low] * np.maximum(s[low] * Q[low, 0], .0012)
        # Where the legs meet, the smoothing above may leave a pleat: one last film from thigh to thigh.
        Q = M.span(Q, (np.abs(Xo[:, 0]) < wide - .004) & (rise > -.8 * wide) & (rise < wide * 2.5) & (Xo[:, 1] < .05) & (D > .002))
    rim = D < 1e-6
    if not spec.get("loose") and not spec.get("hem"):
        Q[rim] = S[rim] + N[rim] * max(spec.get("gap", .003), .0022)
    # The edges are turned in: the cloth's own thickness and a hem inside.
    edges = {}
    for a, b, c in F:
        for i, j in ((a, b), (b, c), (c, a)):
            edges[M.one[i], M.one[j]] = (i, j)
    border = [e for k, e in sorted(edges.items()) if (k[1], k[0]) not in edges]
    ids = sorted({i for e in border for i in e})
    # (the hem's inside starts from points of its own, so the cloth isn't shaded round the fold)
    fold = {i: len(M.one) + k for k, i in enumerate(ids)}
    to = {i: len(M.one) + len(ids) + k for k, i in enumerate(ids)}
    ea, eb = M.one[[e[0] for e in border]], M.one[[e[1] for e in border]]
    beside = np.maximum(np.bincount(ea, minlength=M.m) + np.bincount(eb, minlength=M.m), 1)[:, None]

    def edge_mean(v):
        return np.stack([np.bincount(ea, v[eb, k], M.m) + np.bincount(eb, v[ea, k], M.m) for k in range(3)], 1) / beside
    on = np.unique(np.r_[ea, eb])
    if spec.get("legs") or spec.get("loose"):
        # A hem hangs level, as far off the leg as the cloth above it (the smoothing drew that in and left the edge standing out).
        foot = Xo[on, 2].min()
        room = ((Q - S) * out).sum(1)
        w = np.clip((D - .012) / .006, 0, 1) * (D < .035) + 1e-6
        for _ in range(60):
            room, w = M.around(room * w) + room * w * .5, M.around(w) + w * .5
            room = room / w
            w = np.minimum(w, 1)
        last = (Xo[:, 2] < foot + .040) & (Ar < .5)
        k = (1 - ease(.010, .026, D)) * last
        Q = Q + out * ((room - ((Q - S) * out).sum(1)) * k)[:, None]
    for _ in range(18):
        Q[on] = .5 * Q[on] + .5 * edge_mean(Q)[on]
    if spec.get("legs") or spec.get("loose"):
        for side in ((1, -1) if spec.get("legs") else (0,)):
            hem = on[(Xo[on, 2] < foot + .012) & (Ar[on] < .5) & (Xo[on, 0] * side >= 0)]
            if len(hem):
                level = Q[hem, 2].mean()
                Q[hem, 2] = level
                over = (D < .012) & (D > 1e-6) & (Xo[:, 2] < foot + .014) & (Ar < .5) & (Xo[:, 0] * side >= 0)
                Q[over, 2] = np.maximum(Q[over, 2], level + .7 * D[over])
    near, still = (D < .014) & (D > 1e-6), np.zeros(M.m, bool)
    still[on] = True
    for _ in range(6):
        Q[near & ~still] = .5 * Q[near & ~still] + .5 * M.around(Q)[near & ~still]
    Q = Q + N * np.maximum(least - ((Q - S) * N).sum(1), 0)[:, None] * (D < .014)[:, None]
    inward = M.around(Q) - edge_mean(Q)
    for _ in range(4):
        inward[on] = .5 * inward[on] + .5 * edge_mean(inward)[on]
    inward = unit(inward)
    depth = np.minimum(np.linalg.norm(Q - S, axis=1) * .7, .0036)[:, None]
    p = Q[M.one]
    inside = p[ids] - out[M.one[ids]] * depth[M.one[ids]] + inward[M.one[ids]] * .0040
    F = np.concatenate([F, [(fold[j], fold[i], to[i]) for i, j in border], [(fold[j], to[i], to[j]) for i, j in border]]).astype(int)
    keep = np.r_[np.arange(len(p)), ids, ids]
    return {"p": np.concatenate([p, p[ids], inside]), "f": F, "X": plain_[keep], "Y": np.concatenate([p, p[ids], p[ids]]), "piece": K[keep], "in": np.r_[M.pull(deep)[M.one], np.zeros(2 * len(ids))],
            "along": alongs[keep], "arm": arm[keep], "own": np.zeros(len(keep)), "weights": {}}


def skirt_part(body, spec, seed):
    """A tube from the waist to the hem. spec: top, hem (plain body heights), gap, flare (metres out for each metre down), folds (how high they stand at the hem),
    waves, pleats, band (height of a waistband), columns, rows."""
    cols, rows = spec.get("columns", 144), spec.get("rows", 30)
    top, hem, band = spec["top"], spec["hem"], spec.get("band", .03)
    down = np.concatenate([np.linspace(0, band, 4)[:-1], band + (top - hem - band) * np.linspace(0, 1, rows - 3) ** 1.0])
    # The waist follows the body; below the hips it hangs by its own length.
    J, J0 = body.J, body.J0
    long_ = (J["thigh_l"][2] - J["calf_l"][2]) / (J0["thigh_l"][2] - J0["calf_l"][2])
    ztop = body.z(top)
    tall = np.where(down < top - J0["thigh_l"][2], ztop - body.z(top - down), 0)
    k = np.argmax(down >= top - J0["thigh_l"][2]) if (down >= top - J0["thigh_l"][2]).any() else len(down)
    if k < len(down):
        tall[k:] = (tall[k - 1] if k else 0) + (down[k:] - (down[k - 1] if k else 0)) * long_
    z = ztop - tall
    thick = np.where(down < band + .01, .006, .012)
    H, mids = body.hull(z, thick=thick)
    mids[:, 1] = np.interp(z, np.sort(z), np.convolve(np.pad(mids[np.argsort(z), 1], 3, "edge"), np.ones(7) / 7, "valid"))
    H, _ = body.hull(z, middle=lambda h: (0.0, np.interp(h, z[::-1], mids[::-1, 1])), thick=thick)
    H = round_off(H, 3, 2)
    gap = spec.get("gap", .005)
    R = H + gap
    for i in range(1, rows):
        R[i] = np.maximum(R[i], R[i - 1] + spec.get("flare", 0) * ease(0, .10, down[i] - band) * (z[i - 1] - z[i]) - (0 if i > 3 else .0))
    R = np.maximum(round_off(R, 6, 5), H + gap)
    turn = np.linspace(-np.pi, np.pi, cols + 1)
    r = at_turn(R, turn)
    fall = np.clip((down - band) / max(top - hem - band, .01), 0, 1)[:, None]
    th, zz = turn[None], -down[:, None]
    if spec.get("pleats"):
        n = spec["pleats"]
        ph = (th * n / (2 * np.pi)) % 1.0
        fold = np.where(ph < .74, ph / .74, (1 - ph) / .26)
        r = r + (.0016 + (spec["folds"] - .0016) * fall ** .8) * fold
    elif spec.get("folds"):
        s = swell(seed, th, zz, spec.get("waves", (9, 13, 17, 22)), top - hem)
        r = r + spec["folds"] * (.10 * (down[:, None] > band * .7) + .9 * fall ** .75) * (s + 1.15)
    r = r + np.where(down < band - 1e-6, .0012, 0)[:, None]
    dip = spec.get("dip", .0) * fall ** 2 * swell(seed + 1, th, zz * 0, (2, 3, 5), 1.0)
    p = np.stack([r * np.sin(turn), np.interp(z, z[::-1], mids[::-1, 1])[:, None] - r * np.cos(turn), z[:, None] + dip], 2)
    # The hem turned up inside, and the waistband's upper edge turned in.
    turned = p[-1] + np.stack([-.0022 * np.sin(turn), .0022 * np.cos(turn), 0 * turn], 1)
    up = p[-2] * .6 + p[-1] * .4 + np.stack([-.0030 * np.sin(turn), .0030 * np.cos(turn), 0 * turn], 1)
    lip = p[0] + np.stack([-min(gap, .003) * np.sin(turn), min(gap, .003) * np.cos(turn), 0 * turn - .002], 1)
    P = np.concatenate([lip[None], p, turned[None], up[None]])
    full = np.concatenate([[0], down, [down[-1]], [down[-1]]])
    n = cols + 1
    a = (np.arange(len(P) - 1)[:, None] * n + np.arange(cols)[None]).ravel()
    f = np.concatenate([np.stack([a, a + n, a + n + 1], 1), np.stack([a, a + n + 1, a + 1], 1)])
    # What carries it: the hips at the top, each thigh its own side below, and the shins a little of what hangs past the knee.
    zp = top - full
    hold = np.repeat(ease(J0["thigh_l"][2] + .045, J0["thigh_l"][2] - .10, zp), n)
    X = np.stack([np.tile(np.sin(turn), len(P)), np.tile(-np.cos(turn), len(P))], 1)
    left = .5 + .5 * np.tanh(X[:, 0] / .42) / np.tanh(1 / .42)
    shin = np.repeat(.55 * ease(J0["calf_l"][2] + .03, J0["calf_l"][2] - .22, zp), n)
    w = {"pelvis": 1 - hold, "thigh_l": hold * left * (1 - shin), "thigh_r": hold * (1 - left) * (1 - shin), "calf_l": hold * left * shin, "calf_r": hold * (1 - left) * shin}
    width = float(np.max(R[np.argmax(down >= band)]) * 2 * np.pi * .72 + 1.2 * spec.get("folds", 0) + spec.get("flare", 0) * (top - hem) * 2)
    return {"p": P.reshape(-1, 3), "f": f, "turn": np.tile(turn, len(P)), "down": np.repeat(full, n), "inside": np.repeat(np.r_[1, np.zeros(rows), 1, 1], n), "width": width,
            "long": top - hem, "own": np.repeat(ease(.0, .05, full - band * .5), n), "weights": w, "fall": np.repeat(np.r_[0, fall[:, 0], 1, 1], n)}


def strap_part(body, spec, seed):
    """Two ribbons over the shoulders: from (x, z) in front to (x, z) behind, `wide` across."""
    X, P = body.X, body.P
    on = np.nonzero((X[:, 0] < 5) & (X[:, 2] > spec["back"][1] - .05))[0]
    normal = unit(np.stack([sum(np.bincount(body.T[:, k], n, len(P)) for k in range(3)) for n in
                            np.cross(P[body.T[:, 1]] - P[body.T[:, 0]], P[body.T[:, 2]] - P[body.T[:, 0]]).T], 1))
    out = []
    steps = 30
    sh0 = body.J0["upperarm_l"]
    for s in (1, -1):
        ends = []
        for (x, z), front in ((spec["front"], True), (spec["back"], False)):
            q = on[(X[on, 1] < sh0[1]) == front]
            far = np.hypot(X[q, 0] - s * x, X[q, 2] - z)
            k = np.argsort(far)[:4]
            w = 1 / np.maximum(far[k], 1e-4)
            ends.append(((P[q[k]] * w[:, None]).sum(0) / w.sum(), (X[q[k]] * w[:, None]).sum(0) / w.sum()))
        lie = [n for n in on if not body.arms[n] and min(spec["front"][0], spec["back"][0]) - .014 < s * X[n, 0] < max(spec["front"][0], spec["back"][0]) + .014]
        q = P[lie]
        c = np.array([body.J["upperarm_l"][1], body.J["upperarm_l"][2] - .10])
        angle = lambda v: np.arctan2(v[..., 2] - c[1], -(v[..., 1] - c[0]))       # 0 forward, a quarter up, half back
        a, b = angle(ends[0][0]), angle(ends[1][0])
        b = b + 2 * np.pi if b < a else b
        turn = np.linspace(a, b, steps + 1)
        reach_at = np.linspace(a - 1.2, b + 1.2, 120)
        reach = ((q[:, 1:] - c) @ np.stack([-np.cos(reach_at), np.sin(reach_at)])).max(0)
        cos = np.cos(turn[:, None] - reach_at[None])
        r = np.where(cos > .15, reach[None] / np.where(cos > .15, cos, 1), 9).min(1)
        for end, k in ((ends[0], 0), (ends[1], -1)):
            r[k] = np.hypot(*(end[0][1:] - c))
        r[1:-1] = np.maximum(r[1:-1], 0)
        line = np.stack([ends[0][0][0] + (ends[1][0][0] - ends[0][0][0]) * ease(0, 1, np.linspace(0, 1, steps + 1)), c[0] - np.cos(turn) * r, c[1] + np.sin(turn) * r], 1)
        for _ in range(3):
            line[1:-1] = .5 * line[1:-1] + .25 * (line[:-2] + line[2:])
        far = np.r_[0, np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))]
        at = np.linspace(0, far[-1], steps + 1)
        line = np.stack([np.interp(at, far, line[:, k]) for k in range(3)], 1)
        near = np.array([lie[int(np.argmin(((q - v) ** 2).sum(1)))] for v in line])
        n0, c0 = normal[near], X[near]
        for _ in range(8):
            n0[1:-1], c0[1:-1] = (.5 * v[1:-1] + .25 * (v[:-2] + v[2:]) for v in (n0, c0))
        along = unit(np.gradient(line, axis=0))
        n0 = unit(n0 - along * (n0 * along).sum(1, keepdims=True))
        # Never into the skin beside it.
        across = unit(np.cross(n0, along))
        h, d = spec["wide"] / 2, spec.get("thick", .0022)
        sink = np.array([max(0.0, float(np.max(((q - v) @ n) * (np.linalg.norm(q - v, axis=1) < .016)))) for v, n in zip(line, n0)])
        for _ in range(3):
            sink = np.maximum(sink, .5 * sink + .25 * (np.r_[sink[1:], sink[-1]] + np.r_[sink[0], sink[:-1]]))
        base = line + n0 * (np.minimum(sink, .006) * .8 + spec.get("gap", .0022))[:, None]
        ring = np.stack([base - across * h, base - across * h * .8 + n0 * d, base + across * h * .8 + n0 * d, base + across * h, base - across * h], 1)
        out.append((ring, at, far[-1], c0))
    ps, fs, us, vs, xs = [], [], [], [], []
    start = 0
    for ring, at, whole, c0 in out:
        n = ring.shape[1]
        a = (np.arange(len(ring) - 1)[:, None] * n + np.arange(n - 1)[None]).ravel() + start
        ps.append(ring.reshape(-1, 3))
        g = np.concatenate([np.stack([a, a + n, a + n + 1], 1), np.stack([a, a + n + 1, a + 1], 1)])
        # Outwards, whichever way it was laid.
        q = np.concatenate(ps)[g] if start else ring.reshape(-1, 3)[g]
        mid = np.repeat(ring[:, :4].mean(1), n, axis=0)
        face = np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0])
        if ((q.mean(1) - mid[(g[:, 0] - start)]) * face).sum() < 0:
            g = g[:, ::-1]
        fs.append(g)
        us.append(np.tile(np.array([0, .3, .7, 1, 1.25]), len(ring)))
        vs.append(np.repeat(at, n))
        xs.append(np.repeat(c0, n, axis=0))
        start += len(ring) * n
    count = start
    return {"p": np.concatenate(ps), "f": np.concatenate(fs), "u": np.concatenate(us), "v": np.concatenate(vs), "X": np.concatenate(xs), "own": np.zeros(count), "weights": {},
            "wide": spec["wide"]}


# ---- the sheet --------------------------------------------------------------------------------------------------------------
def unrolled(part, J0, spec):
    """Where the points of a cut part lie on the cloth, in metres: every piece unrolled round the limb it covers."""
    # (the finished cloth, not the skin under it: the smoothing slides points along, and a band drawn by the skin's places came out kinked)
    Y, K = part["Y"], part["piece"]
    x, y, z = Y.T
    hip, knee = J0["thigh_l"], J0["calf_l"]
    s = np.where(x >= 0, 1.0, -1.0)
    leg = ease(hip[2] - .01, hip[2] - .11, z) if spec.get("legs") else 0 * z
    cx = np.interp(z, (knee[2], hip[2]), (abs(knee[0]), abs(hip[0]))) * leg * s
    cy = np.interp(z, (0, knee[2], hip[2], J0["spine_02"][2]), (J0["foot_l"][1], knee[1], hip[1], -.05))
    back = K % 2 == 1
    turn = np.arctan2(x - cx, np.where(back, 1, -1) * (y - cy))
    turn = np.clip(turn, -2.2, 2.2)
    radius = .135 * (1 - leg) + .088 * leg
    u = cx * 1.75 + turn * radius
    v = z.copy()
    # Sleeves round the arm, down along it.
    S, E = J0["upperarm_l"], J0["lowerarm_l"]
    if not spec.get("legs"):
        # Over the shoulder the cloth lies level: straight across, and on over the top to the seam.
        flat = ease(S[2] - .12, S[2] + .01, z)
        u = u * (1 - flat) + x * 1.12 * flat
        v = v + flat * np.maximum(np.where(back, S[1] + .085 - y, y - S[1] + .085), 0) * .8
    way = unit(E - S)
    rel = np.stack([np.abs(x), y, z], 1) - S
    up = unit(np.array([way[2], 0, -way[0]]) * -1)
    arm = K >= 2
    turned = np.arctan2(rel @ up, np.where(back, 1, -1) * rel[:, 1])
    u = np.where(arm, np.clip(turned, -2.2, 2.2) * .05, u)
    v = np.where(arm, -(rel @ way), v)
    return np.stack([u * np.where(back, -1, 1), v], 1)


def pack(boxes, room=.012):
    """Rectangles (metres) side by side on a square sheet: their corners and the sheet's size in metres."""
    order = sorted(range(len(boxes)), key=lambda i: -boxes[i][1])
    side = max(max(b) for b in boxes) + 2 * room
    while True:
        x, y, row, at = room, room, 0.0, {}
        for i in order:
            w, h = boxes[i]
            if x + w + room > side:
                x, y, row = room, y + row + room, 0.0
            at[i] = (x, y)
            x, row = x + w + room, max(row, h)
        if y + row + room <= side:
            return at, side
        side *= 1.03


def assemble(parts, specs, J0, sex):
    """All parts as one mesh with its place on the sheet; what the painter needs to know rides along."""
    boxes, flat, which = [], [], []
    for part, spec in zip(parts, specs):
        kind = spec["kind"]
        if kind == "cut":
            q = unrolled(part, J0, spec)
            ids = part["piece"]
        elif kind == "skirt":
            q = np.stack([part["turn"] / (2 * np.pi) * part["width"], -part["down"] - np.where(part["inside"] > 0, .0, 0)], 1)
            ids = np.zeros(len(q), int)
        else:
            q = np.stack([part["u"] * part["wide"] * 1.3, part["v"]], 1)
            ids = np.zeros(len(q), int)
        got = np.zeros(len(q), int)
        for k in np.unique(ids):
            on = ids == k
            lo, hi = q[on].min(0), q[on].max(0)
            got[on] = len(boxes)
            q[on] -= lo
            boxes.append(tuple(hi - lo))
        flat.append(q)
        which.append(got)
    return boxes, flat, which


def finer(P, T, X, arms):
    """The body with every triangle that cloth can lie on cut in four: the skin's own are 2 cm wide, too coarse for a neckline."""
    use = (X[T][:, :, 0] < 5).all(1)
    t = T[use]
    e = np.sort(np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]), axis=1)
    pairs, at = np.unique(e, axis=0, return_inverse=True)
    m = len(P) + at.ravel().reshape(3, -1)
    a, b, c = t.T
    new = np.concatenate([np.stack(q, 1) for q in ((a, m[0], m[2]), (m[0], b, m[1]), (m[2], m[1], c), (m[0], m[1], m[2]))])
    mid = lambda v: np.concatenate([v, (v[pairs[:, 0]] + v[pairs[:, 1]]) / 2])
    return mid(P), new, mid(X), np.concatenate([arms, arms[pairs].all(1)])


def build(P, T, J, arms=None, uv=None, name="CropTee", notes=False):
    import cuts
    cut = cuts.CUTS[name]
    sex, seed = cut["sex"], sum(map(ord, name))
    P, T = np.asarray(P, float), np.asarray(T)
    P, T, X, arms = finer(P, T, on_plain(uv, sex), np.asarray(arms, bool))
    here = Body(P, T, J, arms, X, sex)
    J0 = here.J0
    flat_body = X.copy()
    there = Body(flat_body, T, J0, arms, X, sex)
    make = {"cut": cut_part, "skirt": skirt_part, "strap": strap_part}

    def made(body):
        got = {}
        for i, s in sorted(enumerate(cut["parts"]), key=lambda q: q[1]["kind"] == "skirt"):
            got[i] = make[s["kind"]](body, s, seed + i)
            if s["kind"] == "cut":
                body.worn = np.concatenate([body.worn, got[i]["p"][got[i]["arm"] < .5]])
        return [got[i] for i in range(len(got))]
    # The sheet is laid out on the plain body, so it is the same for all.
    parts, base = made(here), made(there)
    boxes, flat, which = assemble(base, cut["parts"], J0, sex)
    at, side = pack(boxes)
    p, f, tc, own, weights, info, start = [], [], [], [], {}, [], 0
    total = sum(len(q["p"]) for q in parts)
    for i, (part, plain_part) in enumerate(zip(parts, base)):
        assert len(part["p"]) == len(plain_part["p"]), (name, i, len(part["p"]), len(plain_part["p"]))
        corner = np.array([at[k] for k in range(len(boxes))])[which[i]]
        tc.append((flat[i] + corner) / side)
        p.append(part["p"])
        f.append(part["f"] + start)
        own.append(part["own"])
        for b, w in part["weights"].items():
            weights.setdefault(b, np.zeros(total))[start:start + len(w)] = w
        info.append((plain_part, start))
        start += len(part["p"])
    out = {"p": np.concatenate(p), "f": [tuple(q) for q in np.concatenate(f).tolist()], "uv": np.concatenate(tc), "own": np.concatenate(own), "weights": weights,
           "hang": np.zeros(total)}
    if notes:
        out.update(parts=info, side=side)
    return out


def measure(fit, sex):
    """plain_<sex>.json from a build_check.py fit (npz): each point of the skin's picture and where it lies."""
    d = np.load(fit)
    meta = json.loads(d["meta"].tobytes().decode())
    p, tri, uv = d["body/base"], d["body/tris"], d["body/tri_uv"]
    low, high = (.05, 1.37) if sex == "f" else (.05, 1.56)
    wide = .40 if sex == "f" else .46
    names = meta["bones"]
    main = d["body/bones"][np.arange(len(p)), d["body/weights"].argmax(1)]
    armed = np.array([names[i].startswith(ARMS) for i in main])
    rows, tris = {}, []
    use = (p[:, 2] > low) & (p[:, 2] < high) & (np.abs(p[:, 0]) < wide)
    for t, c in zip(tri, np.round(uv * KEY).astype(int)):
        ids = [rows.setdefault((int(q[0]), int(q[1]), *np.round(p[i] * 1000).astype(int).tolist()), (len(rows), bool(armed[i])))[0] for i, q in zip(t, c) if use[i]]
        if len(ids) == 3:
            tris.append(ids)
    joints = {b: np.round(d["heads"][i], 4).tolist() for i, b in enumerate(meta["bones"]) if b in ("pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "thigh_l",
                                                                                               "calf_l", "foot_l", "upperarm_l", "lowerarm_l", "hand_l")}
    with open(os.path.join(HERE, "plain_%s.json" % sex), "w", encoding="utf-8") as f:
        json.dump({"comment": "The plain body for tools/clothes/shape.py: u, v (x 20000) on the skin's picture and x, y, z (mm) there; written by shape.py measure.",
                   "joints": joints, "points": list(rows), "arms": [int(a) for _, a in rows.values()], "tris": tris}, f, separators=(",", ":"))
        f.write("\n")
    print(sex, len(rows), "points")


if __name__ == "__main__":
    measure(sys.argv[2], sys.argv[3])
