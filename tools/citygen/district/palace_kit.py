"""The Palatine (PA_*), where the Concord governs, and Highgarden (HG_*), where its rich live.

The Palatine is washed stone in long level lines: tall slots of glass between flat fins, gold only where hands and eyes rest, deep red
cloth, dark tarnish in the corners. Highgarden is white villas under deep tiled eaves, verandas, garden walls and water.
Bays as in core_kit.py: 6 m wide, wall plane at y = 0, street towards -Y; the villas' storeys are 4 m high.
"""
import math
import random

import detail
from core_kit import STOREY, TAU, bush, fin, glazing, leaf_quad, panel, rail, run, share, tint, trail
from kit import Mesh


def box_hull(x0, x1, y0, y1, z1, z0=0):
    return [round(c, 2) for z in (z0, z1) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)) for c in (x, y, z)]


def star(m, x, y, z, s, mat="VN_GOLD", rings=True):
    """The order's emblem in the round, on a wall: a star of eight rays with an orbit about it."""
    n = 16
    for k in range(n):
        a, b = TAU * k / n, TAU * (k + 1) / n
        ra, rb = (s * (1 if k % 4 == 0 else .55 if k % 2 == 0 else .2) for k in (k, k + 1))
        p, q = (x + ra * math.sin(a), y, z + ra * math.cos(a)), (x + rb * math.sin(b), y, z + rb * math.cos(b))
        m.face([q, p, (x, y - s * .16, z)], mat)
    if rings:
        k = (56, 28, 14, 8)[detail.LOD]
        for r, t, lean in ((.78, .035, 1), (.78, .022, .36)):
            m.tube([(x + s * r * math.cos(TAU * i / k), y - s * .05, z + s * r * lean * math.sin(TAU * i / k) + (s * .3 * math.cos(TAU * i / k) if lean < 1 else 0)) for i in range(k + 1)], s * t, mat, 6)


