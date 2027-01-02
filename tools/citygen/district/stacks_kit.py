"""The Stacks (ST_*): the housing belt. Blocks as long as a street, cast in rough concrete and filled with homes that were pushed in like
drawers, each painted and patched by whoever lives in it; open galleries, towers of green racks, bridges between them, trade underneath.

Same bays as the core's (core_kit.py): 6 m wide, 6 m high on the ground and 12 m above, wall plane at y = 0, street towards -Y.
"""
import math
import random

import detail
from core_kit import STOREY, TAU, bush, condenser, glazing, panel, rail, run, share, trail
from kit import Mesh

PAINTS = ((.78, .74, .64), (.36, .46, .44), (.62, .4, .22), (.24, .33, .42), (.7, .56, .3), (.5, .52, .5), (.46, .2, .15), (.33, .42, .28), (.8, .78, .74), (.55, .44, .36))  # what the homes were painted with, long faded
WASH = ((.6, .5, .4), (.3, .1, .09), (.5, .52, .5), (.12, .2, .3), (.62, .42, .2), (.16, .28, .22))
FRUIT = ((.62, .1, .06), (.75, .42, .08), (.2, .34, .1), (.72, .6, .16), (.34, .08, .2), (.5, .3, .16))


def hoop(m, x, y, z, r, t, mat, n=20, k=6, axis="y"):
    """An upright ring, seen from along its axis."""
    at = lambda a: (x + r * math.cos(a), y, z + r * math.sin(a)) if axis == "y" else (x, y + r * math.cos(a), z + r * math.sin(a))
    m.tube([at(TAU * i / n) for i in range(n + 1)], t, mat, k)


def lines(m, r, a, b, y, z, n):
    """Washing on a line."""
    m.tube([(a, y, z), ((a + b) / 2, y, z - .05), (b, y, z)], .006, "CABLE", 4)
    x = a + .15
    while x < b - .4 and n:
        w, h = r.uniform(.3, .6), r.uniform(.45, .95)
        dye, p = r.choice(WASH), r.uniform(0, 6)
        for s in (0, 1):
            m.grid(lambda u, v: (x + w * (u if s else 1 - u), y + (.004 if s else -.004) + .035 * math.sin(7 * u + 3 * v + p) * v, z - .04 - h * v), 6, 6, "GOODS", dye)
        x += w + r.uniform(.05, .3)
        n -= 1


def pots(m, r, x, y, z, n):
    for k in range(n):
        q = x + .34 * k + r.uniform(-.05, .05)
        h = r.uniform(.16, .3)
        detail.turned(m, q, y, z, [(.09, 0), (.13, h * .8), (.15, h * .82), (.15, h), (.12, h), (.11, h * .8)], r.choice(("BRICK", "VN_WHITE", "BRICK")), 12)
        bush(m, r, q, y, z + h * .8, .17, .17, r.uniform(.25, .8), 46, .12)


def capsule(m, r, x, z, w, out, paint, room, kind):
    """One home as it was pushed into the frame: a shell with rounded edges, a big window, vents, straps, and what its people hung on it."""
    a, b, lo, hi = x - w / 2, x + w / 2, z + .16, z + STOREY - .2
    detail.bevel_box(m, a, b, -out, .9, lo, hi, "ST_SHELL", .06, paint)
    f = -out
    wa, wb = (a + .3, b - .3) if kind == 0 else (a + .24, a + w * .58) if kind == 1 else (a + w * .4, b - .24)
    detail.bevel_box(m, wa - .08, wb + .08, f - .07, f + .02, lo + .72, hi - .34, "VN_DARKM", .02)
    glazing(m, wa, wb, lo + .8, hi - .42, f - .075, room, 2, transom=.7)
    if detail.LOD < 2:
        for q in (a + .1, b - .1):  # straps with bolts hold it in the frame
            m.box(q - .035, q + .035, f - .012, f + .01, lo + .05, hi - .05, "VN_STEEL")
            for zz in (lo + .2, (lo + hi) / 2, hi - .2):
                detail.turned(m, q, f - .012, zz, [(.022, 0), (.022, .012), (0, .016)], "VN_STEEL", 6, "y")
        for k in range(4):
            m.box(a + .3, b - .3, f - .006, f + .01, lo + .14 + .11 * k, lo + .17 + .11 * k, "VN_DARKM")
    if kind:
        c = b - .45 if kind == 1 else a + .45
        panel(m, c - .28, c + .28, lo + 1.5, hi - .5, f + .01, "VN_GREY", True)
        if detail.LOD < 3:
            condenser(m, c, f - .02, lo + .62, r)
    roll = r.random()
    if roll < .4:  # a sheet over the window
        t = r.choice(("SHEET", "VN_COPPER", "TARP"))
        n = 8 if detail.LOD < 2 else 2
        m.grid(lambda u, v: (wa - .15 + (wb - wa + .3) * u, f - .05 - .8 * v, hi - .3 - .3 * v - .035 * math.sin(u * TAU * 2) * v), n, 2, t, smooth=False)
        m.grid(lambda u, v: (wb + .15 - (wb - wa + .3) * u, f - .05 - .8 * v, hi - .32 - .3 * v - .035 * math.sin((1 - u) * TAU * 2) * v), n, 2, t, smooth=False)
        for q in (wa, wb):
            m.bar((q, f, hi - .75), (q, f - .78, hi - .62), .012, "VN_STEEL")
    if .3 < roll < .75 and detail.LOD < 3:  # a cage for plants and washing
        d = .55
        for zz in (lo + .5, lo + .95, lo + 1.35):
            m.tube([(wa, f, zz), (wa, f - d, zz), (wb, f - d, zz), (wb, f, zz)], .012, "VN_DARKM", 4)
        n = (12, 6, 3, 0)[detail.LOD]
        for k in range(n + 1):
            q = wa + (wb - wa) * k / n
            m.bar((q, f - d, lo + .5), (q, f - d, lo + 1.35), .008, "VN_DARKM")
        m.box(wa, wb, f - d, f, lo + .47, lo + .5, "VN_DARKM")
        pots(m, r, wa + .2, f - .28, lo + .5, int((wb - wa - .3) / .34))
        for _ in range(3):
            trail(m, r, r.uniform(wa, wb), f - d, lo + .55, r.uniform(.5, 1.7))
    elif roll > .8 and detail.LOD < 2:
        for q in (wa, wb):
            m.bar((q, f, lo + .75), (q, f - .7, lo + .8), .014, "VN_STEEL")
        lines(m, r, wa, wb, f - .62, lo + .8, 4)


