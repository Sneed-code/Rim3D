"""The Concord's emblem, one drawing for everything imperial (sneed 2026-12-23: ornate, detailed, ancient, the same everywhere).

    python3 emblem.py <sheets> <out>      (sheets: what make_sheets.py wrote; <out> gets IS_Emblem_*, IS_EmblemCloth_*, the meshes, flat pictures)

A star of four long arms in an open orbit ring with one small world on it, worked like an old astronomer's instrument: script and pearls on the
ring, a circle of degrees, scrollwork between, flame rays behind the arms, a rosette with a dark stone in the middle. It is drawn as a height in
units of the ring's outer radius, x right, y up; colour, bumps, meshes and flat signs all come from that one height, so they always agree.
kind "free": the emblem by itself, open between its parts. kind "medal": the same on an engraved disc with a script border (floors, walls, coins)."""
import math
import os
import random
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy import ndimage as nd

HALF = 1.80                                                                             # the drawing runs from -HALF to HALF both ways
GOLD, BRONZE, DARK, STONE = 0, 1, 2, 3
OPEN = math.radians(32)                                                                 # half the ring's gap, round straight down
WORLD = math.radians(40)
ARMS = ((90, 1.30, .205), (0, .80, .170), (180, .80, .170), (270, 1.55, .205))          # direction, length, half width at the root


def dome(mask, bev):
    """Height 0..1 of a shape with rounded edges, bev pixels wide."""
    d = np.clip(nd.distance_transform_edt(mask) / bev, 0, 1)
    return np.sqrt(1 - (1 - d) ** 2)


class Strip:
    """A straight frieze drawn flat, to be bent round a circle: w runs along, h from the inner edge outwards."""
    def __init__(self, w, h):
        self.im = Image.new("L", (w, h), 0)
        self.d = ImageDraw.Draw(self.im)

    def line(self, P, w):
        self.d.line([tuple(p) for p in P], fill=255, width=round(w), joint="curve")
        for x, y in (P[0], P[-1]):
            self.d.ellipse([x - w / 2, y - w / 2, x + w / 2, y + w / 2], fill=255)

    def height(self, bev):
        return dome(np.asarray(self.im) > 127, bev)


def script(n, seed=7, h=128):
    """The Concord's writing: upright strokes with hooks, bars and rings, one sign after the other, none alike twice in a row."""
    rng, u = random.Random(seed), 96
    s = Strip(n * u, h)
    lo, hi, last = h * .16, h * .84, -1
    for i in range(n):
        x = i * u
        q = rng.choice([k for k in range(9) if k != last])
        last = q
        a, b, m, w = x + u * .22, x + u * .78, x + u * .5, 11
        if q == 0:
            s.line([(a, lo), (a, hi)], w)
            s.line([(a, hi), (b, hi), (b, h * .55)], w)
        elif q == 1:
            s.line([(m, lo), (m, hi)], w)
            s.line([(a, h * .62), (b, h * .62)], w)
            s.line([(a, h * .36), (b, h * .36)], w)
        elif q == 2:
            s.d.ellipse([a, h * .44, b, h * .44 + (b - a)], outline=255, width=w)
            s.line([(m, lo), (m, h * .42)], w)
        elif q == 3:
            s.line([(a, lo), (b, h * .5), (a, hi)], w)
            s.d.ellipse([b - 9, hi - 14, b + 9, hi + 4], fill=255)
        elif q == 4:
            s.line([(a, lo), (a, h * .60)], w)
            s.d.arc([a - 5, h * .28, b + 5, hi + 5], 0, 180, fill=255, width=w)
            s.d.ellipse([b - 14, lo, b + 6, lo + 20], fill=255)
        elif q == 5:
            s.line([(a, lo), (m, h * .52), (b, lo)], w)
            s.line([(m, h * .52), (m, hi)], w)
            s.line([(a + 6, hi), (b - 6, hi)], w)
        elif q == 6:
            s.d.arc([a, lo - 4, b + 22, hi + 4], 70, 290, fill=255, width=w)
            s.d.ellipse([m + 2, h * .43, m + 21, h * .43 + 19], fill=255)
        elif q == 7:
            s.line([(m, lo), (m, hi)], w)
            s.d.arc([a - 8, h * .1, b + 8, h * .72], 0, 180, fill=255, width=w)
        else:
            s.d.arc([a - 4, lo, b + 4, h * .60], 180, 360, fill=255, width=w)
            s.d.arc([a - 4, h * .42, b + 4, hi + 12], 180, 360, fill=255, width=w)
            s.line([(m, h * .66), (m, hi)], w)
    return s.height(5)


