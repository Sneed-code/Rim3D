"""The Furnace (FU_*) and the docks (DO_*): sheds of sheet, brick and concrete, the plant that stands between them, boxes and their carriers.

Bays 6 m wide, wall plane at y = 0, street towards -Y; sheds are 6 or 12 m high. What stands free has its middle at the origin.
"""
import math
import random

import detail
from core_kit import TAU, condenser, glazing, panel, rail, share, trail
from kit import Mesh
from stacks_kit import hoop

PAINT = ((.42, .13, .08), (.13, .24, .33), (.55, .53, .47), (.2, .32, .25), (.6, .36, .12), (.33, .35, .36), (.46, .1, .1), (.12, .16, .22))  # boxes of eight shipping houses


def bolts(m, pts, r=.022, mat="VN_STEEL", axis="z"):
    if detail.LOD < 1:
        for x, y, z in pts:
            detail.turned(m, x, y, z, [(r, 0), (r, r * .7), (0, r * .9)], mat, 6, axis)


def ribbed(m, x0, x1, z0, z1, y, mat, pitch=.24, deep=.05, col=(1, 1, 1)):
    """Sheet with trapezoid ribs, facing -Y."""
    n = max(1, int((x1 - x0) / pitch / (1, 2, 5, 12)[detail.LOD]))
    if detail.LOD > 1:
        m.box(x0, x1, y, y + .03, z0, z1, mat, col, "+y")
        return
    p = (x1 - x0) / n
    for k in range(n):
        a = x0 + p * k
        e = [(a, y), (a + p * .4, y), (a + p * .5, y - deep), (a + p * .9, y - deep), (a + p, y)]
        for (xa, ya), (xb, yb) in zip(e, e[1:]):
            m.face([(xa, ya, z0), (xb, yb, z0), (xb, yb, z1), (xa, ya, z1)], mat, col)


def ladder(m, x, y, z0, z1, cage=True, face=-1):
    """Rungs and, higher up, a cage; the climber's back is towards `face` in y."""
    for q in (-.22, .22):
        m.box(x + q - .025, x + q + .025, y - .02, y + .02, z0, z1, "VN_STEEL")
    if detail.LOD > 1:
        return
    z = z0 + .3
    while z < z1:
        m.bar((x - .22, y, z), (x + .22, y, z), .012, "VN_STEEL")
        z += .3 * (1, 2)[detail.LOD]
    if cage:
        z = z0 + 2.4
        while z < z1:
            m.tube([(x - .22, y, z), (x - .36, y + face * .35, z), (x, y + face * .72, z), (x + .36, y + face * .35, z), (x + .22, y, z)], .014, "VN_GOLDPAINT", 4)
            z += .9
        for q, d in ((-.36, .35), (0, .72), (.36, .35)):
            m.bar((x + q, y + face * d, z0 + 2.4), (x + q, y + face * d, z1), .01, "VN_GOLDPAINT")


def deck(m, x0, x1, y0, y1, z, sides="-x+x-y+y", r=None):
    """A platform of grating on channels, railed on the sides named."""
    m.box(x0, x1, y0, y1, z - .05, z, "VN_TREAD")
    for y in (y0, y1):
        m.box(x0, x1, y - .04, y + .04, z - .2, z - .05, "RUST")
    if detail.LOD > 2:
        return
    ends = {"-y": ((x0, y0), (x1, y0)), "+y": ((x0, y1), (x1, y1)), "-x": ((x0, y0), (x0, y1)), "+x": ((x1, y0), (x1, y1))}
    for name, (a, b) in ends.items():
        if name in sides:
            for h in (.55, 1.05):
                m.bar((*a, z + h), (*b, z + h), .02, "VN_GOLDPAINT")
            n = max(1, int(math.dist(a, b) / 1.5))
            for k in range(n + 1):
                x, y = a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n
                m.bar((x, y, z), (x, y, z + 1.05), .02, "VN_GOLDPAINT")


def flanged(m, pts, r, mat, every=2.6, n=12):
    """A pipe with its flanges."""
    m.tube(pts, r, mat, n)
    if detail.LOD > 1:
        return
    for a, b in zip(pts, pts[1:]):
        d = math.dist(a, b)
        for k in range(1, int(d / every) + 1):
            t = min(.98, k * every / d)
            c = [a[i] + (b[i] - a[i]) * t for i in range(3)]
            e = [(b[i] - a[i]) / d * .035 for i in range(3)]
            m.tube([[c[i] - e[i] for i in range(3)], [c[i] + e[i] for i in range(3)]], r * 1.45, "VN_STEEL", n)


def lamp_head(m, x, y, z):
    detail.bevel_box(m, x - .3, x + .3, y - .2, y + .2, z, z + .16, "VN_DARKM", .03)
    m.box(x - .25, x + .25, y - .16, y + .16, z - .015, z, "VN_LENS", skip="+z")


# ---- sheds --------------------------------------------------------------------------------------------------------------

def shed_wall(kind):
    """Twelve metres of shed: plinth, sheet between steel posts, a band of old glass, ducts, streaks where water runs."""
    r = random.Random(900 + kind)
    m = Mesh()
    sheet = ("SHEET", "SHEETBOX", "SHEET")[kind]
    col = ((1, 1, 1), (.38, .42, .42), (.62, .4, .3))[kind]
    m.box(-3, 3, .3, .5, 0, 12, "VN_DARKM", skip="-z+z")
    detail.bevel_box(m, -3, 3, -.12, .3, 0, 1.25, "CONC", .04)
    detail.bevel_box(m, -3, 3, -.18, .3, 1.25, 1.37, "CONCDARK", .02)
    spans = ((1.37, 5.1), (7.3, 11.55)) if kind != 1 else ((1.37, 7.3), (9.3, 11.55))
    for z0, z1 in spans:
        n = 3
        for k in range(n):  # sheets were changed one by one
            tone = r.uniform(.72, 1.15)
            ribbed(m, -2.86 + 5.72 * k / n, -2.86 + 5.72 * (k + 1) / n, z0, z1, .02 - .012 * (k % 2), sheet, col=tuple(c * tone for c in col))
        if detail.LOD < 1:
            for zz in (z0 + .12, (z0 + z1) / 2, z1 - .12):
                bolts(m, [(-2.8 + .24 * k, .0, zz) for k in range(24)], .018, axis="y")
    g0, g1 = (5.1, 7.3) if kind != 1 else (7.3, 9.3)
    m.box(-2.9, 2.9, .22, .3, g0, g1, "INTERIOR")
    detail.bevel_box(m, -2.9, 2.9, -.14, .2, g0 - .1, g0 + .04, "VN_STEEL", .02)
    cols, rows = (8, 8, 4, 1)[detail.LOD], (3, 3, 1, 1)[detail.LOD]
    for i in range(cols):
        for j in range(rows):
            a, b = -2.86 + 5.72 * i / cols, -2.86 + 5.72 * (i + 1) / cols
            c, d = g0 + .06 + (g1 - g0 - .08) * j / rows, g0 + .06 + (g1 - g0 - .08) * (j + 1) / rows
            roll = r.random()
            if roll < .1 and detail.LOD < 2:
                continue  # broken long ago
            tilt = .16 if roll > .88 else 0.0
            m.face([(a + .03, .08 - tilt, c + .03), (b - .03, .08 - tilt, c + .03), (b - .03, .08, d - .03), (a + .03, .08, d - .03)], "SHEETBOX" if .1 < roll < .2 else "PANE", (.4, .42, .4) if .1 < roll < .2 else (1, 1, 1))
    if detail.LOD < 3:
        for i in range(cols + 1):
            x = -2.86 + 5.72 * i / cols
            m.box(x - .025, x + .025, .02, .12, g0, g1, "RUST")
        for j in range(rows + 1):
            z = g0 + .05 + (g1 - g0 - .08) * j / rows
            m.box(-2.86, 2.86, .03, .11, z - .025, z + .025, "RUST")
    for x in (-3, 0, 3):  # posts: flange, web, flange
        w = .14 if x else .11
        a, b = max(-3, x - w), min(3, x + w)
        m.box(a, b, -.3, -.26, 1.37, 11.6, "RUST")
        m.box(max(-3, x - .02), min(3, x + .02), -.26, .02, 1.37, 11.6, "RUST")
        if detail.LOD < 2:
            m.box(a, b, -.34, -.02, 1.37, 1.41, "VN_STEEL")
            bolts(m, [(q, -.32, 1.41) for q in (a + .05, b - .05)])
    detail.bevel_box(m, -3, 3, -.36, .3, 11.55, 11.8, "RUST", .02)
    if kind == 0:  # a fat duct comes down, with its straps
        flanged(m, [(1.5, -.62, 11.2), (1.5, -.62, 3.3), (1.5, -.2, 2.9), (1.5, .1, 2.9)], .34, "ST_SHELL", 2.4, 18)
        for z in (4, 7, 10):
            m.box(1.1, 1.9, -.3, .0, z - .04, z + .04, "VN_STEEL")
        for k in range(3):
            flanged(m, [(-2.6 + .22 * k, -.42, 0), (-2.6 + .22 * k, -.42, 4.6 + .3 * k), (3, -.42, 4.6 + .3 * k)], .07, ("PIPE", "RUST", "VN_COPPER")[k], 1.7, 10)
    elif kind == 1:  # louvres and a lean-to on brackets
        for k in range((16, 16, 5, 2)[detail.LOD]):
            z = 4.2 + 2.2 * k / (16, 16, 5, 2)[detail.LOD]
            m.face([(-2.4, -.16, z), (-.5, -.16, z), (-.5, -.02, z + .13), (-2.4, -.02, z + .13)], "LOUVRE")
        m.box(-2.5, -.4, -.12, 0, 4.1, 4.2, "RUST")
        ribbed(m, .3, 2.8, 3.5, 3.52, -.2, "SHEET")
        n = (14, 14, 5, 2)[detail.LOD]
        m.grid(lambda u, v: (.2 + 2.6 * u, -.1 - 1.5 * v, 3.9 - .5 * v + .03 * math.sin(u * TAU * 7)), n * 2, 1, "SHEET", smooth=False)
        m.grid(lambda u, v: (2.8 - 2.6 * u, -.1 - 1.5 * v, 3.88 - .5 * v + .03 * math.sin((1 - u) * TAU * 7)), n * 2, 1, "SHEET", smooth=False)
        for q in (.35, 2.65):
            m.bar((q, -.05, 2.9), (q, -1.55, 3.36), .03, "RUST")
        detail.bevel_box(m, 1.0, 2.0, -.02, .1, 1.3, 3.3, "VN_NAVY", .02)
        condenser(m, -1.4, -.1, 8.0 - .7, r)
    else:
        ladder(m, 1.9, -.5, .4, 11.8)
        for z in (2, 5, 8, 11):
            for q in (1.68, 2.12):
                m.bar((q, -.5, z), (q, -.05, z), .015, "VN_STEEL")
        panel(m, -2.4, -1.2, 1.7, 3.6, -.05, "VN_GREY", True)
        m.tube([(-1.8, -.12, 3.6), (-1.8, -.12, 11.5)], .04, "VN_GREY", 8)
    if detail.LOD < 2:
        for k in range(3):
            trail(m, r, r.uniform(-2.7, 2.7), -.3, r.uniform(1.6, 2.6), r.uniform(.4, 1.1))
    return m


