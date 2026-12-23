"""The Harbour Bowl's pieces (VN_ST_*): an amphitheatre in the manner of the old ones, cast by engineers: three storeys of arches and a closed
fourth, one side fallen, patched sails on masts over the benches, bars and betting windows under the arches, a sand pit with hatches. The
outer wall's shapes are in venue_arches.py. Placed by CityVenueStadium.cpp: every bay piece has its origin on the pit's long axis (or where a
round end turns), looks out along -Y, and comes as _S (straight, 8.6 m) and _R (a twelve-degree bay of a round end).
"""
import json
import math
import os
import random

from kit import Mesh
from venue_arches import FREE, HALF, SPRING, STOREY, THICK, arch_ring, attic, hoarding, inner_face, openings, pylon, ragged, storey
from venue_shapes import (TAU, X, Y, Z, at, between, block, bulkhead_lamp, cloth_panel, conduits, downpipe, emblem, flat, front, hull, inset, lathe, left, lit_door, oblong_hull, pipe_run, plates, prism, rect, right, slab, star, stud, studs, sweep, text_wide, tube_text, turn_about)

BAY, OUT, PIT = 8.6, 41.07, 18.0
ROWS, DEEP, RISE, FIRST = 20, .88, .46, 2.05
TAN = math.tan(math.radians(6))
WALL = [("VN_BONE", 5), ("VN_WHITE", 2), ("VN_GREY", 1.4)]
_figures = None


def half(rnd, r):
    return r * TAN if rnd else BAY / 2


def bent(m, rnd, start=0):
    """Straight work drawn at the outer wall, pulled to the taper of a round bay."""
    if rnd:
        between(m, start, lambda x, y, z: (x / (BAY / 2) * -y * TAN, y, z))
        for h in getattr(m, "hulls", []):
            h[0::3] = [round(x / (BAY / 2) * -y * TAN, 2) for x, y in zip(h[0::3], h[1::3])]
    return m


def seat(m, x, y, z, r):
    """A shell of pressed metal on one leg; its colour has faded in the sun, some are patched with another."""
    mat = "VN_SEAT" if r.random() < .9 else r.choice(("VN_GREY", "VN_WHITE", "SHUTTER"))
    w, t = .215, .02
    prof = [(-.21, .43), (-.05, .405), (.13, .41), (.185, .46), (.215, .62), (.235, .80)]
    for side, rev in ((0, False), (t, True)):
        for a, b in zip(prof, prof[1:]):
            q = [(x - w, y - a[0] - side * .5, z + a[1] - side), (x + w, y - a[0] - side * .5, z + a[1] - side), (x + w, y - b[0] - side * .5, z + b[1] - side), (x - w, y - b[0] - side * .5, z + b[1] - side)]
            m.face(q[::-1] if not rev else q, mat)
    m.box(x - .03, x + .03, y - .03, y + .05, z, z + .40, "VN_DARKM", skip="-z+z")


def stand(rnd, gate):
    """Twenty rows on cast steps, seats, an aisle with half steps and a rail, the pit wall in front with painted boards."""
    r = random.Random(5 + 2 * rnd + gate)
    m = Mesh()
    first = 9 if gate else 0
    for i in range(first, ROWS):
        a, b, z = PIT + DEEP * i, PIT + DEEP * (i + 1), FIRST + RISE * i
        ha, hb = half(rnd, a), half(rnd, b)
        m.face([(-hb, -b, z), (hb, -b, z), (ha, -a - .025, z), (-ha, -a - .025, z)][::-1], "VN_TREAD")
        if i > first or not gate:
            m.face([(-ha, -a, z), (-ha, -a, z - RISE), (ha, -a, z - RISE), (ha, -a, z)], "VN_BONE")
        m.face([(-ha, -a - .025, z), (-ha, -a, z - .025), (ha, -a, z - .025), (ha, -a - .025, z)], "VN_STEEL")  # worn nosing
        x0 = -half(rnd, a) + .06
        aisle = x0 + .72
        block(m, x0, aisle, -a - .44, -a - .02, z, z + RISE / 2, "VN_TREAD", .015) if i < ROWS - 1 else None  # half steps
        n = int((ha - .35 - (-ha + .95)) / .56 + 1)
        for k in range(n):
            if r.random() > .035:
                seat(m, -ha + .95 + .56 * k, -a - .62, z, r)
            else:  # gone: two bolts and a stump are left
                m.box(-ha + .95 + .56 * k - .03, -ha + .95 + .56 * k + .03, -a - .64, -a - .56, z, z + .07, "VN_STEEL")
        if i % 4 == 1:  # rail beside the aisle
            q = aisle + .03
            m.tube([(q, -a - .1, z), (q, -a - .1, z + .95), (q, -a - 2.2 * DEEP, z + .95 + 1.9 * RISE), (q, -a - 2.2 * DEEP, z + 2 * RISE)], .021, "VN_STEEL", 7)
            m.tube([(q, -a - 1.1 * DEEP, z + RISE), (q, -a - 1.1 * DEEP, z + .97 + .95 * RISE)], .017, "VN_STEEL", 6)
    # wall behind the last row, with a rail on the gallery
    b, z = PIT + DEEP * ROWS, FIRST + RISE * ROWS
    h = half(rnd, b)
    block(m, -h, h, -b - .22, -b, z - 1.2, z + .82, "VN_BONE", .03)
    block(m, -h, h, -b - .27, -b + .05, z + .82, z + .9, "VN_GREY", .015)
    m.tube([(-h, -b - .1, z + 1.12), (h, -b - .1, z + 1.12)], .026, "VN_STEEL", 8)
    for k in range(4):
        x = -h + 2 * h * (k + .5) / 4
        m.tube([(x, -b - .1, z + .88), (x, -b - .1, z + 1.12)], .017, "VN_STEEL", 6)
    h = half(rnd, PIT)
    inner = ((0, -PIT, 0), (-1, 0, 0), Z)  # towards the pit
    if not gate:
        block(m, -h, h, -PIT - .3, -PIT + .02, 0, FIRST + .02, "VN_DARKM", .02)
        n = 4 if not rnd else 2
        for k in range(n):  # painted boards, each with a team's stripe, scuffed by a hundred bouts
            x0, x1 = -h + 2 * h * k / n + .03, -h + 2 * h * (k + 1) / n - .03
            slab(m, inner, rect(x0, x1, .16, 1.34, .09, "bd"), .05, "VN_SEAT" if k % 2 else "VN_WHITE", .015, .02, edge="VN_STEEL")
            slab(m, inner, rect(x0 + .12, x1 - .12, .42, .60), .008, "VN_GREY" if k % 2 else "VN_SEAT", .003, .07)
            if k % 2:
                star(m, inner, (x0 + x1) / 2, .95, .19, .012, "VN_GOLD", .07, ring=False)
            studs(m, inner, x0, x1, .16, 1.34, .07, .3, .05)
        slab(m, inner, rect(-h, h, 1.42, 1.74), .09, "VN_BONE", .03, .02)
        slab(m, inner, rect(-h + .1, h - .1, 1.5, 1.56), .02, "PANELGLASS", .004, .11)  # a strip of lamps over the sand
        slab(m, inner, rect(-h, h, 1.78, FIRST + .1), .16, "VN_GREY", .03, .02, edge="VN_STEEL")
        m.tube([(-h, -PIT - .06, FIRST + .72), (h, -PIT - .06, FIRST + .72)], .028, "VN_STEEL", 8)
        for k in range(3):
            x = -h + 2 * h * (k + .5) / 3
            m.tube([(x, -PIT - .06, FIRST), (x, -PIT - .06, FIRST + .72)], .02, "VN_STEEL", 6)
        for k in range(1, 3):
            m.tube([(-h, -PIT - .06, FIRST + .72 - .24 * k), (h, -PIT - .06, FIRST + .72 - .24 * k)], .006, "CABLE", 4)
        q = half(rnd, 36.2)
        hull(m, [(-h, -PIT + .1), (-q, -36.2), (q, -36.2), (h, -PIT + .1)], 0, 12.3)
        return m
    # A gate: the rows stop, a paved mouth between stepped side walls leads into the tunnel.
    a, z = PIT + DEEP * 9, FIRST + RISE * 8 + .02
    h = half(rnd, a)
    for s in (-1, 1):
        for i in range(9):
            q0, q1, top = PIT + DEEP * i, PIT + DEEP * (i + 1), FIRST + RISE * i + .95
            x0, x1 = half(rnd, q0), half(rnd, q1)
            pts = [(s * x0, -q0), (s * (x0 - .22), -q0), (s * (x1 - .22), -q1), (s * x1, -q1)]
            prism(m, pts if s > 0 else pts[::-1], 0, top, "VN_BONE", .03)
        for i in range(8):
            q = PIT + .4 + DEEP * i
            m.tube([(s * (half(rnd, q) - .11), -q, FIRST + RISE * i + .9), (s * (half(rnd, q) - .11), -q, FIRST + RISE * i + 1.2)], .016, "VN_STEEL", 6)
        m.tube([(s * (half(rnd, PIT + .3) - .11), -PIT - .3, FIRST + 1.15), (s * (half(rnd, a) - .11), -a, FIRST + RISE * 8.6 + 1.15)], .026, "VN_STEEL", 7)
    fr = ((0, -a, 0), (-1, 0, 0), Z)
    wide, high = 1.7, 3.0
    for x0, x1, z0, z1 in ((-h, -wide, 0, z + .3), (wide, h, 0, z + .3), (-wide, wide, high, z + .3)):
        slab(m, fr, rect(x0, x1, z0, z1), .2, "VN_DARKM", .02, -.25)
        plates(m, r, (at(fr, 0, 0, -.05), fr[1], fr[2]), x0, x1, z0, z1, WALL, .95, rivets=.4)
    slab(m, fr, rect(-h, h, z + .28, z + .5), .2, "VN_GREY", .04, -.1, edge="VN_STEEL")
    m.tube([(-h, -a - .02, z + 1.15), (h, -a - .02, z + 1.15)], .026, "VN_STEEL", 7)
    for k in range(5):
        x = -h + 2 * h * (k + .5) / 5
        m.tube([(x, -a - .02, z + .4), (x, -a - .02, z + 1.15)], .018, "VN_STEEL", 6)
    jamb = [(-wide, 0), (-wide - .3, 0), (-wide - .3, high - .1), (-wide + .35, high + .42), (wide - .35, high + .42), (wide + .3, high - .1), (wide + .3, 0), (wide, 0), (wide, high - .35), (wide - .4, high), (-wide + .4, high), (-wide, high - .35)]
    for i in range(6):  # a heavy frame of six castings round the mouth
        j = 11 - i
        if i < 5:
            q = [jamb[i], jamb[i + 1], jamb[j - 1], jamb[j]]
            slab(m, fr, q[::-1] if area(q) < 0 else q, .16, "VN_GOLD" if i in (2, 3) else "VN_WHITE", .03, .02)
    star(m, fr, 0, high + 1.35, .52, .05, "VN_GOLD", .05)
    for s in (-1, 1):
        bulkhead_lamp(m, fr, s * (wide + .62), 2.3, .02)
    tunnel(m, r, a, 36.0, wide, high)
    p, q = half(rnd, PIT), half(rnd, 36.2)
    for s in (-1, 1):
        hull(m, [(s * p, -PIT), (s * (p - .22), -PIT), (s * (h - .24), -a), (s * h, -a)], 0, z)
        hull(m, [(s * h, -a + .1), (s * wide, -a + .1), (s * wide, -36.2), (s * q, -36.2)], 0, 12.3)
    oblong_hull(m, -wide, wide, -36.2, -a + .1, high, 12.3)
    return m


def area(q):
    return sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(q, q[1:] + q[:1])) / 2


def tunnel(m, r, a, b, wide, high):
    """Walk-through from the arcade to the pit: ribbed walls, pipes and lamps along the ceiling."""
    for s, fr in ((-1, ((-wide, 0, 0), (0, 1, 0), Z)), (1, ((wide, 0, 0), (0, -1, 0), Z))):
        lo, hi = (-b, -a) if s < 0 else (a, b)
        slab(m, fr, rect(lo, hi, 0, high), .1, "VN_TREAD", .01, -.16)
        plates(m, r, (at(fr, 0, 0, -.06), fr[1], fr[2]), lo, hi, .1, 1.3, [("VN_GREY", 3), ("VN_SEAT", 1)], 1.6)
        n = int((b - a) / 2.1)
        for i in range(n + 1):
            q = lo + (hi - lo) * i / n
            slab(m, fr, rect(q - .09, q + .09, 0, high), .12, "VN_WHITE", .02, -.06)
        pipe_run(m, r, fr, lo, hi, 2.55, .08, .045)
        pipe_run(m, r, fr, lo, hi, 2.38, .05, .022, "CABLE")
    m.box(-wide - .1, wide + .1, -b, -a, high, high + .15, "VN_TREAD")
    for i in range(int((b - a) / 2.4)):
        y = -a - 1.2 - 2.4 * i
        block(m, -.55, .55, y - .09, y + .09, high - .1, high, "VN_DARKM", .02)
        m.box(-.5, .5, y - .055, y + .055, high - .112, high - .1, "PANELGLASS")


