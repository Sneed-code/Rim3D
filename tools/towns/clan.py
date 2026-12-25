"""Clan villages, TR_*: cane, woven mat and daub walls on poles, steep thatch with crossed finials, sharpened palisades."""
import math
import random

from mathutils import Vector

import detail as D
from kit import BARK, BONE, CANE, CLAY, CLOTH, FADED, HIDE, LEAF, LOG, MAT, MUD, RED, REED, ROPE, RUBBER, STONE, THATCH, K, kit, rx, ry, rz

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
    k = mat_wall("TR_WallMat_A", 0, (0.0,), False)
    foot(k)
    k.done()


@kit
def TR_WallMat_D():
    """Mended with hide and palm leaf."""
    k = mat_wall("TR_WallMat_D", 5, (-0.3, 0.34), True)
    k.skin(-0.24, 0.26, 1.7, 2.35, 0.06, HIDE, 5, 6, 0.012, 7)
    for x in (-0.2, 0.0, 0.2):
        for z in (1.72, 2.33):
            k.tube([(x - 0.02, -0.075, z - 0.03), (x + 0.02, -0.08, z + 0.03)], 0.005, ROPE, 4)
    for i in range(16):
        k.blade((-0.24 + i * 0.033, -0.075, 1.35 + k.r.uniform(-0.05, 0.05)), (k.r.uniform(-0.15, 0.15), -0.12, -1), k.r.uniform(0.3, 0.55), 0.04, REED, 0.0, 3)
    k.pole((-0.28, -0.1, 1.37), (0.3, -0.1, 1.36), 0.015, CANE, 6)
    foot(k)
    k.done()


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
    k = cane_wall("TR_WallBam_A", 0)
    foot(k)
    k.done()


@kit
def TR_WallBam_C():
    """A panel of split cane woven in a chevron, let into the wall."""
    k = cane_wall("TR_WallBam_C", 4, (-0.36, 0.36, 0.62, 2.2))
    k.box((-0.36, -0.03, 0.6), (0.36, -0.015, 2.2), RUBBER, 0)
    for i in range(20):
        for s in (-1, 1):
            z = 0.55 + i * 0.08
            a, b = Vector((0, -0.055, z + 0.16)), Vector((s * 0.36, -0.055, z - 0.1))
            if z - 0.1 > 0.55 and z + 0.16 < 2.24:
                k.plate([a + Vector((0, 0, -0.03)), b + Vector((0, 0, -0.03)), b + Vector((0, 0, 0.03)), a + Vector((0, 0, 0.03))][::s], 0.012, (CANE, MAT, CLAY)[i % 3])
    for x in (-0.37, 0.0, 0.37):
        k.pole((x, -0.085, 0.55), (x, -0.085, 2.25), 0.024, BARK, 7)
    foot(k)
    k.done()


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
    D.mask(k, (0, -0.2, 1.66), 0.5, 1.3, 0.12, 8)
    for s in (-1, 1):  # scrolls to both sides
        for i in range(5):
            k.disc((s * 0.33, -0.21, 1.15 + i * 0.24), (0, 1, 0), 0.075, 0.03, CLAY if i % 2 else BONE, 14)
            k.disc((s * 0.33, -0.23, 1.15 + i * 0.24), (0, 1, 0), 0.036, 0.03, RED, 10)
    k.done()


def foot(k):
    """What the rain has washed up against the wall: stones, weeds, fallen leaf."""
    r = k.r
    for i in range(5):
        D.stone(k, (r.uniform(-0.46, 0.46), -0.17 - r.uniform(0, 0.08), 0.01), r.uniform(0.025, 0.075), i + r.randrange(99))
    for i in range(2):
        D.tuft(k, (r.uniform(-0.45, 0.45), -0.2, 0), 9, r.uniform(0.14, 0.3), r.randrange(99))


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
    k = mud_wall("TR_WallMud_B", 1, True)
    foot(k)
    k.done()


