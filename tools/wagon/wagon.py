"""The towns' goods wagon, what it carries, and the packs of the animals (docs/design/convoys.md "Models"); runs inside Blender.

Metres. The wagon: +X the way it goes, z = 0 the ground, its origin between the axles (Convoys.h, ConvoyCarrier::x, y). Wheels
are parts of their own, turning about Y. A load stands on z = 0 and is LOAD long and WIDE wide: two of them fill the bed. A pack
has its origin on the middle of the animal's back.
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "boats"))
from boatkit import R, T, piece, ring, rflib, rope, run  # noqa: E402
from mathutils import Vector, noise  # noqa: E402

rflib.MATS.update({"WG_Sack": (1, 1, "box"), "WG_Canvas": (1.5, 1.5, "box"), "WG_Leather": (.5, .5, "grain"), "WG_Wheel": (1, 1, "grain"), "WG_Tyre": (1, 1, "box"), "WG_Paint": (3, 3, "stand"), "WG_PaintLow": (3, 3, "stand")})
HEWN, DECK, IRON, STEEL, ROPE, HIDE, SACK, CLOTH = "BO_Hewn", "BO_Deck", "RF_Dark", "RF_Steel", "BO_Rope", "WG_Leather", "WG_Sack", "WG_Canvas"
AXLES = (.92, -.86)                 # front, rear
RADII = (.43, .56)
TRACK = .77                         # from the middle to the middle of a wheel
FLOOR = .84                         # top of the bed's boards
BED = 2.72
WIDE = 1.10                         # inside, between the side boards
LOAD = 1.18
SHAFT = 4.12                        # how far the shafts reach in front of the wagon's middle
PIN = .30                           # half the way between them where the animal stands (a horse is .60 wide there)


def bump(p, k, s=0.0):
    return noise.noise(Vector((p[0] * k + s, p[1] * k + 2.3 * s, p[2] * k - s)))


def cloth(p, pts_fn, nu, nv, mat, wrap=False):
    """A surface from pts_fn(u, v), u and v from 0 to 1."""
    v = [tuple(pts_fn(i / nu, j / nv)) for j in range(nv + 1) for i in range(nu + 1)]
    f = [(j * (nu + 1) + i, j * (nu + 1) + i + 1, (j + 1) * (nu + 1) + i + 1, (j + 1) * (nu + 1) + i) for j in range(nv) for i in range(nu)]
    p.add(v, f, mat)


def blob(p, c, size, mat, yaw=0.0, power=2.6, wrinkle=.018, seed=0, flat=.0, tip=0.0, seg=22, rows=13):
    """A stuffed bag: a rounded box, sagging where it lies, with creases that run to its corners."""
    sx, sy, sz = (q / 2 for q in size)

    def se(a, e):
        return math.copysign(abs(a) ** (2 / e), a)
    rs = []
    for j in range(rows + 1):
        b = -math.pi / 2 + math.pi * j / rows
        r = []
        for i in range(seg):
            a = 2 * math.pi * i / seg
            x, y, z = se(math.cos(b), power) * se(math.cos(a), power), se(math.cos(b), power) * se(math.sin(a), power), se(math.sin(b), power)
            q = Vector((x * sx, y * sy, z * sz))
            w = 1 + (bump(q, 4.2, seed) * 1.6 + bump(q, 11, seed + 3) * .8) * wrinkle / max(.05, min(sx, sy, sz)) * .5
            w += .035 * math.sin(9 * a + seed) * abs(z) ** 3
            q = q * w
            if q.z < 0:                                             # it spreads where it lies
                k = 1 + .10 * min(1, -q.z / sz)
                q.x, q.y, q.z = q.x * k, q.y * k, q.z * (1 - flat)
            r.append(tuple(q))
        rs.append(r)
    with p.at(T(*c) @ R(tip, 0, yaw)):
        p.rings(rs, mat)


def stitched_bag(p, c, size, yaw=0.0, seed=0, tip=0.0):
    """A sewn sack lying down: ears at its corners, a sewn mouth with the twine showing."""
    blob(p, c, size, SACK, yaw, 3.0, .022, seed, .12, tip)
    lx, ly, lz = size
    with p.at(T(*c) @ R(tip, 0, yaw)):
        for s in (-1, 1):
            pts = []
            for i in range(9):
                y = -ly * .40 + ly * .80 * i / 8
                pts.append((s * (lx * .5 + .004 + .010 * math.cos(y * 9 + seed)), y, lz * .02 + .010 * math.sin(i * 2.1 + seed)))
            p.tube(pts, .011, SACK, 6)
            for i in range(8):
                a, b = Vector(pts[i]), Vector(pts[i + 1])
                m = (a + b) / 2
                p.tube([m + Vector((0, -.012, .012)), m + Vector((s * .009, 0, 0)), m + Vector((0, .012, -.012))], .0022, "BO_Twine", 4, bend=False)
            if s > 0:
                for t in (-1, 1):                                    # the ears
                    e = Vector(pts[0 if t < 0 else -1])
                    p.cyl(e, e + Vector((.035, t * .035, .010)), .020, SACK, 8, r2=.009, ch=.004)


def strap(p, pts, w, t, mat=HIDE, up=(0, 1, 0)):
    """A flat band through the points, w wide along `up` and t thick, half of that to each side of them."""
    P = [Vector(q) for q in pts]
    rs = []
    for i, q in enumerate(P):
        d = (P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized()
        o = Vector(up)
        o = (o - d * o.dot(d)).normalized()
        n = o.cross(d)
        rs.append([tuple(q + o * (a * w / 2) + n * (b * t / 2)) for a, b in ((-1, -1), (-1, .4), (-.86, 1), (.86, 1), (1, .4), (1, -1))])
    p.rings(rs, mat, (True, True), grain=(1, 0, 0))


def buckle(p, c, yaw=0.0, pitch=0.0, k=1.0):
    with p.at(T(*c) @ R(0, pitch, yaw)):
        w, h, r = .028 * k, .022 * k, .0032 * k
        p.tube([(0, -w, -h), (0, w, -h), (0, w, h), (0, -w, h), (0, -w, -h)], r, "BO_Brass", 6, bend=.004)
        p.cyl((0, 0, -h), (.004, 0, h * 1.1), r * .8, "BO_Brass", 6, ch=0)


def nail_row(p, a, b, n, normal, r=.0055, mat=IRON):
    a, b = Vector(a), Vector(b)
    for i in range(n):
        q = a + (b - a) * ((i + .5) / n)
        p.lathe([(r, 0), (r * .8, r * .45), (r * .3, r * .62)], mat, 8, m=T(*q) @ Vector(normal).to_track_quat("Z", "Y").to_matrix().to_4x4())


# ---- The wagon ------------------------------------------------------------------------------------------------------------

def wheel(p, name, c, r, spokes):
    """Felloes, spokes and a turned nave, an iron tyre shrunk on; it turns about Y."""
    side = 1 if c[1] > 0 else -1
    p.part(name, c)
    with p.at(T(*c) @ R(90, 0, 0)):                              # its axis is now z; outwards is -side
        n = spokes // 2
        w, d = .062, .074
        for i in range(n):                                       # one felloe for two spokes
            a0, a1 = 2 * math.pi * (i + .012) / n, 2 * math.pi * (i + .988) / n
            rs = []
            for k in range(9):
                a = a0 + (a1 - a0) * k / 8
                ri, ro = r - .012 - d, r - .012
                sect = [(ri, -w * .32), (ri + .010, -w * .5), (ro, -w * .5), (ro, w * .5), (ri + .010, w * .5), (ri, w * .32)]
                rs.append([(q * math.cos(a), q * math.sin(a), z) for q, z in sect])
            p.rings(rs, "WG_Wheel", grain=(math.cos((a0 + a1) / 2 + math.pi / 2), math.sin((a0 + a1) / 2 + math.pi / 2), 0))
            m = a1 + .012 * math.pi / n
            for z in (-1, 1):                                    # a plate over each joint
                with p.at(R(0, 0, math.degrees(m)) @ T(r - .048, 0, z * (w * .5 + .001))):
                    p.box((0, 0, 0), (.030, .10, .004), IRON, .001)
                    for t in (-1, 1):
                        p.bolt((0, t * .034, z * .002), (0, 0, z), .006, STEEL)
        tyre = [(r - .013, -.031), (r - .001, -.031), (r, -.027), (r, .027), (r - .001, .031), (r - .013, .031)]
        seg = 56
        p.rings([[(q * math.cos(2 * math.pi * i / seg), q * math.sin(2 * math.pi * i / seg), z) for i in range(seg)] for q, z in tyre], "WG_Tyre", closed=True)
        for i in range(n):
            a = 2 * math.pi * (i + .5) / n
            o = Vector((math.cos(a), math.sin(a), 0))
            p.bolt(o * (r - .0012), o, .008, IRON, .002)
        for i in range(spokes):
            a = 2 * math.pi * (i + .5) / spokes
            rs = []
            for k in range(6):
                q = .085 + (r - .095 - .085) * k / 5
                hw = .021 - .006 * math.sin(math.pi * k / 5) + (.004 if k == 0 else 0)
                ht = .029 - .008 * math.sin(math.pi * k / 5) - .004 * k / 5
                z = .012 * side * (1 - k / 5)                    # dished
                rs.append([(q, hw * math.cos(t) * (1.15 if abs(math.cos(t)) > .7 else 1), z + ht * math.sin(t)) for t in (2 * math.pi * j / 10 for j in range(10))])
            with p.at(R(0, 0, math.degrees(a))):
                p.rings(rs, "WG_Wheel", grain=(1, 0, 0))
        p.lathe([(.060, -.125), (.072, -.110), (.076, -.060), (.098, -.044), (.100, .044), (.076, .060), (.072, .110), (.060, .125)], "WG_Wheel", 26)
        for z, q in ((-.108, .0745), (-.066, .0785), (.066, .0785), (.108, .0745)):
            p.lathe([(q, z - .012), (q + .004, z - .010), (q + .004, z + .010), (q, z + .012)], IRON, 26)
        o = -side
        p.lathe([(.046, o * .124), (.046, o * .150), (.034, o * .158), (.001, o * .160)][::1 if o > 0 else -1], IRON, 18)   # the hub cap
        p.box((0, 0, o * .168), (.052, .020, .018), STEEL, .003)
        grease = [(.058, o * .1255), (.050, o * .127)]
        p.lathe(grease[::1 if o > 0 else -1], "RF_Rubber", 18)
    p.body()


@piece("TradeWagon")
def trade_wagon(p):
    rng = p.rng
    half = WIDE / 2 + .032
    # under it: the perch, two sills, cross timbers, axles with their irons
    p.box((.02, 0, .575), (1.98, .085, .095), HEWN, .010)
    for s in (-1, 1):
        p.box((0, s * .36, .742), (BED - .06, .085, .125), HEWN, .009)
        nail_row(p, (-BED * .45, s * .403, .742), (BED * .45, s * .403, .742), 7, (0, s, 0), .008)
    for x in (-1.26, -.62, .06, .66, 1.26):
        p.box((x, 0, .772), (.075, 2 * half + .03, .062), HEWN, .007)
        for s in (-1, 1):
            p.bolt((x, s * .36, .803), (0, 0, 1), .012, STEEL)
    for x, r in zip(AXLES, RADII):
        top = .680
        p.box((x, 0, (r + top) / 2 + .02), (.115, 1.02, top - r + .02), HEWN, .010)       # the bolster on its axle
        p.box((x, 0, r), (.085, 1.26, .088), HEWN, .008)
        for s in (-1, 1):
            p.cyl((x, s * .60, r), (x, s * (TRACK + .15), r), .031, STEEL, 16)
            for d in (-1, 1):
                p.tube([(x + d * .052, s * .47, r - .055), (x + d * .052, s * .47, top + .02)], .008, IRON, 8, bend=False)
                p.bolt((x + d * .052, s * .47, r - .060), (0, 0, -1), .012, STEEL)
            p.box((x, s * .47, r - .052), (.135, .040, .010), IRON, .002)
            p.tube([(x, s * .30, r + .02), (.02 + (x - .02) * .45, s * .10, .575)], .014, IRON, 8, bend=False)            # braces to the perch
        # leaf springs across the bolster's ends
        for s in (-1, 1):
            for k in range(4):
                L = .56 - .11 * k
                pts = [(x + L * (i / 6 - .5), s * .445, top + .004 + .012 * k + .05 * ((2 * i / 6 - 1) ** 2) * (L / .56) ** 2) for i in range(7)]
                strap(p, pts, .052, .009, STEEL, (0, 1, 0))
            p.box((x, s * .445, top + .026), (.050, .070, .066), IRON, .004)
    p.cyl((AXLES[0], 0, .60), (AXLES[0], 0, .80), .024, STEEL, 16)                       # the king pin
    ring(p, (AXLES[0], 0, .690), (0, 0, 1), .26, .011, STEEL, 36, 8)
    # the floor: boards across, uneven, worn paler in the middle
    x = -BED / 2
    i = 0
    while x < BED / 2 - .02:
        w = min(rng.uniform(.105, .150), BED / 2 - x)
        dz = rng.uniform(-.003, .003)
        p.box((x + w / 2, rng.uniform(-.004, .004), FLOOR - .014 + dz), (w - .005, WIDE + .05, .028), DECK, .003, rot=(0, rng.uniform(-.25, .25), rng.uniform(-.3, .3)))
        for s in (-1, 1):
            for d in (-.22, .22):
                p.lathe([(.0058, 0), (.0046, .002)], IRON, 7, m=T(x + w / 2 + d * w, s * .36, FLOOR + dz - .0004))
        x += w
        i += 1
    # side boards and ends: three planks each, posts in iron pockets, a cap worn round
    lift = .028
    for s in (-1, 1):
        z = FLOOR + .008
        for k in range(3):
            h = (.150, .140, .125)[k]
            p.box((0, s * (half - .004), z + h / 2), (BED - rng.uniform(.01, .05), .024, h - .008), ("BO_Green", DECK, "BO_Green")[k], .004, rot=(s * rng.uniform(-.5, .5), rng.uniform(-.12, .12), 0))
            z += h
        p.box((0, s * (half + .002), z + lift / 2), (BED + .02, .052, lift), HEWN, .009)
        for x in (-1.24, -.44, .40, 1.24):
            p.box((x, s * (half + .030), FLOOR + .17), (.062, .044, .56), HEWN, .006, rot=(s * -2.0, 0, 0))
            for q in (FLOOR - .055, FLOOR + .07):
                p.box((x, s * (half + .055), q), (.085, .008, .034), IRON, .002)
                p.box((x - .040, s * (half + .030), q), (.007, .055, .034), IRON, .002)
                p.box((x + .040, s * (half + .030), q), (.007, .055, .034), IRON, .002)
            for q in (.08, .225, .36):
                p.bolt((x, s * (half + .052 - .014 * q), FLOOR + q), (0, s, 0), .008, STEEL)
        # rings the ropes go through
        for x in (-1.02, -.66, 0, .62, 1.02):
            p.box((x, s * (half + .012), FLOOR + .30), (.050, .010, .034), IRON, .002)
            ring(p, (x, s * (half + .030), FLOOR + .278), (1, 0, .2), .020, .0045, STEEL, 16, 6)
    for e in (-1, 1):
        z = FLOOR + .008
        for k in range(3 if e > 0 else 2):
            h = (.150, .140, .125)[k]
            p.box((e * (BED / 2 + .010), 0, z + h / 2), (.026, WIDE + .035, h - .008), DECK if (k + e) % 2 else "BO_Green", .004, rot=(0, rng.uniform(-.6, .6), rng.uniform(-.15, .15)))
            z += h
        for s in (-1, 1):
            p.box((e * (BED / 2 + .032), s * .36, FLOOR + .15), (.030, .060, z - FLOOR + .10), HEWN, .005)
            for q in (.07, .21):
                p.bolt((e * (BED / 2 + .047), s * .36, FLOOR + q), (e, 0, 0), .009, STEEL)
    # tailgate chains
    for s in (-1, 1):
        a, b = Vector((-BED / 2 - .03, s * .47, FLOOR + .27)), Vector((-BED / 2 + .16, s * (half + .062), FLOOR + .33))
        for k in range(9):
            t = k / 8
            q = a.lerp(b, t) + Vector((-.030 * math.sin(math.pi * t), s * .018 * math.sin(math.pi * t), -.10 * math.sin(math.pi * t)))
            ring(p, q, (0, 1, 1) if k % 2 else (1, 0, .3), .012, .0032, STEEL, 10, 5)
    # the box seat in front, its folded blanket and the footboard
    p.box((1.18, 0, FLOOR + .56), (.36, WIDE + .10, .030), DECK, .006)
    for s in (-1, 1):
        p.box((1.16, s * .49, FLOOR + .40), (.24, .034, .30), HEWN, .006)
    p.box((1.34, 0, FLOOR + .575), (.030, WIDE + .10, .062), HEWN, .008)
    blob(p, (1.17, -.22, FLOOR + .597), (.32, .44, .060), CLOTH, 4, 5, .008, 7, .1)
    blob(p, (1.17, -.21, FLOOR + .640), (.29, .40, .040), SACK, 2, 5, .008, 9, .1)
    p.box((1.52, 0, FLOOR - .02), (.34, .92, .026), DECK, .005, rot=(0, -24, 0))
    for s in (-1, 1):
        strap(p, [(1.33, s * .40, FLOOR - .10), (1.50, s * .40, FLOOR - .055), (1.70, s * .40, FLOOR + .030)], .036, .008, IRON, (0, 1, 0))
    # brake: shoe on the rear wheel, rod and lever
    s = -1
    xb = AXLES[1] + RADII[1] * .80 + .06
    p.box((xb, s * TRACK, RADII[1] + .30), (.055, .075, .17), HEWN, .008, rot=(0, -38, 0))
    p.box((xb + .045, s * .60, RADII[1] + .255), (.060, .42, .060), HEWN, .006)
    p.tube([(xb + .06, s * .69, RADII[1] + .25), (.55, s * .69, .76), (.98, s * .69, FLOOR + .03)], .009, IRON, 8, bend=.05)
    p.box((1.03, s * .705, FLOOR + .28), (.040, .016, .72), STEEL, .004, rot=(0, 12, 0))
    p.cyl((1.115, s * .705, FLOOR + .60), (1.155, s * .705, FLOOR + .79), .019, HIDE, 10)
    # a water cask on the left side, on its shelf, hooped, with a tap
    c = Vector((-.12, half + .205, FLOOR - .30))
    p.box((c.x, half + .19, c.z - .018), (.46, .36, .030), DECK, .005)
    for d in (-.17, .17):
        p.tube([(c.x + d, half + .06, FLOOR + .06), (c.x + d, half + .355, c.z - .02), (c.x + d, .36, c.z - .10)], .010, IRON, 8, bend=.02)
    barrel(p, c, .150, .40, 6)
    strap(p, [(c.x + .165 * math.cos(a), c.y + .165 * math.sin(a) - .0, c.z + .20) for a in [math.radians(q) for q in range(-10, 191, 15)]], .030, .004, HIDE, (0, 0, 1))
    p.cyl((c.x, c.y + .145, c.z + .07), (c.x, c.y + .205, c.z + .07), .012, "BO_Brass", 10)
    p.cyl((c.x, c.y + .190, c.z + .07), (c.x, c.y + .190, c.z + .035), .008, "BO_Brass", 8)
    # bucket and grease pot under the tail, a spare spoke and an axe on the side
    bucket(p, (-1.28, -.18, .44))
    p.tube([(-1.28, -.18, .72), (-1.285, -.18, .665)], .006, IRON, 6, bend=False)
    p.box((.58, half + .066, FLOOR + .10), (.78, .036, .034), HEWN, .008, rot=(0, 3, 0))
    p.prism([(-.02, -.030), (.075, -.058), (.088, 0), (.075, .048), (-.02, .026)], .020, IRON, m=T(.92, half + .066, FLOOR + .085) @ R(0, 183, 0), ch=.006)
    for x in (.34, .70):
        strap(p, [(x, half + .052, FLOOR + .16), (x, half + .095, FLOOR + .12), (x, half + .095, FLOOR + .07), (x, half + .052, FLOOR + .04)], .026, .004, HIDE, (1, 0, 0))
    # a lantern on its hook beside the seat
    lantern(p, (1.30, -half - .13, FLOOR + .40))
    p.tube([(1.24, -half - .03, FLOOR + .33), (1.24, -half - .03, FLOOR + .72), (1.30, -half - .13, FLOOR + .74), (1.30, -half - .13, FLOOR + .655)], .008, IRON, 8, bend=.03)
    # the shafts: from the front axle, up and in to the animal's sides
    for s in (-1, 1):
        pts = [(AXLES[0] + .06, s * .42, .56), (1.70, s * .46, .60), (2.35, s * (PIN + .12), .80), (3.05, s * (PIN + .07), .93), (3.75, s * (PIN + .06), .98), (SHAFT, s * (PIN + .03), 1.00)]
        P = smooth_path(pts, 6)
        rs = []
        for i, q in enumerate(P):
            d = (P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized()
            o = d.cross(Vector((0, 0, 1))).normalized()
            u = o.cross(d)
            k = i / (len(P) - 1)
            a = (.036 - .012 * k) * (1 + .10 * bump(q, 5, s))
            rs.append([tuple(q + (o * math.cos(t) + u * math.sin(t)) * a) for t in (2 * math.pi * j / 12 for j in range(12))])
        p.rings(rs, HEWN, grain=(1, 0, .1))
        for i, k in ((2, .040), (12, .036), (24, .029), (29, .027)):
            d = (P[i + 1] - P[i]).normalized()
            p.cyl(P[i] - d * .020, P[i] + d * .020, k, IRON, 14, ch=.002)
        # chain traces to the breast collar's height
        a, b = Vector((1.55, s * .33, .66)), Vector((SHAFT - .12, s * (PIN + .005), .955))
        for i in range(58):
            t = i / 57
            q = a.lerp(b, t) + Vector((0, 0, -.075 * math.sin(math.pi * t)))
            ring(p, q, (0, 1, .4) if i % 2 else (.3, .2, 1), .015, .0036, STEEL, 9, 5)
    p.box((1.56, 0, .655), (.060, .86, .058), HEWN, .010)                               # the bar the traces pull on
    p.box((1.24, 0, .60), (.66, .050, .040), IRON, .004)
    for x, r, n, name in ((AXLES[0], RADII[0], 12, "F"), (AXLES[1], RADII[1], 14, "R")):
        for s, side in ((1, "L"), (-1, "R")):
            wheel(p, "Wheel" + name + side, (x, s * TRACK, r), r, n)
    coil_on_hook(p, (-.90, -half - .075, FLOOR + .16))


def smooth_path(pts, n):
    P = [Vector(q) for q in pts]
    Q = [P[0] * 2 - P[1]] + P + [P[-1] * 2 - P[-2]]
    out = []
    for i in range(1, len(Q) - 2):
        a, b, c, d = Q[i - 1:i + 3]
        for k in range(n):
            t = k / n
            out.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    return out + [P[-1]]


def coil_on_hook(p, c, r=.13, turns=5):
    """Rope hung up in loops."""
    pts = []
    for i in range(turns * 16 + 1):
        a = 2 * math.pi * i / 16 + 1.2
        k = r * (1 + .10 * math.sin(i * .23) + p.rng.uniform(-.02, .02))
        pts.append((c[0] + k * .80 * math.sin(a), c[1] - .008 * (i / 16) + .004 * math.sin(i), c[2] + k * 1.15 * math.cos(a)))
    p.tube(pts, .010, ROPE, 6, bend=False)
    p.tube([(c[0], c[1] + .05, c[2] + r * 1.10), (c[0], c[1] - .055, c[2] + r * 1.10), (c[0], c[1] - .060, c[2] + r * 1.30)], .008, IRON, 8, bend=.01)


def barrel(p, c, r, h, hoops=6, head=DECK):
    """Bulged oak staves one by one, iron hoops, sunken heads. `c` the middle of its foot."""
    n = 18
    c = Vector(c)
    prof = lambda t: r * (.86 + .14 * math.sin(math.pi * t) ** .8)
    for i in range(n):
        a0, a1 = 2 * math.pi * (i + .012) / n, 2 * math.pi * (i + .988) / n
        j = p.rng.uniform(-.0014, .0014)
        rs = []
        for k in range(8):
            t = k / 7
            q = prof(t) + j
            rs.append([(c.x + e * math.cos(a), c.y + e * math.sin(a), c.z + h * t) for e, a in ((q, a0), (q + .0012, (a0 + a1) / 2), (q, a1), (q - .020, a1), (q - .020, a0))])
        p.rings(rs, HEWN if i % 5 else DECK, grain=(0, 0, 1))
    for t in ((.03, .16, .32, .68, .84, .97) if hoops > 4 else (.05, .28, .72, .95)):
        q = prof(t) + .0015
        w = .013 * (h / .5) ** .3
        ring_band(p, c + Vector((0, 0, h * t)), q, w)
    for t in (.045, .955):
        z = c.z + h * t
        k = prof(t) - .019
        for i in range(4):
            y0, y1 = -k + 2 * k * i / 4 + .001, -k + 2 * k * (i + 1) / 4 - .001
            row = [y0 + (y1 - y0) * j / 5 for j in range(6)]
            v = []
            for y in row:
                x = math.sqrt(max(0, k * k - y * y))
                v += [(c.x - x, c.y + y, z), (c.x + x, c.y + y, z)]
            f = [(2 * j, 2 * j + 1, 2 * j + 3, 2 * j + 2) for j in range(5)]
            p.add(v, f if t > .5 else [q[::-1] for q in f], head, grain=(1, 0, 0))
    p.cyl(c + Vector((r * .45, 0, h * .955)), c + Vector((r * .45, 0, h * .955 + .010)), .020, HEWN, 12)


def ring_band(p, c, r, w):
    prof = [(r - .001, -w), (r + .0028, -w), (r + .0036, 0), (r + .0028, w), (r - .001, w)]
    p.lathe(prof, STEEL, 40, m=T(*c), cap=(False, False))
    p.bolt(c + Vector((r + .003, 0, 0)), (1, 0, 0), .005, IRON)


def bucket(p, c):
    x, y, z = c
    p.lathe([(.085, 0), (.092, .004), (.118, .20), (.123, .204), (.123, .212), (.112, .206), (.086, .012), (.001, .010)], "RF_Galv", 26, m=T(*c), cap=(True, False))
    for t in (.06, .15):
        p.lathe([(.0925 + .13 * t, t - .004), (.0955 + .13 * t, t), (.0925 + .13 * t, t + .004)], "RF_Galv", 26, m=T(*c), cap=(False, False))
    p.tube([(x - .118, y, z + .19), (x - .10, y, z + .25), (x, y, z + .285), (x + .10, y, z + .25), (x + .118, y, z + .19)], .0045, STEEL, 6)


def lantern(p, c):
    """A storm lantern: tank, cage, glass, the flame's place, chimney and bail."""
    x, y, z = c
    p.lathe([(.055, 0), (.066, .006), (.066, .036), (.050, .050), (.030, .056)], "BO_Ochre", 22, m=T(*c))
    p.lathe([(.032, .058), (.044, .085), (.044, .112), (.030, .142)], "RF_Glass", 20, m=T(*c), cap=(False, False))
    p.cyl((x, y, z + .056), (x, y, z + .076), .010, "BO_Brass", 10)
    p.lathe([(.001, .078), (.007, .088), (.001, .112)], "RF_Light", 10, m=T(*c))
    p.lathe([(.034, .142), (.040, .148), (.030, .172), (.036, .180), (.036, .192), (.012, .204)], "BO_Ochre", 20, m=T(*c))
    for a in range(4):
        t = math.pi / 4 + a * math.pi / 2
        p.tube([(x + .056 * math.cos(t), y + .056 * math.sin(t), z + .035), (x + .052 * math.cos(t), y + .052 * math.sin(t), z + .10), (x + .036 * math.cos(t), y + .036 * math.sin(t), z + .150)], .0032, "RF_Galv", 6)
    p.tube([(x - .050, y, z + .15), (x - .046, y, z + .215), (x, y, z + .250), (x + .046, y, z + .215), (x + .050, y, z + .15)], .0028, STEEL, 6)