def pit():
    """The sand: raked rings, footprints, a boarded edge with a drain, painted lines worn away in the middle."""
    r = random.Random(3)
    m = Mesh()
    q = [(r.uniform(-34, 34), r.uniform(-15, 15), r.uniform(.5, 1.4), r.uniform(-.02, .035)) for _ in range(70)]
    st = 21.5

    def p(u, v):
        g = TAU * u
        # rounded oblong by arc length: straight sides and two half circles
        x, y = oblong(u, 17.8 * v, st)
        d = math.hypot(x, y)
        h = .075 + .018 * math.sin(d * 5.2 + math.sin(g * 3)) * min(1, max(0, d - 6) / 3) * (min(1, 6 * v) if v < .96 else 0)  # flat on the long axis, where the two sides meet
        for a, b, s, k in q:
            e = ((x - a) ** 2 + (y - b) ** 2) / (s * s)
            if e < 4:
                h += k * math.exp(-e * 1.5)
        return x, y, max(.055, h)
    k0 = len(m.f)
    m.grid(p, 300, 72, "VN_SAND")
    # What a night's work leaves on it, painted into the corners' colours: worn paths from the four gates, damp and old blood where they fell, raked bands.
    marks = [(r.uniform(-33, 33), r.uniform(-14, 14), r.uniform(.35, 1.5), r.uniform(.3, 1.8), r.uniform(0, 3), r.random() < .3) for _ in range(75)]

    def tone(x, y):
        d = math.hypot(x, y)
        path = max(math.exp(-(y / 1.7) ** 2) if d > 5 else 0, math.exp(-(x / 1.9) ** 2) if d > 5 else 0, math.exp(-((d - 6.4) / 1.3) ** 2))
        wave = .5 + .5 * math.sin(d * 5.2 + math.sin(math.atan2(y, x) * 3))
        c = [(1 - .20 * wave) * (1 - .40 * path) * (1 + .05 * math.sin(x * .7 + 1) * math.sin(y * .9))] * 3
        for a, b, w, l, g, red in marks:
            u, v = (x - a) * math.cos(g) + (y - b) * math.sin(g), (y - b) * math.cos(g) - (x - a) * math.sin(g)
            e = (u / (w * (1 + l))) ** 2 + (v / w) ** 2
            e += .55 * math.sin(3 * u + g) * math.sin(4 * v + a)
            if e < 1:
                k = (.85 if red else .7) * (1 - max(0, e)) ** .55
                c = [q * (1 - k * t) for q, t in zip(c, (.62, .84, .88) if red else (.5, .55, .6))]
        edge = max(0, 1 - (17.8 - abs(y)) / 2.2) if abs(x) < st else max(0, 1 - (17.8 - math.hypot(abs(x) - st, y)) / 2.2)
        return tuple(round(q * (1 - .5 * edge), 3) for q in c)
    known = {}
    for i in range(k0, len(m.f)):
        for q in m.f[i]:
            if q not in known:
                known[q] = tone(m.v[q][0], m.v[q][1])
        m.c[i] = [known[q] for q in m.f[i]]
    for side in (-1, 1):  # ruts of the sand cart, from the end gates to the ring and round it
        for off in (-.62, .62):
            def rut(u, v, side=side, off=off):
                t = 38 - 31 * u
                y = off + .5 * math.sin(t * .21 + side) + .12 * math.sin(t * .9)
                return side * t, side * (y + .16 * (v - .5)), .082 + .02 * math.cos(TAU * v) * (.6 + .4 * math.sin(t * 5.1)) + .012
            m.grid(rut, 90, 6, "VN_SAND", (.62, .58, .54))
    for i in range(26):  # lines of footprints
        x, y, g = r.uniform(-32, 32), r.uniform(-13, 13), r.uniform(0, TAU)
        for k in range(r.randrange(8, 22)):
            g += r.uniform(-.09, .09)
            x, y = x + .68 * math.cos(g), y + .68 * math.sin(g)
            e = .11 if k % 2 else -.11
            if 5.6 < math.hypot(x, y) and abs(y) < 14.5 and abs(x) < 34:
                a, b = x - e * math.sin(g), y + e * math.cos(g)
                c, q = math.cos(g), math.sin(g)
                m.face([(a + c * u - q * v, b + q * u + c * v, .1) for u, v in ((-.13, -.035), (-.02, -.045), (.1, -.055), (.15, 0), (.1, .055), (-.02, .04), (-.13, .035))], "VN_SAND", (.5, .47, .44))
    for i in range(120):  # the drain round it
        a, b = i / 120, (i + 1) / 120
        q0 = [oblong(a, 17.72, st), oblong(b, 17.72, st), oblong(b, 18.0, st), oblong(a, 18.0, st)]
        prism(m, q0[::-1], 0, .1, "VN_DARKM" if i % 6 else "VN_STEEL", .015)
    for i in range(260):  # footprints and scuffs
        x, y = r.gauss(0, 9), r.gauss(0, 6)
        if math.hypot(x, y) > 5.5 and abs(y) < 14:
            m.ball(x, y, .078, r.uniform(.05, .12), r.uniform(.05, .16), .012, "VN_SAND", 7, 4)
    hull(m, [], 0, 0)
    return m


def oblong(u, r, st):
    """Point at share u of the way round, r from the long axis's segment."""
    per = 4 * st + TAU * r
    s = (u % 1) * per
    if s < 2 * st:
        return -st + s, -r
    s -= 2 * st
    if s < math.pi * r:
        g = -math.pi / 2 + s / max(r, 1e-6)
        return st + r * math.cos(g), r * math.sin(g)
    s -= math.pi * r
    if s < 2 * st:
        return st - s, r
    g = math.pi / 2 + (s - 2 * st) / max(r, 1e-6)
    return -st + r * math.cos(g), r * math.sin(g)


def ring():
    """The raised fighting deck: eight-sided, one metre high, chains, corner posts with lamps, plated skirt, two flights of steps."""
    r = random.Random(12)
    m = Mesh()
    R = 4.5
    corner = [(R * math.cos(TAU * (k + .5) / 8), R * math.sin(TAU * (k + .5) / 8)) for k in range(8)]
    prism(m, corner, .95, 1.04, "VN_GREY", .02)
    prism(m, inset(corner, .18), 1.0, 1.05, "VN_MAT", .012)
    prism(m, inset(corner, .35), .05, .95, "VN_DARKM", .01)
    star(m, flat(1.045), 0, .1, 1.5, .006, "VN_CRIMSON")
    for k in range(8):
        a, b = corner[k], corner[(k + 1) % 8]
        mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        g = math.atan2(mid[1], mid[0])
        fr = ((mid[0], mid[1], 0), (-math.sin(g), math.cos(g), 0), Z)
        w = math.dist(a, b) / 2
        fr = (at(fr, 0, 0, -.3), fr[1], fr[2])
        if k in (1, 5):  # steps up
            for i in range(4):
                slab(m, fr, rect(-.8, .8, 0, .95 - .235 * i), .30, "VN_TREAD", .02, .3 + .28 * i, edge="VN_STEEL")
            for s in (-1, 1):
                m.tube([at(fr, s * .88, 1.0, .3), at(fr, s * .88, 1.95, .3), at(fr, s * .88, 1.05, 1.45), at(fr, s * .88, 0, 1.45)], .024, "VN_STEEL", 7)
        else:
            plates(m, r, fr, -w + .16, w - .16, .08, .92, [("VN_SEAT", 3), ("VN_WHITE", 2)], 1.3)
            slab(m, fr, rect(-w + .3, w - .3, .985, 1.02), .05, "PANELGLASS", .01, .3)
        x, y = corner[k][0] * .955, corner[k][1] * .955
        lathe(m, x, y, 1.04, [(.14, 0), (.14, .05), (.075, .09), (.07, 1.32), (.1, 1.36), (.1, 1.46), (.0, 1.47)], "VN_WHITE", 12)
        lathe(m, x, y, 2.5, [(.055, 0), (.075, .05), (.075, .16), (.05, .2)], "LANTERNGLASS", 12)
        lathe(m, x, y, 2.7, [(.09, 0), (.09, .025), (.0, .06)], "VN_STEEL", 12)
        x2, y2 = corner[(k + 1) % 8][0] * .955, corner[(k + 1) % 8][1] * .955
        if k in (1, 5):
            continue
        for z in (1.5, 2.05):  # a chain between the posts, no boxing ropes
            n = 26
            for i in range(n):
                t = (i + .5) / n
                c = (x + (x2 - x) * t, y + (y2 - y) * t, z - .22 * math.sin(math.pi * t))
                block(m, c[0] - .05, c[0] + .05, c[1] - .05, c[1] + .05, c[2] - (.018 if i % 2 else .045), c[2] + (.018 if i % 2 else .045), "VN_STEEL", .015)
    hull(m, corner, 0, 1.05)
    for s in (-1, 1):
        g = math.radians(45 * (1 if s < 0 else 5) + 45)
        hull(m, [(4.9 * math.cos(g) + a * math.cos(g) - b * math.sin(g), 4.9 * math.sin(g) + a * math.sin(g) + b * math.cos(g)) for a, b in ((-.9, -.9), (.5, -.9), (.5, .9), (-.9, .9))], 0, .7)
    return m


