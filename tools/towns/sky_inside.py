"""The insides of the towns in the air (docs/design/sky-towns.md). RT_But_I_*: the Weather Office, cream boards under planed planks, charts, ledgers,
glasses. RT_Ser_I_*: the Pantiles, limewash over a foot of glazed scales, warm slabs to lie on, shelves of test tiles. How they lie: interiors.py."""
import math
import random

from mathutils import Vector

import detail as D
from interiors import IN, TAU, book, bowl, paper, shelf, tin
from kit import (BEAM, BRASS, BURNT, CLAY, CLOTH, FADED, FIRE, FIRED, GLASS, GLAZE_BROWN, GLAZE_GOLD, GLAZE_GREEN, GREEN, IRON, K, LEAD, LIME, LINEN, PAINT_CREAM, PAINT_RED,
                 ROPE, S, SLATE, STONE, WOOD, kit, ry)
from sky import scale, scale_band, slit, spiral

RIGHT, DOWN, OUT = Vector((1, 0, 0)), Vector((0, 0.02, -1)).normalized(), Vector((0, -1, 0))


# ---- the Weather Office ----
def panels(k, x0, x1, seed, z0=0.0, z1=2.98, rail=1.12):
    """Tongued boards painted cream up to the rail, scuffed; planed planks lie across above it."""
    r = random.Random(seed)
    k.box((x0, -0.006, z0), (x1, 0, z1), BEAM, 0)
    if z0 < rail:
        low = min(rail, z1)
        n = max(1, round((x1 - x0) / 0.125))
        w = (x1 - x0) / n
        for i in range(n):
            k.box((x0 + w * i + 0.0015, -0.026 - r.uniform(0, 0.003), z0), (x0 + w * (i + 1) - 0.0015, -0.006, low), WOOD if r.random() < 0.06 else PAINT_CREAM, 0.004)
        if z0 <= 0:
            k.box((x0, -0.04, 0), (x1, 0, 0.14), BEAM, 0.006)
    if z1 > rail:
        z, i = max(rail, z0), 0
        while z < z1 - 0.03:
            top = min(z1, z + r.choice((0.17, 0.2, 0.23)))
            cut = x0 + (x1 - x0) * r.uniform(0.3, 0.7)
            for a, b in ((x0, cut), (cut, x1)) if x1 - x0 > 0.6 and i % 2 else ((x0, x1),):
                k.box((a + 0.001, -0.022 - r.uniform(0, 0.005), z + 0.002), (b - 0.001, -0.006, top - 0.002), WOOD, 0.004)
                k.bolts([(q, -0.028, (z + top) / 2) for q in (a + 0.04, b - 0.04)], rad=0.005, sheet=BRASS)
            z, i = top, i + 1
        if z0 < rail:
            k.box((x0, -0.055, rail - 0.03), (x1, 0, rail + 0.03), BEAM, 0.008)


def ball(k, at, rad, sheet=GLASS):
    k.lump(at, (rad, rad, rad), sheet, 0.0, 1, 3)


@kit
def RT_But_I_Wall():
    k = K("RT_But_I_Wall_A", 1)
    panels(k, -0.5, 0.5, 1)
    k.done()
    k = K("RT_But_I_Wall_B", 2)  # a rail of pegs, somebody's scarf and glasses for looking far
    panels(k, -0.5, 0.5, 2)
    k.box((-0.46, -0.05, 1.72), (0.46, -0.02, 1.82), BEAM, 0.008)
    for i in range(5):
        k.pole((-0.36 + 0.18 * i, -0.04, 1.76), (-0.36 + 0.18 * i, -0.13, 1.79), 0.011, WOOD, 8)
    k.tube([(-0.18, -0.11, 1.8), (-0.21, -0.12, 1.6), (-0.14, -0.1, 1.42)], 0.007, ROPE, 6, True)
    k.tube([(-0.18, -0.11, 1.8), (-0.12, -0.12, 1.6), (-0.1, -0.1, 1.42)], 0.007, ROPE, 6, True)
    for x in (-0.155, -0.085):
        k.pole((x, -0.085, 1.42), (x, -0.085, 1.3), 0.028, IRON, 14, 0.0, 1.25)
        k.disc((x, -0.085, 1.3), (0, 0, -1), 0.03, 0.002, GLASS, 14)
    k.box((-0.13, -0.095, 1.35), (-0.11, -0.075, 1.4), BRASS, 0.004)
    k.grid(lambda u, v: Vector((0.18 + 0.05 * math.sin(v * 0.4) + (u / 6 - 0.5) * (0.07 + 0.014 * v), -0.075 - 0.02 * math.cos(u * 1.6 + v * 0.3), 1.0 + 0.8 * v / 10)), 6, 10, PAINT_RED)
    k.done()


