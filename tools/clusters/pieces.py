"""Remnant cluster kit (docs/design/mech-clusters.md): the 15 machines a cluster drops, built from a few shared parts.

One family: a burnt heat-shield foot on splayed legs, a faceted body of dark plates bolted over a black frame, hoses, cooling
gills, and a small red light where it watches. Whitish worn armour like the machines that come with them, and every large plate gets
its fittings by one rule (`dress`). No bare simple shapes: a standing blade is a `fin`, a rib is `lapped`, a turned body carries
`strakes` or plates, a glowing mouth has a `hearth` in it. Only the outline changes with the job. Front towards -Y, metres.
"""
import math
import os
import sys

from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "robotics"))
import rflib  # noqa: E402
from rflib import Piece, R, T  # noqa: E402

SHELL, IRON, STEEL, HOSE, BRONZE, CHAR = "RC_Shell", "RC_Iron", "RC_Steel", "RC_Hose", "RC_Bronze", "RC_Char"
COLD, PALE, EMBER, LENS, CINDER = "RC_Cold", "RC_Pale", "RC_Ember", "RC_Lens", "RC_Cinder"
rflib.MATS.update({SHELL: (3, 5, "stand"), SHELL + "Edge": (3, 5, "stand"), IRON: (1.5, 1.5, "box"), STEEL: (1, 1, "grain"), HOSE: (.5, .5, "box"),
                   BRONZE: (1, 1, "grain"), CHAR: (1, 1, "box"), COLD: (1, 1, "box"), PALE: (1, 1, "box"), EMBER: (1, 1, "box"), CINDER: (1, 1, "box"), LENS: (1, 1, "box")})
rflib.EDGE[SHELL] = SHELL + "Edge"
rflib.EDGE[IRON] = STEEL
rflib.GLOW.update({COLD: ((.95, .07, .03), 2.6), PALE: ((.62, .78, .95), 2.5), EMBER: ((1.0, .30, .07), 3.0), CINDER: ((.42, .035, .008), 1.0)})
rflib.FLAT.update({LENS: ((.006, .008, .012), .04)})
SPIN = {}  # piece -> {part: axis}
cos, sin, pi = math.cos, math.sin, math.pi


def ring(rx, ry, z, n, turn=0.0):
    a = math.radians(turn)
    return [Vector((rx * cos(2 * pi * k / n + a), ry * sin(2 * pi * k / n + a), z)) for k in range(n)]


def plate(p, q, thick, mat=SHELL, ch=.012, bolts=True, sunk=.05):
    """A plate on four corners (anticlockwise seen from outside), `thick` proud of them, chamfered, with worn edges."""
    q = [Vector(c) for c in q]
    n = (q[2] - q[0]).cross(q[3] - q[1])
    if n.length < 1e-9:
        return
    n.normalize()
    mid = sum(q, Vector()) / 4
    ch = min(ch, (q[1] - q[0]).length * .2, (q[3] - q[0]).length * .2, thick * .8)
    inn = []
    for i in range(4):
        a, b, c = q[i - 1], q[i], q[(i + 1) % 4]
        e1, e2 = (a - b).normalized(), (c - b).normalized()
        s = max(.35, e1.cross(e2).length)
        inn.append(b + (e1 + e2) * (ch / s))
    v = [c - n * sunk for c in q] + [c + n * (thick - ch) for c in q] + [c + n * thick for c in inn]
    f, m = [], []
    for i in range(4):
        j = (i + 1) % 4
        f += [(i, j, 4 + j, 4 + i), (4 + i, 4 + j, 8 + j, 8 + i)]
        m += [mat, rflib.EDGE.get(mat, mat)]
    f.append((8, 9, 10, 11))
    m.append(mat)
    p.add([tuple(c) for c in v], f, m)
    if bolts and (q[1] - q[0]).length > .2 and (q[3] - q[0]).length > .2:
        size = min(.016, .006 + .01 * (q[1] - q[0]).length)
        for c in q:
            d = mid - c
            p.bolt(c + d.normalized() * min(.09, d.length * .22) + n * thick, n, size, STEEL)
    if mat == SHELL and p.name not in PLAIN:
        dress(p, q, n, thick)
    return n


PLAIN = set()   # pieces without fittings (tests)


def dress(p, q, n, thick):
    """The detail rule: what a plate of this size carries. Every machine gets it from the same few fittings, so they read as one make."""
    u, v = q[1] - q[0], q[3] - q[0]
    w, h = min((q[1] - q[0]).length, (q[2] - q[3]).length), min((q[3] - q[0]).length, (q[2] - q[1]).length)
    small = min(w, h)
    if small < .13:
        return
    rng = p.rng
    top = [c + n * thick for c in q]
    k = max(.5, min(1.3, small / .45))
    # A black groove round the face, set in from the edge: two plates, not one slab.
    e = min(.055 * k, small * .16)
    fx, fy = e / w, e / h
    f = cut(cut(top, fx, 1 - fx, 0), fy, 1 - fy, 1)
    g = max(.004, .007 * k)
    gx, gy = g / w, g / h
    if small > .2:
        for s in (cut(f, 0, gx, 0), cut(f, 1 - gx, 1, 0), cut(f, 0, gy, 1), cut(f, 1 - gy, 1, 1)):
            p.add([tuple(c + n * .0015) for c in s], [(0, 1, 2, 3)], HOSE)
    if small < .24:
        return

    def at(x, y):
        a, b = f[0].lerp(f[1], x), f[3].lerp(f[2], x)
        return a.lerp(b, y)

    m = Matrix((u.normalized(), n.cross(u).normalized(), n)).transposed().to_4x4()

    def here(x, y):
        return T(*at(x, y)) @ m

    kind = rng.random()
    x, y = rng.uniform(.28, .72), rng.uniform(.30, .70)
    if kind < .26:      # a slotted vent let into the plate
        a, b = min(.34, .5 * w), min(.20, .5 * h)
        with p.at(here(x, y)):
            p.box((0, 0, .004), (a, b, .012), IRON, .004)
            for i in range(4):
                p.box((0, b * (i - 1.5) * .22, .012), (a * .84, b * .10, .014), SHELL + "Edge", .003, rot=(28, 0, 0))
            for i in (-1, 1):
                for j in (-1, 1):
                    p.bolt((i * a * .45, j * b * .40, .010), (0, 0, 1), .009, STEEL)
    elif kind < .48:    # an access lid with a latch and a hinge
        a, b = min(.30, .52 * w), min(.26, .52 * h)
        with p.at(here(x, y)):
            p.box((0, 0, .008), (a, b, .018), SHELL, .006)
            p.box((0, -b * .32, .02), (a * .34, .022, .016), STEEL, .004)
            p.cyl((-a * .42, b * .5, .012), (a * .42, b * .5, .012), .010, IRON, 8)
            p.bolt((a * .38, -b * .34, .016), (0, 0, 1), .010, STEEL)
            p.bolt((-a * .38, -b * .34, .016), (0, 0, 1), .010, STEEL)
    elif kind < .66:    # a junction box with two armoured cables running off under the edge
        with p.at(here(x, y)):
            p.box((0, 0, .03), (.12 * k, .16 * k, .06), IRON, .010)
            p.box((0, 0, .062), (.08 * k, .10 * k, .012), SHELL + "Edge", .004)
            for i in (-1, 1):
                p.tube([(i * .03 * k, -.07 * k, .03), (i * .04 * k, -.13 * k, .045), (i * .09 * k, -.40 * h, .02), (i * .10 * k, -.52 * h, -.03)], .013 * k, HOSE, 8)
                p.cyl((i * .03 * k, -.075 * k, .03), (i * .033 * k, -.10 * k, .036), .019 * k, BRONZE, 8)
    elif kind < .82:    # three ribs pressed proud, with a bolt at each end
        a = .56 * h
        with p.at(here(.5, .5)):
            for i in (-1, 0, 1):
                p.box((i * min(.09, .18 * w), 0, .006), (.026 * k, a, .020), SHELL + "Edge", .006)
                for j in (-1, 1):
                    p.bolt((i * min(.09, .18 * w), j * a * .56, 0), (0, 0, 1), .008, STEEL)
    else:               # a grab rail
        a = min(.30, .5 * w)
        with p.at(here(x, y)):
            p.tube([(-a / 2, 0, -.01), (-a / 2, 0, .05), (a / 2, 0, .05), (a / 2, 0, -.01)], .011, STEEL, 8)
            for i in (-1, 1):
                p.cyl((i * a / 2, 0, -.002), (i * a / 2, 0, .012), .024, IRON, 10)
    # A row of small screws along the longer side, and now and then a tag.
    count = int(max(w, h) / .16)
    for i in range(count):
        s = (i + .5) / count
        c = at(s, .035) if w >= h else at(.035, s)
        p.bolt(c, n, .006, STEEL)
    if rng.random() < .4:
        with p.at(here(.86, .14)):
            p.box((0, 0, .002), (.07, .035, .006), BRONZE, .002)


def inset(prof, d):
    """A closed outline moved in by d all round."""
    P = [Vector((x, z)) for x, z in prof]
    n = len(P)
    if sum(P[i].x * P[(i + 1) % n].y - P[(i + 1) % n].x * P[i].y for i in range(n)) < 0:
        P = P[::-1]
    out = []
    for i in range(n):
        e1, e2 = (P[i] - P[i - 1]).normalized(), (P[(i + 1) % n] - P[i]).normalized()
        h = Vector((-e1.y, e1.x)) + Vector((-e2.y, e2.x))
        out.append(P[i] + h / max(.5, h.length_squared / 2) * d)
    return [(q.x, q.y) for q in out]


