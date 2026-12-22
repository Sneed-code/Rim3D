#!/usr/bin/env python3
"""Imperial ship: draws what its screens show, one 2048 x 2048 sheet (rows of 512 cells; `CELLS` names them).

    python3 tools/imperial/make_screens.py <out folder>

Everything is made here from numbers, no scan. Two blues, white for what matters, amber for a warning; the writing is made-up
strokes. The big cell is the round chart table: coast, streets and heights of a harbour city as the ship's sensors would see it.
"""
import math
import os
import random
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

N, C, Q = 2048, 512, 2                                                   # sheet, small cell, drawn this many times finer
CELLS = ["coast", "orbit", "radar", "ship", "guns", "reactor", "log", "waves", "stars", "hull", "faces", "alarm"]
DIM, BLUE, PALE, WHITE, AMBER, RED = (14, 60, 82), (38, 140, 178), (110, 205, 232), (215, 245, 252), (255, 170, 60), (255, 80, 50)
rng = random.Random(7)


def noise(n, seed, f):
    """Smooth hills, 0 to 1."""
    r, out, amp = np.random.default_rng(seed), np.zeros((n, n), np.float32), 1.0
    for _ in range(6):
        g = Image.fromarray(r.random((f + 1, f + 1)).astype(np.float32)).resize((n, n), Image.BICUBIC)
        out += np.asarray(g) * amp
        amp *= .52
        f *= 2
    return (out - out.min()) / (out.max() - out.min())


class Cell:
    def __init__(self, n=C):
        self.n = n * Q
        self.im = Image.new("RGB", (self.n, self.n), (3, 13, 19))
        self.d = ImageDraw.Draw(self.im)

    def line(self, p, c=BLUE, w=1):
        self.d.line([(x * Q, y * Q) for x, y in p], fill=c, width=max(1, round(w * Q)), joint="curve")

    def box(self, x, y, w, h, c=None, o=None, t=1):
        self.d.rectangle((x * Q, y * Q, (x + w) * Q, (y + h) * Q), fill=c, outline=o, width=round(t * Q))

    def ring(self, x, y, r, c=BLUE, w=1, a=0, b=360, ry=None):
        ry = r if ry is None else ry
        self.d.arc(((x - r) * Q, (y - ry) * Q, (x + r) * Q, (y + ry) * Q), a, b, fill=c, width=max(1, round(w * Q)))

    def dot(self, x, y, r, c=WHITE):
        self.d.ellipse(((x - r) * Q, (y - r) * Q, (x + r) * Q, (y + r) * Q), fill=c)

    def text(self, x, y, w, h=8, c=PALE, dens=.85):
        """A line of made-up writing: short strokes in groups."""
        e = x + w
        while x < e - h * .5:
            for _ in range(rng.randint(2, 7)):
                if x > e - h * .5:
                    break
                g, k = h * .55, rng.randrange(6)
                if k in (0, 1, 4):
                    self.line([(x, y), (x, y + h)], c, 1.2)
                if k in (0, 2, 5):
                    self.line([(x, y), (x + g, y)], c, 1.2)
                if k in (1, 2, 3):
                    self.line([(x, y + h / 2), (x + g, y + h / 2)], c, 1.2)
                if k in (3, 4, 5):
                    self.line([(x + g, y), (x + g, y + h)], c, 1.2)
                if k in (1, 5):
                    self.line([(x, y + h), (x + g, y + h)], c, 1.2)
                x += h * .85
            x += h * (.7 if rng.random() < dens else 2.5)

    def frame(self, title=True):
        n = self.n / Q
        self.box(8, 8, n - 16, n - 16, None, DIM, 1.5)
        for x, y, a, b in ((8, 8, 1, 1), (n - 8, 8, -1, 1), (8, n - 8, 1, -1), (n - 8, n - 8, -1, -1)):
            self.line([(x + 26 * a, y), (x, y), (x, y + 26 * b)], PALE, 3)
        if title:
            self.box(20, 20, n - 40, 24, (8, 40, 56))
            self.text(28, 26, n * .42, 12, WHITE, 1)
            self.text(n - 130, 28, 96, 9, PALE)

    def done(self, n):
        im = self.im.resize((n, n), Image.LANCZOS)
        a = np.asarray(im, np.float32)
        glow = np.asarray(im.filter(ImageFilter.GaussianBlur(5)), np.float32)
        a = a + glow * .45
        a[::3] *= .84                                                    # fine rows of the panel
        return np.clip(a, 0, 255).astype(np.uint8)


