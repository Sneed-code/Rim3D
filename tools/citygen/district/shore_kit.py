"""The Drowned Coast (DC_*): towers the sea came into and the houses on legs between them; and the Greenbelt (GB_*): terraces, barns
and the camps of people the city has no papers for. HG_Lawn, a mown lawn, serves the gardens and the state's courts.

Tower bays are 6 m wide, wall plane at y = 0, street towards -Y; what stands free has its middle at the origin.
"""
import math
import random

import detail
from core_kit import STOREY, TAU, bush, grown, leaf_quad, rail, share, tint, trail
from kit import Mesh
from palace_kit import box_hull
from stacks_kit import hoop, lines, pots
from works_kit import PAINT, bolts, ladder, ribbed


def blade(m, r, x, y, z, h, w, lean, col, mat="LEAF"):
    a = r.uniform(0, TAU)
    c, s = math.cos(a), math.sin(a)
    m.face([(x - s * w, y + c * w, z), (x + s * w, y - c * w, z), (x + c * lean + s * w * .3, y + s * lean - c * w * .3, z + h)], mat, col, smooth=True)


def tufts(m, r, spots, h, n=9, green=(.62, 1.0, .42)):
    for x, y in spots:
        k = r.uniform(.6, 1.25)
        for _ in range(max(2, int(n / (1, 2, 4, 6)[detail.LOD]))):
            blade(m, r, x + r.uniform(-.06, .06), y + r.uniform(-.06, .06), 0, h * r.uniform(.6, 1.3), .006 * (1, 2, 4, 7)[detail.LOD], h * r.uniform(.1, .8), tuple(k * q * r.uniform(.8, 1.2) for q in green))


def lawn():
    """Four metres square of mown grass: blades, clover, a few fallen petals."""
    r = random.Random(1200)
    m = Mesh()
    n = (1500, 520, 170, 40)[detail.LOD]
    tufts(m, r, [(r.uniform(-2, 2), r.uniform(-2, 2)) for _ in range(n)], .055, 8)
    if detail.LOD < 1:
        for _ in range(60):
            x, y, a = r.uniform(-1.9, 1.9), r.uniform(-1.9, 1.9), r.uniform(0, TAU)
            c, s = .02 * math.cos(a), .02 * math.sin(a)
            m.face([(x + c, y + s, .04), (x - s, y + c, .045), (x - c, y - s, .04), (x + s, y - c, .05)], "LEAF", (2.4, .5, .3) if r.random() < .5 else (2.0, 1.9, 1.5))
    return m


# ---- drowned towers -----------------------------------------------------------------------------------------------------

def rebar(m, r, x, y, z, n, up=1):
    if detail.LOD < 2:
        for _ in range(n):
            a, b = r.uniform(-.5, .5), r.uniform(-.5, .1)
            q = x + r.uniform(-.25, .25)
            m.tube([(q, y, z), (q + a * .3, y + b * .5, z + up * r.uniform(.2, .4)), (q + a, y + b, z + up * r.uniform(.3, .8))], .012, "RUST", 5)


def ragged(m, r, x0, x1, y0, y1, z, thick, mat="FINISH", bite=.7):
    """A floor slab whose front edge broke off."""
    n = (10, 7, 4, 2)[detail.LOD]
    e = [y0 + r.uniform(0, bite) * (1 if 0 < k < n else .2) for k in range(n + 1)]
    for k in range(n):
        a, b = x0 + (x1 - x0) * k / n, x0 + (x1 - x0) * (k + 1) / n
        m.face([(a, e[k], z), (b, e[k + 1], z), (b, y1, z), (a, y1, z)], mat)
        m.face([(a, y1, z - thick), (b, y1, z - thick), (b, e[k + 1] + .06, z - thick), (a, e[k] + .06, z - thick)], mat)
        m.face([(a, e[k] + .06, z - thick), (b, e[k + 1] + .06, z - thick), (b, e[k + 1], z), (a, e[k], z)], "CONCDARK")
        if r.random() < .5:
            rebar(m, r, (a + b) / 2, e[k] + .05, z - thick / 2, 2, r.choice((-1, 1)))


def ruin(kind):
    """Three storeys of a dead hotel: frames that stand, walls that fell, and in some rooms somebody who moved in again."""
    r = random.Random(1210 + kind)
    m = Mesh()
    m.box(-3, 3, 3.4, 3.5, 0, 12, "CONCDARK", skip="-z+z")
    for s in range(3):
        z = s * STOREY
        ragged(m, r, -3, 3, -.1, 3.4, z + .06, .24, bite=.5 + .5 * (kind % 3))
        for i, x in enumerate((-1.5, 1.5)):
            what = r.choice((0, 0, 0, 1, 1, 2, 2, 3, 4))
            a, b, lo, hi = x - 1.32, x + 1.32, z + .06, z + STOREY - .18
            if what == 0:  # a wall that still stands, its window gone
                m.box(a, a + .5, .05, .25, lo, hi, "PODIUM")
                m.box(b - .6, b, .05, .25, lo, hi, "PODIUM")
                m.box(a + .5, b - .6, .05, .25, lo, lo + .9, "PODIUM")
                m.box(a + .5, b - .6, .05, .25, hi - .5, hi, "PODIUM")
                for q in (a + .5, (a + b) / 2 - .05):
                    m.box(q, q + .05, .12, .18, lo + .9, hi - .5, "RUST")
                m.face([(a + .55, .15, lo + .92), (a + 1.1, .15, lo + .92), (a + .8, .15, lo + 1.7), (a + .55, .15, lo + 1.5)], "PANE")
            elif what == 1:  # lived in: sheet, boards, a cloth for a door, a lamp
                ribbed(m, a, x - .1, lo, lo + 2.3, .1, "SHEET", col=PAINT[r.randrange(8)])
                m.box(a, x - .1, .13, .16, lo, lo + 2.3, "SHEET")
                for k in range(7):
                    q = x + .02 + .19 * k
                    t = r.uniform(.6, 1.1)
                    m.box(q, q + .17, .08, .11, lo + r.uniform(0, .1), lo + r.uniform(1.9, 2.4), "PLANKS", (t, t, t))
                g = r.choice(((.45, .12, .1), (.16, .3, .34), (.55, .4, .2)))
                m.grid(lambda u, v: (a + (b - a) * u, .0 + .05 * math.sin(9 * u) * v, hi - .1 - 1.1 * v), (14, 8, 4, 2)[detail.LOD], 4, "GOODS", g)
                m.grid(lambda u, v: (b - (b - a) * u, .012 + .05 * math.sin(9 * (1 - u)) * v, hi - .1 - 1.1 * v), (14, 8, 4, 2)[detail.LOD], 4, "GOODS", g)
                lines(m, r, a + .1, b - .1, -.35, lo + 1.9, 5)
                pots(m, r, a + .3, -.02, lo, 4)
                if detail.LOD < 2:
                    detail.bulb(m, x + .6, -.12, hi - .6, .06, .16)
            elif what == 2:  # open to the sea, a hanging garden
                for k in range(5):
                    trail(m, r, r.uniform(a, b), .1, hi, r.uniform(1.0, 3.2), .17)
                bush(m, r, x, 1.0, lo, 1.1, .6, 1.0, 130, .22)
            elif what == 3:  # the curtain wall hangs by one bolt
                for k in range(4):
                    q = a + .66 * k
                    m.box(q - .03, q + .03, -.06, .02, lo, hi, "VN_DARKM")
                    if r.random() < .6 and k < 3:
                        m.face([(q + .05, -.02, lo + r.uniform(.1, 1.2)), (q + .62, -.02, lo + r.uniform(.1, .8)), (q + .62, -.02, hi - .1), (q + .05, -.02, hi - .1)], "PANE")
                m.box(a, b, -.06, .02, lo + 1.0, lo + 1.06, "VN_DARKM")
            else:  # rubble and a fallen beam
                m.bar((a + .1, .3, lo), (b - .3, .7, hi - .4), .11, "CONC")
                for _ in range(12):
                    q, y, h = r.uniform(a, b), r.uniform(.1, 1.6), r.uniform(.08, .32)
                    detail.bevel_box(m, q - h, q + h, y - h * .8, y + h * .8, lo, lo + h, "CONC", .03)
                rebar(m, r, x, .2, lo + .2, 5)
        for x, w in ((-3, .24), (0, .2), (3, .24)):
            detail.bevel_box(m, max(-3, x - w), min(3, x + w), -.12, .5, z + .06, z + STOREY - .18, "FINISH", .04)
    if detail.LOD < 3:
        for _ in range(4):
            trail(m, r, r.uniform(-2.9, 2.9), -.14, r.uniform(6, 12), r.uniform(1.5, 4.5), .18)
        m.tube([(-2.7, -.2, 12), (-2.72, -.24, 7), (-2.6, -.2, 3), (-2.7, -.22, 0)], .06, "RUST", 8)
    return m


