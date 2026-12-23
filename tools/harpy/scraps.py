"""The feral harpies' clothes: scraps of hide and rough cloth tied on with sinew cord, hung with bone and feathers.

Not a finished garment but a rule that makes one on any body (docs/design/harpies.md "Scraps"): it measures the body, lays bands
and flaps of hide round it a few millimetres off the skin, and hangs the rest on them. Every body gives the same points in the same
order, so the garment pipeline (tools/makehuman/mh_garments.py) turns its slider bodies into morphs like any other garment's.

    build(points, tris, joints)   numpy only: the garment as {"p", "f" (quads and triangles), "uv", "hang"}
    paint(folder, scans)          its colour and normal sheets, from real scans (see SCANS)

Metres, z up, the body faces -y, its left is +x.
"""
import json
import math
import os

import numpy as np

SHEET = 2048
MM = 0.62                      # millimetres of cloth to a pixel of the sheet
SEED = 5
BREECH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "breech_skin.json")

# Every piece's own place on the sheet: name -> (width m, height m, what it is made of). Packed in rows by `places`.
PIECES = {
    "wrap": (0.92, 0.19, "hide"), "band": (0.92, 0.185, "tan"), "strip": (0.96, 0.055, "cloth"),
    "under": (0.62, 0.30, "cloth"),
    "flap0": (0.20, 0.36, "tan"), "flap1": (0.17, 0.27, "hide"), "flap2": (0.19, 0.24, "tan"), "flap3": (0.22, 0.33, "hide"),
    "flap4": (0.19, 0.25, "cloth"), "flap5": (0.16, 0.28, "tan"), "flap6": (0.13, 0.30, "cloth"),
    "cord": (0.30, 0.03, "cord"), "bone": (0.10, 0.05, "bone"), "feather": (0.17, 0.05, "feather"), "feather2": (0.17, 0.05, "feather2"),
    "fur": (0.05, 0.03, "fur"),
}


def places():
    """Where each piece lies on the sheet: name -> (x, y, w, h) in pixels."""
    out, x, y, row = {}, 6, 6, 0
    for name, (w, h, _) in sorted(PIECES.items(), key=lambda i: (-i[1][1], i[0])):
        pw, ph = int(w * 1000 / MM), int(h * 1000 / MM)
        if x + pw + 6 > SHEET:
            x, y, row = 6, y + row + 8, 0
        assert x + pw <= SHEET and y + ph <= SHEET, (name, x, y, pw, ph)
        out[name] = (x, y, pw, ph)
        x, row = x + pw + 8, max(row, ph)
    return out


# ---- noise ------------------------------------------------------------------------------------------------------------------
def rough(seed, x, scale):
    """Smooth noise along a line, -1 to 1."""
    r = np.random.default_rng(seed).uniform(-1, 1, 512)
    t = np.asarray(x, float) / scale + 200.0
    i = np.floor(t).astype(int)
    f = t - i
    f = f * f * (3 - 2 * f)
    return r[i % 512] * (1 - f) + r[(i + 1) % 512] * f


def torn(seed, x):
    """The edge of a torn hide, metres: waves, small nicks and now and then a deep tear."""
    e = 0.010 * rough(seed, x, 0.055) + 0.0045 * rough(seed + 1, x, 0.017) + 0.0016 * rough(seed + 2, x, 0.0065)
    return e + 0.028 * np.clip(rough(seed + 3, x, 0.013) - 0.80, 0, 1) / 0.2


# ---- the body, measured ------------------------------------------------------------------------------------------------------
def spread(P, T, step=0.006):
    """Points all over the skin, no further apart than about `step`."""
    A = P[T]
    n = np.clip(np.ceil(np.linalg.norm(A - np.roll(A, 1, 1), axis=2).max(1) / step), 1, 12).astype(int)
    out = [P[np.unique(T)]]
    for k in np.unique(n):
        ij = np.array([(i / k, j / k) for i in range(k + 1) for j in range(k + 1 - i)])
        w = np.stack([1 - ij.sum(1), ij[:, 0], ij[:, 1]], 1)
        out.append(np.einsum("wk,tkd->twd", w, A[n == k]).reshape(-1, 3))
    return np.concatenate(out)


def hull(q):
    q = q[np.lexsort((q[:, 1], q[:, 0]))]

    def half(it):
        h = []
        for p in it:
            while len(h) > 1 and (h[-1][0] - h[-2][0]) * (p[1] - h[-2][1]) - (h[-1][1] - h[-2][1]) * (p[0] - h[-2][0]) <= 0:
                h.pop()
            h.append(p)
        return h[:-1]
    return np.array(half(q) + half(q[::-1]))


