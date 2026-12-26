"""Armour that fits the game's own bodies (docs/design/imperial.md). Runs inside Blender, on top of tools/robots/kit.py.

A Body is one creator base dumped by body.py (kit frame: x forward, y left, z up, metres). A Field is how far the body reaches from an
axis at each height and angle, made convex and smooth so no muscle or fold shows through a plate. patch() cuts a plate out of a field:
a curved sheet with real thickness, a raised gold band inside its edge and a bead on the edge itself.
"""
import math
import os
import sys

import bmesh
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "robots"))
from kit import *  # noqa: E402,F401,F403
from kit import MI  # noqa: E402
from scipy import ndimage as nd  # noqa: E402


class Body:
    def __init__(self, path):
        d = np.load(path)
        self.v, self.tri, self.w = d["v"].astype(float), d["tri"], d["w"]
        self.bones = [str(b) for b in d["bones"]]
        self.parents = d["parents"]
        self.heads, self.tails = d["heads"].astype(float), d["tails"].astype(float)
        self.morphs, self.D = [str(m) for m in d["morphs"]], d["D"]
        self.main = self.w.argmax(1)
        self.height = self.v[:, 2].max()

    def bone(self, name):
        return self.heads[self.bones.index(name)]

    def faces(self, names):
        ids = [i for i, b in enumerate(self.bones) if any(b == n or (n.endswith("*") and b.startswith(n[:-1])) for n in names)]
        ok = np.isin(self.main, ids)
        return self.tri[ok[self.tri].all(1)]


class Field:
    """Reach of a set of body parts round an axis. up: along the axis; front: angle 0; left (angle 90) follows from them."""

    def __init__(self, body, names, o, up, front, h0, h1, nh=48, na=96, smooth=(1.6, 2.0), hull=True):
        self.o, self.up = np.array(o, float), np.array(up, float) / np.linalg.norm(up)
        f = np.array(front, float)
        f -= self.up * f.dot(self.up)
        self.f = f / np.linalg.norm(f)
        self.l = np.cross(self.up, self.f)
        self.h0, self.h1, self.nh, self.na = h0, h1, nh, na
        tree = BVHTree.FromPolygons([Vector(p) for p in body.v], [tuple(map(int, t)) for t in body.faces(names)])
        R = np.full((nh, na), np.nan)
        for i, h in enumerate(np.linspace(h0, h1, nh)):
            c = self.o + self.up * h
            for k in range(na):
                a = 2 * math.pi * k / na
                d = self.f * math.cos(a) + self.l * math.sin(a)
                hit = tree.ray_cast(Vector(c + d * 0.6), Vector(-d), 0.6)
                if hit[0] is not None:
                    R[i, k] = 0.6 - hit[3]
        # Holes (open ends of a limb) take the nearest height that has a value.
        for k in range(na):
            ok = np.flatnonzero(~np.isnan(R[:, k]))
            R[:, k] = np.interp(np.arange(nh), ok, R[ok, k]) if len(ok) else 0.05
        if hull:
            ang = 2 * math.pi * np.arange(na) / na
            for i in range(nh):
                p = np.stack([R[i] * np.cos(ang), R[i] * np.sin(ang)], 1)
                s = np.array([(p @ np.array([math.cos(t), math.sin(t)])).max() for t in ang])  # support function
                # the convex outline's reach in each direction: the nearest of its tangent lines
                R[i] = [min(s[j] / math.cos(ang[j] - t) for j in range(na) if math.cos(ang[j] - t) > 0.05) for t in ang]
        self.R = nd.gaussian_filter(R, smooth, mode=("nearest", "wrap"))

    def r(self, a, h):
        """a in degrees, h in metres along the axis."""
        i = (h - self.h0) / (self.h1 - self.h0) * (self.nh - 1)
        k = (a / 360.0 * self.na) % self.na
        i = min(max(i, 0.0), self.nh - 1.001)
        i0, k0 = int(i), int(k) % self.na
        k1 = (k0 + 1) % self.na
        fi, fk = i - i0, (k - k0) % 1.0
        R = self.R
        return (R[i0, k0] * (1 - fk) + R[i0, k1] * fk) * (1 - fi) + (R[i0 + 1, k0] * (1 - fk) + R[i0 + 1, k1] * fk) * fi

    def at(self, a, h, off=0.0):
        t = math.radians(a)
        return self.o + self.up * h + (self.f * math.cos(t) + self.l * math.sin(t)) * (self.r(a, h) + off)