def ruin_foot(kind):
    """The ground floor the tide goes in and out of: piers with weed and barnacles up to the tide line, a raft, a plank way."""
    r = random.Random(1230 + kind)
    m = Mesh()
    m.box(-3, 3, 3.4, 3.5, 0, 6, "CONCDARK", skip="-z+z")
    m.face([(-3, -.4, .03), (3, -.4, .03), (3, 3.4, .03), (-3, 3.4, .03)], "WATER")
    for x in (-3, 0, 3):
        w = .38
        detail.bevel_box(m, max(-3, x - w), min(3, x + w), -.3, .5, 0, 5.8, "FINISH", .06)
        x0, x1 = max(-3, x - w - .02), min(3, x + w + .02)  # weed, to a ragged tide line
        for (ax, ay), (bx, by) in (((x0, -.33), (x1, -.33)), ((x1, -.33), (x1, .53)), ((x0, .53), (x0, -.33))):
            k = (9, 5, 2, 1)[detail.LOD]
            top = [r.uniform(.7, 1.5) for _ in range(k + 1)]
            for i in range(k):
                p, q = [(ax + (bx - ax) * t, ay + (by - ay) * t) for t in (i / k, (i + 1) / k)]
                m.face([(*p, 0), (*q, 0), (*q, top[i + 1]), (*p, top[i])], "MOSS", (.4, .34, .2))
        if detail.LOD < 1:
            for _ in range(70):
                q, z = r.uniform(max(-3, x - w), min(3, x + w)), r.uniform(.1, 1.45) ** 1.1
                detail.turned(m, q, -.33, z, [(.03, 0), (.025, .025), (.012, .035), (.008, .02)], "VN_BONE", 6, "y")
    ragged(m, r, -3, 3, -.5, 3.4, 6.0, .32, bite=.4)
    m.box(-3, 3, -.02, .2, 4.6, 5.7, "PODIUM")
    if kind == 0:
        for k in range(14):
            q = -2.9 + .42 * k
            t = r.uniform(.6, 1.1)
            m.box(q, q + .38, -1.5 + r.uniform(-.05, .05), -.42, .62, .67, "PLANKS", (t, t, t))
        for q in (-2.8, 0, 2.8):
            m.tube([(q, -1.35, -.4), (q + .03, -1.36, 1.5)], .07, "WOODPOLE", 8)
        m.tube([(-2.8, -1.36, 1.3), (-1.4, -1.36, 1.14), (0, -1.36, 1.3), (1.4, -1.36, 1.12), (2.8, -1.36, 1.3)], .015, "ROPE", 5)
        for x in (-1.5, 1.5):
            m.box(x - .9, x + .9, .6, .7, .05, 2.6, "SHUTTERWOOD" if x < 0 else "SHEETBOX", (.6, .45, .3))
    else:
        for k in range(4):
            detail.turned(m, -1.9 + .75 * k, .5, .02, [(.28, 0), (.29, .3), (.28, .5), (0, .5)], ("RUST", "VN_NAVY", "RUST", "VN_GREY")[k], 14)
        for k in range(9):
            m.box(-2.4 + .32 * k, -2.12 + .32 * k, .1, 1.1, .5, .55, "PLANKS")
        for k in range(5):
            trail(m, r, r.uniform(-2.8, 2.8), -.4, 5.7, r.uniform(1, 3.4), .18)
    return m


def ruin_edge(kind):
    """The top: a storey half gone, columns that end in wire, a tree that found soil."""
    r = random.Random(1240 + kind)
    m = Mesh()
    ragged(m, r, -3, 3, -.1, 3.2, .1, .3, bite=1.1)
    for x, h in ((-2.7, r.uniform(1, 3.4)), (0, r.uniform(.4, 2.2)), (2.7, r.uniform(1.2, 3.8))):
        detail.bevel_box(m, x - .28, x + .28, .3, .85, .1, h, "FINISH", .06)
        rebar(m, r, x, .55, h, 6)
    m.box(-2.4, -1.0 if kind else .2, .4, .6, .1, r.uniform(.8, 2.0), "PODIUM")
    for _ in range(3):
        bush(m, r, r.uniform(-2.5, 2.5), r.uniform(.6, 2.2), .1, .8, .7, r.uniform(.6, 1.3), 110, .22)
    for _ in range(5):
        trail(m, r, r.uniform(-2.9, 2.9), -.05, .1, r.uniform(1, 4), .18)
    return m


# ---- on legs ------------------------------------------------------------------------------------------------------------

def pitched(m, r, X, Y, z, h, mat, col=(1, 1, 1)):
    """A roof of two slopes along x with thickness; sheet is ribbed, thatch hangs in a fringe."""
    n = (32, 16, 6, 2)[detail.LOD]
    wave = 0 if mat == "GB_THATCH" else .025
    for s in (-1, 1):
        f = lambda u, v, s=s: (s * (-X + 2 * X * u), -s * Y * (1 - v), z + h * v + wave * math.sin(u * TAU * 18))
        m.grid(f, n * (4 if wave and detail.LOD < 2 else 1), 2, mat, col, smooth=False)
        g = lambda u, v, s=s: (s * (X - 2 * X * u), -s * Y * (1 - v), z + h * v - (.2 if not wave else .03))
        m.grid(g, 4, 1, "PLANKS", smooth=False)
        if not wave and detail.LOD < 3:
            for k in range(share(260)):
                x = r.uniform(-X, X)
                m.face([(x - .03, -s * (Y - .02), z + .0), (x + .03, -s * (Y - .02), z + .0), (x + r.uniform(-.05, .05), -s * (Y + .08), z - r.uniform(.15, .4))], mat, col)
    if not wave:
        m.tube([(-X - .1, 0, z + h), (0, 0, z + h + .06), (X + .1, 0, z + h)], .17, mat, 8)
        for k in range(7):
            x = -X + 2 * X * (k + .5) / 7
            m.tube([(x, -.5, z + h - .42 * h / Y - .02), (x, 0, z + h + .22), (x, .5, z + h - .42 * h / Y - .02)], .03, "WOODPOLE", 5)
    else:
        m.tube([(-X, 0, z + h + .02), (X, 0, z + h + .02)], .07, "VN_STEEL", 6)
        for _ in range(4):  # stones and a tyre keep it down
            x, v = r.uniform(-X + .4, X - .4), r.uniform(.2, .8)
            detail.bevel_box(m, x - .16, x + .16, -Y * (1 - v) - .12, -Y * (1 - v) + .12, z + h * v, z + h * v + .22, "CONC", .05)


