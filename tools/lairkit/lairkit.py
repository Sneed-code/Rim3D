"""Models what stands in the great insect lair (docs/design/insect-lair.md "What stands in it"): egg clutches, wrapped bodies,
jelly combs, resin ribs, shed shells, bones, resin strings, glowing pods, roots. Made by rule from a seed with the cave kit's
tools (tools/cavekit/cavekit.py) and painted with the same photo-scanned surfaces. Metres, z up, front to -Y (the back stands
against the wall), bottom centre at the origin; strands and roots hang from the origin, a metre long.

blender -b -P tools/lairkit/lairkit.py -- <out folder> <scan folder> [size=2048] [Name ...]   writes <out>/<Name>/<Name>.glb
blender -b -P tools/lairkit/lairkit.py -- <Rim3D_Codex> <scan folder> prep [Name ...]         then the game files too"""
import importlib.util
import math
import os
import sys

import bpy
import mathutils
import mathutils.kdtree
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
_spec = importlib.util.spec_from_file_location("cavekit", os.path.join(ROOT, "tools", "cavekit", "cavekit.py"))
C = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(C)
V = mathutils.Vector

C.SCANS.update({"Leather021": ("acg", 0.35), "Leather037": ("acg", 0.30), "bark_willow_02": ("ph", 0.8)})


