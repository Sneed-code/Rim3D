"""The white room at the bottom of the great temple: the round hall over again, seamless, thirteen metres in radius, made by no hand.

Everything is one pale material with a fine grain and thin joints, and light that comes out of the joints. No corner is sharp.
"""
import math

import numpy as np

import order
from shapes import Kit, turn

R, WALL, EYE = 13.0, 4.6, 13.0 * order.EYE / order.ROUND
FLAT = .62  # how far the dome is pressed down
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


def light(k, x0, x1, z0, z1, y=.015):
    k.grid([[(x, y, z) for x in np.linspace(x0, x1, 5)] for z in (z0, z1)], "GT_WhiteGlow")


def rect(x0, z0, x1, z1, r=.0, n=4):
    if not r:
        return [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]
    out = []
    for cx, cz, a in ((x1 - r, z0 + r, -90), (x1 - r, z1 - r, 0), (x0 + r, z1 - r, 90), (x0 + r, z0 + r, 180)):
        out += [(cx + r * math.cos(math.radians(a + 90 * i / n)), cz + r * math.sin(math.radians(a + 90 * i / n))) for i in range(n + 1)]
    return out


def wall_body(k, inner):
    x = W / 2
    k.grid([[(q, .03, z) for q in np.linspace(-x, x, 7)] for z in (0, .5)], "GT_White")
    k.run([(.30, 0), (.22, .012), (.12, .05), (.05, .12), (.012, .22), (0, .34)], -x, x, "GT_Graphite", 8, False)  # floor runs up into wall
    inner(k)
    k.run([(0, 4.10), (.01, 4.2), (.04, 4.32), (.10, 4.44), (.17, 4.52), (.24, 4.56), (.24, 4.60), (-.03, 4.60)], -x, x, "GT_White", 8, False)
    light(k, -x, x, 4.04, 4.12)
    k.bend(R)
    return k


def cells(k, x0, x1, z0, z1, nx, nz, off=.5):
    """Six-sided plates, no two of quite the same height out of the wall."""
    k.grid([[(q, .02, z) for q in np.linspace(x0, x1, 7)] for z in (z0, z1)], "GT_WhiteGlow")
    w, h = (x1 - x0) / nx, (z1 - z0) / nz
    for j in range(nz):
        n = nx if j % 2 == 0 else nx + 1
        for i in range(n):
            a = x0 + (i - (off if j % 2 else 0)) * w
            b = a + w
            a, b = max(a, x0), min(b, x1)
            c, d = z0 + j * h, z0 + (j + 1) * h
            q = min(.16 * h, .3 * (b - a))
            soft(k, [(a + q, c), (b - q, c), (b, c + q), (b, d - q), (b - q, d), (a + q, d), (a, d - q), (a, c + q)], k.rng.choice((-.002, .0, .0, .004)))


def wall():
    k = Kit("GT_WhiteWall")
    return wall_body(k, lambda k: cells(k, -W / 2, W / 2, .34, 4.05, 3, 4))


def rack():
    """An empty niche where the copy upstairs has its statues: something stood here, held at the back by a ring."""
    k = Kit("GT_WhiteRack")

    def inner(k):
        x = W / 2
        hole = order.niche_hole(1.5, .62, 3.0)
        order.holed(k, -x, .62, x, 4.05, [(a, z) for a, z in hole], "GT_White")
        for s in (-1, 1):
            k.grid([[(s * .75 * 0 + a, 0, z) for a in ((-x, -.75) if s < 0 else (.75, x))] for z in (.34, .62)], "GT_White")
        k.grid([[(a, 0, z) for a in (-.75, .75)] for z in (.34, .62)], "GT_White")
        order.sweep(k, hole, [(0, -.06), (.01, -.02), (.035, .01), (.07, .018), (.10, .012), (.12, 0)], "GT_White")
        r, h, z0 = .75, 3.0, .62
        a = np.linspace(math.pi, 0, 29)
        k.grid([[(r * math.cos(t), r * math.sin(t), z) for t in a] for z in np.linspace(z0, z0 + h - r, 5)], "GT_Graphite")
        k.grid([[(r * math.cos(t) * math.cos(e), r * math.sin(t) * math.cos(e), z0 + h - r + r * math.sin(e)) for t in a] for e in np.linspace(0, math.pi / 2, 10)], "GT_Graphite")
        k.poly([(r * math.cos(t), r * math.sin(t), z0) for t in a], "GT_White", (0, 0, 1))
        for z in (1.15, 1.72, 2.29):  # soft bands of light round the hollow, and what held it
            k.grid([[((r - .004) * math.cos(t), (r - .004) * math.sin(t), q) for t in a] for q in (z, z + .035)], "GT_WhiteGlow")
        for z in (1.32, 2.12):
            k.tube([(.46 * math.cos(t), .30 + .30 * math.sin(t), z) for t in np.linspace(-.35, math.pi + .35, 24)], [.012 + .018 * math.sin(math.pi * i / 23) for i in range(24)], "GT_White", 10)
            k.tube([(0, .60, z), (0, .74, z)], .04, "GT_White", 12)
    return wall_body(k, inner)


