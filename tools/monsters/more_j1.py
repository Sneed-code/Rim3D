"""Surface tools for Slip and Calving. Distances in metres."""

import os
import numpy as np
from scipy.ndimage import map_coordinates
from scipy.spatial import cKDTree
import sculpt as sc
import pieces as K
from stones import V, unit, rock, ball_mesh, noise3, sheet, shard

look = os.getenv("LOOK")
rng = np.random.default_rng(427)
U = rng.uniform
Z = V([0.0, 0.0, 1.0])


def surface(c, d, reach):
    # First exit, so a press never jumps across to another limb.
    r = np.arange(0, reach, 0.003)
    q = c + d * r[:, None]
    vals = map_coordinates(sc.F, ((q - sc.LO) / sc.STEP).T, order=1, cval=1)
    i = np.argmax(vals > 0)
    if not i:
        return None
    return q[i] - d * 0.003 * vals[i] / (vals[i] - vals[i - 1])


def strips(a, b, r, bone, count):
    axis = unit(b - a)
    X, Y, _ = sc.frame(axis, (0, -1, 0.1)).T

    def sample(t, g):
        d = X * np.sin(g) + Y * np.cos(g)
        return surface(a + t * (b - a), d, r * 1.55), d

    # Sloping laps with a torn lip and pinched indentations.
    for j in range(count):
        t = (j + 0.5) / count
        start = U(-3, 1)
        phase = U(0, 6)
        pts = []
        for g in np.linspace(start, start + U(3.7, 6.3), int(r * 180)):
            p, d = sample(t + (0.044 * np.sin(g + phase) + 0.015 * np.sin(3 * g + phase)) / np.linalg.norm(b - a), g)
            if p is not None:
                pts.append((p, d))
        w = U(0.026, 0.061)
        for i, ((p, d), (q, e)) in enumerate(zip(pts, pts[1:])):
            if np.linalg.norm(p - q) > 0.105:
                continue
            h = w * (0.76 + 0.24 * np.sin(i * 0.63 + phase))
            sc.cone(p - d * 0.015, q - e * 0.015, h, h * 0.94, 0.014, flat=(axis, 0.74))
        for i, (p, d) in enumerate(pts):
            if i % 3 == 1 and U() < 0.62:
                sc.ball(
                    p + d * (w - 0.009) + axis * 0.014,
                    (0.026, 0.042, 0.021),
                    0.012,
                    sc.frame(d, axis + X * 0.32),
                    sc.cut,
                )
            if i and np.linalg.norm(p - pts[i - 1][0]) < 0.10:
                sc.cone(pts[i - 1][0] - axis * w * 0.58, p - axis * w * 0.58, 0.009, 0.011, 0.006, op=sc.cut)
    # A wooden rib skims high spots, leaving a planar stroke between rolled edges.
    if count > 1:
        p, d = sample(0.51, U(-0.97, 0.56))
        if p is not None:
            T = sc.frame(d, axis + 0.28 * X)
            reg, grid = sc.near(p - 0.17, p + 0.17, 0.008)
            x, y, z = np.moveaxis((grid - p) @ T, -1, 0)
            bevel = np.maximum(abs(x) - 0.073, abs(y) - 0.127)
            sc.cut(reg, np.maximum(np.maximum(bevel, z - 0.065), -z - 0.017 + 0.0014 * np.sin(625 * x)), 0.009)
            sc.mark("press", p, 0.116)
    for j in range(count + 1):
        g = U(-1.6, 1.6) if j % 3 else U(2, 4)
        t = U(0.12, 0.86)
        p, d = sample(t, g)
        if p is None:
            continue
        T = sc.frame(d, axis + X * U(-0.6, 0.6))
        if j % 2:
            sc.ball(p - d * 0.012, (U(0.064, 0.116), U(0.09, 0.16), 0.04), 0.008, T)
        else:
            sc.ball(p + d * 0.019, (0.083, 0.102, 0.038), 0.015, T, sc.cut)
            sc.mark("press", p, 0.09)
        for i in range(int(U(1, 5))):
            offset = T[:, 0] * (i - 1.5) * 0.032 + T[:, 1] * U(0.027, 0.058)
            sc.ball(p + offset + d * U(0.009, 0.025), (0.019, U(0.024, 0.055), U(0.016, 0.031)), 0.011, T, sc.cut)
    # Finger combs drawn across the joins
    for g in (U(-0.85, 0.45), U(1.2, 2.2), U(-3.5, -2)):
        t = U(0.05, 0.54)
        sweep = U(-0.69, 0.69)
        for i in range(4):
            prev = None
            for f in np.linspace(0, 1, 13):
                p, d = sample(t + 0.41 * f, g + sweep * f + 0.11 * np.sin(4 * f) + (i - 1.5) * 0.029 / r)
                if p is None:
                    continue
                q = p + d * 0.002
                if prev is not None and np.linalg.norm(q - prev) < 0.091:
                    sc.cone(prev, q, 0.013, 0.014, 0.005, op=sc.cut)
                prev = q
    for i in range(count * 8):
        p, d = sample(U(0.1, 0.91), U(-3.1, 3.1))
        if p is None:
            continue
        anchor = bone
        if bone == "Belly":
            anchor = "Chest" if p[2] > 1.66 else "Body" if p[2] < 1.4 else bone
        inclusion(p, d, anchor, i)


