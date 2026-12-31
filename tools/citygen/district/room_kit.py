"""Rooms one can go into (RM_*) and the five open shopfronts that lead there (docs/design/city-rooms.md).

What stands along a wall has its back at y = 0 and reaches 0.45 m towards -Y, 3 m wide; a counter stands on y = 0, staff at +Y; tables and
couches stand round the origin, seats at x = +-1.15 where the rule puts a guest. Floors and ceilings are 3 x 3 m, walls 3 x 3.2 m; the rule
stretches them to the room. What stands in a room gets no rain: kit.py leaves the streaks out. Goods get their dye from the corner colours over a scanned surface, so a box is card and a bolt of cloth is cloth.
"""
import math
import random

import detail
import kit
from core_kit import TAU, arcade, panel, run
from kit import Mesh
from palace_kit import box_hull, colonnade
from stacks_kit import under
from works_kit import shed_door

CARD = [(.62, .5, .36), (.7, .62, .5), (.55, .16, .1), (.72, .5, .16), (.2, .34, .3), (.2, .28, .42), (.8, .76, .68), (.4, .28, .2), (.5, .3, .34)]
DYE = [(.62, .1, .07), (.75, .46, .1), (.1, .28, .22), (.1, .18, .36), (.72, .66, .54), (.36, .2, .12), (.34, .1, .11), (.3, .36, .2), (.16, .15, .16)]
GLASSES = [(.12, .2, .08), (.25, .1, .03), (.4, .42, .4), (.5, .3, .08), (.3, .04, .03), (.06, .12, .16)]


