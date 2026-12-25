"""Landmarks of the district kit: the great flared towers and the old market hall with its clock tower.

Same rules as kit.py: metres, Z up, fronts look along -Y, materials are only names. Shapes follow the concept art
"Rainlit Commons Beneath the Ringway" (docs/design/art-playbook.md has the measured proportions).
"""
import math
import random

import detail
from kit import Mesh

TAU = 2 * math.pi


# ---- helpers ----------------------------------------------------------------------------------------------------

def band(m, x0, x1, y0, y1, z, profile, mat):
    """A moulding round a rectangle: profile is a list of (how far out, how far up) from the bottom."""
    rings = [((x0 - o, y0 - o), (x1 + o, y0 - o), (x1 + o, y1 + o), (x0 - o, y1 + o), z + h) for o, h in profile]
    for a, b in zip(rings, rings[1:]):
        for k in range(4):
            p, q, r, s = a[k], a[(k + 1) % 4], b[(k + 1) % 4], b[k]
            m.face([(*p, a[4]), (*q, a[4]), (*r, b[4]), (*s, b[4])], mat)
    for r, flip in ((rings[0], True), (rings[-1], False)):
        c = [(*p, r[4]) for p in r[:4]]
        m.face(c[::-1] if flip else c, mat)


def lathe(m, x, y, z, profile, mat, n=8):
    """Turned shape: profile is (radius, height) from the bottom."""
    pts = [(r, h) for r, h in profile]
    m.grid(lambda u, v: (lambda r, h: (x + r * math.cos(TAU * u), y + r * math.sin(TAU * u), z + h))(*pts[round(v * (len(pts) - 1))]),
           n, len(pts) - 1, mat)


CORNICE = [(.05, 0), (.05, .1), (.12, .16), (.12, .24), (.34, .38), (.42, .42), (.42, .54), (.5, .6), (.5, .66)]
STRING = [(.03, 0), (.12, .06), (.12, .16), (.04, .22)]
BALUSTER = [(.07, 0), (.07, .06), (.04, .1), (.085, .24), (.07, .34), (.035, .5), (.055, .58), (.07, .62)]


def dentils(m, x0, x1, y, z, mat, step=.34, w=.17, h=.16, d=.14):
    n = max(1, int((x1 - x0) / step))
    for i in range(n):
        x = x0 + (x1 - x0) * (i + .5) / n
        m.box(x - w / 2, x + w / 2, y - d, y, z, z + h, mat, skip="+y+z")


def balustrade(m, x0, x1, y, z, mat, bays=1, h=.95):
    m.box(x0, x1, y - .13, y + .13, z, z + .14, mat)
    m.box(x0, x1, y - .15, y + .15, z + h - .16, z + h, mat)
    for b in range(bays + 1):
        x = x0 + (x1 - x0) * b / bays
        m.box(x - .19, x + .19, y - .18, y + .18, z, z + h + .06, mat)
    for b in range(bays):
        a, c = x0 + (x1 - x0) * b / bays + .19, x0 + (x1 - x0) * (b + 1) / bays - .19
        n = max(1, int((c - a) / .27))
        for i in range(n):
            lathe(m, a + (c - a) * (i + .5) / n, y, z + .14, [(r, q * (h - .3) / .62) for r, q in BALUSTER], mat, 6)


def finial(m, x, y, z, mat, s=1.0):
    lathe(m, x, y, z, [(.2 * s, 0), (.2 * s, .12 * s), (.09 * s, .2 * s), (.24 * s, .5 * s), (.26 * s, .62 * s), (.1 * s, .9 * s), (.12 * s, 1.0 * s), (.01, 1.25 * s)], mat, 10)


def arch_wall(m, x0, x1, z0, z1, c, half, spring, y, thick, mat, trim, n=16, steps=((.0, .16, .10), (.16, .3, .17)), key=True, ends=True):
    """Wall x0..x1, z0..z1 facing -y with one round arch: deep reveal, stepped surround and a keystone."""
    m.box(x0, c - half, y, y + thick, z0, z1, mat, skip="+z-z" if ends else "+z-z-x")
    m.box(c + half, x1, y, y + thick, z0, z1, mat, skip="+z-z" if ends else "+z-z+x")
    zs = z0 + spring
    arc = [(c - half * math.cos(math.pi * k / n), zs + half * math.sin(math.pi * k / n)) for k in range(n + 1)]
    for (ax, az), (bx, bz) in zip(arc, arc[1:]):
        m.face([(ax, y, az), (bx, y, bz), (bx, y, z1), (ax, y, z1)], mat)
        m.face([(bx, y + thick, bz), (ax, y + thick, az), (ax, y + thick, z1), (bx, y + thick, z1)], mat)
        m.face([(ax, y + thick, az), (bx, y + thick, bz), (bx, y, bz), (ax, y, az)], trim, smooth=True)
    for r0, r1, out in steps:
        for k in range(n):
            g = [math.pi * q / n for q in (k, k + 1)]
            p = [[(c - (half + r) * math.cos(a), zs + (half + r) * math.sin(a)) for a in g] for r in (r0, r1)]
            yo = y - out
            m.face([(p[0][0][0], yo, p[0][0][1]), (p[0][1][0], yo, p[0][1][1]), (p[1][1][0], yo, p[1][1][1]), (p[1][0][0], yo, p[1][0][1])], trim)
            m.face([(p[1][0][0], yo, p[1][0][1]), (p[1][1][0], yo, p[1][1][1]), (p[1][1][0], y, p[1][1][1]), (p[1][0][0], y, p[1][0][1])], trim, smooth=True)
            m.face([(p[0][1][0], yo, p[0][1][1]), (p[0][0][0], yo, p[0][0][1]), (p[0][0][0], y, p[0][0][1]), (p[0][1][0], y, p[0][1][1])], trim, smooth=True)
    if key:
        t = zs + half
        m.face([(c - .13, y - .27, t - .12), (c + .13, y - .27, t - .12), (c + .22, y - .27, t + .5), (c - .22, y - .27, t + .5)], trim)
        for s in (-1, 1):
            q = [(c + s * .13, y - .27, t - .12), (c + s * .22, y - .27, t + .5), (c + s * .22, y, t + .5), (c + s * .13, y, t - .12)]
            m.face(q if s > 0 else q[::-1], trim)
        m.face([(c - .22, y - .27, t + .5), (c + .22, y - .27, t + .5), (c + .22, y, t + .5), (c - .22, y, t + .5)], trim)


