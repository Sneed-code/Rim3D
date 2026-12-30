"""Stairs between the storeys of a town's houses and the rail round the hole they come up through (docs/design/faction-towns.md,
"Upper floors"). TW_Stair<Look> covers 1 by 3 metres and TW_StairSteep<Look> 1 by 2, origin in the middle of their cells; both
climb 3 m towards the sim's north, which is Blender's -Y, in twelve even risers. TP_Rail_<Look> is a metre of rail on the edge of
the floor: that edge along X at y = 0, the room to -Y, the hole to +Y, z = 0 the floor one stands on."""
import math

from mathutils import Vector

import detail as D
from clan import basket, jar
from kit import BARK, BEAM, CLOTH, DARK, GLASS, GOLD, GREY, IRON, K, LOG, OCHRE, RUBBER, RUST, WHITE, WOOD, ZINC, kit, rx

HIGH, STEPS = 3.0, 12
RISE = HIGH / STEPS


class Climb:
    """Places along stairs of a length: s metres in from their foot, z over the floor they start on."""

    def __init__(self, k, long):
        self.k, self.long, self.go = k, long, long / STEPS
        self.lean = math.degrees(math.atan2(HIGH, long))
        self.slope = math.hypot(HIGH, long)

    def at(self, x, s, z):
        return Vector((x, self.long / 2 - s, z))

    def nose(self, i):
        """Where step i (1 to 11) starts, and its top."""
        return (i - 1) * self.go, i * RISE

    def side(self, x0, x1, deep, sheet, over=0.02, bevel=0.006, end=0.0):
        """A plank or a channel on edge down one side: its top `over` above the noses' line, cut level at floor and ceiling."""
        k, n = self.k, self.lean
        up = deep / math.cos(math.radians(n))
        pts = []
        for s, z in ((0.0, RISE + over - up), (0.0, RISE + over), (self.long - self.go, HIGH + over), (self.long - end, HIGH + over), (self.long - end, HIGH + over - up + RISE)):
            pts.append((s, max(0.0, min(HIGH, z))))
        if pts[0][1] <= 0.0:  # the lower edge meets the floor further in
            pts.insert(0, ((up - RISE - over) * self.long / HIGH, 0.0))
        a = [self.at(x0, s, z) for s, z in pts]
        b = [self.at(x1, s, z) for s, z in pts]
        k.poly(a[::-1], sheet)
        k.poly(b, sheet)
        for i in range(len(a)):
            j = (i + 1) % len(a)
            k.poly([a[i], a[j], b[j], b[i]], sheet)

    def tread(self, i, x0, x1, thick, sheet, nose=0.03, bevel=0.006, dip=0.0, lift=0.0):
        s, z = self.nose(i)
        a, b = self.at(x0, s + self.go + 0.012, z - thick + lift), self.at(x1, s - nose, z - dip + lift)
        self.k.box(tuple(map(min, a, b)), tuple(map(max, a, b)), sheet, bevel)

    def hand(self, x, over, until=2.93):
        """Two ends of a handrail `over` the noses' line, up to where it meets the floor above."""
        s1 = (until - over - RISE) * self.long / HIGH
        return self.at(x, 0.05, RISE + over + 0.05 * HIGH / self.long), self.at(x, s1, until)

    def on(self, x, over, f):
        a, b = self.hand(x, over)
        return a + (b - a) * f


def store(k, c, what):
    """The dry corner under the upper steps is never empty."""
    y = c.long / 2 - c.long * 0.8
    if what == "Log":
        jar(k, (-0.2, y, 0), 0.62)
        basket(k, (0.2, y - 0.03, 0), 0.17, 0.3)
    elif what == "Wood":
        D.crate(k, (-0.16, y, 0), (0.44, 0.36, 0.34), 3, WOOD, 2)
        D.crate(k, (-0.18, y, 0.345), (0.34, 0.3, 0.26), 9, BEAM, 2)
        k.pole((0.24, y + 0.02, 0.02), (0.31, y - 0.12, 1.32), 0.013, LOG, 8)
        k.lump((0.235, y + 0.02, 0.13), (0.11, 0.045, 0.13), CLOTH, 0.12, 3, 2)
    elif what == "Iron":
        D.drum(k, (-0.12, y, 0), OCHRE, None, 0.26, 0.82, 4)
        k.tyre((0.3, y + 0.04, 0.3), (1, 0.12, 0.1), 0.29, 0.13)