# ---- What it carries ------------------------------------------------------------------------------------------------------

def lash(p, xs, r=.0095, low=.05, knot=.72):
    """Ropes pulled tight over what is there already: round the load's own outline at each x, so they lie on it."""
    for x in xs:
        got = []
        for f in p.cur.f:                                             # where its faces cross that plane
            for a, b in zip(f, f[1:] + f[:1]):
                a, b = p.cur.v[a], p.cur.v[b]
                if (a.x < x) != (b.x < x):
                    got.append(tuple(a.lerp(b, (x - a.x) / (b.x - a.x)).yz))
        lo = sorted(got)
        chain = []
        for q in lo:                                                  # the upper outline, from one side to the other
            while len(chain) > 1 and (chain[-1][0] - chain[-2][0]) * (q[1] - chain[-2][1]) - (chain[-1][1] - chain[-2][1]) * (q[0] - chain[-2][0]) >= 0:
                chain.pop()
            chain.append(q)
        left, right = min(q[0] for q in got), max(q[0] for q in got)
        chain = [(left, low)] + chain + [(right, low)]
        n = len(chain)
        out = []
        for i, (y, z) in enumerate(chain):                            # out by the rope's half thickness
            a, b = chain[max(0, i - 1)], chain[min(n - 1, i + 1)]
            d = Vector((b[0] - a[0], b[1] - a[1]))
            d = d.normalized() if d.length > 1e-6 else Vector((1, 0))
            q = Vector((y - d.y * r * .8, z + d.x * r * .8))
            if not out or (q - out[-1]).length > .030:
                out.append(q)
        rope(p, [(x + .006 * math.sin(3 * i), q.x, q.y) for i, q in enumerate(out)], r, ROPE, 7)
        q = out[int(len(out) * knot)]
        blob(p, (x, q.x, q.y + r * .6), (.046, .040, .034), ROPE, 20, 2, .006, x * 9, seg=10, rows=6)
        p.tube([(x, q.x, q.y + r), (x + .05, q.x + .03, q.y + r * .8), (x + .11, q.x + .025, q.y + r * .3)], r * .8, ROPE, 6)


