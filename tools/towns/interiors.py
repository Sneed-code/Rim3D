"""The insides of the towns' houses: the inner face of every wall, what hangs on it and stands at its foot, beams with things
hanging from them, rugs and what lies on the floor. Laid by TownDress.cpp from `inside` in TownStyles.json.

A wall piece is as deep as an outer one (0.37 m below 2.2 m), its front to -Y. A *_Corner is the left end of a wall and the first
0.375 m of the wall it meets, its origin in the corner. A *_Beam runs along X through a cell's middle, its *_End is the 0.375 m
from a wall's face. What hangs from a beam ends above 2 m. *_I_G_* lies on the floor, flat enough to walk on."""
import math
import random

from mathutils import Vector

import detail as D
from clan import basket, jar
from kit import (BARK, BONE, BOX, BURNT, CANE, CLAY, CLOTH, DARK, FADED, GLASS, GOLD, GREEN, GREY, HIDE, IRON, LEAF, LINEN, LOG, MAT, MUD, OCHRE, PEEL, RED, REED, ROPE, RUBBER,
                 RUST, SLATE, STONE, TARP, WARM, WHITE, WOOD, ZINC, K, kit, rx, ry, rz)
from pirate import sheet

TAU = 2 * math.pi
IN = 0.375  # from a wall's face to the edge of its cell


def shelf(k, z, y0=-0.33, sheet_=WOOD, thick=0.03, x0=-0.48, x1=0.48, split=True):
    """A board that sags a little and was split to size, not sawn."""
    r = k.r
    n = 2 if split else 1
    for i in range(n):
        a, b = y0 + (0 - y0) * i / n, y0 + (0 - y0) * (i + 1) / n - 0.006
        k.box((x0 + r.uniform(0, 0.02), a, z - thick), (x1 - r.uniform(0, 0.02), b, z + r.uniform(0, 0.004)), sheet_, 0.006, ry(r.uniform(-0.6, 0.6)), (0, a, z))


def bowl(k, at, s=1.0, what=CLAY):
    k.turned(at, [(0.035 * s, 0), (0.075 * s, 0.03 * s), (0.09 * s, 0.062 * s), (0.082 * s, 0.062 * s), (0.06 * s, 0.03 * s), (0.01 * s, 0.018 * s)], what, 14)


def tin(k, at, rad=0.045, high=0.11, what=ZINC, band=None):
    """A tin with its rims; with a band where the paper was."""
    k.turned(at, [(rad, 0), (rad + 0.002, 0.005), (rad - 0.002, 0.01), (rad - 0.002, high - 0.01), (rad + 0.002, high - 0.005), (rad, high), (rad - 0.006, high - 0.003)], what, 16)
    if band:
        k.turned((at[0], at[1], at[2] + high * 0.2), [(rad - 0.0005, 0), (rad - 0.0005, high * 0.6)], band, 16)


def book(k, x, y, z, w, d, h, what, lean=0.0):
    """Standing, its back to the room."""
    m, at = ry(lean), (x, y, z)
    k.box((x, y, z), (x + w, y + d, z + h), what, min(0.006, w * 0.3), m, at)
    for f in (0.15, 0.8):
        k.box((x - 0.0008, y - 0.0015, z + h * f), (x + w + 0.0008, y + 0.004, z + h * f + 0.007), GOLD, 0, m, at)


def bundle(k, at, high, what, seed=0, n=16, spread=0.09):
    """Herbs tied at the top, heads down."""
    r = random.Random(seed)
    x, y, z = at
    for i in range(n):
        t = r.uniform(0, TAU)
        k.blade((x + math.cos(t) * 0.008, y + math.sin(t) * 0.008, z), (math.cos(t) * spread * 3, math.sin(t) * spread * 3, -1), high * r.uniform(0.7, 1.05), 0.035, what[i % len(what)], 0.12, 3)
    k.tie((x, y, z - 0.03), (0, 0, 1), 0.02, 3)


def paper(k, x, z, w, h, y=0.012, turn=0.0, what=LINEN, seed=0):
    """A sheet pinned up, its corners curling, lines on it."""
    r = random.Random(seed)
    m, o = ry(turn), Vector((x, 0, z))

    def pt(i, j, back=0):
        u, v = i / 6 - 0.5, j / 6 - 0.5
        lift = 0.09 * max(0.0, abs(u) + abs(v) - 0.7) ** 1.5
        return o + m @ Vector((u * w, -y - lift + 0.001 * back, v * h))
    k.grid(lambda i, j: pt(i, j), 6, 6, what)
    k.grid(lambda i, j: pt(6 - i, j, 1), 6, 6, what)
    for _ in range(7):
        a = (r.uniform(-0.4, 0.4) * w, r.uniform(-0.38, 0.38) * h)
        b = (a[0] * -0.4 + r.uniform(-0.1, 0.1) * w, a[1] + r.uniform(-0.2, 0.2) * h)
        k.tube([o + m @ Vector((p[0], -y - 0.0015, p[1])) for p in (a, ((a[0] + b[0]) / 2 + 0.03, (a[1] + b[1]) / 2), b)], 0.0016, r.choice((BURNT, RED, BURNT)), 3)
    k.bolt(o + m @ Vector((0, -y, h * 0.46)), (0, -1, 0), 0.008, GREY)


# ================================================================ clans
def lath(k, x0, x1, z0, z1, y=0.0, seed=0):
    """Split cane upright behind two rails."""
    r = random.Random(seed)
    n = round((x1 - x0) / 0.052)
    for i in range(n):
        x = x0 + (x1 - x0) * (i + 0.5) / n
        k.pole((x, -y - 0.018, z0), (x + r.uniform(-0.004, 0.004), -y - 0.018, z1 + r.uniform(-0.03, 0.03)), 0.0245, CANE, 6)
    for z in (z0 + 0.16, z1 - 0.12):
        k.pole((x0, -y - 0.055, z), (x1, -y - 0.055, z), 0.017, BARK, 7)
        for x in (x0 + (x1 - x0) * 0.22, x0 + (x1 - x0) * 0.74):
            k.tie((x, -y - 0.05, z), (1, 0.0, 0), 0.026, 3)


def daub(k, x0, x1, seed, z0=1.05):
    """Clay above, with a painted band: triangles, and dots of white."""
    k.skin(x0, x1, z0, 2.98, 0.014, MUD, 8, 14, 0.012, seed)
    n = max(1, round((x1 - x0) / 0.25))
    w = (x1 - x0) / n
    for i in range(n):
        x = x0 + w * (i + 0.5)
        s = 1 if (i + seed) % 2 else -1
        k.poly([(x - w * 0.42, -0.0335, 1.62 - 0.09 * s), (x + w * 0.42, -0.0335, 1.62 - 0.09 * s), (x, -0.0335, 1.62 + 0.09 * s)][::s], RED if s > 0 else BURNT)
        k.disc((x + w * 0.5 * (0.98 if i < n - 1 else 0.8), -0.032, 1.62), (0, -1, 0), 0.017, 0.006, BONE, 9)
    for z in (1.48, 1.76):
        k.box((x0, -0.034, z - 0.012), (x1, -0.02, z + 0.012), RED, 0.004)


@kit
def TR_I_Wall_A():
    k = K("TR_I_Wall_A")
    lath(k, -0.5, 0.5, 0, 1.08, seed=1)
    daub(k, -0.5, 0.5, 2)
    k.done()


@kit
def TR_I_Wall_B():
    """A post in it, and a mat laced over the cane."""
    k = K("TR_I_Wall_B")
    lath(k, -0.5, 0.5, 0, 1.08, seed=2)
    daub(k, -0.5, 0.5, 5)
    D.carved(k, 0.0, -0.02, 0, 2.98, 0.072, 5, bands=("ring", "zig", "groove", "diamond"), seg=16)
    k.box((-0.45, -0.082, 0.22), (-0.11, -0.074, 0.94), MAT, 0.002, ry(1.5), (-0.28, 0, 0.6))
    k.done()


@kit
def TR_I_Window():
    """The same opening from inside: a cane grid, a mat rolled up over it, a sill with things on it."""
    k = K("TR_I_Window")
    lath(k, -0.5, 0.5, 0, 0.98, seed=3)
    k.skin(-0.5, 0.5, 2.05, 2.98, 0.014, MUD, 8, 5, 0.012, 9)
    for s in (-1, 1):
        k.skin(*sorted((s * 0.36, s * 0.5)), 0.98, 2.05, 0.014, MUD, 2, 8, 0.01, 3 + s)
        k.pole((s * 0.36, -0.04, 0.98), (s * 0.36, -0.04, 2.08), 0.035, LOG, 9)
    k.box((-0.36, -0.006, 1.0), (0.36, 0, 2.05), GLASS, 0)
    for i in range(5):
        k.pole((-0.24 + i * 0.12, -0.025, 1.0), (-0.24 + i * 0.12, -0.025, 2.05), 0.013, CANE, 6)
    for z in (1.35, 1.7):
        k.pole((-0.36, -0.045, z), (0.36, -0.045, z), 0.013, CANE, 6)
    k.pole((-0.44, -0.10, 2.04), (0.44, -0.10, 2.05), 0.062, MAT, 14)
    for x in (-0.25, 0.27):
        k.tie((x, -0.10, 2.045), (1, 0, 0), 0.066, 3)
    shelf(k, 1.0, -0.2, LOG, 0.05, split=False)
    bowl(k, (-0.22, -0.11, 1.0))
    jar(k, (0.2, -0.1, 1.0), 0.3)
    k.done()


