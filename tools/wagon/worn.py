"""What the animals of the goods wagons wear: the load of a pack animal, the harness of the horse between the shafts
(docs/design/convoys.md "Models"); runs inside Blender. fit_packs.py builds them on an animal and gives them its bones.

One rule for every animal: BODY is its own body, measured, and each piece is laid on that. x is ahead, y its left, z up from
the ground, metres. Nothing here knows an animal by name.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from wagon import CLOTH, HEWN, HIDE, IRON, PIN, SACK, STEEL, blob, bump, buckle, cloth, lash, strap  # noqa: E402
from boatkit import R, T, piece, ring, rope  # noqa: E402
from mathutils import Vector  # noqa: E402

BODY = None


class Body:
    """An animal's body as the pieces ask for it. `tack` is tools/animals/tack.py, `beast` its Beast."""

    def __init__(self, tack, beast, fur):
        self.beast = beast
        fore, hind, self.middle, top, _ = tack.measure(beast)
        self.fore, self.hind = -fore, -hind                           # x: ahead is more
        self.span = hind - fore
        self.size = max(.9, min(1.7, self.span / 1.27))               # against a horse
        self.barrel = tack.Barrel(beast, fore - .10 * self.span, hind + .20 * self.span, (0.0, self.middle), 3, fur=fur, reach=.62 * top)
        self.mid = self.fore - .35 * self.span                        # where a load lies: over the ribs, behind the withers
        self.saddle = self.fore - .285 * self.span                   # where a girth runs without meeting the forelegs
        self.out = 0.0                                                # how much further off the stiff things hang, if they touched
        self.known = {}

    def reach(self, x, deg, w=0.0):
        """How far the body reaches from its middle, the most of it under a band w wide; deg 0 on the back, 180 the belly."""
        key = (round(x, 3), round(abs(deg), 1), w)
        if key not in self.known:
            most = 0.0
            for d in (-.5, 0, .5):
                _, px, pz = self.barrel.ring(-(x + d * w), 0.0)
                for s in (-1, 1):
                    a = math.radians(abs(deg)) * s
                    n = self.barrel.N
                    t = (a + math.pi) / (2 * math.pi) * n
                    i = int(t) % n
                    j, k = (i + 1) % n, t - int(t)
                    r0, r1 = (math.hypot(px[q], pz[q] - self.middle) for q in (i, j))
                    most = max(most, r0 * (1 - k) + r1 * k)
            self.known[key] = most
        return self.known[key]

    def chest(self, z, x):
        """Its breast from above, from its right side round to its left: places the furthest skin reaches at that height."""
        out = []
        for a in range(-90, 91, 5):
            d = Vector((math.sin(math.radians(a)), -math.cos(math.radians(a)), 0))
            far = 0.0
            for dz in (-.035, 0, .035):
                c = Vector((0, -x, z + dz))
                h = self.beast.tree.ray_cast(c + d * .9, -d, .9)[0]
                far = max(far, (h - c).length if h else 0.0)
            out.append((x + far * math.cos(math.radians(a)), far * math.sin(math.radians(a))))
        return out


def hug(x, deg, off, w=0.0):
    """A point `off` outside the animal: deg 0 on the back, 90 its left side, 180 under the belly."""
    r, a = BODY.reach(x, deg, w) + off, math.radians(deg)
    return (x, r * math.sin(a), BODY.middle + r * math.cos(a))


def girth(p, x, w, start, off=.006, mat=HIDE):
    """A strap from the pad at `start` degrees down both sides and under the belly, a buckle at each side."""
    way = [hug(x, d if d <= 180 else 360 - d, off, w) for d in range(start, 361 - start, 6)]
    strap(p, [(q[0], q[1] if i * 2 < len(way) else -q[1], q[2]) for i, q in enumerate(way)], w, .006, mat, (1, 0, 0))
    for s in (-1, 1):
        q = hug(x, 84, off + .008, w)
        buckle(p, (q[0], s * q[1], q[2]), 90 * s, 0, 1.2)


