"""What the Remnant's war machines share, on top of tools/worker_mechs (kit.py, family.py): faceted armour bolted over a black
frame, splayed walking legs, bird legs, arms, guns. One paint for all: ash white over graphite and bare black steel
(sneed 2026-12-23: slightly whitish, so nobody takes them for the colony's). No bare simple shapes (sneed, same day): a fin is a
`fin`, a clamp a `claw`, a hot mouth a `mouth`; each has layers, a taper, a recess and what holds it on.
Machine frame: x forward, y left, z up, metres.
"""
import math
import re
import bmesh
from mathutils import Matrix, Vector
from kit import AX, MIRROR, Part, R, T, box, cut, cyl, lathe, moved, prism, tube  # noqa: F401
from family import aim, chassis, hoses, joint, limb, piston
from family import pad_foot as _pad_foot
from family import plate_on as _plate_on

PAINT = {
    "armour": dict(scan="PaintedPlaster017", tile=0.7, tint=(184, 181, 173), detail=1.6, rough=0.44, rvar=0.9, paint=1, bump=0.00025),
    "paint2": dict(scan="PaintedPlaster017", tile=0.5, tint=(66, 68, 70), detail=2.2, rough=0.50, rvar=0.9, paint=1, bump=0.0002),
    "frame": dict(scan="Metal046B", tile=0.5, tint=(40, 40, 40), detail=0.9, rough=0.44, rvar=0.8, metal=1, bump=0.00014),
    "steel": dict(scan="Metal032", tile=0.4, tint=(116, 114, 110), detail=0.9, rough=0.36, metal=1, bump=0.00008),
    "gun": dict(scan="Metal012", tile=0.35, tint=(50, 50, 51), detail=0.9, rough=0.38, metal=1, bump=0.00008),
}


def machine(name, wear=0.35, mud=0.4, **more):
    """Its paint is clean and has to look good so; `wear` (0 to 1) is the separate layer of chips, hits and dirt on top (paint.py)."""
    M = chassis(name, dict(PAINT, **more), mud=mud)
    M.layered, M.wear, M.relief = True, wear, 0
    return M


class In(Part):
    """A part seen through a frame of its own: pieces are given in the frame and land in the machine."""
    def __init__(self, part, frame):
        self.p, self.f = part, frame

    def add(self, bm, m=None, mat="armour", smooth=True, sym=False):
        self.p.add(bm, self.f @ (m or Matrix()), mat, smooth, sym)
        return self


