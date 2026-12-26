"""The imperial ship's outside: every kit piece as a function, and the rule that places them (`layout`).

Ship frame: x to port, y from the bow (0) to the engines (190), z up, z = 0 the lower edge of the hull's side. Measured from
sneed's picture with the people in the hangar at 1.8 m (tools/imperial/README.md). Hull pieces are the port half; the
starboard half is the same piece mirrored.
"""
import math

import guns
import ornaments as orn
from islib import R, S, T, Kit, basis
from mathutils import Vector

DW, DZ, EW, EZ, KW, KZ = 8.6, 12.5, 15.7, 8.7, 8.0, -6.5              # deck half width and height, edge, keel
GUN, HANGAR, RIB = 14.6, 16.4, 6.6                                     # lengths of the hull modules
Matrix_I = T()
WHITE = [("IS_Grey", .02)]
GREY = [("IS_White", .1)]
CH = lambda x: DZ + (x - DW) * (EZ - DZ) / (EW - DW)                   # noqa: E731  height on the sloped side


def quad(x0, z0, x1, z1, y0, y1):
    """Strip along the ship between two points of the section, facing out to port (z0 below z1) ."""
    return [(x0, y0, z0), (x0, y1, z0), (x1, y1, z1), (x1, y0, z1)]


def under(k, P, mat="IS_Dark"):
    k.add(P, [tuple(range(len(P)))], mat, .3)


def deck_strip(k, L, seed=0):
    """The dark deck (port half): walkway plates, a sunk trench with pipes, grates, a pale kerb."""
    under(k, [(0, 0, DZ - .5), (DW, 0, DZ - .5), (DW, L, DZ - .5), (0, L, DZ - .5)])
    k.plates([(0, 0, DZ - .25), (5.0, 0, DZ - .25), (5.0, L, DZ - .25), (0, L, DZ - .25)], "IS_Deck", (2.2, 4.8), t=(.12, .22), mats=[("IS_Dark", .25)], detail=.45)
    k.plates([(6.4, 0, DZ - .25), (DW, 0, DZ - .25), (DW, L, DZ - .25), (6.4, L, DZ - .25)], "IS_Grey", (1.6, 4.5), t=(.22, .3), detail=.3)
    for x, r in ((5.3, .12), (5.62, .16), (6.05, .1)):
        k.cyl((x, 0, DZ - .28), (x, L, DZ - .28), r, "IS_Steel", 8, ch=0)
    y = k.rng.uniform(.5, 2)
    while y < L - .5:
        k.box((5.7, y, DZ - .15), (1.5, .3, .3), "IS_Steel", .03)
        y += k.rng.uniform(1.6, 3)


def lower_hull(k, L, lamps=2):
    """Under the edge: grey plates sloping to the keel, machinery and lamps along the bottom."""
    under(k, quad(KW, KZ, EW, 0, 0, L))
    k.plates(quad(KW + .1, KZ + .08, EW, 0, 0, L), "IS_Grey", (2, 4.6), spread=.1, mats=[("IS_White", .04), ("IS_Dark", .1)])
    P = [(0, L, KZ), (KW, L, KZ), (KW, 0, KZ), (0, 0, KZ)]
    under(k, P)
    k.works([(0, L, KZ), (KW, L, KZ), (KW, 0, KZ), (0, 0, KZ)], .9, .8, lights=.12)
    k.bar((KW + .1, 0, KZ), (KW + .1, L, KZ), .5, .4, "IS_Steel", .08)


def slope(k, y0, y1, mat="IS_White", **kw):
    P = quad(EW, EZ, DW, DZ, y0, y1)
    under(k, [(x - .12, y, z - .2) for x, y, z in P])
    k.plates(P, mat, (2.4, 5.4), mats=WHITE, **kw)


def side(k, y0, y1, z0=0.0, z1=EZ, mat="IS_White", size=(2.2, 5)):
    P = quad(EW, z0, EW, z1, y0, y1)
    under(k, [(x - .15, y, z) for x, y, z in P])
    k.plates(P, mat, size, mats=WHITE)


def oct_side(y0, y1, z0, z1, c, x=EW):
    """Opening with its corners cut, on the ship's side, anticlockwise from outside."""
    return [(x, y0 + c, z0), (x, y1 - c, z0), (x, y1, z0 + c), (x, y1, z1 - c), (x, y1 - c, z1), (x, y0 + c, z1), (x, y0, z1 - c), (x, y0, z0 + c)]


def around(k, O, y0, y1, z0, z1, mat="IS_White"):
    """Side plates round an opening O (as from oct_side)."""
    ys, zs = [p[1] for p in O], [p[2] for p in O]
    a, b, c, d = min(ys), max(ys), min(zs), max(zs)
    for P in ((y0, a, z0, z1), (b, y1, z0, z1), (a, b, z0, c), (a, b, d, z1)):
        if P[1] - P[0] > .05 and P[3] - P[2] > .05:
            side(k, *P, mat, (1.8, 4.5))
    cc = O[0][1] - a
    if cc > .01:
        for (y, z), sy, sz in (((a, c), 1, 1), ((b, c), -1, 1), ((a, d), 1, -1), ((b, d), -1, -1)):
            tri = [(EW, y, z), (EW, y + sy * cc, z), (EW, y, z + sz * cc)]
            k.plate(tri if sy * sz > 0 else tri[::-1], .1, mat, .02)


# ------------------------------------------------------------------ hull modules (port half, y from 0)
def hull_gun():
    """Broadside bay: gold framed recess for two casemates, raised locker over the shoulder."""
    k, L = Kit("IS_HullGun"), GUN
    deck_strip(k, L)
    lower_hull(k, L)
    slope(k, 0, L)
    O = oct_side(1.0, 12.4, 1.3, 7.1, 1.3)
    around(k, O, 0, L, 0, EZ)
    k.ring([(x + .1, y, z) for x, y, z in O], .5, .42, "IS_Gold", .07)
    back = [(EW - 1.7, p[1], p[2]) for p in O]
    k.add(back, [tuple(range(8))], "IS_Dark", .3)
    for i in range(8):
        a, b = O[i], O[(i + 1) % 8]
        k.add([a, b, (EW - 1.7, *b[1:]), (EW - 1.7, *a[1:])], [(0, 3, 2, 1)], "IS_Dark", .35)
    with k.at(T(EW - 1.0, 6.7, 4.2)):
        k.box((0, 0, 0), (.6, .5, 5), "IS_Steel", .06)
    for z in (.5, 1.0):                                                                 # name band aft of the bay
        k.box((EW + .1, 13.5, 4.1 + z), (.14, 2.0, .34), "IS_Gold", .04)
    pts = [(x + dx, y, CH(x + dx) + h) for x, dx in ((DW - .8, 0), (EW + .35, 0)) for y in (9.4, 13.4) for h in (-.4, .75)]
    pts += [(EW + .35, y, EZ - 1.3) for y in (9.4, 13.4)]
    k.armour(pts, "IS_White", (2, 3.8), t=(.05, .09))
    return k


def hangar_room(k, y0, y1, x0, z0, z1, seed=0):
    """The hangar behind an opening: floor with lanes, leaning ribs, lit slots, machinery on the walls. Open towards +x."""
    X = EW - .4
    k.plates([(x0, y0, z0 - .02), (X, y0, z0 - .02), (X, y1, z0 - .02), (x0, y1, z0 - .02)], "IS_Floor", (2.2, 3.4), t=(.01, .02), gap=.05, ch=.008, detail=0, spread=.08)
    k.add([(x0, y0, z1), (X, y0, z1), (X, y1, z1), (x0, y1, z1)], [(3, 2, 1, 0)], "IS_Dark", .3)
    k.works([(x0, y1, z1), (X, y1, z1), (X, y0, z1), (x0, y0, z1)][::-1], .5, .5, lights=0) if False else None
    under(k, [(x0, y0, z0), (x0, y1, z0), (x0, y1, z1), (x0, y0, z1)])
    k.works([(x0, y0, z0), (x0, y1, z0), (x0, y1, z1), (x0, y0, z1)], .9, .9, ("IS_Dark", "IS_Grey", "IS_Steel"), .12)
    under(k, [(X, y0, z0), (x0, y0, z0), (x0, y0, z1), (X, y0, z1)])
    under(k, [(x0, y1, z0), (X, y1, z0), (X, y1, z1), (x0, y1, z1)])
    k.works([(X, y0, z0), (x0, y0, z0), (x0, y0, z1), (X, y0, z1)], .4, .7, ("IS_Dark", "IS_Grey"), .1)
    k.works([(x0, y1, z0), (X, y1, z0), (X, y1, z1), (x0, y1, z1)], .4, .7, ("IS_Dark", "IS_Grey"), .1)
    x = X - .7
    H = z1 - z0
    while x > x0 + 1:                                                                   # ribs with a knee, lamps on them
        for y, s in ((y0, 1), (y1, -1)):
            P = [(y, z0), (y + s * .75, z0), (y + s * .95, z0 + H * .55), (y + s * 1.9, z1 - .25), (y + s * 1.9, z1), (y, z1)]
            P = P if s > 0 else P[::-1]
            with k.at(T(x, 0, 0) @ R(90, 0, 90)):
                k.prism(P, -.3, .3, "IS_Grey", .06)
            k.box((x + .32, y + s * .72, z0 + H * .42), (.06, .16, .9), "IS_Lit", 0, .8)
            k.box((x, y + s * 1.95, z1 - .3), (.35, .5, .12), "IS_Lit", 0, .9)
        k.box((x, (y0 + y1) / 2, z1 - .2), (.5, y1 - y0 - 3.6, .4), "IS_Grey", .06)
        for i in range(3):
            k.box((x, y0 + (y1 - y0) * (i + 1) / 4, z1 - .43), (.18, 1.5, .06), "IS_Lit", 0, .9)
        x -= 2.6
    for y in (y0 + 2.4, y1 - 2.4):                                                      # lanes
        x = x0 + 1.4
        while x < X - 1:
            k.box((x + .35, y, z0 + .012), (.7, .14, .012), "IS_Mark", 0)
            x += 1.1


def hangar_trim(k, y0, y1, z0, z1, c):
    """Lintel board, corner scrolls and gold lip round a hangar mouth."""
    with k.at(T(EW + .1, (y0 + y1) / 2, z1 + .52) @ R(90, 0, 90)):
        orn.nameplate(k, y1 - y0 - 3.0, .62, 1)
    for y, s in ((y0 + .5, 1), (y1 - .5, -1)):
        k.bar((EW + .12, y - s * .55, z1 - c + .2), (EW + .12, y + s * (c - .1), z1 + .5), .2, .3, "IS_Gold", .04, (1, 0, 0))
    for y in (y0 - .3, y1 + .3):
        k.box((EW + .1, y, z0 + 1.9), (.18, .28, 3.2), "IS_Bronze", .05)


