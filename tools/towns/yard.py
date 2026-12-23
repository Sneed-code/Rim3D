"""TW_*: what stands about in faction towns. Things with a shape of their own in the sim: origin in the middle of their cells."""
import math
import random

from mathutils import Vector

from clan import basket, face, jar, stake, thatch
from kit import (BARK, BONE, BOX, CANE, CLAY, CLOTH, CONCRETE, DARK, FIRE, GOLD, GREY, IRON, LEAF, LOG, MARBLE, MAT, MUD, RED, REED, RUBBER, RUST, WARM, WHITE, WOOD, ZINC, K,
                 kit, rx, ry, rz)


@kit
def TW_Totem_A():
    k = K("TW_Totem_A")
    k.pole((0, 0, 0), (0, 0, 3.3), 0.17, LOG, 12, 0.02, 0.85)
    for i, z in enumerate((0.75, 1.6, 2.4)):
        face(k, (0, -0.17, z), 0.72 - 0.06 * i)
        k.disc((0, 0, z + 0.42), (0, 0, 1), 0.2, 0.08, (CLAY, BONE, RED)[i], 14)
    k.skull((0, 0, 3.28), 1.5)
    k.done()


@kit
def TW_Totem_B():
    k = K("TW_Totem_B")
    k.pole((0, 0, 0), (0, 0, 2.7), 0.14, LOG, 12, 0.02, 0.8)
    face(k, (0, -0.15, 1.3), 0.95)
    for i in range(4):
        k.disc((0, 0, 0.3 + i * 0.13), (0, 0, 1), 0.165, 0.07, (BONE, CLAY)[i % 2], 14)
    k.lump((0, 0, 2.85), (0.14, 0.26, 0.17), LOG, 0.08)  # the hornbill
    k.lump((0, -0.26, 3.05), (0.09, 0.12, 0.1), CLAY, 0.06)
    k.tube([(0, -0.33 - 0.32 * t, 3.05 - 0.12 * t * t) for t in (0, 0.35, 0.7, 1)], 0.045, BONE, 9, True)
    k.lump((0, -0.34, 3.13), (0.045, 0.12, 0.05), RED, 0.05)
    for s in (-1, 1):
        for i in range(5):
            k.plate([(s * 0.08, 0.1 - i * 0.05, 2.95 - i * 0.05), (s * (0.92 - i * 0.12), 0.16, 3.2 - i * 0.16), (s * (0.95 - i * 0.12), 0.2, 3.1 - i * 0.16), (s * 0.08, 0.14 - i * 0.05, 2.86 - i * 0.05)], 0.025, (LOG, CLAY, BONE)[i % 3])
    k.done()


@kit
def TW_LogBench():
    k = K("TW_LogBench")
    k.pole((-0.46, 0, 0.3), (0.46, 0, 0.3), 0.17, BARK, 12, 0.01)
    k.box((-0.45, -0.15, 0.40), (0.45, 0.15, 0.455), LOG, 0.012)
    for x in (-0.3, 0.3):
        k.pole((x, -0.2, 0), (x, 0.16, 0.26), 0.055, BARK, 8)
        k.pole((x, 0.2, 0), (x, -0.16, 0.26), 0.055, BARK, 8)
    k.done()


@kit
def TW_DryingRack():
    k = K("TW_DryingRack")
    r = k.r
    for x in (-0.44, 0.44):
        for s in (-1, 1):
            k.pole((x, s * 0.36, 0), (x, -s * 0.07, 1.75), 0.03, BARK, 7, 0.01)
        k.tie((x, 0, 1.55), (1, 0, 0), 0.05, 4)
    for y, z in ((0, 1.58), (-0.13, 1.15), (0.13, 1.15)):
        k.pole((-0.5, y, z), (0.5, y, z), 0.02, CANE, 7)
        for i in range(8):
            x = -0.36 + i * 0.105
            if r.random() < 0.6:
                k.cloth(x - 0.035, x + 0.035, z - r.uniform(0.26, 0.4), z, y - 0.02, RED, 0.02, 0.5, 0.05, i, 2, 4)
            else:
                k.lump((x, y - 0.02, z - 0.16), (0.03, 0.014, 0.14), ZINC, 0.15, i, 1)
    k.done()