def lapped(p, prof, depth, m=None, d=.02, mat=SHELL, bolts=()):
    """A flat part made in layers: a plate, a black web let into each side of it, a steel strip in that, and pins right through."""
    with p.at(m or Matrix.Identity(4)):
        p.prism(prof, depth * .74, mat, None, min(.012, depth * .14))
        p.prism(inset(prof, d), depth * .90, IRON, None, min(.006, depth * .1))
        p.prism(inset(prof, d * 1.75), depth * 1.06, mat, None, min(.006, depth * .1))
        for x, z in bolts:
            for e in (-1, 1):
                p.cyl((x, e * depth * .40, z), (x, e * depth * .60, z), depth * .15 + .004, STEEL, 10)
                p.bolt((x, e * depth * .60, z), (0, e, 0), depth * .08 + .003, IRON)


def fin(p, w, h, t=None):
    """A blade of armour standing up z and facing x, `w` across y: a bolted shoe with two cheeks, a curved tapering blade with a
    steel cutting edge down each side, a shorter plate lapped on its face, a stiffened back and a slot."""
    t = t or max(.012, w * .13)
    k = t / .034
    half = lambda u: w / 2 * (1.0 + .16 * sin(pi * min(1, u * 1.6)) - .90 * u ** 1.9)
    bend = lambda u: -h * .20 * u * u                       # the tip curls inward
    n = 8
    sec = lambda u, a, b, f: [(bend(u) + t * f * x * (1 - .55 * u), y * half(u), h * u) for x, y in ((.5, -a), (.5, a), (0, b), (-.5, a), (-.5, -a), (0, -b))]
    us = [i / n * .985 for i in range(n + 1)]
    p.rings([sec(u, .72, .97, 1.0) for u in us], SHELL)
    for e in (-1, 1):                                       # the cutting edges, in three lengths
        for u0, u1 in ((.10, .40), (.43, .70), (.73, .97)):
            rs = []
            for i in range(4):
                u = u0 + (u1 - u0) * i / 3
                c = [(bend(u) + t * x * (1 - .55 * u), e * half(u) * y, h * u) for x, y in ((.20, .86), (0, 1.05), (-.20, .86))]
                rs.append(c if e > 0 else c[::-1])
            p.rings(rs, STEEL)
    q = lambda u, y, x: Vector((bend(u) + t * x * (1 - .55 * u), half(u) * y, h * u))
    plate(p, [q(.05, -.56, .5), q(.05, .56, .5), q(.46, .50, .5), q(.46, -.50, .5)], t * .42, SHELL + "Edge", t * .12, False, t * .1)
    plate(p, [q(.50, -.44, .5), q(.50, .44, .5), q(.74, .30, .5), q(.74, -.30, .5)], t * .30, IRON, t * .1, False, t * .1)
    for i in range(3):                                      # slots through the lapped plate
        a, b = q(.16 + .08 * i, -.26, .95), q(.16 + .08 * i, .26, .95)
        p.cyl(a, b, t * .13, HOSE, 6, ch=0)
    for y in (-.42, .42):
        for u in (.10, .40):
            p.bolt(q(u, y, .92), (1, 0, .1), .0075 * k + .002, STEEL)
    for y in (-.34, 0, .34):                                # ribs down the back
        p.tube([q(u, y * (1 - .25 * u), -.52) for u in (.04, .3, .55, .8)], t * .16, IRON, 6)
    p.box((0, 0, -h * .02), (t * 3.4, w * 1.12, h * .09), IRON, t * .2)
    for e in (-1, 1):
        p.prism([(-t * 1.5, 0), (t * 1.5, 0), (t * .9, h * .13), (-t * .2, h * .20), (-t * 1.2, h * .12)], w * .07, IRON, T(0, e * w * .50, 0), t * .1)
        p.bolt((t * 1.2, e * w * .34, h * .03), (0, 0, 1), .009 * k + .002, STEEL)
        p.cyl((0, e * w * .50, h * .07), (0, e * w * .57, h * .07), t * .30, STEEL, 10)


def strakes(p, prof, n, w, t, mat=IRON, turn=0.0, m=None, bolts=True):
    """n ribs lying along a turned body's profile [(r, z)...], `w` wide and `t` proud, a bolt at each end."""
    with p.at(m or Matrix.Identity(4)):
        for i in range(n):
            with p.at(R(0, 0, 360 * i / n + turn)):
                rs = []
                for j, (r_, z) in enumerate(prof):
                    a, b = prof[max(0, j - 1)], prof[min(len(prof) - 1, j + 1)]
                    d = Vector((b[0] - a[0], b[1] - a[1])).normalized()
                    o = Vector((d.y, -d.x))                 # out from the surface
                    k = .55 if j in (0, len(prof) - 1) else 1.0
                    lo, hi = Vector((r_, z)) - o * t * .4, Vector((r_, z)) + o * t * k
                    rs.append([(lo.x, -w / 2, lo.y), (hi.x, -w * .36, hi.y), (hi.x, w * .36, hi.y), (lo.x, w / 2, lo.y)])
                p.rings(rs, mat)
                if bolts:
                    for j in (0, -1):
                        a, b = prof[j], prof[1 if j == 0 else -2]
                        c = Vector(a).lerp(Vector(b), .22)
                        d = (Vector(prof[-1]) - Vector(prof[0])).normalized()
                        o = Vector((d.y, -d.x))
                        c = c + o * t * .9
                        p.bolt((c.x, 0, c.y), (o.x, 0, o.y), min(w * .30, .014), STEEL)


def collar(p, r, z, w, t, m=None, n=3, mat=STEEL):
    """A clamp band round a turned body: a stepped ring in n lengths, with an ear, a bolt and a nut at every joint."""
    with p.at(m or Matrix.Identity(4)):
        p.lathe([(r - t * .3, z - w / 2), (r + t * .7, z - w / 2), (r + t, z - w * .30), (r + t, z + w * .30), (r + t * .7, z + w / 2), (r - t * .3, z + w / 2)], mat, 28, cap=(False, False))
        p.lathe([(r + t, z - w * .12), (r + t * 1.35, z - w * .08), (r + t * 1.35, z + w * .08), (r + t, z + w * .12)], IRON, 28, cap=(False, False))
        for i in range(n):
            with p.at(R(0, 0, 360 * i / n + 20)):
                for e in (-1, 1):
                    p.box((r + t * 1.7, e * t * 1.1, z), (t * 2.6, t * .9, w * .86), IRON, t * .15)
                p.cyl((r + t * 2.1, -t * 2.6, z), (r + t * 2.1, t * 2.6, z), t * .42, STEEL, 8)
                p.cyl((r + t * 2.1, t * 1.6, z), (r + t * 2.1, t * 2.3, z), t * .85, STEEL, 6)


def hearth(p, r, back, m=None, bars=6):
    """What burns in a mouth of radius r, z of m looking out, the mouth's lip at z 0: rows of scorched tiles, a ring of raked vanes, a
    crust of clinker over a dull red bed that is only hot in the middle, and a cast grating in front of it."""
    with p.at(m or Matrix.Identity(4)):
        n = 14
        for row, (z, k) in enumerate(((-.24, .97), (-.50, .90), (-.74, .82))):
            for i in range(n):
                with p.at(R(0, 0, 360 / n * (i + .5 * (row % 2))) @ T(r * k, 0, z * back)):
                    p.box((0, 0, 0), (r * .07, r * k * 5.2 / n, back * .20), CHAR if (i + row) % 5 else IRON, r * .014, rot=(0, -12, 0))
        for i in range(12):
            with p.at(R(0, 0, 30 * i) @ T(r * .62, 0, -.80 * back) @ R(32, 0, 0)):
                p.box((0, 0, 0), (r * .30, r * .04, back * .16), IRON, r * .01)
        p.lathe([(r * .80, -1.0 * back), (r * .52, -.96 * back), (r * .30, -.90 * back)], CINDER, 28, cap=(False, False))
        p.lathe([(r * .32, -.92 * back), (r * .20, -.86 * back), (r * .02, -.83 * back)], EMBER, 20, cap=(False, True))
        g = p.rng
        for i in range(34):                                 # clinker, thicker toward the rim
            a, u = g.uniform(0, 2 * pi), g.uniform(.12, .74)
            c = g.uniform(.05, .11) * r * (.6 + u)
            with p.at(T(r * u * cos(a), r * u * sin(a), -back * (.84 + .15 * u)) @ R(g.uniform(0, 60), g.uniform(0, 60), g.uniform(0, 90))):
                p.box((0, 0, 0), (c * 1.5, c, c * .8), CHAR, c * .2)
        for i in range(bars):
            a = 2 * pi * i / bars
            pts = [(r * (u * cos(a) - v * sin(a)), r * (u * sin(a) + v * cos(a)), z * back) for u, v, z in ((.98, 0, -.12), (.74, .10, -.04), (.46, .14, .0), (.16, .07, .03))]
            p.tube(pts, r * .040, IRON, 8)
            p.box((r * .93 * cos(a), r * .93 * sin(a), -.10 * back), (r * .14, r * .20, r * .10), IRON, r * .02, rot=(0, 0, math.degrees(a)))
        p.lathe([(r * .60, -.05 * back), (r * .66, -.05 * back), (r * .65, .02 * back), (r * .61, .02 * back)], IRON, 28, cap=(False, False))
        p.lathe([(r * .16, -.02 * back), (r * .18, .04 * back), (r * .12, .09 * back), (r * .06, .10 * back)], STEEL, 14)