def ramp(k, y0, y1, z0, L=5.0):
    """Door folded down as a landing lip: ribbed deck, warning lines, hinge blocks, two stays."""
    k.box((EW + L / 2 + .15, (y0 + y1) / 2, z0 - .22), (L, y1 - y0, .3), "IS_Dark", .06)
    n = 5
    for i in range(n):
        a, b = y0 + (y1 - y0) * i / n, y0 + (y1 - y0) * (i + 1) / n
        for x in (EW + .9, EW + .9 + L * .42):
            k.box((x + L * .15 + .15, (a + b) / 2, z0 - .06), (L * .4, b - a - .1, .06), "IS_Deck", .02, k.rng.uniform(.42, .6))
    for x in (EW + .42, EW + L - .1):
        k.box((x, (y0 + y1) / 2, z0 - .02), (.42, y1 - y0 - .3, .03), "IS_Hazard", 0)
    for y in (y0 + .25, y1 - .25):
        k.box((EW + L / 2 + .15, y, z0 - .02), (L - .8, .36, .03), "IS_Hazard", 0)
        k.box((EW + L / 2, y + (.1 if y > y0 + 1 else -.1), z0 - .15), (L, .3, .42), "IS_Steel", .06)
    for i in range(9):                                                                  # ribs on the front lip
        k.box((EW + L + .2, y0 + (y1 - y0) * (i + .5) / 9, z0 - .22), (.16, .5, .34), "IS_Steel", .04)
    for y in (y0 + .25, y1 - .25):
        k.bar((EW + .1, y, z0 + 4.2), (EW + L - .5, y, z0 + .1), .13, .13, "IS_White", .03)
        k.box((EW + L - .5, y, z0 + .1), (.5, .3, .3), "IS_Steel", .05)
    for i in range(3):                                                                  # braces under it
        y = y0 + (y1 - y0) * (i + .5) / 3
        k.solid([(EW, y + s * .15, z0 - .35) for s in (-1, 1)] + [(EW, y + s * .15, z0 - 2.0) for s in (-1, 1)] + [(EW + L * .8, y + s * .15, z0 - .35) for s in (-1, 1)], "IS_Dark", .04)


def port_sensor(k, y, x=11.9):
    n = Vector((DZ - EZ, 0, EW - DW)).normalized()
    with k.at(basis((x, y, CH(x)), n, (0, 1, 0)) @ T(0, 0, .1)):
        k.prism([(-.75, -.85), (.75, -.85), (.75, .85), (-.75, .85)], -.1, .28, "IS_Dark", .06, None, [(-.62, -.72), (.62, -.72), (.62, .72), (-.62, .72)])
        k.lathe([(.48, .26), (.48, .5), (.4, .56), (.3, .56), (.27, .46), (.01, .46)], "IS_Steel", 18, None, None, False)
        k.lathe([(.27, .465), (.01, .52)], "IS_Glass", 14, None, None, False)


def hull_hangar():
    """Hangar bay: 13.4 m wide, 5.7 m high mouth, lowered lip, a room as deep as the half hull."""
    k, L = Kit("IS_HullHangar"), HANGAR
    y0, y1, z0, z1, c = 1.2, 14.8, 1.9, 7.6, 1.5
    deck_strip(k, L)
    lower_hull(k, L)
    slope(k, 0, L, detail=.15)
    O = [(EW, y0, z0), (EW, y1, z0), (EW, y1, z1 - c), (EW, y1 - c, z1), (EW, y0 + c, z1), (EW, y0, z1 - c)]
    for P in ((0, y0, 0, EZ), (y1, L, 0, EZ), (y0, y1, 0, z0), (y0, y1, z1, EZ)):
        side(k, *P, "IS_White", (1.8, 4.5))
    for tri in ([(EW, y0, z1), (EW, y0, z1 - c), (EW, y0 + c, z1)], [(EW, y1, z1 - c), (EW, y1, z1), (EW, y1 - c, z1)]):
        k.plate(tri, .12, "IS_White", .02)
        k.add([(EW - .4, *p[1:]) for p in tri], [(2, 1, 0)], "IS_Dark", .3)
    hangar_room(k, .6, L - .6, 2.4, z0, z1 + .3)
    for i in range(6):                                                                  # reveal of the opening
        a, b = O[i], O[(i + 1) % 6]
        k.add([(EW + .1, *a[1:]), (EW + .1, *b[1:]), (EW - .45, *b[1:]), (EW - .45, *a[1:])], [(0, 3, 2, 1)], "IS_Steel", .4)
    hangar_trim(k, y0, y1, z0, z1, c)
    ramp(k, y0 + .3, y1 - .3, z0)
    for y in (3.4, 14.0):
        port_sensor(k, y)
    n = Vector((DZ - EZ, 0, EW - DW)).normalized()
    with k.at(basis((12.0, 8.6, CH(12.0)), n, (0, 1, 0)) @ T(0, 0, .12)):                # outline of a loading hatch
        for sx in (-1, 1):
            for sy in (-1, 1):
                k.box((sx * 1.7, sy * 1.35, .05), (.9, .13, .12), "IS_White", .02, .36)
                k.box((sx * 2.1, sy * 1.0, .05), (.13, .8, .12), "IS_White", .02, .36)
        for s in (-1, 1):
            k.box((s * 1.4, 1.7, .06), (.5, .16, .16), "IS_Steel", .03)
    return k


def section(o, lift=0.0):
    """The hull's outline from the deck's edge round the side to the keel, o metres outside it."""
    return [(DW - 1.2, DZ + o), (DW + o * .35, DZ + o), (EW + o, EZ + o * .4), (EW + o, -o * .4), (KW + o * .5, KZ - o * .6), (KW - 1.0, KZ - o * .6)]


def belt(k, y0, y1, o, mat, ch=.12):
    """A hoop round the half hull: solid of the outline, o proud, y0..y1."""
    A, B = section(o), section(-.3)
    for i in range(len(A) - 1):
        k.solid([(x, y, z) for x, z in (A[i], A[i + 1], B[i], B[i + 1]) for y in (y0, y1)], mat, ch)


def hull_rib():
    """Armoured rib: dark belt standing 0.9 m proud, a light turret's seat on the shoulder, a relic on the side."""
    k, L = Kit("IS_HullRib"), RIB
    deck_strip(k, L)
    P = section(.05)
    for i in range(len(P) - 1):
        a, b = P[i], P[i + 1]
        k.add([(b[0], 0, b[1]), (b[0], L, b[1]), (a[0], L, a[1]), (a[0], 0, a[1])], [(0, 1, 2, 3)], "IS_Dark", .2)
    k.works([(0, L, KZ), (KW - .8, L, KZ), (KW - .8, 0, KZ), (0, 0, KZ)], .9, .8, lights=.1)
    o = 1.0
    y0, y1 = .55, L - .55
    belt(k, y0, y1, o, "IS_Grey", .22)
    Q = section(o)
    for i in (1, 2, 3):
        a, b = Q[i], Q[i + 1]
        d = Vector((b[0] - a[0], b[1] - a[1]))
        f = .5 / d.length
        a2, b2 = Vector(a) + d * f, Vector(b) - d * f
        k.plates([(b2.x, y0 + .45, b2.y), (b2.x, y1 - .45, b2.y), (a2.x, y1 - .45, a2.y), (a2.x, y0 + .45, a2.y)], "IS_Grey", (2.4, 5), t=(.06, .12), spread=.07, detail=.15)
    for y in (y0 + .25, y1 - .25):                                                      # rubbed bright steel edge lines
        for i in (1, 2):
            k.bar((Q[i][0], y, Q[i][1]), (Q[i + 1][0], y, Q[i + 1][1]), .16, .14, "IS_Steel", .03, (1, 0, 0))
    n = Vector((DZ - EZ, 0, EW - DW)).normalized()
    c = Vector((12.6, L / 2, CH(12.6))) + n * (o * .82)
    with k.at(basis(c, n, (0, 1, 0))):
        k.ring([(-2.0, -1.75, .05), (2.0, -1.75, .05), (2.0, 1.75, .05), (-2.0, 1.75, .05)], .3, .4, "IS_Gold", .06)
        k.plate([(-1.7, -1.5, .05), (1.7, -1.5, .05), (1.7, 1.5, .05), (-1.7, 1.5, .05)], .14, "IS_Dark", .03)
    with k.at(T(EW + o + .06, L / 2, 4.5) @ R(90, 0, 90)):
        orn.relic(k, 5.2)
    k.box((EW + o + .08, L / 2, .9), (.2, 1.5, .5), "IS_Dark", .04)
    return k


def hull_band():
    """Gold hoop that closes a run of ribs, 1 m long."""
    k = Kit("IS_HullBand")
    belt(k, 0, .42, .75, "IS_Gold", .08)
    belt(k, .42, .72, .5, "IS_Dark", .05)
    belt(k, .72, 1.0, .75, "IS_Gold", .06)
    return k