def shed_door(clear=False):
    """The gate a lorry goes in by: half open, rails, a light over it, wheel guards, the works glowing inside.
    clear: nothing behind it, the room there is the rule's (docs/design/city-rooms.md)."""
    r = random.Random(931)
    m = Mesh()
    deep = .6 if clear else 3.0
    m.box(-3, 3, deep - .1, deep, 4.3 if clear else 0, 12, "VN_DARKM", skip="-z")
    m.box(-3, 3, -.2, deep - .1, -.02, .02, "FU_GROUND", skip="-z")
    m.box(-3, -2.6, -.12, deep, 0, 6.6, "CONC")
    m.box(2.6, 3, -.12, deep, 0, 6.6, "CONC")
    detail.bevel_box(m, -3, 3, -.3, .3, 6.0, 6.6, "CONCDARK", .03)
    m.box(-3, 3, .3, deep - .1, 6.5, 6.6, "VN_DARKM")
    ribbed(m, -2.9, 2.9, 6.6, 11.55, .02, "SHEET", col=(.9, .9, .9))
    m.box(-3, 3, .1, .3, 6.6, 12, "VN_DARKM", skip="-z+z")
    ribbed(m, -2.8, -.1, .12, 5.95, -.22, "SHEETBOX", .3, .05, (.42, .2, .12))  # the leaf that slid shut
    m.box(-2.8, -.1, -.2, -.16, .12, 5.95, "RUST")
    for z in (.1, 2.0, 4.0, 5.9):
        m.box(-2.82, -.08, -.3, -.2, z, z + .12, "RUST")
    m.bar((-2.8, -.29, .2), (-.1, -.29, 4.0), .04, "RUST")
    m.box(-3, 3, -.42, -.3, 6.05, 6.2, "VN_STEEL")
    for x in (-2.4, -.5):
        detail.turned(m, x, -.36, 6.05, [(.02, -.06), (.12, -.06), (.12, .06), (.02, .06)], "VN_STEEL", 14, "y")
    for x in (-2.75, 2.75):
        detail.turned(m, x, -.6, 0, [(.16, 0), (.16, .95), (.1, 1.05), (0, 1.07)], "VN_GOLDPAINT", 14)
    if clear:  # over the way in the gate is filled with wired glass, dark with the works' dust
        m.box(-2.6, 2.6, .2, .212, 4.3, 6.05, "VN_ROOFGLASS")
        for k in range(7):
            x = -2.6 + 5.2 * k / 6
            m.box(max(-2.6, x - .025), min(2.6, x + .025), .17, .24, 4.2, 6.05, "VN_STEEL", skip="+z-z")
        for z in (4.14, 5.1):
            m.box(-2.6, 2.6, .15, .26, z, z + .08, "VN_STEEL")
        m.box(-3, 3, .26, deep, 4.18, 4.3, "VN_DARKM")
        m.hulls = [[round(c, 2) for z in (0, z1) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)) for c in (x, y, z)]
                   for x0, x1, y0, y1, z1 in ((-3, -.1, -.4, .6, 6.6), (2.55, 3, -.8, .6, 6.6))]
    # Inside, just enough to look at: racks, a hook on its chain, a lamp.
    for x in () if clear else (.6, 1.5):
        for z in (.5, 1.3, 2.1):
            m.box(x - .4, x + .4, 2.2, 2.8, z, z + .06, "RUST")
            m.box(x - .3, x + .2, 2.3, 2.7, z + .06, z + r.uniform(.3, .6), r.choice(("SHEETBOX", "RUST", "PLANKS")), PAINT[r.randrange(8)])
    if not clear:
        m.tube([(1.0, 1.4, 6.5), (1.0, 1.4, 3.6)], .03, "IRON", 6)
        detail.bevel_box(m, .8, 1.2, 1.2, 1.6, 3.2, 3.6, "VN_GOLDPAINT", .04)
        m.box(-2, 2, 1.0, 1.3, 6.3, 6.42, "TERRACEGLOW")
    lamp_head(m, 1.4, -.75, 7.0)
    m.tube([(1.4, -.02, 7.4), (1.4, -.5, 7.4), (1.4, -.75, 7.16)], .03, "VN_STEEL", 6)
    detail.bevel_box(m, -3, 3, -.36, .3, 11.55, 11.8, "RUST", .02)
    for x in (-3, 3):
        m.box(max(-3, x - .14), min(3, x + .14), -.3, -.02, 6.6, 11.6, "RUST")
    return m


def shed_brick(kind):
    """An older works: brick piers, arched iron windows, a string course, patches of render, a blocked opening."""
    r = random.Random(940 + kind)
    m = Mesh()
    m.box(-3, 3, .42, .6, 0, 12, "VN_DARKM", skip="-z+z")
    detail.bevel_box(m, -3, 3, -.2, .42, 0, .9, "CONC", .05)
    for x0, x1 in ((-3, -2.1), (2.1, 3)):
        m.box(x0, x1, -.12, .42, .9, 11.2, "FU_BRICK")
    for z0, z1 in ((.9, 2.0), (5.3, 6.6), (10.2, 11.2)):
        m.box(-2.1, 2.1, .02, .42, z0, z1, "FU_BRICK")
    for z0, z1 in ((2.0, 5.3), (6.6, 10.2)):
        blocked = kind and z0 < 3
        n = (12, 8, 5, 3)[detail.LOD]
        rise = .55
        arc = lambda t: z1 - rise + rise * math.sin(math.pi * t) ** .8
        for k in range(n):
            a, b = k / n, (k + 1) / n
            xa, xb = -1.7 + 3.4 * a, -1.7 + 3.4 * b
            m.face([(xa, .02, arc(a)), (xb, .02, arc(b)), (xb, .02, z1 + .001), (xa, .02, z1 + .001)], "FU_BRICK")
            m.face([(xa, .32, arc(a)), (xb, .32, arc(b)), (xb, .02, arc(b)), (xa, .02, arc(a))], "CONC")
            m.face([(xa, -.03, arc(a)), (xb, -.03, arc(b)), (xb, -.03, arc(b) + .24), (xa, -.03, arc(a) + .24)], "CONC", (.8, .7, .6))
        for s in (-1, 1):
            m.box(min(s * 1.7, s * 2.1), max(s * 1.7, s * 2.1), .02, .42, z0, z1, "FU_BRICK")
        detail.sill(m, -1.8, 1.8, z0, .02, .16, "CONC", 3)
        if blocked:
            m.box(-1.7, 1.7, .2, .3, z0, z1, "FINISH")
            for k in range(7):
                m.box(-1.7, 1.7, .185, .2, z0 + .2 + .45 * k, z0 + .23 + .45 * k, "CONCDARK")
            condenser(m, .6, .2, z0 + .5, r)
            continue
        m.box(-1.7, 1.7, .3, .4, z0, z1, "INTERIOR")
        c = (8, 6, 3, 2)[detail.LOD]
        rows = (7, 6, 3, 2)[detail.LOD]
        for i in range(c):
            for j in range(rows):
                a, b = -1.7 + 3.4 * i / c, -1.7 + 3.4 * (i + 1) / c
                p, q = z0 + (z1 - z0) * j / rows, z0 + (z1 - z0) * (j + 1) / rows
                if r.random() < .08:
                    continue
                m.face([(a, .22, p), (b, .22, p), (b, .22, q), (a, .22, q)], "PANE")
        if detail.LOD < 3:
            for i in range(c + 1):
                x = -1.7 + 3.4 * i / c
                m.box(x - .02, x + .02, .16, .24, z0, z1 - .02, "RUST")
            for j in range(rows + 1):
                z = z0 + (z1 - z0) * j / rows
                m.box(-1.7, 1.7, .17, .23, z - .02, z + .02, "RUST")
    detail.bevel_box(m, -3, 3, -.2, .1, 5.7, 5.95, "CONC", .03)
    detail.bevel_box(m, -3, 3, -.3, .42, 11.2, 11.5, "CONC", .04)
    if detail.LOD < 2:
        for k in range(20):  # dentils under the cornice
            x = -3 + 6 * (k + .5) / 20
            m.box(x - .08, x + .08, -.24, -.1, 10.95, 11.2, "FU_BRICK")
        for x in (-2.6, 2.6):  # tie plates
            detail.turned(m, x, -.12, 6.3, [(.2, 0), (.2, .03), (.05, .05), (.05, .09), (0, .09)], "IRON", 14, "y")
        for k in range(4):
            trail(m, r, r.uniform(-2.8, 2.8), -.2, r.uniform(1, 5.9), r.uniform(.6, 2.2))
    m.tube([(-2.05, -.2, 11.2), (-2.05, -.2, .5), (-2.05, -.45, .25)], .07, "IRON", 10)
    for z in (2, 5, 8):
        m.box(-2.16, -1.94, -.2, -.1, z, z + .07, "IRON")
    return m


