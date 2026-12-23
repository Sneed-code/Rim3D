"""Pirate dens, PR_*: roofing iron, freight containers and odd boards, welded and nailed over whatever stood there before."""
import math

from mathutils import Vector

from kit import BONE, BOX, CLOTH, CONCRETE, DARK, FIRE, GREY, IRON, LEAF, OCHRE, RED, RUBBER, RUST, WARM, WOOD, ZINC, K, kit, rx, ry, rz

TOP = 3.0
RISE = 0.25


def sheet(k, x0, x1, z0, z1, y, what, tilt=0.0, waves=0):
    """A sheet of iron: ribs for real where it is near, one corner bent up."""
    mid = ((x0 + x1) / 2, -y, (z0 + z1) / 2)
    n = max(1, round((x1 - x0) / 0.095))
    m = ry(tilt)
    for i in range(n):
        a, b = x0 + (x1 - x0) * i / n, x0 + (x1 - x0) * (i + 1) / n
        t = b - a
        prof = [(a, 0), (a + t * 0.3, 0), (a + t * 0.42, 0.017), (a + t * 0.72, 0.017), (a + t * 0.84, 0), (b, 0)]
        for (p, d), (q, e) in zip(prof, prof[1:]):
            face = [Vector((p, -y - d, z0)), Vector((q, -y - e, z0)), Vector((q, -y - e, z1)), Vector((p, -y - d, z1))]
            k.poly([Vector(mid) + m @ (c - Vector(mid)) for c in face], what, True)
    k.box((x0, -y + 0.001, z0), (x1, -y + 0.006, z1), what, 0, m, mid)


def frame(k, zs=(0.12, 1.5, 2.9)):
    for z in zs:
        k.box((-0.5, -0.045, z - 0.04), (0.5, 0, z + 0.04), WOOD, 0.004)


def screws(k, x0, x1, zs, y, n=4):
    k.bolts([(x0 + (x1 - x0) * (i + 0.5) / n, -y, z) for i in range(n) for z in zs], rad=0.013, sheet=GREY)


@kit
def PR_WallSheet_A():
    k = K("PR_WallSheet_A")
    frame(k)
    sheet(k, -0.5, 0.06, 0.02, TOP, 0.05, IRON)
    sheet(k, -0.02, 0.5, 0.06, TOP, 0.066, IRON, 0.4)
    screws(k, -0.5, 0.5, (0.14, 1.5, 2.88), 0.085, 5)
    k.done()


@kit
def PR_WallSheet_B():
    k = K("PR_WallSheet_B", 1)
    frame(k)
    sheet(k, -0.5, 0.5, 0.0, 1.62, 0.05, ZINC)
    sheet(k, -0.5, 0.5, 1.5, TOP, 0.068, IRON)
    k.box((-0.28, -0.115, 0.55), (0.22, -0.105, 1.2), RUST, 0.003, ry(7))
    k.bolts([(x, -0.115, z) for x in (-0.24, 0.17) for z in (0.62, 1.13)], rad=0.014)
    screws(k, -0.5, 0.5, (1.56, 2.88), 0.088, 5)
    k.done()


@kit
def PR_WallSheet_C():
    k = K("PR_WallSheet_C", 2)
    frame(k)
    sheet(k, -0.5, 0.5, 0.0, 1.95, 0.05, IRON)
    for i in range(5):
        z = 1.88 + i * 0.225
        k.box((-0.5, -0.1 - 0.012 * (i % 2), z), (0.5, -0.05, z + 0.21), WOOD, 0.006, ry(k.r.uniform(-1.4, 1.4)))
    k.box((-0.5, -0.12, 0.0), (0.5, -0.05, 0.16), CONCRETE, 0.015)
    k.done()


def hole(k, x0, x1, z0, z1, y, bars, lit=True):
    """A barred window with the light on behind it."""
    k.box((x0, -y - 0.003, z0), (x1, -y, z1), WARM if lit else DARK, 0)
    for a, b in (((x0 - 0.05, z0 - 0.05), (x1 + 0.05, z0)), ((x0 - 0.05, z1), (x1 + 0.05, z1 + 0.05)), ((x0 - 0.05, z0), (x0, z1)), ((x1, z0), (x1 + 0.05, z1))):
        k.box((a[0], -y - 0.05, a[1]), (b[0], -y, b[1]), RUST, 0.006)
    for i in range(1, bars):
        x = x0 + (x1 - x0) * i / bars
        k.pole((x, -y - 0.035, z0), (x, -y - 0.035, z1), 0.012, RUST, 7)
    # Rags and grime over most of it, so that it glows and does not shine.
    k.box((x0, -y - 0.012, z0), (x1, -y - 0.006, z0 + (z1 - z0) * 0.42), CLOTH, 0)
    k.box((x0 + (x1 - x0) * 0.62, -y - 0.014, z0), (x1, -y - 0.008, z1), DARK, 0)