@kit
def TW_Jars():
    k = K("TW_Jars")
    jar(k, (-0.16, 0.12, 0), 1.25)
    jar(k, (0.24, 0.06, 0), 0.9, MUD)
    jar(k, (0.02, -0.26, 0), 0.65)
    k.disc((-0.16, 0.12, 0.64), (0, 0, 1), 0.15, 0.03, LOG, 14)
    k.done()


@kit
def TW_Baskets():
    k = K("TW_Baskets")
    r = k.r
    for (x, y, rad, high, what) in ((-0.18, 0.12, 0.24, 0.42, CLAY), (0.24, 0.1, 0.17, 0.3, LEAF), (0.04, -0.27, 0.15, 0.2, BONE)):
        basket(k, (x, y, 0), rad, high)
        for i in range(12):
            t, d = r.uniform(0, 6.28), rad * 0.62 * math.sqrt(r.random())
            k.lump((x + math.cos(t) * d, y + math.sin(t) * d, high * 0.92 + r.uniform(0, 0.05)), (0.055, 0.045, 0.045), what, 0.2, i, 1)
    k.done()


@kit
def TW_WoodPile():
    k = K("TW_WoodPile")
    r = k.r
    for s in (-1, 1):
        k.pole((s * 0.46, 0.0, 0), (s * 0.49, 0.0, 1.05), 0.035, BARK, 7)
    for row in range(8):
        for i in range(7 - row % 2):
            x = -0.38 + i * 0.128 + (row % 2) * 0.064
            rad = r.uniform(0.05, 0.066)
            k.pole((x, -0.4 + r.uniform(0, 0.08), 0.07 + row * 0.112), (x, 0.4 - r.uniform(0, 0.08), 0.07 + row * 0.112), rad, BARK if r.random() < 0.7 else LOG, 7)
    k.done()


@kit
def TW_TrophyPole():
    k = K("TW_TrophyPole")
    k.pole((0, 0, 0), (0.02, 0, 2.5), 0.05, BARK, 8, 0.03)
    k.pole((-0.44, -0.03, 1.95), (0.44, -0.03, 2.0), 0.032, BARK, 7, 0.01)
    k.tie((0, -0.02, 1.97), (0, 0, 1), 0.058, 6)
    k.skull((0.02, 0, 2.48), 1.25)
    for x, d in ((-0.34, 0.34), (0.34, 0.26)):
        k.pole((x, -0.03, 1.97), (x, -0.03, 1.97 - d + 0.15), 0.006, CLOTH, 5)
        k.skull((x, -0.03, 1.97 - d - 0.05), 0.95, rz(x * 60))
    k.cloth(-0.16, 0.16, 1.25, 1.92, -0.06, RED, 0.04, 1, 0.18, 2, 6, 6)
    for i in range(7):
        k.blade((0.02, 0, 2.42), (math.cos(i * 0.9), math.sin(i * 0.9), 0.7), 0.3, 0.045, REED, 0.6, 3)
    k.done()


