"""The white room at the bottom of the great temple: what the round hall was copied from, thirteen metres in radius, made by no hand.

One fine white stone with thin dark joints. Light falls down a well in the middle of the dome on two halves of a mould for one person, and
stands low in the empty niches; the rest lies in the dark. The walls are tall staves written all over. Dust has run together at their feet.
"""
import math

import numpy as np

import order
from shapes import Kit, turn

R, WALL, EYE = 13.0, 4.6, 13.0 * order.EYE / order.ROUND
FLAT = .62  # how far the dome is pressed down
SHUT = .85  # the hole left between the blades of the eye
WELL = 3.0  # how high the light stands over the dome's eye (the lamp hangs in it: TempleGen.cpp)
W = R * math.radians(15)


def soft(k, pts, y, slot="GT_White", gap=.004, e=.022):
    """A panel on the wall plane y with rounded edges: pts run round it as (x, z), counter-clockwise from the room."""
    P = np.array(pts, float)
    c = P.mean(0)
    s = k.shift()
    ring = lambda d, o: [(*(p + (c - p) / np.linalg.norm(c - p) * d)[:1], y - o, (p + (c - p) / np.linalg.norm(c - p) * d)[1]) for p in P]  # noqa: E731
    rows = [ring(gap, -.02)] + [ring(gap + e * (1 - math.cos(a)), e * math.sin(a) - .002) for a in np.linspace(.1, math.pi / 2, 5)]
    k.grid(rows, slot, close_u=True, shift=s)
    k.poly(rows[-1], slot, (0, -1, 0), s)


def rect(x0, z0, x1, z1, r=.0, n=4):
    if not r:
        return [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]
    out = []
    for cx, cz, a in ((x1 - r, z0 + r, -90), (x1 - r, z1 - r, 0), (x0 + r, z1 - r, 90), (x0 + r, z0 + r, 180)):
        out += [(cx + r * math.cos(math.radians(a + 90 * i / n)), cz + r * math.sin(math.radians(a + 90 * i / n))) for i in range(n + 1)]
    return out


def drift(k, x):
    """Dust that lies along the foot of the wall, deeper here and there; it ends alike at both ends, so that it runs on next door."""
    X = np.linspace(-x, x, 41)
    wave = sum(k.rng.uniform(.3, 1) / n * np.sin(2 * math.pi * n * X / (2 * x) + k.rng.uniform(0, 6)) for n in (1, 2, 3, 5, 8))
    end = np.clip((x - abs(X)) / .5, 0, 1)
    wide, tall = .34 + .17 * wave * end, .085 + .035 * wave * end
    T = np.linspace(0, 1, 9)
    k.grid([[(q, -(.02 + .10 * (1 - t) + w * t), .002 + h * (1 - t) ** 2.2) for q, w, h in zip(X, wide, tall)] for t in T[::-1]], "GT_WhiteDust")


def wall_body(k, inner):
    x = W / 2
    k.grid([[(q, .03, z) for q in np.linspace(-x, x, 7)] for z in (0, .5)], "GT_White")
    k.run([(.30, 0), (.22, .012), (.12, .05), (.05, .12), (.012, .22), (0, .34)], -x, x, "GT_White", 16, False)  # floor runs up into wall
    drift(k, x)
    k.foot = len(k.f)
    inner(k)
    k.run([(0, 4.08), (.012, 4.09), (.03, 4.16), (.07, 4.30), (.13, 4.43), (.20, 4.52), (.26, 4.56), (.26, 4.60), (-.03, 4.60)], -x, x, "GT_White", 8, False)
    k.bend(R)
    return k


SIGNS = [[(0, 0, .0018, .012)], [(0, .006, .0018, .006)], [(0, -.006, .0018, .006)], [(0, .008, .0018, .004), (0, -.007, .0018, .004)], [(0, -.010, .0045, .0018), (0, .004, .0018, .008)],
         [(0, .010, .0045, .0018), (0, -.004, .0018, .008)], [(-.003, 0, .0016, .012), (.003, 0, .0016, .012)], [(0, 0, .0045, .0018)]]


