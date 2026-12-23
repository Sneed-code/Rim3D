"""Clan villages, TR_*: cane, woven mat and daub walls on poles, steep thatch with crossed finials, sharpened palisades."""
import math
import random

from mathutils import Vector

from kit import BARK, BONE, CANE, CLAY, CLOTH, LEAF, LOG, MAT, MUD, RED, REED, RUBBER, THATCH, WOOD, K, kit, rx, ry, rz

TOP = 3.0


# ---- walls ----
def battens(k, zs, x0=-0.5, x1=0.5, y=-0.075, rad=0.022):
    for i, z in enumerate(zs):
        k.pole((x0, y, z), (x1, y, z + 0.012 * (-1) ** i), rad, CANE, 7)


def uprights(k, xs, r, y=-0.10, z1=TOP):
    for x in xs:
        k.pole((x, y, 0), (x + r.uniform(-0.015, 0.015), y, z1), 0.05, BARK, 9, 0.012)


def mat_wall(name, shift, upright, skirt):
    k = K(name, shift)
    r = k.r
    k.skin(-0.5, 0.5, 0.0, TOP, 0.035, MAT, 6, 10, 0.02, shift)
    battens(k, (0.62, 1.55, 2.45, 2.93))
    uprights(k, upright, r)
    for x in upright:
        for z in (0.62, 1.55, 2.45):
            k.tie((x, -0.10, z), (0, 0, 1), 0.052)
    if skirt:  # split cane along the foot, where the rain splashes
        for i in range(9):
            x = -0.444 + i * 0.111
            k.pole((x, -0.085, 0), (x, -0.08, 0.5 + r.uniform(-0.06, 0.08)), 0.05, CANE, 6)
    return k


@kit
def TR_WallMat_A():
    mat_wall("TR_WallMat_A", 0, (0.0,), False).done()


@kit
def TR_WallMat_B():
    k = mat_wall("TR_WallMat_B", 1, (-0.18,), True)
    # A newer mat tied over a hole.
    k.skin(-0.02, 0.42, 1.0, 1.75, 0.062, CLOTH, 4, 6, 0.012, 5)
    k.done()


@kit
def TR_WallMat_C():
    k = mat_wall("TR_WallMat_C", 2, (0.2,), True)
    k.pole((-0.45, -0.13, 0.55), (0.2, -0.13, 2.5), 0.03, BARK, 7, 0.02)
    k.done()


def opening(k, x0, x1, z0, z1, frame, bars):
    """A window: a dark hole behind bars, in a frame."""
    k.box((x0, -0.052, z0), (x1, -0.045, z1), RUBBER, 0)
    for a, b in (((x0 - 0.06, z0), (x1 + 0.06, z0)), ((x0 - 0.06, z1), (x1 + 0.06, z1)), ((x0, z0 - 0.05), (x0, z1 + 0.05)), ((x1, z0 - 0.05), (x1, z1 + 0.05))):
        k.pole((a[0], -0.1, a[1]), (b[0], -0.1, b[1]), 0.032, frame, 7)
    n = int((x1 - x0) / 0.1)
    for i in range(1, n):
        x = x0 + (x1 - x0) * i / n
        k.pole((x, -0.085, z0), (x, -0.085, z1), 0.016, bars, 6)


def flap(k, x0, x1, z, long, tilt, sheet):
    """A shutter hung from its top edge and held open by a stick."""
    y = -math.sin(math.radians(tilt)) * long
    low = z - math.cos(math.radians(tilt)) * long
    k.plate([(x0, y - 0.1, low), (x1, y - 0.1, low), (x1, -0.1, z), (x0, -0.1, z)], 0.025, sheet)
    for t in (0.12, 0.88):
        k.pole((x0, -0.1 + y * t - 0.02, z + (low - z) * t), (x1, -0.1 + y * t - 0.02, z + (low - z) * t), 0.018, CANE, 6)
    k.pole((x1 - 0.06, -0.1, low - 0.18), (x1 - 0.06, y - 0.09, low), 0.013, CANE, 6)


@kit
def TR_WallMat_W():
    k = mat_wall("TR_WallMat_W", 3, (-0.46,), True)
    opening(k, -0.32, 0.36, 1.1, 1.95, BARK, CANE)
    flap(k, -0.36, 0.40, 2.05, 0.62, 24, MAT)
    k.done()


