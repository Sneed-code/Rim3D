"""Rocks, plates and shards for bodies of stone, ice, iron and timber (docs/design/monster-making.md "Hard ones"): each a closed piece that never bends,
handed to pieces.py. A rock is what is left inside a few planes, rounded where they meet and then weathered; no two are alike."""
import math

import numpy as np

import pieces as K
from sculpt import V, bend, unit

BALLS = {}


def ball_mesh(n):
    """A round mesh of quads (a cube blown up), n to a side."""
    if n not in BALLS:
        t = np.tan(np.linspace(-1, 1, n + 1) * math.pi / 4)
        a, b = np.meshgrid(t, t, indexing="ij")
        one = np.ones_like(a)
        pts, faces, at = [], [], {}
        for k, face in enumerate(((one, a, b), (-one, b, a), (b, one, a), (a, -one, b), (a, b, one), (b, a, -one))):
            p = np.stack(face, -1).reshape(-1, 3)
            p /= np.linalg.norm(p, axis=1, keepdims=True)
            own = []
            for q in p:
                key = tuple(np.round(q, 5) + 0.0)
                if key not in at:
                    at[key] = len(pts)
                    pts.append(q)
                own.append(at[key])
            own = V(own).reshape(n + 1, n + 1)
            faces += [tuple(f) for f in np.stack([own[:-1, :-1], own[1:, :-1], own[1:, 1:], own[:-1, 1:]], -1).reshape(-1, 4)]
        P, Fc = V(pts), V(faces)
        m = P[Fc]
        turned = (np.cross(m[:, 1] - m[:, 0], m[:, 2] - m[:, 0]) * m.mean(1)).sum(1) < 0
        Fc[turned] = Fc[turned][:, ::-1]
        BALLS[n] = P, Fc
    return BALLS[n]


def noise3(p, seed, octaves=4, rough=0.55):
    """Smooth noise at points p, about -1..1."""
    rng = np.random.default_rng(seed)
    out, amp = np.zeros(len(p)), 1.0
    for o in range(octaves):
        for _ in range(4):
            k = rng.normal(0, 1, 3) * 2 ** o
            out += amp * np.sin(p @ k * 2.1 + rng.uniform(0, 6.3) + 1.3 * np.sin(p @ rng.normal(0, 1, 3) * 2 ** o + rng.uniform(0, 6.3))) * 0.42
        amp *= rough
    return out


def rock(kind, c, r, bone_, seed, turn=None, planes=16, round_=0.045, rough=0.035, n=26, flat=(), marks=None, keep=0.66):
    """A stone round c with half sizes r. `planes`: how many faces it broke along; `round_`: how worn its edges are; `rough`: its weathering, both in
    shares of its size. `flat`: more planes, (way, how far from the middle 0..1), where it lies against another."""
    rng = np.random.default_rng(seed)
    P, Fc = ball_mesh(n)
    ways = rng.normal(0, 1, (planes, 3))
    ways /= np.linalg.norm(ways, axis=1, keepdims=True)
    for _ in range(6):                                                       # spread them, or it comes out as a wedge
        push = ways[:, None] - ways[None]
        push /= np.maximum((push ** 2).sum(-1, keepdims=True), 0.02) ** 1.5
        ways += push.sum(1) * 0.02
        ways /= np.linalg.norm(ways, axis=1, keepdims=True)
    far = rng.uniform(keep, 1.0, planes)
    for w, d in flat:
        ways, far = np.vstack([ways, unit(w)]), np.r_[far, d]
    reach = (P @ ways.T) / far                                               # one over the way out to each plane
    q = 1.0 / round_
    out = 1.0 / np.maximum(np.log(np.exp(np.clip(reach * q, -60, 60)).sum(1)) / q, 0.45)
    out *= 1 + rough * noise3(P * 1.6, seed + 1, 5, 0.6) + rough * 0.5 * np.minimum(0, noise3(P * 5, seed + 2, 3) - 0.35)
    pts = P * out[:, None] * V(np.broadcast_to(r, 3), float)
    if turn is not None:
        pts = pts @ np.asarray(turn).T
    edge = np.sort(reach, axis=1)
    edge = np.clip(1 - (edge[:, -1] - edge[:, -2]) / 0.10, 0, 1)
    K.put(kind, pts + V(c, float), Fc, bone_, {"edge": edge, "make": rng.uniform(0, 1), **(marks or {})})
    return pts + V(c, float)


