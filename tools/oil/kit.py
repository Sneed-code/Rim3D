"""Oil works: helpers the pieces share (runs inside Blender). Metres, floor at 0, front towards -Y.

Built on the robotics facility's modelling library (tools/robotics/rflib.py): same shapes, same shared materials, plus a few
of our own (OI_*). A sim cell (cx, cy) of a w x h building lies at x = cx + 0.5 - w/2, y = -(cy + 0.5 - h/2) here.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "robotics"))
import rflib  # noqa: E402
from rflib import R, T, Piece  # noqa: E402,F401
from mathutils import Matrix, Vector  # noqa: E402

rflib.MATS.update({
    "OI_Pipe": (2, 2, "grain"), "OI_Burnt": (1, 1, "box"), "OI_Tar": (2, 2, "box"), "OI_Crust": (2, 2, "box"),
    "OI_Tank": (3, 3, "stand"), "OI_TankEdge": (3, 3, "stand"), "OI_Oxide": (3, 3, "stand"), "OI_OxideEdge": (3, 3, "stand"),
})
rflib.EDGE.update({"OI_Tank": "OI_TankEdge", "OI_Oxide": "OI_OxideEdge"})

RP = 0.13      # the kit's pipe radius
RF = 0.215     # its flanges
ZP = 0.30      # its middle over the ground
ZT = 4.00      # and of a raised one
S = "OI_Pipe"
PIECES = {}


def piece(name, size=(1, 1)):
    def deco(fn):
        def make():
            p = Piece(name, size)
            p.scatter = 1.0
            fn(p)
            return p
        PIECES[name] = (make, size)
        return fn
    return deco


def ring(p, c, ax, r, t, mat, seg=28, sec=8):
    """A torus: middle c, axis ax, big radius r, tube radius t."""
    q = Vector(ax).to_track_quat("Z", "Y").to_matrix().to_4x4()
    rs = []
    for i in range(seg):
        a = 2 * math.pi * i / seg
        rs.append([((r + t * math.cos(b)) * math.cos(a), (r + t * math.cos(b)) * math.sin(a), t * math.sin(b))
                   for b in (2 * math.pi * k / sec for k in range(sec))])
    with p.at(T(*c) @ q):
        p.rings(rs, mat, closed=True)


def weld(p, c, ax, r=RP):
    ring(p, c, ax, r + 0.001, 0.007, "OI_Burnt", 24, 6)


def spin(p, c, ax, n, r, fn, a0=0.0):
    """fn(point, outwards) for n points on a circle."""
    q = Vector(ax).to_track_quat("Z", "Y").to_matrix()
    for i in range(n):
        a = a0 + 2 * math.pi * i / n
        o = q @ Vector((math.cos(a), math.sin(a), 0))
        fn(Vector(c) + o * r, o)


def disc(p, c, ax, r, t, mat=S, seg=30):
    a = Vector(ax).normalized() * t / 2
    p.cyl(Vector(c) - a, Vector(c) + a, r, mat, seg, ch=0.004)


def flange(p, c, ax, r=RF, rb=None, n=8, blind=False, mat=S):
    """Two bolted flanges with the gasket's dark gap (blind: the second is a solid lid)."""
    ax = Vector(ax).normalized()
    c = Vector(c)
    t = 0.030 * r / RF
    disc(p, c - ax * (t * 0.62), ax, r, t, mat)
    disc(p, c + ax * (t * 0.62), ax, r, t * (1.25 if blind else 1), mat)
    disc(p, c, ax, r * 0.86, t * 0.3, "RF_Rubber", 20)
    rr = r * 0.82
    k = r / RF

    def one(q, o):
        p.cyl(q - ax * t * 1.55, q + ax * t * 1.75, 0.008 * k, "RF_Steel", 6, ch=0)
        for s in (-1, 1):
            p.cyl(q + ax * s * t * 1.12, q + ax * s * t * 1.5, 0.0155 * k, "RF_Dark", 6, ch=0.002)
    spin(p, c, ax, n, rr, one, 0.2)


def neck(p, c, ax, r=RP, mat=S):
    """The weld neck that swells from a pipe to its flange, on the -ax side of c."""
    ax = Vector(ax).normalized()
    c = Vector(c)
    p.cyl(c - ax * 0.10, c - ax * 0.032, r, mat, 24, r2=r * 1.22, ch=0)
    weld(p, c - ax * 0.10, ax, r)


def joint(p, c, ax, r=RP):
    k = r / RP
    neck(p, c, ax, r)
    neck(p, c, -Vector(ax), r)
    flange(p, c, ax, RF * k)