def cane_wall(name, shift, gap=None):
    k = K(name, shift)
    r = k.r
    n = 10
    k.box((-0.5, -0.02, 0), (0.5, 0, TOP), REED, 0)
    for i in range(n):
        x = -0.45 + 0.1 * i
        low, high = 0.0, TOP
        parts = [(low, high)]
        if gap and gap[0] < x < gap[1]:
            parts = [(low, gap[2]), (gap[3], high)]
        for a, b in parts:
            k.pole((x + r.uniform(-0.006, 0.006), -0.065, a), (x + r.uniform(-0.008, 0.008), -0.065, b), 0.052, CANE, 7)
            for z in [0.55 + 0.8 * j + r.uniform(-0.2, 0.2) for j in range(4)]:
                if a < z < b:
                    k.disc((x, -0.065, z), (0, 0, 1), 0.057, 0.018, CANE, 6)
    for z in (0.5, 1.5 if not gap else 2.22, 2.7):
        k.pole((-0.5, -0.145, z), (0.5, -0.145, z), 0.032, BARK, 7)
        for x in (-0.35, 0.05, 0.45):
            k.tie((x, -0.145, z), (1, 0, 0), 0.034, 4)
    return k


@kit
def TR_WallBam_A():
    cane_wall("TR_WallBam_A", 0).done()


@kit
def TR_WallBam_B():
    k = cane_wall("TR_WallBam_B", 1)
    k.pole((-0.42, -0.19, 0.0), (0.42, -0.19, 2.72), 0.036, BARK, 7, 0.02)
    k.tie((0.0, -0.19, 1.4), (0.3, 0, 1), 0.04, 4)
    k.done()


@kit
def TR_WallBam_W():
    k = cane_wall("TR_WallBam_W", 2, (-0.33, 0.33, 1.05, 2.0))
    opening(k, -0.35, 0.35, 1.05, 2.0, BARK, CANE)
    flap(k, -0.40, 0.40, 2.12, 0.6, 26, CANE)
    k.done()


@kit
def TR_WallCarved():
    """The hall's: cane below, a carved and painted board above, with a face in it."""
    k = cane_wall("TR_WallCarved", 3)
    k.box((-0.48, -0.20, 0.95), (0.48, -0.15, 2.45), LOG, 0.02)
    for x in (-0.46, 0.46):
        k.box((x - 0.05, -0.235, 0.9), (x + 0.05, -0.15, 2.5), CLAY, 0.015)
    face(k, (0, -0.205, 1.62), 0.62)
    for s in (-1, 1):  # scrolls to both sides
        for i in range(5):
            k.disc((s * 0.33, -0.21, 1.15 + i * 0.24), (0, 1, 0), 0.075, 0.03, CLAY if i % 2 else BONE, 14)
            k.disc((s * 0.33, -0.23, 1.15 + i * 0.24), (0, 1, 0), 0.036, 0.03, RED, 10)
    k.done()


def face(k, at, h):
    """A long carved mask."""
    x, y, z = at
    k.lump((x, y, z), (h * 0.30, 0.055, h * 0.62), LOG, 0.08, 2)
    k.lump((x, y - 0.045, z - h * 0.03), (h * 0.045, 0.045, h * 0.24), LOG, 0.05, 3)
    for s in (-1, 1):
        k.disc((x + s * h * 0.14, y - 0.045, z + h * 0.15), (s * 0.25, -1, 0), h * 0.085, 0.02, BONE, 14)
        k.disc((x + s * h * 0.14, y - 0.058, z + h * 0.15), (s * 0.25, -1, 0), h * 0.036, 0.014, RUBBER, 10)
        k.box((x + s * h * 0.14 - h * 0.1, y - 0.075, z + h * 0.25), (x + s * h * 0.14 + h * 0.1, y - 0.03, z + h * 0.30), RED, 0.008, ry(s * 14))
    k.box((x - h * 0.13, y - 0.055, z - h * 0.40), (x + h * 0.13, y - 0.02, z - h * 0.31), BONE, 0.01)
    for i in range(5):
        k.box((x - h * 0.12 + i * h * 0.052, y - 0.06, z - h * 0.40), (x - h * 0.115 + i * h * 0.052, y - 0.02, z - h * 0.31), RUBBER, 0)


