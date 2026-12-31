"""What is left when the city breaks (BR_*, docs/design/city-breaking.md): bits that fly, the torn edge of a hole, the room behind it, the frame a wall
leaves, a broken floor, heaps of rubble. Facade measures: the wall plane at y = 0, looking along -y, a storey 3 m, a bay 3 m; the game stretches them.
Nothing here is a flat grey: brick, render, mortar, iron rods and boards are their own materials, and every lump has its own broken faces.
"""
import math
import random

import detail
from kit import Mesh

PILE = 2.2    # as high as a heap is made; CityBreakFall.cpp stretches it from there
SPILL = 1.6
HEAP = .42


def fewer(n):
    return max(1, int(n * (1, .55, .22, .07)[detail.LOD]))


def lump(m, r, at, size, mat, turn=None, col=None):
    """A broken block: the hull of points near the faces of a box, so it has flat faces, sharp edges and corners knocked off."""
    import bmesh
    bm = bmesh.new()
    for x in (-1, 1):
        for y in (-1, 1):
            for z in (-1, 1):
                p = [q * r.uniform(.84, 1) for q in (x, y, z)]
                if detail.LOD < 2 and r.random() < .55:  # this corner broke off
                    for i in range(3):
                        c = list(p)
                        c[i] -= math.copysign(r.uniform(.15, .75), c[i])
                        bm.verts.new([c[k] * size[k] * .5 for k in range(3)])
                else:
                    bm.verts.new([p[k] * size[k] * .5 for k in range(3)])
    bmesh.ops.convex_hull(bm, input=bm.verts[:])
    a, b, c = turn or (r.uniform(0, 6.3), r.gauss(0, .35), r.gauss(0, .35))
    ca, sa, cb, sb, cc, sc = math.cos(a), math.sin(a), math.cos(b), math.sin(b), math.cos(c), math.sin(c)

    def put(p):
        x, y, z = p
        y, z = y * cc - z * sc, y * sc + z * cc
        x, z = x * cb + z * sb, z * cb - x * sb
        return at[0] + x * ca - y * sa, at[1] + x * sa + y * ca, at[2] + z
    s = r.uniform(.72, 1.05)
    tint = col or (s, s * r.uniform(.96, 1), s * r.uniform(.92, 1))
    if mat == "RM_PLASTER":  # the render of outer walls is greyer than a parlour's
        tint = (tint[0] * .74, tint[1] * .79, tint[2] * .95)
    for f in bm.faces:
        m.face([put(v.co) for v in f.verts], mat, tint)
    bm.free()


def brick(m, r, at, turn=None):
    """A whole brick or half of one, with mortar still on it."""
    lump(m, r, at, (.21 * r.choice((1, 1, .5)), .1, .065), "BRICK", turn or (r.uniform(0, 6.3), r.gauss(0, .4), r.gauss(0, .4)))


def rod(m, r, at, way, long, thick=.008):
    """A reinforcing rod torn out of its concrete: it bends more the further it sticks out."""
    side = [r.gauss(0, .3) for _ in range(3)]
    pts = [tuple(at[i] + way[i] * long * t + side[i] * long * t * t for i in range(3)) for t in (0, .3, .6, 1)]
    m.tube(pts, thick, "RUST", 6)


def board(m, r, at, long, wide=.12):
    lump(m, r, at, (long, wide, .025), "PLANKS", (r.uniform(0, 6.3), r.gauss(0, .3), r.gauss(0, .3)))


def bits(m, r, n, where, large=.3):
    """n pieces of what a wall is made of, small ones many, large ones few; `where()` gives a place."""
    for _ in range(fewer(n)):
        x, y, z = where()
        s = .05 + large * r.random() ** 3
        k = r.random()
        if k < .42:
            brick(m, r, (x, y, z + .03))
        elif k < .8:
            lump(m, r, (x, y, z + s * .25), (s * r.uniform(.7, 1.4), s, s * r.uniform(.4, .8)), r.choice(("CONC", "CONC", "CONCDARK", "RM_PLASTER")))
        elif k < .9:
            lump(m, r, (x, y, z + .02), (s * 1.6, s * 1.3, .035), "FINISH" if m.finish else "RM_PLASTER")  # render, still flat
        elif k < .95:
            board(m, r, (x, y, z + .05), r.uniform(.3, .8))
        else:
            rod(m, r, (x, y, z), (r.gauss(0, .6), r.gauss(0, .6), .5), r.uniform(.2, .6))


