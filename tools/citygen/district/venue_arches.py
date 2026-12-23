"""The Harbour Bowl's outer wall: three storeys of arches, eighty round the bowl in each, half columns between them that grow finer from storey to
storey, a closed attic with corbels and masts, and the side that fell. The old amphitheatre's plan, cast by engineers: every arch
stone is a bolted casting, columns carry conduits and collars, plates stand off a dark core.

Same coordinates as venue_stadium.py: the wall's face at y = -OUT, a bay 8.6 m wide holds two arches; z from the storey's foot.
"""
import math
import random

from kit import Mesh
from venue_shapes import (TAU, Z, at, between, block, bulkhead_lamp, cross, front, lathe, oblong_hull, pipe_run, plates, prism, rect, slab, star, stud, studs, sweep, tube_text)

BAY, OUT, THICK = 8.6, 41.07, 1.1
W = BAY / 2
STOREY, FREE = 5.2, 4.34          # a storey's height, and up to its beam
HALF, SPRING, RING = 1.36, 2.72, .44   # an arch: half its width, where the curve starts, how deep its stones are
CASTS = [("VN_BONE", 5), ("VN_WHITE", 3), ("VN_GREY", 1.2)]


def inner_face(y):
    """Drawing on the wall's back, towards the pit; its first axis runs to -X."""
    return (0, y, 0), (-1, 0, 0), Z


def pick(r, mats=CASTS):
    return r.choices([a for a, _ in mats], [b for _, b in mats])[0]


def clip(m, start):
    """What stands on the joint between two bays: each bay brings its half."""
    m.v[start:] = [(min(max(x, -W), W), y, z) for x, y, z in m.v[start:]]


def turned(m, x, y, profile, mat, flutes=0, n=16):
    """Half a turned shaft that looks out along -Y; profile: (radius, height), flutes hollowed out of it."""
    nu = 4 * flutes if flutes else n

    def p(u, v):
        k = min(int(v * (len(profile) - 1) + 1e-6), len(profile) - 2)
        t = v * (len(profile) - 1) - k
        q = profile[k][0] + (profile[k + 1][0] - profile[k][0]) * t
        z = profile[k][1] + (profile[k + 1][1] - profile[k][1]) * t
        g = -math.pi - .25 + (math.pi + .5) * u
        if flutes:
            q *= 1 - .085 * abs(math.sin(flutes * math.pi * u)) ** .6
        return x + q * math.cos(g), y + q * math.sin(g), z
    m.grid(p, nu, len(profile) - 1, mat)


