"""Robotics facility kit: walls, doors, roof and launch deck (docs/design/robotics-facility.md)."""
import math

from mathutils import Matrix

import atlas
from rflib import Piece, R, T

SLOPE = 20.0
TAN = math.tan(math.radians(SLOPE))
COS = math.cos(math.radians(SLOPE))
Z0 = 0.35            # the sheet's height over the wall top at the wall's middle line
BAY_HINGE = (0.0, 2.56)   # y, z of the bay door's tilt axis
LIFT = 0.80          # how far the ridge monitor stands above the main slope
WAVES = 12
HT = 0.125           # half the wall's thickness
PIECES = {}


def piece(name, size=(1, 1), kind="wall", **kw):
    def deco(fn):
        def make():
            p = Piece(name, size, **{k: v for k, v in kw.items() if k in ("u0", "seed")})
            p.kind = kind
            fn(p)
            return p
        PIECES[name] = (make, kind, list(size))
        return fn
    return deco


# ---------------------------------------------------------------- walls
def wall_slab(p, x0=-0.5, x1=0.5, holes=(), z0=0.0, z1=3.0):
    """Block wall: outside face at -Y in the outdoor render, inside in painted block. holes: (x0, z0, x1, z1)."""
    xs = sorted({x0, x1, *[h[0] for h in holes], *[h[2] for h in holes]})
    zs = sorted({z0, z1, *[h[1] for h in holes], *[h[3] for h in holes]})
    solid = {}
    for i in range(len(xs) - 1):
        for k in range(len(zs) - 1):
            cx, cz = (xs[i] + xs[i + 1]) / 2, (zs[k] + zs[k + 1]) / 2
            solid[(i, k)] = not any(h[0] < cx < h[2] and h[1] < cz < h[3] for h in holes)
    old, p.scatter = p.scatter, 0.0
    for (i, k), s in solid.items():
        if not s:
            continue
        a, b, c, d = xs[i], xs[i + 1], zs[k], zs[k + 1]
        p.add([(a, -HT, c), (b, -HT, c), (b, -HT, d), (a, -HT, d)], [(0, 1, 2, 3)], "RF_WallExt")
        p.add([(a, HT, c), (b, HT, c), (b, HT, d), (a, HT, d)], [(3, 2, 1, 0)], "RF_WallInt")
        for (ii, kk), quad in (((i - 1, k), [(a, -HT, c), (a, HT, c), (a, HT, d), (a, -HT, d)]), ((i + 1, k), [(b, HT, c), (b, -HT, c), (b, -HT, d), (b, HT, d)]),
                               ((i, k - 1), [(a, -HT, c), (b, -HT, c), (b, HT, c), (a, HT, c)]), ((i, k + 1), [(a, HT, d), (b, HT, d), (b, -HT, d), (a, -HT, d)])):
            if not solid.get((ii, kk), False):
                m = "RF_WallInt" if holes and 0 <= ii < len(xs) - 1 and 0 <= kk < len(zs) - 1 else "RF_WallExt"
                p.add(quad, [(3, 2, 1, 0)], m)
    p.scatter = old


def plinth(p, x0=-0.5, x1=0.5):
    """The concrete footing band the blocks stand on, a drip groove above it, a skirting inside."""
    with p.structure():
        p.prism([(-0.205, 0.0), (-0.12, 0.0), (-0.12, 0.42), (-0.175, 0.42), (-0.205, 0.39)], x1 - x0, "RF_Concrete",
                T((x0 + x1) / 2, 0, 0) @ _yz(), ch=0.006)
    p.box(((x0 + x1) / 2, HT + 0.008, 0.055), (x1 - x0, 0.016, 0.11), "RF_Concrete", 0.003)


def _yz():
    """Turns a prism's (x, z) profile into (y, z) with its depth along X."""
    return Matrix(((0, 1, 0, 0), (1, 0, 0, 0), (0, 0, 1, 0), (0, 0, 0, 1)))


def girt(p, x0=-0.5, x1=0.5):
    """Sage channel along the wall's head, outside and in."""
    L, c = x1 - x0, (x0 + x1) / 2
    with p.structure():
        p.box((c, -HT - 0.028, 2.90), (L, 0.056, 0.012), "RF_Sage", 0.002)
        p.box((c, -HT - 0.028, 2.99), (L, 0.056, 0.012), "RF_Sage", 0.002)
        p.box((c, -HT - 0.006, 2.945), (L, 0.012, 0.10), "RF_Sage", 0.002)
        p.box((c, HT + 0.006, 2.945), (L, 0.012, 0.10), "RF_Sage", 0.002)
    for x in (x0 + 0.25, x1 - 0.25):
        p.bolt((x, -HT - 0.012, 2.945), (0, -1, 0), 0.012)


def conduit(p, x0=-0.5, x1=0.5, z=2.62, y=HT + 0.03, n=2, mat="RF_Galv"):
    for i in range(n):
        zz = z - i * 0.055
        p.tube([(x0, y, zz), (x1, y, zz)], 0.0125, mat, 8, bend=0)
    p.box((x0 + 0.5, y - 0.012, z - 0.0275 * (n - 1)), (0.03, 0.008, 0.055 * n + 0.03), "RF_Galv", 0.001)


@piece("RF_W_Block_A", u0=0.0)
def _(p):
    wall_slab(p); plinth(p); girt(p); conduit(p)


@piece("RF_W_Block_B", u0=1.0)
def _(p):
    wall_slab(p); plinth(p); girt(p); conduit(p)
    p.box((0.18, HT + 0.03, 1.32), (0.12, 0.05, 0.17), "RF_Galv", 0.004)
    p.box((0.18, HT + 0.058, 1.32), (0.05, 0.012, 0.08), "RF_Plastic", 0.004)
    p.tube([(0.18, HT + 0.03, 1.40), (0.18, HT + 0.03, 2.60)], 0.0125, "RF_Galv", 8, bend=0)