@kit
def TW_StairLog():
    log("TW_StairLog", 3.0)


@kit
def TW_StairSteepLog():
    log("TW_StairSteepLog", 2.0)


def log(name, long):
    """Two trunks, half logs across, and a branch to hold on to."""
    k = K(name)
    c, r = Climb(k, long), k.r
    for x in (-0.36, 0.36):
        k.pole(c.at(x, 0.06, 0.0), c.at(x, long - 0.03, HIGH - 0.075), 0.075, BARK, 14, 0.0, 0.94)
        D.stone(k, c.at(x * 1.02, 0.0, 0.02), 0.09, int(x * 10) + 8)
    for i in range(1, STEPS):
        s, z = c.nose(i)
        w, y0, y1 = r.uniform(-0.012, 0.012), s - 0.03, s + min(c.go, 0.2) + 0.01
        k.box(tuple(map(min, c.at(-0.47 + w, y0, z - 0.055), c.at(0.47 + w, y1, z))), tuple(map(max, c.at(-0.47 + w, y0, z - 0.055), c.at(0.47 + w, y1, z + r.uniform(-0.008, 0.004)))), LOG, 0.018)
        k.pole(c.at(-0.468 + w, (y0 + y1) / 2, z - 0.062), c.at(0.468 + w, (y0 + y1) / 2, z - 0.062), (y1 - y0) * 0.4, BARK, 12)
        for x in (-0.36, 0.36):
            if (i + (x > 0)) % 2:
                k.tie(c.at(x, (y0 + y1) / 2 + 0.04, z - 0.075), (1, 0, 0), (y1 - y0) * 0.4 + 0.014, 3)
            else:
                k.disc(c.at(x, (y0 + y1) / 2, z), (0, 0, 1), 0.016, 0.012, BEAM, 9)
    for x in (-0.455, 0.455):
        a, b = c.hand(x, 0.86)
        k.pole(a, b, 0.03, LOG, 10, 0.05, 0.85)
        for f in (0.02, 0.36, 0.7):
            p = c.on(x, 0.86, f)
            k.pole((p.x, p.y, p.z - 0.86 - 0.1), (p.x, p.y, p.z + 0.06), 0.03, BARK, 9, 0.02)
            k.tie(p, (0, 1, 1), 0.036, 3)
    store(k, c, "Log")
    k.done()


@kit
def TW_StairWood():
    wood("TW_StairWood", 3.0)


@kit
def TW_StairSteepWood():
    wood("TW_StairSteepWood", 2.0)


