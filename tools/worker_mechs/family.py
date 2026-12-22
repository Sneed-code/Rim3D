"""The shared pieces of the worker machines: curved armour plates with real thickness and seams, joints, pistons, sensors,
vents, feet. Built with kit.py in the machine's frame (x forward, y left, z up, metres). Using the same pieces is what
makes the four read as one family with the Remnant war machines: worn bone plates over dark steel and a red eye.
"""
import math
import bmesh
import numpy as np
from mathutils import Matrix, Vector
from kit import AX, MIRROR, R, T, box, cut, cyl, lathe, moved, prism, tube  # noqa: F401


def super_surface(secs, power=2.6):
    """The surface of a body along x through sections (x, half width, z low, z high): f(u 0..1, angle) -> (point, normal).
    Angle 0 is left (+y), 90 up."""
    A = np.array([s[:4] for s in secs], float)
    pw = np.array([s[4] if len(s) > 4 else power for s in secs], float)
    X = A[:, 0]
    # monotone cubic through the sections
    def slopes(V):
        d = np.diff(V) / np.diff(X)
        m = np.zeros(len(V))
        m[1:-1] = np.where(d[1:] * d[:-1] > 0, 2 * d[1:] * d[:-1] / (d[1:] + d[:-1] + 1e-12), 0)
        m[0], m[-1] = d[0], d[-1]
        return m
    cols = [A[:, 1], A[:, 2], A[:, 3], pw]
    ms = [slopes(c) for c in cols]

    def at(x):
        i = int(np.clip(np.searchsorted(X, x) - 1, 0, len(X) - 2))
        h = X[i + 1] - X[i]
        t = (x - X[i]) / h
        a, b, c, d = 2 * t ** 3 - 3 * t * t + 1, t ** 3 - 2 * t * t + t, -2 * t ** 3 + 3 * t * t, t ** 3 - t * t
        return [a * v[i] + b * h * m[i] + c * v[i + 1] + d * h * m[i + 1] for v, m in zip(cols, ms)]

    def point(x, deg):
        w, lo, hi, p = at(x)
        c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
        return Vector((x, w * math.copysign(abs(c) ** (2 / p), c), (lo + hi) / 2 + (hi - lo) / 2 * math.copysign(abs(s) ** (2 / p), s)))

    def f(x, deg):
        x = min(max(x, X[0]), X[-1])
        q = point(x, deg)
        e = 0.004
        dx = point(min(x + e, X[-1]), deg) - point(max(x - e, X[0]), deg)
        da = point(x, deg + 1.5) - point(x, deg - 1.5)
        n = dx.cross(da)
        n = n.normalized() if n.length > 1e-9 else Vector((0, 0, 1))
        c = point(x, 0)
        mid = Vector((x, 0, at(x)[1] / 2 + at(x)[2] / 2))
        return q, (n if n.dot(q - mid) > 0 else -n)
    return f


def shell_plate(f, x0, x1, a0, a1, off=0.0, thick=0.012, bevel=0.004, nx=8, na=12, notch=None):
    """A curved armour plate lifted off a surface f: real thickness, bevelled rim. notch: corners clipped by that share."""
    bm = bmesh.new()
    xs = np.linspace(x0, x1, nx + 1)
    s = 1 if x1 > x0 else -1
    xs = np.r_[xs[0], xs[0] + s * bevel, xs[1:-1], xs[-1] - s * bevel, xs[-1]]
    mid = f((x0 + x1) / 2, (a0 + a1) / 2)[0]
    r = max(0.05, (f((x0 + x1) / 2, a0)[0] - mid).length / math.radians(abs(a1 - a0) / 2 + 1e-6))
    da = math.degrees(bevel / r)
    as_ = np.linspace(a0, a1, na + 1)
    as_ = np.r_[as_[0], as_[0] + da, as_[1:-1], as_[-1] - da, as_[-1]]
    n, m = len(xs), len(as_)
    top, bot = [], []
    for i, x in enumerate(xs):
        for j, a in enumerate(as_):
            xx, aa = x, a
            if notch:  # pull the rim in towards the corners: a chamfered outline
                u, v = (x - x0) / (x1 - x0), (a - a0) / (a1 - a0)
                k = max(0.0, abs(2 * v - 1) - (1 - 2 * notch)) / (2 * notch)
                xx = x0 + (x1 - x0) * (0.5 + (u - 0.5) * (1 - 2 * notch * 0.8 * k))
            q, nn = f(xx, aa)
            rim = i in (0, n - 1) or j in (0, m - 1)
            top.append(bm.verts.new(q + nn * (off - (bevel * 0.8 if rim else 0))))
            bot.append(bm.verts.new(q + nn * (off - thick)))
    g = lambda L, i, j: L[i * m + j]
    for i in range(n - 1):
        for j in range(m - 1):
            bm.faces.new((g(top, i, j), g(top, i + 1, j), g(top, i + 1, j + 1), g(top, i, j + 1)))
            bm.faces.new((g(bot, i, j), g(bot, i, j + 1), g(bot, i + 1, j + 1), g(bot, i + 1, j)))
    for i in range(n - 1):
        for j in (0, m - 1):
            bm.faces.new((g(top, i, j), g(bot, i, j), g(bot, i + 1, j), g(top, i + 1, j)))
    for j in range(m - 1):
        for i in (0, n - 1):
            bm.faces.new((g(top, i, j), g(top, i, j + 1), g(bot, i, j + 1), g(bot, i, j)))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def shell_bolts(p, f, pts, off=0.0, r=0.006, h=0.004, mat="steel", sym=False):
    """Bolt heads standing on the surface at (x, angle) points."""
    for x, a in pts:
        q, n = f(x, a)
        m = T(*(q + n * (off + h * 0.4))) @ n.to_track_quat("Z", "Y").to_matrix().to_4x4()
        p.bolt(m, r, h, mat, sym)


