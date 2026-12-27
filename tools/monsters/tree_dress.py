"""What grows on a walking tree: leaves, bracket fungus, moss beards and creepers, as hard pieces (pieces.py)."""
import math

import numpy as np

import pieces as K
from sculpt import V, bend, unit

TAU = 2 * math.pi


def leaf(at, way, face, long, bone_, old, wide=0.25, kind="leaf"):
    d = unit(way)
    x = unit(np.cross(d, face))
    n = np.cross(x, d)
    pts, px, py = [], [], []
    for t, w in ((0.0, 0.015), (0.30, wide * 0.8), (0.68, wide), (1.05, 0.0)):
        for q in (-1, 0, 1):
            pts.append(V(at) + d * long * t + x * q * w * long + n * long * (0.10 * abs(q) * (w > 0.1) - 0.24 * t * t))
            px.append(q), py.append(t)
    K.put(kind, pts, [(i * 3 + j, i * 3 + j + 1, i * 3 + j + 4, i * 3 + j + 3) for i in range(3) for j in range(2)], bone_, {"px": px, "py": py, "make": old})


def bracket(at, out, size, bone_, rng):
    """A shelf of fungus: half a disc, thick at the wood, rings on top."""
    o = unit(V((out[0], out[1], 0.0)))
    s = V((-o[1], o[0], 0))
    n, m = 14, 4
    pts, px = [], []
    lob = rng.uniform(0, 6.3)
    for low in (0, 1):
        for i in range(m + 1):
            r = i / m
            for j in range(n + 1):
                g = math.pi * (j / n - 0.5)
                rr = size * r * (1 + 0.07 * math.sin(5 * g + lob))
                z = -0.30 * size * (1 - r) ** 1.3 - 0.05 * size if low else 0.10 * size * (1 - r) - 0.05 * size * r * r
                pts.append(V(at) - o * size * 0.12 + o * math.cos(g) * rr + s * math.sin(g) * rr * 1.15 + V((0, 0, z)))
                px.append(r * (1 - 0.5 * low))
    k = (m + 1) * (n + 1)
    f = [(i * (n + 1) + j, i * (n + 1) + j + 1, (i + 1) * (n + 1) + j + 1, (i + 1) * (n + 1) + j) for i in range(m) for j in range(n)]
    faces = [q[::-1] for q in f] + [tuple(x + k for x in q) for q in f] + [(m * (n + 1) + j, m * (n + 1) + j + 1, k + m * (n + 1) + j + 1, k + m * (n + 1) + j) for j in range(n)]
    K.put("fungus", pts, faces, bone_, {"px": px, "make": rng.uniform(0, 1)})


def dress(path, ends, R, at, on_skin):
    rng = np.random.default_rng(5)
    for p, d, b in ends:
        for _ in range(3):
            g = R.uniform(0, TAU)
            leaf(p, unit(d * 0.6 + V((math.cos(g), math.sin(g), R.uniform(-0.6, 0.4)))), unit(V((R.gauss(0, 0.4), R.gauss(0, 0.4), 1))), R.uniform(0.12, 0.20), b, R.random(), 0.22)
    where = lambda z: "Body" if z < 2.45 else "Trunk1" if z < 3.25 else "Trunk2"
    for a0, z0, n in ((0.5, 2.5, 6), (2.6, 3.1, 5), (3.9, 2.2, 4), (5.6, 2.3, 4)):         # shelves, in families
        for i in range(n):
            a, z = a0 + R.gauss(0, 0.16), z0 + i * 0.13 + R.gauss(0, 0.02)
            o = V((math.cos(a), math.sin(a), 0))
            p = on_skin(at(z), o, 1.0, 0.0, True)
            if p is not None:
                bracket(p, o, R.uniform(0.09, 0.19) * (1.1 - 0.1 * i), where(z), rng)
    for _ in range(170):                                                     # moss and old man's beard from the mouth, the brow and the boughs
        if R.random() < 0.30:
            s = R.choice((-1, 1))
            z = R.uniform(2.6, 3.3)
            p, b, l = on_skin(at(z), (s * R.uniform(0.25, 0.9), -1, 0), 1.0), "Trunk2" if z > 3.25 else "Trunk1", R.uniform(0.2, 0.6)
        else:
            q, d, b = ends[R.randrange(len(ends))]
            p, l = q, R.uniform(0.2, 0.7)
        o = V((R.gauss(0, 0.05), R.gauss(-0.02, 0.05), 0))
        line = bend([p, p + o * 0.6 + V((0, -0.03 if b[0] == "T" else 0, -l * 0.4)), p + o + V((0, 0, -l))], 6)
        K.cord("beard", line, np.linspace(0.010, 0.003, len(line)) * R.uniform(0.6, 1.3), b, 4)
    for _ in range(9):                                                       # a creeper that went up it when it stood still
        a, z = R.uniform(0, TAU), 1.9
        line, tw = [], R.uniform(-1, 1)
        while z < 4.1:
            o = V((math.cos(a), math.sin(a), 0))
            p = on_skin(at(z), o, 1.0, 0.006, True)
            if p is not None and not (abs(p[0]) < 0.42 and p[1] < -0.3 and z > 3.05):
                line.append((p, o, z))
            elif len(line) < 6:
                line = []
            else:
                break
            z += 0.055
            a += tw * 0.05 + R.gauss(0, 0.06)
        for i in range(0, len(line) - 5, 5):
            seg = line[i:i + 6]
            K.cord("beard", [q[0] for q in seg], 0.011, where(seg[0][2]), 5)
            for p, o, zz in seg:
                for _ in range(3):
                    g = R.uniform(0, TAU)
                    leaf(p + o * 0.01, unit(V((-o[1] * math.cos(g), o[0] * math.cos(g), math.sin(g))) + o * 0.35), o, R.uniform(0.07, 0.13), where(zz), R.random() * 0.8, 0.36)
    from stones import ball_mesh
    P, F = ball_mesh(10)
    for c, r in (((0.205, -0.475, 3.85), 0.034), ((-0.19, -0.485, 3.69), 0.030)):      # a drop of amber far down in each
        K.put("resin", P * r + V(c), F, "Trunk2", {})
    K.add_to(path)