@kit
def TW_WatchTower():
    """Two metres square: four poles, a floor at 3.4 m, a thatched roof, a ladder at the front."""
    k = K("TW_WatchTower")
    for x in (-0.85, 0.85):
        for y in (-0.85, 0.85):
            k.pole((x * 1.08, y * 1.08, 0), (x * 0.95, y * 0.95, 5.2), 0.09, BARK, 9, 0.02)
        k.pole((x, -0.9, 0.6), (x, 0.9, 2.9), 0.05, BARK, 7)
        k.pole((x, 0.9, 0.6), (x, -0.9, 2.9), 0.05, BARK, 7)
        k.pole((x, -1.0, 3.32), (x, 1.0, 3.32), 0.07, BARK, 8)
    k.pole((-0.9, 0.9, 0.6), (0.9, 0.9, 2.9), 0.05, BARK, 7)
    for i in range(15):
        k.pole((-0.98 + 0.14 * i, -1.0, 3.43), (-0.98 + 0.14 * i, 1.0, 3.43), 0.055, CANE, 7)
    for y0, y1, x0, x1 in ((-0.95, -0.95, 0.25, 0.95), (-0.95, -0.95, -0.95, -0.25), (0.95, 0.95, -0.95, 0.95), (-0.95, 0.95, -0.95, -0.95), (-0.95, 0.95, 0.95, 0.95)):
        n = int(max(abs(x1 - x0), abs(y1 - y0)) / 0.13) + 1
        for i in range(n):
            t = i / max(1, n - 1)
            x, y = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t
            k.pole((x, y, 3.45), (x, y, 4.3), 0.045, CANE, 6)
        k.pole((x0, y0 * 1.05, 4.2), (x1, y1 * 1.05, 4.2), 0.035, BARK, 7)
    for x in (-0.18, 0.18):
        k.pole((x, -1.45, 0), (x, -0.98, 3.9), 0.035, BARK, 7)
    for i in range(10):
        t = (i + 0.7) / 10.5
        k.pole((-0.22, -1.45 + 0.47 * t, 3.9 * t), (0.22, -1.45 + 0.47 * t, 3.9 * t), 0.022, CANE, 6)
    # The roof: four slopes of thatch, turned round the middle.
    base = len(k.bm.verts)
    for turn in range(4):
        before = len(k.bm.verts)
        thatch(k, 0, 2.6, 0, 1.3, 0.85, clip=lambda u: min(u, 2.6 - u), courses=4, fringe=0.1, seed=turn)
        k.bm.verts.ensure_lookup_table()
        m = rz(90 * turn)
        for v in k.bm.verts[before:]:
            v.co = m @ Vector((v.co.x - 0.8, v.co.y - 1.3, v.co.z + 5.0))
    for turn in range(4):
        m = rz(90 * turn)
        k.tube([m @ Vector((-1.35 + 1.35 * t, -1.35 + 1.35 * t, 5.02 + 1.12 * t)) for t in (0, 0.5, 1)], 0.07, REED, 7, True)
    k.pole((0, 0, 6.0), (0, 0, 6.7), 0.05, LOG, 8, 0, 0.5)
    k.skull((0, 0, 6.6), 1.1)
    k.done()


# ---- the pirates' ----
@kit
def TW_ScrapHeap():
    k = K("TW_ScrapHeap")
    r = k.r
    for i in range(16):
        t, d = r.uniform(0, 6.28), r.uniform(0, 0.3)
        k.lump((math.cos(t) * d, math.sin(t) * d, 0.1 + 0.3 * (0.3 - d)), (0.17, 0.15, 0.12), RUST if i % 3 else DARK, 0.8, i, 1)
    for i in range(12):
        t = r.uniform(0, 6.28)
        c = Vector((math.cos(t) * 0.2, math.sin(t) * 0.2, 0.3 + r.uniform(0, 0.2)))
        k.box(c - Vector((0.2, 0.13, 0.006)), c + Vector((0.2, 0.13, 0.006)), (IRON, RUST, ZINC, BOX)[i % 4], 0.002, rz(r.uniform(0, 180)) @ rx(r.uniform(-60, 60)))
    for i in range(9):
        t = r.uniform(0, 6.28)
        a = Vector((math.cos(t) * 0.32, math.sin(t) * 0.32, 0.05))
        k.pole(a, a * -0.4 + Vector((r.uniform(-0.2, 0.2), r.uniform(-0.2, 0.2), r.uniform(0.5, 0.95))), r.uniform(0.012, 0.03), RUST, 7)
    k.tyre((0.2, -0.2, 0.32), (0.5, -0.6, 0.5), 0.26, 0.08)
    k.done()


def drum(k, at, sheet, turn=None, dents=0.0):
    rad, high = 0.285, 0.86
    k.turned(at, [(rad, 0), (rad, 0.03), (rad - 0.012, 0.035), (rad - 0.012, 0.27), (rad + 0.008, 0.285), (rad - 0.012, 0.3), (rad - 0.012, 0.57), (rad + 0.008, 0.585), (rad - 0.012, 0.6), (rad - 0.012, high - 0.03),
                  (rad, high - 0.02), (rad, high), (rad - 0.02, high), (rad - 0.02, high - 0.02)], sheet, 20, turn)