def shard(kind, at, way, long, wide, bone_, seed, sides=6, tip=0.10, up=(0, 0, 1), marks=None, base=0.75):
    """A crystal from `at` along `way`: uneven sides, widest a third up, ending off its middle."""
    rng = np.random.default_rng(seed)
    T = K.turn_to(way, up if abs(unit(way) @ unit(up)) < 0.95 else (0.4, 0.8, 0.1))
    g = np.sort((np.arange(sides) + rng.uniform(-0.28, 0.28, sides)) / sides * 2 * math.pi)
    r = wide * rng.uniform(0.75, 1.15, sides)
    rows = ((0.0, base), (0.30, 1.0), (rng.uniform(0.62, 0.78), 0.80), (1.0, tip))
    lean = rng.uniform(-0.25, 0.25, 2) * wide
    pts, faces = [], []
    ring = []
    for t, w in rows:
        cut = rng.uniform(-0.10, 0.10, sides) * (0.2 < t < 1.0) + (0.10 * np.cos(g + rng.uniform(0, 6)) if t == 1.0 else 0)
        ring.append(V([V(at, float) + T[:, 2] * long * (t + cut[i]) + T[:, 0] * (math.cos(g[i]) * r[i] * w + lean[0] * t) + T[:, 1] * (math.sin(g[i]) * r[i] * w + lean[1] * t) for i in range(sides)]))
    def face(p):
        k = len(pts)
        pts.extend(p)
        faces.append(tuple(range(k, k + len(p))))
    for a, b in zip(ring[:-1], ring[1:]):
        for i in range(sides):
            j = (i + 1) % sides
            face([a[i], a[j], b[j], b[i]])
    face(ring[0][::-1]), face(ring[-1])
    K.put(kind, V(pts), faces, bone_, {"make": rng.uniform(0, 1), "edge": 0, **(marks or {})})


def sheet(kind, spot, nu, nv, thick, bone_, marks=None, bevel=0.35):
    """A curved plate: `spot(u, v)` (0..1 each, arrays) is its outer face; `thick` inwards, its rim rolled over."""
    u, v = (q.ravel() for q in np.meshgrid(np.linspace(0, 1, nu + 1), np.linspace(0, 1, nv + 1), indexing="ij"))
    e = 1e-3
    P = spot(u, v)
    N = np.cross(spot(u + e, v) - spot(u - e, v), spot(u, v + e) - spot(u, v - e))
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
    q = np.arange((nu + 1) * (nv + 1)).reshape(nu + 1, nv + 1)
    f = np.stack([q[:-1, :-1], q[1:, :-1], q[1:, 1:], q[:-1, 1:]], -1).reshape(-1, 4)
    rim = np.r_[q[:-1, 0], q[-1, :-1], q[:0:-1, -1], q[0, :0:-1]]
    m, n = len(P), len(rim)
    mid = P.mean(0)
    inn = P[rim] + (mid - P[rim]) / np.maximum(np.linalg.norm(mid - P[rim], axis=1, keepdims=True), 1e-9) * -thick * bevel - N[rim] * thick * bevel
    low = inn - N[rim] * thick * (1 - 2 * bevel)
    pts = np.concatenate([P, P - N * thick, inn, low])
    faces = [tuple(t) for t in f] + [tuple(t[::-1] + m) for t in f]
    r = np.arange(n)
    j = (r + 1) % n
    faces += list(zip(rim[r], 2 * m + r, 2 * m + j, rim[j])) + list(zip(2 * m + r, 2 * m + n + r, 2 * m + n + j, 2 * m + j)) + list(zip(2 * m + n + r, m + rim[r], m + rim[j], 2 * m + n + j))
    K.put(kind, pts, [tuple(int(x) for x in t) for t in faces], bone_, {"px": np.r_[u, u, u[rim], u[rim]], "py": np.r_[v, v, v[rim], v[rim]], "edge": np.r_[np.zeros(2 * m), np.ones(2 * n)], "make": (marks or {}).get("make", 0), **(marks or {})})
    return P.reshape(nu + 1, nv + 1, 3), N.reshape(nu + 1, nv + 1, 3)


def rivet(kind, at, out, r, bone_, n=9):
    T = K.turn_to(out)
    prof = ((1.15, -0.25), (1.15, 0.05), (1.0, 0.12), (0.86, 0.42), (0.52, 0.66), (0.0, 0.74))
    pts = [V(at) + T[:, 2] * h * r + (T[:, 0] * math.cos(g) + T[:, 1] * math.sin(g)) * w * r for w, h in prof for g in np.arange(n) / n * 2 * math.pi]
    K.put(kind, pts, [(a * n + i, a * n + (i + 1) % n, a * n + n + (i + 1) % n, a * n + n + i) for a in range(len(prof) - 1) for i in range(n)], bone_, {"edge": 0, "make": 0})


