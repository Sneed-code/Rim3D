#!/usr/bin/env python3
"""Boats and fishing gear: the surface sets of their own (docs/design/boats.md "Models").

    python3 tools/boats/make_textures.py <source folder> <out folder> [Name ... | all]

Built on the robotics facility's texture library; the source folder is the one tools/robotics/fetch_scans.py fills, plus the
scans in EXTRA below (`fetch` as a name downloads them). All CC0: Poly Haven and ambientCG. `all` also makes the shared sets
the boats borrow, when <out folder> has none yet.
Hull sheets run with the height: 4 m of hull side, the bottom row 1.6 m under the water, so paint, weed and rust know where
the water stands.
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

EXTRA = {"ph": "bamboo_veneer fine_grained_wood rough_wood wood_peeling_paint_weathered hessian_230".split(),
         "acg": "Rope001 Rope002 Metal017 Cork002".split()}
BORROWED = """RF_Galv RF_Steel RF_Dark RF_Rubber RF_Copper RF_Graphite RF_GraphiteEdge RF_Olive RF_OliveEdge RF_Fabric RF_Teak
RF_Cream RF_CreamEdge RF_Concrete""".split()
HULL_W, HULL_H, KEEL = 4.0, 4.0, 1.6


def fetch():
    s = importlib.util.spec_from_file_location("rf_fetch", os.path.join(HERE, "..", "robotics", "fetch_scans.py"))
    f = importlib.util.module_from_spec(s)
    s.loader.exec_module(f)
    for n in EXTRA["ph"]:
        f.poly(SRC, n)
    for n in EXTRA["acg"]:
        f.ambient(SRC, n)


def along(kind, w, h, mpp, W, H, off=(0.0, 0.0)):
    """Raw timber with its grain along u and no joints of its own: `diff`, or its cracks and grain as a height 0..1."""
    if kind == "diff":
        return fit(ph("rough_wood", "diff"), w, h, mpp, W, H, off, rot=True)
    return norm(fit(ph("rough_wood", "disp"), w, h, mpp, W, H, off, rot=True))


def fine(w, h, W, H, off=(0.0, 0.0)):
    """The fine pores of planed wood, 0..1, along u."""
    return norm(fit(ph("fine_grained_wood", "diff"), w, h, 1.0, W, H, off, rot=True).mean(2))


def blank(h, w, *c):
    return np.broadcast_to(rgb(*c), (h, w, 3)).copy()


def lines(w, h):
    """Height over the water in metres for every row."""
    return ((np.arange(h, dtype=np.float32)[::-1] + .5) * HULL_H / h - KEEL)[:, None] + np.zeros((1, w), np.float32)


def fouling(col, rough, height, z, seed, amount=1.0):
    """What the water leaves: green weed at the waterline, brown slime under it, barnacle specks, a white salt line over it."""
    h, w = rough.shape
    c = clouds(w, h, seed, (8, 16, 32, 64, 128))
    fine = clouds(w, h, seed + 1, (64, 128, 256, 512))
    long = clouds(w, h, seed + 2, (6, 12, 24), 4.0)
    edge = .05 * (long - .5) + .05 * (c - .5)
    weed = smooth(z + edge, -.30, -.03) * (1 - smooth(z + edge, .01, .07)) * smooth(c * .6 + fine * .5, .35, .62) * amount
    slime = (1 - smooth(z + edge, -.12, .02)) * (.35 + .5 * c) * amount
    col = mix(col, blank(h, w, 74, 70, 48), slime * .7)
    col = mix(col, blank(h, w, 58, 74, 34) * (.65 + .7 * fine)[..., None], weed * .9)
    barn = smooth(clouds(w, h, seed + 3, (128, 256, 512)), .66, .74) * (1 - smooth(z, -.10, -.02)) * smooth(c, .4, .7) * amount
    col = mix(col, blank(h, w, 176, 170, 154), barn * .8)
    salt = smooth(z + edge, .03, .07) * (1 - smooth(z + edge, .09, .30)) * smooth(fine * .6 + c * .5, .45, .75)
    col = mix(col, blank(h, w, 188, 188, 180), salt * .30)
    rough = mix(rough, .92, np.clip(weed + barn, 0, 1))
    rough = mix(rough, .30, slime * (1 - weed) * .6)
    return col, rough, height + .003 * weed * fine + .004 * barn


def wood_hull():
    """The fishing boat's planked side: old paint on sawn planks, coats showing through each other, dull red copper paint below."""
    w = h = 4096
    W, H = HULL_W, HULL_H
    z = lines(w, h)
    grain = along("disp", w, h, 1.0, W, H, (.13, .2))
    fg = fine(w, h, W, H)
    peel = fit(ph("wood_peeling_paint_weathered", "diff"), w, h, 1.5, W, H)
    pl = norm(peel.mean(2))
    lum = tone(peel, rgb(128, 128, 128), .55).mean(2)
    c = clouds(w, h, 401, (4, 8, 16, 32, 64))
    m = clouds(w, h, 402, (16, 32, 64, 128, 256))
    top = blank(h, w, 64, 96, 106) * (lum * 2)[..., None] * (.90 + .20 * c)[..., None]
    top = mix(top, top * rgb(255, 250, 235) * 1.25, smooth(c, .5, .8) * .35)            # sun-bleached patches
    under = blank(h, w, 150, 128, 84) * (lum * 2)[..., None]                               # the coat before this one
    wood = tone(along("diff", w, h, 1.0, W, H, (.13, .2)), rgb(116, 98, 80), 1.1)
    bottom = blank(h, w, 104, 46, 36) * (lum * 2)[..., None] * (.86 + .26 * m)[..., None]
    band = smooth(z + .012 * (c - .5), .10, .112) * (1 - smooth(z + .012 * (c - .5), .19, .202))
    col = mix(bottom, top, smooth(z, .098, .104))
    col = mix(col, blank(h, w, 198, 192, 174) * (lum * 2)[..., None], band)
    rub = smooth(z, .30, .8) * .10
    thin = smooth(.55 * m + .35 * pl + .25 * fg + rub, .74, .84)
    bare = smooth(.55 * m + .35 * pl + .25 * fg + rub, .82, .90)
    col = mix(col, under, thin * smooth(z, .15, .22) * .9)
    col = mix(col, wood, bare)
    run = fit(ac("Leaking003", "Opacity"), w, h, 2.0, W, H) * smooth(clouds(w, h, 403, (4, 8), .4), .4, .8) * smooth(z, .05, .2)
    col = mix(col, blank(h, w, 96, 66, 42), run * .42)
    rough = .46 + .22 * fg + .10 * c + .24 * bare
    height = .0012 * grain + .0004 * fg - .0005 * bare - .0002 * thin
    col, rough, height = fouling(col, rough, height, z, 410)
    save("BO_WoodHull", col, rough, 0.0, height, W, H, ao=np.ones_like(rough), wrap_v=False)


