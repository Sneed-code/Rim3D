"""TW_*: what stands about in faction towns. Things with a shape of their own in the sim: origin in the middle of their cells."""
import math
import random

from mathutils import Vector

import detail as D
from detail import flutes, orbits
from clan import basket, jar, thatch
from kit import (BARK, BONE, BOX, BURNT, CANE, CLAY, CLOTH, CONCRETE, DARK, DYE_BLACK, DYE_OCHRE, DYE_RED, DYE_WHITE, FIRE, FADED, GLASS, GOLD, GREEN, GREY, HIDE, IRON, LEAF, LOG, MARBLE, MAT, MUD, OCHRE, PEEL, RED, REED, ROPE, RUBBER, RUST, SLATE, STONE, TARP, TREAD, WARM, WHITE, WOOD, ZINC, K,
                 kit, rx, ry, rz)


@kit
def TW_Totem_A():
    """Three ancestors, one on the other's head, cut from one trunk."""
    k = K("TW_Totem_A")
    z = 0.0
    for i, (cut, high) in enumerate(((0.42, 0.98), (0.2, 0.86), (0.16, 0.74))):
        D.carved(k, 0, 0, z, z + cut, 0.2 - 0.012 * i, 3 + i, bands=("ring", "zig", "ring", "diamond"))
        z += cut
        D.carved(k, 0, 0.02, z, z + high, 0.17 - 0.012 * i, 30 + i, bands=("groove", "scale", "groove"))
        D.mask(k, (0, -0.10, z + high / 2), 0.42 - 0.03 * i, high, 0.17, 41 + i, fierce=0.6 + 0.4 * i)
        for s in (-1, 1):  # ears, and the cut lines behind them
            k.lump((s * (0.19 - 0.01 * i), -0.03, z + high * 0.56), (0.035, 0.06, 0.12), LOG, 0.1, i, 2)
            k.disc((s * (0.21 - 0.01 * i), -0.05, z + high * 0.44), (s, 0, 0), 0.035, 0.02, BONE, 12)
        z += high
    D.carved(k, 0, 0, z, z + 0.24, 0.17, 9, bands=("ring", "zig"), taper=0.2)
    k.skull((0, 0, z + 0.24), 1.5)
    for i in range(16):
        t = i * 0.393
        k.blade((math.cos(t) * 0.14, math.sin(t) * 0.14, z + 0.1), (math.cos(t), math.sin(t), 0.1), 0.3, 0.03, REED, 1.3, 4)
    for i in range(9):
        D.stone(k, (math.cos(i * 0.7) * 0.3, math.sin(i * 0.7) * 0.3, 0.02), 0.09 + 0.03 * (i % 3), i)
    k.done()


@kit
def TW_Totem_B():
    """The hornbill: it carries the dead over. Wings of cut feathers, a painted post."""
    k = K("TW_Totem_B")
    D.carved(k, 0, 0, 0, 1.0, 0.17, 21)
    D.carved(k, 0, 0.02, 1.0, 1.95, 0.14, 33, bands=("scale", "groove"))
    D.mask(k, (0, -0.08, 1.48), 0.4, 0.95, 0.16, 47, fierce=0.3)
    D.carved(k, 0, 0, 1.95, 2.7, 0.15, 25, taper=0.1)
    # The bird, cut from one log: body, neck and head run into each other, the bill bent, the casque on it.
    spine = [(0.30, 2.74, 0.05), (0.20, 2.80, 0.12), (0.06, 2.86, 0.155), (-0.07, 2.92, 0.145), (-0.16, 3.00, 0.105), (-0.21, 3.09, 0.088), (-0.27, 3.15, 0.092), (-0.33, 3.15, 0.078), (-0.38, 3.12, 0.045)]

    def body(i, j):
        t = min(j / 28 * 8, 7.999)
        n, f = int(t), t - int(t)
        f = f * f * (3 - 2 * f)
        y, z, rad = (spine[n][x] * (1 - f) + spine[n + 1][x] * f for x in range(3))
        y2, z2 = spine[min(8, n + 1)][0] - spine[max(0, n - 1)][0], spine[min(8, n + 1)][1] - spine[max(0, n - 1)][1]
        long = math.hypot(y2, z2)
        a = math.tau * i / 30
        rad *= 1 + 0.045 * math.sin(j * 1.9 + 3 * abs(math.sin(a / 2))) * (1 if j < 17 else 0.2)       # rows of cut feathers
        return Vector((math.cos(a) * rad, y - z2 / long * math.sin(a) * rad, z + y2 / long * math.sin(a) * rad * -1))

    def coat(i, j):
        if not D.paint_there(i * 0.02, 1, j * 0.03, 5, 0.8):
            return LOG
        return DYE_BLACK if j > 18 else DYE_WHITE if 14.5 < j < 18 + 0.6 * math.sin(i * 1.3) else LOG
    k.grid(body, 30, 28, coat, True, fine=True)
    for s, sheet, rad, pts in ((0, DYE_OCHRE, 0.05, [(0, -0.34 - 0.36 * t, 3.13 - 0.17 * t * t) for t in (0, 0.15, 0.3, 0.45, 0.6, 0.75, 0.9, 1)]), (1, DYE_RED, 0.036, [(0, -0.25 - 0.27 * t, 3.235 + 0.045 * math.sin(t * 3)) for t in (0, 0.2, 0.4, 0.6, 0.8, 1)])):
        n = len(pts) - 1

        def bill(i, j, pts=pts, n=n, rad=rad):
            p, a, w = Vector(pts[j]), math.tau * i / 16, rad * (1 - 0.86 * (j / n) ** 1.7)
            return p + Vector((math.cos(a) * w * 0.8, 0, math.sin(a) * w * 1.15))
        k.grid(lambda i, j, bill=bill: bill(-i, j), 16, n, lambda i, j, s=s, sheet=sheet: LOG if not D.paint_there(i * 0.02, s * 3, j * 0.07, 11, 0.8) else DYE_BLACK if s == 0 and abs(i % 8 - 0.0) < 0.35 else sheet, True, fine=True)
    for s in (-1, 1):
        k.disc((s * 0.088, -0.285, 3.165), (s, -0.25, 0), 0.026, 0.010, BONE, 16)
        k.disc((s * 0.093, -0.286, 3.165), (s, -0.25, 0), 0.013, 0.010, DYE_BLACK, 12)
        for row in range(3):  # the wings: one feather over the next, each with its quill and cut barbs
            for i in range(10 - row):
                a = Vector((s * (0.08 + 0.02 * i), 0.10 - 0.028 * row, 2.97 - i * 0.031))
                long = (0.98 - 0.06 * i) * (1, 0.62, 0.36)[row]
                w = Vector((s, 0.12, 0.36 - i * 0.135)).normalized()
                side = Vector((-w.z * s, 0, w.x * s)).normalized()
                wide = (0.052, 0.048, 0.044)[row]

                def feather(u, v, a=a, w=w, side=side, long=long, wide=wide, row=row, i=i):
                    t, x = v / 14, u / 4 - 1
                    half = wide * min(1, 0.45 + t * 2.2) * (1 - max(0, (t - 0.72) / 0.28) ** 2.2 * 0.93) * (1 + 0.05 * math.sin(v * 2.4 + i))
                    out = -0.012 - 0.013 * (1 - abs(x) ** 0.7) - 0.004 * math.sin((t * 26 + abs(x) * 2.5)) * (abs(x) > 0.2) - 0.05 * t * t
                    return a + w * long * t + side * half * x + Vector((0, out if 0 < u < 8 else -0.05 * t * t, 0))

                def tone(u, v, i=i, row=row, long=long):
                    if not D.paint_there(u * 0.012 + i, row, v / 14 * long, 7, 0.74):
                        return LOG
                    t = v / 14
                    return DYE_WHITE if t > 0.80 and row == 0 or row == 2 and i % 2 else DYE_BLACK if row != 1 or t > 0.55 else DYE_RED
                k.grid(lambda u, v, feather=feather, s=s: feather(u if s > 0 else 8 - u, v), 8, 14, lambda u, v, tone=tone, s=s: tone(u if s > 0 else 7 - u, v), fine=True)
                k.grid(lambda u, v, feather=feather, s=s: feather(8 - u if s > 0 else u, v) + Vector((0, 0.016 if 0 < u < 8 else 0, 0)), 8, 14, LOG)
    for i in range(7):
        w = Vector((math.sin((i - 3) * 0.2), 1, -0.42)).normalized()
        a, side = Vector((0, 0.22, 2.77)), w.cross(Vector((0, 0, 1))).normalized()
        k.plate([a - side * 0.02, a + w * 0.5 - side * 0.045, a + w * (0.60 - 0.02 * abs(i - 3)), a + w * 0.5 + side * 0.045, a + side * 0.02], 0.016, (DYE_BLACK, LOG, DYE_WHITE)[i % 3])
    for i in range(8):
        D.stone(k, (math.cos(i * 0.8) * 0.28, math.sin(i * 0.8) * 0.28, 0.02), 0.08 + 0.03 * (i % 3), i + 20)
    k.done()


