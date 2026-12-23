"""The Concord's six-wheeled carrier, parked in the garrison's yard and under repair in a bay. Its plate is the imperial ship's own (tools/imperial/make_sheets.py
on branch bhmdtz, IS_White, IS_Grey, IS_Dark, IS_Steel): slots VN_HULL*, laid by UVs in metres with v up the plate, so that the sheets' streaks run down.
Big plates take 2 m a repeat; bolts, hinges and handles .45 m, or they would look plain."""
import math
import random

import venue_lamps
from venue_shapes import (TAU, X, Y, Z, at, between, cross, emblem, front, lathe, prism, rect, slab, stud, tube_text, unit)

HULLS = {"VN_WHITE": "VN_HULL", "VN_GREY": "VN_HULLGREY", "VN_DARKM": "VN_HULLDARK", "VN_STEEL": "VN_HULLSTEEL"}


def ship_plate(m, start, r):
    """Every face added since `start` (a face count) in white, grey, dark or steel gets the ship's plate, each part its own spot of the sheet and its own tone."""
    root = list(range(len(m.v)))

    def find(i):
        while root[i] != i:
            root[i] = root[root[i]]
            i = root[i]
        return i
    spots = {}
    for k in range(start, len(m.f)):  # corners at one place belong to one part
        for i in m.f[k]:
            j = spots.setdefault((tuple(round(q, 3) for q in m.v[i]), m.m[k]), i)
            root[find(i)] = find(j)
    size = {}
    for k in range(start, len(m.f)):
        for i in m.f[k]:
            b = size.setdefault(find(i), [list(m.v[i]), list(m.v[i])])
            for q in range(3):
                b[0][q], b[1][q] = min(b[0][q], m.v[i][q]), max(b[1][q], m.v[i][q])
    look = {}
    for k in range(start, len(m.f)):
        name = HULLS.get(m.mats[m.m[k]])
        if not name:
            continue
        p = [m.v[i] for i in m.f[k]]
        part = find(m.f[k][0])
        if part not in look:
            big = sorted(b - a for a, b in zip(*size[part]))
            t = r.uniform(.80, 1.0)
            look[part] = 2.0 if big[1] > .22 else .45, r.random(), r.random(), (t, t * r.uniform(.95, .985), t * r.uniform(.86, .93))
        tile, u0, v0, tone = look[part]
        n = [0, 0, 0]
        for a, b in zip(p, p[1:] + p[:1]):
            n = [n[0] + (a[1] - b[1]) * (a[2] + b[2]), n[1] + (a[2] - b[2]) * (a[0] + b[0]), n[2] + (a[0] - b[0]) * (a[1] + b[1])]
        n = unit(n) if any(abs(q) > 1e-9 for q in n) else (0, 0, 1)
        u = unit(cross(Z, n)) if abs(n[2]) < .95 else X
        w = cross(n, u)
        m.m[k] = m.mat(name)
        m.uv[k] = [(sum(a * b for a, b in zip(q, u)) / tile + u0, sum(a * b for a, b in zip(q, w)) / tile + v0) for q in p]
        m.c[k] = tuple(a * b for a, b in zip(m.c[k], tone))