def new(finish=False):
    m = Mesh()
    m.finish = finish
    m.hulls = []
    return m


# ---- what flies ----------------------------------------------------------------------------------------------------------------------

def chunk(kind):
    def make():
        r = random.Random("chunk " + kind)
        m = new()
        if kind == "Glass":
            pts = [(-.11, -.05), (.03, -.12), (.13, .02), (.02, .13), (-.07, .07)]
            m.face([(x, 0, z) for x, z in pts], "PANE")
            m.face([(x, .005, z) for x, z in reversed(pts)], "PANE")
            for (ax, az), (bx, bz) in zip(pts, pts[1:] + pts[:1]):
                m.face([(ax, .005, az), (bx, .005, bz), (bx, 0, bz), (ax, 0, az)], "PANE", (.7, .9, .85))
        elif kind == "Masonry":
            for k in range(3):
                brick(m, r, (r.uniform(-.06, .06), r.uniform(-.04, .04), k * .068), (r.uniform(-.1, .1), 0, 0))
            lump(m, r, (0, -.06, .07), (.24, .03, .2), "RM_PLASTER", (0, 0, 0))
        elif kind == "Concrete":
            lump(m, r, (0, 0, .1), (.3, .24, .2), "CONC")
            rod(m, r, (.1, 0, .1), (1, .1, .2), .25)
        elif kind == "Metal":
            m.tube([(-.2, 0, 0), (-.05, .02, .03), (.06, -.03, .02), (.2, .05, .09)], .014, "RUST", 7)
            lump(m, r, (.02, 0, .04), (.18, .14, .012), "STEEL")
        elif kind == "Sheet":
            m.grid(lambda u, v: ((u - .5) * .5, (v - .5) * .36 + .05 * math.sin(u * 5), .05 * math.sin(u * 40) * .3 + .1 * (u - .4) ** 2 + .06 * v * u), 24, 6, "SHEET")
            m.grid(lambda u, v: ((.5 - u) * .5, (v - .5) * .36 + .05 * math.sin((1 - u) * 5), -.004 + .05 * math.sin((1 - u) * 40) * .3 + .1 * (.6 - u) ** 2 + .06 * v * (1 - u)), 24, 6, "SHEET")
        elif kind == "Wood":
            for k in range(3):
                lump(m, r, (r.uniform(-.05, .05), k * .05 - .05, k * .02), (r.uniform(.3, .55), .06, .022), "PLANKS", (r.gauss(0, .2), r.gauss(0, .1), 0))
        elif kind == "Plastic":
            m.grid(lambda u, v: ((u - .5) * .3, (v - .5) * .22, .05 * math.sin(u * 3.1) + .02 * v), 10, 6, "SHEETBOX")
            m.grid(lambda u, v: ((.5 - u) * .3, (v - .5) * .22, -.004 + .05 * math.sin((1 - u) * 3.1) + .02 * v), 10, 6, "SHEETBOX")
        elif kind == "Pottery":
            for k in range(3):
                a = k * 2.1
                m.grid(lambda u, v, a=a: ((.13 - .02 * v) * math.cos(a + u * 1.3), (.13 - .02 * v) * math.sin(a + u * 1.3), v * .15 * (1 - .4 * u)), 8, 4, "CERAMIC")
                m.grid(lambda u, v, a=a: ((.118 - .02 * v) * math.cos(a + 1.3 - u * 1.3), (.118 - .02 * v) * math.sin(a + 1.3 - u * 1.3), v * .15 * (.6 + .4 * u)), 8, 4, "CERAMIC")
            lump(m, r, (0, 0, .03), (.16, .16, .07), "EARTH")
        elif kind == "Cloth":
            m.grid(lambda u, v: ((u - .5) * .5, (v - .5) * .4 + .04 * math.sin(u * 7), .06 * math.sin(u * 9 + v * 4) + .04 * math.cos(v * 8)), 14, 12, "CLOTH")
        else:  # Leaf
            for k in range(9):
                a, l = r.uniform(0, 6.3), r.uniform(.1, .22)
                c, s, h = math.cos(a), math.sin(a), r.uniform(0, .1)
                m.face([(0, 0, h), (c * l * .5 - s * .03, s * l * .5 + c * .03, h + .02), (c * l, s * l, h - .01), (c * l * .5 + s * .03, s * l * .5 - c * .03, h + .02)], "CANOPY")
            m.tube([(-.15, 0, .02), (0, .02, .05), (.18, -.03, .04)], .008, "WOODPOLE", 5)
        return m
    return make