def scrolls(n, h=256):
    """Running scrollwork: a waving stem, a curl in every bend, leaves where they part. n bends."""
    u = 340
    s = Strip(n * u, h)
    for i in range(-1, n + 1):
        up = 1 if i % 2 else -1
        x0, mid = i * u, h / 2
        s.line([(x0 + u * t / 24, mid - up * math.sin(math.pi * t / 24) * h * .30) for t in range(25)], 24)
        c, a0 = (x0 + u * .52, mid + up * h * .10), -up * math.pi * .5
        P = []
        for t in range(60):
            q = t / 59
            r = h * (.335 * (1 - q) ** .85 + .035)
            a = a0 + up * q * math.tau * 1.55
            P.append((c[0] + r * 1.12 * math.cos(a), c[1] + r * math.sin(a)))
        for j in range(len(P) - 1):
            s.line(P[j:j + 2], 25 - 11 * j / 60)
        s.d.ellipse([P[-1][0] - 19, P[-1][1] - 19, P[-1][0] + 19, P[-1][1] + 19], fill=255)
        for t, d, L in ((.06, .55, 84), (.94, 2.55, 84), (.18, 1.15, 62), (.82, 1.95, 62), (.32, .70, 46)):
            p = (x0 + u * t, mid - up * math.sin(math.pi * t) * h * .30)
            v = (math.cos(d), -up * math.sin(d) * .8)
            Q = [(p[0] + v[0] * L * k / 8 - v[1] * 9 * math.sin(math.pi * k / 8), p[1] + v[1] * L * k / 8 + v[0] * 9 * math.sin(math.pi * k / 8)) for k in range(9)]
            for j in range(8):
                s.line(Q[j:j + 2], 8 + 24 * math.sin(math.pi * min(1, (j + 1.2) / 8.4)))
    return s.height(12)