def shed_edge(kind):
    """The eaves: gutter, the end of the ribbed roof, a pipe, vents that turn in the wind."""
    r = random.Random(950 + kind)
    m = Mesh()
    m.box(-3, 3, -.3, .5, 0, .16, "RUST")
    n = (25, 25, 6, 2)[detail.LOD]
    m.grid(lambda u, v: (-3 + 6 * u, -.34 + 3.3 * v, .22 + .62 * v + (.035 * math.sin(u * TAU * 25) if detail.LOD < 2 else 0)), n * 4, 1, "SHEET", smooth=False)
    m.box(-3, 3, 2.9, 2.96, .1, .84, "SHEET")
    m.tube([(-3, -.44, .2), (3, -.44, .16)], .1, "VN_GREY", 8)
    if kind:
        for x in (-1.6, 1.2):
            detail.turned(m, x, 1.4, .5, [(.24, 0), (.24, .4), (.4, .52), (.46, .8), (.36, 1.04), (0, 1.14)], "VN_STEEL", 18)
    else:
        detail.bevel_box(m, -1.2, 1.4, 1.2, 2.5, .4, 1.3, "VN_GREY", .04)
        for k in range(7):
            m.box(-1.1, 1.3, 1.18, 1.21, .75 + .07 * k, .78 + .07 * k, "VN_DARKM")
        flanged(m, [(-3, .6, .75), (3, .6, .75)], .1, "PIPE", 1.9, 10)
    return m


def saw_roof():
    """One tooth of a saw-tooth roof, 6.4 by 12 m: old glass to the north, ribbed sheet down the other side."""
    r = random.Random(960)
    m = Mesh()
    X, Y, H = 3.2, 6.0, 2.9
    n = (18, 18, 5, 2)[detail.LOD]
    m.grid(lambda u, v: (-X + 6.0 * (1 - v), -Y + 2 * Y * u, .25 + H * v + (.04 * math.sin(u * TAU * 40) if detail.LOD < 2 else 0)), n * 8 if detail.LOD < 2 else n, 1, "SHEET", smooth=False)
    m.box(-X, X, -Y, Y, 0, .25, "CONCDARK", skip="-z")
    k = (12, 12, 5, 1)[detail.LOD]
    for i in range(k):
        a, b = -Y + 2 * Y * i / k, -Y + 2 * Y * (i + 1) / k
        for j in range(2):
            if r.random() > .07:
                m.face([(-X - .02, b - .04, .3 + 1.4 * j), (-X - .02, a + .04, .3 + 1.4 * j), (-X - .02, a + .04, 1.66 + 1.4 * j), (-X - .02, b - .04, 1.66 + 1.4 * j)], "PANE")
        m.box(-X - .07, -X + .02, a - .03, a + .03, .25, H + .2, "RUST")
    m.box(-X - .06, -X + .01, -Y, Y, 1.64, 1.72, "RUST")
    m.box(-X - .16, -X + .12, -Y, Y, H + .14, H + .28, "VN_STEEL")
    for s in (-1, 1):  # the gable ends
        p = [(-X, s * Y, .25), (X - .4, s * Y, .25), (-X, s * Y, H + .2)]
        m.face(p if s < 0 else p[::-1], "SHEET")
    return m


# ---- plant --------------------------------------------------------------------------------------------------------------

def chimney():
    """A brick chimney 46 m high on its own plinth, hooped, cracked and patched, with a ladder and a lamp that warns."""
    m = Mesh()
    detail.bevel_box(m, -2.9, 2.9, -2.9, 2.9, 0, 1.2, "CONC", .08)
    detail.bevel_box(m, -2.5, 2.5, -2.5, 2.5, 1.2, 5.2, "FU_BRICK", .1)
    detail.bevel_box(m, -2.7, 2.7, -2.7, 2.7, 5.2, 5.6, "CONC", .06)
    rad = lambda z: 2.2 - .85 * (z - 5.6) / 38.4
    prof = [(rad(z), z) for z in [5.6 + 38.4 * k / 12 for k in range(13)]]
    detail.turned(m, 0, 0, 0, prof, "FU_BRICK", 32)
    detail.turned(m, 0, 0, 0, [(1.35, 43.9), (1.7, 44.4), (1.75, 45.4), (1.55, 46), (1.2, 46), (1.15, 43)], "CONCDARK", 32)
    for k in range(13):  # iron hoops, tighter where it cracked
        z = 7 + 2.9 * k
        detail.turned(m, 0, 0, z, [(rad(z), -.07), (rad(z) + .035, -.07), (rad(z) + .035, .07), (rad(z), .07)], "RUST", 32)
        if detail.LOD < 2:
            m.box(-.12, .12, -rad(z) - .12, -rad(z), z - .1, z + .1, "IRON")
    ladder(m, 0, -2.62, 1.3, 5.6, False)
    if detail.LOD < 2:
        for k in range(110):
            z = 5.8 + .345 * k
            m.tube([(-.2, -rad(z) + .02, z), (-.2, -rad(z) - .16, z), (.2, -rad(z) - .16, z), (.2, -rad(z) + .02, z)], .013, "RUST", 4)
    for a in range(4):
        x, y = 1.72 * math.cos(a * TAU / 4 + .4), 1.72 * math.sin(a * TAU / 4 + .4)
        detail.turned(m, x, y, 45.2, [(.1, 0), (.1, .1), (.08, .28), (0, .32)], "TAILLAMP", 10)
    m.box(-.8, .8, -2.56, -2.5, 1.3, 3.3, "IRON")
    return m


