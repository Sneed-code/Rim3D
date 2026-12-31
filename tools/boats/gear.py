"""Jetty, set net, fish trap and slipway (docs/design/fishing.md, boats.md "Models"). A building's front is -Y and it stands on
z = 0: the jetty's walking height, else the ground under the water (UBuildingSubsystem lays it on its cells)."""
import math

from boatkit import *  # noqa: F403
import kit
from boatkit import KEEL, Matrix, R, T, Vector, coil, crate, disc, floor_buoy, net_wall, piece, ring, rope, skin
from mathutils import noise


def pile(p, x, y, z0, z1, r=.10, lean=0.0, water=0.0, seed=0, top=True):
    """A round pile, never quite straight or round. `water`: where the water stands, for its weed and dark band."""
    seg = 14
    rs, us = [], []
    n = max(3, int((z1 - z0) / .25))
    for i in range(n + 1):
        z = z0 + (z1 - z0) * i / n
        q = r * (1.08 - .16 * i / n)
        cx = x + lean * (z - z1) + .012 * noise.noise(Vector((seed, z * .7, 0)))
        cy = y + .012 * noise.noise(Vector((seed, z * .7, 9)))
        rs.append([(cx + q * (1 + .07 * noise.noise(Vector((math.cos(a) * 1.4, math.sin(a) * 1.4, z * 1.3 + seed)))) * math.cos(a),
                    cy + q * (1 + .07 * noise.noise(Vector((math.cos(a) * 1.4, math.sin(a) * 1.4, z * 1.3 + seed)))) * math.sin(a), z)
                   for a in (2 * math.pi * k / seg for k in range(seg))])
    v = [q for s in rs for q in s]
    f, u = [], []
    for i in range(n):
        for k in range(seg):
            q = (i * seg + k, i * seg + (k + 1) % seg, (i + 1) * seg + (k + 1) % seg, (i + 1) * seg + k)
            f.append(q)
            a = [(k + d) / seg * 2 * math.pi * r / 2 + seed * .37 for d in (0, 1, 1, 0)]
            u.append([(a[j], max(.001, min(.999, (v[q[j]][2] - water + KEEL) / 4))) for j in range(4)])
    p.add(v, f, "BO_Pile", u)
    if top:
        c = [q for q in rs[-1]]
        m = (sum(q[0] for q in c) / seg, sum(q[1] for q in c) / seg, z1 + .012)
        p.add(c + [m], [(k, (k + 1) % seg, seg) for k in range(seg)], "BO_Hewn")


def lump(p, x0, x1, y0, y1, z0, z1):
    """A solid block for walkers and bullets (data/defs/Solids)."""
    p.hull([(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)])


@piece("Jetty", (1, 1))
def jetty(p):
    """One metre of plank walk. Boards run across (x); two bearers and a pair of piles under it reach five metres down."""
    n = 6
    w = 1.0 / n
    for i in range(n):
        y = -.5 + w * (i + .5)
        L = 1.0 + p.rng.uniform(.0, .05)
        p.box((p.rng.uniform(-.012, .012), y, -.022 + p.rng.uniform(-.004, .003)), (L, w - p.rng.uniform(.007, .014), .042), "BO_Deck", .006,
              rot=(p.rng.uniform(-.5, .5), 0, p.rng.uniform(-.7, .7)))
        for s in (-.34, .34):
            for d in (-.045, .045):
                p.cyl((s + p.rng.uniform(-.006, .006), y + d, -.003), (s, y + d, .0015), .006, "RF_Dark", 7, ch=0)
    for s in (-.34, .34):
        p.box((s, 0, -.115), (.11, 1.0, .145), "BO_Hewn", .010)
    p.box((0, .31, -.245), (1.02, .12, .13), "BO_Hewn", .012, rot=(0, 0, .8))
    for s in (-1, 1):
        x = s * .40
        pile(p, x, .30, -5.6, -.19, .088, .012 * s, -.55, 2 + s)
        p.cyl((x, .16, -.25), (x, .44, -.25), .012, "RF_Dark", 8)
        for t in (.225, .385):
            p.box((x, t, -.25), (.05, .008, .05), "RF_Dark", .002)
        with p.at(T(0, .30 + s * .045, -1.15)):              # crossed braces, bolted through the piles
            p.box((0, 0, 0), (1.24, .035, .10), "BO_Hewn", .006, rot=(0, s * 52, 0))
    for k in range(5):                                      # a lashing where bearer and cross beam meet
        for s in (-.34, .34):
            ring(p, (s, .31 + .013 * (k - 2), -.18), (0, 1, 0), .105, .006, "BO_Rope", 14, 5)