def wood(name, long):
    """A joiner's stairs: treads let into two boards, thin risers, a square post at the foot."""
    k = K(name)
    c, r = Climb(k, long), k.r
    for s in (-1, 1):
        x0, x1 = sorted((s * 0.425, s * 0.465))
        c.side(x0, x1, 0.27, BEAM, 0.045)
        for i in range(1, STEPS, 2):  # the wedged ends of every other tread
            q = c.nose(i)
            k.box(tuple(map(min, c.at(s * 0.464, q[0] + 0.05, q[1] - 0.034), c.at(s * 0.474, q[0] + 0.12, q[1] - 0.004))),
                  tuple(map(max, c.at(s * 0.464, q[0] + 0.05, q[1] - 0.034), c.at(s * 0.474, q[0] + 0.12, q[1] - 0.004))), WOOD, 0.003)
        post = c.at(s * 0.445, 0.04, 0)
        k.box(post + Vector((-0.045, -0.045, 0)), post + Vector((0.045, 0.045, 1.24)), BEAM, 0.008)
        k.box(post + Vector((-0.058, -0.058, 1.24)), post + Vector((0.058, 0.058, 1.27)), WOOD, 0.008)
        k.turned(post + Vector((0, 0, 1.27)), [(0.02, 0), (0.045, 0.03), (0.05, 0.055), (0.035, 0.09), (0.004, 0.1)], BEAM, 14)
        a, b = c.hand(s * 0.445, 0.86)
        rail(k, a, b, 0.032, 0.022, WOOD)
        n = 6 if long > 2.5 else 5
        for i in range(n):
            p = c.on(s * 0.445, 0.86, (i + 0.75) / n)
            k.box(p + Vector((-0.013, -0.013, -0.84)), p + Vector((0.013, 0.013, -0.012)), BEAM if i % 3 else WOOD, 0.003)
    for i in range(1, STEPS):
        for a, b in ((-0.43, -0.004), (0.0, 0.43)) if i % 4 == 2 else ((-0.43, 0.43),):
            c.tread(i, a, b, 0.034, WOOD, 0.03, 0.008, r.uniform(0, 0.003))
        s, z = c.nose(i)
        if i % 5 != 3:  # some risers were firewood one winter
            k.box(tuple(map(min, c.at(-0.43, s, z - RISE + 0.004), c.at(0.43, s + 0.014, z - 0.03))), tuple(map(max, c.at(-0.43, s, z - RISE + 0.004), c.at(0.43, s + 0.014, z - 0.03))), BEAM, 0.002)
        for x in (-0.36, 0.0, 0.36):
            k.disc(c.at(x + r.uniform(-0.01, 0.01), s + 0.02, z + 0.0005), (0, 0, 1), 0.005, 0.0015, RUST, 7)
    store(k, c, "Wood")
    k.done()


def rail(k, a, b, half, high, sheet):
    """A handrail of a rounded section between two places in the plane across X."""
    way = (b - a).normalized()
    up = Vector((1, 0, 0)).cross(way)
    up = up if up.z > 0 else -up
    ring = [(-half * 0.7, -high), (-half, -high * 0.2), (-half * 0.8, high * 0.6), (0, high), (half * 0.8, high * 0.6), (half, -high * 0.2), (half * 0.7, -high)]
    n = len(ring)
    mid = (a + b) / 2 + up * 0.004  # a hand's wear: it has settled a little between its posts
    rows = [[p + Vector((1, 0, 0)) * u + up * v for u, v in ring] for p in (a, mid, b)]
    flip = Vector((1, 0, 0)).cross(up).dot(way) > 0
    k.grid(lambda i, j: rows[j][(-i if flip else i) % n], n, 2, sheet, True)
    k.poly(rows[0] if flip else rows[0][::-1], sheet)
    k.poly(rows[2][::-1] if flip else rows[2], sheet)


@kit
def TW_StairIron():
    iron("TW_StairIron", 3.0)


@kit
def TW_StairSteepIron():
    iron("TW_StairSteepIron", 2.0)


