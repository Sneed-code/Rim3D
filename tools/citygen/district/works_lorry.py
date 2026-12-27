"""The works lorry (FU_Lorry): a cab over its front wheels, a frame one can look under, a bed with ribbed sides and what it carries.
It drives towards -x; z = 0 is the road. Its paint is FU_PAINT, a colour to each lorry, and weather.py throws the road's mud at it."""
import math
import random

import detail
from kit import Mesh

TAU = math.tau
BACK = -1.92                    # the cab's rear wall
SILL, BELT, HEAD, TOP = .96, 1.86, 2.6, 2.92
ARCH, AXLE, HUB = .68, -2.62, .55
GRIMY = (.32, .32, .33)         # the same paint, years of oil on it


def nose(z):
    """Where the front is at this height: upright to the belt, then it leans back."""
    return -3.7 + max(0.0, z - BELT) * .24 - .05 * math.sin(math.pi * min(1, max(0, (z - .8) / (BELT - .8))))


def half(z):
    return 1.17 + .03 * math.sin(math.pi * min(1, max(0, (z - .7) / 1.3))) - max(0.0, z - BELT) * .11


def side(m, s, t0, t1, z0, z1, mat, nt, nz, low=None, out=0.0):
    """A patch of the cab's side, t from the corner behind the nose (0) to the rear wall (1). low(x): where its lower edge is."""
    def at(u, v):
        t = t0 + (t1 - t0) * (u if s < 0 else 1 - u)
        z = z0 + (z1 - z0) * v
        a = nose(z) + .14
        x = a + (BACK - a) * t
        if low:
            z = max(z0, low(x)) + (z1 - max(z0, low(x))) * v
        return x, s * (half(z) + out), z
    m.grid(at, nt, nz, mat)


def front(m, y0, y1, z0, z1, mat, ny, nz, out=0.0):
    m.grid(lambda u, v: (nose(z0 + (z1 - z0) * v) - out, y1 + (y0 - y1) * u, z0 + (z1 - z0) * v), ny, nz, mat)


def corner(m, s, z0, z1, mat, nz):
    """The rounded edge between nose and side."""
    n = (6, 4, 2, 1)[detail.LOD]

    def at(u, v):
        z = z0 + (z1 - z0) * v
        g = math.pi / 2 * (u if s < 0 else 1 - u)
        return nose(z) + .14 - .14 * math.cos(g), s * (half(z) - .14 + .14 * math.sin(g)), z
    m.grid(at, n, nz, mat)


def seam(m, pts, r=.008, mat="VN_DARKM"):
    m.tube(pts, r, mat, 5)


def disc(m, x0, x1, y, z, r, mat, n=20):
    m.tube([(x0, y, z), (x1, y, z)], r, mat, n)


def wheel(m, x, s, twin):
    """Outer face at |y| = 1.22; a twin has its brother behind it."""
    fine = detail.LOD < 2
    for k in range(2 if twin else 1):
        y = s * (1.22 - .31 * k)
        prof = [(.3, .03), (.345, .0), (.5, .0), (.545, .035), (.55, .09), (.55, .2), (.545, .25), (.5, .28), (.3, .28)]
        prof = [(r, h if s < 0 else -h) for r, h in prof]
        detail.turned(m, x, y, HUB, [(r, -h) for r, h in (prof if s < 0 else prof[::-1])], "AV_TYRE", 32, "y")
        if detail.LOD < 1:  # lugs across the tread
            for q in range(26):
                b = TAU * q / 26
                c, d = math.cos(b), math.sin(b)
                for lane in (0, 1):
                    y0, y1 = sorted((y - s * (.03 + .13 * lane), y - s * (.13 + .13 * lane)))
                    w = .032
                    g = b + (.06 if lane else -.06)
                    c, d = math.cos(g), math.sin(g)
                    p = lambda r, o, yy: (x + r * c - o * d, yy, HUB + r * d + o * c)
                    top = [p(.568, -w, y0), p(.568, w, y0), p(.568, w, y1), p(.568, -w, y1)]
                    low = [p(.54, -w * 1.2, y0), p(.54, w * 1.2, y0), p(.54, w * 1.2, y1), p(.54, -w * 1.2, y1)]
                    m.face(top, "AV_TYRE")
                    for e in range(4):
                        m.face([low[e], low[(e + 1) % 4], top[(e + 1) % 4], top[e]], "AV_TYRE")
    deep = .12 if twin else -.03  # the rear rims are dished in, the front ones out
    y = s * 1.215
    rim = [(.31, .0), (.29, .015), (.27, deep * .6), (.2, deep), (.13, deep), (.12, deep - .06), (.0, deep - .07)]
    detail.turned(m, x, y, HUB, [(r, h * s) for r, h in (rim if s < 0 else rim)], "FU_PAINT", 24, "y")
    if fine:
        for q in range(8):
            b = TAU * q / 8
            c, d = .165 * math.cos(b), .165 * math.sin(b)
            m.tube([(x + c, y - s * deep, HUB + d), (x + c, y - s * (deep - .035), HUB + d)], .018, "VN_STEEL", 6)