def column(m, r, x, z0, order):
    """A half column on its pedestal, 4.34 m. order 0: smooth, with bolted collars; 1: fluted, with coils at its head; 2: fluted, with a crown of fins."""
    y = -OUT - .06
    q, s = .36 - .03 * order, .4
    block(m, x - .56, x + .56, y - .52, y + .1, z0, z0 + .14, "VN_GREY", .03)
    block(m, x - .5, x + .5, y - .46, y + .1, z0 + .14, z0 + .62, pick(r), .025)
    slab(m, front(y - .46, x, z0), rect(-.34, .34, .22, .54, .06), .03, "VN_WHITE", .01)
    block(m, x - .55, x + .55, y - .5, y + .1, z0 + .62, z0 + .72, "VN_GREY", .025)
    a, b = z0 + .72, z0 + FREE
    turned(m, x, y, [(q + .12, a), (q + .14, a + .05), (q + .11, a + .1), (q + .04, a + .12), (q + .08, a + .17), (q + .06, a + .2), (q, a + .24)], "VN_BONE")
    turned(m, x, y, [(q, a + .24), (q * 1.02, a + 1.2), (q * .95, b - .5)], "VN_BONE", 0 if order == 0 else 9)
    if order == 0:
        for z in (a + .95, a + 2.0, b - .62):
            turned(m, x, y, [(q, z), (q + .05, z + .02), (q + .05, z + .14), (q, z + .16)], "VN_STEEL")
            for k in range(5):
                g = math.radians(200 + 35 * k)
                m.ball(x + (q + .055) * math.cos(g), y + (q + .055) * math.sin(g), z + .08, .022, .022, .022, "VN_STEEL", 6, 4)
        turned(m, x, y, [(q, b - .5), (q + .03, b - .42), (q + .03, b - .36), (q, b - .34), (q + .13, b - .2), (q + .14, b - .16)], "VN_WHITE")
    elif order == 1:
        for k in range(4):  # an insulator's rings
            z = b - .5 + .06 * k
            turned(m, x, y, [(q, z), (q + .05, z + .015), (q + .05, z + .035), (q, z + .05)], "VN_GOLD")
        for e in (-1, 1):  # two coils
            c = (x + e * .36, y - .3, b - .28)
            for j, rad in enumerate((.19, .13, .07)):
                k0 = len(m.v)
                lathe(m, 0, 0, 0, [(rad, 0), (rad, .05 + .04 * j), (rad - .03, .07 + .04 * j), (rad - .05, .05 + .04 * j)], "VN_GOLD" if j == 1 else "VN_WHITE", 16)
                between(m, k0, lambda px, py, pz, c=c: (c[0] + px, c[1] - pz, c[2] + py))
        block(m, x - .4, x + .4, y - .36, y + .1, b - .3, b - .16, "VN_WHITE", .03)
    else:
        turned(m, x, y, [(q, b - .72), (q + .05, b - .7), (q + .05, b - .65), (q, b - .63), (q + .02, b - .5), (q + .16, b - .16)], "VN_BONE")
        for row, (z, h, lean) in enumerate(((b - .62, .26, .12), (b - .44, .28, .2))):
            for k in range(6):
                g = math.radians(192 + 31 * k + 15 * row)
                c, d = math.cos(g), math.sin(g)
                foot, top = q + .03, q + .03 + lean
                w = .062
                pts = [(foot, 0, -w), (foot, 0, w), (top, h * .8, w * .7), (top + .05, h, 0), (top, h * .8, -w * .7)]
                p = [(x + a * c - t * d, y + a * d + t * c, z + e) for a, e, t in pts]
                m.face(p, "VN_GOLD" if row else "VN_WHITE")
                m.face([(px + .015 * c, py + .015 * d, pz - .012) for px, py, pz in p][::-1], "VN_GREY")
    block(m, x - s - .1, x + s + .1, y - s - .08, y + .1, b - .16, b, "VN_WHITE", .025)
    if r.random() < .6:  # a conduit clipped to its side
        e = r.choice((-1, 1))
        px, py = x + e * (q + .05) * math.cos(.5), y - (q + .05) * math.sin(.5)
        m.tube([(px, py, a), (px, py, b)], .026, "PIPE", 6)
        for z in (a + .5, a + 1.5, a + 2.5):
            block(m, px - .045, px + .045, py - .04, py + .05, z, z + .05, "VN_STEEL", .01)


def beam(m, r, z, over=(-W, 0.0, W)):
    """The band over a storey, .86 m: three steps, a plated frieze with slots, teeth, a heavy cap that throws the rain off; it comes forward over the columns."""
    y = -OUT
    for x0, x1, o in [(-W, W, 0.0)] + [(max(-W, x - .52), min(W, x + .52), .44) for x in over]:
        for a, b, d, mat in ((0, .1, .10, "VN_GREY"), (.1, .2, .13, "VN_BONE"), (.2, .25, .17, "VN_GOLD"), (.25, .56, .07, "VN_DARKM"), (.56, .63, .2, "VN_GREY"), (.63, .78, .36, "VN_BONE"), (.78, .86, .42, "VN_WHITE")):
            block(m, x0, x1, y - o - d, y + THICK * .8, z + a, z + b, mat, .02)
        fr = front(y - o - .07)
        slab(m, front(y - o - .2), rect(x0 + .03, x1 - .03, z + .572, z + .592), .012, "PANELGLASS", .002)  # a thread of light under the cap
        if o:
            slab(m, fr, rect(x0 + .06, x1 - .06, z + .27, z + .54, .05), .04, "VN_WHITE", .012)
            if x1 - x0 > .8:
                star(m, fr, (x0 + x1) / 2, z + .41, .1, .02, "VN_GOLD", .04, ring=False)
        else:
            for a, b in zip((-W,) + tuple(x + .52 for x in over if x < W), tuple(x - .52 for x in over if x > -W) + (W,)):
                if b - a < .3:
                    continue
                plates(m, r, fr, a + .02, b - .02, z + .27, z + .54, CASTS, .95, deep=(.03, .06), rivets=.5)
                n = int((b - a) / .27)
                for i in range(n):
                    x = a + (b - a) * (i + .5) / n
                    block(m, x - .065, x + .065, y - .3, y - .05, z + .565, z + .635, "VN_BONE", .012)


