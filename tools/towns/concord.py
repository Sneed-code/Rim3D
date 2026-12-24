"""Concord garrison towns, CR_*: white ceramic plate on dark steel, laid in layers: plinth, coffered panels and reliefs, a
frieze and a heavy cornice; dark glass, thin tarnished gold, crimson cloth, small lamps with their glass round them."""
import math
import random

from mathutils import Vector

import detail as D
from detail import flutes, grille, orbits
from kit import CONCRETE, DARK, GLASS, GOLD, GREY, LEAF, MARBLE, MUD, PAVING, RED, RUBBER, SLATE, STONE, WARM, WHITE, K, kit, rx, ry, rz
from yard import cloth

TOP = 3.0


def plinth(k, x0=-0.5, x1=0.5, seed=0):
    """A battered foot of stone blocks with a torus over it, and what has blown against it."""
    r = random.Random(seed + 5)
    n = max(1, round((x1 - x0) / 0.5))
    for i in range(n):
        a, b = x0 + (x1 - x0) * i / n, x0 + (x1 - x0) * (i + 1) / n
        d = 0.205 + r.uniform(-0.004, 0.004)
        D.moulding(k, a + 0.003, b - 0.003, [(d, 0), (d, 0.05), (d - 0.012, 0.062), (d - 0.03, 0.30), (d - 0.045, 0.315)], CONCRETE)
    k.box((x0, -0.15, 0.0), (x1, 0, 0.312), SLATE, 0)
    D.moulding(k, x0, x1, [(0.15, 0.31), (0.165, 0.318), (0.172, 0.334), (0.165, 0.35), (0.145, 0.358), (0.12, 0.375), (0.108, 0.40)], WHITE)
    for i in range(3):
        D.tuft(k, (r.uniform(x0, x1), -0.215, 0), 7, r.uniform(0.05, 0.14), i + seed * 7)


def cornice(k, x0=-0.5, x1=0.5, running=True):
    """Architrave, a dark band with the running ornament, teeth, and the cornice with a drip edge."""
    D.moulding(k, x0, x1, [(0.09, 2.34), (0.115, 2.35), (0.115, 2.385), (0.13, 2.392), (0.13, 2.43), (0.105, 2.44)], WHITE)
    k.box((x0, -0.095, 2.44), (x1, 0, 2.62), SLATE, 0)
    if running:
        D.frieze(k, x0, x1, 2.53, 0.17, 0.095, GOLD, 0.25)
    k.box((x0, -0.13, 2.62), (x1, 0, 2.645), WHITE, 0.004)
    D.dentils(k, x0, x1, 2.645, 2.70, 0.0, 0.165, WHITE)
    k.box((x0, -0.12, 2.645), (x1, 0, 2.70), GREY, 0)
    D.moulding(k, x0, x1, [(0.18, 2.70), (0.20, 2.71), (0.215, 2.74), (0.25, 2.77), (0.30, 2.785), (0.31, 2.79), (0.31, 2.86), (0.322, 2.868), (0.335, 2.9), (0.345, 2.945), (0.33, 2.96), (0.30, TOP)], WHITE)
    k.box((x0, -0.3155, 2.815), (x1, -0.305, 2.828), GOLD, 0)


def back(k):
    k.box((-0.5, -0.02, 0.3), (0.5, 0, 2.8), SLATE, 0)


def course(k, x0=-0.5, x1=0.5, z=1.18):
    """The string course that ties the panels together."""
    D.moulding(k, x0, x1, [(0.06, z - 0.05), (0.09, z - 0.045), (0.098, z - 0.02), (0.112, z - 0.012), (0.112, z + 0.02), (0.095, z + 0.03), (0.07, z + 0.045)], WHITE)
    k.box((x0, -0.117, z - 0.002), (x1, -0.108, z + 0.010), GOLD, 0)


def plate(k, x0, x1, z0, z1, inner=None, steps=2, rivets=True):
    """One coffered plate, a dark joint round it, small bolts in its rim."""
    D.coffer(k, x0 + 0.007, x1 - 0.007, z0 + 0.007, z1 - 0.007, 0.036, WHITE, inner, steps, 0.034, 0.015)
    if rivets:
        n = max(2, round((z1 - z0) / 0.24))
        k.bolts([(x, -0.036 - 0.015 * steps, z0 + 0.024 + (z1 - z0 - 0.048) * i / (n - 1)) for x in (x0 + 0.024, x1 - 0.024) for i in range(n)], rad=0.0065)


@kit
def CR_Wall_A():
    k = K("CR_Wall_A")
    back(k)
    plinth(k, seed=1)
    plate(k, -0.5, 0.0, 0.40, 1.13)
    plate(k, 0.0, 0.5, 0.40, 1.13)
    course(k)
    plate(k, -0.5, 0.5, 1.225, 2.335, SLATE, 2)
    k.box((-0.415, -0.05, 1.31), (0.415, -0.03, 2.25), WHITE, 0.01)
    D.surround(k, -0.36, 0.36, 1.365, 2.195, 0.012, 0.05, 0.058, GOLD, 0.002)
    orbits(k, (0.0, 1.78), 0.33, 0.05, 1)
    cornice(k)
    k.done()


@kit
def CR_Wall_B():
    """The services behind it: a grille, a hatch, a dial, the pipe that comes out and goes back in."""
    k = K("CR_Wall_B", 1)
    back(k)
    plinth(k, seed=2)
    plate(k, -0.5, 0.12, 0.40, 1.13)
    plate(k, -0.5, 0.12, 1.225, 2.335, None, 3)
    k.box((0.13, -0.035, 0.40), (0.5, -0.01, 2.335), GREY, 0.004)
    grille(k, 0.18, 0.45, 1.62, 2.24, 0.06)
    grille(k, 0.18, 0.45, 0.48, 0.80, 0.06)
    course(k, -0.5, 0.12)
    k.box((0.17, -0.085, 1.02), (0.46, -0.03, 1.46), GREY, 0.01)
    k.box((0.185, -0.092, 1.035), (0.445, -0.084, 1.445), WHITE, 0.004)
    k.disc((0.31, -0.095, 1.34), (0, 1, 0), 0.045, 0.012, GOLD, 18)
    k.disc((0.31, -0.103, 1.34), (0, 1, 0), 0.036, 0.004, GLASS, 18)
    for i in range(5):
        k.box((0.22, -0.097, 1.09 + i * 0.03), (0.40 - 0.03 * (i % 3), -0.091, 1.10 + i * 0.03), DARK, 0)
    k.tube([(0.22, -0.09, 1.02), (0.22, -0.12, 0.94), (0.22, -0.12, 0.88), (0.22, -0.05, 0.84)], 0.014, GOLD, 8)
    k.tube([(0.41, -0.09, 1.02), (0.41, -0.11, 0.94), (0.41, -0.11, 0.88), (0.41, -0.05, 0.84)], 0.014, GREY, 8)
    for z in (1.4, 1.55, 1.7, 1.85, 2.0, 2.15):
        k.box((-0.38, -0.052, z), (0.0, -0.034, z + 0.05), SLATE, 0.006)
    k.bolts([(x, -0.092, z) for x in (0.2, 0.43) for z in (1.05, 1.43)], rad=0.007)
    cornice(k)
    k.done()