def on_shell(f, x, a, off=0.0):
    q, n = f(x, a)
    return T(*(q + n * off)) @ n.to_track_quat("Z", "X").to_matrix().to_4x4()


def aim(a, b):
    """A frame at a whose z runs to b, and the distance."""
    a, b = Vector(a), Vector(b)
    d = b - a
    return T(*a) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4(), d.length


def joint(p, at, r, w, sym=False, mat="gun", cap="steel", ax="y", bolts=6):
    """A bearing drum across y: stepped housing, a race groove, a bolted cap each side."""
    pr = [(0, -w / 2), (r * .55, -w / 2), (r * .62, -w / 2 + .004), (r * .80, -w / 2 + .004), (r * .84, -w / 2 + .010), (r * .97, -w / 2 + .012), (r, -w / 2 + .018),
          (r, -w * .08), (r * .93, -w * .06), (r * .93, w * .06), (r, w * .08),
          (r, w / 2 - .018), (r * .97, w / 2 - .012), (r * .84, w / 2 - .010), (r * .80, w / 2 - .004), (r * .62, w / 2 - .004), (r * .55, w / 2), (0, w / 2)]
    p.lathe(pr, at, ax, mat, n=26, sym=sym)
    for s in (-1, 1):
        o = AX[ax] @ T(0, 0, s * (w / 2 + .002))
        p.add(lathe([(0, -.006), (r * .42, -.006), (r * .42, .003), (r * .36, .007), (r * .2, .007), (r * .16, .002), (0, .002)] if s > 0 else [(0, .006), (r * .42, .006), (r * .42, -.003), (r * .36, -.007), (r * .2, -.007), (r * .16, -.002), (0, -.002)], 20), T(*at) @ o, cap, sym=sym)
        for k in range(bolts):
            a = 2 * math.pi * k / bolts
            p.bolt(T(*at) @ AX[ax] @ T(r * .71 * math.cos(a), r * .71 * math.sin(a), s * (w / 2 - .001)) @ (Matrix() if s > 0 else R('x', 180)), r * .075, .008, sym=sym, washer=False)


