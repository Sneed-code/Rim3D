"""Concord garrison towns, CR_*: white ceramic plate on steel, dark glass, thin gold, crimson cloth, warm lamps."""
import math

from mathutils import Vector

from kit import CONCRETE, DARK, GOLD, GREY, LEAF, MARBLE, MUD, RED, RUBBER, WARM, WHITE, K, kit, rx, ry, rz
from yard import orbit_star

TOP = 3.0


def plinth(k, x0=-0.5, x1=0.5):
    k.box((x0, -0.16, 0), (x1, 0, 0.32), CONCRETE, 0.012)
    k.box((x0, -0.12, 0.32), (x1, 0, 0.36), DARK, 0.002)


def cornice(k, x0=-0.5, x1=0.5):
    k.box((x0, -0.14, 2.74), (x1, 0, TOP), WHITE, 0.02)
    k.box((x0, -0.145, 2.70), (x1, -0.1, 2.725), GOLD, 0.002)
    k.box((x0, -0.10, 2.64), (x1, 0, 2.74), DARK, 0.003)


def panel(k, x0, x1, z0, z1, deep=0.075, sheet=WHITE, bolts=True):
    """A plate that stands clear of the dark joint round it."""
    k.box((x0 + 0.008, -deep, z0 + 0.008), (x1 - 0.008, -0.012, z1 - 0.008), sheet, 0.014)
    if bolts:
        k.bolts([(x, -deep, z) for x in (x0 + 0.05, x1 - 0.05) for z in (z0 + 0.05, z1 - 0.05)], rad=0.01)


def back(k):
    k.box((-0.5, -0.02, 0.3), (0.5, 0, 2.8), DARK, 0)


@kit
def CR_Wall_A():
    k = K("CR_Wall_A")
    back(k)
    plinth(k)
    panel(k, -0.5, 0.5, 0.38, 1.3)
    panel(k, -0.5, 0.0, 1.3, 2.62)
    panel(k, 0.0, 0.5, 1.3, 2.62)
    cornice(k)
    k.done()


@kit
def CR_Wall_B():
    k = K("CR_Wall_B", 1)
    back(k)
    plinth(k)
    panel(k, -0.5, 0.22, 0.38, 2.0)
    panel(k, 0.22, 0.5, 0.38, 2.0, 0.06, GREY)
    for i in range(7):  # louvres
        k.box((0.26, -0.085, 1.45 + i * 0.07), (0.46, -0.05, 1.49 + i * 0.07), DARK, 0.004, rx(-25))
    panel(k, -0.5, 0.5, 2.0, 2.62)
    cornice(k)
    k.done()


@kit
def CR_Wall_Rib():
    """The command house's: a full-height rib, a light in its side."""
    k = K("CR_Wall_Rib", 2)
    back(k)
    plinth(k)
    for s in (-1, 1):
        panel(k, min(s * 0.5, s * 0.17), max(s * 0.5, s * 0.17), 0.38, 2.62)
    k.box((-0.13, -0.27, 0), (0.13, 0, TOP), WHITE, 0.035)
    k.box((-0.05, -0.285, 0.45), (0.05, -0.26, 2.6), GREY, 0.008)
    k.box((-0.012, -0.29, 0.6), (0.012, -0.28, 2.45), GOLD, 0.001)
    for s in (-1, 1):
        k.box((s * 0.14 - 0.01, -0.13, 0.9), (s * 0.14 + 0.01, -0.1, 2.3), WARM, 0)
    cornice(k)
    k.done()