@kit
def RT_But_I_Window():
    k = K("RT_But_I_Window", 3)
    panels(k, -0.5, 0.5, 3, 0, 1.02)
    panels(k, -0.5, 0.5, 4, 2.1, 2.98)
    for s in (-1, 1):
        panels(k, *sorted((s * 0.36, s * 0.5)), 6 + s, 1.02, 2.1, 0.0)
    k.box((-0.36, -0.008, 1.05), (0.36, -0.002, 2.08), GLASS, 0)
    D.surround(k, -0.34, 0.34, 1.06, 2.06, 0.05, 0.0, 0.05, PAINT_CREAM, 0.006)
    k.box((-0.011, -0.03, 1.06), (0.011, 0, 2.06), PAINT_CREAM, 0.003)
    k.box((-0.34, -0.03, 1.54), (0.34, 0, 1.565), PAINT_CREAM, 0.003)
    k.box((-0.44, -0.2, 1.0), (0.44, 0, 1.04), WOOD, 0.008)
    k.turned((-0.24, -0.11, 1.04), [(0.06, 0), (0.062, 0.015), (0.03, 0.03), (0.012, 0.045), (0.012, 0.1)], BRASS, 18)  # a weather glass on its stand
    ball(k, (-0.24, -0.11, 1.2), 0.062)
    book(k, 0.1, -0.16, 1.04, 0.03, 0.12, 0.2, FADED, 3)
    book(k, 0.14, -0.16, 1.04, 0.035, 0.12, 0.18, BURNT, 5)
    k.done()


@kit
def RT_But_I_Door():
    k = K("RT_But_I_Door", 4)
    panels(k, -0.5, 0.5, 5, 2.27, 2.98)
    for s in (-1, 1):
        k.box((s * 0.455 - 0.045, -0.07, 0), (s * 0.455 + 0.045, 0, 2.2), BEAM, 0.01)
    k.box((-0.5, -0.09, 2.18), (0.5, 0, 2.3), BEAM, 0.012)
    D.arc(k, (0, 2.62), 0.15, 0, 360, 0.02, 0.03, 0.05, BRASS, 28)  # the clock everybody goes by
    k.disc((0, -0.034, 2.62), (0, -1, 0), 0.15, 0.004, LINEN, 28)
    for a, long in ((60, 0.075), (-35, 0.115)):
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
        k.pole((0, -0.046, 2.62), (c * long, -0.046, 2.62 + s * long), 0.005, IRON, 6)
    for i in range(12):
        a = TAU * i / 12
        k.bolt((math.cos(a) * 0.125, -0.04, 2.62 + math.sin(a) * 0.125), (0, -1, 0), 0.006, IRON)
    k.done()


@kit
def RT_But_I_Corner():
    k = K("RT_But_I_Corner", 5)
    panels(k, 0.0, IN, 7)
    k.place(lambda: panels(k, -IN, 0, 8), 90)
    k.box((0.0, -0.07, 0), (0.07, 0.0, 2.98), BEAM, 0.012)
    k.done()


