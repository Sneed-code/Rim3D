"""The lesser rooms of the great temple, the stair hall and the tombs. A bay is 4 m here; the rooms are 8 m high, the tombs 4.4.

Walls stand on y = 0 and look to -y, as in order.py. The tombs are older and poorer: rougher stone, no gilding, and every bay of a wall comes in more than one state.
"""
import math

import numpy as np

from order import FRAME, ORDER, arc, cornice, cyma, flat_ceiling, foot, holed, leaf, niche_hole, niche_inside, panel, pediment, pilaster, portal, slab, sweep, torus
from shapes import Kit, turn

TOMB = 4.4     # the crown of a tomb's vault
SPRING = 2.4   # where it starts
DROP = 7.0     # the stair hall's


def lying(x=0.0, y=0.0, z=0.0):
    """A thing turned on a lathe, laid so that its axis points at the room."""
    return np.array([[1, 0, 0, x], [0, 0, -1, y], [0, 1, 0, z], [0, 0, 0, 1]], float)


# ---- the lesser rooms ---------------------------------------------------------------------------------------------------------------------
def m_bay(k, half=2.0, dado=True):
    """A flat pier at each end, a foot, a painted dado and the crown under the ceiling."""
    for s in (-1, 1):
        a, b = sorted((s * half, s * (half - .32)))
        k.run([(.14, 0), (.14, .34), *cyma(.13, .36, .10, .46), (.10, .5), (.10, 6.62), (.12, 6.64), *torus(.10, 6.66, 6.74, 4), (.10, 6.78), *cyma(.11, 6.80, .20, 6.95), (.21, 7.05), (0, 7.06)], a, b, "GT_Pale", 1)
        k.frame(a + .06, .75, b - .06, 6.4, [(0, .10), (.02, .085), (.035, .085)], "GT_Pale")
    k.run([(.10, 7.06), (.10, 7.20), (.12, 7.22), (.12, 7.36), (.10, 7.38), *cyma(.12, 7.42, .30, 7.62), (.31, 7.70), (.36, 7.72), (.36, 7.84), *cyma(.37, 7.86, .46, 7.97), (.46, 8.0), (-.05, 8.0)], -half, half, "GT_Pale", 4, False)
    n = 20
    for i in range(n):  # a row of leaves under the crown
        x = -half + (i + .5) * 2 * half / n
        k.run([(.12, 7.42), (.17, 7.44), (.22, 7.52), (.26, 7.58), (.24, 7.61), (.12, 7.61)], x - .062, x + .062, "GT_Gold" if k.rng.random() < .55 else "GT_Pale", 1)
    if dado:
        foot(k, -half + .3, half - .3, dado == "rail")


def m_plain():
    k = Kit("GT_WallM_Plain")
    m_bay(k, dado="rail")
    X = np.linspace(-1.72, 1.72, 4)
    k.grid([[(x, 0, z) for x in X] for z in (.6, 2.44)], "GT_Pale")
    panel(k, -1.45, .80, 1.45, 2.30, "GT_Purple")
    k.grid([[(x, 0, z) for x in X] for z in (2.7, 4.5, 7.1)], "GT_Blocks")
    panel(k, -1.35, 3.0, 1.35, 6.3, "GT_Yellow", -.02)
    panel(k, -.80, 3.6, .80, 5.7, "GT_Green", -.03)
    d = Kit("eye")  # the eye of the place, worn by hands
    d.lathe([(.52, 0), (.52, .05), (.47, .08), (.42, .08), (.38, .04), (.30, .04), (.28, .07), (.20, .08), (.16, .05), (.001, .10)], "GT_Bronze", 48)
    k.join(d, lying(0, -.055, 4.65))
    for i in range(12):
        ray = Kit("ray", i)
        ray.box(-.018, -.03, .60, .018, .0, .60 + (.22 if i % 2 else .34), "GT_Bronze", .008, "k")
        a = math.radians(30 * i)
        c, s = math.cos(a), math.sin(a)
        k.join(ray, np.array([[c, 0, s, 0], [0, 1, 0, -.055], [-s, 0, c, 4.65], [0, 0, 0, 1]], float))
    return k


def m_niche():
    k = Kit("GT_WallM_Niche")
    m_bay(k)
    X = np.linspace(-1.72, 1.72, 5)
    hole = niche_hole(1.4, 1.25, 2.6)
    k.grid([[(x, 0, z) for x in X] for z in (.6, 1.25)], "GT_Pale")
    holed(k, -1.72, 1.25, 1.72, 5.2, hole, "GT_Blocks")
    niche_inside(k, 1.4, 1.25, 2.6, "GT_Red")
    sweep(k, hole, [(0, 0), (.02, .05), (.08, .07), (.14, .05), (.20, .05), (.22, 0)], "GT_Pale")
    k.run([(.0, 1.02), (.10, 1.04), (.14, 1.12), (.22, 1.15), (.22, 1.25), (0, 1.25)], -.95, .95, "GT_Pale", 2)
    pediment(k, 2.1, 4.05, .75, .16)
    for a, b in ((-1.7, -.94), (.94, 1.7)):
        k.run([(0, 2.42), *cyma(.02, 2.44, .11, 2.56), (.12, 2.58), (.12, 2.68), (0, 2.72)], a, b, "GT_Pale", 1)
    k.grid([[(x, 0, z) for x in X] for z in (5.2, 7.1)], "GT_Blocks")
    panel(k, -1.45, 5.35, 1.45, 6.55, "GT_Purple", -.02)
    for i in range(3):  # what somebody left in it, long ago
        a = k.rng.uniform(-.38, .38)
        k.lathe([(.05, 0), (.075, .02), (.085, .07), (.06, .13), (.035, .15), (.045, .17), (.035, .165), (.001, .12)], "GT_Rough" if i else "GT_Bronze", 24, (a, .15 + .13 * i, 1.25))
    return k


