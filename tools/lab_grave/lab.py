"""Shared pieces of the lab and grave models (docs/design/lab-grave-art.md): the surfaces the worker machines' kit lacks, and
shapes that grow: strands of muscle, plates with a ragged edge that is still being laid down, the vat's tiny assemblers.
Frame as in tools/worker_mechs/kit.py: x forward, y left, z up, metres.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "worker_mechs"))
import bpy  # noqa: E402,F401  (first: it brings bmesh)
import bmesh  # noqa: E402
import kit  # noqa: E402
from kit import AX, R, S, T, box, cyl, lathe, moved, prism, tube  # noqa: E402,F401
import numpy as np  # noqa: E402,F401
from mathutils import Matrix, Vector, noise  # noqa: E402

# Every one a photo scan (ambientCG, CC0), tinted; see kit.PALETTE for what the numbers mean.
SURFACES = {
    "bone": dict(scan="Porcelain001", tile=0.35, tint=(176, 166, 142), detail=0.9, rough=0.34, rvar=0.6, bump=0.00012),
    "muscle": dict(scan="Leather026", tile=0.16, tint=(78, 40, 36), detail=1.0, rough=0.30, rvar=0.5, bump=0.00025),
    "sinew": dict(scan="Fabric030", tile=0.10, tint=(158, 142, 116), detail=0.8, rough=0.38, rvar=0.5, bump=0.0002),
    "silk": dict(scan="Fabric030", tile=0.12, tint=(176, 172, 158), detail=0.6, rough=0.45, bump=0.0001),
    "carapace": dict(scan="Leather026", tile=0.30, tint=(150, 142, 124), detail=0.55, rough=0.27, rvar=0.7, bump=0.0002),  # new-grown shell: wet, grained, not a chip on it
    "carapace2": dict(scan="Porcelain001", tile=0.3, tint=(108, 94, 74), detail=0.9, rough=0.34, rvar=0.6, bump=0.0001),
    "core": dict(scan="Metal032", tile=0.4, tint=(84, 34, 14), detail=0.4, rough=0.2, rvar=0.2, emit=(236, 98, 30), veins=0.03),
    "wax": dict(scan="Leather026", tile=0.5, tint=(66, 30, 18), detail=0.8, rough=0.36, bump=0.0002),
    "linen": dict(scan="Fabric030", tile=0.22, tint=(158, 146, 122), detail=1.0, rough=0.92, bump=0.0005),
    "rope": dict(scan="Rope001", tile=0.12, tint=(134, 108, 74), detail=1.0, rough=0.9, bump=0.0006),
    "bark": dict(scan="Bark014", tile=0.7, tint=(84, 68, 54), detail=1.1, rough=0.92, bump=0.016),
    "bark2": dict(scan="Bark012", tile=0.6, tint=(94, 80, 60), detail=1.1, rough=0.92, bump=0.014),
    "endgrain": dict(scan="Wood066", tile=0.4, tint=(150, 116, 78), detail=0.8, rough=0.85, bump=0.0006),
    "heart": dict(scan="Wood066", tile=0.4, tint=(98, 66, 40), detail=0.8, rough=0.88, bump=0.0006),
    "plank": dict(scan="Wood051", tile=0.6, tint=(112, 98, 80), detail=1.3, rough=0.88, bump=0.0016),
    "earth": dict(scan="Ground025", tile=1.1, tint=(88, 71, 55), detail=1.0, rough=0.96, bump=0.012),
    "earth2": dict(scan="Ground103", tile=0.9, tint=(62, 52, 43), detail=1.0, rough=0.95, bump=0.010),
    "leaf": dict(scan="Leather026", tile=0.06, tint=(74, 72, 42), detail=1.0, rough=0.8, bump=0.0003),
    "stone": dict(scan="Rocks022", tile=0.7, tint=(118, 113, 104), detail=0.9, rough=0.88, bump=0.002),
    "ash": dict(scan="Ground103", tile=0.5, tint=(112, 108, 103), detail=0.5, rough=0.97, bump=0.003),
    "char": dict(scan="Bark014", tile=0.35, tint=(24, 22, 21), detail=1.4, rough=0.80, bump=0.014),
    "ember": dict(scan="Bark014", tile=0.2, tint=(110, 34, 10), detail=1.0, rough=0.9, bump=0.002, emit=(255, 84, 14)),
}
for _k, _g in (("bark", "v"), ("bark2", "v"), ("char", "v"), ("plank", "u"), ("endgrain", "u")):  # the same wood with its grain along x, y or z
    for _a in range(3):
        SURFACES[f"{_k}_{'xyz'[_a]}"] = dict(SURFACES[_k], along=(_a, _g))
for _k, _v in SURFACES.items():
    if _k not in kit.MI:
        kit.MI[_k] = len(kit.MATS)
        kit.MATS.append(_k)
    kit.PALETTE[_k] = _v
kit.PALETTE["brass"] = dict(kit.PALETTE["brass"], tint=(138, 108, 66), rough=0.40)  # old brass, not gold
assert len(kit.MATS) < 64  # paint.py keeps the surface's number in 64ths


def grain(mat, a, b):
    """That wood with its grain running the way from a to b."""
    d = Vector(b) - Vector(a)
    return mat + "_" + "xyz"[max(range(3), key=lambda i: abs(d[i]))]


def patches(size, a, b, seed=0, flat=0.0):
    """For M.soft: soft-edged patches about size metres across; flat keeps them to what faces up."""
    def f(P, N, noise, step):
        n = .62 * noise(size, seed) + .27 * noise(size / 3.1, seed + 1) + .11 * noise(size / 9, seed + 2)
        return step(n + flat * (N[:, 2] - .5), a, b)
    return f


def model(name, dirt=0.3, chips=-0.4, palette=None, mud=0.0):
    m = kit.Model(name)
    m.palette, m.info_mud, m.chips, m.dirt = palette or {}, mud, chips, dirt
    m.muzzles, m.fx, m.seams, m.decals, m.relief = [], {}, [], [], .22
    return m


def curve(pts, sub=8):
    """Points along a smooth line (Catmull-Rom) through pts; anything after x, y, z (a radius) is smoothed with it."""
    P = [tuple(map(float, p)) for p in pts]
    P = [tuple(2 * a - b for a, b in zip(P[0], P[1]))] + P + [tuple(2 * a - b for a, b in zip(P[-1], P[-2]))]
    out = []
    for i in range(1, len(P) - 2):
        for k in range(sub):
            t = k / sub
            out.append(tuple(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3) for a, b, c, d in zip(*P[i - 1:i + 3])))
    out.append(P[-2])
    return out


def strand(pts, n=8, sub=6, squash=1.0, twist=0.0):
    """A round strand through (x, y, z, radius) points: a muscle, a root, a limb bud."""
    C = curve(pts, sub)
    bm = bmesh.new()
    up = Vector((0.13, 0.05, 1)).normalized()
    rings = []
    for i, c in enumerate(C):
        a, b = Vector(C[max(i - 1, 0)][:3]), Vector(C[min(i + 1, len(C) - 1)][:3])
        d = (b - a).normalized() if (b - a).length > 1e-9 else Vector((0, 0, 1))
        s = d.cross(up)
        s = s.normalized() if s.length > 1e-3 else d.cross(Vector((1, 0, 0))).normalized()
        up = s.cross(d).normalized()
        r = max(c[3], 1e-4)
        rings.append([bm.verts.new(Vector(c[:3]) + r * (math.cos(2 * math.pi * k / n + twist * i) * s + squash * math.sin(2 * math.pi * k / n + twist * i) * up)) for k in range(n)])
    for a, b in zip(rings, rings[1:]):
        for k in range(n):
            bm.faces.new((a[k], a[(k + 1) % n], b[(k + 1) % n], b[k]))
    bm.faces.new(rings[0][::-1])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def bundle(p, a, b, r, n=5, seed=1, mat="muscle", spread=0.8, belly=1.0, sym=False, share=1.0, bow=(0, 0, 0)):
    """A muscle from a to b: n strands side by side, thick in the middle, running into pale tendons. share: how many of them
    have grown."""
    g = random.Random(seed)
    a, b, bow = Vector(a), Vector(b), Vector(bow)
    d = (b - a).normalized()
    s = d.orthogonal().normalized()
    u = d.cross(s)
    for k in range(n):
        if k >= n * share:
            break
        t = 2 * math.pi * k / n + g.uniform(-.2, .2)
        o = (s * math.cos(t) + u * math.sin(t)) * r * spread
        rr = r * (0.62 if n > 3 else 0.8) * g.uniform(.85, 1.15) * belly
        pts = []
        for q, w, off in ((0, .22, .15), (.14, .34, .5), (.34, .95, .95), (.55, 1.0, 1.0), (.76, .6, .7), (.9, .26, .35), (1, .2, .12)):
            c = a.lerp(b, q) + o * off + bow * math.sin(math.pi * q)
            pts.append((*c, rr * w))
        p.add(strand(pts, 7, 3), None, mat, sym=sym)
        for e, f in ((0, 1), (-1, -2)):  # tendon ends
            q0, q1 = pts[e], pts[f]
            c = [q0[i] + (q1[i] - q0[i]) * 1.15 for i in range(3)]
            p.add(strand([(*q0[:3], rr * .30), (*[(q0[i] + c[i]) / 2 for i in range(3)], rr * .37), (*c, rr * .30)], 7, 2), None, "sinew", sym=sym)


def frame(at, z, x):
    """A frame at `at` with its z along z and its x as near x as it can be."""
    z = Vector(z).normalized()
    x = Vector(x)
    x = (x - z * x.dot(z)).normalized()
    m = Matrix((x, z.cross(x), z)).transposed().to_4x4()
    m.translation = Vector(at)
    return m


def arc_plate(rx, ry, h, a0, a1, thick=0.006, bulge=0.12, grown=1.0, seed=1, nu=16, nv=10, crest=0.0, taper=0.0, lip=0.0):
    """A curved plate round z: x is the middle of its back. grown below 1: only the middle has been laid down yet, with a
    ragged, porous edge."""
    g = random.Random(seed)
    bm = bmesh.new()
    if grown < 1:
        nu, nv = int(nu * 1.7), int(nv * 1.9)
    top, bot = {}, {}
    for i in range(nu + 1):
        for j in range(nv + 1):
            u, v = i / nu, j / nv
            a = math.radians(a0 + (a1 - a0) * u)
            k = (1 + bulge * math.sin(math.pi * v)) * (1 + taper * (v - .5)) + lip * max(0, v - .8)
            rim = min(u, 1 - u) * nu < .5 or min(v, 1 - v) * nv < .5
            z = (v - .5) * h * (1 - .28 * abs(2 * u - 1) ** 2.5)
            c = crest * max(0, 1 - abs(2 * u - 1) * 5) * math.sin(math.pi * v)
            for L, off in ((top, -thick * .35 if rim else 0), (bot, -thick)):
                L[i, j] = Vector(((rx * k + off + c) * math.cos(a), (ry * k + off) * math.sin(a), z))
    keep = set()
    for i in range(nu):
        for j in range(nv):
            u, v = (i + .5) / nu * 2 - 1, (j + .5) / nv * 2 - 1
            d = max(abs(u), abs(v)) * .6 + .4 * math.hypot(u, v)
            q = noise.noise(Vector((u * 2.7 + seed * 3.1, v * 2.7, seed * 1.7)))
            if grown >= 1 or d + .5 * q + g.uniform(-.13, .13) < grown * 1.12:
                keep.add((i, j))
    vt, vb = {}, {}

    def V(L, S, k):
        if k not in L:
            L[k] = bm.verts.new(S[k])
        return L[k]
    if grown < 1:  # the growing edge is torn, not stepped: its corners are pulled about
        for i in range(nu + 1):
            for j in range(nv + 1):
                near = [(i - a, j - b) in keep for a in (0, 1) for b in (0, 1)]
                if any(near) and not all(near):
                    c = sum((top[i + a, j + b] for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)) if (i + a, j + b) in top and ((i + min(a, 0), j + min(b, 0)) in keep or (i + min(a, 0) - abs(b), j + min(b, 0) - abs(a)) in keep)), Vector())
                    k = sum(1 for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)) if (i + a, j + b) in top and ((i + min(a, 0), j + min(b, 0)) in keep or (i + min(a, 0) - abs(b), j + min(b, 0) - abs(a)) in keep))
                    if k:
                        d = (c / k - top[i, j]) * g.uniform(.25, .95)
                        top[i, j] += d
                        bot[i, j] += d + (top[i, j] - bot[i, j]) * .45
    for i, j in keep:
        q = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
        bm.faces.new([V(vt, top, k) for k in q])
        bm.faces.new([V(vb, bot, k) for k in q[::-1]])
        for (di, dj), (m, n) in (((0, -1), (0, 1)), ((1, 0), (1, 2)), ((0, 1), (2, 3)), ((-1, 0), (3, 0))):
            if (i + di, j + dj) not in keep:
                bm.faces.new((V(vt, top, q[n]), V(vt, top, q[m]), V(vb, bot, q[m]), V(vb, bot, q[n])))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def assembler(p, m, s=0.016, seed=0):
    """One of the vat's builders, a finger's width long: a steel tick with a lamp and six wire legs. z of m stands off the
    surface it clings to."""
    g = random.Random(seed)
    p.add(box((s * 1.5, s, s * .5), s * .16, 2, (.7, .7)), m @ T(0, 0, s * .55), "steel")
    p.add(box((s * .7, s * .7, s * .3), s * .08, 1), m @ T(-s * .15, 0, s * .9), "gun")
    p.add(lathe([(0, -s * .1), (s * .2, -s * .1), (s * .2, s * .12), (s * .13, s * .2), (0, s * .2)], 10), m @ T(s * .62, 0, s * .62) @ AX["x"], "core")
    for k in (-1, 0, 1):
        for y in (-1, 1):
            e = g.uniform(.8, 1.15)
            p.add(tube([(k * s * .45, y * s * .4, s * .5), (k * s * .8, y * s * .95 * e, s * .85), (k * s * 1.1, y * s * 1.35 * e, 0)], s * .055, 5, 3), m, "chrome")


def bezier_web(p, a, b, n, r, seed, mat="silk", sag=0.03):
    """n hair-thin threads between places near a and near b."""
    g = random.Random(seed)
    for _ in range(n):
        q0 = Vector(a) + Vector([g.uniform(-1, 1) for _ in range(3)]) * .02
        q1 = Vector(b) + Vector([g.uniform(-1, 1) for _ in range(3)]) * .03
        mid = (q0 + q1) / 2 + Vector([g.uniform(-1, 1) for _ in range(3)]) * sag
        p.add(tube([q0, mid, q1], r * g.uniform(.7, 1.3), 4, 5), None, mat)