def iron(name, long):
    """Two channels and trays of plate, one of them off another ship, with pipe to hold on to."""
    k = K(name)
    c, r = Climb(k, long), k.r
    for s in (-1, 1):
        web = sorted((s * 0.452, s * 0.46))
        c.side(web[0], web[1], 0.2, RUST, 0.03)
        for over in (0.03, -0.17 / math.cos(math.radians(c.lean)) + 0.03):  # the channel's lips
            a, b = c.at(s * 0.43, 0.02, max(0.012, RISE + over)), c.at(s * 0.43, long - c.go, min(HIGH, HIGH + over) - 0.006)
            if over < 0:
                a = c.at(s * 0.43, 0.02 + (0.0 if RISE + over > 0 else -(RISE + over) * long / HIGH), max(0.012, RISE + over))
            flat(k, a, b, 0.022, 0.005, RUST)
        for i in range(1, STEPS):
            q = c.nose(i)
            k.bolts([c.at(s * 0.462, q[0] + c.go * f, q[1] - 0.035) for f in (0.3, 0.75)], (s, 0, 0), 0.01, GREY)
        a, b = c.hand(s * 0.445, 0.88)
        foot = c.at(s * 0.445, 0.05, 0)
        k.tube([foot, foot + Vector((0, 0, a.z - 0.09)), foot + Vector((0, -0.02, a.z - 0.03)), a + (b - a) * 0.05, b], 0.021, ZINC if s > 0 else GREY, 10, True)
        k.disc(foot + Vector((0, 0, 0.006)), (0, 0, 1), 0.05, 0.012, IRON, 14)
        low0, low1 = a - Vector((0, 0, 0.42)), b - Vector((0, 0, 0.42))
        k.tube([low0, low1], 0.013, GREY, 8, True)
        for f in (0.38, 0.72, 0.985):
            p = c.on(s * 0.445, 0.88, f)
            k.tube([p + Vector((0, 0, -0.9)), p], 0.017, RUST, 8, True)
            k.disc(p, (0, 1, 1), 0.027, 0.03, GREY, 10)
    for i in range(1, STEPS):
        what = ZINC if i in (4, 9) else IRON
        s, z = c.nose(i)
        c.tread(i, -0.45, 0.45, 0.006, what, 0.02, 0.002)
        lip = (c.at(-0.45, s - 0.02, z - 0.042), c.at(0.45, s - 0.014, z))
        k.box(tuple(map(min, *lip)), tuple(map(max, *lip)), what, 0.001)
        for row in range(2 if c.go < 0.2 else 3):  # raised bars, turned about like chequer plate's
            for j in range(11):
                p = c.at(-0.4 + 0.08 * j + 0.04 * (row % 2), s + 0.02 + 0.07 * row, z + 0.0015)
                t = 1 if (j + row) % 2 else -1
                e = Vector((0.021, 0.021 * t, 0))
                k.tube([p - e, p + e], 0.0035, GREY if r.random() < 0.7 else what, 4)
    store(k, c, "Iron")
    k.done()


def flat(k, a, b, half, thick, sheet):
    """A strip `half` to each side across X, lying along a slope."""
    x, up = Vector((half, 0, 0)), Vector((1, 0, 0)).cross((b - a).normalized()) * thick
    up = up if up.z > 0 else -up
    q = [a - x, a + x, b + x, b - x]
    if (q[1] - q[0]).cross(q[2] - q[1]).dot(up) < 0:
        q = q[::-1]
    k.poly([p + up for p in q], sheet)
    k.poly([p for p in q[::-1]], sheet)
    for i in range(4):
        j = (i + 1) % 4
        k.poly([q[i], q[j], q[j] + up, q[i] + up], sheet)


@kit
def TW_StairWhite():
    white("TW_StairWhite", 3.0)


@kit
def TW_StairSteepWhite():
    white("TW_StairSteepWhite", 2.0)