def steel_hull():
    """The coaster's plates: chalky black over red lead, rust at every seam and under every scupper, red-brown below."""
    w = h = 4096
    W, H = HULL_W, HULL_H
    z = lines(w, h)
    s = fit(ph("green_metal_rust", "diff"), w, h, 1.5, W, H)
    c = clouds(w, h, 421, (4, 8, 16, 32, 64))
    m = clouds(w, h, 422, (16, 32, 64, 128, 256))
    black = tone(s, rgb(38, 42, 44), .7) * (.85 + .35 * c)[..., None]
    chalk = smooth(c * .6 + m * .5, .5, .8)
    black = mix(black, blank(h, w, 92, 98, 98), chalk * .30)
    lead = tone(s, rgb(112, 50, 34), .8) * (.85 + .3 * m)[..., None]
    band = smooth(z, .20, .208) * (1 - smooth(z, .30, .308))
    col = mix(lead, black, smooth(z, .198, .204))
    col = mix(col, tone(s, rgb(176, 168, 146), .8), band)
    rcol, rh = K.rust_layer(w, h, W, H)
    chip = np.maximum(fit(ac("PaintedMetal004", "Opacity"), w, h, 1.0, W, H), .9 * fit(ac("PaintedMetal002", "Opacity"), w, h, 1.0, W, H, (.4, .2)))
    big = fit(ac("PaintedMetal006", "Color"), w, h, 1.5, W, H)
    patch = smooth(big[:, :, 0] - big[:, :, 1], .05, .2)
    gone = np.clip(patch * smooth(c + .2 * m, .62, .92) + smooth(chip, .4, .8) * smooth(m, .56, .72), 0, 1)
    halo = np.clip(blur(gone, 9) * 1.6 - gone, 0, 1)
    col = mix(col, lead, halo * smooth(z, .3, .32) * .7)
    col = mix(col, rcol, gone)
    run = np.maximum(fit(ac("Leaking008", "Opacity"), w, h, 1.5, W, H), fit(ac("Leaking003", "Opacity"), w, h, 2.0, W, H, (.3, .4)))
    run = run * smooth(clouds(w, h, 423, (6, 12), .4), .32, .7) * smooth(z, .0, .3)
    col = mix(col, blank(h, w, 122, 68, 38), run * .5)
    rough = .50 + .16 * c + .10 * chalk + .30 * gone
    orange = fit(ac("PaintedPlaster017", "Displacement"), w, h, .5, W, H)
    height = .0002 * orange - .0003 * gone + .0009 * gone * rh + .0022 * clouds(w, h, 424, (4, 8, 16))     # plates pant between frames
    col, rough, height = fouling(col, rough, height, z, 430)
    save("BO_SteelHull", col, rough, 0.0, height, W, H, ao=np.ones_like(rough), wrap_v=False)