@kit
def CR_Wall_C():
    """A shallow niche between ribs, an urn's worth of shadow in it, lines of small script cut below."""
    k = K("CR_Wall_C", 4)
    back(k)
    plinth(k, seed=3)
    plate(k, -0.5, 0.5, 0.40, 1.13, SLATE)
    r = random.Random(4)
    for row in range(5):
        x = -0.38
        while x < 0.36:
            w = r.uniform(0.02, 0.09)
            k.box((x, -0.046, 1.0 - row * 0.105), (min(x + w, 0.38), -0.03, 1.035 - row * 0.105), GOLD if row == 0 else WHITE, 0.002)
            x += w + 0.018
    course(k)
    for s in (-1, 1):
        flutes(k, min(s * 0.48, s * 0.27), max(s * 0.48, s * 0.27), 1.30, 2.22, 0.045, 4)
        k.box((min(s * 0.495, s * 0.255), -0.105, 1.225), (max(s * 0.495, s * 0.255), 0, 1.30), WHITE, 0.012)
        k.box((min(s * 0.495, s * 0.255), -0.105, 2.22), (max(s * 0.495, s * 0.255), 0, 2.335), WHITE, 0.012)
        k.box((min(s * 0.47, s * 0.28), -0.112, 2.26), (max(s * 0.47, s * 0.28), -0.1, 2.29), GOLD, 0.002)

    def shell(i, j):  # the niche, its head a shell
        u, v = i / 14, j / 16
        x = -0.235 + 0.47 * u
        z = 1.24 + 1.07 * v
        fan = 0.012 * math.cos(9 * math.atan2(z - 2.0, x)) if z > 2.0 else 0
        return Vector((x, -0.022 - 0.05 * abs(2 * u - 1) ** 3 - fan - 0.03 * max(0, v - 0.85) / 0.15, z))
    k.grid(shell, 14, 16, WHITE)
    # A world in its rings on a jointed stand.
    k.turned((0, -0.09, 1.225), [(0.085, 0), (0.085, 0.035), (0.05, 0.05), (0.022, 0.07), (0.018, 0.2), (0.035, 0.21), (0.035, 0.24), (0.015, 0.25), (0.013, 0.36)], GREY, 18)
    c = Vector((0, -0.10, 1.77))
    k.lump(c, (0.085,) * 3, SLATE, 0.02, 3, 3)
    for tilt, rad in ((24, 0.125), (-38, 0.155), (80, 0.18)):
        m = ry(tilt) @ rx(8)
        k.tube([c + m @ Vector((math.cos(t) * rad, math.sin(t) * rad * 0.5, 0)) for t in [math.tau * i / 36 for i in range(37)]], 0.0055, GOLD, 6)
        k.lump(c + m @ Vector((math.cos(tilt) * rad, math.sin(tilt) * rad * 0.5, 0)), (0.017,) * 3, WHITE, 0, 0, 2)
    cornice(k)
    k.done()


@kit
def CR_Wall_D():
    """Steel left showing: a braced bay with cables in it, behind a plate half let down."""
    k = K("CR_Wall_D", 5)
    back(k)
    plinth(k, seed=4)
    plate(k, -0.5, -0.17, 0.40, 1.13)
    plate(k, -0.17, 0.17, 0.40, 1.13, GREY)
    plate(k, 0.17, 0.5, 0.40, 1.13)
    course(k)
    for i, x in enumerate((-0.5, -0.17, 0.17)):
        w = (0.33, 0.34, 0.33)[i]
        plate(k, x, x + w, 1.225, 1.75, None, 2)
        plate(k, x, x + w, 1.75, 2.335, None, 2)
        if i == 1:
            D.arc(k, (0, 2.04), 0.10, 0, 360, 0.02, 0.036, 0.055, GOLD, 26)
            D.arc(k, (0, 2.04), 0.06, 0, 360, 0.014, 0.036, 0.05, WHITE, 20)
            for j in range(5):
                k.box((-0.075 + 0.0 * j, -0.05, 1.36 + 0.06 * j), (0.075, -0.034, 1.385 + 0.06 * j), SLATE, 0.003)
        else:
            c = x + w / 2
            for j in range(3):
                D.arc(k, (c, 1.86), 0.05 + 0.045 * j, 20, 160, 0.016, 0.036, 0.05, (GOLD, WHITE, WHITE)[j])
    cornice(k)
    k.done()


@kit
def CR_Wall_Rib():
    """The command house's: a tall pier on its own foot, fluted, a head of gold under the cornice."""
    k = K("CR_Wall_Rib", 2)
    back(k)
    plinth(k, seed=5)
    for s in (-1, 1):
        plate(k, min(s * 0.5, s * 0.2), max(s * 0.5, s * 0.2), 0.40, 1.13)
        plate(k, min(s * 0.5, s * 0.2), max(s * 0.5, s * 0.2), 1.225, 2.335, SLATE)
        for i in range(4):
            D.arc(k, (s * 0.35, 1.46 + 0.21 * i), 0.055, 0, 360, 0.013, 0.036, 0.05, GOLD if i % 2 else WHITE, 18)
    course(k)
    k.box((-0.2, -0.30, 0), (0.2, 0, 0.16), CONCRETE, 0.015)
    k.box((-0.18, -0.275, 0.16), (0.18, 0, 0.42), WHITE, 0.02)
    k.box((-0.15, -0.20, 0.42), (0.15, 0, 2.2), WHITE, 0.012)
    flutes(k, -0.13, 0.13, 0.55, 2.08, 0.20, 5)
    for z, d in ((0.45, 0.25), (0.51, 0.235), (2.1, 0.235)):
        k.box((-0.165, -d, z), (0.165, 0, z + 0.035), GOLD, 0.008)
    k.box((-0.165, -0.25, 2.14), (0.165, 0, 2.34), WHITE, 0.012)
    for i in range(7):  # the head: a row of contacts
        k.box((-0.135 + i * 0.041, -0.262, 2.175), (-0.111 + i * 0.041, -0.245, 2.305), GOLD, 0.003)
    cornice(k)
    k.box((-0.2, -0.33, 2.34), (0.2, 0, 2.44), WHITE, 0.012)
    k.box((-0.19, -0.35, 2.44), (0.19, 0, 2.62), WHITE, 0.01)
    D.arc(k, (0, 2.53), 0.055, 0, 360, 0.014, 0.35, 0.362, GOLD, 22)
    k.lump((0, -0.355, 2.53), (0.02, 0.014, 0.02), GOLD, 0, 0, 2)
    k.done()


@kit
def CR_Wall_W():
    """A window: dark glass in a deep frame, a hood on brackets, a sill, a shutter track. Nothing shines in it."""
    k = K("CR_Wall_W", 3)
    back(k)
    plinth(k, seed=6)
    plate(k, -0.5, 0.5, 0.40, 0.90, None, 2)
    k.box((-0.30, -0.058, 0.56), (0.30, -0.03, 0.74), SLATE, 0.004)
    D.frieze(k, -0.28, 0.28, 0.65, 0.14, 0.058, GOLD, 0.14)
    for s in (-1, 1):
        k.box((min(s * 0.5, s * 0.40), -0.06, 1.0), (max(s * 0.5, s * 0.40), 0, 2.335), WHITE, 0.01)
        k.box((min(s * 0.40, s * 0.345), -0.13, 1.04), (max(s * 0.40, s * 0.345), 0, 2.20), WHITE, 0.01)
        k.box((s * 0.372 - 0.006, -0.135, 1.1), (s * 0.372 + 0.006, -0.128, 2.14), GOLD, 0)
        # The bracket under the hood.
        for i in range(4):
            k.box((s * 0.42 - 0.03, -0.30 + 0.055 * i, 2.10 - 0.07 * i), (s * 0.42 + 0.03, 0, 2.18 - 0.07 * i), WHITE, 0.012)
        k.bolts([(s * 0.455, -0.06, z) for z in (1.1, 1.4, 1.7, 2.0)], rad=0.007)
    k.box((-0.345, -0.03, 1.02), (0.345, -0.022, 2.2), RUBBER, 0)
    D.pane(k, -0.345, 0.345, 1.04, 2.18, -0.04, 3, 4, GREY, 0.018)
    k.box((-0.345, -0.075, 1.60), (0.345, -0.03, 1.63), GOLD, 0.004)
    D.moulding(k, -0.46, 0.46, [(0.10, 0.90), (0.13, 0.91), (0.15, 0.95), (0.21, 0.97), (0.225, 0.985), (0.225, 1.015), (0.19, 1.04), (0.03, 1.05)], WHITE)
    D.moulding(k, -0.49, 0.49, [(0.10, 2.18), (0.22, 2.185), (0.26, 2.20), (0.32, 2.215), (0.335, 2.23), (0.335, 2.265), (0.10, 2.335)], WHITE)
    k.box((-0.49, -0.34, 2.24), (0.49, -0.33, 2.25), GOLD, 0)
    cornice(k)
    k.done()