def ground(kind, rnd):
    """The arcade on the street: 5.2 m high; what is in the bay depends on its kind."""
    r = random.Random(sum(map(ord, kind)) + rnd)
    m = Mesh()
    H, w, y = 5.2, BAY / 2, -OUT
    back = y + 1.75
    gate = kind in ("Main", "Gate")
    if gate:  # one wide arch
        storey(m, r, 0, 0, ((0.0, 3.0, 1.3),) if kind == "Main" else ((0.0, 2.2, 2.05),), hulls=False)
        q = 3.0 if kind == "Main" else 2.2
        for s in (-1, 1):
            oblong_hull(m, *sorted((s * q, s * w)), y - .5, y + THICK, 0, 4.2)
    else:
        storey(m, r, 0, 0)
        for s in (-1, 1):
            bulkhead_lamp(m, inner_face(y + THICK), s * .55, 2.9, .06)
    m.face([(-w, back + .15, 4.42), (w, back + .15, 4.42), (w, y, 4.42), (-w, y, 4.42)][::-1], "VN_TREAD")
    for i in range(3):
        x = -w + BAY * (i + .5) / 3
        block(m, x - .06, x + .06, y + THICK, back, 4.24, 4.42, "VN_BONE", .015)
    iw = front(back)
    pipe_run(m, r, iw, -w + .3, w - .3, 4.05, .1, .05)
    pipe_run(m, r, iw, -w + .3, w - .3, 3.9, .06, .022, "RUST")
    if gate:
        door = 3.0 if kind == "Main" else 1.7
        high = 4.1 if kind == "Main" else 3.2
        for s in (-1, 1):
            if door < w - .6:
                x0, x1 = sorted((s * door, s * w))
                slab(m, iw, rect(x0, x1, 0, 4.42), .1, "VN_TREAD", .01, -.1)
                plates(m, r, iw, x0, x1, .1, 3.7, WALL, 1.1)
        if high < 4.1:
            slab(m, iw, rect(-door, door, high, 4.42), .1, "VN_TREAD", .01, -.1)
        # the passage narrows inwards to the tunnel under the stand
        inner = 36.0
        for s in (-1, 1):
            q = [(s * door, back, 0), (s * 1.7, -inner, 0), (s * 1.7, -inner, high), (s * door, back, high)]
            m.face(q if s < 0 else q[::-1], "VN_TREAD")
            hull(m, [(s * door, back), (s * w, back), (s * w, -inner), (s * 1.7, -inner)], 0, 4.4)
            for t in (.2, .5, .8):
                x, yy = s * (door + (1.7 - door) * t), back + (-inner - back) * t
                block(m, x - .1, x + .1, yy - .12, yy + .12, 0, high, "VN_WHITE", .03)
        m.face([(-door, back, high), (door, back, high), (1.7, -inner, 3.0), (-1.7, -inner, 3.0)][::-1], "VN_TREAD")
        for t in (.25, .6):
            yy, z = back + (-inner - back) * t, high + (3.0 - high) * t - .05
            block(m, -.9, .9, yy - .1, yy + .1, z - .06, z + .1, "VN_DARKM", .02)
            m.box(-.8, .8, yy - .06, yy + .06, z - .075, z - .06, "PANELGLASS")
        if kind == "Main":
            for s in (-1, 1):  # sliding grille, pushed aside
                for i in range(9):
                    x = s * (door - .06 - .11 * i)
                    m.tube([(x, y + .75, .05), (x, y + .75, 4.2)], .016, "VN_STEEL", 6)
                for z in (.35, 1.5, 2.65, 3.8):
                    m.tube([(s * door, y + .75, z), (s * (door - .95), y + .75, z)], .014, "VN_STEEL", 5)
            sign(m)
        else:
            t = "GATE"
            h = .42
            slab(m, front(y - .4), rect(-1.25, 1.25, 4.5, 5.2, .12), .2, "VN_NAVY", .02, edge="VN_GOLD")
            tube_text(m, front(y - .62), t, -text_wide(t, h) / 2, 4.64, h, "VN_NEON", .016, .045, "DARK")
        return bent(m, rnd)
    slab(m, iw, rect(-w, w, 0, 4.42), .1, "VN_TREAD", .01, -.1)
    oblong_hull(m, -w, w, back - (.42 if kind in ("Bar", "Bets") else .06), -36.0, 0, 4.4)
    if kind == "Shutter":
        for x0, x1 in ((-w + .7, -.15), (.15, w - .7)):
            n = 34
            for i in range(n):  # rolled slats, a few bent
                z0 = .06 + 3.1 * i / n
                o = .02 + (.02 if r.random() < .08 else 0)
                m.face([(x0, back - o, z0), (x1, back - o, z0), (x1, back - o - .02, z0 + .05), (x0, back - o - .02, z0 + .05)], "SHUTTER")
                m.face([(x0, back - o - .02, z0 + .05), (x1, back - o - .02, z0 + .05), (x1, back - o, z0 + 3.1 / n), (x0, back - o, z0 + 3.1 / n)], "SHUTTER")
            block(m, x0 - .08, x1 + .08, back - .32, back, 3.16, 3.52, "SHUTTERBOX", .03)
            for x in (x0 - .05, x1 + .05):
                block(m, x - .05, x + .05, back - .09, back, 0, 3.2, "VN_DARKM", .01)
            block(m, (x0 + x1) / 2 - .12, (x0 + x1) / 2 + .12, back - .1, back - .02, .1, .22, "VN_STEEL", .01)
        for i in range(9):  # bills pasted over one another
            x, z = r.uniform(-3.2, 3.2), r.uniform(1.0, 2.1)
            slab(m, front(back - .055), rect(x - .21, x + .21, z - .3, z + .3), .004 + .001 * i, "GOODS", .001, col=r.choice([(.5, .42, .28), (.42, .12, .07), (.12, .25, .28), (.5, .3, .1), (.55, .5, .42)]))
            slab(m, front(back - .06), rect(x - .16, x + .16, z - .02, z + .2), .004 + .001 * i, "GOODS", .001, col=(.09, .07, .06))
            slab(m, front(back - .06), rect(x - .16, x + .1, z - .16, z - .11), .004 + .001 * i, "GOODS", .001, col=(.12, .08, .06))
    elif kind in ("Bar", "Bets"):
        opening(m, r, back, kind)
    elif kind == "Store":
        plates(m, r, iw, -w + .3, 0, .1, 3.7, WALL, 1.4)
        slab(m, iw, rect(.5, 1.9, 0, 2.5, .15, "cd"), .06, "VN_GREY", .02, .01)
        studs(m, iw, .5, 1.9, 0, 2.5, .07, .4, .08)
        slab(m, iw, rect(1.62, 1.72, 1.0, 1.35), .07, "VN_STEEL", .01, .07)
        slab(m, iw, rect(.35, 2.05, 2.55, 2.75), .14, "VN_BONE", .03)
        bulkhead_lamp(m, iw, 1.2, 3.0, .02)
        for i in range(5):  # barrels, sacks, folded nets waiting for the next bout
            x = -3.1 + .72 * i + r.uniform(-.06, .06)
            if i != 2:
                lathe(m, x, back - .5, 0, [(.27, 0), (.29, .05), (.30, .3), (.31, .32), (.30, .34), (.30, .62), (.31, .64), (.30, .66), (.29, .92), (.27, .95), (.0, .95)], r.choice(("VN_SEAT", "RUST", "VN_GREY")), 16)
            else:
                for k in range(3):
                    m.ball(x + r.uniform(-.05, .05), back - .5, .14 + .24 * k, .34, .27, .16, "WICKER", 12, 8)
        for i in range(4):
            block(m, 2.35 + .1 * (i % 2), 3.5 + .1 * (i % 2), back - .85, back - .15, .02 + .36 * i, .35 + .36 * i, "PLANKS", .015)
    elif kind == "Stair":
        n = 24
        for i in range(n):  # one flight up behind a plated side
            x = 3.4 - 6.4 * i / n
            block(m, x - 6.4 / n - .03, x, back - .02, back + 1.6, 0, 5.2 * (i + 1) / n, "VN_TREAD", .012)
        cut = [(3.5, .0), (3.5, 1.05), (-2.9, 4.42 + .0), (-3.6, 4.42), (-3.6, 0)]
        slab(m, iw, cut, .05, "VN_DARKM", .01, .02, fan=True)
        for i in range(7):
            x0 = 3.45 - .98 * i
            top = min(4.3, 1.0 + (3.5 - x0) * .53)
            top1 = min(4.3, 1.0 + (3.5 - x0 + .95) * .53)
            slab(m, iw, [(x0 - .95, .1), (x0, .1), (x0, top), (x0 - .95, top1)], r.uniform(.03, .06), r.choice(("VN_BONE", "VN_WHITE", "VN_GREY")), .015, .07)
        m.tube([(3.5, back - .16, 1.2), (-2.8, back - .16, 4.5)], .03, "VN_STEEL", 8)
        t = "UP"
        slab(m, iw, rect(1.7, 3.2, 3.1, 3.75, .1), .1, "VN_NAVY", .02, edge="VN_GOLD")
        tube_text(m, front(back - .1), t, 2.45 - text_wide(t, .4) / 2, 3.22, .4, "VN_NEON", .015, .04, "DARK")
    return bent(m, rnd)


def opening(m, r, back, kind):
    """Counter with a lit room behind it."""
    w = BAY / 2
    x0, x1 = -w + .75, w - .75
    top = 3.1
    iw = front(back)
    for a, b, c, d in ((-w, x0, 0, 4.42), (x1, w, 0, 4.42), (x0, x1, top, 3.75)):
        plates(m, r, iw, a, b, c, d, WALL, 1.2)
    deep = back + 2.4
    for q in ([(x0, deep, 0), (x1, deep, 0), (x1, deep, top), (x0, deep, top)], [(x0, back, 0), (x0, deep, 0), (x0, deep, top), (x0, back, top)], [(x1, deep, 0), (x1, back, 0), (x1, back, top), (x1, deep, top)], [(x0, back, top), (x0, deep, top), (x1, deep, top), (x1, back, top)]):
        m.face(q, "INTERIOR")
    # counter: plated front, thick worn top
    if kind == "Bar":
        block(m, x0, x1, back - .28, back + .3, 0, 1.0, "VN_DARKM", .02)
        plates(m, r, front(back - .28), x0, x1, .12, .92, [("VN_SEAT", 3), ("PAINTWOOD", 2), ("VN_GREY", 1)], 1.2)
        block(m, x0 - .05, x1 + .05, back - .42, back + .36, 1.0, 1.07, "PLANKS", .02)
        m.tube([(x0, back - .4, .24), (x1, back - .4, .24)], .026, "RAILBRASS", 8)
        for k in range(3):  # shelves of bottles
            z = 1.25 + .5 * k
            m.box(x0 + .1, x1 - .1, deep - .3, deep, z, z + .03, "WOOD")
            m.box(x0 + .1, x1 - .1, deep - .03, deep - .01, z + .36, z + .4, "PANELGLASS")
            x = x0 + .2
            while x < x1 - .2:
                h, q = r.uniform(.16, .3), r.uniform(.032, .05)
                c = r.choice([(.05, .13, .05), (.25, .09, .02), (.42, .36, .25), (.03, .1, .16), (.36, .05, .03)])
                k0 = len(m.f)
                lathe(m, x, deep - .16, z + .03, [(q, 0), (q, h * .6), (q * .4, h * .78), (q * .4, h)], "GOODS", 8)
                m.c[k0:] = [c] * (len(m.c) - k0)
                x += 2 * q + r.uniform(.01, .09)
        for k in range(6):  # stools, cups, a tap
            x = x0 + (x1 - x0) * (k + .5) / 6
            if r.random() < .8:
                lathe(m, x, back - .95, 0, [(.19, 0), (.19, .02), (.03, .05), (.028, .66), (.16, .7), (.175, .72), (.175, .76), (.0, .77)], "VN_STEEL", 12)
            for _ in range(2):
                a, b = x + r.uniform(-.35, .35), back - r.uniform(-.15, .3)
                lathe(m, a, b, 1.07, [(.032, 0), (.04, .11), (.034, .11), (.0, .02)], "CERAMIC", 8)
        lathe(m, .4, back + .12, 1.07, [(.05, 0), (.04, .3), (.06, .34), (.06, .4), (.0, .42)], "RAILBRASS", 12)
        for k in (-1, 0, 1):
            m.tube([(.4 + .12 * k, back + .08, 1.42), (.4 + .12 * k, back - .04, 1.42), (.4 + .12 * k, back - .05, 1.35)], .012, "RAILBRASS", 6)
        t, mat = "BAR", "VN_NEON"
    else:
        block(m, x0, x1, back - .2, back + .3, 0, 1.05, "VN_DARKM", .02)
        plates(m, r, front(back - .2), x0, x1, .1, 1.0, [("VN_NAVY", 3), ("VN_GREY", 1)], 1.2)
        block(m, x0 - .04, x1 + .04, back - .4, back + .3, 1.05, 1.11, "VN_STEEL", .015)
        for k in range(4):  # posts between the windows, brass bars in each
            x = x0 + (x1 - x0) * k / 3
            block(m, x - .09, x + .09, back - .16, back + .04, 1.11, top, "VN_WHITE", .025)
        for k in range(3):
            a, b = x0 + (x1 - x0) * k / 3 + .1, x0 + (x1 - x0) * (k + 1) / 3 - .1
            for i in range(1, 14):
                x = a + (b - a) * i / 14
                m.tube([(x, back - .06, 1.42 if abs(i - 7) < 3 else 1.11), (x, back - .06, 2.2)], .009, "RAILBRASS", 5)
            m.tube([(a, back - .06, 2.2), (b, back - .06, 2.2)], .016, "RAILBRASS", 6)
            m.tube([(a, back - .06, 1.42), (b, back - .06, 1.42)], .012, "RAILBRASS", 6)
            slab(m, front(back - .1), rect(a + .05, b - .05, 2.3, 2.98, .06), .06, "DARK", .015, edge="VN_STEEL")
            for j in range(3):  # tonight's odds
                s = "%d-%d" % (r.choice((2, 3, 4, 7)), r.choice((1, 2, 3)))
                tube_text(m, front(back - .16), s, b - .52, 2.36 + .2 * j, .13, "VN_BOARD", .006, .012, n=4)
                slab(m, front(back - .16), rect(a + .12, a + r.uniform(.6, .95), 2.39 + .2 * j, 2.45 + .2 * j), .006, "VN_BOARD", .002)
        for k in (-1, 0, 1):  # rails for the queues
            x = k * 1.15
            m.tube([(x, back - .75, 0), (x, back - .75, .95), (x, back - 1.75, .95), (x, back - 1.75, 0)], .022, "RAILBRASS", 7)
        t, mat = "BETS", "VN_NEONBLUE"
    m.box(x0 + .1, x1 - .1, back + .3, back + .36, top - .07, top - .03, "PANELGLASS")
    h = .46
    slab(m, front(-OUT - .4), rect(-text_wide(t, h) / 2 - .35, text_wide(t, h) / 2 + .35, 4.46, 5.2, .13), .2, "VN_DARKM", .02, edge="VN_STEEL")
    tube_text(m, front(-OUT - .62), t, -text_wide(t, h) / 2, 4.6, h, mat, .017, .05, "VN_WHITE")