def slab(pts, thick, bevel=0.004, clip=0.0, normal=None):
    """A thick plate with that outline (points in order, about flat), standing out along its normal. clip: corners cut by
    that share of the shorter side."""
    P = [Vector(p) for p in pts]
    c = sum(P, Vector()) / len(P)
    n = Vector()
    for a, b in zip(P, P[1:] + P[:1]):
        n += (a - c).cross(b - c)
    n.normalize()
    if normal is not None and n.dot(Vector(normal)) < 0:
        n = -n
        P.reverse()
    if clip:
        Q = []
        for i, p in enumerate(P):
            a, b = P[i - 1] - p, P[(i + 1) % len(P)] - p
            k = clip * min(a.length, b.length)
            Q += [p + a.normalized() * k, p + b.normalized() * k]
        P = Q
    bm = bmesh.new()
    lo = [bm.verts.new(p) for p in P]
    hi = [bm.verts.new(p + n * thick) for p in P]
    bm.faces.new(hi)
    bm.faces.new(lo[::-1])
    for i in range(len(P)):
        j = (i + 1) % len(P)
        bm.faces.new((lo[i], lo[j], hi[j], hi[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    es = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(30)]
    bmesh.ops.bevel(bm, geom=es, offset=min(bevel, thick * .45), offset_type="OFFSET", segments=2, profile=.6, affect="EDGES", clamp_overlap=True)
    return bm


def facet(p, secs, mat="frame", sym=True):
    """A closed angular body: secs = [(x, [(y, z), ...half outline from top middle to bottom middle])], the same count each."""
    bm = bmesh.new()
    rings = []
    for x, o in secs:
        half = [(y, z) for y, z in o]
        full = half + [(-y, z) for y, z in reversed(half) if y > 1e-6]
        rings.append([bm.verts.new((x, y, z)) for y, z in full])
    n = len(rings[0])
    for a, b in zip(rings, rings[1:]):
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new((a[i], a[j], b[j], b[i]))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    es = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(18)]
    bmesh.ops.bevel(bm, geom=es, offset=.004, offset_type="OFFSET", segments=1, profile=.6, affect="EDGES", clamp_overlap=True)
    p.add(bm, None, mat)


def armour(p, secs, cells, thick=0.022, gap=0.008, mat="armour", bolt=0.007, clip=0.08, side=0, lift=0.004, split=0, sink=True):
    """Plates over the faces of a facet body: cells = [(section i, outline j)], each a face between sections i, i+1 and points
    j, j+1. side 1 left, -1 right, 0 both. split: that many plates along x in each cell. Bolts near the corners."""
    for i, j in cells:
        (x0, a), (x1, b) = secs[i], secs[i + 1]
        q = [Vector((x0, *a[j])), Vector((x1, *b[j])), Vector((x1, *b[j + 1])), Vector((x0, *a[j + 1]))]
        ns = max(1, split)
        for k in range(ns):
            u0, u1 = k / ns, (k + 1) / ns
            r = [q[0].lerp(q[1], u0), q[0].lerp(q[1], u1), q[3].lerp(q[2], u1), q[3].lerp(q[2], u0)]
            for s in ((1, -1) if side == 0 else (side,)):
                w = [Vector((v.x, v.y * s, v.z)) for v in r]
                c = sum(w, Vector()) / 4
                mid = Vector((c.x, 0, sum((v[1] for v in a), 0) / len(a)))
                n = (w[1] - w[0]).cross(w[3] - w[0])
                if n.length < 1e-9:
                    n = (w[2] - w[1]).cross(w[3] - w[1])
                n.normalize()
                if n.dot(c - mid) < 0:
                    n = -n
                w = [v + (c - v).normalized() * min(gap * 1.4, (c - v).length * .3) + n * lift for v in w]
                p.add(slab(w, thick, thick * .28, clip, n), None, mat)
                dress(p, w, n, thick, mat, (i * 7 + j * 3 + k * 5 + len(a)) % 11)
                if bolt:
                    f = n.to_track_quat("Z", "Y").to_matrix().to_4x4()
                    for v in w:
                        d = c - v
                        b_ = v + d.normalized() * min(d.length * .3, bolt * 5.5) + n * (thick + bolt * .15)
                        p.bolt(T(*b_) @ f, bolt, bolt * .7)


def endcap(p, sec, way, r=None, plates=True):
    """The flat end of a hull, closed the way a machine's end is: a collar of short plates round an air intake with raked
    blades, a hub, bolts and a drain. sec = one (x, half outline), way = +1 when that end looks forward."""
    x, half = sec
    ring = [Vector((x, y, z)) for y, z in half] + [Vector((x, -y, z)) for y, z in reversed(half) if y > 1e-6]
    c = Vector((x, 0, (half[0][1] + half[-1][1]) / 2))
    small = min((v - c).length for v in ring)
    r = r or small * .56
    t = small * .07
    m = T(*c) @ AX["x" if way > 0 else "-x"]
    if plates:
        n = len(ring)
        for i in range(0, n, 2):  # one plate over two sides of the outline
            a, b, d = ring[i], ring[(i + 1) % n], ring[(i + 2) % n]
            out = [c + (v - c) * .93 for v in (a, b, d)]
            inn = [c + (v - c).normalized() * r * 1.22 for v in (d, b, a)]
            shift = lambda v, o: v + (c - v).normalized().cross(Vector((way, 0, 0))) * o
            out[0], out[2], inn[0], inn[2] = shift(out[0], t * .25), shift(out[2], -t * .25), shift(inn[0], -t * .25), shift(inn[2], t * .25)
            p.add(slab(out + inn, t, t * .2, 0, (way, 0, 0)), None, "armour" if i % 4 == 0 else "paint2")
            mid = (out[1] + inn[1]) / 2 + Vector((way * t, 0, 0))
            p.bolt(T(*mid) @ AX["x" if way > 0 else "-x"], r * .07, r * .05)
    p.add(lathe([(0, 0), (r * .98, 0), (r * .98, .01 * r)], 40), m, "soot")
    p.add(lathe([(r * .92, 0), (r * 1.14, 0), (r * 1.14, t * 1.5), (r * 1.08, t * 1.9), (r * .96, t * 1.9), (r * .92, t * 1.5)], 44), m, "gun")
    for k in range(11):
        p.add(box((r * .72, r * .26, r * .035), r * .008, 1), m @ R("z", 360 / 11 * k) @ T(r * .56, 0, t * .9) @ R("x", 34), "steel" if k % 5 else "castiron")
    p.add(lathe([(0, 0), (r * .26, 0), (r * .26, t * 1.3), (r * .19, t * 1.9), (0, t * 2.0)], 24), m, "gun")
    for k in range(8):
        p.bolt(m @ R("z", 45 * k + 22) @ T(r * 1.02, 0, t * 1.9), r * .045, r * .035)


def lid(p, m, w, h, t, mat="armour", slots=3, latch=True):
    """What makes a bare panel a made thing: a black gasket, a stepped lid with cut corners, slots, screws and a latch. z of m out."""
    q = lambda k, up: [(-w / 2 * k, -h / 2 * k, up), (w / 2 * k, -h / 2 * k, up), (w / 2 * k, h / 2 * k, up), (-w / 2 * k, h / 2 * k, up)]
    p.add(slab(q(1.07, -t * .3), t * .55, t * .08, .16, (0, 0, 1)), m, "soot")
    p.add(slab(q(1.0, 0), t * .7, t * .2, .16, (0, 0, 1)), m, mat)
    for k in range(slots):
        p.add(box((w * .5, h * .045, t * .25), 0), m @ T(0, h * (.24 - .12 * k), t * .68), "soot")
    if latch:
        p.add(box((w * .26, h * .09, t * .5), t * .1, 1), m @ T(0, -h * .28, t * .8), "steel")
    for a in (-1, 1):
        for b in (-1, 1):
            p.bolt(m @ T(a * w * .36, b * h * .36, t * .72), min(w, h) * .045, t * .35, washer=False)


def pad_foot(p, at, L, W, H, toes=3, toe=.45, **more):
    """The family's foot with worked toe caps: a stepped lid and a claw of steel on every toe."""
    _pad_foot(p, at, L, W, H, toes, toe, **more)
    x, y, _ = at
    for k in range(toes):
        u = k - (toes - 1) / 2
        tw, tl = W / toes * .92, L * toe * (1.12 if u == 0 else 1.0)
        m = T(x + L * .10, y + u * W / toes * .95, 0) @ R("z", u * 16)
        tilt = math.degrees(math.atan2(H * .22, tl * .42))
        lid(p, m @ T(tl * .68, 0, H * .52) @ R("y", tilt) @ R("z", 90), tw * .44, tl * .26, H * .045, "paint2", 2, False)
        for s in (-1, 1):
            p.add(prism([(tl * .80, H * .10), (tl * 1.04, H * .02), (tl * 1.02, H * .10), (tl * .90, H * .32), (tl * .80, H * .36)], tw * .13, .002, 1), m @ T(0, s * tw * .24, 0), "steel")


def blade(secs):
    """A blade standing up z: secs = [(z, x front, x back, thickness)], front edge sharp, fattest a third of the way back."""
    bm = bmesh.new()
    rings = []
    for z, a, b, t in secs:
        w = b - a
        rings.append([bm.verts.new((a + w * u, t / 2 * v, z)) for u, v in ((0, .10), (.16, .62), (.36, 1), (.80, .8), (1, .36), (1, -.36), (.80, -.8), (.36, -1), (.16, -.62), (0, -.10))])
    for q, k in zip(rings, rings[1:]):
        for i in range(10):
            bm.faces.new((q[i], q[(i + 1) % 10], k[(i + 1) % 10], k[i]))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def fin(p, m, w, h, t=None, sweep=.35, mat="armour", twin=True, foot=True):
    """A swept fin, z of m up and x forward: a bracket bolted down with two cheeks, a curved tapering blade with a steel cutting
    edge, a slot cut through it and a rib along its back, and a shorter second blade lapped over each side."""
    t = t or w * .20
    b_ = min(h, 1.3 * w)                              # the shoe goes by the blade's width, not by how tall it is
    lean = lambda u: -h * sweep * u ** 1.7            # how far back the blade has bent at that height
    wide = lambda u: w * (1 - .82 * u ** 1.25)
    pts = lambda u, k: Vector((lean(u) + wide(u) * k, 0, h * u))   # k .5 the front edge, -.5 the back
    core = blade([(h * u, pts(u, .5).x, pts(u, -.5).x, t * (1 - .72 * u)) for u in [i / 9 for i in range(10)]])
    slot = [pts(.26, .06), pts(.26, -.20), pts(.60, -.16), pts(.64, .02)]
    hole = prism([(v.x, v.z) for v in slot], t * 3, min(w * .02, .004), 1)
    p.add(cut(core, [hole]), m, mat)
    # the cutting edge: a steel strip let into the front, broken by two notches
    for u0, u1 in ((.10, .40), (.43, .72), (.75, .985)):
        e = blade([(h * u, pts(u, .53).x, pts(u, .36).x, t * .62 * (1 - .62 * u)) for u in [u0 + (u1 - u0) * i / 3 for i in range(4)]])
        p.add(e, m, "steel")
    # a rib up the back edge and a frame round the slot
    p.add(tube([tuple(pts(u, -.47)) for u in (.06, .25, .45, .65, .82)], t * .24, 7, 2), m, "gun")
    for s in (-1, 1):
        y = lambda u: s * t * .5 * (1 - .72 * u)
        if twin:  # the lapped second blade: shorter, set back, held off by spacers
            o = [(.03, .34), (.03, -.40), (.30, -.42), (.47, -.38), (.34, -.12), (.20, .20)]
            q = [pts(u, k) + Vector((0, y(u) + s * t * .10, 0)) for u, k in o]
            p.add(slab(q, t * .26, t * .08, .05, (0, s, 0)), m, "paint2" if mat == "armour" else "armour")
            for u, k in ((.10, .20), (.10, -.28), (.31, -.30)):
                p.bolt(m @ T(*(pts(u, k) + Vector((0, y(u) + s * t * .36, 0)))) @ AX["y" if s > 0 else "-y"], t * .17, t * .16)
        for k in range(3):  # raised strakes above it, following the bend
            u0, u1 = .52 + .10 * k, .72 + .09 * k
            q = [pts(u0, -.26 + .13 * k), pts(u0, -.31 + .13 * k), pts(u1, -.31 + .13 * k), pts(u1, -.26 + .13 * k)]
            q = [v + Vector((0, y(v.z / h) * .72, 0)) for v in q]
            p.add(slab(q, t * .12, t * .03, 0, (0, s, 0)), m, "gun")
        if foot:  # the bracket's cheek: a stepped lug with a pin through it
            q = [(-.60, -.10), (.56, -.10), (.50, .10), (.26, .19), (-.02, .24), (-.40, .17), (-.60, .06)]
            p.add(prism([(a * w, b * b_) for a, b in q], t * .42, t * .09, 2), m @ T(0, s * t * .86, 0), "gun")
            for a, b in ((.30, .05), (-.36, .05)):
                p.add(lathe([(0, 0), (t * .34, 0), (t * .34, t * .12), (t * .26, t * .22), (t * .14, t * .22), (t * .11, t * .12), (0, t * .12)], 12), m @ T(a * w, s * t * 1.06, b * b_) @ AX["y" if s > 0 else "-y"], "steel")
    if foot:
        p.add(box((w * 1.36, t * 2.9, b_ * .09), t * .16, 2), m @ T(-w * .02, 0, -b_ * .055), "frame")
        for a in (-1, 1):
            for b in (-1, 1):
                p.bolt(m @ T(a * w * .60, b * t * 1.20, -b_ * .008), t * .17, t * .16)


def claw(p, m, L, w, d, tip=.55):
    """One jaw of a clamp round a hot mouth. x of m runs along the mouth's axis, z away from it, y across; z 0 is the ring it grips.
    A forked lug and pin at the back, a tapering arm with a cooling pipe in its channel, a split armour cover with a stepped nose,
    a ram, and a toothed shoe of cast iron on the hot side."""
    at = lambda x, z: (x * L, z * d)
    p.add(prism([at(-.02, .10), at(.50, .12), at(.86, -.05), at(1.0, -.42), at(.93, -.50), at(.76, -.30), at(.48, -.16), at(-.02, -.12)], w * .50, w * .05, 2), m, "frame")
    for s in (-1, 1):  # the lug, its pin and the ram beside the arm
        p.add(prism([at(-.13, -.35), at(.12, -.35), at(.10, .18), at(.02, .38), at(-.08, .38), at(-.13, .10)], w * .13, w * .02, 2), m @ T(0, s * w * .36, 0), "gun")
        p.add(prism([at(.20, .02), at(.52, .05), at(.80, -.12), at(.70, -.20), at(.48, -.08), at(.20, -.10)], w * .07, w * .015, 1), m @ T(0, s * w * .285, 0), "paint2")
        for x, z in ((.26, -.035), (.46, -.02), (.66, -.11)):
            p.bolt(m @ T(x * L, s * w * .322, z * d) @ AX["y" if s > 0 else "-y"], w * .032, w * .03)
        p.add(lathe([(0, 0), (w * .055, 0), (w * .055, L * .20), (w * .075, L * .21), (w * .075, L * .235), (w * .034, L * .24), (w * .034, L * .42), (0, L * .42)], 14), m @ T(-.02 * L, s * w * .40, .52 * d) @ R("y", 104), "steel")
    p.add(cyl(w * .07, w * 1.02, w * .012, 18), m @ T(-.02 * L, 0, .05 * d) @ AX["y"], "steel")
    for s in (-1, 1):
        p.add(lathe([(0, 0), (w * .12, 0), (w * .12, w * .04), (w * .09, w * .06), (w * .05, w * .06), (w * .04, w * .03), (0, w * .03)], 6), m @ T(-.02 * L, s * w * .425, .05 * d) @ AX["y" if s > 0 else "-y"], "gun", smooth=False)
    # the cover: two plates with a gap, each narrower toward the nose, over a black bed
    a, b, c = w * .5, w * .44, w * .30
    top = lambda x: (.24 if x < .5 else .24 - .36 * ((x - .5) / .36) ** 1.5) * d
    P = lambda x, y, up=0.0: (x * L, y, top(x) + up * d)
    p.add(slab([P(.14, a * .9), P(.50, b * .92), P(.50, -b * .92), P(.14, -a * .9)], d * .12, d * .03, .08, (0, 0, 1)), m, "armour")
    p.add(slab([P(.535, b * .90), P(.80, c), P(.80, -c), P(.535, -b * .90)], d * .13, d * .03, .10, (.5, 0, 1)), m, "armour")
    p.add(slab([P(.20, a * .48, .12), P(.42, b * .42, .12), P(.42, -b * .42, .12), P(.20, -a * .48, .12)], d * .07, d * .02, .16, (0, 0, 1)), m, "paint2")
    for y in (-1, 0, 1):
        p.add(box((L * .13, w * .05, d * .05), 0), m @ T(.31 * L, y * w * .10, top(.3) + d * .185), "soot")
    for x, y in ((.18, .74), (.46, .70), (.57, .62), (.74, .46)):
        for s in (-1, 1):
            p.bolt(m @ T(x * L, s * y * a, top(x) + d * .13), w * .034, w * .035)
    # the nose: a forked steel tooth with a slot, and the shoe with its grooves
    for s in (-1, 1):
        p.add(prism([at(.80, .02), at(.90, -.10), at(1.06, -.50), at(1.05, -.62), at(.97, -.58), at(.80, -.28)], w * .17, w * .02, 2), m @ T(0, s * w * .125, 0), "steel")
    p.add(cyl(w * .035, w * .46, w * .008, 12), m @ T(.90 * L, 0, -.25 * d) @ AX["y"], "gun")
    p.add(prism([at(.24, -.13), at(.50, -.17), at(.80, -.34), at(.90, -.50), at(.84, -.56), at(.70, -.44), at(.48, -.30), at(.24, -.25)], w * .72, w * .03, 1), m, "castiron")
    for k in range(6):
        x = .30 + .09 * k
        z = -.24 - .30 * max(0, (x - .46) / .36) ** 1.4
        p.add(box((L * .028, w * .76, d * .07), w * .01, 1), m @ T(x * L, 0, z * d) @ R("y", 0 if x < .5 else 26), "castiron")


def mouth(p, m, r, depth, bars=6, coils=3):
    """What lies in a hot mouth of radius r, z of m looking out, the grille at z 0: heat tiles round the wall, coils, an inner ring of
    raked vanes, a cracked glowing heart far back (surface "glow": paint.py's `heat` lights it from the middle) and a cast grating."""
    n = 18
    for row, (z, k) in enumerate(((-.16, .98), (-.42, .90), (-.66, .80))):   # tiles in three staggered rows, a gap round each
        for i in range(n):
            a = 360 / n * (i + .5 * (row % 2))
            p.add(box((r * .055, r * k * 6.283 / n * .86, depth * .22), r * .012, 1), m @ R("z", a) @ T(r * k, 0, z * depth) @ R("y", -14), "castiron" if (i * 5 + row * 3) % 7 else "soot")
    for i in range(coils):
        z, k = -(.30 + .26 * i) * depth, .86 - .10 * i
        p.add(tube([(r * k * math.cos(math.tau * j / 28), r * k * math.sin(math.tau * j / 28), z) for j in range(29)], r * .030, 8, 1), m, "glow" if i == coils - 1 else "gun")
    k = .60
    p.add(lathe([(r * k, -.84 * depth), (r * (k + .10), -.84 * depth), (r * (k + .12), -.72 * depth), (r * (k + .06), -.60 * depth), (r * k, -.62 * depth), (r * k, -.84 * depth)], 48), m, "gun")
    for i in range(16):
        p.add(box((r * .34, r * .035, depth * .16), r * .008, 1), m @ R("z", 22.5 * i) @ T(r * .47, 0, -.70 * depth) @ R("x", 34), "castiron")
    p.add(lathe([(0, -.66 * depth), (r * .12, -.67 * depth), (r * .26, -.72 * depth), (r * .40, -.82 * depth), (r * .62, -.90 * depth), (r * .82, -.96 * depth), (r * .82, -1.0 * depth), (0, -1.0 * depth)], 56), m, "glow")
    # the grating: curved bars of cast iron, thick at the rim, two rings and a bolted hub, standing clear of the heart
    for i in range(bars):
        a = math.tau * i / bars
        q = [(1.0, 0.0, -.06), (.78, .10, .02), (.52, .16, .07), (.28, .14, .10), (.10, .05, .11)]
        pts = [(r * (u * math.cos(a) - v * math.sin(a)), r * (u * math.sin(a) + v * math.cos(a)), z * depth) for u, v, z in q]
        p.add(tube(pts, r * .034, 8, 4), m, "castiron")
        p.add(tube([(x, y, z + r * .026) for x, y, z in pts[:4]], r * .016, 6, 4), m, "steel")
        p.add(box((r * .13, r * .17, r * .09), r * .015, 2), m @ R("z", math.degrees(a)) @ T(r * .97, 0, -.04 * depth), "gun")
        p.bolt(m @ R("z", math.degrees(a)) @ T(r * .97, 0, -.04 * depth + r * .05), r * .030, r * .025)
    for k, z in ((.70, .025), (.42, .075)):
        p.add(lathe([(r * (k - .028), z * depth - r * .02), (r * (k + .028), z * depth - r * .02), (r * (k + .02), z * depth + r * .026), (r * (k - .02), z * depth + r * .026), (r * (k - .028), z * depth - r * .02)], 48), m, "castiron")
    p.add(lathe([(0, .05 * depth), (r * .13, .05 * depth), (r * .15, .08 * depth), (r * .15, .12 * depth), (r * .11, .15 * depth), (r * .07, .15 * depth), (r * .06, .13 * depth), (0, .13 * depth)], 24), m, "gun")
    for i in range(6):
        p.bolt(m @ R("z", 60 * i) @ T(r * .092, 0, .152 * depth), r * .014, r * .014, washer=False)


def plate_on(p, a, b, w, side, off, thick=0.010, t0=0.12, t1=0.88, bulge=0.012, mat="armour", clip=0.3, wrap=0.0, slot=True, **more):
    """The family's limb plate, with a second layer on it: a stepped inner panel, a stiffener and its screws, or a louvre when dark."""
    _plate_on(p, a, b, w, side, off, thick, t0, t1, bulge, mat, clip=clip, wrap=wrap, slot=slot, **more)
    a, b, s = Vector(a), Vector(b), Vector(side).normalized()
    z = (b - a).normalized()
    s = (s - z * s.dot(z)).normalized()
    y = z.cross(s)
    L, span = (b - a).length, t1 - t0
    if span * L < w * .7:
        return
    m = Matrix((y, z, s)).transposed().to_4x4()
    m.translation = a + z * L * (t0 + span * .60) + s * (off + bulge * .80 - wrap * .10)
    h = L * span
    if mat == "armour":  # an inner panel with cut corners, a dark seam round it, and a ridge down to the foot of the plate
        q = lambda k, up: [(-w * .19 * k, -h * .17 * k, up), (w * .19 * k, -h * .17 * k, up), (w * .14 * k, h * .20 * k, up), (-w * .14 * k, h * .20 * k, up)]
        p.add(slab(q(1.10, -thick * .3), thick * .34, thick * .05, .16, (0, 0, 1)), m, "soot")
        p.add(slab(q(1.0, 0), thick * .5, thick * .14, .16, (0, 0, 1)), m, "armour")
        for i in (-1, 1):
            p.bolt(m @ T(i * w * .125, -h * .125, thick * .52), min(w * .035, .012), min(w * .03, .010), washer=False)
            p.bolt(m @ T(i * w * .085, h * .15, thick * .52), min(w * .035, .012), min(w * .03, .010), washer=False)
        for i in range(3):
            p.add(box((w * (.18 - .03 * i), h * .010 + .001, thick * .2), 0), m @ T(0, h * (.03 - .035 * i), thick * .47), "soot")
    else:
        for i in range(4):
            p.add(box((w * .46, h * .018, thick * .7), 0), m @ T(0, h * (.045 * i - .09), 0) @ R("x", 30), "gun")
        p.add(prism([(-w * .06, 0), (w * .06, 0), (w * .035, thick * .7), (-w * .035, thick * .7)], h * .34, thick * .1, 1), m @ T(0, -h * .34, -thick * .1), mat)
        for i in (-1, 1):
            p.bolt(m @ T(0, -h * .34 + i * h * .13, thick * .62), min(w * .04, .010), min(w * .035, .008), washer=False)


def dress(p, w, n, thick, mat, pick):
    """The second look at a plate: what is bolted, cut or let into it, picked by where the plate sits (the same on both sides).
    A raised patch, a row of slots, a filler cap, a stiffening bar, a small louvre, or nothing: no two neighbours alike."""
    c = sum(w, Vector()) / 4
    u = ((w[1] + w[2]) / 2 - (w[0] + w[3]) / 2)
    v = ((w[3] + w[2]) / 2 - (w[0] + w[1]) / 2)
    lu, lv = u.length, v.length
    if min(lu, lv) < thick * 4:
        return
    u.normalize()
    v = n.cross(u) if n.cross(u).dot(v) > 0 else -n.cross(u)
    m = Matrix((u, v, n)).transposed().to_4x4()
    if m.determinant() < 0:
        m = Matrix((u, -v, n)).transposed().to_4x4()
    m.translation = c + n * thick
    d = min(lu, lv)
    other = "paint2" if mat == "armour" else "armour"
    if pick in (0, 6):
        p.add(slab([(-lu * .26, -lv * .2, 0), (lu * .26, -lv * .2, 0), (lu * .2, lv * .2, 0), (-lu * .2, lv * .2, 0)], thick * .45, thick * .15, .2, (0, 0, 1)), m, other)
        for s in (-1, 1):
            p.bolt(m @ T(s * lu * .17, 0, thick * .5), d * .022, d * .02, washer=False)
    elif pick in (1, 7):
        for k in range(4):
            p.add(box((lu * .34, lv * .028, thick * .22), 0), m @ T(0, (k - 1.5) * lv * .085, thick * .02), "soot")
    elif pick in (2, 9):
        r = d * .13
        p.add(lathe([(0, r * .1), (r * .75, r * .1), (r * .8, r * .22), (r, r * .22), (r * 1.08, 0), (0, -.001)], 20), m @ T(lu * .12, -lv * .05, 0), "gun")
        p.add(box((r * 1.1, r * .22, r * .16), r * .04, 1), m @ T(lu * .12, -lv * .05, r * .16), "steel")
    elif pick in (3, 8):
        for s in (-1, 1):
            p.add(prism([(-lu * .30, 0), (lu * .30, 0), (lu * .24, thick * .55), (-lu * .24, thick * .55)], lv * .06, thick * .1, 1), m @ T(0, s * lv * .16, 0), mat)
    elif pick == 4:
        p.add(box((lu * .4, lv * .3, thick * .5), thick * .1, 1), m, "gun")
        for k in range(5):
            p.add(box((lu * .36, lv * .035, thick * .3), 0), m @ T(0, (k - 2) * lv * .055, thick * .3) @ R("x", 35), "steel")


def walking_leg(M, key, hip, yaw, knee, ankle, w=.10, foot=(.34, .26, .13, 3), mats=("armour", "paint2"), parent="Hips", shed=.5, thick=.018, spike=0.0, ram=True, pins=(.22, .30)):
    """A splayed leg: knee and ankle as (outward, up) from the ground under the hip, in the plane turned by yaw. w: its width
    at the hip. Parts Thigh<key>, Shin<key>, Foot<key>, Shed_Thigh<key>, Shed_Shin<key>, rams."""
    F = T(hip[0], hip[1], 0) @ R("z", yaw)
    h, k, a = (0, 0, hip[2]), (knee[0], 0, knee[1]), (ankle[0], 0, ankle[1])
    at = lambda v: tuple(F @ Vector(v))
    th = M.part("Thigh" + key, hip, parent)
    q = In(th, F)
    joint(q, h, w * .62, w * 1.55, bolts=8)
    d = (Vector(k) - Vector(h)).normalized()
    limb(q, tuple(Vector(h) + d * w * .4), tuple(Vector(k) - d * w * .35), w * .95, w * .78, w * 1.25, w * .95, b_=.008)
    joint(q, k, w * .50, w * 1.35, bolts=6)
    up = Vector((-d.z, 0, d.x)) if d.x >= 0 else Vector((d.z, 0, -d.x))
    sp = M.part("Shed_Thigh" + key, at(Vector(h).lerp(Vector(k), .5) + up * w * .6), "Thigh" + key, shed=shed)
    plate_on(In(sp, F), h, k, w * 1.55, up, w * .66, thick, .16, .90, w * .16, mats[0], clip=.28, wrap=w * .28)
    for s in (-1, 1):
        plate_on(q, h, k, w * .95, (0, s, 0), w * .52, thick * .6, .24, .78, w * .05, mats[1], clip=.25, slot=False)
    hoses(q, [tuple(Vector(h) + Vector((w * .1, w * .5, -w * .5))), tuple(Vector(h).lerp(Vector(k), .4) - up * w * .85 + Vector((0, w * .3, 0))), tuple(Vector(h).lerp(Vector(k), .8) - up * w * .7 + Vector((0, w * .3, 0)))], w * .055, 2)
    sn = M.part("Shin" + key, at(k), "Thigh" + key)
    q = In(sn, F)
    e = (Vector(a) - Vector(k)).normalized()
    out = Vector((-e.z, 0, e.x))
    limb(q, tuple(Vector(k) + e * w * .35), tuple(Vector(a) - e * w * .25), w * .85, w * .60, w * 1.05, w * .70, b_=.008)
    joint(q, a, w * .40, w * 1.05, bolts=5)
    sp = M.part("Shed_Shin" + key, at(Vector(k).lerp(Vector(a), .45) + out * w * .6), "Shin" + key, shed=shed * .6)
    plate_on(In(sp, F), k, a, w * 1.55, out, w * .64, thick, .02, .40, w * .22, mats[0], clip=.30, wrap=w * .36)
    plate_on(In(sp, F), k, a, w * 1.30, out, w * .56, thick, .36, .66, w * .18, mats[0], clip=.22, wrap=w * .30)
    plate_on(In(sp, F), k, a, w * 1.05, out, w * .48, thick * .8, .70, .90, w * .12, mats[1], clip=.30, wrap=w * .20, slot=False)
    for t in (.30, .68):  # bands with a clamp, and a small box of valves on the inside
        c = Vector(k).lerp(Vector(a), t)
        q.add(moved(cyl(w * .56, w * .20, w * .04, 8), Matrix()), T(*c) @ e.to_track_quat("Z", "Y").to_matrix().to_4x4(), "gun")
        q.add(box((w * .5, w * .62, w * .42), w * .05, 2), T(*(c - out * w * .52)) @ e.to_track_quat("Z", "Y").to_matrix().to_4x4() @ R("z", 90), "frame")
        for s in (-1, 1):
            q.bolt(T(*(c + Vector((0, s * w * .57, 0)))) @ AX["y" if s > 0 else "-y"], w * .09, w * .07)
    for s in (-1, 1):
        plate_on(q, k, a, w * .80, (0, s, 0), w * .46, thick * .6, .20, .80, w * .05, mats[1], clip=.3, slot=False)
    if spike:  # a knee fin, swept back over the leg
        fin(q, T(*k) @ R("y", 12) @ T(0, 0, w * .53), w * .84, spike * 1.25, w * .17, .42)
    if ram:
        piston(M, f"Pist_Knee{key}_1", "Thigh" + key, at(Vector(h).lerp(Vector(k), pins[0]) - up * w * .78), "Shin" + key, at(Vector(k).lerp(Vector(a), pins[1]) - out * w * .72), w * .16)
    ft = M.part("Foot" + key, at(a), "Shin" + key)
    L, W, H, toes = foot
    pad_foot(In(ft, F), (a[0], 0, 0), L, W, H, toes, .55)
    c = F @ Vector((a[0], 0, 0))
    M.part("Foot_" + key, (c.x, c.y, 0), "Foot" + key)
    M.legs[key] = dict(bones=("Thigh" + key, "Shin" + key, "Foot" + key), toe=(c.x, c.y, 0), heel=(c.x, c.y, 0))


def same_leg(M, src, dst, m):
    """Another leg: every part of leg src placed by m, same mesh and texture."""
    at = lambda v: tuple(m @ Vector(v))
    up = lambda n: n.replace(src, dst) if n else n
    for n in [n for n in M.parts if re.match(r"(Thigh|Shin|Foot_?|Shed_Thigh|Shed_Shin|Pist_Knee)" + src, n)]:
        p = M.parts[n]
        info = {k: (tuple(at(v) for v in x) if k == "ram" else x) for k, x in p.info.items()}
        if n.startswith("Foot_"):
            M.part(up(n), at(p.pivot), up(p.parent))
        else:
            M.like(up(n), n, m, at(p.pivot), up(p.parent), **info)
    q = M.legs[src]
    M.legs[dst] = dict(bones=tuple(up(b) for b in q["bones"]), toe=at(q["toe"]), heel=at(q["heel"]))


def around(hip0, yaw0, hip1, yaw1):
    """The move taking a leg at hip0 facing yaw0 to hip1 facing yaw1 (same height)."""
    return T(hip1[0], hip1[1], 0) @ R("z", yaw1 - yaw0) @ T(-hip0[0], -hip0[1], 0)


def bird_leg(M, hip, knee, hock, ankle, w=.07, foot=(.30, .17, .10, 2), thick=.012, mats=("armour", "paint2"), shed=.4, spur=0.0):
    """A left leg that bends back like a bird's: knee forward, hock behind, long foot bone. All points (x, y, z)."""
    h, k, c, a = [Vector(v) for v in (hip, knee, hock, ankle)]
    th = M.part("ThighL", hip, "Hips")
    joint(th, hip, w * .85, w * 1.35, bolts=7)
    d = (k - h).normalized()
    limb(th, tuple(h + d * w * .5), tuple(k - d * w * .4), w * .95, w * .75, w * 1.45, w * 1.0)
    joint(th, knee, w * .62, w * 1.35, bolts=6)
    pt = M.part("Shed_ThighL", tuple(h.lerp(k, .5) + Vector((w, 0, 0))), "ThighL", shed=shed + .3)
    plate_on(pt, h, k, w * 1.5, (1, 0, .2), w * .78, thick, .10, .86, w * .20, mats[0], wrap=w * .30)
    plate_on(th, h, k, w * 1.15, (0, 1, 0), w * .54, thick * .8, .20, .84, w * .08, mats[1])
    sn = M.part("ShinL", knee, "ThighL")
    e = (c - k).normalized()
    limb(sn, tuple(k + e * w * .3), tuple(c - e * w * .25), w * .85, w * .62, w * 1.05, w * .75)
    joint(sn, hock, w * .50, w * 1.15, bolts=5)
    ps = M.part("Shed_ShinL", tuple(k.lerp(c, .5) + Vector((w * .6, 0, w * .4))), "ShinL", shed=shed)
    plate_on(ps, k, c, w * 1.3, (.7, 0, .7), w * .60, thick, .02, .82, w * .18, mats[0], wrap=w * .26)
    plate_on(sn, k, c, w * .85, (0, 1, 0), w * .47, thick * .7, .18, .84, w * .05, mats[1], slot=False)
    mt = M.part("MetaL", hock, "ShinL")
    g = (a - c).normalized()
    limb(mt, tuple(c + g * w * .25), tuple(a - g * w * .15), w * .72, w * .55, w * .85, w * .62)
    joint(mt, ankle, w * .40, w * 1.0, bolts=5)
    plate_on(mt, c, a, w * 1.0, (1, 0, 0), w * .48, thick, .06, .86, w * .14, mats[0], wrap=w * .20)
    if spur:
        fin(mt, T(*hock) @ R("y", 205) @ T(0, 0, w * .46) @ R("z", 180), w * .72, spur * 1.15, w * .16, .45)
    hoses(sn, [tuple(k + Vector((-w * .7, 0, w * .3))), tuple(k.lerp(c, .4) + Vector((-w * .5, 0, -w * .9))), tuple(k.lerp(c, .85) + Vector((-w * .1, 0, -w * .7)))], w * .08, 2)
    piston(M, "Pist_KneeL_1", "ThighL", tuple(h.lerp(k, .15) + Vector((-w * .95, 0, 0))), "ShinL", tuple(k.lerp(c, .42) + Vector((-w * .25, 0, -w * .55))), w * .15)
    piston(M, "Pist_HockL_1", "ShinL", tuple(k.lerp(c, .45) + Vector((w * .55, w * .2, w * .30))), "MetaL", tuple(c.lerp(a, .45) + Vector((w * .55, w * .2, 0))), w * .11)
    ft = M.part("FootL", ankle, "MetaL")
    pad_foot(ft, (ankle[0], ankle[1], 0), foot[0], foot[1], foot[2], foot[3], .60)
    M.part("Foot_L", (ankle[0] + .03, ankle[1], 0), "FootL")
    L = foot[0]
    return dict(bones=("Thigh", "Shin", "Meta", "Foot"), toe=(ankle[0] + L * .72, 0, 0), heel=(ankle[0] - L * .42, 0, 0))


def arm(M, sh, el, wr, w=.05, thick=.010, mats=("armour", "paint2"), pauldron=1.0, shed=.6):
    """A left arm: shoulder, elbow, wrist. The hand is the machine's own (HandL)."""
    s, e, q = [Vector(v) for v in (sh, el, wr)]
    u = M.part("UpperArmL", sh, "Torso")
    joint(u, sh, w * 1.0, w * 1.5, bolts=7)
    d = (e - s).normalized()
    limb(u, tuple(s + d * w * .6), tuple(e - d * w * .35), w * .95, w * .8, w * 1.2, w * .95)
    joint(u, el, w * .68, w * 1.35, bolts=5)
    plate_on(u, s, e, w * 1.2, (-.3, 1, 0), w * .62, thick * .8, .30, .86, w * .10, mats[1], wrap=w * .14)
    if pauldron:
        k = pauldron * w
        p = M.part("Shed_PauldronL", (sh[0], sh[1] + k * .6, sh[2] + k), "UpperArmL", shed=shed)
        c = Vector(sh)
        out = [(-2.1, -.2, 1.0), (1.9, -.2, 1.25), (2.3, 1.1, .9), (1.6, 1.9, -.6), (-1.5, 1.9, -.9), (-2.6, 1.0, .5)]
        top = [(-1.0, .1, 1.75), (1.0, .1, 1.85), (1.25, .8, 1.45), (.8, 1.75, .15), (-.8, 1.75, 0), (-1.3, .8, 1.3)]
        V = lambda t: c + Vector(t) * k * .9
        p.add(slab([V(t) for t in top], thick, thick * .3, .06, (0, .6, 1)), None, mats[0])
        for i in range(6):
            j = (i + 1) % 6
            o = [V(out[i]), V(out[j]), V(top[j]), V(top[i])]
            m = sum(o, Vector()) / 4
            o = [v.lerp(m, .05) for v in o]
            p.add(slab(o, thick, thick * .3, .05, m - c), None, mats[0] if i % 3 else mats[1])
            f = (m - c).normalized().to_track_quat("Z", "Y").to_matrix().to_4x4()
            p.bolt(T(*(m + (m - c).normalized() * thick)) @ f, w * .10, w * .08)
        p.add(cyl(k * .45, k * 1.6, .004, 14), T(*(c + Vector((0, k * .7, k * .5)))) @ AX["y"], "gun")
    a = M.part("ForearmL", el, "UpperArmL")
    g = (q - e).normalized()
    limb(a, tuple(e + g * w * .3), tuple(q - g * w * .2), w * .95, w * .75, w * 1.15, w * .9)
    joint(a, wr, w * .55, w * 1.2, bolts=5)
    plate_on(a, e, q, w * 1.45, (0, .35, 1) if abs(g.x) > .5 else (.9, .3, 0), w * .62, thick, .08, .90, w * .16, mats[0], wrap=w * .24)
    plate_on(a, e, q, w * .95, (0, 1, 0), w * .52, thick * .8, .2, .82, w * .08, mats[1], slot=False)
    hoses(a, [tuple(e + Vector((-w * .8, -w * .3, w * .7))), tuple(e + Vector((-w * 1.1, -w * .3, -w * .1))), tuple(e.lerp(q, .35) + Vector((-w * .1, -w * .3, -w * .85))), tuple(e.lerp(q, .8) + Vector((0, -w * .3, -w * .6)))], w * .09, 2)
    piston(M, "Pist_ElbowL_1", "UpperArmL", tuple(s.lerp(e, .28) + Vector((w * .85, 0, 0))), "ForearmL", tuple(e.lerp(q, .38) + Vector((w * .1, 0, w * .55))), w * .17)


def bird_pair(M, leg):
    """Both legs and arms of a two-legged machine to the solver, once the right side is mirrored."""
    y = abs(M.parts["FootL"].pivot.y)
    M.legs = {s: dict(bones=tuple(b + s for b in leg["bones"]), toe=(leg["toe"][0], k * y, 0), heel=(leg["heel"][0], k * y, 0)) for s, k in (("L", 1), ("R", -1))}


def barrel(p, at, r, L, mat="gun", rings=4, brake=True, shroud=0.0, n=24, heat=None):
    """A gun barrel along x from `at`: stepped, ringed, with a slotted brake and a real bore. Returns the muzzle point."""
    pr = [(0, 0), (r * 1.6, 0), (r * 1.7, r * .2), (r * 1.7, L * .10), (r * 1.35, L * .12), (r * 1.25, L * .3), (r, L * .32), (r * .95, L - r * 4.5)]
    if brake:
        pr += [(r * 1.35, L - r * 4.3), (r * 1.42, L - r * 4), (r * 1.42, L - r * .3), (r * 1.3, L)]
    else:
        pr += [(r * .95, L - r * .3), (r * .88, L)]
    pr += [(r * .62, L), (r * .58, L - r * 2.4), (0, L - r * 2.4)]
    p.add(lathe(pr, n), T(*at) @ AX["x"], mat)
    for k in range(rings):
        x = L * (.36 + .34 * k / max(1, rings - 1))
        p.add(lathe([(r * .9, -r * .28), (r * 1.22, -r * .22), (r * 1.22, r * .22), (r * .9, r * .28)], n), T(at[0] + x, at[1], at[2]) @ AX["x"], "steel")
    if brake:
        for k in range(6):
            p.add(box((r * 1.5, r * .5, r * .16), 0), T(at[0] + L - r * 2.1, at[1], at[2]) @ R("x", 60 * k) @ T(0, 0, r * 1.40), "soot")
    if shroud:
        for k in range(3):
            p.add(box((L * .42, r * 1.1, shroud), .003, 2), T(at[0] + L * .34, at[1], at[2]) @ R("x", 120 * k) @ T(0, 0, r * 1.7), "armour")
    return (at[0] + L, at[1], at[2])


def fins(p, m, w, h, n, d, mat="gun"):
    """A block of cooling fins, z of m out."""
    p.add(box((w, h, d * .35), .004, 1), m @ T(0, 0, d * .17), mat)
    for k in range(n):
        p.add(box((w * .94, h / n * .38, d), .0015, 1), m @ T(0, (k + .5) / n * h - h / 2, d * .5), mat)


def redeye(p, m, r):
    """A hooded sensor: machined socket, dark glass, a hot red heart. z of m looks out."""
    from family import eye
    eye(p, m, r)
    p.add(prism([(-r * 1.6, 0), (r * 1.6, 0), (r * 1.25, r * .7), (-r * 1.25, r * .7)], r * 1.1, r * .08, 1), m @ T(0, r * 1.45, r * .15) @ R("x", 0) @ AX["-y"], "gun")