def boards(m, r, a, b, z0, z1, mat, w=.2, holes=()):
    """A wall of upright boards from a to b; holes are (from, to, bottom, top) in metres along it."""
    L = math.dist(a, b)
    c, s = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    n = max(1, int(L / w / (1, 1, 4, 10)[detail.LOD]))
    for k in range(n):
        p, q = L * k / n, L * (k + 1) / n
        spans = [(z0, z1)]
        for h0, h1, lo, hi in holes:
            if h0 < (p + q) / 2 < h1:
                spans = [(z0, lo), (hi, z1)]
        t, o = r.uniform(.6, 1.15), r.uniform(-.012, .012)
        for lo, hi in spans:
            if hi - lo > .05:
                part = Mesh()
                part.box(p + .006, q - .006, -.02 + o, .02 + o, lo, hi, mat, (t, t, t))
                m.add(part, lambda x, y, zz: (a[0] + c * x - s * y, a[1] + s * x + c * y, zz))


def stilt_house(kind):
    """A home on legs: a porch with nets and pots, shutters, a ladder down to the boat, a tank for rain, a lamp at the door."""
    way = kind > 3  # 4: a cottage on the ground, 5: a hut just over the water; both stand open (docs/design/city-rooms.md)
    r = random.Random(1250 + kind)
    m = Mesh()
    X, Y, F = ((3.0, 2.4), (3.6, 2.2), (2.5, 2.6), (3.2, 2.5), (3.4, 2.7), (3.3, 2.6))[kind] + (.06 if way else 2.1 if kind < 3 else .7,)
    look = {4: 3, 5: 1}.get(kind, kind)
    P = 1.5  # the porch
    for x in (-X + .15, -X / 3, X / 3, X - .15):
        for y in (-Y - P + .1, -Y + .1, 0, Y - .1):
            lean = r.uniform(-.12, .12)
            m.tube([(x + lean, y + lean * .6, -.9), (x, y, F - .1)], r.uniform(.07, .1), "WOODPOLE", 8)
    if kind < 3 and detail.LOD < 2:
        for y in (-Y - P + .1, Y - .1):
            m.bar((-X + .2, y, .4), (-X / 3, y, F - .3), .035, "WOODPOLE")
            m.bar((X - .2, y, .4), (X / 3, y, F - .3), .035, "WOODPOLE")
    for y in (-Y - P + .1, -Y, 0, Y - .1):
        m.box(-X - .1, X + .1, y - .06, y + .06, F - .18, F - .02, "PLANKS")
    n = (int(2 * X / .17), int(2 * X / .17), 8, 3)[detail.LOD]
    for k in range(n):
        a, b = -X + 2 * X * k / n, -X + 2 * X * (k + 1) / n
        t = r.uniform(.6, 1.1)
        m.box(a + .008, b - .008, -Y - P - r.uniform(0, .1), Y, F - .02, F + .03, "PLANKS", (t, t, t))
    wall = ("PAINTWOOD", "SHUTTERWOOD", "PLANKS", "PAINTWOOD")[look]
    top = F + 2.5
    d0, w0 = X * .5, 2 * X - 1.7
    boards(m, r, (-X + .1, -Y), (X - .1, -Y), F + .03, top, wall, holes=((d0 - .45, d0 + .45, F + .03, F + 2.05), (w0, w0 + 1.1, F + .95, F + 1.95)))
    boards(m, r, (X - .1, Y - .1), (-X + .1, Y - .1), F + .03, top, wall, holes=() if way else ((1.2, 2.3, F + .95, F + 1.95),))
    boards(m, r, (-X + .1, Y - .1), (-X + .1, -Y), F + .03, top, wall, holes=() if way else ((Y - .5, Y + .5, F + .95, F + 1.95),))
    boards(m, r, (X - .1, -Y), (X - .1, Y - .1), F + .03, top, wall)
    if way:  # lined with boards inside, rafters and a ceiling of matting
        t0, t1, u0, u1 = -X + .12, X - .12, -Y + .02, Y - .12
        for a, b, holes in (((t0, u0), (t1, u0), ((d0 - .47, d0 + .43, 0, 2.05), (w0 - .02, w0 + 1.08, .95, 1.95))), ((t1, u1), (t0, u1), ()),
                            ((t0, u1), (t0, u0), ()), ((t1, u0), (t1, u1), ())):
            boards(m, r, a, b, F + .03, F + 2.44, "RM_WOOD", .24, tuple((q0, q1, F + lo if lo else F + .03, F + hi) for q0, q1, lo, hi in holes))
        m.box(t0, t1, u0, u1, F + 2.42, F + 2.45, "WICKER")
        for k in range(5):
            x = t0 + (t1 - t0) * (k + .5) / 5
            m.box(x - .05, x + .05, u0, u1, F + 2.3, F + 2.42, "RM_WOOD", (.7, .6, .5))
        m.tube([(0, .2, F + 2.3), (0, .2, F + 1.98)], .006, "CABLE", 4)
        detail.shade(m, 0, .2, F + 1.78, .2, .2, "WICKER")
        detail.bulb(m, 0, .2, F + 1.86, .045, .1, 12)
    else:
        m.box(-X + .2, X - .2, -Y + .1, Y - .2, F + .03, F + 2.4, "INTERIOR", skip="-z+z")
    wx = -X + .1 + w0
    m.face([(wx, -Y + .0, F + .95), (wx + 1.1, -Y + .0, F + .95), (wx + 1.1, -Y + .0, F + 1.95), (wx, -Y + .0, F + 1.95)], "VN_ROOFGLASS") if way else m.face([(wx, -Y + .03, F + .95), (wx + 1.1, -Y + .03, F + .95), (wx + 1.1, -Y + .03, F + 1.95), (wx, -Y + .03, F + 1.95)], "LITWIN", uv=[(kind * 8 + 2, 0), (kind * 8 + 6, 0), (kind * 8 + 6, 1), (kind * 8 + 2, 1)])
    for q in (wx, wx + .55, wx + 1.1):
        m.box(q - .025, q + .025, -Y - .04, -Y + .04, F + .93, F + 1.97, "WOODPOLE")
    for q, s in ((wx - .3, 1), (wx + 1.4, 1)):  # shutters folded back
        boards(m, r, (q - .27, -Y - .05), (q + .27, -Y - .05), F + .95, F + 1.95, "SHUTTERWOOD", .13)
    dx = -X + .1 + d0
    if way:  # the door hooked back on the wall
        boards(m, r, (dx + .5, -Y - .06), (dx + 1.35, -Y - .06), F + .05, F + 2.0, "DARKWOOD", .15)
    else:
        boards(m, r, (dx - .45, -Y + .04), (dx + .1, -Y - .4), F + .05, F + 2.0, "DARKWOOD", .15)
    for s in (-1, 1):  # gables
        g = [(s * (X - .1), -Y, top), (s * (X - .1), Y - .1, top), (s * (X - .1), 0, top + 1.25)]
        m.face(g if s > 0 else g[::-1], wall)
        m.face(g[::-1] if s > 0 else g, "INTERIOR")
    pitched(m, r, X + .35, Y + .75, top - .32, 1.75, ("GB_THATCH", "SHEET", "SHEET", "GB_THATCH")[look], ((1, 1, 1), (.75, .85, .85), (1.0, .6, .45), (1, 1, 1))[look])
    ph = top - .55
    m.grid(lambda u, v: (-X - .2 + (2 * X + .4) * u, -Y - P - .35 + (P + .3) * v, ph - .4 + .5 * v + (.02 * math.sin(u * TAU * 22) if detail.LOD < 2 else 0)), (88, 88, 6, 2)[detail.LOD], 1, "SHEET", smooth=False)
    m.grid(lambda u, v: (X + .2 - (2 * X + .4) * u, -Y - P - .35 + (P + .3) * v, ph - .43 + .5 * v), 4, 1, "SHEET", smooth=False)
    for x in (-X + .1, 0, X - .1):
        m.tube([(x, -Y - P + .06, F), (x, -Y - P + .06, ph - .3)], .05, "WOODPOLE", 7)
    for h in () if way else (.5, .95):
        m.tube([(-X + .1, -Y - P + .06, F + h), (.0, -Y - P + .06, F + h + .02), (X * .45, -Y - P + .06, F + h)], .03, "WOODPOLE", 6)
    # On the porch.
    pots(m, r, -X + .4, -Y - P + .35, F + .03, 5)
    lines(m, r, .2, X - .2, -Y - P + .3, ph - .5, 5)
    if not way:
        detail.bevel_box(m, X - 1.6, X - .5, -Y - .55, -Y - .15, F + .4, F + .46, "WOOD", .01)
    for q in () if way else (X - 1.5, X - .6):
        m.box(q - .04, q + .04, -Y - .5, -Y - .2, F + .03, F + .4, "WOOD")
    for k in range(3):
        detail.turned(m, -.1 - .32 * k, -Y - .3, F + .03, [(.16, 0), (.2, .12), (.19, .3), (.13, .36), (.13, .4), (.1, .36)], "WICKER" if k % 2 else "BRICK", 14)
    if detail.LOD < 2:
        detail.bulb(m, dx + .7, -Y - .3, F + 1.95, .06, .16)
        m.tube([(dx + .7, -Y - .02, F + 2.25), (dx + .7, -Y - .3, F + 2.22), (dx + .7, -Y - .3, F + 2.1)], .008, "CABLE", 4)
    if way:
        c = lambda *b: box_hull(*b)
        m.hulls = [c(-X, dx - .47, -Y - .1, -Y + .1, F + 2.5), c(dx + .47, X, -Y - .1, -Y + .1, F + 2.5), c(-X, X, Y - .2, Y, F + 2.5), c(-X, -X + .2, -Y, Y, F + 2.5), c(X - .2, X, -Y, Y, F + 2.5),
                   c(X + .05, X + 1.05, .1, 1.1, 1.4), c(-X + .15, -X + 1.15, -Y - P + .1, -Y - P + .6, .5)]
    if kind < 3:
        for s in (-.28, .28):
            m.bar((X * .72 + s, -Y - P - .75, -.5), (X * .72 + s, -Y - P - .02, F + .5), .035, "WOODPOLE")
        for k in range(8):
            t = k / 8
            m.bar((X * .72 - .3, -Y - P - .75 + .73 * t, -.5 + (F + .9) * t), (X * .72 + .3, -Y - P - .75 + .73 * t, -.5 + (F + .9) * t), .022, "WOODPOLE")
    detail.turned(m, X + .55, .6, .0 if kind > 2 else F - .5, [(.5, 0), (.52, .1), (.5, .5), (.52, .9), (.5, 1.35), (.2, 1.5), (0, 1.5)], "VN_NAVY" if kind % 2 else "VN_GREY", 20)
    if kind < 3:
        m.box(X - .1, X + 1.15, 0, 1.2, F - .6, F - .5, "PLANKS")
        for y in (.05, 1.1):
            m.bar((X, y, .6), (X + 1.0, y, F - .55), .04, "WOODPOLE")
    m.tube([(X + .1, -Y - .6, top - .3), (X + .55, .6, F + 1.25)], .04, "VN_GREY", 6)
    m.box(-X + .5, -X + 1.7, .5, 1.3, top + .85, top + .89, "VN_SOLAR")
    return m


