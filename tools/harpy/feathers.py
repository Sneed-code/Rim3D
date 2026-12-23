"""Draws the harpy's feather sheet: eight feathers, barb by barb, as data the game colours (docs/design/harpies.md).

    python3 feathers.py out_folder [height in pixels]

Sheet layout: 8 feathers side by side, root at the bottom. T_HarpyFeather (RGBA): R how light each barb is, G how far the
vane is from splitting there (the raggedness slider cuts where it is low), B the shaft, A coverage. T_HarpyFeather_N: normals.
0-2 flight feathers (one vane narrow), 3-4 inner flight (even vanes), 5-6 coverts (rounded), 7 down tuft.
"""
import os
import sys

import numpy as np
from PIL import Image

KINDS = [
    # narrow vane, wide vane (shares of the cell), how blunt the tip is, barb angle at the root, downy share at the root
    dict(lo=0.20, hi=0.40, blunt=1.5, angle=30, down=0.05),
    dict(lo=0.24, hi=0.42, blunt=1.3, angle=32, down=0.06),
    dict(lo=0.27, hi=0.42, blunt=1.7, angle=32, down=0.05),
    dict(lo=0.36, hi=0.42, blunt=2.0, angle=36, down=0.08),
    dict(lo=0.38, hi=0.42, blunt=1.8, angle=36, down=0.08),
    dict(lo=0.42, hi=0.43, blunt=1.5, angle=40, down=0.22),
    dict(lo=0.42, hi=0.42, blunt=1.25, angle=42, down=0.26),
    dict(lo=0.40, hi=0.40, blunt=1.5, angle=46, down=0.75),
]


def draw(kind, w, h, seed):
    rng = np.random.default_rng(seed)
    light, height, alpha, keep = (np.zeros((h, w), "f4") for _ in range(4))
    keep[:] = 1
    n = int(h / 2.1)
    mid = w * (0.5 + (kind["lo"] - kind["hi"]) * 0.5)
    steps = 90
    for side, reach in ((-1, kind["lo"]), (1, kind["hi"])):
        # Splits: here and there the vane parts, and the barbs on each side lean away from the gap.
        cuts = np.sort(rng.uniform(0.18, 0.97, 9))
        depth = rng.uniform(0.15, 1.0, 9)
        tone = np.convolve(rng.normal(size=n + 40), np.ones(9) / 9, "same")[:n]
        for i in range(n):
            v = i / n                                   # where on the shaft this barb starts
            env = (np.clip(v / 0.10, 0, 1) ** 0.6) * (1 - np.clip(v, 0, 1) ** (kind["blunt"] * 2.2)) ** 0.8
            length = reach * w * env / np.cos(np.radians(0)) + 2
            downy = np.clip((kind["down"] - v) / max(kind["down"], 1e-3), 0, 1)
            a0 = np.radians(kind["angle"] * (1.25 - 0.75 * v))      # flatter near the root, steeper at the tip
            t = np.linspace(0, 1, steps)
            near = np.argmin(np.abs(cuts - v))
            lean = np.exp(-((v - cuts[near]) / 0.012) ** 2) * np.sign(v - cuts[near] + 1e-6) * depth[near]
            out = length * t * (1 + rng.normal() * 0.035)
            rise = out * np.tan(np.pi / 2 - a0 * 1.0) * 0.34 + (length * 0.42) * t ** 2.2
            rise += lean * length * 0.10 * t ** 1.5 + rng.normal() * 1.2 * t
            if downy > 0:
                wob = downy * 9
                out = out + np.cumsum(rng.normal(size=steps)) * wob * 0.10
                rise = rise * (1 - 0.55 * downy) + np.cumsum(rng.normal(size=steps)) * wob * 0.13
            x = mid + side * out
            y = v * h * 0.985 + rise
            ok = (x > 1) & (x < w - 2) & (y > 0) & (y < h - 2)
            fade = np.clip((1 - t) / 0.10, 0, 1) * (1 - 0.35 * downy)
            bright = 0.62 + 0.10 * tone[i] * 3 + rng.normal() * 0.045 + 0.10 * t
            split = np.clip(np.abs(v - cuts[near]) / (0.004 + 0.03 * depth[near]), 0, 1) * 0.75 + 0.25 * rng.random()
            split = split * (1 - t) ** 0.35 + (1 - (1 - t) ** 0.35) * 0.1 * rng.random()
            m = 3 if downy < 0.3 else 1
            fx, fy = x[ok], y[ok]
            # Enough points that a steep barb leaves no gaps.
            k = max(2, int(np.hypot(np.diff(fx), np.diff(fy)).sum() * 1.3)) if len(fx) > 1 else 0
            if not k:
                continue
            u = np.linspace(0, len(fx) - 1, k)
            idx = np.arange(len(fx))
            fx, fy, fa, fs = (np.interp(u, idx, q) for q in (fx, fy, fade[ok], split[ok]))
            xi, yi = fx.astype(int), fy.astype(int)
            for o in range(m):
                yy = np.clip(yi + o, 0, h - 1)
                ridge = 1 - abs(o - (m - 1) / 2) / max(1, m) * 1.1
                win = height[yy, xi] <= ridge + i * 1e-5
                yy, xx = yy[win], xi[win]
                height[yy, xx] = ridge + i * 1e-5
                light[yy, xx] = bright * (0.72 + 0.28 * ridge) if np.isscalar(bright) else np.interp(u, idx, bright[ok])[win] * (0.72 + 0.28 * ridge)
                alpha[yy, xx] = np.maximum(alpha[yy, xx], fa[win])
                keep[yy, xx] = fs[win]
    # The shaft: thick and pale at the root, a hair at the tip.
    yy = np.arange(h)[:, None] / h
    half = np.maximum(w * 0.020 * (1 - yy) ** 0.8, 0.9)
    d = np.abs(np.arange(w)[None, :] - mid) / half
    shaft = np.clip(1.15 - d, 0, 1) * (yy < 0.975)
    alpha = np.maximum(alpha, np.clip(shaft * 3, 0, 1))
    keep = np.where(shaft > 0.05, 1, keep)
    height = np.clip(height, 0, 1.2) * 0.5 + np.sqrt(np.clip(1 - d ** 2, 0, 1)) * 2.6 * (shaft > 0)
    light = np.where(shaft > 0.3, 0.60 + 0.2 * np.clip(1 - d, 0, 1), light)
    return light, keep, shaft, alpha, height


