"""The inside of the harbour garrison's barracks (VN_GB_*): walls, floors and lights by the four metres, and what twenty-four guards
live with. Placed by CityVenueBarracks.cpp (docs/design/garrison.md). Walls look into the room along -Y, their face on y = 0, 4 m wide
and 4.24 m high; what stands along a wall has its back at y = 0; tables stand round the origin. Style: imperial-style.md, kept clean by
people who are inspected every morning.
"""
import math
import random

import detail
import venue_lamps
from home_kit import binders, cushion, lamp, plate, swivel
from kit import Mesh
from palace_kit import box_hull
from room_kit import fine, jar, painted, shut
from venue_shapes import (X, Y, Z, at, block, bulkhead_lamp, camera, conduits, crate, emblem, flat, front, left, lit_door, pane, plates, prism, rect, right,
                          slab, star, stud, tube_text)

SKIN = [("RM_COAT", 5), ("RM_COATGREY", 3)]
H = 4.24
KIT = [(.2, .24, .2), (.16, .2, .28), (.32, .12, .1), (.3, .27, .2)]


def rib(m, x, w=.13, d=.12):
    """The upright between two bays, a lamp slot let into it."""
    fr = front(0)
    slab(m, fr, rect(x - w, x + w, 0, H), d, "RM_COATGREY", .02)
    slab(m, fr, rect(x - w * .55, x + w * .55, .5, H - .5), .03, "RM_COAT", .012, d)
    for z in (.32, 1.32, H - .3):
        stud(m, fr, x, z, d, .016)


def skin(m, r, a, b, blind=True):
    """Wall between two uprights: a navy dado under a gold line, plates over it."""
    fr = front(0)
    if b - a < .1:
        return
    slab(m, fr, rect(a, b, 0, .2), .05, "VN_TREAD", .012)
    n = max(1, round((b - a) / .9))
    for i in range(n):
        p, q = a + (b - a) * i / n, a + (b - a) * (i + 1) / n
        slab(m, fr, rect(p + .012, q - .012, .22, 1.16, .05, "ac" if i % 2 else "bd"), .03, "RM_COATNAVY", .008)
        if detail.LOD < 2:
            for x, z in ((p + .06, .3), (q - .06, .3), (p + .06, 1.09), (q - .06, 1.09)):
                stud(m, fr, x, z, .03, .009)
    slab(m, fr, rect(a, b, 1.18, 1.215), .04, "VN_GOLD", .006)
    plates(m, r, fr, a, b, 1.23, H - .42, SKIN, 1.7, deep=(.015, .03), rivets=.2)
    slab(m, fr, rect(a, b, H - .4, H - .32), .05, "RM_COATGREY", .01)
    slab(m, fr, rect(a, b, H - .3, H), .07, "RM_COAT", .015)
    if blind:
        conduits(m, r, fr, a, b, H - .46, .035, 3)