def wheel(m, x, y, s, r):
    """Tyre with 26 blocks a side, ribbed wall, sunk hub with a planet housing, ten nuts, a hose to the valve. Half a metre in radius."""
    k0 = len(m.v)
    lathe(m, 0, 0, 0, [(.24, .05), (.30, .0), (.33, .035), (.36, .02), (.40, .035), (.43, .03), (.465, .07), (.475, .1), (.475, .3), (.45, .36), (.0, .36)], "VN_MAT", 36)
    lathe(m, 0, 0, 0, [(.0, -.05), (.085, -.05), (.1, -.03), (.105, .02), (.15, .04), (.16, .075), (.215, .08), (.235, .02), (.255, .02), (.262, .055)], "VN_DARKM", 28)
    lathe(m, 0, 0, 0, [(.0, -.066), (.045, -.066), (.052, -.05)], "VN_GOLD", 12)
    turn = r.uniform(0, 1)
    for k in range(10):
        g = TAU * k / 10 + turn
        lathe(m, .187 * math.cos(g), .187 * math.sin(g), .04, [(.0, 0), (.012, 0), (.014, .01), (.014, .04)], "VN_STEEL", 6)
    for k in range(26):  # tread blocks, left and right row out of step, wrapped over the shoulder
        for lo, hi, d in ((.055, .19, 0), (.21, .345, .5)):
            g, h = TAU * (k + d) / 26 + turn, TAU / 26 * .33
            q = []
            for z, rad in ((lo, .47 if lo < .1 else .50), (hi, .50 if hi < .3 else .47)):
                q.append([(rad * math.cos(g + a), rad * math.sin(g + a), z) for a in (-h, h)])
                q.append([(.44 * math.cos(g + a), .44 * math.sin(g + a), z) for a in (-h, h)])
            (a, b), (c, d2), (e, f), (i, j) = q
            for face in ([a, b, f, e], [b, a, c, d2], [e, f, j, i], [a, e, i, c], [f, b, d2, j]):
                m.face(face, "VN_MAT")
    m.tube([(.1, 0, -.02), (.17, .03, .0), (.2, .05, .03)], .008, "CABLE", 5)
    between(m, k0, lambda a, b, h: (x + s * (.16 - h), y + a * s, .5 + b))


def grab(m, fr, a0, a1, b, d, out=.05, up=False):
    p = [(a0, b), (a1, b)] if not up else [(b, a0), (b, a1)]
    m.tube([at(fr, *p[0], d), at(fr, *p[0], d + out), at(fr, *p[1], d + out), at(fr, *p[1], d)], .009, "VN_STEEL", 6)


def armour(m, r, fr, pts, t, d=0.0, mat="VN_WHITE", step=.3):
    """One heavy plate, its bolts in from every edge on washers."""
    slab(m, fr, pts, t, mat, .016, d, edge="VN_STEEL" if mat == "VN_DARKM" else None)
    n = len(pts)
    cx, cz = sum(p[0] for p in pts) / n, sum(p[1] for p in pts) / n
    for (ax, az), (bx, bz) in zip(pts, pts[1:] + pts[:1]):
        k = round(math.hypot(bx - ax, bz - az) / step)
        for i in range(k):
            f = (i + .5) / k
            x, z = ax + (bx - ax) * f, az + (bz - az) * f
            e = math.hypot(cx - x, cz - z) or 1
            stud(m, fr, x + (cx - x) / e * .05, z + (cz - z) / e * .05, d + t, .013)