def arch_ring(m, r, fr, cx, spring, half=HALF, deep=RING, n=9, t=(.06, .11), key=True):
    """The stones round an arch, each a casting of its own thickness with a bolt or two, the middle one larger."""
    for i in range(n):
        a, b = math.pi * i / n + .006, math.pi * (i + 1) / n - .006
        mid = key and i == n // 2
        o = half + deep + (.14 if mid else 0)
        q = [(cx + k * math.cos(g), spring + k * math.sin(g)) for k, g in ((half, a), (o, a), (o, (a + b) / 2), (o, b), (half, b), (half, (a + b) / 2))]
        d = .2 if mid else r.uniform(*t)
        slab(m, fr, q, d, "VN_WHITE" if mid else pick(r), .018, fan=True)
        g = (a + b) / 2
        if mid:
            star(m, fr, cx, spring + half + .27, .13, .025, "VN_GOLD", d, ring=False)
        elif r.random() < .7:
            for k in (half + .1, half + deep - .1):
                stud(m, fr, cx + k * math.cos(g), spring + k * math.sin(g), d, .022)


def openings(m, z0, arches, y0, y1, mat, n=12, x0=-W, x1=W, top=FREE):
    """The wall's core round its arches: face, back, and the inside of every arch. arches: (middle, half width, spring)."""
    for y, flip in ((y0, False), (y1, True)):
        def put(q):
            p = [(a, y, z0 + b) for a, b in q]
            m.face(p[::-1] if flip else p, mat)
        x = x0
        for cx, h, s in arches:
            put(rect(x, cx - h, 0, top))
            arc = [(cx + h * math.cos(math.pi * (1 - i / n)), s + h * math.sin(math.pi * (1 - i / n))) for i in range(n + 1)]
            for (a, za), (b, zb) in zip(arc, arc[1:]):
                put([(a, za), (b, zb), (b, top), (a, top)])
            x = cx + h
        put(rect(x, x1, 0, top))
    for cx, h, s in arches:
        path = [(cx - h, 0), (cx - h, s)] + [(cx + h * math.cos(math.pi * (1 - i / n)), s + h * math.sin(math.pi * (1 - i / n))) for i in range(1, n)] + [(cx + h, s), (cx + h, 0)]
        for (a, za), (b, zb) in zip(path, path[1:]):
            m.face([(a, y0, z0 + za), (a, y1, z0 + za), (b, y1, z0 + zb), (b, y0, z0 + zb)], mat)


def spandrel(m, fr, cx, side, wall, z0, spring, r, half=HALF):
    """The corner between an arch and a column: a plate that follows the stones, with a lamp or a bolt circle."""
    o = half + RING + .05
    pts = []
    for i in range(9):
        g = math.radians(8 + 76 * i / 8)
        x = cx + side * o * math.cos(g)
        pts.append((x if side * (wall - x) > 0 else wall, z0 + spring + o * math.sin(g)))
    corner = (wall, z0 + FREE - .05)
    pts = [p for p in pts if p[1] < corner[1]]
    d, mat = .05, pick(r)
    for a, b in zip(pts, pts[1:]):
        q = [at(fr, *a, d), at(fr, *corner, d), at(fr, *b, d)]
        m.face(q if side > 0 else q[::-1], mat)
        q = [at(fr, *a, 0), at(fr, *a, d), at(fr, *b, d), at(fr, *b, 0)]
        m.face(q if side > 0 else q[::-1], mat)
    e = (pts[-1][0], corner[1])
    q = [at(fr, *pts[-1], d), at(fr, *corner, d), at(fr, *e, d)]
    m.face(q if side > 0 else q[::-1], mat)


