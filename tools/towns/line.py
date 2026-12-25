"""The Party Line's towns, LR_* and TW_*: tarred boards and old exchange tile, lead roofs, brass horns, and cable on everything, all of
it running to the door in the middle (docs/design/party-line.md)."""
import math
import random

from mathutils import Matrix, Vector, noise

import detail as D
from kit import (BRASS, CLOTH, CONCRETE, DARK, FADED, GLOWS, GREEN, GREY, IRON, LEAD, LINEN, PEEL, ROPE, RUBBER, RUST, TAR, TILE, WARM, WAX, WHITE, WOOD, ZINC, K, door, kit, rx, ry, rz)
from more import DEEP, HALF, HIGH, both, jambs

TAU = 2 * math.pi
TOP = 3.0
RISE = 0.5
SKIN = "TN_Found"     # the part of the door nobody made
SEAM = "TN_Door_Glow"
GLOWS[SEAM] = (0.42, 0.56, 0.26)


def to(way):
    """Turns the upright axis to `way`."""
    return Vector((0, 0, 1)).rotation_difference(Vector(way).normalized()).to_matrix()


def swept(a, b, c, n=8):
    """A bend from a to c that leaves towards b."""
    a, b, c = Vector(a), Vector(b), Vector(c)
    return [a * (1 - t) ** 2 + b * 2 * t * (1 - t) + c * t * t for t in [i / n for i in range(n + 1)]]


# ---- the small parts everything here is made of ----
def horn(k, at, way, long=0.5, mouth=0.2, neck=0.018, sheet=BRASS, seg=28):
    """A flared horn, rolled at the rim, open: one looks down its throat."""
    out = [(neck + (mouth - neck) * (0.12 * (i / 12) + 0.88 * (i / 12) ** 3.2), long * i / 12) for i in range(13)]
    rim = [(mouth + 0.006, long - 0.003), (mouth + 0.009, long + 0.006), (mouth + 0.002, long + 0.012)]
    back = [(max(0.006, r - 0.007), z + 0.004) for r, z in reversed(out[2:])]
    k.turned(at, out + rim + back, sheet, seg, to(way))
    w = Vector(way).normalized()
    for f in (0.0, 0.45):  # soldered rings
        r = neck + (mouth - neck) * (0.12 * f + 0.88 * f ** 3.2)
        k.disc(Vector(at) + w * long * (f + 0.02), w, r + 0.007, 0.016, sheet, 14)


def pot(k, at, way=(0, 0, 1), s=1.0, sheet=WHITE):
    """A porcelain insulator on its iron pin."""
    m = to(way)
    k.pole(Vector(at) - m @ Vector((0, 0, 0.06 * s)), Vector(at) + m @ Vector((0, 0, 0.02 * s)), 0.008 * s, RUST, 6)
    k.turned(at, [(0.026 * s, 0), (0.04 * s, 0.004 * s), (0.04 * s, 0.016 * s), (0.024 * s, 0.03 * s), (0.034 * s, 0.036 * s), (0.034 * s, 0.05 * s), (0.02 * s, 0.062 * s), (0.02 * s, 0.072 * s),
                  (0.028 * s, 0.08 * s), (0.026 * s, 0.096 * s), (0.012 * s, 0.104 * s)], sheet, 12, m)


def receiver(k, at, turn=None, cord=None, s=1.0):
    """A telephone's ear piece: black, a brass ring, the cup worn thin. `cord`: where its cord ends."""
    m = turn if turn is not None else Matrix.Identity(3)
    k.turned(at, [(0.012 * s, 0), (0.017 * s, 0.006 * s), (0.016 * s, 0.05 * s), (0.02 * s, 0.09 * s), (0.034 * s, 0.112 * s), (0.036 * s, 0.13 * s), (0.03 * s, 0.136 * s), (0.02 * s, 0.13 * s), (0.008 * s, 0.128 * s)], RUBBER, 14, m)
    k.disc(Vector(at) + m @ Vector((0, 0, 0.1 * s)), m @ Vector((0, 0, 1)), 0.029 * s, 0.008 * s, BRASS, 14)
    if cord is not None:
        a, b = Vector(at), Vector(cord)
        k.tube(swept(a, (a + b) / 2 - Vector((0, 0, 0.35 * (b - a).length + 0.02)), b), 0.0045 * s, CLOTH, 5)


def runs(k, zs, y=0.075, sheets=(LEAD, LEAD, RUBBER), x0=-0.5, x1=0.5, clamps=True):
    """Lead cable along a wall, each with its clips."""
    for i, z in enumerate(zs):
        r = 0.013 + 0.006 * ((i * 7) % 3)
        k.tube([(x0 + (x1 - x0) * j / 6, -y - r, z + (0.006 * math.sin(j * 2.1 + i * 1.7) if 0 < j < 6 else 0)) for j in range(7)], r, sheets[i % len(sheets)], 8)
        if clamps:
            for x in (-0.31, 0.22):
                k.box((x - 0.014, -y - 2 * r - 0.005, z - r - 0.016), (x + 0.014, -y + 0.004, z + r + 0.016), GREY, 0.003)


def wax(k, at, s=0.04, seed=0):
    """Sealing wax, poured by the ladle: a lump and what ran from it."""
    a = Vector(at)
    k.lump(a, (s, s * 0.6, s * 0.9), WAX, 0.35, seed, 2)
    r = random.Random(seed)
    for _ in range(2):
        x, d = r.uniform(-0.6, 0.6) * s, r.uniform(1.2, 2.6) * s
        k.tube([a + Vector((x, -s * 0.42, 0)), a + Vector((x * 1.1, -s * 0.44, -d * 0.7)), a + Vector((x, -s * 0.36, -d))], s * 0.17, WAX, 6, True)


# ---- walls of tarred boards ----
def foot(k):
    k.box((-0.5, -0.1, 0), (0.5, -0.03, 0.17), CONCRETE, 0.012, ry(k.r.uniform(-0.6, 0.6)))
    for i in range(3):
        D.stone(k, (k.r.uniform(-0.45, 0.45), -0.13, 0.01), k.r.uniform(0.03, 0.07), k.r.randrange(99), CONCRETE if i else "TN_Stone")


def lap(k, z0, z1, x0=-0.5, x1=0.5):
    """Boards lapped one over the next, tarred, nailed, a few of them put back wrong."""
    r = k.r
    n = max(1, round((z1 - z0) / 0.19))
    h = (z1 - z0) / n
    for i in range(n):
        z = z0 + i * h
        cut = r.uniform(x0 + 0.2, x1 - 0.2) if x1 - x0 > 0.7 and r.random() < 0.5 else None
        for a, b in ((x0, x1),) if cut is None else ((x0, cut - 0.003), (cut + 0.003, x1)):
            t = r.uniform(0, 0.006)
            k.plate([(a, -0.074 - t, z - 0.012), (b, -0.074 - t, z - 0.012), (b, -0.046 - t, z + h), (a, -0.046 - t, z + h)], 0.022, TAR if r.random() < 0.96 else WOOD)
            k.bolts([(q, -0.088 - t, z + 0.03) for q in (a + 0.05, b - 0.05)], rad=0.006, sheet=RUST)
    k.box((x0, -0.04, z0), (x1, 0, z1), TAR, 0)


def tar_wall(name, shift, extra):
    k = K(name, shift)
    lap(k, 0.17, TOP)
    foot(k)
    extra(k)
    k.done()


@kit
def LR_WallTar():
    def a(k):
        runs(k, (2.72, 2.66, 2.61))

    def b(k):  # a board gone, felt and laths behind; a repair in lead
        runs(k, (2.72, 2.67))
        k.box((-0.28, -0.1, 1.12), (0.3, -0.07, 1.62), LEAD, 0.006, ry(-2))
        k.bolts([(-0.25 + 0.1 * i, -0.1, z) for i in range(6) for z in (1.16, 1.58)], rad=0.008, sheet=GREY)
        k.tube(swept((0.36, -0.1, 2.67), (0.38, -0.1, 1.9), (0.3, -0.09, 1.5)), 0.013, LEAD, 8)
        wax(k, (0.3, -0.1, 1.48), 0.03, 3)

    def c(k):  # a rising main: seven cables, tied like asparagus
        runs(k, (2.72,))
        for i in range(7):
            x = -0.16 + i * 0.05
            k.tube([(x, -0.105 - 0.016 * (i % 2), 0.02), (x + 0.004, -0.105 - 0.016 * (i % 2), 1.4), (x, -0.105 - 0.016 * (i % 2), 2.6), (x * 1.6, -0.1, TOP)], 0.02 + 0.004 * (i % 3 == 0), (LEAD, LEAD, RUBBER, LEAD)[i % 4], 9)
        for z in (0.45, 1.15, 1.85, 2.5):
            k.box((-0.21, -0.152, z), (0.19, -0.075, z + 0.035), GREY, 0.005)
            k.bolts([(x, -0.152, z + 0.017) for x in (-0.19, 0.17)], rad=0.01)

    def d(k):  # tar brushed out on the boards, a shelf of jars of clips, a tally cut into the wood
        runs(k, (2.72, 2.66))
        k.box((-0.36, -0.24, 1.32), (0.34, -0.07, 1.345), WOOD, 0.005)
        for i, x in enumerate((-0.26, -0.1, 0.05, 0.22)):
            k.turned((x, -0.155, 1.345), [(0.05, 0), (0.052, 0.01), (0.05, 0.11), (0.038, 0.13), (0.042, 0.15)], ("TN_Glass", WHITE, "TN_Glass", GREEN)[i], 14)
        for x in (-0.3, 0.28):
            k.box((x - 0.012, -0.22, 1.18), (x + 0.012, -0.075, 1.32), GREY, 0.003, rx(0))
        for i in range(17):
            x = -0.3 + 0.032 * i
            k.box((x, -0.094, 1.62), (x + 0.009, -0.082, 1.74), LINEN, 0, ry(28 if i % 5 == 4 else 0))
    for letter, shift, extra in (("A", 0, a), ("B", 1, b), ("C", 2, c), ("D", 3, d)):
        tar_wall(f"LR_WallTar_{letter}", shift, extra)


# ---- walls of tile ----
def tiles(k, x0, x1, z0, z1, missing=0.03, w=0.2, h=0.1):
    """Glazed tile in running bond, set by hand: each a hair out of true, some gone."""
    r = k.r
    k.box((x0, -0.05, z0), (x1, 0, z1), CONCRETE, 0)
    row, z = 0, z0
    while z < z1 - 0.01:
        top = min(z + h, z1)
        x = x0 - (w / 2 if row % 2 else 0)
        while x < x1 - 0.005:
            a, b = max(x, x0), min(x + w, x1)
            if b - a > 0.02 and r.random() > missing:
                t = r.uniform(0, 0.005)
                k.box((a + 0.0025, -0.066 - t, z + 0.0025), (b - 0.0025, -0.045, top - 0.0025), TILE if r.random() < 0.985 else GREEN, 0.004)
            x += w
        z, row = top, row + 1


def tile_wall(name, shift, extra):
    k = K(name, shift)
    tiles(k, -0.5, 0.5, 0.17, 1.6)
    k.box((-0.5, -0.095, 1.6), (0.5, -0.02, 1.66), LEAD, 0.008)
    lap(k, 1.67, TOP)
    foot(k)
    extra(k)
    k.done()