@piece("PackLoad")
def pack_load(p):
    """For any back: a felt pad that follows it, a wooden tree, two big bags, a roll and a rolled canvas across the top."""
    mid, k = BODY.mid, BODY.size

    def pad(off, long, deg):
        def at(u, v):
            x = mid + long * (u - .5)
            q = hug(x, -deg + 2 * deg * v, off + .004 * bump((u * 3, v * 5, off), 2), .06)
            return (q[0] + .010 * math.sin(9 * v + 2), q[1], q[2])
        return at

    def felt(off, long, deg, thick, mat):                             # both faces and the rim: it is a thick thing
        lo, hi = pad(off, long, deg), pad(off + thick, long, deg)
        nu, nv = 16, 30
        rs = []
        for i in range(nu + 1):
            u = i / nu
            pinch = .5 if i in (0, nu) else 0.0                       # rounded at its ends
            mids = [lo(u, j / nv) for j in range(nv + 1)], [hi(u, j / nv) for j in range(nv + 1)]
            a = [tuple(Vector(q).lerp(Vector(r), pinch * .6)) for q, r in zip(*mids)]
            b = [tuple(Vector(r).lerp(Vector(q), pinch * .6)) for q, r in zip(*mids)]
            rs.append(a + b[::-1])
        p.rings(rs, mat)
    felt(.006, .66 * k, 74, .020, CLOTH)
    felt(.028, .58 * k, 66, .012, SACK)
    seat = max(hug(mid + k * q / 20, 0, 0)[2] for q in range(-6, 7))     # the highest of the back under the load
    for x in (mid - .20 * k, mid + .20 * k):                          # the tree: crossed bows, as high as they clear the back
        for deg in range(42, 13, -4):                                 # stood closer on a hump, where it would cut through
            foot, up = hug(x, deg, .052), .150 * k
            if all(math.hypot(q.y, q.z - BODY.middle) > BODY.reach(x, math.degrees(math.atan2(abs(q.y), q.z - BODY.middle))) + .030
                   for q in (Vector(foot).lerp(Vector((x, -.055, seat + up)), i / 12) for i in range(1, 13))):
                break
        for s in (-1, 1):
            q0, q1 = Vector((x, s * foot[1], foot[2])), Vector((x + .012 * s, -s * .055, seat + up))
            m = (q0 + q1) / 2
            d = q1 - q0
            p.box(tuple(m), (.055 * k, .030, d.length), HEWN, .008, rot=(math.degrees(math.atan2(-d.y, d.z)), 0, 0))
        p.bolt((x + .03 * k, 0, seat + up - .040), (1, 0, 0), .010, STEEL)
    for s in (-1, 1):                                                 # its side boards lie on the pad
        a, b = Vector(hug(mid, 26, .056 + BODY.out, .60 * k)), Vector(hug(mid, 46, .056 + BODY.out, .60 * k))
        m, d = (a + b) / 2, b - a
        p.box((mid, s * m.y, m.z), (.56 * k, d.length, .024), HEWN, .008, rot=(s * math.degrees(math.atan2(d.z, d.y)), 0, 0))
    # A bag on each side where the body is widest, its flap strapped down, both hung over the boards.
    L, D, H = .66 * k, .25 * k, .50 * k
    sides = [hug(mid + L * x / 16, d, 0) for x in range(-8, 9) for d in range(50, 121, 5)]
    broad = max(sides, key=lambda q: q[1])
    level = min(seat - .27 * k, broad[2] + .10 * k)
    wide = max(q[1] for q in sides if abs(q[2] - level) < H / 2 + .02) + .048 + BODY.out
    out = wide + D / 2 + .010
    for s in (-1, 1):
        c = (mid, s * out, level)
        blob(p, c, (L, D, H), CLOTH if s > 0 else SACK, 0, 4.2, .018, 60 + s, .08, seg=30, rows=16)

        def over(deg, off, s=s, c=c):                                 # round the bag from its top to its outer side
            a = math.radians(deg)
            q = [math.copysign(abs(t) ** (2 / 4.2), t) for t in (math.cos(a), math.sin(a))]
            return s * (abs(c[1]) + (D / 2 + off) * q[0]), c[2] + (H / 2 + off) * q[1]
        cloth(p, lambda u, v: (mid + L * 1.06 * (u - .5) * (1 - .05 * v), *over(128 - 122 * v, .026 + .004 * bump((u, v, s), 6))), 20, 26, CLOTH)
        for x in (mid - .18 * k, mid + .19 * k):
            way = [(q[0], s * q[1], q[2]) for q in (hug(x, d, .075 + BODY.out, .04) for d in range(24, 90, 6)) if q[2] > level + H / 2 + .045 and q[1] < out - D * .3]
            strap(p, way + [(x, *over(d, .034)) for d in range(120, -46, -11)], .030, .005, HIDE, (1, 0, 0))
            buckle(p, (x, s * (out + D / 2 + .044), level - .03), 90 * s, 0, 1.3)
        rope(p, [(mid - L * .485, s * (out - .06), level + H / 2), (mid - L * .508, s * (out + .05), level + .07), (mid - L * .47, s * (out + .05), level - .17 * k)], .008)
    roll = seat + .150 * k
    blob(p, (mid, 0, roll), (.36 * k, .74 * k, .19 * k), SACK, 0, 3.4, .018, 71, .10)             # the roll across the top
    rx, rz, rr = mid + .250 * k, roll + .015, .088 * k
    p.cyl((rx, -.36 * k, rz), (rx, .36 * k, rz + .005), rr, CLOTH, 22, ch=.020)
    for y in (-.36 * k, .36 * k):
        for n in range(4):
            ring(p, (rx, y * 1.003, rz + .0025), (0, 1, 0), (.018 + .019 * n) * k, .0055, CLOTH, 20, 5)
    for y in (-.22 * k, .20 * k):
        strap(p, [(rx + (rr + .004) * math.cos(a), y, rz + .0025 + (rr + .004) * math.sin(a)) for a in [math.radians(q) for q in range(-50, 231, 20)]], .026, .005, HIDE, (0, 1, 0))
    lash(p, (mid - .10 * k, mid + .10 * k), .008, level + H / 2 - .02)
    # hung on: a pan behind one bag, a water skin before the other
    back = mid - L / 2 - .045
    p.lathe([(.001, 0), (.095, .004), (.112, .040), (.116, .040), (.100, .000), (.001, -.004)], IRON, 24, m=T(back, -out, level + .08) @ R(0, -90, 12))
    p.tube([(back - .010, -out, level + .185), (back + .015, -out, level + .30)], .009, IRON, 8, bend=False)
    front = mid + L / 2 + .070
    blob(p, (front, out + .02, level + .07), (.13, .12, .30), HIDE, 0, 2.6, .012, 81)
    p.cyl((front, out + .02, level + .215), (front, out + .02, level + .250), .018, HEWN, 10)
    strap(p, [(front, out + .02, level + .240), (front - .07, out - .02, level + H / 2 + .040), (front - .16, out - .06, level + H / 2 + .040)], .022, .005, HIDE, (0, 1, 0))
    for x in (BODY.saddle - .02, mid - .19 * k):
        girth(p, x, .055 * k, 60)


