"""Shaping flesh by rule, for any monster (docs/design/monster-making.md): bones as tapered capsules melted into one distance
field, then muscle, tendon, folds and veins put on and cut in, each only where it is near. The first of this kind was the Guess
(tools/party_line/guess.py); this is the same way of working made into tools, plus the skeleton, which is named as it is shaped.

Metres, face to -Y, its left +X, standing on z = 0. A monster's own script calls `begin`, shapes, names its bones, and `save`s."""
import math
import random
import sys

import numpy as np
from scipy import ndimage

V = np.array
STEP, LO, HI, SIZE, F, AX = 0.0075, None, None, None, None, None
HARD = []                 # (kind, points, faces, bone): nails, teeth, brass, shells; `bone` "" goes with the skin under it
MARKS = {}                # name: [(centre, radius)]: where the skin is red, wet, webbed and so on, for its paint
BONES = []                # (name, parent, head, tail, size at head, size at tail, soft): the skeleton
CREASES = []              # cuts kept for the end, so later flesh doesn't fill them


def begin(lo, hi, step=0.0075):
    global STEP, LO, HI, SIZE, F, AX
    STEP, LO, HI = step, V(lo, float), V(hi, float)
    SIZE = tuple(int(math.ceil(n)) for n in (HI - LO) / STEP)
    F = np.full(SIZE, 0.5, np.float32)
    AX = [np.arange(n, dtype=np.float32) * STEP + LO[i] for i, n in enumerate(SIZE)]
    print("field", SIZE, f"{F.nbytes >> 20} MB", flush=True)


def near(lo, hi, pad):
    s = []
    for i in range(3):
        a, b = int((lo[i] - pad - LO[i]) / STEP), int((hi[i] + pad - LO[i]) / STEP) + 2
        s.append(slice(min(max(0, a), SIZE[i] - 1), min(SIZE[i], max(1, b))))
    s = tuple(s)
    return s, np.stack(np.meshgrid(*(AX[i][s[i]] for i in range(3)), indexing="ij"), -1)


def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b * (1 - h) + a * h - k * h * (1 - h)


def add(s, d, k):
    F[s] = smin(F[s], d.astype(np.float32), k)


def cut(s, d, k):
    F[s] = -smin(-F[s], d.astype(np.float32), k)


def cone(a, b, ra, rb, k=0.03, flat=None, op=add):
    """A capsule from a to b, ra thick at a and rb at b. `flat`: (axis, f): squeezed along an axis to f."""
    a, b = V(a, float), V(b, float)
    m = max(ra, rb)
    s, p = near(np.minimum(a, b) - m, np.maximum(a, b) + m, 0.03 + 2 * k)
    ab = b - a
    q = p - a
    t = np.clip((q @ ab) / max(1e-9, ab @ ab), 0, 1)
    d = q - t[..., None] * ab
    if flat is not None:
        ax = V(flat[0], float) / np.linalg.norm(flat[0])
        along = (d @ ax)[..., None] * ax
        d = d - along + along / flat[1]
    op(s, np.linalg.norm(d, axis=-1) - (ra + (rb - ra) * t), k)


def chain(pts, rads, k=0.03, flat=None, op=add):
    rads = np.broadcast_to(rads, len(pts))
    for i in range(len(pts) - 1):
        cone(pts[i], pts[i + 1], rads[i], rads[i + 1], k, flat, op)


def ball(c, r, k=0.03, turn=None, op=add):
    """An ellipsoid with half axes r, turned by the matrix `turn` (its columns are its axes)."""
    c, r = V(c, float), V(np.broadcast_to(r, 3), float)
    s, p = near(c - max(r), c + max(r), 0.03 + 2 * k)
    q = (p - c) @ (turn if turn is not None else np.eye(3))
    n = np.linalg.norm(q / r, axis=-1)
    g = np.linalg.norm(q / (r * r), axis=-1)
    op(s, n * (n - 1) / np.maximum(g, 1e-6), k)