class Drawing:
    def __init__(self, n):
        self.n = n
        q = (np.arange(n, dtype=np.float32) + .5) / n * 2 - 1
        self.x, self.y = np.meshgrid(q * HALF, -q * HALF)
        self.r = np.hypot(self.x, self.y)
        self.a = np.arctan2(self.y, self.x)
        self.h = np.full((n, n), -1, np.float32)                                        # -1: nothing here
        self.m = np.zeros((n, n), np.uint8)

    def lay(self, mask, h, mat, over=True):
        """Puts a layer down: over what is there, or only where it is higher."""
        ok = mask if over else mask & (h > self.h)
        self.h[ok] = np.broadcast_to(h, self.h.shape)[ok]
        self.m[ok] = mat

    def bend(self, strip, r0, r1, turns=1.0, start=0.0):
        """A frieze round the ring from radius r0 to r1, repeated `turns` times."""
        H, W = strip.shape
        u = ((self.a - start) / math.tau * turns) % 1.0 * W
        v = np.clip((self.r - r0) / (r1 - r0), 0, 1) * (H - 1)
        return nd.map_coordinates(strip, [v, u], order=1, mode="grid-wrap") * ((self.r > r0) & (self.r < r1))

    def pearls(self, r, n, size, base, mat=GOLD, where=None, shift=0.0):
        a = (np.round((self.a - shift) / math.tau * n) / n) * math.tau + shift
        d = np.hypot(self.x - r * np.cos(a), self.y - r * np.sin(a)) / size
        ok = (d < 1) & (where if where is not None else True)
        self.lay(ok, base + size * .9 * np.sqrt(np.clip(1 - d * d, 0, 1)), mat, False)

    def tube(self, r, w, base, mat=GOLD, twist=0, where=None, up=1.0):
        """A round moulding at radius r, half width w; twist: strands of rope round the ring."""
        d = np.abs(self.r - r) / w
        ok = (d < 1) & (where if where is not None else True)
        h = np.sqrt(np.clip(1 - d * d, 0, 1)) * w * up
        if twist:
            h = h * (.62 + .38 * np.abs(np.sin(self.a * twist / 2 + (self.r - r) / w * 1.1)))
        self.lay(ok, base + h, mat, False)

    def arm(self, deg, L, b, base, rise, mat=GOLD, wave=0.0, chase=True):
        """One tapering arm: hollow faces up to a sharp ridge, a line cut along its edge, feathered chasing on the faces."""
        c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
        t, q = (self.x * c + self.y * s) / L, -self.x * s + self.y * c
        k = np.clip(1 - t, 0, 1)
        if wave:
            q = q - wave * np.sin(t * math.tau * 1.25) * t
        w = b * (.80 * k ** 1.45 + .20 * k)
        e = np.abs(q) / np.maximum(w, 1e-5)
        ok = (t > 0) & (t < 1) & (e < 1)
        f = np.clip(1 - e, 0, 1)
        h = base + rise * (.30 * np.clip(f / .16, 0, 1) + .70 * f ** 1.3) * (.35 + .65 * k ** .5)
        if chase:
            wide = np.clip((w - .022) / .05, 0, 1)
            h = h - rise * .16 * np.exp(-((e - .74) / .05) ** 2) * wide
            v = (t * L * 21 + e * 1.5) % 1.0
            h = h - rise * .10 * np.exp(-((v - .5) / .13) ** 2) * wide * np.clip((.62 - e) / .1, 0, 1) * np.clip((e - .10) / .08, 0, 1)
        self.lay(ok, h, mat, False)