def face_home(kind):
    """Two homes to a storey between raw concrete frames; no two stand out equally far or keep the same paint."""
    r = random.Random(700 + kind)
    m = Mesh()
    for s in range(3):
        z = s * STOREY
        detail.bevel_box(m, -3, 3, -.16, 1.2, z - .14, z + .14, "FINISH", .03)
        for i, x in enumerate((-1.5, 1.5)):
            empty = (kind * 5 + s * 2 + i) % 9 == 4
            if empty:  # a gap where a home is missing: the bare frame, a net, somebody's garden
                m.box(x - 1.3, x + 1.3, 1.1, 1.2, z + .14, z + STOREY - .14, "VN_DARKM")
                rail(m, x - 1.3, x + 1.3, -.02, z + .14, "bars", r)
                pots(m, r, x - 1.0, .35, z + .14, 6)
                lines(m, r, x - 1.28, x + 1.28, .15, z + 3.2, 4)
                continue
            capsule(m, r, x, z, 2.62, r.choice((.12, .3, .3, .55, .85)), PAINTS[(kind * 3 + s * 4 + i * 7 + r.randrange(2)) % len(PAINTS)], 1 + s * 2 + i, r.randrange(3))
    for x, w in ((-3.0, .3), (0.0, .2)):
        detail.bevel_box(m, x - w / 2 if x else -w / 2, x + w / 2, -.26, 1.2, 0, 12, "FINISH", .04)
    if detail.LOD < 3:  # water, waste and power climb in the joint between two homes
        for k, (q, mat) in enumerate(((.17, "VN_GREY"), (.27, "RUST"), (-.2, "VN_COPPER"))):
            m.tube([(q, -.1, 0), (q, -.1, 12)], .045 - .008 * k, mat, 8)
        for z in (1.9, 5.9, 9.9):
            m.box(-.28, .36, -.2, -.08, z, z + .06, "VN_STEEL")
            m.tube([(.17, -.1, z + .3), (.3, -.14, z + .34), (.42, -.1, z + .3)], .03, "VN_GREY", 6)
        m.tube([(-.26, -.16, 12), (-.3, -.2, 8.2), (-.24, -.17, 4.1), (-.28, -.18, 0)], .016, "CABLE", 5)
    return m


def face_deck(kind):
    """A gallery one reaches the homes by: a thick parapet with holes cast in it, doors that differ, lamps, bicycles, pots, pipes overhead."""
    r = random.Random(730 + kind)
    m = Mesh()
    for s in range(3):
        z = s * STOREY
        detail.bevel_box(m, -3, 3, -.5, 1.9, z - .24, z + .06, "FINISH", .03)
        m.box(-3, 3, -.36, 1.7, z + .06, z + .072, "VN_TREAD", skip="-z")
        # The parapet: uprights and rails cast in one, dark behind the holes.
        detail.bevel_box(m, -3, 3, -.5, -.36, z + .06, z + .3, "FINISH", .02)
        detail.bevel_box(m, -3, 3, -.54, -.32, z + .98, z + 1.12, "FINISH", .02)
        n = (15, 15, 6, 2)[detail.LOD]
        for k in range(n):
            q = -3 + 6 * (k + .5) / n
            m.box(q - 1.7 / n, q + 1.7 / n, -.48, -.38, z + .3, z + .98, "FINISH", skip="+z-z")
        # The wall behind: two doors, two windows, meters.
        m.box(-3, 3, 1.7, 1.9, z + .06, z + STOREY - .24, "FINISH")
        for i, x in enumerate((-1.75, 1.25)):
            mat = r.choice(("SHUTTERWOOD", "VN_NAVY", "VN_CRIMSON", "VN_COPPER", "DARKWOOD"))
            m.box(x - .52, x + .52, 1.62, 1.72, z + .07, z + 2.25, "VN_DARKM")
            detail.bevel_box(m, x - .44, x + .44, 1.58, 1.64, z + .09, z + 2.16, mat, .015)
            if detail.LOD < 2:
                for a, b in ((.25, 1.0), (1.15, 2.0)):
                    detail.sweep(m, [(x - .32, z + a), (x + .32, z + a), (x + .32, z + b), (x - .32, z + b)], [(0, 0), (.02, .015), (.05, .0)], 1.58, mat)
                m.tube([(x + .34, 1.57, z + 1.05), (x + .34, 1.51, z + 1.05), (x + .24, 1.51, z + 1.05)], .012, "VN_STEEL", 6)
                m.box(x - .3, x + .3, 1.2, 1.55, z + .072, z + .09, "GOODS", r.choice(WASH))
                detail.bevel_box(m, x + .7, x + .95, 1.6, 1.7, z + 1.3, z + 1.75, "VN_GREY", .01)
                m.tube([(x + .82, 1.66, z + 1.75), (x + .82, 1.66, z + 3.4)], .014, "CABLE", 5)
            w = x + 1.62 if i == 0 else x - 1.25
            glazing(m, w - .5, w + .5, z + .95, z + 2.3, 1.68, 1 + s * 2 + i, 2, transom=0)
            if detail.LOD < 2:
                for k in range(6):
                    m.bar((w - .45 + .18 * k, 1.6, z + .97), (w - .45 + .18 * k, 1.6, z + 2.28), .009, "VN_DARKM")
        for k, (y, q, mat) in enumerate(((1.35, .06, "VN_GREY"), (1.18, .045, "RUST"), (1.05, .03, "VN_COPPER")) if detail.LOD < 3 else ()):
            m.tube([(-3, y, z + STOREY - .36), (3, y, z + STOREY - .36)], q, mat, 8)
        detail.turned(m, 0, .6, z + STOREY - .24, [(.12, 0), (.12, -.04), (.1, -.09), (0, -.1)], "LAMPGLASS", 14)
        roll = (s + kind) % 3
        if roll == 0:
            pots(m, r, -2.6, 1.3, z + .07, 3)
            lines(m, r, -2.9, 2.9, -.1, z + 3.1, 6)
        elif roll == 1 and detail.LOD < 2:  # a bicycle against the rail
            x = r.uniform(-1.5, 1.2)
            for q in (0, 1.02):
                hoop(m, x + q, -.2, z + .4, .32, .017, "AV_TYRE", 22, 5, "y")
                hoop(m, x + q, -.2, z + .4, .29, .008, "VN_STEEL", 22, 4, "y")
            for p in ([(0, .4), (.38, .82), (.86, .8), (.42, .36), (0, .4)], [(.38, .82), (.42, .36)], [(1.02, .4), (.84, .95), (.7, .98)], [(.42, .36), (.32, .95)]):
                m.tube([(x + a, -.2, z + b) for a, b in p], .016, r.choice(("VN_NAVY", "VN_CRIMSON")), 6)
            detail.bevel_box(m, x + .2, x + .44, -.26, -.14, z + .94, z + .99, "DARKWOOD", .01)
        else:
            for k in range(3):
                detail.bevel_box(m, -1.0 + .5 * k, -.58 + .5 * k, 1.2, 1.56, z + .07, z + r.uniform(.3, .7), r.choice(("GOODS", "SHUTTERWOOD", "VN_NAVY")), .02)
            bush(m, r, 2.3, .1, z + .5, .4, .3, .8, 120, .16)
            detail.bevel_box(m, 1.9, 2.7, -.1, .3, z + .07, z + .55, "BRICK", .02)
    detail.bevel_box(m, -3.16, -2.84, -.6, 1.9, 0, 12, "FINISH", .04)
    return m