@kit
def TR_WallMud_C():
    """Hands and animals in white and red clay, half washed off."""
    k = mud_wall("TR_WallMud_C", 4)
    r = k.r
    for i in range(9):
        x, z, s = r.uniform(-0.4, 0.4), r.uniform(0.8, 2.3), r.uniform(0.8, 1.1)
        what = (BONE, CLAY)[i % 2]
        k.lump((x, -0.088, z), (0.035 * s, 0.012, 0.045 * s), what, 0.2, i, 1)
        for f in range(5):
            t = math.radians(50 + f * 20) if f else math.radians(10)
            k.tube([(x, -0.092, z), (x + math.cos(t) * 0.085 * s, -0.09, z + math.sin(t) * 0.09 * s)], 0.009, what, 5, True)
    for i in range(24):
        t = i * 0.6
        k.lump((0.02 + math.cos(t) * (0.02 + 0.007 * i), -0.09, 1.55 + math.sin(t) * (0.02 + 0.007 * i)), (0.014, 0.01, 0.014), CLAY, 0, 0, 1)
    foot(k)
    k.done()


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
        D.carved(k, x, y, 0, TOP, 0.115, 71)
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
    for s in (-1, 1):
        k.skull((s * 0.4, -0.23, 2.33), 0.8, rz(s * -15))
        D.rope(k, (s * 0.5, -0.18, 2.3), (s * 0.52, -0.2, 1.85), 0, 0.006)
        for j in range(4):
            k.lump((s * 0.515, -0.195, 2.15 - 0.09 * j), (0.02, 0.02, 0.026), (BONE, CLAY)[j % 2], 0.1, j, 1)
    k.box((-0.44, -0.34, 0), (0.44, -0.04, 0.05), STONE, 0.02)
    k.done()


@kit
def TR_Door_B():
    k = K("TR_Door_B")
    for s in (-1, 1):
        k.box((s * 0.48 - 0.1, -0.24, 0), (s * 0.48 + 0.1, -0.02, 2.55), LOG, 0.02)
        D.carved(k, s * 0.48, -0.235, 0.0, 2.36, 0.085, 60 + s, seg=30)
    k.box((-0.62, -0.30, 2.32), (0.62, -0.02, 2.62), LOG, 0.03)
    for i in range(9):  # cut all along
        D.arc(k, (-0.52 + 0.13 * i, 2.47), 0.05, 0, 360, 0.022, 0.30, 0.318, (CLAY, BONE)[i % 2], 16)
    k.skin(-0.5, 0.5, 2.6, TOP, 0.05, MAT, 4, 3, 0.02, 4)
    k.skull((0, -0.33, 2.44), 1.35)
    for s in (-1, 1):  # horns out to both sides
        pts = [(s * (0.08 + 0.42 * t), -0.33, 2.62 + 0.36 * t * t) for t in (0, 0.25, 0.5, 0.75, 1)]
        k.tube(pts, 0.035, BONE, 8, True)
        D.rag(k, s * 0.66 - 0.1, s * 0.66 + 0.1, 1.2, 2.5, -0.29, (RED, FADED)[s > 0], 3 + s, 3, 0.05, 2)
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
    k.box((-0.415, v0 - 0.012, v0 * RISE - 0.17), (-0.345, v0 + 0.02, v0 * RISE + 0.14), LOG, 0.004)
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
def stake(k, x, y, rad, high, r, broken=False):
    """A trunk set on end: never straight, its point cut with an axe, facet by facet, and grey since."""
    seg, n = 12, 9
    lean, bend, turn = r.uniform(-0.05, 0.05), r.uniform(-0.03, 0.03), r.uniform(0, 6.28)
    knots = [(r.uniform(0.3, high - 0.4), r.uniform(0, 6.28)) for _ in range(3)]
    cuts = [(r.uniform(0, 6.28), r.uniform(0.75, 1.15)) for _ in range(6)]
    tip = rad * r.uniform(2.0, 3.2)

    def at(i, j):
        t = 6.28318 * i / seg
        z = high * j / n if j <= n else high + tip * (j - n) / 4
        w = rad * (1.05 - 0.10 * min(1, z / high)) * (1 + 0.05 * math.sin(3 * t + turn) + 0.04 * math.sin(5 * t + z * 2))
        for kz, kt in knots:
            w += 0.022 * math.exp(-((z - kz) / 0.05) ** 2 - (math.sin((t - kt) / 2) / 0.22) ** 2)
        if j > n:
            f = (z - high) / tip
            if broken:
                w *= 0.98
                z = high + tip * 0.55 * abs(math.sin(i * 2.3 + turn)) * f
            else:
                w *= max(0.03, 1 - f * min(1.0, 0.86 + 0.14 * max(math.cos(t - c) * d for c, d in cuts)))
        s = min(1.0, z / high)
        return Vector((x + lean * s + bend * math.sin(math.pi * s) + math.cos(t) * w, y + 0.4 * lean * s + math.sin(t) * w, z))
    k.grid(at, seg, n + 4, lambda i, j: BARK if (i * 7 + int(x * 50)) % 12 < 2 and j < n else LOG, True)