def cloth(m, x0, x1, z0, z1, y, mat="VN_CRIMSON", waves=3.0, r=None):
    """A hanging: folds that deepen downwards, a gold hem with its weights, a rail with finials."""
    n = (28, 14, 7, 3)[detail.LOD]
    w = x1 - x0
    p = r.uniform(0, 6) if r else 0
    at = lambda u, v: (x0 + w * u, y - .1 - (.03 + .1 * v) * (1 + math.sin(waves * TAU * u + p + .8 * v)) * .5, z1 - (z1 - z0) * v)
    m.grid(at, n, max(2, n // 3), mat)
    m.grid(lambda u, v: (lambda q: (q[0], q[1] + .012, q[2]))(at(1 - u, v)), n, max(2, n // 3), mat)
    for a, b in ((.0, .03), (.93, .97)):
        m.grid(lambda u, v: (lambda q: (q[0], q[1] - .006, q[2]))(at(u, a + (b - a) * v)), n, 1, "VN_GOLD")
    m.tube([(x0 - .12, y - .1, z1 + .03), (x1 + .12, y - .1, z1 + .03)], .035, "VN_GOLD", 8)
    for x in (x0 - .12, x1 + .12):
        m.ball(x, y - .1, z1 + .03, .07, .07, .07, "VN_GOLD", 12, 8)


def ashlar(m, x0, x1, z0, z1, y, course=.75, long=1.5, mat="FINISH"):
    """Cut stone in courses: every block a hair forward or back, open joints."""
    n = max(1, round((z1 - z0) / course))
    h = (z1 - z0) / n
    if detail.LOD >= 2:
        m.box(x0, x1, y - .06, y, z0, z1, mat)
        return
    m.box(x0, x1, y - .015, y, z0, z1, "VN_DARKM", skip="+y")
    for k in range(n):
        cuts = [x0]
        first = long * (.5 if k % 2 else 1)
        while cuts[-1] < x1 - .05:
            q = cuts[-1] + (first if len(cuts) == 1 else long)
            cuts.append(x1 if q > x1 - .4 else q)
        for i, (a, b) in enumerate(zip(cuts, cuts[1:])):
            out = .06 + .012 * ((k * 7 + i * 3) % 3)
            detail.bevel_box(m, a + .006, b - .006, y - out, y, z0 + h * k + .006, z0 + h * (k + 1) - .006, mat, .02)


# ---- the Palatine ---------------------------------------------------------------------------------------------------------------

def colonnade(kind):
    """Its ground floor, 6 m: a deep porch behind broad flat piers, bronze doors or tall windows at the back of it."""
    r = random.Random(1000 + kind)
    m = Mesh()
    back = 2.6
    m.box(-3, 3, -.7, 6.0 if kind != 9 else back + .3, -.02, .06, "VN_BONE")
    m.box(-3, 3, -.5, back, .055, .07, "VN_TREAD", skip="-z")
    for x, w in ((-3.0, .62), (0.0, .34)):
        if x == 0 and kind in (0, 3):
            continue
        detail.bevel_box(m, x - w, x + w, -.4, .5, .06, 5.1, "FINISH", .05)
        detail.bevel_box(m, x - w - .08, x + w + .08, -.48, .58, .06, .5, "VN_BONE", .04)
        detail.bevel_box(m, x - w - .05, x + w + .05, -.45, .55, 4.86, 5.06, "VN_GOLD", .02)
        if detail.LOD < 2:
            for q in (-.45, 0, .45):
                m.box(x + q * w - .02, x + q * w + .02, -.405, -.38, .7, 4.7, "VN_DARKM")
    run(m, -3, 3, [(back + .1, 6.0), (-.62, 6.0), (-.7, 5.94), (-.7, 5.6), (-.56, 5.5), (-.56, 5.24), (-.46, 5.1), (back + .1, 5.1)], "FINISH", False)
    m.box(-3, 3, -.715, -.69, 5.72, 5.78, "VN_GOLD", skip="+y")
    for i in range(2):  # a coffer and its lamp
        x = -1.5 + 3 * i
        detail.turned(m, x, 1.4, 5.1, [(.3, 0), (.3, -.04), (.24, -.1), (0, -.13)], "LAMPGLASS", 20)
        detail.ring(m, x, 1.4, 5.06, .31, .03, "VN_GOLD", 24, 6)
    if kind == 9:  # open: the room behind it is the rule's (docs/design/city-rooms.md)
        for x0, x1 in ((-3, -2.7), (-.3, .3), (2.7, 3)):
            detail.bevel_box(m, x0, x1, back - .1, back + .3, .06, 5.1, "FINISH", .02)
        m.box(-3, 3, back - .05, back + .3, 4.1, 5.4, "FINISH")
        detail.architrave(m, -2.7, -.3, .06, 4.1, back - .06, "VN_GOLD", .12)
        m.box(-2.7, -.3, back, back + .28, .058, .066, "VN_GOLD", skip="-z")
        for s in (-1, 1):  # two bronze leaves folded back into the wall's thickness
            x = -1.5 + s * 1.17
            detail.bevel_box(m, x - .025, x + .025, back - .5, back + .28, .08, 4.05, "BRONZE", .008)
            for z0, z1 in ((.3, 1.3), (1.45, 2.8), (2.95, 3.9)):
                m.box(x - s * .025 - .006, x - s * .025 + .006, back - .4, back + .18, z0, z1, "VN_GOLD", skip="+z-z")
        detail.bevel_box(m, .3, 2.7, back - .08, back + .3, .06, .5, "VN_BONE", .02)
        m.box(.3, 2.7, back + .1, back + .112, .5, 4.1, "VN_ROOFGLASS")
        for x in (.3, 1.47, 2.64):
            m.box(x, x + .06, back + .05, back + .16, .5, 4.1, "BRONZE", skip="+z-z")
        for z in (.5, 2.9, 4.04):
            m.box(.3, 2.7, back + .055, back + .155, z, z + .06, "BRONZE")
        m.hulls = [box_hull(-3.6, -2.4, -.5, .6, 5.1), box_hull(-.4, .4, -.45, .55, 5.1), box_hull(-3, -2.64, back - .5, back + .3, 5.4), box_hull(-.36, 3, back - .1, back + .3, 5.4)]
        return m
    if kind in (4, 5):  # the ends: plain stone, so that two porches may meet
        ashlar(m, -3, 3, .06, 5.1, back)
        m.box(-3, 3, back, back + .3, 0, 5.4, "FINISH")
    elif kind == 0:  # the doors
        ashlar(m, -3, -1.5, .06, 5.1, back)
        ashlar(m, 1.5, 3, .06, 5.1, back)
        m.box(-3, 3, back, back + .4, 4.6, 5.4, "FINISH")
        detail.architrave(m, -1.5, 1.5, .06, 4.6, back - .06, "VN_GOLD", .16)
        for s in (-1, 1):
            a, b = min(s * 1.48, s * .02), max(s * 1.48, s * .02)
            detail.bevel_box(m, a, b, back + .1, back + .2, .08, 4.58, "BRONZE", .015)
            for z0, z1 in ((.3, 1.3), (1.45, 3.0), (3.15, 4.35)):
                detail.sweep(m, [(a + .16, z0), (b - .16, z0), (b - .16, z1), (a + .16, z1)], [(0, 0), (.02, .04), (.07, .05), (.1, .01)], back + .1, "BRONZE")
                star(m, (a + b) / 2, back + .09, (z0 + z1) / 2, .3, "VN_GOLD", z0 > 1.4 and z0 < 2)
            m.tube([(s * .16, back + .1, 1.0), (s * .16, back - .02, 1.05), (s * .16, back - .02, 2.2), (s * .16, back + .1, 2.25)], .03, "VN_GOLD", 8)
        for s in (-1, 1):
            cloth(m, s * 2.25 - .5, s * 2.25 + .5, 1.2, 4.8, back - .08, r=r)
    elif kind == 3:  # a niche with the emblem and a stone seat
        ashlar(m, -3, 3, .06, 5.1, back)
        m.box(-3, 3, back, back + .3, 0, 5.4, "FINISH")
        star(m, 0, back - .1, 3.1, 1.1)
        detail.bevel_box(m, -1.7, 1.7, back - .7, back - .1, .42, .55, "VN_BONE", .03)
        for x in (-1.3, 1.3):
            detail.bevel_box(m, x - .16, x + .16, back - .62, back - .1, .06, .42, "VN_BONE", .02)
    else:  # tall windows, a clipped tree in stone before them
        for i, (a, b) in enumerate(((-2.7, -.3), (.3, 2.7))):
            glazing(m, a, b, .5, 4.7, back, 1 + i + 2 * kind, 2, "BRONZE", transom=.7)
        for x0, x1 in ((-3, -2.7), (-.3, .3), (2.7, 3)):
            detail.bevel_box(m, x0, x1, back - .1, back + .3, .06, 5.1, "FINISH", .02)
        m.box(-3, 3, back - .08, back + .3, .06, .5, "VN_BONE")
        m.box(-3, 3, back - .05, back + .3, 4.7, 5.4, "FINISH")
        if kind == 1:
            detail.turned(m, 1.5, 1.6, .06, [(.34, 0), (.4, .06), (.36, .14), (.5, .62), (.56, .7), (.56, .78), (.48, .78), (.46, .7)], "VN_BONE", 24)
            for k, (z, q) in enumerate(((1.15, .5), (1.9, .42), (2.55, .32))):
                bush(m, r, 1.5, 1.6, z - q * .55, q, q, q * 1.1, 260 - 60 * k, .1)
    m.hulls = [box_hull(-3.6, -2.4, -.5, .6, 5.1), box_hull(-3, 3, back - .1, back + 1.0, 5.4)] + ([box_hull(-.4, .4, -.45, .55, 5.1)] if kind not in (0, 3) else [])
    return m


def face_hall(kind):
    """12 m of the governor's house: flat fins the whole height, glass sunk deep, a band of cut stone at each floor, gold where they cross."""
    r = random.Random(1030 + kind)
    m = Mesh()
    deep = .85
    m.box(-3, 3, deep + .1, deep + .3, 0, 12, "FINISH", skip="+z-z")
    xs = (-3.0, -1.0, 1.0) if kind != 1 else (-3.0, 0.0)
    ends = [*xs, 3.0]
    for s, (lo, hi) in enumerate(((.5, 6.2), (7.3, 11.4))):  # a tall storey for halls, a lower one over it
        for i, (a, b) in enumerate(zip(ends, ends[1:])):
            glazing(m, a + .3, b - .3, lo, hi, deep, 1 + s * 3 + i, 2 if b - a > 2.5 else 1, "BRONZE", transom=.66)
            if s == 0:
                m.box(a + .3, b - .3, deep - .12, deep + .06, 3.4, 3.62, "BRONZE")
                if detail.LOD < 2:
                    for k in range(5):
                        x = a + .5 + (b - a - 1.0) * k / 4
                        m.box(x - .02, x + .02, deep - .14, deep - .1, .55, 1.5, "VN_GOLD")
                    m.box(a + .3, b - .3, deep - .15, deep - .1, 1.48, 1.54, "VN_GOLD")
    for z0, z1 in ((0, .5), (6.2, 7.3), (11.4, 12.0)):
        ashlar(m, -3, 3, z0, z1, deep + .02, .55, 2.0)
    run(m, -3, 3, [(deep, 7.2), (-.02, 7.2), (-.08, 7.15), (-.08, 7.0), (.1, 6.85), (deep, 6.8)], "VN_BONE", False)
    for x in xs:
        w = .3 if x == -3 else .2
        detail.bevel_box(m, x - w, x + w, -.35 if x == -3 else -.12, deep + .1, 0, 12, "FINISH", .05)
        if detail.LOD < 2:
            for q in (-.5, .5):
                m.box(x + q * w - .014, x + q * w + .014, (-.355 if x == -3 else -.125), 0, .3, 11.7, "VN_DARKM")
        if x == -3:
            detail.bevel_box(m, x - w - .03, x + w + .03, -.39, .2, 6.9, 7.3, "VN_GOLD", .02)
    if kind == 2:  # cloth of state, two floors long
        cloth(m, -.75, .75, 1.6, 10.8, -.02, waves=2.4, r=r)
        star(m, 0, -.28, 7.6, .52)
    return m


def face_blank():
    """Twelve metres of cut stone with the emblem cast in bronze on it: archives, strongrooms, whoever needs no window."""
    m = Mesh()
    ashlar(m, -3, 3, 0, 11.4, .1, .95, 1.9)
    m.box(-3, 3, .1, .5, 0, 12, "FINISH", skip="+z-z")
    run(m, -3, 3, [(.3, 12), (-.1, 12), (-.16, 11.95), (-.16, 11.7), (.04, 11.4), (.3, 11.4)], "VN_BONE", False)
    detail.turned(m, 0, .06, 6.6, [(2.1, 0), (2.1, .14), (2.0, .2), (1.9, .16), (1.84, .06), (0, .06)], "VN_BONE", 48, "y")
    star(m, 0, -.02, 6.6, 1.5)
    for x in (-2.4, 2.4):
        for z in (1.3, 10.4):
            detail.turned(m, x, .02, z, [(.09, 0), (.09, .06), (.05, .1), (0, .1)], "BRONZE", 12, "y")
    detail.bevel_box(m, -3.3, -2.7, -.3, .5, 0, 12, "FINISH", .05)
    return m


def edge_state(kind):
    """The rim: a heavy cornice with a shadow under it, a gold thread, a low wall with stone vases or a clipped hedge."""
    r = random.Random(1060 + kind)
    m = Mesh()
    run(m, -3, 3, [(.1, 1.05), (-.34, 1.05), (-.4, 1.0), (-.4, .86), (-.3, .8), (-.3, .3), (-.75, .2), (-.8, .14), (-.8, -.12), (-.68, -.2), (-.3, -.42), (.1, -.42)], "FINISH", False)
    m.box(-3, 3, .06, .12, 0, 1.05, "FINISH")
    m.box(-3, 3, -.815, -.795, -.02, .04, "VN_GOLD", skip="+y")
    if detail.LOD < 2:
        for k in range(12):  # brackets in the shadow
            x = -2.75 + .5 * k
            detail.bevel_box(m, x - .07, x + .07, -.6, -.28, -.4, -.16, "FINISH", .015)
    if kind == 0:
        for x in (-1.5, 1.5):
            detail.turned(m, x, -.14, 1.05, [(.2, 0), (.2, .06), (.09, .12), (.08, .2), (.26, .42), (.34, .62), (.36, .74), (.3, .74), (.28, .66)], "VN_BONE", 22)
            bush(m, r, x, -.14, 1.7, .36, .36, .55, 170, .12)
            for _ in range(6):
                trail(m, r, x + r.uniform(-.3, .3), -.4, 1.75, r.uniform(.3, .9), .1)
    else:
        detail.bevel_box(m, -2.9, 2.9, .3, 1.0, 0, .5, "VN_BONE", .03)
        m.box(-2.82, 2.82, .38, .92, .4, .47, "SOIL", skip="-z")
        hedge(m, r, -2.8, 2.8, .65, .46, .24, .9)
    return m


def hedge(m, r, x0, x1, y, z, w, h, s=.075):
    """A clipped hedge: flat sides made of small leaves over a dark core."""
    m.box(x0 + .05, x1 - .05, y - w * .82, y + w * .82, z, z + h * .9, "MOSS", (.3, .36, .2))
    per = (150, 55, 16, 5)[detail.LOD]
    grow = (1, 1.6, 2.9, 5)[detail.LOD]
    for _ in range(int(per * (x1 - x0) * (h * 2 + w * 2))):
        side = r.random() * (2 * h + 2 * w)
        x = r.uniform(x0, x1)
        if side < 2 * h:
            f = -1 if side < h else 1
            k, a = tint(r), r.uniform(-1.4, 1.4)  # it lies against the side, its tip down and a little out
            p = (x, y + f * w * r.uniform(.84, .98), z + h * r.uniform(.06, 1.0))
            q = s * grow * r.uniform(.8, 1.4)
            dx, dz, o = math.sin(a) * q, -math.cos(a) * q, f * q * r.uniform(.15, .55)
            c = (p[0] + dx, p[1] + o, max(z + .01, p[2] + dz))
            e = [(p[0] + dx * .5 + n * dz * .3, p[1] + o * .5 - f * q * .06 * abs(n), p[2] + dz * .5 - n * dx * .3) for n in (-1, 1)]
            m.face([p, e[0], c, e[1]] if f > 0 else [p, e[1], c, e[0]], "LEAF", tuple(j * .85 for j in k), smooth=True)
            continue
        else:
            p, a = (x, y + r.uniform(-w, w), z + h * r.uniform(.9, 1.03)), r.uniform(0, TAU)
        c = tint(r)
        leaf_quad(m, r, *p, a, r.uniform(-.3, .9), s * grow * r.uniform(.7, 1.3), tuple(q * .8 for q in c))


def parterre():
    """6 by 6 m of formal garden: clipped hedges in a square, a bed of red and white inside it, a stone vase in the middle."""
    r = random.Random(1080)
    m = Mesh()
    m.box(-2.9, 2.9, -2.9, 2.9, -.02, .06, "SOIL", skip="-z")
    for s in (-1, 1):
        detail.bevel_box(m, -3, 3, s * 2.95 - .07, s * 2.95 + .07, -.02, .16, "VN_BONE", .015)
        detail.bevel_box(m, s * 2.95 - .07, s * 2.95 + .07, -2.88, 2.88, -.02, .16, "VN_BONE", .015)
        hedge(m, r, -2.75, 2.75, s * 2.55, .05, .2, .5)
        k = len(m.v)
        hedge(m, r, -2.3, 2.3, s * 2.55, .05, .2, .5)
        for i in range(k, len(m.v)):
            x, y, z = m.v[i]
            m.v[i] = (-y, x, z)
    n = share(900)
    for k in range(n):  # flowers in rings
        a, q = r.uniform(0, TAU), r.uniform(.6, 2.2)
        x, y = max(-2.2, min(2.2, q * 1.25 * math.cos(a))), max(-2.2, min(2.2, q * 1.25 * math.sin(a)))
        leaf_quad(m, r, x, y, .06, r.uniform(0, TAU), r.uniform(.4, 1.4), .13 * (1, 1.7, 3, 4)[detail.LOD], tint(r))
        if k % 3 == 0 and detail.LOD < 2:
            m.ball(x, y, r.uniform(.2, .32), .035, .035, .025, "GOODS", 6, 4, (.5, .03, .04) if int(q * 2.2) % 2 else (.75, .7, .6))
    detail.turned(m, 0, 0, .05, [(.5, 0), (.5, .12), (.3, .2), (.22, .4), (.2, .62), (.42, .86), (.62, 1.1), (.7, 1.3), (.72, 1.4), (.62, 1.4), (.58, 1.3)], "VN_BONE", 32)
    detail.ring(m, 0, 0, 1.36, .72, .03, "VN_GOLD", 36, 6)
    bush(m, r, 0, 0, 1.35, .62, .62, .7, 420, .13)
    return m


def basin():
    """8 by 4 m of still water in a stone rim, a line of low jets along it."""
    m = Mesh()
    for s in (-1, 1):
        detail.bevel_box(m, -4, 4, s * 1.86 - .16, s * 1.86 + .16, 0, .46, "VN_BONE", .03)
        m.box(-4, 4, s * 1.695 - .01, s * 1.695 + .01, .3, .34, "VN_GOLD")
    m.box(-4, 4, -1.7, 1.7, 0, .05, "TILEFLOOR", skip="-z")
    m.box(-4, 4, -1.7, 1.7, .32, .33, "WATER", skip="-z")
    for x in (-3, -1, 1, 3):
        detail.turned(m, x, 0, .3, [(.07, 0), (.07, .08), (.03, .1), (.03, .14)], "VN_GOLD", 10)
        if detail.LOD < 2:
            for k in range(7):
                a = TAU * k / 7
                m.tube([(x + q * math.cos(a) * .34, q * math.sin(a) * .34, .44 + 1.0 * q - 1.05 * q * q) for q in (0, .25, .5, .75, 1)], .008, "PANE", 4)
    return m


def lamp_state():
    """The standard of the Palatine: a square stone foot, a bronze shaft, a globe held by three arcs."""
    m = Mesh()
    detail.bevel_box(m, -.42, .42, -.42, .42, 0, .22, "VN_BONE", .03)
    detail.bevel_box(m, -.3, .3, -.3, .3, .22, 1.1, "VN_BONE", .03)
    detail.sweep(m, [(-.2, .36), (.2, .36), (.2, .96), (-.2, .96)], [(0, 0), (.02, .02), (.05, .0)], -.3, "VN_GOLD")
    detail.turned(m, 0, 0, 1.1, [(.2, 0), (.2, .06), (.12, .14), (.1, .4), (.085, 2.2), (.07, 4.6), (.12, 4.7), (.16, 4.78), (.1, 4.86)], "BRONZE", 20)
    m.ball(0, 0, 6.42, .34, .34, .34, "LAMPGLASS", 24, 14)
    for k in range(3):
        a = TAU * k / 3
        m.tube([(.46 * math.sin(t) * math.cos(a), .46 * math.sin(t) * math.sin(a), 6.42 - .46 * math.cos(t)) for t in [math.pi * i / 12 for i in range(13)]], .022, "VN_GOLD", 6)
    detail.turned(m, 0, 0, 6.86, [(.05, 0), (.06, .03), (.02, .1), (0, .3)], "VN_GOLD", 10)
    return m


def flag_state():
    """A 13 m mast with a long cloth in the wind off the sea."""
    m = Mesh()
    H = 13.0
    detail.turned(m, 0, 0, 0, [(.6, 0), (.6, .2), (.46, .26), (.4, .5), (.24, .6), (.15, .9), (.11, 5), (.07, H), (.12, H + .04), (.12, H + .12), (0, H + .2)], "VN_WHITE", 24)
    detail.ring(m, 0, 0, .62, .25, .03, "VN_GOLD", 24, 6)
    n = (26, 13, 6, 3)[detail.LOD]
    at = lambda u, v, d=0: (.12 + 4.6 * u, .5 * u * math.sin(5.5 * u + 1.1 * v) + d, H - .3 - 2.3 * v - .9 * u * u + .12 * math.sin(7 * u))
    m.grid(lambda u, v: at(u, v), n, max(2, n // 2), "VN_CRIMSON")
    m.grid(lambda u, v: at(1 - u, v, .008), n, max(2, n // 2), "VN_CRIMSON")
    for a, b in ((0, .04), (.96, 1)):
        for d in (-.006, .014):
            m.grid(lambda u, v: at(u if d < 0 else 1 - u, a + (b - a) * v, d), n, 1, "VN_GOLD")
    for d, s in ((-.012, 1), (.02, -1)):  # the star on both sides
        for k in range(16):
            q0, q1 = ((.16 if j % 4 == 0 else .08 if j % 2 == 0 else .035) for j in (k, k + 1))
            a, b = TAU * k / 16, TAU * (k + 1) / 16
            p = [at(.45, .5, d), at(.45 + q0 * math.cos(a), .5 + q0 * 1.9 * math.sin(a), d), at(.45 + q1 * math.cos(b), .5 + q1 * 1.9 * math.sin(b), d)]
            m.face(p[::-s], "VN_GOLD")
    m.tube([(.09, -.1, 1.2), (.09, -.1, H - .2)], .008, "ROPE", 4)
    return m


def monument():
    """What stands where the two axes cross: a ring 14 m high set on edge in a stone boat, the star hung in it."""
    m = Mesh()
    for k, (w, h) in enumerate(((6.0, .25), (5.0, .5), (4.0, .75))):
        n = (64, 32, 16, 10)[detail.LOD]
        detail.turned(m, 0, 0, 0 if k == 0 else (.25, .5)[k - 1], [(w, 0), (w, .2), (w - .05, .25), (0, .25)], "VN_BONE", n)
    detail.bevel_box(m, -2.6, 2.6, -1.0, 1.0, .75, 2.1, "FINISH", .08)
    detail.sweep(m, [(-2.2, 1.0), (2.2, 1.0), (2.2, 1.85), (-2.2, 1.85)], [(0, 0), (.03, .03), (.08, .0)], -1.0, "VN_GOLD")
    n = (72, 36, 18, 12)[detail.LOD]
    for R, t, mat in ((6.0, .42, "VN_STATUE"), (5.45, .07, "VN_GOLD")):
        m.tube([(R * math.cos(TAU * i / n), 0, 8.0 + R * math.sin(TAU * i / n)) for i in range(n + 1)], [t * (1.35 - .35 * math.sin(TAU * i / n)) for i in range(n + 1)], mat, 14)
    m.tube([(5.0 * math.cos(TAU * i / n), 2.4 * math.cos(TAU * i / n), 8.0 + 4.2 * math.sin(TAU * i / n)) for i in range(n + 1)], .11, "VN_GOLD", 8)
    for s in (-1, 1):
        for k in range(16):
            ra, rb = ((3.6 if j % 4 == 0 else 1.9 if j % 2 == 0 else .7) for j in (k, k + 1))
            a, b = TAU * k / 16, TAU * (k + 1) / 16
            p = [(0, s * .5, 8.0), (ra * math.sin(a), 0, 8 + ra * math.cos(a)), (rb * math.sin(b), 0, 8 + rb * math.cos(b))]
            m.face(p if s < 0 else p[::-1], "VN_STATUE")
    for a in (0, math.pi / 2, math.pi, 1.5 * math.pi):
        m.bar((3.5 * math.cos(a), 0, 8 + 3.5 * math.sin(a)), (5.6 * math.cos(a), 0, 8 + 5.6 * math.sin(a)), .035, "VN_STEEL")
    return m


def scanner():
    """The checkpoint's arch: two posts of sensors one walks between, a barrier, a hut with a counter."""
    m = Mesh()
    for x in (-3.4, -1.4):
        detail.bevel_box(m, x - .22, x + .22, -.5, .5, 0, 2.9, "VN_WHITE", .05)
        for z in (.5, 1.1, 1.7, 2.3):
            m.box(x - .235, x + .235, -.3, .3, z, z + .16, "VN_DARKM")
        m.box(x - .24, x + .24, -.51, -.49, 2.6, 2.66, "VN_GOLD")
    detail.bevel_box(m, -3.65, -1.15, -.5, .5, 2.9, 3.3, "VN_WHITE", .06)
    star(m, -2.4, -.52, 3.1, .15, rings=False)
    detail.bevel_box(m, .1, 2.5, -1.1, 1.1, 0, .95, "FINISH", .03)
    m.box(.16, 2.44, -1.04, 1.04, .95, 2.35, "VN_ROOFGLASS", skip="+z-z")
    for x in (.12, 2.42):
        for y in (-1.08, 1.02):
            m.box(x, x + .06, y, y + .06, .95, 2.35, "BRONZE", skip="+z-z")
    detail.bevel_box(m, -.15, 2.75, -1.35, 1.35, 2.35, 2.6, "FINISH", .05)
    m.box(-.16, 2.76, -1.36, -1.34, 2.44, 2.48, "VN_GOLD")
    detail.turned(m, 1.3, -.8, 2.35, [(.1, 0), (.09, -.05), (0, -.06)], "LAMPGLASS", 14)
    detail.bevel_box(m, 3.0, 3.4, -.25, .25, 0, 1.15, "VN_GREY", .03)
    m.tube([(3.2, 0, 1.0), (8.4, 0, 1.0)], [.07, .045], "VN_WHITE", 8)
    for k in range(5):
        m.tube([(4.0 + .9 * k, 0, 1.0), (4.45 + .9 * k, 0, 1.0)], .066, "VN_CRIMSON", 8)
    m.hulls = [box_hull(-3.65, -3.15, -.5, .5, 3.3), box_hull(-1.65, -1.15, -.5, .5, 3.3), box_hull(0, 2.6, -1.2, 1.2, 2.6), box_hull(3.0, 8.4, -.25, .25, 1.2)]
    return m


def shield_pylon():
    """24 m: a tapering mast of three blades with rings of coils, the low shield over the hill hangs from it."""
    m = Mesh()
    H = 24.0
    detail.turned(m, 0, 0, 0, [(2.6, 0), (2.6, .5), (2.4, .6), (2.0, 1.4), (1.2, 1.6), (0, 1.6)], "FINISH", 36)
    for k in range(3):
        a = TAU * k / 3
        c, s = math.cos(a), math.sin(a)
        prof = [(2.0, 1.2), (1.5, 5), (1.0, 12), (.62, 18), (.5, H)]
        for (r0, z0), (r1, z1) in zip(prof, prof[1:]):
            for w0, w1, flip in ((-.22, .22, 1), (.22, -.22, -1)):
                at = lambda q, w, z: (q * c - w * s, q * s + w * c, z)
                m.face([at(r0, w0, z0), at(.15, w0, z0), at(.15, w0, z1), at(r1, w0, z1)][::flip], "FINISH")
            m.face([at(r0, -.22, z0), at(r0, .22, z0), at(r1, .22, z1), at(r1, -.22, z1)], "VN_BONE")
    n = (36, 18, 9, 6)[detail.LOD]
    for z, q in ((4, 1.75), (8, 1.42), (12, 1.15), (16, .9), (20, .7)):
        detail.ring(m, 0, 0, z, q, .13, "VN_COPPER", n, 8)
        detail.ring(m, 0, 0, z + .3, q * .97, .05, "VN_GOLD", n, 6)
    m.ball(0, 0, H + .9, .8, .8, .8, "VN_MIRROR", 28, 16)
    detail.ring(m, 0, 0, H + .9, 1.05, .07, "VN_GOLD", n, 6)
    return m


# ---- Highgarden -----------------------------------------------------------------------------------------------------------------

def villa(kind):
    """One storey of a villa, 4 m: tall folding shutters, a veranda with timber posts, a bay of glass, a plain wall with a creeper."""
    r = random.Random(1100 + kind)
    m = Mesh()
    way = kind == 9  # one pair of its doors stands open, and nothing is behind it but the room (docs/design/city-rooms.md)
    kind = 0 if way else kind
    if way:
        for x0, x1, z0 in ((-3, .7, 0), (2.3, 3, 0), (.7, 2.3, 3.0)):
            m.box(x0, x1, 2.35, 2.5, z0, 4, "FINISH")
    elif kind in (0, 3):
        m.box(-3, 3, 2.35, 2.5, 0, 4, "FINISH", skip="+z-z")
    if kind in (0, 3):  # veranda, 2.3 m deep
        m.box(-3, 3, .0, 2.4, -.12, .03, "FINISH")
        n = (24, 24, 8, 1)[detail.LOD]
        for k in range(n):
            x = -3 + 6 * k / n
            m.box(x + .006, x + 6 / n - .006, .02, 2.36, .03, .055, "WOOD")
        for x in (-3.0, 0.0):
            detail.bevel_box(m, x - .11, x + .11, .06, .28, .03, 3.55, "VN_WHITE", .015)
            detail.bevel_box(m, x - .15, x + .15, .02, .32, .03, .3, "VN_WHITE", .015)
            for s in (-1, 1):
                m.tube([(x + s * .1, .17, 3.0), (x + s * .35, .17, 3.35), (x + s * .75, .17, 3.52)], .035, "VN_WHITE", 6)
        m.box(-3, 3, .04, .3, 3.52, 4.0, "VN_WHITE")
        m.box(-3, 3, .3, 2.36, 3.72, 3.78, "WOOD", skip="+z")
        rail(m, -2.88, -.12, .16, .05, "bars", r)
        if kind == 3:
            rail(m, .12, 2.88, .16, .05, "bars", r)
        for i, x in enumerate((-1.5, 1.5)):  # folding doors, their shutters open flat on the wall
            if way and x > 0:  # the leaves stand out over the boards, before the shutters
                for s in (-1, 1):
                    detail.bevel_box(m, *sorted((x + s * .8, x + s * .72)), 2.3, 2.5, .05, 3.0, "VN_WHITE", .008)
                    a, b = sorted((x + s * .8, x + s * .85))
                    for z0, z1 in ((.08, .5), (1.2, 1.28), (2.88, 2.97)):
                        m.box(a, b, 1.56, 2.3, z0, z1, "VN_WHITE")
                    for y0 in (1.56, 2.22):
                        m.box(a, b, y0, y0 + .08, .08, 2.97, "VN_WHITE")
                    m.box((a + b) / 2 - .004, (a + b) / 2 + .004, 1.64, 2.22, .5, 2.88, "VN_ROOFGLASS")
                detail.bevel_box(m, x - .8, x + .8, 2.3, 2.5, 2.96, 3.04, "VN_WHITE", .008)
                m.box(x - .8, x + .8, 2.3, 2.52, .03, .07, "VN_BONE")
            else:
                glazing(m, x - .8, x + .8, .1, 3.0, 2.36, 1 + i, 2, "VN_WHITE", transom=.78)
            for s in (-1, 1):
                a = x + s * 1.08
                detail.bevel_box(m, a - .26, a + .26, 2.26, 2.33, .1, 3.0, "SHUTTERWOOD", .01)
                for k in range((18, 9, 3, 0)[detail.LOD]):
                    z = .24 + 2.6 * k / (18, 9, 3, 1)[detail.LOD]
                    m.box(a - .2, a + .2, 2.235, 2.27, z, z + 1.6 / (18, 9, 3, 1)[detail.LOD], "SHUTTERWOOD")
        for x in (-1.5, 1.5):
            m.tube([(x, 1.2, 3.72), (x, 1.2, 3.1)], .008, "CABLE", 4)
            detail.shade(m, x, 1.2, 2.9, .2, .2, "WICKER")
            detail.bulb(m, x, 1.2, 2.98, .045, .1, 12)
        for q, turn in ((-2.3, 1), (-.75, -1)) if way else ((-.6, 1), (1.9, -1)):  # cane chairs, a low table
            detail.turned(m, q, 1.3, .055, [(.3, 0), (.24, .1), (.3, .36), (.34, .42), (.3, .46), (0, .44)], "WICKER", 18)
            nn = (16, 8, 5, 3)[detail.LOD]
            m.grid(lambda u, v: (q - turn * (.3 + .06 * v) * math.cos(math.pi * (u - .5)), 1.3 + (.34 + .05 * v) * math.sin(math.pi * (u - .5)), .5 + .5 * v), nn, 2, "WICKER")
            m.grid(lambda u, v: (q - turn * (.3 + .06 * v) * math.cos(math.pi * (.5 - u)), 1.3 + (.34 + .05 * v) * math.sin(math.pi * (.5 - u)), .5 + .5 * v), nn, 2, "WICKER")
            m.ball(q, 1.3, .52, .22, .22, .07, "GOODS", 14, 8, (.5, .1, .08) if turn > 0 else (.6, .56, .44))
        detail.turned(m, -1.53 if way else .65, 1.3, .055, [(.2, 0), (.06, .06), (.05, .4), (.3, .44), (.3, .48), (0, .48)], "DARKWOOD", 20)
        for _ in range(5 if kind == 3 else 0):
            trail(m, r, r.uniform(-3, 3), .02, 4.0, r.uniform(.5, 1.8), .11)
    elif kind == 1:  # a bay window with a stone sill and planting under it
        m.box(-3, 3, .1, .5, 0, 4, "FINISH", skip="+z-z")
        a = [(-1.7, .1), (-1.1, -.65), (1.1, -.65), (1.7, .1)]
        for (x0, y0), (x1, y1) in zip(a, a[1:]):
            l = math.hypot(x1 - x0, y1 - y0)
            k = len(m.v)
            m.box(0, l, -.03, .06, 0, .75, "FINISH", skip="+y")
            glazing(m, .06, l - .06, .8, 3.3, 0, 3 if l > 2 else 2, 2 if l > 2 else 1, "VN_WHITE", transom=.75)
            m.box(0, l, -.08, .06, 3.3, 3.6, "VN_WHITE")
            c, s = (x1 - x0) / l, (y1 - y0) / l
            for i in range(k, len(m.v)):
                x, y, z = m.v[i]
                m.v[i] = (x0 + c * x - s * y, y0 + s * x + c * y, z)
        for z0, z1, o, mat in ((.72, .82, .12, "VN_BONE"), (3.58, 3.72, .16, "VN_BONE")):
            pts = [(-1.7 - o, .1), (-1.1 - o * .4, -.65 - o), (1.1 + o * .4, -.65 - o), (1.7 + o, .1)]
            for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
                m.face([(x0, y0, z0), (x1, y1, z0), (x1, y1, z1), (x0, y0, z1)], mat)
            m.face([(x, y, z1) for x, y in pts], mat)
            m.face([(x, y, z0) for x, y in pts][::-1], mat)
        for x in (-2.5, 2.4):
            bush(m, r, x, -.25, 0, .5, .35, r.uniform(.7, 1.3), 260, .12)
    else:  # wall, small shuttered window, a creeper finding its way up
        m.box(-3, 3, .1, .5, 0, 4, "FINISH", skip="+z-z")
        glazing(m, -.55, .55, 1.0, 2.9, .08, 1, 2, "VN_WHITE", transom=0)
        detail.architrave(m, -.55, .55, 1.0, 2.9, .06, "VN_BONE", .12)
        detail.bevel_box(m, -.75, .75, -.08, .12, .88, 1.0, "VN_BONE", .02)
        for s in (-1, 1):
            a = s * .98
            detail.bevel_box(m, a - .28, a + .28, .0, .08, .98, 2.92, "SHUTTERWOOD", .01)
            for k in range((14, 7, 3, 0)[detail.LOD]):
                z = 1.08 + 1.75 * k / (14, 7, 3, 1)[detail.LOD]
                m.box(a - .22, a + .22, -.025, .01, z, z + 1.1 / (14, 7, 3, 1)[detail.LOD], "SHUTTERWOOD")
        for k in range(share(520)):
            t = r.random() ** .8
            x = 2.0 + .5 * math.sin(3 * t) + r.uniform(-.7, .7) * (.35 + t * .8)
            leaf_quad(m, r, min(2.95, x), .07 - r.uniform(0, .12), 4 * t, -math.pi / 2 + r.uniform(-1, 1), r.uniform(-.9, .1), .11 * (1, 1.75, 3, 4.6)[detail.LOD], tint(r))
        m.tube([(-2.6, .04, 0), (-2.6, .04, 4)], .045, "VN_COPPER", 8)
        for z in (.8, 2.8):
            detail.ring(m, -2.6, .04, z, .05, .012, "VN_COPPER", 12, 5)
    m.box(-3, 3, .02, .14, 0, .12, "VN_BONE") if kind in (1, 2) else None
    if way:
        m.hulls = [box_hull(-3, .7, 2.2, 2.5, 4), box_hull(2.3, 3, 2.2, 2.5, 4), box_hull(-3, 0, .05, .28, 1.1), box_hull(-3.12, -2.88, .02, .32, 3.6), box_hull(-.12, .12, .02, .32, 3.6),
                   box_hull(-2.66, -.4, .94, 1.66, .95)]
    return m


def eave():
    """The roof's edge: rafters and boards 1.1 m out over the wall, rows of clay tiles climbing back from it, a copper gutter."""
    r = random.Random(1120)
    m = Mesh()
    out, back, z0, slope = -1.1, 3.4, -.05, .42
    n = (30, 15, 6, 1)[detail.LOD]
    rows = (13, 13, 5, 1)[detail.LOD]
    for j in range(rows):
        y0, y1 = out + (back - out) * j / rows, out + (back - out) * (j + 1) / rows
        za, zb = z0 + .12 + slope * (y0 - out), z0 + .12 + slope * (y1 - out)
        lift = .035 if detail.LOD < 2 else 0
        wave = lambda u: .055 * abs(math.sin(math.pi * u * n)) if detail.LOD < 2 else 0
        k = 4 * n if detail.LOD == 0 else 2 * n if detail.LOD == 1 else 1
        shade_ = r.uniform(.85, 1.12)
        m.grid(lambda u, v: (-3 + 6 * u, y0 + (y1 - y0) * v * 1.04, za + (zb - za) * v + lift * (1 - v) + wave(u)), k, 1, "HG_TILE", (shade_, shade_ * r.uniform(.93, 1.0), shade_ * .95))
        if detail.LOD < 2:
            m.grid(lambda u, v: (-3 + 6 * u, y0, za - .02 + (lift + .02 + wave(u)) * v), k, 1, "HG_TILE", (.6, .55, .5))
    m.face([(-3, back, z0 + slope * (back - out)), (3, back, z0 + slope * (back - out)), (3, out, z0), (-3, out, z0)], "WOOD")
    for x in ([-2.8 + .7 * k for k in range(9)] if detail.LOD < 3 else []):
        m.box(x - .05, x + .05, out + .06, .1, z0 - .1, z0 + .0, "WOOD")
    m.box(-3, 3, out - .02, out + .04, z0 - .12, z0 + .16, "VN_WHITE")
    m.grid(lambda u, v: (-3 + 6 * u, out - .1 + .08 * math.cos(math.pi * (1 + v)), z0 + .06 - .08 * math.sin(math.pi * v)), 1, 6, "VN_COPPER")
    m.grid(lambda u, v: (3 - 6 * u, out - .1 + .085 * math.cos(math.pi * (1 + v)), z0 + .06 - .085 * math.sin(math.pi * v)), 1, 6, "VN_COPPER")
    m.box(-3, 3, .0, .2, -.2, z0 + slope * 1.1, "FINISH")
    m.box(-3, 3, back - .12, back + .1, z0 + slope * (back - out) - .2, z0 + slope * (back - out) + .16, "HG_TILE")
    return m


def garden_wall(kind):
    """6 m of garden wall with a coping, a creeper over it; or the gate in it, wrought iron between stone posts."""
    r = random.Random(1140 + kind)
    m = Mesh()
    if kind < 2:
        detail.bevel_box(m, -3, 3, -.18, .18, 0, 2.3, "HG_RENDER", .02)
        run(m, -3, 3, [(.26, 2.3), (.26, 2.4), (.0, 2.52), (-.26, 2.4), (-.26, 2.3)], "VN_BONE", True)
        detail.bevel_box(m, -3.2, -2.8, -.24, .24, 0, 2.75, "HG_RENDER", .03)
        detail.turned(m, -3, 0, 2.75, [(.3, 0), (.3, .06), (.12, .1), (.16, .22), (.1, .36), (0, .38)], "VN_BONE", 18)
        m.box(-3, 3, -.2, .2, 0, .3, "VN_BONE")
        for k in range(18 if kind else 34):
            trail(m, r, r.uniform(-2.8, 3), -.24, 2.5, r.uniform(.4, 2.1), .12)
        for k in range(6 if kind else 9):
            bush(m, r, r.uniform(-2.6, 2.8), .0, 2.4, .5, .3, r.uniform(.3, .8), 110, .13)
        if kind == 0:
            for k in range(share(110)):  # bougainvillea over the top
                m.ball(r.uniform(-2.5, 2.5), -.3 + r.uniform(-.1, .1), 2.6 - r.random() ** 2 * 1.3, .045, .03, .045, "GOODS", 6, 4, (.55, .05, .2))
        return m
    for s in (-1, 1):
        detail.bevel_box(m, s * 2.6 - .4, s * 2.6 + .4, -.35, .35, 0, 2.9, "HG_RENDER", .04)
        detail.bevel_box(m, s * 2.6 - .5, s * 2.6 + .5, -.45, .45, 2.9, 3.05, "VN_BONE", .03)
        detail.turned(m, s * 2.6, 0, 3.05, [(.12, 0), (.1, .05), (.2, .1), (.22, .45), (.14, .6), (0, .72)], "LAMPGLASS", 16)
        detail.turned(m, s * 2.6, 0, 3.05, [(.24, .0), (.24, .06), (.2, .08)], "BRONZE", 16)
        n = (12, 9, 5, 0)[detail.LOD]
        for k in range(n):
            x = s * (.1 + 2.0 * k / (n - 1 if n > 1 else 1))
            m.tube([(x, 0, .08), (x, 0, 2.1 + .5 * (abs(x) / 2.1) ** 2), (x, 0, 2.3 + .5 * (abs(x) / 2.1) ** 2)], [.014, .014, .002], "VN_DARKM", 5)
        for z in (.12, 1.1):
            m.box(min(s * .04, s * 2.2), max(s * .04, s * 2.2), -.02, .02, z, z + .05, "VN_DARKM")
        nn = 14
        m.tube([(s * (.05 + 2.15 * i / nn), 0, 2.0 + .5 * (i / nn) ** 2) for i in range(nn + 1)], .022, "VN_DARKM", 6)
        for q in (.55, 1.1, 1.65):
            m.tube([(s * q + .2 * math.cos(TAU * i / 16), 0, 1.45 + .2 * math.sin(TAU * i / 16)) for i in range(17)], .012, "VN_GOLD", 5)
        detail.bevel_box(m, s * 2.6 - .16, s * 2.6 + .16, -.37, -.34, 1.3, 1.6, "BRONZE", .01)
    m.hulls = [box_hull(-3.0, -2.2, -.35, .35, 3), box_hull(2.2, 3.0, -.35, .35, 3)]
    return m


def pool():
    """9 by 5 m: a swimming pool with a stone lip, steps, two loungers and an umbrella beside it."""
    m = Mesh()
    r = random.Random(1160)
    for x0, x1, y0, y1 in ((-4.5, 4.5, -2.5, -2.1), (-4.5, 4.5, 2.1, 2.5), (-4.5, -4.1, -2.1, 2.1), (4.1, 4.5, -2.1, 2.1)):
        detail.bevel_box(m, x0, x1, y0, y1, -.02, .12, "VN_BONE", .02)
    m.box(-4.1, 4.1, -2.1, 2.1, .0, .02, "HG_POOLTILE", skip="-z")
    m.box(-4.1, 4.1, -2.1, 2.1, .075, .08, "WATER", skip="-z")
    for s in (-.25, .25):
        m.tube([(3.7, s, .1), (3.7, s, .75), (3.95, s, .95), (4.3, s, .8), (4.3, s, .1)], .02, "VN_MIRROR", 8)
    for i, x in enumerate((-2.6, -.6)):
        for q in range(9 if detail.LOD < 2 else 3):
            a, b = q / 9, (q + .8) / 9
            z = lambda t: .32 + (.62 * (t - .68) / .32 if t > .68 else 0)
            m.face([(x - .33, 2.8 + 1.9 * a, z(a)), (x + .33, 2.8 + 1.9 * a, z(a)), (x + .33, 2.8 + 1.9 * b, z(b)), (x - .33, 2.8 + 1.9 * b, z(b))], "WOOD")
        for s in (-.34, .34):
            m.tube([(x + s, 2.8, .3), (x + s, 4.1, .3), (x + s, 4.7, .92)], .025, "WOOD", 6)
            for y in (2.95, 4.0):
                m.bar((x + s, y, 0), (x + s, y, .3), .022, "WOOD")
        m.box(x - .3, x + .3, 2.85, 4.05, .33, .4, "GOODS", (.7, .66, .56) if i else (.45, .1, .08))
    m.tube([(.6, 3.8, 0), (.6, 3.8, 2.6)], .03, "WOOD", 8)
    detail.turned(m, .6, 3.8, 2.1, [(1.5, 0), (1.5, .02), (.75, .3), (.04, .52), (0, .55)], "VN_CRIMSON", 16)
    detail.turned(m, .6, 3.8, 2.08, [(0, .52), (.75, .28), (1.48, .0)], "VN_CRIMSON", 16)
    m.hulls = [box_hull(-4.5, 4.5, -2.5, 2.5, .15), box_hull(-3, -.2, 2.75, 4.7, .5)]
    return m


def pergola():
    """Four stone posts, oiled beams, a vine through them and a table under it."""
    r = random.Random(1170)
    m = Mesh()
    for x in (-1.9, 1.9):
        for y in (-1.4, 1.4):
            detail.bevel_box(m, x - .15, x + .15, y - .15, y + .15, 0, 2.4, "VN_BONE", .02)
            detail.bevel_box(m, x - .2, x + .2, y - .2, y + .2, 0, .25, "VN_BONE", .02)
        detail.bevel_box(m, x - .07, x + .07, -1.9, 1.9, 2.4, 2.58, "WOOD", .012)
    for k in range(9):
        y = -1.75 + .44 * k
        detail.bevel_box(m, -2.4, 2.4, y - .035, y + .035, 2.58, 2.7, "WOOD", .01)
    for k in range(16):
        bush(m, r, r.uniform(-2.2, 2.2), r.uniform(-1.7, 1.7), 2.66, .55, .5, .3, 80, .13)
    for k in range(20):
        a = r.uniform(0, TAU)
        trail(m, r, 2.2 * math.cos(a), 1.7 * math.sin(a), 2.65, r.uniform(.3, 1.1), .11)
    detail.bevel_box(m, -.9, .9, -.45, .45, .7, .76, "WOOD", .015)
    for x in (-.7, .7):
        detail.bevel_box(m, x - .06, x + .06, -.35, .35, 0, .7, "WOOD", .012)
    for y in (-.8, .8):
        detail.bevel_box(m, -.85, .85, y - .17, y + .17, .4, .46, "WOOD", .012)
        for x in (-.6, .6):
            m.box(x - .04, x + .04, y - .14, y + .14, 0, .4, "WOOD")
    for x, dye in ((-.4, (.6, .4, .1)), (.1, (.5, .08, .06)), (.45, (.7, .66, .56))):
        detail.turned(m, x, r.uniform(-.2, .2), .76, [(.05, 0), (.13, .08), (.13, .09), (0, .03)], "VN_WHITE", 14)
        m.ball(x, 0, .86, .06, .06, .05, "GOODS", 9, 6, dye)
    return m


def lane_lamp():
    """A lantern on a stone post, waist-high light for a lane between hedges."""
    m = Mesh()
    detail.bevel_box(m, -.17, .17, -.17, .17, 0, 1.0, "VN_BONE", .025)
    detail.bevel_box(m, -.22, .22, -.22, .22, 1.0, 1.08, "VN_BONE", .02)
    detail.turned(m, 0, 0, 1.08, [(.13, 0), (.14, .04), (.14, .4), (.12, .44)], "LAMPGLASS", 8)
    for k in range(4):
        a = TAU * (k + .5) / 4
        m.bar((.16 * math.cos(a), .16 * math.sin(a), 1.08), (.16 * math.cos(a), .16 * math.sin(a), 1.54), .014, "BRONZE")
    detail.turned(m, 0, 0, 1.52, [(.24, 0), (.24, .03), (.08, .18), (.05, .24), (0, .3)], "BRONZE", 8)
    return m


def hedge_run():
    """6 m of clipped hedge, chest high."""
    m = Mesh()
    hedge(m, random.Random(1190), -3, 3, 0, 0, .34, 1.25, .085)
    return m


PIECES = {
    "PA_UnderDoor": lambda: colonnade(0), "PA_UnderHall": lambda: colonnade(1), "PA_UnderGlass": lambda: colonnade(2), "PA_UnderStar": lambda: colonnade(3),
    "PA_UnderEnd0": lambda: colonnade(4), "PA_UnderEnd1": lambda: colonnade(5),
    "PA_FaceHall0": lambda: face_hall(0), "PA_FaceHall1": lambda: face_hall(1), "PA_FaceCloth": lambda: face_hall(2), "PA_FaceStone": face_blank,
    "PA_Edge0": lambda: edge_state(0), "PA_Edge1": lambda: edge_state(1), "PA_Parterre": parterre, "PA_Basin": basin, "PA_Lamp": lamp_state, "PA_Flag": flag_state,
    "PA_Monument": monument, "PA_Scanner": scanner, "PA_Pylon": shield_pylon,
    "HG_VerandaOpen": lambda: villa(9), "HG_FaceVeranda": lambda: villa(0), "HG_FaceBay": lambda: villa(1), "HG_FaceWall": lambda: villa(2), "HG_FaceLoggia": lambda: villa(3), "HG_Edge": eave,
    "HG_Wall0": lambda: garden_wall(0), "HG_Wall1": lambda: garden_wall(1), "HG_Gate": lambda: garden_wall(2), "HG_Pool": pool, "HG_Pergola": pergola,
    "HG_Lamp": lane_lamp, "HG_Hedge": hedge_run,
}
