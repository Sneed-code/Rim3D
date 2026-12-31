"""Boats and fishing gear: helpers the pieces share (runs inside Blender). Metres; a boat's bow points to +X, its left side to
+Y, and z = 0 is the water it floats on (docs/design/boats.md "Models").

Built on the oil works' kit and the robotics facility's modelling library: same shapes, same shared materials, plus our own (BO_*).
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "oil"))
import kit  # noqa: E402
from kit import R, T, disc, ring, rflib, wheel  # noqa: E402,F401
from mathutils import Matrix, Vector  # noqa: E402

rflib.MATS.update({
    "BO_WoodHull": (4, 4, "given"), "BO_SteelHull": (4, 4, "given"), "BO_Hewn": (1, 1, "grain"), "BO_Deck": (1.5, 1.5, "grain"),
    "BO_Rope": (.25, .25, "grain"), "BO_Twine": (.25, .25, "grain"), "BO_Cane": (.5, .5, "grain"), "BO_Pile": (2, 4, "given"),
    "BO_White": (1.5, 1.5, "grain"), "BO_WhiteEdge": (1.5, 1.5, "grain"), "BO_Ochre": (1.5, 1.5, "grain"), "BO_OchreEdge": (1.5, 1.5, "grain"),
    "BO_Green": (1.5, 1.5, "grain"), "BO_GreenEdge": (1.5, 1.5, "grain"), "BO_Buff": (3, 3, "stand"), "BO_BuffEdge": (3, 3, "stand"),
    "BO_Oxide": (3, 3, "stand"), "BO_OxideEdge": (3, 3, "stand"), "BO_Brass": (2, 2, "grain"),
})
rflib.EDGE.update({"BO_White": "BO_WhiteEdge", "BO_Ochre": "BO_OchreEdge", "BO_Green": "BO_GreenEdge", "BO_Buff": "BO_BuffEdge", "BO_Oxide": "BO_OxideEdge"})
rflib.FLAT.update({"BO_LampRed": ((.42, .02, .015), .12), "BO_LampGreen": ((.02, .30, .10), .12)})
rflib.MATS.update({"BO_LampRed": (1, 1, "box"), "BO_LampGreen": (1, 1, "box")})
KEEL = 1.6                      # how far under the water a hull sheet starts
PIECES = {}


def piece(name, size=(1, 1)):
    def deco(fn):
        def make():
            p = kit.Piece(name, size)
            p.scatter = 1.0
            fn(p)
            return p
        PIECES[name] = (make, size)
        return fn
    return deco


class Hull:
    """The outside of a boat as a rule: length, beam, depth under and side over the water, and how its ends are drawn in."""

    def __init__(self, L, B, D, F, bow_rise=.3, stern_rise=.1, transom=.8, mid=.42, stem=.80, lift=.55, full=.72, bow_v=1.5, sharp=2.1, stern=0.0):
        self.L, self.B, self.D, self.F = L, B, D, F
        self.bow_rise, self.stern_rise, self.transom, self.mid = bow_rise, stern_rise, transom, mid
        self.stem_from = 2 * stem - 1
        self.stem, self.lift, self.full, self.bow_v, self.sharp, self.stern = stem, lift, full, bow_v, sharp, stern

    def s(self, x):
        return min(1, max(0, x / self.L + .5))

    def sheer(self, x):
        s = self.s(x)
        a, b = max(0, (s - .5) / .5), max(0, (.45 - s) / .45)
        return self.F + self.bow_rise * a ** 2 + self.stern_rise * b ** 2

    def keel(self, x):
        s = self.s(x)
        top = self.sheer(x)
        z = -self.D
        if s > self.stem:
            z = -self.D + (top + self.D) * ((s - self.stem) / (1 - self.stem)) ** 2.6
        a = max(0, (.34 - s) / .34)
        return min(top - .004, z + self.D * self.lift * a * a * (3 - 2 * a) + (0 if not self.stern else (top + self.D * (1 - self.lift)) * max(0, (self.stern - s) / self.stern) ** 2.6))

    def half(self, x):
        s = self.s(x)
        if s < self.mid:
            q = self.transom + (1 - self.transom) * math.sin(math.pi / 2 * s / self.mid)
        else:
            q = max(0, 1 - ((s - self.mid) / (1 - self.mid)) ** self.sharp)
        return self.B / 2 * q + .012

    def at(self, x, v):
        """The skin at x, v from the keel (0) to the deck edge (1), on the left side."""
        s = self.s(x)
        e = self.full + (self.bow_v - self.full) * max(0, (s - .55) / .45) ** 1.3
        a = v * math.pi / 2
        k, t = self.keel(x), self.sheer(x)
        return Vector((x, self.half(x) * math.sin(a) ** e, k + (t - k) * (1 - math.cos(a)) ** 1.0))

    def normal(self, x, v):
        d = .01
        u = self.at(min(self.L / 2, x + d), v) - self.at(max(-self.L / 2, x - d), v)
        w = self.at(x, min(1, v + d)) - self.at(x, max(0.002, v - d))
        n = w.cross(u)
        n = n if n.y > 0 else -n
        return n.normalized() if n.length > 1e-9 else Vector((0, 1, 0))

    def v_at(self, x, z):
        k, t = self.keel(x), self.sheer(x)
        c = 1 - (z - k) / max(1e-6, t - k)
        return math.acos(min(1, max(0, c))) / (math.pi / 2)

    def inside(self, x, z, off=.05):
        """How far the inside reaches at x and height z (0: outside the hull)."""
        if z <= self.keel(x) + .01:
            return 0
        return max(0, self.at(x, self.v_at(x, z)).y - off)

    def xs(self, n, a=0.0, b=1.0):
        # closer together at the ends
        return [(-.5 + a + (b - a) * (i / n)) * self.L for i in range(n + 1)]


def huv(p):
    return (p[0] / 4, (p[2] + KEEL) / 4)


def skin(p, rows, mat, flip=False, uv=huv):
    """A lofted patch from rows of equal length, each a line along the boat; uv from the position (hull sheets)."""
    n = len(rows[0])
    v = [tuple(q) for r in rows for q in r]
    f, u = [], []
    for i in range(len(rows) - 1):
        for k in range(n - 1):
            q = (i * n + k, i * n + k + 1, (i + 1) * n + k + 1, (i + 1) * n + k)
            q = q[::-1] if flip else q
            f.append(q)
            u.append([uv(v[j]) for j in q] if uv else None)
    p.add(v, f, mat, u if uv else None, grain=(1, 0, 0))


def both(p, fn):
    """fn(side): the left side (+1) and its mirror (-1)."""
    fn(1)
    fn(-1)


def mir(rows, s):
    return [[Vector((q[0], q[1] * s, q[2])) for q in r] for r in rows]


def run(p, pts, prof, mat, cap=True, up=(0, 0, 1)):
    """Sweeps a profile [(out, up)] along points: rubbing strakes, caps, coamings. `out` is to the right of the way."""
    P = [Vector(q) for q in pts]
    rs = []
    for i, q in enumerate(P):
        d = (P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized()
        o = d.cross(Vector(up)).normalized()
        w = o.cross(d).normalized()
        rs.append([tuple(q + o * a + w * b) for a, b in prof])
    p.rings(rs, mat, (cap, cap), grain=(1, 0, 0))


def sheer_cap(p, h, w, t, mat, a=0.0, b=1.0, n=30, lift=0.0, inner=.5):
    """The gunwale: a cap w wide and t thick along the deck edge."""
    for s in (1, -1):
        pts = [Vector((x, h.at(x, 1).y * s, h.sheer(x) + lift)) for x in h.xs(n, a, b)]
        o, i = w * (1 - inner), -w * inner
        c = t * .25
        prof = [(-o * s, c), (-(o - c) * s, t), (-(i + c) * s, t), (-i * s, c), (-i * s, 0), (-o * s, 0)]
        run(p, pts, prof if s > 0 else prof[::-1], mat)


def planks(p, h, z, x0, x1, w=.11, gap=.005, mat="BO_Deck", off=.05, under="RF_Dark", step=.35, hole=None, camber=.02):
    """A deck of boards along the boat cut to the hull; `hole` (x0, x1, y) leaves a hatch open."""
    n = max(2, int((x1 - x0) / step))
    X = [x0 + (x1 - x0) * i / n for i in range(n + 1)]
    if hole:
        X = sorted(set(X) | {hole[0], hole[1]})
    lim = max(h.inside(x, z, off) for x in X)
    zz = lambda y: z + camber * (1 - (y / max(.3, lim)) ** 2)
    k = int(lim / w) + 1
    for i in range(-k, k):
        a, b = i * w + gap / 2, (i + 1) * w - gap / 2
        jit = p.rng.uniform(-.0015, .0015)
        off_u = p.rng.random()
        strip = []

        def flush():
            if len(strip) > 1:
                v, f, u = [], [], []
                for x, lo, hi in strip:
                    v += [(x, lo, zz(lo) + jit), (x, hi, zz(hi) + jit), (x, lo, zz(lo) - .02), (x, hi, zz(hi) - .02)]
                for j in range(len(strip) - 1):
                    q, r = 4 * j, 4 * j + 4
                    f += [(q, r, r + 1, q + 1), (q + 2, r + 2, r, q), (q + 1, r + 1, r + 3, q + 3)]
                p.add(v, f, mat, [[(v[m][0] / 1.5 + off_u, (v[m][1] + (.02 if m % 4 > 1 else 0)) / 1.5 + off_u * 3) for m in q] for q in f])
            strip.clear()
        for x in X:
            e = h.inside(x, z, off)
            lo, hi = max(a, -e), min(b, e)
            cut = hole and hole[0] + 1e-6 < x < hole[1] - 1e-6 and lo < hole[2] and hi > -hole[2]
            edge = hole and x in hole[:2] and lo < hole[2] and hi > -hole[2]
            if hi - lo < .012 or cut:
                flush()
                continue
            if edge and x == hole[1]:
                flush()
            strip.append((x, lo, hi))
            if edge and x == hole[0]:
                flush()
        flush()
        # two nails where a board crosses every other frame
        for x in X[1:-1:2]:
            e = h.inside(x, z, off)
            m = (a + b) / 2
            if abs(m) + w < e and not (hole and hole[0] - .05 < x < hole[1] + .05 and abs(m) < hole[2] + .05):
                for d in (-.3, .3):
                    p.cyl((x, m + d * w, zz(m) + jit - .002), (x, m + d * w, zz(m) + jit + .0012), .0045, "RF_Dark", 6, ch=0)
    if under:
        rows = [[(x, s * h.inside(x, z, off), z - .012) for x in X] for s in (-1, 1)]
        if hole:
            for q in ((x0, hole[0]), (hole[1], x1)):
                Y = [x for x in X if q[0] <= x <= q[1]]
                skin(p, [[(x, s * h.inside(x, z, off), z - .012) for x in Y] for s in (-1, 1)], under, True, None)
        else:
            skin(p, rows, under, True, None)


def rope(p, pts, r=.012, mat="BO_Rope", seg=7):
    p.tube(pts, r, mat, seg)


def coil(p, c, r=.22, turns=4, layers=2, t=.012, mat="BO_Rope", tail=True):
    """A flemished coil of rope on the deck, a little uneven, its end trailing off."""
    pts = []
    for l in range(layers):
        for i in range(turns * 14):
            a = 2 * math.pi * i / 14
            k = i / (turns * 14)
            q = r * (1 - .5 * k) if l % 2 == 0 else r * (.5 + .45 * k)
            q += p.rng.uniform(-.006, .006)
            pts.append((c[0] + q * math.cos(a), c[1] + q * math.sin(a), c[2] + t + l * t * 1.7 + p.rng.uniform(-.002, .003)))
    if tail:
        a = p.rng.uniform(0, 6.28)
        for k in range(1, 6):
            pts.append((c[0] + (r + .05 * k) * math.cos(a + .18 * k), c[1] + (r + .05 * k) * math.sin(a + .18 * k), c[2] + t))
    p.tube(pts, t, mat, 6, bend=False)


def tyre(p, c, ax, r=.27, w=.16):
    """An old car tyre: round shoulders, tread blocks, bead, the dark inside."""
    q = Vector(ax).to_track_quat("Z", "Y").to_matrix().to_4x4()
    k = r - .10
    prof = [(k, -w * .28), (k + .012, -w * .40), (r - .045, -w * .5), (r - .012, -w * .42), (r, -w * .30), (r, w * .30), (r - .012, w * .42), (r - .045, w * .5),
            (k + .012, w * .40), (k, w * .28), (k + .03, w * .2), (k + .05, 0), (k + .03, -w * .2)]
    seg = 30
    with p.at(T(*c) @ q):
        rs = [[(a * math.cos(2 * math.pi * i / seg), a * math.sin(2 * math.pi * i / seg), z) for i in range(seg)] for a, z in prof]
        p.rings(rs, "RF_Rubber", closed=True)
        for i in range(26):
            a = 2 * math.pi * i / 26
            with p.at(R(0, 0, math.degrees(a))):
                for s in (-1, 1):
                    p.box((r + .002, .012 * s, s * w * .16), (.012, .036, w * .24), "RF_Rubber", .003, rot=(18 * s, 0, 0))


def fender(p, h, x, s, r=.27):
    """A tyre hung over the side on a rope."""
    c = h.at(x, h.v_at(x, h.sheer(x) - r - .10))
    n = h.normal(x, h.v_at(x, h.sheer(x) - r - .10))
    c, n = Vector((c.x, c.y * s, c.z)) + Vector((n.x, n.y * s, n.z)) * .10, Vector((n.x, n.y * s, n.z))
    tyre(p, c, n, r)
    t = Vector((x, h.at(x, 1).y * s, h.sheer(x) + .05))
    for d in (-.035, .035):
        rope(p, [c + Vector((d, 0, r - .10)) - n * .02, c + Vector((d, 0, r + .01)) + n * .015, t + Vector((d, .02 * s, 0)), t + Vector((d, -.06 * s, .015))], .010)


def cleat(p, c, yaw=0, k=1.0, mat="RF_Galv"):
    with p.at(T(*c) @ R(0, 0, yaw)):
        p.box((0, 0, .008 * k), (.16 * k, .05 * k, .016 * k), mat, .004)
        for s in (-1, 1):
            p.cyl((s * .04 * k, 0, .01 * k), (s * .04 * k, 0, .06 * k), .014 * k, mat, 10)
            p.bolt((s * .066 * k, 0, .016 * k), (0, 0, 1), .008 * k, "RF_Steel")
        p.tube([(-.14 * k, 0, .078 * k), (-.08 * k, 0, .064 * k), (.08 * k, 0, .064 * k), (.14 * k, 0, .078 * k)], .014 * k, mat, 8)


def bitts(p, c, yaw=0, k=1.0, mat="BO_Oxide", line=True):
    """Two posts on a plate with a mooring line belayed round them in eights."""
    with p.at(T(*c) @ R(0, 0, yaw)):
        p.box((0, 0, .012 * k), (.52 * k, .22 * k, .024 * k), mat, .006)
        for s in (-1, 1):
            p.lathe([(.062 * k, 0), (.056 * k, .03 * k), (.056 * k, .26 * k), (.078 * k, .275 * k), (.078 * k, .30 * k), (.05 * k, .315 * k)], mat, 20, m=T(s * .15 * k, 0, .02 * k))
            for t in (-1, 1):
                p.bolt((s * .23 * k, t * .08 * k, .024 * k), (0, 0, 1), .011 * k, "RF_Steel")
        if line:
            pts = []
            for i in range(5):
                z = (.06 + .034 * i) * k
                for a in range(12):
                    t = 2 * math.pi * a / 12
                    pts.append((.225 * k * math.sin(t), .072 * k * math.sin(2 * t), z + .034 * k * a / 12 + (.012 * k if 3 < a < 8 else 0)))
            p.tube(pts, .015 * k, "BO_Rope", 6, bend=False)


def lifebuoy(p, c, ax, r=.30):
    ax = Vector(ax).normalized()
    ring(p, c, ax, r, .058, "BO_White", 34, 10)
    kit.spin(p, c, ax, 4, r, lambda q, o: ring(p, q, ax.cross(o), .062, .006, "BO_Ochre", 12, 5))
    kit.spin(p, c, ax, 4, r, lambda q, o: ring(p, q + (ax.cross(o)) * .02, ax.cross(o), .063, .006, "BO_Ochre", 12, 5))
    q = ax.to_track_quat("Z", "Y").to_matrix()
    pts = [Vector(c) + q @ Vector((math.cos(a), math.sin(a), 0)) * (r + .062 + .018 * abs(math.sin(2 * a))) for a in (2 * math.pi * i / 32 for i in range(33))]
    p.tube(pts, .006, "BO_Rope", 5, bend=False)


def lamp(p, c, ax, r=.075, mat="RF_Graphite"):
    """A round deck lamp with a guard; the game's fitter puts the real glass in."""
    ax = Vector(ax).normalized()
    c = Vector(c)
    q = ax.to_track_quat("Z", "Y").to_matrix().to_4x4()
    p.lathe([(r * .35, -r * 1.3), (r * .8, -r * 1.0), (r, -r * .2), (r * 1.08, 0), (r * 1.08, r * .2), (r * .94, r * .2)], mat, 22, m=T(*c) @ q)
    p.cyl(c + ax * r * .12, c + ax * r * .17, r * .92, "RF_Light", 20, ch=0)
    for k in (-.45, 0, .45):
        o = q @ Vector((r * k, 0, 0))
        w = q @ Vector((0, 1, 0))
        e = r * math.sqrt(1 - k * k)
        p.tube([c + o - w * e + ax * r * .2, c + o - w * e * .8 + ax * r * .36, c + o + w * e * .8 + ax * r * .36, c + o + w * e + ax * r * .2], .0035, "RF_Galv", 5, bend=.02)