@piece("RF_W_Block_C", u0=2.0)
def _(p):
    wall_slab(p); plinth(p); girt(p); conduit(p)
    for k in range(5):                                        # a vent brick, painted in with the wall
        p.box((0.1, -HT - 0.004, 2.42 + k * 0.034), (0.30, 0.02, 0.010), "RF_Concrete", 0.002)
    p.box((0.1, -HT - 0.001, 2.49), (0.36, 0.006, 0.21), "RF_Dark", 0.001)


@piece("RF_W_Block_D", u0=3.0)
def _(p):
    """Outside services: meter box, two conduits up to the eaves, a wall lamp."""
    wall_slab(p); plinth(p); girt(p); conduit(p)
    p.box((-0.05, -HT - 0.10, 1.32), (0.46, 0.20, 0.66), "RF_Graphite", 0.008)
    p.box((-0.05, -HT - 0.206, 1.32), (0.41, 0.014, 0.61), "RF_Graphite", 0.006)
    p.cyl((0.10, -HT - 0.21, 1.32), (0.10, -HT - 0.235, 1.32), 0.014, "RF_Steel", 10)
    for z in (1.12, 1.52):
        p.cyl((-0.262, -HT - 0.20, z - 0.03), (-0.262, -HT - 0.20, z + 0.03), 0.009, "RF_Steel", 8, ch=0.001)
    p.sheet((-0.12, -HT - 0.2145, 1.50), (0.16, 0.08), (0, 0), "RF_Labels", atlas.label("plate"))
    for x in (-0.18, 0.06):
        p.tube([(x, -HT - 0.06, 1.66), (x, -HT - 0.06, 2.88)], 0.02, "RF_Galv", 10, bend=0)
        p.box((x, -HT - 0.03, 2.2), (0.07, 0.05, 0.03), "RF_Galv", 0.002)
        p.tube([(x, -HT - 0.06, 0.02), (x, -HT - 0.06, 0.98)], 0.02, "RF_Galv", 10, bend=0)


def louvre(p, x0, x1, z0, z1, n, part=True):
    """Teak blades in a sage steel frame, insect mesh behind."""
    w, c, h = x1 - x0, (x0 + x1) / 2, z1 - z0
    with p.structure():
        for z, s in ((z0 + 0.025, 1), (z1 - 0.025, 1)):
            p.box((c, 0, z), (w, 0.30, 0.05), "RF_Sage", 0.004)
        for x in (x0 + 0.025, x1 - 0.025):
            p.box((x, 0, (z0 + z1) / 2), (0.05, 0.30, h - 0.10), "RF_Sage", 0.004)
        p.box((c, -0.02, (z0 + z1) / 2), (0.035, 0.12, h - 0.10), "RF_Sage", 0.004)
    p.box((c, -0.17, z0 - 0.012), (w + 0.06, 0.12, 0.03), "RF_Concrete", 0.006, rot=(8, 0, 0))          # sill
    if part:
        p.part("Blades", (c, -0.03, (z0 + z1) / 2))
    step = (h - 0.12) / n
    for i in range(n):
        z = z0 + 0.06 + step * (i + 0.5)
        for a, b in ((x0 + 0.055, c - 0.022), (c + 0.022, x1 - 0.055)):
            p.box(((a + b) / 2, -0.03, z), (b - a, 0.115, 0.017), "RF_Teak", 0.004, rot=(38 + p.rng.uniform(-3, 3), 0, 0))
    p.body()
    k = 26                                                    # mesh: fine wires, close enough to read as a screen
    for i in range(1, k):
        x = x0 + 0.05 + (w - 0.1) * i / k
        p.box((x, 0.075, (z0 + z1) / 2), (0.0028, 0.0028, h - 0.1), "RF_Dark", 0)
    kz = int((h - 0.1) / 0.035)
    for i in range(1, kz):
        p.box((c, 0.078, z0 + 0.05 + (h - 0.1) * i / kz), (w - 0.1, 0.0028, 0.0028), "RF_Dark", 0)


def louvre_wall(p):
    z0, z1 = 1.3, 2.5
    wall_slab(p, holes=[(-0.44, z0, 0.44, z1)]); plinth(p); girt(p); conduit(p, z=2.68)
    louvre(p, -0.44, 0.44, z0, z1, 10)


@piece("RF_W_Louvre_A", u0=0.0)
def _(p):
    louvre_wall(p)


@piece("RF_W_Louvre_B", u0=2.0)
def _(p):
    louvre_wall(p)


@piece("RF_W_Window", u0=1.0)
def _(p):
    z0, z1 = 0.95, 2.45
    wall_slab(p, holes=[(-0.46, z0, 0.46, z1)]); plinth(p); girt(p); conduit(p, z=2.68)
    with p.structure():
        for z in (z0 + 0.03, z1 - 0.03):
            p.box((0, -0.01, z), (0.92, 0.17, 0.06), "RF_Sage", 0.004)
        for x in (-0.43, 0.43):
            p.box((x, -0.01, (z0 + z1) / 2), (0.06, 0.17, z1 - z0 - 0.12), "RF_Sage", 0.004)
        p.box((0, -0.02, z0 + 0.98), (0.80, 0.07, 0.035), "RF_Sage", 0.003)
        p.box((0, -0.02, z0 + 0.52), (0.028, 0.06, 0.88), "RF_Sage", 0.003)
    p.box((0, -0.17, z0 - 0.012), (0.98, 0.13, 0.035), "RF_Concrete", 0.006, rot=(8, 0, 0))
    p.box((0, 0.17, z0 - 0.01), (0.96, 0.12, 0.03), "RF_Teak", 0.005)
    p.part("Glass", (0, -0.02, z0))
    p.box((0, -0.02, (z0 + z1) / 2), (0.82, 0.006, z1 - z0 - 0.10), "RF_Glass", 0)
    p.body()