def awning(k, z, deep, what=IRON):
    k.plate([(-0.5, -deep, z - 0.13), (0.5, -deep, z - 0.13), (0.5, -0.05, z), (-0.5, -0.05, z)], 0.014, what)
    for x in (-0.42, 0.42):
        k.pole((x, -0.06, z - 0.3), (x, -deep + 0.03, z - 0.13), 0.013, RUST, 6)


@kit
def PR_WallSheet_W():
    k = K("PR_WallSheet_W", 3)
    frame(k)
    sheet(k, -0.5, 0.5, 0.0, 1.12, 0.05, IRON)
    sheet(k, -0.5, 0.5, 2.0, TOP, 0.05, IRON)
    sheet(k, -0.5, -0.33, 1.1, 2.02, 0.055, ZINC)
    sheet(k, 0.33, 0.5, 1.1, 2.02, 0.055, ZINC)
    hole(k, -0.33, 0.33, 1.15, 1.95, 0.05, 6)
    awning(k, 2.3, 0.34)
    k.done()


@kit
def PR_WallPlank_A():
    k = K("PR_WallPlank_A")
    r = k.r
    x = -0.5
    while x < 0.49:
        w = min(r.choice((0.12, 0.16, 0.2, 0.24)), 0.5 - x)
        d = r.uniform(0.045, 0.075)
        k.box((x + 0.004, -d, r.uniform(0, 0.04)), (x + w - 0.004, 0, TOP - r.uniform(0, 0.03)), WOOD, 0.006)
        k.bolts([(x + w / 2 + r.uniform(-0.02, 0.02), -d, z) for z in (0.25, 1.5, 2.75)], rad=0.008, sheet=RUST)
        x += w
    k.box((-0.46, -0.1, 0.4), (0.46, -0.06, 0.55), WOOD, 0.006, ry(-3))
    k.done()


@kit
def PR_WallPlank_B():
    k = K("PR_WallPlank_B", 1)
    r = k.r
    z = 0.0
    while z < 2.98:
        h = min(r.choice((0.16, 0.2, 0.24)), TOP - z)
        d = r.uniform(0.045, 0.08)
        cut = r.uniform(-0.3, 0.3)
        k.box((-0.5, -d, z + 0.005), (cut - 0.004, 0, z + h - 0.004), WOOD, 0.006)
        k.box((cut + 0.004, -d - r.uniform(-0.01, 0.015), z + 0.005), (0.5, 0, z + h - 0.004), WOOD, 0.006)
        z += h
    k.box((-0.2, -0.105, 1.6), (0.3, -0.09, 2.3), IRON, 0.003, ry(-6))
    k.bolts([(x, -0.105, z) for x in (-0.13, 0.22) for z in (1.7, 2.2)], rad=0.013)
    k.done()


def container(name, shift, gap=None, paint=BOX):
    """A freight container's side: deep pressed ribs between its two rails."""
    k = K(name, shift)
    n = 4
    for i in range(n):
        a = -0.5 + i / n
        prof = [(a, 0.055), (a + 0.075, 0.055), (a + 0.115, 0.018), (a + 0.21, 0.018), (a + 0.25, 0.055)]
        for (p, d), (q, e) in zip(prof, prof[1:]):
            for z0, z1 in (((0.16, 2.84),) if gap is None or q < gap[0] or p > gap[1] else ((0.16, gap[2]), (gap[3], 2.84))):
                k.poly([(p, -d, z0), (q, -e, z0), (q, -e, z1), (p, -d, z1)], paint)
    k.box((-0.5, -0.085, 0), (0.5, 0, 0.17), RUST, 0.008)
    k.box((-0.5, -0.08, 2.83), (0.5, 0, TOP), RUST, 0.008)
    return k


# Two shipping lines' colours: Box the blue-green one, Och the ochre one.
@kit
def PR_WallBox_A():
    container("PR_WallBox_A", 0).done()


@kit
def PR_WallOch_A():
    container("PR_WallOch_A", 1, None, OCHRE).done()


