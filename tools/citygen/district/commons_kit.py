"""Pieces for the commons under the ringway: checkpoint, light panels, lanterns, cook's fire, fruit baskets, mist."""
import math
import random

from kit import Mesh
from landmarks import lathe

TAU = 2 * math.pi


def bevel_box(m, x0, x1, y0, y1, z0, z1, mat, b=.02):
    """A box with its vertical and top edges broken, so light catches them."""
    p = lambda o, z: [(x0 + o, y0, z), (x1 - o, y0, z), (x1, y0 + o, z), (x1, y1 - o, z), (x1 - o, y1, z), (x0 + o, y1, z), (x0, y1 - o, z), (x0, y0 + o, z)]
    lo, hi = p(b, z0), p(b, z1 - b)
    q = [(x + (b if x < (x0 + x1) / 2 else -b), y + (b if y < (y0 + y1) / 2 else -b), z1) for x, y, _ in hi]
    for a, c in ((lo, hi), (hi, q)):
        for k in range(8):
            m.face([a[k], a[(k + 1) % 8], c[(k + 1) % 8], c[k]], mat)
    m.face(q, mat)


def lantern_post(slim=.72):
    """Chest-high concrete post with a small lit panel set into each face near its head (concept A2, right foreground)."""
    m = Mesh()
    bevel_box(m, -.29, .29, -.29, .29, 0, .1, "CONCFINE", .02)
    bevel_box(m, -.25, .25, -.25, .25, .1, 1.04, "CONCFINE", .03)
    bevel_box(m, -.29, .29, -.29, .29, 1.04, 1.14, "CONCFINE", .03)
    for turn in range(4):
        c, sn = (1, 0, -1, 0)[turn], (0, 1, 0, -1)[turn]

        def put(x0, x1, y0, y1, z0, z1, mat):
            p, q = (x0 * c - y0 * sn, x0 * sn + y0 * c), (x1 * c - y1 * sn, x1 * sn + y1 * c)
            m.box(min(p[0], q[0]), max(p[0], q[0]), min(p[1], q[1]), max(p[1], q[1]), z0, z1, mat)
        put(-.13, .13, -.258, -.24, .6, .94, "LANTERNGLASS")
        for x in (-.15, .13):
            put(x, x + .02, -.275, -.24, .58, .96, "BRONZE")
        for z in (.58, .94):
            put(-.15, .15, -.275, -.24, z, z + .02, "BRONZE")
    m.v = [(x * slim, y * slim, z) for x, y, z in m.v]
    return m


def cage_lantern():
    """Paper-lit cage hung from a stall's pole: bamboo hoops and staves round a glowing drum (concept A2, over the cook)."""
    m = Mesh()
    m.tube([(0, 0, 0), (0, 0, -.16)], .007, "ROPE", 5)
    lathe(m, 0, 0, -.2, [(.13, 0), (.14, .02), (.05, .05), (.02, .05)], "IRON", 14)
    lathe(m, 0, 0, -.56, [(.02, 0), (.12, .01), (.15, .07), (.155, .18), (.14, .3), (.11, .36)], "LANTERNGLASS", 16)
    for k in range(12):
        g = TAU * k / 12
        c, sn = math.cos(g), math.sin(g)
        m.tube([(.12 * c, .12 * sn, -.19), (.172 * c, .172 * sn, -.32), (.168 * c, .168 * sn, -.47), (.12 * c, .12 * sn, -.575)], .0065, "WOODPOLE", 5)
    for z, q in ((-.27, .163), (-.39, .176), (-.5, .162), (-.575, .122)):
        m.tube([(q * math.cos(TAU * k / 20), q * math.sin(TAU * k / 20), z) for k in range(21)], .0065, "WOODPOLE", 5)
    return m