# --- Shapes ---------------------------------------------------------------------------------------------------------
def tube(k, points, radii, kind, sides=14, lump=0.0, ribs=0.0, flat=1.0, smooth=True, step=0.012, exact=False):
    """A bent, uneven tube through `points`. lump: how far its skin swells, as a share of its radius; ribs: rings along it.
    exact: `points` are its rings as they stand."""
    p = np.array([list(q) for q in points], float)
    r = np.array(radii, float)
    long = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
    n = max(6, int(long[-1] / max(step, r.mean() * 0.55)))
    t = np.linspace(0, long[-1], n)
    if exact:
        n, t = len(p), long
    # Smooth through the points.
    c = np.stack([np.interp(t, long, p[:, a]) for a in range(3)], 1)
    for _ in range(0 if exact else max(2, n // 9)):
        c[1:-1] = (c[:-2] + c[1:-1] * 2 + c[2:]) / 4
    r = np.interp(t, long, r)
    way = np.gradient(c, axis=0)
    way /= np.linalg.norm(way, axis=1)[:, None] + 1e-9
    side = np.cross(way[0], [0.3, 0.9, 0.2])
    vs, seed = [], k.rng.randrange(9999)
    for i in range(n):
        side = side - way[i] * side.dot(way[i])
        side /= np.linalg.norm(side) + 1e-9
        up = np.cross(way[i], side)
        a = np.arange(sides) * math.tau / sides
        vs.append(c[i] + (np.cos(a)[:, None] * side + np.sin(a)[:, None] * up * flat) * r[i])
    vs = np.concatenate(vs)
    mid = np.repeat(c, sides, 0)
    if lump or ribs:
        size = max(0.03, r.mean() * 2.2)
        k2 = 1 + lump * C.fbm(vs, size, seed, 3) + ribs * np.repeat(np.sin(t / max(0.01, r.mean() * 1.3) * 2.2 + C.noise(c, 0.3, seed) * 2), sides)
        vs = mid + (vs - mid) * k2[:, None]
    fs = [((i - 1) * sides + j, (i - 1) * sides + (j + 1) % sides, i * sides + (j + 1) % sides, i * sides + j) for i in range(1, n) for j in range(sides)]
    fs += [tuple(range(sides))[::-1], tuple(range((n - 1) * sides, n * sides))]
    return k.add(vs, fs, kind, smooth=smooth)


def egg(k, at, high, wide, lean=(0, 0), hatched=False):
    """A leathery sac: fat below, a puckered tip with five folds. Hatched: torn open, its rim curled out."""
    rng, n, sides = k.rng, 34, 40
    seed = rng.randrange(9999)
    top = 0.70 if hatched else 1.0
    z = np.linspace(0, top, n)
    body = np.sqrt(np.clip(1 - ((z - 0.40) / 0.62) ** 2, 0, 1)) * (1 - 0.20 * z)
    rows = []
    for i in range(n):
        a = np.arange(sides) * math.tau / sides
        r = np.full(sides, body[i] * wide)
        fold = np.clip((z[i] - 0.45) / 0.5, 0, 1)
        r = r * (1 - 0.16 * fold * (0.5 + 0.5 * np.cos(a * 5 + seed)) ** 3)
        if hatched and i > n - 7:
            tear = 0.5 + 0.5 * np.cos(a * 5 + seed) + 0.3 * np.cos(a * 11 + seed)
            r = r * (1 + 0.055 * (i - n + 7) * (1.2 - 0.5 * tear))
            h = z[i] * high * (1 + 0.05 * (1.2 - tear))
        else:
            h = np.full(sides, z[i] * high)
        rows.append(np.stack([np.cos(a) * r + lean[0] * z[i] ** 2, np.sin(a) * r + lean[1] * z[i] ** 2, h], 1))
    vs = np.concatenate(rows)
    out = vs - np.array([0, 0, high * 0.4])
    out /= np.linalg.norm(out, axis=1)[:, None] + 1e-9
    veins = np.exp(-(C.fbm(vs + seed, wide * 1.1, seed, 2) / 0.05) ** 2)
    vs = vs + out * (0.0045 * veins + 0.010 * C.fbm(vs, wide * 1.6, seed + 5, 2))[:, None]
    vs = vs + np.array([at[0], at[1], at[2] - 0.03])
    fs = [((i - 1) * sides + j, (i - 1) * sides + (j + 1) % sides, i * sides + (j + 1) % sides, i * sides + j) for i in range(1, n) for j in range(sides)]
    if hatched:  # its inside
        q = len(vs)
        inner = np.concatenate([rows[i] * np.array([0.93, 0.93, 1.0]) for i in range(n)]) + np.array([at[0], at[1], at[2] - 0.02])
        vs = np.concatenate([vs, inner])
        fs += [tuple(q + v for v in f[::-1]) for f in fs[:]]
        last = (n - 1) * sides
        fs += [(last + j, last + (j + 1) % sides, q + last + (j + 1) % sides, q + last + j) for j in range(sides)]
    else:
        fs.append(tuple(range((n - 1) * sides, n * sides)))
    k.add(vs, fs, "egg", smooth=True)


def mat_of_resin(k, radius, high=0.10, reach=6, hole=()):
    """The skin of hardened spit something stands in: thick in the middle, running out in tongues."""
    seed, n = k.rng.randrange(9999), 72
    u, v = np.meshgrid(np.linspace(-1, 1, n), np.linspace(-1, 1, n))
    p = np.stack([u.ravel() * radius, v.ravel() * radius, 0 * u.ravel()], 1)
    d = np.linalg.norm(p, axis=1) / radius
    a = np.arctan2(p[:, 1], p[:, 0])
    edge = 0.72 + 0.10 * np.cos(a * reach + seed) + 0.09 * np.cos(a * (reach * 2 + 1) + seed * 2) + 0.07 * C.noise(p, radius * 0.5, seed)
    t = np.clip(1 - d / edge, 0, 1)
    z = high * (t ** 0.55) * (1 + 0.5 * C.fbm(p, 0.22, seed, 4)) + 0.035 * np.clip(C.fbm(p, 0.11, seed + 3, 3, True), 0, 1) * (t > 0) - 0.03 * (t <= 0)
    p[:, 2] = z
    keep = t > 0
    fs = []
    for j in range(n - 1):
        for i in range(n - 1):
            q = (j * n + i, j * n + i + 1, (j + 1) * n + i + 1, (j + 1) * n + i)
            if any(keep[w] for w in q):
                fs.append(q)
    k.add(p, fs, "resin", smooth=True)


def eggs(k, count, hatched):
    mat_of_resin(k, 0.62, 0.11)
    placed = []
    for i in range(count):
        for _ in range(200):
            wide = k.rng.uniform(0.105, 0.165) * (1.12 if i < 2 else 1)
            a, r = k.rng.random() * math.tau, 0.38 * math.sqrt(k.rng.random())
            at = (math.cos(a) * r, math.sin(a) * r)
            if all(math.dist(at, q[:2]) > (wide + q[2]) * 0.93 for q in placed):
                break
        else:
            continue
        placed.append((*at, wide))
        egg(k, (*at, 0.05), wide * k.rng.uniform(2.5, 3.1), wide, (at[0] * 0.18, at[1] * 0.18), 2 <= i < 2 + hatched)
    for i, a in enumerate(placed):  # strings from egg to egg and down to the floor
        for b in placed[i + 1:]:
            if math.dist(a[:2], b[:2]) < 0.36:
                z = k.rng.uniform(0.16, 0.30)
                mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, z - 0.045)
                tube(k, [(a[0], a[1], z + 0.03), mid, (b[0], b[1], z + 0.02)], [0.020, 0.007, 0.018], "resin", 8, 0.3)
        way = math.atan2(a[1], a[0]) + k.rng.uniform(-0.4, 0.4)
        far = 0.50
        tube(k, [(a[0], a[1], 0.22), (math.cos(way) * far * 0.8, math.sin(way) * far * 0.8, 0.07), (math.cos(way) * far, math.sin(way) * far, 0.015)],
             [0.026, 0.014, 0.022], "resin", 8, 0.4)


def cocoon(k, tall, bent):
    """Somebody wrapped up standing: shoulders, hips and knees still show under the winding."""
    seed, n, sides = k.seed, 150, 72
    z = np.linspace(0, 1, n)
    wide = np.interp(z, [0, 0.03, 0.10, 0.28, 0.42, 0.52, 0.64, 0.78, 0.84, 0.885, 0.93, 0.975, 1], [0.03, 0.10, 0.125, 0.155, 0.185, 0.21, 0.20, 0.245, 0.20, 0.105, 0.115, 0.085, 0.01])
    deep = np.interp(z, [0, 0.03, 0.10, 0.28, 0.42, 0.52, 0.64, 0.78, 0.84, 0.885, 0.93, 0.975, 1], [0.03, 0.12, 0.13, 0.13, 0.145, 0.15, 0.135, 0.155, 0.14, 0.10, 0.125, 0.09, 0.01])
    vs = []
    for i in range(n):
        a = np.arange(sides) * math.tau / sides
        x, y = np.cos(a) * wide[i], np.sin(a) * deep[i]
        x = x + bent * 0.10 * math.sin(z[i] * 5.0)
        y = y + 0.10 + 0.16 * z[i] - 0.10 * math.sin(z[i] * math.pi)
        vs.append(np.stack([x, y, np.full(sides, z[i] * tall)], 1))
    vs = np.concatenate(vs)
    mid = np.repeat(np.array([[bent * 0.10 * math.sin(q * 5.0), 0.10 + 0.16 * q - 0.10 * math.sin(q * math.pi)] for q in z]), sides, 0)
    out = np.concatenate([vs[:, :2] - mid, np.zeros((len(vs), 1))], 1)
    out /= np.linalg.norm(out, axis=1)[:, None] + 1e-9
    a = np.arctan2(out[:, 1], out[:, 0])
    # Windings: bands laid one over the other at three slants, each with its own edge.
    wind = np.zeros(len(vs))
    for turns, slant, w in ((6.0, 0.55, 1.0), (8.0, -0.70, 0.85), (4.5, 1.05, 0.9)):
        q = vs[:, 2] / tall * turns + a / math.tau * (1 if slant > 0 else -1) + np.sin(a + slant * 9) * slant + 0.25 * C.noise(vs, 0.3, seed + int(turns))
        saw = q - np.floor(q)
        wind = np.maximum(wind, w * (saw ** 0.7) * np.clip((1 - saw) / 0.08, 0, 1))
    # Never tight where arms and legs lie: long hollows between them.
    limbs = np.exp(-((np.abs(a + math.pi / 2) - 0.75) / 0.16) ** 2) * np.interp(vs[:, 2] / tall, [0.35, 0.45, 0.76, 0.80], [0, 1, 1, 0])
    limbs = limbs + np.exp(-((a + math.pi / 2) / 0.17) ** 2) * np.interp(vs[:, 2] / tall, [0.0, 0.1, 0.42, 0.50], [0.6, 1, 1, 0])
    vs = vs + out * (0.034 * wind - 0.030 * limbs + 0.012 * C.fbm(vs, 0.12, seed, 3))[:, None]
    fs = [((i - 1) * sides + j, (i - 1) * sides + (j + 1) % sides, i * sides + (j + 1) % sides, i * sides + j) for i in range(1, n) for j in range(sides)]
    fs += [tuple(range(sides))[::-1], tuple(range((n - 1) * sides, n * sides))]
    k.add(vs, fs, "silk", smooth=True)
    mat_of_resin(k, 0.46, 0.12, 5)
    for i in range(17):  # guy lines back to the wall and down
        s = 1 if i % 2 else -1
        h = tall * k.rng.uniform(0.25, 0.97)
        w = float(np.interp(h / tall, z, wide)) * 0.8
        end = (s * k.rng.uniform(0.30, 0.55), 0.62, min(tall * 1.12, h + k.rng.uniform(0.05, 0.5)))
        start = (s * w, 0.12 + 0.12 * h / tall, h)
        sag = tuple((start[q] + end[q]) / 2 - (0.05 if q == 2 else 0) for q in range(3))
        tube(k, [start, sag, end], [0.016, 0.006, 0.02], "silk", 7, 0.4)


def comb(k, wide, high):
    """Jelly comb: lobes of six-sided cells grown on the wall, some full, some sealed, some broken."""
    size = 0.052
    seed = k.seed

    def lobe(cx, cz, rx, rz, back, tilt):
        step = 0.0075
        nx, nz = int(2 * rx / step), int(2 * rz / step)
        u, v = np.meshgrid(np.linspace(-rx, rx, nx), np.linspace(-rz, rz, nz))
        u, v = u.ravel(), v.ravel()
        d = np.sqrt((u / rx) ** 2 + (v / rz) ** 2) * (1 + 0.10 * C.noise(np.stack([u, v, 0 * u], 1), 0.16, seed + int(cx * 90)))
        # Distance to the middle of the nearest cell on a six-sided grid.
        gx, gy = size, size * math.sqrt(3)
        best = np.full(len(u), 9.0)
        idx = np.zeros(len(u))
        for ox, oy in ((0, 0), (gx / 2, gy / 2)):
            ix, iy = np.round((u - ox) / gx), np.round((v - oy) / gy)
            qx, qy = np.abs(u - ox - ix * gx), np.abs(v - oy - iy * gy)
            h = np.maximum(qx, qx * 0.5 + qy * math.sqrt(3) / 2)
            idx = np.where(h < best, ix * 131 + iy * 17 + ox * 999, idx)
            best = np.minimum(best, h)
        cell = C._hash(np.round(idx), np.round(idx * 0) + seed, np.round(idx * 0) + 3, 5)
        inside = np.clip((size * 0.5 - 0.006 - best) / 0.004, 0, 1)
        full = cell > 0.45
        sealed = cell > 0.80
        sink = np.where(sealed, 0.004 - 0.010 * (1 - (best / (size * 0.5)) ** 2), np.where(full, 0.016, 0.050)) * inside
        body = 0.16 * np.sqrt(np.clip(1 - np.clip(d, 0, 1) ** 2.4, 0, 1)) * (1 + 0.25 * C.noise(np.stack([u, v, 0 * u], 1), 0.22, seed + 4))
        y = back - body + sink * np.clip((1 - d) * 6, 0, 1)
        p = np.stack([cx + u, y + v * tilt, cz + v], 1)
        keep = d < 1.02
        name = np.where(full & ~sealed & (inside > 0.5), 1, 0)
        fa, fb = [], []
        for j in range(nz - 1):
            for i in range(nx - 1):
                q = (j * nx + i, j * nx + i + 1, (j + 1) * nx + i + 1, (j + 1) * nx + i)
                if keep[q[0]] and keep[q[2]]:
                    (fb if name[q[0]] and name[q[2]] and name[q[1]] and name[q[3]] else fa).append(q)
        k.add(p, fa, "wax", smooth=True)
        if fb:
            k.add(p, fb, "jelly", smooth=True)
    lobe(0, high * 0.60, wide * 0.42, high * 0.38, 0.24, 0.10)
    lobe(-wide * 0.30, high * 0.32, wide * 0.24, high * 0.25, 0.16, 0.06)
    lobe(wide * 0.31, high * 0.36, wide * 0.22, high * 0.28, 0.13, 0.05)
    mat_of_resin(k, 0.50, 0.10, 5)
    for i in range(13):  # its roots into the wall
        x = k.rng.uniform(-0.45, 0.45) * wide
        z = k.rng.uniform(0.05, 1.05) * high
        tube(k, [(x * 0.8, 0.14, z), (x, 0.30, z + 0.05), (x * 1.25, 0.60, z + k.rng.uniform(-0.1, 0.25))], [0.035, 0.022, 0.05], "resin", 9, 0.5)
    for i in range(9):  # drips
        x = k.rng.uniform(-0.38, 0.38) * wide
        z = high * k.rng.uniform(0.22, 0.42)
        long = k.rng.uniform(0.08, 0.30)
        tube(k, [(x, 0.06, z), (x, 0.05, z - long * 0.6), (x, 0.05, z - long)], [0.016, 0.007, 0.012], "jelly", 8, 0.1)


def rib(k, stems, arch):
    """A buttress of hardened spit: strands grown up the wall and over, melted into one another."""
    for i in range(stems):
        a = (i / max(1, stems - 1) - 0.5) if stems > 1 else 0
        foot = (a * 0.55 + k.rng.uniform(-0.05, 0.05), k.rng.uniform(-0.16, 0.10), -0.05)
        r = k.rng.uniform(0.055, 0.085)
        sway = k.rng.uniform(-0.07, 0.07)
        pts = [foot, (foot[0] * 0.62 + sway, 0.10, 0.55), (foot[0] * 0.34 - sway, 0.17, 1.15), (foot[0] * 0.45, 0.10, 1.75), (foot[0] * 0.9, -0.06 * arch, 2.20), (foot[0] * 1.5, -0.20 * arch, 2.50)]
        tube(k, pts, [r * 1.9, r * 1.05, r * 0.85, r * 0.95, r * 0.8, r * 0.30], "resin", 16, 0.35, 0.05)
        for _ in range(4):  # it frays into the earth: strings fanning out over wall and ceiling, no sawn-off end
            z = k.rng.uniform(1.75, 2.15)
            x = foot[0] * (0.45 + 0.45 * (z - 1.75) / 0.45)
            y = 0.10 - 0.16 * arch * (z - 1.75) / 0.45
            wide = x + k.rng.uniform(-0.42, 0.42)
            back = k.rng.uniform(-0.40 * arch, 0.22)
            tube(k, [(x, y, z - 0.10), (x * 0.6 + wide * 0.4, y * 0.6 + back * 0.4, z + 0.28), (wide, back, k.rng.uniform(2.45, 2.72))], [r * 0.75, r * 0.42, r * 0.10], "resin", 10, 0.4, 0.05)
    for i in range(stems + 1):  # cross strands
        z = k.rng.uniform(0.25, 2.2)
        s = k.rng.uniform(0.10, 0.24)
        tube(k, [(-s, 0.12, z - 0.25), (-s * 0.2, 0.07, z), (s, 0.12, z + k.rng.uniform(0.25, 0.5))], [0.045, 0.026, 0.045], "resin", 10, 0.4)
    mat_of_resin(k, 0.44, 0.16, 5)
    k.fuse(0.012, 0.012, 0.14, kind="resin")
    for i in range(14):  # thin webs and drips after the melting, or they would be swallowed
        z = k.rng.uniform(0.7, 2.3)
        x = k.rng.uniform(-0.14, 0.14)
        long = k.rng.uniform(0.15, 0.5)
        tube(k, [(x, -0.02 - 0.05 * arch, z), (x * 1.1, -0.05 - 0.05 * arch, z - long * 0.5), (x * 1.1, -0.05 - 0.05 * arch, z - long)], [0.014, 0.004, 0.009], "resin", 7, 0.2)


def plate(k, at, turn, long, wide, high, seed):
    """A shed back plate: a curved shield with growth rings and a torn edge."""
    n, m = 40, 30
    u, v = np.meshgrid(np.linspace(-1, 1, n), np.linspace(0, 1, m))
    u, v = u.ravel(), v.ravel()
    w = wide * np.sin(np.clip(v * 0.82 + 0.16, 0, 1) * math.pi) ** 0.55
    p = np.stack([np.sin(u * 1.25) * w, (v - 0.5) * long, np.cos(u * 1.25) * high * (0.55 + 0.45 * np.sin(v * math.pi)) - high * 0.32], 1)
    p[:, 2] += 0.006 * np.sin(v * 46 + 3 * np.sin(u * 2)) + 0.012 * C.fbm(p, 0.10, seed, 3) + 0.02 * np.exp(-(u / 0.07) ** 2)
    ragged = 1 + 0.10 * C.noise(p, 0.07, seed + 3) * (np.abs(u) > 0.93)
    p[:, 0] *= ragged
    m4 = mathutils.Matrix.Translation(at) @ mathutils.Euler(turn).to_matrix().to_4x4()
    q = np.array([m4 @ V(r) for r in p])
    fs = [(j * n + i, j * n + i + 1, (j + 1) * n + i + 1, (j + 1) * n + i) for j in range(m - 1) for i in range(n - 1)]
    o = k.add(q, fs, "chitin", smooth=True)
    s = o.modifiers.new("t", "SOLIDIFY")
    s.thickness = 0.011
    C.apply(o)


def leg(k, a, b, c, r):
    """An empty leg: two hard joints and a claw."""
    tube(k, [a, tuple((V(a) + V(b)) / 2 + V((0, 0, r * 0.6))), b], [r * 0.75, r * 1.1, r * 0.7], "chitin", 12, 0.10)
    tube(k, [b, tuple((V(b) + V(c)) / 2), c], [r * 0.95, r * 0.7, r * 0.10], "chitin", 12, 0.10)
    d = V(c) - V(b)
    for i in range(4):
        q = V(b) + d * (0.2 + 0.18 * i)
        tube(k, [tuple(q), tuple(q + V((0, 0, r * 1.6)) + d.normalized() * r)], [r * 0.25, r * 0.03], "chitin", 6)


def husks(k, plates, legs):
    for i in range(plates):
        a = k.rng.random() * math.tau
        r = 0.30 * math.sqrt(k.rng.random()) if i else 0.0
        s = k.rng.uniform(0.75, 1.15)
        flip = math.pi if i % 3 == 2 else 0
        high = 0.13 * s
        plate(k, (math.cos(a) * r, math.sin(a) * r, 0.045 + (0.03 if i else 0) + (high * 0.55 if flip else 0)), (k.rng.uniform(-0.22, 0.22) + flip, k.rng.uniform(-0.2, 0.2), k.rng.random() * 6.28),
              0.46 * s, 0.17 * s, high, k.rng.randrange(999))
    for i in range(legs):
        a = k.rng.random() * math.tau
        x, y = math.cos(a) * 0.24, math.sin(a) * 0.24
        w = a + k.rng.uniform(1.2, 1.9)
        b = (x + math.cos(w) * 0.24, y + math.sin(w) * 0.24, 0.045)
        w += k.rng.uniform(-0.9, 0.9)
        leg(k, (x, y, 0.03), b, (b[0] + math.cos(w) * 0.30, b[1] + math.sin(w) * 0.30, 0.012), k.rng.uniform(0.018, 0.028))
    for i in range(26):  # splinters
        a, r = k.rng.random() * math.tau, 0.52 * math.sqrt(k.rng.random())
        s = k.rng.uniform(0.02, 0.05)
        w = k.rng.random() * math.tau
        p = [(math.cos(a) * r + math.cos(w + q) * s * e, math.sin(a) * r + math.sin(w + q) * s * e, 0.006 + 0.01 * (q > 2)) for q, e in ((0, 1), (2.0, 0.6), (3.6, 1.1), (5.0, 0.5))]
        k.add(p, [(0, 1, 2, 3)], "chitin")


def bone(k, a, b, r):
    a, b = V(a), V(b)
    d = b - a
    side = d.cross(V((0, 0, 1))).normalized() * r * 0.75
    bow = V((0, 0, d.length * 0.05))
    tube(k, [tuple(a), tuple(a + d * 0.12), tuple(a + d * 0.5 + bow), tuple(a + d * 0.88), tuple(b)], [r * 1.45, r * 1.0, r * 0.72, r * 0.95, r * 1.4], "bone", 14, 0.10)
    for end in (a, b):
        for s in (side, -side):
            bpy.ops.mesh.primitive_uv_sphere_add(segments=14, ring_count=9, radius=r * 1.05, location=tuple(end + s))
            o = bpy.context.object
            vs, fs = [tuple(o.matrix_world @ v.co) for v in o.data.vertices], [tuple(f.vertices) for f in o.data.polygons]
            bpy.data.objects.remove(o)
            k.add(vs, fs, "bone", smooth=True)


def ribcage(k, at, yaw, s):
    m = mathutils.Matrix.Translation(at) @ mathutils.Matrix.Rotation(yaw, 4, "Z")
    for i in range(9):  # the spine
        y = (i - 4) * 0.062 * s
        q = [m @ V((0, y - 0.022 * s, 0.045)), m @ V((0, y + 0.022 * s, 0.045))]
        tube(k, [tuple(w) for w in q], [0.026 * s, 0.026 * s], "bone", 10, 0.2)
        top = [m @ V((0, y, 0.05)), m @ V((0, y - 0.02 * s, 0.05 + 0.045 * s))]
        tube(k, [tuple(w) for w in top], [0.012 * s, 0.005 * s], "bone", 7)
    for i in range(8):
        y = (i - 3.7) * 0.062 * s
        size = s * (0.16 + 0.06 * math.sin((i + 1) / 9 * math.pi))
        for side in (-1, 1):
            if k.rng.random() < 0.16:
                continue
            reach = k.rng.uniform(0.75, 1.0)
            pts = [m @ V((side * math.sin(t * 2.5) * size, y + t * 0.05 * s, 0.045 + (1 - math.cos(t * 2.5)) * size * 0.72)) for t in np.linspace(0.02, reach, 9)]
            tube(k, [tuple(w) for w in pts], [0.014 * s, 0.011 * s, 0.010 * s, 0.010 * s, 0.009 * s, 0.009 * s, 0.009 * s, 0.008 * s, 0.006 * s], "bone", 8, 0.12)


def bones(k, cage, longs):
    if cage:
        ribcage(k, (k.rng.uniform(-0.08, 0.08), 0.05, 0), k.rng.random() * 6.28, cage)
    for i in range(longs):
        a, r, w = k.rng.random() * math.tau, k.rng.uniform(0.10, 0.36), k.rng.random() * math.tau
        long = k.rng.uniform(0.20, 0.42)
        x, y = math.cos(a) * r, math.sin(a) * r
        z = 0.022 + 0.05 * (i % 3 == 0)
        bone(k, (x - math.cos(w) * long / 2, y - math.sin(w) * long / 2, z), (x + math.cos(w) * long / 2, y + math.sin(w) * long / 2, z + k.rng.uniform(-0.01, 0.03)), k.rng.uniform(0.013, 0.021))
    mat_of_resin(k, 0.40, 0.035, 5)
    for i in range(24):  # knuckles and chips
        a, r = k.rng.random() * math.tau, 0.50 * math.sqrt(k.rng.random())
        k.stone((math.cos(a) * r, math.sin(a) * r, 0.010), k.rng.uniform(0.010, 0.024), "bone", (1.4, 1, 0.8))


def strand(k, count):
    """Hangs from the origin, a metre long."""
    for i in range(count):
        a, r = k.rng.random() * math.tau, 0.17 * math.sqrt(k.rng.random())
        x, y = math.cos(a) * r, math.sin(a) * r
        long = 1.0 if i == 0 else k.rng.uniform(0.25, 0.9)
        thick = k.rng.uniform(0.007, 0.024)
        # A string that thins as it falls and ends in a round drop. The game stretches a strand to several times its length,
        # so a drop is made flatter than it is wide.
        drop = thick * (1.9 if i % 2 else 2.4)
        high = drop * 0.75 / (long + 0.06)
        t = np.concatenate([np.linspace(0, 1 - 7 * high, 40, endpoint=False), 1 - high * (1 + 6 * np.linspace(1, 0, 24, endpoint=False) ** 1.5),
                            1 - high * (1 - np.sin(np.linspace(0, math.pi / 2 - 0.04, 16)))])
        rr = thick * (0.45 + 3.2 * np.exp(-t * 9) + 0.35 * np.exp(-((t - k.rng.uniform(0.3, 0.7)) / 0.05) ** 2))
        above = np.clip((1 - high - t) / (6 * high), 0, 1)
        rr = np.where(t < 1 - high, rr + (drop - rr) * (1 - above) ** 3 * (1 + 3 * above), drop * np.sqrt(np.clip(1 - ((t - 1 + high) / high) ** 2, 0, 1)))
        sway = k.rng.uniform(-0.03, 0.03)
        line = [(x + sway * math.sin(q * 4), y + sway * math.sin(q * 3 + 1), 0.06 - q * (long + 0.06)) for q in t]
        tube(k, line, rr, "slime", 18, exact=True)
        if i % 3 == 1:  # a web to its neighbour
            b = (k.rng.uniform(-0.14, 0.14), k.rng.uniform(-0.14, 0.14), 0.02)
            z = -k.rng.uniform(0.15, 0.4) * long
            tube(k, [(x, y, z), ((x + b[0]) / 2, (y + b[1]) / 2, z * 0.55), b], [0.008, 0.004, 0.014], "slime", 9, 0.25)


def glow(k, count):
    """Pods that glow: a thin skin with dark veins over a light inside, on stalks out of a cushion on the wall."""
    mat_of_resin(k, 0.30, 0.07, 4)
    for i in range(count):
        a = (i / count - 0.5) * 2.6
        h = k.rng.uniform(0.30, 0.95) if i else 1.05
        x = math.sin(a) * k.rng.uniform(0.08, 0.20)
        y = k.rng.uniform(-0.10, 0.06)
        r = k.rng.uniform(0.055, 0.10)
        tube(k, [(x * 0.3, 0.10, 0.0), (x * 0.9, 0.12, h * 0.55), (x, y + 0.03, h)], [0.034, 0.015, 0.022], "resin", 10, 0.3)
        rows = [(h + r * (1.35 - 2.7 * q), max(0.006, r * math.sin(min(1, q * 0.93 + 0.05) * math.pi) ** 0.62 * (1.04 - 0.18 * q))) for q in np.linspace(0, 1, 26)]
        k.lathe(rows, "pod", 28, at=(x, y, 0), flute=0.05)
        for j in range(5):  # the cup it grows in
            b = j * math.tau / 5 + i
            tube(k, [(x + math.cos(b) * 0.012, y + math.sin(b) * 0.012, h - r * 1.30), (x + math.cos(b) * r * 0.90, y + math.sin(b) * r * 0.90, h - r * 0.55),
                     (x + math.cos(b) * r * 1.10, y + math.sin(b) * r * 1.10, h + r * 0.15)], [0.014, 0.010, 0.003], "resin", 7, 0.2)


def sac(k, count):
    """Sacs of cold light in the hide of a wall: a cluster of taut skins with dark veins, sunk half into a cushion, strings
    running out over the wall. Its middle is the origin, its back +y."""
    def lying(points):  # made lying down (z up), stood up against the wall: up becomes -y
        return [(p[0], -p[2], p[1]) for p in points]
    placed = []
    for i in range(count):
        for _ in range(300):
            r = k.rng.uniform(0.10, 0.19) * (1.25 if i == 0 else 1.0)
            a, d = k.rng.random() * math.tau, 0.34 * math.sqrt(k.rng.random()) if i else 0.0
            at = (math.cos(a) * d, math.sin(a) * d * 1.25)
            if all(math.dist(at, q[:2]) > (r + q[2]) * 0.80 for q in placed):
                break
        else:
            continue
        placed.append((*at, r))
    n = 76  # the cushion
    seed = k.rng.randrange(9999)
    u, v = np.meshgrid(np.linspace(-1, 1, n), np.linspace(-1, 1, n))
    p = np.stack([u.ravel() * 0.62, v.ravel() * 0.74, 0 * u.ravel()], 1)
    d = np.hypot(p[:, 0] / 0.62, p[:, 1] / 0.74)
    turn = np.arctan2(p[:, 1], p[:, 0])
    edge = 0.74 + 0.12 * np.cos(turn * 5 + seed) + 0.09 * np.cos(turn * 9 + seed * 2) + 0.08 * C.noise(p, 0.3, seed)
    t = np.clip(1 - d / edge, 0, 1)
    z = 0.11 * t ** 0.6 * (1 + 0.5 * C.fbm(p, 0.2, seed, 4)) - 0.05 * (t <= 0)
    for x, y, r in placed:  # a lip round every sac
        far = np.hypot(p[:, 0] - x, p[:, 1] - y)
        z = z + 0.055 * np.exp(-((far - r * 1.02) / 0.028) ** 2)
    p[:, 2] = z
    fs = [(j * n + i, j * n + i + 1, (j + 1) * n + i + 1, (j + 1) * n + i) for j in range(n - 1) for i in range(n - 1)
          if t[[j * n + i, j * n + i + 1, (j + 1) * n + i + 1, (j + 1) * n + i]].max() > 0]
    q = p.copy()
    q[:, 1], q[:, 2] = -p[:, 2], p[:, 1]
    k.add(q, fs, "resin", smooth=True)
    for x, y, r in placed:
        rings, sides, s = 30, 44, k.rng.randrange(9999)
        pole = np.linspace(0.02, 1, rings) * math.pi * 0.62
        vs = []
        for w in pole:
            a = np.arange(sides) * math.tau / sides
            row = np.stack([np.sin(w) * np.cos(a), np.sin(w) * np.sin(a), np.full(sides, np.cos(w) * 1.12)], 1)
            vs.append(row)
        vs = np.concatenate(vs)
        lump = 1 + 0.05 * C.fbm(vs, 0.9, s, 3) - 0.045 * np.exp(-(C.fbm(vs + 3, 0.75, s + 5, 2) / 0.06) ** 2)
        vs = vs * (r * lump)[:, None]
        vs[:, 1] -= 0.18 * r * np.clip(vs[:, 2] / r, 0, 1)  # it hangs a little
        vs += np.array([x, y, 0.045])
        fs = [((i - 1) * sides + j, i * sides + j, i * sides + (j + 1) % sides, (i - 1) * sides + (j + 1) % sides) for i in range(1, rings) for j in range(sides)]
        fs.append(tuple(range(sides)))
        k.add(np.array(lying(vs)), fs, "sac", smooth=True)
    for i in range(9):
        a = i / 9 * math.tau + k.rng.uniform(-0.25, 0.25)
        far = k.rng.uniform(0.55, 0.85)
        pts = [(math.cos(a) * 0.26, math.sin(a) * 0.32, 0.10), (math.cos(a + 0.12) * far * 0.7, math.sin(a + 0.12) * far * 0.85, 0.045), (math.cos(a) * far, math.sin(a) * far * 1.15, -0.03)]
        tube(k, lying(pts), [0.045, 0.026, 0.010], "resin", 10, 0.35)


def root(k, count):
    """Tree roots through the ceiling, a metre long."""
    def grow(at, way, long, r, deep):
        pts, p, w = [tuple(at)], V(at), V(way).normalized()
        n = 7
        for _ in range(n):
            w = (w + V((k.rng.uniform(-0.32, 0.32), k.rng.uniform(-0.32, 0.32), -0.10))).normalized()
            p = p + w * long / n
            pts.append(tuple(p))
        tube(k, pts, [r * (1 - q / (n + 0.4)) + 0.0016 for q in range(n + 1)], "root", 10 if r > 0.012 else 6, 0.30)
        if deep:
            for q in range(2, n):
                if k.rng.random() < 0.75:
                    s = V((k.rng.uniform(-1, 1), k.rng.uniform(-1, 1), -0.55))
                    grow(pts[q], s, long * k.rng.uniform(0.25, 0.5), r * 0.42, deep - 1)
    for i in range(count):
        a, r = k.rng.random() * math.tau, 0.16 * math.sqrt(k.rng.random())
        grow((math.cos(a) * r, math.sin(a) * r, 0.10), (math.cos(a) * 0.35, math.sin(a) * 0.35, -1), 0.95 if i == 0 else k.rng.uniform(0.35, 0.8), k.rng.uniform(0.014, 0.032), 2)


def patch(k, kind, wide, high, seed, reach=5, sunk=0.07, step=80, heap=False):
    """A thin low skin on the floor with a wandering outline whose edge goes under the ground. heap: it climbs to its back (+y),
    where a wall is."""
    u, v = np.meshgrid(np.linspace(-1, 1, step), np.linspace(-1, 1, step))
    p = np.stack([u.ravel() * wide, v.ravel() * wide * (0.62 if heap else 1), 0 * u.ravel()], 1)
    d = np.hypot(u.ravel(), np.where(heap & (v.ravel() > 0), 0.4, 1.0) * v.ravel())
    a = np.arctan2(v.ravel(), u.ravel())
    edge = 0.74 + 0.04 * np.cos(a * reach + seed) + 0.30 * C.fbm(p, wide * 0.45, seed, 4)
    t = np.clip(1 - d / edge, 0, 1)
    rise = np.clip(0.35 + 0.65 * v.ravel(), 0.05, 1) if heap else 1.0
    p[:, 2] = high * t ** 0.6 * rise * (1 + 0.45 * C.fbm(p, 0.16, seed + 1, 4)) + 0.030 * C.fbm(p, 0.055, seed + 2, 3, True) * np.clip(t * 6, 0, 1) - sunk * np.clip(1 - t / 0.10, 0, 1)
    keep = t > 0
    fs = [q for j in range(step - 1) for i in range(step - 1) for q in [(j * step + i, j * step + i + 1, (j + 1) * step + i + 1, (j + 1) * step + i)] if any(keep[w] for w in q)]
    k.add(p, fs, kind, smooth=True)
    tree = mathutils.kdtree.KDTree(len(p))
    for i, q in enumerate(p):
        tree.insert((q[0], q[1], 0), i)
    tree.balance()
    return lambda x, y: float(p[tree.find((x, y, 0))[1], 2])


def scatter(k, wide, power=0.6):
    a, r = k.rng.random() * math.tau, wide * k.rng.random() ** power
    return math.cos(a) * r, math.sin(a) * r


def crumbs(k, n):
    """What feet have broken off the walls: earth in crumbs and clods, a few stones, a rootlet."""
    knots = [scatter(k, 0.32) for _ in range(3)]
    for i in range(n):
        x, y = knots[i % 3]
        x, y = x + k.rng.gauss(0, 0.13), y + k.rng.gauss(0, 0.13)
        if math.hypot(x, y) > 0.56:
            continue
        r = 0.0045 + 0.045 * k.rng.random() ** 6
        k.stone((x, y, r * 0.22), r, "gravel" if i % 17 == 0 else "soil", (1, k.rng.uniform(0.65, 1), k.rng.uniform(0.5, 0.85)))
    for _ in range(2):
        x, y = scatter(k, 0.35)
        w = k.rng.random() * math.tau
        tube(k, [(x, y, 0.02), (x + math.cos(w) * 0.10, y + math.sin(w) * 0.10, 0.045), (x + math.cos(w + 0.6) * 0.22, y + math.sin(w + 0.6) * 0.22, 0.012)], [0.005, 0.004, 0.002], "root", 7, 0.2)


def heap(k, n):
    """Earth come down from a wall (+y), lying against its foot: the fine stuff above, the big clods rolled out in front."""
    top = patch(k, "soil", 0.95, 0.34, k.rng.randrange(999), 4, 0.10, 96, True)
    for i in range(n):
        q = k.rng.random()
        x, y = k.rng.gauss(0, 0.36), 0.36 - 0.92 * q ** 0.8
        if abs(x) > 0.85 or (x / 0.95) ** 2 + (min(0, y) / 0.62) ** 2 > 0.98:
            continue
        r = 0.007 + (0.022 + 0.085 * q) * k.rng.random() ** 4
        k.stone((x, y, max(0.0, top(x, y)) + r * 0.22), r, "gravel" if i % 23 == 0 else "soil", (1, k.rng.uniform(0.65, 1), k.rng.uniform(0.55, 0.9)))


def shreds(k, plates, legs):
    """Bits of shed shell trodden about: flakes, claws, joints, a torn egg skin."""
    for i in range(plates):
        x, y = scatter(k, 0.42)
        s = k.rng.uniform(0.25, 0.50)
        plate(k, (x, y, 0.012 + 0.02 * s), (k.rng.uniform(-0.25, 0.25) + (math.pi if i % 2 else 0), k.rng.uniform(-0.2, 0.2), k.rng.random() * 6.28), 0.42 * s, 0.15 * s, 0.10 * s, k.rng.randrange(999))
    for i in range(legs):
        x, y = scatter(k, 0.42)
        w = k.rng.random() * math.tau
        long, r = k.rng.uniform(0.07, 0.17), k.rng.uniform(0.008, 0.016)
        tube(k, [(x, y, r * 0.7), (x + math.cos(w) * long * 0.5, y + math.sin(w) * long * 0.5, r * 1.5), (x + math.cos(w + 0.3) * long, y + math.sin(w + 0.3) * long, r * 0.4)],
             [r * 0.9, r * 1.1, r * (0.12 if i % 2 else 0.8)], "chitin", 12, 0.12)
    for i in range(34):  # flakes, each a little dished
        x, y = scatter(k, 0.52, 0.7)
        s, w = k.rng.uniform(0.012, 0.042), k.rng.random() * math.tau
        rim = [(x + math.cos(w + q * math.tau / 7) * s * k.rng.uniform(0.6, 1.1), y + math.sin(w + q * math.tau / 7) * s * k.rng.uniform(0.5, 0.9), k.rng.uniform(0.004, 0.012) + s * 0.2) for q in range(7)]
        o = k.add(np.array(rim + [(x, y, 0.002)]), [(q, (q + 1) % 7, 7) for q in range(7)], "chitin", smooth=True)
        m = o.modifiers.new("t", "SOLIDIFY")
        m.thickness = 0.003
        C.apply(o)


def puddle(k, bubbles):
    """Slime that has run together: a thick skin with a round edge, bubbles in it, strings drawn out of it."""
    seed = k.rng.randrange(999)
    step, wide = 110, 0.52
    u, v = np.meshgrid(np.linspace(-1, 1, step), np.linspace(-1, 1, step))
    p = np.stack([u.ravel() * wide, v.ravel() * wide, 0 * u.ravel()], 1)
    a = np.arctan2(p[:, 1], p[:, 0])
    edge = 0.60 + 0.34 * np.tanh(0.15 * np.cos(a * 3 + seed) + 1.1 * C.fbm(p, 0.42, seed, 4))
    t = np.clip((1 - np.hypot(u.ravel(), v.ravel()) / edge) / 0.16, 0, 1)
    p[:, 2] = 0.013 * np.sqrt(np.clip(1 - (1 - t) ** 2, 0, 1)) + 0.004 * C.fbm(p, 0.12, seed + 1, 3) * t - 0.055 * (t <= 0)
    fs = [q for j in range(step - 1) for i in range(step - 1) for q in [(j * step + i, j * step + i + 1, (j + 1) * step + i + 1, (j + 1) * step + i)] if any(t[w] > 0 for w in q)]
    k.add(p, fs, "pool", smooth=True)
    for i in range(bubbles):
        x, y = scatter(k, 0.27)
        r = 0.006 + 0.026 * k.rng.random() ** 2.5
        k.lathe([(0.016 - 0.3 * r + r * math.sin(q * math.pi / 2), max(0.0004, r * math.cos(q * math.pi / 2))) for q in np.linspace(0, 1, 10)], "pool", 18, at=(x, y, 0))
    for i in range(5):
        w, r = k.rng.random() * math.tau, k.rng.uniform(0.18, 0.30)
        x, y = math.cos(w) * r, math.sin(w) * r
        far = r + k.rng.uniform(0.14, 0.24)
        tube(k, [(x, y, 0.012), (math.cos(w) * (r + far) / 2, math.sin(w) * (r + far) / 2, 0.010), (math.cos(w + 0.1) * far, math.sin(w + 0.1) * far, 0.003)], [0.030, 0.014, 0.008], "pool", 12, 0.2, flat=0.5)


def hair(k, count):
    """Hair roots through the ceiling: fine, tangled, hung with earth. Hangs from the origin, two feet long."""
    for i in range(count):
        a, r = k.rng.random() * math.tau, 0.26 * math.sqrt(k.rng.random())
        p, w = V((math.cos(a) * r, math.sin(a) * r, 0.08)), V((k.rng.gauss(0, 0.25), k.rng.gauss(0, 0.25), -1))
        long, thick = 0.62 * k.rng.uniform(0.25, 1) ** 1.3, k.rng.uniform(0.0016, 0.0050)
        pts = [tuple(p)]
        for _ in range(9):
            w = (w + V((k.rng.gauss(0, 0.30), k.rng.gauss(0, 0.30), -0.12))).normalized()
            p = p + w * (long + 0.08) / 9
            pts.append(tuple(p))
        tube(k, pts, [thick * (1 - 0.85 * q / 9) for q in range(10)], "root", 6, 0.25, step=0.02)
        for q in range(2, 8):
            if k.rng.random() < 0.45:
                s = V((k.rng.gauss(0, 1), k.rng.gauss(0, 1), -0.5)).normalized() * long * k.rng.uniform(0.08, 0.25)
                e = V(pts[q]) + s
                tube(k, [pts[q], tuple(V(pts[q]) + s * 0.5 + V((0, 0, 0.01))), tuple(e)], [thick * 0.45, thick * 0.35, 0.0006], "root", 5, 0.2, step=0.02)
        if i % 5 == 0:  # a crumb of earth it has kept hold of
            q = k.rng.randrange(3, 8)
            k.stone(pts[q], k.rng.uniform(0.008, 0.022), "soil", (0.8, 0.8, 1))


def warts(k, count):
    """What buds out of the hide: fleshy cones with a wet mouth, bristles between them."""
    mat_of_resin(k, 0.44, 0.06, 5)
    placed = []
    for i in range(count):
        for _ in range(200):
            r = k.rng.uniform(0.022, 0.060) * (1.35 if i < 2 else 1)
            x, y = scatter(k, 0.25)
            if all(math.dist((x, y), q[:2]) > (r + q[2]) * 0.85 for q in placed):
                break
        else:
            continue
        placed.append((x, y, r))
        high = r * k.rng.uniform(1.0, 1.9)
        out = [(0.02 + high * z, r * w) for z, w in ((0.0, 1.45), (0.12, 1.18), (0.35, 0.98), (0.62, 0.84), (0.84, 0.70), (0.96, 0.58), (1.0, 0.46))]
        k.lathe(out + [(0.02 + high * z, r * w) for z, w in ((0.95, 0.35), (0.80, 0.30), (0.62, 0.27))], "resin", 26, at=(x, y, 0), flute=0.07)
        k.lathe([(0.02 + high * z, r * w) for z, w in ((0.70, 0.31), (0.74, 0.22), (0.76, 0.10), (0.765, 0.004))], "jelly", 16, at=(x, y, 0))
    for i in range(46):
        x, y = scatter(k, 0.33)
        w, long = k.rng.random() * math.tau, k.rng.uniform(0.04, 0.13)
        tube(k, [(x, y, 0.02), (x + math.cos(w) * long * 0.2, y + math.sin(w) * long * 0.2, 0.03 + long * 0.6), (x + math.cos(w) * long * 0.6, y + math.sin(w) * long * 0.6, 0.03 + long)], [0.0028, 0.0018, 0.0005], "chitin", 5, step=0.02)


# name: (seed, bake size as a share of `size`, maker, melt at this voxel size or 0, skin roughness), as cavekit's
C.KIT.clear()
C.KIT.update({
    "LK_eggs_A": (3, 1, lambda k: eggs(k, 7, 1), 0, 0), "LK_eggs_B": (5, 1, lambda k: eggs(k, 10, 2), 0, 0), "LK_eggs_C": (8, 1, lambda k: eggs(k, 5, 0), 0, 0),
    "LK_cocoon_A": (11, 1, lambda k: cocoon(k, 1.78, 0.5), 0, 0), "LK_cocoon_B": (12, 1, lambda k: cocoon(k, 1.62, -0.7), 0, 0), "LK_cocoon_C": (13, 1, lambda k: cocoon(k, 1.86, 0.1), 0, 0),
    "LK_comb_A": (21, 1, lambda k: comb(k, 1.05, 1.35), 0, 0), "LK_comb_B": (22, 1, lambda k: comb(k, 0.90, 1.60), 0, 0), "LK_comb_C": (23, 1, lambda k: comb(k, 1.20, 1.10), 0, 0),
    "LK_resin_A": (31, 1, lambda k: rib(k, 4, 1.0), 0, 0), "LK_resin_B": (32, 1, lambda k: rib(k, 3, 0.6), 0, 0), "LK_resin_C": (33, 1, lambda k: rib(k, 5, 1.2), 0, 0),
    "LK_husks_A": (41, .5, lambda k: husks(k, 3, 2), 0, 0), "LK_husks_B": (42, .5, lambda k: husks(k, 1, 4), 0, 0), "LK_husks_C": (43, .5, lambda k: husks(k, 4, 1), 0, 0),
    "LK_bones_A": (51, .5, lambda k: bones(k, 1.15, 5), 0, 0), "LK_bones_B": (52, .5, lambda k: bones(k, 0, 9), 0, 0), "LK_bones_C": (53, .5, lambda k: bones(k, 0.85, 3), 0, 0),
    "LK_strand_A": (61, .5, lambda k: strand(k, 12), 0, 0), "LK_strand_B": (62, .5, lambda k: strand(k, 8), 0, 0), "LK_strand_C": (63, .5, lambda k: strand(k, 18), 0, 0),
    "LK_glow_A": (71, .5, lambda k: glow(k, 4), 0, 0), "LK_glow_B": (72, .5, lambda k: glow(k, 6), 0, 0), "LK_glow_C": (73, .5, lambda k: glow(k, 3), 0, 0),
    "LK_sac_A": (91, 1, lambda k: sac(k, 6), 0, 0), "LK_sac_B": (92, 1, lambda k: sac(k, 4), 0, 0), "LK_sac_C": (94, 1, lambda k: sac(k, 9), 0, 0),
    "LK_root_A": (81, .5, lambda k: root(k, 5), 0, 0), "LK_root_B": (82, .5, lambda k: root(k, 3), 0, 0), "LK_root_C": (83, .5, lambda k: root(k, 7), 0, 0),
    # Litter (LairMesh.h lairLitter).
    "LK_crumbs_A": (101, .5, lambda k: crumbs(k, 230), 0, 0), "LK_crumbs_B": (102, .5, lambda k: crumbs(k, 150), 0, 0), "LK_crumbs_C": (103, .5, lambda k: crumbs(k, 300), 0, 0),
    "LK_heap_A": (111, 1, lambda k: heap(k, 420), 0, 0), "LK_heap_B": (112, 1, lambda k: heap(k, 300), 0, 0), "LK_heap_C": (113, 1, lambda k: heap(k, 520), 0, 0),
    "LK_shreds_A": (121, .5, lambda k: shreds(k, 4, 5), 0, 0), "LK_shreds_B": (122, .5, lambda k: shreds(k, 2, 9), 0, 0), "LK_shreds_C": (123, .5, lambda k: shreds(k, 6, 3), 0, 0),
    "LK_puddle_A": (131, .5, lambda k: puddle(k, 16), 0, 0), "LK_puddle_B": (132, .5, lambda k: puddle(k, 28), 0, 0), "LK_puddle_C": (133, .5, lambda k: puddle(k, 9), 0, 0),
    "LK_hair_A": (141, .5, lambda k: hair(k, 26), 0, 0), "LK_hair_B": (142, .5, lambda k: hair(k, 16), 0, 0), "LK_hair_C": (143, .5, lambda k: hair(k, 36), 0, 0),
    "LK_warts_A": (151, .5, lambda k: warts(k, 13), 0, 0), "LK_warts_B": (152, .5, lambda k: warts(k, 8), 0, 0), "LK_warts_C": (153, .5, lambda k: warts(k, 18), 0, 0),
})

# --- Surfaces -------------------------------------------------------------------------------------------------------
_stone_paint = C.paint


def paint(m, kind, N, big):
    if kind not in ("resin", "egg", "silk", "wax", "jelly", "chitin", "bone", "pod", "sac", "slime", "pool", "root"):
        return _stone_paint(m, kind, N, big)
    n = N(m)
    bsdf = next(x for x in n.n if x.type == "BSDF_PRINCIPLED")
    where = n.add("ShaderNodeTexCoord").outputs["Object"]
    geo = n.add("ShaderNodeNewGeometry")

    def scan(name, what, turn=0.0, scale=1.0):
        img = bpy.data.images.load(C.scan_file(name, what), check_existing=True)
        img.colorspace_settings.name = "sRGB" if what == "color" else "Non-Color"
        tex = n.add("ShaderNodeTexImage", image=img, projection="BOX", projection_blend=0.3)
        mp = n.add("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (scale / C.SCANS[name][1],) * 3
        mp.inputs["Rotation"].default_value = (0, 0, turn)
        n.link(where, mp.inputs[0])
        n.link(mp.outputs[0], tex.inputs[0])
        return tex.outputs[0]

    def cloud(size, detail=6.0, rough=0.6, squash=(1, 1, 1), tilt=(0, 0, 0)):
        x = n.add("ShaderNodeTexNoise", Scale=1.0 / size, Detail=detail, Roughness=rough)
        mp = n.add("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = squash
        mp.inputs["Rotation"].default_value = tilt
        n.link(where, mp.inputs[0])
        n.link(mp.outputs[0], x.inputs["Vector"])
        return x.outputs[0]

    def veins(size, thin=0.05):
        """Thin branching lines, 1 on the line."""
        x = n.math("ABSOLUTE", n.math("SUBTRACT", cloud(size, 3.0, 0.45), 0.5))
        return n.ramp(x, 0.0, thin, 1.0, 0.0)
    ao = n.add("ShaderNodeAmbientOcclusion", samples=8)
    ao.inputs["Distance"].default_value = 0.16 if big > 1.0 else 0.07
    hollow = n.ramp(ao.outputs["AO"], 0.2, 0.9, 1.0, 0.0)
    nz = n.add("ShaderNodeSeparateXYZ")
    n.link(geo.outputs["Normal"], nz.inputs[0])
    up = n.ramp(nz.outputs[2], 0.30, 0.90)
    edge = n.ramp(geo.outputs["Pointiness"], 0.50, 0.58)
    metal, depth, light = 0.0, 0.004, None
    if kind == "resin":  # hardened spit, as the hide on the walls: near black and plum, flesh where thin, earth stuck to it
        base = n.mix(n.ramp(cloud(0.16, 7), 0.38, 0.62), (0.030, 0.020, 0.019), (0.092, 0.040, 0.036))
        base = n.mix(n.math("MULTIPLY", edge, 0.5), base, (0.215, 0.120, 0.080))
        flow = cloud(0.035, 6, 0.6, (1, 1, 0.16))
        base = n.mix(n.math("MULTIPLY", n.ramp(flow, 0.52, 0.66), 0.45), base, (0.017, 0.011, 0.012))
        base = n.mix(n.math("MULTIPLY", veins(0.10, 0.030), 0.45), base, (0.095, 0.014, 0.024))
        slick = n.ramp(cloud(0.11, 4), 0.50, 0.62)
        base = n.mix(n.math("MULTIPLY", slick, 0.40), base, (0.090, 0.098, 0.034))  # slime lying on it
        soil = n.math("MULTIPLY", n.ramp(cloud(0.07, 8, 0.7), 0.54, 0.66), n.math("MULTIPLY", up, 0.45))
        if big < 1.2:  # on a small piece a stone of the scan would be a white speck
            soil = n.math("MULTIPLY", soil, 0.3)
        base = n.mix(soil, base, n.mix(1.0, scan("rocks_ground_05", "color"), (0.42, 0.34, 0.27), "MULTIPLY"))
        rough = n.math("ADD", n.math("SUBTRACT", n.ramp(cloud(0.05, 7), 0.35, 0.65, 0.17, 0.38), n.math("MULTIPLY", slick, 0.12)), n.math("MULTIPLY", soil, 0.4), clamp=True)
        height = n.math("ADD", n.math("MULTIPLY", flow, 1.3), n.math("ADD", n.math("MULTIPLY", scan("Leather037", "height"), 0.55), n.math("MULTIPLY", soil, 0.5)))
        depth = 0.007
    elif kind in ("slime", "pool"):  # what hangs from the ceiling: thick, clear-ish, green-yellow, dark where it holds on
        z = n.add("ShaderNodeSeparateXYZ")
        n.link(where, z.inputs[0])
        base = n.mix(n.ramp(cloud(0.05, 6), 0.38, 0.62), (0.215, 0.225, 0.090), (0.110, 0.098, 0.036))
        base = n.mix(n.math("MULTIPLY", n.ramp(cloud(0.018, 6, 0.6, (1, 1, 0.2)), 0.50, 0.64), 0.5), base, (0.330, 0.325, 0.185))
        if kind == "slime":
            base = n.mix(n.ramp(z.outputs[2], -0.28, 0.02, 0.0, 0.9), base, (0.040, 0.022, 0.021))
        else:  # lying: dark with the floor under it, thin at its edge, with grit and shell dust in it
            base = n.mix(0.72, base, (0.052, 0.048, 0.018))
            base = n.mix(n.ramp(z.outputs[2], 0.002, 0.013, 0.9, 0.0), base, (0.050, 0.036, 0.020))
            base = n.mix(n.math("MULTIPLY", n.ramp(cloud(0.008, 5), 0.62, 0.70), 0.6), base, (0.055, 0.036, 0.020))
        rough = n.ramp(cloud(0.03, 6), 0.38, 0.62, 0.05, 0.16)
        height, depth = n.math("ADD", cloud(0.030, 6, 0.6, (1, 1, 0.25)), n.math("MULTIPLY", scan("Leather021", "height"), 0.3)), 0.004
    elif kind == "sac":  # a taut skin lit from inside, cold: bright in the middle, a net of dark veins over it
        net = n.math("MAXIMUM", veins(0.085, 0.034), n.math("MULTIPLY", veins(0.034, 0.045), 0.55))
        base = n.mix(n.ramp(cloud(0.08, 7), 0.36, 0.64), (0.250, 0.290, 0.170), (0.130, 0.150, 0.085))
        base = n.mix(n.math("MULTIPLY", net, 0.8), base, (0.060, 0.018, 0.026))
        base = n.mix(n.math("MULTIPLY", n.ramp(cloud(0.014, 5), 0.60, 0.70), 0.5), base, (0.060, 0.052, 0.028))
        base = n.mix(n.math("MULTIPLY", hollow, 0.7), base, (0.030, 0.020, 0.018))
        rough = n.ramp(cloud(0.03, 6), 0.4, 0.6, 0.10, 0.26)
        height, depth = n.math("ADD", n.math("MULTIPLY", net, 0.9), n.math("MULTIPLY", scan("Leather021", "height"), 0.6)), 0.0025
        hot = n.math("MULTIPLY", n.ramp(cloud(0.11, 5), 0.40, 0.66, 0.10, 1.0), n.math("MULTIPLY", n.math("SUBTRACT", 1.0, n.math("MULTIPLY", net, 0.88)), n.math("SUBTRACT", 1.0, n.math("MULTIPLY", hollow, 0.85))))
        light = n.mix(hot, (0.001, 0.003, 0.0015), (0.085, 0.215, 0.090))
    elif kind == "egg":  # a wet pale skin with veins, darker at the foot
        z = n.add("ShaderNodeSeparateXYZ")
        n.link(where, z.inputs[0])
        base = n.mix(n.ramp(cloud(0.09, 7), 0.38, 0.64), (0.52, 0.40, 0.25), (0.36, 0.215, 0.115))
        base = n.mix(n.ramp(z.outputs[2], 0.03, 0.26, 0.85, 0.0), base, (0.115, 0.058, 0.026))
        net = n.math("MAXIMUM", veins(0.075, 0.040), n.math("MULTIPLY", veins(0.030, 0.050), 0.6))
        base = n.mix(n.math("MULTIPLY", net, 0.62), base, (0.20, 0.050, 0.024))
        base = n.mix(n.math("MULTIPLY", n.ramp(cloud(0.012, 5), 0.60, 0.70), 0.5), base, (0.13, 0.072, 0.035))  # freckles
        base = n.mix(n.math("MULTIPLY", hollow, 0.65), base, (0.055, 0.026, 0.012))
        rough = n.ramp(cloud(0.04, 7), 0.36, 0.64, 0.16, 0.34)
        height = n.math("ADD", n.math("MULTIPLY", net, 0.9), n.math("MULTIPLY", scan("Leather021", "height"), 0.8))
        depth = 0.0014
    elif kind == "silk":  # wound strings, grey with earth
        a, b = cloud(0.009, 5, 0.6, (0.07, 0.07, 1.0), (0.50, 0.85, 0)), cloud(0.013, 5, 0.6, (0.07, 0.07, 1.0), (-0.75, -0.55, 0))
        # Wound to and fro: here one slant lies on top, there the other.
        over = n.ramp(cloud(0.16, 4), 0.44, 0.56)
        line = n.math("MAXIMUM", n.math("MULTIPLY", a, n.ramp(over, 0, 1, 0.80, 1.05)), n.math("MULTIPLY", b, n.ramp(over, 0, 1, 1.05, 0.80)))
        base = n.mix(n.ramp(line, 0.46, 0.66), (0.15, 0.125, 0.095), (0.50, 0.46, 0.375))
        base = n.mix(n.math("MULTIPLY", n.ramp(cloud(0.20, 7), 0.44, 0.62), 0.60), base, n.mix(1.0, base, (0.46, 0.36, 0.25), "MULTIPLY"))
        base = n.mix(n.math("MULTIPLY", n.ramp(cloud(0.11, 6), 0.60, 0.70), 0.65), base, (0.11, 0.048, 0.026))  # what has soaked through
        base = n.mix(n.math("MULTIPLY", hollow, 0.75), base, (0.05, 0.036, 0.025))
        rough = n.ramp(line, 0.40, 0.70, 0.85, 0.48)
        height = n.math("ADD", n.math("MULTIPLY", line, 2.0), n.math("MULTIPLY", scan("Leather021", "height"), 0.4))
        depth = 0.005
    elif kind == "wax":
        base = n.mix(n.ramp(cloud(0.12, 7), 0.38, 0.62), (0.34, 0.205, 0.075), (0.155, 0.080, 0.030))
        base = n.mix(n.math("MULTIPLY", edge, 0.5), base, (0.52, 0.36, 0.16))
        base = n.mix(n.math("MULTIPLY", hollow, 0.85), base, (0.040, 0.018, 0.008))
        rough = n.ramp(cloud(0.03, 7), 0.36, 0.64, 0.34, 0.62)
        height = n.math("ADD", cloud(0.008, 6), n.math("MULTIPLY", scan("Leather037", "height"), 0.6))
        depth = 0.0025
    elif kind == "jelly":
        base = n.mix(n.ramp(cloud(0.05, 6), 0.38, 0.62), (0.56, 0.30, 0.045), (0.34, 0.145, 0.020))
        base = n.mix(n.math("MULTIPLY", hollow, 0.5), base, (0.13, 0.045, 0.008))
        rough = n.ramp(cloud(0.03, 6), 0.4, 0.6, 0.05, 0.17)
        height, depth = n.math("ADD", cloud(0.02, 5), n.math("MULTIPLY", cloud(0.004, 3), 0.4)), 0.002
    elif kind == "chitin":
        base = n.mix(n.ramp(cloud(0.10, 7), 0.38, 0.62), (0.095, 0.052, 0.028), (0.200, 0.120, 0.058))
        ring = n.add("ShaderNodeTexWave", bands_direction="Y", Scale=7.0, Distortion=5.0, Detail=4.0)
        n.link(where, ring.inputs["Vector"])
        base = n.mix(n.math("MULTIPLY", n.ramp(ring.outputs[1], 0.55, 0.85), 0.4), base, (0.040, 0.022, 0.014))
        base = n.mix(n.math("MULTIPLY", edge, 0.4), base, (0.30, 0.19, 0.095))
        dust = n.math("MULTIPLY", up, n.ramp(cloud(0.06, 8), 0.46, 0.66, 0.0, 0.45))
        base = n.mix(dust, base, (0.150, 0.110, 0.075))
        rough = n.math("ADD", n.ramp(cloud(0.04, 7), 0.36, 0.64, 0.24, 0.46), n.math("MULTIPLY", dust, 0.4), clamp=True)
        height = n.math("ADD", n.math("MULTIPLY", scan("Leather021", "height"), 0.9), n.math("MULTIPLY", ring.outputs[1], 0.4))
        depth = 0.003
    elif kind == "bone":
        base = n.mix(n.ramp(cloud(0.07, 7), 0.36, 0.64), (0.47, 0.40, 0.285), (0.30, 0.225, 0.14))
        base = n.mix(n.math("MULTIPLY", n.ramp(cloud(0.02, 7, 0.7, (1, 1, 1)), 0.55, 0.66), 0.55), base, (0.135, 0.085, 0.048))
        base = n.mix(n.math("MULTIPLY", hollow, 0.8), base, (0.060, 0.036, 0.022))
        rough = n.ramp(cloud(0.03, 7), 0.36, 0.64, 0.44, 0.78)
        height = n.math("ADD", scan("Travertine001", "height"), n.math("MULTIPLY", veins(0.02, 0.06), -0.6))
        depth = 0.002
    elif kind == "pod":  # lit from inside: bright in the middle, dark along the veins and at the ends
        net = n.math("MAXIMUM", veins(0.040, 0.045), n.math("MULTIPLY", veins(0.016, 0.05), 0.5))
        body = n.mix(n.ramp(cloud(0.05, 6), 0.36, 0.64), (0.34, 0.15, 0.030), (0.17, 0.062, 0.012))
        base = n.mix(n.math("MULTIPLY", net, 0.75), body, (0.075, 0.032, 0.012))
        base = n.mix(n.math("MULTIPLY", hollow, 0.5), base, (0.10, 0.040, 0.012))
        rough = n.ramp(cloud(0.02, 6), 0.4, 0.6, 0.14, 0.34)
        height, depth = n.math("ADD", n.math("MULTIPLY", net, 0.8), n.math("MULTIPLY", scan("Leather021", "height"), 0.4)), 0.002
        hot = n.math("MULTIPLY", n.ramp(cloud(0.045, 4), 0.44, 0.70, 0.05, 1.0), n.math("SUBTRACT", 1.0, n.math("MULTIPLY", net, 0.85)))
        light = n.mix(hot, (0.010, 0.0025, 0.0003), (0.36, 0.115, 0.010))
    else:  # root
        base = n.mix(1.0, scan("bark_willow_02", "color"), (0.60, 0.48, 0.37), "MULTIPLY")
        base = n.mix(n.ramp(cloud(0.06, 7), 0.44, 0.62, 0, 0.6), base, (0.105, 0.068, 0.042))
        base = n.mix(n.math("MULTIPLY", hollow, 0.7), base, (0.035, 0.024, 0.016))
        rough = n.ramp(cloud(0.05, 6), 0.36, 0.64, 0.62, 0.92)
        height, depth = n.math("MULTIPLY", scan("bark_willow_02", "height"), 1.6), 0.005
    bump = n.add("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 1.0
    bump.inputs["Distance"].default_value = depth
    n.link(height, bump.inputs["Height"])
    n.link(bump.outputs[0], bsdf.inputs["Normal"])
    return {"base": base, "rough": rough, "ao": ao.outputs["AO"], "metal": metal, "bsdf": bsdf, "glow": light}


C.paint = paint


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    out, C.WHERE["scans"] = (os.path.abspath(a) for a in args[:2])
    opt = dict(a.split("=") for a in args if "=" in a)
    names = [a for a in args[2:] if "=" not in a and a != "prep"] or list(C.KIT)
    surface = C.nodes_class()
    for name in names:
        done = os.path.join(out, name, name + ".glb")
        if "prep" in args and os.path.isfile(done) and os.path.getmtime(done) > os.path.getmtime(__file__):
            continue
        C.make(name, int(opt.get("size", 2048)), out, surface)
    if "prep" in args:
        argv, sys.argv = sys.argv, [sys.argv[0]]  # loading codex_prep.py runs its main(): with no arguments it only prints its usage
        prep = C.load("lair_codex_prep", os.path.join(ROOT, "tools", "codex_prep.py"))
        prep.CONFIG = os.path.join(ROOT, "assets", "lair_kit_art.json")
        sys.argv = [argv[0], "--", out, *names]
        prep.main()


if __name__ == "__main__":
    main()