def column(m, x, y, z, h, r, mat, n=12):
    m.box(x - r * 1.5, x + r * 1.5, y - r * 1.5, y + r * 1.5, z, z + r * .8, mat)
    m.box(x - r * 1.45, x + r * 1.45, y - r * 1.45, y + r * 1.45, z + h - r * .5, z + h, mat)
    lathe(m, x, y, z + r * .8, [(r * 1.35, 0), (r * 1.4, r * .3), (r * 1.05, r * .6), (r, r * .8), (r * .98, h * .4), (r * .84, h - r * 3.4), (r * 1.0, h - r * 3.2),
                                (r * .86, h - r * 3.0), (r * .95, h - r * 2.4), (r * 1.4, h - r * 1.3)], mat, n)


# ---- market hall --------------------------------------------------------------------------------------------------

def chandelier(m, x, y, z):
    m.bar((x, y, z), (x, y, z + 1.3), .02, "DARK")
    for k in range(8):
        a = TAU * k / 8
        px, py = x + .42 * math.cos(a), y + .42 * math.sin(a)
        m.tube([(x, y, z + .1), (x + .25 * math.cos(a), y + .25 * math.sin(a), z - .12), (px, py, z)], .018, "HALLGOLD", 4)
        detail.turned(m, px, py, z, [(.03, 0), (.06, .03), (.075, .09), (.07, .14), (.05, .19), (.055, .2)], "LAMPGLASS", 8)
    detail.turned(m, x, y, z - .24, [(0, 0), (.02, .02), (.1, .07), (.14, .15), (.13, .24), (.06, .31)], "LAMPGLASS", 12)


def bay(m, x0, x1, z, fl, y, depth, lit, upper, open_share=.72):
    """One arcade bay: arch between engaged columns, vaulted walk behind it, tall lit doors at the back."""
    w, c = x1 - x0, (x0 + x1) / 2
    half = w * open_share / 2
    spring = fl - half - 1.35
    arch_wall(m, x0, x1, z, z + fl, c, half, spring, y, .7, "HALL", "HALLTRIM")
    for s in (-1, 1):  # imposts, and slim columns carrying the arch
        x = c + s * half
        m.box(x - .2, x + .2, y - .18, y + .74, z + spring - .16, z + spring + .04, "HALLTRIM")
        column(m, x - s * .13, y + .12, z + (.0 if not upper else .0), spring - .16, .13, "HALLTRIM", 10)
        for g in (.55, 1.0):  # sunk roundel and panel in the spandrels
            pass
        m.ball(c + s * (w / 2 - .27), y - .02, z + fl - .62, .17, .06, .17, "HALLTRIM", 10, 6)
    # back wall with a tall glazed door under a fanlight
    yb = y + depth
    m.box(x0, x1, yb, yb + .25, z, z + fl, "INTERIOR", skip="-x+x+y-z+z")
    dh = spring + .2
    for s in (-1, 1):
        m.box(c + s * half * .74 - .09, c + s * half * .74 + .09, yb - .1, yb, z, z + dh, "DARKWOOD")
    m.box(c - half * .74, c + half * .74, yb - .1, yb, z + dh - .2, z + dh, "DARKWOOD")
    a, b = c - half * .74, c + half * .74
    m.face([(a, yb - .05, z + .02), (b, yb - .05, z + .02), (b, yb - .05, z + dh), (a, yb - .05, z + dh)], "LITWIN" if lit else "DARKWOOD",
           uv=[(a - c, 0), (b - c, 0), (b - c, min(dh, 2.62)), (a - c, min(dh, 2.62))])
    for k in range(4):  # four tall leaves, each with a moulded edge, a kick panel and glazing bars
        x, x1_ = a + (b - a) * k / 4, a + (b - a) * (k + 1) / 4
        detail.sweep(m, [(x + .004, z), (x1_ - .004, z), (x1_ - .004, z + dh - .2), (x + .004, z + dh - .2)], [(0, 0), (.006, .03), (.05, .03), (.066, .004)], yb - .06, "DARKWOOD")
        m.box(x + .05, x1_ - .05, yb - .075, yb - .05, z + .05, z + dh * .3, "DARKWOOD")
        for q in (.36, .58, .8):
            detail.muntin(m, x + .05, x1_ - .05, z + dh * q - .016, z + dh * q + .016, yb - .055, .025, "DARKWOOD")
    m.face([(x1, y + .7, z + fl - .02), (x0, y + .7, z + fl - .02), (x0, yb, z + fl - .02), (x1, yb, z + fl - .02)], "INTERIOR")
    chandelier(m, c, y + depth * .5, z + fl - 1.9)
    if upper:
        balustrade(m, c - half + .2, c + half - .2, y + .3, z + .02, "HALLTRIM", 1)


