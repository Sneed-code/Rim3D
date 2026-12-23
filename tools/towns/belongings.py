"""TW_*: the beds, tables and seats of the towns, each people's own make, and what fills a pirate yard. Real things in the sim:
origin in the middle of their cells, front to -Y; a bed's head is at +Y."""
import math
import random

from mathutils import Vector

import detail as D
from clan import basket, jar
from interiors import bowl, tin
from kit import (BARK, BONE, BOX, BURNT, CANE, CLAY, CLOTH, DARK, FADED, FIRE, GLASS, GOLD, GREEN, GREY, HIDE, IRON, LEAF, LINEN, LOG, MARBLE, MAT, OCHRE, PEEL, RED, REED, ROPE, RUBBER,
                 RUST, SLATE, STONE, TARP, TREAD, WHITE, WOOD, ZINC, K, kit, rx, ry, rz)

TAU = 2 * math.pi


def blanket(k, x0, x1, y0, y1, z, sheet, seed=0, drop=0.16, crumple=0.02, thick=0.03):
    """Laid over a bed: over its sides, in folds, one corner thrown back."""
    nx, ny = 22, 24
    r = random.Random(seed)
    a, b, c = r.uniform(0, 6), r.uniform(0, 6), r.uniform(0, 6)

    def at(i, j, up=0.0):
        u, v = -drop + (x1 - x0 + 2 * drop) * i / nx, (y1 - y0) * j / ny
        over = max(0.0, -u) + max(0.0, u - (x1 - x0))
        x = x0 + min(max(u, -0.012), x1 - x0 + 0.012)
        f = crumple * (math.sin(x * 11 + v * 4 + a) * math.sin(v * 7 + b) + 0.6 * math.sin(x * 5 - v * 15 + c))
        soft = min(1.0, over / 0.05)
        side = 0.02 * math.sin(v * 21 + a) * soft
        return Vector((x + (side if u > 0 else -side), y0 + v + 0.02 * math.sin(x * 9 + b), z + thick + up + max(f, -thick * 0.7) * (1 - soft) - over))
    k.grid(lambda i, j: at(i, j), nx, ny, sheet)
    for j in (0, ny):  # its hems, so that it is not paper
        k.tube([at(i, j) + Vector((0, 0, -0.004)) for i in range(nx + 1)], 0.011, sheet, 5)
    k.tube([at(0, j) for j in range(ny + 1)], 0.008, sheet, 5)
    k.tube([at(nx, j) for j in range(ny + 1)], 0.008, sheet, 5)


def pillow(k, at, size, sheet, seed=0, turn=0.0):
    w, d, h = size
    m = rz(turn)

    def pt(i, j, s):
        u, v = i / 10 * 2 - 1, j / 8 * 2 - 1
        puff = (1 - u ** 4) * (1 - v ** 4)
        pull = 1 - 0.07 * (1 - abs(u)) * abs(v) ** 6
        return Vector(at) + m @ Vector((u * w / 2 * (1 - 0.06 * (1 - v * v) * abs(u) ** 6), v * d / 2 * pull, h / 2 + s * h / 2 * puff ** 0.6 * (1 + 0.08 * math.sin(u * 5 + seed) * math.sin(v * 4))))
    k.grid(lambda i, j: pt(i, j, 1), 10, 8, sheet)
    k.grid(lambda i, j: pt(10 - i, j, -1), 10, 8, sheet)


@kit
def TW_BedClan():
    """A low frame of logs strung with cane, straw on it, a mat, hides. Somebody's beads on the post."""
    k = K("TW_BedClan")
    r = k.r
    for sx in (-1, 1):
        k.pole((sx * 0.40, -0.93, 0.24), (sx * 0.40, 0.93, 0.24), 0.045, LOG, 10, 0.006)
        for y in (-0.84, 0.84):
            D.carved(k, sx * 0.40, y, 0, 0.42 if y < 0 else 0.74, 0.05, 3 + sx + int(y * 3), bands=("ring", "zig", "ring"))
            k.tie((sx * 0.40, y - 0.07 * (1 if y > 0 else -1), 0.24), (0, 1, 0), 0.047, 4)
    for y in (-0.9, 0.9):
        k.pole((-0.45, y * 0.99, 0.29), (0.45, y * 0.99, 0.29), 0.034, BARK, 9)
    k.pole((-0.46, 0.84, 0.62), (0.46, 0.84, 0.62), 0.028, LOG, 9)
    for i in range(7):
        k.pole((-0.33 + 0.11 * i, 0.84, 0.3), (-0.33 + 0.11 * i, 0.84, 0.62), 0.013, CANE, 7)
    for i in range(17):
        k.pole((-0.42, -0.82 + i * 0.1025, 0.275), (0.42, -0.82 + i * 0.1025, 0.275), 0.02, CANE, 6)
    for i in range(90):
        s = r.choice((-1, 1))
        k.blade((s * r.uniform(0.2, 0.36), r.uniform(-0.82, 0.8), 0.3), (s, r.uniform(-0.8, 0.8), 0.05), r.uniform(0.1, 0.2), 0.012, REED, 0.35, 2)
    k.box((-0.37, -0.85, 0.29), (0.37, 0.8, 0.325), MAT, 0.012)
    blanket(k, -0.36, 0.36, -0.86, 0.36, 0.325, CLOTH, 3, 0.11, 0.016)
    blanket(k, -0.34, 0.34, -0.8, -0.05, 0.355, HIDE, 8, 0.14, 0.02, 0.04)
    for y in (0.10, 0.18):
        k.box((-0.37, y, 0.362), (0.37, y + 0.035, 0.372), RED, 0.003)
    k.pole((-0.27, 0.6, 0.40), (0.27, 0.6, 0.40), 0.085, HIDE, 14)
    for x in (-0.2, 0.2):
        k.tie((x, 0.6, 0.40), (1, 0, 0), 0.087, 3)
    for i in range(11):
        t = TAU * i / 11
        k.lump((0.40 + math.cos(t) * 0.062, 0.84 + math.sin(t) * 0.062, 0.52 - 0.04 * math.sin(t)), (0.012, 0.012, 0.012), (BONE, RED, BONE, CLAY)[i % 4], 0, i, 1)
    k.done()


