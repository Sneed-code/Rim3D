"""Swimming pools: the pieces round a dug pool (docs/design/pools.md "Models"), run inside Blender. Metres.

Made with the oil works' and the robotics facility's modelling library. A piece's origin lies on the pool's edge line at the rim's
height: x along the edge, -Y into the pool, +Y onto the ground. UPoolSubsystem lays them by rule; walls and floor are drawn from
the sim's own bottom, on these pieces' materials.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "oil"))
import kit  # noqa: E402
from kit import R, T, Vector, disc, piece, ring, rflib, spin  # noqa: E402

rflib.MATS.update({"PL_Tile": (2, 2, "box"), "PL_Mosaic": (2, 2, "box"), "PL_Coping": (2, 2, "box"), "PL_Steel": (2, 2, "grain"), "PL_Rubber": (2, 2, "box")})
PIECES = {}
IN, OUT, TOP, THICK = -.035, .34, .018, .055     # the edge stones: over the water, onto the ground, over the rim, thick


def mine(name):
    def deco(fn):
        piece(name)(fn)
        PIECES[name] = kit.PIECES[name]
        return fn
    return deco


def nose(a, b, top, seed=0):
    """An edge stone's outline (y, z): rounded where it hangs over the water, a small bevel at the back."""
    r = THICK * .5
    pts = [(a + r - r * math.cos(t), top - r + r * math.sin(t)) for t in (math.radians(v) for v in range(-90, 91, 18))]
    return pts + [(b - .006, top), (b, top - .006), (b, top - THICK)]


def stone(p, x0, x1, y0=IN, y1=OUT, dz=0.0, tilt=0.0, along=0.0):
    """One stone from x0 to x1 along the edge."""
    prof = nose(y0, y1, TOP)
    keep = p.u0, p.v0
    p.u0, p.v0 = along, along * 1.7                       # every stone its own part of the slab
    with p.at(T((x0 + x1) / 2, 0, dz) @ R(tilt, 0, 0) @ R(0, 0, 90)):
        # prism: its profile's x runs along the piece's y here, its depth along the edge.
        p.prism(prof, x1 - x0, "PL_Coping", ch=.004)
    p.u0, p.v0 = keep


def bed(p, x0, x1, y0=.012, y1=OUT - .02):
    """Mortar under the stones, down into the ground so no gap shows on uneven land."""
    p.box(((x0 + x1) / 2, (y0 + y1) / 2, TOP - THICK - .10), (x1 - x0, y1 - y0, .20), "RF_Concrete", .004)


def run(p, x0, x1, cuts, seed):
    """Stones between x0 and x1, joints at `cuts`, each a hair higher, lower or tipped than the next."""
    xs = [x0] + [c for c in cuts if x0 + .08 < c < x1 - .08] + [x1]
    for i, (a, b) in enumerate(zip(xs, xs[1:])):
        k = math.sin(seed * 12.9 + i * 78.2)
        stone(p, a + .0025, b - .0025, dz=.0014 * k, tilt=.18 * math.sin(seed * 3.1 + i * 5.7), along=.37 * i + .61 * seed)
    bed(p, x0, x1)


CUTS = {"A": (-.02,), "B": (-.21, .19), "C": (.08,)}
for _i, (_n, _c) in enumerate(CUTS.items()):
    mine("PL_Coping_" + _n)(lambda p, c=_c, s=_i: run(p, -.5, .5, c, s + 1))
mine("PL_Coping_CutLeft")(lambda p: run(p, -.5 + OUT, .5, (.10,), 5))      # a corner stone takes its left end
mine("PL_Coping_CutRight")(lambda p: run(p, -.5, .5 - OUT, (-.12,), 6))
mine("PL_Coping_CutBoth")(lambda p: run(p, -.5 + OUT, .5 - OUT, (), 7))


@mine("PL_Corner_Out")
def _(p):
    # At the pool's own corner (the origin): the square the two runs leave open, on the +X +Y side.
    p.box((OUT / 2 + .00125, OUT / 2 + .00125, TOP - THICK / 2), (OUT - .0025, OUT - .0025, THICK), "PL_Coping", .005)
    p.box((OUT / 2, OUT / 2, TOP - THICK - .10), (OUT - .03, OUT - .03, .2), "RF_Concrete", .004)