def storey(m, r, z0, order, arches=((-2.15, HALF, SPRING), (2.15, HALF, SPRING)), hulls=True):
    """One storey of a bay with its two arches, columns on both joints and in the middle, and the beam on top."""
    y, yb = -OUT, -OUT + THICK
    openings(m, z0, arches, y, yb, "VN_DARKM")
    fr, bk = front(y), inner_face(yb)
    edges = []
    x = -W
    for cx, h, s in arches:
        edges.append((x, cx - h))
        x = cx + h
        arch_ring(m, r, fr, cx, z0 + s, h)
        arch_ring(m, r, bk, -cx, z0 + s, h, t=(.03, .06), key=False)
        for e in (-1, 1):  # where the curve starts: a moulded block through the wall
            a, b = sorted((cx + e * (h - .05), cx + e * (h + .46)))
            block(m, a, b, y - .12, yb + .06, z0 + s - .2, z0 + s - .02, "VN_WHITE", .03)
            block(m, a + .02, b - .02, y - .08, yb + .03, z0 + s - .27, z0 + s - .2, "VN_GOLD", .012)
    edges.append((x, W))
    low = min(s for _, _, s in arches)
    columns = [-W, W] + ([0.0] if len(arches) == 2 else [])
    for a, b in edges:  # the piers: plates of three heights, each side of the column
        parts = [(a, -W, b)] if a <= -W else [(a, W, b)] if b >= W else [(a, 0.0, b)]
        for lo, c, hi in parts:
            for u, v in ((lo, c - .4), (c + .4, hi)):
                if v - u > .12:
                    plates(m, r, (fr[0], fr[1], fr[2]), u + .01, v - .01, z0 + .02, z0 + low - .3, CASTS, .8, deep=(.03, .09), rivets=.6)
            plates(m, r, bk, -hi, -lo, z0 + .02, z0 + low - .3, [("VN_BONE", 3), ("VN_GREY", 2), ("VN_TREAD", 1)], 1.2, deep=(.02, .05), rivets=.3)
    for cx, h, s in arches:
        for e in (-1, 1):
            wall = 0.0 if e * cx < 0 else e * W
            spandrel(m, fr, cx, e, wall - (e * .36), z0, s, r, h)
    for x in columns:
        k0 = len(m.v)
        column(m, r, x, z0, order)
        if abs(x) == W:
            clip(m, k0)
    beam(m, r, z0 + FREE)
    if hulls:
        for a, b in edges:
            oblong_hull(m, a, b, y - .5, yb, z0, z0 + SPRING + .6)
        oblong_hull(m, -W, W, y - .3, yb, z0 + FREE, z0 + STOREY)


