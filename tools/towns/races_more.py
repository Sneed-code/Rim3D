"""The kin's towns: the Ropewalk (cats), the Gamekeepers (panthers), the Overland Post (wolves), the Sixpenny Fair (foxes) and the Sluice
Board (lizards). Second half of races.py, made of the same few ways to build."""
import math
import random

from mathutils import Vector

import detail as D
from kit import (BARK, BEAM, BONE, BRASS, CANE, CLAY, CLOTH, CONCRETE, DARK, FADED, FIELD, GREY, HIDE, IRON, K, LEAF, LIME, LINEN, LOG, MAT, MUD, NAVY,
                 PAINT_BLUE, PAINT_CREAM, PAINT_RED, REED, ROPE, RUBBER, RUST, S, SILT, SILVER, SLATE, STONE, TARP, WOOD, ZINC, kit, noise, rx, ry, rz)
from line import number, swept
from races import TAU, TOP, around, boards, canvas, dry_rampart, fill_with, framed_door, ground, masonry, roofset, slabs, turf, twoways, window


# ---- the Ropewalk (cats): shared cane walls and thatch, and over them everything a ship hangs up ----
def ratlines(k, a0, a1, b0, b1, rows=9, ropes=4, sheet=ROPE):
    """A net to climb by: from the edge a0-a1 to the edge b0-b1."""
    a0, a1, b0, b1 = map(Vector, (a0, a1, b0, b1))
    sag = Vector((0, 0, -0.03 * (a0 - b0).length))

    def p(u, v):
        return a0.lerp(a1, u).lerp(b0.lerp(b1, u), v) + sag * 4 * v * (1 - v)
    for i in range(ropes):
        k.tube([p(i / (ropes - 1), j / 8) for j in range(9)], 0.013 if i in (0, ropes - 1) else 0.009, sheet, 6)
    for j in range(1, rows):
        k.tube([p(u, j / rows) + Vector((0, 0, -0.012 * math.sin(math.pi * u))) for u in (0, 0.33, 0.67, 1)], 0.008, sheet, 5)
        for i in range(ropes):
            c = p(i / (ropes - 1), j / rows)
            k.lump(c, (0.018, 0.018, 0.02), sheet, 0.1, j * 7 + i, 1)


def coil(k, at, rad, n, rope=0.017, sheet=ROPE, flat=1.0):
    a = Vector(at)
    for j in range(n):
        q = rad - 0.012 * (j % 2)
        k.tube([a + Vector((math.cos(t) * q, math.sin(t) * q * flat, rope + rope * 1.85 * j + 0.004 * math.sin(3 * t + j))) for t in [TAU * i / 20 for i in range(21)]], rope, sheet, 7)


@kit
def RT_Cat_Small():
    k = K("RT_Cat_Hang_Coils")
    k.box((-0.42, -0.13, 1.94), (0.42, -0.08, 2.04), WOOD, 0.008)
    for i, x in enumerate((-0.3, 0.0, 0.29)):
        k.pole((x, -0.1, 1.99), (x, -0.21, 2.02), 0.015, WOOD, 7)
        for j in range(5):
            a, b = 0.095 + 0.008 * j, 0.2 + 0.05 * (i == 1) + 0.012 * ((j * 3) % 4)
            k.tube([(x + math.cos(t) * a, -0.15 - 0.011 * (j % 3), 1.82 - 0.05 * (i == 1) + math.sin(t) * b) for t in [TAU * q / 18 for q in range(19)]], 0.011, (ROPE, LINEN, CLOTH)[i], 6)
        k.tie((x, -0.16, 1.8), (0, 0, 1), 0.1, 3)
    k.done()
    k = K("RT_Cat_Hang_Hammock")
    for s in (-1, 1):
        k.pole((s * 0.44, -0.08, 2.0), (s * 0.44, -0.16, 2.0), 0.014, RUST, 7)
    k.grid(lambda i, j: Vector((-0.4 + 0.08 * i / 3, -0.13 - 0.11 * math.sin(math.pi * i / 30) * math.sin(math.pi * j / 18), 1.95 - 0.62 * math.sin(math.pi * i / 30) + (0.24 * j / 18 - 0.12) * math.sin(math.pi * i / 30))), 30, 18, TARP)
    k.grid(lambda i, j: Vector((0.4 - 0.08 * i / 3, -0.126 - 0.11 * math.sin(math.pi * i / 30) * math.sin(math.pi * j / 18), 1.95 - 0.62 * math.sin(math.pi * i / 30) + (0.24 * j / 18 - 0.12) * math.sin(math.pi * i / 30))), 30, 18, TARP)
    k.bm.faces.ensure_lookup_table()
    k.lay([f for f in k.bm.faces if len(f.verts) == 4 and k.slots[f.material_index] == TARP], TARP, normal=Vector((0, 1, 0)))
    for s in (-1, 1):
        k.tube([(s * 0.44, -0.15, 2.0), (s * 0.4, -0.14, 1.95)], 0.012, ROPE, 6)
    k.done()
    k = K("RT_Cat_Hang_Blocks")
    for i in range(5):
        x, z, s = -0.36 + 0.18 * i, 1.62 + 0.11 * ((i * 2) % 3), 0.7 + 0.12 * (i % 3)
        k.tube([(x, -0.09, 2.1), (x, -0.14, 2.09), (x, -0.14, z + 0.2 * s)], 0.008, ROPE, 5)
        for q in (-1, 1):
            k.lump((x, -0.15 + q * 0.035 * s, z), (0.065 * s, 0.018, 0.105 * s), WOOD, 0.03, i)
        k.disc((x, -0.15, z), (0, 1, 0), 0.05 * s, 0.05 * s, BRASS, 14)
        k.tube([(x, -0.15, z - 0.1 * s), (x + 0.01, -0.145, z - 0.36), (x + 0.02 * (i % 2), -0.14, z - 0.62)], 0.009, ROPE, 5)
    k.done()
    k = K("RT_Cat_Foot_Coil")
    coil(k, (-0.12, -0.22, 0), 0.13, 7)
    coil(k, (0.26, -0.24, 0), 0.1, 4, 0.02, LINEN)
    k.tube(swept((-0.12, -0.1, 0.2), (-0.3, -0.1, 0.4), (-0.42, -0.08, 1.9), 12), 0.015, ROPE, 6)
    k.done()
    k = K("RT_Cat_Foot_Barrel")
    k.turned((-0.12, -0.22, 0), [(0.105, 0), (0.125, 0.12), (0.135, 0.27), (0.125, 0.42), (0.105, 0.54), (0.09, 0.54), (0.09, 0.5)], WOOD, 18)
    for z in (0.07, 0.17, 0.37, 0.47):
        k.disc((-0.12, -0.22, z), (0, 0, 1), 0.128 if 0.1 < z < 0.44 else 0.118, 0.022, RUST, 18)
    D.sack(k, (0.2, -0.21, 0), (0.15, 0.12, 0.3), CLOTH, 5)
    k.pole((-0.1, -0.2, 0.3), (0.04, -0.12, 1.5), 0.022, WOOD, 8)
    k.done()


@kit
def RT_Cat_Crown_Nest():
    """On every roof a place to lie: a mast through the ridge, a round top, a net down both slopes."""
    k = K("RT_Cat_Crown_Nest")
    k.pole((0, 0, -1.8), (0.02, 0, 3.6), 0.085, LOG, 13, 0.02, 0.7)
    k.turned((0, 0, 1.4), [(0.2, -0.24), (0.5, -0.02), (0.62, 0.0), (0.64, 0.06), (0.5, 0.07)], WOOD, 20)
    for i in range(12):
        t = TAU * i / 12
        if i != 9:
            k.pole((math.cos(t) * 0.58, math.sin(t) * 0.58, 1.44), (math.cos(t) * 0.66, math.sin(t) * 0.66, 1.98), 0.02, CANE, 7)
    k.tube([(math.cos(t) * 0.66, math.sin(t) * 0.66, 1.98) for t in [TAU * (i - 2.4) / 24 for i in range(23)]], 0.026, WOOD, 8, True)
    k.lump((0.12, 0.1, 1.53), (0.38, 0.34, 0.09), LINEN, 0.35, 3)
    k.lump((-0.2, -0.1, 1.57), (0.2, 0.15, 0.09), FADED, 0.3, 8)
    for s in (-1, 1):
        ratlines(k, (-0.3, s * 0.5, 1.4), (0.3, s * 0.5, 1.4), (-0.75, s * 1.75, -1.25), (0.75, s * 1.75, -1.25), 12, 5)
        D.rope(k, (0, 0, 3.4), (s * 1.9, 0, 0.25), 0.05, 0.01)
    k.pole((-0.8, 0.05, 2.9), (0.8, 0.05, 2.94), 0.035, LOG, 9, 0, 0.7)
    D.rag(k, 0.06, 0.62, 2.42, 2.92, 0.02, (FADED), 5, 4, 0.07, 1)
    k.done()


@kit
def RT_Cat_Line():
    for n in range(2, 8):
        far = n + 0.75
        k = K(f"RT_Cat_Line_Walk_{n}", n)  # the way they go home: a rope to walk on, two for the hands
        z = 2.95
        foot = [Vector((0, -far * i / 14, z - 0.5 * 4 * 0.12 * n / 4 * (i / 14) * (1 - i / 14))) for i in range(15)]
        k.tube(foot, 0.024, ROPE, 8)
        hand = []
        for s in (-1, 1):
            q = [p + Vector((s * (0.12 + 0.2 * math.sin(math.pi * i / 14)), 0, 0.05 + 0.62 * math.sin(math.pi * i / 14) ** 0.6)) for i, p in enumerate(foot)]
            k.tube(q, 0.015, ROPE, 6)
            hand.append(q)
        for i in range(1, 14):
            for s, q in zip((-1, 1), hand):
                k.tube([foot[i] + Vector((s * 0.02, 0, -0.012)), (foot[i] + q[i]) / 2 + Vector((s * 0.025, 0, -0.03)), q[i]], 0.007, ROPE, 5)
                k.lump(q[i], (0.02, 0.024, 0.02), ROPE, 0.1, i, 1)
            if i % 2:
                k.tie(foot[i], (0, 1, 0), 0.024, 2)
                lie = (foot[i + 1] - foot[i - 1]).normalized()
                for t in (-0.06, 0.06):  # barrel staves lashed on, for whoever carries something
                    c = foot[i] + lie * t + Vector((0, 0, 0.03))
                    k.box((c.x - 0.17, c.y - 0.045, c.z - 0.009), (c.x + 0.17 + 0.03 * t, c.y + 0.045, c.z + 0.009), (WOOD, SILVER, LOG)[(i + n) % 3], 0.004)
        k.done()
        k = K(f"RT_Cat_Line_Net_{n}", n)  # and a net full of whatever must stay dry
        a, b = (0, 0, 2.95), (0, -far, 2.95)
        pts = D.rope(k, a, b, 0.1, 0.014, ROPE, 14)
        r = k.r
        for i in range(2, 13, 3 if n > 3 else 5):
            c = pts[i] - Vector((0, 0, 0.42))
            for j in range(8):
                t = TAU * j / 8
                k.tube([pts[i], c + Vector((math.cos(t) * 0.12, math.sin(t) * 0.12, 0.16)), c + Vector((math.cos(t) * 0.17, math.sin(t) * 0.17, 0)), c - Vector((0, 0, 0.17))], 0.006, ROPE, 5)
            for z_ in (-0.08, 0.02, 0.12):
                q = 0.17 * math.cos(z_ * 5)
                k.tube([c + Vector((math.cos(t) * q, math.sin(t) * q, z_)) for t in [TAU * j / 12 for j in range(13)]], 0.005, ROPE, 5)
            k.lump(c, (0.135, 0.13, 0.13), (CLOTH, LINEN, CLAY, TARP)[r.randrange(4)], 0.25, i)
        k.done()


@kit
def RT_Cat_Gate():
    """Two lower masts, a yard across with its sail furled, climbing nets instead of gate posts."""
    k = K("RT_Cat_Gate")
    for s in (-1, 1):
        k.pole((s * 2.9, 0, 0), (s * 2.86, 0, 8.4), 0.17, LOG, 16, 0.01, 0.6)
        for z in (0.5, 2.6, 5.0):
            k.tie((s * 2.9, 0, z), (0, 0, 1), 0.165, 6)
        ratlines(k, (s * 3.0, -0.1, 5.4), (s * 3.0, 0.1, 5.4), (s * 4.0, -0.75, 0.05), (s * 4.0, 0.75, 0.05), 16, 5)
        k.box((s * 4.0 - 0.1, -0.85, 0), (s * 4.0 + 0.1, 0.85, 0.12), BEAM, 0.02)
        for i in range(8):
            k.box((s * 2.55 - 0.025, 0.4 + 0.3 * i, 0.12), (s * 2.55 + 0.025, 0.68 + 0.3 * i, 2.6 - 0.05 * (i % 3)), (WOOD, SILVER)[i % 2], 0.01)
        for z in (0.5, 2.1):
            k.box((s * 2.55 - 0.05, 0.4, z), (s * 2.55 + 0.05, 2.78, z + 0.12), BEAM, 0.01)
        coil(k, (s * 2.9, -0.45, 0), 0.22, 6, 0.03)
        k.turned((s * 2.86, 0, 6.3), [(0.2, -0.2), (0.55, 0), (0.6, 0.05), (0.2, 0.07)], WOOD, 18)
        for t in range(3):
            D.rope(k, (s * 2.86, 0, 8.2), (s * (2.86 + 1.1 * math.cos(t * 2.1)), 1.1 * math.sin(t * 2.1), 6.3), 0.02, 0.011)
    k.pole((-4.1, -0.24, 5.55), (4.1, -0.24, 5.6), 0.12, LOG, 13, 0.02)
    r = k.r
    k.grid(lambda i, j: Vector((-3.7 + 7.4 * i / 48, -0.26 + (0.17 + 0.05 * noise.noise(Vector((i * 0.7, j, 2))) - 0.03 * (i % 6 == 0)) * math.cos(TAU * j / 12), 5.38 + (0.19 + 0.05 * noise.noise(Vector((i * 0.7, j, 7))) - 0.05 * (i % 6 == 0)) * math.sin(TAU * j / 12))), 48, 12, LINEN)
    for i in range(1, 8):
        x = -3.7 + 7.4 * i / 8
        k.tube([(x, -0.26 + 0.24 * math.cos(t), 5.42 + 0.28 * math.sin(t)) for t in [TAU * q / 14 for q in range(15)]], 0.014, ROPE, 6)
        k.tube([(x, -0.26, 5.14), (x + 0.02, -0.25, 4.9), (x, -0.25, 4.72 + r.uniform(-0.1, 0.1))], 0.009, ROPE, 5)
    for s in (-1, 1):
        D.rope(k, (s * 4.0, -0.24, 5.6), (s * 2.9, 0, 8.1), 0.0, 0.013)
    D.rope(k, (-2.86, 0, 7.6), (2.86, 0, 7.6), 0.35, 0.012)
    for i in range(9):  # signal flags, washed out
        x = -2.3 + 0.575 * i
        z = 7.6 - 0.35 * 4 * ((x + 2.86) / 5.72) * (1 - (x + 2.86) / 5.72)
        D.rag(k, x - 0.2, x + 0.2, z - 0.42, z, -0.01, (FADED, TARP, LINEN, NAVY)[i % 4], i, 2, 0.05, 0, nz=8)
    k.done()