class Surf:
    """A plate's outer face as a function of u, v (0 to 1), for things laid on it."""

    def __init__(self, fn, closed=False):
        self.raw, self.closed = fn, closed

    def fn(self, u, v):
        return self.raw(u if self.closed else min(max(u, 0.0), 1.0), min(max(v, 0.0), 1.0))

    def at(self, u, v, lift=0.0):
        p = np.array(self.fn(u, v))
        if not lift:
            return p
        return p + self.n(u, v) * lift

    def n(self, u, v):
        e = 0.004
        a = np.array(self.fn(u + e, v)) - np.array(self.fn(u - e, v))
        b = np.array(self.fn(u, v + e)) - np.array(self.fn(u, v - e))
        n = np.cross(a, b)
        return n / (np.linalg.norm(n) + 1e-12)

    def frame(self, u, v, lift=0.0, roll=0.0):
        """A matrix on the surface: z out, x along u (so text and emblems stand upright when v runs up)."""
        n = self.n(u, v)
        x = np.array(self.fn(u + .004, v)) - np.array(self.fn(u - .004, v))
        x -= n * x.dot(n)
        x /= np.linalg.norm(x)
        y = np.cross(n, x)
        p = self.at(u, v, lift)
        m = Matrix(((x[0], y[0], n[0], p[0]), (x[1], y[1], n[1], p[1]), (x[2], y[2], n[2], p[2]), (0, 0, 0, 1)))
        return m @ R("z", roll) if roll else m

    def metric(self, u=.5, v=.5):
        e = .02
        return (np.linalg.norm(np.array(self.fn(u + e, v)) - np.array(self.fn(u - e, v))) / (2 * e),
                np.linalg.norm(np.array(self.fn(u, v + e)) - np.array(self.fn(u, v - e))) / (2 * e))

    def flat(self, u0, v0, roll=0.0):
        """Local flat coordinates: (x, y) metres round a point to (u, v)."""
        mu, mv = self.metric(u0, v0)
        c, s = math.cos(math.radians(roll)), math.sin(math.radians(roll))
        return lambda x, y: (u0 + (c * x - s * y) / mu, v0 + (s * x + c * y) / mv)


def lerp(a, b, t):
    return a + (b - a) * t


def _c(x, t):
    return x(t) if callable(x) else x