def sheet(rows, thick, k=0.012, op=add, fine=0.45):
    """Skin stretched over a net of points (rows x columns x 3), `thick` through: a web between fingers or ribs."""
    rows = np.asarray(rows, float)
    n = max(1, int(np.linalg.norm(np.diff(rows, axis=1), axis=2).max() / (STEP * fine)))
    m = max(1, int(np.linalg.norm(np.diff(rows, axis=0), axis=2).max() / (STEP * fine)))
    a = np.linspace(0, len(rows) - 1, (len(rows) - 1) * m + 1)
    b = np.linspace(0, rows.shape[1] - 1, (rows.shape[1] - 1) * n + 1)
    i, j = np.minimum(a.astype(int), len(rows) - 2), np.minimum(b.astype(int), rows.shape[1] - 2)
    u, v = (a - i)[:, None, None], (b - j)[None, :, None]
    P = (rows[i][:, j] * (1 - u) + rows[i + 1][:, j] * u) * (1 - v) + (rows[i][:, j + 1] * (1 - u) + rows[i + 1][:, j + 1] * u) * v
    P = P.reshape(-1, 3)
    from scipy.spatial import cKDTree
    s, p = near(P.min(0), P.max(0), thick + 2 * k + 0.01)
    d, _ = cKDTree(P).query(p.reshape(-1, 3), distance_upper_bound=thick + 2.2 * k + 0.01, workers=-1)
    d = np.where(np.isfinite(d), d, 0.5).reshape(p.shape[:3])
    op(s, d - thick, k)


def bend(pts, n=10):
    """A smooth line through pts (Catmull-Rom)."""
    p = [V(q, float) for q in pts]
    p = [2 * p[0] - p[1]] + p + [2 * p[-1] - p[-2]]
    out = []
    for i in range(1, len(p) - 2):
        for j in range(n):
            t = j / n
            out.append(0.5 * (2 * p[i] + (p[i + 1] - p[i - 1]) * t + (2 * p[i - 1] - 5 * p[i] + 4 * p[i + 1] - p[i + 2]) * t * t + (3 * p[i] - p[i - 1] - 3 * p[i + 1] + p[i + 2]) * t ** 3))
    return V(out + [p[-2]])


def unit(v):
    v = V(v, float)
    return v / np.linalg.norm(v)


def frame(front, up):
    """Columns: right, up, front."""
    f = unit(front)
    r = unit(np.cross(up, f))
    return np.stack([r, np.cross(f, r), f], 1)


def turned(v, axis, a):
    """v turned about an axis by a radians."""
    axis = unit(axis)
    return V(v, float) * math.cos(a) + np.cross(axis, v) * math.sin(a) + axis * (axis @ V(v, float)) * (1 - math.cos(a))


def inside(c):
    i = tuple(int(np.clip(round(q), 0, n - 1)) for q, n in zip((V(c, float) - LO) / STEP, SIZE))
    return F[i] <= 0


def on_skin(c, way, far, lift=0.0, sure=False):
    """The point where the flesh round c ends, looking along `way`: veins and tendons lie on it, not in the air beside it.
    `sure`: None when there is no flesh that way, else a guess."""
    way = unit(way)
    for r in np.arange(far, 0.0, -STEP * 0.5):
        if inside(V(c) + way * r):
            return V(c) + way * (r + lift)
    return None if sure else V(c) + way * far * 0.7


def mark(name, c, r):
    MARKS.setdefault(name, []).append((V(c, float), r))


def bone(name, parent, head, tail, r0, r1, soft):
    BONES.append((name, parent, V(head, float), V(tail, float), r0, r1, soft))


def hard(kind, pts, faces, bone_=""):
    HARD.append((kind, V(pts, float), faces, bone_))


