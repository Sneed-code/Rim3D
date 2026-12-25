"""The towns of the eight races (docs/design/race-towns.md): walls, roofs and gates of their own, RT_<Race>_*, and the few big things that
are clearly theirs, TW_*. All the rest of those towns is the clans' and the raiders' pieces, picked by name in TownStyles.json."""
import math
import random

from mathutils import Vector

import detail as D
from kit import (BARK, BEAM, BONE, BRASS, BRICK, CANE, CLAY, CLOTH, COAL, CONCRETE, DARK, FADED, FIELD, FIRED, GREY, HIDE, IRON, K, LEAD, LEAF, LIME, LINEN, LOG, NAVY,
                 PAINT_BLUE, PAINT_CREAM, PAINT_RED, RED, ROPE, RUBBLE, RUBBER, RUST, S, SILT, SILVER, SLATE, STONE, TAR, TARP, TURF, WOOD, ZINC, kit, noise, rx, ry, rz)
from line import number, swept
from more import flip

TAU = 2 * math.pi
TOP = 3.0


# ---- ways to build ----
def around(hole, x0=-0.5, x1=0.5, z0=0.0, z1=TOP):
    """The wall round an opening, in four parts."""
    a, b, c, d = hole
    return [q for q in ((x0, x1, z0, c), (x0, x1, d, z1), (x0, a, c, d), (b, x1, c, d)) if q[1] - q[0] > 0.02 and q[3] - q[2] > 0.02]


def masonry(k, x0, x1, z0, z1, sheet, h=(0.10, 0.2), wide=(0.16, 0.42), deep=0.055, out=0.035, some=1.0, rough=0.006, back=None):
    """Laid stones or bricks: the courses run on from one metre to the next, every stone sits a little further out or in."""
    k.skin(x0, x1, z0, z1, deep, back or sheet, max(2, round((x1 - x0) * 8)), max(2, round((z1 - z0) * 8)), 0.008, 3)
    rows, r, z = random.Random(77), k.r, 0.0
    while z < z1 - 0.02:
        t, start = rows.uniform(*h), rows.uniform(-0.12, 0.12)
        a, b = max(z, z0), min(z + t, z1)
        if b - a > t * 0.4:
            x = x0
            at = x0 + (0.5 + start) * wide[0]
            while x < x1 - 0.02:
                e = min(x1, at if x == x0 else x + r.uniform(*wide))
                if x1 - e < wide[0] * 0.5:
                    e = x1
                if r.random() < some:
                    S.block(k, (x + 0.005, -deep - r.uniform(0.25, 1.0) * out, a + 0.005), (e - 0.005, -deep + 0.03, b - 0.005), min(0.014, t * 0.12), rough, sheet)
                x = e
        z += t


def boards(k, x0, x1, z0, z1, sheets, w=0.17, deep=0.05, upright=True, nails=RUST):
    """Boards side by side: widths differ, one here and there is newer, warped or short."""
    r = k.r
    lo, hi = (x0, x1) if upright else (z0, z1)
    n = max(1, round((hi - lo) / w))
    k.box((x0, -deep + 0.012, z0), (x1, 0, z1), sheets[0], 0)
    for i in range(n):
        a, b = lo + (hi - lo) * i / n + 0.0025, lo + (hi - lo) * (i + 1) / n - 0.0025
        t, what = r.uniform(0, 0.012), sheets[0] if r.random() < 0.8 else r.choice(sheets)
        if upright:
            k.box((a, -deep - 0.012 - t, z0 + r.uniform(0, 0.012)), (b, -deep + 0.014, z1 - r.uniform(0, 0.012)), what, 0.005, ry(r.uniform(-0.25, 0.25)))
            k.bolts([((a + b) / 2 + 0.02 * s, -deep - 0.012 - t, z) for z in (z0 + 0.12, z1 - 0.12) for s in (-1, 1)], rad=0.006, sheet=nails)
        else:
            k.box((x0, -deep - 0.012 - t, a), (x1, -deep + 0.014, b), what, 0.005)
            k.bolts([(x, -deep - 0.012 - t, (a + b) / 2) for x in (x0 + 0.05, x1 - 0.05)], rad=0.006, sheet=nails)


def logs(k, x0, x1, z0, z1, rad=0.135, sheet=BEAM, y=-0.03):
    """Trunks laid one on the other, moss and rope rammed between them."""
    n = max(1, round((z1 - z0) / (rad * 1.86)))
    h = (z1 - z0) / n
    k.box((x0, -0.05, z0), (x1, 0, z1), sheet, 0)
    m = max(2, round((x1 - x0) * 6))
    for i in range(n):
        z = z0 + (i + 0.5) * h
        k.tube([(x0 + (x1 - x0) * j / m, y - (0 if j in (0, m) else 0.02 * noise.noise(Vector((j * 0.9, i * 3.1, k.shift[0] * 9)))), z + (0 if j in (0, m) else 0.012 * noise.noise(Vector((j * 0.8, i * 5.3, 4 + k.shift[1] * 7))))) for j in range(m + 1)],
               h * 0.54, sheet if (i * 5 + int(k.shift[0] * 9)) % 7 else LOG, 14)
        if i:
            k.tube([(x0 + (x1 - x0) * j / 8, y - h * 0.24 - 0.006 * (j % 2), z - h / 2 + 0.006 * math.sin(j * 2 + i)) for j in range(9)], 0.016, ROPE, 6)


def window(k, x0, x1, z0, z1, frame, trim, cols=2, rows=2, sill=None, hood=None, shutter=None, ajar=62, deep=0.06):
    """Dark plain glass well back in the wall, its frame, a sill, a hood that keeps the rain off, and shutters that shut."""
    k.box((x0, -0.04, z0), (x1, -0.036, z1), RUBBER, 0)
    D.pane(k, x0, x1, z0, z1, -0.05, cols, rows, frame, 0.026, 0)
    D.surround(k, x0, x1, z0, z1, 0.075, 0.04, deep + 0.075, trim, 0.008)
    if sill:
        k.box((x0 - 0.12, -deep - 0.13, z0 - 0.12), (x1 + 0.12, -0.05, z0 - 0.055), sill, 0.012)
    if hood:
        k.plate([(x0 - 0.14, -deep - 0.19, z1 + 0.075), (x1 + 0.14, -deep - 0.19, z1 + 0.075), (x1 + 0.14, -0.05, z1 + 0.18), (x0 - 0.14, -0.05, z1 + 0.18)], 0.026, hood)
    if shutter:
        w = (x1 - x0) / 2
        for s in (-1, 1):
            hinge = Vector((x1 if s > 0 else x0, -deep - 0.085, 0))
            turn = ajar + (8 if s > 0 else -11)

            def leaf(s=s):
                for i in range(3):
                    k.box((-s * w * i / 3 - (w / 3 - 0.003 if s > 0 else 0), -0.016, z0 - 0.03), (-s * w * i / 3 + (0 if s > 0 else w / 3 - 0.003), 0.012, z1 + 0.03), shutter, 0.004)
                for z in (z0 + 0.1, z1 - 0.1):
                    k.box((min(0, -s * w) + 0.01, -0.03, z - 0.028), (max(0, -s * w) - 0.01, -0.014, z + 0.028), RUST if s > 0 else IRON, 0.004)
                    k.bolts([(-s * w * f, -0.03, z) for f in (0.15, 0.5, 0.85)], rad=0.008, sheet=RUST)
            k.place(leaf, s * turn, hinge)


def twoways(k, draw):
    """A corner: the same stretch of wall along +X and along +Y, its faces on the corner's outside."""
    for way in (0, 1):
        k.bm.verts.ensure_lookup_table()
        first = len(k.bm.verts)
        draw(way)
        k.bm.verts.ensure_lookup_table()
        for v in k.bm.verts[first:]:
            v.co.y -= 0.125
            if way:
                v.co.x, v.co.y = v.co.y, v.co.x
        if way:
            flip(k, first)


def ground(k, seed, sheet=STONE, weeds=1):
    r = random.Random(seed)
    for i in range(3):
        D.stone(k, (r.uniform(-0.45, 0.45), -0.17 - r.uniform(0, 0.08), 0.01), r.uniform(0.03, 0.08), seed * 5 + i, sheet)
    for i in range(weeds):
        D.tuft(k, (r.uniform(-0.45, 0.45), -0.18, 0), 9, r.uniform(0.12, 0.28), seed * 3 + i)


# ---- roofs: one frame, eight coverings ----
def slabs(sheets, e=0.16, wide=(0.15, 0.3), thick=0.016):
    """Split stone, shingles, wooden shakes: laid from the eave up, each over the one below."""
    def lay(k, x0, x1, y0, y1, rise, seed):
        r = random.Random(seed * 31 + 7)
        k.poly([(x0, y0, y0 * rise + 0.012), (x1, y0, y0 * rise + 0.012), (x1, y1, y1 * rise + 0.012), (x0, y1, y1 * rise + 0.012)], TAR)
        k.poly([(x1, y0, y0 * rise - 0.012), (x0, y0, y0 * rise - 0.012), (x0, y1, y1 * rise - 0.012), (x1, y1, y1 * rise - 0.012)], WOOD)
        rows = max(1, round((y1 - y0) / e))
        for j in range(rows):
            a = y0 + (y1 - y0) * j / rows
            b = min(y1, a + (y1 - y0) / rows * 1.25)
            off = 0.07 * ((j * 3) % 5) / 5
            x = x0
            while x < x1 - 0.01:
                n = min(x1, x + (r.uniform(*wide) if x > x0 else wide[0] * 0.4 + off + 0.02))
                if x1 - n < wide[0] * 0.4:
                    n = x1
                up, slip = r.uniform(0, 0.009), r.uniform(-0.014, 0.008) if r.random() < 0.9 else -0.05
                k.plate([(x + 0.002, a + slip, a * rise + 0.045 + up), (n - 0.002, a + slip + r.uniform(-0.006, 0.006), a * rise + 0.045 + up), (n - 0.002, b, b * rise + 0.022), (x + 0.002, b, b * rise + 0.022)], thick, r.choice(sheets))
                x = n
    return lay