@kit
def TW_TableClan():
    """Three split logs on crossed legs, and a meal nobody has cleared."""
    k = K("TW_TableClan")
    r = k.r
    for x in (-0.6, 0.6):
        for s in (-1, 1):
            k.pole((x + 0.02 * s, s * 0.62, 0), (x + 0.02 * s, -s * 0.36, 0.66), 0.045, BARK, 9)
        k.tie((x, 0.09, 0.42), (1, 0, 0), 0.075, 5)
        k.pole((x, -0.66, 0.63), (x, 0.66, 0.63), 0.045, LOG, 9)
    k.pole((-0.66, 0.09, 0.37), (0.66, 0.09, 0.37), 0.035, LOG, 9)
    for i in range(4):
        y = -0.63 + 0.42 * i
        a, b = -0.88 - r.uniform(0, 0.04), 0.88 + r.uniform(0, 0.04)
        for s in range(2):
            wave = [0.012 * math.sin(j * 1.3 + i * 2 + s) for j in range(9)]
            y0 = y - 0.20 + 0.2 * s
            for j in range(8):
                x0, x1 = a + (b - a) * j / 8, a + (b - a) * (j + 1) / 8
                k.plate([(x0, y0 + (wave[j] if s == 0 else 0), 0.745), (x1, y0 + (wave[j + 1] if s == 0 else 0), 0.745), (x1, y0 + 0.197 + (wave[j + 1] if s else 0), 0.745), (x0, y0 + 0.197 + (wave[j] if s else 0), 0.745)], 0.06, LOG)
    k.box((-0.62, -0.28, 0.745), (0.62, 0.28, 0.752), MAT, 0.002)
    for s in (-1, 1):
        k.box((-0.6, s * 0.24 - 0.015, 0.752), (0.6, s * 0.24 + 0.015, 0.755), RED, 0)
    jar(k, (0.05, 0.05, 0.752), 0.5)
    k.turned((-0.38, 0.0, 0.752), [(0.08, 0), (0.17, 0.03), (0.21, 0.07), (0.2, 0.07), (0.14, 0.035), (0.02, 0.025)], WOOD, 20)
    for i in range(11):
        t, d = i * 2.4, 0.045 * math.sqrt(i)
        k.lump((-0.38 + math.cos(t) * d, math.sin(t) * d, 0.80), (0.04, 0.036, 0.034), (OCHRE, RED, LEAF, CLAY)[i % 4], 0.12, i, 2)
    for x, y in ((-0.55, -0.5), (0.3, -0.52), (0.5, 0.48), (-0.2, 0.55), (0.72, -0.1)):
        bowl(k, (x, y, 0.746), 1.0, r.choice((CLAY, WOOD, BONE)))
        k.pole((x + 0.12, y - 0.07, 0.752), (x + 0.15, y + 0.08, 0.752), 0.006, WOOD, 6)
    k.pole((0.35, 0.12, 0.765), (0.56, 0.2, 0.765), 0.013, BONE, 7)
    basket(k, (0.62, 0.2, 0.746), 0.12, 0.09)
    k.done()


@kit
def TW_SeatClan():
    """A section of trunk with a hide over it."""
    k = K("TW_SeatClan")
    D.carved(k, 0, 0, 0, 0.42, 0.19, 5, bands=("ring", "zig", "diamond", "ring"))
    k.turned((0, 0, 0.415), [(0.2, 0), (0.215, 0.012), (0.2, 0.035), (0.12, 0.045), (0.02, 0.04)], HIDE, 22)
    r = k.r
    for i in range(16):
        t = TAU * i / 16
        k.blade((math.cos(t) * 0.2, math.sin(t) * 0.2, 0.425), (math.cos(t) * 0.35, math.sin(t) * 0.35, -1), r.uniform(0.08, 0.16), 0.05, HIDE, 0.0, 3)
    k.done()