def m_shelf():
    """Stone shelves for the temple's books: lead and clay rolls, tablets on edge, gaps where some were taken."""
    k = Kit("GT_WallM_Shelf")
    m_bay(k)
    x0, x1, deep = -1.68, 1.68, .62
    levels = [.62, 1.42, 2.12, 2.76, 3.36, 3.92, 4.46]
    k.grid([[(x, deep, z) for x in (x0, 0, x1)] for z in (.6, 2.5, 5.0)], "GT_Rough")
    for s, x in ((-1, x0), (1, x1)):
        k.grid([[(x, y, z) for y in ((0, deep) if s < 0 else (deep, 0))] for z in (.6, 5.0)], "GT_Blocks")
    k.poly([(x0, 0, 5.0), (x1, 0, 5.0), (x1, deep, 5.0), (x0, deep, 5.0)], "GT_Blocks", (0, 0, -1))
    k.box(x0, -.10, 5.0, x1, .06, 5.32, "GT_Pale", .02, "k")
    k.run(cornice(.06, 5.32, .22, .16), x0 + .02, x1 - .02, "GT_Pale")
    k.grid([[(x, 0, z) for x in np.linspace(x0, x1, 4)] for z in (5.5, 7.1)], "GT_Blocks")
    panel(k, -1.45, 5.72, 1.45, 6.6, "GT_Purple", -.02)
    for z in levels:
        k.box(x0, -.05, z - .06, x1, deep, z, "GT_Pale", .012, "klr")
    ups = [-.58, .56]
    for u in ups:
        k.box(u - .05, -.02, .62, u + .05, deep, 5.0, "GT_Pale", .012, "kbt")
    edges = [x0, *[q for u in ups for q in (u - .05, u + .05)], x1]
    for li, z in enumerate(levels):
        for c in range(3):
            a, b = edges[2 * c] + .03, edges[2 * c + 1] - .03
            roll = k.rng.random()
            if roll < .12:
                continue
            if roll < .66:  # rolls, stacked two or three deep, their ends to the room
                r = k.rng.uniform(.042, .058)
                n = int((b - a) / (2 * r + .004))
                for row in range(3 if li else 2):
                    for i in range(n - row):
                        if k.rng.random() < .20 + .15 * row:
                            continue
                        x, zz = a + r + (i + row * .5) * (2 * r + .004), z + r + row * r * 1.74
                        out, q = k.rng.uniform(-.05, .10), r * k.rng.uniform(.86, .98)
                        t = Kit("roll", li * 100 + c * 30 + row * 10 + i)
                        t.lathe([(q, -.42), (q, 0), (q * .94, .006), (q * .78, .004), (q * .74, -.012), (q * .5, -.010), (q * .46, .002), (q * .2, .002), (.001, -.004)], ("GT_Linen", "GT_Linen", "GT_Bronze", "GT_Rough")[k.rng.randrange(4)], 14)
                        k.join(t, lying(x, .02 + out, zz))
            else:  # tablets on edge
                x = a
                while x < b - .06:
                    w, h, lean = k.rng.uniform(.028, .055), k.rng.uniform(.30, .44), k.rng.uniform(-.05, .09)
                    if k.rng.random() < .8:
                        t = Kit("tab", int(x * 100) + li)
                        t.box(0, .04, 0, w, .04 + .30, h, "GT_Rough" if k.rng.random() < .6 else "GT_Red", .010, "b")
                        c_, s_ = math.cos(lean), math.sin(lean)
                        k.join(t, np.array([[c_, 0, s_, x], [0, 1, 0, k.rng.uniform(0, .06)], [-s_, 0, c_, z + max(0, s_ * w)], [0, 0, 0, 1]], float))
                    x += w + .012
    return k


def m_door():
    k = Kit("GT_WallM_Door")
    m_bay(k, dado=False)
    for a, b in ((-1.7, -1.42), (1.42, 1.7)):
        foot(k, a, b)
    portal(k, 2.0, 3.6)
    for a, b in ((-1.72, -1.0), (1.0, 1.72)):
        k.grid([[(a, 0, z), (b, 0, z)] for z in (0, 3.6)], "GT_Blocks")
    k.grid([[(x, 0, z) for x in np.linspace(-1.72, 1.72, 4)] for z in (3.6, 5.3, 7.1)], "GT_Blocks")
    panel(k, -1.45, 5.45, 1.45, 6.55, "GT_Yellow", -.02)
    door_step(k)
    return k


def door_step(k):
    """A worn sill, and dark stone lining as deep as the wall, up to where the passage's own lining starts."""
    k.box(-1.0, -.02, -.10, 1.0, .5, .012, "GT_Dark", .01, "b")


def floor4(letter, field, heart):
    k = Kit("GT_Floor4_" + letter)
    k.poly([(-2, -2, -.02), (2, -2, -.02), (2, 2, -.02), (-2, 2, -.02)], "GT_Dirt", (0, 0, 1))
    if letter == "A":  # eight-sided stones with small dark squares between
        c = .30
        for i in range(4):
            for j in range(4):
                x, y = -2 + i, -2 + j
                P = [(x + c, y), (x + 1 - c, y), (x + 1, y + c), (x + 1, y + 1 - c), (x + 1 - c, y + 1), (x + c, y + 1), (x, y + 1 - c), (x, y + c)]
                slab(k, P, field if (i + j) % 3 else "GT_Pale")
        for i in range(5):
            for j in range(5):
                x, y = -2 + i, -2 + j
                P = [(x + max(-c, -2 - x), y), (x, y + max(-c, -2 - y)), (x + min(c, 2 - x), y), (x, y + min(c, 2 - y))]
                P = [p for n, p in enumerate(P) if p != (x, y)]
                if len(P) < 4:
                    P = P + [(x, y)]
                    m = np.mean(P, 0)
                    P = sorted(P, key=lambda p: math.atan2(p[1] - m[1], p[0] - m[0]))
                slab(k, P, heart)
    else:  # broken long ago and laid again with what was at hand
        y = -2.0
        while y < 1.99:
            h = min(k.rng.choice((.5, .65, .8)), 2 - y)
            if 2 - y - h < .3:
                h = 2 - y
            x = -2.0
            while x < 1.99:
                w = min(k.rng.uniform(.6, 1.35), 2 - x)
                if 2 - x - w < .35:
                    w = 2 - x
                st = k.rng.choice((field, field, "GT_Pale", "GT_Rough", heart))
                if w > .8 and k.rng.random() < .4:  # cracked across
                    a, b = x + w * k.rng.uniform(.35, .6), x + w * k.rng.uniform(.4, .7)
                    slab(k, [(x, y), (a, y), (b, y + h), (x, y + h)], st, -.006)
                    slab(k, [(a, y), (x + w, y), (x + w, y + h), (b, y + h)], st, k.rng.uniform(-.012, 0))
                else:
                    slab(k, [(x, y), (x + w, y), (x + w, y + h), (x, y + h)], st, k.rng.uniform(-.008, .003))
                x += w
            y += h
    return k