def face_farm(kind):
    """A growing tower: racks of greens behind tall glass in steel, gutters and pump lines, soft white lamps over the beds."""
    r = random.Random(760 + kind)
    m = Mesh()
    m.box(-3, 3, 1.5, 1.6, 0, 12, "VN_WHITE")
    n = 8
    for k in range(n):  # shelves of green, every metre and a half
        z = 12 * k / n
        m.box(-2.9, 2.9, .2, 1.5, z + .06, z + .16, "VN_STEEL")
        m.box(-2.9, 2.9, .24, 1.46, z + .16, z + .24, "SOIL", skip="-z")
        tall = r.choice((.35, .5, .8))
        if detail.LOD < 3:
            for i in range((14, 10, 6)[detail.LOD]):
                x = -2.8 + 5.6 * (i + .5) / (14, 10, 6)[detail.LOD]
                bush(m, r, x, .5, z + .22, .26, .24, tall * r.uniform(.8, 1.15), 34, .17)
                bush(m, r, x, 1.05, z + .22, .26, .24, tall * r.uniform(.8, 1.15), 18, .19)
                if i % 3 == 0 and kind and detail.LOD == 0:
                    for _ in range(4):
                        m.ball(x + r.uniform(-.2, .2), .34 + r.uniform(0, .2), z + .3 + r.uniform(0, tall), .035, .035, .035, "GOODS", 7, 5, r.choice(FRUIT))
        else:
            m.box(-2.9, 2.9, .3, 1.3, z + .24, z + .24 + tall, "LEAF", (.7, .8, .5))
        m.box(-2.7, 2.7, .62, .7, z + 1.36, z + 1.4, "LAMPGLASS")
    # Glass in steel, some lights of it tilted open.
    for k in range(6):
        z = 2.0 * k
        for i in range(3):
            a, b = -2.9 + 1.96 * i, -2.9 + 1.96 * i + 1.88
            lean = .35 if (k * 3 + i * 5 + kind) % 7 == 2 else 0
            m.face([(a, -.02 - lean, z + .1), (b, -.02 - lean, z + .1), (b, -.02, z + 1.92), (a, -.02, z + 1.92)], "VN_ROOFGLASS")
            if detail.LOD < 2:
                for p, q in (((a, z + .1), (b, z + .1)), ((a, z + 1.92), (b, z + 1.92))):
                    y = -.03 - (lean if p[1] < z + 1 else 0)
                    m.box(p[0], q[0], y - .02, y + .02, p[1] - .02, p[1] + .02, "VN_WHITE")
                if lean:
                    for q in (a + .1, b - .1):
                        m.bar((q, -.02, z + .7), (q, -.24, z + .5), .012, "VN_STEEL")
        m.box(-3, 3, -.1, .06, z - .05, z + .06, "VN_WHITE")
    for x in (-2.94, -.98, .98):
        detail.bevel_box(m, x - .06, x + .06, -.16, .1, 0, 12, "VN_WHITE", .015)
    detail.bevel_box(m, -3.14, -2.86, -.3, 1.5, 0, 12, "FINISH", .03)
    if detail.LOD < 3:
        for q, mat, w in ((-2.7, "VN_COPPER", .05), (-2.55, "VN_GREY", .07)):
            m.tube([(q, -.24, 0), (q, -.24, 12)], w, mat, 8)
        for k in range(4):
            m.tube([(-2.7, -.24, 3 * k + 1.2), (-2.2, -.24, 3 * k + 1.2), (-2.2, .3, 3 * k + 1.2)], .025, "VN_COPPER", 6)
        for z in (3.9, 9.9):  # a walk for those who pick
            for y in (-.9, -.16):
                m.box(-3, 3, y - .03, y + .03, z - .08, z, "VN_DARKM")
            for i in range((20, 10, 4)[detail.LOD]):
                x = -3 + 6 * (i + .5) / (20, 10, 4)[detail.LOD]
                m.box(x - .06, x + .06, -.88, -.18, z - .03, z, "VN_STEEL")
            rail(m, -3, 3, -.9, z, "bars" if detail.LOD < 2 else "sheet", r)
    return m