def fine(n):
    """How many of n small things this distance still shows."""
    return (n, n * 2 // 3, n // 4, 0)[detail.LOD]


def painted(m, col, make):
    """Whatever make() adds takes this colour."""
    k = len(m.c)
    make()
    for i in range(k, len(m.c)):
        m.c[i] = col


def shut(m, *boxes):
    m.hulls = [box_hull(*b) for b in boxes]
    return m


# ---- the shell of a room ---------------------------------------------------------------------------------------------------

def floor(style):
    m = Mesh()
    if style == "old":
        m.box(-1.5, 1.5, -1.5, 1.5, -.02, .02, "TILEFLOOR")
        if detail.LOD < 2:  # a gully down the middle, for the mop
            m.box(-1.5, 1.5, -.05, .05, .019, .023, "VN_STEEL", skip="-z")
    else:
        m.box(-1.5, 1.5, -1.5, 1.5, -.02, .016, "VN_BONE")
        n = 3 if detail.LOD < 2 else 1
        for i in range(n):
            for j in range(n):
                a, b, w = -1.5 + 3 * i / n, -1.5 + 3 * j / n, 3 / n
                s = .92 + .06 * ((i * 2 + j) % 3)
                painted(m, (s, s, s * .98), lambda: detail.bevel_box(m, a + .012, a + w - .012, b + .012, b + w - .012, .0, .026, "RM_FLOOR", .004))
    m.hulls = []
    return m


def ceiling(style, lamp):
    m = Mesh()
    m.hulls = []
    if style == "old":
        m.box(-1.5, 1.5, -1.5, 1.5, 0, .05, "RM_PLASTER")
        for x in (-1.0, 0.0, 1.0):  # joists
            m.box(x - .05, x + .05, -1.5, 1.5, -.13, 0, "RM_WOOD", skip="+z")
        if detail.LOD < 2:
            m.tube([(-1.5, .62, -.17), (1.5, .62, -.17)], .022, "VN_STEEL", 8)
            m.tube([(-1.5, .7, -.16), (1.5, .7, -.16)], .012, "CABLE", 6)
            for x in (-1.0, 0.0, 1.0):
                m.box(x - .02, x + .02, .57, .74, -.2, -.125, "VN_STEEL")
        if lamp:
            for y in (-.66, .66):
                m.tube([(y, 0, -.13), (y, 0, -.42)], .006, "CABLE", 4)
            run(m, -.82, .82, [(.12, -.44), (.05, -.38), (-.05, -.38), (-.12, -.44), (-.115, -.445), (-.05, -.392), (.05, -.392), (.115, -.445), (.12, -.44)], "SHADE")
            for y in (-.045, .045):
                m.tube([(-.72, y, -.43), (.72, y, -.43)], .016, "TUBEGLASS", 10)
                for x in (-.75, .75):
                    m.box(x - .03, x + .03, y - .02, y + .02, -.45, -.39, "VN_STEEL")
        return m
    m.box(-1.5, 1.5, -1.5, 1.5, .02, .07, "RM_PAINT")
    for a, b, c, d in ((-1.5, 1.5, -1.5, -1.2), (-1.5, 1.5, 1.2, 1.5), (-1.5, -1.2, -1.2, 1.2), (1.2, 1.5, -1.2, 1.2)):  # a coffer
        m.box(a, b, c, d, -.14, .03, "RM_PAINT", skip="+z")
    for s, mat, z in ((1.2, "VN_GOLD", -.13), (1.12, "RM_PAINT", -.05)):
        for a, b, c, d in ((-s, s, -s, -s + .05), (-s, s, s - .05, s), (-s, -s + .05, -s + .05, s - .05), (s - .05, s, -s + .05, s - .05)):
            m.box(a, b, c, d, z, z + .06, mat)
    if lamp:  # a bronze bowl on a rod, its glass below
        m.tube([(0, 0, .02), (0, 0, -.5)], .012, "BRONZE", 8)
        detail.turned(m, 0, 0, 0, [(.0, -.02), (.08, -.02), (.09, .02)], "BRONZE", 20)
        detail.turned(m, 0, 0, -.68, [(.3, .1), (.31, .115), (.29, .14), (.16, .2), (.03, .23), (.0, .24)], "BRONZE", 28)
        detail.turned(m, 0, 0, -.72, [(.0, 0), (.12, .012), (.21, .05), (.275, .12), (.28, .15)], "LAMPGLASS", 28)
        detail.ring(m, 0, 0, -.575, .3, .012, "VN_GOLD", 32, 6)
    return m


def wall(style, leaf):
    """One bay of wall; leaf: with the staff's door in it."""
    m = Mesh()
    m.hulls = [box_hull(-1.5, 1.5, -.03, .1, 3.2)]
    gap = (-.62, .52) if leaf else (0, 0)
    parts = [(-1.5, gap[0]), (gap[1], 1.5)] if leaf else [(-1.5, 1.5)]
    m.box(-1.5, 1.5, 0, .1, 0, 3.2, "RM_PLASTER" if style == "old" else "RM_PAINT")
    for a, b in parts:
        if style == "old":  # boards to the hip, a rail, a skirting that has met the mop
            n = max(1, round((b - a) / (.15 if detail.LOD == 0 else .3 if detail.LOD == 1 else 3)))
            for i in range(n):
                s = .86 + .05 * ((i * 5 + round(a * 7)) % 4)
                painted(m, (s, s, s), lambda: m.box(a + (b - a) * i / n + .004, a + (b - a) * (i + 1) / n - .004, -.018, 0, .12, 1.12, "PAINTWOOD", skip="+y"))
            m.box(a, b, -.03, 0, 0, .13, "VN_DARKM")
            run(m, a, b, [(0, 1.17), (-.03, 1.17), (-.045, 1.155), (-.045, 1.135), (-.022, 1.11), (0, 1.11)], "RM_WOOD")
        else:
            n = max(1, round((b - a) / 1.0))
            m.box(a, b, -.012, 0, .14, 1.06, "RM_WOOD", col=(.42, .34, .3), skip="+y")
            for i in range(n):
                q0, q1 = a + (b - a) * i / n + .07, a + (b - a) * (i + 1) / n - .07
                if q1 - q0 > .15:
                    detail.sweep(m, [(q0, .24), (q1, .24), (q1, .96), (q0, .96)], [(0, 0), (.012, .022), (.035, .022), (.05, 0)], -.012, "RM_WOOD", (.5, .4, .35))
            detail.bevel_box(m, a, b, -.035, 0, 0, .15, "VN_BONE", .008)
            run(m, a, b, [(0, 1.13), (-.035, 1.13), (-.045, 1.115), (-.03, 1.08), (-.012, 1.05), (0, 1.05)], "VN_GOLD")
    if style == "old":
        if detail.LOD < 2:  # wires on the plaster, a switch
            x = .95
            m.tube([(x, -.018, 3.2), (x, -.018, 1.5)], .011, "VN_STEEL", 6)
            for z in (1.9, 2.7):
                m.box(x - .025, x + .025, -.032, 0, z, z + .02, "VN_STEEL")
            detail.bevel_box(m, x - .045, x + .045, -.05, 0, 1.36, 1.5, "VN_GREY", .008)
            m.box(x - .012, x + .012, -.062, -.05, 1.42, 1.46, "VN_DARKM")
        m.box(-1.5, 1.5, -.03, 0, 3.08, 3.2, "RM_WOOD", skip="+y")
    else:
        run(m, -1.5, 1.5, [(0, 3.2), (-.13, 3.2), (-.13, 3.16), (-.1, 3.13), (-.05, 3.08), (-.035, 3.02), (0, 3.02)], "RM_PAINT")
        m.box(-1.5, 1.5, -.012, 0, 2.93, 2.955, "VN_GOLD", skip="+y")
        if detail.LOD < 3 and not leaf:  # a framed field over the panelling
            detail.sweep(m, [(-1.25, 1.35), (1.25, 1.35), (1.25, 2.75), (-1.25, 2.75)], [(0, 0), (.01, .02), (.03, .02), (.04, 0)], 0, "RM_PAINT", (.93, .92, .9))
    if leaf:
        a, b = gap[0] + .1, gap[1] - .1
        mat, trim = ("PAINTWOOD", "RM_WOOD") if style == "old" else ("RM_WOOD", "VN_GOLD")
        col = (.75, .8, .8) if style == "old" else (.45, .36, .32)
        detail.sweep(m, [(a, 0), (b, 0), (b, 2.12), (a, 2.12)], [(0, .012), (0, .045), (.03, .05), (.09, .035), (.1, 0)], 0, "RM_WOOD", (.8, .8, .8) if style == "old" else (.5, .4, .35))
        m.box(a, b, -.014, 0, .01, 2.12, mat, col, skip="+y")
        for z0, z1 in ((.18, .95), (1.1, 1.98)):
            detail.sweep(m, [(a + .12, z0), (b - .12, z0), (b - .12, z1), (a + .12, z1)], [(0, 0), (.01, .016), (.03, .016), (.045, 0)], -.014, mat, col)
        m.box(b - .075, b - .035, -.022, -.014, .9, 1.12, "RAILBRASS")
        m.tube([(b - .055, -.02, 1.03), (b - .055, -.065, 1.03), (b - .17, -.07, 1.03)], .011, "RAILBRASS", 8)
        for z in (.3, 1.8):
            m.box(a - .008, a + .016, -.026, -.012, z, z + .1, "VN_STEEL")
        m.box(a + .08, b - .08, -.018, -.013, .02, .16, "VN_STEEL")
    return m


# ---- things on shelves -----------------------------------------------------------------------------------------------------

def carton(m, r, x, y, z, w, d, h):
    """A box of something: card with a printed band and a lid that doesn't quite shut."""
    col = r.choice(CARD)
    painted(m, col, lambda: detail.bevel_box(m, x, x + w, y - d, y, z, z + h, "VN_PAPER", .004))
    if detail.LOD == 0:
        pale = tuple(min(1, c * .4 + .5) for c in col)
        a = z + h * r.uniform(.2, .5)
        painted(m, pale, lambda: m.box(x + w * .1, x + w * .9, y - d - .0015, y - d, a, a + h * .28, "VN_PAPER", skip="+y"))
        painted(m, r.choice(DYE), lambda: m.box(x + w * .2, x + w * .62, y - d - .0025, y - d - .001, a + h * .08, a + h * .17, "VN_PAPER", skip="+y"))


def curved_label(m, r, x, y, s, z0, z1, ink):
    """A printed label on the front of something round: paper, a frame, a mark and lines of print."""
    def patch(a, b, c, d, out, col):
        painted(m, col, lambda: m.grid(lambda u, v: (x + (s + out) * math.sin(a + (b - a) * u), y - (s + out) * math.cos(a + (b - a) * u), c + (d - c) * v), 5, 1, "VN_PAPER"))
    turn, h = r.uniform(-.5, .5), z1 - z0
    patch(turn - .75, turn + .75, z0, z1, .0008, (.62, .56, .43))
    patch(turn - .68, turn + .68, z1 - h * .3, z1 - h * .07, .0014, ink)
    patch(turn - .2, turn + .2, z0 + h * .34, z1 - h * .38, .0014, ink)
    for k, wide in enumerate((.5, .36)):
        patch(turn - wide, turn + wide, z0 + h * (.18 - .1 * k), z0 + h * (.23 - .1 * k), .0014, (.12, .1, .08))


def jar(m, r, x, y, z, s, h):
    """A pot with a cloth or tin lid."""
    col = [.62 * c for c in r.choice(DYE + CARD)]
    painted(m, col, lambda: detail.turned(m, x, y, z, [(s * .7, 0), (s * .95, h * .12), (s, h * .45), (s * .9, h * .7), (s * .6, h * .82)], "VN_ENAMEL", 14))
    if detail.LOD == 0:  # glaze that ran thicker at the shoulder, the bare clay foot
        painted(m, [.5 * c for c in col], lambda: detail.turned(m, x, y, z, [(s * 1.012, h * .5), (s * .912, h * .7), (s * .612, h * .81)], "VN_ENAMEL", 14))
        painted(m, (.32, .2, .12), lambda: detail.turned(m, x, y, z, [(s * .715, .0), (s * .87, h * .07)], "RM_PLASTER", 14))
    detail.turned(m, x, y, z + h * .8, [(s * .68, 0), (s * .7, h * .04), (s * .66, h * .16), (0, h * .19)], "VN_STEEL" if r.random() < .5 else "RAILBRASS", 14)


def bottle(m, r, x, y, z, s=.038, h=.31):
    col = r.choice(GLASSES)
    painted(m, col, lambda: detail.turned(m, x, y, z, [(s * .9, 0), (s, h * .04), (s, h * .52), (s * .8, h * .64), (s * .36, h * .74), (s * .34, h * .93), (s * .44, h * .94), (s * .44, h), (0, h)], "GOODS", 12))
    if detail.LOD == 0:  # a paper label
        k = r.uniform(.75, 1)
        painted(m, (k, k * .93, k * .8), lambda: detail.turned(m, x, y, z, [(s * 1.02, h * .16), (s * 1.02, h * .42)], "VN_PAPER", 12))


def folded(m, r, x, y, z, w, n):
    """A pile of folded cloth."""
    for i in range(n):
        h = r.uniform(.035, .06)
        q = r.uniform(-.015, .015)
        painted(m, r.choice(DYE), lambda: detail.bevel_box(m, x + q, x + w + q, y - .32, y - .02, z, z + h - .004, "VN_SACK", .012))
        z += h


def bay_of_shelves(m, levels, mat="RM_WOOD", y=-.42, z0=.12, col=(.8, .74, .68)):
    """The carcass: sides, back, boards."""
    for x in (-1.5, -.5, .5, 1.46):
        m.box(x, x + .04, y, 0, 0, levels[-1] + .5, mat, col)
    m.box(-1.5, 1.5, -.02, 0, z0, levels[-1] + .5, mat, tuple(c * .8 for c in col), skip="+y")
    for z in levels:
        m.box(-1.5, 1.5, y - .012, -.02, z - .032, z, mat, col, skip="+y")
        if detail.LOD == 0:  # the price rail
            m.box(-1.46, 1.46, y - .018, y - .012, z - .03, z - .004, "VN_STEEL")
    m.box(-1.5, 1.5, y + .04, 0, 0, z0, "VN_DARKM", skip="+y")
    detail.bevel_box(m, -1.5, 1.5, y - .03, 0, levels[-1] + .5, levels[-1] + .56, mat, .01, col)


def shelves(seed):
    r = random.Random(1200 + seed)
    m = Mesh()
    levels = (.14, .56, .98, 1.4, 1.82)
    bay_of_shelves(m, levels)
    for i, z in enumerate(levels):
        for b in range(3):
            x, end = -1.44 + b, -.52 + b
            kind = r.choice(("carton", "carton", "jar", "tin", "cloth") if seed != 2 else ("carton", "tin", "tin", "jar"))
            if r.random() < .06:
                continue
            while x < end - .1 and detail.LOD < 3:
                step = 1 if detail.LOD < 2 else 1.9
                if kind == "carton":
                    w, h, k = r.uniform(.1, .26), r.uniform(.12, .34), r.randint(1, 2)
                    w = min(w, end - x)
                    for q in range(k):
                        if (q + 1) * h < .36:
                            carton(m, r, x, -.05 - r.uniform(0, .05), z + q * h, w * .95, .3, h * .97)
                    x += w * step
                elif kind == "cloth":
                    folded(m, r, x, -.04, z, .28, r.randint(3, 6))
                    x += .32 * step
                else:
                    s = r.uniform(.045, .075)
                    h = s * r.uniform(2.2, 3.4)
                    for y in ((-.33, -.17) if detail.LOD == 0 else (-.33,)):
                        if r.random() < .9:
                            if kind == "jar":
                                jar(m, r, x + s, y, z, s, h)
                            else:
                                c = [.55 * q for q in r.choice(DYE)]
                                painted(m, c, lambda: detail.turned(m, x + s, y, z, [(s, .012), (s, h - .012)], "VN_PAPER", 14))
                                if detail.LOD == 0:
                                    curved_label(m, r, x + s, y, s, z + h * .14, z + h * .86, [.55 * q for q in r.choice(DYE)])
                                for q in (0, h - .012):  # the tin itself shows at both rims and on top
                                    detail.turned(m, x + s, y, z + q, [(s * .99, 0), (s * 1.03, .003), (s * 1.03, .009), (s * .97, .012), (s * .95, .008), (0, .008)], "RM_STEEL", 14)
                    x += s * 2.15 * step
    if detail.LOD < 2:  # what doesn't fit goes on top
        for x in (-1.2, .1, .9):
            carton(m, r, x + r.uniform(-.1, .1), -.05, 2.38, r.uniform(.35, .5), .33, r.uniform(.2, .32))
    return shut(m, (-1.5, 1.5, -.45, 0, 2.5))


def back_bar():
    r = random.Random(1220)
    m = Mesh()
    detail.bevel_box(m, -1.5, 1.5, -.45, 0, 0, .9, "RM_WOOD", .012, (.42, .32, .27))
    detail.bevel_box(m, -1.5, 1.5, -.48, 0, .9, .945, "VN_BONE", .01, (.5, .48, .46))
    for i in range(5):  # doors below
        a, b = -1.44 + .58 * i, -.9 + .58 * i
        detail.sweep(m, [(a, .12), (b, .12), (b, .82), (a, .82)], [(0, 0), (.012, .02), (.04, .02), (.055, 0)], -.45, "RM_WOOD", (.55, .42, .35))
        m.ball(b - .09, -.48, .5, .014, .014, .014, "RAILBRASS", 8, 6)
    m.box(-1.36, 1.36, -.02, 0, .945, 2.55, "VN_MIRROR", skip="+y")
    for x in (-1.5, -.06, 1.38):
        detail.bevel_box(m, x, x + .12, -.3, 0, .945, 2.6, "RM_WOOD", .012, (.42, .32, .27))
        m.box(x + .02, x + .1, -.306, -.3, 1.1, 2.45, "RAILBRASS", skip="+y")
    run(m, -1.5, 1.5, [(0, 2.8), (-.36, 2.8), (-.38, 2.77), (-.34, 2.7), (-.31, 2.62), (0, 2.6)], "RM_WOOD", True, (.42, .32, .27))
    m.box(-1.36, 1.36, -.29, -.26, 2.57, 2.6, "TUBEGLASS")
    for lvl, z in enumerate((.945, 1.42, 1.86)):
        if lvl:
            m.box(-1.38, 1.38, -.26, -.02, z - .022, z, "VN_ROOFGLASS")
            m.box(-1.38, 1.38, -.268, -.26, z - .024, z + .002, "RAILBRASS")
        for row, y in enumerate((-.07, -.17)):
            x = -1.33
            while x < 1.33 and detail.LOD < 3:
                if not -.1 < x < .1 and r.random() < .93:
                    s = r.uniform(.03, .045)
                    bottle(m, r, x, y, z, s, r.uniform(.24, .34) if r.random() < .8 else .19)
                x += r.uniform(.082, .115) * (1, 1.2, 2.6, 1)[detail.LOD]
    for i in range(fine(6)):  # clean glasses upside down on a cloth
        detail.turned(m, .55 + .095 * i, -.33, .947, [(.036, 0), (.036, .004), (.03, .1), (0, .1)], "VN_ROOFGLASS", 12)
    return shut(m, (-1.5, 1.5, -.48, 0, 2.8))


def cook_line():
    r = random.Random(1230)
    m = Mesh()
    detail.bevel_box(m, -1.5, 1.5, -.45, 0, .1, .86, "RM_STEEL", .01)
    m.box(-1.46, 1.46, -.4, 0, 0, .1, "VN_DARKM", skip="+y")
    detail.bevel_box(m, -1.5, 1.5, -.48, 0, .86, .9, "RM_STEEL", .008)
    m.box(-1.5, 1.5, -.03, 0, .9, 1.7, "HG_POOLTILE", (1.7, .82, .74), skip="+y")
    for i in range(3):  # oven doors and their taps
        a = -1.42 + .97 * i
        detail.sweep(m, [(a, .2), (a + .86, .2), (a + .86, .7), (a, .7)], [(0, 0), (.01, .02), (.05, .02), (.06, 0)], -.45, "RM_STEEL")
        m.tube([(a + .1, -.47, .66), (a + .1, -.51, .66), (a + .76, -.51, .66), (a + .76, -.47, .66)], .011, "RAILBRASS", 8)
        for k in range(fine(3)):
            detail.turned(m, a + .2 + .23 * k, -.48, .78, [(.03, 0), (.028, .03), (0, .034)], "VN_DARKM", 12, "y")
    for x in (-1.1, -.55, 0.0):  # rings, two of them burning
        detail.ring(m, x, -.24, .912, .13, .012, "IRON", 20, 6)
        for k in range(4):
            c, s = math.cos(TAU * (k + .5) / 4), math.sin(TAU * (k + .5) / 4)
            m.bar((x + .05 * c, -.24 + .05 * s, .925), (x + .17 * c, -.24 + .17 * s, .925), .009, "IRON")
    pot = lambda x, s, h, mat: (detail.turned(m, x, -.24, .935, [(0, 0), (s * .9, 0), (s, .02), (s, h), (s * 1.04, h + .006), (s * .97, h + .006), (s * .95, h - .02), (0, h - .03)], mat, 24),
                                [m.tube([(x + q * s, -.27, .935 + h * .8), (x + q * (s + .05), -.27, .935 + h * .82), (x + q * (s + .05), -.21, .935 + h * .82), (x + q * s, -.21, .935 + h * .8)], .008, "RM_STEEL", 6) for q in (-1, 1)])
    pot(-1.1, .16, .26, "RM_STEEL")
    pot(-.55, .14, .2, "VN_COPPER")
    detail.turned(m, 0, -.24, .935, [(0, 0), (.08, .005), (.17, .06), (.19, .09), (.175, .09), (.07, .02), (0, .015)], "IRON", 24)
    m.tube([(.17, -.3, 1.0), (.3, -.42, 1.06), (.36, -.46, 1.075)], .013, "RM_WOOD", 8)
    detail.bevel_box(m, .42, .98, -.4, -.08, .9, .935, "RM_WOOD", .008, (1.15, 1.05, .9))  # board, knife, greens
    m.box(.5, .74, -.2, -.165, .936, .94, "RM_STEEL")
    m.tube([(.74, -.182, .942), (.86, -.182, .945)], .012, "RM_WOOD", 6)
    for k in range(fine(12)):
        painted(m, r.choice([(.18, .3, .06), (.5, .12, .05), (.6, .35, .08)]), lambda: m.ball(.55 + r.uniform(0, .35), -.32 + r.uniform(-.05, .05), .955, .03, .022, .02, "GOODS", 8, 5))
    for k in range(fine(9)):  # bowls in a stack
        painted(m, (.78, .8, .8), lambda: detail.turned(m, 1.24, -.22, .9 + .022 * k, [(.045, 0), (.05, .01), (.1, .055), (.096, .056), (.04, .016), (0, .015)], "VN_ENAMEL", 16))
    # The hood, and what hangs from its rail.
    h = [(-1.45, -.46, 1.95), (.45, -.46, 1.95), (.45, 0, 1.95), (-1.45, 0, 1.95)]
    t = [(-1.0, -.3, 2.5), (0, -.3, 2.5), (0, 0, 2.5), (-1.0, 0, 2.5)]
    m.box(-1.45, .45, -.46, 0, 1.87, 1.95, "RM_STEEL")
    for k in range(4):
        m.face([h[k], h[(k + 1) % 4], t[(k + 1) % 4], t[k]], "RM_STEEL")
    m.box(-1.0, 0, -.3, 0, 2.5, 3.15, "RM_STEEL")
    m.tube([(.5, -.1, 1.75), (1.45, -.1, 1.75)], .01, "RAILBRASS", 8)
    for k in range(fine(5)):
        x, l = .6 + .19 * k, .22 + .06 * (k % 3)
        m.tube([(x, -.11, 1.76), (x, -.13, 1.72), (x, -.12, 1.74 - l)], .006, "RM_STEEL", 6)
        detail.turned(m, x, -.12, 1.66 - l, [(0, .0), (.045, .02), (.05, .06), (.044, .06), (0, .012)] if k % 2 else [(0, 0), (.04, .006), (.04, .012), (0, .014)], "RM_STEEL", 14)
    m.box(.5, 1.5, -.3, 0, 1.98, 2.01, "RM_STEEL")
    for k in range(fine(7)):
        jar(m, r, .6 + .135 * k, -.15, 2.01, .055, .18)
    return shut(m, (-1.5, 1.5, -.48, 0, 2.5))


def clinic_wall():
    r = random.Random(1240)
    m = Mesh()
    white = (.96, .97, .95)
    detail.bevel_box(m, -1.5, 1.5, -.45, 0, .1, .88, "VN_ENAMEL", .012, white)
    m.box(-1.46, 1.46, -.4, 0, 0, .1, "VN_DARKM", skip="+y")
    detail.bevel_box(m, -1.5, 1.5, -.48, 0, .88, .915, "RM_STEEL", .008)
    for i in range(6):
        for z0, z1 in ((.14, .5), (.52, .84)) if i % 2 else ((.14, .84),):
            a = -1.48 + .495 * i
            detail.bevel_box(m, a, a + .48, -.466, -.45, z0, z1, "VN_ENAMEL", .006, (.8, .88, .86))
            m.tube([(a + .16, -.466, z1 - .05), (a + .16, -.49, z1 - .05), (a + .32, -.49, z1 - .05), (a + .32, -.466, z1 - .05)], .006, "RM_STEEL", 6)
    m.box(-1.5, 1.5, -.02, 0, .915, 1.5, "HG_POOLTILE", (2.4, 1.12, 1.05), skip="+y")
    # Sink: a basin let in, a swan-neck tap.
    m.box(-1.2, -.7, -.4, -.1, .9155, .919, "RM_STEEL", skip="-z")
    m.box(-1.16, -.74, -.37, -.13, .9195, .9205, "VN_DARKM", skip="-z")
    m.tube([(-.95, -.08, .92), (-.95, -.08, 1.2), (-.95, -.1, 1.25), (-.95, -.16, 1.27), (-.95, -.22, 1.25), (-.95, -.235, 1.19)], .012, "RM_STEEL", 10)
    for s in (-1, 1):
        detail.turned(m, -.95 + .09 * s, -.08, .92, [(.012, 0), (.012, .05), (.03, .055), (.03, .07), (0, .075)], "RM_STEEL", 10)
    # Wall cupboards, bottles and packs in them, a lit strip under them.
    for a in (-1.5, -.5, .5):
        for q in ((a, a + .03), (a + .97, a + 1.0)):
            m.box(*q, -.3, 0, 1.55, 2.45, "VN_ENAMEL", white)
        for z in (1.55, 1.98, 2.42):
            m.box(a, a + 1.0, -.3, 0, z, z + .03, "VN_ENAMEL", white)
        m.box(a + .03, a + .97, -.012, 0, 1.58, 2.42, "VN_ENAMEL", (.7, .74, .73), skip="+y")
        for z in (1.58, 2.01):
            x = a + .09
            while x < a + .92 and detail.LOD < 3:
                if r.random() < .5:
                    bottle(m, r, x, -.13, z, r.uniform(.03, .042), r.uniform(.16, .26))
                    x += .1
                else:
                    painted(m, r.choice(((.85, .86, .82), (.7, .2, .15), (.3, .5, .5))), lambda: detail.bevel_box(m, x - .04, x + .07, -.2, -.05, z, z + r.uniform(.08, .2), "VN_PAPER", .004))
                    x += .15
                if detail.LOD == 2:
                    x += .16
        for x in (a + .03, a + .94):  # the doors slid behind the frame
            m.box(x, x + .03, -.306, -.29, 1.58, 2.42, "RM_STEEL")
    m.box(-1.4, 1.4, -.27, -.23, 1.525, 1.55, "TUBEGLASS")
    # On the top: trays, a steriliser with a gauge, folded towels.
    detail.bevel_box(m, .05, .5, -.38, -.1, .915, 1.16, "RM_STEEL", .02)
    detail.turned(m, .28, -.38, 1.05, [(.05, 0), (.05, .02), (.042, .024), (0, .024)], "VN_ENAMEL", 18, "y")
    detail.bevel_box(m, .7, 1.08, -.36, -.12, .915, .935, "RM_STEEL", .006)
    for k in range(fine(6)):
        m.tube([(.75 + .05 * k, -.33, .94), (.75 + .05 * k, -.17, .942)], .005, "RM_STEEL", 6)
    for k in range(3):
        detail.bevel_box(m, 1.16, 1.44, -.36, -.1, .916 + .05 * k, .963 + .05 * k, "VN_SACK", .015, (.9, .9, .86))
    return shut(m, (-1.5, 1.5, -.48, 0, 2.45))


def cloth_wall():
    """Bolts of cloth on slanted boards, a rail of finished things below."""
    r = random.Random(1250)
    m = Mesh()
    for x in (-1.5, -.02, 1.46):
        m.box(x, x + .04, -.44, 0, 0, 2.7, "RM_WOOD", (.8, .74, .68))
    m.box(-1.5, 1.5, -.02, 0, .1, 2.7, "RM_WOOD", (.62, .56, .5), skip="+y")
    detail.bevel_box(m, -1.5, 1.5, -.47, 0, 2.7, 2.76, "RM_WOOD", .01, (.8, .74, .68))
    m.box(-1.46, 1.46, -.4, -.02, .06, .1, "RM_WOOD", (.8, .74, .68))
    for lvl in range(4):
        z = 1.45 + .32 * lvl
        m.box(-1.46, 1.46, -.42, -.02, z - .03, z, "RM_WOOD", (.8, .74, .68), skip="+y")
        for a in (-1.44, .04):
            x = a + .1
            while x < a + 1.36 and detail.LOD < 3:
                s = r.uniform(.062, .09)
                d = r.choice(DYE)
                painted(m, d, lambda: detail.turned(m, x, -.44 - r.uniform(0, .03), z + s, [(.02, -.4), (s, -.4), (s, -.002), (s * .97, 0), (s * .8, 0), (s * .78, -.006), (s * .5, -.006), (s * .48, 0), (.02, 0)], "VN_SACK", 16, "y"))
                painted(m, (.7, .6, .45), lambda: detail.turned(m, x, -.44, z + s, [(.02, -.02), (.02, .015), (.014, .015), (.014, -.02)], "VN_PAPER", 10, "y"))
                x += s * 2.1 * (1 if detail.LOD < 2 else 1.6)
    for a in (-1.46, .02):
        m.tube([(a, -.24, 1.32), (a + 1.44, -.24, 1.32)], .014, "RAILBRASS", 8)
        n = (15, 9, 4, 2)[detail.LOD]
        for k in range(n):  # shirts and coats edge on, sleeves hanging
            x, long, w = a + .1 + 1.24 * k / max(1, n - 1), r.uniform(.6, 1.05), r.uniform(.17, .2)
            col, q = r.choice(DYE), r.uniform(0, 6)
            m.tube([(x, -.24, 1.335), (x, -.24, 1.29)], .004, "RM_STEEL", 4)
            shape = [(.03, 0), (.6, -.05), (.95, -.1), (1.0, -.3), (.86, -.62), (.95, -1)]
            for flip in (-1, 1):
                def at(u, v, flip=flip):
                    f = v * 5
                    i = min(4, int(f))
                    f -= i
                    half = w * (shape[i][0] * (1 - f) + shape[i + 1][0] * f)
                    z = shape[i][1] * (1 - f) + shape[i + 1][1] * f
                    t = 2 * u - 1
                    return x + flip * (.02 * (1 - t * t) + .012 * math.sin(9 * t + q) * v), -.24 + half * t * -flip, 1.29 + z * long
                m.grid(at, (8, 5, 2, 1)[detail.LOD], 5, "VN_SACK", col)
    return shut(m, (-1.5, 1.5, -.48, 0, 2.7))


def crates():
    """The other half of a shop's wall: sacks, crates of roots and fruit, brooms and pans on hooks."""
    r = random.Random(1260)
    m = Mesh()
    for i in range(3):
        a = -1.46 + .99 * i
        for k in range(2):
            y0, z = -.47 + .06 * k, .4 * k
            for s in range(3):  # slats
                m.box(a, a + .92, y0, y0 + .014, z + .02 + .12 * s, z + .12 + .12 * s, "PLANKS", (1.3, 1.25, 1.15))
            for x in (a, a + .905):
                m.box(x, x + .015, y0, -.02, z + .02, z + .36, "PLANKS", (1.3, 1.25, 1.15))
            m.box(a, a + .92, y0, -.02, z, z + .02, "PLANKS")
            for x in (a + .02, a + .86):
                m.box(x, x + .04, y0 + .014, y0 + .05, z + .02, z + .37, "PLANKS")
        m.box(a + .02, a + .9, -.4, -.03, .66, .67, "VN_SACK")
        dye = [(.62, .3, .06), (.24, .34, .07), (.5, .07, .04)][i]
        for k in range(fine(46)):
            c = tuple(q * r.uniform(.75, 1.15) for q in dye)
            s = r.uniform(.035, .05)
            painted(m, c, lambda: m.ball(a + r.uniform(.07, .85), r.uniform(-.36, -.08), .69 + r.uniform(0, .07), s, s, s * r.uniform(.8, 1), "VN_ENAMEL", 9, 6))
    m.box(-1.5, 1.5, -.03, 0, 1.62, 1.74, "RM_WOOD")
    for k in range(fine(9)):
        x = -1.3 + .325 * k
        m.tube([(x, -.03, 1.66), (x, -.07, 1.66), (x, -.075, 1.69)], .006, "RM_STEEL", 6)
        if k % 3 == 0:  # a pan
            detail.turned(m, x, -.08, 1.36, [(.0, -.03), (.12, -.03), (.14, .02), (.132, .02), (.115, -.022), (0, -.022)], "IRON", 22, "y")
            m.tube([(x, -.09, 1.49), (x, -.075, 1.68)], .009, "IRON", 6)
        elif k % 3 == 1:  # a coil of rope
            for q in range(4):
                m.tube([(x + (.1 + .008 * q) * math.sin(TAU * i / 16), -.06 - .012 * q, 1.53 + (.13 + .006 * q) * math.cos(TAU * i / 16)) for i in range(17)], .009, "ROPE", 6)
        else:  # a sieve or a basket
            detail.turned(m, x, -.05, 1.5, [(.13, 0), (.13, .08), (.12, .08), (.12, .01), (0, .01)], "WICKER", 22, "y")
    m.box(-1.5, 1.5, -.3, 0, 2.05, 2.08, "RM_WOOD")
    for x in (-1.3, 0, 1.3):
        m.bar((x, -.02, 1.8), (x, -.27, 2.05), .012, "IRON")
    x = -1.45
    while x < 1.2 and detail.LOD < 3:
        w = r.uniform(.2, .42)
        carton(m, r, x, -.03, 2.08, w, .25, r.uniform(.15, .34))
        x += w + .03 + (.3 if detail.LOD == 2 else 0)
    return shut(m, (-1.5, 1.5, -.48, 0, .78))


def bench():
    """Where one waits: a padded bench along the wall, a lamp and notices over it."""
    r = random.Random(1270)
    m = Mesh()
    detail.bevel_box(m, -1.42, 1.42, -.42, 0, 0, .36, "RM_WOOD", .012, (.55, .44, .38))
    for i in range(3):
        a = -1.42 + .947 * i
        n = (12, 6, 3, 1)[detail.LOD]
        def seat(u, v, a=a):
            e = min(1, 6 * min(u, 1 - u)) ** .5
            f = min(1, 5 * min(v, 1 - v)) ** .5
            return a + .01 + .927 * u, -.45 + .4 * v, .37 + .085 * min(e, f)
        m.grid(seat, n, n, "VN_CRIMSON")
        def back(u, v, a=a):
            e = min(1, 6 * min(u, 1 - u)) ** .5
            f = min(1, 5 * min(v, 1 - v)) ** .5
            return a + .01 + .927 * u, -.03 - .07 * min(e, f), .5 + .5 * v
        m.grid(back, n, n, "VN_CRIMSON")
        for u in (.25, .75):
            if detail.LOD < 2:
                m.ball(a + .947 * u, -.1, .75, .013, .008, .013, "RAILBRASS", 8, 6)
    m.box(-1.45, 1.45, -.05, 0, 1.0, 1.05, "RM_WOOD", (.55, .44, .38))
    for k in range(fine(5)):  # notices, one of them curling
        x, z, w, h = -1.2 + .5 * k + r.uniform(-.06, .06), 1.45 + r.uniform(-.08, .14), r.uniform(.2, .3), r.uniform(.28, .42)
        c = r.uniform(.72, .95)
        painted(m, (c, c * .95, c * .82), lambda: m.grid(lambda u, v: (x + w * u, -.004 - .03 * max(0, .3 - v) ** 1.5 * 6 * u, z + h * v), 5, 5, "VN_PAPER"))
        for q in range(4):
            m.box(x + w * .12, x + w * r.uniform(.55, .88), -.0062, -.0052, z + h * (.42 + .13 * q), z + h * (.46 + .13 * q), "VN_DARKM", skip="+y")
    return shut(m, (-1.42, 1.42, -.45, 0, 1.05))


# ---- counters --------------------------------------------------------------------------------------------------------------

def stool(m, x, y, h=.66, seat="VN_CRIMSON"):
    detail.turned(m, x, y, 0, [(.19, 0), (.19, .012), (.17, .025), (.04, .045), (.028, .07), (.028, h - .09), (.06, h - .07)], "VN_STEEL", 18)
    detail.ring(m, x, y, .24, .14, .01, "VN_STEEL", 18, 6)
    for k in range(3 if detail.LOD < 2 else 0):
        m.bar((x, y, .24), (x + .14 * math.cos(TAU * k / 3), y + .14 * math.sin(TAU * k / 3), .24), .007, "VN_STEEL")
    detail.turned(m, x, y, h - .07, [(.06, 0), (.16, .0), (.175, .012), (.18, .035), (.165, .058), (.1, .07), (0, .068)], seat, 20)


def counter_bar():
    r = random.Random(1300)
    m = Mesh()
    detail.bevel_box(m, -1.5, 1.5, -.2, .3, 0, 1.0, "RM_WOOD", .01, (.4, .31, .26))
    for i in range(5):
        a = -1.46 + .59 * i
        detail.sweep(m, [(a, .2), (a + .56, .2), (a + .56, .9), (a, .9)], [(0, 0), (.012, .024), (.045, .024), (.06, 0)], -.2, "RM_WOOD", (.55, .42, .35))
    m.box(-1.5, 1.5, -.215, -.19, 0, .13, "RAILBRASS")
    run(m, -1.5, 1.5, [(.34, 1.05), (-.36, 1.05), (-.385, 1.035), (-.385, 1.005), (-.36, .99), (.34, .99)], "RM_WOOD", True, (.62, .46, .36))
    m.box(-1.5, 1.5, -.28, .3, 1.05, 1.054, "VN_COPPER", skip="-z")
    m.tube([(-1.5, -.34, .2), (1.5, -.34, .2)], .022, "RAILBRASS", 10)
    for x in (-1.2, 0, 1.2):
        m.tube([(x, -.2, .3), (x, -.34, .2)], .012, "RAILBRASS", 8)
        m.ball(x, -.34, .2, .03, .03, .03, "RAILBRASS", 10, 8)
    # Taps on a brass arch, glasses, a cloth.
    for x in (-.5, .2):
        m.tube([(x, .12, 1.05), (x, .12, 1.32)], .03, "RAILBRASS", 12)
    m.tube([(-.62, .12, 1.34), (.32, .12, 1.34)], .04, "RAILBRASS", 12)
    for k in range(4):
        x = -.5 + .235 * k
        m.tube([(x, .16, 1.33), (x, .2, 1.3), (x, .205, 1.24)], .01, "RM_STEEL", 8)
        detail.turned(m, x, .12, 1.37, [(.012, 0), (.018, .03), (.024, .12), (.018, .17), (0, .18)], "RM_WOOD", 12)
    for k in range(fine(5)):
        x = .62 + .13 * k
        detail.turned(m, x, -.1 + .16 * (k % 2), 1.055, [(.03, 0), (.032, .004), (.038, .14), (.036, .14), (.03, .012), (0, .01)], "VN_ROOFGLASS", 14)
        painted(m, (.45, .22, .04), lambda: detail.turned(m, x, -.1 + .16 * (k % 2), 1.066, [(.029, 0), (.034, .08), (0, .08)], "GOODS", 12))
    painted(m, (.75, .7, .6), lambda: m.grid(lambda u, v: (-1.2 + .36 * u, -.2 + .3 * v, 1.058 + .012 * math.sin(7 * u + 3 * v) ** 2 + .008 * math.sin(11 * v)), 8, 6, "VN_SACK"))
    for x in (-1.0, 0.0, 1.0):
        stool(m, x, -.95, .74)
    return shut(m, (-1.5, 1.5, -.38, .34, 1.06), (-1.2, -.8, -1.14, -.76, .74), (-.2, .2, -1.14, -.76, .74), (.8, 1.2, -1.14, -.76, .74))


def counter_cook():
    r = random.Random(1310)
    m = Mesh()
    m.box(-1.5, 1.5, -.18, .3, 0, .96, "HG_POOLTILE", (2.2, .5, .32))
    m.box(-1.5, 1.5, -.2, .3, 0, .1, "VN_DARKM")
    for x in (-1.5, 1.44):
        m.box(x, x + .06, -.195, .31, .1, .96, "RM_STEEL")
    run(m, -1.5, 1.5, [(.34, 1.0), (-.4, 1.0), (-.415, .985), (-.415, .965), (-.4, .95), (.34, .95)], "RM_STEEL")
    # Bowls set down, sticks in a cup, sauce, a glass case with something in it.
    for x in (-1.0, 0.0):
        painted(m, (.8, .82, .8), lambda: detail.turned(m, x, -.2, 1.0, [(.05, 0), (.055, .012), (.1, .07), (.096, .071), (.05, .02), (0, .018)], "VN_ENAMEL", 20))
        painted(m, (.42, .2, .06), lambda: detail.turned(m, x, -.2, 1.05, [(.085, 0), (0, .006)], "GOODS", 16))
        for s in (0, .015):
            m.tube([(x + .05, -.27, 1.075 + s * .3), (x + .22, -.13 + s, 1.075)], .004, "RM_WOOD", 4)
    for x, mat in ((-.5, "RM_STEEL"), (.45, "VN_ENAMEL")):
        detail.turned(m, x, -.05, 1.0, [(.035, 0), (.04, .11), (.036, .11), (.03, .01), (0, .01)], mat, 14)
        for k in range(fine(9)):
            q = r.uniform(0, TAU)
            m.tube([(x, -.05, 1.02), (x + .035 * math.cos(q), -.05 + .035 * math.sin(q), 1.22)], .0035, "RM_WOOD", 4)
    for x in (-.4, -.33, .55):
        bottle(m, r, x, .03, 1.0, .026, .17)
    for z in (1.02, 1.17):
        m.box(.72, 1.42, .0, .28, z - .012, z, "RM_STEEL")
        for k in range(fine(6)):
            painted(m, (.5, .3 + .02 * k, .12), lambda: m.ball(.79 + .112 * k, .14, z + .025, .048, .055, .028, "GOODS", 12, 7))
    for a, b, c, d in ((.7, 1.44, -.02, -.012), (.7, .708, -.012, .3), (1.432, 1.44, -.012, .3)):
        m.box(a, b, c, d, 1.0, 1.34, "VN_ROOFGLASS")
    m.box(.69, 1.45, -.025, .305, 1.34, 1.36, "RM_STEEL")
    for x in (-1.0, 0.0, 1.0):
        stool(m, x, -.95, .7, "RM_WOOD")
    return shut(m, (-1.5, 1.5, -.41, .34, 1.0), (-1.2, -.8, -1.14, -.76, .7), (-.2, .2, -1.14, -.76, .7), (.8, 1.2, -1.14, -.76, .7))


def till(m, x, y, z):
    detail.bevel_box(m, x - .2, x + .2, y - .2, y + .16, z, z + .1, "VN_GREY", .012)
    painted(m, (.7, .72, .7), lambda: m.face([(x - .17, y - .14, z + .1), (x - .17, y + .1, z + .1), (x - .17, y - .1, z + .26)], "VN_GREY"))
    m.box(x - .17, x + .17, y - .14, y - .09, z + .1, z + .3, "VN_GREY")
    m.box(x - .14, x + .14, y - .089, y - .084, z + .15, z + .27, "VN_SCREEN", skip="-y")
    for i in range(4):
        for j in range(3):
            if detail.LOD == 0:
                detail.bevel_box(m, x - .12 + .062 * i, x - .07 + .062 * i, y - .05 + .055 * j, y - .01 + .055 * j, z + .1, z + .114, "VN_ENAMEL", .004)


def counter_shop():
    r = random.Random(1320)
    m = Mesh()
    m.box(-1.48, 1.48, -.24, .28, 0, .1, "VN_DARKM")
    detail.bevel_box(m, -1.5, 1.5, -.1, .3, .1, .92, "RM_WOOD", .01, (.85, .78, .7))
    # A glass case towards the customers.
    for a, b, c, d, z0, z1 in ((-1.48, 1.48, -.3, -.292, .14, .9), (-1.48, -1.472, -.292, -.1, .14, .9), (1.472, 1.48, -.292, -.1, .14, .9)):
        m.box(a, b, c, d, z0, z1, "VN_ROOFGLASS")
    for x in (-1.5, -.51, .48, 1.47):
        m.box(x, x + .03, -.31, -.1, .1, .92, "RAILBRASS")
    for z in (.14, .5):
        m.box(-1.48, 1.48, -.29, -.1, z - .014, z, "RM_WOOD", (.85, .78, .7))
        x = -1.42
        while x < 1.35 and detail.LOD < 3:
            if r.random() < .5:
                s = r.uniform(.04, .06)
                jar(m, r, x + s, -.19, z, s, r.uniform(.1, .2))
                x += 2.3 * s
            else:
                w = r.uniform(.1, .2)
                carton(m, r, x, -.12, z, w, .14, r.uniform(.05, .2))
                x += w + .03
            x += .2 if detail.LOD == 2 else 0
    detail.bevel_box(m, -1.52, 1.52, -.34, .34, .92, .965, "RM_WOOD", .012, (1.0, .9, .8))
    till(m, .9, .05, .965)
    detail.turned(m, -.9, 0, .965, [(.12, 0), (.12, .03), (.04, .05), (.03, .16), (0, .16)], "VN_ENAMEL", 20)  # scales
    detail.turned(m, -.9, 0, 1.12, [(0, 0), (.12, .01), (.15, .04), (.145, .04), (.11, .015), (0, .012)], "RAILBRASS", 24)
    for k in range(3):
        jar(m, r, -.35 + .17 * k, .1, .965, .06, .2)
    painted(m, (.72, .6, .44), lambda: detail.turned(m, .3, -.1, 1.02, [(.05, -.16), (.05, .16)], "VN_PAPER", 14, "y"))  # wrapping paper
    return shut(m, (-1.52, 1.52, -.34, .34, .97))


def counter_clinic():
    m = Mesh()
    white = (.96, .97, .95)
    m.box(-1.46, 1.46, -.22, .28, 0, .09, "VN_DARKM")
    n = (22, 10, 3, 1)[detail.LOD]
    m.grid(lambda u, v: (-1.5 + 3.0 * u, -.26 - .04 * math.sin(math.pi * u), .09 + .97 * v), n, 1, "VN_ENAMEL", white)
    m.box(-1.47, 1.47, -.2, .3, .09, .74, "VN_ENAMEL", white, skip="-y")
    for x in (-1.5, 1.47):
        m.box(x, x + .03, -.26, .3, .09, 1.06, "VN_ENAMEL", white)
    m.grid(lambda u, v: (-1.5 + 3.0 * u, -.262 - .042 * math.sin(math.pi * u), .3 + .06 * v), n, 1, "VN_COPPER")
    detail.bevel_box(m, -1.52, 1.52, -.34, -.04, 1.06, 1.095, "RM_WOOD", .012, (1.0, .9, .8))
    detail.bevel_box(m, -1.475, 1.475, -.06, .34, .74, .77, "RM_WOOD", .008, (1.0, .9, .8))
    m.tube([(.4, .08, .77), (.4, .08, .9)], .02, "RM_STEEL", 8)
    detail.bevel_box(m, .12, .68, .04, .075, .88, 1.22, "VN_GREY", .006)
    m.box(.14, .66, .075, .078, .9, 1.2, "VN_SCREEN", skip="-y")
    detail.bevel_box(m, .15, .63, .14, .3, .77, .785, "VN_GREY", .004)
    for k in range(4):  # files
        c = [(.55, .2, .15), (.7, .62, .45), (.3, .42, .4), (.8, .75, .6)][k]
        painted(m, c, lambda: detail.bevel_box(m, -.9 + .01 * k, -.6 + .015 * k, .02, .25, .77 + .025 * k, .792 + .025 * k, "VN_PAPER", .004))
    detail.turned(m, -1.1, -.18, 1.095, [(.04, 0), (.05, .02), (.035, .05), (.0, .055)], "RAILBRASS", 18)  # a bell
    for x in (.95, 1.03):
        bottle(m, random.Random(7), x, -.18, 1.095, .03, .18)
    return shut(m, (-1.52, 1.52, -.34, .34, 1.09))


def counter_tailor():
    r = random.Random(1330)
    m = Mesh()
    for x in (-1.4, 0, 1.4):
        for y in (-.27, .27):
            detail.turned(m, x, y, 0, [(.03, 0), (.035, .05), (.025, .1), (.04, .5), (.028, .75), (.045, .8), (.045, .86)], "RM_WOOD", 12)
    m.box(-1.45, 1.45, -.3, .3, .74, .86, "RM_WOOD", (.8, .72, .65))
    m.box(-1.42, 1.42, -.28, .28, .2, .23, "RM_WOOD", (.8, .72, .65))
    detail.bevel_box(m, -1.52, 1.52, -.36, .36, .86, .9, "RM_WOOD", .012, (1.05, .95, .84))
    for k in range(5):
        folded(m, r, -1.3 + .5 * k, .16, .23, .34, r.randint(4, 7))
    # Cloth pulled off a bolt and hanging over the edge.
    n = (18, 9, 4, 1)[detail.LOD]
    fold = lambda u, v: (-.75 + .85 * u + .02 * math.sin(9 * v), *((.2 - .57 * min(1, v / .55), .906 + .006 * (1 + math.sin(12 * u + 5 * v))) if v < .55 else (-.372 - .02 * (1 + math.sin(16 * u)) * (v - .55) * 2.2, .9 - .75 * (v - .55))))
    m.grid(fold, n, n, "VN_SACK", (.34, .1, .11))
    painted(m, (.34, .1, .11), lambda: m.tube([(-.78, .22, .985), (.13, .22, .985)], .08, "VN_SACK", 16))
    m.tube([(-.86, .22, .985), (.21, .22, .985)], .02, "RM_WOOD", 8)
    # The sewing machine: bed, arm, wheel.
    detail.bevel_box(m, .5, .98, -.05, .14, .9, .95, "RM_WOOD", .008)
    m.tube([(.9, .05, .95), (.9, .05, 1.12), (.87, .05, 1.17), (.8, .05, 1.19), (.62, .05, 1.18), (.57, .05, 1.14), (.565, .05, 1.0)], [.04, .035, .036, .032, .028, .026, .012], "VN_DARKM", 12)
    m.tube([(.945, .05 + .075 * math.cos(TAU * i / 18), 1.13 + .075 * math.sin(TAU * i / 18)) for i in range(19)], .011, "RM_STEEL", 6)
    m.box(.62, .8, .015, .019, 1.165, 1.19, "VN_GOLD")
    for k in range(fine(8)):  # reels
        c = r.choice(DYE)
        x = 1.1 + .05 * k
        detail.turned(m, x, .12, .9, [(.02, 0), (.02, .004), (.008, .005), (.008, .05), (.02, .051), (.02, .055), (0, .055)], "RM_WOOD", 10)
        painted(m, c, lambda: detail.turned(m, x, .12, .905, [(.014, 0), (.017, .022), (.014, .045)], "VN_SACK", 10))
    m.tube([(1.2, -.2, .907), (1.42, -.12, .907)], .008, "RM_STEEL", 6)  # shears
    m.tube([(1.2, -.13, .907), (1.42, -.2, .907)], .008, "RM_STEEL", 6)
    return shut(m, (-1.52, 1.52, -.36, .36, .9))


# ---- the open floor --------------------------------------------------------------------------------------------------------------

def table_round():
    r = random.Random(1400)
    m = Mesh()
    detail.turned(m, 0, 0, 0, [(.26, 0), (.27, .015), (.22, .035), (.06, .06), (.035, .1), (.035, .68), (.09, .72)], "IRON", 22)
    detail.turned(m, 0, 0, .72, [(0, 0), (.41, 0), (.425, .01), (.425, .024), (.415, .034), (0, .035)], "RM_WOOD", 32)
    detail.turned(m, 0, 0, .722, [(.428, .004), (.43, .017), (.428, .03)], "RAILBRASS", 32)
    for x, y in ((-.22, .05), (.2, -.12)):
        detail.turned(m, x, y, .756, [(.03, 0), (.032, .004), (.038, .13), (.036, .13), (.03, .012), (0, .01)], "VN_ROOFGLASS", 14)
        painted(m, (.45, .22, .04), lambda: detail.turned(m, x, y, .767, [(.029, 0), (.033, .06), (0, .06)], "GOODS", 12))
        painted(m, (.75, .68, .55), lambda: detail.turned(m, x, y, .755, [(.05, 0), (.05, .002), (0, .002)], "VN_PAPER", 14))
    bottle(m, r, .05, .16, .755)
    detail.turned(m, -.05, -.2, .755, [(.05, 0), (.06, .012), (.055, .02), (.04, .012), (0, .01)], "VN_STEEL", 16)
    for s in (-1, 1):
        chair(m, s * 1.1, 0, s)
    return shut(m, (-.42, .42, -.42, .42, .76), (-1.32, -.88, -.22, .22, .46), (.88, 1.32, -.22, .22, .46))


def chair(m, x, y, s):
    """Bent iron and a wooden seat; s: which way its back is."""
    detail.turned(m, x, y, .425, [(0, 0), (.19, 0), (.21, .01), (.21, .025), (.19, .035), (.1, .028), (0, .025)], "RM_WOOD", 22)
    for a in (.8, 2.34, 3.95, 5.48):
        c, d = math.cos(a), math.sin(a)
        m.tube([(x + .15 * c, y + .15 * d, .43), (x + .17 * c, y + .17 * d, .25), (x + .21 * c, y + .21 * d, .0)], .012, "IRON", 8)
    detail.ring(m, x, y, .2, .165, .007, "IRON", 20, 6)
    n = (12, 7, 4, 3)[detail.LOD]
    for w, h in ((.19, .88), (.11, .8)):
        m.tube([(x + s * (.17 + .05 * math.sin(math.pi * i / n)), y - w * math.cos(math.pi * i / n), .44 + (h - .44) * min(1, 1.6 * math.sin(math.pi * i / n)) ** .7) for i in range(n + 1)], .011, "IRON", 8)


def table_long():
    """A cookshop's table: scrubbed boards on trestles, a stool either side."""
    r = random.Random(1410)
    m = Mesh()
    for k in range(4):
        s = .9 + .08 * (k % 3)
        painted(m, (s, s, s), lambda: detail.bevel_box(m, -.62 + r.uniform(-.01, .01), .62 + r.uniform(-.01, .01), -.4 + .2 * k + .003, -.2 + .2 * k - .003, .7, .74, "RM_WOOD", .006))
    for x in (-.45, .45):
        for y in (-.3, .3):
            m.box(x - .03, x + .03, y - .03, y + .03, 0, .7, "RM_WOOD", (.75, .7, .66))
        m.box(x - .02, x + .02, -.36, .36, .62, .7, "RM_WOOD", (.75, .7, .66))
    m.box(-.45, .45, -.02, .02, .2, .27, "RM_WOOD", (.75, .7, .66))
    for x, c in ((-.38, (.42, .2, .06)), (.36, (.28, .3, .08))):
        painted(m, (.8, .82, .8), lambda: detail.turned(m, x, .02, .74, [(.05, 0), (.055, .012), (.1, .07), (.096, .071), (.05, .02), (0, .018)], "VN_ENAMEL", 20))
        painted(m, c, lambda: detail.turned(m, x, .02, .79, [(.085, 0), (0, .006)], "GOODS", 16))
        m.tube([(x - .05, -.12, .745), (x + .16, -.1, .745)], .004, "RM_WOOD", 4)
    for x in (-.05, .03):
        bottle(m, r, x, .2, .74, .025, .17)
    detail.turned(m, 0, -.25, .74, [(.07, 0), (.09, .05), (.1, .12), (.09, .17), (.06, .19), (.02, .2), (.015, .22), (0, .22)], "VN_ENAMEL", 20)  # teapot
    m.tube([(.09, -.25, .82), (.15, -.25, .87), (.17, -.25, .92)], [.018, .013, .01], "VN_ENAMEL", 8)
    for s in (-1, 1):
        detail.turned(m, s * 1.12, 0, .42, [(0, 0), (.17, 0), (.18, .012), (.18, .03), (.165, .042), (0, .036)], "RM_WOOD", 20)
        for a in (.8, 2.34, 3.95, 5.48):
            m.tube([(s * 1.12 + .12 * math.cos(a), .12 * math.sin(a), .42), (s * 1.12 + .19 * math.cos(a), .19 * math.sin(a), 0)], .017, "RM_WOOD", 8)
        detail.ring(m, s * 1.12, 0, .17, .165, .009, "IRON", 16, 5)
    return shut(m, (-.63, .63, -.41, .41, .74), (-1.32, -.92, -.2, .2, .46), (.92, 1.32, -.2, .2, .46))


def table_show():
    """An island of goods: a stepped stand."""
    r = random.Random(1420)
    m = Mesh()
    detail.bevel_box(m, -.62, .62, -.42, .42, .08, .5, "RM_WOOD", .012, (.85, .78, .7))
    m.box(-.58, .58, -.38, .38, 0, .08, "VN_DARKM")
    detail.bevel_box(m, -.65, .65, -.45, .45, .5, .54, "RM_WOOD", .01, (1.0, .9, .8))
    detail.bevel_box(m, -.42, .42, -.22, .22, .54, .84, "RM_WOOD", .01, (.85, .78, .7))
    detail.bevel_box(m, -.45, .45, -.25, .25, .84, .87, "RM_WOOD", .01, (1.0, .9, .8))
    for side in (-1, 1):
        x = -.58
        while x < .48 and detail.LOD < 3:
            w = r.uniform(.1, .18)
            h = r.uniform(.08, .22)
            if r.random() < .5:
                carton(m, r, x, .43 if side > 0 else -.27, .54, w, .16, h)
            else:
                jar(m, r, x + .05, side * .35, .54, .05, h)
                w = .11
            x += w + .015 + (.2 if detail.LOD == 2 else 0)
    for k in range(3):
        folded(m, r, -.42 + .29 * k, .17, .87, .25, r.randint(3, 7))
    return shut(m, (-.65, .65, -.45, .45, .95))


def couch():
    """An examination couch with its lamp, a wheeled tray and a screen of cloth."""
    r = random.Random(1430)
    m = Mesh()
    for y in (-.7, .7):
        for x in (-.26, .26):
            m.tube([(x, y, .02), (x, y, .58)], .02, "RM_STEEL", 10)
            detail.turned(m, x, y, 0, [(.03, 0), (.032, .02), (.02, .03)], "VN_DARKM", 10)
    for x in (-.26, .26):
        m.tube([(x, -.92, .56), (x, .92, .56)], .02, "RM_STEEL", 10)
        m.tube([(x, -.7, .2), (x, .7, .2)], .013, "RM_STEEL", 8)
    n = (14, 7, 3, 1)[detail.LOD]
    soft = lambda u: min(1, 9 * min(u, 1 - u)) ** .5
    lift = lambda v: .0 if v < .68 else (v - .68) * .75
    top = lambda u, v: (-.33 + .66 * u, -.95 + 1.9 * v, .6 + .09 * min(soft(u), min(1, 22 * min(v, 1 - v)) ** .5) + lift(v))
    m.grid(top, n, 2 * n, "VN_SEAT", (.75, .8, .8))
    m.box(-.33, .33, -.95, .35, .58, .605, "VN_DARKM")
    m.grid(lambda u, v: (-.22 + .44 * u, *(lambda p: (p[1], p[2] + .006 + .004 * math.sin(20 * v)))(top(.5, .02 + .96 * v))), 3, 2 * n, "VN_PAPER", (.95, .95, .93))  # paper off the roll
    painted(m, (.9, .92, .9), lambda: m.grid(lambda u, v: (-.24 + .48 * u, .66 + .26 * v, .83 + .1 * v + .07 * min(soft(u), soft(v))), n, n, "VN_SACK"))
    # The lamp on its arm.
    m.tube([(-.5, .85, .02), (-.5, .85, 1.75), (-.45, .8, 1.95), (-.2, .5, 2.1), (0, .25, 2.08)], .017, "RM_STEEL", 10)
    detail.turned(m, -.5, .85, 0, [(.2, 0), (.2, .02), (.05, .05), (.02, .06)], "VN_ENAMEL", 20)
    detail.shade(m, 0, .22, 1.92, .2, .15, "VN_ENAMEL", 24)
    detail.turned(m, 0, .22, 1.915, [(0, 0), (.15, .008), (.17, .03)], "LAMPGLASS", 22)
    # The tray.
    for x in (.62, .92):
        for y in (-.5, -.1):
            m.tube([(x, y, .05), (x, y, .86)], .011, "RM_STEEL", 8)
            m.ball(x, y, .03, .03, .018, .03, "VN_DARKM", 10, 6)
    for z in (.3, .84):
        m.box(.6, .94, -.52, -.08, z, z + .012, "RM_STEEL")
        for a, b, c, d in ((.6, .94, -.52, -.51), (.6, .94, -.09, -.08), (.6, .61, -.51, -.09), (.93, .94, -.51, -.09)):
            m.box(a, b, c, d, z + .012, z + .04, "RM_STEEL")
    for k in range(3):
        bottle(m, r, .67 + .09 * k, -.16, .852, .028, .16)
    detail.turned(m, .74, -.38, .852, [(.03, 0), (.08, .03), (.1, .06), (.095, .06), (.03, .008), (0, .006)], "RM_STEEL", 18)
    for k in range(fine(4)):
        m.tube([(.86 + .015 * k, -.45, .857), (.86 + .015 * k, -.28, .857)], .004, "RM_STEEL", 5)
    return shut(m, (-.34, .34, -.96, .96, .8), (.6, .94, -.52, -.08, .9), (-.58, -.42, .77, .93, 1.9))


def mannequin():
    """A tailor's dummy in something half made, beside a tall glass."""
    m = Mesh()
    detail.turned(m, -.35, 0, 0, [(.2, 0), (.2, .02), (.05, .05), (.025, .08), (.025, .8)], "RM_WOOD", 18)
    k = (24, 12, 6, 4)[detail.LOD]
    body = [(.78, .13, .1), (.86, .17, .115), (.95, .172, .118), (1.08, .125, .095), (1.2, .155, .11), (1.31, .175, .12), (1.42, .185, .095), (1.47, .12, .075), (1.52, .055, .055), (1.58, .05, .05)]
    f = lambda v: (lambda q, i: [body[i][j] * (1 - q) + body[i + 1][j] * q for j in range(3)])(v * 9 - min(8, int(v * 9)), min(8, int(v * 9)))
    m.grid(lambda u, v: (lambda b: (-.35 + b[1] * math.cos(TAU * u), b[2] * math.sin(TAU * u), b[0]))(f(v)), k, 18 if detail.LOD < 2 else 9, "VN_SACK")
    detail.turned(m, -.35, 0, 1.58, [(.052, 0), (.052, .012), (.02, .03), (.028, .06), (0, .08)], "RM_WOOD", 14)
    skirt = [(1.4, .19, .11), (1.2, .162, .118), (1.08, .135, .105), (.95, .2, .15), (.7, .27, .22), (.35, .33, .29)]
    g = lambda v: (lambda q, i: [skirt[i][j] * (1 - q) + skirt[i + 1][j] * q for j in range(3)])(v * 5 - min(4, int(v * 5)), min(4, int(v * 5)))
    def dress(u, v):
        z, a, b = g(v)
        p = 1 + (.07 * max(0, v - .5) * 2) * math.sin(9 * TAU * u + 1.2 * math.sin(TAU * u))
        return -.35 + a * p * math.cos(TAU * u), b * p * math.sin(TAU * u), z + .012 * math.sin(3 * TAU * u) * v
    kk = (72, 36, 12, 6)[detail.LOD]
    m.grid(dress, kk, (20, 10, 5, 5)[detail.LOD], "VN_SACK", (.12, .3, .36))
    m.grid(lambda u, v: (lambda p: (-.35 + (p[0] + .35) * .985, p[1] * .985, p[2]))(dress(1 - u, v)), kk, (20, 10, 5, 5)[detail.LOD], "VN_SACK", (.1, .22, .26))
    # The glass: a long oval on its foot.
    pts = [(.45 + .24 * math.cos(TAU * i / 28), 1.02 + .72 * math.sin(TAU * i / 28)) for i in range(28)]
    m.face([(x, -.0, z) for x, z in pts], "VN_MIRROR")
    m.face([(x, .02, z) for x, z in pts[::-1]], "RM_WOOD")
    m.tube([(x, .01, z) for x, z in pts + pts[:1]], .024, "RAILBRASS", 10)
    for s in (-1, 1):
        m.tube([(.45 + s * .3, .01, 0), (.45 + s * .3, .01, 1.1)], .018, "RM_WOOD", 8)
        m.tube([(.45 + s * .3, -.24, .02), (.45 + s * .3, .24, .02)], .02, "RM_WOOD", 8)
        m.bar((.45 + s * .3, .01, 1.02), (.45 + s * .24, .01, 1.02), .012, "RAILBRASS")
    m.tube([(.15, .01, .22), (.75, .01, .22)], .014, "RM_WOOD", 8)
    return shut(m, (-.62, -.08, -.26, .26, 1.6), (.13, .77, -.24, .24, 1.75))


# ---- signs -----------------------------------------------------------------------------------------------------------------------

def sign(kind):
    """A blade over the pavement: enamel board on a bracket, the trade drawn on both sides in bent glass tube, no letters."""
    m = Mesh()
    m.hulls = []
    m.tube([(0, 0, .12), (0, -1.0, .12)], .018, "IRON", 8)
    m.tube([(0, -.02, -.25), (0, -.14, -.02), (0, -.42, .11)], .012, "IRON", 8)
    detail.bevel_box(m, -.05, .05, -.02, .03, -.32, .2, "IRON", .008)
    c = (-.62, -.22)  # y, z of its middle
    for y in (-.86, -.38):
        m.tube([(0, y, .12), (0, y, .06)], .007, "RM_STEEL", 6)
    R, n = .3, (36, 20, 10, 6)[detail.LOD]
    ground = {"bar": (.13, .05, .05), "shop": (.08, .16, .15), "cook": (.3, .07, .04), "clinic": (.8, .82, .78), "tailor": (.12, .1, .2)}[kind]
    rim = [(c[0] + R * math.cos(TAU * i / n), c[1] + R * math.sin(TAU * i / n)) for i in range(n)]
    for s in (-1, 1):
        p = [(s * .035, y, z) for y, z in rim]
        m.face(p if s > 0 else p[::-1], "VN_ENAMEL", ground)
        m.tube([(s * .035, y, z) for y, z in rim + rim[:1]], .012, "RAILBRASS", 8)
    m.grid(lambda u, v: (-.035 + .07 * v, c[0] + R * math.cos(TAU * u), c[1] + R * math.sin(TAU * u)), n, 1, "RAILBRASS")
    arc = lambda y, z, r, a, b, k=12: [(y + r * math.cos(a + (b - a) * i / k), z + r * math.sin(a + (b - a) * i / k)) for i in range(k + 1)]
    pi = math.pi
    lines = {
        "bar": [[(-.13, .16), (-.09, -.02), (0, -.07), (.09, -.02), (.13, .16)], [(-.13, .16), (.13, .16)], [(0, -.07), (0, -.18)], [(-.08, -.18), (.08, -.18)]],
        "shop": [[(-.14, .04), (-.1, -.17), (.1, -.17), (.14, .04), (-.14, .04)], arc(0, .04, .09, 0, pi)],
        "cook": [[(-.17, .0), *arc(0, .0, .15, pi, 2 * pi)[1:-1], (.17, .0), (-.17, .0)], [(-.06, .05), (-.09, .1), (-.04, .14), (-.07, .19)], [(.05, .05), (.02, .1), (.07, .14), (.04, .19)]],
        "clinic": [[(-.055, .17), (.055, .17), (.055, .055), (.17, .055), (.17, -.055), (.055, -.055), (.055, -.17), (-.055, -.17), (-.055, -.055), (-.17, -.055), (-.17, .055), (-.055, .055), (-.055, .17)]],
        "tailor": [[(-.13, .16), (.1, -.14)], [(-.03, .17), (-.03, .17)], [*arc(.05, .0, .11, .5 * pi, -.6 * pi), (-.1, -.12), (-.14, -.06)]],
    }[kind]
    hue = {"bar": "VN_NEON", "shop": "TUBEGLASS", "cook": "VN_NEON", "clinic": "VN_NEONBLUE", "tailor": "TUBEGLASS"}[kind]
    for s in (-1, 1):
        for line in lines:
            if len(line) > 1 and line[0] != line[-1] or len(line) > 2:
                m.tube([(s * .058, c[0] + y * 1.05, c[1] + z * 1.05) for y, z in line], .0085, hue, 8)
                for y, z in (line[0], line[len(line) // 2]):  # what holds the tube
                    m.bar((s * .035, c[0] + y * 1.05, c[1] + z * 1.05), (s * .058, c[0] + y * 1.05, c[1] + z * 1.05), .006, "RM_STEEL")
    return m


# ---- the open fronts ----------------------------------------------------------------------------------------------------------------

def shop_front():
    """The old lanes' shop, its shutter up and nothing behind it but the room."""
    m = Mesh()
    kit.opening(m, -1.32, 1.32, 0, 2.75, -1.5, 1.5, 0, 3.6, 0, .25, "FINISH")
    detail.bevel_box(m, -1.32, 1.32, .02, .3, 2.75, 3.05, "SHUTTERBOX", .03)
    m.grid(lambda u, v: (-1.29 + 2.58 * u, .12 - .018 * abs(math.sin(v * 3 * math.pi)), 2.52 + .24 * v), 1, 15, "SHUTTER")
    m.box(-1.3, 1.3, .08, .14, 2.47, 2.53, "RUST")
    for x in (-1.32, 1.27):
        m.box(x, x + .05, .05, .18, 0, 2.75, "VN_STEEL")
    m.box(-1.32, 1.32, -.04, .3, -.02, .03, "CONC")
    m.box(-1.3, 1.3, .1, .13, .03, .036, "VN_STEEL", skip="-z")
    if detail.LOD < 2:
        for x in (-1.41, 1.41):  # a hook for the pole, a bell push
            detail.bevel_box(m, x - .03, x + .03, -.025, 0, 1.3, 1.44, "VN_GREY", .006)
            m.tube([(x, 0, 2.2), (x, -.05, 2.2), (x, -.06, 2.24)], .007, "IRON", 6)
    return shut(m, (-1.5, -1.3, 0, .25, 3.6), (1.3, 1.5, 0, .25, 3.6))


PIECES = {
    "RM_GoodsBar": back_bar, "RM_GoodsCook": cook_line, "RM_GoodsClinic": clinic_wall, "RM_GoodsCloth": cloth_wall, "RM_GoodsCrates": crates, "RM_GoodsBench": bench,
    "RM_CounterBar": counter_bar, "RM_CounterCook": counter_cook, "RM_CounterShop": counter_shop, "RM_CounterClinic": counter_clinic, "RM_CounterTailor": counter_tailor,
    "RM_TableRound": table_round, "RM_TableLong": table_long, "RM_TableShow": table_show, "RM_TableCouch": couch, "RM_TableDummy": mannequin,
    "DX_ShopFront": shop_front, "CC_ArcadeOpen": lambda: arcade("open"), "ST_UnderOpen": lambda: under(9), "PA_UnderOpen": lambda: colonnade(9), "FU_FaceOpen": lambda: shed_door(True),
}
for _s in ("old", "fine"):
    PIECES["RM_Floor_" + _s] = lambda s=_s: floor(s)
    PIECES["RM_Ceil_" + _s] = lambda s=_s: ceiling(s, False)
    PIECES["RM_CeilLamp_" + _s] = lambda s=_s: ceiling(s, True)
    PIECES["RM_Wall_" + _s] = lambda s=_s: wall(s, False)
    PIECES["RM_WallDoor_" + _s] = lambda s=_s: wall(s, True)
for _i in range(3):
    PIECES["RM_GoodsShelf%d" % _i] = lambda i=_i: shelves(i)
for _k in ("bar", "shop", "cook", "clinic", "tailor"):
    PIECES["RM_Sign" + _k.capitalize()] = lambda k=_k: sign(k)
