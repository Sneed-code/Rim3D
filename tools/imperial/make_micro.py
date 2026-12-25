#!/usr/bin/env python3
"""Close-up sheets that lie over any model's own sheets, so that nothing small is one plain colour (sneed, 12-23: "these lugs are
clearly just simple grey"). A bolt samples a few pixels of a sheet meant for metres; these repeat every 10 to 50 cm.

    python3 tools/imperial/make_micro.py <scan folder> <out folder>

One 1024 picture a kind, no colour in it: red and green the bumps (OpenGL, green up), blue how much rougher, alpha how much brighter
(.5 = no change). The same layout as the whole game's set (tools/micro_surfaces.py, branch g39irc). They only lean a model's own
values, so clean stays clean. From far away the mips average to "no change", so nothing has to be faded out. How to use one: docs/design/imperial-style.md, "Close up".
CC0 scans from ambientCG: Metal009, Metal027, Metal046A, Metal021, PaintedMetal011, Fabric061, Leather026.
"""
import glob
import os
import sys

import numpy as np
from PIL import Image

SRC, OUT = sys.argv[1], sys.argv[2]


def load(name, key, n):
    f = glob.glob(f"{SRC}/{name}/*_{key}.jpg")[0]
    return np.asarray(Image.open(f).convert("RGB").resize((n, n), Image.LANCZOS), np.float32) / 255


def blur(a, s):
    n = a.shape[0]
    fy, fx = np.fft.fftfreq(n)[:, None], np.fft.rfftfreq(n)[None]
    return np.fft.irfft2(np.fft.rfft2(a) * np.exp(-2 * (np.pi * s) ** 2 * (fx ** 2 + fy ** 2)), (n, n)).astype(np.float32)


def even(a, s):
    """The slow part taken out and spread to 1: repeats don't show, and every kind is equally strong before its own setting."""
    a = a - blur(a, s)
    return np.clip(a / a.std(), -3.5, 3.5)


def tone_of(name, n, s):
    return even(load(name, "Color", n) @ np.array([.3, .59, .11], np.float32), s)


def bumps(name, n, s, rot=False):
    a = load(name, "NormalGL", n) * 2 - 1
    x, y = even(a[..., 0], s), even(a[..., 1], s)
    return np.stack([x, y], -1)


def slope(h, k=1.0):
    d = np.stack([-(np.roll(h, -1, 1) - np.roll(h, 1, 1)), (np.roll(h, -1, 0) - np.roll(h, 1, 0))], -1)
    return d / d.std() * k


def noise(seed, n, s):
    return even(blur(np.random.default_rng(seed).standard_normal((n, n)).astype(np.float32), s), s * 12)


def save(name, nxy, tone, bump, spread, dull=.6):
    """bump: how steep the bumps are on average, spread: how far the tone swings, dull: how much rougher the dark spots are."""
    nxy = np.clip(nxy / nxy.std() * bump, -.85, .85)
    tone = np.clip(tone / tone.std() * spread, -.48, .48)
    a = np.concatenate([nxy * .5 + .5, (.5 - tone * dull)[..., None], (tone + .5)[..., None]], -1)
    Image.fromarray((a * 255 + .5).astype(np.uint8)).save(f"{OUT}/IS_Micro_{name}.png")
    print(name, a.reshape(-1, 4).mean(0).round(3), a.reshape(-1, 4).std(0).round(3))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    N = 1024
    # cast: the sand's grain, small pits, a few drag marks
    grain, lump = noise(1, N, 1.3), noise(2, N, 7)
    pits = np.minimum(noise(3, N, 2.2) + 1.7, 0)
    h = grain * .16 + lump * .9 + pits * 1.6
    save("Cast", slope(h) * .8 + bumps("Metal027", N, 40) * .6, tone_of("Metal046A", N, 60) * .5 + tone_of("Metal021", N, 30) * .4 + pits * 1.2 + grain * .25, .17, .13)
    # machined: turning and brushing lines with a few scratches across
    save("Brushed", bumps("Metal009", N, 40) + bumps("Metal027", N, 40) * .55, tone_of("Metal009", N, 60) + tone_of("Metal046A", N, 50) * .5, .10, .12)
    # paint: orange peel, dust under the coat, hair scratches
    save("Paint", slope(noise(5, N, 4) * 1.0 + noise(6, N, 1.2) * .08) + bumps("Metal027", N, 40) * .5, tone_of("PaintedMetal011", N, 12) * .3 + tone_of("Metal046A", N, 40), .065, .07)
    # cloth: real threads over and under with loose hairs, a thicker thread here and there; its two-colour weave is evened out
    t = load("Fabric061", "Color", N) @ np.array([.3, .59, .11], np.float32)
    ao = load("Fabric061", "AmbientOcclusion", N)[..., 0]
    slub = np.random.default_rng(7)
    rows, cols = (np.repeat(slub.standard_normal(128).astype(np.float32), N // 128) for _ in range(2))
    save("Weave", bumps("Fabric061", N, 60), even(ao, 60) * 1.0 + even(t - blur(t, 2.5), 30) * .55 + (rows[:, None] + cols[None]) * .16, .34, .15, .3)
    save("Leather", bumps("Leather026", N, 60), tone_of("Leather026", N, 60), .16, .10)