def coast():
    c = Cell()
    h = noise(c.n, 3, 4)
    a = np.asarray(c.im, np.float32).copy()
    land = h > .5
    a[land] = (9, 40, 54)
    for k in np.arange(.5, .95, .05):
        e = np.abs(h - k) < (.0035 if k > .51 else .006)
        a[e] = PALE if k < .51 else BLUE
    c.im = Image.fromarray(a.astype(np.uint8))
    c.d = ImageDraw.Draw(c.im)
    for i in range(1, 8):
        c.line([(i * 64, 50), (i * 64, 500)], DIM, .7)
        c.line([(10, i * 64), (502, i * 64)], DIM, .7)
    for _ in range(9):
        x, y = rng.randint(60, 440), rng.randint(90, 460)
        c.ring(x, y, 7, WHITE, 1.6)
        c.line([(x + 6, y - 6), (x + 22, y - 20), (x + 62, y - 20)], PALE, 1)
        c.text(x + 26, y - 32, 40, 7)
    c.frame()
    return c


def orbit():
    c = Cell()
    x, y = 256, 280
    for i in range(9):
        c.ring(x, y, 92 * math.cos(math.asin(min(1, abs(i - 4) / 4.6))), BLUE if i % 2 else DIM, 1, 0, 360, None)
    for i in range(1, 6):
        c.ring(x, y, 92 * i / 5.0, DIM, 1, 0, 360, 92)
    c.ring(x, y, 92, PALE, 2.5)
    for r, ry, m in ((150, 52, 20), (196, 96, 200), (228, 160, 300)):
        c.ring(x, y, r, PALE if r == 196 else BLUE, 2 if r == 196 else 1.2, 0, 360, ry)
        t = math.radians(m)
        px, py = x + r * math.cos(t), y + ry * math.sin(t)
        c.dot(px, py, 6, AMBER if r == 196 else WHITE)
        c.text(px - 30, py + 12, 60, 8)
    for i in range(5):
        c.text(24, 60 + i * 15, 90, 8)
    c.frame()
    return c


def radar():
    c = Cell()
    x, y = 256, 284
    a = np.asarray(c.im, np.float32).copy()
    yy, xx = np.mgrid[0:c.n, 0:c.n] / Q
    ang, r = np.arctan2(yy - y, xx - x), np.hypot(xx - x, yy - y)
    sweep = np.clip(1 - ((-.7 - ang) % math.tau) / 1.5, 0, 1) * (r < 204)
    a += sweep[..., None] * np.array((18, 90, 115))
    c.im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    c.d = ImageDraw.Draw(c.im)
    for k in range(1, 5):
        c.ring(x, y, 51 * k, BLUE if k < 4 else PALE, 1.4)
    for i in range(72):
        t, q = math.tau * i / 72, 196 if i % 6 else 186
        c.line([(x + q * math.cos(t), y + q * math.sin(t)), (x + 204 * math.cos(t), y + 204 * math.sin(t))], PALE, 1)
    c.line([(52, y), (460, y)], DIM)
    c.line([(x, 80), (x, 488)], DIM)
    for _ in range(13):
        t, q = rng.uniform(0, 6.3), rng.uniform(30, 190)
        c.dot(x + q * math.cos(t), y + q * math.sin(t), rng.choice((3, 3, 5)), rng.choice((WHITE, PALE, AMBER)))
    c.frame()
    return c


def side(c, x, y, s, col):
    """The ship itself from the side, bow left."""
    P = [(0, .10), (.05, .02), (.17, 0), (.30, 0), (.36, -.06), (.42, -.06), (.44, -.15), (.52, -.16), (.53, -.25), (.60, -.26), (.61, -.16), (.68, -.12), (.80, -.10), (.94, -.10),
         (1, -.06), (1, .07), (.94, .11), (.80, .12), (.66, .20), (.62, .20), (.55, .12), (.17, .12), (.06, .15)]
    P = [(x + a * s, y + b * s) for a, b in P]
    c.line([*P, P[0]], col, 2)
    for i in range(1, 24):
        c.line([(x + s * i / 24, y + s * .02), (x + s * i / 24, y + s * .10)], BLUE, 1)


def ship_():
    c = Cell()
    side(c, 36, 180, 440, WHITE)
    c.line([(30, 246), (482, 246)], DIM)
    for i in range(14):
        x = 40 + i * 31
        v = rng.uniform(.3, 1)
        c.box(x, 300 + 90 * (1 - v), 20, 90 * v, AMBER if i == 9 else BLUE)
        c.box(x, 300, 20, 90, None, DIM)
        c.text(x, 398, 22, 7)
    for i in range(5):
        c.text(40, 424 + i * 14, rng.randint(160, 420), 8, PALE if i else WHITE)
    c.frame()
    return c