class Trunk:
    """The body's outline at every height, seen from its own middle: how far out cloth pulled round it lies."""

    def __init__(self, D, z0, z1, taut, step=0.006, angles=180):
        self.z = np.arange(z0, z1 + step, step)
        self.a = np.linspace(-math.pi, math.pi, angles + 1)
        d = np.stack([np.sin(self.a), -np.cos(self.a)], 1)          # angle 0 is the front, + toward its left
        self.c = np.zeros((len(self.z), 2))
        self.r = np.zeros((len(self.z), len(self.a)))
        for i, z in enumerate(self.z):
            q = D[np.abs(D[:, 2] - z) < step * 0.9][:, :2]
            c = (q.max(0) + q.min(0)) / 2
            h = hull(q) - c
            e = np.roll(h, -1, 0) - h
            n = np.stack([e[:, 1], -e[:, 0]], 1)
            nd = n @ d.T
            t = np.where(nd > 1e-12, (n * h).sum(1)[:, None] / np.maximum(nd, 1e-12), 9.0).min(0)
            rel = q - c
            b = np.clip(((np.arctan2(rel[:, 0], -rel[:, 1]) + math.pi) / (2 * math.pi) * angles).round().astype(int), 0, angles)
            own = np.zeros(angles + 1)
            np.maximum.at(own, b, np.linalg.norm(rel, axis=1))
            own[0] = own[-1] = max(own[0], own[-1])
            own = np.where(own > 0, own, t * 0.97)
            self.c[i] = c
            self.r[i] = np.maximum(own, own + (t - own) * taut)
        k = np.array([1, 4, 6, 4, 1]) / 16.0
        for _ in range(3):
            pad = np.pad(self.c, ((2, 2), (0, 0)), "edge")
            self.c = np.stack([np.convolve(pad[:, j], k, "valid") for j in (0, 1)], 1)
            pad = np.pad(self.r, ((2, 2), (0, 0)), "edge")
            soft = np.stack([np.convolve(pad[:, j], k, "valid") for j in range(self.r.shape[1])], 1)
            ring = np.concatenate([soft[:, -3:-1], soft, soft[:, 1:3]], 1)
            soft = np.stack([np.convolve(row, k, "valid") for row in ring])
            self.r = np.maximum(soft, self.r - 0.0015)

    def hang(self):
        """What hangs falls straight from the widest place above it."""
        for i in range(len(self.z) - 2, -1, -1):
            self.r[i] = np.maximum(self.r[i], self.r[i + 1] - 0.0012)
            self.c[i] = self.c[i + 1] * 0.75 + self.c[i] * 0.25
        return self

    def at(self, a, z, off):
        fa = (np.mod(a + math.pi, 2 * math.pi)) / (2 * math.pi) * (len(self.a) - 1)
        fz = np.clip((z - self.z[0]) / (self.z[1] - self.z[0]), 0, len(self.z) - 1.001)
        ia, iz = np.floor(fa).astype(int) % (len(self.a) - 1), np.floor(fz).astype(int)
        wa, wz = fa - np.floor(fa), fz - iz
        r = ((self.r[iz, ia] * (1 - wa) + self.r[iz, ia + 1] * wa) * (1 - wz) +
             (self.r[iz + 1, ia] * (1 - wa) + self.r[iz + 1, ia + 1] * wa) * wz) + off
        c = self.c[iz] * (1 - wz)[..., None] + self.c[iz + 1] * wz[..., None]
        return np.stack([c[..., 0] + np.sin(a) * r, c[..., 1] - np.cos(a) * r, np.broadcast_to(z, r.shape)], -1)

    def round_at(self, z):
        i = int(np.clip(round((z - self.z[0]) / (self.z[1] - self.z[0])), 0, len(self.z) - 1))
        p = np.stack([np.sin(self.a) * self.r[i], -np.cos(self.a) * self.r[i]], 1)
        return float(np.linalg.norm(np.diff(p, axis=0), axis=1).sum())