def mud_wall(name, shift, bare=False):
    k = K(name, shift)
    r = k.r
    k.skin(-0.5, 0.5, 0.0, TOP, 0.05, MUD, 10, 26, 0.035, shift + 3)
    k.skin(-0.5, 0.5, 0.0, 0.42, 0.085, CLAY, 8, 3, 0.02, shift + 9)  # a foot of pressed clay against the rain
    for x in (-0.31, 0.27):
        k.pole((x, -0.05, 0.4), (x + r.uniform(-0.03, 0.03), -0.055, TOP), 0.045, BARK, 8, 0.02)
    for z in (2.86,):
        k.pole((-0.5, -0.11, z), (0.5, -0.11, z), 0.045, BARK, 8)
    if bare:  # the daub has come off the sticks here
        k.box((-0.2, -0.075, 1.25), (0.18, -0.07, 1.85), RUBBER, 0)
        for i in range(6):
            z = 1.29 + i * 0.1
            k.pole((-0.24, -0.085, z), (0.22, -0.085, z + r.uniform(-0.02, 0.02)), 0.017, BARK, 6)
        for i in range(12):
            t = i / 12 * 6.283
            k.lump((-0.01 + math.cos(t) * 0.24, -0.075, 1.55 + math.sin(t) * 0.35), (0.075, 0.03, 0.085), MUD, 0.4, i, 1)
    return k


@kit
def TR_WallMud_A():
    k = mud_wall("TR_WallMud_A", 0)
    # A band of hand-pressed diamonds in white clay.
    for i in range(5):
        x = -0.4 + 0.2 * i
        k.plate([(x, -0.105, 2.02), (x + 0.075, -0.105, 2.14), (x, -0.105, 2.26), (x - 0.075, -0.105, 2.14)], 0.02, BONE if i % 2 else CLAY)
    k.done()


@kit
def TR_WallMud_B():
    mud_wall("TR_WallMud_B", 1, True).done()


@kit
def TR_WallMud_W():
    k = mud_wall("TR_WallMud_W", 2)
    k.box((-0.27, -0.112, 1.2), (0.27, -0.104, 1.85), RUBBER, 0)
    for a in range(18):
        t = a / 18 * 6.283
        k.lump((math.cos(t) * 0.33, -0.09, 1.52 + math.sin(t) * 0.4), (0.075, 0.045, 0.075), MUD, 0.3, a, 1)
    for x in (-0.15, 0.0, 0.15):
        k.pole((x, -0.12, 1.15), (x, -0.12, 1.9), 0.022, BARK, 7)
    k.done()


# ---- corners: the post and the bit of wall to each side ----
def corner(name, shift, wall, post):
    k = K(name, shift)
    for way in (0, 1):
        def p(a, d, z):  # `a` along the wall from the corner, `d` out from its face
            return (a, -0.125 - d, z) if way == 0 else (-0.125 - d, a, z)
        if wall == "cane":
            for i in range(7):
                a = -0.08 + 0.095 * i
                k.pole(p(a, 0.06, 0), p(a, 0.06, TOP), 0.052, CANE, 8)
            for z in (0.5, 1.5, 2.7):
                k.pole(p(-0.1, 0.13, z), p(0.5, 0.13, z), 0.032, BARK, 7)
        else:
            a, b = p(-0.13, 0.09, 0), p(0.5, 0.0, TOP)
            k.box([min(u, v) for u, v in zip(a, b)], [max(u, v) for u, v in zip(a, b)], MUD, 0.05)
            k.pole(p(-0.1, 0.1, 2.86), p(0.5, 0.1, 2.86), 0.045, BARK, 8)
    x = y = -0.24
    if post == "carved":
        k.pole((x, y, 0), (x, y, TOP), 0.105, LOG, 12)
        for i in range(9):
            k.disc((x, y, 0.35 + i * 0.3), (0, 0, 1), 0.128, 0.07, (CLAY, BONE, RED)[i % 3], 12)
    else:
        k.pole((x, y, 0), (x + 0.02, y, TOP + 0.05), 0.085, BARK, 11, 0.015)
        for z in (0.5, 1.5, 2.7):
            k.tie((x, y, z), (0, 0, 1), 0.09, 6)
    k.done()