@kit
def TR_I_Door():
    """Two carved posts and a lintel with teeth."""
    k = K("TR_I_Door")
    for s in (-1, 1):
        D.carved(k, s * 0.46, -0.05, 0, 2.25, 0.055, 7 + s, bands=("ring", "zig", "ring", "diamond"), seg=16)
    k.skin(-0.5, 0.5, 2.3, 2.98, 0.014, MUD, 8, 5, 0.012, 4)
    k.box((-0.5, -0.12, 2.2), (0.5, 0, 2.34), LOG, 0.02)
    for i in range(11):
        k.blade((-0.4 + i * 0.08, -0.1, 2.21), (0, -0.1, -1), 0.13 + 0.03 * (i % 3), 0.022, BONE if i % 2 else REED, 0.0, 3)
    D.mask(k, (0, -0.10, 2.53), 0.26, 0.42, 0.09, 12, fierce=0.4)
    k.done()


@kit
def TR_I_Corner():
    k = K("TR_I_Corner")
    lath(k, 0.0, IN, 0, 1.08, seed=4)
    daub(k, 0.0, IN, 7)

    def side():
        lath(k, -IN, 0, 0, 1.08, seed=5)
        daub(k, -IN, 0, 8)
    k.place(side, 90)
    k.pole((0.05, -0.05, 0), (0.05, -0.05, 2.98), 0.062, LOG, 10, 0.008)
    for z in (0.5, 1.5, 2.5):
        k.tie((0.05, -0.05, z), (0, 0, 1), 0.065, 5)
    k.done()


@kit
def TR_I_Shelf_Pots():
    k = K("TR_I_Shelf_Pots")
    r = k.r
    for x in (-0.45, 0.45):
        k.pole((x, -0.31, 0), (x, -0.31, 1.98), 0.024, BARK, 8, 0.006)
    for z in (0.32, 0.86, 1.36, 1.84):
        shelf(k, z, -0.34, WOOD, 0.028)
        for x in (-0.45, 0.45):
            k.tie((x, -0.31, z - 0.03), (0, 0, 1), 0.027, 3)
    jar(k, (-0.26, -0.18, 0.32), 0.78, CLAY)
    jar(k, (0.13, -0.18, 0.32), 0.7, MUD)
    basket(k, (-0.28, -0.17, 0.86), 0.145, 0.2)
    for i in range(9):
        k.lump((-0.28 + r.uniform(-0.08, 0.08), -0.17 + r.uniform(-0.08, 0.08), 1.05), (0.033, 0.033, 0.03), (RED, LEAF, OCHRE)[i % 3], 0.1, i, 2)
    for i in range(4):
        bowl(k, (0.02, -0.18, 0.86 + i * 0.026), 1.25)
    jar(k, (0.29, -0.17, 0.86), 0.6)
    for i, x in enumerate((-0.33, -0.14, 0.04)):
        k.turned((x, -0.17, 1.36), [(0.05, 0), (0.08, 0.06), (0.075, 0.14), (0.045, 0.19), (0.05, 0.22), (0.035, 0.22)], (CLAY, BONE, MUD)[i], 14)
        k.disc((x, -0.17, 1.585), (0, 0, 1), 0.05, 0.014, MAT, 12)
    k.skull((0.3, -0.17, 1.36), 1.25)
    basket(k, (-0.2, -0.17, 1.84), 0.16, 0.17)
    basket(k, (0.24, -0.17, 1.84), 0.13, 0.25)
    k.done()


@kit
def TR_I_Shelf_Cloth():
    """Rolled mats, folded weavings, a drum, bundles of arrows: what one owns."""
    k = K("TR_I_Shelf_Cloth")
    r = k.r
    for x in (-0.45, 0.45):
        k.pole((x, -0.30, 0), (x, -0.30, 1.6), 0.026, LOG, 8, 0.006)
    for z in (0.28, 0.82, 1.34):
        shelf(k, z, -0.33, LOG, 0.03)
    for i in range(5):
        x, z = (-0.34 + 0.15 * i, 0.35) if i < 3 else (-0.26 + 0.15 * (i - 3), 0.48)
        k.pole((x, -0.33, z), (x, -0.02, z), 0.068, (MAT, HIDE, REED, CLOTH, MAT)[i], 12)
        k.tie((x, -0.27, z), (0, 1, 0), 0.07, 2)
    k.turned((0.24, -0.17, 0.28), [(0.1, 0), (0.13, 0.03), (0.115, 0.17), (0.13, 0.33), (0.135, 0.35), (0.12, 0.355)], LOG, 18)
    k.disc((0.24, -0.17, 0.635), (0, 0, 1), 0.132, 0.012, HIDE, 18)
    for i in range(12):
        t = TAU * i / 12
        k.tube([(0.24 + math.cos(t) * 0.135, -0.17 + math.sin(t) * 0.135, 0.62), (0.24 + math.cos(t + 0.26) * 0.12, -0.17 + math.sin(t + 0.26) * 0.12, 0.33)], 0.004, ROPE, 4)
    for i, what in enumerate((RED, CLOTH, LINEN, FADED, HIDE)):
        d = r.uniform(0, 0.02)
        k.box((-0.43 + d, -0.31, 0.82 + i * 0.045), (-0.08 - d, -0.04, 0.861 + i * 0.045), what, 0.018, rz(r.uniform(-3, 3)), (-0.25, -0.17, 1))
    for i in range(8):
        k.pole((0.08 + i * 0.014, -0.31 + (i % 3) * 0.02, 0.84), (0.13 + i * 0.026, -0.12 + (i % 2) * 0.03, 1.27), 0.006, CANE, 5)
    basket(k, (0.33, -0.17, 0.82), 0.11, 0.3)
    k.skull((-0.28, -0.17, 1.34), 1.3)
    D.mask(k, (0.06, -0.14, 1.60), 0.3, 0.48, 0.1, 23, fierce=0.8)
    bowl(k, (0.33, -0.17, 1.34), 1.3, BONE)
    k.done()