# ---- holes ---------------------------------------------------------------------------------------------------------------------------

def rim():
    """The torn edge of a hole one metre in radius, from the render inwards: brick courses broken off, mortar, rods."""
    r = random.Random(77)
    m = new(True)
    n = fewer(56)
    for i in range(n):  # the wall's inside, seen in the cut: stepped, as bricks break
        a = 2 * math.pi * (i + r.uniform(-.2, .2)) / n
        for y in (.03, .11, .18) if detail.LOD < 2 else (.1,):
            k = r.uniform(.93, 1.05)
            lump(m, r, (k * math.cos(a), y, k * math.sin(a)), (.2, .1, .068), "BRICK" if r.random() < .75 else "CONC", (r.gauss(0, .12), 0, r.gauss(0, .1)))
    ring = [2 * math.pi * i / 72 for i in range(72)] if detail.LOD < 2 else [2 * math.pi * i / 20 for i in range(20)]
    lobe = lambda a, s: 1 + .07 * math.sin(3 * a + s) + .05 * math.sin(7 * a + 2 * s) + .035 * math.sin(17 * a + s * 3) + .02 * math.sin(41 * a)
    for (ka, ya, sa), (kb, yb, sb), mat in (((1.09, .004, 1), (1.05, -.014, 1), "FINISH"), ((1.05, -.014, 1), (1.0, .03, 4), "CONCDARK")):  # cracked render, lifted at its edge
        for a, b in zip(ring, ring[1:] + ring[:1]):
            p = [(ka * lobe(a, sa), ya, a), (ka * lobe(b, sa), ya, b), (kb * lobe(b, sb), yb, b), (kb * lobe(a, sb), yb, a)]
            m.face([(k * math.cos(q), y, k * math.sin(q)) for k, y, q in p], mat)
    for _ in range(fewer(11)):  # lumps that hold on by a rod or by their mortar, sticking out into the hole
        a, k = r.uniform(0, 6.3), r.uniform(.8, .93)
        for j in range(r.randint(2, 5)):
            lump(m, r, ((k + .07 * (j % 2)) * math.cos(a) + r.uniform(-.09, .09), r.uniform(.04, .16), k * math.sin(a) + j * .07 - .1), (r.uniform(.12, .22), .1, .066), "BRICK", (r.gauss(0, .2), 0, r.gauss(0, .2)))
        rod(m, r, (1.02 * math.cos(a), .1, 1.02 * math.sin(a)), (-math.cos(a), r.uniform(-.2, .2), -math.sin(a)), .3, .007)
    for _ in range(fewer(26)):  # cracks that run on into the wall
        a, k = r.uniform(0, 6.3), 1.04
        pts = [(k * math.cos(a), -.004, k * math.sin(a))]
        for _ in range(r.randint(3, 6)):
            a += r.gauss(0, .1)
            k += r.uniform(.05, .13)
            if abs(k * math.cos(a)) > 1.12:  # not past the corner of a house
                break
            pts.append((k * math.cos(a), -.003, k * math.sin(a)))
        for j, (p, q) in enumerate(zip(pts, pts[1:])):
            w = .009 * (1 - j / len(pts))
            dx, dz = q[0] - p[0], q[2] - p[2]
            l = math.hypot(dx, dz) or 1
            ox, oz = -dz / l * w, dx / l * w
            m.face([(p[0] + ox, p[1], p[2] + oz), (p[0] - ox, p[1], p[2] - oz), (q[0] - ox * .7, q[1], q[2] - oz * .7), (q[0] + ox * .7, q[1], q[2] + oz * .7)], "VN_DARKM")
    for _ in range(fewer(7)):
        a = r.uniform(0, 6.3)
        rod(m, r, (.98 * math.cos(a), .1, .98 * math.sin(a)), (-math.cos(a), r.uniform(-.9, .2), -math.sin(a)), r.uniform(.15, .42), .007)
    return m


