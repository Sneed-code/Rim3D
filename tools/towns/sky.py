"""The towns in the air (docs/design/sky-towns.md): the Pantiles of the Serpentrix, RT_Ser_*, all clay, limewash and glazed scales, and
the Weather Office of the Buteos, RT_But_*, all split shingle, masts and louvres. Their landing places, and what stands round those."""
import math
import random

from mathutils import Vector

import detail as D
from kit import (BEAM, BONE, BRASS, CLAY, CLOTH, FADED, FIRED, GLASS, GLAZE_BROWN, GLAZE_GOLD, GLAZE_GREEN, GREY, IRON, K, LEAD, LEAF, LIME, LINEN, LOG, PAINT_CREAM,
                 PAINT_RED, ROPE, RUBBER, RUST, S, SILT, SILVER, SLATE, STONE, TAR, WOOD, FIRE, kit, noise, rx, ry, rz)
from races import TAU, TOP, around, boards, fill_with, framed_door, ground, masonry, roofset, twoways

GREENS = (GLAZE_GREEN, GLAZE_GREEN, GLAZE_BROWN)


# ---- scales and feathers ----
def scale(k, at, ways, w, h, thick, sheet, point=0.0, lo=-9.0, hi=9.0):
    """One tile hung by its upper edge: `ways` are its right, its down and its outward direction. Round at the foot, or drawn to a tip."""
    right, down, out = ways
    pts = [(-w / 2, 0), (-w / 2, h * 0.55)]
    for i in range(1, 6):
        t = math.pi * i / 6
        pts.append((-w / 2 * math.cos(t), h * (0.55 + 0.45 * math.sin(t) ** (1.0 + point))))
    pts += [(w / 2, h * 0.55), (w / 2, 0)]
    pts = [(min(hi, max(lo, x)), y) for x, y in pts]
    # A tile cut at the piece's edge keeps the two ends of its cut, not the points between them.
    pts = [p for i, p in enumerate(pts) if not (0 < i < len(pts) - 1 and p[0] in (lo, hi) and pts[i - 1][0] == p[0] == pts[i + 1][0])]
    out_ = [at + right * x + down * y + out * (thick * (0.4 + 0.9 * y / h)) for x, y in pts]
    k.plate(out_, thick, sheet)


def skin_pattern(col, row, cols=5, rows=7):
    """A snake's back: dark diamonds with a gold eye on green, that meet from one metre to the next."""
    a, b = abs((col % cols) - (cols - 1) / 2), abs((row % rows) - (rows - 1) / 2)
    d = a / (cols / 2) + b / (rows / 2)
    return GLAZE_GOLD if d < 0.15 else GLAZE_BROWN if d < 0.72 else GLAZE_GREEN


def scale_roof(k, x0, x1, y0, y1, rise, seed):
    r = random.Random(seed * 19 + 3)
    steep = math.sqrt(1 + rise * rise)
    right, down, out = Vector((1, 0, 0)), Vector((0, -1, -rise)) / steep, Vector((0, -rise, 1)) / steep
    k.poly([(x1, y0, y0 * rise - 0.014), (x0, y0, y0 * rise - 0.014), (x0, y1, y1 * rise - 0.014), (x1, y1, y1 * rise - 0.014)], WOOD)
    k.poly([(x0, y0, y0 * rise + 0.006), (x1, y0, y0 * rise + 0.006), (x1, y1, y1 * rise + 0.006), (x0, y1, y1 * rise + 0.006)], TAR)
    e, w = 1 / 7, 0.2
    first, last = math.floor(y0 / e + 0.01), math.ceil(y1 / e - 0.01)
    for j in range(first, last):
        if j * e + 0.05 >= y1:
            break  # the row before reaches the edge already
        top = min(y1, (j + 1) * e + 0.05)
        off = 0.0 if j % 2 else 0.5
        for i in range(-1, 7):
            c = -0.5 + w * (i + 0.5 + off)
            if c + w / 2 < x0 + 0.01 or c - w / 2 > x1 - 0.01:
                continue
            slip = 0.02 if r.random() < 0.05 else r.uniform(0, 0.006)
            at = Vector((c + r.uniform(-0.002, 0.002), top, top * rise + 0.012 + r.uniform(0, 0.004)))
            scale(k, at, (right, down, out), w * 0.97, (e + 0.075) * steep + slip, 0.014, skin_pattern(i, j) if r.random() < 0.94 else r.choice(GREENS + (CLAY,)), 0.0, x0 - c, x1 - c)


def scale_band(k, x0, x1, z0, rows, y=-0.09, sheets=None, e=0.115, w=0.166, seed=0, point=0.0):
    """Rows of tiles hung on an upright wall."""
    r = random.Random(seed + 5)
    right, down, out = Vector((1, 0, 0)), Vector((0, 0.05, -1)).normalized(), Vector((0, -1, -0.05)).normalized()
    n = round((x1 - x0) / w)
    w = (x1 - x0) / n
    for j in range(rows):
        for i in range(-1, n + 1):
            c = x0 + w * (i + (0.5 if j % 2 else 1.0))
            if c + w / 2 < x0 + 0.01 or c - w / 2 > x1 - 0.01:
                continue
            scale(k, Vector((c, y, z0 + e * (j + 1) + 0.055)), (right, down, out), w * 0.97, e + 0.06, 0.013, sheets(i, j) if sheets else r.choice(GREENS), point, x0 - c, x1 - c)


# ---- the Pantiles (Serpentrix) ----
def lime_wall(name, shift, extra=None, hole=None, band=True):
    """Limewash on rammed clay, warm slabs at its foot, a hem of glazed scales under the eave, a rope of clay under the hem."""
    k = K(name, shift)
    for a in around(hole) if hole else ((-0.5, 0.5, 0, TOP),):
        k.skin(*a, 0.07, LIME, max(3, round((a[1] - a[0]) * 10)), max(3, round((a[3] - a[2]) * 9)), 0.013, shift)
    masonry(k, -0.5, 0.5, 0, 0.5, STONE, (0.13, 0.2), (0.24, 0.5), 0.12, 0.03, back=FIRED)
    if band:
        scale_band(k, -0.5, 0.5, 2.5, 4, -0.085, lambda i, j: skin_pattern(i, j, 6, 4), seed=shift)
    k.tube([(-0.5 + i / 16, -0.105 - 0.012 * math.cos(i * math.pi / 2), 2.5 + 0.012 * math.sin(i * math.pi / 2)) for i in range(17)], 0.027, CLAY, 8)
    k.tube([(-0.5 + i / 16, -0.105 + 0.012 * math.cos(i * math.pi / 2), 2.5 - 0.012 * math.sin(i * math.pi / 2)) for i in range(17)], 0.027, FIRED, 8)
    ground(k, shift + 400, STONE)
    if extra:
        extra(k)
    k.done()


def lens(t, wide):
    return wide * math.sin(math.pi * t) ** 0.75


def slit(k, z0, z1, wide, box, frame=CLAY, glass=GLASS, y=-0.1):
    """A window like a snake's eye: an upright lens in a clay surround, leaded glass, the bar down its middle for a pupil."""
    n = 18
    for s in (-1, 1):
        def edge(j, s=s):
            t = j / n
            return s * max(0.001, lens(t, wide)), z0 + (z1 - z0) * t

        def face(i, j, s=s):
            x, z = edge(j, s)
            return Vector((x + (s * box - x) * i / 3, y - 0.02 * math.sin(math.pi * i / 3), z))
        k.grid(face if s > 0 else lambda i, j: face(3 - i, j), 3, n, frame)
        k.grid((lambda i, j: Vector((edge(j)[0], y + 0.075 * (1 - i), edge(j)[1]))) if s > 0 else (lambda i, j: Vector((edge(j)[0], y + 0.075 * i, edge(j)[1]))), 1, n, FIRED)
        k.tube([(edge(j)[0], y - 0.012, edge(j)[1]) for j in range(n + 1)], 0.026, FIRED, 8)
    k.poly([(-box, y + 0.07, z0), (box, y + 0.07, z0), (box, y + 0.07, z1), (-box, y + 0.07, z1)], glass)
    k.box((-0.012, y + 0.035, z0 + 0.05), (0.012, y + 0.072, z1 - 0.05), LEAD, 0.004)
    for i in range(1, 6):
        z = z0 + (z1 - z0) * i / 6
        h = lens(i / 6, wide)
        for s in (-1, 1):
            k.pole((0, y + 0.06, z), (s * h, y + 0.06, z + 0.09), 0.007, LEAD, 6)
    for s in (-1, 1):  # the surround's outer edge, back to the wall
        k.box((min(s * (box - 0.012), s * (box + 0.022)), y - 0.004, z0 - 0.01), (max(s * (box - 0.012), s * (box + 0.022)), y + 0.1, z1 + 0.012), frame, 0.005)
    k.box((-box - 0.022, y - 0.004, z1), (box + 0.022, y + 0.1, z1 + 0.024), frame, 0.005)
    k.box((-box - 0.05, y - 0.08, z0 - 0.09), (box + 0.05, y + 0.06, z0 - 0.01), STONE, 0.018)


def spiral(k, c, rad, turns, wide, y, sheet, way=1):
    """A coil in relief, drawn thinner to its middle."""
    n = int(turns * 26)
    pts = []
    for i in range(n + 1):
        t = i / n
        a, q = way * TAU * turns * t, rad * (1 - 0.93 * t)
        pts.append((c[0] + math.cos(a) * q, y, c[1] + math.sin(a) * q))
    for i, (a, b) in enumerate(zip(pts, pts[1:])):
        k.pole(a, b, wide * (1 - 0.6 * i / n), sheet, 7)