@kit
def RT_But_I_Stand():
    k = K("RT_But_I_Ledgers", 6)  # every day since the ships stopped, bound by the month
    r = k.r
    for x in (-0.47, 0.44):
        k.box((x, -0.32, 0), (x + 0.03, 0, 2.02), BEAM, 0.006)
    for j, z in enumerate((0.1, 0.56, 1.0, 1.42, 1.86)):
        shelf(k, z, -0.32, WOOD, 0.028, -0.44, 0.44, False)
        x = -0.43
        while x < 0.36 and j < 4:
            if r.random() < 0.12:
                x += 0.1
                continue
            w, h = r.uniform(0.028, 0.055), r.uniform(0.25, 0.33)
            book(k, x, -0.27 + r.uniform(0, 0.03), z, w, 0.22, h, (BURNT, FADED, GREEN, CLOTH, BURNT)[(j + int(x * 9)) % 5], r.choice((0, 0, 0, 2.5)))
            x += w + 0.003
    for i in range(6):
        k.pole((-0.34 + 0.065 * i, -0.3, 1.93), (-0.33 + 0.065 * i, -0.02, 1.93), 0.024, LINEN, 10)
    tin(k, (0.25, -0.16, 1.86), 0.05, 0.1, BRASS)
    k.done()
    k = K("RT_But_I_Chart", 7)  # today's weather, with string from wind to wind
    k.box((-0.47, -0.05, 0.86), (0.47, -0.005, 2.02), BEAM, 0.01)
    k.box((-0.43, -0.056, 0.9), (0.43, -0.045, 1.98), SLATE, 0)
    paper(k, -0.05, 1.5, 0.66, 0.8, 0.06, 1.0, LINEN, 3)
    paper(k, 0.28, 1.08, 0.24, 0.3, 0.068, -5, LINEN, 4)
    paper(k, -0.3, 1.04, 0.2, 0.2, 0.066, 4, FADED, 5)
    for ring in range(4):  # lines of equal pressure
        k.tube([(-0.08 + math.cos(TAU * i / 26) * (0.07 + 0.055 * ring) * (1.25 + 0.12 * math.sin(3 * TAU * i / 26)), -0.066, 1.55 + math.sin(TAU * i / 26) * (0.06 + 0.05 * ring)) for i in range(27)], 0.0022, PAINT_RED if ring == 0 else BURNT, 4)
    pins = [(-0.3, 1.78), (-0.02, 1.62), (0.2, 1.74), (0.24, 1.36), (-0.12, 1.3)]
    for p in pins:
        k.lump((p[0], -0.078, p[1]), (0.011, 0.011, 0.011), PAINT_RED, 0, 1, 2)
    k.tube([(x, -0.076, z) for x, z in pins], 0.0022, ROPE, 4, True)
    k.box((-0.45, -0.17, 0.82), (0.45, -0.0, 0.86), WOOD, 0.006)
    for i in range(4):
        k.pole((-0.3 + 0.07 * i, -0.12, 0.868), (-0.25 + 0.07 * i, -0.06, 0.868), 0.007, (LINEN, PAINT_RED, LINEN, SLATE)[i], 6)
    k.done()
    k = K("RT_But_I_Glasses", 8)  # instruments: a barometer, a dry and a wet thermometer, a tube of rain
    k.box((-0.4, -0.04, 1.1), (0.4, -0.005, 1.95), WOOD, 0.012)
    D.arc(k, (0.0, 1.64), 0.17, 0, 360, 0.03, 0.04, 0.075, BRASS, 32)
    k.disc((0.0, -0.045, 1.64), (0, -1, 0), 0.165, 0.004, LINEN, 32)
    for i in range(24):
        a = math.radians(-60 + 300 * i / 23)
        k.pole((math.cos(a) * 0.125, -0.051, 1.64 + math.sin(a) * 0.125), (math.cos(a) * (0.15 if i % 4 else 0.14), -0.051, 1.64 + math.sin(a) * (0.15 if i % 4 else 0.14)), 0.0022, IRON, 4)
    k.pole((-0.04, -0.056, 1.6), (0.08, -0.056, 1.73), 0.005, IRON, 6)
    for x in (-0.29, 0.29):
        k.box((x - 0.045, -0.055, 1.24), (x + 0.045, -0.035, 1.86), PAINT_CREAM, 0.006)
        k.pole((x, -0.066, 1.3), (x, -0.066, 1.82), 0.007, GLASS, 8)
        k.pole((x, -0.066, 1.3), (x, -0.066, 1.5 + 0.1 * (x > 0)), 0.004, PAINT_RED, 6)
        k.lump((x, -0.066, 1.29), (0.014, 0.014, 0.018), PAINT_RED, 0, 1, 2)
        for i in range(9):
            k.box((x + 0.012, -0.058, 1.34 + 0.05 * i), (x + (0.034 if i % 2 else 0.026), -0.054, 1.343 + 0.05 * i), IRON, 0)
    k.box((-0.38, -0.2, 1.1), (0.38, 0, 1.13), WOOD, 0.006)
    for i, x in enumerate((-0.2, -0.07, 0.07)):
        k.turned((x, -0.1, 1.13), [(0.035, 0), (0.036, 0.12), (0.034, 0.12), (0.032, 0.01)], GLASS, 16)
        k.turned((x, -0.1, 1.132), [(0.03, 0), (0.03, 0.02 + 0.025 * i), (0.001, 0.02 + 0.025 * i)], GLASS, 14)
    k.done()