@kit
def TW_BedPirate():
    """A cot of scaffold pipe: a stained mattress, a net under it, a crate for a cupboard."""
    k = K("TW_BedPirate")
    for sx in (-1, 1):
        k.pole((sx * 0.42, -0.95, 0.3), (sx * 0.42, 0.95, 0.3), 0.024, RUST, 10)
        for y in (-0.9, 0.9):
            k.pole((sx * 0.42, y, 0), (sx * 0.42, y, 0.62 if y < 0 else 0.86), 0.024, GREY, 10)
            k.disc((sx * 0.42, y, 0.3), (0, 0, 1), 0.04, 0.07, GREY, 8)
            k.disc((sx * 0.42, y, 0.01), (0, 0, 1), 0.045, 0.02, RUBBER, 12)
    for y, z in ((-0.9, 0.55), (0.9, 0.8), (0.9, 0.55), (-0.9, 0.3), (0.9, 0.3)):
        k.pole((-0.42, y, z), (0.42, y, z), 0.02, RUST, 9)
    for i in range(9):
        D.rope(k, (-0.42, -0.8 + 0.2 * i, 0.3), (0.42, -0.8 + 0.2 * i, 0.3), 0.03, 0.006)
    k.box((-0.39, -0.87, 0.3), (0.39, 0.87, 0.42), LINEN, 0.045)
    for i in range(8):
        k.box((-0.392, -0.8 + 0.22 * i, 0.33), (0.392, -0.765 + 0.22 * i, 0.4225), TARP, 0.01)
    blanket(k, -0.39, 0.39, -0.88, 0.28, 0.425, FADED, 5, 0.19, 0.028, 0.034)
    pillow(k, (0.02, 0.63, 0.41), (0.56, 0.34, 0.13), CLOTH, 2, 6)
    D.crate(k, (-0.15, -0.35, 0), (0.42, 0.36, 0.24), 5, PEEL, 2)
    k.lump((0.25, 0.2, 0.05), (0.05, 0.13, 0.05), RUBBER, 0.1, 2, 2)
    k.lump((0.3, 0.42, 0.05), (0.05, 0.13, 0.05), RUBBER, 0.1, 5, 2)
    D.rag(k, -0.3, 0.1, 0.35, 0.81, -0.93, TARP, 7, 3, 0.02, 1)
    k.done()