def column(p, x=0.0, side=1, depth=0.20, w=0.20, y=None):
    """A portal column: H section standing on the wall's inside, base plate and bolts, on a concrete pad."""
    y = HT + depth / 2 + 0.005 if y is None else y
    with p.structure():
        p.box((x, y, 0.03), (w + 0.14, depth + 0.10, 0.06), "RF_Concrete", 0.008)
        p.box((x, y, 0.07), (w + 0.08, depth + 0.06, 0.02), "RF_Sage", 0.003)
        for s in (-1, 1):
            p.box((x, y + s * (depth / 2 - 0.007), 1.55), (w, 0.014, 2.94), "RF_Sage", 0.003)
        p.box((x, y, 1.55), (0.010, depth - 0.03, 2.94), "RF_Sage", 0.001)
        for z in (0.5, 1.5, 2.5):
            for s in (-1, 1):
                p.box((x + s * (w / 4), y, z), (w / 2 - 0.012, depth - 0.03, 0.010), "RF_Sage", 0.001)
    p.bolts([(x + a, y + b, 0.08) for a in (-w / 2 - 0.02, w / 2 + 0.02) for b in (-0.06, 0.06)], (0, 0, 1), 0.013)


def pilaster(p, x=0.0, w=0.24):
    with p.structure():
        p.box((x, -HT - 0.035, 1.71), (w, 0.07, 2.58), "RF_Sage", 0.005)
        p.box((x, -HT - 0.045, 0.21), (w + 0.12, 0.12, 0.42), "RF_Concrete", 0.012)
        p.box((x, -HT - 0.045, 0.43), (w + 0.05, 0.10, 0.02), "RF_Sage", 0.003)
    p.bolts([(x + a, -HT - 0.07, z) for a in (-w / 2 + 0.03, w / 2 - 0.03) for z in (0.62, 1.3, 2.0, 2.8)], (0, -1, 0), 0.012)


def downpipe(p, x=0.0):
    y = -HT - 0.07 - 0.055
    p.tube([(x, y, 3.0), (x, y, 0.30), (x, y - 0.14, 0.16)], 0.043, "RF_Galv", 14, bend=0.08)
    for z in (0.75, 1.75, 2.72):
        p.cyl((x, y, z - 0.014), (x, y, z + 0.014), 0.049, "RF_Galv", 14, ch=0.002)
        p.box((x, y + 0.045, z), (0.13, 0.012, 0.028), "RF_Galv", 0.002)


@piece("RF_W_Post", u0=3.0)
def _(p):
    wall_slab(p); plinth(p); girt(p); pilaster(p); column(p); conduit(p, -0.5, -0.12); conduit(p, 0.12, 0.5)
    p.tube([(-0.12, HT + 0.03, 2.62), (-0.12, HT + 0.23, 2.62), (0.12, HT + 0.23, 2.62), (0.12, HT + 0.03, 2.62)], 0.0125, "RF_Galv", 8, bend=0.03)
    downpipe(p, 0.0)


@piece("RF_W_Corner", u0=0.5)
def _(p):
    """Outside corner of the south and west walls; turned round for the others."""
    wall_slab(p, -HT, 0.5)
    with p.at(R(0, 0, -90)):
        wall_slab(p, -0.5, -HT + 0.25)
    plinth(p, -0.205, 0.5)
    with p.at(R(0, 0, -90)):
        plinth(p, -0.5, 0.205)
    with p.structure():
        p.box((-HT - 0.02, -HT + 0.06, 1.71), (0.04, 0.26, 2.58), "RF_Sage", 0.004)
        p.box((-HT + 0.06, -HT - 0.02, 1.71), (0.26, 0.04, 2.58), "RF_Sage", 0.004)
    girt(p, -HT - 0.056, 0.5)
    with p.at(R(0, 0, -90)):
        girt(p, -0.5, HT + 0.056)
    column(p, HT + 0.105)
    p.bolts([(-HT + 0.12, -HT - 0.04, z) for z in (0.62, 1.3, 2.0, 2.7)], (0, -1, 0), 0.012)
    p.bolts([(-HT - 0.04, -HT + 0.12, z) for z in (0.62, 1.3, 2.0, 2.7)], (-1, 0, 0), 0.012)


@piece("RF_W_Jamb", u0=1.5)
def _(p):
    """Beside the big opening: post, door track up both faces, sign and lamp outside."""
    wall_slab(p); plinth(p); girt(p); pilaster(p, 0, 0.30); column(p)
    p.sheet((0, -HT - 0.0725, 1.72), (0.27, 0.135), (0, 0), "RF_Labels", atlas.label("warn"))
    downpipe(p, 0.30)
    lamp(p, (-0.28, -HT, 2.52))


def lamp(p, c):
    """Bulkhead lamp in a cage under a small hood."""
    x, y, z = c
    p.box((x, y - 0.018, z), (0.15, 0.036, 0.20), "RF_Graphite", 0.01)
    p.lathe([(0.052, 0.0), (0.056, 0.03), (0.052, 0.07), (0.035, 0.105), (0.004, 0.118)], "RF_Light", 16, T(x, y - 0.036, z - 0.02) @ R(90, 0, 0))
    for a in range(0, 180, 45):
        q = [(0.066 * math.cos(math.radians(a)) * s, 0.066 * math.sin(math.radians(a)) * s) for s in (1, 1, 0.55, -0.55, -1, -1)]
        d = (0.034, 0.10, 0.165, 0.165, 0.10, 0.034)
        p.tube([(x + q[i][0], y - d[i], z - 0.02 + q[i][1]) for i in range(6)], 0.004, "RF_Dark", 6)
    p.prism([(-0.10, 0), (0.10, 0), (0.10, 0.012), (-0.10, 0.012)], 0.16, "RF_Sage", T(x, y - 0.08, z + 0.085) @ R(12, 0, 0), ch=0.003)
    p.light((x, y - 0.22, z - 0.05), 14, 0.10)