def hanging_meat():
    """A pole of cured strips, sausages and roast ducks under a stall's roof."""
    r = random.Random(12)
    m = Mesh()
    m.tube([(-.75, 0, 0), (.75, 0, 0)], .014, "WOODPOLE", 7)
    for i in range(13):
        x = -.68 + 1.36 * i / 12
        kind = i % 4
        z = -r.uniform(.05, .1)
        m.tube([(x, 0, 0), (x, .005, z)], .003, "IRON", 4)
        red = r.choice(((.26, .05, .025), (.32, .08, .03), (.2, .045, .025)))
        if kind == 0:  # duck: body, neck, legs
            m.ball(x, 0, z - .2, .055, .06, .11, "GOODS", 12, 9, (.11, .035, .012))
            m.ball(x, -.01, z - .06, .02, .02, .07, "GOODS", 8, 6, (.1, .03, .01))
            for sx in (-1, 1):
                m.ball(x + sx * .03, 0, z - .32, .015, .017, .055, "GOODS", 7, 5, (.09, .028, .01))
        elif kind == 1:  # string of sausages
            for k in range(4):
                m.ball(x + r.uniform(-.008, .008), 0, z - .05 - .1 * k, .018, .018, .052, "GOODS", 8, 6, red)
        else:  # flat strips, ribbed with fat
            h = r.uniform(.25, .42)
            for k in range(9):
                c = red if k % 3 else (.45, .22, .12)
                m.ball(x + .008 * math.sin(k * 1.3 + i), 0, z - h * (k + .5) / 9, .026 + .008 * math.sin(k * 2.1 + i), .011, h / 14, "GOODS", 8, 5, c)
    return m


def rail_run():
    """2.27 m of heavy tube rail between two lantern posts."""
    m = Mesh()
    L = 1.02
    for z, r in ((1.0, .036), (.62, .024), (.3, .024)):
        m.tube([(-L, 0, z), (0, 0, z - .004), (L, 0, z)], r, "BRONZE", 12)
    for x in (-L + .1, 0, L - .1):
        m.tube([(x, 0, 0), (x, 0, 1.0)], .03, "BRONZE", 10)
        lathe(m, x, 0, 0, [(.075, 0), (.075, .015), (.04, .03), (.036, .08)], "BRONZE", 10)
        for z in (.3, .62):
            m.ball(x, 0, z, .042, .042, .036, "BRONZE", 10, 6)
        m.ball(x, 0, 1.0, .05, .05, .045, "BRONZE", 10, 6)
    return m


def planter_box():
    m = Mesh()
    for x0, x1, y0, y1 in ((-1.2, 1.2, -.4, -.3), (-1.2, 1.2, .3, .4), (-1.2, -1.1, -.3, .3), (1.1, 1.2, -.3, .3)):
        bevel_box(m, x0, x1, y0, y1, 0, .7, "CONCFINE", .02)
    m.box(-1.1, 1.1, -.3, .3, .0, .6, "SOIL")
    m.box(-.45, .45, -.42, -.4, .2, .5, "BRONZE")
    return m


def planter_ring():
    m = Mesh()
    lathe(m, 0, 0, 0, [(1.02, 0), (1.05, .05), (1.05, .4), (1.0, .46), (.86, .46), (.84, .4), (.84, .3)], "CONCFINE", 28)
    m.tube([(0, 0, .25), (0, 0, .38)], .85, "SOIL", 20)
    return m


def trunk_lamps():
    """A chain of warm bulbs wound round the foot of a palm trunk, 2.8 m."""
    m = Mesh()
    pts = []
    for i in range(150):
        g, z = i * .55, .3 + 2.5 * i / 150
        rr = .2 - .03 * i / 150
        x, y = rr * math.cos(g), rr * math.sin(g)
        pts.append((x, y, z))
        if i % 2 == 0:
            m.ball(x * 1.08, y * 1.08, z, .02, .02, .026, "GLOW", 5, 4)
    m.tube(pts, .006, "DARK", 3)
    return m


def light_panel():
    """7 m display that only ever shows slow light."""
    m = Mesh()
    bevel_box(m, -1.5, 1.5, -.4, .4, 0, .35, "CONCFINE", .03)
    bevel_box(m, -1.3, 1.3, -.2, .2, .35, 7.2, "BRONZE", .03)
    for s in (-1, 1):
        y = s * .215
        q = [(-1.18, y, .6), (1.18, y, .6), (1.18, y, 7.0), (-1.18, y, 7.0)]
        uv = [(0, 0), (1, 0), (1, 1), (0, 1)]
        m.face(q if s < 0 else q[::-1], "LIGHTPANEL", uv=uv if s < 0 else uv[::-1])
    return m