def sign(m):
    """HARBOUR BOWL over the main gate: channel letters with tubes in them on an open frame of steel."""
    y = -OUT - 1.0
    for z in (5.55, 7.0, 8.95):
        m.tube([(-4.9, y + .16, z), (4.9, y + .16, z)], .05, "VN_STEEL", 8)
    for i in range(9):
        x = -4.6 + 1.15 * i
        m.tube([(x, y + .16, 5.4), (x, y + .16, 9.1)], .035, "VN_STEEL", 6)
        m.tube([(x, y + .16, 5.6), (x, -OUT + .1, 5.0)], .03, "VN_STEEL", 6)
        if i % 2:
            m.tube([(x, y + .16, 8.9), (x, -OUT + .4, 10.9)], .02, "VN_STEEL", 6)
    for text, z, h, r in (("HARBOUR", 7.3, 1.22, .05), ("BOWL", 5.6, 1.3, .05)):
        tube_text(m, front(y), text, -text_wide(text, h) / 2, z, h, "VN_NEON", r * .72, .2, "VN_WHITE", 8)
    for s in (-1, 1):
        star(m, front(y), s * 3.9, 6.25, .5, .08, "VN_GOLD")


def rail(m, r, cx, z0, solid):
    """What keeps one from falling out of an arch: bars, or a plated parapet."""
    y = -OUT + .35
    if solid:
        block(m, cx - HALF, cx + HALF, y, y + .16, z0, z0 + .95, "VN_DARKM", .015)
        plates(m, r, front(y), cx - HALF, cx + HALF, z0 + .03, z0 + .93, WALL, 1.1, deep=(.03, .07), rivets=.6)
        block(m, cx - HALF, cx + HALF, y - .1, y + .22, z0 + .95, z0 + 1.03, "VN_GREY", .02)
        return
    for i in range(10):
        x = cx - HALF + 2 * HALF * (i + .5) / 10
        m.tube([(x, y, z0), (x, y, z0 + 1.0)], .012, "VN_STEEL", 5)
    for z, q in ((.12, .02), (1.02, .032)):
        m.tube([(cx - HALF, y, z0 + z), (cx + HALF, y, z0 + z)], q, "VN_STEEL", 7)


def hanging(m, cx, z0, long, mat="VN_FLAG", seed=0):
    """A long cloth over the sill of an arch."""
    def p(u, v):
        return cx - 1.1 + 2.2 * u, -OUT - .02 - .16 * math.sin(math.pi * min(1, v * 5)) * .6 - .1 * v - .05 * v * math.sin(u * 23 + seed), z0 + 1.05 - long * v * (1 + .02 * math.sin(u * 17 + seed))
    m.grid(p, 30, 14, mat)


def gallery(kind, rnd):
    """The second storey, 5.2 to 10.4 m: arches with a rail in each, behind them a walk along lit doors."""
    r = random.Random(ord(kind) * 3 + rnd)
    m = Mesh()
    w, y = BAY / 2, -OUT
    m.box(-w, w, y - .02, -35.9, -.02, .03, "VN_TREAD", skip="-z")
    storey(m, r, 0, 1)
    for k, cx in enumerate((-2.15, 2.15)):
        rail(m, r, cx, .03, (k + (kind == "B")) % 2 == 0)
        if kind == "B" and k == 0:
            hanging(m, cx, 0, 2.5, seed=k)
    m.face([(-w, -36.0, 5.12), (-w, y, 5.12), (w, y, 5.12), (w, -36.0, 5.12)], "VN_TREAD")
    for i in range(4):
        x = -w + BAY * (i + .5) / 4
        block(m, x - .08, x + .08, y + .8, -36.0, 4.8, 5.12, "VN_BONE", .02)
    # Inner wall with doors to the rows.
    iw = front(-36.3)
    slab(m, iw, rect(-w, w, 0, 6), .1, "VN_TREAD", .01, -.1)
    for k, x in enumerate((-2.3, 2.3)):
        if (k + (kind == "B")) % 2 == 0:
            lit_door(m, iw, x, 1.7, 2.8, .0)
        else:  # shut up for the night: a rolled grate with bills on it
            slab(m, iw, rect(x - 1.05, x + 1.05, 0, 3.0, .3, "cd"), .14, "VN_BONE", .04)
            for i in range(17):
                slab(m, iw, rect(x - .82, x + .82, .06 + .155 * i, .195 + .155 * i), .025, "SHUTTER", .012, .13)
            for i in range(3):
                bx, bz = x + r.uniform(-.5, .5), r.uniform(1.1, 1.9)
                c = r.choice([(.5, .42, .28), (.42, .12, .07), (.12, .25, .28)])
                slab(m, iw, rect(bx - .2, bx + .2, bz - .28, bz + .28), .005, "GOODS", .001, .156 + .002 * i, col=c)
                slab(m, iw, rect(bx - .15, bx + .15, bz - .02, bz + .18), .002, "GOODS", .0005, .163 + .002 * i, col=(.08, .06, .05))
        bulkhead_lamp(m, iw, x, 3.45, .0, s=1.5)
    plates(m, r, iw, -1.15, 1.15, .1, 3.6, WALL, 1.1)
    pipe_run(m, r, iw, -w, w, 4.4, .12, .06)
    pipe_run(m, r, iw, -w, w, 4.22, .08, .025, "RUST")
    for i in range(2):
        x = -w + BAY * (i + .5) / 2
        block(m, x - .7, x + .7, -39.0, -38.8, 4.65, 4.75, "VN_DARKM", .015)
        m.box(x - .64, x + .64, -38.96, -38.84, 4.635, 4.65, "PANELGLASS")
        for k in (-1, 1):
            m.tube([(x + k * .5, -38.9, 4.75), (x + k * .5, -38.9, 5.12)], .008, "IRON", 4)
    return bent(m, rnd)


def upper(kind, rnd):
    """The third storey, 10.4 to 15.6 m: statues, lamps and squatters' things in its arches; inside, the top walk with its columns, for those who stand."""
    r = random.Random(ord(kind) * 7 + rnd)
    m = Mesh()
    w, y = BAY / 2, -OUT
    storey(m, r, 0, 2)
    m.box(-w, w, y + .02, -35.8, -.03, .03, "VN_TREAD")
    for k, cx in enumerate((-2.15, 2.15)):
        what = {"A": "sl", "B": "cr", "C": "pl"}[kind][k]
        if what == "s":  # a fighter of old in the arch
            block(m, cx - .55, cx + .55, y + .12, y + 1.0, .03, .5, "VN_GREY", .04)
            slab(m, front(y + .12), rect(cx - .4, cx + .4, .12, .42, .05), .03, "VN_WHITE", .01)
            figure(m, "Champion", "VN_STATUE", lambda px, py, pz, cx=cx: (cx + 1.28 * px, y + .55 + 1.28 * py, .5 + 1.28 * pz))
        elif what == "l":
            rail(m, r, cx, .03, True)
            m.tube([(cx, y + .5, 4.0), (cx, y + .5, 2.95)], .012, "IRON", 5)
            lathe(m, cx, y + .5, 2.35, [(.05, 0), (.17, .06), (.21, .2), (.19, .42), (.1, .5)], "LANTERNGLASS", 14)
            lathe(m, cx, y + .5, 2.83, [(.24, 0), (.24, .03), (.08, .12), (.0, .14)], "VN_GOLD", 14)
        elif what == "c":
            rail(m, r, cx, .03, False)
            hanging(m, cx, 0, 3.0, seed=3)
        elif what == "r":
            rail(m, r, cx, .03, False)
            for i in range(3):  # jars and a crate behind the bars
                lathe(m, cx - .8 + .5 * i, y + .75, .03, [(.12, 0), (.17, .15), (.15, .35), (.09, .42), (.1, .46)], "CERAMIC", 12)
        elif what == "p":  # closed with whatever plate was at hand
            block(m, cx - HALF, cx + HALF, y + .3, y + .36, .03, 3.4, "VN_DARKM", .01)
            plates(m, r, front(y + .3), cx - HALF + .05, cx + HALF - .05, .05, 3.3, [("RUST", 2), ("VN_SEAT", 2), ("VN_GREY", 2), ("SHUTTER", 1)], 1.1, deep=(.02, .07), rivets=.8)
            k0 = len(m.v)  # a dish on it
            lathe(m, 0, 0, 0, [(.05, -.12), (.1, 0), (.42, .1), (.62, .24), (.63, .25), (.4, .12), (.0, .02)], "VN_WHITE", 20)
            m.tube([(0, 0, 0), (0, .1, .45)], .015, "VN_STEEL", 5)
            t = math.radians(70)
            between(m, k0, lambda a, b, c, cx=cx: (cx + .2 + a, y - .15 - b * math.cos(t) - c * math.sin(t), 2.0 - b * math.sin(t) + c * math.cos(t)))
    # Inside: a walk behind the last row, posts, a flat roof with lamps under it.
    q = -36.55
    for x in (-w, 0.0, w):
        k0 = len(m.v)
        lathe(m, x, q, 0, [(.3, 0), (.3, .3), (.2, .36), (.18, .5), (.17, 3.9), (.22, 3.98), (.18, 4.05), (.3, 4.3), (.3, 4.42)], "VN_BONE", 14)
        for z in (1.9, 3.2):
            lathe(m, x, q, z, [(.18, 0), (.215, .02), (.215, .1), (.18, .12)], "VN_GOLD", 14)
        if x:
            m.v[k0:] = [(min(max(a, -w), w), b, c) for a, b, c in m.v[k0:]]
    block(m, -w, w, q - .24, q + .28, 4.42, 4.9, "VN_DARKM", .02)
    plates(m, r, inner_face(q + .28), -w, w, 4.45, 4.88, WALL, 1.3, deep=(.03, .07), rivets=.6)
    block(m, -w, w, q - .3, q + .5, 4.9, 5.02, "VN_WHITE", .03)
    m.box(-w, w, y + .9, q - .2, 5.0, 5.1, "VN_TREAD")
    for i in range(4):
        x = -w + BAY * (i + .5) / 4
        block(m, x - .07, x + .07, y + 1.0, q - .2, 4.72, 5.0, "VN_BONE", .02)
    for x in (-2.15, 2.15):
        lathe(m, x, -38.6, 4.35, [(.13, 0), (.19, .06), (.19, .16), (.1, .26)], "LANTERNGLASS", 12)
        lathe(m, x, -38.6, 4.6, [(.24, 0), (.2, .05), (.05, .1), (.03, .4)], "VN_STEEL", 12)
    for i in range(2):  # benches of planks
        block(m, -w + .1, w - .1, -39.4 - .5 * i, -39.0 - .5 * i, .4 + .4 * i, .46 + .4 * i, "PLANKS", .012)
        for k in range(4):
            x = -w + BAY * (k + .5) / 4
            block(m, x - .05, x + .05, -39.35 - .5 * i, -39.05 - .5 * i, 0, .4 + .4 * i, "VN_STEEL", .01)
    return bent(m, rnd)


def top(kind, rnd):
    """The closed fourth storey, 15.6 to 19.8 m, with its masts."""
    m = Mesh()
    attic(m, random.Random(ord(kind) * 11 + rnd), 0, kind)
    return bent(m, rnd)


def broken(rnd, mirror):
    """The bay where the high wall ends in the air, from 10.4 m up; the other side of the fall is its mirror picture."""
    m = low("A", 0, shelter=False)
    ragged(m, random.Random(77 + rnd + 2 * mirror), 0, 9.4, mirror)
    return bent(m, rnd)