def nail(p, d, u, rad, size, long, bone_):
    """On the back of a finger's or toe's last bone, which ends at p going along d; `u` is its back. `long` 1: cut short, 2: grown."""
    b = unit(np.cross(np.cross(d, u), d))
    s2 = unit(np.cross(d, b))
    n0 = p - d * 0.018 * size + b * rad * 0.74
    pts, faces = [], []
    for a_ in range(6):
        for c_ in range(7):
            x = (c_ / 6 - 0.5) * 2
            t = a_ / 5
            pts.append(n0 + d * t * 0.026 * long * size * (1 - 0.18 * x * x * t) + s2 * x * rad * 0.84 * (1 - 0.12 * t) + b * (rad * 0.36 * (1 - x * x) - 0.0030 * long * t ** 2))
    for a_ in range(5):
        for c_ in range(6):
            i0 = a_ * 7 + c_
            faces.append((i0, i0 + 1, i0 + 8, i0 + 7))
    hard("nail", pts, faces, bone_)


def tooth(base, way, side, long, wide, deep, kind="tooth", bone_="", hook=0.0, n=10):
    """From its root out along `way`; `side` is across the row. `hook`: bends over by that share of its length, away from `way` x `side`."""
    way, side = unit(way), unit(side)
    back = np.cross(way, side)
    rows = ((-0.25, 0.80, 0.80), (0.0, 0.92, 0.92), (0.3, 1.0, 0.95), (0.6, 0.86, 0.72), (0.85, 0.52, 0.42), (1.0, 0.12, 0.12)) if hook or long > 2.4 * wide else \
        ((-0.25, 0.66, 0.62), (0.25, 0.86, 0.72), (0.6, 1.0, 0.70), (0.85, 0.96, 0.46), (1.0, 0.80, 0.20))
    pts, faces = [], []
    for t, w, d in rows:
        for q in range(n):
            g = 2 * math.pi * q / n
            pts.append(V(base) + way * t * long + back * hook * long * max(t, 0) ** 2 + side * math.cos(g) * w * wide + back * math.sin(g) * d * deep)
    for t in range(len(rows) - 1):
        for q in range(n):
            faces.append((t * n + q, t * n + (q + 1) % n, t * n + n + (q + 1) % n, t * n + n + q))
    faces.append(tuple((len(rows) - 1) * n + q for q in range(min(n, 10))))
    hard(kind, pts, faces, bone_)


def lathe(kind, at, axis, prof, n=28, bone_=""):
    """A body of revolution: (radius, along) from `at`."""
    d = unit(axis)
    x = unit(np.cross(d, (0.31, 0.2, 0.9)))
    y = np.cross(d, x)
    pts = [V(at) + d * z + (x * math.cos(g) + y * math.sin(g)) * r for r, z in prof for g in [2 * math.pi * q / n for q in range(n)]]
    hard(kind, pts, [(j * n + q, j * n + (q + 1) % n, j * n + n + (q + 1) % n, j * n + n + q) for j in range(len(prof) - 1) for q in range(n)], bone_)


def tube(kind, line, rad, n=7, bone_="", taper=1.0):
    """A cord, a strand or a hair along a line of points."""
    line = V(line, float)
    d = np.gradient(line, axis=0)
    d /= np.linalg.norm(d, axis=1, keepdims=True)
    x = unit(np.cross(d[0], (0.31, 0.2, 0.9)))
    pts = []
    for i, p in enumerate(line):
        x = unit(x - d[i] * (x @ d[i]))
        y = np.cross(d[i], x)
        r = rad * (1 + (taper - 1) * i / (len(line) - 1))
        pts += [p + (x * math.cos(g) + y * math.sin(g)) * r for g in [2 * math.pi * q / n for q in range(n)]]
    faces = [(j * n + q, j * n + (q + 1) % n, j * n + n + (q + 1) % n, j * n + n + q) for j in range(len(line) - 1) for q in range(n)]
    hard(kind, pts, faces + [tuple(range(n))[::-1], tuple((len(line) - 1) * n + q for q in range(n))], bone_)