def face_core(kind):
    """Stairs in the open air, zig-zag behind slats, beside ducts as wide as a man."""
    r = random.Random(790 + kind)
    m = Mesh()
    m.box(-3, 3, 1.7, 1.8, 0, 12, "FINISH")
    detail.bevel_box(m, -3, -2.7, -.3, 1.8, 0, 12, "FINISH", .04)
    detail.bevel_box(m, .75, 1.05, -.3, 1.8, 0, 12, "FINISH", .04)
    for s in range(6):  # half flights
        z = 2.0 * s
        up = s % 2 == 0
        n = (11, 11, 5, 1)[detail.LOD]
        for k in range(n):
            t = k / n
            x = -2.2 + 2.4 * (t if up else 1 - t)
            m.box(x - .16, x + 2.4 / n - .02 if n > 1 else x + 2.4, .1 if up else .85, .8 if up else 1.6, z + 2 * t, z + 2 * t + (.2 if n > 1 else 2), "FINISH")
        x = .5 if up else -2.45
        m.box(x - .28, x + .28, .1, 1.6, z + 1.86, z + 2.02, "FINISH")
        m.tube([(-2.2, .08, z + (1.0 if up else 3.0)), (.2, .08, z + (3.0 if up else 1.0))], .025, "VN_STEEL", 6)
    n = (30, 20, 8, 3)[detail.LOD]
    for k in range(n):  # slats
        z = 12 * k / n
        if (k // 5 + kind) % 4 != 3:
            m.box(-2.7, .75, -.2, -.14, z, z + 6.5 / n, "VN_GREY" if kind else "SHUTTERWOOD")
    for z in (1.0, 5.0, 9.0):
        detail.turned(m, -.9, 1.7, z + 1.5, [(.0, -.14), (.09, -.13), (.11, -.02), (.11, 0)][::-1], "LAMPGLASS", 12, "y")
    if detail.LOD < 3:
        for x, w, mat in ((1.6, .42, "VN_GREY"), (2.42, .3, "VN_COPPER")):
            m.tube([(x, .5, 0), (x, .5, 12)], w, mat, 16)
            for z in (1, 3, 5, 7, 9, 11):
                detail.ring(m, x, .5, z, w + .01, .025, "VN_STEEL", 18, 5)
        for z in (2.2, 6.2, 10.2):
            m.box(1.05, 3, .4, 1.7, z - .05, z + .05, "VN_DARKM")
            m.tube([(1.6, .4, z + 1), (1.6, -.1, z + 1.1), (1.6, -.36, z + 1.0)], .24, "VN_GREY", 14)
        for q in (2.8, 2.88):
            m.tube([(q, .3, 0), (q, .3, 12)], .03, "RUST", 6)
    return m


def under_open(m):
    """A shutter rolled up over the way in, a wired window beside it, the board and the rain sheet of its neighbours."""
    m.box(-3, 3, .1, .52, -.02, .03, "CONC")
    m.box(-2.6, -.1, .14, .17, .03, .036, "VN_STEEL", skip="-z")
    for a, b in ((-2.65, -.05), (.1, 2.9)):
        detail.bevel_box(m, a, b, .02, .34, 3.3, 3.75, "SHUTTERBOX", .03)
        for q in (a, b - .06):
            m.box(q, q + .06, .08, .22, 0, 3.3, "VN_STEEL")
    for k in range((4, 3, 1, 1)[detail.LOD]):
        z = 2.9 + .1 * k
        m.box(-2.59, -.11, .12, .17, z, z + .085, "SHUTTER")
    m.box(-2.59, -.11, .11, .18, 2.86, 2.9, "RUST")
    m.box(-3, 3, .3, .5, 3.7, 4.7, "INTERIOR")
    m.box(2.9, 3, .1, .5, 0, 4.7, "FINISH")
    m.box(-.05, .1, .1, .5, 0, 3.75, "FINISH")
    detail.bevel_box(m, .1, 2.9, .04, .48, 0, .8, "BRICK", .015)
    detail.bevel_box(m, .06, 2.94, -.06, .5, .8, .86, "CONC", .012)
    m.box(.1, 2.9, .2, .212, .86, 3.3, "VN_ROOFGLASS")
    for x in (.1, 1.0, 1.95, 2.84):
        m.box(x, x + .06, .16, .25, .86, 3.3, "VN_STEEL", skip="+z-z")
    for z in (.86, 2.3, 3.24):
        m.box(.1, 2.9, .17, .245, z, z + .05, "VN_STEEL")
    panel(m, -2.65, 2.9, 3.8, 4.62, .02, "VN_COPPER", True)
    n = 12 if detail.LOD < 2 else 3
    for flip in (0, 1):
        m.grid(lambda u, v: (-2.7 + 5.6 * (u if flip else 1 - u), .0 - 1.75 * v, 3.72 - .012 * flip - .75 * v - .07 * math.sin(math.pi * v) + .03 * math.sin(u * TAU * 5) * v), n, 4, "TARP")
    for x in (-2.6, .05, 2.8):
        m.bar((x, .0, 2.9), (x, -1.7, 2.96), .018, "VN_STEEL")
    m.tube([(-2.7, -1.72, 2.97), (2.9, -1.72, 2.97)], .02, "VN_STEEL", 6)
    box = lambda x0, x1, y0, y1, z1: [round(c, 2) for z in (0, z1) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)) for c in (x, y, z)]
    m.hulls = [box(-3.35, -2.6, -.5, .5, 4.9), box(-.1, 3, -.06, .5, 4.7)]
    return m