def draw(n=2048, kind="free"):
    """Height (r = 1; -1 where there is nothing) and what each spot is made of."""
    D = Drawing(n)
    r, a = D.r, D.a
    px = n / (2 * HALF)
    medal = kind == "medal"
    gap = np.abs(((a + math.pi / 2 + math.pi) % math.tau) - math.pi)                     # angle away from straight down
    ring = gap > OPEN
    if medal:
        ray = (a / math.tau * 180) % 1.0
        D.lay(r < 1.72, .010 - .008 * np.exp(-((ray - .5) / .16) ** 2) * np.clip(r / .6 - .3, 0, 1), BRONZE)
        D.lay((r > 1.375) & (r < 1.72), .050, BRONZE)                                   # border: script between two ropes
        D.lay((r > 1.435) & (r < 1.625), .022, DARK)
        s = D.bend(script(72, 11), 1.45, 1.61)
        D.lay(s > 0, .022 + .034 * s, GOLD, False)
        D.tube(1.405, .030, .048, GOLD, 220)
        D.tube(1.672, .048, .040, GOLD, 180)
        for i in range(8):                                                               # studs over the border
            t = math.radians(22.5 + 45 * i)
            d = np.hypot(D.x - 1.53 * math.cos(t), D.y - 1.53 * math.sin(t))
            q = np.arctan2(D.y - 1.53 * math.sin(t), D.x - 1.53 * math.cos(t))
            D.lay(d < .105, .050, BRONZE)
            pet = .092 * (.80 + .20 * np.abs(np.cos(q * 4)))
            D.lay(d < pet, .055 + .035 * np.sqrt(np.clip(1 - (d / pet) ** 2, 0, 1)) * (.75 + .25 * np.abs(np.cos(q * 4))), GOLD)
            D.lay(d < .036, .080 + .030 * np.sqrt(np.clip(1 - (d / .036) ** 2, 0, 1)), GOLD, False)
        s = D.bend(scrolls(18), 1.075, 1.355, 1, -math.pi / 2)
        D.lay(s > 0, .010 + .048 * s, GOLD, False)

    # scrollwork between the degrees and the ring
    s = D.bend(scrolls(12), .585, .835, 1, -math.pi / 2)
    D.lay(s > 0, .012 + .050 * s, BRONZE, False)
    # circle of degrees: a flat band with cut lines, an edge each side
    D.lay((r > .505) & (r < .600), .050, BRONZE)
    tick = np.abs(((a / math.tau * 72) % 1.0) - .5)
    big = np.abs(((a / math.tau * 12) % 1.0) - .5)
    D.lay((r > .520) & (r < .586) & (np.abs(tick - .5) < .10) & ((r > .553) | (np.abs(big - .5) < .03)), .034, DARK)
    D.tube(.507, .012, .046)
    D.tube(.598, .014, .046)

    # the orbit ring: rope inside, script in a sunk band, pearls outside
    D.lay(ring & (r > .815) & (r < 1.0), .085, GOLD)
    D.lay(ring & (r > .868) & (r < .958) & (gap > OPEN + .035), .058, DARK)
    s = D.bend(script(60, 3), .873, .953, 1, -math.pi / 2)
    D.lay(ring & (s > 0) & (gap > OPEN + .055), .058 + .034 * s, GOLD, False)
    D.tube(.838, .024, .080, GOLD, 150, ring)
    D.pearls(.985, 132, .021, .082, GOLD, ring)
    for sgn in (-1, 1):                                                                  # each end of the ring curls outwards, a leaf behind it
        t0 = -math.pi / 2 + sgn * OPEN
        im = Image.new("L", (n, n), 0)
        d = ImageDraw.Draw(im)
        q, t, P = [.908 * math.cos(t0), .908 * math.sin(t0)], t0 - sgn * math.pi / 2, []
        for i in range(90):
            f = i / 89
            P.append(((q[0] + HALF) * px, (HALF - q[1]) * px, (.040 * (1 - f) ** 1.1 + .017) * px))
            q[0] += .0104 * (1 - .55 * f) * math.cos(t)
            q[1] += .0104 * (1 - .55 * f) * math.sin(t)
            t += sgn * (.004 + .165 * f ** 1.15)
        for i in range(89):
            x, y, w = P[i]
            d.line([(x, y), P[i + 1][:2]], fill=255, width=round(2 * w))
            d.ellipse([x - w, y - w, x + w, y + w], fill=255)
        x, y, _ = P[-1]
        d.ellipse([x - .036 * px, y - .036 * px, x + .036 * px, y + .036 * px], fill=255)
        s = dome(np.asarray(im.filter(ImageFilter.GaussianBlur(3))) > 127, .040 * px)
        D.lay(s > 0, .062 + .062 * s, GOLD, False)
        e = np.abs(gap - OPEN) * r / .020
        side = (D.x > 0) == (sgn > 0)
        D.lay(side & (e < 1) & (r > .795) & (r < 1.022), .125 + .020 * np.sqrt(np.clip(1 - e * e, 0, 1)), GOLD, False)

    # behind the arms: needles with a pearl, then flame rays
    for i in range(8):
        t = 22.5 + 45 * i
        D.arm(t, .50, .035, .050, .040, BRONZE, chase=False)
        d = np.hypot(D.x - .47 * math.cos(math.radians(t)), D.y - .47 * math.sin(math.radians(t))) / .026
        D.lay(d < 1, .060 + .030 * np.sqrt(np.clip(1 - d * d, 0, 1)), GOLD, False)
    for i in range(4):
        for s, L in ((0, .74), (-13, .52), (13, .52)):
            D.arm(45 + 90 * i + s, L, .080 if s == 0 else .052, .060, .065, GOLD, .035 if s >= 0 else -.035, s == 0)
    for deg, L, b in ARMS:
        D.arm(deg, L, b, .085, .150)
    for deg in (90, 270):                                                                # a stud where an arm crosses the ring
        x, y = D.x, D.y - .908 * math.sin(math.radians(deg))
        d = (np.abs(x) / .085 + np.abs(y) / .125)
        D.lay(d < 1, .135 + .075 * np.clip(1 - d, 0, 1) ** .7, GOLD, False)

    # rosette: two rounds of petals, pearls, the dark stone
    for k, R, w, z in ((16, .235, .5, .120), (16, .185, 0, .150)):
        p = np.abs(np.cos((a * k + w * math.tau) / 2))
        e = R * (.74 + .26 * p ** .6)
        f = np.clip(1 - (r / e) ** 6, 0, 1)
        D.lay(r < e, z + .034 * p ** .5 * np.sqrt(f) + .02 * (r / R), GOLD if w else BRONZE)
    D.lay(r < .128, .175, GOLD)
    D.pearls(.112, 24, .0135, .172)
    D.lay(r < .092, .165 + .070 * np.sqrt(np.clip(1 - (r / .092) ** 2, 0, 1)), STONE)

    # the world on the ring, in a cradle, with a band of its own
    c = (.915 * math.cos(WORLD), .915 * math.sin(WORLD))
    x, y = D.x - c[0], D.y - c[1]
    d = np.hypot(x, y)
    D.lay(d < .182, .085, BRONZE)
    e = np.abs(d - .168) / .016
    D.lay(e < 1, .085 + .022 * np.sqrt(np.clip(1 - e * e, 0, 1)) * (.65 + .35 * np.abs(np.sin(np.arctan2(y, x) * 18))), GOLD)
    R = .140
    ball = np.sqrt(np.clip(1 - (d / R) ** 2, 0, 1))
    u, v = (x * math.cos(.5) + y * math.sin(.5)) / R, (-x * math.sin(.5) + y * math.cos(.5)) / R
    lat = v / np.maximum(np.sqrt(np.clip(1 - u * u * .0 - 0, .01, 1)), .01)
    cut = sum(np.exp(-((lat - q + .10 * (1 - u * u)) / .035) ** 2) for q in (-.55, -.18, .22, .60))
    D.lay(d < R, .085 + .120 * ball - .010 * cut * (ball > .15), GOLD)
    e = np.abs(v + .10 * np.sqrt(np.clip(1 - (u / 1.28) ** 2, 0, 1)) - .04) / .085
    ok = (np.abs(u) < 1.28) & (e < 1)
    D.lay(ok, .120 + .110 * np.sqrt(np.clip(1 - (u / 1.28) ** 2, 0, 1)) + .008 * np.sqrt(np.clip(1 - e * e, 0, 1)), GOLD, False)

    mask = D.h > -.5
    if not medal:                                                                        # specks and hairlines would break off: close them
        lab, k = nd.label(mask)
        size = nd.sum(mask, lab, range(1, k + 1))
        for i, q in enumerate(size):
            if q < .002 * n * n:
                D.h[lab == i + 1] = -1
    return D.h, D.m


