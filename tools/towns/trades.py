"""What the trades of a town need (docs/design/faction-towns.md, "What a town is made of"): TP_*, the same for every people. Things that
stand in a yard, on a shed's floor or in a room (origin in the middle of their cells, data/defs/Things/TownTrades.json), and what tells a
building apart from outside: signs, chimneys, shop counters, posts and beams for open sheds (laid by TownDress.cpp)."""
import math
import random

from mathutils import Vector

import detail as D
from clan import basket, jar
from kit import (BARK, BEAM, BONE, BRASS, BRICK, BURNT, CLAY, CLOTH, COAL, CONCRETE, DARK, FADED, GLASS, GREEN, GREY, HIDE, IRON, K, LEAF, LIME, LINEN, LOG, MAT, MUD, PAINT_BLUE, PAINT_CREAM,
                 PAINT_RED, RED, REED, ROPE, RUBBER, RUBBLE, RUST, S, SILVER, SLATE, STONE, TARP, THATCH, TURF, WOOD, ZINC, kit, noise, rx, ry, rz)

TAU = 2 * math.pi


# ---- ways to build ----
def planks(k, x0, x1, y0, y1, z, thick, sheets, w=0.15, along=False):
    """A floor or a top of boards; `along`: they run with x."""
    lo, hi = (y0, y1) if along else (x0, x1)
    n = max(1, round((hi - lo) / w))
    for i in range(n):
        a, b = lo + (hi - lo) * i / n + 0.003, lo + (hi - lo) * (i + 1) / n - 0.003
        t, what, e = k.r.uniform(0, 0.007), k.r.choice(sheets), k.r.uniform(0, 0.012)
        k.box((x0 + e, a, z - thick) if along else (a, y0 + e, z - thick), (x1 - e, b, z + t) if along else (b, y1 - e, z + t), what, 0.004)


def trestle(k, x, y0, y1, z, rad=0.028, spread=0.16, sheet=BEAM):
    for y in (y0, y1):
        for s in (-1, 1):
            k.pole((x + s * spread, y, 0), (x + s * 0.02, y, z), rad, sheet, 7)
    k.pole((x, y0 - 0.03, z * 0.5), (x, y1 + 0.03, z * 0.5), rad * 0.8, sheet, 7)


def stones(k, x0, x1, y0, y1, z0, z1, sheet=RUBBLE, h=0.16):
    """A stone base with its faces laid block by block."""
    k.box((x0 + 0.03, y0 + 0.03, z0), (x1 - 0.03, y1 - 0.03, z1 - 0.02), sheet, 0.01)
    rows = max(1, round((z1 - z0) / h))
    for j in range(rows):
        a, b = z0 + (z1 - z0) * j / rows, z0 + (z1 - z0) * (j + 1) / rows
        for side in range(4):
            lo, hi = (x0, x1) if side % 2 == 0 else (y0, y1)
            u = lo
            while u < hi - 0.02:
                e = min(hi, u + k.r.uniform(0.16, 0.34))
                e = hi if hi - e < 0.1 else e
                d = k.r.uniform(0.0, 0.028)
                box = {0: ((u, y0 - d, a), (e, y0 + 0.07, b)), 2: ((u, y1 - 0.07, a), (e, y1 + d, b)), 1: ((x1 - 0.07, u, a), (x1 + d, e, b)), 3: ((x0 - d, u, a), (x0 + 0.07, e, b))}[side]
                S.block(k, tuple(v + 0.004 for v in box[0]), tuple(v - 0.004 for v in box[1]), 0.012, 0.006, sheet)
                u = e


def heap(k, at, rad, high, sheet, n=40, size=(0.04, 0.07, 0.03), what=None, seed=0):
    """A heap of small things: a mound with the loose ones on it."""
    x, y, z = at
    k.grid(lambda i, j: Vector((x + math.cos(TAU * i / 22) * rad * (1 - j / 7) * (1 + 0.1 * math.sin(i * 1.7 + seed)), y + math.sin(TAU * i / 22) * rad * (1 - j / 7) * (1 + 0.1 * math.cos(i * 2.3 + seed)),
                                z + high * (1 - (1 - j / 7) ** 1.7) + (0.025 * noise.noise(Vector((i, j, seed))) if j else 0))), 22, 7, sheet, True)
    for i in range(n):
        t, f = k.r.uniform(0, TAU), math.sqrt(k.r.random())
        k.lump((x + math.cos(t) * rad * f, y + math.sin(t) * rad * f, z + high * (1 - f ** 1.7) + 0.01), tuple(s * k.r.uniform(0.7, 1.3) for s in size), what or sheet, 0.25, i, 1)


def bag(k, at, size, sheet=CLOTH, seed=0):
    """A full sack: slumped, creased towards the neck, tied short, the mouth sticking out over the cord."""
    x, y, z = at
    w, d, h = size
    prof = [(0.70, 0.0), (0.93, 0.05), (1.04, 0.2), (1.05, 0.38), (0.99, 0.56), (0.85, 0.72), (0.58, 0.84), (0.27, 0.905), (0.15, 0.94), (0.19, 0.985), (0.30, 1.04), (0.2, 1.045), (0.05, 0.98)]
    turn, lean = seed * 1.3, 0.06 * math.sin(seed * 2.1)

    def pt(i, j):
        t = TAU * i / 26
        f, v = prof[j]
        crease = 0.10 * max(0.0, v - 0.45) * math.sin(t * 9 + seed) + 0.09 * noise.noise(Vector((math.cos(t) * 1.6, math.sin(t) * 1.6, v * 3 + seed)))
        square = 1 + 0.07 * math.cos(4 * t + turn) * (1 - v)
        return Vector((x + math.cos(t) * w * (f * square + crease * f ** 0.5) + lean * v * w * 2, y + math.sin(t) * d * (f * square + crease * f ** 0.5), z + h * v))
    k.grid(pt, 26, len(prof) - 1, sheet, True)
    k.tie((x + lean * 0.94 * w * 2, y, z + h * 0.94), (0, 0, 1), w * 0.17, 2)


def cask(k, at, s=1.0, way=(0, 0, 1), sheet=BEAM):
    """A barrel: staves, four hoops, a head let in."""
    from line import to
    m, o = to(way), Vector(at)
    prof = [(0.23, 0), (0.275, 0.2), (0.292, 0.41), (0.275, 0.62), (0.23, 0.82), (0.205, 0.82), (0.205, 0.79)]
    for i in range(18):
        a, b = TAU * i / 18 + 0.008, TAU * (i + 1) / 18 - 0.008
        d = k.r.uniform(-0.003, 0.003)
        for (r0, z0), (r1, z1) in zip(prof[:4], prof[1:5]):
            k.poly([o + m @ Vector((math.cos(t) * (r + d) * s, math.sin(t) * (r + d) * s, z * s)) for t, r, z in ((a, r0, z0), (b, r0, z0), (b, r1, z1), (a, r1, z1))], sheet)
    k.turned(o, [(r * s * 0.985, z * s) for r, z in prof], sheet, 18, m)
    for z, r in ((0.05, 0.245), (0.24, 0.283), (0.58, 0.283), (0.77, 0.245)):
        k.tube([o + m @ Vector((math.cos(TAU * i / 24) * r * s, math.sin(TAU * i / 24) * r * s, z * s)) for i in range(25)], 0.011 * s, RUST, 5)


def wheel(k, at, rad, way=(1, 0, 0), spokes=10, sheet=BEAM):
    """A cart wheel: felloes, spokes, an iron tyre and a turned hub."""
    from line import to
    m, o = to(way), Vector(at)
    p = lambda t, r, z=0.0: o + m @ Vector((math.cos(t) * r, math.sin(t) * r, z))
    k.tube([p(TAU * i / 28, rad - 0.045) for i in range(29)], 0.036, sheet, 6)
    k.tube([p(TAU * i / 28, rad - 0.01) for i in range(29)], 0.017, RUST, 6)
    for i in range(spokes):
        k.pole(p(TAU * i / spokes, 0.05), p(TAU * i / spokes, rad - 0.05), 0.019, sheet, 6)
    k.turned(o - m @ Vector((0, 0, 0.09)), [(0.05, 0), (0.075, 0.03), (0.08, 0.09), (0.07, 0.15), (0.045, 0.18)], sheet, 14, m)
    k.disc(o + m @ Vector((0, 0, 0.1)), m @ Vector((0, 0, 1)), 0.03, 0.03, RUST, 8)


def bale(k, at, size, seed=0, turn=0.0):
    """Straw pressed and tied."""
    x, y, z = at
    w, d, h = (v / 2 for v in size)
    m = rz(turn)
    c = Vector((x, y, z + h))
    k.box(c - Vector((w, d, h)), c + Vector((w, d, h)), THATCH, 0.05, m, c)
    r = random.Random(seed)
    for i in range(46):
        side = r.choice(((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1)))
        p = Vector([s * e if s else r.uniform(-e, e) for s, e in zip(side, (w, d, h))])
        v = Vector((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-1, 1))) + Vector(side) * 0.4
        k.blade(c + m @ p, m @ v, r.uniform(0.07, 0.16), 0.008, REED, 0.4, 2)
    for u in (-0.5, 0.5):
        q = [Vector((w * u, d, h)), Vector((w * u, -d, h)), Vector((w * u, -d, -h)), Vector((w * u, d, -h)), Vector((w * u, d, h))]
        k.tube([c + m @ (v * 1.012) for v in q], 0.008, ROPE, 5)


def straws(k, box, z, n, long=(0.08, 0.22), sheet=REED, seed=0, wide=0.008):
    r = random.Random(seed)
    for i in range(n):
        t = r.uniform(0, TAU)
        k.blade((r.uniform(box[0], box[1]), r.uniform(box[2], box[3]), z + r.uniform(0.002, 0.014)), (math.cos(t), math.sin(t), r.uniform(0.0, 0.12)), r.uniform(*long), wide, sheet, 0.1, 2)


# ---- posts, beams and boards of open sheds ----
def post(name, high, steel):
    k = K(name)
    if steel:
        k.box((-0.075, -0.05, 0), (0.075, -0.04, high), GREY, 0.002)
        k.box((-0.075, 0.04, 0), (0.075, 0.05, high), GREY, 0.002)
        k.box((-0.005, -0.045, 0), (0.005, 0.045, high), GREY, 0.001)
        k.box((-0.13, -0.13, 0), (0.13, 0.13, 0.02), IRON, 0.004)
        k.box((-0.13, -0.11, high - 0.02), (0.13, 0.11, high), IRON, 0.004)
        k.bolts([(x, y, 0.02) for x in (-0.1, 0.1) for y in (-0.1, 0.1)], (0, 0, 1), 0.016, RUST)
        for s in (-1, 1):
            k.plate([(s * 0.075, 0, high - 0.24), (s * 0.075, 0, high - 0.02), (s * 0.13, 0, high - 0.02)], 0.01, IRON)
    else:
        D.stone(k, (0, 0, 0.03), 0.2, 5, RUBBLE)
        k.box((-0.085, -0.085, 0.06), (0.085, 0.085, high - 0.02), BEAM, 0.018, rz(3))
        k.box((-0.21, -0.075, high - 0.13), (0.21, 0.075, high - 0.01), BEAM, 0.014)
        for s in (-1, 1):  # knees, pegged
            k.tube([(s * (0.08 + 0.15 * math.sin(t * 1.57)), 0, high - 0.45 + 0.36 * (1 - math.cos(t * 1.57))) for t in (0, 0.25, 0.5, 0.75, 1)], 0.036, LOG, 7, True)
            k.disc((s * 0.05, -0.088, high - 0.34), (0, -1, 0), 0.012, 0.02, LOG, 7)
        for i in range(3):
            k.bolts([(0.02 - 0.02 * i, -0.087, 0.5 + 0.5 * i)], rad=0.007, sheet=RUST)
        D.tuft(k, (0.12, -0.1, 0), 8, 0.16, 3)
    k.done()


@kit
def TP_PostWood():
    post("TP_PostWood", 2.98, False)


@kit
def TP_PostWoodLow():
    post("TP_PostWoodLow", 2.0, False)


@kit
def TP_PostSteel():
    post("TP_PostSteel", 2.98, True)


@kit
def TP_PostSteelLow():
    post("TP_PostSteelLow", 2.0, True)


@kit
def TP_BeamWood():
    """One metre along the edge of an open shed, its top at 0: what the posts carry."""
    k = K("TP_BeamWood")
    k.box((-0.5, -0.07, -0.02), (0.5, 0.07, 0.12), BEAM, 0.006)
    k.box((-0.5, -0.045, 0.12), (0.5, 0.045, 0.17), LOG, 0.006)
    k.bolts([(x, -0.072, 0.05) for x in (-0.3, 0.22)], rad=0.01, sheet=RUST)
    k.done()


@kit
def TP_BeamSteel():
    k = K("TP_BeamSteel")
    for z in (-0.02, 0.12):
        k.box((-0.5, -0.06, z), (0.5, 0.06, z + 0.012), GREY, 0.002)
    k.box((-0.5, -0.006, -0.01), (0.5, 0.006, 0.13), GREY, 0.001)
    k.box((-0.05, -0.05, -0.01), (0.05, 0.05, 0.125), IRON, 0.004)
    k.bolts([(x, -0.052, z) for x in (-0.03, 0.03) for z in (0.03, 0.09)], rad=0.008, sheet=RUST)
    k.done()


@kit
def TP_Ceiling():
    """A square metre of the boards over a room that has another floor on it, two joists under it. Its underside at 0."""
    k = K("TP_Ceiling")
    planks(k, -0.5, 0.5, -0.5, 0.5, 0.03, 0.03, (WOOD, WOOD, BEAM), 0.17)
    for y in (-0.25, 0.25):
        k.box((-0.5, y - 0.045, -0.12), (0.5, y + 0.045, 0.002), BEAM, 0.008)
    k.done()


# ---- fences: a panel, a corner (its arms to +X and to the north), a gate ----
def fence_wattle(k, a, b):
    """Woven rods between stakes, from a to b along x."""
    n = max(2, round((b - a) / 0.25))
    for i in range(n + 1):
        x = a + (b - a) * i / n
        k.pole((x, 0, 0), (x + k.r.uniform(-0.02, 0.02), 0, 1.02 + k.r.uniform(-0.05, 0.08)), 0.021, BARK, 7)
    for j in range(15):
        z = 0.09 + j * 0.058 + k.r.uniform(-0.008, 0.008)
        m = n * 4
        k.tube([(a + (b - a) * i / m, 0.03 * math.cos(math.pi * i / 4 + math.pi * (j % 2)), z + 0.006 * math.sin(i * 1.3 + j)) for i in range(m + 1)], 0.0145, LOG if j % 4 == 2 else BARK, 5, True)


def fence_rail(k, a, b):
    n = 1 if b - a < 0.7 else 2
    for x in ([0.0] if n == 1 else [-0.02]):
        k.box((x - 0.05, -0.05, 0), (x + 0.05, 0.05, 1.16), BEAM, 0.012, rz(2))
        k.box((x - 0.06, -0.06, 1.15), (x + 0.06, 0.06, 1.175), LOG, 0.008)
    for i, z in enumerate((0.3, 0.64, 0.98)):
        k.box((a, 0.045 + 0.004 * i, z - 0.05), (b, 0.075 + 0.004 * i, z + 0.05), SILVER if i % 2 else WOOD, 0.006, ry(k.r.uniform(-0.4, 0.4)))
        k.bolts([(-0.02, 0.078, z + d) for d in (-0.02, 0.02)], (0, 1, 0), 0.006, RUST)
    D.tuft(k, (0.09, -0.04, 0), 9, 0.2, 4)


def fence_steel(k, a, b):
    k.box((-0.03, -0.03, 0), (0.03, 0.03, 1.14), GREY, 0.006)
    k.box((-0.08, -0.08, 0), (0.08, 0.08, 0.02), DARK, 0.004)
    for z in (0.12, 1.06):
        k.box((a, -0.018, z - 0.02), (b, 0.018, z + 0.02), GREY, 0.004)
    m = max(3, round((b - a) / 0.09))
    for i in range(m):
        x = a + (b - a) * (i + 0.5) / m
        k.box((x - 0.007, -0.007, 0.12), (x + 0.007, 0.007, 1.06), GREY, 0.001)