def walkway(kind):
    """Six metres of plank way on posts, no two boards alike, a rail that gives out, a rope, a missing board."""
    r = random.Random(1270 + kind)
    m = Mesh()
    n = (34, 34, 12, 4)[detail.LOD]
    for k in range(n):
        if detail.LOD < 2 and r.random() < .04:
            continue
        a, b, t = -3 + 6 * k / n, -3 + 6 * (k + 1) / n, r.uniform(.55, 1.1)
        m.box(a + .008, b - .008, -1.25 - r.uniform(0, .12), 1.25 + r.uniform(0, .12), .02, .07 + r.uniform(0, .012), "PLANKS", (t, t, t))
    for y in (-1.0, 1.0):
        m.box(-3, 3, y - .07, y + .07, -.16, .02, "PLANKS")
        for x in (-2.4, .6):
            h = r.choice((.9, 1.05, .2))
            m.tube([(x, y * 1.12, -1.2), (x + .02, y * 1.12, h)], .075, "WOODPOLE", 8)
    s = 1 if kind else -1
    m.tube([(-3, s * 1.12, .85), (-1, s * 1.12, .7), (.6, s * 1.12, .88), (3, s * 1.12, .8)], .016, "ROPE", 5)
    if detail.LOD < 2:
        for x in (-2.4, .6):
            detail.ring(m, x, s * 1.12, .82, .085, .014, "ROPE", 12, 5)
        if kind:
            for k in range(6):
                detail.ring(m, 2.2, -.9, .09 + .02 * k, .22 - .012 * k, .016, "ROPE", 18, 5)
    return m


def nets():
    """Nets hung to dry on poles, floats, a heap of rope, baskets of the morning's catch."""
    r = random.Random(1280)
    m = Mesh()
    for x in (-2.4, 0, 2.4):
        m.tube([(x, 0, 0), (x + r.uniform(-.1, .1), 0, 2.5)], .05, "WOODPOLE", 7)
    m.tube([(-2.6, 0, 2.4), (2.6, 0, 2.4)], .035, "WOODPOLE", 6)
    n = (30, 16, 7, 0)[detail.LOD]
    f = lambda u, v: (-2.4 + 4.8 * u, .25 * v * math.sin(u * 7) + .3 * v * v, 2.38 - (1.7 + .35 * math.sin(u * 9)) * v)
    for k in range(n):
        for s in (0, 1):
            pts = [f((k / n + (j / 9 if s else 1 - j / 9) * .3) % 1.0, j / 9) for j in range(10)]
            for a, b in zip(pts, pts[1:]):
                if abs(a[0] - b[0]) < 1:
                    m.bar(a, b, .004, "ROPE")
    for k in range(13):
        x, y, z = f(k / 12, 1)
        m.ball(x, y, z, .055, .055, .055, "BANNER" if k % 3 else "VN_BONE", 8, 6)
    for x, y, q in ((-1.6, -.7, .3), (-.9, -.8, .26), (1.5, -.6, .32)):
        detail.turned(m, x, y, 0, [(q * .8, 0), (q, .3), (q, .34), (q * .9, .32), (q * .8, .2)], "WICKER", 16)
        if detail.LOD < 2:
            for _ in range(14):
                a, d = r.uniform(0, TAU), r.uniform(0, q * .7)
                m.ball(x + d * math.cos(a), y + d * math.sin(a), .27 + r.uniform(0, .06), .12, .03, .03, "FISH", 8, 5)
    return m