@kit
def CR_Corner():
    """Rusticated blocks up the corner, the bands of both walls carried round it."""
    k = K("CR_Corner")

    def side():
        k.box((-0.1, -0.15, 0), (0.5, -0.125, 2.8), SLATE, 0)

        def run():
            plinth(k, -0.1, 0.5, 9)
            plate(k, 0.16, 0.5, 0.40, 1.13)
            plate(k, 0.16, 0.5, 1.225, 2.335, None, 3)
            course(k, 0.1, 0.5)
            cornice(k, -0.1, 0.5)
        k.place(run, 0, (0, -0.125, 0))
    side()
    had = set(k.bm.verts)
    side()
    for v in k.bm.verts:
        if v not in had:
            v.co.x, v.co.y = v.co.y, v.co.x
    import bmesh
    bmesh.ops.reverse_faces(k.bm, faces=[f for f in k.bm.faces if f.verts[0] not in had])
    k.box((-0.38, -0.38, 0), (0.06, 0.06, 0.40), CONCRETE, 0.03)
    for i in range(7):
        w = 0.05 if i % 2 else 0.0
        k.box((-0.325, -0.325, 0.41 + i * 0.275), (0.12 - w, 0.12 - w, 0.675 + i * 0.275), WHITE, 0.018)
        k.bolts([(-0.29, -0.325, 0.46 + i * 0.275), (0.05 - w, -0.325, 0.46 + i * 0.275)], rad=0.007)
    k.box((-0.34, -0.34, 2.335), (0.0, 0.0, 2.70), WHITE, 0.015)
    k.box((-0.35, -0.35, 2.47), (0.0, 0.0, 2.59), GOLD, 0.012)
    for i, (d, z) in enumerate(((0.36, 2.70), (0.42, 2.76), (0.46, 2.79))):
        k.box((-d - 0.02, -d - 0.02, z), (0.0, 0.0, z + (0.06, 0.03, 0.21)[i]), WHITE, 0.012)
    k.done()


def frame(k, wide, deep, high):
    """What is round both doors: a stepped frame, small lamps, the reader, a step worn in the middle."""
    for s in (-1, 1):
        for i in range(3):
            a, b = 0.42 + 0.04 * i, 0.42 + 0.04 * (i + 1) + 0.01
            k.box((min(s * a, s * b), -0.08 - 0.05 * i, 0.06), (max(s * a, s * b), 0, high - 0.12 + 0.04 * i), (GREY, WHITE, WHITE)[i], 0.008)
        k.box((min(s * 0.54, s * wide), -deep, 0), (max(s * 0.54, s * wide), 0, high), WHITE, 0.015)
        c = s * (0.54 + wide) / 2
        k.box((c - 0.035, -deep - 0.012, 0.5), (c + 0.035, -deep + 0.01, high - 0.25), SLATE, 0.004)
        for i in range(7):
            D.arc(k, (c, 0.66 + i * 0.19), 0.024, 0, 360, 0.009, deep + 0.012, deep + 0.022, GOLD, 14)
    for i in range(3):
        k.box((-0.46 - 0.04 * i, -0.08 - 0.05 * i, high - 0.17 + 0.05 * i), (0.46 + 0.04 * i, 0, high - 0.10 + 0.05 * i), (GREY, WHITE, WHITE)[i], 0.008)

    def step(i, j):
        u, v = i / 12, j / 5
        return Vector((-0.56 + 1.12 * u, -0.36 + 0.36 * v, 0.055 - 0.012 * math.exp(-((u - 0.5) / 0.2) ** 2) * (1 - 0.5 * v)))
    k.grid(step, 12, 5, STONE)
    k.poly([(-0.56, -0.36, 0), (0.56, -0.36, 0), (0.56, -0.36, 0.05), (-0.56, -0.36, 0.05)], STONE)