@piece("Cargo_Sacks")
def cargo_sacks(p):
    rng = p.rng
    k = 0
    top = [.0, .0]
    for layer, (n, z) in enumerate((((2, 3), .12), ((2, 2.6), .315), ((1, 2), .495))):
        cols, rows = n
        L, W = .56, .355
        for i in range(cols):
            m = 3 if layer < 2 else 2
            for j in range(m):
                y = (j - (m - 1) / 2) * W * (1.0 if layer == 0 else .97)
                x = (i - (cols - 1) / 2) * (L + .015) + rng.uniform(-.02, .02) + (.03 if layer == 2 else 0)
                turn = 90 if layer == 1 and False else 0
                stitched_bag(p, (x, y + rng.uniform(-.012, .012), z), (L * rng.uniform(.94, 1.03), W * rng.uniform(.96, 1.03), .225 * rng.uniform(.92, 1.05)),
                             turn + rng.uniform(-5, 5), k, rng.uniform(-3, 3))
                k += 1
    stitched_bag(p, (.36, .06, .50), (.50, .33, .20), 78, 31, 5)
    lash(p, (-.28, .24))


@piece("Cargo_Crates")
def cargo_crates(p):
    crate(p, (-.29, -.255, 0), (.56, .50, .46), 1.5)
    crate(p, (-.30, .275, 0), (.54, .48, .40), -2)
    crate(p, (.29, .02, 0), (.52, .98, .36), .6, slats=5)
    crate(p, (.27, -.19, .365), (.48, .46, .30), 4, paint="BO_Ochre")
    crate(p, (-.27, .26, .405), (.44, .40, .26), -7, paint="BO_Green")
    # a canvas thrown over the back pair and tied down
    x0, x1, y0, y1, top = -.585, -.005, -.515, -.020, .497

    def over(u, v):
        x, y = x0 - .13 + (x1 - x0 + .10) * u, y0 - .24 + (y1 - y0 + .21) * v
        dx, dy = max(0, x0 - x), max(0, y0 - y)
        fold = .010 * math.sin(26 * u + 2) * min(1, dy * 9) + .010 * math.sin(24 * v) * min(1, dx * 9)
        q = (max(x, x0) - (.006 + abs(fold) if dx else 0), max(y, y0) - (.006 + abs(fold) if dy else 0))
        z = top - max(dx, dy) - .15 * min(dx, dy) + .005 * bump((x, y, 0), 9, 3) + .004
        return (q[0], q[1], z)
    cloth(p, over, 44, 44, CLOTH)
    blob(p, (.31, .30, .43), (.40, .34, .15), CLOTH, 12, 3.4, .024, 17, .1)
    for d in (-.09, .10):
        strap(p, [(.31 + d, .30 + .19 * math.cos(a), .425 + .088 * math.sin(a)) for a in [math.radians(q) for q in range(-20, 201, 20)]], .024, .004, HIDE, (1, 0, 0))
        buckle(p, (.31 + d, .30 + .02, .518), 90, 90)
    lash(p, (-.30,))


