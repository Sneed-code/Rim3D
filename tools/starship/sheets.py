#!/usr/bin/env python3
"""The colony starship's tiling sheets (6 m a repeat) from ambientCG photo scans (CC0).

    python3 -I tools/starship/sheets.py <scan folder> <out folder> [names]
    SHEET_N=4096 python3 -I tools/starship/sheets.py <scan folder> <out folder> SS_Hull SS_Primer SS_Pale SS_Raw SS_Steel SS_Dark

The second line makes the outside's sheets again at 4K (about 680 pixels a metre). Scans lie on them twice across, so flakes
and dents keep their real size.

Old, worn and mixed on purpose: paint that has come off in places over real rust, raw plate, burnt plate. Uses the marks and the
filters of the imperial sheets (tools/imperial/make_sheets.py). Also needs that folder's IS_Detail and IS_Wear (make_detail.py).
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "imperial"))
import make_sheets as ms  # noqa: E402  (reads the same two arguments)

N = ms.N
one = np.ones((N, N, 3), np.float32)


def coat(name, scan, rgb, seed, bare=1.0, rough=.56, dirt=.5, fade=(.62, .60, .55), under=None, rep=2, tone=.85):
    """Paint of colour `rgb` with the scan's own flaking: where the scan's paint is gone its rust shows, `bare` says how much of it."""
    if ms.ONLY and name not in ms.ONLY:
        return
    a = ms.load(scan, "Color", rep)
    met = ms.lum(ms.load(scan, "Metalness", rep)) if ms.load(scan, "Metalness") is not None else np.zeros((N, N), np.float32)
    ro = ms.lum(ms.load(scan, "Roughness", rep))
    L = ms.lum(a)
    red = a[..., 0] - a[..., 2]                                                         # rust is far redder than it is blue
    gone = ms.step(ms.blur(red * (L < .42), 1.2), .10, .22) if scan != "PaintedMetal012" else ms.step(ms.blur(1 - L, 1.2), .28, .42)
    keep = ms.step(ms.patchy(seed, 170), 1.35 - bare * 1.6, 1.75 - bare * 1.6)          # flakes only in some areas
    gone = gone * keep
    off = np.clip(ms.blur(gone, 2) * 1.6, 0, 1)                                           # lost paint that was painted over again: an edge, no colour
    d = ms.flat(L * (1 - off) + float(np.median(L)) * off, 90)
    d = np.clip(1 + (d - 1) * (1 - off * .8), .72, 1.3)
    c = one * np.array(rgb, np.float32) * (1 + (d - 1) * tone)[..., None]
    c = c * (1 + ms.cloud(seed + 1, 160) * .05 + ms.cloud(seed + 2, 30) * .03)[..., None]
    c = ms.mix(c, one * np.array(fade, np.float32) * ms.lum(c)[..., None] * 1.9, ms.step(ms.patchy(seed + 3, 200), -.2, 2.2) * .28)      # sun bleached
    c = ms.mix(c, one * np.array((.15, .12, .095), np.float32), np.clip(ms.soot * .45 + ms.streak * .55 + ms.drip * .5, 0, .8) * dirt)
    halo = np.clip(ms.blur(gone, 9) * 1.4, 0, 1) * (1 - gone)
    c = ms.mix(c, one * np.array((.30, .16, .085), np.float32), halo * .38)
    r = under if under is not None else ms.load("Metal022", "Color", rep) * .62 + ms.load("Rust006", "Color", rep) * .16
    c = ms.mix(c, r, gone)
    c = ms.mix(c, ms.steel * .95, ms.scr * .5)
    rr = rough + (ro - ro.mean()) * .5 + gone * .2 + ms.soot * .1 - ms.scr * .1
    n = ms.nrm(scan, rep) * .9 + ms.from_height(-gone * .8 + ms.fine * .10, 1.0)
    ms.save(name, c, n, np.clip(rr, .2, .95), np.clip(ms.scr * .5 + gone * .25 + met * .1, 0, 1))


def raw(name, scan, tint, k, rough, metal, seed, burn=0.0, rep=2, dark=.5):
    """Unpainted metal: the scan's own colours, tinted, blackened by `burn`."""
    if ms.ONLY and name not in ms.ONLY:
        return
    a = ms.load(scan, "Color", rep)
    c = a * np.array(tint, np.float32) * k
    b = np.clip(ms.step(ms.patchy(seed, 150), -1.2 + (1 - burn) * 2.2, 1.6) * burn + ms.streak * dark * .7 + ms.drip * dark * .4, 0, .93)
    c = ms.mix(c, one * np.array((.045, .038, .034), np.float32), b)
    if burn:                                                                            # heat colours: straw, brown and blue bands round the burnt parts
        h = np.exp(-((b - .35) / .13) ** 2)[..., None]
        c = c * (1 - h * .35) + h * np.array((.24, .15, .16), np.float32) * .35 * 1.6 * ms.lum(a)[..., None]
        h = np.exp(-((b - .55) / .10) ** 2)[..., None]
        c = c * (1 - h * .3) + h * np.array((.11, .13, .24), np.float32) * .3 * 1.6 * ms.lum(a)[..., None]
    c = ms.mix(c, ms.steel * 1.1, ms.scr * .55)
    ro = ms.lum(ms.load(scan, "Roughness", rep))
    rr = rough + (ro - ro.mean()) * .8 + b * .28 - ms.scr * .1
    ms.save(name, c, ms.nrm(scan, rep) * 1.1 + ms.from_height(ms.fine * .08 - ms.scr * .15, 1.0), np.clip(rr, .15, .95), metal * (1 - b * .8))