@kit
def CR_Wall_W():
    k = K("CR_Wall_W", 3)
    back(k)
    plinth(k)
    panel(k, -0.5, 0.5, 0.38, 1.02)
    panel(k, -0.5, 0.5, 2.24, 2.62)
    for s in (-1, 1):
        panel(k, min(s * 0.5, s * 0.36), max(s * 0.5, s * 0.36), 1.02, 2.24, 0.095, WHITE, False)
    k.box((-0.35, -0.035, 1.05), (0.35, -0.03, 2.22), WARM, 0)
    # Shutters of dark glass over a lit room: light between and under them.
    for x0, x1 in ((-0.35, -0.015), (0.015, 0.35)):
        k.box((x0, -0.05, 1.16), (x1, -0.04, 2.22), DARK, 0.002)
    for i in range(5):
        k.box((-0.35, -0.062, 1.3 + i * 0.2), (0.35, -0.05, 1.312 + i * 0.2), GREY, 0.001)
    k.box((-0.4, -0.17, 0.99), (0.4, -0.02, 1.05), WHITE, 0.012)
    k.box((-0.42, -0.2, 2.2), (0.42, -0.02, 2.27), WHITE, 0.015)
    cornice(k)
    k.done()


@kit
def CR_Corner():
    k = K("CR_Corner")
    for way in (0, 1):
        def box(a0, a1, d0, d1, z0, z1, sheet, bevel):
            if way == 0:
                k.box((a0, -0.125 - d1, z0), (a1, -0.125 - d0, z1), sheet, bevel)
            else:
                k.box((-0.125 - d1, a0, z0), (-0.125 - d0, a1, z1), sheet, bevel)
        box(-0.1, 0.5, 0, 0.16, 0, 0.32, CONCRETE, 0.012)
        box(-0.1, 0.5, 0, 0.12, 0.32, 0.36, DARK, 0.002)
        box(0.13, 0.5, 0, 0.075, 0.38, 2.62, WHITE, 0.014)
        box(-0.1, 0.5, 0, 0.10, 2.64, 2.74, DARK, 0.003)
        box(-0.1, 0.5, 0.0, 0.145, 2.70, 2.725, GOLD, 0.002)
        box(-0.1, 0.5, 0, 0.14, 2.74, TOP, WHITE, 0.02)
    k.box((-0.29, -0.29, 0.3), (0.0, 0.0, 2.78), WHITE, 0.05)
    k.box((-0.33, -0.33, 0), (0.02, 0.02, 0.42), CONCRETE, 0.03)
    k.box((-0.31, -0.31, 2.72), (0.0, 0.0, 3.02), WHITE, 0.03)
    for z in (1.0, 1.9):
        k.box((-0.298, -0.298, z), (0.0, 0.0, z + 0.02), GREY, 0.002)
    k.done()


@kit
def CR_Door_A():
    k = K("CR_Door_A")
    for s in (-1, 1):
        k.box((s * 0.48 - 0.07, -0.2, 0), (s * 0.48 + 0.07, 0, 2.4), WHITE, 0.025)
        k.box((s * 0.42 - 0.008, -0.12, 0.3), (s * 0.42 + 0.008, -0.08, 2.15), WARM, 0)
    k.box((-0.55, -0.32, 2.3), (0.55, 0, 2.44), WHITE, 0.025)
    k.box((-0.4, -0.3, 2.285), (0.4, -0.1, 2.3), WARM, 0)
    panel(k, -0.5, 0.5, 2.44, 2.68)
    cornice(k)
    k.box((0.52, -0.23, 1.15), (0.6, -0.12, 1.4), DARK, 0.01)
    k.done()


@kit
def CR_Door_B():
    k = K("CR_Door_B")
    for s in (-1, 1):
        k.box((s * 0.5 - 0.1, -0.34, 0), (s * 0.5 + 0.1, 0, TOP), WHITE, 0.03)
        k.box((s * 0.5 - 0.035, -0.355, 0.4), (s * 0.5 + 0.035, -0.33, 2.7), GREY, 0.006)
        k.box((s * 0.5 - 0.01, -0.36, 0.5), (s * 0.5 + 0.01, -0.35, 2.6), GOLD, 0.001)
        k.box((s * 0.39 - 0.008, -0.2, 0.3), (s * 0.39 + 0.008, -0.15, 2.15), WARM, 0)
    k.box((-0.6, -0.36, 2.3), (0.6, 0, TOP), WHITE, 0.03)
    k.box((-0.4, -0.33, 2.285), (0.4, -0.08, 2.3), WARM, 0)
    k.box((-0.3, -0.37, 2.4), (0.3, -0.35, 2.92), DARK, 0.006)
    orbit_star(k, (0, -0.385, 2.66), 0.2)
    k.done()