def limb(p, a, b, w0, w1, d0, d1, mat="frame", sym=False, b_=0.006, skew=0.0):
    """A tapered structural beam from a to b: widths w (across) and depths d (along the bend), with a milled slot each side
    and a raised spine."""
    m, L = aim(a, b)
    # keep the beam's width across the machine's y
    z = (Vector(b) - Vector(a)).normalized()
    y = Vector((0, 1, 0))
    x = y.cross(z).normalized()
    y = z.cross(x)
    m = Matrix((x, y, z)).transposed().to_4x4()
    m.translation = Vector(a)
    bm = bmesh.new()
    rings = []
    for t in (0.0, 0.12, 0.3, 0.7, 0.88, 1.0):
        w, d = w0 + (w1 - w0) * t, d0 + (d1 - d0) * t
        k = 1.0 if 0.1 < t < 0.9 else 0.78
        w, d = w / 2 * k, d / 2 * k
        c = min(w, d) * 0.45
        rings.append([bm.verts.new((q[0] + skew * math.sin(math.pi * t), q[1], t * L)) for q in ((d, w - c), (d - c, w), (-d + c, w), (-d, w - c), (-d, -w + c), (-d + c, -w), (d - c, -w), (d, -w + c))])
    for r0, r1 in zip(rings, rings[1:]):
        for i in range(8):
            j = (i + 1) % 8
            bm.faces.new((r0[i], r0[j], r1[j], r1[i]))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    es = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(30)]
    bmesh.ops.bevel(bm, geom=es, offset=b_ * .5, offset_type="OFFSET", segments=1, profile=.6, affect="EDGES", clamp_overlap=True)
    wm = (w0 + w1) / 2
    dm = (d0 + d1) / 2
    slots = [moved(box((dm * .42, wm * .3, L * .42), min(dm, wm) * .1, 2), T(skew, s * wm * .52, L * .5)) for s in (-1, 1)]
    p.add(cut(bm, slots), m, mat, sym=sym)
    for s in (-1, 1):
        for q in (.24, .76):
            p.bolt(m @ T(0, s * wm * .5, L * q) @ AX["y" if s > 0 else "-y"], min(dm, wm) * .09, .010, sym=sym, washer=False)
    return m, L


def piston(M, name, pa, a, pb, b, r, frac=0.58, mat="gun"):
    """A hydraulic ram from point a (on part pa) to b (on part pb): its own two parts, each turning on its own pin. The
    rig aims them at each other every frame."""
    a, b = Vector(a), Vector(b)
    m, L = aim(a, b)
    cy = M.part(name + "_Cyl", a, pa, ram=(tuple(a), tuple(b)))
    cy.add(lathe([(0, r * .4), (r * .9, r * .4), (r, r * .7), (r, L * frac * .12), (r * 1.1, L * frac * .14), (r * 1.1, L * frac * .2), (r, L * frac * .22), (r, L * frac - r * 1.2),
                  (r * 1.14, L * frac - r * 1.1), (r * 1.14, L * frac - r * .2), (r * .95, L * frac), (r * .62, L * frac), (r * .62, L * frac - r), (0, L * frac - r)], 18), m, mat)
    cy.add(moved(lathe([(0, -r * .8), (r * .75, -r * .8), (r * .85, -r * .6), (r * .85, r * .6), (r * .75, r * .8), (0, r * .8)], 14), Matrix()), m @ AX["y"], "steel")
    cy.add(tube([(r * 1.0, 0, L * frac * .3), (r * 1.9, 0, L * frac * .36), (r * 1.9, 0, L * frac * .8), (r * 1.1, 0, L * frac * .88)], r * .24, 8), m, "steel")
    ro = M.part(name + "_Rod", b, pb, ram=(tuple(b), tuple(a)))
    mb, _ = aim(b, a)
    ro.add(lathe([(0, r * .3), (r * .5, r * .3), (r * .5, L * .655), (r * .42, L * .665), (0, L * .665)], 14), mb, "chrome")
    ro.add(lathe([(0, -r * .7), (r * .7, -r * .7), (r * .8, -r * .5), (r * .8, r * .5), (r * .7, r * .7), (0, r * .7)], 14), mb @ AX["y"], "steel")
    ro.add(lathe([(r * .5, r * .5), (r * .8, r * .6), (r * .8, r * 1.4), (r * .52, r * 1.6)], 6), mb, "steel")


def eye(p, m, r, lens="eye"):
    """The Remnant's round sensor: a deep stepped bezel with a hood, blades of an iris, a coated lens. z of m looks out."""
    p.add(lathe([(0, -r * .9), (r * 1.25, -r * .9), (r * 1.38, -r * .7), (r * 1.38, r * .15), (r * 1.28, r * .28), (r * 1.16, r * .30), (r * 1.08, r * .2), (r * 1.0, r * -.1), (r * .82, r * -.18), (r * .78, r * -.34), (0, r * -.34)], 32), m, "gun")
    p.add(lathe([(r * 1.40, -r * .45), (r * 1.52, -r * .42), (r * 1.52, -r * .1), (r * 1.40, -r * .06), (r * 1.40, -r * .45)], 32), m, "steel")
    p.add(lathe([(0, r * .02), (r * .3, -r * .0), (r * .56, -r * .09), (r * .76, -r * .22), (r * .76, -r * .34), (0, -r * .34)], 40), m, "glass")
    p.add(lathe([(0, r * .06), (r * .16, r * .05), (r * .27, r * .01), (r * .27, -r * .1), (0, -r * .1)], 28), m, lens)
    p.add(lathe([(r * .50, -r * .055), (r * .57, -r * .08), (r * .56, -r * .13), (r * .49, -r * .1), (r * .50, -r * .055)], 40), m, lens)
    for k in range(8):
        a = math.pi * 2 * (k + .5) / 8
        p.bolt(m @ T(r * 1.27 * math.cos(a), r * 1.27 * math.sin(a), r * .29), r * .07, r * .10, washer=False)