def guns():
    c = Cell()
    for i in range(12):
        x, y = 62 + (i % 4) * 118, 112 + i // 4 * 140
        on = i not in (5, 10)
        c.ring(x + 16, y, 44, BLUE, 1.4, 150, 390)
        c.ring(x + 16, y, 44, PALE if on else RED, 5, 150, 150 + 240 * (rng.uniform(.5, 1) if on else .14))
        t = rng.uniform(-.8, .8)
        c.line([(x + 16, y), (x + 16 + 34 * math.sin(t), y - 34 * math.cos(t))], WHITE, 2.4)
        c.dot(x + 16, y, 5)
        c.text(x - 16, y + 50, 64, 8, PALE if on else AMBER)
    c.frame()
    return c


def reactor():
    c = Cell()
    for k in range(4):
        x = 48 + k * 112
        c.box(x, 76, 76, 250, (6, 30, 42), BLUE)
        v = rng.uniform(.45, .9)
        for i in range(24):
            on = i / 24 < v
            c.box(x + 6, 316 - i * 10, 64, 6, (PALE if i < 19 else AMBER) if on else (9, 34, 46))
        c.text(x, 338, 76, 9)
    P = [(30 + i * 4.5, 430 + 30 * math.sin(i * .21) * math.exp(-((i - 60) / 34) ** 2) + rng.uniform(-3, 3)) for i in range(101)]
    c.line(P, WHITE, 1.6)
    for i in range(5):
        c.line([(30, 380 + i * 25), (482, 380 + i * 25)], DIM)
    c.frame()
    return c


def log():
    c = Cell()
    for i in range(27):
        y = 58 + i * 16
        c.text(28, y, 58, 8, BLUE)
        c.text(100, y, rng.randint(120, 370), 8, rng.choice((PALE, PALE, PALE, WHITE, AMBER)) if i % 5 else WHITE, .8)
    c.box(24, 470, 464, 20, (10, 62, 84))
    c.frame()
    return c


def waves():
    c = Cell()
    for k in range(5):
        y = 96 + k * 84
        c.line([(24, y), (488, y)], DIM)
        f, p, a = rng.uniform(.03, .12), rng.uniform(0, 6), rng.uniform(12, 32)
        c.line([(24 + i, y + a * math.sin(i * f + p) * math.sin(i * f * .23 + k) + rng.uniform(-2, 2)) for i in range(0, 464, 2)], (WHITE, PALE, BLUE, PALE, AMBER)[k], 1.8)
        c.text(28, y - 36, 70, 7)
    c.frame()
    return c


def stars():
    c = Cell()
    for _ in range(420):
        x, y = rng.uniform(14, 498), rng.uniform(50, 498)
        c.dot(x, y, rng.choice((.6, .6, .9, 1.4)), rng.choice((BLUE, PALE, WHITE)))
    P = [(70, 430), (150, 350), (190, 250), (300, 230), (352, 140), (440, 110)]
    c.line(P, AMBER, 2)
    for i, (x, y) in enumerate(P):
        c.ring(x, y, 9 if i else 14, WHITE, 1.8)
        c.text(x + 14, y + 8, 52, 8)
    for r in (60, 120, 180):
        c.ring(70, 430, r, DIM, 1)
    c.frame()
    return c


def hull():
    c = Cell()
    for r in range(8):
        for q in range(16):
            v = rng.random()
            c.box(34 + q * 28, 66 + r * 30, 24, 26, (12, 72, 96) if v < .75 else ((38, 140, 178) if v < .95 else AMBER))
    side(c, 60, 400, 390, PALE)
    c.frame()
    return c


def faces():
    """Crew on duty: head and shoulders in squares, no face to know anybody by."""
    c = Cell()
    for i in range(9):
        x, y = 30 + i % 3 * 156, 58 + i // 3 * 148
        c.box(x, y, 140, 134, (6, 32, 44), BLUE)
        c.d.ellipse(((x + 48) * Q, (y + 18) * Q, (x + 92) * Q, (y + 74) * Q), fill=(28, 104, 132))
        c.d.pieslice(((x + 24) * Q, (y + 76) * Q, (x + 116) * Q, (y + 156) * Q), 180, 360, fill=(28, 104, 132))
        c.text(x + 8, y + 120, 90, 7, WHITE)
        c.dot(x + 126, y + 14, 5, PALE if i != 4 else AMBER)
    c.frame()
    return c


