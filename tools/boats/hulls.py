"""The three boats (docs/design/boats.md "Models"). Bow +X, left +Y, z = 0 the water. Seats, sizes and drafts are the ones in
data/defs/Things/Boats.json."""
import math

from boatkit import *  # noqa: F403
import kit
from boatkit import KEEL, Hull, Matrix, R, T, Vector, both, cleat, coil, crate, disc, fender, floor_buoy, huv, lamp, lifebuoy, mir, net_heap, piece, planks, propeller, ring, rope, run, sheer_cap, skin, window, bitts
from mathutils import noise


# ------------------------------------------------------------------ the dugout
@piece("Boat_Dugout", (5, 1))
def dugout(p):
    """One log. Outside and inside are two skins of the same hull, both bitten by the adze: a scallop at every blow."""
    h = Hull(5.2, .86, .28, .30, bow_rise=.24, stern_rise=.20, transom=.0, mid=.46, stem=.80, lift=.0, full=.52, bow_v=.95, sharp=2.6, stern=.20)
    h.half = lambda x, f=h.half: max(.03, .43 * max(0, 1 - abs(h.s(x) - .5) ** 2.7 * 6.2)) + .02
    rnd = p.rng

    def bite(q, n, deep, a=.075, b=.055):
        """Adze marks: shallow bowls in rows, a little out of line."""
        u, v = q.x / a, (q.y * .7 + q.z) / b
        u += .5 * (math.floor(v) % 2) + .35 * noise.noise(Vector((q.x * 3, v, 0)))
        fu, fv = u - math.floor(u) - .5, v - math.floor(v) - .5
        k = .6 + .4 * noise.noise(Vector((math.floor(u), math.floor(v), 3)))
        return -deep * k * (1 - min(1, 4 * (fu * fu + fv * fv)) ** .5) + .010 * noise.noise(q * 1.7)
    X = h.xs(170)
    V = [i / 34 for i in range(35)]
    floor = .06

    def outer(x, v):
        q, n = h.at(x, v), h.normal(x, v)
        return q + n * bite(q, n, .006)

    def inner(x, v):
        # the hollow stops short of both ends, where the log is left whole; the floor lies over the waterline
        e = max(0, 1 - (abs(x) / 2.20) ** 5)
        z = h.sheer(x) - .012
        wall = .045 + .055 * (1 - v) ** 2
        y = max(.0, h.at(x, .35 + .65 * v).y - wall) * (e ** .5)
        lo = min(z, floor + (z - floor) * (1 - e) ** 1.4)
        zz = lo + (z - lo) * (1 - math.cos(v * math.pi / 2)) ** .82
        y *= math.sin(min(1, v * 1.6) * math.pi / 2) ** .6
        q = Vector((x, y, zz))
        return q + Vector((0, -.6 * min(1, 4 * v), .8)) * bite(q + Vector((7, 0, 0)), None, .007, .085, .065) * min(1, 3 * e)
    for s in (1, -1):
        O = mir([[outer(x, v) for x in X] for v in V], s)
        N = mir([[inner(x, v) for x in X] for v in V], s)
        gr = lambda rows, flip, o: skin(p, rows, "BO_Hewn", flip, lambda q: (q[0] + o, (q[1] * s + q[2]) * 1.0 + o))
        gr(O, s > 0, .1 * s)
        gr(N, s < 0, .37 + .2 * s)
        # the rim, worn round where hands and paddles rub
        a, b = O[-1], N[-1]
        m = [(q + r) / 2 + Vector((0, 0, .012)) for q, r in zip(a, b)]
        gr([a, m, b], s > 0, .6)
    # thwarts: split boards let into the sides and lashed through burnt holes; the seats are at -1.1 and 1.0
    for x, w in ((-1.1, .24), (1.0, .26), (-.05, .10)):
        y = h.at(x, 1).y - .02
        z = h.sheer(x) + (.0 if w > .2 else -.05)
        p.box((x, 0, z - .012), (w, 2 * y, .032), "BO_Hewn", .009, rot=(rnd.uniform(-.8, .8), 0, rnd.uniform(-1.5, 1.5)))
        for s in (-1, 1):
            for d in (-.3, .3):
                for k in range(3):
                    xx = x + w * d + (k - 1) * .011
                    p.tube([(xx, s * (y - .075), z + .010), (xx, s * (y - .02), z + .016), (xx, s * (y + .022), z - .010), (xx, s * (y + .018), z - .07),
                            (xx, s * (y - .05), z - .075), (xx, s * (y - .08), z - .03)], .0052, "BO_Rope", 5)
    # an old split, stitched with cane over a strip of pitch
    def on(x, v, s, o):
        q, n = h.at(x, v), h.normal(x, v)
        return Vector((q.x + n.x * o, s * (q.y + n.y * o), q.z + n.z * o))
    v0 = h.v_at(1.45, .16)
    path = [on(.95 + .055 * i, v0 + .010 * math.sin(i * 1.1), 1, .004) for i in range(17)]
    for i in range(16):
        ring_ = path[i:i + 2]
        p.tube([ring_[0], (ring_[0] + ring_[1]) / 2, ring_[1]], .013 + .003 * math.sin(i * 2.1), "RF_Rubber", 6, bend=False)
    for i in range(1, 16):
        q = path[i]
        x = q.x
        p.tube([on(x - .012, v0 - .055, 1, .0), on(x - .006, v0 - .03, 1, .016), on(x + .004, v0 + .03, 1, .016), on(x + .012, v0 + .055, 1, .0)], .0042, "BO_Cane", 5)
    # the ends: carved grips, a worn painter through the bow
    for e in (-1, 1):
        x = e * 2.52
        z = h.sheer(x)
        p.box((e * 2.50, 0, z - .022), (.20, .085, .05), "BO_Hewn", .016, rot=(0, -e * 8, 0))
        p.cyl((e * 2.47, -.055, z - .02), (e * 2.47, .055, z - .02), .017, "RF_Dark", 12, ch=0)
    zb = h.sheer(2.47)
    pts = [(2.47, .06, zb - .02), (2.42, .085, zb + .03), (2.2, .05, zb + .035), (2.05, .10, h.sheer(2.05) - .02), (1.9, .05, .15), (1.75, -.06, .105)]
    rope(p, pts, .009)
    ring(p, (2.47, 0, zb - .02), (1, 0, .2), .062, .009, "BO_Rope", 18, 6)
    coil(p, (1.62, 0, .080), .15, 4, 2, .009)
    # what lies in it: half a gourd for bailing, a stone anchor in a cane cage, a hand line on its board, a spare paddle
    with p.at(T(-1.72, .04, .115) @ R(18, 24, 30)):
        n = 20
        prof = [(.0, -.075), (.055, -.066), (.090, -.030), (.098, .012), (.092, .012), (.084, -.028), (.05, -.058), (.0, -.066)]
        p.lathe(prof, "BO_Cane", n, cap=(False, False))
        p.cyl((.09, 0, 0), (.20, 0, .012), .013, "BO_Cane", 8)
    v = []
    for a in range(9):
        for b in range(14):
            t, u = math.pi * a / 8, 2 * math.pi * b / 14
            q = Vector((math.sin(t) * math.cos(u) * .11, math.sin(t) * math.sin(u) * .085, math.cos(t) * .07))
            q *= 1 + .16 * noise.noise(q * 14)
            v.append(tuple(q))
    f = [(a * 14 + b, a * 14 + 14 + b, a * 14 + 14 + (b + 1) % 14, a * 14 + (b + 1) % 14) for a in range(8) for b in range(14)]
    with p.at(T(.45, .10, .145) @ R(0, 0, 25)):
        p.add(v, f, "RF_Concrete")
        for a in (0, 60, 120):
            with p.at(R(90, 0, a)):
                ring(p, (0, 0, 0), (0, 0, 1), .088, .006, "BO_Cane", 22, 5)
        ring(p, (0, 0, 0), (0, 0, 1), .106, .006, "BO_Cane", 22, 5)
    with p.at(T(-.52, -.12, .10) @ R(0, 0, 70)):
        p.box((0, 0, 0), (.20, .085, .014), "BO_Hewn", .004)
        for k in range(12):
            p.tube([(-.06 + .010 * k, -.047, 0), (-.06 + .010 * k, -.03, .011), (-.06 + .010 * k, .03, .011), (-.06 + .010 * k, .047, 0)], .0035, "BO_Twine", 4, bend=.01)
    paddle(p, T(-.35, .13, .125) @ R(0, 0, 178) @ R(0, 1.5, 0), 1.38)
    # a mat of split cane under the seats keeps feet out of the bilge
    for x0 in (-.86, .62, 1.22):
        for k in range(9):
            y = -.15 + .3 * k / 8
            p.box((x0 + .12, y, .086 + .10 * abs(y) ** 1.6), (.46, .022, .007), "BO_Cane", .002, rot=(0, rnd.uniform(-.5, .5), rnd.uniform(-1, 1)))
        for d in (-.08, .30):
            p.tube([(x0 + d, -.17, .097), (x0 + d, 0, .092), (x0 + d, .17, .097)], .0045, "BO_Rope", 5)
    p.part("Paddle", (-.62, -.40, .52))
    paddle(p, T(-.62, -.47, .52) @ R(0, 52, 0) @ R(0, 0, 0), 1.42, mid=.42)
    p.body()