@kit
def LR_WallTile():
    def a(k):
        runs(k, (2.72, 2.66, 2.61), 0.08)

    def b(k):  # a cable head: one lead pipe comes up, twenty wires go out
        runs(k, (2.72,), 0.08)
        k.tube([(0.02, -0.12, 0), (0.02, -0.12, 0.7), (0.02, -0.12, 1.02)], 0.032, LEAD, 12)
        k.turned((0.02, -0.12, 1.0), [(0.034, 0), (0.075, 0.09), (0.08, 0.36), (0.07, 0.4), (0.03, 0.44)], LEAD, 18)
        wax(k, (0.02, -0.2, 1.08), 0.035, 5)
        for i in range(10):
            x = -0.32 + i * 0.068
            k.tube(swept((0.02 + (i - 4.5) * 0.008, -0.12, 1.42), (x * 0.4, -0.13, 1.72), (x, -0.105, 2.05)), 0.0065, (CLOTH, RUBBER, FADED)[i % 3], 5)
            pot(k, (x, -0.11, 2.05), (0, 0, 1), 0.8)
        k.box((-0.38, -0.11, 1.98), (0.36, -0.07, 2.04), WOOD, 0.005)

    def c(k):
        runs(k, (2.72, 2.67), 0.08)
        k.box((-0.2, -0.1, 0.5), (0.24, -0.066, 0.84), LEAD, 0.006, ry(1.5))
        k.bolts([(-0.17 + 0.095 * i, -0.1, z) for i in range(5) for z in (0.53, 0.81)], rad=0.008, sheet=GREY)
        k.box((-0.3, -0.085, 1.95), (0.3, -0.07, 2.25), WHITE, 0.004)
        D.surround(k, -0.3, 0.3, 1.95, 2.25, 0.03, 0.07, 0.1, BRASS, 0.004)
        for i in range(3):  # an enamel plate; its number has been scraped off and painted again
            k.box((-0.22, -0.089, 2.0 + 0.075 * i), (0.22 - 0.13 * (i % 2), -0.084, 2.03 + 0.075 * i), RUBBER, 0.001)
    for letter, shift, extra in (("A", 0, a), ("B", 1, b), ("C", 2, c)):
        tile_wall(f"LR_WallTile_{letter}", shift, extra)


def window(k, sheet):
    """Small panes, half of them papered over; a listening tube through one."""
    x0, x1, z0, z1 = -0.32, 0.32, 1.2, 2.0
    k.box((x0, -0.052, z0), (x1, -0.05, z1), RUBBER, 0)
    D.pane(k, x0, x1, z0, z1, -0.06, 3, 3, PEEL, 0.024, 1)
    for i, j in ((0, 0), (2, 1), (1, 0)):
        a, c = x0 + 0.213 * i, z0 + 0.267 * j
        k.box((a + 0.013, -0.066, c + 0.013), (a + 0.2, -0.0625, c + 0.25 - 0.04 * (i == 2)), LINEN, 0, ry(k.r.uniform(-1, 1)))
    D.surround(k, x0, x1, z0, z1, 0.07, 0.05, 0.12, sheet, 0.008)
    k.box((x0 - 0.1, -0.19, z0 - 0.1), (x1 + 0.1, -0.05, z0 - 0.065), LEAD, 0.008)
    k.plate([(x0 - 0.11, -0.21, z1 + 0.08), (x1 + 0.11, -0.21, z1 + 0.08), (x1 + 0.11, -0.05, z1 + 0.16), (x0 - 0.11, -0.05, z1 + 0.16)], 0.012, LEAD)
    k.tube(swept((0.1, -0.05, 1.86), (0.1, -0.2, 1.87), (0.16, -0.2, 2.02)), 0.014, BRASS, 9)
    horn(k, (0.16, -0.2, 2.0), (0.25, -0.75, 0.6), 0.17, 0.075, 0.014)


@kit
def LR_WallTar_W():
    k = K("LR_WallTar_W", 4)
    lap(k, 0.17, 1.12)
    lap(k, 2.08, TOP)
    lap(k, 1.12, 2.08, -0.5, -0.36)
    lap(k, 1.12, 2.08, 0.36, 0.5)
    window(k, TAR)
    runs(k, (2.72, 2.66))
    foot(k)
    k.done()


@kit
def LR_WallTile_W():
    k = K("LR_WallTile_W", 4)
    tiles(k, -0.5, 0.5, 0.17, 1.12)
    tiles(k, -0.5, -0.36, 1.12, 1.6)
    tiles(k, 0.36, 0.5, 1.12, 1.6)
    lap(k, 1.6, 2.08, -0.5, -0.36)
    lap(k, 1.6, 2.08, 0.36, 0.5)
    lap(k, 2.08, TOP)
    window(k, PEEL)
    runs(k, (2.72, 2.66), 0.08)
    foot(k)
    k.done()


def corner(name, low, high):
    k = K(name)
    for way in (0, 1):
        def p(a, d, z):
            return Vector((a, -0.125 - d, z)) if way == 0 else Vector((-0.125 - d, a, z))
        for z0, z1, what, d in ((0.17, 1.62, low, 0.066), (1.6, TOP, high, 0.07)):
            a, b = p(-0.12, d, z0), p(0.5, 0, z1)
            k.box([min(u, v) for u, v in zip(a, b)], [max(u, v) for u, v in zip(a, b)], what, 0.006)
            for i in range(1, round((z1 - z0) / 0.19)):  # its courses go on round the corner
                a, b = p(-0.12, d + 0.012, z0 + i * 0.19 - 0.012), p(0.5, d - 0.002, z0 + i * 0.19)
                k.box([min(u, v) for u, v in zip(a, b)], [max(u, v) for u, v in zip(a, b)], what if what == TAR else LEAD, 0.002)
        for z in (2.72, 2.66):
            k.tube([p(-0.12, 0.09, z), p(0.2, 0.092, z - 0.004), p(0.5, 0.09, z)], 0.013, LEAD, 8, True)
    k.box((-0.235, -0.235, 0), (-0.12, -0.12, TOP), WOOD if low == TAR else CONCRETE, 0.015)
    for z in (0.5, 1.4, 2.3):
        k.box((-0.245, -0.245, z), (-0.11, -0.11, z + 0.05), GREY, 0.006)
        k.bolts([(-0.18, -0.245, z + 0.025)], rad=0.012)
        k.bolts([(-0.245, -0.18, z + 0.025)], (-1, 0, 0), 0.012)
    pot(k, (-0.2, -0.29, 2.72), (0, -1, 0.4), 1.2)
    k.done()


@kit
def LR_Corner():
    corner("LR_Corner_Tar", TAR, TAR)
    corner("LR_Corner_Tile", TILE, TAR)


# ---- doors ----
def number(k, at, n, h=0.16):
    """An enamel house number."""
    x, y, z = at
    strokes = {0: "abcdef", 1: "bc", 2: "abged", 3: "abgcd", 4: "fgbc", 5: "afgcd", 6: "afgedc", 7: "abc", 8: "abcdefg", 9: "abcdfg"}
    text = str(n)
    w = h * 0.5
    k.box((x - w * len(text) * 0.72 - 0.03, y - 0.008, z - h / 2 - 0.035), (x + w * len(text) * 0.72 + 0.03, y, z + h / 2 + 0.035), WHITE, 0.004)
    for i, c in enumerate(text):
        cx, t, a = x + (i - (len(text) - 1) / 2) * w * 1.4, h * 0.085, w / 2 - h * 0.03
        parts = {"a": (0, h / 2, 1), "g": (0, 0, 1), "d": (0, -h / 2, 1), "f": (-a, h / 4, 0), "b": (a, h / 4, 0), "e": (-a, -h / 4, 0), "c": (a, -h / 4, 0)}
        for s in strokes[int(c)]:
            dx, dz, flat = parts[s]
            sx, sz = (a + t / 2, t / 2) if flat else (t / 2, h / 4 + t / 2)
            k.box((cx + dx - sx, y - 0.0115, z + dz - sz), (cx + dx + sx, y - 0.008, z + dz + sz), DARK, 0.0012)


@kit
def LR_Door():
    for name, big in (("LR_Door_A", False), ("LR_Door_B", True)):
        k = K(name)
        for s in (-1, 1):
            k.box((s * 0.48 - 0.055, -0.13, 0), (s * 0.48 + 0.055, 0, TOP), WOOD if not big else LEAD, 0.01)
            k.tube([(s * 0.555, -0.1, 0), (s * 0.555, -0.105, 1.6), (s * 0.55, -0.1, 2.72)], 0.018, LEAD, 9)
        lap(k, 2.42, TOP, -0.42, 0.42)
        k.box((-0.54, -0.15, 2.28), (0.54, 0, 2.4), TAR, 0.01)
        k.plate([(-0.62, -0.5, 2.42), (0.62, -0.5, 2.42), (0.62, -0.05, 2.62), (-0.62, -0.05, 2.62)], 0.016, LEAD)
        for s in (-1, 1):
            k.pole((s * 0.5, -0.08, 2.14), (s * 0.5, -0.44, 2.42), 0.018, RUST, 7)
        # The house's own horn: whoever stands in front of the door is heard inside.
        size = 0.27 if big else 0.17
        k.tube(swept((0.0, -0.06, 2.74), (0, -0.2, 2.74), (0, -0.26, 2.78)), 0.02, BRASS, 9)
        horn(k, (0, -0.24, 2.775), (0.12, -1, 0.05), 0.32 if big else 0.24, size, 0.02)
        k.turned((0.3, -0.16, 2.5), [(0.055, 0), (0.05, 0.02), (0.03, 0.045), (0.008, 0.055)], BRASS, 16)
        runs(k, (2.93,), 0.1)
        k.box((-0.42, -0.34, 0), (0.42, -0.02, 0.05), CONCRETE, 0.012)
        k.box((-0.3, -0.33, 0.05), (0.3, -0.06, 0.062), CLOTH, 0.004, rz(2))
        number(k, (-0.24, -0.15, 2.34), 604 if big else 31, 0.075)
        if big:
            for s in (-1, 1):
                for i in range(4):
                    receiver(k, (s * 0.63, -0.14, 1.5 - i * 0.24), rx(75), (s * 0.55, -0.12, 1.4 - i * 0.24))
        k.done()


@kit
def TW_D_Line():
    def leaf(k):
        r = random.Random(4)
        x = -HALF
        while x < HALF - 0.02:
            w = min(r.uniform(0.12, 0.17), HALF - x)
            k.box((x + 0.002, -DEEP + r.uniform(-0.003, 0.003), 0.03), (x + w - 0.002, 0, HIGH - r.uniform(0, 0.015)), TAR, 0.006)
            x += w
        for z in (0.3, 1.02, 1.9):
            k.box((-HALF + 0.015, -DEEP - 0.022, z - 0.055), (HALF - 0.015, -DEEP, z + 0.055), WOOD, 0.007)
            k.bolts([(q, -DEEP - 0.022, z) for q in (-0.34, -0.12, 0.12, 0.34)], rad=0.01, sheet=RUST)
        k.box((-HALF + 0.01, -DEEP - 0.006, 0.03), (HALF - 0.01, -DEEP + 0.004, 0.2), LEAD, 0.003)
        number(k, (0, -DEEP - 0.004, 1.58), 118, 0.17)
        k.turned((0, -DEEP, 1.26), [(0.05, 0), (0.055, 0.012), (0.035, 0.03), (0.02, 0.028)], BRASS, 18, rx(90))  # an ear piece for a spyhole
        k.tube([(0.31, -DEEP, 1.02), (0.31, -DEEP - 0.055, 1.02), (0.31, -DEEP - 0.055, 0.86), (0.31, -DEEP, 0.86)], 0.011, BRASS, 8)
    door("TW_D_Line", jambs(TAR, TAR), both(leaf))