# ---- the tombs -------------------------------------------------------------------------------------------------------------------------------
def ashlar(k, x0, x1, z0, z1, slot, holes=(), course=.42, long=.95, rough=.02):
    """Laid stones, each with its own set, colour lot and chipped edge. holes = [(x0, z0, x1, z1)] stay open."""
    z, row = z0, 0
    if not holes:
        k.grid([[(x, .05, z) for x in (x0, x1)] for z in (z0, z1)], "GT_Dark")
    cuts = sorted({z0, z1, *[q for h in holes for q in (h[1], h[3]) if z0 < q < z1]})
    levels = []
    for a, b in zip(cuts, cuts[1:]):
        n = max(1, round((b - a) / course))
        levels += [(a + (b - a) * i / n, a + (b - a) * (i + 1) / n) for i in range(n)]
    for z, zz in levels:
        spans, x = [], x0
        for h in sorted(h for h in holes if h[1] < zz - .01 and h[3] > z + .01):
            if h[0] > x + .01:
                spans.append((x, h[0]))
            x = h[2]
        if x < x1 - .01:
            spans.append((x, x1))
        for a, b in spans:
            if holes:
                k.grid([[(x, .033, q) for x in (a, b)] for q in (z, zz)], "GT_Dark")
            n = max(1, round((b - a) / long + k.rng.uniform(-.3, .3)))
            C = [a + (b - a) * (i + (k.rng.uniform(-.16, .16) if 0 < i < n else 0)) / n for i in range(n + 1)]
            for p, q in zip(C, C[1:]):
                e, o, s = k.rng.uniform(.010, .022), k.rng.uniform(-rough, rough), k.shift()
                tl = k.rng.uniform(-.006, .006)
                f = [(p + .004, z + .004), (q - .004, z + .004), (q - .004, zz - .004), (p + .004, zz - .004)]
                g = [(p + e, z + e), (q - e, z + e), (q - e, zz - e), (p + e, zz - e)]
                if k.rng.random() < .22:  # a corner knocked off
                    c = k.rng.randrange(4)
                    d = k.rng.uniform(.03, .09)
                    g[c] = (g[c][0] + (d if c in (0, 3) else -d), g[c][1] + (d if c < 2 else -d))
                k.poly([(x, -o + tl * (i in (1, 2)), h) for i, (x, h) in enumerate(g)], slot, (0, -1, 0), s)
                for i in range(4):
                    j = (i + 1) % 4
                    k.poly([(f[i][0], -o + .035, f[i][1]), (f[j][0], -o + .035, f[j][1]), (g[j][0], -o + tl * (j in (1, 2)), g[j][1]), (g[i][0], -o + tl * (i in (1, 2)), g[i][1])], slot,
                           ((0, -.7, -.7), (.7, -.7, 0), (0, -.7, .7), (-.7, -.7, 0))[i], s)
        row += 1


def c_foot(k, x0, x1):
    k.run([(.10, 0), (.10, .20), (.075, .24), (0, .25)], x0, x1, "GT_Dark", 4)


def c_plain():
    k = Kit("GT_WallC_Plain")
    c_foot(k, -2, 2)
    ashlar(k, -2, 2, .24, TOMB + .05, "GT_Rough")
    # A hollow for a lamp, soot over it.
    k.box(-.30, -.09, 1.42, .30, .02, 1.52, "GT_Blocks", .015, "k")
    k.lathe([(.07, 0), (.10, .015), (.105, .035), (.09, .035), (.001, .02)], "GT_Rough", 20, (0, -.045, 1.52))
    k.lathe([(.05, 0), (.08, .02), (.085, .04), (.07, .035), (.001, .015)], "GT_Bronze", 18, (.17, -.04, 1.52))
    return k


def wrapped(k, L, m, seed):
    """Somebody laid out in linen: shoulders, hands on the belly, knees, feet, and the bands round them."""
    b = Kit("body", seed)
    prof = [(0, .02), (.02, .075), (.07, .098), (.13, .095), (.16, .062), (.19, .11), (.235, .185), (.33, .185), (.44, .165), (.52, .172), (.62, .14), (.72, .115), (.80, .10), (.90, .075), (.945, .078), (.975, .062), (1, .02)]
    n, seg, rows = 90, 26, []
    P = np.array(prof)
    for i in range(n + 1):
        t = i / n
        w = np.interp(t, P[:, 0], P[:, 1])
        h = w * (.95 if t < .16 else .62 if t < .55 else .72) + (.05 if .935 < t < .985 else 0)
        band = .004 * abs(math.sin(t * 75)) + .003 * math.sin(t * 31 + seed)
        row = []
        for j in range(seg):
            a = 2 * math.pi * j / seg
            q = 1 + .03 * math.sin(3 * a + 8 * t + seed)
            row.append((t * L, (w + band) * q * math.cos(a), max(-.0, h + (h + band) * q * math.sin(a) * (1 if math.sin(a) > 0 else .9))))
        rows.append(row)
    b.grid(rows, "GT_Linen", close_u=True)
    k.join(b, m)