def paddle(p, m, L, mid=0.0):
    """A one-piece paddle along x: T grip, oval shaft, a leaf blade with a rib. `mid`: how far along the origin sits."""
    with p.at(m @ T(-mid, 0, 0)):
        rs = []
        n = 12
        for x, w, t in ((0, .017, .016), (.05, .015, .014), (.4, .0155, .0145), (L - .56, .017, .016), (L - .50, .024, .016), (L - .40, .055, .0125), (L - .26, .082, .010),
                        (L - .12, .080, .0085), (L - .04, .052, .007), (L, .012, .005)):
            rs.append([(x, w * math.cos(2 * math.pi * k / n), t * math.sin(2 * math.pi * k / n) * (1 + .5 * (abs(math.cos(2 * math.pi * k / n)) < .3 and x > L - .5))) for k in range(n)])
        p.rings(rs, "BO_Hewn", grain=(1, 0, 0))
        p.cyl((-.004, -.055, 0), (-.004, .055, 0), .015, "BO_Hewn", 12, ch=.005)
        for k in range(7):
            ring(p, (L - .60 + .010 * k, 0, 0), (1, 0, 0), .018, .0045, "BO_Rope", 12, 5)


# ------------------------------------------------------------------ shared by the two engine boats
def house_box(p, x0, x1, y, z0, z1, mat="BO_White", board=.12, wins=(), door=None, post=.07, dark=None):
    """A boarded cabin: upright tongue-and-groove boards between corner posts, windows cut out of them, lined inside.
    wins: (side 'f','b','l','r', centre along, centre height, width, height); door (side, centre, width, top)."""
    walls = {"f": (x1, 0, y * 2, 0), "b": (x0, 0, y * 2, 180), "l": ((x0 + x1) / 2, y, x1 - x0, 90), "r": ((x0 + x1) / 2, -y, x1 - x0, -90)}
    for side, (cx, cy, w, yaw) in walls.items():
        with p.at(T(cx, cy, 0) @ R(0, 0, yaw)):                  # local +x out, y along
            cuts = [(c, hh, ww, h2) for sd, c, hh, ww, h2 in wins if sd == side]
            dr = [d for d in (door or []) if d[0] == side]
            n = round(w / board)
            for i in range(n):
                a, b = -w / 2 + w * i / n, -w / 2 + w * (i + 1) / n
                m = (a + b) / 2
                spans = [(z0, z1)]
                for c, hh, ww, h2 in cuts:
                    if abs(m - c) < ww / 2 + .02:
                        spans = [(l, min(u, hh - h2 / 2)) for l, u in spans if l < hh - h2 / 2] + [(max(l, hh + h2 / 2), u) for l, u in spans if u > hh + h2 / 2]
                for _, c, ww, t in dr:
                    if abs(m - c) < ww / 2:
                        spans = [(max(l, t), u) for l, u in spans if u > t]
                for l, u in spans:
                    if u - l > .02:
                        p.box((-.018, m, (l + u) / 2), (.030, w / n - .004, u - l), mat, .005)
                        p.box((-.045, m, (l + u) / 2), (.016, w / n - .001, u - l), dark or mat, 0)
            for c, hh, ww, h2 in cuts:
                window(p, (-.012, c, hh), ww - .02, h2 - .02, 0, mat)
            for _, c, ww, t in dr:
                for s in (-1, 1):
                    p.box((-.02, c + s * (ww / 2), (z0 + t) / 2), (.075, .05, t - z0), mat, .006)
                p.box((-.02, c, t + .02), (.075, ww + .05, .05), mat, .006)
    for sx in (x0, x1):
        for s in (-1, 1):
            p.box((sx, s * y, (z0 + z1) / 2), (post, post, z1 - z0), mat, .012)


def roof(p, x0, x1, y, z, mat="BO_Green", crown=.07, over=.12, t=.045):
    """A canvas-and-paint cabin roof with a curve across, a batten along its edge and a grab rail."""
    n = 12
    A, B = x0 - over, x1 + over * 1.6
    w = y + over
    top = lambda q: z + crown * (1 - (q / w) ** 2)
    nx = 6
    rows = [[(A + (B - A) * i / nx, -w + 2 * w * k / n, top(-w + 2 * w * k / n) + t) for i in range(nx + 1)] for k in range(n + 1)]
    skin(p, rows, mat, False, lambda q: (q[0] / 1.5 + .3, q[1] / 1.5))
    skin(p, [[(a, b, c - t) for a, b, c in r] for r in rows], "BO_White", True, lambda q: (q[0] / 1.5, q[1] / 1.5))
    for s in (-1, 1):
        p.box(((A + B) / 2, s * w, z + t / 2), (B - A + .02, .028, t + .035), "BO_White", .008)
    for x in (A, B):
        for k in range(n):
            a, b = -w + 2 * w * k / n, -w + 2 * w * (k + 1) / n
            m = (a + b) / 2
            p.box((x, m, (top(a) + top(b)) / 2 + t / 2), (.028, (b - a) * 1.02, t + .035), "BO_White", .004, rot=(math.degrees(math.atan2(top(b) - top(a), b - a)), 0, 0))
    for s in (-1, 1):
        yy = s * (w - .14)
        p.tube([(x0 + .15, yy, top(yy) + t + .055), (x1 - .15, yy, top(yy) + t + .055)], .013, "RF_Galv", 8, bend=False)
        for k in range(4):
            x = x0 + .15 + (x1 - x0 - .3) * k / 3
            p.cyl((x, yy, top(yy) + t - .01), (x, yy, top(yy) + t + .055), .010, "RF_Galv", 8, ch=0)
    return top


def steel_mast(p, x, y, z0, z1, r, mat="BO_Buff"):
    p.lathe([(r * 1.7, z0), (r * 1.7, z0 + .03), (r * 1.08, z0 + .035), (r, z0 + .3), (r * .72, z1), (r * .3, z1 + .02)], mat, 22, m=T(x, y, 0))
    kit.spin(p, (x, y, z0 + .03), (0, 0, 1), 8, r * 1.45, lambda q, o: p.bolt(q, (0, 0, 1), .010, "RF_Steel"))


def block(p, c, r=.06, mat="BO_Ochre"):
    """A wooden pulley block with its sheave, hanging."""
    x, y, z = c
    p.lathe([(r * .55, -r * .28), (r, -r * .22), (r, r * .22), (r * .55, r * .28)], mat, 16, m=T(x, y, z) @ R(90, 0, 0))
    p.cyl((x, y - r * .36, z), (x, y + r * .36, z), r * .22, "RF_Steel", 10)
    p.box((x, y, z), (r * .5, r * .7, r * 2.3), "RF_Steel", .004)
    ring(p, (x, y, z + r * 1.35), (1, 0, 0), r * .3, r * .09, "RF_Steel", 12, 6)


def strakes(p, h, n, mat, over=.017, x_n=46, a=0.0, b=1.0, start=.07):
    """Lapped planking: every plank stands proud of the one under it by its own thickness, with a row of rivets along the lap."""
    X = h.xs(x_n, a, b)
    V = [start * i / 2 for i in range(3)]
    for s in (1, -1):
        skin(p, mir([[h.at(x, v) for x in X] for v in V], s), mat, s > 0)
        for i in range(n):
            v0, v1 = start + (1 - start) * i / n - .012, start + (1 - start) * (i + 1) / n
            rows = []
            for v, o in ((v0, .0), (v0, over), (v0 + .006, over + .003), ((v0 + v1) / 2, over * .62 + .003), (v1, .003)):
                rows.append([h.at(x, v) + h.normal(x, v) * o for x in X])
            skin(p, mir(rows, s), mat, s > 0)
            for k in range(2, x_n - 1):
                for d in (.0, .5):
                    x = X[k] + (X[1] - X[0]) * d
                    q, m = h.at(x, v0 + .014) + h.normal(x, v0 + .014) * (over * .96 + .003), h.normal(x, v0 + .014)
                    if q.z > -.05 and q.y > .05:
                        p.bolt((q.x, q.y * s, q.z), (m.x, m.y * s, m.z), .0055, "RF_Dark", .0022)


def transom(p, h, mat, off=.012):
    """The flat stern: a fan closed over the last section."""
    x = -h.L / 2
    V = [i / 18 for i in range(19)]
    L = [h.at(x, v) for v in V]
    pts = [Vector((x - off, q.y + .016, q.z)) for q in L] + [Vector((x - off, -q.y - .016, q.z)) for q in L[::-1]]
    mid = Vector((x - off, 0, (L[0].z + L[-1].z) / 2))
    v = [tuple(mid)] + [tuple(q) for q in pts] + [(q.x + .05, q.y, q.z) for q in pts]
    n = len(pts)
    f = [(0, i + 1, i + 2) for i in range(n - 1)] + [(0, n, 1)]
    f += [(i + 1, n + 1 + i, n + 2 + i, i + 2) for i in range(n - 1)]
    p.add(v, f, mat, [[(v[k][1] / 4 + .4, (v[k][2] + KEEL) / 4) for k in q] for q in f])