@kit
def CR_Hang_Cloth():
    k = K("CR_Hang_Cloth")
    k.box((-0.33, -0.2, 2.52), (0.33, -0.15, 2.58), GREY, 0.008)
    k.cloth(-0.28, 0.28, 0.75, 2.54, -0.185, RED, 0.05, 1.5, 0, 2, 10, 12)
    for x in (-0.24, 0.24):
        k.cloth(x - 0.018, x + 0.018, 0.78, 2.53, -0.2, GOLD, 0.05, 1.5, 0, 2, 2, 12)
    orbit_star(k, (0, -0.225, 1.85), 0.17)
    k.done()


@kit
def CR_Hang_Lamp():
    k = K("CR_Hang_Lamp")
    k.box((-0.09, -0.14, 1.95), (0.09, -0.06, 2.45), GREY, 0.012)
    k.box((-0.055, -0.2, 2.0), (0.055, -0.14, 2.4), WARM, 0.01)
    for z in (1.97, 2.4):
        k.box((-0.08, -0.22, z), (0.08, -0.06, z + 0.03), WHITE, 0.008)
    k.done()


@kit
def CR_Hang_Plate():
    k = K("CR_Hang_Plate")
    k.box((-0.26, -0.1, 1.45), (0.26, -0.07, 1.95), GREY, 0.012)
    k.box((-0.21, -0.11, 1.62), (0.21, -0.098, 1.9), DARK, 0.004)
    orbit_star(k, (-0.11, -0.122, 1.76), 0.085)
    for i in range(4):
        k.box((0.0, -0.114, 1.67 + i * 0.05), (0.17 - 0.03 * (i % 2), -0.108, 1.685 + i * 0.05), GOLD, 0)
    k.bolts([(x, -0.1, z) for x in (-0.23, 0.23) for z in (1.48, 1.56)], rad=0.01)
    k.done()


@kit
def CR_Hang_Pipes():
    k = K("CR_Hang_Pipes")
    for x, rad, sheet in ((-0.12, 0.04, WHITE), (0.0, 0.028, GREY), (0.1, 0.028, GREY)):
        k.pole((x, -0.15, 0.32), (x, -0.15, 2.68), rad, sheet, 12)
        for z in (0.75, 1.6, 2.4):
            k.disc((x, -0.15, z), (0, 0, 1), rad + 0.012, 0.04, DARK, 12)
    for z in (0.9, 2.1):
        k.box((-0.2, -0.13, z), (0.18, -0.07, z + 0.04), GREY, 0.004)
    k.box((0.16, -0.22, 1.1), (0.34, -0.07, 1.45), WHITE, 0.015)
    k.box((0.2, -0.226, 1.3), (0.3, -0.218, 1.4), WARM, 0)
    k.done()


# ---- the flat roof ----
@kit
def CR_Flat():
    k = K("CR_Flat")
    k.box((-0.5, 0, 0), (0.5, 1, 0.1), CONCRETE, 0.0)
    for x0, x1 in ((-0.5, 0.0), (0.0, 0.5)):
        for y in (0.0, 0.5):
            k.box((x0 + 0.006, y + 0.006, 0.09), (x1 - 0.006, y + 0.494, 0.125), "TN_Paving", 0.006)
    k.done()


@kit
def CR_Parapet():
    k = K("CR_Parapet")
    k.box((-0.5, -0.06, -0.02), (0.5, 0.2, 0.78), WHITE, 0.015)
    k.box((-0.5, -0.1, 0.74), (0.5, 0.26, 0.86), WHITE, 0.02)
    k.box((-0.46, -0.075, 0.14), (0.46, -0.05, 0.62), GREY, 0.006)
    k.box((-0.5, -0.108, 0.785), (0.5, -0.098, 0.805), GOLD, 0)
    k.box((-0.3, -0.08, 0.34), (0.3, -0.07, 0.42), DARK, 0.002)
    k.done()