def limb(pts, rads, seed, k=0.035, veins=True, knees=True, lean=1.0):
    """An arm or a leg through these joints: bones, muscle bellies, tendons, a vein that wanders, loose skin over the points of its bends.
    `lean`: 1 all sinew, 2 with some meat on it."""
    r = random.Random(seed)
    pts = [V(p, float) for p in pts]
    for i in range(len(pts) - 1):
        a, b, ra, rb = pts[i], pts[i + 1], rads[i], rads[i + 1]
        d = b - a
        n = unit(np.cross(d, (0.3, 0.9, 0.2)))
        m = unit(np.cross(d, n))
        cone(a, b, ra * 0.72, rb * 0.80, k)
        long = np.linalg.norm(d)
        belly = a + d * 0.34
        T = np.stack([n, m, d / long], 1)
        ball(belly + n * ra * 0.34, (ra * 0.72 * lean, ra * 0.62 * lean, long * 0.27), 0.03, T)
        ball(belly - n * ra * 0.30 + m * ra * 0.2 + d * 0.06, (ra * 0.60 * lean, ra * 0.60 * lean, long * 0.23), 0.03, T)
        if ra > 0.02:
            for q in (-1, 1):
                off = (n * q * 0.55 + m * 0.62)
                line = [on_skin(a + d * t, off, ra * 1.6 * lean, -0.0015) for t in np.linspace(0.40, 0.97, 9)]
                chain(line, np.linspace(0.0085, 0.0075, 9) * min(1, ra / 0.045), 0.010)
        if veins:
            way = [on_skin(a + d * t, m * math.cos(2.2 * t + seed) + n * math.sin(3.1 * t + seed) + V([r.uniform(-1, 1) for _ in range(3)]) * 0.12, ra * 1.7 * lean, 0.0) for t in np.linspace(0.08, 0.96, 12)]
            chain(bend(way, 3), 0.0050 * min(1.2, max(0.6, ra / 0.05)), 0.005)
        if i and knees:
            ball(a, (rads[i] * 1.14,) * 3, 0.03)
            up = a - (pts[i - 1] + b) / 2
            up = unit(up) if np.linalg.norm(up) > 0.02 else m
            ball(a + up * rads[i] * 0.55, (rads[i] * 0.72,) * 3, 0.02)
            ball(a + up * rads[i] * 0.92, (rads[i] * 0.42,) * 3, 0.012)
            mark("red", a + up * rads[i], rads[i] * 1.3)
            for g in range(-3, 4):                                                            # loose skin over the point of the bend
                c = a + up * rads[i] * 1.16 + unit(d) * g * 0.013
                x = unit(np.cross(up, d))
                cone(c - x * 0.032 - up * 0.010, c + x * 0.032 - up * 0.010, 0.0028, 0.0028, 0.005, op=cut)