def shade(h, m, n=700, light=(-.45, .55, .70)):
    """A quick look without Blender."""
    q = np.where(h < -.5, -.03, h) * h.shape[0] / (2 * HALF)
    gy, gx = np.gradient(nd.gaussian_filter(q, .7))
    N = np.stack([-gx, gy, np.ones_like(q)], -1)
    N /= np.linalg.norm(N, axis=-1, keepdims=True)
    L = np.array(light) / np.linalg.norm(light)
    dif = np.clip(N @ L, 0, 1)
    H = L + np.array([0, 0, 1])
    spec = np.clip(N @ (H / np.linalg.norm(H)), 0, 1) ** 26
    occ = np.clip(1 + (q - nd.gaussian_filter(q, 9)) * .055, .25, 1.15)
    C = np.array([(.80, .58, .25), (.46, .31, .15), (.07, .06, .06), (.20, .03, .05)])[m]
    o = C * (.18 + .75 * dif)[..., None] * occ[..., None] + spec[..., None] * C * .9
    o[h < -.5] = (.13, .13, .14)
    return Image.fromarray((np.clip(o, 0, 1) ** (1 / 2.2) * 255).astype(np.uint8)).resize((n, n), Image.LANCZOS)


def blur(q, s):
    return nd.gaussian_filter(q, s, mode="nearest")