def shore_lamp():
    """A crooked pole with a caged lantern and somebody's wire."""
    m = Mesh()
    m.tube([(0, 0, -.8), (.04, 0, 1.6), (.0, .03, 3.5)], .07, "WOODPOLE", 9)
    m.tube([(0, 0, 3.2), (.1, -.35, 3.42), (.1, -.62, 3.3)], .022, "IRON", 6)
    detail.turned(m, .1, -.62, 2.78, [(.05, 0), (.11, .03), (.12, .3), (.05, .36), (.16, .37), (.05, .47), (0, .5)], "IRON", 12)
    detail.turned(m, .1, -.62, 2.83, [(.09, 0), (.1, .24)], "LANTERNGLASS", 12)
    for k in range(6):
        a = TAU * k / 6
        m.bar((.1 + .125 * math.cos(a), -.62 + .125 * math.sin(a), 2.8), (.1 + .125 * math.cos(a), -.62 + .125 * math.sin(a), 3.15), .007, "IRON")
    m.tube([(0, .03, 3.4), (-1.6, .1, 3.1), (-3, .1, 3.2)], .01, "CABLE", 4)
    return m


def sea_wall(kind):
    """The wall that was to keep the sea out: six metres of it, cracked through, weed to the tide line, blocks fallen before it."""
    r = random.Random(1290 + kind)
    m = Mesh()
    n = (9, 7, 4, 2)[detail.LOD]
    h = [r.uniform(1.4, 2.6) if kind else r.uniform(2.3, 2.6) for _ in range(n + 1)]
    for k in range(n):
        a, b = -3 + 6 * k / n, -3 + 6 * (k + 1) / n
        for s in (-1, 1):
            q = [(a, s * .9, 0), (b, s * .9, 0), (b, s * .45, h[k + 1]), (a, s * .45, h[k])]
            m.face(q if s < 0 else q[::-1], "CONC")
        m.face([(a, -.45, h[k]), (b, -.45, h[k + 1]), (b, .45, h[k + 1]), (a, .45, h[k])], "CONCDARK")
        if kind:
            rebar(m, r, (a + b) / 2, 0, (h[k] + h[k + 1]) / 2 - .05, 3)
    for s in (-1, 1):
        m.face([(s * 3, -s * -.9, 0), (s * 3, -s * .9, 0), (s * 3, -s * .45, h[n if s > 0 else 0]), (s * 3, s * .45, h[n if s > 0 else 0])][::1], "CONC")
    m.face([(-3, -.905, 0), (3, -.905, 0), (3, -.72, .95), (-3, -.72, .95)], "MOSS")
    for _ in range(4 + 5 * kind):
        x, y, q = r.uniform(-2.8, 2.8), -r.uniform(1.2, 2.3), r.uniform(.2, .55)
        part = Mesh()
        detail.bevel_box(part, -q, q, -q * .8, q * .8, 0, q * 1.1, "CONC", .07)
        a, t = r.uniform(0, 3), r.uniform(-.3, .3)
        m.add(part, lambda px, py, pz: (x + px * math.cos(a) - py * math.sin(a) + t * pz, y + px * math.sin(a) + py * math.cos(a), pz + t * px * .5))
    for _ in range(5):
        trail(m, r, r.uniform(-2.8, 2.8), -.5, r.uniform(1.4, 2.2), r.uniform(.5, 1.4))
    return m


# ---- the Greenbelt ------------------------------------------------------------------------------------------------------

def bund(m, r, X, Y):
    """The mud bank round a field, grass on it."""
    prof = [(-.55, 0), (-.25, .3), (.25, .32), (.55, 0)]
    n = (14, 8, 4, 1)[detail.LOD]
    for (ax, ay), (bx, by) in (((-X, -Y), (X, -Y)), ((X, -Y), (X, Y)), ((X, Y), (-X, Y)), ((-X, Y), (-X, -Y))):
        L = math.dist((ax, ay), (bx, by))
        c, s = (bx - ax) / L, (by - ay) / L
        ax, ay, L = ax - c * .5, ay - s * .5, L + 1.0  # the banks run into one another at the corners
        m.grid(lambda u, v: ((lambda o, z: (ax + c * L * u - s * o, ay + s * L * u + c * o, z + .03 * math.sin(u * 23 + v * 5)))(*prof[round((1 - v) * 3)][:2])), n, 3, "GB_MUD")
        for u in (0, 1):
            e = [(ax + c * L * u - s * o, ay + s * L * u + c * o, z) for o, z in prof]
            m.face(e if u else e[::-1], "GB_MUD")
        for _ in range(share(int(L * 26))):
            u, o = r.random(), r.uniform(-.45, .45)
            x, y, z = ax + c * L * u - s * o, ay + s * L * u + c * o, .3 * (1 - abs(o) / .55)
            for _ in range(3):
                blade(m, r, x, y, z, r.uniform(.12, .34), .008 * (1, 2, 4, 7)[detail.LOD], r.uniform(.05, .25), tuple(q * r.uniform(.7, 1.2) for q in (.8, 1.0, .45)))


def paddy(kind):
    """Twelve by twelve metres of rice in water, in rows as they were set, young or nearly ripe, with its banks."""
    r = random.Random(1300 + kind)
    m = Mesh()
    X = 6.0
    bund(m, r, X - .55, X - .55)
    m.face([(-X + .7, -X + .7, .13), (X - .7, -X + .7, .13), (X - .7, X - .7, .13), (-X + .7, X - .7, .13)], "WATER")
    step = (.27, .4, .7, 1.5)[detail.LOD]
    n = int((2 * X - 1.8) / step)
    ripe = kind == 1
    for i in range(n + 1):
        for j in range(n + 1):
            x, y = -X + .9 + step * i + r.uniform(-.03, .03), -X + .9 + step * j + r.uniform(-.03, .03)
            for _ in range((7, 5, 4, 3)[detail.LOD]):
                k = r.uniform(.75, 1.2)
                blade(m, r, x, y, .1, r.uniform(.5, .8) if ripe else r.uniform(.3, .5), .007 * step / .27, r.uniform(.05, .3), tuple(k * q for q in ((1.5, 1.35, .4) if ripe else (.75, 1.35, .4))))
    return m