def crate(p, c, size, yaw=0.0, paint=None, slats=4):
    """Boards on battens, nailed, rope beckets, marks burnt on the end."""
    L, W, H = size
    wood = paint or DECK
    rng = p.rng
    with p.at(T(*c) @ R(0, 0, yaw)):
        n = max(3, round(H / .11))
        for i in range(n):
            z = H * (i + .5) / n
            h = H / n - .006
            for s in (-1, 1):
                p.box((0, s * (W / 2 - .009), z), (L - .004, .018, h), wood, .003, rot=(rng.uniform(-.5, .5), 0, 0))
                p.box((s * (L / 2 - .009), 0, z), (.018, W - .040, h), wood, .003)
                for e in (-1, 1):
                    for d in (-.25, .25):
                        p.lathe([(.0042, 0), (.003, .0014)], IRON, 6, m=T(e * (L / 2 - .028), s * W / 2, z + d * h) @ R(-90 * s, 0, 0))
        for s in (-1, 1):
            for e in (-1, 1):
                p.box((e * (L / 2 + .008), s * (W / 2 - .035), H / 2), (.018, .058, H), HEWN, .003)
        for i in range(slats):
            y = -W / 2 + W * (i + .5) / slats
            p.box((0, y, H + .009), (L + .010, W / slats - .006, .018), wood, .003, rot=(0, 0, rng.uniform(-.4, .4)))
            for e in (-1, 1):
                p.lathe([(.0045, 0), (.0032, .0015)], IRON, 6, m=T(e * (L / 2 - .03), y, H + .018))
        for e in (-1, 1):
            p.box((e * (L / 2 - .07), 0, H + .024), (.055, W - .02, .012), HEWN, .003)
        for e in (-1, 1):
            rope(p, [(e * (L / 2 + .012), -.080, H * .70), (e * (L / 2 + .040), -.055, H * .60), (e * (L / 2 + .046), 0, H * .56), (e * (L / 2 + .040), .055, H * .60), (e * (L / 2 + .012), .080, H * .70)], .0085)
        # iron corners
        for sx in (-1, 1):
            for sy in (-1, 1):
                p.box((sx * (L / 2 + .002), sy * (W / 2 + .002), H - .03), (.050, .050, .004), IRON, .001)
                p.box((sx * (L / 2 - .018), sy * (W / 2 + .002), H - .03), (.050, .004, .055), IRON, .001)


@piece("Cargo_Barrels")
def cargo_barrels(p):
    for x, y, h in ((-.33, -.285, .62), (-.30, .275, .60), (.29, -.27, .60), (.31, .28, .63)):
        barrel(p, (x, y, .0), .245, h, 6)
    with p.at(T(-.24, .0, .775) @ R(90, 0, 0)):                       # a keg lying in the gap on top
        barrel(p, (0, 0, -.22), .155, .44, 4)
    with p.at(T(.30, .02, .765) @ R(88, 0, 8)):
        barrel(p, (0, 0, -.20), .145, .40, 4)
    for s in (-1, 1):                                                 # chocks and straw
        p.prism([(0, 0), (.12, 0), (0, .075)], .30, HEWN, m=T(.03 * s, s * .02, .0) @ R(0, 0, 90 * s))
    lash(p, (-.36, .33))


@piece("Cargo_Bales")
def cargo_bales(p):
    """Pressed cloth and wool: canvas round them, bulging between the cords, a torn corner showing what is inside."""
    k = 0
    for x, y, z, s, yaw in ((-.29, -.265, .20, (.55, .52, .40), 1), (-.30, .275, .19, (.54, .50, .38), -2), (.29, -.27, .19, (.55, .52, .38), 2), (.30, .27, .205, (.54, .51, .41), 0),
                            (-.17, .0, .57, (.52, .60, .36), 3), (.31, .05, .545, (.42, .54, .32), 82)):
        mat = (CLOTH, SACK, CLOTH, CLOTH, SACK, CLOTH)[k]
        blob(p, (x, y, z), s, mat, yaw, 6.5, .020, 40 + k, .06, seg=30, rows=16)
        with p.at(T(x, y, z) @ R(0, 0, yaw)):
            a, b, c = s[0] / 2, s[1] / 2, s[2] / 2
            for d in (-.30, .30):
                q = 1.012
                rope(p, [(a * 2 * d, -b * q, -c * .80), (a * 2 * d, -b * q, c * .82), (a * 2 * d, -b * .84, c * q), (a * 2 * d, b * .84, c * q), (a * 2 * d, b * q, c * .82), (a * 2 * d, b * q, -c * .80)], .0070)
            rope(p, [(-a * q, .02, -c * .80), (-a * q, .02, c * .82), (-a * .86, .02, c * q), (a * .86, .02, c * q), (a * q, .02, c * .82), (a * q, .02, -c * .80)], .0070)
            blob(p, (0, .02, c + .010), (.050, .045, .035), ROPE, 30, 2, .006, k, seg=10, rows=6)
        k += 1


@piece("Cargo_Timber")
def cargo_timber(p):
    rng = p.rng
    for x in (-.42, .40):
        p.box((x, 0, .035), (.080, 1.04, .070), HEWN, .008)
    z = .070
    for row in range(6):
        y = -.51
        h = rng.uniform(.050, .062)
        while y < .46:
            w = min(rng.uniform(.14, .24), .52 - y)
            p.box((rng.uniform(-.035, .035), y + w / 2, z + h / 2), (LOAD - rng.uniform(.02, .12), w - .007, h - .004), (DECK, HEWN, DECK)[rng.randrange(3)], .004, rot=(rng.uniform(-.7, .7), 0, rng.uniform(-.6, .6)))
            y += w
        z += h
    for i in range(5):                                                # poles on top
        y = -.30 + .15 * i
        rs = []
        a = rng.uniform(.045, .060)
        for j in range(9):
            x = -.58 + 1.16 * j / 8
            c = Vector((x, y + .012 * math.sin(3 * x + i), z + a + .003 * math.sin(5 * x + 2 * i)))
            k = a * (1 + .09 * bump((x, i, 0), 4)) * (1 - .10 * j / 8)
            rs.append([(c.x, c.y + k * math.cos(t), c.z + k * math.sin(t)) for t in (2 * math.pi * q / 14 for q in range(14))])
        p.rings(rs, HEWN, grain=(1, 0, 0))
    lash(p, (-.31, .33), .011)