def sheets(tex, out, kind, n=2048):
    """Colour, occlusion/roughness/metal and bumps, from the ship's own gold and bronze scans, old in the way metal gets old:
    brown in every hollow, a breath of green in the lowest, bright where hands and boots reach. Also the woven one, for cloth."""
    h, m = draw(n, kind)
    ink = h > -.5
    q = np.where(ink, h, 0.0)
    px = n / (2 * HALF)
    rng = np.random.default_rng(5)
    load = lambda t, k: np.asarray(Image.open(f"{tex}/{t}_{k}.jpg").convert("RGB").resize((n, n)), np.float32) / 255
    lin, srgb = lambda c: c ** 2.2, lambda c: np.clip(c, 0, 1) ** (1 / 2.2)
    name = "IS_Emblem" if kind == "free" else "IS_Medal"
    noise = lambda s: (lambda z: (z - z.mean()) / z.std())(blur(rng.standard_normal((n, n)).astype(np.float32), s))

    high = blur(q, 1.0) - blur(q, .030 * px)
    low = blur(q, 2.0) - blur(q, .11 * px)
    old = np.clip(-(high * 26 + low * 9) + .22 + .16 * noise(14) + .10 * noise(3), 0, 1)
    rub = np.clip(high * 34 + low * 6 - .12 + .16 * noise(9), 0, 1)
    gold, bronze, dark = lin(load("IS_Gold", "col")), lin(load("IS_Bronze", "col")), lin(load("IS_Dark", "col"))
    gold = gold / gold.mean((0, 1)) * (.62, .41, .165)
    bronze = bronze / bronze.mean((0, 1)) * (.30, .185, .085)
    dark = dark / dark.mean((0, 1)) * (.030, .027, .026)
    C = np.where((m == GOLD)[..., None], gold, np.where((m == BRONZE)[..., None], bronze, np.where((m == DARK)[..., None], dark, np.float32([.055, .004, .010]))))
    metal = np.where(m == DARK, .55, np.where(m == STONE, 0, 1)).astype(np.float32)
    rough = np.where(m == GOLD, .36, np.where(m == BRONZE, .48, np.where(m == DARK, .72, .09))).astype(np.float32) + .06 * noise(5) * (m != STONE)
    k = (old * (m != STONE))[..., None]
    grime = np.float32([.045, .026, .013]) * (1 + .3 * noise(20)[..., None]) + np.clip(noise(26)[..., None] - 1.0, 0, 1) * np.float32([.010, .050, .036])
    C = C * (1 - .86 * k) + grime * .86 * k
    metal, rough = metal * (1 - .62 * k[..., 0]), rough + .34 * k[..., 0]
    b = (rub * (m <= BRONZE))[..., None]
    C = C * (1 - .55 * b) + np.float32([.80, .58, .29]) * .55 * b
    rough = rough - .12 * b[..., 0]
    # what 300 years of cloths and accidents did: hair scratches, pits
    im = Image.new("L", (n, n), 0)
    d = ImageDraw.Draw(im)
    for _ in range(260):
        x, y, t, L = rng.random() * n, rng.random() * n, rng.random() * math.tau, rng.exponential(.045) * n
        d.line([x, y, x + L * math.cos(t), y + L * math.sin(t)], fill=int(rng.uniform(60, 230)), width=1)
    scr = blur(np.asarray(im, np.float32) / 255, .6) * (m <= BRONZE)
    pit = np.clip(noise(2.2) - 2.35, 0, 1) * (m != STONE)
    C = C * (1 - .30 * scr[..., None]) * (1 - .6 * pit[..., None])
    rough = rough + .22 * scr + .3 * pit
    ao = np.clip(1 - np.clip(blur(q, .05 * px) - q, 0, 1) * 9 - np.clip(blur(q, .015 * px) - q, 0, 1) * 12, .25, 1)
    # outside the shape: carry the edge outwards, so no foreign colour bleeds in
    idx = nd.distance_transform_edt(~ink, return_distances=False, return_indices=True)
    fill = lambda z: z[idx[0], idx[1]]
    C, ao, rough, metal = fill(C), fill(ao), fill(rough), fill(metal)
    f = fill(q)
    z = (blur(f, .8) - .0022 * scr - .006 * pit + .0007 * noise(1.6)) * px
    gy, gx = np.gradient(z)
    N = np.stack([-gx, gy, np.ones_like(z)], -1)
    N /= np.linalg.norm(N, axis=-1, keepdims=True)
    save = lambda c, t: Image.fromarray((np.clip(c, 0, 1) * 255 + .5).astype(np.uint8)).save(f"{out}/{t}.jpg", quality=94, subsampling=0)
    save(srgb(C), name + "_col")
    save(np.stack([ao, np.clip(rough, .05, 1), np.clip(metal, 0, 1)], -1), name + "_orm")
    save(N * .5 + .5, name + "_nor")
    if kind == "free":                                                                   # gold thread, laid across the shapes' own direction
        gy, gx = np.gradient(blur(np.where(ink, q, 0), .02 * px))
        a = np.round((np.arctan2(gy, gx) + math.pi) / (math.pi / 6)) * math.pi / 6
        Y, X = np.mgrid[0:n, 0:n].astype(np.float32)
        u, v = X * np.cos(a) + Y * np.sin(a), -X * np.sin(a) + Y * np.cos(a)
        T = .5 + .5 * np.sin(v / 9 * math.tau + .5 * noise(6))
        T = T * (.80 + .20 * np.sin(u / 46 * math.tau + np.floor(v / 9) * 2.4))
        base = np.where((m == GOLD)[..., None], np.float32([.47, .29, .085]), np.where((m == BRONZE)[..., None], np.float32([.25, .135, .042]), np.where((m == DARK)[..., None], np.float32([.026, .018, .022]), np.float32([.17, .010, .016]))))
        c = fill(base * (.35 + .80 * T[..., None]) * (1 + .10 * noise(30)[..., None]) * (1 - .45 * np.clip(old - .25, 0, 1)[..., None]))
        z = fill(blur(q, 3) * .42 * px + 1.6 * T)
        gy, gx = np.gradient(z)
        N = np.stack([-gx, gy, np.ones_like(z)], -1)
        N /= np.linalg.norm(N, axis=-1, keepdims=True)
        save(srgb(c), "IS_EmblemCloth_col")
        save(np.stack([fill(.55 + .45 * T) * ao, np.full_like(T, .62), fill(np.where(m <= BRONZE, .35, 0))], -1), "IS_EmblemCloth_orm")
        save(N * .5 + .5, "IS_EmblemCloth_nor")
    return h, m