def low(kind, rnd, shelter=True):
    """Where the outer wall fell: 10.4 m up its floor lies open, stumps along the edge, behind it the inner ring's blind arches and
    people who moved in."""
    r = random.Random(ord(kind) * 5 + rnd)
    m = Mesh()
    w, y = BAY / 2, -OUT
    m.box(-w, w, y - .1, -35.8, -.03, .03, "VN_TREAD")
    if shelter:
        x = -w
        while x < w - .05:  # what is left of the wall's foot
            b = min(r.uniform(.6, 1.3), w - x)
            if w - x - b < .3:
                b = w - x
            h = max(.25, r.gauss(.75, .45))
            z = .0
            while z < h:
                c = min(.52, max(.2, h - z))
                block(m, x + .006, x + b - .006, y - r.uniform(-.05, .06), y + THICK + r.uniform(-.1, .05), z, z + c - .008, r.choice(("VN_BONE", "VN_BONE", "VN_WHITE", "VN_DARKM")), .035)
                z += c
            for _ in range(r.randrange(0, 4)):
                a, d, l = x + r.uniform(.1, b - .1), y + r.uniform(.2, .8), r.uniform(.3, .9)
                m.tube([(a, d, h - .1), (a + r.uniform(-.05, .05), d, h + l * .6), (a + r.uniform(-.25, .25), d + r.uniform(-.2, .2), h + l)], .016, "RUST", 5)
            x += b
        for _ in range(26):  # rubble
            a, d, s = r.uniform(-w + .2, w - .2), y + r.uniform(1.2, 2.6), r.uniform(.06, .22)
            block(m, a - s, a + s, d - s * .8, d + s * .8, .03, .03 + s * r.uniform(.8, 1.4), r.choice(("VN_BONE", "VN_GREY", "VN_WHITE")), .04)
    # The inner ring.
    q = -36.9
    arches = ((-2.15, 1.25, 2.3), (2.15, 1.25, 2.3))
    openings(m, 0, arches, q, q + .5, "VN_BONE", top=4.3)
    for k, (cx, h, s) in enumerate(arches):
        arch_ring(m, r, front(q), cx, s, h, .34, 9, (.04, .09), key=False)
        filled = (k + (kind == "B")) % 2 == 0
        m.face([(cx - h, q + .45, 0), (cx + h, q + .45, 0), (cx + h, q + .45, s + h), (cx - h, q + .45, s + h)], "VN_TREAD" if filled else "VN_DARKM")
        if filled:
            lit_door(m, front(q + .45), cx, 1.5, 2.5, 0)
        else:
            plates(m, r, front(q + .45), cx - h + .02, cx + h - .02, .05, 2.2, [("SHUTTER", 2), ("VN_SEAT", 2), ("RUST", 2)], 1.0, deep=(.02, .06), rivets=.8)
    plates(m, r, front(q), -.85, .85, .05, 2.4, WALL, 1.0)
    back = inner_face(q + .5)  # the side the whole bowl looks at
    for cx, h, s in arches:
        arch_ring(m, r, back, -cx, s, h, .32, 9, (.03, .08), key=False)
        for a in (cx - h - .17, cx + h + .17):
            slab(m, back, rect(-a - .15, -a + .15, .02, s - .02), r.uniform(.04, .08), "VN_BONE", .02)
            slab(m, back, rect(-a - .2, -a + .2, s - .16, s), .13, "VN_WHITE", .02)
    plates(m, r, back, -.5, .5, .05, 3.0, WALL, .9, deep=(.02, .05))
    for e in (-1, 1):
        plates(m, r, back, *sorted((e * 3.78, e * (w - .01))), .05, 3.9, WALL, .9, deep=(.02, .05))
    conduits(m, r, back, -w, w, 4.0, .02, 3, 2.9)
    downpipe(m, back, .62, .05, 4.25, .02)
    for z0, z1, o, mat in ((4.3, 4.5, .1, "VN_GREY"), (4.5, 4.9, .2, "VN_BONE"), (4.9, 5.0, .28, "VN_WHITE")):
        block(m, -w, w, q - o, q + .8, z0, z1, mat, .03)
    pipe_run(m, r, front(q), -w, w, 4.0, .12, .06)
    if shelter and kind == "B":  # a lean-to with a cloth roof, a tank, washing
        for a in (-3.4, -.4):
            m.tube([(a, -39.9, 0), (a, -39.9, 2.3)], .035, "VN_STEEL", 6)
        m.grid(lambda u, v: (-3.6 + 3.4 * u, q - .1 - 3.1 * v, 2.95 - .6 * v - .22 * math.sin(math.pi * u) * math.sin(math.pi * v) + .02 * math.sin(30 * u)), 20, 16, "VN_FLAG")
        lathe(m, 3.2, -38.6, .35, [(.0, 0), (.62, 0), (.66, .06), (.66, .5), (.69, .52), (.66, .54), (.66, 1.1), (.69, 1.12), (.66, 1.14), (.66, 1.5), (.5, 1.62), (.15, 1.68), (.15, 1.76), (.0, 1.76)], "VN_GREY", 22)
        for e in (-.45, .45):
            block(m, 3.2 + e - .06, 3.2 + e + .06, -39.2, -38.0, 0, .35, "VN_DARKM", .01)
        m.tube([(-.4, -39.9, 2.2), (1.2, -39.95, 2.02), (2.9, -39.9, 2.2), (2.9, -39.9, 0)], .012, "ROPE", 4)
        for i in range(4):
            c = r.choice([(.5, .45, .36), (.4, .12, .08), (.12, .25, .3), (.55, .42, .2)])
            m.grid(lambda u, v, i=i: (.0 + .62 * i + .5 * u, -39.92 + .05 * v * math.sin(9 * u + i), 2.1 - .75 * v), 6, 6, "CLOTH", c)
    return m if not shelter else bent(m, rnd)


SPINE = [(-40.6 + 1.37 * i, 20.35 - .275 * i - .012 * i * (10 - i)) for i in range(11)]   # a spar's middle line, from the wall's cap to its tip


def rib():
    """A spar over the benches: a lattice boom held by stays from its mast on the wall's cap; the sails are laced between two of them."""
    r = random.Random(21)
    m = Mesh()
    y0, y1 = SPINE[0][0], SPINE[-1][0]
    for sx, dz, rad in ((-.24, 0, .06), (.24, 0, .06), (0, .46, .07)):
        m.tube([(sx, y, z + dz) for y, z in SPINE], rad, "VN_BONE" if dz else "VN_STEEL", 9)
    for i in range(10):
        (a, za), (b, zb) = SPINE[i], SPINE[i + 1]
        for sx in (-.24, .24):
            m.tube([(sx, a, za), (0, (a + b) / 2, (za + zb) / 2 + .46)], .024, "VN_STEEL", 5)
            m.tube([(0, (a + b) / 2, (za + zb) / 2 + .46), (sx, b, zb)], .024, "VN_STEEL", 5)
        m.tube([(-.24, a, za), (.24, a, za)], .022, "VN_STEEL", 5)
        if i % 3 == 1:
            block(m, -.32, .32, a - .16, a + .16, za - .1, za + .1, "VN_WHITE", .03)
            for sx in (-.2, .2):
                stud(m, flat(za + .1), sx, a, 0, .03)
    # Shoe on the cap, mast, stays.
    block(m, -.62, .62, -OUT - .1, -OUT + 1.2, 19.8, 20.05, "VN_GREY", .04)
    block(m, -.42, .42, -OUT + .0, -OUT + .95, 20.05, 20.75, "VN_WHITE", .05)
    for sx in (-1, 1):
        fr = right(.42) if sx > 0 else ((-.42, 0, 0), (0, -1, 0), Z)
        for a, b in ((-OUT + .15, 20.2), (-OUT + .8, 20.2), (-OUT + .8, 20.6), (-OUT + .15, 20.6)):
            stud(m, fr, a if sx > 0 else -a, b, 0, .04)
    yy = -OUT + .3
    m.tube([(0, yy, 20.7), (0, yy, 23.0), (0, yy, 25.2)], [.15, .12, .07], "VN_BONE", 12)
    for z in (21.4, 23.0, 24.7):
        lathe(m, 0, yy, z, [(.13, 0), (.19, .03), (.19, .13), (.13, .16)], "VN_GOLD", 12)
    lathe(m, 0, yy, 25.2, [(.07, 0), (.13, .06), (.13, .2), (.05, .3), (.014, .95), (.0, .96)], "VN_GOLD", 12)
    for i, z in ((3, 23.1), (6, 24.0), (9, 24.8)):
        m.tube([(0, yy, z), (0, SPINE[i][0], SPINE[i][1] + .46)], .02, "CABLE", 5)
    for i in range(1, 10, 2):  # small lamps under the boom
        y, z = SPINE[i]
        lathe(m, 0, y, z - .16, [(.0, -.02), (.06, 0), (.075, .05), (.05, .12)], "BULBGLASS", 9)
        lathe(m, 0, y, z - .05, [(.09, 0), (.07, .04), (.0, .05)], "VN_STEEL", 9)
    lathe(m, 0, y1, SPINE[-1][1] + .1, [(.0, -.05), (.16, 0), (.2, .1), (.16, .4), (.0, .5)], "VN_GOLD", 12)
    hull(m, [], 0, 0)
    return m


def lamps():
    """Floodlights in a cradle at a rib's tip."""
    m = Mesh()
    m.tube([(0, -25.4, 20.5), (0, -24.9, 19.7), (0, -24.8, 19.0)], .05, "VN_STEEL", 8)
    m.tube([(-1.35, -24.8, 19.0), (1.35, -24.8, 19.0)], .045, "VN_STEEL", 8)
    m.tube([(-1.35, -24.8, 18.35), (1.35, -24.8, 18.35)], .035, "VN_STEEL", 8)
    for i in range(4):
        for k, z in enumerate((19.0, 18.35)):
            x = -1.12 + .75 * i
            k0 = len(m.v)
            lathe(m, 0, 0, 0, [(.0, -.3), (.1, -.29), (.16, -.2), (.25, 0), (.27, .02), (.27, .05), (.24, .05), (.235, .02)], "VN_DARKM", 16)
            lathe(m, 0, 0, .01, [(.235, 0), (.16, .018), (.0, .03)], "VN_FLOOD", 16)
            for g in range(4):
                a = TAU * g / 8
                m.tube([(.27 * math.cos(a), .27 * math.sin(a), .06), (-.27 * math.cos(a), -.27 * math.sin(a), .06)], .006, "IRON", 4)
            t = math.radians(140)  # looks down to the pit
            c, s = math.cos(t), math.sin(t)
            between(m, k0, lambda px, py, pz, x=x, z=z: (px + x, -24.62 + py * c + pz * s, z - .05 - py * s + pz * c))
    between(m, 0, lambda x, y, z: (x, y - 2.0, z - 3.35))
    return m