def tiles():
    """Heat shield: sooty ceramic bricks of 0.25 x 0.5 m, staggered, a few of them newer or cracked."""
    a = ms.lum(ms.load("Rock035", "Color"))
    d = np.clip(ms.flat(a, 60), .5, 1.7)
    y, x = np.mgrid[0:N, 0:N].astype(np.float32) / N * 6.0
    row = np.floor(y / .25)
    u = x + (row % 2) * .25
    fx, fy = np.mod(u, .5), np.mod(y, .25)
    e = np.minimum(np.minimum(fx, .5 - fx), np.minimum(fy, .25 - fy))
    g = 1 - ms.step(e, .006, .016)
    idx = (row * 12 + np.floor(np.mod(u, 6.0) / .5)).astype(int) % 288
    rng = np.random.default_rng(9)
    tone, new = rng.uniform(.72, 1.25, 288)[idx], (rng.random(288) < .07)[idx]
    c = one * np.array((.105, .098, .092), np.float32) * (d * tone)[..., None]
    c = np.where(new[..., None], one * np.array((.30, .275, .245), np.float32) * d[..., None], c)
    c = ms.mix(c, one * np.array((.30, .25, .20), np.float32), ms.step(ms.patchy(77, 170), .5, 2.4) * .5)
    c = ms.mix(c, one * .02, g)
    ms.save("SS_Tile", c, ms.nrm("Rock035") * .35 + ms.from_height(-g * 3.0 + (d - 1) * .25, 1.0), np.clip(.80 + (d - 1) * .2, .5, .97), .0)


def void():
    """Voidstone: near black, glassy, with fine pale veins that run through it."""
    a = ms.load("Rock035", "Color")
    L = np.clip(ms.flat(ms.lum(a), 90), .3, 2.6)
    vein = ms.step(L, 1.5, 2.4)
    c = one * np.array((.030, .031, .042), np.float32) * (L ** 1.2)[..., None]
    c = ms.mix(c, one * np.array((.22, .24, .36), np.float32), vein * .8)
    ms.save("SS_Void", c, ms.nrm("Rock035") * .45 + ms.from_height(-ms.scr * .1, 1.0), np.clip(.24 + (1 - vein) * .06 + ms.soot * .25, .1, .8), .15)


def wear():
    """The imperial wear sheet, calmer: this ship is flown, not a ruin."""
    from PIL import Image
    a = np.asarray(Image.open(f"{ms.OUT}/IS_Wear.png").convert("RGB"), np.float32) / 255
    a = np.stack([a[..., 0] * .62, np.clip(.5 + (a[..., 1] - .5) * .85 - .045, 0, 1), a[..., 2] * .28], -1)
    Image.fromarray((a * 255 + .5).astype(np.uint8)).save(f"{ms.OUT}/SS_Wear.png")


if __name__ == "__main__":
    coat("SS_Hull", "PaintedMetal006", (.375, .392, .345), 101, .11, .55, .62, tone=.38)
    coat("SS_Primer", "PaintedMetal009", (.330, .155, .105), 111, .17, .66, .6, (.55, .42, .36))
    coat("SS_Pale", "PaintedMetal012", (.60, .59, .55), 121, .30, .52, .7, (.62, .60, .54), ms.load("Metal021", "Color", 2) * .7)
    coat("SS_Teal", "PaintedMetal006", (.10, .235, .230), 131, .22, .55, .6, tone=.45)
    raw("SS_Raw", "MetalPlates013", (.98, .95, .92), 1.0, .50, .55, 141)
    raw("SS_Scorch", "Metal021", (.72, .68, .66), .8, .48, .6, 151, .9)
    raw("SS_Steel", "Metal021", (.86, .84, .82), .85, .42, .6, 161, .25)
    raw("SS_Dark", "Metal046A", (.50, .485, .46), .85, .56, .35, 171, .35)
    raw("SS_Deck", "DiamondPlate008C", (.66, .64, .61), .9, .56, .4, 181, .2, 4)
    raw("SS_Bronze", "Metal007", (.60, .37, .27), .75, .42, .6, 191, .5)
    raw("SS_Concrete", "Concrete046", (.80, .77, .71), .95, .80, .0, 201, .12)          # the dock's slabs
    for f, name in ((tiles, "SS_Tile"), (void, "SS_Void"), (wear, "SS_Wear")):
        if not ms.ONLY or name in ms.ONLY:
            f()
