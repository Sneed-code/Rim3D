"""Skin as it is a hand's width away: the net of fine furrows that parts it into tiny uneven plates, and the pores where they meet (docs/design/skin-rules.md "Up close").
One small picture that repeats every 2 cm on the face, everybody's; SkinRulesCommandlet.cpp lays it twice, at two sizes and angles, so that no repeat shows. It is what keeps
skin sharp up close: the scanned relief has a texel every 0.13 mm, this one every 0.02 mm.

    python3 tools/makehuman/skin_micro.py [out folder]      writes micro.png (game/Saved/SkinRules)
  R, G: normal (Unreal's, green down); B: height, 0.5 the middle, furrows and pores darker; A: the pores alone."""
import os
import sys

import numpy as np

SIZE = 1024
WIDE = 20.0         # mm
PORES, PLATES, FINE = 15, 34, 78        # to a side


def spots(rng, n, loose=0.42):
    a = (np.arange(n) + 0.5) / n
    x, y = np.meshgrid(a, a)
    x = x + (np.arange(n) % 2)[:, None] * 0.5 / n
    return np.mod(np.stack([x.ravel(), y.ravel()], 1) + rng.uniform(-loose, loose, (n * n, 2)) / n, 1)


def net(points, q, squash=1.0):
    """How far each place is from the border between the two nearest spots, in mm, and which spot is its own."""
    from scipy.spatial import cKDTree
    d, i = cKDTree(points, boxsize=1).query(q, k=2)
    a, b = points[i[:, 0]], points[i[:, 1]]
    gap = np.abs(np.mod(b - a + 0.5, 1) - 0.5)
    return (d[:, 1] ** 2 - d[:, 0] ** 2) / (2 * np.maximum(np.linalg.norm(gap, axis=1), 1e-6)) * WIDE, i[:, 0]


def draw(seed=4):
    from scipy.ndimage import gaussian_filter
    rng = np.random.default_rng(seed)
    a = (np.arange(SIZE) + 0.5) / SIZE
    x, y = np.meshgrid(a, a)
    q = np.stack([x.ravel(), y.ravel()], 1)
    soft = lambda s: (lambda n: n / n.std())(gaussian_filter(rng.normal(size=(SIZE, SIZE)), s, mode="wrap"))
    bent = np.mod(q + np.stack([soft(14).ravel(), soft(14).ravel()], 1) * 0.0022, 1)      # no straight borders
    pores = spots(rng, PORES)
    # Plates' middles keep clear of the pores, so that furrows run from pore to pore as they do on skin.
    plates = spots(rng, PLATES)
    from scipy.spatial import cKDTree
    d, _ = cKDTree(pores, boxsize=1).query(plates)
    plates = plates[d > 0.30 / PLATES]
    edge, own = net(plates, bent)
    edge2, _ = net(spots(rng, FINE), bent)
    deep = rng.uniform(0.55, 1.25, len(plates))[own]
    furrow = np.exp(-(edge / 0.055) ** 1.5) * deep
    fine = np.exp(-(edge2 / 0.035) ** 1.5)
    lift = 1 - np.exp(-edge / 0.12)       # each plate a low cushion
    r, i = cKDTree(pores, boxsize=1).query(bent)
    r = r * WIDE
    size, much = rng.uniform(0.10, 0.21, len(pores))[i], rng.uniform(0.35, 1.0, len(pores))[i]
    pore = np.exp(-(r / size) ** 2.6) * much
    rim = np.exp(-((r - size * 1.75) / 0.09) ** 2) * much
    shape = lambda v: v.reshape(SIZE, SIZE)
    high = shape(0.55 * lift - 0.50 * furrow - 0.16 * fine - 1.75 * pore + 0.16 * rim) + 0.16 * soft(22) + 0.05 * soft(2.0)
    high = gaussian_filter(high, 0.9, mode="wrap")
    high -= high.mean()
    gx = (np.roll(high, -1, 1) - np.roll(high, 1, 1)) / 2
    gy = (np.roll(high, -1, 0) - np.roll(high, 1, 0)) / 2
    k = 2.6
    long = np.sqrt((gx * k) ** 2 + (gy * k) ** 2 + 1)
    return np.dstack([0.5 - gx * k / long / 2, 0.5 - gy * k / long / 2, np.clip(0.5 + high * 0.28, 0, 1), shape(pore)])


if __name__ == "__main__":
    import cv2
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "game", "Saved", "SkinRules")
    os.makedirs(out, exist_ok=True)
    a = draw()
    cv2.imwrite(os.path.join(out, "micro.png"), (np.clip(a[..., [2, 1, 0, 3]], 0, 1) * 255 + 0.5).astype("u1"))
    print("micro.png", [round(float(v), 3) for v in a.reshape(-1, 4).std(0)])