def crest(p, rx, ry, z, n=8, turn=22.5, high=.34, wide=.26, lean=.45, skip=()):
    """Blades of armour standing round a collar, like the hoods and lids of the machines: the Remnant's outline."""
    for i in range(n):
        if i in skip:
            continue
        a = 2 * pi * (i + .5) / n + math.radians(turn)
        c, s = cos(a), sin(a)
        grow = high * p.rng.uniform(.75, 1.15)
        with p.at(T(rx * c, ry * s, z) @ R(0, 0, math.degrees(math.atan2(s / ry, c / rx))) @ R(0, math.degrees(lean), 0)):
            fin(p, wide, grow)


def cut(q, t0, t1, axis):
    """The part of a four-cornered plate between two shares along its width (0) or its height (1)."""
    a, b, c, d = q
    if axis == 0:
        return [a.lerp(b, t0), a.lerp(b, t1), d.lerp(c, t1), d.lerp(c, t0)]
    return [a.lerp(d, t0), b.lerp(c, t0), b.lerp(c, t1), a.lerp(d, t1)]


def gills(p, q, mat=IRON, count=None):
    """Cooling gills in a plate's place: slats laid like roof tiles over a dark hollow."""
    q = [Vector(c) for c in q]
    n = (q[2] - q[0]).cross(q[3] - q[1]).normalized()
    high = (q[3] - q[0]).length
    k = count or max(3, int(high / .09))
    up = (q[3] - q[0]).normalized()
    p.add([tuple(c - n * .02) for c in q], [(0, 1, 2, 3)], HOSE)
    for i in range(k):
        s = cut(q, (i + .12) / k, (i + .72) / k, 1)
        s = [s[0] + n * .045, s[1] + n * .045, s[2] - n * .01, s[3] - n * .01]
        plate(p, s, .012, mat, .004, False, .012)
    for t in (cut(q, 0, .06, 0), cut(q, .94, 1, 0)):
        plate(p, t, .05, SHELL, .01, False)
    return up


def plated(p, prof, n=8, turn=22.5, gap=.022, thick=.05, gill=(), skip=(), split=.45, core=True, mat=SHELL):
    """A faceted body: a black core and one or more plates over each side of each band. prof [(rx, ry, z)...] going up."""
    rings = [ring(rx, ry, z, n, turn) for rx, ry, z in prof]
    if core:
        p.rings([[tuple(c) for c in r] for r in rings], IRON, (False, True))
    for b in range(len(rings) - 1):
        for k in range(n):
            if (b, k) in skip or (b, -1) in skip:
                continue
            lo, hi = rings[b], rings[b + 1]
            q = [lo[k], lo[(k + 1) % n], hi[(k + 1) % n], hi[k]]
            w, h = (q[1] - q[0]).length, (q[3] - q[0]).length
            if w < .03 or h < .03:
                continue
            gx, gy = min(.25, gap / w), min(.25, gap / h)
            q = cut(cut(q, gx, 1 - gx, 0), gy, 1 - gy, 1)
            if (b, k) in gill:
                gills(p, q)
                continue
            t = thick * p.rng.uniform(.75, 1.25)
            if p.rng.random() < split and max(w, h) > .5:
                axis = 0 if w > h else 1
                m = p.rng.choice((.3, .38, .62, .7))
                g = .5 * gap / max(w, h)
                plate(p, cut(q, 0, m - g, axis), t, mat)
                plate(p, cut(q, m + g, 1, axis), t * p.rng.uniform(.4, .8), mat)
            else:
                plate(p, q, t, mat)
                if min(w, h) > .55 and p.rng.random() < .5:   # a hatch let into it
                    plate(p, cut(cut(q, .22, .78, 0), .3, .72, 1), t + .018, mat, .008)
    return rings


def foot(p, x, y, reach, r=.14, top=.62):
    """A splayed leg from the body to a crushed pad, `reach` metres further out, with its shock strut."""
    d = Vector((x, y, 0)).normalized()
    s = Vector((-d.y, d.x, 0))
    a, b = Vector((x, y, top)), Vector((x, y, 0)) + d * reach
    k = r / .14
    knee = a.lerp(b, .45) + Vector((0, 0, .22 * top))
    p.cyl(a - d * .1, knee, .055 * k, IRON, 12)
    p.cyl(knee, b + Vector((0, 0, .10 * k)), .065 * k, SHELL, 8, .048 * k)
    p.cyl(knee - s * .085 * k, knee + s * .085 * k, .07 * k, STEEL, 14)
    p.cyl(a + d * .02 - Vector((0, 0, .26 * top)), b + Vector((0, 0, .14 * k)), .022 * k, STEEL, 10)
    p.lathe([(r * .7, .13 * k), (r * .95, .10 * k), (r * 1.05, .05 * k), (r * 1.2, .0), (r * 1.0, -.05)][::-1], CHAR, 10, T(b.x, b.y, 0))
    for e in (-1, 1):
        p.tube([a + s * .05 * e, a.lerp(b, .3) + s * .10 * e + Vector((0, 0, .1)), b.lerp(a, .15) + s * .07 * e + Vector((0, 0, .12))], .011 * k, HOSE, 6)


def shield_foot(p, rx, ry, high=.34, n=8, turn=22.5, legs=4, reach=.4, r=.14):
    """What every piece lands on: a dished heat shield of charred tiles, and legs out past its rim."""
    p.rings([[tuple(c) for c in ring(rx * a, ry * a, z, n, turn)] for a, z in ((.62, .02), (.95, high * .55), (1.0, high))], CHAR, (True, True))
    plated(p, [(rx * .64, ry * .64, .03), (rx * .96, ry * .96, high * .56), (rx * 1.02, ry * 1.02, high)], n, turn, .018, .03, split=.6, core=False, mat=CHAR)
    p.rings([[tuple(c) for c in ring(rx * a, ry * a, z, n, turn)] for a, z in ((1.02, high), (1.05, high + .02), (1.05, high + .06), (.98, high + .08))], IRON, (False, True))
    for i in range(legs):
        a = 2 * pi * (i + .5) / legs
        c, s = cos(a), sin(a)
        foot(p, rx * .88 * c, ry * .88 * s, reach, r, high + .28)


def eye(p, at, yaw, r=.05, glow=COLD, hood=True):
    """A small cold light in a deep steel socket, facing `yaw` degrees (0: the front)."""
    with p.at(T(*at) @ R(0, 0, yaw) @ R(90, 0, 0)):
        p.lathe([(r * 1.5, -.04), (r * 1.7, .0), (r * 1.7, .03), (r * 1.25, .05), (r * 1.1, .02), (r * 1.05, .0)], STEEL, 20, cap=(True, False))
        p.lathe([(r * 1.05, .0), (r * .9, .008), (r * .3, .018), (.001, .02)], LENS, 20)
        p.lathe([(r * .98, .006), (r * .92, .014), (r * .86, .012)], glow, 24, cap=(False, False))   # a thin ring round a black lens
        if hood:
            p.prism([(-r * 1.9, 0), (r * 1.9, 0), (r * 1.4, .02), (-r * 1.4, .02)], .09, SHELL, T(0, r * 1.75, .05) @ R(90, 0, 0), .003)


def slit(p, a, b, glow=COLD, r=.012):
    p.cyl(a, b, r, glow, 8, ch=0)


def hoses(p, pairs, r=.022, sag=.12):
    for a, b in pairs:
        a, b = Vector(a), Vector(b)
        out = Vector(((a.x + b.x) / 2, (a.y + b.y) / 2, 0))
        out = out.normalized() * sag if out.length > .01 else Vector((0, 0, 0))
        m = (a + b) / 2 + out - Vector((0, 0, sag * .7))
        p.tube([a, m, b], r, HOSE, 8)
        for e, f in ((a, m), (b, m)):
            d = (f - e).normalized()
            p.cyl(e - d * .02, e + d * .07, r * 1.55, BRONZE, 10)


def lugs(p, rx, ry, z, n=4, turn=45):
    """Lifting eyes: it was hung from something once."""
    for i in range(n):
        a = math.radians(turn) + 2 * pi * i / n
        with p.at(T(rx * cos(a), ry * sin(a), z) @ R(0, 0, math.degrees(a))):
            p.box((0, 0, .03), (.12, .16, .06), IRON, .01)
            p.tube([(0, -.045, .05), (0, -.05, .12), (0, 0, .16), (0, .05, .12), (0, .045, .05)], .014, STEEL, 8)