def white(name, long):
    """The Concord's: closed underneath, a stone edge on every step, a gold line and a glass side."""
    k = K(name)
    c = Climb(k, long)
    for s in (-1, 1):
        x0, x1 = sorted((s * 0.42, s * 0.47))
        pts = [(0.0, 0.0), (0.0, RISE + 0.05), (long - c.go, HIGH), (long, HIGH), (long, 0.0)]  # down to the floor: a cupboard under them
        a, b = [c.at(x0, *p) for p in pts], [c.at(x1, *p) for p in pts]
        k.poly(a[::-1], WHITE)
        k.poly(b, WHITE)
        for i in range(5):
            j = (i + 1) % 5
            k.poly([a[i], a[j], b[j], b[i]], WHITE)
        flat(k, c.at(s * 0.445, 0.0, RISE + 0.051), c.at(s * 0.445, long - c.go, HIGH), 0.013, 0.004, GOLD)
        a, b = c.hand(s * 0.445, 0.84)
        k.tube([c.at(s * 0.445, 0.02, RISE), a, b], 0.02, GREY, 12, True)
        k.disc(c.at(s * 0.445, 0.02, RISE + 0.3), (0, 0, 1), 0.027, 0.02, GOLD, 14)
        lo, hi = a - Vector((0, 0, 0.72)), b - Vector((0, 0, 0.72))
        g = [lo + Vector((0, -0.03, 0)), hi, b - Vector((0, 0, 0.05)), a + Vector((0, -0.03, -0.02))]
        for off, turn in ((0.004, False), (-0.004, True)):
            q = [p + Vector((off, 0, 0)) for p in g]
            k.poly(q[::-1] if turn else q, GLASS)
        for f in (0.33, 0.67, 0.99):
            p = c.on(s * 0.445, 0.84, f)
            k.box(p + Vector((-0.011, -0.011, -0.8)), p + Vector((0.011, 0.011, -0.01)), GREY, 0.003)
        doors = [d for d in ((long * 0.52, long * 0.75), (long * 0.76, long * 0.985))]
        for d0, d1 in doors:  # the cupboard's doors, a shadow line round each
            top = min(d0 * HIGH / long - 0.12, 2.4)
            y0, y1 = sorted((c.at(0, d0, 0).y, c.at(0, d1, 0).y))
            q = sorted((s * 0.4705, s * 0.474))
            k.box((q[0], y0, 0.1), (q[1], y1, top), DARK, 0)
            q = sorted((s * 0.472, s * 0.482))
            k.box((q[0], y0 + 0.008, 0.108), (q[1], y1 - 0.008, top - 0.008), WHITE, 0.004)
            k.disc((s * 0.485, y1 - 0.05, 0.95), (1, 0, 0), 0.014, 0.012, GOLD, 14)
    for i in range(1, STEPS):
        s, z = c.nose(i)
        c.tread(i, -0.42, 0.42, 0.03, WHITE, 0.02, 0.005)
        k.box(tuple(map(min, c.at(-0.42, s + 0.012, z - RISE), c.at(0.42, s + 0.03, z - 0.03))), tuple(map(max, c.at(-0.42, s + 0.012, z - RISE), c.at(0.42, s + 0.03, z - 0.03))), GREY, 0)
        for j in range(3):  # rubber let into the edge
            q = (c.at(-0.38, s + 0.004 + 0.016 * j, z), c.at(0.38, s + 0.013 + 0.016 * j, z + 0.002))
            k.box(tuple(map(min, *q)), tuple(map(max, *q)), RUBBER, 0)
    y = -long / 2
    k.box((-0.42, y + 0.004, 0.0), (0.42, y + 0.03, HIGH - 0.02), WHITE, 0.004)
    for z in (0.6, 1.4, 2.2):
        k.box((-0.4, y + 0.0, z), (0.4, y + 0.01, z + 0.012), DARK, 0)
    k.done()


# ---- the rail round the hole ----
def edge(k, sheet, bevel=0.004):
    """The board that hides the floor's cut side."""
    k.box((-0.5, -0.004, -0.215), (0.5, 0.024, 0.012), sheet, bevel)


@kit
def TP_Rail_Log():
    k = K("TP_Rail_Log")
    k.pole((-0.5, 0.01, -0.09), (0.5, 0.01, -0.09), 0.085, LOG, 12)
    for x in (-0.44, 0.44):
        k.pole((x, -0.05, 0), (x, -0.05, 1.0 + 0.04 * (x > 0)), 0.036, BARK, 10, 0.02, 0.9)
    for z, w in ((0.92, 0.03), (0.5, 0.024)):
        k.pole((-0.5, -0.05, z), (0.5, -0.05, z + 0.015), w, LOG, 10, 0.03)
        for x in (-0.44, 0.44):
            k.tie((x, -0.05, z + 0.007), (1, 0, 0), w + 0.01, 3)
    for i in range(7):  # cane between, not quite upright
        x = -0.36 + 0.12 * i
        k.pole((x, -0.05, 0.0), (x + k.r.uniform(-0.03, 0.03), -0.05, 0.9), 0.012, BARK if i % 3 else LOG, 7, 0.02)
    k.done()