def deck_lantern():
    """Caged lantern under the road: seen from below, two feet across."""
    m = Mesh()
    m.bar((0, 0, 0), (0, 0, -.62), .025, "RUST")
    m.box(-.3, .3, -.05, .05, -.03, .04, "RUST")
    lathe(m, 0, 0, -.8, [(.34, 0), (.36, .03), (.2, .16), (.07, .2)], "RUST", 16)
    lathe(m, 0, 0, -1.3, [(.02, 0), (.17, .02), (.2, .1), (.2, .42), (.17, .5)], "LAMPGLOW", 14)
    for k in range(10):
        g = TAU * k / 10
        c, s = math.cos(g), math.sin(g)
        m.tube([(.33 * c, .33 * s, -.79), (.31 * c, .31 * s, -1.2), (.2 * c, .2 * s, -1.38), (0, 0, -1.42)], .011, "RUST", 4)
    for z, r in ((-.95, .325), (-1.15, .31), (-1.33, .24)):
        m.tube([(r * math.cos(TAU * k / 18), r * math.sin(TAU * k / 18), z) for k in range(19)], .011, "RUST", 4)
    return m


def string_bulb():
    m = Mesh()
    m.tube([(0, 0, 0), (0, 0, -.06)], .014, "DARK", 6)
    m.ball(0, 0, -.095, .032, .032, .042, "GLOW", 8, 6)
    return m


def wok_range():
    """Brick range with an open fire, a wide wok full of food, skewers over coals and a tray of greens. Front at -y."""
    r = random.Random(3)
    m = Mesh()
    m.box(-1.08, 1.08, -.33, .4, 0, .78, "DARKWOOD")
    for i in range(11):  # front of old painted boards, each a little off
        x = -1.1 + .2 * i
        d = r.uniform(0, .012)
        bevel_box(m, x + .004, x + .196, -.36 - d, -.33, r.uniform(.03, .07), .78, "PLANKS", .006)
    for z in (.14, .62):
        bevel_box(m, -1.12, 1.12, -.395, -.36, z, z + .07, "WOOD", .008)
    for i in range(4):  # worktop: four thick boards
        bevel_box(m, -1.17, 1.17, -.44 + .225 * i, -.222 + .225 * i, .775 + r.uniform(0, .004), .835, "WOOD", .008)
    lathe(m, -.35, .02, .835, [(.3, 0), (.32, .02), (.33, .12), (.3, .13), (.28, .03)], "IRON", 24)  # fire ring the wok stands in
    for i in range(70):  # small tongues of flame round the wok, curling as they rise
        g = r.uniform(0, TAU)
        d = r.uniform(.2, .34)
        x, y = -.35 + d * math.cos(g), .02 + d * math.sin(g)
        h = r.uniform(.04, .125)
        w = r.uniform(.014, .032)
        t = g + r.uniform(.6, 2.4)
        c, s = math.cos(t), math.sin(t)
        curl = r.uniform(-.025, .025)
        prev = None
        for k in range(6):
            v = k / 5
            q = w * (1 - v) ** .7 * (1 + .9 * math.sin(math.pi * min(1, v * 1.7)))
            o = curl * v * v
            row = ((x + (o - q) * c, y + (o - q) * s, .94 + h * v), (x + (o + q) * c, y + (o + q) * s, .94 + h * v))
            if prev:
                m.face([prev[0], prev[1], row[1], row[0]], "FLAME", uv=[(0, v - .2), (1, v - .2), (1, v), (0, v)])
            prev = row
    wok = [(.02, .95), (.16, .97), (.28, 1.03), (.35, 1.1), (.36, 1.11), (.345, 1.105), (.27, 1.04), (.15, .99), (.02, .975)]
    lathe(m, -.35, .02, 0, wok, "IRON", 28)
    for i in range(150):
        g, d = r.uniform(0, TAU), .27 * math.sqrt(r.random())
        c = r.choice(((.45, .16, .03), (.5, .28, .06), (.12, .2, .03), (.55, .1, .03), (.6, .42, .18)))
        m.ball(-.35 + d * math.cos(g), .02 + d * math.sin(g), 1.045 + .03 * r.random() - .01 * (d / .27), r.uniform(.014, .03), r.uniform(.012, .022), .012, "GOODS", 6, 4, c)
    m.tube([(-.7, -.2, 1.12), (-.45, -.02, 1.02)], .012, "WOOD", 6)
    # coals and skewers
    m.box(.15, 1.05, -.36, .08, .84, .9, "IRON")
    m.box(.19, 1.01, -.32, .04, .9, .905, "COALS")
    for i in range(16):
        x = .2 + .8 * i / 15
        m.bar((x, -.42, .955), (x + .01, .1, .955), .003, "WOOD")
        for k in range(5):
            c = r.choice(((.32, .1, .03), (.4, .14, .04), (.25, .07, .02)))
            m.ball(x, -.26 + .06 * k, .957, .021, .026, .017, "GOODS", 7, 5, c)
    for i in range(26):  # leaves of the wrapped parcels
        x, y = r.uniform(.2, 1.05), r.uniform(.16, .4)
        m.ball(x, y, .87 + r.uniform(0, .05), .07, .035, .025, "GOODS", 7, 5, (.06, r.uniform(.14, .22), .03))
    for i in range(3):
        lathe(m, -1.0 + .02 * i, .3 - .2 * i, .84, [(.05, 0), (.07, .03), (.075, .09), (.07, .09), (.05, .03)], "CERAMIC", 12)
    return m