def bone(k, L, m, r=.013, seed=0):
    b = Kit("bone", seed)
    b.lathe([(.001, 0), (r * 1.6, .006), (r * 2.0, .02), (r * 1.5, .045), (r * 1.05, .08), (r * .95, L * .5), (r * 1.05, L - .08), (r * 1.6, L - .045), (r * 2.1, L - .02), (r * 1.5, L - .004), (.001, L)], "GT_Bone", 10, wobble=lambda t, z, q: q * (1 + .22 * math.cos(2 * t) * (z < .05 or z > L - .05)))
    k.join(b, m)


def pointing(p, d):
    """Frame with its z along d, at p."""
    z = np.array(d, float) / np.linalg.norm(d)
    x = np.cross([0, 0, 1.0], z) if abs(z[2]) < .9 else np.array([1.0, 0, 0])
    x /= np.linalg.norm(x)
    m = np.eye(4)
    m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = x, np.cross(z, x), z, p
    return m


def c_loculi(letter):
    """Three shelves for the dead, one over another. Some are walled up with a slab, some have been opened."""
    k = Kit("GT_WallC_Loculi" + letter)
    c_foot(k, -2, 2)
    hs = [(-1.62, z, .62 + 1.0, z + .62) for z in (.55, 1.52, 2.49)]
    ashlar(k, -2, 2, .24, TOMB + .05, "GT_Rough", hs)
    states = {"": ("shut", "body", "bones"), "_B": ("body", "shut", "shut"), "_C": ("bones", "empty", "broken")}[letter]
    for n, ((x0, z0, x1, z1), st) in enumerate(zip(hs, states)):
        d = .72
        x0, x1, z1 = x0 + .012, x1 - .012, z1 - .012
        for q, nr in ((((x0, 0, z0), (x1, 0, z0), (x1, d, z0), (x0, d, z0)), (0, 0, 1)), (((x0, 0, z1), (x1, 0, z1), (x1, d, z1), (x0, d, z1)), (0, 0, -1)), (((x0, 0, z0), (x0, d, z0), (x0, d, z1), (x0, 0, z1)), (1, 0, 0)),
                      (((x1, 0, z0), (x1, d, z0), (x1, d, z1), (x1, 0, z1)), (-1, 0, 0)), (((x0, d, z0), (x1, d, z0), (x1, d, z1), (x0, d, z1)), (0, -1, 0))):
            k.poly(q, "GT_Rough", nr)
        k.box(x0 - .02, -.075, z0 - .10, x1 + .02, .03, z0 + .01, "GT_Blocks", .015, "k")
        if st in ("shut", "broken"):
            w = x1 - x0 if st == "shut" else (x1 - x0) * .55
            if st == "shut":
                k.box(x0 + .012, -.005, z0 + .012, x1 - .012, .08, z1 - .012, "GT_Pale" if n else "GT_Blocks", .012, "k")
                k.frame(x0 + .10, z0 + .09, x1 - .10, z1 - .09, [(0, 0), (.015, .012), (.035, .012), (.05, 0)], "GT_Pale", -.005)
                for line in range(3):  # the names, cut and painted
                    x, zz = x0 + .24, z1 - .20 - .105 * line
                    while x < x1 - .30 - .25 * (line == 2):
                        for _ in range(k.rng.randrange(2, 7)):
                            g = Kit("letter", int(x * 1e4) + line)
                            for s in range(k.rng.randrange(1, 4)):
                                an = k.rng.choice((0, 0, 90, 45, -45))
                                b = Kit("stroke")
                                b.box(-.005, -.004, -.028, .005, .004, .028, "GT_Red", .002, "k")
                                ca, sa = math.cos(math.radians(an)), math.sin(math.radians(an))
                                g.join(b, np.array([[ca, 0, sa, k.rng.uniform(-.012, .012)], [0, 1, 0, 0], [-sa, 0, ca, 0], [0, 0, 0, 1]], float))
                            k.join(g, turn(0, x, -.006, zz))
                            x += .052
                        x += .05
            else:  # smashed in: half the slab still stands, the rest lies inside
                T = [(x0 + .012, z0 + .012), (x0 + w, z0 + .012), (x0 + w * .86, z0 + .20), (x0 + w * .96, z0 + .33), (x0 + w * .70, z1 - .012), (x0 + .012, z1 - .012)]
                k.poly([(x, -.004, z) for x, z in T], "GT_Pale", (0, -1, 0))
                for a, b in zip(T[1:], T[2:]):
                    k.poly([(a[0], -.004, a[1]), (b[0], -.004, b[1]), (b[0], .08, b[1]), (a[0], .08, a[1])], "GT_Rough", (1, 0, 0))
                for i in range(5):
                    c = Kit("chip", i)
                    q = k.rng.uniform(.06, .16)
                    c.box(-q, -q * .7, 0, q, q * .7, .06, "GT_Pale", .014, "b")
                    k.join(c, turn(k.rng.uniform(0, 90), x0 + w + k.rng.uniform(.1, .8), k.rng.uniform(.12, .5), z0))
        if st == "body":
            wrapped(k, 1.78, turn(180, x1 - .22, .34, z0 + .005), n + len(letter))
            k.box(x1 - .36, .20, z0, x1 - .12, .50, z0 + .05, "GT_Rough", .015, "b")
        if st in ("bones", "broken"):
            for i in range(26 if st == "bones" else 9):
                L = k.rng.uniform(.16, .44)
                a = k.rng.gauss(0, .5)
                x = k.rng.uniform(x0 + .15, x1 - .6)
                bone(k, L, pointing((x, k.rng.uniform(.14, .56), z0 + .02 + .05 * k.rng.random()), (math.cos(a), math.sin(a), k.rng.uniform(-.03, .12))), k.rng.uniform(.007, .014), i)
            for i in range(12):  # what is left of a chest
                a = Kit("rib", i)
                t = np.linspace(-1.2, 1.2, 9)
                a.tube([(0, .11 * math.sin(q), .035 + .085 * math.cos(q) * k.rng.uniform(.5, 1)) for q in t], .0055, "GT_Bone", 6)
                k.join(a, turn(k.rng.uniform(-14, 14), x0 + .62 + .034 * i, .34, z0))
    return k