@piece("FishTrap", (1, 1))
def trap(p):
    """A woven basket trap lying on the bottom, its funnel mouth open, a line up to a gourd float on the water."""
    L, r0 = .78, .235
    shape = lambda t: r0 * (.70 + .30 * math.sin(math.pi * min(1, t * 1.25 + .12))) * (1 if t < .82 else 1 - 1.9 * (t - .82))
    zc = r0 + .012
    n = 26
    with p.at(T(0, 0, zc) @ R(0, 0, 24) @ T(-L / 2, 0, 0) @ R(0, 90, 0) @ R(0, 0, 90)):
        # stakes along it, wefts round it, over and under
        for k in range(n):
            a = 2 * math.pi * k / n
            p.tube([((shape(t) + .004 * (1 if (i + k) % 2 else -1)) * math.cos(a), (shape(t) + .004 * (1 if (i + k) % 2 else -1)) * math.sin(a), t * L)
                    for i, t in enumerate(j / 22 for j in range(23))], .0042, "BO_Cane", 5, bend=False)
        for j in range(24):
            t = .015 + .97 * j / 23
            pts = [((shape(t) + .0055 * (1 if (k + j) % 2 else -1)) * math.cos(2 * math.pi * k / n), (shape(t) + .0055 * (1 if (k + j) % 2 else -1)) * math.sin(2 * math.pi * k / n),
                    t * L + .004 * noise.noise(Vector((k, j, 0)))) for k in range(n)]
            pts.append(pts[0])
            p.tube(pts, .0050 if j % 6 else .0085, "BO_Cane", 5, bend=False)
        for k in range(18):                                  # the funnel: springy canes pointing in
            a = 2 * math.pi * k / 18
            p.tube([(shape(0) * math.cos(a), shape(0) * math.sin(a), .0), (.115 * math.cos(a), .115 * math.sin(a), .16), (.046 * math.cos(a + .2), .046 * math.sin(a + .2), .30 + .02 * p.rng.random())],
                   .0036, "BO_Cane", 4)
        for z, r in ((.06, .192), (.12, .138), (.18, .100)):
            ring(p, (0, 0, z), (0, 0, 1), r, .0040, "BO_Cane", 26, 5)
        ring(p, (0, 0, .0), (0, 0, 1), shape(0) + .004, .0125, "BO_Cane", 34, 7)
        for k in range(30):
            a = 2 * math.pi * k / 30
            ring(p, ((shape(0) + .004) * math.cos(a), (shape(0) + .004) * math.sin(a), 0), (-math.sin(a), math.cos(a), 0), .0165, .0026, "BO_Twine", 8, 4)
        ring(p, (0, 0, L), (0, 0, 1), .125, .010, "BO_Cane", 24, 6)     # the lid it is emptied by, laced shut
        for k in range(9):
            p.tube([(-.115 + .029 * k, -math.sqrt(max(0, .0155 - (-.115 + .029 * k) ** 2)), L + .004), (-.115 + .029 * k, math.sqrt(max(0, .0155 - (-.115 + .029 * k) ** 2)), L + .004)], .0042, "BO_Cane", 5, bend=False)
        for k in range(7):
            a = 2 * math.pi * k / 7
            ring(p, (.118 * math.cos(a), .118 * math.sin(a), L), (-math.sin(a), math.cos(a), 0), .018, .003, "BO_Twine", 8, 4)
    for a, s in ((-.22, 1), (.18, -1), (.02, 1)):              # stones tied on so it stays down
        c = Vector((a, s * .235, .055))
        v = []
        for i in range(8):
            for k in range(12):
                t, u = math.pi * i / 7, 2 * math.pi * k / 12
                q = Vector((math.sin(t) * math.cos(u) * .085, math.sin(t) * math.sin(u) * .06, math.cos(t) * .052))
                v.append(tuple(c + q * (1 + .2 * noise.noise(q * 16 + c * 9))))
        p.add(v, [(i * 12 + k, i * 12 + 12 + k, i * 12 + 12 + (k + 1) % 12, i * 12 + (k + 1) % 12) for i in range(7) for k in range(12)], "RF_Concrete")
        ring(p, c, (1, 0, 0), .064, .005, "BO_Rope", 16, 5)
        rope(p, [c + Vector((0, -.02 * s, .05)), (a, s * .19, .22), (a, s * .08, .40)], .005)
    rope(p, [(.02, .06, .47), (.10, .10, .70), (.24, .17, .82), (.30, .20, .90)], .006)
    rope(p, [(.02, .06, .47), (-.06, .02, .50), (-.12, -.04, .46)], .006)
    lump(p, -.38, .38, -.30, .30, 0, .46)
    with p.at(T(.31, .21, .98) @ R(28, 12, 0)):                 # the float: a gourd
        p.lathe([(.01, -.10), (.055, -.088), (.082, -.045), (.080, -.005), (.050, .035), (.040, .055), (.048, .075), (.034, .10), (.010, .115)], "BO_Cane", 20)
        ring(p, (0, 0, .050), (0, 0, 1), .043, .006, "BO_Rope", 16, 5)


