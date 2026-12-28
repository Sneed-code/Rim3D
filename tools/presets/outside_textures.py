#!/usr/bin/env python3
"""The outside materials of the hospital and the hangar (22, 23), 2048 px for 2 x 2 m like the rest of the kit.

    python3 tools/presets/outside_textures.py SCANS_DIR TEXTURES_DIR

SCANS_DIR holds CC0 photo scans at 2K: Poly Haven brick_wall_07, painted_plaster_wall, white_plaster_02, grey_plaster_02 (Diffuse, nor_gl, arm) and
ambientCG PaintedMetal012 (Color, NormalGL, Roughness). TEXTURES_DIR holds the kit's own set; the slate paint is its green steel in another colour.
Streaks and stains are not in these pictures: outside.py puts them where something causes them.
"""
import os
import sys

import numpy as np
from PIL import Image, ImageFilter

N = 2048


def load(path, mode="RGB"):
    return np.asarray(Image.open(path).convert(mode).resize((N, N), Image.LANCZOS), np.float32) / 255


def save(folder, name, kind, a):
    Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(folder, f"T_FT_N_{name}_{kind}.png"))


def grey(a):
    return a @ np.float32([0.2126, 0.7152, 0.0722])


def soft(a, r):
    """Blurred without a seam at the picture's edge."""
    im = Image.fromarray((np.clip(np.pad(a, r * 3, mode="wrap"), 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r))
    return np.asarray(im, np.float32)[r * 3:-r * 3, r * 3:-r * 3] / 255


def noise(seed, cells):
    """Slow tileable noise, 0 to 1."""
    dice = np.random.default_rng(seed)
    total = np.zeros((N, N), np.float32)
    for k, c in enumerate(cells):
        g = dice.random((c, c), dtype=np.float32)
        g = np.pad(g, 2, mode="wrap")
        im = Image.fromarray(g).resize((N * (c + 4) // c, N * (c + 4) // c), Image.BICUBIC)
        o = 2 * N // c
        total += np.asarray(im)[o:o + N, o:o + N] / 2 ** k
    lo, hi = np.percentile(total, (1, 99))
    return np.clip((total - lo) / (hi - lo), 0, 1)


def steeper(n, by):
    v = n * 2 - 1
    v[..., :2] *= by
    v /= np.linalg.norm(v, axis=2, keepdims=True)
    return v / 2 + 0.5


def main():
    src, out = sys.argv[1:3]
    ph = lambda n, k, ext="jpg": load(os.path.join(src, f"{n}_{k}.{ext}"))

    # Face brick: buff to brown, a little greyer and darker than the scan.
    c, arm = ph("brick_wall_07", "Diffuse"), ph("brick_wall_07", "arm")
    g = grey(c)[..., None]
    save(out, "FaceBrick", "BaseColor", (g + (c - g) * 0.74) * np.float32([0.80, 0.76, 0.74]) * (0.9 + 0.2 * noise(3, (3, 6))[..., None]))
    save(out, "FaceBrick", "Normal", steeper(ph("brick_wall_07", "nor_gl"), 1.3))
    save(out, "FaceBrick", "ORM", np.dstack([arm[..., 0], np.clip(arm[..., 1], 0.6, 1), arm[..., 2] * 0]))

    # Weathered render: painted plaster, an older coat and bare grey patches showing through.
    a, b, d = ph("painted_plaster_wall", "Diffuse"), ph("white_plaster_02", "Diffuse"), ph("grey_plaster_02", "Diffuse")
    even = lambda x, r: x / np.dstack([soft(x[..., k], r) for k in range(3)]).clip(0.05) * x.mean((0, 1))
    tone = lambda x, to: x * (np.float32(to) / x.mean((0, 1)))
    m1 = np.clip((noise(11, (4, 9, 21)) - 0.45) * 4, 0, 1)[..., None]
    fine = grey(d)
    m2 = np.clip((noise(12, (5, 13, 34)) + (fine - fine.mean()) * 1.2 - 0.86) * 9, 0, 1)[..., None]
    col = tone(even(a, 200), (0.80, 0.775, 0.71)) * (1 - m1) + tone(even(b, 200), (0.735, 0.70, 0.625)) * m1
    col = col * (1 - m2 * 0.75) + tone(even(d, 200), (0.60, 0.565, 0.50)) * m2 * 0.75
    save(out, "WornRender", "BaseColor", col)
    nm = steeper(ph("painted_plaster_wall", "nor_gl"), 2.2) * (1 - m1) + steeper(ph("white_plaster_02", "nor_gl"), 2.2) * m1
    nm = nm * (1 - m2) + steeper(ph("grey_plaster_02", "nor_gl"), 1.4) * m2
    edge = m2[..., 0]
    nm[..., 0] += (np.roll(edge, -2, 1) - np.roll(edge, 2, 1)) * 0.18   # the coat ends in a small step round each bare patch
    nm[..., 1] -= (np.roll(edge, -2, 0) - np.roll(edge, 2, 0)) * 0.18
    save(out, "WornRender", "Normal", steeper(nm, 1))
    save(out, "WornRender", "ORM", np.dstack([np.ones((N, N)), 0.80 + 0.14 * m1[..., 0] + 0.05 * edge, np.zeros((N, N))]))

    # Hangar sheet: chalky pale grey paint; the scan's rust holes stay out, its scratches and worn edges stay.
    p = lambda k, mode="RGB": load(os.path.join(src, f"PaintedMetal012_2K-JPG_{k}.jpg"), mode)
    c, r = p("Color"), p("Roughness", "L")
    l = grey(c)
    paint = np.clip(l, 0.78, 1)
    paint = 1 + (paint - paint.mean()) * 1.1 + (noise(22, (3, 7, 18, 40)) - 0.5) * 0.10
    chalk = np.float32([0.74, 0.755, 0.745]) * paint[..., None]
    save(out, "PaleSheet", "BaseColor", chalk)
    save(out, "PaleSheet", "Normal", steeper(p("NormalGL"), 0.7))
    save(out, "PaleSheet", "ORM", np.dstack([np.ones((N, N)), np.clip(0.52 + 0.2 * noise(23, (5, 11, 29)) + 0.15 * (r - r.mean()), 0.3, 0.95), np.zeros((N, N))]))

    # Slate paint and slate door cloth: the kit's green steel and coated cloth in one quiet blue grey.
    for new, old, to in (("SlateSteel", "GreenSteel", (0.200, 0.232, 0.262)), ("SlateCloth", "EvenCloth", (0.235, 0.285, 0.33))):
        t = lambda k: load(os.path.join(out, f"T_FT_N_{old}_{k}.png"))
        c = t("BaseColor")
        l, green = grey(c), np.clip((c[..., 1] - np.maximum(c[..., 0], c[..., 2])) * 25, 0, 1)[..., None]   # chips and rust keep their own colour
        if new == "SlateCloth":   # fourteen stand side by side: the wear goes in rows along the door and in small rubs, never in big patches that would repeat
            rows = np.repeat(noise(31, (9, 23, 61)).mean(1, keepdims=True), N, 1)
            rows = (rows - rows.min()) / np.ptp(rows)
            rub = soft(np.clip((noise(32, (64, 128, 256)) - 0.60) * 4, 0, 1), 2)
            weave = 0.5 + 0.25 * np.sin(np.arange(N) * np.pi / 2)[:, None] + 0.25 * np.sin(np.arange(N) * np.pi / 2)[None]
            l = l * (0.80 + 0.34 * rows + 0.30 * rub + 0.16 * (weave - 0.5))
            bump = rub * 1.2 + weave * 0.5
        save(out, new, "BaseColor", np.float32(to) * (l / l.mean())[..., None] ** 0.9 * green + c * 0.8 * (1 - green))
        n, orm = t("Normal"), t("ORM")
        if new == "SlateCloth":
            n[..., 0] += (np.roll(bump, 1, 1) - np.roll(bump, -1, 1)) * 0.22
            n[..., 1] -= (np.roll(bump, 1, 0) - np.roll(bump, -1, 0)) * 0.22
            orm[..., 1] = np.clip(orm[..., 1] + 0.25 * (rub - 0.3) + 0.12 * (rows - 0.5), 0.35, 1)
        save(out, new, "Normal", steeper(n, 1)), save(out, new, "ORM", orm)


main()