@kit
def TW_ShipMast():
    """The middle of the town is a mast: three yards, two tops, nets on four sides, a bench round the foot."""
    k = K("TW_ShipMast")
    k.turned((0, 0, 0), [(1.25, 0), (1.25, 0.42), (1.18, 0.46), (0.9, 0.46), (0.88, 0.2)], WOOD, 24)
    for i in range(8):
        t = TAU * i / 8
        k.box((-0.05, -1.29, 0.0), (0.05, -1.2, 0.46), BEAM, 0.008, rz(math.degrees(t)), (0, 0, 0))
    k.pole((0, 0, 0), (0.03, 0, 8.4), 0.26, LOG, 20, 0.01, 0.75)
    k.pole((0.16, 0, 7.4), (0.12, 0, 12.6), 0.14, LOG, 14, 0.01, 0.55)
    for z in (0.9, 2.2, 3.6, 5.0):
        k.disc((0, 0, z), (0, 0, 1), 0.262, 0.08, IRON, 20)
    for z, w in ((6.4, 1.15), (10.6, 0.7)):
        k.turned((0.05, 0, z), [(0.25, -0.4), (w - 0.1, -0.05), (w, 0), (w, 0.06), (w - 0.08, 0.07)], WOOD, 22)
        for i in range(12):
            t = TAU * i / 12
            k.pole((0.05 + math.cos(t) * (w - 0.06), math.sin(t) * (w - 0.06), z), (0.05 + math.cos(t) * w, math.sin(t) * w, z + 0.6), 0.02, CANE, 6)
        k.tube([(0.05 + math.cos(t) * w, math.sin(t) * w, z + 0.6) for t in [TAU * q / 26 for q in range(27)]], 0.024, WOOD, 7)
    for turn in range(4):
        def net():
            ratlines(k, (-0.28, -0.95, 6.35), (0.28, -0.95, 6.35), (-0.85, -1.22, 0.5), (0.85, -1.22, 0.5), 18, 5)
        k.place(net, 90 * turn)
        t = TAU * (turn + 0.5) / 4
        D.rope(k, (0.12, 0, 12.4), (math.cos(t) * 1.1, math.sin(t) * 1.1, 6.9), 0.0, 0.014)
    for z, w, y in ((4.9, 3.4, -0.36), (8.2, 2.6, -0.24), (11.4, 1.7, -0.18)):
        k.pole((-w, y, z), (w, y, z + 0.04), 0.09, LOG, 12, 0.01)
        for s in (-1, 1):
            D.rope(k, (s * w * 0.95, y, z), (0.05, 0, z + 1.4), 0.0, 0.012)
        n = int(w * 5)
        for i in range(n):  # the bedding of half the town, airing
            x = -w * 0.9 + 1.8 * w * (i + 0.5) / n
            if (i * 7) % 3 and abs(x) > 0.35:
                D.rag(k, x - 0.15, x + 0.16, z - 0.5 - 0.35 * ((i * 5) % 3), z, y - 0.09, (LINEN, FADED, CLOTH, TARP)[(i * 3) % 4], i + int(z), 2, 0.05, 0, nz=8)
    k.done()


@kit
def TW_RopeReel():
    """Where the rope is laid: a top wheel with a crank, three strands, a trestle."""
    k = K("TW_RopeReel")
    for y in (-0.3, 0.3):
        for s in (-1, 1):
            k.pole((s * 0.42 - 0.35, y, 0), (-0.35, y * 0.8, 1.2), 0.045, WOOD, 9)
    k.pole((-0.35, -0.42, 1.12), (-0.35, 0.42, 1.12), 0.035, IRON, 9)
    for y in (-0.12, 0.12):
        c = Vector((-0.35, y, 1.12))
        k.tube([c + Vector((math.cos(t) * 0.42, 0, math.sin(t) * 0.42)) for t in [TAU * q / 26 for q in range(27)]], 0.024, WOOD, 8)
        for i in range(6):
            t = TAU * i / 6
            k.pole(c, c + Vector((math.cos(t) * 0.42, 0, math.sin(t) * 0.42)), 0.016, WOOD, 7)
    for j in range(8):
        q = 0.34 + 0.012 * (j % 3)
        k.tube([(-0.35 + math.cos(t) * q, -0.09 + 0.026 * j, 1.12 + math.sin(t) * q) for t in [TAU * i / 22 for i in range(23)]], 0.014, ROPE, 6)
    k.pole((-0.35, -0.42, 1.12), (-0.12, -0.42, 0.95), 0.02, IRON, 7)
    k.pole((-0.12, -0.42, 0.95), (-0.12, -0.58, 0.95), 0.022, WOOD, 8)
    for s in (-1, 1):
        k.pole((0.7, s * 0.3, 0), (0.7, s * 0.05, 1.0), 0.04, WOOD, 8)
    k.box((0.64, -0.2, 0.95), (0.76, 0.2, 1.05), BEAM, 0.012)
    for i in range(3):
        k.tube([(-0.02, -0.05 + 0.05 * i, 1.3), (0.35, -0.04 + 0.04 * i, 1.16), (0.7, -0.02 + 0.02 * i, 1.07), (0.95, 0, 0.8), (1.0, 0.05 * i, 0.1)], 0.014, ROPE, 6)
    coil(k, (0.72, 0.0, 0), 0.24, 4, 0.022)
    k.done()


# ---- the Gamekeepers (panthers): timber frames filled with limewash, on field stone ----
def framed(name, shift, extra=None, hole=None, brace=0):
    k = K(name, shift)
    foot = 0.62
    masonry(k, -0.5, 0.5, 0, foot, FIELD, (0.13, 0.24), (0.2, 0.45), 0.08, 0.045)
    k.box((-0.5, -0.155, foot), (0.5, 0, foot + 0.15), BEAM, 0.012)
    for a in around(hole, z0=foot + 0.15) if hole else ((-0.5, 0.5, foot + 0.15, TOP),):
        k.skin(*a, 0.045, LIME, 6, 10, 0.012, shift)
    k.box((-0.5, -0.115, 2.82), (0.5, 0, TOP), BEAM, 0.012)
    for s in (-1, 1):
        k.box((s * 0.5 - (0.075 if s > 0 else 0), -0.1, foot + 0.15), (s * 0.5 + (0.075 if s < 0 else 0), 0, 2.82), BEAM, 0.01)
        for z in (foot + 0.24, 2.72):
            k.disc((s * 0.462, -0.103, z), (0, 1, 0), 0.016, 0.02, LOG, 8)  # oak pegs
    if not hole:
        k.box((-0.43, -0.085, 1.78), (0.43, 0, 1.91), BEAM, 0.01)
    if brace:
        a, b = Vector((-brace * 0.42, 0, foot + 0.18)), Vector((brace * 0.4, 0, 1.78))
        d = (b - a).normalized()
        n = Vector((-d.z, 0, d.x)) * 0.06
        q = [a - n, a + n, b + n, b - n] if n.x * brace < 0 else [a + n, a - n, b - n, b + n]
        q = [Vector((p.x, -0.05, p.z)) for p in q]
        if (q[1] - q[0]).cross(q[2] - q[0]).y > 0:
            q.reverse()
        k.plate(q, 0.07, BEAM)
    ground(k, shift + 150, FIELD)
    if extra:
        extra(k)
    k.done()


def antlers(k, at, s=1.0, seed=0, turn=None):
    """A stag's antlers on their board, the skull's top left on."""
    a, m, r = Vector(at), turn if turn is not None else rz(0), random.Random(seed)
    k.lump(a + m @ Vector((0, -0.05, 0)) * s, (0.05 * s, 0.05 * s, 0.075 * s), BONE, 0.06, seed)
    for q in (-1, 1):
        beam = [Vector((q * (0.035 + 0.26 * math.sin(t * 1.9)), -0.06 - 0.10 * math.sin(t * 2.4), 0.05 + 0.46 * t)) for t in [i / 7 for i in range(8)]]
        k.tube([a + m @ p * s for p in beam], 0.019 * s, BONE, 8, True)
        for i, long in ((1, 0.17), (3, 0.15), (5, 0.14), (6, 0.1)):
            p = beam[i]
            e = p + Vector((q * r.uniform(-0.02, 0.05), -0.12 - 0.02 * i / 5, long))
            mid = p.lerp(e, 0.5) + Vector((0, -0.03, -0.02))
            k.tube([a + m @ v * s for v in (p, mid)], 0.013 * s, BONE, 7)
            k.pole(a + m @ mid * s, a + m @ e * s, 0.013 * s, BONE, 7, 0, 0.3)


@kit
def RT_Panther_Wall():
    def d(k):  # vermin list: what may be shot without asking, one paw each
        k.box((-0.3, -0.11, 1.1), (0.3, -0.05, 1.6), SILVER, 0.008)
        for i in range(6):
            x = -0.24 + 0.095 * i
            k.pole((x, -0.11, 1.52), (x, -0.13, 1.52), 0.006, RUST, 6)
            k.lump((x, -0.13, 1.45), (0.018, 0.014, 0.055), HIDE, 0.1, i, 1)
    for i, (letter, extra, brace) in enumerate((("A", None, 0), ("B", None, 1), ("C", None, -1), ("D", d, 0))):
        framed(f"RT_Panther_Wall_{letter}", i, extra, None, brace)

    def w(k):
        window(k, -0.29, 0.29, 1.28, 1.98, BEAM, BEAM, 3, 4, BEAM, SILVER, SILVER, 70)
    framed("RT_Panther_Wall_W", 4, w, (-0.29, 0.29, 1.28, 1.98))


@kit
def RT_Panther_Corner():
    k = K("RT_Panther_Corner")

    def draw(way):
        masonry(k, -0.12, 0.5, 0, 0.62, FIELD, (0.13, 0.24), (0.2, 0.45), 0.08, 0.045)
        k.box((-0.12, -0.155, 0.62), (0.5, 0, 0.77), BEAM, 0.012)
        k.skin(0.02, 0.5, 0.77, 2.82, 0.045, LIME, 4, 10, 0.012, way)
        k.box((-0.12, -0.115, 2.82), (0.5, 0, TOP), BEAM, 0.012)
        k.box((0.03, -0.085, 1.78), (0.5, 0, 1.91), BEAM, 0.01)
    twoways(k, draw)
    k.box((-0.25, -0.25, 0.6), (-0.04, -0.04, TOP), BEAM, 0.016)
    r, z, i = k.r, 0.0, 0
    while z < 0.6:
        a, b = (0.2, 0.0) if i % 2 else (0.0, 0.2)
        S.block(k, (-0.27, -0.27, z + 0.004), (a, b, min(0.62, z + 0.205)), 0.02, 0.007, FIELD)
        z, i = z + 0.21, i + 1
    k.done()


@kit
def RT_Panther_Door():
    def over(k):
        k.skin(-0.5, 0.5, 2.5, TOP, 0.045, LIME, 6, 4, 0.01, 2)
        k.box((-0.5, -0.115, 2.86), (0.5, 0, TOP), BEAM, 0.01)

    def b(k):
        antlers(k, (0, -0.2, 2.62), 1.15, 2)
        for s in (-1, 1):  # a porch on two posts, boots drying under it
            k.box((s * 0.78 - 0.05, -0.36, 0), (s * 0.78 + 0.05, -0.27, 2.3), BEAM, 0.01)
            for q in (0, 1):
                k.turned((s * 0.6 + 0.05 * q, -0.24 + 0.1 * q, 0), [(0.045, 0), (0.05, 0.05), (0.04, 0.1), (0.05, 0.3), (0.042, 0.3), (0.036, 0.1)], HIDE, 10)
    framed_door("RT_Panther_Door_A", BEAM, over, 0.04)
    framed_door("RT_Panther_Door_B", BEAM, over, 0.3, b)


@kit
def RT_Panther_Roof():
    def end(k, rise, board):
        k.box((-0.05, -0.04, -0.7), (0.05, 0.04, 0.45), board, 0.012)
        antlers(k, (0, -0.02, 0.32), 1.3, 5)
    roofset("Panther", 1.0, slabs((SILVER, SILVER, WOOD), 0.15, (0.08, 0.17), 0.015), BEAM, 0.5, None, end,
            gable=lambda k, x0, x1, z0, z1: (k.skin(x0, x1, z0, z1, 0.045, LIME, 6, 6, 0.012, 7), k.box((x0, -0.085, z0), (x1, 0, z0 + 0.1), BEAM, 0.01), k.box((-0.05, -0.08, z0), (0.05, 0, z1), BEAM, 0.01)))


@kit
def RT_Panther_Small():
    k = K("RT_Panther_Hang_Antlers")
    k.plate([(-0.14, -0.1, 1.62), (0.0, -0.1, 1.5), (0.14, -0.1, 1.62), (0.13, -0.1, 1.9), (-0.13, -0.1, 1.9)], 0.03, WOOD)
    antlers(k, (0, -0.12, 1.76), 0.95, 9)
    k.box((-0.07, -0.122, 1.53), (0.07, -0.116, 1.57), BRASS, 0.002)
    k.done()
    k = K("RT_Panther_Hang_Game")
    k.pole((-0.4, -0.16, 2.02), (0.4, -0.16, 2.02), 0.016, BEAM, 8)
    for x in (-0.38, 0.38):
        k.pole((x, -0.05, 2.02), (x, -0.16, 2.02), 0.016, BEAM, 8)
    for i in range(5):
        x = -0.3 + 0.15 * i
        k.tube([(x, -0.16, 2.02), (x, -0.165, 1.9)], 0.005, ROPE, 5)
        z = 1.9
        k.lump((x, -0.165, z - 0.18), (0.045, 0.04, 0.14), (HIDE, LEAF, HIDE)[i % 3], 0.2, i)
        k.lump((x, -0.17, z - 0.35), (0.024, 0.026, 0.035), HIDE, 0.1, i + 9)
        k.pole((x, -0.165, z - 0.05), (x, -0.165, z), 0.01, BONE, 5)
        for q in range(3):
            k.blade((x, -0.17, z - 0.22), (0.12 * (q - 1), -0.2, -1), 0.24, 0.03, HIDE, 0.05, 3)
    k.done()
    k = K("RT_Panther_Beside_Notice")  # the tariff
    for x in (-0.24, 0.24):
        k.box((x - 0.03, -0.3, 0), (x + 0.03, -0.24, 1.75), BEAM, 0.008)
    k.box((-0.33, -0.315, 1.0), (0.33, -0.29, 1.66), SILVER, 0.006)
    k.plate([(-0.4, -0.37, 1.7), (0.4, -0.37, 1.7), (0.4, -0.17, 1.8), (-0.4, -0.17, 1.8)], 0.02, SILVER)
    r = k.r
    for i in range(7):
        z, x = 1.57 - 0.075 * i, -0.27
        while x < 0.08:
            w = r.uniform(0.03, 0.09)
            k.box((x, -0.318, z), (x + w, -0.314, z + 0.02), DARK, 0)
            x += w + 0.02
        k.box((0.18, -0.318, z), (0.18 + r.uniform(0.04, 0.08), -0.314, z + 0.02), DARK, 0)
    k.done()
    k = K("RT_Panther_Foot_Logs")
    r = k.r
    for j in range(5):
        for i in range(6 - (j % 2)):
            x, z = -0.38 + 0.15 * i + 0.075 * (j % 2), 0.075 + 0.128 * j
            k.pole((x, -0.32 + r.uniform(-0.02, 0.02), z), (x, -0.07, z), 0.07 * r.uniform(0.85, 1.05), BARK, 9)
            k.disc((x, -0.322, z), (0, 1, 0), 0.058, 0.012, LOG, 9)
    k.done()