@kit
def TW_TablePirate():
    """A ship's door on two drums. Cards, bottles, a knife stuck in it, somebody's winnings."""
    k = K("TW_TablePirate")
    r = k.r
    D.drum(k, (-0.52, 0.05, 0), OCHRE, None, 0.28, 0.68, 2)
    D.drum(k, (0.52, -0.08, 0), RUST, None, 0.28, 0.68, 5)
    k.box((-0.94, -0.62, 0.68), (0.94, 0.62, 0.735), IRON, 0.02)
    for x in (-0.86, 0.86):
        for y in (-0.54, 0, 0.54):
            k.bolt((x, y, 0.735), (0, 0, 1), 0.02, RUST)
    for y in (-0.52, 0.52):
        k.box((-0.8, y - 0.02, 0.735), (0.8, y + 0.02, 0.745), RUST, 0.004)
    k.box((-0.55, -0.34, 0.735), (0.6, 0.36, 0.742), TARP, 0.003, rz(4))
    top = 0.743
    for i in range(16):
        x, y = r.gauss(0, 0.2), r.gauss(0, 0.14)
        k.box((x - 0.028, y - 0.042, top + i * 0.0006), (x + 0.028, y + 0.042, top + 0.001 + i * 0.0006), (LINEN, LINEN, FADED)[i % 3], 0, rz(r.uniform(0, 180)), (x, y, 0))
    for x, y in ((-0.6, 0.25), (0.5, 0.3), (0.62, -0.3)):
        for i in range(5):
            k.box((x - 0.028, y - 0.042, top + i * 0.001), (x + 0.028, y + 0.042, top + 0.001 + i * 0.001), LINEN, 0, rz(i * 14 - 30), (x, y - 0.05, 0))
        D.bottle(k, (x + 0.13, y + 0.06, top), r.uniform(0.9, 1.1), r.choice((GREEN, GLASS, HIDE)))
    for i in range(4):
        tin(k, (-0.25 + 0.17 * i, 0.4 + 0.03 * (i % 2), top), 0.038, 0.08, (ZINC, RUST)[i % 2])
    for i in range(22):
        x, y = -0.08 + r.gauss(0, 0.05), 0.02 + r.gauss(0, 0.05)
        k.disc((x, y, top + 0.008 + 0.0035 * (i // 5)), (r.uniform(-0.1, 0.1), r.uniform(-0.1, 0.1), 1), 0.016, 0.004, (GOLD, GREY, OCHRE)[i % 3], 10)
    k.plate([(-0.35, -0.30, 0.74), (-0.32, -0.30, 0.74), (-0.30, -0.30, 0.9), (-0.37, -0.30, 0.9)], 0.006, GREY)
    k.pole((-0.335, -0.30, 0.9), (-0.335, -0.29, 1.0), 0.014, RUBBER, 8)
    k.skull((0.3, -0.42, 0.745), 1.2, rz(-25))
    k.lump((0.3, -0.42, 0.945), (0.03, 0.03, 0.035), LINEN, 0.1, 1, 2)
    k.done()


@kit
def TW_SeatPirate():
    """A beer crate with a cushion cut from a car seat."""
    k = K("TW_SeatPirate")
    D.crate(k, (0, 0, 0), (0.42, 0.38, 0.36), 4, PEEL, 3)
    pillow(k, (0, 0, 0.36), (0.4, 0.37, 0.1), HIDE, 3, -3)
    for i in range(3):
        k.tube([(-0.12 + 0.12 * i, -0.16, 0.437), (-0.12 + 0.12 * i, 0.16, 0.437)], 0.004, RUBBER, 4)
    k.done()


@kit
def TW_BedConcord():
    """White shell, a slab of mattress, a red blanket folded to the hand's breadth."""
    k = K("TW_BedConcord")
    k.box((-0.40, -0.90, 0.0), (0.40, 0.90, 0.07), DARK, 0.01)
    k.box((-0.46, -0.96, 0.07), (0.46, 0.96, 0.25), WHITE, 0.045)
    for s in (-1, 1):
        k.box((s * 0.46 - 0.004, -0.8, 0.15), (s * 0.46 + 0.004, 0.8, 0.162), GOLD, 0)
        for y in (-0.42, 0.42):  # drawers under it
            k.box((s * 0.455 - 0.01, y - 0.36, 0.085), (s * 0.455 + 0.01, y + 0.36, 0.142), GREY, 0.006)
            k.box((s * 0.468 - 0.006, y - 0.06, 0.105), (s * 0.468 + 0.006, y + 0.06, 0.12), GOLD, 0.003)
    k.box((-0.46, 0.88, 0.2), (0.46, 0.96, 0.92), WHITE, 0.03)
    k.box((-0.36, 0.868, 0.5), (0.36, 0.885, 0.84), HIDE, 0.012)
    for i in range(1, 4):
        k.box((-0.36 + 0.18 * i - 0.003, 0.864, 0.51), (-0.36 + 0.18 * i + 0.003, 0.872, 0.83), DARK, 0)
    k.box((-0.4, 0.872, 0.87), (0.4, 0.882, 0.88), GOLD, 0)
    k.box((-0.42, -0.92, 0.24), (0.42, 0.87, 0.37), LINEN, 0.045)
    blanket(k, -0.42, 0.42, -0.93, 0.32, 0.372, SLATE, 1, 0.09, 0.004, 0.014)
    blanket(k, -0.42, 0.42, -0.72, -0.25, 0.386, RED, 6, 0.11, 0.004, 0.016)
    k.box((-0.43, 0.24, 0.378), (0.43, 0.42, 0.40), LINEN, 0.008)
    pillow(k, (0, 0.65, 0.36), (0.62, 0.34, 0.13), LINEN, 4)
    k.box((-0.2, -0.90, 0.385), (0.2, -0.76, 0.425), LINEN, 0.012)
    k.done()


@kit
def TW_TableConcord():
    """A slab of pale stone on two dark fins, places laid."""
    k = K("TW_TableConcord")
    for x in (-0.5, 0.5):
        k.box((x - 0.05, -0.5, 0.03), (x + 0.05, 0.5, 0.68), DARK, 0.014)
        k.box((x - 0.12, -0.6, 0.0), (x + 0.12, 0.6, 0.035), GREY, 0.01)
        for s in (-1, 1):
            k.box((x + s * 0.052 - 0.003, -0.42, 0.12), (x + s * 0.052 + 0.003, 0.42, 0.13), GOLD, 0)
    k.box((-0.7, -0.08, 0.5), (0.7, 0.08, 0.6), DARK, 0.012)
    k.box((-0.93, -0.8, 0.70), (0.93, 0.8, 0.755), MARBLE, 0.016)
    k.box((-0.9, -0.77, 0.68), (0.9, 0.77, 0.702), GOLD, 0.004)
    k.box((-0.2, -0.79, 0.755), (0.2, 0.79, 0.759), RED, 0.001)
    for s in (-1, 1):
        k.box((s * 0.18 - 0.004, -0.79, 0.759), (s * 0.18 + 0.004, 0.79, 0.7605), GOLD, 0)
    for x in (-0.56, 0.56):
        for y in (-0.42, 0.42):
            k.turned((x, y, 0.755), [(0.06, 0), (0.125, 0.012), (0.13, 0.018), (0.12, 0.016), (0.07, 0.007), (0.005, 0.006)], WHITE, 26)
            k.turned((x, y, 0.7655), [(0.1235, 0), (0.1235, 0.005)], GOLD, 26)
            s = 1 if x > 0 else -1
            for d in (0.16, 0.19):
                k.box((x - 0.09, y + d - 0.007, 0.755), (x + 0.09, y + d + 0.007, 0.76), GREY, 0.002)
            k.turned((x - s * 0.17, y - 0.14, 0.755), [(0.028, 0), (0.008, 0.008), (0.007, 0.06), (0.032, 0.09), (0.034, 0.14), (0.031, 0.14), (0.028, 0.095), (0.005, 0.075)], GLASS, 16)
    k.turned((0, 0.08, 0.759), [(0.05, 0), (0.09, 0.03), (0.16, 0.06), (0.165, 0.07), (0.15, 0.066), (0.05, 0.03)], SLATE, 24)
    for i in range(7):
        t = i * 2.4
        k.lump((math.cos(t) * 0.03 * i ** 0.6, 0.08 + math.sin(t) * 0.03 * i ** 0.6, 0.825), (0.036, 0.036, 0.035), (RED, OCHRE, LEAF)[i % 3], 0.05, i, 2)
    k.turned((0.02, -0.38, 0.759), [(0.05, 0), (0.06, 0.04), (0.04, 0.14), (0.025, 0.2), (0.035, 0.235), (0.02, 0.235)], WHITE, 18)
    k.done()


@kit
def TW_SeatConcord():
    """A shell of white on one dark leg, red leather in it."""
    k = K("TW_SeatConcord")
    k.disc((0, 0, 0.015), (0, 0, 1), 0.2, 0.03, DARK, 28)
    k.turned((0, 0, 0.03), [(0.1, 0), (0.035, 0.03), (0.03, 0.34), (0.08, 0.38)], GREY, 16)

    def shell(i, j, d):
        u, v = i / 14 * 2 - 1, j / 14
        if v < 0.5:
            p = Vector((u * 0.235, -0.22 + 0.84 * v * 0.95, 0.42 + 0.03 * u * u + 0.02 * (1 - 2 * v) ** 4))
            n = Vector((0, 0, 1))
        else:
            t = (v - 0.5) * 2
            p = Vector((u * (0.235 - 0.03 * t), 0.18 + 0.07 * math.sin(t * 1.4) - 0.05 * u * u * t, 0.42 + 0.03 * u * u + 0.47 * t ** 1.2))
            n = Vector((0, -1, 0.15 + 0.6 * (1 - t)))
        return p + n.normalized() * d
    k.grid(lambda i, j: shell(14 - i, j, -0.012), 14, 14, WHITE)
    k.grid(lambda i, j: shell(i, j, 0.012), 14, 14, lambda i, j: WHITE if i in (0, 13) or j in (0, 13) else RED)
    rim = [shell(i, 0, 0) for i in range(15)] + [shell(14, j, 0) for j in range(1, 15)] + [shell(i, 14, 0) for i in range(13, -1, -1)] + [shell(0, j, 0) for j in range(13, -1, -1)]
    k.tube(rim, 0.0145, WHITE, 7)
    k.done()


# ================================================================ the pirate yard
@kit
def TW_SpoolTable():
    """A cable drum on its side, what was drunk on it, dice."""
    k = K("TW_SpoolTable")
    r = k.r
    for z, rad in ((0.0, 0.44), (0.62, 0.46)):
        n = 6
        for i in range(n):
            a, b = -rad + 2 * rad * i / n + 0.004, -rad + 2 * rad * (i + 1) / n - 0.004
            ya, yb = math.sqrt(max(0.0, rad ** 2 - a * a)), math.sqrt(max(0.0, rad ** 2 - b * b))
            k.plate([(a, -ya, z + 0.045), (b, -yb, z + 0.045), (b, yb, z + 0.045), (a, ya, z + 0.045)], 0.045, WOOD)
        k.tube([(math.cos(t) * rad, math.sin(t) * rad, z + 0.022) for t in [TAU * i / 32 for i in range(33)]], 0.02, RUST, 6)
    for i in range(12):
        t = TAU * i / 12
        k.box((-0.065, 0.2, 0.04), (0.065, 0.22, 0.625), PEEL if i % 4 == 0 else WOOD, 0.004, rz(math.degrees(t)), (0, 0, 0))
    for i in range(6):
        t = TAU * i / 6 + 0.3
        k.bolt((math.cos(t) * 0.3, math.sin(t) * 0.3, 0.665), (0, 0, 1), 0.017, RUST)
    k.disc((0, 0, 0.67), (0, 0, 1), 0.06, 0.012, RUST, 14)
    top = 0.666
    for i in range(5):
        t, d = i * 1.3 + 0.4, r.uniform(0.2, 0.36)
        D.bottle(k, (math.cos(t) * d, math.sin(t) * d, top), r.uniform(0.85, 1.1), (GREEN, GLASS, HIDE)[i % 3])
    for i in range(3):
        t = i * 2 + 1.1
        tin(k, (math.cos(t) * 0.27, math.sin(t) * 0.27, top), 0.036, 0.08, (ZINC, RUST)[i % 2])
    for i in range(8):
        x, y = r.gauss(-0.05, 0.08), r.gauss(-0.1, 0.06)
        k.box((x - 0.028, y - 0.042, top + 0.001 * i), (x + 0.028, y + 0.042, top + 0.001 * i + 0.001), LINEN, 0, rz(r.uniform(0, 180)), (x, y, 0))
    for x, y in ((0.12, 0.1), (0.15, 0.07)):
        k.box((x - 0.009, y - 0.009, top), (x + 0.009, y + 0.009, top + 0.018), BONE, 0.003, rz(30), (x, y, 0))
    k.done()


@kit
def TW_DrumGrill():
    """Half a drum on legs of rebar, a car's grille over coals, meat, a bucket."""
    k = K("TW_DrumGrill")
    r = k.r
    rad, half = 0.285, 0.42
    for back in (0, 1):
        k.grid(lambda i, j: Vector((-half + 2 * half * (j if back else 6 - j) / 6, -math.cos(math.pi * i / 14) * (rad - 0.008 * back), 0.78 - math.sin(math.pi * i / 14) * (rad - 0.008 * back))), 14, 6, BURNT if back else RUST)
    for s in (-1, 1):
        k.plate([(s * half, -math.cos(math.pi * i / 12) * rad, 0.78 - math.sin(math.pi * i / 12) * rad) for i in range(13)][::s], 0.01, RUST)
        for y in (-1, 1):
            k.pole((s * 0.33, y * 0.2, 0.6), (s * 0.40, y * 0.33, 0), 0.014, RUST, 7)
        k.pole((s * 0.375, -0.29, 0.22), (s * 0.375, 0.29, 0.22), 0.01, RUST, 6)
        k.tube([(s * half, -0.29, 0.78), (-s * half, -0.29, 0.78)] if s > 0 else [(-half, 0.29, 0.78), (half, 0.29, 0.78)], 0.014, RUST, 6)
    for i in range(40):
        k.lump((r.uniform(-0.38, 0.38), r.uniform(-0.2, 0.2), 0.63 + r.uniform(0, 0.03)), (0.036, 0.03, 0.026), FIRE if i % 9 == 0 else BURNT, 0.4, i, 1)
    for i in range(15):
        y = -0.27 + 0.0386 * i
        k.pole((-0.41, y, 0.795), (0.41, y, 0.795), 0.006, GREY, 5)
    for x in (-0.38, 0.0, 0.38):
        k.pole((x, -0.29, 0.787), (x, 0.29, 0.787), 0.008, GREY, 5)
    for i, (x, y) in enumerate(((-0.27, -0.1), (-0.1, 0.09), (0.06, -0.12), (0.24, 0.05))):
        k.lump((x, y, 0.822), (0.075, 0.055, 0.022), (HIDE, RED, BURNT, HIDE)[i], 0.35, i, 2)
        k.pole((x - 0.06, y + 0.01, 0.822), (x - 0.13, y + 0.03, 0.825), 0.009, BONE, 7)
    k.pole((0.33, -0.16, 0.81), (0.62, -0.3, 0.84), 0.006, GREY, 6)
    k.turned((-0.30, -0.02, 0.0), [(0.1, 0), (0.13, 0.22), (0.135, 0.225), (0.12, 0.215)], ZINC, 18)
    for i in range(9):
        k.lump((-0.30 + r.uniform(-0.07, 0.07), -0.02 + r.uniform(-0.07, 0.07), 0.21), (0.04, 0.035, 0.03), BURNT, 0.4, i, 1)
    k.done()


@kit
def TW_Hoist():
    """2 x 2: an A-frame of scaffold pipe, an engine hanging in it, the oil under it, its parts laid out on a sheet."""
    k = K("TW_Hoist")
    r = k.r
    for s in (-1, 1):
        for y in (-1, 1):
            k.pole((s * 0.92, y * 0.82, 0), (s * 0.80, y * 0.03, 2.62), 0.038, (RUST, OCHRE)[(s + y) // 2 % 2], 12)
            k.box((s * 0.92 - 0.09, y * 0.82 - 0.09, 0), (s * 0.92 + 0.09, y * 0.82 + 0.09, 0.025), GREY, 0.005)
        k.pole((s * 0.892, -0.62, 0.62), (s * 0.892, 0.62, 0.62), 0.026, RUST, 10)
        k.disc((s * 0.80, 0, 2.6), (0, 1, 0), 0.08, 0.16, GREY, 10)
        k.tie((s * 0.892, 0.62, 0.62), (0, 1, 0), 0.04, 4)
    k.box((-0.98, -0.045, 2.6), (0.98, 0.045, 2.615), RUST, 0.003)
    k.box((-0.98, -0.045, 2.735), (0.98, 0.045, 2.75), RUST, 0.003)
    k.box((-0.98, -0.009, 2.61), (0.98, 0.009, 2.74), RUST, 0)
    k.box((-0.07, -0.08, 2.36), (0.07, 0.08, 2.6), OCHRE, 0.02)
    k.disc((0.0, -0.1, 2.48), (0, -1, 0), 0.09, 0.03, GREY, 16)
    D.chain(k, (0.0, 0, 2.36), (0.0, 0, 1.75), 0, 0.045, GREY)
    D.chain(k, (0.06, -0.09, 2.45), (0.07, -0.09, 0.95), 0, 0.03, RUST)
    for sx in (-1, 1):
        for sy in (-1, 1):
            D.chain(k, (0, 0, 1.76), (sx * 0.24, sy * 0.12, 1.42), 0, 0.03, GREY)
    # the engine
    k.box((-0.33, -0.16, 0.92), (0.33, 0.16, 1.22), IRON, 0.02)
    k.box((-0.29, -0.13, 0.76), (0.29, 0.13, 0.93), DARK, 0.03)
    for s in (-1, 1):
        k.box((-0.32, s * 0.17 - 0.08, 1.2), (0.32, s * 0.17 + 0.08, 1.4), RUST, 0.02, rx(-s * 28), (0, s * 0.12, 1.2))
        for i in range(4):
            x = -0.24 + 0.16 * i
            k.tube([(x, s * 0.24, 1.22), (x, s * 0.33, 1.14), (x + 0.04, s * 0.34, 1.0)], 0.028, BURNT, 9)
            k.tube([(x, s * 0.26, 1.38), (x + 0.02, s * 0.2, 1.47), (x * 0.4, s * 0.05, 1.49)], 0.007, RUBBER, 5)
    k.turned((0, 0, 1.36), [(0.1, 0), (0.15, 0.02), (0.15, 0.09), (0.06, 0.12)], ZINC, 20)
    for z, w in ((1.0, 0.09), (1.2, 0.06)):
        k.disc((-0.35, 0, z), (-1, 0, 0), w, 0.04, GREY, 18)
    k.tube([(-0.36, math.cos(t) * 0.085 * (1 - 0.15 * math.sin(t)), 1.1 + math.sin(t) * 0.17) for t in [TAU * i / 20 for i in range(21)]], 0.008, RUBBER, 5)
    # below it
    k.disc((0.05, 0.03, 0.004), (0, 0, 1), 0.42, 0.006, RUBBER, 26)
    k.box((-0.78, -0.62, 0.0), (0.42, -0.2, 0.008), TARP, 0.002, rz(4))
    for i in range(14):
        x, y = -0.68 + 0.16 * (i % 7) + r.uniform(-0.03, 0.03), -0.56 + 0.2 * (i // 7) + r.uniform(-0.03, 0.03)
        if i % 3 == 0:
            k.turned((x, y, 0.008), [(0.045, 0), (0.045, 0.07), (0.035, 0.07), (0.035, 0.02)], GREY, 14)
        elif i % 3 == 1:
            k.pole((x - 0.05, y, 0.025), (x + 0.05, y + 0.03, 0.025), 0.013, RUST, 8)
        else:
            k.disc((x, y, 0.018), (0, 0, 1), 0.05, 0.02, (RUST, GREY)[i % 2], 12)
    D.can(k, (0.62, -0.35, 0), GREEN, 60, 0.9)
    k.box((0.42, 0.3, 0), (0.82, 0.55, 0.2), FADED, 0.01)
    k.box((0.42, 0.3, 0.2), (0.82, 0.32, 0.4), FADED, 0.006, rx(-20), (0.6, 0.55, 0.2))
    k.done()


@kit
def TW_TarpStall():
    """3 x 2: four poles, a roof of tarps sewn together, a counter of doors with loot on it, more of it hanging."""
    k = K("TW_TarpStall")
    r = k.r
    tops = {(-1, -1): 2.45, (1, -1): 2.5, (-1, 1): 2.85, (1, 1): 2.78}
    for (sx, sy), z in tops.items():
        k.pole((sx * 1.38, sy * 0.9, 0), (sx * 1.36, sy * 0.88, z), 0.036, (RUST, WOOD)[(sx + sy) // 2 % 2], 10)
        k.tyre((sx * 1.3, sy * 0.82, 0.075), (0, 0, 1), 0.2, 0.07) if sy > 0 else k.box((sx * 1.38 - 0.1, -1.0, 0), (sx * 1.38 + 0.1, -0.8, 0.16), GREY, 0.015)
        D.tuft(k, (sx * 1.2, sy * 0.95, 0), 8, 0.18, int(sx + sy * 3))
    for a, b in (((-1, -1), (1, -1)), ((-1, 1), (1, 1)), ((-1, -1), (-1, 1)), ((1, -1), (1, 1))):
        k.pole((a[0] * 1.4, a[1] * 0.92, tops[a] - 0.06), (b[0] * 1.4, b[1] * 0.92, tops[b] - 0.06), 0.024, RUST, 8)

    def top(u, v, up=0.0):
        z = tops[-1, -1] * (1 - u) * (1 - v) + tops[1, -1] * u * (1 - v) + tops[-1, 1] * (1 - u) * v + tops[1, 1] * u * v
        sag = 0.17 * math.sin(math.pi * u) * math.sin(math.pi * v) + 0.02 * math.sin(u * 19 + v * 5) * math.sin(math.pi * v)
        return Vector((-1.47 + 2.94 * u, -0.99 + 1.98 * v, z - sag + up))
    panels = ((0, 0.36, TARP), (0.35, 0.68, FADED), (0.67, 1.0, LINEN))
    for n, (a, b, what) in enumerate(panels):
        for back in (0, 1):
            k.grid(lambda i, j: top(a + (b - a) * (10 - i if back else i) / 10, j / 16, 0.004 * n - 0.006 * back), 10, 16, what)
        if n:
            for i in range(20):  # sewn with cord
                p = top(a + 0.005, (i + 0.5) / 20, 0.016)
                k.tube([p + Vector((-0.03, -0.02, 0)), p + Vector((0.03, 0.02, 0))], 0.005, ROPE, 4)
    k.box((-0.25, -0.2, 2.5), (0.25, 0.2, 2.506), HIDE, 0, rx(7), (0, 0, 2.5))
    # a valance of rags along its front
    for i in range(6):
        D.rag(k, -1.42 + 0.48 * i, -0.98 + 0.48 * i, 2.02 + 0.03 * (i % 2), 2.42 + 0.01 * i, -0.93, (TARP, FADED, CLOTH, LINEN)[i % 4], 20 + i, 2, 0.02, 1, nz=10)
    for x in (-0.95, 0.95):
        D.drum(k, (x, -0.42, 0), (OCHRE, BOX)[x > 0], None, 0.26, 0.78, int(x * 7))
    k.box((-1.3, -0.75, 0.78), (0.02, -0.12, 0.825), PEEL, 0.01)
    k.box((0.0, -0.74, 0.79), (1.28, -0.10, 0.83), WOOD, 0.01)
    z = 0.832
    D.rag(k, -0.6, 0.35, 0.25, z, -0.752, RED, 3, 4, 0.015, 1, nz=12)
    k.box((-1.2, -0.62, z), (-0.85, -0.3, z + 0.17), GREEN, 0.01)
    k.box((-1.21, -0.63, z + 0.14), (-0.84, -0.29, z + 0.18), GREEN, 0.008)
    for i in range(9):
        tin(k, (-0.7 + 0.095 * (i % 5), -0.55 + 0.11 * (i // 5), z), 0.04, 0.1, (ZINC, RUST)[i % 2], (RED, OCHRE, None)[i % 3])
    for i in range(6):
        D.bottle(k, (-0.1 + 0.08 * i, -0.3 + 0.03 * (i % 2), z), r.uniform(0.9, 1.1), (GREEN, GLASS, HIDE)[i % 3])
    k.skull((0.55, -0.5, z), 1.4, rz(15))
    basket(k, (0.85, -0.4, z), 0.16, 0.14)
    for i in range(10):
        k.lump((0.85 + r.uniform(-0.09, 0.09), -0.4 + r.uniform(-0.09, 0.09), z + 0.14), (0.04, 0.036, 0.034), (OCHRE, RED, LEAF)[i % 3], 0.1, i, 2)
    k.box((1.05, -0.66, z), (1.24, -0.4, z + 0.12), GREY, 0.01)
    D.crate(k, (-0.75, 0.55, 0), (0.62, 0.5, 0.5), 5)
    D.crate(k, (-0.7, 0.55, 0.51), (0.46, 0.4, 0.34), -9, PEEL)
    D.crate(k, (0.0, 0.62, 0), (0.55, 0.45, 0.42), -3, PEEL)
    D.sack(k, (0.02, 0.6, 0.43), (0.18, 0.15, 0.32), CLOTH, 5)
    D.sack(k, (0.62, 0.62, 0), (0.24, 0.2, 0.46), LINEN, 9)
    k.tyre((0.95, 0.55, 0.09), (0, 0, 1), 0.3, 0.09)
    k.tyre((0.93, 0.57, 0.26), (0.05, 0, 1), 0.29, 0.085)
    for i, x in enumerate((-1.1, -0.72, 0.3, 0.72, 1.1)):  # hanging from the front rail
        if i % 2:
            D.chain(k, (x, -0.8, 2.36), (x, -0.8, 1.95), 0, 0.035, RUST)
            tin(k, (x, -0.8, 1.83), 0.07, 0.12, ZINC)
        else:
            k.pole((x, -0.8, 2.36), (x, -0.8, 2.1), 0.004, ROPE, 4)
            k.turned((x, -0.8, 1.78), [(0.02, 0), (0.06, 0.08), (0.05, 0.2), (0.015, 0.33)], (HIDE, RED, BONE)[i // 2], 10)
    k.done()


@kit
def PR_G_Plates():
    """Steel plates and duckboards thrown down where the yard turns to mud."""
    k = K("PR_G_Plates")
    k.box((-0.44, -0.40, 0), (0.30, 0.36, 0.014), TREAD, 0.003, rz(6))
    for x, y in ((-0.4, -0.36), (0.26, -0.36), (0.26, 0.32), (-0.4, 0.32)):
        k.disc((x * 1.0, y, 0.0145), (0, 0, 1), 0.017, 0.003, RUST, 10)
    k.box((0.2, -0.46, 0.003), (0.5, 0.1, 0.022), RUST, 0.003, rz(-9), (0.35, -0.2, 0))
    k.done()


@kit
def PR_G_Duckboard():
    k = K("PR_G_Duckboard")
    r = k.r
    for y in (-0.22, 0.22):
        k.box((-0.5, y - 0.03, 0), (0.5, y + 0.03, 0.03), WOOD, 0.004)
    for i in range(8):
        k.box((-0.49 + 0.124 * i, -0.32 - r.uniform(-0.02, 0.03), 0.03), (-0.39 + 0.124 * i, 0.32 + r.uniform(-0.02, 0.03), 0.048), (WOOD, WOOD, PEEL)[i % 3], 0.004, rz(r.uniform(-2, 2)), (-0.44 + 0.124 * i, 0, 0))
    k.done()


@kit
def PR_G_Oil():
    """Oil, a dropped spanner, tracks of a tyre."""
    k = K("PR_G_Oil")
    r = k.r
    for n, (x, y, rad) in enumerate(((-0.1, 0.05, 0.27), (0.2, -0.2, 0.12), (0.3, 0.18, 0.06))):
        k.poly([(x + math.cos(t) * rad * (1 + 0.25 * math.sin(t * 3 + n)), y + math.sin(t) * rad * (0.8 + 0.2 * math.cos(t * 5 + n)), 0.003) for t in [TAU * i / 26 for i in range(26)]], RUBBER)
    for i in range(11):
        k.box((-0.48 + 0.09 * i, 0.32, 0), (-0.43 + 0.09 * i, 0.46, 0.006), RUBBER, 0.002, rz(14), (-0.455 + 0.09 * i, 0.39, 0))
    k.box((0.02, -0.36, 0), (0.24, -0.335, 0.012), GREY, 0.004, rz(20), (0.1, -0.35, 0))
    k.disc((0.23, -0.30, 0.006), (0, 0, 1), 0.026, 0.012, GREY, 6)
    k.done()