def c_door():
    k = Kit("GT_WallC_Door")
    c_foot(k, -2, -1.32), c_foot(k, 1.32, 2)
    ashlar(k, -2, 2, .24, TOMB + .05, "GT_Rough", [(-1.02, 0, 1.02, 3.02)])
    for a, b in ((-2, -1.02), (1.02, 2)):
        k.grid([[(a, .03, z), (b, .03, z)] for z in (0, .3)], "GT_Dark")
    for s in (-1, 1):
        a, b = sorted((s * 1.0, s * 1.34))
        for i in range(5):
            k.box(a, -.10 - .012 * (i % 2), .6 * i + .004, b, .5, .6 * i + .596, "GT_Blocks", .018, "kb")
    k.box(-1.5, -.13, 3.0, 1.5, .5, 3.44, "GT_Blocks", .025, "k")
    k.box(-.30, -.155, 3.09, .30, -.10, 3.35, "GT_Dark", .012, "k")
    d = Kit("eye")
    d.lathe([(.085, 0), (.085, .018), (.06, .024), (.05, .012), (.03, .012), (.001, .03)], "GT_Bronze", 24)
    k.join(d, lying(0, -.155, 3.22))
    door_step(k)
    return k


def groin():
    """Two barrels crossing over a square of four metres; ribs on the crossing and along the edges."""
    k = Kit("GT_Groin")
    n, s = 20, k.shift()
    for side in range(4):
        m = turn(90 * side)
        rows = []
        for i in range(n // 2 + 1):  # a triangle of the square: from the edge to the middle
            y = -2 + 2 * i / (n / 2) if i < n / 2 else 0.0
            w = abs(y)
            rows.append([(w * j / 8, y, SPRING + math.sqrt(max(0.0, 4 - (w * j / 8) ** 2))) for j in range(-8, 9)])
        rows = [[(m @ np.array([*q, 1]))[:3] for q in r] for r in rows]
        k.grid(rows, "GT_Plaster", flip=True, uv=[[(q[0] + side * 1.3, q[1] + abs(q[2])) for q in r] for r in rows], shift=s)
        t = np.linspace(0, math.pi, 33)  # the arch over this side of the square, stone by stone
        for j in range(13):
            T = np.linspace(math.pi * j / 13 + .008, math.pi * (j + 1) / 13 - .008, 4)
            o = k.rng.uniform(-.008, .008)
            a = Kit("vous", side * 20 + j)
            R = 1.86 + o
            a.grid([[(-R * math.cos(q), y, SPRING + R * math.sin(q)) for q in T] for y in (-2.0, -1.79)], "GT_Blocks", flip=True)
            a.grid([[(-R * math.cos(q), -1.79, SPRING + R * math.sin(q)) for q in T], [(-2.02 * math.cos(q), -1.76, SPRING + 2.02 * math.sin(q)) for q in T]], "GT_Blocks", flip=True)
            k.join(a, m)
        r = Kit("rib", side)
        path = [(-u, -u, SPRING + math.sqrt(max(0, 4 - u * u)) - .02) for u in np.linspace(1.72, 0, 18)]
        r.tube(path, .075, "GT_Blocks", 8)
        k.join(r, m)
    b = Kit("boss")
    b.lathe([(.26, .10), (.26, .02), (.23, -.03), (.17, -.05), (.15, -.02), (.09, -.03), (.07, -.09), (.001, -.11)][::-1], "GT_Blocks", 28, wobble=lambda t, z, q: q * (1 + .07 * math.cos(6 * t)))
    k.join(b, turn(0, 0, 0, TOMB - .02))
    return k


def pillar_c():
    k = Kit("GT_PillarC")
    k.box(-.45, -.45, 0, .45, .45, .24, "GT_Dark", .025, "b")
    z = .24
    for i in range(4):
        o, h = k.rng.uniform(-.008, .008), .44
        k.box(-.36 + o, -.36, z + .003, .36 + o, .36, z + h - .003, "GT_Blocks", .03, "bt")
        z += h
    q = Kit("cap")
    for a in range(4):
        q2 = Kit("side", a)
        q2.run([(.36, z), (.385, z + .02), (.385, z + .05), *cyma(.38, z + .07, .45, z + .22), (.46, z + .24), (.46, SPRING), (.0, SPRING)], -.46, .46, "GT_Blocks", 2, False)
        k.join(q2, turn(90 * a))
    k.poly([(-.46, -.46, SPRING), (.46, -.46, SPRING), (.46, .46, SPRING), (-.46, .46, SPRING)], "GT_Rough", (0, 0, 1))
    del q
    return k


def floor_c(letter):
    k = Kit("GT_FloorC_" + letter)
    k.poly([(-2, -2, -.03), (2, -2, -.03), (2, 2, -.03), (-2, 2, -.03)], "GT_Dirt", (0, 0, 1))
    y = -2.0
    grave = letter == "B"
    while y < 1.99:
        h = min(k.rng.choice((.55, .7, .85)), 2 - y)
        if 2 - y - h < .35:
            h = 2 - y
        x = -2.0
        while x < 1.99:
            w = min(k.rng.uniform(.5, 1.1), 2 - x)
            if 2 - x - w < .3:
                w = 2 - x
            inside = grave and x + w > -1.0 and x < 1.0 and y + h > -.5 and y < .55
            if not inside and k.rng.random() < .97:
                slab(k, [(x, y), (x + w, y), (x + w, y + h), (x, y + h)], k.rng.choice(("GT_Rough", "GT_Rough", "GT_Blocks", "GT_Grey")), k.rng.uniform(-.014, .004), .014)
            x += w
        y += h
    if grave:  # somebody's stone, let into the floor
        slab(k, [(-1.0, -.42), (1.0, -.42), (1.0, .42), (-1.0, .42)], "GT_Grey", .006, .012)
        k.join(framed(1.72, .60, "GT_Dark"), turn(0, 0, 0, .008))
        n = 24
        o = [(.62 * math.cos(t), .20 * math.sin(t) * (1 if abs(math.cos(t)) < .98 else .4)) for t in np.linspace(0, 2 * math.pi, n, endpoint=False)]
        for a, b in zip(o, o[1:] + o[:1]):  # an eye, shut
            q = Kit("line")
            L = math.hypot(b[0] - a[0], b[1] - a[1])
            q.box(-.01, -.009, 0, L + .01, .009, .012, "GT_Dark", .003, "b")
            k.join(q, turn(math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])), a[0], a[1], .004))
        k.box(-.60, -.012, .004, .60, .012, .017, "GT_Dark", .004, "b")
    return k