# ---- what hangs on walls and stands at their feet ----
@kit
def LR_Hang():
    k = K("LR_Hang_Horn")
    k.box((-0.09, -0.12, 1.9), (0.09, -0.08, 2.16), WOOD, 0.008)
    k.tube(swept((0, -0.1, 1.72), (0, -0.2, 1.9), (0.02, -0.18, 2.1)), 0.017, BRASS, 9)
    horn(k, (0.02, -0.18, 2.08), (0.3, -0.8, 0.45), 0.3, 0.19)
    k.tube([(0, -0.1, 1.74), (0.01, -0.095, 1.2), (0.0, -0.09, 0.9)], 0.012, LEAD, 7)
    wax(k, (0, -0.1, 0.9), 0.035, 1)
    k.done()
    k = K("LR_Hang_Pothead")
    k.box((-0.36, -0.12, 2.08), (0.36, -0.07, 2.16), WOOD, 0.007)
    for i in range(6):
        x = -0.3 + 0.12 * i
        pot(k, (x, -0.1, 2.17), (0, 0, 1), 1.1)
        k.tube(swept((x, -0.1, 2.27), (x + 0.02, -0.12, 2.5), (x * 0.6, -0.1, 2.66)), 0.005, RUBBER, 5)
        k.tube(swept((x, -0.13, 2.18), (x, -0.15, 1.95), (x * 0.25, -0.12, 1.72)), 0.006, CLOTH, 5)
    k.turned((0, -0.12, 1.36), [(0.03, 0), (0.06, 0.07), (0.06, 0.3), (0.045, 0.36), (0.02, 0.38)], LEAD, 16)
    k.tube([(0, -0.12, 1.38), (0.0, -0.115, 0.8), (0.03, -0.11, 0.02)], 0.024, LEAD, 10)
    k.done()
    k = K("LR_Hang_Phones")  # ear pieces off their hooks, tied so that they stay off
    k.box((-0.42, -0.105, 1.72), (0.42, -0.075, 1.82), WOOD, 0.006, ry(1))
    for i in range(6):
        x = -0.35 + 0.14 * i
        k.tube([(x, -0.1, 1.76), (x, -0.15, 1.755), (x, -0.155, 1.78)], 0.007, BRASS, 6)
        z = 1.35 - 0.13 * ((i * 5) % 3)
        k.tube([(x, -0.15, 1.765), (x + 0.008, -0.13, (z + 1.7) / 2), (x, -0.13, z + 0.1)], 0.0045, CLOTH, 5)
        receiver(k, (x, -0.13, z + 0.1), rx(180 + (i * 37) % 13 - 6))
        k.tie((x, -0.13, z + 0.07), (0, 0, 1), 0.018, 2)
    k.done()
    k = K("LR_Hang_Bell")
    k.box((-0.12, -0.13, 1.78), (0.12, -0.075, 2.12), TAR, 0.01)
    for s in (-1, 1):
        k.turned((s * 0.065, -0.13, 2.02), [(0.056, 0), (0.054, 0.012), (0.036, 0.036), (0.008, 0.045)], BRASS, 18, rx(90))
    k.pole((0, -0.15, 1.88), (0, -0.155, 2.0), 0.005, GREY, 5)
    k.lump((0, -0.155, 2.005), (0.013, 0.013, 0.016), BRASS, 0, 0, 1)
    k.box((-0.07, -0.142, 1.8), (0.07, -0.13, 1.87), WHITE, 0.002)
    wax(k, (0.03, -0.14, 1.99), 0.03, 7)  # the clapper is waxed to the bell
    k.tube(swept((0, -0.1, 2.12), (0.0, -0.1, 2.4), (0.14, -0.095, 2.62)), 0.009, LEAD, 7)
    k.done()
    k = K("LR_Hang_Cables")
    for i in range(6):
        z = 2.5 - i * 0.055
        k.tube([(-0.5 + 0.125 * j, -0.1 - 0.014 * (i % 3), z - (0.1 + 0.05 * i) * math.sin(math.pi * j / 8)) for j in range(9)], 0.012 + 0.005 * (i % 3), (LEAD, RUBBER, LEAD, CLOTH)[i % 4], 7)
    for x in (-0.46, 0.46):
        k.box((x - 0.02, -0.16, 2.16), (x + 0.02, -0.075, 2.56), GREY, 0.005)
    k.done()