@kit
def TW_SkinFrame():
    """A hide laced into a frame of poles, half scraped."""
    k = K("TW_SkinFrame")
    r = k.r
    for s in (-1, 1):
        k.pole((s * 0.44, 0.12, 0), (s * 0.40, -0.02, 1.85), 0.032, BARK, 8, 0.01)
        k.pole((s * 0.40, 0.44, 0), (s * 0.41, 0.0, 1.45), 0.026, BARK, 7)
    for z in (0.35, 1.7):
        k.pole((-0.49, 0.09 - 0.07 * z / 1.7, z), (0.49, 0.09 - 0.07 * z / 1.7, z), 0.028, BARK, 8, 0.01)
        for s in (-1, 1):
            k.tie((s * 0.42, 0.09 - 0.07 * z / 1.7, z), (1, 0, 0), 0.034, 4)
    out = [((0.27 + 0.06 * math.sin(t * 4 + 0.6) + 0.02 * math.sin(t * 9)) * math.cos(t), (0.50 + 0.08 * math.sin(t * 4 + 0.6)) * math.sin(t)) for t in [math.tau * i / 32 for i in range(32)]]

    def pt(i, j, back=0):
        x, z = out[(-i if back else i) % 32]
        f = j / 6
        return Vector((x * f, 0.05 - 0.02 * (z * f + 0.5) + 0.012 * math.sin(x * f * 14 + z * f * 9) + 0.006 * back, 1.03 + z * f))
    for back in (0, 1):
        k.grid(lambda i, j: pt(i, 6 - j, back) if j < 6 else pt(i, 0.02, back), 32, 6, lambda i, j: HIDE if j < 2 or (i // 5) % 3 else CLOTH, True)
    for i in range(0, 32, 2):
        x, z = out[i]
        f = min(0.41 / max(1e-3, abs(x)), 0.66 / max(1e-3, abs(z)))
        k.tube([(x, 0.05, 1.03 + z), (x * f, 0.045, 1.03 + z * f)], 0.004, ROPE, 4)
    k.box((0.1, -0.2, 0), (0.3, -0.12, 0.02), STONE, 0.006)
    for i in range(12):
        k.blade((r.uniform(-0.3, 0.3), r.uniform(-0.3, 0.0), 0.01), (r.uniform(-1, 1), r.uniform(-1, 1), 0.2), 0.08, 0.02, CLOTH, 0.3, 2)
    k.done()


@kit
def TW_SmokeRack():
    """Fish and meat over a slow fire, a roof of leaves to keep the smoke in."""
    k = K("TW_SmokeRack")
    r = k.r
    for x in (-0.42, 0.42):
        for y in (-0.4, 0.4):
            k.pole((x, y, 0), (x * 0.96, y * 0.9, 1.7), 0.03, BARK, 8, 0.01)
    for z, n in ((0.95, 9), (1.3, 9)):
        for y in (-0.38, 0.38):
            k.pole((-0.48, y, z), (0.48, y, z), 0.022, BARK, 7)
        for i in range(n):
            k.pole((-0.42 + i * 0.105, -0.44, z + 0.03), (-0.42 + i * 0.105, 0.44, z + 0.03), 0.012, CANE, 6)
        for i in range(12):
            x, y = r.uniform(-0.36, 0.36), r.uniform(-0.32, 0.32)
            k.lump((x, y, z + 0.055), (0.04, 0.13, 0.018), (BURNT, HIDE, RED)[i % 3], 0.3, i, 2)
    for i in range(46):
        x, y = r.uniform(-0.5, 0.5), r.uniform(-0.1, 0.1)
        k.blade((x, y, 1.86 + r.uniform(0, 0.06)), (r.uniform(-0.2, 0.2), 1 if i % 2 else -1, -0.35), r.uniform(0.45, 0.62), 0.08, (REED, LEAF, REED)[i % 3], 0.25, 4)
    k.pole((-0.55, 0, 1.82), (0.55, 0, 1.82), 0.03, BARK, 8)
    for i in range(10):
        D.stone(k, (math.cos(i * 0.63) * 0.3, math.sin(i * 0.63) * 0.3, 0.02), 0.075, i + 60, BURNT if i % 3 == 0 else STONE)
    for i in range(5):
        t = i * 1.3
        k.pole((math.cos(t) * 0.26, math.sin(t) * 0.26, 0.05), (-math.cos(t) * 0.08, -math.sin(t) * 0.08, 0.13), 0.03, BURNT if i % 2 else BARK, 7)
    for i in range(12):
        k.lump((r.gauss(0, 0.08), r.gauss(0, 0.08), 0.06), (0.03, 0.03, 0.02), FIRE if i % 3 == 0 else BURNT, 0.5, i, 1)
    k.done()


@kit
def TW_Pen():
    """Three metres by two of wattle: the pigs' yard, a trough, straw, a lean-to of leaves at the back."""
    k = K("TW_Pen")
    r = k.r

    def run(a, b, high=0.95):
        a, b = Vector((*a, 0)), Vector((*b, 0))
        n = max(2, round((b - a).length / 0.27))
        d = (b - a).normalized()
        side = Vector((-d.y, d.x, 0))
        for i in range(n + 1):
            p = a.lerp(b, i / n)
            k.pole(p, p + Vector((r.uniform(-0.02, 0.02), 0, high + r.uniform(-0.05, 0.16))), 0.024, BARK, 7)
        for j in range(11):
            z = 0.06 + j * 0.08
            k.tube([a.lerp(b, i / (n * 2)) + side * (0.03 * math.cos(math.pi * (i / 2 + j)) if i % 2 == 0 else 0) + Vector((0, 0, z + r.uniform(-0.008, 0.008))) for i in range(n * 2 + 1)], 0.021, (BARK, CANE)[j % 4 == 0], 6)
    run((-1.42, -0.92), (0.35, -0.92))
    run((1.0, -0.92), (1.42, -0.92))
    run((-1.42, 0.92), (1.42, 0.92))
    run((-1.42, -0.92), (-1.42, 0.92))
    run((1.42, -0.92), (1.42, 0.92))
    for z in (0.3, 0.62):  # the gate
        k.pole((0.36, -0.95, z), (0.99, -0.95, z + 0.05), 0.022, BARK, 7)
    k.pole((0.4, -0.96, 0.2), (0.95, -0.96, 0.75), 0.02, BARK, 7)
    k.box((-0.95, -0.72, 0.06), (0.0, -0.44, 0.26), LOG, 0.03)
    k.box((-0.9, -0.67, 0.2), (-0.05, -0.49, 0.265), MUD, 0)
    for x in (-1.38, -0.2):
        k.pole((x, 0.0, 0), (x, 0.0, 1.35), 0.035, BARK, 8)
        k.pole((x, 0.92, 0), (x, 0.92, 1.1), 0.035, BARK, 8)
        k.pole((x, -0.12, 1.36), (x, 1.02, 1.08), 0.03, BARK, 7)
    for i in range(70):
        x, t = r.uniform(-1.5, -0.1), r.uniform(0, 1)
        k.blade((x, 0.95 - 0.75 * t, 1.12 + 0.2 * t + 0.03), (r.uniform(-0.15, 0.15), -1, 0.16), r.uniform(0.35, 0.5), 0.09, (REED, REED, LEAF)[i % 3], 0.2, 3)
    for i in range(90):
        k.blade((r.uniform(-1.3, 1.3), r.uniform(-0.8, 0.8), 0.01), (r.uniform(-1, 1), r.uniform(-1, 1), 0.15), r.uniform(0.1, 0.25), 0.012, REED, 0.3, 2)
    k.done()


@kit
def TW_ToolRack():
    """Paddles, digging sticks and fish spears stood in a rail, a grindstone at its foot."""
    k = K("TW_ToolRack")
    r = k.r
    for x in (-0.42, 0.42):
        k.pole((x, 0, 0), (x, 0, 1.35), 0.04, BARK, 8, 0.01)
    for y in (-0.05, 0.05):
        k.pole((-0.48, y, 1.18), (0.48, y, 1.18), 0.02, CANE, 7)
    for i in range(7):
        x = -0.33 + i * 0.11
        a, b = Vector((x, -0.2 + 0.4 * (i % 2), 0.02)), Vector((x + r.uniform(-0.05, 0.05), 0.06 - 0.12 * (i % 2), r.uniform(1.6, 2.1)))
        k.pole(a, b, 0.014, LOG, 7)
        w = (b - a).normalized()
        if i % 3 == 0:
            k.lump(b, (0.075, 0.014, 0.22), LOG, 0.04, i, 3)
        elif i % 3 == 1:
            for s in (-1, 0, 1):
                k.pole(b - w * 0.05, b + w * 0.2 + Vector((s * 0.035, 0, 0)), 0.005, GREY, 5)
        else:
            k.plate([b + Vector((-0.05, 0, -0.02)), b + Vector((0.09, 0, 0.0)), b + Vector((0.07, 0, 0.1)), b + Vector((-0.02, 0, 0.06))], 0.016, STONE)
            k.tie(b, w, 0.018, 4)
    k.disc((0.2, -0.3, 0.09), (0.1, 0.05, 1), 0.17, 0.12, STONE, 20)
    k.lump((0.2, -0.3, 0.19), (0.07, 0.05, 0.05), STONE, 0.2, 3)
    basket(k, (-0.26, -0.3, 0), 0.15, 0.2)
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


@kit
def TW_BurnBarrel():
    """A steel drum with holes knocked in it, burnt black and grey at the top, charred timber and embers inside."""
    k = K("TW_BurnBarrel")
    r = k.r
    D.drum(k, (0, 0, 0.09), BURNT, None, 0.29, 0.84, 3, False)
    k.turned((0, 0, 0.09), [(0.27, 0.10), (0.272, 0.80)], BURNT, 24)
    for i in range(14):  # knocked in with a pick: torn lips, dark, a little glow low down
        t, z = i * 2.4, 0.18 + 0.36 * ((i * 0.37) % 1)
        c, w = Vector((math.cos(t) * 0.283, math.sin(t) * 0.283, z + 0.09)), Vector((math.cos(t), math.sin(t), 0))
        k.disc(c, w, 0.02 + 0.008 * (i % 3), 0.012, FIRE if z < 0.3 else RUBBER, 5)
        side = Vector((-w.y, w.x, 0))
        for q in (-1, 1):
            k.plate([c + side * q * 0.02 + Vector((0, 0, -0.022)), c + side * q * 0.02 + Vector((0, 0, 0.022)), c + side * q * 0.034 + w * 0.02], 0.004, BURNT)
    k.lump((0, 0, 0.72), (0.25, 0.25, 0.08), BURNT, 0.8, 4, 3)
    for i in range(16):
        t, d = r.uniform(0, 6.28), 0.22 * math.sqrt(r.random())
        k.lump((math.cos(t) * d, math.sin(t) * d, 0.78), (0.035, 0.03, 0.025), FIRE if i % 3 == 0 else BURNT, 0.6, i, 1)
    for i in range(6):
        t = r.uniform(0, 6.28)
        a, b = Vector((math.cos(t) * 0.16, math.sin(t) * 0.16, 0.66)), Vector((math.cos(t + 2.5) * 0.21, math.sin(t + 2.5) * 0.21, 0.95 + r.uniform(0, 0.13)))
        k.box((-0.028, -0.02, 0), (0.028, 0.02, (b - a).length), BURNT if i % 3 else WOOD, 0.004, (b - a).to_track_quat("Z", "X").to_matrix(), (0, 0, 0))
        k.bm.verts.ensure_lookup_table()
        for v in k.bm.verts[-24:]:
            v.co += a
    for i in range(3):
        t = i / 3 * 6.283
        k.box((math.cos(t) * 0.2 - 0.1, math.sin(t) * 0.2 - 0.06, 0), (math.cos(t) * 0.2 + 0.1, math.sin(t) * 0.2 + 0.06, 0.09), CONCRETE, 0.008, rz(math.degrees(t)))
    k.pole((0.36, 0.05, 0), (0.27, 0.0, 1.02), 0.008, RUST, 6)
    for i in range(9):
        D.stone(k, (r.uniform(-0.4, 0.4), r.uniform(-0.4, 0.4), 0), r.uniform(0.015, 0.04), i, BURNT)
    k.done()


@kit
def TW_OilDrums():
    k = K("TW_OilDrums")
    for i, (x, y, what) in enumerate(((-0.23, 0.22, RUST), (0.25, 0.2, BOX), (-0.2, -0.26, OCHRE))):
        D.drum(k, (x, y, 0), what, rz(50 * i), seed=i)
    D.drum(k, (0.0, 0.42, 1.13), GREEN, rx(90), seed=6)
    D.can(k, (0.27, -0.28, 0), GREEN, 25)
    D.cable(k, [(-0.2, -0.26, 0.88), (0.05, -0.45, 0.5), (0.3, -0.42, 0.03)], 0.014, RUBBER, 0.02, 2)
    k.pole((-0.15, -0.3, 0.86), (-0.15, -0.3, 1.1), 0.02, GREY, 8)
    k.tube([(-0.15, -0.3, 1.1), (-0.15, -0.42, 1.12), (-0.15, -0.46, 1.05)], 0.016, GREY, 8)
    for i in range(3):
        D.tuft(k, (0.4 - 0.4 * i, -0.4, 0), 8, 0.2, i)
    k.done()


@kit
def TW_CrateStack():
    """Whatever came in last: crates on a pallet, sacks, a net over it."""
    k = K("TW_CrateStack")
    for i in range(5):
        k.box((-0.46, -0.44 + i * 0.19, 0.09), (0.46, -0.32 + i * 0.19, 0.115), WOOD, 0.003)
    for x in (-0.4, 0.0, 0.4):
        k.box((x - 0.04, -0.44, 0), (x + 0.04, 0.44, 0.09), WOOD, 0.004)
    D.crate(k, (-0.2, 0.1, 0.115), (0.5, 0.62, 0.42), 1)
    D.crate(k, (0.26, 0.14, 0.115), (0.36, 0.5, 0.36), -3, GREEN, 4, RUST)
    D.crate(k, (-0.16, 0.12, 0.55), (0.46, 0.5, 0.36), -7, PEEL)
    D.crate(k, (-0.2, 0.1, 0.92), (0.34, 0.34, 0.26), 14)
    D.sack(k, (0.26, 0.2, 0.48), (0.18, 0.2, 0.34), CLOTH, 3)
    D.sack(k, (0.12, -0.3, 0.115), (0.17, 0.13, 0.34), CLOTH, 5)
    D.sack(k, (0.36, -0.28, 0.115), (0.15, 0.12, 0.3), TARP, 6)
    for x in (-0.3, 0.0):
        D.rope(k, (x, -0.22, 0.55), (x, 0.42, 0.55), -0.18, 0.007)
    D.can(k, (-0.32, -0.33, 0.115), OCHRE, 10, 0.9)
    k.done()


@kit
def TW_Workbench():
    """An engine on a bench made of two drums and a door, under a sheet on four poles. Two metres by one."""
    k = K("TW_Workbench")
    r = k.r
    for x in (-0.68, 0.68):
        D.drum(k, (x, 0.05, 0), (RUST, GREEN)[x > 0], None, 0.24, 0.8, int(x > 0))
    k.box((-0.95, -0.36, 0.8), (0.95, 0.42, 0.86), PEEL, 0.008)
    k.box((-0.32, -0.16, 0.86), (0.28, 0.2, 1.14), IRON, 0.03)
    for i in range(4):
        x = -0.24 + i * 0.145
        k.box((x - 0.05, -0.13, 1.13), (x + 0.05, 0.05, 1.25), GREY, 0.012)
        k.tube([(x, -0.13, 1.2), (x, -0.24, 1.19), (x + 0.02, -0.27, 1.06), (0.3, -0.27, 1.0)], 0.022, RUST, 9)
        for z in range(5):
            k.box((x - 0.056, -0.136, 1.14 + z * 0.021), (x + 0.056, 0.056, 1.147 + z * 0.021), IRON, 0.001)
    k.disc((-0.35, 0.02, 0.99), (1, 0, 0), 0.12, 0.04, RUST, 20)
    k.disc((0.32, 0.02, 1.02), (1, 0, 0), 0.07, 0.05, GREY, 16)
    for i in range(8):
        x, y = r.choice((r.uniform(-0.9, -0.45), r.uniform(0.45, 0.9))), r.uniform(-0.3, 0.3)
        k.box((x - 0.09, y - 0.01, 0.865), (x + 0.09, y + 0.01, 0.88), GREY, 0.003, rz(r.uniform(0, 180)))
    D.can(k, (0.75, 0.25, 0.86), RED, 30, 0.6)
    k.turned((0.62, -0.18, 0.86), [(0.06, 0), (0.08, 0.1), (0.075, 0.1), (0.055, 0.01)], ZINC, 14)
    for x in (-0.94, 0.94):
        for y, h in ((-0.4, 2.45), (0.42, 2.15)):
            k.pole((x, y, 0), (x, y, h), 0.025, RUST, 8)
    from pirate import sheet as ribbed
    n = len(k.bm.verts)
    ribbed(k, -1.1, 0.1, 0, 1.2, 0.0, IRON)
    ribbed(k, 0.0, 1.1, 0, 1.12, 0.012, OCHRE)
    k.bm.verts.ensure_lookup_table()
    m = rx(-20)
    for v in k.bm.verts[n:]:
        q = m @ Vector((v.co.x, v.co.z - 0.6, -v.co.y))
        v.co = q + Vector((0, 0.0, 2.33))
    D.chain(k, (0.0, 0.0, 2.3), (0.0, 0.0, 1.35), 0, 0.03)
    k.tyre((-0.55, -0.42, 0.29), (0.2, -1, 0.25), 0.28, 0.08)
    D.bent(k, (0.2, -0.36, 0.3), 0.5, 0.5, RUST, rx(-16), 5, 0.2)
    k.done()


@kit
def TW_Technical():
    """The gang's truck, two metres by five, nose to -Y: plate and mesh welded over it, a rack of cans, a gun nobody has oiled."""
    k = K("TW_Technical")
    wheel, zf = 0.4, 0.55
    for s in (-1, 1):
        for y in (-1.55, 1.45):
            k.tyre((s * 0.78, y, wheel), (1, 0, 0), wheel, 0.13)
            k.disc((s * 0.84, y, wheel), (1, 0, 0), 0.2, 0.12, OCHRE, 16)
            k.bolts([(s * 0.9, y + math.cos(t) * 0.12, wheel + math.sin(t) * 0.12) for t in [math.pi * i / 3 for i in range(6)]], (s, 0, 0), 0.016)
            # The arch over it.
            for i in range(7):
                a, b = math.radians(10 + i * 160 / 7), math.radians(10 + (i + 1) * 160 / 7)
                k.plate([(s * 0.62, y + math.cos(a) * 0.52, wheel + math.sin(a) * 0.52), (s * 0.97, y + math.cos(a) * 0.52, wheel + math.sin(a) * 0.52),
                         (s * 0.97, y + math.cos(b) * 0.52, wheel + math.sin(b) * 0.52), (s * 0.62, y + math.cos(b) * 0.52, wheel + math.sin(b) * 0.52)], 0.012, RUST)
    k.box((-0.55, -2.2, 0.42), (0.55, 2.3, zf), BURNT, 0.02)
    k.box((-0.8, -2.1, 0.8), (0.8, -0.95, 1.12), OCHRE, 0.05)      # the bonnet
    k.box((-0.84, -0.98, zf), (0.84, 0.35, 1.15), OCHRE, 0.04)     # the cab
    k.box((-0.76, -0.62, 1.15), (0.76, 0.32, 1.78), OCHRE, 0.07)
    k.box((-0.66, -0.68, 1.22), (0.66, -0.6, 1.66), GLASS, 0.02, rx(-14))
    for s in (-1, 1):
        k.box((min(s * 0.74, s * 0.775), -0.45, 1.2), (max(s * 0.74, s * 0.775), 0.2, 1.62), GLASS, 0.01)
        for i in range(4):
            k.pole((s * 0.79, -0.42 + i * 0.2, 1.17), (s * 0.79, -0.42 + i * 0.2, 1.66), 0.012, RUST, 6)
        k.box((min(s * 0.84, s * 0.88), -0.75, 0.62), (max(s * 0.84, s * 0.88), 0.25, 1.05), RUST, 0.01, rx(s * 1.5))
        k.bolts([(s * 0.88, y, z) for y in (-0.68, -0.25, 0.18) for z in (0.68, 1.0)], (s, 0, 0), 0.018)
        k.box((min(s * 0.92, s * 1.0), -0.7, 1.32), (max(s * 0.92, s * 1.0), -0.62, 1.52), GREY, 0.01)
        k.pole((s * 0.8, -0.66, 1.25), (s * 0.96, -0.66, 1.4), 0.012, GREY, 6)
        k.disc((s * 0.56, -2.12, 0.93), (0, 1, 0), 0.11, 0.05, GREY, 16)
        k.disc((s * 0.56, -2.15, 0.93), (0, 1, 0), 0.09, 0.02, GLASS, 16)
        k.box((min(s * 0.84, s * 0.9), 0.4, 0.72), (max(s * 0.84, s * 0.9), 2.3, 1.22), (GREEN, RUST)[s > 0], 0.01)
        k.box((min(s * 0.9, s * 0.92), 0.7, 0.8), (max(s * 0.9, s * 0.92), 1.3, 1.3), IRON, 0.004, rx(4))
    for i in range(9):
        k.box((-0.4 + i * 0.1 - 0.015, -2.13, 0.66), (-0.4 + i * 0.1 + 0.015, -2.08, 1.05), GREY, 0.004)
    k.box((-0.95, -2.34, 0.5), (0.95, -2.16, 0.68), RUST, 0.02)     # a ram: a girder with teeth
    for i in range(7):
        k.pole((-0.84 + i * 0.28, -2.3, 0.59), (-0.84 + i * 0.28, -2.62, 0.55), 0.035, RUST, 7, 0, 0.1)
    k.box((-0.84, 0.36, 0.66), (0.84, 2.3, 0.74), TREAD, 0.006)
    k.box((-0.84, 2.26, 0.74), (0.84, 2.32, 1.2), OCHRE, 0.01, rx(3))
    for x in (-0.7, 0.7):  # hoop and gun
        k.pole((x, 0.45, 0.74), (x * 0.94, 0.45, 1.95), 0.03, RUST, 8)
    k.pole((-0.68, 0.45, 1.95), (0.68, 0.45, 1.95), 0.03, RUST, 8)
    k.pole((0, 1.2, 0.74), (0, 1.2, 1.75), 0.045, GREY, 10)
    k.box((-0.07, 0.85, 1.75), (0.07, 1.6, 1.93), BURNT, 0.015)
    k.pole((0, 0.9, 1.86), (0, -0.35, 1.93), 0.022, BURNT, 10)
    k.box((-0.32, 0.72, 1.6), (0.32, 0.75, 2.2), RUST, 0.008)
    k.box((0.07, 1.0, 1.72), (0.28, 1.3, 1.92), GREEN, 0.01)
    for i in range(3):
        D.can(k, (-0.55 + 0.05 * i, 2.05 - i * 0.24, 0.74), (GREEN, OCHRE, RED)[i], 8 * i, 0.95)
    D.crate(k, (0.45, 1.9, 0.74), (0.5, 0.45, 0.36), 6)
    k.tyre((0.0, 0.0, 1.88), (0.05, 0.1, 1), 0.36, 0.1)
    k.box((-0.55, -0.5, 1.79), (0.6, 0.25, 1.82), RUST, 0.006)
    D.scraps(k, 3, (-0.7, 0.7, 0.82, 1.1), 2.11, 5, size=(0.14, 0.26))
    k.skull((0, -2.2, 1.12), 1.4)
    D.rag(k, 0.72, 1.3, 1.9, 2.75, 2.2, RED, 5, 4, 0.1, 2, (0, 1, 0))
    k.pole((0.8, 2.2, 0.7), (0.8, 2.2, 2.8), 0.015, GREY, 6)
    D.cable(k, [(-0.4, -1.0, 1.13), (-0.2, -1.5, 1.14), (0.3, -1.9, 1.13)], 0.012, RUBBER, 0.02)
    k.done()


@kit
def TW_ScrapSeats():
    """Round the fire: a car's seat, a drum, a crate, what was drunk."""
    k = K("TW_ScrapSeats")
    k.box((-0.46, -0.3, 0.12), (0.16, 0.2, 0.32), HIDE, 0.05)
    k.box((-0.46, 0.12, 0.26), (0.16, 0.26, 0.86), HIDE, 0.05, rx(-10))
    for x in (-0.36, -0.15, 0.06):
        k.box((x - 0.08, -0.31, 0.16), (x + 0.08, 0.14, 0.335), CLOTH, 0.04)
        k.box((x - 0.08, 0.10, 0.36), (x + 0.08, 0.2, 0.8), CLOTH, 0.04, rx(-10))
    for x in (-0.4, 0.1):
        k.box((x - 0.03, -0.26, 0), (x + 0.03, 0.24, 0.13), RUST, 0.006)
    D.crate(k, (0.33, 0.0, 0), (0.28, 0.32, 0.36), 8, PEEL)
    D.bottle(k, (0.28, -0.04, 0.37))
    D.bottle(k, (0.37, 0.05, 0.37), 0.9, GLASS)
    D.bottle(k, (-0.1, -0.42, 0.036), 1, GREEN, rz(40) @ rx(90))
    k.turned((0.34, -0.1, 0.37), [(0.036, 0), (0.038, 0.1), (0.034, 0.1), (0.032, 0.01)], ZINC, 12)
    k.done()


@kit
def TW_LightMast():
    """A mast of scaffold tube in a tyre full of concrete: floodlights that are off by day, horns, a siren, flags of rag."""
    k = K("TW_LightMast")
    r = k.r
    k.tyre((0, 0, 0.12), (0, 0, 1), 0.44, 0.2)
    k.tyre((0.02, 0.01, 0.34), (0.03, 0, 1), 0.40, 0.18)
    k.disc((0, 0, 0.22), (0, 0, 1), 0.3, 0.42, CONCRETE, 18)
    k.pole((0, 0, 0.1), (0.05, 0.02, 6.6), 0.042, RUST, 12)
    for i in range(3):
        t = 0.5 + i * 2.094
        k.pole((math.cos(t) * 0.42, math.sin(t) * 0.42, 0.42), (math.cos(t) * 0.03, math.sin(t) * 0.03, 2.5), 0.024, (RUST, GREY)[i % 2], 9)
        k.box((math.cos(t) * 0.05 - 0.04, math.sin(t) * 0.05 - 0.04, 2.42), (math.cos(t) * 0.05 + 0.04, math.sin(t) * 0.05 + 0.04, 2.52), GREY, 0.01)
    for i in range(14):
        k.pole((-0.17, -0.02, 0.8 + i * 0.36), (0.2, 0.0, 0.8 + i * 0.36), 0.011, RUST, 6)
    for z, w in ((5.6, 0.62), (6.35, 0.5)):
        k.pole((-w, 0.0, z), (w, 0.02, z + 0.02), 0.028, RUST, 9)
        for s in (-1, 1):
            k.pole((s * w * 0.8, 0, z), (0.04, 0, z - 0.42), 0.013, GREY, 6)
    for i, (x, z, turn, tip) in enumerate(((-0.52, 5.48, -30, 28), (0.0, 5.44, 8, 36), (0.5, 5.5, 40, 24), (-0.36, 6.5, 160, 26), (0.38, 6.5, 200, 30))):
        m, o = rz(turn) @ rx(tip), Vector((x, -0.03, z))
        w, h = ((0.17, 0.12), (0.13, 0.13))[i % 2]
        k.box(o + Vector((-w, -0.14, -h)), o + Vector((w, 0.0, h)), (IRON, OCHRE, GREY)[i % 3], 0.02, m, o)
        k.box(o + Vector((-w + 0.02, -0.15, -h + 0.02)), o + Vector((w - 0.02, -0.138, h - 0.02)), GLASS, 0.004, m, o)
        for j in range(4):
            k.box(o + Vector((-w, -0.162, -h + 0.04 + j * h * 0.52)), o + Vector((w, -0.152, -h + 0.05 + j * h * 0.52)), RUST, 0, m, o)
        for j in range(5):
            k.box(o + Vector((-w + 0.02 + j * w * 0.45, 0.0, -h + 0.02)), o + Vector((-w + 0.03 + j * w * 0.45, 0.04, h - 0.02)), DARK, 0, m, o)
    for t in (20, 140, 260):  # horns
        m = rz(t)
        k.turned((0.04, 0.02, 4.75), [(0.03, 0.05), (0.04, 0.16), (0.08, 0.26), (0.17, 0.34), (0.18, 0.35), (0.15, 0.33), (0.03, 0.2)], (GREY, PEEL, ZINC)[t % 3], 18, m @ rx(82))
    k.lump((0.05, 0.02, 6.68), (0.07, 0.07, 0.09), RED, 0, 0, 2)
    pts = [(0.045, -0.05, 0.5), (0.05, -0.06, 1.7), (0.06, -0.05, 2.9), (0.07, -0.05, 4.4), (0.06, -0.05, 5.5)]
    for i in range(3):
        D.cable(k, [(x + 0.018 * i, y - 0.01 * i, z) for x, y, z in pts], 0.009, (RUBBER, RUBBER, RED)[i], 0.02, i)
    k.box((-0.13, -0.14, 1.25), (0.13, -0.04, 1.65), GREEN, 0.012)
    k.box((-0.10, -0.15, 1.36), (0.02, -0.138, 1.6), RUST, 0.004)
    for i in range(4):
        k.tube([(math.cos(t) * (0.5 - 0.02 * i), math.sin(t) * (0.5 - 0.02 * i), 0.03 + 0.012 * i + 0.01 * math.sin(3 * t)) for t in [math.tau * j / 24 for j in range(22)]], 0.011, RUBBER, 6)
    for i in range(6):
        z = 3.0 + 0.24 * i
        D.rag(k, 0.06, 0.06 + r.uniform(0.2, 0.42), z - 0.16, z, 0.02, (RED, FADED, CLOTH)[i % 3], i, 2, 0.06, 1)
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
def cloth(k, wide, z0, z1, y, seed=0, folds=4, sheet=RED):
    """A long crimson cloth that has hung out for years: folds, its hem worn, two woven bands, the ring woven into it.
    Its middle at x = 0."""
    nx, nz = 24, 40

    def at(u, z, out=0.0):
        d = (z1 - z) / (z1 - z0)
        f = 0.028 * d ** 0.6 * math.sin(math.tau * folds * u + 0.8 * math.sin(d * 3 + seed)) + 0.05 * d * math.sin(d * 2.2 + seed)
        return Vector((wide * (u - 0.5) * (1 - 0.05 * d), y + f - out, z))

    def low(u):
        return z0 + 0.03 * abs(math.sin(u * 23 + seed)) + 0.05 * max(0, math.sin(u * 5 + seed * 2)) ** 4

    def kind(i, j):
        if i in (1, 22) or j in (1, 38):
            return GOLD
        return sheet
    for back in (0, 1):
        def pt(i, j, back=back):
            u = (i if back else nx - i) / nx
            return at(u, z1 + (low(u) - z1) * j / nz, -0.004 * back)
        k.grid(pt, nx, nz, kind)
    c, r = z1 - (z1 - z0) * 0.40, wide * 0.36

    def lie(u, v):  # the emblem, woven in: it lies in the folds
        q = [at(0.5 + (u + a) / wide, c + v + b, 0.004) for a, b in ((0, 0), (0.004, 0), (0, 0.004))]
        return q[0], (q[1] - q[0]).cross(q[2] - q[0]).normalized()
    k.emblem((0, 0, 0), r, kind="cloth", tris=2500, on=lie)


@kit
def TW_Monument():
    """The middle of the square: worn steps, a coffered stone with reliefs, two rings with worlds on them, the mark."""
    k = K("TW_Monument")
    r = k.r
    for h0, h1, d in ((0, 0.16, 1.47), (0.16, 0.32, 1.24)):
        n = 4
        for i in range(n):
            for j in range(n):
                if 0 < i < n - 1 and 0 < j < n - 1:
                    continue
                a, b = -d + 2 * d * i / n, -d + 2 * d * j / n
                k.box((a + 0.003, b + 0.003, h0), (a + 2 * d / n - 0.003, b + 2 * d / n - 0.003, h1 + r.uniform(-0.005, 0.003)), MARBLE, 0.014)
        k.box((-d + 0.05, -d + 0.05, h0), (d - 0.05, d - 0.05, h1 - 0.01), CONCRETE, 0)
    k.box((-0.78, -0.78, 0.32), (0.78, 0.78, 1.3), MARBLE, 0.0)

    def side():
        D.moulding(k, -0.78, 0.78, [(0.16, 0.32), (0.16, 0.38), (0.12, 0.40), (0.10, 0.45), (0.04, 0.48), (0.02, 0.52)], MARBLE, mitre=True)
        D.coffer(k, -0.72, 0.72, 0.52, 1.10, 0.015, MARBLE, SLATE, 3, 0.03, 0.014)
        for q in (-1, 1):
            for i in range(4):
                D.arc(k, (q * 0.40, 0.66), 0.06 + 0.055 * i, 10, 170, 0.016, 0.015, 0.034, GOLD if i % 2 else MARBLE)
        for row in range(4):
            x = -0.16
            while x < 0.14:
                w = r.uniform(0.015, 0.05)
                k.box((x, -0.026, 0.68 + row * 0.08), (min(x + w, 0.17), -0.01, 0.705 + row * 0.08), GOLD, 0)
                x += w + 0.01
        D.dentils(k, -0.8, 0.8, 1.12, 1.19, 0.0, 0.10, MARBLE, 0.1)
        D.moulding(k, -0.78, 0.78, [(0.02, 1.10), (0.06, 1.12), (0.06, 1.19), (0.13, 1.22), (0.17, 1.25), (0.17, 1.33), (0.12, 1.37), (-0.2, 1.40)], WHITE, mitre=True)
        k.box((-0.92, -0.176, 1.28), (0.92, -0.165, 1.295), GOLD, 0)
    for t in (0, 90, 180, 270):
        k.place(side, t, rz(t) @ Vector((0, -0.78, 0)))
    k.box((-0.8, -0.8, 1.25), (0.8, 0.8, 1.40), WHITE, 0.02)
    k.turned((0, 0, 1.4), [(0.46, 0), (0.44, 0.06), (0.30, 0.10), (0.17, 0.2), (0.13, 0.36), (0.15, 0.44), (0.24, 0.48), (0.24, 0.53), (0.12, 0.58), (0.09, 0.7)], WHITE, 28)
    k.turned((0, 0, 1.4), [(0.18, 0.21), (0.19, 0.235), (0.165, 0.26)], GOLD, 28)
    c = Vector((0, 0, 3.05))
    for tilt, rad, thick, what in ((0, 1.08, 0.05, GOLD), (58, 0.93, 0.035, WHITE), (118, 0.80, 0.028, GOLD)):
        m = ry(tilt) @ rx(12)
        k.tube([c + m @ Vector((math.cos(t) * rad, 0, math.sin(t) * rad)) for t in [2 * math.pi * i / 64 for i in range(65)]], thick, what, 12)
        for i in range(24):  # marks along it
            t = math.tau * i / 24
            k.lump(c + m @ Vector((math.cos(t) * rad, 0, math.sin(t) * rad)), (thick * 1.22,) * 3, what, 0, 0, 1)
        t = 0.7 + tilt
        k.lump(c + m @ Vector((math.cos(t) * rad, 0, math.sin(t) * rad)), (0.12,) * 3, (WHITE, GOLD, STONE)[tilt // 58], 0, 0, 3)
    k.emblem(c + Vector((0, -0.03, 0.04)), 0.40, tris=9000, both=True)
    k.pole((0, 0, 2.08), (0, 0, 2.6), 0.05, GOLD, 12)
    for i in range(5):
        D.tuft(k, (r.choice((-1, 1)) * 1.47, r.uniform(-1.3, 1.3), 0), 8, 0.12, i)
    k.done()


@kit
def TW_LampPylon():
    """A street lamp: a stepped foot, a fluted post, two arms with a lantern each."""
    k = K("TW_LampPylon")
    k.box((-0.26, -0.26, 0), (0.26, 0.26, 0.12), CONCRETE, 0.02)
    k.box((-0.2, -0.2, 0.12), (0.2, 0.2, 0.62), WHITE, 0.02)

    def side():
        D.coffer(k, -0.17, 0.17, 0.16, 0.58, 0.0, WHITE, SLATE, 2, 0.025, 0.01)
        D.arc(k, (0, 0.37), 0.06, 0, 360, 0.016, 0.0, 0.018, GOLD, 20)
    for t in (0, 90, 180, 270):
        k.place(side, t, rz(t) @ Vector((0, -0.2, 0)))
    k.turned((0, 0, 0.62), [(0.2, 0), (0.18, 0.04), (0.11, 0.07), (0.085, 0.14), (0.075, 0.2)], WHITE, 20)
    k.turned((0, 0, 0.76), [(0.095, 0), (0.105, 0.02), (0.095, 0.04)], GOLD, 20)
    k.pole((0, 0, 0.8), (0, 0, 3.3), 0.05, WHITE, 16, 0, 0.8)
    for i in range(10):
        t = math.tau * i / 10
        k.pole((math.cos(t) * 0.052, math.sin(t) * 0.052, 0.86), (math.cos(t) * 0.043, math.sin(t) * 0.043, 2.9), 0.012, WHITE, 5)
    for z in (1.9, 2.92):
        k.turned((0, 0, z), [(0.06, 0), (0.08, 0.02), (0.08, 0.05), (0.06, 0.07)], GOLD, 18)
    for s in (-1, 1):  # arms: two curves and a small ring in the crook
        k.tube([(0, 0, 3.0), (s * 0.14, 0, 3.02), (s * 0.28, 0, 3.12), (s * 0.40, 0, 3.27), (s * 0.52, 0, 3.32), (s * 0.60, 0, 3.27)], 0.02, WHITE, 9)
        k.tube([(0, 0, 3.24), (s * 0.12, 0, 3.27), (s * 0.24, 0, 3.24), (s * 0.31, 0, 3.17)], 0.012, GOLD, 7)
        D.arc(k, (s * 0.17, 3.14), 0.055, 0, 360, 0.014, -0.012, 0.012, GOLD, 20)
        k.place(lambda: D.lantern(k, (0, 0.17 * 1.35, 0), 1.35), 0, (s * 0.60, 0, 3.27))
    k.turned((0, 0, 3.3), [(0.05, 0), (0.085, 0.03), (0.05, 0.08), (0.03, 0.12)], WHITE, 16)
    k.lump((0, 0, 3.5), (0.07,) * 3, GOLD, 0, 0, 3)
    k.box((-0.055, -0.215, 0.2), (0.055, -0.2, 0.3), GREY, 0.003)
    for i in range(3):
        D.tuft(k, (0.27 * math.cos(i * 2.2), 0.27 * math.sin(i * 2.2), 0), 8, 0.14, i)
    k.done()


@kit
def TW_BannerMast():
    k = K("TW_BannerMast")
    k.box((-0.32, -0.32, 0), (0.32, 0.32, 0.14), MARBLE, 0.016)
    k.box((-0.25, -0.25, 0.14), (0.25, 0.25, 0.62), MARBLE, 0.012)
    for t in (0, 90, 180, 270):
        def side():
            D.coffer(k, -0.22, 0.22, 0.18, 0.58, 0.0, MARBLE, SLATE, 2, 0.028, 0.012)
            D.arc(k, (0, 0.38), 0.075, 0, 360, 0.02, 0.0, 0.02, GOLD, 22)
        k.place(side, t, rz(t) @ Vector((0, -0.25, 0)))
    k.box((-0.29, -0.29, 0.62), (0.29, 0.29, 0.69), WHITE, 0.018)
    k.turned((0, 0, 0.69), [(0.2, 0), (0.17, 0.05), (0.09, 0.1), (0.065, 0.2)], WHITE, 20)
    k.pole((0, 0, 0.8), (0, 0, 5.2), 0.055, WHITE, 16, 0, 0.7)
    for i in range(8):
        t = math.tau * i / 8
        k.pole((math.cos(t) * 0.055, math.sin(t) * 0.055, 0.95), (math.cos(t) * 0.042, math.sin(t) * 0.042, 4.8), 0.011, WHITE, 5)
    for z in (0.86, 1.9, 4.86):
        k.turned((0, 0, z), [(0.06, 0), (0.088, 0.02), (0.088, 0.06), (0.06, 0.08)], GOLD, 18)
    k.pole((-0.44, -0.11, 4.75), (0.44, -0.11, 4.75), 0.02, GOLD, 10)
    for s in (-1, 1):
        k.lump((s * 0.45, -0.11, 4.75), (0.042,) * 3, GOLD, 0, 0, 2)
        k.tube([(s * 0.03, -0.03, 4.95), (s * 0.18, -0.08, 4.92), (s * 0.3, -0.11, 4.77)], 0.01, GOLD, 6)
        for i in range(4):
            k.tube([(s * (0.08 + 0.1 * i) + math.cos(t) * 0.02, -0.11 + math.sin(t) * 0.03 * 0, 4.74 + math.sin(t) * 0.03) for t in [math.tau * j / 10 for j in range(11)]], 0.005, GREY, 4)
    k.place(lambda: cloth(k, 0.76, 1.9, 4.71, 0.0, 3, 5), 0, (0, -0.11, 0))
    k.emblem((0, 0, 5.55), 0.2, tris=2500, both=True)
    k.done()


@kit
def TW_StonePlanter():
    k = K("TW_StonePlanter")
    r = k.r
    k.box((-0.49, -0.41, 0.0), (0.49, 0.41, 0.06), CONCRETE, 0.01)
    k.box((-0.42, -0.34, 0.06), (0.42, 0.34, 0.5), MARBLE, 0)
    for t, half, off in ((0, 0.42, 0.34), (180, 0.42, 0.34), (90, 0.34, 0.42), (270, 0.34, 0.42)):
        def side(half=half):
            D.moulding(k, -half, half, [(0.045, 0.06), (0.045, 0.1), (0.02, 0.13), (0.0, 0.14)], MARBLE, mitre=True)
            D.coffer(k, -half + 0.01, half - 0.01, 0.14, 0.44, 0.0, MARBLE, SLATE, 2, 0.025, 0.012)
            n = 3 if half > 0.4 else 2
            for i in range(n):
                D.arc(k, ((i - (n - 1) / 2) * 0.2, 0.29), 0.055, 0, 360, 0.014, 0.0, 0.02, GOLD if i == n // 2 else MARBLE, 20)
            D.moulding(k, -half, half, [(0.0, 0.44), (0.03, 0.46), (0.05, 0.49), (0.06, 0.5), (0.06, 0.55), (0.02, 0.57), (-0.05, 0.57)], MARBLE, mitre=True)
        k.place(side, t, rz(t) @ Vector((0, -off, 0)))
    k.box((-0.38, -0.30, 0.4), (0.38, 0.30, 0.53), MUD, 0)
    k.pole((0.0, 0, 0.5), (0.03, 0, 0.95), 0.035, "TN_Bark", 8, 0.02)
    k.lump((0, 0, 0.95), (0.27, 0.23, 0.28), LEAF, 0.2, 1, 3)
    for i in range(260):  # clipped, but it is a living bush
        t, h = r.uniform(0, 6.283), r.uniform(-0.8, 1)
        q = math.sqrt(max(0, 1 - h * h))
        n = Vector((math.cos(t) * q, math.sin(t) * q, h))
        k.blade(Vector((n.x * 0.27, n.y * 0.23, 0.95 + n.z * 0.27)), n + Vector((r.uniform(-0.8, 0.8), r.uniform(-0.8, 0.8), 0.3)), r.uniform(0.07, 0.13), 0.042, LEAF, 0.4, 2)
    for i in range(22):
        D.tuft(k, (r.uniform(-0.36, 0.36), r.uniform(-0.28, 0.28), 0.52), 5, r.uniform(0.1, 0.24), i)
    for i in range(10):
        t = r.uniform(0, 6.28)
        k.blade((r.uniform(-0.3, 0.3), r.choice((-0.36, 0.36)), 0.56), (math.cos(t) * 0.4, r.uniform(-1, 1), -0.1), r.uniform(0.18, 0.3), 0.03, LEAF, 1.4, 5)
    k.done()


@kit
def TW_SupplyCrate():
    """Two army cases, one on the other, a net and a water can by them."""
    k = K("TW_SupplyCrate")

    def case(w, d, h):
        k.box((-w, -d, 0.05), (w, d, h), WHITE, 0.022)
        k.box((-w - 0.012, -d - 0.012, h * 0.68), (w + 0.012, d + 0.012, h * 0.68 + 0.035), GREY, 0.006)
        for i in range(5):  # pressed ribs
            z = 0.14 + i * h * 0.105
            for s in (-1, 1):
                k.box((-w + 0.09, s * (d + 0.004) - 0.008, z), (w - 0.09, s * (d + 0.004) + 0.008, z + 0.025), WHITE, 0.006)
        for a in (-1, 1):
            for b in (-1, 1):
                k.box((a * w - 0.035 - 0.0 * a, b * d - 0.035, 0.03), (a * w + 0.035, b * d + 0.035, 0.16), DARK, 0.012)
                k.box((a * w - 0.035, b * d - 0.035, h - 0.1), (a * w + 0.035, b * d + 0.035, h + 0.02), DARK, 0.012)
            k.box((a * w * 0.55 - 0.03, -d - 0.035, h * 0.55), (a * w * 0.55 + 0.03, -d, h * 0.82), GREY, 0.006)
            k.tube([(a * (w + 0.005), -0.1, h * 0.5), (a * (w + 0.045), -0.09, h * 0.5), (a * (w + 0.045), 0.09, h * 0.5), (a * (w + 0.005), 0.1, h * 0.5)], 0.012, RUBBER, 7, True)
        k.box((-0.09, -d - 0.02, 0.12), (0.09, -d - 0.004, h * 0.6), GREY, 0.003)
        k.emblem((0, -d - 0.021, h * 0.40), 0.055, tris=700)
        for x in (-w * 0.55, w * 0.55):
            k.box((x - 0.022, -d - 0.006, h), (x + 0.022, d + 0.006, h + 0.008), TARP, 0)
    case(0.42, 0.33, 0.62)
    k.place(lambda: case(0.29, 0.23, 0.42), 14, (-0.08, 0.02, 0.62))
    D.can(k, (0.34, 0.12, 0.63), GREY, 70, 0.8)
    D.rope(k, (0.2, -0.36, 0.64), (0.36, -0.2, 0.66), 0.03, 0.01)
    k.done()


@kit
def TW_WatchConcord():
    """Two metres square, eight high: a coffered shaft with a ladder up its back, a gallery of dark glass under a deep
    cornice, a lantern, dishes and the mark."""
    k = K("TW_WatchConcord")
    k.box((-0.98, -0.98, 0), (0.98, 0.98, 0.32), CONCRETE, 0.04)
    k.box((-0.9, -0.9, 0.32), (0.9, 0.9, 0.5), WHITE, 0.03)
    k.box((-0.76, -0.76, 0.5), (0.76, 0.76, 4.6), WHITE, 0.0)

    def side():
        for x in (-0.66, 0.66):
            k.box((x - 0.13, -0.16, 0.5), (x + 0.13, 0, 0.72), WHITE, 0.015)
            k.box((x - 0.1, -0.08, 0.72), (x + 0.1, 0, 4.2), WHITE, 0.012)
            flutes(k, x - 0.09, x + 0.09, 0.88, 4.05, 0.08, 3)
            for z in (0.75, 2.4, 4.1):
                k.box((x - 0.125, -0.14, z), (x + 0.125, 0, z + 0.05), GOLD, 0.008)
        for z0, z1 in ((0.6, 1.7), (1.76, 2.86)):
            D.coffer(k, -0.53, 0.53, z0, z1, 0.0, WHITE, GREY, 3, 0.04, 0.016)
            for i in range(4):
                k.box((-0.34, -0.02, z0 + 0.22 + i * 0.18), (0.34, 0.0, z0 + 0.27 + i * 0.18), SLATE, 0.006)
        D.pane(k, -0.16, 0.16, 3.0, 3.95, -0.02, 1, 3, GREY, 0.02)
        D.surround(k, -0.16, 0.16, 3.0, 3.95, 0.06, 0, 0.07, WHITE, 0.01)
        k.box((-0.76, -0.05, 4.2), (0.76, 0, 4.5), SLATE, 0)
        D.frieze(k, -0.72, 0.72, 4.35, 0.24, 0.05, GOLD, 0.36)
        D.dentils(k, -0.8, 0.8, 4.52, 4.61, 0.0, 0.2, WHITE, 0.16)
        D.moulding(k, -0.76, 0.76, [(0.06, 4.5), (0.14, 4.52), (0.14, 4.6), (0.26, 4.66), (0.36, 4.74), (0.36, 4.86), (0.24, 4.95)], WHITE, mitre=True)
        # The gallery: glass leaning out between mullions.
        k.plate([Vector(p) for p in ((-0.98, -0.24, 4.95), (0.98, -0.24, 4.95), (1.06, -0.34, 5.80), (-1.06, -0.34, 5.80))], 0.02, GLASS)
        for i in range(7):
            u = -1 + i / 3
            k.pole((u * 0.98, -0.26, 4.93), (u * 1.06, -0.36, 5.82), 0.03 if i % 3 else 0.045, WHITE, 6)
        k.pole((-1.02, -0.32, 5.4), (1.02, -0.32, 5.4), 0.018, GOLD, 6)
        D.dentils(k, -1.05, 1.05, 5.80, 5.87, 0.2, 0.44, WHITE, 0.14)
        D.moulding(k, -0.76, 0.76, [(0.36, 5.78), (0.40, 5.86), (0.46, 5.90), (0.48, 5.92), (0.48, 6.02), (0.42, 6.08), (-0.1, 6.16)], WHITE, mitre=True)
        k.box((-1.22, -0.487, 5.96), (1.22, -0.475, 5.98), GOLD, 0)
    for t in (0, 90, 180, 270):
        k.place(side, t, rz(t) @ Vector((0, -0.76, 0)))
    k.box((-0.95, -0.95, 4.7), (0.95, 0.95, 5.0), WHITE, 0)
    k.box((-0.9, -0.9, 4.95), (0.9, 0.9, 5.85), RUBBER, 0)
    k.box((-1.1, -1.1, 5.82), (1.1, 1.1, 6.12), WHITE, 0.02)
    k.box((-0.6, -0.6, 6.1), (0.6, 0.6, 6.34), WHITE, 0.04)
    k.turned((0, 0, 6.34), [(0.42, 0), (0.4, 0.06), (0.3, 0.08), (0.3, 0.5), (0.42, 0.54), (0.38, 0.62), (0.16, 0.78), (0.05, 0.86)], GREY, 24)
    for i in range(8):
        t = math.tau * i / 8
        k.box((-0.02, -0.335, 6.42), (0.02, -0.30, 6.86), GOLD, 0.004, rz(math.degrees(t)), (0, 0, 6.6))
    k.turned((0, 0, 6.34), [(0.305, 0.12), (0.305, 0.46)], GLASS, 24)
    k.pole((0, 0, 7.15), (0, 0, 8.4), 0.022, GREY, 8, 0, 0.5)
    k.turned((0.62, 0.5, 6.4), [(0.03, 0), (0.17, 0.05), (0.25, 0.14), (0.17, 0.06), (0.03, 0.02)], WHITE, 20, rz(130) @ rx(60))
    k.pole((0.62, 0.5, 6.1), (0.62, 0.5, 6.42), 0.025, GREY, 8)
    k.disc((0, -0.92, 4.35), (0, 1, 0), 0.24, 0.12, WHITE, 36)
    D.arc(k, (0, 4.35), 0.215, 0, 360, 0.03, 0.98, 0.995, GOLD, 36)
    k.emblem((0, -0.985, 4.35), 0.125, kind="medal", tris=2500)
    for x in (-0.2, 0.2):
        k.pole((x, 1.0, 0.1), (x, 1.0, 4.7), 0.018, GREY, 7)
    for i in range(15):
        k.pole((-0.2, 1.0, 0.35 + i * 0.29), (0.2, 1.0, 0.35 + i * 0.29), 0.012, GREY, 6)
    k.done()