def lens(p, m, r, mat="glass", hood=True):
    p.add(lathe([(0, -r), (r * 1.3, -r), (r * 1.3, r * .35), (r * 1.18, r * .45), (r * 1.02, r * .4), (r * .95, 0), (0, 0)], 26), m, "gun")
    p.add(lathe([(0, r * .28), (r * .4, r * .22), (r * .75, r * .1), (r * .94, -r * .05), (r * .94, -r * .2), (0, -r * .2)], 26), m, mat)


def vent(p, m, w, h, n=6, d=0.02, mat="gun"):
    """A louvred grille w by h, z of m looking out: a frame, slats at an angle, dark behind."""
    t = 0.007
    for s in (-1, 1):
        p.add(box((w + 2 * t, t, d), .0015, 1), m @ T(0, s * (h / 2 + t / 2), 0), mat)
        p.add(box((t, h, d), .0015, 1), m @ T(s * (w / 2 + t / 2), 0, 0), mat)
    p.add(box((w, h, .003), 0), m @ T(0, 0, -d * .5), "soot")
    for k in range(n):
        y = (k + .5) / n * h - h / 2
        p.add(box((w, h / n * .95, .0025), 0), m @ T(0, y, -d * .05) @ R("x", 38), mat)


def hoses(p, pts, r, n=2, gap=2.6, side=(0, 1, 0), mat="cable", sym=False, ribs=0.0, ends=True):
    """n hoses side by side along the points, with crimped steel ends."""
    s = Vector(side).normalized()
    for k in range(n):
        o = s * ((k - (n - 1) / 2) * r * gap)
        q = [Vector(v) + o * (1 + .25 * math.sin(3.1 * i + k)) for i, v in enumerate(pts)]
        p.add(tube(q, r, 7, 4, ribs), None, mat, sym=sym)
        if ends:
            for a, b in ((q[0], q[1]), (q[-1], q[-2])):
                m, _ = aim(a, b)
                p.add(lathe([(0, -r * .6), (r * 1.5, -r * .6), (r * 1.5, r * 1.2), (r * 1.25, r * 1.5), (r * 1.25, r * 3.4), (r * 1.05, r * 3.6), (0, r * 3.6)], 8), m, "steel", sym=sym)


def antenna(M, name, at, parent, h, r=0.004, lean=8):
    p = M.part(name, at, parent, spring=True)
    m = T(*at) @ R("y", -lean)
    p.add(lathe([(0, -.01), (r * 4, -.01), (r * 4, .006), (r * 3, .012), (r * 3, .03), (r * 1.6, .036), (0, .036)], 16), m, "gun")
    p.add(lathe([(r * 1.9, .034), (r * 2.4, .038), (r * 1.9, .042), (r * 2.4, .046), (r * 1.9, .050), (r * 2.4, .054), (r * 1.6, .060)], 14), m, "steel")
    p.add(lathe([(0, .05), (r, .05), (r * .55, h), (0, h)], 8), m, "gun")
    p.add(lathe([(0, h - .004), (r * 1.5, h - .003), (r * 1.7, h + .006), (r * 1.2, h + .014), (0, h + .015)], 12), m, "rubber")