def basket(kind):
    """Woven basket, .5 m, heaped with fruit."""
    r = random.Random({"bananas": 1, "pineapple": 2, "mango": 3}[kind])
    m = Mesh()
    R, H = .27, .34
    for k in range(11):  # weave: rings that go in and out of the ribs
        z = .02 + H * k / 10
        rr = R * (.78 + .22 * k / 10)
        m.tube([((rr + .008 * (-1) ** (q + k)) * math.cos(TAU * q / 28), (rr + .008 * (-1) ** (q + k)) * math.sin(TAU * q / 28), z) for q in range(29)], .015, "WICKER", 5)
    for q in range(28):
        g = TAU * q / 28
        m.tube([(R * .78 * math.cos(g), R * .78 * math.sin(g), 0), (R * math.cos(g), R * math.sin(g), H)], .008, "WICKER", 4)
    m.tube([(R * 1.02 * math.cos(TAU * q / 28), R * 1.02 * math.sin(TAU * q / 28), H + .015) for q in range(29)], .022, "WICKER", 6)
    m.tube([(0, 0, .02), (0, 0, H - .06)], R * .86, "DARK", 16)
    if kind == "bananas":
        for b in range(6):
            g, d = TAU * b / 6 + r.uniform(-.2, .2), .12
            cx, cy, cz = d * math.cos(g), d * math.sin(g), H + .06 + .04 * (b % 2)
            turn = r.uniform(0, TAU)
            for f in range(6):
                a = turn + (f - 2.5) * .2
                pts = [(cx + (.17 * t) * math.cos(a), cy + (.17 * t) * math.sin(a), cz + .07 * math.sin(math.pi * t * .9) - .02 * t) for t in [i / 6 for i in range(7)]]
                m.tube(pts, [.008, .015, .019, .02, .018, .013, .006], "GOODS", 7, (.75, r.uniform(.44, .56), .04))
    elif kind == "pineapple":
        for b in range(4):
            g = TAU * b / 4 + .3
            cx, cy = (.13 * math.cos(g), .13 * math.sin(g)) if b else (0, 0)
            tx, ty = r.uniform(-.3, .3), r.uniform(-.3, .3)
            for row in range(9):
                for q in range(9):
                    v = row / 8
                    rr = .075 * math.sin(math.pi * (.14 + .75 * v)) ** .6
                    a = TAU * (q + row * .5) / 9
                    h = v * .2
                    m.ball(cx + rr * math.cos(a) + tx * h, cy + rr * math.sin(a) + ty * h, H + .03 + h, .017, .017, .015, "GOODS", 5, 4, (r.uniform(.42, .58), .24, .04))
            for q in range(22):
                a, up = q * 2.4, .4 + q * .045
                l = .13
                bx, by, bz = cx + tx * .21, cy + ty * .21, H + .24
                e = (bx + l * math.cos(a) * math.cos(up), by + l * math.sin(a) * math.cos(up), bz + l * math.sin(up))
                w = (-.012 * math.sin(a), .012 * math.cos(a))
                m.face([(bx - w[0], by - w[1], bz), (bx + w[0], by + w[1], bz), e], "LEAF", (.9, 1.2, .8))
    else:
        for b in range(26):
            g, d = b * 2.4, .23 * math.sqrt((b % 18) / 18)
            z = H + (.02 if b < 18 else .09) + .02 * (1 - d / .23)
            c = r.choice(((.6, .32, .04), (.5, .14, .03), (.3, .36, .06), (.62, .4, .06)))
            m.ball(d * math.cos(g), d * math.sin(g), z, .058, .044, .04, "GOODS", 10, 7, c)
    return m