@kit
def RT_But_I_Hung():
    k = K("RT_But_I_Hung_Floats", 9)  # paper balloons and glass floats: what goes up and what came down
    for i, (x, z, rad) in enumerate(((-0.3, 2.36, 0.095), (0.05, 2.45, 0.075), (0.33, 2.33, 0.11))):
        k.pole((x, 0, 2.72), (x, 0, z + rad), 0.004, ROPE, 5)
        ball(k, (x, 0, z), rad, (GLASS, LINEN, PAINT_RED)[i])
        for q in range(6):  # its net
            a = TAU * q / 6
            k.tube([(x + math.cos(a) * math.sin(math.pi * t / 8) * (rad + 0.004), math.sin(a) * math.sin(math.pi * t / 8) * (rad + 0.004), z + math.cos(math.pi * t / 8) * (rad + 0.004)) for t in range(9)], 0.0032, ROPE, 4)
        k.tie((x, 0, z + rad), (0, 0, 1), 0.01, 3)
    k.done()


# ---- the Pantiles ----
def limed(k, x0, x1, seed, z0=0.0, z1=2.98, scales=True, rope=True):
    """Limewash with the hand still in it over a foot of glazed scales, a clay rope between."""
    k.skin(x0, x1, z0, z1, 0.014, LIME, max(2, round((x1 - x0) * 10)), max(3, round((z1 - z0) * 8)), 0.011, seed)
    if scales and z0 <= 0:
        k.box((x0, -0.05, 0), (x1, 0, 0.13), STONE, 0.012)
        w = 0.166
        scale_band(k, x0, x1, 0.12, 6, -0.022, lambda i, j: GLAZE_GOLD if (i + j * 2) % 11 == 0 else GLAZE_BROWN if (i + j) % 5 == 0 else GLAZE_GREEN, w=w, seed=seed)
        n = max(2, round((x1 - x0) * 16))
        if rope:
            for s, sheet in ((1, CLAY), (-1, FIRED)):
                k.tube([(x0 + (x1 - x0) * i / n, -0.035 - s * 0.01 * math.cos(i * math.pi / 2), 0.87 + s * 0.01 * math.sin(i * math.pi / 2)) for i in range(n + 1)], 0.021, sheet, 7)


@kit
def RT_Ser_I_Wall():
    k = K("RT_Ser_I_Wall_A", 1)
    limed(k, -0.5, 0.5, 1)
    k.done()
    k = K("RT_Ser_I_Wall_B", 2)  # a shelf in the clay with a lamp on it, a coil over that
    limed(k, -0.5, 0.5, 2)
    k.box((-0.2, -0.17, 1.3), (0.2, 0, 1.34), FIRED, 0.012)
    for s in (-1, 1):
        k.tube([(s * 0.14, -0.02, 1.12), (s * 0.14, -0.1, 1.17), (s * 0.14, -0.14, 1.3)], 0.022, FIRED, 8, True)
    k.turned((0, -0.09, 1.34), [(0.05, 0), (0.07, 0.03), (0.09, 0.05), (0.082, 0.05), (0.05, 0.03)], GLAZE_BROWN, 18)
    k.lump((0.04, -0.09, 1.405), (0.011, 0.011, 0.024), FIRE, 0, 0, 2)
    spiral(k, (0, 1.86), 0.24, 3.0, 0.024, -0.02, FIRED)
    k.done()


@kit
def RT_Ser_I_Window():
    k = K("RT_Ser_I_Window", 3)
    limed(k, -0.5, 0.5, 3, 0, 0.78, False)
    k.box((-0.5, -0.05, 0), (0.5, 0, 0.13), STONE, 0.012)
    scale_band(k, -0.5, 0.5, 0.12, 5, -0.022, seed=3)
    limed(k, -0.5, 0.5, 4, 2.36, 2.98)
    for s in (-1, 1):
        limed(k, *sorted((s * 0.27, s * 0.5)), 5 + s, 0.78, 2.36)
    slit(k, 0.78, 2.36, 0.2, 0.27, FIRED, GLASS, -0.075)
    k.turned((0.36, -0.11, 0.0), [(0.08, 0), (0.12, 0.12), (0.12, 0.24), (0.07, 0.36), (0.08, 0.4), (0.06, 0.4)], GLAZE_GREEN, 18)
    k.done()


@kit
def RT_Ser_I_Door():
    k = K("RT_Ser_I_Door", 4)
    limed(k, -0.5, 0.5, 6, 2.3, 2.98)
    n = 40
    for s in (-1, 1):
        k.turned((s * 0.46, -0.045, 0), [(0.05, 0), (0.05, 0.1), (0.035, 0.13), (0.032, 2.2)], FIRED, 12)
        k.tube([(s * 0.46 + math.cos(TAU * 5 * i / n) * 0.03, -0.047 + math.sin(TAU * 5 * i / n) * 0.03, 0.15 + 2.0 * i / n) for i in range(n + 1)], 0.017, CLAY, 7, True)
    k.box((-0.5, -0.09, 2.2), (0.5, 0, 2.32), FIRED, 0.014)
    for i in range(6):
        scale(k, Vector((-0.415 + 0.166 * i, -0.09, 2.3)), (RIGHT, DOWN, OUT), 0.16, 0.17, 0.012, (GLAZE_GREEN, GLAZE_BROWN, GLAZE_GOLD)[i % 3])
    k.done()