@kit
def TR_Corner_A():
    corner("TR_Corner_A", 0, "cane", "plain")


@kit
def TR_Corner_B():
    corner("TR_Corner_B", 1, "mud", "plain")


@kit
def TR_Corner_C():
    corner("TR_Corner_C", 2, "cane", "carved")


# ---- doors ----
@kit
def TR_Door_A():
    k = K("TR_Door_A")
    for s in (-1, 1):
        k.pole((s * 0.47, -0.1, 0), (s * 0.47, -0.1, TOP), 0.06, BARK, 9, 0.01)
        k.tie((s * 0.47, -0.1, 2.3), (0, 0, 1), 0.062, 6)
    k.pole((-0.56, -0.17, 2.3), (0.56, -0.17, 2.3), 0.05, BARK, 9, 0.01)
    k.skin(-0.44, 0.44, 2.33, TOP, 0.05, MAT, 4, 3, 0.02, 4)
    for i in range(15):  # a fringe of split palm over the door
        x = -0.45 + i * 0.064
        k.blade((x, -0.19, 2.29), (k.r.uniform(-0.1, 0.1), -0.05, -1), k.r.uniform(0.2, 0.34), 0.045, REED, 0.0, 2)
    k.done()


@kit
def TR_Door_B():
    k = K("TR_Door_B")
    for s in (-1, 1):
        k.box((s * 0.48 - 0.1, -0.24, 0), (s * 0.48 + 0.1, -0.02, 2.55), LOG, 0.02)
        for i in range(8):
            k.disc((s * 0.48, -0.245, 0.35 + i * 0.27), (0, 1, 0), 0.07, 0.03, (CLAY, BONE)[i % 2], 12)
            k.disc((s * 0.48, -0.26, 0.35 + i * 0.27), (0, 1, 0), 0.03, 0.03, RED, 8)
    k.box((-0.62, -0.30, 2.32), (0.62, -0.02, 2.62), LOG, 0.03)
    k.skin(-0.5, 0.5, 2.6, TOP, 0.05, MAT, 4, 3, 0.02, 4)
    k.skull((0, -0.33, 2.44), 1.35)
    for s in (-1, 1):  # horns out to both sides
        pts = [(s * (0.08 + 0.42 * t), -0.33, 2.62 + 0.36 * t * t) for t in (0, 0.25, 0.5, 0.75, 1)]
        k.tube(pts, 0.035, BONE, 8, True)
        k.cloth(s * 0.62 - 0.12, s * 0.62 + 0.12, 1.5, 2.5, -0.27, RED, 0.03, 1, 0.12, 3 + s, 4, 6)
    k.done()


# ---- on the walls and at their feet ----
@kit
def TR_Hang_Baskets():
    k = K("TR_Hang_Baskets")
    k.pole((-0.42, -0.2, 2.42), (0.42, -0.2, 2.4), 0.022, CANE, 7)
    for x, z, s in ((-0.26, 2.12, 1.0), (0.05, 2.0, 1.25), (0.32, 2.16, 0.85)):
        basket(k, (x, -0.22, z - 0.13 * s), 0.13 * s, 0.24 * s)
        k.pole((x, -0.2, 2.42), (x, -0.22, z + 0.1 * s), 0.006, CLOTH, 5)
    k.done()


def basket(k, at, rad, high, seg=14):
    k.turned(at, [(rad * 0.72, 0), (rad * 0.95, high * 0.3), (rad, high * 0.65), (rad * 0.88, high), (rad * 0.8, high), (rad * 0.8, high * 0.86)], MAT, seg)
    ring = [Vector(at) + Vector((math.cos(t) * rad * 0.9, math.sin(t) * rad * 0.9, high)) for t in [2 * math.pi * i / seg for i in range(seg + 1)]]
    k.tube(ring, rad * 0.075, CANE, 6)