def digits(name, wrist, palm, back, fan, size=1.0, bends=(0.35, 0.45, 0.35), nails=1.0, seed=1, parts=(0.078, 0.052, 0.040), knuckles=0.09, wide=0.050, thick=0.0150, thumb=None, web=0.0, bones=True, on="", soft=0.009, detail=True):
    """A hand or a foot: `fan` lists its fingers as (place across the knuckles -1..1, spread in radians, length). `palm`: from the wrist to
    the knuckles, `back`: its back. `bends`: what each joint closes, towards the palm. `thumb`: (side, spread, how far it closes over).
    Its bones hang from `name`_Hand, two to a finger. Returns the ends and the middle of its knuckles."""
    r = random.Random(seed)
    w, f, u = V(wrist, float), unit(palm), unit(back)
    side = unit(np.cross(f, u))
    u = np.cross(side, f)
    ends = []
    cone(w - f * 0.02 * size, w + f * knuckles * 0.65 * size, 0.030 * size, 0.034 * size, 0.026 * size, (u, 0.70))
    todo = [(q, a, long, bends, False) for q, a, long in fan] + ([(thumb[0], thumb[1], 0.92, (thumb[2], 0.35, 0.25), True)] if thumb else [])
    mids = []
    for i, (q, a, long, bend_, is_thumb) in enumerate(todo):
        out = unit(f * math.cos(a) + side * math.sin(a))
        s = long * size * r.uniform(0.95, 1.05)
        rad = thick * size * (1.16 if is_thumb else 1 - 0.10 * abs(q))
        knuckle = w + f * knuckles * (0.18 if is_thumb else 1.0 - 0.13 * q * q) * size + side * q * (0.030 if is_thumb else wide) * size + (out * 0.034 * size if is_thumb else 0) + u * 0.003
        cone(w + f * 0.02 * size + side * q * 0.018 * size, knuckle, rad * 1.30, rad * 1.12, 0.016 * size)
        if detail and not is_thumb:
            cone(w + u * 0.024 * size + side * q * 0.012 * size, knuckle + u * rad * 0.9, 0.0045 * size, 0.0050 * size, 0.008 * size)          # the tendon over it
        ball(knuckle + u * 0.005 * size, (rad * 1.26, rad * 1.26, rad * 1.12), 0.012 * size)
        mark("red", knuckle + u * 0.010 * size, rad * 1.6)
        p, d, back_ = knuckle, out, u
        if is_thumb:
            back_ = unit(u * 0.55 + side * math.copysign(0.8, q))
        joints = [p]
        axis = unit(np.cross(back_, d))
        for j, part in enumerate(parts):
            turn = -bend_[j] * r.uniform(0.9, 1.1)
            d = unit(turned(d, axis, -turn))
            back_ = np.cross(d, axis)
            e = p + d * part * s
            cone(p, e, rad, rad * 0.88, 0.008 * size)
            if j < 2:
                ball(e, (rad * 1.09,) * 3, 0.010 * size)
                mark("red", e + back_ * 0.006 * size, rad * 1.05)
                if detail:
                    for g in (-0.006, 0.0, 0.006):                                          # creases over the joint
                        x = axis * rad * 0.7
                        cone(e + d * g * size + back_ * rad * 1.05 - x, e + d * g * size + back_ * rad * 1.05 + x, 0.0016, 0.0016, 0.003, op=cut)
            p, rad = e, rad * 0.90
            joints.append(p)
        if bones:
            bone(f"{name}_F{i}a", f"{name}_Hand", joints[0], joints[1], thick * size * 1.1, thick * size, soft * size)
            bone(f"{name}_F{i}b", f"{name}_F{i}a", joints[1], joints[3], thick * size, thick * size * 0.8, soft * size * 0.8)
        if nails:
            nail(p, d, back_, rad * 1.02, size * long, nails, f"{name}_F{i}b" if bones else on)
        ends.append((p, d))
        if not is_thumb:
            mids.append(joints)
    if web:
        for a, b in zip(mids[:-1], mids[1:]):
            line = lambda js: [js[0] + (js[1] - js[0]) * t for t in np.linspace(0, web, 5)]
            la, lb = V(line(a)), V(line(b))
            sheet(np.stack([la, (la + lb) / 2 - f * np.linspace(0, 0.012, 5)[:, None] * size, lb], 1), 0.0035 * size, 0.006)
    return ends, np.mean([js[0] for js in mids], 0)


def soft(places, P):
    out = np.zeros(len(P), np.float32)
    for c, r in places:
        d2 = ((P - c) ** 2).sum(1) / (r * r)
        out = np.maximum(out, np.exp(-d2))
    return out