def wall():
    """A plain panel for a side that had none, so that it can break."""
    m = new(True)
    m.box(-1.5, 1.5, -.03, .2, 0, 3, "FINISH")
    return m


def edge():
    """What a wall leaves between floor and floor: stumps at both sides, the slab over it with its rods, a sill of rubble."""
    r = random.Random(81)
    m = new(True)
    for side in (-1, 1):
        z = 0
        while z < 2.95:
            out = .04 + .2 * abs(math.sin(z * 2.1 + side)) * r.uniform(.4, 1.2) + (.3 * max(0, 1 - z / .7))
            for k in range(max(1, int(out / .1))):
                for y in (.03, .13):
                    lump(m, r, (side * (1.47 - k * .1), y, z + .036), (.13, .1, .07), "BRICK" if r.random() < .85 else "CONC", (r.gauss(0, .06), 0, 0))
            lump(m, r, (side * 1.46, -.03, z + .05), (.1 + out * .8, .03, .12), "FINISH", (0, r.gauss(0, .08), 0))
            z += .073 if detail.LOD < 2 else .22
    n = fewer(26)
    for i in range(n):  # the slab above, its lower edge knocked off
        x = -1.45 + 2.9 * i / max(1, n - 1)
        lump(m, r, (x, .1, 2.93 + r.uniform(-.04, .04)), (.17, .26, .18), "CONC", (r.gauss(0, .2), r.gauss(0, .2), 0))
    for i in range(fewer(11)):
        x = -1.35 + 2.7 * r.random()
        rod(m, r, (x, .1, 2.9), (r.gauss(0, .2), -.7, -.6), r.uniform(.25, .7), .009)
    for i in range(fewer(9)):
        rod(m, r, (-1.35 + 2.7 * r.random(), .05, .03), (r.gauss(0, .2), -1, r.uniform(-.2, .4)), r.uniform(.15, .45), .009)
    bits(m, r, 70, lambda: (r.uniform(-1.4, 1.4), .05 + abs(r.gauss(0, .28)), 0), .22)
    return m


# ---- the room behind -------------------------------------------------------------------------------------------------------------------