@piece("RF_W_Sign", u0=2.0)
def _(p):
    """Block wall with the bay board outside and a cable tray inside."""
    wall_slab(p); plinth(p); girt(p)
    p.box((0, -HT - 0.018, 1.86), (0.92, 0.024, 0.46), "RF_Sage", 0.004)
    p.sheet((0, -HT - 0.0315, 1.86), (0.88, 0.42), (0, 0), "RF_Labels", atlas.label("bay1"))
    p.bolts([(a, -HT - 0.03, b) for a in (-0.445, 0.445) for b in (1.65, 2.07)], (0, -1, 0), 0.007)
    conduit(p)


@piece("RF_W_Glass", u0=0.0)
def _(p):
    """Glazed partition: painted block dado, sage mullions, clear panes, a fascia above."""
    for y, s in ((-0.07, -1), (0.07, 1)):
        q = [(-0.5, y, 0), (0.5, y, 0), (0.5, y, 0.9), (-0.5, y, 0.9)]
        p.scatter = 0
        p.add(q, [(0, 1, 2, 3) if s < 0 else (3, 2, 1, 0)], "RF_WallInt")
        p.box((0, y + s * 0.008, 0.055), (1, 0.016, 0.11), "RF_Concrete", 0.003)
    with p.structure():
        p.box((0, 0, 0.92), (1, 0.20, 0.04), "RF_Teak", 0.005)
        p.box((0, 0, 2.62), (1, 0.09, 0.07), "RF_Sage", 0.004)
        p.box((0, 0, 1.98), (1, 0.06, 0.035), "RF_Sage", 0.003)
        for x in (-0.48, 0.48):
            p.box((x, 0, 1.78), (0.04, 0.09, 1.68), "RF_Sage", 0.003)
    p.box((0, 0, 2.83), (1, 0.075, 0.34), "RF_Cream", 0.003)
    p.part("Glass", (0, 0, 0.94))
    p.box((0, 0, 1.76), (0.94, 0.008, 1.64), "RF_Glass", 0)
    p.body()


# ---------------------------------------------------------------- doors
@piece("RF_D_Bay", kind="door", u0=0.0)
def _(p):
    """One metre of the wide tilt-up door: header and inside rails; the leaf tilts up and in about BAY_HINGE to lie flat under
    the roof, so the whole 6 m opening is clear (no posts between the metres)."""
    wall_slab(p, z0=2.62)
    girt(p)
    with p.structure():
        p.box((0, 0.10, 2.70), (1.0, 0.10, 0.16), "RF_Sage", 0.006)                        # header beam inside
        p.box((0, -HT - 0.02, 2.66), (1.0, 0.05, 0.10), "RF_Sage", 0.004)
        p.box((0, 1.28, 2.66), (0.05, 2.36, 0.045), "RF_Galv", 0.003)                      # rail the leaf hangs under
        p.box((0, 2.42, 2.78), (0.03, 0.03, 0.24), "RF_Galv", 0.003)
    p.box((0, 0.0, 0.004), (1.0, 0.20, 0.012), "RF_Steel", 0.003)
    p.bolts([(x, 0.155, 2.70) for x in (-0.4, -0.2, 0.2, 0.4)], (0, 1, 0), 0.010)
    p.part("Leaf", (0, 0, 0))
    p.scatter = 0
    for x in (-0.474, 0.474):                                                                # steel frame
        p.box((x, 0, 1.31), (0.044, 0.05, 2.58), "RF_Sage", 0.004)
    for z in (0.065, 0.90, 1.74, 2.575):
        p.box((0, 0, z), (0.906, 0.048, 0.07), "RF_Sage", 0.004)
    n = 40
    for z0, z1 in ((0.10, 0.865), (0.935, 1.705)):                                           # ribbed sheet infill
        prof = [(-0.012 - 0.008 * math.sin(2 * math.pi * i / 5), z0 + (z1 - z0) * i / n) for i in range(n + 1)]
        v = [(x, y, z) for y, z in prof for x in (-0.452, 0.452)]
        f = [(2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2) for i in range(n)]
        p.add(v, f, "RF_Galv")
        p.add([(x, y + 0.010, z) for x, y, z in v], [q[::-1] for q in f], "RF_Galv")
    p.box((0, 0, 2.157), (0.024, 0.036, 0.77), "RF_Sage", 0.003)                            # wired glass lights on top
    for x in (-0.232, 0.232):
        p.box((x, 0, 2.157), (0.444, 0.008, 0.77), "RF_Frost", 0.0)
    for x in (-0.474, 0.474):
        for z in (0.30, 1.30, 2.30):
            p.bolt((x, -0.026, z), (0, -1, 0), 0.008)
    p.box((0, 0.045, 1.10), (0.16, 0.03, 0.03), "RF_Graphite", 0.004)                       # pull handle
    p.box((0, 0, 0.014), (0.95, 0.036, 0.026), "RF_Rubber", 0.003)
    p.body()