def tank(kind):
    """An oil tank, plates in rings with their welds, a stair that climbs round it, a railed roof, a bund's worth of pipes."""
    r = random.Random(970 + kind)
    m = Mesh()
    R, H = (7.0, 9.0) if kind == 0 else (3.2, 11.0)
    detail.turned(m, 0, 0, 0, [(R + .5, 0), (R + .5, .3), (R, .32)], "CONC", 48)
    rows, n = 4 + kind, (24, 16, 12, 8)[detail.LOD]
    for j in range(rows):
        z0, z1 = .3 + (H - .3) * j / rows, .3 + (H - .3) * (j + 1) / rows
        for k in range(n):
            a, b = TAU * (k + .5 * (j % 2)) / n, TAU * (k + 1 + .5 * (j % 2)) / n
            t = r.uniform(.8, 1.12)
            m.grid(lambda u, v: (R * math.cos(a + (b - a) * u), R * math.sin(a + (b - a) * u), z0 + (z1 - z0) * v), (3, 2, 1, 1)[detail.LOD], 1, "VN_BONE" if kind == 0 else "ST_SHELL", (t, t, t) if kind == 0 else (.50 * t, .56 * t, .55 * t))
        if j:
            detail.ring(m, 0, 0, z0, R, .018, "RUST", 48, 4)
    detail.turned(m, 0, 0, H, [(R, -.12), (R + .1, -.1), (R + .1, .05), (R, .08), (R * .5, R * .07), (0, R * .1)], "VN_BONE", 48)
    steps = int(H / .24)
    turn = 5.2 / R * 1.9
    if detail.LOD < 3:
        for k in range(0, steps, (1, 2, 4)[detail.LOD]):
            a, z = -math.pi / 2 + turn * k / steps, .3 + (H - .1) * k / steps
            c, s = math.cos(a), math.sin(a)
            w = .15
            p = [(R + .02, -w), (R + .85, -w), (R + .85, w), (R + .02, w)]
            q = [(x * c - y * s, x * s + y * c, z) for x, y in p]
            m.face(q, "VN_TREAD")
            m.face([(x, y, z - .03) for x, y, z in q[::-1]], "RUST")
            if k % 4 == 0:
                m.bar((c * (R + .85), s * (R + .85), z), (c * (R + .85), s * (R + .85), z + 1.05), .018, "VN_GOLDPAINT")
        for h in (.0, .55, 1.05):
            m.tube([((R + .85) * math.cos(-math.pi / 2 + turn * k / 24), (R + .85) * math.sin(-math.pi / 2 + turn * k / 24), .3 + (H - .1) * k / 24 + h) for k in range(25)], .025 if h else .05, "VN_GOLDPAINT" if h else "RUST", 5)
        for h in (.55, 1.05):
            detail.ring(m, 0, 0, H + h, R + .02, .02, "VN_GOLDPAINT", 48, 4)
        for k in range(24):
            a = TAU * k / 24
            m.bar(((R + .02) * math.cos(a), (R + .02) * math.sin(a), H), ((R + .02) * math.cos(a), (R + .02) * math.sin(a), H + 1.05), .018, "VN_GOLDPAINT")
    flanged(m, [(-1.4, -R + .1, .9), (-1.4, -R - 1.2, .9), (-1.4, -R - 1.2, 0)], .16, "PIPE", .9, 14)
    detail.turned(m, -1.4, -R - .6, 1.0, [(.03, 0), (.03, .35), (.26, .36), (.26, .4), (.03, .41)], "VN_REDPAINT", 16)
    detail.turned(m, 1.2, -R, 1.0, [(.45, -.02), (.45, .1), (.52, .1), (.52, .16), (0, .18)], "RUST", 20, "y")
    bolts(m, [(1.2 + .48 * math.cos(TAU * k / 12), -R - .16, 1.0 + .48 * math.sin(TAU * k / 12)) for k in range(12)], .03, axis="y")
    return m


def cooling_tower():
    """A hyperbolic shell 58 m high on leaning legs, water stains down its sides, louvres at its foot."""
    m = Mesh()
    H, n = 58.0, (72, 48, 28, 16)[detail.LOD]
    rad = lambda z: 12.5 * math.sqrt(1 + ((z - 43) / 30.0) ** 2)
    rows = (20, 14, 8, 5)[detail.LOD]
    out = lambda u, v: (rad(5 + (H - 5) * v) * math.cos(TAU * u), rad(5 + (H - 5) * v) * math.sin(TAU * u), 5 + (H - 5) * v)
    m.grid(out, n, rows, "CONC")
    m.grid(lambda u, v: tuple(q * (.972 if i < 2 else 1) for i, q in enumerate(out(1 - u, v))), n, rows, "CONCDARK")
    if detail.LOD < 2:  # the seams of its climbing shutters
        for k in range(1, 20):
            z = 5 + (H - 5) * k / 20
            detail.ring(m, 0, 0, z, rad(z) + .0, .03, "CONCDARK", n, 4)
        for k in range(24):
            a = TAU * k / 24
            m.tube([(rad(z) * math.cos(a), rad(z) * math.sin(a), z) for z in [5 + (H - 5) * j / 14 for j in range(15)]], .05, "CONCDARK", 4)
    detail.turned(m, 0, 0, H, [(rad(H) * .97, 0), (rad(H) * .97, .2), (rad(H) + .35, .2), (rad(H) + .35, -.7), (rad(H), -1.0)], "CONC", n)
    detail.turned(m, 0, 0, 5, [(rad(5) * .97, 0), (rad(5) + .4, 0), (rad(5) + .4, .8), (rad(5), 1.0)], "CONC", n)
    for k in range(36):
        for s in (-1, 1):
            a, b = TAU * k / 36, TAU * (k + .5 * s) / 36
            m.tube([(rad(0) * 1.0 * math.cos(a), rad(0) * math.sin(a), 0), (rad(5) * math.cos(b), rad(5) * math.sin(b), 5.1)], .3, "CONC", 8)
    detail.turned(m, 0, 0, 0, [(rad(0) + 1.2, 0), (rad(0) + 1.2, .9), (rad(0) + .9, .95), (rad(0) + .9, .2)], "CONC", n)
    detail.turned(m, 0, 0, 0, [(rad(0) * .9, .3), (rad(0) * .9, 4.8), (rad(0) * .86, 4.8), (rad(0) * .86, .3)], "LOUVRE", 36)
    for k in range(8):
        a = TAU * k / 8
        detail.turned(m, (rad(H) + .3) * math.cos(a), (rad(H) + .3) * math.sin(a), H + .2, [(.14, 0), (.14, .14), (.1, .36), (0, .42)], "TAILLAMP", 10)
    flanged(m, [(rad(0) - 2, -2, 1.2), (rad(0) + 4.5, -2, 1.2), (rad(0) + 4.5, -2, -.1)], .7, "RUST", 2.2, 20)
    return m


def pipe_rack(kind):
    """Six metres of rack: two portals, eleven pipes that are not alike, cable trays, a valve, a drip."""
    r = random.Random(990 + kind)
    m = Mesh()
    for y in (-1.5, 1.5):
        detail.bevel_box(m, -.35, .35, y - .35, y + .35, 0, .35, "CONC", .04)
        m.box(-.13, .13, y - .13, y - .1, .35, 6.2, "RUST")
        m.box(-.13, .13, y + .1, y + .13, .35, 6.2, "RUST")
        m.box(-.02, .02, y - .1, y + .1, .35, 6.2, "RUST")
        bolts(m, [(a, y + b, .35) for a in (-.25, .25) for b in (-.25, .25)], .035)
    for z in (4.7, 6.1):
        m.box(-.11, .11, -1.9, 1.9, z - .22, z - .19, "RUST")
        m.box(-.11, .11, -1.9, 1.9, z - .03, z, "RUST")
        m.box(-.02, .02, -1.9, 1.9, z - .19, z - .03, "RUST")
    for s in (-1, 1):
        m.bar((0, s * 1.4, 3.8), (0, s * .7, 4.5), .05, "RUST")
    y = -1.65
    while y < 1.6:
        q = r.choice((.07, .1, .14, .2, .28))
        mat = r.choice(("PIPE", "RUST", "VN_GREY", "VN_COPPER", "VN_BONE", "PIPE"))
        z = 4.7 + q
        flanged(m, [(-3, y + q, z), (3, y + q, z)], q, mat, r.uniform(1.6, 2.8), 14)
        if kind and q == .14:
            flanged(m, [(1.2, y + q, z), (1.2, y + q, .8), (1.2, y - .6, .5)], q * .8, mat, 1.5, 12)
            detail.turned(m, 1.2, y + q - .14, 1.6, [(.02, -.0), (.02, .16), (.2, .17), (.2, .2), (0, .21)], "VN_REDPAINT", 16, "y")
        y += 2 * q + r.uniform(.06, .2)
    for a in (-1.6, .5):
        m.box(-3, 3, a, a + .7, 6.1, 6.12, "VN_STEEL")
        m.box(-3, 3, a, a + .02, 6.12, 6.24, "VN_STEEL")
        m.box(-3, 3, a + .68, a + .7, 6.12, 6.24, "VN_STEEL")
        for k in range((6, 4, 2, 0)[detail.LOD]):
            b = a + .1 + .1 * k
            m.tube([(-3, b, 6.16), (-1, b + .03, 6.17), (1, b - .02, 6.16), (3, b, 6.16)], .035, "CABLE", 5)
    return m