def drum(p, a, b, r, mat=SHELL, bands=3):
    """A pressure vessel lying or standing between two points, banded."""
    a, b = Vector(a), Vector(b)
    L = (b - a).length
    m = T(*a) @ (b - a).to_track_quat("Z", "Y").to_matrix().to_4x4()
    d = r * .42
    p.lathe([(r * .12, 0), (r * .55, d * .22), (r * .86, d * .6), (r, d), (r, L - d), (r * .86, L - d * .6), (r * .55, L - d * .22), (r * .12, L)], mat, 24, m)
    for i in range(bands):
        z = d + (L - 2 * d) * (i + .5) / bands
        p.lathe([(r * .99, z - .035), (r + .018, z - .03), (r + .018, z + .03), (r * .99, z + .035)], STEEL, 24, m, (False, False))
    for z in (d * 1.02, L - d * 1.02):                      # the welded end caps: a flange, its bolts, ribs over the dome
        p.lathe([(r * .98, z - r * .06), (r * 1.045, z - r * .05), (r * 1.045, z + r * .05), (r * .98, z + r * .06)], IRON, 24, m, (False, False))
        for i in range(10):
            a = 2 * pi * i / 10
            with p.at(m):
                p.bolt((r * 1.04 * cos(a), r * 1.04 * sin(a), z), (cos(a), sin(a), 0), r * .045, STEEL)
    strakes(p, [(r * .30, L - d * .10), (r * .62, L - d * .26), (r * .90, L - d * .64)], 5, r * .10, r * .05, IRON, 0, m, False)
    strakes(p, [(r * .90, d * .64), (r * .62, d * .26), (r * .30, d * .10)], 5, r * .10, r * .05, IRON, 36, m, False)
    with p.at(m):
        p.cyl((0, 0, L - .02), (0, 0, L + .08), r * .16, BRONZE, 12)
        p.cyl((0, 0, L + .02), (0, 0, L + .045), r * .27, STEEL, 6)
        for k in (-1, 1):                                   # a filler neck with its gauge, a plate riveted on, on the sides that show
            with p.at(T(0, k * r, L * .5) @ R(-90 * k, 0, 0)):
                p.box((0, 0, .004), (r * .62, L * .16, .014), IRON, .004)
                p.box((0, 0, .012), (r * .48, L * .11, .012), SHELL + "Edge", .003)
                p.lathe([(r * .15, .01), (r * .15, .05), (r * .19, .055, STEEL), (r * .19, .075, STEEL), (r * .10, .08, LENS)], BRONZE, 14, T(r * .02, L * .02, 0))


# ---- the causers ---------------------------------------------------------------------------------------------------------------------
def toxic_spewer():
    p = Piece("ToxicSpewer", (6, 5))
    shield_foot(p, 2.15, 1.72, .42, 12, 15, 6, .42, .2)
    plated(p, [(2.05, 1.62, .48), (2.12, 1.7, 1.0), (1.55, 1.25, 1.62), (1.12, 1.0, 1.72)], 12, 15, thick=.07, gill={(0, 2), (0, 3), (0, 8), (0, 9), (1, 8), (1, 9)})
    crest(p, 1.50, 1.22, 1.60, 12, 15, .62, .46, 14, skip={0, 5, 6, 11})
    # The throat: a flared stack with a scorched, encrusted mouth, and five small ones round it.
    p.lathe([(.98, 1.6), (.96, 1.85, IRON), (.74, 2.1), (.66, 2.55, STEEL), (.70, 2.6), (.74, 2.95, STEEL), (.92, 3.16), (.98, 3.2, CHAR), (.90, 3.2, CHAR), (.72, 2.95, CHAR), (.64, 2.56, HOSE)],
            SHELL, 24, cap=(True, True))
    plated(p, [(.755, .755, 2.63), (.775, .775, 2.92)], 12, 0, .02, .022, split=.3, core=False)
    plated(p, [(.80, .80, 2.98), (.955, .955, 3.16)], 12, 15, .03, .016, split=0, core=False, mat=CHAR)
    collar(p, .70, 2.585, .09, .035, None, 4)
    hearth(p, .62, .42, T(0, 0, 3.02), 6)
    for k in range(12):
        a = 2 * pi * k / 12
        c, s = cos(a), sin(a)
        p.box((.80 * c, .80 * s, 2.32), (.30, .05, .62), IRON, .008, rot=(0, -14, math.degrees(a)))
        p.box((.86 * c, .86 * s, 2.28), (.24, .075, .34), SHELL + "Edge", .008, rot=(0, -14, math.degrees(a)))
        p.bolt((.70 * c, .70 * s, 2.78), (c, s, 0), .02, STEEL)
    for k in range(6):
        a = 2 * pi * (k + .5) / 6
        x, y = 1.42 * cos(a), 1.16 * sin(a)
        with p.at(T(x, y, 1.55) @ R(-12 * sin(a), 12 * cos(a), 0)):
            p.lathe([(.20, 0), (.20, .12, STEEL), (.14, .2), (.13, .62, STEEL), (.19, .72, CHAR), (.16, .72, CHAR), (.10, .5, HOSE)], IRON, 16)
        p.tube([(x, y, 1.7), (x * .82, y * .82, 1.95), (.66 * cos(a), .66 * sin(a), 2.05)], .05, BRONZE, 10)
    for e in (-1, 1):
        drum(p, (e * 1.98, -.85, 1.42), (e * 1.98, .85, 1.42), .36)
        for y in (-.5, .5):
            p.box((e * 1.98, y, 1.02), (.5, .1, .3), IRON, .012)
        hoses(p, [((e * 1.98, -.96, 1.42), (e * 1.2, -1.5, .8)), ((e * 1.98, .96, 1.42), (e * 1.1, 1.52, .8)), ((e * 1.7, -.3, 1.6), (e * .75, -.35, 2.0))], .05, .2)
    eye(p, (0, -1.78, .78), 0, .07)
    lugs(p, 1.5, 1.24, 1.62, 4, 30)
    p.hull([(x, y, z) for x in (-2.3, 2.3) for y in (-1.5, 1.5) for z in (0, 1.7)])
    p.hull([tuple(c) for z, r in ((1.6, 1.0), (3.2, .9)) for c in ring(r, r, z, 8, 22.5)])
    return p


def resonance_suppressor():
    p = Piece("ResonanceSuppressor", (6, 6))
    shield_foot(p, 1.95, 1.95, .42, 6, 0, 6, .55, .2)
    plated(p, [(1.85, 1.85, .48), (1.75, 1.75, .85), (1.05, 1.05, 1.35), (.80, .80, 1.42)], 6, 0, thick=.08, gill={(0, 1), (0, 4), (1, 0), (1, 2)})
    crest(p, 1.10, 1.10, 1.32, 6, 0, .62, .60, 30)
    # The mast: broad thin plates threaded on a leaning spine, each turned a little against the last.
    lean = Vector((.10, .16, 1)).normalized()
    foot_at = Vector((0, 0, 1.3))
    p.cyl(foot_at, foot_at + lean * 3.1, .13, STEEL, 14, .07)
    q = lean.to_track_quat("Z", "Y").to_matrix().to_4x4()
    for i in range(13):
        t = i / 12
        c = foot_at + lean * (.28 + 2.5 * t)
        wide = 1.12 * sin(pi * (.12 + .80 * t)) ** .7 + .10
        with p.at(T(*c) @ q @ R(0, 0, 17 * i) @ R(0, 7, 0)):
            blade = [(1, 0), (.55, .17), (-.55, .17), (-1, 0), (-.55, -.17), (.55, -.17)]
            p.rings([[(wide * x * a, y * a * (.7 + .5 * wide), z) for x, y in blade] for a, z in ((.90, -.030), (1.0, -.012), (1.0, .012), (.90, .030))],
                    [SHELL + "Edge", SHELL, SHELL + "Edge", SHELL])
            p.lathe([(.17, -.10), (.19, -.03), (.19, .03), (.17, .10)], BRONZE if i % 3 == 0 else IRON, 14)
            for e in (-1, 1):                               # a raised web, a slot, a steel tip and a pinned sleeve on each half
                g = .7 + .5 * wide
                web = [(e * x * wide, y * g) for x, y in ((.24, -.075), (.60, -.100), (.80, -.050), (.80, .050), (.60, .100), (.24, .075))]
                web = web if e > 0 else web[::-1]
                p.rings([[(x, y, z) for x, y in web] for z in (-.042, .042)], IRON)
                p.rings([[(x, y, z) for x, y in inset(web, .022)] for z in (-.050, .050)], SHELL)
                p.box((e * wide * .44, 0, 0), (wide * .16, .030, .108), HOSE, .008)
                nose = [(e * x * wide, y * g) for x, y in ((.80, -.105), (1.035, 0), (.80, .105), (.90, 0))]
                p.rings([[(x, y, z) for x, y in (nose if e > 0 else nose[::-1])] for z in (-.020, .020)], STEEL)
                p.cyl((e * wide * .58, 0, -.10), (e * wide * .58, 0, .10), .020, STEEL, 10)
                p.cyl((e * wide * .58, 0, -.066), (e * wide * .58, 0, .066), .036, IRON, 12)
                for y in (-.075, .075):
                    p.bolt((e * wide * .28, y * g * .72, .050), (0, 0, 1), .010, STEEL)
    tip = foot_at + lean * 3.1
    with p.at(T(*tip) @ q):
        p.lathe([(.10, -.06), (.13, 0), (.10, .10), (.03, .32), (.004, .5)], STEEL, 12)
        p.lathe([(.104, .01), (.112, .03), (.104, .05)], COLD, 16, cap=(False, False))
    for k in range(3):
        a = 2 * pi * k / 3 + .5
        b = foot_at + lean * 2.0
        p.cyl((1.5 * cos(a), 1.5 * sin(a), .95), b + Vector((.12 * cos(a), .12 * sin(a), 0)), .018, STEEL, 8)
        p.box((1.5 * cos(a), 1.5 * sin(a), .98), (.2, .2, .16), IRON, .02, rot=(0, 0, math.degrees(a)))
        hoses(p, [((1.3 * cos(a + .5), 1.3 * sin(a + .5), 1.15), (.25 * cos(a + .5), .25 * sin(a + .5), 1.7))], .035, .1)
    eye(p, (0, -1.60, .72), 0, .06)
    p.hull([tuple(c) for z, r in ((0, 1.9), (.9, 1.85), (1.4, 1.0)) for c in ring(r, r, z, 6)])
    p.hull([tuple(Vector((c.x, c.y, 0)) + foot_at + lean * h) for h, r in ((0, .8), (1.6, 1.0), (3.1, .3)) for c in ring(r, r, 0, 6)])
    return p


