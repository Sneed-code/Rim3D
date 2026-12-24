"""What makes the towns look lived in: porches, awnings, big things on roofs, lines from house to house, path edges, litter
and paving, and the doors that open. Laid by TownDress.cpp from `beside`, `under`, `awning`, `crown`, `across`, `edge`,
`border`, `litter`, `pave` and `leaf` in TownStyles.json. *_G_* and *_Line_* and small wall pieces are only drawn near by.

A crown stands on the middle of its roof, z = 0 the slope's height there, its legs down through it. A line starts at a house's
face and ends at the face across: its last number is the cells between. An edge lies on the line between land (+Y) and path
(-Y). Litter and paving are no higher than one steps over."""
import math
import random

from mathutils import Vector

import detail as D
from clan import basket, jar
from kit import (BARK, BONE, BOX, BURNT, CANE, CLAY, CLOTH, CONCRETE, DARK, FADED, GLASS, GOLD, GREEN, GREY, HIDE, IRON, LEAF, LINEN, LOG, MARBLE, MAT, MUD, OCHRE, PAVING, PEEL,
                 RED, REED, ROPE, RUBBER, RUST, SLATE, STONE, TARP, TREAD, TURF, WARM, WHITE, WOOD, ZINC, K, door, kit, rx, ry, rz)
from pirate import iron, lamp, sheet

TAU = 2 * math.pi


# ================================================================ pirates
@kit
def PR_Beside_Crates():
    k = K("PR_Beside_Crates")
    D.crate(k, (-0.12, -0.21, 0), (0.62, 0.3, 0.42), 2)
    D.crate(k, (-0.16, -0.2, 0.43), (0.46, 0.27, 0.3), -6, PEEL)
    D.can(k, (0.33, -0.2, 0), GREEN, 80, 0.95)
    D.bottle(k, (-0.3, -0.2, 0.74), 1.0)
    D.bottle(k, (-0.22, -0.16, 0.74), 0.9, GLASS)
    k.turned((0.02, -0.2, 0.74), [(0.04, 0), (0.042, 0.1), (0.038, 0.1), (0.036, 0.02)], ZINC, 12)
    k.done()


@kit
def PR_Beside_Board():
    """A board with everything on nails: spanners, saw, coil of wire, a coat."""
    k = K("PR_Beside_Board")
    k.box((-0.44, -0.13, 0.95), (0.44, -0.1, 2.0), PEEL, 0.006, ry(1.5))
    for i in range(5):
        x, h = -0.36 + i * 0.075, 0.2 + 0.05 * i
        k.box((x - 0.012, -0.145, 1.85 - h), (x + 0.012, -0.132, 1.85), GREY, 0.003, ry(3 - i))
        for z in (1.85, 1.85 - h):
            k.disc((x, -0.139, z), (0, 1, 0), 0.026, 0.013, GREY, 8)
    k.plate([(0.02, -0.14, 1.7), (0.36, -0.14, 1.62), (0.36, -0.14, 1.67), (0.02, -0.14, 1.84)], 0.005, ZINC)
    k.box((-0.02, -0.155, 1.7), (0.05, -0.13, 1.86), WOOD, 0.01)
    for i in range(6):
        k.tube([(0.2 + math.cos(t) * (0.12 + i * 0.004), -0.14 - 0.008 * i, 1.25 + math.sin(t) * (0.12 + i * 0.004)) for t in [TAU * j / 16 for j in range(17)]], 0.008, RUBBER, 5)
    D.rag(k, -0.42, -0.08, 0.75, 1.5, -0.14, TARP, 6, 3, 0.07, 0)
    D.can(k, (0.0, -0.2, 0), OCHRE, 6)
    D.drum(k, (0.32, -0.21, 0), GREY, None, 0.13, 0.36, 3)
    k.done()


@kit
def PR_Beside_Seat():
    """A car's seat out of its car, an ammunition box for a table, a radio."""
    k = K("PR_Beside_Seat")
    k.box((-0.42, -0.36, 0.14), (0.08, -0.06, 0.3), HIDE, 0.045)
    k.box((-0.42, -0.14, 0.26), (0.08, -0.04, 0.82), HIDE, 0.045, rx(-8))
    for x in (-0.36, -0.17, 0.02):
        k.box((x - 0.05, -0.375, 0.18), (x + 0.05, -0.1, 0.315), CLOTH, 0.03)
    k.box((-0.4, -0.34, 0.0), (0.06, -0.08, 0.14), RUST, 0.01)
    D.crate(k, (0.32, -0.2, 0), (0.28, 0.24, 0.4), 4, GREEN, 3, RUST)
    k.box((0.22, -0.26, 0.41), (0.42, -0.16, 0.54), GREY, 0.012)
    k.disc((0.28, -0.262, 0.475), (0, 1, 0), 0.04, 0.006, RUBBER, 14)
    k.pole((0.4, -0.18, 0.54), (0.47, -0.16, 0.95), 0.003, GREY, 4)
    k.done()


@kit
def PR_Under_Boxes():
    k = K("PR_Under_Boxes")
    D.crate(k, (-0.24, -0.2, 0), (0.44, 0.28, 0.34), 3)
    D.crate(k, (0.22, -0.2, 0), (0.36, 0.28, 0.5), -4, GREEN, 4, RUST)
    D.sack(k, (-0.26, -0.2, 0.35), (0.17, 0.13, 0.26), CLOTH, 2)
    D.tuft(k, (0.46, -0.1, 0), 8, 0.3, 4)
    k.done()


@kit
def PR_Foot_Drums():
    k = K("PR_Foot_Drums")
    D.drum(k, (-0.24, -0.23, 0), GREEN, None, 0.21, 0.66, 1)
    D.drum(k, (0.2, -0.21, 0), RUST, None, 0.19, 0.6, 2)
    k.tyre((0.2, -0.21, 0.67), (0.05, 0.1, 1), 0.19, 0.06)
    D.cable(k, [(-0.24, -0.3, 0.67), (0.0, -0.36, 0.3), (0.3, -0.36, 0.03)], 0.014, RUBBER, 0.01)
    k.done()


@kit
def PR_Foot_Pipes():
    """Pipe and angle iron leant on the wall until somebody needs it."""
    k = K("PR_Foot_Pipes")
    r = k.r
    for i in range(11):
        x, h = r.uniform(-0.42, 0.42), r.uniform(1.1, 2.4)
        k.pole((x, -0.32 + r.uniform(0, 0.08), 0), (x + r.uniform(-0.12, 0.12), -0.1, h), r.uniform(0.012, 0.035), r.choice((RUST, GREY, GREEN, RUST)), 9)
    for i in range(3):
        x = r.uniform(-0.35, 0.35)
        k.box((x - 0.04, -0.14, 0), (x + 0.04, -0.12, r.uniform(1.2, 2.0)), r.choice((WOOD, PEEL)), 0.004, rx(-7) @ ry(r.uniform(-4, 4)), (x, -0.26, 0))
    D.bent(k, (0.1, -0.2, 0.3), 0.55, 0.55, OCHRE, rx(-14) @ ry(8), 4, 0.2)
    k.done()


@kit
def PR_Hang_Vent():
    """A cooler that has not cooled for years, its hose, its stain."""
    k = K("PR_Hang_Vent")
    k.box((-0.3, -0.34, 1.75), (0.3, -0.05, 2.15), IRON, 0.02)
    k.disc((-0.08, -0.345, 1.95), (0, 1, 0), 0.165, 0.012, RUBBER, 24)
    for i in range(5):
        k.tube([(-0.08 + math.cos(t) * 0.033 * (i + 1), -0.356, 1.95 + math.sin(t) * 0.033 * (i + 1)) for t in [TAU * j / 20 for j in range(21)]], 0.003, GREY, 4)
    for i in range(6):
        k.box((0.12, -0.348, 1.8 + i * 0.05), (0.27, -0.338, 1.825 + i * 0.05), RUBBER, 0.001)
    for s in (-1, 1):
        k.pole((s * 0.24, -0.06, 1.45), (s * 0.24, -0.32, 1.75), 0.015, RUST, 6)
        k.box((s * 0.24 - 0.02, -0.33, 1.72), (s * 0.24 + 0.02, -0.05, 1.75), RUST, 0.003)
    D.cable(k, [(0.28, -0.12, 1.8), (0.34, -0.1, 1.2), (0.36, -0.1, 0.5), (0.38, -0.16, 0.05)], 0.014, RUBBER, 0.01, 4)
    D.cable(k, [(0.0, -0.1, 2.15), (0.1, -0.09, 2.5), (0.5, -0.09, 2.62)], 0.01, RUBBER, 0.004, 5)
    k.done()


@kit
def PR_Hang_Junction():
    """Where all the wires of the house meet."""
    k = K("PR_Hang_Junction")
    k.box((-0.2, -0.2, 1.55), (0.12, -0.06, 2.05), GREEN, 0.012)
    k.box((-0.18, -0.215, 1.57), (0.1, -0.2, 2.03), RUST, 0.005, rz(-14), (-0.18, -0.2, 1.8))
    r = k.r
    for i in range(7):
        x = -0.16 + i * 0.04
        up = i % 3 != 0
        D.cable(k, [(x, -0.13, 2.05 if up else 1.55), (x + r.uniform(-0.05, 0.05), -0.1, 2.4 if up else 1.2), ((-0.5, 0.5)[i % 2], -0.09 - 0.008 * i, r.uniform(2.55, 2.85) if up else r.uniform(0.8, 1.2))], r.uniform(0.006, 0.013), RUBBER, 0.008, i)
    for i in range(3):
        k.disc((0.26, -0.1, 1.6 + i * 0.13), (0, 1, 0), 0.045, 0.05, (GREY, RUBBER, GREY)[i], 12)
        k.disc((0.26, -0.128, 1.6 + i * 0.13), (0, 1, 0), 0.034, 0.006, GLASS, 12)
    k.box((0.2, -0.08, 1.52), (0.32, -0.055, 1.95), IRON, 0.004)
    k.done()