def hewn():
    """The dugout: one log, hollowed with fire and adze, oiled and handled dark. Grain along u."""
    w = h = 2048
    W = H = 1.0
    a = along("diff", w, h, 1.0, W, H)
    lum = a.mean(2)
    c = clouds(w, h, 441, (4, 8, 16, 32))
    g = .5 + fine(w, h, W, H, (.3, .1))
    k = (lum / lum.mean()) * .6 + (g / g.mean()) * .4
    col = blank(h, w, 112, 80, 56) * (k ** 1.25)[..., None] * (.82 + .36 * c)[..., None]
    col = mix(col, blank(h, w, 146, 128, 106) * k[..., None], smooth(c, .55, .85) * .45)       # dried silver where the sun gets it
    char = smooth(clouds(w, h, 442, (4, 8, 16, 64)), .62, .82)
    col = mix(col, blank(h, w, 40, 33, 28) * k[..., None], char * .7)                            # where the fire bit deeper
    d = along("disp", w, h, 1.0, W, H)
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    crack = smooth(norm(blur(np.abs(np.sin(2 * np.pi * (6 * y / h + .9 * clouds(w, h, 443, (4, 8), 6.0)))), 2)), .0, .045)
    where = smooth(clouds(w, h, 444, (4, 8, 16), 4.0), .56, .66)
    deep = (1 - crack) * where
    col = mix(col, blank(h, w, 26, 20, 16), deep * .9)
    rough = .52 + .22 * (1 - d) + .14 * c + .15 * char
    save("BO_Hewn", col, rough, 0.0, .0016 * d + .0004 * norm(g) - .003 * deep, W, H)


def painted_wood(name, base, seed, worn):
    """Brushed paint on boards; the grain stands out and the paint has let go along it. Grain along u."""
    w = h = 2048
    W = H = 1.5
    peel = fit(ph("wood_peeling_paint_weathered", "diff"), w, h, 1.5, W, H, (.21 * seed, .1))
    lum = tone(peel, rgb(128, 128, 128), .45).mean(2) * 2
    pl = norm(peel.mean(2))
    fg = fine(w, h, W, H, (.1 * seed, .3))
    c = clouds(w, h, 460 + seed, (4, 8, 16, 32))
    m = clouds(w, h, 470 + seed, (16, 32, 64, 128), 3.0)
    col = blank(h, w, *base) * (lum * (.90 + .2 * c))[..., None]
    wood = tone(along("diff", w, h, 1.0, W, H), rgb(120, 104, 88), 1.0)
    bare = smooth(.5 * m + .35 * pl + .3 * fg, .92 - worn, 1.0 - worn)
    grime = smooth(clouds(w, h, 480 + seed, (8, 16, 32, 128)) + .2 * fg, .55, .95)
    col = mix(col, col * rgb(196, 178, 150), grime * .55)
    col = mix(col, wood, bare)
    save(name, col, .42 + .2 * fg + .12 * grime + .3 * bare, 0.0, .0007 * fg - .0004 * bare, W, H, ao=np.ones_like(c))


def deck():
    """Deck boards: scrubbed grey hardwood, dark where nets and boxes drag, fish scales and old paint drips trodden in."""
    w = h = 2048
    W = H = 1.5
    a = along("diff", w, h, 1.0, W, H)
    d = fine(w, h, W, H)
    k = .72 + .56 * d
    c = clouds(w, h, 491, (4, 8, 16, 32, 64))
    col = mix(blank(h, w, 128, 116, 100) * k[..., None], tone(a, rgb(116, 100, 82), .8), .3 + .3 * c)
    wet = smooth(clouds(w, h, 492, (8, 16, 32, 64, 128)), .5, .95)
    col = col * (1 - .13 * wet)[..., None]
    scr = fit(ac("Scratches003", "Opacity"), w, h, 1.0, W, H)
    col = np.clip(col + (.10 * scr)[..., None], 0, 1)
    save("BO_Deck", col, .66 + .18 * d - .10 * wet, 0.0, .0009 * d - .0003 * scr, W, H, ao=np.ones_like(c))


