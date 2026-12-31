"""What stands in the homes, offices and workshops one can go into (RM_Home*, RM_Office*, RM_Work*), the wall between two rooms (RM_Part*),
and the open twins of house doors, verandas, brick works and huts (docs/design/city-rooms.md). Same measures as room_kit.py: what stands along a
wall has its back at y = 0 and is 3 m wide; what stands free stands round the origin. Who uses a piece, and where, is "uses" in data/city/districts.json.
"""
import math
import random

import detail
import hang_kit
import kit
from core_kit import TAU, run
from kit import Mesh
from palace_kit import box_hull
from room_kit import CARD, DYE, bottle, carton, chair, fine, folded, jar, painted, shut

STAIN = (.62, .5, .42)
LINEN = (.86, .83, .76)


def soft(u, k=8):
    return min(1, k * min(u, 1 - u)) ** .5


def cushion(m, x0, x1, y0, y1, z, h, mat, col=(1, 1, 1), n=10):
    """A stuffed thing, higher in the middle; its sides go down to z."""
    n = max(2, n >> detail.LOD)
    painted(m, col, lambda: m.grid(lambda u, v: (x0 + (x1 - x0) * u, y0 + (y1 - y0) * v, z + h * min(soft(u), soft(v)) * (.86 + .14 * math.sin(math.pi * u) * math.sin(math.pi * v))), n, n, mat))


def drawers(m, x0, x1, y, z0, z1, n, mat, col, metal="RAILBRASS", across=1):
    """Fronts with a pull each, on the plane y."""
    for j in range(n):
        for i in range(across):
            a, b = x0 + (x1 - x0) * i / across + .012, x0 + (x1 - x0) * (i + 1) / across - .012
            p, q = z0 + (z1 - z0) * j / n + .01, z0 + (z1 - z0) * (j + 1) / n - .01
            detail.bevel_box(m, a, b, y - .018, y, p, q, mat, .006, col)
            c, d = (a + b) / 2, q - min(.06, (q - p) * .4)
            if detail.LOD < 2:
                m.tube([(c - .05, y - .018, d), (c - .05, y - .042, d), (c + .05, y - .042, d), (c + .05, y - .018, d)], .006, metal, 6)


def books(m, r, x0, x1, y, z, high=.24):
    x = x0
    while x < x1 - .02 and detail.LOD < 3:
        w, h = r.uniform(.018, .045), high * r.uniform(.72, 1)
        c = [.6 * q for q in r.choice(DYE)]
        painted(m, c, lambda: detail.bevel_box(m, x, x + w, y - r.uniform(.13, .17), y, z, z + h, "RM_CLOTH", .003))
        if detail.LOD == 0 and w > .028:
            painted(m, (.75, .62, .35), lambda: m.box(x + .004, x + w - .004, y - .172, y - .17, z + h * .7, z + h * .8, "VN_PAPER", skip="+y"))
        x += w + (.05 if detail.LOD == 2 else .002)
        if r.random() < .06:
            x += .08


def binders(m, r, x0, x1, y, z):
    x = x0
    while x < x1 - .05 and detail.LOD < 3:
        w = r.uniform(.05, .075)
        c = r.choice(((.2, .24, .28), (.5, .14, .1), (.3, .3, .28), (.62, .55, .4), (.16, .28, .24)))
        painted(m, c, lambda: detail.bevel_box(m, x, x + w, y - .28, y, z, z + .31, "VN_PAPER", .004))
        if detail.LOD == 0:
            painted(m, (.82, .8, .72), lambda: m.box(x + .01, x + w - .01, y - .2815, y - .28, z + .16, z + .25, "VN_PAPER", skip="+y"))
            detail.turned(m, x + w / 2, y - .28, z + .06, [(.012, 0), (.012, .002), (.006, .003), (0, .003)], "RM_STEEL", 10, "y")
        x += w + (.07 if detail.LOD == 2 else .003)
        if r.random() < .1:
            x += .12


def picture(m, r, x, z, w, h, y=0.0):
    """Something framed and hung: a painting or a print of about that shape."""
    near = sorted(hang_kit.ART, key=lambda k: abs(math.log(hang_kit.ART[k][2] / (w / h))))[:3]
    hang_kit.art(m, r.choice(near), x + w / 2, z + h / 2, w - .04, y, r.choice(("mount", "thin", "gilt")), h=h - .04)


def plant(m, r, x, y, z, s=1.0):
    painted(m, (.52, .25, .14), lambda: detail.turned(m, x, y, z, [(.07 * s, 0), (.1 * s, .14 * s), (.115 * s, .145 * s), (.115 * s, .18 * s), (.1 * s, .18 * s), (.095 * s, .15 * s), (0, .15 * s)], "RM_PLASTER", 16))
    for k in range(fine(16)):
        a, l, w = r.uniform(0, TAU), r.uniform(.2, .42) * s, r.uniform(.03, .05) * s
        c, d = math.cos(a), math.sin(a)
        g = r.uniform(.6, 1.1)
        lean = r.uniform(.35, .9)
        at = lambda t, q: (x + c * l * lean * t - d * w * q * math.sin(math.pi * min(1, t + .08)), y + d * l * lean * t + c * w * q * math.sin(math.pi * min(1, t + .08)), z + .15 * s + l * (1.25 * t - .75 * t * t * lean))
        m.grid(lambda u, v: at(v, 2 * u - 1), 1, 5, "LEAF", (.62 * g, 1.0 * g, .45 * g))


def lamp(m, x, y, z, h=.42, col=(.75, .62, .42)):
    detail.turned(m, x, y, z, [(.075, 0), (.08, .012), (.04, .03), (.016, .06), (.016, h - .16), (.02, h - .15), (0, h - .14)], "RAILBRASS", 18)
    painted(m, col, lambda: detail.turned(m, x, y, z + h - .17, [(.115, 0), (.075, .16), (.07, .16), (.11, .0)], "SHADE", 22))
    detail.turned(m, x, y, z + h - .13, [(0, .0), (.03, .02), (.035, .06), (.02, .1), (0, .1)], "BULBGLASS", 12)


def plate(m, x, y, z, s=.11, food=None):
    painted(m, (.86, .86, .82), lambda: detail.turned(m, x, y, z, [(s * .55, 0), (s, .016), (s, .02), (s * .6, .007), (0, .006)], "VN_ENAMEL", 22))
    if food:
        painted(m, food, lambda: m.ball(x, y, z + .008, s * .5, s * .45, .018, "GOODS", 12, 6))


# ---- the wall between two rooms -----------------------------------------------------------------------------------------------------

def part(style, way):
    """A partition, 12 cm; way: with an open doorway, a curtain or a leaf folded back."""
    m = Mesh()
    gap = (-.55, .55) if way else (0, 0)
    skin = "RM_PLASTER" if style == "old" else "RM_PAINT"
    spans = [(-1.5, gap[0]), (gap[1], 1.5)] if way else [(-1.5, 1.5)]
    for a, b in spans:
        m.box(a, b, -.06, .06, 0, 3.2, skin)
        for s in (-1, 1):
            y = lambda q, s=s: (min(s * .06, s * (.06 + q)), max(s * .06, s * (.06 + q)))
            if style == "old":
                n = max(1, round((b - a) / (.15 if detail.LOD == 0 else .3 if detail.LOD == 1 else 3)))
                for i in range(n):
                    t = .84 + .05 * ((i * 5 + round(a * 7)) % 4)
                    m.box(a + (b - a) * i / n + .004, a + (b - a) * (i + 1) / n - .004, *y(.016), .12, 1.12, "PAINTWOOD", (t, t, t))
                m.box(a, b, *y(.03), 0, .13, "VN_DARKM")
                detail.bevel_box(m, a, b, *y(.04), 1.11, 1.17, "RM_WOOD", .008)
            else:
                m.box(a, b, *y(.012), .14, 1.06, "RM_WOOD", (.42, .34, .3))
                detail.bevel_box(m, a, b, *y(.035), 0, .15, "VN_BONE", .008)
                detail.bevel_box(m, a, b, *y(.04), 1.06, 1.12, "VN_GOLD", .008)
            m.box(a, b, *y(.03), 3.08, 3.2, "RM_WOOD" if style == "old" else "RM_PAINT")
    if not way:
        return shut(m, (-1.5, 1.5, -.08, .08, 3.2))
    m.box(gap[0], gap[1], -.06, .06, 2.2, 3.2, skin)
    trim, col = "RM_WOOD", (.8, .76, .72) if style == "old" else (.5, .4, .35)
    for x0, x1 in ((gap[0] - .09, gap[0] + .02), (gap[1] - .02, gap[1] + .09)):
        detail.bevel_box(m, x0, x1, -.095, .095, 0, 2.2, trim, .012, col)
    detail.bevel_box(m, gap[0] - .13, gap[1] + .13, -.11, .11, 2.18, 2.31, trim, .015, col)
    m.box(gap[0], gap[1], -.07, .07, 0, .026, trim, col)
    # A curtain drawn aside on brass rings, on the far side of the frame.
    m.tube([(gap[0] - .1, .13, 2.12), (gap[1] + .1, .13, 2.12)], .013, "RAILBRASS", 8)
    dye = (.42, .12, .1) if style == "old" else (.16, .24, .3)
    n = (40, 20, 8, 2)[detail.LOD]
    m.grid(lambda u, v: (.27 + .3 * u + .07 * (1 - v) * (u - .5), .13 + .035 * math.sin(6.5 * TAU * u) * (.6 + .4 * (1 - v)), .05 + 2.06 * v), n, 6, "RM_CLOTH", dye)
    m.grid(lambda u, v: (.57 - .3 * u - .07 * (1 - v) * (u - .5), .133 + .035 * math.sin(6.5 * TAU * (1 - u)) * (.6 + .4 * (1 - v)), .05 + 2.06 * v), n, 6, "RM_CLOTH", dye)
    for k in range(fine(7)):
        detail.ring(m, .28 + .045 * k, .13, 2.12, .02, .003, "RAILBRASS", 10, 4)
    return shut(m, (-1.5, -.57, -.08, .08, 3.2), (.57, 1.5, -.08, .08, 3.2))


# ---- homes --------------------------------------------------------------------------------------------------------------------------