def pad_foot(p, at, L, W, H, toes=3, toe=0.45, sym=False, mat="frame", heel=True):
    """A steel foot under the ankle at `at` (on the ground plane z 0): ankle block, splayed toe pads with rubber soles and
    grousers, a heel."""
    x, y, _ = at
    p.add(prism([(-L * .22, .018), (L * .20, .018), (L * .24, H * .42), (L * .05, H * .9), (-L * .12, H * .9), (-L * .24, H * .5)], W * .62, .006, 1), T(x, y, 0), mat, sym=sym)
    for k in range(toes):
        u = (k - (toes - 1) / 2)
        a = u * 16
        tw = W / toes * .92
        m = T(x + L * .10, y + u * W / toes * .95, 0) @ R("z", a)
        tl = L * toe * (1.12 if u == 0 else 1.0)
        p.add(prism([(0, .012), (tl, .012), (tl + .012, .022), (tl * .92, H * .34), (tl * .45, H * .55), (0, H * .55)], tw, .005, 1), m, mat, sym=sym)
        p.add(prism([(tl * .34, H * .47), (tl * .86, H * .32), (tl * .92, H * .40), (tl * .5, H * .62), (tl * .30, H * .62)], tw * .72, .003, 1), m, "armour", sym=sym)
        p.add(box((tl * .98, tw * .94, .014), .003, 1), m @ T(tl * .52, 0, .007), "rubber", sym=sym)
        for g in range(4):
            p.add(box((.010, tw * .98, .008), 0), m @ T(tl * (.18 + .24 * g), 0, .003), "rubber", sym=sym)
        p.add(cyl(.006, tw * 1.04, .001, 10), m @ T(tl * .16, 0, H * .36) @ AX["y"], "steel", sym=sym)
    if heel:
        p.add(prism([(-L * .42, .012), (-L * .15, .012), (-L * .13, H * .5), (-L * .26, H * .5), (-L * .44, H * .24)], W * .5, .005, 1), T(x, y, 0), mat, sym=sym)
        p.add(box((L * .28, W * .48, .013), .003, 1), T(x - L * .29, y, .0065), "rubber", sym=sym)