# ------------------------------------------------------------------ bow
def bow():
    """Bow, port half, 31.4 m: the great side shield, the sunk fore deck with tubes, the gun lip."""
    k, L = Kit("IS_Bow"), 31.4
    SX = lambda y: 9.1 + .2102 * y                                                       # noqa: E731
    F1, F0, TIP, RL, RE, RT = [Vector(p) for p in ((9.1, 0, 10.3), (9.1, 0, 5.0), (SX(13.2), 13.2, -3.6), (EW, L, 0), (EW, L, EZ), (8.4, L, 12.75))]
    low = [F0, TIP, RL, RE, F1]
    up = [F1, RE, RT]
    t = 1.5
    for poly in (low, up):                                                              # the slab the shield is made of
        n = basis((0, 0, 0), (poly[1] - poly[0]).cross(poly[2] - poly[0])).col[2].to_3d()
        n = n if n.x > 0 else -n
        k.solid([p for p in poly] + [p - n * t for p in poly], "IS_Dark", .06, .4)
        inner = [p - n * (t + .01) for p in poly][::-1]
        k.plates(inner, "IS_Grey", (2.2, 5), t=(.04, .1), detail=.35)
        k.plates(poly, "IS_Grey" if poly is low else "IS_White", (2.8, 6), spread=.11, mats=[("IS_White", .16)] if poly is low else WHITE)
    # the star's own plate in the middle
    lo = lambda y, z, o=0.0: Vector((SX(y) + o, y, z))                                  # noqa: E731
    C = [lo(14.6, .4, .06), lo(24.5, .4, .06), lo(24.5, 7.6, .06), lo(15.4, 7.6, .06), lo(12.8, 5.6, .06), lo(12.8, 1.4, .06)]
    k.plate(C, .34, "IS_Grey", .06, .6)
    n = Vector((1, -.2102, 0)).normalized()
    with k.at(basis(lo(19.3, 1.1, .4), n)):
        with k.at(T(0, 3.2, 0)):
            orn.orbit_star(k, 2.3, .16)
    # gold frame on each face, and the heavy triangle at its tip
    k.ring([p + n * .02 for p in low], .62, .5, "IS_Gold", .08)
    un = (RE - F1).cross(RT - F1).normalized()
    k.ring([p + un * .02 for p in up], .85, .5, "IS_Gold", .08)
    a, b, c = F1, F1.lerp(RE, .27), F1.lerp(RT, .29)
    k.plate([p + un * .12 for p in (a, b, c)], .42, "IS_Gold", .1)
    # scrollwork in the corners
    orn.dress_corner(k, low, 4, .62, 3.2, 5.6, 1.35)
    orn.dress_corner(k, low, 0, .62, 4.4, 0, 1.25)
    orn.dress_corner(k, low, 3, .62, 4.2, 6.6, 1.75)
    orn.dress_corner(k, up, 2, .85, 7.0, 5.6, 1.7)
    # lower chamfer behind the tip
    BL, KL = Vector((KW, L, KZ)), Vector((6.0, 13.4, KZ + 1.3))
    P = [KL, BL, RL, TIP]
    under(k, [p - Vector((.1, 0, -.1)) for p in P])
    k.plates([KL, BL, RL], "IS_Grey", (2, 4), mats=GREY)
    k.plates([KL, RL, TIP], "IS_Grey", (2, 4), mats=GREY)
    k.ring([KL + Vector((.3, 0, 0)), BL, RL], .4, .4, "IS_Gold", .06)
    F00, KC = Vector((0, 0.4, 4.6)), Vector((0, 13.4, KZ + 1.3))
    k.plates([F00, KC, KL, TIP, F0][::-1] if False else [KC, KL, F0 + Vector((0, .4, -.4)), F00], "IS_Dark", (1.6, 3.6), t=(.08, .2))
    k.plates([KL, TIP, F0 + Vector((0, .4, -.4))], "IS_Dark", (1.6, 3.6), t=(.05, .1))
    under(k, [KC, Vector((0, L, KZ)), BL, KL])
    k.works([(0, L, KZ), (KW, L, KZ), (KW - 1.5, 14, KZ + 1.2), (0, 14, KZ + 1.2)], .7, .6)
    k.bar((0, -.1, 5.0), (9.1, -.1, 5.0), .55, .6, "IS_Gold", .08)                       # lower lip
    # fore deck: rises in steps between the shield and the centre wedge
    k.solid([(3.2, .8, 5.2), (8.4, .8, 5.2), (3.2, 3.2, 5.2), (8.4, 3.2, 5.2), (3.2, 1.2, 6.8), (8.4, 1.2, 6.8), (3.2, 3.2, 6.8), (8.4, 3.2, 6.8)], "IS_Dark", .1)
    k.works([(3.3, .8, 5.2), (8.3, .8, 5.2), (8.3, 1.2, 6.8), (3.3, 1.2, 6.8)], .4, .8)
    steps = [(3.2, 6.6, 7.6), (6.6, 10.4, 9.2), (10.4, 13.6, 10.8)]
    for a, b, z in steps:
        w = 8.2
        k.solid([(x, y, h) for x in (3.0, w) for y in (a, b) for h in (4.8, z)], "IS_Dark", .1)
        k.plates([(3.1, a, z), (w, a, z), (w, b, z), (3.1, b, z)], "IS_Deck", (1.4, 2.8), t=(.05, .12), mats=[("IS_Dark", .3)], detail=.6)
        k.works([(3.1, a, z - 1.5), (w, a, z - 1.5), (w, a, z), (3.1, a, z)], .35, .9)
    for i in range(3):                                                                  # torpedo tubes lying on the slope
        with k.at(T(4.6 + i * .95, 5.2, 8.7) @ R(24, 0, 0)):
            k.cyl((0, -1.9, 0), (0, 2.3, 0), .46, "IS_Steel", 16, ch=.1)
            for y in (-1.5, -.2, 1.4):
                k.cyl((0, y, 0), (0, y + .22, 0), .52, "IS_Dark", 16, ch=.03)
            k.cyl((0, -1.95, 0), (0, -1.89, 0), .33, "IS_Dark", 14, ch=0)
    # centre wedge (port half)
    k.solid([(0, 1.5, 4.8), (3.0, 1.5, 4.8), (0, 1.5, 8.7), (3.0, 1.5, 8.7), (0, 12.6, 12.6), (3.0, 12.6, 12.6), (0, 15, 12.9), (2.6, 15, 12.9), (0, 15, 5), (3.0, 15, 5)], "IS_Grey", .08)
    A = [(0, 1.7, 8.79), (2.9, 1.7, 8.79), (2.9, 12.4, 12.55), (0, 12.4, 12.55)]
    k.plates(A, "IS_Grey", (2.4, 6), t=(.05, .1), detail=.2, spread=.06)
    k.box((2.75, 1.3, 6.9), (.6, .5, 4.3), "IS_Gold", .08)
    k.bar((2.75, 1.3, 9.0), (2.75, 3.0, 9.65), .6, .3, "IS_Gold", .06)
    k.works([(0, 1.5, 5), (2.5, 1.5, 5), (2.5, 1.5, 8.5), (0, 1.5, 8.5)], .5, 1.2)
    # deck behind it
    P = [(0, 13.4, DZ - .7), (8.1, 13.4, DZ - .7), (7.9, L, DZ), (0, L, DZ)]
    under(k, [(x, y, z - .3) for x, y, z in P])
    k.solid([(0, 13.4, 5), (8.2, 13.4, 5), (0, 13.4, DZ - .8), (8.2, 13.4, DZ - .8), (0, 14, 5), (8.2, 14, 5), (0, 14, DZ - .8), (8.2, 14, DZ - .8)], "IS_Dark", .08)
    k.plates(P, "IS_Deck", (2.2, 4.8), t=(.03, .14), mats=[("IS_Dark", .25)], detail=.5)
    k.bar((3.1, 13.4, DZ - .6), (8.2, 13.4, DZ - .6), .5, .4, "IS_Dark", .08)
    for y in (17, 21.5, 28.5):                                                          # grates and lockers
        k.box((5.6, y, DZ + .1), (1.7, 2.2, .3), "IS_Dark", .05)
        for i in range(9):
            k.box((5.0 + i * .16, y, DZ + .27), (.06, 1.9, .08), "IS_Steel", .01)
    k.box((2.3, 14.6, DZ + .35), (1.7, 1.0, .7), "IS_Bronze", .16)
    k.box((6.3, 25.0, DZ + .5), (1.0, 1.6, .8), "IS_Steel", .12)
    return k


def bow_star():
    """The small star on the wedge between the shields (sits on the centre line)."""
    k = Kit("IS_BowStar")
    with k.at(T(0, 1.45, .12)):
        orn.orbit_star(k, .95, .18)
    return k


def centre_plinth():
    """Block between the two main turrets: written boards on its front, fins down its sides, pipework on top."""
    k = Kit("IS_Plinth")
    P0 = [(-5.6, 0, 0), (5.6, 0, 0), (6.6, 9.5, 0), (-6.6, 9.5, 0), (-4.4, 2.6, 2.6), (4.4, 2.6, 2.6), (5.0, 9.5, 2.6), (-5.0, 9.5, 2.6)]
    k.armour(P0, "IS_Dark", (1.8, 3.6), t=(.05, .12), skip=lambda n, c: n.y < -.4, detail=.3)
    B = basis((0, 1.35, 1.35), (0, -2.6, 2.6))
    with k.at(B @ T(0, 0, .02)):
        for x, w in ((-3.4, 2.4), (0, 3.4), (3.4, 2.4)):
            with k.at(T(x, 0, .1)):
                orn.nameplate(k, w, 2.9, 4)
        for x in (-4.8, -1.95, 1.95, 4.8):
            k.box((x, 0, .1), (.28, 3.3, .36), "IS_Steel", .06)
    for s in (-1, 1):
        for i in range(4):
            y = 4.2 + i * 1.35
            k.solid([(s * a, y + d, z) for d in (-.13, .13) for a, z in ((4.6, 2.4), (5.4, 2.2), (7.3, 0), (5.5, 0))], "IS_Grey", .05)
    for i in range(4):
        k.cyl((-3.6, 4.0 + i * 1.1, 2.85), (3.6, 4.0 + i * 1.1, 2.85), .24, "IS_Bronze" if i % 2 else "IS_Steel", 10, ch=.02)
    for i in range(9):
        for y in (3.4, 8.3):
            k.lathe([(.34, 2.6), (.34, 2.95), (.22, 3.05), (.26, 3.2), (.01, 3.32)], "IS_Gold", 10, T(-3.8 + i * .95, y, 0), None, False)
    k.box((-1.6, 5.7, 3.1), (2.2, 2.0, .5), "IS_Bronze", .1)
    k.box((2.0, 6.2, 3.1), (1.8, 1.6, .4), "IS_Dark", .08)
    return k


def turret_base():
    """Raised octagon the second main turret stands on."""
    k = Kit("IS_TurretBase")
    O = lambda a, z: [(-a * .55, -a, z), (a * .55, -a, z), (a, -a * .5, z), (a, a * .6, z), (a * .7, a, z), (-a * .7, a, z), (-a, a * .6, z), (-a, -a * .5, z)]  # noqa: E731
    k.armour(O(7.2, 0) + O(6.3, 2.5), "IS_Grey", (2, 4.4), t=(.05, .12), detail=.3, face=lambda n, c: {"mat": "IS_Dark"} if n.z > .9 else None)
    for s in (-1, 1):
        k.box((s * 6.9, 0, 1.1), (.5, 3.4, .8), "IS_Dark", .1)
    return k


# ------------------------------------------------------------------ superstructure
def octo(w, y0, y1, c, z):
    return [(-w + c, y0, z), (w - c, y0, z), (w, y0 + c, z), (w, y1 - c, z), (w - c, y1, z), (-w + c, y1, z), (-w, y1 - c, z), (-w, y0 + c, z)]


def forecastle():
    """Long raised deck in front of the tower with its own turret, gold capped ribs and tanks. 23 m."""
    k = Kit("IS_Forecastle")
    lo = [(-5.2, 0, 0), (5.2, 0, 0), (8.4, 5.4, 0), (8.4, 23, 0), (-8.4, 23, 0), (-8.4, 5.4, 0)]
    hi = [(-4.4, 3.2, 5.6), (4.4, 3.2, 5.6), (7.7, 7.4, 5.6), (7.7, 23, 5.6), (-7.7, 23, 5.6), (-7.7, 7.4, 5.6)]
    k.armour(lo + hi, "IS_Grey", (2, 4.6), t=(.05, .12), detail=.25, spread=.1, skip=lambda n, c: n.y < -.9,
             face=lambda n, c: {"mat": "IS_Dark", "mats": [("IS_Deck", .5)]} if n.z > .9 else None)
    B = basis((0, 1.6, 2.8), (0, -5.6, 3.2))
    with k.at(B):
        for x in (-2.9, 0, 2.9):
            with k.at(T(x, 0, .12)):
                orn.nameplate(k, 1.9, 5.4, 7)
        for x in (-4.5, -1.45, 1.45, 4.5):
            k.box((x, 0, .15), (.62, 6.3, .5), "IS_Grey", .1)
    T5 = [(x * .97, y, 5.6) for x, y, _ in hi]
    k.rail([T5[5], T5[0], T5[1], T5[2], (7.5, 22, 5.6)])
    k.rail([T5[5], (-7.5, 22, 5.6)])
    for s in (-1, 1):
        m = S(s, 1, 1)
        with k.at(m):
            sl = lambda z: 8.4 - .7 * z / 5.6                                            # noqa: E731
            k.windows((sl(2.8) + .12, 8.2, 2.8), (sl(2.8) + .12, 11.0, 2.8), .5, 4, "IS_Gold")
            d = Vector((3.2, 5.4, 0)).normalized()
            p = Vector((6.3, 2.95, 3.3))
            k.windows(p - d * 1.5, p + d * 1.5, .55, 4, "IS_Gold", tilt=(-.1, .1, 1))
            for i in range(4):                                                          # ribs with gold caps
                y = 12.6 + i * 1.75
                k.solid([(a, y + e, z) for e in (-.42, .42) for a, z in ((7.4, 0), (9.6, 0), (9.4, 3.4), (8.6, 4.7), (7.4, 4.7))], "IS_Dark", .1)
                k.solid([(a, y + e, z) for e in (-.48, .48) for a, z in ((9.3, 2.9), (9.72, 2.9), (9.5, 3.6), (8.7, 4.95), (7.8, 4.95), (7.8, 4.6), (8.5, 4.6))], "IS_Gold", .07)
                k.box((9.7, y, .5), (.24, .96, 1.0), "IS_Gold", .06)
            for i in range(2):                                                          # brass tanks
                y = 19.8 + i * 1.9
                k.lathe([(.7, 0), (.86, .15), (.86, .5), (.78, .55), (.78, 1.5), (.88, 1.55), (.88, 1.85), (.78, 1.9), (.78, 3.0), (.88, 3.05), (.88, 3.4), (.7, 3.7), (.4, 4.2), (.01, 4.3)], "IS_Bronze", 18, T(9.0, y, .2), .6)
            k.box((8.35, 9.6, 1.2), (.3, 2.4, 1.2), "IS_Dark", .06)
            for i in range(5):                                                          # buttresses to the aft deck
                pass
    k.armour(octo(5.4, 5.4, 16.8, 2.4, 5.6) + octo(4.4, 6.4, 15.8, 2.2, 7.0), "IS_White", (1.8, 3.6), t=(.04, .1), detail=.15)
    k.armour([(x * 3.0, y, 5.6) for x in (-1, 1) for y in (17.4, 22.6)] + [(x * 2.3, y, 7.2) for x in (-1, 1) for y in (18.4, 22.6)], "IS_Grey", (1.4, 3), t=(.05, .1), detail=.5)
    k.box((0, 20.6, 7.5), (2.2, 2.2, .6), "IS_Dark", .1)
    k.box((1.2, 20, 8.0), (.6, .9, .7), "IS_Steel", .08)
    return k