def attic(m, r, z0, kind):
    """The closed top storey, 4.2 m: flat ribs, a small window or a bronze shield between them, corbels for the masts and a cap."""
    y, yb, h = -OUT, -OUT + THICK, 4.2
    fr, bk = front(y), inner_face(yb)
    block(m, -W, W, y, yb, z0, z0 + h - .5, "VN_DARKM", .01)
    for k, cx in enumerate((-2.15, 2.15)):
        a, b = cx - 1.72, cx + 1.72
        if (k + (kind == "B")) % 2 == 0:  # a window in a heavy frame
            f = .55
            for q in ((a, cx - f - .22, 0, 2.4), (cx + f + .22, b, 0, 2.4), (cx - f - .22, cx + f + .22, 0, .62)):
                plates(m, r, fr, q[0], q[1], z0 + q[2] + .02, z0 + q[3], CASTS, 1.2, deep=(.03, .08), rivets=.5)
            for q in (rect(cx - f - .22, cx - f, z0 + .64, z0 + 2.38), rect(cx + f, cx + f + .22, z0 + .64, z0 + 2.38), rect(cx - f, cx + f, z0 + .64, z0 + .86), rect(cx - f, cx + f, z0 + 2.06, z0 + 2.38)):
                slab(m, fr, q, .16, "VN_WHITE", .03)
            slab(m, fr, rect(cx - f, cx + f, z0 + .86, z0 + 2.06), .01, "DARK", .002)
            for i in range(1, 4):
                m.tube([(cx - f + 2 * f * i / 4, y - .06, z0 + .86), (cx - f + 2 * f * i / 4, y - .06, z0 + 2.06)], .017, "VN_STEEL", 6)
            m.tube([(cx - f, y - .06, z0 + 1.46), (cx + f, y - .06, z0 + 1.46)], .017, "VN_STEEL", 6)
        else:
            plates(m, r, fr, a, b, z0 + .02, z0 + 2.4, CASTS, 1.5, deep=(.03, .08), rivets=.5)
            k0 = len(m.v)
            lathe(m, 0, 0, 0, [(.92, 0), (.92, .12), (.84, .17), (.78, .12), (.5, .2), (.2, .26), (.0, .27)], "VN_GOLD", 28)
            between(m, k0, lambda px, py, pz, cx=cx: (cx + px, y - .06 - pz, z0 + 1.3 + py))
            star(m, front(y - .27), cx, z0 + 1.3, .5, .04, "VN_GOLD", 0, ring=False)
            for i in range(12):
                g = TAU * i / 12
                stud(m, front(y - .06), cx + .88 * math.cos(g), z0 + 1.3 + .88 * math.sin(g), .15, .03)
        plates(m, r, fr, a, b, z0 + 2.72, z0 + 3.68, CASTS, 1.3, deep=(.03, .07), rivets=.6)
        slab(m, fr, rect(a, b, z0 + 2.42, z0 + 2.7), .14, "VN_GREY", .03)
        for i in range(3):  # corbels
            x = cx - 1.15 + 1.15 * i
            q = [(0, 2.05), (.2, 2.2), (.44, 2.45), (.5, 2.55), (.5, 2.72), (0, 2.72)]
            for e in (-1, 1):
                p = [(x + e * .15, y - .1 - a2, z0 + b2) for a2, b2 in q]
                m.face(p if e < 0 else p[::-1], "VN_BONE")
            for (a2, b2), (c2, d2) in zip(q, q[1:]):
                m.face([(x - .15, y - .1 - a2, z0 + b2), (x + .15, y - .1 - a2, z0 + b2), (x + .15, y - .1 - c2, z0 + d2), (x - .15, y - .1 - c2, z0 + d2)], "VN_BONE")
            lathe(m, x, y - .4, z0 + 2.72, [(.15, 0), (.15, .08), (.1, .1), (.1, .0)], "VN_STEEL", 10)
            if i == 1:  # a mast through the cap; stays run from it to the cloth
                m.tube([(x, y - .42, z0 + 2.6), (x, y - .5, z0 + h + .8), (x, y - .5, z0 + h + 3.1)], [.085, .08, .05], "VN_STEEL", 9)
                for z in (h + .2, h + 1.4, h + 2.6):
                    lathe(m, x, y - .5, z0 + z, [(.07, 0), (.1, .02), (.1, .08), (.07, .1)], "VN_GOLD", 9)
                lathe(m, x, y - .5, z0 + h + 3.1, [(.05, 0), (.09, .05), (.09, .13), (.04, .2), (.012, .62), (.0, .63)], "VN_GOLD", 9)
    for x in (-W, 0.0, W):  # flat ribs
        k0 = len(m.v)
        slab(m, fr, rect(x - .42, x + .42, z0, z0 + 3.7), .2, "VN_DARKM", .02)
        for u, v in ((.28, 1.9), (1.98, 3.4)):
            slab(m, fr, rect(x - .33, x + .33, z0 + u, z0 + v, .08), .05, "VN_WHITE", .014, .2)
            studs(m, fr, x - .33, x + .33, z0 + u, z0 + v, .25, .5, .06)
        slab(m, fr, rect(x - .47, x + .47, z0, z0 + .22), .3, "VN_GREY", .03)
        slab(m, fr, rect(x - .47, x + .47, z0 + 3.45, z0 + 3.68), .28, "VN_GOLD", .03)
        if abs(x) == W:
            clip(m, k0)
    plates(m, r, bk, -W, W, z0 + .02, z0 + 3.68, [("VN_BONE", 4), ("VN_GREY", 2), ("VN_TREAD", 1)], 1.7, deep=(.02, .06), rivets=.4)
    pipe_run(m, r, bk, -W, W, z0 + 2.9, .12, .05)
    pipe_run(m, r, bk, -W, W, z0 + 2.72, .08, .022, "RUST")
    for a, b, o, mat in ((3.7, 3.8, .14, "VN_GREY"), (3.8, 3.86, .2, "VN_GOLD"), (3.86, 4.1, .4, "VN_BONE"), (4.1, 4.2, .46, "VN_WHITE")):
        block(m, -W, W, y - o, yb + o * .4, z0 + a, z0 + b, mat, .025)