def sail(kind, rnd):
    """Cloth between two ribs, laced to them, sewn from strips; the torn one hangs in rags."""
    r = random.Random({"A": 4, "B": 8, "Torn": 15}[kind] + rnd)
    m = Mesh()
    w = BAY / 2
    path = SPINE[1:10]
    seg = [0.0]
    for a, b in zip(path, path[1:]):
        seg.append(seg[-1] + math.dist(a, b))

    def on(v):
        s = v * seg[-1]
        for i in range(len(path) - 1):
            if s <= seg[i + 1] or i == len(path) - 2:
                t = (s - seg[i]) / (seg[i + 1] - seg[i])
                a, b = path[i], path[i + 1]
                return a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
    deep = {"A": .7, "B": 1.0, "Torn": .9}[kind]
    ph = r.uniform(0, 6)

    def p(u, v):
        # the outer and inner edges are cut hollow, so the pull lies in the hems
        vv = v + .05 * math.sin(math.pi * u) * (1 - 2 * v)
        y, z = on(vv)
        belly = deep * math.sin(math.pi * u) * (.55 + .45 * math.sin(math.pi * vv))
        ripple = .035 * math.sin(u * 40 + 6 * v + ph) * (1 - math.sin(math.pi * u)) + .03 * math.sin(v * 31 + ph)
        return -w + .32 + (BAY - .64) * u, y + belly * .35, z - belly * .8 + ripple
    holes = []
    if kind == "Torn":
        holes = [(.35, .55, .22), (.55, .8, .2), (.62, .45, .13)]
    elif kind == "B":
        holes = [(.72, .3, .05)]
    keep = lambda u, v: all(((u - a) * 1.0) ** 2 + ((v - b) * 1.6) ** 2 > s * s * (1 + .4 * math.sin(9 * math.atan2(v - b, u - a))) for a, b, s in holes)
    k0 = len(m.uv)
    m.grid(p, 44, 60, "VN_SAIL", keep=keep)
    m.uv[k0:] = [[(a * 7.9, b * 12.0) for a, b in q] for q in m.uv[k0:]]
    cols = [(1, 1, 1), (.86, .82, .76), (1.06, 1.0, .9), (.74, .72, .7)]
    j = 0
    for v in range(60):  # strips of slightly different age
        for u in range(44):
            if keep((u + .5) / 44, (v + .5) / 60):
                strip = u // 9
                m.c[k0 + j] = (.62, .57, .5) if u % 9 == 0 and u else cols[(strip * 3 + (v // 21) * 2 + r.randrange(100) // 99) % 4]
                j += 1
    for e in (0, 1):  # hems, and lacing to the ribs
        m.tube([p(e, v / 40) for v in range(41)], .035, "ROPE", 6)
        m.tube([p(u / 24, e) for u in range(25)], .045, "VN_STEEL", 6)
        for i in range(26):
            v = (i + .5) / 26
            a = p(e, v)
            y, z = on(min(1, max(0, v + .012 * (i % 2 * 2 - 1))))
            m.tube([a, ((-w + .16) if e == 0 else (w - .16), y, z)], .011, "ROPE", 4)
    if kind == "Torn":
        for a, b, s in holes:  # rags along the rents
            for i in range(9):
                g = TAU * r.random()
                q = p(min(.95, max(.05, a + s * math.cos(g))), min(.97, max(.03, b + s / 1.6 * math.sin(g))))
                l, ww, tw = r.uniform(.5, 1.9), r.uniform(.08, .26), r.uniform(-2, 2)
                m.grid(lambda u, v, q=q, l=l, ww=ww, tw=tw: (q[0] + (u - .5) * ww * (1 - .6 * v) * math.cos(tw * v) + .1 * math.sin(3 * v + tw), q[1] + (u - .5) * ww * math.sin(tw * v) + .12 * v * math.sin(2 * v + tw), q[2] - l * v),
                       2, 7, "VN_SAIL", (.8, .76, .7))
    # Ring cables: along the tips and half way up.
    for v, rad in ((1.0, .055), (.5, .03)):
        y, z = on(v)
        m.tube([(-w, y, z + .1), (w, y, z + .1)], rad, "VN_STEEL", 7)
    y, z = SPINE[-1]
    m.tube([(-w, y, z - .05), (w, y, z - .05)], .05, "VN_STEEL", 7)
    return bent(m, rnd)


def screen():
    """The box over the pit: four boards with the bout's names, health and clock; rings of lamps below. 6.4 x 4.8 x 2.7 m."""
    r = random.Random(9)
    m = Mesh()
    z0, z1 = 11.7, 14.4
    hx, hy = 3.2, 2.4
    prism(m, rect(-hx, hx, -hy, hy, .7), z0, z1, "VN_DARKM", .05, "VN_DARKM")
    for z, h, o, mat in ((z1 - .06, .34, .16, "VN_WHITE"), (z0 - .2, .32, .14, "VN_WHITE"), (z1 + .28, .1, .24, "VN_GOLD")):
        prism(m, rect(-hx - o, hx + o, -hy - o, hy + o, .75), z, z + h, mat, .04, mat)
    prism(m, rect(-1.6, 1.6, -1.2, 1.2, .4), z1 + .38, z1 + .8, "VN_GREY", .05)
    for turn, wide, off in ((0, 2 * hx - 1.5, hy), (90, 2 * hy - 1.5, hx), (180, 2 * hx - 1.5, hy), (270, 2 * hy - 1.5, hx)):
        k0 = len(m.v)
        fr = front(-off)
        a = wide / 2
        slab(m, fr, rect(-a - .12, a + .12, z0 + .16, z1 - .12, .16), .07, "VN_STEEL", .02)
        slab(m, fr, rect(-a, a, z0 + .28, z1 - .24, .1), .012, "VN_SCREENBLUE", .004, .07)
        d = -off - .085
        fr = front(d)
        t = "2:47"
        tube_text(m, fr, t, -text_wide(t, .44) / 2, z1 - .85, .44, "VN_BOARD", .024, .01, n=5)
        for s in (-1, 1):  # two heads and shoulders, a bar of strength for each
            cx = s * a * .58
            for i in range(16):
                g0, g1 = TAU * i / 16, TAU * (i + 1) / 16
                m.face([at(fr, cx, z0 + 1.42), at(fr, cx + .2 * math.cos(g0), z0 + 1.42 + .26 * math.sin(g0)), at(fr, cx + .2 * math.cos(g1), z0 + 1.42 + .26 * math.sin(g1))], "VN_NEONBLUE" if s < 0 else "VN_BOARD")
            q = [(cx - .48, z0 + .62), (cx + .48, z0 + .62), (cx + .42, z0 + .95), (cx + .14, z0 + 1.12), (cx - .14, z0 + 1.12), (cx - .42, z0 + .95)]
            m.face([at(fr, *p) for p in q], "VN_NEONBLUE" if s < 0 else "VN_BOARD")
            full = r.uniform(.35, .9)
            m.face([at(fr, *p) for p in rect(cx - .52, cx - .52 + 1.04 * full, z0 + .4, z0 + .52)], "VN_BOARD")
            m.face([at(fr, *p) for p in rect(cx - .52 + 1.04 * full + .02, cx + .52, z0 + .4, z0 + .52)], "DARK")
        for i in range(12):  # fine lines of the panel's modules
            x = -a + wide * i / 12
            m.face([at(fr, *p, .001) for p in rect(x - .004, x + .004, z0 + .3, z1 - .26)], "DARK")
        between(m, k0, turn_about(turn))
        for s in (-1, 1):
            c = (s * (a + .42) if turn % 180 == 0 else 0)
    for i in range(12):
        g = TAU * i / 12
        x, y = 2.3 * math.cos(g), 1.7 * math.sin(g)
        lathe(m, x, y, z0 - .42, [(.0, .02), (.16, .0), (.19, .05), (.12, .22), (.05, .26)], "VN_FLOOD" if i % 2 else "VN_STEEL", 12)
    for sx in (-1, 1):
        for sy in (-1, 1):
            m.tube([(sx * 1.4, sy * 1.0, z1 + .8), (sx * hx, sy * hy, z1 + .02)], .03, "VN_STEEL", 6)
            m.tube([(sx * (hx - .1), sy * (hy - .1), z1 + .3), (sx * hx, sy * hy, 14.75)], .04, "VN_STEEL", 6)
    return m


def banner():
    """A mast with a stretched team cloth on two arms, a lamp on each arm; 7 m."""
    m = Mesh()
    prism(m, [(.42 * math.cos(TAU * (k + .5) / 8), .42 * math.sin(TAU * (k + .5) / 8)) for k in range(8)], 0, .35, "VN_BONE", .05)
    prism(m, [(.26 * math.cos(TAU * (k + .5) / 8), .26 * math.sin(TAU * (k + .5) / 8)) for k in range(8)], .35, .6, "VN_GREY", .03)
    m.tube([(0, 0, .6), (0, 0, 4), (0, 0, 7.0)], [.085, .07, .05], "VN_STEEL", 12)
    for z in (1.9, 4.2):
        lathe(m, 0, 0, z, [(.09, 0), (.12, .02), (.12, .1), (.09, .12)], "VN_GOLD", 12)
    lathe(m, 0, 0, 7.0, [(.05, 0), (.1, .06), (.1, .12), (.03, .2), (.02, .5), (.0, .52)], "VN_GOLD", 12)
    for z in (2.3, 6.7):
        m.tube([(-.05, 0, z), (1.55, 0, z)], .032, "VN_STEEL", 8)
        m.ball(1.57, 0, z, .055, .055, .055, "VN_GOLD", 10, 8)

    def p(u, v):
        return .16 + 1.3 * u, .07 * math.sin(3.1 * v + 5 * u) * math.sin(math.pi * v) + .02 * math.sin(26 * u + 3 * v) * (.4 + .6 * abs(2 * v - 1)) + .012 * math.sin(47 * u - 5 * v), 2.36 + 4.28 * v + .03 * math.sin(math.pi * u) * (1 if v < .5 else -1)
    m.grid(p, 28, 40, "VN_FLAG")
    k = len(m.c) - 28 * 40
    for v in range(40):
        for u in range(28):
            band = v in (4, 5, 6, 34) or u in (0, 1, 26, 27)
            m.c[k + v * 28 + u] = (.34, .30, .22) if band else (1, 1, 1)
    for side in (-1, 1):  # the bowl's mark: a ring with three waves in it
        fr = (((.81, side * .1, 4.7), (-side, 0, 0), Z) if side > 0 else ((.81, side * .1, 4.7), X, Z))
        dye = (.95, .88, .7)
        for i in range(32):
            g, h = TAU * i / 32, TAU * (i + 1) / 32
            m.face([at(fr, q * math.cos(e), q * math.sin(e)) for q, e in ((.44, g), (.52, g), (.52, h), (.44, h))], "CLOTH", dye)
        for z, a in ((.16, .34), (-.02, .4), (-.2, .34)):
            f = lambda x: z + .055 * math.sin(x * 15.7)
            for i in range(20):
                x0, x1 = -a + a * i / 10, -a + a * (i + 1) / 10
                m.face([at(fr, x0, f(x0) - .032), at(fr, x1, f(x1) - .032), at(fr, x1, f(x1) + .032), at(fr, x0, f(x0) + .032)], "CLOTH", dye)
        m.face([at(fr, *q) for q in rect(-.42, .42, -.74, -.69)], "CLOTH", dye)
    for z in (2.3, 6.7):
        for x in (.3, .8, 1.3):
            m.tube([(x, 0, z), (x, .0, z + (.07 if z < 4 else -.07))], .008, "ROPE", 4)
    lathe(m, .8, -.16, 6.8, [(.03, 0), (.085, .02), (.09, .1), (.05, .16), (.0, .17)], "LANTERNGLASS", 10)
    m.tube([(.8, 0, 6.72), (.8, -.16, 6.98)], .012, "VN_STEEL", 6)
    hull(m, [(.42 * math.cos(TAU * k / 8), .42 * math.sin(TAU * k / 8)) for k in range(8)], 0, 2.2)
    return m


def booth():
    """Ticket booth: eight-sided, window with a brass grille, tariff boards, a stepped tin roof with a lamp."""
    r = random.Random(2)
    m = Mesh()
    R = 1.32
    c = [(R * math.cos(TAU * (k + .5) / 8), R * math.sin(TAU * (k + .5) / 8)) for k in range(8)]
    prism(m, inset(c, -.12), 0, .14, "VN_TREAD", .03)
    s8 = R * math.sin(TAU / 16) * 2
    ap8 = R * math.cos(TAU / 16)
    for k in range(8):
        g = 45 * k
        k0 = len(m.v)
        fr = front(-ap8)
        h = s8 / 2
        if k in (0, 1, 7):  # windows
            slab(m, fr, rect(-h, h, .14, 1.05), .06, "VN_DARKM", .01, -.06)
            plates(m, r, fr, -h, h, .16, 1.0, [("VN_SEAT", 2), ("VN_WHITE", 2)], .9, rivets=.6)
            slab(m, fr, rect(-h - .05, h + .05, 1.03, 1.09), .2, "VN_STEEL", .015, -.06)
            for i in range(9):
                x = -h + .06 + (2 * h - .12) * i / 8
                m.tube([(x, -ap8, 1.32 if k == 0 and 2 < i < 6 else 1.1), (x, -ap8, 2.05)], .009, "RAILBRASS", 5)
            m.tube([(-h, -ap8, 2.05), (h, -ap8, 2.05)], .02, "RAILBRASS", 6)
            slab(m, fr, rect(-h, h, 2.1, 2.5), .08, "VN_NAVY", .015, -.03)
            if k:
                for i in range(3):
                    slab(m, fr, rect(-h + .12, -h + r.uniform(.45, .8), 2.18 + .1 * i, 2.22 + .1 * i), .008, "VN_BOARD", .002, .05)
            else:
                tube_text(m, front(-ap8 - .05), "SEATS", -text_wide("SEATS", .2) / 2, 2.2, .2, "VN_NEON", .01, .025)
        else:
            slab(m, fr, rect(-h, h, .14, 2.5), .06, "VN_DARKM", .01, -.06)
            plates(m, r, fr, -h, h, .16, 2.5, [("VN_WHITE", 3), ("VN_GREY", 1)], .95, rivets=.5)
        slab(m, fr, rect(-h - .03, -h + .05, .14, 2.5), .09, "VN_GOLD", .015, -.02)
        between(m, k0, turn_about(g))
    for z, q, mat in ((2.5, .26, "VN_BONE"), (2.66, .12, "VN_GOLD"), (2.72, .34, "SHEET"), (2.86, .02, "VN_GREY"), (3.02, -.45, "VN_GREY")):
        prism(m, inset(c, -q), z, z + .15, mat, .03, mat)
    m.face([(x * .92, y * .92, .15) for x, y in c], "PLANKS")
    m.face([(x * .92, y * .92, 2.49) for x, y in c][::-1], "TERRACEGLOW")
    lathe(m, 0, 0, 3.17, [(.12, 0), (.14, .05), (.13, .3), (.08, .36)], "LANTERNGLASS", 12)
    lathe(m, 0, 0, 3.53, [(.17, 0), (.15, .04), (.03, .12), (.02, .4), (.0, .42)], "VN_STEEL", 12)
    hull(m, [(x * 1.06, y * 1.06) for x, y in c], 0, 3.0)
    return m


def turnstile():
    """Cabinet with a sloped lit top, three arms, a guard rail; 1.35 m of lane."""
    m = Mesh()
    block(m, -.17, .17, -.6, .6, 0, .86, "VN_DARKM", .04)
    r = random.Random(6)
    for fr, a in ((left(-.17), .6), (right(.17), .6)):
        plates(m, r, fr, -a + .05, a - .05, .08, .8, [("VN_WHITE", 2), ("VN_GREY", 1)], .8, deep=(.015, .03))
    slab(m, front(-.6), rect(-.13, .13, .1, .8, .04), .02, "VN_WHITE", .01)
    prof = [(-.64, .86), (.64, .86), (.64, .95), (.2, 1.06), (-.5, 1.0), (-.64, .92)]
    slab(m, ((-.2, 0, 0), Y, Z), prof, .4, "VN_STEEL", .02, fan=True)
    m.face([(-.1, -.46, 1.012), (.1, -.46, 1.012), (.1, -.3, 1.028), (-.1, -.3, 1.028)], "PANELGLASS")
    hub = (.24, .0, .82)
    lathe_x(m, hub, [(.09, 0), (.09, .1), (.05, .13), (.0, .13)], "VN_STEEL")
    for k in range(3):
        g = TAU * k / 3 + math.pi / 2 * 0
        d = (.62, math.sin(g) * .5, math.cos(g) * .5)
        if k:
            d = (.25, math.sin(g) * .55, math.cos(g) * .55 + .1)
        m.tube([add3(hub, (.1, 0, 0)), add3(hub, (.1 + d[0], d[1] if k else 0, d[2] if k else .02))], .021, "RAILBRASS", 8)
    m.tube([(.95, -.5, 0), (.95, -.5, .98), (.95, .5, .98), (.95, .5, 0)], .024, "VN_STEEL", 8)
    m.tube([(.95, -.5, .5), (.95, .5, .5)], .018, "VN_STEEL", 6)
    oblong_hull(m, -.18, .18, -.62, .62, 0, 1.05)
    oblong_hull(m, .92, .98, -.52, .52, 0, 1.0)
    return m


def add3(a, b):
    return tuple(p + q for p, q in zip(a, b))


def lathe_x(m, at_, profile, mat, n=12):
    k0 = len(m.v)
    lathe(m, 0, 0, 0, profile, mat, n)
    between(m, k0, lambda x, y, z: (at_[0] + z, at_[1] + y, at_[2] - x))


def figures():
    global _figures
    if _figures is None:
        _figures = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "venue_figures.json")))
    return _figures