@piece("RF_D_Main", kind="door", u0=2.0)
def _(p):
    wall_slab(p, holes=[(-0.47, 0.0, 0.47, 2.22)]); girt(p)
    with p.structure():
        for x in (-0.455, 0.455):
            p.box((x, 0, 1.11), (0.07, 0.30, 2.22), "RF_Sage", 0.005)
        p.box((0, 0, 2.195), (0.84, 0.30, 0.07), "RF_Sage", 0.005)
    p.box((0, 0, 0.008), (0.84, 0.30, 0.016), "RF_Steel", 0.004)
    # corrugated hood on two brackets, a lamp under it
    for x in (-0.42, 0.42):
        p.tube([(x, -HT, 2.42), (x, -0.78, 2.60)], 0.014, "RF_Sage", 8, bend=0)
        p.box((x, -0.45, 2.655), (0.035, 0.75, 0.035), "RF_Sage", 0.003, rot=(8, 0, 0))
    corrugated(p, -0.54, 0.54, [(-0.88, 2.62), (-0.10, 2.74)], 13, "RF_Roof", "RF_Galv")
    lamp(p, (0.0, -HT, 2.44))
    p.part("Leaf", (-0.42, -0.03, 0.02))
    p.box((0, -0.03, 1.09), (0.835, 0.05, 2.13), "RF_Sage", 0.006)
    for z, h in ((0.55, 0.75), (1.62, 0.90)):
        if h < 0.8:
            for k in range(7):
                p.box((0, -0.060, z - 0.27 + k * 0.09), (0.56, 0.018, 0.05), "RF_Teak", 0.004, rot=(30, 0, 0))
            p.box((0, -0.058, z), (0.62, 0.012, h), "RF_Dark", 0.003)
        else:
            p.box((0, -0.058, z), (0.44, 0.012, 0.62), "RF_Graphite", 0.004)
            p.box((0, 0.0, z), (0.44, 0.012, 0.62), "RF_Graphite", 0.004)
            for y, s in ((-0.064, -1), (0.006, 1)):                      # frosted wired pane, beads and screws, both sides
                p.box((0, y + s * 0.002, z), (0.37, 0.004, 0.55), "RF_Frost", 0)
                for k in range(1, 9):
                    p.box((-0.185 + k * 0.041, y + s * 0.0045, z), (0.0014, 0.0014, 0.55), "RF_Dark", 0)
                for k in range(1, 13):
                    p.box((0, y + s * 0.0045, z - 0.275 + k * 0.042), (0.37, 0.0014, 0.0014), "RF_Dark", 0)
                p.bolts([(a, y, z + b) for a in (-0.203, 0.203) for b in (-0.29, -0.1, 0.1, 0.29)], (0, s, 0), 0.006)
    for y, s in ((-0.055, -1), (-0.005, 1)):
        p.box((0.335, y + s * 0.006, 1.05), (0.05, 0.012, 0.20), "RF_Steel", 0.003)
        p.tube([(0.335, y, 1.08), (0.335, y + s * 0.055, 1.08), (0.21, y + s * 0.055, 1.08)], 0.009, "RF_Steel", 8, bend=0.015)
    for z in (0.3, 1.1, 1.95):
        p.cyl((-0.42, -0.062, z - 0.05), (-0.42, -0.062, z + 0.05), 0.011, "RF_Steel", 10, ch=0.002)
    p.box((0, -0.058, 0.13), (0.76, 0.008, 0.2), "RF_Steel", 0.002)
    p.box((0, -0.002, 0.13), (0.76, 0.008, 0.2), "RF_Steel", 0.002)                          # inside: kick plate, stiffeners, closer
    for z in (0.32, 0.86, 1.24):
        p.box((0, 0.000, z), (0.74, 0.014, 0.045), "RF_Sage", 0.004)
    for x in (-0.36, 0.28):
        p.box((x, 0.000, 0.60), (0.045, 0.014, 0.52), "RF_Sage", 0.004)
    p.bolts([(x, 0.002, z) for x in (-0.35, -0.12, 0.12, 0.35) for z in (0.06, 0.20)], (0, 1, 0), 0.006)
    p.box((-0.26, 0.018, 2.06), (0.24, 0.05, 0.06), "RF_Graphite", 0.008)
    p.body()


@piece("RF_D_Inner", kind="door", u0=1.0)
def _(p):
    with p.structure():
        for x in (-0.46, 0.46):
            p.box((x, 0, 1.31), (0.08, 0.13, 2.62), "RF_Sage", 0.004)
        p.box((0, 0, 2.17), (0.84, 0.13, 0.07), "RF_Sage", 0.004)
    p.box((0, 0, 2.62), (1, 0.09, 0.07), "RF_Sage", 0.004)
    p.box((0, 0, 2.83), (1, 0.075, 0.34), "RF_Cream", 0.003)
    p.box((0, 0, 2.395), (0.84, 0.05, 0.38), "RF_Cream", 0.003)
    p.part("Leaf", (-0.41, 0, 0.01))
    p.box((0, 0, 0.33), (0.82, 0.045, 0.62), "RF_Sage", 0.005)
    for x in (-0.365, 0.365):
        p.box((x, 0, 1.38), (0.09, 0.045, 1.48), "RF_Sage", 0.005)
    p.box((0, 0, 2.08), (0.64, 0.045, 0.09), "RF_Sage", 0.005)
    p.box((0, 0, 1.33), (0.64, 0.007, 1.42), "RF_Frost", 0)
    for z in (0.98, 1.68):
        p.box((0, 0, z), (0.64, 0.03, 0.035), "RF_Sage", 0.004)
    for s in (-1, 1):
        kick = [(x, s * 0.0225, z) for x in (-0.37, 0, 0.37) for z in (0.06, 0.60)]
        p.box((0, s * 0.024, 0.33), (0.78, 0.004, 0.58), "RF_Steel", 0.001)
        p.bolts([(x, s * 0.026, z) for x, _, z in kick], (0, s, 0), 0.006)
    for s in (-1, 1):
        p.tube([(0.33, s * 0.022, 0.92), (0.33, s * 0.07, 0.92), (0.33, s * 0.07, 1.32), (0.33, s * 0.022, 1.32)], 0.010, "RF_Steel", 8, bend=0.02)
    p.body()