def cab(m):
    fine = detail.LOD < 2
    nz = (6, 3, 2, 1)[detail.LOD]
    arch = lambda x: HUB + math.sqrt(max(0.0, ARCH ** 2 - (x - AXLE) ** 2)) if abs(x - AXLE) < ARCH else .8
    for s in (-1, 1):
        side(m, s, 0, 1, .8, BELT, "FU_PAINT", (30, 16, 8, 5)[detail.LOD], nz, arch)
        side(m, s, 0, .1, BELT, HEAD, "FU_PAINT", 1, nz)
        side(m, s, .86, 1, BELT, HEAD, "FU_PAINT", 1, nz)
        side(m, s, 0, 1, HEAD, TOP - .1, "FU_PAINT", 3, 1)
        side(m, s, .1, .86, BELT, HEAD, "AV_GLASS", 1, 1, None, -.025)
        corner(m, s, .8, TOP - .1, "FU_PAINT", nz * 2)
        # The wheel's housing and a rubber lip round it.
        arc = [(AXLE + ARCH * math.cos(b), HUB + ARCH * math.sin(b)) for b in (math.radians(20 + 140 * q / 14) for q in range(15))]
        for (x0, z0), (x1, z1) in zip(arc, arc[1:]):
            q = [(x0, s * 1.16, z0), (x1, s * 1.16, z1), (x1, s * .6, z1), (x0, s * .6, z0)]
            m.face(q if s > 0 else q[::-1], "VN_DARKM")
        m.tube([(x, s * 1.2, z) for x, z in arc], .03, "AV_TYRE", 6)
        # The door: its gap, the rubber round the glass, hinges, a handle, a step.
        p = lambda t, z: (nose(z) + .14 + (BACK - nose(z) - .14) * t, s * (half(z) + .001), z)
        if detail.LOD < 3:
            m.tube([p(.1, BELT), p(.86, BELT), p(.86, HEAD), p(.1, HEAD), p(.1, BELT)], .022, "AV_TYRE", 6)
            seam(m, [p(.05, 1.3), p(.05, BELT), p(.05, HEAD + .07), p(.92, HEAD + .07), p(.92, BELT), p(.92, 1.05)])
            seam(m, [p(0, BELT - .1), p(1, BELT - .1)], .012, "FU_PAINT")
            m.bar(p(.45, BELT), p(.45, HEAD), .012, "AV_TYRE")
        if fine:
            x, y, z = p(.82, 1.66)
            detail.bevel_box(m, x - .1, x + .1, min(y - s * .01, y + s * .03), max(y - s * .01, y + s * .03), z - .02, z + .02, "VN_STEEL", .008)
            for z in (1.4, 1.75):
                x, y, _ = p(.055, z)
                m.tube([(x, y + s * .012, z - .05), (x, y + s * .012, z + .05)], .016, "VN_STEEL", 6)
            x0, y0, _ = p(.3, 2.2)
            m.tube([(BACK - .1, s * 1.2, 1.9), (BACK - .1, s * 1.23, 1.95), (BACK - .1, s * 1.18, 2.55), (BACK - .1, s * 1.12, 2.6)], .014, "VN_STEEL", 6)  # to pull oneself up by
        for z in (.42, .72):
            detail.bevel_box(m, -3.5, -3.26, min(s * 1.0, s * 1.2), max(s * 1.0, s * 1.2), z, z + .035, "VN_TREAD", .008)
        m.bar((-3.5, s * 1.05, .42), (-3.5, s * 1.05, .8), .014, "VN_DARKM")
        m.bar((-3.27, s * 1.05, .42), (-3.27, s * 1.05, .9), .014, "VN_DARKM")
        # Mirrors on a bow of tube.
        m.tube([(-3.56, s * 1.12, 2.62), (-3.74, s * 1.36, 2.62), (-3.74, s * 1.36, 1.98), (-3.6, s * 1.17, 1.98)], .013, "VN_DARKM", 6)
        for z0, z1 in ((2.2, 2.56), (2.0, 2.16)):
            detail.bevel_box(m, -3.78, -3.72, s * 1.4 - .11, s * 1.4 + .11, z0, z1, "VN_DARKM", .012)
            m.box(-3.718, -3.712, s * 1.4 - .09, s * 1.4 + .09, z0 + .02, z1 - .02, "VN_MIRROR")
    # The nose: grille, lamps, a badge plate, bumper with hooks, wipers.
    w = half(1.5) - .14
    front(m, -w, w, .8, BELT, "FU_PAINT", 6, nz)
    front(m, -w * .93, -w * .9, BELT, HEAD, "FU_PAINT", 1, nz)
    front(m, -half(2.7) + .13, half(2.7) - .13, HEAD, TOP - .1, "FU_PAINT", 4, 1)
    front(m, -half(HEAD) + .1, half(HEAD) - .1, BELT, HEAD, "AV_GLASS", 2, 2, -.03)
    y = half(HEAD) - .13
    if detail.LOD < 3:
        f = lambda yy, z: (nose(z) - .002, yy, z)
        m.tube([f(-y, BELT + .01), f(y, BELT + .01), f(y, HEAD), f(-y, HEAD), f(-y, BELT + .01)], .024, "AV_TYRE", 6)
        m.bar(f(0, BELT), f(0, HEAD), .016, "AV_TYRE")
        for a in (-.75, .08):
            m.tube([(nose(BELT) - .03, a, BELT - .03), (nose(2.02) - .035, a + .22, 2.02), (nose(2.32) - .03, a + .5, 2.32)], .009, "VN_DARKM", 5)
    m.box(-3.752, -3.6, -.62, .62, 1.12, 1.62, "DARK")
    for a, b, c, d in ((-.68, .68, 1.06, 1.12), (-.68, .68, 1.62, 1.68), (-.68, -.62, 1.12, 1.62), (.62, .68, 1.12, 1.62)):
        detail.bevel_box(m, -3.79, -3.7, a, b, c, d, "FU_PAINT", .01)
    for k in range((8, 8, 5, 3)[detail.LOD]):
        z = 1.15 + .47 * (k + .5) / (8, 8, 5, 3)[detail.LOD]
        m.face([(-3.785, .62, z - .012), (-3.785, -.62, z - .012), (-3.755, -.62, z + .022), (-3.755, .62, z + .022)], "VN_STEEL")
        m.face([(-3.755, .62, z + .022), (-3.755, -.62, z + .022), (-3.755, -.62, z + .008), (-3.785, -.62, z - .02), (-3.785, .62, z - .02), (-3.755, .62, z + .008)], "VN_STEEL")
    if fine:
        m.bar((-3.79, 0, 1.12), (-3.79, 0, 1.62), .014, "VN_STEEL")
        detail.bevel_box(m, -3.76, -3.7, -.3, .3, 1.71, 1.79, "VN_STEEL", .012)
        for yy in (-.52, .52):  # the clips the flap is shut with
            detail.bevel_box(m, -3.8, -3.7, yy - .03, yy + .03, 1.68, 1.76, "VN_DARKM", .008)
    for s in (-1, 1):
        disc(m, -3.79, -3.7, s * .87, 1.2, .135, "VN_STEEL")
        disc(m, -3.8, -3.76, s * .87, 1.2, .108, "HEADLAMP")
        disc(m, -3.77, -3.7, s * .87, 1.47, .06, "VN_STEEL", 14)
        disc(m, -3.782, -3.75, s * .87, 1.47, .046, "VN_GOLDPAINT", 14)
        m.tube([(-3.86, s * .62, .5), (-3.9, s * .62, .42), (-3.86, s * .62, .36), (-3.8, s * .62, .42)], .018, "VN_STEEL", 6)
    detail.bevel_box(m, -3.85, -3.62, -1.21, 1.21, .5, .78, "FU_PAINT", .03, GRIMY)
    m.box(-3.856, -3.84, -.27, .27, .57, .7, "VN_PAPER")
    if fine:
        for yy in (-1.05, -.5, .5, 1.05):
            m.tube([(-3.862, yy, .64), (-3.84, yy, .64)], .022, "VN_STEEL", 6)
        detail.bevel_box(m, -3.82, -3.5, -1.0, 1.0, .8, .83, "VN_TREAD", .008)
    # Roof, a peak over the glass, lamps on it, a horn; the rear wall.
    e = (3, 2, 1, 1)[detail.LOD]
    ring = lambda k: (TOP - .1 + .1 * math.sin(math.pi / 2 * k / e), .1 * (1 - math.cos(math.pi / 2 * k / e)))
    a = nose(TOP - .1)
    b = half(TOP - .1)
    plan = lambda o: [(a + .14 + o, -b + o), (BACK - o, -b + o), (BACK - o, b - o), (a + .14 + o, b - o), (a + o + .04, b - .05 - o * .6), (a + o, b - .14), (a + o, -b + .14), (a + o + .04, -b + .05 + o * .6)]
    for k in range(e):
        (z0, o0), (z1, o1) = ring(k), ring(k + 1)
        p0, p1 = plan(o0), plan(o1)
        for q in range(8):
            r = (q + 1) % 8
            m.face([(*p0[q], z0), (*p0[r], z0), (*p1[r], z1), (*p1[q], z1)], "FU_PAINT", smooth=True)
    p1 = plan(ring(e)[1])
    m.face([(*q, TOP) for q in p1], "FU_PAINT")
    if fine:
        for yy in (-.66, -.22, .22, .66):  # pressed ribs
            detail.bevel_box(m, -3.2, BACK - .2, yy - .05, yy + .05, TOP - .005, TOP + .018, "FU_PAINT", .01)
        m.face([(a - .01, -.98, 2.74), (a - .2, -.94, 2.66), (a - .2, .94, 2.66), (a - .01, .98, 2.74)][::-1], "VN_DARKM")
        m.face([(a - .01, -.98, 2.75), (a - .2, -.94, 2.67), (a - .2, .94, 2.67), (a - .01, .98, 2.75)], "VN_DARKM")
        for yy in (-.7, 0, .7):
            detail.bevel_box(m, -3.3, -3.16, yy - .07, yy + .07, TOP - .01, TOP + .06, "VN_DARKM", .015)
        m.tube([(-3.1, .42, TOP + .06), (-2.8, .42, TOP + .06)], [.075, .025], "VN_STEEL", 12)
    m.face([(BACK, y, z) for y, z in ((-half(.8), .8), (half(.8), .8), (half(BELT), BELT), (b, TOP - .1), (-b, TOP - .1), (-half(BELT), BELT))], "FU_PAINT")
    m.box(BACK - .01, BACK + .012, -.45, .45, 2.05, 2.5, "AV_GLASS")
    m.face([(-3.6, -1.1, .82), (-3.6, 1.1, .82), (BACK, 1.1, .82), (BACK, -1.1, .82)], "VN_DARKM")
    m.box(-3.3, BACK - .1, -.55, .55, .55, .9, "VN_DARKM")  # the engine, seen from below