def pipe(p, pts, r=RP, bend=0.30, mat=S, seg=24, cap=False, welds=True):
    p.tube(pts, r, mat, seg, bend if len(pts) > 2 else None, cap)
    if welds and len(pts) > 2:
        P = [Vector(q) for q in pts]
        for i in range(1, len(P) - 1):
            a, b = P[i - 1] - P[i], P[i + 1] - P[i]
            k = min(bend, a.length * .45, b.length * .45)
            weld(p, P[i] + a.normalized() * k, a, r)
            weld(p, P[i] + b.normalized() * k, b, r)


def bore(p, c, ax, r=RP):
    """An open pipe end at c, looking along ax: a rim and the dark hole behind it."""
    ax = Vector(ax).normalized()
    c = Vector(c)
    q = ax.to_track_quat("Z", "Y").to_matrix().to_4x4()
    seg = 24
    prof = [(r, -0.02), (r, 0.0), (r - 0.014, 0.0), (r - 0.014, -0.26)]
    rs = [[(a * math.cos(2 * math.pi * k / seg), a * math.sin(2 * math.pi * k / seg), z) for k in range(seg)] for a, z in prof]
    with p.at(T(*c) @ q):
        p.rings(rs, [S, "RF_Steel", "RF_Dark", "RF_Dark"], (False, True))


def port(p, c, ax):
    """Where the pipe kit joins a machine: its flange on the footprint's edge, at the kit's height."""
    ax = Vector(ax).normalized()
    c = Vector(c) - ax * 0.045
    neck(p, c, ax)
    flange(p, c, ax)
    p.cyl(c + ax * 0.03, c + ax * 0.045, RP, S, 24, ch=0)


def wheel(p, c, ax, r, mat="OI_Oxide", spokes=5):
    ax = Vector(ax).normalized()
    ring(p, c, ax, r, r * 0.085, mat, 30, 8)
    disc(p, c, ax, r * 0.22, r * 0.22, mat, 14)
    spin(p, c, ax, spokes, r * 0.95, lambda q, o: p.tube([Vector(c) + o * r * 0.15, Vector(c) + o * r * 0.55 - ax * r * 0.10, q], r * 0.06, mat, 6))
    p.bolt(Vector(c) + ax * r * 0.11, ax, r * 0.09, "RF_Steel")


def valve(p, c, along, up=(0, 0, 1), r=RP, wheel_part=None, h=0.62):
    """A gate valve on a pipe: body, bonnet, yoke, stem and handwheel."""
    along, up = Vector(along).normalized(), Vector(up).normalized()
    c = Vector(c)
    k = r / RP
    side = along.cross(up)
    m = Matrix((along, side, up)).transposed().to_4x4()
    m.translation = c
    with p.at(m):
        for s in (-1, 1):
            neck(p, (s * 0.235 * k, 0, 0), (s, 0, 0), r)
            flange(p, (s * 0.235 * k, 0, 0), (s, 0, 0), RF * k)
        with p.at(R(0, 90, 0)):
            p.lathe([(r * 1.0, -.20 * k), (r * 1.15, -.15 * k), (r * 1.55, -.08 * k), (r * 1.62, 0), (r * 1.55, .08 * k), (r * 1.15, .15 * k), (r * 1.0, .20 * k)], "RF_Dark", 28)
        p.lathe([(r * 1.05, 0), (r * 1.02, r * 1.75), (r * .95, r * 1.9)], "RF_Dark", 24)
        flange(p, (0, 0, r * 2.0), (0, 0, 1), r * 1.45, n=8, mat="RF_Dark")
        p.lathe([(r * .92, r * 2.2), (r * .55, r * 2.75), (r * .36, r * 2.95), (r * .36, r * 3.35)], "RF_Dark", 20)
        for s in (-1, 1):
            p.box((s * r * .62, 0, r * 3.55), (.022 * k, .045 * k, r * 1.7), "RF_Dark", 0.004, rot=(0, s * -7, 0))
        p.box((0, 0, h * k - .035 * k), (r * 1.25, .06 * k, .03 * k), "RF_Dark", 0.004)
        p.cyl((0, 0, r * 2.8), (0, 0, (h + .12) * k), .013 * k, "RF_Steel", 10, ch=0.002)
        p.box((r * .8, r * 1.1, r * .6), (.06 * k, .006, .035 * k), "RF_Steel", 0.001)
        if wheel_part:
            p.part(wheel_part, (0, 0, h * k))
        wheel(p, (0, 0, h * k), (0, 0, 1), .185 * k)
        if wheel_part:
            p.body()