def framed(w, d, slot):
    f = Kit("f")
    f.frame(-w / 2, -d / 2, w / 2, d / 2, [(0, 0), (.012, .010), (.03, .010), (.042, 0)], slot)
    g = Kit("g")
    g.join(f, np.array([[1, 0, 0, 0], [0, 0, 1, 0], [0, -1, 0, 0], [0, 0, 0, 1]], float))
    return g


# ---- the passages down: each metre a step of its own ----------------------------------------------------------------------------------------------
def tunnel(name, letter, broken):
    """One metre of a low vaulted way, 2 m wide and 3 high. `broken`: the stone has come off and something white is behind it."""
    k = Kit(name + letter)
    r, h, n = 1.0, 3.0, 13
    hole = [(-r, 0), (-r, .66), (-r, 1.33), (-r, 2.0)] + [(-r * math.cos(a), h - r + r * math.sin(a)) for a in np.linspace(0, math.pi, n + 1)][1:-1] + [(r, 2.0), (r, 1.33), (r, .66), (r, 0)]
    c = np.array([0, 1.7])
    P = np.array(hole)
    gone = 0
    for i in range(len(P) - 1):
        a, b = P[i], P[i + 1]
        d = b - a
        nr = np.array([-d[1], d[0]]) / np.linalg.norm(d)  # out of the passage
        nr = -nr if nr.dot((a + b) / 2 - c) < 0 else nr
        cut = [-.5, k.rng.uniform(-.2, .25), .5]
        for y0, y1 in zip(cut, cut[1:]):
            if broken and k.rng.random() < {"": .34, "_B": .52, "_C": .70}[letter]:
                gone += 1
                continue
            o, e = k.rng.uniform(-.012, .018), .014
            s = k.shift()
            f = lambda t, y, out: tuple([*(a + d * t + nr * out)[:1], y, (a + d * t + nr * out)[1]])  # noqa: E731
            t0, t1 = e / np.linalg.norm(d), 1 - e / np.linalg.norm(d)
            inn = (-nr[0], 0, -nr[1])
            face = [f(t0, y0 + e, -o), f(t1, y0 + e, -o), f(t1, y1 - e, -o), f(t0, y1 - e, -o)]
            back = [f(.003, y0 + .003, .05), f(.997, y0 + .003, .05), f(.997, y1 - .003, .05), f(.003, y1 - .003, .05)]
            slot = "GT_Rough" if broken else "GT_Blocks" if k.rng.random() < .4 else "GT_Rough"
            k.poly(face, slot, inn, s)
            mid = np.mean(face, 0)
            for q in range(4):
                w = (q + 1) % 4
                k.poly([back[q], back[w], face[w], face[q]], slot, (np.array(face[q]) + np.array(face[w])) / 2 - mid + np.array(inn) * .02, s)
                if broken:  # thick stone, so that the holes have sides
                    deep = [tuple(np.array(v) + np.array([nr[0], 0, nr[1]]) * .16) for v in (back[q], back[w])]
                    k.poly([deep[0], deep[1], back[w], back[q]], "GT_Rough", (np.array(face[q]) + np.array(face[w])) / 2 - mid, s)
    behind, out = ("GT_White", .20) if broken else ("GT_Dark", .045)
    shell = [tuple(q + (q - c) / np.linalg.norm(q - c) * out * 1.05) for q in P]
    k.grid([[(x, y, z) for x, z in shell] for y in (-.5, .5)], behind, flip=True)
    if broken:  # hairlines of light in it
        for y in (-.26, .24):
            k.grid([[(x * .998, y - .004, z * .999) for x, z in shell], [(x * .998, y + .004, z * .999) for x, z in shell]], "GT_WhiteGlow", flip=True)
    far = [tuple(q + (q - c) / np.linalg.norm(q - c) * .75) for q in P]
    near = [tuple(q) for q in P] if not broken else shell
    for y, ny in ((-.5, -1), (.5, 1)):  # the ends, seen where one step lies lower than the next
        k.grid([[(x, y, z) for x, z in near], [(x, y, z) for x, z in far]], "GT_Rough", flip=ny < 0)
    x = -r
    while x < r - .01:  # treads: they reach down behind the next one
        w = min(k.rng.uniform(.5, .85), r - x)
        if r - x - w < .3:
            w = r - x
        k.box(x + .003, -.5, -.55, x + w - .003, .5, k.rng.uniform(-.006, .004), "GT_Rough" if broken or k.rng.random() < .5 else "GT_Grey", .018, "b")
        x += w
    if broken:
        for i in range(k.rng.randrange(2, 5)):
            q = k.rng.uniform(.05, .15)
            s = k.rng.choice((-1, 1))
            c_ = Kit("bit", i)
            c_.box(-q, -q * .7, 0, q, q * .7, q * .8, "GT_Rough", q * .3, "b")
            k.join(c_, turn(k.rng.uniform(0, 360), s * k.rng.uniform(.72, .86), k.rng.uniform(-.3, .3), 0))
    return k