def stem_bar(p, h, mat, x0, half, deep, up=.02):
    """Keel and stem in one: a bar along the hull's own lowest line, from x0 round the forefoot to the top of the bow."""
    X = [x0 + (h.L / 2 * h.stem_from - x0) * i / 6 for i in range(6)] + [h.L / 2 * (h.stem_from + (1 - h.stem_from) * i / 24) for i in range(25)]
    line = [Vector((x, 0, h.keel(x))) for x in X]
    line[-1].z += up
    a, b = [], []
    for i, q in enumerate(line):
        d = (line[min(i + 1, len(line) - 1)] - line[max(i - 1, 0)]).normalized()
        o = Vector((d.z, 0, -d.x))                          # out of the hull: down under the keel, forward at the stem
        a.append(q + o * deep)
        b.append(q - o * .10)
    n = len(line)
    v = [(q.x, s * w, q.z) for s in (-1, 1) for row, w in ((a, half * .7), (b, half)) for q in row]
    A, B, C, D = 0, n, 2 * n, 3 * n
    f = []
    for i in range(n - 1):
        f += [(A + i, A + i + 1, B + i + 1, B + i), (D + i, D + i + 1, C + i + 1, C + i), (C + i, C + i + 1, A + i + 1, A + i)]
    f += [(A, B, D, C), (A + n - 1, C + n - 1, D + n - 1, B + n - 1)]
    p.add(v, f, mat, [[huv(v[k]) for k in q] for q in f])
    return a


def rudder(p, x, z0, z1, w, t, mat, stock_top, name="Rudder"):
    p.part(name, (x, 0, (z0 + z1) / 2))
    prof = [(x - w, z0 + .08), (x - w * .96, z0 + .02), (x - w * .5, z0), (x + w * .16, z0 + .02), (x + w * .16, z1), (x - w * .9, z1), (x - w, z1 - .10)]
    n = len(prof)
    v = [(a, d * t / 2 * (1.0 if a > x - w * .6 else .55), b) for d in (-1, 1) for a, b in prof]
    f = [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))] + [(i, n + i, n + (i + 1) % n, (i + 1) % n) for i in range(n)]
    p.add(v, f, mat, [[huv(v[k]) for k in q] for q in f])
    for z in (z0 + .12, (z0 + z1) / 2, z1 - .10):
        for d in (-1, 1):
            p.box((x - w * .38, d * (t / 2 + .006), z), (w * .9, .012, .05), mat if "Hull" not in mat else "BO_Oxide", .003)
            for k in range(4):
                p.bolt((x - w * .72 + w * .22 * k, d * (t / 2 + .012), z), (0, d, 0), .010, "RF_Galv")
    p.cyl((x, 0, z0 - .02), (x, 0, stock_top), .030, "RF_Galv", 14)
    p.body()


def ship_wheel(p, c, r, tilt):
    p.part("Helm", c)
    ax = Vector((-math.cos(math.radians(tilt)), 0, math.sin(math.radians(tilt))))
    ring(p, c, ax, r, .015, "BO_Ochre", 32, 8)
    disc(p, c, ax, .045, .05, "BO_Brass", 16)
    kit.spin(p, c, ax, 6, r, lambda q, o: p.cyl(Vector(c) + o * .03, Vector(c) + o * (r + .085), .0105, "BO_Ochre", 8, r2=.013))
    p.body()


# ------------------------------------------------------------------ the fishing boat
FB = dict(L=8.4, B=2.7, D=.75, F=.75)