@kit
def CR_ParapetCorner():
    k = K("CR_ParapetCorner")  # its origin is the corner itself
    k.box((-0.12, -0.12, -0.05), (0.34, 0.34, 1.0), WHITE, 0.03)
    k.box((-0.16, -0.16, 1.0), (0.38, 0.38, 1.1), WHITE, 0.03)
    k.box((0.3, -0.06, 0), (1.0, 0.2, 0.78), WHITE, 0.015)
    k.box((-0.06, 0.3, 0), (0.2, 1.0, 0.78), WHITE, 0.015)
    k.box((0.3, -0.1, 0.74), (1.0, 0.26, 0.86), WHITE, 0.02)
    k.box((-0.1, 0.3, 0.74), (0.26, 1.0, 0.86), WHITE, 0.02)
    k.box((0.0, 0.0, 1.1), (0.22, 0.22, 1.24), WARM, 0.01)
    k.box((-0.03, -0.03, 1.24), (0.25, 0.25, 1.29), DARK, 0.01)
    k.done()


@kit
def CR_Tower():
    """On the command house: a second storey of glass, a white tower with the mark on all its sides, a mast."""
    k = K("CR_Tower")
    k.box((-4.2, -2.6, 0), (4.2, 2.6, 0.25), CONCRETE, 0.03)
    k.box((-3.9, -2.3, 0.25), (3.9, 2.3, 2.5), DARK, 0.02)
    k.box((-3.86, -2.33, 0.6), (3.86, -2.31, 1.0), WARM, 0)
    for i in range(14):
        x = -3.9 + i * 0.6
        for s in (-1, 1):
            k.box((x - 0.05, s * 2.36 - 0.07, 0.25), (x + 0.05, s * 2.36 + 0.07, 2.5), WHITE, 0.012)
    for i in range(8):
        y = -2.1 + i * 0.6
        for s in (-1, 1):
            k.box((s * 3.96 - 0.07, y - 0.05, 0.25), (s * 3.96 + 0.07, y + 0.05, 2.5), WHITE, 0.012)
    k.box((-4.3, -2.7, 2.5), (4.3, 2.7, 2.8), WHITE, 0.05)
    k.box((-4.31, -2.71, 2.62), (4.31, 2.71, 2.655), GOLD, 0)
    for s in (-1, 1):  # stepped shoulders
        k.box((s * 2.1 - 0.7, -1.5, 2.8), (s * 2.1 + 0.7, 1.5, 3.9), WHITE, 0.06)
        k.box((s * 2.1 - 0.5, -1.53, 3.0), (s * 2.1 + 0.5, -1.49, 3.6), GREY, 0.01)
        for i in range(4):
            k.box((s * 2.1 - 0.45, -1.56, 3.08 + i * 0.13), (s * 2.1 + 0.45, -1.52, 3.13 + i * 0.13), DARK, 0.004, rx(-20))
    k.box((-1.45, -1.45, 2.8), (1.45, 1.45, 7.6), WHITE, 0.1)
    for t in range(4):
        m, o = rz(90 * t), (0, 0, 0)
        k.box((-0.8, -1.49, 3.1), (0.8, -1.42, 7.3), GREY, 0.015, m, o)
        for x in (-1.12, 1.12):
            k.box((x - 0.14, -1.62, 2.8), (x + 0.14, -1.4, 7.9), WHITE, 0.04, m, o)
            k.box((x - 0.015, -1.635, 3.2), (x + 0.015, -1.61, 7.5), GOLD, 0, m, o)
        for i in range(5):
            k.box((-0.7, -1.52, 3.35 + i * 0.36), (0.7, -1.47, 3.55 + i * 0.36), DARK, 0.004, m, o)
            k.box((-0.7 + 0.2 * (i % 3), -1.525, 3.37 + i * 0.36), (-0.35 + 0.28 * (i % 3), -1.515, 3.53 + i * 0.36), WARM, 0, m, o)
        k.disc(m @ Vector((0, -1.5, 6.15)), m @ Vector((0, 1, 0)), 0.72, 0.06, DARK, 28)
        orbit_star(k, m @ Vector((0, -1.58, 6.15)), 0.6, m @ Vector((0, -1, 0)))
    k.box((-1.65, -1.65, 7.6), (1.65, 1.65, 7.85), WHITE, 0.05)
    k.box((-1.1, -1.1, 7.85), (1.1, 1.1, 8.5), GREY, 0.05)
    k.box((-0.8, -0.8, 8.5), (0.8, 0.8, 8.75), WARM, 0.02)
    k.box((-0.9, -0.9, 8.75), (0.9, 0.9, 8.9), WHITE, 0.03)
    k.pole((0, 0, 8.9), (0, 0, 12.2), 0.06, GREY, 12, 0, 0.4)
    for z in (9.8, 10.6, 11.3):
        k.disc((0, 0, z), (0, 0, 1), 0.16 - (z - 9.8) * 0.05, 0.05, GOLD, 16)
    k.done()