def fence(kind, draw):
    k = K(f"TP_Fence{kind}")
    draw(k, -0.5, 0.5)
    k.done()
    k = K(f"TP_Fence{kind}Corner")
    draw(k, 0.0, 0.5)
    k.place(lambda: draw(k, 0.0, 0.5), 90)
    k.done()
    k = K(f"TP_Fence{kind}Gate")
    steel = kind == "Steel"
    for x in (-0.46, 0.46):
        k.box((x - 0.04, -0.05, 0), (x + 0.04, 0.05, 1.28), GREY if steel else BEAM, 0.01)
    rail = GREY if steel else WOOD
    for z in (0.2, 0.62, 1.04):
        k.box((-0.41, -0.018, z - 0.035), (0.41, 0.018, z + 0.035), rail, 0.005)
    for x in (-0.38, 0.38):
        k.box((x - 0.035, -0.024, 0.14), (x + 0.035, 0.024, 1.1), rail, 0.005)
    k.box((-0.52, 0.012, 0.6), (0.52, 0.032, 0.67), rail, 0.004, ry(39), (0, 0, 0.62))
    for z in (0.28, 0.98):
        k.box((-0.45, -0.034, z - 0.02), (-0.2, -0.022, z + 0.02), RUST, 0.003)
        k.bolts([(x, -0.034, z) for x in (-0.33, -0.24)], rad=0.007, sheet=RUST)
    k.tube([(0.3, -0.03, 0.72), (0.46, -0.06, 0.74), (0.47, 0.02, 0.73)], 0.01, ROPE if not steel else IRON, 6, True)
    k.done()


@kit
def TP_FenceWattle():
    fence("Wattle", fence_wattle)


@kit
def TP_FenceRail():
    fence("Rail", fence_rail)


@kit
def TP_FenceSteel():
    fence("Steel", fence_steel)


# ---- yards ----
@kit
def TP_Well():
    """Two metres: a ring of stones, a windlass under a little roof, the bucket on the rim."""
    k = K("TP_Well")
    for j in range(5):
        n = 13
        for i in range(n):
            t = TAU * (i + 0.5 * (j % 2)) / n
            c = Vector((math.cos(t) * 0.62, math.sin(t) * 0.62, 0))
            k.box(c + Vector((-0.09, -0.145, j * 0.16 + 0.004)), c + Vector((0.09 + k.r.uniform(0, 0.02), 0.145, j * 0.16 + 0.154)), RUBBLE, 0.022, rz(math.degrees(t)), c)
    k.turned((0, 0, 0.0), [(0.6, 0.0), (0.6, 0.02), (0.02, 0.021)], RUBBER, 20)
    k.grid(lambda i, j: Vector((math.cos(-TAU * i / 24) * 0.535, math.sin(-TAU * i / 24) * 0.535, 0.02 + 0.76 * j)), 24, 1, STONE, True)
    k.disc((0, 0, 0.36), (0, 0, 1), 0.535, 0.02, GLASS, 24)
    for s in (-1, 1):
        k.box((s * 0.8 - 0.055, -0.055, 0), (s * 0.8 + 0.055, 0.055, 2.02), BEAM, 0.012)
        k.pole((s * 0.8, 0.0, 1.45), (s * 0.8, 0.42, 1.92), 0.03, BEAM, 7)
        k.pole((s * 0.8, 0.0, 1.45), (s * 0.8, -0.42, 1.92), 0.03, BEAM, 7)
    k.pole((-0.95, 0, 1.22), (0.84, 0, 1.22), 0.055, LOG, 12)
    k.tube([(-0.95, 0, 1.22), (-0.98, 0, 1.22), (-0.98, -0.22, 1.1), (-1.12, -0.22, 1.1)], 0.016, RUST, 7, True)
    k.tube([(-0.2 + 0.018 * i / 2, 0.066 * math.cos(i * 0.7), 1.22 + 0.066 * math.sin(i * 0.7)) for i in range(44)], 0.011, ROPE, 5, True)
    D.rope(k, (0.19, -0.06, 1.2), (0.36, -0.55, 1.02), 0.05, 0.011)
    k.turned((0.38, -0.6, 0.8), [(0.11, 0), (0.135, 0.24), (0.12, 0.24), (0.1, 0.03)], WOOD, 14)
    for z in (0.05, 0.19):
        k.tube([(0.38 + math.cos(TAU * i / 16) * (0.118 + z * 0.09), -0.6 + math.sin(TAU * i / 16) * (0.118 + z * 0.09), 0.8 + z) for i in range(17)], 0.007, RUST, 5)
    for s in (-1, 1):  # shingles
        for row in range(5):
            for i in range(12):
                x = -0.98 + i * 0.165 + 0.08 * (row % 2)
                y0, y1 = s * (0.62 - row * 0.13), s * (0.62 - row * 0.13 - 0.2)
                z0, z1 = 1.86 + row * 0.085, 1.86 + row * 0.085 + 0.13
                q = [(x, y0, z0 + 0.02), (x + 0.155, y0, z0 + 0.02), (x + 0.155, y1, z1), (x, y1, z1)]
                k.plate(q if s < 0 else q[::-1], 0.016, SILVER if (i + row * 3) % 5 else WOOD)
    k.pole((-1.0, 0, 2.32), (1.02, 0, 2.32), 0.035, BEAM, 8)
    for i in range(7):
        D.stone(k, (math.cos(i * 0.9) * 0.93, math.sin(i * 0.9) * 0.86, 0.01), 0.1, i, RUBBLE)
    k.done()


@kit
def TP_WaterTower():
    """Three metres: a tank of staves on four braced legs, a ladder, a spout with its chain."""
    k = K("TP_WaterTower")
    top = 4.4
    for sx in (-1, 1):
        for sy in (-1, 1):
            k.box((sx * 1.18 - 0.09, sy * 1.18 - 0.09, 0), (sx * 1.18 + 0.09, sy * 1.18 + 0.09, top), BEAM, 0.015)
            k.box((sx * 1.18 - 0.2, sy * 1.18 - 0.2, 0), (sx * 1.18 + 0.2, sy * 1.18 + 0.2, 0.22), CONCRETE, 0.02)
            k.box((sx * 1.18 - 0.1, sy * 1.18 - 0.1, 0.22), (sx * 1.18 + 0.1, sy * 1.18 + 0.1, 0.42), RUST, 0.006)
    for z0, z1 in ((0.5, 2.3), (2.4, 4.2)):
        for s in (-1, 1):
            for a, b in ((-1, 1), (1, -1)):
                k.pole((a * 1.18, s * 1.18, z0), (b * 1.18, s * 1.18, z1), 0.016, RUST, 6)
                k.pole((s * 1.18, a * 1.18, z0), (s * 1.18, b * 1.18, z1), 0.016, RUST, 6)
            k.box((-1.2, s * 1.18 - 0.05, z1 - 0.02), (1.2, s * 1.18 + 0.05, z1 + 0.14), BEAM, 0.01)
            k.box((s * 1.18 - 0.05, -1.2, z1 - 0.02), (s * 1.18 + 0.05, 1.2, z1 + 0.14), BEAM, 0.01)
    for i in range(6):
        k.box((-1.42, -1.3 + i * 0.5, top), (1.42, -1.2 + i * 0.5, top + 0.18), BEAM, 0.01)
    planks(k, -1.42, 1.42, -1.42, 1.42, top + 0.22, 0.04, (WOOD, SILVER), 0.19)
    z0, r0, r1, h = top + 0.22, 1.28, 1.2, 2.2
    for i in range(44):
        a, b, d = TAU * i / 44 + 0.004, TAU * (i + 1) / 44 - 0.004, k.r.uniform(0, 0.012)
        k.plate([(math.cos(a) * (r0 + d), math.sin(a) * (r0 + d), z0), (math.cos(b) * (r0 + d), math.sin(b) * (r0 + d), z0), (math.cos(b) * (r1 + d), math.sin(b) * (r1 + d), z0 + h), (math.cos(a) * (r1 + d), math.sin(a) * (r1 + d), z0 + h)], 0.04, BEAM if i % 5 else WOOD)
    for f in (0.03, 0.13, 0.25, 0.4, 0.58, 0.78, 0.95):
        r = r0 + (r1 - r0) * f + 0.03
        k.tube([(math.cos(TAU * i / 40) * r, math.sin(TAU * i / 40) * r, z0 + h * f) for i in range(41)], 0.014, RUST, 5)
        k.box((-0.05, -r - 0.035, z0 + h * f - 0.03), (0.05, -r + 0.01, z0 + h * f + 0.03), IRON, 0.006)
    for i in range(16):  # the lid, tin in wedges
        a, b = TAU * i / 16, TAU * (i + 1) / 16
        k.plate([(math.cos(a) * 1.36, math.sin(a) * 1.36, z0 + h - 0.03), (math.cos(b) * 1.36, math.sin(b) * 1.36, z0 + h - 0.03), (0.06 * math.cos(b), 0.06 * math.sin(b), z0 + h + 0.72), (0.06 * math.cos(a), 0.06 * math.sin(a), z0 + h + 0.72)], 0.012, ZINC if i % 6 else RUST)
        k.tube([(math.cos(a) * 1.36, math.sin(a) * 1.36, z0 + h - 0.015), (0.06 * math.cos(a), 0.06 * math.sin(a), z0 + h + 0.735)], 0.016, ZINC, 5)
    k.turned((0, 0, z0 + h + 0.7), [(0.1, 0), (0.12, 0.05), (0.05, 0.11), (0.02, 0.3)], IRON, 10)
    for s in (-1, 1):
        k.pole((0.72 + s * 0.2, -1.42, 0), (0.72 + s * 0.2, -1.36, z0 + h - 0.1), 0.02, RUST, 6)
    for i in range(21):
        k.pole((0.52, -1.41, 0.3 + i * 0.3), (0.92, -1.41, 0.3 + i * 0.3), 0.012, RUST, 5)
    k.tube([(-0.5, 0, top), (-0.5, 0, 2.6), (-0.5, -0.2, 2.4), (-0.5, -1.3, 2.25), (-0.5, -1.42, 2.0)], 0.08, IRON, 12, True)
    k.disc((-0.5, 0, 3.0), (0, 0, 1), 0.13, 0.05, IRON, 12)
    D.chain(k, (-0.5, -1.35, 2.25), (-0.28, -1.4, 1.2), 0.0, 0.05, RUST)
    k.disc((-0.28, -1.4, 1.14), (0, 1, 0), 0.05, 0.015, RUST, 10)
    k.disc((-0.45, -1.2, 0.01), (0, 0, 1), 0.34, 0.02, MUD, 18)
    k.done()


@kit
def TP_WindPump():
    """Two metres: a steel tower with a wheel of eighteen vanes, its tail, the pump rod."""
    k = K("TP_WindPump")
    h = 7.2
    at = lambda sx, sy, z: Vector((sx * (0.92 - 0.8 * z / h), sy * (0.92 - 0.8 * z / h), z))
    for sx in (-1, 1):
        for sy in (-1, 1):
            k.pole(at(sx, sy, 0), at(sx, sy, h), 0.03, ZINC, 6)
            k.box(at(sx, sy, 0) - Vector((0.13, 0.13, 0)), at(sx, sy, 0) + Vector((0.13, 0.13, 0.12)), CONCRETE, 0.012)
    zs = [0.4, 1.7, 2.9, 4.0, 5.0, 5.9, 6.7]
    for a, b in zip(zs, zs[1:]):
        for s in (-1, 1):
            for u, v in (((-1, s), (1, s)), ((s, -1), (s, 1))):
                k.pole(at(*u, a), at(*v, a), 0.014, ZINC, 5)
                k.pole(at(*u, a), at(*v, b), 0.008, RUST, 5)
                k.pole(at(*v, a), at(*u, b), 0.008, RUST, 5)
    for i in range(20):
        z = 0.4 + i * 0.33
        a, b = at(1, -1, z), at(1, 1, z)
        k.pole(a.lerp(b, 0.12), a.lerp(b, 0.42), 0.009, ZINC, 5)
    k.pole((0, 0, 0.3), (0, 0, h), 0.016, WOOD, 6)
    k.turned((0, 0, 0), [(0.14, 0), (0.14, 0.05), (0.09, 0.08), (0.085, 0.75), (0.11, 0.78), (0.11, 0.86), (0.04, 0.9)], IRON, 14)
    k.tube([(0, 0, 0.66), (0, -0.4, 0.66), (0, -0.52, 0.6), (0, -0.55, 0.48)], 0.035, IRON, 8, True)
    k.box((-0.13, -0.34, h - 0.02), (0.13, 0.34, h + 0.26), IRON, 0.03)
    c = Vector((0, -0.44, h + 0.12))
    k.pole(c, (0, 0, h + 0.12), 0.04, RUST, 8)
    k.disc(c, (0, -1, 0), 0.12, 0.09, RUST, 12)
    for rad in (0.45, 1.12):
        k.tube([c + Vector((math.cos(TAU * i / 32) * rad, 0.02, math.sin(TAU * i / 32) * rad)) for i in range(33)], 0.012, RUST, 5)
    for i in range(18):
        t = TAU * i / 18
        o, a = Vector((math.cos(t), 0, math.sin(t))), Vector((-math.sin(t), 0, math.cos(t)))
        if i == 11:
            continue  # one is gone since the last storm
        y = Vector((0, 0.09, 0))
        k.plate([c + o * 0.44 - a * 0.045 - y * 0.6, c + o * 0.44 + a * 0.045 + y * 0.6, c + o * 1.2 + a * 0.15 + y, c + o * 1.2 - a * 0.15 - y], 0.006, ZINC if i % 5 else RUST)
        if i % 3 == 0:
            k.pole(c, c + o * 1.12, 0.009, RUST, 5)
    k.pole((0, 0.3, h + 0.12), (0, 1.5, h + 0.2), 0.016, ZINC, 6)
    k.plate([(0, 0.95, h - 0.1), (0, 1.75, h - 0.24), (0, 1.62, h + 0.18), (0, 1.75, h + 0.6), (0, 0.95, h + 0.42)], 0.01, PAINT_RED)
    k.done()


def awning_stall(name, cloth, goods, skirt=None):
    """A stall of three metres by two: trestles, boards, a striped cloth on poles, the day's goods and what they are weighed with."""
    k = K(name)
    for x in (-1.3, 1.3):
        for y, z in ((-0.82, 2.02), (0.72, 2.42)):
            k.pole((x, y, 0), (x, y, z), 0.035, BARK, 8, 0.01)
        k.pole((x, -0.9, 1.99), (x, 0.8, 2.43), 0.024, BARK, 7)
    for y, z in ((-0.84, 2.04), (0.74, 2.44)):
        k.pole((-1.45, y, z), (1.45, y, z), 0.028, BARK, 7, 0.02)
        for x in (-1.3, 1.3):
            k.tie((x, y, z), (0, 0, 1), 0.045, 3)
    n = 12  # the cloth, sagging between its poles, a scalloped edge in front
    for i in range(n):
        a, b = -1.42 + 2.84 * i / n, -1.42 + 2.84 * (i + 1) / n
        what = cloth[i % 2]
        for back in (0, 1):
            def pt(u, v, a=a, b=b, back=back):
                x, t = a + (b - a) * u / 2, v / 8
                return Vector((x, -0.86 + 1.62 * t, 2.07 + 0.4 * t - 0.09 * math.sin(math.pi * t) * (0.7 + 0.3 * math.cos(x * 2)) - 0.004 * back))
            k.grid((lambda u, v: pt(u, v)) if not back else (lambda u, v: pt(2 - u, v)), 2, 8, what)
        for back in (0, 1):
            q = [(a, -0.87, 2.07), (b, -0.87, 2.07), (b, -0.89, 1.9), ((a + b) / 2, -0.895, 1.84), (a, -0.89, 1.9)]
            k.poly([Vector(v) + Vector((0, 0.004 * back, 0)) for v in (q[::-1] if not back else q)], what)
    planks(k, -1.35, 1.35, -0.62, 0.02, 0.84, 0.035, (WOOD, SILVER, WOOD), 0.155, True)
    for x in (-1.05, 0, 1.05):
        trestle(k, x, -0.54, -0.06, 0.8, 0.026, 0.13)
    planks(k, -1.2, 1.2, 0.36, 0.66, 0.42, 0.03, (WOOD, SILVER), 0.15, True)
    for x in (-1.0, 1.0):
        D.crate(k, (x, 0.51, 0), (0.34, 0.28, 0.385))
    k.cloth(-1.34, 1.34, 0.3, 0.82, -0.63, skirt or (FADED if cloth[0] != FADED else LINEN), 0.03, 6, 0.05, 5, 26, 5)
    goods(k)
    k.done()


def tray(k, x, y, z, w, d, draw, tilt=14):
    """A shallow box of goods, propped up towards the buyer."""
    o = Vector((x, y, z))
    m = rx(tilt)
    k.box((x - w / 2, y - d / 2, z), (x + w / 2, y + d / 2, z + 0.02), WOOD, 0.002, m, o)
    for s in (-1, 1):
        k.box((x - w / 2, y + s * d / 2 - 0.008, z), (x + w / 2, y + s * d / 2 + 0.008, z + 0.09), WOOD, 0.003, m, o)
        k.box((x + s * w / 2 - 0.008, y - d / 2, z), (x + s * w / 2 + 0.008, y + d / 2, z + 0.09), WOOD, 0.003, m, o)
    for i in range(24):
        p = Vector((k.r.uniform(-w / 2 + 0.05, w / 2 - 0.05), k.r.uniform(-d / 2 + 0.05, d / 2 - 0.05), 0.06 + 0.045 * k.r.random()))
        draw(o + m @ p, i)