_KEEP = {}


def mesh(kind="free", tris=9000):
    """The shape as points (x, y, height), triangles and texture places. The bumps in the sheet hold the whole form, so whoever lays it down
    gives every point the normal of the surface underneath. Made once and kept in the temp folder until this file changes."""
    import hashlib
    import tempfile
    key = (kind, tris)
    if key in _KEEP:
        return _KEEP[key]
    f = f"{tempfile.gettempdir()}/concord_emblem_{hashlib.sha1(open(os.path.abspath(__file__), 'rb').read()).hexdigest()[:12]}_{kind}_{tris}.npz"
    if not os.path.exists(f):
        import bpy
        n = 1024
        h, _ = draw(n, kind)
        ink = nd.binary_opening(nd.zoom(h > -.5, 1), iterations=1)
        q = blur(h[tuple(nd.distance_transform_edt(~ink, return_distances=False, return_indices=True))], .8)
        step = 2 if kind == "free" else 3
        Y, X = np.mgrid[0:n + 1:step, 0:n + 1:step]
        soft = blur(ink.astype(np.float32), 1.0)
        at = lambda z, X, Y: nd.map_coordinates(z, [np.clip(Y - .5, 0, n - 1), np.clip(X - .5, 0, n - 1)], order=1, mode="nearest")
        S = at(soft, X.astype(float), Y.astype(float)) - .5
        V, look = [], {}

        def corner(i, j):
            k = ("c", i, j)
            if k not in look:
                look[k] = len(V)
                V.append((j * step, i * step))
            return look[k]

        def between(a, b):
            k = (min(a, b), max(a, b))
            if k not in look:
                t = S[a] / (S[a] - S[b])
                look[k] = len(V)
                V.append(((a[1] + (b[1] - a[1]) * t) * step, (a[0] + (b[0] - a[0]) * t) * step))
            return look[k]
        F = []
        on = S > 0
        for i in range(S.shape[0] - 1):
            row = on[i:i + 2]
            for j in np.flatnonzero(row[:, :-1].any(0) | row[:, 1:].any(0)):
                for T in (((i, j), (i + 1, j), (i + 1, j + 1)), ((i, j), (i + 1, j + 1), (i, j + 1))):
                    P = []
                    for a, b in zip(T, T[1:] + T[:1]):
                        if on[a]:
                            P.append(corner(*a))
                        if on[a] != on[b]:
                            P.append(between(a, b))
                    F += [(P[0], P[k], P[k + 1]) for k in range(1, len(P) - 1)]
        V = np.array(V, float)
        z = at(q, V[:, 0], V[:, 1])
        P = np.c_[V[:, 0] / n * 2 * HALF - HALF, HALF - V[:, 1] / n * 2 * HALF, z]
        me = bpy.data.meshes.new("emblem")
        me.from_pydata(P.tolist(), [], [t for t in F if len(set(t)) == 3])
        o = bpy.data.objects.new("emblem", me)
        bpy.context.scene.collection.objects.link(o)
        d = o.modifiers.new("d", "DECIMATE")
        me.calc_loop_triangles()
        d.ratio = min(1, tris / len(me.loop_triangles))
        e = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
        e.calc_loop_triangles()
        V = np.array([v.co for v in e.vertices])
        F = np.array([t.vertices for t in e.loop_triangles])
        c = V[F]
        a = np.cross(c[:, 1] - c[:, 0], c[:, 2] - c[:, 0])[:, 2]
        F = np.where((a < 0)[:, None], F[:, ::-1], F)[np.abs(a) > 1e-9]
        bpy.data.objects.remove(o)
        np.savez(f + ".tmp.npz", V=V.astype(np.float32), F=F.astype(np.int32))
        os.replace(f + ".tmp.npz", f)
    z = np.load(f)
    V, F = z["V"], z["F"]
    _KEEP[key] = V, F, np.c_[V[:, 0] / (2 * HALF) + .5, V[:, 1] / (2 * HALF) + .5]
    return _KEEP[key]