def scarecrow():
    """A guard's old coat on two sticks."""
    m = Mesh()
    m.tube([(0, 0, .1), (0, 0, 1.9)], .03, "WOODPOLE", 6)
    m.tube([(-.7, 0, 1.45), (.7, 0, 1.5)], .025, "WOODPOLE", 6)
    m.grid(lambda u, v: (0 + (.22 + .16 * v) * math.cos(TAU * u), 0 + (.12 + .1 * v) * math.sin(TAU * u), 1.55 - .85 * v), 14, 5, "GOODS", (.16, .2, .32))
    detail.turned(m, 0, 0, 1.72, [(.0, 0), (.13, .05), (.14, .18), (.0, .3)], "VN_SACK", 12)
    detail.turned(m, 0, 0, 1.94, [(.36, 0), (.12, .1), (0, .2)], "WICKER", 16)
    return m


def wild_grass():
    """Four metres of what grows where nobody walks: tall grass in clumps, seed heads, a few broad leaves."""
    r = random.Random(1360)
    m = Mesh()
    for _ in range((230, 110, 44, 14)[detail.LOD]):
        x, y, h = r.uniform(-2, 2), r.uniform(-2, 2), r.choice((.16, .22, .3, .5, .75))
        dry = r.random()
        for _ in range((11, 7, 4, 3)[detail.LOD]):
            blade(m, r, x + r.uniform(-.09, .09), y + r.uniform(-.09, .09), 0, h * r.uniform(.6, 1.2), .009 * (1, 1.8, 4, 8)[detail.LOD], h * r.uniform(.2, .8), tuple(q * r.uniform(.75, 1.2) for q in ((1.3, 1.05, .5) if dry < .22 else (.7, 1.05, .4))))
    for _ in range(share(26)):
        leaf_quad(m, r, r.uniform(-2, 2), r.uniform(-2, 2), .02, r.uniform(0, TAU), r.uniform(.3, 1.2), grown(.2) * r.uniform(.6, 1.3), tint(r))
    return m