def figure(m, name, mat, move=lambda x, y, z: (x, y, z), smooth=True):
    d = figures()[name]
    b = len(m.v)
    v = d["v"]
    m.v += [tuple(move(*v[i:i + 3])) for i in range(0, len(v), 3)]
    k = m.mat(mat)
    for i, f in enumerate(d["f"]):
        m.f.append(tuple(b + q for q in f))
        m.m.append(k)
        c = tuple(d["colours"][d["c"][i]]) if "c" in d else (1, 1, 1)
        m.c.append([tuple(round(q * d["k"][j], 3) for q in c) for j in f] if "k" in d else c)
        m.uv.append([(0, 0)] * len(f))
        m.smooth.append(smooth)
    return m


def fan(i):
    return figure(Mesh(), "VN_Fan%d" % i, "VN_FAN")


def champion():
    """The bowl's first champion, twice life size in old bronze, on a stepped block with a plate of names and flowers at the foot."""
    r = random.Random(17)
    m = Mesh()
    o = lambda R: [(R * math.cos(TAU * (k + .5) / 8), R * math.sin(TAU * (k + .5) / 8)) for k in range(8)]
    for R, z0, z1, mat in ((2.1, 0, .16, "VN_TREAD"), (1.75, .16, .34, "VN_BONE"), (1.2, .34, .62, "VN_GREY"), (1.05, .62, 1.95, "VN_BONE"), (1.24, 1.95, 2.12, "VN_WHITE"), (1.16, 2.12, 2.18, "VN_GOLD"), (1.0, 2.18, 2.34, "VN_BONE")):
        prism(m, o(R), z0, z1, mat, .04)
    ap = 1.05 * math.cos(TAU / 16)
    for k in range(8):
        k0 = len(m.v)
        fr = front(-ap)
        h = 1.05 * math.sin(TAU / 16)
        if k == 0:
            slab(m, fr, rect(-h + .06, h - .06, .8, 1.75, .06), .04, "BRONZE", .012, edge="VN_GOLD")
            for i in range(7):
                a = r.uniform(.16, .28)
                slab(m, fr, rect(-a, a, 1.56 - .1 * i, 1.585 - .1 * i), .008, "VN_GOLD", .002, .04)
        else:
            slab(m, fr, rect(-h + .07, h - .07, .78, 1.78, .08, "ac" if k % 2 else "bd"), .035, "VN_WHITE" if k % 2 else "VN_GREY", .012)
            studs(m, fr, -h + .07, h - .07, .78, 1.78, .035, .3, .05)
        between(m, k0, turn_about(45 * k))
    figure(m, "Champion", "VN_STATUE", lambda x, y, z: (1.75 * x, 1.75 * y, 2.34 + 1.75 * z))
    for i in range(70):  # flowers, candles in cups
        g, q = r.uniform(math.pi * 1.15, math.pi * 1.85), r.uniform(1.3, 1.95)
        x, y, z = q * math.cos(g), q * math.sin(g), .34 if q < 1.6 else .16
        if i % 5 == 0:
            lathe(m, x, y, z, [(.035, 0), (.04, .07), (.03, .08)], "LANTERNGLASS", 8)
        else:
            c = r.choice([(.6, .07, .05), (.65, .4, .05), (.6, .55, .45), (.4, .05, .2)])
            m.ball(x, y, z + .05, .045, .045, .035, "GOODS", 7, 5, c)
            m.ball(x + .03, y + .02, z + .03, .05, .02, .02, "GOODS", 6, 4, (.05, .13, .04))
    hull(m, o(1.75), 0, .62)
    hull(m, o(1.2), .62, 2.34)
    hull(m, o(.7), 2.34, 4.6)
    return m


def trap(kind):
    """A hatch in the sand, 3.2 x 2.2 m: heavy planks in a steel frame. A: shut; B: a grating with light and steam pipes under it."""
    r = random.Random(ord(kind))
    m = Mesh()
    for q in ((-1.6, 1.6, -1.1, -.94), (-1.6, 1.6, .94, 1.1), (-1.6, -1.44, -.94, .94), (1.44, 1.6, -.94, .94)):
        block(m, *q, .0, .15, "VN_STEEL", .02)
        x, y = (q[0] + q[1]) / 2, (q[2] + q[3]) / 2
    for x in (-1.52, -.76, 0, .76, 1.52):
        for y in (-1.02, 1.02):
            stud(m, flat(.15), x, y, 0, .035)
    if kind == "A":
        x = -1.43
        while x < 1.42:
            w = min(r.uniform(.17, .27), 1.43 - x)
            if 1.43 - x - w < .08:
                w = 1.43 - x
            block(m, x + .005, x + w - .005, -.93, .93, .05, .12 + r.uniform(-.012, .012), "PLANKS", .012)
            x += w
        for y in (-.6, .6):
            block(m, -1.4, 1.4, y - .06, y + .06, .12, .145, "RUST", .008)
            for i in range(9):
                stud(m, flat(.145), -1.3 + .325 * i, y, 0, .02)
        for x in (-.7, .7):
            pts = [(x + .13 * math.cos(TAU * k / 14), .13 * math.sin(TAU * k / 14), .15 + .012 * (k % 7 == 0)) for k in range(15)]
            m.tube(pts, .016, "VN_STEEL", 6)
    else:
        m.face([(-1.43, -.93, .02), (1.43, -.93, .02), (1.43, .93, .02), (-1.43, .93, .02)], "DARK")
        for x in (-.8, .8):
            block(m, x - .4, x + .4, -.05, .05, .02, .05, "PANELGLASS", .005)
        for i in range(17):
            x = -1.36 + 2.72 * i / 16
            block(m, x - .014, x + .014, -.94, .94, .07, .125, "VN_STEEL", .004)
        for y in (-.5, 0, .5):
            block(m, -1.43, 1.43, y - .014, y + .014, .06, .12, "VN_STEEL", .004)
    hull(m, [], 0, 0)
    return m


def cover(kind):
    """Things to fight round on the sand. A: a stump of a column with rings for chains; B: a leaning slab of plate on struts."""
    r = random.Random(ord(kind) + 5)
    m = Mesh()
    if kind == "A":
        o = lambda R: [(R * math.cos(TAU * (k + .5) / 8), R * math.sin(TAU * (k + .5) / 8)) for k in range(8)]
        for R, z0, z1, mat in ((.95, 0, .22, "VN_TREAD"), (.82, .22, .34, "VN_GREY"), (.56, .34, 1.5, "VN_DARKM"), (.68, 1.5, 1.62, "VN_GOLD"), (.62, 1.62, 1.9, "VN_BONE")):
            prism(m, o(R), z0, z1, mat, .035)
        for k in range(8):
            k0 = len(m.v)
            h = .56 * math.sin(TAU / 16)
            fr = front(-.56 * math.cos(TAU / 16))
            slab(m, fr, rect(-h + .03, h - .03, .42, r.uniform(1.2, 1.46), .06, r.choice(("a", "c", "bd"))), .05, r.choice(("VN_WHITE", "VN_BONE", "VN_SEAT")), .014)
            studs(m, fr, -h + .03, h - .03, .42, 1.2, .05, .35, .05)
            if k % 4 == 0:
                m.tube([at(fr, .1 * math.cos(TAU * i / 12), 1.02 + .1 * math.sin(TAU * i / 12) - .06, .09) for i in range(13)], .016, "VN_STEEL", 6)
            between(m, k0, turn_about(45 * k + 22.5))
        rim, tops = o(.57), [r.uniform(2.0, 2.75) for _ in range(8)]  # where the column broke off: an uneven crown, a core of rods
        rim = [(x * (1 - .06 * i % 2), y) for i, (x, y) in enumerate(rim)]
        mid = (.08, -.05, 2.08)
        for k in range(8):
            j = (k + 1) % 8
            a, b = rim[k], rim[j]
            half_way = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (tops[k] + tops[j]) / 2 + r.uniform(-.16, .2))
            low_ = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, 1.88)
            for q in ([(*a, 1.88), low_, half_way, (*a, tops[k])], [low_, (*b, 1.88), (*b, tops[j]), half_way]):
                m.face(q, "VN_BONE")
            m.face([(*a, tops[k]), half_way, mid], "VN_BONE", (.72, .7, .66))
            m.face([half_way, (*b, tops[j]), mid], "VN_BONE", (.8, .78, .74))
        for k in range(5):
            g = TAU * k / 5 + .4
            x, y = .26 * math.cos(g), .26 * math.sin(g)
            m.tube([(x, y, 2.0), (x * 1.05, y * 1.05, 2.6), (x * r.uniform(1.1, 2.2), y * r.uniform(1.1, 2.0), 2.75 + r.uniform(0, .4))], .017, "RUST", 5)
        hull(m, o(.9), 0, 1.95)
    else:
        k0 = len(m.v)
        slab(m, front(0), rect(-1.35, 1.35, 0, 1.35, .3, "cd"), .16, "VN_DARKM", .03)
        plates(m, r, front(-.16), -1.3, 1.3, .05, 1.0, [("VN_WHITE", 3), ("VN_SEAT", 2), ("RUST", 1)], 1.0, deep=(.02, .06), rivets=.9)
        slab(m, front(-.16), rect(-1.02, 1.02, 1.02, 1.3), .05, "VN_GREY", .02)
        between(m, k0, lambda x, y, z: (x, y * .97 + z * .26, z * .97 - y * .26 * .5))
        for x in (-.95, .95):
            m.tube([(x, .3, 1.05), (x, 1.0, .05)], .05, "VN_STEEL", 7)
            block(m, x - .16, x + .16, .85, 1.15, 0, .06, "VN_STEEL", .012)
        oblong_hull(m, -1.35, 1.35, -.2, 1.0, 0, 1.2)
    return m


