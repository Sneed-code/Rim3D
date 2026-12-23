"""What the ground and walls of the green city need besides the plant library's own models: moss that creeps out of wet corners, and
the ground and broken front wall of a plot whose house is gone. Where they go: CityDistrictGreen.cpp."""
import math
import random

import detail


def moss(kind, m):
    """Cushions of moss along the foot of a wall (y = 0), thickest in the corner and gone half a metre out. 1.2 m long."""
    r = random.Random(700 + kind)
    m.hulls = []
    lobes = [(r.uniform(-.55, .55), r.uniform(.07, .26), r.uniform(.12, .4)) for _ in range(9)]
    n, k = {0: (40, 14), 1: (20, 8), 2: (10, 4), 3: (6, 2)}[detail.LOD]

    def out(x):  # how far the moss has come from the wall
        far = max(d * math.exp(-((x - at) / w) ** 2) for at, w, d in lobes)
        return max(.004, (far + .012 * math.sin(x * 47 + kind) + .008 * math.sin(x * 101)) * min(1, (.6 - abs(x)) * 5))

    def fn(u, v):
        x = .6 - 1.2 * u
        d = out(x)
        t = (1 - v ** 2.2)
        lump = .6 + .4 * math.sin(x * 38 + 5 * math.sin(v * 9 + kind)) * math.sin(d * v * 60 + kind)
        return x, -d * v, .002 + min(.055, .2 * d) * t * lump
    m.grid(fn, n, k, "MOSS")
    return m


def lot_soil(m):
    """The ground of an empty plot, 1 x 1 m to be stretched: humps of rubble and earth, level at its rim so nothing gapes."""
    r = random.Random(77)
    m.hulls = []
    humps = [(r.uniform(.12, .88), r.uniform(.15, .88), r.uniform(.05, .16), r.uniform(.1, .42)) for _ in range(16)]
    n = {0: 64, 1: 32, 2: 14, 3: 6}[detail.LOD]

    def fn(u, v):
        h = sum(a * math.exp(-((u - x) ** 2 + (v - y) ** 2) / (w * w)) for x, y, w, a in humps)
        h += .02 * math.sin(u * 61 + 3 * math.sin(v * 23)) * math.sin(v * 53)
        rim = min(1, 9 * min(u, 1 - u, v, 1 - v))
        return u - .5, v - .5, .02 + min(.6, h) * rim
    m.grid(fn, n, n, "EARTH")
    return m


def rubble(m):
    """A spill of broken wall: lumps of render and loose bricks, 2.4 m across, all of it lying on something."""
    r = random.Random(78)
    m.hulls = []
    top = lambda x, y: max(0.0, .42 * (1 - math.hypot(x / 1.15, y / .85) ** 1.4))
    m.grid(lambda u, v: (1.2 * v * math.cos(6.2832 * u), .9 * v * math.sin(6.2832 * u), top(1.2 * v * math.cos(6.2832 * u), .9 * v * math.sin(6.2832 * u)) * .9), 18, 5, "EARTH", wrap=True)
    for i in range({0: 170, 1: 90, 2: 30, 3: 8}[detail.LOD]):
        a, q = r.uniform(0, 6.283), r.random() ** .6
        x, y = 1.12 * q * math.cos(a), .82 * q * math.sin(a)
        brick = r.random() < .55
        w, d, h = (r.choice((.21, .21, .12)), .1, .065) if brick else (r.uniform(.08, .34), r.uniform(.07, .24), r.uniform(.04, .1))
        turn, lean = r.uniform(0, 3.1416), r.uniform(-.6, .6)
        c, s, cl, sl = math.cos(turn), math.sin(turn), math.cos(lean), math.sin(lean)
        z = top(x, y)
        t = r.uniform(.55, 1.0)
        part = type(m)()
        mat, col = ("BRICK", (1.5 * t, 1.25 * t, 1.1 * t)) if brick else ("CONC", (.62 * t, .58 * t, .52 * t))
        # Lumps, not boxes: every corner knocked about, a lump of render lost one altogether.
        part.box(-w / 2, w / 2, -d / 2, d / 2, -h / 2, h / 2, mat, col)
        k = .02 if brick else .3
        off = {}
        for v in range(len(part.v)):
            p = part.v[v]
            o = off.setdefault(p, tuple(1 - k * r.random() for _ in range(3)))
            part.v[v] = tuple(p[e] * o[e] for e in range(3))
        m.add(part, lambda px, py, pz: (x + (px * cl + pz * sl) * c - py * s, y + (px * cl + pz * sl) * s + py * c, z + h * .15 - px * sl + pz * cl))
    return m


