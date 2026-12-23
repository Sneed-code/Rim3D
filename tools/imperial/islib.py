"""Imperial ship kit: the modelling library (runs inside Blender's Python, bpy 5.3).

A Kit collects faces in metres: x to port, y towards the stern, z up. Armour is real plates: `armour` wraps any convex
block in chamfered plates of uneven size with dark gaps between them, so no piece needs its own texture. Faces carry UVs in
real metres (6 m a repeat, v up the plate) and a vertex colour: r = tone of the plate, g = worn edge, b = dirt, a = 1 - heat.
Every plate also knows where on itself a point is: UV layer "Plate" = metres from its lower left corner, "PlateSize" = its
width and height (0 for anything that is no plate; the height is negative indoors, where things are kept clean). The material uses them for runs, rust and dirt that follow each plate and
for the details of the shared IS_Detail sheet, without a single extra triangle.
"""
import math
import random

import bpy  # noqa: I001
import bmesh
import numpy as np
from mathutils import Euler, Matrix, Vector

TILE = {"IS_Solar": 3.0, "IS_Floor": 6.0, "IS_Deck": 5.0, "IS_Cloth": 3.0, "IS_ClothGold": 3.0, "IS_Leather": 1.6, "IS_LeatherRed": 1.6,
        "CS_White": 4.0, "CS_Grey": 4.0, "CS_Dark": 4.0}
PLAIN = {"IS_Lit", "IS_Cyan", "IS_Red", "IS_Glass", "IS_Hazard", "IS_Screen"}


def T(x=0, y=0, z=0):
    return Matrix.Translation((x, y, z))


def R(x=0, y=0, z=0):
    return Euler((math.radians(x), math.radians(y), math.radians(z))).to_matrix().to_4x4()


def S(x=1, y=1, z=1):
    return Matrix.Diagonal((x, y, z, 1))


def basis(o, n, up=(0, 0, 1)):
    """Frame at o whose z looks along n, y as near to `up` as it gets."""
    n = Vector(n).normalized()
    u = Vector(up)
    u = u - n * u.dot(n)
    u = (u if u.length > 1e-4 else n.orthogonal()).normalized()
    m = Matrix((u.cross(n), u, n)).transposed().to_4x4()
    m.translation = Vector(o)
    return m


def newell(P):
    n = Vector((0, 0, 0))
    for i in range(len(P)):
        a, b = P[i], P[(i + 1) % len(P)]
        n += Vector(((a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y)))
    return n.normalized() if n.length > 1e-12 else Vector((0, 0, 1))


def inset(P, d):
    """Polygon (2D Vectors, anticlockwise) moved in by d."""
    out = []
    n = len(P)
    for i in range(n):
        a, b, c = P[i - 1], P[i], P[(i + 1) % n]
        e1, e2 = b - a, c - b
        if e1.length < 1e-6 or e2.length < 1e-6:
            out.append(b.copy())
            continue
        e1.normalize()
        e2.normalize()
        h = Vector((-e1.y, e1.x)) + Vector((-e2.y, e2.x))
        h = h / max(.3, h.length_squared / 2)
        out.append(b + h * d)
    return out


def area(P):
    return sum(P[i].x * P[(i + 1) % len(P)].y - P[(i + 1) % len(P)].x * P[i].y for i in range(len(P))) / 2


def cut(P, ax, k):
    """Convex 2D polygon split by the line axis `ax` = k."""
    lo, hi = [], []
    for i in range(len(P)):
        a, b = P[i], P[(i + 1) % len(P)]
        if a[ax] <= k:
            lo.append(a)
        if a[ax] >= k:
            hi.append(a)
        if (a[ax] - k) * (b[ax] - k) < 0:
            q = a.lerp(b, (k - a[ax]) / (b[ax] - a[ax]))
            lo.append(q)
            hi.append(q)
    return lo, hi