def door():
    k = Kit("GT_WhiteDoor")

    def inner(k):
        x = W / 2
        hole = [(-1.0, 0), (-1.0, 1.0), (-1.0, 2.0)] + [(-math.cos(a), 2.0 + math.sin(a)) for a in np.linspace(0, math.pi, 21)][1:-1] + [(1.0, 2.0), (1.0, 1.0), (1.0, 0)]
        order.holed(k, -x, 0, x, 4.05, hole, "GT_White")
        order.sweep(k, hole, [(-.02, -.5), (-.02, -.05), (0, .0), (.03, .02), (.08, .022), (.13, .01), (.15, 0)], "GT_White")
        order.sweep(k, hole, [(.17, .004), (.20, .004)], "GT_WhiteGlow")
    k2 = wall_body(k, inner)
    return k2


def door_foot_cut(k):
    """The cove along the floor does not cross a doorway."""
    keep = [i for i, f in enumerate(k.f) if not (all(abs(k.v[a][0]) < 1.0 and k.v[a][2] < .36 and k.v[a][1] < .06 for a in f))]
    k.f, k.uv, k.slot = [k.f[i] for i in keep], [k.uv[i] for i in keep], [k.slot[i] for i in keep]
    return k


def dome():
    """The coffers of the stone dome, at the size of the first one."""
    src = order.dome()
    k = Kit("GT_WhiteDome")
    keep = [i for i, s in enumerate(src.slot) if src.slots[s] != "GT_Gold"]
    s = R / order.ROUND
    k.v = [(x * s, y * s, WALL + z * s * FLAT) for x, y, z in src.v]
    k.f, k.uv = [src.f[i] for i in keep], [[(u * s, v * s) for u, v in src.uv[i]] for i in keep]
    k.slots = ["GT_White", "GT_WhiteDim"]
    k.slot = [1 if src.slots[src.slot[i]] == "GT_PlasterDark" else 0 for i in keep]
    return k


def ring():
    """The eye over it all: a rim, and in it light with no lamp."""
    k = Kit("GT_WhiteRing")
    z = WALL + R * math.sin(math.acos(EYE / R)) * FLAT
    a = np.linspace(0, 2 * math.pi, 96, endpoint=False)
    prof = [(EYE + .14, z - .03), (EYE + .05, z - .10), (EYE - .05, z - .12), (EYE - .14, z - .08), (EYE - .18, z), (EYE - .18, z + .16), (EYE - .22, z + .20)]
    k.grid([[(r * math.cos(t), r * math.sin(t), h) for t in a] for r, h in prof], "GT_White", close_u=True, flip=True)
    k.grid([[(r * math.cos(t), r * math.sin(t), z + .20 + .22 * (1 - r / EYE)) for t in a] for r in (EYE - .20, EYE * .6, EYE * .3, .01)], "GT_WhiteEye", close_u=True, flip=True)
    return k


def floor():
    """One of 24 slices, its frame the middle of the room, its middle line towards +y."""
    k = Kit("GT_WhiteFloor")
    h = math.radians(7.5)
    rings = [2.9, 4.3, 6.2, 8.4, 10.8, R + .02]
    k.grid([[(r * math.sin(a), r * math.cos(a), -.012) for a in np.linspace(-h, h, 5)] for r in (.0001, 2.6, 6, R + .8)], "GT_WhiteGlow", flip=True)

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
        m = 1 if n < 1 else 2
        for i in range(m):
            plate(r0, r1, -h + 2 * h * i / m, -h + 2 * h * (i + 1) / m, (.002, 0, .003)[(n + i) % 3], "GT_Graphite" if n in (0, 3) and (n == 0 or i == 0) else "GT_White")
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


def cradle():
    """A bed for one, 2 by 4 m, with the hollow of one person in it. Light stands in the joint all round."""
    k = Kit("WhiteCradle")
    n = 128
    a = np.linspace(0, 2 * math.pi, n, endpoint=False)

    def ov(t, q, w=.98, d=1.92, p=2.8):  # a square with very round corners
        c, s = math.cos(t), math.sin(t)
        r = (abs(c / w) ** p + abs(s / d) ** p) ** (-1 / p)
        return (r - q) * c, (r - q) * s
    H = .74
    prof = [(.13, 0), (.13, .035), (.20, .05), (.20, .085), (.10, .12), (.045, .20), (.012, .32), (0, .45), (0, .56), (.012, .64), (.05, .70), (.11, .732), (.17, H)]
    s = k.shift()
    k.grid([[(*ov(t, q), z) for t in a] for q, z in prof[:3]], "GT_White", close_u=True, shift=s)
    k.grid([[(*ov(t, q), z) for t in a] for q, z in prof[2:4]], "GT_WhiteGlow", close_u=True)
    k.grid([[(*ov(t, q), z) for t in a] for q, z in prof[3:]], "GT_White", close_u=True, shift=s)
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
        outer.append((*ov(math.atan2(y, x), .17), H))
    k.grid([outer, [(x, y, H) for x, y in ed]], "GT_White", close_u=True, shift=s)
    for sx in (-1, 1):  # two threads of light along the bed
        k.tube([(sx * (.665 + .05 * math.sin(math.pi * t)), -1.05 + 2.1 * t, H + .0005) for t in np.linspace(0, 1, 24)], .006, "GT_WhiteGlow", 6)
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


PIECES = {"GT_WhiteWall": wall, "GT_WhiteRack": rack, "GT_WhiteDoor": lambda: door_foot_cut(door()), "GT_WhiteDome": dome, "GT_WhiteRing": ring, "GT_WhiteFloor": floor,
          "WhiteCradle": cradle, "WhiteLatch": latch, "GreatGateWhite": gate}