# ---- the stair hall --------------------------------------------------------------------------------------------------------------------------------
def stair_hall(name, side):
    """18 m wide, 26 long, seven metres down. Its frame: the middle of the threshold, the way down along +y; the tombs' door on `side` (1 = +x)."""
    k = Kit(name)
    top, low = 11.0, -DROP
    for i in range(28):  # broad steps, hollowed by feet in the middle
        y, z = 4 + .5 * i, -.25 * (i + 1)
        n, W = 24, 9.0
        s = k.shift()
        X = np.linspace(-W + 1.0, W - 1.0, n + 1)
        dip = [.028 * math.exp(-((x - .4 * math.sin(i)) / 1.7) ** 2) + .012 * math.exp(-((x + 4) / 1.1) ** 2) for x in X]
        prev = z + .25
        k.grid([[(x, y, z) for x in X], [(x, y, prev - .03 - d) for x, d in zip(X, dip)], [(x, y - .012, prev - .012 - d) for x, d in zip(X, dip)]], "GT_Pale", shift=s, flip=True)
        k.grid([[(x, y - .012, prev - .012 - d) for x, d in zip(X, dip)], [(x, y - .035, prev - d * .9) for x, d in zip(X, dip)], [(x, y - .49, prev - d * .3) for x, d in zip(X, dip)]] if i else
               [[(x, y - .012, prev - .012 - d) for x, d in zip(X, dip)], [(x, y - .035, prev - d * .9) for x, d in zip(X, dip)], [(x, y - .06, prev) for x in X]], "GT_Pale", shift=s, flip=True)
    k.grid([[(x, 17.5, low) for x in np.linspace(-8, 8, 5)], [(x, 18.05, low) for x in np.linspace(-8, 8, 5)]], "GT_Pale")
    for y0, y1, z in ((0, 3.96, 0.0), (18.0, 26.0, low)):
        y = y0
        while y < y1 - .01:
            d = min(1.32, y1 - y) if y1 - y > 1.6 else y1 - y
            for i in range(12):
                x = -9 + 1.5 * i
                slab(k, [(x, y), (x + 1.5, y), (x + 1.5, y + d), (x, y + d)], ("GT_Pale", "GT_Grey", "GT_Yellow")[(i + round(y)) % 3 if i in (0, 11) else (i + round(y / 1.3)) % 2], z)
            y += d
        k.poly([(-9, y0, z - .02), (9, y0, z - .02), (9, y1, z - .02), (-9, y1, z - .02)], "GT_Dirt", (0, 0, 1))
    for s in (-1, 1):  # the sloping cheeks, each a run of great blocks
        for i in range(14):
            y0, y1 = 4 + i, 5 + i
            z0, z1 = -.5 * i + .55, -.5 * (i + 1) + .55
            a, b = sorted((s * 8.0, s * 9.0))
            e = .02
            sh = k.shift()
            P = [(a + e, y0 + .004, z0), (b, y0 + .004, z0), (b, y1 - .004, z1), (a + e, y1 - .004, z1)] if s > 0 else [(a, y0 + .004, z0), (b - e, y0 + .004, z0), (b - e, y1 - .004, z1), (a, y1 - .004, z1)]
            k.poly(P, "GT_Pale", (0, .45, .9), sh)
            x = a if s > 0 else b
            k.poly([(x, y0 + .004, z0 - 1.2), (x, y1 - .004, z1 - 1.2), (x, y1 - .004, z1 - e), (x, y0 + .004, z0 - e)], "GT_Blocks", (-s, 0, 0), sh)
            k.poly([(x, y0 + .004, z0 - e), (x, y1 - .004, z1 - e), (x + s * e, y1 - .004, z1), (x + s * e, y0 + .004, z0)], "GT_Pale", (-s * .7, .2, .7), sh)
        for y, z in ((4.0, .55), (18.0, low + .55)):  # posts at both ends
            a, b = sorted((s * 7.9, s * 9.0))
            k.box(a, y - .5, z - (.55 if y < 5 else .55), b, y + .5, z + .55, "GT_Pale", .03, "b")
            k.box(a - .05, y - .55, z + .55, b + .05, y + .55, z + .72, "GT_Pale", .03, "")
    for s in (-1, 1):  # long walls: a base following the floor, coloured fields, flat columns
        w = Kit("long", s)
        L = 26.0
        u = (lambda y: (y - 13.0) * (1 if s < 0 else -1))
        door = side == s
        fl = lambda y: 0.0 if y < 4 else low if y > 18 else -(y - 4) * .5  # noqa: E731
        ys = np.array([0, 4, 6.8, 9.6, 12.4, 15.2, 18, 21.0, 23.0, 26])
        for a, b in zip(ys, ys[1:]):
            za, zb = fl(a) - .7, fl(b) - .7
            hole = door and a == 21.0
            zz = low + 3.0 if hole else None
            q = [(u(a), 0, zz or za), (u(b), 0, zz or zb), (u(b), 0, 4.2), (u(a), 0, 4.2)]
            w.poly(q, "GT_Blocks", (0, -1, 0))
            x0, x1 = sorted((u(a), u(b)))
            foot_z = max(fl(a), fl(b)) + .75
            if not hole and x1 - x0 > 2.5:  # fields that grow taller as the way goes down, in two storeys once there is room
                rows = [(foot_z + .55, 3.45)] if 3.45 - foot_z < 5.0 else [(foot_z + .55, foot_z + 2.6), (foot_z + 3.15, 3.45)]
                for n, (lo, hi) in enumerate(rows):
                    panel(w, x0 + .75, lo, x1 - .75, hi, ("GT_Green", "GT_Red", "GT_Purple")[(n + round(a / 2.8)) % 3], -.02)
        for y in ys[1:-1]:  # flat columns that stand on the slope
            if door and 20.0 < y < 24.0:
                continue
            z = min(fl(y - .4), fl(y + .4)) - .3
            c = u(y)
            w.run([(.0, z), (.26, z), (.26, z + 1.35), *cyma(.25, z + 1.38, .15, z + 1.55), (.15, 3.5), (.18, 3.52), *cyma(.18, 3.56, .3, 3.86), (.32, 4.0), (0, 4.02)], c - .42, c + .42, "GT_Pale", 1)
        X = np.linspace(-13, 13, 27)
        w.grid([[(x, 0, z) for x in X] for z in (4.2, 7.6, top)], "GT_Yellow")
        w.run([(0, 4.0), *cyma(.02, 4.02, .16, 4.18), (.17, 4.30), (.10, 4.32), (.10, 4.46), (0, 4.48)], -13, 13, "GT_Pale", 26, False)
        w.run([(0, 9.9), (.10, 9.92), (.10, 10.2), *cyma(.12, 10.24, .42, 10.6), (.44, 10.75), *cyma(.45, 10.78, .56, 10.96), (.56, top), (-.05, top)], -13, 13, "GT_Pale", 26, False)
        for i in range(7):
            c = -13 + (i + .5) * 26 / 7
            w.run([(.18, 4.48), (.18, 4.8), *cyma(.17, 4.82, .12, 4.92), (.12, 9.2), (.14, 9.22), *cyma(.14, 9.24, .26, 9.5), (.28, 9.9), (0, 9.92)], c + 1.45, c + 2.2 if i < 6 else 13, "GT_Pale", 1)
            panel(w, c - 1.75, 5.0, c + 1.35, 9.0, ("GT_Purple", "GT_Red", "GT_Green")[i % 3], -.02)
        if door:
            p = Kit("portal")
            portal(p, 2.0, 3.0)
            door_step(p)
            w.join(p, turn(0, u(22.0), 0, low))
        k.join(w, turn(90 if s < 0 else -90, s * 9.0, 13.0, 0))
    e = Kit("end")  # the far wall: a great blind arch with the eye in it
    X = np.linspace(-9, 9, 13)
    hole = niche_hole(7.0, low + .8, 11.0, 32)
    e.grid([[(x, 0, z) for x in X] for z in (low, low + .8)], "GT_Dark")
    holed(e, -9, low + .8, 9, top, hole, "GT_Blocks")
    sweep(e, hole, [(-.0, 0), (.0, .12), (.10, .18), (.35, .18), (.42, .26), (.62, .26), (.70, .10), (.72, 0)], "GT_Pale")
    e.grid([[(x, 0, z) for x, z in hole], [(x, .55, z) for x, z in hole]], "GT_Pale", flip=True)
    e.poly([(x, .55, z) for x, z in hole], "GT_Red", (0, -1, 0))
    d = Kit("eye")
    d.lathe([(2.1, 0), (2.1, .14), (1.98, .22), (1.78, .22), (1.70, .12), (1.62, .10)], "GT_Pale", 72)
    d.lathe([(1.62, .10), (1.3, .10), (1.26, .16), (1.02, .16), (.98, .08), (.62, .08), (.58, .16), (.001, .24)], "GT_Bronze", 72, wobble=lambda t, z, q: q * (1 + .012 * math.cos(48 * t) * (q > 1)))
    e.join(d, lying(0, .55, 0.6))
    for i in range(3):
        panel(e, -2.9 + 2.0 * i, low + 1.1, -1.1 + 2.0 * i, low + 3.6, "GT_Green", .52)
    k.join(e, turn(0, 0, 26.0, 0))
    b = Kit("back")  # the wall one comes in through
    hole = niche_hole(6.0, 0, 11.0 - .02, 32)
    holed(b, -9, 0, 9, top, hole, "GT_Blocks")
    sweep(b, hole, [(0, 0), (0, .12), (.08, .16), (.30, .16), (.36, .24), (.56, .24), (.62, 0)], "GT_Pale")
    b.poly([(-9, 0, -.02), (-3, 0, -.02), (-3, 0, .02), (-9, 0, .02)], "GT_Dark", (0, -1, 0))
    k.join(b, turn(180))
    return k