def signs(k, at, rows, cols, dx, dz):
    """Lines of small dark signs let into the stone: at(x, z) gives the point and its outward normal. Nobody can read them."""
    s = k.shift()
    for j in range(rows):
        if k.rng.random() < .07:
            continue
        n = cols if k.rng.random() < .7 else k.rng.randint(cols // 3, cols)
        for i in range(n):
            if k.rng.random() < .13:
                continue
            for x, z, w, h in k.rng.choice(SIGNS):
                x, z = (i - (cols - 1) / 2) * dx + x * dz / .036, -j * dz + z * dz / .036
                w, h = w * dz / .036, h * dz / .036
                q = [at(x + u, z + v) for u, v in ((-w, -h), (w, -h), (w, h), (-w, h))]
                nr = np.mean([b for _, b in q], 0)
                k.poly([np.array(p) + nr * .0012 for p, _ in q], "GT_Graphite", nr, s)


def staves(k, broken=False):
    """Eight tall boards of stone with round faces, none standing quite like its neighbour, with darkness between them."""
    x, n = W / 2, 8
    z0, z1 = .33, 4.09
    k.grid([[(q, .16, z) for q in np.linspace(-x, x, 9)] for z in (z0 - .1, z1 + .05)], "GT_Graphite")
    w = 2 * x / n
    off = [k.rng.uniform(-.035, .035) for _ in range(n)]
    off[0] = off[-1] = 0
    bad = 5 if broken else -1
    for i in range(n):
        c, h = -x + (i + .5) * w, w / 2 - .007
        A = np.linspace(-1, 1, 13)
        face = lambda t: -.085 * math.sqrt(max(0, 1 - (.93 * t) ** 2)) + .035 + off[i]  # noqa: E731
        ring = [(c + h * t, face(t)) for t in A]
        side = [(c - h, .16), *ring, (c + h, .16)]
        s = k.shift()
        cuts = sorted([z0, z1] + ([k.rng.uniform(1.2, 3.2)] if k.rng.random() < .5 or i == bad else []))
        for a, b in zip(cuts, cuts[1:]):
            top = [b - .004] * len(side)
            if i == bad and b == z1:
                break
            if i == bad:
                top = [b - .10 + .16 * k.rng.random() + .12 * q / len(side) for q in range(len(side))]
            a += .004
            e = .006
            inn = [(px + (c - px) * e / h, py + e) for px, py in side]
            k.grid([[(*p, a) for p in inn], [(*p, a + e) for p in side], [(*p, .5 * (a + b)) for p in side], [(*p, t - e) for p, t in zip(side, top)], [(*p, t) for p, t in zip(inn, top)]], "GT_White", shift=s)
            for zz, up in ((a, -1), (None, 1)):
                pts = [(*p, zz if zz else t) for p, t in zip(inn, top)]
                if up > 0:
                    m = (c, .10, float(np.mean(top)) - (.05 if i == bad else 0))
                    k.grid([pts, [m] * len(pts)], "GT_White", shift=s)
                else:
                    k.poly(pts, "GT_White", (0, 0, up), s)
        if i in ((1, 2, 4, 6) if not broken else (0, 3, 4, 7)):
            def at(u, v, c=c, face=face, h=h):
                t = u / h
                d = (face(t + .01) - face(t - .01)) / (.02 * h)
                nr = np.array([d, -1, 0]) / math.hypot(d, 1)
                return (c + u, face(t), v), nr
            z = k.rng.uniform(2.9, 3.7)
            signs(k, lambda u, v: at(u, v + z), k.rng.randint(28, 58), 11, .029, .036)
    if broken:  # what came off lies at the foot
        for q, (px, py, yaw, l, h) in enumerate(((.42, -.62, 24, .62, .17), (.86, -.34, -50, .36, .15), (.10, -.42, 71, .20, .11), (.60, -1.05, 8, .12, .07), (.98, -.86, 40, .08, .05))):
            c_ = Kit("bit", q)
            c_.box(-l / 2, -h * .9, 0, l / 2, h * .9, h * .55, "GT_White", .012 + .01 * q, "b")
            c_.v = [(a + .05 * math.sin(9 * b + q), b * (1 + .22 * math.sin(5 * a + q)), c * (1 + .3 * math.sin(4 * a + 2 * q))) for a, b, c in c_.v]
            k.join(c_, turn(yaw, px, py, .002))


def wall(letter=""):
    k = Kit("GT_WhiteWall" + letter)
    return wall_body(k, lambda k: staves(k, letter == "_B"))


def lips(k, hole, n, step, deep):
    """Thin round lips one behind the other, wider and further out each time, like a mouth that grew."""
    prof = [(-.02, -.5), (-.02, -.10), (-.012, -.06)]
    for i in range(n):
        a, o = i * step, deep * math.sin(math.pi * (i + .7) / (n + .4))
        prof += [(a + step * .10, o - .035), (a + step * .16, o + .004), (a + step * .32, o + .028), (a + step * .55, o + .034), (a + step * .80, o + .018), (a + step * .94, o - .012)]
    order.sweep(k, hole, prof + [(n * step + .01, -.01)], "GT_White")


def rack():
    """An empty niche where the copy upstairs has its statues: something stood here, held at the back by two rings, in its own low light."""
    k = Kit("GT_WhiteRack")

    def inner(k):
        x = W / 2
        hole = order.niche_hole(1.5, .62, 3.0)
        order.holed(k, -x, .62, x, 4.10, [(a, z) for a, z in hole], "GT_White")
        for a0, a1 in ((-x, -.75), (-.75, .75), (.75, x)):
            k.grid([[(a, 0, z) for a in (a0, a1)] for z in (.34, .62)], "GT_White")
        order.sweep(k, hole, [(0, -.06), (.01, -.02), (.03, .02), (.055, .034), (.08, .03), (.095, .0), (.105, .0), (.12, .03), (.15, .046), (.18, .036), (.20, .0), (.21, .0), (.225, .02), (.25, .03), (.28, .02), (.30, 0)], "GT_White")
        r, h, z0 = .75, 3.0, .62
        a = np.linspace(math.pi, 0, 49)
        rr = lambda t: r - .018 * (1 - abs(math.sin(8 * t)) ** .6)  # noqa: E731  (thin ribs down its back)
        k.grid([[(rr(t) * math.cos(t), rr(t) * math.sin(t), z) for t in a] for z in np.linspace(z0, z0 + h - r, 5)], "GT_White")
        k.grid([[(rr(t) * math.cos(t) * math.cos(e), rr(t) * math.sin(t) * math.cos(e), z0 + h - r + r * math.sin(e)) for t in a] for e in np.linspace(0, math.pi / 2, 10)], "GT_White")
        k.poly([(rr(t) * math.cos(t), rr(t) * math.sin(t), z0) for t in a], "GT_White", (0, 0, 1))
        k.grid([[((r - .03) * math.cos(t), (r - .03) * math.sin(t), q) for t in a] for q in (z0 + .012, z0 + .030)], "GT_WhiteGlow")
        for sx in (-1, 1):  # two worn hollows' rims where feet stood
            k.tube([(sx * .15 + .055 * math.cos(t), .34 + .13 * math.sin(t), z0 + .001) for t in np.linspace(0, 2 * math.pi, 25)], .006, "GT_Graphite", 6)
        for z in (1.32, 2.12):
            k.tube([(.46 * math.cos(t), .30 + .30 * math.sin(t), z) for t in np.linspace(-.35, math.pi + .35, 24)], [.012 + .018 * math.sin(math.pi * i / 23) for i in range(24)], "GT_Graphite", 10)
            k.tube([(0, .60, z), (0, .74, z)], .04, "GT_White", 12)
        for sx in (-1, 1):
            signs(k, lambda u, v, sx=sx: ((sx * 1.38 + u, 0, 3.4 + v), np.array([0., -1, 0])), 64, 13, .029, .036)
    return wall_body(k, inner)


def way_hole():
    return [(-1.0, 0), (-1.0, 1.0), (-1.0, 2.0)] + [(-math.cos(a), 2.0 + math.sin(a)) for a in np.linspace(0, math.pi, 21)][1:-1] + [(1.0, 2.0), (1.0, 1.0), (1.0, 0)]


def door():
    k = Kit("GT_WhiteDoor")

    def inner(k):
        x = W / 2
        order.holed(k, -x, 0, x, 4.10, way_hole(), "GT_White")
        lips(k, way_hole(), 5, .128, .20)
    return wall_body(k, inner)


def way():
    """A metre of the way in, behind the lips: smooth, with a rib at every half metre. Here the temple's own stone has ended."""
    k = Kit("GT_WhiteWay2")
    hole = way_hole()
    prof = [(-.006, .5)]
    for y in (.25, -.25):
        prof += [(-.006, y + .19), (.0, y + .17), (.0, y + .06), (-.03, y + .045), (-.05, y + .02), (-.05, y - .02), (-.03, y - .045), (.0, y - .06), (.0, y - .17), (-.006, y - .19)]
    o = np.array(hole)
    c = np.array([0, 1.6])
    rows = [[(*(p + (p - c) / np.linalg.norm(p - c) * a)[:1], y, max(0, (p + (p - c) / np.linalg.norm(p - c) * a)[1])) for p in o] for a, y in prof + [(-.006, -.5)]]
    k.grid(rows, "GT_White")
    for y, ny in ((-.5, -1), (.5, 1)):
        k.grid([[(x, y, z) for x, z in hole], [(x + (x - 0) / 1.6 * .7, y, z + max(0, z - 1.6) / 1.6 * .7) for x, z in hole]], "GT_White", flip=ny < 0)
    k.box(-.998, -.5, -.55, .998, .5, 0, "GT_White", .006, "b")
    return k


def door_foot_cut(k):
    """Neither cove nor dust crosses a doorway."""
    foot = [k.slots.index(n) for n in ("GT_White", "GT_WhiteDust")]
    keep = [i for i, f in enumerate(k.f) if not (k.slot[i] in foot and i < k.foot and all(abs(k.v[a][0]) < 1.56 and k.v[a][2] < .36 and k.v[a][1] < .06 for a in f))]
    k.f, k.uv, k.slot = [k.f[i] for i in keep], [k.uv[i] for i in keep], [k.slot[i] for i in keep]
    return k


def dome():
    """The coffers of the stone dome, at the size of the first one: empty and dark."""
    src = order.dome()
    k = Kit("GT_WhiteDome")
    keep = [i for i, s in enumerate(src.slot) if src.slots[s] != "GT_Gold"]
    s = R / order.ROUND
    k.v = [(x * s, y * s, WALL + z * s * FLAT) for x, y, z in src.v]
    k.f, k.uv = [src.f[i] for i in keep], [[(u * s, v * s) for u, v in src.uv[i]] for i in keep]
    k.slots = ["GT_White", "GT_Graphite"]
    k.slot = [1 if src.slots[src.slot[i]] == "GT_PlasterDark" else 0 for i in keep]
    return k


def ring():
    """The well over it all: a throat of rings three metres high, and at its top light with no lamp. Its eye shades all but the middle."""
    k = Kit("GT_WhiteRing")
    z = WALL + R * math.sin(math.acos(EYE / R)) * FLAT
    a = np.linspace(0, 2 * math.pi, 96, endpoint=False)
    prof = [(EYE + .14, z - .03), (EYE + .05, z - .10), (EYE - .05, z - .12), (EYE - .14, z - .08), (EYE - .18, z)]
    for i in range(9):
        h, r = z + .06 + i * WELL / 9, EYE - .20 - .03 * i
        prof += [(r - .05, h), (r - .09, h + .03), (r - .09, h + .07), (r - .03, h + .10), (r, h + .16), (r, h + WELL / 9 - .04)]
    k.grid([[(r * math.cos(t), r * math.sin(t), h) for t in a] for r, h in prof], "GT_White", close_u=True, flip=True)
    top = z + WELL + .02
    k.grid([[(r * math.cos(t), r * math.sin(t), top + .1 * (1 - r / EYE)) for t in a] for r in (EYE - .40, EYE * .5, EYE * .25, .01)], "GT_WhiteEye", close_u=True, flip=True)
    # The eye is all but shut: sixteen thin blades, each lying over the next, leave a hole a man could just be let down through.
    n, out = 16, EYE - .10
    T = np.linspace(0, 1, 13)
    for i in range(n):
        s = k.shift()

        def at(t, u, up=0.0):
            r = SHUT + (out - SHUT) * t
            g = 2 * math.pi * (i + 1.45 * u) / n + 1.1 * t ** .8
            return r * math.cos(g), r * math.sin(g), z + .02 + .075 * u - .05 * math.sin(math.pi * t) + up
        U = np.linspace(0, 1, 7)
        k.grid([[at(t, u) for u in U] for t in T], "GT_White", flip=True, shift=s)
        k.grid([[at(t, 0, .012) for t in T], [at(t, 0) for t in T]], "GT_White", flip=True, shift=s)
        k.grid([[at(0, u, .02) for u in U], [at(0, u) for u in U]], "GT_White", shift=s)
    k.grid([[(r * math.cos(t), r * math.sin(t), z + .14) for t in a] for r in (SHUT + .05, 1.6, out)], "GT_White", close_u=True)
    return k


def floor():
    """One of 24 slices, its frame the middle of the room, its middle line towards +y."""
    k = Kit("GT_WhiteFloor")
    h = math.radians(7.5)
    rings = [2.7, 3.15, 4.7, 6.4, 8.4, 10.6, R + .02]
    k.grid([[(r * math.sin(a), r * math.cos(a), -.012) for a in np.linspace(-h, h, 5)] for r in (.0001, 2.6, 6, R + .8)], "GT_Graphite", flip=True)

    def plate(r0, r1, a0, a1, up=0.0, slot="GT_White"):
        s = k.shift()
        c = .5 * (r0 + r1)
        e, g = .012, .003
        A = lambda r, q: [(r * math.sin(t), r * math.cos(t)) for t in np.linspace(a0 + q / c, a1 - q / c, 5)]  # noqa: E731
        for (x0, zz0), (x1, zz1) in (((g, -.015), (g + .003, -.004)), ((g + .003, -.004), (g + e, 0))):
            o = A(r1 - x0, x0) + A(r0 + x0, x0)[::-1]
            i = A(r1 - x1, x1) + A(r0 + x1, x1)[::-1]
            k.grid([[(*p, up + zz0) for p in o], [(*p, up + zz1) for p in i]], slot, close_u=True, flip=True, shift=s)
        x = g + e
        k.poly([(*p, up) for p in A(r1 - x, x) + A(r0 + x, x)[::-1]], slot, (0, 0, 1), s)
    plate(.05, rings[0], -h, h)
    for n, (r0, r1) in enumerate(zip(rings, rings[1:])):
        m = 1 if n < 3 else 2
        for i in range(m):
            plate(r0, r1, -h + 2 * h * i / m, -h + 2 * h * (i + 1) / m, (.002, 0, .003)[(n + i) % 3], "GT_White")
    signs(k, lambda u, v: ((((2.925 + v + .10) * math.sin(u / 2.925)), (2.925 + v + .10) * math.cos(u / 2.925), .0025), np.array([0., 0, 1])), 4, 13, .052, .062)
    k.grid([[(r * math.sin(a), r * math.cos(a), .001) for a in np.linspace(-h, h, 5)] for r in (R, R + .8)], "GT_White", flip=True)
    return k


def hollow(x, y):
    """How deep the bed is at a point: the shape of one person lying on their back, head towards +y."""
    def cap(ax, ay, bx, by, ra, rb):
        p, d = np.array([x - ax, y - ay]), np.array([bx - ax, by - ay])
        t = min(1, max(0, p.dot(d) / d.dot(d)))
        return np.linalg.norm(p - d * t) - (ra + (rb - ra) * t)
    parts = [cap(0, .80, 0, .74, .098, .10), cap(0, .66, 0, .50, .062, .10), cap(-.13, .47, .13, .47, .085, .085), cap(0, .46, 0, .06, .165, .150), cap(-.075, .0, .075, .0, .112, .112)]
    for s in (-1, 1):
        parts += [cap(s * .20, .46, s * .285, .16, .055, .048), cap(s * .285, .16, s * .33, -.12, .046, .036), cap(s * .335, -.12, s * .345, -.24, .046, .032),
                  cap(s * .095, .0, s * .115, -.44, .092, .064), cap(s * .115, -.44, s * .125, -.84, .060, .046), cap(s * .125, -.84, s * .15, -.93, .048, .044)]
    d = parts[0]
    for q in parts[1:]:  # soft joins
        h = max(.05 - abs(d - q), 0) / .05
        d = min(d, q) - h * h * .05 * .25
    return d


def oval(t, q, w=.98, d=1.92, p=2.8):
    """A square with very round corners, q metres within its edge."""
    c, s = math.cos(t), math.sin(t)
    r = (abs(c / w) ** p + abs(s / d) ** p) ** (-1 / p)
    return (r - q) * c, (r - q) * s


def lid():
    """The other half of the mould: the front of the same person, sunk in its underside, and a seam of fine needles all round them."""
    k = Kit("lid")
    n = 128
    a = np.linspace(0, 2 * math.pi, n, endpoint=False)
    w, d = .80, 1.42
    s = k.shift()
    prof = [(.17, 0), (.08, -.008), (.03, -.03), (.004, -.07), (0, -.11), (.03, -.17), (.12, -.215), (.28, -.245), (.50, -.26)]
    k.grid([[(*oval(t, q, w, d), z) for t in a] for q, z in prof], "GT_White", close_u=True, flip=True, shift=s)
    k.poly([(*oval(t, .50, w, d), -.26) for t in a], "GT_White", (0, 0, -1), s)
    X, Y = np.linspace(-.48, .48, 121), np.linspace(-1.10, 1.02, 266)
    D = np.array([[hollow(x, y) for x in X] for y in Y])
    Z = -.15 * (1 - np.exp(-np.maximum(0, .012 - D) / .05)) + .005 * np.exp(-((D - .02) / .010) ** 2)
    for i, x in enumerate(X):  # a face: brow, nose, mouth and chin, all pressed inwards
        for j, y in enumerate(Y):
            if D[j, i] < 0 and y > .66:
                v = y - .80
                Z[j, i] -= .030 * math.exp(-(x / .013) ** 2 - ((v + .012) / .028) ** 2) + .010 * math.exp(-(x / .05) ** 2 - ((v - .035) / .012) ** 2) + .009 * math.exp(-(x / .024) ** 2 - ((v + .062) / .008) ** 2) - .012 * math.exp(-((abs(x) - .031) / .014) ** 2 - ((v - .012) / .010) ** 2)
    k.grid([[(x, y, Z[j, i]) for i, x in enumerate(X)] for j, y in enumerate(Y)], "GT_White", shift=s)
    ed = [(x, Y[0]) for x in X] + [(X[-1], y) for y in Y[1:]] + [(x, Y[-1]) for x in X[-2::-1]] + [(X[0], y) for y in Y[-2:0:-1]]
    k.grid([[(*oval(math.atan2(y, x), .17, w, d), 0) for x, y in ed], [(x, y, 0) for x, y in ed]], "GT_White", close_u=True, shift=s)
    pins = []
    for j, i in zip(*np.where(abs(D - .034) < .006)):
        q = np.array([X[i], Y[j]])
        if all(np.linalg.norm(q - o) > .024 for o in pins):
            pins.append(q)
    for x, y in pins:
        k.tube([(x, y, -.004), (x, y, .035), (x, y, .085)], [.0032, .0022, .0004], "GT_Graphite", 5)
    return k


def cradle():
    """A mould for one person: the bed with the hollow of their back in it, and over its head the lid with their front, held up open.
    Light stands in the joint all round the foot."""
    k = Kit("WhiteCradle")
    n = 128
    a = np.linspace(0, 2 * math.pi, n, endpoint=False)
    H = .74
    prof = [(.13, 0), (.13, .035), (.20, .05), (.20, .085), (.10, .12), (.045, .20), (.012, .32), (0, .45), (0, .56), (.012, .64), (.05, .70), (.11, .732), (.17, H)]
    s = k.shift()
    k.grid([[(*oval(t, q), z) for t in a] for q, z in prof[:3]], "GT_White", close_u=True, shift=s)
    k.grid([[(*oval(t, q), z) for t in a] for q, z in prof[2:4]], "GT_WhiteGlow", close_u=True)
    k.grid([[(*oval(t, q), z) for t in a] for q, z in prof[3:]], "GT_White", close_u=True, shift=s)
    X, Y = np.linspace(-.56, .56, 113), np.linspace(-1.12, 1.12, 225)
    Z = np.empty((len(Y), len(X)))
    for j, y in enumerate(Y):
        for i, x in enumerate(X):
            d = hollow(x, y)
            Z[j, i] = H - .115 * (1 - math.exp(-max(0, -d + .012) / .045)) - .004 * math.exp(-((d - .03) / .012) ** 2)
    ed = [(X[i], Y[0]) for i in range(len(X))] + [(X[-1], Y[j]) for j in range(1, len(Y))] + [(X[i], Y[-1]) for i in range(len(X) - 2, -1, -1)] + [(X[0], Y[j]) for j in range(len(Y) - 2, 0, -1)]
    k.grid([[(x, y, Z[j, i]) for i, x in enumerate(X)] for j, y in enumerate(Y)], "GT_White", shift=s)
    outer = []
    for x, y in ed:
        outer.append((*oval(math.atan2(y, x), .17), H))
    k.grid([outer, [(x, y, H) for x, y in ed]], "GT_White", close_u=True, shift=s)
    for sx in (-1, 1):  # two threads of light along the bed
        k.tube([(sx * (.665 + .05 * math.sin(math.pi * t)), -1.05 + 2.1 * t, H + .0005) for t in np.linspace(0, 1, 24)], .006, "GT_Graphite", 6)
    lean = math.radians(17)
    c, n = math.cos(lean), math.sin(lean)
    M = np.array([[1, 0, 0, 0], [0, n, -c, 1.98], [0, c, n, 2.62], [0, 0, 0, 1]], float)  # its head up, its hollow side to the bed and a little to the light
    k.join(lid(), M)
    back = lambda x, y, z: (M @ np.array([x, y, z, 1.0]))[:3]  # noqa: E731
    for sx in (-1, 1):  # two arms out of the bed's head, which carry it
        P = [np.array(q, float) for q in ((sx * .60, 1.45, .55), (sx * .74, 1.86, .66), (sx * .80, 2.22, 1.10), (sx * .72, 2.44, 1.75), tuple(back(sx * .52, -.35, -.34)), tuple(back(sx * .40, .10, -.24)))]
        path = []
        for i in range(len(P) - 1):  # smooth through all of them
            p0, p1, p2, p3 = P[max(i - 1, 0)], P[i], P[i + 1], P[min(i + 2, len(P) - 1)]
            for t in np.linspace(0, 1, 9)[:-1]:
                path.append(.5 * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t ** 2 + (3 * p1 - p0 - 3 * p2 + p3) * t ** 3))
        path.append(P[-1])
        k.tube(path, [.085 - .035 * math.sin(math.pi * i / (len(path) - 1)) for i in range(len(path))], "GT_White", 18)
        for f in (.30, .5, .70):  # a joint now and then
            i = int(f * len(path))
            k.tube([path[i], path[i] + (path[i + 1] - path[i]) * .25], .085 - .035 * math.sin(math.pi * f) + .006, "GT_Graphite", 18)
    return k