def broken_wall(m):
    """What still stands of a house front, 6 m wide: brick courses stepped down to a gap one can look through, render left in patches."""
    r = random.Random(79)
    wide, brick, course, thick = 6.0, .22, .075, .24

    def height(x):
        gap = abs(x - .9)
        low = .3 if gap < .8 else min(2.7, .3 + (gap - .8) * 1.35)
        return low + .22 * math.sin(x * 2.9 + 1) + .1 * math.sin(x * 7.3)
    step = {0: .8, 1: 1.4, 2: 3, 3: 6}[detail.LOD]
    m.hulls = []
    for i in range(int(wide / .75)):
        x0 = -3 + .75 * i
        h = max(.25, min(height(x0), height(x0 + .75)))
        m.hulls.append([round(c, 2) for z in (0, h) for x, y in ((x0, -thick / 2), (x0 + .75, -thick / 2), (x0 + .75, thick / 2), (x0, thick / 2)) for c in (x, y, z)])
    pale, bare = (1.6, 1.35, 1.2), []
    for _ in range(9):  # holes in the render, where the bricks show
        bare.append((r.uniform(-2.9, 2.9), r.uniform(.2, 1.9), r.uniform(.25, .7), r.uniform(.15, .45)))
    n = int(wide / brick / step)
    for i in range(n):  # the core, a little back and a little lower than the bricks in front of it
        x0, x1 = -wide / 2 + i * wide / n, -wide / 2 + (i + 1) * wide / n
        in_ = .008 if detail.LOD < 2 else 0
        m.box(x0, x1, -thick / 2 + in_, thick / 2 - in_, 0, min(height(x0), height(x1)) - .06, "BRICK", tuple(c * .55 for c in pale), skip="-z")
    if detail.LOD < 2:  # bricks laid in bond, torn off where the wall broke
        for k in range(int(3.2 / course)):
            z0 = k * course
            x = -wide / 2 - (brick / 2 if k % 2 else 0)
            while x < wide / 2 - .02:
                x0, x1 = max(x, -wide / 2), min(x + brick, wide / 2)
                mid = (x0 + x1) / 2
                top = height(mid) + r.uniform(-.09, .07)
                shown = z0 > height(mid) - .85 or any(((mid - q) / (w + .15)) ** 2 + ((z0 - z) / (h + .1)) ** 2 < 1 for q, z, w, h in bare)
                if z0 + course < top and x1 - x0 > .05 and (shown or k < 3):
                    if r.random() < .3 and z0 + 3 * course > top:
                        x1 = x0 + (x1 - x0) * r.uniform(.45, .8)  # snapped
                    o, t = r.uniform(.0, .012), r.uniform(.65, 1.15)
                    before = len(m.c)
                    if detail.LOD == 0:
                        detail.bevel_box(m, x0 + .005, x1 - .005, -thick / 2 - o, thick / 2 + o, z0 + .005, z0 + course - .005, "BRICK", .007)
                    else:
                        m.box(x0 + .005, x1 - .005, -thick / 2 - o, thick / 2 + o, z0, z0 + course, "BRICK")
                    m.c[before:] = [tuple(c * t for c in pale)] * (len(m.c) - before)
                x += brick
    # Render holds on below the break, on both faces, round its holes. Its broken rim runs smoothly, not in steps.
    n = {0: 150, 1: 60, 2: 24, 3: 8}[detail.LOD]
    ragged = lambda q: .03 * math.sin(q * 31) + .02 * math.sin(q * 73 + 1) + .012 * math.sin(q * 160)
    edge = lambda q: max(.12, height(q) - .42 - .2 * math.sin(q * 4.1) - .12 * math.sin(q * 9.7 + 2) + ragged(q))

    def bands(q):
        """The stretches of render at one place along the wall, from the ground up; as many everywhere, some of no height."""
        out, z, top = [], 0.0, edge(q)
        for x, mid, w, h in sorted(bare, key=lambda b: b[1]):
            half = h * math.sqrt(max(0.0, 1 - ((q - x) / w) ** 2))
            half += ragged(q + mid) if half > .05 else 0
            lo, hi = min(top, max(z, mid - half)), min(top, max(z, mid + half))
            out.append((z, lo))
            z = hi if half > 0 else lo
        return out + [(z, top)]
    skin = thick / 2 + .024
    for i in range(n):
        x0, x1 = -wide / 2 + wide * i / n, -wide / 2 + wide * (i + 1) / n
        for (a0, a1), (b0, b1) in zip(bands(x0), bands(x1)):
            if a1 - a0 < .005 and b1 - b0 < .005:
                continue
            for y, g in ((-skin, 1), (skin, -1)):
                f = [(x0, y, a0), (x1, y, b0), (x1, y, b1), (x0, y, a1)]
                m.face(f[::g], "CONC")
                if detail.LOD < 2:
                    back = y - .03 * (1 if y > 0 else -1)
                    m.face([(x0, y, a1), (x1, y, b1), (x1, back, b1), (x0, back, a1)][::g], "CONC", (1.25, 1.2, 1.1))
                    m.face([(x0, back, a0), (x1, back, b0), (x1, y, b0), (x0, y, a0)][::g], "CONC", (.6, .58, .55))
    return m


def pieces(Mesh):
    return {"DX_Moss0": lambda: moss(0, Mesh()), "DX_Moss1": lambda: moss(1, Mesh()), "DX_Moss2": lambda: moss(2, Mesh()), "DX_LotSoil": lambda: lot_soil(Mesh()),
            "DX_LotRubble": lambda: rubble(Mesh()), "DX_LotWall": lambda: broken_wall(Mesh())}