def plain(kind, n):
    """The emblem for a piece seen from far away: a flat outline that still carries the picture. n: steps round the ring."""
    V, F = [], []
    ring = lambda r, a: (r * math.cos(math.radians(a)), r * math.sin(math.radians(a)))
    if kind == "medal":
        V = [(0, 0)] + [ring(1.70, 360 * i / n) for i in range(n)]
        F = [(0, 1 + i, 1 + (i + 1) % n) for i in range(n)]
    else:
        V = [(0, 0)] + [(0, 1.30), (-.20, .20), (-.80, 0), (-.20, -.20), (0, -1.55), (.20, -.20), (.80, 0), (.20, .20)]
        F = [(0, 1 + i, 1 + (i + 1) % 8) for i in range(8)]
        for i in range(n + 1):
            a = -58 + 296 * i / n
            V += [ring(.79, a), ring(1.02, a)]
            if i:
                b = len(V)
                F += [(b - 4, b - 3, b - 1), (b - 4, b - 1, b - 2)]
        b = len(V)
        c = ring(.92, 40)
        V += [(c[0] + p[0], c[1] + p[1]) for p in (ring(.19, 60 * i) for i in range(6))]
        F += [(b, b + i, b + i + 1) for i in range(1, 5)]
    V = np.array(V, float)
    return V, F, V / 3.6 + .5


def main():
    tex, out = sys.argv[1:3]
    os.makedirs(out, exist_ok=True)
    for kind in ("free", "medal"):
        h, m = sheets(tex, out, kind)
        shade(h, m, 1024).save(f"{out}/look_{kind}.png")
        for t in (9000, 2500, 700):
            V, F, _ = mesh(kind, t)
            print(kind, t, len(V), len(F), V.min(0), V.max(0), flush=True)


if __name__ == "__main__":
    main()