def ragged(m, r, z0, height, mirror):
    """Where the high wall broke off: courses of castings that step down along the bay, bent bars sticking out, half an arch still standing, and a
    brace of plated steel that holds it since."""
    start_v, start_f = len(m.v), len(m.f)
    y, yb = -OUT, -OUT + THICK
    c, z = .52, 0.0

    def edge(z):
        t = z / height
        return -W + 1.0 + (BAY - 1.6) * (1 - t) ** 1.25
    arches = [(-2.15, SPRING)] + ([(-2.15, STOREY + 1.0)] if height > 8 else [])
    while z < height - .05:
        h = min(c * r.uniform(.85, 1.15), height - z)
        stop = edge(z + h / 2) + r.uniform(-.5, .5)
        x = -W
        while x < stop - .12:
            w = min(r.uniform(.6, 1.35), stop - x)
            mx, mz = x + w / 2, z + h / 2
            inside = any(abs(mx - a) < HALF + .08 and mz < s or math.hypot(mx - a, max(0, mz - s)) < HALF + .12 and mz >= s for a, s in arches[:1])
            if not inside:
                o = r.uniform(-.04, .07) + (.08 if r.random() < .08 else 0)
                block(m, x + .006, x + w - .006, y - o, yb + r.uniform(-.05, .05), z0 + z + .006, z0 + z + h - .006, pick(r, CASTS + [("VN_DARKM", 1.5)]), .03)
                if r.random() < .35:
                    fr = front(y - o)
                    for a in (.1, w - .1):
                        stud(m, fr, x + a, z0 + mz, 0, .026)
                if x + w >= stop - .13:  # bars out of the broken end
                    for _ in range(r.randrange(1, 4)):
                        a, b, l = r.uniform(y + .15, yb - .15), z0 + z + r.uniform(.08, h - .08), r.uniform(.25, 1.0)
                        m.tube([(x + w - .1, a, b), (x + w + l * .5, a + r.uniform(-.06, .06), b - .03), (x + w + l, a + r.uniform(-.2, .2), b - r.uniform(-.1, .45))], .017, "RUST", 5)
            x += w
        z += h
    arch_ring(m, r, front(y), -2.15, z0 + SPRING)
    # Brace: a leaning frame along the break, plates between its bars.
    a, b = (-W + 1.7, height - 1.3), (W - .25, .15)
    for yy in (y - .34, yb + .28):
        m.tube([(a[0], yy, z0 + a[1]), (b[0], yy, z0 + b[1])], .13, "VN_STEEL", 8)
        m.tube([(a[0] - .6, yy, z0 + .15), (b[0], yy, z0 + b[1])], .1, "VN_STEEL", 8)
        n = 6
        for i in range(1, n):
            t = i / n
            p = (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
            m.tube([(p[0], yy, z0 + p[1]), (p[0], yy, z0 + .15)], .06, "VN_STEEL", 6)
            q = (a[0] + (b[0] - a[0]) * (t + 1 / n), .15)
            m.tube([(p[0], yy, z0 + p[1]), (min(q[0], b[0]), yy, z0 + q[1])], .035, "RUST", 5)
        fr = front(yy - .07) if yy < y else inner_face(yy + .07)
        for i in range(n):
            t = (i + .5) / n
            x, zz = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
            x = x if yy < y else -x
            slab(m, fr, rect(x - .22, x + .22, z0 + zz - .26, z0 + zz + .26, .08), .05, "VN_WHITE" if i % 2 else "VN_SEAT", .014)
            studs(m, fr, x - .22, x + .22, z0 + zz - .26, z0 + zz + .26, .05, .4, .06)
    if mirror:
        m.v[start_v:] = [(-x, yy, z) for x, yy, z in m.v[start_v:]]
        m.f[start_f:] = [f[::-1] for f in m.f[start_f:]]
        m.uv[start_f:] = [u[::-1] for u in m.uv[start_f:]]


def pylon():
    """The engineers' part: a leaning steel and enamel fin that holds the old wall up, 22 m, with its conduits, lamps, junction boxes and aerials."""
    r = random.Random(63)
    m = Mesh()
    path = [(-44.6, 0), (-44.35, 1.6), (-43.6, 4.6), (-43.05, 8.0), (-42.75, 11.6), (-42.6, 15.4), (-42.35, 18.6), (-41.9, 21.2), (-41.75, 22.6)]
    size = [(.9, 1.7), (.84, 1.5), (.74, 1.2), (.66, 1.0), (.6, .9), (.56, .84), (.5, .74), (.4, .5), (.26, .3)]
    sweep(m, path, [(w * .8, h) for w, h in size], "VN_DARKM")
    for i in range(len(path) - 2):  # enamel shells over the core, a gap at every joint
        (a, za), (b, zb) = path[i], path[i + 1]
        (w0, h0), (w1, h1) = size[i], size[i + 1]
        t0, t1 = .06, .94
        p = lambda t: (a + (b - a) * t - .05, za + (zb - za) * t)
        q = lambda t: (w0 + (w1 - w0) * t, (h0 + (h1 - h0) * t) * .97)
        sweep(m, [p(t0), p(.5), p(t1)], [q(t0), q(.5), q(t1)], "VN_WHITE" if i % 3 else "VN_GREY", chamfer=.24)
        for s in (-1, 1):  # a strip of light down each flank, sunk in
            x = s * (q(.5)[0] / 2 + .006)
            c = [(x, p(.14)[0] - .035, p(.14)[1]), (x, p(.14)[0] + .035, p(.14)[1]), (x, p(.86)[0] + .035, p(.86)[1]), (x, p(.86)[0] - .035, p(.86)[1])]
            if i in (1, 3, 5):
                m.face(c if s < 0 else c[::-1], "PANELGLASS")
        sweep(m, [p(.965), p(1.035)], [(q(1)[0] + .1, q(1)[1] + .12)] * 2, "VN_STEEL")
        for s in (-1, 1):
            for e in (-.3, 0, .3):
                m.ball(s * (q(1)[0] / 2 + .05), p(1)[0] + e * q(1)[1], p(1)[1], .035, .035, .035, "VN_STEEL", 7, 5)
    prism(m, rect(-.95, .95, -45.7, -43.4, .35), 0, .28, "VN_TREAD", .05)
    prism(m, rect(-.68, .68, -45.5, -43.7, .28), .28, .46, "VN_STEEL", .03)
    for s in (-1, 1):
        for y in (-45.3, -44.9, -44.4, -43.95):
            lathe(m, s * .56, y, .46, [(.05, 0), (.05, .05), (.025, .055), (.025, .13), (.0, .135)], "VN_STEEL", 6)
        m.tube([(s * .44, y + .3, z) for (y, z) in path[1:]], .032, "PIPE" if s > 0 else "CABLE", 6)
    for z, y in ((4.8, -43.1), (10.0, -42.5), (15.2, -42.3)):  # ties into the wall
        for s in (-1, 1):
            block(m, s * .3 - .07, s * .3 + .07, y, -OUT + .2, z - .1, z + .1, "VN_STEEL", .02)
    for z, y in ((2.6, -44.6), (7.2, -43.75)):  # junction boxes with a lamp each
        fr = front(y)
        block(m, -.2, .2, y - .12, y + .3, z - .3, z + .3, "VN_SEAT", .03)
        slab(m, front(y - .12), rect(-.15, .15, z - .24, z + .24, .04), .02, "VN_STEEL", .006)
        slab(m, front(y - .14), rect(-.03, .03, z + .12, z + .18), .01, "VN_NEONBLUE", .002)
    slab(m, front(-44.9 + .1), rect(-.3, .3, 1.0, 1.5, .08), .05, "VN_CRIMSON", .015)
    for i, (x, h) in enumerate(((0, 2.6), (.16, 1.7), (-.15, 1.2))):
        m.tube([(x, -41.75, 22.4), (x, -41.75, 22.6 + h)], .016, "VN_STEEL", 5)
        for k in range(3 if i else 5):
            m.tube([(x - .22 + .02 * k, -41.75, 22.9 + h * .2 * k), (x + .22 - .02 * k, -41.75, 22.9 + h * .2 * k)], .008, "IRON", 4)
    m.ball(0, -41.75, 25.25, .05, .05, .07, "VN_NEON", 8, 6)
    oblong_hull(m, -.7, .7, -45.5, -43.6, 0, 3.0)
    oblong_hull(m, -.4, .4, -44.6, -42.4, 3.0, 10.0)
    return m


def hoarding():
    """A thin bright board on the attic over the main gate: tonight's two names as heads and bars, on a frame of its own. 6.4 x 2.6 m, foot at z 16.2."""
    m = Mesh()
    y = -OUT - .95
    a, z0, z1 = 3.2, 16.0, 18.7
    for x in (-2.6, 0, 2.6):
        for z in (z0 + .4, z1 - .4):
            block(m, x - .05, x + .05, y, -OUT, z - .05, z + .05, "VN_STEEL", .012)
    slab(m, front(y + .14), rect(-a - .14, a + .14, z0 - .14, z1 + .14, .2), .16, "VN_DARKM", .03, edge="VN_STEEL")
    slab(m, front(y - .02), rect(-a, a, z0, z1, .12), .012, "VN_SCREENBLUE", .003)
    fr = front(y - .036)
    for s, mat in ((-1, "VN_NEONBLUE"), (1, "VN_BOARD")):
        c = s * 2.05
        for i in range(18):
            g, h = TAU * i / 18, TAU * (i + 1) / 18
            m.face([at(fr, c, z0 + 1.75), at(fr, c + .33 * math.cos(g), z0 + 1.75 + .42 * math.sin(g)), at(fr, c + .33 * math.cos(h), z0 + 1.75 + .42 * math.sin(h))], mat)
        m.face([at(fr, *q) for q in ((c - .85, z0 + .42), (c + .85, z0 + .42), (c + .72, z0 + .95), (c + .24, z0 + 1.28), (c - .24, z0 + 1.28), (c - .72, z0 + .95))], mat)
        m.face([at(fr, *q) for q in rect(c - .85, c + .85, z0 + .16, z0 + .28)], mat)
    tube_text(m, fr, "9-2", -.62, z0 + 1.1, .62, "VN_BOARD", .035, .01, n=5)
    for i in range(1, 20):  # the board's modules
        x = -a + 2 * a * i / 20
        m.face([at(fr, *q, .002) for q in rect(x - .005, x + .005, z0 + .05, z1 - .05)], "DARK")
    return m
