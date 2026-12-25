"""Paints what the leather wings are drawn with, by rule and without any scan (docs/design/serpentrix.md):

    python3 tools/serpentrix/leather_paint.py <out folder>

T_LeatherWing.png    the whole spread wing (leather.py SHEET): R veins, G how thin the skin is, B how thick scales lie on it, A 0 where it is torn
T_LeatherWing_N.png  its folds, stretch lines, veins and hem as bumps
T_LeatherSkin.png    a tile of 8 cm: R each grain's own number, G height, B the lines between
T_SerpentScale.png   a tile of 12 cm for arm and fingers: R each scale's own number, G height, B tone
T_LeatherSkin_N.png, T_SerpentScale_N.png   the bumps of both tiles
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy.interpolate import LinearNDInterpolator
from scipy.ndimage import gaussian_filter
from scipy.spatial import cKDTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import leather as L  # noqa: E402

N, HIGH = 2048, 1024
WIDE = L.SHEET[1] - L.SHEET[0]
METRE = N / WIDE


def noise(n, cell, seed, octaves=4):
    """Soft noise that tiles, 0 to 1."""
    rng = np.random.default_rng(seed)
    out, amp, total = np.zeros((n, n), "f4"), 1.0, 0.0
    for _ in range(octaves):
        k = max(2, int(round(n / cell)))
        g = rng.random((k, k)).astype("f4")
        u = (np.arange(n) + 0.5) / n * k - 0.5
        i = np.floor(u).astype(int)
        f = (u - i).astype("f4")
        f = f * f * (3 - 2 * f)
        a, b = i % k, (i + 1) % k
        rows = g[a] * (1 - f)[:, None] + g[b] * f[:, None]
        out += amp * (rows[:, a] * (1 - f) + rows[:, b] * f)
        total += amp
        amp *= 0.5
        cell = max(2.0, cell / 2)
    return out / total


def normals(h, strength):
    """Baked the OpenGL way: green is up the picture."""
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5 * strength
    n = np.stack([-dx, dy, np.ones_like(h)], -1)
    return n / np.linalg.norm(n, axis=-1, keepdims=True)


def save(path, a):
    Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype("u1")).save(path, compress_level=4)


def line(q, r):
    p = L.finger_line(np.asarray(q, float), np.asarray(r, float), L.DEFAULTS)
    return L.sheet(p) * (N, HIGH)


def veins(rng):
    """Trees of vessels: from the arm and out of every finger, forking toward the edge."""
    lay = Image.new("L", (N, HIGH), 0)
    pen = ImageDraw.Draw(lay)

    def grow(q, r, dq, dr, wide, left):
        pts, qs, rs = [], [], []
        for _ in range(left):
            qs.append(q)
            rs.append(r)
            q += dq
            r += dr
            dq = dq * 0.93 + rng.normal() * 0.0075
            dr = dr * 0.985 + 0.0006 + rng.normal() * 0.0038
            if r > 0.985 or q < 0.03 or q > 6.97 or r < 0.02:
                break
            if wide > 0.9 and rng.random() < 0.065 and len(qs) > 3:
                way = 1 if rng.random() < 0.5 else -1
                grow(q, r, dq + way * rng.uniform(0.012, 0.030), dr * 0.8, wide * 0.62, int(left * 0.7))
                wide *= 0.86
        if len(qs) < 3:
            return
        pts = line(np.clip(qs, 0, 7), np.clip(rs, 0, 1))
        for i in range(len(pts) - 1):
            w = wide * (1 - 0.65 * i / len(pts))
            pen.line([tuple(pts[i]), tuple(pts[i + 1])], fill=int(np.clip(70 + 60 * w, 60, 255)), width=max(1, int(round(w))))

    for g in L.FINGERS:
        for r in np.linspace(0.10, 0.80, 6):
            for way in (1, -1):
                if 0.1 < g + way * 0.1 < 6.9:
                    grow(g + way * 0.03, r + rng.normal() * 0.02, way * rng.uniform(0.018, 0.034) / (0.4 + r), rng.uniform(0.004, 0.013), rng.uniform(1.6, 3.4), 60)
    for q in np.linspace(0.08, 0.92, 7):
        grow(q, 0.03, rng.normal() * 0.006, 0.013, rng.uniform(2.5, 4.4), 90)
    return np.asarray(lay.filter(ImageFilter.GaussianBlur(0.7)), "f4") / 255


def wing_sheet(out):
    rng = np.random.default_rng(11)
    # Where on the wing each dot of the sheet is.
    q, r = np.meshgrid(np.linspace(0, 7, 141), np.linspace(0, 1.06, 60), indexing="ij")
    at = L.sheet(L.finger_line(q.ravel(), np.clip(r.ravel(), 0, 1), L.DEFAULTS))
    keep = r.ravel() <= 1.0
    wide, high = N // 4, HIGH // 4
    v, u = np.meshgrid((np.arange(high) + 0.5) / high, (np.arange(wide) + 0.5) / wide, indexing="ij")
    dots = np.stack([u, v * 0.5], -1).reshape(-1, 2)      # both ways alike long
    f = LinearNDInterpolator(at[keep], np.stack([q.ravel()[keep], r.ravel()[keep]], 1))
    qr = f(np.stack([u, v], -1).reshape(-1, 2)).reshape(high, wide, 2)
    inside = ~np.isnan(qr[..., 0])
    near = cKDTree(np.argwhere(inside)).query(np.argwhere(~inside))[1]
    src = np.argwhere(inside)[near]
    qr[~inside] = qr[src[:, 0], src[:, 1]]
    big = np.stack([np.asarray(Image.fromarray(qr[..., i].astype("f4")).resize((N, HIGH), Image.BICUBIC)) for i in range(2)], -1)
    Q, R = big[..., 0], big[..., 1]
    n1, n2, n3 = (n[:HIGH] for n in (noise(N, 260, 1), noise(N, 60, 2), noise(N, 14, 3, 3)))
    # The way to the nearest finger, metres (from the lines themselves).
    bones = np.vstack([L.sheet(L.finger(g, np.linspace(0, 1, 300), L.DEFAULTS)) for g in L.FINGERS] +
                      [L.sheet(np.stack([np.interp(np.linspace(0, 3, 400), range(4), L.JOINTS[:, i]) for i in range(3)], 1))])
    d = cKDTree(bones * (1, 0.5)).query(dots, workers=-1)[0].reshape(high, wide) * WIDE
    D = np.asarray(Image.fromarray(d.astype("f4")).resize((N, HIGH), Image.BICUBIC))
    arm = L.sheet(np.stack([np.interp(np.linspace(0, 2.2, 400), range(4), L.JOINTS[:, i]) for i in range(3)], 1))
    da = cKDTree(arm * (1, 0.5)).query(dots, workers=-1)[0].reshape(high, wide) * WIDE
    DA = np.asarray(Image.fromarray(da.astype("f4")).resize((N, HIGH), Image.BICUBIC))
    vein = veins(rng)
    hem = np.exp(-(((1 - R) / 0.022) ** 2))
    thin = np.clip(L.ss(0.004, 0.10, D) * L.ss(0.0, 0.30, R + 0.15) * (0.72 + 0.56 * (n1 - 0.5)) + 0.18 * (n2 - 0.5), 0, 1) * (1 - 0.55 * hem) * (1 - 0.65 * np.clip(vein * 1.6, 0, 1))
    scaled = np.clip(np.maximum(L.ss(0.36, 0.05, DA + 0.14 * (n1 - 0.5) + 0.05 * (n2 - 0.5)), 0.95 * L.ss(0.115, 0.012, D + 0.05 * (n1 - 0.5))), 0, 1)
    # Stretch lines: across the skin from finger to finger, bunched and never straight; folds: from the wrist to the edge.
    warp = R * 1.0 + 0.030 * (n1 - 0.5) + 0.010 * (n2 - 0.5)
    lines = 0.5 + 0.5 * np.sin(warp * 2 * np.pi * 34 + 5 * n1)
    lines2 = 0.5 + 0.5 * np.sin(warp * 2 * np.pi * 81 + 9 * n2)
    k = np.where(Q < 1, Q, np.mod(Q - 1, 2) / 2)
    fold = np.exp(-(((np.mod(k * (3 + 2 * (Q < 1)) + 0.25 * (n1 - 0.5), 1) - 0.5) / 0.09) ** 2))
    # Real skin sags in small puckers beside each bone.
    pucker = (0.5 + 0.5 * np.sin(R * 2 * np.pi * 58 + 7 * n2)) * np.exp(-((D - 0.016) / 0.016) ** 2)
    h = (0.55 * (1 - lines ** 5) * L.ss(0.25, 0.6, n1) + 0.22 * (1 - lines2 ** 4) + 0.55 * fold * L.ss(0.12, 0.5, R) + 1.10 * np.clip(vein * 1.5, 0, 1) + 1.0 * pucker + 1.6 * hem + 0.8 * n2 + 0.45 * n3)
    nrm = normals(h, 1.35)
    # A life's nicks in the hem and a few healed holes.
    lay = Image.new("L", (N, HIGH), 255)
    pen = ImageDraw.Draw(lay)
    for q0, deep, wide in ((0.45, 0.030, 0.035), (1.62, 0.055, 0.030), (2.71, 0.020, 0.018), (3.80, 0.028, 0.024), (4.42, 0.066, 0.028), (5.55, 0.032, 0.020), (6.31, 0.022, 0.024)):
        t = np.linspace(-1, 1, 15)
        inner = 1 - deep * (1 - np.abs(t)) ** 0.75 * (1 + 0.35 * rng.normal(size=15)) - 0.001
        a = line(np.clip(q0 + wide * t, 0, 7), np.clip(inner, 0, 1))
        c = line(np.clip(q0 + wide * t[::-1], 0, 7), np.ones(15))
        c = c + (c - line(np.clip(q0 + wide * t[::-1], 0, 7), np.full(15, 0.97))) * 1.2
        pen.polygon([tuple(p) for p in np.vstack([a, c])], fill=0)
    for q0, r0, size in ((2.35, 0.72, 0.006), (4.9 - 0.45, 0.60, 0.009), (0.60, 0.66, 0.008)):
        c = line([q0], [r0])[0]
        a = np.linspace(0, 2 * np.pi, 13)[:-1]
        rr = size * METRE * (1 + 0.3 * rng.normal(size=12))
        pen.polygon([(c[0] + x * np.cos(b), c[1] + 1.7 * x * np.sin(b)) for x, b in zip(rr, a)], fill=0)
    alpha = np.asarray(lay.filter(ImageFilter.GaussianBlur(0.8)), "f4") / 255
    scar = np.clip(gaussian_filter(1 - alpha, 7) * 3.2, 0, 1)
    thin = thin * (1 - 0.8 * scar)
    save(os.path.join(out, "T_LeatherWing.png"), np.stack([np.clip(vein * 1.3, 0, 1), thin, scaled, alpha], -1))
    save(os.path.join(out, "T_LeatherWing_N.png"), nrm * 0.5 + 0.5)


def cells(n, count, seed, relax, stretch=1.0):
    """A tiling sheet of cells: the nearest cell, its number and the way to the line between two."""
    rng = np.random.default_rng(seed)
    p = rng.random((count, 2))
    g = (np.stack(np.meshgrid(np.arange(n), np.arange(n)), -1).reshape(-1, 2) + 0.5) / n
    few = g[rng.permutation(len(g))[:60000]]
    for _ in range(relax):
        j = cKDTree(p, boxsize=1).query(few, workers=-1)[1]
        off = few - p[j]
        off -= np.round(off)
        s = np.stack([np.bincount(j, off[:, i], count) for i in range(2)], 1) / np.maximum(np.bincount(j, minlength=count), 1)[:, None]
        p = np.mod(p + s, 1)
    d, j = cKDTree(p, boxsize=1).query(g, k=2, workers=-1)
    return j[:, 0].reshape(n, n), ((d[:, 1] - d[:, 0]) * np.sqrt(count)).reshape(n, n), rng.random(count), p, g, d[:, 0].reshape(n, n) * np.sqrt(count)


def tiles(out):
    j, edge, num, _, _, _ = cells(1024, 1500, 5, 2)
    grain = noise(1024, 9, 6, 2)
    dome = L.ss(0.0, 0.55, edge)
    skin = np.stack([num[j], dome * (0.72 + 0.28 * num[j]) * 0.9 + 0.1 * grain, L.ss(0.0, 0.16, edge)], -1)
    scales = shingles(1024, 9, 11)
    save(os.path.join(out, "T_LeatherSkin.png"), skin)
    save(os.path.join(out, "T_SerpentScale.png"), scales)
    # How high each stands against a texel's width: half a millimetre of grain on 8 cm, two millimetres of scale on 12 cm.
    save(os.path.join(out, "T_LeatherSkin_N.png"), normals(skin[..., 1], 0.0005 / 0.08 * 1024) * 0.5 + 0.5)
    save(os.path.join(out, "T_SerpentScale_N.png"), normals(scales[..., 1], 0.0020 / 0.12 * 1024) * 0.5 + 0.5)


def shingles(n, across, down):
    """Snake scales in staggered rows, each lying over the next: a pointed plate with a low keel, its free end raised. Tiles."""
    rng = np.random.default_rng(9)
    y, x = np.meshgrid((np.arange(n) + 0.5) / n * down * 2, (np.arange(n) + 0.5) / n * across, indexing="ij")
    warp, warp2 = noise(n, 150, 21, 2) - 0.5, noise(n, 150, 22, 2) - 0.5
    x, y = x + 0.30 * warp, y + 0.45 * warp2
    best, num, inner = np.full((n, n), -9.0, "f4"), np.zeros((n, n), "f4"), np.zeros((n, n), "f4")
    own = rng.random((2 * down, across)).astype("f4")
    big = 1 + 0.16 * (rng.random((2 * down, across)) - 0.5)
    row0 = np.floor(y).astype(int)
    for dr in range(-3, 2):
        row = row0 + dr
        half = np.mod(row, 2) * 0.5
        col0 = np.floor(x - half).astype(int)
        for dc in (-1, 0, 1):
            col = col0 + dc
            k = (np.mod(row, 2 * down), np.mod(col, across))
            u = (x - (col + half + 0.5)) / (0.56 * big[k])
            v = (y - row) / (2.75 * big[k])                          # 0 its hidden root, 1 its free end
            wide = np.sqrt(np.clip(1 - np.clip((v - 0.42) / 0.58, 0, 1) ** 2.2, 0, 1))
            d = np.where((v > 0) & (v < 1), 1 - np.abs(u) / np.maximum(wide, 1e-3), -1)
            on = d > 0
            h = v * 0.62 + 0.30 * np.clip(1 - u * u, 0, 1) + 0.10 * np.exp(-((u / 0.10) ** 2)) * L.ss(0.1, 0.4, v) - 0.55 * L.ss(0.16, 0.0, d) + 0.05 * own[k]
            take = on & (h > best)
            best, num, inner = np.where(take, h, best), np.where(take, own[k], num), np.where(take, d, inner)
    grain = noise(n, 7, 7, 2) - 0.5
    line = L.ss(0.0, 0.20, inner)
    tone = (0.30 + 0.70 * line) * (0.66 + 0.40 * num) * (0.86 + 0.28 * noise(n, 60, 8)) * (1 + 0.25 * grain)
    lines = np.sin(inner * 26 + 5 * num) * line
    h = np.clip((best + 0.1) / 1.1, 0, 1) * 0.92 + 0.018 * lines + 0.06 * grain
    return np.stack([num, h, tone * 0.9], -1)


if __name__ == "__main__":
    folder = sys.argv[1]
    os.makedirs(folder, exist_ok=True)
    wing_sheet(folder)
    tiles(folder)