@kit
def TP_Rail_Wood():
    k = K("TP_Rail_Wood")
    edge(k, BEAM)
    for x in (-0.455, 0.455):
        k.box((x - 0.04, -0.09, 0), (x + 0.04, -0.01, 1.0), BEAM, 0.007)
        k.box((x - 0.05, -0.1, 1.0), (x + 0.05, 0.0, 1.025), WOOD, 0.007)
    k.box((-0.415, -0.085, 0.88), (0.415, -0.015, 0.925), WOOD, 0.013)
    k.box((-0.415, -0.07, 0.09), (0.415, -0.03, 0.13), BEAM, 0.005)
    for i in range(6):
        x = -0.35 + 0.14 * i
        k.turned((x, -0.05, 0.13), [(0.016, 0), (0.016, 0.1), (0.021, 0.12), (0.012, 0.15), (0.022, 0.28), (0.013, 0.5), (0.02, 0.56), (0.012, 0.59), (0.016, 0.62), (0.016, 0.75)], WOOD if i % 4 else BEAM, 10)
    k.done()


@kit
def TP_Rail_Iron():
    k = K("TP_Rail_Iron")
    edge(k, RUST, 0.002)
    for x in (-0.45, 0.45):
        k.tube([(x, -0.05, 0), (x, -0.05, 1.0)], 0.02, GREY, 10, True)
        k.box((x - 0.05, -0.1, 0), (x + 0.05, 0.0, 0.01), IRON, 0.002)
        k.bolts([(x + a, -0.05 + b, 0.011) for a in (-0.034, 0.034) for b in (-0.034, 0.034)], (0, 0, 1), 0.008, GREY)
        for z in (0.98, 0.52):
            k.disc((x, -0.05, z), (1, 0, 0), 0.029, 0.05, GREY, 12)
    k.tube([(-0.5, -0.05, 0.98), (0.5, -0.05, 0.98)], 0.021, ZINC, 10, True)
    k.tube([(-0.5, -0.05, 0.52), (0.5, -0.05, 0.52)], 0.014, RUST, 9, True)
    k.box((-0.49, -0.036, 0.012), (0.49, -0.031, 0.13), IRON, 0.001)
    k.bolts([(x, -0.037, 0.07) for x in (-0.38, 0.0, 0.38)], (0, -1, 0), 0.009, GREY)
    m = [(-0.42 + 0.093 * i, 0.55 + 0.4 * (i % 2)) for i in range(10)]  # fence wire laced between the pipes
    k.tube([(x, -0.05 + 0.012 * (i % 2), z) for i, (x, z) in enumerate(m)], 0.004, ZINC, 5)
    k.tube([(x, -0.045 - 0.012 * (i % 2), 1.5 - z) for i, (x, z) in enumerate(m)], 0.004, ZINC, 5)
    k.done()


@kit
def TP_Rail_White():
    k = K("TP_Rail_White")
    edge(k, WHITE)
    k.box((-0.5, -0.09, 0.0), (0.5, -0.01, 0.09), WHITE, 0.008)
    k.box((-0.5, -0.0925, 0.05), (0.5, -0.0885, 0.058), GOLD, 0)
    for y, turn in ((-0.056, False), (-0.044, True)):
        q = [(-0.44, y, 0.09), (0.44, y, 0.09), (0.44, y, 0.9), (-0.44, y, 0.9)]
        k.poly(q[::-1] if turn else q, GLASS)
    for x in (-0.46, 0.46):
        k.box((x - 0.016, -0.066, 0.09), (x + 0.016, -0.034, 0.93), GREY, 0.004)
        k.disc((x, -0.05, 0.2), (0, 0, 1), 0.026, 0.014, GOLD, 14)
    k.box((-0.5, -0.08, 0.93), (0.5, -0.02, 0.965), WHITE, 0.012)
    k.done()