def latch():
    """A palm's width of the wall that gives a little, on a stand that grows out of the floor."""
    k = Kit("WhiteLatch")
    n = 64
    a = np.linspace(0, 2 * math.pi, n, endpoint=False)
    s = k.shift()
    prof = [(.46, .02, 0), (.40, .02, .015), (.31, .03, .06), (.24, .04, .16), (.20, .05, .34), (.185, .07, .62), (.19, .09, .86), (.20, .10, .98)]
    k.grid([[(r * math.cos(t), .16 + y + r * .72 * math.sin(t), z) for t in a] for r, y, z in prof], "GT_White", close_u=True, shift=s)
    top = lambda r, d: [(r * math.cos(t), .26 + r * .72 * math.sin(t), .98 + d + .30 * (.72 * r * math.sin(t))) for t in a]  # noqa: E731
    k.grid([[(.20 * math.cos(t), .26 + .144 * math.sin(t), .98) for t in a], top(.200, .012), top(.185, .028), top(.150, .034), top(.142, .030)], "GT_White", close_u=True, shift=s)
    k.grid([top(.142, .030), top(.134, .028)], "GT_WhiteGlow", close_u=True)
    k.grid([top(.134, .028), top(.124, .030), top(.09, .020), top(.045, .012), top(.001, .010)], "GT_White", close_u=True, shift=s)
    return k