def wall(kind):
    r = random.Random({"Plain": 11, "Window": 12, "Board": 13, "Door": 14, "Out": 15}[kind])
    m = Mesh()
    fr = front(0)
    w = 2.0
    gap = {"Door": (-.95, .95, 2.5), "Out": (-1.3, 1.3, 3.3)}.get(kind)
    if gap:
        g0, g1, top = gap
        m.box(-w, g0, 0, .12, 0, H, "VN_DARKM")
        m.box(g1, w, 0, .12, 0, H, "VN_DARKM")
        m.box(g0, g1, 0, .12, top, H, "VN_DARKM")
        skin(m, r, -w, g0 - .16, False)
        skin(m, r, g1 + .16, w, False)
        plates(m, r, fr, g0 - .16, g1 + .16, top + .18, H - .42, SKIN, 1.2, deep=(.015, .03))
        slab(m, fr, rect(g0 - .16, g1 + .16, H - .3, H), .07, "RM_COAT", .015)
        c = .22  # the casing, its upper corners cut
        for q in ([(g0 - .16, 0), (g0, 0), (g0, top - c), (g0 - .16, top - c + .07)], [(g1, 0), (g1 + .16, 0), (g1 + .16, top - c + .07), (g1, top - c)],
                  [(g0 - .16, top - c + .07), (g0, top - c), (g0 + c, top), (g0 + c - .07, top + .16)], [(g1 - c, top), (g1, top - c), (g1 + .16, top - c + .07), (g1 - c + .07, top + .16)],
                  [(g0 + c - .07, top + .16), (g0 + c, top), (g1 - c, top), (g1 - c + .07, top + .16)]):
            slab(m, fr, q, .14, "RM_COATGREY", .02)
        for x in (g0 - .08, g1 + .08):
            slab(m, fr, rect(x - .02, x + .02, .3, top - c - .1), .015, "VN_GOLD", .004, .14)
        m.box(g0, g1, -.02, .14, 0, .022, "RM_STEEL")
        if detail.LOD < 2:  # the leaf, slid back into the wall: its edge, its seal
            for s, x in ((-1, g0), (1, g1)):
                m.box(*sorted((x, x + s * -.06)), .035, .085, .02, top - c, "RM_COAT")
                m.box(*sorted((x - s * .06, x - s * .075)), .03, .09, .02, top - c, "DARK")
        venue_lamps.tube(m, fr, -.5, .5, top + .3, .03, .05)
        tube_text(m, fr, "H2" if kind == "Door" else "OUT", g1 + .26 if kind == "Door" else -.36, 1.7 if kind == "Door" else top + .42, .16, "VN_GOLD", .011, .05, n=4)
        slab(m, fr, rect(g1 + .28, g1 + .44, 1.28, 1.52, .03), .05, "RM_STEEL", .008, .03)
        slab(m, fr, rect(g1 + .31, g1 + .41, 1.42, 1.49), .005, "VN_NEONBLUE", .001, .08)
        return shut(m, (-w, g0, -.05, .12, H), (g1, w, -.05, .12, H))
    m.box(-w, w, 0, .12, 0, H, "VN_DARKM")
    skin(m, r, -w + .12, w - .12)
    for x in (-w, w):
        k = len(m.v)
        rib(m, x)
        m.v[k:] = [(min(max(a, -w), w), b, c) for a, b, c in m.v[k:]]
    if kind == "Window":  # two tall lights with their slats half down
        for x in (-.85, .85):
            slab(m, fr, rect(x - .36, x + .36, 1.42, 3.62, .12), .09, "RM_COATGREY", .02)
            pane(m, fr, x - .26, x + .26, 1.54, 3.5, .092, "VN_ROOFGLASS")
            for i in range(fine(15)):
                z = 3.46 - .075 * i
                m.face([at(fr, x - .27, z, .1), at(fr, x + .27, z, .1), at(fr, x + .27, z + .045, .128), at(fr, x - .27, z + .045, .128)], "RM_COAT")
            slab(m, fr, rect(x - .29, x + .29, 3.5, 3.58), .06, "RM_STEEL", .008, .09)
            m.tube([at(fr, x + .29, 3.5, .13), at(fr, x + .29, 1.9, .13)], .005, "RM_STEEL", 4)
    elif kind == "Board":  # orders of the day, the roster, caps on hooks
        slab(m, fr, rect(-1.25, 1.25, 1.5, 2.75, .06), .04, "VN_DARKM", .012, .03, edge="VN_GOLD")
        for i in range(fine(11)):
            x, z = -1.1 + .37 * (i % 6) + r.uniform(-.02, .02), 2.62 - .56 * (i // 6)
            a, b = r.uniform(.2, .3), r.uniform(.3, .44)
            slab(m, fr, rect(x, x + a, z - b, z), .003, "VN_PAPER", .001, .072)
            for k in range(fine(6)):
                slab(m, fr, rect(x + .03, x + a - .03 - r.uniform(0, .08), z - .07 - .042 * k, z - .062 - .042 * k), .0006, "DARK", .0002, .0755)
            stud(m, fr, x + a / 2, z - .025, .076, .008, "VN_CRIMSON")
        slab(m, fr, rect(-1.5, 1.5, 1.3, 1.4), .02, "RM_WOOD", .006, .03)
        for i in range(8):
            x = -1.33 + .38 * i
            m.tube([at(fr, x, 1.36, .05), at(fr, x, 1.33, .12), at(fr, x, 1.37, .13)], .008, "RAILBRASS", 6)
            if i in (1, 2, 5):
                painted(m, KIT[i % 4], lambda: m.ball(*at(fr, x, 1.3, .13), .1, .07, .07, "VN_SEAT", 12, 8))
        star(m, fr, 0, 3.25, .34, .04, "VN_GOLD", .04)
    return shut(m, (-w, w, -.12, .12, H))


def floor():
    """Four metres square: rubber tread in steel frames, a worn way down the middle."""
    m = Mesh()
    m.hulls = []
    m.box(-2, 2, -2, 2, -.03, .004, "VN_DARKM", skip="-z")
    n = 4 if detail.LOD < 2 else 1
    w = 4 / n
    for i in range(n):
        for j in range(n):
            a, b = -2 + w * i, -2 + w * j
            s = .92 + .05 * ((i * 3 + j * 5) % 3)
            painted(m, (s, s, s), lambda: detail.bevel_box(m, a + .012, a + w - .012, b + .012, b + w - .012, 0, .022, "VN_TREAD" if (i + j) % 2 else "RM_FLOOR", .005))
            if detail.LOD < 1:
                for x, y in ((a + .06, b + .06), (a + w - .06, b + w - .06)):
                    detail.turned(m, x, y, .022, [(.013, 0), (.011, .003), (0, .003)], "RM_STEEL", 8)
    return m


def ceiling():
    """Four metres square, hung at H: panels between two beams, a duct, trays of cable, four guarded lamps' worth of light in two rows."""
    m = Mesh()
    m.hulls = []
    r = random.Random(77)
    m.box(-2, 2, -2, 2, .02, .06, "VN_DARKM")
    k = 2 if detail.LOD < 2 else 1
    for i in range(k * 2):
        for j in range(k):
            a, b, w, d = -2 + 2 / k * i, -2 + 4 / k * j, 2 / k, 4 / k
            detail.bevel_box(m, a + .015, a + w - .015, b + .015, b + d - .015, -.02, .03, "RM_COAT" if (i + j) % 3 else "RM_COATGREY", .01)
            if detail.LOD < 1 and (i + j) % 3 == 0:
                for q in range(7):
                    m.box(a + .2, a + w - .2, b + .4 + .09 * q, b + .44 + .09 * q, -.026, -.018, "DARK", skip="+z")
    for y in (-2 + .1, 2 - .1):
        detail.bevel_box(m, -2, 2, y - .1, y + .1, -.2, .02, "RM_COATGREY", .02)
    m.tube([(-2, .42, -.2), (2, .42, -.2)], .13, "RM_STEEL", 14)
    for x in (-1.5, -.5, .5, 1.5):
        m.box(x - .02, x + .02, .27, .57, -.345, .0, "RM_COATGREY")
    for q in range(3):
        m.tube([(-2, -.5 - .05 * q, -.09), (2, -.5 - .05 * q, -.09)], .016, "CABLE", 6)
    for y in (-1.15, 1.15):
        m.box(-1.45, 1.45, y - .13, y + .13, -.07, -.015, "RM_COATGREY")
        for s in (-.05, .05):
            m.tube([(-1.35, y + s, -.1), (1.35, y + s, -.1)], .02, "TUBEGLASS", 10)
        for x in (-1.4, 0, 1.4):
            m.box(x - .025, x + .025, y - .1, y + .1, -.135, -.06, "RM_STEEL")
    return m


# ---- what they live with ------------------------------------------------------------------------------------------------------------

def bunk():
    """Two berths over one another, blankets squared off, a chest and boots under them. Its side along the wall, the head at -X."""
    m = Mesh()
    r = random.Random(5)
    a, b, d = -1.04, 1.04, -.98
    for x in (a, b):
        for y in (d, -.05):
            detail.bevel_box(m, x - .035, x + .035, y - .035, y + .035, 0, 1.98, "RM_COATGREY", .008)
            detail.turned(m, x, y, 1.98, [(.036, 0), (.03, .03), (0, .038)], "VN_GOLD", 10)
    for k, z in enumerate((.42, 1.34)):
        for y in (d, -.05):
            detail.bevel_box(m, a, b, y - .02, y + .02, z - .06, z + .05, "RM_STEEL", .006)
        for x in (a, b):
            detail.bevel_box(m, x - .02, x + .02, d, -.05, z - .06, z + .05, "RM_STEEL", .006)
            for q in range(3):
                m.tube([(x, d, z + .14 + .1 * q), (x, -.05, z + .14 + .1 * q)], .011, "RM_STEEL", 6)
        m.box(a + .02, b - .02, d + .02, -.07, z - .02, z + .02, "VN_DARKM")
        painted(m, (.72, .72, .7), lambda: detail.bevel_box(m, a + .04, b - .04, d + .03, -.08, z + .02, z + .13, "RM_CLOTH", .03))
        cushion(m, a + .07, a + .42, d + .12, -.17, z + .12, .1, "RM_CLOTH", (.86, .85, .8), 10)
        dye = KIT[1] if k else KIT[0]
        n = (18, 9, 4, 2)[detail.LOD]
        def blanket(u, v, z=z):
            x, y = a + .48 + (b - a - .53) * u, -.07 + (d + .06) * v
            lump = .012 * math.sin(5 * u + 2) * math.sin(math.pi * v)
            return (x, y, z + .14 + lump) if v < .86 else (x, d + .005, z + .14 - .16 * (v - .86) / .14)
        m.grid(blanket, n, n, "RM_CLOTH", dye)
        painted(m, (.86, .85, .8), lambda: m.grid(lambda u, v: (a + .46 + .16 * u, blanket(0, v)[1] - (.002 if v > .86 else 0), blanket(0, v)[2] + .007), 2, n, "RM_CLOTH"))
        slab(m, ((0, d - .02, 0), X, Z), rect(-.16, .16, z - .035, z + .025), .006, "RM_COAT", .002)  # whose it is
        lamp_at = (a + .06, -.11, z + .62)
        m.tube([(a, -.05, z + .5), (a + .05, -.09, z + .58), lamp_at], .008, "RM_STEEL", 6)
        m.ball(*lamp_at, .035, .035, .03, "LAMPGLASS", 10, 6)
    for z in (.24, .62, 1.0, 1.36):  # the ladder at its foot
        m.tube([(b - .5, d - .045, z), (b - .14, d - .045, z)], .014, "RM_STEEL", 7)
    for x in (b - .5, b - .14):
        m.tube([(x, d - .045, 0), (x, d - .045, 1.62), (x, d, 1.7)], .016, "RM_STEEL", 7)
    detail.bevel_box(m, -.95, -.1, d + .06, -.4, .0, .33, "RM_COATNAVY", .02)
    for x in (-.75, -.3):
        m.box(x - .03, x + .03, d + .045, d + .062, .2, .29, "RAILBRASS")
    painted(m, (.1, .09, .09), lambda: [m.ball(x, d + .24, .09, .05, .14, .07, "VN_SEAT", 10, 6) for x in (.12, .25)])
    painted(m, (.1, .09, .09), lambda: [m.tube([(x, d + .33, .08), (x, d + .33, .3)], .05, "VN_SEAT", 9) for x in (.12, .25)])
    return shut(m, (a - .04, b + .04, d - .04, 0, 1.6))


def lockers():
    """Three metres of steel lockers, eight doors; two stand open on a uniform and a photograph."""
    m = Mesh()
    r = random.Random(6)
    w = 3.0 / 7
    detail.bevel_box(m, -1.5, 1.5, -.52, 0, 0, .1, "VN_DARKM", .01)
    detail.bevel_box(m, -1.5, 1.5, -.54, 0, 2.06, 2.14, "RM_COAT", .015)
    m.box(-1.5, 1.5, -.03, 0, .1, 2.06, "VN_DARKM")
    for i in range(8):
        x = min(1.49, max(-1.49, -1.5 + w * i))
        m.box(x - .01, x + .01, -.5, 0, .1, 2.06, "RM_COATGREY")
    for i in range(7):
        a, b = -1.5 + w * i + .014, -1.5 + w * (i + 1) - .014
        wide = i in (2, 5)
        k = len(m.v)
        detail.bevel_box(m, a, b, -.525, -.5, .13, 2.03, "RM_COATNAVY" if i % 7 == 3 else "RM_COATGREY", .008)
        for z in (.3, 1.72):
            for q in range(fine(5)):
                m.box(a + .09, b - .09, -.529, -.524, z + .035 * q, z + .05 + .035 * q - .03, "DARK", skip="+y")
        m.box(b - .06, b - .035, -.55, -.524, 1.02, 1.2, "RAILBRASS")
        m.box(a + .1, b - .1, -.529, -.524, 1.52, 1.6, "VN_PAPER")
        if wide:
            c, s = math.cos(1.75), math.sin(1.75)
            m.v[k:] = [(a + (x - a) * c + (y + .5) * s, -.5 - (x - a) * s + (y + .5) * c, z) for x, y, z in m.v[k:]]
            m.box(a, b, -.48, -.03, 1.7, 1.715, "RM_STEEL")
            m.tube([(a, -.25, 1.62), (b, -.25, 1.62)], .01, "RM_STEEL", 6)
            for q in range(3):
                x = a + .09 + .1 * q
                m.grid(lambda u, v: (x + .035 * math.sin(math.pi * u) + .01 * math.sin(9 * v), -.42 + .34 * u, .6 + .98 * v), 8, 5, "RM_CLOTH", KIT[(q + i) % 4])
            painted(m, KIT[1], lambda: detail.bevel_box(m, a + .05, b - .05, -.4, -.08, 1.715, 1.86, "RM_CLOTH", .03))
            painted(m, (.1, .09, .09), lambda: [m.ball(a + .11 + .14 * q, -.28, .17, .05, .13, .07, "VN_SEAT", 10, 6) for q in (0, 1)])
    for x, h in ((-1.1, .3), (.4, .22), (.95, .34)):
        crate(m, r, x, -.27, 2.14, .5, .36, h, "RM_COATGREY") if x < 0 else painted(m, KIT[3], lambda: m.ball(x, -.27, 2.14 + h * .45, .3, .2, h * .5, "RM_CLOTH", 14, 9))
    return shut(m, (-1.5, 1.5, -.56, 0, 2.1))


def mess_table():
    """A table for eight with its two benches, trays half eaten. Seats at y = +-0.72, x = +-0.42 and +-1.26 off the middle."""
    m = Mesh()
    r = random.Random(7)
    detail.bevel_box(m, -1.75, 1.75, -.4, .4, .72, .77, "RM_STEEL", .014)
    detail.bevel_box(m, -1.7, 1.7, -.36, .36, .67, .72, "VN_DARKM", .01)
    for x in (-1.25, 1.25):
        prism(m, [(x - .06, -.3), (x + .06, -.3), (x + .06, .3), (x - .06, .3)], .04, .67, "RM_COATGREY", .02)
        detail.bevel_box(m, x - .09, x + .09, -.8, .8, 0, .06, "RM_COATGREY", .012)
        for s in (-1, 1):
            m.bar((x, s * .72, .05), (x, s * .72, .42), .03, "RM_COATGREY")
    for s in (-1, 1):
        detail.bevel_box(m, -1.7, 1.7, s * .72 - .15, s * .72 + .15, .42, .46, "RM_WOOD", .012, (.72, .64, .55))
        for i in range(4):
            x = -1.26 + .84 * i
            if (i + s) % 3 == 0:
                continue
            slab(m, ((x, s * .21, .77), X, Y), rect(-.2, .2, -.14, .14, .03), .012, "VN_ENAMEL", .005)
            plate(m, x - .05, s * .21, .783, .1, r.choice(((.5, .3, .12), (.62, .5, .2), (.36, .42, .18))))
            jar(m, r, x + .15, s * .27, .783, .032, .09)
            m.box(x + .1, x + .115, s * .15 - .08, s * .15 + .08, .784, .79, "RM_STEEL")
    for x in (-.02, .1):
        detail.turned(m, x, 0, .77, [(.035, 0), (.04, .1), (.02, .15), (.022, .17), (0, .175)], "RM_STEEL", 12)
    detail.turned(m, .3, .02, .77, [(.08, 0), (.095, .2), (.07, .24), (.075, .27), (0, .275)], "RM_STEEL", 18)
    return shut(m, (-1.75, 1.75, -.4, .4, .77), (-1.7, 1.7, .57, .87, .46), (-1.7, 1.7, -.87, -.57, .46))


def servery():
    """Three metres of kitchen along the wall: two kettles, a range, a hood with its duct, pans on a rail, a hatch of plates."""
    m = Mesh()
    r = random.Random(8)
    detail.bevel_box(m, -1.5, 1.5, -.72, 0, .12, .88, "RM_STEEL", .012)
    m.box(-1.5, 1.5, -.66, 0, 0, .12, "VN_DARKM")
    detail.bevel_box(m, -1.52, 1.52, -.76, 0, .88, .93, "VN_ENAMEL", .012)
    for i in range(5):
        a, b = -1.5 + .6 * i + .02, -1.5 + .6 * (i + 1) - .02
        detail.bevel_box(m, a, b, -.745, -.72, .16, .84, "RM_COAT" if i != 2 else "VN_DARKM", .008)
        m.tube([(a + .08, -.75, .78), (a + .08, -.785, .78), (b - .08, -.785, .78), (b - .08, -.75, .78)], .009, "RM_STEEL", 6)
    pane(m, front(-.746), -.24, .24, .3, .66, 0, "VN_ROOFGLASS")
    for x in (-1.02, -.42):  # kettles
        detail.turned(m, x, -.38, .93, [(.2, 0), (.25, .05), (.255, .36), (.24, .38), (.225, .37), (.225, .3), (0, .29)], "RM_COPPER", (28, 16, 8, 6)[detail.LOD])
        painted(m, (.5, .28, .1) if x < -.6 else (.56, .5, .34), lambda: detail.turned(m, x, -.38, 1.23, [(.224, 0), (.1, .008), (0, .006)], "VN_PAPER", 20))
        for s in (-1, 1):
            m.tube([(x + s * .25, -.44, 1.22), (x + s * .31, -.44, 1.24), (x + s * .31, -.32, 1.24), (x + s * .25, -.32, 1.22)], .012, "RM_STEEL", 6)
        m.tube([(x + .1, -.38, 1.24), (x + .2, -.5, 1.62)], .011, "RM_STEEL", 6)
    for x, y in ((.2, -.52), (.2, -.2), (.56, -.52), (.56, -.2)):
        detail.ring(m, x, y, .94, .1, .012, "RM_STEEL", 20, 6)
        detail.ring(m, x, y, .94, .05, .008, "RM_STEEL", 14, 5)
    detail.turned(m, .56, -.52, .955, [(.12, 0), (.13, .01), (.14, .09), (.13, .09), (.12, .02), (0, .015)], "RM_STEEL", 20)
    for k in range(fine(18)):
        detail.turned(m, 1.12 + .02 * (k % 2), -.4, .93 + .016 * k, [(.07, 0), (.125, .012), (.12, .016), (.06, .005)], "VN_ENAMEL", 18)
    prism(m, [(-1.35, -.7), (.85, -.7), (.85, 0), (-1.35, 0)], 2.02, 2.16, "RM_STEEL", .015)
    m.face([(-1.35, -.7, 2.16), (.85, -.7, 2.16), (.45, -.35, 2.6), (-.95, -.35, 2.6)], "RM_STEEL")
    m.face([(.85, -.7, 2.16), (.85, 0, 2.16), (.45, 0, 2.6), (.45, -.35, 2.6)], "RM_STEEL")
    m.face([(-1.35, 0, 2.16), (-1.35, -.7, 2.16), (-.95, -.35, 2.6), (-.95, 0, 2.6)], "RM_STEEL")
    prism(m, [(-.5, -.35), (0, -.35), (0, 0), (-.5, 0)], 2.6, 4.2, "RM_STEEL", .015)
    m.tube([(-1.3, -.72, 1.94), (.8, -.72, 1.94)], .012, "RAILBRASS", 7)
    for i in range(fine(7)):
        x, s = -1.15 + .3 * i, r.uniform(.07, .12)
        m.tube([(x, -.72, 1.94), (x, -.72, 1.72)], .007, "RM_STEEL", 5)
        k = len(m.v)
        detail.turned(m, 0, 0, 0, [(s, 0), (s * 1.05, .05), (s, .05), (s * .95, .01), (0, .008)], "RM_COPPER" if i % 2 else "RM_STEEL", 18)
        m.v[k:] = [(x + a, -.72 - c, 1.72 - s + b) for a, b, c in m.v[k:]]
    for z in (1.5, 1.95):
        detail.bevel_box(m, .95, 1.48, -.3, 0, z, z + .03, "RM_STEEL", .006)
        for k in range(fine(5)):
            jar(m, r, 1.02 + .1 * k, -.14, z + .03, .042, r.uniform(.13, .22))
    return shut(m, (-1.52, 1.52, -.78, 0, .95), (-1.35, 1.48, -.3, 0, 2.6))


def duty_desk():
    """The guard room's desk: a plated front with the star, four screens behind it, the day book. The one who sits there looks along -Y."""
    m = Mesh()
    r = random.Random(9)
    plan = [(-1.5, -.1), (-1.1, -.5), (1.1, -.5), (1.5, -.1), (1.5, .5), (1.1, .5), (1.1, .12), (.95, -.02), (-.95, -.02), (-1.1, .12), (-1.1, .5), (-1.5, .5)]
    fr = front(-.5)
    slab(m, fr, rect(-1.1, 1.1, .08, 1.0), .05, "VN_DARKM", .01, -.05)
    plates(m, r, fr, -1.06, -.36, .1, .98, SKIN, .9, deep=(.02, .04))
    plates(m, r, fr, .36, 1.06, .1, .98, SKIN, .9, deep=(.02, .04))
    slab(m, fr, rect(-.34, .34, .1, .98, .08), .05, "RM_COATNAVY", .012, edge="VN_GOLD")
    star(m, fr, 0, .54, .26, .03, "VN_GOLD", .05)
    for s in (-1, 1):
        block(m, *sorted((s * 1.12, s * 1.5)), -.12, .5, .06, 1.0, "RM_COATGREY", .03)
        q = [(s * 1.08, -.5), (s * 1.5, -.1), (s * 1.5, 0), (s * 1.08, 0)]
        prism(m, q if s > 0 else q[::-1], .06, 1.0, "RM_COAT", .02)
    prism(m, [(-1.1, -.58), (1.1, -.58), (1.1, -.2), (-1.1, -.2)], 1.0, 1.06, "RM_WOOD", .015)
    for s in (-1, 1):
        q = [(s * 1.1, -.58), (s * 1.57, -.13), (s * 1.57, .55), (s * 1.1, .55)]
        prism(m, q if s > 0 else q[::-1], 1.0, 1.06, "RM_WOOD", .015)
    detail.bevel_box(m, -1.1, 1.1, -.25, .12, .7, .74, "RM_STEEL", .01)
    for i, x in enumerate((-.78, -.26, .26, .78)):
        fs = ((x, -.14, .77), (-1, 0, 0), (0, .12, .99))
        slab(m, fs, rect(-.24, .24, 0, .34, .03), .04, "VN_DARKM", .01)
        m.face([at(fs, *q, .042) for q in ((-.21, .03), (.21, .03), (.21, .31), (-.21, .31))], "VN_SCREEN", uv=[(.1 + .2 * i, .1), (.28 + .2 * i, .1), (.28 + .2 * i, .3), (.1 + .2 * i, .3)])
    slab(m, ((-.2, .02, .74), X, Y), rect(-.2, .2, -.05, .08), .014, "VN_DARKM", .003)
    for i in range(fine(24)):
        m.box(-.37 + .044 * (i % 8), -.336 + .044 * (i % 8), -.015 + .03 * (i // 8), .008 + .03 * (i // 8), .754, .762, "RM_COATGREY")
    detail.bevel_box(m, 1.18, 1.46, .02, .4, 1.06, 1.09, "VN_PAPER", .004)
    painted(m, (.3, .1, .08), lambda: detail.bevel_box(m, 1.17, 1.47, .01, .41, 1.055, 1.065, "VN_SEAT", .003))
    lamp(m, -1.34, .1, 1.06, .36, (.3, .42, .3))
    binders(m, r, -1.46, -1.16, .48, 1.06)
    swivel(m, 0, .6, 1)
    return shut(m, (-1.5, 1.5, -.55, .02, 1.06), (-1.55, -1.1, 0, .52, 1.06), (1.1, 1.55, 0, .52, 1.06))


def map_table():
    """The city on a table of light: streets, blocks, water, pins; 2.8 by 1.7 m."""
    m = Mesh()
    r = random.Random(10)
    prism(m, [(-1.0, -.55), (1.0, -.55), (1.2, -.35), (1.2, .35), (1.0, .55), (-1.0, .55), (-1.2, .35), (-1.2, -.35)], 0, .16, "VN_DARKM", .03)
    prism(m, [(-.8, -.4), (.8, -.4), (.95, -.25), (.95, .25), (.8, .4), (-.8, .4), (-.95, .25), (-.95, -.25)], .16, .72, "RM_COATGREY", .03)
    for s, fr in ((-1, front(-.4)), (1, ((0, .4, 0), (-1, 0, 0), Z))):
        star(m, fr, 0, .44, .16, .02, "VN_GOLD", .01)
        venue_lamps.tube(m, fr, -.7, .7, .66, .01, .03)
    top = [(-1.15, -.85), (1.15, -.85), (1.4, -.6), (1.4, .6), (1.15, .85), (-1.15, .85), (-1.4, .6), (-1.4, -.6)]
    prism(m, top, .72, .84, "RM_COAT", .025)
    rim = [(x * .93, y * .9) for x, y in top]
    prism(m, rim, .84, .846, "RM_COATNAVY", .002)
    n = fine(1) and (15, 9, 5, 3)[detail.LOD]
    for i in range(n or 0):  # its blocks, higher towards the middle, a river bend left free
        for j in range(max(3, n * 3 // 5)):
            jn = max(3, n * 3 // 5)
            x, y = -1.12 + 2.24 * (i + .5) / n, -.64 + 1.28 * (j + .5) / jn
            if abs(y - .25 * math.sin(2.6 * x) + .12) < .09 or r.random() < .1 or abs(x) > 1.12:
                continue
            h = (.02 + .13 * math.exp(-3 * (x * x + 2 * y * y))) * r.uniform(.5, 1.4)
            a, b = .92 / n, .5 / jn
            m.box(x - a, x + a, y - b, y + b, .846, .846 + h, "RM_COAT" if r.random() < .8 else "RM_COATGREY", skip="-z")
    m.grid(lambda u, v: (-1.25 + 2.5 * u, .25 * math.sin(2.6 * (-1.25 + 2.5 * u)) - .12 + .13 * (v - .5), .8475), 30, 1, "VN_NEONBLUE")
    for x, y, c in ((-.6, .3, "VN_CRIMSON"), (.35, -.4, "VN_CRIMSON"), (.7, .4, "VN_GOLD"), (-.2, -.3, "VN_GOLD")):
        m.tube([(x, y, .85), (x, y, 1.02)], .005, "RM_STEEL", 5)
        m.ball(x, y, 1.03, .016, .016, .016, c, 8, 6)
    for x, y in ((-1.28, .3), (1.26, -.35)):
        slab(m, ((x, y, .84), X, Y), rect(-.07, .07, -.2, .2), .012, "VN_DARKM", .004)
        slab(m, ((x, y, .852), X, Y), rect(-.05, .05, -.05, .16), .002, "VN_NEONBLUE", .0005)
    return shut(m, (-1.4, 1.4, -.85, .85, .85))


def screen_wall():
    """Three metres of the watch's eyes: nine screens of the city's cameras over a console."""
    m = Mesh()
    r = random.Random(12)
    fr = front(0)
    slab(m, fr, rect(-1.5, 1.5, .9, 2.95, .1), .14, "VN_DARKM", .02)
    for i in range(3):
        for j in range(3):
            x, z = -1.42 + .96 * i, 1.12 + .6 * j
            m.face([at(fr, *q, .165) for q in ((x, z), (x + .9, z), (x + .9, z + .54), (x, z + .54))], "VN_SCREEN", uv=[(.05 + .3 * i, .05 + .3 * j), (.32 + .3 * i, .05 + .3 * j), (.32 + .3 * i, .3 + .3 * j), (.05 + .3 * i, .3 + .3 * j)])
            for q in (rect(x - .02, x + .92, z - .02, z), rect(x - .02, x + .92, z + .54, z + .56), rect(x - .02, x, z, z + .54), rect(x + .9, x + .92, z, z + .54)):
                slab(m, fr, q, .04, "RM_STEEL", .006, .14)
    prism(m, [(-1.5, -.62), (1.5, -.62), (1.5, 0), (-1.5, 0)], .0, .78, "RM_COATGREY", .03)
    plates(m, r, front(-.62), -1.46, 1.46, .1, .74, SKIN, .9, deep=(.02, .035))
    top = ((0, -.66, .78), X, (0, .94, .34))
    slab(m, top, rect(-1.52, 1.52, 0, .6), .04, "VN_DARKM", .012)
    for i in range(fine(66)):
        a, b = -1.4 + .125 * (i % 22) + .02 * r.random(), .1 + .15 * (i // 22)
        slab(m, top, rect(a, a + .07, b, b + .07), .014, r.choice(("RM_COAT", "RM_COATGREY", "RM_COATGREY", "VN_CRIMSON", "VN_NEONBLUE")), .003, .04)
    return shut(m, (-1.52, 1.52, -.68, 0, 1.1), (-1.5, 1.5, -.18, 0, 2.95))


def cell_front(way):
    """The bars of a cell, 2.8 m wide; way: its door stands open."""
    m = Mesh()
    w = 1.4
    for z in (.03, 1.1, 2.55, 4.1):
        if way and z < 2:
            detail.bevel_box(m, -w, -.45, -.03, .03, z - .03, z + .03, "RM_STEEL", .008)
            detail.bevel_box(m, .45, w, -.03, .03, z - .03, z + .03, "RM_STEEL", .008)
        else:
            detail.bevel_box(m, -w, w, -.035, .035, z - .04, z + .04, "RM_STEEL", .01)
    n = 22 if detail.LOD < 2 else 11
    for i in range(n + 1):
        x = -w + 2 * w * i / n
        low = 2.55 if way and abs(x) < .43 else 0
        m.tube([(x, 0, low), (x, 0, 4.2)], .013, "RM_STEEL", 8 if detail.LOD < 1 else 5)
    for x in (-w, w, -.47, .47):
        detail.bevel_box(m, x - .045, x + .045, -.05, .05, 0, 4.24 if abs(x) > 1 else 2.6, "RM_COATGREY", .012)
    if way:  # the leaf slid behind the fixed bars
        for i in range(8):
            m.tube([(.52 + .115 * i, .075, .06), (.52 + .115 * i, .075, 2.5)], .012, "RM_STEEL", 7)
        for z in (.07, 1.15, 2.48):
            detail.bevel_box(m, .48, 1.38, .06, .09, z - .03, z + .03, "RM_STEEL", .006)
        detail.bevel_box(m, .47, .62, .045, .12, 1.0, 1.3, "VN_DARKM", .012)
        m.box(.5, .59, .035, .046, 1.1, 1.2, "RAILBRASS")
        return shut(m, (-w, -.45, -.05, .05, 4.2), (.45, w, -.05, .1, 4.2))
    return shut(m, (-w, w, -.05, .05, 4.2))


def cell_bed():
    """A slab bolted to the wall, a thin mattress, a blanket folded once, a steel pan and basin at its foot."""
    m = Mesh()
    detail.bevel_box(m, -1.0, .95, -.78, 0, .4, .46, "RM_STEEL", .012)
    for x in (-.8, .75):
        m.bar((x, -.03, .1), (x, -.7, .4), .03, "RM_STEEL")
    painted(m, (.42, .4, .34), lambda: detail.bevel_box(m, -.97, .92, -.75, -.03, .46, .55, "RM_CLOTH", .03))
    painted(m, KIT[3], lambda: detail.bevel_box(m, .4, .85, -.62, -.12, .55, .66, "RM_CLOTH", .04))
    cushion(m, -.93, -.6, -.62, -.12, .54, .07, "RM_CLOTH", (.6, .58, .5), 8)
    detail.turned(m, 1.24, -.3, 0, [(.14, 0), (.12, .2), (.19, .38), (.2, .42), (.15, .42), (.12, .3), (0, .26)], "RM_STEEL", 20)
    detail.bevel_box(m, 1.05, 1.43, -.12, 0, .3, 1.02, "RM_STEEL", .02)
    slab(m, front(-.12), rect(1.08, 1.4, .8, .84), .2, "RM_STEEL", .01)
    m.tube([(1.24, -.13, .98), (1.24, -.22, .98), (1.24, -.23, .94)], .012, "RAILBRASS", 6)
    fr = front(0)
    for i in range(fine(17)):  # somebody counted
        x = -.6 + .05 * (i % 5) + .32 * (i // 5)
        slab(m, fr, [(x, 1.5), (x + .008, 1.5), (x + .012, 1.62), (x + .004, 1.62)], .002, "DARK", .0005, .001)
    return shut(m, (-1.0, .95, -.78, 0, .56), (1.03, 1.45, -.5, 0, 1.0))


def gun_rack():
    """Three metres of carbines and helmets behind a chain, along the guard room's wall."""
    from venue_garrison import rifle
    m = Mesh()
    fr = front(0)
    slab(m, fr, rect(-1.5, 1.5, .2, 2.35, .1), .06, "RM_COATGREY", .02)
    slab(m, fr, rect(-1.42, 1.42, .55, 1.95, .06), .02, "RM_COATNAVY", .008, .06)
    for z, d in ((.52, .26), (1.32, .2)):
        block(m, -1.42, 1.42, -d - .06, -.05, z, z + .05, "RM_STEEL", .01)
    for i in range(12):
        x = -1.28 + .233 * i
        if i not in (4, 9):
            rifle(m, x, -.17, .58)
        m.box(x - .045, x - .03, -.27, -.1, 1.37, 1.42, "RM_STEEL")
    venue_lamps.tube(m, fr, -1.2, 1.2, 2.18, .07, .06)
    for i in range(5):
        x = -1.15 + .57 * i
        painted(m, (.8, .8, .77), lambda: m.ball(x, -.2, 2.47, .13, .16, .13, "RM_COAT", 16, 10))
        m.box(x - .09, x + .09, -.365, -.3, 2.43, 2.47, "VN_DARKM")
    block(m, -1.45, 1.45, -.38, -.02, 2.32, 2.37, "RM_STEEL", .01)
    for i in range(fine(30)):
        t = i / 29
        m.ball(-1.4 + 2.8 * t, -.31, 1.0 - .16 * math.sin(math.pi * t), .022, .012, .016, "RM_STEEL", 6, 4)
    return shut(m, (-1.5, 1.5, -.4, 0, 2.4))


def column():
    """A post under the floor above: clad to the hip in navy, a strip of light down two sides, bolted to the floor."""
    m = Mesh()
    detail.bevel_box(m, -.16, .16, -.16, .16, 0, H, "RM_COATGREY", .03)
    detail.bevel_box(m, -.21, .21, -.21, .21, 0, .1, "RM_STEEL", .015)
    detail.bevel_box(m, -.19, .19, -.19, .19, .1, 1.16, "RM_COATNAVY", .035)
    detail.bevel_box(m, -.2, .2, -.2, .2, 1.16, 1.2, "VN_GOLD", .01)
    detail.bevel_box(m, -.24, .24, -.24, .24, H - .3, H, "RM_COAT", .05)
    for s in (-1, 1):
        detail.bevel_box(m, -.055, .055, *sorted((s * .16, s * .195)), 1.5, 2.9, "RM_STEEL", .01)
        m.box(-.028, .028, *sorted((s * .195, s * .199)), 1.55, 2.85, "TUBEGLASS")
        for x in (-.15, .15):
            for t in (-1, 1):
                detail.turned(m, x, s * .185, .1, [(.018, 0), (.018, .014), (0, .016)], "RM_STEEL", 6)
        for z in (.35, 1.0):
            detail.turned(m, 0, s * .19, z, [(.012, 0), (.012, .006), (0, .008)], "RM_STEEL", 6, "y")
        m.box(*sorted((s * .16, s * .166)), -.05, .05, 2.2, 2.55, "VN_PAPER")
    return shut(m, (-.21, .21, -.21, .21, H))


def banner():
    """The regiment's cloth from a rod, the star on it."""
    m = Mesh()
    z0, z1 = 1.35, 3.5
    m.tube([(-.62, -.1, z1), (.62, -.1, z1)], .018, "VN_GOLD", 10)
    for x in (-.62, .62):
        m.ball(x, -.1, z1, .035, .03, .03, "VN_GOLD", 10, 7)
    for x in (-.45, .45):
        m.bar((x, 0, z1 + .03), (x, -.1, z1), .012, "RM_STEEL")
    n = (30, 15, 6, 2)[detail.LOD]
    fold = lambda u, v: -.1 - .022 * math.sin(20.1 * u + .6) * (.35 + .65 * (1 - v)) - .012 * math.sin(7 * u + 3 * v)
    tail = lambda u: z0 + .28 * abs(2 * u - 1)
    cloth = lambda u, v, o=0.0: (-.52 + 1.04 * u, fold(u, v) - o, tail(u) + (z1 - tail(u)) * v)
    m.grid(cloth, n, n, "RM_CLOTH", (.4, .05, .045))
    m.grid(lambda u, v: cloth(1 - u, v, -.004), n, n, "RM_CLOTH", (.3, .04, .035))
    for a, b in ((.03, .07), (.93, .97)):
        m.grid(lambda u, v: cloth(a + (b - a) * u, v, .003), 2, n, "RM_CLOTH", (.75, .56, .26))
    emblem(m, front(-.136), 0, 2.6, .24, 0, "cloth")
    m.hulls = []
    return m


PIECES = {"VN_GB_Column": column, "VN_GB_Banner": banner}
PIECES.update({"VN_GB_Wall" + k: (lambda k=k: wall(k)) for k in ("Plain", "Window", "Board", "Door", "Out")})
PIECES.update({"VN_GB_Floor": floor, "VN_GB_Ceiling": ceiling, "VN_GB_Bunk": bunk, "VN_GB_Lockers": lockers, "VN_GB_Mess": mess_table, "VN_GB_Servery": servery, "VN_GB_Desk": duty_desk, "VN_GB_Map": map_table,
               "VN_GB_Screens": screen_wall, "VN_GB_Bars": lambda: cell_front(False), "VN_GB_BarsWay": lambda: cell_front(True), "VN_GB_CellBed": cell_bed, "VN_GB_Guns": gun_rack})