@mine("PL_Corner_In")
def _(p):
    # Where the ground sticks out into the pool: a square stone rounded on both free sides (-X and -Y), its ground on +X +Y.
    n, r = 7, THICK * .5
    rows = []
    for k in range(n + 1):
        t = math.radians(-90 + 180 * k / n)
        a, z = IN + r - r * math.cos(t), TOP - r + r * math.sin(t)
        q = r * 1.2 * (1 - .0)                             # the plan's corner rounded too
        arc = [(a + q - q * math.cos(u), a + q - q * math.sin(u)) for u in (math.radians(v) for v in range(0, 91, 15))]
        rows.append([(x, y, z) for x, y in arc] + [(OUT - .0025, a, z), (OUT - .0025, OUT - .0025, z), (a, OUT - .0025, z)])
    p.rings(rows, "PL_Coping")
    p.box((OUT / 2 + .02, OUT / 2 + .02, TOP - THICK - .10), (OUT - .06, OUT - .06, .2), "RF_Concrete", .004)


def foot(p, at, r=.022):
    """Where a rail goes into the stone: a flange with three screws and a rubber ring."""
    x, y, z = at
    p.lathe([(.046, z), (.046, z + .004), (.030, z + .010), (r + .004, z + .012)], "PL_Steel", 26, m=T(x, y, 0))
    ring(p, (x, y, z + .013), (0, 0, 1), r + .002, .0035, "PL_Rubber", 24, 6)
    spin(p, (x, y, z + .006), (0, 0, 1), 3, .036, lambda q, o: p.cyl(q, q + Vector((0, 0, .004)), .0055, "RF_Dark", 6, ch=.001), .5)


@mine("PL_Ladder")
def _(p):
    # Stainless, hung over the edge: its two rails come up out of the water, over the stone and down into it.
    w, r = .25, .0215
    for s in (-1, 1):
        x = s * w
        pts = [(x, -.17, -1.72), (x, -.17, .55), (x, -.09, .80), (x, .10, .80), (x, .21, .58), (x, .21, TOP)]
        p.tube(pts, r, "PL_Steel", 18, bend=.17)
        foot(p, (x, .21, TOP), r)
        for z in (-.42, -1.60):                            # its stays against the wall, rubber ended
            p.cyl((x, -.17, z), (x, -.034, z), .014, "PL_Steel", 14)
            disc(p, (x, -.020, z), (0, 1, 0), .032, .030, "PL_Rubber", 22)
        p.lathe([(r + .001, -1.73), (r + .004, -1.725), (r + .004, -1.69), (r, -1.685)], "PL_Rubber", 18, m=T(x, -.17, 0))
    for z in (-.30, -.60, -.90, -1.20, -1.50):
        # A pressed tread with raised bars, bolted through both rails.
        p.box((0, -.17, z), (2 * w - .02, .085, .022), "PL_Steel", .008)
        for i in range(5):
            p.box((0, -.17 - .030 + .015 * i, z + .0125), (2 * w - .07, .006, .005), "PL_Rubber", .0012)
        for s in (-1, 1):
            p.cyl((s * (w + r - .001), -.17, z), (s * (w + r + .007), -.17, z), .010, "PL_Steel", 12, ch=.003)


@mine("PL_Steps")
def _(p):
    # Tiled steps down into the shallow end, a metre wide; they go on below the floor, whatever its depth is.
    n, rise, go = 4, .22, .24
    for i in range(n):
        z, y0 = -rise * (i + 1), -go * i
        y1 = -go * (i + 1)
        low = -2.5
        p.box((0, (y1 + 0) / 2, (z + low) / 2 - .012), (1.0, -y1, z - low - .024), "PL_Tile", .003)
        p.box((0, (y1 - .004) / 2, z - .012), (1.004, -y1 + .004, .024), "PL_Tile", .005)      # the tread's own course
        p.box((0, y1 + .026, z + .0005), (1.006, .060, .012), "PL_Mosaic", .004)              # its dark nose, so feet find it
        p.box((0, y1 - .0015, z - .055), (1.006, .012, .10), "PL_Mosaic", .003)
        for k in range(3):
            p.box((0, y1 + .075 + .02 * k, z + .001), (.96, .008, .004), "PL_Rubber", .001)
    # A handrail on one side.
    x, r = .44, .0215
    p.tube([(x, .20, TOP), (x, .20, .82), (x, -.05, .88), (x, -.80, .34), (x, -.86, .18), (x, -.86, -.89)], r, "PL_Steel", 18, bend=.12)
    foot(p, (x, .20, TOP), r)
    foot(p, (x, -.86, -.88 + .001), r)