def balance(k, x, y, z):
    """Hanging scales."""
    k.pole((x, y, z), (x, y, z + 0.42), 0.012, BRASS, 8)
    k.turned((x, y, z), [(0.07, 0), (0.07, 0.012), (0.02, 0.03)], BRASS, 14)
    k.pole((x - 0.17, y, z + 0.425), (x + 0.17, y, z + 0.4), 0.007, BRASS, 6)
    for s in (-1, 1):
        q = Vector((x + s * 0.17, y, z + 0.4))
        for t in (0, 2.1, 4.2):
            k.pole(q, q + Vector((math.cos(t) * 0.07, math.sin(t) * 0.07, -0.24)), 0.002, ROPE, 4)
        k.turned(q - Vector((0, 0, 0.26)), [(0.02, 0), (0.06, 0.008), (0.078, 0.024), (0.07, 0.024), (0.02, 0.01)], BRASS, 14)


@kit
def TP_Stall_A():
    def goods(k):
        def round_(what, s):
            return lambda p, i: k.lump(p, (s, s, s * 0.9), what, 0.12, i, 2)
        tray(k, -1.05, -0.3, 0.85, 0.46, 0.5, round_(RED, 0.042))
        tray(k, -0.52, -0.3, 0.85, 0.46, 0.5, round_(LEAF, 0.055))
        tray(k, 0.01, -0.3, 0.85, 0.46, 0.5, round_(CLAY, 0.045))
        balance(k, 0.5, -0.28, 0.845)
        basket(k, (0.98, -0.3, 0.85), 0.2, 0.17)
        for i in range(16):
            k.lump((0.98 + 0.12 * math.cos(i * 2.4), -0.3 + 0.12 * math.sin(i * 2.4), 1.01 + 0.012 * (i % 4)), (0.05, 0.032, 0.03), BONE, 0.15, i, 1)
        for i in range(5):
            bag(k, (-0.75 + i * 0.36, 0.5, 0.43), (0.13, 0.11, 0.22), (CLOTH, LINEN)[i % 2], i)
        for i in range(9):  # strings of roots from the front pole
            x = -1.15 + i * 0.27
            k.pole((x, -0.84, 2.03), (x, -0.84, 1.62), 0.004, ROPE, 4)
            for j in range(5):
                k.lump((x + 0.018 * (-1) ** j, -0.84, 1.62 + j * 0.055), (0.026, 0.026, 0.03), (CLAY, BONE, RED)[i % 3], 0.1, i * 5 + j, 1)
    awning_stall("TP_Stall_A", (LINEN, RED), goods)


@kit
def TP_Stall_B():
    def goods(k):
        for j in range(3):  # bolts of cloth
            for i in range(8 - j):
                x = -1.1 + (i + j * 0.5) * 0.17
                k.tube([(x, -0.56, 0.92 + j * 0.13), (x, -0.06, 0.92 + j * 0.13)], 0.07, (RED, LINEN, FADED, HIDE, CLOTH, TARP)[(i * 5 + j * 2) % 6], 14, True)
                k.disc((x, -0.565, 0.92 + j * 0.13), (0, -1, 0), 0.02, 0.014, WOOD, 8)
        for i in range(4):  # folded pieces
            for j in range(5):
                k.box((0.38 + i * 0.24, -0.5 + 0.01 * (j % 2), 0.85 + j * 0.035), (0.58 + i * 0.24, -0.18, 0.88 + j * 0.035), (LINEN, FADED, RED, CLOTH)[(i + j) % 4], 0.012)
        for i in range(6):  # shirts and hides on the back pole
            x = -1.1 + i * 0.44
            k.cloth(x - 0.17, x + 0.17, 1.35, 2.38, 0.7, (FADED, RED, HIDE, LINEN, CLOTH, TARP)[i], 0.05, 2, 0.09, i, 10, 12)
        for i in range(3):
            basket(k, (-0.7 + i * 0.7, 0.5, 0.43), 0.14, 0.2)
    awning_stall("TP_Stall_B", (FADED, LINEN), goods)


@kit
def TP_Stall_C():
    def goods(k):
        for i in range(7):  # pans from the pole
            x = -1.15 + i * 0.38
            k.pole((x, -0.8, 2.03), (x, -0.8, 1.86), 0.004, RUST, 4)
            k.box((x - 0.012, -0.81, 1.62), (x + 0.012, -0.795, 1.86), IRON, 0.003)
            k.turned((x, -0.8, 1.52), [(0.03, 0), (0.105, 0.004), (0.12, 0.035), (0.112, 0.035), (0.1, 0.012), (0.02, 0.01)], (IRON, BRASS, DARK)[i % 3], 16, rx(90))
        for i in range(8):  # knives, hinges and nails on the board
            k.box((-1.2 + i * 0.13, -0.52, 0.846), (-1.17 + i * 0.13, -0.26, 0.852), GREY, 0.002, rz(k.r.uniform(-6, 6)), (-1.185 + i * 0.13, -0.4, 0.85))
            k.box((-1.195 + i * 0.13, -0.26, 0.845), (-1.165 + i * 0.13, -0.15, 0.866), LOG, 0.006)
        tray(k, 0.1, -0.3, 0.85, 0.42, 0.44, lambda p, i: k.pole(p, p + Vector((k.r.uniform(-0.05, 0.05), k.r.uniform(-0.05, 0.05), 0.012)), 0.005, RUST, 5))
        for i in range(4):
            jar(k, (0.56 + i * 0.21, -0.32 + 0.06 * (i % 2), 0.85), 0.46 + 0.1 * (i % 3), (CLAY, MUD, CLAY, STONE)[i])
        for i in range(3):
            D.can(k, (-0.7 + i * 0.42, 0.5, 0.42), (ZINC, GREEN, RUST)[i], 20 * i, 0.7)
        D.lantern(k, (1.0, 0.5, 0.42), 0.9, IRON)
        for i in range(3):
            D.rope(k, (-1.3, 0.68, 1.9 - 0.12 * i), (-0.4, 0.72, 2.2 - 0.1 * i), 0.3, 0.012)
    awning_stall("TP_Stall_C", (TARP, FADED), goods)


@kit
def TP_Stall_D():
    """The clans' stall: mats for a roof, baskets, gourds, dried fish and skins."""
    def goods(k):
        for i in range(4):
            basket(k, (-1.05 + i * 0.42, -0.3 + 0.05 * (i % 2), 0.85), 0.17, 0.13 + 0.03 * (i % 2))
            for j in range(14):
                k.lump((-1.05 + i * 0.42 + 0.1 * math.cos(j * 2.4), -0.3 + 0.05 * (i % 2) + 0.1 * math.sin(j * 2.4), 0.98 + 0.03 * (i % 2) + 0.012 * (j % 4)), ((0.045, 0.045, 0.04), (0.03, 0.03, 0.028), (0.06, 0.03, 0.03), (0.04, 0.04, 0.05))[i], (CLAY, RED, BONE, LEAF)[i], 0.15, j, 1)
        for i in range(3):
            jar(k, (0.72 + i * 0.22, -0.32 + 0.07 * (i % 2), 0.85), 0.5 + 0.08 * (i % 2), (CLAY, MUD, CLAY)[i])
        for i in range(5):  # skins over the back pole
            x = -1.1 + i * 0.52
            k.cloth(x - 0.2, x + 0.2, 1.3, 2.4, 0.7, HIDE if i % 2 else CLOTH, 0.05, 2, 0.16, i, 10, 12)
        for i in range(11):  # fish on a cord
            x = -1.2 + i * 0.24
            k.pole((x, -0.84, 2.03), (x, -0.84, 1.86), 0.004, ROPE, 4)
            k.turned((x, -0.84, 1.62), [(0.03, 0), (0.008, 0.035), (0.03, 0.12), (0.034, 0.17), (0.012, 0.25)], BONE if i % 3 else HIDE, 8)
        for i in range(4):
            basket(k, (-0.9 + i * 0.6, 0.5, 0.43), 0.15, 0.2 + 0.05 * (i % 2))
    awning_stall("TP_Stall_D", (MAT, REED), goods, CLOTH)


@kit
def TP_Trough():
    """Two metres, hewn from one trunk, water in it."""
    k = K("TP_Trough")
    seg = 12
    for shell, rad in ((0, 0.27), (1, 0.2)):
        def pt(i, j, rad=rad, shell=shell):
            t = math.pi + math.pi * (i if shell == 0 else seg - i) / seg
            return Vector((-0.92 + 0.06 * shell + (1.84 - 0.12 * shell) * j / 8, math.cos(t) * rad * (1 + 0.03 * math.sin(j * 2.1)), 0.58 + math.sin(t) * rad * 1.25))
        k.grid(pt, seg, 8, BARK if shell == 0 else LOG)
    for s in (-1, 1):
        k.box((s * 0.89 - 0.035, -0.26, 0.24), (s * 0.89 + 0.035, 0.26, 0.6), LOG, 0.02)
        k.box((-0.9, s * 0.235 - 0.035, 0.565), (0.9, s * 0.235 + 0.035, 0.59), LOG, 0.008)
        for y in (-1, 1):
            k.pole((s * 0.6 + 0.05 * y, y * 0.3, 0), (s * 0.6, -y * 0.12, 0.42), 0.04, BARK, 7)
    k.box((-0.86, -0.18, 0.49), (0.86, 0.18, 0.5), GLASS, 0)
    straws(k, (-0.8, 0.8, -0.42, 0.42), 0.0, 40, seed=2)
    straws(k, (-0.7, 0.7, -0.14, 0.14), 0.5, 8, seed=5)
    for i in range(5):
        k.disc((k.r.uniform(-0.9, 0.9), 0.38 * (-1) ** i, 0.004), (0, 0, 1), 0.13, 0.008, MUD, 9)
    k.done()


@kit
def TP_HayRick():
    """Two metres: hay built round a pole, a net of ropes with stones, a fork left in it."""
    k = K("TP_HayRick")
    prof = [(0.72, 0.0), (0.86, 0.3), (0.9, 0.8), (0.82, 1.2), (0.6, 1.62), (0.3, 1.98), (0.06, 2.2)]
    k.grid(lambda i, j: Vector((math.cos(TAU * i / 30) * prof[j][0] * (1 + 0.05 * noise.noise(Vector((i * 0.6, j, 1)))), math.sin(TAU * i / 30) * prof[j][0] * (1 + 0.05 * noise.noise(Vector((i * 0.7, j, 9)))), prof[j][1])), 30, 6, THATCH, True)
    r = k.r
    for i in range(420):
        t, f = r.uniform(0, TAU), r.uniform(0, 5.99)
        j = int(f)
        q = f - j
        rad, z = prof[j][0] + (prof[j + 1][0] - prof[j][0]) * q, prof[j][1] + (prof[j + 1][1] - prof[j][1]) * q
        o = Vector((math.cos(t), math.sin(t), 0))
        k.blade(o * rad * 0.99 + Vector((0, 0, z)), o * r.uniform(0.2, 0.7) + Vector((r.uniform(-0.4, 0.4), r.uniform(-0.4, 0.4), -0.7)), r.uniform(0.12, 0.3), 0.011, REED if i % 3 else THATCH, 0.5, 2)
    k.pole((0, 0, 1.9), (0.02, 0, 2.62), 0.035, BARK, 7)
    for i in range(6):
        t = TAU * i / 6 + 0.3
        k.tube([(math.cos(t) * (rad + 0.03), math.sin(t) * (rad + 0.03), z) for rad, z in reversed(prof[1:])], 0.01, ROPE, 5, True)
        D.stone(k, (math.cos(t) * 0.92, math.sin(t) * 0.92, 0.26), 0.09, i, RUBBLE)
    k.pole((-0.72, -0.82, 0.25), (-0.5, -0.66, 1.75), 0.017, WOOD, 7)
    straws(k, (-0.95, 0.95, -0.95, 0.95), 0.0, 90, (0.12, 0.3), seed=7)
    k.done()


@kit
def TP_Coop():
    """Two metres: a hen house on legs, a ramp with slats, nest boxes, a run of wire."""
    k = K("TP_Coop")
    for x in (-0.55, 0.55):
        for y in (-0.05, 0.75):
            k.box((x - 0.04, y - 0.04, 0), (x + 0.04, y + 0.04, 0.5), BEAM, 0.008)
    planks(k, -0.65, 0.65, -0.12, 0.82, 0.5, 0.04, (WOOD, SILVER), 0.16)
    for i in range(8):
        a, b = -0.62 + i * 0.155, -0.62 + (i + 1) * 0.155 - 0.004
        for y in (-0.1, 0.78):
            if y < 0 and i in (3, 4):
                k.box((a, y - 0.012, 1.0), (b, y + 0.012, 1.42), WOOD, 0.004)
                continue
            k.box((a, y - 0.012, 0.5), (b, y + 0.012, 1.42), SILVER if i % 3 else WOOD, 0.004)
    for s in (-1, 1):
        for i in range(6):
            a = -0.1 + i * 0.147
            k.box((s * 0.62 - 0.012, a, 0.5), (s * 0.62 + 0.012, a + 0.143, 1.42 + 0.3 * (1 - abs(a + 0.07 - 0.34) / 0.44)), WOOD if i % 3 else SILVER, 0.004)
        q = [(-0.78, 0.34 + s * 0.62, 1.32), (0.78, 0.34 + s * 0.62, 1.32), (0.78, 0.34, 1.78), (-0.78, 0.34, 1.78)]
        k.plate(q if s < 0 else q[::-1], 0.02, ZINC)
        for i in range(9):
            k.pole((-0.72 + i * 0.18, 0.34 + s * 0.62, 1.335), (-0.72 + i * 0.18, 0.34, 1.795), 0.012, ZINC, 5)
    k.box((-0.15, -0.06, 0.52), (0.15, -0.05, 0.98), RUBBER, 0)
    k.box((-0.14, -0.13, 0.78), (0.14, -0.11, 1.12), WOOD, 0.004)
    m = Vector((0, -0.12, 0.5))
    k.plate([(-0.13, -0.86, 0.02), (0.13, -0.86, 0.02), (0.13, m.y, 0.5), (-0.13, m.y, 0.5)], 0.02, WOOD)
    for i in range(7):
        t = (i + 0.6) / 7.5
        k.box((-0.13, -0.86 + 0.74 * t - 0.012, 0.03 + 0.48 * t), (0.13, -0.86 + 0.74 * t + 0.012, 0.055 + 0.48 * t), LOG, 0.003)
    k.box((0.63, 0.06, 0.6), (0.92, 0.62, 0.9), WOOD, 0.01)
    k.plate([(0.62, 0.02, 1.0), (0.96, 0.02, 0.92), (0.96, 0.66, 0.92), (0.62, 0.66, 1.0)][::-1], 0.018, SILVER)
    for x, y in ((-0.95, -0.95), (0.95, -0.95), (-0.95, 0.0)):
        k.pole((x, y, 0), (x, y, 0.75), 0.022, BARK, 6)
    for a, b in (((-0.95, -0.95), (0.95, -0.95)), ((-0.95, 0.0), (-0.95, -0.95))):
        a, b = Vector((*a, 0)), Vector((*b, 0))
        n = round((b - a).length / 0.09)
        for i in range(n + 1):
            p = a.lerp(b, i / n)
            k.pole(p + Vector((0, 0, 0.02)), a.lerp(b, min(1, (i + 3) / n)) + Vector((0, 0, 0.7)), 0.0028, ZINC, 3)
            k.pole(p + Vector((0, 0, 0.02)), a.lerp(b, max(0, (i - 3) / n)) + Vector((0, 0, 0.7)), 0.0028, ZINC, 3)
        k.pole(a + Vector((0, 0, 0.72)), b + Vector((0, 0, 0.72)), 0.012, BARK, 5)
    straws(k, (-0.9, 0.9, -0.92, -0.1), 0.0, 60, seed=4)
    for i in range(12):
        k.blade((k.r.uniform(-0.8, 0.8), k.r.uniform(-0.9, -0.2), 0.006), (k.r.uniform(-1, 1), k.r.uniform(-1, 1), 0.1), 0.07, 0.022, BONE, 0.2, 3)
    k.done()