@kit
def TW_BurnBarrel():
    k = K("TW_BurnBarrel")
    r = k.r
    k.turned((0, 0, 0.05), [(0.285, 0), (0.285, 0.27), (0.297, 0.285), (0.28, 0.3), (0.28, 0.57), (0.297, 0.585), (0.28, 0.6), (0.285, 0.85), (0.255, 0.85), (0.25, 0.62)], RUST, 20)
    for i in range(12):
        t = i / 12 * 6.283
        for z in (0.22, 0.5):
            k.disc((math.cos(t) * 0.281, math.sin(t) * 0.281, z), (math.cos(t), math.sin(t), 0), 0.028, 0.008, FIRE, 6)
    k.disc((0, 0, 0.7), (0, 0, 1), 0.24, 0.02, FIRE, 14)
    for i in range(7):
        t = r.uniform(0, 6.28)
        k.pole((math.cos(t) * 0.15, math.sin(t) * 0.15, 0.6), (math.cos(t + 2.4) * 0.2, math.sin(t + 2.4) * 0.2, 1.0 + r.uniform(0, 0.12)), 0.03, BARK, 6)
    for i in range(3):
        t = i / 3 * 6.283
        k.box((math.cos(t) * 0.22 - 0.09, math.sin(t) * 0.22 - 0.06, 0), (math.cos(t) * 0.22 + 0.09, math.sin(t) * 0.22 + 0.06, 0.055), CONCRETE, 0.008)
    k.done()


@kit
def TW_OilDrums():
    k = K("TW_OilDrums")
    s = 0.82
    for x, y, sheet in ((-0.23, 0.22, RUST), (0.25, 0.2, BOX), (-0.2, -0.26, IRON)):
        drum(k, (x, y, 0), sheet)
    drum(k, (0.0, 0.42, 1.13), BOX, rx(90))
    k.box((0.12, -0.42, 0), (0.42, -0.14, 0.32), ZINC, 0.02)
    k.pole((0.27, -0.28, 0.32), (0.27, -0.28, 0.38), 0.03, RUBBER, 8)
    k.done()


@kit
def TW_TyreStack():
    k = K("TW_TyreStack")
    r = k.r
    for i in range(5):
        k.tyre((r.uniform(-0.05, 0.05), 0.1 + r.uniform(-0.05, 0.05), 0.1 + i * 0.185), (r.uniform(-0.06, 0.06), r.uniform(-0.06, 0.06), 1), 0.33, 0.1)
    k.tyre((0.0, -0.34, 0.31), (0.06, -1, 0.34), 0.31, 0.09)
    k.done()