def alarm():
    c = Cell()
    c.box(40, 70, 432, 110, (60, 24, 6), AMBER, 3)
    c.text(70, 96, 370, 26, AMBER, 1)
    c.text(70, 142, 330, 14, WHITE)
    for i in range(12):
        y = 206 + i * 23
        v = rng.uniform(.1, 1)
        c.text(40, y, 110, 9)
        c.box(170, y - 2, 290, 12, None, DIM)
        c.box(170, y - 2, 290 * v, 12, RED if v > .92 else BLUE)
    c.frame(False)
    return c


def table():
    """1024 px: the harbour city under the ship, seen from above, in a disc."""
    c = Cell(1024)
    n = c.n
    h = noise(n, 12, 3)
    yy, xx = np.mgrid[0:n, 0:n] / n
    shore = xx * .55 + yy * .62 + (h - .5) * .30
    land = shore > .55
    a = np.zeros((n, n, 3), np.float32) + np.array((3, 15, 24))
    for k in range(9):                                                   # depth lines in the bay
        a[np.abs(shore - (.52 - k * .05)) < .0012] = (12, 58, 80)
    a[land] = (6, 26, 36)
    a[np.abs(shore - .55) < .0035] = WHITE
    c.im = Image.fromarray(a.astype(np.uint8))
    c.d = ImageDraw.Draw(c.im)
    r2 = np.random.default_rng(5)
    t = math.radians(-42)
    ca, sa = math.cos(t), math.sin(t)
    for i in range(-46, 47):                                              # blocks of houses along the shore, taller ones brighter
        for j in range(-46, 47):
            u, v = i * 17 + (i // 5) * 9, j * 13 + (j // 6) * 10
            x, y = 512 + u * ca - v * sa, 512 + u * sa + v * ca
            if not (8 < x < 1016 and 8 < y < 1016) or shore[int(y * Q), int(x * Q)] < .572 or r2.random() < .13:
                continue
            tall = np.exp(-((x - 640) ** 2 + (y - 560) ** 2) / 36000) + r2.random() * .3
            col = tuple(int(q) for q in np.array((10, 58, 78)) + np.array((95, 150, 150)) * min(1, tall) ** 2)
            w, e = 6.6, 4.6
            c.d.polygon([((x + (p * w * ca - q * e * sa)) * Q, (y + (p * w * sa + q * e * ca)) * Q) for p, q in ((-1, -1), (1, -1), (1, 1), (-1, 1))], fill=col)
    for r in (120, 240, 360, 470):
        c.ring(512, 512, r, BLUE, 1.6)
        for i in range(24):
            b = math.tau * i / 24
            c.line([(512 + (r - 7) * math.cos(b), 512 + (r - 7) * math.sin(b)), (512 + r * math.cos(b), 512 + r * math.sin(b))], PALE, 1.6)
    c.line([(150, 250), (380, 390), (512, 512), (700, 600), (930, 610)], AMBER, 3)
    for x, y in ((380, 390), (700, 600), (612, 330), (330, 700), (800, 760), (240, 420)):
        c.ring(x, y, 15, WHITE, 2.6)
        c.line([(x + 12, y - 12), (x + 40, y - 40), (x + 130, y - 40)], PALE, 1.6)
        c.text(x + 46, y - 58, 88, 11, WHITE)
    s = 74                                                                # the ship over it
    c.line([(512 - s, 512 - s * .4), (512 + s, 512 + s * .4)], WHITE, 9)
    c.ring(512, 512, 92, AMBER, 2.4)
    return c


def main():
    out = np.zeros((N, N, 3), np.uint8)
    make = dict(coast=coast, orbit=orbit, radar=radar, ship=ship_, guns=guns, reactor=reactor, log=log, waves=waves, stars=stars, hull=hull, faces=faces, alarm=alarm)
    for name in CELLS:
        x, y = place(name)
        out[y:y + C, x:x + C] = make[name]().done(C)
    out[1024:, 1024:] = table().done(1024)
    os.makedirs(sys.argv[1], exist_ok=True)
    Image.fromarray(out).save(f"{sys.argv[1]}/IS_Display.png")


def place(name):
    """Upper left corner of a cell in pixels: eight in the two upper rows, four below them on the left."""
    i = CELLS.index(name)
    return (i % 4 * C, i // 4 * C) if i < 8 else ((i - 8) % 2 * C, 1024 + (i - 8) // 2 * C)


if __name__ == "__main__":
    main()