# ---- pieces -----------------------------------------------------------------------------------------------------------------
class Cloth:
    def __init__(self):
        self.p, self.f, self.uv, self.hang, self.n, self.where = [], [], [], [], 0, places()

    def add(self, p, f, uv, hang):
        self.p.append(np.asarray(p, float).reshape(-1, 3))
        self.uv.append(np.asarray(uv, float).reshape(-1, 2))
        self.f += [tuple(int(i) + self.n for i in q) for q in f]
        self.hang.append(np.broadcast_to(np.asarray(hang, float), (len(self.p[-1]),)).copy())
        self.n += len(self.p[-1])

    def sheet(self, name, u, v):
        x, y, w, h = self.where[name]
        return np.stack([(x + 2 + np.asarray(u) * (w - 4)) / SHEET, 1 - (y + 2 + np.asarray(v) * (h - 4)) / SHEET], -1)

    def slab(self, P, uv, thick, hang=0.0):
        """A grid of points (rows, columns) made a thing with two sides and an edge. The outside is the way P's rows x columns turn."""
        m, n = P.shape[:2]
        dv, du = np.gradient(P, axis=(0, 1))
        N = np.cross(du, dv)
        N /= np.maximum(np.linalg.norm(N, axis=-1, keepdims=True), 1e-9)
        edge = np.minimum(np.minimum(np.arange(m), np.arange(m)[::-1])[:, None], np.minimum(np.arange(n), np.arange(n)[::-1])[None])
        t = thick * np.where(edge == 0, 0.55, 1.0)[..., None]
        front, back = P + N * t * 0.5, P - N * t * 0.5
        k = lambda i, j: i * n + j
        o = m * n
        f = [(k(i, j), k(i + 1, j), k(i + 1, j + 1), k(i, j + 1)) for i in range(m - 1) for j in range(n - 1)]
        f += [(o + k(i, j), o + k(i, j + 1), o + k(i + 1, j + 1), o + k(i + 1, j)) for i in range(m - 1) for j in range(n - 1)]
        rim = [k(0, j) for j in range(n)] + [k(i, n - 1) for i in range(1, m)] + [k(m - 1, j) for j in range(n - 2, -1, -1)] + \
              [k(i, 0) for i in range(m - 2, 0, -1)]
        f += [(a, b, o + b, o + a) for a, b in zip(rim, rim[1:] + rim[:1])]
        h = np.broadcast_to(hang, (m, n)).ravel() if np.ndim(hang) else hang
        self.add(np.concatenate([front.reshape(-1, 3), back.reshape(-1, 3)]), f, np.concatenate([uv.reshape(-1, 2)] * 2),
                 np.concatenate([h, h]) if np.ndim(h) else h)
        return N

    def tube(self, path, radius, name="cord", sides=6, hang=0.0, around=0.03):
        path = np.asarray(path, float)
        n = len(path)
        t = np.gradient(path, axis=0)
        t /= np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-9)
        up = np.where(np.abs(t[:, 2:3]) > 0.9, [[1.0, 0, 0]], [[0, 0, 1.0]])
        a = np.cross(t, up)
        a /= np.maximum(np.linalg.norm(a, axis=1, keepdims=True), 1e-9)
        b = np.cross(t, a)
        g = np.linspace(0, 2 * math.pi, sides, endpoint=False)
        r = np.broadcast_to(np.asarray(radius, float), (n,))[:, None, None]
        P = path[:, None] + (a[:, None] * np.cos(g)[None, :, None] + b[:, None] * np.sin(g)[None, :, None]) * r
        s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))]
        w = PIECES[name][0]
        u = np.abs(np.mod(s / w, 2.0) - 1.0)
        uv = self.sheet(name, np.repeat(u[:, None], sides, 1), np.repeat(np.abs(np.linspace(-1, 1, sides))[None], n, 0) * min(1.0, around / 0.03))
        f = [(i * sides + j, i * sides + (j + 1) % sides, (i + 1) * sides + (j + 1) % sides, (i + 1) * sides + j) for i in range(n - 1) for j in range(sides)]
        f += [tuple(range(sides))[::-1], tuple((n - 1) * sides + j for j in range(sides))]
        self.add(P, f, uv, hang)

    def feather(self, root, down, out, length, width, name, hang):
        """A real feather's outline: a bare quill, the vane widest past the middle, split here and there."""
        n = 14
        t = np.linspace(0, 1, n)
        side = np.cross(down, out)
        side /= np.linalg.norm(side)
        w = width * np.sin(np.clip(t * 1.08 - 0.06, 0, 1) ** 0.8 * math.pi) ** 0.62 + 0.0006
        w *= 1 + 0.16 * rough(int(length * 1e5) + 9, t, 0.09)
        mid = root + down * (t * length)[:, None] + out * (np.sin(t * 2.2) * length * 0.10)[:, None]
        P = np.stack([mid - side * w[:, None] + out * 0.0016, mid - side * w[:, None] * 0.45, mid + out * 0.0012, mid + side * w[:, None] * 0.55,
                      mid + side * w[:, None] * 1.1 + out * 0.0016], 1)
        uv = self.sheet(name, np.repeat(t[:, None], 5, 1), np.repeat(np.array([0, 0.28, 0.5, 0.74, 1.0])[None], n, 0))
        self.slab(P, uv, 0.0007, hang)
        self.tube(mid + out * 0.0011, 0.0011 * (1.1 - t), "bone", 4, hang)

    def bone(self, a, b, r, hang, kind=0):
        """A small bone: knuckles at the ends, a thin waist."""
        t = np.linspace(0, 1, 12)
        prof = (0.62 + 0.75 * np.exp(-((t - 0.07) / 0.09) ** 2) + 0.65 * np.exp(-((t - 0.93) / 0.09) ** 2)) if kind == 0 else 1.25 * (1 - t) ** 0.7 + 0.05
        prof[0] *= 0.55
        prof[-1] *= 0.55
        bend = np.cross(b - a, [0.3, 0.2, 1.0])
        bend /= max(np.linalg.norm(bend), 1e-9)
        path = a + (b - a) * t[:, None] + bend * (np.sin(t * math.pi) * np.linalg.norm(b - a) * (0.05 if kind == 0 else 0.16))[:, None]
        self.tube(path, r * prof, "bone", 8, hang)

    def fur(self, P, N, along, count, length, seed, hang):
        """Tufts of the coat left on along an edge: thin blades, leaning, no two alike. P, N: (n, 3) along the edge."""
        rng = np.random.default_rng(seed)
        i = np.sort(rng.uniform(0, len(P) - 1.001, count))
        k = i.astype(int)
        w = (i - k)[:, None]
        root = P[k] * (1 - w) + P[k + 1] * w + N[k] * rng.uniform(-0.001, 0.0025, (count, 1))
        lean = N[k] * rng.uniform(0.25, 1.1, (count, 1)) + along * rng.uniform(0.5, 1.1, (count, 1)) + rng.normal(0, 0.28, (count, 3))
        lean /= np.linalg.norm(lean, axis=1, keepdims=True)
        L = length * rng.uniform(0.45, 1.15, count)[:, None]
        s = np.cross(lean, N[k] + rng.normal(0, 0.3, (count, 3)))
        s /= np.maximum(np.linalg.norm(s, axis=1, keepdims=True), 1e-9)
        wide = rng.uniform(0.0007, 0.0014, (count, 1))
        mid = root + lean * L * 0.55 + N[k] * L * 0.10
        tip = root + lean * L - along * L * 0.28
        V = np.stack([root - s * wide, root + s * wide, mid + s * wide * 0.7, mid - s * wide * 0.7, tip], 1)
        o = np.arange(count)[:, None] * 5
        f = [tuple(q) for q in (o + [0, 1, 2, 3])] + [tuple(q) for q in (o + [3, 2, 4])]
        c = rng.uniform(0, 1, (count, 1))
        uv = self.sheet("fur", np.repeat(c, 5, 1), np.repeat(np.array([[0, 0, 0.55, 0.55, 1.0]]), count, 0))
        self.add(V, f, uv, hang)


def near(P, q, k=1):
    d = ((P - q) ** 2).sum(1)
    return np.argsort(d)[:k]