@kit
def RT_Ser_Wall():
    def a(k):  # nothing on it but its years: a patch where the wash came off, three tiles pressed in to stop a crack, an iron tie
        k.lump((0.2, -0.062, 0.86), (0.15, 0.018, 0.12), FIRED, 0.3, 11, 4)
        k.lump((0.2, -0.066, 0.86), (0.11, 0.02, 0.085), CLAY, 0.3, 12, 4)
        for i, sheet in enumerate((GLAZE_GREEN, GLAZE_BROWN, GLAZE_GREEN)):
            scale(k, Vector((-0.27 + 0.055 * i, -0.083, 2.02 - 0.15 * i)), (Vector((1, 0, 0.12)).normalized(), Vector((0.12, 0, -1)).normalized(), Vector((0, -1, 0))), 0.12, 0.14, 0.012, sheet)
        k.tube([(0.3 + 0.045 * math.sin(t * 0.7), -0.092, 2.12 + 0.028 * t) for t in range(-4, 5)], 0.011, IRON, 7, True)
        k.bolt((0.3, -0.1, 2.12), (0, -1, 0), 0.02, IRON)

    def b(k):  # a coil in fired clay
        spiral(k, (0, 1.55), 0.34, 3.4, 0.032, -0.105, CLAY)
        k.disc((0, -0.12, 1.55), (0, 1, 0), 0.03, 0.03, GLAZE_GOLD, 14)

    def c(k):  # a pierced screen: warm air out, cold air not in
        k.box((-0.3, -0.115, 1.2), (0.3, -0.05, 2.0), FIRED, 0.012)
        for j in range(6):
            for i in range(4 - j % 2):
                x, z = -0.21 + 0.14 * i + 0.07 * (j % 2), 1.27 + 0.13 * j
                k.disc((x, -0.118, z), (0, 1, 0), 0.044, 0.006, RUBBER, 14)
                D.arc(k, (x, z), 0.052, 0, 360, 0.016, 0.115, 0.132, CLAY, 14)
        k.box((-0.35, -0.15, 1.12), (0.35, -0.05, 1.2), STONE, 0.014)

    def d(k):  # a sample board: the glazes one can order
        k.box((-0.33, -0.11, 0.95), (0.33, -0.06, 1.95), WOOD, 0.01)
        for j in range(5):
            for i in range(3):
                if (i, j) != (1, 3):
                    scale(k, Vector((-0.2 + 0.2 * i, -0.115, 1.88 - 0.18 * j)), (Vector((1, 0, 0)), Vector((0, 0, -1)), Vector((0, -1, 0))), 0.15, 0.15, 0.012,
                          (GLAZE_GREEN, GLAZE_GOLD, GLAZE_BROWN, CLAY, FIRED, LIME)[(i * 2 + j) % 6])
                    k.bolt((-0.2 + 0.2 * i, -0.13, 1.86 - 0.18 * j), (0, -1, 0), 0.006, BRASS)
    for i, (letter, extra) in enumerate((("A", a), ("B", b), ("C", c), ("D", d))):
        lime_wall(f"RT_Ser_Wall_{letter}", i, extra)
    lime_wall("RT_Ser_Wall_W", 5, lambda k: slit(k, 0.78, 2.36, 0.2, 0.27), (-0.27, 0.27, 0.78, 2.36))
    k = K("RT_Ser_Fill", 1)  # the gable over the walls
    k.skin(-0.5, 0.5, 0, 1, 0.065, LIME, 8, 8, 0.012, 4)
    k.done()


@kit
def RT_Ser_Corner():
    """A corner wound like a coil: a round pier under a clay rope that goes round it from the foot to the eave."""
    k = K("RT_Ser_Corner")
    k.grid(lambda i, j: Vector((-0.02 + math.cos(TAU * i / 24) * (0.235 + 0.006 * noise.noise(Vector((i, j, 1)))), -0.02 + math.sin(TAU * i / 24) * (0.235 + 0.006 * noise.noise(Vector((i, j, 1)))), TOP * j / 12)), 24, 12, LIME, True)
    n = 150
    for off, sheet in ((0, CLAY), (0.5, GLAZE_BROWN)):
        k.tube([(-0.02 + math.cos(TAU * (6 * i / n + off)) * 0.245, -0.02 + math.sin(TAU * (6 * i / n + off)) * 0.245, 0.42 + 2.2 * i / n) for i in range(n + 1)], 0.034, sheet, 8, True)
    k.turned((-0.02, -0.02, 0), [(0.31, 0), (0.32, 0.3), (0.28, 0.42), (0.24, 0.46)], STONE, 24)
    k.turned((-0.02, -0.02, 2.6), [(0.24, 0), (0.3, 0.06), (0.3, 0.14), (0.27, 0.2), (0.27, 0.4)], FIRED, 24)

    def side(way):
        k.skin(0.05, 0.5, 0, TOP, 0.07, LIME, 5, 24, 0.012, way)
        masonry(k, 0.12, 0.5, 0, 0.5, STONE, (0.13, 0.2), (0.24, 0.5), 0.12, 0.03, back=FIRED)
        scale_band(k, 0.168, 0.5, 2.5, 4, -0.085, lambda i, j: skin_pattern(i, j, 6, 4), seed=way)
        k.tube([(0.1, -0.105, 2.5), (0.5, -0.105, 2.5)], 0.034, CLAY, 8)
    twoways(k, side)
    k.done()


@kit
def RT_Ser_Door():
    def over(k):
        k.skin(-0.5, 0.5, 2.48, TOP, 0.07, LIME, 8, 5, 0.012, 3)

    def arch(k):
        for i in range(17):  # scales stand round the head of the door like a hood
            t = math.pi * i / 16
            c, out = Vector((0, -0.13, 2.36)), Vector((math.cos(t), 0, math.sin(t) * 0.75))
            side = Vector((-math.sin(t), 0, math.cos(t)))
            for ring, (q, sheet) in enumerate(((0.62, GLAZE_GREEN), (0.74, GLAZE_BROWN))):
                scale(k, c + out * (q - 0.12), (side, out, Vector((0, -1, 0))), 0.125, 0.17, 0.014 + 0.004 * ring, GLAZE_GOLD if i % 4 == 2 and ring == 0 else sheet)

    def b(k):
        arch(k)
        for s in (-1, 1):  # a coil on either side, a lamp bowl on the head of each
            n = 60
            k.tube([(s * 0.78 + math.cos(TAU * 4 * i / n) * 0.1 * (1 - 0.35 * i / n), -0.24 + math.sin(TAU * 4 * i / n) * 0.1 * (1 - 0.35 * i / n), 0.05 + 1.0 * i / n) for i in range(n + 1)], 0.045, CLAY, 9, True)
            k.turned((s * 0.78, -0.24, 0), [(0.17, 0), (0.17, 0.05), (0.12, 0.08), (0.05, 0.1), (0.05, 1.02), (0.12, 1.08), (0.15, 1.17), (0.14, 1.18), (0.1, 1.11)], FIRED, 20)
            k.lump((s * 0.78, -0.24, 1.13), (0.085, 0.085, 0.03), FIRE, 0.3, 4)
    framed_door("RT_Ser_Door_A", FIRED, over, 0.05, arch)
    framed_door("RT_Ser_Door_B", FIRED, over, 0.12, b)


@kit
def RT_Ser_Roof():
    def spine(k, rise, board):  # keeled tiles, each over the next, like a backbone
        for i in range(6):
            x = -0.5 + i / 6
            sheet = GLAZE_GOLD if i == 4 else GLAZE_BROWN if i % 3 else GLAZE_GREEN

            def saddle(u, v, x=x, low=0.0):  # a keel along its middle, the foot lifted off the next one
                q = u / 6 - 1
                side = 0.19 * q + 0.02 * math.sin(math.pi * abs(q)) * (1 if q > 0 else -1)
                return Vector((x - 0.015 + 0.192 * v / 3, side, 0.2 - 0.19 * rise * abs(q) ** 1.25 - 0.05 * abs(q) + 0.024 * (1 - v / 3) - low))
            k.grid(lambda u, v, f=saddle: f(12 - u, v), 12, 3, sheet)
            k.plate([saddle(u, 0) for u in range(0, 13, 2)] + [saddle(u, 0, low=0.016) for u in range(12, -1, -2)], 0.004, sheet)
        for i in range(6):  # the keel: a row of low spines
            x = -0.5 + (i + 0.5) / 6
            k.pole((x - 0.04, 0, 0.2), (x + 0.045, 0, 0.255), 0.02, GLAZE_BROWN if i % 3 else GLAZE_GREEN, 8, 0.0, 0.45)

    def tail(k, rise, board):  # the ridge ends in a tail curled over itself
        pts = []
        for i in range(34):
            t = i / 33
            a, q = -math.pi / 2 + TAU * 1.35 * t, 0.2 * (1 - 0.75 * t)
            pts.append(((0.0), -0.02 - math.cos(a) * q * 1.0 - 0.02, 0.4 + math.sin(a) * q))
        k.tube([(0, 0.18, 0.17), (0, 0.06, 0.18)] + pts, 0.045, GLAZE_BROWN, 10, True)
        k.box((-0.07, -0.05, -0.3), (0.07, 0.04, 0.2), FIRED, 0.02)
        k.lump((0, -0.04, 0.4), (0.055, 0.055, 0.055), GLAZE_GOLD, 0.02, 1, 3)
    roofset("Ser", 0.75, scale_roof, FIRED, 0.44, spine, tail, gable=lambda k, x0, x1, z0, z1: k.skin(x0, x1, z0, z1, 0.065, LIME, 8, 8, 0.012, 4))


