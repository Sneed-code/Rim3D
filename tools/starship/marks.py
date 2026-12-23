#!/usr/bin/env python3
"""What lies on top of the colony starship's paint, drawn once and laid where its cause is.

    python3 -I tools/starship/marks.py <scan folder> <out folder>

SS_Marks (4K, 4 x 4 cells, colour + how much covers): soot, burns, oil, rust, mud, scuffs, stencils. `CELLS` in hull.py has the names.
SS_Fine (2K, 1.2 m a repeat, about 1700 pixels a metre): the grain of the paint, hairline scratches, specks. Red and green are its
bumps, blue how light, alpha how rough.
SS_Glass (2K, once over each pane; red the black rim baked on the glass, green dust, blue scratches, alpha chips).
SS_Rubber: seals.
"""
import glob
import os
import shutil
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

SRC, OUT = sys.argv[1], sys.argv[2]
FONT = "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf"
C = 1024


def scan(name, key, n, rep=1):
    im = Image.open(glob.glob(f"{SRC}/{name}/*_{key}.jpg")[0]).convert("L").resize((n // rep, n // rep), Image.LANCZOS)
    return np.tile(np.asarray(im, np.float32) / 255, (rep, rep))


def blur(a, s):
    n, m = a.shape
    fy, fx = np.fft.fftfreq(n)[:, None], np.fft.rfftfreq(m)[None]
    return np.fft.irfft2(np.fft.rfft2(a) * np.exp(-2 * (np.pi * s) ** 2 * (fx ** 2 + fy ** 2)), a.shape).astype(np.float32)


def cloud(seed, s, n=C, along=1.0):
    """Tiling noise about `s` pixels wide, `along` times longer down the picture; mean 0, spread 1."""
    r = np.random.default_rng(seed).standard_normal((n, n)).astype(np.float32)
    fy, fx = np.fft.fftfreq(n)[:, None], np.fft.rfftfreq(n)[None]
    a = np.fft.irfft2(np.fft.rfft2(r) * np.exp(-2 * (np.pi * s) ** 2 * (fx ** 2 + (fy * along) ** 2)), (n, n))
    return ((a - a.mean()) / a.std()).astype(np.float32)


def rough(seed, s, n=C, along=1.0):
    a = sum(cloud(seed + 31 * k, max(s / 2.4 ** k, .7), n, along) * .6 ** k for k in range(5))
    return a / a.std()


def step(a, lo, hi):
    t = np.clip((a - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


Y, X = (np.mgrid[0:C, 0:C].astype(np.float32) + .5) / C
EDGE = step(np.minimum(np.minimum(X, 1 - X), np.minimum(Y, 1 - Y)), .004, .09)            # every cell runs out before its border


def cell(rgb, a):
    rgb = np.asarray(rgb, np.float32)
    if rgb.ndim == 1:
        rgb = np.broadcast_to(rgb, (C, C, 3))
    return np.concatenate([rgb, (np.clip(a, 0, 1) * EDGE)[..., None]], -1)


def lerp(a, b, t):
    return np.asarray(a, np.float32) * (1 - t[..., None]) + np.asarray(b, np.float32) * t[..., None]


def plume(seed, wide=.42):
    """Soot blown from a jet at the bottom middle: dense at the root, feathered, long streaks along the flow."""
    d = 1 - Y
    ang = np.abs(X - .5) / (.07 + wide * d ** .8)
    s = 1.25 * np.exp(-1.6 * d) * step(1.15 + rough(seed, 60, along=6) * .28 - ang, 0, .9)
    s *= .80 + .22 * rough(seed + 5, 10, along=30) + .14 * rough(seed + 9, 40)
    s = np.clip(s, 0, 1) * step(d, .0, .035)
    brown = step(1 - s, .35, .95)
    return cell(lerp((.018, .016, .015), (.085, .062, .044), brown), s * .96)


def ring(seed):
    """Metal that was heated from its middle: bare and pale, then straw, brown, blue, then black soot outwards."""
    r = np.hypot(X - .5, Y - .5) * 2 + rough(seed, 90) * .025 + rough(seed + 3, 14) * .008
    c = np.zeros((C, C, 3), np.float32) + np.array((.30, .28, .26), np.float32)
    for at, w, rgb in ((.34, .07, (.31, .24, .15)), (.45, .05, (.20, .125, .10)), (.53, .05, (.10, .11, .165)), (.63, .08, (.05, .045, .045)), (.9, .3, (.022, .02, .018))):
        c = lerp(c, rgb, step(r, at - w, at + w))
    a = step(1.0 - r + rough(seed + 7, 30) * .06, .0, .5) * (.75 + .1 * rough(seed + 8, 9))
    return cell(c * (1 + .12 * rough(seed + 6, 5))[..., None], a)


def runs(seed, n, rgb, thin, spread=.40, strength=.9, pool=0.0, haze=.25):
    """Streams that start near the top and crawl down, each with its own length, width and small bends."""
    rng = np.random.default_rng(seed)
    a = np.zeros((C, C), np.float32)
    body = np.zeros((C, C), np.float32)
    y = np.arange(C) / C
    for i in range(n):
        x0, L = .5 + rng.uniform(-1, 1) * spread, rng.beta(1.4, 1.5) * .8 + .12
        w = thin * rng.uniform(.5, 1.6)
        bend = np.interp(y, np.linspace(0, 1, 9), np.cumsum(rng.normal(0, .0035, 9)))
        top = rng.uniform(.03, .08)
        t = (y - top) / L
        width = w * (.55 + .45 * np.exp(-3 * np.clip(t, 0, 9))) * (1 + .15 * np.sin(y * rng.uniform(20, 60) + i))
        k = np.where((t > 0) & (t < 1), (1 - np.clip(t, 0, 1) ** 2.5) * (.55 + .45 * np.exp(-1.6 * np.clip(t, 0, 9))), 0) * rng.uniform(.5, 1)
        d = np.abs(X - (x0 + bend)[:, None]) / width[:, None]
        a = np.maximum(a, np.clip(1.25 - d, 0, 1) ** .7 * k[:, None])
        body = np.maximum(body, np.exp(-(d / 5) ** 2) * k[:, None])
        e = np.hypot((X - x0 - np.interp(top + L, y, bend)) / (w * 1.15), (Y - top - L) / (w * 2.2))
        a = np.maximum(a, np.clip(1.3 - e, 0, 1) * rng.uniform(.0, .45))                # the drop it ended in
    if pool:
        a = np.maximum(a, step(pool - np.hypot((X - .5) / 1.6, (Y - .07) / .55) + rough(seed + 2, 25) * .015, 0, .05))
    a = np.clip(a * (.9 + .12 * rough(seed + 4, 6, along=8)) + body * haze, 0, 1)
    return cell(np.asarray(rgb, np.float32) * (1 + .14 * rough(seed + 1, 20, along=4))[..., None], a * strength)


def grease(seed):
    """Smear round something that turns: thrown off outwards, wiped with a rag on one side."""
    r = np.hypot(X - .5, Y - .5) * 2
    th = np.arctan2(Y - .5, X - .5)
    k = step(.72 + rough(seed, 60) * .10 - r, 0, .5) * (.75 + .25 * rough(seed + 1, 12))
    rng, spots = np.random.default_rng(seed), np.zeros((C, C), np.float32)
    for _ in range(170):
        a, q, s = rng.uniform(0, 6.28), rng.uniform(.3, .95) ** .8 / 2, rng.uniform(.0012, .006)
        spots = np.maximum(spots, step(1.2 - np.hypot(X - .5 - q * np.cos(a), Y - .5 - q * np.sin(a)) / s, 0, .6))
    wipe = step(np.cos(th - 1.0), .6, .95) * step(rough(seed + 5, 6, along=1), -1, 1.2) * .6
    return cell((.045, .034, .024), np.maximum(np.clip(k, 0, 1) * (1 - wipe) * .85, spots * .8))


def mud(seed):
    """Dried mud thrown up from below: thick at the lower edge, single splashes above."""
    d = 1 - Y
    k = step(1.05 - d * 2.6 + rough(seed, 55) * .30, .15, .85)
    rng, spots = np.random.default_rng(seed), np.zeros((C, C), np.float32)
    for _ in range(420):
        x, y, s = rng.random(), rng.beta(1.1, 3.0), rng.uniform(.0010, .006)
        spots = np.maximum(spots, step(1.2 - np.hypot(X - x, (d - y) / rng.uniform(1, 2.2)) / s, 0, .5))
    a = np.clip(np.maximum(k * (.72 + .22 * rough(seed + 1, 7)), spots * .85), 0, 1)
    return cell(lerp((.20, .150, .100), (.30, .245, .175), step(rough(seed + 2, 40), -1, 1.4)), a * .9)


def scuffs(seed):
    """Where boots and gloves go: short strokes, rubbed bright, and dark smudges."""
    im = Image.new("L", (C, C), 0)
    d = ImageDraw.Draw(im)
    rng = np.random.default_rng(seed)
    for _ in range(150):
        x, y = rng.normal(.5, .19) * C, rng.normal(.5, .19) * C
        a, L = rng.normal(.4, .5), rng.uniform(.02, .16) * C
        d.line([(x, y), (x + np.cos(a) * L, y + np.sin(a) * L)], fill=int(rng.uniform(70, 235)), width=int(rng.choice((1, 1, 2, 2, 3, 5))))
    s = np.asarray(im.filter(ImageFilter.GaussianBlur(.7)), np.float32) / 255
    smudge = step(.62 + rough(seed, 50) * .2 - np.hypot(X - .5, Y - .5) * 2, 0, .6) * .42
    return cell(lerp((.075, .062, .05), (.44, .42, .39), step(s, .1, .5)), np.maximum(s, smudge))


def stencil(seed, draw, rgb=(.56, .53, .46), keep=1.25):
    """Paint through a stencil: soft edge, thin spots, worn off in places."""
    im = Image.new("L", (C, C), 0)
    draw(ImageDraw.Draw(im))
    a = np.asarray(im.filter(ImageFilter.GaussianBlur(1.3)), np.float32) / 255
    a = a * np.clip(keep + rough(seed, 45) * .28 + rough(seed + 1, 4) * .22, 0, 1)
    over = np.asarray(im.filter(ImageFilter.GaussianBlur(14)), np.float32) / 255 * step(rough(seed + 2, 3), .5, 2.5) * .3          # overspray
    return cell(np.asarray(rgb, np.float32) * (1 + .06 * rough(seed + 3, 30))[..., None], np.maximum(a * .9, over))


def text(d, xy, s, size, gap=9):
    """Letters with the two bars a cut stencil needs."""
    f = ImageFont.truetype(FONT, size)
    d.text(xy, s, 255, f, anchor="mm")
    x0, y0, x1, y1 = d.textbbox(xy, s, f, anchor="mm")
    if size > 90:
        x = x0
        for ch in s:
            w = d.textlength(ch, f)
            if ch in "0689ABDOPQR4":
                d.rectangle([x + w * .5 - gap / 2, y0 - 2, x + w * .5 + gap / 2, y1 + 2], 0)
            x += w


def number(d):
    text(d, (512, 470), "01", 760, 34)
    d.rectangle([150, 850, 874, 880], 255)


def lines(d):
    for y, s, z in ((170, "RESCUE", 150), (330, "TURN HANDLE LEFT, THEN PULL", 58), (420, "STAND CLEAR OF THE DOOR", 58), (560, "FUEL  42 000 L", 104), (690, "GROUND THE HOSE FIRST", 66), (800, "CHECK VALVE 3 AFTER FILLING", 52),
                    (880, "NO OPEN FLAME WITHIN 15 M", 52)):
        text(d, (512, y), s, z)


def arrows(d):
    for x in (215, 512, 809):
        d.polygon([(x, 90), (x + 105, 235), (x + 45, 235), (x + 45, 420), (x - 45, 420), (x - 45, 235), (x - 105, 235)], 255)
    text(d, (512, 540), "LIFT HERE", 150, 12)
    text(d, (512, 760), "NO STEP", 205, 14)
    d.rectangle([90, 640, 934, 652], 255)
    d.rectangle([90, 868, 934, 880], 255)


def corners(d):
    """Dashed frame round a door."""
    for i in range(9):
        a, b = 70 + i * 100, 70 + i * 100 + 62
        for e in (60, 940):
            d.rectangle([a, e, b, e + 24], 255)
            d.rectangle([e, a, e + 24, b], 255)


def marks():
    g = [plume(1), plume(2, .60), ring(3), runs(4, 9, (.030, .022, .016), .014, .14, .95, .20),
         runs(5, 26, (.040, .030, .022), .007, .40), runs(6, 24, (.175, .078, .034), .008, .40, .85, 0, .5), runs(7, 40, (.10, .080, .062), .010, .44, .62, 0, .6), grease(8),
         mud(9), scuffs(10), stencil(11, number), stencil(12, lines), stencil(13, arrows), stencil(14, corners), plume(15, .25), runs(16, 7, (.60, .58, .52), .006, .30, .5)]
    a = np.concatenate([np.concatenate(g[i * 4:i * 4 + 4], 1) for i in range(4)], 0)
    Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8), "RGBA").save(f"{OUT}/SS_Marks.png")


def bumps(h, k):
    return np.stack([-(np.roll(h, -1, 1) - np.roll(h, 1, 1)) * k, (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * k], -1)


def fine():
    n = 2048
    peel = rough(40, 9, n)                                                              # sprayed by hand: orange peel
    grit = np.clip(cloud(41, 1.0, n) - 2.4, 0, 2)                                         # dust caught in the paint
    pits = step(cloud(42, 2.2, n) + cloud(43, 60, n) * .5, 2.9, 3.6)
    s = np.clip(step(scan("Scratches003", "Opacity", n), .2, .8) + step(np.roll(scan("Scratches005", "Opacity", n), 500, 0), .2, .8) * .7, 0, 1)
    hair = Image.new("L", (n, n), 0)
    d, rng = ImageDraw.Draw(hair), np.random.default_rng(44)
    for _ in range(1500):
        x, y, a, L = rng.random() * n, rng.random() * n, rng.normal(1.2, .8), rng.uniform(15, 190)
        for ox in (-n, 0, n):
            for oy in (-n, 0, n):
                if -L < x + ox < n + L and -L < y + oy < n + L:
                    d.line([(x + ox, y + oy), (x + ox + np.cos(a) * L, y + oy + np.sin(a) * L)], int(rng.uniform(40, 200)), 1)
    hair = np.asarray(hair, np.float32) / 255
    h = peel * .16 + grit * .5 - pits * .9 - s * .9 - hair * .5
    nx = np.clip(bumps(h, .55), -.9, .9)
    tone = .5 + peel * .012 + cloud(45, 24, n) * .02 - pits * .22 + s * .16 + hair * .10 - grit * .10
    ro = .5 + peel * .03 + cloud(46, 50, n) * .06 + pits * .3 - s * .16 - hair * .06 + grit * .2
    a = np.concatenate([nx * .5 + .5, tone[..., None], ro[..., None]], -1)
    Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8), "RGBA").save(f"{OUT}/SS_Fine.png")


def panes():
    n = 2048
    y, x = (np.mgrid[0:n, 0:n].astype(np.float32) + .5) / n
    e = np.minimum(np.minimum(x, 1 - x), np.minimum(y, 1 - y))
    frit = 1 - step(e, .034, .036)
    q = 64
    for k in range(3):                                                                  # the dots the black rim fades out in
        gx, gy = np.mod(x * q + .5 * (k % 2), 1) - .5, np.mod(y * q + .5 * (k % 2), 1) - .5
        band = (e > .036 + k * .007) & (e < .043 + k * .007)
        frit = np.maximum(frit, np.where(band, step(.36 - k * .085 - np.hypot(gx, gy), -.03, .03), 0))
    r, th = np.hypot((x - .5) * 1.0, (y - 1.03)), np.arctan2(1.03 - y, x - .5)
    swept = step(r, .16, .18) * (1 - step(r, .87, .885)) * step(th, .60, .63) * (1 - step(th, 2.50, 2.54))                # the wiper's half round, clean
    film = .20 + .10 * rough(60, 220, n) + .05 * rough(61, 30, n) + .42 * step(.20 - e, 0, .2) ** 2
    rng, drops = np.random.default_rng(62), np.zeros((n, n), np.float32)
    im = Image.new("L", (n, n), 0)
    d = ImageDraw.Draw(im)
    for _ in range(1100):                                                                # dried rain: a ring each
        a, b, s = rng.random() * n, rng.random() * n, rng.uniform(3, 13)
        d.ellipse([a - s, b - s, a + s, b + s], int(rng.uniform(20, 60)), int(rng.uniform(70, 170)))
    drops = np.asarray(im.filter(ImageFilter.GaussianBlur(.9)), np.float32) / 255
    run = Image.new("L", (n, n), 0)
    d = ImageDraw.Draw(run)
    for _ in range(46):
        a, b, L = rng.random() * n, rng.uniform(0, .5) * n, rng.uniform(.1, .5) * n
        d.line([(a, b), (a + rng.normal(0, 9), b + L * .5), (a + rng.normal(0, 12), b + L)], int(rng.uniform(40, 120)), int(rng.uniform(2, 7)))
    run = np.asarray(run.filter(ImageFilter.GaussianBlur(2)), np.float32) / 255
    dust = np.clip(film + drops * .45 + run * .30, 0, 1)
    rim = np.exp(-((r - .875) / .010) ** 2) * step(th, .60, .63) * (1 - step(th, 2.50, 2.54))               # dirt pushed together where the blade turns
    arcs = np.clip(np.sin(r * 900 + cloud(63, 90, n) * 2) - .93, 0, .07) / .07 * .16                    # fine lines the blade leaves
    dust = dust * (1 - swept * .84) + rim * .30 + arcs * swept
    s = np.clip(step(scan("Scratches003", "Opacity", n), .3, .9) * .8 + step(scan("Scratches005", "Opacity", n), .4, .95) * .6, 0, 1)
    arc2 = Image.new("L", (n, n), 0)
    d = ImageDraw.Draw(arc2)
    for _ in range(34):                                                                  # grit under the blade
        q, a, L = rng.uniform(.25, .86) * n, rng.uniform(200, 320), rng.uniform(5, 40)
        d.arc([.5 * n - q, 1.03 * n - q, .5 * n + q, 1.03 * n + q], a, a + L, int(rng.uniform(50, 170)), 1)
    s = np.maximum(s * .8, np.asarray(arc2, np.float32) / 255)
    chips = np.zeros((n, n), np.float32)
    for _ in range(2):
        a, b, w = rng.uniform(.1, .9), rng.uniform(.1, .9), rng.uniform(.0010, .0018)
        g, t = np.hypot(x - a, y - b), np.arctan2(y - b, x - a)
        chips = np.maximum(chips, step(1.2 - g / (w * (1 + .9 * np.abs(np.sin(t * 2.5 + a * 9)) ** 6 * 2)), 0, .5))
    a = np.stack([frit, dust, s, chips], -1)
    Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8), "RGBA").save(f"{OUT}/SS_Glass.png")