@kit
def TR_Hang_Gourds():
    k = K("TR_Hang_Gourds")
    k.pole((-0.4, -0.18, 2.4), (0.4, -0.18, 2.42), 0.02, CANE, 7)
    for i in range(6):
        x = -0.33 + i * 0.13
        z = 2.1 + k.r.uniform(-0.1, 0.12)
        s = k.r.uniform(0.75, 1.1)
        k.pole((x, -0.18, 2.41), (x, -0.19, z), 0.005, CLOTH, 5)
        k.turned((x, -0.19, z - 0.24 * s), [(0.02 * s, 0), (0.07 * s, 0.04 * s), (0.075 * s, 0.09 * s), (0.035 * s, 0.15 * s), (0.03 * s, 0.19 * s), (0.012 * s, 0.25 * s)], CLAY if i % 3 else BONE, 10)
    k.done()


@kit
def TR_Hang_Fish():
    k = K("TR_Hang_Fish")
    for z in (2.62, 2.2):
        k.pole((-0.45, -0.2, z), (0.45, -0.2, z), 0.018, CANE, 6)
        for i in range(8):
            x = -0.4 + i * 0.115
            long = k.r.uniform(0.2, 0.3)
            k.lump((x, -0.215, z - long * 0.55), (0.03, 0.013, long / 2), GREYFISH, 0.15, i, 1)
            k.plate([(x - 0.03, -0.215, z - long * 1.12), (x + 0.03, -0.215, z - long * 1.12), (x + 0.006, -0.215, z - long * 0.95), (x - 0.006, -0.215, z - long * 0.95)], 0.006, GREYFISH)
    k.done()


GREYFISH = "TN_Zinc"


def jar(k, at, s, sheet=CLAY):
    k.turned(at, [(0.09 * s, 0), (0.17 * s, 0.1 * s), (0.2 * s, 0.22 * s), (0.17 * s, 0.34 * s), (0.09 * s, 0.42 * s), (0.085 * s, 0.46 * s), (0.115 * s, 0.5 * s), (0.10 * s, 0.505 * s), (0.07 * s, 0.45 * s)], sheet, 16)


@kit
def TR_Foot_Jars():
    k = K("TR_Foot_Jars")
    jar(k, (-0.2, -0.2, 0), 0.82)
    jar(k, (0.16, -0.17, 0), 0.62, MUD)
    k.turned((0.36, -0.2, 0), [(0.06, 0), (0.1, 0.05), (0.11, 0.09), (0.09, 0.085)], CLAY, 12)
    k.done()


@kit
def TR_Foot_Wood():
    k = K("TR_Foot_Wood")
    for row in range(4):
        for i in range(7 - row % 2):
            x = -0.42 + i * 0.13 + (row % 2) * 0.065
            k.pole((x, -0.34 + k.r.uniform(0, 0.03), 0.06 + row * 0.108), (x, -0.04, 0.06 + row * 0.108), 0.058, BARK, 7)
    k.done()


@kit
def TR_Foot_Fern():
    k = K("TR_Foot_Fern")
    k.fern((0.0, -0.02, 0), 11, 0.42, 0.075, 1.3, 3, True)
    k.fern((0.3, -0.02, 0), 6, 0.26, 0.05, 1.4, 5, True)
    k.done()


# ---- thatch ----
def thatch(k, u0, u1, v0, v1, rise, clip=None, swap=False, courses=3, fringe=0.0, sheet=THATCH, seed=0):
    """Thatch over u (along the eave) and v (up the slope), in courses that overlap like feathers. `clip(u, v)` says where
    it stops: the highest v at that u. `swap` lays it on the slope to the left instead (u and v change places)."""
    r = random.Random(f"{k.name}{seed}{swap}")
    n = max(1, round((u1 - u0) / 0.1))
    step = (v1 - v0) / courses

    def at(u, v, up):
        x, y = (u, v) if not swap else (v, u)
        return Vector((x - 0.5, y, v * rise + up))
    top, front = [], []
    for c in range(courses):
        a, b = v0 + c * step, v0 + (c + 1) * step + step * 0.35
        for i in range(n):
            p, q = u0 + (u1 - u0) * i / n, u0 + (u1 - u0) * (i + 1) / n
            low = a - r.uniform(0.0, 0.07) - (fringe * r.uniform(0.4, 1) if c == 0 else 0)
            ends = [min(b, clip(u)) if clip else b for u in (p, q)]
            if max(ends) <= low + 0.02:
                continue
            lift = 0.085 + r.uniform(-0.02, 0.025)
            high = 0.035
            ends = [max(e, low + 0.01) for e in ends]
            corners = [at(p, low, lift), at(q, low, lift + r.uniform(-0.01, 0.01)), at(q, ends[1], high), at(p, ends[0], high)]
            under = [at(p, low + 0.03, 0.0), at(q, low + 0.03, 0.0)]
            quads = [corners, [under[0], under[1], corners[1], corners[0]], [at(p, ends[0], 0.0), under[0], corners[0], corners[3]], [under[1], at(q, ends[1], 0.0), corners[2], corners[1]]]
            for j, face in enumerate(quads):
                f = k.bm.faces.new([k.bm.verts.new(x) for x in (face if not swap else face[::-1])])
                (top if j == 0 else front).append(f)
    # The straw runs down the slope whichever way that is.
    s = k.slot(sheet)
    size = 2.0
    for f in top + front:
        f.material_index = s
        for l in f.loops:
            c = l.vert.co
            u, v = (c.x, c.y) if not swap else (c.y, c.x)
            l[k.uv].uv = (u / size + k.shift[0], v * math.hypot(1, rise) / size + k.shift[1])