def climate_adjuster():
    p = Piece("ClimateAdjuster", (6, 6))
    shield_foot(p, 2.1, 2.1, .42, 8, 22.5, 4, .5, .22)
    plated(p, [(2.0, 2.0, .48), (2.08, 2.08, 1.75), (1.9, 1.9, 2.15)], 8, 22.5, thick=.07, gill={(0, 0), (0, 2), (0, 4), (0, 6)}, split=.6)
    # The fan's ring: a thick duct with guide vanes and a guard of heavy bars.
    p.lathe([(1.78, 2.1), (1.86, 2.2, SHELL + "Edge"), (1.86, 2.95), (1.78, 3.06, SHELL + "Edge"), (1.60, 3.06, SHELL + "Edge"), (1.52, 2.96, IRON), (1.50, 2.3, IRON), (1.46, 2.12, HOSE)], SHELL, 40, cap=(False, True))
    plated(p, [(1.875, 1.875, 2.24), (1.875, 1.875, 2.92)], 16, 11.25, .10, .035, split=.35, core=False)
    strakes(p, [(1.50, 3.065), (1.62, 3.095), (1.80, 3.095), (1.90, 3.03)][::-1], 32, .05, .02, STEEL, 5.6)
    for k in range(16):
        a = 2 * pi * k / 16
        p.box((1.95 * cos(a), 1.95 * sin(a), 2.55), (.09, .05, .44), STEEL, .01, rot=(0, 0, math.degrees(a)))
        p.box((1.90 * cos(a), 1.90 * sin(a), 2.55), (.12, .09, .66), IRON, .014, rot=(0, 0, math.degrees(a)))
        p.bolt((1.97 * cos(a), 1.97 * sin(a), 2.75), (cos(a), sin(a), 0), .02, STEEL)
    for k in range(5):
        y = -1.12 + .56 * k
        x = math.sqrt(1.66 ** 2 - y * y)
        p.cyl((-x, y, 3.05), (x, y, 3.05), .035, STEEL, 10)
    p.box((0, 0, 3.10), (.2, 3.3, .1), IRON, .015)
    p.part("Fan", (0, 0, 2.62))
    p.lathe([(.34, 2.42), (.38, 2.5, STEEL), (.38, 2.78), (.22, 2.92), (.02, 2.95)], IRON, 24)
    for k in range(7):
        with p.at(T(0, 0, 2.62) @ R(0, 0, 360 * k / 7)):
            v = []
            for i in range(5):
                x = .34 + 1.10 * i / 4
                c, tw = .20 + .16 * (i / 4), math.radians(38 - 20 * i / 4)
                for sx, dz in ((-1, .0), (1, .0), (1, .03), (-1, .03)):
                    v.append((x, sx * c * cos(tw), sx * c * sin(tw) * .8 + dz))
            f = [(i * 4 + j, i * 4 + (j + 1) % 4, i * 4 + 4 + (j + 1) % 4, i * 4 + 4 + j) for i in range(4) for j in range(4)] + [(16, 17, 18, 19)]
            p.add(v, [q[::-1] for q in f], SHELL)
    p.body()
    SPIN[p.name] = {"Fan": (0, 0, 1)}
    p.anims["Turn"] = {"Fan": [(0, 0), (6, 360)]}
    for k in range(4):
        a = pi / 4 + pi / 2 * k
        c, s = cos(a), sin(a)
        drum(p, (2.12 * c, 2.12 * s, .72), (2.12 * c, 2.12 * s, 1.78), .24, BRONZE if k % 2 else SHELL, 2)
        p.box((2.0 * c, 2.0 * s, 1.0), (.3, .5, .1), IRON, .012, rot=(0, 0, math.degrees(a)))
        hoses(p, [((2.12 * c, 2.12 * s, 1.86), (1.80 * c, 1.80 * s, 2.5))], .045, .16)
    eye(p, (0, -2.12, 1.15), 0, .07)
    p.hull([tuple(c) for z, r in ((0, 2.1), (1.9, 2.15)) for c in ring(r, r, z, 8, 22.5)])
    p.hull([tuple(c) for z, r in ((1.9, 1.9), (3.1, 1.85)) for c in ring(r, r, z, 8, 22.5)])
    return p


def defoliator():
    p = Piece("Defoliator", (3, 3))
    shield_foot(p, .82, .82, .30, 6, 0, 3, .38, .15)
    plated(p, [(.76, .76, .36), (.80, .80, .62), (.44, .44, .95), (.30, .30, 1.0)], 6, 0, thick=.05, gill={(0, 1), (0, 3), (0, 5)})
    crest(p, .50, .50, .92, 6, 0, .46, .32, 22)
    # The spike: three twisted blades round a core that pulses.
    p.cyl((0, 0, .95), (0, 0, 2.3), .075, COLD, 14, .03, ch=0)
    for i in range(6):
        z = 1.02 + .22 * i
        r = .20 - .02 * i
        p.lathe([(r * .55, z - .03), (r, z - .018), (r, z + .018), (r * .55, z + .03)], STEEL, 18, cap=(False, False))
    for k in range(3):
        v, n = [], 9
        for i in range(n):
            t = i / (n - 1)
            a = 2 * pi * k / 3 + 1.5 * t
            r = .34 * (1 - t) ** .7 + .015
            w = .15 * (1 - t) + .02
            c, s = Vector((cos(a), sin(a), 0)), Vector((-sin(a), cos(a), 0))
            z = Vector((0, 0, .92 + 1.68 * t))
            v += [tuple(z + c * r - s * w), tuple(z + c * (r + .05 * (1 - t) + .012)), tuple(z + c * r + s * w), tuple(z + c * (r - .035 * (1 - t) - .006))]
        f = [(i * 4 + j, i * 4 + (j + 1) % 4, i * 4 + 4 + (j + 1) % 4, i * 4 + 4 + j) for i in range(n - 1) for j in range(4)] + [(32, 33, 34, 35), (3, 2, 1, 0)]
        V = [Vector(q) for q in v]
        edge = lambda i, j, o=0.0: V[i * 4 + j] + (V[i * 4 + 1] - V[i * 4 + 3]).normalized() * o
        for j in (0, 2):                                    # a steel cutting edge in lengths, a spine and pinned ribs outside
            for i0, i1 in ((0, 3), (3, 6), (6, 8)):
                a_, b_ = edge(i0, j).lerp(edge(i0 + 1, j), .08), edge(i1, j).lerp(edge(i1 - 1, j), .08)
                p.tube([a_] + [edge(i, j) for i in range(i0 + 1, i1)] + [b_], .013 - .001 * i0, STEEL, 8)
        p.tube([edge(i, 1, .006) for i in range(7)], .016, IRON, 8)
        for i in range(1, 6):
            for j in (0, 2):
                a_, b_ = edge(i, 1, .004), edge(i, j).lerp(edge(i, 1), .22)
                p.cyl(a_, b_, .009, IRON, 6)
                p.bolt(b_, edge(i, 1) - edge(i, 3), .009, STEEL)
        p.add(v, f, [SHELL + "Edge" if (j % 4) in (1, 0) and i % 2 else SHELL for i in range(n - 1) for j in range(4)] + [SHELL, SHELL])
        a = 2 * pi * (k + .5) / 3
        # Roots driven into the ground.
        p.tube([(.7 * cos(a), .7 * sin(a), .5), (1.05 * cos(a), 1.05 * sin(a), .42), (1.2 * cos(a + .1), 1.2 * sin(a + .1), .08), (1.22 * cos(a + .1), 1.22 * sin(a + .1), -.1)], .05, HOSE, 10)
        p.lathe([(.12, -.02), (.10, .05), (.07, .09)], CHAR, 10, T(1.2 * cos(a + .1), 1.2 * sin(a + .1), 0))
    eye(p, (0, -.80, .5), 0, .035)
    p.hull([tuple(c) for z, r in ((0, .85), (.62, .85), (1.0, .4)) for c in ring(r, r, z, 6)])
    p.hull([tuple(c) for z, r in ((1.0, .38), (2.5, .05)) for c in ring(r, r, z, 6)])
    return p