@piece("Boat_Fishing", (9, 3))
def fishing(p):
    h = Hull(8.4, 2.66, .55, .75, bow_rise=.62, stern_rise=.10, transom=.80, mid=.42, stem=.80, lift=.50, full=.50, bow_v=1.30, sharp=2.15)
    deck = .35
    X = h.xs(40)
    strakes(p, h, 11, "BO_WoodHull")
    transom(p, h, "BO_WoodHull")
    # keel, stem and the deadwood with the screw's gap
    front = stem_bar(p, h, "BO_WoodHull", .6, .045, .10)
    keel = [(-2.95, -.72), (.9, -.655), (.9, -.50), (-1.6, -.46), (-2.95, -.20)]
    n = len(keel)
    v = [(a, d * .045, b) for d in (-1, 1) for a, b in keel]
    f = [(i, (i + 1) % n, n + (i + 1) % n, n + i)[::-1] for i in range(n)]
    f += [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))]
    p.add(v, f, "BO_WoodHull", [[huv(v[k]) for k in q] for q in f])
    p.box((-3.5, 0, -.70), (1.15, .07, .05), "RF_Dark", .008)                    # the shoe the rudder stands on
    p.tube([q + Vector((.004, 0, 0)) for q in front[12:]], .022, "RF_Galv", 8, bend=False)       # iron on the stem
    rudder(p, -3.78, -.66, -.10, .42, .05, "BO_WoodHull", .72)
    p.lathe([(.05, 0), (.075, .05), (.075, .22), (.05, .27)], "BO_Brass", 18, m=T(-3.02, 0, -.40) @ R(0, -90, 0) @ T(0, 0, -.12))
    p.cyl((-3.25, 0, -.40), (-2.7, 0, -.40), .026, "RF_Steel", 14)
    p.part("Propeller", (-3.30, 0, -.40))
    propeller(p, (-3.30, 0, -.40), .235, 3)
    p.body()
    for z in (-.58, .02):
        p.box((-4.13, 0, z + .0), (.18, .10, .06), "RF_Galv", .008)
    # inside: bulwark boards, frames, the covering board and cap
    for s in (1, -1):
        rows = []
        for k in range(5):
            r = []
            for x in X:
                low = max(deck - .03, h.keel(x) + .03)
                z = low + (h.sheer(x) - low) * k / 4
                r.append(Vector((x, h.inside(x, z, .035), z)))
            rows.append(r)
        skin(p, mir(rows, s), "BO_White", s < 0, lambda q: (q[0] / 1.5, q[2] / 1.5))
        for x in [-3.95 + .42 * i for i in range(19)]:
            top = h.sheer(x) - .01
            lo, hi = h.inside(x, deck, .035), h.inside(x, top, .035)
            if lo < .12:
                continue
            d = Vector((x, s * hi, top)) - Vector((x, s * lo, deck))
            c = (Vector((x, s * hi, top)) + Vector((x, s * lo, deck))) / 2 - Vector((0, s * .026, 0))
            p.box(c, (.052, .055, d.length), "BO_White", .008, rot=(-math.degrees(math.atan2(d.y, d.z)), 0, 0))
        pts = [Vector((x, s * (h.inside(x, h.sheer(x) - .16, .035) - .012), h.sheer(x) - .16)) for x in X[1:-2]]
        run(p, pts, [(-.012, -.045), (.012, -.045), (.012, .045), (-.012, .045)], "BO_White")
    planks(p, h, deck, -4.14, 3.9, .105, hole=(-1.75, -.85, .52), off=.04)
    sheer_cap(p, h, .15, .042, "BO_Ochre", 0, .992, 40, .0, .55)
    p.box((-4.16, 0, h.sheer(-4.2) + .021), (.14, 2 * h.at(-4.2, 1).y + .06, .042), "BO_Ochre", .010)
    p.box((-4.17, 0, (deck + h.sheer(-4.2)) / 2), (.05, 2 * h.at(-4.2, 1).y - .04, h.sheer(-4.2) - deck), "BO_White", .005)
    for s in (1, -1):                                        # rubbing strake with a half-round iron
        pts = [h.at(x, .90) for x in h.xs(40, .0, .965)]
        nn = [h.normal(q.x, .90) for q in pts]
        Q = [Vector((q.x + m.x * .03, s * (q.y + m.y * .03), q.z)) for q, m in zip(pts, nn)]
        prof = [(-.03, -.035), (.024, -.030), (.032, -.018), (.032, .018), (.024, .030), (-.03, .035)]
        run(p, Q, prof[::-1] if s < 0 else [(-a, b) for a, b in prof], "BO_Ochre")
        W = [q + Vector((0, s * .034, 0)) for q in Q]
        p.tube(W[1:], .012, "RF_Galv", 6, bend=False)
        for x in (-3.4, -2.6, .1, 2.0):                    # scuppers
            q, m = h.at(x, h.v_at(x, deck + .045)), h.normal(x, h.v_at(x, deck + .045))
            p.box((x, s * (q.y + .012), deck + .045), (.16, .06, .045), "RF_Dark", .010)
    for x, s in ((-2.7, 1), (-.9, 1), (.9, 1), (2.45, 1), (-2.9, -1), (.5, -1), (2.35, -1)):
        fender(p, h, x, s, .25 + .02 * ((x * 10) % 3) / 3)
    # ---- wheelhouse over x .15 .. 1.95; the helmsman sits at (1.0, -.25, 1.15)
    x0, x1, y, zr = .12, 1.95, .86, 2.42
    wins = [("f", -.52, 1.92, .46, .62), ("f", 0, 1.92, .46, .62), ("f", .52, 1.92, .46, .62), ("l", -.42, 1.92, .60, .56), ("l", .42, 1.92, .60, .56),
            ("r", .42, 1.92, .60, .56), ("r", -.42, 1.92, .60, .56), ("b", .45, 1.92, .46, .50)]
    house_box(p, x0, x1, y, deck, zr, "BO_White", .115, wins, [("b", -.28, .66, 2.20)])
    top = roof(p, x0, x1, y, zr, "BO_Green")
    with p.at(T(x0 - .03, .28 + .33, deck) @ R(0, 0, 62)):               # the door stands open, hooked back
        for k in range(5):
            p.box((-.0, .065 + .13 * k, .93), (.028, .126, 1.80), "BO_Green", .005)
        for z in (.25, 1.6):
            p.box((-.022, .325, z), (.02, .62, .10), "BO_Green", .005)
        p.cyl((-.03, .60, .95), (-.07, .60, .95), .012, "BO_Brass", 10)
        p.tube([(-.07, .56, .95), (-.07, .64, .95)], .012, "BO_Brass", 8, bend=False)
    # inside: dash, wheel, levers, seat, floor grating, chart shelf
    p.box((1.70, 0, 1.36), (.40, 1.60, .05), "BO_Ochre", .010)
    p.box((1.58, 0, 1.24), (.03, 1.60, .22), "BO_White", .006)
    ship_wheel(p, (1.44, -.25, 1.36), .235, 14)
    p.cyl((1.44, -.25, 1.36), (1.62, -.25, 1.315), .020, "BO_Brass", 12)
    p.box((1.64, -.62, 1.42), (.14, .16, .09), "RF_Graphite", .012)
    for d, k in ((-.035, 18), (.035, -12)):
        with p.at(T(1.64, -.62 + d, 1.46) @ R(0, k, 0)):
            p.cyl((0, 0, 0), (0, 0, .15), .006, "RF_Steel", 8)
            p.lathe([(.008, .14), (.016, .152), (.012, .172), (.002, .176)], "BO_LampRed" if d < 0 else "RF_Rubber", 12)
    for k in range(4):
        kit.gauge(p, (1.57, -.12 + .15 * k, 1.27), (-1, 0, 0), .045 if k else .06)
    p.lathe([(.085, 0), (.09, .02), (.09, .07), (.075, .085)], "BO_Brass", 24, m=T(1.72, .06, 1.385))         # compass
    p.cyl((1.72, .06, 1.468), (1.72, .06, 1.474), .070, "RF_Cell", 20, ch=0)
    p.box((1.68, .52, 1.45), (.22, .34, .12), "RF_Graphite", .014)                                           # radio and its handset
    for k in range(3):
        p.cyl((1.57, .42 + .06 * k, 1.44), (1.555, .42 + .06 * k, 1.44), .014, "RF_Rubber", 12)
    p.tube([(1.57, .62, 1.44), (1.50, .66, 1.36), (1.50, .70, 1.24), (1.54, .72, 1.40)], .006, "RF_Rubber", 6)
    p.lathe([(.14, 0), (.13, .02), (.03, .035), (.028, .55), (.09, .60)], "RF_Graphite", 20, m=T(1.0, -.25, deck))
    p.box((1.0, -.25, 1.00), (.36, .38, .075), "RF_Fabric", .028)
    p.box((.83, -.25, 1.24), (.05, .34, .26), "RF_Fabric", .022, rot=(0, -8, 0))
    p.box((.60, .62, .80), (.80, .40, .05), "BO_Ochre", .010)                                                   # locker bench
    p.box((.60, .64, .57), (.76, .34, .42), "BO_White", .010)
    kit.grating(p, (1.05, -.25, deck + .03), (1.0, .85), .07, "BO_Ochre")
    # ---- roof: search lamp, two deck lamps aft, side lamps, horn, exhaust, mast with a boom
    zt = zr + .045
    p.cyl((1.55, 0, top(0) + .04), (1.55, 0, top(0) + .20), .022, "RF_Galv", 12)
    lamp(p, (1.60, 0, top(0) + .29), (1, 0, -.12), .115)
    for s in (-1, 1):
        lamp(p, (x0 - .06, s * .55, zr + .13), (-1, 0, -.75), .075)
        p.tube([(x0 + .10, s * .55, zr + .06), (x0 - .02, s * .55, zr + .16)], .010, "RF_Galv", 6, bend=False)
        p.box((1.45, s * (y + .10), zr + .20), (.24, .03, .17), "BO_Green", .006)
        p.lathe([(.030, 0), (.035, .01), (.035, .09), (.02, .11)], "BO_LampRed" if s > 0 else "BO_LampGreen", 14, m=T(1.45, s * (y + .15), zr + .14))
        p.cyl((1.45, s * (y + .15), zr + .10), (1.45, s * (y + .15), zr + .14), .040, "BO_Brass", 14)
    p.lathe([(.055, 0), (.03, .03), (.018, .10), (.018, .22)], "BO_Brass", 18, m=T(1.55, .42, top(.42) + .10) @ R(0, 90, 0) @ T(0, 0, .0) @ R(180, 0, 0))
    p.tube([(-.02, .70, deck + .02), (-.02, .70, 2.65), (-.02, .70, 3.02), (-.14, .70, 3.12)], .045, "RF_Dark", 16, bend=.12)
    for z in (.9, 1.8):
        p.box((.05, .70, z), (.14, .11, .03), "RF_Galv", .004)
    p.lathe([(.066, .62), (.066, 1.95)], "RF_Galv", 20, m=T(-.02, .70, 0), cap=(False, False))                # heat shield
    for k in range(9):
        ring(p, (-.02, .70, .72 + .14 * k), (0, 0, 1), .066, .004, "RF_Galv", 20, 5)
    steel_mast(p, -.25, 0, deck, 4.05, .062)
    p.tube([(-.25, -.42, 3.35), (-.25, .42, 3.35)], .024, "BO_Buff", 10, bend=False)
    lamp(p, (-.25, 0, 4.14), (0, 0, 1), .05)
    p.lathe([(.032, 0), (.032, .08)], "RF_Light", 14, m=T(-.25, 0, 4.13))
    # boom, its foot on the mast, raised over the stern with a block and hook
    a, b = Vector((-.33, 0, 1.55)), Vector((-3.05, .05, 3.10))
    p.cyl(a, b, .048, "BO_Buff", 16, r2=.036)
    p.box((-.31, 0, 1.55), (.10, .12, .12), "RF_Galv", .008)
    for q in ((-.25, 0, 3.90),):
        p.tube([b, q], .006, "RF_Steel", 6, bend=False)
    block(p, b + Vector((0, 0, -.14)), .06)
    block(p, (-3.05, .05, 1.90), .06)
    for d in (-.03, .0, .03):
        p.tube([b + Vector((d, 0, -.18)), Vector((-3.05 + d, .05, 1.95))], .006, "BO_Rope", 5, bend=False)
    ring(p, (-3.05, .05, 1.76), (0, 1, 0), .045, .010, "RF_Steel", 16, 6)
    p.tube([a + Vector((.03, .06, .1)), (-.33, .08, 1.1), (-.33, .10, deck + .3)], .008, "BO_Rope", 6)
    for s in (-1, 1):                                        # stays to the bulwark with turnbuckles
        e = Vector((-.95, s * (h.at(-.95, 1).y - .02), h.sheer(-.95) + .05))
        t = Vector((-.25, s * .05, 3.92))
        d = (t - e).normalized()
        p.tube([e + d * .26, t], .005, "RF_Steel", 6, bend=False)
        p.cyl(e + d * .05, e + d * .24, .014, "RF_Galv", 10)
        p.box(e + d * .01, (.05, .012, .09), "RF_Galv", .003)
    p.tube([(-.25, 0, 3.98), (1.1, 0, 3.35), (3.98, 0, 1.40)], .005, "RF_Steel", 6, bend=False)
    # ---- deck gear: fish hold with its lid half off, line hauler, engine box, net on the stern, boxes, buoys, ropes
    hx0, hx1, hy = -1.75, -.85, .52
    for s in (-1, 1):
        p.box(((hx0 + hx1) / 2, s * (hy + .02), deck + .10), (hx1 - hx0 + .12, .05, .24), "BO_Ochre", .008)
        p.box(((hx0 if s < 0 else hx1) + .035 * s, 0, deck + .10), (.05, 2 * hy, .24), "BO_Ochre", .008)
    p.box(((hx0 + hx1) / 2, 0, -.02), (hx1 - hx0, 2 * hy, .03), "RF_Galv", 0)
    for s in (-1, 1):
        p.box(((hx0 + hx1) / 2, s * hy, .16), (hx1 - hx0, .012, .38), "RF_Galv", 0)
        p.box(((hx0 if s < 0 else hx1), 0, .16), (.012, 2 * hy, .38), "RF_Galv", 0)
    for k in range(3):
        p.box((hx0 + .14 + .235 * k, .0, deck + .245), (.225, 2 * hy + .14, .035), "BO_Green", .007, rot=(0, 0, .4 * (k - 1)))
        ring(p, (hx0 + .14 + .235 * k, .30, deck + .268), (0, 0, 1), .035, .006, "RF_Galv", 14, 5)
    with p.at(T(-.72, -.10, deck + .29) @ R(0, 13, 8)):
        p.box((0, 0, 0), (.225, 2 * hy + .14, .035), "BO_Green", .007)
    p.box((-.62, -.62, deck + .22), (.50, .36, .44), "BO_White", .014)                                           # vent box and pump
    p.lathe([(.05, 0), (.05, .24), (.075, .28), (.09, .36), (.07, .43), (.035, .46)], "RF_Galv", 18, m=T(-.62, -.62, deck + .44))
    with p.at(T(-.95, -1.02, h.sheer(-.95) + .04)):                                                               # line hauler
        p.cyl((0, 0, 0), (0, 0, .32), .038, "BO_Oxide", 16)
        p.box((0, 0, .02), (.22, .16, .03), "BO_Oxide", .006)
        kitm = T(0, -.10, .42) @ R(90, 0, 0)
        p.lathe([(.05, -.07), (.17, -.055), (.175, -.045), (.075, -.008), (.075, .008), (.175, .045), (.17, .055), (.05, .07)], "RF_Galv", 28, m=kitm)
        for k in (-1, 1):                                                                                       # cheeks: hub, ribs, bolts, holes worn bright
            f = Vector((0, -.10 + k * .056, .42))
            d = Vector((0, k, 0))
            disc(p, f + d * .006, d, .062, .016, "BO_Oxide", 20)
            kit.spin(p, f + d * .014, d, 6, .044, lambda q, o, d=d: p.bolt(q, d, .0075, "RF_Steel"))
            kit.spin(p, f, d, 5, .115, lambda q, o, d=d: p.box(q + d * .003, (.016 + .080 * abs(o.x), .010, .016 + .080 * abs(o.z)), "RF_Galv", .003))
            kit.spin(p, f, d, 5, .125, lambda q, o, d=d: disc(p, q + d * .0005, d, .022, .003, "RF_Dark", 14), .63)
            ring(p, f, d, .168, .006, "RF_Rubber", 28, 6)
        p.box((0, .04, .42), (.18, .16, .16), "BO_Oxide", .012)
        p.tube([(.02, .10, .40), (.05, .14, .25), (.05, .15, .0), (.08, .16, -.38)], .012, "RF_Rubber", 8)
        rope(p, [(.12, -.10, .52), (.0, -.10, .60), (-.10, -.10, .54), (-.22, .05, .2), (-.35, .22, -.34)], .007)
    net_heap(p, (-3.42, .12, deck), .62, .88, .42, .07, 2, floats=7)
    for x, s, k in ((-2.20, 1, 12), (-2.86, -1, -96), (-1.25, 1, 4)):
        crate(p, (x, s * (.88 if x > -2.5 else 1.0), deck + .02), k, mat="BO_Green" if k != 4 else "BO_Ochre")
    crate(p, (-1.24, .87, deck + .29), 9)
    for c, r, m in (((-2.35, -.98, deck + .19), .17, "BO_Ochre"), ((-2.02, -1.0, deck + .17), .15, "BO_White"), ((-2.15, -.72, deck + .16), .14, "BO_Ochre")):
        floor_buoy(p, c, r, m)
    p.box((-2.42, 0, deck + .20), (.40, .56, .40), "BO_White", .012)                                             # the box people sit on aft
    p.box((-2.42, 0, deck + .42), (.46, .62, .035), "BO_Ochre", .010)
    for s in (-1, 1):                                        # side benches at x -.6
        p.box((-.30, s * .98, deck + .40), (.62, .28, .034), "BO_Ochre", .009)
        for d in (-.24, .24):
            p.box((-.30 + d, s * .98, deck + .19), (.045, .24, .38), "BO_White", .007)
    coil(p, (-.28, .30, deck + .02), .19, 4, 2)
    lifebuoy(p, (1.0, -(y + .07), 1.20), (0, -1, 0), .27)
    # ---- foredeck: anchor on its roller, chain, windlass, bitts, coil, hatch
    zf = deck
    bitts(p, (2.75, 0, zf + .02), 90, .9)
    p.box((2.30, 0, zf + .10), (.52, .52, .18), "BO_White", .014)
    p.box((2.30, 0, zf + .21), (.60, .60, .04), "BO_Green", .010)
    zb = h.sheer(3.9)
    p.box((4.12, 0, zb + .06), (.62, .16, .035), "RF_Galv", .006)
    for s in (-1, 1):
        p.box((4.36, s * .062, zb + .11), (.16, .010, .12), "RF_Galv", .003)
    p.lathe([(.045, -.05), (.026, 0), (.045, .05)], "RF_Galv", 16, m=T(4.37, 0, zb + .11) @ R(90, 0, 0))
    p.box((4.02, 0, zb + .13), (.78, .030, .055), "RF_Galv", .008, rot=(0, 4, 0))
    p.cyl((3.72, -.24, zb + .16), (3.72, .24, zb + .16), .014, "RF_Galv", 10)
    for s in (-1, 1):                                        # flukes
        p.prism([(0, 0), (.30, .05), (.34, .0), (.30, -.05)], .012, "RF_Galv", T(4.38, .05 * s, zb + .10) @ R(0, 58, 0) @ R(90 + 24 * s, 0, 0), .003)
    prev = None
    for k in range(26):
        t = k / 25
        q = Vector((3.66 - 1.0 * t, .03 * math.sin(9 * t), zb + .13 - (zb + .10 - zf) * min(1, t * 1.9) ** 1.3 + .02))
        if prev is not None:
            d = (q - prev).normalized()
            ax = d.cross(Vector((0, 0, 1))) if k % 2 else Vector((0, 0, 1)).cross(d).cross(d)
            ring(p, (q + prev) / 2, ax, .017, .0055, "RF_Galv", 10, 5)
        prev = q
    coil(p, (3.15, -.33, zf + .02), .16, 4, 2, .011)
    for s in (-1, 1):
        cleat(p, (-3.7, s * (h.at(-3.7, 1).y - .02), h.sheer(-3.7) + .042), 0, 1.1)
        cleat(p, (2.6, s * (h.at(2.6, 1).y - .02), h.sheer(2.6) + .042), -14 * s, 1.1)
        p.tube([(3.7, s * .36, h.sheer(3.7) + .02), (3.55, s * .46, h.sheer(3.55) + .52), (2.35, s * (h.at(2.35, 1).y - .06), h.sheer(2.35) + .50), (2.1, s * (h.at(2.1, 1).y - .04), h.sheer(2.1) + .02)], .015, "RF_Galv", 8, bend=.12)
        for x in (2.75, 3.15):
            p.cyl((x, s * (h.at(x, 1).y - .05), h.sheer(x)), (x, s * (h.at(x, 1).y - .055 - .02 * (x - 2.35)), h.sheer(x) + .505), .012, "RF_Galv", 8)
    # a gaff and a boat hook lashed on the roof
    for s, L in ((1, 2.0), (-1, 1.7)):
        p.cyl((.05, s * .30, top(.3) + .075), (.05 + L, s * .30, top(.3) + .075), .014, "BO_Ochre", 10)
        p.tube([(.05 + L, s * .30, top(.3) + .075), (.20 + L, s * .30, top(.3) + .075), (.22 + L, s * .30, top(.3) + .11), (.16 + L, s * .30, top(.3) + .135)], .008, "RF_Steel", 7, bend=.03)
    for a, b in ((-4.2, -1.4), (-1.4, 1.4), (1.4, 4.15)):    # solid: the hull in three lumps, the house
        p.hull([(x, q.y * t, q.z) for x in (a, (a + b) / 2, b) for v in (.05, .4, 1) for t in (1, -1) for q in (h.at(x, v),)])
    p.hull([(a, b, c) for a in (x0, x1) for b in (-y, y) for c in (deck, zr + .1)])