def split(P, tris):
    """Every triangle in four: room for detail finer than the field."""
    e = np.sort(np.concatenate([tris[:, [0, 1]], tris[:, [1, 2]], tris[:, [2, 0]]]), 1)
    key, back = np.unique(e[:, 0].astype(np.int64) * len(P) + e[:, 1], return_inverse=True)
    mid = (P[key // len(P)] + P[key % len(P)]) / 2
    m = back.reshape(3, -1).T + len(P)
    a, b, c = tris.T
    return np.concatenate([P, mid]), np.concatenate([np.stack(q, 1) for q in ((a, m[:, 0], m[:, 2]), (m[:, 0], b, m[:, 1]), (m[:, 2], m[:, 1], c), (m[:, 0], m[:, 1], m[:, 2]))])


def normals(P, tris):
    n = np.cross(P[tris[:, 1]] - P[tris[:, 0]], P[tris[:, 2]] - P[tris[:, 0]])
    out = np.stack([np.bincount(tris.ravel(), np.repeat(n[:, i], 3), len(P)) for i in range(3)], 1)
    return out / np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-12)


def save(path, marks=(), blur=0.55, fine=None, splits=0, **more):
    """Marching cubes over the field; `marks`: names of marks the skin's paint asks for. `fine(P, normals, marks)` gives how far each
    point stands out or in (scales, folds) and more marks; `splits`: how often the mesh is made finer for that."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    from skimage.measure import marching_cubes
    f = ndimage.gaussian_filter(F, blur)
    P, tris, _, _ = marching_cubes(f, 0.0, spacing=(STEP,) * 3)
    P = P + LO
    _, lab = connected_components(coo_matrix((np.ones(len(tris) * 2), (np.r_[tris[:, 0], tris[:, 1]], np.r_[tris[:, 1], tris[:, 2]])), shape=(len(P),) * 2), directed=False)
    count = np.bincount(lab)
    keep = lab == count.argmax()                                                              # only the one body: specks left by the cuts go
    lost = np.sort(count)[::-1][1:6]
    new = np.cumsum(keep) - 1
    tris = new[tris[keep[tris].all(1)]]
    P = P[keep]
    for _ in range(splits):
        P, tris = split(P, tris)
    out = {f"M_{k}": np.clip(soft(MARKS.get(k, []), P), 0, 1) for k in marks}
    if fine:
        N = normals(P, tris)
        out_there = lambda q: ndimage.map_coordinates(f, ((q[::97] - LO) / STEP).T, order=1, mode="nearest")
        flip = 1 if (out_there(P + N * STEP) - out_there(P - N * STEP)).sum() > 0 else -1
        far, extra = fine(P, N * flip, {k[2:]: v for k, v in out.items()})
        P = P + N * flip * far[:, None]
        extra = {(k if k.startswith("HOLD_") else f"M_{k}"): v for k, v in extra.items()}
        out.update(extra)
        marks = [*marks, *(k[2:] for k in extra if k.startswith("M_") and k[2:] not in marks)]
    kinds = sorted({h[0] for h in HARD})
    done, left = {""}, list(BONES)                                                            # every bone after the one it hangs from
    BONES.clear()
    while left:
        now = [b for b in left if b[1] in done]
        assert now, [b[:2] for b in left]
        BONES.extend(now)
        done |= {b[0] for b in now}
        left = [b for b in left if b[0] not in done]
    names = [b[0] for b in BONES]
    for k in kinds:
        ps, fs, bs, n = [], [], [], 0
        for kind, p, faces, b in HARD:
            if kind == k:
                ps.append(p)
                fs += [[x + n for x in face] + [-1] * (10 - len(face)) for face in faces]
                bs.append(np.full(len(p), names.index(b) if b else -1))
                n += len(p)
        out[f"H_{k}_P"], out[f"H_{k}_F"], out[f"H_{k}_B"] = np.concatenate(ps).astype(np.float32), V(fs, np.int32), np.concatenate(bs)
        part = np.concatenate([np.full(len(p), i) for i, p in enumerate(ps)])
        out[f"H_{k}_N"] = part
    np.savez_compressed(path, P=P.astype(np.float32), F=tris.astype(np.int32), kinds=kinds, marks=list(marks), names=names, parents=[names.index(b[1]) if b[1] else -1 for b in BONES],
                        head=V([b[2] for b in BONES], np.float32), tail=V([b[3] for b in BONES], np.float32), size=V([(b[4], b[5]) for b in BONES], np.float32), soft=V([b[6] for b in BONES], np.float32), **out, **more)
    print("SHAPED", path, len(P), "points", P.min(0).round(2), P.max(0).round(2), len(BONES), "bones, loose bits dropped:", lost.tolist(), flush=True)


def step_of(argv, usual=0.0075):
    return float(argv[2]) if len(argv) > 2 else usual


if __name__ == "__main__":
    sys.exit("a library: see porch_light.py")