def build(P, T, J, arms=None, uv=None):
    """P (n, 3) skin points, T triangles, J joints by the game's bone names, arms: points of the arms and hands to leave out,
    uv (n, 2): each point's place on the skin's picture, which is the same on every body."""
    P = np.asarray(P, float)
    T = np.asarray(T)
    if arms is not None:
        T = T[~np.asarray(arms)[T].any(1)]
    used = np.unique(T)
    D = spread(P, T)
    trunk = P[used]
    C = Cloth()
    rng = np.random.default_rng(SEED)
    chest, neck, hip = J["spine_03"], J["neck_01"], J["thigh_l"]
    front = trunk[(np.abs(trunk[:, 0]) < 0.16) & (trunk[:, 2] > chest[2]) & (trunk[:, 2] < neck[2] - 0.05)]
    w = np.exp((front[:, 1].min() - front[:, 1]) / 0.004)
    bust = float((front[:, 2] * w).sum() / w.sum())                      # the height of the fullest part
    tipx = float((np.abs(front[:, 0]) * w).sum() / w.sum())

    # ---- the chest: a hide wrapped round, a second laid over it, a strip of cloth holding both, cords up round the neck
    top = Trunk(D, bust - 0.17, bust + 0.13, 0.62)
    nu, nv = 150, 18
    a = np.linspace(-math.pi, math.pi, nu)
    v = np.linspace(0, 1, nv)[:, None]
    behind = (1 - np.cos(a)) / 2                                         # 0 in front, 1 at the back
    arc = a / (2 * math.pi) * top.round_at(bust)
    up = bust + 0.056 - 0.050 * behind ** 1.5 - 0.016 * np.exp(-(a / 0.17) ** 2)
    lo = bust - 0.092 + 0.022 * behind
    z = up * (1 - v) + lo * v + 0.6 * torn(11, arc) * (1 - v) ** 7 + torn(21, arc) * v ** 7
    crease = 0.0022 * rough(31, arc + 0.25 * v, 0.028) * np.sin(v * math.pi) + 0.0016 * rough(32, arc - 0.6 * v, 0.045)
    W = top.at(np.broadcast_to(a, z.shape), z, 0.0052 + crease)
    N = C.slab(W[:, ::-1][:, ::-1], C.sheet("wrap", np.broadcast_to((a + math.pi) / (2 * math.pi), z.shape), np.broadcast_to(v, z.shape)), 0.0026)
    C.fur(W[0], N[0], np.array([0, 0, 1.0]), 620, 0.017, 41, 0.0)
    # The one over it covers the front and one side, cut askew, and ends in a fringe.
    n2 = 96
    a2 = np.linspace(-1.75, 2.35, n2)
    arc2 = a2 * 0.13
    up2 = bust + 0.040 + 0.016 * np.sin(a2 * 0.9 + 0.5) - 0.020 * np.exp(-((a2 - 0.02) / 0.15) ** 2) - 0.032 * np.clip(np.abs(a2) - 1.2, 0, 2)
    lo2 = bust - 0.088 - 0.022 * np.sin(a2 * 0.8 - 0.3) + 0.018 * np.clip(np.abs(a2) - 1.3, 0, 2)
    z2 = up2 * (1 - v) + lo2 * v + 0.7 * torn(51, arc2) * (1 - v) ** 7 + torn(52, arc2) * v ** 7
    off2 = 0.0098 + 0.0024 * rough(53, arc2 + 0.3 * v, 0.03) * np.sin(v * math.pi) + 0.0025 * v ** 3
    B = top.at(np.broadcast_to(a2, z2.shape), z2, off2)
    N2 = C.slab(B, C.sheet("band", np.broadcast_to((a2 + 1.75) / 4.1 * 0.62, z2.shape), np.broadcast_to(v, z2.shape)), 0.0030)
    fringe(C, B[-1], N2[-1], "band", 0.62, 1.0, 58, 0.045, 61)
    # Sinew stitches where it is sewn to itself down the side.
    for i in range(7):
        zz = float(up2[6] - 0.012 - i * 0.017)
        ang = np.linspace(-1.60, -1.42, 5)
        C.tube(top.at(ang, np.full(5, zz) + np.linspace(0, 0.008, 5), 0.0135 + 0.0030 * np.sin(np.linspace(0, math.pi, 5))), 0.0011, sides=5)
    # Cloth under the bust, wound round once and a half and tucked.
    a3 = np.linspace(-math.pi, math.pi, 128)
    v3 = np.linspace(0, 1, 6)[:, None]
    mid3 = bust - 0.083 + 0.010 * np.sin(a3 + 0.8)
    z3 = mid3 + (0.5 - v3) * (0.040 + 0.006 * rough(71, a3, 0.4)) + 0.25 * torn(72 + 5, a3 * 0.13) * (2 * v3 - 1)
    S = top.at(np.broadcast_to(a3, z3.shape), z3, 0.0138 + 0.0018 * np.sin(v3 * math.pi * 3 + rough(73, a3, 0.5) * 2))
    C.slab(S, C.sheet("strip", np.broadcast_to((a3 + math.pi) / (2 * math.pi), z3.shape), np.broadcast_to(v3, z3.shape)), 0.0022)

    # Cords from the band up over the collar bones and round the neck; no strap crosses the back, where the wings are.
    for s in (1, -1):
        for k in range(2):
            x0 = s * (tipx * 0.92 + k * 0.012)
            start = top.at(np.array([math.atan2(x0, 0.10)]), np.array([bust + 0.042]), 0.010)[0]
            over = np.array([s * (0.048 + 0.007 * k), neck[1] + 0.004, neck[2] + 0.030])
            nape = np.array([0.0, neck[1] + 0.075, neck[2] + 0.045 + 0.006 * k])
            t = np.linspace(0, 1, 26)[:, None]
            line = np.where(t < 0.62, start + (over - start) * (t / 0.62), over + (nape - over) * ((t - 0.62) / 0.38))
            C.tube(on_skin(D, line, neck, 0.0040 + 0.0012 * k, fixed=1), 0.0021)
    # What hangs at the breast: a claw between two small bones, and feathers.
    mid = top.at(np.array([0.0]), np.array([bust - 0.012]), 0.016)[0]
    for i, (dx, l, kind) in enumerate(((-0.022, 0.030, 0), (0.0, 0.046, 1), (0.022, 0.032, 0))):
        a0 = mid + np.array([dx, 0.002 * abs(i - 1), 0.012 - 0.004 * (i == 1)])
        C.tube(np.stack([a0 + [0, 0.004, 0.014], a0 + [0, 0, 0.004], a0]), 0.0011, sides=5)
        C.bone(a0, a0 + np.array([dx * 0.12, -0.001, -l]), 0.0052 if kind else 0.0042, 0.0, kind)

    # ---- the hips: a cord, a breech cloth close to the skin, flaps of hide and cloth hung over it
    crotch, belt = hip_heights(trunk, J)
    breech(C, P, T, crotch, belt, hip, uv)
    low = Trunk(D, crotch - 0.24, belt + 0.03, 1.0).hang()
    ga = np.linspace(-math.pi, math.pi, 160)
    tilt = lambda g: belt + 0.012 * np.cos(g) - 0.004 * np.sin(g)
    for k in range(3):
        wind = ga * 26 + k * 2 * math.pi / 3
        C.tube(low.at(ga, tilt(ga) + 0.0032 * np.sin(wind), 0.0150 + 0.0032 * np.cos(wind)), 0.0030, sides=6)
    flaps = (("flap3", math.pi, 0.60, 0.29, 2, 81), ("flap1", 1.28, 0.62, 0.20, 1, 82), ("flap5", -1.32, 0.60, 0.21, 1, 83),
             ("flap2", 2.16, 0.56, 0.20, 2, 84), ("flap4", -2.20, 0.58, 0.19, 2, 85), ("flap6", 0.62, 0.42, 0.235, 2, 86),
             ("flap0", -0.10, 0.62, 0.285, 3, 87))
    for name, at, half, long, layer, seed in flaps:
        m, n = 30, 20
        fv = np.linspace(0, 1, m)[:, None]
        s = np.linspace(-1, 1, n)
        width = half * (1 - 0.10 * fv + 0.10 * rough(seed, fv[:, 0], 0.4)[:, None])
        wob = torn(seed + 7, fv[:, 0] * long)[:, None] * 5.0
        aa = at + s * width + np.where(s > 0, wob, -torn(seed + 8, fv[:, 0] * long)[:, None] * 5.0) * np.abs(s) ** 6
        reach = long * (1 - 0.22 * np.abs(s) ** 2.2) + 0.012 * rough(seed + 6, s, 0.5)
        zz = tilt(aa) + 0.014 - fv * reach - 1.5 * torn(seed + 5, s * half * 0.15) * fv ** 7
        fold = (0.0035 + 0.011 * fv) * rough(seed + 3, s * half * 2.2 + 0.2 * fv, 0.30) + 0.012 * fv ** 2 * (0.4 + 0.6 * np.abs(s))
        F = low.at(aa, zz, 0.0062 + 0.0036 * layer + np.maximum(fold, -0.002))
        hang = np.broadcast_to(np.clip((fv * long - 0.02) / 0.16, 0, 1), F.shape[:2])
        NF = C.slab(F, C.sheet(name, np.broadcast_to((s + 1) / 2, F.shape[:2]), np.broadcast_to(fv, F.shape[:2])), 0.0030, hang)
        if name in ("flap0", "flap1", "flap3"):
            fringe(C, F[-1], NF[-1], name, 0.0, 1.0, 26, 0.040, seed + 20, hang=1.0)
        if name in ("flap0", "flap2", "flap5"):
            C.fur(F[0], NF[0], np.array([0, 0, 1.0]), 170, 0.018, seed + 30, 0.0)
        # Two thongs through the hide, over the cord.
        for q in (-0.55, 0.55):
            g = np.full(7, at + q * half)
            t = np.linspace(-1, 1, 7)
            C.tube(low.at(g + 0.02 * t, tilt(g) + 0.013 * t, 0.0190 + 0.0036 * layer * 0.3 + 0.0035 * (1 - t * t)), 0.0015, sides=5)
    # Strung on the cord: bones, and feathers at the hip.
    for i, g in enumerate((0.95, 1.08, 1.70, -0.82, -0.94, -1.80, -1.92)):
        root = low.at(np.array([g]), np.array([tilt(g) - 0.004]), 0.024)[0]
        out = np.array([math.sin(g), -math.cos(g), 0.0])
        l = 0.034 + 0.020 * rng.random()
        C.tube(np.stack([root + [0, 0, 0.010], root + out * 0.003, root + [0, 0, -0.008]]), 0.0011, sides=5, hang=0.15)
        C.bone(root + [0, 0, -0.008], root + out * 0.004 + np.array([0.004 * rng.normal(), 0, -0.008 - l]), 0.0046, 0.35, i % 3 == 2)
    for i, g in enumerate((1.02, 1.16, 1.32, 1.46, -0.70, -1.06, -1.16)):
        root = low.at(np.array([g]), np.array([tilt(g) - 0.012]), 0.027 + 0.003 * (i % 2))[0]
        out = np.array([math.sin(g), -math.cos(g), 0.0])
        l = 0.100 + 0.055 * rng.random()
        down = np.array([0.14 * rng.normal(), 0.10 * rng.normal(), -1.0]) + out * 0.10
        C.tube(np.stack([root + [0, 0, 0.018], root + out * 0.002 + [0, 0, 0.006], root]), 0.0012, sides=5, hang=0.2)
        C.feather(root, down / np.linalg.norm(down), out, l, 0.0115 + 0.003 * rng.random(), "feather" if i % 3 else "feather2", 0.45)
    p = np.concatenate(C.p)
    return {"p": p, "f": C.f, "uv": np.concatenate(C.uv), "hang": np.concatenate(C.hang)}