def gauge(p, c, ax, r=0.055):
    ax = Vector(ax).normalized()
    c = Vector(c)
    p.cyl(c, c + ax * 0.035, r, "RF_Graphite", 20)
    p.cyl(c + ax * 0.035, c + ax * 0.037, r * 0.86, "RF_Cell", 20, ch=0)
    ring(p, c + ax * 0.036, ax, r * 0.93, 0.006, "RF_Steel", 20, 6)


def saddle(p, c, along=(1, 0, 0), r=RP, base=0.0):
    """Channel, U-bolt and nuts holding a pipe down; from `base` up to the pipe."""
    x, y, z = c
    a = Vector(along)
    yaw = math.degrees(math.atan2(a.y, a.x))
    with p.at(T(x, y, 0) @ R(0, 0, yaw)):
        top = z - r
        p.box((0, 0, (base + top) / 2), (.10, r * 1.5, max(.02, top - base)), "OI_Oxide", 0.004)
        p.box((0, 0, top - .008), (.14, r * 2.9, .016), "OI_Oxide", 0.003)
        pts = [(0, -r - .012, top - .05), (0, -r - .012, z)] + \
              [(0, (r + .012) * math.cos(t), z + (r + .012) * math.sin(t)) for t in (math.pi * k / 8 for k in range(8, -1, -1))] + [(0, r + .012, top - .05)]
        rs = []
        for i, q in enumerate(pts):
            d = (Vector(pts[min(i + 1, len(pts) - 1)]) - Vector(pts[max(0, i - 1)])).normalized()
            n = Vector((1, 0, 0))
            b = d.cross(n)
            rs.append([tuple(Vector(q) + (n * math.cos(v) + b * math.sin(v)) * .009) for v in (2 * math.pi * k / 6 for k in range(6))])
        p.rings(rs, "RF_Steel")
        for s in (-1, 1):
            p.cyl((0, s * (r + .012), top), (0, s * (r + .012), top + .014), .018, "RF_Steel", 6, ch=0.002)


def sleeper(p, x=0.0, y=0.0, yaw=0.0, w=0.62):
    """A short railway sleeper or concrete block a pipe rests on."""
    with p.at(T(x, y, 0) @ R(0, 0, yaw)):
        p.box((0, 0, .045), (.20, w, .13), "RF_Concrete", 0.018)


def ladder(p, x, y, z0, z1, out=(0, -1), w=0.42, cage=True):
    """A steel ladder up a wall at (x, y), its climber on the `out` side."""
    o = Vector((out[0], out[1], 0)).normalized()
    yaw = math.degrees(math.atan2(o.y, o.x)) + 90
    with p.at(T(x, y, 0) @ R(0, 0, yaw)):         # local -Y is outwards
        for s in (-1, 1):
            p.box((s * w / 2, -.16, (z0 + z1 + .9) / 2), (.014, .055, z1 - z0 + .9), "RF_Galv", 0.003)
        n = int((z1 - z0) / .29)
        for i in range(n):
            z = z0 + .24 + i * .29
            p.cyl((-w / 2, -.16, z), (w / 2, -.16, z), .011, "RF_Galv", 8, ch=0)
        for z in (z0 + .5, (z0 + z1) / 2, z1 - .25):
            for s in (-1, 1):
                p.box((s * w / 2, -.08, z), (.012, .16, .05), "RF_Galv", 0.002)
        if cage and z1 - z0 > 3.2:
            hoops = int((z1 - z0 - 1.6) / .75) + 1
            zs = [z0 + 2.2 + (z1 + .85 - z0 - 2.2) * i / hoops for i in range(hoops + 1)]
            arc = [(-.36 * math.cos(a), -.16 - .62 * math.sin(a)) for a in (math.pi * k / 10 for k in range(11))]
            for z in zs:
                p.tube([(ax, ay, z) for ax, ay in arc], .012, "RF_Galv", 6, bend=.02)
            for k in (1, 3, 5, 7, 9):
                p.box((arc[k][0], arc[k][1], (zs[0] + zs[-1]) / 2), (.034, .006, zs[-1] - zs[0]), "RF_Galv", 0.001,
                      rot=(0, 0, math.degrees(math.atan2(arc[k][1] + .16, arc[k][0])) + 90))