@kit
def TW_Wreck():
    """A burnt-out pick-up, two metres by four, its nose to -Y."""
    k = K("TW_Wreck")
    r = k.r
    z = 0.28
    # The body in panels, each bent a little out of true.
    def panel(p, sheet=RUST, thick=0.03):
        k.plate([Vector(q) + Vector((r.uniform(-0.015, 0.015),) * 3) for q in p], thick, sheet)
    for s in (-1, 1):
        x = s * 0.82
        panel([(x, -1.85, z + 0.1), (x, -1.0, z + 0.1), (x, -0.75, z + 0.62), (x, -1.8, z + 0.55)], RUST)
        panel([(x, -0.8, z), (x, 0.32, z), (x, 0.32, z + 0.68), (x, -0.8, z + 0.68)], IRON if s > 0 else RUST)
        panel([(x, 0.35, z + 0.05), (x, 1.85, z + 0.05), (x, 1.85, z + 0.62), (x, 0.35, z + 0.66)], RUST)
        for a, b in (((x, -0.72, z + 0.66), (x * 0.86, -0.22, z + 1.22)), ((x * 0.86, 0.26, z + 1.22), (x, 0.34, z + 0.66))):
            k.pole(a, b, 0.035, RUST, 7)
        for y in (-1.35, 1.2):
            k.disc((x * 0.98, y, z + 0.06), (1, 0, 0), 0.17, 0.12, DARK, 14)
            k.disc((x * 1.02, y, z + 0.06), (1, 0, 0), 0.07, 0.16, GREY, 10)
    k.skin(-0.8, 0.8, 0, 0.001, 0, RUST, 1, 1, 0)
    panel([(-0.72, -0.24, z + 1.23), (0.72, -0.24, z + 1.23), (0.72, 0.28, z + 1.23), (-0.72, 0.28, z + 1.23)])
    panel([(-0.78, -1.78, z + 0.58), (0.78, -1.78, z + 0.58), (0.74, -0.78, z + 0.70), (-0.74, -0.78, z + 0.66)], IRON)  # the bonnet, sprung
    panel([(-0.8, -1.86, z + 0.08), (0.8, -1.86, z + 0.08), (0.8, -1.82, z + 0.56), (-0.8, -1.82, z + 0.56)])
    for s in (-1, 1):
        k.disc((s * 0.6, -1.88, z + 0.36), (0, 1, 0), 0.11, 0.05, DARK, 14)
    for i in range(6):
        k.box((-0.4 + i * 0.16 - 0.02, -1.9, z + 0.2), (-0.4 + i * 0.16 + 0.02, -1.85, z + 0.48), GREY, 0.003)
    k.box((-0.88, -2.0, z), (0.88, -1.88, z + 0.13), RUST, 0.02, rz(3))
    panel([(-0.8, -0.8, z + 0.02), (0.8, -0.8, z + 0.02), (0.8, 1.85, z + 0.02), (-0.8, 1.85, z + 0.02)], DARK)
    panel([(-0.78, 0.34, z), (0.78, 0.34, z), (0.78, 0.34, z + 0.72), (-0.78, 0.34, z + 0.72)])
    panel([(-0.8, 1.86, z + 0.05), (0.8, 1.86, z + 0.05), (0.8, 2.0, z + 0.55), (-0.8, 2.0, z + 0.5)], IRON)
    k.box((-0.6, -0.1, z), (-0.1, 0.25, z + 0.5), CLOTH, 0.06)
    for x, y in ((-0.7, -1.3), (0.7, -1.3), (-0.7, 1.2), (0.7, 1.2)):
        k.box((x - 0.13, y - 0.13, 0), (x + 0.13, y + 0.13, z - 0.03), CONCRETE, 0.02)
    k.tyre((0.2, 1.05, z + 0.14), (0.1, 0.1, 1), 0.31, 0.1)
    k.box((-0.62, 0.7, z), (-0.1, 1.3, z + 0.42), WOOD, 0.015, rz(12))
    k.fern((0.72, -1.95, 0), 8, 0.4, 0.05, 1.5, 4)
    k.fern((-0.6, 0.6, z), 7, 0.35, 0.05, 1.6, 6)
    k.done()


@kit
def TW_WatchScrap():
    """Scaffold pipe, a sheet-iron box at 3.4 m and a lamp made from a headlight."""
    k = K("TW_WatchScrap")
    r = k.r
    for x in (-0.88, 0.88):
        for y in (-0.88, 0.88):
            k.pole((x, y, 0), (x, y, 5.6), 0.045, RUST, 10)
            k.box((x - 0.13, y - 0.13, 0), (x + 0.13, y + 0.13, 0.05), GREY, 0.005)
            for z in (1.6, 3.3):
                k.disc((x, y, z), (0, 0, 1), 0.07, 0.09, GREY, 8)
        for z in (1.6, 3.3):
            k.pole((x, -1.05, z), (x, 1.05, z), 0.036, RUST, 8)
        k.pole((x, -0.88, 0.15), (x, 0.88, 1.6), 0.03, RUST, 8)
        k.pole((x, 0.88, 1.7), (x, -0.88, 3.2), 0.03, RUST, 8)
    for y in (-0.88, 0.88):
        for z in (1.65, 3.35):
            k.pole((-1.05, y, z), (1.05, y, z), 0.036, RUST, 8)
    for i in range(8):
        k.box((-1.0 + i * 0.25, -1.0, 3.39), (-0.77 + i * 0.25, 1.0, 3.435 + r.uniform(0, 0.012)), WOOD, 0.004)
    for a, b, sheet in (((-1.0, -0.95), (0.35, -0.95), IRON), ((1.0, 0.95), (-1.0, 0.95), ZINC), ((-0.97, 1.0), (-0.97, -1.0), BOX), ((0.97, -1.0), (0.97, 1.0), IRON)):
        a, b = Vector((*a, 3.44)), Vector((*b, 3.44))
        for i in range(2):
            p, q = a.lerp(b, i / 2), a.lerp(b, (i + 1) / 2 + 0.02)
            h = 1.0 + r.uniform(-0.12, 0.16)
            k.plate([p, q, q + Vector((0, 0, h)), p + Vector((0, 0, h + r.uniform(-0.06, 0.06)))], 0.014, sheet if i else RUST)
    k.plate([(-1.2, -1.25, 5.35), (1.2, -1.25, 5.35), (1.2, 1.2, 5.75), (-1.2, 1.2, 5.75)], 0.02, IRON)
    k.plate([(-0.4, -1.32, 5.36), (1.25, -1.3, 5.38), (1.2, 0.0, 5.6), (-0.4, 0.0, 5.6)], 0.016, ZINC)
    k.tyre((-0.5, 0.3, 5.75), (0, 0.17, 1), 0.28, 0.08)
    for x in (0.52, 0.86):
        k.pole((x, -1.16, 0), (x, -1.0, 4.3), 0.025, GREY, 7)
    for i in range(11):
        t = (i + 0.7) / 11
        k.pole((0.5, -1.16 + 0.16 * t, 4.2 * t), (0.88, -1.16 + 0.16 * t, 4.2 * t), 0.015, GREY, 6)
    k.turned((-0.6, -1.05, 4.62), [(0.05, -0.12), (0.16, 0), (0.17, 0.05)], DARK, 16, rx(100))
    k.disc((-0.6, -1.105, 4.61), (0, -1, -0.17), 0.145, 0.015, WARM, 16)
    k.cloth(0.4, 0.95, 4.55, 5.5, -1.02, RED, 0.06, 1.5, 0.25, 3)
    k.skull((-0.98, -0.98, 5.62), 1.3)
    k.done()


