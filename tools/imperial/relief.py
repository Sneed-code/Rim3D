"""Hard, worn plates: any outline cut from any curved surface, with bevels, trim, panel lines, raised and sunk fields, rivets, dents, gouges and nicks.

A map turns flat metres (x to the viewer's right, y up) into points of a surface. rel() draws the plate in the flat with shapely, triangulates it with
every line kept, then lays it on the surface. Needs shapely beside Blender's own Python (IMP_LIB: folder with it).
"""
import os
import sys

sys.path.insert(0, os.environ.get("IMP_LIB", "/home/user/work/pylib"))
import shapely  # noqa: E402
import shapely.affinity as aff  # noqa: E402
import shapely  # noqa: E402
from shapely.geometry import LineString, MultiPolygon, Point, Polygon  # noqa: E402
from shapely.geometry import box as rect  # noqa: E402
from shapely.ops import unary_union  # noqa: E402
from mathutils.geometry import delaunay_2d_cdt  # noqa: E402
from fit import *  # noqa: E402,F401,F403

RNG = np.random.default_rng(11)


def frame3(o, z, x):
    """A matrix: origin o, z axis z, x axis as near to x as can be."""
    z = np.array(z, float) / np.linalg.norm(z)
    x = np.array(x, float)
    x -= z * x.dot(z)
    x /= np.linalg.norm(x)
    y = np.cross(z, x)
    return np.array([[x[0], y[0], z[0], o[0]], [x[1], y[1], z[1], o[1]], [x[2], y[2], z[2], o[2]], [0, 0, 0, 1.0]])


class Shell:
    """A body of rounded boxes along an axis: rows (h, cx, cy, rx, ry, corner power). In its frame z runs along it, angle 0 is x."""

    def __init__(self, rows, m=None, smooth=1.0, n=48):
        r = np.array([tuple(q) + ((2.4,) if len(q) == 5 else ()) for q in rows], float)
        self.h = np.linspace(r[0, 0], r[-1, 0], n)
        self.r = np.stack([np.interp(self.h, r[:, 0], r[:, i]) for i in range(1, 6)], 1)
        if smooth:
            self.r = nd.gaussian_filter1d(self.r, smooth * n / 24, axis=0, mode="nearest")
        self.m = np.eye(4) if m is None else np.array(m)

    def at(self, a, h, off=0.0):
        """a in degrees; arrays welcome; returns (..., 3)."""
        a, h = np.broadcast_arrays(np.asarray(a, float), np.asarray(h, float))
        cx, cy, rx, ry, p = (np.interp(h, self.h, self.r[:, i]) for i in range(5))
        t = np.radians(a)
        c, s = np.cos(t), np.sin(t)
        q = ((np.abs(c) / rx) ** p + (np.abs(s) / ry) ** p) ** (-1 / p) + off
        v = np.stack([cx + q * c, cy + q * s, h, np.ones_like(h)], -1)
        return (v @ self.m.T)[..., :3]

    def map(self, a0, h0, off=0.0, r=None):
        """Flat metres round (a0, h0)."""
        cx, cy, rx, ry, p = (float(np.interp(h0, self.h, self.r[:, i])) for i in range(5))
        k = r or (rx + ry) / 2
        g = off if callable(off) else (lambda x, y: off)
        f = lambda x, y: self.at(a0 + np.degrees(np.asarray(x) / k), h0 + np.asarray(y), g(x, y))
        f.k = k
        return f

    def tube(self, part, h0, h1, mat, off=0.0, nu=40, nv=None, ribs=0, amp=.003, th=.003):
        """The whole way round; ribs: folds of a bellows."""
        nv = nv or max(3, ribs * 6)
        w = lambda v: off + (amp * (abs(math.sin(math.pi * ribs * v)) ** .6 - 1) if ribs else 0)
        sheet(part, lambda u, v: self.at(360 * u, lerp(h0, h1, v), w(v)), nu, nv, th, mat, closed=True, edge=0, bead=0, edgemat=mat)