def between(a, b, up=(0, 0, 1)):
    """Columns x, y, z with z from a to b, for `turn`."""
    return K.turn_to(V(b, float) - V(a, float), up)


def beam(kind, line, w, h, bone_, seed, up=(0, 0, 1), taper=1.0, chew=0.0035, marks=None):
    """Hewn timber along `line`: w by h (half sizes), its edges taken off with an adze, its ends sawn a little askew."""
    rng = np.random.default_rng(seed)
    line = bend(line, 7) if len(line) > 2 else V([V(line[0], float) + (V(line[1], float) - V(line[0], float)) * t for t in np.linspace(0, 1, 9)])
    d = np.gradient(line, axis=0)
    d /= np.linalg.norm(d, axis=1, keepdims=True)
    e = 0.24
    out = [(-1, -1 + e), (-1, 0), (-1, 1 - e), (-1 + e, 1), (0, 1), (1 - e, 1), (1, 1 - e), (1, 0), (1, -1 + e), (1 - e, -1), (0, -1), (-1 + e, -1)]
    n, pts, px, py = len(out), [], [], []
    x = unit(np.cross(up, d[0])) if np.linalg.norm(np.cross(up, d[0])) > 0.05 else unit(np.cross((0.2, 1, 0.1), d[0]))
    lean = rng.uniform(-0.25, 0.25, 4)
    L = np.r_[0, np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))]
    for i, p in enumerate(line):
        x = unit(x - d[i] * (x @ d[i]))
        y = np.cross(d[i], x)
        s = 1 + (taper - 1) * i / (len(line) - 1)
        for j, (a, b) in enumerate(out):
            c = chew * (math.sin(5.1 * L[i] / max(w, h) + j * 1.7 + seed) + rng.normal(0, 0.5))
            skew = (lean[0] * a * w + lean[1] * b * h if i == 0 else lean[2] * a * w + lean[3] * b * h if i == len(line) - 1 else 0)
            pts.append(p + x * a * (w * s + c) + y * b * (h * s + c) + d[i] * skew)
            px.append(L[i]), py.append(j / n)
    m = len(line)
    faces = [(i * n + j, i * n + (j + 1) % n, i * n + n + (j + 1) % n, i * n + n + j) for i in range(m - 1) for j in range(n)]
    k = len(pts)
    for i, flip in ((0, 1), (m - 1, 0)):                                      # sawn ends: end grain, of their own points so the edge stays sharp
        ring = pts[i * n:i * n + n]
        c = np.mean(ring, 0)
        q = len(pts)
        pts += ring + [c]
        px += [L[i]] * (n + 1)
        py += [j / n for j in range(n)] + [0]
        faces += [((q + (j + 1) % n, q + j, q + n) if flip else (q + j, q + (j + 1) % n, q + n)) for j in range(n)]
    K.put(kind, V(pts), [tuple(f) for f in faces][:], bone_, {"px": px, "py": py, "edge": np.r_[np.zeros(k), np.ones(len(pts) - k)], "make": rng.uniform(0, 1), **(marks or {})})
    return line


def ring(c, axis, rx, ry, spot=None):
    """`spot(a)` round an oval, for hoops and lashings."""
    T = K.turn_to(axis, (0, 1, 0.01))
    return lambda a: V(c) + np.outer(np.cos(a) * rx, T[:, 0]) + np.outer(np.sin(a) * ry, T[:, 1])


def lashing(kind, a, b, r0, r1, turns, thick, bone_, seed=0):
    """Rope wound from a to b round something r0 to r1 thick."""
    a, b = V(a, float), V(b, float)
    T = K.turn_to(b - a, (0, 1, 0.01))
    t = np.linspace(0, 1, turns * 14)
    g = t * turns * 2 * math.pi + seed
    r = r0 + (r1 - r0) * t + 0.12 * thick * np.sin(g * 3.1)
    K.cord(kind, a + np.outer(t, b - a) + np.outer(np.cos(g) * r, T[:, 0]) + np.outer(np.sin(g) * r, T[:, 1]), thick, bone_, 7)


__all__ = ["K", "V", "bend", "unit", "rock", "shard", "sheet", "rivet", "between", "noise3", "ball_mesh", "beam", "ring", "lashing"]
