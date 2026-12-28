#!/usr/bin/env python3
"""Oil works: the shared texture sets of their own (docs/design/oil.md), on top of the robotics facility's.

    python3 tools/oil/make_textures.py <source folder> <out folder> [Name ...]

The source folder is the one tools/robotics/fetch_scans.py fills (CC0). `all` as a name also makes the robotics sets the
oil works use, when <out folder> has none yet.
"""
import importlib.util
import os
import sys

import cv2
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
SRC, OUT, NAMES = sys.argv[1], sys.argv[2], sys.argv[3:]
sys.argv = [sys.argv[0], SRC, OUT]
spec = importlib.util.spec_from_file_location("rf_tex", os.path.join(HERE, "..", "robotics", "make_textures.py"))
K = importlib.util.module_from_spec(spec)
spec.loader.exec_module(K)
fit, ph, ac, tone, rgb, mix, norm, smooth, clouds, blur, save = (getattr(K, n) for n in "fit ph ac tone rgb mix norm smooth clouds blur save".split())

BORROWED = """RF_Concrete RF_Galv RF_Steel RF_Dark RF_Rubber RF_Copper RF_Graphite RF_GraphiteEdge RF_Olive RF_OliveEdge
RF_Fabric RF_Teak RF_Plastic RF_Sage RF_SageEdge""".split()


def pipe():
    """The pipe kit's steel: dark mill scale, blue-brown where it was rolled hot, thin light rust where the scale has come off."""
    w = h = 2048
    W = H = 2.0
    a = tone(fit(ac("Metal029", "Color"), w, h, 1.0, W, H), rgb(92, 90, 88), 1.3)
    b = tone(fit(ph("rusty_metal_sheet", "diff"), w, h, 2.0, W, H), rgb(104, 82, 68), 1.2)
    c = clouds(w, h, 301, (4, 8, 16, 32, 64))
    col = mix(a, a * rgb(255, 232, 214), smooth(c, .35, .8))
    pit = norm(fit(ac("SurfaceImperfections013", "Opacity"), w, h, 1.0, W, H))
    gone = smooth(clouds(w, h, 302, (8, 16, 32, 64, 128)) + 0.30 * pit, 0.72, 0.98)
    col = mix(col, b, gone * 0.75)
    fine = norm(fit(ac("Metal009", "Roughness"), w, h, 0.5, W, H))
    col = np.clip(col * (0.90 + 0.20 * fine)[..., None], 0, 1)
    rough = 0.40 + 0.14 * fine + 0.10 * c + 0.26 * gone
    height = 0.0002 * fit(ph("rust_coarse_01", "disp"), w, h, 1.0, W, H) * gone + 0.00012 * fine + 0.0003 * c
    save("OI_Pipe", col, rough, 0.85 - 0.6 * gone, height, W, H, ao=np.ones_like(rough))


def burnt():
    """Steel that lives in a flame: grey-white scale, blue and straw rings, soot."""
    w = h = 1024
    W = H = 1.0
    a = tone(fit(ph("rust_coarse_01", "diff"), w, h, 1.0, W, H), rgb(96, 84, 78), 1.2)
    c = clouds(w, h, 311, (4, 8, 16, 32, 64))
    col = mix(a, a * rgb(190, 205, 235), smooth(c, .5, .75))
    col = mix(col, np.broadcast_to(rgb(168, 160, 150), col.shape), smooth(clouds(w, h, 312, (16, 32, 64, 128)), .66, .86) * 0.7)
    col = mix(col, np.broadcast_to(rgb(24, 22, 21), col.shape), smooth(clouds(w, h, 313), .45, .8) * 0.8)
    save("OI_Burnt", col, 0.62 + 0.25 * c, 0.5, 0.0005 * fit(ph("rust_coarse_01", "disp"), w, h, 1.0, W, H), W, H, ao=np.ones((h, w), np.float32))