def gate():
    """The white door: a slab that fills the way from side to side, one eye drawn on it in light."""
    k = Kit("GreatGateWhite")
    for side in (0, 180):
        q = Kit("side", side)
        hole = [(-1.0, 0), (-1.0, 1.0), (-1.0, 2.0)] + [(-math.cos(t), 2.0 + math.sin(t)) for t in np.linspace(0, math.pi, 21)][1:-1] + [(1.0, 2.0), (1.0, 1.0), (1.0, 0)]
        P = [(x * .998, z) for x, z in hole]
        c = np.array([0, 1.5])
        rows = [[(x, -.13, z) for x, z in P]] + [[(x + (0 - x) * e / 1.5, -.13 - o, z + (1.5 - z) * e / 1.5) for x, z in P] for e, o in ((.01, .02), (.03, .035), (.06, .04))]
        q.grid(rows, "GT_White", close_u=True, flip=True)
        q.poly(rows[-1], "GT_White", (0, -1, 0))
        n = 64
        for r0, r1, slot in ((.42, .435, "GT_WhiteGlow"), (.13, .15, "GT_WhiteGlow")):
            q.grid([[(r * math.cos(t), -.1715, 1.55 + r * math.sin(t)) for t in np.linspace(0, 2 * math.pi, n, endpoint=False)] for r in (r1, r0)], slot, close_u=True)
        for s in (-1, 1):  # the lids
            t = np.linspace(-1, 1, 41)
            q.grid([[(.80 * u, -.1715, 1.55 + s * (.44 + d) * math.cos(u * math.pi / 2) ** .8) for u in t] for d in ((0, .016) if s > 0 else (.016, 0))], "GT_WhiteGlow")
        q.grid([[(-.0025, -.1712, z), (.0025, -.1712, z)] for z in (0.06, 1.11)], "GT_WhiteGlow")
        del c
        k.join(q, turn(side))
    return k


PIECES = {"GT_WhiteWall": wall, "GT_WhiteWall_B": lambda: wall("_B"), "GT_WhiteWay2": way, "GT_WhiteRack": rack, "GT_WhiteDoor": lambda: door_foot_cut(door()), "GT_WhiteDome": dome, "GT_WhiteRing": ring, "GT_WhiteFloor": floor,
          "WhiteCradle": cradle, "WhiteLatch": latch, "GreatGateWhite": gate}