def under(kind):
    """The ground floor, 6 m: a shop behind a roller shutter, a cook's counter, a workshop, a way in, a blind end with meters and vents."""
    r = random.Random(820 + kind)
    m = Mesh()
    deep = 3.4
    detail.bevel_box(m, -3, 3, -.3, .5, 4.7, 6.0, "FINISH", .04)  # the beam that carries it all
    if detail.LOD < 2:
        for x in (-2, 0, 2):
            m.box(x - .02, x + .02, -.31, -.29, 4.75, 5.95, "VN_DARKM")
        for k in range(12):
            detail.turned(m, -2.75 + .5 * k, -.3, 5.8, [(.03, 0), (.03, .01), (0, .02)], "VN_STEEL", 6, "y")
    detail.bevel_box(m, -3.3, -2.7, -.45, .5, 0, 4.9, "FINISH", .05)
    m.box(-3.32, -2.68, -.47, .5, 0, .5, "VN_DARKM")
    if kind in (5, 6):  # blind: corner bays
        m.box(-3, 3, .1, .5, 0, 4.7, "FINISH")
        for k in range(4):
            panel(m, -2.6 + 1.35 * k, -1.25 + 1.35 * k, .1, 2.4, .1, "VN_GREY" if k % 2 else "VN_NAVY", True)
        for k in range((14, 7, 3, 1)[detail.LOD]):
            z = 2.7 + 1.6 * k / (14, 7, 3, 1)[detail.LOD]
            m.box(-2.4, .4, .0, .08, z, z + .07, "VN_DARKM")
        for k in range(5):
            detail.bevel_box(m, .8 + .4 * k, 1.14 + .4 * k, -.06, .1, 2.8, 3.4, "VN_GREY", .015)
            m.tube([(.97 + .4 * k, .02, 3.4), (.97 + .4 * k, .02, 4.7)], .018, "CABLE", 5)
        m.hulls = [[round(c, 2) for z in (0, 5.9) for x, y in ((-3, -.2), (3, -.2), (3, .5), (-3, .5)) for c in (x, y, z)]]
        return m
    if kind == 9:  # open: the room behind it is the rule's (docs/design/city-rooms.md)
        return under_open(m)
    if kind == 10:  # open too, and somebody's home
        import home_kit
        return home_kit.under_home(m)
    m.box(-3, 3, .3, deep, -.02, .03, "TILEFLOOR")
    for a, b in ((-3, -2.95), (2.95, 3)):
        m.box(a, b, .3, deep, 0, 4.7, "INTERIOR")
    m.box(-3, 3, deep, deep + .06, 0, 4.7, "INTERIOR")
    m.box(-3, 3, .3, deep, 4.2, 4.26, "INTERIOR")
    hulls = [(-3.35, -2.65, -.5, .5, 4.9), (-3, 3, .2, deep, 5.9)]
    if kind == 3:  # the way into the block: a deep porch, a gate of bars, letter boxes, a map of the house on tin
        m.box(-3, -1.6, .2, .5, 0, 4.7, "FINISH")
        m.box(1.6, 3, .2, .5, 0, 4.7, "FINISH")
        m.box(-1.6, 1.6, .2, .5, 3.4, 4.7, "FINISH")
        for k in range((15, 9, 4, 0)[detail.LOD]):
            x = -1.5 + 3.0 * (k + .5) / (15, 9, 4, 1)[detail.LOD]
            m.bar((x, .3, .05), (x, .3, 3.35), .014, "VN_DARKM")
        for z in (.1, 1.2, 2.6, 3.36):
            m.box(-1.6, 1.6, .27, .33, z - .025, z + .025, "VN_DARKM")
        for i in range(5):
            for k in range(6):
                detail.bevel_box(m, 1.68 + .22 * i, 1.88 + .22 * i, .12, .2, 1.0 + .2 * k, 1.18 + .2 * k, "VN_COPPER" if (i * 3 + k) % 5 else "VN_GREY", .008)
        m.box(-2.7, -1.75, .15, .2, 1.2, 2.3, "VN_WHITE")
        detail.sweep(m, [(-2.7, 1.2), (-1.75, 1.2), (-1.75, 2.3), (-2.7, 2.3)], [(0, 0), (.0, .03), (.05, .03), (.05, 0)], .15, "VN_STEEL")
        run(m, -2.2, 2.2, [(.3, 3.75), (-1.1, 3.62), (-1.14, 3.58), (-1.14, 3.46), (-1.1, 3.44), (.3, 3.5)], "FINISH", True)
        for x in (-1, 1):
            detail.turned(m, x, -.6, 3.5, [(.12, 0), (.11, -.05), (0, -.06)], "LAMPGLASS", 14)
        pots(m, r, -2.5, -.2, 0, 3)
    else:
        shut = kind == 2
        # Shutter boxes, a guide either side, a board with no letters.
        for a, b in ((-2.65, -.05), (.1, 2.9)):
            detail.bevel_box(m, a, b, .02, .34, 3.3, 3.75, "SHUTTERBOX", .03)
            low = 0.05 if shut and a < 0 else 2.75
            n = (22, 11, 4, 1)[detail.LOD] if low < 1 else 3
            for k in range(n):
                z = low + (3.3 - low) * k / n
                m.box(a + .06, b - .06, .12, .17, z, z + .85 * (3.3 - low) / n, "SHUTTER")
            for q in (a, b - .06):
                m.box(q, q + .06, .08, .22, 0, 3.3, "VN_STEEL")
        panel(m, -2.65, 2.9, 3.8, 4.62, .02, ("DARKWOOD", "VN_CRIMSON", "VN_NAVY", "", "VN_COPPER")[kind], True)
        t = ("TARP", "AWNING", "SHEET", "", "TARP")[kind]  # what keeps the rain off
        n = 12 if detail.LOD < 2 else 3
        for flip in (0, 1):
            m.grid(lambda u, v: (-2.7 + 5.6 * (u if flip else 1 - u), .0 - 1.75 * v, 3.72 - .012 * flip - .75 * v - .07 * math.sin(math.pi * v) + .03 * math.sin(u * TAU * 5) * v), n, 4, t)
        for x in (-2.6, .05, 2.8):
            m.bar((x, .0, 2.9), (x, -1.7, 2.96), .018, "VN_STEEL")
        m.tube([(-2.7, -1.72, 2.97), (2.9, -1.72, 2.97)], .02, "VN_STEEL", 6)
        for x in (-1.4, 1.5):
            m.tube([(x, 1.3, 4.2), (x, 1.3, 3.2)], .008, "CABLE", 4)
            detail.shade(m, x, 1.3, 3.0, .24, .16, "VN_WHITE")
            detail.bulb(m, x, 1.3, 3.08, .05, .12, 12)
        if kind in (0, 4):  # things for a household, heaped on the step and hung over it
            for lvl in range(5):
                z = .5 + .62 * lvl
                m.box(-2.85, 2.85, deep - .5, deep, z - .03, z, "DARKWOOD")
                x = -2.8
                while x < 2.7 and detail.LOD < 3:
                    w = r.uniform(.14, .4)
                    m.box(x, x + w * .9, deep - .44, deep - .05, z, z + r.uniform(.15, .5), "GOODS", r.choice(WASH + FRUIT))
                    x += w * (1 if detail.LOD == 0 else 1.7)
            for i in range(5):
                x = -2.3 + 1.1 * i
                m.box(x - .48, x + .48, -.75, .1, .0, .42, "SHUTTERWOOD")
                for k in range((26, 12, 5, 0)[detail.LOD]):
                    m.ball(x + r.uniform(-.4, .4), -.33 + r.uniform(-.34, .34), .45 + r.uniform(0, .1), .075, .075, .07, "GOODS", 9, 6, FRUIT[(i + kind) % 6] if r.random() < .85 else r.choice(FRUIT))
            for k in range(9 if detail.LOD < 2 else 0):
                x = -2.4 + .62 * k
                m.tube([(x, -1.5, 3.0), (x, -1.5, 2.72)], .005, "CABLE", 3)
                m.tube([(x, -1.5, 2.72), (x, -1.5, 2.6), (x, -1.5, 2.45), (x, -1.5, 2.38)], [.02, r.uniform(.08, .16), r.uniform(.1, .18), .03], "GOODS", 10, r.choice(WASH))
        elif kind == 1:  # a cook's counter with stools
            detail.bevel_box(m, -2.6, 2.8, -.1, .5, 0, 1.0, "BRICK", .02)
            detail.bevel_box(m, -2.7, 2.9, -.4, .6, 1.0, 1.06, "VN_STEEL", .012)
            for x in (-2.0, -1.0, 0.0, 1.0, 2.0):
                detail.turned(m, x, -.8, 0, [(.2, 0), (.2, .03), (.03, .05), (.03, .66), (.19, .68), (.19, .74), (0, .76)], "VN_CRIMSON" if x % 2 else "VN_STEEL", 14)
                detail.turned(m, x + .3, .05, 1.06, [(.04, 0), (.1, .07), (.1, .075), (.03, .02), (0, .02)], "VN_WHITE", 14)
            detail.bevel_box(m, -2.4, 2.4, 1.6, 2.3, 0, .95, "VN_STEEL", .02)
            for x in (-1.6, -.4, .8, 1.8):
                detail.turned(m, x, 1.95, .95, [(.18, 0), (.26, .06), (.27, .34), (.25, .34), (.24, .1), (0, .08)], "VN_STEEL", 18)
            detail.bevel_box(m, -2.2, 2.2, 1.5, 2.4, 2.5, 3.0, "VN_STEEL", .05)
            m.tube([(0, 2.0, 3.0), (0, 2.0, 4.2)], .22, "VN_STEEL", 12)
        else:  # somebody mends motors here: a bench, tyres, tools on the wall
            detail.bevel_box(m, .3, 2.7, 2.4, 3.1, .82, .9, "WOOD", .015)
            for x in (.45, 2.5):
                m.box(x, x + .1, 2.45, 3.05, 0, .82, "WOOD")
            for k in range(5):
                m.tube([(.6 + .45 * k, deep - .02, 1.6), (.6 + .45 * k, deep - .06, 2.3)], r.uniform(.02, .06), "VN_STEEL", 6)
            for k in range(4):
                detail.turned(m, 2.35, -.35, .2 * k, [(.18, .02), (.3, 0), (.34, .06), (.34, .14), (.3, .2), (.18, .18)], "AV_TYRE", 20)
            for k in range(3):
                detail.bevel_box(m, .4 + .55 * k, .85 + .55 * k, -.2, .2, 0, .5 + .1 * (k % 2), r.choice(("VN_NAVY", "RUST", "VN_GREY")), .02)
    box = lambda x0, x1, y0, y1, z1: [round(c, 2) for z in (0, z1) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)) for c in (x, y, z)]
    m.hulls = [box(*h) for h in hulls]
    return m


