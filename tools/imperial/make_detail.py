#!/usr/bin/env python3
"""Imperial ship: the two shared detail sheets that every armour plate reads, so detail costs texture reads and no triangles.

    python3 tools/imperial/make_detail.py <scan folder> <out folder>
    python3 tools/imperial/make_detail.py <scan folder> <out folder> SS_Detail     # the colony starship's: seams and screws along
                                                                                  # the rims only (its hatches are modelled), 4K

IS_Detail (2K, 4 x 4 pictures of 4 x 4 m): things worked into a plate: inner seams, rivets, hatches, vents, weld patches.
The material lays one picture on a plate from its corners inwards (nine-slice), so nothing is ever stretched.
  _nor  normal (OpenGL)      _msk  r = groove dark, g = bare metal, b = rust starting point
IS_Wear (2K, tiling): r = runs down from the top edge, g = ragged blotches, b = chips and scratches.
"""
import glob
import os
import sys

import numpy as np
from PIL import Image

SRC, OUT = sys.argv[1], sys.argv[2]
OWN = sys.argv[3] if len(sys.argv) > 3 else None
KINDS = (0, 1, 2, 12, 15, 2, 0, 1, 12, 2, 15, 0, 1, 2, 0, 12) if OWN else range(16)
C, M = 1024 if OWN else 512, 4.0                                                          # pixels and metres a cell
PX = C / M
yy, xx = np.mgrid[0:C, 0:C].astype(np.float32)
xx, yy = (xx + .5) / PX, M - (yy + .5) / PX                              # metres, y up the plate