def on_skin(D, line, centre, off, fixed=0):
    """A cord pulled along the skin: each point put `off` above the nearest skin, then drawn taut."""
    q = line.copy()
    for _ in range(3):
        for i in range(fixed, len(q)):
            k = near(D, q[i], 24)
            c = D[k].mean(0)
            _, _, V = np.linalg.svd(D[k] - c)
            n = V[2] * np.sign(V[2] @ (c - np.array([0, centre[1] + 0.01, c[2] - 0.02])))
            q[i] = q[i] + n * (off - (q[i] - c) @ n)
        q[1:-1] = 0.5 * q[1:-1] + 0.25 * (q[:-2] + q[2:])
    return q


def fringe(C, E, N, name, u0, u1, count, length, seed, hang=0.0):
    """The hem cut into thongs."""
    rng = np.random.default_rng(seed)
    n = len(E)
    for i in range(count):
        c = (i + 0.5 + 0.3 * rng.uniform(-1, 1)) / count * (n - 1)
        half = 0.36 * (n - 1) / count
        a, b = np.clip([c - half, c + half], 0, n - 1.001)
        pick = lambda x, A: A[int(x)] * (1 - x % 1) + A[int(x) + 1] * (x % 1)
        A, B, nn = pick(a, E), pick(b, E), pick((a + b) / 2, N)
        l = length * rng.uniform(0.45, 1.1)
        t = np.linspace(0, 1, 6)
        sway = np.array([rng.normal(0, 0.10), rng.normal(0, 0.05), -1.0])
        tw = rng.normal(0, 0.5)
        mid = (A + B) / 2 + nn * 0.0004
        side = (B - A) / 2
        rows = []
        for q in t:
            s = side * (1 - 0.45 * q) * math.cos(tw * q) + nn * np.linalg.norm(side) * math.sin(tw * q)
            m = mid + sway * l * q + nn * (0.0012 + 0.004 * math.sin(q * 3) * rng.uniform(0.6, 1.0)) + np.array([0, 0, 0.004 * (1 - q)])
            rows.append([m - s, m, m + s])
        u = u0 + (u1 - u0) * (i + 0.5) / count
        uv = C.sheet(name, np.repeat(np.array([[u - 0.006, u, u + 0.006]]), 6, 0).clip(0, 1), np.repeat((0.80 + 0.2 * t)[:, None], 3, 1))
        C.slab(np.array(rows), uv, 0.0022, hang)