@kit
def RT_Ser_Flat():
    """A terrace on the roof for lying in the sun and for coming home on: dark slabs that hold the heat."""
    k = K("RT_Ser_Flat", 1)
    k.box((-0.5, 0, -0.02), (0.5, 1, 0.07), FIRED, 0)
    r = k.r
    for i, (x0, x1, y0, y1) in enumerate(((-0.5, 0.0, 0.0, 0.55), (0.0, 0.5, 0.0, 0.4), (0.0, 0.5, 0.4, 1.0), (-0.5, 0.0, 0.55, 1.0))):
        S.block(k, (x0 + 0.006, y0 + 0.006, 0.05), (x1 - 0.006, y1 - 0.006, 0.1 + r.uniform(0, 0.008)), 0.01, 0.004, SLATE if i % 3 else STONE)
    k.done()
    k = K("RT_Ser_Parapet", 2)
    k.box((-0.5, -0.08, -0.3), (0.5, 0.1, 0.36), LIME, 0)
    k.skin(-0.5, 0.5, -0.3, 0.36, 0.085, LIME, 8, 5, 0.01, 6)
    scale_band(k, -0.5, 0.5, 0.3, 1, -0.1, lambda i, j: skin_pattern(i, 1, 6, 4))
    for i in range(6):  # tiles lie across its top
        x = -0.5 + i / 6
        k.grid(lambda u, v, x=x, i=i: Vector((x + (1 / 6 + 0.012) * v - 0.004, 0.01 - math.cos(math.pi * u / 8) * 0.17, 0.4 + math.sin(math.pi * u / 8) * 0.075 + 0.007 * (i % 2) + 0.006 * v)), 8, 1, GREENS[i % 3])
    k.done()
    k = K("RT_Ser_ParapetCorner")
    for a, b in (((0.12, -0.085, -0.3), (1.0, 0.1, 0.4)), ((-0.085, 0.12, -0.3), (0.1, 1.0, 0.4))):
        k.box(a, b, LIME, 0.02)
    k.turned((0.02, 0.02, -0.3), [(0.17, 0), (0.17, 0.75), (0.21, 0.8), (0.21, 0.88), (0.12, 0.95), (0.08, 1.02)], FIRED, 20)
    k.turned((0.02, 0.02, 0.7), [(0.05, 0), (0.11, 0.05), (0.13, 0.13), (0.1, 0.22), (0.03, 0.29), (0.01, 0.31)], GLAZE_GREEN, 20)
    k.done()


def coil_stack(k, x, y, z0, z1, rad):
    """A flue wound from ropes of clay, as pots are begun."""
    turns = (z1 - z0) / 0.12
    n = int(turns * 16)
    k.turned((x, y, z0), [(rad * 1.0, 0), (rad * 0.82, z1 - z0)], FIRED, 18)
    k.tube([(x + math.cos(TAU * turns * i / n) * rad * (1 - 0.2 * i / n), y + math.sin(TAU * turns * i / n) * rad * (1 - 0.2 * i / n), z0 + (z1 - z0) * i / n) for i in range(n + 1)], 0.063, CLAY, 7, True)
    k.turned((x, y, z1), [(rad * 0.9, 0), (rad * 1.15, 0.05), (rad * 1.15, 0.12), (rad * 0.7, 0.13), (rad * 0.62, 0.0)], FIRED, 18)