def pantiles(sheets, e=0.3, w=0.2):
    """Fired tiles, hollow over round, in rows up the slope."""
    def lay(k, x0, x1, y0, y1, rise, seed):
        r = random.Random(seed * 13 + 5)
        k.poly([(x1, y0, y0 * rise - 0.014), (x0, y0, y0 * rise - 0.014), (x0, y1, y1 * rise - 0.014), (x1, y1, y1 * rise - 0.014)], WOOD)
        cols, rows = max(1, round((x1 - x0) / w)), max(1, round((y1 - y0) / e))
        cw = (x1 - x0) / cols
        for i in range(cols):
            for j in range(rows):
                a, b = y0 + (y1 - y0) * j / rows - 0.02, y0 + (y1 - y0) * (j + 1) / rows + 0.02
                c, up, tilt, what = x0 + cw * (i + 0.5), r.uniform(0, 0.008), r.uniform(-0.006, 0.006), r.choice(sheets)

                def at(u, v, c=c, a=a, b=b, up=up, tilt=tilt):
                    t = u / 8
                    y = a + (b - a) * v
                    return Vector((c + (t - 0.5) * cw * 1.06 + tilt * v, y, y * rise + 0.012 + up + 0.05 * math.sin(math.pi * min(1.0, t * 1.5)) - 0.02 * math.sin(math.pi * max(0.0, t * 3 - 2)) + 0.02 * (1 - v)))
                k.grid(at, 8, 1, what)
                k.grid(lambda u, v, at=at: at(8 - u, 0) - Vector((0, 0.0, 0.016 * v)), 8, 1, what)
    return lay


def planks(sheets, weights=False):
    """Deck boards run down the slope, tarred seams, battens across."""
    def lay(k, x0, x1, y0, y1, rise, seed):
        r = random.Random(seed * 17 + 3)
        n = max(1, round((x1 - x0) / 0.25))
        for i in range(n):
            a, b, up = x0 + (x1 - x0) * i / n, x0 + (x1 - x0) * (i + 1) / n, r.uniform(0, 0.014)
            k.plate([(a + 0.004, y0 - r.uniform(0, 0.03), y0 * rise + 0.03 + up), (b - 0.004, y0 - r.uniform(0, 0.03), y0 * rise + 0.03 + up), (b - 0.004, y1, y1 * rise + 0.03 + up), (a + 0.004, y1, y1 * rise + 0.03 + up)], 0.045, r.choice(sheets))
            k.tube([(b, y0, y0 * rise + 0.05), (b + 0.003, (y0 + y1) / 2, (y0 + y1) / 2 * rise + 0.052), (b, y1, y1 * rise + 0.05)], 0.013, TAR, 6)
        if y1 - y0 > 0.7:
            y = y0 + 0.5
            k.plate([(x0, y - 0.05, (y - 0.05) * rise + 0.075), (x1, y - 0.05, (y - 0.05) * rise + 0.075), (x1, y + 0.05, (y + 0.05) * rise + 0.075), (x0, y + 0.05, (y + 0.05) * rise + 0.075)], 0.035, BEAM)
            k.bolts([(x0 + (x1 - x0) * f, y, y * rise + 0.092) for f in (0.12, 0.38, 0.62, 0.88)], (0, -rise, 1), 0.014, RUST)
    return lay


def turf(k, x0, x1, y0, y1, rise, seed):
    """Sods on bark: thick, soft, and mown by nobody."""
    r = random.Random(seed * 7 + 1)
    nx, ny = max(2, round((x1 - x0) * 9)), max(2, round((y1 - y0) * 9))

    def at(i, j):
        x, y = x0 + (x1 - x0) * i / nx, y0 + (y1 - y0) * j / ny
        edge = 0 if i in (0, nx) else 1
        return Vector((x, y, y * rise + 0.13 + edge * (0.045 * noise.noise(Vector((x * 4 + seed, y * 4, 1))) + 0.02 * noise.noise(Vector((x * 13, y * 13, seed))))))
    k.grid(at, nx, ny, TURF)
    k.poly([(x1, y0, y0 * rise - 0.012), (x0, y0, y0 * rise - 0.012), (x0, y1, y1 * rise - 0.012), (x1, y1, y1 * rise - 0.012)], BARK)
    k.poly([(x0, y0, y0 * rise - 0.012), (x1, y0, y0 * rise - 0.012), (x1, y0, y0 * rise + 0.13), (x0, y0, y0 * rise + 0.13)], SILT)
    for i in range(max(2, round(42 * (x1 - x0) * (y1 - y0)))):
        x, y = r.uniform(x0 + 0.04, x1 - 0.04), r.uniform(y0 + 0.03, y1 - 0.03)
        D.tuft(k, (x, y, y * rise + 0.11), 3, r.uniform(0.10, 0.22), seed * 40 + i, TURF if r.random() < 0.9 else CANE, 0.009)


def canvas(first, second):
    """Tent cloth laced over a frame, in stripes that the sun has eaten, sagging between the poles."""
    def lay(k, x0, x1, y0, y1, rise, seed):
        nx, ny = max(4, round((x1 - x0) * 16)), max(2, round((y1 - y0) * 8))

        def at(i, j, d=0.0):
            x, y = x0 + (x1 - x0) * i / nx, y0 + (y1 - y0) * j / ny
            sag = 0.05 * math.sin(math.pi * ((x + 0.5) % 1.0)) if 0 < i < nx else 0
            return Vector((x, y, y * rise + 0.05 - sag * 0.7 + 0.006 * math.sin(y * 23 + x * 9) - d))

        def stripe(i, _j):
            return first if int(math.floor((x0 + (x1 - x0) * (i + 0.5) / nx + 0.5) * 4)) % 2 else second
        k.grid(at, nx, ny, stripe)
        k.grid(lambda i, j: at(nx - i, j, 0.006), nx, ny, lambda i, j: stripe(nx - 1 - i, j))
        for x in (x0, x1):
            if abs(abs(x) - 0.5) < 0.01:
                k.pole((x, y0, y0 * rise + 0.03), (x, y1, y1 * rise + 0.03), 0.028, WOOD, 8)
                for f in (0.2, 0.5, 0.8):
                    y = y0 + (y1 - y0) * f
                    k.tie((x, y, y * rise + 0.035), (0, 1, rise), 0.032, 2)
    return lay


def roofset(name, rise, lay, board, over=0.46, ridge=None, end=None, fringe=None, rafter=BEAM, gable=None):
    """All pieces of a pitched roof (kit.py says how they lie): slope, eave, verge, gable, ridge, the ridge's end."""
    P = f"RT_{name}"
    face = gable or (lambda k, x0, x1, z0, z1: boards(k, x0, x1, z0, z1, (board,)))
    for piece, seed in (("Slope", 1), ("Slope_B", 2)):
        k = K(f"{P}_{piece}", seed)
        lay(k, -0.5, 0.5, 0.0, 1.0, rise, seed)
        k.done()
    k = K(f"{P}_Eave", 2)
    lay(k, -0.5, 0.5, -over, 0.02, rise, 3)
    slope = math.degrees(math.atan(rise))
    for x in (-0.25, 0.25):
        k.box((x - 0.04, -over + 0.05, -0.14), (x + 0.04, 0.25, -0.03), rafter, 0.008, rx(slope), (x, 0, -0.04))
    if fringe:
        fringe(k, -0.5, 0.5, -over, -over * rise)
    else:
        k.box((-0.5, -over + 0.01, -over * rise - 0.12), (0.5, -over + 0.045, -over * rise + 0.02), board, 0.006)
    k.done()
    k = K(f"{P}_Top", 3)
    lay(k, -0.5, 0.5, -0.05, 0.42, rise, 4)
    k.box((-0.5, 0.36, 0.36 * rise - 0.12), (0.5, 0.41, 0.36 * rise + 0.03), board, 0.006)
    k.done()
    for piece, y0, y1 in (("Verge", 0.0, 1.0), ("EaveVerge", -over, 0.0)):
        k = K(f"{P}_{piece}_L", 4)
        lay(k, -0.3, 0.0, y0, y1, rise, 5)
        k.plate([(-0.31, y0, y0 * rise - 0.17), (-0.31, y1, y1 * rise - 0.17), (-0.31, y1, y1 * rise + 0.07), (-0.31, y0, y0 * rise + 0.07)], 0.045, board)
        for i in range(max(1, round((y1 - y0) * 4))):
            y = y0 + 0.12 + 0.25 * i
            k.bolt((-0.333, y, y * rise - 0.05), (-1, 0, 0), 0.012, RUST)
        if y0 >= 0:
            k.box((-0.3, 0.44, 0.44 * rise - 0.13), (0.0, 0.56, 0.44 * rise - 0.03), rafter, 0.01)
        k.done(f"{P}_{piece}_R")
    k = K(f"{P}_Tri_L")
    n = 5
    k.plate([(-0.5, -0.03, 0), (0.5, -0.03, 0), (0.5, -0.03, rise)], 0.05, board)
    for i in range(n):  # upright boards cut to the slope
        a, b = -0.5 + i / n + 0.003, -0.5 + (i + 1) / n - 0.003
        k.plate([(a, -0.065, 0.004), (b, -0.065, 0.004), (b, -0.065, (b + 0.5) * rise), (a, -0.065, (a + 0.5) * rise)], 0.022 + 0.004 * (i % 2), board)
    k.done(f"{P}_Tri_R")
    k = K(f"{P}_Fill", 1)
    face(k, -0.5, 0.5, 0.0, 1.0)
    k.done()
    k = K(f"{P}_Ridge", 2)
    (ridge or cap)(k, rise, board)
    k.done()
    k = K(f"{P}_Finial")
    (end or plain_end)(k, rise, board)
    k.done()


def cap(k, rise, board):
    for s in (-1, 1):
        q = [(-0.51, 0, 0.115), (0.51, 0, 0.115), (0.51, s * 0.2, 0.115 - 0.2 * rise), (-0.51, s * 0.2, 0.115 - 0.2 * rise)]
        k.plate(q if s > 0 else q[::-1], 0.03, board)
        k.bolts([(x, s * 0.13, 0.135 - 0.13 * rise) for x in (-0.38, 0.12, 0.38)], (0, s * rise, 1), 0.011, RUST)
    k.tube([(-0.5, 0, 0.13), (0, 0.004, 0.135), (0.5, 0, 0.13)], 0.032, LEAD, 9)


def plain_end(k, rise, board):
    k.box((-0.06, -0.03, -0.35), (0.06, 0.03, 0.2), board, 0.012)
    k.turned((0, 0, 0.2), [(0.03, 0), (0.06, 0.04), (0.065, 0.09), (0.03, 0.14), (0.008, 0.2)], board, 10)


def fill_with(way, *args, **more):
    return lambda k, x0, x1, z0, z1: way(k, x0, x1, z0, z1, *args, **more)


# ---- the Third Shift (drow): dry stone out of their own mine, pit props, split slate ----
def stone_wall(name, shift, extra=None, hole=None):
    k = K(name, shift)
    for a in around(hole) if hole else ((-0.5, 0.5, 0, TOP),):
        masonry(k, *a, RUBBLE, (0.09, 0.2), (0.15, 0.45), 0.055, 0.045)
    ground(k, shift + 1, RUBBLE)
    if extra:
        extra(k)
    k.done()