# ---------------------------------------------------------------- roof
def corrugated(p, x0, x1, yz, waves, top, under, amp=0.009, seg=6, thick=0.006, uv=None):
    """Sheet from (y0, z0) to (y1, z1), waves across X; both sides."""
    n = waves * seg
    vt, vb = [], []
    for y, z in yz:
        for i in range(n + 1):
            x = x0 + (x1 - x0) * i / n
            dz = amp * math.sin(2 * math.pi * i / seg)
            vt.append((x, y, z + dz))
            vb.append((x, y, z + dz - thick))
    f, g = [], []
    for r in range(len(yz) - 1):
        for i in range(n):
            q = (r * (n + 1) + i, r * (n + 1) + i + 1, (r + 1) * (n + 1) + i + 1, (r + 1) * (n + 1) + i)
            f.append(q)
            g.append(q[::-1])
    p.add(vt, f, top)
    p.add(vb, g, under)
    e = []                                              # the sheet's lower cut edge
    for i in range(n):
        e.append((i, n + 1 + i, n + 2 + i, i + 1))
    p.add([vt[i] for i in range(n + 1)] + [vb[i] for i in range(n + 1)], e, under)


def rows_z(r, y):
    return Z0 + (r + y) * TAN


def purlin(p, r, y, lift, x0=-0.5, x1=0.5):
    z = rows_z(r, y) + lift - 0.012
    with p.at(T(0, y, z) @ R(SLOPE, 0, 0)), p.structure():
        L, c = x1 - x0, (x0 + x1) / 2
        p.box((c, 0, -0.065), (L, 0.004, 0.12), "RF_Sage", 0.0)
        p.box((c, 0.025, -0.008), (L, 0.05, 0.006), "RF_Sage", 0.001)
        p.box((c, -0.025, -0.122), (L, 0.05, 0.006), "RF_Sage", 0.001)


def rafter(p, r, lift, y0=-0.5, y1=0.5):
    d = 0.26
    off = -0.145 - d / 2 / COS
    with p.structure():
        p.ibeam((0, y0, rows_z(r, y0) + lift + off), (0, y1, rows_z(r, y1) + lift + off), 0.14, d, "RF_Sage", 0.009, 0.012)


def gable(p, r, side, lift, base):
    """Upright corrugated cladding closing the roof's end over the end wall (or the main slope, for the monitor)."""
    n, seg = 12, 6
    for s, off in ((1, 0.0), (-1, 0.008)):
        v, uv = [], []
        N = n * seg
        for i in range(N + 1):
            y = -0.5 + i / N
            x = side * (0.02 + 0.009 * math.sin(2 * math.pi * i / seg)) - side * off
            z0, z1 = base(y), rows_z(r, y) + lift - 0.02
            v += [(x, y, z0), (x, y, z1)]
        f = []
        for i in range(N):
            q = (2 * i, 2 * i + 2, 2 * i + 3, 2 * i + 1)
            flip = (side < 0) == (s > 0)
            f.append(q[::-1] if flip else q)
        uvs = [[((v[k][1] + r) / 4, 0.55 + v[k][2] / 7) for k in q] for q in f]
        p.add(v, f, "RF_Roof" if s > 0 else "RF_Cream", uvs if s > 0 else None)


def barge(p, r, side, lift, y0=-0.5, y1=0.5):
    x = side * 0.5 + side * 0.52
    a, b = (x, y0, rows_z(r, y0) + lift - 0.07), (x, y1, rows_z(r, y1) + lift - 0.07)
    m = T(x, (y0 + y1) / 2, (a[2] + b[2]) / 2) @ R(SLOPE, 0, 0)
    L = (y1 - y0) / COS
    with p.at(m):
        p.box((0, 0, 0), (0.022, L, 0.21), "RF_Sage", 0.003)
        p.box((-side * 0.06, 0, 0.102), (0.14, L, 0.006), "RF_Galv", 0.001)
        p.bolts([(side * 0.011, yy, 0.05) for yy in (-0.3, 0.3)], (side, 0, 0), 0.007)


def ridge(p, r, lift, x0, x1):
    z = rows_z(r, 0.5) + lift
    prof = [(-0.24, -0.24 * TAN + 0.016), (-0.06, -0.06 * TAN + 0.018), (-0.045, 0.02), (-0.03, 0.045), (0.0, 0.058)]
    v = []
    for x in (x0, x1):
        v += [(x, 0.5 + a, z + b) for a, b in prof]
    n = len(prof)
    p.add(v, [(i, n + i, n + i + 1, i + 1) for i in range(n - 1)], "RF_Galv")
    p.add([(a, b, c - 0.003) for a, b, c in v], [(i, i + 1, n + i + 1, n + i) for i in range(n - 1)], "RF_Galv")


def striplight(p, z, y=0.0):
    p.box((0, y, z), (0.98, 0.16, 0.055), "RF_Cream", 0.006)
    p.box((0, y, z - 0.034), (0.94, 0.11, 0.022), "RF_Light", 0.008)
    for x in (-0.36, 0.36):
        p.tube([(x, y, z + 0.03), (x, y, z + 0.42)], 0.004, "RF_Dark", 6, bend=0)
    p.tube([(0.44, y, z + 0.03), (0.44, y, z + 0.42)], 0.007, "RF_Rubber", 6, bend=0)
    p.light((0, y, z - 0.06), 26, 0.9)