@kit
def RT_Panther_Rampart():
    """The park pale: cleft oak on a bank of stone, too high to jump, with a rail that leans out."""
    for i, letter in enumerate("ABC"):
        def pale(k, i=i):
            r = k.r
            for x in (-0.36, -0.215, -0.07, 0.075, 0.22, 0.365):
                h = 2.95 + r.uniform(-0.12, 0.2)
                k.box((x - 0.062, -0.09, 0.95), (x + 0.062, -0.05, h), SILVER if r.random() < 0.8 else WOOD, 0.01, ry(r.uniform(-1.2, 1.2)))
                k.plate([(x - 0.06, -0.07, h - 0.01), (x + 0.06, -0.07, h - 0.01), (x + 0.01, -0.07, h + 0.16)], 0.036, SILVER)
            for z in (1.35, 2.4):
                k.box((-0.5, -0.05, z), (0.5, 0.05, z + 0.12), BEAM, 0.01)
            if i == 1:
                k.box((-0.09, 0.0, 0.8), (0.09, 0.18, 2.95), BEAM, 0.015)
                k.pole((0, 0.1, 1.0), (0, 0.75, 0.05), 0.06, BEAM, 9)
            if i == 2:  # KEEP OUT, said with a paw print
                k.box((-0.26, -0.125, 1.72), (0.26, -0.095, 2.12), LIME, 0.008, ry(2))
                for x, z, s in ((0, 1.86, 0.075), (-0.1, 1.98, 0.035), (-0.035, 2.03, 0.036), (0.04, 2.03, 0.036), (0.105, 1.98, 0.035)):
                    k.disc((x, -0.127, z), (0, 1, 0), s, 0.006, DARK, 14)
        dry_rampart(f"RT_Panther_Rampart_{letter}", i, FIELD, 1.0, (0.14, 0.26), (0.2, 0.5), pale)
    k = K("RT_Panther_Rampart_Corner")
    pier(k, 0, 0, 0.4, 3.3)
    k.done()


def pier(k, x, y, half, high, sheet=FIELD, capping=STONE):
    """A square stone pier, all four faces laid."""
    k.box((x - half + 0.06, y - half + 0.06, 0), (x + half - 0.06, y + half - 0.06, high), sheet, 0)
    r = k.r
    z, i = 0.0, 0
    while z < high - 0.05:
        h = min(r.uniform(0.2, 0.32), high - z)
        for a in range(4):
            cut = r.uniform(-0.15, 0.3) * half
            k.place(lambda: (S.block(k, (-half, -half, z + 0.005), (cut - 0.005, -half + 0.3 * half + 0.05, z + h - 0.005), 0.018, 0.006, sheet),
                             S.block(k, (cut + 0.005, -half + 0.012, z + 0.005), (half * 0.72, -half + 0.3 * half + 0.05, z + h - 0.005), 0.018, 0.006, sheet)), 90 * a, (x, y, 0))
        z, i = z + h, i + 1
    k.box((x - half - 0.08, y - half - 0.08, high), (x + half + 0.08, y + half + 0.08, high + 0.12), capping, 0.03)


@kit
def RT_Panther_Gate():
    """The estate's own gate: stone piers, two iron leaves that have not been shut for a while, and over them the owner's stag."""
    k = K("RT_Panther_Gate")
    for s in (-1, 1):
        pier(k, s * 3.1, 0, 0.52, 3.9)
        k.lump((s * 3.1, 0, 4.4), (0.36, 0.36, 0.36), STONE, 0.04, 2 + s, 3)
        k.turned((s * 3.1, 0, 4.02), [(0.32, 0), (0.16, 0.06), (0.14, 0.12)], STONE, 18)
        for j in range(2):
            y0, y1 = 0.62 + 1.2 * j, 1.78 + 1.2 * j
            x = s * 2.55
            for z in (0.15, 1.1, 2.3):
                k.box((x - 0.022, y0, z), (x + 0.022, y1, z + 0.06), IRON, 0.006)
            for i in range(9):
                y = y0 + 0.06 + 0.13 * i
                k.pole((x, y, 0.15), (x, y, 2.55 + 0.14 * math.sin(math.pi * (i + 9 * j) / 17)), 0.014, IRON, 7)
                k.pole((x, y, 2.53 + 0.14 * math.sin(math.pi * (i + 9 * j) / 17)), (x, y, 2.75 + 0.14 * math.sin(math.pi * (i + 9 * j) / 17)), 0.024, RUST, 7, 0, 0.1)
    for s in (-1, 1):
        k.tube([(s * (2.7 - 2.5 * t), 0, 3.6 + 1.0 * math.sin(t * 1.5)) for t in [i / 10 for i in range(11)]], 0.045, IRON, 9)
        k.tube([(s * (2.7 - 2.5 * t), 0, 3.35 + 0.9 * math.sin(t * 1.5)) for t in [i / 10 for i in range(11)]], 0.03, IRON, 8)
        for i in range(1, 9):
            t = i / 9
            x = s * (2.7 - 2.5 * t)
            c = Vector((x, 0, 3.475 + 0.95 * math.sin(t * 1.5)))
            k.tube([c + Vector((math.cos(q) * 0.09, 0, math.sin(q) * 0.09)) for q in [TAU * j / 12 for j in range(13)]], 0.012, RUST, 6)
    k.lump((0, 0, 4.72), (0.16, 0.24, 0.3), IRON, 0.05, 4, 3)
    k.lump((0, -0.26, 4.6), (0.09, 0.2, 0.1), IRON, 0.05, 6, 3)
    antlers(k, (0, 0.0, 4.95), 2.2, 11)
    k.box((-0.9, -0.05, 4.0), (0.9, 0.0, 4.34), LIME, 0.012)
    D.surround(k, -0.9, 0.9, 4.0, 4.34, 0.045, 0.0, 0.08, BEAM)
    r, x = k.r, -0.78
    while x < 0.7:  # his name; rain has had most of it
        w = r.uniform(0.05, 0.14)
        k.box((x, -0.056, 4.1), (x + w, -0.05, 4.24), DARK, 0.002)
        x += w + 0.05
    k.done()


@kit
def TW_HighSeat():
    """Two metres square, a floor at 3.4 m like every town's lookout: a keeper's high seat, a hut on legs."""
    k = K("TW_HighSeat")
    for x in (-0.85, 0.85):
        for y in (-0.85, 0.85):
            k.pole((x * 1.12, y * 1.12, 0), (x * 0.96, y * 0.96, 5.35), 0.09, BARK, 11, 0.012)
        k.pole((x * 1.08, -0.92, 0.5), (x, 0.9, 2.9), 0.055, BARK, 8)
        k.pole((x * 1.08, 0.92, 0.5), (x, -0.9, 2.9), 0.055, BARK, 8)
    k.pole((-0.95, 0.94, 0.5), (0.9, 0.9, 2.9), 0.055, BARK, 8)
    for i in range(9):
        k.box((-1.0 + 0.222 * i + 0.004, -1.0, 3.36), (-1.0 + 0.222 * (i + 1) - 0.004, 1.0, 3.42), (SILVER, WOOD)[i % 2], 0.008)
    r = k.r
    for a in range(4):
        def side(a=a):
            for i in range(11):
                x = -0.95 + 0.173 * i
                if a == 0 and abs(x + 0.08) < 0.3:
                    continue
                k.box((x, -0.99, 3.42), (x + 0.168, -0.955, 4.25 + r.uniform(-0.03, 0.03)), SILVER, 0.007)
            k.box((-0.98, -1.03, 4.2), (0.98 if a else -0.36, -0.93, 4.3), BEAM, 0.01)
            if a == 0:
                k.box((0.26, -1.03, 4.2), (0.98, -0.93, 4.3), BEAM, 0.01)
        k.place(side, 90 * a)
    for x in (-0.2, 0.2):
        k.pole((x, -1.62, 0), (x, -1.02, 3.95), 0.04, BARK, 8)
    for i in range(11):
        t = (i + 0.6) / 12
        k.pole((-0.25, -1.62 + 0.6 * t, 3.95 * t), (0.25, -1.62 + 0.6 * t, 3.95 * t), 0.026, LOG, 7)
    lay = slabs((SILVER, SILVER, WOOD), 0.17, (0.09, 0.18), 0.015)
    for turn in (0, 180):
        k.place(lambda: k.place(lambda: lay(k, -1.3, 1.3, 0.0, 1.3, 0.75, 3 + turn), 0, (0, -1.3, 5.25)), turn)
    for s in (-1, 1):
        k.plate([(s * 1.02, -1.0, 5.4), (s * 1.02, 1.0, 5.4), (s * 1.02, 0, 6.2)], 0.04, SILVER)
    k.box((-1.35, -0.1, 6.24), (1.35, 0.1, 6.31), BEAM, 0.02)
    k.box((-0.7, 0.3, 3.8), (0.7, 0.7, 3.86), WOOD, 0.01)
    antlers(k, (0, -1.05, 5.0), 1.0, 21)
    k.done()