def frame(m):
    fine = detail.LOD < 2
    for s in (-1, 1):
        y = s * .42
        m.box(-3.6, 3.56, y - .04, y + .04, .7, .92, "VN_DARKM")
        if fine:
            for x in (1.4, 2.7, AXLE):  # springs
                for k in range(4):
                    m.box(x - .5 + .1 * k, x + .5 - .1 * k, s * .56 - .04, s * .56 + .04, .68 - .035 * k, .71 - .035 * k, "VN_STEEL")
                m.bar((x, s * .56, .5), (x, s * .56, .75), .03, "VN_DARKM")
    for x in (-1.6, -.4, .7, 2.05, 3.4):
        m.box(x - .04, x + .04, -.4, .4, .74, .9, "VN_DARKM")
    for x in (1.4, 2.7, AXLE):
        m.tube([(x, -1.0, HUB), (x, 1.0, HUB)], .07, "VN_DARKM", 10)
        if x > 0:
            m.ball(x, 0, HUB, .17, .2, .19, "VN_DARKM", 12, 8)
    m.tube([(-1.95, 0, .72), (.2, 0, .68), (2.7, 0, HUB)], .045, "VN_STEEL", 8)
    # Tank on one side, air bottles and batteries on the other, a wheel to spare.
    m.tube([(-1.62, .9, .62), (-.55, .9, .62)], .26, "VN_STEEL", 24)
    for x in (-1.35, -.82):
        m.tube([(x - .025, .9, .62), (x + .025, .9, .62)], .272, "VN_DARKM", 24)
    m.tube([(-1.5, .9, .86), (-1.5, .9, .93)], .06, "VN_DARKM", 12)
    for z in (.5, .76):
        m.tube([(-.95, -.95, z), (-.25, -.95, z)], .1, "VN_DARKM", 14)
    detail.bevel_box(m, -1.62, -1.08, -1.16, -.62, .46, .9, "FU_PAINT", .02, GRIMY)
    if fine:
        for x in (-1.5, -1.2):
            detail.bevel_box(m, x - .03, x + .03, -1.18, -1.15, .72, .82, "VN_STEEL", .006)
    # Guards against being run under, and mud flaps.
    for s in (-1, 1):
        if detail.LOD < 3:
            for z in (.52, .74):
                m.box(.0, .72, s * 1.17 - .015, s * 1.17 + .015, z - .04, z + .04, "VN_STEEL")
        m.box(3.28, 3.3, s * .95 - .28, s * .95 + .28, .2, .9, "AV_TYRE")
        for x in (1.4, 2.7):
            arc = [(x + .64 * math.cos(q), HUB + .02 + .5 * math.sin(q)) for q in (math.radians(35 + 110 * k / 8) for k in range(9))]
            for (x0, z0), (x1, z1) in zip(arc, arc[1:]):
                p = [(x0, s * 1.22, z0 + .1), (x1, s * 1.22, z1 + .1), (x1, s * .66, z1 + .1), (x0, s * .66, z0 + .1)]
                z = [(a, b, c - .012) for a, b, c in p]
                m.face(p[::-1] if s > 0 else p, "FU_PAINT", GRIMY)
                m.face(z if s > 0 else z[::-1], "VN_DARKM")
    # The exhaust goes up behind the cab in a pierced shield.
    m.tube([(-1.78, -.95, .7), (-1.78, -.95, 2.98), (-1.74, -.95, 3.08), (-1.66, -.95, 3.13)], .055, "RUST", 14)
    m.tube([(-1.78, -.95, 1.5), (-1.78, -.95, 2.5)], .085, "VN_STEEL", 16)
    if fine:
        for q in range(9):
            for g in (150, 200, 250, 330, 30):
                b = math.radians(g)
                x, y, z = -1.78 + .087 * math.cos(b), -.95 + .087 * math.sin(b), 1.58 + .105 * q
                m.box(x - .012, x + .012, y - .012, y + .012, z, z + .05, "DARK")