def ell(c, r, d0, up, m=None):
    """A map on an ellipsoid: flat metres are arcs from the direction d0 (y towards up)."""
    c, r = np.array(c, float), np.array(r, float)
    d0 = np.array(d0, float) / np.linalg.norm(d0)
    up = np.array(up, float)
    up = up - d0 * up.dot(d0)
    up /= np.linalg.norm(up)
    ri = np.cross(up, d0)
    k = r.mean()

    def f(x, y, off=0.0):
        x, y = np.broadcast_arrays(np.asarray(x, float), np.asarray(y, float))
        q = np.hypot(x, y) / k
        s = np.where(q > 1e-9, np.sin(q) / np.maximum(q, 1e-9), 1.0) / k
        d = np.cos(q)[..., None] * d0 + (s * x)[..., None] * ri + (s * y)[..., None] * up
        return c + d * (r + off)
    f.k = k
    return f


def plane(m):
    """A flat map: m's x to the right, y up, z out."""
    m = np.array(m)
    def f(x, y):
        x, y = np.broadcast_arrays(np.asarray(x, float), np.asarray(y, float))
        return (np.stack([x, y, np.zeros_like(x), np.ones_like(x)], -1) @ m.T)[..., :3]
    f.k = 1
    return f


def bow(f, amount):
    """Any map pushed out by amount(x, y) along its normal."""
    def g(x, y):
        x, y = np.broadcast_arrays(np.asarray(x, float), np.asarray(y, float))
        return f(x, y) + normal(f, x, y) * np.asarray(amount(x, y))[..., None]
    g.k = f.k
    return g


def normal(f, x, y):
    e = 8e-4
    n = np.cross(f(x + e, y) - f(x - e, y), f(x, y + e) - f(x, y - e))
    return n / (np.linalg.norm(n, axis=-1, keepdims=True) + 1e-15)


def on(f, x, y, lift=0.0, roll=0.0):
    """A matrix standing on the map: z out, y up."""
    n = normal(f, np.array(x), np.array(y))
    p = f(np.array(x), np.array(y)) + n * lift
    u = f(np.array(x), np.array(y + 1e-3)) - f(np.array(x), np.array(y - 1e-3))
    u -= n * u.dot(n)
    u /= np.linalg.norm(u)
    r_ = np.cross(u, n)
    m = Matrix(((r_[0], u[0], n[0], p[0]), (r_[1], u[1], n[1], p[1]), (r_[2], u[2], n[2], p[2]), (0, 0, 0, 1)))
    return m @ R("z", roll) if roll else m


def polys(g):
    if g.is_empty:
        return []
    if g.geom_type == "Polygon":
        return [g]
    return [q for q in getattr(g, "geoms", []) for q in polys(q)]


def mirror(pts):
    """The right half given (x >= 0, bottom to top or top to bottom): the whole outline."""
    return list(pts) + [(-x, y) for x, y in reversed(pts) if abs(x) > 1e-9]


def chamfer(pts, c):
    """Cuts every corner."""
    p = np.array(pts, float)
    out = []
    for i in range(len(p)):
        for q in (p[i - 1], p[(i + 1) % len(p)]):
            d = q - p[i]
            L = np.linalg.norm(d)
            out.append(tuple(p[i] + d / L * min(c, L * .4)))
    return out