def inclusion(p, d, bone, i):
    T = sc.frame(d, Z)
    x, y, _ = T.T
    g = U(0, 6.28)
    u = x * np.cos(g) + y * np.sin(g)
    if i % 4 == 0:
        r = U(0.009, 0.026)
        rock("grit", p - d * r * 0.47, (r, 0.73 * r, 0.68 * r), bone, int(U(1, 50000)), T, n=4, rough=0.075)
    elif i % 19 == 0:
        # Fluted freshwater shell
        def shell(a, b):
            t = (a - 0.5) * 1.63
            h = 0.024 * np.maximum(0, np.sin(np.pi * b)) ** 0.62 * (0.92 + 0.08 * np.cos(48 * t))
            return (
                p
                + np.outer((0.011 + 0.05 * b) * np.sin(t), x)
                + np.outer(0.055 * b * np.cos(t) - 0.028, y)
                + np.outer(h - 0.004, d)
            )

        sheet("shell", shell, 38, 9, 0.003, bone)
    else:
        r = U(0.0013, 0.0046)
        for j in range(1 + i % 3):
            q = p - d * 0.013 + u * j * 0.005
            v = unit(u + x * U(-0.4, 0.4) + y * U(-0.4, 0.4)) * U(0.023, 0.085)
            K.cord(
                "reed",
                [q, q + v * 0.45 + d * 0.017, q + v + d * U(0.016, 0.037)],
                [r, r * 0.93, r * U(0.24, 0.86)],
                bone,
            )