def cross(k, x, y, z, rad):
    """A lashing: rope wound both ways round the rail and the trunk, its end tucked in and out again."""
    for s in (-1, 1):
        for i in range(3):
            o = 0.018 * (i - 1)
            pts = [(x + s * (0.10 * math.sin(t)) + o, y + (-1 if y < 0 else 1) * (rad + 0.008) * math.cos(t), z + 0.075 * math.sin(t)) for t in (-1.35, -0.8, -0.3, 0.3, 0.8, 1.35)]
            k.tube(pts, 0.0095, ROPE, 5)
    r = k.r
    b = Vector((x + 0.05, y + (-1 if y < 0 else 1) * rad, z - 0.05))
    k.tube([b, b + Vector((0.02, 0, -0.08)), b + Vector((r.uniform(-0.03, 0.03), 0, -0.2))], 0.007, ROPE, 5, True)


def palisade(name, shift, extra=None, xs=(-0.36, -0.12, 0.12, 0.36), short=()):
    k = K(name, shift)
    r = k.r
    for i, x in enumerate(xs):
        stake(k, x + r.uniform(-0.02, 0.02), r.uniform(-0.035, 0.035), r.uniform(0.115, 0.145), (2.0 if i in short else 2.95) + r.uniform(-0.18, 0.45), r, i in short)
    for s in (-1, 1):
        for z in (0.95, 2.25):
            k.pole((-0.52, s * 0.18, z), (0.52, s * 0.18, z), 0.045, BARK, 9, 0.008)
            for x in xs[::2] if s > 0 else xs[1::2]:
                cross(k, x, s * 0.18, z, 0.045)
    for i in range(6):  # earth and stones rammed at its foot
        D.stone(k, (r.uniform(-0.5, 0.5), -0.2 - r.uniform(0, 0.12), 0.02), r.uniform(0.04, 0.12), i + shift * 9)
    for i in range(3):
        D.tuft(k, (r.uniform(-0.5, 0.5), -0.27, 0), 11, r.uniform(0.18, 0.4), i + shift * 5)
    if extra:
        extra(k)
    k.done()


@kit
def TR_Palisade_A():
    palisade("TR_Palisade_A", 0)


@kit
def TR_Palisade_B():
    def prop(k):
        k.pole((0.1, -0.36, 0), (0.36, -0.2, 2.3), 0.055, BARK, 9, 0.02)
        k.tie((0.35, -0.2, 2.2), (0.12, 0.08, 1), 0.06, 5)
        D.shield(k, (-0.24, -0.25, 1.55), 1.05, 7, ry(4))
    palisade("TR_Palisade_B", 1, prop)


@kit
def TR_Palisade_C():
    def spikes(k):
        for x, h in ((-0.3, 1.25), (0.0, 1.45), (0.3, 1.2)):
            k.pole((x, -0.05, 0.45), (x + 0.03, -0.62, h), 0.045, LOG, 8, 0.01, 0.12)
            k.tie((x, -0.2, 0.7), (0, -1, 0.9), 0.05, 4)
    palisade("TR_Palisade_C", 2, spikes)


@kit
def TR_Palisade_D():
    """One broke in the last raid. The gap is laced shut with cane."""
    def lace(k):
        for i in range(7):
            k.pole((-0.32 + 0.09 * i, -0.13, 1.7), (-0.35 + 0.1 * i, -0.13, 2.9 + 0.1 * (i % 3)), 0.02, CANE, 7)
        k.pole((-0.42, -0.17, 2.6), (0.4, -0.17, 2.63), 0.022, BARK, 7)
        k.tie((-0.1, -0.17, 2.61), (1, 0, 0), 0.024, 4)
        k.tie((0.2, -0.17, 2.62), (1, 0, 0), 0.024, 4)
    palisade("TR_Palisade_D", 3, lace, short=(1, 2))