@piece("Cargo_Metal")
def cargo_metal(p):
    """Cast bars crosswise on bearers, a few rods and a coil of wire on top: heavy, so it lies low."""
    rng = p.rng
    for y in (-.36, .36):
        p.box((0, y, .035), (LOAD - .04, .085, .070), HEWN, .008)
    z = .070
    for row in range(4):
        n = 6 - (row % 2) - (row == 3)
        for i in range(n):
            L, W, H = .80, .150, .078
            x = (i - (n - 1) / 2) * (W + .030) + rng.uniform(-.006, .006)
            with p.at(T(x, rng.uniform(-.02, .02), z) @ R(0, 0, 90 + rng.uniform(-1.6, 1.6))):
                b, t = .012, .024
                rs = [[(sx * (L / 2 - q), sy * (W / 2 - q), h) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))] for q, h in ((.004, 0), (0, .006), (t - .004, H - .008), (t + .004, H))]
                p.rings(rs, STEEL if (i + row) % 4 else "RF_Copper", grain=(1, 0, 0))
                p.box((0, 0, H + .0004), (.16, .050, .002), IRON, .0005)            # the founder's stamp
        z += .080
    for i in range(7):
        y = -.10 + .034 * i
        p.cyl((-.57 + .02 * (i % 3), y, z + .014), (.56 - .015 * (i % 2), y + .01, z + .014), .0125, STEEL, 10)
    for i in range(8):
        ring(p, (.18 + .004 * math.sin(i), -.29 + .002 * i, z + .012 + .014 * i), (0, 0, 1), .150 + .006 * math.sin(2.1 * i), .0075, "RF_Copper", 30, 6)
    lash(p, (-.34, .34), .010)


# ---- On an animal ---------------------------------------------------------------------------------------------------------

# What a horse wears is laid on the outline of the horse the game draws, the furthest its coat reaches while it stands, walks and
# trots (horse_fit.py measures it and tests the finished pieces). The origin of a piece is on top of the back, BACK up.
with open(os.path.join(HERE, "horse_outline.json")) as _f:
    HORSE = json.load(_f)
BACK = 1.475
HALF = .28                          # half the horse's width; other animals' pieces are drawn wider by this (ConvoyRules.json backs)
SADDLE = -.12                       # where the girth can run without meeting the forelegs


def between(xs, vs, x):
    x = max(xs[0], min(xs[-1], x))
    i = max(0, min(len(xs) - 2, sum(1 for q in xs if q <= x) - 1))
    t = (x - xs[i]) / (xs[i + 1] - xs[i])
    return vs[i] * (1 - t) + vs[i + 1] * t


def reach(x, deg, w=0.0):
    """How far the horse reaches from the middle of its body, the most of it under a band w wide."""
    def at(q):
        return between(HORSE["x"], [between(HORSE["round"], row, abs(deg)) for row in HORSE["reach"]], q)
    return max(at(x + d * w) for d in (-.5, 0, .5))


def hug(x, deg, off, w=0.0):
    """A point `off` outside the horse: deg 0 on the back, 90 its left side, 180 under the belly."""
    r, a = reach(x, deg, w) + off, math.radians(deg)
    return (x, r * math.sin(a), HORSE["middle"] - BACK + r * math.cos(a))


def girth(p, x, w, start, off=.008, mat=HIDE):
    """A strap from the pad at `start` degrees down both sides and under the belly, a buckle at each side."""
    ring_ = [hug(x, d if d <= 180 else 360 - d, off, w) for d in range(start, 361 - start, 6)]
    strap(p, [(q[0], q[1] if i * 2 < len(ring_) else -q[1], q[2]) for i, q in enumerate(ring_)], w, .006, mat, (1, 0, 0))
    for s in (-1, 1):
        q = hug(x, 84, off + .008, w)
        buckle(p, (q[0], s * q[1], q[2]), 90 * s, 0, 1.2)


@piece("PackLoad")
def pack_load(p):
    """For a horse's back: a felt pad that follows it, a wooden tree, two big bags, a roll and a rolled canvas across the top."""
    mid = -.20                                                        # behind the withers, over the ribs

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
    felt(.006, .66, 74, .020, CLOTH)
    felt(.028, .58, 66, .012, SACK)
    seat = reach(mid, 0, .5) + HORSE["middle"] - BACK                  # the highest of the back under the load
    for x in (mid - .20, mid + .20):                                  # the tree: crossed bows
        for s in (-1, 1):
            q0, q1 = Vector((x, s * .205, seat - .020)), Vector((x + .012 * s, -s * .055, seat + .150))
            m = (q0 + q1) / 2
            d = q1 - q0
            p.box(tuple(m), (.055, .030, d.length), HEWN, .008, rot=(math.degrees(math.atan2(-d.y, d.z)), 0, 0))
        p.bolt((x + .03, 0, seat + .110), (1, 0, 0), .010, STEEL)
    for s in (-1, 1):                                                 # its side boards lie on the pad
        a, b = Vector(hug(mid, 24, .056, .60)), Vector(hug(mid, 46, .056, .60))
        m, d = (a + b) / 2, b - a
        p.box((mid, s * m.y, m.z), (.56, d.length, .024), HEWN, .008, rot=(s * math.degrees(math.atan2(d.z, d.y)), 0, 0))
    wide = max(hug(x / 20 + mid, d, .046, .05)[1] for x in range(-7, 8) for d in range(60, 131, 10))
    out = wide + .135                                                 # the middle of a bag
    for s in (-1, 1):                                                 # a bag on each side, its flap strapped down
        c = (mid, s * out, seat - .270)
        blob(p, c, (.66, .25, .50), CLOTH if s > 0 else SACK, 0, 4.2, .018, 60 + s, .08, seg=30, rows=16)

        def over(deg, off, s=s, c=c):                                 # round the bag from its top to its outer side
            a = math.radians(deg)
            q = [math.copysign(abs(t) ** (2 / 4.2), t) for t in (math.cos(a), math.sin(a))]
            return s * (abs(c[1]) + (.125 + off) * q[0]), c[2] + (.25 + off) * q[1]
        cloth(p, lambda u, v: (mid + .70 * (u - .5) * (1 - .05 * v), *over(128 - 122 * v, .026 + .004 * bump((u, v, s), 6))), 20, 26, CLOTH)
        for x in (mid - .18, mid + .19):
            strap(p, [(x, s * .19, seat + .045)] + [(x, *over(d, .034)) for d in range(120, -46, -11)], .030, .005, HIDE, (1, 0, 0))
            buckle(p, (x, s * (out + .125 + .044), c[2] - .03), 90 * s, 0, 1.3)
        rope(p, [(mid - .32, s * (out - .06), seat - .02), (mid - .335, s * (out + .05), seat - .20), (mid - .31, s * (out + .05), seat - .44)], .008)
    blob(p, (mid, 0, seat + .150), (.36, .74, .19), SACK, 0, 3.4, .018, 71, .10)                  # the roll across the top
    rx, rz = mid + .250, seat + .165
    p.cyl((rx, -.36, rz), (rx, .36, rz + .005), .088, CLOTH, 22, ch=.020)
    for y in (-.36, .36):
        for k in range(4):
            ring(p, (rx, y * 1.003, rz + .0025), (0, 1, 0), .018 + .019 * k, .0055, CLOTH, 20, 5)
    for y in (-.22, .20):
        strap(p, [(rx + .092 * math.cos(a), y, rz + .0025 + .092 * math.sin(a)) for a in [math.radians(q) for q in range(-50, 231, 20)]], .026, .005, HIDE, (0, 1, 0))
    lash(p, (mid - .10, mid + .10), .008, seat - .03)
    # hung on: a pan behind one bag, a water skin before the other
    p.lathe([(.001, 0), (.095, .004), (.112, .040), (.116, .040), (.100, .000), (.001, -.004)], IRON, 24, m=T(mid - .375, -out, seat - .19) @ R(0, -90, 12))
    p.tube([(mid - .385, -out, seat - .085), (mid - .36, -out, seat + .03)], .009, IRON, 8, bend=False)
    blob(p, (mid + .40, out + .02, seat - .20), (.13, .12, .30), HIDE, 0, 2.6, .012, 81)
    p.cyl((mid + .40, out + .02, seat - .055), (mid + .40, out + .02, seat - .020), .018, HEWN, 10)
    strap(p, [(mid + .40, out + .02, seat - .030), (mid + .33, out - .02, seat + .010), (mid + .24, out - .06, seat + .010)], .022, .005, HIDE, (0, 1, 0))
    for x in (SADDLE - .02, mid - .19):
        girth(p, x, .055, 60)