def roof_piece(r, var, mon):
    """r: row from the eave (0..5). var: Mid, Frame, EndL (west), EndR. mon: '' or 'M' (under the ridge monitor)."""
    def fn(p):
        lift = LIFT if mon and r >= 4 else 0.0
        side = -1 if var == "EndL" else 1 if var == "EndR" else 0
        x0, x1 = (-1.0 if side < 0 else -0.5), (1.0 if side > 0 else 0.5)
        p.u0 = 2.0
        p.scatter = 1.0
        p.roof_y = r + 1.35
        y0, y1 = (-1.35 if r == 0 else -0.5), 0.5
        if mon and r == 4:
            y0 = -0.86
        top = "RF_Roof"
        corrugated(p, x0, x1, [(y0, rows_z(r, y0) + lift), (y1, rows_z(r, y1) + lift)], round(WAVES * (x1 - x0)), top, "RF_Galv")
        for y in ((-0.95, 0.0) if r == 0 else (0.0,)):
            purlin(p, r, y, lift, x0, x1)
            for i in range(int((x1 - x0) * 4)):
                x = x0 + 0.125 + 0.0208 + i * 0.25
                p.bolt((x, y, rows_z(r, y) + lift + 0.009), (0, -math.sin(math.radians(SLOPE)), COS), 0.009, "RF_Galv", 0.006)
        if var != "Mid":
            rafter(p, r, lift, -0.16 if r == 0 else y0 + (0.3 if mon and r == 4 else 0), y1)
        if r == 0:
            eave(p, var, x0, x1)
        if r in (5,):
            ridge(p, r, lift, x0, x1)
        if side:
            barge(p, r, side, lift, y0, y1)
            if not (mon and r >= 4):
                gable(p, r, side, lift, lambda y: 0.0)
        if mon and r >= 4:
            if side:
                gable(p, r, side, lift, lambda y: rows_z(r, y) - 0.02)
                corrugated(p, *( (-0.5, 0.0) if side < 0 else (0.0, 0.5)), [(-0.5, rows_z(r, -0.5)), (0.5, rows_z(r, 0.5))], 6, top, "RF_Galv")
                purlin(p, r, 0.0, 0.0, *((-0.5, 0.0) if side < 0 else (0.0, 0.5)))
                if r == 5:
                    ridge(p, r, 0.0, *((-0.5, 0.0) if side < 0 else (0.0, 0.5)))
            if r == 4:
                monitor_front(p, var, side)
    return fn


def monitor_front(p, var, side):
    """The upright band of teak louvres under the monitor's eave."""
    y = -0.5
    zb, zt = rows_z(4, y) + 0.02, rows_z(4, y) + LIFT - 0.13
    xa, xb = (0.0 if side < 0 else -0.5), (0.0 if side > 0 else 0.5)
    c, w = (xa + xb) / 2, xb - xa
    with p.structure():
        p.box((c, y, zb + 0.04), (w, 0.09, 0.08), "RF_Sage", 0.004)
        p.box((c, y, zt - 0.03), (w, 0.09, 0.06), "RF_Sage", 0.004)
        for x in ((xa, xb) if side else (-0.5,)):
            p.box((x, y, (zb + zt) / 2), (0.05, 0.10, zt - zb), "RF_Sage", 0.004)
        if var == "Frame" or side:
            p.box((0, y + 0.06, (zb + zt) / 2), (0.12, 0.12, zt - zb), "RF_Sage", 0.004)
    p.box((c, y - 0.06, zb - 0.0), (w, 0.16, 0.008), "RF_Galv", 0.001, rot=(-SLOPE - 20, 0, 0))
    n = 5
    h = (zt - zb - 0.14) / n
    for i in range(n):
        p.box((c, y, zb + 0.08 + h * (i + 0.5)), (w - 0.05, 0.10, 0.016), "RF_Teak", 0.004, rot=(38, 0, 0))


def eave(p, var, x0, x1):
    L, c = x1 - x0, (x0 + x1) / 2
    with p.structure():                                     # beam along the wall head, brackets under the overhang
        p.box((c, 0, 0.06), (L, 0.16, 0.012), "RF_Sage", 0.002)
        p.box((c, 0, 0.10), (L, 0.012, 0.10), "RF_Sage", 0.001)
        p.box((c, 0, 0.155), (L, 0.16, 0.012), "RF_Sage", 0.002)
        p.box((c, 0, 0.025), (L, 0.25, 0.05), "RF_Concrete", 0.004)
    for k in range(2):                                       # slats closing the gap under the sheet
        p.box((c, -0.02, 0.19 + k * 0.05), (L, 0.07, 0.012), "RF_Teak", 0.003, rot=(35, 0, 0))
    y = -1.35
    z = rows_z(0, y)
    p.box((c, y + 0.035, z - 0.075), (L, 0.018, 0.13), "RF_Sage", 0.003)
    prof = [(-0.165, 0.055), (-0.165, 0.02), (-0.145, -0.05), (-0.10, -0.085), (-0.04, -0.09), (-0.004, -0.06), (0.0, 0.0), (0.0, 0.05)]
    v = []
    for x in (x0, x1):
        v += [(x, y + 0.02 + a, z - 0.055 + b) for a, b in prof]
    n = len(prof)
    f = [(i, i + 1, n + i + 1, n + i) for i in range(n - 1)]
    p.add(v, f, "RF_Galv")
    p.add([(a, b + (0.002 if b < y - 0.06 else -0.002), cc + 0.003) for a, b, cc in v], [q[::-1] for q in f], "RF_Galv")
    p.tube([(x0, y + 0.02 - 0.165, z), (x1, y + 0.02 - 0.165, z)], 0.007, "RF_Galv", 8, bend=0)
    for x in (c - 0.25, c + 0.25):
        p.box((x, y - 0.06, z + 0.0), (0.022, 0.17, 0.004), "RF_Galv", 0)
    for s, x in ((-1, x0), (1, x1)):
        if abs(x) > 0.6:
            p.prism([(a, b) for a, b in prof], 0.004, "RF_Galv", T(x, y + 0.02, z - 0.055) @ _yz(), ch=0.0005)
    if var != "Mid":
        with p.structure():                                  # tapered bracket holding the overhang
            p.prism([(-0.13, 0.01), (-0.13, rows_z(0, -0.13) - 0.15), (-1.27, rows_z(0, -1.27) - 0.15), (-1.27, rows_z(0, -1.27) - 0.21)],
                    0.05, "RF_Sage", _yz(), ch=0.003)
            p.prism([(0.10, 0.17), (0.38, rows_z(0, 0.38) - 0.42), (0.38, rows_z(0, .38) - 0.16), (0.10, rows_z(0, .1) - 0.16)], 0.012, "RF_Sage", _yz(), ch=0.001)
        x = 0.0
        if var == "Frame":
            p.tube([(x, y - 0.06, z - 0.12), (x, y - 0.06, z - 0.20), (x, -0.25, -0.11), (x, -0.25, 0.0 - 0.14)], 0.043, "RF_Galv", 14, bend=0.09)
            p.cyl((x, y - 0.06, z - 0.16), (x, y - 0.06, z - 0.13), 0.05, "RF_Galv", 14)