# ---- the rest of a cluster -----------------------------------------------------------------------------------------------------------
def capsule():
    p = Piece("RemnantCapsule", (2, 3))
    for y in (-.75, .75):      # a cradle of two ribs on legs
        for e in (-1, 1):
            foot(p, e * .42, y, .38, .13, .55)
        p.prism([(-.62, .42), (-.40, .22), (.40, .22), (.62, .42), (.70, .74), (.58, .74), (.50, .5), (.33, .36), (-.33, .36), (-.50, .5), (-.58, .74), (-.70, .74)], .16, IRON, T(0, y, 0), .012)
    m = T(0, 0, .92) @ R(90, 0, 0)     # the shell lies along Y
    n = 10
    prof = [(.10, -1.26), (.34, -1.20), (.52, -.98), (.60, -.55), (.62, .0), (.60, .55), (.52, .98), (.34, 1.20), (.10, 1.26)]
    with p.at(m):
        p.rings([[tuple(c) for c in ring(r, r, z, n, 18)] for r, z in prof], IRON)
        plated(p, [(r, r, z) for r, z in prof], n, 18, .016, .035, gill={(3, 7), (4, 7), (3, 6)}, skip={(3, 2), (4, 2)}, split=.3, core=False)
        for z in (-.60, .0, .60):
            r = .66 if z == 0 else .64
            p.rings([[tuple(c) for c in ring(r * a, r * a, z + dz, n, 18)] for a, dz in ((.95, -.05), (1.03, -.035), (1.03, .035), (.95, .05))], IRON, (False, False))
    # A clouded window over what sleeps inside, frosted from within and barely lit.
    p.box((0, 0, 1.49), (.30, .98, .05), STEEL, .012)
    p.box((0, 0, 1.512), (.22, .88, .03), "RC_Milk", .01)
    for y in (-.36, .36):
        p.box((0, y, 1.53), (.32, .04, .03), IRON, .006)
    for e in (-1, 1):
        hoses(p, [((e * .30, -1.12, .75), (e * .50, -.55, .42)), ((e * .40, 1.02, .80), (e * .55, .35, .40))], .03, .16)
        drum(p, (e * .56, -.28, .46), (e * .56, .34, .46), .11, BRONZE, 2)
    eye(p, (0, -1.27, .92), 0, .04, hood=False)
    p.hull([(x, y, z) for y in (-1.0, 1.0) for x, z in ((-.65, 0), (.65, 0), (.65, 1.2), (-.65, 1.2), (-.3, 1.58), (.3, 1.58))])
    return p


def pedestal(p, r=.24, z1=.5, legs=3, reach=.12, n=6):
    """The small machines' foot: the same burnt shield and legs, half a metre across."""
    shield_foot(p, r, r, .15, n, 0, legs, reach, .06)
    plated(p, [(r * .95, r * .95, .20), (r * .92, r * .92, z1 - .1), (r * .6, r * .6, z1)], n, 0, .010, .022, split=.2, gill={(0, 1), (0, 4)})
    crest(p, r * .80, r * .80, z1 - .06, n, 0, r * .95, r * .62, 20)


def beacon():
    p = Piece("RemnantBeacon", (1, 1))
    pedestal(p, .24, .52)
    p.cyl((0, 0, .5), (0, 0, 1.46), .042, IRON, 12, .026)
    for i in range(5):
        p.lathe([(.04, .62 + .16 * i), (.066, .63 + .16 * i), (.066, .66 + .16 * i), (.04, .67 + .16 * i)], STEEL if i % 2 else BRONZE, 14, cap=(False, False))
    for k in range(3):         # three leaves that open to the sky
        a = 120 * k + 30
        with p.at(R(0, 0, a) @ T(.05, 0, 1.40) @ R(0, 32, 0)):
            plate(p, [Vector((0, -.05, 0)), Vector((0, .05, 0)), Vector((0, .10, .30)), Vector((0, -.10, .30))], .014, SHELL, .006, False, .014)
            plate(p, [Vector((0, .05, 0)), Vector((0, -.05, 0)), Vector((0, -.10, .30)), Vector((0, .10, .30))], .010, STEEL, .004, False, .012)
            p.cyl((.02, 0, .0), (.02, 0, .28), .010, STEEL, 8)
            plate(p, [Vector((.015, -.036, .04)), Vector((.015, .036, .04)), Vector((.015, .068, .20)), Vector((.015, -.068, .20))], .008, IRON, .003, False, .006)
            for i in range(4):
                p.cyl((.027, -.030 - .006 * i, .07 + .03 * i), (.027, .030 + .006 * i, .07 + .03 * i), .0035, STEEL, 6)
            for e in (-1, 1):
                p.cyl((0, e * .072, .02), (0, e * .108, .27), .006, STEEL, 6)
                p.bolt((.015, e * .078, .265), (1, 0, 0), .006, STEEL)
    p.lathe([(.034, 1.44), (.05, 1.47, STEEL), (.05, 1.51, PALE), (.05, 1.60, PALE), (.05, 1.605, STEEL), (.03, 1.65)], STEEL, 16)
    p.cyl((0, 0, 1.64), (0, 0, 1.82), .006, STEEL, 6)
    hoses(p, [((.15, .12, .36), (.04, .03, .72))], .014, .05)
    p.hull([tuple(c) for z, r in ((0, .28), (.5, .24)) for c in ring(r, r, z, 6)])
    p.hull([tuple(c) for z, r in ((.5, .08), (1.4, .10), (1.7, .16)) for c in ring(r, r, z, 6)])
    return p


def proximity_sensor():
    p = Piece("RemnantProximitySensor", (1, 1))
    pedestal(p, .25, .46)
    p.cyl((0, 0, .44), (0, 0, .80), .06, IRON, 14)
    p.lathe([(.06, .72), (.12, .74), (.12, .80), (.06, .82)], STEEL, 20)
    p.part("Head", (0, 0, .82))
    plated(p, [(.13, .16, .82), (.20, .24, .88), (.21, .25, 1.06), (.12, .15, 1.15)], 8, 22.5, .008, .018, split=.2)
    eye(p, (0, -.245, .97), 0, .055)
    for e in (-1, 1):
        eye(p, (e * .16, -.18, .97), e * 48, .024, hood=False)
        p.box((e * .235, .06, .98), (.05, .20, .12), IRON, .01)
    p.cyl((.07, .10, 1.12), (.07, .10, 1.36), .006, STEEL, 6)
    p.body()
    SPIN[p.name] = {"Head": (0, 0, 1)}
    p.anims["Turn"] = {"Head": [(0, 0), (3, 70), (5, 70), (8, -40), (9.5, -40), (12, 0)]}
    hoses(p, [((-.15, .12, .36), (-.05, .04, .70))], .014, .05)
    p.hull([tuple(c) for z, r in ((0, .28), (.5, .24), (1.15, .24)) for c in ring(r, r, z, 6)])
    return p


def countdown():
    p = Piece("RemnantCountdown", (1, 1))
    pedestal(p, .30, .46)
    # Five stacked drums, each with its marks; the marks still lit are the time left.
    for i in range(5):
        z = .50 + .11 * i
        with p.at(R(0, 0, 23 * i)):
            p.lathe([(.15, z), (.185, z + .012, STEEL), (.185, z + .080), (.15, z + .092)], IRON, 24)
            for k in range(12):
                a = 2 * pi * k / 12
                lit = k < 9 - 2 * i
                p.box((.186 * cos(a), .186 * sin(a), z + .046), (.012, .022, .044), PALE if lit else LENS, .002, rot=(0, 0, math.degrees(a)))
    for k in range(3):
        a = 2 * pi * k / 3 + .4
        with p.at(R(0, 0, math.degrees(a)) @ T(.228, 0, 0) @ R(0, 0, 90)):
            lapped(p, [(-.038, .43), (.038, .43), (.046, .50), (.034, .60), (.034, .94), (.046, 1.04), (.038, 1.10), (-.038, 1.10), (-.046, 1.04), (-.034, .94), (-.034, .60), (-.046, .50)], .036, None, .010, bolts=((0, .50), (0, 1.03)))
    p.lathe([(.25, 1.05), (.27, 1.07, SHELL + "Edge"), (.27, 1.11), (.20, 1.17), (.04, 1.19)], SHELL, 12)
    plated(p, [(.262, .262, 1.115), (.198, .198, 1.172)], 6, 0, .014, .012, split=0, core=False)
    strakes(p, [(.274, 1.062), (.276, 1.115)], 12, .022, .010, IRON, 15, None, False)
    p.lathe([(.10, 1.17), (.10, 1.20, STEEL), (.075, 1.215), (.05, 1.215, COLD), (.045, 1.20, LENS)], IRON, 16)
    p.hull([tuple(c) for z, r in ((0, .33), (1.15, .27)) for c in ring(r, r, z, 8)])
    return p


def coil(p, r, z0, z1, turns, wire, mat=BRONZE):
    pts = []
    n = int(turns * 14)
    for i in range(n + 1):
        a = 2 * pi * turns * i / n
        pts.append((r * cos(a), r * sin(a), z0 + (z1 - z0) * i / n))
    p.tube(pts, wire, mat, 7, bend=1e-6)


def low_shield():
    p = Piece("RemnantLowShield", (1, 1))
    pedestal(p, .36, .42, 4, .10, 8)
    p.cyl((0, 0, .4), (0, 0, 1.12), .11, IRON, 16)
    coil(p, .20, .50, 1.02, 7, .026)
    for k in range(4):         # squat ribs that spread the field sideways
        with p.at(R(0, 0, 45 + 90 * k)):
            lapped(p, [(.24, .42), (.36, .42), (.40, .70), (.36, 1.04), (.24, 1.12), (.24, 1.04), (.30, .96), (.33, .70), (.29, .48), (.24, .48)], .07, None, .013, bolts=((.33, .47), (.365, .70), (.32, 1.03)))
            p.tube([(.415, .018, .50), (.425, .018, .70), (.395, .018, .98)], .008, HOSE, 6)
            p.bolts([(.375, 0, .60), (.375, 0, .84)], (1, 0, 0), .010, STEEL)
    p.lathe([(.12, 1.06), (.34, 1.10, SHELL + "Edge"), (.36, 1.15), (.32, 1.24, STEEL), (.24, 1.30, COLD), (.225, 1.315, STEEL), (.15, 1.40), (.03, 1.46)], SHELL, 24)
    plated(p, [(.352, .352, 1.155), (.322, .322, 1.235)], 12, 0, .010, .012, split=0, core=False)
    strakes(p, [(.345, 1.105), (.372, 1.15)], 24, .018, .010, IRON, 0, None, False)
    strakes(p, [(.225, 1.325), (.15, 1.40), (.05, 1.45)], 6, .030, .014, IRON, 15)
    p.lathe([(.05, 1.44), (.055, 1.47), (.03, 1.49), (.012, 1.49)], STEEL, 12)
    hoses(p, [((.28, .20, .34), (.13, .08, .52)), ((-.28, .20, .34), (-.13, .08, .52))], .018, .06)
    p.hull([tuple(c) for z, r in ((0, .42), (1.2, .38), (1.45, .15)) for c in ring(r, r, z, 8, 22.5)])
    return p