def rail(p, pts, h=1.05, step=1.1, mat="RF_Galv", closed=False):
    """A handrail along floor points: posts, top and middle rail, toe plate."""
    P = [Vector(q) for q in pts] + ([Vector(pts[0])] if closed else [])
    for z in (h, h * .52):
        p.tube([tuple(q + Vector((0, 0, z))) for q in P], .019, mat, 8, bend=.02 if len(P) > 2 else None)
    for a, b in zip(P, P[1:]):
        d = b - a
        n = max(1, round(d.length / step))
        for i in range(n + 1):
            q = a + d * i / n
            p.cyl(q, q + Vector((0, 0, h)), .019, mat, 8, ch=0)
        yaw = math.degrees(math.atan2(d.y, d.x))
        with p.at(T(*((a + b) / 2)) @ R(0, 0, yaw)):
            p.box((0, 0, .05), (d.length, .005, .10), mat, 0)


def grating(p, c, s, bar=0.055, mat="RF_Galv"):
    """Open steel floor: a frame, bearing bars and cross rods."""
    x, y, z = c
    w, d = s
    for q in ((x, y - d / 2, w, .03), (x, y + d / 2, w, .03)):
        p.box((q[0], q[1], z), (q[2], q[3], .05), mat, 0.002)
    for q in (x - w / 2, x + w / 2):
        p.box((q, y, z), (.03, d, .05), mat, 0.002)
    n = max(2, int(w / bar))
    for i in range(1, n):
        p.box((x - w / 2 + w * i / n, y, z), (.006, d, .032), mat, 0)
    for i in range(1, max(2, int(d / .2))):
        yy = y - d / 2 + .2 * i
        if yy < y + d / 2 - .03:
            p.box((x, yy, z + .012), (w, .008, .008), mat, 0)


def ring_floor(p, z, r0, r1, a0, a1, mat="RF_Galv", rails=True):
    """A platform round a column from angle a0 to a1 (degrees): grating sectors, brackets, handrail."""
    n = max(2, round((a1 - a0) / 24))
    rad = [math.radians(a0 + (a1 - a0) * i / n) for i in range(n + 1)]
    pt = lambda r, a, zz=0.0: (r * math.cos(a), r * math.sin(a), z + zz)
    for a, b in zip(rad, rad[1:]):
        for k in range(9):
            r = r0 + (r1 - r0) * (k + .5) / 9
            u, v = Vector(pt(r, a)), Vector(pt(r, b))
            yaw = math.degrees(math.atan2((v - u).y, (v - u).x))
            with p.at(T(*((u + v) / 2)) @ R(0, 0, yaw)):
                p.box((0, 0, 0), ((v - u).length, .006, .035), mat, 0)
        for r in (r0, r1):
            u, v = Vector(pt(r, a)), Vector(pt(r, b))
            with p.at(T(*((u + v) / 2)) @ R(0, 0, math.degrees(math.atan2((v - u).y, (v - u).x)))):
                p.box((0, 0, 0), ((v - u).length + .01, .012, .07), mat, 0.001)
    for a in rad:
        p.tube([pt(r0, a, -.03), pt(r1, a, -.03)], .022, mat, 6)
        p.tube([pt(r1 - .05, a, -.04), pt(r0, a, -(r1 - r0) * .8)], .018, mat, 6)
    if rails:
        for zz in (1.05, .55):
            p.tube([pt(r1 - .02, a, zz) for a in rad], .019, mat, 8, bend=.05)
        for a in rad:
            p.cyl(pt(r1 - .02, a), pt(r1 - .02, a, 1.05), .019, mat, 8, ch=0)


def seams(p, r, z0, z1, courses, sheets, mat="OI_Tank", rivets=False, m=None):
    """The outside of a tank shell: lapped courses, upright welds that don't line up, and (old ones) rows of rivets."""
    edge = rflib.EDGE.get(mat, mat)
    with p.at(m or Matrix.Identity(4)):
        dz = (z1 - z0) / courses
        prof = []
        for i in range(courses):
            rr = r - .006 * (i % 2)
            prof += [(rr, z0 + dz * i), (rr, z0 + dz * (i + 1) - .001)]
        p.lathe(prof, mat, 72, cap=(False, False))
        for i in range(courses):
            if i:
                ring(p, (0, 0, z0 + dz * i), (0, 0, 1), r, .006, edge, 72, 6)
            for k in range(sheets):
                a = 2 * math.pi * (k + .37 * i + .11 * math.sin(i * 7)) / sheets
                x, y = (r + .001) * math.cos(a), (r + .001) * math.sin(a)
                with p.at(T(x, y, z0 + dz * (i + .5)) @ R(0, 0, math.degrees(a))):
                    p.box((0, 0, 0), (.008, .016, dz), edge, 0.002)
                    if rivets:
                        for zz in range(int(dz / .11)):
                            for s in (-1, 1):
                                p.bolt((.001, s * .045, -dz / 2 + .06 + .11 * zz), (1, 0, 0), .011, edge, .007)
            if rivets and i:
                for k in range(int(2 * math.pi * r / .13)):
                    a = .13 / r * k
                    p.bolt((r * math.cos(a), r * math.sin(a), z0 + dz * i + .04), (math.cos(a), math.sin(a), 0), .010, edge, .007)