@piece("Harness")
def harness(p):
    """Round a horse between the shafts, its origin on the back like a pack's: a pad and its band down to the shafts at each side,
    a girth, and the breast band it pulls by, held up over the withers, with a trace to each shaft."""
    at = 1.0 - BACK                                                   # the shafts, below the back
    x, side = SADDLE, PIN + .072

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
    z = 1.08
    pts = []
    for a in range(-90, 91, 5):
        r = between(HORSE["chest_z"], [between(HORSE["chest"], row, abs(a)) for row in HORSE["chest_reach"]], z)
        pts.append((HORSE["chest_x"] + r * math.cos(math.radians(a)), r * math.sin(math.radians(a))))
    edge = max(q[1] for q in pts)
    pts = [(HORSE["chest_x"] - .02, -edge)] + pts + [(HORSE["chest_x"] - .02, edge)]

    def pulled(off):
        """Round everything from the left ring to the right one, `off` outside it, bent and not kinked."""
        far = [(max(q[0] * math.cos(a) + q[1] * math.sin(a) for q in pts) + off, a) for a in (math.radians(d) for d in range(-90, 91, 3))]
        out = []
        for (d0, a0), (d1, a1) in zip(far, far[1:]):                  # where two neighbouring tangents cross
            k = math.sin(a1 - a0)
            out.append(((d0 * math.sin(a1) - d1 * math.sin(a0)) / k, (d1 * math.cos(a0) - d0 * math.cos(a1)) / k))
        way = [(HORSE["chest_x"] - .02, -edge - off)]
        for q in out + [(HORSE["chest_x"] - .02, edge + off)]:
            if math.dist(q, way[-1]) > .012:
                way.append(q)
        return [(x, y, z - BACK) for x, y in way]
    for off, w, t in ((.014, .075, .012), (.023, .042, .006)):
        strap(p, pulled(off), w, t, HIDE, (0, 0, 1))
    for s in (-1, 1):
        g = (HORSE["chest_x"], s * (edge + .018), z - BACK)
        ring(p, (g[0] - .02, g[1], g[2]), (0, 1, 0), .030, .006, "BO_Brass", 18, 7)
        strap(p, [(g[0] - .040, g[1], g[2]), (.05, s * (edge + .030), z - BACK - .015), (x, s * (side + .012), at + .045), (-.45, s * (side + .014), at + .010), (-1.02, s * (side + .030), at - .045)], .036, .007, HIDE, (0, 0, 1))  # the trace, to its hook on the shaft
        buckle(p, (.05, s * (edge + .040), z - BACK - .012), 90 * s, 0, 1.2)
        up = [hug(.20, d, .010, .04) for d in range(0, 80, 6)]         # over the withers, to hold the band up
        strap(p, [(q[0], s * q[1], q[2]) for q in up] + [(g[0] - .01, g[1], g[2] + .030)], .034, .006, HIDE, (1, 0, 0))


# ---- Behind a truck --------------------------------------------------------------------------------------------------------

TOW_FLOOR = .72                     # the top of its boards
TOW_WHEEL = .355
TOW_TRACK = .86                     # from the middle to the middle of a wheel
TOW_EYE = (2.42, .50)               # the eye of its drawbar: ahead of the axle, up


def road_wheel(p, name, c, r):
    """A steel road wheel with a treaded tyre; it turns about Y."""
    side = 1 if c[1] > 0 else -1
    p.part(name, c)
    with p.at(T(*c) @ R(-90 * side, 0, 0)):                           # its axis is z, outwards is +z
        w = .100
        p.lathe([(.205, -w * .80), (.222, -w), (.262, -w * 1.06), (r - .040, -w * .98), (r - .014, -w * .80), (r - .010, -w * .5), (r - .009, 0), (r - .010, w * .5),
                 (r - .014, w * .80), (r - .040, w * .98), (.262, w * 1.06), (.222, w), (.205, w * .80)], "RF_Rubber", 52, cap=(False, False))
        for q in (.250, .285):                                        # beads moulded into the wall
            ring(p, (0, 0, w * 1.035), (0, 0, 1), q, .0035, "RF_Rubber", 52, 5)
        n = 26
        for i in range(n):                                            # the tread: two rows of shoulder blocks, a broken rib between
            a = 360 * i / n
            for t in (-1, 1):
                with p.at(R(0, 0, a + (t > 0) * 180 / n)):
                    p.box((r - .008, 0, t * w * .60), (.018, .056, w * .62), "WG_Tyre", .004, rot=(t * 14, 0, 0))
                    p.box((r - .024, 0, t * w * .96), (.024, .044, .014), "RF_Rubber", .003)
            with p.at(R(0, 0, a + 90 / n)):
                p.box((r - .007, 0, 0), (.016, .066, w * .30), "RF_Rubber", .003, rot=(-18, 0, 0))
        p.lathe([(.206, -w * .78), (.214, -w * .60), (.190, -w * .42), (.184, w * .30), (.198, w * .56), (.214, w * .66), (.222, w * .84), (.214, w * .88), (.200, w * .74),
                 (.186, w * .48), (.166, w * .30), (.128, w * .40), (.098, w * .62), (.060, w * .60), (.060, w * .44), (.090, w * .44), (.120, w * .22), (.160, w * .10), (.178, -w * .42),
                 (.200, -w * .74)], "WG_PaintLow", 40, cap=(False, False))
        for i in range(8):                                            # vents, dark where one looks through
            a = 2 * math.pi * (i + .5) / 8
            p.cyl((.148 * math.cos(a), .148 * math.sin(a), w * .315), (.148 * math.cos(a), .148 * math.sin(a), w * .372), .014, "RF_Dark", 12, ch=.002)
        for i in range(5):
            a = 2 * math.pi * i / 5
            p.cyl((.078 * math.cos(a), .078 * math.sin(a), w * .56), (.078 * math.cos(a), .078 * math.sin(a), w * .72), .0135, STEEL, 6, ch=.002)
        p.lathe([(.058, w * .30), (.058, w * .74), (.050, w * .86), (.030, w * .92), (.001, w * .93)], IRON, 20)
        p.lathe([(.120, -w * 1.02), (.150, -w * .98), (.150, -w * .30), (.060, -w * .30)], IRON, 30)                # the drum behind it
        p.cyl((.205 * .93, .03, w * .80), (.205 * .93, .03, w * 1.16), .0055, "RF_Rubber", 8, ch=.001)               # the valve
    p.body()