def edge(kind):
    """The rim of a roof: a low wall, then panels that drink sun on raked frames, or washing and beans; z = 0 is the roof."""
    r = random.Random(850 + kind)
    m = Mesh()
    run(m, -3, 3, [(.16, .8), (-.2, .8), (-.24, .76), (-.24, .62), (-.18, .58), (-.18, -.2), (.16, -.2)], "FINISH", False)
    m.box(-3, 3, .14, .17, 0, .8, "FINISH")
    if kind == 0:
        for i in range(3):
            a = -2.95 + 2 * i
            z0, z1, y0, y1 = .9, 2.0, -.1, 1.5
            m.face([(a, y0, z0), (a + 1.88, y0, z0), (a + 1.88, y1, z1), (a, y1, z1)], "VN_SOLAR")
            m.face([(a + 1.88, y0, z0 - .05), (a, y0, z0 - .05), (a, y1, z1 - .05), (a + 1.88, y1, z1 - .05)], "VN_GREY")
            for p, q in (((a, y0, z0 - .02), (a + 1.88, y0, z0 - .02)), ((a, y1, z1 - .02), (a + 1.88, y1, z1 - .02)), ((a, y0, z0 - .02), (a, y1, z1 - .02)), ((a + 1.88, y0, z0 - .02), (a + 1.88, y1, z1 - .02))):
                m.bar(p, q, .03, "VN_WHITE")
            for x in (a + .2, a + 1.68):
                m.bar((x, y1 - .1, z1 - .1), (x, y1, 0), .025, "VN_STEEL")
                m.bar((x, y0 + .1, z0), (x, .1, .7), .025, "VN_STEEL")
    else:
        rail(m, -3, 3, .4, .0, "bars", r)
        for i in range(3):
            x = -2 + 2 * i
            detail.bevel_box(m, x - .85, x + .85, .7, 1.4, 0, .4, "WOOD", .02)
            m.box(x - .8, x + .8, .75, 1.35, .3, .37, "SOIL", skip="-z")
            for q in (-.7, 0, .7):
                m.bar((x + q, 1.05, .35), (x + q, 1.05, 2.1), .015, "WOOD")
            m.bar((x - .7, 1.05, 2.05), (x + .7, 1.05, 2.05), .012, "WOOD")
            bush(m, r, x, 1.05, .35, .8, .3, r.uniform(1.0, 1.8), 260, .15)
        for _ in range(8):
            trail(m, r, r.uniform(-3, 3), -.24, .8, r.uniform(.6, 2.4))
    return m


def roof_tank():
    """Water for the block: a staved tank with hoops and a cone roof, on a braced steel frame, its pipes and ladder."""
    m = Mesh()
    H = 3.4
    pts = [(1.25, 1.25), (-1.25, 1.25), (-1.25, -1.25), (1.25, -1.25)]
    for (x, y), (x2, y2) in zip(pts, pts[1:] + pts[:1]):
        detail.bevel_box(m, x - .09, x + .09, y - .09, y + .09, 0, H, "VN_DARKM", .015)
        m.bar((x, y, .3), (x2, y2, H - .3), .03, "VN_STEEL")
        m.bar((x2, y2, .3), (x, y, H - .3), .03, "VN_STEEL")
        m.bar((x, y, H - .1), (x2, y2, H - .1), .07, "VN_DARKM")
    m.box(-1.7, 1.7, -1.7, 1.7, H, H + .12, "WOOD")
    n = (40, 20, 10, 8)[detail.LOD]
    m.grid(lambda u, v: ((1.6 + (.02 if round(u * n) % 2 else 0)) * math.cos(TAU * u), (1.6 + (.02 if round(u * n) % 2 else 0)) * math.sin(TAU * u), H + .12 + 3.0 * v), n, 1, "WOOD", smooth=False)
    for z in (.4, 1.0, 1.7, 2.5):
        detail.ring(m, 0, 0, H + z, 1.63, .022, "RUST", 36, 5)
    detail.turned(m, 0, 0, H + 3.1, [(1.8, 0), (1.78, .05), (.2, .95), (.14, 1.1), (0, 1.12)], "RUST", 24)
    m.tube([(.4, 0, H), (.4, 0, .5), (.4, 1.2, .3), (.4, 2.0, .3)], .08, "VN_GREY", 8)
    for s in (-.22, .22):
        m.tube([(1.74, s, 0), (1.74, s, H + 3.2)], .02, "VN_STEEL", 5)
    for k in range(int((H + 3) / .33) if detail.LOD < 2 else 0):
        m.bar((1.74, -.22, .3 + .33 * k), (1.74, .22, .3 + .33 * k), .013, "VN_STEEL")
    return m


def roof_shed():
    """The hut over the lift: patched walls, a rusty door, aerials, a dish, a heap of what may still be of use."""
    r = random.Random(870)
    m = Mesh()
    detail.bevel_box(m, -2.2, 1.2, -1.4, 1.4, 0, 2.8, "FINISH", .04)
    n = (18, 9, 4, 2)[detail.LOD]
    m.grid(lambda u, v: (-2.5 + 4.0 * u, -1.7 + 3.4 * v, 2.86 + .16 * v + (.03 if round(u * n) % 2 else 0)), n, 1, "SHEET", smooth=False)
    m.grid(lambda u, v: (1.5 - 4.0 * u, -1.7 + 3.4 * v, 2.83 + .16 * v), 1, 1, "RUST")
    m.box(-.9, .1, -1.46, -1.38, 0, 2.15, "VN_DARKM")
    detail.bevel_box(m, -.82, .02, -1.5, -1.45, .03, 2.08, "RUST", .01)
    detail.turned(m, -1.4, -1.4, 2.2, [(.1, 0), (.1, .06), (.08, .14), (0, .15)], "LAMPGLASS", 12, "y")
    panel(m, -2.0, -1.1, .5, 1.6, -1.42, "SHEET", True)
    for x, y, h in ((-1.8, 1.0, 3.4), (.7, .8, 2.4), (.2, -.9, 1.6)):
        m.tube([(x, y, 2.8), (x, y, 2.8 + h)], .022, "VN_STEEL", 6)
        for k in range(5):
            w = .5 - .07 * k
            m.bar((x - w, y, 2.8 + h - .12 * k), (x + w, y, 2.8 + h - .12 * k), .009, "VN_STEEL")
    detail.turned(m, .9, -1.35, 3.6, [(0, 0), (.3, .05), (.5, .2), (.5, .22), (.28, .07), (0, .02)], "VN_WHITE", 20, "y")
    for k in range(4):
        detail.bevel_box(m, 1.5 + .1 * k, 2.6 - .1 * k, -1.0 + .3 * k, -.2 + .3 * k, .34 * k, .34 * k + .32, r.choice(("SHUTTERWOOD", "VN_NAVY", "RUST", "VN_GREY")), .02)
    m.tube([(1.3, 1.6, .3), (2.8, 1.6, .3), (2.9, 1.6, 0)], .1, "VN_GREY", 10)
    return m