def tar():
    """Fresh tar: near black, wet, in slow folds, with a dull skin that has wrinkled in patches and dust that stuck to it."""
    w = h = 2048
    W = H = 2.0
    slow = clouds(w, h, 321, (3, 6, 12))
    warp = clouds(w, h, 322, (4, 8, 16))
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    ph_ = 2 * np.pi * (7 * x / w + 5 * y / h) + 9.0 * warp + 6.0 * slow
    fold = (0.5 + 0.5 * np.sin(ph_)) ** 3
    skin = smooth(clouds(w, h, 323, (4, 8, 16, 32)), .48, .66)
    fine = (0.5 + 0.5 * np.sin(6 * ph_ + 14 * clouds(w, h, 324, (16, 32, 64)))) ** 2
    height = 0.012 * slow + 0.0035 * fold * (0.3 + 0.7 * skin) + 0.0008 * fine * skin
    col = np.empty((h, w, 3), np.float32)
    col[:] = rgb(20, 16, 13)
    col = mix(col, np.broadcast_to(rgb(38, 30, 25), col.shape), skin * (0.5 + 0.5 * fine))
    dust = smooth(clouds(w, h, 325, (32, 64, 128, 256)) + 0.35 * skin, .80, 1.05) * skin
    col = mix(col, np.broadcast_to(rgb(92, 76, 58), col.shape), dust * 0.55)
    rough = 0.05 + 0.34 * skin + 0.12 * fine * skin + 0.35 * dust
    save("OI_Tar", col, rough, 0.0, height, W, H, ao=np.ones((h, w), np.float32))


def crust():
    """The rim: old tar gone hard and cracked like asphalt, with sand and leaves pressed into it."""
    w = h = 2048
    W = H = 2.0
    m = fit(ph("brown_mud_leaves_01", "diff"), w, h, 2.0, W, H)
    d = norm(fit(ph("brown_mud_leaves_01", "disp"), w, h, 2.0, W, H))
    t = tone(m, rgb(46, 38, 32), 0.9)
    c = clouds(w, h, 331, (4, 8, 16, 32, 64))
    col = mix(t, m * rgb(170, 150, 130), smooth(c, .55, .85) * 0.6)
    r = np.random.default_rng(5)
    n = 90
    P = np.stack([r.integers(0, w // 2, n), r.integers(0, h // 2, n)], 1)
    lab = np.zeros((h // 2, w // 2), np.float32)
    best = np.full((h // 2, w // 2), 1e9, np.float32)
    second = best.copy()
    yy, xx = np.mgrid[0:h // 2, 0:w // 2].astype(np.float32)
    wob = 26 * (clouds(w // 2, h // 2, 332, (16, 32, 64)) - .5)
    for q in P:
        dx = np.abs(xx + wob - q[0])
        dy = np.abs(yy + wob - q[1])
        dd = np.hypot(np.minimum(dx, w // 2 - dx), np.minimum(dy, h // 2 - dy))
        second = np.minimum(np.maximum(dd, best), second)
        best = np.minimum(best, dd)
    del lab
    crack = 1 - smooth(cv2.resize(second - best, (w, h), interpolation=cv2.INTER_LINEAR), 1.0, 9.0)
    crack *= smooth(clouds(w, h, 333, (4, 8, 16)), .30, .55)
    col = mix(col, np.broadcast_to(rgb(10, 8, 7), col.shape), crack * 0.9)
    height = 0.010 * d + 0.006 * c - 0.010 * crack
    rough = 0.80 - 0.42 * smooth(clouds(w, h, 334, (8, 16, 32)), .62, .8) + 0.05 * d
    save("OI_Crust", col, rough, 0.0, height, W, H)


JOBS = {
    "OI_Pipe": pipe, "OI_Burnt": burnt, "OI_Tar": tar, "OI_Crust": crust,
    # Tank plate: a tired warm grey. Machine frames: red-brown oxide primer, the cheapest paint there is.
    "OI_Tank": lambda: K.painted("OI_Tank", (150, 144, 130), 0.42, seed=11, gloss=0.46),
    "OI_TankEdge": lambda: K.painted("OI_TankEdge", (150, 144, 130), 1.0, edge=True, seed=11, gloss=0.46),
    "OI_Oxide": lambda: K.painted("OI_Oxide", (92, 60, 48), 0.40, seed=12, gloss=0.58),
    "OI_OxideEdge": lambda: K.painted("OI_OxideEdge", (92, 60, 48), 1.0, edge=True, seed=12, gloss=0.58),
}

if __name__ == "__main__":
    for n in NAMES or list(JOBS):
        if n == "all":
            for m in [m for m in BORROWED if not os.path.exists(f"{OUT}/T_{m}_Normal.png")]:
                K.JOBS[m]()
            for f in JOBS.values():
                f()
        else:
            (JOBS.get(n) or K.JOBS[n])()