def plate_on(p, a, b, w, side, off, thick=0.010, t0=0.12, t1=0.88, bulge=0.012, mat="armour", sym=False, clip=0.3, bolts=True, slot=True, wrap=0.0):
    """A cut armour plate standing off a limb from a to b: its outline clipped, creased down the middle (bulge), bolted.
    side is the way it faces; wrap bends its long edges back round the limb."""
    a, b, s = Vector(a), Vector(b), Vector(side).normalized()
    z = (b - a).normalized()
    s = (s - z * s.dot(z)).normalized()
    y = z.cross(s)
    L = (b - a).length
    z0, z1 = L * t0, L * t1
    c = w * clip
    rows = [(z0, w - 2 * c), (z0 + c, w), ((z0 + z1) / 2, w * .96), (z1 - c, w * .92), (z1, w * .92 - 2 * c)]
    bm = bmesh.new()
    top, bot = [], []
    for zz, ww in rows:
        for k in (-1, -.55, 0, .55, 1):
            h = bulge * (1 - abs(k) ** 1.5) - wrap * abs(k) ** 2
            q = y * (k * ww / 2) + z * zz + s * (off + h)
            top.append(bm.verts.new(a + q))
            bot.append(bm.verts.new(a + q - s * thick))
    n, m = len(rows), 5
    for i in range(n - 1):
        for j in range(m - 1):
            bm.faces.new((top[i * m + j], top[i * m + j + 1], top[(i + 1) * m + j + 1], top[(i + 1) * m + j]))
            bm.faces.new((bot[i * m + j], bot[(i + 1) * m + j], bot[(i + 1) * m + j + 1], bot[i * m + j + 1]))
    rim = [(0, j) for j in range(m)] + [(i, m - 1) for i in range(1, n)] + [(n - 1, j) for j in range(m - 2, -1, -1)] + [(i, 0) for i in range(n - 2, 0, -1)]
    for (i, j), (i2, j2) in zip(rim, rim[1:] + rim[:1]):
        bm.faces.new((top[i * m + j], bot[i * m + j], bot[i2 * m + j2], top[i2 * m + j2]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    es = [e for e in bm.edges if e.calc_face_angle(0) > math.radians(40)]
    bmesh.ops.bevel(bm, geom=es, offset=thick * .28, offset_type="OFFSET", segments=1, profile=.6, affect="EDGES", clamp_overlap=True)
    M_ = Matrix((y, z, s)).transposed().to_4x4()
    M_.translation = a + s * (off + bulge) + z * ((z0 + z1) / 2)
    if slot:
        bm = cut(bm, [moved(box((w * .5, .006, thick * 5), .002, 2), M_ @ T(0, (z1 - z0) * q, 0)) for q in (.30, .36)])
    p.add(bm, None, mat, sym=sym)
    if bolts:
        for zz in (z0 + c * .9, z1 - c * .9):
            for k in (-.36, .36):
                q = a + y * (k * w) + z * zz + s * (off + bulge * (1 - abs(2 * k) ** 1.5) - wrap * abs(2 * k) ** 2 + .001)
                p.bolt(T(*q) @ s.to_track_quat("Z", "Y").to_matrix().to_4x4(), .0055, .006, sym=sym)


def rivets_line(p, a, b, n, face, r=0.0035, mat="steel", sym=False):
    a, b, f = Vector(a), Vector(b), Vector(face).normalized()
    q = f.to_track_quat("Z", "Y").to_matrix().to_4x4()
    for i in range(n):
        c = a.lerp(b, i / max(1, n - 1))
        p.add(lathe([(r, -.001), (r, r * .2), (r * .7, r * .6), (0, r * .75)], 10), T(*c) @ q, mat, sym=sym)


def mirror(M, names):
    """The right-hand copy of left-hand parts (names ending in L, or with L_ inside): same mesh and texture, mirrored."""
    def other(n):
        if n is None:
            return None
        if "L_" in n:
            return n.replace("L_", "R_", 1)
        return n[:-1] + "R" if n.endswith("L") else n
    flip = lambda v: (v[0], -v[1], v[2])
    for n in names:
        p = M.parts[n]
        info = {k: (tuple(flip(q) for q in v) if k == "ram" else v) for k, v in p.info.items()}
        M.like(other(n), n, MIRROR, flip(p.pivot), other(p.parent), **info)


def chassis(name, palette, mud=0.32, chips=0.02, dirt=0.95):
    from kit import Model
    M = Model(name)
    M.palette, M.info_mud, M.chips, M.dirt = palette, mud, chips, dirt
    M.muzzles, M.fx, M.seams, M.decals = [], {}, [], []
    return M


def guts(p, f, x0, x1, a0, a1, seed=1, n=16, off=-0.024, sym=False, wires=5):
    """What shows when a plate is gone: machinery bolted to the frame (boxes, valves, finned blocks), pipes and wire looms
    following the shell. off: where the frame's skin is under the outer surface."""
    import random
    g = random.Random(seed)
    cells = []
    for _ in range(n * 6):
        if len(cells) >= n:
            break
        x, a = g.uniform(x0, x1), g.uniform(a0, a1)
        w, h = g.uniform(.018, .050), g.uniform(.018, .042)
        q = f(x, a)[0]
        if all((q - c).length > (w + h + e) * .52 for c, e in cells) and x0 < x - w / 2 and x + w / 2 < x1:
            cells.append((q, w + h))
            m = on_shell(f, x, a, off) @ R("z", g.choice((0, 90)))
            d = g.uniform(.008, .016)
            kind = g.random()
            if kind < .35:
                p.add(box((w, h, d), .002, 1), m @ T(0, 0, d / 2), g.choice(("gun", "castiron", "frame")), sym=sym)
                for s in (-1, 1):
                    p.bolt(m @ T(s * w * .36, 0, d), .003, .003, sym=sym, washer=False)
            elif kind < .6:
                for k in range(5):
                    p.add(box((w, h / 9, d), 0), m @ T(0, (k - 2) * h / 5, d / 2), "alloy", sym=sym)
            elif kind < .8:
                p.add(lathe([(0, 0), (w * .42, 0), (w * .42, d * .7), (w * .34, d), (w * .2, d), (w * .2, d * .6), (0, d * .6)], 16), m, g.choice(("steel", "gun")), sym=sym)
            else:
                p.add(moved(lathe([(0, -h * .7), (h * .22, -h * .7), (h * .25, -h * .5), (h * .25, h * .5), (h * .22, h * .7), (0, h * .7)], 12), T(0, 0, h * .24) @ AX["x"]), m, "brass", sym=sym)
    for k in range(wires):
        a = a0 + (a1 - a0) * (k + .5) / wires
        am = g.uniform(3, 9)
        pts = []
        for i in range(6):
            x = x0 + (x1 - x0) * i / 5
            q, nn = f(x, a + am * math.sin(i * 1.7 + k))
            pts.append(q + nn * (off + .014 + .004 * math.sin(i * 2.3 + k)))
        p.add(tube(pts, g.choice((.0028, .0035, .005)), 6, 3), None, g.choice(("cable", "cable", "steel", "brass")), sym=sym)