# ---- the Concord's ----
def orbit_star(k, at, rad, way=(0, -1, 0), sheet=GOLD):
    """The Concord's mark: a four-pointed star inside a ring, a small body on it."""
    c, w = Vector(at), Vector(way).normalized()
    side = w.cross(Vector((0, 0, 1)))
    side = side.normalized() if side.length > 0.1 else Vector((1, 0, 0))
    up = side.cross(w)
    ring = [c + (side * math.cos(t) + up * math.sin(t)) * rad for t in [2 * math.pi * i / 28 for i in range(29)]]
    k.tube(ring, rad * 0.055, sheet, 8)
    pts = []
    for i in range(8):
        t = math.pi / 4 * i
        d = rad * (0.78 if i % 2 == 0 else 0.2)
        pts.append(c + side * math.cos(t) * d + up * math.sin(t) * d)
    tip = c + w * rad * 0.14
    for a, b in zip(pts, pts[1:] + pts[:1]):
        k.poly([a, b, tip], sheet)
        k.poly([b, a, c - w * rad * 0.06], sheet)
    k.lump(c + (side * 0.707 + up * 0.707) * rad, (rad * 0.13,) * 3, sheet, 0, 0, 2)


@kit
def TW_Monument():
    k = K("TW_Monument")
    for h0, h1, d in ((0, 0.18, 1.45), (0.18, 0.36, 1.2), (0.36, 1.05, 0.8)):
        k.box((-d, -d, h0), (d, d, h1), MARBLE, 0.02)
    k.box((-0.86, -0.86, 1.05), (0.86, 0.86, 1.17), WHITE, 0.03)
    for s in (0, 90, 180, 270):
        m = rz(s)
        k.box((-0.55, -0.83, 0.5), (0.55, -0.79, 0.92), DARK, 0.01, m, (0, 0, 0.7))
        for x in (-0.5, 0.5):
            k.bolt(m @ Vector((x, -0.83, 0.55)), m @ Vector((0, -1, 0)), 0.02, GOLD)
    k.pole((0, 0, 1.15), (0, 0, 2.0), 0.13, WHITE, 16, 0, 0.6)
    c = Vector((0, 0, 2.95))
    for tilt, rad in ((0, 1.05), (58, 0.9)):
        m = ry(tilt) @ rx(12)
        k.tube([c + m @ Vector((math.cos(t) * rad, 0, math.sin(t) * rad)) for t in [2 * math.pi * i / 48 for i in range(49)]], 0.05, GOLD, 10)
    orbit_star(k, c, 0.5)
    k.lump(c + Vector((0.74, 0.0, 0.74)), (0.13,) * 3, WHITE, 0, 0, 3)
    for s in (-1, 1):  # low lights in the steps
        for t in (-0.7, 0.7):
            k.box((t - 0.2, s * 1.21 - 0.012, 0.23), (t + 0.2, s * 1.21 + 0.012, 0.30), WARM, 0)
    k.done()