def patched(name, shift, paint):
    k = container(name, shift, None, paint)
    # A rusted place cut out and welded over.
    k.box((-0.36, -0.08, 0.3), (0.3, -0.055, 1.25), RUST, 0.004)
    k.tube([(-0.36, -0.082, 0.3), (0.3, -0.082, 0.3), (0.3, -0.082, 1.25), (-0.36, -0.082, 1.25), (-0.36, -0.082, 0.3)], 0.012, GREY, 6)
    k.pole((0.4, -0.12, 0.05), (0.4, -0.12, TOP), 0.032, GREY, 9)
    for z in (0.6, 1.7, 2.7):
        k.box((0.35, -0.13, z), (0.45, -0.05, z + 0.03), RUST, 0.003)
    k.done()


@kit
def PR_WallBox_B():
    patched("PR_WallBox_B", 1, BOX)


@kit
def PR_WallOch_B():
    patched("PR_WallOch_B", 2, OCHRE)


def opened(name, shift, paint):
    k = container(name, shift, (-0.36, 0.36, 1.2, 1.95), paint)
    hole(k, -0.36, 0.36, 1.2, 1.95, 0.03, 7)
    awning(k, 2.32, 0.35, RUST)
    k.done()


@kit
def PR_WallBox_W():
    opened("PR_WallBox_W", 2, BOX)


@kit
def PR_WallOch_W():
    opened("PR_WallOch_W", 0, OCHRE)


@kit
def PR_Corner():
    k = K("PR_Corner")
    for way in (0, 1):
        def p(a, d, z):
            return Vector((a, -0.125 - d, z)) if way == 0 else Vector((-0.125 - d, a, z))
        for z0, z1, what in ((0, 1.55, IRON), (1.48, TOP, ZINC if way else IRON)):
            a, b = p(-0.12, 0.05, z0), p(0.5, 0, z1)
            k.box([min(u, v) for u, v in zip(a, b)], [max(u, v) for u, v in zip(a, b)], what, 0.006)
        k.bolts([p(0.12 + 0.24 * i, 0.05, z) for i in range(2) for z in (0.3, 1.4, 2.7)], p(0, 1, 0) - p(0, 0, 0), 0.013)
    k.box((-0.21, -0.21, 0), (-0.04, -0.17, TOP), RUST, 0.006)
    k.box((-0.21, -0.21, 0), (-0.17, -0.04, TOP), RUST, 0.006)
    k.bolts([(-0.1, -0.21, 0.3 + 0.6 * i) for i in range(5)], rad=0.014)
    k.bolts([(-0.21, -0.1, 0.3 + 0.6 * i) for i in range(5)], (-1, 0, 0), 0.014)
    k.done()


def container_corner(name, paint):
    k = K(name)
    k.box((-0.2, -0.2, 0), (0.0, 0.0, TOP), RUST, 0.015)
    for z in (0.0, 2.8):  # the lifting blocks
        k.box((-0.23, -0.23, z), (0.02, 0.02, z + 0.2), GREY, 0.02)
        k.disc((-0.1, -0.232, z + 0.1), (0, 1, 0), 0.045, 0.01, DARK, 12)
        k.disc((-0.232, -0.1, z + 0.1), (1, 0, 0), 0.045, 0.01, DARK, 12)
    k.box((0.0, -0.18, 0), (0.5, -0.12, TOP), paint, 0.004)
    k.box((-0.18, 0.0, 0), (-0.12, 0.5, TOP), paint, 0.004)
    for z0, z1 in ((0, 0.17), (2.83, TOP)):
        k.box((0.0, -0.21, z0), (0.5, -0.12, z1), RUST, 0.008)
        k.box((-0.21, 0.0, z0), (-0.12, 0.5, z1), RUST, 0.008)
    k.done()


@kit
def PR_Corner_Box():
    container_corner("PR_Corner_Box", BOX)


@kit
def PR_Corner_Och():
    container_corner("PR_Corner_Och", OCHRE)


def lamp(k, at, reach=0.24):
    """A caged bulb on a bent pipe."""
    x, y, z = at
    k.tube([(x, y, z), (x, y - reach * 0.6, z + 0.08), (x, y - reach, z + 0.05), (x, y - reach, z)], 0.013, GREY, 7)
    k.turned((x, y - reach, z - 0.06), [(0.13, 0), (0.135, 0.01), (0.045, 0.07), (0.03, 0.09)], RUST, 14)
    k.lump((x, y - reach, z - 0.09), (0.036, 0.036, 0.05), WARM, 0, 0, 2)
    for i in range(4):
        t = i * math.pi / 4
        k.tube([(x + math.cos(t) * 0.06 * c, y - reach + math.sin(t) * 0.06 * c, z - 0.05 - 0.12 * s) for c, s in ((1, 0), (1, 0.6), (0.5, 1), (-0.5, 1), (-1, 0.6), (-1, 0))], 0.004, GREY, 5)