def patch(p, r, a, z, w, h, mat="OI_Oxide", m=None):
    """A repair plate bent round a tank, bolted at its rim."""
    with p.at(m or Matrix.Identity(4)):
        n = 6
        half = w / r / 2
        A = [a - half + 2 * half * i / n for i in range(n + 1)]
        v, f = [], []
        for rr in (r + .001, r + .010):
            for q in A:
                for zz in (z - h / 2, z + h / 2):
                    v.append((rr * math.cos(q), rr * math.sin(q), zz))
        k = 2 * (n + 1)
        for i in range(n):
            f.append((k + 2 * i, k + 2 * i + 2, k + 2 * i + 3, k + 2 * i + 1))
            f.append((2 * i, 2 * i + 2, k + 2 * i + 2, k + 2 * i))
            f.append((2 * i + 1, k + 2 * i + 1, k + 2 * i + 3, 2 * i + 3))
        f += [(0, k, k + 1, 1), (2 * n, 2 * n + 1, k + 2 * n + 1, k + 2 * n)]
        p.add(v, f, mat)
        for i in range(n + 1):
            for zz in (z - h / 2 + .03, z + h / 2 - .03):
                q = A[i] * .94 + a * .06
                p.bolt(((r + .010) * math.cos(q), (r + .010) * math.sin(q), zz), (math.cos(q), math.sin(q), 0), .010, "RF_Steel")


def manway(p, r, a, z, R0=0.33, mat="OI_Tank"):
    """A bolted round door in a tank's side."""
    d = Vector((math.cos(a), math.sin(a), 0))
    c = d * r + Vector((0, 0, z))
    p.cyl(c - d * .06, c + d * .12, R0, mat, 30, cap=(False, False))
    flange(p, c + d * .14, d, R0 + .07, n=16, blind=True, mat="RF_Dark")
    p.tube([c + d * .19 + Vector((0, 0, .10)) + d.cross(Vector((0, 0, 1))) * .09, c + d * .25 + Vector((0, 0, .10)), c + d * .19 + Vector((0, 0, .10)) - d.cross(Vector((0, 0, 1))) * .09], .012, "RF_Steel", 8)


def pad(p, w, d, t=0.10, curb=False, cx=0.0, cy=0.0):
    """A cast slab with sawn joints and, for tanks, a low wall that holds a spill."""
    nx, ny = max(1, round(w / 2.4)), max(1, round(d / 2.4))
    for i in range(nx):
        for j in range(ny):
            p.box((cx - w / 2 + w * (i + .5) / nx, cy - d / 2 + d * (j + .5) / ny, t / 2 - .06), (w / nx - .008, d / ny - .008, t + .12), "RF_Concrete", 0.012)
    p.box((cx, cy, t / 2 - .08), (w - .05, d - .05, t + .10), "RF_Dark", 0)
    if curb:
        for s in (-1, 1):
            p.box((cx, cy + s * (d / 2 - .06), t + .06), (w, .12, .16), "RF_Concrete", 0.02)
            p.box((cx + s * (w / 2 - .06), cy, t + .06), (.12, d - .24, .16), "RF_Concrete", 0.02)


def lamp_post(p, x, y, z0, h, out=(0, -1)):
    """A gooseneck work lamp; the game's fitter (tools/lamps) puts the real glass in."""
    o = Vector((out[0], out[1], 0)).normalized()
    b = Vector((x, y, z0))
    p.tube([b, b + Vector((0, 0, h - .25)), b + Vector((0, 0, h)) + o * .12, b + Vector((0, 0, h - .02)) + o * .42], .024, "RF_Graphite", 10, bend=.2)
    c = b + Vector((0, 0, h - .06)) + o * .46
    p.lathe([(.035, .07), (.06, .05), (.15, -.045), (.155, -.05), (.14, -.045), (.05, .03)], "RF_Graphite", 24, m=T(*c), cap=(True, True))
    p.cyl(c + Vector((0, 0, -.042)), c + Vector((0, 0, -.036)), .135, "RF_Light", 24, ch=0)