@kit
def TW_LampPylon():
    k = K("TW_LampPylon")
    k.box((-0.2, -0.2, 0), (0.2, 0.2, 0.16), CONCRETE, 0.02)
    k.box((-0.13, -0.09, 0.16), (0.13, 0.09, 3.15), WHITE, 0.025)
    k.box((-0.04, -0.105, 0.35), (0.04, 0.105, 3.05), DARK, 0.008)
    for z in (0.5, 1.35, 2.2):
        k.box((-0.138, -0.098, z), (0.138, 0.098, z + 0.018), GREY, 0.002)
    k.box((-0.24, -0.2, 3.15), (0.24, 0.2, 3.22), WHITE, 0.02)
    k.box((-0.17, -0.14, 3.22), (0.17, 0.14, 3.46), WARM, 0.01)
    for x in (-0.17, 0, 0.17):
        for s in (-1, 1):
            k.box((x - 0.012, s * 0.15 - 0.008, 3.22), (x + 0.012, s * 0.15 + 0.008, 3.46), DARK, 0.002)
    k.box((-0.27, -0.23, 3.46), (0.27, 0.23, 3.56), WHITE, 0.03)
    k.box((-0.08, -0.115, 0.9), (0.08, -0.1, 1.15), GREY, 0.004)
    k.bolts([(-0.065, -0.115, 0.92), (0.065, -0.115, 0.92), (-0.065, -0.115, 1.13), (0.065, -0.115, 1.13)], rad=0.008)
    k.done()


@kit
def TW_BannerMast():
    k = K("TW_BannerMast")
    k.box((-0.26, -0.26, 0), (0.26, 0.26, 0.3), MARBLE, 0.02)
    k.box((-0.19, -0.19, 0.3), (0.19, 0.19, 0.42), WHITE, 0.02)
    k.pole((0, 0, 0.42), (0, 0, 5.2), 0.05, GREY, 14, 0, 0.7)
    for z in (0.6, 2.4, 4.9):
        k.disc((0, 0, z), (0, 0, 1), 0.075, 0.07, GOLD, 16)
    k.pole((-0.42, -0.08, 4.75), (0.42, -0.08, 4.75), 0.022, GREY, 10)
    for x in (-0.42, 0.42):
        k.lump((x, -0.08, 4.75), (0.04,) * 3, GOLD, 0, 0, 2)
    k.cloth(-0.36, 0.36, 1.9, 4.74, -0.09, RED, 0.09, 1.6, 0.0, 2, 12, 16)
    for x in (-0.31, 0.31):
        k.cloth(x - 0.022, x + 0.022, 1.95, 4.72, -0.105, GOLD, 0.09, 1.6, 0, 2, 2, 16)
    orbit_star(k, (0, -0.15, 3.65), 0.24)
    orbit_star(k, (0, 0, 5.42), 0.17)
    k.done()


@kit
def TW_StonePlanter():
    k = K("TW_StonePlanter")
    r = k.r
    for a, b in (((-0.46, -0.38), (0.46, -0.28)), ((-0.46, 0.28), (0.46, 0.38)), ((-0.46, -0.3), (-0.36, 0.3)), ((0.36, -0.3), (0.46, 0.3))):
        k.box((a[0], a[1], 0), (b[0], b[1], 0.55), MARBLE, 0.015)
    k.box((-0.49, -0.41, 0.0), (0.49, 0.41, 0.07), CONCRETE, 0.01)
    k.box((-0.37, -0.29, 0.1), (0.37, 0.29, 0.49), MUD, 0)
    k.box((-0.2, -0.39, 0.2), (0.2, -0.375, 0.34), DARK, 0.003)
    k.lump((0, 0, 0.72), (0.34, 0.26, 0.28), LEAF, 0.15, 1, 3)
    for i in range(110):  # clipped, but it is a living bush
        t, h = r.uniform(0, 6.283), r.uniform(-0.55, 1)
        q = math.sqrt(max(0, 1 - h * h))
        n = Vector((math.cos(t) * q, math.sin(t) * q, h))
        k.blade(Vector((n.x * 0.33, n.y * 0.25, 0.72 + n.z * 0.27)), n + Vector((r.uniform(-0.8, 0.8), r.uniform(-0.8, 0.8), 0.3)), r.uniform(0.07, 0.12), 0.045, LEAF, 0.4, 2)
    k.done()


