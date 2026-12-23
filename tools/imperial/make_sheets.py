#!/usr/bin/env python3
"""Imperial ship: composes the tiling texture sheets (2K, 6 m a repeat) from CC0 photo scans (ambientCG).

    python3 tools/imperial/make_sheets.py <scan folder> <out folder> [sheet ...]
    SHEET_SIZE=4096 python3 tools/imperial/make_sheets.py <scan folder> <out folder> CS_White CS_Grey CS_Dark     (small craft: 4K, 4 m a repeat)

Each sheet is colour, normal (OpenGL) and ORM (occlusion, roughness, metal). Seams between plates are real shapes in the
kit, so no sheet draws its own; tone from plate to plate comes from the kit's vertex colours.
"""
import glob
import os
import sys

import numpy as np
from PIL import Image

SRC, OUT = sys.argv[1], sys.argv[2]
ONLY = sys.argv[3:]                                                      # names of sheets to remake, all without
N = int(os.environ.get("SHEET_N", 2048))                               # 4096 for sheets seen from close
Q = N / 2048                                                            # every width below is in pixels of a 2K sheet


def load(name, key, rep=1, roll=(0, 0), rot=0):
    f = glob.glob(f"{SRC}/{name}/*_{key}.jpg")
    if not f:
        return None
    im = Image.open(f[0]).convert("RGB").resize((N // rep, N // rep), Image.LANCZOS)
    a = np.asarray(im, np.float32) / 255
    a = np.tile(np.rot90(a, rot), (rep, rep, 1))
    return np.roll(a, roll, (0, 1))


def lum(a):
    return a @ np.array([.3, .59, .11], np.float32)


def blur(a, s):
    """Tiling Gaussian blur."""
    s *= Q
    f = np.fft.rfft2(a)
    fy, fx = np.fft.fftfreq(N)[:, None], np.fft.rfftfreq(N)[None]
    return np.fft.irfft2(f * np.exp(-2 * (np.pi * s) ** 2 * (fx ** 2 + fy ** 2)), (N, N)).astype(np.float32)


def flat(a, s=120):
    """Detail only: the slow tone of a scan taken out, spread about 1."""
    return a / np.maximum(blur(a, s), .02)


def cloud(seed, s, stretch=1):
    s *= Q
    r = np.random.default_rng(seed).standard_normal((N, N)).astype(np.float32)
    f = np.fft.rfft2(r)
    fy, fx = np.fft.fftfreq(N)[:, None], np.fft.rfftfreq(N)[None]
    k = np.exp(-2 * (np.pi * s) ** 2 * ((fx * 1) ** 2 + (fy * stretch) ** 2))
    a = np.fft.irfft2(f * k, (N, N))
    a = (a - a.mean()) / a.std()
    return a.astype(np.float32)


def patchy(seed, s):
    """Cloud with ragged edges: five sizes at once."""
    a = sum(cloud(seed + 50 * k, s / 2.6 ** k) * .62 ** k for k in range(5))
    return a / a.std()


def step(a, lo, hi):
    t = np.clip((a - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def nrm(name, rep=1, roll=(0, 0)):
    n = load(name, "NormalGL", rep, roll)
    return (n * 2 - 1)[..., :2]


def from_height(h, k):
    k *= Q
    return np.stack([-(np.roll(h, -1, 1) - np.roll(h, 1, 1)) * k, (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * k], -1)


def save(name, col, nxy, rough, metal, ao=None):
    if ONLY and name not in ONLY:
        return
    os.makedirs(OUT, exist_ok=True)
    Image.fromarray((np.clip(col, 0, 1) * 255).astype(np.uint8)).save(f"{OUT}/{name}_col.jpg", quality=92)
    z = np.sqrt(np.clip(1 - (nxy ** 2).sum(-1), .05, 1))
    n = np.concatenate([nxy, z[..., None]], -1) * .5 + .5
    Image.fromarray((np.clip(n, 0, 1) * 255).astype(np.uint8)).save(f"{OUT}/{name}_nor.jpg", quality=92)
    ao = np.ones((N, N), np.float32) if ao is None else ao
    m = np.broadcast_to(np.asarray(metal, np.float32), (N, N))
    o = np.stack([ao, np.clip(rough, .04, 1), m], -1)
    Image.fromarray((np.clip(o, 0, 1) * 255).astype(np.uint8)).save(f"{OUT}/{name}_orm.jpg", quality=92)
    print(name, col.reshape(-1, 3).mean(0).round(3), float(rough.mean().round(2)))


def mix(a, b, m):
    return a * (1 - m[..., None]) + b * m[..., None]


# ---- the marks every painted sheet shares
pm = load("PaintedMetal011", "Color", 2)
rustm = load("PaintedMetal011", "Metalness", 2)
sat = pm.max(-1) - pm.min(-1)
bare = step(blur(sat, 1), .25, .38)                                     # where that scan's paint is gone
chips = bare * step(patchy(3, 90), 1.15, 1.6)                            # ... only in a few places
s1 = lum(load("Scratches003", "Opacity" if glob.glob(f"{SRC}/Scratches003/*_Opacity.jpg") else "Color", 1))
s2 = lum(load("Scratches005", "Opacity" if glob.glob(f"{SRC}/Scratches005/*_Opacity.jpg") else "Color", 1, (300, 900)))
scr = np.clip(step(s1, .35, .8) + step(s2, .35, .8), 0, 1)
leak = [lum(load(n, "Opacity" if glob.glob(f"{SRC}/{n}/*_Opacity.jpg") else "Color", 1)) for n in ("Leaking003", "Leaking008")]
drip = np.clip(leak[0] + np.roll(leak[1], 700, 1), 0, 1)
drip = drip * step(cloud(8, 200), -.3, .8)
streak = step(cloud(11, 2.2, 45) * .7 + cloud(14, 6, 30) * .6, .7, 3.0) * step(cloud(12, 160), -.6, .9)  # thin rain and vent lines, long down the plate
soot = step(patchy(5, 110), .1, 2.2)
rust = load("Metal022", "Color")
steel = load("Metal021", "Color")
fine = flat(lum(load("Metal046A", "Color")))
fine2 = flat(lum(load("PaintedMetal011", "Color", 1, (500, 200))) * (1 - .0), 40)
grain = flat(lum(load("MetalPlates013", "Color")), 60)
hc = -chips * 1.0 - scr * .25


def paint(name, rgb, wear=1.0, rough=.5, dirt=(.20, .165, .13), runs=1.0):
    """runs: how much of the rain and leak marks is drawn into the sheet (small craft get theirs from the plates' own wear)."""
    if ONLY and name not in ONLY:
        return
    c = np.ones((N, N, 3), np.float32) * np.array(rgb, np.float32)
    c = c * (1 + (fine - 1) * .9)[..., None] * (1 + (np.clip(fine2, .6, 1.3) - 1) * .16)[..., None]
    c = c * (1 + cloud(21, 26) * .022 + cloud(22, 140) * .03)[..., None]
    c = mix(c, c * .5 + np.array(dirt, np.float32) * .5, soot * .42 * wear)
    c = mix(c, np.ones_like(c) * np.array(dirt, np.float32) * .85, np.clip(streak * .55 + drip * .5, 0, .75) * wear * runs)
    c = mix(c, steel * .9, np.clip(scr * .75, 0, 1) * wear)
    halo = np.clip(blur(chips, 7) * 1.6, 0, 1)
    c = mix(c, np.array([.33, .17, .085], np.float32) * np.ones_like(c), halo * .5 * wear)
    c = mix(c, rust * .55 + steel * .25, chips * wear)
    r = rough + (fine - 1) * .4 + soot * .12 + drip * .15 + chips * .25 - scr * .1
    n = from_height(hc * .5 * wear + fine * .10 + grain * .02, 1.0) + nrm("Metal046A") * .5
    save(name, c, n, r, np.clip(scr * .6 + chips * .3, 0, 1) * wear)


def metal(name, base, tint, k, rough, seed, dark=.5, rep=1, m=1.0):
    if ONLY and name not in ONLY:
        return
    a = load(base, "Color", rep)
    d = flat(lum(a), 200)
    c = np.array(tint, np.float32) * np.ones((N, N, 3), np.float32) * (1 + (d - 1) * k)[..., None]
    g = step(patchy(seed, 130), .1, 2.4)
    c = mix(c, c * np.array([.42, .36, .3], np.float32), np.clip(g * dark + streak * .5 + drip * .35, 0, .85))
    c = mix(c, c * 1.35, scr * .6)
    r = rough + (d - 1) * .35 + g * .22 + drip * .12 - scr * .08
    n = nrm(base, rep) * .8 + from_height(fine * .10 - scr * .15, 1.0)
    save(name, c, n, r, m * (1 - np.clip(g * .35 + drip * .4, 0, .6)))


if __name__ == "__main__":
    if ONLY and all(n.startswith("CS_") for n in ONLY):
        paint("CS_White", (.80, .78, .735), .72, .46, runs=.12)
        paint("CS_Grey", (.40, .405, .41), .75, .45, runs=.15)
        paint("CS_Dark", (.265, .265, .268), .85, .46, (.14, .115, .09), .2)
        sys.exit()
    paint("IS_White", (.80, .78, .735), .8, .50)
    paint("IS_Grey", (.40, .405, .41), .8, .47)
    paint("IS_Dark", (.285, .285, .285), .9, .47, (.14, .115, .09))
    metal("IS_Gold", "Metal048C", (.84, .72, .47), 1.9, .34, 31, .75, 1, .78)
    metal("IS_Bronze", "Metal007", (.54, .43, .27), 1.0, .42, 33, .45, 1, .6)
    metal("IS_Steel", "Metal021", (.43, .42, .405), .8, .40, 35, .5, 1, .55)
    metal("IS_Deck", "DiamondPlate008C", (.40, .395, .385), 1.2, .55, 37, .4, 4, .3)
    # floors of the hangars and passages: worn grey deck, rubbed along the middle by feet and wheels
    paint("IS_Floor", (.33, .345, .35), .7, .42, (.09, .08, .07))
    s = load("SolarPanel004", "Color", 4)
    g = step(cloud(41, 160), -.2, 1.8)
    save("IS_Solar", mix(s * np.array([.5, .42, .42]) + .015, np.ones_like(s) * .2, g * .16), nrm("SolarPanel004", 4) * .6, .46 + g * .12 + scr * .1, .0)
    # crimson banner cloth, kept clean: deep dye that took a little unevenly, a brushed nap; its threads are in IS_Micro_Weave
    nap = cloud(54, 3, 14) * .5 + cloud(55, 9, 8) * .5
    c = np.array((.38, .026, .033), np.float32) * np.ones((N, N, 3), np.float32) * (1 + cloud(51, 90) * .025 + cloud(56, 24) * .018 + nap * .03)[..., None]
    c = mix(c, np.array((.30, .014, .032), np.float32) * np.ones_like(c), step(patchy(52, 150), .3, 2.4) * .12)
    save("IS_Cloth", c, from_height(cloud(57, 22) * .5, 1.0), .80 + nap * .03, .0)
    # braid of gold thread, sewn on the banners
    c = np.array((.54, .42, .21), np.float32) * np.ones((N, N, 3), np.float32) * (1 + cloud(51, 90) * .07 + nap * .05)[..., None]
    save("IS_ClothGold", c, from_height(cloud(57, 22) * .9, 1.0), .46 + nap * .03, .55)
    # seat leather, black-brown and crimson: rubbed paler where people sit, darker in the grain
    for name, rgb, worn, seed in (("IS_Leather", (.105, .085, .075), (.23, .18, .15), 61), ("IS_LeatherRed", (.27, .040, .038), (.42, .13, .10), 63)):
        w = flat(lum(load("Leather026", "Color")), 80)
        c = np.array(rgb, np.float32) * np.ones((N, N, 3), np.float32) * (1 + (w - 1) * .9)[..., None] * (1 + cloud(seed, 90) * .08)[..., None]
        g = step(patchy(seed + 1, 150), .1, 2.0)
        c = mix(c, np.array(worn, np.float32) * np.ones_like(c), np.clip(g * .4 + scr * .35, 0, .7))
        save(name, c, nrm("Leather026") * 1.3, .52 - g * .12 + (w - 1) * .3 + scr * .1, .0)