def room(kind):
    """Three metres each way, open to the front: floor, walls, ceiling, a door on into the house, and what somebody lived with."""
    def make():
        import home_kit
        import room_kit
        r = random.Random(90 + kind)
        m = new()
        tint = ((.9, .84, .7), (.7, .8, .76), (.86, .7, .62), (.74, .76, .82))[kind]
        paint = lambda x: tuple(c * x for c in tint)
        m.face([(-1.5, 0, 0), (1.5, 0, 0), (1.5, 3, 0), (-1.5, 3, 0)], ("TILEFLOOR", "RM_FLOOR", "PLANKS", "RM_CONC")[kind])
        m.face([(-1.5, 3, 3), (1.5, 3, 3), (1.5, 0, 3), (-1.5, 0, 3)], "RM_PLASTER", (.8, .79, .76))
        dx = (-.75, .7, .75, -.7)[kind]
        for x0, x1, z0, z1 in ((-1.5, dx - .42, 0, 3), (dx + .42, 1.5, 0, 3), (dx - .42, dx + .42, 2.05, 3)):
            m.face([(x0, 3, z0), (x1, 3, z0), (x1, 3, z1), (x0, 3, z1)], "RM_PLASTER", paint(1))
        for x, flip in ((-1.5, False), (1.5, True)):
            p = [(x, 0, 0), (x, 3, 0), (x, 3, 3), (x, 0, 3)]
            m.face(p[::-1] if flip else p, "RM_PLASTER", paint(.95))
            for z, t in ((.1, .018), (1.15, .01)):  # skirting, and the line the lower paint stops at
                wide = sorted((x + math.copysign(.004, x), x - math.copysign(t, x)))  # its back inside the wall, not on it
                m.box(*wide, -.002, 3.004, z - (.1 if z < .5 else .012), z, "RM_WOOD", skip="-z")
        for a, b in ((-1.5, dx - .46), (dx + .46, 1.5)):
            m.box(a, b, 2.982, 3.004, .001, .101, "RM_WOOD", skip="-z")
        detail.bevel_box(m, dx - .4, dx + .4, 3.0, 3.045, .01, 2.03, "PAINTWOOD", .006)  # the door, shut
        m.face([(dx - .5, 3.05, 0), (dx + .5, 3.05, 0), (dx + .5, 3.05, 2.1), (dx - .5, 3.05, 2.1)], "VN_DARKM")
        for x0, x1, z0, z1 in ((dx - .48, dx - .4, 0, 2.026), (dx + .4, dx + .48, 0, 2.026), (dx - .48, dx + .48, 2.03, 2.11)):
            detail.bevel_box(m, x0, x1, 2.965, 3.006, z0, z1, "PAINTWOOD", .008)
        if detail.LOD < 2:
            m.ball(dx + .32, 2.985, 1.02, .025, .03, .025, "RAILBRASS", 10, 6)
        # Furniture of the open rooms, where this kit has it; it stands against the walls, away from the hole.
        names = {n: f for k in (home_kit, room_kit) for n, f in k.PIECES.items()}
        # Each along a side wall, so that the door at the back stays free.
        sets = ((("RM_HomeBed", -9, 1.6, 90), ("RM_HomeWardrobe", 9, 1.6, -90)), (("RM_HomeKitchen", -9, 1.6, 90), ("RM_TableHome", .45, 1.6, 90)),
                (("RM_WorkRack", -9, 1.6, 90), ("RM_GoodsCrates", 9, 1.6, -90)), (("RM_HomeSettee", 9, 1.6, -90), ("RM_HomeParlour", -9, 1.6, 90)))[kind]
        for want, x, y, yaw in sets:
            got = want if want in names else None
            if got is None or detail.LOD > 2:
                continue
            c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            thing = names[got]()
            spots = [(px * c - py * s, px * s + py * c, pz) for px, py, pz in thing.v]
            lo, hi = [min(q[i] for q in spots) for i in range(3)], [max(q[i] for q in spots) for i in range(3)]
            fit = [min(1, room_ / (hi[i] - lo[i])) for i, room_ in enumerate((2.9, 2.8, 2.88))]  # as big as fits, whole and inside the walls
            to = (min(1.46 - hi[0] * fit[0], max(-1.46 - lo[0] * fit[0], x)), min(2.95 - hi[1] * fit[1], max(.1 - lo[1] * fit[1], y)))
            m.add(thing, lambda px, py, pz: (to[0] + (px * c - py * s) * fit[0], to[1] + (px * s + py * c) * fit[1], pz * fit[2]))
        if detail.LOD < 3:  # a bare bulb on its flex, which still burns
            m.tube([(0, 1.6, 3), (.01, 1.6, 2.7), (0, 1.6, 2.45)], .004, "CABLE", 5)
            m.ball(0, 1.6, 2.39, .032, .032, .045, "BULBGLASS", 12, 8)
        bits(m, r, 46, lambda: (r.uniform(-1.3, 1.3), .1 + abs(r.gauss(0, .55)), 0), .2)
        m.hulls = []
        return m
    return make


# ---- rubble ----------------------------------------------------------------------------------------------------------------------------