def breech_measured(P, T, crotch, belt):
    """Which triangles the breech cloth covers, found by height on this one body."""
    zc = P[T][:, :, 2]
    lim = lambda q: crotch - 0.012 + 0.62 * np.clip(np.abs(q[:, 0]) - 0.035, 0, 1)
    keep = (zc.min(1) > crotch - 0.05) & (zc.max(1) < belt - 0.012) & (np.abs(P[T][:, :, 0]).max(1) < 0.26)
    mid = P[T].mean(1)
    return keep & (mid[:, 2] > lim(mid))


def breech_by_skin(T, uv):
    """The same by place on the skin (BREECH, written by save_breech from the plain body): by height another body would take in
    other triangles, and the garment's points would no longer match from body to body. None if this isn't that skin."""
    if uv is None or not os.path.isfile(BREECH):
        return None
    with open(BREECH, encoding="utf-8") as f:
        want = {tuple(q) for q in json.load(f)["uv"]}
    has = np.array([tuple(q) in want for q in skin_places(uv)])
    if has.sum() < len(want):
        return None
    return has[T].all(1)


def skin_places(uv):
    return np.round(np.asarray(uv, float) * 20000).astype(int).tolist()


def save_breech(P, T, J, uv):
    """Writes BREECH from this body (run on the plain one, only after the cloth's cut has changed)."""
    P, T = np.asarray(P, float), np.asarray(T)
    trunk = P[np.unique(T)]
    crotch, belt = hip_heights(trunk, J)
    ids = np.unique(T[breech_measured(P, T, crotch, belt)])
    places = sorted(set(map(tuple, np.array(skin_places(uv))[ids].tolist())))
    with open(BREECH, "w", encoding="utf-8") as f:
        json.dump({"comment": "The points of the skin's picture (x 20000) under the scraps' breech cloth; written by tools/harpy/scraps.py save_breech.",
                   "uv": places}, f, separators=(",", ":"))
        f.write("\n")


def hip_heights(trunk, J):
    hip = J["thigh_l"]
    crotch = float(trunk[(np.abs(trunk[:, 0]) < 0.006) & (trunk[:, 2] > hip[2] - 0.16) & (trunk[:, 2] < hip[2] + 0.02)][:, 2].min())
    return crotch, hip[2] + 0.170 * (J["neck_01"][2] - hip[2])


def breech(C, P, T, crotch, belt, hip, uv=None):
    """Close to the skin under the flaps: the body's own surface between the legs, smoothed and drawn off it."""
    keep = breech_by_skin(T, uv)
    if keep is None:
        print("scraps: the breech cloth is measured on this body alone")
        keep = breech_measured(P, T, crotch, belt)
    F = T[keep]
    ids, F = np.unique(F, return_inverse=True)
    F = F.reshape(-1, 3)
    p = P[ids].copy()
    n = np.zeros_like(p)
    e = np.cross(p[F[:, 1]] - p[F[:, 0]], p[F[:, 2]] - p[F[:, 0]])
    for i in range(3):
        np.add.at(n, F[:, i], e)
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    E = np.unique(np.sort(np.concatenate([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]]), 1), axis=0, return_counts=True)
    rim = np.unique(E[0][E[1] == 1])
    deg = np.zeros(len(p))
    for i in (0, 1):
        np.add.at(deg, E[0][:, i], 1)
    q = p + n * 0.0035
    for _ in range(22):
        s = np.zeros_like(q)
        np.add.at(s, E[0][:, 0], q[E[0][:, 1]])
        np.add.at(s, E[0][:, 1], q[E[0][:, 0]])
        q = 0.45 * q + 0.55 * s / deg[:, None]
        short = 0.0028 - ((q - p) * n).sum(1)
        q += n * np.maximum(short, 0)[:, None]
    hem = np.zeros(len(p), bool)
    hem[rim] = True
    q[hem] = p[hem] + n[hem] * 0.0015
    a = np.arctan2(q[:, 0], -(q[:, 1] - hip[1]))
    uv = C.sheet("under", (a / (2 * math.pi) + 0.5).clip(0, 1), ((belt - q[:, 2]) / 0.30).clip(0, 1))
    C.add(q, [tuple(t) for t in F], uv, 0.0)