@kit
def CR_Top_Stack():
    k = K("CR_Top_Stack")
    k.box((-1.7, -1.7, 0), (1.7, 1.7, 0.3), CONCRETE, 0.03)
    k.turned((0, 0, 0.3), [(1.5, 0), (1.5, 0.5), (1.32, 0.7), (1.05, 1.7), (1.0, 2.6), (1.12, 3.1), (1.2, 3.15), (1.2, 3.3), (1.0, 3.3), (0.92, 2.9)], WHITE, 32)
    k.disc((0, 0, 3.25), (0, 0, 1), 0.95, 0.05, DARK, 28)
    for i in range(12):
        t = i / 12 * 6.283
        a = Vector((math.cos(t), math.sin(t), 0))
        k.pole(a * 1.54 + Vector((0, 0, 0.3)), a * 1.08 + Vector((0, 0, 2.7)), 0.035, GREY, 7)
        k.box(a * 1.12 + Vector((-0.05, -0.05, 2.2)), a * 1.12 + Vector((0.05, 0.05, 2.32)), WARM, 0)
    for z, rad in ((0.55, 1.52), (2.75, 1.04)):
        k.disc((0, 0, z), (0, 0, 1), rad, 0.08, GOLD if z > 1 else GREY, 32)
    k.done()


@kit
def CR_Top_Glass():
    """The gardens' roof: green under glass, a lamp over every row."""
    k = K("CR_Top_Glass")
    w, d = 4.6, 2.6
    k.box((-w, -d, 0), (w, d, 0.3), WHITE, 0.03)
    k.box((-w + 0.1, -d + 0.1, 0.3), (w - 0.1, d - 0.1, 0.45), MUD, 0)
    r = k.r
    for i in range(70):
        x, y = r.uniform(-w + 0.4, w - 0.4), r.choice((-1.8, -0.6, 0.6, 1.8)) + r.uniform(-0.25, 0.25)
        k.fern((x, y, 0.45), 5, r.uniform(0.3, 0.55), 0.09, 1.5, i)
    n = 8
    for i in range(n + 1):
        x = -w + 0.05 + (2 * w - 0.1) * i / n
        k.tube([(x, -d + 0.05, 0.3), (x, -d + 0.15, 0.9), (x, -d * 0.55, 1.6), (x, 0, 1.85), (x, d * 0.55, 1.6), (x, d - 0.15, 0.9), (x, d - 0.05, 0.3)], 0.04, WHITE, 6)
    for y, z in ((-d + 0.15, 0.9), (-d * 0.55, 1.6), (0, 1.85), (d * 0.55, 1.6), (d - 0.15, 0.9)):
        k.pole((-w, y, z), (w, y, z), 0.03, WHITE, 6)
    for y in (-1.2, 0, 1.2):
        k.box((-w + 0.4, y - 0.04, 1.42), (w - 0.4, y + 0.04, 1.47), WARM, 0)
    k.done()


@kit
def CR_Top_Vent():
    k = K("CR_Top_Vent")
    k.box((-0.4, 0.1, 0.1), (0.4, 0.9, 0.55), WHITE, 0.03)
    k.disc((0, 0.5, 0.57), (0, 0, 1), 0.32, 0.08, GREY, 20)
    k.disc((0, 0.5, 0.612), (0, 0, 1), 0.27, 0.01, DARK, 20)
    for i in range(6):
        t = i / 6 * 6.283
        k.box((0.03, 0.44, 0.615), (0.25, 0.56, 0.625), GREY, 0.002, rz(math.degrees(t)), (0, 0.5, 0.62))
    for i in range(4):
        k.box((-0.32, 0.09, 0.2 + i * 0.075), (0.32, 0.11, 0.24 + i * 0.075), DARK, 0.003, rx(-20))
    k.done()