def market_hall():
    """The old market hall that closes a commons: two arcaded floors, tiled roof, a proud clock tower with a belfry and a
    ribbed dome. 47.6 m wide, 35 m to the tip, front at y = 0."""
    m = Mesh()
    fl, base, depth = 5.7, .45, 3.6
    wing = [(-23.8, -7.4, 5), (7.4, 23.8, 5)]
    pav = (-7.4, 7.4)  # the middle steps forward
    top = base + 2 * fl
    for i, w in enumerate((.9, .6, .3)):  # steps
        m.box(-23.8 - w, 23.8 + w, -.3 - w - 1.5, 15, base * i / 3, base * (i + 1) / 3, "KERB")
    for a, b, n in wing:
        for lvl in range(2):
            z = base + fl * lvl
            for k in range(n):
                x0, x1 = a + (b - a) * k / n, a + (b - a) * (k + 1) / n
                bay(m, x0, x1, z, fl, 0, depth, (k * 5 + lvl * 3 + (a > 0)) % 6 != 0, lvl == 1)
            for k in range(n + 1):
                x = a + (b - a) * k / n
                m.box(x - .33, x + .33, -.16, .02, z, z + fl - .75, "HALLTRIM")
                m.box(x - .24, x + .24, -.24, -.14, z + .9, z + fl - 1.0, "HALL")
                for h0, h1, o in ((0, .5, .12), (.5, .62, .06), (fl - 1.0, fl - .88, .07), (fl - .88, fl - .7, .14)):
                    m.box(x - .33 - o, x + .33 + o, -.16 - o, .02, z + h0, z + h1, "HALLTRIM")
            band(m, a, b, 0, 14, z + fl - .68, CORNICE, "HALLTRIM")
            dentils(m, a, b, -.12, z + fl - .52, "HALLTRIM")
        m.box(a, b, depth + .2, 14, base, top, "HALL")
        m.box(a, a + .5, .6, 14, base, top, "HALL")
        m.box(b - .5, b, .6, 14, base, top, "HALL")
        # tiled roof with a flat ridge, eaves behind a low parapet
        z0, z1 = top - .02, top + 3.3
        e = [(a - .7, -.7, z0), (b + .7, -.7, z0), (b + .7, 14.7, z0), (a - .7, 14.7, z0)]
        s = 4.6
        out = a < 0
        r0, r1 = (a + s if out else a, 7, z1), (b if out else b - s, 7, z1)
        for q in ([e[0], e[1], r1, r0], [e[2], e[3], r0, r1], [e[1], e[2], r1], [e[3], e[0], r0]):
            l = [math.dist(q[0], p) for p in q]
            m.face(q, "HALLROOF", uv=[(0, 0), (l[1] / 2, 0), (l[1] / 2, 2.5), (0, 2.5)][:len(q)])
        for k in range(int((b - a) / .42)):  # rolled tile ribs catch the light
            x = a + .42 * (k + .5)
            t0 = min(1, max(0, (x - a + .7) / (s + .7))) if out else 1
            t1 = min(1, max(0, (b + .7 - x) / (s + .7))) if not out else 1
            t = min(t0, t1)
            m.tube([(x, -.74, z0 + .02), (x, -.7 + 7.7 * t, z0 + .04 + (z1 - z0) * t)], .07, "HALLROOF", 5)
        m.tube([r0, r1], .16, "HALLROOF", 8)
    # Pavilion: three wide bays, one step forward, roof balustrade with urns.
    y = -1.5
    a, b = pav
    cuts = (a, -2.7, 2.7, b)
    for lvl in range(2):
        z = base + fl * lvl
        for k in range(3):
            bay(m, cuts[k], cuts[k + 1], z, fl, y, depth, True, lvl == 1, .7 if k == 1 else .72)
        for x in cuts:
            for s in ((-.32, .32) if abs(x) < 5 else (0,)):
                column(m, x + s, y - .34, z + .75, fl - 1.5, .24, "HALLTRIM", 14)
            m.box(x - .72, x + .72, y - .72, y + .02, z, z + .75, "HALLTRIM")
            m.box(x - .66, x + .66, y - .08, y + .02, z + .75, z + fl - .7, "HALL")
            m.box(x - .72, x + .72, y - .66, y + .02, z + fl - .75, z + fl - .5, "HALLTRIM")
        band(m, a - .3, b + .3, y - .3, 6, z + fl - .55, CORNICE, "HALLTRIM")
        dentils(m, a - .3, b + .3, y - .42, z + fl - .39, "HALLTRIM")
        for x in (a, b):
            m.box(x - .3 if x < 0 else x - .3, x + .3, y + .3, 6, z, z + fl, "HALL")
    m.box(a, b, y + depth + .2, 12, base, top + 1.0, "HALL")
    for s in (-1, 1):
        balustrade(m, *(sorted((s * 4.4, s * 7.5))), y - .5, top + .12, "HALLTRIM", 1)
        m.box(s * 7.5 - .15, s * 7.5 + .15, y - .5, 5, top + .12, top + 1.05, "HALLTRIM")
        finial(m, s * 7.5, y - .5, top + 1.1, "HALLTRIM", 1.1)
        finial(m, s * 4.4, y - .5, top + 1.1, "HALLTRIM", .9)
    clock_tower(m, 0, 2.4, top)
    return m