def dust_bed(m, high, nx, ny, x0, x1, y0, y1, mat="VN_BALLAST"):
    n = (1, 2, 4, 8)[detail.LOD]
    m.grid(lambda u, v: (x0 + (x1 - x0) * u, y0 + (y1 - y0) * v, high(x0 + (x1 - x0) * u, y0 + (y1 - y0) * v)), max(3, nx // n), max(3, ny // n), mat, (1.0, .93, .84), smooth=False)


def pile(kind):
    """Three metres of a house come down: slabs that lean on each other, brick between them, rods, doors and pipes sticking out."""
    def make():
        r = random.Random(120 + kind)
        m = new()
        px, py = r.uniform(-.4, .4), r.uniform(-.4, .4)

        def high(x, y):
            d = max(abs(x), abs(y)) / 1.65
            top = PILE * .72 * (1 - .32 * min(1, math.hypot(x - px, y - py) / 1.6))
            return max(-.05, top * min(1, (1.03 - d) * 5) * (1 + .16 * math.sin(x * 3.7 + kind) * math.sin(y * 4.4 + 2 * kind)) + .07 * math.sin(x * 11 + kind) * math.sin(y * 13) + .05 * math.sin(x * 23) * math.sin(y * 19 + kind) - .02)
        dust_bed(m, high, 38, 38, -1.8, 1.8, -1.8, 1.8)
        for k in range(5 + kind % 2):  # pieces of floor and wall
            x, y = r.uniform(-.95, .95), r.uniform(-.95, .95)
            w, d = r.uniform(.8, 1.5), r.uniform(.6, 1.1)
            tilt = (r.uniform(0, 6.3), r.gauss(0, .45), r.gauss(0, .35))
            lump(m, r, (x, y, high(x, y) + .05), (w, d, .19), r.choice(("CONC", "CONC", "CONCDARK")), tilt)
            for _ in range(fewer(5)):
                a = r.uniform(0, 6.3)
                rod(m, r, (x + .4 * w * math.cos(a), y + .4 * d * math.sin(a), high(x, y) + .08), (math.cos(a), math.sin(a), r.uniform(0, .7)), r.uniform(.3, .8), .01)

        def where():
            x, y = r.uniform(-1.6, 1.6), r.uniform(-1.6, 1.6)
            return x, y, max(0, high(x, y) - .02)
        bits(m, r, 720, where, .38)
        for _ in range(fewer(9)):
            x, y, z = where()
            board(m, r, (x, y, z + .12), r.uniform(.7, 1.6), r.uniform(.1, .2))
        for _ in range(fewer(4)):
            x, y, z = where()
            a = r.uniform(0, 6.3)
            m.tube([(x, y, z - .2), (x + .3 * math.cos(a), y + .3 * math.sin(a), z + .35), (x + .5 * math.cos(a), y + .6 * math.sin(a), z + .6)], .04, "RUST", 9)
        lump(m, r, (px, py, high(px, py) + .16), (.9, .75, .05), "PAINTWOOD", (r.uniform(0, 6), .4, .2))  # a door
        return m
    return make


def spill(kind):
    """The foot of a heap in the street: from the house's edge at y = 0 out to -2."""
    def make():
        r = random.Random(140 + kind)
        m = new()

        def high(x, y):
            t = min(1, max(0, -y / (1.75 + .25 * math.sin(x * 2.3 + kind * 2))))
            return SPILL * (1 - t) ** 1.5 * (1 + .13 * math.sin(x * 4.1 + kind) + .1 * math.sin(y * 7 + x * 3)) - .015  # its foot runs out under the street
        dust_bed(m, high, 30, 22, -1.5, 1.5, -2.0, .15)

        def where():
            x, y = r.uniform(-1.5, 1.5), -abs(r.gauss(0, .85))
            return x, y, max(0, high(x, y))
        bits(m, r, 480, where, .36)
        for _ in range(3):
            x, y = r.uniform(-1.1, 1.1), r.uniform(-1.2, -.2)
            lump(m, r, (x, y, high(x, y) + .08), (r.uniform(.6, 1.1), r.uniform(.5, .8), .17), "CONC", (r.uniform(0, 6.3), r.gauss(0, .3), r.uniform(.2, .6)))
        for _ in range(fewer(5)):
            x, y, z = where()
            board(m, r, (x, y, z + .08), r.uniform(.6, 1.4), .14)
        return m
    return make


def scatter():
    """Under a hole: brick, render and glass on the pavement, thick by the wall and thin further out."""
    r = random.Random(160)
    m = new()
    bits(m, r, 130, lambda: (max(-1.45, min(1.45, r.gauss(0, .7))), .7 - abs(r.gauss(0, .55)), 0), .2)
    for _ in range(fewer(60)):
        x, y, a, s = r.gauss(0, .8), .6 - abs(r.gauss(0, .7)), r.uniform(0, 6.3), r.uniform(.02, .07)
        m.face([(x + s * math.cos(a + q), y + s * math.sin(a + q), .006 + .004 * k) for k, q in enumerate((0, 1.9, 4.1))], "PANE")
    return m


def heap():
    """What a wall three metres wide leaves under itself: broken brick knee-deep at the house, thin at two metres, with lumps of the wall still in one."""
    r = random.Random(171)
    m = new()

    def high(x, y):
        t = min(1, max(0, -y / (1.35 + .3 * math.sin(x * 2.9 + 1) + .15 * math.sin(x * 7))))
        side = min(1, max(0, (1.62 - abs(x)) / .5))
        return HEAP * (1 - t) ** 1.4 * side * (1 + .22 * math.sin(x * 5.3) + .14 * math.sin(y * 9 + x * 4)) - .02
    dust_bed(m, high, 34, 22, -1.6, 1.6, -1.8, .1)

    def where():
        x, y = max(-1.55, min(1.55, r.gauss(0, .75))), -abs(r.gauss(0, .6))
        return x, y, max(0, high(x, y))
    bits(m, r, 420, where, .3)
    for _ in range(fewer(7)):  # bricks that still hold together, with their render
        x, y = r.uniform(-1.1, 1.1), r.uniform(-1.0, -.15)
        z, turn = high(x, y) + .03, (r.uniform(0, 6.3), r.gauss(0, .25), r.gauss(0, .25))
        for j in range(r.randint(3, 6)):
            brick(m, r, (x + (j % 3 - 1) * .21, y + r.uniform(-.02, .02), z + .035 + .07 * (j // 3)), turn)
    for _ in range(fewer(5)):
        x, y, z = where()
        rod(m, r, (x, y, z), (r.gauss(0, .6), -.6, .5), r.uniform(.3, .7), .008)
    return m


def floor():
    """The top of what still stands: a slab with its finish torn, stumps of walls, dust and bricks. Centred, 3 m square."""
    r = random.Random(170)
    m = new()
    m.box(-1.5, 1.5, -1.5, 1.5, -.02, .03, "CONC", (.8, .78, .74), skip="-z")
    for i in range(fewer(60)):  # tiles that stayed
        x, y = -1.35 + .3 * (i % 10), -1.2 + .3 * (i // 10)
        if math.sin(x * 2 + 1) + math.sin(y * 2.7) + r.gauss(0, .4) > .2:
            m.box(x, x + .29, y, y + .29, .03, .042 + r.uniform(0, .004), "TILEFLOOR", skip="-z")
    for k in range(fewer(80)):  # the stump of a partition
        z = r.choice((0, 0, 1, 1, 2, 3))
        lump(m, r, (-1.4 + 2.4 * r.random(), .5 + r.choice((0, .1)), .07 + z * .072 + r.uniform(0, .008)), (.21, .1, .07), "BRICK", (r.gauss(0, .1), 0, 0))
    bits(m, r, 170, lambda: (r.uniform(-1.4, 1.4), r.uniform(-1.4, 1.4), .03), .3)
    for _ in range(fewer(8)):
        x, y = r.choice((-1.45, 1.45)), r.uniform(-1.4, 1.4)
        rod(m, r, (x, y, .0), (math.copysign(.8, x), r.gauss(0, .3), r.uniform(0, .8)), r.uniform(.3, .7), .01)
    return m


PIECES = {"BR_Chunk" + k: chunk(k) for k in ("Glass", "Masonry", "Concrete", "Metal", "Sheet", "Wood", "Plastic", "Pottery", "Cloth", "Leaf")}
PIECES.update({"BR_Rim": rim, "BR_Wall": wall, "BR_Edge": edge, "BR_Scatter": scatter, "BR_Heap": heap, "BR_Floor": floor})
PIECES.update({"BR_Room%d" % k: room(k) for k in range(4)})
PIECES.update({"BR_Pile%d" % k: pile(k) for k in range(3)})
PIECES.update({"BR_Spill%d" % k: spill(k) for k in range(2)})