def ss(a, lo, hi):
    t = np.clip((a - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


class Cell:
    """Height in metres plus the three masks."""

    def __init__(self, seed):
        self.h, self.dark, self.bare, self.rust = (np.zeros((C, C), np.float32) for _ in range(4))
        self.r = np.random.default_rng(seed)

    def rect(self, x0, y0, x1, y1, r=.04):
        """Distance inside (+) / outside (-) of a rounded rectangle."""
        qx, qy = np.abs(xx - (x0 + x1) / 2) - (x1 - x0) / 2 + r, np.abs(yy - (y0 + y1) / 2) - (y1 - y0) / 2 + r
        return -(np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r)

    def groove(self, d, w=.022, depth=.02):
        g = 1 - ss(np.abs(d), w * .5, w * 1.1)
        self.h -= g * depth
        self.dark = np.maximum(self.dark, g)

    def panel(self, x0, y0, x1, y1, up=.02, r=.04, seam=True):
        d = self.rect(x0, y0, x1, y1, r)
        self.h += ss(d, 0, .02) * up
        if seam:
            self.groove(d + .012, .02)
        return d

    def line(self, x0, y0, x1, y1, w=.02):
        a, b = np.array([x0, y0]), np.array([x1, y1])
        L = np.hypot(*(b - a))
        t = np.clip(((xx - x0) * (x1 - x0) + (yy - y0) * (y1 - y0)) / L ** 2, 0, 1)
        self.groove(np.hypot(xx - x0 - t * (x1 - x0), yy - y0 - t * (y1 - y0)), w)

    def bolt(self, x, y, r=.028, up=.016):
        d = np.hypot(xx - x, yy - y)
        self.h += (1 - ss(d, r * .6, r)) * up
        self.dark = np.maximum(self.dark, (ss(d, r * .8, r) * (1 - ss(d, r, r * 1.7))) * .8)
        self.bare = np.maximum(self.bare, (1 - ss(d, r * .5, r)) * self.r.uniform(.2, .8))
        if self.r.random() < .3:
            self.rust = np.maximum(self.rust, 1 - ss(d, r, r * 2.4))

    def row(self, x0, y0, x1, y1, step=.25, r=.024):
        n = max(1, round(np.hypot(x1 - x0, y1 - y0) / step))
        for i in range(n + 1):
            self.bolt(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n, r)

    def vent(self, x0, y0, x1, y1, n=5):
        d = self.panel(x0, y0, x1, y1, .015)
        p = (y1 - y0 - .1) / n
        f = np.mod(yy - y0 - .05, p) / p
        s = ss(d, .04, .06)
        self.h += s * (f - .6) * .05
        self.dark = np.maximum(self.dark, s * (1 - ss(f, .05, .45)))
        self.rust = np.maximum(self.rust, (1 - ss(np.abs(d), 0, .05)) * .6)

    def hatch(self, x, y, w=.7, h=.9):
        self.panel(x, y, x + w, y + h, .025, .08)
        self.groove(self.rect(x + .07, y + .07, x + w - .07, y + h - .07, .06), .012, .008)
        for dy in (.18, h - .18):
            d = self.rect(x - .05, y + dy - .06, x + .05, y + dy + .06, .02)
            self.h += ss(d, 0, .015) * .035
            self.bare = np.maximum(self.bare, ss(d, 0, .02) * .5)
        d = self.rect(x + w - .24, y + h / 2 - .025, x + w - .08, y + h / 2 + .025, .02)
        self.h += ss(d, 0, .015) * .045
        self.bare = np.maximum(self.bare, ss(d, 0, .02) * .9)

    def recess(self, x0, y0, x1, y1, depth=.06):
        d = self.rect(x0, y0, x1, y1, .05)
        self.h -= ss(d, 0, .025) * depth
        self.dark = np.maximum(self.dark, ss(d, 0, .02) * .55 + (1 - ss(np.abs(d - .015), 0, .04)) * .4)

    def rim(self, a=.12):
        self.groove(self.rect(a, a, M - a, M - a, .03), .018, .012)

    def corners(self, a=.1, r=.03):
        for x in (a, M - a):
            for y in (a, M - a):
                self.bolt(x, y, r)


def cells():
    out = []
    for n, i in enumerate(KINDS):
        c = Cell(n)
        e = M - .1
        if i == 0:
            c.corners()
        elif i == 1:
            c.rim()
            c.corners(.2)
        elif i == 2:
            for a, b in (((.09, .09), (e, .09)), ((.09, e), (e, e)), ((.09, .09), (.09, e)), ((e, .09), (e, e))):
                c.row(*a, *b, .2, .02)
        elif i == 3:
            c.hatch(.35, .35)
            c.corners()
        elif i == 4:
            c.line(0, .8, 1.3, .8)
            c.line(1.3, .8, 1.3, 0)
            c.row(.12, .68, 1.18, .68, .21, .018)
            c.row(M - 1.2, e, e, e, .22, .02)
        elif i == 5:
            c.vent(.3, M - .95, 1.25, M - .3)
            c.corners()
        elif i == 6:
            c.rim(.16)
            c.recess(M - 1.0, .35, M - .35, .75)
            c.row(.09, .09, .09, e, .3, .02)
        elif i == 7:                                                     # a welded patch
            d = c.panel(.4, .5, 1.5, 1.3, .03, .1)
            c.h += (1 - ss(np.abs(d), .0, .03)) * .02 * (1 + np.sin((xx + yy) * 160)) * .5
            c.bare = np.maximum(c.bare, (1 - ss(np.abs(d), .01, .05)) * .5)
            c.rust = np.maximum(c.rust, 1 - ss(np.abs(d), 0, .07))
        elif i == 8:
            c.line(M - .7, 0, M - .7, M)
            c.row(M - .58, .12, M - .58, e, .3, .02)
            c.corners()
        elif i == 9:
            c.vent(M - .8, .35, M - .3, 1.55, 9)
            c.line(0, M - .5, M, M - .5)
        elif i == 10:                                                    # two ports side by side
            for x in (.45, .95):
                d = .17 - np.hypot(xx - x, yy - (M - .5))
                c.h += ss(d, 0, .02) * .035 - ss(d, .05, .07) * .06
                c.dark = np.maximum(c.dark, ss(d, .05, .07) * .8)
                c.bare = np.maximum(c.bare, ss(d, 0, .02) * (1 - ss(d, .04, .05)) * .7)
                c.rust = np.maximum(c.rust, (1 - ss(np.abs(d), 0, .04)) * .8)
            c.corners()
        elif i == 11:
            c.rim(.1)
            c.line(.1, 1.1, M - .1, 1.1)
            c.row(.2, .22, M - .2, .22, .4, .026)
        elif i == 12:
            c.line(.55, 0, .55, .75)
            c.line(.55, .75, 0, .75)
            c.line(M - .55, M, M - .55, M - .75)
            c.line(M - .55, M - .75, M, M - .75)
            c.corners(.13)
        elif i == 13:
            c.hatch(M - 1.15, M - 1.2, .75, .75)
            c.row(.09, .09, e, .09, .24, .02)
        elif i == 14:                                                    # raised strips
            for y in (.3, .55, .8):
                c.h += ss(c.rect(.3, y - .05, 1.6, y + .05, .04), 0, .02) * .03
                c.bare = np.maximum(c.bare, (1 - ss(np.abs(c.rect(.3, y - .05, 1.6, y + .05, .04) - .012), 0, .012)) * .5)
            c.corners()
        else:
            c.rim(.2)
            c.line(.2, .2, 0, 0)
            c.line(M - .2, M - .2, M, M)
        out.append(c)
    return out


def main():
    N = C * 4
    nor, msk = np.zeros((N, N, 3), np.float32), np.zeros((N, N, 3), np.float32)
    for i, c in enumerate(cells()):
        x, y = i % 4 * C, i // 4 * C
        gx, gy = np.gradient(c.h, axis=1) * PX, -np.gradient(c.h, axis=0) * PX
        n = np.stack([-gx, -gy, np.ones_like(gx)], -1)
        nor[y:y + C, x:x + C] = n / np.linalg.norm(n, axis=-1, keepdims=True) * .5 + .5
        msk[y:y + C, x:x + C] = np.stack([c.dark, c.bare, c.rust], -1)
    to8 = lambda a: Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8))      # noqa: E731
    os.makedirs(OUT, exist_ok=True)
    to8(nor).save(f"{OUT}/{OWN or 'IS_Detail'}_nor.png")
    to8(msk).save(f"{OUT}/{OWN or 'IS_Detail'}_msk.png")
    if OWN:
        return

    def scan(name, key):
        im = Image.open(glob.glob(f"{SRC}/{name}/*_{key}.jpg")[0]).convert("L").resize((N, N), Image.LANCZOS)
        return np.asarray(im, np.float32) / 255

    def cloud(seed, sx, sy):
        f = np.fft.rfft2(np.random.default_rng(seed).standard_normal((N, N)).astype(np.float32))
        fy, fx = np.fft.fftfreq(N)[:, None], np.fft.rfftfreq(N)[None]
        a = np.fft.irfft2(f * np.exp(-2 * np.pi ** 2 * ((fx * sx) ** 2 + (fy * sy) ** 2)), (N, N))
        return ((a - a.mean()) / a.std()).astype(np.float32)

    def leak(n):
        return scan(n, "Opacity" if glob.glob(f"{SRC}/{n}/*_Opacity.jpg") else "Color")

    runs = .30 + .16 * cloud(1, 3, 260) + .10 * cloud(2, 9, 330) + .16 * cloud(3, 34, 420) + .07 * cloud(4, 1.4, 160)
    runs = np.clip(ss(runs, .22, .95) + .35 * np.clip(leak("Leaking003") + np.roll(leak("Leaking008"), 700, 1), 0, 1), 0, 1)
    blot = sum(cloud(20 + k, 150 / 2.5 ** k, 150 / 2.5 ** k) * .64 ** k for k in range(6))
    chips = np.clip(ss(blot / blot.std() + .5 * cloud(40, 3, 3), 1.7, 2.2), 0, 1)
    scr = np.clip(ss(leak("Scratches003"), .35, .8) + ss(np.roll(leak("Scratches005"), 500, 0), .35, .8), 0, 1)
    to8(np.stack([runs, blot / blot.std() * .2 + .5, np.maximum(chips, scr * .6)], -1)).save(f"{OUT}/IS_Wear.png")
    print("IS_Detail, IS_Wear")


if __name__ == "__main__":
    main()