def star(r0, r1, n, turn=90, long_=None):
    """n points; long_: every other point this much longer."""
    out = []
    for i in range(2 * n):
        q = r1 if i % 2 else r0 * (long_ if long_ and (i // 2) % 2 else 1)
        a = math.radians(turn + 180 * i / n)
        out.append((q * math.cos(a), q * math.sin(a)))
    return out


def rel(part, f, outline, th=.006, mat="armour", bv=.0030, trim=0, trimmat="brass", triml=.0026, trimclip=None, grooves=(), gw=.0022, gd=.0016, fields=(), holes=(), rivets=0, rin=.010,
        rr=.0034, rmat="steel", back=.006, grit=1.0, step=.012, wall=None, two=False, nick=1.0):
    """The plate. fields: (shape, height, material or None[, slope]) in order; holes: shapes; rivets: spacing along the rim, or a list of points; back: how far the edge runs down."""
    P = outline if hasattr(outline, "buffer") else Polygon(outline)
    P = P.buffer(0)
    if holes:
        P = P.difference(unary_union([Polygon(h) if not hasattr(h, "buffer") else h for h in holes]))
    P = max(polys(P), key=lambda q: q.area)
    x0, y0, x1, y1 = P.bounds
    per = P.exterior.length
    # nicks out of the rim
    if grit and nick:
        for _ in range(RNG.poisson(per * 7 * grit * nick)):
            c = P.exterior.interpolate(RNG.random() * per)
            w = RNG.uniform(.0015, .0045)
            P = P.difference(Polygon([(c.x + w * RNG.uniform(.5, 1.4) * math.cos(t), c.y + w * RNG.uniform(.4, 1) * math.sin(t)) for t in np.linspace(0, 6.28, 7)[:-1]]))
            P = max(polys(P), key=lambda q: q.area)
    regs = []
    if trim:
        t = P.difference(P.buffer(-trim, join_style=2))
        if trimclip is not None:
            t = t.intersection(trimclip if hasattr(trimclip, "buffer") else Polygon(trimclip))
        inner = P.buffer(-trim, join_style=2) if trimclip is None else P.difference(t)
    for g in grooves:
        regs.append((LineString(g).buffer(gw / 2, cap_style=2, join_style=2), -gd, None, gw * .3))
    for q in fields:
        g = q[0] if hasattr(q[0], "buffer") else Polygon(q[0])
        regs.append((g.buffer(0), q[1], q[2], q[3] if len(q) > 3 else .0014))
    if trim:
        regs = [(g.intersection(inner), h, m_, s) for g, h, m_, s in regs]
        regs.append((t, triml, trimmat, .0014))
    # gouges: long thin cuts to the bare metal
    if grit:
        A = P.area
        for _ in range(RNG.poisson(A * 130 * grit)):
            cx, cy = RNG.uniform(x0, x1), RNG.uniform(y0, y1)
            a, L = RNG.normal(math.radians(55), .7), RNG.gamma(2.0, .011)
            w = RNG.uniform(.0005, .0014)
            pts = [(cx + t * L * math.cos(a + .25 * t) + RNG.normal(0, .0006), cy + t * L * math.sin(a + .25 * t) + RNG.normal(0, .0006)) for t in (-.5, -.2, .15, .5)]
            regs.append((LineString(pts).buffer(w, cap_style=3, join_style=2), -.0008, "alloy", .0006))
    dents = [(RNG.uniform(x0, x1), RNG.uniform(y0, y1), RNG.uniform(.008, .026), RNG.uniform(.0006, .0022)) for _ in range(RNG.poisson(P.area * 70 * grit))] if grit else []
    regs = [r for r in regs if not r[0].is_empty]
    # ---- every line that must be an edge ----
    verts, edges = [], []

    def ring(g, st):
        for q in polys(g):
            for r in [q.exterior] + list(q.interiors):
                r = shapely.segmentize(r, st) if r.length > st else r
                c = np.array(r.coords)[:-1]
                if len(c) < 3:
                    continue
                keep = [0]
                for i in range(1, len(c)):
                    if np.hypot(*(c[i] - c[keep[-1]])) > 2.5e-4:
                        keep.append(i)
                c = c[keep]
                if len(c) < 3:
                    continue
                b = len(verts)
                verts.extend(map(tuple, c))
                edges.extend((b + i, b + (i + 1) % len(c)) for i in range(len(c)))
    levels = [0, bv * .3, bv, bv * 1.7]
    for d in levels:
        ring(P.buffer(-d, join_style=2) if d else P, step)
    okP = shapely.set_precision(shapely.make_valid(P).buffer(0), 1e-6)
    for g, h, m_, s in regs:
        g = shapely.make_valid(shapely.set_precision(shapely.make_valid(g).buffer(0), 1e-6)).buffer(0)
        ring(shapely.intersection(g, okP, grid_size=1e-6), step)
        ring(shapely.intersection(g.buffer(s, join_style=2), okP, grid_size=1e-6), step)
    nx, ny = max(1, int((x1 - x0) / step)), max(1, int((y1 - y0) / step))
    X, Y = np.meshgrid(np.linspace(x0, x1, nx + 1), np.linspace(y0, y1, ny + 1))
    X = (X + (np.arange(ny + 1) % 2)[:, None] * step * .5).ravel()
    Y = Y.ravel()
    ok = shapely.contains_xy(P.buffer(-bv * 2.2), X, Y)
    for g, h, m_, s in regs:
        ok &= ~shapely.contains_xy(g.buffer(s + .0008).difference(g.buffer(-.0008)), X, Y)
    verts.extend(zip(X[ok], Y[ok]))
    o = delaunay_2d_cdt([Vector(v) for v in verts], edges, [], 0, 1e-5)
    V = np.array([tuple(v) for v in o[0]])
    F = np.array([tuple(q) for q in o[2]])
    c = V[F].mean(1)
    a2 = np.cross(np.c_[V[F[:, 1]] - V[F[:, 0]], np.zeros(len(F))], np.c_[V[F[:, 2]] - V[F[:, 0]], np.zeros(len(F))])[:, 2]
    F[a2 < 0] = F[a2 < 0][:, ::-1]
    F = F[shapely.contains_xy(P, c[:, 0], c[:, 1]) & (np.abs(a2) > 1e-10)]
    c = V[F].mean(1)
    pt = shapely.points(V)
    d = shapely.distance(P.boundary, pt)
    e = np.clip(d / bv, 0, 1)
    z = th - bv * (1 - np.sqrt(1 - (1 - e) ** 2))
    mid = np.full(len(F), MI[mat], int)
    for g, h, m_, s in regs:
        z += h * np.clip(1 - shapely.distance(g, pt) / s, 0, 1)
        if m_:
            mid[shapely.contains_xy(g, c[:, 0], c[:, 1])] = MI[m_]
    for cx, cy, r, h in dents:
        z -= h * np.exp(-((V[:, 0] - cx) ** 2 + (V[:, 1] - cy) ** 2) / (r * r / 3)) * np.clip(d / .008, 0, 1)
    n = normal(f, V[:, 0], V[:, 1])
    B = f(V[:, 0], V[:, 1])
    W3 = B + n * z[:, None]
    bm = bmesh.new()
    vs = [bm.verts.new(p) for p in W3]
    cnt = {}
    for t, m_ in zip(F, mid):
        try:
            q = bm.faces.new([vs[i] for i in t])
        except ValueError:
            continue
        q.material_index = m_ + 100
        for i, j in ((0, 1), (1, 2), (2, 0)):
            cnt[(t[i], t[j])] = m_
    low = {}
    wm = MI[wall or (trimmat if trim and trimclip is None else mat)] + 100
    for (i, j) in cnt:
        if (j, i) in cnt:
            continue
        for k in (i, j):
            if k not in low:
                low[k] = bm.verts.new(B[k] - n[k] * back)
        q = bm.faces.new((vs[j], vs[i], low[i], low[j]))
        q.material_index = wm
    if two:
        iv = [low.get(i) or bm.verts.new(p) for i, p in enumerate(B - n * back)]
        for t, m_ in zip(F, mid):
            try:
                bm.faces.new([iv[i] for i in t[::-1]]).material_index = (MI[mat] if m_ == MI["alloy"] else m_) + 100
            except ValueError:
                pass
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
    part.add(bm, None, mat)
    pts = []
    if isinstance(rivets, (list, tuple)):
        pts = [p + ((trimmat if trim and d_ < trim else None),) if False else p for p in rivets for d_ in (0,)]
    elif rivets:
        for q in polys(P.buffer(-rin, join_style=2)):
            r_ = q.exterior
            k = max(3, int(r_.length / rivets))
            pts += [(r_.interpolate((i + .5) / k, normalized=True).x, r_.interpolate((i + .5) / k, normalized=True).y) for i in range(k)]
    lz = triml if trim and rin < trim else 0
    for x, y in pts:
        if RNG.random() < .04 * grit:
            continue  # one is missing here and there
        part.add(lathe([(rr * 1.35, -.001), (rr * 1.35, .0004), (rr, .0008), (rr * .8, rr * .5), (0, rr * .62)], 9), on(f, x, y, th + lz), rmat)
    f.th = th
    return f


def emb(part, f, x, y, shapes, lift, h=.003, mat="brass", roll=0, step=.006):
    """A cut-out badge standing on a map: a list of outlines (holes by a second list entry are not needed: overlap is fine)."""
    for s in shapes:
        g = aff.translate(aff.rotate(s if hasattr(s, "buffer") else Polygon(s).buffer(0), roll, origin=(0, 0)), x, y)
        for q in polys(g):
            fl = lambda X, Y, f=f: f(X, Y) + normal(f, X, Y) * lift
            rel(part, fl, q, h, mat, bv=min(.0012, h * .5), back=.002, grit=0, step=step)


def orbit(r, ball=True):
    """The orbit star of the Concord (docs/design/imperial-style.md, "Emblems"): a four-pointed star in an open ring with one small moon."""
    star_ = Polygon([(x * r, y * r) for x, y in ((0, 1.30), (.15, .15), (.66, 0), (.15, -.15), (0, -1.55), (-.15, -.15), (-.66, 0), (-.15, .15))])
    a = [math.radians(t) for t in np.linspace(-58, 238, 49)]
    ring_ = Polygon([(r * math.cos(t), r * math.sin(t)) for t in a] + [(.84 * r * math.cos(t), .84 * r * math.sin(t)) for t in a[::-1]])
    g = unary_union([star_, ring_])
    return [g] + ([Point(.92 * r * math.cos(math.radians(40)), .92 * r * math.sin(math.radians(40))).buffer(.15 * r, 8)] if ball else [])


ON_MARK = []
MARKS = []  # every place the emblem stands on: filled while a piece is built, read by new_emblem.py


def insignia(part, f, x, y, r, lift, h=.003, kind="free", stand_in=None, mat="brass", step=.006, on_map=None, nr=None, cover=()):
    """The Concord's emblem (emblem.py) on a map at x, y; r is its ring. The painter only sees a plain stand-in, because the emblem brings its own
    finished picture: new_emblem.py takes the stand-in off the painted piece and lays the emblem there. kind: "free", "medal" (on its engraved
    disc) or "cloth" (woven). stand_in: outlines, drawn at once, or None when the caller draws it as a painted mark. on_map and nr: the emblem's
    own surface and size where they differ from the stand-in's. cover: shapes (bmesh, matrix, slot) that belong to the stand-in."""
    base = part
    while hasattr(base, "p") and not hasattr(base, "bm"):
        base = base.p
    a = len(base.bm.verts)
    for s in stand_in or []:
        emb(part, f, x, y, [s], lift, h, mat, 0, step)
    for bm, m, slot in cover:
        part.add(bm, m, slot)
    MARKS.append(dict(part=base, to=part, old=(a, len(base.bm.verts)), f=on_map or f, under=f, was=r, x=x, y=y, r=nr or r, lift=lift, h=h, kind=kind, painted=stand_in is None))
    if ON_MARK:
        ON_MARK[0](MARKS[-1])  # now, not after the build: many maps hang on names that change further down in the script


def star8(r):
    """The eight-pointed star of the Concord: four long points, four short, each with a ridge."""
    return [Polygon(star(r * .62, r * .20, 8, 90, None)), Polygon(star(r, r * .17, 4, 90)).buffer(0)]


def sun(r):
    return [Point(0, 0).buffer(r * .40, 8)] + [aff.rotate(Polygon([(-r * .13, r * .46), (r * .13, r * .46), (0, r)]), a, origin=(0, 0)) for a in range(0, 360, 36)]


def laurel(r, n=8):
    """Two branches round a badge."""
    out = []
    for sg in (-1, 1):
        for i in range(n):
            a = math.radians(-82 + i * 128 / n)
            x, y = sg * r * math.cos(a), r * math.sin(a)
            for t in (24, -30):
                g = Polygon([(0, 0), (r * .10, r * .055), (r * .30, 0), (r * .10, -r * .055)])
                ang = math.degrees(a) + 90 + t
                g = aff.rotate(g, ang, origin=(0, 0))
                if sg < 0:
                    g = aff.scale(g, -1, 1, origin=(0, 0))
                out.append(aff.translate(g, x, y))
        out.append(LineString([(sg * r * math.cos(math.radians(a)), r * math.sin(math.radians(a))) for a in range(-88, 44, 12)]).buffer(r * .022))
    return out


class Side(Part):
    """Draws on a part from the left; s = -1 flips it to the right."""

    def __init__(self, part, s=1):
        self.p, self.s = part, s

    def add(self, bm, m=None, mat="armour", smooth=True, sym=False):
        self.p.add(bm, (MIRROR @ (m or Matrix())) if self.s < 0 else m, mat, smooth, sym)
        return self


def hose(part, pts, r, mat="rubber", ribs=.009, ends="steel"):
    """A ribbed hose with a metal collar at both ends."""
    part.tube(pts, r, mat, 12, ribs=ribs)
    if ends:
        for a, b in ((pts[0], pts[1]), (pts[-1], pts[-2])):
            d = Vector(b) - Vector(a)
            part.add(lathe([(r * .7, -.004), (r * 1.35, -.004), (r * 1.35, .010), (r * 1.5, .012), (r * 1.5, .020), (r * 1.2, .024), (r * .8, .024)], 18), T(*a) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4(), ends)


def hub(part, m, r, h=.018, mat="steel", core="gun", slot=True):
    """A joint disc: stepped rim, sunk face, a slot."""
    part.add(lathe([(r * .9, -.01), (r, -.004), (r, h * .55), (r * .93, h * .8), (r * .80, h * .8), (r * .76, h * .45), (r * .52, h * .45), (r * .48, h), (r * .30, h * 1.05), (0, h * 1.05)], 36), m, mat)
    if slot:
        part.add(box((r * .62, r * .11, .004), .0008, 1), m @ T(0, 0, h * 1.05) @ R("z", 35), core)
    for i in range(6):
        a = math.radians(60 * i)
        part.add(cyl(r * .07, .004, .0006, 6), m @ T(r * .64 * math.cos(a), r * .64 * math.sin(a), h * .5), core, smooth=False)


def pouch(part, m, w, h, d, mat="polymer"):
    """A worn belt pouch: body, flap, strap, press stud."""
    part.add(box((w, h, d), min(w, d) * .22, 3), m @ T(0, 0, d / 2), mat)
    part.add(box((w * 1.06, h * .46, d * 1.05), min(w, d) * .20, 3), m @ T(0, h * .30, d * .56), mat)
    part.add(box((w * .24, h * .44, .004), .0014, 2), m @ T(0, h * .02, d * 1.09), mat)
    part.add(ball(.0042, 9, .6), m @ T(0, -h * .13, d * 1.11), "steel")
    for s in (-1, 1):
        part.add(box((w * .06, h * .30, d * .8), .002, 1), m @ T(s * w * .52, -h * .22, d * .5), mat)


def buckle(part, m, w, h=.03):
    """A square strap buckle in blackened steel."""
    for a, b, x, y in ((w, h * .18, 0, h * .42), (w, h * .18, 0, -h * .42), (w * .16, h, w * .44, 0), (w * .16, h, -w * .44, 0), (w * .5, h * .16, 0, 0)):
        part.add(box((a, b, .006), .0014, 1), m @ T(x, y, .003), "steel")


def strap(part, pts, ups, w, th=.0035, mat="polymer"):
    """A flat strap through points; ups: its outward side at each."""
    P = np.array(pts, float)
    N = np.array(ups, float) if np.ndim(ups) == 2 else np.repeat([ups], len(P), 0)
    t = np.linspace(0, len(P) - 1, (len(P) - 1) * 6 + 1)
    from scipy.interpolate import CubicSpline
    k = np.arange(len(P))
    C = CubicSpline(k, P)(t) if len(P) > 2 else np.stack([np.interp(t, k, P[:, i]) for i in range(3)], 1)
    U = np.stack([np.interp(t, k, N[:, i]) for i in range(3)], 1)
    bm = bmesh.new()
    rows = []
    for i in range(len(C)):
        d = C[min(i + 1, len(C) - 1)] - C[max(i - 1, 0)]
        d /= np.linalg.norm(d)
        u = U[i] - d * U[i].dot(d)
        u /= np.linalg.norm(u)
        s = np.cross(d, u)
        rows.append([bm.verts.new(C[i] + s * w * a + u * th * b) for a, b in ((-.5, 0), (-.5, .7), (-.42, 1), (-.38, .8), (.38, .8), (.42, 1), (.5, .7), (.5, 0))])
    for a, b in zip(rows, rows[1:]):
        for i in range(8):
            j = (i + 1) % 8
            bm.faces.new((a[i], b[i], b[j], a[j]))
    bm.faces.new(rows[0])
    bm.faces.new(rows[-1][::-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    part.add(bm, None, mat)