def spread(rgb, a, times=24):
    """Colours run out past the edge, so small copies of the sheet do not get a dark rim."""
    rgb = rgb.copy()
    have = a > 0.02
    for _ in range(times):
        if have.all():
            break
        s, c = np.zeros_like(rgb), np.zeros(a.shape, "f4")
        for ax, d in ((0, 1), (0, -1), (1, 1), (1, -1)):
            r = np.roll(have, d, ax)
            s += np.roll(rgb, d, ax) * r[..., None]
            c += r
        new = ~have & (c > 0)
        rgb[new] = s[new] / c[new][:, None]
        have |= new
    return rgb


def main(folder, h=2048):
    os.makedirs(folder, exist_ok=True)
    w = h // 8
    big = 2                                        # drawn twice as fine, then reduced
    parts = [draw(k, w * big, h * big, 11 + i) for i, k in enumerate(KINDS)]
    maps = [np.concatenate([p[j] for p in parts], 1) for j in range(5)]
    small = [m.reshape(h, big, w * 8, big).mean((1, 3)) for m in maps]
    light, keep, shaft, alpha, height = small
    cov = np.maximum(maps[3].reshape(h, big, w * 8, big).mean((1, 3)), 1e-3)
    light = (maps[0] * maps[3]).reshape(h, big, w * 8, big).mean((1, 3)) / cov
    gy, gx = np.gradient(height)
    nx, ny = -gx * 1.6, -gy * 1.6                  # rows run root to tip, so green points at the tip once flipped
    nz = np.ones_like(nx)
    ln = np.sqrt(nx ** 2 + ny ** 2 + nz ** 2)
    rgb = spread(np.stack([light, keep, shaft], -1), alpha)
    out = np.dstack([rgb, np.clip(alpha * 1.25, 0, 1)])[::-1]
    Image.fromarray((np.clip(out, 0, 1) * 255).astype("u1"), "RGBA").save(os.path.join(folder, "T_HarpyFeather.png"))
    n = np.stack([nx / ln, ny / ln, nz / ln], -1)[::-1] * 0.5 + 0.5
    Image.fromarray((n * 255).astype("u1")).save(os.path.join(folder, "T_HarpyFeather_N.png"))


if __name__ == "__main__":
    main(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 2048)
