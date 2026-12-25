"""What stands and drives in the city's better streets, shared by every district that has avenues (docs/design/city-estates.md): cars, the
gutter and the crossing, a planted bed down the middle, a fountain, cafe tables. Names start with AV_. Metres, front to -Y, except cars:
they look along +X."""
import math
import random

import detail
from core_kit import bush, run
from kit import Mesh

TAU = math.tau


def smooth(a, b, t):
    t = min(1.0, max(0.0, (t - a) / (b - a)))
    return t * t * (3 - 2 * t)


def car(kind):
    """An electric car: a rounded shell in one paint, one dark band of glass all round, wheels half behind their covers. Three sizes."""
    m = Mesh()
    L, W, H, hood, tail = ((1.78, .8, 1.52, .5, .22), (2.32, .9, 1.4, .72, .56), (2.45, .95, 2.05, .3, .04))[kind]
    axle = L - .62
    n = (44, 24, 12, 7)[detail.LOD]

    def shape(x):  # half width, belt height, roof height at this station; x from -1 (back) to 1 (front)
        end = .5 + .5 * (1 - abs(x) ** 7) ** .55
        belt = (.88 if kind < 2 else 1.02) - (.24 if kind < 2 else .16) * smooth(.35, 1.0, x) - .07 * smooth(.55, 1, -x) - .06 * smooth(.9, 1, abs(x))
        up = smooth(1.0 - .1, 1.0 - hood, x) * smooth(-1.0 + .02, -1.0 + tail + .04, x)
        return W * end, belt, belt + (H - belt) * up

    def section(x):
        w, belt, top = shape(x)
        g = max(0.0, (top - belt) / (H - .88))
        lift = .1 * smooth(.86, 1, abs(x))
        return [(w * .88, .2 + lift), (w * .97, .27 + lift), (w * .995, .4), (w, .55), (w * .99, belt - .1), (w * .965, belt - .02), (w * .93, belt + .012), (w * (.93 - .07 * g), belt + .012 + (top - belt) * .35),
                (w * (.93 - .17 * g), belt + .012 + (top - belt) * .75), (w * (.89 - .22 * g), belt + (top - belt) * .93 + .014), (w * (.76 - .2 * g), top + .022), (w * .36, top + .04), (0, top + .045)]
    pose = [math.sin((-.5 + i / n) * math.pi) * .9995 for i in range(n + 1)]
    secs = [section(x) for x in pose]
    K = 12

    def look(u, v):
        """What a patch of the shell is: 0 paint, 1 glass, 2 a wheel's opening, 3 the dark sill."""
        i, k = min(n - 1, int(u * n)), int(v * K)
        x = (pose[i] + pose[i + 1]) / 2
        z = (secs[i][k][1] + secs[i][k + 1][1]) / 2
        if k < 5 and min(math.hypot(x * L - axle, z - .32), math.hypot(x * L + axle, z - .32)) < .37:
            return 2
        g = shape(x)[2] - shape(x)[1]
        slope = abs(shape(pose[i + 1])[2] - shape(pose[i])[2]) / max(.001, (pose[i + 1] - pose[i]) * L)
        if (k in (6, 7, 8) and g > .13) or (k >= 9 and slope > .26 and g > .08):
            return 1
        return 3 if k == 0 else 0
    for s in (-1, 1):
        def skin(u, v, s=s):
            i, k = round(u * n), round(v * K)
            x, z = pose[i] * L, secs[i][k][1]
            for c in (-axle, axle):  # the shell's edge follows the round opening for the wheel
                d = math.hypot(x - c, z - .32)
                if k <= 5 and .3 < d < .44:
                    x, z = c + (x - c) * .37 / d, .32 + (z - .32) * .37 / d
            return x, s * secs[i][k][0], z
        for what, mat in ((0, "AV_PAINT"), (1, "AV_GLASS"), (3, "VN_DARKM")):
            if s < 0:
                m.grid(skin, n, K, mat, keep=lambda u, v, w=what: look(u, v) == w)
            else:  # the other way about, so that it faces out
                m.grid(lambda u, v: skin(1 - u, v), n, K, mat, keep=lambda u, v, w=what: look(1 - u, v) == w)
    for x, i in ((-1, 0), (1, n)):  # both ends
        pts = [(x * L, y, z) for y, z in secs[i]] + [(x * L, -y, z) for y, z in secs[i][-2::-1]]
        m.face(pts if x > 0 else pts[::-1], "AV_PAINT")
    m.box(-L * .93, L * .93, -W * .88, W * .88, .16, .24, "VN_DARKM")
    for x in (-axle, axle):
        for s in (-1, 1):
            y = s * (W - .03)
            m.tube([(x, y - s * .2, .32), (x, y, .32)], .32, "AV_TYRE", 32)
            detail.turned(m, x, y, .32, [(.0, 0), (.32, 0)], "AV_TYRE", 32, "y")
            prof = [(.235, 0), (.235, .012), (.2, .02), (.19, .008), (.07, .016), (.06, .03), (0, .032)]
            detail.turned(m, x, y, .32, prof if s < 0 else [(p, -q) for p, q in prof][::-1], "VN_MIRROR", 28, "y")
            m.tube([(x, y - s * .55, .34), (x, y - s * .04, .34)], .4, "AV_TYRE", 20)  # the wheelhouse
            if detail.LOD < 2:  # the arch round it
                m.tube([(x + .385 * math.cos(math.radians(-14 + 208 * q / 18)), s * W * .985, .32 + .385 * math.sin(math.radians(-14 + 208 * q / 18))) for q in range(19)], .028, "VN_DARKM", 6)
                for q in range(5):
                    b = TAU * q / 5
                    m.tube([(x + .08 * math.cos(b), y + s * .02, .32 + .08 * math.sin(b)), (x + .19 * math.cos(b), y + s * .018, .32 + .19 * math.sin(b))], .012, "VN_DARKM", 5)
    if detail.LOD < 3:
        for s in (-1, 1):  # lights in thin strips, plates, doors, mirrors
            a, b = shape(.93), shape(-.95)
            detail.bevel_box(m, L * .945 - .06, L * .945 + .03, s * W * .5 - .17, s * W * .5 + .17, .58, .645, "HEADLAMP", .015)
            detail.bevel_box(m, -L * .975 - .02, -L * .975 + .05, s * W * .55 - .2, s * W * .55 + .2, .68, .74, "TAILLAMP", .012)
            for x in ((-.22, .3) if kind != 1 else (-.44, -.02, .4)):
                pts = [(x * L, s * (p[0] + .002), p[1]) for p in section(x)[1:10]]
                m.tube(pts, .007, "VN_DARKM", 4)
            for x in ((.18,) if kind != 1 else (-.1, .3)):
                w, belt, _ = shape(x)
                detail.bevel_box(m, x * L - .09, x * L + .09, s * (w + .004) - .012, s * (w + .004) + .012, belt - .13, belt - .1, "VN_MIRROR", .005)
            w, belt, _ = shape(.42)
            detail.bevel_box(m, .42 * L - .06, .42 * L + .06, s * (w + .1) - .08, s * (w + .1) + .08, belt + .03, belt + .16, "AV_PAINT", .03)
            m.tube([(.42 * L, s * (w - .05), belt), (.42 * L, s * (w + .06), belt + .06)], .02, "VN_DARKM", 6)
        for x in (L * .985, -L * .99):
            m.box(x - .02, x + .02, -.26, .26, .36, .47, "VN_PAPER")
            m.box(x - .015, x + .015, -.6, .6, .26, .32, "VN_DARKM")
    if detail.LOD < 2:  # wipers, roof fin, charge flap
        w, belt, top = shape(.5)
        m.tube([(L * .66, .1, shape(.66)[1] + .08), (L * .6, .5, shape(.6)[1] + .16)], .008, "VN_DARKM", 4)
        m.face([(-L * .55, 0, shape(-.55)[2] + .04), (-L * .42, 0, shape(-.42)[2] + .04), (-L * .55, 0, shape(-.55)[2] + .15)], "VN_DARKM")
    return m