# ---- the sheets -------------------------------------------------------------------------------------------------------------
# Real scans, all CC0 (assets/manifest.json): the hide's grain, the cloth's weave, a darker leather.
SCANS = {"tan": ("fabric_leather_02", 1.0, (0.42, 0.0)), "hide": ("Leather030_1K-JPG", 0.75, (0.0, 0.0)), "cloth": ("hessian_380", 0.62, (0.0, 0.0))}


def paint(out, scans, seed=9):
    """out: folder for Scraps_BaseColor.jpg and Scraps_Normal.png. scans: folder with the scans' colour and normal pictures."""
    import os
    from PIL import Image

    def load(name, kind):
        for end in ({"c": ("_diff.jpg", "_Color.jpg"), "n": ("_nor_gl.jpg", "_NormalGL.jpg")}[kind]):
            for folder in ("", name.split("_1K")[0]):
                f = os.path.join(scans, folder, name + end)
                if os.path.isfile(f):
                    return np.asarray(Image.open(f).convert("RGB"), np.float32) / 255
        raise FileNotFoundError(name + " " + kind)

    def soft(a, r):
        a = np.asarray(a, np.float32)
        for axis in (0, 1, 0, 1):
            pad = np.pad(a, [(r + 1, r) if i == axis else (0, 0) for i in (0, 1)], "edge")
            s = np.cumsum(pad, axis, dtype=np.float64)
            n = a.shape[axis]
            a = ((np.take(s, range(2 * r + 1, 2 * r + 1 + n), axis) - np.take(s, range(0, n), axis)) / (2 * r + 1)).astype(np.float32)
        return a

    def cloud(h, w, size, s):
        g = np.random.default_rng(s).normal(0, 1, (int(h / size) + 4, int(w / size) + 4)).astype(np.float32)
        im = Image.fromarray(g, "F").resize((int(g.shape[1] * size), int(g.shape[0] * size)), Image.BICUBIC)
        return np.asarray(im, np.float32)[:h, :w]

    base = np.full((SHEET, SHEET, 3), 0.12, np.float32)
    height = np.zeros((SHEET, SHEET), np.float32)
    grain = np.zeros((SHEET, SHEET, 2), np.float32)
    rng = np.random.default_rng(seed)
    for idx, (name, (x, y, w, h)) in enumerate(sorted(places().items())):
        what = PIECES[name][2]
        yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
        to_edge = np.minimum(np.minimum(yy, h - 1 - yy), np.minimum(xx, w - 1 - xx)) * MM  # millimetres
        hgt = np.zeros((h, w), np.float32)
        gr = np.zeros((h, w, 2), np.float32)
        if what in SCANS:
            scan, metres, (sx, sy) = SCANS[what]
            c, n = load(scan, "c"), load(scan, "n")
            H, W = c.shape[:2]
            k = H / (metres * 1000 / MM)
            ox, oy = rng.uniform(0, 1, 2) * [W * (1 - sx), H]
            # Pieces cut every which way from the hide: a quarter turn now and then, never across the scan's own seam.
            span = W * (1 - sx) - 4
            u = ((xx * k + ox) % (2 * span))
            u = np.where(u > span, 2 * span - u, u) + W * sx + 2
            q = ((yy * k + oy) % H)
            iu, iv = u.astype(int).clip(0, W - 1), q.astype(int).clip(0, H - 1)
            col = c[iv, iu] ** 2.2
            gr = (n[iv, iu, :2] - 0.5) * 2
            grey = col.mean(2, keepdims=True)
            tone = {"tan": (0.122, 0.078, 0.050), "hide": (0.082, 0.050, 0.032), "cloth": (0.235, 0.175, 0.110)}[what]
            col = (col * 0.15 + grey * 0.85 * np.array([1.15, 0.95, 0.75], np.float32)) / max(float(grey.mean()), 1e-4) * np.array(tone, np.float32)
            col *= rng.uniform(0.82, 1.18) * np.array([1, rng.uniform(0.94, 1.05), rng.uniform(0.88, 1.08)], np.float32)
            # Uneven tanning, sweat and smoke; soft lighter bellies.
            col *= np.exp(0.20 * cloud(h, w, 90, idx * 7 + 1) + 0.12 * cloud(h, w, 26, idx * 7 + 2) + 0.05 * cloud(h, w, 7, idx * 7 + 3))[..., None]
            blot = np.clip(cloud(h, w, 60, idx * 7 + 4) - 0.9, 0, 1)[..., None]
            col = col * (1 - 0.45 * blot)
            if what != "cloth":
                rim = np.exp(-to_edge / 3.2)[..., None]
                dark = np.exp(-np.abs(to_edge - 7) / 6.0)[..., None]
                col = col * (1 - 0.42 * dark) * (1 - rim) + rim * np.array([0.30, 0.205, 0.125], np.float32) * (0.75 + 0.25 * cloud(h, w, 5, idx + 90)[..., None])
                hgt += 0.55 * np.exp(-((to_edge - 2.5) / 2.2) ** 2)
                # Folds and scratches the hide has kept, paler along the crest.
                fold = np.exp(-(cloud(h, w, 44, idx * 7 + 5) / 0.07) ** 2)
                fold *= np.clip(cloud(h, w, 70, idx * 7 + 6) + 0.2, 0, 1)
                hgt += 0.40 * fold
                col *= 1 + 0.35 * fold[..., None]
                # A running stitch of sinew near the top edge, each hole pulled a little open.
                run = np.arange(14, w - 14, 15)
                for i, sx0 in enumerate(run):
                    cy = int(17 + 2.5 * math.sin(sx0 * 0.02) + rng.normal(0, 0.8))
                    if h < 60:
                        continue
                    for e in (-5, 5):
                        d = np.hypot(xx[cy - 5:cy + 6, sx0 + e - 5:sx0 + e + 6] - sx0 - e, yy[cy - 5:cy + 6, sx0 + e - 5:sx0 + e + 6] - cy)
                        col[cy - 5:cy + 6, sx0 + e - 5:sx0 + e + 6] *= (1 - 0.75 * np.exp(-(d / 1.9) ** 2))[..., None]
                        hgt[cy - 5:cy + 6, sx0 + e - 5:sx0 + e + 6] -= 0.8 * np.exp(-(d / 2.0) ** 2)
                    if i % 2 == 0:
                        th = np.exp(-((yy[cy - 4:cy + 5, sx0 - 5:sx0 + 6] - cy) / 1.4) ** 4)[..., None]
                        col[cy - 4:cy + 5, sx0 - 5:sx0 + 6] = col[cy - 4:cy + 5, sx0 - 5:sx0 + 6] * (1 - th) + th * np.array([0.30, 0.225, 0.14], np.float32)
                        hgt[cy - 4:cy + 5, sx0 - 5:sx0 + 6] += 0.7 * th[..., 0]
            else:
                # The weave comes apart at the hem.
                loose = np.exp(-to_edge / 7.0) * (0.5 + 0.5 * np.sin(xx * 0.95 + 2 * cloud(h, w, 9, idx + 60)))
                col *= (1 - 0.35 * loose)[..., None]
                hgt += 0.5 * loose
            hgt += 0.12 * cloud(h, w, 30, idx * 7 + 8)
        elif what == "cord":
            tw = np.sin((xx * 0.30 + yy * 0.42)) * 0.5 + 0.5
            fib = cloud(h, w, 2.2, 31)
            col = (np.array([0.215, 0.150, 0.088], np.float32) * (0.55 + 0.6 * tw + 0.10 * fib)[..., None])
            hgt = 1.1 * tw + 0.15 * fib
        elif what == "bone":
            pores = np.clip(cloud(h, w, 2.5, 32) - 1.1, 0, 1)
            crack = np.exp(-(cloud(h, w, 16, 33) / 0.05) ** 2) * np.clip(cloud(h, w, 34, 34), 0, 1)
            end = np.clip(np.abs(xx / w - 0.5) * 2, 0, 1) ** 3
            col = np.array([0.60, 0.50, 0.35], np.float32) * (1 + 0.10 * cloud(h, w, 12, 35) - 0.55 * pores - 0.55 * crack - 0.38 * end)[..., None]
            hgt = -0.6 * pores - 0.6 * crack
        elif what.startswith("feather"):
            v = np.abs(yy / h - 0.5) * 2
            t = xx / w
            barb = np.sin((xx - v * 26) * 1.25) * 0.5 + 0.5
            barb *= 0.75 + 0.25 * cloud(h, w, 8, 36)
            main, tip = ((0.17, 0.030, 0.036), (0.022, 0.012, 0.014)) if what == "feather" else ((0.52, 0.45, 0.36), (0.10, 0.065, 0.045))
            mark = np.clip((t - 0.70 + 0.10 * v) * 9, 0, 1) + 0.55 * (np.sin(t * 34 + v * 1.6) > 0.72)
            mark = np.clip(soft(mark, 2), 0, 1)[..., None]
            col = (np.array(main, np.float32) * (1 - mark) + np.array(tip, np.float32) * mark) * (0.55 + 0.6 * barb)[..., None]
            quill = np.exp(-(v * h / 2 / 2.2) ** 2)[..., None]
            col = col * (1 - quill) + quill * np.array([0.42, 0.33, 0.22], np.float32)
            hgt = 0.6 * barb + 1.0 * quill[..., 0]
        else:  # fur: root to tip down, one hair colour to another across
            across = cloud(h, w, 6, 37)
            col = np.array([0.105, 0.062, 0.036], np.float32) * np.exp(0.45 * across[:1].repeat(h, 0))[..., None] * (0.55 + 1.5 * (yy / h) ** 1.5)[..., None]
            hgt = np.sin(xx * 2.2) * 0.4
        base[y:y + h, x:x + w] = col
        height[y:y + h, x:x + w] = hgt
        grain[y:y + h, x:x + w] = gr
        # The colour runs on past the edge, so far sizes don't pick up the sheet's ground.
        for i in range(1, 5):
            base[max(y - i, 0), x:x + w] = col[0]
            base[min(y + h - 1 + i, SHEET - 1), x:x + w] = col[-1]
            base[y:y + h, max(x - i, 0)] = col[:, 0]
            base[y:y + h, min(x + w - 1 + i, SHEET - 1)] = col[:, -1]
    gy, gx = np.gradient(height)
    nx, ny = grain[..., 0] * 1.25 - gx * 1.1, grain[..., 1] * 1.25 + gy * 1.1
    nz = np.ones_like(nx)
    ln = np.sqrt(nx * nx + ny * ny + nz)
    normal = np.stack([nx / ln, ny / ln, nz / ln], -1) * 0.5 + 0.5
    cavity = np.clip(1 + 0.30 * (height - soft(height, 4)), 0.55, 1.35)
    base = np.clip(base * cavity[..., None], 0, 1) ** (1 / 2.2)
    os.makedirs(out, exist_ok=True)
    Image.fromarray((base * 255).astype(np.uint8)).save(os.path.join(out, "Scraps_BaseColor.jpg"), quality=94, subsampling=0)
    Image.fromarray((normal * 255).astype(np.uint8)).save(os.path.join(out, "Scraps_Normal.png"))


if __name__ == "__main__":
    import sys
    paint(sys.argv[1], sys.argv[2])