def ring_pier():
    """Pier of the ringway where people walk: a blunt slab that flares into the deck, 13.8 m high, pipes strapped to its sides.
    Across the road is y."""
    m = Mesh()
    N = 40

    def ring(z, a, b, power=3.2):
        out = []
        for k in range(N):
            g = TAU * k / N
            c, s = math.cos(g), math.sin(g)
            out.append((math.copysign(abs(c) ** (2 / power), c) * a, math.copysign(abs(s) ** (2 / power), s) * b, z))
        return out
    prof = [(0, 1.62, 2.35), (.5, 1.62, 2.35), (.62, 1.5, 2.2), (4, 1.45, 2.1), (8, 1.45, 2.15), (9.6, 1.48, 2.5), (10.8, 1.55, 3.3), (11.8, 1.68, 4.6), (12.6, 1.85, 6.2), (13.3, 2.0, 7.7), (13.8, 2.05, 8.5)]
    fine = []
    for (z0, a0, b0), (z1, a1, b1) in zip(prof, prof[1:]):
        steps = max(1, int((z1 - z0) / .6))
        fine += [(z0 + (z1 - z0) * i / steps, a0 + (a1 - a0) * i / steps, b0 + (b1 - b0) * i / steps) for i in range(steps)]
    fine.append(prof[-1])
    rings = [ring(*q) for q in fine]
    for lo, hi in zip(rings, rings[1:]):
        for k in range(N):
            m.face([lo[k], lo[(k + 1) % N], hi[(k + 1) % N], hi[k]], "PIERCONC", smooth=True)
    r = random.Random(8)
    for side in (-1, 1):  # service pipes up one flank, with straps, boxes and a valve
        for i, (off, rad) in enumerate(((-.62, .13), (-.28, .08), (-.02, .11), (.26, .06), (.5, .09))):
            x = side * (1.5 + rad + .06)
            top = 13.2
            m.tube([(x, off, 0), (x, off, 9.6), (x + side * .1, off, 11.0), (x + side * .4, off * 1.3, top)], rad, "PIPE" if i % 2 else "IRON", 10)
            for z in (1.2, 3.1, 5.0, 6.9, 8.8):
                m.tube([(x, off, z), (x, off, z + .12)], rad * 1.25, "BRONZE", 10)
        for z in (1.25, 3.15, 5.05, 6.95, 8.85):
            m.box(min(side * 1.42, side * 1.62), max(side * 1.42, side * 1.62), -.85, .72, z - .06, z + .1, "IRON")
        bevel_box(m, side * 1.75 - .16, side * 1.75 + .16, .75, 1.3, 1.4, 2.3, "IRON", .02)
        for _ in range(4):
            y0 = r.uniform(-1.6, 1.6)
            m.tube([(side * 1.5, y0, 13), (side * 1.55, y0 + r.uniform(-.2, .2), 9), (side * 1.52, y0 + r.uniform(-.5, .5), r.uniform(2, 7))], .018, "DARK", 4)
    return m