def bed(m, r):
    fine = detail.LOD < 2
    a, b, w, z = -1.6, 3.6, 1.24, 1.16
    for k in range((9, 9, 5, 0)[detail.LOD]):  # bearers, then the boards
        x = a + .2 + (b - a - .4) * k / max((9, 9, 5, 1)[detail.LOD] - 1, 1)
        m.box(x - .035, x + .035, -w + .05, w - .05, .93, z - .05, "VN_DARKM")
    n = (12, 12, 4, 1)[detail.LOD]
    for k in range(n):
        y0, y1 = -w + .03 + (2 * w - .06) * k / n, -w + .03 + (2 * w - .06) * (k + 1) / n
        c = r.uniform(.78, 1.1)
        m.box(a, b, y0 + .004, y1 - .004, z - .05, z, "PLANKS", (c, c, c * .97))
    for s in (-1, 1):
        y = s * w
        m.box(a, b, min(y, y + s * .035), max(y, y + s * .035), .98, z - .01, "FU_PAINT", GRIMY)
        for g in range(3):  # three flaps to a side, ribs pressed into each, a rail on top, hinges and latches
            x0, x1 = a + .06 + (b - a - .06) * g / 3, a + (b - a - .06) * (g + 1) / 3
            ribs = (6, 6, 3, 0)[detail.LOD]
            pts = [(x0, 0)]
            for k in range(ribs):
                c = x0 + (x1 - x0) * (k + .5) / ribs
                q = (x1 - x0) / ribs
                pts += [(c - .3 * q, 0), (c - .22 * q, .03), (c + .22 * q, .03), (c + .3 * q, 0)]
            pts.append((x1, 0))
            for (p0, o0), (p1, o1) in zip(pts, pts[1:]):
                for zz in range(3 if fine else 1):
                    n = 3 if fine else 1
                    h0, h1 = z + .02 + .54 * zz / n, z + .02 + .54 * (zz + 1) / n
                    f = [(p0, y + s * (o0 + .01), h0), (p1, y + s * (o1 + .01), h0), (p1, y + s * (o1 + .01), h1), (p0, y + s * (o0 + .01), h1)]
                    m.face(f if s < 0 else f[::-1], "FU_PAINT")
            i = [(x0, y - s * .012, z + .02), (x1, y - s * .012, z + .02), (x1, y - s * .012, z + .56), (x0, y - s * .012, z + .56)]
            m.face(i[::-1] if s < 0 else i, "FU_PAINT", (.7, .7, .7))
            detail.bevel_box(m, x0, x1, y - .025 + s * .01, y + .025 + s * .01, z + .55, z + .61, "FU_PAINT", .01)
            if fine:
                for x in (x0 + .25, x1 - .25):
                    m.tube([(x - .07, y + s * .05, z - .01), (x + .07, y + s * .05, z - .01)], .018, "VN_STEEL", 6)
                for x in (x0 + .05, x1 - .05):
                    detail.bevel_box(m, x - .02, x + .02, min(y + s * .04, y + s * .065), max(y + s * .04, y + s * .065), z + .38, z + .52, "VN_STEEL", .006)
        for g in range(4):  # posts
            x = a + .03 + (b - a - .06) * g / 3
            detail.bevel_box(m, x - .035, x + .035, y - .05 + s * .01, y + .05 + s * .01, .98, z + .64, "VN_DARKM", .01)
    m.box(b - .03, b, -w + .06, w - .06, z + .02, z + .56, "FU_PAINT")
    if fine:
        for k in range(7):
            y = -w + .2 + (2 * w - .4) * k / 6
            detail.bevel_box(m, b - .01, b + .025, y - .05, y + .05, z + .05, z + .52, "FU_PAINT", .008)
    m.box(b - .04, b + .03, -w + .06, w - .06, z + .55, z + .6, "FU_PAINT")
    # The rack behind the cab.
    m.box(a, a + .04, -w + .02, w - .02, z, z + .6, "FU_PAINT")
    for y in (-1.15, -.4, .4, 1.15):
        m.tube([(a + .02, y, z), (a + .02, y, z + 1.15)], .024, "VN_DARKM", 8)
    for h in (.75, .95, 1.15):
        m.tube([(a + .02, -1.17, z + h), (a + .02, 1.17, z + h)], .02, "VN_DARKM", 8)
    # Tail: lamps in a beam, a plate.
    detail.bevel_box(m, 3.54, 3.61, -1.1, 1.1, .82, .97, "VN_DARKM", .012)
    for s in (-1, 1):
        m.box(3.605, 3.64, s * .92 - .14, s * .92 + .14, .845, .945, "TAILLAMP")
    m.box(3.608, 3.62, -.26, .26, .84, .95, "VN_PAPER")