def prop(k, x, y=-0.17, rad=0.075, wedge=True):
    k.pole((x, y, 0), (x, y, 2.86), rad, BEAM, 11, 0.008)
    if wedge:
        k.box((x - 0.13, y - 0.085, 2.84), (x + 0.13, y + 0.09, 2.98), BEAM, 0.014, ry(1.5))
        for s in (-1, 1):
            k.plate([(x + s * 0.02, y - 0.09, 2.8), (x + s * 0.12, y - 0.09, 2.84), (x + s * 0.02, y - 0.09, 2.85)][::s], 0.05, WOOD)


@kit
def RT_Drow_Wall():
    def b(k):
        prop(k, -0.28)

    def c(k):  # a ledge with the day's stubs of candle
        k.box((-0.24, -0.27, 1.3), (0.26, -0.05, 1.36), SLATE, 0.01)
        for i in range(4):
            k.turned((-0.15 + 0.1 * i, -0.18, 1.36), [(0.022, 0), (0.021, 0.03 + 0.017 * ((i * 3) % 4)), (0.006, 0.036 + 0.017 * ((i * 3) % 4))], BONE, 9)

    def d(k):  # a drain through the wall
        k.box((-0.1, -0.13, 0.32), (0.16, -0.09, 0.5), DARK, 0.006)
        k.plate([(-0.13, -0.24, 0.3), (0.19, -0.24, 0.3), (0.19, -0.05, 0.33), (-0.13, -0.05, 0.33)], 0.03, SLATE)
        for x in (-0.04, 0.03, 0.1):
            k.pole((x, -0.135, 0.33), (x, -0.135, 0.5), 0.008, RUST, 6)
    for i, (letter, extra) in enumerate((("A", None), ("B", b), ("C", c), ("D", d))):
        stone_wall(f"RT_Drow_Wall_{letter}", i, extra)

    def w(k):  # low, narrow, and shut most of the day
        window(k, -0.24, 0.24, 1.25, 1.8, BEAM, BEAM, 2, 1, SLATE, SLATE, WOOD, 40)
        k.box((-0.42, -0.19, 1.99), (0.42, -0.03, 2.14), BEAM, 0.014)
    stone_wall("RT_Drow_Wall_W", 5, w, (-0.24, 0.24, 1.25, 1.8))


@kit
def RT_Drow_Corner():
    k = K("RT_Drow_Corner", 3)
    twoways(k, lambda way: masonry(k, -0.10, 0.5, 0, TOP, RUBBLE, (0.09, 0.2), (0.15, 0.4), 0.055, 0.045))
    r, z = k.r, 0.0
    i = 0
    while z < TOP - 0.05:  # big stones, long one way and then the other
        h = min(r.uniform(0.24, 0.34), TOP - z)
        a, b = (0.26, 0.05) if i % 2 else (0.05, 0.26)
        S.block(k, (-0.235, -0.235, z + 0.005), (a, b, z + h - 0.005), 0.02, 0.007, RUBBLE)
        z, i = z + h, i + 1
    k.done()


def framed_door(name, post, over, lintel=0.0, extra=None):
    """The outside of a door: two posts, a lintel, the wall over it, a step."""
    k = K(name)
    for s in (-1, 1):
        k.box((s * 0.49 - 0.07, -0.15, 0), (s * 0.49 + 0.07, 0, 2.36), post, 0.014)
        k.box((s * 0.49 - 0.085, -0.17, 0), (s * 0.49 + 0.085, 0, 0.16), post, 0.014)
    k.box((-0.6 - lintel, -0.19, 2.3), (0.6 + lintel, 0, 2.5), post, 0.018, ry(0.5))
    over(k)
    k.box((-0.46, -0.36, 0), (0.46, -0.02, 0.055), STONE, 0.016)
    if extra:
        extra(k)
    k.done()