class Kit:
    def __init__(self, name, seed=None):
        self.name = name
        self.M = Matrix.Identity(4)
        self.rng = random.Random(seed or name)
        self.own = random.Random(5)                                                     # for looks added later: keeps every layout drawn from rng as it was
        self.v, self.f, self.m, self.uv, self.col, self.sm, self.pl = [], [], [], [], [], [], []
        self.fine = 1.0                                                                 # sheets this many times finer (rooms, seen from close)
        self.pfine = 1.0                                                                # plates count as this many times bigger, so a small craft gets finer rivets, seams and runs
        self.boltr = .028
        self.up = None                                                                  # a Vector: which way is up for grain and rain runs, for a part that stands turned
        self.swap = {}                                                                  # material names to use in place of others
        self.nrm = {}
        self.soot = None                                                                # function (point) -> 0..1, blackened by fire or dust
        self.heat = None                                                                # function (point) -> 0..1, for hot metal

    # ---- transforms
    def at(self, m):
        return _At(self, m)

    # ---- faces
    def add(self, V, F, mat, tone=None, edge=None, smooth=False, uvo=None, uvs=None, dirt=0.0, pl=None, nrm=None):
        """V points, F index lists, mat one name or one a face, edge: which faces are worn edges (list of 0..1).
        nrm: a normal for each point, for shapes whose form is in their own sheet of bumps (the emblem)."""
        base = len(self.v)
        W = [self.M @ Vector(p) for p in V]
        self.v.extend(W)
        Q3 = self.M.to_3x3()
        flip = Q3.determinant() < 0
        tone = self.rng.uniform(.42, .58) if tone is None else tone
        uvo = (self.rng.random(), self.rng.random()) if uvo is None else uvo
        for k, f in enumerate(F):
            f = list(f)[::-1] if flip else list(f)
            P = [W[i] for i in f]
            m = mat if isinstance(mat, str) else mat[k]
            m = self.swap.get(m, m)
            self.f.append([base + i for i in f])
            self.m.append(m)
            self.sm.append(smooth)
            if nrm:
                self.nrm[len(self.f) - 1] = [(Q3 @ Vector(nrm[i])).normalized() for i in f]
            self.col.append((tone, edge[k] if edge else 0.0, dirt))
            q = [pl[i] for i in f] if pl else None
            q = q if q else [(0, 0, 0, 0)] * len(f)
            if self.fine > 1:                                                           # indoors: kept clean, told by a height below zero
                q = [(a, b, w, -max(h, .001)) for a, b, w, h in q]
            self.pl.append(q)
            if self.heat:
                self.hot = getattr(self, "hot", {})
                self.hot[len(self.f) - 1] = [min(1, max(0, self.heat(p))) for p in P]
            if uvs and uvs[k]:
                self.uv.append(uvs[k][::-1] if flip else uvs[k])
                continue
            n = newell(P)
            s = (1.0 if m.startswith("CS_") else self.fine) / TILE.get(m, 6.0)              # CS_ sheets are drawn at a small craft's real size
            if self.up and abs(n.dot(self.up)) < .85:
                w = (self.up - n * n.dot(self.up)).normalized()
                u = w.cross(n)
                self.uv.append([(p.dot(u) * s + uvo[0], p.dot(w) * s + uvo[1]) for p in P])
            elif abs(n.z) > .85:
                self.uv.append([(p.x * s + uvo[0], p.y * s + uvo[1]) for p in P])
            else:
                u = Vector((-n.y, n.x, 0)).normalized()
                w = n.cross(u)
                self.uv.append([(p.dot(u) * s + uvo[0], p.dot(w) * s + uvo[1]) for p in P])

    def plate(self, P, t, mat, ch=.03, tone=None, base=0.0, back=False, edgemat=None):
        """Chamfered plate standing t proud of the 3D polygon P (anticlockwise seen from outside)."""
        P = [Vector(p) for p in P]
        n = newell(P)
        B = basis(P[0], n)
        Bi = B.inverted()
        Q = [(Bi @ p).to_2d() for p in P]
        I = inset(Q, ch)
        if area(I) <= 0 or area(Q) <= 1e-4:
            return
        N = len(Q)
        V = [B @ Vector((q.x, q.y, base)) for q in Q] + [B @ Vector((q.x, q.y, t - ch)) for q in Q] + [B @ Vector((q.x, q.y, t)) for q in I]
        F, e = [], []
        for i in range(N):
            j = (i + 1) % N
            F.append((i, j, N + j, N + i))
            e.append(.35)
            F.append((N + i, N + j, 2 * N + j, 2 * N + i))
            e.append(1.0)
        F.append(tuple(range(2 * N, 3 * N)))
        e.append(0.0)
        if back:
            F.append(tuple(range(N))[::-1])
            e.append(0.0)
        D = basis((0, 0, 0), n)                                                         # across and up the plate, whatever its first corner was
        Z = [(p.dot(D.col[0].to_3d()), p.dot(D.col[1].to_3d())) for p in V]
        x0, y0 = min(z[0] for z in Z), min(z[1] for z in Z)
        w, h = max(z[0] for z in Z) - x0, max(z[1] for z in Z) - y0
        self.add(V, F, mat, tone, e, pl=[((a - x0) * self.pfine, (b - y0) * self.pfine, w * self.pfine, h * self.pfine) for a, b in Z])

    def box(self, c, s, mat, ch=.02, tone=None, rot=None):
        c, s = Vector(c), Vector(s)
        h = s / 2
        with self.at(T(*c) @ (R(*rot) if rot else Matrix.Identity(4))):
            self.prism([(-h.x, -h.y), (h.x, -h.y), (h.x, h.y), (-h.x, h.y)], -h.z, h.z, mat, min(ch, min(h) * .6), tone)

    def bar(self, a, b, w, h, mat, ch=.02, up=(0, 0, 1), tone=None):
        """Square bar from a to b, w across, h along `up`."""
        a, b = Vector(a), Vector(b)
        L = (b - a).length
        if L < 1e-4:
            return
        with self.at(basis((a + b) / 2, b - a, up)):
            self.prism([(-w / 2, -h / 2), (w / 2, -h / 2), (w / 2, h / 2), (-w / 2, h / 2)], -L / 2, L / 2, mat, min(ch, w * .3, h * .3), tone)

    def prism(self, P, z0, z1, mat, ch=.02, tone=None, top=None):
        """2D polygon stood up from z0 to z1 with chamfered rims; `top` gives the upper polygon if it differs."""
        P = [Vector(p[:2]) for p in P]
        Q = [Vector(p[:2]) for p in top] if top else P
        if area(P) < 0:
            P, Q = P[::-1], Q[::-1]
        rs = [([*inset(P, ch)], z0), (P, z0 + ch), (Q, z1 - ch), ([*inset(Q, ch)], z1)] if ch > 0 else [(P, z0), (Q, z1)]
        N = len(P)
        V = [(p.x, p.y, z) for r, z in rs for p in r]
        F, e = [], []
        for r in range(len(rs) - 1):
            for i in range(N):
                j = (i + 1) % N
                F.append((r * N + i, r * N + j, (r + 1) * N + j, (r + 1) * N + i))
                e.append(1.0 if ch > 0 and r != 1 else 0.0)
        F += [tuple(range(N))[::-1], tuple((len(rs) - 1) * N + i for i in range(N))]
        e += [0, 0]
        self.add(V, F, mat, tone, e)

    def solid(self, pts, mat, ch=.05, tone=None, faces=None):
        """Convex block round the points, chamfered. Returns its flat faces [(points, normal)] before the chamfer."""
        bm = bmesh.new()
        for p in pts:
            bm.verts.new(p)
        r = bmesh.ops.convex_hull(bm, input=bm.verts)
        bmesh.ops.delete(bm, geom=list({g for g in r["geom_interior"] + r["geom_unused"] if isinstance(g, bmesh.types.BMVert)}), context="VERTS")
        bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(1.0), verts=bm.verts, edges=bm.edges)
        bm.normal_update()
        out = [([v.co.copy() for v in f.verts], f.normal.copy()) for f in bm.faces]
        old = [(f.normal.copy(), f.calc_center_median()) for f in bm.faces]
        if ch > 0:
            bmesh.ops.bevel(bm, geom=bm.edges[:], offset=ch, segments=1, affect="EDGES", clamp_overlap=True, profile=.5)
            bm.normal_update()
        bm.verts.index_update()
        e = [0.0 if any(f.normal.dot(n) > .9995 and abs((f.calc_center_median() - c).dot(n)) < 1e-3 for n, c in old) else 1.0 for f in bm.faces]
        self.add([v.co.copy() for v in bm.verts], [[v.index for v in f.verts] for f in bm.faces], mat, tone, e)
        bm.free()
        return out

    def plates(self, P, mat, size=(2.2, 5.0), t=(.05, .16), gap=.035, ch=.025, spread=.12, detail=.25, mats=None, axis=None):
        """Covers a flat convex polygon with uneven armour plates. mats: [(material, share)] mixes a few others in."""
        size, spread = (size[0] * 1.3, size[1] * 1.35), spread * .5                      # fewer, calmer plates: the detail sheet does the rest
        P = [Vector(p) for p in P]
        n = newell(P)
        up = self.up if self.up and abs(n.dot(self.up)) < .93 else Vector((0, 0, 1)) if abs(n.z) < .93 else Vector(axis or (0, 1, 0))
        B = basis(P[0], n, up)
        Bi = B.inverted()
        Q = [(Bi @ p).to_2d() for p in P]
        rng = self.rng
        done = []

        def split(q, depth):
            xs, ys = [p.x for p in q], [p.y for p in q]
            w, h = max(xs) - min(xs), max(ys) - min(ys)
            lim = rng.uniform(*size)
            if depth > 9 or (w <= lim * 1.25 and h <= lim * .8) or (depth > 2 and rng.random() < .05 and max(w, h) < size[1] * 1.5):
                done.append(q)
                return
            ax = 0 if w * .72 > h else 1
            lo, hi = (min(xs), max(xs)) if ax == 0 else (min(ys), max(ys))
            k = lo + (hi - lo) * rng.choice((.36, .42, .5, .5, .58, .64))
            for c in cut(q, ax, k):
                if len(c) >= 3 and area(c) > .02:
                    split(c, depth + 1)

        split(Q, 0)
        for q in done:
            I = inset(q, gap / 2)
            if area(I) < .03:
                continue
            m = mat
            if mats:
                r = rng.random()
                for name, share in mats:
                    if r < share:
                        m = name
                        break
                    r -= share
            th = rng.uniform(*t)
            tone = .5 + rng.uniform(-spread, spread) - (rng.random() < .13) * spread
            xs, ys = [p.x for p in I], [p.y for p in I]
            w, h = max(xs) - min(xs), max(ys) - min(ys)
            if len(I) == 4 and min(w, h) > 1.0 and rng.random() < .22:          # a corner taken off
                c = min(w, h) * rng.uniform(.15, .3)
                i = rng.randrange(4)
                a, b, d = I[i - 1], I[i], I[(i + 1) % 4]
                I = [I[(i + 1 + k) % 4] for k in range(3)] + [b + (a - b).normalized() * c, b + (d - b).normalized() * c]
            self.plate([B @ Vector((p.x, p.y, 0)) for p in I], th, m, ch, tone)
            if rng.random() < detail and area(I) > 1.6 and len(I) >= 4:
                cx, cy = sum(p.x for p in I) / len(I), sum(p.y for p in I) / len(I)
                with self.at(B @ T(cx, cy, th)):
                    self.trinket(w * .5, h * .5, m, tone)
            if area(I) > .8 * (self.boltr / .028) ** 2:
                for p in inset(I, .11 * self.boltr / .028 + ch):
                    if rng.random() < .7:
                        with self.at(B @ T(p.x, p.y, th)):
                            self.bolt(self.boltr)

    def bolt(self, r=.03, mat="IS_Steel"):
        """Hexagon head with its corners turned off, on a washer; no two the same tone or turned the same way, grease round the foot."""
        q, t = self.own.uniform(0, 1), self.own.uniform(.34, .66)
        k = 6

        def ring(n, rad, z):
            return [(rad * math.cos(math.tau * (i / n + q)), rad * math.sin(math.tau * (i / n + q)), z) for i in range(n)]
        if self.fine <= 1:                                                              # outside: thousands of them, seen from metres
            self.add(ring(k, r, 0) + ring(k, r * .8, r * .7), [(i, (i + 1) % k, k + (i + 1) % k, k + i) for i in range(k)] + [tuple(range(k, 2 * k))],
                     mat, t, [1] * k + [0])
            return
        w = 10
        self.add(ring(w, r * 1.34, 0) + ring(w, r * 1.26, r * .16), [(i, (i + 1) % w, w + (i + 1) % w, w + i) for i in range(w)] + [tuple(range(w, 2 * w))],
                 mat, t - .08, [.7] * w + [0], dirt=.8, uvo=(self.own.random(), self.own.random()))
        self.add(ring(k, r, r * .14) + ring(k, r, r * .62) + ring(k, r * .84, r * .76),
                 [(j * k + i, j * k + (i + 1) % k, (j + 1) * k + (i + 1) % k, (j + 1) * k + i) for j in range(2) for i in range(k)] + [tuple(range(2 * k, 3 * k))],
                 mat, t, [.15] * k + [1] * k + [.1], dirt=.12)

    def trinket(self, w, h, mat, tone):
        """Something small on a plate: hatch, vent, handle, welded patch."""
        rng = self.rng
        k = rng.randrange(6)
        x, y = rng.uniform(-w * .4, w * .4), rng.uniform(-h * .4, h * .4)
        with self.at(T(x, y, 0)):
            if k == 0:                                                                  # raised hatch
                a, b = min(w, rng.uniform(.6, 1.3)), min(h, rng.uniform(.5, 1.0))
                self.box((0, 0, .03), (a, b, .1), mat, .02, tone - .04)
                self.box((a * .32, 0, .1), (.05, b * .45, .05), "IS_Steel", .01)
            elif k == 1:                                                                # vent slats
                a, b = min(w, rng.uniform(.7, 1.4)), min(h, .7)
                self.box((0, 0, .0), (a, b, .07), "IS_Dark", .015)
                for i in range(int(a / .13)):
                    self.box((-a / 2 + .09 + i * .13, 0, .05), (.04, b * .82, .05), "IS_Steel", .01, rot=(0, 30, 0))
            elif k == 2:                                                                # grab rail
                self.box((-.3, 0, .06), (.04, .04, .14), "IS_Steel", .01)
                self.box((.3, 0, .06), (.04, .04, .14), "IS_Steel", .01)
                self.box((0, 0, .14), (.68, .045, .045), "IS_Steel", .01)
            elif k == 3:                                                                # patch
                a, b = min(w, rng.uniform(.5, 1.5)), min(h, rng.uniform(.4, .9))
                self.box((0, 0, .01), (a, b, .06), mat, .012, tone + rng.choice((-.12, .1)))
            elif k == 4:                                                                # filler cap
                self.cyl((0, 0, -.02), (0, 0, .07), .2, "IS_Steel", 12, ch=.02)
                self.cyl((0, 0, .06), (0, 0, .1), .11, "IS_Dark", 10, ch=.01)
            else:                                                                       # little conduit run
                L = min(w, rng.uniform(.8, 2.2))
                for i in range(rng.choice((1, 2, 3))):
                    self.cyl((-L / 2, i * .1, .05), (L / 2, i * .1, .05), .035, "IS_Steel", 6, ch=0)
                for s in (-1, 1):
                    self.box((s * L / 2, .1, .05), (.16, .36, .14), "IS_Dark", .02)

    def armour(self, pts, mat, size=(2.2, 5.0), under="IS_Dark", skip=None, face=None, back=.06, **kw):
        """A convex block wrapped in plates. skip(normal, centre) leaves a face bare; face(normal, centre) -> plate options."""
        c = sum((Vector(p) for p in pts), Vector()) / len(pts)
        for P, n in self.solid(pts, under, .02, .35):
            m = sum(P, Vector()) / len(P)
            if skip and skip(n, m):
                continue
            o = dict(kw, mat=mat, size=size)
            if face:
                o.update(face(n, m) or {})
            self.plates(P, **o)
        return c

    def ring(self, P, w, t, mat="IS_Gold", ch=.04, base=0.0, tone=None):
        """Mitred frame just inside the 3D polygon P: w wide, t proud."""
        P = [Vector(p) for p in P]
        B = basis(P[0], newell(P))
        Bi = B.inverted()
        Q = [(Bi @ p).to_2d() for p in P]
        rs = [(Q, base), (Q, t - ch), (inset(Q, ch), t), (inset(Q, w - ch), t), (inset(Q, w), t - ch), (inset(Q, w), base)]
        N = len(Q)
        V = [B @ Vector((q.x, q.y, z)) for r, z in rs for q in r]
        F, e = [], []
        for r in range(5):
            for i in range(N):
                j = (i + 1) % N
                F.append((r * N + i, r * N + j, (r + 1) * N + j, (r + 1) * N + i))
                e.append(1.0 if r in (1, 3) else 0.0)
        self.add(V, F, mat, tone, e)

    def cyl(self, a, b, r, mat, seg=16, r2=None, ch=.02, tone=None, cap=True):
        a, b = Vector(a), Vector(b)
        L = (b - a).length
        r2 = r if r2 is None else r2
        ch = min(ch, L * .3, max(min(r, r2), .01) * .5)
        prof = [(r - ch, 0), (r, ch), (r2, L - ch), (r2 - ch, L)] if ch > 0 else [(r, 0), (r2, L)]
        self.lathe(prof, mat, seg, basis(a, b - a), tone, cap)

    def lathe(self, prof, mat, seg=24, m=None, tone=None, cap=True, a0=0.0, a1=math.tau, mats=None):
        """Profile [(r, z)] turned about z."""
        if self.fine > 1 and 7 < seg < 16 and max(r for r, _ in prof) > .02 and abs(a1 - a0 - math.tau) < 1e-6:
            seg = 16                                                                    # seen from close: a pipe is round, not a bar with sides
        full = abs(a1 - a0 - math.tau) < 1e-6
        n = seg if full else seg + 1
        A = [a0 + (a1 - a0) * i / seg for i in range(n)]
        V = [(max(r, 1e-4) * math.cos(t), max(r, 1e-4) * math.sin(t), z) for r, z in prof for t in A]
        F, e, mm, uv = [], [], [], []
        L = 0.0
        rm = max(r for r, _ in prof)
        for k in range(len(prof) - 1):
            d = math.dist(prof[k], prof[k + 1])
            for i in range(seg):
                j = (i + 1) % n
                F.append((k * n + i, k * n + j, (k + 1) * n + j, (k + 1) * n + i))
                e.append(.6 if d < .06 else 0.0)
                mm.append(mats[k] if mats else (mat if isinstance(mat, str) else mat[k]))
                s = self.fine / TILE.get(mm[-1], 6.0)
                u0, u1 = A[i] * rm * s, (A[i] + (a1 - a0) / seg) * rm * s
                uv.append([(u0, L * s), (u1, L * s), (u1, (L + d) * s), (u0, (L + d) * s)])
            L += d
        if cap and full:
            if prof[0][0] > .001:
                F.append(tuple(range(n))[::-1])
                e.append(0)
                mm.append(mm[0])
                uv.append(None)
            if prof[-1][0] > .001:
                F.append(tuple((len(prof) - 1) * n + i for i in range(n)))
                e.append(0)
                mm.append(mm[-1])
                uv.append(None)
        with self.at(m or Matrix.Identity(4)):
            self.add(V, F, mm, tone, e, True, uvs=uv)

    def tube(self, pts, r, mat, seg=6, tone=None, smooth=True, flat=1.0, nrm=None):
        """Round bar through the points; r a number or one a point; flat squeezes it along nrm."""
        P = [Vector(p) for p in pts]
        if self.fine > 1 and (max(r) if isinstance(r, (list, tuple)) else r) > .014:
            seg = max(seg, 12)                                                          # seen from close: a pipe is round, not a six-sided bar
        rr = r if isinstance(r, (list, tuple)) else [r] * len(P)
        V, up = [], None
        for i, p in enumerate(P):
            d = (P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized()
            if nrm:
                up = (Vector(nrm) - d * Vector(nrm).dot(d)).normalized()
            else:
                up = d.orthogonal().normalized() if up is None else (up - d * up.dot(d)).normalized()
            s = d.cross(up)
            V += [p + (up * math.sin(math.tau * k / seg) * flat - s * math.cos(math.tau * k / seg)) * rr[i] for k in range(seg)]
        F = [(i * seg + k, i * seg + (k + 1) % seg, (i + 1) * seg + (k + 1) % seg, (i + 1) * seg + k) for i in range(len(P) - 1) for k in range(seg)]
        F += [tuple(range(seg))[::-1], tuple((len(P) - 1) * seg + k for k in range(seg))]
        self.add(V, F, mat, tone, None, smooth)

    def ball(self, c, r, mat, seg=12, sq=(1, 1, 1), tone=None):
        k = max(4, seg // 2)
        with self.at(T(*c) @ S(*sq)):
            self.lathe([(r * math.sin(math.pi * i / k), -r * math.cos(math.pi * i / k)) for i in range(k + 1)], mat, seg, None, tone, False)

    def rail(self, pts, h=1.1, step=1.8, mat="IS_Bronze"):
        """Guard rail along the points (walkable edges)."""
        P = [Vector(p) for p in pts]
        for a, b in zip(P, P[1:]):
            L = (b - a).length
            n = max(1, round(L / step))
            for i in range(n + 1):
                q = a.lerp(b, i / n)
                self.bar(q, q + Vector((0, 0, h)), .07, .07, mat, .01, (1, 0, 0))
            for z in (h, h * .55):
                self.bar(a + Vector((0, 0, z)), b + Vector((0, 0, z)), .06, .06, mat, .012)

    def windows(self, a, b, h, n, frame="IS_Gold", out=.12, glow="IS_Lit", fw=.09, tilt=None, gapk=.22):
        """A row of n lit panes between the lower corners a and b, h tall along the wall."""
        a, b = Vector(a), Vector(b)
        d = b - a
        up = Vector(tilt or (0, 0, 1)).normalized()
        nn = d.cross(up).normalized()
        w = d.length / n
        for i in range(n):
            p0 = a + d * ((i + gapk / 2) / n) + nn * .03
            p1 = a + d * ((i + 1 - gapk / 2) / n) + nn * .03
            Q = [p0, p1, p1 + up * h, p0 + up * h]
            self.add(Q, [(0, 1, 2, 3)], glow, self.rng.uniform(.25, .75), uvs=[[(0, 0), (1, 0), (1, 1), (0, 1)]])
            self.ring([q + (q - (p0 + p1 + up * h) / 2 + nn * 0).normalized() * fw for q in Q] if False else
                      [p0 - d.normalized() * fw - up * fw, p1 + d.normalized() * fw - up * fw, p1 + d.normalized() * fw + up * (h + fw), p0 - d.normalized() * fw + up * (h + fw)],
                      fw, out, frame, .02)
        return w

    def works(self, P, depth=.8, dens=1.0, mats=("IS_Dark", "IS_Steel", "IS_Deck"), lights=.05):
        """Machinery on a flat quad (a, b, c, d; d-a is up): boxes, pipes, ribs, a few lamps."""
        a, b, c, d = (Vector(p) for p in P)
        n = newell([a, b, c, d])
        w, h = (b - a).length, (d - a).length
        B = basis(a, n, d - a)
        if (b - a).dot(B.col[0].to_3d()) < 0:
            B = B @ T(-w, 0, 0)
        rng = self.rng
        with self.at(B):
            x = 0.0
            while x < w - .3:
                bw = min(rng.uniform(.5, 1.9), w - x)
                y = 0.0
                while y < h - .2:
                    bh = min(rng.uniform(.4, 1.8), h - y)
                    if rng.random() < .8 * dens:
                        z = rng.uniform(.12, .75) * depth
                        self.box((x + bw / 2, y + bh / 2, z / 2), (bw - .06, bh - .06, z), rng.choice(mats), .03, rng.uniform(.3, .6))
                        if rng.random() < .35:
                            for i in range(int(bw / .16)):
                                self.box((x + .12 + i * .16, y + bh / 2, z), (.05, bh * .7, .08), "IS_Steel", .01)
                        if rng.random() < lights * 1.6:
                            self.box((x + bw / 2, y + bh * .5, z + .02), (min(.36, bw * .4), .1, .05), "IS_Lit", .0, rng.uniform(.3, .8))
                    y += bh
                x += bw
            for _ in range(int(h * dens * .9)):
                y, r = rng.uniform(.1, h - .1), rng.uniform(.05, .14)
                self.cyl((0, y, depth * .85), (w, y, depth * .85), r, rng.choice(("IS_Steel", "IS_Dark", "IS_Bronze")), 8, ch=0)
            for _ in range(int(w * dens * .35)):
                x, r = rng.uniform(.1, w - .1), rng.uniform(.05, .12)
                self.cyl((x, 0, depth * .95), (x, h, depth * .95), r, rng.choice(("IS_Steel", "IS_Dark")), 8, ch=0)

    def dress(self, A, B, dens=1.0, mid=False):
        """Small working parts on the walls between two rings of corners (lower A, upper B): pipes, cable boxes, ladders,
        lamps, vents. They keep to the ends of each wall unless `mid`, so windows stay clear."""
        rng = self.rng
        n = len(A)
        for i in range(n):
            a, b, c, d = Vector(A[i]), Vector(A[(i + 1) % n]), Vector(B[(i + 1) % n]), Vector(B[i])
            w, up = (b - a).length, (c + d - a - b) / 2
            h = up.length
            if w < 1.6 or h < 1.2:
                continue
            f = Matrix(((b - a).normalized(), up.normalized(), (b - a).cross(up).normalized())).transposed().to_4x4()
            f.translation = a
            zones = [(.25, w - .25)] if mid else [(.25, min(1.7, w * .3)), (w - min(1.7, w * .3), w - .25)]
            with self.at(f):
                for x0, x1 in zones:
                    x = x0 + rng.uniform(0, .2)
                    while x < x1 - .1:
                        r = rng.random()
                        if rng.random() > dens:
                            x += .5
                            continue
                        if r < .30:                                                     # a pair of pipes with brackets
                            for k in range(rng.randint(1, 3)):
                                q = rng.uniform(.045, .08)
                                self.cyl((x, .1, .16), (x, h * rng.uniform(.75, .98), .16), q, rng.choice(("IS_Steel", "IS_Dark", "IS_Bronze")), 8, ch=0)
                                x += .2
                            for y in (.25, .7):
                                self.box((x - .3, h * y, .12), (.6, .09, .2), "IS_Steel", .015)
                            x += .15
                        elif r < .52:                                                   # junction box with a conduit up from it
                            q, y = rng.uniform(.35, .6), rng.uniform(.2, .55) * h
                            self.box((x + q / 2, y, .14), (q, q * rng.uniform(1, 1.6), .26), rng.choice(("IS_Grey", "IS_Dark", "IS_White")), .03)
                            self.box((x + q / 2, y + .1, .29), (q * .5, .12, .05), rng.choice(("IS_Steel", "IS_Bronze", "IS_Cyan")), .01)
                            self.cyl((x + q / 2, y, .1), (x + q / 2, h * .97, .1), .04, "IS_Steel", 6, ch=0)
                            x += q + .15
                        elif r < .66:                                                   # ladder
                            for e in (0, .42):
                                self.box((x + e, h / 2, .2), (.05, h * .96, .06), "IS_Steel", .008)
                            y = .2
                            while y < h - .1:
                                self.box((x + .21, y, .2), (.4, .04, .04), "IS_Steel", 0)
                                y += .33
                            x += .65
                        elif r < .84:                                                   # slim rib, gold capped now and then
                            self.box((x + .09, h * .5, .13), (.18, h * .94, .3), rng.choice(("IS_Dark", "IS_Steel")), .04)
                            self.box((x + .09, h * .93, .16), (.24, .16, .38), "IS_Gold" if rng.random() < .5 else "IS_Steel", .03)
                            x += .34
                        else:                                                           # caged lamp
                            y = h * rng.uniform(.6, .85)
                            self.box((x + .12, y, .1), (.24, .32, .2), "IS_Dark", .03)
                            self.box((x + .12, y - .02, .22), (.13, .18, .06), "IS_Lit", .02)
                            x += .45

    # ---- to Blender
    def mesh(self):
        me = bpy.data.meshes.new(self.name)
        nl = np.array([len(f) for f in self.f], np.int32)
        me.vertices.add(len(self.v))
        me.vertices.foreach_set("co", np.array(self.v, np.float32).ravel())
        me.loops.add(int(nl.sum()))
        me.loops.foreach_set("vertex_index", np.fromiter((i for f in self.f for i in f), np.int32))
        me.polygons.add(len(nl))
        me.polygons.foreach_set("loop_start", np.concatenate([[0], np.cumsum(nl)[:-1]]).astype(np.int32))
        names = sorted(set(self.m))
        look = {n: i for i, n in enumerate(names)}
        for n in names:
            me.materials.append(bpy.data.materials.get(n) or bpy.data.materials.new(n))
        me.polygons.foreach_set("material_index", np.array([look[m] for m in self.m], np.int32))
        me.polygons.foreach_set("use_smooth", np.array(self.sm, bool))
        uvl = me.uv_layers.new(name="UVMap")
        uvl.data.foreach_set("uv", np.fromiter((c for u in self.uv for p in u for c in p), np.float32))
        ca = me.color_attributes.new("Look", "BYTE_COLOR", "CORNER")
        ca.data.foreach_set("color_srgb", np.repeat(np.array([(*c, 1.0) for c in self.col], np.float32), nl, 0).ravel())
        if self.soot:                                                                   # darker towards what blows on it
            c4 = np.repeat(np.array([(*c, 1.0) for c in self.col], np.float32), nl, 0)
            at = np.fromiter((self.soot(self.v[i]) for f in self.f for i in f), np.float32)
            c4[:, 0] = np.maximum(c4[:, 0] * (1 - at) - .12 * at, 0)
            ca.data.foreach_set("color_srgb", c4.ravel())
        if getattr(self, "hot", None):                                                  # hot metal: alpha below 1
            al = np.ones(int(nl.sum()), np.float32)
            at = np.concatenate([[0], np.cumsum(nl)])
            for i, h in self.hot.items():
                al[at[i]:at[i + 1]] = 1 - np.array(h)
            c4 = np.repeat(np.array([(*c, 1.0) for c in self.col], np.float32), nl, 0)
            c4[:, 3] = al
            ca.data.foreach_set("color_srgb", c4.ravel())
        for n, c in (("Plate", 0), ("PlateSize", 2)):
            ul = me.uv_layers.new(name=n)
            ul.data.foreach_set("uv", np.fromiter((v for q in self.pl for t in q for v in t[c:c + 2]), np.float32))
        me.uv_layers["UVMap"].active_render = True
        me.update(calc_edges=True)
        me.validate()
        me.set_sharp_from_angle(angle=math.radians(38))
        if self.nrm and len(me.polygons) == len(self.f):
            cn = np.zeros(int(nl.sum()) * 3, np.float32)
            me.corner_normals.foreach_get("vector", cn)
            cn = cn.reshape(-1, 3)
            at = np.concatenate([[0], np.cumsum(nl)])
            for i, q in self.nrm.items():
                cn[at[i]:at[i + 1]] = q
            me.normals_split_custom_set(cn.tolist())
        return me

    def tris(self):
        return sum(len(f) - 2 for f in self.f)


class _At:
    def __init__(self, k, m):
        self.k, self.m = k, m

    def __enter__(self):
        self.old = self.k.M
        self.k.M = self.old @ self.m
        return self.k

    def __exit__(self, *a):
        self.k.M = self.old