def gallery(k, O, z, h=1.5, out=1.0, mat="IS_Gold", under_="IS_Grey"):
    """Gold roofed walkway round an octagon O (2D list): a skirt leaning out, a rail on it."""
    c = Vector((sum(p[0] for p in O) / len(O), sum(p[1] for p in O) / len(O)))
    A = [Vector((p[0], p[1])) for p in O]
    B = [p + (p - c).normalized() * out for p in A]
    n = len(A)
    for i in range(n):
        j = (i + 1) % n
        lo0, lo1, hi0, hi1 = A[i], A[j], B[i], B[j]
        P = [(*hi0, z), (*hi1, z), (*lo1, z + h), (*lo0, z + h)]
        under(k, P)
        k.plates([Vector(p) for p in P], mat, (2.5, 5), t=(.04, .06), gap=.03, detail=0, spread=.06)
        k.bar((*hi0, z), (*hi1, z), .18, .26, mat, .04)
        k.add([(*A[i], z - .5), (*A[j], z - .5), (*hi1, z - .1), (*hi0, z - .1)], [(0, 1, 2, 3)], under_, .45)
    k.rail([(*A[i % n], z + h) for i in range(n + 1)], 1.0, 1.6)


def fins(k, a, b, n, h, w=.28, out=1.6, mat="IS_Grey", cap=None):
    """n leaning buttresses along the wall foot from a to b (outside on the right hand of a->b)."""
    a, b = Vector(a), Vector(b)
    d = (b - a).normalized()
    o = d.cross(Vector((0, 0, 1)))
    for i in range(n):
        p = a.lerp(b, (i + .5) / n)
        k.solid([p + d * e + o * x + Vector((0, 0, z)) for e in (-w / 2, w / 2) for x, z in ((-.6, 0), (out, 0), (out * .8, h * .25), (.1, h), (-.6, h))], mat, .05)
        if cap:
            k.solid([p + d * e + o * x + Vector((0, 0, z)) for e in (-w * .7, w * .7) for x, z in ((out * .75, h * .3), (out * .95, h * .26), (.25, h * 1.02), (.0, h * 1.02))], cap, .04)


def tower_base():
    """Foot of the command tower: two octagon storeys with a gold gallery, narrow lit slots. y 0..20, stands on the deck."""
    k = Kit("IS_TowerBase")
    A = octo(8.4, 0, 20, 4.2, 0)
    k.armour(A + octo(7.8, .6, 19.4, 4.0, 4.6), "IS_Grey", (1.8, 4), t=(.05, .12), detail=.35, spread=.12)
    k.armour(octo(8.0, .4, 19.6, 4.0, 4.5) + octo(7.6, .8, 19.2, 3.9, 5.8), "IS_White", (2, 4.4), t=(.04, .08), detail=.1)
    gallery(k, [p[:2] for p in octo(7.0, 1.4, 18.6, 3.7, 0)], 5.6, 1.5, 1.35)
    k.armour(octo(6.6, 1.8, 18.2, 3.5, 5.6) + octo(6.0, 2.4, 17.6, 3.2, 9.2), "IS_Grey", (1.8, 3.6), t=(.05, .1), detail=.35, spread=.12)
    k.armour(octo(6.7, 1.7, 18.3, 3.4, 8.9) + octo(6.5, 1.9, 18.1, 3.3, 9.5), "IS_Grey", (2, 5), t=(.04, .08), detail=0)
    k.armour(octo(5.4, 3, 17, 2.9, 9.4) + octo(4.7, 3.8, 16.4, 2.6, 12.2), "IS_Grey", (1.6, 3.4), t=(.05, .1), detail=.35)
    for s in (-1, 1):
        with k.at(S(s, 1, 1)):
            for z, w0, y0, y1, n in ((2.9, 8.12, 5.0, 8.4, 4), (2.9, 8.12, 10.6, 12.4, 2), (7.4, 6.42, 6.2, 7.6, 1), (7.4, 6.42, 9.2, 10.6, 1), (7.4, 6.42, 12.2, 13.6, 1)):
                k.windows((w0, y0, z), (w0, y1, z), .42, n, "IS_Steel", fw=.07, gapk=.35)
            for z, o in ((3.0, 0), (7.4, 1.55)):                                        # on the slanted corner
                a, b = Vector((8.35 - 3.3 - o * .9, .95 + o, z)), Vector((8.35 - .95 - o * .95, 3.3 + o, z))
                k.windows(a.lerp(b, .15), a.lerp(b, .85), .42, 3 if o == 0 else 2, "IS_Steel", fw=.07, gapk=.35)
            fins(k, (8.2, 12.6, 0), (8.2, 16.2, 0), 4, 4.4, .24, 1.7)
            k.cyl((8.4, 9.4, 0), (8.4, 9.4, 1.9), .45, "IS_Steel", 12, ch=.1)
    for (a, za), (b, zb), mid in (((octo(8.5, -.1, 20.1, 4.2, 0), .1), (octo(7.92, .48, 19.52, 4.0, 0), 4.5), False), ((octo(6.7, 1.7, 18.3, 3.5, 0), 5.7), (octo(6.12, 2.28, 17.72, 3.2, 0), 9.0), False),
                                  ((octo(5.5, 2.9, 17.1, 2.9, 0), 9.6), (octo(4.82, 3.68, 16.52, 2.6, 0), 12.0), True)):
        k.dress([(x, y, za) for x, y, _ in a], [(x, y, zb) for x, y, _ in b], .8, mid)
    return k


def bridge():
    """The bridge: a flared octagon with wings, one band of tall lit panes under a gold roof. y 0..22, z 0 its underside."""
    k = Kit("IS_Bridge")
    P = [(-4.4, 0), (4.4, 0), (8.6, 4.2), (8.6, 9.4), (12.6, 9.4), (13.4, 10.6), (13.4, 17.4), (12.6, 18.6), (8.6, 18.6), (7.0, 21.5), (-7.0, 21.5), (-8.6, 18.6), (-12.6, 18.6), (-13.4, 17.4), (-13.4, 10.6), (-12.6, 9.4), (-8.6, 9.4), (-8.6, 4.2)]
    c = Vector((0, 11))
    sc = lambda f, w=0: [Vector((c.x + (x - c.x) * f * .87, c.y + (y - c.y) * f * .93)) for x, y in P]  # noqa: E731
    n = len(P)
    bands = [(.72, 0, "IS_Dark", None), (.955, 1.9, "IS_White", None), (1.0, 2.2, "IS_White", None), (1.0, 3.0, "win", None), (1.04, 4.45, "IS_Gold", None), (1.05, 4.65, "IS_Gold", None), (.95, 5.6, "end", None)]
    for (f0, z0, m, _), (f1, z1, _, _) in zip(bands, bands[1:]):
        A, B = sc(f0), sc(f1)
        for i in range(n):
            j = (i + 1) % n
            Q = [Vector((*A[i], z0)), Vector((*A[j], z0)), Vector((*B[j], z1)), Vector((*B[i], z1))]
            L = (Q[1] - Q[0]).length
            if m == "win":
                under(k, Q)
                num = max(1, round(L / 1.5))
                up = ((Q[3] + Q[2]) - (Q[0] + Q[1])).normalized()
                k.windows(Q[0] + up * .14, Q[1] + up * .14, 1.08, num, "IS_Bronze", .2, "IS_LitBig", .1, up, .2)
                continue
            under(k, Q)
            if L > .8:
                k.plates(Q, m, (2.0, 4.6), t=(.05, .1), detail=.1 if m == "IS_White" else 0, spread=.08)
        if m == "win":
            for i in range(n):                                                          # posts between the faces
                k.bar((*A[i], z0), (*B[i], z1), .3, .3, "IS_Bronze", .05, (0, 1, 0))
    for f, z, m in ((1.0, 2.95, "IS_Bronze"), (1.05, 4.55, "IS_Gold"), (.955, 5.6, "IS_Gold"), (.975, 2.05, "IS_Steel")):
        A = sc(f)
        for i in range(n):
            k.bar((*A[i], z), (*A[(i + 1) % n], z), .26, .3, m, .05)
    A = sc(.92)
    top = [(p.x, p.y, 5.55) for p in A]
    for Q in ([top[i] for i in (17, 0, 1, 2, 3, 8, 9, 10, 11, 16)],):
        k.plates(Q, "IS_Dark", (2, 4), t=(.05, .1), mats=[("IS_Deck", .5)], detail=.3)
    for s in (1, -1):
        Q = [(s * 6.6, 9.8, 5.55), (s * 10.1, 9.8, 5.55), (s * 10.7, 10.8, 5.55), (s * 10.7, 16.6, 5.55), (s * 10.1, 17.5, 5.55), (s * 6.6, 17.5, 5.55)]
        k.plates(Q if s > 0 else Q[::-1], "IS_Dark", (2, 3.5), t=(.05, .1), mats=[("IS_Deck", .5)], detail=.3)
    k.rail([(*p, 5.65) for p in [*A, A[0]]], 1.0, 1.5)
    with k.at(basis((0, .2, 4.8), (0, -1, .35))):                                      # crest over the front panes
        with k.at(T(0, .5, .16)):
            orn.orbit_star(k, 1.0, .18)
        for s in (-1, 1):
            with k.at(S(s, 1, 1)):
                for a in (10, 35, 60):
                    orn.leaf(k, (.8, -.2, .2), math.radians(a), 1.4, .5)
    k.dress([(*q, .1) for q in sc(.735)], [(*q, 1.8) for q in sc(.95)], .7, True)
    return k