@kit
def TW_SupplyCrate():
    k = K("TW_SupplyCrate")
    k.box((-0.44, -0.34, 0.06), (0.44, 0.34, 0.72), WHITE, 0.03)
    k.box((-0.46, -0.36, 0.5), (0.46, 0.36, 0.56), GREY, 0.008)
    k.box((-0.4, -0.3, 0), (0.4, 0.3, 0.07), RUBBER, 0.01)
    for x in (-0.3, 0.3):
        k.box((x - 0.035, -0.365, 0.05), (x + 0.035, 0.365, 0.745), DARK, 0.008)
        k.box((x - 0.05, -0.385, 0.44), (x + 0.05, -0.355, 0.6), GREY, 0.006)
    k.box((-0.13, -0.352, 0.2), (0.13, -0.338, 0.42), RED, 0.003)
    orbit_star(k, (0, -0.36, 0.31), 0.075)
    for s in (-1, 1):
        k.tube([(s * 0.445, -0.1, 0.6), (s * 0.485, -0.09, 0.6), (s * 0.485, 0.09, 0.6), (s * 0.445, 0.1, 0.6)], 0.012, GREY, 7, True)
    k.box((-0.38, -0.28, 0.72), (0.12, 0.2, 1.05), GREY, 0.02, rz(8))
    k.box((-0.4, -0.3, 0.9), (0.14, 0.22, 0.93), DARK, 0.004, rz(8), (-0.13, -0.04, 0.9))
    k.done()


@kit
def TW_WatchConcord():
    """Two metres square, seven high: a white shaft, a gallery of dark glass, a lamp and the mark."""
    k = K("TW_WatchConcord")
    k.box((-0.98, -0.98, 0), (0.98, 0.98, 0.5), CONCRETE, 0.04)
    k.box((-0.8, -0.8, 0.5), (0.8, 0.8, 4.6), WHITE, 0.08)
    for t in range(4):
        m = rz(90 * t)
        o = (0, 0, 0)
        for x in (-0.62, 0.62):
            k.box((x - 0.07, -0.9, 0.5), (x + 0.07, -0.78, 4.6), WHITE, 0.02, m, o)
        k.box((-0.4, -0.815, 0.7), (0.4, -0.78, 4.3), GREY, 0.01, m, o)
        for i in range(6):
            k.box((-0.4, -0.83, 0.95 + i * 0.6), (0.4, -0.8, 0.975 + i * 0.6), DARK, 0.002, m, o)
        k.box((-0.05, -0.83, 3.3), (0.05, -0.81, 4.0), WARM, 0, m, o)
        # The gallery.
        k.box((-1.08, -1.12, 4.6), (1.08, -0.6, 4.78), WHITE, 0.03, m, o)
        k.plate([m @ Vector(p) for p in ((-0.98, -1.0, 4.95), (0.98, -1.0, 4.95), (1.06, -1.1, 5.75), (-1.06, -1.1, 5.75))], 0.03, DARK)
        k.box((-1.05, -1.07, 4.78), (1.05, -0.93, 4.98), WHITE, 0.02, m, o)
        for x in (-1.0, -0.33, 0.33, 1.0):
            a, b = m @ Vector((x * 0.98, -1.03, 4.95)), m @ Vector((x * 1.06, -1.13, 5.78))
            k.pole(a, b, 0.035, WHITE, 6)
        k.box((-1.2, -1.24, 5.75), (1.2, -0.5, 5.95), WHITE, 0.04, m, o)
        k.box((-0.9, -1.25, 5.82), (0.9, -1.235, 5.87), GOLD, 0.002, m, o)
    k.box((-0.7, -0.7, 5.9), (0.7, 0.7, 6.15), GREY, 0.05)
    k.box((-0.35, -0.35, 6.15), (0.35, 0.35, 6.4), WARM, 0.02)
    k.box((-0.42, -0.42, 6.4), (0.42, 0.42, 6.48), WHITE, 0.02)
    k.pole((0.3, 0.3, 6.4), (0.3, 0.3, 7.6), 0.02, GREY, 8)
    orbit_star(k, (0, -0.93, 4.25), 0.22)
    k.done()