def gutter():
    """6 m of the street's edge: three rows of dark setts laid in a hollow, an iron grate at one end. y = 0 is the kerb, the road lies to -y."""
    r = random.Random(12)
    m = Mesh()
    if detail.LOD > 1:
        m.face([(-3, -.5, .012), (3, -.5, .012), (3, 0, .008), (-3, 0, .008)], "VN_SETT")
        return m
    for row, y in enumerate((-.5, -.34, -.18)):
        x = -3 + (.1 if row % 2 else 0)
        while x < 2.99:
            w = min(r.uniform(.17, .24), 3 - x)
            if row and 1.9 < x + w / 2 < 2.55:
                x += w
                continue
            z = .022 - (.012 if row == 1 else .004 if row == 2 else 0) + r.uniform(-.003, .003)
            detail.bevel_box(m, x + .006, x + w - .006, y + .006, y + .15, -.03, z, "VN_SETT", .008, (r.uniform(.75, 1.15),) * 3)
            x += w
    m.box(1.9, 2.55, -.35, -.02, -.03, .0, "VN_DARKM")
    for k in range(9):
        x = 1.95 + .065 * k
        m.box(x, x + .03, -.33, -.04, .0, .02, "IRON")
    for y in (-.35, -.05):
        m.box(1.9, 2.55, y, y + .03, 0, .022, "IRON")
    return m