def bed():
    """A narrow bed along the wall, slept in, a shelf of somebody's things over it, a box with a lamp at its head."""
    r = random.Random(1500)
    m = Mesh()
    a, b, d = -1.02, .98, -.95
    for x in (a, b - .05):
        for y in (d, -.07):
            detail.bevel_box(m, x, x + .06, y, y + .06, 0, .74 if x == a else .52, "RM_WOOD", .008, STAIN)
    for x, h in ((a + .01, .7), (b - .04, .48)):
        detail.bevel_box(m, x, x + .03, d + .05, -.06, .24, h, "RM_WOOD", .006, STAIN)
    for y in (d + .01, -.05):
        detail.bevel_box(m, a + .05, b - .04, y, y + .035, .22, .36, "RM_WOOD", .006, STAIN)
    m.box(a + .05, b - .04, d + .04, -.05, .3, .33, "RM_WOOD", STAIN)
    painted(m, LINEN, lambda: detail.bevel_box(m, a + .06, b - .05, d + .04, -.04, .33, .46, "RM_CLOTH", .03))
    n = (26, 13, 5, 2)[detail.LOD]
    cushion(m, a + .08, a + .48, d + .14, -.14, .455, .11, "RM_CLOTH", (.9, .88, .82), 12)
    dye = (.2, .3, .36)
    # The quilt: squares, a fold turned back, hanging over the side.
    def quilt(u, v):
        x = a + .56 + (b - a - .63) * u
        y = -.05 + (d - .12) * v
        lump = .03 * math.sin(3.1 * u + 1.2) * math.sin(math.pi * v) + .012 * math.sin(14 * u + 4 * v)
        if v < .8:
            return x, y, .475 + lump * .7 + .02
        t = (v - .8) / .2
        return x + .01 * math.sin(20 * u), d + .035 - .045 * min(1, 3 * t), .49 - .28 * t + lump * .4 * (1 - t)
    m.grid(quilt, n, n, "RM_CLOTH", dye)
    for k in range(fine(7)):  # its stripes, sewn on
        q = (k + .5) / 7
        m.grid(lambda u, v: (lambda p: (p[0], p[1] - (.003 if v > .8 else 0), p[2] + .004))(quilt(q - .012 + .024 * u, v)), 1, n, "RM_CLOTH", (.7, .56, .36) if k % 2 else (.5, .16, .12))
    painted(m, LINEN, lambda: m.grid(lambda u, v: (a + .5 + .13 * u, quilt(0, .02 + .95 * v)[1], quilt(0, .02 + .95 * v)[2] + .02 * math.sin(math.pi * u) + .006), 4, n, "RM_CLOTH"))
    # At its head a box, a lamp, a glass; over it the shelf.
    detail.bevel_box(m, -1.46, -1.06, -.42, -.02, 0, .5, "RM_WOOD", .01, (.85, .76, .66))
    drawers(m, -1.45, -1.07, -.42, .04, .48, 2, "RM_WOOD", (.95, .86, .75))
    lamp(m, -1.26, -.22, .5)
    detail.turned(m, -1.38, -.34, .5, [(.028, 0), (.033, .1), (.031, .1), (.027, .01), (0, .008)], "VN_ROOFGLASS", 12)
    detail.bevel_box(m, -.7, .9, -.2, 0, 1.38, 1.41, "RM_WOOD", .006, STAIN)
    for x in (-.55, .75):
        m.bar((x, -.015, 1.2), (x, -.17, 1.38), .01, "IRON")
    books(m, r, -.66, -.1, -.01, 1.41, .22)
    jar(m, r, .06, -.1, 1.41, .05, .15)
    plant(m, r, .66, -.11, 1.41, .62)
    picture(m, r, -.5, 1.82, .42, .34)
    picture(m, r, .15, 1.78, .3, .42)
    detail.bevel_box(m, 1.06, 1.46, -.4, -.02, 0, .06, "RM_WOOD", .006, STAIN)  # shoes on a board
    for k in range(3):
        x = 1.1 + .13 * k
        painted(m, ((.2, .13, .09), (.1, .1, .11), (.36, .22, .12))[k], lambda: m.ball(x + .03, -.2, .1, .045, .13, .05, "VN_SEAT", 10, 7))
    for k in range(4):  # clothes on hooks
        x = 1.05 + .13 * k
        m.tube([(x, -.01, 1.72), (x, -.06, 1.72), (x, -.065, 1.76)], .006, "IRON", 5)
        if k != 2:
            c = r.choice(DYE)
            m.grid(lambda u, v: (x + (u - .5) * (.1 + .16 * (1 - v)), -.05 - .035 * math.sin(math.pi * u) - .015 * math.sin(11 * u + k), 1.72 - r.random() * 0 - .75 * (1 - v)), max(2, n // 2), 5, "RM_CLOTH", c)
            m.grid(lambda u, v: (x + (.5 - u) * (.1 + .16 * (1 - v)), -.012, 1.72 - .75 * (1 - v)), 2, 2, "RM_CLOTH", c)
    return shut(m, (a, b, d, 0, .5), (-1.46, -1.06, -.42, 0, .9))


def bed_fine():
    """A wide bed that stands out from the wall under a panel of bronze, a chest each side."""
    r = random.Random(1501)
    m = Mesh()
    w, d = .86, -2.05
    detail.bevel_box(m, -w - .06, w + .06, -.09, 0, 0, 1.25, "RM_WOOD", .02, (.46, .37, .32))
    for k in range(5):
        x = -w + 2 * w * k / 5
        detail.sweep(m, [(x + .03, .62), (x + 2 * w / 5 - .03, .62), (x + 2 * w / 5 - .03, 1.17), (x + .03, 1.17)], [(0, 0), (.012, .02), (.03, .02), (.045, 0)], -.09, "BRONZE")
    detail.bevel_box(m, -w, w, d, -.09, .1, .34, "RM_WOOD", .015, (.46, .37, .32))
    m.box(-w + .08, w - .08, d + .1, -.1, 0, .1, "VN_DARKM")
    painted(m, LINEN, lambda: detail.bevel_box(m, -w + .02, w - .02, d + .03, -.1, .34, .54, "RM_CLOTH", .05))
    for s in (-1, 1):
        cushion(m, min(s * .06, s * .8), max(s * .06, s * .8), -.62, -.14, .53, .14, "RM_CLOTH", (.93, .91, .86), 14)
        cushion(m, min(s * .14, s * .7), max(s * .14, s * .7), -.78, -.5, .55, .13, "RM_CLOTH", (.16, .26, .3), 12)
    n = (28, 14, 5, 2)[detail.LOD]
    def cover(u, v):
        t = 2 * u - 1
        side = max(0, abs(t) - .8) / .2
        x = math.copysign(min(abs(t) / .8, 1) * w + .02 * min(1, 3 * side), t)
        fold = .008 * math.sin(17 * v + 5 * u) + .02 * math.sin(2.6 * v + 2 * u)
        return x, -.86 + (d + .86 - .02) * v, .565 + fold * (1 - side) - .3 * side
    m.grid(lambda u, v: cover(1 - u, v), n, n, "RM_CLOTH", (.78, .74, .66))
    m.grid(lambda u, v: (lambda p: (p[0] * 1.006, p[1], p[2] + .012))(cover(1 - u, .62 + .36 * v)), n, n // 2 or 1, "RM_CLOTH", (.16, .26, .3))
    for s in (-1, 1):
        a = s * 1.2
        detail.bevel_box(m, a - .24, a + .24, -.44, -.02, .08, .54, "RM_WOOD", .012, (.46, .37, .32))
        m.box(a - .2, a + .2, -.4, -.04, 0, .08, "VN_DARKM")
        drawers(m, a - .22, a + .22, -.44, .1, .52, 2, "RM_WOOD", (.54, .43, .37))
        lamp(m, a, -.2, .54, .46, (.85, .78, .62))
    books(m, r, 1.3, 1.42, -.24, .54, .2)
    return shut(m, (-w, w, d, 0, .56), (-1.44, -.96, -.44, 0, 1.0), (.96, 1.44, -.44, 0, 1.0))


def kitchen():
    """Three metres of somebody's kitchen: a stove, a stone sink, plates in a rack, an ice box, a towel."""
    r = random.Random(1510)
    m = Mesh()
    front = (.62, .7, .62)
    detail.bevel_box(m, -.66, 1.0, -.44, 0, .08, .84, "PAINTWOOD", .008, front)
    m.box(-.64, .98, -.38, 0, 0, .08, "VN_DARKM")
    run(m, -.68, 1.02, [(0, .9), (-.46, .9), (-.475, .885), (-.475, .86), (-.46, .845), (0, .845)], "RM_WOOD", True, (.95, .85, .74))
    for a, b in ((-.64, -.24), (-.22, .18), (.62, .98)):
        detail.sweep(m, [(a + .02, .13), (b - .02, .13), (b - .02, .62), (a + .02, .62)], [(0, 0), (.01, .016), (.05, .016), (.062, .004)], -.44, "PAINTWOOD", front)
        m.ball(b - .06, -.462, .4, .013, .013, .013, "RAILBRASS", 8, 6)
        drawers(m, a, b, -.44, .66, .82, 1, "PAINTWOOD", front)
    m.box(-1.5, 1.5, -.006, 0, .9, 1.5, "RM_PLASTER", (.7, .7, .7), skip="+y")  # glazed tiles, hand made: no two quite alike
    for i in range(20 if detail.LOD < 2 else 1):
        for j in range(4 if detail.LOD < 2 else 1):
            q, w, h = r.uniform(.86, 1.04), 3 / (20 if detail.LOD < 2 else 1), .6 / (4 if detail.LOD < 2 else 1)
            col = (.42 * q, .56 * q, .55 * q) if j == 3 else (.92 * q, .9 * q, .82 * q)
            detail.bevel_box(m, -1.5 + w * i + .002, -1.5 + w * (i + 1) - .002, -.014, -.005, .9 + h * j + .002, .9 + h * (j + 1) - .002, "VN_ENAMEL", .003, col)
    # Sink with a tap, a cloth over its edge.
    m.box(.2, .6, -.42, -.08, .55, .902, "VN_ENAMEL", (.9, .9, .86))
    m.box(.23, .57, -.39, -.11, .902, .904, "VN_DARKM", skip="-z")
    detail.sweep(m, [(.2, .56), (.6, .56), (.6, .9), (.2, .9)], [(0, .0), (.0, .03), (.02, .035), (.05, .03)], -.44, "VN_ENAMEL", (.9, .9, .86))
    m.tube([(.4, -.012, 1.1), (.4, -.08, 1.12), (.4, -.22, 1.12), (.4, -.24, 1.05)], .012, "RAILBRASS", 10)
    for s in (-1, 1):
        detail.turned(m, .4 + .07 * s, -.012, 1.1, [(.022, 0), (.022, .015), (.01, .02), (.01, .04), (.025, .045), (0, .05)], "RAILBRASS", 10, "y")
    painted(m, (.8, .74, .6), lambda: m.grid(lambda u, v: (.64 + .22 * u, -.482 - .006 * math.sin(9 * u), .86 - .34 * v), 6, 3, "RM_CLOTH"))
    painted(m, (.8, .74, .6), lambda: m.grid(lambda u, v: (.86 - .22 * u, -.478, .86 - .34 * v), 6, 3, "RM_CLOTH"))
    # The stove: iron, two rings, a pot and a kettle on it, its pipe.
    detail.bevel_box(m, -1.36, -.72, -.46, -.03, .1, .86, "IRON", .015)
    for x in (-1.32, -.8):
        for y in (-.43, -.1):
            m.box(x, x + .05, y, y + .05, 0, .1, "IRON")
    detail.sweep(m, [(-1.28, .18), (-.98, .18), (-.98, .6), (-1.28, .6)], [(0, 0), (.01, .02), (.03, .02), (.04, .008)], -.46, "IRON")
    m.tube([(-1.26, -.5, .52), (-1.0, -.5, .52)], .01, "RAILBRASS", 8)
    for k in range(4):
        detail.turned(m, -.93 + .0 * k, -.46, .28 + .12 * k, [(.022, 0), (.022, .02), (.012, .024), (0, .024)], "RAILBRASS", 10, "y")
    for x in (-1.2, -.88):
        detail.turned(m, x, -.25, .86, [(.1, 0), (.1, .012), (.07, .014), (.07, .006), (0, .006)], "IRON", 20)
    painted(m, (.16, .32, .4), lambda: detail.turned(m, -1.2, -.25, .875, [(.09, 0), (.11, .02), (.11, .13), (.115, .135), (.1, .16), (.02, .175), (.02, .195), (0, .2)], "VN_ENAMEL", 22))
    detail.turned(m, -.88, -.25, .875, [(.09, 0), (.1, .03), (.085, .12), (.04, .15), (.015, .155), (.018, .175), (0, .18)], "VN_COPPER", 20)
    m.tube([(-.97, -.25, .95), (-1.03, -.25, 1.0)], [.018, .01], "VN_COPPER", 8)
    m.tube([(-.95, -.25, 1.0), (-.93, -.25, 1.1), (-.83, -.25, 1.1), (-.81, -.25, 1.0)], .007, "VN_COPPER", 6)
    m.tube([(-1.05, -.1, .86), (-1.05, -.1, 2.3), (-1.05, -.02, 2.42)], .055, "IRON", 12)
    for z in (1.3, 2.05):
        detail.turned(m, -1.05, -.1, z, [(.06, 0), (.064, .01), (.06, .03)], "IRON", 12)
    # Shelves over it: plates on edge, cups on hooks, tins; strings of dried things.
    for z in (1.62, 1.98):
        detail.bevel_box(m, -.72, 1.0, -.24, 0, z, z + .026, "RM_WOOD", .005, (.95, .85, .74))
        for x in (-.6, .9):
            m.bar((x, -.015, z - .17), (x, -.2, z), .009, "IRON")
    for k in range(fine(9)):
        painted(m, (.82, .82, .76) if k % 3 else (.3, .45, .52), lambda: detail.turned(m, -.62 + .062 * k, -.1, 1.76, [(.0, 0), (.06, .002), (.112, .014), (.11, .017), (.05, .006), (0, .005)], "VN_ENAMEL", 18, "y"))
    m.bar((-.68, -.21, 1.68), (-.08, -.21, 1.68), .006, "RM_WOOD")
    for k in range(fine(5)):
        x = .06 + .16 * k
        m.tube([(x, -.17, 1.62), (x, -.17, 1.585), (x + .015, -.17, 1.58)], .003, "RAILBRASS", 4)
        painted(m, [.8 * q for q in r.choice(DYE)], lambda: detail.turned(m, x + .01, -.17, 1.5, [(.022, 0), (.032, .02), (.034, .07), (.031, .07), (.029, .02), (0, .01)], "VN_ENAMEL", 12))
        jar(m, r, x, -.11, 1.648, .045, .17)
    x = -.66
    while x < .9 and detail.LOD < 3:
        w = r.uniform(.09, .16)
        if r.random() < .5:
            carton(m, r, x, -.03, 2.006, w, .16, r.uniform(.12, .26))
        else:
            bottle(m, r, x + .05, -.12, 2.006, .035, .26)
            w = .1
        x += w + .02 + (.2 if detail.LOD == 2 else 0)
    for k in range(fine(9)):  # a string of peppers
        painted(m, (.5, .06, .03) if k % 4 else (.6, .3, .05), lambda: m.ball(1.12 + .02 * (k % 2), -.05, 1.45 - .05 * k, .018, .018, .04, "GOODS", 7, 5))
    # The ice box, a bowl on it.
    detail.bevel_box(m, 1.04, 1.46, -.46, -.02, .04, 1.18, "VN_ENAMEL", .03, (.8, .84, .78))
    m.box(1.045, 1.455, -.463, -.459, .8, .81, "VN_DARKM")
    for z in (.62, .9):
        detail.bevel_box(m, 1.09, 1.12, -.5, -.46, z, z + .13, "RM_STEEL", .006)
    painted(m, (.75, .7, .6), lambda: detail.turned(m, 1.25, -.24, 1.18, [(.05, 0), (.13, .06), (.15, .1), (.14, .1), (.05, .02), (0, .015)], "VN_ENAMEL", 20))
    for k in range(fine(5)):
        painted(m, ((.6, .28, .05), (.4, .42, .08), (.55, .1, .05))[k % 3], lambda: m.ball(1.25 + .06 * math.cos(2.3 * k), -.24 + .06 * math.sin(2.3 * k), 1.29, .042, .042, .04, "VN_ENAMEL", 10, 7))
    return shut(m, (-1.4, 1.48, -.48, 0, .95), (-.72, 1.0, -.24, 0, 2.2))


def wardrobe():
    """A wardrobe, a chest of drawers with a mirror and a radio, a suitcase on top."""
    r = random.Random(1520)
    m = Mesh()
    col = (.6, .46, .38)
    detail.bevel_box(m, -1.46, -.36, -.46, 0, .06, 2.05, "RM_WOOD", .012, col)
    m.box(-1.42, -.4, -.42, 0, 0, .06, "VN_DARKM")
    run(m, -1.5, -.32, [(0, 2.12), (-.5, 2.12), (-.5, 2.09), (-.46, 2.05), (0, 2.05)], "RM_WOOD", True, col)
    for a, b in ((-1.44, -.92), (-.9, -.38)):
        detail.bevel_box(m, a, b, -.478, -.46, .1, 2.0, "RM_WOOD", .006, (.68, .53, .43))
        for z0, z1 in ((.2, .8), (.95, 1.85)):
            detail.sweep(m, [(a + .08, z0), (b - .08, z0), (b - .08, z1), (a + .08, z1)], [(0, 0), (.01, .016), (.03, .016), (.045, 0)], -.478, "RM_WOOD", col)
    for x in (-.97, -.85):
        m.tube([(x, -.478, .95), (x, -.505, .95), (x, -.505, 1.1), (x, -.478, 1.1)], .007, "RAILBRASS", 6)
    detail.bevel_box(m, -1.36, -.7, -.4, -.08, 2.12, 2.32, "VN_SEAT", .03, (.5, .33, .22))
    for x in (-1.22, -.86):
        m.box(x, x + .035, -.405, -.075, 2.118, 2.325, "VN_SEAT", (.25, .16, .1))
        m.box(x + .004, x + .031, -.412, -.404, 2.2, 2.24, "RAILBRASS")
    folded(m, r, -.66, -.08, 2.12, .26, 4)
    detail.bevel_box(m, -.24, .98, -.45, 0, .1, .86, "RM_WOOD", .012, col)
    for x in (-.2, .9):
        for y in (-.42, -.07):
            detail.turned(m, x + .02, y + .02, 0, [(.018, 0), (.03, .06), (.03, .1)], "RM_WOOD", 10)
    drawers(m, -.22, .96, -.45, .12, .84, 3, "RM_WOOD", (.68, .53, .43), across=2)
    detail.bevel_box(m, -.27, 1.01, -.48, 0, .86, .89, "RM_WOOD", .008, col)
    detail.sweep(m, [(.02, 1.05), (.72, 1.05), (.72, 1.85), (.02, 1.85)], [(0, 0), (.012, .03), (.035, .03), (.05, .01)], 0, "RM_WOOD", col)
    m.box(.06, .68, -.008, 0, 1.09, 1.81, "VN_MIRROR", skip="+y")
    # A radio, a brush, a bottle of scent, a photograph.
    painted(m, (.62, .42, .3), lambda: detail.bevel_box(m, .5, .92, -.34, -.1, .89, 1.14, "RM_WOOD", .03))
    m.box(.54, .74, -.345, -.34, .93, 1.1, "HESSIAN" if False else "RM_CLOTH", (.6, .5, .34))
    detail.turned(m, .84, -.34, 1.05, [(.045, 0), (.045, .012), (.02, .014), (.02, .03), (0, .03)], "RAILBRASS", 16, "y")
    m.box(.77, .9, -.345, -.34, .93, .97, "VN_SCREEN", skip="+y")
    bottle(m, r, -.12, -.2, .89, .025, .12)
    bottle(m, r, -.04, -.14, .89, .03, .15)
    picture(m, r, .14, .895, .2, .24, -.12)
    painted(m, (.75, .7, .62), lambda: detail.bevel_box(m, .16, .4, -.4, -.28, .89, .9, "RM_CLOTH", .003))
    for k in range(4):  # a robe and a hat behind it on the wall
        m.tube([(1.12 + .1 * k, -.01, 1.75), (1.12 + .1 * k, -.07, 1.75), (1.12 + .1 * k, -.075, 1.79)], .006, "IRON", 5)
    n = (16, 8, 4, 2)[detail.LOD]
    for flip in (1, -1):
        m.grid(lambda u, v: (1.22 + flip * (u - .5) * (.12 + .3 * (1 - v)), -.06 - (.05 * math.sin(math.pi * u) + .02 * math.sin(13 * u)) * (1 if flip > 0 else 0), .55 + 1.2 * v), n, 5, "RM_CLOTH", (.36, .12, .16))
    painted(m, (.7, .58, .36), lambda: detail.turned(m, 1.4, -.06, 1.72, [(.0, -.09), (.06, -.08), (.085, -.02), (.17, .0), (.17, .008), (0, .01)], "WICKER", 20, "y"))
    return shut(m, (-1.48, -.34, -.48, 0, 2.1), (-.27, 1.0, -.48, 0, 1.1))


def parlour():
    """The living side: a low cabinet with a player, books, plants and pictures over it."""
    r = random.Random(1530)
    m = Mesh()
    col = (.75, .6, .48)
    detail.bevel_box(m, -1.42, .62, -.42, 0, .1, .6, "RM_WOOD", .012, col)
    for x in (-1.36, -.4, .52):
        for y in (-.38, -.06):
            detail.turned(m, x, y, 0, [(.014, 0), (.024, .1)], "RM_WOOD", 9)
    for i in range(3):  # reeded sliding doors
        a = -1.4 + .67 * i
        detail.bevel_box(m, a, a + .66, -.432, -.42, .13, .57, "RM_WOOD", .004, (.85, .7, .56))
        for k in range(fine(20)):
            m.tube([(a + .03 + .032 * k, -.433, .16), (a + .03 + .032 * k, -.433, .54)], .009, "RM_WOOD", 5)
    detail.bevel_box(m, -1.2, -.72, -.36, -.06, .6, .7, "RM_WOOD", .012, (.42, .34, .29))  # the player: a turntable, an arm, a horn
    detail.turned(m, -.98, -.21, .7, [(.13, 0), (.135, .006), (.13, .012), (0, .012)], "VN_DARKM", 28)
    detail.turned(m, -.98, -.21, .712, [(.04, 0), (.04, .002), (0, .002)], "VN_CRIMSON", 16)
    m.tube([(-.78, -.12, .7), (-.78, -.12, .75), (-.86, -.18, .735), (-.92, -.2, .722)], .006, "RM_STEEL", 6)
    detail.turned(m, -.52, -.2, .6, [(.09, 0), (.1, .05), (.05, .14), (.03, .22), (.045, .26), (.04, .26), (.025, .22)], "VN_NAVY", 20)  # a vase
    for k in range(fine(9)):
        q, l = 2.4 * k, .3 + .02 * (k % 4)
        m.tube([(-.52, -.2, .82), (-.52 + .06 * math.cos(q), -.2 + .05 * math.sin(q), .95), (-.52 + .16 * math.cos(q), -.2 + .1 * math.sin(q), .85 + l)], .003, "LEAF", 4)
        painted(m, (.75, .3, .12) if k % 2 else (.8, .7, .5), lambda: m.ball(-.52 + .16 * math.cos(q), -.2 + .1 * math.sin(q), .86 + l, .024, .024, .018, "RM_CLOTH", 8, 5))
    books(m, r, -.2, .4, -.06, .6, .24)
    lamp(m, .5, -.2, .6, .5)
    plant(m, r, 1.08, -.24, .0, 1.75)
    picture(m, r, -1.3, 1.2, .7, .5)
    picture(m, r, -.46, 1.42, .3, .4)
    picture(m, r, -.05, 1.3, .44, .34)
    detail.bevel_box(m, .55, 1.4, -.2, 0, 1.56, 1.585, "RM_WOOD", .005, col)
    for x in (.66, 1.28):
        m.bar((x, -.015, 1.4), (x, -.17, 1.56), .009, "IRON")
    books(m, r, .6, .95, -.015, 1.585, .2)
    jar(m, r, 1.06, -.1, 1.585, .05, .16)
    detail.turned(m, 1.25, -.1, 1.67, [(.0, -.03), (.075, -.03), (.08, .02), (.07, .026), (.0, .024)], "RAILBRASS", 22, "y")  # a clock
    m.box(1.248, 1.252, -.13, -.126, 1.67, 1.72, "VN_DARKM")
    m.box(1.25, 1.285, -.13, -.126, 1.668, 1.672, "VN_DARKM")
    return shut(m, (-1.42, .62, -.43, 0, .7), (.86, 1.3, -.44, -.04, .6))


def table_home():
    """A meal for two on a rug: cloth, plates, a pot, bread; two chairs."""
    r = random.Random(1540)
    m = Mesh()
    n = (24, 12, 4, 1)[detail.LOD]
    m.grid(lambda u, v: (-1.4 + 2.8 * u, -.95 + 1.9 * v, .034 + .004 * math.sin(9 * u) * math.sin(7 * v)), n, n, "RM_CLOTH", (.36, .12, .09))
    for a, w, c in ((.06, .05, (.7, .56, .34)), (.15, .02, (.14, .2, .26)), (.2, .09, (.5, .2, .12))):  # borders of the weave
        for x0, x1, y0, y1 in ((a, 1 - a, a, a + w), (a, 1 - a, 1 - a - w, 1 - a), (a, a + w * .7, a + w, 1 - a - w), (1 - a - w * .7, 1 - a, a + w, 1 - a - w)):
            m.grid(lambda u, v: (-1.4 + 2.8 * (x0 + (x1 - x0) * u), -.95 + 1.9 * (y0 + (y1 - y0) * v), .0385 + .004 * math.sin(9 * (x0 + (x1 - x0) * u)) * math.sin(7 * (y0 + (y1 - y0) * v))), max(1, n // 2), 1, "RM_CLOTH", c)
    for x in (-.48, .48):
        for y in (-.3, .3):
            detail.turned(m, x, y, .012, [(.02, 0), (.024, .3), (.035, .6), (.035, .7)], "RM_WOOD", 10)
    detail.bevel_box(m, -.54, .54, -.36, .36, .64, .7, "RM_WOOD", .006, STAIN)
    detail.bevel_box(m, -.62, .62, -.42, .42, .71, .738, "RM_WOOD", .01, (.8, .66, .54))
    # The cloth lies over it cornerwise and hangs a hand down.
    nn = (30, 15, 6, 2)[detail.LOD]
    def cloth(u, v):
        x, y = -.75 + 1.5 * u, -.55 + 1.1 * v
        ox, oy = max(0, abs(x) - .625), max(0, abs(y) - .425)
        drop = math.hypot(ox, oy)
        z = .743 - .95 * drop
        return math.copysign(min(abs(x), .63 + .012 * math.sin(20 * y)), x), math.copysign(min(abs(y), .43 + .012 * math.sin(20 * x)), y), z
    m.grid(cloth, nn, nn, "RM_CLOTH", (.8, .74, .62))
    for x, c in ((-.38, (.45, .2, .06)), (.38, (.36, .32, .08))):
        plate(m, x, 0, .745, .12, c)
        m.tube([(x, -.17, .75), (x + .15 * (1 if x < 0 else -1), -.17, .75)], .005, "RM_STEEL", 6)
        detail.turned(m, x * .75, .2, .745, [(.03, 0), (.036, .1), (.034, .1), (.029, .01), (0, .008)], "VN_ROOFGLASS", 14)
    painted(m, (.2, .3, .34), lambda: detail.turned(m, .03, .04, .745, [(.1, 0), (.125, .03), (.125, .1), (.13, .105), (.12, .12), (.03, .14), (.02, .16), (0, .165)], "VN_ENAMEL", 24))
    detail.bevel_box(m, -.16, .12, -.3, -.14, .745, .76, "RM_WOOD", .005, (.95, .8, .62))
    painted(m, (.6, .36, .14), lambda: m.ball(-.04, -.22, .79, .11, .06, .05, "GOODS", 16, 9))
    for s in (-1, 1):
        chair(m, s * .98, 0, s)
    return shut(m, (-.63, .63, -.43, .43, .75), (-1.2, -.76, -.22, .22, .46), (.76, 1.2, -.22, .22, .46))


def settee():
    """A settee against the wall with loose cushions, a blanket over its arm, a standing lamp."""
    r = random.Random(1550)
    m = Mesh()
    dye = (.2, .3, .28)
    detail.bevel_box(m, -1.0, 1.0, -.8, -.04, .12, .3, "RM_WOOD", .012, STAIN)
    for x in (-.94, .9):
        for y in (-.76, -.12):
            detail.turned(m, x + .02, y, 0, [(.016, 0), (.028, .12)], "RM_WOOD", 10)
    for i in range(3):
        a = -.86 + .573 * i
        cushion(m, a + .006, a + .567, -.82, -.2, .3, .16, "RM_CLOTH", dye, 14)
        nn = max(2, 14 >> detail.LOD)
        m.grid(lambda u, v: (a + .006 + .561 * u, -.2 - .13 * min(soft(u), soft(v)) + .08 * v, .4 + .46 * v), nn, nn, "RM_CLOTH", dye)
    m.box(-.9, .9, -.14, -.03, .3, .86, "RM_CLOTH", dye)
    for s in (-1, 1):
        detail.bevel_box(m, min(s * .86, s * 1.04), max(s * .86, s * 1.04), -.82, -.03, .28, .62, "RM_CLOTH", .06, dye)
    for x, c in ((-.62, (.66, .34, .1)), (.6, (.75, .7, .56))):
        cushion(m, x - .21, x + .21, -.5, -.24, .47, .3, "RM_CLOTH", c, 12)
    painted(m, (.5, .15, .12), lambda: m.grid(lambda u, v: (.84 + .22 * math.sin(math.pi * v) ** .4 * (1 if v < 2 else 1) - .1 + .11 * (v - .5) * 2, -.72 + .36 * u, .64 + .02 * math.sin(math.pi * v) - (.3 * max(0, abs(v - .5) - .3) / .2)), 6, 14, "RM_CLOTH"))
    detail.turned(m, 1.28, -.3, 0, [(.15, 0), (.15, .02), (.03, .04), (.013, .07), (.013, 1.5), (0, 1.5)], "RAILBRASS", 20)
    painted(m, (.82, .7, .5), lambda: detail.turned(m, 1.28, -.3, 1.42, [(.2, 0), (.12, .26), (.115, .26), (.195, 0)], "SHADE", 26))
    detail.turned(m, 1.28, -.3, 1.47, [(0, 0), (.035, .03), (.04, .08), (.02, .12), (0, .12)], "BULBGLASS", 12)
    picture(m, r, -.7, 1.25, .8, .5)
    picture(m, r, .3, 1.34, .36, .46)
    return shut(m, (-1.05, 1.05, -.83, 0, .5), (-1.0, 1.0, -.2, 0, .88), (1.14, 1.42, -.44, -.16, 1.5))


# ---- offices --------------------------------------------------------------------------------------------------------------------------

def swivel(m, x, y, s):
    """A clerk's chair, its back on the side s of y."""
    for k in range(5):
        a = TAU * k / 5 + .3
        m.bar((x, y, .1), (x + .26 * math.cos(a), y + .26 * math.sin(a), .07), .016, "VN_STEEL")
        m.ball(x + .26 * math.cos(a), y + .26 * math.sin(a), .032, .03, .018, .03, "VN_DARKM", 9, 6)
    m.tube([(x, y, .08), (x, y, .4)], .022, "RM_STEEL", 10)
    detail.bevel_box(m, x - .22, x + .22, y - .21, y + .21, .39, .41, "VN_DARKM", .006)
    cushion(m, x - .24, x + .24, y - .23, y + .23, .41, .06, "VN_SEAT", (.32, .2, .14), 12)
    n = max(2, 12 >> detail.LOD)
    for f in (1, -1):
        m.grid(lambda u, v: (x + f * (.21 - .42 * u) * (1 - .12 * v), y + s * (.25 + .05 * v + .035 * math.cos(3 * (u - .5)) + (.0 if f > 0 else .035)) , .56 + .44 * v), n, n, "VN_SEAT", (.32, .2, .14))
    m.tube([(x, y + s * .1, .4), (x, y + s * .3, .42), (x, y + s * .325, .62)], .014, "VN_STEEL", 8)


def desk():
    """A clerk's desk seen from the front: a terminal, trays of paper, a lamp, a telephone; whoever works there sits at +y."""
    r = random.Random(1600)
    m = Mesh()
    col = (.72, .6, .5)
    for a, b in ((-.76, -.36), (.36, .76)):
        detail.bevel_box(m, a, b, -.34, .34, .06, .71, "RM_WOOD", .01, col)
        m.box(a + .03, b - .03, -.31, .31, 0, .06, "VN_DARKM")
        for j in range(3):
            z0, z1 = .08 + .21 * j, .27 + .21 * j
            detail.bevel_box(m, a + .015, b - .015, .34, .356, z0, z1, "RM_WOOD", .005, (.82, .7, .58))
            if detail.LOD < 2:
                m.tube([((a + b) / 2 - .05, .356, z1 - .05), ((a + b) / 2 - .05, .378, z1 - .05), ((a + b) / 2 + .05, .378, z1 - .05), ((a + b) / 2 + .05, .356, z1 - .05)], .006, "RAILBRASS", 6)
    detail.bevel_box(m, -.36, .36, -.33, -.3, .2, .71, "RM_WOOD", .006, col)
    for a in (-.7, -.24, .22):
        detail.sweep(m, [(a, .14), (a + .46, .14), (a + .46, .66), (a, .66)], [(0, 0), (.01, .014), (.03, .014), (.045, 0)], -.34, "RM_WOOD", (.82, .7, .58))
    detail.bevel_box(m, -.82, .82, -.4, .4, .71, .745, "RM_WOOD", .01, (.8, .68, .56))
    m.box(-.45, .45, -.05, .36, .745, .748, "VN_SEAT", (.16, .26, .22))
    # The terminal, its keys.
    detail.bevel_box(m, -.62, -.2, -.33, -.02, .745, .775, "VN_GREY", .01)
    detail.bevel_box(m, -.6, -.22, -.34, -.04, .8, 1.12, "VN_GREY", .03)
    m.box(-.45, -.37, -.22, -.14, .77, .81, "VN_DARKM")
    m.box(-.56, -.26, -.04, -.036, .84, 1.08, "VN_SCREEN", skip="-y")
    for k in range(fine(6)):
        m.box(-.55, -.27, -.342, -.339, .9 + .028 * k, .912 + .028 * k, "VN_DARKM")
    detail.bevel_box(m, -.58, -.18, .06, .2, .748, .772, "VN_GREY", .006)
    for i in range(10):
        for j in range(3):
            if detail.LOD == 0:
                m.box(-.565 + .037 * i, -.535 + .037 * i, .075 + .04 * j, .105 + .04 * j, .772, .78, "VN_ENAMEL", (.78, .76, .7))
    # Paper: two trays, sheets on the blotter, a stack that leans.
    for z in (.75, .83):
        m.box(.34, .7, -.32, -.06, z, z + .006, "RM_STEEL")
        for a, b, c, d in ((.34, .7, -.325, -.32), (.34, .345, -.32, -.06), (.695, .7, -.32, -.06)):
            m.box(a, b, c, d, z, z + .05, "RM_STEEL")
        for k in range(3):
            s = r.uniform(.78, .92)
            painted(m, (s, s * .97, s * .88), lambda: m.box(.37 + r.uniform(-.01, .01), .66, -.3, -.08, z + .006 + .008 * k, z + .012 + .008 * k, "VN_PAPER"))
    for k in range(4):
        x, y, q, s = .02 + .06 * k, .08 + .05 * (k % 3), r.uniform(-.3, .3), r.uniform(.74, .92)
        c, d = math.cos(q), math.sin(q)
        at = lambda u, v: (x + .2 * u * c - .27 * v * d, y + .2 * u * d + .27 * v * c - .1, .7495 + .0012 * k)
        painted(m, (s, s * .97, s * .88), lambda: m.face([at(0, 0), at(1, 0), at(1, 1), at(0, 1)], "VN_PAPER"))
        for j in range(fine(6)):
            painted(m, (.16, .16, .2), lambda: m.face([(lambda p: (p[0], p[1], p[2] + .0004))(at(*w)) for w in ((.12, .85 - .1 * j), (.12, .82 - .1 * j), (.55 + .3 * r.random(), .82 - .1 * j), (.55 + .3 * r.random(), .85 - .1 * j))][::1], "VN_PAPER"))
    # Lamp on two arms, telephone, mug, pens.
    detail.turned(m, .72, .22, .745, [(.07, 0), (.075, .012), (.02, .02), (.02, .03), (0, .03)], "VN_DARKM", 18)
    m.tube([(.72, .22, .76), (.76, .12, 1.0), (.6, .08, 1.18)], .008, "RAILBRASS", 8)
    detail.shade(m, .56, .08, 1.05, .1, .12, "VN_ENAMEL", 20)
    detail.turned(m, .56, .08, 1.06, [(0, 0), (.03, .015), (.03, .05), (0, .06)], "BULBGLASS", 10)
    detail.bevel_box(m, .02, .24, -.34, -.18, .745, .8, "VN_DARKM", .02)
    m.tube([(.02, -.26, .83), (.05, -.26, .845), (.21, -.26, .845), (.24, -.26, .83)], [.026, .014, .014, .026], "VN_DARKM", 10)
    detail.turned(m, .13, -.2, .8, [(.04, 0), (.035, .008), (0, .008)], "RM_STEEL", 16)
    painted(m, (.55, .18, .1), lambda: detail.turned(m, -.08, -.2, .745, [(.032, 0), (.036, .08), (.034, .08), (.03, .012), (0, .01)], "VN_ENAMEL", 14))
    detail.turned(m, -.1, -.32, .745, [(.03, 0), (.03, .09), (.027, .09), (.027, .01), (0, .01)], "RAILBRASS", 12)
    for k in range(fine(5)):
        m.tube([(-.1, -.32, .76), (-.1 + .02 * math.cos(k * 1.4), -.32 + .02 * math.sin(k * 1.4), .9)], .003, ("RM_WOOD", "VN_CRIMSON")[k % 2], 5)
    swivel(m, 0, .82, 1)
    return shut(m, (-.82, .82, -.4, .4, .78), (-.24, .24, .58, 1.1, .5))


def files():
    """Cabinets of steel drawers, binders to the ceiling over them, boxes on top."""
    r = random.Random(1610)
    m = Mesh()
    for i in range(6):
        a = -1.48 + .494 * i
        t = (.44, .48, .46) if i % 3 else (.5, .5, .44)
        painted(m, t, lambda: detail.bevel_box(m, a, a + .488, -.46, 0, .03, 1.04, "RM_STEEL", .008))
        for j in range(3):
            z0, z1 = .06 + .325 * j, .375 + .325 * j
            painted(m, tuple(1.12 * q for q in t), lambda: detail.bevel_box(m, a + .015, a + .473, -.474, -.46, z0, z1, "RM_STEEL", .005))
            if detail.LOD < 2:
                m.tube([(a + .17, -.474, z1 - .12), (a + .17, -.5, z1 - .12), (a + .32, -.5, z1 - .12), (a + .32, -.474, z1 - .12)], .007, "RAILBRASS", 6)
                m.box(a + .18, a + .31, -.478, -.474, z1 - .08, z1 - .035, "RM_STEEL")
                painted(m, (.85, .82, .72), lambda: m.box(a + .19, a + .3, -.4795, -.478, z1 - .073, z1 - .042, "VN_PAPER", skip="+y"))
    m.box(-1.48, 1.48, -.42, 0, 0, .03, "VN_DARKM")
    detail.bevel_box(m, -1.5, 1.5, -.48, 0, 1.04, 1.075, "RM_WOOD", .008, (.72, .6, .5))
    for x in (-1.5, -.52, .48, 1.465):
        m.box(x, x + .035, -.33, 0, 1.075, 2.5, "RM_WOOD", (.72, .6, .5))
    m.box(-1.5, 1.5, -.02, 0, 1.075, 2.5, "RM_WOOD", (.55, .46, .38), skip="+y")
    for z in (1.42, 1.78, 2.14, 2.5):
        detail.bevel_box(m, -1.5, 1.5, -.34, 0, z, z + .025, "RM_WOOD", .005, (.72, .6, .5))
    for i, z in enumerate((1.075, 1.445, 1.805, 2.165)):
        for a, b in ((-1.45, -.54), (-.47, .46), (.53, 1.45)):
            if r.random() < .8:
                binders(m, r, a, b, -.03, z)
            else:
                carton(m, r, a + .05, -.03, z, .36, .28, .22)
                carton(m, r, a + .46, -.03, z, .3, .28, .26)
    for x in (-1.3, -.2, .7):
        carton(m, r, x, -.02, 2.525, .45, .3, r.uniform(.2, .3))
    return shut(m, (-1.5, 1.5, -.48, 0, 2.55))


def board():
    """A wall one plans on: a chart of the harbour with pins, a clock, a low bench of drawers, a plant, a water jar."""
    r = random.Random(1620)
    m = Mesh()
    detail.sweep(m, [(-1.3, 1.05), (.5, 1.05), (.5, 2.3), (-1.3, 2.3)], [(0, 0), (.015, .03), (.04, .03), (.055, .008)], 0, "RM_WOOD", (.6, .5, .42))
    m.box(-1.25, .45, -.01, 0, 1.1, 2.25, "VN_PAPER", (.62, .66, .6), skip="+y")
    n = (40, 20, 8, 2)[detail.LOD]
    shore = lambda u, k: .3 + .1 * k + .09 * math.sin(5 * u + k) + .035 * math.sin(17 * u + 2 * k) + .02 * math.sin(41 * u)
    for k, c in enumerate(((.7, .64, .46), (.62, .58, .38), (.52, .5, .34))):  # land in three heights
        m.grid(lambda u, v: (-1.24 + 1.68 * u, -.0112 - .0006 * k, 1.11 + (shore(u, k) + (1 - shore(u, k)) * v) * 1.13), n, 1, "VN_PAPER", c)
    for k in range(fine(9)):  # streets, and pins with a thread between them
        a, b = r.uniform(.05, .6), r.uniform(.45, .8)
        m.bar((-1.24 + 1.68 * a, -.0135, 1.11 + 1.13 * b), (-1.24 + 1.68 * (a + r.uniform(.2, .38)), -.0135, 1.11 + 1.13 * min(.97, b + r.uniform(-.12, .2))), .003, "VN_CRIMSON" if k % 3 == 0 else "VN_DARKM")
    pins = [(r.uniform(-1.1, .3), r.uniform(1.5, 2.15)) for _ in range(fine(8))]
    for x, z in pins:
        m.ball(x, -.028, z, .012, .012, .012, "VN_CRIMSON", 8, 6)
        m.bar((x, -.01, z), (x, -.028, z), .002, "RM_STEEL")
    for (a, b), (c, d) in zip(pins, pins[1:]):
        m.tube([(a, -.02, b), ((a + c) / 2, -.02, (b + d) / 2 - .02), (c, -.02, d)], .0018, "VN_CRIMSON", 4)
    detail.turned(m, .98, 0, 1.95, [(.0, 0), (.2, 0), (.21, .02), (.2, .045), (.18, .045), (.175, .03), (0, .03)], "VN_DARKM", 30, "y")
    painted(m, (.86, .84, .76), lambda: detail.turned(m, .98, 0, 1.95, [(.176, .031), (0, .031)], "VN_ENAMEL", 30, "y"))
    for k in range(12):
        a = TAU * k / 12
        m.bar((.98 + .14 * math.sin(a), -.033, 1.95 + .14 * math.cos(a)), (.98 + .165 * math.sin(a), -.033, 1.95 + .165 * math.cos(a)), .004, "VN_DARKM")
    for a, l in ((1.1, .09), (4.4, .14)):
        m.bar((.98, -.037, 1.95), (.98 + l * math.sin(a), -.037, 1.95 + l * math.cos(a)), .005, "VN_DARKM")
    detail.bevel_box(m, -1.4, .6, -.44, 0, .08, .78, "RM_WOOD", .012, (.72, .6, .5))
    m.box(-1.36, .56, -.4, 0, 0, .08, "VN_DARKM")
    drawers(m, -1.38, .58, -.44, .1, .76, 4, "RM_WOOD", (.82, .7, .58), across=3)
    detail.bevel_box(m, -1.43, .63, -.47, 0, .78, .81, "RM_WOOD", .008, (.72, .6, .5))
    for k in range(6):  # rolled plans, a stack of forms
        c = r.uniform(.72, .9)
        painted(m, (c, c * .97, c * .86), lambda: m.tube([(-1.25 + .02 * k, -.12 - .055 * (k % 3), .84 + .05 * (k // 3)), (-.45 + .03 * k, -.12 - .055 * (k % 3), .84 + .05 * (k // 3))], .024, "VN_PAPER", 12))
    for k in range(5):
        painted(m, (.84, .8, .7), lambda: detail.bevel_box(m, -.2 + .01 * (k % 3), .1 + .01 * (k % 2), -.36, -.14, .81 + .022 * k, .83 + .022 * k, "VN_PAPER", .003))
    detail.turned(m, .36, -.22, .81, [(.08, 0), (.085, .02), (.05, .04), (.05, .1), (.12, .16), (.12, .36), (.04, .42), (.04, .46), (0, .46)], "VN_ROOFGLASS", 20)
    plant(m, r, 1.08, -.24, 0, 1.9)
    return shut(m, (-1.43, .63, -.47, 0, .9), (.86, 1.3, -.46, -.02, .6))


# ---- workshops ----------------------------------------------------------------------------------------------------------------------------

def tools(m, r, x0, x1, z0, z1, y=0.0):
    """Hand tools on a board, each on its hook."""
    m.box(x0, x1, y - .02, y, z0, z1, "RM_WOOD", (.6, .52, .46), skip="+y")
    for z in (z0, z1 - .03):
        m.box(x0, x1, y - .035, y, z, z + .03, "RM_WOOD", (.45, .38, .33))
    x = x0 + .1
    k = 0
    while x < x1 - .08 and detail.LOD < 3:
        z = z1 - .12
        for row in range(2 if z1 - z0 > .7 else 1):
            z = z1 - .12 - row * (z1 - z0) / 2
            m.tube([(x, y - .02, z), (x, y - .05, z), (x, y - .055, z + .015)], .004, "RM_STEEL", 4)
            t = (k + row * 3) % 6
            if t == 0:  # a hammer
                m.tube([(x, y - .04, z - .01), (x, y - .04, z - .3)], .013, "RM_WOOD", 7)
                detail.bevel_box(m, x - .06, x + .05, y - .058, y - .024, z - .03, z + .01, "IRON", .006)
            elif t == 1:  # a spanner
                m.bar((x, y - .034, z - .02), (x, y - .034, z - .24), .009, "RM_STEEL")
                for q in (z, z - .26):
                    detail.turned(m, x, y - .024, q, [(.014, 0), (.014, .02), (.03, .02), (.03, 0)], "RM_STEEL", 12, "y")
            elif t == 2:  # a saw
                m.face([(x - .03, y - .035, z), (x - .045, y - .035, z - .34), (x + .02, y - .035, z - .34), (x + .05, y - .035, z)], "RM_STEEL")
                m.face([(x - .03, y - .034, z), (x + .05, y - .034, z), (x + .02, y - .034, z - .34), (x - .045, y - .034, z - .34)], "RM_STEEL")
                detail.bevel_box(m, x - .04, x + .06, y - .05, y - .022, z - .03, z + .08, "RM_WOOD", .012, (.7, .45, .3))
            elif t == 3:  # tongs
                for s in (-1, 1):
                    m.tube([(x + s * .03, y - .036, z), (x + s * .025, y - .036, z - .14), (x - s * .012, y - .036, z - .2), (x - s * .02, y - .036, z - .28)], .008, "IRON", 6)
            elif t == 4:  # a coil of lead
                for q in range(3):
                    detail_ring(m, x, y - .04 - .012 * q, z - .1, .085, .008, "CABLE")
            else:  # a file
                m.bar((x, y - .034, z - .1), (x, y - .034, z - .32), .008, "RM_STEEL")
                painted(m, (.75, .35, .12), lambda: m.tube([(x, y - .034, z), (x, y - .034, z - .1)], .014, "RM_WOOD", 8))
        x += .155 * (1 if detail.LOD < 2 else 2)
        k += 1


def detail_ring(m, x, y, z, r, t, mat):
    n = 18 if detail.LOD == 0 else 10
    m.tube([(x + r * math.cos(TAU * i / n), y, z + r * math.sin(TAU * i / n)) for i in range(n + 1)], t, mat, 5)


def workbench():
    """A mechanic's bench: scarred planks, a vice, a lamp on an arm, drawers, the tools over it. One stands before it."""
    r = random.Random(1700)
    m = Mesh()
    for k in range(4):
        s = .72 + .07 * (k % 3)
        detail.bevel_box(m, -1.5, 1.5, -.5 + .125 * k + .002, -.375 + .125 * k - .002, .86, .92, "RM_WOOD", .006, (s, s * .92, s * .84))
    for x in (-1.46, -.42, .52, 1.36):
        for y in (-.46, -.1):
            m.box(x, x + .09, y, y + .09, 0, .86, "RM_WOOD", (.62, .54, .46))
    m.box(-1.46, 1.46, -.42, -.03, .2, .235, "RM_WOOD", (.62, .54, .46))
    painted(m, (.2, .3, .27), lambda: detail.bevel_box(m, .6, 1.36, -.47, -.02, .24, .84, "RM_STEEL", .01))
    drawers(m, .62, 1.34, -.47, .26, .82, 4, "RM_STEEL", (.26, .38, .34), "RM_STEEL")
    for x in (-1.3, -.86):
        carton(m, r, x, -.06, .235, .36, .32, r.uniform(.2, .34))
    detail.turned(m, -.1, -.25, .235, [(.13, 0), (.14, .02), (.14, .3), (.12, .33), (.03, .36), (.03, .39), (0, .39)], "RUST", 20)
    # The vice.
    x = -1.05
    detail.bevel_box(m, x - .1, x + .1, -.44, -.2, .92, .96, "IRON", .01)
    detail.bevel_box(m, x - .06, x + .06, -.4, -.22, .96, 1.05, "IRON", .015)
    for y in (-.42, -.54):
        detail.bevel_box(m, x - .09, x + .09, y - .02, y + .03, 1.02, 1.15, "IRON", .012)
        m.box(x - .08, x + .08, y + (.03 if y < -.5 else -.024), y + (.034 if y < -.5 else -.02), 1.08, 1.145, "RM_STEEL")
    m.tube([(x, -.3, 1.03), (x, -.68, 1.03)], .016, "RM_STEEL", 10)
    m.tube([(x - .12, -.67, 1.03), (x + .12, -.67, 1.03)], .008, "RM_STEEL", 8)
    # On the bench: something open, tins, an oil can, rags, a lamp.
    painted(m, (.42, .44, .4), lambda: detail.bevel_box(m, -.5, .0, -.42, -.12, .92, 1.0, "RM_STEEL", .012))
    m.box(-.46, -.04, -.39, -.15, 1.0, 1.003, "VN_DARKM", skip="-z")
    for k in range(fine(10)):
        q = r.uniform(-.42, -.08), r.uniform(-.36, -.18)
        detail.turned(m, *q, 1.0, [(.02, 0), (.02, .02), (.012, .024), (.012, .04), (0, .04)], ("VN_COPPER", "RM_STEEL", "RAILBRASS")[k % 3], 10)
    for k in range(3):
        m.tube([(-.4 + .12 * k, -.2, 1.0), (-.36 + .12 * k, -.28, 1.06 + .01 * k), (-.3 + .1 * k, -.36, 1.0)], .005, ("VN_CRIMSON", "CABLE", "VN_COPPER")[k], 5)
    for k in range(4):
        jar(m, r, .2 + .12 * k, -.1, .92, .045, .12)
    detail.turned(m, .3, -.32, .92, [(.05, 0), (.055, .02), (.05, .07), (.012, .12), (.008, .16), (0, .16)], "RAILBRASS", 14)
    m.tube([(.3, -.32, 1.06), (.36, -.32, 1.14), (.42, -.32, 1.15)], .005, "RAILBRASS", 6)
    painted(m, (.5, .2, .14), lambda: m.grid(lambda u, v: (.62 + .26 * u, -.44 + .22 * v, .925 + .03 * math.sin(6 * u + 2 * v) ** 2 * math.sin(math.pi * v)), 10, 8, "RM_CLOTH"))
    m.tube([(1.3, -.06, .92), (1.3, -.06, 1.35), (1.05, -.2, 1.55), (.9, -.3, 1.45)], .012, "VN_DARKM", 8)
    detail.shade(m, .88, -.31, 1.32, .11, .13, "VN_ENAMEL", 20)
    detail.turned(m, .88, -.31, 1.33, [(0, 0), (.035, .02), (.035, .06), (0, .07)], "BULBGLASS", 10)
    tools(m, r, -1.46, .82, 1.4, 2.35)
    detail.bevel_box(m, -1.5, 1.5, -.26, 0, 2.45, 2.48, "RM_WOOD", .006, (.62, .54, .46))
    x = -1.42
    while x < 1.2 and detail.LOD < 3:
        w = r.uniform(.16, .34)
        carton(m, r, x, -.03, 2.48, w, .22, r.uniform(.12, .28))
        x += w + .05 + (.3 if detail.LOD == 2 else 0)
    return shut(m, (-1.5, 1.5, -.5, 0, .95), (-1.5, 1.5, -.26, 0, 2.5))


def stock_rack():
    """Bars, pipes and boards on arms, drums and coils below."""
    r = random.Random(1710)
    m = Mesh()
    for x in (-1.4, 0, 1.36):
        painted(m, (.3, .36, .4), lambda: m.box(x, x + .05, -.06, 0, 0, 2.5, "RM_STEEL"))
        for z in (.95, 1.3, 1.65, 2.0, 2.35):
            painted(m, (.3, .36, .4), lambda: m.box(x, x + .05, -.45, -.06, z - .04, z, "RM_STEEL"))
            painted(m, (.3, .36, .4), lambda: m.box(x, x + .05, -.46, -.43, z, z + .05, "RM_STEEL"))
    for i, z in enumerate((.95, 1.3, 1.65, 2.0, 2.35)):
        y = -.41
        while y < -.09:
            s = r.uniform(.014, .034)
            a, b = -1.5 + r.uniform(0, .12), 1.5 - r.uniform(0, .3)
            mat = ("RM_STEEL", "VN_COPPER", "RUST", "RM_WOOD", "PIPE")[(i + r.randint(0, 1)) % 5]
            if mat == "RM_WOOD":
                m.box(a, b, y, y + .07, z, z + .03, "RM_WOOD", (.95, .86, .75))
                m.box(a + .05, b - .1, y + .005, y + .065, z + .03, z + .058, "RM_WOOD", (.85, .76, .65))
                y += .08
            else:
                m.tube([(a, y + s, z + s), (b, y + s, z + s)], s, mat, 10 if detail.LOD < 2 else 5)
                y += 2 * s + .006
    for k in range(3):  # drums
        x = -1.15 + .56 * k
        painted(m, ((.16, .26, .3), (.45, .16, .08), (.3, .3, .26))[k], lambda: detail.turned(m, x, -.24, 0, [(.2, 0), (.21, .01), (.205, .03), (.205, .26), (.213, .28), (.205, .3), (.205, .53), (.213, .55), (.205, .57), (.205, .8), (.21, .82), (.2, .83), (.19, .815), (0, .81)], "RM_STEEL", 24))
        detail.turned(m, x + .1, -.24, .81, [(.03, 0), (.03, .02), (0, .02)], "RAILBRASS", 10)
    for k in range(4):  # coils of cable
        for q in range(3):
            detail.ring(m, .85, -.25, .05 + .055 * k + .0 * q, .2 - .03 * q, .017, "CABLE" if k % 2 else "VN_COPPER", 24, 6)
    painted(m, (.3, .4, .36), lambda: detail.bevel_box(m, 1.12, 1.46, -.42, -.06, 0, .42, "RM_STEEL", .01))
    return shut(m, (-1.42, 1.46, -.46, 0, .85), (-1.5, 1.5, -.46, 0, 2.45))


def table_work():
    """A steel table with an engine on it, half taken apart; one stands at either long side."""
    r = random.Random(1720)
    m = Mesh()
    painted(m, (.42, .46, .46), lambda: detail.bevel_box(m, -.9, .9, -.45, .45, .8, .85, "RM_STEEL", .01))
    for x in (-.84, .76):
        for y in (-.4, .32):
            painted(m, (.3, .36, .4), lambda: m.box(x, x + .08, y, y + .08, 0, .8, "RM_STEEL"))
    painted(m, (.36, .4, .4), lambda: m.box(-.84, .84, -.36, .36, .2, .225, "RM_STEEL"))
    # The engine: a block, finned heads, a flywheel, pipes.
    painted(m, (.35, .37, .36), lambda: detail.bevel_box(m, -.5, .14, -.2, .2, .88, 1.14, "IRON", .025))
    for x in (-.4, -.2, 0):
        for s in (-1, 1):
            for k in range((6, 4, 2, 1)[detail.LOD]):
                z = 1.12 + .035 * k * (1 if detail.LOD == 0 else 1.6)
                m.box(x - .07, x + .07, s * (.06 + .035 * k) - .05, s * (.06 + .035 * k) + .05, z, z + .02, "RM_STEEL")
            m.tube([(x, s * .2, 1.02), (x, s * .3, 1.0), (x, s * .32, .9)], .018, "VN_COPPER", 8)
    for s in (-1, 1):
        m.tube([(-.5, s * .32, .9), (.05, s * .32, .9), (.24, s * .3, .92)], .026, "RUST", 10)
    detail.turned(m, .16, 0, 1.0, [(.04, -.02), (.19, -.02), (.2, -.0), (.2, .03), (.18, .035), (.17, .01), (.06, .01), (.05, .05), (0, .05)], "IRON", 30, "x") if False else None
    n = 28 if detail.LOD == 0 else 14
    for rr, x0, x1, mat in ((.2, .15, .19, "IRON"), (.06, .19, .24, "RM_STEEL")):
        ring = [(rr * math.cos(TAU * i / n), rr * math.sin(TAU * i / n)) for i in range(n)]
        for i in range(n):
            (a, b), (c, d) = ring[i], ring[(i + 1) % n]
            m.face([(x0, a, 1.03 + b), (x1, a, 1.03 + b), (x1, c, 1.03 + d), (x0, c, 1.03 + d)], mat)
            m.face([(x1, 0, 1.03), (x1, a * 1, 1.03 + b), (x1, c, 1.03 + d)][::-1], mat)
            m.face([(x0, 0, 1.03), (x0, a, 1.03 + b), (x0, c, 1.03 + d)], mat)
    for x in (-.44, .02):
        detail.bevel_box(m, x, x + .1, -.24, .24, .85, .89, "RM_WOOD", .006)
    # What came off it lies in order on a cloth.
    painted(m, (.62, .56, .44), lambda: m.grid(lambda u, v: (.32 + .52 * u, -.38 + .74 * v, .853 + .004 * math.sin(9 * u + 5 * v)), 8, 8, "RM_CLOTH"))
    for i in range(3):
        for j in range(4):
            if detail.LOD < 2:
                x, y = .4 + .17 * i, -.28 + .18 * j
                mat = ("RM_STEEL", "VN_COPPER", "RAILBRASS")[(i + j) % 3]
                s = r.uniform(.7, 1.2)
                detail.turned(m, x, y, .858, [(.03 * s, 0), (.03 * s, .015), (.016 * s, .02), (.016 * s, .05 * s), (0, .05 * s)] if (i + 2 * j) % 3 else [(.045 * s, 0), (.045 * s, .012), (.025 * s, .012), (.025 * s, 0)], mat, 14)
    for y in (-.4, .4):
        m.bar((-.8, y * .8, .86), (-.58, y * .85, .86), .008, "RM_STEEL")
        m.bar((-.8, y * .62, .86), (-.6, y * .6, .86), .01, "RM_WOOD")
    detail.turned(m, -.7, .0, .85, [(.09, 0), (.1, .06), (.095, .06), (.08, .01), (0, .01)], "RM_STEEL", 20)
    for k in range(3):
        carton(m, r, -.75 + .5 * k, .3, .225, .36, .5, r.uniform(.18, .34))
    return shut(m, (-.9, .9, -.45, .45, .86), (-.5, .24, -.3, .3, 1.3))


def machine():
    """A lathe along the wall and a pillar drill beside it, swarf underneath."""
    r = random.Random(1730)
    m = Mesh()
    green = (.2, .32, .28)
    for x in (-1.4, -.05):
        painted(m, green, lambda: detail.bevel_box(m, x, x + .34, -.46, -.04, 0, .74, "RM_STEEL", .02))
        painted(m, tuple(1.2 * q for q in green), lambda: detail.bevel_box(m, x + .04, x + .3, -.475, -.46, .1, .62, "RM_STEEL", .008))
    painted(m, (.4, .42, .4), lambda: m.box(-1.06, -.05, -.44, -.04, .14, .17, "RM_STEEL"))
    for k in range(fine(40)):
        x, y = r.uniform(-1.0, -.1), r.uniform(-.4, -.1)
        m.tube([(x, y, .17), (x + .02, y + .02, .2), (x + .05, y - .01, .175)], .004, "RM_STEEL", 4)
    for y in (-.4, -.16):
        m.box(-1.4, .28, y, y + .1, .74, .86, "RM_STEEL")
    painted(m, green, lambda: detail.bevel_box(m, -1.42, -.98, -.46, -.05, .86, 1.3, "RM_STEEL", .03))
    for k in range(3):
        detail.turned(m, -1.32 + .13 * k, -.46, 1.2, [(.025, 0), (.025, .02), (.03, .025), (.02, .05), (0, .05)], "VN_DARKM", 12, "y")
    m.box(-1.36, -1.06, -.464, -.46, .96, 1.12, "RAILBRASS", skip="+y")
    c = (-.25, 1.05)
    def drum(x0, x1, rad, mat):
        n = 24 if detail.LOD < 2 else 8
        for i in range(n):
            a, b = TAU * i / n, TAU * (i + 1) / n
            p, q = (c[0] + rad * math.cos(a), c[1] + rad * math.sin(a)), (c[0] + rad * math.cos(b), c[1] + rad * math.sin(b))
            m.face([(x0, *p), (x1, *p), (x1, *q), (x0, *q)], mat)
            m.face([(x1, *c), (x1, *q), (x1, *p)], mat)
            m.face([(x0, *c), (x0, *p), (x0, *q)], mat)
    drum(-.98, -.88, .13, "RM_STEEL")
    drum(-.88, -.84, .06, "IRON")
    drum(-.84, -.2, .028, "RM_STEEL")
    drum(-.2, -.06, .03, "IRON")
    painted(m, green, lambda: detail.bevel_box(m, -.08, .22, -.36, -.14, .86, 1.12, "RM_STEEL", .025))
    detail.ring(m, .1, -.25, .0, .0, .0, "IRON", 3, 3) if False else None
    painted(m, green, lambda: detail.bevel_box(m, -.62, -.38, -.52, -.08, .86, .94, "RM_STEEL", .015))
    detail.bevel_box(m, -.56, -.46, -.42, -.3, .94, 1.04, "IRON", .01)
    detail_ring(m, -.5, -.56, .86, .07, .009, "RM_STEEL")
    m.bar((-.5, -.52, .86), (-.5, -.57, .86), .01, "RM_STEEL")
    m.box(-1.45, .3, -.02, 0, .95, 1.5, "RM_STEEL", (.5, .52, .5), skip="+y")
    # The drill.
    x = .95
    painted(m, (.42, .2, .1), lambda: detail.bevel_box(m, x - .22, x + .22, -.47, -.03, 0, .07, "IRON", .015))
    m.tube([(x, -.14, .07), (x, -.14, 1.75)], .045, "RM_STEEL", 14)
    painted(m, (.42, .2, .1), lambda: detail.bevel_box(m, x - .16, x + .16, -.46, -.1, .8, .84, "IRON", .01))
    painted(m, (.42, .2, .1), lambda: detail.bevel_box(m, x - .13, x + .13, -.46, -.04, 1.4, 1.72, "RM_STEEL", .03))
    m.tube([(x, -.34, 1.4), (x, -.34, 1.18), (x, -.34, 1.12), (x, -.34, 1.0)], [.03, .03, .018, .006], "RM_STEEL", 12)
    for k in range(3):
        a = TAU * k / 3 + .4
        m.bar((x + .13, -.3, 1.46), (x + .15, -.3 + .2 * math.cos(a), 1.46 + .2 * math.sin(a)), .009, "RM_STEEL")
        m.ball(x + .15, -.3 + .2 * math.cos(a), 1.46 + .2 * math.sin(a), .02, .02, .02, "VN_DARKM", 8, 6)
    m.tube([(x + .1, -.05, 1.6), (x + .3, -.02, 1.9), (x + .3, -.015, 2.6)], .011, "CABLE", 6)
    tools(m, r, -1.3, .4, 1.62, 2.1)
    return shut(m, (-1.42, .3, -.5, 0, 1.3), (x - .22, x + .22, -.47, 0, 1.75))


# ---- signs --------------------------------------------------------------------------------------------------------------------------------

def plaque(kind):
    """What hangs beside the door: an office's brass plates, a workshop's cog of neon, a home's number and lantern."""
    m = Mesh()
    m.hulls = []
    if kind == "office":
        for k, (w, h) in enumerate(((.42, .26), (.42, .15), (.42, .15))):
            z = -.55 - (.0, .2, .39)[k]
            detail.bevel_box(m, -w / 2, w / 2, -.03, 0, z - h / 2, z + h / 2, "RM_WOOD", .006, (.4, .32, .27))
            detail.bevel_box(m, -w / 2 + .02, w / 2 - .02, -.04, -.03, z - h / 2 + .02, z + h / 2 - .02, "RAILBRASS", .004)
            for q in range(3 if k == 0 else 2):
                m.box(-w / 2 + .06, w / 2 - .06 - .05 * q, -.0425, -.04, z + h * (.2 - .24 * q) - .012, z + h * (.2 - .24 * q) + .012, "VN_DARKM", skip="+y")
        return m
    if kind == "home":
        m.box(-.1, .1, -.015, 0, -1.2, -1.02, "VN_ENAMEL", (.1, .2, .3))
        m.box(-.085, .085, -.018, -.015, -1.185, -1.035, "VN_ENAMEL", (.84, .84, .78))
        m.box(-.035, -.015, -.02, -.018, -1.165, -1.055, "VN_DARKM")
        m.tube([(.02 + .026 * math.cos(TAU * i / 12), -.02, -1.11 + .05 * math.sin(TAU * i / 12)) for i in range(13)], .006, "VN_DARKM", 5)
        m.tube([(0, 0, -.6), (0, -.18, -.52), (0, -.24, -.6)], .01, "IRON", 7)
        detail.turned(m, 0, -.24, -.86, [(0, 0), (.05, .01), (.075, .03), (.075, .035), (.01, .24), (0, .25)] if False else [(.05, 0), (.07, .015), (.07, .03), (.055, .035)], "IRON", 14)
        detail.turned(m, 0, -.24, -.825, [(.055, 0), (.065, .08), (.05, .16)], "LAMPGLASS", 14)
        detail.turned(m, 0, -.24, -.665, [(.08, 0), (.05, .035), (.015, .06), (0, .065)], "IRON", 14)
        return m
    m.bar((0, 0, .0), (0, -.62, .0), .016, "IRON")
    m.bar((0, 0, -.35), (0, -.45, 0), .01, "IRON")
    c, n = (-.42, -.4), 10
    for s in (-1, 1):
        detail.turned
        k = (40, 20, 10, 6)[detail.LOD]
        rim = [(c[0] + .25 * math.cos(TAU * i / k), c[1] + .25 * math.sin(TAU * i / k)) for i in range(k)]
        m.face([(s * .03, y, z) for y, z in (rim if s > 0 else rim[::-1])], "VN_DARKM")
    for i in range(24 if detail.LOD < 2 else 8):
        q = 24 if detail.LOD < 2 else 8
        a, b = TAU * i / q, TAU * (i + 1) / q
        p, w = (c[0] + .25 * math.cos(a), c[1] + .25 * math.sin(a)), (c[0] + .25 * math.cos(b), c[1] + .25 * math.sin(b))
        m.face([(-.03, *p), (.03, *p), (.03, *w), (-.03, *w)][::-1], "RM_STEEL")
    cog = []
    for i in range(n):
        for t, rr in ((.0, .13), (.28, .13), (.36, .175), (.72, .175), (.8, .13)):
            a = TAU * (i + t) / n
            cog.append((c[0] + rr * math.cos(a), c[1] + rr * math.sin(a)))
    cog.append(cog[0])
    for s in (-1, 1):
        m.tube([(s * .045, y, z) for y, z in cog], .008, "TUBEGLASS", 6)
        m.tube([(s * .045, c[0] + .06 * math.cos(TAU * i / 14), c[1] + .06 * math.sin(TAU * i / 14)) for i in range(15)], .008, "TUBEGLASS", 6)
    for y in (-.3, -.54):
        m.tube([(0, y, 0), (0, y, -.18)], .005, "IRON", 5)
    return m


# ---- the open fronts of houses ---------------------------------------------------------------------------------------------------------------

def entry_open():
    """A lane house's own door, standing open: the leaf folded back on the wall, a step, a lamp, a bell, a mat."""
    m = Mesh()
    kit.opening(m, -.95, .55, 0, 2.5, -1.5, 1.5, 0, 3.6, 0, .25, "FINISH")
    for x0, x1 in ((-.95, -.86), (.46, .55)):
        detail.bevel_box(m, x0, x1, -.03, .25, 0, 2.5, "PAINTWOOD", .01, (.5, .62, .6))
    detail.bevel_box(m, -1.0, .6, -.03, .25, 2.42, 2.5, "PAINTWOOD", .01, (.5, .62, .6))
    m.box(-.86, .46, .1, .16, 2.04, 2.1, "PAINTWOOD", (.5, .62, .6))
    m.box(-.86, .46, .12, .13, 2.1, 2.42, "VN_ROOFGLASS")
    for x in (-.42, .02):
        m.box(x - .012, x + .012, .11, .14, 2.1, 2.42, "PAINTWOOD", (.5, .62, .6))
    detail.bevel_box(m, -.98, .58, -.12, .26, -.03, .05, "CONC", .015)
    m.box(-.6, .2, -.6, -.16, 0, .014, "WICKER")
    # The leaf, turned right round on its hinges.
    a, b = .6, 1.42
    detail.bevel_box(m, a, b, -.075, -.03, .06, 2.04, "PAINTWOOD", .008, (.42, .55, .54))
    for z0, z1 in ((.18, .82), (.95, 1.88)):
        detail.sweep(m, [(a + .1, z0), (b - .1, z0), (b - .1, z1), (a + .1, z1)], [(0, 0), (.01, .016), (.03, .016), (.045, 0)], -.075, "PAINTWOOD", (.36, .48, .47))
    detail.turned(m, b - .07, -.075, .9, [(.012, 0), (.012, .03), (.028, .04), (.028, .06), (0, .068)], "RAILBRASS", 14, "y")
    for z in (.3, 1.75):
        m.box(a - .06, a + .1, -.05, -.026, z, z + .06, "IRON")
    detail.bevel_box(m, -1.36, -1.08, -.09, 0, 1.2, 1.5, "VN_NAVY", .01)  # letters
    m.box(-1.32, -1.12, -.095, -.09, 1.43, 1.45, "VN_DARKM")
    m.tube([(-.2, 0, 2.95), (-.2, -.22, 3.0), (-.2, -.3, 2.92)], .012, "IRON", 7)
    detail.shade(m, -.2, -.3, 2.72, .15, .13, "VN_ENAMEL", 20)
    detail.turned(m, -.2, -.3, 2.72, [(0, 0), (.045, .02), (.05, .07), (.02, .1), (0, .1)], "BULBGLASS", 12)
    return shut(m, (-1.5, -.88, 0, .25, 3.6), (.48, 1.5, -.08, .25, 3.6))


def under_home(m):
    """The ground floor of a stack somebody lives in: rendered brick, a door open inwards of its frame, a window with a grille and pots."""
    m.box(-3, 3, .1, .5, 3.4, 4.7, "FINISH")
    m.box(-3, 3, .1, .52, -.02, .03, "CONC")
    m.box(-2.7, -2.1, .1, .5, 0, 3.4, "FINISH")
    m.box(-.7, .3, .1, .5, 0, 3.4, "FINISH")
    m.box(2.5, 3, .1, .5, 0, 3.4, "FINISH")
    m.box(.3, 2.5, .1, .5, 0, 1.0, "BRICK")
    m.box(-2.1, -.7, .1, .5, 2.55, 3.4, "FINISH")
    m.box(.3, 2.5, .1, .5, 2.7, 3.4, "FINISH")
    for x0, x1 in ((-2.1, -2.0), (-.8, -.7)):
        detail.bevel_box(m, x0, x1, .06, .5, 0, 2.55, "PAINTWOOD", .01, (.6, .34, .24))
    detail.bevel_box(m, -2.15, -.65, .06, .5, 2.45, 2.55, "PAINTWOOD", .01, (.6, .34, .24))
    detail.bevel_box(m, .3, 2.5, .0, .5, .97, 1.04, "CONC", .012)
    detail.window(m, .32, 2.48, 1.04, 2.7, .3, 3, frame="VN_STEEL", glass="VN_ROOFGLASS", transom=.7)
    for k in range((15, 8, 4, 0)[detail.LOD]):  # the grille
        x = .4 + 2.0 * (k + .5) / (15, 8, 4, 1)[detail.LOD]
        m.bar((x, .08, 1.06), (x, .08, 2.66), .009, "VN_DARKM")
    for z in (1.3, 1.9, 2.5):
        m.box(.34, 2.46, .07, .09, z - .012, z + .012, "VN_DARKM")
    # Outside: a leaf hooked back, a bench of pots, a line of washing under a rain sheet, a lamp, a meter.
    detail.bevel_box(m, -.66, .22, .03, .075, .05, 2.42, "PAINTWOOD", .008, (.55, .3, .2))
    for z0, z1 in ((.2, .95), (1.1, 2.25)):
        detail.sweep(m, [(-.56, z0), (.12, z0), (.12, z1), (-.56, z1)], [(0, 0), (.01, .016), (.03, .016), (.045, 0)], .03, "PAINTWOOD", (.48, .26, .18))
    r = random.Random(845)
    detail.bevel_box(m, .5, 2.3, -.42, -.05, .4, .45, "PLANKS", .008)
    for x in (.6, 2.1):
        m.box(x, x + .08, -.38, -.1, 0, .4, "PLANKS")
    for k in range(4):
        plant(m, r, .72 + .45 * k, -.23, .45, r.uniform(.8, 1.25))
    detail.bevel_box(m, -2.62, -2.2, .02, .1, 1.3, 1.9, "VN_GREY", .012)
    m.tube([(-2.4, .06, 1.9), (-2.4, .06, 4.6)], .018, "CABLE", 6)
    for flip in (0, 1):
        m.grid(lambda u, v: (-2.5 + 5.2 * (u if flip else 1 - u), .08 - 1.35 * v, 3.5 - .012 * flip - .5 * v - .05 * math.sin(math.pi * v) + .025 * math.sin(u * TAU * 5) * v), 12 if detail.LOD < 2 else 3, 4, "TARP")
    for x in (-2.4, .1, 2.6):
        m.bar((x, .08, 2.75), (x, -1.25, 3.0), .016, "VN_STEEL")
    m.tube([(-2.5, -1.27, 3.0), (2.7, -1.27, 3.0)], .018, "VN_STEEL", 6)
    m.tube([(-1.4, .08, 2.95), (-1.4, -.2, 2.95), (-1.4, -.26, 2.88)], .01, "IRON", 6)
    detail.shade(m, -1.4, -.26, 2.68, .14, .12, "VN_ENAMEL", 18)
    detail.turned(m, -1.4, -.26, 2.68, [(0, 0), (.045, .02), (.05, .07), (0, .1)], "BULBGLASS", 12)
    m.hulls = [box_hull(-3.35, -2.0, -.45, .5, 4.9), box_hull(-.8, 3, .03, .5, 4.7), box_hull(.5, 2.3, -.42, .1, .6)]
    return m


def brick_open(shell):
    """shed_brick with its lower arch cut down to the ground: two timber gates folded back, glass in the arch."""
    m = shell
    for s in (-1, 1):  # the gates
        a, b = (-3.0, -1.36) if s < 0 else (1.36, 3.0)
        detail.bevel_box(m, a, b, -.32, -.24, .08, 3.9, "PAINTWOOD", .012, (.34, .46, .42))
        for z in (.35, 1.9, 3.45):
            detail.bevel_box(m, a + .02, b - .02, -.345, -.32, z, z + .2, "PAINTWOOD", .008, (.28, .38, .35))
            m.box(min(s * 1.36, s * 2.4), max(s * 1.36, s * 2.4), -.355, -.345, z + .07, z + .13, "IRON")
        m.bar((a + .1, -.335, .6), (b - .1, -.335, 1.85), .04, "PAINTWOOD")
    m.box(-1.7, 1.7, .1, .42, 3.95, 4.25, "IRON")
    for k in range(fine(12)):
        detail.turned(m, -1.55 + .28 * k, .1, 4.1, [(.03, 0), (.03, .012), (.015, .022), (0, .024)], "IRON", 8, "y")
    detail.bevel_box(m, -1.7, 1.7, -.3, .6, -.05, .03, "CONC", .02)
    m.box(-1.6, 1.6, .2, .24, .03, .037, "VN_STEEL", skip="-z")
    m.tube([(0, .1, 4.6), (0, -.6, 4.75), (0, -.72, 4.65)], .022, "IRON", 8)
    detail.shade(m, 0, -.72, 4.35, .26, .22, "VN_ENAMEL", 24)
    detail.turned(m, 0, -.72, 4.36, [(0, 0), (.07, .03), (.08, .12), (.03, .17), (0, .17)], "BULBGLASS", 14)
    return shut(m, (-3, -1.36, -.35, .6, 12), (1.36, 3, -.35, .6, 12))


def gang():
    """Three metres of planks laid to somebody's door, on two rows of stakes; no rail."""
    r = random.Random(1760)
    m = Mesh()
    n = (17, 17, 6, 2)[detail.LOD]
    for k in range(n):
        a, b, t = -1.5 + 3 * k / n, -1.5 + 3 * (k + 1) / n, r.uniform(.6, 1.1)
        m.box(a + .008, b - .008, -.8 - r.uniform(0, .1), .8 + r.uniform(0, .1), .02, .06 + r.uniform(0, .012), "PLANKS", (t, t, t))
    for y in (-.6, .6):
        m.box(-1.5, 1.5, y - .06, y + .06, -.14, .02, "PLANKS")
        for x in (-1.0, .9):
            m.tube([(x + r.uniform(-.05, .05), y * 1.1, -1.2), (x, y * 1.1, -.0)], .065, "WOODPOLE", 8)
    m.hulls = []
    return m


from stacks_kit import under  # noqa: E402
from works_kit import shed_brick  # noqa: E402

PIECES = {
    "RM_HomeBed": bed, "RM_HomeBedFine": bed_fine, "RM_HomeKitchen": kitchen, "RM_HomeWardrobe": wardrobe, "RM_HomeParlour": parlour, "RM_HomeSettee": settee, "RM_TableHome": table_home,
    "RM_OfficeDesk": desk, "RM_OfficeFiles": files, "RM_OfficeBoard": board,
    "RM_WorkBench": workbench, "RM_WorkRack": stock_rack, "RM_WorkTable": table_work, "RM_WorkMachine": machine,
    "RM_SignOffice": lambda: plaque("office"), "RM_SignHome": lambda: plaque("home"), "RM_SignWork": lambda: plaque("work"),
    "DX_EntryOpen": entry_open, "ST_UnderHome": lambda: under(10), "FU_BrickOpen": lambda: brick_open(shed_brick(9)), "DC_Gang": gang,
}
for _s in ("old", "fine"):
    PIECES["RM_Part_" + _s] = lambda s=_s: part(s, False)
    PIECES["RM_PartDoor_" + _s] = lambda s=_s: part(s, True)
PIECES.update(hang_kit.PIECES)