@piece("TruckTrailer")
def truck_trailer(p):
    """What a truck tows its goods on: one axle, its middle on the ground under it, a pressed steel bed between channel rails for two
    loads, a drawbar to an eye at TOW_EYE."""
    rng = p.rng
    L, W, Z = 2.86, 1.30, TOW_FLOOR
    half = W / 2
    paint, low = "WG_Paint", "WG_PaintLow"
    def ribs(a, b, n):                                                # pressed outwards, their flanks sloping, a hint of a dent between
        out = [(a, 0.0)]
        for i in range(n):
            c, dent = a + (b - a) * (i + .5) / n, rng.uniform(-.004, .002)
            out += [(c + d, h) for d, h in ((-.058, 0.0), (-.040, .015), (-.034, .017), (.034, .017), (.040, .015), (.058, 0.0))]
            if i < n - 1:
                out.append((c + (b - a) / n / 2, dent))
        return out + [(b, 0.0)]
    for s in (-1, 1):                                                 # two channel rails under it, running on into the drawbar
        p.box((-.02, s * .42, Z - .115), (L - .04, .010, .110), IRON, .002)
        for z in (Z - .064, Z - .166):
            p.box((-.02, s * .395, z), (L - .04, .058, .009), IRON, .002)
        a, b = Vector((L / 2 - .30, s * .40, Z - .150)), Vector((2.16, s * .052, TOW_EYE[1]))
        p.box(tuple((a + b) / 2), ((b - a).length, .050, .090), IRON, .008, rot=(0, math.degrees(math.atan2(a.z - b.z, b.x - a.x)), math.degrees(math.atan2(b.y - a.y, b.x - a.x))))
        for x in (-1.2, -.5, .35, 1.1):
            p.bolt((x, s * .426, Z - .115), (0, s, 0), .010, STEEL)
    for x in (-1.36, -.92, -.46, .02, .48, .94, 1.36):
        p.box((x, 0, Z - .075), (.050, W - .02, .062), IRON, .004)
    # the drawbar's head: plate, hitch eye, chains, a prop wheel swung up, the lamps' cable
    ex, ez = TOW_EYE
    p.box((2.10, 0, ez + .050), (.26, .17, .012), IRON, .004)
    p.box((2.10, 0, ez - .050), (.26, .17, .012), IRON, .004)
    p.cyl((2.12, 0, ez), (ex - .070, 0, ez), .032, STEEL, 18)
    p.lathe([(.048, -.030), (.052, -.034), (.060, -.022), (.060, .022), (.052, .034), (.048, .030)], IRON, 18, m=T(2.225, 0, ez) @ R(0, 90, 0))
    ring(p, (ex - .030, 0, ez), (0, 0, 1), .042, .016, STEEL, 26, 10)
    for q in ((2.03, -.055), (2.03, .055), (2.17, -.055), (2.17, .055)):
        p.bolt((q[0], q[1], ez + .056), (0, 0, 1), .012, STEEL)
    for s in (-1, 1):                                                 # chains, hanging to the hook
        for i in range(18):
            t = i / 17
            c = (2.00 + (ex - .02 - 2.00) * t, s * (.100 - .060 * t), ez - .045 - .150 * math.sin(math.pi * t) + .030 * t)
            ring(p, c, (0, 1, 0) if i % 2 else (.3, .25, 1), .0165, .0040, STEEL, 12, 6)
    p.cyl((1.86, .200, .36), (1.86, .200, .86), .026, STEEL, 18)
    p.cyl((1.86, .200, .52), (1.86, .200, .70), .034, IRON, 18)
    p.box((1.86, .165, .61), (.090, .050, .13), IRON, .006)
    p.cyl((1.86, .200, .86), (1.86, .200, .885), .034, IRON, 14)
    p.tube([(1.86, .200, .88), (1.86, .275, .885), (1.86, .280, .935)], .008, STEEL, 8, bend=.012)
    for s in (-1, 1):
        p.box((1.86, .200 + s * .030, .335), (.050, .006, .13), IRON, .002)
    p.lathe([(.020, -.022), (.078, -.022), (.086, -.012), (.086, .012), (.078, .022), (.020, .022)], "RF_Rubber", 26, m=T(1.86, .200, .290) @ R(90, 0, 0))
    p.tube([(2.30, .02, ez + .055), (2.05, .09, ez + .085), (1.70, .16, ez + .07), (1.36, .30, Z - .10)], .009, "RF_Rubber", 8)
    # the axle on its springs
    p.box((0, 0, TOW_WHEEL), (.062, 2 * (TOW_TRACK - .115), .062), IRON, .006)
    for s in (-1, 1):
        for k in range(4):
            l_ = .86 - .17 * k
            strap(p, [(l_ * (i / 8 - .5), s * .52, TOW_WHEEL + .046 + .011 * k + .070 * ((2 * i / 8 - 1) ** 2) * (l_ / .86) ** 2) for i in range(9)], .058, .009, STEEL, (0, 1, 0))
        p.box((0, s * .52, TOW_WHEEL + .052), (.100, .082, .064), IRON, .005)
        for d in (-1, 1):
            p.tube([(d * .040, s * .490, TOW_WHEEL - .042), (d * .040, s * .490, TOW_WHEEL + .102)], .007, STEEL, 8, bend=False)
            p.tube([(d * .040, s * .550, TOW_WHEEL - .042), (d * .040, s * .550, TOW_WHEEL + .102)], .007, STEEL, 8, bend=False)
            p.box((d * .445, s * .52, Z - .145), (.050, .072, .120), IRON, .006)                                    # the shackles' hangers
            p.cyl((d * .432, s * .474, TOW_WHEEL + .118), (d * .432, s * .566, TOW_WHEEL + .118), .016, STEEL, 12)
        p.box((0, s * .52, TOW_WHEEL - .042), (.110, .084, .012), IRON, .003)
        p.cyl((0, s * .70, TOW_WHEEL), (0, s * (TOW_TRACK - .070), TOW_WHEEL), .036, STEEL, 16)
    # the floor: boards lengthwise in the steel, worn paler where loads are dragged over it
    y = -half + .012
    while y < half - .03:
        w = min(rng.uniform(.125, .165), half - .012 - y)
        p.box((0, y + w / 2, Z - .017 + rng.uniform(-.002, .002)), (L - .05, w - .006, .034), DECK, .003, rot=(rng.uniform(-.2, .2), 0, 0))
        for x in (-1.36, -.46, .48, 1.36):
            p.lathe([(.0075, 0), (.0060, .002)], IRON, 8, m=T(x, y + w / 2, Z + .0004))
        y += w
    # sides of pressed sheet with ribs, a rolled rim, stakes welded on, rings to lash to
    H = .36
    for s in (-1, 1):
        prof = [(x, s * (half + .012 + d)) for x, d in ribs(-L / 2, L / 2, 8)]
        rs = [[(x, q, z) for x, q in prof] + [(x, q - s * .004, z) for x, q in prof[::-1]] for z in (Z - .040, Z + H * .34, Z + H * .70, Z + H)]
        p.rings(rs, paint)
        p.cyl((-L / 2, s * (half + .012), Z + H + .010), (L / 2, s * (half + .012), Z + H + .010), .021, paint, 14)
        p.box((0, s * (half + .018), Z - .052), (L + .01, .046, .046), low, .006)
        for x in (-1.40, -.70, 0, .70, 1.40):
            p.box((x, s * (half + .044), Z + H / 2 - .02), (.050, .032, H + .03), paint, .005)
            p.bolt((x, s * (half + .060), Z - .035), (0, s, 0), .010, STEEL)
            p.bolt((x, s * (half + .060), Z + .10), (0, s, 0), .010, STEEL)
        for x in (-1.05, -.35, .35, 1.05):
            p.box((x, s * (half + .048), Z + .055), (.070, .010, .050), IRON, .003)
            ring(p, (x, s * (half + .062), Z + .030), (.2, s, .3), .028, .0055, STEEL, 16, 7)
        # the mudguard: a rolled strip on two stays, its edge turned
        R0 = TOW_WHEEL + .085
        arc = [math.radians(q) for q in range(8, 173, 11)]
        rs = []
        for a in arc:
            c, d = math.cos(a), math.sin(a)
            ys = (TOW_TRACK - .135, TOW_TRACK + .115, TOW_TRACK + .128, TOW_TRACK + .128)
            zs = (0, 0, -.006, -.030)
            up = [(c * (R0 + q), s * v, TOW_WHEEL + d * (R0 + q) * .97) for v, q in zip(ys, zs)]
            dn = [(c * (R0 + q - .004), s * (v - .004), TOW_WHEEL + d * (R0 + q - .004) * .97) for v, q in zip(ys, zs)]
            rs.append(up + dn[::-1])
        p.rings(rs, low)
        for a in (28, 152):
            c, d = math.cos(math.radians(a)), math.sin(math.radians(a))
            p.tube([(c * (R0 - .012), s * (TOW_TRACK + .06), TOW_WHEEL + d * (R0 - .012) * .97), (c * (R0 - .012), s * (half + .035), TOW_WHEEL + d * (R0 - .012) * .97)], .009, IRON, 8, bend=False)
        p.box((-(R0 + .012), s * TOW_TRACK, .33), (.008, .235, .24), "RF_Rubber", .002, rot=(0, 5, 0))                 # its flap
        # lamps in cages at the tail, a reflector ahead
        x = -L / 2 - .035
        p.box((x, s * (half - .10), Z - .085), (.050, .230, .095), IRON, .008)
        for d in (-.055, .055):
            p.cyl((x - .024, s * (half - .10) + d, Z - .085), (x - .036, s * (half - .10) + d, Z - .085), .036, "BO_LampRed", 20, ch=.004)
        for z in (-.112, -.058):
            p.tube([(x - .020, s * (half - .215), Z + z), (x - .058, s * (half - .20), Z + z), (x - .058, s * (half), Z + z), (x - .020, s * (half + .015), Z + z)], .0045, STEEL, 6, bend=.010)
    # the ends: a fixed headboard, a tail gate on hinges with latches and its two chains
    for e in (-1, 1):
        x = e * (L / 2 + .010)
        prof = [(x + e * d, y) for y, d in ribs(-half, half, 4)]
        p.rings([[(q, y, z) for q, y in prof] + [(q - e * .004, y, z) for q, y in prof[::-1]] for z in (Z - .035, Z + H * .5, Z + H + (.16 if e > 0 else 0))], paint)
        top = Z + H + (.17 if e > 0 else .010)
        p.cyl((x, -half - .012, top), (x, half + .012, top), .021, paint, 14)
        p.box((x, 0, Z - .055), (.050, W + .06, .050), low, .006)
        for s in (-1, 1):
            p.box((x - e * .004, s * (half + .010), (Z + top) / 2 - .02), (.050, .046, top - Z + .05), paint, .006)
    x = -(L / 2 + .030)
    for y in (-.45, 0, .45):
        p.cyl((x - .006, y - .050, Z - .024), (x - .006, y + .050, Z - .024), .015, STEEL, 12)
        p.box((x - .006, y, Z + .050), (.010, .060, .130), IRON, .003)
        for z in (.03, .09):
            p.bolt((x - .012, y, Z + z), (-1, 0, 0), .009, STEEL)
    for s in (-1, 1):
        p.box((x - .012, s * (half - .02), Z + H - .060), (.022, .130, .034), STEEL, .005, rot=(s * 6, 0, 0))
        p.cyl((x - .024, s * (half - .075), Z + H - .068), (x - .050, s * (half - .075), Z + H - .068), .010, IRON, 10)
        for i in range(16):
            t = i / 15
            ring(p, (x + .010 + .26 * t, s * (half + .046), Z + H * .30 + (H * .66) * t - .05 * math.sin(math.pi * t)), (0, 1, 0) if i % 2 else (.6, .2, -.6), .0150, .0036, STEEL, 12, 6)
    p.box((x - .010, 0, Z + .20), (.006, .40, .100), "BO_Oxide", .003)                                                 # a bare plate, primed
    for y in (-.17, .17):
        p.bolt((x - .013, y, Z + .20), (-1, 0, 0), .007, STEEL)
    for name, s in (("WheelL", 1), ("WheelR", -1)):
        road_wheel(p, name, (0, s * TOW_TRACK, TOW_WHEEL), TOW_WHEEL)


# ---- The goods train ------------------------------------------------------------------------------------------------------