def rope():
    """Laid rope from the scan, grey-tan from salt and sun. Along u."""
    w = h = 1024
    W = H = .25
    a = fit(ac("Rope001", "Color"), w, h, .25, W, H)
    d = fit(ac("Rope001", "Displacement"), w, h, .25, W, H)
    c = clouds(w, h, 501, (4, 8, 16, 32))
    save("BO_Rope", tone(a, rgb(148, 128, 98), 1.1) * (.82 + .3 * c)[..., None], np.full((h, w), .88, np.float32), 0.0, .002 * norm(d), W, H)


def twine():
    """Net twine: tarred green-black, furred, paler where it has dried out."""
    w = h = 1024
    W = H = .25
    a = fit(ph("hessian_230", "diff"), w, h, .25, W, H).mean(2)
    c = clouds(w, h, 511, (4, 8, 16, 32, 64))
    k = a / a.mean()
    col = mix(blank(h, w, 44, 62, 52), blank(h, w, 104, 112, 92), smooth(c, .4, .8)) * k[..., None]
    save("BO_Twine", col, .78 + .15 * c, 0.0, .0008 * norm(a), W, H)


def cane():
    """Split cane, soaked and dried many times: green-grey skin, dark joints. Along u."""
    w = h = 1024
    W = H = .5
    a = fit(ph("bamboo_veneer", "diff"), w, h, .5, W, H)
    c = clouds(w, h, 521, (4, 8, 16, 32))
    col = tone(a, rgb(142, 122, 82), 1.3) * (.72 + .5 * c)[..., None]
    col = mix(col, blank(h, w, 74, 78, 52), smooth(clouds(w, h, 522, (4, 8, 32)), .52, .8) * .6)
    save("BO_Cane", col, .55 + .3 * c, 0.0, .0009 * norm(a.mean(2)) + .0005 * c, W, H)


def pile():
    """A round pile standing in the water (v = height, 4 m, the water 1.6 m up): barky grey wood, black tide band, weed."""
    w = h = 2048
    W, H = 2.0, HULL_H
    z = lines(w, h)
    a = tone(fit(ph("rough_wood", "diff"), w, h, 1.0, W, H), rgb(116, 102, 88), 1.2)
    d = norm(fit(ph("rough_wood", "disp"), w, h, 1.0, W, H))
    c = clouds(w, h, 531, (4, 8, 16, 32, 64))
    col = a * (.8 + .4 * c)[..., None]
    tide = 1 - smooth(z + .25 * (c - .5), .15, .42)
    col = mix(col, blank(h, w, 48, 44, 36) * (.6 + .8 * d)[..., None], tide * .8)
    rough = .82 - .25 * tide
    col, rough, height = fouling(col, rough, .004 * d, z, 535, 1.0)
    save("BO_Pile", col, rough, 0.0, height, W, H, wrap_v=False)


JOBS = {
    "BO_WoodHull": wood_hull, "BO_SteelHull": steel_hull, "BO_Hewn": hewn, "BO_Deck": deck, "BO_Rope": rope, "BO_Twine": twine,
    "BO_Cane": cane, "BO_Pile": pile,
    "BO_White": lambda: painted_wood("BO_White", (206, 200, 182), 1, .16), "BO_WhiteEdge": lambda: painted_wood("BO_WhiteEdge", (206, 200, 182), 2, .36),
    "BO_Ochre": lambda: painted_wood("BO_Ochre", (170, 112, 48), 3, .22), "BO_OchreEdge": lambda: painted_wood("BO_OchreEdge", (170, 112, 48), 4, .42),
    "BO_Green": lambda: painted_wood("BO_Green", (62, 88, 70), 5, .20), "BO_GreenEdge": lambda: painted_wood("BO_GreenEdge", (62, 88, 70), 6, .40),
    "BO_Buff": lambda: K.painted("BO_Buff", (164, 122, 70), .45, seed=21, gloss=.5),
    "BO_BuffEdge": lambda: K.painted("BO_BuffEdge", (164, 122, 70), 1.0, edge=True, seed=21, gloss=.5),
    "BO_Oxide": lambda: K.painted("BO_Oxide", (98, 58, 44), .5, seed=22, gloss=.6),
    "BO_OxideEdge": lambda: K.painted("BO_OxideEdge", (98, 58, 44), 1.0, edge=True, seed=22, gloss=.6),
    "BO_Brass": lambda: K.bare("BO_Brass", (150, 122, 70), "Metal017", 1.0, .30, .58, 1.0, "Scratches003", .35, seed=23),
}

if __name__ == "__main__":
    for n in NAMES or ["all"]:
        if n == "fetch":
            fetch()
        elif n == "all":
            for m in [m for m in BORROWED if not os.path.exists(f"{OUT}/T_{m}_Normal.png")]:
                K.JOBS[m]()
            for f in JOBS.values():
                f()
        else:
            (JOBS.get(n) or K.JOBS[n])()