RISE = 1.0


def rafters(k, x, y0, y1, rise=RISE, rad=0.045):
    k.pole((x, y0, y0 * rise - 0.09), (x, y1, y1 * rise - 0.09), rad, BARK, 7)


@kit
def TR_Slope():
    k = K("TR_Slope")
    thatch(k, 0, 1, 0, 1, RISE)
    k.done()


@kit
def TR_Slope_B():
    k = K("TR_Slope_B", 1)
    thatch(k, 0, 1, 0, 1, RISE, seed=2)
    k.pole((-0.5, 0.42, 0.42 + 0.13), (0.5, 0.42, 0.42 + 0.13), 0.022, CANE, 6)
    for x in (-0.3, 0.2):
        k.tie((x, 0.42, 0.55), (1, 0, 0), 0.024, 3)
    k.done()


@kit
def TR_Eave():
    k = K("TR_Eave")
    thatch(k, 0, 1, -0.6, 0.15, RISE, courses=2, fringe=0.12)
    thatch(k, 0, 1, -0.55, 0.0, RISE * 0.98, courses=1, fringe=0.05, sheet=REED, seed=4)
    for x in (-0.25, 0.25):
        rafters(k, x, -0.52, 0.3)
    k.pole((-0.5, -0.44, -0.57), (0.5, -0.44, -0.57), 0.03, CANE, 7)
    k.done()


@kit
def TR_Hip():
    k = K("TR_Hip")
    thatch(k, 0, 1, 0, 1, RISE, clip=lambda u: u)
    thatch(k, 0, 1, 0, 1, RISE, clip=lambda u: u, swap=True)
    hip_roll(k, 0, 1)
    k.done()


def hip_roll(k, a, b):
    k.tube([(a - 0.5 + (b - a) * t, a + (b - a) * t, (a + (b - a) * t) * RISE + 0.06) for t in (0, 0.33, 0.67, 1)], 0.085, REED, 8, True)
    for t in (0.25, 0.75):
        c = a + (b - a) * t
        k.tie((c - 0.5, c, c * RISE + 0.06), (1, 1, RISE), 0.087, 3)


@kit
def TR_EaveHip():
    # Its origin is the building's corner itself, not half a metre along.
    k = K("TR_EaveHip")
    for swap in (False, True):
        thatch(k, -0.6, 0, -0.6, 0.0, RISE, clip=lambda u: u, swap=swap, courses=2, fringe=0.12)
        thatch(k, 0, 0.0001, -0.6, 0, RISE, swap=swap, courses=1)
    hip_roll(k, -0.66, 0)
    for v in k.bm.verts:
        v.co.x += 0.5
    k.done()