def handbuild():
    strips(V([0.0, -0.04, 1.05]), V([0.0, 0.0, 2.015]), 0.44, "Belly", 6)
    for s, m in [(1, "L"), (-1, "R")]:
        for arm, a, b, c in [
            ("Arm", V([s * 0.55, 0.03, 1.94]), V([s * 0.80, 0.06, 1.38]), V([s * 0.78, -0.25, 0.86])),
            ("", V([s * 0.23, 0.03, 1.02]), V([s * 0.33, -0.10, 0.58]), V([s * 0.34, 0.05, 0.17])),
        ]:
            strips(a, b, 0.205, arm + m + "_Upper", 3)
            strips(b, c, 0.19, arm + m + "_Fore", 3)
            if arm:
                strips(c, c + V([0, -0.06, -0.166]), 0.16, arm + m + "_Hand", 1)
            for joint in (b, c):
                sc.mark("wet", joint, 0.205)
        x = 0.008 + s * 0.074
        z = 2.251 + 0.018 * s
        sc.cone((x, -0.494, z), (x + 0.012 * s, -0.373, z - 0.022), 0.036 + 0.007 * s, 0.024, 0.011, op=sc.cut)
        sc.mark("deep", (x, -0.402, z - 0.014), 0.056)
    sc.chain(
        [(-0.117, -0.391, 2.116), (-0.043, -0.435, 2.145), (0.024, -0.421, 2.135), (0.081, -0.414, 2.106)],
        [0.009, 0.018, 0.021, 0.009],
        0.008,
        flat=((0, 1, 0), 2.7),
        op=sc.cut,
    )
    sc.mark("deep", (0, -0.401, 2.13), 0.072)
    if look == "terracotta":
        for _ in range(14):
            p = V([U(0.45, 0.61), U(-0.171, -0.114), U(2.015, 2.108)])
            radius = U(0.045, 0.084)
            sc.ball(p, radius, 0.004, op=sc.cut)
            sc.mark("core", p, radius * 1.25)

    def lead(a, b):
        return np.stack(
            [
                0.095 * (a - 0.5) * (1 - 0.18 * b) + 0.031 * b + 0.002 * np.sin(28 * b + 3 * a),
                -0.411 - 0.122 * np.sin(1.86 * b) - 0.011 * a + 0.004 * np.cos(7 * a + b * 4),
                2.132 - 0.171 * abs(b) ** 1.78 + 0.015 * a * b + 0.003 * np.sin(14 * a + 8 * b),
            ],
            1,
        )

    sheet("lead", lead, 24, 42, 0.006, "Jaw")

    def sherd(a, b):
        return np.stack(
            [
                0.08 * a + 0.119 + 0.041 * b + 0.005 * np.sin(17 * b),
                -0.483 + 0.053 * a + 0.026 * b - 0.016 * np.sin(3 * a),
                1.246 + 0.093 * b + 0.021 * a + 0.005 * np.cos(16 * a),
            ],
            1,
        )

    sheet("sherd", sherd, 16, 12, 0.014, "Body")


def drying(P, N, m):
    # Distance between nearest nuclei in warped clay. Lift the lips either side of a split.
    sites = rng.uniform([-1.3, -0.8, -0.2], [1.3, 0.9, 2.7], (5600, 3))
    warp = V([noise3(P * 6, i, 3) for i in range(3)]).T
    dist = cKDTree(sites).query(P + 0.013 * warp, 2)[0]
    gap = dist[:, 1] - dist[:, 0]
    dry = np.clip(0.64 + noise3(P * 1.65, 13) * 0.56 + 0.25 * N[:, 2] - 1.15 * m["wet"] - 0.42 * m["press"], 0, 1)
    lip = 0.006 * np.exp(-(((gap - 0.021) / 0.014) ** 2)) - 0.009 * np.exp(-((gap / 0.008) ** 2))
    return dry * lip + 0.0027 * warp[:, 1] + 0.0016 * noise3(P * 23, 22, 2), dict(
        dry=dry, split=np.exp(-((gap / 0.009) ** 2))
    )