def tower_top():
    """Two storeys above the bridge: stepped octagon and the look-out cabin with its radar mast. z 0 the bridge roof."""
    k = Kit("IS_TowerTop")
    k.armour(octo(5.6, 1.6, 17.6, 3.0, 0) + octo(4.6, 2.8, 16.8, 2.6, 2.7), "IS_White", (1.6, 3.4), t=(.05, .1), detail=.3, spread=.12, mats=[("IS_Grey", .05)])
    for s in (-1, 1):
        with k.at(S(s, 1, 1)):
            for y in (5.4, 8.6):
                k.windows((5.28, y, 1.2), (5.28, y + 1.4, 1.2), .5, 2, "IS_Gold", fw=.09)
            a, b = Vector((2.9, 2.0, 1.2)), Vector((4.75, 3.85, 1.2))
            k.windows(a, b, .5, 3, "IS_Gold", fw=.09)
            fins(k, (5.2, 11.2, 0), (5.2, 16.2, 0), 5, 2.9, .3, 1.0, "IS_Steel")
    k.windows((-1.5, 1.95, 1.2), (1.5, 1.95, 1.2), .5, 4, "IS_Gold", fw=.09)
    k.rail([(p[0], p[1], 2.7) for p in [*octo(4.5, 2.9, 16.7, 2.6, 0), octo(4.5, 2.9, 16.7, 2.6, 0)[0]]], 1.0, 1.5)
    k.armour(octo(3.2, 5.0, 13.5, 1.0, 2.6) + octo(2.5, 6.0, 13.0, .9, 5.4), "IS_Grey", (1.5, 3), t=(.05, .1), detail=.2)
    k.armour(octo(2.9, 5.5, 13.4, .9, 5.3) + octo(2.8, 5.7, 13.3, .9, 6.9), "IS_White", (1.6, 3), t=(.04, .08), detail=0)
    k.windows((-1.7, 5.45, 5.9), (1.7, 5.45, 5.9), .5, 5, "IS_Gold", fw=.08)
    for s in (-1, 1):
        with k.at(S(s, 1, 1)):
            k.windows((2.92, 6.9, 5.9), (2.92, 11.9, 5.9), .5, 7, "IS_Gold", fw=.08)
            fins(k, (2.9, 7, 2.8), (2.9, 12, 2.8), 5, 2.5, .22, .8)
    with k.at(T(0, 7.6, 6.9)):                                                          # radar pedestal
        k.lathe([(1.5, 0), (1.5, .3), (1.1, .5), (.9, 1.1), (1.5, 1.35), (1.5, 1.6), (.7, 1.9), (.6, 2.6), (.9, 2.75), (.9, 2.95), (.3, 3.05)], "IS_Grey", 12, None, .5)
    k.box((0, 12.2, 7.4), (2.4, 2.2, 1.2), "IS_White", .1)
    k.dress([(x, y, .1) for x, y, _ in octo(5.7, 1.5, 17.7, 3.0, 0)], [(x, y, 2.5) for x, y, _ in octo(4.72, 2.68, 16.92, 2.6, 0)], .7)
    k.dress([(x, y, 2.7) for x, y, _ in octo(3.3, 4.9, 13.6, 1.0, 0)], [(x, y, 5.2) for x, y, _ in octo(2.62, 5.88, 13.12, .9, 0)], .9, True)
    for x, y in ((-3.6, 4.6), (3.6, 4.6), (-3.6, 15.2), (3.6, 15.2), (-1.0, 13.4), (1.0, 13.6)):    # whip aerials and drums on the roofs
        z = 2.6 if abs(x) > 3 else 5.3
        k.cyl((x, y, z), (x, y, z + .5), .22, "IS_Steel", 10, ch=.04)
        k.cyl((x, y, z + .5), (x, y, z + k.rng.uniform(2.2, 4.2)), .03, "IS_Dark", 5, ch=0)
    return k


def radar():
    """Turning bar aerial, pivot at its foot."""
    k = Kit("IS_Radar")
    k.cyl((0, 0, 0), (0, 0, .5), .35, "IS_Steel", 12)
    k.box((0, 0, .75), (6.2, .55, .6), "IS_White", .08)
    k.box((0, -.32, .75), (5.9, .1, .42), "IS_Dark", .03)
    for x in (-2.4, -1.2, 0, 1.2, 2.4):
        k.box((x, .3, .75), (.14, .2, .64), "IS_Steel", .02)
    return k


def mast(name="IS_Mast", H=13.0):
    """Lattice foot, stepped tube, red tip lamp, two lesser aerials."""
    k = Kit(name)
    s = H / 13
    k.armour([(x * 1.0 * s, y * 1.0 * s, 0) for x in (-1, 1) for y in (-1, 1)] + [(x * .5 * s, y * .5 * s, 2.6 * s) for x in (-1, 1) for y in (-1, 1)], "IS_Grey", (1, 2), t=(.03, .06), detail=.2)
    k.lathe([(.42 * s, 2.5 * s), (.42 * s, 3.2 * s), (.3 * s, 3.3 * s), (.3 * s, 5 * s), (.36 * s, 5.05 * s), (.36 * s, 5.3 * s), (.2 * s, 5.4 * s), (.18 * s, 8 * s), (.23 * s, 8.05 * s), (.23 * s, 8.2 * s), (.1 * s, 8.3 * s), (.06, H - .2)], "IS_Steel", 10, None, .6)
    k.ball((0, 0, H - .1), .13, "IS_Red", 8)
    for a, h in ((.8, .6), (-.9, .5)):
        k.cyl((a * s, .7 * s, .3), (a * s, .7 * s, H * h), .07 * s + .02, "IS_Steel", 7, r2=.04, ch=0)
        k.cyl((a * s, .7 * s, .3), (a * s, .7 * s, H * h * .45), .16 * s, "IS_Steel", 8, ch=.02)
    for z in (3.6, 4.4, 6.4, 7.2):
        k.box((0, 0, z * s), (1.1 * s, .1, .1), "IS_Steel", .02)
    return k


def dome(name="IS_Dome", r=1.55, mat="IS_White"):
    """Radome: ball of panels on a foot."""
    k = Kit(name)
    k.lathe([(r * .7, 0), (r * .7, r * .2), (r * .5, r * .35), (r * .5, r * .5)], "IS_Steel", 18, None, .5)
    c = r * 1.3
    k.ball((0, 0, c), r, mat, 28, tone=.55)
    for a in (0, 60, 120):
        with k.at(T(0, 0, c) @ R(0, 0, a) @ R(90, 0, 0)):
            k.lathe([(r * 1.0, -.03), (r * 1.012, -.02), (r * 1.012, .02), (r * 1.0, .03)], "IS_Steel", 36, None, .45, False)
    for z in (-.5, 0, .5):
        q = r * math.sqrt(1 - z * z)
        k.lathe([(q, c + z * r - .03), (q + r * .012, c + z * r - .02), (q + r * .012, c + z * r + .02), (q, c + z * r + .03)], "IS_Steel", 36, None, .45, False)
    return k


def balcony():
    """Side platform of the tower (port half): gold skirted deck on an arched foot, two dark sensor balls. y 0..13."""
    k = Kit("IS_Balcony")
    P = [(6.0, 0), (12.0, 0), (14.2, 2.2), (14.2, 11), (12.4, 13), (6.0, 13)]
    k.armour([(x, y, 2.4) for x, y in P] + [(x, y, 4.4) for x, y in P], "IS_White", (2, 4), t=(.05, .1), detail=.2, skip=lambda n, c: n.z < -.5)
    k.armour([(x if x < 7 else x - 1.6, y + (.8 if y < 1 else 0), 0) for x, y in P] + [(x, y, 2.4) for x, y in P], "IS_Grey", (1.6, 3.4), t=(.05, .1), detail=.3)
    for a, b in zip(P, P[1:]):
        if a[0] > 6 or b[0] > 6.1:
            k.bar((*a, 4.4), (*b, 4.4), .3, .36, "IS_Gold", .06)
            k.bar((*a, 2.5), (*b, 2.5), .2, .24, "IS_Gold", .04)
    k.rail([(x, y, 4.5) for x, y in P], 1.0, 1.5)
    with k.at(T(14.35, 6.6, 3.45) @ R(90, 0, 90)):
        orn.nameplate(k, 5.4, 1.0, 1)
    for x, y, r in ((11.6, 3.6, 1.15), (11.2, 7.4, 1.3)):
        k.lathe([(r * .8, 4.4), (r * .8, 4.7)], "IS_Steel", 16)
        k.ball((x, y, 4.6 + r * .75), r, "IS_Steel", 22, tone=.4)
        k.lathe([(r * 1.0, -.08), (r * 1.05, -.05), (r * 1.05, .05), (r, .08)], "IS_Dark", 28, T(x, y, 4.6 + r * .75) @ R(18, 0, 0), None, False)
    fins(k, (13.0, 4, 0), (13.0, 12.6, 0), 6, 2.6, .28, 1.5)
    P2 = [(6.0, 2, 4.4), (10.0, 2.6, 4.4), (10.0, 20, 4.4), (6.0, 20, 4.4), (5.0, 3, 9.8), (7.0, 3.4, 9.8), (6.4, 20, 8.2), (5.0, 20, 8.2)]
    k.armour(P2, "IS_White", (1.8, 3.8), t=(.05, .11), detail=.4, mats=[("IS_Grey", .04)])
    with k.at(basis((9.0, 2.75, 6.6), (.75, -2.5, .95))):
        orn.nameplate(k, 1.7, 3.2, 5)
    k.armour([(x, y, z) for x in (6, 12.6) for y in (13, 19) for z in (0, 4)] + [(6, y, 5) for y in (13, 19)], "IS_Grey", (2, 4), t=(.05, .1), detail=.4)
    k.plates([(12.7, 13, 2.6), (12.7, 19, 2.6), (12.4, 19, 4.3), (12.4, 13, 4.3)], "IS_Gold", (2, 4), t=(.03, .05), detail=0)
    return k


def tower_ramp():
    """Sloping spine from the forecastle up to the bridge with a tall written board. y 0..9, rises 6.5 m."""
    k = Kit("IS_TowerRamp")
    k.armour([(x, 0, 0) for x in (-3.4, 3.4)] + [(x, 10, 0) for x in (-3.4, 3.4)] + [(x, 9, 6.4) for x in (-2.4, 2.4)] + [(x, 10, 6.4) for x in (-2.4, 2.4)] + [(x, 0, .6) for x in (-3.4, 3.4)], "IS_Grey", (1.8, 3.6), t=(.05, .1), detail=.3)
    B = basis((0, 4.5, 3.5), (0, -5.8, 9))
    with k.at(B @ T(0, 0, .12)):
        orn.nameplate(k, 2.7, 8.4, 8)
        for s in (-1, 1):
            k.box((s * 1.75, 0, .1), (.45, 9.4, .5), "IS_White", .08)
    return k


def aft_tower():
    """Back of the command tower running down to the engine spine. y 0..26."""
    k = Kit("IS_AftTower")
    k.armour([(-6.4, 0, 0), (6.4, 0, 0), (-6.4, 25, 0), (6.4, 25, 0), (-4.6, 0, 10.0), (4.6, 0, 10.0), (-4.8, 10, 9.4), (4.8, 10, 9.4), (-5.4, 25, 4.2), (5.4, 25, 4.2)], "IS_White", (2, 4.6), t=(.05, .12), detail=.4, mats=[("IS_Grey", .04)])
    for s in (-1, 1):
        with k.at(S(s, 1, 1)):
            fins(k, (5.9, 7.5, 1), (5.9, 11.5, 1), 2, 7, .4, 1.4, "IS_Grey")
            for i in range(3):
                k.windows((5.5 - .02 * i, 14 + i * 1.1, 4.4), (5.5, 14.7 + i * 1.1, 4.4), 1.0, 1, "IS_Gold", tilt=(-.18, 0, 1), fw=.1)
    return k