def crossing():
    """One white stone bar of a crossing and the dark one beside it, 1 m along the street by 3.4 m, let into the road; studs at both ends."""
    r = random.Random(4)
    m = Mesh()
    for i in range(5):
        a, b = -1.7 + .68 * i, -1.7 + .68 * (i + 1)
        k = r.uniform(.8, 1.1)
        detail.bevel_box(m, a + .006, b - .006, -.27, .27, -.03, .016, "VN_WHITE", .008, (k, k, k * .96)) if detail.LOD < 2 else m.box(a, b, -.27, .27, 0, .016, "VN_WHITE")
    for x in (-1.85, 1.85):
        detail.turned(m, x, 0, .0, [(.05, 0), (.05, .014), (.03, .02), (0, .021)], "VN_GOLD", 10)
    return m


def lane_mark():
    """A 3 m dash of worn white between two rows of pale setts."""
    m = Mesh()
    r = random.Random(9)
    n = (12, 6, 1, 1)[detail.LOD]
    for i in range(n):
        a = -1.5 + 3 * i / n
        k = r.uniform(.7, 1.1)
        m.box(a + .006, a + 3 / n - .006, -.07, .07, -.01, .014, "VN_WHITE", (k, k, k * .95))
    return m


def median(end):
    """6 m of the bed down the middle of a wide street: a kerb of rounded stone, clipped hedge, taller tufts, ground cover, a drip line."""
    r = random.Random(60 + end)
    m = Mesh()
    x1 = 3.0 if not end else 2.2
    prof = [(-1.02, 0), (-1.02, .3), (-.99, .36), (-.93, .39), (-.84, .39), (-.79, .36), (-.78, .26)]
    for s in (-1, 1):
        for (ya, za), (yb, zb) in zip(prof, prof[1:]):
            q = [(-3, s * ya, za), (x1, s * ya, za), (x1, s * yb, zb), (-3, s * yb, zb)]
            m.face(q if s > 0 else q[::-1], "VN_BONE")
        for x in (-2, 0, 2):
            m.box(x - .006, x + .006, s * 1.022 - .003, s * 1.022 + .003, 0, .37, "VN_DARKM")
    if end:  # a half-round nose
        n = (16, 10, 6, 4)[detail.LOD]
        m.grid(lambda u, v: (x1 - prof[round(v * 6)][0] * math.sin(math.pi * u), prof[round(v * 6)][0] * math.cos(math.pi * u), prof[round(v * 6)][1]), n, 6, "VN_BONE")
        m.grid(lambda u, v: (x1 + .8 * v * math.sin(math.pi * u), -.8 * v * math.cos(math.pi * u), .27), n, 1, "SOIL")
    m.face([(-3, -.8, .27), (x1, -.8, .27), (x1, .8, .27), (-3, .8, .27)], "SOIL")
    for i in range(10):
        x = -2.7 + (x1 + 2.4) * i / 9
        for y in (-.5, .5):
            bush(m, r, x, y, .27, .4, .26, r.uniform(.42, .55), 210, .075)
    for i in range(5):
        bush(m, r, r.uniform(-2.7, x1 - .3), r.uniform(-.1, .1), .3, .35, .3, r.uniform(.8, 1.3), 260, .11)
    if detail.LOD < 2:
        for y in (-.72, .72):
            m.tube([(-3, y, .29), (x1, y, .29)], .009, "CABLE", 5)
    return m