def bridge():
    """6 m of covered way between two blocks, 3.4 m wide: a steel truss, a tin roof, planks, and life on it. z = 0 is what one walks on."""
    r = random.Random(880)
    m = Mesh()
    W, H = 1.7, 2.9
    for s in (-1, 1):
        for z in (-.25, H):
            detail.bevel_box(m, -3, 3, s * W - .1, s * W + .1, z - .1, z + .1, "VN_DARKM", .015)
        for x in (-3, -1, 1, 3):
            m.box(max(x - .06, -3), min(x + .06, 3), s * W - .06, s * W + .06, -.15, H - .1, "VN_DARKM", skip="+z-z")
        for k in range(3):
            a, b = -3 + 2 * k, -1 + 2 * k
            p, q = (a, b) if (k + (s > 0)) % 2 else (b, a)
            m.bar((p, s * W, -.15), (q, s * W, H - .1), .04, "VN_STEEL")
        m.box(-3, 3, s * W - .03, s * W + .03, .12, .95, ("SHEET", "VN_GREY")[s > 0])
        m.tube([(-3, s * (W - .08), 1.1), (3, s * (W - .08), 1.1)], .025, "VN_STEEL", 6)
        if detail.LOD < 3:
            for k, mat in enumerate(("VN_GREY", "RUST", "CABLE")):
                m.tube([(-3, s * (W - .25 - .22 * k), -.42), (3, s * (W - .25 - .22 * k), -.42)], (.09, .06, .03)[k], mat, 8)
    for x in (-2.9, -1, 1):
        m.box(x, x + .12, -W, W, -.32, -.12, "VN_DARKM")
    n = (14, 14, 6, 1)[detail.LOD]
    for k in range(n):
        y = -W + .1 + (2 * W - .2) * k / n
        m.box(-3, 3, y, y + (2 * W - .2) / n * .95, -.12, -.0 - .012 * (k % 3 == 1), "WOOD")
    n = (30, 15, 6, 2)[detail.LOD]
    for flip in (0, 1):
        m.grid(lambda u, v: (-3 + 6 * u, (-1 if flip else 1) * (W + .35) * (2 * v - 1), H + .2 + .25 * (1 - (2 * v - 1) ** 2) + (.03 if round(u * n) % 2 else 0) - .02 * flip), n, 4, "SHEET" if not flip else "RUST", smooth=False)
    for x in (-1.5, 1.5):
        m.tube([(x, 0, H + .4), (x, 0, 2.5)], .008, "CABLE", 4)
        detail.shade(m, x, 0, 2.3, .2, .14, "VN_WHITE")
        detail.bulb(m, x, 0, 2.38, .045, .1, 12)
    pots(m, r, -2.6, W - .3, 0, 5)
    for _ in range(9):
        trail(m, r, r.uniform(-3, 3), -W - .1, r.choice((-.1, 1.0)), r.uniform(.6, 2.6))
    return m


def lamp():
    """A cast mast with one arm and a tin hood; wires and a box for the meter readers on it."""
    m = Mesh()
    H = 6.6
    detail.turned(m, 0, 0, 0, [(.22, 0), (.22, .05), (.16, .1), (.14, .7), (.1, .8), (.085, H)], "VN_DARKM", 14)
    m.tube([(0, 0, H - .1), (0, -.3, H + .25), (0, -1.1, H + .3), (0, -1.5, H + .1)], .035, "VN_DARKM", 8)
    detail.shade(m, 0, -1.5, H - .2, .34, .24, "VN_GREY")
    detail.bulb(m, 0, -1.5, H - .12, .08, .16, 14)
    detail.bevel_box(m, -.14, .14, .08, .26, 1.3, 1.9, "VN_GREY", .015)
    m.tube([(.05, .17, 1.9), (.05, .12, 3.0), (.03, .09, H - .4)], .014, "CABLE", 5)
    for z in (2.6, 4.2):
        detail.ring(m, 0, 0, z, .125, .014, "VN_STEEL", 14, 5)
    return m