def verge(name, v0, v1, courses, fringe):
    """The thatch past the gable, and the board that ends it. Written left and right."""
    k = K(name + "_L")
    thatch(k, 0.1, 0.5, v0, v1, RISE, courses=courses, fringe=fringe)
    k.box((-0.41, v0, -0.16), (-0.35, v0 + 0.001, 0.12), LOG, 0)
    k.plate([(-0.38, v0, v0 * RISE - 0.15), (-0.38, v1, v1 * RISE - 0.15), (-0.38, v1, v1 * RISE + 0.13), (-0.38, v0, v0 * RISE + 0.13)], 0.05, LOG)
    k.pole((-0.34, v0, v0 * RISE + 0.14), (-0.34, v1, v1 * RISE + 0.14), 0.035, CANE, 7)
    if v0 >= 0:
        k.pole((-0.42, 0.5, 0.38), (0.0, 0.5, 0.38), 0.045, BARK, 8)
        k.disc((-0.415, 0.5, 0.5), (1, 0, 0), 0.09, 0.03, BONE, 12)
        k.disc((-0.43, 0.5, 0.5), (1, 0, 0), 0.04, 0.03, RED, 10)
    k.done(name + "_R")


@kit
def TR_Verge():
    verge("TR_Verge", 0.0, 1.0, 3, 0.0)


@kit
def TR_EaveVerge():
    verge("TR_EaveVerge", -0.6, 0.0, 2, 0.12)


@kit
def TR_Tri():
    k = K("TR_Tri_L")
    k.plate([(-0.5, -0.02, 0), (0.5, -0.02, 0), (0.5, -0.02, RISE)], 0.04, MAT)
    k.pole((-0.5, -0.06, -0.02), (0.5, -0.06, RISE - 0.02), 0.03, CANE, 6)
    k.done("TR_Tri_R")


@kit
def TR_Fill():
    k = K("TR_Fill")
    k.box((-0.5, -0.04, 0), (0.5, 0, 1), MAT, 0)
    k.pole((0, -0.07, 0), (0, -0.07, 1), 0.035, BARK, 7)
    k.pole((-0.5, -0.06, 0.02), (0.5, -0.06, 0.02), 0.026, CANE, 6)
    k.done()


@kit
def TR_Ridge():
    k = K("TR_Ridge")
    for s in (-1, 1):  # a saddle of reeds over both slopes
        r = random.Random(s)
        for i in range(10):
            p, q = -0.5 + i * 0.1, -0.4 + i * 0.1
            d = 0.36 + r.uniform(-0.05, 0.07)
            up = 0.15 + r.uniform(-0.01, 0.02)
            a = [(p, s * d, -d * RISE + up), (q, s * d, -d * RISE + up), (q, 0, 0.2), (p, 0, 0.2)]
            b = [(p, s * (d - 0.02), -d * RISE + 0.03), (q, s * (d - 0.02), -d * RISE + 0.03), (q, s * d, -d * RISE + up), (p, s * d, -d * RISE + up)]
            for face in (a, b):
                k.poly([Vector(x) for x in (face if s < 0 else face[::-1])], REED)
        k.pole((-0.5, s * 0.22, -0.02), (0.5, s * 0.22, -0.02), 0.026, CANE, 7)
    k.tube([(-0.5 + 0.25 * i, 0, 0.2) for i in range(5)], 0.085, REED, 9, True)
    for x in (-0.25, 0.25):
        k.tie((x, 0, 0.2), (1, 0, 0), 0.088, 4)
        for s in (-1, 1):  # pegs crossed over the ridge
            k.pole((x + 0.03 * s, s * 0.3, -0.12), (x + 0.03 * s, -s * 0.16, 0.42), 0.02, BARK, 6)
    k.done()


@kit
def TR_Finial():
    """Crossed boards and a bird at the ridge's end, looking out to -Y."""
    k = K("TR_Finial")
    for s in (-1, 1):
        k.pole((s * 0.42, 0.02 * s, -0.38), (-s * 0.34, 0.02 * s, 0.78), 0.04, LOG, 8, 0.02, 0.6)
    k.tie((0, 0, 0.2), (0, 1, 0), 0.075, 5)
    k.tube([(0, 0.3 - 0.75 * t, 0.2 + 0.42 * t * t) for t in (0, 0.25, 0.5, 0.75, 1)], 0.065, LOG, 9, True)
    k.lump((0, -0.5, 0.72), (0.07, 0.11, 0.08), CLAY, 0.08)
    k.pole((0, -0.56, 0.72), (0, -0.82, 0.64), 0.035, BONE, 8, 0, 0.3)
    k.done()