@kit
def RT_Drow_Door():
    def over(k):
        masonry(k, -0.5, 0.5, 2.5, TOP, RUBBLE, (0.09, 0.2), (0.15, 0.4), 0.055, 0.04)

    def tags(k):  # a peg and a number for everybody who lives here; the empty ones are down there now
        k.box((0.6, -0.135, 1.2), (0.86, -0.1, 1.78), BEAM, 0.008)
        for i in range(8):
            x, z = 0.67 + 0.12 * (i % 2), 1.7 - 0.13 * (i // 2)
            k.pole((x, -0.13, z), (x, -0.165, z + 0.006), 0.005, RUST, 6)
            if i not in (3, 6):
                k.disc((x, -0.157, z - 0.035), (0.05, -1, 0.04), 0.027, 0.004, BRASS, 14)

    def hood(k):
        tags(k)
        k.plate([(-0.75, -0.62, 2.46), (0.75, -0.62, 2.46), (0.75, -0.04, 2.74), (-0.75, -0.04, 2.74)], 0.05, SLATE)
        for s in (-1, 1):
            k.pole((s * 0.62, -0.08, 2.0), (s * 0.62, -0.55, 2.46), 0.04, BEAM, 8)
        number(k, (0, -0.19, 2.41), 3, 0.11)
    framed_door("RT_Drow_Door_A", BEAM, over, 0.06, tags)
    framed_door("RT_Drow_Door_B", BEAM, over, 0.14, hood)


@kit
def RT_Drow_Roof():
    roofset("Drow", 0.5, slabs((SLATE, SLATE, SLATE, RUBBLE), 0.17, (0.14, 0.34), 0.02), BEAM, 0.42)


def pit_lamp(k, at, s=1.0):
    """A miner's flame lamp, out: brass foot, dark glass, a gauze hood, its hook."""
    a = Vector(at)
    k.turned(a, [(0.045 * s, 0), (0.05 * s, 0.01 * s), (0.05 * s, 0.05 * s), (0.036 * s, 0.062 * s)], BRASS, 14)
    k.turned(a + Vector((0, 0, 0.062 * s)), [(0.033 * s, 0), (0.035 * s, 0.03 * s), (0.032 * s, 0.062 * s)], RUBBER, 14)
    k.turned(a + Vector((0, 0, 0.124 * s)), [(0.044 * s, 0), (0.042 * s, 0.012 * s), (0.034 * s, 0.02 * s), (0.032 * s, 0.085 * s), (0.04 * s, 0.09 * s), (0.012 * s, 0.108 * s)], GREY, 14)
    for i in range(4):
        t = TAU * (i + 0.5) / 4
        k.pole(a + Vector((math.cos(t) * 0.043 * s, math.sin(t) * 0.043 * s, 0.05 * s)), a + Vector((math.cos(t) * 0.043 * s, math.sin(t) * 0.043 * s, 0.13 * s)), 0.003 * s, BRASS, 5)
    k.tube([a + Vector((0, 0, 0.23 * s)), a + Vector((0, 0, 0.27 * s)), a + Vector((0.02 * s, 0, 0.29 * s)), a + Vector((0.0, 0, 0.31 * s))], 0.004 * s, RUST, 5)


@kit
def RT_Drow_Small():
    k = K("RT_Drow_Hang_Lamps")
    k.box((-0.4, -0.15, 1.9), (0.4, -0.1, 1.99), BEAM, 0.008)
    for i in range(5):
        x = -0.32 + 0.16 * i
        k.pole((x, -0.14, 1.95), (x, -0.2, 1.965), 0.006, RUST, 6)
        if i != 3:
            pit_lamp(k, (x, -0.195, 1.655), 1.0)
    k.done()
    k = K("RT_Drow_Hang_Tools")
    for i, x in enumerate((-0.26, 0.0, 0.24)):
        k.pole((x, -0.13, 2.05), (x, -0.19, 2.06), 0.008, RUST, 6)
        k.pole((x, -0.17, 1.05), (x + 0.01, -0.165, 2.02), 0.017, WOOD, 8)
        if i < 2:
            k.tube([(x - 0.26, -0.17, 1.9), (x - 0.1, -0.17, 1.985), (x + 0.12, -0.17, 1.985), (x + 0.26, -0.17, 1.9)], 0.016, IRON, 7, True)
        else:
            k.plate([(x - 0.11, -0.17, 1.02), (x, -0.17, 0.86), (x + 0.11, -0.17, 1.02), (x + 0.1, -0.17, 1.2), (x - 0.1, -0.17, 1.2)], 0.007, IRON)
    k.done()
    k = K("RT_Drow_Foot_Props")
    for i in range(6):
        x = -0.36 + 0.13 * i
        k.pole((x, -0.29 + 0.03 * (i % 2), 0), (x + 0.05, -0.15, 1.3 + 0.12 * ((i * 5) % 4)), 0.045 + 0.008 * (i % 3), LOG, 9, 0.01)
    k.done()
    k = K("RT_Drow_Foot_Spoil")  # what came up with the ore
    r = k.r
    for i in range(16):
        a = i / 16
        D.stone(k, (r.uniform(-0.4, 0.4) * (1 - a * 0.5), -0.17 - r.uniform(0, 0.13), 0.03 + a * 0.26), r.uniform(0.05, 0.12), i, RUBBLE)
    k.done()


@kit
def RT_Drow_Crown_Vent():
    """A shaft's breath: a stone stack with a turning cowl."""
    k = K("RT_Drow_Crown_Vent")
    for a, b in (((-0.42, -0.42), (0.42, -0.3)), ((-0.42, 0.3), (0.42, 0.42)), ((-0.42, -0.3), (-0.3, 0.3)), ((0.3, -0.3), (0.42, 0.3))):
        k.box((a[0], a[1], -1.4), (b[0], b[1], 1.0), RUBBLE, 0.01)
    r = k.r
    for j in range(8):
        for i in range(4):
            for s in (-1, 1):
                x = -0.44 + 0.22 * i
                for q in (0, 1):
                    lo, hi = Vector((x + 0.004, s * 0.43 - 0.03, 0.02 + j * 0.12)), Vector((x + 0.216, s * 0.43 + 0.03, 0.13 + j * 0.12))
                    if q:
                        lo, hi = Vector((lo.y, lo.x, lo.z)), Vector((hi.y, hi.x, hi.z))
                    S.block(k, lo - Vector((0, 0, 0.0)), hi, 0.012, 0.006 * r.random(), RUBBLE, 1)
    k.box((-0.52, -0.52, 0.98), (0.52, 0.52, 1.06), SLATE, 0.015)
    k.turned((0, 0, 1.06), [(0.26, 0), (0.24, 0.05), (0.2, 0.08), (0.2, 0.5), (0.22, 0.52)], IRON, 20)
    k.grid(lambda i, j: Vector((math.cos(math.pi * i / 10 + math.pi) * 0.27, -0.42 + 0.7 * j / 4, 1.62 - math.sin(math.pi * i / 10 + math.pi) * 0.24)), 10, 4, ZINC)
    k.grid(lambda i, j: Vector((math.cos(-math.pi * i / 10) * 0.262, -0.42 + 0.7 * j / 4, 1.62 + math.sin(math.pi * i / 10) * 0.232)), 10, 4, RUST)
    k.plate([(0, 0.28, 1.6), (0, 0.72, 1.55), (0, 0.72, 2.05), (0, 0.28, 1.86)], 0.012, ZINC)
    k.pole((0, 0, 1.5), (0, 0, 2.05), 0.016, RUST, 7)
    k.done()


def dry_rampart(name, shift, sheet, top, h, w, extra=None, half=0.25):
    """A town wall of laid stone, both its faces."""
    k = K(name, shift)
    k.box((-0.5, -half + 0.05, 0), (0.5, half - 0.05, top), sheet, 0)

    def face():
        n = len(k.bm.verts)
        masonry(k, -0.5, 0.5, 0, top, sheet, h, w, 0.06, 0.05)
        k.bm.verts.ensure_lookup_table()
        for v in k.bm.verts[n:]:
            v.co.y -= half - 0.06
    for turn in (0, 180):
        k.place(face, turn)
    if extra:
        extra(k)
    ground(k, shift + 20, sheet, 2)
    k.done()


@kit
def RT_Drow_Rampart():
    def coping(k):  # flat stones on edge, and iron out of the old cages
        r = k.r
        for i in range(8):
            x = -0.5 + i / 8
            k.box((x + 0.006, -0.24, 2.78), (x + 0.119, 0.24, 2.98 + r.uniform(-0.03, 0.05)), RUBBLE, 0.014, ry(r.uniform(-4, 4)))
        for x in (-0.36, -0.12, 0.12, 0.36):
            k.pole((x, 0, 2.8), (x + r.uniform(-0.02, 0.02), -0.12, 3.5 + r.uniform(-0.08, 0.1)), 0.013, RUST, 7, 0, 0.3)
        k.tube([(-0.5, -0.07, 3.24), (0, -0.075, 3.23), (0.5, -0.07, 3.24)], 0.009, RUST, 6)

    def shored(k):
        coping(k)
        for x in (-0.3, 0.3):
            k.pole((x, -0.27, 0), (x, -0.27, 2.8), 0.07, BEAM, 10, 0.01)
        for z in (0.5, 1.4, 2.3):
            k.box((-0.48, -0.335, z), (0.48, -0.3, z + 0.17), WOOD, 0.008, ry(k.r.uniform(-1.5, 1.5)))
    for i, (letter, extra) in enumerate((("A", coping), ("B", coping), ("C", shored))):
        dry_rampart(f"RT_Drow_Rampart_{letter}", i, RUBBLE, 2.8, (0.11, 0.22), (0.18, 0.5), extra)
    k = K("RT_Drow_Rampart_Corner")
    r = k.r
    for i in range(11):
        z = i * 0.3
        s = 0.42 - 0.008 * i
        for a in range(4):
            k.place(lambda: S.block(k, (-s, -s, z + 0.005), (0.06 if i % 2 else -0.06, -0.02, z + 0.295), 0.022, 0.008, RUBBLE), 90 * a)
        k.box((-0.48, -0.48, 3.3), (0.48, 0.48, 3.42), SLATE, 0.02, rz(r.uniform(-1, 1)))
    pit_lamp(k, (0, 0, 3.42), 3.2)
    k.done()


@kit
def RT_Drow_Gate():
    """The mouth of an adit, built over a street: frames of whole trunks, lagging boards, the shift board."""
    k = K("RT_Drow_Gate")
    for y in (-0.75, 0.0, 0.75):
        for s in (-1, 1):
            k.pole((s * 3.02, y, 0), (s * 2.72, y, 3.72), 0.17, BEAM, 14, 0.01)
            k.box((s * 3.02 - 0.24, y - 0.24, 0), (s * 3.02 + 0.24, y + 0.24, 0.12), STONE, 0.03)
            k.pole((s * 2.82, y, 2.7), (s * 2.1, y, 3.72), 0.1, BEAM, 10)
            k.tie((s * 2.79, y, 2.9), (0, 0, 1), 0.175, 3, RUST)
        k.pole((-3.3, y, 3.88), (3.3, y, 3.9), 0.19, BEAM, 14, 0.03)
    r = k.r
    for i in range(27):
        x = -3.25 + 0.25 * i
        k.box((x, -1.02 + r.uniform(-0.05, 0.05), 4.06), (x + 0.236, 1.02 + r.uniform(-0.05, 0.05), 4.12), r.choice((WOOD, SILVER, WOOD)), 0.008)
    for s in (-1, 1):
        for i in range(12):
            x = s * (3.22 - 0.022 * i)
            k.box((x - 0.03, -0.98, 0.1 + 0.3 * i), (x + 0.03, 0.98, 0.385 + 0.3 * i), r.choice((WOOD, SILVER)), 0.008)
    for i in range(46):  # roof stone thrown on top
        D.stone(k, (r.uniform(-3.2, 3.2), r.uniform(-0.9, 0.9), 4.14 + r.uniform(0, 0.12)), r.uniform(0.1, 0.24), i, RUBBLE)
    for i in range(12):
        D.tuft(k, (r.uniform(-3, 3), r.uniform(-0.9, 0.9), 4.2), 9, 0.3, i)
    k.box((-1.15, -1.05, 3.05), (1.15, -0.98, 3.62), BEAM, 0.012)  # who is down
    D.surround(k, -1.1, 1.1, 3.1, 3.57, 0.05, 1.0, 1.08, WOOD)
    for i in range(44):
        x, z = -1.0 + 0.095 * (i % 22), 3.45 - 0.2 * (i // 22)
        k.pole((x, -1.05, z), (x, -1.09, z), 0.005, RUST, 5)
        if (i * 7) % 5:
            k.disc((x, -1.085, z - 0.04), (0.03, -1, 0.03), 0.032, 0.005, BRASS, 12)
    for x in (-0.85, 0.85):
        D.chain(k, (x, -1.0, 3.72), (x, -1.0, 3.6), 0, 0.04)
    for s in (-1, 1):
        k.tube([(s * 2.35, -1.0, 3.78), (s * 2.35, -1.12, 3.76), (s * 2.35, -1.12, 3.6)], 0.012, RUST, 6)
        pit_lamp(k, (s * 2.35, -1.12, 2.75), 2.7)
    k.done()


@kit
def TW_Headframe():
    """The winding tower over the first shaft: raked legs, two wheels, the cage hung at the top, a rail round the hole."""
    k = K("TW_Headframe")
    k.box((-1.3, -1.3, 0), (1.3, 1.3, 0.3), CONCRETE, 0.03)
    k.box((-0.85, -0.85, 0.28), (0.85, 0.85, 0.32), RUBBER, 0)
    for s in (-1, 1):
        for q in (-1, 1):
            k.pole((s * 1.1, q * 1.1, 0.25), (s * 0.55, q * 0.62, 7.2), 0.13, BEAM, 12, 0.01)
        k.pole((s * 0.62, 2.9, 0.0), (s * 0.5, 0.6, 6.9), 0.12, BEAM, 12, 0.01)
        k.box((s * 0.62 - 0.25, 2.65, 0), (s * 0.62 + 0.25, 3.15, 0.25), CONCRETE, 0.03)
    for i, z in enumerate((1.6, 3.0, 4.4, 5.8)):
        f = 1.1 - (z - 0.25) / 6.95 * 0.55
        g = 1.1 - (z - 0.25) / 6.95 * 0.48
        for s in (-1, 1):
            k.box((-f - 0.12, s * g - 0.05, z - 0.08), (f + 0.12, s * g + 0.05, z + 0.08), BEAM, 0.012)
            k.box((s * f - 0.05, -g - 0.12, z - 0.24), (s * f + 0.05, g + 0.12, z - 0.09), BEAM, 0.012)
            k.pole((-f, s * g, z), (f * 0.9, s * g * 0.95, z + 1.3), 0.05, WOOD, 8)
            k.pole((f, s * g * 1.03, z), (-f * 0.9, s * g * 0.98, z + 1.3), 0.05, WOOD, 8)
            k.bolts([(x, s * g + s * 0.06, z) for x in (-f, 0, f)], (0, s, 0), 0.03, RUST)
    k.box((-0.95, -0.9, 7.1), (0.95, 0.9, 7.22), WOOD, 0.012)
    for s in (-1, 1):
        k.box((s * 0.42 - 0.07, -0.75, 7.2), (s * 0.42 + 0.07, 0.85, 7.42), BEAM, 0.015)
    for x in (-0.2, 0.2):  # the wheels: rim, groove, spokes
        c = Vector((x, 0.1, 8.05))
        for rad, t in ((0.74, 0.035), (0.68, 0.028)):
            k.tube([c + Vector((0, math.cos(a) * rad, math.sin(a) * rad)) for a in [TAU * i / 36 for i in range(37)]], t, IRON, 8)
        for i in range(8):
            a = TAU * i / 8
            k.pole(c, c + Vector((0, math.cos(a) * 0.7, math.sin(a) * 0.7)), 0.02, RUST, 7)
        k.disc(c, (1, 0, 0), 0.1, 0.14, RUST, 16)
        k.tube([c + Vector((0, -0.74, 0)), Vector((x, -0.64, 4.2)), Vector((x * 0.6, -0.3, 3.72))], 0.012, GREY, 6)
        k.tube([c + Vector((0, 0.45, 0.6)), Vector((x, 2.4, 3.6)), Vector((x, 4.0, 0.9))], 0.012, GREY, 6)
    k.pole((-0.5, 0.1, 8.05), (0.5, 0.1, 8.05), 0.05, GREY, 10)
    for s in (-1, 1):
        k.box((s * 0.42 - 0.06, -0.02, 7.4), (s * 0.42 + 0.06, 0.22, 8.18), BEAM, 0.012)
    k.box((-0.55, -0.6, 2.3), (0.55, 0.45, 2.37), IRON, 0.006)  # the cage
    k.box((-0.55, -0.6, 3.62), (0.55, 0.45, 3.68), IRON, 0.006)
    for x in (-0.53, 0.53):
        for y in (-0.58, 0.43):
            k.box((x - 0.025, y - 0.025, 2.3), (x + 0.025, y + 0.025, 3.66), RUST, 0.004)
        for i in range(6):
            k.pole((x, -0.55 + 0.19 * i, 2.35), (x, -0.55 + 0.19 * i, 3.62), 0.008, RUST, 5)
    for s in (-1, 1):  # a rail round the hole
        for z in (0.75, 1.15):
            k.pole((-1.2, s * 1.2, z), (1.2, s * 1.2, z), 0.02, GREY, 7)
            if s > 0:
                k.pole((-1.2, -1.2, z), (-1.2, 1.2, z), 0.02, GREY, 7)
        for x in (-1.2, 0, 1.2):
            k.pole((x, s * 1.2, 0.3), (x, s * 1.2, 1.18), 0.025, RUST, 8)
    number(k, (0, -1.35, 0.16), 9, 0.2)
    k.box((-1.6, 3.5, 0), (1.6, 4.6, 0.2), CONCRETE, 0.03)  # the winch
    k.tube([(x / 10 - 0.6, 4.05, 0.85) for x in range(13)], 0.42, GREY, 22, True)
    for x in (-0.68, 0.68):
        k.disc((x, 4.05, 0.85), (1, 0, 0), 0.6, 0.06, IRON, 26)
        k.box((x * 1.25 - 0.1, 3.8, 0.18), (x * 1.25 + 0.1, 4.3, 1.0), BEAM, 0.015)
    k.pole((0.9, 4.05, 0.85), (1.35, 4.05, 0.85), 0.04, GREY, 9)
    k.pole((1.3, 4.05, 0.85), (1.3, 4.4, 1.5), 0.03, WOOD, 8)
    for v in k.bm.verts:  # its winch stands behind it: the middle of both is the middle of its cells
        v.co.y -= 1.65
    k.done()


@kit
def TW_OreTub():
    """A mine tub on a stub of rail, half full."""
    k = K("TW_OreTub")
    for s in (-1, 1):
        k.box((-0.95, s * 0.27 - 0.025, 0.05), (0.95, s * 0.27 + 0.025, 0.13), RUST, 0.006)
    for i in range(5):
        k.box((-0.88 + 0.4 * i, -0.45, 0), (-0.7 + 0.4 * i, 0.45, 0.06), BEAM, 0.012, rz(k.r.uniform(-4, 4)))
    for x in (-0.32, 0.32):
        k.pole((x, -0.36, 0.26), (x, 0.36, 0.26), 0.022, GREY, 8)
        for s in (-1, 1):
            k.disc((x, s * 0.275, 0.26), (0, 1, 0), 0.14, 0.05, IRON, 20)
            k.disc((x, s * 0.31, 0.26), (0, 1, 0), 0.05, 0.05, RUST, 12)
    k.box((-0.55, -0.2, 0.3), (0.55, 0.2, 0.4), BEAM, 0.012)
    lo, hi = [(-0.4, -0.24), (0.4, -0.24), (0.4, 0.24), (-0.4, 0.24)], [(-0.58, -0.38), (0.58, -0.38), (0.58, 0.38), (-0.58, 0.38)]
    for i in range(4):
        j = (i + 1) % 4
        a, b, c, d = Vector((*lo[i], 0.4)), Vector((*lo[j], 0.4)), Vector((*hi[j], 0.95)), Vector((*hi[i], 0.95))
        k.plate([a, b, c, d], 0.022, IRON)
        k.bolts([a.lerp(d, f) * 0.92 + b.lerp(c, f) * 0.08 for f in (0.1, 0.35, 0.6, 0.85)], (b - a).cross(d - a), 0.013, RUST)
        k.tube([d, c], 0.022, RUST, 8, True)
    k.poly([(-0.52, -0.34, 0.8), (0.52, -0.34, 0.8), (0.52, 0.34, 0.8), (-0.52, 0.34, 0.8)], RUBBLE)
    for i in range(24):
        D.stone(k, (k.r.uniform(-0.45, 0.45), k.r.uniform(-0.28, 0.28), 0.82 + k.r.uniform(0, 0.09)), k.r.uniform(0.06, 0.13), i, (RUBBLE, COAL, STONE)[i % 3])
    k.done()


# ---- the Ninth Dock (orcoids): whole trunks, ship's chain, poured footings ----
def log_wall(name, shift, extra=None, hole=None):
    k = K(name, shift)
    k.box((-0.5, -0.2, 0), (0.5, 0, 0.42), CONCRETE, 0.02)
    k.bolts([(x, -0.2, 0.24) for x in (-0.3, 0.3)], rad=0.022, sheet=RUST)
    for a in around(hole, z0=0.42) if hole else ((-0.5, 0.5, 0.42, TOP),):
        logs(k, *a)
    ground(k, shift + 60, CONCRETE)
    if extra:
        extra(k)
    k.done()


@kit
def RT_Orc_Wall():
    def b(k):  # a strap of ship's plate holds three trunks that have split
        k.box((-0.14, -0.2, 0.9), (0.1, -0.165, 2.2), IRON, 0.008, ry(1.2))
        k.bolts([(x, -0.2, z) for z in (1.0, 1.4, 1.75, 2.1) for x in (-0.08, 0.04)], rad=0.02, sheet=RUST)

    def c(k):
        D.chain(k, (-0.5, -0.2, 2.35), (0.5, -0.2, 2.35), 0.16, 0.085, RUST)
        for x in (-0.47, 0.47):
            k.disc((x, -0.19, 2.36), (0, 1, 0), 0.06, 0.05, IRON, 12)

    def d(k):  # what they are asked to lift, and by whom it was lifted
        for i in range(3):
            k.box((-0.3 + 0.21 * i, -0.21, 1.2), (-0.13 + 0.21 * i, -0.17, 1.44), IRON, 0.008)
            k.disc((-0.215 + 0.21 * i, -0.215, 1.36), (0, 1, 0), 0.05, 0.02, RUST, 14)
        k.pole((-0.38, -0.19, 1.5), (0.4, -0.19, 1.5), 0.02, RUST, 8)
    for i, (letter, extra) in enumerate((("A", None), ("B", b), ("C", c), ("D", d))):
        log_wall(f"RT_Orc_Wall_{letter}", i, extra)
    log_wall("RT_Orc_Wall_W", 4, lambda k: window(k, -0.3, 0.3, 1.3, 1.95, IRON, BEAM, 2, 1, IRON, None, None, deep=0.12), (-0.3, 0.3, 1.3, 1.95))


@kit
def RT_Orc_Corner():
    k = K("RT_Orc_Corner")
    k.box((-0.33, -0.33, 0), (0.5, 0, 0.42), CONCRETE, 0.02)
    k.box((-0.33, 0, 0), (0, 0.5, 0.42), CONCRETE, 0.02)
    n = max(1, round((TOP - 0.42) / (0.135 * 1.86)))
    h = (TOP - 0.42) / n
    for i in range(n):  # the ends stick out past each other, every second one
        z = 0.42 + (i + 0.5) * h
        for way in (0, 1):
            far = -0.42 if (i + way) % 2 else -0.24
            zz = z
            a, b = Vector((far, -0.155, zz)), Vector((0.5, -0.155, zz))
            if way:
                a, b = Vector((a.y, a.x, zz)), Vector((b.y, b.x, zz))
            k.tube([a, a.lerp(b, 0.5), b], h * 0.54, BEAM, 14, True)
            d = (a - b).normalized()
            k.disc(a + d * 0.003, d, h * 0.47, 0.006, LOG, 14)
    for z in (1.0, 2.2):
        k.tie((-0.16, -0.16, z), (0, 0, 1), 0.2, 3, RUST)
    k.done()


@kit
def RT_Orc_Door():
    def over(k):
        logs(k, -0.5, 0.5, 2.48, TOP)

    def a(k):
        D.chain(k, (0.62, -0.2, 2.3), (0.62, -0.2, 1.35), 0, 0.07, RUST)
        k.tube([(0.62, -0.2, 1.3), (0.62, -0.2, 1.2), (0.7, -0.2, 1.12), (0.75, -0.2, 1.2)], 0.022, IRON, 8, True)

    def b(k):  # a hatch cover for a porch, an anchor nobody could lift
        a(k)
        k.plate([(-0.9, -0.8, 2.5), (0.9, -0.8, 2.5), (0.9, -0.05, 2.78), (-0.9, -0.05, 2.78)], 0.08, BEAM)
        for x in (-0.6, 0.0, 0.6):
            k.plate([(x - 0.05, -0.8, 2.55), (x + 0.05, -0.8, 2.55), (x + 0.05, -0.05, 2.83), (x - 0.05, -0.05, 2.83)], 0.02, IRON)
        for s in (-1, 1):
            D.chain(k, (s * 0.78, -0.75, 2.56), (s * 0.7, -0.1, 2.98), 0, 0.06, RUST)
        k.pole((-0.74, -0.24, 0.1), (-0.72, -0.2, 1.7), 0.05, RUST, 10)
        k.tube([(-1.02, -0.22, 0.62), (-0.95, -0.24, 0.28), (-0.74, -0.25, 0.1), (-0.53, -0.24, 0.28), (-0.46, -0.22, 0.62)], 0.055, RUST, 10, True)
        k.pole((-0.94, -0.22, 1.52), (-0.5, -0.2, 1.54), 0.04, RUST, 9)
        k.tube([(-0.72 + 0.09 * math.cos(t), -0.2, 1.79 + 0.09 * math.sin(t)) for t in [TAU * i / 14 for i in range(15)]], 0.022, RUST, 7)
    framed_door("RT_Orc_Door_A", BEAM, over, 0.1, a)
    framed_door("RT_Orc_Door_B", BEAM, over, 0.16, b)


@kit
def RT_Orc_Roof():
    roofset("Orc", 0.5, planks((BEAM, BEAM, SILVER, TAR)), BEAM, 0.44, gable=fill_with(logs))


def bollard(k, x, y, s=1.0, sheet=IRON):
    k.turned((x, y, 0), [(0.24 * s, 0), (0.25 * s, 0.03 * s), (0.17 * s, 0.08 * s), (0.15 * s, 0.2 * s), (0.145 * s, 0.42 * s), (0.2 * s, 0.5 * s), (0.22 * s, 0.56 * s), (0.18 * s, 0.63 * s), (0.06 * s, 0.67 * s)], sheet, 20)


@kit
def RT_Orc_Small():
    k = K("RT_Orc_Hang_Blocks")
    for i, x in enumerate((-0.28, 0.02, 0.3)):
        k.tube([(x, -0.15, 2.3), (x, -0.23, 2.3), (x, -0.23, 2.24)], 0.014, RUST, 6)
        s = (1.0, 1.35, 0.9)[i]
        z = 2.24 - 0.3 * s
        for q in (-1, 1):
            k.box((x - 0.07 * s, -0.23 + q * 0.045 * s - 0.012, z), (x + 0.07 * s, -0.23 + q * 0.045 * s + 0.012, z + 0.24 * s), WOOD, 0.012)
        k.disc((x, -0.23, z + 0.11 * s), (0, 1, 0), 0.075 * s, 0.05 * s, IRON, 16)
        k.tube([(x, -0.23, z), (x, -0.23, z - 0.05), (x + 0.05 * s, -0.23, z - 0.11 * s), (x + 0.02, -0.23, z - 0.15 * s), (x - 0.04, -0.23, z - 0.12 * s)], 0.014 * s, RUST, 7, True)
    k.done()
    k = K("RT_Orc_Hang_Rope")
    for i, x in enumerate((-0.24, 0.2)):
        k.pole((x, -0.13, 1.92), (x, -0.24, 1.95), 0.016, RUST, 7)
        for j in range(6):
            a, b = 0.15 + 0.012 * j, 0.3 + 0.013 * ((j * 3) % 5)
            k.tube([(x + math.cos(t) * a, -0.17 - 0.012 * (j % 4), 1.66 + math.sin(t) * b) for t in [TAU * q / 20 for q in range(21)]], 0.014, ROPE if i else LINEN, 6)
    k.done()
    k = K("RT_Orc_Foot_Bollard")
    bollard(k, -0.16, -0.24, 0.62, RUST)
    D.chain(k, (-0.02, -0.3, 0.27), (0.42, -0.26, 0.05), 0.05, 0.06, RUST)
    for j in range(3):
        k.tube([(-0.16 + math.cos(t) * 0.125, -0.24 + math.sin(t) * 0.125, 0.14 + 0.035 * j + 0.004 * t) for t in [TAU * q / 16 for q in range(17)]], 0.017, ROPE, 6)
    k.done()
    k = K("RT_Orc_Foot_Pallet")
    D.crate(k, (0.0, -0.2, 0.0), (0.62, 0.3, 0.34), 2, WOOD, 3, IRON)
    D.sack(k, (-0.14, -0.21, 0.34), (0.15, 0.12, 0.24), CLOTH, 4)
    D.sack(k, (0.15, -0.2, 0.34), (0.15, 0.12, 0.22), CLOTH, 9)
    k.done()
    k = K("RT_Orc_Crown_Davit")  # every house has something to lift with
    for x in (-0.45, 0.45):
        k.pole((x, 0, -1.6), (0, -0.05, 1.7), 0.08, BEAM, 11)
    k.pole((0, 0.7, -0.8), (0, -0.05, 1.7), 0.07, BEAM, 10)
    k.pole((0, 0.5, 1.25), (0, -1.6, 2.1), 0.085, BEAM, 12, 0, 0.8)
    k.tie((0, -0.05, 1.5), (0, 0, 1), 0.1, 6)
    k.disc((0, -1.5, 1.95), (1, 0, 0), 0.12, 0.06, IRON, 16)
    k.tube([(0, -1.62, 1.93), (0, -1.62, 0.6)], 0.012, GREY, 6)
    k.tube([(0, -1.5, 2.07), (0, -0.1, 1.55), (0.02, 0.4, 0.3)], 0.012, GREY, 6)
    k.tube([(0, -1.62, 0.6), (0, -1.62, 0.48), (0, -1.52, 0.38), (0, -1.46, 0.48)], 0.028, RUST, 8, True)
    k.done()


@kit
def RT_Orc_Rampart():
    for i, letter in enumerate("ABC"):
        k = K(f"RT_Orc_Rampart_{letter}", i)
        r = k.r
        for s in (-1, 1):  # trunks stacked between pairs of piles, rubble between
            for j in range(9):
                k.tube([(-0.5 + q / 4, s * 0.13, 0.16 + 0.315 * j + (0 if q in (0, 4) else r.uniform(-0.012, 0.012))) for q in range(5)], 0.168, BEAM if (i + j + s) % 5 else LOG, 14)
        for s in (-1, 1):
            k.pole((0.27 * s if i == 1 else 0, s * 0.33, 0), (0.27 * s if i == 1 else 0, s * 0.32, 3.35), 0.1, BEAM, 11, 0.01)
        k.tie((0, 0.0, 2.95), (0, 0, 1), 0.3, 1, RUST)
        D.chain(k, (-0.5, -0.33, 2.2), (0.5, -0.33, 2.2), 0.2, 0.09, RUST)
        if letter == "C":  # fenders: old tyres
            k.tyre((0.25, -0.38, 1.1), (0.1, 1, 0), 0.34, 0.09)
            D.chain(k, (0.25, -0.38, 2.1), (0.25, -0.38, 1.42), 0, 0.05, RUST)
        ground(k, i + 90, CONCRETE, 2)
        k.done()
    k = K("RT_Orc_Rampart_Corner")
    for x, y, h in ((0, 0, 4.1), (0.28, -0.05, 3.7), (-0.05, 0.28, 3.6), (0.24, 0.24, 3.4)):
        k.pole((x, y, 0), (x * 0.7, y * 0.7, h), 0.17, BEAM, 14, 0.01)
        k.disc((x * 0.7, y * 0.7, h + 0.02), (0, 0, 1), 0.175, 0.05, IRON, 14)
    for z in (0.8, 1.9, 3.0):
        k.tie((0.1, 0.1, z), (0, 0, 1), 0.36 - 0.02 * z, 4, RUST)
    k.done()


@kit
def RT_Orc_Gate():
    """Two clusters of mooring piles, a ship's boom between them, and the hook under which everybody walks."""
    k = K("RT_Orc_Gate")
    for s in (-1, 1):
        for i, (x, y, h) in enumerate(((2.95, 0, 6.4), (3.3, -0.24, 5.4), (3.3, 0.24, 5.0), (2.95, -0.4, 4.6), (2.95, 0.4, 4.4))):
            k.pole((s * x, y, 0), (s * (x - 0.05), y * 0.8, h), 0.19, BEAM, 14, 0.015)
            k.disc((s * (x - 0.05), y * 0.8, h + 0.02), (0, 0, 1), 0.2, 0.07, IRON, 16)
        for z in (1.0, 2.6, 4.0):
            for j in range(3):
                k.tube([(s * 3.08 + math.cos(t) * 0.46, math.sin(t) * 0.62, z + 0.07 * j) for t in [TAU * q / 24 for q in range(25)]], 0.034, ROPE, 7)
        k.tyre((s * 2.95, -0.62, 1.5), (0, 1, 0.1), 0.38, 0.1)
        D.chain(k, (s * 2.95, -0.62, 2.6), (s * 2.95, -0.62, 1.88), 0, 0.07, RUST)
        for i in range(7):  # the leaves
            k.tube([(s * 2.6, 0.62 + 2.4 * q / 4, 0.3 + 0.36 * i) for q in range(5)], 0.15, LOG if i % 3 else BEAM, 12, True)
        k.box((s * 2.6 - 0.2, 0.8, 0.1), (s * 2.6 + 0.2, 0.9, 2.75), IRON, 0.01)
        k.box((s * 2.6 - 0.2, 2.6, 0.1), (s * 2.6 + 0.2, 2.7, 2.75), IRON, 0.01)
    k.pole((-3.9, -0.05, 5.0), (3.7, -0.05, 5.2), 0.2, BEAM, 16, 0.03, 0.8)
    for x in (-2.95, 2.95):
        for j in range(5):
            k.tie((x + 0.05 * j, -0.05, 5.1), (1, 0.15, 0), 0.22, 1)
    for i in range(3):
        k.tube([(-1.9 + 1.9 * i + math.cos(t) * 0.23, -0.05, 5.1 + math.sin(t) * 0.23) for t in [TAU * q / 14 for q in range(15)]], 0.03, IRON, 7)
    for s in (-1, 1):  # the block and its hook
        k.box((-0.24, -0.05 + s * 0.12 - 0.03, 3.95), (0.24, -0.05 + s * 0.12 + 0.03, 4.65), BEAM, 0.05)
    k.disc((0, -0.05, 4.3), (0, 1, 0), 0.26, 0.16, IRON, 24)
    for x in (-0.24, 0.24):
        k.tube([(x, -0.05, 4.3), (x * 0.8, -0.05, 5.05)], 0.022, GREY, 7)
    k.tube([(0, -0.05, 3.98), (0, -0.05, 3.7), (0.22, -0.05, 3.46), (0.12, -0.05, 3.2), (-0.12, -0.05, 3.18), (-0.24, -0.05, 3.36)], 0.065, RUST, 12, True)
    k.box((-1.9, -0.1, 4.42), (-0.6, -0.04, 4.84), WOOD, 0.012, ry(1))
    number(k, (-1.25, -0.1, 4.63), 9, 0.32)
    for x in (-1.75, -0.75):
        D.chain(k, (x, -0.07, 5.0), (x, -0.07, 4.82), 0, 0.05, RUST)
    k.done()


@kit
def TW_DockCrane():
    """The town's crane: a trunk mast on a turning foot, a boom, a hand winch, a load in the air."""
    k = K("TW_DockCrane")
    k.turned((0, 0, 0), [(1.25, 0), (1.25, 0.28), (1.18, 0.34)], CONCRETE, 28)
    k.turned((0, 0, 0.34), [(0.7, 0), (0.7, 0.1), (0.5, 0.14)], IRON, 26)
    for i in range(12):
        t = TAU * i / 12
        k.bolt((math.cos(t) * 0.6, math.sin(t) * 0.6, 0.445), (0, 0, 1), 0.04, RUST)
    k.pole((0, 0, 0.4), (0, 0, 6.6), 0.24, BEAM, 18, 0, 0.8)
    for z in (1.4, 3.0, 4.6, 6.2):
        k.disc((0, 0, z), (0, 0, 1), 0.25 - 0.006 * z, 0.09, IRON, 18)
    k.pole((0, -0.3, 1.2), (0.1, -4.4, 6.3), 0.15, BEAM, 14, 0.03, 0.7)
    for x in (-0.2, 0.2):
        k.box((x - 0.04, -0.5, 1.0), (x + 0.04, 0.1, 1.45), IRON, 0.01)
        k.tube([(x * 0.6, 0, 6.5), (0.1 + x * 0.3, -4.3, 6.35)], 0.018, GREY, 6)
        k.tube([(x, 0, 6.5), (x * 5, 1.3, 0.3)], 0.018, GREY, 6)
        k.box((x * 5 - 0.12, 1.12, 0), (x * 5 + 0.12, 1.48, 0.32), CONCRETE, 0.03)
    k.disc((0.1, -4.4, 6.2), (1, 0, 0), 0.2, 0.09, IRON, 20)
    k.tube([(0.1, -4.6, 6.2), (0.1, -4.6, 4.15)], 0.016, GREY, 6)
    k.tube([(0.1, -4.35, 6.38), (0.0, -0.4, 2.2), (0, 0.42, 1.62)], 0.016, GREY, 6)
    k.box((-0.05, -4.68, 3.75), (0.25, -4.52, 4.2), WOOD, 0.03)
    k.tube([(0.1, -4.6, 3.76), (0.1, -4.6, 3.62), (0.2, -4.6, 3.52), (0.12, -4.6, 3.42)], 0.03, RUST, 8, True)
    for i in range(5):  # three trunks in a sling
        k.tube([(0.1 + math.cos(t) * 0.34, -5.0 + 0.2 * i, 2.92 + math.sin(t) * 0.3 + (0.35 * max(0, math.sin(t)) ** 6)) for t in [TAU * q / 18 for q in range(19)]], 0.02, ROPE, 6)
    for x, z in ((-0.05, 2.82), (0.25, 2.8), (0.1, 3.06)):
        k.pole((x, -5.7, z), (x + 0.03, -3.5, z + 0.05), 0.15, LOG, 14, 0.02)
    k.tube([(x / 10 - 0.25, 0.5, 1.45) for x in range(6)], 0.17, GREY, 16, True)  # winch
    for x in (-0.3, 0.3):
        k.disc((x, 0.5, 1.45), (1, 0, 0), 0.33, 0.04, RUST, 22)
        k.box((x * 1.15 - 0.03, 0.16, 1.2), (x * 1.15 + 0.03, 0.62, 1.6), IRON, 0.008)
    for s in (-1, 1):
        k.pole((s * 0.36, 0.5, 1.45), (s * 0.55, 0.5, 1.45), 0.025, GREY, 8)
        k.pole((s * 0.55, 0.5, 1.45), (s * 0.55, 0.5 + s * 0.3, 1.15), 0.022, GREY, 8)
        k.pole((s * 0.55, 0.5 + s * 0.3, 1.15), (s * 0.85, 0.5 + s * 0.3, 1.15), 0.024, WOOD, 8)
    k.done()


@kit
def TW_Bollard():
    k = K("TW_Bollard")
    k.box((-0.42, -0.42, 0), (0.42, 0.42, 0.12), CONCRETE, 0.025)
    k.place(lambda: bollard(k, 0, 0, 1.15), 0, (0, 0, 0.1))
    for j in range(4):
        k.tube([(math.cos(t) * 0.205, math.sin(t) * 0.205, 0.3 + 0.055 * j + 0.008 * t) for t in [TAU * q / 20 for q in range(21)]], 0.03, ROPE, 7)
    k.tube([(0.2, 0, 0.32), (0.36, -0.12, 0.2), (0.4, -0.3, 0.15), (0.2, -0.38, 0.15), (-0.1, -0.36, 0.15)], 0.03, ROPE, 7, True)
    k.done()


# ---- the Stokehold (impids): brick burnt black at the top, red iron, tiles, chimneys ----
def brick(k, x0, x1, z0, z1, some=0.4, deep=0.05):
    masonry(k, x0, x1, z0, z1, BRICK, (0.074, 0.076), (0.215, 0.235), deep, 0.022, some, 0.003)


def brick_wall(name, shift, extra=None, hole=None):
    k = K(name, shift)
    for a in around(hole) if hole else ((-0.5, 0.5, 0, TOP),):
        brick(k, *a)
    for i in range(6):  # a course on edge under the eave
        k.box((-0.5 + i / 6 + 0.006, -0.125, 2.78), (-0.5 + (i + 1) / 6 - 0.006, -0.03, 2.93), FIRED, 0.008)
    ground(k, shift + 120, COAL)
    if extra:
        extra(k)
    k.done()


def tie_plate(k, x, z, s=1.0):
    """The iron star on the end of a rod that keeps two walls together."""
    k.disc((x, -0.095, z), (0, 1, 0), 0.09 * s, 0.03, RUST, 18)
    for i in range(4):
        t = math.pi * i / 4
        k.box((x - 0.17 * s, -0.125, z - 0.018), (x + 0.17 * s, -0.095, z + 0.018), RUST, 0.006, ry(math.degrees(t)), (x, -0.11, z))
    k.bolt((x, -0.125, z), (0, -1, 0), 0.032 * s, IRON)


@kit
def RT_Imp_Wall():
    def c(k):  # an oven door
        k.box((-0.3, -0.13, 0.75), (0.3, -0.05, 1.45), IRON, 0.02)
        D.arc(k, (0, 1.1), 0.25, 0, 360, 0.045, 0.12, 0.16, RUST, 26)
        k.box((-0.2, -0.155, 0.92), (0.2, -0.125, 1.28), RUST, 0.02)
        for x in (-0.1, 0, 0.1):
            k.box((x - 0.014, -0.162, 0.97), (x + 0.014, -0.15, 1.23), RUBBER, 0.003)
        k.pole((0.26, -0.16, 1.02), (0.26, -0.19, 1.2), 0.014, GREY, 7)
        k.box((-0.36, -0.2, 0.68), (0.36, -0.04, 0.75), IRON, 0.01)
        for i in range(5):
            D.stone(k, (-0.24 + 0.12 * i, -0.16, 0.77), 0.03, i, COAL)
    for i, (letter, extra) in enumerate((("A", None), ("B", lambda k: tie_plate(k, 0.02, 2.2)), ("C", c),
                                         ("D", lambda k: [k.box((-0.34 + 0.17 * i, -0.115, 2.36), (-0.26 + 0.17 * i, -0.02, 2.6), RUBBER, 0.006) for i in range(5)]))):
        brick_wall(f"RT_Imp_Wall_{letter}", i, extra)

    def w(k):
        window(k, -0.28, 0.28, 1.2, 1.95, IRON, IRON, 3, 3, BRICK)
        for i in range(9):  # an arch of bricks on edge over it
            t = math.radians(140 - 12.5 * i)
            c = Vector((0, 0, 1.62))
            p = c + Vector((math.cos(t) * 0.52, 0, math.sin(t) * 0.52))
            k.box((p.x - 0.036, -0.14, p.z - 0.1), (p.x + 0.036, -0.04, p.z + 0.1), BRICK, 0.008, ry(90 - math.degrees(t)))
    brick_wall("RT_Imp_Wall_W", 5, w, (-0.28, 0.28, 1.2, 1.95))


@kit
def RT_Imp_Corner():
    k = K("RT_Imp_Corner", 2)
    twoways(k, lambda way: brick(k, -0.08, 0.5, 0, TOP))
    i, z = 0, 0.0
    while z < TOP - 0.02:
        h = 0.225
        a, b = (0.2, 0.04) if i % 2 else (0.04, 0.2)
        for j in range(3):
            e = min(TOP, z + 0.075 * (j + 1))
            if e > z + 0.075 * j + 0.02:
                k.box((-0.225, -0.225, z + 0.075 * j + 0.004), (a, b, e - 0.004), BRICK, 0.008)
        z, i = z + h, i + 1
    k.done()


@kit
def RT_Imp_Door():
    def over(k):
        brick(k, -0.5, 0.5, 2.5, TOP, 0.6)

    def b(k):  # a hood of old boiler plate, a bucket of the first fire's ash
        k.grid(lambda i, j: Vector((math.cos(math.pi * i / 14) * 0.72, -0.05 - 0.6 * j / 3, 2.42 + math.sin(math.pi * i / 14) * 0.42)), 14, 3, IRON)
        k.grid(lambda i, j: Vector((math.cos(math.pi - math.pi * i / 14) * 0.7, -0.05 - 0.6 * j / 3, 2.41 + math.sin(math.pi * i / 14) * 0.4)), 14, 3, RUST)
        for y in (-0.08, -0.62):
            k.tube([(math.cos(math.pi * i / 14) * 0.72, y, 2.42 + math.sin(math.pi * i / 14) * 0.42) for i in range(15)], 0.022, RUST, 7, True)
        k.turned((0.72, -0.24, 0), [(0.1, 0), (0.13, 0.26), (0.14, 0.27), (0.12, 0.26), (0.11, 0.2)], ZINC, 16)
        k.lump((0.72, -0.24, 0.21), (0.11, 0.11, 0.05), COAL, 0.2, 3)
    framed_door("RT_Imp_Door_A", IRON, over, 0.0, lambda k: tie_plate(k, 0.0, 2.75, 0.7))
    framed_door("RT_Imp_Door_B", IRON, over, 0.05, b)


@kit
def RT_Imp_Roof():
    def crest(k, rise, board):
        for i in range(3):
            c = -0.333 + 0.333 * i
            k.grid(lambda u, v, c=c, i=i: Vector((c - 0.18 + 0.36 * v, math.cos(math.pi * u / 8) * 0.15, 0.03 + 0.02 * v + math.sin(math.pi * u / 8) * 0.13 - 0.1 * rise * abs(math.cos(math.pi * u / 8)) + 0.002 * i)), 8, 1, (CLAY, FIRED, CLAY)[i])
    roofset("Imp", 0.5, pantiles((CLAY, CLAY, FIRED)), IRON, 0.40, crest, gable=fill_with(brick))


def chimney(k, x, y, z0, z1, w=0.5, pots=2):
    """A brick stack, corbelled at the head, soot on its shoulders."""
    h = w / 2
    k.box((x - h, y - h, z0), (x + h, y + h, z1), BRICK, 0.012)
    r = k.r
    n = int((z1 - max(z0, 0)) / 0.075)
    for j in range(n):
        z = max(z0, 0) + j * 0.075
        for a in range(4):
            if r.random() < 0.45:
                t = r.uniform(-h + 0.12, h - 0.12)
                k.place(lambda: k.box((t - 0.105, -h - 0.014, z + 0.004), (t + 0.105, -h + 0.03, z + 0.071), BRICK, 0.007), 90 * a, (x, y, 0))
    for i in range(3):
        k.box((x - h - 0.03 * (i + 1), y - h - 0.03 * (i + 1), z1 - 0.24 + 0.08 * i), (x + h + 0.03 * (i + 1), y + h + 0.03 * (i + 1), z1 - 0.165 + 0.08 * i), BRICK, 0.01)
    k.box((x - h * 0.7, y - h * 0.7, z1 - 0.01), (x + h * 0.7, y + h * 0.7, z1 + 0.03), COAL, 0.02)
    for i in range(pots):
        px = x + (i - (pots - 1) / 2) * w * 0.52
        k.turned((px, y, z1), [(0.11, 0), (0.115, 0.05), (0.09, 0.08), (0.08, 0.36), (0.1, 0.38), (0.1, 0.43), (0.075, 0.43), (0.07, 0.3)], CLAY, 16)


@kit
def RT_Imp_Small():
    k = K("RT_Imp_Crown_Stack")
    chimney(k, 0, 0.1, -1.6, 1.9, 0.56, 2)
    k.done()
    k = K("RT_Imp_Crown_Pair")
    chimney(k, -0.55, 0, -1.7, 1.4, 0.46, 1)
    chimney(k, 0.5, 0.15, -1.7, 2.3, 0.52, 2)
    k.pole((-0.3, 0.05, 1.05), (0.25, 0.1, 1.05), 0.018, RUST, 7)
    k.done()
    k = K("RT_Imp_Hang_Irons")
    k.pole((-0.4, -0.16, 2.06), (0.4, -0.16, 2.06), 0.014, RUST, 7)
    for x in (-0.38, 0.38):
        k.pole((x, -0.05, 2.06), (x, -0.17, 2.06), 0.014, RUST, 7)
    for i in range(5):
        x, z = -0.3 + 0.15 * i, 0.95 + 0.1 * ((i * 3) % 4)
        k.pole((x, -0.17, 2.03), (x, -0.165, z), 0.009, IRON, 6)
        k.tube([(x + 0.018 * math.cos(t), -0.17, 2.055 + 0.024 * math.sin(t)) for t in [TAU * q / 10 for q in range(11)]], 0.006, IRON, 5)
        if i % 3 == 0:
            k.tube([(x, -0.165, z), (x, -0.165, z - 0.05), (x + 0.07, -0.165, z - 0.08)], 0.01, IRON, 6, True)
        elif i % 3 == 1:
            k.box((x - 0.09, -0.175, z - 0.05), (x + 0.09, -0.155, z), IRON, 0.004)
        else:
            k.plate([(x - 0.07, -0.165, z - 0.2), (x + 0.07, -0.165, z - 0.2), (x + 0.075, -0.165, z), (x - 0.075, -0.165, z)], 0.008, IRON)
    k.done()
    k = K("RT_Imp_Foot_Coal")
    r = k.r
    for i in range(26):
        a = i / 26
        D.stone(k, (r.uniform(-0.36, 0.36) * (1 - a * 0.6), -0.16 - r.uniform(0, 0.14) * (1 - a * 0.4), 0.02 + a * 0.24), r.uniform(0.04, 0.085), i, COAL)
    k.pole((0.3, -0.2, 0.1), (0.42, -0.1, 0.95), 0.016, WOOD, 7)
    k.plate([(0.2, -0.27, 0.02), (0.36, -0.29, 0.02), (0.38, -0.21, 0.24), (0.24, -0.19, 0.24)], 0.008, IRON)
    k.done()
    k = K("RT_Imp_Foot_Bricks")
    r = k.r
    for j in range(6):
        for i in range(5 - (j > 3) * 2):
            k.box((-0.36 + 0.15 * i + 0.01 * (j % 2), -0.33 + 0.01 * (i % 2), 0.072 * j), (-0.36 + 0.15 * i + 0.135, -0.1, 0.072 * j + 0.068), FIRED if (i + j) % 4 else CLAY, 0.008, rz(r.uniform(-3, 3)))
    k.done()


@kit
def RT_Imp_Rampart():
    def spikes(k):
        for i in range(5):
            k.box((-0.5 + 0.2 * i + 0.005, -0.27, 2.62), (-0.3 + 0.2 * i - 0.005, 0.27, 2.74), CLAY if i % 2 else FIRED, 0.012)
        for x in (-0.4, -0.2, 0.0, 0.2, 0.4):
            k.pole((x, 0, 2.7), (x, 0, 3.35), 0.016, RUST, 7, 0, 0.25)

    def buttress(k):
        spikes(k)
        for i in range(5):
            k.box((-0.2 + 0.005 * i, -0.52 + 0.05 * i, 0.5 * i), (0.2 - 0.005 * i, -0.2, 0.5 * i + 0.49), BRICK, 0.012)
        k.place(lambda: tie_plate(k, 0, 2.35, 1.2), 0, (0, -0.17, 0))
    for i, (letter, extra) in enumerate((("A", spikes), ("B", spikes), ("C", buttress))):
        dry_rampart(f"RT_Imp_Rampart_{letter}", i, BRICK, 2.62, (0.074, 0.076), (0.215, 0.235), extra)
    k = K("RT_Imp_Rampart_Corner")
    chimney(k, 0, 0, 0, 4.4, 0.74, 1)
    k.done()


@kit
def RT_Imp_Gate():
    """Two stacks that smoke when the town is at home, an iron arch, the oldest furnace door over it."""
    k = K("RT_Imp_Gate")
    for s in (-1, 1):
        chimney(k, s * 3.05, 0, 0, 5.6, 0.92, 2)
        for z in (1.2, 2.6, 4.0):
            k.box((s * 3.05 - 0.49, -0.49, z), (s * 3.05 + 0.49, 0.49, z + 0.08), RUST, 0.01)
        k.place(lambda: tie_plate(k, 0, 3.3, 1.6), 0, (s * 3.05, -0.4, 0))
        for j in range(2):  # the leaves: riveted plate, open
            y0 = 0.6 + 1.15 * j
            k.box((s * 2.55 - 0.02, y0, 0.12), (s * 2.55 + 0.02, y0 + 1.12, 2.7), IRON, 0.006)
            for z in (0.3, 1.4, 2.5):
                k.box((s * 2.55 - 0.045, y0, z), (s * 2.55 + 0.045, y0 + 1.12, z + 0.1), RUST, 0.006)
                k.bolts([(s * 2.55 - s * 0.045, y0 + 0.12 + 0.22 * q, z + 0.05) for q in range(5)], (-s, 0, 0), 0.018, IRON)
    for rad, t in ((2.62, 0.06), (2.95, 0.05)):
        k.tube([(math.cos(math.pi * i / 24) * rad, 0, 3.0 + math.sin(math.pi * i / 24) * rad * 0.62) for i in range(25)], t, RUST, 9)
    for i in range(1, 16):
        t = math.pi * i / 16
        k.pole((math.cos(t) * 2.62, 0, 3.0 + math.sin(t) * 2.62 * 0.62), (math.cos(t) * 2.95, 0, 3.0 + math.sin(t) * 2.95 * 0.62), 0.025, IRON, 7)
    k.disc((0, -0.12, 4.72), (0, 1, 0), 0.62, 0.12, IRON, 30)
    D.arc(k, (0, 4.72), 0.56, 0, 360, 0.09, 0.16, 0.24, RUST, 34)
    for i in range(12):
        t = TAU * i / 12
        k.bolt((math.cos(t) * 0.56, -0.24, 4.72 + math.sin(t) * 0.56), (0, -1, 0), 0.034, IRON)
    k.box((-0.3, -0.22, 4.52), (0.3, -0.17, 4.92), RUST, 0.03)
    number(k, (0, -0.225, 4.72), 109, 0.2)  # how many years it has burned
    k.done()


@kit
def TW_BottleKiln():
    """The oldest oven: a bottle of brick as high as two houses, hoops of iron, fire mouths round its foot."""
    k = K("TW_BottleKiln")
    prof = [(2.35, 0), (2.38, 0.5), (2.32, 1.4), (2.12, 2.4), (1.75, 3.5), (1.25, 4.6), (0.86, 5.6), (0.68, 6.5), (0.64, 7.2), (0.74, 7.3), (0.74, 7.5), (0.6, 7.52), (0.56, 7.1)]

    def rad(z):
        for (a, u), (b, v) in zip(prof, prof[1:10]):
            if u <= z <= v:
                return a + (b - a) * (z - u) / (v - u)
        return 0.7
    k.grid(lambda i, j: Vector((math.cos(TAU * i / 40) * prof[j][0], math.sin(TAU * i / 40) * prof[j][0], prof[j][1])), 40, len(prof) - 1, BRICK, True)
    r = k.r
    for j in range(0, 94):  # bricks that stand proud, course by course
        z = 0.02 + j * 0.077
        q = rad(z + 0.035)
        n = int(TAU * q / 0.24)
        for i in range(n):
            if r.random() < 0.28:
                t = TAU * (i + 0.5 * (j % 2)) / n
                w = 0.105
                c, a = Vector((math.cos(t), math.sin(t), 0)), Vector((-math.sin(t), math.cos(t), 0))
                o = c * (q + 0.014)
                k.plate([o - a * w + Vector((0, 0, z)), o + a * w + Vector((0, 0, z)), o + a * w * 0.995 + Vector((0, 0, z + 0.068)) + c * (rad(z + 0.07) - q), o - a * w * 0.995 + Vector((0, 0, z + 0.068)) + c * (rad(z + 0.07) - q)], 0.03, BRICK)
    for z in (0.95, 1.9, 2.9, 4.1, 5.3, 6.4):
        k.tube([(math.cos(TAU * i / 36) * (rad(z) + 0.035), math.sin(TAU * i / 36) * (rad(z) + 0.035), z) for i in range(37)], 0.035, RUST, 7)
        k.box((-0.09, -rad(z) - 0.12, z - 0.05), (0.09, -rad(z) + 0.02, z + 0.05), IRON, 0.012)
    for i in range(6):  # the mouths
        def mouth(i=i):
            k.box((-0.42, -2.62, 0), (0.42, -2.2, 0.95), BRICK, 0.02)
            k.box((-0.26, -2.64, 0.14), (0.26, -2.5, 0.66), RUBBER, 0.01)
            D.arc(k, (0, 0.62), 0.3, 0, 180, 0.08, 2.58, 2.66, BRICK, 12)
            for x in (-0.16, -0.05, 0.06, 0.17):
                k.pole((x, -2.65, 0.14), (x, -2.65, 0.72), 0.014, RUST, 6)
            k.box((-0.34, -2.95, 0), (0.34, -2.62, 0.06), IRON, 0.01)
            for q in range(6):
                D.stone(k, (-0.22 + 0.09 * q, -2.78 + 0.05 * (q % 3), 0.08), 0.05, i * 7 + q, COAL)
        if i != 3:
            k.place(mouth, 60 * i)

    def way_in():
        k.box((-0.7, -2.75, 0), (0.7, -2.1, 2.3), BRICK, 0.03)
        k.box((-0.48, -2.78, 0.02), (0.48, -2.7, 1.98), IRON, 0.015)
        for z in (0.4, 1.0, 1.6):
            k.box((-0.48, -2.82, z), (0.48, -2.77, z + 0.09), RUST, 0.008)
            k.bolts([(x, -2.82, z + 0.045) for x in (-0.36, -0.12, 0.12, 0.36)], rad=0.02, sheet=IRON)
    k.place(way_in, 180)
    k.done()


@kit
def TW_CoalHeap():
    k = K("TW_CoalHeap")
    r = k.r
    for s in (-1, 1):
        for j in range(3):
            k.box((s * 0.72 - 0.03, -0.45, 0.24 * j), (s * 0.72 + 0.03, 0.62, 0.24 * j + 0.225), BEAM, 0.01)
        k.pole((s * 0.72, -0.44, 0), (s * 0.72, -0.44, 0.85), 0.045, RUST, 8)
    for j in range(3):
        k.box((-0.75, 0.6, 0.24 * j), (0.75, 0.66, 0.24 * j + 0.225), BEAM, 0.01)
    k.grid(lambda i, j: Vector((-0.69 + 1.38 * i / 10, -0.62 + 1.22 * j / 8, max(0.0, 0.62 * min(1, j / 6) * (1 - 0.25 * abs(i / 5 - 1)) + 0.05 * noise.noise(Vector((i * 0.8, j * 0.8, 2)))))), 10, 8, COAL)
    for i in range(80):
        x, v = r.uniform(-0.66, 0.66), r.uniform(0, 1)
        D.stone(k, (x, -0.66 + 1.22 * v, 0.02 + 0.62 * min(1, v * 8 / 6) * (1 - 0.25 * abs(x / 0.69))), r.uniform(0.05, 0.12), i, COAL)
    k.pole((0.3, -0.5, 0.25), (0.62, -0.62, 1.15), 0.018, WOOD, 7)
    k.done()