@kit
def PR_Hang_Washing():
    k = K("PR_Hang_Washing")
    for x in (-0.42, 0.42):
        k.pole((x, -0.05, 2.3), (x, -0.34, 2.36), 0.014, RUST, 7)
    for y in (-0.2, -0.33):
        D.rope(k, (-0.42, y, 2.33), (0.42, y, 2.33), 0.03, 0.004)
    clothes(k, -0.36, 0.36, -0.2, 2.3, 1)
    clothes(k, -0.3, 0.38, -0.33, 2.3, 2)
    k.done()


def shirt(k, x, y, z, s, sheet_, seed):
    """A shirt pegged up by its hem corners, sleeves hanging."""
    w, h = 0.2 * s, 0.34 * s
    D.rag(k, x - w, x + w, z - h * 1.5, z, y, sheet_, seed, 2, 0.035, 0, nz=12)
    for q in (-1, 1):
        D.rag(k, x + q * w * 1.15 - 0.05 * s, x + q * w * 1.15 + 0.05 * s, z - h * 1.35, z - 0.05, y - 0.012, sheet_, seed + q, 1, 0.03, 0, nz=10)


def clothes(k, x0, x1, y, z, seed):
    r = random.Random(seed)
    x = x0
    while x < x1 - 0.1:
        s = r.uniform(0.75, 1.0)
        w = r.choice((0.16, 0.26, 0.34)) * s
        what = r.choice((LINEN, TARP, FADED, CLOTH, LINEN, HIDE))
        if w > 0.25 and x + w < x1 and r.random() < 0.6:
            shirt(k, x + w / 2, y, z, s * 0.75, what, r.randrange(99))
        else:
            D.rag(k, x, min(x + w, x1), z - r.uniform(0.35, 0.75), z, y, what, r.randrange(99), 2, 0.04, 0, nz=12)
        for q in (x + 0.02, min(x + w, x1) - 0.02):
            k.box((q - 0.006, y - 0.016, z - 0.03), (q + 0.006, y + 0.012, z + 0.03), WOOD, 0.001)
        x += w + r.uniform(0.02, 0.1)


@kit
def PR_Awn_Tin():
    """A metre of lean-to: odd sheets on battens, held up from the wall by struts."""
    for name, a, b, seed in (("PR_Awn_Tin_A", IRON, ZINC, 1), ("PR_Awn_Tin_B", RUST, OCHRE, 2)):
        k = K(name, seed)
        r = random.Random(seed)
        m = rx(12)
        for i, w in enumerate((a, b)):
            n = len(k.bm.verts)
            deep = 1.25 + r.uniform(-0.12, 0.12)
            sheet(k, -0.52 + 0.5 * i, 0.0 + 0.52 * i, 0, deep, 0.012 * i, w)
            k.bm.verts.ensure_lookup_table()
            for v in k.bm.verts[n:]:
                q = m @ Vector((v.co.x, v.co.z - deep, -v.co.y))
                v.co = Vector((q.x, q.y - 0.03, q.z + 2.78))
        for y in (-0.12, -1.05):
            k.box((-0.5, y - 0.03, 2.71 + y * 0.21), (0.5, y + 0.03, 2.76 + y * 0.21), WOOD, 0.004)
        k.pole((-0.3, -0.05, 2.0), (-0.3, -1.02, 2.48), 0.022, RUST, 7)
        k.tyre((0.2, -0.6, 2.76), (0, -0.2, 1), 0.24, 0.07) if seed == 2 else D.crate(k, (0.15, -0.5, 2.72), (0.3, 0.25, 0.2), 20)
        k.done()


@kit
def PR_Awn_Tarp():
    k = K("PR_Awn_Tarp")
    nx, ny = 14, 16

    def at(i, j, up=0.0):
        u, v = i / nx - 0.5, j / ny
        sag = 0.10 * math.sin(math.pi * v) + 0.025 * math.sin(u * 14 + v * 3) * math.sin(math.pi * v)
        return Vector((u * 1.02, -0.06 - 1.35 * v, 2.78 - 0.34 * v - sag + up))
    gone = {(9, 11), (10, 11), (9, 12), (10, 12), (3, 6)}
    k.grid(lambda i, j: at(i, j, 0.006), nx, ny, lambda i, j: None if (i, j) in gone else TARP)
    k.grid(lambda i, j: at(nx - i, j), nx, ny, lambda i, j: None if (nx - 1 - i, j) in gone else TARP)
    D.rag(k, -0.5, 0.5, 2.1, 2.45, -1.42, TARP, 5, 6, 0.04, 1, nz=8)
    k.pole((-0.5, -1.41, 2.44), (0.5, -1.41, 2.44), 0.018, WOOD, 7)
    k.pole((-0.34, -0.05, 1.95), (-0.34, -1.38, 2.42), 0.02, RUST, 7)
    for x in (-0.4, 0.0, 0.4):
        D.rope(k, (x, -1.41, 2.45), (x, -1.2, 2.44), 0.03, 0.005)
    k.done()


def legs(k, w, d, low, sheet_=RUST, thick=0.05):
    for sx in (-1, 1):
        for sy in (-1, 1):
            k.box((sx * w - thick, sy * d - thick, -low), (sx * w + thick, sy * d + thick, 0.35), sheet_, 0.008)
        k.box((sx * w - 0.03, -d, 0.22), (sx * w + 0.03, d, 0.32), sheet_, 0.006)
    for sy in (-1, 1):
        k.box((-w, sy * d - 0.03, 0.22), (w, sy * d + 0.03, 0.32), sheet_, 0.006)
        k.pole((-w, sy * d, -0.3), (-w * 0.4, sy * d, 0.25), 0.02, sheet_, 6)


def ladder(k, x, y, z0, z1, way=-1):
    for s in (-1, 1):
        k.pole((x + s * 0.19, y + way * 0.35, z0), (x + s * 0.19, y, z1), 0.02, GREY, 7)
    n = int((z1 - z0) / 0.3)
    for i in range(n):
        t = (i + 0.6) / n
        k.pole((x - 0.19, y + way * 0.35 * (1 - t), z0 + (z1 - z0) * t), (x + 0.19, y + way * 0.35 * (1 - t), z0 + (z1 - z0) * t), 0.013, GREY, 6)


def box_house(k, x0, x1, y0, y1, z0, z1, paint, lean=0.0):
    """A short freight container: ribs all round, corner castings, a roof of pressed steel."""
    def side(a, b, n, out):
        a, b = Vector(a), Vector(b)
        for i in range(n):
            prof = [(0, 0.045), (0.3, 0.045), (0.46, 0.0), (0.84, 0.0), (1.0, 0.045)]
            for (p, d), (q, e) in zip(prof, prof[1:]):
                u, v = a.lerp(b, (i + p) / n) + out * d, a.lerp(b, (i + q) / n) + out * e
                k.poly([u + Vector((0, 0, z0 + 0.12)), v + Vector((0, 0, z0 + 0.12)), v + Vector((0, 0, z1 - 0.12)), u + Vector((0, 0, z1 - 0.12))], paint)
    side((x0, y0, 0), (x1, y0, 0), round((x1 - x0) / 0.25), Vector((0, -1, 0)))
    side((x1, y1, 0), (x0, y1, 0), round((x1 - x0) / 0.25), Vector((0, 1, 0)))
    side((x1, y0, 0), (x1, y1, 0), round((y1 - y0) / 0.25), Vector((1, 0, 0)))
    side((x0, y1, 0), (x0, y0, 0), round((y1 - y0) / 0.25), Vector((-1, 0, 0)))
    for z in (z0, z1 - 0.13):
        for y in (y0, y1):
            k.box((x0 - 0.05, y - 0.06, z), (x1 + 0.05, y + 0.06, z + 0.13), RUST, 0.01)
        for x in (x0, x1):
            k.box((x - 0.06, y0, z), (x + 0.06, y1, z + 0.13), RUST, 0.01)
    for x in (x0, x1):
        for y in (y0, y1):
            k.box((x - 0.07, y - 0.07, z0), (x + 0.07, y + 0.07, z1), RUST, 0.01)
            for z in (z0 - 0.02, z1 - 0.14):
                k.box((x - 0.09, y - 0.09, z), (x + 0.09, y + 0.09, z + 0.16), GREY, 0.015)
    n = round((x1 - x0) / 0.25)
    for i in range(n):
        a, b = x0 + (x1 - x0) * i / n, x0 + (x1 - x0) * (i + 1) / n
        k.box((a + 0.02, y0, z1 - 0.05), (b - 0.02, y1, z1 - 0.01 + 0.025 * (i % 2)), paint, 0.008)


@kit
def PR_Crown_Box():
    """Somebody's room: a container hoisted onto the roof, a window cut in it, a balcony of grating, washing, a dish."""
    k = K("PR_Crown_Box", 1)
    legs(k, 1.7, 1.0, 1.1)
    z = 0.32
    box_house(k, -1.9, 1.9, -1.1, 1.1, z, z + 2.35, BOX)
    for x in (-0.9, 0.75):
        k.box((x - 0.42, -1.17, z + 0.95), (x + 0.42, -1.1, z + 1.75), RUBBER, 0)
        D.pane(k, x - 0.42, x + 0.42, z + 0.95, z + 1.75, -1.18, 3, 2, PEEL, 0.03, 1)
        D.surround(k, x - 0.42, x + 0.42, z + 0.95, z + 1.75, 0.07, 1.1, 1.24, RUST)
    for i in range(16):  # the balcony
        k.box((-1.9 + i * 0.24, -1.95, z), (-1.9 + i * 0.24 + 0.2, -1.14, z + 0.035), TREAD if i % 3 else WOOD, 0.003)
    for x in (-1.85, -0.6, 0.65, 1.85):
        k.pole((x, -1.9, z), (x, -1.9, z + 1.0), 0.022, RUST, 7)
        k.pole((x, -1.12, z - 0.7), (x, -1.88, z), 0.024, RUST, 7)
    for h in (0.5, 1.0):
        k.pole((-1.88, -1.9, z + h), (1.88, -1.9, z + h), 0.018, RUST, 7)
    D.bent(k, (-1.2, -1.93, z + 0.5), 1.1, 0.85, OCHRE, None, 3, 0.08)
    D.bent(k, (0.95, -1.93, z + 0.45), 0.9, 0.8, ZINC, ry(3), 4, 0.08)
    D.rope(k, (-0.6, -1.9, z + 1.0), (0.65, -1.9, z + 1.0), 0.02, 0.004)
    clothes(k, -0.5, 0.6, -1.92, z + 1.0, 5)
    n = len(k.bm.verts)
    k.bm.verts.ensure_lookup_table()
    iron(k, -2.0, 1.2, 0, 1.0, ZINC, 0.0)
    k.bm.verts.ensure_lookup_table()
    for v in k.bm.verts[n:]:
        v.co = Vector((v.co.x, v.co.y - 2.05, v.co.z + z + 2.1))
    k.turned((1.3, 0.2, z + 2.7), [(0.03, 0), (0.3, 0.07), (0.5, 0.22), (0.52, 0.23), (0.3, 0.09), (0.03, 0.03)], IRON, 24, rx(50) @ rz(20))
    k.pole((1.3, 0.35, z + 2.3), (1.3, 0.3, z + 2.85), 0.03, GREY, 8)
    D.drum(k, (-1.3, 0.4, z + 2.36), GREEN, None, 0.28, 0.8, 5)
    k.pole((-0.2, 0.6, z + 2.3), (-0.2, 0.6, z + 4.6), 0.02, RUST, 7)
    D.rag(k, -0.18, 0.75, z + 3.9, z + 4.55, 0.6, RED, 9, 4, 0.12, 3)
    ladder(k, 1.4, -1.9, -0.9, z + 0.3)
    k.done()