def carrier(m, r, x, y):
    """Bow to -Y, 5.6 x 2.6 m, 2.9 m to the sensor's top; origin on the ground under its middle."""
    first = len(m.f)
    L, W = 5.6, 1.28
    B, S = -L / 2, L / 2
    # The dark core, then armour in overlapping plates with the core showing between them.
    side = [(B, .95), (B + .5, .55), (S - .1, .55), (S, 1.0), (S - .1, 1.92), (B + 1.55, 1.92), (B + .1, 1.22)]
    slab(m, ((x - W, y, 0), Y, Z), side, 2 * W, "VN_DARKM", .06)
    wheels = [B + 1.08 + 1.72 * i for i in range(3)]
    for s in (-1, 1):
        sd = ((x + s * W, y, 0), Y, Z) if s > 0 else ((x + s * W, y, 0), (0, -1, 0), Z)

        def poly(q, s=s):
            return q if s > 0 else [(-a, b) for a, b in q][::-1]
        cuts = [B + 1.62, B + 2.62, B + 3.5, B + 4.55, S - .14]
        armour(m, r, sd, poly([(B + .3, 1.2), (cuts[0] - .02, 1.2), (cuts[0] - .02, 1.88), (B + 1.5, 1.88), (B + .3, 1.32)]), .075)
        for k, (a, b) in enumerate(zip(cuts, cuts[1:])):
            c = .1 if k % 2 else .0
            armour(m, r, sd, poly(rect(a + .02, b - .02, 1.2, 1.88, c, "ac")), (.075, .055, .085, .06)[k], mat=("VN_WHITE", "VN_GREY", "VN_WHITE", "VN_WHITE")[k])
        # a second skin bolted over the middle, standing off on spacers
        for a, b in ((B + 2.72, B + 3.42),):
            armour(m, r, sd, poly(rect(a, b, 1.28, 1.8, .1)), .05, .1, step=.22)
        for c in wheels:  # guards of three plates over each wheel, a dark well behind
            slab(m, sd, poly([(c - .62, .58), (c + .62, .58), (c + .62, 1.02), (c + .4, 1.17), (c - .4, 1.17), (c - .62, 1.02)]), .012, "DARK", .002)
            for q in ([(c - .72, .86), (c - .58, .86), (c - .39, 1.08), (c - .43, 1.2)], [(c - .42, 1.09), (c + .42, 1.09), (c + .45, 1.2), (c - .45, 1.2)], [(c + .43, 1.2), (c + .39, 1.08), (c + .58, .86), (c + .72, .86)]):
                slab(m, sd, poly(q), .33, "VN_GREY", .02)
            slab(m, sd, poly([(c - .4, 1.185), (c + .4, 1.185), (c + .4, 1.215), (c - .4, 1.215)]), .345, "VN_STEEL", .006)
            wheel(m, x + s * W, y + c, s, r)
            for q in (-1, 1):  # spring legs behind the wheel
                m.tube([at(sd, s * (c + .3 * q), 1.05, .03), at(sd, s * (c + .1 * q), .55, .03)], .045, "VN_STEEL", 10)
        for a, b in zip([B + .55] + [c + .74 for c in wheels], [c - .74 for c in wheels] + [S - .2]):  # sills between the wheels
            if b - a > .14:
                armour(m, r, sd, poly(rect(a, b, .6, 1.12, .04)), .1, mat="VN_GREY", step=.25)
        # door: frame, leaf, hinges, handle, a small thick window, a step below
        c = s * (B + 2.12)
        slab(m, sd, rect(c - .42, c + .42, 1.21, 1.87, .1), .03, "VN_STEEL", .01, .055)
        slab(m, sd, rect(c - .37, c + .37, 1.25, 1.83, .08), .05, "VN_WHITE", .018, .06)
        for h in (1.36, 1.7):
            m.tube([at(sd, c - .4, h - .06, .11), at(sd, c - .4, h + .06, .11)], .022, "VN_STEEL", 8)
            slab(m, sd, rect(c - .4, c - .2, h - .02, h + .02), .02, "VN_STEEL", .005, .108)
        slab(m, sd, rect(c - .1, c + .2, 1.6, 1.74, .03), .025, "VN_STEEL", .008, .108)
        slab(m, sd, rect(c - .07, c + .17, 1.63, 1.71, .015), .006, "G_VISOR", .002, .133)
        grab(m, sd, c + .16, c + .3, 1.45, .11)
        for q in (-.2, .2):
            m.tube([at(sd, c + q, 1.2, .1), at(sd, c + q, .72, .2)], .012, "VN_STEEL", 6)
        slab(m, sd, rect(c - .24, c + .24, .7, .73), .3, "VN_STEEL", .008, .05)
        emblem(m, sd, s * (B + 4.0), 1.56, .19, .088)
        tube_text(m, sd, "C-14", s * (B + 4.95) - .33, 1.5, .2, "DARK", .011, .068, n=4)
        # upper edge: a gold line, grab rails, stowage straps, lamps at the corners
        slab(m, sd, poly(rect(B + 1.7, S - .16, 1.895, 1.915)), .05, "VN_GOLD", .005, .0)
        for a in (B + 3.7, B + 4.75):
            grab(m, sd, *sorted((s * a, s * (a + .6))), 1.83, .06, .06)
        slab(m, sd, rect(s * (S - .28) - .05, s * (S - .28) + .05, 1.3, 1.42, .015), .1, "VN_STEEL", .01, .05)
        venue_lamps.marker(m, sd, s * (S - .28), 1.36, .15, .07, .09)
    # Bow: a steep lower plate with hooks, the long upper one with the driver's flap, vision blocks and a splash board.
    low = ((x, y + B + .25, .75), X, unit((0, -.78, .62)))
    armour(m, r, low, rect(-W + .1, W - .1, -.28, .3, .1), .06, mat="VN_GREY")
    for s in (-1, 1):
        slab(m, low, rect(s * .8 - .07, s * .8 + .07, -.1, .1, .02), .09, "VN_STEEL", .012, .06)
        m.tube([at(low, s * .8 - .05, 0, .13), at(low, s * .8 - .05, -.03, .24), at(low, s * .8 + .05, -.03, .24), at(low, s * .8 + .05, 0, .13)], .02, "VN_CRIMSON", 8)
    bow = ((x, y + B + .06, 1.22), X, (0, math.cos(.46), math.sin(.46)))
    for a, b, q in ((-W + .06, -.5, .06), (-.48, .48, .085), (.5, W - .06, .06)):
        armour(m, r, bow, rect(a, b, .05, 1.5, .07), q)
    slab(m, bow, rect(-.4, .4, .75, 1.38, .08), .04, "VN_WHITE", .014, .085)
    for a in (-.27, 0, .27):
        slab(m, bow, rect(a - .12, a + .12, 1.12, 1.27, .02), .06, "VN_STEEL", .012, .12)
        slab(m, bow, rect(a - .09, a + .09, 1.15, 1.24, .01), .008, "G_VISOR", .002, .18)
    for a in (-.28, .28):
        m.tube([at(bow, a - .07, .76, .13), at(bow, a + .07, .76, .13)], .024, "VN_STEEL", 8)
    grab(m, bow, -.12, .12, .9, .125)
    for s in (-1, 1):
        slab(m, bow, [(s * .05, .52), (s * 1.1, .3), (s * 1.1, .33), (s * .05, .55)] if s > 0 else [(-1.1, .3), (-.05, .52), (-.05, .55), (-1.1, .33)], .13, "VN_STEEL", .008, .06)
        # Headlamps: one bowl either side in a fork of its own, looking a little down and out, a hood over it against the sky.
        c = (x + s * .95, y + B + .14, 1.47)
        venue_lamps.beam(m, c, (s * .06, -1, -.07), .125, .13, guard=2, on=s < 0)
        venue_lamps.yoke(m, c, (s * .06, -1, -.07), .125, (x + s * .95, y + B + .3, 1.32))
        k0 = len(m.v)
        m.grid(lambda u, v: (.158 * math.cos(math.pi * (.08 + .84 * u)), -.09 + .2 * v, .158 * math.sin(math.pi * (.08 + .84 * u))), 14, 1, "VN_HULLDARK")
        m.grid(lambda u, v: (.152 * math.cos(math.pi * (.92 - .84 * u)), -.09 + .2 * v, .152 * math.sin(math.pi * (.92 - .84 * u))), 14, 1, "VN_DARKM")
        between(m, k0, lambda a, b, h, c=c: (c[0] + a, c[1] + b, c[2] + h))
        venue_lamps.bulkhead(m, front(y + B + .34, x + s * .68, 1.46), 0, 0, 0, .45)  # the small one for convoys
        m.tube([(x + s * .95, y + B + .28, 1.4), (x + s * .95, y + B + .34, 1.33)], .03, "VN_STEEL", 8)
    m.tube([at(bow, -1.05, .16, .1), at(bow, -.4, .12, .12), at(bow, .35, .19, .12), at(bow, 1.05, .15, .1)], .017, "CABLE", 8)  # tow rope
    # Roof: plates, hatches, the engine's grilles and its exhaust.
    top = ((x, y, 1.92), X, Y)
    for a, b, c, d in ((-W + .05, -.02, B + 1.62, B + 2.2), (.02, W - .05, B + 1.62, B + 2.2), (-W + .05, W - .05, S - 1.02, S - .2)):
        armour(m, r, top, rect(a, b, c, d, .05), .035, mat="VN_GREY")
    for s in (-1, 1):
        slab(m, top, rect(s * .62 - .42, s * .62 + .42, S - .92, S - .32, .05), .05, "VN_STEEL", .012, .035)
        for k in range(9):
            q = S - .87 + .062 * k
            slab(m, ((x, y + q, 1.99), X, unit((0, .7, .7))), rect(s * .62 - .36, s * .62 + .36, 0, .06), .008, "VN_DARKM", .003)
    m.tube([(x + 1.0, y + S - 1.1, 1.95), (x + 1.0, y + S - 1.1, 2.14), (x + 1.0, y + S - .95, 2.24), (x + 1.0, y + S - .45, 2.24)], .065, "RUST", 12)
    for k in range(7):
        k0 = len(m.v)
        lathe(m, 0, 0, 0, [(.088, 0), (.094, .01), (.094, .03), (.088, .04)], "VN_STEEL", 12)
        between(m, k0, lambda a, b, h, k=k: (x + 1.0 + a, y + S - .92 + .06 * k + h, 2.24 + b))
    # Turret: a ring, eight sloping plates, a mantlet, a gun with a sleeve and a brake, smoke tubes, a sight, a hatch.
    ty = y + B + 3.05
    lathe(m, x, ty, 1.92, [(.8, 0), (.8, .05), (.76, .08), (.7, .08)], "VN_STEEL", 40)
    for k in range(28):
        g = TAU * k / 28
        lathe(m, x + .78 * math.cos(g), ty + .78 * math.sin(g), 1.97, [(.014, 0), (.014, .015), (.0, .017)], "VN_STEEL", 6)
    foot = [(-.36, -.82), (.36, -.82), (.74, -.3), (.74, .42), (.5, .78), (-.5, .78), (-.74, .42), (-.74, -.3)]
    head = [(-.3, -.58), (.3, -.58), (.54, -.22), (.54, .36), (.4, .62), (-.4, .62), (-.54, .36), (-.54, -.22)]
    for k in range(8):
        a, b, c, d = foot[k], foot[(k + 1) % 8], head[(k + 1) % 8], head[k]
        p = [(x + q[0], ty + q[1], h) for q, h in ((a, 2.0), (b, 2.0), (c, 2.46), (d, 2.46))]
        m.face(p, "VN_DARKM")
        u = unit(tuple(q - w for q, w in zip(p[1], p[0])))
        n = unit(cross(u, tuple(q - w for q, w in zip(p[3], p[0]))))
        w = cross(n, u)
        fr = (p[0], u, w)
        flat2 = [(sum((q[i] - p[0][i]) * u[i] for i in range(3)), sum((q[i] - p[0][i]) * w[i] for i in range(3))) for q in p]
        c0 = (sum(q[0] for q in flat2) / 4, sum(q[1] for q in flat2) / 4)
        armour(m, r, fr, [(c0[0] + (a - c0[0]) * .955, c0[1] + (b - c0[1]) * .95) for a, b in flat2], .055 if k % 2 else .04, mat="VN_GREY" if k in (3, 5) else "VN_WHITE", step=.2)
    m.face([(x + a, ty + b, 2.46) for a, b in head], "VN_DARKM")
    armour(m, r, ((x, ty, 2.46), X, Y), [(a * .95, b * .95) for a, b in head], .03, mat="VN_GREY", step=.25)
    prism(m, [(x + a, ty + b) for a, b in rect(-.2, .2, -.98, -.6, .07)], 2.08, 2.42, "VN_GREY", .04)
    k0 = len(m.v)
    lathe(m, 0, 0, 0, [(.14, 0), (.14, .1), (.11, .14), (.1, .5), (.075, .55), (.062, 1.5), (.062, 1.62)], "VN_WHITE", 18)
    lathe(m, 0, 0, 1.6, [(.06, 0), (.092, .02), (.092, .1), (.066, .115), (.066, .15), (.092, .165), (.092, .25), (.075, .27), (.034, .27), (.034, .1)], "VN_STEEL", 18)
    for h in (.2, .34, .48):
        lathe(m, 0, 0, h, [(.1, 0), (.115, .006), (.115, .03), (.1, .036)], "VN_GOLD" if h > .4 else "VN_STEEL", 18)
    between(m, k0, lambda a, b, h: (x + a, ty - .95 - h, 2.25 + b))
    m.tube([(x + .15, ty - .9, 2.17), (x + .15, ty - 1.35, 2.17)], .022, "VN_STEEL", 8)
    for s in (-1, 1):
        for k in range(3):
            c = (x + s * (.66 + .02 * k), ty - .16 + .15 * k, 2.22)
            m.tube([c, (c[0] + s * .17, c[1] - .07, c[2] + .13)], .038, "VN_DARKM", 10)
        slab(m, ((x + s * .62, ty, 0), Y if s > 0 else (0, -1, 0), Z), rect(*sorted((s * -.24, s * .24)), 2.12, 2.24, .02), .05, "VN_STEEL", .01)
        grab(m, ((x, ty, 2.49), Y, X) if s > 0 else ((x, ty, 2.49), (0, -1, 0), (-1, 0, 0)), -.2, .2, .44, 0, .05)
    lathe(m, x + .2, ty + .2, 2.49, [(.25, 0), (.25, .05), (.22, .07), (.2, .07)], "VN_STEEL", 24)
    lathe(m, x + .2, ty + .2, 2.54, [(.2, 0), (.2, .04), (.17, .06), (.0, .07)], "VN_WHITE", 24)
    m.tube([(x + .38, ty + .43, 2.56), (x + .02, ty + .43, 2.56)], .02, "VN_STEEL", 8)
    grab(m, ((x + .2, ty, 2.6), X, Y), -.07, .07, .12, 0, .04)
    prism(m, [(x - .27 + a, ty - .28 + b) for a, b in rect(-.13, .13, -.13, .15, .04)], 2.49, 2.78, "VN_GREY", .02)  # the sight, its glass to the bow
    slab(m, front(ty - .41, x - .27), rect(-.09, .09, 2.58, 2.73, .02), .015, "VN_STEEL", .004)
    slab(m, front(ty - .425, x - .27), rect(-.07, .07, 2.6, 2.71, .015), .006, "G_VISOR", .002)
    lathe(m, x - .27, ty - .27, 2.78, [(.06, 0), (.06, .03), (.09, .05), (.09, .1), (.05, .14), (.0, .15)], "VN_DARKM", 16)
    # Stern: a ramp door with ribs, hinges and a ladder rung, tail lamps, two cans.
    st = ((x, y + S + .11, 0), (-1, 0, 0), unit((0, -.11, 1)))
    armour(m, r, st, rect(-.72, .72, 1.02, 1.84, .1), .07)
    for a in (-.45, 0, .45):
        slab(m, st, rect(a - .04, a + .04, 1.1, 1.74), .035, "VN_GREY", .012, .07)
    for s in (-1, 1):
        m.tube([at(st, s * .55 - .1, 1.0, .06), at(st, s * .55 + .1, 1.0, .06)], .035, "VN_STEEL", 10)
        slab(m, st, rect(s * 1.0 - .13, s * 1.0 + .13, 1.1, 1.55, .03), .16, "VN_NAVY" if s > 0 else "VN_GREY", .03, .02)
        slab(m, st, rect(s * 1.0 - .15, s * 1.0 + .15, 1.28, 1.32), .185, "VN_STEEL", .006, .0)
        slab(m, st, rect(s * 1.0 - .08, s * 1.0 + .08, 1.65, 1.75, .02), .05, "VN_STEEL", .01, .0)
        venue_lamps.marker(m, st, s * 1.0, 1.7, .05, .12, .06, (1, .12, .06))
    ship_plate(m, first, r)