@kit
def TW_NoticeBoard():
    """Where the fines are posted: who, what, when, how much."""
    k = K("TW_NoticeBoard")
    for x in (-0.95, 0.95):
        k.box((x - 0.075, -0.075, 0), (x + 0.075, 0.075, 2.25), BEAM, 0.014)
        k.pole((x, 0.06, 0.9), (x, 0.46, 0.02), 0.045, BEAM, 8)
    boards(k, -0.88, 0.88, 0.75, 1.95, (SILVER,), 0.16, 0.04, False)
    D.surround(k, -0.88, 0.88, 0.75, 1.95, 0.06, -0.03, 0.1, BEAM)
    lay = slabs((SILVER, WOOD), 0.14, (0.09, 0.17), 0.013)
    for turn in (0, 180):
        k.place(lambda: k.place(lambda: lay(k, -1.15, 1.15, 0.0, 0.4, 0.7, turn), 0, (0, -0.4, 2.15)), turn)
    r = k.r
    for i in range(22):
        x, z, w, h = -0.76 + 0.148 * (i % 11), 1.62 - 0.52 * (i // 11), r.uniform(0.09, 0.135), r.uniform(0.18, 0.4)
        z -= r.uniform(0, 0.08)
        t = r.uniform(-4, 4)
        k.box((x - w / 2, -0.083, z - h / 2), (x + w / 2, -0.079, z + h / 2), LINEN, 0, ry(t))
        for q in range(int(h / 0.035) - 1):
            zz = z + h / 2 - 0.03 - 0.033 * q
            k.box((x - w * 0.38, -0.085, zz - 0.006), (x - w * 0.38 + w * r.uniform(0.35, 0.76), -0.083, zz + 0.004), DARK, 0)
        k.disc((x, -0.086, z + h / 2 - 0.012), (0, 1, 0), 0.008, 0.008, RUST, 7)
    ground(k, 170, FIELD)
    k.done()


# ---- the Overland Post (wolves): long boarded houses under turf, bells, boxes, bags ----
def post_wall(name, shift, extra=None, hole=None):
    k = K(name, shift)
    masonry(k, -0.5, 0.5, 0, 0.5, FIELD, (0.12, 0.24), (0.2, 0.45), 0.075, 0.045)
    k.box((-0.5, -0.13, 0.5), (0.5, 0, 0.6), BEAM, 0.01)
    for a in around(hole, z0=0.6) if hole else ((-0.5, 0.5, 0.6, TOP),):
        boards(k, *a, (SILVER, SILVER, WOOD), 0.2)
    for x in ((-0.3, -0.1, 0.1, 0.3) if not hole else ()):  # battens over the joints
        k.box((x - 0.022, -0.095, 0.62), (x + 0.022, -0.06, 2.8), WOOD, 0.006)
    k.box((-0.5, -0.115, 2.8), (0.5, 0, 2.93), BEAM, 0.01)
    ground(k, shift + 190, FIELD)
    if extra:
        extra(k)
    k.done()


def letter_box(k, x, z, s=1.0, sheet=IRON):
    k.box((x - 0.12 * s, -0.24, z), (x + 0.12 * s, -0.07, z + 0.3 * s), sheet, 0.012)
    k.plate([(x - 0.14 * s, -0.27, z + 0.3 * s), (x + 0.14 * s, -0.27, z + 0.3 * s), (x + 0.14 * s, -0.06, z + 0.36 * s), (x - 0.14 * s, -0.06, z + 0.36 * s)], 0.012, sheet)
    k.box((x - 0.08 * s, -0.246, z + 0.22 * s), (x + 0.08 * s, -0.239, z + 0.24 * s), RUBBER, 0)
    k.box((x - 0.085 * s, -0.25, z + 0.245 * s), (x + 0.085 * s, -0.239, z + 0.26 * s), BRASS, 0.003)
    k.disc((x + 0.06 * s, -0.244, z + 0.1 * s), (0, 1, 0), 0.014 * s, 0.01, BRASS, 10)


@kit
def RT_Wolf_Wall():
    def d(k):  # a hatch where one hands things in
        k.box((-0.28, -0.1, 1.05), (0.28, -0.06, 1.62), BEAM, 0.01)
        k.box((-0.34, -0.33, 0.98), (0.34, -0.05, 1.04), WOOD, 0.01)
        for s in (-1, 1):
            k.box((s * 0.14 - 0.125, -0.12, 1.08), (s * 0.14 + 0.125, -0.095, 1.6), PAINT_BLUE, 0.008)
            k.disc((s * 0.04, -0.13, 1.32), (0, 1, 0), 0.014, 0.02, BRASS, 9)
            k.box((s * 0.27 - 0.02, -0.29, 0.72), (s * 0.27 + 0.02, -0.1, 0.98), WOOD, 0.006)
    for i, (letter, extra) in enumerate((("A", None), ("B", lambda k: letter_box(k, 0.0, 1.15)), ("C", None), ("D", d))):
        post_wall(f"RT_Wolf_Wall_{letter}", i, extra)
    post_wall("RT_Wolf_Wall_W", 4, lambda k: window(k, -0.31, 0.31, 1.25, 1.95, BEAM, WOOD, 3, 2, WOOD, SILVER, PAINT_BLUE, 74), (-0.31, 0.31, 1.25, 1.95))


@kit
def RT_Wolf_Corner():
    k = K("RT_Wolf_Corner")

    def draw(way):
        masonry(k, -0.12, 0.5, 0, 0.5, FIELD, (0.12, 0.24), (0.2, 0.45), 0.075, 0.045)
        k.box((-0.12, -0.13, 0.5), (0.5, 0, 0.6), BEAM, 0.01)
        boards(k, -0.1, 0.5, 0.6, TOP, (SILVER, SILVER, WOOD), 0.2)
        k.box((-0.12, -0.115, 2.8), (0.5, 0, 2.93), BEAM, 0.01)
    twoways(k, draw)
    k.pole((-0.15, -0.15, 0.0), (-0.15, -0.15, TOP), 0.1, BARK, 13, 0.006)
    k.done()


@kit
def RT_Wolf_Door():
    def over(k):
        boards(k, -0.5, 0.5, 2.5, TOP, (SILVER, WOOD), 0.2)

    def a(k):
        letter_box(k, 0.72, 1.05, 0.9)
        number(k, (0, -0.19, 2.41), 27, 0.1)

    def b(k):
        a(k)
        k.plate([(-0.95, -0.95, 2.52), (0.95, -0.95, 2.52), (0.95, -0.05, 2.84), (-0.95, -0.05, 2.84)], 0.05, SILVER)
        for s in (-1, 1):
            k.pole((s * 0.85, -0.34, 0), (s * 0.85, -0.34, 2.72), 0.06, BARK, 10, 0.01)
            k.pole((s * 0.85, -0.34, 2.1), (s * 0.4, -0.34, 2.66), 0.035, BARK, 8)
        bell(k, (-0.62, -0.62, 2.12), 0.9)
    framed_door("RT_Wolf_Door_A", BEAM, over, 0.05, a)
    framed_door("RT_Wolf_Door_B", BEAM, over, 0.2, b)


def bell(k, at, s=1.0):
    """A cast bell on its strap, its rope and clapper. `at`: its mouth."""
    a = Vector(at)
    k.turned(a, [(0.17 * s, 0), (0.175 * s, 0.012 * s), (0.14 * s, 0.05 * s), (0.105 * s, 0.13 * s), (0.092 * s, 0.22 * s), (0.075 * s, 0.27 * s), (0.02 * s, 0.29 * s)], BRASS, 24)
    k.disc(a + Vector((0, 0, 0.004)), (0, 0, 1), 0.155 * s, 0.01, RUBBER, 20)
    k.disc(a + Vector((0, 0, 0.17 * s)), (0, 0, 1), 0.103 * s, 0.012, BRASS, 22)
    k.pole(a + Vector((0, 0, 0.28 * s)), a + Vector((0, 0, 0.37 * s)), 0.022 * s, RUST, 8)
    k.pole(a + Vector((0, 0, 0.1 * s)), a - Vector((0, 0, 0.035 * s)), 0.01 * s, RUST, 6)
    k.lump(a - Vector((0, 0, 0.035 * s)), (0.03 * s, 0.03 * s, 0.035 * s), RUST, 0.03, 1)
    k.tube([a - Vector((0, 0, 0.06 * s)), a + Vector((0.01, 0, -0.3 * s)), a + Vector((0, 0.01, -0.62 * s))], 0.009, ROPE, 6)


@kit
def RT_Wolf_Roof():
    def crest(k, rise, board):
        turf(k, -0.5, 0.5, 0.0, 0.02, rise, 9)
        k.grid(lambda i, j: Vector((-0.5 + i / 9, math.cos(math.pi * j / 8) * 0.26, 0.10 - 0.26 * rise * abs(math.cos(math.pi * j / 8)) + 0.09 * math.sin(math.pi * j / 8) + (0.02 * noise.noise(Vector((i * 0.9, j, 1))) if 0 < i < 9 else 0))), 9, 8, "TN_Turf")
        for s in (-1, 1):
            k.pole((-0.5, s * 0.3, 0.17 - 0.3 * rise), (0.5, s * 0.3, 0.17 - 0.3 * rise), 0.03, BARK, 8)
            for x in (-0.3, 0.2):
                k.tie((x, s * 0.3, 0.17 - 0.3 * rise), (1, 0, 0), 0.032, 2)
        for i in range(7):
            D.tuft(k, (-0.42 + 0.14 * i, 0.02 * (-1) ** i, 0.17), 8, 0.22, i + 70)

    def end(k, rise, board):
        for s in (-1, 1):
            k.box((-0.05, -0.03, -0.45), (0.05, 0.03, 0.62), board, 0.012, ry(s * 45), (0, 0, 0.05))
        bell(k, (0, -0.24, 0.02), 0.55)
    roofset("Wolf", 0.7, turf, BARK, 0.46, crest, end, lambda k, x0, x1, y, z: (k.pole((x0, y + 0.02, z + 0.02), (x1, y + 0.02, z + 0.02), 0.075, BARK, 10, 0.006), [k.blade((x0 + 0.09 * i + 0.04, y, z + 0.1), (0.05, -0.6, 0.2), 0.2, 0.02, LEAF, 1.6, 4) for i in range(11)]))


@kit
def RT_Wolf_Small():
    k = K("RT_Wolf_Hang_Bags")
    k.box((-0.42, -0.12, 1.98), (0.42, -0.07, 2.08), WOOD, 0.008)
    for i, x in enumerate((-0.27, 0.02, 0.29)):
        k.pole((x, -0.1, 2.03), (x, -0.17, 2.05), 0.014, BEAM, 7)
        k.tube([(x - 0.09, -0.17, 1.62), (x - 0.02, -0.17, 2.02), (x + 0.02, -0.17, 2.02), (x + 0.09, -0.17, 1.62)], 0.012, HIDE, 6)
        k.box((x - 0.11, -0.22, 1.34), (x + 0.11, -0.1, 1.64), (NAVY, HIDE, CLOTH)[i], 0.035)
        k.box((x - 0.115, -0.235, 1.48), (x + 0.115, -0.215, 1.655), (HIDE, HIDE, NAVY)[i], 0.012)
        k.box((x - 0.018, -0.247, 1.45), (x + 0.018, -0.23, 1.52), BRASS, 0.004)
    k.done()
    k = K("RT_Wolf_Hang_Boxes")
    for i in range(6):
        letter_box(k, -0.28 + 0.28 * (i % 3), 1.62 - 0.42 * (i // 3), 0.95, (IRON, PAINT_BLUE, ZINC, PAINT_BLUE, IRON, PAINT_RED)[i])
    k.done()
    k = K("RT_Wolf_Hang_Bell")
    k.box((-0.05, -0.1, 1.9), (0.05, -0.05, 2.35), BEAM, 0.008)
    k.tube([(0, -0.08, 2.3), (0, -0.25, 2.3), (0, -0.25, 2.24)], 0.014, RUST, 7)
    bell(k, (0, -0.24, 1.93), 0.75)
    k.done()
    k = K("RT_Wolf_Foot_Sacks")
    for i, (x, h, c) in enumerate(((-0.26, 0.42, CLOTH), (0.04, 0.5, NAVY), (0.3, 0.36, CLOTH))):
        D.sack(k, (x, -0.2, 0), (0.16, 0.13, h), c, i + 3)
        k.box((x - 0.05, -0.335, h * 0.45), (x + 0.05, -0.325, h * 0.45 + 0.07), LINEN, 0.002, ry(6 * (i - 1)))
    k.done()
    k = K("RT_Wolf_Foot_Parcels")
    r = k.r
    for i, (x, z, w, h) in enumerate(((-0.24, 0, 0.36, 0.26), (0.16, 0, 0.3, 0.2), (0.12, 0.2, 0.26, 0.15), (-0.22, 0.26, 0.26, 0.17), (-0.2, 0.43, 0.18, 0.1))):
        k.box((x - w / 2, -0.32, z), (x + w / 2, -0.1, z + h), (CLOTH, WOOD, LINEN)[i % 3], 0.012, rz(r.uniform(-6, 6)))
        k.tube([(x, -0.325, z), (x, -0.33, z + h / 2), (x, -0.325, z + h + 0.004), (x, -0.1, z + h + 0.004)], 0.006, ROPE, 5)
        k.tube([(x - w / 2, -0.328, z + h / 2), (x, -0.332, z + h / 2), (x + w / 2, -0.328, z + h / 2)], 0.006, ROPE, 5)
    k.done()
    k = K("RT_Wolf_Crown_Bell")
    for x in (-0.36, 0.36):
        for y in (-0.36, 0.36):
            k.box((x - 0.05, y - 0.05, -1.4), (x + 0.05, y + 0.05, 1.55), BEAM, 0.01)
    k.box((-0.48, -0.48, 0.3), (0.48, 0.48, 0.38), SILVER, 0.012)
    for s in (-1, 1):
        k.box((-0.46, s * 0.36 - 0.03, 1.45), (0.46, s * 0.36 + 0.03, 1.57), BEAM, 0.01)
        k.box((-0.42, s * 0.36 - 0.02, 0.6), (0.42, s * 0.36 + 0.02, 0.7), BEAM, 0.008)
    k.pole((-0.42, 0, 1.4), (0.42, 0, 1.4), 0.035, IRON, 9)
    bell(k, (0, 0, 0.78), 1.6)
    lay = slabs((SILVER, WOOD), 0.15, (0.09, 0.17), 0.014)
    for turn in (0, 180):
        k.place(lambda: k.place(lambda: lay(k, -0.62, 0.62, 0.0, 0.6, 0.8, turn), 0, (0, -0.6, 1.5)), turn)
    k.box((-0.64, -0.06, 2.0), (0.64, 0.06, 2.05), BEAM, 0.012)
    k.done()


@kit
def RT_Wolf_Gate():
    """Where the teams come in: a turfed lych-gate, a big bell, the board of who is out and who is late."""
    k = K("RT_Wolf_Gate")
    for s in (-1, 1):
        for y in (-0.9, 0.9):
            k.pole((s * 2.95, y, 0), (s * 2.9, y, 3.5), 0.17, BARK, 14, 0.012)
            S.block(k, (s * 2.95 - 0.28, y - 0.28, 0), (s * 2.95 + 0.28, y + 0.28, 0.34), 0.04, 0.012, FIELD)
            k.pole((s * 2.92, y, 2.5), (s * 2.0, y, 3.5), 0.08, BARK, 9)
        k.box((s * 2.95 - 0.09, -1.0, 1.0), (s * 2.95 + 0.09, 1.0, 1.12), BEAM, 0.012)
        for i in range(8):
            k.box((s * 2.95 - 0.03, -0.72 + 0.18 * i, 0.4), (s * 2.95 + 0.03, -0.55 + 0.18 * i, 1.6), SILVER, 0.008)
    for y in (-0.9, 0.9):
        k.pole((-3.4, y, 3.6), (3.4, y, 3.62), 0.16, BARK, 14, 0.02)
    for turn in (0, 180):
        def slope():
            for i in range(7):
                k.place(lambda: turf(k, -0.5, 0.5, 0.0, 1.5, 0.75, i + turn), 0, (-3.0 + i, -1.5, 3.3))
            k.pole((-3.5, -1.5, 3.32), (3.5, -1.5, 3.32), 0.08, BARK, 11, 0.01)
        k.place(slope, turn)
    k.pole((-3.55, 0, 4.52), (3.55, 0, 4.52), 0.1, BARK, 12, 0.01)
    for s in (-1, 1):
        k.plate([(s * 3.4, -1.3, 3.5), (s * 3.4, 1.3, 3.5), (s * 3.4, 0, 4.42)], 0.05, SILVER)
    k.pole((0, -0.9, 3.5), (0, 0.9, 3.5), 0.09, BEAM, 10)
    bell(k, (0, 0, 2.86), 1.7)
    k.box((-2.4, -1.02, 2.92), (-0.7, -0.96, 3.44), BEAM, 0.012)
    for i in range(20):
        x, z = -2.28 + 0.165 * (i % 10), 3.24 - 0.2 * (i // 10)
        k.box((x, -1.03, z), (x + 0.13, -1.02, z + 0.12), (LINEN, PAINT_CREAM, PAINT_BLUE)[(i * 7) % 3] if (i * 3) % 7 else DARK, 0.002, ry(k.r.uniform(-3, 3)))
    for x in (3.0, -3.0):
        k.place(lambda: letter_box(k, 0, 1.2, 1.6, PAINT_BLUE), 0, (x, -1.0, 0))
    k.done()


@kit
def TW_Milestone():
    k = K("TW_Milestone")
    pts = [(-0.27, 0.0), (-0.26, 0.78), (-0.2, 0.95), (-0.08, 1.05), (0.08, 1.05), (0.2, 0.95), (0.26, 0.78), (0.27, 0.0)]
    S.block(k, (-0.4, -0.27, 0), (0.4, 0.27, 0.13), 0.03, 0.012, FIELD)
    k.plate([(x, 0, z) for x, z in reversed(pts)], 0.2, STONE)
    for (a, b), (c, d) in zip(pts[:-1], pts[1:]):
        k.tube([(a, -0.1, b), (c, -0.1, d)], 0.012, STONE, 6)
    number(k, (0, -0.1, 0.74), 214, 0.15)
    r = k.r
    for j in range(3):
        x = -0.16
        while x < 0.12:
            w = r.uniform(0.04, 0.09)
            k.box((x, -0.106, 0.52 - 0.075 * j), (x + w, -0.099, 0.555 - 0.075 * j), DARK, 0)
            x += w + 0.02
    for q in (-1, 1):  # the boots of somebody who got this far
        k.turned((0.42 + 0.07 * q, -0.2, 0.0), [(0.05, 0), (0.055, 0.06), (0.042, 0.11), (0.055, 0.34), (0.047, 0.34), (0.036, 0.12)], HIDE, 10)
    for i in range(5):
        D.tuft(k, (r.uniform(-0.4, 0.4), r.choice((-0.3, 0.3)), 0), 9, 0.25, i)
    k.done()


@kit
def TW_PostStand():
    """The sorting frame: twenty-four holes, a roof over it, tomorrow's bags hung ready."""
    k = K("TW_PostStand")
    for x in (-0.95, 0.95):
        for y in (-0.3, 0.3):
            k.box((x - 0.045, y - 0.045, 0), (x + 0.045, y + 0.045, 2.2), BEAM, 0.01)
    k.box((-0.95, 0.2, 0.8), (0.95, 0.26, 2.0), WOOD, 0.006)
    r = k.r
    for j in range(5):
        k.box((-0.93, -0.18, 0.8 + 0.3 * j - 0.012), (0.93, 0.22, 0.8 + 0.3 * j + 0.012), WOOD, 0.004)
    for i in range(7):
        x = -0.93 + 0.31 * i
        k.box((x - 0.012, -0.18, 0.8), (x + 0.012, 0.22, 2.0), WOOD, 0.004)
    for i in range(24):
        x, z = -0.93 + 0.31 * (i % 6) + 0.02, 0.815 + 0.3 * (i // 6)
        for q in range(r.randrange(0, 7)):
            k.box((x + 0.03 + r.uniform(0, 0.03), -0.14 + r.uniform(-0.03, 0.03), z + 0.018 * q), (x + 0.24, 0.15, z + 0.018 * q + 0.014), (LINEN, CLOTH, PAINT_CREAM)[(i + q) % 3], 0.002)
        k.box((x + 0.1, -0.186, z - 0.022), (x + 0.19, -0.178, z + 0.012), BRASS, 0.002)
    k.box((-1.0, -0.42, 0.72), (1.0, 0.3, 0.77), WOOD, 0.01)
    lay = slabs((SILVER, SILVER, WOOD), 0.15, (0.09, 0.17), 0.014)
    k.place(lambda: lay(k, -1.15, 1.15, 0, 1.0, 0.35, 4), 0, (0, -0.55, 2.1))
    for i in range(4):
        D.sack(k, (-0.7 + 0.45 * i, -0.02, 0), (0.18, 0.16, 0.5), (NAVY, CLOTH)[i % 2], i)
    k.done()


# ---- the Sixpenny Fair (foxes): showmen's boards, tent cloth, wheels ----
PAINTS = {"Red": (PAINT_RED, PAINT_CREAM), "Blue": (PAINT_BLUE, PAINT_CREAM), "Cream": (PAINT_CREAM, PAINT_RED)}


def scallops(k, x0, x1, z, y, sheets, n=8, deep=0.09):
    """A cut-out fringe: every showman's fascia has one."""
    w = (x1 - x0) / n
    for i in range(n):
        c = x0 + w * (i + 0.5)
        k.plate([(c - w * 0.48, y, z), *[(c + w * 0.48 * math.cos(math.pi + math.pi * j / 6), y, z - deep * math.sin(math.pi * j / 6)) for j in range(1, 6)], (c + w * 0.48, y, z)], 0.014, sheets[i % len(sheets)])


def show_wall(name, shift, colour, extra=None, hole=None):
    paint, trim = PAINTS[colour]
    k = K(name, shift)
    k.box((-0.5, -0.09, 0), (0.5, 0, 0.2), BEAM, 0.01)
    for a in around(hole, z0=0.2) if hole else ((-0.5, 0.5, 0.2, TOP),):
        boards(k, *a, (paint, paint, paint, SILVER), 0.14)
    if not hole:
        for z0, z1 in ((0.34, 1.12), (1.3, 2.42)):
            D.surround(k, -0.36, 0.36, z0 + 0.05, z1 - 0.05, 0.045, 0.05, 0.1, trim, 0.012)
        k.lump((0, -0.085, 1.86), (0.13, 0.03, 0.13), trim, 0.02, 1)
        for i in range(8):
            t = TAU * i / 8
            k.lump((math.cos(t) * 0.19, -0.08, 1.86 + math.sin(t) * 0.19), (0.05, 0.02, 0.05), (trim, FADED)[i % 2], 0.03, i, 1)
    for z in (0.22, 1.2, 2.5):
        k.box((-0.5, -0.1, z), (0.5, -0.03, z + 0.055), trim, 0.012)
    k.box((-0.5, -0.17, 2.72), (0.5, 0, 2.8), trim, 0.014)
    scallops(k, -0.5, 0.5, 2.74, -0.16, (paint, trim))
    ground(k, shift + 230, STONE)
    if extra:
        extra(k)
    k.done()


def cart_wheel(k, at, rad, way=(0, 1, 0), sheet=PAINT_RED, spokes=12):
    c, w = Vector(at), Vector(way).normalized()
    side = w.orthogonal().normalized()
    up = w.cross(side)

    def p(t, q, d=0.0):
        return c + (side * math.cos(t) + up * math.sin(t)) * q + w * d
    k.tube([p(TAU * i / 30, rad * 0.94) for i in range(31)], rad * 0.07, sheet, 8)
    for d in (-0.02, 0.02):
        k.tube([p(TAU * i / 30, rad, d) for i in range(31)], 0.017, IRON, 6)
    for i in range(spokes):
        t = TAU * (i + 0.5) / spokes
        k.pole(p(t, rad * 0.12), p(t, rad * 0.9), rad * 0.04, sheet, 7, 0, 0.75)
    k.disc(c, w, rad * 0.17, 0.16, sheet, 16)
    k.disc(c + w * 0.085, w, rad * 0.1, 0.03, BRASS, 14)
    k.disc(c - w * 0.085, w, rad * 0.1, 0.03, BRASS, 14)


@kit
def RT_Fox_Wall():
    n = 0
    for colour in ("Red", "Blue", "Cream"):
        show_wall(f"RT_Fox_Wall{colour}_A", n, colour)
        paint, trim = PAINTS[colour]

        def poster(k, trim=trim):
            for i, (x, z, w, h, c) in enumerate(((-0.17, 1.62, 0.3, 0.5, LINEN), (0.17, 1.75, 0.28, 0.42, PAINT_CREAM), (0.1, 0.72, 0.36, 0.4, LINEN))):
                k.box((x - w / 2, -0.106, z - h / 2), (x + w / 2, -0.1, z + h / 2), c, 0, ry(3 - 3 * i))
                k.disc((x, -0.108, z + h * 0.1), (0, 1, 0), w * 0.28, 0.004, (FADED, TARP, FADED)[i], 16)
                for q in range(3):
                    k.box((x - w * 0.36, -0.109, z - h * (0.22 + 0.09 * q)), (x + w * (0.34 - 0.15 * (q % 2)), -0.106, z - h * (0.18 + 0.09 * q)), DARK, 0)
        show_wall(f"RT_Fox_Wall{colour}_B", n + 1, colour, poster)

        def w(k, paint=paint, trim=trim):
            window(k, -0.28, 0.28, 1.22, 1.96, trim, trim, 2, 2, trim, None, paint, 78)
            scallops(k, -0.36, 0.36, 2.12, -0.14, (paint, trim), 6, 0.07)
        show_wall(f"RT_Fox_Wall{colour}_W", n + 2, colour, w, (-0.28, 0.28, 1.22, 1.96))
        n += 3


@kit
def RT_Fox_Corner():
    for colour, (paint, trim) in PAINTS.items():
        k = K(f"RT_Fox_Corner_{colour}")

        def draw(way):
            k.box((-0.08, -0.09, 0), (0.5, 0, 0.2), BEAM, 0.01)
            boards(k, -0.08, 0.5, 0.2, TOP, (paint, paint, SILVER), 0.14)
            for z in (0.22, 1.2, 2.5):
                k.box((-0.08, -0.1, z), (0.5, -0.03, z + 0.055), trim, 0.012)
            k.box((-0.08, -0.17, 2.72), (0.5, 0, 2.8), trim, 0.014)
            scallops(k, 0.0, 0.5, 2.74, -0.16, (paint, trim), 4)
        twoways(k, draw)
        c = -0.17
        k.turned((c, c, 0), [(0.1, 0), (0.1, 0.24), (0.075, 0.28), (0.085, 0.36), (0.06, 0.44), (0.055, 1.1), (0.08, 1.18), (0.055, 1.26), (0.05, 2.3), (0.08, 2.4), (0.06, 2.48), (0.1, 2.6), (0.1, TOP)], trim, 16)
        for i in range(16):  # a ribbon carved round it
            t = i * 0.7
            k.lump((c + math.cos(t) * 0.055, c + math.sin(t) * 0.055, 1.3 + 0.06 * i), (0.022, 0.022, 0.04), paint, 0.02, i, 1)
        k.done()


@kit
def RT_Fox_Door():
    def over(k):
        boards(k, -0.5, 0.5, 2.5, TOP, (PAINT_CREAM,), 0.14)
        scallops(k, -0.56, 0.56, 2.32, -0.2, (PAINT_RED, PAINT_CREAM), 9)

    def steps(k):
        for i in range(2):
            k.box((-0.38, -0.36 + 0.13 * i, 0.055 + 0.11 * i), (0.38, -0.04, 0.09 + 0.11 * i), WOOD, 0.008)

    def b(k):
        k.box((-0.72, -0.24, 2.52), (0.72, -0.19, 3.0), PAINT_RED, 0.03)
        D.surround(k, -0.68, 0.68, 2.56, 2.96, 0.04, 0.2, 0.27, PAINT_CREAM)
        for i in range(17):
            k.lump((-0.66 + 0.0825 * i, -0.27, 2.985), (0.017, 0.017, 0.02), RUBBER if (i * 5) % 7 == 0 else LINEN, 0, i, 1)
        r, x = k.r, -0.56
        while x < 0.5:
            w = r.uniform(0.06, 0.13)
            k.box((x, -0.255, 2.68), (x + w, -0.245, 2.86), PAINT_CREAM, 0.004)
            x += w + 0.03
        for s in (-1, 1):
            cart_wheel(k, (s * 0.78, -0.2, 0.42), 0.42, (0, 1, 0.15))
    framed_door("RT_Fox_Door_A", PAINT_CREAM, over, 0.02, steps)
    framed_door("RT_Fox_Door_B", PAINT_CREAM, over, 0.06, b)


@kit
def RT_Fox_Roof():
    def edge(k, x0, x1, y, z):
        scallops(k, x0, x1, z + 0.06, y - 0.005, (FADED, LINEN), 6, 0.17)
        k.tube([(x0, y, z + 0.05), (0, y - 0.004, z + 0.042), (x1, y, z + 0.05)], 0.013, ROPE, 6)

    def end(k, rise, board):
        k.pole((0, 0, -0.5), (0, 0, 1.15), 0.035, WOOD, 9, 0, 0.7)
        k.lump((0, 0, 1.17), (0.05, 0.05, 0.05), BRASS, 0, 1)
        D.rag(k, 0.03, 0.55, 0.78, 1.1, 0.0, FADED, 4, 2, 0.08, 0, nz=10)

    def ridge(k, rise, board):
        k.pole((-0.5, 0, 0.05), (0.5, 0, 0.05), 0.04, WOOD, 9)
        for i in range(6):
            x = -0.42 + 0.168 * i
            k.tube([(x, -0.12, 0.04 - 0.12 * rise + 0.03), (x + 0.03, 0, 0.11), (x + 0.06, 0.12, 0.04 - 0.12 * rise + 0.03)], 0.009, ROPE, 5)
    roofset("Fox", 0.8, canvas(FADED, LINEN), PAINT_CREAM, 0.46, ridge, end, edge, WOOD, gable=fill_with(boards, (PAINT_CREAM, SILVER), 0.14))
    roofset("FoxTeal", 0.8, canvas(TARP, LINEN), PAINT_CREAM, 0.46, ridge, end, edge, WOOD, gable=fill_with(boards, (PAINT_CREAM, SILVER), 0.14))


@kit
def RT_Fox_Small():
    k = K("RT_Fox_Hang_Masks")
    for i, (x, z) in enumerate(((-0.29, 1.8), (0.0, 1.95), (0.29, 1.78), (-0.15, 1.45), (0.16, 1.42))):
        k.lump((x, -0.12, z), (0.085, 0.05, 0.11), (PAINT_CREAM, PAINT_RED, LINEN, PAINT_BLUE, PAINT_CREAM)[i], 0.06, i)
        for s in (-1, 1):
            k.disc((x + s * 0.033, -0.163, z + 0.02), (s * 0.3, -1, 0.1), 0.014, 0.012, RUBBER, 9)
            if i % 2 == 0:
                k.pole((x + s * 0.05, -0.12, z + 0.08), (x + s * 0.075, -0.12, z + 0.17), 0.025, (PAINT_RED, LINEN, PAINT_BLUE)[i // 2], 7, 0, 0.1)
        k.lump((x, -0.175, z - 0.015), (0.016, 0.02, 0.022), FADED, 0, i, 1)
        k.box((x - 0.03, -0.17, z - 0.06), (x + 0.03, -0.155, z - 0.05), RUBBER, 0.002)
    k.done()
    k = K("RT_Fox_Hang_Prizes")
    for x in (-0.4, 0.4):
        k.box((x - 0.02, -0.26, 1.0), (x + 0.02, -0.05, 1.98), PAINT_CREAM, 0.006)
    for j in range(3):
        k.box((-0.42, -0.27, 1.0 + 0.32 * j), (0.42, -0.05, 1.025 + 0.32 * j), WOOD, 0.005)
        for i in range(6):
            x, z = -0.33 + 0.132 * i, 1.025 + 0.32 * j
            if (i + j) % 3 == 0:
                D.bottle(k, (x, -0.16, z), 0.75, (CLAY, BRASS)[j % 2])
            elif (i + j) % 3 == 1:
                k.turned((x, -0.16, z), [(0.03, 0), (0.045, 0.05), (0.035, 0.1), (0.05, 0.13)], (CLAY, PAINT_BLUE)[i % 2], 11)
            else:
                k.lump((x, -0.16, z + 0.05), (0.045, 0.04, 0.05), (CLOTH, FADED)[i % 2], 0.12, i)
                k.lump((x, -0.17, z + 0.115), (0.03, 0.03, 0.03), (CLOTH, FADED)[i % 2], 0.08, i)
    scallops(k, -0.44, 0.44, 2.04, -0.27, (PAINT_RED, PAINT_CREAM), 7, 0.07)
    k.done()
    k = K("RT_Fox_Foot_Wheel")
    cart_wheel(k, (-0.08, -0.2, 0.42), 0.41, (0.05, 1, 0.2))
    k.box((0.24, -0.3, 0), (0.44, -0.1, 0.16), WOOD, 0.01, rz(8))
    k.done()
    k = K("RT_Fox_Foot_Trunk")
    k.box((-0.38, -0.34, 0), (0.3, -0.06, 0.3), HIDE, 0.015)
    k.grid(lambda i, j: Vector((-0.38 + 0.68 * j / 4, -0.2 + math.cos(math.pi * i / 8) * 0.14, 0.3 + math.sin(math.pi * i / 8) * 0.1)), 8, 4, HIDE)
    for x in (-0.36, -0.14, 0.08, 0.28):
        k.tube([(x, -0.345, 0), (x, -0.345, 0.3), *[(x, -0.2 - math.cos(math.pi * i / 8) * 0.145, 0.3 + math.sin(math.pi * i / 8) * 0.105) for i in range(9)]], 0.012, BRASS, 6)
    k.box((-0.1, -0.36, 0.24), (0.02, -0.34, 0.34), BRASS, 0.006)
    k.turned((0.4, -0.2, 0), [(0.07, 0), (0.075, 0.2), (0.12, 0.21), (0.12, 0.225), (0.07, 0.23)], RUBBER, 16)
    k.done()
    k = K("RT_Fox_Awn_Stall")
    lay = canvas(FADED, LINEN)
    k.place(lambda: lay(k, -0.5, 0.5, 0.0, 1.15, 0.42, 1), 0, (0, -1.2, 2.18))
    scallops(k, -0.5, 0.5, 2.24, -1.205, (FADED, LINEN), 6, 0.16)
    k.pole((-0.5, -1.18, 0), (-0.5, -1.18, 2.24), 0.03, PAINT_CREAM, 9)
    k.tube([(-0.5, -1.18, 2.2), (-0.5, -1.75, 0.02)], 0.009, ROPE, 5)
    k.pole((-0.5, -1.75, 0.12), (-0.5, -1.7, 0), 0.016, WOOD, 6)
    k.done()


@kit
def RT_Fox_Line():
    for n in range(2, 8):
        far = n + 0.75
        for what, sheets in (("Flags", (FADED, LINEN, TARP, PAINT_CREAM)), ("Lamps", None)):
            k = K(f"RT_Fox_Line_{what}_{n}", n)
            m = n * 5
            pts = D.rope(k, (0, 0, 2.95), (0, -far, 2.95), 0.16, 0.007, ROPE, m)
            for i in range(1, m):
                a = pts[i]
                if sheets:
                    s, q = sheets[i % 4], 0.012 * math.sin(i * 2.3)
                    b, c, d = a + Vector((0, 0.085, -0.01)), a + Vector((0, -0.085, -0.01)), a + Vector((0.03 * math.sin(i * 1.7), q, -0.24))
                    k.poly([b, c, d], s)
                    k.poly([c + Vector((0.002, 0, 0)), b + Vector((0.002, 0, 0)), d + Vector((0.002, 0, 0))], s)
                elif i % 3 == 0:  # paper lamps, out by day
                    r = 0.1 + 0.02 * (i % 2)
                    k.turned(a - Vector((0, 0, 0.06 + 2 * r)), [(0.03, 0), (0.7 * r, 0.25 * r), (r, 0.8 * r), (r, 1.2 * r), (0.7 * r, 1.75 * r), (0.03, 2 * r)], (LINEN, FADED)[(i // 3) % 2], 14)
                    for q in (0.5, 1.0, 1.5):
                        k.disc(a - Vector((0, 0, 0.06 + 2 * r - q * r)), (0, 0, 1), r * (0.93 if q != 1 else 1.02), 0.006, WOOD, 14)
                    k.tube([a, a - Vector((0, 0, 0.07))], 0.004, ROPE, 4)
            k.done()


@kit
def RT_Fox_Rampart():
    for i, letter in enumerate("ABCD"):
        k = K(f"RT_Fox_Rampart_{letter}", i)
        r = k.r
        paint, trim = PAINTS[("Red", "Blue", "Cream", "Red")[i]]
        for s in (-1, 1):  # the backs of old stalls, boarded over
            for j in range(7):
                a, b = -0.5 + j / 7, -0.5 + (j + 1) / 7
                k.box((a + 0.002, s * 0.12 - 0.022, 0.06 + r.uniform(0, 0.05)), (b - 0.002, s * 0.12 + 0.022, 2.7 + r.uniform(-0.12, 0.16)), paint if r.random() < 0.7 and s < 0 else SILVER, 0.007, ry(r.uniform(-0.5, 0.5)))
            for z in (0.45, 1.5, 2.45):
                k.box((-0.5, s * 0.17 - 0.03, z), (0.5, s * 0.17 + 0.03, z + 0.1), trim if s < 0 else WOOD, 0.01)
        k.box((-0.06, -0.09, 0), (0.06, 0.09, 3.1), BEAM, 0.012)
        k.pole((0, 0.15, 1.9), (0, 0.8, 0.02), 0.045, BEAM, 8)
        if letter in "AC":
            k.plate([(-0.5, -0.2, 2.75), *[(-0.5 + j / 10, -0.2, 2.75 + 0.42 * math.sin(math.pi * j / 10)) for j in range(1, 10)], (0.5, -0.2, 2.75)][::-1], 0.03, trim)
            k.lump((0, -0.23, 2.92), (0.1, 0.03, 0.1), paint, 0.02, i)
        if letter == "B":
            D.rag(k, -0.45, 0.42, 1.1, 2.6, -0.23, FADED, 6, 4, 0.05, 2)
        if letter == "D":
            cart_wheel(k, (0.05, -0.3, 0.5), 0.5, (0, 1, 0.15))
        for q in range(9):  # cut glass and nails along the top
            x = -0.46 + 0.115 * q
            k.pole((x, 0.0, 2.72), (x + r.uniform(-0.02, 0.02), -0.03, 2.98), 0.01, RUST, 5, 0, 0.2)
        ground(k, i + 260, STONE, 2)
        k.done()
    k = K("RT_Fox_Rampart_Corner")
    k.pole((0, 0, 0), (0, 0, 4.6), 0.14, PAINT_CREAM, 14, 0, 0.8)
    for i in range(30):
        t = i * 0.42
        q = 0.142 - 0.0009 * i
        k.lump((math.cos(t) * q, math.sin(t) * q, 0.3 + 0.14 * i), (0.05, 0.05, 0.07), PAINT_RED, 0.02, i, 1)
    k.lump((0, 0, 4.72), (0.17, 0.17, 0.17), BRASS, 0, 1, 3)
    D.rag(k, 0.08, 0.8, 3.9, 4.4, 0.0, FADED, 3, 3, 0.1, 1)
    for a, b in (((0.06, -0.14, 0), (0.5, 0.14, 2.8)), ((-0.14, 0.06, 0), (0.14, 0.5, 2.8))):
        k.box(a, b, SILVER, 0.012)
    k.done()


@kit
def RT_Fox_Gate():
    """The front of the show: a painted arch between two turned columns, bulbs (half of them dead), a face over the way in."""
    k = K("RT_Fox_Gate")
    prof = [(0.34, 0), (0.34, 0.5), (0.25, 0.58), (0.3, 0.72), (0.2, 0.86), (0.18, 2.6), (0.28, 2.74), (0.2, 2.9), (0.32, 3.1), (0.32, 3.4)]
    for s in (-1, 1):
        k.turned((s * 2.95, -0.1, 0), prof, PAINT_CREAM, 24)
        for i in range(34):
            t = i * 0.55 * s
            k.lump((s * 2.95 + math.cos(t) * 0.19, -0.1 + math.sin(t) * 0.19, 0.95 + 0.048 * i), (0.05, 0.05, 0.05), PAINT_RED, 0.02, i, 1)
        k.box((s * 2.95 - 0.45, 0.1, 0), (s * 2.95 + 0.45, 0.25, 4.1), PAINT_BLUE, 0.02)
        for z0, z1 in ((0.3, 1.5), (1.75, 3.0)):
            D.surround(k, s * 2.95 - 0.34, s * 2.95 + 0.34, z0, z1, 0.05, -0.12, -0.04, PAINT_CREAM)
        cart_wheel(k, (s * 3.75, -0.1, 0.62), 0.62, (0, 1, 0.12))
        k.pole((s * 2.95, 0.2, 3.0), (s * 3.3, 1.9, 0.0), 0.06, BEAM, 9)
        for i in range(7):
            k.box((s * 2.58 - 0.025, 0.35 + 0.32 * i, 0.1), (s * 2.58 + 0.025, 0.65 + 0.32 * i, 2.5), (PAINT_RED, PAINT_CREAM)[i % 2], 0.01)
        for z in (0.5, 2.0):
            k.box((s * 2.52 - 0.03, 0.35, z), (s * 2.52 + 0.03, 2.58, z + 0.11), BEAM, 0.01)
    arch = [(-3.3 + 6.6 * i / 26, 3.95 + 1.35 * max(0.0, math.sin(math.pi * i / 26)) ** 0.7) for i in range(27)]
    for (a, za), (b, zb) in zip(arch, arch[1:]):
        k.plate([(a, -0.06, 3.4), (b, -0.06, 3.4), (b, -0.06, zb), (a, -0.06, za)], 0.06, PAINT_RED)
    k.tube([(x, -0.12, z) for x, z in arch], 0.06, PAINT_CREAM, 9)
    k.box((-3.35, -0.16, 3.36), (3.35, 0.02, 3.48), PAINT_CREAM, 0.02)
    scallops(k, -2.55, 2.55, 3.38, -0.14, (PAINT_RED, PAINT_CREAM, PAINT_BLUE), 21, 0.17)
    for i in range(53):
        x = -3.2 + 6.4 * i / 52
        z = 3.95 + 1.35 * max(0.0, math.sin(math.pi * (x + 3.3) / 6.6)) ** 0.7 - 0.14
        k.lump((x, -0.12, z), (0.026, 0.026, 0.03), (LINEN, LINEN, RUBBER)[(i * 5) % 3], 0, i, 1)
    r, x = k.r, -2.1  # the name, in letters as wide as a cart
    while x < 2.0:
        w = r.uniform(0.14, 0.3)
        if abs(x + w / 2) > 0.62:
            k.box((x, -0.115, 3.62), (x + w, -0.095, 3.98), PAINT_CREAM, 0.012)
            k.box((x + w * 0.3, -0.12, 3.72), (x + w * 0.7, -0.11, 3.88), PAINT_BLUE, 0.006)
        x += w + 0.07
    k.lump((0, -0.13, 4.35), (0.52, 0.2, 0.62), PAINT_CREAM, 0.02, 4, 4)  # the face: a grin, two ears
    for s in (-1, 1):
        k.pole((s * 0.34, -0.08, 4.72), (s * 0.5, -0.06, 5.4), 0.2, PAINT_RED, 12, 0, 0.05)
        k.lump((s * 0.19, -0.3, 4.46), (0.1, 0.05, 0.075), LINEN, 0, 1, 2)
        k.lump((s * 0.17, -0.34, 4.45), (0.04, 0.025, 0.05), RUBBER, 0, 1, 2)
        k.tube([(s * 0.06, -0.3, 4.6), (s * 0.2, -0.32, 4.66), (s * 0.34, -0.27, 4.58)], 0.02, RUBBER, 6, True)
    k.pole((0, -0.3, 4.32), (0, -0.55, 4.26), 0.09, PAINT_CREAM, 12, 0, 0.5)
    k.lump((0, -0.57, 4.27), (0.055, 0.045, 0.045), RUBBER, 0, 1, 2)
    k.tube([(0.36 * math.cos(math.pi + math.pi * i / 12), -0.3 - 0.06 * math.sin(math.pi * i / 12), 4.16 + 0.17 * math.sin(math.pi + math.pi * i / 12)) for i in range(13)], 0.028, PAINT_RED, 7, True)
    k.done()


@kit
def TW_Wagon():
    """A living wagon, 4 m by 2: ledged boards, a bowed roof, a stove pipe, steps let down, shafts resting on a trestle."""
    k = K("TW_Wagon")
    k.box((-1.75, -0.72, 0.78), (1.75, 0.72, 0.92), BEAM, 0.02)
    for x in (-1.12, 1.12):
        for s in (-1, 1):
            cart_wheel(k, (x, s * 0.82, 0.5), 0.5)
        k.pole((x, -0.8, 0.5), (x, 0.8, 0.5), 0.045, IRON, 9)
        k.box((x - 0.12, -0.6, 0.5), (x + 0.12, 0.6, 0.8), BEAM, 0.02)
    r = k.r
    for s in (-1, 1):
        for j in range(10):
            z = 0.92 + 0.15 * j
            y = s * (0.74 + 0.014 * j)
            for a, b in (((-1.75, -0.45), (0.45, 1.75)) if 2 <= j <= 6 else ((-1.75, 1.75),)):
                k.box((a, y - 0.022, z + 0.003), (b, y + 0.022, z + 0.147), PAINT_BLUE if j < 2 else PAINT_RED, 0.008)
        for i in range(8):
            x = -1.72 + 0.4914 * i
            k.box((x - 0.03, s * 0.86 - 0.05, 0.9), (x + 0.03, s * 0.86 + 0.02, 2.45), PAINT_CREAM, 0.012)

        def side():
            window(k, -0.42, 0.42, 1.28, 1.92, PAINT_CREAM, PAINT_CREAM, 2, 2, PAINT_CREAM, None, PAINT_BLUE, 72, 0.03)
        k.place(side, 0 if s < 0 else 180, (0, s * 0.78, 0))
    for s in (-1, 1):
        k.box((s * 1.75 - 0.03, -0.8, 0.9), (s * 1.75 + 0.03, 0.8, 2.42), PAINT_RED if s < 0 else PAINT_BLUE, 0.012)
    k.box((1.77, -0.32, 0.95), (1.82, 0.32, 2.3), PAINT_CREAM, 0.01)
    k.box((1.815, -0.24, 1.5), (1.83, 0.24, 2.1), "TN_Glass", 0.003)
    k.disc((1.84, 0.24, 1.42), (1, 0, 0), 0.03, 0.05, BRASS, 12)
    for i in range(4):
        k.box((1.85 + 0.2 * i, -0.36, 0.74 - 0.2 * i), (2.09 + 0.2 * i, 0.36, 0.79 - 0.2 * i), WOOD, 0.01)
    for s in (-1, 1):
        k.pole((1.8, s * 0.36, 0.85), (2.6, s * 0.36, 0.05), 0.03, WOOD, 8)
        k.pole((-1.7, s * 0.4, 0.8), (-3.0, s * 0.33, 0.62), 0.045, WOOD, 9, 0.02)
    k.pole((-2.7, -0.5, 0.56), (-2.7, 0.5, 0.56), 0.04, WOOD, 8)
    for s in (-1, 1):
        k.pole((-2.7, s * 0.35, 0.56), (-2.55, s * 0.5, 0), 0.03, WOOD, 7)
        k.pole((-2.7, s * 0.35, 0.56), (-2.9, s * 0.5, 0), 0.03, WOOD, 7)
    for up, sheet, o in ((0.0, TARP, 0.0), (-0.03, WOOD, -0.02)):
        k.grid(lambda i, j: Vector((-2.0 + 4.0 * j / 12, math.cos(math.pi * (1 - i / 14)) * (1.02 + o), 2.42 + up + math.sin(math.pi * i / 14) * 0.45 + 0.008 * noise.noise(Vector((i, j * 0.8, 1))))), 14, 12, sheet)
        if o:
            k.grid(lambda i, j: Vector((-2.0 + 4.0 * j / 12, math.cos(math.pi * i / 14) * 1.0, 2.385 + math.sin(math.pi * i / 14) * 0.43)), 14, 12, WOOD)
    for x in (-1.98, 1.98):
        k.tube([(x, math.cos(math.pi * i / 14) * 1.03, 2.41 + math.sin(math.pi * i / 14) * 0.46) for i in range(15)], 0.03, PAINT_CREAM, 8, True)
        k.place(lambda: scallops(k, -0.95, 0.95, 2.42, 0, (PAINT_CREAM, PAINT_RED), 11, 0.1), 90, (x, 0, 0))
    k.pole((-0.9, 0.35, 2.6), (-0.9, 0.35, 3.35), 0.055, IRON, 11)
    k.turned((-0.9, 0.35, 3.33), [(0.055, 0), (0.11, 0.05), (0.1, 0.07), (0.02, 0.15)], RUST, 14)
    for s in (-1, 1):  # things slung underneath
        k.box((-0.6, s * 0.3 - 0.2, 0.4), (0.5, s * 0.3 + 0.2, 0.46), WOOD, 0.008)
    D.crate(k, (-0.25, 0.25, 0.46), (0.5, 0.3, 0.26), 0, WOOD, 3)
    k.turned((0.25, -0.25, 0.46), [(0.13, 0), (0.16, 0.22), (0.17, 0.22), (0.14, 0.2)], ZINC, 14)
    for v in k.bm.verts:  # shafts and steps: the middle of them all
        v.co.x += 0.18
    k.done()


@kit
def TW_SwingBoat():
    """A swing boat between two A-frames, tied up."""
    k = K("TW_SwingBoat")
    for x in (-0.95, 0.95):
        for s in (-1, 1):
            k.pole((x, s * 1.15, 0), (x, s * 0.05, 3.5), 0.065, PAINT_CREAM, 10)
        k.pole((x, -0.62, 1.7), (x, 0.62, 1.7), 0.04, PAINT_RED, 9)
        k.box((x - 0.1, -1.3, 0), (x + 0.1, 1.3, 0.09), BEAM, 0.02)
        k.disc((x, 0, 3.45), (1, 0, 0), 0.14, 0.1, BRASS, 16)
    k.pole((-1.15, 0, 3.45), (1.15, 0, 3.45), 0.06, IRON, 10)
    for x in (-0.5, 0.5):
        for s in (-1, 1):
            k.pole((x, 0, 3.4), (x * 1.0, s * 0.75, 1.15), 0.02, RUST, 7)
        k.tie((x, 0, 3.45), (1, 0, 0), 0.062, 3, RUST)

    def hull(i, j, d=0.0):
        u, v = -1 + 2 * i / 16, j / 8
        w = 0.46 * (1 - abs(u) ** 2.6) * math.sin(math.pi * (0.5 * v)) ** 0.7 + 0.01
        return Vector((0, u * (1.15 + 0.12 * v), 0.42 + 0.62 * v + 0.42 * abs(u) ** 2.4)) + Vector((w - d, 0, 0))
    for s in (-1, 1):
        k.grid(lambda i, j: Vector((s * hull(i if s > 0 else 16 - i, j).x, hull(i if s > 0 else 16 - i, j).y, hull(i, j).z)), 16, 8, lambda i, j: PAINT_RED if j < 5 else PAINT_CREAM)
        k.grid(lambda i, j: Vector((s * hull(i if s < 0 else 16 - i, j, 0.03).x, hull(i if s < 0 else 16 - i, j).y, hull(i, j).z)), 16, 8, WOOD)
        k.tube([Vector((s * hull(i, 8).x, hull(i, 8).y, hull(i, 8).z)) for i in range(17)], 0.026, PAINT_CREAM, 8)
        k.lump((0, s * 1.3, 1.5), (0.09, 0.12, 0.2), PAINT_CREAM, 0.04, 2)
        k.box((-0.38, s * 0.55 - 0.14, 0.78), (0.38, s * 0.55 + 0.14, 0.82), WOOD, 0.01)
    D.rope(k, (0.3, 1.1, 1.3), (0.95, 0.75, 1.3), 0.06, 0.012)
    k.place(lambda: scallops(k, -1.0, 1.0, 3.42, -0.09, (PAINT_RED, PAINT_CREAM), 9, 0.15), 0)
    k.done()


@kit
def TW_AuctionStand():
    """The block: three steps, a desk with a hammer, a board of today's lots, a canopy."""
    k = K("TW_AuctionStand")
    k.box((-0.95, -0.7, 0), (0.95, 0.75, 0.4), BEAM, 0.02)
    for i in range(10):
        k.box((-0.98 + 0.196 * i + 0.003, -0.74, 0.4), (-0.98 + 0.196 * (i + 1) - 0.003, 0.78, 0.44), WOOD, 0.007)
    for i in range(6):
        k.box((-0.93 + 0.31 * i, -0.72, 0.06), (-0.66 + 0.31 * i, -0.7, 0.36), (PAINT_RED, PAINT_CREAM)[i % 2], 0.01)
    k.box((-0.4, -0.95, 0), (0.4, -0.7, 0.2), BEAM, 0.015)
    k.box((-0.32, -0.55, 0.44), (0.32, -0.2, 1.38), PAINT_BLUE, 0.02)
    D.surround(k, -0.24, 0.24, 0.6, 1.24, 0.04, 0.54, 0.6, PAINT_CREAM)
    k.plate([(-0.4, -0.62, 1.38), (0.4, -0.62, 1.38), (0.4, -0.12, 1.5), (-0.4, -0.12, 1.5)], 0.03, WOOD)
    k.pole((0.08, -0.42, 1.47), (0.28, -0.36, 1.5), 0.012, WOOD, 7)
    k.pole((0.27, -0.41, 1.5), (0.29, -0.31, 1.52), 0.034, WOOD, 11)
    k.box((-0.26, -0.5, 1.425), (-0.04, -0.24, 1.47), LINEN, 0.004, rx(13))
    for s in (-1, 1):
        k.pole((s * 0.9, 0.68, 0.4), (s * 0.9, 0.68, 2.7), 0.04, PAINT_CREAM, 10)
        k.pole((s * 0.9, -0.62, 0.4), (s * 0.9, -0.62, 2.35), 0.04, PAINT_CREAM, 10)
    lay = canvas(FADED, LINEN)
    for x in (-0.5, 0.5):
        k.place(lambda: lay(k, -0.5, 0.5, 0.0, 1.5, 0.25, 2), 0, (x, -0.75, 2.33))
    scallops(k, -1.0, 1.0, 2.4, -0.76, (FADED, LINEN), 11, 0.16)
    k.box((-0.8, 0.6, 1.0), (0.8, 0.64, 2.2), DARK, 0.01)
    D.surround(k, -0.8, 0.8, 1.0, 2.2, 0.05, -0.62, -0.56, PAINT_CREAM)
    r = k.r
    for j in range(8):
        x = -0.72
        while x < 0.4:
            w = r.uniform(0.05, 0.16)
            k.box((x, 0.594, 2.06 - 0.135 * j), (x + w, 0.6, 2.095 - 0.135 * j), LINEN, 0)
            x += w + 0.03
        k.box((0.55, 0.594, 2.06 - 0.135 * j), (0.55 + r.uniform(0.07, 0.16), 0.6, 2.095 - 0.135 * j), LINEN, 0)
        if j in (1, 2, 5):
            k.box((-0.74, 0.59, 2.072 - 0.135 * j), (0.72, 0.594, 2.082 - 0.135 * j), FADED, 0, ry(0.6))
    k.done()


# ---- the Sluice Board (lizards): thick dried silt, flat roofs to lie on, gates, gauges ----
def silt_wall(name, shift, extra=None, hole=None):
    """Rammed earth in lifts, a shoulder at the foot where it is wettest, beam ends through it."""
    k = K(name, shift)
    for a in around(hole) if hole else ((-0.5, 0.5, 0, TOP),):
        k.skin(*a, 0.075, SILT, max(3, round((a[1] - a[0]) * 10)), max(3, round((a[3] - a[2]) * 9)), 0.022, shift)
    masonry(k, -0.5, 0.5, 0, 0.42, STONE, (0.12, 0.2), (0.18, 0.4), 0.13, 0.05)
    for z in (0.95, 1.5, 2.05, 2.6):  # the seams between lifts, reed laid in them
        if not hole or z > hole[3] or z < hole[2]:
            for i in range(16):
                x = -0.49 + i / 16
                k.pole((x, -0.05, z + 0.006 * math.sin(i * 2.1 + shift)), (x + k.r.uniform(-0.01, 0.01), -0.115 - 0.02 * ((i * 7) % 3), z - 0.008 * ((i * 5) % 3)), 0.007, REED, 5)
    ground(k, shift + 290, STONE)
    if extra:
        extra(k)
    k.done()


@kit
def RT_Lizard_Wall():
    def b(k):  # beam ends
        for x in (-0.25, 0.25):
            k.pole((x, 0, 2.74), (x + 0.01, -0.33, 2.72), 0.055, BARK, 10)
            k.disc((x + 0.01, -0.332, 2.72), (0, 1, 0), 0.05, 0.008, LOG, 10)

    def c(k):  # a water spout and the stain under it is the weather's
        k.plate([(-0.09, -0.42, 2.62), (0.09, -0.42, 2.62), (0.09, -0.03, 2.72), (-0.09, -0.03, 2.72)], 0.035, WOOD)
        for s in (-1, 1):
            k.plate([(s * 0.09, -0.42, 2.62), (s * 0.09, -0.03, 2.72), (s * 0.09, -0.03, 2.8), (s * 0.09, -0.42, 2.7)][::s], 0.022, WOOD)

    def d(k):  # this year's levels, a line scratched for each, a shell pressed in
        for i in range(9):
            z = 0.62 + 0.075 * i
            k.box((-0.2, -0.108, z), (-0.2 + (0.2 if i % 4 else 0.36), -0.094, z + 0.009), RUBBER, 0.001)
        for i in range(4):
            k.lump((0.26, -0.1, 0.7 + 0.16 * i), (0.03, 0.02, 0.026), BONE, 0.1, i, 1)
    for i, (letter, extra) in enumerate((("A", None), ("B", b), ("C", c), ("D", d))):
        silt_wall(f"RT_Lizard_Wall_{letter}", i, extra)

    def w(k):
        window(k, -0.26, 0.26, 1.3, 1.9, WOOD, WOOD, 1, 1, STONE, None, None, deep=0.07)
        for i in range(6):  # cane before it
            k.pole((-0.21 + 0.084 * i, -0.1, 1.28), (-0.21 + 0.084 * i, -0.1, 1.92), 0.013, CANE, 7)
        k.cloth(-0.34, 0.34, 1.62, 2.02, -0.15, MAT, 0.05, 1, 0.02, 3)
        k.pole((-0.38, -0.155, 2.02), (0.38, -0.155, 2.02), 0.02, CANE, 7)
    silt_wall("RT_Lizard_Wall_W", 5, w, (-0.26, 0.26, 1.3, 1.9))


@kit
def RT_Lizard_Corner():
    k = K("RT_Lizard_Corner")
    k.grid(lambda i, j: Vector((-0.02 + math.cos(TAU * i / 20) * (0.27 - 0.018 * j / 3 + 0.012 * noise.noise(Vector((i, j, 1)))), -0.02 + math.sin(TAU * i / 20) * (0.27 - 0.018 * j / 3 + 0.012 * noise.noise(Vector((i, j, 1)))), TOP * j / 12)), 20, 12, SILT, True)
    twoways(k, lambda way: (k.skin(0.05, 0.5, 0, TOP, 0.075, SILT, 5, 24, 0.02, way), masonry(k, 0.1, 0.5, 0, 0.42, STONE, (0.12, 0.2), (0.18, 0.4), 0.13, 0.05)))
    r = k.r
    for i in range(14):
        t = math.pi * (0.95 + 0.6 * i / 13 * 1.05)
        S.block(k, (-0.02 + math.cos(t) * 0.3 - 0.07, -0.02 + math.sin(t) * 0.3 - 0.07, 0.14 * (i % 3)), (-0.02 + math.cos(t) * 0.3 + 0.07, -0.02 + math.sin(t) * 0.3 + 0.07, 0.14 * (i % 3) + 0.135), 0.025, 0.01, STONE)
    k.tie((-0.02, -0.02, 2.55), (0, 0, 1), 0.265, 5)
    k.done()


@kit
def RT_Lizard_Door():
    def over(k):
        k.skin(-0.5, 0.5, 2.48, TOP, 0.075, SILT, 8, 5, 0.018, 3)

    def b(k):
        k.box((-0.7, -0.3, 2.5), (0.7, -0.03, 2.62), STONE, 0.03)
        for i in range(13):  # a gauge over the door, and where the water stood in the bad year
            x = -0.6 + 0.1 * i
            k.box((x - 0.006, -0.306, 2.52), (x + 0.006, -0.299, 2.57 + 0.03 * (i % 5 == 0)), RUBBER, 0)
        k.cloth(-0.46, 0.46, 1.95, 2.42, -0.2, MAT, 0.05, 2, 0.05, 5)
        for s in (-1, 1):
            k.turned((s * 0.74, -0.24, 0), [(0.1, 0), (0.15, 0.14), (0.16, 0.26), (0.1, 0.4), (0.11, 0.44), (0.09, 0.43)], CLAY, 18)
    framed_door("RT_Lizard_Door_A", WOOD, over, 0.05)
    framed_door("RT_Lizard_Door_B", STONE, over, 0.12, b)


@kit
def RT_Lizard_Flat():
    for name, seed in (("RT_Lizard_Flat", 1),):  # packed silt over reed over poles
        k = K(name, seed)
        k.box((-0.5, 0, -0.02), (0.5, 1, 0.07), REED, 0)
        k.grid(lambda i, j: Vector((-0.5 + i / 10, j / 10, 0.10 + (0.014 * noise.noise(Vector((i * 0.6, j * 0.6, 3))) if 0 < i < 10 and 0 < j < 10 else 0))), 10, 10, SILT)
        k.done()
    k = K("RT_Lizard_Parapet", 2)
    prof = [(-0.09, -0.3), (-0.1, 0.0), (-0.09, 0.3), (-0.06, 0.44), (0.02, 0.5), (0.1, 0.46), (0.16, 0.3), (0.18, 0.08)]
    k.grid(lambda i, j: Vector((-0.5 + i / 10, prof[j][0] + (0.012 * noise.noise(Vector((i * 0.7, j, 5))) if 0 < i < 10 else 0), prof[j][1] + (0.02 * noise.noise(Vector((i * 0.5, 2, 9))) if 0 < i < 10 and 2 < j < 6 else 0))), 10, len(prof) - 1, SILT)
    for i in range(4):
        x = -0.375 + 0.25 * i
        k.pole((x, 0.05, -0.14), (x, -0.27 - 0.03 * (i % 2), -0.15), 0.04, BARK, 9)
        k.disc((x, -0.272 - 0.03 * (i % 2), -0.15), (0, 1, 0), 0.036, 0.006, LOG, 9)
    k.done()
    k = K("RT_Lizard_ParapetCorner")  # its origin is the corner itself
    k.grid(lambda i, j: Vector((0.05 + math.cos(TAU * i / 18) * (0.2, 0.21, 0.2, 0.17, 0.1, 0.02)[j], 0.05 + math.sin(TAU * i / 18) * (0.2, 0.21, 0.2, 0.17, 0.1, 0.02)[j], (-0.3, 0.1, 0.45, 0.66, 0.76, 0.8)[j])), 18, 5, SILT, True)
    for a, b in (((0.15, -0.09, -0.02), (1.0, 0.16, 0.46)), ((-0.09, 0.15, -0.02), (0.16, 1.0, 0.46))):
        k.box(a, b, SILT, 0.06)
    k.lump((0.05, 0.05, 0.86), (0.085, 0.085, 0.1), CLAY, 0.05, 1)
    k.done()


@kit
def RT_Lizard_Small():
    k = K("RT_Lizard_Hang_Mats")
    k.pole((-0.44, -0.14, 2.12), (0.44, -0.14, 2.13), 0.02, CANE, 8)
    for i, (x, w, z, c) in enumerate(((-0.24, 0.36, 1.2, MAT), (0.18, 0.4, 1.45, REED))):
        k.cloth(x - w / 2, x + w / 2, z, 2.14, -0.15, c, 0.03, 1, 0.03, i)
    k.done()
    k = K("RT_Lizard_Awn_Mat")  # reed mats laid over poles: midday belongs to nobody
    for y, z in ((-0.02, 2.5), (-0.75, 2.4), (-1.45, 2.3)):
        k.pole((-0.52, y, z - 0.03), (0.52, y, z - 0.03), 0.018, CANE, 8)
    for x in (-0.3, 0.3):
        k.pole((x, 0.0, 2.45), (x, -1.62, 2.22), 0.022, BARK, 8)
    for i, sheet in enumerate((MAT, REED)):
        x0 = -0.5 + 0.5 * i

        def lies(a, b, up=0.0, x0=x0, i=i):
            y = -1.68 * b / 10
            return (x0 + 0.52 * a / 6, y, 2.5 + 0.14 * y - 0.03 * math.sin(math.pi * ((b / 4.6) % 1)) + 0.012 * math.sin(a * 1.9 + i) + 0.006 * i + up)
        k.grid(lambda a, b: Vector(lies(a, 10 - b)), 6, 10, sheet)
        k.grid(lambda a, b: Vector(lies(a, b, -0.012)), 6, 10, sheet)
        for j in range(9):
            a = lies(j * 6 / 8.5, 10)
            k.tube([a, (a[0], a[1] - 0.02, a[2] - 0.09 - 0.03 * (j % 3))], 0.005, REED, 4)
    k.pole((-0.46, -1.5, 0), (-0.45, -1.48, 2.3), 0.028, BARK, 9, 0.01)
    k.done()
    k = K("RT_Lizard_Hang_Gauges")  # poles for reading water with, and a clerk's tally cords
    for i in range(4):
        x = -0.32 + 0.11 * i
        k.pole((x, -0.2, 0.02), (x + 0.03, -0.12, 2.25 - 0.12 * (i % 3)), 0.016, CANE, 8)
        for j in range(12):
            t = (j + 1) / 14
            k.disc((x + 0.03 * t, -0.2 + 0.08 * t, 0.02 + 2.1 * t), (0.01, 0.03, 1), 0.0185, 0.012 if j % 4 else 0.035, (RUBBER, CLAY)[j % 4 == 0], 9)
    k.pole((0.1, -0.12, 1.95), (0.44, -0.12, 1.95), 0.014, CANE, 7)
    for i in range(7):
        x, h = 0.13 + 0.046 * i, 0.35 + 0.08 * ((i * 3) % 4)
        k.tube([(x, -0.13, 1.95), (x, -0.135, 1.95 - h)], 0.005, ROPE, 5)
        for j in range(4):
            k.lump((x, -0.135, 1.9 - h * (j + 0.5) / 4.4), (0.012, 0.012, 0.014), (BONE, CLAY, ROPE)[(i + j) % 3], 0.05, j, 1)
    k.done()
    k = K("RT_Lizard_Foot_Slab")  # somewhere warm to sit
    S.block(k, (-0.44, -0.36, 0.0), (0.42, -0.08, 0.3), 0.035, 0.014, STONE)
    S.block(k, (-0.47, -0.37, 0.3), (0.45, -0.08, 0.4), 0.03, 0.01, SLATE)
    k.cloth(-0.3, 0.05, 0.18, 0.41, -0.375, MAT, 0.01, 1, 0.02, 2)
    k.box((-0.3, -0.372, 0.4), (0.05, -0.1, 0.41), MAT, 0.003)
    k.done()
    k = K("RT_Lizard_Foot_Bags")
    r = k.r
    for j in range(3):
        for i in range(3 - (j == 2)):
            k.lump((-0.28 + 0.28 * i + 0.13 * (j % 2), -0.2 + r.uniform(-0.02, 0.02), 0.07 + 0.125 * j), (0.165, 0.12, 0.075), CLOTH, 0.12, i + j * 3)
    k.pole((0.4, -0.25, 0.0), (0.44, -0.1, 1.3), 0.018, WOOD, 7)
    k.plate([(0.3, -0.27, 0.02), (0.48, -0.27, 0.02), (0.47, -0.235, 0.26), (0.33, -0.235, 0.26)], 0.008, IRON)
    k.done()
    k = K("RT_Lizard_Crown_Shade")  # on the flat roof: a cane shade for the few who feel the sun, mats for all the others
    for x in (-0.95, 0.95):
        for y in (-0.7, 0.7):
            k.pole((x, y, 0.05), (x * 0.97, y * 0.97, 1.75 + 0.15 * (y > 0)), 0.035, CANE, 8, 0.01)
    for i in range(22):
        x = -1.1 + 0.105 * i
        k.pole((x, -0.9, 1.75), (x + 0.02, 0.92, 1.95), 0.017, CANE, 6, 0.01)
    for y, z in ((-0.68, 1.75), (0.68, 1.9)):
        k.pole((-1.15, y, z), (1.15, y, z), 0.03, BARK, 8)
    D.rag(k, -1.0, 0.9, 1.05, 1.76, -0.72, FADED, 4, 6, 0.06, 1, nz=10)
    for i, (x, y, c) in enumerate(((-0.5, 0.05, MAT), (0.45, -0.1, REED))):
        k.box((x - 0.36, y - 0.62, 0.1), (x + 0.36, y + 0.62, 0.125), c, 0.004, rz(8 - 14 * i))
        k.lump((x, y + 0.45, 0.18), (0.2, 0.1, 0.07), CLOTH, 0.12, i)
    k.turned((1.05, 0.2, 0.1), [(0.08, 0), (0.13, 0.12), (0.12, 0.25), (0.06, 0.33), (0.075, 0.37), (0.06, 0.36)], CLAY, 16)
    k.done()
    k = K("RT_Lizard_Crown_Tank")  # rain they have already counted
    S.block(k, (-0.75, -0.55, 0.05), (0.75, 0.55, 0.35), 0.03, 0.01, STONE)
    k.turned((0, 0, 0.35), [(0.5, 0), (0.62, 0.3), (0.64, 0.7), (0.55, 1.0), (0.48, 1.08), (0.52, 1.14), (0.46, 1.14), (0.44, 0.95)], CLAY, 26)
    k.disc((0, 0, 1.32), (0, 0, 1), 0.45, 0.02, "TN_Glass", 22)
    for z in (0.62, 1.05):
        k.tube([(math.cos(TAU * i / 26) * 0.64, math.sin(TAU * i / 26) * 0.64, z) for i in range(27)], 0.018, ROPE, 6)
    k.tube([(0.5, -0.35, 0.5), (0.68, -0.48, 0.45), (0.72, -0.52, 0.1)], 0.035, CANE, 9, True)
    k.done()


@kit
def RT_Lizard_Rampart():
    """A dyke: pitched stone outside, silt behind it, stakes and wattle where it has slipped."""
    for i, letter in enumerate("ABC"):
        k = K(f"RT_Lizard_Rampart_{letter}", i)
        r = k.r
        prof = [(-0.42, 0), (-0.36, 0.9), (-0.29, 1.8), (-0.22, 2.55), (-0.12, 2.78), (0.12, 2.8), (0.22, 2.55), (0.3, 1.6), (0.4, 0)]
        k.grid(lambda u, v: Vector((-0.5 + u / 8, prof[v][0] + (0.02 * noise.noise(Vector((u * 0.8 + i * 9, v * 1.3, 2))) if 0 < u < 8 else 0), prof[v][1])), 8, len(prof) - 1, SILT)
        z = 0.0
        while z < 1.95:
            h = r.uniform(0.17, 0.3)
            x = -0.5
            while x < 0.48:
                e = min(0.5, x + r.uniform(0.18, 0.42))
                y = -0.42 + 0.075 * z
                S.block(k, (x + 0.006, y - 0.05 - r.uniform(0, 0.04), z + 0.006), (e - 0.006, y + 0.1, z + h - 0.006), 0.025, 0.012, STONE)
                x = e
            z += h
        if letter == "B":
            for x in (-0.36, -0.12, 0.12, 0.36):
                k.pole((x, -0.52, 0), (x + 0.02, -0.33, 2.35), 0.035, BARK, 8, 0.012)
            for j in range(9):
                k.tube([(-0.5 + q / 8, -0.505 + 0.075 * (0.25 + 0.2 * j) + 0.045 * (-1) ** (q + j), 0.25 + 0.2 * j) for q in range(9)], 0.022, CANE, 6)
        if letter == "C":
            for q in range(5):
                k.lump((-0.36 + 0.18 * q, -0.02, 2.87), (0.12, 0.2, 0.09), CLOTH, 0.1, q)
        for q in range(4):
            D.tuft(k, (r.uniform(-0.45, 0.45), r.uniform(-0.1, 0.12), 2.78), 9, r.uniform(0.2, 0.45), q + i * 7, (LEAF, REED)[q % 2])
        for x in (-0.25, 0.25):
            k.pole((x, -0.1, 2.7), (x + r.uniform(-0.04, 0.04), -0.55, 3.2), 0.024, BARK, 7, 0, 0.2)
        ground(k, i + 320, STONE, 2)
        k.done()
    k = K("RT_Lizard_Rampart_Corner")
    k.grid(lambda i, j: Vector((math.cos(TAU * i / 22) * (0.56 - 0.045 * j) + 0.02 * noise.noise(Vector((i * 0.7, j, 3))), math.sin(TAU * i / 22) * (0.56 - 0.045 * j), 3.3 * j / 6)), 22, 6, SILT, True)
    for j in range(8):
        n = 11
        for i in range(n):
            t = TAU * (i + 0.5 * (j % 2)) / n
            q = 0.56 - 0.045 * (j * 0.25 / 0.55)
            k.place(lambda: S.block(k, (-0.14, -q - 0.05, 0.25 * j + 0.005), (0.14, -q + 0.08, 0.25 * j + 0.245), 0.025, 0.01, STONE), math.degrees(t))
    k.box((-0.38, -0.38, 3.28), (0.38, 0.38, 3.4), STONE, 0.03)
    k.pole((0, 0, 3.4), (0, 0, 5.0), 0.035, CANE, 8)
    for j in range(10):
        k.disc((0, 0, 3.6 + 0.14 * j), (0, 0, 1), 0.038, 0.06, (RUBBER, BONE)[j % 2], 10)
    k.done()


@kit
def RT_Lizard_Gate():
    """A lock's own frame: stone cheeks, a great balance beam on each leaf, the paddle gear on top, the gauge beside."""
    k = K("RT_Lizard_Gate")
    r = k.r
    for s in (-1, 1):
        for i in range(12):
            z = i * 0.36
            a, b = (0.62, 0.95) if i % 2 else (0.52, 1.05)
            S.block(k, (s * 3.1 - a, -b, z + 0.006), (s * 3.1 + a * 0.9, b, z + 0.354), 0.035, 0.014, STONE)
        k.box((s * 3.1 - 0.7, -1.1, 4.32), (s * 3.1 + 0.62, 1.1, 4.5), SLATE, 0.03)
        for i in range(9):  # the leaves: planks between ribs, open, water marks on them
            k.box((s * 2.5 - 0.05, 1.05 + 0.24 * i + 0.003, 0.1), (s * 2.5 + 0.05, 1.05 + 0.24 * (i + 1) - 0.003, 2.7), WOOD, 0.012)
        for z in (0.35, 1.3, 2.3):
            k.box((s * 2.5 - 0.12, 1.0, z), (s * 2.5 + 0.12, 3.25, z + 0.18), BEAM, 0.016)
            k.bolts([(s * 2.5 - s * 0.12, 1.2 + 0.4 * q, z + 0.09) for q in range(5)], (-s, 0, 0), 0.03, RUST)
        k.pole((s * 2.5, 0.2, 2.95), (s * 2.5, 4.2, 3.05), 0.15, BEAM, 12, 0.01, 1.35)
        k.pole((s * 3.1, 0, 4.5), (s * 3.1, 0, 5.9), 0.09, BEAM, 10)
        c = Vector((s * 3.1, -0.24, 5.3))  # the wheel that lifts the paddle
        k.tube([c + Vector((math.cos(TAU * q / 24) * 0.46, 0, math.sin(TAU * q / 24) * 0.46)) for q in range(25)], 0.035, IRON, 8)
        for q in range(8):
            t = TAU * q / 8
            k.pole(c, c + Vector((math.cos(t) * 0.6, 0, math.sin(t) * 0.6)), 0.022, RUST, 7)
        k.disc(c, (0, 1, 0), 0.09, 0.2, RUST, 14)
    k.box((-3.6, -0.2, 5.0), (3.6, 0.16, 5.3), BEAM, 0.025)
    k.box((-2.3, -0.12, 4.05), (2.3, 0.06, 5.0), WOOD, 0.02)
    for i in range(11):
        k.box((-2.3 + 0.418 * i, -0.17, 4.03), (-2.25 + 0.418 * i, -0.11, 5.0), BEAM, 0.01)
    for x in (-1.2, 0, 1.2):  # racks for the paddles
        k.box((x - 0.07, -0.32, 4.1), (x + 0.07, -0.2, 6.0), IRON, 0.01)
        for j in range(18):
            k.box((x - 0.07, -0.36, 4.2 + 0.1 * j), (x + 0.07, -0.31, 4.245 + 0.1 * j), RUST, 0.006)
    for j in range(26):  # the gauge
        k.box((2.42, -1.09, 0.25 + 0.14 * j), (2.42 + (0.32 if j % 5 == 0 else 0.18), -1.06, 0.29 + 0.14 * j), (DARK, BONE)[j % 2], 0.003)
    for i in range(16):
        D.tuft(k, (r.choice((-1, 1)) * r.uniform(2.6, 3.6), r.uniform(-1.15, -1.0), 0), 10, 0.4, i, (LEAF, REED)[i % 2])
    k.done()


@kit
def TW_SluiceGate():
    """The town's own water: a walled basin, a paddle gate that lets it out, a wheel nobody may touch but the keeper."""
    k = K("TW_SluiceGate")
    r = k.r
    for x0, y0, x1, y1 in ((-1.9, -1.4, 1.9, -1.05), (-1.9, 1.05, 1.9, 1.4), (-1.9, -1.05, -1.55, 1.05), (1.55, -1.05, 1.9, 1.05)):
        long = x1 - x0 > 1
        n = round(((x1 - x0) if long else (y1 - y0)) / 0.42)
        for j in range(2):
            for i in range(n):
                a, b = (i + 0.12 * j) / n, (i + 1 + 0.12 * j * (i < n - 1)) / n
                lo = (x0 + (x1 - x0) * a, y0, 0.27 * j) if long else (x0, y0 + (y1 - y0) * a, 0.27 * j)
                hi = (x0 + (x1 - x0) * b, y1, 0.27 * j + 0.262) if long else (x1, y0 + (y1 - y0) * b, 0.27 * j + 0.262)
                S.block(k, Vector(lo) + Vector((0.005, 0.005, 0.003)), Vector(hi) - Vector((0.005, 0.005, 0)), 0.03, 0.012, STONE)
    for x0, y0, x1, y1 in ((-2.0, -1.5, 2.0, -0.98), (-2.0, 0.98, 2.0, 1.5), (-2.0, -0.98, -1.48, 0.98), (1.48, -0.98, 2.0, 0.98)):
        long = x1 - x0 > 1
        n = 5 if long else 3
        for i in range(n):
            lo = (x0 + (x1 - x0) * i / n + 0.004, y0, 0.53) if long else (x0, y0 + (y1 - y0) * i / n + 0.004, 0.53)
            hi = (x0 + (x1 - x0) * (i + 1) / n - 0.004, y1, 0.63) if long else (x1, y0 + (y1 - y0) * (i + 1) / n - 0.004, 0.63)
            S.block(k, lo, hi, 0.02, 0.006, SLATE)
    k.grid(lambda i, j: Vector((-1.56 + 3.12 * i / 16, -1.06 + 2.12 * j / 12, 0.44 + 0.006 * math.sin(i * 1.3 + j * 0.9))), 16, 12, "TN_Glass")
    for s in (-1, 1):
        k.box((s * 0.52 - 0.09, -1.45, 0.5), (s * 0.52 + 0.09, -1.2, 2.5), BEAM, 0.018)
        k.pole((s * 0.52, -1.32, 1.6), (s * 1.3, -1.25, 0.63), 0.05, BEAM, 9)
    k.box((-0.75, -1.47, 2.42), (0.75, -1.17, 2.6), BEAM, 0.02)
    for i in range(4):
        k.box((-0.42 + 0.21 * i + 0.003, -1.36, 0.7), (-0.42 + 0.21 * (i + 1) - 0.003, -1.29, 1.5), WOOD, 0.01)
    k.box((-0.43, -1.4, 0.8), (0.43, -1.27, 0.92), IRON, 0.01)
    k.box((-0.05, -1.41, 1.3), (0.05, -1.32, 3.1), IRON, 0.01)
    for j in range(16):
        k.box((-0.05, -1.45, 1.55 + 0.095 * j), (0.05, -1.4, 1.59 + 0.095 * j), RUST, 0.005)
    c = Vector((0.28, -1.55, 2.5))
    k.tube([c + Vector((math.cos(TAU * q / 24) * 0.38, 0, math.sin(TAU * q / 24) * 0.38)) for q in range(25)], 0.028, IRON, 8)
    for q in range(6):
        t = TAU * q / 6
        k.pole(c, c + Vector((math.cos(t) * 0.48, 0, math.sin(t) * 0.48)), 0.02, RUST, 7)
    k.pole(c, c + Vector((0, 0.3, 0)), 0.04, RUST, 10)
    k.box((1.62, -1.02, 0.6), (1.72, -0.92, 1.9), BONE, 0.006)
    for j in range(13):
        k.box((1.62, -1.026, 0.7 + 0.09 * j), (1.72 if j % 5 == 0 else 1.68, -1.02, 0.725 + 0.09 * j), DARK, 0)
    for i in range(10):
        D.tuft(k, (r.uniform(-1.4, 1.4), r.choice((-0.95, 0.95)), 0.42), 9, 0.5, i, (LEAF, REED)[i % 2])
    k.done()


@kit
def TW_SunSlab():
    """A dark slab on two stones, warm until midnight; somebody's mat, somebody's cup."""
    k = K("TW_SunSlab")
    for x in (-0.62, 0.62):
        S.block(k, (x - 0.2, -0.36, 0), (x + 0.2, 0.36, 0.28), 0.04, 0.018, STONE)
    S.block(k, (-1.0, -0.48, 0.28), (1.0, 0.48, 0.44), 0.04, 0.012, SLATE, 6)
    k.box((-0.85, -0.34, 0.44), (0.2, 0.34, 0.455), MAT, 0.004, rz(4))
    k.pole((-0.86, -0.3, 0.5), (-0.8, 0.32, 0.5), 0.055, REED, 10)
    k.turned((0.62, 0.16, 0.44), [(0.035, 0), (0.05, 0.03), (0.045, 0.08), (0.04, 0.08), (0.03, 0.03)], CLAY, 13)
    for i in range(5):
        D.stone(k, (-0.9 + 0.45 * i, -0.52 + 0.05 * (i % 2), 0.02), 0.06, i)
    for i in range(3):
        D.tuft(k, (-0.5 + 0.5 * i, 0.5, 0), 9, 0.22, i)
    k.done()