@kit
def CR_Top_Unit():
    k = K("CR_Top_Unit")
    k.box((-0.42, 0.05, 0.1), (0.42, 0.75, 0.2), CONCRETE, 0.01)
    k.box((-0.38, 0.1, 0.2), (0.38, 0.7, 0.95), WHITE, 0.025)
    k.box((-0.3, 0.085, 0.3), (0.1, 0.105, 0.85), DARK, 0.004)
    for i in range(7):
        k.box((-0.29, 0.075, 0.33 + i * 0.075), (0.09, 0.1, 0.36 + i * 0.075), GREY, 0.002)
    k.box((0.16, 0.085, 0.55), (0.32, 0.1, 0.8), GREY, 0.004)
    k.tube([(0.38, 0.5, 0.4), (0.46, 0.5, 0.4), (0.46, 0.5, 0.15), (0.46, 0.98, 0.15)], 0.03, GREY, 9, True)
    k.done()


@kit
def CR_Top_Dish():
    k = K("CR_Top_Dish")
    k.box((-0.22, 0.28, 0.1), (0.22, 0.72, 0.3), GREY, 0.02)
    k.pole((0, 0.5, 0.3), (0, 0.5, 0.85), 0.06, WHITE, 12)
    k.turned((0, 0.42, 0.95), [(0.05, 0), (0.28, 0.08), (0.46, 0.24), (0.48, 0.25), (0.28, 0.1), (0.05, 0.03)], WHITE, 24, rx(48))
    tip = Vector((0, 0.5, 0.95)) + rx(48) @ Vector((0, 0, 0.42))
    for t in (0.5, 2.6, 4.7):
        k.pole(Vector((0, 0.42, 0.95)) + rx(48) @ Vector((math.cos(t) * 0.38, math.sin(t) * 0.38, 0.17)), tip, 0.008, GREY, 5)
    k.lump(tip, (0.04, 0.04, 0.05), GOLD, 0)
    k.done()


# ---- the rampart ----
def cast(name, shift):
    k = K(name, shift)
    k.box((-0.5, -0.36, 0), (0.5, 0.36, 0.45), CONCRETE, 0.02)
    k.box((-0.5, -0.27, 0.45), (0.5, 0.27, 3.35), CONCRETE, 0.0)
    k.box((-0.5, -0.36, 3.3), (0.5, 0.36, 3.52), WHITE, 0.025)
    k.box((-0.5, -0.368, 3.38), (0.5, 0.368, 3.4), GOLD, 0)
    k.box((-0.5, -0.32, 3.52), (0.5, -0.2, 4.05), WHITE, 0.02)
    return k


@kit
def CR_Rampart_A():
    k = cast("CR_Rampart_A", 0)
    for s in (-1, 1):
        a, b = (-0.33, -0.27) if s < 0 else (0.27, 0.33)
        k.box((-0.485, a, 0.55), (0.485, b, 1.85), WHITE, 0.015)
        k.box((-0.485, a, 1.87), (0.485, b, 3.2), WHITE, 0.015)
    k.bolts([(x, -0.33, z) for x in (-0.42, 0.42) for z in (0.62, 1.78, 1.95, 3.12)], rad=0.014)
    k.done()


@kit
def CR_Rampart_B():
    k = cast("CR_Rampart_B", 1)
    for s in (-1, 1):
        k.box((-0.2, min(s * 0.27, s * 0.46), 0), (0.2, max(s * 0.27, s * 0.46), 3.3), WHITE, 0.035)
        k.box((-0.07, min(s * 0.45, s * 0.475), 0.6), (0.07, max(s * 0.45, s * 0.475), 3.0), GREY, 0.006)
        k.box((-0.1, min(s * 0.45, s * 0.5), 2.2), (0.1, max(s * 0.45, s * 0.5), 2.7), WARM, 0.01)
        for x0, x1 in ((-0.49, -0.21), (0.21, 0.49)):
            k.box((x0, min(s * 0.27, s * 0.32), 0.55), (x1, max(s * 0.27, s * 0.32), 3.2), GREY, 0.01)
    k.done()