# ------------------------------------------------------------------ the coaster
@piece("Boat_Cargo", (16, 5))
def coaster(p):
    h = Hull(15.2, 4.54, 1.10, 1.35, bow_rise=.85, stern_rise=.35, transom=.74, mid=.45, stem=.86, lift=.62, full=.30, bow_v=1.05, sharp=3.0)
    deck = .95
    mat = "BO_SteelHull"
    X = h.xs(76)
    V = [0, .02, .06, .12, .2, .28, .36, .44, .52, .60, .68, .76, .84, .92, 1.0]
    # plates pushed in a little between the frames, as an old steel side is
    def plate(x, v):
        q, n = h.at(x, v), h.normal(x, v)
        fr = (x / .62) % 1
        dent = -.012 * math.sin(math.pi * fr) ** 2 * min(1, 4 * v * (1.02 - v)) * (.5 + noise.noise(Vector((x * .5, v * 3, 1))) + .3)
        return q + n * dent
    fine = h.xs(152)
    for s in (1, -1):
        skin(p, mir([[plate(x, v) for x in fine] for v in V], s), mat, s > 0)
        for v in (.30, .56, .80):                               # lapped plate edges with their weld
            rows = [[h.at(x, v + a) + h.normal(x, v + a) * o for x in X[1:-1]] for a, o in ((-.006, -.002), (-.004, .009), (.004, .006), (.010, -.002))]
            skin(p, mir(rows, s), mat, s > 0)
        for i, x in enumerate([-6.9 + 1.15 * k for k in range(13)]):
            for j, (a, b) in enumerate(((.06, .30), (.30, .56), (.56, .80), (.80, .99))):
                xx = x + .55 * (j % 2)
                if h.keel(xx) > .2:
                    continue
                q = [h.at(xx, a + (b - a) * k / 6) + h.normal(xx, a + (b - a) * k / 6) * .001 for k in range(7)]
                q = [Vector((c.x, c.y * s, c.z)) for c in q]
                rs = []
                for c in q:
                    rs.append([c + Vector((.011, 0, 0)), c + Vector((0, s * .006, .0)), c + Vector((-.011, 0, 0))])
                skin(p, rs, mat, s > 0)
        for v, r in ((.905, .055), (.70, .045)):                # rubbing bars, half pipes with worn faces
            pts = [h.at(x, v) for x in h.xs(60, .015, .93 if v > .8 else .86)]
            p.tube([Vector((q.x, s * (q.y + .012), q.z)) for q in pts], r, "BO_Oxide", 10, bend=False)
        for x in (-5.4, -2.5, -.4, 1.7, 3.8):                    # freeing ports with a bar, a stain is in the paint
            q = h.at(x, h.v_at(x, deck + .11))
            p.box((x, s * (q.y - .005), deck + .11), (.42, .05, .15), "RF_Dark", .03)
            p.box((x, s * (q.y + .018), deck + .11), (.44, .016, .018), "BO_Oxide", .004)
        # draught marks fore and aft
        for x in (6.0, -6.6):
            for k in range(6):
                z = -.45 + .2 * k
                q, n = h.at(x, h.v_at(x, z)), h.normal(x, h.v_at(x, z))
                if q.y > .05:
                    p.box((x, s * (q.y + n.y * .002), z), (.10 if k % 2 else .06, .006, .018), "BO_White", 0)
        # bulwark inside, stanchions, cap
        rows = []
        for k in range(4):
            r = []
            for x in X:
                low = max(deck - .03, h.keel(x) + .03)
                z = low + (h.sheer(x) - low) * k / 3
                r.append(Vector((x, h.inside(x, z, .02), z)))
            rows.append(r)
        skin(p, mir(rows, s), "BO_Buff", s < 0, lambda q: (q[0] / 3, (q[2] - deck) / 3 + .3))
        for x in [-6.9 + .95 * i for i in range(15)]:
            lo, hi = h.inside(x, deck, .02), h.inside(x, h.sheer(x) - .03, .02)
            if lo < .35:
                continue
            z = h.sheer(x) - .03
            v = [(x + d * .006, s * a, b) for d in (-1, 1) for a, b in ((lo, deck), (lo - .24, deck), (hi - .07, z), (hi, z))]
            p.add(v, [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2)] if s > 0 else [(3, 2, 1, 0), (4, 5, 6, 7), (1, 5, 4, 0), (2, 6, 5, 1)], "BO_Buff")
    transom(p, h, mat)
    sheer_cap(p, h, .13, .035, "BO_Oxide", 0, .994, 60, 0, .6)
    p.box((-7.58, 0, h.sheer(-7.6) + .017), (.12, 2 * h.at(-7.6, 1).y, .035), "BO_Oxide", .008)
    p.box((-7.57, 0, (deck + h.sheer(-7.6)) / 2), (.05, 2 * h.at(-7.6, 1).y - .04, h.sheer(-7.6) - deck), "BO_Buff", .004)
    zb = h.sheer(7.1)                                        # the plate that ties the two sides at the stem
    p.prism([(-.75, -h.half(6.85)), (.0, -.05), (.42, -.03), (.42, .03), (.0, .05), (-.75, h.half(6.85))], .02, "BO_Oxide", T(7.14, 0, zb + .012) @ R(0, -6.5, 0) @ R(90, 0, 0), .004)
    # keel bar, stem bar, skeg, shaft, screw, rudder
    stem_bar(p, h, mat, 1.0, .035, .06)
    kb = [(-5.6, -1.16), (1.4, -1.16), (1.4, -1.0), (-3.6, -1.0), (-5.6, -.42)]
    n = len(kb)
    v = [(a, d * .035, b) for d in (-1, 1) for a, b in kb]
    f = [(i, (i + 1) % n, n + (i + 1) % n, n + i)[::-1] for i in range(n)] + [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))]
    p.add(v, f, mat, [[huv(v[k]) for k in q] for q in f])
    p.box((-6.25, 0, -1.10), (1.6, .10, .06), "RF_Dark", .012)
    p.lathe([(.075, 0), (.11, .06), (.11, .42), (.075, .48)], "BO_Oxide", 20, m=T(-5.95, 0, -.66) @ R(0, 90, 0))
    p.part("Propeller", (-6.12, 0, -.66))
    propeller(p, (-6.12, 0, -.66), .40, 4)
    p.body()
    rudder(p, -6.68, -1.05, -.22, .62, .07, mat, 1.0)
    # ---- deck: steel plates with raised tread, seams, a hatch
    hx0, hx1, hy = -2.75, 3.15, 1.45
    xs = [-7.55 + .62 * i for i in range(25)]
    for i in range(len(xs) - 1):
        a, b = xs[i], min(xs[i + 1], 7.3)
        ya, yb = h.inside(a, deck, .02), h.inside(b, deck, .02)
        if ya < .05 and yb < .05:
            continue
        for s in (1, -1):
            for k in range(3):
                q = [(a + .002, s * ya * k / 3), (b - .002, s * yb * k / 3), (b - .002, s * yb * (k + 1) / 3), (a + .002, s * ya * (k + 1) / 3)]
                if hx0 < (a + b) / 2 < hx1 and max(abs(c[1]) for c in q) < hy:
                    continue
                jz = p.rng.uniform(-.0012, .0012)
                m = Vector((0, 0, 0))
                v = [(c[0], c[1], deck + jz) for c in q]
                p.add(v, [(0, 1, 2, 3) if s > 0 else (3, 2, 1, 0)], "BO_Oxide", [[(c[0] / 3 + .13 * i, c[1] / 3 + .5 + .21 * k) for c in (q if s > 0 else q[::-1])]])
                if .25 < abs(q[2][1]):
                    u = .13
                    y0, y1 = min(abs(q[0][1]), abs(q[1][1])) + .06, min(abs(q[2][1]), abs(q[3][1])) - .05
                    yy = y0
                    while yy < y1:                            # tread bars, crossed like a chequer plate, only where people walk
                        for e in range(4):
                            xx = a + .08 + .15 * e + (.07 if int(yy / u) % 2 else 0)
                            if xx < b - .04:
                                p.box((xx, s * yy, deck + jz + .0015), (.050, .010, .004), "BO_Oxide", .0008, rot=(0, 0, 45 if (int(yy / u) + e) % 2 else -45))
                        yy += u
    skin(p, [[(x, s * h.inside(x, deck, .02), deck - .006) for x in X] for s in (-1, 1)], "RF_Dark", True, None)
    # ---- the hatch: coaming with stays, boards under a lashed tarpaulin drawn back at one end
    zc = 1.55
    for s in (1, -1):
        p.box(((hx0 + hx1) / 2, s * hy, (deck + zc) / 2), (hx1 - hx0 + .06, .022, zc - deck), "BO_Buff", .004)
        p.box((hx0 if s < 0 else hx1, 0, (deck + zc) / 2), (.022, 2 * hy, zc - deck), "BO_Buff", .004)
        p.tube([(hx0, s * hy, zc), (hx1, s * hy, zc)], .030, "BO_Buff", 10, bend=False)
        p.tube([(hx0 if s < 0 else hx1, -hy, zc), (hx0 if s < 0 else hx1, hy, zc)], .030, "BO_Buff", 10, bend=False)
        for k in range(9):
            x = hx0 + .32 + (hx1 - hx0 - .64) * k / 8
            v = [(x + d * .006, s * a, b) for d in (-1, 1) for a, b in ((hy + .01, deck), (hy + .20, deck), (hy + .05, zc - .10), (hy + .01, zc - .10))]
            p.add(v, [(0, 1, 2, 3), (7, 6, 5, 4), (1, 5, 6, 2)] if s < 0 else [(3, 2, 1, 0), (4, 5, 6, 7), (2, 6, 5, 1)], "BO_Buff")
            p.box((x + .3, s * (hy + .03), zc - .14), (.05, .05, .07), "RF_Galv", .006)          # cleats with wedges
            p.box((x + .3, s * (hy + .045), zc - .10), (.10, .028, .030), "BO_Ochre", .005, rot=(0, 6, 0))
    nb = 24
    w = (hx1 - hx0) / nb
    for k in range(nb):
        x = hx0 + w * (k + .5)
        if k in (20, 21):
            continue                                            # two boards lie off, the hold is dark below
        p.box((x, p.rng.uniform(-.006, .006), zc + .025), (w - .008, 2 * hy - .02, .05), "BO_Deck", .008, rot=(0, 0, p.rng.uniform(-.15, .15)))
        for s in (-1, 1):
            p.box((x, s * (hy - .22), zc + .051), (.055, .10, .004), "RF_Galv", .001)
            ring(p, (x, s * (hy - .22), zc + .054), (0, 0, 1), .030, .005, "RF_Galv", 10, 5)
    for k, (yy, r) in enumerate(((-.3, 5), (.25, -9))):
        p.box((hx1 - .55 + .05 * k, yy * .4, zc + .085 + .055 * k), (w - .008, 2 * hy - .02, .05), "BO_Deck", .008, rot=(0, 0, r))
    p.box(((hx0 + hx1) / 2, 0, .25), (hx1 - hx0 - .05, 2 * hy - .05, .02), "RF_Dark", 0)
    # tarpaulin: over the after two thirds, sagging between the boards, its hem down over the coaming, folds at the forward edge
    tx0, tx1 = hx0 - .05, hx0 + 4.15
    nx, ny = 60, 46
    rows = []
    for j in range(ny + 1):
        t = -1 + 2 * j / ny
        r = []
        for i in range(nx + 1):
            x = tx0 + (tx1 - tx0) * i / nx
            sp = t * (hy + .36)
            y = max(-hy - .045, min(hy + .045, sp))
            z = zc + .058
            over = abs(sp) - hy - .045
            wob = noise.noise(Vector((x * 1.6, sp * 1.9, 4)))
            z += .016 * wob + .010 * noise.noise(Vector((x * 5, sp * 5, 1))) + .020 * max(0, math.sin((x + .4 * wob) * 7)) * max(0, (x - tx1 + .9) / .9)
            if over > 0:
                z -= over + .004
                y += math.copysign(.018 * math.sin(x * 9 + 2 * wob) * min(1, over * 5) + .02 * min(1, over * 6), sp)
            if x > tx1 - .22:
                z += .035 * math.sin(math.pi * (x - tx1 + .22) / .22)
            r.append((x, y, z))
        rows.append(r)
    skin(p, rows, "RF_Fabric", False, lambda q: (q[0] / .5, (q[1] + q[2]) / .5))
    for s in (-1, 1):
        p.box(((tx0 + tx1) / 2, s * (hy + .062), zc - .09), (tx1 - tx0, .014, .05), "BO_Ochre", .003)
    for k in range(5):
        x = tx0 + .5 + .85 * k
        p.tube([(x, -hy - .10, zc - .12), (x, -hy - .06, zc + .06), (x + .03, -.6, zc + .082), (x - .02, .6, zc + .082), (x, hy + .06, zc + .06), (x, hy + .10, zc - .12)], .009, "BO_Rope", 6, bend=.05)
    # lockers people sit on, along the sides at x -2.3 and 2.2 and on the foredeck
    for x, s in ((-2.3, 1), (-2.3, -1), (2.2, 1), (2.2, -1)):
        y = 1.86
        p.box((x, s * y, deck + .30), (.90, .34, .56), "BO_Buff", .012)
        p.box((x, s * y, deck + .60), (.96, .40, .035), "BO_Ochre", .010)
        for d in (-.25, .25):
            p.box((x + d, s * (y - .175), deck + .52), (.05, .012, .09), "RF_Galv", .003)
    # ---- derrick on the foredeck, winch, windlass, anchors
    xm = 3.75
    steel_mast(p, xm, 0, deck, 6.3, .115)
    p.tube([(xm, -.62, 5.4), (xm, .62, 5.4)], .035, "BO_Buff", 10, bend=False)
    for s in (-1, 1):
        for x in (xm + 1.5, xm - .55):
            e = Vector((x, s * (h.at(x, 1).y - .05), h.sheer(x) + .02))
            t = Vector((xm, s * .10, 6.0))
            d = (t - e).normalized()
            p.tube([e + d * .42, t], .0075, "RF_Steel", 6, bend=False)
            p.cyl(e + d * .08, e + d * .40, .020, "RF_Galv", 10)
            p.box(e + d * .02, (.08, .016, .14), "RF_Galv", .004)
        lamp(p, (xm - .10, s * .55, 5.30), (-1, 0, -1.1), .11)
    kit.ladder(p, xm + .11, 0, deck, 5.2, out=(1, 0), w=.34, cage=False)
    lamp(p, (xm, 0, 6.42), (0, 0, 1), .06)
    p.lathe([(.040, 0), (.040, .10)], "RF_Light", 14, m=T(xm, 0, 6.42))
    a, b = Vector((xm - .16, 0, 1.75)), Vector((-1.6, 0, 4.75))
    p.cyl(a, b, .075, "BO_Buff", 18, r2=.055)
    p.box((xm - .13, 0, 1.75), (.18, .20, .22), "BO_Buff", .012)
    for q in (Vector((xm, 0, 6.0)),):
        for d in (-.05, .05):
            p.tube([b + Vector((0, d, .05)), q + Vector((-.12, d, 0))], .007, "RF_Steel", 6, bend=False)
    block(p, b + Vector((0, 0, -.22)), .10, "RF_Dark")
    block(p, (-1.6, 0, 2.55), .10, "RF_Dark")
    for d in (-.05, 0, .05):
        p.tube([b + Vector((d, 0, -.30)), Vector((-1.6 + d, 0, 2.63))], .0075, "RF_Steel", 5, bend=False)
    p.tube([(-1.6, 0, 2.42), (-1.6, 0, 2.30), (-1.54, 0, 2.20), (-1.60, 0, 2.13), (-1.68, 0, 2.17), (-1.68, 0, 2.22)], .020, "RF_Steel", 8)
    with p.at(T(4.55, 0, deck)):                                 # cargo winch
        for s in (-1, 1):
            p.box((0, s * .48, .28), (.42, .03, .56), "BO_Oxide", .010)
            p.box((0, s * .48, .02), (.62, .14, .04), "BO_Oxide", .008)
        p.lathe([(.26, -.44), (.26, -.415), (.13, -.41), (.13, .41), (.26, .415), (.26, .44)], "BO_Oxide", 28, m=T(0, 0, .42) @ R(90, 0, 0))
        for k in range(26):
            ring(p, (0, -.38 + .0304 * k, .42), (0, 1, 0), .142, .0145, "RF_Steel", 22, 5)
        p.lathe([(.06, 0), (.13, .03), (.075, .10), (.075, .16), (.13, .23), (.05, .25)], "RF_Galv", 22, m=T(0, .52, .42) @ R(-90, 0, 0))
        p.box((.02, -.68, .40), (.36, .34, .36), "RF_Graphite", .02)
        p.tube([(-.02, -.70, .58), (-.02, -.70, .86)], .010, "RF_Steel", 8, bend=False)
        p.lathe([(.01, 0), (.026, .02), (.02, .05)], "BO_LampRed", 12, m=T(-.02, -.70, .86))
        p.tube([(-.10, .1, .54), (-.55, .06, .95), (-.72, .0, 1.05)], .0075, "RF_Steel", 6, bend=False)
    zf = deck
    with p.at(T(5.75, 0, zf)):
        for s in (-1, 1):
            p.box((0, s * .20, .20), (.34, .035, .40), "BO_Oxide", .010)
            p.lathe([(.05, 0), (.10, .02), (.065, .08), (.065, .13), (.10, .19), (.04, .21)], "RF_Galv", 20, m=T(0, s * .24, .30) @ R(-90 * s, 0, 0))
        p.lathe([(.12, -.16), (.07, -.05), (.07, .05), (.12, .16)], "RF_Dark", 20, m=T(0, 0, .30) @ R(90, 0, 0))
    p.box((5.2, 0, deck + .42), (.44, .90, .80), "BO_Buff", .014)                                                  # the foredeck locker, a seat
    p.box((5.2, 0, deck + .83), (.50, .96, .035), "BO_Ochre", .010)
    for s in (-1, 1):
        bitts(p, (6.35, s * .42, zf + .01), 80 * s, 1.05, "BO_Oxide")
        bitts(p, (-7.0, s * 1.15, zf + .01), 0, 1.05, "BO_Oxide", line=s > 0)
        coil(p, (5.0 + .3 * s, s * .98, zf + .01), .25, 5, 3, .016)
        # stockless anchor in its hawse pipe
        x = 6.35
        q, n_ = h.at(x, .84), h.normal(x, .84)
        c, n_ = Vector((q.x, s * q.y, q.z)), Vector((n_.x, s * n_.y, n_.z))
        ring(p, c + n_ * .015, n_, .13, .035, "BO_Oxide", 22, 8)
        disc(p, c + n_ * .006, n_, .12, .012, "RF_Dark", 18)
        d = Vector((-.25, 0, -1)).normalized()
        o = c + n_ * .10
        p.cyl(o + Vector((0, 0, .04)), o + d * .42, .038, "RF_Dark", 10, r2=.045)
        cr = o + d * .46
        side = d.cross(n_).normalized()
        p.box(cr, (.42, .13, .13), "RF_Dark", .02, rot=(0, -14, math.degrees(math.atan2(side.y, side.x))))
        for t in (-1, 1):
            base = cr + side * t * .15
            tip = base - d * .40 + n_ * .06
            wd = side * .045
            v = [base + wd, base - wd, tip - wd * .4, tip + wd * .4]
            v = [tuple(k - n_ * .02) for k in v] + [tuple(k + n_ * .025) for k in v]
            p.add(v, [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)], "RF_Dark")
        fender(p, h, -5.9, s, .36)
        fender(p, h, -3.3, s, .34)
        fender(p, h, -.9, s, .36)
        fender(p, h, 1.55, s, .35)
        fender(p, h, 4.35, s, .34)
    # ---- the house: a low steel cabin, the wheelhouse on it; the helmsman sits at (-4.6, -.4, 3.0)
    x0, x1, y = -6.35, -3.15, 1.55
    z1, z2 = 2.36, 4.42
    with p.structure():
        for s in (-1, 1):
            p.box(((x0 + x1) / 2, s * y, (deck + z1) / 2), (x1 - x0, .02, z1 - deck), "RF_Cream", .003)
            p.box((x0 if s < 0 else x1, 0, (deck + z1) / 2), (.02, 2 * y, z1 - deck), "RF_Cream", .003)
            for t in (-1, 1):
                p.cyl((x0 if t < 0 else x1, s * y, deck), (x0 if t < 0 else x1, s * y, z1), .035, "RF_Cream", 14, ch=0)
    for s in (-1, 1):                                           # portholes, stiffeners, a pipe rail, a door each side
        for x in (-5.75, -4.35, -3.65):
            d = Vector((0, s, 0))
            c = Vector((x, s * (y + .012), 1.80))
            ring(p, c, d, .165, .026, "BO_Brass", 28, 8)
            p.cyl(c - d * .008, c + d * .004, .150, "RF_Glass", 24, ch=0)
            p.cyl(c - d * .018, c - d * .010, .150, "RF_Cell", 24, ch=0)
            kit.spin(p, c, d, 6, .192, lambda q, o: p.bolt(q, d, .010, "BO_Brass"))
        p.box((-5.05, s * (y + .022), 1.62), (.62, .035, 1.26), "BO_Green", .012)
        for z in (1.25, 1.98):
            p.box((-5.33, s * (y + .046), z), (.12, .02, .06), "RF_Galv", .004)
        p.tube([(-4.82, s * (y + .04), 1.62), (-4.82, s * (y + .085), 1.62), (-4.70, s * (y + .085), 1.62)], .011, "BO_Brass", 8, bend=.02)
        p.tube([(x0 + .1, s * (y + .06), 2.18), (x1 - .1, s * (y + .06), 2.18)], .015, "RF_Galv", 8, bend=False)
        for k in range(5):
            x = x0 + .1 + (x1 - x0 - .2) * k / 4
            p.cyl((x, s * y, 2.18), (x, s * (y + .06), 2.18), .009, "RF_Galv", 8, ch=0)
    p.box(((x0 + x1) / 2, 0, z1 + .02), (x1 - x0 + .5, 2 * y + .5, .04), "BO_Oxide", .010)                            # boat deck
    p.box(((x0 + x1) / 2, 0, z1 - .03), (x1 - x0 + .5, 2 * y + .5, .05), "RF_Cream", .010)
    wx0, wx1, wy = -5.35, -3.45, 1.22
    fz = z1 + .04
    wins = [("f", c, 3.68, .50, .66) for c in (-.84, -.28, .28, .84)] + [("l", -.42, 3.68, .70, .60), ("l", .46, 3.68, .70, .60), ("r", .42, 3.68, .70, .60), ("b", -.62, 3.68, .70, .54)]
    house_box(p, wx0, wx1, wy, fz, z2, "BO_White", .118, wins, [("b", .52, .66, 4.24), ("r", -.46, .64, 4.24)])
    top = roof(p, wx0, wx1, wy, z2, "BO_Green", .08, .15)
    p.box((wx1 - .30, 0, 3.22), (.46, 2 * wy - .16, .05), "BO_Ochre", .012)
    p.box((wx1 - .50, 0, 2.95), (.035, 2 * wy - .16, .50), "BO_White", .008)
    p.box((-4.10, -.40, 2.92), (.30, .30, 1.02), "BO_White", .016)
    ship_wheel(p, (-4.16, -.40, 3.24), .30, 8)
    p.cyl((-4.16, -.40, 3.24), (-3.98, -.40, 3.215), .024, "BO_Brass", 12)
    p.box((-3.95, -.86, 3.30), (.18, .22, .12), "RF_Graphite", .014)
    for d, k in ((-.05, 20), (.05, 5)):
        with p.at(T(-3.95, -.86 + d, 3.35) @ R(0, k, 0)):
            p.cyl((0, 0, 0), (0, 0, .17), .007, "RF_Steel", 8)
            p.lathe([(.01, .16), (.019, .175), (.014, .20), (.002, .205)], "BO_LampRed" if d < 0 else "RF_Rubber", 12)
    for k in range(6):
        kit.gauge(p, (wx1 - .52, .02 + .17 * k, 3.06), (-1, 0, 0), .06)
    p.lathe([(.11, 0), (.12, .03), (.12, .09), (.10, .11)], "BO_Brass", 26, m=T(-3.80, -.05, 3.245))
    p.cyl((-3.80, -.05, 3.355), (-3.80, -.05, 3.362), .095, "RF_Cell", 22, ch=0)
    p.box((-3.78, .62, 3.34), (.26, .44, .18), "RF_Graphite", .018)
    for q in ((-.4, 0), (.7, 1)):                                # two seats, pelvis at 3.0
        p.lathe([(.18, 0), (.17, .025), (.04, .04), (.036, .40), (.11, .45)], "RF_Graphite", 20, m=T(-4.6, q[0], fz))
        p.box((-4.6, q[0], fz + .485), (.42, .44, .09), "RF_Fabric", .032)
        p.box((-4.81, q[0], fz + .78), (.06, .40, .40), "RF_Fabric", .026, rot=(0, -7, 0))
    # boat deck: rails, ladder up, funnel, cowl vents, life raft barrel, buoys
    e = .16
    rx0, rx1, ry = x0 - .25 + e / 2, x1 + .25 - e / 2, y + .25 - e / 2
    kit.rail(p, [(rx1, -ry, fz), (rx0, -ry, fz), (rx0, ry - .75, fz)], 1.0, .95)
    kit.rail(p, [(rx0 + .0, ry, fz), (rx1, ry, fz)], 1.0, .95)
    kit.ladder(p, rx0 - .02, ry - .38, deck, fz, out=(-1, 0), w=.42, cage=False)
    with p.at(T(-5.92, -.30, fz) @ R(0, -7, 0)):
        p.lathe([(.36, 0), (.33, .04), (.32, .10), (.30, 1.55), (.32, 1.58), (.32, 1.62), (.27, 1.62), (.26, 1.35)], "RF_Dark", 32, cap=(True, False))
        p.lathe([(.313, .92), (.309, 1.22)], "BO_Buff", 32, cap=(False, False))
        for z in (.92, 1.22):
            ring(p, (0, 0, z), (0, 0, 1), .311, .010, "RF_Steel", 32, 6)
        p.cyl((0, 0, .9), (0, 0, 1.80), .09, "RF_Dark", 18, cap=(True, False))
        for a in (60, 180, 300):
            q = Vector((math.cos(math.radians(a)), math.sin(math.radians(a)), 0))
            p.box(q * .33 + Vector((0, 0, .05)), (.12, .12, .02), "RF_Dark", .004, rot=(0, 0, a))
    for q in ((-6.1, .55, fz), (-2.95, -1.05, deck), (-2.95, 1.05, deck)):
        hgt = .75 if q[2] > 1.5 else .95
        with p.at(T(*q)):
            p.lathe([(.15, 0), (.15, .03), (.105, .04), (.10, hgt)], "RF_Cream", 22, cap=(True, False))
            seg = 9
            rs = []
            for i in range(seg):
                t = math.pi / 2 * i / (seg - 1)
                rr = .10 + .085 * (i / (seg - 1)) ** 1.5
                c = Vector((.13 - .13 * math.cos(t), 0, hgt + .13 * math.sin(t)))
                d = Vector((math.sin(t), 0, math.cos(t)))
                u = Vector((0, 1, 0))
                w2 = d.cross(u)
                rs.append([tuple(c + (u * math.cos(2 * math.pi * k / 22) + w2 * math.sin(2 * math.pi * k / 22)) * rr) for k in range(22)])
            p.rings(rs, "RF_Cream", (False, False))
            rs2 = [[tuple(Vector(v) * 1.0 - Vector((.004, 0, 0))) for v in r] for r in rs]
            p.rings([r[::-1] for r in rs2], "BO_LampRed", (False, False))
            ring(p, (.13, 0, hgt + .13), (1, 0, 0), .186, .010, "RF_Cream", 24, 6)
    p.lathe([(.22, -.55), (.27, -.52), (.29, -.40), (.29, .40), (.27, .52), (.22, .55)], "RF_Cream", 26, m=T(-5.95, 1.10, fz + .34) @ R(0, 90, 0))
    for d in (-.3, .3):
        ring(p, (-5.95 + d, 1.10, fz + .34), (1, 0, 0), .296, .010, "RF_Steel", 26, 6)
        p.box((-5.95 + d, 1.10, fz + .06), (.06, .56, .12), "RF_Galv", .008)
    for s in (-1, 1):
        p.box((-3.75, s * (wy + .16), z2 + .16), (.34, .035, .24), "BO_Green", .008)
        p.lathe([(.040, 0), (.046, .012), (.046, .12), (.025, .145)], "BO_LampRed" if s > 0 else "BO_LampGreen", 14, m=T(-3.75, s * (wy + .22), z2 + .08))
        p.cyl((-3.75, s * (wy + .22), z2 + .04), (-3.75, s * (wy + .22), z2 + .08), .052, "BO_Brass", 14)
        lamp(p, (wx1 + .10, s * .9, z2 + .20), (1, 0, -.35), .10)
        lamp(p, (x0 - .02, s * 1.0, z1 - .20), (-1, 0, -.7), .075)
    lifebuoy(p, (wx0 + .55, wy + .07, 2.92), (0, 1, 0), .30)
    p.cyl((-4.0, 0, top(0) + .04), (-4.0, 0, top(0) + .30), .030, "RF_Galv", 12)
    lamp(p, (-3.94, 0, top(0) + .42), (1, 0, -.10), .15)
    steel_mast(p, -4.95, 0, top(0) + .03, 6.1, .040)
    p.tube([(-4.95, -.35, 5.75), (-4.95, .35, 5.75)], .014, "BO_Buff", 8, bend=False)
    p.tube([(-4.95, .30, 5.75), (-4.95, .30, 7.0)], .006, "RF_Galv", 6, bend=False)
    p.box((-4.95, 0, 5.35), (.09, .90, .09), "RF_Cream", .02)                                                     # radar bar
    p.lathe([(.10, 0), (.10, .12), (.05, .16)], "RF_Cream", 18, m=T(-4.95, 0, 5.16))
    # stern deck: a grating, boxes, drums, a hanging coil; and the hose reel
    p.box((-6.95, 0, deck + .22), (.62, .80, .40), "BO_Buff", .012)
    p.box((-6.95, 0, deck + .44), (.68, .86, .035), "BO_Ochre", .010)
    for q, m in (((-6.72, -1.32), "BO_Oxide"),):
        p.lathe([(.27, 0), (.285, .02), (.28, .04), (.28, .28), (.292, .295), (.28, .31), (.28, .57), (.292, .585), (.28, .60), (.28, .84), (.285, .86), (.27, .875), (.262, .86)], m, 28, m=T(q[0], q[1], deck))
    for a, b in ((-7.6, -2.6), (-2.6, 2.6), (2.6, 7.4)):
        p.hull([(x, q.y * t, q.z) for x in (a, (a + b) / 2, b) for v in (.05, .4, 1) for t in (1, -1) for q in (h.at(x, v),)])
    p.hull([(a, b, c) for a in (x0, x1) for b in (-y, y) for c in (deck, z1)])
    p.hull([(a, b, c) for a in (wx0, wx1) for b in (-wy, wy) for c in (z1, z2 + .1)])
    p.hull([(xm + a, b, c) for a in (-.12, .12) for b in (-.12, .12) for c in (deck, 6.3)])