def stall(kind):
    """A barrow with a roof of cloth, set up every morning: fruit, a cook's steamers, tools and wire."""
    r = random.Random(900 + kind)
    m = Mesh()
    for x in (-1.1, 1.1):
        for y in (-.55, .55):
            m.box(x - .035, x + .035, y - .035, y + .035, .25 if y > 0 else 0, 2.35 if y > 0 else 2.15, "WOOD")
        hoop(m, x * 1.06, .45, .32, .3, .025, "AV_TYRE", 24, 6, "x")
        for k in range(8):
            a = TAU * k / 8
            m.bar((x * 1.06, .45, .32), (x * 1.06, .45 + .29 * math.cos(a), .32 + .29 * math.sin(a)), .01, "VN_STEEL")
    detail.bevel_box(m, -1.2, 1.2, -.65, .65, .74, .82, "WOOD", .012)
    m.box(-1.15, 1.15, -.62, -.58, .4, .74, "SHEET")
    for flip in (0, 1):
        m.grid(lambda u, v: (-1.45 + 2.9 * (u if flip else 1 - u), 1.0 - 2.1 * v, 2.42 - .012 * flip - .28 * v - .06 * math.sin(math.pi * u) - .02 * math.sin(9 * u) * v), 10 if detail.LOD < 2 else 2, 5 if detail.LOD < 2 else 1, "TARP" if kind != 1 else "AWNING")
    if kind == 0:
        for i in range(4):
            for j in range(2):
                x, y = -.86 + .57 * i, -.32 + .6 * j
                m.box(x - .26, x + .26, y - .26, y + .26, .82 + .1 * j, .96 + .1 * j, "SHUTTERWOOD")
                for _ in range((20, 9, 4, 0)[detail.LOD]):
                    m.ball(x + r.uniform(-.2, .2), y + r.uniform(-.2, .2), .98 + .1 * j + r.uniform(0, .07), .06, .06, .055, "GOODS", 9, 6, FRUIT[(i * 2 + j) % 6])
    elif kind == 1:
        for x in (-.7, .1):
            for k in range(3):
                detail.turned(m, x, 0, .84 + .16 * k, [(.27, 0), (.28, .02), (.28, .14), (.25, .15), (.25, .03), (0, .03)], "WOOD", 22)
            detail.turned(m, x, 0, 1.32, [(.29, 0), (.2, .07), (.03, .1), (.03, .14), (0, .15)], "WOOD", 20)
        for k in range(5):
            detail.turned(m, .6 + .12 * (k % 3), -.3 + .2 * (k // 3), .82, [(.05, 0), (.11, .07), (.11, .075), (0, .02)], "VN_WHITE", 12)
        detail.bevel_box(m, .5, 1.05, .0, .5, .82, 1.2, "VN_STEEL", .02)
    else:
        for k in range((40, 20, 8, 0)[detail.LOD]):
            x, y = r.uniform(-1.05, 1.05), r.uniform(-.55, .55)
            if k % 3:
                m.box(x - .07, x + .07, y - .05, y + .05, .82, .82 + r.uniform(.03, .14), "GOODS", r.choice(WASH))
            else:
                detail.ring(m, x, y, .85, r.uniform(.07, .13), .02, "CABLE", 14, 5)
        for k in range(8):
            m.tube([(-1.0 + .28 * k, .5, 2.2), (-1.0 + .28 * k, .5, 1.75)], .015, "VN_STEEL", 5)
    m.tube([(.6, -.2, 2.25), (.6, -.2, 1.95)], .006, "CABLE", 4)
    detail.bulb(m, .6, -.2, 1.85, .045, .1, 12)
    return m


def seats():
    """Low tables, stools and a parasol where the block eats out of doors."""
    r = random.Random(930)
    m = Mesh()
    for cx, cy in ((-1.1, 0), (1.1, .2)):
        detail.bevel_box(m, cx - .4, cx + .4, cy - .4, cy + .4, .56, .6, "VN_STEEL", .01)
        for x in (-.33, .33):
            m.tube([(cx + x, cy - .33, 0), (cx - x, cy + .33, .56)], .015, "VN_STEEL", 6)
        for k in range(4):
            a = TAU * k / 4 + r.uniform(-.3, .3)
            x, y = cx + .72 * math.cos(a), cy + .72 * math.sin(a)
            detail.turned(m, x, y, 0, [(.15, 0), (.13, .02), (.115, .38), (.15, .4), (.15, .43), (0, .435)], ("VN_CRIMSON", "VN_NAVY", "VN_WHITE")[k % 3], 14)
        for k in range(3):
            detail.turned(m, cx + r.uniform(-.25, .25), cy + r.uniform(-.25, .25), .6, [(.04, 0), (.09, .06), (.09, .065), (0, .02)], "VN_WHITE", 12)
    return m


def planter():
    """An old lift counterweight, a bath and tyres, planted: what the block has instead of a park."""
    r = random.Random(940)
    m = Mesh()
    detail.bevel_box(m, -1.5, .2, -.45, .45, 0, .62, "FINISH", .04)
    m.box(-1.42, .12, -.37, .37, .5, .58, "SOIL", skip="-z")
    for x in (-1.1, -.6, -.15):
        bush(m, r, x, 0, .55, .4, .36, r.uniform(.6, 1.5), 200, .16)
    detail.turned(m, 1.0, .05, 0, [(.42, 0), (.5, .05), (.5, .17), (.42, .22), (.5, .27), (.5, .39), (.42, .44), (.3, .4)], "AV_TYRE", 26)
    bush(m, r, 1.0, .05, .4, .45, .45, 1.0, 240, .15)
    for _ in range(7):
        trail(m, r, r.uniform(-1.4, .1), -.45, .62, r.uniform(.2, .5), .1)
    return m


def cabinets():
    """Power and water for the street: three steel cabinets on a plinth, cables up a post, notices pasted over notices."""
    r = random.Random(950)
    m = Mesh()
    detail.bevel_box(m, -1.3, 1.3, -.35, .35, 0, .14, "FINISH", .02)
    for i, (x, w, h) in enumerate(((-.85, .8, 1.5), (.0, .8, 1.25), (.85, .7, 1.7))):
        detail.bevel_box(m, x - w / 2, x + w / 2, -.28, .28, .14, h, ("VN_GREY", "VN_COPPER", "VN_GREY")[i], .02)
        if detail.LOD < 2:
            m.box(x - .006, x + .006, -.286, -.27, .2, h - .06, "VN_DARKM")
            for k in range(6):
                m.box(x - w / 2 + .08, x - .06, -.29, -.27, h - .4 + .05 * k, h - .38 + .05 * k, "VN_DARKM")
            m.tube([(x + .06, -.29, h * .6), (x + .06, -.33, h * .6), (x + .06, -.33, h * .6 - .14)], .012, "VN_STEEL", 5)
            for k in range(3):
                a, z = x + r.uniform(-.25, .15), r.uniform(.4, h - .5)
                m.box(a, a + .16, -.283 - .002 * k, -.279, z, z + .22, "VN_PAPER")
    for k in range(3):
        m.tube([(1.1 + .05 * k, .2, 1.6), (1.1 + .05 * k, .25, 2.4), (1.1 + .05 * k, .3, 3.2)], .02, "CABLE", 5)
    m.box(1.02, 1.3, .26, .36, 0, 3.4, "WOOD")
    return m


PIECES = {
    "ST_FaceHome0": lambda: face_home(0), "ST_FaceHome1": lambda: face_home(1), "ST_FaceHome2": lambda: face_home(2), "ST_FaceHome3": lambda: face_home(3),
    "ST_FaceDeck0": lambda: face_deck(0), "ST_FaceDeck1": lambda: face_deck(1), "ST_FaceFarm0": lambda: face_farm(0), "ST_FaceFarm1": lambda: face_farm(1),
    "ST_FaceCore0": lambda: face_core(0), "ST_FaceCore1": lambda: face_core(1),
    "ST_UnderShop": lambda: under(0), "ST_UnderCook": lambda: under(1), "ST_UnderMend": lambda: under(2), "ST_UnderDoor": lambda: under(3), "ST_UnderFruit": lambda: under(4),
    "ST_UnderEnd0": lambda: under(5), "ST_UnderEnd1": lambda: under(6),
    "ST_Edge0": lambda: edge(0), "ST_Edge1": lambda: edge(1), "ST_RoofTank": roof_tank, "ST_RoofShed": roof_shed, "ST_Bridge": bridge,
    "ST_Lamp": lamp, "ST_Stall0": lambda: stall(0), "ST_Stall1": lambda: stall(1), "ST_Stall2": lambda: stall(2), "ST_Seats": seats, "ST_Planter": planter, "ST_Cabinets": cabinets,
}