@kit
def PR_Crown_Nest():
    """The lookout: scaffold, a floor, a wall of doors and road signs, a patched sunshade, a mast."""
    k = K("PR_Crown_Nest", 2)
    r = k.r
    for sx in (-1, 1):
        for sy in (-1, 1):
            k.pole((sx * 1.05, sy * 1.05, -1.1), (sx * 0.95, sy * 0.95, 3.9), 0.035, RUST, 9)
            for z in (0.4, 1.55, 3.6):
                k.disc((sx * 1.0, sy * 1.0, z), (0, 0, 1), 0.06, 0.08, GREY, 8)
    for z in (0.4, 1.5):
        for s in (-1, 1):
            k.pole((-1.2, s * 1.0, z), (1.2, s * 1.0, z), 0.03, RUST, 8)
            k.pole((s * 1.0, -1.2, z), (s * 1.0, 1.2, z), 0.03, RUST, 8)
    for s in (-1, 1):
        k.pole((-1.0, s, 0.4), (1.0, s, 1.5), 0.025, RUST, 7)
        k.pole((s, 1.0, 0.4), (s, -1.0, 1.5), 0.025, RUST, 7)
    for i in range(11):
        k.box((-1.15 + i * 0.21, -1.2, 1.55), (-0.96 + i * 0.21, 1.2, 1.59 + r.uniform(0, 0.012)), (WOOD, PEEL)[i % 4 == 0], 0.004)
    for way in range(4):
        m = rz(90 * way)
        x = -1.05
        while x < 0.95:
            w = r.uniform(0.35, 0.7)
            w = min(w, 1.05 - x)
            h = r.uniform(0.75, 1.15)
            k.box((x, -1.12, 1.58), (x + w, -1.09, 1.58 + h), r.choice((GREEN, OCHRE, RUST, ZINC, BOX, PEEL)), 0.005, m @ ry(r.uniform(-3, 3)), (0, 0, 1.6))
            x += w - 0.03
    nx = 12
    for back in (0, 1):
        k.grid(lambda i, j: (lambda u, v: Vector((u * 1.55 * (1 if not back else -1), v * 1.55, 3.95 - 0.5 * (u * u + v * v) + 0.12 * (1 - abs(u)) * math.sin(v * 5) - 0.01 * back)))(i / nx * 2 - 1, j / nx * 2 - 1), nx, nx,
               lambda i, j: TARP if ((nx - 1 - i if back else i) // 5 + j // 4) % 3 else CLOTH)
    k.pole((0.9, 0.9, 1.5), (0.95, 0.95, 6.4), 0.03, GREY, 8)
    for i in range(6):
        z = 4.6 + i * 0.27
        k.pole((0.92 - 0.45 + 0.05 * i, 0.93, z), (0.92 + 0.45 - 0.05 * i, 0.93, z), 0.007, GREY, 5)
    for x, y in ((-2.0, 0.9), (0.95, -2.0)):
        D.rope(k, (0.95, 0.95, 6.2), (x, y, -0.3), 0.05, 0.005, GREY)
    lamp(k, (-0.6, -1.12, 3.2), 0.3)
    ladder(k, 0.5, -1.15, -0.8, 1.9)
    k.skull((-0.95, -1.1, 3.75), 1.6)
    k.done()


@kit
def PR_Crown_Tank():
    """Rain water: a tank on legs, a gutter to it, pipes down, buckets."""
    k = K("PR_Crown_Tank", 3)
    legs(k, 0.95, 0.95, 1.1, RUST, 0.06)
    for i in range(10):
        k.box((-1.1 + i * 0.22, -1.1, 0.32), (-0.9 + i * 0.22, 1.1, 0.37), WOOD, 0.004)
    prof = [(1.0, 0.0)]
    for i in range(24):
        prof.append((1.0 + 0.022 * math.sin(i * 1.571), 0.05 + i * 0.075))
    prof += [(1.02, 1.87), (0.98, 1.9), (0.5, 2.1), (0.2, 2.16)]
    k.turned((0, 0, 0.37), prof, ZINC, 36)
    for z in (0.75, 1.5, 2.1):
        k.disc((0, 0, z), (0, 0, 1), 1.03, 0.045, RUST, 36)
    k.disc((0.3, -0.2, 2.5), (0, 0, 1), 0.25, 0.08, GREEN, 18)
    for a, b in ((-60, 0.5), (200, 0.35)):
        D.bent(k, (math.cos(math.radians(a)) * 1.035, math.sin(math.radians(a)) * 1.035, 1.2), 0.5, 0.6, RUST, rz(a + 90), int(b * 10), 0.12)
    k.tube([(0.6, -0.95, 0.55), (0.6, -1.25, 0.55), (0.6, -1.3, 0.45), (0.6, -1.3, -0.9)], 0.05, RUST, 12, True)
    k.disc((0.6, -1.12, 0.55), (0, 1, 0), 0.085, 0.05, GREY, 14)
    k.tube([(0.6 + math.cos(t) * 0.09, -1.12, 0.72 + math.sin(t) * 0.09) for t in [TAU * i / 14 for i in range(15)]], 0.01, OCHRE, 6)
    ladder(k, -0.4, -1.1, -0.8, 2.3)
    for i in range(3):
        D.can(k, (-0.95 + i * 0.05, -1.0 + 0.7 * i, 0.37), (GREEN, OCHRE, RED)[i], 80 + 20 * i, 0.8)
    k.done()


@kit
def PR_Crown_Stacks():
    """Whatever burns below: three flues of three different ships, stayed with wire, black at the mouth."""
    k = K("PR_Crown_Stacks", 4)
    k.box((-1.5, -0.7, -0.5), (1.5, 0.7, 0.35), RUST, 0.02)
    D.scraps(k, 6, (-1.45, 1.45, -0.3, 0.33), 0.705, 7)
    for x, rad, high, what in ((-0.95, 0.3, 3.1, RUST), (0.0, 0.22, 4.2, GREEN), (0.85, 0.36, 2.4, IRON)):
        prof = [(rad * 1.35, 0.3), (rad * 1.35, 0.42), (rad, 0.5)]
        z = 0.5
        while z < high - 0.4:
            prof += [(rad, z + 0.55), (rad * 1.1, z + 0.56), (rad * 1.1, z + 0.62), (rad, z + 0.63)]
            z += 0.63
        k.turned((x, 0, 0), prof + [(rad, high)], what, 22)
        k.turned((x, 0, 0), [(rad * 1.03, high - 0.45), (rad * 1.05, high), (rad * 0.92, high + 0.01), (rad * 0.88, high - 0.3)], BURNT, 22)
        for i in range(4):
            t = i * TAU / 4 + 0.4
            k.pole((x + math.cos(t) * rad, math.sin(t) * rad, high), (x + math.cos(t) * rad, math.sin(t) * rad, high + 0.25), 0.01, RUST, 5)
        k.turned((x, 0, high + 0.22), [(rad * 1.5, 0), (rad * 1.5, 0.02), (0.03, 0.25)], BURNT, 18)
        for t in (0.6, 2.7, 4.6):
            D.rope(k, (x + math.cos(t) * rad, math.sin(t) * rad, high * 0.8), (x + math.cos(t) * 1.5, math.sin(t) * 1.6, 0.0), 0.03, 0.005, GREY)
    for i in range(3):
        k.tyre((-1.3 + i * 0.05, -1.0, 0.02 + i * 0.12), (0, -0.25, 1), 0.28, 0.08)
    k.done()


def line_wash(n):
    k = K(f"PR_Line_Wash_{n}", n)
    far = n + 0.75
    for x in (0.0, 0.28):
        D.rope(k, (x, 0, 2.85), (x, -far, 2.85), 0.09, 0.005, ROPE, 14)
    r = k.r
    y = 0.45
    while y < far - 0.7:  # everything on it hangs across the way
        x, w = r.choice((0.0, 0.28)), r.uniform(0.25, 0.6)
        sag = 0.09 * 4 * (y / far) * (1 - y / far)
        z = 2.84 - sag
        D.rag(k, y, min(y + w, far - 0.3), z - r.uniform(0.3, 0.62), z, 0, r.choice((LINEN, TARP, FADED, CLOTH, LINEN)), r.randrange(999), 3, 0.05, 1, (0, -1, 0), 12)
        y += w + r.uniform(0.05, 0.35)
    k.done()


def line_wire(n):
    k = K(f"PR_Line_Wire_{n}", n)
    far = n + 0.75
    for i in range(5):
        D.rope(k, (-0.12 + 0.05 * i, 0, 2.95 - 0.04 * (i % 3)), (-0.12 + 0.06 * i, -far, 2.93 - 0.05 * (i % 2)), 0.05 + 0.035 * i, 0.006 + 0.004 * (i % 2), RUBBER, 16)
    for t in (0.33, 0.66):
        y, z = -far * t, 2.93 - 0.12 * 4 * t * (1 - t)
        k.pole((0, y, z), (0, y, z - 0.16), 0.006, RUBBER, 5)
        k.turned((0, y, z - 0.26), [(0.11, 0), (0.115, 0.01), (0.035, 0.07), (0.02, 0.11)], GREEN, 14)
        k.lump((0, y, z - 0.275), (0.03, 0.03, 0.042), WARM, 0, 0, 2)
    D.bent(k, (0.0, -far * 0.5, 2.6), 0.4, 0.3, OCHRE, rz(12), n, 0.1)
    for s in (-1, 1):
        D.chain(k, (s * 0.16, -far * 0.5, 2.74), (s * 0.1, -far * 0.5, 2.9), 0, 0.02)
    k.done()


def line_flags(n):
    k = K(f"PR_Line_Flags_{n}", n)
    far = n + 0.75
    D.rope(k, (0, 0, 2.9), (0, -far, 2.9), 0.12, 0.006, ROPE, 16)
    r = k.r
    y = 0.25
    while y < far - 0.3:
        z = 2.9 - 0.12 * 4 * (y / far) * (1 - y / far)
        D.rag(k, y, y + r.uniform(0.12, 0.22), z - r.uniform(0.2, 0.42), z, 0, r.choice((RED, FADED, CLOTH, TARP, HIDE)), r.randrange(999), 2, 0.06, 0, (0, -1, 0), 8)
        y += r.uniform(0.24, 0.34)
    k.done()


@kit
def PR_Line():
    for n in range(2, 8):
        line_wash(n)
        line_wire(n)
        line_flags(n)


@kit
def PR_E_Rubble():
    for name, seed in (("PR_E_Rubble_A", 1), ("PR_E_Rubble_B", 2), ("PR_E_Rubble_C", 3)):
        k = K(name, seed)
        r = random.Random(seed)
        for i in range(16):
            D.stone(k, (r.uniform(-0.5, 0.5), r.gauss(0.0, 0.09), 0.0), abs(r.gauss(0.025, 0.025)) + 0.015, i + seed * 31, (STONE, STONE, CONCRETE)[i % 3])
        for i in range(3):
            D.tuft(k, (r.uniform(-0.5, 0.5), r.uniform(0.0, 0.2), 0), 9, r.uniform(0.14, 0.32), i + seed * 7)
        if seed == 2:
            k.box((-0.45, 0.02, 0), (0.4, 0.1, 0.05), WOOD, 0.006, rz(4))
        if seed == 3:
            k.tyre((0.1, 0.12, 0.0), (0, 0, 1), 0.3, 0.09)
        k.done()


@kit
def PR_G_Scrap():
    for name, seed in (("PR_G_Scrap_A", 1), ("PR_G_Scrap_B", 2), ("PR_G_Scrap_C", 3)):
        k = K(name, seed)
        r = random.Random(seed * 17)
        for i in range(3):
            D.bent(k, (r.uniform(-0.3, 0.3), r.uniform(-0.3, 0.3), 0.03 + 0.02 * i), r.uniform(0.2, 0.5), r.uniform(0.15, 0.4), r.choice((RUST, IRON, ZINC, OCHRE, BURNT)), rz(r.uniform(0, 360)) @ rx(90 + r.uniform(-7, 7)), i + seed * 5, 0.2)
        for i in range(7):
            a, t = Vector((r.uniform(-0.4, 0.4), r.uniform(-0.4, 0.4), 0.015)), r.uniform(0, TAU)
            k.pole(a, a + Vector((math.cos(t), math.sin(t), 0.02)) * r.uniform(0.08, 0.5), r.uniform(0.005, 0.016), r.choice((RUST, GREY, RUST)), 6)
        for i in range(5):
            c = (r.uniform(-0.4, 0.4), r.uniform(-0.4, 0.4), 0.012)
            k.disc(c, (0.1, 0.1, 1), r.uniform(0.02, 0.05), 0.02, r.choice((GREY, RUST)), 6 + 2 * (i % 3))
        for i in range(6):
            D.stone(k, (r.uniform(-0.45, 0.45), r.uniform(-0.45, 0.45), 0), r.uniform(0.012, 0.03), i + seed * 9)
        k.done()


@kit
def PR_G_Bottles():
    k = K("PR_G_Bottles")
    r = k.r
    for i in range(6):
        t = r.uniform(0, 360)
        D.bottle(k, (r.uniform(-0.3, 0.3), r.uniform(-0.3, 0.3), 0.036), 1.0, (GREEN, GLASS, GREEN)[i % 3], rz(t) @ rx(90)) if i else D.bottle(k, (0.1, 0.05, 0))
    for i in range(4):
        k.turned((r.uniform(-0.35, 0.35), r.uniform(-0.35, 0.35), 0.04), [(0.036, 0), (0.038, 0.005), (0.036, 0.1), (0.034, 0.1)], (ZINC, RUST)[i % 2], 12, rz(r.uniform(0, 360)) @ rx(86))
    k.done()


@kit
def PR_G_Boards():
    """Planks thrown over the mud."""
    k = K("PR_G_Boards")
    r = k.r
    for i in range(5):
        y = -0.42 + i * 0.2
        k.box((-0.55 + r.uniform(-0.1, 0.1), y, 0.0), (0.55 + r.uniform(-0.1, 0.1), y + 0.17, 0.035), (WOOD, WOOD, PEEL)[i % 3], 0.005, rz(r.uniform(-5, 5)) @ rx(r.uniform(-1.5, 1.5)))
    k.done()


@kit
def PR_G_Slab():
    """What is left of a landing pad under the yard: broken concrete, its bars, weeds in the cracks."""
    for name, seed in (("PR_G_Slab_A", 1), ("PR_G_Slab_B", 2), ("PR_G_Slab_C", 3)):
        k = K(name, seed)
        r = random.Random(seed * 3)
        at = [Vector((r.uniform(-0.5, 0.5), r.uniform(-0.5, 0.5), 0)) for _ in range(8)]
        lost = set(r.sample(range(8), 2))
        for i, c in enumerate(at):
            if i in lost:
                continue
            # The piece nearest to this point: a square cut by the line half way to each of the others.
            rim = [Vector((x, y, 0)) for x, y in ((-0.5, -0.5), (0.5, -0.5), (0.5, 0.5), (-0.5, 0.5))]
            for q in at:
                if q is c:
                    continue
                n, m = (q - c).normalized(), (q + c) / 2 - (q - c).normalized() * r.uniform(0.006, 0.02)
                out = []
                for u, v in zip(rim, rim[1:] + rim[:1]):
                    du, dv = (u - m).dot(n), (v - m).dot(n)
                    if du <= 0:
                        out.append(u)
                    if (du < 0) != (dv < 0) and abs(du - dv) > 1e-6:
                        out.append(u.lerp(v, du / (du - dv)))
                rim = out
            rim = [u for u, v in zip(rim, rim[1:] + rim[:1]) if (u - v).length > 0.02]
            if len(rim) < 3:
                continue
            tip = (r.uniform(-0.03, 0.03), r.uniform(-0.03, 0.03))
            edge = [w for u, v in zip(rim, rim[1:] + rim[:1]) for w in (u, u.lerp(v, r.uniform(0.35, 0.65)) + (c - u).normalized() * r.uniform(0.0, 0.02))]
            k.plate([w + Vector((0, 0, 0.018 + (w.x - c.x) * tip[0] + (w.y - c.y) * tip[1])) for w in edge], 0.03, CONCRETE)
            for j in range(2):
                D.stone(k, rim[j % len(rim)] + Vector((r.uniform(-0.05, 0.05), r.uniform(-0.05, 0.05), 0)), r.uniform(0.012, 0.035), i * 7 + j, CONCRETE)
            if i % 4 == 0:
                q = rim[0]
                k.tube([q, q + Vector((0.09, 0.03, 0.03)), q + Vector((0.16, 0.08, 0.02))], 0.007, RUST, 6)
            if i % 2:
                D.tuft(k, rim[0], 7, r.uniform(0.06, 0.16), i + seed * 8)
        for i in range(12):
            D.stone(k, (r.uniform(-0.5, 0.5), r.uniform(-0.5, 0.5), 0), r.uniform(0.01, 0.025), i + seed * 31, CONCRETE)
        k.done()


@kit
def PR_G_Weeds():
    for name, seed in (("PR_G_Weeds_A", 1), ("PR_G_Weeds_B", 2)):
        k = K(name, seed)
        r = random.Random(seed)
        for i in range(6):
            D.tuft(k, (r.gauss(0, 0.2), r.gauss(0, 0.2), 0), 9, r.uniform(0.1, 0.3), i + 10 * seed)
        for i in range(8):
            D.stone(k, (r.gauss(0, 0.25), r.gauss(0, 0.25), 0), r.uniform(0.01, 0.04), i + seed * 4)
        k.done()


@kit
def PR_G_Gravel():
    """Small stones and grit, on lanes."""
    for name, seed in (("PR_G_Gravel_A", 1), ("PR_G_Gravel_B", 2)):
        k = K(name, seed)
        r = random.Random(seed)
        for i in range(34):
            D.stone(k, (r.gauss(0, 0.28), r.gauss(0, 0.28), 0), abs(r.gauss(0, 0.012)) + 0.008, i + seed * 40)
        k.done()


# ================================================================ clans
@kit
def TR_Beside_Spears():
    k = K("TR_Beside_Spears")
    r = k.r
    k.pole((-0.42, -0.16, 1.15), (0.42, -0.16, 1.17), 0.022, BARK, 7, 0.01)
    k.pole((-0.42, -0.24, 0.32), (0.42, -0.24, 0.33), 0.022, BARK, 7, 0.01)
    for x in (-0.38, 0.38):
        k.pole((x, -0.3, 0), (x, -0.08, 1.3), 0.026, BARK, 7)
        k.tie((x, -0.16, 1.16), (1, 0, 0), 0.026, 3)
    for i in range(5):
        x, h = -0.3 + i * 0.13, r.uniform(1.85, 2.2)
        a, b = Vector((x, -0.33, 0.02)), Vector((x + r.uniform(-0.05, 0.05), -0.1, h))
        k.pole(a, b, 0.011, LOG, 7)
        w = (b - a).normalized()
        k.plate([b - w * 0.02 + Vector((-0.012, 0, 0)), b - w * 0.02 + Vector((0.012, 0, 0)), b + w * 0.08 + Vector((0.03, 0, 0)), b + w * 0.25, b + w * 0.08 + Vector((-0.03, 0, 0))], 0.009, (GREY, BONE)[i % 2])
        k.tie(b, w, 0.012, 3)
        for j in range(4):
            k.blade(b - w * 0.03, (math.cos(j * 1.6), math.sin(j * 1.6), -1.2), 0.13, 0.02, (RED, REED)[j % 2], 0.2, 2)
    D.shield(k, (0.3, -0.27, 0.62), 1.1, 3, rx(-9))
    k.done()


@kit
def TR_Beside_Mortar():
    """Where the grain is pounded: mortar and pestle, a winnowing tray, a stool, husks."""
    k = K("TR_Beside_Mortar")
    r = k.r
    k.turned((-0.2, -0.2, 0), [(0.13, 0), (0.12, 0.05), (0.075, 0.16), (0.09, 0.24), (0.145, 0.36), (0.15, 0.44), (0.125, 0.44), (0.09, 0.32)], LOG, 20)
    k.pole((-0.2, -0.2, 0.3), (-0.12, -0.09, 1.45), 0.028, LOG, 9, 0.01)
    k.lump((-0.195, -0.19, 0.36), (0.045, 0.045, 0.09), LOG, 0.05)
    k.turned((0.24, -0.08, 0.36), [(0.01, 0), (0.2, 0.02), (0.24, 0.06), (0.23, 0.065), (0.0, 0.03)], MAT, 22, rx(74))
    k.tube([(0.24 + math.cos(t) * 0.236, -0.14, 0.36 + math.sin(t) * 0.236) for t in [TAU * i / 22 for i in range(23)]], 0.011, CANE, 6)
    k.box((0.12, -0.36, 0.2), (0.42, -0.18, 0.24), LOG, 0.012)
    for x in (0.16, 0.38):
        k.box((x - 0.02, -0.34, 0), (x + 0.02, -0.2, 0.2), LOG, 0.008)
    for i in range(30):
        k.blade((r.uniform(-0.45, 0.2), r.uniform(-0.36, -0.03), 0.01), (r.uniform(-1, 1), r.uniform(-1, 1), 0.15), 0.05, 0.012, REED, 0.2, 1)
    k.done()


@kit
def TR_Beside_Tools():
    k = K("TR_Beside_Tools")
    k.pole((-0.44, -0.14, 1.85), (0.44, -0.14, 1.83), 0.02, CANE, 7)
    for x, h, kind in ((-0.34, 1.0, "axe"), (-0.12, 1.3, "hoe"), (0.1, 0.9, "axe"), (0.32, 1.35, "net")):
        k.pole((x, -0.15, 1.8), (x + 0.02, -0.15, 1.8 - h), 0.014, LOG, 7, 0.012)
        D.rope(k, (x - 0.015, -0.14, 1.85), (x + 0.015, -0.15, 1.8), -0.02, 0.005)
        z = 1.8 - h
        if kind == "axe":
            k.plate([(x, -0.155, z + 0.03), (x + 0.15, -0.155, z - 0.03), (x + 0.17, -0.155, z + 0.08), (x + 0.02, -0.155, z + 0.09)], 0.02, STONE)
            k.tie((x + 0.02, -0.15, z + 0.06), (0, 0, 1), 0.02, 4)
        elif kind == "hoe":
            k.plate([(x - 0.06, -0.17, z - 0.1), (x + 0.08, -0.17, z - 0.1), (x + 0.05, -0.155, z + 0.06), (x - 0.02, -0.155, z + 0.06)], 0.012, GREY)
        else:
            k.tube([(x + math.cos(t) * 0.14, -0.15, z + 0.0 + math.sin(t) * 0.19) for t in [TAU * i / 16 for i in range(17)]], 0.009, CANE, 6)
            for i in range(6):
                k.pole((x - 0.12 + i * 0.048, -0.15, z - 0.15), (x - 0.12 + i * 0.048, -0.15, z + 0.15), 0.003, ROPE, 4)
                k.pole((x - 0.12, -0.15, z - 0.13 + i * 0.05), (x + 0.12, -0.15, z - 0.13 + i * 0.05), 0.003, ROPE, 4)
    jar(k, (0.28, -0.2, 0), 0.7)
    D.sack(k, (-0.2, -0.2, 0), (0.19, 0.15, 0.36), CLOTH, 4)
    k.done()


@kit
def TR_Under_Jars():
    k = K("TR_Under_Jars")
    jar(k, (-0.28, -0.2, 0), 0.95)
    jar(k, (0.06, -0.21, 0), 0.75, MUD)
    basket(k, (0.33, -0.2, 0), 0.13, 0.26)
    r = k.r
    for i in range(9):
        k.lump((0.33 + r.uniform(-0.07, 0.07), -0.2 + r.uniform(-0.07, 0.07), 0.24 + r.uniform(0, 0.03)), (0.035, 0.03, 0.03), (CLAY, LEAF)[i % 2], 0.2, i, 1)
    k.turned((-0.28, -0.2, 0.47), [(0.13, 0), (0.12, 0.02), (0.03, 0.04), (0.02, 0.07)], LOG, 14)
    k.done()


@kit
def TR_Foot_Mats():
    """Rolled mats, a stack of baskets, split cane waiting for hands."""
    k = K("TR_Foot_Mats")
    for i, (x, h) in enumerate(((-0.36, 1.25), (-0.22, 1.4), (-0.3, 1.1))):
        k.pole((x, -0.26 + 0.1 * (i == 2), 0), (x + 0.03, -0.12 + 0.02 * i, h), 0.062, MAT, 12)
        for z in (0.3, h - 0.25):
            k.tie((x + 0.03 * z / h, -0.26 + 0.1 * (i == 2) + 0.13 * z / h, z), (0, 0.1, 1), 0.063, 2)
    for i in range(3):
        basket(k, (0.14, -0.21, i * 0.17), 0.15 - 0.01 * i, 0.22)
    r = k.r
    for i in range(9):
        k.pole((0.32 + r.uniform(-0.03, 0.08), -0.32, 0), (0.36 + r.uniform(-0.06, 0.1), -0.1, r.uniform(1.5, 2.1)), 0.012, CANE, 6)
    k.done()


@kit
def TR_Hang_Mask():
    k = K("TR_Hang_Mask")
    D.mask(k, (0, -0.13, 1.85), 0.42, 0.86, 0.13, 5)
    r = k.r
    for i in range(22):  # hair of palm fibre
        t = math.pi * i / 21
        k.blade((math.cos(t) * 0.17, -0.12, 1.98 + math.sin(t) * 0.25), (math.cos(t), -0.15, math.sin(t) + 0.15), r.uniform(0.14, 0.26), 0.022, REED, 0.7, 3)
    for s in (-1, 1):
        D.rope(k, (s * 0.2, -0.13, 1.8), (s * 0.22, -0.14, 1.4), 0.0, 0.006)
        k.lump((s * 0.22, -0.14, 1.38), (0.02, 0.02, 0.03), BONE, 0.1)
    k.done()


@kit
def TR_Hang_Shield():
    k = K("TR_Hang_Shield")
    D.shield(k, (-0.2, -0.1, 1.75), 1.15, 1, ry(5))
    D.shield(k, (0.22, -0.1, 1.72), 1.0, 4, ry(-6))
    k.done()


@kit
def TR_Hang_Herbs():
    """Bunches drying under the eave: leaves, roots, maize, a bird's wing."""
    k = K("TR_Hang_Herbs")
    r = k.r
    k.pole((-0.46, -0.2, 2.38), (0.46, -0.2, 2.36), 0.018, CANE, 7)
    for i in range(7):
        x, z = -0.4 + i * 0.133, 2.3 - r.uniform(0, 0.06)
        D.rope(k, (x, -0.2, 2.38), (x, -0.2, z), 0, 0.004)
        k.tie((x, -0.2, z), (0, 0, 1), 0.016, 3)
        what = (LEAF, REED, CLAY, LEAF, RED, REED, LEAF)[i]
        if i == 2:
            for j in range(4):
                k.lump((x + 0.02 * math.cos(j * 1.6), -0.2 + 0.02 * math.sin(j * 1.6), z - 0.12), (0.02, 0.02, 0.09), OCHRE, 0.1, j)
        for j in range(12):
            t = r.uniform(0, TAU)
            k.blade((x, -0.2, z), (math.cos(t) * 0.35, math.sin(t) * 0.35, -1), r.uniform(0.18, 0.34), 0.025, what, -0.1, 3)
    k.done()


@kit
def TR_Hang_Net():
    k = K("TR_Hang_Net")
    def p(u, v):
        return Vector((-0.42 + 0.84 * u, -0.12 - 0.05 * math.sin(u * 9) * v, 2.45 - (0.10 * math.sin(math.pi * u) + (0.75 + 0.2 * math.sin(u * 7)) * v)))
    for i in range(15):
        k.tube([p(i / 14 + 0.018 * math.sin(j), j / 9) for j in range(10)], 0.0035, ROPE, 4)
    for j in range(12):
        k.tube([p(i / 12, j / 11) for i in range(13)], 0.0035, ROPE, 4)
    for i in range(9):
        k.lump(p(i / 8, 0.02), (0.03, 0.03, 0.022), LOG, 0.1, i, 1)
        k.lump(p(i / 8, 1.0), (0.02, 0.02, 0.02), STONE, 0.3, i, 1)
    for x in (-0.42, 0.42):
        k.pole((x, -0.05, 2.47), (x, -0.14, 2.45), 0.012, BARK, 6)
    k.done()


@kit
def TR_Top_Things():
    """On the thatch: moss and seedlings, poles that hold it down, a ladder."""
    k = K("TR_Top_Moss")
    r = k.r
    for i in range(34):  # cushions, thick where the damp sits and small round the edge of the patch
        x, y = r.gauss(0, 0.19), 0.5 + r.gauss(0, 0.16)
        s = max(0.35, 1 - 2.2 * math.hypot(x, y - 0.5)) * r.uniform(0.7, 1.2)
        k.lump((x, y, y + 0.075), (0.085 * s, 0.075 * s, 0.05 * s), TURF, 0.7, i, 3)
    for i in range(4):
        D.tuft(k, (r.uniform(-0.3, 0.3), 0.5, 0.58), 7, 0.24, i)
    k.done()
    k = K("TR_Top_Poles")
    for x in (-0.3, 0.12):
        k.pole((x, 0.02, 0.15), (x + 0.05, 1.0, 1.13), 0.028, BARK, 7, 0.015)
    for y in (0.25, 0.75):
        k.pole((-0.5, y, y + 0.17), (0.5, y, y + 0.17), 0.024, CANE, 7, 0.01)
        for x in (-0.28, 0.14):
            k.tie((x, y, y + 0.17), (1, 0, 0), 0.03, 3)
    k.done()


@kit
def TR_Crown_Smoke():
    """The smoke hole: a little roof of its own over the ridge, black underneath."""
    k = K("TR_Crown_Smoke")
    from clan import thatch
    for sx in (-1, 1):
        for sy in (-1, 1):
            k.pole((sx * 0.7, sy * 0.42, -0.6), (sx * 0.7, sy * 0.42, 0.95), 0.045, LOG, 8)
        k.pole((sx * 0.7, -0.6, 0.85), (sx * 0.7, 0.6, 0.85), 0.04, LOG, 8)
    k.box((-0.6, -0.32, -0.1), (0.6, 0.32, 0.25), RUBBER, 0)
    for i in range(9):
        k.pole((-0.66 + i * 0.165, -0.42, 0.1), (-0.66 + i * 0.165, -0.42, 0.85), 0.018, CANE, 6)
        k.pole((-0.66 + i * 0.165, 0.42, 0.1), (-0.66 + i * 0.165, 0.42, 0.85), 0.018, CANE, 6)
    for turn in (0, 180):
        n = len(k.bm.verts)
        thatch(k, 0, 2.1, 0, 0.75, 0.9, courses=2, fringe=0.14, seed=turn + 5)
        k.bm.verts.ensure_lookup_table()
        m = rz(turn)
        for v in k.bm.verts[n:]:
            v.co = m @ Vector((v.co.x - 0.55, v.co.y - 0.75, v.co.z + 0.72))
    k.tube([(-1.1 + 0.44 * i, 0, 1.45) for i in range(6)], 0.075, REED, 9, True)
    for s in (-1, 1):
        for q in (-1, 1):
            k.pole((s * 1.0, q * 0.3, 1.1), (s * 1.08, -q * 0.25, 1.95), 0.03, LOG, 7, 0, 0.5)
    k.done()


@kit
def TR_Crown_Horns():
    """The hall's ridge: a carved beam with horns and a mask, so that it is seen from the river."""
    k = K("TR_Crown_Horns")
    k.box((-1.6, -0.09, 0.1), (1.6, 0.09, 0.42), LOG, 0.03)
    for s in (-1, 1):
        k.tube([(s * (0.4 + 1.15 * t), 0, 0.4 + 1.2 * t * t) for t in [i / 8 for i in range(9)]], 0.06, BONE, 10, True)
        k.pole((s * 1.5, 0, 0.2), (s * 1.5, 0, 0.9), 0.06, LOG, 9)
        k.skull((s * 1.5, 0, 0.9), 1.5)
    D.mask(k, (0, -0.1, 0.62), 0.7, 1.2, 0.2, 12)
    D.mask(k, (0, 0.1, 0.62), 0.7, 1.2, 0.2, 13, turn=rz(180))
    k.done()


@kit
def TR_E_Stones():
    for name, seed in (("TR_E_Stones_A", 1), ("TR_E_Stones_B", 2), ("TR_E_Stones_C", 3)):
        k = K(name, seed)
        r = random.Random(seed + 50)
        x = -0.5
        while x < 0.46 and seed != 3:
            s = r.uniform(0.045, 0.11)
            D.stone(k, (x + s, r.gauss(0.02, 0.03), 0.005), s, int(x * 100) + seed * 200)
            x += s * r.uniform(1.7, 2.8)
        for i in range(9):
            D.stone(k, (r.uniform(-0.5, 0.5), r.gauss(-0.03, 0.12), 0), r.uniform(0.01, 0.028), i + seed * 13)
        for i in range(5 if seed == 3 else 3):
            D.tuft(k, (r.uniform(-0.5, 0.5), r.uniform(0.02, 0.2), 0), 11, r.uniform(0.14, 0.34), i + seed * 5)
        for i in range(2):
            k.fern((r.uniform(-0.4, 0.4), r.uniform(0.1, 0.25), 0), 7, r.uniform(0.12, 0.26), 0.04, 1.0, i + seed * 3)
        k.done()


@kit
def TR_G():
    """On the ground of a village: palm fronds, husks, twigs, straw, stones, weeds."""
    r = random.Random(4)
    for name, seed in (("TR_G_Fronds_A", 1), ("TR_G_Fronds_B", 2)):
        k = K(name, seed)
        for f in range(1 + seed):
            t = r.uniform(0, TAU)
            a, w = Vector((r.uniform(-0.2, 0.2), r.uniform(-0.2, 0.2), 0.03)), Vector((math.cos(t), math.sin(t), 0))
            long = r.uniform(0.7, 1.1)
            k.pole(a - w * long / 2, a + w * long / 2, 0.012, REED, 6, 0.03)
            for i in range(13):
                for s in (-1, 1):
                    q = Vector((-w.y, w.x, 0)) * s
                    k.blade(a + w * (i / 13 - 0.4) * long, w * 0.7 + q + Vector((0, 0, 0.12)), r.uniform(0.15, 0.3) * math.sin(math.pi * (i + 1.5) / 15), 0.026, (REED, LEAF)[seed == 2 and f == 0], 0.25, 3)
        k.done()
    for name, seed in (("TR_G_Husks_A", 1), ("TR_G_Husks_B", 2)):
        k = K(name, seed)
        for i in range(5):
            c = (r.gauss(0, 0.2), r.gauss(0, 0.2), 0.03)
            k.turned(c, [(0.03, 0), (0.07, 0.03), (0.08, 0.075), (0.07, 0.075), (0.04, 0.03)], BARK, 10, rz(r.uniform(0, 360)) @ rx(r.uniform(-60, 60)))
        for i in range(26):
            a, t = Vector((r.gauss(0, 0.25), r.gauss(0, 0.25), 0.008)), r.uniform(0, TAU)
            k.pole(a, a + Vector((math.cos(t), math.sin(t), 0.05)) * r.uniform(0.05, 0.24), r.uniform(0.002, 0.006), BARK, 4)
        for i in range(6):
            D.stone(k, (r.gauss(0, 0.3), r.gauss(0, 0.3), 0), r.uniform(0.01, 0.035), i + seed * 17)
        k.done()
    for name, seed in (("TR_G_Weeds_A", 1), ("TR_G_Weeds_B", 2), ("TR_G_Weeds_C", 3)):
        k = K(name, seed)
        for i in range(7):
            D.tuft(k, (r.gauss(0, 0.24), r.gauss(0, 0.24), 0), 10, r.uniform(0.1, 0.3), i + seed * 20)
        for i in range(seed):
            k.fern((r.gauss(0, 0.2), r.gauss(0, 0.2), 0), 8, r.uniform(0.16, 0.34), 0.05, 0.9, i + seed)
        for i in range(5):
            D.stone(k, (r.gauss(0, 0.25), r.gauss(0, 0.25), 0), r.uniform(0.015, 0.06), i + seed * 23)
        k.done()
    for name, seed in (("TR_G_Pebbles_A", 1), ("TR_G_Pebbles_B", 2)):
        k = K(name, seed)
        for i in range(26):
            D.stone(k, (r.gauss(0, 0.3), r.gauss(0, 0.3), 0), abs(r.gauss(0, 0.014)) + 0.008, i + seed * 60)
        for i in range(14):
            a, t = Vector((r.gauss(0, 0.3), r.gauss(0, 0.3), 0.006)), r.uniform(0, TAU)
            k.blade(a, (math.cos(t), math.sin(t), 0.1), r.uniform(0.04, 0.12), 0.014, REED, 0.1, 2)
        k.done()


# ================================================================ the Concord
def planter(k, w, d, h, seed, x=0.0, y=-0.2):
    """A cast trough with something clipped and something let go."""
    r = random.Random(seed)
    k.box((x - w / 2, y - d / 2, 0.03), (x + w / 2, y + d / 2, h), MARBLE, 0.014)
    k.box((x - w / 2 - 0.015, y - d / 2 - 0.015, h - 0.05), (x + w / 2 + 0.015, y + d / 2 + 0.015, h), WHITE, 0.01)
    k.box((x - w / 2 + 0.03, y - d / 2 + 0.03, 0), (x + w / 2 - 0.03, y + d / 2 - 0.03, 0.04), DARK, 0)
    k.box((x - w / 2 + 0.03, y - d / 2 + 0.03, h - 0.02), (x + w / 2 - 0.03, y + d / 2 - 0.03, h + 0.004), MUD, 0)
    n = max(1, int(w / 0.2))
    for i in range(n):
        q = x - w / 2 + w * (i + 0.5) / n
        k.box((q - 0.06, y - d / 2 - 0.008, 0.09), (q + 0.06, y - d / 2, h - 0.09), SLATE, 0.003)
    for i in range(int(w * 14)):
        a = (x + r.uniform(-w / 2 + 0.06, w / 2 - 0.06), y + r.uniform(-d / 2 + 0.05, d / 2 - 0.05), h)
        if i % 3:
            D.tuft(k, a, 9, r.uniform(0.14, 0.3), i + seed, LEAF, 0.022)
        else:
            k.fern(a, 8, r.uniform(0.16, 0.3), 0.045, 1.2, i + seed)


@kit
def CR_Foot():
    k = K("CR_Under_Planter")
    planter(k, 0.86, 0.26, 0.3, 1)
    k.done()
    k = K("CR_Foot_Planter")
    planter(k, 0.8, 0.28, 0.42, 5)
    k.done()
    k = K("CR_Foot_Bench")
    k.box((-0.46, -0.36, 0.38), (0.46, -0.06, 0.45), MARBLE, 0.014)
    for x in (-0.32, 0.32):
        k.box((x - 0.06, -0.33, 0), (x + 0.06, -0.08, 0.38), WHITE, 0.02)
        k.box((x - 0.064, -0.26, 0.08), (x + 0.064, -0.15, 0.3), SLATE, 0.004)
    k.box((-0.44, -0.35, 0.365), (0.44, -0.345, 0.38), GOLD, 0)
    k.done()
    k = K("CR_Foot_Service")
    k.box((-0.3, -0.3, 0), (0.24, -0.1, 0.95), WHITE, 0.018)
    k.box((-0.27, -0.312, 0.08), (0.21, -0.3, 0.88), GREY, 0.005)
    for i in range(6):
        k.box((-0.23, -0.322, 0.14 + i * 0.045), (0.17, -0.31, 0.165 + i * 0.045), DARK, 0.002, rx(-20))
    k.box((-0.2, -0.32, 0.55), (0.0, -0.31, 0.78), GLASS, 0.003)
    for i in range(3):
        k.disc((0.08 + 0.05 * i, -0.318, 0.74), (0, 1, 0), 0.014, 0.012, (GOLD, GREY, GREY)[i], 10)
    k.tube([(0.3, -0.16, 0.0), (0.3, -0.16, 1.1), (0.3, -0.14, 1.2), (0.3, -0.05, 1.2)], 0.03, WHITE, 12)
    for z in (0.3, 0.8):
        k.disc((0.3, -0.16, z), (0, 0, 1), 0.042, 0.03, GREY, 12)
    k.done()


@kit
def CR_Beside_Lamp():
    """A tall lamp beside the door, and the house's plate."""
    k = K("CR_Beside_Lamp")
    k.box((-0.14, -0.13, 1.35), (0.14, -0.08, 2.35), SLATE, 0.012)
    D.surround(k, -0.12, 0.12, 1.37, 2.33, 0.02, 0.08, 0.145, GOLD, 0.003)
    D.lantern(k, (0, -0.12, 2.2), 1.25)
    k.box((-0.1, -0.142, 1.42), (0.1, -0.13, 1.62), GOLD, 0.004)
    for i in range(3):
        k.box((-0.075, -0.146, 1.46 + i * 0.045), (0.075 - 0.03 * (i % 2), -0.142, 1.475 + i * 0.045), DARK, 0)
    k.done()


@kit
def CR_Beside_Planter():
    k = K("CR_Beside_Planter")
    k.turned((0, -0.21, 0), [(0.12, 0), (0.125, 0.04), (0.08, 0.08), (0.07, 0.13), (0.13, 0.26), (0.15, 0.42), (0.165, 0.44), (0.165, 0.48), (0.14, 0.48), (0.135, 0.44)], MARBLE, 28)
    for i in range(10):
        t = TAU * i / 10
        k.lump((math.cos(t) * 0.137, -0.21 + math.sin(t) * 0.137, 0.31), (0.022, 0.022, 0.06), WHITE, 0, 0, 1)
    k.disc((0, -0.21, 0.45), (0, 0, 1), 0.135, 0.02, MUD, 18)
    r = k.r
    for i in range(150):
        t, h = r.uniform(0, TAU), r.uniform(0, 1)
        w = 0.15 * math.sin(math.pi * (0.15 + 0.8 * h)) * r.uniform(0.7, 1)
        k.blade((math.cos(t) * w, -0.21 + math.sin(t) * w, 0.48 + h * 0.85), (math.cos(t), math.sin(t), 0.9), r.uniform(0.05, 0.1), 0.03, LEAF, 0.5, 2)
    k.pole((0, -0.21, 0.45), (0, -0.21, 1.25), 0.02, BARK, 7)
    k.done()


@kit
def CR_Awn_Canopy():
    """Glass on white ribs along the front, a gutter, a small light."""
    for name, lit in (("CR_Awn_Canopy_A", False), ("CR_Awn_Canopy_B", True)):
        k = K(name, int(lit))
        for x in (-0.5, 0.0):
            pts = [(x, -0.05, 2.2), (x, -0.3, 2.42), (x, -0.8, 2.6), (x, -1.15, 2.62)]
            for a, b in zip(pts, pts[1:]):
                k.plate([(a[0], a[1], a[2] - 0.05), (b[0], b[1], b[2] - 0.035), (b[0], b[1], b[2] + 0.02), (a[0], a[1], a[2] + 0.02)], 0.035, WHITE)
        k.plate([(-0.5, -1.15, 2.655), (0.5, -1.15, 2.655), (0.5, -0.05, 2.70), (-0.5, -0.05, 2.70)], 0.014, GLASS)
        for y in (-0.4, -0.78):
            k.box((-0.5, y - 0.012, 2.655), (0.5, y + 0.012, 2.71), GREY, 0.002)
        k.box((-0.5, -1.24, 2.58), (0.5, -1.13, 2.70), WHITE, 0.018)
        k.box((-0.5, -1.246, 2.66), (0.5, -1.238, 2.675), GOLD, 0)
        D.dentils(k, -0.5, 0.5, 2.55, 2.585, 1.15, 1.22, GREY, 0.125)
        if lit:
            D.lantern(k, (0.0, -0.62, 2.62), 0.9)
        k.done()


def slab(k, x0, x1, y0, y1, z, sheet_, seed, gap=0.004):
    r = random.Random(seed)
    k.box((x0 + gap, y0 + gap, 0), (x1 - gap, y1 - gap, z + r.uniform(-0.002, 0.002)), sheet_, 0.005, rx(r.uniform(-0.12, 0.12)) @ ry(r.uniform(-0.12, 0.12)))


@kit
def CR_Pave():
    """The avenue and the square: big slabs, a dark band every fourth metre, a wheel where two bands cross."""
    for i, cut in enumerate((((-0.5, 0.0, -0.5, 0.5), (0.0, 0.5, -0.5, 0.0), (0.0, 0.5, 0.0, 0.5)), ((-0.5, 0.5, -0.5, 0.0), (-0.5, 0.0, 0.0, 0.5), (0.0, 0.5, 0.0, 0.5)),
                             ((-0.5, 0.17, -0.5, 0.17), (0.17, 0.5, -0.5, 0.17), (-0.5, 0.17, 0.17, 0.5), (0.17, 0.5, 0.17, 0.5)))):
        k = K(f"CR_Pave_{'ABC'[i]}", i * 2 + 1)
        for j, (a, b, c, d) in enumerate(cut):
            slab(k, a, b, c, d, 0.018, (PAVING, PAVING, PAVING, CONCRETE, PAVING, STONE)[(i * 3 + j) % 6], i * 9 + j)
        k.done()
    k = K("CR_Pave_Band", 2)
    slab(k, -0.5, 0.5, -0.5, -0.32, 0.018, MARBLE, 1)
    slab(k, -0.5, 0.5, 0.32, 0.5, 0.018, MARBLE, 2)
    for j in range(4):
        slab(k, -0.5 + j * 0.25, -0.25 + j * 0.25, -0.32, 0.32, 0.017, SLATE, j)
        x = -0.375 + j * 0.25
        k.plate([(x, -0.15, 0.019), (x + 0.06, 0, 0.019), (x, 0.15, 0.019), (x - 0.06, 0, 0.019)], 0.004, MARBLE)
    for y in (-0.27, 0.27):
        k.box((-0.5, y - 0.012, 0), (0.5, y + 0.012, 0.0205), GOLD, 0)
    k.done()
    k = K("CR_Pave_Cross", 3)
    for a in (-0.5, 0.0):
        for b in (-0.5, 0.0):
            slab(k, a, a + 0.5, b, b + 0.5, 0.015, SLATE, int(a * 4 + b * 9))
    for rad, wide, what in ((0.44, 0.06, MARBLE), (0.35, 0.015, GOLD), (0.27, 0.07, MARBLE), (0.12, 0.012, GOLD)):
        n = 40
        for i in range(n):
            t, u = TAU * i / n, TAU * (i + 1) / n
            k.poly([(math.cos(t) * (rad - wide / 2), math.sin(t) * (rad - wide / 2), 0.021), (math.cos(t) * (rad + wide / 2), math.sin(t) * (rad + wide / 2), 0.021), (math.cos(u) * (rad + wide / 2), math.sin(u) * (rad + wide / 2), 0.021),
                    (math.cos(u) * (rad - wide / 2), math.sin(u) * (rad - wide / 2), 0.021)], what)
    for i in range(16):
        t = TAU * i / 16
        c, w = Vector((math.cos(t), math.sin(t), 0)), Vector((-math.sin(t), math.cos(t), 0))
        k.poly([c * 0.14 - w * 0.012 + Vector((0, 0, 0.0215)), c * 0.32 + Vector((0, 0, 0.0215)), c * 0.14 + w * 0.012 + Vector((0, 0, 0.0215))], GOLD if i % 2 else MARBLE)
    k.done()


@kit
def CR_E_Kerb():
    """A kerb, a gutter and what grows behind it."""
    for name, kind in (("CR_E_Kerb_A", 0), ("CR_E_Kerb_B", 1), ("CR_E_Kerb_C", 2)):
        k = K(name, kind)
        r = random.Random(kind + 3)
        k.box((-0.497, 0.0, 0), (0.497, 0.16, 0.10), CONCRETE, 0.014)
        k.box((-0.497, -0.2, 0), (0.497, -0.006, 0.02), SLATE, 0.003)
        if kind == 1:  # a drain
            k.box((-0.2, -0.17, 0.018), (0.2, -0.03, 0.026), GREY, 0.003)
            for i in range(9):
                k.box((-0.17 + i * 0.04, -0.15, 0.024), (-0.15 + i * 0.04, -0.05, 0.028), RUBBER, 0)
        for i in range(5 + kind):
            D.tuft(k, (r.uniform(-0.5, 0.5), r.uniform(0.16, 0.34), 0), 10, r.uniform(0.09, 0.24), i + kind * 11)
        for i in range(8):
            k.blade((r.uniform(-0.45, 0.45), r.uniform(-0.17, -0.02), 0.024), (r.uniform(-1, 1), r.uniform(-1, 1), 0.1), 0.06, 0.03, (REED, LEAF)[i % 2], 0.2, 2)
        k.done()


@kit
def CR_G():
    k = K("CR_G_Leaves_A")
    r = k.r
    for i in range(16):
        t = r.uniform(0, TAU)
        k.blade((r.gauss(0, 0.28), r.gauss(0, 0.28), 0.026), (math.cos(t), math.sin(t), 0.12), r.uniform(0.04, 0.09), 0.032, (REED, LEAF, REED)[i % 3], 0.3, 3)
    k.done()
    k = K("CR_G_Hatch")
    k.disc((0, 0, 0.012), (0, 0, 1), 0.36, 0.03, TREAD, 32)
    k.disc((0, 0, 0.012), (0, 0, 1), 0.41, 0.026, CONCRETE, 32)
    for t in (0.4, 0.4 + math.pi):
        k.box((math.cos(t) * 0.24 - 0.03, math.sin(t) * 0.24 - 0.012, 0.02), (math.cos(t) * 0.24 + 0.03, math.sin(t) * 0.24 + 0.012, 0.031), RUBBER, 0)
    k.done()
    for name, seed in (("CR_G_Grass_A", 1), ("CR_G_Grass_B", 2)):
        k = K(name, seed)
        for i in range(9):
            D.tuft(k, (r.gauss(0, 0.26), r.gauss(0, 0.26), 0), 11, r.uniform(0.08, 0.2), i + seed * 30)
        for i in range(4):
            D.stone(k, (r.gauss(0, 0.3), r.gauss(0, 0.3), 0), r.uniform(0.01, 0.03), i + seed)
        k.done()


# ================================================================ doors
HALF, DEEP, HIGH = 0.41, 0.035, 2.2


def jambs(sheet_, over, w=0.09, d=0.13):
    """What stands round the leaf, and the wall over it."""
    def make(k):
        for s in (-1, 1):
            k.box((min(s * 0.5, s * (0.5 - w)), -d, 0), (max(s * 0.5, s * (0.5 - w)), d, HIGH + 0.02), sheet_, 0.008)
        k.box((-0.5, -d, HIGH + 0.01), (0.5, d, HIGH + 0.11), sheet_, 0.008)
        k.box((-0.5, -0.1, HIGH + 0.11), (0.5, 0.1, 3.0), over, 0.004)
        k.box((-0.42, -0.1, 0), (0.42, 0.1, 0.02), sheet_, 0.004)
    return make


def both(f):
    """The leaf looks the same from both sides."""
    def make(k):
        for turn in (0, 180):
            n = len(k.bm.verts)
            f(k)
            if turn:
                k.bm.verts.ensure_lookup_table()
                for v in k.bm.verts[n:]:
                    v.co.y = -v.co.y
                flip(k, n)
    return make


def flip(k, first):
    k.bm.verts.index_update()
    for f in k.bm.faces:
        if f.verts[0].index >= first:
            f.normal_flip()


@kit
def TW_D_Clan():
    def leaf(k):
        r = random.Random(3)
        x = -HALF
        while x < HALF - 0.02:
            w = min(r.uniform(0.11, 0.17), HALF - x)
            k.box((x + 0.002, -DEEP + r.uniform(-0.004, 0.004), 0.03), (x + w - 0.002, 0, HIGH - r.uniform(0, 0.02)), LOG, 0.007)
            x += w
        for z in (0.32, 1.1, 1.88):
            k.pole((-HALF + 0.02, -DEEP - 0.018, z), (HALF - 0.02, -DEEP - 0.018, z), 0.024, CANE, 8, 0.004)
            for x in (-0.28, 0.0, 0.28):
                k.tie((x, -DEEP - 0.018, z), (1, 0, 0), 0.025, 4)
        D.mask(k, (0, -DEEP - 0.005, 1.5), 0.36, 0.62, 0.055, 21)
        k.tube([(0.3, -DEEP - 0.01, 0.98), (0.31, -DEEP - 0.06, 0.96), (0.31, -DEEP - 0.06, 0.82), (0.3, -DEEP - 0.01, 0.8)], 0.012, ROPE, 6)
        D.rag(k, -0.36, -0.1, 0.35, 1.05, -DEEP - 0.045, FADED, 7, 3, 0.02, 1)
    door("TW_D_Clan", jambs(LOG, MAT), both(leaf))


@kit
def TW_D_Hall():
    def leaf(k):
        for s in (-1, 1):
            k.box((min(0.003 * s, s * HALF), -DEEP, 0.03), (max(0.003 * s, s * HALF), 0, HIGH), LOG, 0.01)
            D.mask(k, (s * 0.205, -DEEP - 0.002, 1.35), 0.33, 1.1, 0.05, 30 + s)
            for z in (0.18, 0.42, 0.6, 2.05):
                D.arc(k, (s * 0.205, z), 0.075, 0, 360, 0.03, DEEP, DEEP + 0.016, (CLAY, BONE, RED, CLAY)[int(z * 3) % 4], 20)
                k.disc((s * 0.205, -DEEP - 0.006, z), (0, 1, 0), 0.03, 0.018, BONE, 10)
        k.tube([(0.05, -DEEP - 0.01, 0.95), (0.05, -DEEP - 0.07, 0.93), (0.05, -DEEP - 0.07, 0.72), (0.05, -DEEP - 0.01, 0.7)], 0.016, BONE, 8)
    door("TW_D_Hall", jambs(LOG, MAT), both(leaf))


@kit
def TW_D_Scrap():
    def leaf(k):
        k.box((-HALF, -DEEP, 0.03), (HALF, 0, HIGH), GREEN, 0.006)
        for z in (0.12, 1.05, 2.05):
            k.box((-HALF + 0.01, -DEEP - 0.02, z - 0.045), (HALF - 0.01, -DEEP, z + 0.045), RUST, 0.005)
            k.bolts([(x, -DEEP - 0.02, z) for x in (-0.36, -0.18, 0.0, 0.18, 0.36)], rad=0.013)
        D.scraps(k, 4, (-HALF + 0.03, HALF - 0.03, 0.2, 1.95), DEEP + 0.004, 13, size=(0.16, 0.36), step=0.005)
        k.box((-0.2, -DEEP - 0.03, 1.56), (0.2, -DEEP - 0.012, 1.7), RUBBER, 0.004)
        D.surround(k, -0.2, 0.2, 1.57, 1.69, 0.025, DEEP, DEEP + 0.045, GREY, 0.004)
        for i in range(5):
            k.pole((-0.16 + i * 0.08, -DEEP - 0.038, 1.56), (-0.16 + i * 0.08, -DEEP - 0.038, 1.7), 0.007, RUST, 6)
        c = (0.22, -DEEP - 0.055, 1.12)
        k.tube([(c[0] + math.cos(t) * 0.085, c[1], c[2] + math.sin(t) * 0.085) for t in [TAU * i / 16 for i in range(17)]], 0.011, OCHRE, 7)
        for i in range(3):
            t = TAU * i / 3
            k.pole(c, (c[0] + math.cos(t) * 0.085, c[1], c[2] + math.sin(t) * 0.085), 0.008, OCHRE, 6)
        k.disc((c[0], c[1] + 0.025, c[2]), (0, 1, 0), 0.03, 0.06, GREY, 10)
    door("TW_D_Scrap", jambs(RUST, IRON), both(leaf))


@kit
def TW_D_Plank():
    def leaf(k):
        r = random.Random(8)
        x = -HALF
        while x < HALF - 0.02:
            w = min(r.uniform(0.1, 0.18), HALF - x)
            k.box((x + 0.003, -DEEP + r.uniform(-0.005, 0.005), 0.03 + r.uniform(0, 0.02)), (x + w - 0.003, 0, HIGH - r.uniform(0, 0.03)), r.choice((PEEL, WOOD, WOOD)), 0.005)
            x += w
        for a, b in (((-0.36, 0.35), (0.36, 0.35)), ((-0.36, 1.75), (0.36, 1.75)), ((-0.34, 0.4), (0.34, 1.7))):
            t = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
            c, h = Vector(((a[0] + b[0]) / 2, -DEEP - 0.012, (a[1] + b[1]) / 2)), math.hypot(b[0] - a[0], b[1] - a[1]) / 2
            k.box((c.x - h, c.y - 0.011, c.z - 0.055), (c.x + h, c.y + 0.011, c.z + 0.055), WOOD, 0.005, ry(-t))
        k.bolts([(x, -DEEP - 0.024, z) for x in (-0.3, -0.1, 0.1, 0.3) for z in (0.35, 1.75)], rad=0.009, sheet=RUST)
        D.bent(k, (0.1, -DEEP - 0.03, 1.1), 0.36, 0.42, ZINC, ry(6), 3, 0.05)
        for z in (0.35, 1.75):
            k.box((-HALF, -DEEP - 0.034, z - 0.022), (-0.1, -DEEP - 0.024, z + 0.022), RUST, 0.003)
        D.chain(k, (0.3, -DEEP - 0.03, 1.2), (0.38, -DEEP - 0.03, 1.1), 0.06, 0.02)
    door("TW_D_Plank", jambs(WOOD, IRON), both(leaf))


@kit
def TW_D_Concord():
    def leaf(k):
        k.box((-HALF, -DEEP + 0.006, 0.02), (HALF, 0, HIGH), SLATE, 0.004)
        for z0, z1 in ((0.06, 0.72), (0.76, 1.2)):
            D.coffer(k, -HALF + 0.02, HALF - 0.02, z0, z1, DEEP - 0.004, WHITE, GREY, 2, 0.03, 0.008)
        D.surround(k, -0.29, 0.29, 1.3, 2.04, 0.05, 0, DEEP + 0.012, WHITE, 0.005)
        D.pane(k, -0.29, 0.29, 1.3, 2.04, -DEEP - 0.001, 2, 3, GOLD, 0.012)
        k.box((-HALF, -DEEP - 0.014, 1.225), (HALF, 0, 1.245), GOLD, 0.002)
        D.arc(k, (0.0, 0.98), 0.12, 0, 360, 0.025, DEEP, DEEP + 0.014, GOLD, 28)
        k.pole((0.33, -DEEP - 0.055, 0.82), (0.33, -DEEP - 0.055, 1.18), 0.012, GOLD, 10)
        for z in (0.86, 1.14):
            k.pole((0.33, -DEEP - 0.055, z), (0.33, -DEEP, z), 0.009, GOLD, 8)
        k.box((-HALF + 0.03, -DEEP - 0.01, 0.03), (HALF - 0.03, -DEEP, 0.15), GREY, 0.003)
    door("TW_D_Concord", jambs(WHITE, WHITE), both(leaf))