# ------------------------------------------------------------------ shoulders and stern
def shoulder():
    """Broad wedge beside the tower (port half), white on top with a gold edge, an open machinery bay in front. y 0..35."""
    k = Kit("IS_Shoulder")
    y = 98.3
    A1, A2, E, Rr, TR, TL = (11.5, 0, 12.4), (EW, 0, EZ), (27.3, 4.1, 8.5), (27.5, 23.2, 8.5), (15.7, 34.6, 11.6), (9, 33, 13.3)
    lowr = [(EW, 0, -.2), (27.3, 4.1, 2.2), (27.5, 23.2, 2.2), (15.7, 34.6, 2)]
    inner = [(8, 0, 12.6), (8, 0, -.2), (8, 34, 2), (9, 6, 13.2)]
    front = lambda n, c: n.y < -.8 and c.z < 7                                          # noqa: E731
    rear = lambda n, c: n.y > .3 and n.z < .5                                           # noqa: E731
    k.armour([A1, A2, E, Rr, TR, TL, *lowr, *inner], "IS_White", (2.6, 5.6), t=(.06, .14), detail=.3,
             skip=lambda n, c: front(n, c) or n.x < -.5, mats=WHITE,
             face=lambda n, c: {"mat": "IS_Grey", "size": (2, 4)} if n.z < -.2 or rear(n, c) else None)
    # front bay
    F = [Vector(p) for p in ((EW + .5, .18, .3), (27.2, 4.06, 2.4), (27.2, 4.06, 8.2), (EW + .5, .18, 8.4))]
    n = (F[1] - F[0]).cross(F[3] - F[0]).normalized()
    k.works([p + n * .05 for p in F], .8, 1.0, ("IS_Dark", "IS_Dark", "IS_Steel"), .1)
    d = (F[1] - F[0]).normalized()
    for i in range(9):                                                                  # upright slats over the left half
        p = F[0] + d * (.8 + i * .62)
        k.box(p + n * .95 + Vector((0, 0, 4.2)), (.24, .24, 7.2), "IS_Steel", .05, rot=(0, 0, 18))
    for i in range(5):
        p = F[0] + d * (7.2 + (i % 3) * 1.5) + Vector((0, 0, 3.4 + i * .75))
        k.box(p + n * 1.0, (.8, .1, .3), "IS_Lit", 0, .7, rot=(0, 0, 18))
    k.ring([p + n * .05 for p in F], .7, 1.3, "IS_Gold", .1)
    # gold edge along the outer and after rim
    for a, b in ((A2, E), (E, Rr), (Rr, TR)):
        a, b = Vector(a), Vector(b)
        k.bar(a + Vector((0, 0, .1)), b + Vector((0, 0, .1)), 1.0, .55, "IS_Gold", .09, (.25, 0, 1))
    k.bar(Vector(E) + Vector((.05, -.1, .1)), (27.35, 4.0, 2.1), .7, .7, "IS_Gold", .09, (0, 1, 0))
    k.bar((27.55, 23.3, 8.5), (27.55, 23.3, 2.1), .6, .6, "IS_Gold", .08, (0, 1, 0))
    # after face: machinery
    G = [Vector(p) for p in ((27.4, 23.5, 2.6), (16.2, 34.3, 2.6), (16.2, 34.3, 10.6), (27.4, 23.5, 7.9))]
    k.works(G, .8, .9)
    # outer side: lit slot and pipes
    k.works([(27.45, 5, 2.6), (27.5, 22.6, 2.6), (27.5, 22.6, 7.6), (27.45, 5, 7.6)], .7, .9, lights=.12)
    # keel between the two bulges
    under(k, [(0, 34, KZ), (8, 34, KZ), (8, 0, KZ), (0, 0, KZ)])
    k.works([(0, 34, KZ), (8, 34, KZ), (8, 0, KZ), (0, 0, KZ)], 1.0, .9, lights=.12)
    # underside bulge with lamps
    k.armour([(x, yy, z) for x, yy, z in ((7, -6, -6), (13.4, -4, -4), (7, 34, -6), (14.4, 30, -3.5), (7, 2, -8.8), (10, 3, -8.4), (7, 26, -8.8), (10, 25, -8.4), (EW, 2, .5), (22, 20, 2), (EW, 32, 1))], "IS_Grey", (2, 4.4), t=(.05, .12), detail=.4, mats=[("IS_White", .06), ("IS_Dark", .12)])
    for i in range(5):
        k.box((12.2, 3 + i * 5.2, -7.0), (.3, .7, .3), "IS_Cyan" if i % 2 else "IS_Lit", 0, .8, rot=(0, 40, 0))
    for i in range(4):
        k.solid([(a, 5 + i * 1.5 + e, z) for e in (-.3, .3) for a, z in ((16.5, 1), (18, 1), (13.8, -5.5), (12.2, -5.5))], "IS_Bronze", .08)
    return k


def light_seat():
    """Levels a light turret on the shoulder's slope."""
    k = Kit("IS_LightSeat")
    k.armour([(x * 2.1, y * 2.1, -1.2) for x in (-1, 1) for y in (-1, 1)] + [(x * 1.95, y * 1.95, .5) for x in (-1, 1) for y in (-1, 1)], "IS_White", (2, 4), t=(.04, .08), detail=.1)
    return k


def engine_block():
    """Main machinery (port half): five gold edged cooling plates, spine housing, collar for the big engine. y 0..42."""
    k = Kit("IS_EngineBlock")
    A = [(0, 0, 13.2), (11.6, 0, 13.0), (15.6, 0, 6.8), (15.6, 0, -.5), (8, 0, -6), (0, 0, -6)]
    B = [(x, 38 if x < 9 else 36, z) for x, _, z in A]
    k.armour([*A, *B], "IS_Dark", (2, 4.4), t=(.05, .12), detail=.4, skip=lambda n, c: n.x < -.5 or n.y < -.5, mats=[("IS_Grey", .35)])
    for i in range(6):                                                                  # cooling plates
        y = 4.6 + i * 3.7
        P = [(8.6, 14.9), (12.6, 14.9), (17.4, 7.6), (17.4, .6), (15.0, .6), (15.0, 6.6), (11.4, 12.4), (8.6, 12.4)]
        for a, b, c, d in ((0, 1, 6, 7), (1, 2, 5, 6), (2, 3, 4, 5)):
            Q = [P[a], P[b], P[c], P[d]]
            k.solid([(x, y + e, z) for x, z in Q for e in (-.62, .62)], "IS_Dark", .07, .55)
        for a, b in ((0, 1), (1, 2), (2, 3)):
            pa, pb = Vector((P[a][0], 0, P[a][1])), Vector((P[b][0], 0, P[b][1]))
            for e in (-.42, .42):
                k.bar(pa + Vector((.04, y + e, .06)), pb + Vector((.04, y + e, .06)), .34, .3, "IS_Gold", .05, Vector((pb.z - pa.z, 0, pa.x - pb.x)) * -1)
        if i < 5:
            for j in range(6):                                                          # coils between them
                t = j / 5
                q = Vector((12.0, 0, 13.4)).lerp(Vector((16.0, 0, 7.0)), t) if t < .75 else Vector((16.0, 0, 7 - (t - .75) * 16))
                k.cyl((q.x, y + .6, q.z), (q.x, y + 3.1, q.z), .3, "IS_Steel" if j % 2 else "IS_Bronze", 10, ch=.03)
    k.armour([(11.0, 27.6, 14.6), (16.4, 27.6, 8.4), (16.4, 27.6, 0), (11, 27.6, -4), (4, 27.6, 14.9), (11.0, 38, 14.6), (15.8, 38, 8.0), (15.8, 38, 0), (11, 38, -4), (4, 38, 14.9)], "IS_Grey", (2.2, 5), t=(.06, .14), detail=.3, mats=[("IS_White", .4)])
    # spine housing on the centre line
    k.armour([(0, 2, 13), (5.4, 2, 13), (0, 2, 16.4), (4.4, 2, 16.4), (0, 33, 13), (5.4, 33, 13), (0, 33, 15.6), (4.4, 33, 15.6)], "IS_White", (2.2, 5), t=(.05, .12), detail=.5, skip=lambda n, c: n.x < -.5, mats=[("IS_Grey", .2)])
    for i in range(9):
        k.solid([(a, 4.4 + i * 1.7 + e, z) for e in (-.3, .3) for a, z in ((5, 13), (7.6, 13), (7.4, 13.9), (5.6, 15.2), (4.6, 15.2))], "IS_Steel", .08)
    k.box((5.2, 27.5, 14.8), (1.0, 3.4, 3.4), "IS_Gold", .12)
    under(k, [(0, 0, 13.2), (15, 0, 8), (15, 0, -6), (0, 0, -6)][::1])
    return k


def engine(name="IS_EngineBig", r=6.6, L=13.0, petals=16):
    """Engine bell on +y from the origin: collar rings, overlapping petals, blue-white throat."""
    k = Kit(name)
    B = basis((0, 0, 0), (0, 1, 0))
    s = r / 6.6
    k.heat = lambda p: (p.y / L - .72) / .28 if p.y > .72 * L else 0                # the lip and throat glow
    k.lathe([(r * .9, 0), (r * .98, .3 * s), (r * .98, 1.9 * s), (r * .9, 2.1 * s), (r * .9, 2.7 * s), (r * 1.02, 2.9 * s), (r * 1.02, 3.6 * s), (r * .92, 3.8 * s), (r * .92, 5.0 * s)], "IS_Grey", 40, B, .5, False)
    for i in range(20):
        a = math.tau * i / 20
        with k.at(B @ R(0, 0, math.degrees(a)) @ T(r * 1.0, 0, 1.1 * s)):
            k.box((0, 0, 0), (.3 * s, .7 * s, 1.3 * s), "IS_Steel", .05)
    for i in range(petals):
        a = math.tau * i / petals
        w = math.tau * r / petals * .54
        for rr, z0, z1, m, q in ((1.03, 4.2, 8.6, "IS_Steel", 0), (.95, 8.2, L / s, "IS_Steel", .5)):
            with k.at(B @ R(0, 0, math.degrees(a + q * math.tau / petals))):
                ro, ri = r * rr, r * rr * .9
                k.solid([(ro, -w, z0 * s), (ro, w, z0 * s), (ri, -w * .86, z1 * s), (ri, w * .86, z1 * s), (ro - .35 * s, -w, z0 * s), (ro - .35 * s, w, z0 * s), (ri - .25 * s, -w * .86, z1 * s), (ri - .25 * s, w * .86, z1 * s)], m, .06, k.rng.uniform(.4, .62))
                k.box((ro + .03, 0, z0 * s + .8 * s), (.2 * s, w * .8, .9 * s), "IS_Dark", .05)
    k.lathe([(r * .78, L), (r * .8, L - .3), (r * .62, L * .55), (r * .4, L * .42)], "IS_Dark", 36, B @ S(1, 1, 1), .3, False)
    k.lathe([(r * .84, L * .5), (r * .82, L - .1), (r * .78, L), (r * .8, L - .3)], "IS_Dark", 36, B, .3, False)
    k.lathe([(r * .42, L * .44), (.01, L * .44)], "IS_Jet", 36, B, .5, False)
    for i in range(24):
        a = math.tau * i / 24
        with k.at(B @ R(0, 0, math.degrees(a))):
            k.bar((r * .43, 0, L * .43), (r * .76, 0, L * .93), .12 * s, .2 * s, "IS_JetRim" if i % 2 else "IS_Steel", .02)
    return k