def sheet(part, fn, nu, nv, th, mat="armour", edge=0.007, lift=0.0011, edgemat="brass", bead=0.0022, beadmat="brass", closed=False, back=None, sides=(1, 1, 1, 1), inside=None):
    """A plate from fn(u, v). edge: width of the raised band inside the rim; bead: radius of the rolled edge. sides: band and bead on u0, u1, v0, v1."""
    inside = back is not None if inside is None else inside  # a plate worn tight shows no inner face, so it has none
    s = Surf(fn, closed)
    mu = np.mean([s.metric(.5, v)[0] for v in (.1, .5, .9)])
    mv = np.mean([s.metric(u, .5)[1] for u in (.1, .5, .9)])

    def lines(n, size, lo, hi):
        base = list(np.linspace(0, 1, n + 1))
        if edge <= 0:
            return base, [0.0] * len(base)
        b = min(edge / size, .3)
        e = min(.0009 / size, .02)
        a0 = [0, b, b + e] if lo else [0]
        a1 = [1 - b - e, 1 - b, 1] if hi else [1]
        mid = [x for x in base if a0[-1] + .4 / n < x < a1[0] - .4 / n]
        us = a0 + mid + a1
        return us, [1.0 if (lo and x <= b + 1e-9) or (hi and x >= 1 - b - 1e-9) else 0.0 for x in us]
    U, bu = lines(nu, mu, sides[0] and not closed, sides[1] and not closed)
    V, bv = lines(nv, mv, sides[2], sides[3])
    if closed:
        U, bu = U[:-1], bu[:-1]
    bm = bmesh.new()
    out, inn = [], []
    for v, qv in zip(V, bv):
        ro, ri = [], []
        for u, qu in zip(U, bu):
            p, n = s.at(u, v), s.n(u, v)
            ro.append(bm.verts.new(p + n * (lift * max(qu, qv))))
            ri.append(bm.verts.new(p - n * th))
        out.append(ro)
        inn.append(ri)
    n = len(U)
    rng = range(n if closed else n - 1)
    for j in range(len(V) - 1):
        for i in rng:
            k = (i + 1) % n
            f = bm.faces.new((out[j][i], out[j][k], out[j + 1][k], out[j + 1][i]))
            band = (bu[i] and bu[k]) or (bv[j] and bv[j + 1])
            f.material_index = MI[edgemat if band else mat] + 100
            if inside:
                f = bm.faces.new((inn[j][i], inn[j + 1][i], inn[j + 1][k], inn[j][k]))
                f.material_index = MI[back or "frame"] + 100
    def wall(a, b, flip):
        for (p, q), (r_, t_) in zip(zip(a, a[1:]), zip(b, b[1:])):
            f = bm.faces.new((p, r_, t_, q) if flip else (p, q, t_, r_))
            f.material_index = MI[edgemat] + 100
    loop = (lambda r: r + r[:1]) if closed else (lambda r: r)
    wall(loop(out[0]), loop(inn[0]), True)
    wall(loop(out[-1]), loop(inn[-1]), False)
    if not closed:
        wall([r[0] for r in out], [r[0] for r in inn], False)
        wall([r[-1] for r in out], [r[-1] for r in inn], True)
    part.add(bm, None, mat)
    if bead > 0:
        def run(pts):
            part.add(tube(pts, bead, 5, 1), None, beadmat)
        k = -th * .4
        if closed:
            for v, on in ((0, sides[2]), (1, sides[3])):
                if on:
                    run([s.at(u, v) for u in list(U) + [0.0, U[1]]])
        elif all(sides):
            pts = [s.at(u, 0) for u in U] + [s.at(1, v) for v in V[1:]] + [s.at(u, 1) for u in U[::-1][1:]] + [s.at(0, v) for v in V[::-1][1:]]
            run(pts + [pts[1]])
        else:
            for on, pts in zip(sides, ([s.at(0, v) for v in V], [s.at(1, v) for v in V], [s.at(u, 0) for u in U], [s.at(u, 1) for u in U])):
                if on:
                    run(pts)
    return s


def patch(part, F, a0, a1, h0, h1, off=0.0, nu=24, nv=14, th=0.0035, mat="armour", **k):
    """A plate cut from field F between angles a0..a1 (degrees, may depend on v) and heights h0..h1 (may depend on u); off(a, h, u, v) metres out."""
    def fn(u, v):
        a = lerp(_c(a0, v), _c(a1, v), u)
        h = lerp(_c(h0, u), _c(h1, u), v)
        o = off(a, h, u, v) if callable(off) else off
        return F.at(a, h, o)
    return sheet(part, fn, nu, nv, th, mat, **k)