def propeller(p, c, r, blades=3, mat="BO_Brass"):
    """Its boss on the shaft (along x) and twisted, rounded blades."""
    c = Vector(c)
    p.lathe([(r * .10, -.20 * r), (r * .19, -.12 * r), (r * .21, .10 * r), (r * .15, .24 * r)], mat, 20, m=T(*c) @ R(0, 90, 0))
    for b in range(blades):
        rows = []
        for i in range(9):
            k = i / 8
            rad = r * (.14 + .86 * k)
            tw = math.atan2(.62 * r, 2 * rad)
            wd = r * .36 * math.sqrt(max(.02, 1 - (2 * k - 1.0) ** 2 * .96)) * (1.0 if k > .1 else .8)
            row = []
            for u, t in ((-1, 0), (-.4, .5), (.4, .5), (1, 0), (.4, -.5), (-.4, -.5)):
                y = u * wd * math.cos(tw)
                x = u * wd * math.sin(tw) + t * .055 * r * (1.1 - k)
                row.append((x - .06 * r * k, y, rad))
            rows.append(row)
        with p.at(T(*c) @ R(360 * b / blades, 0, 0)):
            p.rings(rows, mat)


def window(p, c, w, h, yaw, frame="BO_White", t=.05, bar=False, r=.0):
    """A framed pane in a wall facing yaw (degrees about z; 0 looks along +x)."""
    with p.at(T(*c) @ R(0, 0, yaw)):
        b = .045
        for s in (-1, 1):
            p.box((0, s * (w / 2 + b / 2), 0), (t, b, h + 2 * b), frame, .006)
            p.box((0, 0, s * (h / 2 + b / 2)), (t * (1.25 if s < 0 else 1), w + (.05 if s < 0 else 0), b), frame, .006)
            p.box((0, s * (w / 2 - .006), 0), (t * .5, .012, h), "RF_Rubber", 0)
            p.box((0, 0, s * (h / 2 - .006)), (t * .5, w - .024, .012), "RF_Rubber", 0)
        if bar:
            p.box((0, 0, 0), (t * .7, .024, h), frame, .003)
        p.box((0, 0, 0), (.006, w - .01, h - .01), "RF_Glass", 0)