def pod():
    """Outrigger pod (port): white side shield with the sun medallion, exposed pipework, armoured engine shell. y 0..44."""
    k = Kit("IS_Pod")
    # core
    k.armour([(x, y, z) for x in (19.5, 25.6) for y in (0, 40) for z in (-4.6, 2.6)] + [(x, y, z) for x in (20.5, 24.4) for y in (2, 40) for z in (-6.0, 4.0)], "IS_Dark", (1.6, 3.8), t=(.05, .14), detail=.5)
    k.works([(25.7, 14, -4.2), (25.7, 40, -4.2), (25.7, 40, 2.4), (25.7, 14, 2.4)], .9, 1.1, lights=.03)
    for i, z in enumerate((-2.6, -1.7, -.6, .5)):                                       # long feed pipes
        k.tube([(26.6, 12, z), (26.8, 20, z), (26.8, 26 + i, z), (26.2, 28 + i, z + .3), (26.2, 36, z + .3)], .34 - .03 * i, "IS_Steel" if i % 2 else "IS_Bronze", 10)
        for y in (15, 19.5, 24):
            k.cyl((26.8, y, z), (26.8, y + .5, z), .46, "IS_Dark", 12, ch=.05)
    # front side shield
    P = [(27.0, .6, -5.6), (27.0, 13.8, -5.6), (27.0, 13.8, 3.6), (27.0, .6, 3.6)]
    k.solid([(x, y, z) for x in (25.8, 27.0) for y in (.6, 13.8) for z in (-5.6, 3.6)], "IS_Dark", .08)
    k.plates(P, "IS_White", (2.0, 4.4), t=(.08, .18), mats=WHITE, detail=.3)
    k.box((27.2, 1.4, -1), (.3, .3, 7.5), "IS_Steel", .06)
    with k.at(T(27.2, 15.0, -1.3) @ R(90, 0, 90)):
        k.lathe([(3.3, -.3), (3.3, .1), (3.1, .2), (2.9, .2)], "IS_Bronze", 36, None, .5)
        with k.at(T(0, 0, .15)):
            orn.medallion(k, 3.0)
    for z in (-2.2, -1.3, -.4):                                                         # gold name bars beside it
        k.box((27.25, 9.7, z), (.26, 5.0, .62), "IS_Gold", .06)
    k.box((27.35, 9.3, -1.3), (.26, 1.1, 3.0), "IS_Gold", .08)
    # shells over and under the engine
    for z0, z1, x1 in ((2.6, 7.4, 24.4), (-6.0, -8.6, 24.8)):
        s = 1 if z1 > 0 else -1
        k.armour([(x, y, z) for x, z in ((19, z0), (26.9, z0), (26.9, z0 - s * .8), (x1, z1), (19.5, z1)) for y in (16.5, 40)], "IS_White", (2.4, 5), t=(.08, .16), detail=.25, mats=WHITE)
        k.solid([(x, y, z) for x, z in ((19, z0), (27.15, z0), (27.15, z0 - s * .9), (x1 + .1, z1 + s * .25), (19.5, z1 + s * .25)) for y in (39.4, 41.0)], "IS_Gold", .1)
    k.works([(24, 1, 4.0), (24, 16, 4.0), (20.4, 16, 4.0), (20.4, 1, 4.0)], .8, 1)
    # pylons to the hull
    for y in (5.5, 21, 33):
        k.armour([(x, y + e, z) for x, z in ((13, 5.2), (13, .6), (20.6, 1.6), (20.6, -3)) for e in (-1.6, 1.6)], "IS_Dark", (1.6, 3), t=(.05, .12), detail=.4, mats=[("IS_Grey", .4)])
        k.cyl((13, y - 2.3, 2.5), (20.6, y - 2.3, 0), .4, "IS_Steel", 12)
        k.cyl((13, y + 2.3, 2.5), (20.6, y + 2.3, 0), .3, "IS_Bronze", 12)
    # gun cradle in front
    k.armour([(x, y, z) for x in (24.5, 29.4) for y in (-3.4, 1.0) for z in (-1.4, 5.0)], "IS_Grey", (1.4, 2.8), t=(.05, .1), detail=.6, mats=[("IS_Dark", .4)])
    return k


def solar():
    """One pair of solar wings on a knuckle. Origin at the hinge, wings rise along +z, face -y."""
    k = Kit("IS_SolarPair")
    H, W = 9.6, 7.3
    for s in (-1, 1):
        x = s * (W / 2 + .25)
        k.box((x, 0, H / 2 + 1.0), (W, .3, H), "IS_White", .06)
        f = .34
        A = [(x - W / 2 + f, -.16, 1.0 + f), (x + W / 2 - f, -.16, 1.0 + f), (x + W / 2 - f, -.16, H + 1.0 - f), (x - W / 2 + f, -.16, H + 1.0 - f)]
        k.add(A, [(0, 1, 2, 3)], "IS_Solar", .5)
        k.add([(p[0], .16, p[2]) for p in A][::-1], [(0, 1, 2, 3)], "IS_Solar", .4)
        for i in range(1, 6):
            k.box((x, -.17, 1.0 + H * i / 6), (W - .5, .07, .08), "IS_Steel", .01)
            k.box((x, .2, 1.0 + H * i / 6), (W - .5, .1, .1), "IS_Steel", .03)
        for i in (1, 2):
            k.box((x - W / 2 + W * i / 3, -.17, 1.0 + H / 2), (.08, .07, H - .5), "IS_Steel", .01)
        k.box((s * 1.6, .1, .9), (1.0, .5, 1.1), "IS_Steel", .1)
        k.bar((s * 1.6, .1, .8), (0, .3, -.8), .5, .5, "IS_White", .08)
    k.cyl((-1.9, .1, .5), (1.9, .1, .5), .28, "IS_Steel", 14)
    k.ball((0, .3, -.9), .62, "IS_Steel", 14)
    k.bar((0, .35, 0), (0, .35, H * .55), .36, .36, "IS_Steel", .05, (0, 1, 0))
    return k


def keel_fin():
    """Blade under the shoulder: 9 m chord at the root, 7 m deep, hangs from z = 0."""
    k = Kit("IS_KeelFin")
    k.armour([(x, y, z) for x, y0, y1, z in ((.8, 0, 9.5, 1.5), (.8, 0, 9.2, 0), (.3, .4, 5.6, -7.2)) for x in (-x, x) for y in (y0, y1)], "IS_White", (2, 4.4), t=(.05, .1), mats=WHITE, detail=.15)
    k.box((0, 2.6, -7.3), (.7, 4.6, .3), "IS_Steel", .06)
    return k


def keel_tower():
    """Hanging tower under the middle: a stepped pale wedge with aerials below. z = 0 its root."""
    k = Kit("IS_KeelTower")
    k.armour([(x, y, z) for w, y0, y1, z in ((4.2, 0, 21, 0), (3.6, .8, 20, -3)) for x in (-w, w) for y in (y0, y1)], "IS_Dark", (2, 4), t=(.05, .14), detail=.5)
    k.armour([(x, y, z) for w, y0, y1, z in ((2.8, 3, 17.6, -3), (2.3, 3.6, 15.4, -8)) for x in (-w, w) for y in (y0, y1)], "IS_White", (2, 4.4), t=(.05, .12), mats=[("IS_Grey", .04)], detail=.3)
    k.armour([(x, y, z) for w, y0, y1, z in ((1.8, 4.0, 13.0, -8), (.8, 4.8, 8.4, -17.5)) for x in (-w, w) for y in (y0, y1)], "IS_White", (2, 4.4), t=(.05, .12), mats=WHITE, detail=.2)
    for i in range(4):
        for s in (-1, 1):
            k.box((s * 2.8, 5 + i * 3.2, -4.6), (.4, 1.2, .3), "IS_Lit" if i % 2 else "IS_Cyan", 0, .7)
    for x, y, L in ((0, 5, 5.5), (.5, 6.4, 3.6), (-.4, 7.4, 3.0)):
        k.cyl((x, y, -17.3), (x, y, -17.3 - L), .12, "IS_Steel", 8, r2=.05, ch=0)
    k.ball((0, 5, -22.9), .14, "IS_Red", 8)
    k.works([(4.1, 1, -2.8), (4.1, 20, -2.8), (4.1, 20, -.2), (4.1, 1, -.2)], .5, 1, lights=.15)
    return k


def gantry():
    """Deck house for the long guns on the starboard shoulder. y 0..14."""
    k = Kit("IS_Gantry")
    k.armour([(x * 2.6, y, z) for x in (-1, 1) for y, z in ((0, 0), (14, 0), (1.6, 4.6), (14, 5.4))], "IS_Grey", (1.6, 3.4), t=(.05, .12), detail=.6, mats=[("IS_White", .3)])
    for s in (-1, 1):
        k.box((s * 1.4, 8, 5.6), (.8, 9, .6), "IS_Dark", .1)
    fins(k, (2.6, 5, 0), (2.6, 13, 0), 5, 4.4, .3, 1.2)
    return k


def fighter():
    """Two seat interceptor 12.5 m long, nose at -y, wings drooping. Simple for now."""
    k = Kit("IS_Fighter")
    m = "IS_Grey"
    k.armour([(x * .55, -6.2, z) for x in (-1, 1) for z in (-.35, .1)] + [(x * 1.25, -2.4, z) for x in (-1, 1) for z in (-.75, .45)] + [(x * 1.35, 3.6, z) for x in (-1, 1) for z in (-.75, .75)], m, (1.0, 2.4), t=(.02, .05), ch=.012, detail=.3, mats=[("IS_White", .4)])
    C = [(-.62, -3.9, .28), (.62, -3.9, .28), (-.85, -.9, .6), (.85, -.9, .6), (-.36, -2.7, 1.22), (.36, -2.7, 1.22), (-.45, -1.2, 1.32), (.45, -1.2, 1.32)]
    for P, n in k.solid(C, "IS_Glass", .02):
        if n.z > -.3:
            k.ring(P, .09, .05, m, .015)
    k.armour([(x * .7, -1.0, z) for x in (-1, 1) for z in (.5, 1.3)] + [(x * .55, 4.4, z) for x in (-1, 1) for z in (.5, 1.0)], m, (1, 2), t=(.02, .05), detail=.3)
    for s in (-1, 1):
        with k.at(S(s, 1, 1)):
            k.lathe([(.62, -1.6), (.78, -1.4), (.8, 1.2), (.72, 1.3), (.72, 1.7), (.8, 1.8), (.76, 3.8), (.6, 4.5), (.52, 5.2)], "IS_Grey", 18, basis((1.95, 0, .1), (0, 1, 0)), .55, False)
            k.lathe([(.62, -1.6), (.5, -1.55), (.42, -.8), (.01, -.8)], "IS_Dark", 18, basis((1.95, 0, .1), (0, 1, 0)), .4, False)
            k.lathe([(.52, 5.2), (.44, 5.1), (.36, 4.6), (.01, 4.6)], "IS_Jet", 16, basis((1.95, 0, .1), (0, 1, 0)), .5, False)
            for y in (-.9, 2.4):
                k.box((1.95, y, .85), (.7, .5, .2), "IS_Steel", .04)
            W = [(2.4, -.6, .12), (2.4, 3.4, .12), (5.9, 4.6, -1.3), (5.9, 3.0, -1.3)]
            k.solid([(x, y, z + d) for x, y, z in W for d in (-.13, .1)], "IS_Dark", .03)
            k.plates([(x, y, z + .1) for x, y, z in (W[0], W[3], W[2], W[1])], "IS_White", (1.1, 2.2), t=(.02, .04), ch=.01, mats=[("IS_Grey", .05)], detail=.1)
            k.plates([(x, y, z - .13) for x, y, z in W], "IS_Grey", (1.1, 2.2), t=(.02, .04), ch=.01, detail=.1)
            k.cyl((5.95, 2.2, -1.32), (5.95, 4.8, -1.32), .09, "IS_Steel", 8)
            k.cyl((3.6, .4, -.62), (3.6, -2.2, -.62), .08, "IS_Steel", 8)
            k.box((3.6, .9, -.6), (.3, 1.5, .3), "IS_Dark", .05)
    k.solid([(x, y, z) for x in (-.12, .12) for y, z in ((1.2, 1.0), (4.6, 1.0), (4.9, 3.5), (3.9, 3.5))], m, .03)
    k.ball((0, -6.25, -.15), .14, "IS_Cyan", 8)
    return k