@kit
def PR_Door_A():
    k = K("PR_Door_A")
    for s in (-1, 1):
        k.box((s * 0.47 - 0.055, -0.1, 0), (s * 0.47 + 0.055, 0, TOP), RUST, 0.008)
    k.box((-0.52, -0.12, 2.26), (0.52, 0, 2.38), RUST, 0.008)
    sheet(k, -0.42, 0.42, 2.38, TOP, 0.04, IRON)
    awning(k, 2.72, 0.36, ZINC)
    lamp(k, (0.0, -0.03, 2.5), 0.2)
    k.done()


@kit
def PR_Door_B():
    k = K("PR_Door_B")
    for s in (-1, 1):
        k.box((s * 0.48 - 0.07, -0.16, 0), (s * 0.48 + 0.07, 0, TOP), GREY, 0.012)
        for i in range(6):
            k.disc((s * 0.48, -0.165, 0.3 + i * 0.45), (0, 1, 0), 0.03, 0.02, RUST, 6)
        k.pole((s * 0.48, -0.16, 2.3), (s * 0.62, -0.34, 2.75), 0.02, RUST, 6, 0, 0.2)
    k.box((-0.55, -0.2, 2.26), (0.55, 0, 2.46), RUST, 0.012)
    sheet(k, -0.42, 0.42, 2.46, TOP, 0.05, BOX)
    k.skull((0, -0.24, 2.4), 1.5)
    k.cloth(-0.5, -0.28, 1.7, 2.3, -0.19, RED, 0.03, 1, 0.15, 1, 4, 6)
    k.cloth(0.28, 0.5, 1.6, 2.3, -0.19, RED, 0.03, 1, 0.2, 2, 4, 6)
    for x in (-0.36, 0.36):
        k.disc((x, -0.21, 2.36), (0, 1, 0), 0.05, 0.03, FIRE, 10)
    k.done()


@kit
def PR_Hang_Lamp():
    k = K("PR_Hang_Lamp")
    lamp(k, (0, -0.06, 2.55), 0.26)
    k.box((-0.06, -0.1, 2.48), (0.06, -0.05, 2.62), GREY, 0.006)
    k.tube([(0.04, -0.08, 2.6), (0.18, -0.08, 2.72), (0.34, -0.07, 2.7), (0.5, -0.07, 2.82)], 0.01, RUBBER, 6)
    k.done()


@kit
def PR_Hang_Tyre():
    k = K("PR_Hang_Tyre")
    k.tyre((0, -0.17, 1.35), (0.05, -1, 0.08), 0.32, 0.075)
    k.pole((0, -0.1, 1.68), (0, -0.07, 2.4), 0.012, CLOTH, 6)
    k.done()


@kit
def PR_Hang_Cables():
    k = K("PR_Hang_Cables")
    for i in range(4):
        z = 2.75 - i * 0.05
        k.tube([(-0.5 + 0.125 * j, -0.09 - 0.012 * i, z - (0.16 + 0.05 * i) * math.sin(math.pi * j / 8)) for j in range(9)], 0.009 + 0.003 * (i % 2), RUBBER, 6)
    k.box((-0.13, -0.17, 1.35), (0.13, -0.06, 1.75), GREY, 0.012)
    k.box((-0.1, -0.178, 1.4), (0.1, -0.168, 1.7), RUST, 0.004)
    k.pole((0.0, -0.1, 1.75), (0.0, -0.1, 2.65), 0.016, GREY, 7)
    k.disc((0.06, -0.18, 1.62), (0, 1, 0), 0.016, 0.012, FIRE, 8)
    k.done()


@kit
def PR_Hang_Skull():
    k = K("PR_Hang_Skull")
    k.box((-0.3, -0.085, 1.85), (0.3, -0.06, 2.0), WOOD, 0.006, ry(4))
    k.skull((0, -0.13, 1.9), 1.25)
    for s in (-1, 1):
        k.pole((-0.27 * s, -0.12, 1.62), (0.27 * s, -0.12, 2.16), 0.02, BONE, 7)
        for t in (-1, 1):
            k.lump((0.27 * s * t, -0.12, 1.89 + 0.27 * t), (0.035, 0.028, 0.035), BONE, 0.2, 1, 1)
    k.done()