def high_shield():
    p = Piece("RemnantHighShield", (1, 1))
    pedestal(p, .36, .42, 4, .10, 8)
    p.cyl((0, 0, .4), (0, 0, 1.7), .10, IRON, 16, .07)
    coil(p, .165, .52, 1.42, 11, .022)
    for k in range(4):         # tall fins, and a cup turned at the sky
        with p.at(R(0, 0, 45 + 90 * k)):
            lapped(p, [(.21, .42), (.33, .42), (.26, 1.30), (.36, 1.86), (.30, 1.90), (.18, 1.40)], .056, None, .012, bolts=((.27, .52), (.245, .90), (.225, 1.32), (.30, 1.74)))
            for z in (.62, .74, .86, .98):
                p.box((.262 - .05 * (z - .62), 0, z), (.05, .070, .030), STEEL, .004)
            p.bolts([(.30, 0, .70), (.27, 0, 1.10)], (1, 0, 0), .009, STEEL)
    p.lathe([(.07, 1.62), (.10, 1.70, IRON), (.26, 1.86), (.36, 2.04, SHELL + "Edge"), (.37, 2.07, SHELL + "Edge"), (.35, 2.07, STEEL), (.24, 1.93, STEEL), (.08, 1.84, STEEL)], SHELL, 24)
    plated(p, [(.272, .272, 1.875), (.358, .358, 2.025)], 12, 0, .012, .012, split=0, core=False)
    strakes(p, [(.10, 1.715), (.18, 1.78), (.25, 1.85)], 12, .018, .010, IRON, 0)
    strakes(p, [(.355, 2.062), (.24, 1.94), (.10, 1.86)], 12, .012, .010, IRON, 15, None, False)
    p.lathe([(.06, 1.82), (.05, 2.02, COLD), (.045, 2.10, STEEL), (.01, 2.20)], STEEL, 14)
    hoses(p, [((.28, .20, .34), (.12, .08, .60)), ((-.28, .20, .34), (-.12, .08, .60))], .018, .06)
    p.hull([tuple(c) for z, r in ((0, .42), (.5, .34), (1.4, .24)) for c in ring(r, r, z, 8, 22.5)])
    p.hull([tuple(c) for z, r in ((1.4, .24), (2.1, .37)) for c in ring(r, r, z, 8, 22.5)])
    return p


def node():
    p = Piece("RemnantNode", (1, 1))
    pedestal(p, .17, .30, 3, .09)
    p.tube([(0, 0, .28), (.02, .01, .62), (-.03, .0, 1.0), (.0, -.03, 1.22)], .020, IRON, 10)
    for i, z in enumerate((.45, .70, .95)):
        p.lathe([(.022, -.015), (.036, -.01), (.036, .01), (.022, .015)], STEEL, 12, T((.01, .015, -.02)[i], (.005, .01, .0)[i], z), (False, False))
    with p.at(T(0, -.03, 1.22) @ R(18, 0, 0)):
        p.lathe([(.024, -.02), (.07, .01, STEEL), (.075, .03), (.055, .04, PALE), (.055, .12, PALE), (.045, .145, STEEL), (.075, .15, SHELL + "Edge"), (.07, .17), (.01, .21)], SHELL, 16)
        strakes(p, [(.078, .152), (.070, .175), (.02, .212)], 6, .014, .006, IRON, 0, None, False)
        p.cyl((0, 0, .20), (0, 0, .30), .004, STEEL, 6)
        for k in range(4):
            a = pi / 4 + pi / 2 * k
            p.cyl((.064 * cos(a), .064 * sin(a), .03), (.064 * cos(a), .064 * sin(a), .155), .006, STEEL, 6)
    p.hull([tuple(c) for z, r in ((0, .2), (.3, .16), (1.4, .08)) for c in ring(r, r, z, 6)])
    return p


def power_cell():
    p = Piece("UnstablePowerCell", (1, 1))
    pedestal(p, .36, .32, 4, .08, 8)
    # The cell itself, swollen and split, glowing through its cracks; a cage that has been bent outwards by it.
    p.lathe([(.16, .32), (.20, .36, CINDER), (.225, .52, EMBER), (.24, .68, EMBER), (.22, .84, CINDER), (.18, .98), (.10, 1.02)], IRON, 20)
    for k in range(26):    # clinker on the hot core, so the cracks glow unevenly
        a, z = p.rng.uniform(0, 2 * pi), p.rng.uniform(.38, .94)
        c = p.rng.uniform(.012, .030)
        p.box((.226 * cos(a), .226 * sin(a), z), (c * .7, c * 1.4, c), CHAR, c * .2, rot=(p.rng.uniform(-30, 30), 0, math.degrees(a)))
    for k in range(9):
        if k == 4:
            continue           # one plate blew off
        a0, a1 = 2 * pi * k / 9 + .035, 2 * pi * (k + 1) / 9 - .035
        lift = .02 * p.rng.random()
        rs = [(.225 + lift, .37), (.255 + lift, .58), (.262 + lift, .76), (.205 + lift, .97)]
        for (r0, z0), (r1, z1) in zip(rs, rs[1:]):
            plate(p, [Vector((r0 * cos(a0), r0 * sin(a0), z0 + .006)), Vector((r0 * cos(a1), r0 * sin(a1), z0 + .006)), Vector((r1 * cos(a1), r1 * sin(a1), z1 - .006)),
                      Vector((r1 * cos(a0), r1 * sin(a0), z1 - .006))], .016, IRON, .005, False, .008)
            a, rr, zz = (a0 + a1) / 2, (r0 + r1) / 2 + .016, (z0 + z1) / 2
            tip = math.degrees(math.atan2(r0 - r1, z1 - z0))
            with p.at(T(rr * cos(a), rr * sin(a), zz) @ R(0, 0, math.degrees(a)) @ R(0, -tip, 0)):   # a stepped lid, screws and a slot on each
                p.box((0, 0, 0), (.012, .085, (z1 - z0) * .56), IRON, .003)
                p.box((.007, 0, 0), (.006, .050, (z1 - z0) * .30), STEEL if (k + int(z0 * 10)) % 3 == 0 else HOSE, .002)
                for e in (-1, 1):
                    for g in (-1, 1):
                        p.bolt((.006, e * .034, g * (z1 - z0) * .22), (1, 0, 0), .0045, STEEL)
    for k in range(4):
        a = pi / 4 + pi / 2 * k
        b = .35 + .03 * p.rng.random()
        p.tube([(.32 * cos(a), .32 * sin(a), .30), (b * cos(a), b * sin(a), .66), (.27 * cos(a), .27 * sin(a), 1.04), (.10 * cos(a), .10 * sin(a), 1.12)], .024, STEEL, 9)
    p.lathe([(.12, 1.00), (.22, 1.04, SHELL + "Edge"), (.23, 1.09), (.16, 1.14), (.05, 1.16)], SHELL, 12)
    for z in (.50, .82):
        p.lathe([(.345, z - .02), (.365, z - .015), (.365, z + .015), (.345, z + .02)], STEEL, 24, cap=(False, False))
    strakes(p, [(.235, 1.055), (.225, 1.10), (.16, 1.145), (.07, 1.165)], 8, .024, .012, IRON, 22.5)
    p.lathe([(.05, 1.14), (.05, 1.18, BRONZE), (.02, 1.22)], BRONZE, 12)
    hoses(p, [((.05, .02, 1.17), (.33, .15, .34)), ((-.05, .0, 1.17), (-.34, .10, .34))], .020, .16)
    p.hull([tuple(c) for z, r in ((0, .40), (.66, .38), (1.15, .2)) for c in ring(r, r, z, 8, 22.5)])
    return p


# ---- turrets -------------------------------------------------------------------------------------------------------------------------
def turntable(p, r, z):
    crest(p, r * 1.16, r * 1.16, z - .03, 8, 22.5, r * .85, r * .55, 24, skip={5, 6})
    p.lathe([(r * .9, z), (r, z + .03, STEEL), (r, z + .09), (r * .9, z + .12)], IRON, 32)
    for k in range(12):
        a = 2 * pi * k / 12
        p.bolt((r * .95 * cos(a), r * .95 * sin(a), z + .105), (0, 0, 1), .014, STEEL)


class PieceAt:
    """A piece seen through a frame of its own: corners go in placed by m (for the plate rules, which work on points)."""
    def __init__(self, p, m):
        self.p, self.m = p, m

    def __getattr__(self, k):
        return getattr(self.p, k)

    def add(self, v, f, m, *a, **k):
        with self.p.at(self.m):
            self.p.add(v, f, m, *a, **k)

    def bolt(self, c, n, *a):
        with self.p.at(self.m):
            self.p.bolt(c, n, *a)

    def at(self, m):
        return self.p.at(self.m @ m)


def barrel(p, at, tilt, prof, seg=24):
    """A gun barrel: profile along its own length, pointing to the front, `tilt` degrees up."""
    with p.at(T(*at) @ R(90 - tilt, 0, 0)):
        p.lathe(prof, STEEL, seg)