@mine("PL_Skimmer")
def _(p):
    # The mouth in the wall at the waterline that takes leaves off the water: a steel frame, a weir flap, the dark behind it.
    w, h, z = .34, .17, -.135
    p.box((0, .02, z), (w - .03, .05, h - .03), "RF_Dark", 0)
    for s in (-1, 1):
        p.box((0, -.007, z + s * (h / 2 - .0125)), (w, .014, .025), "PL_Steel", .004)
        p.box((s * (w / 2 - .0125), -.007, z), (.025, .014, h - .046), "PL_Steel", .004)
        for k in (-1, 0, 1):
            p.cyl((k * .145, -.0135, z + s * (h / 2 - .0125)), (k * .145, -.0175, z + s * (h / 2 - .0125)), .0055, "RF_Dark", 8, ch=.001)
    with p.at(T(0, .002, z - .048) @ R(14, 0, 0)):
        p.box((0, 0, .042), (w - .06, .008, .085), "PL_Rubber", .003)
        p.cyl((-w / 2 + .03, 0, 0), (w / 2 - .03, 0, 0), .006, "PL_Steel", 10)


@mine("PL_Inlet")
def _(p):
    # Where filtered water comes back in: a round flange with a ball nozzle.
    z = -.55
    q = T(0, 0, z) @ R(90, 0, 0)
    p.lathe([(.058, 0), (.058, .006), (.050, .011), (.034, .012), (.030, .006), (.030, .002)], "PL_Steel", 32, m=q)
    p.lathe([(.029, .002), (.028, .012), (.021, .020), (.011, .0225), (.011, .008), (.001, .006)], "PL_Rubber", 28, m=q)
    spin(p, (0, -.009, z), (0, 1, 0), 4, .048, lambda c, o: p.cyl(c, c + Vector((0, -.004, 0)), .0045, "RF_Dark", 6, ch=.001), .78)


@mine("PL_Drain")
def _(p):
    # The grate in the deepest cell; its origin lies on the floor.
    s = .30
    p.box((0, 0, .001), (s - .02, s - .02, .003), "RF_Dark", 0)
    for k in (-1, 1):
        p.box((0, k * (s / 2 - .012), .006), (s, .024, .012), "PL_Steel", .003)
        p.box((k * (s / 2 - .012), 0, .006), (.024, s - .048, .012), "PL_Steel", .003)
        for j in (-1, 1):
            p.cyl((k * (s / 2 - .012), j * (s / 2 - .012), .011), (k * (s / 2 - .012), j * (s / 2 - .012), .0145), .006, "RF_Dark", 8, ch=.001)
    for i in range(12):
        p.box((-s / 2 + .024 + (s - .048) * (i + .5) / 12, 0, .007), (.009, s - .046, .009), "PL_Steel", .002)
    p.box((0, 0, .0045), (s - .046, .012, .008), "PL_Steel", .002)


def shell(p, cells, floor, band=.30, lane=True):
    """Walls and bottom as UPoolSubsystem draws them. cells: set of (x, y); floor(x, y) -> depth under the rim at a point. Sim axes
    turned as every preview: x stays, y goes to -y."""
    wall = .0
    for (x, y) in sorted(cells):
        c = [(x, y), (x + 1, y), (x + 1, y + 1), (x, y + 1)]
        p.add([(a, -b, -floor(a, b, (x, y))) for a, b in c], [(3, 2, 1, 0)], "PL_Tile")
        for (ax, ay), (bx, by), (ox, oy) in ((c[1], c[0], (0, -1)), (c[2], c[1], (1, 0)), (c[3], c[2], (0, 1)), (c[0], c[3], (-1, 0))):
            if (x + ox, y + oy) in cells:
                continue
            da, db = floor(ax, ay, (x, y)), floor(bx, by, (x, y))
            top = 0.0
            p.add([(ax, -ay, top), (bx, -by, top), (bx, -by, -band), (ax, -ay, -band)], [(0, 1, 2, 3)], "PL_Mosaic")
            p.add([(ax, -ay, -band), (bx, -by, -band), (bx, -by, -db), (ax, -ay, -da)], [(0, 1, 2, 3)], "PL_Tile")
    if lane:
        xs, ys = [c[0] for c in cells], [c[1] for c in cells]
        w, h = max(xs) - min(xs) + 1, max(ys) - min(ys) + 1
        if max(w, h) >= 8 and min(w, h) >= 3:
            n = max(1, int(min(w, h) / 2.5))
            for i in range(n):
                m = (i + .5) * min(w, h) / n
                for (x, y) in sorted(cells):
                    if w >= h:
                        a0, k = y - min(ys), x - min(xs)
                        if a0 <= m < a0 + 1 and 1 <= k < w - 1:
                            q = [(x, min(ys) + m - .1), (x + 1, min(ys) + m - .1), (x + 1, min(ys) + m + .1), (x, min(ys) + m + .1)]
                            p.add([(a, -b, .002 - floor(a, b, (x, y))) for a, b in q], [(3, 2, 1, 0)], "PL_Mosaic")
    return wall