@kit
def PR_Foot_Junk():
    k = K("PR_Foot_Junk")
    r = k.r
    k.box((-0.4, -0.3, 0), (-0.08, -0.05, 0.26), WOOD, 0.01, rz(6))
    k.box((0.02, -0.12, 0), (0.4, -0.09, 0.62), ZINC, 0.004, rx(-9))
    for i in range(8):
        a = Vector((r.uniform(-0.4, 0.4), r.uniform(-0.33, -0.12), 0.02))
        k.pole(a, a + Vector((r.uniform(-0.25, 0.25), 0.03, r.uniform(0.02, 0.4))), r.uniform(0.01, 0.022), RUST, 6)
    for i in range(6):
        k.lump((r.uniform(-0.4, 0.4), r.uniform(-0.32, -0.08), 0.04), (0.07, 0.06, 0.045), CONCRETE, 0.8, i, 1)
    k.done()


@kit
def PR_Foot_Cans():
    k = K("PR_Foot_Cans")
    for x, what, h in ((-0.3, RED, 0.42), (-0.05, GREY, 0.42), (0.24, RUST, 0.36)):
        k.box((x - 0.09, -0.3, 0), (x + 0.09, -0.05, h), what, 0.02)
        k.tube([(x, -0.26, h - 0.01), (x, -0.25, h + 0.05), (x, -0.12, h + 0.05), (x, -0.11, h - 0.01)], 0.012, what, 6)
        k.disc((x + 0.05, -0.08, h + 0.015), (0, 0, 1), 0.025, 0.04, DARK, 8)
        for s in (-1, 1):
            k.box((x - 0.06, -0.304, h * 0.5 - 0.012), (x + 0.06, -0.296, h * 0.5 + 0.012), what, 0.002, ry(35 * s))
    k.done()


@kit
def PR_Foot_Weeds():
    k = K("PR_Foot_Weeds")
    k.fern((-0.25, -0.03, 0), 9, 0.34, 0.035, 1.8, 1, True)
    k.fern((0.12, -0.03, 0), 7, 0.24, 0.03, 1.5, 2, True)
    k.fern((0.36, -0.04, 0), 8, 0.3, 0.03, 2.0, 3, True)
    k.done()


# ---- roofs: iron on boards, a quarter of a metre up for each across ----
def iron(k, x0, x1, y0, y1, what, lift=0.03):
    n = max(1, round((x1 - x0) / 0.125))
    for i in range(n):
        a, b = x0 + (x1 - x0) * i / n, x0 + (x1 - x0) * (i + 1) / n
        t = b - a
        prof = [(a, 0), (a + t * 0.25, 0), (a + t * 0.4, 0.022), (a + t * 0.75, 0.022), (a + t * 0.9, 0), (b, 0)]
        for (p, d), (q, e) in zip(prof, prof[1:]):
            k.poly([Vector((p, y0, y0 * RISE + lift + d)), Vector((q, y0, y0 * RISE + lift + e)), Vector((q, y1, y1 * RISE + lift + e)), Vector((p, y1, y1 * RISE + lift + d))], what, True)
    k.poly([Vector((x1, y0, y0 * RISE + lift - 0.004)), Vector((x0, y0, y0 * RISE + lift - 0.004)), Vector((x0, y1, y1 * RISE + lift - 0.004)), Vector((x1, y1, y1 * RISE + lift - 0.004))], what)


def purlin(k, y, x0=-0.5, x1=0.5):
    k.box((x0, y - 0.03, y * RISE - 0.06), (x1, y + 0.03, y * RISE + 0.025), WOOD, 0.004)


@kit
def PR_Slope():
    k = K("PR_Slope")
    iron(k, -0.5, 0.5, -0.02, 1.04, IRON)
    k.bolts([(x, 0.15, 0.15 * RISE + 0.05) for x in (-0.4, -0.15, 0.1, 0.35)], (0, -RISE, 1), 0.014)
    k.done()


@kit
def PR_Slope_B():
    k = K("PR_Slope_B", 1)
    iron(k, -0.5, 0.18, -0.02, 1.04, ZINC)
    iron(k, 0.1, 0.5, -0.03, 1.02, RUST, 0.046)
    k.bolts([(x, 0.55, 0.55 * RISE + 0.055) for x in (-0.4, -0.15, 0.2, 0.42)], (0, -RISE, 1), 0.014)
    k.done()


@kit
def PR_Eave():
    k = K("PR_Eave")
    r = k.r
    iron(k, -0.5, 0.0, -0.5 - r.uniform(0, 0.08), 0.06, IRON)
    iron(k, -0.03, 0.5, -0.42, 0.06, ZINC, 0.045)
    purlin(k, -0.33)
    for x in (-0.25, 0.25):
        k.box((x - 0.03, -0.4, -0.17), (x + 0.03, 0.2, -0.06), WOOD, 0.004, rx(math.degrees(math.atan(RISE))), (x, 0, -0.06))
    k.done()