def mortar():
    p = Piece("Turret_RemnantMortar", (2, 2))
    shield_foot(p, .74, .74, .26, 8, 22.5, 4, .20, .13)
    plated(p, [(.70, .70, .32), (.72, .72, .55), (.56, .56, .68)], 8, 22.5, thick=.045, gill={(0, 1), (0, 3), (0, 5)})
    turntable(p, .50, .66)
    for e in (-1, 1):
        lapped(p, [(-.34, .74), (.30, .74), (.26, 1.06), (.08, 1.26), (-.10, 1.26), (-.30, 1.0)], .10, T(e * .33, 0, 0) @ R(0, 0, 90), .035, bolts=((-.27, .80), (.24, .80), (-.24, .98), (.20, 1.02)))
        with p.at(T(e * .385, 0, .86) @ R(0, 90 * e, 0)):       # a louvred lid between the feet of it, and a cap on the trunnion
            p.box((0, 0, .004), (.14, .26, .016), IRON, .004)
            for i in range(4):
                p.box((-.045 + .03 * i, 0, .014), (.016, .20, .010), SHELL + "Edge", .002, rot=(0, 25, 0))
        p.lathe([(.115, .0), (.125, .015), (.09, .035, IRON), (.045, .035, IRON), (.040, .02, HOSE)], STEEL, 20, T(e * .425, 0, 1.06) @ R(0, 90 * e, 0))
        for i in range(8):
            p.bolt((e * .455, .092 * cos(pi / 4 * i), 1.06 + .092 * sin(pi / 4 * i)), (e, 0, 0), .009, IRON)
        p.cyl((e * .24, 0, 1.06), (e * .43, 0, 1.06), .11, STEEL, 20)
        p.bolts([(e * .39, .18, .84), (e * .39, -.18, .84), (e * .39, .16, 1.02)], (e, 0, 0), .014, STEEL)
        p.cyl((e * .24, -.36, .82), (e * .20, -.42, 1.28), .030, STEEL, 10)
    barrel(p, (0, .26, .88), 62, [(.12, -.10), (.24, -.06, IRON), (.26, .10, IRON), (.26, .30, STEEL), (.215, .34, SHELL), (.205, .62, STEEL), (.225, .64, STEEL), (.225, .70, IRON), (.19, .72, SHELL),
                                    (.185, .84, STEEL), (.215, .86, CHAR), (.215, .96, CHAR), (.165, .96, CHAR), (.15, .60, HOSE)])
    tube = T(0, .26, .88) @ R(28, 0, 0)
    plated(PieceAt(p, tube), [(.212, .212, .37), (.206, .206, .60)], 8, 22.5, .014, .014, split=0, core=False)
    strakes(p, [(.265, .11), (.268, .29)], 12, .034, .016, IRON, 0, tube)
    strakes(p, [(.192, .725), (.188, .835)], 12, .022, .012, IRON, 15, tube, False)
    collar(p, .222, .67, .075, .018, tube, 4)
    strakes(p, [(.217, .865), (.217, .955)], 16, .026, .012, IRON, 0, tube, False)
    for k in range(3):         # its shells, on the carousel behind
        x = -.24 + .24 * k
        p.cyl((x, .46, .72), (x, .46, .98), .08, IRON, 14)
        p.lathe([(.08, .98), (.07, 1.06, BRONZE), (.03, 1.15, BRONZE), (.005, 1.17)], BRONZE, 14, T(x, .46, 0))
    eye(p, (.0, -.52, .82), 0, .035)
    hoses(p, [((.45, .45, .5), (.36, .12, .86)), ((-.45, .45, .5), (-.36, .12, .86))], .025, .08)
    p.hull([tuple(c) for z, r in ((0, .82), (.7, .74)) for c in ring(r, r, z, 8, 22.5)])
    p.hull([(x, y, z) for x in (-.42, .42) for y, z in ((-.40, .7), (.55, .7), (.50, 1.15), (-.45, 1.75), (-.62, 1.55))])
    return p


def inferno():
    p = Piece("Turret_RemnantInferno", (2, 2))
    shield_foot(p, .72, .72, .26, 8, 22.5, 4, .22, .13)
    plated(p, [(.68, .68, .32), (.60, .60, .78), (.42, .42, .92)], 8, 22.5, thick=.045, gill={(0, 0), (0, 3), (0, 4)})
    turntable(p, .40, .90)
    with p.at(T(0, .10, 0)):
        plated(p, [(.36, .52, 1.02), (.46, .62, 1.12), (.46, .60, 1.42), (.30, .42, 1.56)], 8, 22.5, .012, .035, gill={(1, 3), (1, 0)})
    barrel(p, (0, -.36, 1.28), 0, [(.10, -.10), (.19, -.05, IRON), (.19, .10, STEEL), (.13, .13, IRON), (.12, .46, STEEL), (.17, .50, CHAR), (.21, .74, CHAR), (.22, .76, CHAR), (.18, .76, CHAR), (.17, .50, HOSE)])
    hearth(p, .165, .26, T(0, -.36, 1.28) @ R(90, 0, 0) @ T(0, 0, .74), 5)
    strakes(p, [(.176, .505), (.212, .73)], 12, .030, .014, IRON, 0, T(0, -.36, 1.28) @ R(90, 0, 0))
    collar(p, .192, .025, .06, .014, T(0, -.36, 1.28) @ R(90, 0, 0), 4)
    for k in range(6):         # ribs of the scorched throat
        z = .18 + .045 * k
        with p.at(T(0, -.36, 1.28) @ R(90, 0, 0)):
            p.lathe([(.12, z), (.155, z + .006), (.155, z + .020), (.12, z + .026)], IRON, 20, cap=(False, False))
    for e in (-1, 1):
        drum(p, (e * .52, -.05, 1.22), (e * .52, .62, 1.22), .13, BRONZE, 2)
        p.box((e * .46, .28, 1.22), (.12, .4, .08), IRON, .01)
        p.tube([(e * .52, -.12, 1.22), (e * .44, -.32, 1.20), (e * .20, -.44, 1.24)], .028, STEEL, 9)
        p.cyl((e * .13, -.86, 1.10), (e * .13, -1.05, 1.14), .016, STEEL, 8)
    eye(p, (0, -.52, 1.50), 0, .030)
    p.hull([tuple(c) for z, r in ((0, .80), (.92, .55)) for c in ring(r, r, z, 8, 22.5)])
    p.hull([(x, y, z) for x in (-.6, .6) for y in (-.45, .75) for z in (1.0, 1.55)])
    p.hull([(x, y, z) for x in (-.2, .2) for y in (-1.12, -.45) for z in (1.08, 1.48)])
    return p


def slugger():
    p = Piece("Turret_RemnantSlugger", (1, 1))
    pedestal(p, .34, .62, 4, .10, 8)
    turntable(p, .20, .60)
    plated(p, [(.15, .22, .72), (.20, .30, .78), (.20, .29, .96), (.12, .18, 1.04)], 8, 22.5, .008, .022, split=.2, gill={(1, 3), (1, 0)})
    # Two rails with the coils between them: long for its size.
    for e in (-1, 1):
        lapped(p, [(-1.04, .848), (-.22, .838), (-.20, .860), (-.20, .912), (-.96, .915), (-1.05, .895)], .028, T(e * .042, 0, 0) @ R(0, 0, 90), .010, bolts=((-.28, .876), (-.98, .880)))
        p.tube([(e * .062, -.24, .925), (e * .066, -.50, .930), (e * .060, -.90, .925)], .007, HOSE, 6)
    for i in range(7):
        p.box((0, -.34 - .10 * i, .88), (.13 - .006 * i, .032, .11 - .005 * i), BRONZE if i % 2 else IRON, .006)
    p.box((0, -1.06, .88), (.11, .05, .10), STEEL, .008)
    for e in (-1, 1):      # the brake: a slotted fork round the muzzle
        p.prism([(-1.12, .845), (-1.02, .835), (-1.02, .925), (-1.12, .915), (-1.15, .895), (-1.15, .865)], .020, IRON, T(e * .058, 0, 0) @ R(0, 0, 90), .003)
        p.bolts([(e * .069, -1.05, .855), (e * .069, -1.05, .905)], (e, 0, 0), .007, STEEL)
    slit(p, (0, -.32, .88), (0, -1.0, .88), COLD, .009)
    p.box((0, .33, .86), (.20, .14, .16), IRON, .012)
    eye(p, (0, -.26, 1.00), 0, .024)
    p.cyl((.08, .16, 1.02), (.08, .16, 1.32), .006, STEEL, 6)
    hoses(p, [((.12, .38, .84), (.24, .16, .45))], .018, .08)
    p.hull([tuple(c) for z, r in ((0, .40), (.62, .34)) for c in ring(r, r, z, 8, 22.5)])
    p.hull([(x, y, z) for x in (-.2, .2) for y in (-.3, .4) for z in (.62, 1.05)])
    p.hull([(x, y, z) for x in (-.07, .07) for y in (-1.08, -.3) for z in (.82, .94)])
    return p


rflib.MATS["RC_Milk"] = (1, 1, "box")
rflib.GLOW["RC_Milk"] = ((.30, .44, .42), .5)

PIECES = {f.__name__: f for f in (toxic_spewer, resonance_suppressor, climate_adjuster, defoliator, capsule, beacon, proximity_sensor, countdown, low_shield,
                                  high_shield, node, power_cell, mortar, inferno, slugger)}


def make(name):
    return PIECES[name]()
