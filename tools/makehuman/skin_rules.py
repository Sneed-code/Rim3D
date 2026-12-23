"""Skin rules: nails, creases, palm lines, veins, redness, freckles, moles and body hair for every MakeHuman pawn.

docs/design/skin-rules.md. Draws four shared textures from the rules below, on MakeHuman's own texture layout (the same for
both creator bases and every slider, age and skin tone), so there is nothing to do per person:

  hand_n.png   4096 x 2048  left half: one hand, right half: one foot. RG normal, B redness, A palm and sole.
  hand_m.png   4096 x 2048  same layout. R nail, G nail white (free edge, moon), B grime (creases, nail rims), A how much
                            these rules replace the old painted skin (0 at the wrist and ankle, 1 beyond).
  body.png     2048 x 2048  whole layout. R redness, G veins, B sun (where freckles come), A body hair; round the mouth
                            (MOUTH) A is instead how near the lips' inner edge is.
  tile.png     1024 x 1024  repeats. R freckles, G moles (both ranked: the first to show are the brightest), B hairs, A mottling.

The other hand and foot are the same pictures mirrored (MIRROR). Needs numpy, scipy and OpenCV; no Blender.
Usage: python skin_rules.py [out folder] [--half]     (--half: half size, for a quick look)
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "game", "Saved", "SkinRules")
# Texture areas (u0, v0, u1, v1; v down, as Unreal has it) of the drawn (left) hand and foot, and the u the other one mirrors to:
# u' = MIRROR - u. SkinRulesCommandlet.cpp has the same numbers.
HAND = (0.5650, 0.7900, 0.7750, 1.0000)
FOOT = (0.1950, 0.8100, 0.3850, 1.0000)
HAND_MIRROR = 1.12441
FOOT_MIRROR = 0.389446
MOUTH = (0.8800, 0.4750, 0.9400, 0.5600)
LIP_REACH = 0.0110      # how far (in texture widths) from the inner edge the lips' mask reaches
SEED = 7


def ensure_modules():
    try:
        import cv2  # noqa: F401
        import scipy  # noqa: F401
    except ImportError:
        import subprocess
        subprocess.run([sys.executable, "-m", "pip", "install", "--user", "--quiet", "opencv-python-headless", "scipy"], check=True)
        import importlib
        import site
        if site.getusersitepackages() not in sys.path:
            sys.path.append(site.getusersitepackages())
        importlib.invalidate_caches()


def unit(v):
    v = np.asarray(v, dtype=np.float64)
    return v / max(np.linalg.norm(v), 1e-9)


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def bump(x, w):
    return np.exp(-(x / w) ** 2)


class Mesh:
    """MakeHuman's CC0 base mesh (skin_rules_mesh.npz): cm, y up, x to the body's left, z forward."""

    def __init__(self):
        d = np.load(os.path.join(HERE, "skin_rules_mesh.npz"))
        self.p = d["points"].astype(np.float64)
        self.uv = d["uvs"].astype(np.float64)
        self.uv[:, 1] = 1.0 - self.uv[:, 1]
        f, t = d["faces"].astype(int), d["face_uvs"].astype(int)
        self.quads, self.quad_uvs = f, t
        self.tri = np.concatenate([f[:, [0, 1, 2]], f[:, [0, 2, 3]]])
        self.tri_uv = np.concatenate([t[:, [0, 1, 2]], t[:, [0, 2, 3]]])
        n = np.zeros_like(self.p)
        a, b, c = (self.p[self.tri[:, i]] for i in range(3))
        fn = np.cross(b - a, c - a)
        for i in range(3):
            np.add.at(n, self.tri[:, i], fn)
        self.n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        self.groups = {k: d[k].astype(int) for k in ("fingernails", "toenails", "ears", "lips")}
        self.joint = dict(zip(d["joint_names"].tolist(), d["joints"].astype(np.float64)))

    def components(self, group):
        """The group's connected pieces on the body's left side (one per nail)."""
        inside = {int(i) for i in self.groups[group] if self.p[i, 0] > 0}
        parent = {i: i for i in inside}

        def find(x):
            while parent[x] != x:
                x = parent[x]
            return x
        for q in self.quads:
            hit = [int(x) for x in q if int(x) in inside]
            for x in hit[1:]:
                parent[find(x)] = find(hit[0])
        out = {}
        for x in inside:
            out.setdefault(find(x), []).append(x)
        return [np.array(sorted(c)) for c in out.values()]


class Sheet:
    """A texture area with the skin's place (cm) and normal at every texel, filled past the islands' edges."""

    def __init__(self, mesh, area, size, only=None):
        from scipy import ndimage
        self.area, self.size = area, size
        u0, v0, u1, v1 = area
        uv = (mesh.uv - [u0, v0]) / [u1 - u0, v1 - v0] * size - 0.5
        self.pos = np.zeros((size, size, 3), np.float32)
        self.nrm = np.zeros((size, size, 3), np.float32)
        self.hit = np.zeros((size, size), bool)
        for f, t in zip(mesh.tri, mesh.tri_uv):
            q = uv[t]
            lo, hi = np.floor(q.min(0)).astype(int), np.ceil(q.max(0)).astype(int) + 1
            if hi[0] <= 0 or hi[1] <= 0 or lo[0] >= size or lo[1] >= size:
                continue
            if only is not None and not only(mesh.uv[t].mean(0)):
                continue
            lo, hi = np.maximum(lo, 0), np.minimum(hi, size)
            x, y = np.meshgrid(np.arange(lo[0], hi[0]), np.arange(lo[1], hi[1]))
            d = (q[1, 0] - q[0, 0]) * (q[2, 1] - q[0, 1]) - (q[2, 0] - q[0, 0]) * (q[1, 1] - q[0, 1])
            if abs(d) < 1e-9:
                continue
            w1 = ((x - q[0, 0]) * (q[2, 1] - q[0, 1]) - (q[2, 0] - q[0, 0]) * (y - q[0, 1])) / d
            w2 = ((q[1, 0] - q[0, 0]) * (y - q[0, 1]) - (x - q[0, 0]) * (q[1, 1] - q[0, 1])) / d
            w0 = 1.0 - w1 - w2
            m = (w0 >= -1e-4) & (w1 >= -1e-4) & (w2 >= -1e-4)
            if not m.any():
                continue
            w = np.stack([w0[m], w1[m], w2[m]], 1)
            self.pos[y[m], x[m]] = w @ mesh.p[f]
            self.nrm[y[m], x[m]] = w @ mesh.n[f]
            self.hit[y[m], x[m]] = True
        dist, near = ndimage.distance_transform_edt(~self.hit, return_indices=True)
        self.pos, self.nrm = self.pos[near[0], near[1]], self.nrm[near[0], near[1]]
        self.nrm /= np.maximum(np.linalg.norm(self.nrm, axis=2, keepdims=True), 1e-6)
        self.near, self.outside = near, dist

    def normal(self, height):
        """A tangent-space normal (Unreal's: green down) from a height in cm."""
        import cv2
        h = height[self.near[0], self.near[1]].astype(np.float32)
        p = np.stack([cv2.GaussianBlur(self.pos[..., i], (0, 0), 2.0) for i in range(3)], 2)
        dpu = np.linalg.norm(np.gradient(p, axis=1), axis=2)
        dpv = np.linalg.norm(np.gradient(p, axis=0), axis=2)
        usual_u, usual_v = np.median(dpu[self.hit]), np.median(dpv[self.hit])
        x = -np.gradient(h, axis=1) / np.clip(dpu, usual_u * 0.4, usual_u * 4)
        y = -np.gradient(h, axis=0) / np.clip(dpv, usual_v * 0.4, usual_v * 4)
        x, y = np.clip(x, -1.2, 1.2), np.clip(y, -1.2, 1.2)
        k = 1.0 / np.sqrt(x * x + y * y + 1.0)
        return x * k, y * k


class Noise:
    """Smooth noise in space (cm): value noise on a lattice, by a fixed seed."""

    def __init__(self, seed):
        self.t = np.random.default_rng(seed).random((32, 32, 32)).astype(np.float32)

    def at(self, p, cell, octaves=1):
        from scipy import ndimage
        out, amp, total = 0.0, 1.0, 0.0
        for o in range(octaves):
            c = (p / (cell / 2 ** o) + 7.3 * o).reshape(-1, 3).T
            out = out + amp * ndimage.map_coordinates(self.t, c, order=1, mode="grid-wrap").reshape(p.shape[:-1])
            total += amp
            amp *= 0.5
        return out / total * 2.0 - 1.0


def cells(sheet, spacing, seed):
    """The skin's fine net of lines: how far each texel is from the border between two cells, 0 on the line (cm)."""
    from scipy.spatial import cKDTree
    pts = sheet.pos[sheet.hit]
    rng = np.random.default_rng(seed)
    pick = pts[rng.permutation(len(pts))[: min(len(pts), 400000)]]
    seen, keep = set(), []
    for q, k in zip(pick, map(tuple, np.floor(pick / spacing).astype(int))):  # one seed point a lattice cell
        if k not in seen:
            seen.add(k)
            keep.append(q)
    d, _ = cKDTree(np.array(keep)).query(sheet.pos.reshape(-1, 3), k=2, workers=-1)
    return ((d[:, 1] - d[:, 0]) * 0.5).reshape(sheet.size, sheet.size)


def polyline_distance(x, y, pts):
    """Distance (in the plane) to a line of points, and how far along it (0 to 1)."""
    best, along = np.full(x.shape, 1e9), np.zeros(x.shape)
    seg = np.linalg.norm(np.diff(pts, axis=0), axis=1)
    run = np.concatenate([[0], np.cumsum(seg)]) / seg.sum()
    for i in range(len(pts) - 1):
        a, b = pts[i], pts[i + 1]
        d = b - a
        t = np.clip(((x - a[0]) * d[0] + (y - a[1]) * d[1]) / max(d @ d, 1e-9), 0, 1)
        r = np.hypot(x - a[0] - t * d[0], y - a[1] - t * d[1])
        m = r < best
        best[m], along[m] = r[m], (run[i] + t * (run[i + 1] - run[i]))[m]
    return best, along


def curve(points, n=24):
    """A smooth line through a few points (Catmull-Rom)."""
    p = np.asarray(points, float)
    p = np.concatenate([[2 * p[0] - p[1]], p, [2 * p[-1] - p[-2]]])
    out = []
    for i in range(1, len(p) - 2):
        for t in np.linspace(0, 1, n, endpoint=False):
            a, b, c, d = p[i - 1:i + 3]
            out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    out.append(p[-2])
    return np.array(out)


class Paint:
    """The layers being drawn on a hand or foot sheet."""

    def __init__(self, sheet):
        z = lambda: np.zeros((sheet.size, sheet.size), np.float32)
        self.height, self.nail, self.white, self.grime, self.flush = z(), z(), z(), z(), z()


def draw_nail(s, out, mesh, part, along, noise, rng, toe, first, limit):
    """One nail on its own plate in the mesh: plate, moon, free edge, side grooves and the cuticle's fold of skin."""
    pts = mesh.p[part]
    n = unit(mesh.n[part].mean(0))
    y = unit(along - n * (along @ n))
    x = np.cross(n, y)
    c = pts.mean(0)
    lx, ly = (pts - c) @ x, (pts - c) @ y
    mid = (lx.max() + lx.min()) * 0.5
    w = (lx.max() - lx.min()) * 0.5
    y0, y1 = ly.min(), ly.max()
    rel = s.pos - c
    X, Y, Z = rel @ x - mid, rel @ y, rel @ n
    facing = s.nrm @ n
    ok = (np.hypot(X, Y) < limit) & (Z > -0.75 * w) & (Z < 0.7) & (facing > (0.12 if toe else -0.05))
    if not ok.any():
        return
    X, Y, P = X[ok], Y[ok], s.pos[ok]
    q = np.clip(np.abs(X) / w, 0, 1.4)
    prox = y0 + (0.16 if toe else 0.34) * w * q ** 2.6
    dist = y1 - (0.26 if toe else 0.40) * w * q ** 2.6
    # widest two thirds of the way to the tip, a little narrower at the root
    side = w * (0.93 if toe else 1.02) * (1.0 - 0.10 * ((Y - y0) / (y1 - y0) - 0.65) ** 2 / 0.42) - np.abs(X)
    if toe:                                 # a toe's flesh stands up beside its nail: stop where the skin turns sideways
        side = np.minimum(side, (0.62 - np.abs(s.nrm[ok] @ x)) * 0.6 * w)
    # inside is positive: the nearest of the three borders, rounded where they meet
    k = (0.15 if toe else 0.19) * w      # rounded corners: a square plate looks stuck on
    sd = -k * np.log(np.exp(-np.clip((Y - prox) / k, -40, 40)) + np.exp(-np.clip((dist - Y) / k, -40, 40)) + np.exp(-np.clip(side / k, -40, 40)))
    wobble = noise.at(P, 0.12) * 0.006
    sd = sd + wobble
    plate = step(-0.008, 0.012, sd)
    behind = np.minimum(Y - prox, side)     # the skin fold runs round the back and the sides, not the tip
    front = step(y1 - 0.38 * (y1 - y0), y1 - 0.1 * (y1 - y0), Y)
    fold = bump(behind + 0.055, 0.05) * (1 - plate) * (1 - 0.8 * front)
    groove = bump(behind, 0.016) * (1 - 0.6 * front)
    length = y1 - y0
    free = (0.085 if toe else 0.105) * (1.15 if first else 1.0) * (0.85 + 0.3 * rng.random())
    smile = dist - free - 0.03 * q ** 2 + noise.at(P, 0.2) * 0.012   # where the nail leaves its bed
    tip = step(-0.012, 0.012, Y - smile) * plate
    band = bump(Y - smile + 0.035, 0.03) * plate                       # the slightly redder line behind it
    moon_size = {True: 0.24, False: 0.14}[first] * (0.6 if toe else 1.0)
    moon = step(0.03, -0.03, Y - (prox + moon_size * length * (1.0 - (X / (0.62 * w)) ** 2))) * plate
    ridge = noise.at(np.stack([X * 14.0, Y * 0.35, X * 0 + 3.0 * c[0]], -1), 1.0, 2)
    cuticle = bump(sd - 0.012, 0.018) * step(0.25 * length, 0.0, Y - y0) * plate
    h = 0.013 * step(-0.03, 0.07, sd) * plate + 0.0012 * ridge * plate - 0.008 * groove + 0.013 * fold + 0.003 * noise.at(P, 0.05) * cuticle
    h += 0.012 * bump(dist - Y, 0.03) * plate * -1.0
    amount = lambda layer, value: np.put(layer, np.flatnonzero(ok), np.maximum(layer[ok], value))
    # the colour melts into the skin over about half a millimetre; only the shape has the sharper border
    amount(out.nail, step(-0.030, 0.034, sd))
    tip_soft = step(-0.028, 0.030, Y - smile + 0.010 * noise.at(P, 0.07)) * plate
    amount(out.white, np.maximum(tip_soft, 0.36 * moon + 0.14 * cuticle))
    uneven = np.clip(0.55 + 0.9 * noise.at(P, 0.16, 2), 0.10, 1.0)      # never one even line round the nail
    under = bump(sd + 0.004, 0.026) * (0.22 + 0.78 * front) * uneven + 0.25 * bump(Y - smile, 0.02) * plate * uneven
    amount(out.grime, np.clip(under + 0.35 * groove, 0, 1))
    out.height[ok] = out.height[ok] * (1 - plate) + h
    out.flush[ok] = out.flush[ok] * (1 - plate) + plate * (0.35 * band * (1 - tip)) + 0.35 * fold


def draw_joint(s, out, at, along, back, noise, width, rows, gap, depth, dorsal=True, reach=2.0, bow=0.25, red=0.0):
    """The creases across a joint: a fan of bowed lines on the back (dorsal) or one or two clean folds on the palm side."""
    y = unit(along)
    n = unit(back - y * (back @ y))
    x = np.cross(n, y)
    rel = s.pos - at
    X, Y, Z = rel @ x, rel @ y, rel @ n
    facing = s.nrm @ n * (1 if dorsal else -1)
    ok = (np.abs(Y) < reach) & (np.abs(X) < width * 1.5) & (np.abs(Z) < 1.6)
    X, Y, P, facing = X[ok], Y[ok], s.pos[ok], facing[ok]
    show = step(0.05, 0.5, facing) if dorsal else step(-0.25, 0.25, facing)
    q = X / width
    h, g = np.zeros(X.shape), np.zeros(X.shape)
    wob = noise.at(P, 0.35) * gap * 0.45 + noise.at(P, 0.12) * gap * 0.18
    for r in range(rows):
        o = r - (rows - 1) * 0.5
        # the lines bow away from the joint's middle, so together they draw the oval of loose skin over the knuckle
        line = Y + wob - o * gap * (1.0 - (bow * 1.6 * q * q if dorsal else 0.0)) - (0.0 if dorsal else bow * 0.10 * q)
        strength = (1.0 - 0.55 * abs(o) / max(rows * 0.5, 1)) * step(1.15, 0.35, np.abs(q))
        strength = strength * np.clip(0.75 + 0.6 * noise.at(P + 3.1 * r, 0.3), 0.15, 1.2)
        wline = 0.028 if dorsal else 0.032
        h -= depth * strength * bump(line, wline)
        h += depth * 0.35 * strength * (bump(line - gap * 0.5, gap * 0.3) if rows > 1 else 0)
        g = np.maximum(g, strength * bump(line, wline * 1.1))
    out.height[ok] += h * show
    out.grime[ok] = np.maximum(out.grime[ok], 0.7 * g * show)
    if red:
        out.flush[ok] += red * show * bump(X, width * 0.9) * bump(Y, 0.55)


def draw_hand(mesh, size):
    s = Sheet(mesh, HAND, size, only=lambda uv: 0.5622 < uv[0] < 0.7640 and uv[1] > 0.80)
    noise, rng, out = Noise(SEED), np.random.default_rng(SEED), Paint(s)
    J = mesh.joint
    f = {k: [J["l-finger-%d-%d" % (k, i)] for i in range(1, 5)] for k in range(1, 6)}
    wrist = J["l-hand"]
    across = f[5][0] - f[2][0]                       # forefinger to little finger
    length = (f[3][0] + f[4][0]) * 0.5 - wrist
    back = unit(np.cross(length, across))
    nails = mesh.components("fingernails")
    if np.mean([mesh.n[c].mean(0) @ back for c in nails]) < 0:
        back = -back
    ax, al = unit(across - unit(length) * (across @ unit(length))), unit(length)
    # hand coordinates: S 0 at the forefinger's knuckle .. 1 at the little finger's, T 0 at the wrist .. 1 at the knuckles
    rel = s.pos - wrist
    S = ((s.pos - f[2][0]) @ ax) / (across @ ax)
    T = (rel @ al) / np.linalg.norm(length)
    dorsal = step(-0.15, 0.35, s.nrm @ back)
    cm_s, cm_t = across @ ax, np.linalg.norm(length)

    # The palm side of each finger: from its own axis, as fingers curl and the thumb is turned.
    palm = 1.0 - dorsal
    finger_of, part_t = np.zeros(S.shape, int), np.zeros(S.shape)
    best = np.full(S.shape, 1e9)
    for k, js in f.items():
        for i in range(1 if k == 1 else 0, 3):
            a, b = js[i], js[i + 1]
            d = b - a
            t = ((s.pos - a) @ d) / (d @ d)
            r = np.linalg.norm(s.pos - (a + np.clip(t, 0, 1.35)[..., None] * d), axis=2)
            m = r < best
            best[m], finger_of[m], part_t[m] = r[m], k, (i + np.clip(t, -0.5, 1.5))[m]
    finger_back = {}
    for c in nails:
        k = min(f, key=lambda k: np.linalg.norm(mesh.p[c].mean(0) - f[k][3]))
        d = unit(f[k][3] - f[k][2])
        n = unit(mesh.n[c].mean(0))
        finger_back[k] = unit(n - d * (n @ d))
    on_finger = np.zeros(S.shape, np.float32)
    for k in f:
        fade = step(0.25, 0.7, part_t) if k != 1 else step(1.0, 1.6, part_t)
        m = finger_of == k
        side = 1.0 - step(-0.30, 0.25, s.nrm @ finger_back[k])
        palm[m] = (palm * (1 - fade) + side * fade)[m]
        on_finger[m] = fade[m]
    dorsal = 1.0 - palm

    # Fine skin: a net of lines on the back, ridges (fingerprints) on the palm side.
    net = cells(s, 0.085, SEED)
    net2 = cells(s, 0.19, SEED + 1)
    out.height += dorsal * (0.0022 * step(0.0, 0.022, net) + 0.0030 * step(0.0, 0.03, net2))
    ridge = np.zeros(S.shape)
    for k in f:
        d = unit(f[k][3] - f[k][2])
        x = np.cross(finger_back[k], d)
        core = f[k][3] - d * 0.55
        X, Y = (s.pos - core) @ x, (s.pos - core) @ d
        loop = np.sqrt((X * 1.25) ** 2 + np.where(Y > 0, Y, Y * 0.45) ** 2 + 0.002) + 0.10 * noise.at(s.pos, 0.6)
        m = finger_of == k
        ridge[m] = np.sin(loop * 2 * np.pi / 0.052)[m] * step(1.7, 2.1, part_t)[m]
    flow = T * cm_t * 0.8 + S * cm_s * 0.5 + 0.5 * noise.at(s.pos, 2.2)
    ridge += np.sin(flow * 2 * np.pi / 0.06) * (1 - step(1.5, 1.9, part_t) * (on_finger > 0)) * 0.7
    out.height += palm * 0.0016 * ridge

    # Joints: back of the fingers, folds on the palm side.
    for k, js in f.items():
        fb = finger_back[k]
        for i, (rows, gap, depth, wide) in ({1: (6, 0.13, 0.012, 0.75), 2: (4, 0.10, 0.008, 0.62)} if k != 1 else {1: (4, 0.16, 0.008, 0.8), 2: (6, 0.12, 0.011, 0.8)}).items():
            wide *= 0.82 if k == 5 else 1.0
            d = js[i + 1] - js[i - 1]
            draw_joint(s, out, js[i], d, fb, noise, wide, rows, gap, depth, True, reach=0.75, red=0.55)
            draw_joint(s, out, js[i], d, fb, noise, wide * 1.15, 2 if i == 1 else 1, 0.11, 0.022, False, reach=0.6)
        if k != 1:
            d = js[1] - js[0]
            draw_joint(s, out, js[0] + d * 0.52, d, fb, noise, 0.95, 2, 0.13, 0.022, False, reach=0.6)
            draw_joint(s, out, js[0], d, back, noise, 1.0, 5, 0.17, 0.0045, True, reach=1.0, red=0.60)

    # The palm's lines (S across, T along), and many short faint ones.
    inside = palm * step(-0.1, 0.12, T) * (1 - step(1.18, 1.32, T))
    x, y = S * cm_s, T * cm_t
    to = lambda pts: np.array(pts) * [cm_s, cm_t]
    lines = [(curve(to([(-0.20, 0.80), (0.12, 0.74), (0.42, 0.55), (0.52, 0.28), (0.46, 0.05)])), 0.022, 0.046),  # round the thumb
             (curve(to([(-0.20, 0.82), (0.20, 0.76), (0.62, 0.64), (1.05, 0.48)])), 0.019, 0.042),                  # across the middle
             (curve(to([(1.28, 0.80), (0.85, 0.82), (0.45, 0.92), (0.20, 1.08)])), 0.020, 0.042),                   # under the fingers
             (curve(to([(0.60, 0.12), (0.56, 0.45), (0.52, 0.85)])), 0.012, 0.028)]
    wob = noise.at(s.pos, 1.1) * 0.07 + noise.at(s.pos, 0.3) * 0.02
    for _ in range(110):
        a = np.array([rng.uniform(-0.2, 1.25), rng.uniform(0.05, 1.15)]) * [cm_s, cm_t]
        th = rng.choice([0.5, 1.45, 2.4]) + rng.normal(0, 0.35)
        ln = rng.uniform(0.5, 1.8)
        lines.append((np.array([a, a + ln * np.array([np.cos(th), np.sin(th)])]), rng.uniform(0.002, 0.007), rng.uniform(0.014, 0.024)))
    for pts, depth, wide in lines:
        lo, hi = pts.min(0) - 0.4, pts.max(0) + 0.4
        m = (inside > 0) & (x > lo[0]) & (x < hi[0]) & (y > lo[1]) & (y < hi[1])
        if not m.any():
            continue
        d, t = polyline_distance(x[m] + wob[m], y[m] + wob[m], pts)
        k = step(0.0, 0.12, t) * step(1.0, 0.8, t) * inside[m]
        out.height[m] -= depth * bump(d, wide) * k
        out.height[m] += depth * 0.3 * (bump(d, 0.16) - bump(d, wide)) * k
        out.grime[m] = np.maximum(out.grime[m], np.clip(depth / 0.022, 0, 1) * 0.60 * bump(d, wide) * k)

    # Creases across the wrist's palm side.
    for o, dep in ((-0.02, 0.02), (0.035, 0.014)):
        d = T * cm_t - o * cm_t + 0.10 * noise.at(s.pos, 1.3) - 0.25 * (S - 0.5) ** 2
        out.height -= palm * dep * bump(d, 0.035)
    # Cords to the fingers, under the skin of the back.
    for k in range(2, 6):
        s1 = ((f[k][0] - f[2][0]) @ ax) / cm_s
        at = 0.42 + (s1 - 0.42) * np.clip(T, 0, 1)
        out.height += dorsal * (1 - on_finger) * 0.045 * bump((S - at) * cm_s, 0.24) * step(0.15, 0.6, T) * step(1.08, 0.9, T)

    # Nails last: they lie over everything.
    out.grime *= 1.0
    for c in nails:
        k = min(f, key=lambda k: np.linalg.norm(mesh.p[c].mean(0) - f[k][3]))
        draw_nail(s, out, mesh, c, f[k][3] - f[k][2], noise, rng, False, k == 1, 1.25)

    # Redness: fingertips, knuckles (above), the pads of the palm; pale hollows between.
    tipness = step(2.0, 2.9, part_t) * (on_finger > 0)
    pads = palm * (1 - on_finger) * np.maximum(bump(np.hypot((S - 1.05) * cm_s, (T - 0.42) * cm_t), 2.4), bump(np.hypot((S + 0.05) * cm_s, (T - 0.40) * cm_t), 2.4))
    out.flush += (1 - out.nail) * (0.55 * tipness * (0.6 + 0.4 * palm) + 0.40 * pads + 0.20 * palm * on_finger + 0.10 * noise.at(s.pos, 0.9, 3) + 0.10 * out.grime * palm)
    own = edge_fade(mesh, s, HAND, wrist, 0.4, 3.2)
    return s, out, palm, own


def draw_foot(mesh, size):
    s = Sheet(mesh, FOOT, size, only=lambda uv: FOOT_MIRROR * 0.5 < uv[0] < 0.3670 and uv[1] > 0.83)
    noise, rng, out = Noise(SEED + 5), np.random.default_rng(SEED + 5), Paint(s)
    J = mesh.joint
    t = {k: [J["l-toe-%d-%d" % (k, i)] for i in range(1, 4 if k == 1 else 5)] for k in range(1, 6)}
    ankle = J["l-ankle"]
    sole = step(0.25, 0.75, -s.nrm[..., 1]) * step(-74.5, -78.0, s.pos[..., 1])
    ball = (t[1][0] + t[5][0]) * 0.5
    al = unit((ball - ankle) * [1, 0, 1])
    ax = unit(t[5][0] - t[1][0])
    S = ((s.pos - t[1][0]) @ ax) / np.linalg.norm(t[5][0] - t[1][0])
    T = ((s.pos - ankle) @ al) / ((ball - ankle) @ al)
    net, net2 = cells(s, 0.10, SEED + 2), cells(s, 0.24, SEED + 3)
    out.height += (1 - 0.4 * sole) * (0.0022 * step(0.0, 0.024, net) + 0.0032 * step(0.0, 0.035, net2))
    out.height += sole * 0.0014 * np.sin((T * 9.0 + S * 3.0 + 0.6 * noise.at(s.pos, 2.0)) * 2 * np.pi / 0.065)
    up = np.array([0.0, 1.0, 0.0])
    tipness = np.zeros(S.shape)
    for k, js in t.items():
        d = js[-1] - js[-2]
        for i in range(1, len(js) - 1):
            wide = 1.15 if k == 1 else 0.62
            draw_joint(s, out, js[i], js[i + 1] - js[i - 1], up, noise, wide, 5 if i == 1 else 3, 0.13, 0.010, True, reach=0.7, red=0.5)
            draw_joint(s, out, js[i], js[i + 1] - js[i - 1], up, noise, wide, 1, 0.12, 0.022, False, reach=0.5)
        draw_joint(s, out, js[0], js[1] - js[0], up, noise, 1.1, 5, 0.19, 0.006, True, reach=1.1, red=0.25)
        tipness = np.maximum(tipness, bump(np.linalg.norm(s.pos - js[-1], axis=2), 1.3 if k == 1 else 0.9))
    # Sole: folds along the arch, cracks and hard skin at the heel's rim.
    arch = sole * step(0.15, 0.4, T) * step(1.0, 0.7, T)
    for o in (0.18, 0.40, 0.62):
        d = (S - o) * 7.5 + 0.9 * noise.at(s.pos, 3.0) + 0.12 * noise.at(s.pos, 0.5)
        out.height -= arch * 0.012 * bump(d, 0.05) * np.clip(0.6 + noise.at(s.pos, 1.5), 0, 1)
    heel = step(0.12, -0.10, T)
    rim = heel * bump(s.pos[..., 1] + 80.6, 1.3)
    crack = noise.at(s.pos * [1, 0.18, 1], 0.32, 2)
    out.height -= rim * 0.012 * bump(crack, 0.07)
    out.grime = np.maximum(out.grime, rim * 0.35 * bump(crack, 0.08))
    for k in range(1, 6):                            # cords to the toes
        at = np.linspace(0.05, 0.95, 5)[k - 1]
        out.height += (1 - sole) * 0.05 * bump((S - (0.35 + (at - 0.35) * np.clip(T, 0, 1))) * 7.5, 0.26) * step(0.35, 0.7, T) * step(1.12, 0.95, T)
    for c in mesh.components("toenails"):
        k = min(t, key=lambda k: np.linalg.norm(mesh.p[c].mean(0) - t[k][-1]))
        draw_nail(s, out, mesh, c, t[k][-1] - t[k][-2], noise, rng, True, k == 1, 1.9 if k == 1 else 0.95)
    weight = sole * np.maximum(heel, step(0.72, 0.95, T))
    out.flush += (1 - out.nail) * (0.55 * tipness + 0.45 * weight + 0.35 * heel * (1 - sole) + 0.10 * noise.at(s.pos, 1.0, 3) - 0.12 * arch)
    own = edge_fade(mesh, s, FOOT, ankle, 0.4, 4.0)
    return s, out, sole, own


def edge_fade(mesh, sheet, area, joint, start, full):
    """0 at the island's border with the limb (the wrist, the ankle), 1 from `full` cm on: the join stays the old skin."""
    from scipy.spatial import cKDTree
    u = mesh.uv[mesh.quad_uvs].mean(1)
    centre = mesh.p[mesh.quads].mean(1)
    near = (centre[:, 0] > 0) & (np.linalg.norm(centre - joint, axis=1) < 14.0)
    inside = (u[:, 0] > area[0]) & (u[:, 0] < area[2]) & (u[:, 1] > area[1] + 0.01)
    a, b = set(mesh.quads[inside & near].ravel()), set(mesh.quads[~inside & near].ravel())
    border = np.array(sorted(a & b))
    if not len(border):
        raise SystemExit("skin_rules: no border between the limb and %s" % (area,))
    d, _ = cKDTree(mesh.p[border]).query(sheet.pos.reshape(-1, 3), workers=-1)
    # past the island's edge the rules stop: the legs' skin shares this part of the texture
    return step(start, full, d.reshape(sheet.size, sheet.size)) * step(10.0, 5.0, sheet.outside * 2048.0 / sheet.size)


def draw_body(mesh, size):
    s = Sheet(mesh, (0, 0, 1, 1), size)
    J, noise = mesh.joint, Noise(SEED + 9)
    p = s.pos.copy()
    n = s.nrm.copy()
    flip = p[..., 0] < 0
    p[flip, 0] *= -1
    n[flip, 0] *= -1
    ball = lambda at, r: bump(np.linalg.norm(p - np.asarray(at), axis=2), r)
    head = mesh.p[(mesh.p[:, 1] > J["l-eye"][1] - 7) & (np.abs(mesh.p[:, 0]) < 0.8)]
    nose = head[head[:, 2].argmax()]
    eye, mouth = J["l-eye"], J["mouth"]
    from scipy.spatial import cKDTree
    ear = mesh.p[mesh.groups["ears"]]
    ear = ear[ear[:, 0] > 0]
    ear_d = cKDTree(ear).query(p.reshape(-1, 3), workers=-1)[0].reshape(size, size)
    ears = step(0.9, 0.15, ear_d)
    cheek = np.array([eye[0] + 1.6, nose[1] + 0.2, eye[2] - 1.0])
    knee, elbow, wrist, shoulder, ankle, hip = (J[k] for k in ("l-knee", "l-elbow", "l-hand", "l-shoulder", "l-ankle", "l-upper-leg"))
    front = step(-0.1, 0.6, n[..., 2])
    # Redness: thin skin and skin that is pressed and rubbed.
    flush = 0.85 * ears + 0.50 * ball(nose, 1.5) + 0.35 * ball(nose + [1.1, -0.2, -0.9], 0.8) + 0.55 * ball(cheek, 2.6) + 0.22 * ball([0, mouth[1] - 3.4, nose[2] - 1.5], 1.5)
    flush += 0.40 * ball(knee + [0, 0.5, 4.5], 4.2) * front
    arm = unit(wrist - elbow)
    upper = unit(elbow - shoulder)
    point = unit(upper - arm)                        # the way the elbow points
    flush += 0.50 * ball(elbow + point * 3.2, 3.0) + 0.18 * ball(shoulder + [2.0, 4.5, 0], 6.0) + 0.3 * ball(ankle + [0, -4, -4], 4.0)
    flush += 0.13 * noise.at(p, 3.5, 3) * step(0.0, 0.2, 1 - ears)
    # Veins: a few wandering lines down the forearm's soft side, its top, the back of the hand and the foot.
    veins = np.zeros((size, size))
    wob = noise.at(p, 4.0) * 0.9 + noise.at(p, 1.4) * 0.25

    def limb_lines(a, b, zero, lines, wide):
        d = b - a
        L = np.linalg.norm(d)
        d = d / L
        x = unit(zero - d * (zero @ d))
        y = np.cross(d, x)
        r = p - a
        t = (r @ d) / L
        cx, cy = r @ x, r @ y
        ang = np.arctan2(cy, cx)
        rad = np.hypot(cx, cy)
        for pts, w in lines:
            pts = np.array(pts)
            m = (t > pts[:, 0].min() - 0.03) & (t < pts[:, 0].max() + 0.03) & (rad < 9)
            mid = np.interp(t[m], pts[:, 0], pts[:, 1])
            off = np.angle(np.exp(1j * (ang[m] - mid))) * rad[m] + wob[m]
            ends = step(pts[0, 0] - 0.02, pts[0, 0] + 0.10, t[m]) * step(pts[-1, 0] + 0.02, pts[-1, 0] - 0.10, t[m])
            veins[m] = np.maximum(veins[m], w * bump(off, wide) * ends)
    # the forearm's soft side is the palm's: away from the back of the hand
    f2, f5 = J["l-finger-2-1"], J["l-finger-5-1"]
    back = unit(np.cross((f2 + f5) * 0.5 - wrist, f5 - f2))
    nail = mesh.components("fingernails")
    if np.mean([mesh.n[c].mean(0) @ back for c in nail]) < 0:
        back = -back
    limb_lines(elbow, wrist, -back, [([(0.0, -0.4), (0.35, -0.1), (0.7, 0.25), (1.05, 0.1)], 0.8), ([(0.1, 0.8), (0.45, 0.5), (0.75, 0.3)], 0.6),
                                     ([(0.05, 1.7), (0.5, 1.5), (1.05, 1.9)], 0.7), ([(0.2, -1.5), (0.6, -1.2), (1.05, -0.6)], 0.6)], 0.22)
    limb_lines(shoulder, elbow, -back, [([(0.35, 0.3), (0.7, 0.1), (1.0, -0.2)], 0.5)], 0.25)

    def flat_lines(o, ax, ay, facing, lines, wide, depth):
        r = p - o
        sx, ty = ax @ ax, ay @ ay
        S, T = (r @ ax) / sx, (r @ ay) / ty
        x, y = S * np.sqrt(sx), T * np.sqrt(ty)
        m = (facing > 0.1) & (S > -0.6) & (S < 1.6) & (T > -0.3) & (T < 1.25) & (np.abs(r @ unit(np.cross(ax, ay))) < depth)
        for pts, w in lines:
            c = curve(np.array(pts) * [np.sqrt(sx), np.sqrt(ty)])
            d, t = polyline_distance(x[m] + 0.45 * wob[m], y[m] + 0.45 * wob[m], c)
            veins[m] = np.maximum(veins[m], w * bump(d, wide) * step(0, 0.15, t) * step(1.0, 0.85, t) * step(0.1, 0.5, facing[m]))
    ax = f5 - f2
    ay = (f2 + f5) * 0.5 - wrist
    o = wrist - ax * 0.5
    net = [([(0.15, 1.02), (0.22, 0.75), (0.40, 0.45), (0.30, 0.0)], 0.9), ([(0.50, 1.02), (0.52, 0.80), (0.40, 0.45)], 0.8), ([(0.84, 1.02), (0.80, 0.70), (0.95, 0.30), (0.80, -0.1)], 0.9),
           ([(0.22, 0.75), (0.52, 0.62), (0.80, 0.70)], 0.6), ([(-0.25, 0.55), (0.05, 0.30), (0.30, 0.0)], 0.7)]
    flat_lines(o, ax, ay, n @ back, net, 0.17, 3.0)
    t1, t5 = J["l-toe-1-1"], J["l-toe-5-1"]
    ax = t5 - t1
    ay = ((t1 + t5) * 0.5 - ankle) * [1, 0, 1]
    foot_up = step(0.0, 0.6, n[..., 1]) * step(-66, -72, p[..., 1])
    flat_lines(ankle * [1, 0, 1] + [0, t1[1], 0] - ax * 0.5, ax, ay, foot_up, [([(0.10, 0.95), (0.35, 0.85), (0.65, 0.84), (0.95, 0.80)], 0.8), ([(0.10, 0.95), (0.15, 0.55), (0.10, 0.05)], 0.8),
                                                                              ([(0.65, 0.84), (0.55, 0.45), (0.70, 0.05)], 0.6)], 0.20, 12.0)
    # Sun: the face's middle, shoulders, upper chest and back, the outside of the arms.
    sun = np.maximum.reduce([0.95 * ball(nose + [0, 0.8, -0.8], 2.4), 0.95 * ball(cheek, 3.0), 0.55 * ball([0, eye[1] + 5, eye[2]], 5.0), 0.75 * ball(shoulder + [0, 3, 0], 9.0),
                             0.40 * ball([0, shoulder[1] - 3, 8], 11.0), 0.45 * ball([0, shoulder[1] - 3, -8], 14.0)])
    r = p - elbow
    t = (r @ arm) / np.linalg.norm(wrist - elbow)
    on = step(-0.9, -0.2, t) * step(1.45, 1.1, t) * step(11.0, 6.5, np.linalg.norm(r - np.clip(t, -1, 1.4)[..., None] * (wrist - elbow), axis=2))
    outer = step(-0.5, 0.6, n @ back)
    sun = np.maximum(sun, 0.7 * on * outer)
    # Body hair: forearms (the outside more), shins and calves, a little on the thighs.
    hair = step(-0.05, 0.25, t) * step(1.12, 0.92, t) * on * (0.35 + 0.65 * outer)
    h = p[..., 1]
    leg = (p[..., 0] < 32) & (h < hip[1] - 10)
    hair = np.maximum(hair, leg * step(ankle[1] - 1, ankle[1] + 7, h) * step(hip[1] - 12, knee[1] + 6, h) * np.where(h < knee[1] - 5, 1.0, 0.55))
    lips = lip_edge(mesh, size)
    hair = np.where(lips >= 0, lips, hair)
    return s, np.clip(flush, -0.2, 1), np.clip(veins, 0, 1), np.clip(sun, 0, 1), np.clip(hair, 0, 1)


def lip_edge(mesh, size):
    """Round the mouth: 1 at the lips' inner edge (the mesh's opening), 0 from LIP_REACH on. -1 outside MOUTH.

    The scan leaves a pale ring there, and it shows as a white gap between the lips; the shader paints this lip and gum."""
    from scipy.spatial import cKDTree
    lips = set(mesh.groups["lips"].tolist())
    edges = {}
    for q, t in zip(mesh.quads, mesh.quad_uvs):
        c = mesh.uv[t].mean(0)
        if not (MOUTH[0] < c[0] < MOUTH[2] and MOUTH[1] < c[1] < MOUTH[3]) or not any(int(i) in lips for i in q):
            continue
        for i in range(4):
            e = tuple(sorted((int(t[i]), int(t[(i + 1) % 4]))))
            edges[e] = edges.get(e, 0) + 1
    middle = np.array([(MOUTH[0] + MOUTH[2]) * 0.5, (MOUTH[1] + MOUTH[3]) * 0.5])
    rim = [e for e, n in edges.items() if n == 1 and np.hypot(*((mesh.uv[list(e)].mean(0) - middle) * [3.0, 1.0])) < 0.022]
    if len(rim) < 8:
        raise SystemExit("skin_rules: the lips' inner edge was not found")
    line = np.concatenate([mesh.uv[a] + (mesh.uv[b] - mesh.uv[a]) * k for a, b in rim for k in np.linspace(0, 1, 9)[:, None, None]]).reshape(-1, 2)
    x, y = np.meshgrid((np.arange(size) + 0.5) / size, (np.arange(size) + 0.5) / size)
    out = np.full((size, size), -1.0)
    box = (x > MOUTH[0]) & (x < MOUTH[2]) & (y > MOUTH[1]) & (y < MOUTH[3])
    d, _ = cKDTree(line).query(np.stack([x[box], y[box]], 1))
    lo, hi = line.min(0), line.max(0)                 # inside the opening counts as the edge itself
    c, h = (lo + hi) * 0.5, (hi - lo) * 0.5
    inside = ((x[box] - c[0]) / h[0]) ** 2 + ((y[box] - c[1]) / h[1]) ** 2 < 1.0
    out[box] = np.clip(1.0 - np.where(inside, 0.0, d) / LIP_REACH, 0.0, 1.0)
    return out


def draw_tile(size):
    import cv2
    rng = np.random.default_rng(SEED + 20)
    freckles, moles, hairs = (np.zeros((size, size), np.float32) for _ in range(3))

    def dot(layer, x, y, r, rank, rough):
        R = int(np.ceil(r * 2)) + 2
        gy, gx = np.mgrid[-R:R + 1, -R:R + 1].astype(np.float32)
        a = np.arctan2(gy, gx)
        q = np.hypot(gx, gy * rng.uniform(0.8, 1.25)) / (r * (1 + rough * np.sin(a * 2 + rng.uniform(0, 6)) + rough * 0.6 * np.sin(a * 3 + rng.uniform(0, 6))))
        v = step(1.35, 0.30, q) * rank
        iy, ix = (int(y) + gy.astype(int)) % size, (int(x) + gx.astype(int)) % size
        layer[iy, ix] = np.maximum(layer[iy, ix], v)
    k = size / 1024.0
    for _ in range(2300):
        dot(freckles, *rng.uniform(0, size, 2), (1.7 + 2.6 * rng.random() ** 2) * k, rng.uniform(0.12, 1.0), 0.22)
    for _ in range(26):
        dot(moles, *rng.uniform(0, size, 2), rng.uniform(1.4, 3.0) * k, rng.uniform(0.15, 1.0), 0.10)
    big = np.zeros((size * 2, size * 2), np.float32)
    for _ in range(1500):
        p = rng.uniform(0, size * 2, 2)
        th, bend, ln = rng.normal(0, 0.32), rng.normal(0, 0.012), rng.uniform(60, 150) * k
        pts = [p]
        for i in range(12):
            pts.append(pts[-1] + ln / 12 * np.array([np.cos(th), np.sin(th)]))
            th += bend * ln / 12
        pts = np.array(pts)
        rank = float(rng.uniform(0.2, 1.0))
        for dx in (-size * 2, 0, size * 2):
            for dy in (-size * 2, 0, size * 2):
                q = ((pts + [dx, dy]) * 16).round().astype(np.int32)
                if (q.max(0) < 0).any() or (q.min(0) > size * 32).any():
                    continue
                for i in range(12):
                    cv2.line(big, tuple(map(int, q[i])), tuple(map(int, q[i + 1])), rank * (1 - 0.6 * i / 12), 2 if i < 7 else 1, cv2.LINE_AA, 4)
    hairs = cv2.resize(big, (size, size), interpolation=cv2.INTER_AREA)
    # Mottling, as blood shows through real skin: patches with clear edges, their borders wandering, a fine net of paler
    # lines between small islands, and a little grain. Seamless: the noise is made from its own frequencies.
    f = np.hypot(np.fft.fftfreq(size)[:, None], np.fft.rfftfreq(size)[None]) * size

    def seamless(low, high, slope):
        spec = np.fft.rfft2(rng.standard_normal((size, size))) * np.where(f > 0, 1.0 / np.maximum(f, low) ** slope, 0) * (f < high)
        m = np.fft.irfft2(spec, s=(size, size))
        return m / m.std()
    patches = np.tanh(0.9 * seamless(9.0, 260, 1.6))
    islands = 1.0 - 2.0 * np.exp(-(seamless(22.0, 300, 2.2) / 0.75) ** 2)
    grain = seamless(90.0, 420, 1.2)
    mottle = 0.66 * patches + 0.17 * islands + 0.15 * grain
    mottle = (mottle - mottle.mean()) / mottle.std()
    return freckles, moles, hairs, np.clip(0.5 + mottle * 0.20, 0, 1)


def save(path, r, g, b, a):
    import cv2
    img = np.stack([b, g, r, a], 2)
    cv2.imwrite(path, (np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8), [cv2.IMWRITE_PNG_COMPRESSION, 4])
    print("skin_rules: %s" % path)


def main():
    ensure_modules()
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    out = args[0] if args else OUT
    os.makedirs(out, exist_ok=True)
    div = 2 if "--half" in sys.argv else 1
    mesh = Mesh()
    sheets = []
    for draw in (draw_hand, draw_foot):
        s, o, palm, own = draw(mesh, 2048 // div)
        nx, ny = s.normal(o.height)
        fill = lambda a: a[s.near[0], s.near[1]]
        sheets.append([fill(np.asarray(a, np.float32)) for a in (nx * 0.5 + 0.5, ny * 0.5 + 0.5, np.clip(o.flush, -0.25, 1) * 0.8 + 0.2, palm, o.nail, o.white, o.grime, own)])
    both = [np.concatenate(pair, 1) for pair in zip(*sheets)]
    save(os.path.join(out, "hand_n.png"), *both[:4])
    save(os.path.join(out, "hand_m.png"), *both[4:])
    s, flush, veins, sun, hair = draw_body(mesh, 2048 // div)
    fill = lambda a: np.asarray(a)[s.near[0], s.near[1]]
    save(os.path.join(out, "body.png"), fill(flush) * 0.8 + 0.2, fill(veins), fill(sun), fill(hair))
    save(os.path.join(out, "tile.png"), *draw_tile(1024))


if __name__ == "__main__":
    main()