def stair_roof():
    """A flat coffered roof with three round holes choked by roots and earth."""
    k = Kit("GT_StairHallRoof")
    c = flat_ceiling("c", 18, 26, 6, 9)
    k.join(c, turn(0, 0, 13, 11.0))
    return k


PIECES = {
    "GT_WallM_Plain": m_plain, "GT_WallM_Niche": m_niche, "GT_WallM_Shelf": m_shelf, "GT_WallM_Door": m_door, "GT_CeilM": lambda: flat_ceiling("GT_CeilM", 4, 4, 2, 2),
    "GT_Floor4_A": lambda: floor4("A", "GT_Yellow", "GT_Dark"), "GT_Floor4_B": lambda: floor4("B", "GT_Yellow", "GT_Grey"),
    "GT_WallC_Plain": c_plain, "GT_WallC_Loculi": lambda: c_loculi(""), "GT_WallC_Loculi_B": lambda: c_loculi("_B"), "GT_WallC_Loculi_C": lambda: c_loculi("_C"), "GT_WallC_Door": c_door,
    "GT_Groin": groin, "GT_PillarC": pillar_c, "GT_FloorC_A": lambda: floor_c("A"), "GT_FloorC_B": lambda: floor_c("B"),
    "GT_StairHall_E": lambda: stair_hall("GT_StairHall_E", 1), "GT_StairHall_W": lambda: stair_hall("GT_StairHall_W", -1), "GT_StairHallRoof": stair_roof,
    **{f"GT_{n}2{x}": (lambda n=n, x=x: tunnel(f"GT_{n}2", x, n == "Break")) for n in ("Low", "Break") for x in ("", "_B", "_C")},
}