def _roofs():
    for r in range(6):
        for var in ("Mid", "Frame", "EndL", "EndR"):
            for mon in ("", "M"):
                if mon and r < 4:
                    continue
                name = f"RF_R_{'M' if mon else 'S'}{r}_{var}"
                fn = roof_piece(r, var, mon)
                piece(name, kind="floor", u0=0.0)(fn)
    # Lights hang from row 2.
    base = roof_piece(2, "Mid", "")

    def lampfn(p):
        base(p)
        striplight(p, 0.42, 0.25)
    piece("RF_R_S2_Lamp", kind="floor")(lampfn)



_roofs()


# ---------------------------------------------------------------- launch deck
DECK = (4, 3)          # slabs of 2 x 2 m


def deck(a, b):
    def fn(p):
        ox, oy = (a - 1.5) * 2, (b - 1.0) * 2                     # the slab's middle in the deck's frame
        p.u0, p.v0 = ox + 4, oy + 4
        with p.structure():
            p.box((0, 0, 0.02), (1.988, 1.988, 0.12), "RF_Concrete", 0.008)
        for x in (-0.994, 0.994):
            p.box((x, 0, 0.076), (0.012, 1.98, 0.006), "RF_Rubber", 0)
        z = 0.0812
        # A thin worn ring, radius 2.45 m, and four short ticks on the axes: where the machine stands.
        for lo, hi, a0, a1 in ((2.38, 2.50, 8, 82), (2.38, 2.50, 98, 172), (2.38, 2.50, 188, 262), (2.38, 2.50, 278, 352)):
            n = 37
            for i in range(n):
                t0, t1 = (math.radians(a0 + (a1 - a0) * (i + k) / n) for k in (0, 1))
                q = [(rr * math.cos(t) - ox, rr * math.sin(t) - oy) for rr, t in ((lo, t0), (hi, t0), (hi, t1), (lo, t1))]
                if all(abs(x) < 0.99 and abs(y) < 0.99 for x, y in q):
                    p.add([(x, y, z) for x, y in q], [(0, 1, 2, 3)], "RF_Mark")
        for ang in (0, 90, 180, 270):
            c, s = round(math.cos(math.radians(ang))), round(math.sin(math.radians(ang)))
            for r0, r1 in ((0.35, 0.95), (2.05, 2.75)):
                for i in range(6):
                    ra, rb = r0 + (r1 - r0) * i / 6, r0 + (r1 - r0) * (i + 1) / 6
                    q = [(c * rr - s * w - ox, s * rr + c * w - oy) for rr, w in ((ra, -0.05), (rb, -0.05), (rb, 0.05), (ra, 0.05))]
                    q = [(min(0.99, max(-0.99, x)), min(0.99, max(-0.99, y))) for x, y in q]
                    ar = sum(q[k][0] * q[(k + 1) % 4][1] - q[(k + 1) % 4][0] * q[k][1] for k in range(4))
                    if ar > 1e-5:
                        p.add([(x, y, z) for x, y in q], [(0, 1, 2, 3)], "RF_Mark")
        for x, y in ((-0.6, -0.6), (0.6, -0.6), (0.6, 0.6), (-0.6, 0.6)):            # tie-down cups
            p.lathe([(0.055, 0.0), (0.052, 0.004), (0.036, 0.004), (0.030, 0.001), (0.001, 0.001)], "RF_Steel", 16, T(x, y, 0.08))
            p.tube([(x - 0.032, y, 0.083), (x, y, 0.09), (x + 0.032, y, 0.083)], 0.006, "RF_Dark", 6)
        for side, on in ((0, a == 0), (1, a == 3), (2, b == 0)):                     # steel edge and soft white edge lights
            if not on:
                continue
            m = R(0, 0, (-90, 90, 0)[side])
            with p.at(m):
                p.box((0, -0.985, 0.03), (2.0, 0.03, 0.13), "RF_Galv", 0.004)
                for x in (-0.5, 0.5):
                    p.cyl((x, -0.90, 0.079), (x, -0.90, 0.092), 0.055, "RF_Graphite", 18, ch=0.005)
                    p.cyl((x, -0.90, 0.090), (x, -0.90, 0.098), 0.034, "RF_Light", 16, ch=0.004)
        if b == 2:                                                                     # grated drain in front of the doors
            p.box((0, 0.90, 0.079), (1.98, 0.19, 0.008), "RF_Dark", 0.0)
            for i in range(44):
                p.box((-0.97 + i * 0.0451, 0.90, 0.086), (0.012, 0.17, 0.016), "RF_Galv", 0.001)
            for y in (0.81, 0.99):
                p.box((0, y, 0.084), (1.98, 0.018, 0.020), "RF_Galv", 0.002)
        p.solids = []
    return fn


for _a in range(4):
    for _b in range(3):
        piece(f"RF_K_Deck_{_a}{_b}", (2, 2), "pad")(deck(_a, _b))