def crate(m, r, x, y, z, w, d, h):
    """Boards on a frame, no two of one tone."""
    fine = detail.LOD < 2
    m.box(x - w / 2 + .02, x + w / 2 - .02, y - d / 2 + .02, y + d / 2 - .02, z + .02, z + h - .02, "PLANKS", (.45, .43, .4))
    n = max(2, round(h / .16)) if fine else 1
    for k in range(n):
        a, b = z + h * k / n + .005, z + h * (k + 1) / n - .005
        for s in (-1, 1):
            c = (r.uniform(.8, 1.2),) * 3
            m.box(x - w / 2, x + w / 2, y + s * d / 2 - .012, y + s * d / 2 + .012, a, b, "PLANKS", c)
            m.box(x + s * w / 2 - .012, x + s * w / 2 + .012, y - d / 2, y + d / 2, a, b, "PLANKS", c)
    q = max(2, round(d / .15)) if fine else 1
    for k in range(q):
        m.box(x - w / 2, x + w / 2, y - d / 2 + d * k / q + .004, y - d / 2 + d * (k + 1) / q - .004, z + h - .02, z + h + .004, "PLANKS", (r.uniform(.8, 1.2),) * 3)
    if fine:
        for sx in (-1, 1):
            for sy in (-1, 1):
                px, py = x + sx * (w / 2 - .035), y + sy * (d / 2 + .02)
                m.box(px - .035, px + .035, py - .012, py + .012, z, z + h, "PLANKS", (.7, .68, .64))