def net_heap(p, c, rx, ry, h, mesh=.075, seed=1, mat="BO_Twine", t=.0032, floats=6):
    """A net dropped in a heap: folds of real netting over each other, a dark core, its float line snaking through."""
    from mathutils import noise
    x0, y0, z0 = c
    off = Vector((seed * 3.7, seed * 1.3, 0))

    def top(a, b, l=0):
        q = max(0, 1 - (a / rx) ** 2 - (b / ry) ** 2)
        f = noise.noise(Vector((a * 3.1, b * 3.1, l * 5)) + off) * .30 + noise.noise(Vector((a * 9, b * 9, l * 3)) + off) * .16
        f += .16 * abs(math.sin(5.5 * a / rx + 3 * noise.noise(Vector((a * 2, b * 2, 9)) + off) + l))
        return z0 + max(0, h * (q ** .45) * (.72 + f) - .012 * l)
    n = 26
    v = [(x0 + rx * a, y0 + ry * b, 0) for a, b in [(math.cos(2 * math.pi * k / n) * r, math.sin(2 * math.pi * k / n) * r) for r in (.98, .8, .55, .28) for k in range(n)]]
    v = [(q[0], q[1], top(q[0] - x0, q[1] - y0) - .03) for q in v] + [(x0, y0, top(0, 0) - .03)]
    f = [(i * n + k, i * n + (k + 1) % n, (i + 1) * n + (k + 1) % n, (i + 1) * n + k) for i in range(3) for k in range(n)]
    f += [(3 * n + k, 3 * n + (k + 1) % n, 4 * n) for k in range(n)]
    p.add(v, f, mat)
    for l in range(3):
        a0 = math.radians(33 + 41 * l + 7 * seed)
        for d in (a0, a0 + math.pi / 2 * .92):
            u, w = Vector((math.cos(d), math.sin(d), 0)), Vector((-math.sin(d), math.cos(d), 0))
            m = max(rx, ry)
            k = -m
            while k < m:
                pts = []
                e = -m
                while e <= m:
                    q = u * e + w * (k + .05 * noise.noise(Vector((e * 4, k * 4, l * 7)) + off) * 2)
                    if (q.x / rx) ** 2 + (q.y / ry) ** 2 < (1.0 - .05 * l) ** 2:
                        pts.append((x0 + q.x, y0 + q.y, top(q.x, q.y, l) + .005 * l))
                    elif len(pts) > 2:
                        break
                    else:
                        pts = []
                    e += .085
                if len(pts) > 2:
                    p.tube(pts, t, mat, 3, bend=False, cap=False)
                k += mesh * (1.25 + .25 * l)
    line = []
    for i in range(40):
        a = i / 39
        q = Vector((rx * .82 * math.sin(7.3 * a + seed), ry * .82 * math.cos(5.1 * a * 1.7 + seed)))
        line.append((x0 + q.x, y0 + q.y, top(q.x, q.y) + .016))
    p.tube(line, .009, "BO_Rope", 6, bend=False)
    for i in range(floats):
        a = Vector(line[4 + i * (34 // floats)])
        b = Vector(line[5 + i * (34 // floats)])
        d = (b - a).normalized()
        c2 = a + Vector((0, 0, .03))
        p.cyl(c2 - d * .055, c2 + d * .055, .042, "BO_Ochre" if (i + seed) % 3 else "BO_White", 14, ch=.014)


def net_wall(p, a, b, h, mesh=.08, sag=.05, t=.0024, mat="BO_Twine", bulge=.12, phase=0.0):
    """A hanging net between two points: diamond mesh as real strands."""
    a, b = Vector(a), Vector(b)
    L = (b - a).length
    d = (b - a) / L
    o = d.cross(Vector((0, 0, 1)))

    def at(u, w):                                   # u along 0..L, w down 0..h
        s = math.sin(math.pi * u / L)
        k = w / h
        return a + d * u + Vector((0, 0, -sag * s - w * (1 - .04 * math.sin(3 * u + phase)))) + o * (bulge * math.sin(math.pi * min(1, k * .8 + .1)) * (.6 * s + .4 * math.sin(2.3 * u + phase)))
    n = int(L / mesh)
    m = int(h / mesh)
    for s in (1, -1):
        for i in range(-m, n + m + 1):
            pts = []
            for j in range(m + 1):
                u = (i + s * j) * mesh
                if -1e-6 <= u <= L + 1e-6:
                    pts.append(at(u, j * h / m))
            if len(pts) > 1:
                p.tube(pts, t, mat, 3, bend=False, cap=False)
    return at


def crate(p, c, yaw=0, s=(.62, .42, .26), mat="BO_Green", fill=None):
    """A slatted fish box with rope handles."""
    w, d, h = s
    with p.at(T(*c) @ R(0, 0, yaw)):
        for i in range(4):
            p.box((0, -d / 2 + d * (i + .5) / 4, .012), (w - .03, d / 4 - .010, .012), mat, .002)
        for k in range(3):
            z = .03 + (h - .03) * (k + .5) / 3
            for q in (-1, 1):
                p.box((0, q * (d / 2 - .007), z), (w, .014, (h - .03) / 3 - .010), mat, .003)
                p.box((q * (w / 2 - .007), 0, z), (.014, d - .03, (h - .03) / 3 - .010), mat, .003)
                for e in (-1, 1):
                    p.bolt((e * (w / 2 - .022), q * d / 2, z), (0, q, 0), .004, "RF_Steel")
        for q in (-1, 1):
            for e in (-1, 1):
                p.box((e * (w / 2 - .028), q * (d / 2 - .026), h / 2), (.026, .022, h - .01), mat, .003)
            rope(p, [(q * (w / 2 + .004), -.07, h * .72), (q * (w / 2 + .03), -.05, h * .62), (q * (w / 2 + .03), .05, h * .62), (q * (w / 2 + .004), .07, h * .72)], .008)
        if fill:
            fill(w, d, h)


def floor_buoy(p, c, r=.17, mat="BO_Ochre"):
    p.lathe([(.02, -r * 1.02), (r * .5, -r * .86), (r * .86, -r * .5), (r, 0), (r * .86, r * .5), (r * .5, r * .86), (r * .26, r * 1.0), (r * .26, r * 1.22), (.03, r * 1.24)], mat, 24, m=T(*c))
    ring(p, Vector(c) + Vector((0, 0, r * 1.24)), (0, 1, 0), r * .16, .010, "RF_Steel", 12, 6)