@piece("GoodsCar")
def goods_car(p):
    """An open goods car between the railway's carriages (24 m from coupling to coupling, z = 0 the top of the rails): a timber
    floor 1.20 up on a riveted steel frame with truss rods, sides that fold down between stakes, two bogies, a brakeman's wheel."""
    rng = p.rng
    L, W, Z = 23.0, 2.80, 1.20
    top = Z - .055
    for s in (-1, 1):                                                 # side sills: channels, riveted
        p.box((0, s * (W / 2 - .02), top - .15), (L, .018, .30), "BO_Oxide", .003)
        for z in (top - .008, top - .292):
            p.box((0, s * (W / 2 + .035), z), (L, .12, .016), "BO_Oxide", .003)
        for i in range(76):
            x = -L / 2 + .16 + i * (L - .32) / 75
            for z in (top - .045, top - .255):
                p.lathe([(.013, 0), (.011, .006), (.005, .010)], "BO_Oxide", 7, m=T(x, s * (W / 2 - .011), z) @ R(-90 * s, 0, 0))
        p.box((0, s * .36, top - .19), (L - .3, .10, .36), IRON, .006)
        for x in [-9.4 + 2.35 * k for k in range(9)]:                 # stiffeners
            p.box((x, s * (W / 2 + .035), top - .15), (.014, .10, .27), "BO_Oxide", .003)
        P = [(-6.0, s * .92, top - .16), (-2.1, s * .92, top - .66), (2.1, s * .92, top - .66), (6.0, s * .92, top - .16)]
        p.tube(P, .022, STEEL, 9, bend=.05)
        p.cyl((-.14, s * .92, top - .66), (.14, s * .92, top - .66), .040, IRON, 6)
        for x in (-2.1, 2.1):
            p.box((x, s * .92, top - .40), (.10, .09, .50), IRON, .008)
    for i in range(20):
        p.box((-L / 2 + .3 + i * (L - .6) / 19, 0, top - .10), (.09, W - .06, .18), IRON, .005)
    x = -L / 2 + .02                                                  # the floor, plank by plank
    while x < L / 2 - .03:
        w = min(rng.uniform(.17, .25), L / 2 - .02 - x)
        dz = rng.uniform(-.004, .004)
        p.box((x + w / 2, rng.uniform(-.006, .006), Z - .028 + dz), (w - .007, W + .02, .055), DECK if rng.random() < .7 else HEWN, .004, rot=(0, rng.uniform(-.2, .2), rng.uniform(-.15, .15)))
        for y in (-1.31, -.36, .36, 1.31):
            p.lathe([(.011, 0), (.008, .004)], IRON, 7, m=T(x + w * .5, y, Z + dz - .0006))
        x += w
    n = 6                                                             # sides in six leaves, hinged at the floor
    for s in (-1, 1):
        for k in range(n):
            x0, x1 = -L / 2 + k * L / n + .07, -L / 2 + (k + 1) * L / n - .07
            z = Z + .010
            for q in range(3):
                h = (.165, .160, .150)[q]
                p.box(((x0 + x1) / 2, s * (W / 2 - .012), z + h / 2), (x1 - x0, .036, h - .007), ("BO_Ochre", DECK, "BO_Ochre")[q] if (k * 5 + q + (s > 0)) % 7 else HEWN, .004, rot=(rng.uniform(-.4, .4), 0, 0))
                z += h
            for t in (.10, .5, .90):
                xh = x0 + (x1 - x0) * t
                p.box((xh, s * (W / 2 + .012), Z + .22), (.075, .010, .50), IRON, .003)
                p.cyl((xh - .055, s * (W / 2 + .030), Z - .010), (xh + .055, s * (W / 2 + .030), Z - .010), .017, STEEL, 10)
                for z_ in (.06, .16, .27, .38, .45):
                    p.bolt((xh, s * (W / 2 + .017), Z + z_), (0, s, 0), .013, STEEL)
            for xs, d in ((x0, 1), (x1, -1)):                         # the latches
                p.box((xs + d * .06, s * (W / 2 + .028), Z + .36), (.15, .014, .040), STEEL, .004, rot=(0, d * 7, 0))
        for k in range(n + 1):                                        # stakes in their pockets
            x = max(-L / 2 + .06, min(L / 2 - .06, -L / 2 + k * L / n))
            p.box((x, s * (W / 2 + .035), Z + .20), (.095, .075, .98), HEWN, .009, rot=(0, 0, 0))
            for z in (top - .06, top - .24):
                p.box((x, s * (W / 2 + .080), z), (.15, .012, .055), IRON, .003)
                for d in (-1, 1):
                    p.bolt((x + d * .060, s * (W / 2 + .086), z), (0, s, 0), .010, STEEL)
            ring(p, (x + .13, s * (W / 2 + .105), top - .14), (1, 0, .2), .040, .009, STEEL, 16, 7)
    for e in (-1, 1):                                                 # ends: fixed, higher, with the coupling and the pipes
        z = Z + .010
        for q in range(4):
            p.box((e * (L / 2 - .035), 0, z + .085), (.045, W - .05, .165), ("BO_Ochre", DECK, "BO_Ochre", HEWN)[q], .005)
            z += .172
        for y in (-1.05, -.35, .35, 1.05):
            p.box((e * (L / 2 + .012), y, Z + .20), (.050, .095, 1.0), "BO_Oxide", .006)
            for z_ in (.09, .26, .43, .60):
                p.bolt((e * (L / 2 + .037), y, Z + z_), (e, 0, 0), .012, STEEL)
        p.box((e * (L / 2 + .02), 0, top - .15), (.05, W + .06, .30), "BO_Oxide", .006)
        p.box((e * (L / 2 + .20), 0, .86), (.42, .19, .20), IRON, .02)
        p.box((e * (L / 2 + .44), .045 * e, .86), (.12, .23, .27), STEEL, .025)
        p.box((e * (L / 2 + .44), -.135 * e, .86), (.17, .075, .25), STEEL, .020, rot=(0, 0, 14))
        p.tube([(e * (L / 2 + .04), .46, top - .20), (e * (L / 2 + .16), .46, top - .22), (e * (L / 2 + .30), .44, top - .52), (e * (L / 2 + .46), .40, top - .56)], .024, "RF_Rubber", 10)
        p.cyl((e * (L / 2 + .02), .46, top - .20), (e * (L / 2 + .09), .46, top - .20), .034, "BO_Brass", 10)
        for y in (-1.22, 1.22):                                       # steps up at the corners
            for z in (.50, .82):
                p.box((e * (L / 2 - .20), y * 1.17, z), (.32, .10, .016), IRON, .003)
            for d in (-.15, .15):
                p.box((e * (L / 2 - .20) + d, y * 1.17, .80), (.016, .045, .62), IRON, .003)
        for y in (-.90, .90):                                         # tail lamps, dark until lit
            p.cyl((e * (L / 2 + .045), y, top - .13), (e * (L / 2 + .105), y, top - .13), .062, IRON, 18)
            p.cyl((e * (L / 2 + .105), y, top - .13), (e * (L / 2 + .116), y, top - .13), .050, "BO_LampRed", 18, ch=.004)
    for a in range(24):                                               # the brake wheel at one end
        t0, t1 = 2 * math.pi * a / 24, 2 * math.pi * (a + 1) / 24
        p.tube([(L / 2 + .13, .72 + .20 * math.cos(t), Z + .98 + .20 * math.sin(t)) for t in (t0, t1)], .014, STEEL, 7, bend=False)
    for a in range(5):
        t = 2 * math.pi * a / 5
        p.tube([(L / 2 + .11, .72, Z + .98), (L / 2 + .13, .72 + .19 * math.cos(t), Z + .98 + .19 * math.sin(t))], .010, STEEL, 6, bend=False)
    p.cyl((L / 2 + .06, .72, Z + .98), (L / 2 + .14, .72, Z + .98), .032, STEEL, 12)
    p.tube([(L / 2 + .085, .72, Z + .98), (L / 2 + .085, .72, top - .30)], .015, STEEL, 8, bend=False)
    p.cyl((-1.1, -.52, top - .46), (.35, -.52, top - .46), .19, IRON, 26)                      # the air tank and brake cylinder
    for x in (-.80, .05):
        p.lathe([(.192, -.03), (.197, -.027), (.197, .027), (.192, .03)], STEEL, 26, m=T(x, -.52, top - .46) @ R(0, 90, 0), cap=(False, False))
    p.cyl((.75, .30, top - .42), (1.25, .30, top - .42), .13, "BO_Oxide", 22)
    p.tube([(1.25, .30, top - .42), (3.6, .22, top - .46), (6.6, .10, .62)], .014, STEEL, 7, bend=.05)
    p.tube([(-L / 2 + .1, .46, top - .20), (-3, .46, top - .22), (-2.6, .60, top - .30), (3, .60, top - .30), (3.4, .46, top - .22), (L / 2 - .1, .46, top - .20)], .021, "RF_Galv", 9, bend=.05)
    for c in (-8.1, 8.1):
        bogie(p, c)


def bogie(p, c):
    """Two axles in cast side frames, with their springs, axle boxes and brake blocks."""
    r = .43
    p.box((c, 0, .72), (.42, 2.10, .24), IRON, .03)
    p.cyl((c, 0, .82), (c, 0, .94), .19, STEEL, 24)
    for s in (-1, 1):
        y = s * 1.02
        P = [(c - 1.18, .50), (c - .95, .66), (c - .42, .72), (c - .32, .90), (c + .32, .90), (c + .42, .72), (c + .95, .66), (c + 1.18, .50), (c + 1.10, .36), (c + .74, .42), (c + .42, .25), (c - .42, .25), (c - .74, .42), (c - 1.10, .36)]
        p.prism([(x - c, z) for x, z in P[::-1]], .115, "RF_Dark", m=T(c, y, 0), ch=.018)
        for d in (-.16, 0, .16):                                      # coil springs in the window
            pts = [(c + d + .062 * math.cos(a * .55), y + s * .085 + .040 * math.sin(a * .55), .34 + .0052 * a) for a in range(60)]
            p.tube(pts, .012, STEEL, 6, bend=False)
        p.box((c, y + s * .06, .30), (.52, .12, .045), STEEL, .008)
        p.box((c, y + s * .06, .675), (.52, .12, .045), STEEL, .008)
        for x in (c - .90, c + .90):
            p.box((x, y + s * .065, r), (.27, .13, .27), IRON, .03)
            p.box((x, y + s * .135, r + .015), (.20, .018, .20), STEEL, .006)
            for dx, dz in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                p.bolt((x + dx * .075, y + s * .144, r + .015 + dz * .075), (0, s, 0), .012, STEEL)
            y0 = s * .755
            prof = [(.055, -.065), (.095, -.060), (.10, -.02), (.33, .010), (.345, -.055), (r, -.062), (r + .001, .045), (r + .030, .055), (r + .030, .080), (.345, .082), (.33, .035), (.10, .040), (.095, .075), (.055, .080)]
            p.lathe(prof if s > 0 else [(q, -z) for q, z in prof[::-1]], STEEL, 48, m=T(x, y0, r) @ R(90, 0, 0), cap=(False, False))
            side = 1 if x < c else -1
            p.box((x + side * (r + .045), y0, r + .02), (.060, .085, .30), IRON, .012, rot=(0, side * 4, 0))
            p.tube([(x + side * (r + .06), y0, r + .14), (x + side * (r + .05), y0, .78)], .013, STEEL, 7, bend=False)
        p.bolt((c, y + s * .060, .80), (0, s, 0), .022, STEEL)
    for x in (c - .90, c + .90):
        p.cyl((x, -1.08, r), (x, 1.08, r), .068, STEEL, 18)
        side = 1 if x < c else -1
        p.box((x + side * (r + .09), 0, r + .02), (.055, 1.62, .085), IRON, .010)