@kit
def PR_Top():
    """The high side: the iron runs on past the wall."""
    k = K("PR_Top")
    iron(k, -0.5, 0.5, -0.05, 0.45, IRON)
    purlin(k, 0.3)
    for x in (-0.25, 0.25):
        k.box((x - 0.03, -0.1, -0.14), (x + 0.03, 0.4, -0.05), WOOD, 0.004, rx(math.degrees(math.atan(RISE))), (x, 0, -0.05))
    k.done()


def pr_verge(name, y0, y1):
    k = K(name + "_L")
    iron(k, -0.3, 0.0, y0, y1, IRON, 0.036)
    k.plate([(-0.3, y0, y0 * RISE - 0.12), (-0.3, y1, y1 * RISE - 0.12), (-0.3, y1, y1 * RISE + 0.05), (-0.3, y0, y0 * RISE + 0.05)], 0.03, WOOD)
    k.done(name + "_R")


@kit
def PR_Verge():
    pr_verge("PR_Verge", 0.0, 1.0)


@kit
def PR_EaveVerge():
    pr_verge("PR_EaveVerge", -0.48, 0.0)


@kit
def PR_Tri():
    k = K("PR_Tri_L")
    k.plate([(-0.5, -0.03, 0), (0.5, -0.03, 0), (0.5, -0.03, RISE)], 0.05, IRON)
    k.done("PR_Tri_R")


@kit
def PR_Fill():
    k = K("PR_Fill")
    sheet(k, -0.5, 0.5, 0, 1, 0.04, IRON)
    k.box((-0.5, -0.066, 0), (0.5, -0.03, 0.06), WOOD, 0)
    k.done()


@kit
def PR_Ridge():
    k = K("PR_Ridge")
    for s in (-1, 1):
        q = [(-0.52, 0, 0.09), (0.52, 0, 0.09), (0.52, s * 0.22, 0.09 - 0.22 * RISE), (-0.52, s * 0.22, 0.09 - 0.22 * RISE)]
        k.plate(q if s > 0 else q[::-1], 0.012, RUST)
    k.bolts([(x, s * 0.16, 0.06) for x in (-0.35, 0.05, 0.4) for s in (-1, 1)], (0, 0, 1), 0.013)
    k.done()


@kit
def PR_Finial():
    k = K("PR_Finial")
    k.pole((0, 0.12, -0.1), (0, 0.12, 0.95), 0.018, RUST, 7)
    k.plate([(0, 0.13, 0.92), (0, 0.62, 0.8), (0, 0.55, 0.62), (0, 0.13, 0.6)], 0.012, RED)
    k.done()


@kit
def PR_Top_Tyres():
    k = K("PR_Top_Tyres")
    k.tyre((-0.1, 0.45, 0.45 * RISE + 0.14), (0, -RISE, 1), 0.3, 0.09)
    k.tyre((0.22, 0.75, 0.75 * RISE + 0.17), (0.3, -RISE, 1), 0.26, 0.08)
    k.done()


@kit
def PR_Top_Planks():
    k = K("PR_Top_Planks")
    for i in range(3):
        k.box((-0.46, 0.2 + i * 0.24, 0.05), (0.42, 0.36 + i * 0.24, 0.085), WOOD, 0.005, rx(math.degrees(math.atan(RISE))) @ rz((-7, 3, 11)[i]), (0, 0, 0))
    for x, y in ((-0.3, 0.3), (0.25, 0.75)):
        k.box((x - 0.09, y - 0.06, y * RISE + 0.08), (x + 0.09, y + 0.06, y * RISE + 0.18), CONCRETE, 0.01, rz(x * 80))
    k.done()


@kit
def PR_Top_Tarp():
    k = K("PR_Top_Tarp")
    from mathutils import noise
    g = [[Vector((-0.48 + 0.96 * i / 9, 0.04 + 0.9 * j / 9, (0.04 + 0.9 * j / 9) * RISE + 0.06 + 0.035 * noise.noise(Vector((i * 0.55, j * 0.5, 2))) * (0 < i < 9))) for i in range(10)] for j in range(10)]
    for j in range(9):
        for i in range(9):
            k.poly([g[j][i], g[j][i + 1], g[j + 1][i + 1], g[j + 1][i]], CLOTH, True)
    for i, j in ((0, 0), (9, 0), (0, 9), (9, 9)):
        k.box(g[j][i] - Vector((0.06, 0.05, 0.02)), g[j][i] + Vector((0.06, 0.05, 0.07)), CONCRETE, 0.012)
    k.done()