@kit
def TP_Hive():
    """A straw skep on a stand, its hood against the rain."""
    k = K("TP_Hive")
    for x in (-0.3, 0.3):
        for y in (-0.24, 0.24):
            k.pole((x * 1.1, y * 1.1, 0), (x, y, 0.46), 0.03, BARK, 7)
    planks(k, -0.42, 0.42, -0.4, 0.36, 0.5, 0.035, (WOOD, SILVER), 0.19, True)
    for i in range(9):  # coils of straw
        z, f = 0.525 + i * 0.05, i / 9
        rad = 0.25 * math.sqrt(max(0.05, 1 - f ** 2.4))
        k.tube([(math.cos(TAU * j / 22) * rad, math.sin(TAU * j / 22) * rad, z + 0.004 * math.sin(j)) for j in range(23)], 0.032, THATCH, 7)
    k.lump((0, 0, 0.96), (0.09, 0.09, 0.05), THATCH, 0.1, 1, 2)
    k.box((-0.05, -0.29, 0.5), (0.05, -0.23, 0.53), RUBBER, 0.004)
    for i in range(26):  # the hood
        t = TAU * i / 26
        k.blade((0, 0, 1.22), (math.cos(t), math.sin(t), -0.75), 0.46, 0.075, THATCH if i % 2 else REED, 0.35, 3)
    k.tie((0, 0, 1.17), (0, 0, 1), 0.05, 3)
    k.done()


@kit
def TP_Cart():
    """Two by three metres: a two-wheeled hand cart resting on its shafts, sacks and a basket in it."""
    k = K("TP_Cart")
    planks(k, -0.52, 0.52, -0.5, 0.95, 0.72, 0.035, (WOOD, SILVER, WOOD), 0.15)
    for s in (-1, 1):
        k.pole((s * 0.46, 1.0, 0.66), (s * 0.4, -1.32, 0.3 + 0.3), 0.036, BEAM, 8, 0.02)
        for z in (0.82, 0.97, 1.12):
            k.box((s * 0.52 - 0.014, -0.5, z - 0.055), (s * 0.52 + 0.014, 0.95, z + 0.055), SILVER if z > 0.9 else WOOD, 0.004)
        for y in (-0.44, 0.22, 0.88):
            k.box((s * 0.54 - 0.02, y - 0.028, 0.62), (s * 0.54 + 0.024, y + 0.028, 1.22), BEAM, 0.006)
            k.bolts([(s * 0.565, y, z) for z in (0.82, 1.12)], (s, 0, 0), 0.009, RUST)
        wheel(k, (s * 0.72, 0.28, 0.5), 0.5, (s, 0, 0), 12)
        k.pole((s * 0.35, -0.75, 0.62), (s * 0.35, -0.75, 0), 0.026, BEAM, 7)
    k.pole((-0.8, 0.28, 0.5), (0.8, 0.28, 0.5), 0.035, RUST, 8)
    for i in range(7):
        a = -0.5 + i * 0.143
        k.box((a, 0.93, 0.74), (a + 0.139, 0.955, 1.16), WOOD, 0.004)
    k.pole((-0.42, -1.28, 0.6), (0.42, -1.28, 0.6), 0.02, LOG, 7)
    for i, (x, y) in enumerate(((-0.24, 0.62), (0.22, 0.56), (-0.2, 0.12), (0.24, 0.05))):
        bag(k, (x, y, 0.72), (0.21, 0.17, 0.34), (CLOTH, LINEN, CLOTH, FADED)[i], i)
    basket(k, (0.0, -0.3, 0.72), 0.2, 0.24)
    for i in range(12):
        k.lump((0.11 * math.cos(i * 2.4), -0.3 + 0.11 * math.sin(i * 2.4), 0.95 + 0.01 * (i % 4)), (0.05, 0.05, 0.045), CLAY, 0.15, i, 1)
    k.done()


@kit
def TP_HitchRail():
    k = K("TP_HitchRail")
    for x in (-0.8, 0.8):
        k.pole((x, 0, 0), (x, 0, 1.12), 0.06, BARK, 9, 0.01)
        D.tuft(k, (x + 0.08, 0.05, 0), 8, 0.2, int(x * 10) + 20)
    k.pole((-0.96, 0, 1.0), (0.96, 0, 1.02), 0.045, LOG, 9, 0.02)
    for x in (-0.8, 0.8):
        k.tie((x, 0, 1.0), (0, 0, 1), 0.065, 5)
    k.tie((0.15, 0, 1.02), (1, 0, 0), 0.05, 4)
    D.rope(k, (0.15, -0.05, 0.98), (0.32, -0.16, 0.02), 0.02, 0.012)
    k.tube([(-0.35, -0.05, 1.03), (-0.36, -0.08, 0.7), (-0.3, -0.09, 0.62), (-0.24, -0.08, 0.7), (-0.25, -0.05, 1.03)], 0.012, HIDE, 6)
    straws(k, (-0.9, 0.9, -0.4, 0.4), 0.0, 40, seed=9)
    for i in range(4):
        k.lump((-0.5 + 0.3 * i, 0.25 * (-1) ** i, 0.02), (0.09, 0.07, 0.03), MUD, 0.3, i, 2)
    k.done()


# ---- trades ----
def anvil(k, z=0.0):
    k.box((-0.1, -0.16, z), (0.1, 0.16, z + 0.05), IRON, 0.012)
    k.box((-0.055, -0.1, z + 0.05), (0.055, 0.1, z + 0.13), IRON, 0.014)
    k.box((-0.07, -0.2, z + 0.13), (0.07, 0.2, z + 0.25), IRON, 0.01)
    k.box((-0.066, -0.19, z + 0.247), (0.066, 0.19, z + 0.254), GREY, 0.003)
    k.tube([(0, -0.19, z + 0.2), (0, -0.28, z + 0.205), (0, -0.38, z + 0.215), (0, -0.44, z + 0.23)], 0.045, IRON, 10, True)
    k.box((-0.05, 0.19, z + 0.17), (0.05, 0.28, z + 0.25), IRON, 0.006)


@kit
def TP_Anvil():
    """An anvil on its stump, hammer and tongs, a quenching tub."""
    k = K("TP_Anvil")
    k.pole((0.05, 0.05, 0), (0.05, 0.05, 0.5), 0.22, BARK, 14)
    k.disc((0.05, 0.05, 0.5), (0, 0, 1), 0.205, 0.012, LOG, 14)
    for z in (0.08, 0.4):
        k.tube([(0.05 + math.cos(TAU * i / 20) * 0.225, 0.05 + math.sin(TAU * i / 20) * 0.225, z) for i in range(21)], 0.013, RUST, 5)
    k.place(lambda: anvil(k, 0.505), 90, (0.05, 0.05, 0))
    k.pole((0.02, 0.0, 0.775), (0.2, 0.18, 0.775), 0.014, WOOD, 7)
    k.box((-0.05, -0.035, 0.76), (0.05, 0.035, 0.82), IRON, 0.008, rz(45), (0, 0, 0.78))
    for s in (-1, 1):
        k.tube([(0.3, 0.06 + 0.012 * s, 0.05), (0.27, 0.05 + 0.02 * s, 0.32), (0.265, 0.05, 0.45), (0.26, 0.05 - 0.02 * s, 0.54)], 0.008, RUST, 5, True)
    k.turned((-0.28, -0.27, 0), [(0.15, 0), (0.17, 0.27), (0.155, 0.27), (0.15, 0.2)], BEAM, 14)
    for z in (0.05, 0.21):
        k.tube([(-0.28 + math.cos(TAU * i / 18) * (0.154 + 0.07 * z), -0.27 + math.sin(TAU * i / 18) * (0.154 + 0.07 * z), z) for i in range(19)], 0.008, RUST, 5)
    k.disc((-0.28, -0.27, 0.205), (0, 0, 1), 0.15, 0.01, GLASS, 14)
    for i in range(12):
        D.bent(k, (k.r.uniform(-0.4, 0.4), k.r.uniform(-0.4, 0.4), 0.012), 0.05, 0.03, RUST, rx(90), i)
    k.done()


@kit
def TP_Grindstone():
    k = K("TP_Grindstone")
    for x in (-0.17, 0.17):
        for s in (-1, 1):
            k.pole((x, s * 0.34, 0), (x, s * 0.05, 0.72), 0.03, BEAM, 7)
        k.box((x - 0.03, -0.3, 0.22), (x + 0.03, 0.3, 0.28), BEAM, 0.006)
    k.turned((-0.06, 0, 0.72), [(0.05, 0), (0.3, 0.005), (0.305, 0.06), (0.3, 0.115), (0.05, 0.12)], STONE, 30, ry(90))
    k.pole((-0.25, 0, 0.72), (0.3, 0, 0.72), 0.018, RUST, 8)
    k.tube([(0.3, 0, 0.72), (0.33, 0, 0.72), (0.33, 0.12, 0.6), (0.44, 0.12, 0.6)], 0.014, RUST, 6, True)
    k.box((-0.13, -0.2, 0.27), (0.13, 0.2, 0.42), WOOD, 0.01)
    k.box((-0.11, -0.18, 0.4), (0.11, 0.18, 0.425), GLASS, 0)
    k.pole((-0.17, -0.05, 0.75), (-0.17, -0.3, 1.1), 0.014, BARK, 6)
    k.turned((-0.05, -0.2, 0.98), [(0.03, 0), (0.05, 0.12), (0.045, 0.12)], ZINC, 10)
    k.pole((-0.17, -0.22, 1.06), (-0.04, -0.2, 1.1), 0.007, RUST, 5)
    k.done()


@kit
def TP_Lumber():
    """Two metres of sawn boards on bearers, laths between the layers, one end painted."""
    k = K("TP_Lumber")
    for x in (-0.65, 0, 0.65):
        k.box((x - 0.05, -0.44, 0), (x + 0.05, 0.44, 0.1), BEAM, 0.01)
    z = 0.1
    for row in range(6):
        for i in range(4):
            a = -0.41 + i * 0.207
            e, f = k.r.uniform(-0.05, 0.05), k.r.uniform(-0.05, 0.05)
            if row == 5 and i in (1, 3):
                continue
            k.box((-0.92 + e, a, z), (0.92 + f, a + 0.195, z + 0.055), (WOOD, WOOD, LOG, SILVER)[(row * 3 + i) % 4], 0.004)
        z += 0.055
        for x in (-0.6, 0.6):
            k.box((x - 0.02, -0.42, z), (x + 0.02, 0.42, z + 0.018), WOOD, 0.002)
        z += 0.018
    k.cloth(-0.3, 0.6, z - 0.3, z + 0.004, -0.44, LINEN, 0.02, 2, 0.05, 3, 8, 4)
    k.plate([(-0.3, -0.44, z), (0.6, -0.44, z), (0.6, 0.3, z + 0.01), (-0.3, 0.3, z + 0.01)], 0.006, LINEN)
    D.stone(k, (0.4, 0.1, z + 0.05), 0.09, 3)
    for i in range(10):
        D.tuft(k, (k.r.uniform(-0.9, 0.9), 0.46 * (-1) ** i, 0), 6, 0.16, i)
    k.done()


@kit
def TP_SawHorse():
    """Two trestles with a half-sawn trunk, a two-man saw stuck in it."""
    k = K("TP_SawHorse")
    for x in (-0.55, 0.55):
        for s in (-1, 1):
            k.pole((x, s * 0.34, 0), (x, -s * 0.2, 0.92), 0.036, BEAM, 7)
        k.pole((x, -0.2, 0.36), (x, 0.2, 0.36), 0.026, BEAM, 7)
        k.tie((x, 0, 0.58), (1, 0, 0), 0.06, 4)
    k.pole((-0.55, 0, 0.36), (0.55, 0, 0.36), 0.026, BEAM, 7)
    k.pole((-0.96, 0, 0.76), (0.9, 0.0, 0.76), 0.14, BARK, 14, 0.01)
    for x, s in ((-0.965, -1), (0.905, 1)):
        k.disc((x, 0, 0.76), (s, 0, 0), 0.128, 0.012, LOG, 14)
    k.box((0.155, -0.45, 0.79), (0.158, 0.45, 0.97), GREY, 0.0005)
    for i in range(18):
        k.plate([(0.1565, -0.45 + i * 0.05, 0.79), (0.1565, -0.40 + i * 0.05, 0.79), (0.1565, -0.425 + i * 0.05, 0.76)], 0.003, GREY)
    for s in (-1, 1):
        k.pole((0.1565, s * 0.46, 0.86), (0.1565, s * 0.46, 1.14), 0.017, LOG, 7)
    heap(k, (0.16, 0, 0), 0.3, 0.07, WOOD, 30, (0.03, 0.02, 0.006), LOG)
    for i in range(6):
        k.pole((-0.5 + 0.2 * i, 0.4, 0.05), (-0.42 + 0.2 * i, 0.46, 0.06), 0.045, BARK, 7)
    k.done()


@kit
def TP_Vats():
    """Two metres: two tanner's vats sunk half in the ground, bark liquor in them, a pole of hides over them."""
    k = K("TP_Vats")
    for x, y, liquid in ((-0.48, -0.36, HIDE), (0.46, -0.3, BURNT)):
        cen = Vector((x, y, 0))
        for i in range(20):
            a, b = TAU * i / 20 + 0.01, TAU * (i + 1) / 20 - 0.01
            k.plate([cen + Vector((math.cos(a) * 0.43, math.sin(a) * 0.43, 0)), cen + Vector((math.cos(b) * 0.43, math.sin(b) * 0.43, 0)), cen + Vector((math.cos(b) * 0.46, math.sin(b) * 0.46, 0.52 + k.r.uniform(0, 0.03))), cen + Vector((math.cos(a) * 0.46, math.sin(a) * 0.46, 0.53))], 0.035, BEAM if i % 4 else LOG)
        for z in (0.1, 0.4):
            k.tube([cen + Vector((math.cos(TAU * i / 26) * (0.455 + 0.05 * z), math.sin(TAU * i / 26) * (0.455 + 0.05 * z), z)) for i in range(27)], 0.012, RUST, 5)
        k.disc(cen + Vector((0, 0, 0.42)), (0, 0, 1), 0.44, 0.012, liquid, 24)
        for i in range(5):
            k.lump(cen + Vector((math.cos(i * 1.9) * 0.24, math.sin(i * 1.9) * 0.24, 0.425)), (0.09, 0.05, 0.012), BARK, 0.3, i, 2)
    for x in (-0.9, 0.9):
        for s in (-1, 1):
            k.pole((x, 0.52 + s * 0.3, 0), (x, 0.52 - s * 0.05, 1.8), 0.034, BARK, 7)
        k.tie((x, 0.52, 1.6), (1, 0, 0), 0.05, 4)
    k.pole((-1.0, 0.52, 1.66), (1.0, 0.52, 1.66), 0.032, BARK, 8, 0.02)
    for i in range(4):
        x = -0.66 + i * 0.44
        k.cloth(x - 0.19, x + 0.19, 0.62, 1.68, 0.5, HIDE if i % 2 else FADED, 0.06, 1, 0.2, i, 9, 12)
        k.cloth(x - 0.19, x + 0.19, 0.95, 1.68, 0.57, HIDE if i % 2 else FADED, 0.03, 1, 0.2, i + 9, 9, 8)
    k.pole((0.1, -0.85, 0.02), (0.36, -0.2, 0.95), 0.02, LOG, 7)
    k.box((0.0, -0.98, 0), (0.22, -0.8, 0.05), WOOD, 0.01)
    for i in range(4):
        k.disc((-0.6 + 0.4 * i, -0.86 + 0.05 * (i % 2), 0.004), (0, 0, 1), 0.17, 0.008, BURNT, 11)
    k.done()