# ---- the palisade ----
def stake(k, x, y, rad, high, r):
    k.pole((x, y, 0), (x + r.uniform(-0.02, 0.02), y, high), rad, LOG, 9, r.uniform(-0.02, 0.02))
    k.pole((x, y, high - 0.02), (x + r.uniform(-0.02, 0.02), y, high + rad * 2.3), rad * 0.99, CANE, 9, 0, 0.08)


def palisade(name, shift, extra=None):
    k = K(name, shift)
    r = k.r
    for i, x in enumerate((-0.335, 0.0, 0.335)):
        stake(k, x + r.uniform(-0.015, 0.015), r.uniform(-0.02, 0.02), r.uniform(0.165, 0.185), 3.0 + r.uniform(-0.05, 0.42), r)
    for s in (-1, 1):
        for z in (0.95, 2.25):
            k.pole((-0.5, s * 0.215, z), (0.5, s * 0.215, z), 0.05, BARK, 8, 0.01)
            k.tie((0.167, s * 0.215, z), (1, 0, 0), 0.052, 6)
    if extra:
        extra(k)
    k.done()


@kit
def TR_Palisade_A():
    palisade("TR_Palisade_A", 0)


@kit
def TR_Palisade_B():
    palisade("TR_Palisade_B", 1, lambda k: k.pole((0.1, -0.3, 0), (0.42, -0.24, 2.3), 0.055, BARK, 8, 0.02))


@kit
def TR_Palisade_C():
    def spikes(k):
        for x in (-0.25, 0.25):
            k.pole((x, -0.05, 0.5), (x, -0.48, 1.35), 0.05, LOG, 8, 0, 0.12)
    palisade("TR_Palisade_C", 2, spikes)


@kit
def TR_Palisade_Corner():
    k = K("TR_Palisade_Corner")
    r = k.r
    stake(k, 0, 0, 0.24, 3.6, r)
    stake(k, 0.36, 0, 0.16, 3.2, r)
    stake(k, 0, 0.36, 0.16, 3.1, r)
    for z in (0.95, 2.25):
        k.tie((0, 0, z), (0, 0, 1), 0.245, 9)
    k.skull((0, -0.02, 4.1), 1.2, rz(-45))
    k.done()


@kit
def TR_Gate():
    """Over the five metres of the gate: two posts with faces, a beam, skulls and cloth, the leaves standing open."""
    k = K("TR_Gate")
    r = k.r
    for s in (-1, 1):
        x = s * 2.78
        k.pole((x, -0.02, 0), (x, -0.02, 4.9), 0.2, LOG, 12, 0.03, 0.85)
        face(k, (x, -0.22, 2.0), 0.9)
        face(k, (x, -0.21, 3.1), 0.6)
        for i, z in enumerate((0.7, 2.75, 3.6, 4.3)):
            k.disc((x, -0.02, z), (0, 0, 1), 0.225, 0.09, (CLAY, BONE, RED, BONE)[i], 14)
        k.skull((x, -0.02, 4.88), 1.7, rz(s * -14))
        # A leaf of the gate, folded back inside.
        for i in range(6):
            y = 0.35 + i * 0.36
            k.pole((s * 2.66, y, 0.08), (s * 2.66, y, 2.9 + r.uniform(-0.1, 0.25)), 0.09, LOG, 8, 0.01)
        for z in (0.6, 2.2):
            k.pole((s * 2.55, 0.2, z), (s * 2.55, 2.3, z), 0.055, BARK, 8)
    k.pole((-3.5, -0.1, 3.95), (3.5, -0.1, 4.0), 0.13, LOG, 11, 0.06)
    k.pole((-3.1, 0.06, 3.5), (3.1, 0.06, 3.48), 0.085, BARK, 9, -0.05)
    for s in (-1, 1):
        k.tie((s * 2.78, -0.1, 3.97), (1, 0, 0), 0.14, 9)
    for i in range(5):
        x = -1.9 + i * 0.95
        k.cloth(x - 0.24, x + 0.24, 2.75 + abs(i - 2) * -0.12 + 0.25, 3.9, -0.24, (RED, CLOTH)[i % 2], 0.05, 1.5, 0.15, i, 8, 8)
    for i in range(6):
        k.skull((-2.35 + i * 0.94, -0.12, 4.1 + 0.03 * (i % 2)), 1.0, rz(r.uniform(-20, 20)))
    k.done()