def taper(pts, r0, r1, n=6, flat=1.0, normals=None, end=None):
    """A tapering strand through points; flat < 1 squashes it along the normals given."""
    P = [np.array(p, float) for p in pts]
    bm = bmesh.new()
    rings = []
    N = len(P)
    for i, c in enumerate(P):
        d = P[min(i + 1, N - 1)] - P[max(i - 1, 0)]
        d /= np.linalg.norm(d) + 1e-12
        up = np.array(normals[i]) if normals is not None else np.array([0, 0, 1.0])
        s = np.cross(d, up)
        s = s / (np.linalg.norm(s) + 1e-9) if np.linalg.norm(s) > 1e-4 else np.array([1.0, 0, 0])
        up = np.cross(s, d)
        t = i / (N - 1)
        q = r0 + (r1 - r0) * t if not callable(r0) else r0(t)
        rings.append([bm.verts.new(c + s * q * math.cos(2 * math.pi * k / n) + up * q * flat * math.sin(2 * math.pi * k / n)) for k in range(n)])
    for a, b in zip(rings, rings[1:]):
        for k in range(n):
            bm.faces.new((a[k], a[(k + 1) % n], b[(k + 1) % n], b[k]))
    bm.faces.new(rings[0][::-1])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def ball(r, n=10, squash=1.0):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=n, v_segments=max(4, n // 2 + 1), radius=r)
    for v in bm.verts:
        v.co.z *= squash
    return bm


def spiral(x, y, a0, size, turns, hand=1, n=22):
    """A curl from (x, y) leaving at angle a0 (degrees), winding in; size: how far across."""
    out = []
    a = math.radians(a0)
    px, py = x, y
    total = turns * 2 * math.pi
    L = size * 2.2 * turns
    for i in range(n + 1):
        out.append((px, py))
        t = i / n
        step_ = L / n * (1 - .72 * t)
        a += hand * total / n * (.45 + 1.1 * t)
        px += math.cos(a) * step_
        py += math.sin(a) * step_
    return out


def leaf(x, y, a, L, w):
    """Outline of an acanthus-like leaf as a centre line; drawn by a strand that swells and thins."""
    t = np.linspace(0, 1, 8)
    c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
    return [(x + c * L * k - s * .25 * L * k * k, y + s * L * k + c * .25 * L * k * k) for k in t], w


def rinceau(L, A, n, r=0.0018):
    """A running vine of length L, half height A, with n waves: list of (points, radius fn, ends in a berry)."""
    out = []
    r *= 1.25
    xs = np.linspace(-L / 2, L / 2, 7 * n + 1)
    k = math.pi * n / L
    out.append(([(x, .50 * A * math.sin(k * (x + L / 2))) for x in xs], lambda t: r, False))
    sw = lambda q: (lambda t: r * q * math.sin(math.pi * min(1, .10 + .90 * t)) + .0002)
    for i in range(n):
        sgn = 1 if i % 2 == 0 else -1
        x0 = -L / 2 + (i + .5) * L / n
        # a curl fills the hollow of each wave, wound from its far side
        R_ = min(A * .62, L / n * .36)
        cx_, cy_ = x0, -sgn * A * .22
        c = []
        for t in np.linspace(0, 1, 15):
            q = R_ * (1 - .80 * t)
            w = math.radians(180) + sgn * (-1) * t * math.radians(500)
            c.append((cx_ + q * math.cos(w), cy_ + q * math.sin(w)))
        out.append((c, lambda t: r * (1.0 - .45 * t), True))
        for dx, a, l_, q in ((-.16, 118, .62, 2.1), (.20, 62, .70, 2.3), (.42, 100, .45, 1.7)):
            xx = x0 + dx * L / n
            p, _ = leaf(xx, .50 * A * math.sin(k * (xx + L / 2)), a * sgn, A * l_, 1)
            out.append((p[::2] + [p[-1]], sw(q), False))
    return out


def flourish(size, r=0.0018):
    """A corner scroll, its corner at (0, 0) and arms along +x and +y, like the ship's bow shield."""
    out = []
    for m in (0, 1):
        f = (lambda p: p) if m == 0 else (lambda p: (p[1], p[0]))
        h = 1
        out.append(([f(p) for p in spiral(.10 * size, .10 * size, 4, size * .42, 1.15, h, 24)], lambda t: r * (1.25 - .7 * t), True))
        out.append(([f(p) for p in spiral(.38 * size, .13 * size, -12, size * .30, 1.0, h, 20)], lambda t: r * (1.0 - .5 * t), True))
        out.append(([f((x * size, (.08 + .05 * math.sin(x * 7)) * size)) for x in np.linspace(.1, .98, 14)], lambda t: r * (1.0 - .75 * t), False))
        for x, a, s in ((.30, -35, .2), (.62, 55, .22), (.78, -25, .16)):
            p, w = leaf(x * size, .12 * size, a, s * size, 1)
            out.append(([f(q) for q in p], lambda t: r * 1.6 * math.sin(math.pi * min(1, .12 + .88 * t)) + .0002, False))
    return out


def lay(part, s, strands, to_uv, mat="brass", lift=0.0004, flat=.75, n=4, mirror=False):
    """Lays strands (flat metres) on a surface. mirror: also flipped in x."""
    for sg in ((1, -1) if mirror else (1,)):
        for pts, rad, berry in strands:
            P, N = [], []
            for x, y in pts:
                u, v = to_uv(sg * x, y)
                u, v = min(max(u, .01), .99), min(max(v, .01), .99)
                P.append(s.at(u, v, lift))
                N.append(s.n(u, v))
            part.add(taper(P, rad, 0, n, flat, N), None, mat)
            if berry:
                part.add(ball(rad(1) * 2.3, 6, .7), T(*P[-1]), mat)


def crown(size, d=0.004):
    """The Concord crown as a relief, facing +z, its band at the bottom, size metres wide. Returns [(bmesh, matrix, material)]."""
    out = []
    w = size / 2
    curve = lambda x: .16 * size * (x / w) ** 2  # the band bows down in the middle, as on the ship
    band = [(x, curve(x)) for x in np.linspace(-w * .80, w * .80, 17)]
    for dy, r in ((-.02 * size, .024 * size), (.10 * size, .020 * size)):
        out.append((taper([(x, y + dy, d * .8) for x, y in band], r, r, 6, .8), Matrix(), "brass"))
    for x, y in band[::2]:
        out.append((ball(.026 * size, 8, .8), T(x, y + .04 * size, d * .7), "brass"))
    # arches: up from the band, leaning out, then over to the middle
    top = .62 * size
    def bez(p, n=13):
        t = np.linspace(0, 1, n)[:, None]
        p = np.array(p, float)
        return (1 - t) ** 3 * p[0] + 3 * t * (1 - t) ** 2 * p[1] + 3 * t * t * (1 - t) * p[2] + t ** 3 * p[3]
    for sg in (-1, 1):
        for x0, spread, hi in ((.78, 1.55, .98), (.40, 1.75, 1.12)):
            y0 = curve(w * x0) + .11 * size
            pts = bez([(sg * w * x0, y0, d), (sg * w * x0 * spread, .50 * size, d * 1.2), (sg * w * x0 * spread * .72, top * hi * 1.16, d * 1.6), (0, top, d * 1.7)])
            out.append((taper(pts, .046 * size, .026 * size, 6, .85), Matrix(), "brass"))
            for t in (2, 4, 6, 8, 10):
                out.append((ball(.026 * size, 7), T(pts[t][0], pts[t][1], pts[t][2] + .030 * size), "brass"))
    out.append((taper([(0, .10 * size, d), (0, .35 * size, d * 1.6), (0, top, d * 1.7)], .042 * size, .026 * size, 6, .85), Matrix(), "brass"))
    out.append((ball(.062 * size, 12, .85), T(0, top + .05 * size, d * 1.5), "brass"))
    for a in (0, 90, 180):
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
        out.append((taper([(0, top + .15 * size, d * 1.5), (c * .075 * size, top + .15 * size + s * .075 * size, d * 1.5)], .014 * size, .030 * size, 6, .7), Matrix(), "brass"))
    # tips between the arches
    for x in (-.58, -.20, .20, .58):
        y = curve(x * w) + .12 * size
        out.append((taper([(x * w, y, d), (x * w * 1.04, y + .10 * size, d), (x * w * 1.07, y + .17 * size, d)], .030 * size, .004 * size, 6, .7), Matrix(), "brass"))
    return out


def put(part, pieces, m):
    for bm, k, mat in pieces:
        part.add(bm, m @ k, mat)