def fountain():
    """The Concord's star in orbit over a stone basin: three bronze rings about a ball, water running down two bowls into a round pool."""
    m = Mesh()
    n = 56
    T = detail.turned
    T(m, 0, 0, 0, [(4.6, 0), (4.6, .13), (4.55, .15), (4.1, .15), (4.1, .29), (4.05, .31), (3.66, .31)], "VN_BONE", n)
    T(m, 0, 0, 0, [(3.7, .3), (3.7, .62), (3.76, .68), (3.8, .76), (3.76, .82), (3.6, .85), (3.36, .85), (3.28, .82), (3.24, .76), (3.24, .1), (0, .1)], "VN_BONE", n)
    T(m, 0, 0, 0, [(3.25, .66), (0, .661)], "WATER", n)
    T(m, 0, 0, 0, [(1.05, .1), (1.05, .7), (.95, .78), (.5, .9), (.36, 1.1), (.34, 1.5), (.5, 1.62), (1.5, 1.86), (1.72, 1.98), (1.76, 2.06), (1.68, 2.1), (1.5, 2.04), (.4, 1.9), (0, 1.88)], "VN_BONE", n)
    T(m, 0, 0, 0, [(1.55, 2.055), (0, 2.056)], "WATER", n)
    T(m, 0, 0, 0, [(.32, 1.9), (.24, 2.1), (.2, 2.6), (.28, 2.72), (.86, 2.86), (.98, 2.94), (.96, 3.0), (.86, 2.98), (.2, 2.9), (0, 2.9)], "VN_STATUE", 40)
    T(m, 0, 0, 0, [(.84, 2.962), (0, 2.963)], "WATER", 40)
    T(m, 0, 0, 0, [(.13, 2.9), (.1, 3.1), (.16, 3.2), (.16, 3.26), (.07, 3.36), (.06, 3.7), (.12, 3.78), (0, 3.8)], "VN_GOLD", 24)
    # Armillary: three rings, a ball, eight rays.
    c, k = 4.75, (48, 28, 14, 8)[detail.LOD]
    for tilt, turn, rad, t in ((.0, 0, 1.0, .05), (1.1, .5, .86, .042), (-.75, 2.0, .74, .036)):
        pts = []
        for i in range(k + 1):
            a = TAU * i / k
            x, y, z = rad * math.cos(a), rad * math.sin(a) * math.sin(tilt), rad * math.sin(a) * math.cos(tilt)
            pts.append((x * math.cos(turn) - y * math.sin(turn), x * math.sin(turn) + y * math.cos(turn), c + z))
        m.tube(pts, t, "VN_GOLD", 10)
    T(m, 0, 0, c - .26, [(0, 0), (.1, .02), (.2, .1), (.26, .26), (.2, .42), (.1, .5), (0, .52)], "VN_GOLD", 24)
    for i in range(8):
        a = TAU * i / 8
        far = .62 if i % 2 == 0 else .42
        m.tube([(.2 * math.cos(a), 0, c + .2 * math.sin(a)), (far * math.cos(a), 0, c + far * math.sin(a))], [.05, .004], "VN_GOLD", 8)
    # Water that falls: thin sheets with gaps, from both lips.
    for rad, top, low, count in ((1.74, 2.06, .67, 22), (.97, 2.97, 2.06, 14)):
        for i in range(count if detail.LOD < 3 else 0):
            a = TAU * i / count
            wide = .09 + .05 * math.sin(i * 2.7)
            f = lambda u, v: ((rad + .02 + .16 * v ** .5) * math.cos(a + (u - .5) * wide * 2 / rad * (1 - .5 * v)), (rad + .02 + .16 * v ** .5) * math.sin(a + (u - .5) * wide * 2 / rad * (1 - .5 * v)), top + (low - top) * v * v)
            m.grid(f, 2, 8 if detail.LOD < 2 else 3, "VN_LENS")
    # Medals round the pool's wall, lamps under water, coins nobody took.
    for i in range(12):
        a = TAU * (i + .5) / 12
        x, y = 3.77 * math.cos(a), 3.77 * math.sin(a)
        if detail.LOD < 2:
            m.tube([(x + .13 * -math.sin(a) * math.cos(q * TAU / 12), y + .13 * math.cos(a) * math.cos(q * TAU / 12), .55 + .13 * math.sin(q * TAU / 12)) for q in range(13)], .016, "VN_GOLD", 5)
        T(m, 2.7 * math.cos(a), 2.7 * math.sin(a), .55, [(.1, 0), (.1, .08), (.07, .1), (0, .11)], "LAMPGLASS", 12)
    r = random.Random(5)
    m.hulls = [[round(c2, 2) for z in (0, h) for i in range(8) for c2 in (q * math.cos(TAU * i / 8), q * math.sin(TAU * i / 8), z)] for q, h in ((4.1, .3), (3.75, .85), (1.7, 2.1))]
    return m