@kit
def TR_I_Skin():
    """A painted hide stretched on the wall."""
    k = K("TR_I_Skin")
    out = [((0.33 + 0.07 * math.sin(t * 4 + 0.6) + 0.02 * math.sin(t * 9)) * math.cos(t), (0.62 + 0.1 * math.sin(t * 4 + 0.6)) * math.sin(t)) for t in [TAU * i / 36 for i in range(36)]]

    def pt(i, j):
        x, z = out[i % 36]
        f = max(0.03, j / 8)
        return Vector((x * f, -0.075 - 0.012 * math.sin(x * f * 13 + z * f * 8), 1.55 + z * f))
    k.grid(lambda i, j: pt(i, 8 - j), 36, 8, lambda i, j: HIDE if j < 1 or 2 < j < 5 else CLOTH if j < 3 else RED if (i // 3) % 2 else HIDE, True)
    for i in range(0, 36, 3):
        x, z = out[i]
        k.disc((x * 0.95, -0.085, 1.55 + z * 0.95), (0, -1, 0), 0.012, 0.012, BONE, 7)
        k.pole((x * 0.95, -0.08, 1.55 + z * 0.95), (x * 1.1, -0.045, 1.55 + z * 1.07), 0.004, ROPE, 4)
    for i in range(8):
        k.blade((-0.2 + i * 0.055, -0.08, 0.9), (0, -0.12, -1), 0.24 + 0.05 * (i % 3), 0.035, (REED, RED, BONE)[i % 3], 0.0, 3)
    k.done()


@kit
def TR_I_Store():
    """At the foot of the wall: a covered jar, sacks of grain, firewood."""
    k = K("TR_I_Store")
    D.sack(k, (-0.3, -0.19, 0), (0.17, 0.15, 0.4), CLOTH, 3)
    D.sack(k, (-0.02, -0.2, 0), (0.15, 0.14, 0.32), LINEN, 8)
    jar(k, (0.29, -0.18, 0), 0.88)
    k.disc((0.29, -0.18, 0.452), (0.05, 0, 1), 0.12, 0.016, WOOD, 14)
    k.lump((0.29, -0.18, 0.475), (0.045, 0.045, 0.03), STONE, 0.3, 2, 2)
    k.done()


@kit
def TR_I_Beam():
    k = K("TR_I_Beam")
    k.pole((-0.5, 0, 2.78), (0.5, 0, 2.78), 0.075, LOG, 12)
    for x in (-0.24, 0.27):
        k.pole((x, -0.42, 2.875), (x, 0.42, 2.875), 0.028, BARK, 7, 0.008)
        k.tie((x, 0, 2.79), (1, 0, 0), 0.078, 4)
    k.done()


@kit
def TR_I_Beam_End():
    k = K("TR_I_Beam_End")
    k.pole((0, 0, 2.78), (0, -IN, 2.78), 0.075, LOG, 12)
    k.pole((0, -0.02, 2.33), (0, -0.3, 2.72), 0.04, BARK, 9)
    k.tie((0, -0.27, 2.75), (0, 1, 0), 0.08, 5)
    k.done()


@kit
def TR_I_Hung_Herbs():
    k = K("TR_I_Hung_Herbs")
    for i, x in enumerate((-0.33, -0.12, 0.1, 0.32)):
        k.pole((x, 0, 2.72), (x, 0, 2.6), 0.005, ROPE, 4)
        bundle(k, (x, 0, 2.62), 0.42 - 0.05 * (i % 2), ((LEAF, REED), (LEAF, LEAF, RED), (REED, BONE), (LEAF, OCHRE))[i], i)
    k.done()


@kit
def TR_I_Hung_Lamp():
    """A clay saucer of oil on three cords. Its flame is a small one."""
    k = K("TR_I_Hung_Lamp")
    for i in range(3):
        t = TAU * i / 3
        k.tube([(0, 0, 2.72), (math.cos(t) * 0.1, math.sin(t) * 0.1, 2.33)], 0.004, ROPE, 4)
    k.turned((0, 0, 2.27), [(0.03, 0), (0.09, 0.025), (0.115, 0.065), (0.105, 0.065), (0.07, 0.035), (0.01, 0.03)], CLAY, 16)
    k.lump((0.05, 0, 2.345), (0.009, 0.009, 0.018), WARM, 0, 0, 1)
    for i in range(3):
        k.turned((0, 0, 2.23 - i * 0.03), [(0.012, 0), (0.016, 0.012), (0.01, 0.024)], (BONE, RED, BONE)[i], 8)
    k.done()


@kit
def TR_I_Hung_Meat():
    k = K("TR_I_Hung_Meat")
    r = k.r
    for i in range(5):
        x = -0.38 + i * 0.19
        long = r.uniform(0.28, 0.42)
        k.pole((x, 0, 2.72), (x, 0, 2.62), 0.004, ROPE, 4)
        k.turned((x, 0, 2.62 - long), [(0.012, 0), (0.05, long * 0.18), (0.062, long * 0.4), (0.035, long * 0.75), (0.014, long * 0.95), (0.012, long)], (HIDE, RED, BURNT, HIDE, BONE)[i], 10)
        k.tie((x, 0, 2.6), (0, 0, 1), 0.02, 2)
    k.done()


def weave(k, w, d, field, bands, fringe=ROPE, z=0.006, seed=0):
    """A woven rug: its field, borders laid as bands from the edge inwards, an end of knotted cords, never quite flat."""
    n = lambda x, y: 0.006 * math.sin(x * 2.3 + seed) * math.cos(y * 3.1 + seed)  # noqa: E731
    cuts, at = [0.0], 0.0
    for wide, _ in bands:
        at += wide
        cuts.append(at)

    def ring(a, b, what):
        for x0, x1, y0, y1 in ((-w / 2 + a, w / 2 - a, -d / 2 + a, -d / 2 + b), (-w / 2 + a, w / 2 - a, d / 2 - b, d / 2 - a), (-w / 2 + a, -w / 2 + b, -d / 2 + b, d / 2 - b), (w / 2 - b, w / 2 - a, -d / 2 + b, d / 2 - b)):
            nx, ny = max(1, round((x1 - x0) / 0.14)), max(1, round((y1 - y0) / 0.14))
            k.grid(lambda i, j: Vector((x0 + (x1 - x0) * i / nx, y0 + (y1 - y0) * j / ny, z + n(x0 + (x1 - x0) * i / nx, y0 + (y1 - y0) * j / ny) + 0.007)), nx, ny, what)
    for (_, what), a, b in zip(bands, cuts, cuts[1:]):
        ring(a, b, what)
    x0, y0 = w / 2 - at, d / 2 - at
    nx, ny = max(2, round(2 * x0 / 0.14)), max(2, round(2 * y0 / 0.14))
    k.grid(lambda i, j: Vector((-x0 + 2 * x0 * i / nx, -y0 + 2 * y0 * j / ny, z + n(-x0 + 2 * x0 * i / nx, -y0 + 2 * y0 * j / ny) + 0.007)), nx, ny, field)
    r = random.Random(seed)
    if fringe:
        for s in (-1, 1):
            m = int(d / 0.035)
            for i in range(m):
                y = -d / 2 + d * (i + 0.5) / m
                k.tube([(s * w / 2, y, z + 0.008), (s * (w / 2 + 0.05), y + r.uniform(-0.01, 0.01), 0.006), (s * (w / 2 + r.uniform(0.07, 0.1)), y + r.uniform(-0.02, 0.02), 0.004)], 0.004, fringe, 3)


@kit
def TR_I_G_Rug_Woven():
    k = K("TR_I_G_Rug_Woven")
    weave(k, 2.7, 1.7, CLOTH, ((0.09, RED), (0.05, BURNT), (0.13, MAT), (0.03, RED)), seed=2)
    for i in range(5):  # a row of lozenges down its middle
        x = -0.88 + i * 0.44
        for s, what in ((0.19, RED), (0.12, LINEN), (0.055, BURNT)):
            k.poly([(x - s, 0, 0.022 + (0.19 - s) * 0.02), (x, -s * 1.5, 0.022 + (0.19 - s) * 0.02), (x + s, 0, 0.022 + (0.19 - s) * 0.02), (x, s * 1.5, 0.022 + (0.19 - s) * 0.02)], what)
    k.done()


@kit
def TR_I_G_Rug_Hide():
    """A big cat's hide and two of deer, hair up."""
    k = K("TR_I_G_Rug_Hide")
    r = k.r
    for n, (cx, cy, turn, long, wide, what) in enumerate(((0, 0, 8, 0.85, 0.52, HIDE), (-0.55, 0.32, 100, 0.5, 0.36, CLOTH), (0.6, -0.25, 60, 0.55, 0.36, MAT))):
        m, o = rz(turn), Vector((cx, cy, 0.008 + 0.007 * (2 - n) if n else 0.024))

        def pt(i, j):
            t, f = TAU * i / 40, max(0.02, j / 6)
            leg = 0.24 * max(0.0, math.cos(2 * t) ** 2 - 0.2) * (1 if abs(math.sin(2 * t)) > 0.1 else 0.7)
            q = 1 + 0.35 * abs(math.sin(2 * t)) ** 3 - 0.15 * leg + 0.03 * math.sin(t * 11 + n)
            return o + m @ Vector((math.cos(t) * long * q * f, math.sin(t) * wide * q * f, 0.004 * math.sin(math.cos(t) * f * 9 + n)))
        k.grid(lambda i, j: pt(i, 6 - j), 40, 6, what, True)
        for _ in range(150):  # its hair along the edge and here and there
            t = r.uniform(0, 40)
            f = r.uniform(4.2, 6)
            a = pt(t, f)
            w = m @ Vector((-1, r.uniform(-0.4, 0.4), 0.22))
            k.blade(a, w, r.uniform(0.05, 0.09), 0.012, what, 0.3, 2)
    k.done()


@kit
def TR_I_G_Mat():
    k = K("TR_I_G_Mat")
    k.box((-0.44, -0.3, 0), (0.44, 0.3, 0.012), MAT, 0.004)
    for s in (-1, 1):
        k.box((-0.45, s * 0.3 - 0.02, 0), (0.45, s * 0.3 + 0.02, 0.016), CLOTH, 0.005)
    k.done()


@kit
def TR_I_G_Straw():
    """Trodden straw, a bone, a chip of pot."""
    k = K("TR_I_G_Straw")
    r = k.r
    for i in range(60):
        t, d = r.uniform(0, TAU), abs(r.gauss(0, 0.24))
        k.blade((math.cos(t) * d, math.sin(t) * d, 0.006), (r.uniform(-1, 1), r.uniform(-1, 1), 0.03), r.uniform(0.08, 0.22), 0.007, REED, 0.02, 2)
    k.pole((0.2, 0.1, 0.012), (0.31, 0.17, 0.012), 0.009, BONE, 6)
    D.stone(k, (-0.22, -0.16, 0.008), 0.025, 4, CLAY)
    k.done()


# ================================================================ pirates
def boards(k, x0, x1, z0, z1, seed, sheets=(WOOD, WOOD, PEEL), y=0.03):
    """Upright boards of whatever there was, gaps between them."""
    r = random.Random(seed)
    n = max(1, round((x1 - x0) / 0.18))
    w = (x1 - x0) / n
    k.box((x0, -0.008, z0), (x1, 0, z1), RUBBER, 0)
    for i in range(n):
        top = z1 - r.uniform(0, 0.05)
        k.box((x0 + w * i + 0.003, -y - r.uniform(-0.004, 0.006), z0 + r.uniform(0, 0.03)), (x0 + w * (i + 1) - 0.003, -0.008, top), r.choice(sheets), 0.004, ry(r.uniform(-0.3, 0.3)), (x0 + w * (i + 0.5), 0, 1))
        k.bolts([(x0 + w * (i + 0.5) + r.uniform(-0.03, 0.03), -y - 0.004, z) for z in (z0 + 0.12, (z0 + z1) / 2, top - 0.1)], rad=0.006, sheet=RUST)


@kit
def PR_I_Wall_A():
    """Boards below, tin above, a rail of angle iron between, a cable running."""
    k = K("PR_I_Wall_A")
    boards(k, -0.5, 0.5, 0, 1.3, 3)
    sheet(k, -0.5, 0.5, 1.3, 2.95, 0.012, ZINC)
    k.box((-0.5, -0.055, 1.27), (0.5, 0, 1.33), RUST, 0.006)
    k.bolts([(-0.4 + 0.2 * i, -0.055, 1.3) for i in range(5)], rad=0.01)
    k.box((-0.5, -0.06, 0.0), (0.5, 0, 0.1), PEEL, 0.006)
    k.tube([(-0.5, -0.045, 2.5), (-0.2, -0.05, 2.47), (0.15, -0.05, 2.48), (0.5, -0.045, 2.5)], 0.011, RUBBER, 6)
    k.done()


@kit
def PR_I_Wall_B():
    """Container side, patched and painted over; padding stuffed into a gap."""
    k = K("PR_I_Wall_B")
    for i in range(5):
        x = -0.5 + i * 0.2
        k.plate([(x, -0.008, 0), (x + 0.05, -0.008, 0), (x + 0.05, -0.008, 2.95), (x, -0.008, 2.95)], 0.012, OCHRE)
        k.plate([(x + 0.05, -0.008, 0), (x + 0.075, -0.04, 0), (x + 0.075, -0.04, 2.95), (x + 0.05, -0.008, 2.95)], 0.012, OCHRE)
        k.plate([(x + 0.075, -0.04, 0), (x + 0.175, -0.04, 0), (x + 0.175, -0.04, 2.95), (x + 0.075, -0.04, 2.95)], 0.012, OCHRE)
        k.plate([(x + 0.175, -0.04, 0), (x + 0.2, -0.008, 0), (x + 0.2, -0.008, 2.95), (x + 0.175, -0.04, 2.95)], 0.012, OCHRE)
    D.scraps(k, 5, (-0.46, 0.46, 0.25, 2.6), 0.055, 5)
    for i in range(7):
        k.lump((-0.3 + 0.03 * i, -0.05, 1.98 + 0.05 * math.sin(i * 2)), (0.05, 0.03, 0.045), LINEN, 0.5, i, 2)
    k.tube([(-0.5, -0.06, 2.5), (0, -0.065, 2.46), (0.5, -0.06, 2.5)], 0.011, RUBBER, 6)
    k.done()


@kit
def PR_I_Window():
    k = K("PR_I_Window")
    boards(k, -0.5, 0.5, 0, 1.05, 7)
    sheet(k, -0.5, 0.5, 2.05, 2.95, 0.012, IRON)
    for s in (-1, 1):
        k.box((min(s * 0.36, s * 0.5), -0.05, 1.05), (max(s * 0.36, s * 0.5), 0, 2.05), RUST, 0.005)
    D.pane(k, -0.36, 0.36, 1.05, 2.05, -0.01, 2, 2, RUST, 0.03, 2)
    D.surround(k, -0.36, 0.36, 1.05, 2.05, 0.05, 0.0, 0.07, WOOD, 0.006)
    D.rag(k, -0.4, 0.05, 1.05, 2.16, -0.10, TARP, 5, 3, 0.03, 1)
    k.tube([(-0.47, -0.10, 2.17), (0.47, -0.10, 2.15)], 0.008, GREY, 6)
    k.box((-0.45, -0.17, 1.0), (0.45, 0, 1.035), PEEL, 0.006)
    D.bottle(k, (0.2, -0.1, 1.035))
    tin(k, (0.32, -0.09, 1.035), what=RUST)
    k.done()


@kit
def PR_I_Door():
    k = K("PR_I_Door")
    for s in (-1, 1):
        k.box((s * 0.46 - 0.045, -0.08, 0), (s * 0.46 + 0.045, 0, 2.95), RUST, 0.008)
        k.bolts([(s * 0.46, -0.08, 0.2 + 0.45 * i) for i in range(6)], rad=0.012)
    sheet(k, -0.42, 0.42, 2.25, 2.95, 0.012, IRON)
    k.box((-0.5, -0.1, 2.18), (0.5, 0, 2.27), GREY, 0.01)
    D.chain(k, (-0.4, -0.1, 2.2), (0.4, -0.1, 2.2), 0.1)
    k.skull((0, -0.11, 2.36), 1.5)
    k.done()


@kit
def PR_I_Corner():
    k = K("PR_I_Corner")
    boards(k, 0.0, IN, 0, 1.3, 11)
    sheet(k, 0.0, IN, 1.3, 2.95, 0.012, ZINC)

    def side():
        boards(k, -IN, 0, 0, 1.3, 12)
        sheet(k, -IN, 0, 1.3, 2.95, 0.012, IRON)
    k.place(side, 90)
    k.pole((0.075, -0.075, 0), (0.075, -0.075, 2.95), 0.04, GREY, 12)
    for z in (0.3, 1.3, 2.5):
        k.disc((0.075, -0.075, z), (0, 0, 1), 0.055, 0.06, RUST, 12)
        k.box((0.0, -0.09, z - 0.02), (0.08, -0.06, z + 0.02), RUST, 0.004)
    k.done()


@kit
def PR_I_Shelf_Tins():
    """Angle iron and planks: tins, bottles, a can of fuel, somebody's helmet of a skull."""
    k = K("PR_I_Shelf_Tins")
    r = k.r
    for x in (-0.46, 0.46):
        for y in (-0.33, -0.04):
            k.box((x - 0.014, y - 0.014, 0), (x + 0.014, y + 0.014, 1.95), RUST, 0.003)
    for z in (0.22, 0.72, 1.2, 1.66):
        shelf(k, z, -0.34, (WOOD, PEEL)[int(z * 10) % 2], 0.024)
        k.bolts([(x, -0.348, z - 0.012) for x in (-0.46, 0.46)], rad=0.008)
    D.can(k, (-0.28, -0.18, 0.22), GREEN, 85, 0.8)
    D.crate(k, (0.18, -0.18, 0.22), (0.46, 0.26, 0.3), 1, PEEL)
    for i in range(9):
        x = -0.4 + 0.095 * i
        tin(k, (x, -0.24 + r.uniform(-0.02, 0.02), 0.72), 0.042, 0.115, (ZINC, RUST, ZINC)[i % 3], (RED, None, FADED, OCHRE, None)[i % 5])
        if i % 2 == 0:
            tin(k, (x + 0.03, -0.12, 0.72), 0.045, 0.14, ZINC, (GREEN, OCHRE)[i // 2 % 2])
        if 1 < i < 6:
            tin(k, (x + 0.045, -0.23, 0.836), 0.042, 0.115, (RUST, ZINC)[i % 2], (OCHRE, RED, None)[i % 3])
    for i in range(7):
        D.bottle(k, (-0.4 + 0.085 * i + r.uniform(-0.01, 0.01), -0.2 + r.uniform(-0.07, 0.06), 1.2), r.uniform(0.85, 1.15), (GREEN, GLASS, HIDE)[i % 3])
    k.box((0.2, -0.3, 1.2), (0.42, -0.08, 1.34), GREY, 0.01)
    for i in range(3):
        k.disc((0.25 + 0.06 * i, -0.302, 1.29), (0, -1, 0), 0.02, 0.012, RUBBER, 10)
    k.tube([(0.22, -0.2, 1.34), (0.2, -0.2, 1.5), (0.17, -0.2, 1.62)], 0.004, GREY, 4)
    k.skull((-0.3, -0.18, 1.66), 1.3)
    D.crate(k, (0.05, -0.18, 1.66), (0.3, 0.24, 0.17), -5)
    k.tyre((0.34, -0.17, 1.71), (0, 0, 1), 0.15, 0.05)
    k.done()


@kit
def PR_I_Shelf_Parts():
    """Boxes of parts, coils of wire, a vice, tools on nails."""
    k = K("PR_I_Shelf_Parts")
    r = k.r
    for x in (-0.46, 0.46):
        for y in (-0.33, -0.04):
            k.box((x - 0.014, y - 0.014, 0), (x + 0.014, y + 0.014, 1.02), GREY, 0.003)
    for z in (0.3, 1.0):
        k.box((-0.48, -0.35, z - 0.03), (0.48, 0, z), ZINC if z < 1 else WOOD, 0.006)
    for i in range(3):
        x = -0.32 + 0.31 * i
        D.crate(k, (x, -0.18, 0.3), (0.27, 0.28, 0.2), r.uniform(-3, 3), (PEEL, WOOD, PEEL)[i], 2)
        for j in range(6):
            k.disc((x + r.uniform(-0.09, 0.09), -0.18 + r.uniform(-0.09, 0.09), 0.515), (r.uniform(-1, 1), r.uniform(-1, 1), 0.8), r.uniform(0.02, 0.045), 0.02, (RUST, GREY, ZINC)[j % 3], 10)
    for i in range(2):
        for j in range(4):
            k.tube([(-0.24 + 0.4 * i + math.cos(t) * 0.11, -0.18 + math.sin(t) * 0.11, 0.02 + 0.022 * j) for t in [TAU * n / 20 for n in range(21)]], 0.012, (RUBBER, RUST)[i], 6)
    k.box((-0.38, -0.3, 1.0), (-0.24, -0.1, 1.05), GREY, 0.008)
    k.box((-0.37, -0.22, 1.05), (-0.25, -0.18, 1.13), RUST, 0.008)
    k.box((-0.37, -0.29, 1.05), (-0.25, -0.25, 1.13), RUST, 0.008)
    k.tube([(-0.31, -0.33, 1.08), (-0.31, -0.16, 1.08)], 0.011, GREY, 8)
    k.turned((0.02, -0.18, 1.0), [(0.08, 0), (0.09, 0.02), (0.09, 0.16), (0.05, 0.19), (0.05, 0.24), (0.03, 0.24)], RUST, 14)
    tin(k, (0.22, -0.2, 1.0), 0.05, 0.12, RUST)
    tin(k, (0.36, -0.16, 1.0), 0.06, 0.09, ZINC, OCHRE)
    k.box((-0.47, -0.03, 1.28), (0.47, 0, 1.98), PEEL, 0.004)
    for i in range(7):  # spanners, a saw, a hammer
        x, long = -0.39 + 0.105 * i, 0.22 + 0.05 * (i % 3)
        k.box((x - 0.011, -0.048, 1.86 - long), (x + 0.011, -0.036, 1.86), (GREY, RUST)[i % 2], 0.004)
        for z in (1.86, 1.86 - long):
            k.disc((x, -0.043, z), (0, -1, 0), 0.024, 0.014, (GREY, RUST)[i % 2], 6)
    k.pole((0.38, -0.05, 1.42), (0.38, -0.05, 1.86), 0.014, WOOD, 8)
    k.box((0.31, -0.075, 1.83), (0.45, -0.025, 1.885), GREY, 0.008)
    k.done()


@kit
def PR_I_Rack():
    """What they fight with: clubs with nails, machetes, an axe, a spear made of a leaf spring."""
    k = K("PR_I_Rack")
    for z in (0.55, 1.55):
        k.box((-0.46, -0.09, z - 0.03), (0.46, 0, z + 0.03), WOOD, 0.006)
        for i in range(6):
            k.tube([(-0.39 + 0.155 * i - 0.035, -0.09, z), (-0.39 + 0.155 * i - 0.035, -0.17, z), (-0.39 + 0.155 * i - 0.035, -0.18, z + 0.04)], 0.007, RUST, 5)
    for i in range(6):
        x = -0.39 + 0.155 * i
        y = -0.12
        if i in (0, 4):  # a club
            k.pole((x, y, 0.35), (x, y, 1.0), 0.02, WOOD, 9)
            k.pole((x, y, 1.0), (x, y, 1.42), 0.038, WOOD, 10)
            for j in range(14):
                t = j * 2.4
                k.tube([(x, y, 1.08 + 0.024 * j), (x + math.cos(t) * 0.075, y + math.sin(t) * 0.075, 1.09 + 0.024 * j)], 0.003, GREY, 4)
        elif i in (1, 5):  # a machete
            k.plate([(x - 0.012, y, 0.62), (x + 0.018, y, 0.62), (x + 0.045, y, 1.1), (x + 0.02, y, 1.2), (x - 0.014, y, 1.12)][::-1], 0.006, GREY)
            k.box((x - 0.014, y - 0.013, 0.46), (x + 0.018, y + 0.013, 0.63), RUBBER, 0.006)
            k.tie((x, y, 0.55), (0, 0, 1), 0.02, 5, CLOTH)
        elif i == 2:  # an axe
            k.pole((x, y, 0.3), (x + 0.01, y, 1.35), 0.017, WOOD, 9)
            k.plate([(x - 0.02, y, 1.2), (x + 0.03, y, 1.2), (x + 0.15, y, 1.14), (x + 0.16, y, 1.36), (x + 0.03, y, 1.32), (x - 0.02, y, 1.32)][::-1], 0.02, RUST)
        else:  # a spear
            k.pole((x, y, 0.05), (x, y, 1.72), 0.014, GREY, 9)
            k.plate([(x - 0.022, y, 1.7), (x + 0.022, y, 1.7), (x + 0.035, y, 1.82), (x, y, 2.04), (x - 0.035, y, 1.82)][::-1], 0.008, GREY)
            k.tie((x, y, 1.68), (0, 0, 1), 0.018, 6, FADED)
    k.done()


@kit
def PR_I_Flag():
    """A torn cloth nailed up, a skull painted on it."""
    k = K("PR_I_Flag")
    D.rag(k, -0.44, 0.44, 0.75, 2.25, -0.075, RUBBER, 4, 5, 0.025, 3)
    c = (0.0, 1.68)
    k.disc((c[0], -0.115, c[1]), (0, -1, 0), 0.17, 0.012, LINEN, 26)
    k.box((-0.09, -0.121, c[1] - 0.25), (0.09, -0.109, c[1] - 0.12), LINEN, 0.004)
    for x in (-0.065, 0.065):
        k.disc((x, -0.123, c[1] - 0.02), (0, -1, 0), 0.043, 0.008, RUBBER, 14)
    for i in range(4):
        k.box((-0.068 + 0.04 * i, -0.125, c[1] - 0.245), (-0.054 + 0.04 * i, -0.118, c[1] - 0.17), RUBBER, 0)
    k.poly([(-0.02, -0.124, c[1] - 0.11), (0.02, -0.124, c[1] - 0.11), (0, -0.124, c[1] - 0.06)], RUBBER)
    for t in (38, -38):
        k.box((-0.3, -0.116, c[1] - 0.33), (0.3, -0.106, c[1] - 0.29), LINEN, 0.01, ry(t), (0, 0, c[1] - 0.31))
    k.bolts([(-0.41 + 0.205 * i, -0.08, 2.235) for i in range(5)], rad=0.014, sheet=RUST)
    k.done()


@kit
def PR_I_Plans():
    """Maps and lists, thread from pin to pin."""
    k = K("PR_I_Plans")
    k.box((-0.46, -0.045, 1.0), (0.46, -0.02, 2.0), PEEL, 0.006)
    for i, (x, z, w, h, t) in enumerate(((-0.18, 1.62, 0.46, 0.34, 2), (0.25, 1.72, 0.24, 0.32, -4), (0.22, 1.34, 0.32, 0.24, 3), (-0.28, 1.22, 0.2, 0.27, -6), (0.0, 1.18, 0.15, 0.2, 9))):
        paper(k, x, z, w, h, 0.05 + 0.003 * i, t, (LINEN, CLOTH, LINEN)[i % 3], i)
    for a, b in (((-0.3, 1.7), (0.22, 1.8)), ((0.22, 1.8), (0.16, 1.32)), ((0.16, 1.32), (-0.26, 1.28))):
        k.tube([(a[0], -0.075, a[1]), (b[0], -0.075, b[1])], 0.0025, RED, 4)
    k.plate([(-0.02, -0.09, 1.5), (0.02, -0.09, 1.5), (0.0, -0.06, 1.36)], 0.006, GREY)  # held by a knife
    k.pole((0, -0.09, 1.5), (0, -0.13, 1.62), 0.014, RUBBER, 8)
    k.done()


@kit
def PR_I_Boxes():
    k = K("PR_I_Boxes")
    D.crate(k, (-0.2, -0.19, 0), (0.5, 0.3, 0.34), 1, WOOD)
    k.box((-0.4, -0.33, 0.345), (-0.05, -0.08, 0.53), GREEN, 0.008, rz(3), (-0.2, -0.2, 0.4))
    k.box((-0.41, -0.34, 0.5), (-0.04, -0.07, 0.535), GREEN, 0.006, rz(3), (-0.2, -0.2, 0.4))
    k.bolts([(-0.33, -0.345, 0.49), (-0.12, -0.335, 0.49)], rad=0.014, sheet=RUST)
    D.drum(k, (0.27, -0.2, 0), OCHRE, None, 0.165, 0.5, 3)
    D.bottle(k, (0.24, -0.2, 0.5), 1.1)
    D.bottle(k, (0.33, -0.16, 0.5), 0.9, GLASS)
    k.done()


@kit
def PR_I_Beam():
    """Two angles back to back, a cable tied along them."""
    k = K("PR_I_Beam")
    k.box((-0.5, -0.05, 2.80), (0.5, 0.05, 2.815), RUST, 0.003)
    k.box((-0.5, -0.05, 2.68), (0.5, 0.05, 2.695), RUST, 0.003)
    k.box((-0.5, -0.008, 2.69), (0.5, 0.008, 2.805), RUST, 0)
    k.bolts([(-0.4 + 0.2 * i, -0.008, 2.75) for i in range(5)], rad=0.012)
    k.tube([(-0.5, -0.07, 2.66), (-0.25, -0.07, 2.62), (0, -0.07, 2.665), (0.25, -0.07, 2.61), (0.5, -0.07, 2.66)], 0.011, RUBBER, 6)
    k.tie((0, -0.03, 2.69), (1, 0, 0), 0.05, 3, GREY)
    k.done()


@kit
def PR_I_Beam_End():
    k = K("PR_I_Beam_End")
    k.box((-0.05, -IN, 2.80), (0.05, 0, 2.815), RUST, 0.003)
    k.box((-0.05, -IN, 2.68), (0.05, 0, 2.695), RUST, 0.003)
    k.box((-0.008, -IN, 2.69), (0.008, 0, 2.805), RUST, 0)
    k.box((-0.1, -0.02, 2.5), (0.1, 0, 2.86), GREY, 0.005)
    k.plate([(-0.008, 0, 2.5), (-0.008, 0, 2.68), (-0.008, -0.18, 2.68)], 0.014, GREY)
    k.bolts([(x, -0.02, z) for x in (-0.07, 0.07) for z in (2.55, 2.81)], rad=0.014, sheet=RUST)
    k.done()


@kit
def PR_I_Hung_Lamp():
    k = K("PR_I_Hung_Lamp")
    k.tube([(0, 0, 2.69), (0.01, 0, 2.55), (0, 0, 2.44)], 0.008, RUBBER, 6)
    k.turned((0, 0, 2.33), [(0.17, 0), (0.175, 0.008), (0.06, 0.09), (0.035, 0.12), (0.02, 0.13)], GREEN, 20)
    k.lump((0, 0, 2.325), (0.032, 0.032, 0.042), WARM, 0, 0, 2)
    for i in range(4):
        t = i * math.pi / 4
        k.tube([(math.cos(t) * 0.08 * c, math.sin(t) * 0.08 * c, 2.335 - 0.12 * s) for c, s in ((1, 0), (1, 0.6), (0.5, 1), (-0.5, 1), (-1, 0.6), (-1, 0))], 0.004, GREY, 5)
    k.done()


@kit
def PR_I_Hung_Chain():
    """Chains, a hook, a string of tins and bones."""
    k = K("PR_I_Hung_Chain")
    D.chain(k, (-0.3, 0, 2.68), (-0.3, 0, 2.3), 0, 0.04, GREY)
    k.tube([(-0.3 + 0.045 * math.sin(t), 0, 2.21 + 0.055 * math.cos(t)) for t in [0.2 + i * 0.5 for i in range(10)]], 0.011, RUST, 7)
    D.chain(k, (-0.1, 0, 2.68), (0.4, 0, 2.68), 0.18, 0.04, RUST)
    for i in range(5):
        x = 0.0 + i * 0.08
        z = 2.5 + 0.02 * abs(i - 2)
        k.pole((x, 0, z), (x, 0, z - 0.1), 0.003, ROPE, 4)
        if i % 2:
            k.pole((x, 0, z - 0.22), (x, 0, z - 0.1), 0.012, BONE, 7)
        else:
            tin(k, (x, 0, z - 0.2), 0.035, 0.09, (ZINC, RUST)[i // 2 % 2])
    k.done()


@kit
def PR_I_G_Rug():
    """A good carpet once. Somebody cut it out of a ship's cabin."""
    k = K("PR_I_G_Rug")
    weave(k, 2.6, 1.6, FADED, ((0.07, OCHRE), (0.16, TARP), (0.04, OCHRE)), None, seed=5)
    for i, (x, y) in enumerate(((-0.8, 0.3), (0.5, -0.35), (0.9, 0.4))):
        k.box((x - 0.16, y - 0.12, 0.012), (x + 0.16, y + 0.12, 0.022), (TARP, HIDE, LINEN)[i], 0.004, rz(17 * i - 12), (x, y, 0))
    k.done()


@kit
def PR_I_G_Card():
    """Flattened boxes and a strip of tread to stand on."""
    k = K("PR_I_G_Card")
    for i, (x, y, w, d, t, what) in enumerate(((-0.12, 0.08, 0.6, 0.45, 12, CLOTH), (0.18, -0.14, 0.5, 0.4, -17, HIDE), (-0.2, -0.28, 0.42, 0.24, 4, RUBBER))):
        k.box((x - w / 2, y - d / 2, 0.003 * i), (x + w / 2, y + d / 2, 0.006 + 0.003 * i), what, 0.002, rz(t), (x, y, 0))
    k.done()


@kit
def PR_I_G_Rubbish():
    k = K("PR_I_G_Rubbish")
    r = k.r
    D.bottle(k, (-0.2, 0.12, 0.036), 1, GREEN, rz(50) @ rx(90))
    D.bottle(k, (0.24, -0.18, 0.034), 0.9, GLASS, rz(-120) @ rx(90))
    for i in range(4):
        t = i * 1.7
        k.turned((math.cos(t) * 0.25, math.sin(t) * 0.2, 0.032), [(0.03, 0), (0.032, 0.004), (0.03, 0.09), (0.032, 0.095), (0.026, 0.09)], (ZINC, RUST)[i % 2], 12, rz(t * 50) @ rx(88))
    for i in range(10):
        k.disc((r.uniform(-0.35, 0.35), r.uniform(-0.35, 0.35), 0.004), (0, 0, 1), 0.012, 0.005, (GREY, RUST, OCHRE)[i % 3], 8)
    for i in range(3):
        x, y = r.uniform(-0.3, 0.3), r.uniform(-0.3, 0.3)
        k.box((x - 0.08, y - 0.06, 0), (x + 0.08, y + 0.06, 0.003), LINEN, 0, rz(r.uniform(0, 90)), (x, y, 0))
    k.done()


# ================================================================ the Concord
def panelling(k, x0, x1, inner=SLATE, z1=2.42):
    """Skirting, a low grey panel, the gold line, a tall white panel, a cornice with the running ornament."""
    k.box((x0, -0.018, 0), (x1, 0, 2.95), SLATE, 0)
    D.moulding(k, x0, x1, [(0.05, 0), (0.05, 0.09), (0.042, 0.105), (0.03, 0.112), (0.028, 0.135)], SLATE)
    n = max(1, round((x1 - x0) / 0.5))
    w = (x1 - x0) / n
    for i in range(n):
        a = x0 + w * i
        D.coffer(k, a + 0.006, a + w - 0.006, 0.15, 0.92, 0.022, GREY, None, 2, 0.028, 0.009)
    D.moulding(k, x0, x1, [(0.03, 0.94), (0.05, 0.946), (0.058, 0.965), (0.05, 0.985), (0.03, 0.992)], WHITE)
    k.box((x0, -0.0605, 0.961), (x1, -0.05, 0.969), GOLD, 0)
    if x1 - x0 > 0.6:
        D.coffer(k, x0 + 0.006, x1 - 0.006, 1.01, z1, 0.022, WHITE, inner, 3, 0.034, 0.009)
    else:
        k.box((x0, -0.03, 1.01), (x1, 0, z1), WHITE, 0.004)
    D.moulding(k, x0, x1, [(0.03, z1 + 0.01), (0.045, z1 + 0.018), (0.045, z1 + 0.035)], WHITE)
    k.box((x0, -0.03, z1 + 0.035), (x1, 0, 2.68), SLATE, 0)
    D.frieze(k, x0, x1, z1 + 0.145, 0.15, 0.03, GOLD, 0.25)
    D.moulding(k, x0, x1, [(0.045, 2.68), (0.06, 2.69), (0.075, 2.74), (0.12, 2.79), (0.125, 2.8), (0.125, 2.85), (0.15, 2.87), (0.17, 2.92), (0.165, 2.95)], WHITE)


@kit
def CR_I_Wall_A():
    k = K("CR_I_Wall_A")
    panelling(k, -0.5, 0.5)
    k.box((-0.37, -0.03, 1.14), (0.37, -0.015, 2.29), WHITE, 0.006)
    D.surround(k, -0.33, 0.33, 1.18, 2.25, 0.008, 0.03, 0.036, GOLD, 0.002)
    k.done()


@kit
def CR_I_Wall_B():
    """A fluted pilaster on the joint."""
    k = K("CR_I_Wall_B")
    panelling(k, -0.5, 0.5, DARK)
    D.flutes(k, -0.13, 0.13, 0.16, 2.4, 0.045, 5, WHITE)
    k.box((-0.155, -0.12, 0), (0.155, 0, 0.16), SLATE, 0.012)
    k.box((-0.155, -0.12, 2.36), (0.155, 0, 2.44), WHITE, 0.01)
    k.box((-0.158, -0.124, 2.385), (0.158, 0, 2.40), GOLD, 0)
    k.done()


@kit
def CR_I_Wall_C():
    """Worlds on their orbits, cut into the panel."""
    k = K("CR_I_Wall_C")
    panelling(k, -0.5, 0.5)
    D.orbits(k, (0.0, 1.72), 0.33, 0.012, 7)
    k.done()


@kit
def CR_I_Wall_Works():
    """Where work is done: grey plate, pipes, a grille and a panel of breakers."""
    k = K("CR_I_Wall_Works")
    k.box((-0.5, -0.018, 0), (0.5, 0, 2.95), SLATE, 0)
    for z0, z1 in ((0.03, 0.95), (0.97, 1.95), (1.97, 2.9)):
        D.coffer(k, -0.494, 0.494, z0, z1, 0.02, GREY, None, 1, 0.03, 0.01)
        k.bolts([(x, -0.03, z) for x in (-0.47, 0.47) for z in (z0 + 0.03, (z0 + z1) / 2, z1 - 0.03)], rad=0.008)
    for i, (x, w, what) in enumerate(((-0.38, 0.035, WHITE), (-0.28, 0.024, GOLD), (-0.21, 0.018, DARK))):
        k.pole((x, -0.09, 0), (x, -0.09, 2.95), w, what, 12)
        for z in (0.5, 1.5, 2.45):
            k.box((x - w - 0.012, -0.10, z - 0.02), (x + w + 0.012, 0, z + 0.02), GREY, 0.004)
    D.grille(k, -0.02, 0.4, 2.1, 2.7, 0.04)
    k.box((0.0, -0.10, 1.1), (0.4, 0, 1.8), WHITE, 0.012)
    k.box((0.025, -0.106, 1.13), (0.375, -0.09, 1.77), GREY, 0.006)
    for i in range(12):
        k.box((0.06 + 0.1 * (i % 3), -0.122, 1.18 + 0.14 * (i // 3)), (0.11 + 0.1 * (i % 3), -0.10, 1.26 + 0.14 * (i // 3)), (DARK, GOLD, DARK, DARK)[i % 4], 0.004)
    k.done()


@kit
def CR_I_Window():
    k = K("CR_I_Window")
    k.box((-0.5, -0.018, 0), (0.5, 0, 0.95), SLATE, 0)
    D.moulding(k, -0.5, 0.5, [(0.05, 0), (0.05, 0.09), (0.042, 0.105), (0.03, 0.112), (0.028, 0.135)], SLATE)
    for a in (-0.5, 0.0):
        D.coffer(k, a + 0.006, a + 0.494, 0.15, 0.88, 0.022, GREY, None, 2, 0.028, 0.009)
    for s in (-1, 1):
        k.box((min(s * 0.36, s * 0.5), -0.05, 0.95), (max(s * 0.36, s * 0.5), 0, 2.42), WHITE, 0.006)
    D.pane(k, -0.36, 0.36, 0.98, 2.38, -0.01, 2, 3, WHITE, 0.024)
    D.surround(k, -0.34, 0.34, 0.99, 2.37, 0.02, 0.0, 0.058, GOLD, 0.003)
    k.box((-0.46, -0.19, 0.9), (0.46, 0, 0.95), WHITE, 0.012)
    k.box((-0.5, -0.03, 2.42), (0.5, 0, 2.68), SLATE, 0)
    D.frieze(k, -0.5, 0.5, 2.565, 0.15, 0.03, GOLD, 0.25)
    D.moulding(k, -0.5, 0.5, [(0.045, 2.68), (0.06, 2.69), (0.075, 2.74), (0.12, 2.79), (0.125, 2.8), (0.125, 2.85), (0.15, 2.87), (0.17, 2.92), (0.165, 2.95)], WHITE)
    for s in (-1, 1):  # a deep red curtain drawn to each side
        k.cloth(*sorted((s * 0.49, s * 0.33)), 0.08, 2.4, -0.09, RED, 0.03, 3, 0.0, 3 + s, 14, 10)
    k.tube([(-0.5, -0.09, 2.41), (0.5, -0.09, 2.41)], 0.013, GOLD, 9)
    k.turned((0.1, -0.1, 0.95), [(0.03, 0), (0.05, 0.02), (0.055, 0.08), (0.03, 0.13), (0.035, 0.15), (0.025, 0.15)], SLATE, 14)
    k.done()


@kit
def CR_I_Door():
    k = K("CR_I_Door")
    for s in (-1, 1):
        k.box((s * 0.46 - 0.04, -0.09, 0), (s * 0.46 + 0.04, 0, 2.3), WHITE, 0.01)
        k.box((s * 0.46 - 0.006, -0.094, 0.1), (s * 0.46 + 0.006, -0.08, 2.2), GOLD, 0)
    k.box((-0.5, -0.12, 2.25), (0.5, 0, 2.42), WHITE, 0.012)
    k.box((-0.5, -0.03, 2.42), (0.5, 0, 2.7), SLATE, 0)
    D.moulding(k, -0.5, 0.5, [(0.045, 2.68), (0.06, 2.69), (0.075, 2.74), (0.12, 2.79), (0.125, 2.8), (0.125, 2.85), (0.15, 2.87), (0.17, 2.92), (0.165, 2.95)], WHITE)
    k.emblem((0, -0.045, 2.55), 0.075, "medal", 900)
    k.done()


@kit
def CR_I_Corner():
    k = K("CR_I_Corner")
    panelling(k, 0.0, IN)
    k.place(lambda: panelling(k, -IN, 0.0), 90)
    k.box((0.0, -0.09, 0.0), (0.09, 0.0, 2.7), WHITE, 0.012)
    k.box((0.086, -0.094, 0.15), (0.094, -0.086, 2.42), GOLD, 0)
    k.done()


@kit
def CR_I_Shelf_Books():
    k = K("CR_I_Shelf_Books")
    r = k.r
    for x in (-0.49, 0.455):
        k.box((x, -0.34, 0), (x + 0.035, 0, 2.12), WHITE, 0.006)
    k.box((-0.46, -0.02, 0.08), (0.46, 0, 2.1), SLATE, 0)
    k.box((-0.49, -0.35, 0), (0.49, 0, 0.09), SLATE, 0.006)
    k.box((-0.5, -0.355, 2.1), (0.5, 0, 2.15), WHITE, 0.01)
    k.box((-0.5, -0.36, 2.12), (0.5, -0.35, 2.13), GOLD, 0)
    for n, z in enumerate((0.09, 0.52, 0.93, 1.34, 1.74)):
        if n:
            k.box((-0.455, -0.33, z - 0.022), (0.455, 0, z), WHITE, 0.004)
        x = -0.445
        stop = (0.44, 0.1, 0.44, 0.2, 0.0)[n]
        while x < stop:
            w = r.uniform(0.022, 0.055)
            h = r.uniform(0.22, 0.33)
            if r.random() < 0.09:
                x += 0.05
                continue
            book(k, x, -0.27 + r.uniform(-0.02, 0.01), z, w, 0.2, h, r.choice((RED, SLATE, HIDE, FADED, LINEN, TARP, RED)))
            x += w + 0.002
    for i in range(3):
        for j in range(3 - i):
            k.pole((0.19 + 0.075 * j + 0.0375 * i, -0.3, 0.555 + 0.065 * i), (0.19 + 0.075 * j + 0.0375 * i, -0.04, 0.555 + 0.065 * i), 0.034, LINEN, 12)
    k.lump((0.33, -0.17, 1.46), (0.085, 0.085, 0.085), DARK, 0, 0, 3)  # a world on its stand
    D.arc(k, (0.33, 1.46), 0.105, -60, 250, 0.01, 0.165, 0.175, GOLD, 24)
    k.turned((0.33, -0.17, 1.34), [(0.05, 0), (0.05, 0.01), (0.012, 0.02), (0.012, 0.04)], GOLD, 14)
    k.turned((0.2, -0.17, 1.74), [(0.05, 0), (0.09, 0.05), (0.095, 0.11), (0.05, 0.19), (0.045, 0.23), (0.06, 0.25), (0.04, 0.25)], SLATE, 18)
    k.box((0.31, -0.24, 1.74), (0.42, -0.1, 1.86), GOLD, 0.01)
    k.done()


@kit
def CR_I_Shelf_Kit():
    """A soldier's locker, one door open: a coat, boots, a helmet, folded blankets."""
    k = K("CR_I_Shelf_Kit")
    k.box((-0.46, -0.02, 0.05), (0.46, 0, 2.0), DARK, 0)
    for x in (-0.48, -0.015, 0.45):
        k.box((x, -0.33, 0.05), (x + 0.03, 0, 2.0), WHITE, 0.004)
    for z in (0.02, 1.58, 1.98):
        k.box((-0.48, -0.33, z), (0.48, 0, z + 0.03), WHITE, 0.005)
    k.box((0.02, -0.345, 0.07), (0.45, -0.325, 1.97), WHITE, 0.006)
    D.surround(k, 0.08, 0.39, 0.15, 1.88, 0.012, 0.345, 0.352, GOLD, 0.002)
    for i in range(6):
        k.box((0.15, -0.352, 1.55 + 0.04 * i), (0.32, -0.34, 1.565 + 0.04 * i), DARK, 0.002)
    k.box((0.06, -0.37, 0.95), (0.08, -0.345, 1.15), GOLD, 0.005)
    k.box((-0.48, -0.345, 0.07), (-0.465, -0.33, 1.97), GREY, 0)
    k.tube([(-0.44, -0.17, 1.5), (-0.02, -0.17, 1.5)], 0.011, GOLD, 8)
    k.cloth(-0.4, -0.2, 0.45, 1.47, -0.14, RED, 0.06, 2, 0.02, 4, 12, 10)
    k.cloth(-0.21, -0.06, 0.6, 1.47, -0.16, SLATE, 0.05, 2, 0.02, 7, 10, 10)
    for x in (-0.36, -0.22):
        k.lump((x, -0.2, 0.1), (0.05, 0.12, 0.045), RUBBER, 0.05, 1, 2)
        k.turned((x, -0.13, 0.08), [(0.055, 0), (0.05, 0.1), (0.062, 0.27), (0.055, 0.27)], RUBBER, 12)
    k.lump((-0.32, -0.17, 1.74), (0.12, 0.14, 0.12), WHITE, 0.02, 2, 3)
    k.box((-0.41, -0.32, 1.69), (-0.23, -0.27, 1.76), DARK, 0.02)
    k.box((-0.325, -0.30, 1.84), (-0.315, -0.05, 1.87), GOLD, 0.002)
    for i in range(4):
        k.box((-0.17, -0.3, 1.615 + 0.06 * i), (-0.03, -0.05, 1.67 + 0.06 * i), (GREY, LINEN)[i % 2], 0.02)
    k.done()


@kit
def CR_I_Screen():
    """A dark pane in a gold rim, a keyboard under it, one small light."""
    k = K("CR_I_Screen")
    k.box((-0.42, -0.08, 1.2), (0.42, 0, 1.95), WHITE, 0.02)
    k.box((-0.38, -0.088, 1.25), (0.38, -0.07, 1.9), GLASS, 0.008)
    D.surround(k, -0.37, 0.37, 1.26, 1.89, 0.012, 0.08, 0.095, GOLD, 0.003)
    k.box((-0.4, -0.31, 0.98), (0.4, 0, 1.03), WHITE, 0.012)
    k.box((-0.34, -0.29, 1.03), (0.12, -0.12, 1.04), DARK, 0.004)
    for i in range(12):
        for j in range(4):
            k.box((-0.33 + 0.037 * i, -0.28 + 0.038 * j, 1.04), (-0.302 + 0.037 * i, -0.252 + 0.038 * j, 1.047), GREY, 0.002)
    for x in (-0.3, 0.3):
        k.plate([(x, 0, 0.72), (x, 0, 0.98), (x, -0.26, 0.98)], 0.024, SLATE)
    k.lump((0.3, -0.2, 1.04), (0.012, 0.012, 0.006), WARM, 0, 0, 1)
    k.box((0.2, -0.27, 1.03), (0.26, -0.13, 1.05), LINEN, 0.002)
    k.done()


@kit
def CR_I_Drape():
    """Deep red cloth between two gold rails, the emblem woven into it, faded where the sun reaches."""
    k = K("CR_I_Drape")
    k.cloth(-0.4, 0.4, 0.55, 2.36, -0.09, RED, 0.02, 3, 0.0, 6, 26, 16)
    for z in (2.38, 0.55):
        k.tube([(-0.44, -0.1, z), (0.44, -0.1, z)], 0.017, GOLD, 10, True)
        for s in (-1, 1):
            k.lump((s * 0.45, -0.1, z), (0.028, 0.028, 0.028), GOLD, 0, 0, 2)
    for s in (-1, 1):
        k.box((s * 0.36 - 0.012, -0.125, 0.6), (s * 0.36 + 0.012, -0.12, 2.33), GOLD, 0)
    k.emblem((0, -0.128, 1.6), 0.19, "cloth", 1500)
    k.done()


@kit
def CR_I_Urn():
    """A stone jar on a block, with something green in it."""
    k = K("CR_I_Urn")
    k.box((-0.17, -0.35, 0), (0.17, -0.02, 0.3), SLATE, 0.012)
    k.box((-0.18, -0.36, 0.3), (0.18, -0.01, 0.33), WHITE, 0.008)
    k.turned((0, -0.185, 0.33), [(0.08, 0), (0.085, 0.02), (0.05, 0.05), (0.11, 0.14), (0.145, 0.27), (0.13, 0.35), (0.15, 0.385), (0.13, 0.385), (0.115, 0.34)], WHITE, 24)
    k.turned((0, -0.185, 0.33), [(0.1465, 0.262), (0.1465, 0.278)], GOLD, 24)
    r = k.r
    for i in range(20):
        t = TAU * i * 0.618
        w = Vector((math.cos(t), math.sin(t) * 0.55 - 0.12, r.uniform(1.0, 2.6)))
        k.blade((math.cos(t) * 0.05, -0.185 + math.sin(t) * 0.04, 0.67), w, r.uniform(0.3, 0.55), 0.04, LEAF, r.uniform(0.25, 0.5), 5)
    k.done()


@kit
def CR_I_Beam():
    """A white rib with a gold line under it and a thin soft lamp sunk between."""
    k = K("CR_I_Beam")
    prof = [(0.0, 2.72), (0.045, 2.72), (0.05, 2.745), (0.085, 2.76), (0.09, 2.80), (0.12, 2.83), (0.125, 2.9), (0.0, 2.9)]
    for s in (0, 180):
        k.place(lambda: D.moulding(k, -0.5, 0.5, prof, WHITE, False), s)
    k.box((-0.5, -0.051, 2.75), (0.5, 0.051, 2.756), GOLD, 0)
    k.box((-0.42, -0.018, 2.712), (0.42, 0.018, 2.722), GREY, 0.003)
    k.box((-0.4, -0.009, 2.7085), (0.4, 0.009, 2.715), WARM, 0)
    k.done()


@kit
def CR_I_Beam_End():
    k = K("CR_I_Beam_End")
    prof = [(0.0, 2.72), (0.045, 2.72), (0.05, 2.745), (0.085, 2.76), (0.09, 2.80), (0.12, 2.83), (0.125, 2.9), (0.0, 2.9)]
    for s in (0, 180):
        k.place(lambda: D.moulding(k, -IN / 2, IN / 2, prof, WHITE, False), s + 90, (0, -IN / 2, 0))
    for i, (d, z0, z1) in enumerate(((0.26, 2.60, 2.72), (0.19, 2.48, 2.60), (0.12, 2.38, 2.48))):
        k.box((-0.07, -d, z0), (0.07, 0, z1 - 0.004), WHITE, 0.018)
        k.box((-0.072, -d - 0.002, z0 + 0.02), (0.072, 0, z0 + 0.028), GOLD, 0)
    k.done()


@kit
def CR_I_Ceil_A():
    """One metre of coffered ceiling, over the beams."""
    k = K("CR_I_Ceil_A")
    k.box((-0.5, -0.004, -0.5), (0.5, 0.02, 0.5), SLATE, 0)
    D.coffer(k, -0.496, 0.496, -0.496, 0.496, 0.004, WHITE, GREY, 3, 0.05, 0.016)
    D.surround(k, -0.33, 0.33, -0.33, 0.33, 0.01, 0.0, 0.03, GOLD, 0.002)
    k.disc((0, -0.012, 0), (0, -1, 0), 0.06, 0.02, GOLD, 20)
    for v in k.bm.verts:  # from standing to lying, its face down
        v.co = Vector((v.co.x, v.co.z, 2.95 + v.co.y))
    k.done()


@kit
def CR_I_Ceil_B():
    """The same with an air grille instead of the boss."""
    k = K("CR_I_Ceil_B")
    k.box((-0.5, -0.004, -0.5), (0.5, 0.02, 0.5), SLATE, 0)
    D.coffer(k, -0.496, 0.496, -0.496, 0.496, 0.004, WHITE, GREY, 3, 0.05, 0.016)
    D.grille(k, -0.26, 0.26, -0.26, 0.26, 0.03)
    for v in k.bm.verts:
        v.co = Vector((v.co.x, v.co.z, 2.95 + v.co.y))
    k.done()


@kit
def CR_I_Cove():
    """What closes the ceiling to the wall."""
    k = K("CR_I_Cove")
    k.box((-0.5, -IN, 2.925), (0.5, 0, 2.97), WHITE, 0)
    k.box((-0.5, -0.3, 2.915), (0.5, -0.285, 2.927), GOLD, 0)
    k.done()


@kit
def CR_I_Hung_Lamp():
    """A ring of white with four small lights, the bodies on it as in the emblem."""
    k = K("CR_I_Hung_Lamp")
    for i in range(3):
        t = TAU * i / 3
        k.tube([(0, 0, 2.72), (math.cos(t) * 0.24, math.sin(t) * 0.24, 2.36)], 0.003, GOLD, 5)
    k.turned((0, 0, 2.30), [(0.21, 0), (0.27, 0), (0.28, 0.015), (0.28, 0.05), (0.265, 0.06), (0.215, 0.06), (0.21, 0.05)], WHITE, 40)
    k.turned((0, 0, 2.325), [(0.2815, 0), (0.2815, 0.01)], GOLD, 40)
    for i in range(4):
        t = TAU * i / 4 + 0.3
        k.disc((math.cos(t) * 0.24, math.sin(t) * 0.24, 2.298), (0, 0, -1), 0.02, 0.008, WARM, 12)
        k.lump((math.cos(t + 0.8) * 0.28, math.sin(t + 0.8) * 0.28, 2.33), (0.022, 0.022, 0.022), GOLD, 0, 0, 2)
    k.done()


@kit
def CR_I_G_Runner():
    k = K("CR_I_G_Runner")
    weave(k, 2.6, 1.5, RED, ((0.03, RED), (0.035, OCHRE), (0.12, SLATE), (0.02, OCHRE)), None, seed=9)
    for s in (-1, 1):
        for i in range(9):
            x = -1.12 + i * 0.28
            k.disc((x, s * 0.625, 0.0185), (0, 0, 1), 0.026, 0.004, OCHRE, 14)
            k.disc((x + 0.14, s * 0.625, 0.0185), (0, 0, 1), 0.011, 0.004, LINEN, 8)
    k.done()


@kit
def CR_I_G_Scuff():
    """The little a garrison leaves on a floor: a paper, dust in a corner of a tile."""
    k = K("CR_I_G_Scuff")
    for i, (x, y, t) in enumerate(((-0.2, 0.1, 20), (0.15, -0.18, -35))):
        k.box((x - 0.105, y - 0.075, 0.001 * i), (x + 0.105, y + 0.075, 0.003 + 0.001 * i), LINEN, 0, rz(t), (x, y, 0))
    k.pole((0.05, 0.2, 0.006), (0.17, 0.24, 0.006), 0.004, SLATE, 6)
    k.done()