def litter(kind):
    """What lies about on the sand between bouts. A: a buckler, a snapped blade, a helmet; B: a tether block with its chain; C: a heap of fresh sand, shovel, rake, pails."""
    r = random.Random(ord(kind) + 70)
    m = Mesh()
    if kind == "A":
        k0 = len(m.v)
        lathe(m, 0, 0, 0, [(.0, .1), (.09, .09), (.11, .05), (.3, .03), (.33, .0), (.35, .0), (.35, .025), (.31, .05), (.12, .075)], "VN_STEEL", 24)
        for k in range(10):
            m.ball(.32 * math.cos(TAU * k / 10), .32 * math.sin(TAU * k / 10), .03, .014, .014, .014, "VN_GOLD", 6, 4)
        between(m, k0, lambda x, y, z: (x * .95 - z * .3, y, .12 + z * .95 + x * .3))
        block(m, .55, 1.25, .28, .33, .085, .1, "VN_STEEL", .006)
        m.face([(1.25, .28, .1), (1.42, .3, .092), (1.25, .33, .1)], "VN_STEEL")
        m.tube([(.55, .305, .1), (.33, .31, .1)], .018, "WICKER", 7)
        m.tube([(.55, .2, .1), (.55, .42, .1)], .016, "VN_GOLD", 7)
        k0 = len(m.v)
        lathe(m, 0, 0, 0, [(.12, 0), (.135, .04), (.14, .13), (.11, .22), (.05, .26), (.0, .265)], "VN_SEAT", 18)
        block(m, -.09, .09, -.16, -.1, .06, .1, "VN_DARKM", .008)
        block(m, -.012, .012, -.15, .13, .2, .3, "VN_STEEL", .005)
        between(m, k0, lambda x, y, z: (-.5 + x, .5 + y * .5 - z * .86, .2 + z * .5 + y * .86))
    elif kind == "B":
        prism(m, [(.42 * math.cos(TAU * (k + .5) / 6), .42 * math.sin(TAU * (k + .5) / 6)) for k in range(6)], 0, .3, "VN_BONE", .05)
        m.tube([(.12 * math.cos(TAU * k / 14), 0, .34 + .12 * math.sin(TAU * k / 14)) for k in range(15)], .022, "VN_STEEL", 7)
        x, y, g = .1, 0, .2
        for k in range(34):  # the chain, link by link
            g += r.uniform(-.38, .4)
            x, y = x + .085 * math.cos(g), y + .085 * math.sin(g)
            z = max(.1, .42 - .07 * k)
            c, s = math.cos(g), math.sin(g)
            up = k % 2
            m.tube([(x + c * .058 * math.cos(TAU * q / 8) - s * .03 * math.sin(TAU * q / 8) * (1 - up), y + s * .058 * math.cos(TAU * q / 8) + c * .03 * math.sin(TAU * q / 8) * (1 - up),
                     z + .03 * math.sin(TAU * q / 8) * up) for q in range(9)], .011, "VN_STEEL", 5)
        m.tube([(x + .13 * math.cos(TAU * q / 14), y + .13 * math.sin(TAU * q / 14), .1) for q in range(15)], .024, "VN_STEEL", 7)
    else:
        m.grid(lambda u, v: (1.1 * v * math.cos(TAU * u) * (1 + .12 * math.sin(TAU * 3 * u)), .8 * v * math.sin(TAU * u) * (1 + .1 * math.sin(TAU * 2 * u + 1)),
                             .07 + .52 * (1 - v) ** 1.25 + .02 * math.sin(23 * u + 9 * v)), 28, 10, "VN_SAND", (.86, .82, .76))
        m.tube([(.2, .1, .35), (.62, -.2, 1.55)], .02, "WOODPOLE", 7)
        k0 = len(m.v)
        m.grid(lambda u, v: (.13 * (2 * u - 1) * (1 - .4 * v * v), .03 * (2 * u - 1) ** 2, -.3 * v), 8, 6, "VN_STEEL")
        between(m, k0, lambda x, y, z: (.2 + x + .1 * z, .1 + y - .1 * z, .37 + z))
        m.tube([(-1.5, -.7, .1), (.25, -1.05, .11)], .018, "WOODPOLE", 7)
        m.tube([(-1.57, -1.0, .11), (-1.43, -.4, .11)], .02, "WOODPOLE", 7)
        for k in range(9):
            y = -.98 + .07 * k
            m.tube([(-1.56 + .017 * k, y, .11), (-1.6 + .017 * k, y, .05)], .008, "VN_STEEL", 4)
        for x, y in ((1.35, .4), (1.6, .05)):
            lathe(m, x, y, .05, [(.12, 0), (.155, .28), (.165, .29), (.16, .3), (.145, .28), (.115, .03), (.0, .03)], "VN_STEEL", 18)
            m.tube([(x - .155, y, .33), (x - .1, y + .05, .47), (x + .1, y + .05, .47), (x + .155, y, .33)], .007, "IRON", 5)
    hull(m, [], 0, 0) if kind == "A" else oblong_hull(m, *((-.4, .4, -.4, .4, 0, .3) if kind == "B" else (-.7, .7, -.5, .5, 0, .5)))
    return m


def box():
    """The governor's box over the back gate: a plated balcony on two posts, a taut crimson roof, a command seat and four more."""
    r = random.Random(44)
    m = Mesh()
    a, y0, y1, z = 3.5, -26.3, -20.2, 5.1       # the front looks into the pit, to +Y
    block(m, -a, a, y0, y1, z, z + .35, "VN_DARKM", .03)
    m.box(-a + .05, a - .05, y0, y1 - .1, z + .35, z + .37, "VN_MAT")
    sides = ((inner_face(y1), a, y1), (right(a), None, None), (left(-a), None, None))
    for k, (fr, _, _) in enumerate(sides):
        lo, hi = ((-a, a), (y0, y1), (-y1, -y0))[k]
        slab(m, fr, rect(lo, hi, z - .12, z + .4), .12, "VN_GREY", .03, edge="VN_STEEL")
        plates(m, r, (at(fr, 0, 0, .0), fr[1], fr[2]), lo + .04, hi - .04, z + .42, z + 1.25, [("VN_WHITE", 5), ("VN_GREY", 1)], 1.4, deep=(.05, .1), rivets=.8)
        slab(m, fr, rect(lo, hi, z + 1.27, z + 1.42), .2, "VN_WHITE", .035)
        slab(m, fr, rect(lo, hi, z + .4, z + .46), .16, "VN_GOLD", .015)
        slab(m, (at(fr, 0, 0, -.12), fr[1], fr[2]), rect(lo, hi, z + .37, z + 1.27), .12, "VN_DARKM", .01)
    cloth_panel(m, (at(inner_face(y1), 0, 0, .06), (-1, 0, 0), Z), -1.0, 1.0, z - 1.25, z + 1.15, d=.12, seed=2)
    for s in (-1, 1):
        lathe(m, s * 2.7, y1 - .5, 0, [(.5, 0), (.5, .2), (.36, .3), (.27, .5), (.25, 4.4), (.34, 4.5), (.3, 4.6), (.5, 5.05), (.5, 5.1)], "VN_BONE", 16)
        for q in (1.4, 3.2):
            lathe(m, s * 2.7, y1 - .5, q, [(.26, 0), (.31, .02), (.31, .16), (.26, .18)], "VN_GOLD", 16)
        hull(m, [(s * 2.7 + .4 * math.cos(TAU * k / 8), y1 - .5 + .4 * math.sin(TAU * k / 8)) for k in range(8)], 0, 5)
        for y in (y0 + .4, y1 - .25):
            block(m, s * (a - .2) - .08, s * (a - .2) + .08, y - .08, y + .08, z + .37, z + 3.7, "VN_WHITE", .025)
            block(m, s * (a - .2) - .1, s * (a - .2) + .1, y - .1, y + .1, z + 3.3, z + 3.42, "VN_GOLD", .015)
            m.ball(s * (a - .2), y, z + 3.82, .1, .1, .1, "VN_GOLD", 12, 8)
        cloth_x = s * (a - .2)
        m.tube([(cloth_x, y0 + .4, z + 3.6), (cloth_x, y1 - .25, z + 3.6)], .045, "VN_GOLD", 8)
        for i in range(3):
            y = y0 + 1.2 + 1.7 * i
            lathe(m, s * (a - .75), y, z + 3.0, [(.0, -.02), (.09, 0), (.12, .08), (.1, .2), (.05, .26)], "LANTERNGLASS", 12)
            m.tube([(s * (a - .75), y, z + 3.24), (s * (a - .75), y, z + 3.72)], .009, "IRON", 4)
    m.grid(lambda u, v: ((a - .2) * (2 * u - 1), y0 + .4 + (y1 - y0 - .65) * v, z + 3.6 + .5 * math.sin(math.pi * u) + .02 * math.sin(40 * v) * math.sin(math.pi * u)), 24, 30, "VN_CRIMSON")
    m.grid(lambda u, v: ((a - .2) * (1 - 2 * u), y0 + .4 + (y1 - y0 - .65) * v, z + 3.57 + .5 * math.sin(math.pi * u)), 24, 6, "VN_CRIMSON", (.6, .6, .6))
    for y in (y1 - .25, y0 + .4):
        m.tube([((a - .2) * (2 * u / 16 - 1), y, z + 3.6 + .5 * math.sin(math.pi * u / 16)) for u in range(17)], .04, "VN_GOLD", 8)
    # The command seat: a straight back with cut corners, light along its edge; four plain ones beside it.
    for x, w, h in ((0, .5, 1.75), (-2.2, .32, 1.05), (-1.25, .32, 1.05), (1.25, .32, 1.05), (2.2, .32, 1.05)):
        y, f = -23.2, z + .37
        block(m, x - w, x + w, y - .35, y + .4, f, f + .4, "VN_DARKM", .04)
        block(m, x - w + .06, x + w - .06, y - .25, y + .38, f + .4, f + .5, "VN_CRIMSON", .04)
        slab(m, inner_face(y - .3), rect(-x - w, -x + w, f + .1, f + h, .14, "cd"), .12, "VN_WHITE", .03)
        slab(m, inner_face(y - .3), rect(-x - w + .09, -x + w - .09, f + .5, f + h - .12, .1, "cd"), .05, "VN_CRIMSON", .03, .12)
        for s in (-1, 1):
            block(m, x + s * w - .07, x + s * w + .07, y - .3, y + .35, f + .4, f + .68, "VN_GREY", .025)
        if w > .4:
            star(m, inner_face(y - .3), 0, f + h + .32, .26, .04, "VN_GOLD", .04)
            slab(m, inner_face(y - .3), rect(-.03, .03, f + h - .02, f + h + .1), .05, "VN_GOLD", .01)
    return m


PIECES = {"VN_ST_Pit": pit, "VN_ST_Ring": ring, "VN_ST_Rib": rib, "VN_ST_Lamps": lamps, "VN_ST_Screen": screen, "VN_ST_Banner": banner, "VN_ST_Booth": booth,
          "VN_ST_Turnstile": turnstile, "VN_ST_Champion": champion, "VN_ST_Box": box, "VN_ST_LitterA": lambda: litter("A"), "VN_ST_LitterB": lambda: litter("B"), "VN_ST_LitterC": lambda: litter("C"), "VN_ST_Pylon": pylon, "VN_ST_Hoarding": hoarding, "VN_ST_TrapA": lambda: trap("A"), "VN_ST_TrapB": lambda: trap("B"),
          "VN_ST_CoverA": lambda: cover("A"), "VN_ST_CoverB": lambda: cover("B")}
for _s, _r in (("_S", 0), ("_R", 1)):
    PIECES["VN_ST_Stand" + _s] = lambda r=_r: stand(r, 0)
    PIECES["VN_ST_StandGate" + _s] = lambda r=_r: stand(r, 1)
    for _k in ("Bar", "Bets", "Shutter", "Store", "Stair", "Gate", "Main"):
        if _k != "Main" or not _r:
            PIECES["VN_ST_Ground%s%s" % (_k, _s)] = lambda k=_k, r=_r: ground(k, r)
    for _k in "AB":
        PIECES["VN_ST_Gallery%s%s" % (_k, _s)] = lambda k=_k, r=_r: gallery(k, r)
        PIECES["VN_ST_Attic%s%s" % (_k, _s)] = lambda k=_k, r=_r: top(k, r)
        PIECES["VN_ST_Low%s%s" % (_k, _s)] = lambda k=_k, r=_r: low(k, r)
    for _k in "ABC":
        PIECES["VN_ST_Upper%s%s" % (_k, _s)] = lambda k=_k, r=_r: upper(k, r)
    for _k, _o in (("L", 0), ("R", 1)):
        PIECES["VN_ST_Fall%s%s" % (_k, _s)] = lambda o=_o, r=_r: broken(r, o)
    for _k in ("A", "B", "Torn"):
        PIECES["VN_ST_Sail%s%s" % (_k, _s)] = lambda k=_k, r=_r: sail(k, r)
for _i in range(12):
    PIECES["VN_Fan%d" % _i] = lambda i=_i: fan(i)