@piece("FishNet", (5, 1))
def setnet(p):
    """Five metres of net between stakes: corks along the head line, leads along the foot, a bag where the current presses."""
    xs = (-2.38, -.80, .80, 2.38)
    top = 1.34
    for i, x in enumerate(xs):
        pile(p, x, .02 * (-1) ** i, -.9, top + .32 + .10 * (i % 2), .052 + .006 * (i % 3), .016 * (-1) ** i, .95, i * 3)
        for k in range(4):
            ring(p, (x, .0, top - .02 + .011 * k), (0, 0, 1), .064, .0055, "BO_Rope", 16, 5)
        for k in range(3):
            ring(p, (x, .0, .10 + .011 * k), (0, 0, 1), .068, .0055, "BO_Rope", 16, 5)
    for a, b, ph in zip(xs, xs[1:], (0.0, 1.3, 2.9)):
        at = net_wall(p, (a + .06, 0, top), (b - .06, 0, top), top - .10, .075, .075, .0021, "BO_Twine", .17, ph)
        L = b - a - .12
        n = 16
        head = [at(L * k / n, 0) for k in range(n + 1)]
        foot = [at(L * k / n, top - .10) for k in range(n + 1)]
        p.tube([(a, 0, top)] + head + [(b, 0, top)], .0072, "BO_Rope", 6, bend=False)
        p.tube([(a, 0, .10)] + foot + [(b, 0, .10)], .0072, "BO_Rope", 6, bend=False)
        for k in range(1, n, 2):
            d = (head[k + 1] - head[k - 1]).normalized()
            p.cyl(head[k] - d * .045, head[k] + d * .045, .034 + .003 * (k % 3), "BO_Ochre" if (k // 2) % 3 else "BO_White", 14, ch=.010)
            d = (foot[k + 1] - foot[k - 1]).normalized()
            p.cyl(foot[k] - d * .028, foot[k] + d * .028, .014, "RF_Dark", 8, ch=.004)
    for x in xs:
        lump(p, x - .07, x + .07, -.07, .07, 0, top + .3)
    lump(p, xs[0], xs[-1], -.04, .16, .05, top)
    # a torn mesh mended with thicker twine, a streamer of weed caught in it
    for k in range(9):
        c = Vector((1.35 + .045 * (k % 3), .12, .66 + .05 * (k // 3)))
        p.tube([c + Vector((-.03, 0, -.03)), c, c + Vector((.03, 0, .03))], .0036, "BO_Rope", 4, bend=False)
        p.tube([c + Vector((-.03, 0, .03)), c, c + Vector((.03, 0, -.03))], .0036, "BO_Rope", 4, bend=False)
    for s in (-1, 1):                                          # guys to small stakes keep the ends taut
        e = Vector((s * 2.38, 0, top - .05))
        g = Vector((s * 2.44, -.42 * s, .0))
        rope(p, [e, (e + g) / 2 + Vector((0, 0, -.03)), g], .006)
        pile(p, g.x, g.y, -.5, .12, .028, 0, .95, 20 + s)


@piece("Slipway", (4, 7))
def slipway(p):
    """The yard a boat is built on: a timber way running down towards the water (+y), a cradle with a hull in frame on it, a
    steaming box, a bench, stacked planks and a hand winch at its head (-y), where the builder stands."""
    ho = "BO_Hewn"
    # ground sleepers, two ways, greased
    for i in range(8):
        y = -3.05 + .87 * i
        p.box((p.rng.uniform(-.03, .03), y, .07), (2.9 + p.rng.uniform(-.1, .15), .20, .17), ho, .016, rot=(0, 0, p.rng.uniform(-1.4, 1.4)))
        for s in (-1, 1):
            for d in (-.09, .09):
                p.bolt((s * .74 + d, y, .155), (0, 0, 1), .014, "RF_Dark")
    for s in (-1, 1):
        for k in range(3):
            p.box((s * .74, -2.28 + 2.28 * k, .235), (.19, 2.27, .165), ho, .014, rot=(0, 0, p.rng.uniform(-.25, .25)))
        p.box((s * .74, 0, .321), (.10, 6.80, .008), "RF_Dark", .002)
        for k in range(2):
            p.box((s * .60, -1.14 + 2.28 * k, .235), (.09, .70, .12), ho, .010)
            for d in (-.24, .24):
                p.bolt((s * .555, -1.14 + 2.28 * k + d, .235), (-s, 0, 0), .017, "RF_Dark")
    for q in ((-.85, -.62, -3.4, 3.4, 0, .33), (.62, .85, -3.4, 3.4, 0, .33), (-.60, .60, -2.2, 2.4, .45, 1.0), (-.92, .92, -1.7, 1.9, 1.0, 1.45),
              (-.55, .75, -3.42, -2.95, 0, 1.1), (1.50, 1.85, -1.4, 1.75, 0, .99), (-1.92, -1.30, -.95, 2.05, 0, .30), (-1.92, -1.28, -2.70, -1.40, 0, .87)):
        lump(p, *q)
    # cradle and keel blocks
    for y in (-1.5, .15, 1.8):
        p.box((0, y, .40), (1.94, .17, .15), ho, .014, rot=(0, 0, p.rng.uniform(-.6, .6)))
        p.box((0, y, .525), (.34, .19, .11), "BO_Deck", .010, rot=(0, 0, 3))
        for s in (-1, 1):
            p.prism([(0, 0), (.36, 0), (.36, .30)], .11, ho, T(s * .55, y, .475) @ R(0, 0, 0 if s > 0 else 180), .010)
    # the hull in frame: keel, stem, sternpost, ribs, ribbands, the first planks on
    z0 = .60
    p.box((0, .1, z0 + .05), (.10, 4.5, .12), "BO_Deck", .010)
    L = 5.0
    half = lambda t: .92 * max(0, 1 - abs(t) ** 2.4) ** .8 + .02
    shr = lambda t: .82 + .26 * t * t
    rise = lambda t: .10 + .34 * max(0, abs(t) - .55) ** 1.6 * 4

    def rib(t, v):
        a = v * math.pi / 2
        return Vector((half(t) * math.sin(a) ** .62, .1 + t * L / 2, z0 + rise(t) + (shr(t) - rise(t)) * (1 - math.cos(a))))
    for s in (-1, 1):
        for i in range(11):
            t = -.80 + .16 * i
            p.tube([(q.x * s, q.y, q.z) for q in (rib(t, k / 9) for k in range(10))], .021, "BO_Deck", 6, bend=False)
        for v in (.52, .76, .985):
            p.tube([(q.x * s + s * .026, q.y, q.z) for q in (rib(-.97 + 1.94 * k / 24, v) for k in range(25))], .017, "BO_Cane", 6, bend=False)
        for j in range(4 if s > 0 else 2):                      # garboards and up: one side is further on
            v0, v1 = .06 + .095 * j, .152 + .095 * j
            rows = []
            t1 = .93 if j < 3 else .30
            for v, o in ((v0, .024), (v0, .044), (v1, .040), (v1, .024)):
                rows.append([Vector((s * (q.x + o), q.y, q.z - .01)) for q in (rib(-.93 + (t1 + .93) * k / 26, v) for k in range(27))])
            skin(p, rows, "BO_Deck", s < 0, None)
        for y in (-1.5, .15, 1.8):                               # shores
            t = (y - .1) / (L / 2)
            q = rib(t, .60)
            p.cyl((s * 1.62, y + .1, .16), (s * (q.x + .03), y, q.z), .036, ho, 9)
            p.box((s * 1.64, y + .1, .10), (.22, .24, .06), ho, .008)
    for e in (-1, 1):
        q = [Vector((0, .1 + e * L / 2 * t, z)) for t, z in ((.80, z0 + .10), (.93, z0 + .30), (1.0, z0 + .72), (1.03, z0 + 1.18))]
        p.tube(q, .046, "BO_Deck", 8)
    for t in (-.42, .28):                                       # cross spalls hold the ribs apart
        w = rib(t, .985)
        p.box((0, w.y, w.z + .02), (w.x * 2 + .16, .09, .026), "BO_Deck", .005)
    # head of the way: winch on two posts, its wire down to the cradle
    for s in (-1, 1):
        pile(p, s * .46, -3.18, -.7, 1.02, .085, 0, -2.0, 30 + s)
        p.box((s * .46, -3.18, .74), (.24, .24, .05), "BO_Oxide", .006)
    p.lathe([(.17, -.34), (.17, -.32), (.085, -.315), (.085, .315), (.17, .32), (.17, .34)], "BO_Oxide", 26, m=T(0, -3.18, .84) @ R(0, 90, 0))
    for k in range(20):
        ring(p, (-.29 + .0305 * k, -3.18, .84), (1, 0, 0), .098, .0125, "RF_Steel" if k % 7 else "RF_Dark", 18, 5)
    p.cyl((-.66, -3.18, .84), (.72, -3.18, .84), .022, "RF_Steel", 12)
    p.lathe([(.05, -.016), (.24, -.014), (.24, .014), (.05, .016)], "BO_Oxide", 30, m=T(.60, -3.18, .84) @ R(0, 90, 0))
    for k in range(30):
        a = 2 * math.pi * k / 30
        p.box((.60, -3.18 + .246 * math.cos(a), .84 + .246 * math.sin(a)), (.028, .020, .020), "BO_Oxide", .003, rot=(math.degrees(a), 0, 0))
    p.tube([(.72, -3.18, .84), (.76, -3.18, .84), (.76, -3.02, 1.12), (.92, -3.02, 1.12)], .015, "RF_Steel", 8, bend=.03)
    p.cyl((.80, -3.02, 1.12), (.94, -3.02, 1.12), .021, "BO_Ochre", 12)
    p.tube([(.0, -3.09, .80), (0, -2.6, .58), (0, -1.62, .42)], .008, "RF_Steel", 6, bend=False)
    # steam box on trestles with its kettle
    x = 1.66
    for y in (-1.0, .7):
        for s in (-1, 1):
            p.box((x + .13 * s, y, .34), (.05, .06, .70), ho, .006, rot=(0, -9 * s, 0))
        p.box((x, y, .66), (.36, .07, .05), ho, .006)
    for s in (-1, 1):
        p.box((x + .13 * s, -.15, .83), (.028, 2.5, .28), "BO_Deck", .006)
        p.box((x, -.15, .83 + .14 * s), (.29, 2.5, .028), "BO_Deck", .006)
    for y in (-1.25, -.6, .1, .8):
        for s in (-1, 1):
            p.box((x + .152 * s, y, .83), (.012, .045, .33), "RF_Dark", .002)
        p.box((x, y, .986), (.31, .045, .010), "RF_Dark", .002)
    p.box((x, -1.40, .83), (.25, .02, .25), "RF_Fabric", .008)
    p.lathe([(.16, 0), (.19, .05), (.19, .30), (.12, .37), (.05, .39)], "RF_Dark", 24, m=T(x, 1.50, .24))
    kit.pipe(p, [(x, 1.50, .60), (x, 1.50, .83), (x, 1.08, .83)], .028, .08, "RF_Copper", 14, welds=False)
    for k in range(9):
        a = 2 * math.pi * k / 9
        p.box((x + .25 * math.cos(a), 1.50 + .25 * math.sin(a), .10), (.13, .10, .19), "RF_Concrete", .03, rot=(0, 0, math.degrees(a) + 8 * (k % 3)))
    for k in range(4):
        a = .9 * k
        p.cyl((x + .13 * math.cos(a), 1.50 + .13 * math.sin(a), .08), (x - .10 * math.cos(a), 1.50 - .10 * math.sin(a), .20), .022, "OI_Burnt", 8)
    # plank stack on the other side, a bench with tools at the builder's end
    x = -1.62
    for l in range(4):
        for k in range(3 - l % 2):
            p.box((x - .15 + .15 * k + .07 * (l % 2), .55 + p.rng.uniform(-.08, .08), .10 + .058 * l), (.135, 2.9 + p.rng.uniform(-.25, .2), .034), "BO_Deck", .005, rot=(0, 0, p.rng.uniform(-.7, .7)))
        for y in (-.5, .6, 1.6):
            p.box((x, y, .072 + .058 * l), (.46, .05, .022), ho, .003)
    y = -2.05
    p.box((x + .02, y, .82), (.62, 1.30, .065), "BO_Deck", .010)
    for a in (-.24, .24):
        for b in (-.56, .56):
            p.box((x + .02 + a, y + b, .40), (.085, .085, .80), ho, .008)
    p.box((x + .02, y, .22), (.50, 1.14, .035), "BO_Deck", .006)
    p.box((x + .33, y - .30, .74), (.07, .30, .16), ho, .010)                    # vice
    p.cyl((x + .33, y - .30, .72), (x + .50, y - .30, .72), .016, "RF_Steel", 10)
    p.cyl((x + .47, y - .42, .72), (x + .47, y - .18, .72), .008, "RF_Steel", 8)
    with p.at(T(x + .05, y + .22, .855) @ R(0, 0, 24)):                          # adze
        p.tube([(0, -.30, .02), (.02, 0, .035), (0, .30, .02)], .014, "BO_Ochre", 8)
        p.prism([(-.02, 0), (.03, 0), (.02, .16), (-.01, .16)], .075, "RF_Steel", T(0, .30, .02) @ R(0, 0, 90) @ R(78, 0, 0), .003)
    with p.at(T(x - .12, y - .18, .856) @ R(0, 0, -72)):                         # hand saw
        p.prism([(0, 0), (.52, .03), (.52, .075), (0, .13)], .0022, "RF_Steel", T(0, 0, .004) @ R(-90, 0, 0), 0)
        p.box((-.055, -.065, .012), (.12, .13, .024), "BO_Ochre", .009)
    p.lathe([(.060, 0), (.066, .01), (.066, .13), (.060, .14), (.055, .13)], "RF_Dark", 18, m=T(x + .16, y + .50, .852))   # tar pot and brush
    p.cyl((x + .15, y + .50, .92), (x + .20, y + .53, 1.12), .010, "BO_Ochre", 8)
    crate(p, (x + .02, y + .1, .24), 4, (.50, .34, .20), "BO_Green")
    coil(p, (.95, -2.55, .0), .22, 5, 3, .013)
    for k in range(40):                                        # shavings and offcuts trodden round the bench
        a, b = p.rng.uniform(-1.9, 1.2), p.rng.uniform(-3.3, -1.0)
        ring(p, (a, b, .018), (p.rng.uniform(-1, 1), p.rng.uniform(-1, 1), .3), p.rng.uniform(.012, .028), .0022, "BO_Deck", 9, 3)
    for k in range(9):
        p.box((p.rng.uniform(-1.8, 1.8), p.rng.uniform(-3.2, 3.1), .018), (p.rng.uniform(.08, .30), p.rng.uniform(.04, .10), .024), "BO_Deck", .004, rot=(0, 0, p.rng.uniform(0, 180)))
    floor_buoy(p, (1.55, -2.55, .17), .16)