def rubber():
    n = 1024
    g = rough(70, 30, n)
    t = .030 + .007 * g + .05 * step(cloud(71, 5, n) + g * .6, 1.6, 3.2)
    Image.fromarray((np.clip(np.stack([t * 1.05, t, t * .95], -1), 0, 1) * 255).astype(np.uint8)).save(f"{OUT}/SS_Rubber_col.jpg", quality=92)
    b = bumps(rough(72, 5, n) * .25 + cloud(73, 1.2, n) * .12, .6)
    nn = np.concatenate([b, np.sqrt(np.clip(1 - (b ** 2).sum(-1), .05, 1))[..., None]], -1) * .5 + .5
    Image.fromarray((np.clip(nn, 0, 1) * 255).astype(np.uint8)).save(f"{OUT}/SS_Rubber_nor.jpg", quality=92)
    o = np.stack([np.ones((n, n)), np.clip(.72 + .07 * g, 0, 1), np.zeros((n, n))], -1)
    Image.fromarray((o * 255).astype(np.uint8)).save(f"{OUT}/SS_Rubber_orm.jpg", quality=92)


def bedding():
    """Linen and wool: the imperial cloth's weave and threads in washed white and in grey, with a few soft stains and worn patches."""
    im = np.asarray(Image.open(f"{OUT}/IS_Cloth_col.jpg").convert("L"), np.float32) / 255
    n = im.shape[0]
    im = im / max(im.mean(), .01)
    for name, tint, keep, tone in (("Linen", (.60, .575, .52), .45, .10), ("Wool", (.105, .112, .110), .9, .16)):
        soft = cloud(80 + len(name), n // 20, n)
        t = (1 + (im - 1) * keep) * (1 + tone * np.clip(soft, -1.5, 1.5) * .6)
        c = np.clip(t, .2, 1.7)[..., None] * np.array(tint) * (1 - np.clip(cloud(90, n // 26, n) - 1.4, 0, 1)[..., None] * np.array((.10, .16, .28)))
        Image.fromarray((np.clip(c, 0, 1) ** (1 / 2.2) * 255).astype(np.uint8)).save(f"{OUT}/SS_{name}_col.jpg", quality=92)
        for e in ("nor", "orm"):
            shutil.copy(f"{OUT}/IS_Cloth_{e}.jpg", f"{OUT}/SS_{name}_{e}.jpg")


if __name__ == "__main__":
    for f in (marks, fine, panes, rubber, bedding):
        f()
        print(f.__name__, flush=True)