@kit
def CR_Rampart_Corner():
    k = K("CR_Rampart_Corner")
    k.box((-0.48, -0.48, 0), (0.48, 0.48, 0.6), CONCRETE, 0.04)
    k.box((-0.4, -0.4, 0.6), (0.4, 0.4, 4.2), WHITE, 0.08)
    k.box((-0.48, -0.48, 4.2), (0.48, 0.48, 4.4), WHITE, 0.04)
    for m in (rz(0), rz(-90)):
        k.box((-0.2, -0.42, 0.9), (0.2, -0.39, 3.9), GREY, 0.008, m, (0, 0, 0))
        k.box((-0.012, -0.43, 1.1), (0.012, -0.415, 3.7), GOLD, 0, m, (0, 0, 0))
    k.box((-0.22, -0.22, 4.4), (0.22, 0.22, 4.62), WARM, 0.01)
    k.box((-0.27, -0.27, 4.62), (0.27, 0.27, 4.7), DARK, 0.01)
    k.done()


@kit
def CR_Gate():
    """Five metres: two white pylons, a bridge with the mark over the road, lamps and long crimson cloths."""
    k = K("CR_Gate")
    for s in (-1, 1):
        x = s * 3.0
        k.box((x - 0.55, -0.75, 0), (x + 0.45 if s < 0 else x + 0.55, 0.75, 0.7), CONCRETE, 0.04)
        k.box((x - 0.42, -0.6, 0.7), (x + 0.42, 0.6, 5.6), WHITE, 0.07)
        for t in (-1, 1):
            k.box((x - 0.2, t * 0.62 - 0.02, 1.0), (x + 0.2, t * 0.62 + 0.02, 5.2), GREY, 0.008)
        k.box((x - 0.5, -0.68, 5.6), (x + 0.5, 0.68, 5.8), WHITE, 0.04)
        k.box((x - 0.3, -0.45, 5.8), (x + 0.3, 0.45, 6.1), WARM, 0.02)
        k.box((x - 0.38, -0.53, 6.1), (x + 0.38, 0.53, 6.2), DARK, 0.015)
        k.box((x - 0.3, -0.72, 4.85), (x + 0.3, -0.64, 4.92), GREY, 0.008)
        k.cloth(x - 0.26, x + 0.26, 2.2, 4.88, -0.7, RED, 0.07, 1.4, 0, 2, 10, 14)
        orbit_star(k, (x, -0.77, 3.9), 0.19)
        k.box((s * 2.52 - 0.02, -0.35, 0.8), (s * 2.52 + 0.02, -0.25, 3.6), WARM, 0)
        # The leaf slides out of the way into the wall: its edge and rail show.
        k.box((s * 2.52 - 0.06, -0.12, 0.05), (s * 2.52 + 0.06, 0.12, 3.9), DARK, 0.01)
    k.box((-2.65, -0.5, 4.0), (2.65, 0.5, 4.95), WHITE, 0.05)
    k.box((-2.65, -0.52, 4.12), (2.65, -0.48, 4.72), GREY, 0.01)
    k.box((-2.65, -0.56, 4.76), (2.65, 0.56, 4.8), GOLD, 0)
    for i in range(6):
        x = -2.1 + i * 0.84
        if abs(x) > 0.7:
            k.box((x - 0.25, -0.535, 4.2), (x + 0.25, -0.515, 4.64), DARK, 0.008)
    k.box((-2.4, -0.25, 3.97), (2.4, 0.25, 4.0), WARM, 0)
    k.disc((0, -0.55, 4.6), (0, 1, 0), 0.78, 0.14, WHITE, 32)
    k.disc((0, -0.625, 4.6), (0, 1, 0), 0.66, 0.03, DARK, 32)
    orbit_star(k, (0, -0.68, 4.6), 0.55)
    k.done()