@kit
def RT_Ser_I_Corner():
    k = K("RT_Ser_I_Corner", 5)
    limed(k, 0.0, IN, 7)
    k.place(lambda: limed(k, -IN, 0, 8), 90)
    k.pole((0.03, -0.03, 0), (0.03, -0.03, 2.98), 0.05, LIME, 14)
    k.done()


@kit
def RT_Ser_I_Stand():
    k = K("RT_Ser_I_Warm", 6)  # a slab with a flue under it: the best place in the house
    S.block(k, (-0.48, -0.36, 0), (0.48, -0.0, 0.4), 0.03, 0.008, FIRED)
    S.block(k, (-0.5, -0.37, 0.4), (0.5, -0.0, 0.48), 0.02, 0.006, SLATE)
    for i in range(3):
        k.disc((-0.3 + 0.3 * i, -0.362, 0.2), (0, -1, 0), 0.055, 0.004, BURNT, 16)
        D.arc(k, (-0.3 + 0.3 * i, 0.2), 0.062, 0, 360, 0.02, 0.355, 0.376, CLAY, 18)
    k.lump((-0.3, -0.18, 0.55), (0.16, 0.14, 0.075), PAINT_RED, 0.12, 3, 3)
    k.box((-0.08, -0.33, 0.482), (0.36, -0.06, 0.505), CLOTH, 0.008, ry(0.5))
    k.box((-0.06, -0.31, 0.505), (0.33, -0.08, 0.527), LINEN, 0.008, ry(-0.4))
    bowl(k, (0.42, -0.12, 0.48), 0.8, GLAZE_GOLD)
    k.done()
    k = K("RT_Ser_I_Shelf", 7)  # test tiles in rows, each with a number, and the pots they went wrong on
    r = k.r
    for x in (-0.46, 0.42):
        k.box((x, -0.3, 0), (x + 0.04, 0, 1.98), FIRED, 0.01)
    for j, z in enumerate((0.3, 0.78, 1.2, 1.6, 1.95)):
        k.box((-0.48, -0.32, z - 0.035), (0.48, 0, z), WOOD, 0.008)
        if j in (1, 3):
            for i in range(9):
                if r.random() < 0.9:
                    k.plate([(-0.39 + 0.088 * i, -0.17, z + 0.17), (-0.39 + 0.088 * i, -0.27, z + 0.004), (-0.33 + 0.088 * i, -0.27, z + 0.004), (-0.33 + 0.088 * i, -0.17, z + 0.17)], 0.012,
                            r.choice((GLAZE_GREEN, GLAZE_BROWN, GLAZE_GOLD, CLAY, FIRED)))
        else:
            for i, x in enumerate((-0.28, 0.02, 0.29)):
                s = r.uniform(0.75, 1.0) * (0.8 if j else 0.62)
                k.turned((x, -0.16, z), [(0.06 * s, 0), (0.12 * s, 0.09 * s), (0.13 * s, 0.2 * s), (0.07 * s, 0.31 * s), (0.085 * s, 0.35 * s), (0.065 * s, 0.35 * s), (0.055 * s, 0.3 * s)], (GLAZE_GREEN, CLAY, GLAZE_BROWN, GLAZE_GOLD)[(i + j) % 4], 20)
    k.done()


@kit
def RT_Ser_I_Hung():
    k = K("RT_Ser_I_Hung_Lamp", 8)
    k.pole((0, 0, 2.72), (0, 0, 2.5), 0.005, IRON, 6)
    k.turned((0, 0, 2.2), [(0.03, 0), (0.1, 0.05), (0.13, 0.14), (0.09, 0.24), (0.035, 0.3), (0.02, 0.31)], GLAZE_GOLD, 20)
    for row, (z, q) in enumerate(((2.27, 0.113), (2.34, 0.13), (2.41, 0.107))):
        for i in range(9):
            a = TAU * (i + 0.5 * (row % 2)) / 9
            k.disc((math.cos(a) * q, math.sin(a) * q, z), (math.cos(a), math.sin(a), 0), 0.013 - 0.002 * row, 0.006, FIRE, 10)
    k.done()