def cafe_set(kind):
    """A round table under a sunshade or bare, three bronze chairs, cups left on it."""
    r = random.Random(20 + kind)
    m = Mesh()
    T = detail.turned
    T(m, 0, 0, 0, [(.24, 0), (.24, .02), (.05, .05), (.03, .1), (.03, .68), (.1, .71)], "VN_DARKM", 20)
    T(m, 0, 0, .71, [(.36, 0), (.38, .008), (.38, .024), (.36, .03), (0, .03)], "VN_BONE", 28)
    for i in range(3):
        a = TAU * i / 3 + r.uniform(-.3, .3) + .5
        d = r.uniform(.62, .8)
        cx, cy = d * math.cos(a), d * math.sin(a)
        f = a + math.pi + r.uniform(-.35, .35)  # looks at the table
        co, si = math.cos(f), math.sin(f)
        P = lambda u, v, z: (cx + u * co - v * si, cy + u * si + v * co, z)
        T(m, cx, cy, .44, [(.2, 0), (.21, .012), (.2, .03), (.12, .036), (0, .034)], "WICKER", 18)
        for u, v in ((.15, .15), (.15, -.15), (-.16, .15), (-.16, -.15)):
            m.tube([P(u, v, .45), P(u * 1.3, v * 1.2, 0)], .011, "BRONZE", 6)
        m.tube([P(-.16, -.17, .44), P(-.22, -.19, .7), P(-.23, -.1, .86), P(-.235, 0, .89), P(-.23, .1, .86), P(-.22, .19, .7), P(-.16, .17, .44)], .012, "BRONZE", 6)
        for v in (-.08, 0, .08):
            m.tube([P(-.18, v, .46), P(-.232, v, .87)], .008, "BRONZE", 5)
    for i in range(2):
        a = r.uniform(0, TAU)
        T(m, .2 * math.cos(a), .2 * math.sin(a), .742, [(.07, 0), (.075, .008), (.03, .01), (.035, .06), (.032, .062), (0, .02)], "CERAMIC", 16)
    if kind:
        m.tube([(0, 0, .7), (0, 0, 2.55)], .02, "BRONZE", 8)
        n = 8
        for i in range(n):
            a, b = TAU * i / n, TAU * (i + 1) / n
            hang = lambda u, v: ((1.35 * v) * math.cos(a + (b - a) * u) * (1 - .05 * math.sin(math.pi * u) * v), (1.35 * v) * math.sin(a + (b - a) * u) * (1 - .05 * math.sin(math.pi * u) * v), 2.55 - .42 * v ** 1.25 - .02 * math.sin(math.pi * u) * v)
            m.grid(hang, 4 if detail.LOD < 2 else 1, 5 if detail.LOD < 2 else 2, "VN_CRIMSON" if kind == 1 else "VN_SAIL")
            edge = lambda u, v: (*hang(u, 1)[:2], hang(u, 1)[2] - .13 * v - .02 * abs(math.sin(math.pi * u * 2)) * v)
            m.grid(edge, 6 if detail.LOD < 2 else 1, 1, "VN_GOLDPAINT" if kind == 1 else "VN_SAIL")
            m.tube([(0, 0, 2.53), hang(0, .5), hang(0, 1)], .008, "WOOD", 5)
        T(m, 0, 0, 2.55, [(.03, 0), (.045, .03), (.02, .08), (0, .12)], "VN_GOLD", 12)
    return m


PIECES = {"AV_CarA": lambda: car(0), "AV_CarB": lambda: car(1), "AV_Van": lambda: car(2), "AV_Gutter": gutter, "AV_Crossing": crossing, "AV_LaneMark": lane_mark,
          "AV_Median": lambda: median(0), "AV_MedianEnd": lambda: median(1), "AV_Fountain": fountain, "AV_Cafe0": lambda: cafe_set(0), "AV_Cafe1": lambda: cafe_set(1), "AV_Cafe2": lambda: cafe_set(2)}