@kit
def PR_Top_Aerial():
    k = K("PR_Top_Aerial")
    k.pole((0, 0.5, 0.1), (0.03, 0.5, 1.9), 0.016, GREY, 7)
    for i in range(5):
        z = 1.1 + i * 0.17
        k.pole((-0.33 + 0.05 * i, 0.5, z), (0.36 - 0.05 * i, 0.5, z), 0.006, GREY, 5)
    k.turned((0.02, 0.42, 0.75), [(0.02, 0), (0.18, 0.05), (0.27, 0.13), (0.28, 0.14)], ZINC, 16, rx(65))
    k.box((-0.13, 0.38, 0.12), (0.13, 0.62, 0.2), RUST, 0.01)
    for x, y in ((-0.45, 0.2), (0.45, 0.25)):
        k.pole((0.02, 0.5, 1.2), (x, y, y * RISE + 0.05), 0.003, GREY, 4)
    k.done()


# ---- the scrap rampart ----
def rampart(name, shift):
    k = K(name, shift)
    for s in (-1, 1):
        k.box((-0.05, s * 0.21, 0), (0.05, s * 0.3, 2.9), RUST, 0.008)  # uprights both sides
    for z in (0.6, 2.2):
        k.box((-0.5, 0.18, z), (0.5, 0.26, z + 0.1), RUST, 0.006)
    return k


def wire(k, z, y=0.0, x0=-0.5, x1=0.5):
    """Coils of razor wire along the top."""
    n = 40
    k.tube([(x0 + (x1 - x0) * i / n, y + math.sin(i * 0.95) * 0.17, z + math.cos(i * 0.95) * 0.17) for i in range(n + 1)], 0.006, GREY, 4)


@kit
def PR_Rampart_A():
    k = rampart("PR_Rampart_A", 0)
    k.box((-0.5, -0.24, 0.0), (0.08, -0.19, 1.9), RUST, 0.01, ry(1))
    k.box((-0.02, -0.27, 0.05), (0.5, -0.22, 2.35), IRON, 0.006, ry(-1.5))
    k.box((-0.46, -0.23, 1.8), (0.3, -0.18, 3.1), ZINC, 0.008, ry(2))
    k.bolts([(x, -0.27, z) for x in (0.05, 0.42) for z in (0.2, 1.1, 2.2)], rad=0.02)
    wire(k, 3.2)
    k.done()


@kit
def PR_Rampart_B():
    """A car's door and bonnet, on edge."""
    k = rampart("PR_Rampart_B", 1)
    k.box((-0.5, -0.24, 0.0), (0.5, -0.19, 1.05), CONCRETE, 0.03)
    k.plate([(-0.48, -0.25, 1.05), (0.42, -0.25, 1.0), (0.5, -0.25, 1.75), (0.2, -0.25, 2.3), (-0.4, -0.25, 2.25)], 0.05, OCHRE)
    k.box((-0.36, -0.29, 1.62), (0.16, -0.27, 2.12), DARK, 0.03)
    k.box((0.18, -0.3, 1.42), (0.34, -0.27, 1.47), GREY, 0.008)
    k.box((-0.5, -0.22, 2.2), (0.5, -0.18, 3.05), ZINC, 0.006, ry(-2))
    for x in (-0.3, 0.05, 0.38):
        k.pole((x, -0.2, 2.8), (x + 0.03, -0.42, 3.5), 0.018, RUST, 6, 0, 0.3)
    k.done()


@kit
def PR_Rampart_C():
    k = rampart("PR_Rampart_C", 2)
    sheet(k, -0.5, 0.5, 0.0, 1.7, 0.2, IRON, 0.6)
    k.box((-0.5, -0.27, 1.55), (0.5, -0.21, 2.6), RUST, 0.01, ry(1.5))
    k.box((-0.22, -0.31, 1.98), (0.22, -0.27, 2.12), DARK, 0.004)  # a firing slit
    k.box((-0.3, -0.32, 2.12), (0.3, -0.26, 2.2), GREY, 0.006)
    k.box((-0.5, -0.23, 2.5), (0.12, -0.18, 3.2), OCHRE, 0.006, ry(-3))
    k.tyre((0.22, -0.37, 0.33), (0, -1, 0.15), 0.31, 0.085)
    wire(k, 3.25)
    k.done()