@piece("Harness")
def harness(p):
    """Round a horse between the shafts, its origin on the back like a pack's: a pad and its band down to the shafts at each side,
    a girth, and the breast band it pulls by, held up over the withers, with a trace to each shaft."""
    at = 1.0                                                          # the shafts' height
    x, side = BODY.saddle, PIN + .072

    def arch(off, w, deg):
        return [(lambda q: (q[0], math.copysign(q[1], d), q[2]))(hug(x, abs(d), off, w)) for d in range(-deg, deg + 1, 6)]
    for k, (w, off, deg, t) in enumerate(((.20, .013, 66, .016), (.13, .028, 62, .012))):          # a felt, the leather pad on it
        strap(p, arch(off, w, deg), w, t, CLOTH if k == 0 else HIDE, (1, 0, 0))
    for s in (-1, 1):                                                 # two stuffed cushions either side of the spine
        strap(p, [(q[0], s * abs(q[1]), q[2]) for q in (hug(x, d, .040, .13) for d in range(10, 41, 5))], .10, .022, HIDE, (1, 0, 0))
    top = arch(.046, .06, 66)
    low = [(x, side, at), (x, side - .004, at + .10), (x, max(side - .030, top[-1][1]), at + .22)]
    strap(p, [(x, -q[1], q[2]) for q in low] + top + low[::-1], .055, .009, HIDE, (1, 0, 0))
    for s in (-1, 1):
        ring(p, (x, s * (PIN + .066), at - .035), (1, 0, 0), .040, .008, "BO_Brass", 20, 7)          # the loops the shafts lie in
        q = hug(x, 16, .066, .06)
        ring(p, (x, s * q[1], q[2] + .014), (1, 0, 0), .020, .0045, "BO_Brass", 16, 6)                # for the reins
        buckle(p, (x, s * (side + .010), at + .07), 90 * s, 0, 1.4)
        strap(p, [(x, s * (PIN + .055), at - .070), (x, s * .300, at - .135)] + [(q[0], s * q[1], q[2]) for q in (hug(x, d, .008, .06) for d in range(136, 181, 6))], .050, .007, HIDE, (1, 0, 0))
    girth(p, x, .060, 60)
    # The breast band: pulled tight, so it lies on what sticks out furthest and runs straight between.
    z, cx = 1.08, BODY.fore - .03 * BODY.span
    pts = BODY.chest(z, cx)
    edge = max(q[1] for q in pts)
    pts = [(cx - .02, -edge)] + pts + [(cx - .02, edge)]

    def pulled(off):
        """Round everything from the left ring to the right one, `off` outside it, bent and not kinked."""
        far = [(max(q[0] * math.cos(a) + q[1] * math.sin(a) for q in pts) + off, a) for a in (math.radians(d) for d in range(-90, 91, 3))]
        out = []
        for (d0, a0), (d1, a1) in zip(far, far[1:]):                  # where two neighbouring tangents cross
            k = math.sin(a1 - a0)
            out.append(((d0 * math.sin(a1) - d1 * math.sin(a0)) / k, (d1 * math.cos(a0) - d0 * math.cos(a1)) / k))
        way = [(cx - .02, -edge - off)]
        for q in out + [(cx - .02, edge + off)]:
            if math.dist(q, way[-1]) > .012:
                way.append(q)
        return [(x, y, z) for x, y in way]
    for off, w, t in ((.022, .075, .012), (.031, .042, .006)):
        strap(p, pulled(off), w, t, HIDE, (0, 0, 1))
    for s in (-1, 1):
        g = (cx, s * (edge + .018), z)
        ring(p, (g[0] - .02, g[1], g[2]), (0, 1, 0), .030, .006, "BO_Brass", 18, 7)
        strap(p, [(g[0] - .040, g[1], g[2]), (.05, s * (edge + .030), z - .015), (x, s * (side + .012), at + .045), (-.45, s * (side + .014), at + .010), (-1.02, s * (side + .030), at - .045)], .036, .007, HIDE, (0, 0, 1))  # the trace, to its hook on the shaft
        buckle(p, (.05, s * (edge + .040), z - .012), 90 * s, 0, 1.2)
        up = [hug(cx, d, .010, .04) for d in range(0, 80, 6)]         # over the withers, to hold the band up
        strap(p, [(q[0], s * q[1], q[2]) for q in up] + [(g[0] - .01, g[1], g[2] + .030)], .034, .006, HIDE, (1, 0, 0))