def figure():
    """Plain armoured figure, 1.85 m: only there to show the scale in previews."""
    k = Kit("IS_Figure")
    for s_ in (-1, 1):
        k.tube([(s_ * .13, 0, .03), (s_ * .12, .01, .48), (s_ * .1, 0, .92)], [.075, .085, .11], "IS_Dark", 8)
        k.box((s_ * .13, -.05, .05), (.13, .3, .1), "IS_Dark", .02)
        k.tube([(s_ * .24, 0, 1.45), (s_ * .3, .02, 1.16), (s_ * .24, -.16, .98)], [.08, .065, .055], "IS_Dark", 8)
        k.ball((s_ * .25, 0, 1.47), .13, "IS_White", 10, (1, 1, .8))
    k.solid([(x * .2, y, 1.52) for x in (-1, 1) for y in (-.1, .12)] + [(x * .24, y, 1.32) for x in (-1, 1) for y in (-.16, .14)] + [(x * .16, y, .92) for x in (-1, 1) for y in (-.11, .11)], "IS_White", .03)
    k.ball((0, -.01, 1.72), .135, "IS_White", 12, (.9, 1.05, 1.1))
    k.box((0, -.13, 1.72), (.18, .05, .06), "IS_Glass", .01)
    k.bar((.2, -.22, 1.02), (-.18, -.22, 1.3), .06, .1, "IS_Dark", .01)
    return k


PIECES = {f.__name__: f for f in (hull_gun, hull_hangar, hull_rib, hull_band, bow, bow_star, centre_plinth, turret_base, forecastle, tower_base, bridge, tower_top, radar,
          mast, dome, balcony, tower_ramp, aft_tower, shoulder, light_seat, engine_block, pod, solar, keel_fin, keel_tower, gantry, fighter, figure)}
PIECES["mast_small"] = lambda: mast("IS_MastSmall", 9.0)
PIECES["engine_big"] = lambda: engine()
PIECES["engine_small"] = lambda: engine("IS_EngineSmall", 4.6, 9.5, 12)
GUNS = {f.__name__: f for f in (guns.heavy, guns.medium, guns.light, guns.casemate, guns.lance, guns.flak)}


def layout(run=(hull_gun, hull_hangar, "ribs", hull_hangar)):
    """Places everything. Returns [(piece, Matrix)] and the guns [(gun, Matrix, yaw limits, pitch limits, name)].

    Rule: the bow, then the run of hull modules, then tower, shoulders and stern from wherever the run ends; so a longer run
    makes a longer ship.
    """
    out, gun = [], []

    def both(name, x=0, y=0, z=0, m=None):
        for s in (1, -1):
            out.append((name, S(s, 1, 1) @ T(x, y, z) @ (m or Matrix_I)))

    def both_guns(name, m, yaw, pitch, tag, size=1.0):
        """Mirrored places, but the gun itself is never mirrored (only turned)."""
        for s, side_ in ((1, "Port"), (-1, "Star")):
            p = m.to_translation()
            a = math.degrees(m.to_euler().z) * s
            tilt = m.to_euler().y * s
            gun.append((name, T(p.x * s, p.y, p.z) @ R(0, math.degrees(tilt), 0) @ R(0, 0, a) @ S(size, size, size), yaw, pitch, f"{tag}{side_}"))

    both("bow")
    out.append(("bow_star", basis((0, 6.6, 10.6), (0, -.332, .943), (0, 1, .35))))
    gun.append(("medium", T(0, 19.6, DZ - .4) @ S(1.05, 1.05, 1.05), (-150, 150), (-5, 60), "FrontDeck"))
    both_guns("lance", T(3.9, 10.2, -1.6), (0, 0), (0, 0), "Bow")
    both_guns("lance", T(5.6, 9.6, -2.2), (0, 0), (0, 0), "BowSmall", .55)
    y = 31.4
    n = Vector((DZ - EZ, 0, EW - DW)).normalized()
    ribs = 0
    for mod in run:
        if mod is hull_gun:
            both("hull_gun", y=y)
            for i, dy in enumerate((4.0, 9.4)):
                both_guns("casemate", T(EW - .75, y + dy, 4.2) @ R(0, 0, 90), (-50, 50), (-20, 25), f"Broadside{i + 1}", 1.12)
            y += GUN
        elif mod is hull_hangar:
            both("hull_hangar", y=y)
            for dy in (4.4, 12):
                both_guns("flak", T(6.4, y + dy, KZ - 1.0), (-180, 180), (-85, 5), f"Keel{int(y)}_{int(dy)}")
            y += HANGAR
        else:
            both("hull_band", y=y)
            y += 1.0
            for i in range(3):
                both("hull_rib", y=y)
                c = Vector((12.6, y + RIB / 2, CH(12.6))) + n * .35
                tilt = math.degrees(math.atan2(n.x, n.z))
                both_guns("light", T(*c) @ R(0, tilt * .55, 0) @ R(0, 0, 90), (-70, 70), (-10, 65), f"Rib{ribs + 1}", 1.3)
                ribs += 1
                y += RIB
            both("hull_band", y=y - .4)
            y += .5
    d = y - 98.3
    gun.append(("heavy", T(0, 36.9, DZ + .05) @ S(.98, .98, .98), (-140, 140), (-4, 40), "Main1"))
    out.append(("centre_plinth", T(0, 45.2, DZ)))
    out.append(("turret_base", T(0, 62.0, DZ)))
    gun.append(("heavy", T(0, 62.0, DZ + 2.6) @ S(.8, .8, .8), (-140, 140), (-4, 40), "Main2"))
    out.append(("forecastle", T(0, 72.4 + d, DZ)))
    gun.append(("medium", T(0, 83.4 + d, DZ + 7.05) @ S(1.2, 1.2, 1.2), (-140, 140), (-5, 60), "Tower"))
    out.append(("tower_ramp", T(0, 91.4 + d, DZ + 5.4)))
    out.append(("tower_base", T(0, 94.4 + d, DZ)))
    out.append(("bridge", T(0, 99.6 + d, DZ + 9.6)))
    out.append(("tower_top", T(0, 102.6 + d, DZ + 15.1) @ S(.9, .9, .9)))
    out.append(("radar", T(0, 109.44 + d, DZ + 23.95) @ R(0, 0, 14)))
    out.append(("mast", T(0, 116.0 + d, DZ + 18.6)))
    both("mast_small", 9.6, 110.9 + d, DZ + 15.1)
    both("dome", 8.4, 115.0 + d, DZ + 15.1)
    both("balcony", 0, 106.6 + d, DZ - .6)
    out.append(("aft_tower", T(0, 117.6 + d, DZ + .4)))
    both("shoulder", 0, 98.3 + d, 0)
    for i in range(3):
        x, yy = 18.6 + .15 * i, 107.6 + 6.6 * i + d
        z = 12.5 + (11.9 - x) * .2606
        both("light_seat", x, yy, z + .25)
        both_guns("light", T(x, yy, z + .8) @ R(0, 0, 62), (-100, 100), (-8, 65), f"Shoulder{i + 1}", 1.35)
    both("engine_block", 0, 129.0 + d, 0)
    both("engine_big", 8.6, 166.4 + d, 6.4)
    both("engine_small", 22.0, 165.6 + d, -.9)
    out.append(("mast_small", T(-3, 150 + d, 16.2)))
    out.append(("mast", T(1.5, 158 + d, 15.6) @ S(.62, .62, .62)))
    both("pod", 0, 126.6 + d, 0)
    for i, z in enumerate((3.3, .4)):
        both_guns("lance", T(28.3, 121.6 + d, z), (0, 0), (0, 0), f"Pod{i + 1}", .9)
    # wings: hinge on the pod, leaning out and forward
    both("solar", 27.6, 137.4 + d, 4.6, R(0, 0, 90) @ R(-34, 0, 0))
    out.append(("solar", T(-23.4, 111.8 + d, 13.6) @ R(0, 0, 90) @ R(24, 0, 0)))
    both("solar", 27.4, 136.0 + d, -6.2, R(0, 0, 90) @ R(-146, 0, 0))
    both("keel_fin", 12.4, 124.6 + d, -8.0, R(0, 6, 0))
    out.append(("keel_tower", T(0, 113.4 + d, -7.6)))
    out.append(("gantry", T(-13.6, 97.4 + d, 11.4)))
    for i, (x, z) in enumerate(((-12.3, 15.0), (-14.9, 13.2))):
        gun.append(("lance", T(x, 97.0 + d, z), (0, 0), (0, 0), f"Gantry{i + 1}"))
    return out, gun, d


def fires():
    """The ship's own engine jets: nozzle point, radius, brightness."""
    d = layout()[2]
    return [((8.6 * s, 176.9 + d, 6.4), 4.9, .9) for s in (1, -1)] + [((22 * s, 171.1 + d, -.9), 3.3, .9) for s in (1, -1)]


def blocks(d=0.0):
    """The ship as a few boxes ((x0, y0, z0), (x1, y1, z1)): guns never fire through them. Kept inside the drawn hull."""
    half = [((0, 2, 1), (8.0, 11, 10.2)), ((0, 11, -5), (8.0, 31, 10.2)), ((8.0, 14, -2), (12.0, 31, 8.0)), ((0, 31, -6), (14.6, 98 + d, 8.0)), ((0, 31, 8), (9.0, 98 + d, 12.0)),
            ((0, 47.5, 12), (4.4, 54.5, 15.0)), ((0, 55.5, 12), (6.0, 68, 14.8)), ((0, 76 + d, 12), (7.5, 95 + d, 17.8)),
            ((0, 95.5 + d, 12), (6.4, 113 + d, 21.5)), ((0, 101 + d, 21.5), (7.0, 119 + d, 27.4)), ((7, 109 + d, 23), (10.8, 116.5 + d, 27.4)), ((0, 105 + d, 27.4), (3.6, 117 + d, 34)),
            ((0, 99 + d, -6), (15.5, 131 + d, 10.6)), ((15.5, 103 + d, 2.4), (26.8, 120 + d, 7.8)), ((0, 113 + d, 10.6), (10, 128 + d, 15.5)), ((0, 129 + d, -5), (14.5, 180 + d, 12.4)),
            ((0, 131 + d, 12.4), (4.4, 162 + d, 15.8)), ((19.8, 127.5 + d, -5.4), (26.5, 166 + d, 3.4)), ((20, 143 + d, 3.4), (24.2, 166 + d, 7)),
            ((0, 116 + d, -15), (2.2, 126 + d, -6))]
    return [((-b[0], a[1], a[2]), b) for a, b in half if a[0] == 0] + [q for a, b in half if a[0] > 0 for q in ((a, b), ((-b[0], a[1], a[2]), (-a[0], b[1], b[2])))]