@kit
def TP_Kiln():
    """Three metres: a clay kiln like a beehive, its fire mouth, a door bricked up for the next firing, shards."""
    k = K("TP_Kiln")
    prof = [(1.22, 0), (1.26, 0.25), (1.2, 0.8), (1.02, 1.35), (0.72, 1.8), (0.38, 2.05), (0.24, 2.12), (0.24, 2.42), (0.17, 2.42), (0.16, 2.1)]
    k.grid(lambda i, j: Vector((math.cos(TAU * i / 36) * prof[j][0] * (1 + 0.035 * noise.noise(Vector((math.cos(TAU * i / 36) * 2, math.sin(TAU * i / 36) * 2, j * 0.8)))), math.sin(TAU * i / 36) * prof[j][0] * (1 + 0.035 * noise.noise(Vector((math.cos(TAU * i / 36) * 2, math.sin(TAU * i / 36) * 2, j * 0.8)))), prof[j][1])), 36, len(prof) - 1, lambda i, j: BURNT if j >= 6 else MUD, True)
    for z, rad in ((0.42, 1.262), (1.1, 1.12)):
        k.tube([(math.cos(TAU * i / 30) * rad, math.sin(TAU * i / 30) * rad, z) for i in range(31)], 0.03, MUD, 7)
    for i in range(22):  # stones round the foot
        t = TAU * i / 22
        if abs(t - 4.71) > 0.35:
            D.stone(k, (math.cos(t) * 1.27, math.sin(t) * 1.27, 0.07), 0.16, i, RUBBLE)
    for i in range(9):  # the arch of the mouth
        t = math.pi * i / 8
        c = Vector((math.cos(t) * 0.36, -1.3, 0.38 + math.sin(t) * 0.3))
        k.box(c - Vector((0.07, 0.12, 0.05)), c + Vector((0.07, 0.12, 0.05)), BRICK, 0.012, ry(-math.degrees(t)), c)
    for s in (-1, 1):
        for j in range(3):
            k.box((s * 0.36 - 0.08, -1.42, j * 0.125), (s * 0.36 + 0.08, -1.18, j * 0.125 + 0.12), BRICK, 0.012)
    k.box((-0.29, -1.33, 0), (0.29, -1.12, 0.6), RUBBER, 0.02)
    heap(k, (0, -1.32, 0), 0.24, 0.1, COAL, 26, (0.04, 0.035, 0.025))
    for i in range(3):
        k.pole((-0.1 + 0.1 * i, -1.48, 0.06), (0.02 + 0.05 * i, -1.16, 0.12), 0.03, BURNT, 7)
    for i in range(4):
        jar(k, (-1.02 + 0.26 * (i % 2), -1.12 + 0.3 * (i // 2) - 0.1, 0), 0.62 + 0.12 * (i % 3), CLAY)
    for i in range(16):
        t = k.r.uniform(-0.6, 0.6)
        D.bent(k, (0.7 + 0.35 * math.sin(i * 2.2), -1.12 + 0.18 * math.cos(i * 3.1), 0.02), 0.12, 0.09, CLAY, rx(80 + 20 * t), i, 0.6)
    k.done()


@kit
def TP_Oven():
    """Two metres: a bread oven of clay under a lid of shingles, its peel, loaves on the shelf."""
    k = K("TP_Oven")
    stones(k, -0.8, 0.8, -0.7, 0.8, 0, 0.72)
    k.box((-0.88, -0.86, 0.72), (0.88, 0.86, 0.79), SLATE, 0.012)
    prof = [(0.72, 0.79), (0.73, 0.95), (0.66, 1.2), (0.48, 1.42), (0.22, 1.54), (0.02, 1.57)]
    k.grid(lambda i, j: Vector((math.cos(TAU * i / 28) * prof[j][0], 0.08 + math.sin(TAU * i / 28) * prof[j][0] * 0.95, prof[j][1] + 0.02 * noise.noise(Vector((i * 0.5, j, 3))))), 28, 5, CLAY, True)
    k.turned((0, 0.42, 1.36), [(0.13, 0), (0.12, 0.5), (0.15, 0.52), (0.15, 0.58), (0.09, 0.58), (0.09, 0.3)], MUD, 14)
    for i in range(9):
        t = math.pi * i / 8
        c = Vector((math.cos(t) * 0.3, -0.62, 0.86 + math.sin(t) * 0.24))
        k.box(c - Vector((0.05, 0.06, 0.045)), c + Vector((0.05, 0.06, 0.045)), BRICK, 0.01, ry(-math.degrees(t)), c)
    k.box((-0.25, -0.63, 0.79), (0.25, -0.52, 1.04), RUBBER, 0.03)
    k.box((-0.2, -0.7, 0.0), (0.2, -0.66, 0.42), RUBBER, 0.02)
    for i in range(6):
        k.pole((-0.15 + 0.06 * i, -0.86 + 0.02 * (i % 2), 0.05 + 0.09 * (i // 3)), (-0.13 + 0.06 * i, -0.5, 0.05 + 0.09 * (i // 3)), 0.035, BARK, 7)
    k.pole((0.92, -0.92, 0.02), (0.74, -0.6, 1.72), 0.017, WOOD, 7)
    k.box((0.62, -0.66, 1.66), (0.86, -0.63, 2.0), WOOD, 0.01, rz(20), (0.74, -0.6, 1.8))
    for i in range(5):
        k.lump((-0.68 + 0.09 * (i % 2), -0.72 + 0.2 * (i // 2) * 0.6, 0.83 + 0.075 * (i % 2)), (0.11, 0.075, 0.055), HIDE, 0.1, i, 2)
    for i in range(3):
        k.disc((-0.2 + 0.25 * i, -0.95, 0.004), (0, 0, 1), 0.14, 0.008, COAL, 10)
    k.done()


@kit
def TP_PotterWheel():
    k = K("TP_PotterWheel")
    for x in (-0.38, 0.38):
        for y in (-0.3, 0.3):
            k.box((x - 0.035, y - 0.035, 0), (x + 0.035, y + 0.035, 0.74), BEAM, 0.008)
    planks(k, -0.44, 0.44, -0.36, 0.36, 0.76, 0.03, (WOOD, SILVER), 0.18, True)
    k.turned((0, 0, 0.12), [(0.05, 0), (0.33, 0.005), (0.34, 0.05), (0.05, 0.06)], STONE, 24)
    k.pole((0, 0, 0), (0, 0, 0.84), 0.025, RUST, 8)
    k.turned((0, -0.05, 0.8), [(0.17, 0), (0.17, 0.03), (0.02, 0.031)], LOG, 22)
    k.turned((0, -0.05, 0.83), [(0.07, 0), (0.115, 0.07), (0.12, 0.13), (0.085, 0.2), (0.1, 0.235), (0.088, 0.235), (0.07, 0.19)], MUD, 24)
    k.lump((0.29, 0.18, 0.82), (0.11, 0.1, 0.08), MUD, 0.15, 2, 2)
    k.turned((-0.3, 0.2, 0.77), [(0.08, 0), (0.1, 0.06), (0.09, 0.06), (0.07, 0.02)], CLAY, 14)
    k.done()


@kit
def TP_WashTub():
    """A tub, a washboard, a basket of wet cloth."""
    k = K("TP_WashTub")
    k.turned((-0.08, 0.05, 0), [(0.27, 0), (0.33, 0.36), (0.31, 0.36), (0.29, 0.26)], BEAM, 20)
    for z in (0.06, 0.28):
        k.tube([(-0.08 + math.cos(TAU * i / 22) * (0.274 + 0.168 * z), 0.05 + math.sin(TAU * i / 22) * (0.274 + 0.168 * z), z) for i in range(23)], 0.01, RUST, 5)
    k.disc((-0.08, 0.05, 0.27), (0, 0, 1), 0.3, 0.012, GLASS, 20)
    for i in range(7):
        k.lump((-0.08 + 0.13 * math.cos(i * 2.2), 0.05 + 0.13 * math.sin(i * 2.2), 0.285), (0.09, 0.07, 0.03), LINEN if i % 3 else FADED, 0.35, i, 2)
    o = Vector((-0.08, -0.16, 0.2))
    m = rx(-24)
    k.box(o + Vector((-0.13, -0.012, 0)), o + Vector((0.13, 0.012, 0.42)), WOOD, 0.008, m, o)
    for i in range(10):
        k.box(o + Vector((-0.1, -0.022, 0.06 + i * 0.027)), o + Vector((0.1, -0.01, 0.075 + i * 0.027)), ZINC, 0.004, m, o)
    basket(k, (0.31, -0.29, 0), 0.16, 0.2)
    for i in range(6):
        k.lump((0.31 + 0.07 * math.cos(i * 2), -0.29 + 0.07 * math.sin(i * 2), 0.21 + 0.012 * i), (0.09, 0.07, 0.035), (FADED, LINEN, RED)[i % 3], 0.3, i, 2)
    for i in range(3):
        k.disc((-0.3 + 0.25 * i, -0.36 + 0.03 * i, 0.003), (0, 0, 1), 0.12, 0.006, MUD, 10)
    k.done()


@kit
def TP_Barrels():
    k = K("TP_Barrels")
    cask(k, (-0.2, 0.17, 0))
    cask(k, (0.27, -0.02, 0), 0.72)
    cask(k, (-0.16, -0.27, 0), 0.62)
    k.pole((-0.2, -0.13, 0.2), (-0.2, -0.2, 0.2), 0.018, BRASS, 8)
    k.box((-0.21, -0.2, 0.19), (-0.19, -0.18, 0.27), BRASS, 0.003)
    k.turned((0.27, -0.02, 0.595), [(0.05, 0), (0.055, 0.09), (0.047, 0.09)], CLAY, 12)
    k.done()


@kit
def TP_Sacks():
    k = K("TP_Sacks")
    for i, (x, y, z, s) in enumerate(((-0.24, 0.17, 0, 1.0), (0.2, 0.2, 0, 1.05), (0.28, -0.2, 0, 0.95), (-0.14, -0.23, 0, 0.9), (0.02, 0.1, 0.44, 0.85))):
        bag(k, (x, y, z), (0.23 * s, 0.18 * s, 0.42 * s), (CLOTH, LINEN, FADED, CLOTH, LINEN)[i], i + 3)
    heap(k, (-0.4, -0.38, 0), 0.09, 0.03, BONE, 14, (0.012, 0.008, 0.006))
    k.done()


@kit
def TP_Millstone():
    """Two metres: the pair of stones that grind, a hopper over them, flour on everything."""
    k = K("TP_Millstone")
    for x in (-0.75, 0.75):
        for y in (-0.75, 0.75):
            k.box((x - 0.07, y - 0.07, 0), (x + 0.07, y + 0.07, 0.56), BEAM, 0.014)
    planks(k, -0.88, 0.88, -0.88, 0.88, 0.62, 0.07, (BEAM, WOOD), 0.22)
    k.turned((0, 0, 0.625), [(0.66, 0), (0.67, 0.18), (0.1, 0.19)], STONE, 34)
    k.turned((0, 0, 0.83), [(0.64, 0), (0.65, 0.2), (0.12, 0.24), (0.1, 0.2)], RUBBLE, 34)
    k.tube([(math.cos(TAU * i / 34) * 0.655, math.sin(TAU * i / 34) * 0.655, 0.94) for i in range(35)], 0.02, RUST, 6)
    for s in (-1, 1):
        k.pole((s * 0.55, 0.0, 0.62), (s * 0.3, 0.0, 1.55), 0.03, BEAM, 7)
        k.pole((0, s * 0.68, 0.62), (0, s * 0.3, 1.55), 0.03, BEAM, 7)
    for a in range(4):
        k.place(lambda: k.plate([(-0.38, -0.38, 1.7), (0.38, -0.38, 1.7), (0.07, -0.07, 1.22), (-0.07, -0.07, 1.22)][::-1], 0.02, WOOD), a * 90)
    heap(k, (0, 0, 1.52), 0.28, 0.09, BONE, 40, (0.02, 0.014, 0.01))
    k.plate([(-0.16, -0.6, 0.7), (0.16, -0.6, 0.7), (0.13, -0.98, 0.42), (-0.13, -0.98, 0.42)][::-1], 0.02, WOOD)
    bag(k, (0, -0.88, 0), (0.18, 0.1, 0.34), LINEN, 4)
    heap(k, (0.62, -0.68, 0.625), 0.16, 0.05, LINEN, 10, (0.02, 0.02, 0.008))
    k.done()


@kit
def TP_Butt():
    """A straw target on a trestle, arrows in it, its face painted in rings."""
    k = K("TP_Butt")
    for s in (-1, 1):
        k.pole((s * 0.4, -0.12, 0), (s * 0.22, 0.02, 1.72), 0.034, BARK, 7)
    k.pole((0, 0.44, 0), (0, 0.04, 1.6), 0.034, BARK, 7)
    k.pole((-0.36, -0.08, 0.5), (0.36, -0.08, 0.5), 0.028, BARK, 7)
    for i in range(8):
        rad = 0.06 + i * 0.058
        k.tube([(math.cos(TAU * j / 30) * rad, -0.14 + 0.2 * math.sin(TAU * j / 30) * rad * 0.25, 1.05 + math.sin(TAU * j / 30) * rad) for j in range(31)], 0.045, THATCH, 7)
    for i, (rad, what) in enumerate(((0.43, LINEN), (0.3, RED), (0.16, LINEN), (0.06, RED))):
        k.disc((0, -0.19 - 0.003 * i, 1.05), (0, -1, 0.05), rad, 0.004, what, 26)
    r = random.Random(4)
    for i in range(6):
        p = Vector((r.uniform(-0.26, 0.26), -0.2, 1.05 + r.uniform(-0.26, 0.26)))
        w = Vector((r.uniform(-0.12, 0.12), -1, r.uniform(-0.05, 0.12))).normalized()
        k.pole(p, p + w * 0.42, 0.0055, WOOD, 5)
        for t in (0, 2.1, 4.2):
            k.plate([p + w * 0.33, p + w * 0.42, p + w * 0.41 + Vector((math.cos(t) * 0.024, 0, math.sin(t) * 0.024)), p + w * 0.34 + Vector((math.cos(t) * 0.022, 0, math.sin(t) * 0.022))], 0.002, BONE)
    straws(k, (-0.45, 0.45, -0.48, 0.3), 0.0, 40, seed=3)
    k.done()


@kit
def TP_DrillPost():
    """What recruits hit: a post in sacking with arms of wood and an old shield."""
    k = K("TP_DrillPost")
    for t in (0, 1.57):
        k.box((-0.42, -0.05, 0), (0.42, 0.05, 0.09), BEAM, 0.01, rz(math.degrees(t)), (0, 0, 0))
    k.pole((0, 0, 0), (0, 0, 1.78), 0.06, BEAM, 10)
    k.grid(lambda i, j: Vector((math.cos(TAU * i / 16) * (0.13 + 0.05 * math.sin(j * 0.75)) * (1 + 0.05 * math.sin(i * 3 + j)), math.sin(TAU * i / 16) * (0.12 + 0.04 * math.sin(j * 0.75)), 0.78 + j * 0.1)), 16, 7, CLOTH, True)
    for z in (0.8, 1.08, 1.42):
        k.tie((0, 0, z), (0, 0, 1), 0.15, 3)
    k.lump((0, 0, 1.72), (0.12, 0.13, 0.15), LINEN, 0.08, 2, 2)
    k.tie((0, 0, 1.58), (0, 0, 1), 0.07, 3)
    k.pole((-0.42, -0.02, 1.3), (0.46, -0.06, 1.36), 0.03, BARK, 7)
    D.shield(k, (-0.36, -0.14, 1.0), 0.56, 3)
    k.pole((0.44, -0.06, 1.2), (0.44, -0.12, 1.98), 0.018, WOOD, 7)
    for i in range(9):  # where it was hit
        k.box((-0.08 + 0.02 * i, -0.19, 0.9 + 0.06 * (i % 5)), (-0.02 + 0.02 * i, -0.17, 0.912 + 0.06 * (i % 5)), RUBBER, 0.001, ry(30 * (-1) ** i), (0, -0.18, 1.1))
    k.done()


def mound(k, seed):
    k.grid(lambda i, j: Vector((0.36 * (2 * i / 10 - 1), 0.82 * (2 * j / 18 - 1), -0.05 + 0.25 * max(0.0, (1 - (2 * i / 10 - 1) ** 4)) ** 0.5 * max(0.0, (1 - (2 * j / 18 - 1) ** 6)) ** 0.5 * (1 + 0.3 * noise.noise(Vector((i * 0.5, j * 0.4, seed)))))), 10, 18, MUD)
    for i in range(18):
        t = TAU * i / 18
        D.stone(k, (math.cos(t) * 0.36, math.sin(t) * 0.84, 0.03), 0.085, seed * 31 + i, RUBBLE)
    for i in range(7):
        D.tuft(k, (k.r.uniform(-0.28, 0.28), k.r.uniform(-0.7, 0.7), 0.12), 8, 0.14, seed * 9 + i)


@kit
def TP_Grave_A():
    """One by two metres: a mound edged with stones, a slab at its head."""
    k = K("TP_Grave_A")
    mound(k, 1)
    k.box((-0.27, 0.8, 0), (0.27, 0.92, 0.78), SLATE, 0.02, rx(-4), (0, 0.86, 0))
    for i in range(13):
        t = math.pi * i / 12
        u = math.pi * (i + 1) / 12
        if i < 12:
            k.plate([(0, 0.8, 0.76), (math.cos(t) * 0.265, 0.8, 0.76 + math.sin(t) * 0.17), (math.cos(u) * 0.265, 0.8, 0.76 + math.sin(u) * 0.17)], 0.11, SLATE)
    for i, w in enumerate((0.3, 0.36, 0.2)):
        for j in range(round(w / 0.045)):
            k.box((-w / 2 + j * 0.045, 0.75, 0.62 - i * 0.09), (-w / 2 + j * 0.045 + 0.026, 0.79, 0.655 - i * 0.09), DARK, 0.002)
    jar(k, (0.2, 0.55, 0.14), 0.36)
    k.fern((0.2, 0.55, 0.3), 5, 0.16, 0.03, 1.4, 3)
    k.done()


@kit
def TP_Grave_B():
    """A mound with a carved post, a string of beads, a bowl."""
    k = K("TP_Grave_B")
    mound(k, 2)
    D.carved(k, 0, 0.86, 0, 1.12, 0.075, 6, bands=("ring", "zig", "ring"))
    D.mask(k, (0, 0.8, 0.98), 0.2, 0.36, 0.08, 5, fierce=0.2)
    for i in range(13):
        t = math.pi * i / 12
        k.lump((math.cos(t) * 0.11, 0.755, 0.78 - math.sin(t) * 0.12), (0.014, 0.014, 0.014), BONE if i % 3 else RED, 0.05, i, 1)
    k.turned((0.05, 0.4, 0.17), [(0.05, 0), (0.1, 0.05), (0.09, 0.05), (0.04, 0.015)], CLAY, 14)
    k.pole((-0.2, -0.7, 0.2), (-0.12, 0.35, 0.24), 0.013, WOOD, 6)
    k.done()


@kit
def TP_Grave_C():
    """A cairn of field stones over a small one, a board with a notch for each year."""
    k = K("TP_Grave_C")
    r = random.Random(8)
    for j in range(5):
        n = 26 - j * 5
        for i in range(max(3, n)):
            t, f = r.uniform(0, TAU), math.sqrt(r.random())
            D.stone(k, (math.cos(t) * 0.33 * f * (1 - j * 0.12), math.sin(t) * 0.76 * f * (1 - j * 0.12), 0.04 + j * 0.07), r.uniform(0.09, 0.15), j * 40 + i, RUBBLE if i % 3 else STONE)
    k.box((-0.04, 0.82, 0), (0.04, 0.88, 0.95), SILVER, 0.008, ry(4), (0, 0.85, 0))
    k.box((-0.24, 0.79, 0.62), (0.24, 0.82, 0.8), WOOD, 0.008, ry(3), (0, 0.8, 0.7))
    for i in range(9):
        k.box((-0.19 + i * 0.045, 0.785, 0.68), (-0.18 + i * 0.045, 0.792, 0.75), RUBBER, 0.001)
    k.bolts([(x, 0.79, 0.71) for x in (-0.02, 0.02)], rad=0.008, sheet=RUST)
    for i in range(6):
        D.tuft(k, (0.42 * (-1) ** i, -0.7 + i * 0.28, 0), 9, 0.2, i)
    k.done()


@kit
def TP_SolarRack():
    """Three by two metres: six panels on a tilted frame, dust along their lower edges, cable to the ground."""
    k = K("TP_SolarRack")
    lean = 28
    c = Vector((0, 0, 1.02))
    m = rx(lean)
    p = lambda x, y, z=0.0: c + m @ Vector((x, y, z))
    for x in (-1.1, 1.1):
        k.pole((x, -0.62, 0), p(x, -0.7, -0.06), 0.03, ZINC, 8)
        k.pole((x, 0.62, 0), p(x, 0.7, -0.06), 0.03, ZINC, 8)
        k.pole((x, 0.62, 0.1), p(x, -0.6, -0.06), 0.018, ZINC, 6)
        for y in (-0.62, 0.62):
            k.box((x - 0.12, y - 0.12, 0), (x + 0.12, y + 0.12, 0.1), CONCRETE, 0.012)
    for y in (-0.5, 0.5):
        k.box(p(0, y) - Vector((1.42, 0.025, 0.06)), p(0, y) + Vector((1.42, 0.025, 0.0)), GREY, 0.004)
    for i in range(3):
        for j in range(2):
            x0, y0 = -1.425 + i * 0.955, -0.92 + j * 0.93
            q = [p(x0, y0, 0.04), p(x0 + 0.94, y0, 0.04), p(x0 + 0.94, y0 + 0.915, 0.04), p(x0, y0 + 0.915, 0.04)]
            k.plate(q, 0.03, DARK)
            for a in range(7):  # the cells' wires
                k.pole(p(x0 + 0.02 + a * 0.15, y0 + 0.02, 0.058), p(x0 + 0.02 + a * 0.15, y0 + 0.895, 0.058), 0.0028, GREY, 4)
                k.pole(p(x0 + 0.02, y0 + 0.02 + a * 0.1458, 0.058), p(x0 + 0.92, y0 + 0.02 + a * 0.1458, 0.058), 0.0028, GREY, 4)
            for a, b in ((0, 1), (1, 2), (2, 3), (3, 0)):
                k.pole(q[a] + m @ Vector((0, 0, 0.012)), q[b] + m @ Vector((0, 0, 0.012)), 0.014, ZINC, 5)
    k.box((-0.2, 0.18, 0.56), (0.12, 0.32, 0.92), GREY, 0.012)
    k.box((-0.16, 0.165, 0.62), (0.08, 0.182, 0.86), DARK, 0.006)
    D.cable(k, [(-0.04, 0.25, 0.56), (-0.02, 0.25, 0.25), (0.1, 0.25, 0.03), (0.6, 0.3, 0.02), (1.1, 0.5, 0.03)], 0.014)
    for i in range(12):
        D.tuft(k, (k.r.uniform(-1.4, 1.4), k.r.uniform(-0.8, 0.8), 0), 8, 0.18, i)
    k.done()


# ---- on walls and at their feet ----
def bracket(k, z=2.62, out=0.82):
    """The arm a sign hangs from: wrought iron, a scroll under it."""
    k.box((-0.03, -0.075, z - 0.32), (0.03, -0.045, z + 0.1), IRON, 0.006)
    k.bolts([(0, -0.075, z - 0.25), (0, -0.075, z + 0.04)], rad=0.012, sheet=RUST)
    k.pole((0, -0.06, z), (0, -out, z), 0.014, IRON, 7)
    k.tube([(0, -0.07 - 0.36 * t - 0.05 * math.sin(t * 9), z - 0.28 + 0.27 * t ** 0.6) for t in [i / 14 for i in range(15)]], 0.01, IRON, 6, True)
    k.lump((0, -out - 0.02, z), (0.022, 0.022, 0.022), IRON, 0.02, 1, 2)
    for y in (-0.24, -out + 0.08):
        k.tube([(0, y, z), (0.008, y, z - 0.045), (-0.008, y, z - 0.09)], 0.006, IRON, 5, True)


def sign(name, draw, board=True):
    """A sign one can read from both sides without letters: `draw(k)` cuts it about (0, 0), 0.4 m across, looking to +X."""
    k = K("TP_Sign_" + name)
    bracket(k)
    y, z = -0.48, 2.24
    if board:
        k.box((-0.018, y - 0.3, z - 0.29), (0.018, y + 0.3, z + 0.28), PAINT_CREAM, 0.012)
        for a in (-1, 1):
            k.box((-0.028, y + a * 0.3 - 0.022, z - 0.31), (0.028, y + a * 0.3 + 0.022, z + 0.3), BEAM, 0.008)
            k.box((-0.028, y - 0.32, z + a * 0.29 - 0.022), (0.028, y + 0.32, z + a * 0.29 + 0.022), BEAM, 0.008)
    for s in (-1, 1):
        k.place(lambda: draw(k), 0 if s > 0 else 180, (0, y, z))
    k.done()


def cut(k, points, sheet, x=0.018, thick=0.022):
    """A flat shape on the sign's face from (sideways, up)."""
    k.plate([(x + thick / 2, a, b) for a, b in points], thick, sheet)


def ring(k, a, b, rad, wide, sheet, x=0.03, t0=0.0, t1=TAU, n=20):
    k.tube([(x, a + math.cos(t0 + (t1 - t0) * i / n) * rad, b + math.sin(t0 + (t1 - t0) * i / n) * rad) for i in range(n + 1)], wide, sheet, 6, True)


@kit
def TP_Sign_Anvil():
    def draw(k):
        cut(k, [(-0.09, -0.17), (0.09, -0.17), (0.07, -0.12), (0.04, -0.09), (0.04, 0.0), (0.1, 0.04), (0.17, 0.05), (0.17, 0.13), (-0.1, 0.13), (-0.23, 0.09), (-0.11, 0.03), (-0.05, 0.0), (-0.05, -0.09), (-0.08, -0.12)], IRON)
        k.box((0.02, -0.02, 0.17), (0.05, 0.1, 0.23), IRON, 0.006)
        k.pole((0.035, 0.04, 0.2), (0.035, -0.2, 0.15), 0.011, WOOD, 6)
    sign("Anvil", draw)


@kit
def TP_Sign_Mug():
    def draw(k):
        cut(k, [(-0.11, -0.19), (0.11, -0.19), (0.12, 0.1), (-0.12, 0.1)], BRASS)
        ring(k, 0.13, -0.05, 0.08, 0.013, BRASS, 0.03, -1.5, 1.5)
        for i in range(7):
            k.lump((0.028, -0.12 + i * 0.04, 0.12 + 0.02 * (i % 2)), (0.016, 0.036, 0.036), LINEN, 0.1, i, 2)
        for z in (-0.14, 0.05):
            k.box((0.028, -0.118, z), (0.048, 0.118, z + 0.02), RUST, 0.004)
    sign("Mug", draw)


@kit
def TP_Sign_Loaf():
    def draw(k):
        k.lump((0.02, 0, -0.02), (0.035, 0.2, 0.11), HIDE, 0.05, 2, 3)
        for i in range(4):
            k.pole((0.052, -0.13 + i * 0.08, -0.05), (0.052, -0.08 + i * 0.08, 0.05), 0.01, BONE, 5)
        for s in (-1, 1):
            k.tube([(0.026, s * 0.03, -0.2), (0.026, s * 0.12, -0.16), (0.026, s * 0.21, -0.04)], 0.006, BRASS, 5, True)
            for i in range(6):
                k.lump((0.028, s * (0.07 + i * 0.027), -0.185 + i * 0.026), (0.01, 0.022, 0.012), BRASS, 0.05, i, 1)
    sign("Loaf", draw)


@kit
def TP_Sign_Pot():
    def draw(k):
        cut(k, [(-0.15, 0.04), (-0.17, -0.06), (-0.12, -0.17), (0.12, -0.17), (0.17, -0.06), (0.15, 0.04)][::-1], IRON)
        k.box((0.02, -0.17, 0.03), (0.05, 0.17, 0.065), IRON, 0.006)
        ring(k, 0, 0.05, 0.15, 0.009, RUST, 0.034, 0.1, math.pi - 0.1)
        for a in (-0.06, 0.0, 0.06):
            k.tube([(0.026, a + 0.014 * math.sin(i * 1.4), 0.09 + i * 0.025) for i in range(6)], 0.006, LINEN, 5, True)
    sign("Pot", draw)


@kit
def TP_Sign_Shears():
    def draw(k):
        for s in (-1, 1):
            cut(k, [(0.0, 0.0), (s * 0.03, 0.02), (s * 0.13, 0.2), (s * 0.1, 0.21), (-s * 0.015, 0.03)][::s], GREY, 0.018 + 0.012 * (s > 0))
            ring(k, -s * 0.08, -0.13, 0.055, 0.012, DARK)
            k.pole((0.03, 0, 0), (0.03, -s * 0.055, -0.085), 0.013, DARK, 6)
        k.disc((0.05, 0, 0.01), (1, 0, 0), 0.016, 0.02, BRASS, 10)
    sign("Shears", draw)


@kit
def TP_Sign_Cleaver():
    def draw(k):
        cut(k, [(-0.2, -0.02), (0.06, -0.02), (0.06, 0.15), (-0.18, 0.17)], GREY)
        k.disc((0.042, -0.15, 0.12), (1, 0, 0), 0.014, 0.01, RUBBER, 10)
        k.box((0.02, 0.06, 0.06), (0.05, 0.21, 0.11), LOG, 0.01)
        k.lump((0.025, -0.02, -0.13), (0.025, 0.12, 0.075), RED, 0.08, 1, 3)
        k.pole((0.03, 0.08, -0.13), (0.03, 0.18, -0.16), 0.02, BONE, 7)
    sign("Cleaver", draw)


@kit
def TP_Sign_Saw():
    def draw(k):
        q = [(-0.22, -0.02), (0.08, -0.06), (0.08, 0.1), (-0.22, 0.03)]
        cut(k, q, GREY)
        for i in range(10):
            a = -0.21 + i * 0.029
            cut(k, [(a, -0.022 - i * 0.0039), (a + 0.026, -0.025 - i * 0.0039), (a + 0.013, -0.05 - i * 0.0039)][::-1], GREY)
        ring(k, 0.14, 0.02, 0.055, 0.02, LOG)
        k.box((0.02, -0.18, -0.19), (0.045, 0.18, -0.13), WOOD, 0.006)
    sign("Saw", draw)


@kit
def TP_Sign_Jug():
    def draw(k):
        cut(k, [(-0.06, -0.2), (0.06, -0.2), (0.13, -0.06), (0.11, 0.06), (0.045, 0.12), (0.05, 0.19), (-0.07, 0.19), (-0.045, 0.12), (-0.11, 0.06), (-0.13, -0.06)], CLAY)
        ring(k, 0.1, 0.09, 0.075, 0.012, CLAY, 0.03, -1.4, 1.9)
        for z in (-0.08, 0.02):
            k.box((0.03, -0.115, z), (0.045, 0.115, z + 0.018), PAINT_BLUE, 0.003)
    sign("Jug", draw)


@kit
def TP_Sign_Cog():
    def draw(k):
        ring(k, 0, 0, 0.12, 0.03, RUST, 0.03, n=28)
        for i in range(10):
            t = TAU * i / 10
            c = Vector((0.03, math.cos(t) * 0.17, math.sin(t) * 0.17))
            k.box(c - Vector((0.016, 0.028, 0.024)), c + Vector((0.016, 0.028, 0.024)), RUST, 0.005, rx(math.degrees(t)), c)
        for i in range(3):
            t = TAU * i / 3
            k.pole((0.03, 0, 0), (0.03, math.cos(t) * 0.11, math.sin(t) * 0.11), 0.016, IRON, 6)
        k.disc((0.035, 0, 0), (1, 0, 0), 0.04, 0.03, IRON, 14)
    sign("Cog", draw)


@kit
def TP_Sign_Horseshoe():
    def draw(k):
        ring(k, 0, 0.0, 0.14, 0.026, IRON, 0.028, -0.9, math.pi + 0.9, 26)
        for i in range(7):
            t = -0.6 + (math.pi + 1.2) * i / 6
            k.disc((0.056, math.cos(t) * 0.14, math.sin(t) * 0.14), (1, 0, 0), 0.008, 0.008, GREY, 8)
    sign("Horseshoe", draw)


@kit
def TP_Sign_Healer():
    def draw(k):  # a mortar, its pestle, two leaves
        cut(k, [(-0.07, -0.19), (0.07, -0.19), (0.05, -0.14), (0.12, -0.04), (0.14, 0.03), (-0.14, 0.03), (-0.12, -0.04), (-0.05, -0.14)], BRASS)
        k.pole((0.035, -0.02, 0.02), (0.035, -0.12, 0.2), 0.016, BONE, 8)
        for s, a in ((1, 0.06), (1, 0.12)):
            k.blade((0.034, a, 0.03), (0.02, 0.5 * a * 8, 1), 0.18, 0.06, GREEN, 0.15, 5)
    sign("Healer", draw)


@kit
def TP_Sign_Shield():
    def draw(k):
        cut(k, [(0, -0.21), (0.11, -0.1), (0.15, 0.04), (0.15, 0.18), (-0.15, 0.18), (-0.15, 0.04), (-0.11, -0.1)], PAINT_RED)
        for a, b in (((-0.15, 0.18), (0.15, 0.18)), ((0.15, 0.18), (0.15, 0.04)), ((0.15, 0.04), (0, -0.21)), ((0, -0.21), (-0.15, 0.04)), ((-0.15, 0.04), (-0.15, 0.18))):
            k.pole((0.036, *a), (0.036, *b), 0.011, IRON, 6)
        k.lump((0.045, 0, 0.03), (0.03, 0.045, 0.045), IRON, 0.02, 1, 2)
        k.bolts([(0.04, a, 0.12) for a in (-0.1, 0.1)], (1, 0, 0), 0.012, IRON)
    sign("Shield", draw)


@kit
def TP_Sign_Key():
    def draw(k):
        ring(k, 0, 0.12, 0.065, 0.016, IRON)
        k.pole((0.03, 0, 0.06), (0.03, 0, -0.2), 0.015, IRON, 8)
        for z, w in ((-0.19, 0.08), (-0.13, 0.055)):
            k.box((0.018, 0, z), (0.042, w, z + 0.032), IRON, 0.003)
    sign("Key", draw)


@kit
def TP_Sign_Book():
    def draw(k):
        for s in (-1, 1):
            cut(k, [(0, -0.12), (s * 0.2, -0.08), (s * 0.2, 0.13), (0, 0.09)][::s], LINEN, 0.02)
            cut(k, [(0, -0.14), (s * 0.21, -0.1), (s * 0.21, -0.08), (0, -0.12)][::s], RED, 0.02)
            for i in range(4):
                k.pole((0.044, s * 0.03, 0.05 - i * 0.04), (0.044, s * 0.17, 0.08 - i * 0.04), 0.004, DARK, 4)
        k.pole((0.04, 0, -0.13), (0.04, 0, 0.1), 0.007, RED, 5)
    sign("Book", draw)


@kit
def TP_Sign_Bolt():
    def draw(k):
        cut(k, [(0.03, 0.22), (-0.1, -0.02), (-0.01, -0.02), (-0.05, -0.21), (0.11, 0.05), (0.015, 0.05), (0.09, 0.22)][::-1], RED)
    sign("Bolt", draw)


@kit
def TP_Sign_Scales():
    def draw(k):
        k.pole((0.03, 0, -0.2), (0.03, 0, 0.17), 0.012, BRASS, 7)
        k.pole((0.03, -0.17, 0.13), (0.03, 0.17, 0.13), 0.009, BRASS, 6)
        k.box((0.015, -0.07, -0.22), (0.045, 0.07, -0.19), BRASS, 0.005)
        for s in (-1, 1):
            for d in (-0.05, 0.05):
                k.pole((0.03, s * 0.16, 0.13), (0.03, s * 0.16 + d, -0.04), 0.004, BRASS, 4)
            ring(k, s * 0.16, -0.03, 0.058, 0.009, BRASS, 0.03, math.pi, TAU, 10)
            k.pole((0.03, s * 0.16 - 0.06, -0.035), (0.03, s * 0.16 + 0.06, -0.035), 0.007, BRASS, 5)
    sign("Scales", draw)


@kit
def TP_Sign_Bag():
    def draw(k):
        bag(k, (0.03, -0.05, -0.2), (0.012, 0.13, 0.28), CLOTH, 2)
        k.box((0.02, 0.08, -0.2), (0.05, 0.21, -0.07), PAINT_RED, 0.006)
        k.box((0.02, 0.1, -0.065), (0.05, 0.19, 0.03), WOOD, 0.006)
    sign("Bag", draw)


@kit
def TP_Shop_Counter():
    """Under a shop's window: the shutter let down for a counter, on chains, goods on it, a row of hooks."""
    k = K("TP_Shop_Counter")
    planks(k, -0.46, 0.46, -0.36, -0.07, 0.86, 0.025, (WOOD, SILVER), 0.1, True)
    for x in (-0.42, 0.42):
        D.chain(k, (x, -0.34, 0.87), (x, -0.08, 1.3), 0, 0.03, RUST)
        k.pole((x, -0.07, 0.55), (x, -0.32, 0.83), 0.014, BEAM, 6)
    basket(k, (-0.28, -0.22, 0.865), 0.105, 0.11)
    for i in range(9):
        k.lump((-0.28 + 0.05 * math.cos(i * 2.2), -0.22 + 0.05 * math.sin(i * 2.2), 0.97 + 0.008 * (i % 3)), (0.03, 0.03, 0.028), RED if i % 4 else LEAF, 0.1, i, 1)
    for i in range(3):
        jar(k, (-0.05 + 0.13 * i, -0.2 - 0.03 * (i % 2), 0.865), 0.27 + 0.05 * (i % 2), (CLAY, MUD, CLAY)[i])
    for j in range(3):
        k.box((0.29, -0.32, 0.866 + j * 0.03), (0.43, -0.13, 0.893 + j * 0.03), (LINEN, FADED, RED)[j], 0.008)
    D.crate(k, (-0.2, -0.24, 0), (0.42, 0.22, 0.3))
    bag(k, (0.27, -0.23, 0), (0.15, 0.11, 0.3), CLOTH, 5)
    k.done()


@kit
def TP_Win_Bars():
    """Over a window: bars let into a frame of flat iron, bolted right through the wall."""
    k = K("TP_Win_Bars")
    D.surround(k, -0.36, 0.36, 1.0, 2.05, 0.05, 0.13, 0.155, IRON, 0.004)
    for i in range(6):
        k.pole((-0.3 + i * 0.12, -0.15, 0.98), (-0.3 + i * 0.12, -0.15, 2.07), 0.012, RUST, 7)
    for z in (1.35, 1.7):
        k.box((-0.38, -0.165, z - 0.018), (0.38, -0.155, z + 0.018), IRON, 0.003)
    k.bolts([(x, -0.157, z) for x in (-0.385, 0.385) for z in (0.98, 1.52, 2.07)], rad=0.016, sheet=RUST)
    k.done()


@kit
def TP_Beside_BarnDoor():
    """One leaf of a barn's great doors, slid open against the wall on its rail."""
    k = K("TP_Beside_BarnDoor")
    for i in range(6):
        a = -0.48 + i * 0.16
        k.box((a, -0.16, 0.08), (a + 0.156, -0.125, 2.42), WOOD if i % 3 else SILVER, 0.005)
    for z in (0.2, 1.22, 2.24):
        k.box((-0.48, -0.185, z), (0.48, -0.16, z + 0.14), BEAM, 0.006)
        k.bolts([(-0.42 + 0.21 * i, -0.187, z + 0.07) for i in range(5)], rad=0.008, sheet=RUST)
    for a, b in ((0.34, 1.22), (1.36, 2.24)):
        k.plate([(-0.46, -0.172, a), (-0.34, -0.172, a), (0.46, -0.172, b), (0.34, -0.172, b)], 0.022, BEAM)
    k.box((-0.5, -0.2, 2.55), (0.5, -0.17, 2.61), IRON, 0.004)
    for x in (-0.3, 0.3):
        k.box((x - 0.025, -0.215, 2.2), (x + 0.025, -0.195, 2.62), RUST, 0.004)
        k.disc((x, -0.185, 2.63), (0, 1, 0), 0.055, 0.03, IRON, 14)
    k.tube([(0.4, -0.19, 1.05), (0.4, -0.24, 1.08), (0.4, -0.24, 1.3), (0.4, -0.19, 1.33)], 0.012, RUST, 6, True)
    k.done()


@kit
def TP_Beside_Bench():
    """A bench by the tavern's door, a mug left on it."""
    k = K("TP_Beside_Bench")
    planks(k, -0.48, 0.48, -0.36, -0.08, 0.46, 0.04, (WOOD, SILVER), 0.14, True)
    for x in (-0.38, 0.38):
        k.box((x - 0.03, -0.33, 0), (x + 0.03, -0.1, 0.42), BEAM, 0.008)
    k.box((-0.4, -0.23, 0.16), (0.4, -0.2, 0.22), BEAM, 0.006)
    k.turned((0.2, -0.2, 0.465), [(0.04, 0), (0.043, 0.1), (0.036, 0.1), (0.034, 0.02)], CLAY, 12)
    ring(k, 0, 0, 0.0, 0.001, CLAY)
    k.tube([(0.243, -0.2, 0.55), (0.275, -0.2, 0.54), (0.275, -0.2, 0.5), (0.243, -0.2, 0.485)], 0.007, CLAY, 5, True)
    k.done()


@kit
def TP_Foot_Planks():
    k = K("TP_Foot_Planks")
    for i in range(6):
        x = -0.4 + i * 0.14
        h = k.r.uniform(1.6, 2.5)
        k.box((x, -0.3 + 0.03 * (i % 3), 0), (x + 0.13, -0.27 + 0.03 * (i % 3), h), (WOOD, LOG, SILVER)[i % 3], 0.004, rx(-math.degrees(math.atan2(0.17 + 0.03 * (i % 3), h)) * 0.8) @ ry(k.r.uniform(-2, 2)), (x, -0.28, 0))
    k.done()


@kit
def TP_Foot_Pots():
    k = K("TP_Foot_Pots")
    planks(k, -0.46, 0.46, -0.33, -0.08, 0.34, 0.03, (WOOD, SILVER), 0.12, True)
    for x in (-0.36, 0.0, 0.36):
        k.box((x - 0.06, -0.3, 0), (x + 0.06, -0.12, 0.31), BRICK, 0.012)
    for i in range(4):
        jar(k, (-0.33 + i * 0.22, -0.2, 0.345), 0.44 + 0.09 * (i % 2), (CLAY, MUD, CLAY, STONE)[i])
    for i in range(3):
        k.turned((-0.2 + 0.36 * (i % 2), -0.22, 0.02 + 0.055 * (i // 2)), [(0.05, 0), (0.12, 0.05), (0.11, 0.05), (0.04, 0.012)], CLAY, 14)
    k.done()


@kit
def TP_Foot_Staddle():
    """The mushroom stones a granary stands on: no rat climbs over the cap."""
    k = K("TP_Foot_Staddle")
    for x in (-0.26, 0.26):
        k.turned((x, -0.2, 0), [(0.13, 0), (0.09, 0.3), (0.085, 0.42)], STONE, 12)
        k.turned((x, -0.2, 0.4), [(0.05, 0), (0.17, 0.02), (0.165, 0.06), (0.08, 0.12)], STONE, 16)
        k.box((x - 0.06, -0.3, 0.52), (x + 0.06, -0.06, 0.64), BEAM, 0.01)
    k.box((-0.5, -0.3, 0.62), (0.5, -0.19, 0.76), BEAM, 0.01)
    D.tuft(k, (0, -0.18, 0), 12, 0.24, 2)
    k.done()


@kit
def TP_Foot_Turf():
    """Sods banked against a cold store."""
    k = K("TP_Foot_Turf")
    k.grid(lambda i, j: Vector((-0.5 + i / 10, -0.34 * (1 - (j / 8) ** 1.4) - 0.05 + 0.02 * noise.noise(Vector((i * 0.6 if i % 10 else 0, j * 0.7, 2))), 1.15 * j / 8)), 10, 8, TURF)
    for i in range(60):
        j = k.r.uniform(0, 0.95)
        k.blade((k.r.uniform(-0.48, 0.48), -0.34 * (1 - j ** 1.4) - 0.05, 1.15 * j), (k.r.uniform(-0.4, 0.4), -0.4, 0.8), k.r.uniform(0.08, 0.17), 0.01, TURF, 0.6, 3)
    k.done()


def hooks(k, z=2.3):
    k.box((-0.46, -0.105, z), (0.46, -0.07, z + 0.09), BEAM, 0.006)
    for i in range(5):
        x = -0.38 + i * 0.19
        k.tube([(x, -0.1, z + 0.04), (x, -0.16, z + 0.03), (x, -0.17, z + 0.06)], 0.006, RUST, 5, True)
    return [(-0.38 + i * 0.19, -0.165, z + 0.035) for i in range(5)]


@kit
def TP_Hang_Tools():
    k = K("TP_Hang_Tools")
    h = hooks(k)
    x, y, z = h[0]
    for s in (-1, 1):
        k.tube([(x, y, z), (x + s * 0.025, y, z - 0.25), (x - s * 0.02, y, z - 0.42), (x + s * 0.03, y, z - 0.52)], 0.007, IRON, 5, True)
    x, y, z = h[1]
    k.pole((x, y, z), (x, y, z - 0.42), 0.013, WOOD, 7)
    k.box((x - 0.065, y - 0.025, z - 0.47), (x + 0.065, y + 0.025, z - 0.41), IRON, 0.006)
    x, y, z = h[2]
    ring_ = [(x + math.cos(TAU * i / 18) * 0.11, y, z - 0.12 + math.sin(TAU * i / 18) * 0.12) for i in range(19)]
    k.tube(ring_, 0.014, ROPE, 6)
    k.tube([(a + 0.01, b - 0.02, c - 0.01) for a, b, c in ring_], 0.014, ROPE, 6)
    x, y, z = h[3]
    k.plate([(x - 0.04, y, z - 0.02), (x + 0.04, y, z - 0.02), (x + 0.075, y, z - 0.56), (x - 0.045, y, z - 0.56)][::-1], 0.004, GREY)
    k.box((x - 0.05, y - 0.012, z - 0.04), (x + 0.05, y + 0.012, z + 0.08), LOG, 0.01)
    x, y, z = h[4]
    k.tube([(x + math.cos(t) * 0.07, y, z - 0.08 + math.sin(t) * 0.08) for t in [-0.8 + (math.pi + 1.6) * i / 12 for i in range(13)]], 0.012, IRON, 6, True)
    k.done()


@kit
def TP_Hang_Pans():
    k = K("TP_Hang_Pans")
    for i, (x, y, z) in enumerate(hooks(k)):
        long, rad = 0.2 + 0.04 * (i % 2), 0.075 + 0.016 * (i % 3)
        k.box((x - 0.009, y - 0.006, z - long), (x + 0.009, y + 0.004, z), IRON, 0.002)
        k.turned((x, y + 0.01, z - long - rad), [(0.02, 0), (rad * 0.88, 0.004), (rad, 0.04), (rad * 0.93, 0.04), (rad * 0.82, 0.012), (0.01, 0.012)], (IRON, BRASS, DARK, ZINC, IRON)[i], 18, rx(90))
    k.done()


@kit
def TP_Hang_Meat():
    k = K("TP_Hang_Meat")
    for i, (x, y, z) in enumerate(hooks(k, 2.36)):
        k.pole((x, y, z), (x, y, z - 0.1), 0.004, ROPE, 4)
        if i % 2 == 0:
            k.turned((x, y - 0.02, z - 0.62), [(0.012, 0), (0.05, 0.015), (0.075, 0.05), (0.091, 0.1), (0.097, 0.16), (0.092, 0.23), (0.076, 0.3), (0.055, 0.37), (0.036, 0.43), (0.025, 0.48), (0.024, 0.51), (0.03, 0.53)], RED if i else HIDE, 22)
            k.lump((x, y - 0.02, z - 0.08), (0.028, 0.028, 0.03), BONE, 0.1, i, 2)
        else:
            for j in range(4):
                k.tube([(x + 0.045 * math.sin(t * math.pi), y - 0.02, z - 0.12 - 0.12 * j - 0.11 * t) for t in (0, 0.25, 0.5, 0.75, 1)], 0.021, RED if j % 2 else HIDE, 8, True)
    k.done()


@kit
def TP_Hang_Cloth():
    k = K("TP_Hang_Cloth")
    k.pole((-0.47, -0.2, 2.42), (0.47, -0.2, 2.42), 0.018, WOOD, 7)
    for x in (-0.44, 0.44):
        k.pole((x, -0.06, 2.42), (x, -0.22, 2.42), 0.014, WOOD, 6)
    for i, what in enumerate((RED, LINEN, FADED)):
        x = -0.29 + i * 0.29
        k.cloth(x - 0.12, x + 0.12, 1.15 + 0.12 * (i % 2), 2.43, -0.215, what, 0.05, 2, 0.05, i, 8, 14)
        k.cloth(x - 0.12, x + 0.12, 1.75, 2.43, -0.18, what, 0.02, 2, 0.05, i + 5, 8, 6)
    k.done()


# ---- on roofs ----
def stack(name, sheet, wide, high, pot):
    """A chimney: it goes down through the roof, a cap on it, two pots. 0 is the ridge."""
    k = K(name)
    w = wide / 2
    rows = round((high + 1.4) / 0.125)
    k.box((-w + 0.02, -w + 0.02, -1.4), (w - 0.02, w - 0.02, high), sheet, 0.004)
    for j in range(rows):
        z = -1.4 + j * 0.125
        for side in range(4):
            n = max(2, round(wide / 0.26))
            shift = 0.5 * (j % 2)
            for i in range(n + (1 if shift else 0)):
                a, b = max(-w, -w + (i - shift) * wide / n), min(w, -w + (i + 1 - shift) * wide / n)
                if b - a < 0.03 or z < -0.75:
                    continue
                d = k.r.uniform(0.0, 0.014 if sheet == BRICK else 0.03)
                q = ((a + 0.004, -w - d, z + 0.005), (b - 0.004, -w + 0.05, z + 0.12))
                k.place(lambda q=q: k.box(*q, sheet, 0.006 if sheet == BRICK else 0.016), side * 90)
    for z, out in ((high, 0.05), (high + 0.09, 0.09), (high + 0.18, 0.04)):
        k.box((-w - out, -w - out, z), (w + out, w + out, z + 0.09), SLATE if z > high + 0.1 else sheet, 0.012)
    for i in range(pot):
        x = (i - (pot - 1) / 2) * 0.3
        k.turned((x, 0, high + 0.26), [(0.1, 0), (0.085, 0.28), (0.11, 0.33), (0.11, 0.38), (0.08, 0.38), (0.07, 0.2)], CLAY, 14)
    for s in (-1, 1):  # lead where it leaves the roof
        k.plate([(-w - 0.05, s * (w + 0.02), -0.2), (w + 0.05, s * (w + 0.02), -0.2), (w + 0.05, s * (w + 0.02), 0.08), (-w - 0.05, s * (w + 0.02), 0.08)][::-s], 0.012, ZINC)
    for i in range(5):
        k.lump((k.r.uniform(-w, w), -w - 0.01, high - 0.1 - 0.08 * i), (0.08, 0.012, 0.06), BURNT, 0.3, i, 2)
    k.done()


@kit
def TP_Crown_Chimney_Brick():
    stack("TP_Crown_Chimney_Brick", BRICK, 0.66, 1.15, 2)


@kit
def TP_Crown_Chimney_Stone():
    stack("TP_Crown_Chimney_Stone", RUBBLE, 0.95, 0.95, 1)


@kit
def TP_Crown_Chimney_Pipe():
    """A stove pipe with a hat, stayed with three wires."""
    k = K("TP_Crown_Chimney_Pipe")
    k.pole((0, 0, -1.4), (0, 0, 1.35), 0.11, RUST, 16)
    for z in (0.15, 0.7, 1.2):
        k.tube([(math.cos(TAU * i / 18) * 0.115, math.sin(TAU * i / 18) * 0.115, z) for i in range(19)], 0.012, IRON, 5)
    for i in range(3):
        t = TAU * i / 3
        k.pole((math.cos(t) * 0.1, math.sin(t) * 0.1, 1.33), (math.cos(t) * 0.1, math.sin(t) * 0.1, 1.5), 0.007, RUST, 5)
        k.pole((math.cos(t) * 0.12, math.sin(t) * 0.12, 1.0), (math.cos(t) * 1.0, math.sin(t) * 1.0, -0.35), 0.004, RUST, 4)
    k.turned((0, 0, 1.47), [(0.2, 0), (0.12, 0.1), (0.02, 0.15), (0.0, 0.16)], ZINC, 18)
    k.turned((0, 0, -0.12), [(0.3, 0), (0.17, 0.12), (0.125, 0.3)], ZINC, 18)
    k.done()


@kit
def TP_Crown_Bell():
    """A bell in a little house of its own on the ridge."""
    k = K("TP_Crown_Bell")
    for x in (-0.42, 0.42):
        for y in (-0.42, 0.42):
            k.box((x - 0.055, y - 0.055, -1.1), (x + 0.055, y + 0.055, 1.35), BEAM, 0.01)
    for a in range(4):
        def side():
            for i in range(6):
                k.box((-0.46 + i * 0.155, -0.49, -0.6), (-0.46 + i * 0.155 + 0.15, -0.465, 0.22), WOOD if i % 3 else SILVER, 0.004)
            k.box((-0.52, -0.52, 0.2), (0.52, -0.42, 0.29), BEAM, 0.008)
            k.box((-0.48, -0.47, 1.22), (0.48, -0.38, 1.35), BEAM, 0.008)
            for s in (-1, 1):
                k.pole((s * 0.4, -0.42, 0.95), (s * 0.12, -0.42, 1.24), 0.025, BEAM, 6)
            for row in range(6):
                f, g = 1 - row / 6, 1 - (row + 1.35) / 6
                n = max(1, 6 - row)
                for i in range(n):
                    u, v = -1 + 2 * i / n, -1 + 2 * (i + 1) / n
                    k.plate([(u * 0.66 * f, -0.66 * f, 1.36 + 0.2 * row), ((v - 0.02) * 0.66 * f, -0.66 * f, 1.36 + 0.2 * row), ((v - 0.02) * 0.66 * max(0.02, g), -0.66 * max(0.02, g), 1.36 + 0.27 + 0.2 * row), (u * 0.66 * max(0.02, g), -0.66 * max(0.02, g), 1.36 + 0.27 + 0.2 * row)], 0.022, SLATE if (i + row) % 5 else SILVER)
        k.place(side, a * 90)
    k.pole((-0.44, 0, 1.12), (0.44, 0, 1.12), 0.045, BEAM, 8)
    k.turned((0, 0, 0.56), [(0.27, 0), (0.255, 0.03), (0.2, 0.12), (0.17, 0.3), (0.14, 0.4), (0.05, 0.46), (0.05, 0.5)], BRASS, 26)
    k.turned((0, 0, 0.555), [(0.262, 0.004), (0.02, 0.005)], RUBBER, 26)
    k.pole((0, 0, 0.8), (0.03, 0, 0.5), 0.018, IRON, 7)
    k.lump((0.03, 0, 0.5), (0.045, 0.045, 0.045), IRON, 0.05, 1, 2)
    D.rope(k, (0.05, -0.02, 0.5), (0.3, -0.35, -0.3), 0.08, 0.011)
    k.pole((0, 0, 2.5), (0, 0, 2.95), 0.014, IRON, 6)
    k.lump((0, 0, 2.6), (0.05, 0.05, 0.05), BRASS, 0.02, 1, 2)
    k.done()


@kit
def TP_Crown_Louvre():
    """A long vent on a barn's ridge: slats, a small roof."""
    k = K("TP_Crown_Louvre")
    for s in (-1, 1):
        for i in range(5):
            k.plate([(-1.0, s * 0.42, -0.02 + i * 0.13), (1.0, s * 0.42, -0.02 + i * 0.13), (1.0, s * 0.33, 0.1 + i * 0.13), (-1.0, s * 0.33, 0.1 + i * 0.13)][::-s], 0.02, SILVER if i % 2 else WOOD)
        for x in (-1.0, -0.33, 0.33, 1.0):
            k.box((x - 0.045, s * 0.38 - 0.045, -0.9), (x + 0.045, s * 0.38 + 0.045, 0.68), BEAM, 0.008)
        k.box((s * 1.0 - 0.02, -0.4, -0.9), (s * 1.0 + 0.02, 0.4, 0.68), WOOD, 0.004)
        k.plate([(s * 1.0, -0.4, 0.68), (s * 1.0, 0.4, 0.68), (s * 1.0, 0, 0.93)], 0.04, WOOD)
        q = [(-1.2, s * 0.62, 0.55), (1.2, s * 0.62, 0.55), (1.2, 0, 0.97), (-1.2, 0, 0.97)]
        k.plate(q if s < 0 else q[::-1], 0.03, ZINC)
        for i in range(13):
            k.pole((-1.17 + i * 0.195, s * 0.62, 0.57), (-1.17 + i * 0.195, 0, 0.99), 0.015, ZINC if i % 5 else RUST, 5)
    k.box((-0.95, -0.36, -0.5), (0.95, 0.36, 0.5), RUBBER, 0)
    k.pole((-1.22, 0, 0.99), (1.22, 0, 0.99), 0.035, ZINC, 7)
    k.done()


@kit
def TP_Crown_Vane():
    """A louvred turret with a weather vane, a running beast on it."""
    k = K("TP_Crown_Vane")
    for a in range(4):
        def side():
            for i in range(6):
                k.plate([(-0.42, -0.44, 0.0 + i * 0.13), (0.42, -0.44, 0.0 + i * 0.13), (0.42, -0.36, 0.11 + i * 0.13), (-0.42, -0.36, 0.11 + i * 0.13)], 0.018, SILVER if i % 2 else WOOD)
            k.box((-0.46, -0.44, -0.9), (0.46, -0.41, 0.0), WOOD, 0.004)
            k.box((-0.47, -0.47, -0.9), (-0.38, -0.38, 0.86), BEAM, 0.008)
            k.plate([(-0.62, -0.62, 0.8), (0.62, -0.62, 0.8), (0.0, 0.0, 1.5)], 0.025, ZINC)
            k.pole((-0.62, -0.62, 0.81), (0, 0, 1.52), 0.02, ZINC, 5)
        k.place(side, a * 90)
    k.box((-0.36, -0.36, -0.5), (0.36, 0.36, 0.78), RUBBER, 0)
    k.pole((0, 0, 1.45), (0, 0, 2.4), 0.014, IRON, 7)
    for i in range(4):
        t = TAU * i / 4
        k.pole((0, 0, 1.85), (math.cos(t) * 0.26, math.sin(t) * 0.26, 1.85), 0.008, IRON, 5)
        k.lump((math.cos(t) * 0.27, math.sin(t) * 0.27, 1.85), (0.025, 0.025, 0.025), IRON, 0.02, 1, 1)
    z = 2.12
    k.plate([(-0.3, 0, z), (-0.2, 0, z + 0.05), (0.12, 0, z + 0.06), (0.2, 0, z + 0.2), (0.34, 0, z + 0.2), (0.37, 0, z + 0.14), (0.26, 0, z + 0.1), (0.2, 0, z - 0.04), (0.33, 0, z - 0.16), (0.3, 0, z - 0.18), (0.12, 0, z - 0.06), (-0.12, 0, z - 0.06), (-0.3, 0, z - 0.17), (-0.33, 0, z - 0.14), (-0.21, 0, z - 0.02)], 0.012, RUST)
    k.pole((-0.45, 0, z - 0.2), (0.45, 0, z - 0.2), 0.009, IRON, 5)
    k.plate([(0.45, 0, z - 0.26), (0.6, 0, z - 0.2), (0.45, 0, z - 0.14)], 0.01, RUST)
    k.done()


@kit
def TP_Crown_Mast():
    """An aerial: a lattice mast with stays, a dipole and an insulated lead."""
    k = K("TP_Crown_Mast")
    h = 6.5
    leg = lambda i, z: Vector((math.cos(TAU * i / 3) * (0.2 - 0.013 * z), math.sin(TAU * i / 3) * (0.2 - 0.013 * z), z))
    for i in range(3):
        k.pole(leg(i, -0.9), leg(i, h), 0.016, RUST, 6)
        for j in range(17):
            a, b = -0.4 + j * 0.4, j * 0.4
            k.pole(leg(i, a), leg((i + 1) % 3, b), 0.007, RUST, 4)
            k.pole(leg(i, b), leg((i + 1) % 3, b), 0.007, RUST, 4)
        t = TAU * i / 3 + 0.5
        k.pole((math.cos(t) * 0.12, math.sin(t) * 0.12, 5.0), (math.cos(t) * 1.9, math.sin(t) * 1.6, -0.6), 0.005, IRON, 4)
    k.pole((0, 0, h - 0.1), (0, 0, h + 1.5), 0.014, GREY, 6)
    for z, w in ((h + 0.1, 0.95), (h + 0.5, 0.75), (h + 0.9, 0.55)):
        k.pole((-w, 0, z), (w, 0, z), 0.009, GREY, 5)
        for s in (-1, 1):
            k.turned((s * w * 0.35, 0, z - 0.04), [(0.02, 0), (0.035, 0.02), (0.02, 0.04), (0.035, 0.06), (0.02, 0.08)], LINEN, 10)
    D.cable(k, [(0.0, 0.0, h), (0.1, 0.05, 4.0), (0.09, 0.02, 2.0), (0.14, 0.05, 0.2), (0.2, 0.2, -0.6)], 0.012)
    k.lump((0, 0, h + 1.52), (0.03, 0.03, 0.05), RED, 0.02, 1, 2)
    k.done()


@kit
def TP_Crown_Sails():
    """A mill's four sails of lattice and canvas before its cap, the shaft through the roof. They look to -Y."""
    k = K("TP_Crown_Sails")
    c = Vector((0, -3.75, -0.9))
    k.tube([c, (0, -1.5, -0.62), (0, 0.5, -0.4)], 0.15, BEAM, 12, True)
    k.disc(c + Vector((0, 0.02, 0)), (0, -1, 0.1), 0.3, 0.34, IRON, 16)
    k.lump(c + Vector((0, -0.2, 0)), (0.16, 0.12, 0.16), IRON, 0.05, 1, 2)
    for a in range(4):
        t = TAU * a / 4 + 0.42
        o, w = Vector((math.cos(t), 0, math.sin(t))), Vector((-math.sin(t), 0, math.cos(t)))
        y = Vector((0, -0.12, 0))
        k.pole(c + y, c + y + o * 4.3, 0.075, BEAM, 8, 0, 0.55)
        p = lambda u, v: c + y + o * u + w * v + Vector((0, 0.16 * v, 0))
        for v in (0.32, 0.64, 0.96):
            k.pole(p(0.95, v), p(4.2, v), 0.017, WOOD, 5)
        for i in range(12):
            k.pole(p(0.95 + i * 0.295, -0.16), p(0.95 + i * 0.295, 0.98), 0.018, WOOD, 5)
        for back in (0, 1):  # canvas, furled a little further on each sail
            top = 4.15 - 0.5 * a
            k.grid(lambda i, j, back=back, top=top: p(1.0 + (top - 1.0) * (i if not back else 8 - i) / 8, 0.1 + 0.84 * j / 4) + Vector((0, -0.045 - 0.05 * math.sin(math.pi * j / 4) - 0.012 * math.sin(i * 1.7) + 0.005 * back, 0)), 8, 4, LINEN if a % 2 else CLOTH)
        for i in range(4):
            k.tie(p(1.3 + i * 0.75, 0.0), o, 0.075, 3)
    k.done()


# ---- on the ground ----
def scatter(name, draw):
    k = K(name)
    draw(k)
    k.done()


@kit
def TP_G_Straw():
    scatter("TP_G_Straw", lambda k: straws(k, (-0.42, 0.42, -0.42, 0.42), 0.0, 46, (0.1, 0.28), seed=1))


@kit
def TP_G_Shavings():
    def draw(k):
        r = random.Random(3)
        for i in range(34):
            x, y, t, s = r.uniform(-0.42, 0.42), r.uniform(-0.42, 0.42), r.uniform(0, TAU), r.uniform(0.02, 0.04)
            n = 7
            p = lambda j, e: Vector((x + math.cos(t) * (0.02 * j - 0.05) + 0, y + math.sin(t) * (0.02 * j - 0.05), 0.006 + s * (1 - math.cos(j * 1.05)) * 0.5)) + Vector((-math.sin(t), math.cos(t), 0)) * e
            for j in range(n):
                q = [p(j, -0.012), p(j + 1, -0.012), p(j + 1, 0.012), p(j, 0.012)]
                k.poly(q, LOG if i % 3 else WOOD, True)
                k.poly([v - Vector((0, 0, 0.001)) for v in q[::-1]], LOG if i % 3 else WOOD, True)
        for i in range(5):
            k.box((-0.3 + 0.13 * i, 0.2 * math.sin(i * 2.3), 0), (-0.24 + 0.13 * i, 0.2 * math.sin(i * 2.3) + 0.09, 0.025), WOOD, 0.003, rz(40 * i), (-0.27 + 0.13 * i, 0.2 * math.sin(i * 2.3), 0))
    scatter("TP_G_Shavings", draw)


@kit
def TP_G_Cinders():
    def draw(k):
        r = random.Random(5)
        for i in range(44):
            t, f = r.uniform(0, TAU), r.random() ** 0.6
            D.stone(k, (math.cos(t) * 0.43 * f, math.sin(t) * 0.43 * f, 0.004), r.uniform(0.012, 0.045), i, COAL if i % 3 else BURNT)
    scatter("TP_G_Cinders", draw)


@kit
def TP_G_Scrap():
    def draw(k):
        r = random.Random(6)
        for i in range(9):
            D.bent(k, (r.uniform(-0.38, 0.38), r.uniform(-0.38, 0.38), 0.014), r.uniform(0.05, 0.13), r.uniform(0.03, 0.08), (RUST, IRON, GREY)[i % 3], rx(90) , i, 0.3)
        for i in range(8):
            x, y, t = r.uniform(-0.4, 0.4), r.uniform(-0.4, 0.4), r.uniform(0, TAU)
            k.pole((x, y, 0.008), (x + 0.09 * math.cos(t), y + 0.09 * math.sin(t), 0.008), 0.006, RUST, 5)
        for i in range(3):
            c = (r.uniform(-0.3, 0.3), r.uniform(-0.3, 0.3))
            k.tube([(c[0] + math.cos(TAU * j / 12) * 0.05, c[1] + math.sin(TAU * j / 12) * 0.05, 0.012) for j in range(13)], 0.01, RUST, 5)
    scatter("TP_G_Scrap", draw)


# ---- a newer thatch ----
def reed_roofs():
    """The clans' roof pieces once more in this year's reed, still yellow: TP_Reed_* beside the grey TR_*."""
    import clan

    def again(made):
        def make():
            old = clan.K, clan.THATCH, clan.thatch.__defaults__
            clan.K = lambda name, *more: K(name.replace("TR_", "TP_Reed_", 1), *more)
            clan.THATCH = REED
            clan.thatch.__defaults__ = tuple(REED if v == THATCH else v for v in old[2])
            try:
                made()
            finally:
                clan.K, clan.THATCH, clan.thatch.__defaults__ = old
        return make
    for part in ("Slope", "Slope_B", "Eave", "Hip", "EaveHip", "Verge", "EaveVerge", "Tri", "Fill", "Ridge", "Finial"):
        make = again(getattr(clan, "TR_" + part))
        make.__name__ = "TP_Reed_" + part
        kit(make)


reed_roofs()


def lime_walls():
    """The clans' daubed walls once more under a coat of lime: TP_Lime_* beside the bare TR_WallMud_*."""
    import clan

    def again(made):
        def make():
            old = clan.K, clan.MUD
            clan.K = lambda name, *more: K(name.replace("TR_", "TP_Lime_", 1), *more)
            clan.MUD = LIME
            try:
                made()
            finally:
                clan.K, clan.MUD = old
        return make
    for name in ("TR_WallMud_A", "TR_WallMud_B", "TR_WallMud_C", "TR_WallMud_W"):
        make = again(getattr(clan, name))
        make.__name__ = name.replace("TR_", "TP_Lime_", 1)
        kit(make)


lime_walls()