def beds(kind):
    """Six by six metres of beds: soil drawn up in ridges, leaves in rows, a hose, canes with beans on them."""
    r = random.Random(1310 + kind)
    m = Mesh()
    n = (48, 24, 12, 6)[detail.LOD]
    m.grid(lambda u, v: (-3 + 6 * u, -3 + 6 * v, .02 + .14 * max(0.0, math.sin(v * TAU * 5 - 1.57) * .5 + .5) * (1 if 0 < u < 1 else 0) + .02 * math.sin(u * 40 + v * 31)), n // 2, n * 2, "GB_MUD")
    for row in range(5):
        y = -2.4 + 1.2 * row
        x = -2.7
        while x < 2.8:
            if kind == 0:
                bush(m, r, x, y, .14, .22, .2, r.uniform(.2, .34), 34, .17)
            elif kind == 1:
                m.tube([(x, y - .25, .1), (x, y, 1.9)], .012, "WOODPOLE", 4)
                m.tube([(x, y + .25, .1), (x, y, 1.9)], .012, "WOODPOLE", 4)
                trail(m, r, x, y + .05, 1.85, 1.6, .13)
                trail(m, r, x, y - .1, 1.7, 1.5, .13)
            else:  # young palms for oil or fibre
                for k in range(share(16)):
                    blade(m, r, x, y, .14, r.uniform(.5, 1.0), .03 * (1, 1.6, 3, 5)[detail.LOD], r.uniform(.3, .7), tint(r))
            x += (.46, .5, .8)[kind]
    m.tube([(-3, -1.8, .1), (-1, -1.75, .1), (1.5, -1.83, .1), (3, -1.8, .1)], .025, "VN_DARKM", 6)
    return m


def barn(way=False):
    """A drying barn 16 by 10: poles, sheet and boards, a loft under the ridge, sacks, a cart, tools on nails."""
    r = random.Random(1320)
    m = Mesh()
    X, Y, H = 8.0, 5.0, 4.6
    for i in range(5):
        x = -X + 2 * X * i / 4
        for y in (-Y, 0, Y):
            m.tube([(x, y, -.2), (x, y, H + (2.6 if y == 0 else 0))], .13, "WOODPOLE", 9)
        m.box(x - .08, x + .08, -Y, Y, H - .22, H, "PLANKS")
        for s in (-1, 1):
            m.bar((x, s * Y, H - 1.2), (x, s * (Y - 1.2), H - .1), .06, "WOODPOLE")
    boards(m, r, (X, Y), (-X, Y), .1, H, "PLANKS", .24, ((3, 5, 2.4, 3.6), (11, 13, 2.4, 3.6)))
    boards(m, r, (-X, Y), (-X, -Y), .1, H, "PLANKS", .24, ((3.5, 6.5, .1, 3.4),))
    for i in (0, 3):
        a = -X + 4 * i
        ribbed(m, a + .1, a + 3.9, .2, H - .3, -Y, "SHEET", col=(.62, .42, .34))
        m.box(a + .1, a + 3.9, -Y + .04, -Y + .07, .2, H - .3, "SHEET")
    pitched(m, r, X + .7, Y + 1.0, H - .45, 3.2, "SHEET", (.6, .42, .36))
    for s in (-1, 1):
        boards(m, r, (s * X, -Y * .75), (s * X, Y * .75), H, H + 1.0, "PLANKS", .24)
    for k in () if way else range(16):
        x, y, z = -6.5 + (k % 4) * .75 + r.uniform(-.05, .05), 3.6 - .55 * ((k // 4) % 2), .02 + .3 * (k // 8)
        m.ball(x, y, z + .17, .38, .25, .18, "VN_SACK", 12, 8)
    for k in () if way else range(6):
        detail.turned(m, 5.8 - 1.3 * (k % 3), 3.4, .0 + 1.0 * (k // 3), [(0, -.55), (.5, -.55), (.55, 0), (.5, .55), (0, .55)] if False else [(.0, 0), (.55, 0), (.58, .5), (.55, 1.0), (0, 1.0)], "GB_THATCH", 18)
    if way:  # a room to work in: the boards lined, a lamp in each half (docs/design/city-rooms.md)
        for x in (-4.0, 4.0):
            m.tube([(x, 0, H + 1.9), (x, 0, 3.6)], .01, "CABLE", 5)
            detail.shade(m, x, 0, 3.25, .32, .3, "VN_ENAMEL", 24)
            detail.turned(m, x, 0, 3.27, [(0, 0), (.08, .03), (.09, .14), (0, .2)], "BULBGLASS", 14)
        m.hulls = [box_hull(-X, -4, -Y - .1, -Y + .2, 4.4), box_hull(4, X, -Y - .1, -Y + .2, 4.4), box_hull(-X, X, Y - .2, Y + .1, 4.4), box_hull(X - .2, X + .1, -Y, Y, 4.4),
                   box_hull(-X - .1, -X + .2, -Y, -1.5, 4.4), box_hull(-X - .1, -X + .2, 1.5, Y, 4.4), box_hull(-.15, .15, -Y - .1, -Y + .2, 4.4)]
        return m
    # The cart.
    m.box(-1.6, .9, -2.2, -1.0, .75, .82, "PLANKS")
    for s in (-1, 1):
        m.box(-1.6, .9, -1.6 + s * .6 - .02, -1.6 + s * .6 + .02, .82, 1.2, "PLANKS")
        hoop(m, -.3, -1.6 + s * .74, .55, .52, .035, "WOODPOLE", 22, 6)
        for k in range(8):
            a = TAU * k / 8
            m.bar((-.3, -1.6 + s * .74, .55), (-.3 + .5 * math.cos(a), -1.6 + s * .74, .55 + .5 * math.sin(a)), .02, "WOODPOLE")
        m.bar((.9, -1.6 + s * .4, .78), (2.4, -1.6 + s * .35, .25), .035, "WOODPOLE")
    m.tube([(-.3, -2.4, .55), (-.3, -.8, .55)], .04, "IRON", 8)
    lines(m, r, -3.7, -.2, -Y + .1, 3.4, 9)
    return m


def field_fence(kind):
    """Six metres of post and wire, or of woven sticks."""
    r = random.Random(1330 + kind)
    m = Mesh()
    for k in range(4):
        x = -2.9 + 1.95 * k
        m.tube([(x, 0, -.3), (x + r.uniform(-.08, .08), r.uniform(-.06, .06), r.uniform(1.15, 1.35))], .05, "WOODPOLE", 7)
    if kind == 0:
        for z in (.35, .7, 1.05):
            m.tube([(-3, 0, z), (-1, .03, z - .04), (1, -.02, z - .05), (3, 0, z)], .006, "RUST", 4)
    else:
        for j in range((12, 8, 4, 2)[detail.LOD]):
            z = .1 + 1.0 * j / (12, 8, 4, 2)[detail.LOD]
            m.tube([(-3 + 6 * k / 12, .05 * (-1) ** (k // 2 + j), z + .02 * math.sin(k * 2.1 + j)) for k in range(13)], .028, "WOODPOLE", 5)
    for _ in range(share(60)):
        x = r.uniform(-3, 3)
        for _ in range(4):
            blade(m, r, x, r.uniform(-.25, .25), 0, r.uniform(.2, .6), .008 * (1, 2, 4, 7)[detail.LOD], r.uniform(.05, .3), tuple(q * r.uniform(.7, 1.2) for q in (.85, 1.0, .45)))
    return m


def wind_pump():
    """A lattice mast with a fan of blades, a tail, a pump rod, and the round trough it fills."""
    m = Mesh()
    H = 9.0
    leg = lambda s, t, z: (s * (1.2 - 1.0 * z / H), t * (1.2 - 1.0 * z / H), z)
    for s in (-1, 1):
        for t in (-1, 1):
            m.bar(leg(s, t, 0), leg(s, t, H), .045, "VN_STEEL")
    for k in range(6):
        a, b = H * k / 6, H * (k + 1) / 6
        for p, q in (((-1, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))):
            m.bar(leg(*p, a), leg(*q, b), .018, "VN_STEEL")
            m.bar(leg(*p, b), leg(*q, b), .022, "VN_STEEL")
    m.box(-.12, .12, -.5, .4, H, H + .3, "RUST")
    for k in range(16):
        a = TAU * k / 16
        c, s = math.cos(a), math.sin(a)
        m.face([(.4 * c - .05 * s, -.55, H + .15 + .4 * s + .05 * c), (.4 * c + .05 * s, -.62, H + .15 + .4 * s - .05 * c), (1.7 * c + .22 * s, -.72, H + .15 + 1.7 * s - .22 * c), (1.7 * c - .22 * s, -.55, H + .15 + 1.7 * s + .22 * c)], "SHEET", (1, .9, .85))
        m.face([(1.7 * c - .22 * s, -.54, H + .15 + 1.7 * s + .22 * c), (1.7 * c + .22 * s, -.71, H + .15 + 1.7 * s - .22 * c), (.4 * c + .05 * s, -.61, H + .15 + .4 * s - .05 * c), (.4 * c - .05 * s, -.54, H + .15 + .4 * s + .05 * c)], "SHEET", (1, .9, .85))
    for q in (.7, 1.45):
        hoop(m, 0, -.62, H + .15, q, .018, "VN_STEEL", 28, 5)
    m.bar((0, .4, H + .15), (0, 2.0, H + .25), .03, "RUST")
    m.box(-.012, .012, 1.8, 2.9, H - .2, H + .75, "SHEET")
    m.tube([(0, 0, 0), (0, 0, H)], .025, "IRON", 6)
    detail.turned(m, 0, 0, 0, [(.16, 0), (.16, .5), (.1, .55), (.1, 1.0), (0, 1.02)], "RUST", 14)
    m.tube([(.1, 0, .8), (1.3, 0, .85), (1.5, 0, .75)], .035, "IRON", 8)
    detail.turned(m, 2.6, 0, 0, [(1.25, 0), (1.28, .1), (1.25, .65), (1.3, .68), (1.18, .68), (1.18, .5)], "VN_STEEL", 28)
    detail.turned(m, 2.6, 0, .55, [(1.18, 0), (0, .001)], "WATER", 28)
    return m


def water_tower():
    """A wooden tank on legs, hooped, a hatch, a ladder, a tap people queue at."""
    m = Mesh()
    r = random.Random(1350)
    for s in (-1, 1):
        for t in (-1, 1):
            m.tube([(s * 1.7, t * 1.7, 0), (s * 1.35, t * 1.35, 5.6)], .13, "WOODPOLE", 9)
            detail.bevel_box(m, s * 1.7 - .3, s * 1.7 + .3, t * 1.7 - .3, t * 1.7 + .3, 0, .2, "CONC", .04)
        m.bar((s * 1.65, -1.65, .6), (s * 1.4, 1.4, 4.8), .06, "WOODPOLE")
        m.bar((-1.65, s * 1.65, .6), (1.4, s * 1.4, 4.8), .06, "WOODPOLE")
    m.box(-1.9, 1.9, -1.9, 1.9, 5.6, 5.8, "PLANKS")
    n = (30, 30, 12, 8)[detail.LOD]
    for k in range(n):
        a, b, t = TAU * k / n, TAU * (k + .94) / n, r.uniform(.6, 1.1)
        R = 1.75
        m.face([(R * math.cos(a), R * math.sin(a), 5.8), (R * math.cos(b), R * math.sin(b), 5.8), (R * math.cos(b), R * math.sin(b), 8.6), (R * math.cos(a), R * math.sin(a), 8.6)], "PLANKS", (t, t, t))
    detail.turned(m, 0, 0, 5.8, [(1.71, 0), (1.71, 2.8)], "DARK", 20)
    for z in (6.0, 6.5, 7.1, 7.8, 8.4):
        detail.ring(m, 0, 0, z, 1.76, .02, "RUST", 30, 5)
    detail.turned(m, 0, 0, 8.55, [(2.05, 0), (2.05, .05), (.3, .95), (0, 1.0)], "SHEET", 24)
    ladder(m, 0, -1.95, 0, 8.4, False)
    m.tube([(.6, 0, 5.7), (.6, 0, 1.0), (1.9, 0, .95), (1.9, 0, .8)], .05, "RUST", 8)
    detail.turned(m, 1.9, .5, 0, [(.2, 0), (.24, .3), (.22, .3), (.18, .05)], "VN_STEEL", 14)
    detail.turned(m, 2.3, -.3, 0, [(.2, 0), (.24, .3), (.22, .3), (.18, .05)], "VN_NAVY", 14)
    return m


def tractor():
    """An old tractor somebody keeps alive: big lugged wheels, open seat, a patched bonnet, a stack with a tin on it."""
    m = Mesh()
    for s in (-1, 1):
        y = s * .82
        detail.turned(m, .75, y + .2, .78, [(0, 0), (.4, .02), (.46, .08), (.72, .04), (.78, .12), (.78, .3), (.72, .38), (.46, .34), (0, .36)], "AV_TYRE", 30, "y")
        if detail.LOD < 2:
            for k in range(20):
                a = TAU * k / 20
                part = Mesh()
                part.box(.76, .82, -.17, .17, -.035, .035, "AV_TYRE")
                m.add(part, lambda px, py, pz: (.75 + px * math.cos(a) - pz * math.sin(a), y + .0 + py, .78 + px * math.sin(a) + pz * math.cos(a)))
        detail.turned(m, -1.15, s * .66 + .09, .42, [(0, 0), (.22, .02), (.38, .02), (.42, .06), (.42, .14), (.38, .18), (0, .18)], "AV_TYRE", 22, "y")
        detail.turned(m, .75, s * 1.04 + (.02 if s > 0 else 0), .78, [(.44, -.02), (.4, .02), (.12, .04), (0, .04)] if s < 0 else [(0, -.05), (.12, -.05), (.4, -.03), (.44, .01)], "VN_REDPAINT", 20, "y")
        m.grid(lambda u, v: (.75 + .92 * math.cos(math.pi * (.95 - .8 * u)), s * (.5 + .55 * v), .8 + .9 * math.sin(math.pi * (.95 - .8 * u))), 10, 1, "VN_REDPAINT")
        m.grid(lambda u, v: (.75 + .9 * math.cos(math.pi * (.15 + .8 * u)), s * (.5 + .55 * v), .8 + .88 * math.sin(math.pi * (.15 + .8 * u))), 10, 1, "RUST")
    detail.bevel_box(m, -1.5, .2, -.32, .32, .75, 1.38, "VN_REDPAINT", .08)
    m.box(-1.54, -1.5, -.26, .26, .8, 1.3, "VN_DARKM")
    for k in range(5):
        m.box(-1.56, -1.54, -.24, .24, .85 + .09 * k, .89 + .09 * k, "VN_STEEL")
    for s in (-1, 1):
        detail.turned(m, -1.5, s * .38, 1.2, [(.0, 0), (.1, .0), (.1, .06), (0, .1)], "HEADLAMP", 14, "y")
    detail.bevel_box(m, .2, 1.1, -.3, .3, .6, 1.0, "IRON", .05)
    m.tube([(-1.15, -.62, .42), (-1.15, .62, .42)], .05, "IRON", 8)
    detail.turned(m, -.9, 0, 1.38, [(.04, 0), (.04, .5), (.055, .5), (.055, .75), (.0, .75)], "RUST", 10)
    m.tube([(.15, 0, 1.3), (.42, 0, 1.55)], .02, "IRON", 6)
    part = Mesh()
    detail.ring(part, 0, 0, 0, .2, .016, "VN_DARKM", 22, 6)
    m.add(part, lambda x, y, z: (.44 + z * .8 - x * .5, y, 1.57 + x * .86))
    detail.bevel_box(m, .75, 1.15, -.24, .24, 1.12, 1.2, "VN_SACK", .03)
    detail.bevel_box(m, 1.1, 1.17, -.24, .24, 1.2, 1.55, "VN_SACK", .02)
    m.bar((1.3, 0, .6), (2.0, 0, .5), .04, "IRON")
    return m


def scrap():
    """A heap a camp lives from: sheets, tyres, drums, a dead car's bonnet, wire, and the weeds that hold it together."""
    r = random.Random(1370)
    m = Mesh()
    for k in range(46):
        d = r.random() ** .7
        a = r.uniform(0, TAU)
        x, y, z = 2.4 * d * math.cos(a), 1.7 * d * math.sin(a), 1.25 * (1 - d) * r.uniform(.5, 1)
        part, kind = Mesh(), k % 6
        if kind == 0:
            detail.turned(part, 0, 0, 0, [(.28, 0), (.33, .02), (.34, .09), (.33, .16), (.28, .18), (.22, .15), (.22, .03), (.28, 0)], "AV_TYRE", 18)
        elif kind == 1:
            q = r.uniform(.4, .8)
            part.grid(lambda u, v: (q * (2 * u - 1), .4 * (2 * v - 1), .03 * math.sin(u * 30)), 24, 1, "SHEET", smooth=False)
            part.grid(lambda u, v: (q * (1 - 2 * u), .4 * (2 * v - 1), .03 * math.sin((1 - u) * 30) - .012), 24, 1, "RUST", smooth=False)
        elif kind == 2:
            detail.turned(part, 0, 0, 0, [(0, 0), (.28, 0), (.3, .28), (.28, .3), (.3, .56), (.28, .85), (0, .84)], r.choice(("RUST", "VN_NAVY", "VN_GREY")), 16)
        elif kind == 3:
            detail.bevel_box(part, -.3, .3, -.22, .22, 0, r.uniform(.2, .5), "SHEETBOX", .03, PAINT[k % 8])
        elif kind == 4:
            part.tube([(-.7, 0, 0), (-.1, .1, .1), (.7, 0, .05)], .04, "RUST", 8)
        else:
            detail.bevel_box(part, -.5, .5, -.07, .07, 0, .1, "PLANKS", .01)
        b, t, w = r.uniform(0, TAU), r.uniform(-.7, .7), r.uniform(-.4, .4)
        m.add(part, lambda px, py, pz: (x + px * math.cos(b) - py * math.sin(b), y + px * math.sin(b) + py * math.cos(b), max(0, z + .12 + pz + t * px + w * py)))
    for _ in range(6):
        a = r.uniform(0, TAU)
        bush(m, r, 2.3 * math.cos(a), 1.7 * math.sin(a), 0, .4, .35, r.uniform(.3, .6), 40, .15)
    return m


PIECES = {
    "HG_Lawn": lawn,
    "DC_FaceRuin0": lambda: ruin(0), "DC_FaceRuin1": lambda: ruin(1), "DC_FaceRuin2": lambda: ruin(2), "DC_FaceRuin3": lambda: ruin(3), "DC_FaceRuin4": lambda: ruin(4),
    "DC_UnderRuin0": lambda: ruin_foot(0), "DC_UnderRuin1": lambda: ruin_foot(1), "DC_Edge0": lambda: ruin_edge(0), "DC_Edge1": lambda: ruin_edge(1),
    "DC_Stilt0": lambda: stilt_house(0), "DC_Stilt1": lambda: stilt_house(1), "DC_Stilt2": lambda: stilt_house(2),
    "DC_Walk0": lambda: walkway(0), "DC_Walk1": lambda: walkway(1), "DC_Nets": nets, "DC_Lamp": shore_lamp,
    "DC_SeaWall0": lambda: sea_wall(0), "DC_SeaWall1": lambda: sea_wall(1),
    "GB_HouseOpen": lambda: stilt_house(4), "DC_StiltOpen": lambda: stilt_house(5), "GB_BarnOpen": lambda: barn(True), "GB_House": lambda: stilt_house(3), "GB_Paddy0": lambda: paddy(0), "GB_Paddy1": lambda: paddy(1),
    "GB_Beds0": lambda: beds(0), "GB_Beds1": lambda: beds(1), "GB_Beds2": lambda: beds(2), "GB_Barn": barn,
    "GB_Fence0": lambda: field_fence(0), "GB_Fence1": lambda: field_fence(1), "GB_Pump": wind_pump, "GB_Tower": water_tower,
    "GB_Tractor": tractor, "GB_Scarecrow": scarecrow, "GB_Grass": wild_grass, "GB_Scrap": scrap,
}
