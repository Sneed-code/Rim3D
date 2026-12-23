"""What the Remnant's war machines share, on top of tools/worker_mechs (kit.py, family.py): faceted armour bolted over a black
frame, splayed walking legs, bird legs, arms, guns. One paint for all: ash white over graphite and bare black steel,
burnt and rained on (sneed 2026-12-23: slightly whitish, so nobody takes them for the colony's).
Machine frame: x forward, y left, z up, metres.
"""
import math
import re
import bmesh
from mathutils import Matrix, Vector
from kit import AX, MIRROR, Part, R, T, box, cyl, lathe, moved, prism, tube  # noqa: F401
from family import aim, chassis, hoses, joint, limb, pad_foot, piston, plate_on

PAINT = {
    "armour": dict(scan="PaintedMetal009", tile=0.8, tint=(182, 178, 167), detail=0.8, rough=0.46, rvar=0.9, paint=1, bump=0.00022),
    "paint2": dict(scan="PaintedMetal004", tile=0.7, tint=(66, 68, 70), detail=0.8, rough=0.55, rvar=0.8, paint=1, bump=0.0002),
    "frame": dict(scan="Metal046B", tile=0.5, tint=(40, 40, 40), detail=0.9, rough=0.44, rvar=0.8, metal=1, bump=0.00014),
    "steel": dict(scan="Metal032", tile=0.4, tint=(116, 114, 110), detail=0.9, rough=0.36, metal=1, bump=0.00008),
    "gun": dict(scan="Metal012", tile=0.35, tint=(50, 50, 51), detail=0.9, rough=0.38, metal=1, bump=0.00008),
}


def machine(name, chips=0.05, mud=0.4, dirt=0.9, **more):
    return chassis(name, dict(PAINT, **more), mud=mud, chips=chips, dirt=dirt)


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
    if spike:  # a knee spur
        q.add(prism([(-w * .4, 0), (w * .45, 0), (w * .30, spike * .35), (-w * .15, spike)], w * .34, .006, 2), T(*k) @ R("y", 18) @ T(0, 0, w * .42), "steel")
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
        mt.add(prism([(-w * .35, w * .2), (w * .30, w * .2), (-w * .05, -spur * .4), (-w * .6, -spur)], w * .30, .005, 2), T(*hock) @ R("y", 200), "steel")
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