def deck_ribs():
    """Cross beams under 8 m of deck, deep in the middle and shallow at the edge, with a drip-stained fascia. Origin: road surface."""
    m = Mesh()
    B = 8.95
    ys = [-B + 2 * B * i / 24 for i in range(25)]
    depth = lambda y: -1.25 - 1.55 * max(0, 1 - (abs(y) / B) ** 2.2)
    for x in (-3, -1, 1, 3):
        for y0, y1 in zip(ys, ys[1:]):
            q = lambda y, dx, z: (x + dx, y, z)
            z0, z1 = depth(y0), depth(y1)
            m.face([q(y0, -.24, -.9), q(y1, -.24, -.9), q(y1, -.2, z1), q(y0, -.2, z0)][::-1], "PIERCONC")
            m.face([q(y0, .24, -.9), q(y1, .24, -.9), q(y1, .2, z1), q(y0, .2, z0)], "PIERCONC")
            m.face([q(y0, -.2, z0), q(y1, -.2, z1), q(y1, .2, z1), q(y0, .2, z0)], "PIERCONC")
    for s in (-1, 1):
        for (d0, z0), (d1, z1) in zip(((0, -1.32), (.28, -1.32), (.42, -1.1), (.42, .55), (.3, .75), (.05, .75)), ((.28, -1.32), (.42, -1.1), (.42, .55), (.3, .75), (.05, .75), (.05, .2))):
            q = [(-4.15, s * (B + d0), z0), (4.15, s * (B + d0), z0), (4.15, s * (B + d1), z1), (-4.15, s * (B + d1), z1)]
            m.face(q if s > 0 else q[::-1], "PIERCONC")
        m.tube([(-4.15, s * (B - .5), -1.45), (4.15, s * (B - .5), -1.45)], .11, "PIPE", 10)
        m.tube([(-4.15, s * (B - .85), -1.4), (4.15, s * (B - .85), -1.4)], .06, "IRON", 8)
    return m


def cards(n, w, h, mat, seed, lean=0.0):
    r = random.Random(seed)
    m = Mesh()
    for i in range(n):
        a = math.pi * i / n + r.uniform(-.2, .2)
        c, s = math.cos(a), math.sin(a)
        m.face([(-w * c, -w * s, 0), (w * c, w * s, 0), (w * c * 1.5 + lean, w * s * 1.5, h), (-w * c * 1.5 + lean, -w * s * 1.5, h)], mat)
    return m


def mist_bank():
    """A bank of mist 260 m wide and 60 m high that faces the commons, bent a little so it never shows an edge."""
    m = Mesh()
    m.grid(lambda u, v: (260 * (u - .5), 30 * math.sin(math.pi * u), 60 * v), 12, 1, "MISTBANK")
    return m


def light_trail():
    """8 m of head and tail lights drawn out by speed, on the outer lanes of the raised road."""
    m = Mesh()
    r = random.Random(12)
    for i in range(22):
        side = -1 if i % 2 else 1
        y, z, h = side * r.uniform(7.2, 8.4), r.uniform(1.0, 2.7), r.uniform(.02, .055)
        for d in (-1, 1):
            q = [(-4.0, y + .03 * d, z), (4.0, y + .03 * d, z), (4.0, y + .03 * d, z + h), (-4.0, y + .03 * d, z + h)]
            m.face(q if d < 0 else q[::-1], "TRAILWHITE" if i % 5 < 3 else "TRAILRED" if i % 5 == 3 else "TRAILBLUE")
    return m


PIECES = {
    "DX_LightTrail": light_trail,
    "DX_RingPier": ring_pier, "DX_DeckRibs": deck_ribs,
    "DX_LanternPost": lantern_post, "DX_RailRun": rail_run, "DX_PlanterBox": planter_box, "DX_PlanterRing": planter_ring, "DX_TrunkLamps": trunk_lamps,
    "DX_LightPanel": light_panel, "DX_DeckLantern": deck_lantern, "DX_StringBulb": string_bulb, "DX_WokRange": wok_range, "DX_CageLantern": cage_lantern, "DX_HangingMeat": hanging_meat,
    "DX_BasketBananas": lambda: basket("bananas"), "DX_BasketPineapple": lambda: basket("pineapple"), "DX_BasketMango": lambda: basket("mango"),
    "DX_VentSteam": lambda: cards(3, .55, 3.4, "STEAM", 5, .5), "DX_MistBank": mist_bank,
}