def clock_tower(m, cx, cy, z0):
    h = 4.0  # half side
    y0 = cy - h
    # First stage: a deep arched window on every side.
    s1 = z0 + 5.6

    def around(fn):
        """Runs fn once per side in a frame whose front is y = -h, then turns what it made into place."""
        for k in range(4):
            part = Mesh()
            fn(part)
            c, s = [(1, 0), (0, 1), (-1, 0), (0, -1)][k]
            base = len(m.v)
            m.v += [(cx + x * c - y * s, cy + x * s + y * c, z) for x, y, z in part.v]
            for f, mi, col, uv, sm in zip(part.f, part.m, part.c, part.uv, part.smooth):
                m.f.append(tuple(i + base for i in f))
                m.m.append(m.mat(part.mats[mi]))
                m.c.append(col)
                m.uv.append(uv)
                m.smooth.append(sm)

    def first(p):
        arch_wall(p, -h, h, z0 + .3, s1, 0, 1.35, 2.5, -h, .8, "HALL", "HALLTRIM", steps=((0, .2, .12), (.2, .42, .24)), ends=False)  # the next side covers the end
        p.face([(-1.35, -h + .7, z0 + .3), (1.35, -h + .7, z0 + .3), (1.35, -h + .7, z0 + 4.2), (-1.35, -h + .7, z0 + 4.2)], "LITWIN",
               uv=[(-1.35, 0), (1.35, 0), (1.35, 2.62), (-1.35, 2.62)])
        for x in (-.45, .45):
            p.box(x - .06, x + .06, -h + .56, -h + .7, z0 + .3, z0 + 4.1, "HALLTRIM")
        p.box(-1.35, 1.35, -h + .54, -h + .7, z0 + 2.6, z0 + 2.76, "HALLTRIM")
        balustrade(p, -1.5, 1.5, -h - .05, z0 + .3, "HALLTRIM")
        for s in (-1, 1):
            column(p, s * 2.1, -h - .2, z0 + .3, 4.4, .24, "HALLTRIM", 12)
            column(p, s * 2.75, -h - .2, z0 + .3, 4.4, .24, "HALLTRIM", 12)
            p.box(s * 2.42 - .75, s * 2.42 + .75, -h - .62, -h, z0 + 4.7, z0 + 4.95, "HALLTRIM")
    around(first)
    band(m, cx - h, cx + h, cy - h, cy + h, z0 - .05, [(.35, 0), (.35, .3), (.2, .42)], "HALLTRIM")
    band(m, cx - h, cx + h, cy - h, cy + h, s1 - .5, CORNICE, "HALLTRIM")
    # Second stage: the clock.
    s2 = s1 + 7.4
    zc = s1 + 3.75
    m.box(cx - h + .15, cx + h - .15, cy - h + .15, cy + h - .15, s1, s2, "HALL", skip="-z")

    def second(p):
        f = -h + .15
        for s in (-1, 1):  # corner piers with sunk panels, blocks and capitals
            x = s * (h - .62)
            p.box(x - .62, x + .62, f - .28, f, s1 + .1, s2 - .6, "HALLTRIM")
            for q in range(9):
                p.box(x - .5, x + .5, f - .36, f - .28, s1 + .5 + .68 * q, s1 + 1.04 + .68 * q, "HALL")
            p.box(x - .74, x + .74, f - .42, f, s1 + .1, s1 + .45, "HALLTRIM")
            p.box(x - .74, x + .74, f - .42, f, s2 - 1.0, s2 - .62, "HALLTRIM")
        # Stone hood and stepped surround, then the clock itself from the shared pieces.
        detail.turned(p, 0, f, zc, [(2.95, 0), (2.95, .1), (2.9, .14), (2.78, .14), (2.74, .2), (2.62, .22), (2.58, .16), (2.5, .16)], "HALLTRIM", 72, "y")
        detail.clock_face(p, 0, f - .06, zc, 2.1)
        arc = [TAU * (q / 24 * .5 - .25) for q in range(25)]
        p.tube([(3.02 * math.sin(a), f - .16, zc + 3.02 * math.cos(a)) for a in arc], .085, "HALLTRIM", 8)  # drip moulding over the top half
        for a in (arc[0], arc[-1]):
            p.ball(3.02 * math.sin(a), f - .17, zc + 3.02 * math.cos(a), .15, .13, .15, "HALLTRIM", 12, 8)
        for x in (-1.5, 0, 1.5):  # small shaded lamps that wash the stone under the dial
            p.tube([(x, f - .1, zc - 3.3), (x, f - .5, zc - 3.32), (x, f - .56, zc - 3.24)], .022, "IRON", 7)
            detail.turned(p, x, f - .56, zc - 3.24, [(.05, 0), (.09, .06), (.1, .12), (.095, .12)], "IRON", 14)
            detail.turned(p, x, f - .56, zc - 3.16, [(.085, 0), (.06, .025), (0, .035)], "BULBGLASS", 14)
        for sx in (-1, 1):  # carved scrolls in the corners of the clock panel
            for sz in (-1, 1):
                x, z = sx * 2.35, zc + sz * 2.35
                p.tube([(x + .28 * (1 - t / 14) * math.cos(t * .8), f - .08, z + .28 * (1 - t / 14) * math.sin(t * .8)) for t in range(12)], .06, "HALLTRIM", 5)
        p.box(-2.6, 2.6, f - .16, f, zc + 2.95, zc + 3.12, "HALLTRIM")
        dentils(p, -h, h, f - .3, s2 - .42, "HALLTRIM", .4, .2, .2, .16)
        balustrade(p, -h + .1, h - .1, -h - .1, s2 + .16, "HALLTRIM", 3)
    around(second)
    band(m, cx - h, cx + h, cy - h, cy + h, s2 - .6, [(o * 1.35, z * 1.15) for o, z in CORNICE], "HALLTRIM")
    for sx in (-1, 1):
        for sy in (-1, 1):
            finial(m, cx + sx * (h + .1), cy + sy * (h + .1), s2 + 1.15, "HALLTRIM", 1.5)
    # Belfry: an open drum of eight columns, a lit lantern inside, then the ribbed dome and its spire.
    zb = s2 + .2
    lathe(m, cx, cy, zb, [(3.1, 0), (3.1, .35), (2.85, .45), (2.85, 1.0), (2.95, 1.05), (2.95, 1.2), (0, 1.2)], "HALLTRIM", 32)
    for k in range(8):
        a = TAU * (k + .5) / 8
        x, y = cx + 2.4 * math.cos(a), cy + 2.4 * math.sin(a)
        column(m, x, y, zb + 1.2, 3.6, .25, "HALLTRIM", 10)
        g0, g1 = TAU * k / 8 + .16, TAU * (k + 1) / 8 - .16
        n = 6
        for q in range(n):  # arches between the columns, drawn as a band over the gap
            t = [g0 + (g1 - g0) * e / n for e in (q, q + 1)]
            hh = [.75 * math.sqrt(max(0, 1 - (2 * e / n - 1) ** 2)) for e in (q, q + 1)]
            pts = [(cx + 2.5 * math.cos(e), cy + 2.5 * math.sin(e)) for e in t]
            m.face([(*pts[0], zb + 3.7 + hh[0]), (*pts[1], zb + 3.7 + hh[1]), (*pts[1], zb + 5.0), (*pts[0], zb + 5.0)], "HALLTRIM")
    n0 = len(m.uv)
    m.grid(lambda u, v: (cx + 1.42 * math.cos(TAU * u), cy + 1.42 * math.sin(TAU * u), zb + 1.2 + 3.4 * v), 32, 6, "BELFRYGLASS")
    for f in range(n0, len(m.uv)):
        m.uv[f] = [(m.v[i][0], (m.v[i][2] - zb - 1.2) / 3.4) for i in m.f[f]]
    for h in (.02, .9, 1.8, 2.7, 3.36):
        detail.ring(m, cx, cy, zb + 1.2 + h, 1.47, .05 if h in (.02, 3.36) else .028, "HALLTRIM", 32)
    for k in range(16):
        a = TAU * k / 16
        m.bar((cx + 1.5 * math.cos(a), cy + 1.5 * math.sin(a), zb + 1.2), (cx + 1.5 * math.cos(a), cy + 1.5 * math.sin(a), zb + 4.6), .05, "HALLTRIM")
    zd = zb + 4.8
    lathe(m, cx, cy, zd, [(2.6, 0), (2.75, .08), (2.75, .2), (3.05, .36), (3.1, .5), (2.75, .56), (2.6, .62), (2.6, .95), (2.72, 1.0)], "HALLTRIM", 32)
    dome = [(2.66 * math.cos(t * 1.42) ** .82, 1.0 + 2.75 * math.sin(t * 1.42)) for t in (0, .12, .25, .37, .5, .62, .75, .87, 1.0)]
    lathe(m, cx, cy, zd, dome, "HALLDOME", 32)
    for k in range(16):
        a = TAU * k / 16
        m.tube([(cx + (r + .02) * math.cos(a), cy + (r + .02) * math.sin(a), zd + z) for r, z in dome], .055, "HALLGOLD", 5)
    zt = zd + 3.72
    lathe(m, cx, cy, zt, [(.75, 0), (.8, .1), (.5, .2), (.42, .9), (.62, 1.0), (.62, 1.1), (.3, 1.5), (.16, 1.7), (.34, 2.0), (.34, 2.15), (.1, 2.45), (.07, 4.2), (.16, 4.35), (.05, 4.5), (.01, 6.2)],
          "HALLGOLD", 12)