@kit
def CR_Door_A():
    k = K("CR_Door_A")
    frame(k, 0.63, 0.20, 2.3)
    D.moulding(k, -0.66, 0.66, [(0.16, 2.28), (0.22, 2.29), (0.26, 2.32), (0.34, 2.335), (0.35, 2.35), (0.35, 2.385), (0.15, 2.45)], WHITE)
    k.box((-0.66, -0.355, 2.36), (0.66, -0.345, 2.37), GOLD, 0)
    k.box((-0.5, -0.1, 2.42), (0.5, 0, 2.62), SLATE, 0)
    D.frieze(k, -0.5, 0.5, 2.53, 0.15, 0.1, GOLD, 0.2)
    cornice(k, running=False)
    k.box((0.65, -0.19, 1.12), (0.75, -0.02, 1.42), GREY, 0.012)
    k.box((0.665, -0.196, 1.26), (0.735, -0.188, 1.40), GLASS, 0.002)
    for i in range(6):
        k.box((0.67 + 0.024 * (i % 3), -0.196, 1.15 + 0.035 * (i // 3)), (0.686 + 0.024 * (i % 3), -0.189, 1.172 + 0.035 * (i // 3)), DARK, 0.002)
    k.done()


@kit
def CR_Door_B():
    """The command house's and the barracks': fluted piers, a deep head, the mark over it."""
    k = K("CR_Door_B")
    frame(k, 0.60, 0.17, 2.3)
    for s in (-1, 1):
        x = s * 0.72
        k.box((x - 0.16, -0.36, 0), (x + 0.16, 0, 0.18), CONCRETE, 0.02)
        k.box((x - 0.14, -0.33, 0.18), (x + 0.14, 0, 0.40), WHITE, 0.02)
        k.box((x - 0.11, -0.24, 0.40), (x + 0.11, 0, 2.3), WHITE, 0.01)
        flutes(k, x - 0.10, x + 0.10, 0.50, 2.14, 0.24, 4)
        for z in (0.42, 0.47, 2.15, 2.2):
            k.box((x - 0.13, -0.30, z), (x + 0.13, 0, z + 0.028), GOLD, 0.006)
    D.moulding(k, -0.92, 0.92, [(0.30, 2.24), (0.33, 2.25), (0.33, 2.30), (0.30, 2.31)], WHITE)
    k.box((-0.9, -0.28, 2.3), (0.9, 0, 2.72), SLATE, 0)
    for s in (-1, 1):
        D.coffer(k, min(s * 0.88, s * 0.3), max(s * 0.88, s * 0.3), 2.34, 2.69, 0.285, WHITE, SLATE, 2, 0.03, 0.014)
        for i in range(3):
            D.arc(k, (s * 0.59, 2.44), 0.05 + 0.05 * i, 10, 170, 0.014, 0.285, 0.30, GOLD if i == 1 else WHITE)
    D.dentils(k, -0.92, 0.92, 2.72, 2.775, 0.0, 0.35, WHITE, 0.115)
    D.moulding(k, -0.94, 0.94, [(0.36, 2.775), (0.42, 2.80), (0.47, 2.83), (0.48, 2.84), (0.48, 2.91), (0.50, 2.93), (0.51, 2.97), (0.42, TOP + 0.02)], WHITE)
    k.box((-0.94, -0.486, 2.865), (0.94, -0.475, 2.88), GOLD, 0)
    k.disc((0, -0.33, 2.55), (0, 1, 0), 0.30, 0.12, WHITE, 40)
    D.arc(k, (0, 2.55), 0.27, 0, 360, 0.03, 0.39, 0.405, GOLD, 40)
    k.disc((0, -0.395, 2.55), (0, 1, 0), 0.235, 0.02, SLATE, 40)
    k.emblem((0, -0.407, 2.55), 0.142, kind="medal", tris=2500)
    k.done()


@kit
def CR_Hang_Cloth():
    k = K("CR_Hang_Cloth")
    for s in (-1, 1):
        k.box((s * 0.26 - 0.02, -0.27, 2.50), (s * 0.26 + 0.02, 0, 2.54), GOLD, 0.006)
    k.pole((-0.36, -0.26, 2.52), (0.36, -0.26, 2.52), 0.016, GOLD, 10)
    for s in (-1, 1):
        k.lump((s * 0.37, -0.26, 2.52), (0.03,) * 3, GOLD, 0, 0, 2)
    cloth(k, 0.6, 0.62, 2.5, -0.26, 1)
    k.done()


@kit
def CR_Hang_Lamp():
    k = K("CR_Hang_Lamp")
    k.box((-0.07, -0.14, 1.95), (0.07, -0.04, 2.33), WHITE, 0.012)
    D.arc(k, (0, 2.24), 0.04, 0, 360, 0.012, 0.14, 0.152, GOLD, 18)
    D.lantern(k, (0, -0.14, 2.14), 0.95)
    k.done()


@kit
def CR_Hang_Plate():
    """A plate of cast metal: the mark, and what the house is."""
    k = K("CR_Hang_Plate")
    k.box((-0.27, -0.10, 1.42), (0.27, -0.05, 1.98), GREY, 0.012)
    D.surround(k, -0.24, 0.24, 1.45, 1.95, 0.02, 0.09, 0.125, GOLD, 0.005)
    k.box((-0.235, -0.105, 1.455), (0.235, -0.095, 1.945), SLATE, 0)
    k.emblem((0, -0.107, 1.81), 0.078, tris=2500)
    r = k.r
    for i in range(5):
        x = -0.2
        while x < 0.17:
            w = r.uniform(0.015, 0.06)
            k.box((x, -0.113, 1.49 + i * 0.036), (min(x + w, 0.2), -0.104, 1.505 + i * 0.036), GOLD, 0)
            x += w + 0.012
    k.bolts([(x, -0.125, z) for x in (-0.25, 0.25) for z in (1.44, 1.96)], rad=0.011, sheet=GOLD)
    k.done()


@kit
def CR_Hang_Pipes():
    k = K("CR_Hang_Pipes")
    for x, rad, sheet in ((-0.14, 0.04, GREY), (-0.02, 0.028, GOLD), (0.07, 0.022, GREY)):
        k.pole((x, -0.19, 0.42), (x, -0.19, 2.30), rad, sheet, 12)
        for z in (0.45, 0.95, 1.6, 2.24):
            k.disc((x, -0.19, z), (0, 0, 1), rad + 0.012, 0.045, DARK, 12)
            k.bolts([(x + s * (rad + 0.006), -0.215, z) for s in (-1, 1)], rad=0.006)
        k.tube([(x, -0.19, 2.30), (x, -0.17, 2.36), (x, -0.06, 2.40)], rad, sheet, 12)
        k.tube([(x, -0.19, 0.42), (x, -0.17, 0.36), (x, -0.06, 0.32)], rad, sheet, 12)
    for z in (0.78, 1.42, 2.1):
        k.box((-0.21, -0.165, z), (0.14, -0.1, z + 0.04), GREY, 0.004)
    k.disc((-0.14, -0.26, 1.2), (0, 1, 0), 0.07, 0.014, RED, 20)  # a valve
    k.pole((-0.14, -0.27, 1.2), (-0.14, -0.19, 1.2), 0.012, DARK, 8)
    k.box((0.17, -0.24, 1.05), (0.36, -0.09, 1.47), GREY, 0.012)
    k.box((0.185, -0.248, 1.065), (0.345, -0.238, 1.455), WHITE, 0.004)
    k.disc((0.265, -0.252, 1.36), (0, 1, 0), 0.05, 0.012, GOLD, 18)
    k.disc((0.265, -0.26, 1.36), (0, 1, 0), 0.041, 0.004, GLASS, 18)
    for i in range(4):
        k.box((0.21, -0.252, 1.1 + i * 0.045), (0.32, -0.246, 1.12 + i * 0.045), RUBBER, 0)
    D.cable(k, [(0.26, -0.15, 1.47), (0.26, -0.13, 1.8), (0.30, -0.13, 2.3)], 0.01)
    k.done()


# ---- the flat roof ----
@kit
def CR_Flat():
    k = K("CR_Flat")
    r = k.r
    k.box((-0.5, 0, 0), (0.5, 1, 0.1), CONCRETE, 0.0)
    for x0, x1 in ((-0.5, 0.0), (0.0, 0.5)):
        for y in (0.0, 0.5):
            k.box((x0 + 0.006, y + 0.006, 0.09), (x1 - 0.006, y + 0.494, 0.12 + r.uniform(0, 0.008)), PAVING, 0.006)
    k.done()


@kit
def CR_Parapet():
    """A pierced parapet: rings between posts, a coping."""
    k = K("CR_Parapet")
    D.moulding(k, -0.5, 0.5, [(0.08, -0.04), (0.10, -0.02), (0.10, 0.10), (0.07, 0.125)], WHITE)
    k.box((-0.5, -0.07, -0.02), (0.5, 0.18, 0.125), WHITE, 0)
    k.box((-0.5, 0.02, 0.12), (0.5, 0.10, 0.70), SLATE, 0)
    for x in (-0.5, 0.0):
        k.box((x + 0.004, -0.075, 0.12), (x + 0.11, 0.17, 0.70), WHITE, 0.012)
        k.box((x + 0.035, -0.085, 0.2), (x + 0.079, -0.07, 0.62), GREY, 0.004)
        c = x + 0.305
        D.arc(k, (c, 0.41), 0.17, 0, 360, 0.05, -0.02, 0.055, WHITE, 28)
        D.arc(k, (c, 0.41), 0.09, 0, 360, 0.018, -0.02, 0.03, GOLD, 20)
        for t in (45, 135, 225, 315):
            q = math.radians(t)
            k.pole((c + math.cos(q) * 0.185, -0.01, 0.41 + math.sin(q) * 0.185), (c + math.cos(q) * 0.28, -0.01, 0.41 + math.sin(q) * 0.28), 0.014, WHITE, 6)
    D.moulding(k, -0.5, 0.5, [(0.09, 0.69), (0.12, 0.70), (0.135, 0.735), (0.16, 0.75), (0.16, 0.80), (0.14, 0.83), (0.0, 0.86)], WHITE)
    k.box((-0.5, 0.0, 0.69), (0.5, 0.26, 0.86), WHITE, 0.01)
    k.box((-0.5, -0.166, 0.768), (0.5, -0.155, 0.78), GOLD, 0)
    k.done()


@kit
def CR_ParapetCorner():
    k = K("CR_ParapetCorner")  # its origin is the corner itself
    k.box((-0.16, -0.16, -0.05), (0.38, 0.38, 0.14), WHITE, 0.02)
    k.box((-0.12, -0.12, 0.14), (0.34, 0.34, 1.0), WHITE, 0.02)
    for a in ((-0.02, -0.135, 0.24, -0.118), (-0.135, -0.02, -0.118, 0.24)):
        k.box((a[0], a[1], 0.26), (a[2], a[3], 0.88), SLATE, 0.004)
    D.arc(k, (0.11, 0.57), 0.09, 0, 360, 0.024, 0.13, 0.15, GOLD, 24)
    k.box((-0.17, -0.17, 1.0), (0.39, 0.39, 1.05), WHITE, 0.015)
    k.box((-0.2, -0.2, 1.05), (0.42, 0.42, 1.12), WHITE, 0.02)
    for a, b in (((0.3, -0.07), (1.0, 0.2)), ((-0.07, 0.3), (0.2, 1.0))):
        k.box((a[0], a[1], -0.02), (b[0], b[1], 0.70), WHITE, 0.015)
        k.box((a[0] - 0.0, a[1] - 0.06 * (a[0] > 0), 0.70), (b[0], b[1] + 0.05, 0.86), WHITE, 0.02) if a[0] > 0 else \
            k.box((a[0] - 0.06, a[1], 0.70), (b[0] + 0.05, b[1], 0.86), WHITE, 0.02)
    # The arms like the parapet they run into: a dark band under the coping, a gold line, joints between the blocks.
    for turn in (0, 1):
        def side(p, q, sheet, bev):
            k.box(p if not turn else (p[1], p[0], p[2]), q if not turn else (q[1], q[0], q[2]), sheet, bev)
        side((0.44, -0.078, 0.18), (0.96, -0.06, 0.52), SLATE, 0.004)
        side((0.40, -0.086, 0.60), (1.0, -0.06, 0.63), GOLD, 0.004)
        side((0.40, -0.09, -0.02), (1.0, -0.06, 0.09), WHITE, 0.008)
        for x in (0.44, 0.612, 0.784, 0.95):
            side((x, -0.086, 0.18), (x + 0.012, -0.07, 0.52), GREY, 0.002)
    # A finial: a ball in a tipped ring on a turned foot.
    k.turned((0.11, 0.11, 1.12), [(0.17, 0), (0.16, 0.04), (0.07, 0.08), (0.05, 0.16), (0.08, 0.2), (0.04, 0.24)], WHITE, 18)
    k.lump((0.11, 0.11, 1.47), (0.12,) * 3, GOLD, 0, 0, 3)
    m = rx(28) @ ry(20)
    k.tube([Vector((0.11, 0.11, 1.47)) + m @ Vector((math.cos(t) * 0.21, math.sin(t) * 0.21, 0)) for t in [math.tau * i / 32 for i in range(33)]], 0.014, WHITE, 7)
    k.done()


@kit
def CR_Tower():
    """On the command house: a second storey of dark glass between fins, stepped shoulders, a white shaft in three stages
    with the mark on all its sides, a lantern room, a mast with dishes."""
    k = K("CR_Tower")
    k.box((-4.2, -2.6, 0), (4.2, 2.6, 0.25), CONCRETE, 0.03)
    k.box((-3.86, -2.26, 0.25), (3.86, 2.26, 2.5), RUBBER, 0)
    for turn, half, off in ((0, 3.9, 2.3), (180, 3.9, 2.3), (90, 2.3, 3.9), (270, 2.3, 3.9)):
        def storey(half=half, off=off):
            n = round(half * 2 / 0.65)
            w = half * 2 / n
            for i in range(n):
                x = -half + w * i
                D.pane(k, x + 0.08, x + w - 0.08, 0.75, 2.2, 0.0, 2, 3, GREY, 0.02)
                k.box((x + 0.06, -0.03, 0.25), (x + w - 0.06, 0.04, 0.72), WHITE, 0.01)
                D.surround(k, x + 0.16, x + w - 0.16, 0.36, 0.62, 0.02, 0.0, 0.045, GOLD, 0.004)
                k.box((x + 0.06, -0.02, 2.2), (x + w - 0.06, 0.04, 2.5), SLATE, 0)
                D.arc(k, (x + w / 2, 2.35), 0.08, 0, 360, 0.02, 0.02, 0.04, GOLD, 18)
            for i in range(n + 1):
                x = -half + w * i
                k.box((x - 0.07, -0.16, 0.25), (x + 0.07, 0.05, 2.5), WHITE, 0.012)
                k.box((x - 0.02, -0.175, 0.5), (x + 0.02, -0.155, 2.3), GREY, 0.004)
                k.box((x - 0.09, -0.2, 2.28), (x + 0.09, 0.05, 2.36), GOLD, 0.008)
            D.dentils(k, -half - 0.2, half + 0.2, 2.5, 2.58, 0.0, 0.24, WHITE, 0.2)
            D.moulding(k, -half, half, [(0.2, 2.56), (0.28, 2.6), (0.34, 2.68), (0.42, 2.7), (0.44, 2.74), (0.44, 2.84), (0.40, 2.9), (0.0, 2.95)], WHITE, mitre=True)
            k.box((-half - 0.43, -0.447, 2.77), (half + 0.43, -0.435, 2.79), GOLD, 0)
        k.place(storey, turn, rz(turn) @ Vector((0, -off, 0)))
    k.box((-4.2, -2.6, 2.56), (4.2, 2.6, 2.93), WHITE, 0.02)
    for s in (-1, 1):  # stepped shoulders with their machines behind grilles
        k.box((s * 2.2 - 0.9, -1.6, 2.9), (s * 2.2 + 0.9, 1.6, 3.7), WHITE, 0.04)
        k.box((s * 2.05 - 0.7, -1.4, 3.7), (s * 2.05 + 0.7, 1.4, 4.2), WHITE, 0.04)
        k.box((s * 1.9 - 0.5, -1.2, 4.2), (s * 1.9 + 0.5, 1.2, 4.6), WHITE, 0.04)
        for z, d, w in ((3.66, 1.6, 0.9), (4.16, 1.4, 0.7)):
            c = s * (2.2 if d == 1.6 else 2.05)
            k.box((c - w - 0.04, -d - 0.04, z), (c + w + 0.04, d + 0.04, z + 0.07), WHITE, 0.015)
        for t in (0, 180):
            def grilles(s=s, t=t):
                c = s * 2.2 * (1 if t == 0 else -1)
                for x in (-0.44, 0.44):
                    grille(k, c + x - 0.34, c + x + 0.34, 3.05, 3.55, 0.03)
            k.place(grilles, t, rz(t) @ Vector((0, -1.6, 0)))
        for y in (-0.8, 0.0, 0.8):
            k.pole((s * 2.55, y, 3.7), (s * 2.55, y, 4.5 + 0.2 * abs(y)), 0.09, GREY, 12)
            k.disc((s * 2.55, y, 4.5 + 0.2 * abs(y)), (0, 0, 1), 0.13, 0.05, DARK, 14)
    k.box((-1.35, -1.35, 2.8), (1.35, 1.35, 7.6), WHITE, 0.05)

    def face():
        k.box((-0.78, -0.06, 3.1), (0.78, 0, 7.2), SLATE, 0)
        for i in range(4):  # the shaft's windows, plain dark glass
            D.pane(k, -0.62, 0.62, 3.25 + i * 0.48, 3.62 + i * 0.48, -0.075, 4, 1, GREY, 0.022)
            k.box((-0.72, -0.13, 3.64 + i * 0.48), (0.72, 0, 3.70 + i * 0.48), WHITE, 0.01)
        for x in (-1.08, 1.08):
            k.box((x - 0.2, -0.24, 2.95), (x + 0.2, 0, 3.2), WHITE, 0.02)
            k.box((x - 0.15, -0.16, 3.2), (x + 0.15, 0, 7.1), WHITE, 0.015)
            flutes(k, x - 0.13, x + 0.13, 3.35, 6.9, 0.16, 4)
            for z in (3.24, 5.05, 6.95):
                k.box((x - 0.18, -0.25, z), (x + 0.18, 0, z + 0.07), GOLD, 0.012)
        k.disc((0, -0.08, 6.15), (0, 1, 0), 0.80, 0.14, WHITE, 48)
        D.arc(k, (0, 6.15), 0.76, 0, 360, 0.06, 0.15, 0.19, GOLD, 48)
        k.disc((0, -0.15, 6.15), (0, 1, 0), 0.70, 0.02, SLATE, 48)
        for i in range(36):
            q = math.tau * i / 36
            k.lump((math.cos(q) * 0.66, -0.165, 6.15 + math.sin(q) * 0.66), (0.016,) * 3, GOLD, 0, 0, 1)
        k.emblem((0, -0.17, 6.15), 0.40, kind="medal", tris=9000)
        k.box((-1.4, -0.1, 7.15), (1.4, 0, 7.45), SLATE, 0)
        D.frieze(k, -1.3, 1.3, 7.3, 0.26, 0.1, GOLD, 0.43)
        D.dentils(k, -1.45, 1.45, 7.45, 7.54, 0.0, 0.2, WHITE, 0.2)
        D.moulding(k, -1.35, 1.35, [(0.18, 7.52), (0.26, 7.58), (0.34, 7.66), (0.36, 7.68), (0.36, 7.8), (0.3, 7.88), (0, 7.92)], WHITE, mitre=True)
        # The lantern room.
        D.pane(k, -0.86, 0.86, 8.05, 8.75, -0.42, 4, 2, GREY, 0.03)
        D.moulding(k, -1.35, 1.35, [(-0.3, 8.75), (-0.2, 8.8), (-0.14, 8.86), (-0.14, 8.95), (-0.35, 9.05)], WHITE, mitre=True)
    for t in (0, 90, 180, 270):
        k.place(face, t, rz(t) @ Vector((0, -1.35, 0)))
    k.box((-1.6, -1.6, 7.5), (1.6, 1.6, 7.9), WHITE, 0.02)
    k.box((-0.88, -0.88, 7.9), (0.88, 0.88, 8.8), RUBBER, 0)
    for x in (-0.95, 0.95):
        for y in (-0.95, 0.95):
            k.box((x - 0.1, y - 0.1, 7.9), (x + 0.1, y + 0.1, 8.8), WHITE, 0.02)
    k.box((-1.2, -1.2, 8.78), (1.2, 1.2, 8.93), WHITE, 0.03)
    k.turned((0, 0, 8.9), [(1.0, 0), (0.95, 0.12), (0.7, 0.36), (0.36, 0.52), (0.2, 0.58), (0.16, 0.8), (0.24, 0.86), (0.1, 0.95)], GREY, 28)
    k.pole((0, 0, 9.7), (0, 0, 13.0), 0.06, GREY, 12, 0, 0.3)
    for i, z in enumerate((10.3, 11.0, 11.7)):
        k.disc((0, 0, z), (0, 0, 1), 0.16 - i * 0.03, 0.05, GOLD, 16)
        t = i * 2.1
        c = Vector((math.cos(t) * 0.34, math.sin(t) * 0.34, z + 0.1))
        k.pole((0, 0, z), c, 0.02, GREY, 8)
        k.turned(c, [(0.03, 0), (0.17, 0.05), (0.25, 0.14), (0.17, 0.06), (0.03, 0.02)], WHITE, 18, rz(math.degrees(t) + 90) @ rx(70))
    for i in range(4):
        q = math.tau * (i + 0.5) / 4
        D.rope(k, (0, 0, 12.2), (math.cos(q) * 1.5, math.sin(q) * 1.5, 7.95), 0.06, 0.009, DARK, 6, 4)
    k.done()


@kit
def CR_Top_Stack():
    """The power house's cooling stack: ribs, hoops, a ladder in its cage, pipes round the foot."""
    k = K("CR_Top_Stack")
    k.box((-1.7, -1.7, 0), (1.7, 1.7, 0.3), CONCRETE, 0.03)
    k.turned((0, 0, 0.3), [(1.5, 0), (1.5, 0.5), (1.32, 0.7), (1.05, 1.7), (1.0, 2.6), (1.12, 3.1), (1.2, 3.15), (1.2, 3.3), (1.0, 3.3), (0.92, 2.9)], WHITE, 40)
    k.disc((0, 0, 3.2), (0, 0, 1), 0.95, 0.05, RUBBER, 28)
    for i in range(20):
        t = i / 20 * math.tau
        a = Vector((math.cos(t), math.sin(t), 0))
        k.tube([a * 1.53 + Vector((0, 0, 0.35)), a * 1.53 + Vector((0, 0, 0.82)), a * 1.35 + Vector((0, 0, 1.03)), a * 1.08 + Vector((0, 0, 2.0)), a * 1.03 + Vector((0, 0, 2.9)), a * 1.16 + Vector((0, 0, 3.42))], 0.028, WHITE, 6)
    for z, rad, what in ((0.55, 1.54, GREY), (0.95, 1.46, GOLD), (1.6, 1.21, GREY), (2.3, 1.08, GREY), (2.95, 1.05, GOLD)):
        k.disc((0, 0, z), (0, 0, 1), rad + 0.03, 0.06, what, 40)
        for i in range(20):
            t = (i + 0.5) / 20 * math.tau
            k.bolt(Vector((math.cos(t) * (rad + 0.03), math.sin(t) * (rad + 0.03), z)), Vector((math.cos(t), math.sin(t), 0)), 0.016, GREY)
    for x in (-0.2, 0.2):  # ladder
        k.tube([(x, -1.66, 0.3), (x, -1.62, 0.9), (x, -1.32, 1.8), (x, -1.24, 2.9), (x, -1.36, 3.7)], 0.02, GREY, 7)
    for i in range(12):
        z = 0.5 + i * 0.26
        y = -1.66 + (0 if z < 0.9 else min(0.40, (z - 0.9) * 0.30))
        k.pole((-0.2, y, z), (0.2, y, z), 0.012, GREY, 6)
    for i in range(3):
        rad = 1.6 - 0.0 * i
        a0 = 0.5 + 0.2 * i
        k.tube([(math.cos(a0 + t * 0.2) * rad, math.sin(a0 + t * 0.2) * rad, 0.42 + 0.13 * i) for t in range(int(12 - 2 * i))], 0.045, (GREY, GOLD, GREY)[i], 8, True)
    k.done()


@kit
def CR_Top_Glass():
    """The gardens' roof: green under a glass vault, gutters, water pipes, lamps over the rows."""
    k = K("CR_Top_Glass")
    w, d = 4.6, 2.6
    k.box((-w, -d, 0), (w, d, 0.3), WHITE, 0.03)
    k.box((-w + 0.1, -d + 0.1, 0.3), (w - 0.1, d - 0.1, 0.45), MUD, 0)
    r = k.r
    for y in (-1.8, -0.6, 0.6, 1.8):
        k.box((-w + 0.25, y - 0.32, 0.42), (w - 0.25, y - 0.28, 0.56), GREY, 0.004)
        k.box((-w + 0.25, y + 0.28, 0.42), (w - 0.25, y + 0.32, 0.56), GREY, 0.004)
        k.pole((-w + 0.25, y, 0.62), (w - 0.25, y, 0.62), 0.018, GOLD, 7)
    for i in range(110):
        x, y = r.uniform(-w + 0.4, w - 0.4), r.choice((-1.8, -0.6, 0.6, 1.8)) + r.uniform(-0.22, 0.22)
        k.fern((x, y, 0.5), 6, r.uniform(0.25, 0.6), 0.08, 1.5, i)
    arch = [(-d + 0.05, 0.3), (-d + 0.15, 0.9), (-d * 0.55, 1.6), (0, 1.85), (d * 0.55, 1.6), (d - 0.15, 0.9), (d - 0.05, 0.3)]
    n = 12
    for i in range(n + 1):
        x = -w + 0.05 + (2 * w - 0.1) * i / n
        k.tube([(x, y, z) for y, z in arch], 0.045 if i % 3 == 0 else 0.022, WHITE, 6)
        if i % 3 == 0:
            for y, z in arch[1:-1]:
                k.lump((x, y, z), (0.065,) * 3, GOLD, 0, 0, 1)
    for y, z in arch[1:-1]:
        k.pole((-w, y, z), (w, y, z), 0.028, WHITE, 6)
    for s in (-1, 1):
        k.tube([(-w, s * (d + 0.06), 0.36), (w, s * (d + 0.06), 0.36)], 0.06, GREY, 8, True)
        D.dentils(k, -w, w, 0.05, 0.2, -d if s > 0 else d, (d + 0.05) * -s, WHITE, 0.4) if s < 0 else None
    for y in (-1.2, 1.2):
        k.box((-w + 0.4, y - 0.05, 1.42), (w - 0.4, y + 0.05, 1.46), GREY, 0.005)
        k.box((-w + 0.45, y - 0.015, 1.412), (w - 0.45, y + 0.015, 1.42), WARM, 0)
    k.done()


@kit
def CR_Top_Vent():
    k = K("CR_Top_Vent")
    k.box((-0.45, 0.05, 0.1), (0.45, 0.95, 0.2), CONCRETE, 0.012)
    k.box((-0.4, 0.1, 0.2), (0.4, 0.9, 0.62), WHITE, 0.025)
    k.place(lambda: grille(k, -0.3, 0.3, 0.27, 0.55, 0.012), 0, (0, 0.1, 0))
    k.turned((0, 0.5, 0.62), [(0.36, 0), (0.36, 0.05), (0.33, 0.08), (0.33, 0.02)], GREY, 24)
    k.disc((0, 0.5, 0.625), (0, 0, 1), 0.33, 0.01, RUBBER, 24)
    for i in range(7):
        t = i / 7 * 360
        k.box((0.03, 0.45, 0.645), (0.31, 0.56, 0.655), GREY, 0.002, rz(t) @ rx(18), (0, 0.5, 0.65))
    k.disc((0, 0.5, 0.66), (0, 0, 1), 0.06, 0.05, DARK, 14)
    for i in range(5):
        k.tube([(math.cos(t) * (0.08 + 0.065 * i), 0.5 + math.sin(t) * (0.08 + 0.065 * i), 0.705) for t in [math.tau * j / 20 for j in range(21)]], 0.004, GREY, 4)
    k.bolts([(x, 0.1, z) for x in (-0.37, 0.37) for z in (0.23, 0.59)], rad=0.01)
    k.done()


@kit
def CR_Top_Unit():
    k = K("CR_Top_Unit")
    k.box((-0.44, 0.05, 0.1), (0.44, 0.78, 0.18), CONCRETE, 0.01)
    for x in (-0.36, 0.36):
        k.box((x - 0.05, 0.08, 0.18), (x + 0.05, 0.74, 0.24), RUBBER, 0.006)
    k.box((-0.4, 0.1, 0.24), (0.4, 0.72, 1.0), WHITE, 0.022)
    k.box((-0.42, 0.08, 0.98), (0.42, 0.74, 1.03), GREY, 0.01)
    k.place(lambda: grille(k, -0.34, 0.08, 0.32, 0.92, 0.01), 0, (0, 0.1, 0))
    k.box((0.14, 0.085, 0.4), (0.35, 0.1, 0.9), GREY, 0.004)
    k.disc((0.245, 0.08, 0.76), (0, 1, 0), 0.05, 0.014, GOLD, 16)
    k.bolts([(x, 0.085, z) for x in (0.16, 0.33) for z in (0.43, 0.87)], rad=0.008)
    for q, what in ((0.36, GREY), (0.5, GOLD)):
        k.tube([(0.4, q, 0.45), (0.47, q, 0.45), (0.47, q, 0.15), (0.47, 0.98, 0.15)], 0.028, what, 9, True)
    D.cable(k, [(-0.4, 0.6, 0.6), (-0.46, 0.7, 0.3), (-0.44, 0.98, 0.14)], 0.012)
    k.done()


@kit
def CR_Top_Dish():
    k = K("CR_Top_Dish")
    k.box((-0.26, 0.24, 0.1), (0.26, 0.76, 0.2), CONCRETE, 0.015)
    k.box((-0.2, 0.3, 0.2), (0.2, 0.7, 0.34), GREY, 0.02)
    k.turned((0, 0.5, 0.34), [(0.12, 0), (0.1, 0.05), (0.06, 0.1), (0.055, 0.46), (0.09, 0.5), (0.09, 0.56)], WHITE, 16)
    for s in (-1, 1):
        k.box((s * 0.08 - 0.012, 0.42, 0.82), (s * 0.08 + 0.012, 0.58, 1.05), GREY, 0.008)
    m, c = rx(48), Vector((0, 0.42, 0.98))
    k.turned(c, [(0.05, 0), (0.28, 0.08), (0.46, 0.24), (0.48, 0.25), (0.28, 0.1), (0.05, 0.03)], WHITE, 28, m)
    for i in range(12):
        t = math.tau * i / 12
        k.tube([c + m @ Vector((math.cos(t) * a, math.sin(t) * a, b)) for a, b in ((0.08, -0.004), (0.28, 0.068), (0.46, 0.226))], 0.008, GREY, 4)
    tip = c + m @ Vector((0, 0, 0.42))
    for t in (0.5, 2.6, 4.7):
        k.pole(c + m @ Vector((math.cos(t) * 0.38, math.sin(t) * 0.38, 0.17)), tip, 0.008, GREY, 5)
    k.lump(tip, (0.04, 0.04, 0.05), GOLD, 0)
    D.cable(k, [(0.0, 0.62, 0.8), (0.12, 0.7, 0.34), (0.3, 0.9, 0.14)], 0.01)
    k.done()


# ---- the rampart ----
def cast(name, shift):
    """Cast walls: a battered foot, tie holes, mouldings and the breastwork. Both sides alike."""
    k = K(name, shift)
    k.box((-0.5, -0.27, 0), (0.5, 0.27, 3.35), CONCRETE, 0.0)

    def side():
        D.moulding(k, -0.5, 0.5, [(0.44, 0), (0.44, 0.10), (0.42, 0.12), (0.36, 0.46), (0.33, 0.48), (0.345, 0.50), (0.345, 0.54), (0.27, 0.58)], CONCRETE)
        k.box((-0.5, -0.285, 2.86), (0.5, -0.26, 3.10), SLATE, 0)
        D.frieze(k, -0.5, 0.5, 2.98, 0.22, 0.285, GOLD, 0.333)
        D.moulding(k, -0.5, 0.5, [(0.27, 2.78), (0.31, 2.79), (0.31, 2.85), (0.27, 2.86)], WHITE)
        D.dentils(k, -0.5, 0.5, 3.12, 3.20, 0.2, 0.35, WHITE, 0.125)
        D.moulding(k, -0.5, 0.5, [(0.27, 3.10), (0.30, 3.12), (0.30, 3.20), (0.36, 3.22), (0.40, 3.28), (0.42, 3.30), (0.42, 3.42), (0.38, 3.48), (0.2, 3.52)], WHITE)
        for i in range(2):
            D.tuft(k, (k.r.uniform(-0.5, 0.5), -0.46, 0), 9, k.r.uniform(0.1, 0.25), i + shift * 5)
    k.place(side)
    k.place(side, 180)
    k.box((-0.5, -0.32, 3.5), (0.5, -0.16, 3.98), WHITE, 0.01)
    k.box((-0.42, -0.334, 3.6), (0.42, -0.315, 3.88), GREY, 0.005)
    D.moulding(k, -0.5, 0.5, [(0.33, 3.96), (0.36, 3.98), (0.37, 4.0), (0.37, 4.05), (0.30, 4.08), (0.12, 4.08)], WHITE)
    return k


@kit
def CR_Rampart_A():
    k = cast("CR_Rampart_A", 0)

    def side():
        for z0, z1 in ((0.60, 1.66), (1.69, 2.76)):
            D.coffer(k, -0.488, 0.488, z0, z1, 0.29, WHITE, None, 2, 0.045, 0.016)
            k.bolts([(x, -0.322, z0 + 0.03 + (z1 - z0 - 0.06) * i / 4) for x in (-0.46, 0.46) for i in range(5)], rad=0.010)
        for i in range(5):
            k.box((-0.3, -0.30, 1.9 + i * 0.15), (0.3, -0.28, 1.955 + i * 0.15), SLATE, 0.008)
    k.place(side)
    k.place(side, 180)
    k.done()


@kit
def CR_Rampart_B():
    """The pier: it carries a lamp and holds the wall up."""
    k = cast("CR_Rampart_B", 1)

    def side():
        k.box((-0.26, -0.56, 0), (0.26, -0.2, 0.5), CONCRETE, 0.03)
        k.box((-0.2, -0.44, 0.5), (0.2, -0.2, 3.1), WHITE, 0.02)
        flutes(k, -0.17, 0.17, 0.7, 2.0, 0.44, 5)
        for z in (0.56, 0.62, 2.04, 2.7):
            k.box((-0.22, -0.495, z), (0.22, -0.2, z + 0.04), GOLD, 0.008)
        k.box((-0.13, -0.455, 2.16), (0.13, -0.43, 2.62), SLATE, 0.004)
        D.lantern(k, (0, -0.45, 2.52), 1.15)
        k.box((-0.23, -0.5, 2.78), (0.23, -0.2, 3.16), WHITE, 0.02)
        D.arc(k, (0, 2.97), 0.11, 0, 360, 0.028, 0.5, 0.52, GOLD, 26)
        for s in (-1, 1):
            D.coffer(k, min(s * 0.49, s * 0.22), max(s * 0.49, s * 0.22), 0.60, 2.76, 0.28, WHITE, GREY, 2, 0.035, 0.014)
    k.place(side)
    k.place(side, 180)
    k.done()


@kit
def CR_Rampart_Corner():
    k = K("CR_Rampart_Corner")
    k.box((-0.52, -0.52, 0), (0.52, 0.52, 0.5), CONCRETE, 0.04)
    k.box((-0.47, -0.47, 0.5), (0.47, 0.47, 0.62), WHITE, 0.03)
    k.box((-0.38, -0.38, 0.6), (0.38, 0.38, 4.2), WHITE, 0.02)

    def side():
        for z0, z1 in ((0.66, 1.5), (1.54, 2.4), (2.44, 3.3)):
            D.coffer(k, -0.36, 0.36, z0, z1, 0.385, WHITE, GREY if z0 < 2 else SLATE, 2, 0.04, 0.016)
        orbits(k, (0, 2.87), 0.26, 0.385, 3)
        k.box((-0.4, -0.40, 3.4), (0.4, -0.36, 3.72), SLATE, 0)
        D.frieze(k, -0.4, 0.4, 3.56, 0.24, 0.40, GOLD, 0.4)
        D.dentils(k, -0.42, 0.42, 3.76, 3.86, 0.3, 0.47, WHITE, 0.14)
        D.moulding(k, 0.0, 0.0, [(0.42, 3.84), (0.46, 3.88), (0.5, 3.95), (0.52, 3.97), (0.52, 4.1), (0.48, 4.18), (0.3, 4.24)], WHITE, mitre=True)
    for t in (0, 90, 180, 270):
        k.place(side, t)
    k.turned((0, 0, 4.2), [(0.36, 0), (0.34, 0.08), (0.14, 0.16), (0.10, 0.3), (0.16, 0.36), (0.08, 0.42)], WHITE, 20)
    k.lump((0, 0, 4.82), (0.2,) * 3, GOLD, 0, 0, 3)
    m = rx(28) @ ry(20)
    for rad, tilt in ((0.34, 0), (0.28, 70)):
        k.tube([Vector((0, 0, 4.82)) + ry(tilt) @ m @ Vector((math.cos(t) * rad, math.sin(t) * rad, 0)) for t in [math.tau * i / 40 for i in range(41)]], 0.02, WHITE, 8)
    k.done()


@kit
def CR_Gate():
    """Five metres: two stepped pylons with relief and cloth, a bridge with the mark over the road, lamps on arms, and the
    leaves' edges in their slots."""
    k = K("CR_Gate")
    for s in (-1, 1):
        x = s * 3.0
        near = s * 2.52
        k.box((min(near, s * 3.62), -0.86, 0), (max(near, s * 3.62), 0.86, 0.5), CONCRETE, 0.04)
        k.box((min(near + s * 0.01, s * 3.54), -0.76, 0.5), (max(near + s * 0.01, s * 3.54), 0.76, 0.78), WHITE, 0.03)
        k.box((x - 0.44, -0.58, 0.78), (x + 0.44, 0.58, 5.6), WHITE, 0.02)

        def front(x=x, t=0):
            for a in (-0.36, 0.36):
                k.box((a - 0.1, -0.12, 0.78), (a + 0.1, 0, 1.06), WHITE, 0.015)
                k.box((a - 0.08, -0.06, 1.06), (a + 0.08, 0, 5.1), WHITE, 0.01)
                flutes(k, a - 0.07, a + 0.07, 1.2, 4.95, 0.06, 3)
                for z in (1.09, 3.05, 5.0):
                    k.box((a - 0.10, -0.12, z), (a + 0.10, 0, z + 0.05), GOLD, 0.008)
            D.coffer(k, -0.25, 0.25, 0.85, 2.05, 0.01, WHITE, SLATE, 2, 0.04, 0.016)
            orbits(k, (0, 1.45), 0.17, 0.01, 7)
            k.box((-0.26, -0.03, 2.08), (0.26, 0, 5.1), SLATE, 0)
            k.box((-0.48, -0.06, 5.12), (0.48, 0, 5.42), SLATE, 0)
            D.frieze(k, -0.45, 0.45, 5.27, 0.24, 0.06, GOLD, 0.3)
            D.dentils(k, -0.48, 0.48, 5.44, 5.54, 0.0, 0.14, WHITE, 0.16)
            D.moulding(k, -0.54, 0.54, [(0.06, 5.42), (0.12, 5.46), (0.12, 5.54), (0.18, 5.58), (0.25, 5.66), (0.27, 5.68), (0.27, 5.84), (0.2, 5.92), (0, 5.98)], WHITE)
        k.place(front, 0, (x, -0.58, 0))
        k.place(front, 180, (x, 0.58, 0))
        out = (90 if s > 0 else -90)

        def flank():
            for z0, z1 in ((0.9, 2.3), (2.36, 3.7), (3.76, 5.06)):
                D.coffer(k, -0.5, 0.5, z0, z1, 0.0, WHITE, GREY, 2, 0.05, 0.016)
        k.place(flank, out, (x + s * 0.44, 0, 0))
        k.box((x - 0.5, -0.64, 5.6), (x + 0.5, 0.64, 5.96), WHITE, 0.015)
        k.box((x - 0.4, -0.5, 5.96), (x + 0.4, 0.5, 6.2), WHITE, 0.03)
        k.turned((x, 0, 6.2), [(0.34, 0), (0.32, 0.07), (0.13, 0.16), (0.1, 0.34), (0.17, 0.4), (0.08, 0.46)], WHITE, 20)
        k.lump((x, 0, 6.9), (0.24,) * 3, GOLD, 0, 0, 3)
        k.tube([Vector((x, 0, 6.9)) + rx(26) @ ry(s * 20) @ Vector((math.cos(t) * 0.42, math.sin(t) * 0.42, 0)) for t in [math.tau * i / 44 for i in range(45)]], 0.024, WHITE, 8)
        for q in (-1, 1):
            k.box((x + q * 0.2 - 0.02, -0.86, 4.84), (x + q * 0.2 + 0.02, -0.6, 4.88), GOLD, 0.006)
        k.pole((x - 0.3, -0.84, 4.86), (x + 0.3, -0.84, 4.86), 0.02, GOLD, 10)
        k.place(lambda: cloth(k, 0.5, 2.15, 4.84, 0.0, 2 + s, 5), 0, (x, -0.84, 0))
        k.place(lambda: D.lantern(k, (0, 0, 3.4), 1.7), 90 if s < 0 else -90, (near + s * 0.05, -0.32, 0))
        # The leaf slides out of the way into the wall: its edge and rail show.
        k.box((near - 0.05, -0.12, 0.05), (near + 0.05, 0.12, 3.9), DARK, 0.01)
        for i in range(9):
            k.box((near - 0.06, -0.09, 0.3 + i * 0.4), (near + 0.06, 0.09, 0.42 + i * 0.4), GREY, 0.008)
    k.box((-2.65, -0.42, 4.0), (2.65, 0.42, 4.95), WHITE, 0.0)

    def bridge():
        D.moulding(k, -2.6, 2.6, [(0.0, 3.92), (0.10, 3.94), (0.13, 3.99), (0.13, 4.06), (0.05, 4.10)], WHITE, False)
        for i in range(6):
            x = -2.15 + i * 0.86
            if abs(x) > 0.7:
                D.coffer(k, x - 0.40, x + 0.40, 4.13, 4.66, 0.01, WHITE, SLATE, 2, 0.04, 0.02)
                for j in range(4):
                    D.arc(k, (x, 4.22), 0.09 + 0.085 * j, 12, 168, 0.02, 0.01, 0.032, GOLD if j % 2 else WHITE)
        D.dentils(k, -2.6, 2.6, 4.70, 4.79, 0.0, 0.12, WHITE, 0.14)
        D.moulding(k, -2.6, 2.6, [(0.04, 4.68), (0.10, 4.70), (0.10, 4.79), (0.17, 4.82), (0.23, 4.88), (0.25, 4.90), (0.25, 5.02), (0.19, 5.09), (-0.1, 5.12)], WHITE, False)
        k.box((-2.6, -0.258, 4.945), (2.6, -0.245, 4.962), GOLD, 0)
        for i in range(11):  # a rail of rings on top
            x = -2.25 + i * 0.45
            D.arc(k, (x, 5.30), 0.17, 0, 360, 0.035, 0.02, 0.06, WHITE, 22)
            k.box((x + 0.2, -0.06, 5.1), (x + 0.25, -0.02, 5.5), WHITE, 0.006)
        k.box((-2.5, -0.075, 5.49), (2.5, -0.005, 5.54), WHITE, 0.01)
        k.disc((0, -0.10, 4.55), (0, 1, 0), 0.84, 0.26, WHITE, 56)
        D.arc(k, (0, 4.55), 0.80, 0, 360, 0.07, 0.23, 0.27, GOLD, 56)
        k.disc((0, -0.235, 4.55), (0, 1, 0), 0.73, 0.02, SLATE, 56)
        for i in range(48):
            q = math.tau * i / 48
            k.lump((math.cos(q) * 0.69, -0.25, 4.55 + math.sin(q) * 0.69), (0.014,) * 3, GOLD, 0, 0, 1)
        k.emblem((0, -0.255, 4.55), 0.42, kind="medal", tris=9000)
    k.place(bridge, 0, (0, -0.42, 0))
    k.place(bridge, 180, (0, 0.42, 0))
    for x in (-1.6, 0, 1.6):
        k.place(lambda: D.lantern(k, (0, 0.17 * 1.3, 0), 1.3), 0, (x, 0, 4.0))
    k.done()
