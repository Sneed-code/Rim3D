"""The strap's sheet: python3 webbing.py <out dir>. T_ShieldBeltWeb_BaseColor, _Normal (OpenGL) and _ORM.png, 2048 x 1024.

One repeat is 10 cm along the strap (u) and the strap's whole height (v), so the hems and their stitches always lie on its edges.
Woven yarn by yarn: two layers of warp crossing in chevrons, folded hems, two rows of stitches along each, bar tacks every 5 cm.
"""
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage as nd

W, H, LONG, HIGH = 2048, 1024, 0.100, 0.046

if __name__ == "__main__":
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    rg = np.random.default_rng(5)
    u, v = np.meshgrid((np.arange(W) + 0.5) / W, (np.arange(H) + 0.5) / H)
    x, y = u * LONG, (v - 0.5) * HIGH  # metres

    def noise(sx, sy):
        g = nd.gaussian_filter(rg.standard_normal((H, W)), (sy, sx), mode=("nearest", "wrap"))
        return (g - g.mean()) / g.std()

    # yarns: warp runs along the strap; each floats over two wefts and dives under two, one step further on each row
    rows, wefts = 40, 80
    r = (y / HIGH + 0.5) * rows
    ri, rf = np.floor(r).astype(int), r - np.floor(r) - 0.5
    zig = np.where((ri // 5) % 2 == 0, ri % 5, 4 - ri % 5)  # chevrons, five yarns a leg
    ph = (u * wefts + zig) / 4 * 2 * np.pi
    over = 0.5 + 0.5 * np.sin(ph)
    round_ = np.sqrt(np.clip(1 - (2 * rf) ** 2 * 0.92, 0, 1))
    warp = round_ * (0.45 + 0.55 * over)
    wf = np.abs((u * wefts) % 1 - 0.5)
    weft = np.sqrt(np.clip(1 - (2 * wf) ** 2 * 0.9, 0, 1)) * 0.55
    h = np.maximum(warp, weft)
    fibre = 0.5 + 0.5 * np.sin((x * 9000 + rf * 9) * 2 * np.pi * 0.25 + noise(3, 1) * 0.6)
    h = h + 0.10 * fibre + 0.06 * noise(2, 1)
    # hems: a doubled band along each edge, its fold as a soft step
    ay = np.abs(y) / HIGH
    hem = 1 / (1 + np.exp(-(ay - 0.335) * 420))
    height = h * 0.00016 + hem * 0.0005
    col = np.array([0.036, 0.037, 0.036]) * (0.55 + 0.75 * h)[..., None]
    col = col * (1 + 0.16 * hem[..., None])
    # yarns differ a little, one by one
    col *= (1 + 0.10 * rg.standard_normal(rows + 1)[np.clip(ri, 0, rows)])[..., None]

    def thread(at, slant=0.0, pitch=0.0030, wide=0.00042, tint=(0.115, 0.108, 0.092)):
        """A row of stitches at height `at` (share of the strap's height)."""
        global height, col
        d = y - at * HIGH
        n = round(LONG / pitch)
        t = (u * n) % 1 - 0.5
        k = np.clip(1 - np.abs(t) / 0.40, 0, 1) ** 0.35
        s = np.clip(1 - ((d - slant * t * 0.0008) / wide) ** 2, 0, 1) ** 0.5 * k
        hole = np.exp(-((np.abs(np.abs(t) - 0.5) * LONG / n / 0.00030) ** 2 + (d / 0.00034) ** 2))
        pucker = np.exp(-(d / 0.0011) ** 2) * (0.6 + 0.4 * np.cos(2 * np.pi * t))
        height += -0.00022 * pucker + 0.00030 * s - 0.0003 * hole
        col = col * (1 - 0.35 * pucker[..., None]) * (1 - 0.7 * hole[..., None])
        twist = 0.72 + 0.28 * np.sin((t * 5 + d / wide) * 2 * np.pi)
        a = np.clip(s * 1.6, 0, 1)[..., None]
        col = col * (1 - a) + np.array(tint) * twist[..., None] * a

    for at in (-0.445, -0.365, 0.365, 0.445):
        thread(at, 0.4 if at > 0 else -0.4)
    # bar tacks: dense zigzag across the middle
    for c in (0.25, 0.75):
        d = (u - c) * LONG
        inb = (np.abs(d) < 0.0013) & (np.abs(y) < HIGH * 0.30)
        z = 0.5 + 0.5 * np.sin(y / 0.00055 * 2 * np.pi + d * 900)
        e = np.clip((HIGH * 0.30 - np.abs(y)) / 0.0008, 0, 1) * np.clip((0.0013 - np.abs(d)) / 0.0003, 0, 1)
        a = (inb * e)[..., None]
        height += a[..., 0] * (0.00018 + 0.00022 * z)
        col = col * (1 - a) + np.array([0.105, 0.098, 0.084]) * (0.55 + 0.45 * z)[..., None] * a
        col *= 1 - 0.35 * np.exp(-((np.abs(d) - 0.0016) / 0.0005) ** 2)[..., None] * (np.abs(y) < HIGH * 0.31)[..., None]
    # use: the hems rubbed pale, dust in the weave, a few old marks, slow tone drift
    rub = np.clip((ay - 0.46) / 0.04, 0, 1) * np.clip(0.55 + 0.35 * noise(60, 8), 0, 1)
    col = col * (1 - 0.55 * rub[..., None]) + np.array([0.15, 0.145, 0.135]) * 0.55 * rub[..., None]
    dust = np.clip(0.10 + 0.10 * noise(90, 60) + 0.35 * np.clip(0.5 - h, 0, 1), 0, 0.5)[..., None]
    col = col * (1 - dust) + np.array([0.13, 0.112, 0.088]) * dust
    col *= (1 + 0.10 * noise(140, 90))[..., None]
    px = LONG / W
    gx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) / (2 * px)
    gy = np.gradient(height, HIGH / H, axis=0)
    n = np.stack([-gx, -gy, np.ones_like(gx)], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True)
    ao = np.clip(0.45 + 0.6 * h - 0.0, 0.3, 1)
    rough = np.clip(0.86 - 0.10 * rub + 0.05 * noise(8, 8), 0.6, 1)

    def save(a, tag):  # v up: the picture's first row is the top edge
        Image.fromarray((np.clip(a[::-1], 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, f"T_ShieldBeltWeb_{tag}.png"), compress_level=6)
    c = np.clip(col, 0, 1)
    save(np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055), "BaseColor")
    save(n * 0.5 + 0.5, "Normal")
    save(np.stack([ao, rough, np.zeros_like(ao)], -1), "ORM")