@kit
def PR_Rampart_D():
    k = rampart("PR_Rampart_D", 3)
    for i in range(5):
        k.box((-0.5, -0.26 - 0.01 * (i % 2), i * 0.34), (0.5, -0.2, i * 0.34 + 0.32), WOOD, 0.008, ry(k.r.uniform(-1.5, 1.5)))
    k.box((-0.42, -0.24, 1.7), (0.5, -0.19, 3.1), IRON, 0.006, ry(1))
    k.box((-0.3, -0.29, 1.5), (0.34, -0.26, 2.0), RUST, 0.006, ry(-9))
    k.skull((0.0, -0.05, 3.08), 1.3)
    k.pole((0, 0, 2.7), (0, 0, 3.12), 0.025, RUST, 6)
    k.done()


@kit
def PR_Rampart_Corner():
    k = K("PR_Rampart_Corner")
    k.box((-0.32, -0.32, 0), (0.3, 0.3, 3.3), BOX, 0.03)
    for z in (0.0, 1.55, 3.1):
        k.box((-0.36, -0.36, z), (0.34, 0.34, z + 0.2), RUST, 0.015)
    k.box((0.25, -0.25, 0), (0.5, 0.2, 2.8), RUST, 0.01)
    k.box((-0.25, 0.25, 0), (0.2, 0.5, 2.9), IRON, 0.01)
    wire(k, 3.5, 0.0, -0.35, 0.35)
    k.done()


@kit
def PR_Gate():
    """Five metres between two stacked pillars: a girder, chains, a plough of rails, lights that burn."""
    k = K("PR_Gate")
    r = k.r
    for s in (-1, 1):
        x = s * 2.85
        k.box((x - 0.3, -0.42, 0), (x + 0.3, 0.42, 1.55), OCHRE, 0.03)
        k.box((x - 0.27, -0.38, 1.55), (x + 0.27, 0.38, 3.3), RUST, 0.03)
        k.box((x - 0.2, -0.3, 3.3), (x + 0.2, 0.3, 4.6), IRON, 0.02)
        for z in (0.0, 1.45, 3.2):
            k.box((x - 0.34, -0.46, z), (x + 0.34, 0.46, z + 0.13), GREY, 0.01)
        k.bolts([(x + dx, -0.46, z + 0.065) for dx in (-0.25, 0, 0.25) for z in (0.0, 1.45, 3.2)], rad=0.022)
        for i in range(3):
            k.pole((x + s * 0.1, -0.35, 1.7 + i * 0.5), (x - s * 0.1, -0.95, 2.0 + i * 0.5), 0.035, RUST, 7, 0, 0.15)
        k.turned((x, -0.05, 4.6), [(0.1, 0), (0.24, 0.16), (0.28, 0.32), (0.25, 0.32), (0.18, 0.2)], RUST, 14)
        k.lump((x, -0.05, 4.86), (0.2, 0.2, 0.14), FIRE, 0.3, 2)
        k.skull((x, -0.42, 2.6), 2.4)
        # The leaf: rails and plate, run back along the wall inside.
        for i in range(5):
            k.box((s * 2.62 - 0.03, 0.55, 0.15 + i * 0.55), (s * 2.62 + 0.03, 3.0, 0.27 + i * 0.55), RUST, 0.006)
        k.box((s * 2.62 - 0.015, 0.6, 0.1), (s * 2.62 + 0.015, 2.95, 2.75), IRON, 0.004)
        for y in (0.6, 2.9):
            k.disc((s * 2.62, y, 0.14), (1, 0, 0), 0.14, 0.08, GREY, 14)
    for z in (4.0, 4.42):
        k.box((-3.1, -0.09, z), (3.1, 0.09, z + 0.07), RUST, 0.008)
    for i in range(12):
        x = -2.75 + i * 0.5
        k.pole((x, 0, 4.05), (x + 0.25, 0, 4.45), 0.025, RUST, 6)
        k.pole((x + 0.25, 0, 4.45), (x + 0.5, 0, 4.05), 0.025, RUST, 6)
    k.box((-0.95, -0.16, 3.72), (0.95, -0.12, 4.62), IRON, 0.01, ry(-3))
    k.skull((0, -0.24, 4.05), 3.2)
    for s in (-1, 1):
        k.pole((-0.62 * s, -0.19, 3.85), (0.62 * s, -0.19, 4.5), 0.04, BONE, 8)
    for i in range(7):
        x = -2.1 + i * 0.7
        if abs(x) > 0.9:
            n = r.randint(4, 8)
            for j in range(n):
                z = 3.98 - j * 0.085
                m = [(0.03 * math.cos(t), 0, 0.055 * math.sin(t)) for t in [2 * math.pi * q / 8 for q in range(9)]]
                k.tube([Vector((x, 0, z)) + (Vector(p) if j % 2 else Vector((0, p[0], p[2]))) for p in m], 0.01, GREY, 5)
    k.done()