@kit
def TR_Palisade_E():
    """A dead man's head and what he wore."""
    def trophy(k):
        k.skull((0.12, -0.17, 2.72), 1.25)
        D.rag(k, -0.16, 0.36, 1.45, 2.55, -0.24, FADED, 5, 4, 0.06, 3)
        for s in (-1, 1):
            D.rope(k, (0.1 + s * 0.2, -0.22, 2.55), (0.1 + s * 0.24, -0.25, 1.75), 0, 0.007)
            for j in range(3):
                k.pole((0.1 + s * (0.21 + 0.01 * j), -0.25, 2.2 - 0.15 * j), (0.1 + s * (0.3 + 0.01 * j), -0.26, 2.12 - 0.15 * j), 0.012, BONE, 7)
    palisade("TR_Palisade_E", 4, trophy)


@kit
def TR_Palisade_F():
    """Creeper has it."""
    def creeper(k):
        r = k.r
        for v in range(3):
            x = -0.35 + 0.3 * v
            pts = [Vector((x + 0.12 * math.sin(i * 1.1 + v), -0.17 - 0.03 * (i % 2), i * 0.27)) for i in range(int(6 + 2 * v))]
            k.tube(pts, 0.011, BARK, 5)
            for p in pts[1:]:
                for _ in range(5):
                    t = r.uniform(0, 6.28)
                    k.blade(p + Vector((r.uniform(-0.05, 0.05), -0.01, r.uniform(-0.1, 0.1))), (math.cos(t), -0.7, math.sin(t) * 0.6), r.uniform(0.07, 0.13), 0.075, LEAF, 0.4, 3)
    palisade("TR_Palisade_F", 5, creeper)


@kit
def TR_Palisade_Corner():
    k = K("TR_Palisade_Corner")
    r = k.r
    stake(k, 0, 0, 0.24, 3.6, r)
    stake(k, 0.36, 0, 0.16, 3.2, r)
    stake(k, 0, 0.36, 0.16, 3.1, r)
    for z in (0.95, 2.25):
        k.tie((0, 0, z), (0, 0, 1), 0.255, 9)
    for i in range(18):
        t = i * 0.35
        k.blade((math.cos(t) * 0.2, math.sin(t) * 0.2, 2.9), (math.cos(t), math.sin(t), 0.1), 0.4, 0.035, REED, 1.3, 4)
    k.skull((0, -0.02, 4.1), 1.2, rz(-45))
    k.done()