def cracker():
    """Three columns that boil oil apart, their platforms, ladders, lagging, vapour lines, and the drum they drain to."""
    m = Mesh()
    detail.bevel_box(m, -6.5, 6.5, -3.6, 3.6, 0, .35, "CONC", .06)
    for x, R, H in ((-4.2, 1.15, 27), (0, 1.5, 34), (4.4, .85, 22)):
        detail.turned(m, x, 0, .35, [(R + .35, 0), (R + .35, .2), (R + .05, .25), (R, 2.0), (R, H - 1), (R * .8, H - .3), (R * .35, H), (0, H + .05)], "ST_SHELL" if x else "VN_BONE", 28)
        for k in range(int(H / 2.2)):
            z = 2.4 + 2.2 * k
            detail.ring(m, x, 0, z, R + .01, .03, "VN_STEEL", 28, 5)
        for z in range(6, int(H) - 1, 6):  # a landing every six metres, turned a quarter each time
            side = (z // 6) % 2
            n = (18, 12, 8, 4)[detail.LOD]
            a0 = math.pi * (.95 + side * .3)
            p = lambda u, q: (x + (R + q) * math.cos(a0 + math.pi * 1.2 * u), (R + q) * math.sin(a0 + math.pi * 1.2 * u))
            m.grid(lambda u, v: (*p(u, .04 + 1.0 * v), z), n, 1, "VN_TREAD", smooth=False)
            m.grid(lambda u, v: (*p(1 - u, .04 + 1.0 * v), z - .06), n, 1, "RUST", smooth=False)
            if detail.LOD < 3:
                for h in (.55, 1.05):
                    m.tube([(*p(k / n, 1.04), z + h) for k in range(n + 1)], .022, "VN_GOLDPAINT", 5)
                for k in range(n + 1):
                    if k % 2 == 0:
                        m.bar((*p(k / n, 1.04), z), (*p(k / n, 1.04), z + 1.05), .02, "VN_GOLDPAINT")
                        m.bar((*p(k / n, .9), z - .06), (*p(k / n, .02), z - .8), .03, "RUST")
        ladder(m, x, -R - .25, .5, H - 2, True)
        flanged(m, [(x, 0, H + .2), (x, 0, H + 1.2), (x + R + .6, 1.0, H + 1.2), (x + R + .6, 1.0, 5.5), (x + R + .6, 2.6, 5.5)], .22, "PIPE", 3.0, 14)
    detail.turned(m, 0, 3.4, 5.6, [(0, 0), (.6, .05), (.95, .3), (1.0, .6), (1.0, 5.0), (.95, 5.3), (.6, 5.55), (0, 5.6)], "VN_BONE", 24, "y")
    for x in (-5.5, 5.5):
        for y in (-3, 3):
            m.box(x - .12, x + .12, y - .12, y + .12, .35, 5.2, "RUST")
    deck(m, -6, -2.2, 1.6, 3.4, 5.2)
    deck(m, 2.2, 6, 1.6, 3.4, 5.2)
    for k in range(5):
        flanged(m, [(-6.3 + k * .4, -3.2, .9 + .28 * k), (6.3, -3.2, .9 + .28 * k)], .06 + .025 * (k % 3), ("RUST", "PIPE", "VN_COPPER", "VN_GREY", "PIPE")[k], 2.2, 10)
    return m


def hopper():
    """An ore bunker on legs and the covered belt that feeds it."""
    m = Mesh()
    for x in (-2.6, 2.6):
        for y in (-2.6, 2.6):
            detail.bevel_box(m, x - .5, x + .5, y - .5, y + .5, 0, .4, "CONC", .05)
            m.box(x - .16, x + .16, y - .16, y + .16, .4, 12.6, "RUST")
        m.bar((x, -2.6, .6), (x, 2.6, 6.2), .07, "RUST")
        m.bar((x, 2.6, .6), (x, -2.6, 6.2), .07, "RUST")
    top, low = [(-2.8, -2.8), (2.8, -2.8), (2.8, 2.8), (-2.8, 2.8)], [(-.6, -.6), (.6, -.6), (.6, .6), (-.6, .6)]
    for k in range(4):
        a, b, c, d = low[k], low[(k + 1) % 4], top[(k + 1) % 4], top[k]
        m.face([(*a, 4.4), (*b, 4.4), (*c, 7.8), (*d, 7.8)], "RUST")
        m.face([(*d, 7.8), (*c, 7.8), (*c, 12.4), (*d, 12.4)], "SHEETBOX", (.45, .42, .36))
        for j in range(1, 6):
            t = j / 6
            p = [d[i] + (c[i] - d[i]) * t for i in (0, 1)]
            o = [p[i] * 1.03 for i in (0, 1)]
            m.bar((*o, 7.8), (*o, 12.4), .07, "RUST")
    m.box(-.7, .7, -.7, .7, 3.6, 4.5, "IRON", skip="+z")
    for z in (7.8, 10.1, 12.3):
        detail.bevel_box(m, -2.95, 2.95, -2.95, -2.75, z, z + .2, "VN_STEEL", .02)
        detail.bevel_box(m, -2.95, 2.95, 2.75, 2.95, z, z + .2, "VN_STEEL", .02)
    m.box(-2.7, 2.7, -2.7, 2.7, 11.6, 11.7, "VN_BALLAST")
    # The belt climbs from the ground 26 m away.
    L = 26.0
    at = lambda x, y, z: (2.4 + x * .905, y, 12.9 - x * .425 + z * .905)
    b = Mesh()
    b.box(0, L, -1.1, 1.1, 0, .12, "RUST")
    b.box(0, L, -.6, .6, .55, .6, "VN_OIL")
    for s in (-1, 1):
        ribbed(b, 0, L, 0, 0.01, s, "SHEET")
        n = (36, 24, 8, 3)[detail.LOD]
        for k in range(n):
            x0, x1 = L * k / n, L * (k + 1) / n
            if k % 7 != 3:
                b.box(x0, x1 - .03, s * 1.1 - .02, s * 1.1 + .02, .12, 2.1, "SHEET")
            b.box(x0 - .04, x0 + .04, s * 1.14 - .04, s * 1.14 + .04, 0, 2.15, "RUST")
    b.grid(lambda u, v: (L * u, -1.35 + 2.7 * v, 2.15 + .5 * math.sin(math.pi * v)), 6, 6, "SHEET")
    b.grid(lambda u, v: (L * u, 1.35 - 2.7 * v, 2.12 + .5 * math.sin(math.pi * v)), 6, 6, "SHEET")
    m.add(b, at)
    for x in (10, 18):
        z = 12.9 - (x - 2.4) * .47
        for s in (-1, 1):
            m.bar((x - .9, s * 1.6, 0), (x, s * 1.0, z), .12, "RUST")
            m.bar((x + .9, s * 1.6, 0), (x, s * 1.0, z), .12, "RUST")
    ladder(m, -2.3, -3.1, 0, 12.5)
    return m


def sunhouse():
    """The city's fusion hall: a domed drum 52 m across, ribs, the magnet ring outside it, stacks of heat exchangers, a gate."""
    m = Mesh()
    n = (72, 48, 28, 16)[detail.LOD]
    R = 22.0
    detail.turned(m, 0, 0, 0, [(27, 0), (27, 1.0), (26.6, 1.2), (R + .4, 1.2)], "CONC", n)
    ribs = 24
    for k in range(ribs):  # panels between the ribs, each cast by itself
        a, b = TAU * (k + .07) / ribs, TAU * (k + .93) / ribs
        for z0, z1, mat, q in ((1.2, 6.0, "CONC", 0), (6.4, 11.4, "VN_BONE", .12), (11.8, 17.0, "VN_BONE", .12)):
            s = (5, 4, 2, 1)[detail.LOD]
            m.grid(lambda u, v: ((R + q) * math.cos(a + (b - a) * u), (R + q) * math.sin(a + (b - a) * u), z0 + (z1 - z0) * v), s, 1, mat)
        c, s_ = math.cos(TAU * k / ribs), math.sin(TAU * k / ribs)
        turn = lambda x, y, z, c=c, s_=s_: (x * c - y * s_, x * s_ + y * c, z)
        p = Mesh()
        prof = [(R - .3, 1.2), (R + 2.6, 1.2), (R + 2.0, 8), (R + 1.0, 14), (R + .7, 17.6), (R - .3, 17.6)]
        for sgn in (-1, 1):
            q = [(x, sgn * .45, z) for x, z in prof]
            p.face(q if sgn < 0 else q[::-1], "HG_RENDER")
        for (xa, za), (xb, zb) in zip(prof, prof[1:]):
            p.face([(xa, -.45, za), (xa, .45, za), (xb, .45, zb), (xb, -.45, zb)], "HG_RENDER")
        if detail.LOD < 2:
            p.box(R + 1.05, R + 1.5, -.3, .3, 12.4, 12.9, "VN_DARKM")
            p.tube([(R + 2.75, 0, 1.2), (R + 2.2, 0, 7), (R + 1.1, 0, 14)], .06, "VN_COPPER", 6)
        m.add(p, turn)
    detail.turned(m, 0, 0, 0, [(R - .2, 1.2), (R - .2, 17.2)], "VN_DARKM", n)
    for z in (6.2, 11.6):
        detail.turned(m, 0, 0, z, [(R, -.2), (R + .5, -.2), (R + .5, .2), (R, .2)], "VN_STEEL", n)
    detail.turned(m, 0, 0, 0, [(R + 1.0, 17.0), (R + 1.0, 18.2), (R + .4, 18.6), (R - .6, 18.6)], "HG_RENDER", n)
    dome = [((R - .6) * math.cos(math.pi / 2 * k / 9), 18.6 + 9.5 * math.sin(math.pi / 2 * k / 9)) for k in range(9)] + [(2.2, 28.1)]
    detail.turned(m, 0, 0, 0, dome, "VN_BONE", n)
    if detail.LOD < 3:
        for k in range(ribs):
            a = TAU * k / ribs
            m.tube([(x * math.cos(a), x * math.sin(a), z + .04) for x, z in dome], .13, "VN_STEEL", 6)
        for k in (2, 4, 6, 8):
            detail.ring(m, 0, 0, dome[k][1] + .04, dome[k][0], .09, "VN_STEEL", n, 5)
    detail.turned(m, 0, 0, 28.0, [(2.4, 0), (2.4, 1.6), (2.8, 1.7), (2.8, 2.1), (1.2, 2.6), (.5, 6.5), (0, 6.6)], "VN_STEEL", 24)
    # The magnet ring: coils round a fat pipe, half sunk in the plinth.
    detail.ring(m, 0, 0, 2.4, 25.4, .85, "VN_COPPER", n, 12)
    for k in range(48):
        a = TAU * (k + .5) / 48
        c = (25.4 * math.cos(a), 25.4 * math.sin(a), 2.4)
        t = (-math.sin(a) * .28, math.cos(a) * .28)
        m.tube([(c[0] - t[0], c[1] - t[1], 2.4), (c[0] + t[0], c[1] + t[1], 2.4)], 1.08, "VN_DARKM", 16)
    # The gate, towards the street.
    detail.bevel_box(m, -6, 6, -28.5, -21, 0, 9.5, "HG_RENDER", .15)
    detail.bevel_box(m, -6.4, 6.4, -28.9, -21, 9.5, 10.3, "CONC", .08)
    m.box(-3.6, 3.6, -28.62, -28.5, 0, 6.4, "VN_DARKM")
    for x in (-1.75, 1.75):
        ribbed(m, x - 1.7, x + 1.7, .1, 6.2, -28.66, "VN_STEEL", .4, .06)
    for x in (-5.0, 5.0):
        glazing(m, x - .75, x + .75, 1.0, 5.6, -28.53, int(x) + 9, 1, transom=.5)
        lamp_head(m, x, -29.2, 6.6)
    detail.turned(m, 0, -28.5, 8.0, [(1.05, 0), (1.05, .1), (.85, .12), (.85, .05)], "VN_GOLD", 32, "y")
    for k in range(8):
        a = TAU * k / 8
        L = .72 if k % 2 == 0 else .42
        c, s = math.cos(a), math.sin(a)
        m.face([(0, -28.62, 8.0), (.13 * -s + .15 * c, -28.56, 8.0 + .13 * c + .15 * s), (L * c, -28.56, 8.0 + L * s), (.13 * s + .15 * c, -28.56, 8.0 - .13 * c + .15 * s)], "VN_GOLD")
    # Heat exchangers behind.
    for x in (-16, -8, 8, 16):
        y = 27.5 if abs(x) < 10 else 24.5
        detail.bevel_box(m, x - 3, x + 3, y - 2.2, y + 2.2, 0, 7.5, "HG_RENDER", .08)
        for k in range((20, 14, 5, 2)[detail.LOD]):
            z = 1 + 5.6 * k / (20, 14, 5, 2)[detail.LOD]
            m.box(x - 2.8, x + 2.8, y + 2.2, y + 2.26, z, z + .12, "VN_DARKM")
        for q in (-1.4, 1.4):
            detail.turned(m, x + q, y, 7.5, [(1.2, 0), (1.2, .7), (1.1, .7), (1.05, .2)], "VN_STEEL", 24)
        flanged(m, [(x, y - 2.2, 5), (x, y - 5.5, 5)], .5, "RUST", 1.6, 16)
    return m


def transformer():
    """A transformer in its bund: finned tank, insulators, busbars, a cabinet that hums."""
    m = Mesh()
    detail.bevel_box(m, -2.6, 2.6, -1.9, 1.9, 0, .25, "CONC", .05)
    for x0, x1, y0, y1 in ((-2.6, 2.6, -1.9, -1.75), (-2.6, 2.6, 1.75, 1.9), (-2.6, -2.45, -1.75, 1.75), (2.45, 2.6, -1.75, 1.75)):
        m.box(x0, x1, y0, y1, .25, .55, "CONC")
    m.box(-2.4, 2.4, -1.7, 1.7, .25, .27, "VN_BALLAST")
    detail.bevel_box(m, -1.3, 1.3, -.7, .7, .5, 2.6, "VN_GREY", .06)
    for s in (-1, 1):
        for k in range((13, 9, 4, 1)[detail.LOD]):
            x = -1.15 + 2.3 * k / max(1, (13, 9, 4, 1)[detail.LOD] - 1)
            detail.bevel_box(m, x - .03, x + .03, min(s * .78, s * 1.25), max(s * .78, s * 1.25), .8, 2.3, "VN_GREY", .01)
        for z in (.85, 2.2):
            m.tube([(-1.2, s * .8, z), (1.2, s * .8, z)], .06, "VN_GREY", 8)
    for k, x in enumerate((-.8, 0, .8)):
        p = [(.12, 0)] + [(q, .1 + .09 * j) for j in range(9) for q in ((.2, .11) if j % 2 == 0 else (.11, .2))][:18] + [(.05, 1.0), (.05, 1.3), (0, 1.32)]
        detail.turned(m, x, -.3, 2.6, sorted(p, key=lambda q: q[1]), "CERAMIC", 16)
        m.tube([(x, -.3, 3.85), (x, .4, 4.3), (x, 1.9, 4.5)], .025, "VN_COPPER", 6)
    detail.turned(m, .2, .35, 3.15, [(0, -.6), (.28, -.55), (.3, 0), (.28, .55), (0, .6)], "VN_BONE", 16, "y")
    detail.bevel_box(m, 1.65, 2.35, -1.2, -.5, .27, 1.9, "VN_GREY", .03)
    for z in (1.3, 1.45, 1.6):
        m.box(1.75, 2.25, -1.22, -1.2, z, z + .05, "VN_DARKM")
    for y in (1.6, ):
        for x in (-2.2, 2.2):
            m.box(x - .09, x + .09, y - .09, y + .09, .27, 5.2, "RUST")
        m.box(-2.4, 2.4, y - .09, y + .09, 5.0, 5.2, "RUST")
    return m


def fence(kind):
    """Six metres of wire mesh between concrete posts, bent wire on top; something always leans or grows on it."""
    r = random.Random(1010 + kind)
    m = Mesh()
    detail.bevel_box(m, -3, 3, -.12, .12, 0, .3, "CONC", .03)
    for x in (-3, 0):
        detail.bevel_box(m, x - .07 if x else -.07, x + .07, -.07, .07, .3, 2.6, "CONC", .015)
        m.bar((x + (.05 if x else 0), 0, 2.6), (x + (.05 if x else 0), -.42, 3.0), .03, "IRON")
    n = (46, 22, 8, 0)[detail.LOD]
    sag = lambda x: .08 * math.sin(x * 1.3 + kind) * kind
    for k in range(n):
        x = -3 + 6 * k / n
        w = 2.2
        for s in (-1, 1):
            a, b = x, x + s * w
            t = 1.0
            if b > 3:
                t = (3 - a) / (b - a)
            if b < -3:
                t = (-3 - a) / (b - a)
            if t > .02:
                m.bar((a, sag(a), .32), (a + (b - a) * t, sag(b), .32 + w * t), .005, "VN_STEEL")
    for z in (.36, 2.5):
        m.tube([(-3, 0, z), (0, sag(0), z), (3, 0, z)], .012, "VN_STEEL", 4)
    for q in (.33, .66, 1.0):
        m.tube([(-3, -.42 * q, 2.6 + .4 * q), (0, -.42 * q, 2.57 + .4 * q), (3, -.42 * q, 2.6 + .4 * q)], .008, "RUST", 4)
        if detail.LOD < 1:
            for k in range(28):
                x = -3 + 6 * (k + .5) / 28
                m.bar((x - .03, -.42 * q - .03, 2.57 + .4 * q), (x + .03, -.42 * q + .03, 2.63 + .4 * q), .004, "RUST")
    if kind:
        for k in range(9):
            trail(m, r, r.uniform(-2.8, 2.8), -.02, r.uniform(1.4, 2.5), r.uniform(.8, 1.6))
        panel(m, .6, 1.6, 1.2, 1.9, -.04, "VN_ENAMEL", True)
    return m


def yard_lamp():
    """A tall mast with four hooded floodlights, a ladder of pegs and a box at its foot."""
    m = Mesh()
    detail.bevel_box(m, -.5, .5, -.5, .5, 0, .5, "CONC", .05)
    detail.turned(m, 0, 0, .5, [(.24, 0), (.24, .06), (.16, .08), (.09, 12.3)], "VN_GREY", 12)
    bolts(m, [(.2 * math.cos(TAU * k / 6), .2 * math.sin(TAU * k / 6), .56) for k in range(6)], .025)
    detail.bevel_box(m, -.18, .18, -.34, -.14, 1.2, 1.9, "VN_GREY", .02)
    m.box(-1.3, 1.3, -.06, .06, 12.6, 12.75, "VN_STEEL")
    m.box(-.06, .06, -.8, .8, 12.75, 12.87, "VN_STEEL")
    for x, y in ((-1.1, 0), (1.1, 0), (0, -.7), (0, .7)):
        lamp_head(m, x, y, 12.42 if x else 12.55)
    if detail.LOD < 2:
        for k in range(28):
            s = -1 if k % 2 else 1
            m.bar((0, 0, 2.4 + .35 * k), (s * .28, 0, 2.4 + .35 * k), .012, "VN_STEEL")
    return m


def steel_heap(kind):
    """What the works put down outside: coils of strip in cradles, or billets and pipes on sleepers."""
    r = random.Random(1030 + kind)
    m = Mesh()
    if kind == 0:
        for i, x in enumerate((-1.9, -.1, 1.75)):
            R = r.uniform(.62, .8)
            for q in (-.45, .45):
                m.box(x + q - .12, x + q + .12, -.7, .7, 0, .16, "PLANKS")
            p = [(.28, -.55), (R, -.55), (R, .55), (.28, .55), (.28, -.55)]
            detail.turned(m, x, 0, R + .1, p, ("VN_STEEL", "RUST", "VN_GREY")[i], 32, "y")
            if detail.LOD < 2:
                for k in range(5):
                    hoop(m, x, -.555, R + .1, .34 + (R - .4) * k / 5, .008, "VN_DARKM", 28, 4)
                for a in range(4):
                    c, s = math.cos(a * TAU / 4 + .5), math.sin(a * TAU / 4 + .5)
                    m.bar((x + c * (R + .01), -.56, R + .1 + s * (R + .01)), (x + c * (R + .01), .56, R + .1 + s * (R + .01)), .012, "IRON")
    else:
        for x in (-2, 0, 2):
            m.box(x - .1, x + .1, -.9, .9, 0, .15, "PLANKS")
        for j in range(4):
            for k in range(7 - j):
                y = -.75 + .22 * k + .11 * j
                x = r.uniform(-.2, .2)
                if j < 2:
                    detail.bevel_box(m, -2.8 + x, 2.8 + x, y - .095, y + .095, .15 + .2 * j, .34 + .2 * j, "RUST", .015)
                else:
                    m.tube([(-2.6 + x, y, .25 + .2 * j), (2.6 + x, y, .25 + .2 * j)], .095, "IRON", 10)
        for x in (-1.4, 1.4):
            m.tube([(x, -.88, .15), (x, -.7, .95), (x, .2, .95), (x, .66, .15)], .012, "VN_STEEL", 4)
    return m


def lorry():
    """A flat-nosed works lorry: cab, tank or bed, six wheels, mirrors, grime."""
    m = Mesh()
    r = random.Random(1041)
    for x, w in ((-2.6, 1), (1.4, 1), (2.7, 1)):
        for s in (-1, 1):
            detail.turned(m, x, s * 1.05 + .17, .55, [(.0, .0), (.3, .02), (.34, .06), (.52, .04), (.55, .1), (.55, .28), (.52, .34), (.3, .3), (0, .3)], "AV_TYRE", 24, "y")
            detail.turned(m, x, s * 1.05 + (.19 if s > 0 else -.12), .55, [(.3, -.03), (.3, .0), (.12, .02), (0, .03)] if s < 0 else [(0, -.02), (.12, -.01), (.3, .02)], "VN_STEEL", 16, "y")
    m.box(-3.4, 3.6, -.5, .5, .72, .95, "VN_DARKM")
    detail.bevel_box(m, -3.7, -1.9, -1.2, 1.2, .8, 1.75, "AV_PAINT", .09)
    detail.bevel_box(m, -3.62, -1.95, -1.14, 1.14, 1.75, 2.85, "AV_PAINT", .12)
    m.box(-3.67, -3.6, -.98, .98, 1.85, 2.62, "AV_GLASS")
    for s in (-1, 1):
        y = s * 1.16
        m.box(-3.35, -2.2, min(y, y - s * .03), max(y, y - s * .03) + .002, 1.86, 2.6, "AV_GLASS")
        m.bar((-3.5, s * 1.15, 2.3), (-3.75, s * 1.42, 2.35), .02, "VN_DARKM")
        detail.bevel_box(m, -3.8, -3.72, s * 1.42 - .11, s * 1.42 + .11, 1.9, 2.35, "VN_DARKM", .02)
        m.box(-3.74, -3.69, s * .85 - .16, s * .85 + .16, .98, 1.16, "HEADLAMP")
        m.box(3.6, 3.64, s * .95 - .12, s * .95 + .12, .85, 1.0, "TAILLAMP")
        m.box(-1.6, 3.6, min(s * 1.2, s * 1.23), max(s * 1.2, s * 1.23), 1.1, 1.75, "SHEETBOX", (.3, .31, .3))
        for k in range(6):
            q = -1.5 + k
            m.box(q - .04, q + .04, min(s * 1.23, s * 1.27), max(s * 1.23, s * 1.27), 1.0, 1.78, "RUST")
    for k in range(5):
        m.box(-3.73, -3.7, -.6, .6, 1.02 + .09 * k, 1.06 + .09 * k, "VN_DARKM")
    detail.bevel_box(m, -3.85, -3.7, -1.2, 1.2, .55, .8, "VN_DARKM", .03)
    m.box(-1.7, 3.6, -1.2, 1.2, .95, 1.1, "PLANKS")
    m.box(-1.75, -1.68, -1.2, 1.2, 1.1, 2.1, "RUST")
    for k in range(9):
        x, y = -1.1 + (k % 5) * 1.0, -.55 if k < 5 else .5
        if k % 4 == 3:
            detail.turned(m, x, y, 1.1, [(.29, 0), (.3, .02), (.29, .3), (.3, .32), (.29, .6), (.3, .87), (.0, .85)], "RUST", 16)
        else:
            detail.bevel_box(m, x - .42, x + .42, y - .42, y + .42, 1.1, 1.1 + r.uniform(.5, 1.1), r.choice(("PLANKS", "SHEETBOX", "VN_SACK")), .03, PAINT[k % 8])
    detail.turned(m, -1.82, .9, 1.0, [(.06, 0), (.06, 2.1), (.05, 2.2)], "RUST", 10)
    return m


# ---- docks --------------------------------------------------------------------------------------------------------------

def one_box(m, r, x, y, z, long_, col, door=True):
    """A shipping box: ribbed sides, corner castings, doors with their bars, a dent."""
    a, b, lo, hi = x - long_ / 2, x + long_ / 2, z, z + 2.6
    for s in (-1, 1):
        part = Mesh()
        ribbed(part, -long_ / 2 + .1, long_ / 2 - .1, lo + .16, hi - .12, -1.17, "SHEETBOX", .28, .035, col)
        m.add(part, lambda px, py, pz, s=s: (x - s * px, y - s * py, pz) if s > 0 else (x + px, y + py, pz))
    m.box(a + .03, b - .03, y - 1.16, y + 1.16, hi - .07, hi - .03, "SHEETBOX", col)
    m.box(a + .03, b - .03, y - 1.16, y + 1.16, lo + .02, lo + .1, "VN_DARKM")
    for yy in (y - 1.2, y + 1.12):
        m.box(a, b, yy, yy + .08, lo + .02, lo + .16, "SHEETBOX", col)
        m.box(a, b, yy, yy + .08, hi - .12, hi - .02, "SHEETBOX", col)
    for xx in (a, b - .1):
        for yy in (y - 1.22, y + 1.12):
            m.box(xx, xx + .1, yy, yy + .1, lo, hi, "SHEETBOX", col)
            if detail.LOD < 2:
                for zz in (lo, hi - .13):
                    m.box(xx - .02, xx + .16, yy - .02, yy + .12, zz, zz + .13, "VN_STEEL")
    for e, s in ((a, -1), (b, 1)):
        m.box(min(e, e - s * .05), max(e, e - s * .05), y - 1.12, y + 1.12, lo + .12, hi - .1, "SHEETBOX", tuple(c * .92 for c in col))
        if s < 0 and door and detail.LOD < 2:
            m.box(e - .02, e, y - .015, y + .015, lo + .14, hi - .12, "VN_DARKM")
            for q in (-.85, -.3, .3, .85):
                m.bar((e - .04, y + q, lo + .1), (e - .04, y + q, hi - .1), .018, "VN_STEEL")
                m.box(e - .09, e - .02, y + q - .15, y + q + .03, lo + 1.05, lo + 1.12, "VN_STEEL")
            m.box(e - .012, e, y + .4, y + 1.0, lo + 1.5, lo + 2.0, "VN_PAPER")


def box_stack(kind):
    """Boxes as the carrier left them: two rows, up to four high, no two of one house side by side."""
    r = random.Random(1060 + kind)
    m = Mesh()
    last = -1
    for row, y in enumerate((-1.3, 1.3)):
        for z in range(((2, 3), (4, 3), (3, 1))[kind][row]):
            k = r.randrange(8)
            k = (k + 1) % 8 if k == last else k
            last = k
            t = r.uniform(.8, 1.15)
            one_box(m, r, r.uniform(-.06, .06), y + r.uniform(-.03, .03), 2.6 * z, 12.0, tuple(c * t for c in PAINT[k]))
    return m


def carrier():
    """A straddle carrier with a box between its legs: eight wheels, a cab under the frame, hoists, stairs."""
    m = Mesh()
    for s in (-1, 1):
        y = s * 2.0
        detail.bevel_box(m, -4.6, 4.6, y - .3, y + .3, 1.3, 1.9, "VN_GOLDPAINT", .05)
        for x in (-3.8, -1.3, 1.3, 3.8):
            detail.turned(m, x, y + .2, .75, [(0, 0), (.4, .0), (.45, .05), (.72, .03), (.75, .1), (.75, .32), (.7, .4), (.4, .38), (0, .38)], "AV_TYRE", 28, "y")
            m.box(x - .12, x + .12, y - .34, y - .22, .7, 1.35, "RUST")
        for x in (-4.0, 4.0):
            detail.bevel_box(m, x - .28, x + .28, y - .24, y + .24, 1.9, 9.4, "VN_GOLDPAINT", .04)
        detail.bevel_box(m, -4.9, 4.9, y - .3, y + .3, 9.4, 10.1, "VN_GOLDPAINT", .05)
        ladder(m, -4.35 if s < 0 else 4.35, y - .42, 1.0, 10.0)
    for x in (-4.0, 0, 4.0):
        detail.bevel_box(m, x - .25, x + .25, -1.75, 1.75, 9.5, 10.0, "VN_GOLDPAINT", .04)
    deck(m, -4.8, 4.8, -2.2, 2.2, 10.2)
    detail.bevel_box(m, -2.0, 1.2, -1.0, 1.0, 10.2, 11.7, "VN_GREY", .08)
    for k in range(8):
        m.box(-1.8, 1.0, -1.03, -1.0, 10.5 + .13 * k, 10.55 + .13 * k, "VN_DARKM")
    detail.bevel_box(m, -5.6, -4.4, -2.5, -1.1, 7.2, 9.3, "VN_ENAMEL", .08)
    m.box(-5.63, -5.6, -2.35, -1.25, 7.9, 9.1, "AV_GLASS")
    m.box(-5.45, -4.55, -2.53, -2.5, 7.9, 9.1, "AV_GLASS")
    one_box(m, random.Random(3), 0, 0, 1.6, 12.0 * .72, PAINT[1])
    detail.bevel_box(m, -4.3, 4.3, -1.1, 1.1, 4.5, 4.8, "VN_REDPAINT", .04)
    for x in (-3, 3):
        for y in (-.8, .8):
            m.bar((x, y, 4.8), (x, y, 9.5), .025, "IRON")
    return m


def customs():
    """A customs post: booth with real windows, a roof over the lane, a boom, a scale plate, the Concord's star."""
    m = Mesh()
    detail.bevel_box(m, -1.2, 1.2, -1.6, 1.6, 0, .25, "CONC", .04)
    detail.bevel_box(m, -1.0, 1.0, -1.3, 1.3, .25, 1.15, "HG_RENDER", .04)
    for x, y in ((-.95, -1.25), (.95, -1.25), (-.95, 1.25), (.95, 1.25)):
        m.box(x - .06, x + .06, y - .06, y + .06, 1.15, 2.6, "VN_DARKM")
    m.box(-.96, .96, -1.27, -1.24, 1.2, 2.55, "AV_GLASS")
    m.box(-.96, -.93, -1.2, 1.2, 1.2, 2.55, "AV_GLASS")
    m.box(.93, .96, -1.2, .2, 1.2, 2.55, "AV_GLASS")
    m.box(.93, .98, .3, 1.15, .27, 2.5, "VN_NAVY")
    m.box(-.96, .96, 1.24, 1.27, 1.15, 2.6, "HG_RENDER")
    m.box(-.8, .4, -1.1, -.6, 1.05, 1.1, "WOOD")
    detail.bevel_box(m, -.3, .1, -.95, -.9, 1.15, 1.45, "VN_DARKM", .01)
    detail.bevel_box(m, -5.4, 1.6, -2.2, 2.2, 4.1, 4.5, "VN_WHITE", .06)
    m.box(-5.45, 1.65, -2.26, 2.26, 4.28, 4.34, "VN_GOLD")
    m.box(-1.1, 1.1, -1.4, 1.4, 2.6, 2.8, "HG_RENDER")
    for x in (-5.0, 1.2):
        for y in (-1.8, 1.8):
            detail.turned(m, x, y, 0, [(.2, 0), (.2, .4), (.1, .45), (.1, 4.1)], "VN_STEEL", 14)
    for x in (-3.8, -1.8):
        lamp_head(m, x, 0, 4.08)
    detail.bevel_box(m, -1.75, -1.4, -2.0, -1.65, 0, 1.1, "VN_GREY", .03)
    for k in range(8):
        m.box(-5.2 + .45 * k, -4.75 + .45 * k, -1.88, -1.8, .95, 1.05, "VN_REDPAINT" if k % 2 else "VN_ENAMEL")
    m.box(-4.9, -2.0, -1.4, 1.6, 0, .04, "VN_TREAD")
    detail.turned(m, -1.9, -2.2, 4.3, [(.55, 0), (.55, .06), (.42, .07), (.42, .02)], "VN_GOLD", 28, "y")
    for k in range(8):
        a, L = TAU * k / 8 + math.pi / 2, .38 if k % 2 == 0 else .2
        c, s = math.cos(a), math.sin(a)
        m.face([(-1.9, -2.3, 4.3), (-1.9 - .06 * s + .07 * c, -2.24, 4.3 + .06 * c + .07 * s), (-1.9 + L * c, -2.24, 4.3 + L * s), (-1.9 + .06 * s + .07 * c, -2.24, 4.3 - .06 * c + .07 * s)], "VN_GOLD")
    return m


def reefer_rack():
    """The tower cooled boxes are plugged into: four landings, sockets, cables as thick as an arm."""
    m = Mesh()
    r = random.Random(1090)
    for x in (-5.6, -1.9, 1.9, 5.6):
        for y in (-.7, .7):
            m.box(x - .1, x + .1, y - .1, y + .1, 0, 9.0, "RUST")
    for z in (2.7, 5.3, 7.9):
        deck(m, -5.7, 5.7, -.75, .75, z, "-y-x+x")
        for k in range(6):
            x = -5 + 2 * k
            detail.bevel_box(m, x - .22, x + .22, .55, .72, z + .5, z + 1.1, "VN_GREY", .02)
            m.box(x - .12, x + .12, .53, .55, z + .6, z + .75, "VN_DARKM")
            if r.random() < .7:
                m.tube([(x, .5, z + .66), (x + .1, .3, z + .1), (x + .5, .1, z + .04), (x + .9, -.4, z + .05), (x + 1, -.8, z - .4)], .03, "CABLE", 6)
    for i, z in enumerate((0, 2.7, 5.3)):
        s = 1 if i % 2 else -1
        for k in range(12):
            t = k / 12
            m.box(s * (-1.6 + 3.2 * t) - .14, s * (-1.6 + 3.2 * t) + .14, .8, 1.5, z + 2.65 * t + .1, z + 2.65 * t + .13, "VN_TREAD")
        for y in (.78, 1.52):
            m.bar((s * -1.7, y, z + .05), (s * 1.6, y, z + 2.6), .05, "RUST")
            m.bar((s * -1.7, y, z + 1.05), (s * 1.6, y, z + 3.6), .02, "VN_GOLDPAINT")
    lamp_head(m, 0, -.6, 9.0)
    return m


PIECES = {
    "FU_FaceShed0": lambda: shed_wall(0), "FU_FaceShed1": lambda: shed_wall(1), "FU_FaceShed2": lambda: shed_wall(2),
    "FU_FaceDoor": shed_door, "FU_FaceBrick0": lambda: shed_brick(0), "FU_FaceBrick1": lambda: shed_brick(1),
    "FU_Edge0": lambda: shed_edge(0), "FU_Edge1": lambda: shed_edge(1), "FU_Saw": saw_roof,
    "FU_Chimney": chimney, "FU_Tank0": lambda: tank(0), "FU_Tank1": lambda: tank(1), "FU_Cooling": cooling_tower,
    "FU_Rack0": lambda: pipe_rack(0), "FU_Rack1": lambda: pipe_rack(1), "FU_Cracker": cracker, "FU_Hopper": hopper,
    "FU_Sunhouse": sunhouse, "FU_Transformer": transformer, "FU_Fence0": lambda: fence(0), "FU_Fence1": lambda: fence(1),
    "FU_Lamp": yard_lamp, "FU_Heap0": lambda: steel_heap(0), "FU_Heap1": lambda: steel_heap(1), "FU_Lorry": lorry,
    "DO_Stack0": lambda: box_stack(0), "DO_Stack1": lambda: box_stack(1), "DO_Stack2": lambda: box_stack(2),
    "DO_Carrier": carrier, "DO_Customs": customs, "DO_Reefer": reefer_rack,
}