def load(m, r):
    z = 1.16
    crate(m, r, -1.0, -.5, z, .95, 1.0, .78)
    crate(m, r, -1.02, .6, z, .9, .85, .56)
    crate(m, r, -1.05, .58, z + .565, .62, .6, .42)
    crate(m, r, .1, -.62, z, .9, .8, .5)
    for x, y in ((.02, .72), (.02, .14), (.62, .72), (.62, .14)):
        detail.turned(m, x, y, z, [(.275, 0), (.29, .015), (.28, .03), (.28, .28), (.293, .3), (.28, .32), (.28, .57), (.293, .59), (.28, .61), (.28, .85), (.29, .87), (.27, .88), (.26, .86), (.0, .86)], "FU_PAINT" if x < .3 else "RUST", 24)
        if detail.LOD < 2:
            m.tube([(x + .15, y, z + .86), (x + .15, y, z + .885)], .035, "VN_STEEL", 10)
    for k, (x, y, h) in enumerate(((1.5, -.75, .0), (1.5, -.1, .0), (1.5, .6, .0), (2.3, -.7, .0), (2.32, -.02, .0), (2.3, .66, .0), (1.6, -.4, .24), (1.65, .3, .24), (2.3, -.35, .24), (2.3, .35, .24), (3.05, -.5, .0), (3.05, .5, .0), (2.0, .0, .47))):
        tilt = r.uniform(-.12, .12)

        def at(u, v, x=x, y=y, h=h, tilt=tilt, k=k):  # a sack: a cushion with the corners pulled out
            g, e = TAU * u, math.pi * (v - .5)
            f = lambda q, p: math.copysign(abs(q) ** p, q)
            ax, ay = .42 * f(math.cos(g), .42) * f(math.cos(e), .32), .30 * f(math.sin(g), .42) * f(math.cos(e), .32)
            end = abs(ax) / .42
            ay *= 1 - .16 * end ** 6 + .05 * math.sin(11 * ax + 3 * k)
            dz = .125 * f(math.sin(e), .75) * (1 - .55 * end ** 4) * (1 + .12 * math.sin(8 * ax + k) * math.cos(10 * ay + 2 * k) + .05 * math.sin(31 * ay + 9 * ax))
            return x + ax - tilt * ay, y + ay + tilt * ax, z + h + .13 + dz
        c = r.uniform(.8, 1.1)
        m.grid(at, (40, 20, 8, 6)[detail.LOD], (16, 8, 4, 4)[detail.LOD], "VN_SACK", (c, c, c * .96))
        if detail.LOD < 2:  # sewn shut at both ends
            for s in (-1, 1):
                p = [(s * (.415 + .012 * math.sin(q * 2.1 + k)), -.2 + .4 * q / 6) for q in range(7)]
                m.tube([(x + a - tilt * b, y + b + tilt * a, z + h + .13 + .01 * math.sin(3 * b + k)) for a, b in p], [.012, .022, .02, .024, .02, .022, .012], "VN_SACK", 6, (c * .8, c * .8, c * .76))
    if detail.LOD < 3:
        for x, h in ((-1.02, 1.02), (.1, .93), (1.9, .78)):  # lashed down
            m.tube([(x, -1.27, z + .1), (x, -1.2, z + .6), (x + .02, -.95, z + h - .1), (x, -.4, z + h), (x + .03, .4, z + h), (x, .98, z + h - .12), (x, 1.2, z + .6), (x, 1.27, z + .1)], .014, "ROPE", 6)


def lorry():
    m = Mesh()
    r = random.Random(1041)
    frame(m)
    for x, twin in ((AXLE, False), (1.4, True), (2.7, True)):
        for s in (-1, 1):
            wheel(m, x, s, twin)
    cab(m)
    bed(m, r)
    load(m, r)
    return m