@kit
def TR_Gate():
    """Over the five metres of the gate: two trunks cut into the clan's dead, a beam, skulls, cloth from every raid, bone
    chimes, spears, the leaves standing open."""
    k = K("TR_Gate")
    r = k.r
    for s in (-1, 1):
        x = s * 2.78
        D.carved(k, x, -0.02, 0.0, 0.95, 0.27, 81 + s)
        k.pole((x, 0.0, 0.95), (x, 0.0, 2.15), 0.21, LOG, 18)
        D.mask(k, (x, -0.19, 1.55), 0.60, 1.24, 0.24, 90 + s)
        D.carved(k, x, -0.02, 2.15, 2.6, 0.235, 84 + s, bands=("zig", "ring"))
        k.pole((x, 0.0, 2.6), (x, 0.0, 3.5), 0.18, LOG, 18)
        D.mask(k, (x, -0.17, 3.05), 0.50, 0.94, 0.2, 95 + s, fierce=1.4)
        D.carved(k, x, -0.02, 3.5, 4.95, 0.205, 87 + s, taper=0.18)
        k.skull((x, -0.02, 4.96), 1.8, rz(s * -14))
        for i in range(20):  # a collar of fibre and feathers
            t = i * 0.314
            k.blade((x + math.cos(t) * 0.19, -0.02 + math.sin(t) * 0.19, 4.72), (math.cos(t), math.sin(t), 0.15), r.uniform(0.3, 0.5), 0.035, (REED, REED, RED)[i % 3], 1.2, 4)
        for q in (-1, 1):  # horns of a big animal under the beam
            k.tube([(x + q * (0.15 + 0.45 * t), -0.24, 3.72 + 0.5 * t * t) for t in (0, 0.25, 0.5, 0.75, 1)], 0.045, BONE, 9, True)
        k.pole((x + s * 0.75, -0.40, 0), (x + s * 0.26, -0.1, 3.3), 0.06, BARK, 9, 0.02)
        for i in range(3):  # spears lashed to it
            a, b = Vector((x + s * (0.5 + 0.12 * i), -0.42, 0.05)), Vector((x + s * (0.34 + 0.10 * i), -0.24, 3.4 + 0.3 * i))
            k.pole(a, b, 0.016, LOG, 7, 0.02)
            k.plate([b + Vector((-0.045, 0, 0)), b + Vector((0.045, 0, 0)), b + Vector((0.0, 0, 0.32))], 0.012, STONE)
            D.rag(k, b.x - 0.03, b.x + 0.12, b.z - 0.55, b.z - 0.1, b.y - 0.02, (RED, FADED, CLOTH)[i], i + 7 * s, 2, 0.05, 0)
        k.tie((x, -0.05, 2.38), (0, 0, 1), 0.27, 8)
        D.shield(k, (x + s * 0.62, -0.34, 0.62), 1.15, 3 + s, rx(-8))
        for i in range(9):
            D.stone(k, (x + r.uniform(-0.5, 0.5), -0.38 - r.uniform(0, 0.2), 0.03), r.uniform(0.07, 0.17), i + 40 * s)
        for i in range(4):
            D.tuft(k, (x + r.uniform(-0.5, 0.5), -0.55, 0), 12, 0.32, i + 9 * s)
        # A leaf of the gate, folded back inside.
        for i in range(6):
            stake(k, s * 2.66, 0.35 + i * 0.36, 0.105, 2.75 + r.uniform(-0.1, 0.2), r)
        for z in (0.6, 2.2):
            k.pole((s * 2.53, 0.2, z), (s * 2.53, 2.3, z), 0.055, BARK, 9)
            for i in range(6):
                k.tie((s * 2.53, 0.35 + i * 0.36, z), (0, 1, 0), 0.058, 3)
    k.pole((-3.6, -0.1, 3.95), (3.6, -0.1, 4.02), 0.14, LOG, 14, 0.07)
    k.pole((-3.1, 0.08, 3.5), (3.1, 0.08, 3.46), 0.085, BARK, 10, -0.05)
    for i in range(19):  # rope wound along the beam
        x = -2.4 + i * 0.27
        k.tie((x, -0.1, 3.985 + 0.03), (1, 0, 0), 0.155, 2)
    for s in (-1, 1):
        for q in (-1, 1):
            k.tube([(s * 2.78 + q * 0.24 * math.sin(t), -0.02 - 0.27 * math.cos(t), 3.98 + 0.26 * math.sin(t) * 1.0) for t in (-1.4, -0.9, -0.4, 0.1, 0.6, 1.1, 1.4)], 0.02, ROPE, 6)
        k.tie((s * 2.78, -0.02, 3.98), (0, 0, 1), 0.225, 14)
    for i, (x, w, low, what) in enumerate(((-2.05, 0.5, 2.55, RED), (-1.4, 0.34, 2.95, HIDE), (-0.8, 0.52, 2.62, CLOTH), (-0.12, 0.3, 2.85, FADED), (0.42, 0.56, 2.5, FADED), (1.12, 0.36, 2.9, CLOTH), (1.75, 0.55, 2.6, RED))):
        D.rag(k, x - w / 2, x + w / 2, low, 3.9, -0.26, what, i * 3 + 1, max(2, int(w / 0.1)), 0.09, 4)
        k.tube([(x - w / 2 + w * j / 6, -0.262 - 0.004 * (j % 2), 3.88) for j in range(7)], 0.009, ROPE, 5)
    for i in range(14):  # bone chimes
        x = -2.3 + i * 0.355
        D.rope(k, (x, 0.08, 3.46), (x, 0.08, 3.1 - 0.12 * (i % 3)), 0, 0.005)
        for j in range(2):
            z = 3.18 - 0.12 * (i % 3) - j * 0.14
            k.pole((x + 0.02 * j, 0.08, z), (x + 0.02 * j, 0.08, z - 0.13), 0.011, BONE, 7)
    for i in range(9):
        k.skull((-2.35 + i * 0.59 + r.uniform(-0.05, 0.05), -0.12, 4.13 + 0.02 * (i % 2)), r.uniform(0.85, 1.15), rz(r.uniform(-30, 30)) @ ry(r.uniform(-12, 12)))
    k.done()