@kit
def LR_Foot():
    k = K("LR_Foot_Coil")
    for i in range(5):
        rad = 0.21 - 0.01 * (i % 2)
        k.tube([(math.cos(t) * rad, -0.24 + math.sin(t) * rad * 0.52, 0.02 + 0.034 * i + 0.006 * math.sin(3 * t + i)) for t in [TAU * j / 18 for j in range(19)]], 0.018, (LEAD, LEAD, RUBBER)[i % 3], 8)
    k.tube(swept((0.2, -0.24, 0.17), (0.34, -0.2, 0.2), (0.4, -0.1, 0.02)), 0.018, LEAD, 8, True)
    k.box((-0.46, -0.16, 0), (-0.27, -0.03, 0.3), TAR, 0.012, rz(4))
    k.done()
    k = K("LR_Foot_Pots")
    D.crate(k, (-0.1, -0.2, 0), (0.46, 0.26, 0.2), 3, WOOD, 2)
    for i in range(9):
        pot(k, (-0.27 + 0.085 * (i % 5), -0.27 + 0.11 * (i // 5), 0.2), (0.3 * math.sin(i * 2), 0.3 * math.cos(i * 3), 1), 1.0, WHITE if i % 4 else GREEN)
    for i in range(3):
        pot(k, (0.22 + 0.07 * i, -0.2 + 0.05 * (i % 2), 0.04), (1, 0.4 * i, 0.05), 1.0)
    k.done()
    k = K("LR_Beside_Board")  # who is on, and until when
    k.box((-0.3, -0.115, 1.05), (0.3, -0.085, 1.85), DARK, 0.006)
    D.surround(k, -0.3, 0.3, 1.05, 1.85, 0.04, 0.075, 0.13, WOOD, 0.006)
    r = k.r
    for i in range(9):
        z = 1.78 - 0.08 * i
        x = -0.26
        while x < 0.2:
            w = r.uniform(0.03, 0.09)
            k.box((x, -0.117, z), (x + w, -0.114, z + 0.018), LINEN, 0, ry(r.uniform(-2, 2)))
            x += w + 0.02
        if i % 2:
            k.pole((0.24, -0.115, z + 0.01), (0.24, -0.15, z + 0.012), 0.006, BRASS, 6)
    k.box((-0.2, -0.16, 1.0), (0.2, -0.085, 1.015), WOOD, 0.003)
    k.done()


# ---- roofs: lead sheet over rolls, half a metre up for each across ----
def lead(k, x0, x1, y0, y1, lift=0.03, seams=(-0.5, 0.0, 0.5), sheet=LEAD, seed=0):
    """Lead creeps: it sags between its rolls and wrinkles towards the eave."""
    nx, ny = max(2, round((x1 - x0) * 12)), max(2, round((y1 - y0) * 8))

    def at(i, j):
        x, y = x0 + (x1 - x0) * i / nx, y0 + (y1 - y0) * j / ny
        edge = 0 if i in (0, nx) else 1
        w = 0.012 * edge * noise.noise(Vector((x * 5 + seed, y * 2.4, 3))) + 0.006 * edge * math.sin(y * 21 + 3 * math.sin(x * 7 + seed))
        return Vector((x, y, y * RISE + lift + w))
    k.grid(at, nx, ny, sheet)
    k.poly([(x1, y0, y0 * RISE + lift - 0.016), (x0, y0, y0 * RISE + lift - 0.016), (x0, y1, y1 * RISE + lift - 0.016), (x1, y1, y1 * RISE + lift - 0.016)], TAR)
    k.box((x0, y0 - 0.004, y0 * RISE + lift - 0.022), (x1, y0 + 0.01, y0 * RISE + lift + 0.008), sheet, 0.004)
    for x in seams:
        if x0 - 0.01 <= x <= x1 + 0.01:
            k.tube([(x, y0 - 0.01, y0 * RISE + lift + 0.012), (x + 0.004, (y0 + y1) / 2, (y0 + y1) / 2 * RISE + lift + 0.014), (x, y1, y1 * RISE + lift + 0.012)], 0.026, sheet, 9, True)


@kit
def LR_Slope():
    k = K("LR_Slope")
    lead(k, -0.5, 0.5, -0.02, 1.03)
    k.done()
    k = K("LR_Slope_B", 1)
    lead(k, -0.5, 0.5, -0.02, 1.03, seed=5)
    k.box((-0.4, 0.3, 0.3 * RISE + 0.055), (-0.06, 0.72, 0.3 * RISE + 0.063), GREY, 0.002, rx(math.degrees(math.atan(RISE))), (0, 0.3, 0.3 * RISE + 0.055))
    k.box((-0.5, 0.52, 0.52 * RISE + 0.03), (0.5, 0.56, 0.52 * RISE + 0.066), LEAD, 0.008)  # a lap across
    k.done()


@kit
def LR_Eave():
    k = K("LR_Eave")
    lead(k, -0.5, 0.5, -0.46, 0.06, seed=2)
    for x in (-0.25, 0.25):
        k.box((x - 0.035, -0.4, -0.15), (x + 0.035, 0.2, -0.02), TAR, 0.006, rx(math.degrees(math.atan(RISE))), (x, 0, -0.05))
    k.tube([(-0.5, -0.5, -0.235), (0.5, -0.5, -0.24)], 0.045, LEAD, 12)  # the gutter doubles as a duct
    k.tube([(-0.5, -0.5, -0.195), (0.0, -0.49, -0.19), (0.5, -0.5, -0.195)], 0.016, RUBBER, 7)
    k.done()


@kit
def LR_Top():
    k = K("LR_Top")
    lead(k, -0.5, 0.5, -0.05, 0.42, seed=3)
    k.box((-0.5, 0.36, 0.36 * RISE - 0.12), (0.5, 0.41, 0.36 * RISE + 0.03), TAR, 0.006)
    k.done()


def lr_verge(name, y0, y1):
    k = K(name + "_L")
    lead(k, -0.3, 0.0, y0, y1, 0.034, (-0.28,))
    k.plate([(-0.3, y0, y0 * RISE - 0.15), (-0.3, y1, y1 * RISE - 0.15), (-0.3, y1, y1 * RISE + 0.05), (-0.3, y0, y0 * RISE + 0.05)], 0.034, TAR)
    k.done(name + "_R")


@kit
def LR_Verge():
    lr_verge("LR_Verge", 0.0, 1.0)


@kit
def LR_EaveVerge():
    lr_verge("LR_EaveVerge", -0.46, 0.0)


@kit
def LR_Tri():
    k = K("LR_Tri_L")
    k.plate([(-0.5, -0.03, 0), (0.5, -0.03, 0), (0.5, -0.03, RISE)], 0.05, TAR)
    for i in range(1, 3):
        z = i * 0.17
        k.box((-0.5 + z / RISE + 0.03, -0.068, z), (0.5, -0.05, z + 0.018), TAR, 0.003)
    k.done("LR_Tri_R")


@kit
def LR_Fill():
    k = K("LR_Fill")
    k.box((-0.5, -0.05, 0), (0.5, 0, 1), TAR, 0)
    for i in range(5):
        z = i * 0.2
        k.plate([(-0.5, -0.072, z), (0.5, -0.072, z), (0.5, -0.052, z + 0.2), (-0.5, -0.052, z + 0.2)], 0.016, TAR)
        k.bolts([(x, -0.082, z + 0.03) for x in (-0.4, 0.1, 0.4)], rad=0.006, sheet=RUST)
    k.done()


@kit
def LR_Ridge():
    k = K("LR_Ridge")
    for s in (-1, 1):
        q = [(-0.52, 0, 0.1), (0.52, 0, 0.1), (0.52, s * 0.2, 0.1 - 0.2 * RISE), (-0.52, s * 0.2, 0.1 - 0.2 * RISE)]
        k.plate(q if s > 0 else q[::-1], 0.014, LEAD)
    k.tube([(-0.5, 0, 0.115), (0.0, 0.004, 0.12), (0.5, 0, 0.115)], 0.036, LEAD, 10)
    k.box((-0.04, -0.03, 0.12), (0.04, 0.03, 0.2), TAR, 0.006)
    pot(k, (0, 0, 0.2), (0, 0, 1), 1.0)
    k.tube([(-0.5, 0.02, 0.28), (0, 0.02, 0.275), (0.5, 0.02, 0.28)], 0.008, RUBBER, 6)
    k.done()


@kit
def LR_Finial():
    k = K("LR_Finial")
    k.pole((0, 0.1, -0.1), (0, 0.1, 0.42), 0.02, RUST, 8)
    k.tube(swept((0, 0.1, 0.4), (0, 0.1, 0.55), (0, 0.0, 0.58)), 0.018, BRASS, 9)
    horn(k, (0, 0.02, 0.58), (0, -1, 0.06), 0.34, 0.17)
    k.done()


@kit
def LR_Top_Things():
    k = K("LR_Top_Bracket")
    y, z = 0.5, 0.5 * RISE
    k.pole((0, y, z - 0.05), (0, y, z + 0.8), 0.028, WOOD, 8)
    for i, h in enumerate((0.5, 0.72)):
        k.box((-0.34, y - 0.03, z + h), (0.34, y + 0.03, z + h + 0.05), WOOD, 0.006)
        for x in (-0.28, -0.13, 0.13, 0.28):
            pot(k, (x, y, z + h + 0.07), (0, 0, 1), 1.0)
    k.turned((0, y, z - 0.01), [(0.12, 0), (0.1, 0.05), (0.035, 0.12)], LEAD, 14)
    k.done()
    k = K("LR_Top_Patch")
    m = rx(math.degrees(math.atan(RISE)))
    for i, (x, w, what) in enumerate(((-0.1, 0.52, ZINC), (0.14, 0.4, LEAD))):
        k.box((x - w / 2, 0.24 + 0.1 * i, 0.05 + 0.008 * i), (x + w / 2, 0.7 + 0.07 * i, 0.06 + 0.008 * i), what, 0.003, m @ rz(7 - 15 * i), (0, 0, 0.03))
    k.done()


@kit
def LR_Awn_Lead():
    k = K("LR_Awn_Lead")
    k.plate([(-0.5, -0.95, 2.36), (0.5, -0.95, 2.36), (0.5, -0.02, 2.62), (-0.5, -0.02, 2.62)], 0.022, LEAD)
    k.tube([(-0.5, -0.96, 2.355), (0.5, -0.96, 2.355)], 0.022, LEAD, 9)
    for x in (-0.44, 0.44):
        k.pole((x, -0.05, 2.0), (x, -0.86, 2.36), 0.02, RUST, 7)
        k.tube([(x, -0.93, 2.63 - 0.25), (x, -0.02, 2.64)], 0.024, LEAD, 8, True)
    k.done()


# ---- what stands on the roofs ----
def arms(k, z, wide, n, y=0.0, turn=0.0, glass=False):
    def draw():
        k.box((-wide / 2, -0.05, z), (wide / 2, 0.05, z + 0.09), WOOD, 0.01)
        for i in range(n):
            x = -wide / 2 + 0.08 + (wide - 0.16) * i / (n - 1)
            if abs(x) > 0.09:
                pot(k, (x, 0, z + 0.12), (0, 0, 1), 1.35, GREEN if glass and i % 3 == 0 else WHITE)
        for s in (-1, 1):
            k.pole((s * wide * 0.3, -0.06, z + 0.02), (0, -0.08, z - 0.34), 0.011, RUST, 6)
    k.place(draw, turn, (0, y, 0))


@kit
def LR_Crown():
    k = K("LR_Crown_Mast")  # stands over the ridge, its foot 1.6 m down through the slope
    k.pole((0, 0, -1.6), (0.03, 0, 3.0), 0.085, TAR, 12, 0.02, 0.8)
    for i, (z, w, n) in enumerate(((1.5, 1.9, 8), (1.95, 1.9, 8), (2.4, 1.5, 6))):
        arms(k, z, w, n, -0.06, 0, True)
    k.turned((0, 0, -0.05), [(0.36, 0), (0.28, 0.1), (0.12, 0.2), (0.1, 0.3)], LEAD, 18)
    for i in range(7):
        t = 0.5 + i * 0.12
        k.tube(swept((-0.8 + 0.27 * i, -0.06, 1.75), (0.0, -0.12, 1.1), (0.04 * math.cos(i), -0.1 - 0.02 * (i % 2), 0.1)), 0.009, (RUBBER, CLOTH, LEAD)[i % 3], 5)
    for i in range(6):
        k.box((-0.16 if i % 2 else 0.0, -0.02, 0.4 + 0.25 * i), (0.0 if i % 2 else 0.16, 0.02, 0.43 + 0.25 * i), GREY, 0.004)
    for t in (0.6, 2.6, 4.6):
        D.rope(k, (0, 0, 2.2), (math.cos(t) * 1.7, math.sin(t) * 1.3, -abs(math.sin(t)) * 0.65), 0.02, 0.006, GREY)
    k.done()

    k = K("LR_Crown_Horn")  # one ear over the whole house
    for x, y in ((-0.6, -0.45), (0.6, -0.45), (-0.6, 0.45), (0.6, 0.45)):
        k.pole((x, y, -1.2), (x * 0.45, y * 0.45, 1.05), 0.045, WOOD, 9)
    for z in (0.25, 0.75):
        f = 1 - 0.55 * (z + 1.2) / 2.25
        for a, b in (((-1, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))):
            k.pole((a[0] * 0.6 * f, a[1] * 0.45 * f, z), (b[0] * 0.6 * f, b[1] * 0.45 * f, z), 0.028, WOOD, 7)
    k.box((-0.36, -0.28, 1.02), (0.36, 0.28, 1.1), WOOD, 0.01)
    k.tube(swept((0, 0.1, 0.1), (0, 0.5, 1.1), (0, 0.12, 1.5), 12), 0.06, BRASS, 14)
    horn(k, (0, 0.16, 1.46), (0.1, -1, 0.22), 1.5, 0.78, 0.06, BRASS, 44)
    for s in (-1, 1):
        k.pole((s * 0.3, -0.2, 1.08), (s * 0.34, -0.85, 1.42), 0.022, RUST, 7)
    for i in range(12):  # a rag tied across its mouth, so that nothing nests in it
        t = TAU * i / 12
        k.tie((0.1 * 1.25 + math.cos(t) * 0.02, -1.1, 1.72), (0, 1, 0), 0.02, 1)
        break
    k.done()

    k = K("LR_Crown_Exchange")  # the exchange's own rack: four posts, a cage of arms, every line of the town ends here
    for x in (-1.5, 1.5):
        for y in (-0.7, 0.7):
            k.pole((x, y, -1.9), (x * 0.97, y * 0.97, 3.3), 0.09, TAR, 12)
    for j in range(5):
        z = 0.7 + j * 0.55
        for y in (-0.7, 0.7):
            k.box((-1.95, y - 0.05, z), (1.95, y + 0.05, z + 0.1), WOOD, 0.01)
            for i in range(15):
                x = -1.86 + i * 0.266
                if abs(abs(x) - 1.47) > 0.1:
                    pot(k, (x, y, z + 0.13), (0, 0, 1), 1.3, GREEN if (i + j) % 6 == 0 else WHITE)
        for x in (-1.47, 1.47):
            k.pole((x, -0.9, z + 0.05), (x, 0.9, z + 0.05), 0.03, RUST, 7)
    r = k.r
    for i in range(46):  # and goes down through the roof in one bundle
        j = i % 5
        x, y = -1.86 + (i * 0.37) % 3.72, -0.7 if i % 2 else 0.7
        t = i * 2.4
        k.tube(swept((x, y, 0.8 + j * 0.55), (x * 0.3, y * 0.2, 1.0 + 0.2 * j), (math.cos(t) * 0.16 * math.sqrt(i / 46), math.sin(t) * 0.16 * math.sqrt(i / 46), -0.6), 9), 0.012 + 0.004 * (i % 3), (LEAD, RUBBER, LEAD, CLOTH)[i % 4], 6)
    for z in (-0.1, 0.25):
        k.tie((0, 0, z), (0, 0, 1), 0.2, 4)
    for s in (-1, 1):
        k.tube(swept((s * 1.0, 0, 2.4), (s * 1.0, 0, 3.4), (s * 1.1, -0.1, 3.5)), 0.03, BRASS, 10)
        horn(k, (s * 1.1, -0.1, 3.5), (s * 0.8, -0.6, 0.15), 0.8, 0.42, 0.03, BRASS, 36)
    k.done()


# ---- cables from house to house ----
@kit
def LR_Line():
    for n in range(2, 8):
        far = n + 0.75
        k = K(f"LR_Line_Trunk_{n}", n)  # one thick lead cable slung from a wire by rings
        a, b = Vector((0, 0, 2.95)), Vector((0, -far, 2.95))
        pts = D.rope(k, a, b, 0.05, 0.006, GREY, 14)
        low = [p - Vector((0, 0, 0.09 + 0.03 * math.sin(i * 1.9))) for i, p in enumerate(pts)]
        k.tube([Vector((0, 0, 2.72))] + low[1:-1] + [Vector((0, -far, 2.72))], 0.03, LEAD, 10)
        for i in range(1, len(pts) - 1):
            k.tube([pts[i] + Vector((0, 0, 0.01)), pts[i] + Vector((0.034, 0, -0.06)), low[i] - Vector((0, 0, 0.036)), pts[i] + Vector((-0.034, 0, -0.06)), pts[i] + Vector((0, 0, 0.01))], 0.004, ROPE if i % 4 == 0 else GREY, 4)
        if n > 3:
            c = low[7]
            k.turned(c - Vector((0, 0.16, 0)), [(0.03, 0), (0.052, 0.05), (0.054, 0.27), (0.03, 0.32)], LEAD, 14, rx(-90))  # a wiped joint
            wax(k, c - Vector((0, 0, 0.05)), 0.03, n)
        k.done()
        k = K(f"LR_Line_Drops_{n}", n + 1)
        for i in range(7):
            x0, x1 = -0.21 + 0.07 * i, -0.24 + 0.08 * ((i * 3) % 7)
            D.rope(k, (x0, 0, 2.93 - 0.05 * (i % 2)), (x1, -far, 2.93 - 0.05 * ((i + 1) % 2)), 0.05 + 0.02 * ((i * 5) % 4), 0.0055 + 0.0025 * (i % 2), (RUBBER, CLOTH, LEAD)[i % 3], 14)
            for x, y in ((x0, 0.0), (x1, -far)):
                pot(k, (x, y - (0.03 if y == 0 else -0.03), 2.9 - 0.05 * (i % 2)), (0, 0, 1), 0.7)
        if n > 2:  # and one ear piece let down on its cord to the height of an ear
            y = -far * 0.45
            k.tube([(0.02, y, 2.78), (0.025, y + 0.01, 2.6), (0.02, y, 2.44)], 0.0045, CLOTH, 5)
            receiver(k, (0.02, y, 2.44), rx(176))
        k.done()


# ---- the town's edge ----
def duct(k, x0, x1, z0, z1, y0, y1):
    """A length of concrete cable duct on end: four ways, cables in some of them."""
    k.box((x0, y0, z0), (x1, y1, z1), CONCRETE, 0.02)
    w = x1 - x0
    for i in range(2):
        for y, d in ((y0, -1),):
            c = x0 + w * (0.27 + 0.46 * i)
            k.box((c - w * 0.13, y - 0.004, z0 + 0.12), (c + w * 0.13, y + 0.002, z1 - 0.12), RUBBER, 0)
            k.tube([(c, y - 0.012, z0 + 0.1), (c + 0.01, y - 0.02, (z0 + z1) / 2), (c, y - 0.012, z1 - 0.1)], w * 0.075, LEAD if i else RUBBER, 8)
    for z in (z0 + 0.1, z1 - 0.1):
        k.box((x0 - 0.004, y0 - 0.035, z - 0.03), (x1 + 0.004, y0 + 0.01, z + 0.03), GREY, 0.005)
        k.bolts([(x0 + w * f, y0 - 0.035, z) for f in (0.12, 0.5, 0.88)], rad=0.013, sheet=RUST)


@kit
def LR_Rampart():
    for letter, shift in (("A", 0), ("B", 1), ("C", 2)):
        k = K(f"LR_Rampart_{letter}", shift)
        r = k.r
        tops = {"A": (2.9, 3.1), "B": (3.0, 2.75), "C": (2.6, 3.05)}[letter]
        for i in range(2):
            duct(k, -0.49 + 0.5 * i, -0.01 + 0.5 * i, 0, tops[i], -0.2, 0.2)
        for z in (0.95, 2.05):
            k.box((-0.5, 0.2, z), (0.5, 0.27, z + 0.12), WOOD, 0.008)
        k.tube([(-0.5, -0.27, 2.42), (0, -0.28, 2.4), (0.5, -0.27, 2.42)], 0.03, LEAD, 9)
        k.tube([(-0.5, -0.26, 2.33), (0, -0.265, 2.31), (0.5, -0.26, 2.33)], 0.02, RUBBER, 8)
        for x in (-0.38, 0.3):  # arms leaning out, wire on pots
            k.pole((x, -0.05, 2.7), (x, -0.42, 3.55), 0.03, RUST, 7)
            for f in (0.4, 0.68, 0.96):
                pot(k, (x, -0.05 - 0.37 * f - 0.02, 2.7 + 0.85 * f), (0, -0.7, 0.3), 1.0)
        for f in (0.4, 0.68, 0.96):
            y, z = -0.05 - 0.37 * f - 0.075, 2.7 + 0.85 * f + 0.03
            k.tube([(-0.5, y, z), (0, y, z - 0.015), (0.5, y, z)], 0.0055, GREY, 5)
        if letter == "B":  # one section has cracked; timber and lead over it
            k.box((-0.46, -0.27, 0.35), (0.12, -0.21, 1.3), TAR, 0.01, ry(3))
            k.box((-0.4, -0.3, 0.7), (0.4, -0.25, 0.83), WOOD, 0.008, ry(-4))
            k.bolts([(-0.3, -0.3, 0.8), (0.3, -0.3, 0.76)], rad=0.016)
        if letter == "C":
            k.tube(swept((0.1, -0.22, 1.7), (0.1, -0.4, 1.7), (0.16, -0.36, 1.92)), 0.02, BRASS, 9)
            horn(k, (0.15, -0.36, 1.9), (0.1, -1, 0.3), 0.3, 0.2)
            wax(k, (-0.25, -0.24, 1.42), 0.06, 9)
        for i in range(4):
            D.stone(k, (r.uniform(-0.45, 0.45), -0.28, 0.0), r.uniform(0.04, 0.09), i + shift * 9, CONCRETE)
        D.tuft(k, (r.uniform(-0.4, 0.4), -0.27, 0), 9, 0.25, shift)
        k.done()
    k = K("LR_Rampart_Corner")
    k.box((-0.33, -0.33, 0), (0.33, 0.33, 0.5), CONCRETE, 0.03)
    k.pole((0, 0, 0), (0.03, 0.02, 5.2), 0.15, TAR, 14, 0.02, 0.75)
    duct(k, 0.12, 0.5, 0, 2.9, -0.2, 0.2)
    k.box((-0.2, 0.12, 0), (0.2, 0.5, 2.8), CONCRETE, 0.02)
    arms(k, 4.2, 1.6, 7, -0.1, 45, True)
    arms(k, 4.7, 1.3, 6, -0.1, 45)
    for z in (1.0, 2.0, 3.0):
        k.disc((0, 0, z), (0, 0, 1), 0.17, 0.05, GREY, 14)
    k.done()


@kit
def LR_Gate():
    """Two poles and a beam of cable between them; under it hang ear pieces, one for each who comes in."""
    k = K("LR_Gate")
    for s in (-1, 1):
        x = s * 2.95
        k.box((x - 0.4, -0.5, 0), (x + 0.4, 0.5, 1.1), CONCRETE, 0.04)
        k.box((x - 0.33, -0.42, 1.1), (x + 0.33, 0.42, 1.22), LEAD, 0.02)
        for y in (-0.22, 0.22):
            k.pole((x, y, 1.0), (x - s * 0.05, y, 6.2), 0.13, TAR, 14, 0.02, 0.8)
        for z in (2.2, 3.4, 4.6):
            k.box((x - 0.17, -0.42, z), (x + 0.17, 0.42, z + 0.09), GREY, 0.012)
            k.bolts([(x + dx, -0.42, z + 0.045) for dx in (-0.1, 0.1)], rad=0.022)
        for z, w in ((5.2, 2.0), (5.7, 1.7)):
            k.place(lambda z=z, w=w: arms(k, z, w, 8, 0, 0, True), 0, (x, -0.3, 0))
        horn(k, (x - s * 0.02, -0.4, 3.0), (-s * 0.25, -1, 0.08), 1.0, 0.52, 0.05, BRASS, 40)
        k.tube(swept((x, -0.42, 3.0), (x, 0.0, 3.0), (x + s * 0.2, 0.05, 2.2)), 0.05, BRASS, 12)
        k.tube([(x + s * 0.24, 0.0, 2.3), (x + s * 0.26, -0.1, 1.2), (x + s * 0.43, -0.1, 0.05)], 0.05, LEAD, 10)
        # The leaves, run back along the wall inside.
        for i in range(8):
            k.box((s * 2.62 - 0.03, 0.55, 0.15 + i * 0.32), (s * 2.62 + 0.03, 3.0, 0.45 + i * 0.32), TAR, 0.008)
        for y in (0.75, 2.8):
            k.box((s * 2.62 - 0.05, y - 0.06, 0.1), (s * 2.62 + 0.05, y + 0.06, 2.8), RUST, 0.008)
            k.disc((s * 2.62, y, 0.14), (1, 0, 0), 0.14, 0.08, GREY, 14)
    n = 34
    for i in range(n):  # the beam
        rad, t = 0.2 * math.sqrt((i + 0.5) / n), i * 2.4
        k.tube([(-3.0 + 6.0 * j / 14, rad * math.cos(t + j * 0.16), 4.35 + rad * math.sin(t + j * 0.16) - 0.28 * math.sin(math.pi * j / 14)) for j in range(15)], 0.03 + 0.008 * (i % 3), (LEAD, LEAD, RUBBER, LEAD, CLOTH)[i % 5], 7, True)
    for i in range(9):
        x = -2.4 + 0.6 * i
        z = 4.35 - 0.28 * math.sin(math.pi * (x + 3) / 6)
        k.tube([(x, 0.255 * math.cos(t), z + 0.255 * math.sin(t)) for t in [TAU * q / 14 for q in range(15)]], 0.014, ROPE if i % 3 else GREY, 6)
    for i in range(11):
        x = -2.1 + 0.42 * i
        z = 4.12 - 0.28 * math.sin(math.pi * (x + 3) / 6)
        end = 2.72 + 0.16 * ((i * 5) % 4)
        k.tube([(x, 0, z), (x + 0.01, 0.01, (z + end) / 2), (x, 0, end)], 0.0055, CLOTH, 5)
        receiver(k, (x, 0, end), rx(180 + (i * 31) % 11 - 5), None, 1.25)
    wax(k, (0, -0.22, 4.02), 0.16, 4)
    k.done()


# ---- the ground ----
@kit
def LR_Ground():
    for name, seed in (("LR_G_Cable", 1),):
        k = K(name, seed)
        for i in range(3):
            k.tube([(-0.6 + 0.2 * j, -0.05 + 0.07 * i + 0.05 * math.sin(j * 1.3 + i * 2), 0.012 + 0.004 * i) for j in range(7)], 0.013 + 0.005 * (i == 1), (LEAD, RUBBER, LEAD)[i], 7, True)
        for x in (-0.3, 0.32):
            k.box((x - 0.025, -0.14, 0), (x + 0.025, 0.2, 0.04), WOOD, 0.004, rz(6 * x))
        k.done()
    k = K("LR_G_Offcuts")
    r = k.r
    for i in range(14):
        a, w = Vector((r.gauss(0, 0.2), r.gauss(0, 0.2), 0.008)), r.uniform(0, TAU)
        l = r.uniform(0.03, 0.16)
        d = Vector((math.cos(w), math.sin(w), 0)) * l
        k.tube([a, a + d * 0.5 + Vector((d.y, -d.x, 0.02)) * 0.3, a + d], r.uniform(0.004, 0.011), (LEAD, RUBBER, CLOTH, BRASS)[i % 4], 6, True)
    k.done()
    k = K("LR_G_Pots")
    for i in range(6):
        pot(k, (r.gauss(0, 0.17), r.gauss(0, 0.17), 0.03), (math.cos(i * 2.1), math.sin(i * 2.1), 0.1), 1.0, WHITE if i % 3 else GREEN)
    for i in range(12):
        D.stone(k, (r.gauss(0, 0.2), r.gauss(0, 0.2), 0), r.uniform(0.008, 0.02), i, WHITE)
    k.done()
    for letter, seed in (("A", 1), ("B", 2)):
        k = K(f"LR_E_Duct_{letter}", seed)  # a cable trough along the way, its lids
        for s in (-1, 1):
            k.box((-0.5, s * 0.1 - 0.02, 0), (0.5, s * 0.1 + 0.02, 0.07), CONCRETE, 0.008)
        for i in range(3):
            k.tube([(-0.5, -0.045 + 0.045 * i, 0.022), (0, -0.045 + 0.045 * i, 0.026), (0.5, -0.045 + 0.045 * i, 0.022)], 0.018, (LEAD, RUBBER, LEAD)[i], 7)
        for i in range(2 if letter == "B" else 3):
            x = -0.49 + 0.333 * i
            k.box((x, -0.125, 0.065), (x + 0.32, 0.125, 0.095), CONCRETE, 0.008, rz(k.r.uniform(-3, 3)) @ rx(k.r.uniform(-1.5, 1.5)))
        for i in range(5):
            D.stone(k, (k.r.uniform(-0.5, 0.5), k.r.choice((-1, 1)) * 0.17, 0), 0.02, i + seed * 5)
        D.tuft(k, (0.3 * (-1) ** seed, 0.17, 0), 8, 0.2, seed)
        k.done()


# ---- inside ----
@kit
def LR_Inside():
    for letter in "AB":
        k = K(f"LR_I_Wall_{letter}", ord(letter))
        k.box((-0.5, -0.02, 1.16), (0.5, 0, 2.95), WOOD, 0)
        for i in range(6):  # matchboard, papered over with call sheets
            k.box((-0.5 + i / 6 + 0.002, -0.032, 1.16), (-0.5 + (i + 1) / 6 - 0.002, -0.015, 2.95), PEEL, 0.004)
        tiles(k, -0.5, 0.5, 0.1, 1.1, 0.02)
        k.box((-0.5, -0.08, 0), (0.5, 0, 0.1), TAR, 0.008)
        k.box((-0.5, -0.085, 1.1), (0.5, 0, 1.17), WOOD, 0.01)
        runs(k, (2.72, 2.67, 2.62) if letter == "A" else (2.72,), 0.035)
        r = k.r
        if letter == "A":
            for i in range(7):
                x, z = r.uniform(-0.38, 0.38), r.uniform(1.35, 2.35)
                k.box((x - 0.075, -0.037 - 0.0012 * i, z - 0.105), (x + 0.075, -0.0355 - 0.0012 * i, z + 0.105), LINEN, 0, ry(r.uniform(-9, 9)))
                k.bolts([(x, -0.038 - 0.0012 * i, z + 0.09)], rad=0.006, sheet=BRASS)
        else:  # egg boxes and sacking against the sound
            for i in range(6):
                for j in range(6):
                    k.lump((-0.41 + 0.165 * i, -0.04, 1.33 + 0.165 * j), (0.07, 0.035, 0.07), CLOTH, 0.12, i * 7 + j, 1)
        k.done()
    k = K("LR_I_Tally")
    k.box((-0.22, -0.05, 1.45), (0.22, -0.03, 2.0), LINEN, 0.003)
    for j in range(8):
        for i in range(11):
            if (i * 3 + j * 5) % 7:
                x = -0.19 + 0.034 * i
                k.box((x, -0.054, 1.92 - 0.058 * j), (x + 0.006, -0.05, 1.955 - 0.058 * j), DARK, 0, ry(35 if i % 5 == 4 else 0))
    k.box((-0.24, -0.06, 1.99), (0.24, -0.03, 2.02), WOOD, 0.004)
    k.done()
    k = K("LR_I_Jacks")  # a rack of plugs and cords, as high as a man
    k.box((-0.4, -0.2, 0), (0.4, 0, 0.62), TAR, 0.012)
    k.box((-0.4, -0.12, 0.62), (0.4, 0, 1.9), WOOD, 0.01)
    k.box((-0.36, -0.13, 0.95), (0.36, -0.115, 1.84), DARK, 0.004)
    for j in range(8):
        for i in range(12):
            k.disc((-0.32 + 0.058 * i, -0.133, 1.03 + 0.105 * j), (0, 1, 0), 0.011, 0.012, BRASS, 8)
    r = k.r
    for i in range(12):
        x = -0.33 + 0.06 * i
        k.turned((x, -0.165, 0.62), [(0.01, 0), (0.012, 0.03), (0.009, 0.06), (0.004, 0.085)], BRASS, 8)
        if i % 2:
            j = r.randrange(3, 8)
            k.tube(swept((x, -0.16, 0.7), (x, -0.23, 0.95), (0.05, -0.135, 1.03 + 0.105 * j)), 0.0055, (FADED, CLOTH, RUBBER)[i % 3], 5)
    k.done()


# ---- things that stand about ----
@kit
def TW_LinePole():
    k = K("TW_LinePole")
    k.pole((0, 0, 0), (0.05, 0.02, 6.6), 0.13, TAR, 16, 0.03, 0.72)
    k.turned((0, 0, 0), [(0.27, 0), (0.25, 0.1), (0.16, 0.16)], CONCRETE, 18)
    for z, w, n in ((5.2, 2.0, 9), (5.65, 2.0, 9), (6.1, 1.6, 7)):
        k.place(lambda z=z, w=w, n=n: arms(k, z, w, n, 0, 0, True), 0, (0.045, -0.12, 0))
    for i in range(9):
        k.pole((0.02, 0, 1.9 + 0.32 * i), (0.02 + (0.24 if i % 2 else -0.24), 0, 1.9 + 0.32 * i), 0.012, RUST, 6)
    k.turned((0, -0.17, 1.35), [(0.03, 0), (0.085, 0.08), (0.09, 0.38), (0.06, 0.44), (0.025, 0.47)], LEAD, 18)
    k.tube([(0, -0.17, 1.38), (0, -0.16, 0.7), (0.05, -0.22, 0.02)], 0.03, LEAD, 10)
    for i in range(10):
        x = -0.85 + 0.19 * i
        k.tube(swept((x, -0.12, 5.32 + 0.45 * (i % 2)), (0.0, -0.2, 4.9), (0.012 * (i - 5), -0.15, 4.0)) + [Vector((0.01 * (i - 5), -0.17, 2.8)), Vector((0.006 * (i - 5), -0.17, 1.8))], 0.008, (RUBBER, CLOTH, LEAD)[i % 3], 5)
    for z in (2.3, 3.2, 3.9):
        k.tie((0.015, -0.08, z), (0, 0, 1), 0.17, 3)
    number(k, (0, -0.128, 2.05), 12, 0.12)
    receiver(k, (0.16, -0.1, 1.62), rx(172), (0.05, -0.17, 1.7))
    k.done()


@kit
def TW_CableDrum():
    k = K("TW_CableDrum")
    c, rad, w = 0.47, 0.46, 0.32
    for s in (-1, 1):
        for i in range(7):  # cheeks of boards, cut round
            x0, x1 = -rad + 2 * rad * i / 7, -rad + 2 * rad * (i + 1) / 7
            h = [math.sqrt(max(0.0, rad * rad - x * x)) for x in (x0, x1)]
            y = s * w
            k.plate([(x0 + 0.002, y, c - h[0]), (x1 - 0.002, y, c - h[1]), (x1 - 0.002, y, c + h[1]), (x0 + 0.002, y, c + h[0])] if 0 < i < 6 else
                    [(x1, y, c - h[1]), (x1, y, c + h[1]), (x0 + 0.03, y, c)] if i == 0 else [(x0, y, c - h[0]), (x1 - 0.03, y, c), (x0, y, c + h[0])], 0.034, WOOD)
        k.box((-rad * 0.9, s * w - 0.0 + (0.017 if s > 0 else -0.04), c - 0.05), (rad * 0.9, s * w + (0.04 if s > 0 else -0.017), c + 0.05), WOOD, 0.006, ry(20 * s))
        k.disc((0, s * (w + 0.04), c), (0, 1, 0), 0.07, 0.03, GREY, 12)
        k.bolts([(0.12 * math.cos(t), s * (w + 0.018), c + 0.12 * math.sin(t)) for t in [TAU * i / 6 for i in range(6)]], (0, s, 0), 0.014, RUST)
    for layer in range(2):
        n = 9 - layer * 3
        for i in range(n):
            y = -w + 0.045 + (2 * w - 0.09) * i / (n - 1) if n > 1 else 0
            r = 0.33 + 0.045 * layer
            k.tube([(r * math.cos(t), y, c + r * math.sin(t)) for t in [TAU * q / 24 for q in range(25)]], 0.032, LEAD, 8)
    k.tube(swept((0.36, -0.05, c), (0.4, -0.05, 0.05), (0.49, -0.2, 0.03)), 0.03, LEAD, 9, True)
    wax(k, (0.49, -0.22, 0.05), 0.04, 6)
    for s in (-1, 1):
        k.box((s * 0.3 - 0.07, -0.42, 0), (s * 0.3 + 0.07, 0.42, 0.07), WOOD, 0.008, ry(s * -14))
    k.done()


@kit
def TW_LineBooth():
    """A telephone booth: tarred boards, small panes, an ear piece on a cord. Nobody ever fitted a dial."""
    k = K("TW_LineBooth")
    k.box((-0.45, -0.45, 0), (0.45, 0.45, 0.09), CONCRETE, 0.015)
    for x in (-0.41, 0.41):
        for y in (-0.41, 0.41):
            k.box((x - 0.04, y - 0.04, 0.09), (x + 0.04, y + 0.04, 2.3), TAR, 0.008)
    for turn in (90, 180, 270):
        def side():
            for i in range(4):
                k.box((-0.37 + 0.185 * i + 0.002, -0.43, 0.12), (-0.37 + 0.185 * (i + 1) - 0.002, -0.405, 1.0), TAR, 0.005)
            k.box((-0.37, -0.44, 1.0), (0.37, -0.39, 1.07), WOOD, 0.006)
            D.pane(k, -0.37, 0.37, 1.07, 2.1, -0.415, 3, 4, WOOD, 0.028, 1)
            k.box((-0.37, -0.44, 2.1), (0.37, -0.39, 2.3), TAR, 0.006)
        k.place(side, turn)
    k.box((-0.37, -0.44, 2.05), (0.37, -0.39, 2.3), TAR, 0.006)
    number(k, (0, -0.44, 2.18), 7, 0.1)
    k.box((-0.49, -0.49, 2.3), (0.49, 0.49, 2.37), LEAD, 0.015)
    k.lump((0, 0, 2.36), (0.44, 0.44, 0.16), LEAD, 0.05, 2, 3)
    k.tube([(0.2, 0.2, 2.42), (0.22, 0.24, 2.7), (0.1, 0.3, 2.86)], 0.02, LEAD, 8)
    pot(k, (0.0, 0.0, 2.53), (0, 0, 1), 1.6)
    k.box((-0.16, 0.24, 1.1), (0.16, 0.39, 1.62), WOOD, 0.012)
    k.turned((0, 0.24, 1.42), [(0.02, 0), (0.024, 0.05), (0.05, 0.11), (0.045, 0.112), (0.014, 0.06)], BRASS, 16, rx(80))
    for s in (-1, 1):
        k.turned((s * 0.06, 0.24, 1.56), [(0.04, 0), (0.036, 0.014), (0.006, 0.03)], BRASS, 14, rx(90))
    receiver(k, (-0.22, 0.2, 1.2), rx(180), (-0.14, 0.28, 1.25), 1.2)
    k.box((-0.3, 0.12, 0.86), (0.3, 0.39, 0.89), WOOD, 0.006)
    k.box((-0.1, 0.16, 0.89), (0.12, 0.3, 0.915), LINEN, 0.004, rz(8))
    k.box((-0.24, 0.02, 0.44), (0.24, 0.39, 0.48), WOOD, 0.008)  # a seat rubbed pale
    k.done()


@kit
def TW_Switchboard():
    """Two metres of jacks and cords, a shelf of keys. All its cords end in one corner."""
    k = K("TW_Switchboard")
    k.box((-0.97, -0.12, 0), (0.97, 0.42, 0.72), WOOD, 0.014)
    for i in range(5):
        x = -0.92 + 0.374 * i
        k.box((x, -0.135, 0.08), (x + 0.34, -0.115, 0.64), TAR, 0.006)
        D.surround(k, x + 0.05, x + 0.29, 0.16, 0.56, 0.018, 0.13, 0.145, WOOD, 0.004)
    k.box((-0.99, -0.42, 0.72), (0.99, 0.42, 0.765), WOOD, 0.012)
    k.box((-0.97, 0.05, 0.765), (0.97, 0.42, 1.72), WOOD, 0.014)
    k.box((-0.92, 0.03, 0.84), (0.92, 0.055, 1.62), DARK, 0.005)
    k.box((-1.0, 0.0, 1.72), (1.0, 0.44, 1.79), TAR, 0.014)
    for j in range(9):
        k.box((-0.91, 0.022, 0.868 + 0.082 * j), (0.91, 0.031, 0.876 + 0.082 * j), WHITE, 0.001)
        for i in range(30):
            k.disc((-0.87 + 0.06 * i, 0.026, 0.91 + 0.082 * j), (0, 1, 0), 0.0105, 0.014, BRASS, 7)
    for i in range(28):
        x = -0.88 + 0.065 * i
        k.turned((x, -0.12, 0.765), [(0.011, 0), (0.013, 0.025), (0.01, 0.055), (0.0045, 0.08)], BRASS if i % 5 else RUBBER, 8)
        k.box((x - 0.008, -0.3, 0.765), (x + 0.008, -0.27, 0.79 + 0.006 * (i % 3)), WHITE if i % 4 else WAX, 0.002)
        if i % 2 == 0:
            j = i // 2
            a = 0.62 + 0.06 * (j % 5)
            k.tube(swept((x, -0.12, 0.84), (x * 0.6 + 0.3, -0.24, 1.0 + 0.02 * j), (a, 0.02, 1.32 + 0.082 * (j % 4)), 10), 0.006, (FADED, CLOTH, RUBBER, GREEN)[j % 4], 6)
    wax(k, (0.74, 0.0, 1.45), 0.05, 2)
    horn(k, (-0.7, 0.2, 1.79), (0.1, -0.7, 0.8), 0.42, 0.17, 0.02)
    k.tube(swept((0.6, 0.3, 1.79), (0.6, 0.3, 2.2), (0.75, 0.38, 2.5)), 0.04, LEAD, 10)
    receiver(k, (-0.5, -0.32, 0.785), rx(92) @ rz(20), (-0.35, -0.2, 0.775), 1.2)
    k.box((-0.2, -0.38, 0.765), (0.14, -0.2, 0.785), LINEN, 0.003, rz(-6))
    k.done()


@kit
def TW_BackChair():
    k = K("TW_BackChair")  # its front to -Y, like every seat
    for x in (-0.18, 0.18):
        k.pole((x, -0.17, 0), (x * 0.95, -0.16, 0.45), 0.019, PEEL, 8)
        k.pole((x, 0.19, 0), (x, 0.16, 0.45), 0.019, PEEL, 8)
        k.pole((x, 0.16, 0.45), (x * 1.02, 0.24, 0.95), 0.018, PEEL, 8)
        k.pole((x, -0.165, 0.2), (x, 0.175, 0.2), 0.011, PEEL, 6)
    k.pole((-0.18, -0.165, 0.27), (0.18, -0.165, 0.27), 0.011, PEEL, 6)
    k.box((-0.215, -0.21, 0.435), (0.215, 0.2, 0.462), PEEL, 0.01)
    k.box((-0.17, -0.17, 0.462), (0.17, 0.15, 0.49), FADED, 0.012)
    for z in (0.62, 0.76, 0.89):
        k.box((-0.19, 0.185 + (z - 0.6) * 0.16, z), (0.19, 0.2 + (z - 0.6) * 0.16, z + 0.055), PEEL, 0.006)
    receiver(k, (0.205, 0.2, 0.9), rx(178), (0.19, 0.22, 0.92))
    k.done()


@kit
def TW_HornTower():
    k = K("TW_HornTower")
    r = k.r
    for x in (-0.86, 0.86):
        for y in (-0.86, 0.86):
            k.pole((x, y, 0), (x * 0.82, y * 0.82, 4.1), 0.085, TAR, 12)
            k.box((x - 0.15, y - 0.15, 0), (x + 0.15, y + 0.15, 0.14), CONCRETE, 0.015)
    for z in (1.4, 2.8):
        f = 0.86 * (1 - 0.18 * z / 4.1)
        for a, b in (((-1, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))):
            k.pole((a[0] * f, a[1] * f, z), (b[0] * f, b[1] * f, z), 0.045, WOOD, 8)
            g = 0.86 * (1 - 0.18 * (z - 1.3) / 4.1)
            k.pole((a[0] * g, a[1] * g, z - 1.25), (b[0] * f, b[1] * f, z - 0.05), 0.024, RUST, 7)
    for i in range(9):
        k.box((-1.0 + i * 0.222, -1.0, 4.08), (-0.785 + i * 0.222, 1.0, 4.13 + r.uniform(0, 0.012)), WOOD, 0.005)
    for a, b in (((-1, -1), (-0.35, -1)), ((0.35, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))):
        for z in (4.5, 4.98):
            k.pole((a[0] * 0.95, a[1] * 0.95, z), (b[0] * 0.95, b[1] * 0.95, z), 0.026, WOOD, 7)
        k.pole((a[0] * 0.95, a[1] * 0.95, 4.1), (a[0] * 0.95, a[1] * 0.95, 5.02), 0.032, WOOD, 7)
    # The horn on its turntable, and the seat in its throat.
    k.turned((0, 0.1, 4.13), [(0.42, 0), (0.42, 0.06), (0.3, 0.08), (0.12, 0.12), (0.1, 0.75)], RUST, 24)
    k.tube(swept((0, 0.62, 4.5), (0, 0.9, 5.4), (0, 0.42, 5.42), 12), 0.09, BRASS, 16)
    horn(k, (0, 0.46, 5.41), (0, -1, 0.14), 1.75, 0.98, 0.09, BRASS, 56)
    for i in range(10):  # its ribs
        t = TAU * i / 10
        pts = []
        for j in range(7):
            f = 0.3 + 0.7 * j / 6
            rad = 0.09 + 0.89 * (0.12 * f + 0.88 * f ** 3.2) + 0.012
            pts.append(Vector((0, 0.46, 5.41)) + to((0, -1, 0.14)) @ Vector((math.cos(t) * rad, math.sin(t) * rad, 1.75 * f)))
        k.tube(pts, 0.013, BRASS, 6)
    for s in (-1, 1):
        k.pole((s * 0.12, 0.05, 4.8), (s * 0.42, -0.75, 5.1), 0.03, RUST, 8)
    k.box((-0.2, 0.62, 4.42), (0.2, 0.92, 4.47), WOOD, 0.008)
    k.box((-0.2, 0.88, 4.47), (0.2, 0.92, 4.95), WOOD, 0.008)
    k.tube(swept((0.0, 0.62, 4.52), (0.3, 0.5, 4.3), (0.7, 0.72, 4.05)) + [Vector((0.76, 0.76, 2.0)), Vector((0.86, 0.95, 0.03))], 0.035, LEAD, 10)
    for x in (0.5, 0.86):
        k.pole((x, -1.28, 0), (x, -0.98, 4.9), 0.026, WOOD, 7)
    for i in range(13):
        t = (i + 0.6) / 13
        k.pole((0.48, -1.28 + 0.27 * t, 4.4 * t), (0.88, -1.28 + 0.27 * t, 4.4 * t), 0.016, WOOD, 6)
    k.done()


# ---- the door ----
@kit
def TW_LineDoor():
    """What the whole town is for. The sill and the left jamb came with nobody; the rest is cable, combed and tied by hand,
    reaching over to meet it and not there yet. Front to -Y."""
    k = K("TW_LineDoor")
    r = random.Random(604)
    # The slab, poured in three goes, stepped, cables let into it.
    k.box((-3.3, -2.5, 0), (3.3, 2.7, 0.2), CONCRETE, 0.03)
    for i, (x0, x1) in enumerate(((-2.9, -0.95), (-0.93, 1.2), (1.22, 2.95))):
        k.box((x0, -1.75 + 0.05 * i, 0.2), (x1, 1.9, 0.42 + 0.012 * i), CONCRETE, 0.025)
    for i in range(30):
        t = r.uniform(0, TAU)
        D.stone(k, (3.2 * math.cos(t) * r.uniform(0.96, 1.05), 2.55 * math.sin(t), 0.0), r.uniform(0.04, 0.12), i, CONCRETE)

    # ---- what nobody made: one curled lip of dark metal, thin at its edges, laid down leaf by leaf like the mouth of a shell. It
    # goes up, leans over the opening and stops at a ragged edge, where it is still growing.
    nu, nv, long = 84, 300, 8.6
    spine, x, z = [], -1.95, 0.40
    for j in range(nv + 1):
        v = j / nv
        a = -0.10 + 0.16 * v + 1.62 * max(0.0, (v - 0.52) / 0.48) ** 1.7      # from upright towards the other side
        spine.append((x, z, a))
        x, z = x + math.sin(a) * long / nv, z + math.cos(a) * long / nv

    def leaf(t, v):
        """Where in its leaf a point lies, 0 at the lower rim to 1, and which leaf it is."""
        w = v * 15 + 1.1 * noise.noise(Vector((v * 3.0, 7, 1))) + 0.9 * noise.noise(Vector((math.cos(t) * 0.9, math.sin(t) * 0.7, v * 2.6))) + 0.35 * math.cos(t) ** 2
        return w - math.floor(w), math.floor(w)

    def jamb(i, j):
        t, v = TAU * i / nu, j / nv
        sx, sz, a = spine[j]
        step, which = leaf(t, v)
        own = 0.5 + 0.5 * noise.noise(Vector((which * 3.7, 2, 5)))
        deep = (0.92 - 0.30 * v) * (1 + 0.22 * math.exp(-v * 11)) * (1 + 0.05 * own * (1 - step) + 0.035 * noise.noise(Vector((v * 34, math.copysign(3, math.cos(t)), 1))))
        thick = (0.21 - 0.13 * v) * (1 + 1.5 * math.exp(-v * 13))
        c, sn = math.cos(t), math.sin(t)
        y = c * deep
        n = sn * thick * (1 - 0.72 * c * c) - (0.34 - 0.10 * v) * (1 - c * c) + 0.10
        out = 0.055 * own * (1 - step) ** 2.6 + 0.012 * noise.noise(Vector((c * 3, sn * 3, v * 40)))
        n += out if sn > 0 else -out
        ragged = 0.0
        if v > 0.86:                                                        # its growing edge: tongues of different lengths
            ragged = -(v - 0.86) / 0.14 * (0.62 * (0.5 + noise.noise(Vector((c * 2.4, 9, 2)))) + 0.16 * noise.noise(Vector((c * 9, 4, 2))))
            n *= 1 - 0.55 * ((v - 0.86) / 0.14)
        turn = 0.10 * math.sin(v * 3)
        nx, nz, ux, uz = math.cos(a), -math.sin(a), math.sin(a), math.cos(a)
        return Vector((sx + nx * (n + turn * y) + ux * ragged, y, sz + nz * (n + turn * y) + uz * ragged))

    def what(i, j):
        t, v = TAU * (i + 0.5) / nu, (j + 0.5) / nv
        step, which = leaf(t, v)
        # A little light in the creases of the hollow side, in some leaves and only along part of each.
        lit = step > 0.975 and math.sin(t) > 0.5 and 0.04 < v < 0.62 and noise.noise(Vector((math.cos(t) * 1.3, which * 1.7, 4))) > 0.16
        return SEAM if lit else SKIN
    k.grid(jamb, nu, nv, what, True)

    def sill():
        nu, nv = 40, 90

        def pt(i, j):
            t, v = TAU * i / nu, j / nv
            x = -1.6 + 3.1 * v
            wave = v * 17 + 0.4 * math.sin(t * 2) + 0.4 * noise.noise(Vector((v * 4, math.cos(t), math.sin(t))))
            step = wave - math.floor(wave)
            f = (1 + 0.10 * step ** 2) * (1 - 0.92 * max(0.0, (v - 0.84) / 0.16) ** 1.7)
            return Vector((x, math.cos(t) * (0.62 - 0.2 * v) * f + 0.06 * math.sin(v * 5), 0.42 + max(-0.02, math.sin(t)) * (0.24 - 0.08 * v) * f))
        k.grid(pt, nu, nv, SKIN, True)
    sill()

    # ---- the made jamb: strands up from under the slab, over the top, and feeling for the other side
    n = 150
    ends = []
    for i in range(n):
        q = math.sqrt((i + 0.5) / n)
        a0 = i * 2.39996
        rad = r.choice((0.021, 0.026, 0.03, 0.036))
        sheet = r.choice((LEAD, LEAD, LEAD, LEAD, RUBBER, CLOTH, BRASS)) if q > 0.62 else LEAD
        reach = 1 - 0.34 * r.random() ** 1.6
        pts = []
        for j in range(47):
            u = j / 46 * reach
            if u < 0.62:                                  # up
                v = u / 0.62
                c = Vector((1.72 - 0.18 * v ** 2, 0.02, 0.1 + 5.6 * v))
                d1, d2 = Vector((1, 0, 0)), Vector((0, 1, 0))
            else:                                         # and over
                t = (u - 0.62) / 0.38 * 1.75
                c = Vector((1.54 - 1.25 * (1 - math.cos(t)) - 0.35 * max(0, t - 1.2), 0.02, 5.7 + 1.18 * math.sin(min(t, 1.75))))
                d1, d2 = Vector((math.cos(t), 0, math.sin(t))), Vector((0, 1, 0))
            splay = 1 + 1.6 * math.exp(-u * 17) + 2.0 * max(0.0, u - 0.8) ** 1.3 * 3
            waist = 1 - 0.10 * abs(math.sin(u * 14.5 * math.pi / 2)) ** 6
            turn = a0 + u * 2.4
            w = 0.36 * q * splay * waist
            pts.append(c + d1 * math.cos(turn) * w + d2 * math.sin(turn) * w * 1.5 + Vector((0, 0, -0.5 * max(0.0, u - 0.86) ** 1.2 * (1 + q))))
        k.tube(pts, rad, sheet, 7, True)
        ends.append((pts[-1], pts[-1] - pts[-2]))
    for i, (p, d) in enumerate(ends):  # what each strand ends in
        if i % 3 == 0:
            pot(k, p, d, 1.1)
        elif i % 3 == 1:
            k.turned(p, [(0.02, 0), (0.024, 0.02), (0.014, 0.07), (0.005, 0.12)], BRASS, 8, to(d))
    for i in range(13):  # tied at every arm's length, by whoever was up there that day
        v = (i + 0.7) / 13
        c = Vector((1.72 - 0.18 * v ** 2, 0.02, 0.1 + 5.6 * v))
        waist = (1 - 0.10 * abs(math.sin(0.62 * v * 14.5 * math.pi / 2)) ** 6) * (1 + 1.6 * math.exp(-v * 0.62 * 17))
        turns = r.choice((2, 3, 5))
        for q in range(turns):
            k.tube([c + Vector((0.40 * waist * math.cos(t), 0.60 * waist * math.sin(t), (q - turns / 2) * 0.036 + 0.02 * math.sin(t + i))) for t in [TAU * s / 26 for s in range(27)]], 0.017, (ROPE, ROPE, FADED, GREY)[i % 4], 6)
        if i % 4 == 1:
            wax(k, c + Vector((-0.1, -0.6 * waist, 0)), 0.1, i)

    # ---- the ear pieces hung in the opening: people stand here and talk
    for i in range(23):
        x = -0.78 + 1.75 * ((i * 0.618) % 1)
        y = -0.32 + 0.64 * ((i * 0.38) % 1)
        z = 1.35 + 0.55 * ((i * 0.27) % 1) + (1.4 if i % 6 == 0 else 0)
        top = Vector((max(-0.4, x), y * 0.5, 6.35 + 0.2 * math.sin(i)))
        k.tube([top, top.lerp(Vector((x, y, z)), 0.5) + Vector((0.02, 0.01, 0)), Vector((x, y, z))], 0.0055, (CLOTH, RUBBER, FADED)[i % 3], 5)
        receiver(k, (x, y, z), rx(180 + (i * 17) % 15 - 7) @ rz(i * 40), None, 1.35)

    # ---- staging behind it, and the work left lying
    for x in (0.7, 2.75):
        for y in (0.95, 2.05):
            k.pole((x, y, 0.4), (x + 0.03, y, 7.1 if y < 1 else 6.4), 0.05, WOOD, 9)
    for z in (2.2, 4.3, 6.1):
        for x in (0.7, 2.75):
            k.pole((x + 0.05, 0.75, z), (x + 0.05, 2.25, z), 0.042, WOOD, 8)
            k.tie((x + 0.02, 0.95, z), (0, 0, 1), 0.06, 4)
            k.tie((x + 0.02, 2.05, z), (0, 0, 1), 0.06, 4)
        for y in (0.95, 2.05):
            k.pole((0.4, y + 0.06, z + 0.05), (3.05, y + 0.06, z + 0.05), 0.042, WOOD, 8)
        for i in range(5):
            k.box((0.42 + r.uniform(-0.12, 0.05), 0.86 + 0.24 * i, z + 0.1), (3.0 + r.uniform(-0.1, 0.12), 1.08 + 0.24 * i, z + 0.14), WOOD, 0.006)
    k.pole((0.7, 2.1, 0.6), (2.75, 2.1, 4.2), 0.034, WOOD, 7)
    k.pole((2.75, 2.1, 2.4), (0.7, 2.1, 6.0), 0.034, WOOD, 7)
    for lift in ((0.42, 2.3), (2.3, 4.4), (4.4, 6.2)):
        for x in (2.25, 2.6):
            k.pole((x, 0.72, lift[0]), (x, 0.8, lift[1] + 0.7), 0.024, WOOD, 7)
        for i in range(8):
            z = lift[0] + 0.25 + 0.3 * i
            if z < lift[1] + 0.6:
                k.pole((2.23, 0.74, z), (2.62, 0.74, z), 0.015, WOOD, 6)
    k.box((0.55, 0.5, 6.95), (2.95, 0.6, 7.07), WOOD, 0.01)  # the hoist
    k.disc((0.75, 0.42, 6.85), (0, 1, 0), 0.12, 0.06, RUST, 16)
    D.rope(k, (0.63, 0.42, 6.85), (0.6, 0.45, 3.2), 0.0, 0.012)
    k.tube([(0.6 + 0.2 * math.cos(t), 0.45, 3.0 + 0.2 * math.sin(t)) for t in [TAU * q / 16 for q in range(17)]], 0.03, LEAD, 8)
    D.crate(k, (1.1, 1.5, 4.44), (0.5, 0.36, 0.3), 12)
    D.can(k, (2.4, 1.75, 4.44), RUST, 30)
    D.sack(k, (1.0, 1.7, 2.34), (0.2, 0.16, 0.3), CLOTH, 3)

    # ---- every line of the town comes in along the ground, out of the earth and up over the steps
    for i in range(46):
        t = TAU * (i + 0.35 * math.sin(i * 3)) / 46
        if abs(math.sin(t)) < 0.25 and math.cos(t) < 0:
            continue                                                       # not over the sill's own end
        rad = r.choice((0.02, 0.026, 0.032, 0.045))
        far = Vector((4.1 * math.cos(t), 3.3 * math.sin(t), -0.05))
        goal = Vector((1.74 + 0.42 * math.cos(i * 2.4), 0.62 * math.sin(i * 2.4), 0.46 + rad))
        side = Vector((-math.sin(t), math.cos(t), 0)) * 0.34 * math.sin(i * 1.9)
        pts = []
        for j in range(25):
            u = j / 24
            q = far.lerp(goal, u) + side * math.sin(math.pi * u) + Vector((math.sin(u * 9 + i), math.cos(u * 8 + i), 0)) * 0.05 * math.sin(math.pi * u)
            on = 0.0
            if abs(q.x) < 3.34 and -2.54 < q.y < 2.74:
                on = 0.2
            if -2.95 < q.x < 2.99 and -1.8 < q.y < 1.95:
                on = 0.44
            pts.append(Vector((q.x, q.y, on + rad * (1.1 if u > 0.06 else -1.5))))
        for _ in range(2):                                                 # it bends over a step, it doesn't break
            pts = [pts[0]] + [(pts[j - 1] + pts[j] * 2 + pts[j + 1]) / 4 for j in range(1, 24)] + [pts[-1]]
            for q in pts[1:-1]:
                q.z = max(q.z, (0.46 if -2.92 < q.x < 2.96 and -1.77 < q.y < 1.92 else 0.21 if abs(q.x) < 3.31 and -2.51 < q.y < 2.71 else -0.05) + rad * 0.9)
        k.tube(pts + [Vector((goal.x * 0.5 + 0.86, goal.y * 0.5, 0.95))], rad, r.choice((LEAD, LEAD, LEAD, RUBBER, CLOTH)), 8, True)
    # Stays, and more lines in overhead: from the made side's shoulder down to irons at the slab's edge.
    for i in range(11):
        t = -2.4 + 0.52 * i
        a = Vector((1.5 + 0.25 * math.cos(t), 0.35 * math.sin(t), 5.5 + 0.25 * math.sin(i * 2.1)))
        b = Vector((max(-3.2, min(3.2, 1.2 + 3.4 * math.cos(t))), max(-2.45, min(2.6, 3.1 * math.sin(t))), 0.34))
        if b.x < -1.2:
            continue
        D.rope(k, a, b, 0.035, r.choice((0.009, 0.013, 0.017)), r.choice((GREY, RUBBER, LEAD, CLOTH)), 14)
        k.pole(b - Vector((0, 0, 0.16)), b + Vector((0, 0, 0.08)), 0.022, RUST, 7)
        pot(k, a.lerp(b, 0.86) + Vector((0, 0, -0.06)), b - a, 1.5, GREEN if i % 3 == 0 else WHITE)
    # Wax where the made meets the found, and offerings of a practical kind.
    for i in range(9):
        t = -0.9 + 0.35 * i
        wax(k, (1.28 + 0.12 * math.sin(i), -0.5 + 0.13 * i, 0.55), 0.09, 20 + i)
    for i in range(14):
        x, y = -1.9 + 0.27 * i, -1.35 + 0.16 * math.sin(i * 2.2)
        if i % 3 == 0:
            k.turned((x, y, 0.44), [(0.05, 0), (0.052, 0.01), (0.05, 0.1), (0.04, 0.12)], WHITE, 14)
        elif i % 3 == 1:
            k.turned((x, y, 0.44), [(0.03, 0), (0.032, 0.02), (0.028, r.uniform(0.06, 0.14)), (0.004, 0.15)], LINEN, 10)
        else:
            pot(k, (x, y, 0.47), (0.2 * math.sin(i), 0, 1), 1.3)
    k.done()
