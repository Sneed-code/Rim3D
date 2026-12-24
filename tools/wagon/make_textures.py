#!/usr/bin/env python3
"""Goods wagons and loads: the three surfaces the boats' and the robotics facility's sets lack (docs/design/convoys.md "Models").

    python3 tools/wagon/make_textures.py <source folder> <out folder> [fetch]

Sackcloth, waxed canvas and harness leather from Poly Haven scans (CC0); muddy wood and iron for the wheels.
"""
import importlib.util
import os
import sys

import cv2
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
SRC, OUT, NAMES = sys.argv[1], sys.argv[2], sys.argv[3:]


def module(name, *path):
    s = importlib.util.spec_from_file_location(name, os.path.join(HERE, "..", *path))
    m = importlib.util.module_from_spec(s)
    s.loader.exec_module(m)
    return m


if "fetch" in NAMES:
    f = module("rf_fetch", "robotics", "fetch_scans.py")
    for n in ("hessian_230", "hessian_380", "brown_leather"):
        f.poly(SRC, n)
sys.argv = [sys.argv[0], SRC, OUT]
K = module("rf_tex", "robotics", "make_textures.py")
fit, ph, tone, rgb, mix, norm, smooth, clouds, save = (getattr(K, n) for n in "fit ph tone rgb mix norm smooth clouds save".split())


def blank(h, w, *c):
    return np.broadcast_to(rgb(*c), (h, w, 3)).copy()


def sackcloth():
    """Jute sacks: coarse threads, flour dust in the hollows, a darker damp patch here and there."""
    w = h = 2048
    W = H = 1.0
    a = fit(ph("hessian_230", "diff"), w, h, .23, W, H)
    d = norm(fit(ph("hessian_230", "disp"), w, h, .23, W, H))
    c = clouds(w, h, 611, (3, 6, 12, 24, 48))
    m = clouds(w, h, 612, (32, 64, 128, 256))
    col = tone(a, rgb(142, 116, 78), 1.15) * (.80 + .36 * c)[..., None]
    col = mix(col, blank(h, w, 190, 176, 148), smooth(c * .6 + m * .5, .62, .86) * (1 - d) * .55)
    col = mix(col, col * rgb(150, 132, 108), smooth(clouds(w, h, 613, (2, 4, 8, 32)), .58, .76) * .75)
    save("WG_Sack", col, .84 + .12 * c, 0.0, .0014 * d, W, H)


def canvas():
    """Waxed canvas: close weave, soft rucks rubbed pale, faint water marks."""
    w = h = 2048
    W = H = 1.5
    a = fit(ph("hessian_380", "diff"), w, h, .19, W, H)
    d = norm(fit(ph("hessian_380", "disp"), w, h, .19, W, H))
    c = clouds(w, h, 621, (3, 6, 12, 24))
    k = clouds(w, h, 622, (4, 8, 16, 32), 2.0)
    col = tone(a, rgb(124, 116, 88), .55) * (.82 + .32 * c)[..., None]
    broken = smooth(clouds(w, h, 624, (5, 10, 20)), .42, .62)
    crease = np.exp(-((k - .5) / .045) ** 2) * broken                 # soft rucks that die out, not lines
    rubbed = smooth(d, .45, .8) * smooth(crease, .5, 1.0)             # the wax is gone from the threads on top of them
    col = mix(col, blank(h, w, 168, 160, 134), rubbed * .5)
    t = clouds(w, h, 623, (5, 10, 20, 40, 80))
    ringed = smooth(t, .60, .625) * (1 - smooth(t, .625, .70))
    col = mix(col, col * rgb(196, 180, 152), ringed * .55)
    col = col * (.86 + .28 * d)[..., None]
    save("WG_Canvas", col, .60 + .22 * c + .08 * rubbed, 0.0, .0009 * d + .0030 * crease, W, H)


def leather():
    """Harness leather: greased dark, cracked along the bends, worn tan where it rubs."""
    w = h = 1024
    W = H = .5
    a = fit(ph("brown_leather", "diff"), w, h, .5, W, H)
    d = norm(fit(ph("brown_leather", "disp"), w, h, .5, W, H))
    c = clouds(w, h, 631, (4, 8, 16, 32, 64))
    col = tone(a, rgb(74, 47, 30), 1.1) * (.75 + .5 * c)[..., None]
    col = mix(col, blank(h, w, 136, 98, 62), smooth(c * .7 + d * .4, .66, .86) * .6)
    save("WG_Leather", col, .46 + .25 * c, 0.0, .0010 * d, W, H)


def muddied(name, base, seed, much):
    """What turns in the mud: the shared surface with dry splashes over it, thick in patches, a film between them."""
    im = lambda k: cv2.imread(f"{OUT}/T_{base}_{k}.png")[..., ::-1].astype(np.float32) / 255
    col, orm, nor = im("BaseColor"), im("ORM"), im("Normal")
    h, w = col.shape[:2]
    a, f = clouds(w, h, seed, (3, 6, 12, 24, 48, 96)), clouds(w, h, seed + 1, (64, 128, 256))
    thick = smooth(a * .8 + f * .3, .66 - .2 * much, .74 - .2 * much)
    film = smooth(a, .25, .75) * .55 * much
    mud = blank(h, w, 98, 76, 54) * (.62 + .7 * f)[..., None]
    col = mix(mix(col, mud, film), mud, thick)
    rough = mix(mix(orm[..., 1], .9, film), .96, thick)
    met = orm[..., 2] * (1 - np.clip(film + thick, 0, 1))
    k = thick * (.5 + .5 * f)
    gy, gx = np.gradient(cv2.GaussianBlur(k, (0, 0), 1.2))
    n = nor * 2 - 1
    n[..., 0] -= gx * 9
    n[..., 1] += gy * 9
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    put = lambda k, a: cv2.imwrite(f"{OUT}/T_{name}_{k}.png", (np.clip(a, 0, 1)[..., ::-1] * 255 + .5).astype(np.uint8))
    put("BaseColor", col)
    put("ORM", np.dstack([orm[..., 0], rough, met]))
    put("Normal", n * .5 + .5)


if __name__ == "__main__":
    sackcloth()
    canvas()
    leather()
    muddied("WG_Wheel", "BO_Hewn", 641, .55)     # the boats' and the facility's sheets have to lie in <out folder>
    muddied("WG_Tyre", "RF_Dark", 651, .75)