@kit
def RT_Ser_Small():
    k = K("RT_Ser_Crown_Stack")
    coil_stack(k, 0, 0, -1.2, 1.25, 0.24)
    for i in range(5):
        a = TAU * i / 5
        k.pole((math.cos(a) * 0.2, math.sin(a) * 0.2, 1.33), (math.cos(a) * 0.2, math.sin(a) * 0.2, 1.62), 0.02, FIRED, 7)
    k.turned((0, 0, 1.6), [(0.34, 0), (0.33, 0.04), (0.2, 0.17), (0.05, 0.26), (0.03, 0.34)], GLAZE_GREEN, 20)
    k.done()
    k = K("RT_Ser_Crown_Bed")  # on the terrace: a bed of dark stone, a bolster, somebody's cup
    S.block(k, (-0.95, -0.5, 0.1), (0.95, 0.5, 0.42), 0.05, 0.012, STONE)
    S.block(k, (-1.0, -0.55, 0.42), (1.0, 0.55, 0.54), 0.045, 0.008, SLATE)
    k.lump((-0.72, 0.0, 0.62), (0.17, 0.4, 0.1), FADED, 0.1, 2, 3)
    k.cloth(-0.1, 0.7, 0.2, 0.56, -0.57, LINEN, 0.02, 2, 0.02, 4)
    k.box((-0.1, -0.565, 0.545), (0.7, 0.3, 0.557), LINEN, 0.004, rz(3))
    k.turned((1.15, 0.3, 0.1), [(0.09, 0), (0.15, 0.13), (0.14, 0.27), (0.06, 0.36), (0.08, 0.41), (0.06, 0.4)], GLAZE_GREEN, 18)
    k.turned((0.85, -0.3, 0.54), [(0.02, 0), (0.035, 0.03), (0.04, 0.07), (0.034, 0.07), (0.028, 0.03)], GLAZE_GOLD, 12)
    k.done()
    k = K("RT_Ser_Hang_Slough")  # last year's skins, hung out: one is proud of a whole one
    k.pole((-0.42, -0.16, 2.2), (0.42, -0.16, 2.2), 0.017, BRASS, 8)
    for i, (x, w, z) in enumerate(((-0.22, 0.24, 0.72), (0.14, 0.2, 0.95))):
        def hide(u, v, x=x, w=w, z=z, i=i, back=0.0):
            t = v / 14
            half = w / 2 * (1 - 0.75 * t ** 2.2)
            return Vector((x + (u / 6 - 0.5) * 2 * half + 0.03 * math.sin(t * 5 + i), -0.17 - 0.02 * math.cos(u / 6 * TAU * 1.5 + i) - 0.012 * math.sin(t * 9) + back, 2.2 - (2.2 - z) * t))
        k.grid(lambda u, v, h=hide: h(u, 14 - v), 6, 14, BONE)
        k.grid(lambda u, v, h=hide: h(u, v, back=0.004), 6, 14, BONE)
        for v in range(1, 14, 2):
            k.tube([hide(u, v) - Vector((0, 0.004, 0)) for u in range(7)], 0.004, GLAZE_BROWN, 4)
    for x in (-0.4, 0.4):
        k.pole((x, -0.05, 2.2), (x, -0.17, 2.2), 0.013, BRASS, 7)
    k.done()
    k = K("RT_Ser_Hang_Lamp")
    k.tube([(0, -0.02, 2.0), (0, -0.06, 2.09), (0, -0.2, 2.14), (0, -0.33, 2.1), (0, -0.36, 2.02), (0, -0.36, 1.96)], 0.014, IRON, 7, True)
    k.turned((0, -0.36, 1.62), [(0.03, 0), (0.1, 0.05), (0.13, 0.14), (0.09, 0.25), (0.04, 0.31), (0.05, 0.33), (0.02, 0.36)], GLAZE_GOLD, 18)
    for row, (z, q) in enumerate(((1.7, 0.119), (1.775, 0.128), (1.835, 0.107))):  # pierced all round, the light comes out in spots
        for i in range(9):
            a = TAU * (i + 0.5 * (row % 2)) / 9
            k.disc((math.cos(a) * q, -0.36 + math.sin(a) * q, z), (math.cos(a), math.sin(a), 0), 0.013 - 0.002 * row, 0.006, FIRE, 10)
    k.done()
    k = K("RT_Ser_Foot_Tiles")  # spares, stacked on edge
    for j in range(2):
        for i in range(13 - 4 * j):
            x = -0.36 + 0.055 * i + 0.1 * j
            k.plate([(x, -0.32, 0.02 + 0.19 * j), (x + 0.02, -0.32, 0.19 + 0.19 * j), (x + 0.02, -0.14, 0.19 + 0.19 * j), (x, -0.14, 0.02 + 0.19 * j)], 0.018, (GLAZE_GREEN, GLAZE_BROWN, CLAY)[(i // 5 + j) % 3])
    k.box((-0.42, -0.34, 0), (0.42, -0.12, 0.02), WOOD, 0.004)
    k.done()
    k = K("RT_Ser_Foot_Pots")
    for i, (x, y, s, c) in enumerate(((-0.27, -0.24, 1.0, GLAZE_GREEN), (0.06, -0.21, 0.72, CLAY), (0.31, -0.25, 0.85, GLAZE_BROWN))):
        k.turned((x, y, 0), [(0.08 * s, 0), (0.15 * s, 0.14 * s), (0.16 * s, 0.26 * s), (0.1 * s, 0.4 * s), (0.11 * s, 0.45 * s), (0.09 * s, 0.44 * s), (0.09 * s, 0.38 * s)], c, 20)
        k.lump((x, y, 0.4 * s), (0.08 * s, 0.08 * s, 0.03), SILT, 0.2, i)
        for q in range(9):
            a = TAU * q / 9 + i
            k.blade((x + math.cos(a) * 0.03, y + math.sin(a) * 0.03, 0.41 * s), (math.cos(a) * 0.5, math.sin(a) * 0.5, 1.0), 0.3 + 0.1 * (q % 3), 0.035, LEAF, 0.6)
    k.done()


# ---- the Weather Office (Buteos) ----
def bars(row, r):
    """A buzzard's barring: pale rows, a dark one, a brown one."""
    return (SILVER, SILVER, BEAM, SILVER, WOOD)[row % 5] if r.random() < 0.9 else r.choice((SILVER, WOOD, BEAM))


def feather_roof(k, x0, x1, y0, y1, rise, seed):
    r = random.Random(seed * 23 + 9)
    steep = math.sqrt(1 + rise * rise)
    right, down, out = Vector((1, 0, 0)), Vector((0, -1, -rise)) / steep, Vector((0, -rise, 1)) / steep
    k.poly([(x1, y0, y0 * rise - 0.014), (x0, y0, y0 * rise - 0.014), (x0, y1, y1 * rise - 0.014), (x1, y1, y1 * rise - 0.014)], WOOD)
    k.poly([(x0, y0, y0 * rise + 0.006), (x1, y0, y0 * rise + 0.006), (x1, y1, y1 * rise + 0.006), (x0, y1, y1 * rise + 0.006)], TAR)
    e, w = 0.2, 1 / 7
    for j in range(math.floor(y0 / e + 0.01), math.ceil(y1 / e - 0.01)):
        top = min(y1, (j + 1) * e + 0.05)
        for i in range(-1, 8):
            c = -0.5 + w * (i + (0.5 if j % 2 else 1.0))
            if c + w / 2 < x0 + 0.01 or c - w / 2 > x1 - 0.01:
                continue
            at = Vector((c, top, top * rise + 0.012 + r.uniform(0, 0.012)))
            scale(k, at, (right, down, out), w * r.uniform(0.9, 0.98), (e + 0.09) * steep + r.uniform(-0.03, 0.035), 0.015, bars(j, r), 1.4, x0 - c, x1 - c)


def shingle_wall(name, shift, extra=None, hole=None):
    """Split shingles like breast feathers over tarred boards, a sill beam on stones to keep them off the wet."""
    k = K(name, shift)
    r = random.Random(shift * 7 + 1)
    right, down, out = Vector((1, 0, 0)), Vector((0, 0.06, -1)).normalized(), Vector((0, -1, -0.06)).normalized()
    for a in around(hole) if hole else ((-0.5, 0.5, 0, TOP),):
        k.box((a[0], -0.05, a[2]), (a[1], 0, a[3]), TAR, 0)
    e, w = 0.19, 1 / 7
    for j in range(14):
        z = 0.34 + e * j
        for i in range(-1, 8):
            c = -0.5 + w * (i + (0.5 if j % 2 else 1.0))
            lo, hi = -0.5 - c, 0.5 - c
            if hi < -w / 2 + 0.01 or lo > w / 2 - 0.01 or (hole and hole[2] - 0.05 < z + e * 0.4 < hole[3] + 0.02 and hole[0] - w * 0.4 < c < hole[1] + w * 0.4):
                continue
            scale(k, Vector((c, -0.058, min(TOP - 0.002, z + e + 0.06))), (right, down, out), w * r.uniform(0.9, 0.98), e + 0.08 + r.uniform(-0.025, 0.03), 0.015, bars(j, r), 1.4, lo, hi)
    masonry(k, -0.5, 0.5, 0, 0.2, STONE, (0.18, 0.2), (0.2, 0.45), 0.09, 0.03)
    k.box((-0.5, -0.12, 0.2), (0.5, 0, 0.37), BEAM, 0.01)
    ground(k, shift + 440, STONE)
    if extra:
        extra(k)
    k.done()


def louvres(k, x0, x1, z0, z1, y, sheet=PAINT_CREAM, n=None, frame=0.035):
    """Slats set aslant in a frame: air goes through, sun and rain do not."""
    for a, b in (((x0, y - 0.03, z0), (x0 + frame, y + 0.03, z1)), ((x1 - frame, y - 0.03, z0), (x1, y + 0.03, z1)), ((x0, y - 0.034, z0), (x1, y + 0.03, z0 + frame)), ((x0, y - 0.034, z1 - frame), (x1, y + 0.03, z1))):
        k.box(a, b, sheet, 0.006)
    n = n or max(3, round((z1 - z0) / 0.07))
    for i in range(n):
        z = z0 + frame + (z1 - z0 - 2 * frame) * (i + 0.5) / n
        k.box((x0 + frame, y - 0.03, z - 0.006), (x1 - frame, y + 0.03, z + 0.006), sheet, 0.003, rx(38), (0, y, z))


def cups(k, at, s=1.0):
    """Three cups that go round: how hard it blows."""
    x, y, z = at
    k.pole((x, y, z), (x, y, z + 0.3 * s), 0.012 * s, BRASS, 8)
    for i in range(3):
        a = TAU * i / 3 + 0.4
        e = Vector((x + math.cos(a) * 0.22 * s, y + math.sin(a) * 0.22 * s, z + 0.27 * s))
        k.pole((x, y, z + 0.27 * s), e, 0.007 * s, BRASS, 6)
        side = Vector((-math.sin(a), math.cos(a), 0))
        k.turned(e, [(0.055 * s, 0), (0.05 * s, 0.03 * s), (0.03 * s, 0.052 * s), (0.002, 0.058 * s)], BRASS, 14, side.to_track_quat("Z", "Y").to_matrix())
    k.turned((x, y, z + 0.28 * s), [(0.02 * s, 0), (0.02 * s, 0.03 * s), (0.003, 0.05 * s)], BRASS, 10)


def windsock(k, at, long=1.5, rad=0.2, sheets=(PAINT_RED, LINEN), way=0.35):
    """A sleeve of cloth on a ring, half full."""
    x, y, z = at
    c, s = math.cos(way), math.sin(way)

    def p(i, j, q=0.0):
        a, t = TAU * i / 14, j / 12
        rr = rad * (1 - 0.45 * t) + q
        drop = 0.55 * t * t * long * 0.75
        u, v = math.cos(a) * rr, math.sin(a) * rr * (1 - 0.35 * t) - drop + 0.02 * math.sin(t * 14 + a)
        return Vector((x + c * long * t * 0.9 - s * u, y + s * long * t * 0.9 + c * u, z + v))
    from kit import RED
    cloth = (RED, LINEN)
    k.grid(lambda i, j: p(i, 12 - j), 14, 12, lambda i, j: cloth[int((11.5 - j) // 2.4) % 2], True)
    k.grid(lambda i, j: p(i, j, -0.004), 14, 12, lambda i, j: cloth[int((j + 0.5) // 2.4) % 2], True)
    k.tube([p(i, 0, 0.006) for i in range(15)], 0.011, IRON, 6)


@kit
def RT_But_Wall():
    def b(k):  # a louvred box for the glass and the paper strip
        k.box((-0.27, -0.3, 1.15), (0.27, -0.06, 1.2), PAINT_CREAM, 0.008)
        louvres(k, -0.25, 0.25, 1.2, 1.75, -0.27)
        for s in (-1, 1):
            k.box((s * 0.25 - 0.015, -0.3, 1.2), (s * 0.25 + 0.015, -0.06, 1.75), PAINT_CREAM, 0.006)
        k.plate([(-0.33, -0.38, 1.74), (0.33, -0.38, 1.74), (0.33, -0.05, 1.86), (-0.33, -0.05, 1.86)], 0.025, LEAD)

    def c(k):  # a perch under the eave, scratched by claws nobody here has
        for s in (-1, 1):
            k.pole((s * 0.32, -0.04, 1.75), (s * 0.32, -0.42, 2.2), 0.03, LOG, 8)
            k.pole((s * 0.32, -0.04, 2.2), (s * 0.32, -0.5, 2.21), 0.03, LOG, 8)
            k.tie((s * 0.32, -0.42, 2.2), (0, 1, 0), 0.032, 3)
        k.pole((-0.48, -0.42, 2.25), (0.48, -0.42, 2.25), 0.038, LOG, 10, 0.006)

    def d(k):  # the week, chalked up
        k.box((-0.32, -0.125, 1.0), (0.32, -0.07, 1.85), BEAM, 0.01)
        k.box((-0.28, -0.135, 1.04), (0.28, -0.12, 1.81), SLATE, 0.004)
        for i in range(7):
            z = 1.72 - 0.1 * i
            k.box((-0.24, -0.139, z), (-0.13, -0.133, z + 0.02), BONE, 0.001)
            for j in range((i * 5) % 4 + 1):
                k.box((-0.06 + 0.07 * j, -0.139, z - 0.005), (-0.05 + 0.07 * j, -0.133, z + 0.04), BONE, 0.001, ry(20))
            if i in (2, 5):
                D.arc(k, (0.21, z + 0.015), 0.025, 0, 360, 0.008, 0.133, 0.139, BONE, 12)
    for i, (letter, extra) in enumerate((("A", None), ("B", b), ("C", c), ("D", d))):
        shingle_wall(f"RT_But_Wall_{letter}", i, extra)

    def w(k):  # a shutter that lifts like a wing
        k.box((-0.3, -0.03, 1.1), (0.3, -0.015, 2.0), GLASS, 0)
        for a, b in (((-0.36, -0.12, 1.02), (-0.29, 0, 2.08)), ((0.29, -0.12, 1.02), (0.36, 0, 2.08)), ((-0.38, -0.13, 2.0), (0.38, 0, 2.1)), ((-0.4, -0.17, 1.02), (0.4, 0, 1.1))):
            k.box(a, b, PAINT_CREAM, 0.008)
        k.box((-0.012, -0.06, 1.1), (0.012, -0.02, 2.0), PAINT_CREAM, 0.004)
        k.box((-0.3, -0.06, 1.54), (0.3, -0.02, 1.565), PAINT_CREAM, 0.004)
        c, s = math.cos(math.radians(58)), math.sin(math.radians(58))
        for x in (-0.32, 0.285):
            k.plate([(x, -0.13, 2.06), (x + 0.035, -0.13, 2.06), (x + 0.035, -0.13 - s * 0.85, 2.06 - c * 0.85), (x, -0.13 - s * 0.85, 2.06 - c * 0.85)], 0.03, PAINT_CREAM)
        for i in range(12):
            t = 0.04 + 0.8 * i / 11
            k.plate([(-0.29, -0.13 - s * t, 2.05 - c * t), (0.29, -0.13 - s * t, 2.05 - c * t), (0.29, -0.13 - s * (t + 0.06), 2.09 - c * (t + 0.06)), (-0.29, -0.13 - s * (t + 0.06), 2.09 - c * (t + 0.06))], 0.01, PAINT_CREAM)
        k.pole((0.26, -0.12, 1.2), (0.26, -0.13 - s * 0.8, 2.06 - c * 0.8), 0.012, IRON, 7)
    shingle_wall("RT_But_Wall_W", 5, w, (-0.36, 0.36, 1.02, 2.1))


@kit
def RT_But_Corner():
    k = K("RT_But_Corner", 3)

    def side(way):
        k.box((0.0, -0.05, 0), (0.5, 0, TOP), TAR, 0)
        r = random.Random(way + 60)
        e, w = 0.19, 1 / 7
        for j in range(14):
            z = 0.34 + e * j
            for i in range(-1, 5):
                c = 0.0 + w * (i + (0.5 if j % 2 else 0.0))
                if c + w / 2 < 0.09 or c - w / 2 > 0.49:
                    continue
                scale(k, Vector((c, -0.058, min(TOP - 0.002, z + e + 0.06))), (Vector((1, 0, 0)), Vector((0, 0.06, -1)).normalized(), Vector((0, -1, -0.06)).normalized()), w * 0.95, e + 0.08, 0.015, bars(j, r), 1.4, 0.08 - c, 0.5 - c)
        masonry(k, 0.05, 0.5, 0, 0.2, STONE, (0.18, 0.2), (0.2, 0.45), 0.09, 0.03)
        k.box((0.05, -0.12, 0.2), (0.5, 0, 0.37), BEAM, 0.01)
    twoways(k, side)
    k.pole((-0.06, -0.06, 0), (-0.055, -0.06, TOP + 0.02), 0.13, LOG, 16)
    for z in (0.5, 1.6, 2.7):
        k.tie((-0.06, -0.06, z), (0, 0, 1), 0.135, 5)
    k.done()


@kit
def RT_But_Door():
    def over(k):
        k.box((-0.5, -0.05, 2.5), (0.5, 0, TOP), TAR, 0)
        r = random.Random(4)
        for j in range(3):
            for i in range(-1, 8):
                c = -0.5 + (i + (0.5 if j % 2 else 1.0)) / 7
                if -0.57 < c < 0.57:
                    scale(k, Vector((c, -0.058, min(TOP - 0.002, 2.72 + 0.15 * j))), (Vector((1, 0, 0)), Vector((0, 0.06, -1)).normalized(), Vector((0, -1, -0.06)).normalized()), 0.136, 0.24, 0.015, bars(j + 1, r), 1.4, -0.5 - c, 0.5 - c)

    def wings(k):  # two boards cut like wings over the lintel
        for s in (-1, 1):
            for i in range(6):
                t = i / 5
                a = math.radians(12 + 34 * t)
                x, z = s * (0.06 + 0.1 * i), 2.53 + 0.02 * i
                long = 0.62 - 0.07 * i
                p, q = Vector((x, -0.2 - 0.006 * i, z)), Vector((x + s * math.cos(a) * long, -0.24 - 0.006 * i, z + math.sin(a) * long))
                n = Vector((-math.sin(a) * s, 0, math.cos(a))) * 0.05
                k.plate([p - n, q - n * 0.6, q + (q - p).normalized() * 0.07, q + n * 0.6, p + n][::s], 0.018, (SILVER, BEAM, SILVER, WOOD, SILVER, BEAM)[i])
        k.disc((0, -0.23, 2.58), (0, 1, 0), 0.07, 0.03, BRASS, 18)

    def b(k):
        wings(k)
        for s in (-1, 1):
            k.pole((s * 0.72, -0.2, 0), (s * 0.72, -0.2, 2.15), 0.045, LOG, 9)
            k.turned((s * 0.72, -0.2, 2.15), [(0.05, 0), (0.09, 0.05), (0.08, 0.2), (0.05, 0.24), (0.06, 0.25), (0.02, 0.32)], LEAD, 14)
            k.turned((s * 0.72, -0.2, 2.19), [(0.082, 0), (0.09, 0.05), (0.082, 0.12)], FIRE, 14)
    framed_door("RT_But_Door_A", BEAM, over, 0.04, wings)
    framed_door("RT_But_Door_B", BEAM, over, 0.1, b)


@kit
def RT_But_Roof():
    def crest(k, rise, board):
        for s in (-1, 1):
            q = [(-0.51, 0, 0.13), (0.51, 0, 0.13), (0.51, s * 0.2, 0.13 - 0.2 * rise), (-0.51, s * 0.2, 0.13 - 0.2 * rise)]
            k.plate(q if s > 0 else q[::-1], 0.03, BEAM)
        for i in range(2):  # crossed pins hold the ridge down against the wind
            x = -0.25 + 0.5 * i
            for s in (-1, 1):
                k.pole((x + 0.03 * s, s * 0.3, 0.16 - 0.3 * rise), (x + 0.03 * s, -s * 0.14, 0.16 + 0.17 * rise + 0.1), 0.026, LOG, 8)
            k.tie((x, 0, 0.21), (1, 0, 0), 0.05, 3)

    def horns(k, rise, board):  # the barge boards run on past the ridge and turn up like wing tips
        for s in (-1, 1):
            for i in range(3):
                pts = []
                for j in range(9):
                    t = j / 8
                    pts.append(Vector((s * (0.12 - (0.55 + 0.12 * i) * t), -0.02 - 0.035 * i, 0.1 + 0.12 * rise + t * (0.55 + 0.16 * i) + 0.35 * t * t)))
                for n, (p, q) in enumerate(zip(pts, pts[1:])):
                    side = Vector((-(q - p).z, 0, (q - p).x)).normalized() * 0.062 * s * -1
                    u, w = 1 - 0.09 * n, 1 - 0.09 * (n + 1)
                    k.plate([p - side * u, q - side * w, q + side * w, p + side * u][::s], 0.026, (SILVER, BEAM, WOOD)[i])
        k.box((-0.05, -0.06, -0.3), (0.05, 0.03, 0.3), BEAM, 0.01)
    roofset("But", 1.0, feather_roof, BEAM, 0.5, crest, horns, rafter=LOG)


@kit
def RT_But_Small():
    k = K("RT_But_Crown_Perch")  # where one comes home: a deck on the ridge, a rail on three sides
    for x in (-0.7, 0.7):
        for y in (-0.6, 0.6):
            k.pole((x, y, -0.95), (x, y, 1.05), 0.045, LOG, 9)
    for i in range(9):
        y = -0.68 + 0.17 * i
        k.box((-0.85, y - 0.08, 0.32), (0.85, y + 0.08, 0.36), SILVER if i % 4 else WOOD, 0.006, rz(k.r.uniform(-0.5, 0.5)))
    for y in (-0.55, 0.55):
        k.box((-0.8, y - 0.04, 0.22), (0.8, y + 0.04, 0.32), BEAM, 0.008)
    for a, b in (((-0.7, -0.6, 1.0), (-0.7, 0.6, 1.0)), ((-0.7, 0.6, 1.0), (0.7, 0.6, 1.0)), ((0.7, -0.6, 1.0), (0.7, 0.6, 1.0))):
        k.pole(a, b, 0.035, LOG, 8)
    for a in ((-0.7, 0.6), (0.7, 0.6)):
        k.tie((a[0], a[1], 1.0), (0, 0, 1), 0.05, 4)
    cups(k, (0.7, 0.6, 1.05), 1.0)
    k.done()
    k = K("RT_But_Crown_Vane")  # which way
    k.pole((0, 0, -0.8), (0, 0, 1.9), 0.035, LOG, 9)
    for a in range(4):
        d = Vector((math.cos(TAU * a / 4), math.sin(TAU * a / 4), 0))
        k.pole((0, 0, 1.2), tuple(d * 0.42 + Vector((0, 0, 1.2))), 0.01, IRON, 6)
        k.box(tuple(d * 0.42 + Vector((-0.03, -0.03, 1.16))), tuple(d * 0.42 + Vector((0.03, 0.03, 1.24))), BRASS, 0.006)
    k.pole((-0.5, 0, 1.92), (0.45, 0, 1.92), 0.014, IRON, 7)
    k.plate([(0.42, 0, 1.84), (0.62, 0, 1.92), (0.42, 0, 2.0)], 0.012, BRASS)
    for i in range(5):  # the tail is a tail
        a = math.radians(-24 + 12 * i)
        k.plate([(-0.42, 0.002 * i, 1.92), (-0.42 - math.cos(a) * 0.4 - 0.0, 0.002 * i, 1.92 + math.sin(a) * 0.4 - 0.045), (-0.42 - math.cos(a) * 0.45, 0.002 * i, 1.92 + math.sin(a) * 0.45), (-0.42 - math.cos(a) * 0.4, 0.002 * i, 1.92 + math.sin(a) * 0.4 + 0.045)], 0.006, BRASS if i % 2 else RUST)
    k.done()
    k = K("RT_But_Crown_Sock")
    k.pole((0, 0, -0.8), (0.02, 0, 2.7), 0.04, LOG, 9)
    k.pole((0, 0, 2.55), (0.12, 0.04, 2.55), 0.012, IRON, 6)
    windsock(k, (0.14, 0.05, 2.5), 1.5, 0.17)
    k.done()
    k = K("RT_But_Hang_Kites")  # they go up with a thermometer on them and come down with a number
    for i, (x, z, s, c) in enumerate(((-0.2, 1.7, 0.34, LINEN), (0.2, 1.25, 0.28, FADED))):
        y = -0.12 - 0.03 * i
        k.pole((x, y, z - s * 1.3), (x, y, z + s * 0.8), 0.008, WOOD, 6)
        k.pole((x - s * 0.75, y, z + s * 0.2), (x + s * 0.75, y, z + s * 0.2), 0.008, WOOD, 6)
        q = [(x, y - 0.012, z - s * 1.3), (x + s * 0.75, y - 0.012, z + s * 0.2), (x, y - 0.012, z + s * 0.8), (x - s * 0.75, y - 0.012, z + s * 0.2)]
        k.plate(q, 0.004, c)
        k.tube([(x, y - 0.02, z - s * 1.3), (x + 0.05, y - 0.03, z - s * 1.3 - 0.15), (x - 0.03, y - 0.03, z - s * 1.3 - 0.33), (x + 0.02, y - 0.02, z - s * 1.3 - 0.45)], 0.005, ROPE, 5)
        for j in range(3):
            k.box((x - 0.04, y - 0.035, z - s * 1.3 - 0.12 - 0.12 * j), (x + 0.04, y - 0.028, z - s * 1.3 - 0.09 - 0.12 * j), c, 0.002, ry(20 - 25 * j))
    k.done()
    k = K("RT_But_Hang_Chimes")
    k.pole((-0.3, -0.18, 2.2), (0.3, -0.18, 2.2), 0.02, LOG, 8)
    for i in range(7):
        x, h = -0.24 + 0.08 * i, 0.3 + 0.07 * i
        k.tube([(x, -0.18, 2.2), (x, -0.18, 2.08)], 0.004, ROPE, 4)
        k.pole((x, -0.18, 2.08), (x, -0.18, 2.08 - h), 0.014, BRASS if i % 2 else GREY, 9)
    for x in (-0.26, 0.26):
        k.pole((x, -0.05, 2.2), (x, -0.19, 2.2), 0.014, LOG, 7)
    k.done()
    k = K("RT_But_Foot_Gauge")  # rain, by the inch
    k.box((-0.09, -0.29, 0), (0.09, -0.11, 0.72), BEAM, 0.012)
    k.turned((0, -0.2, 0.72), [(0.06, 0), (0.06, 0.26), (0.095, 0.34), (0.1, 0.42), (0.09, 0.42), (0.05, 0.33)], BRASS, 20)
    k.box((0.13, -0.17, 0.0), (0.4, -0.1, 0.05), WOOD, 0.006)
    k.turned((0.27, -0.2, 0), [(0.1, 0), (0.13, 0.02), (0.14, 0.24), (0.15, 0.26), (0.13, 0.26), (0.12, 0.05)], GREY, 18)
    k.done()
    k = K("RT_But_Foot_Line")  # kite line on its reel, a basket of tail rags
    for s in (-1, 1):
        k.disc((-0.2 + 0.13 * s, -0.24, 0.2), (1, 0, 0), 0.2, 0.025, WOOD, 20)
    n = 160
    k.tube([(-0.3 + 0.2 * (i / n), -0.24 + math.cos(TAU * i / 14) * 0.13, 0.2 + math.sin(TAU * i / 14) * 0.13) for i in range(n + 1)], 0.011, ROPE, 5, True)
    k.turned((0.26, -0.22, 0), [(0.11, 0), (0.15, 0.1), (0.17, 0.26), (0.15, 0.26), (0.13, 0.12)], "TN_Cane", 18)
    for i in range(6):
        k.lump((0.26 + 0.06 * math.cos(i), -0.22 + 0.06 * math.sin(i * 2), 0.24), (0.06, 0.05, 0.035), (LINEN, FADED, CLOTH)[i % 3], 0.4, i, 1)
    k.done()


# ---- landing places: 8 m across, flat enough to walk over, clear enough to see from a kilometre off ----
@kit
def RT_Sky_Litter():
    k = K("RT_Ser_G_Shards", 21)  # tiles that didn't come out right, trodden into the lane
    r = k.r
    for i in range(11):
        a = r.uniform(0, TAU)
        right, down = Vector((math.cos(a), math.sin(a), r.uniform(-0.05, 0.05))).normalized(), Vector((-math.sin(a), math.cos(a), r.uniform(-0.05, 0.05))).normalized()
        cut = r.uniform(-0.01, 0.06)
        scale(k, Vector((r.uniform(-0.38, 0.38), r.uniform(-0.38, 0.38), 0.008 + 0.0013 * i)), (right, down, Vector((0, 0, 1))), 0.15, r.uniform(0.07, 0.17), 0.011, r.choice((GLAZE_GREEN, GLAZE_BROWN, GLAZE_GOLD, CLAY, CLAY, FIRED)), 0.0, -cut - 0.02, 0.06)
    for i in range(26):
        k.lump((r.uniform(-0.45, 0.45), r.uniform(-0.45, 0.45), 0.004), (r.uniform(0.006, 0.016), r.uniform(0.006, 0.014), 0.006), r.choice((CLAY, FIRED, GLAZE_GREEN)), 0.5, i, 1)
    k.done()
    k = K("RT_But_G_Feathers", 22)  # everybody in town moults
    r = k.r
    for i in range(9):
        a, long, wide = r.uniform(0, TAU), r.uniform(0.12, 0.3), r.uniform(0.022, 0.036)
        at, way, side = Vector((r.uniform(-0.38, 0.38), r.uniform(-0.38, 0.38), 0.006 + 0.002 * i)), Vector((math.cos(a), math.sin(a), 0)), Vector((-math.sin(a), math.cos(a), 0))

        def vane(u, v, at=at, way=way, side=side, long=long, wide=wide):
            t, q = v / 8, u / 2 - 1
            return at + way * (long * t) + side * (q * wide * math.sin(math.pi * min(1.0, 0.12 + 0.88 * t)) ** 0.6 + 0.02 * long * math.sin(3 * t)) + Vector((0, 0, 0.012 * t * t + 0.004 * (1 - q * q)))
        for v in range(8):  # barred like a buzzard's
            k.grid(lambda u, w, v=v, f=vane: f(u, v + w), 4, 1, (BEAM, LINEN, WOOD, LINEN)[(v // 2 + i) % 4] if i % 3 else (LINEN, FADED)[v // 5])
        k.tube([vane(2, v) + Vector((0, 0, 0.002)) for v in range(9)], 0.0022, BONE, 5)
    k.done()


@kit
def RT_Ser_Landing():
    """A coiled snake in glazed tile, set in dark slabs: come in at the tail."""
    for name, way in (("RT_Ser_Landing_A", 1), ("RT_Ser_Landing_B", -1)):
        k = K(name, 5 + way)
        r = k.r
        for ring in range(8):  # slabs in rings
            a0, a1 = ring * 0.48, (ring + 1) * 0.48
            n = 1 if ring == 0 else max(6, round(TAU * (a0 + a1) / 2 / 0.75))
            for i in range(n):
                t0, t1 = TAU * (i + 0.5 * (ring % 2)) / n, TAU * (i + 1 + 0.5 * (ring % 2)) / n
                steps = 3 if n > 1 else 16
                rim = [(math.cos(t0 + (t1 - t0) * q / steps), math.sin(t0 + (t1 - t0) * q / steps)) for q in range(steps + 1)]
                z = 0.03 + r.uniform(-0.004, 0.004)
                outer = [(c * (a1 - 0.012), s * (a1 - 0.012), z) for c, s in (rim if n > 1 else rim[:-1])]
                inner = [(c * (a0 + 0.012), s * (a0 + 0.012), z) for c, s in reversed(rim)] if n > 1 else []
                k.poly(outer + inner, r.choice((SLATE, SLATE, STONE)))
        k.grid(lambda i, j: Vector((math.cos(TAU * i / 64) * (3.86, 4.0, 4.02)[j], math.sin(TAU * i / 64) * (3.86, 4.0, 4.02)[j], (0.05, 0.05, -0.05)[j])), 64, 2, STONE, True)
        k.grid(lambda i, j: Vector((math.cos(TAU * i / 64) * (0.02, 3.87)[1 - j], -math.sin(TAU * i / 64) * (0.02, 3.87)[1 - j], 0.012)), 64, 1, FIRED, True)
        turns, n = 2.6, 150
        for i in range(n):  # the snake, scale over scale from the tail to the head
            t = i / n
            a = way * TAU * turns * t
            q = 3.45 - 2.75 * t
            wide = 0.12 + 0.34 * min(1.0, t * 3.2) * (1 - 0.3 * max(0.0, t - 0.8) / 0.2)
            c = Vector((math.cos(a) * q, math.sin(a) * q, 0.05))
            along = Vector((-math.sin(a) * way, math.cos(a) * way, 0))
            side = Vector((math.cos(a), math.sin(a), 0))
            step = TAU * turns * q / n + 0.03
            cells = 5 if wide > 0.25 else 3
            for j in range(cells):
                off = (j - (cells - 1) / 2) * wide / cells * 1.02
                mark = abs(j - (cells - 1) / 2) <= (i % 9 < 5) * (1.1 - 0.5 * abs(i % 9 - 2))
                scale(k, c + side * off + Vector((0, 0, 0.0004 * (i % 3))), (side * way, along, Vector((0, 0, 1))), wide / cells * 0.97, step * 1.25, 0.006, GLAZE_GOLD if mark else (GLAZE_GREEN if j not in (0, cells - 1) else GLAZE_BROWN))
        a, q = way * TAU * turns, 0.7
        head = Vector((math.cos(a) * q, math.sin(a) * q, 0.058))
        along, side = Vector((-math.sin(a) * way, math.cos(a) * way, 0)), Vector((math.cos(a), math.sin(a), 0))
        k.plate([tuple(head + along * y + side * x * way) for x, y in ((0.13, -0.05), (0.22, 0.12), (0.2, 0.3), (0.08, 0.46), (-0.08, 0.46), (-0.2, 0.3), (-0.22, 0.12), (-0.13, -0.05))][::1], 0.008, GLAZE_GREEN)
        for s in (-1, 1):
            e = head + along * 0.26 + side * 0.11 * s
            k.disc((e.x, e.y, 0.064), (0, 0, 1), 0.04, 0.006, GLAZE_GOLD, 16)
        k.done()


@kit
def RT_But_Landing():
    """A deck of radial boards with a painted ring; the number is the one to shout when somebody stands on yours."""
    from line import number
    for name, no in (("RT_But_Landing_A", 1), ("RT_But_Landing_B", 2), ("RT_But_Landing_C", 3), ("RT_But_Landing_D", 4)):
        k = K(name, no)
        r = k.r
        k.grid(lambda i, j: Vector((math.cos(TAU * i / 48) * (0.02, 3.95)[1 - j], -math.sin(TAU * i / 48) * (0.02, 3.95)[1 - j], 0.008)), 48, 1, BEAM, True)
        rings = ((0.0, 1.0, SILVER), (1.0, 1.95, SILVER), (1.95, 2.35, PAINT_CREAM), (2.35, 3.35, SILVER), (3.35, 3.7, PAINT_RED), (3.7, 3.98, BEAM))
        for a0, a1, sheet in rings:
            n = 12 if a1 < 1.1 else round(TAU * a1 / 0.42)
            for i in range(n):
                t0, t1 = TAU * i / n + 0.004 / a1, TAU * (i + 1) / n - 0.004 / a1
                z = 0.04 + r.uniform(0, 0.008)
                what = sheet if sheet != SILVER or r.random() < 0.85 else WOOD
                q = [(math.cos(t0) * a1, math.sin(t0) * a1), (math.cos(t1) * a1, math.sin(t1) * a1), (math.cos(t1) * max(a0, 0.03), math.sin(t1) * max(a0, 0.03)), (math.cos(t0) * max(a0, 0.03), math.sin(t0) * max(a0, 0.03))]
                k.plate([(x, y, z - 0.012) for x, y in q], 0.024, what)
                m = (t0 + t1) / 2
                for rad in (a0 + 0.08, a1 - 0.08):
                    if rad > 0.3:
                        k.bolt((math.cos(m) * rad, math.sin(m) * rad, z), (0, 0, 1), 0.012, RUST)
        for i in range(24):  # stones and rope hold the rim
            a = TAU * i / 24
            k.pole((math.cos(a) * 3.98, math.sin(a) * 3.98, -0.1), (math.cos(a) * 3.98, math.sin(a) * 3.98, 0.13), 0.045, LOG, 8)
        k.tube([(math.cos(TAU * i / 72) * 3.98, math.sin(TAU * i / 72) * 3.98, 0.1 - 0.03 * abs(math.sin(TAU * i / 72 * 12))) for i in range(73)], 0.02, ROPE, 6)
        for i in range(no):  # its number in bars
            x = (i - (no - 1) / 2) * 0.32
            k.box((x - 0.07, -0.55, 0.049), (x + 0.07, 0.55, 0.056), PAINT_CREAM, 0.002)
        k.done()


@kit
def TW_FireBowl():
    """Beside the landing places of the Pantiles: a bowl of coals on a coil, seen from far off at night, and warm."""
    k = K("TW_FireBowl")
    n = 90
    k.turned((0, 0, 0), [(0.4, 0), (0.4, 0.1), (0.3, 0.14), (0.12, 0.2), (0.1, 1.5), (0.16, 1.62)], FIRED, 22)
    k.tube([(math.cos(TAU * 5 * i / n) * 0.19 * (1 - 0.25 * i / n), math.sin(TAU * 5 * i / n) * 0.19 * (1 - 0.25 * i / n), 0.16 + 1.35 * i / n) for i in range(n + 1)], 0.062, GLAZE_BROWN, 9, True)
    k.turned((0, 0, 1.6), [(0.14, 0), (0.34, 0.1), (0.44, 0.25), (0.46, 0.33), (0.42, 0.33), (0.36, 0.22), (0.1, 0.12)], CLAY, 26)
    for i in range(12):
        a = TAU * i / 12
        scale(k, Vector((math.cos(a) * 0.45, math.sin(a) * 0.45, 1.93)), (Vector((-math.sin(a), math.cos(a), 0)), Vector((-0.45 * math.cos(a), -0.45 * math.sin(a), -1)).normalized(), Vector((math.cos(a), math.sin(a), -0.45)).normalized()), 0.21, 0.24, 0.014, GLAZE_GREEN if i % 2 else GLAZE_GOLD)
    r = k.r
    for i in range(22):
        a, q = r.uniform(0, TAU), r.uniform(0, 0.33)
        D.stone(k, (math.cos(a) * q, math.sin(a) * q, 1.84 + 0.05 * (1 - q / 0.33)), r.uniform(0.04, 0.075), i, FIRE if i % 3 else "TN_Coal")
    k.done()


@kit
def TW_Windsock():
    k = K("TW_Windsock")
    k.pole((0, 0, 0), (0.02, 0.01, 5.2), 0.07, LOG, 12, 0.02, 0.6)
    for i in range(3):
        a = TAU * i / 3
        k.pole((math.cos(a) * 0.4, math.sin(a) * 0.4, 0), (0, 0, 1.1), 0.035, LOG, 8)
        k.lump((math.cos(a) * 0.42, math.sin(a) * 0.42, 0.06), (0.14, 0.12, 0.09), STONE, 0.3, i)
    k.tie((0, 0, 1.05), (0, 0, 1), 0.09, 6)
    k.pole((0, 0, 5.0), (0.16, 0.06, 5.0), 0.016, IRON, 7)
    windsock(k, (0.2, 0.08, 4.95), 2.2, 0.26)
    cups(k, (0.02, 0.01, 5.18), 1.1)
    k.done()


@kit
def TW_WeatherScreen():
    """A white louvred box on legs, a yard and a bit off the ground, its door to the shade: everywhere the same, that is the point."""
    k = K("TW_WeatherScreen")
    for x in (-0.33, 0.33):
        for y in (-0.27, 0.27):
            k.box((x - 0.035, y - 0.035, 0), (x + 0.035, y + 0.035, 1.15), PAINT_CREAM, 0.006)
    for a in (0, 180):
        k.place(lambda: louvres(k, -0.4, 0.4, 1.15, 1.8, -0.33), a)
    for a in (90, 270):
        k.place(lambda: louvres(k, -0.34, 0.34, 1.15, 1.8, -0.39), a)
    k.box((-0.4, -0.33, 1.12), (0.4, 0.33, 1.16), PAINT_CREAM, 0.004)
    k.plate([(-0.5, -0.45, 1.86), (0.5, -0.45, 1.86), (0.5, 0.45, 1.98), (-0.5, 0.45, 1.98)], 0.03, PAINT_CREAM)
    k.box((-0.42, -0.35, 1.8), (0.42, 0.35, 1.84), PAINT_CREAM, 0.004)
    for i in range(3):  # a step for the reader
        k.box((-0.3, -0.72 + 0.03 * i, 0.1 + 0.0 * i), (0.3, -0.5, 0.14), WOOD, 0.006) if i == 0 else None
    for x in (-0.25, 0.25):
        k.box((x - 0.03, -0.7, 0), (x + 0.03, -0.52, 0.1), WOOD, 0.006)
    k.done()


@kit
def TW_CoilTower():
    """The Pantiles' landmark: a round tower with a green snake up it, a landing ring on its head."""
    k = K("TW_CoilTower")
    prof = [(1.9, 0), (1.95, 0.5), (1.72, 0.9), (1.55, 2.5), (1.32, 5.0), (1.16, 7.4), (1.12, 8.6), (1.3, 9.0), (1.95, 9.35), (2.0, 9.5)]

    def rad(z):
        for (a, u), (b, v) in zip(prof, prof[1:]):
            if u <= z <= v:
                return a + (b - a) * (z - u) / (v - u)
        return 2.0
    zs = [9.5 * i / 38 for i in range(39)]
    k.grid(lambda i, j: Vector((math.cos(TAU * i / 48) * (rad(zs[j]) + 0.012 * noise.noise(Vector((i * 0.7, j * 0.8, 2)))), math.sin(TAU * i / 48) * (rad(zs[j]) + 0.012 * noise.noise(Vector((i * 0.7, j * 0.8, 2)))), zs[j])), 48, 38, lambda i, j: STONE if j < 3 else LIME, True)
    turns, n = 3.4, 300
    for i in range(n):  # scales, tail at the foot
        t = i / n
        a, z = TAU * turns * t, 0.9 + 7.9 * t
        wide = 0.25 + 0.55 * min(1, t * 2.5)
        c, s = math.cos(a), math.sin(a)
        out = Vector((c, s, 0))
        way = Vector((-s * rad(z) * TAU * turns, c * rad(z) * TAU * turns, 7.9)).normalized()
        up = out.cross(way)
        cells = 5
        for j in range(cells):
            off = (j - 2) * wide / cells
            mark = abs(j - 2) <= (i % 10 < 6) * (1.4 - 0.6 * abs(i % 10 - 2.5))
            bulge = 0.09 * math.cos((j - 2) / 2.6)
            scale(k, out * (rad(z) + 0.02 + bulge) + Vector((0, 0, z)) + up * off, (up, way, out), wide / cells * 1.03, 0.2, 0.018, GLAZE_GOLD if mark else GLAZE_GREEN if j in (1, 2, 3) else GLAZE_BROWN)
    for j, z in enumerate((2.6, 4.7, 6.8)):  # slit windows between the coils
        for i in range(3):
            a = 120 * i + 47 * j + 20

            def eye(z=z):
                y = -rad(z + 0.4) - 0.03
                k.poly([(math.copysign(max(0.002, lens(t, 0.13)), s), y, z + 0.9 * t) for s, ts in ((1, [q / 10 for q in range(11)]), (-1, [1 - q / 10 for q in range(1, 10)])) for t in ts], GLASS)
                for s in (-1, 1):
                    k.tube([(s * lens(q / 12, 0.14), y - 0.01, z + 0.9 * q / 12) for q in range(13)], 0.032, FIRED, 7)
            k.place(eye, a)
    k.grid(lambda i, j: Vector((math.cos(TAU * i / 48) * (2.0, 2.06, 2.06, 0.02)[j], math.sin(TAU * i / 48) * (2.0, 2.06, 2.06, 0.02)[j], (9.45, 9.47, 9.6, 9.62)[j])), 48, 3, SLATE, True)
    for i in range(16):
        a = TAU * i / 16
        k.turned((math.cos(a) * 1.93, math.sin(a) * 1.93, 9.6), [(0.05, 0), (0.09, 0.03), (0.05, 0.12), (0.075, 0.3), (0.05, 0.45), (0.09, 0.5)], CLAY, 12) if i % 4 else None
    for q in range(4):
        k.tube([(math.cos(TAU * (q + 0.06 + 0.88 * i / 14) / 4) * 1.93, math.sin(TAU * (q + 0.06 + 0.88 * i / 14) / 4) * 1.93, 10.14) for i in range(15)], 0.07, GLAZE_BROWN, 9, True)

    def door():
        k.box((-0.62, -2.05, 0), (0.62, -1.4, 2.35), FIRED, 0.04)
        k.box((-0.42, -2.08, 0.03), (0.42, -2.0, 2.05), WOOD, 0.012)
        for z in (0.5, 1.1, 1.7):
            k.box((-0.42, -2.11, z), (0.42, -2.07, z + 0.07), IRON, 0.006)
        for i in range(13):
            t = math.pi * i / 12
            o = Vector((math.cos(t), 0, math.sin(t) * 0.7))
            scale(k, Vector((0, -2.08, 2.1)) + o * 0.45, (Vector((-math.sin(t), 0, math.cos(t))), o, Vector((0, -1, 0))), 0.15, 0.2, 0.014, GLAZE_GOLD if i % 3 == 0 else GLAZE_GREEN)
    k.place(door)
    k.done()


@kit
def TW_WeatherMast():
    """The Weather Office's mast: four legs, a room with louvres, storm cones on the yard, cups and a vane on top."""
    k = K("TW_WeatherMast")
    H = 13.0

    def half(z):
        return 1.35 - 0.95 * z / H
    for sx in (-1, 1):
        for sy in (-1, 1):
            k.tube([(sx * half(H * i / 6), sy * half(H * i / 6), H * i / 6) for i in range(7)], 0.09, LOG, 10, True)
            S.block(k, (sx * 1.35 - 0.25, sy * 1.35 - 0.25, 0), (sx * 1.35 + 0.25, sy * 1.35 + 0.25, 0.3), 0.04, 0.012, STONE)
    levels = [0.5, 2.6, 4.7, 7.0, 9.0, 10.8, 12.4]
    for a, b in zip(levels, levels[1:]):
        for t in range(4):
            def brace(a=a, b=b):
                p, q = half(a), half(b)
                k.pole((-p, -p - 0.05, a), (q, -q - 0.05, b), 0.032, BEAM, 7)
                k.pole((p, -p - 0.09, a), (-q, -q - 0.09, b), 0.032, BEAM, 7)
                k.pole((-p - 0.1, -p, a), (p + 0.1, -p, a), 0.045, LOG, 8)
                k.bolt((0, -(p + q) / 2 - 0.12, (a + b) / 2), (0, -1, 0), 0.02, IRON)
            k.place(brace, 90 * t)
    z = 7.0  # the watch room
    for i in range(12):
        x = -1.38 + 0.25 * i
        k.box((x - 0.12, -1.5, z), (x + 0.12, 1.5, z + 0.05), SILVER if i % 3 else WOOD, 0.006)
    for t in range(4):
        def wall(t=t):
            louvres(k, -1.0, 1.0, z + 0.05, z + 0.95, -1.0)
            for x in (-1.0, 0, 1.0):
                k.box((x - 0.04, -1.04, z), (x + 0.04, -0.96, z + 2.0), PAINT_CREAM, 0.008)
            k.box((-1.05, -1.05, z + 1.95), (1.05, -0.95, z + 2.05), PAINT_CREAM, 0.008)
            k.pole((-1.48, -1.48, z), (-1.48, -1.48, z + 1.0), 0.035, LOG, 8)
            k.pole((-1.48, -1.48, z + 0.98), (1.48, -1.48, z + 0.98), 0.035, LOG, 8)
        k.place(wall, 90 * t)
    right = Vector((1, 0, 0))
    for t in range(4):  # its roof: shingles to a point
        def side(t=t):
            r = random.Random(t)
            down, out = Vector((0, -1, -0.9)).normalized(), Vector((0, -0.9, 1)).normalized()
            for j in range(9):
                y = 1.35 * (j + 1) / 9
                n = max(1, round(2 * y / 0.17))
                for i in range(n):
                    x = -y + 2 * y * (i + 0.5) / n
                    scale(k, Vector((x, -y + 0.2, z + 3.25 - 0.9 * (y - 0.2))), (right, down, out), 2 * y / n * 0.97, 0.32, 0.016, bars(j, r), 1.2)
        k.place(side, 90 * t)
    k.pole((0, 0, z + 3.0), (0, 0, 15.2), 0.07, LOG, 12)
    k.pole((-1.6, 0, 11.6), (1.6, 0, 11.6), 0.05, LOG, 9)
    for x, down in ((-1.35, 0), (-0.95, 1), (1.3, 0)):  # storm cones: point up, point down
        k.tube([(x, 0, 11.6), (x, 0, 11.2)], 0.008, ROPE, 5)
        k.turned((x, 0, 10.7), [(0.24, 0), (0.12, 0.26), (0.01, 0.5)] if down else [(0.01, 0), (0.12, 0.24), (0.24, 0.5)], TAR, 20)
    for s in (-1, 1):
        k.tube([(s * 1.6, 0, 11.6), (s * 0.8, 0, 12.7), (0, 0, 13.6)], 0.01, ROPE, 5)
    k.pole((-0.55, 0.06, 14.5), (0.5, 0.06, 14.5), 0.016, IRON, 7)
    k.plate([(0.45, 0.06, 14.38), (0.75, 0.06, 14.5), (0.45, 0.06, 14.62)], 0.014, BRASS)
    for i in range(5):
        a = math.radians(-26 + 13 * i)
        k.plate([(-0.45, 0.06 + 0.003 * i, 14.5), (-0.45 - math.cos(a) * 0.5, 0.06 + 0.003 * i, 14.44 + math.sin(a) * 0.5), (-0.45 - math.cos(a) * 0.57, 0.06 + 0.003 * i, 14.5 + math.sin(a) * 0.57), (-0.45 - math.cos(a) * 0.5, 0.06 + 0.003 * i, 14.56 + math.sin(a) * 0.5)], 0.008, BRASS if i % 2 else RUST)
    cups(k, (0, 0, 15.15), 1.9)
    for i in range(24):  # rungs up one leg
        a = 0.45 + 0.27 * i
        k.pole((half(a) + 0.02, -half(a) - 0.2, a), (half(a) + 0.02, -half(a) + 0.2, a), 0.016, IRON, 6)
    k.done()


@kit
def TP_RaisedBed():
    """Greens in a trough of boards, for people whose ground is a foot of soil on rock. Two metres by one."""
    k = K("TP_RaisedBed")
    for s in (-1, 1):
        for j in range(2):
            k.box((-0.92, s * 0.4 - 0.02, 0.05 + 0.19 * j), (0.92, s * 0.4 + 0.02, 0.23 + 0.19 * j), WOOD if j else SILVER, 0.007)
            k.box((s * 0.92 - 0.02, -0.42, 0.05 + 0.19 * j), (s * 0.92 + 0.02, 0.42, 0.23 + 0.19 * j), WOOD if j else SILVER, 0.007)
    for x in (-0.9, 0.0, 0.9):
        for s in (-1, 1):
            k.box((x - 0.035, s * 0.44 - 0.03, 0), (x + 0.035, s * 0.44 + 0.03, 0.47), BEAM, 0.006)
            k.bolts([(x, s * 0.44 - 0.032, z) for z in (0.14, 0.33)], rad=0.008) if s < 0 else None
    k.grid(lambda i, j: Vector((-0.9 + 1.8 * i / 16, -0.38 + 0.76 * j / 7, 0.37 + 0.035 * noise.noise(Vector((i * 0.8, j * 0.9, 1))))), 16, 7, "TN_Mud")
    r = k.r
    for i in range(7):
        for j in range(3):
            x, y = -0.76 + 0.255 * i + r.uniform(-0.03, 0.03), -0.25 + 0.25 * j + r.uniform(-0.02, 0.02)
            big = r.uniform(0.7, 1.15)
            if i < 4:  # cabbages
                for q in range(9):
                    a = TAU * q / 9 + i
                    k.blade((x, y, 0.38), (math.cos(a), math.sin(a), 0.9 + 0.5 * (q % 2)), 0.15 * big, 0.075, LEAF, 0.5)
            else:  # onions
                for q in range(6):
                    a = TAU * q / 6 + j
                    k.blade((x, y, 0.38), (math.cos(a) * 0.25, math.sin(a) * 0.25, 1), 0.32 * big, 0.014, LEAF, 0.3)
    k.done()