def serac(c, r, b, turn=None, n=22, flat=(), planes=None):
    """Jointed blocks cleave on two nearly parallel families of planes."""
    c, r = V(c, float), V(r, float)
    head = b == "Head" and c[2] > 2
    foot = b in ("L_Hand", "R_Hand")
    if b == "Body":
        r *= (0.81, 0.91, 1.02)
    if b == "Chest":
        r *= (0.88, 0.92, 1.08)
    n = 80 if head else min(n, 26)
    P, F = ball_mesh(n)
    seed = int(U(10000, 50000))
    axes = np.vstack((np.eye(3), -np.eye(3)))
    normals = rng.normal(size=(13, 3))
    normals /= np.linalg.norm(normals, axis=1, keepdims=True)
    reach = np.column_stack((P @ axes.T, P @ normals.T / U(1.04, 1.52, 13)))
    pts = P / np.sum(np.maximum(reach, 0) ** 36, axis=1, keepdims=True) ** (1 / 36)
    x, y, z = pts.T.copy()
    if not head:
        slope = U(-0.42, 0.42)
        pts[:, 0] = x * (0.87 + 0.16 * z) + z * slope
        pts[:, 1] = y * (0.88 - 0.11 * z) + z * U(-0.31, 0.31)
        pts[:, 2] = z + 0.12 * x - 0.09 * y
    pts *= r
    if turn is not None and b != "Head":
        pts = pts @ turn.T
    pts += c
    swell = noise3(pts * 9, seed)
    scale = 0.0022 if head else 0.0064
    pts += P * (scale * swell + 0.0017 * noise3(pts * 25, seed + 1))[:, None]
    if foot:
        pts[:, 2] = np.maximum(pts[:, 2], 0.008 + 0.06 * pts[:, 2])
    edge = np.sort(reach, axis=1)
    marks = {"edge": np.clip(1 - (edge[:, -1] - edge[:, -2]) * 9, 0, 1), "make": U()}
    if head:
        # Carve into the front surface and light only the fractured floor.
        X, Y, H = pts.T
        d = np.hypot((abs(X) - 0.088) / 0.058, (H - 2.153 - 0.17 * abs(X)) / 0.041)
        d += 0.077 * swell
        depth = np.clip(1.14 - d * 0.96, 0, 1) * np.clip((-Y - 0.69) * 10, 0, 1)
        depth = depth**2 * (3 - 2 * depth)
        pts[:, 1] += 0.083 * depth
        marks["well"] = depth
        for s in (-1, 1):
            for j in range(4):
                centre = V([s * 0.088 + 0.005 * (j - 1.5), -0.749 + 0.001 * j, 2.168 + 0.002 * j])
                shard("eye", centre, (s * 0.32, -0.5, 1), 0.006 + 0.004 * (j % 3), 0.005, b, 103 + 8 * s + j, 5, 0.34)
    K.put("ice", pts, F, b, marks)
    if not foot:
        # Drips rooted in downward facing facets, concentrated on the lip.
        m = pts[F]
        N = np.cross(m[:, 1] - m[:, 0], m[:, 3] - m[:, 0])
        underside = m[N[:, 2] < -0.35 * np.linalg.norm(N, axis=1)].mean(1)
        for p in rng.choice(underside, int(r.sum() * 24)):
            w = U(0.005, 0.019)
            h = min(p[2] - 0.018, U(0.038, 0.179))
            if h < 0.025:
                continue
            line = [p + Z * 0.009, p - Z * h * 0.14, p - Z * h * 0.43, p - Z * h * 0.72, p - Z * h]
            K.cord("ice", line, w * V([1.34, 0.91, 0.68, 0.49, 0.07]), b, 8, {"edge": 0.43, "make": U()})
    # Companion lamellae shear off the sides.
    if b != "Head" and not foot:
        A = np.eye(3) if turn is None else turn
        for i in range(6):
            s = 1 if i % 2 else -1
            root = c + A @ V([r[0] * U(-0.8, 0.8), -r[1] * U(0.51, 0.86), r[2] * U(-0.56, 0.5)])
            way = A @ V([s * 0.36, -0.37, U(0.66, 1.15)])
            length = U(0.55, 1.38) * r[2]
            if c[2] < 0.5:
                length = min(length, (root[2] - 0.06) / max(0.1, -unit(way)[2]))
            shard("ice", root, way, length, U(0.17, 0.37) * r[0], b, seed + i, 5, U(0.03, 0.43))
    count = 85 if look == "moraine" else 9
    for p in rng.choice(pts, count):
        if abs(p[2] - c[2] - 0.28 * (p[0] - c[0])) > 0.062:
            continue
        w = U(0.004, 0.024 if look == "moraine" else 0.013)
        rock("grit", p, (w, 0.76 * w, 0.59 * w), b, int(U(1, 50000)), n=3, rough=0.079)