# ---- towers -----------------------------------------------------------------------------------------------------------

# Share of the height: how wide the shaft is, how far the feet spread, where the ribs part, how the top ends. The feet stand
# on a stepped building BASE of the height tall: from a square, roofs hide the bottom quarter of anything beyond them, and
# the sweep of the feet is what makes these towers.
BASE = .22
TOWERS = [
    dict(ribs=10, shaft=.096, foot=.225, part=.66, head=.76, crown="broken", horns=0, lean=.08, width=.90, open=3),
    dict(ribs=8, shaft=.070, foot=.205, part=.70, head=.72, crown="broken", horns=3, lean=-.16, width=.88, open=2),
    dict(ribs=10, shaft=.100, foot=.190, part=.60, head=.74, crown="broken", horns=0, lean=.12, width=.90, open=3),
    dict(ribs=8, shaft=.074, foot=.180, part=.64, head=.78, crown="shelf", horns=0, lean=.24, width=.88, open=2),
]


def tower(kind):
    """Flared concrete tower, 380 m. Broad pale ribs stand side by side as a fluted shaft, part half-way down and sweep out
    to the ground; lit floors fill the gaps; the head is a broken frame hung with vines."""
    t = TOWERS[kind]
    r = random.Random(kind * 13 + 5)
    m = Mesh()
    H, N = 380.0, t["ribs"]
    shaft, foot, part = t["shaft"] * H, t["foot"] * H, t["part"]
    phase = r.uniform(0, TAU)
    hw = math.pi * shaft / N * t["width"]  # half width of a rib
    ends = [t["head"] + r.uniform(-.07, .06) for _ in range(N)]
    slim = [1.0] * N
    for i in range(t["open"]):  # tall strips of lit floors run up beside the slimmer ribs
        slim[(i * N) // t["open"]] = .52
    tall = r.randrange(N)
    ends[tall] = min(.97, t["head"] + .11)  # one rib still stands almost to the top
    ends[(tall + 1) % N] = t["head"] + .07

    def spread(z):
        """1 where the feet stand, 0 where the ribs close up into the shaft."""
        return min(1.0, max(0.0, 1 - (z - BASE) / (part - BASE)))

    def rad(z):
        k = spread(z)
        rr = shaft + (foot - shaft) * (.3 * k ** 1.5 + .7 * k ** 3.0)
        if t["crown"] == "shelf" and z > .5:
            rr += .55 * shaft * min(1.0, max(0, (z - .5) / .26)) ** 2.6
        return rr

    def frame(i, z):
        a = phase + TAU * i / N + t["lean"] * spread(z) ** 1.5
        return a, rad(z)

    def rib_pt(i, z, side, inset):
        """side -1..1 across the rib, inset metres behind its face; the face follows the shaft's curve higher up."""
        a, rr = frame(i, z)
        narrow = 1 + .22 * spread(z) ** .8
        off = side * hw * narrow * slim[i]
        bow = rr - math.sqrt(max(1.0, rr * rr - off * off))
        d = rr - bow - inset
        return d * math.cos(a) - off * math.sin(a), d * math.sin(a) + off * math.cos(a), H * z

    # Rib section: raised edges and a middle spine, sunk panels between them.
    section = [(-1, 13), (-1, 0), (-.78, -.6), (-.74, 2.6), (-.44, 2.6), (-.4, .2), (-.16, .2), (-.12, -2.0), (.12, -2.0), (.16, .2), (.4, .2), (.44, 2.6), (.74, 2.6), (.78, -.6), (1, 0), (1, 13)]
    rows, foot_z = 40, BASE - .012
    for i in range(N):
        top = ends[i]
        for (s0, d0), (s1, d1) in zip(section, section[1:]):
            m.grid(lambda u, v: rib_pt(i, foot_z + v * (top - foot_z), s0 + (s1 - s0) * u, d0 + (d1 - d0) * u), 1, rows, "TOWERSHELL", smooth=False)
        m.face([rib_pt(i, top, s, d) for s, d in section], "TOWERSHELL")
        k = 0
        while k < 11:  # ledges and service slots break the long faces
            z = r.uniform(BASE + .04, top - .03)
            c = r.uniform(-.6, .6)
            w = r.uniform(.05, .2)
            q = [rib_pt(i, z + dz, c + dw, -.25) for dz, dw in ((0, -w), (0, w), (.004 + .02 * (k % 3 == 0), w), (.004 + .02 * (k % 3 == 0), -w))]
            m.face(q, "TOWERFRAME")
            k += 1
        # The broken edge: jagged stumps and rods.
        for _ in range(7):
            s = r.uniform(-.95, .85)
            p0, p1 = rib_pt(i, top, s, 0), rib_pt(i, top, s + .16, 9)
            hh = r.uniform(3, 15)
            m.box(min(p0[0], p1[0]), max(p0[0], p1[0]), min(p0[1], p1[1]), max(p0[1], p1[1]), top * H - 1, top * H + hh, "TOWERSHELL", skip="-z")
            m.bar((*p0[:2], top * H), (p0[0] + r.uniform(-1, 1), p0[1] + r.uniform(-1, 1), top * H + hh + r.uniform(3, 9)), .22, "TOWERFRAME")
    # Lit floors in the gaps; below the parting they step out in terraces.
    storey, seg = 3.8, 96
    for k in range(int(H * BASE / storey), int(H * (t["head"] - .02) / storey)):
        z = k * storey
        # The floors stay well inside the ribs at the foot, so the legs stand free like buttresses.
        rr = min(rad(z / H) - 8.5, shaft * (1.0 + .7 * max(0.0, spread(z / H) * 1.6 - .6) ** 1.6) - 5.0)
        a0 = [TAU * q / seg + phase for q in range(seg + 1)]
        ro = rr + (2.8 if k % 5 == 0 else .9)
        for q in range(seg):
            c0, s0, c1, s1 = math.cos(a0[q]), math.sin(a0[q]), math.cos(a0[q + 1]), math.sin(a0[q + 1])
            u0, u1 = q * TAU * shaft / seg / 2.6, (q + 1) * TAU * shaft / seg / 2.6
            m.face([(rr * c0, rr * s0, z), (rr * c1, rr * s1, z), (rr * c1, rr * s1, z + storey), (rr * c0, rr * s0, z + storey)], "TOWERGLASS",
                   uv=[(u0, k), (u1, k), (u1, k + 1), (u0, k + 1)])
            m.face([(ro * c0, ro * s0, z), (ro * c1, ro * s1, z), (ro * c1, ro * s1, z + .7), (ro * c0, ro * s0, z + .7)], "TOWERSHELL")
            m.face([(ro * c0, ro * s0, z + .7), (ro * c1, ro * s1, z + .7), (rr * c1, rr * s1, z + .7), (rr * c0, rr * s0, z + .7)], "TOWERSHELL")
    for q in range(0, 24):  # mullion piers up the shaft
        a = phase + TAU * q / 24
        rr = shaft - 8.0
        m.box(rr * math.cos(a) - .7, rr * math.cos(a) + .7, rr * math.sin(a) - .7, rr * math.sin(a) + .7, H * (BASE + .2), H * t["head"], "TOWERSHELL", skip="+z-z")
    crown(m, r, H, shaft, t, ends, phase, rib_pt)
    if t["horns"]:
        for q in range(t["horns"]):
            horn(m, H, shaft, phase + TAU * (q * 2 + .5) / N, H * (t["head"] - .12), H * (.40 - .05 * q), hw * 1.15)
    if t["crown"] == "shelf":
        rr = rad(.77)
        # A broken landing deck: only part of the ring is left, on brackets.
        a0 = phase + 1.2
        for q in range(26):
            g = [a0 + 3.6 * e / 26 for e in (q, q + 1)]
            out = [rr + 9 + 3 * math.sin(e * 2.1) - (6 if r.random() < .15 else 0) for e in g]
            c = [(math.cos(e), math.sin(e)) for e in g]
            z = H * .765
            lo = [(rr - 9) * k for k in (1, 1)]
            m.face([(lo[0] * c[0][0], lo[0] * c[0][1], z + 3), (out[0] * c[0][0], out[0] * c[0][1], z + 3), (out[1] * c[1][0], out[1] * c[1][1], z + 3), (lo[1] * c[1][0], lo[1] * c[1][1], z + 3)], "TOWERSHELL")
            m.face([(out[0] * c[0][0], out[0] * c[0][1], z), (out[1] * c[1][0], out[1] * c[1][1], z), (out[1] * c[1][0], out[1] * c[1][1], z + 3), (out[0] * c[0][0], out[0] * c[0][1], z + 3)], "TOWERSHELL")
            m.face([(rr * .9 * c[0][0], rr * .9 * c[0][1], z - 16), (rr * .9 * c[1][0], rr * .9 * c[1][1], z - 16), (out[1] * c[1][0], out[1] * c[1][1], z), (out[0] * c[0][0], out[0] * c[0][1], z)], "TOWERSHELL")
    greens(m, r, H, shaft, foot, t, ends, rib_pt)
    podium(m, r, foot, H * BASE, storey)
    return m


def podium(m, r, foot, height, storey):
    """The building the feet stand on: steps of lit floors, each a little smaller, with deep slab edges, piers and gardens."""
    cuts = [0, .34 + r.uniform(-.05, .05), .52 + r.uniform(-.04, .04), .80 + r.uniform(-.04, .04), 1]  # tall and short steps by turns
    back = [1.42, 1.33, 1.21, 1.13]
    for lvl in range(4):
        rr, z, each = foot * back[lvl], cuts[lvl] * height, (cuts[lvl + 1] - cuts[lvl]) * height
        lathe(m, 0, 0, z, [(rr, 0), (rr, 1.4), (rr - 3.0, 1.4), (rr - 3.0, each - 2.6), (rr + .8, each - 2.2), (rr + .8, each + .9), (rr - .4, each + .9), (rr - .4, each - .3), (rr - foot * .11, each)], "PODIUM", 72)
        for q in range(72):
            a0, a1 = TAU * q / 72, TAU * (q + 1) / 72
            wide, floors = TAU * rr / 72 / 2.6, (each - 4.2) / storey
            g = rr - 2.4
            m.face([(g * math.cos(a0), g * math.sin(a0), z + 1.5), (g * math.cos(a1), g * math.sin(a1), z + 1.5), (g * math.cos(a1), g * math.sin(a1), z + each - 2.6),
                    (g * math.cos(a0), g * math.sin(a0), z + each - 2.6)], "TOWERGLASS", uv=[(q * wide, lvl * 9), ((q + 1) * wide, lvl * 9), ((q + 1) * wide, lvl * 9 + floors), (q * wide, lvl * 9 + floors)])
            if q % 2 == lvl % 2:  # piers between the bays
                c, s, half = math.cos(a0), math.sin(a0), 1.1
                p = [(rr * c - half * s, rr * s + half * c), ((rr - 3) * c - half * s, (rr - 3) * s + half * c), ((rr - 3) * c + half * s, (rr - 3) * s - half * c), (rr * c + half * s, rr * s - half * c)]
                m.face([(*p[3], z + 1.4), (*p[0], z + 1.4), (*p[0], z + each - 2.2), (*p[3], z + each - 2.2)], "TOWERSHELL")
                m.face([(*p[0], z + 1.4), (*p[1], z + 1.4), (*p[1], z + each - 2.2), (*p[0], z + each - 2.2)], "TOWERSHELL")
                m.face([(*p[2], z + 1.4), (*p[3], z + 1.4), (*p[3], z + each - 2.2), (*p[2], z + each - 2.2)], "TOWERSHELL")
            if r.random() < .5:  # strips of light along the terrace behind the parapet
                w = TAU * r.uniform(.2, .42) / 72
                k = rr - foot * .11 + .3
                e = [(k * math.cos(a0 + d * w), k * math.sin(a0 + d * w)) for d in (-1, 1)]
                m.face([(*e[0], z + each + .3), (*e[1], z + each + .3), (*e[1], z + each + 3.0), (*e[0], z + each + 3.0)], "TOWERGLASS", uv=[(q * 3, lvl), (q * 3 + 2, lvl), (q * 3 + 2, lvl + 1), (q * 3, lvl + 1)])


def crown(m, r, H, shaft, t, ends, phase, rib_pt):
    """The open frame left where the head came down: columns, beams, some slabs; higher on one side."""
    bay, floor = 9.0, 7.0
    n = int(shaft * 2 / bay)
    z0 = H * (t["head"] - .07)
    ax, ay = math.cos(phase + 1), math.sin(phase + 1)
    up = {}
    for i in range(n + 1):
        for j in range(n + 1):
            x, y = (i - n / 2) * bay, (j - n / 2) * bay
            d = math.hypot(x, y) / shaft
            if d < .97:
                slope = .5 + .5 * (x * ax + y * ay) / shaft
                room = ((.90 if t["horns"] else 1.0) - t["head"] + .07) * H / floor
                up[i, j] = max(2, int(room * (1.02 - .55 * slope - .12 * d) * r.uniform(.82, 1.12)))
    at = lambda i, j: ((i - n / 2) * bay, (j - n / 2) * bay)
    for (i, j), k in up.items():
        x, y = at(i, j)
        lean = r.uniform(-.4, .4)
        m.box(x - .75, x + .75, y - .75, y + .75, z0, z0 + k * floor, "TOWERFRAME", skip="-z")
        for _ in range(3):
            m.bar((x + r.uniform(-.6, .6), y + r.uniform(-.6, .6), z0 + k * floor), (x + lean * 2 + r.uniform(-1, 1), y + r.uniform(-1, 1), z0 + k * floor + r.uniform(2, 8)), .16, "TOWERFRAME")
        for di, dj in ((1, 0), (0, 1)):
            if (i + di, j + dj) not in up:
                continue
            x1, y1 = at(i + di, j + dj)
            for q in range(1, min(k, up[i + di, j + dj]) + 1):
                if r.random() < .93:
                    z = z0 + q * floor
                    m.box(min(x, x1) - .4, max(x, x1) + .4, min(y, y1) - .4, max(y, y1) + .4, z - 1.3, z, "TOWERFRAME")
        if all((i + a, j + b) in up for a, b in ((1, 0), (0, 1), (1, 1))):
            low = min(up[i, j], up[i + 1, j], up[i, j + 1], up[i + 1, j + 1])
            for q in range(1, low + 1):
                if r.random() < (.95 if q < low - 2 else .5):
                    z = z0 + q * floor
                    m.box(x, x + bay, y, y + bay, z - .5, z, "TOWERSHELL")
                outer = math.hypot(x + bay / 2, y + bay / 2) > shaft * .66
                if outer and q < low and r.random() < .5:  # leftover wall panels
                    z = z0 + (q - 1) * floor
                    hh = r.choice((floor - 1.3, floor * .5, floor - 1.3))
                    sx = x + bay if x + bay / 2 > 0 else x
                    sy = y + bay if y + bay / 2 > 0 else y
                    if abs(x) > abs(y):
                        m.box(sx - .25, sx + .25, y, y + bay, z, z + hh, "TOWERSHELL")
                    else:
                        m.box(x, x + bay, sy - .25, sy + .25, z, z + hh, "TOWERSHELL")


def horn(m, H, shaft, a, z0, length, w):
    """A curved blade that leans out and then hooks back in over the head."""
    ca, sa = math.cos(a), math.sin(a)

    def at(u, v, back):
        z = z0 + length * v
        rr = shaft * (1.04 + .62 * math.sin(v * 2.3) - .78 * v ** 3.2)
        half = w * (1 - v ** 2.4) * .95 + .6
        d = rr - back * (10 * (1 - v) + 1.5)
        off = (u * 2 - 1) * half
        return d * ca - off * sa, d * sa + off * ca, z
    for f in (lambda u, v: at(u, v, 0), lambda u, v: at(1 - u, v, 1), lambda u, v: at(0, v, 1 - u), lambda u, v: at(1, v, u)):
        m.grid(f, 4, 26, "TOWERSHELL")


def greens(m, r, H, shaft, foot, t, ends, rib_pt):
    """Vines spill from every broken edge; shrubs hold the ledges. Leaf masses are loose quads, two to four metres each."""
    def leaf(x, y, z, s, shade):
        a, b = r.uniform(0, TAU), r.uniform(-.9, .9)
        ux, uy = math.cos(a) * s, math.sin(a) * s
        vx, vy, vz = -math.sin(a) * s * b, math.cos(a) * s * b, s * (1.1 - abs(b) * .5)
        c = (shade * r.uniform(.85, 1.2), shade, shade * r.uniform(.7, 1.0))
        m.face([(x - ux, y - uy, z), (x - vx * .4, y - vy * .4, z - vz), (x + ux, y + uy, z - .2 * s), (x + vx, y + vy, z + vz)], "TOWERLEAF", c)

    def hang(x, y, z, length, spread):
        ox, oy = x / math.hypot(x, y), y / math.hypot(x, y)
        for _ in range(int(3 + spread * 1.6)):
            sx, sy = r.uniform(-spread, spread), r.uniform(-spread, spread)
            l = length * r.uniform(.25, 1) ** 1.3
            q = 0.0
            shade = r.uniform(.55, 1.25)
            while q < l:
                thin = 1 - .6 * q / l
                leaf(x + sx - oy * .4 * math.sin(q * .3) + ox * 1.2, y + sy + ox * .4 * math.sin(q * .3) + oy * 1.2, z - q, r.uniform(.9, 1.9) * thin, shade * r.uniform(.7, 1.2))
                q += r.uniform(.7, 1.6)

    def bush(x, y, z, s):
        shade = r.uniform(.6, 1.2)
        for _ in range(int(16 * s)):
            a, d = r.uniform(0, TAU), s * r.uniform(0, 1) ** .5 * 2.4
            leaf(x + d * math.cos(a), y + d * math.sin(a), z + r.uniform(0, 1) * s * 1.6 * (1 - d / (s * 2.6)), r.uniform(1.0, 2.0), shade * r.uniform(.6, 1.2))
    N = t["ribs"]
    for i in range(N):
        for s in range(9):
            side = -1 + 2 * (s + r.random()) / 9
            x, y, z = rib_pt(i, ends[i], side, 0)
            if r.random() < .92:
                hang(x, y, z + 1, r.uniform(20, 95), r.uniform(2, 5.5))
            if r.random() < .5:
                bush(x, y, z, r.uniform(1.2, 2.6))
        for _ in range(5):  # ledges on the ribs
            z = r.uniform(.22, ends[i] - .04)
            x, y, zz = rib_pt(i, z, r.uniform(-1, 1), -.4)
            bush(x, y, zz, r.uniform(.8, 1.6))
            hang(x, y, zz, r.uniform(12, 46), r.uniform(1.2, 3))
    z0 = H * (t["head"] - .07)
    for _ in range(70):  # over the frame
        a = r.uniform(0, TAU)
        d = shaft * r.uniform(.72, .98)
        z = z0 + 7.0 * r.randint(1, 8)
        bush(d * math.cos(a), d * math.sin(a), z, r.uniform(1, 2.4))
        if r.random() < .85:
            hang(d * math.cos(a) * 1.02, d * math.sin(a) * 1.02, z, r.uniform(10, 50), r.uniform(1.2, 3))
    for _ in range(110):  # gardens on the terraces
        a = r.uniform(0, TAU)
        lvl = r.randrange(3)
        d = foot * (1.40, 1.31, 1.19)[lvl] - r.uniform(0, 4)
        bush(d * math.cos(a), d * math.sin(a), H * BASE * (.34, .52, .80)[lvl] + 1, r.uniform(1.4, 3.6))
