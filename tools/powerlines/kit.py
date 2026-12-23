"""Power line kit: the three poles and the fittings a hanging wire is held by (docs/design/power-wires.md).

Metres, z up, front towards -Y (the game's north), origin on the ground in the footprint's middle; the fittings' own origins
are said at each. Same modelling library as the building site and the robotics facility (tools/robotics/rflib.py), with
photographed fittings (Poly Haven "Modular Electricity Poles", CC0) taken apart and set where they belong.

Where the wires are held is the game's own numbers: data/defs/Things/BuildingsPowerPoles.json `wires.insulators`.
"""
import json
import math
import os
import sys

import bpy
import bmesh
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "robotics"))
import rflib  # noqa: E402
from rflib import Piece, R, T  # noqa: E402

rflib.MATS.update({"PL_Pole": (3, .9, "grain"), "PL_Log": (3, .9, "grain"), "PL_Parts": (1, 1, "given"), "PL_Zinc": (2, 2, "grain"),
                   "PL_Concrete": (2, 2, "box"), "PL_Glaze": (.5, .5, "box"), "PL_Wire": (.12, .038, "grain"), "PL_Soil": (1, 1, "box"), "PL_Copper": (.5, .5, "grain"),
                   "BS_Timber": (1, 1, "grain"), "BS_Tube": (1, 1, "grain"), "BS_Stone": (1, 1, "box")})
OWN = ["PL_Pole", "PL_Log", "PL_Parts", "PL_Zinc", "PL_Concrete", "PL_Glaze", "PL_Wire", "PL_Soil", "PL_Copper"]
SHARED = ["BS_Tube", "BS_Stone", "RF_Galv", "RF_Dark", "RF_Rubber", "RF_Steel"]
SRC = ""            # the source folder of fetch.py
KIT = {}
ZINC, WOOD = "PL_Zinc", "PL_Pole"


def insulators(name):
    with open(os.path.join(HERE, "..", "..", "data", "defs", "Things", "BuildingsPowerPoles.json"), encoding="utf-8") as f:
        d = next(q for q in json.load(f) if q["defName"] == name)["wires"]["insulators"]
    return [(d[i], -d[i + 1], d[i + 2]) for i in range(0, len(d), 3)]       # the game's y runs north, Blender's south


def piece(fn):
    KIT[fn.__name__] = fn
    return fn


def new(name):
    p = Piece(name, seed=name)
    p.scatter = 0.0
    return p


# ---- the photographed fittings
_parts = {}


def fitting(p, name, m, keep=None):
    """One of the scanned fittings, at matrix m. keep(lo, hi): which of its loose pieces (by their box)."""
    if not _parts:
        old = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=f"{SRC}/parts/modular_electricity_poles/modular_electricity_poles.gltf")
        for o in set(bpy.data.objects) - old:
            if o.type == "MESH" and not o.name.startswith("preset"):
                bm = bmesh.new()
                bm.from_mesh(o.data)
                bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
                bm.verts.ensure_lookup_table()
                uv = bm.loops.layers.uv[0]
                group, seen = [], {}
                for v in bm.verts:
                    if v in seen:
                        continue
                    stack, seen[v], g = [v], len(group), []
                    while stack:
                        a = stack.pop()
                        g.append(a)
                        for e in a.link_edges:
                            b = e.other_vert(a)
                            if b not in seen:
                                seen[b] = len(group)
                                stack.append(b)
                    group.append(g)
                isl = []
                for k, g in enumerate(group):
                    look = {v.index: i for i, v in enumerate(g)}
                    faces = {f for v in g for f in v.link_faces}
                    faces = sorted(faces, key=lambda f: f.index)
                    isl.append(([tuple(v.co) for v in g], [[look[v.index] for v in f.verts] for f in faces],
                                [[tuple(c[uv].uv) for c in f.loops] for f in faces]))
                _parts[o.name] = isl
                bm.free()
        for o in set(bpy.data.objects) - old:
            bpy.data.objects.remove(o)
    with p.at(m):
        for v, f, uvs in _parts[name]:
            if keep:
                lo = [min(c[i] for c in v) for i in range(3)]
                hi = [max(c[i] for c in v) for i in range(3)]
                if not keep(lo, hi):
                    continue
            p.add(v, f, "PL_Parts", uvs=uvs)
    return p


def S(x, y=None, z=None):
    return Matrix.Diagonal((x, x if y is None else y, x if z is None else z, 1))


def pin(p, at, k, turn=0.0):
    """A brown porcelain pin insulator whose top groove, where the wire is tied, is at `at`."""
    fitting(p, "insulator_01", T(*at) @ R(0, 0, turn) @ S(k) @ T(0, .115, -.105), lambda lo, hi: (lo[1] + hi[1]) / 2 > -.13 and hi[2] - lo[2] < .11)


def ring(p, x, y, z, r, turn=0.0, name="ring_small", h=1.6):
    fitting(p, name, T(x, y, z) @ R(0, 0, turn) @ S(r / .0745, r / .0745, h))


class Stem:
    """A pole's round trunk: tapered, a little bowed and never quite round."""

    def __init__(self, p, H, r0, r1, mat, bow=0.03, lean=(0, 0), wob=0.003, knots=0):
        self.H, self.r0, self.r1, self.bow, self.lean = H, r0, r1, bow, lean
        self.phase = p.rng.uniform(0, 6.28)
        seg, n = 32, max(10, int(H / 0.16))
        kn = [(p.rng.uniform(.08, .95) * H, p.rng.uniform(0, 6.28), p.rng.uniform(.006, .012)) for _ in range(knots)]
        ph = [p.rng.uniform(0, 6.28) for _ in range(4)]
        rings = []
        for i in range(n + 1):
            z = H * i / n
            r = self.r(z)
            row = []
            for k in range(seg):
                a = 2 * math.pi * k / seg
                q = r + wob * (math.sin(2 * a + ph[0] + z * .5) + .5 * math.sin(3 * a + ph[1] - z * 1.1) + .35 * math.sin(7 * a + ph[2]))
                for kz, ka, kh in kn:
                    da = math.atan2(math.sin(a - ka), math.cos(a - ka)) * r
                    q += kh * math.exp(-((z - kz) ** 2 + da * da) / .0022)
                c = self.at(z)
                row.append((c.x + q * math.cos(a), c.y + q * math.sin(a), z))
            rings.append(row)
        v = [q for row in rings for q in row]
        f, uv = [], []
        off = p.rng.random()
        for i in range(n):
            for k in range(seg):
                f.append((i * seg + k, i * seg + (k + 1) % seg, (i + 1) * seg + (k + 1) % seg, (i + 1) * seg + k))
                u0, u1, v0, v1 = off + H * i / n / 3, off + H * (i + 1) / n / 3, k / seg, (k + 1) / seg
                uv.append([(u0, v0), (u0, v1), (u1, v1), (u1, v0)])
        # the sawn top: end grain, its rings a little domed
        c = self.at(H)
        base = len(v)
        for rr, dz in ((.96, .006), (.6, .010), (.25, .011)):
            v += [(c.x + (q[0] - c.x) * rr, c.y + (q[1] - c.y) * rr, H + dz) for q in rings[-1]]
        last = n * seg
        for j in range(3):
            lo = last if j == 0 else base + (j - 1) * seg
            hi = base + j * seg
            for k in range(seg):
                f.append((lo + k, lo + (k + 1) % seg, hi + (k + 1) % seg, hi + k))
                uv.append([(.31 + .012 * j, k / seg), (.31 + .012 * j, (k + 1) / seg), (.322 + .012 * j, (k + 1) / seg), (.322 + .012 * j, k / seg)])
        f.append(tuple(base + 2 * seg + k for k in range(seg)))
        uv.append([(.36 + .008 * math.cos(2 * math.pi * k / seg), .5 + .02 * math.sin(2 * math.pi * k / seg)) for k in range(seg)])
        p.add(v, f, mat, uvs=uv)

    def r(self, z):
        return self.r0 + (self.r1 - self.r0) * z / self.H

    def at(self, z):
        b = self.bow * math.sin(math.pi * z / self.H)
        return Vector((self.lean[0] * z / self.H + b * math.cos(self.phase), self.lean[1] * z / self.H + b * math.sin(self.phase), z))

    def on(self, z, a, out=0.0):
        """A point on the skin, a in degrees (0 is +X, -90 the front)."""
        c, t = self.at(z), math.radians(a)
        return Vector((c.x + (self.r(z) + out) * math.cos(t), c.y + (self.r(z) + out) * math.sin(t), z))


def stem_band(p, s, z, h, mat, out=.0022, seg=26, overlap=30):
    """A strap round the trunk with its tail and a nail."""
    a0 = p.rng.uniform(0, 360)
    n = seg
    rows = [[], [], [], []]
    for i in range(n + 1):
        a = a0 + (360 + overlap) * i / n
        o = out + (.002 if a - a0 > 360 - 4 else 0)
        for k, (dz, dr) in enumerate(((-h / 2, -.004), (-h / 2, o), (h / 2, o), (h / 2, -.004))):
            rows[k].append(tuple(s.on(z + dz, a, dr)))
    for k in range(3):
        v = rows[k] + rows[k + 1]
        p.add(v, [(i, i + 1, n + 2 + i, n + 1 + i) for i in range(n)], mat)
    for a in (a0 + 8, a0 + overlap - 8):
        q = s.on(z, a, out)
        p.bolt(q, q - s.at(z), .0055, "RF_Dark", .003)


def staples(p, s, a, zs, r=.012):
    """Staples over a cable that runs down the trunk."""
    for z in zs:
        c = s.on(z, a, r * .6)
        n = (c - s.at(z)).normalized()
        t = Vector((0, 0, 1)).cross(n)
        p.tube([tuple(c + t * r * 1.25 - n * r), tuple(c + t * r * 1.1 + n * r * .8), tuple(c - t * r * 1.1 + n * r * .8), tuple(c - t * r * 1.25 - n * r)],
               .0022, "RF_Galv", 5, bend=.006)


def earth(p, r, h=.10, stones=9, big=.09):
    """Soil heaped and trodden round a foot, with the stones it was packed with."""
    seg, prof = 26, [(1.0, -.02), (.84, .012), (.66, .045), (.48, .078), (.33, .098), (.18, .10)]
    ph = [p.rng.uniform(0, 6.28) for _ in range(4)]
    rs = []
    for q, z in prof:
        row = []
        for k in range(seg):
            a = 2 * math.pi * k / seg
            w = 1 + .13 * math.sin(2 * a + ph[0]) + .09 * math.sin(5 * a + ph[1]) + .05 * math.sin(9 * a + ph[2])
            row.append((q * r * w * math.cos(a), q * r * w * math.sin(a), z * h / .10 * (1 + .25 * math.sin(3 * a + ph[3] + q * 5)) if z > 0 else z))
        rs.append(row)
    p.rings(rs, "PL_Soil", (False, False))
    for i in range(stones):
        a = 6.283 * (i + p.rng.uniform(-.3, .3)) / stones
        d = r * p.rng.uniform(.38, .72)
        s = big * p.rng.uniform(.5, 1.0)
        stone(p, (d * math.cos(a), d * math.sin(a), h * (1 - d / r) + s * .12), s)


def stone(p, c, s):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=2, radius=s)
    k = [Vector((p.rng.uniform(-1, 1), p.rng.uniform(-1, 1), p.rng.uniform(-1, 1))).normalized() for _ in range(9)]
    cut = [p.rng.uniform(.62, .9) * s for _ in k]
    for v in bm.verts:
        for n, d in zip(k, cut):
            over = v.co.dot(n) - d
            if over > 0:
                v.co -= n * over
        v.co.z *= .72
    bm.verts.ensure_lookup_table()
    with p.at(T(*c) @ R(p.rng.uniform(-20, 20), p.rng.uniform(-20, 20), p.rng.uniform(0, 360))):
        p.add([tuple(v.co) for v in bm.verts], [[v.index for v in f.verts] for f in bm.faces], "BS_Stone")
    bm.free()


def coil(p, m, r, turns, wire, mat="PL_Copper"):
    """Spare wire hung up in a coil about Z of m."""
    pts = []
    for i in range(turns * 12 + 1):
        a = 2 * math.pi * i / 12
        q = r + p.rng.uniform(-.012, .012)
        pts.append(tuple(m @ Vector((q * math.cos(a), q * math.sin(a), .02 * math.sin(i * 2.1) + .006 * (i // 12)))))
    p.tube(pts, wire, mat, 6)
    for a in (.4, 2.6, 4.4):
        c = m @ Vector((r * math.cos(a), r * math.sin(a), .012))
        with p.at(T(*c) @ R(0, 0, math.degrees(a)) @ R(90, 0, 0)):
            p.lathe([(.024, -.012), (.026, 0), (.024, .012)], "RF_Rubber", 9)


# ---- the wooden post
@piece
def PowerPost():
    p = new("PowerPost")
    ins = insulators("PowerPost")
    top = ins[0][2]
    s = Stem(p, top + .16, .112, .088, "PL_Log", bow=.045, lean=(.0, .0), wob=.0045, knots=12)
    earth(p, .43, .11, 10, .10)
    for a in (20, 140, 265):                                        # wedges driven in beside it
        c = s.on(.10, a, .035)
        p.box(c, (.05, .07, .32), WOOD, .006, rot=(p.rng.uniform(-6, 6), p.rng.uniform(-6, 6), a))
    zc = top - .150                                                 # the crosspiece: two boards that hold the trunk between them
    for sgn in (-1, 1):
        y = s.at(zc).y + sgn * (s.r(zc) + .012)
        p.box((s.at(zc).x + .01 * sgn, y, zc), (.74 + .03 * sgn, .040, .105), WOOD, .005, rot=(0, p.rng.uniform(-1, 1), p.rng.uniform(-1, 1)))
        for x in (-.05, .05):
            p.lathe([(.021, 0), (.021, .003), (.010, .0035), (.010, .011)], "RF_Dark", 10, T(s.at(zc).x + x, y + sgn * .020, zc + .02 * (1 if x > 0 else -1)) @ R(-90 * sgn, 0, 0))
    for x, y, z in ins:
        p.box((x, 0, zc + .058), (.10, .27, .016), ZINC, .003)      # a plate over both boards carries each insulator
        for sy in (-1, 1):
            p.bolt((x - .028, sy * .115, zc + .066), (0, 0, 1), .009, "RF_Dark", .007)
            p.bolt((x + .028, sy * .115, zc + .066), (0, 0, 1), .009, "RF_Dark", .007)
        p.cyl((x, 0, zc + .02), (x, 0, z - .06), .011, "RF_Galv", 10)
        p.lathe([(.021, 0), (.021, .012)], "RF_Galv", 6, T(x, 0, zc + .066))
        pin(p, (x, 0, z), 1.25, p.rng.uniform(0, 360))
        # bridging lead: from the insulator down into the box
        p.tube([(x, -.035, z - .015), (x * .9, -.13, z - .10), (x * .55, -.17, zc - .16), (.045 * (1 if x > 0 else -1), -.150, zc - .455)], .0075, "RF_Rubber", 7)
        for sy in (-1, 1):                                          # struts of flat iron
            a = Vector((x * .86, s.at(zc).y + sy * (s.r(zc) + .034), zc - .035))
            b = s.on(zc - .33, 0 if x > 0 else 180, .003) + Vector((0, sy * .05, 0))
            strap(p, a, b, .030, .004, ZINC)
    for z in (zc - .33, zc + .115):
        stem_band(p, s, z, .034, ZINC)
    # the box where the leads meet, and the cable down to the conduits in the ground
    box_z = zc - .52
    fitting(p, "transformer_02", T(s.at(box_z).x, s.at(box_z).y, box_z) @ S(1.30))
    path = [s.on(z, -90, .012) + Vector((.045 * math.sin(z * 1.7), 0, 0)) for z in [box_z - .08 - i * .30 for i in range(int((box_z - .1) / .30))]]
    p.tube([tuple(q) for q in path] + [(.05, -.17, .16), (.09, -.26, .06), (.10, -.40, .015)], .013, "RF_Rubber", 8)
    for q in path[1::1]:
        c = Vector(q)
        n = Vector((0, -1, 0))
        p.tube([tuple(c + Vector((.018, .02, 0))), tuple(c + n * .0145 + Vector((.013, 0, 0))), tuple(c + n * .0145 - Vector((.013, 0, 0))), tuple(c + Vector((-.018, .02, 0)))],
               .0023, "RF_Galv", 5, bend=.006)
    # bars nailed through the trunk to climb by
    for i, z in enumerate([.55 + .34 * k for k in range(9)]):
        c = s.at(z)
        L = .15 + s.r(z)
        with p.at(T(c.x, c.y, z) @ R(0, p.rng.uniform(-2, 2), p.rng.uniform(-3, 3))):
            p.cyl((-L, 0, 0), (L, 0, 0), .0125, "RF_Dark", 9)
            for e in (-1, 1):
                p.lathe([(.020, 0), (.020, .006)], ZINC, 10, T(e * L, 0, 0) @ R(0, 90, 0) @ T(0, 0, -.003))
                p.lathe([(.024, 0), (.022, .004)], "RF_Dark", 9, T(e * (s.r(z) + .002), 0, 0) @ R(0, 90 * e, 0))
    # mended: a split bound with wire, and a scrap plate nailed over it
    for k in range(9):
        z = 1.90 + k * .0085
        p.tube([tuple(s.on(z + .0012 * i, 24 * i + 40 * k, .003)) for i in range(16)], .0034, "RF_Galv", 5)
    plate(p, s, 2.32, 62, .15, .21, ZINC)
    plate(p, s, 1.46, -48, .085, .055, "RF_Steel", nails=2)
    q = s.on(1.20, 172, .0)
    p.cyl(tuple(q), tuple(s.on(1.225, 172, .075)), .006, "RF_Dark", 7)
    coil(p, T(*s.on(1.075, 172, .032)) @ R(0, 82, 0), .135, 5, .0062)
    return p


def strap(p, a, b, w, t, mat, up=(0, 1, 0)):
    """Flat iron from a to b, flat side towards `up`, its ends bolted."""
    a, b, up = Vector(a), Vector(b), Vector(up)
    x = (b - a).normalized()
    y = (up - x * up.dot(x)).normalized()
    m = Matrix((x, y, x.cross(y))).transposed().to_4x4()
    m.translation = (a + b) / 2
    L = (b - a).length + .03
    with p.at(m):
        p.box((0, 0, 0), (L, t, w), mat, .001)
        for e in (-1, 1):
            for f in (-1, 1):
                p.bolt((e * (L / 2 - .017), f * t / 2, 0), (0, f, 0), .0095, "RF_Dark", .007)


def plate(p, s, z, a, w, h, mat, nails=6):
    """A plate bent round the trunk."""
    n, r = 6, s.r(z)
    half = math.degrees(w / 2 / r)
    rows = []
    for dz, dr in ((-h / 2, -.003), (-h / 2, .003), (h / 2, .003), (h / 2, -.003)):
        rows.append([tuple(s.on(z + dz + .004 * math.sin(i), a - half + 2 * half * i / n, dr + .001 * (i % 2))) for i in range(n + 1)])
    for k in range(3):
        p.add(rows[k] + rows[k + 1], [(i, i + 1, n + 2 + i, n + 1 + i) for i in range(n)], mat, grain=(0, 0, 1))
    for i in range(nails):
        q = s.on(z + (h / 2 - .014) * (1 if i % 2 else -1), a + (half - 6) * ((i // 2) - (nails // 2 - 1) / 2) / max(.5, (nails // 2 - 1) / 2) if nails > 2 else a, .003)
        p.bolt(q, q - s.at(q.z), .0055, "RF_Dark", .0035)


# ---- the tall treated pole
@piece
def UtilityPole():
    p = new("UtilityPole")
    ins = insulators("UtilityPole")
    top = ins[0][2]
    k = 1.62
    z0 = top - .105 * k - .012                                      # the cross-arm's middle
    s = Stem(p, top + .42, .172, .112, "PL_Pole", bow=.05, wob=.0035, knots=16)
    earth(p, .47, .12, 9, .11)
    # the foot is wrapped in tarred felt where the ground would rot it
    rows = []
    for z, o in ((.02, .004), (.05, .0075), (.30, .007), (.52, .0075), (.545, .004), (.547, -.004)):
        rows.append([tuple(s.on(z + .012 * math.sin(3 * a / 57.3) * (z > .4), a, o + .0015 * math.sin(a / 9.0 + z * 20))) for a in range(0, 360, 12)])
    p.rings(rows, "RF_Rubber", (False, False))
    for z in (.10, .47):
        stem_band(p, s, z, .022, "RF_Galv", .010)
    c = s.at(z0)
    fitting(p, "support_large_02", T(c.x, c.y, z0) @ S(2.42 / 1.2, k, k))
    for x, y, z in ins:
        pin(p, (x, y, z), k, 180 if x > 0 else 0)
    for x, y, z in ins:                                             # dead-end strain insulators' place taken by jumpers into the cut-outs
        a = Vector((x, y - .03, z - .01))
        e = Vector(((math.copysign(.76, x) if abs(x) > .7 else math.copysign(.02, x)), c.y - .30, z0 - .24))
        p.tube([tuple(a), tuple(a + Vector((.02, -.12, -.10))), tuple((a + e) / 2 + Vector((0, -.09, -.10))), tuple(e)], .0065, "RF_Rubber", 6)
    fitting(p, "fuse_02", T(c.x, c.y, z0) @ S(k))
    # transformer, a tar-black drip under it, its leads
    zt = 6.35
    c = s.at(zt)
    fitting(p, "transformer_01", T(c.x, c.y, zt) @ R(0, 0, 90) @ S(1.95 * s.r(zt) / .1417, 1.95 * s.r(zt) / .1417, 1.62))
    lid = Vector((c.x - .03, c.y - .52, zt + .214 * 1.62))
    p.lathe([(.030, -.012), (.034, 0), (.034, .012), (.024, .020), (.040, .030), (.040, .037), (.022, .046), (.034, .056), (.034, .063), (.017, .074), (.010, .092)], "PL_Glaze", 20,
            T(*lid))
    p.tube([tuple(s.on(z0 - .775, -90, .012)), tuple(s.on(7.30, -92, .016)), (c.x + .01, c.y - s.r(7.1) - .06, 7.10), (c.x - .02, c.y - .42, 7.10), tuple(lid + Vector((0, 0, .085)))],
           .0085, "RF_Rubber", 7)
    # the riser: a pipe from the meter box to the transformer, strapped each metre
    zb = 1.52
    c = s.at(zb)
    fitting(p, "transformer_02", T(c.x, c.y, zb) @ R(0, 0, 0) @ S(s.r(zb) / .0765, s.r(zb) / .0765, 1.75))
    fitting(p, "transformer_02", T(c.x, c.y, zb - .52) @ S(s.r(zb) / .0765 * 1.0, s.r(zb) / .0765, 1.10), lambda lo, hi: hi[2] < .10)
    a = -90
    pipe = [tuple(s.on(z, a, .026)) for z in [1.90 + .5 * i for i in range(9)]]
    p.tube(pipe, .021, "BS_Tube", 10)
    head = Vector(pipe[-1])
    p.lathe([(.034, -.02), (.036, .015), (.030, .055), (.012, .068)], ZINC, 14, T(*head))
    p.tube([tuple(head + Vector((0, -.02, .03))), tuple(head + Vector((.03, -.10, .06))), tuple(head + Vector((.07, -.12, .22))), (s.at(6.1).x + .05, s.at(6.1).y - .36, 6.03)], .010, "RF_Rubber", 7)
    for z in [2.1 + i for i in range(4)]:
        q = s.on(z, a, .026)
        p.tube([tuple(q + Vector((.045, .035, 0))), tuple(q + Vector((.024, -.022, 0))), tuple(q + Vector((-.024, -.022, 0))), tuple(q + Vector((-.045, .035, 0)))], .0042, "RF_Galv", 6, bend=.018)
        for e in (-1, 1):
            q2 = s.on(z, a + e * 17, .001)
            p.bolt(q2, q2 - s.at(z), .008, "RF_Dark", .006)
    # earth wire: copper down the pole under a wooden moulding at hand height
    p.tube([tuple(s.on(z, -150, .005)) for z in [7.4 - .6 * i for i in range(13)]] + [tuple(s.on(.1, -150, .05))], .0042, "PL_Copper", 6)
    for z in [6.9 - .62 * i for i in range(8)]:
        q = s.on(z, -150, .003)
        t = Vector((0, 0, 1)).cross((q - s.at(z)).normalized())
        n = (q - s.at(z)).normalized()
        p.tube([tuple(q + t * .010 - n * .006), tuple(q + t * .007 + n * .007), tuple(q - t * .007 + n * .007), tuple(q - t * .010 - n * .006)], .0017, "RF_Galv", 5, bend=.004)
    q = s.on(1.42, -150, .008)
    p.box(q, (.022, .045, 1.75), WOOD, .004, rot=(0, 0, -150))
    # step bolts either side, the climber faces the pole from the back
    i = 0
    z = 2.05
    while z < z0 - .75:
        side = 1 if i % 2 else -1
        c = s.at(z)
        with p.at(T(c.x + side * s.r(z), c.y + .015, z) @ R(0, 0, 0 if side > 0 else 180)):
            p.cyl((-.05, 0, 0), (.155, 0, .004), .0095, "RF_Galv", 9)
            p.lathe([(.020, 0), (.020, .007)], "RF_Galv", 12, T(.155, 0, .004) @ R(0, 90, 0))
            p.lathe([(.017, 0), (.017, .010)], "RF_Galv", 6, T(.006, 0, 0) @ R(0, 90, 0))
            p.box((.002, 0, 0), (.004, .05, .05), ZINC, .001)
        i += 1
        z += .36
    for z in (2.62, 5.3, 7.55):
        ring(p, s.at(z).x, s.at(z).y, z, s.r(z) + .002, p.rng.uniform(0, 360))
    # number plates, an old notice's corner under its nails
    plate(p, s, 1.98, -28, .075, .045, "RF_Steel", nails=2)
    plate(p, s, 1.90, -28, .075, .045, ZINC, nails=2)
    plate(p, s, 1.62, 205, .13, .19, ZINC, nails=4)
    for _ in range(9):
        q = s.on(p.rng.uniform(1.1, 1.9), p.rng.uniform(150, 230), .001)
        p.bolt(q, q - s.at(q.z), .0032, "RF_Dark", .010)
    # tin hat against the rain
    c = s.at(s.H)
    rr = s.r1 + .016
    p.lathe([(rr, -.055), (rr + .003, -.050), (rr + .001, .004), (.035, .052), (.012, .058)], ZINC, 26, T(c.x, c.y, s.H + .010), cap=(False, True))
    for a in (30, 150, 270):
        q = s.on(s.H - .03, a, .018)
        p.bolt(q, q - s.at(q.z), .0055, "RF_Dark", .004)
    return p


# ---- the steel pylon
def angle(p, a, b, w, t, mat, u, v):
    """An L section from a to b; its two flanges point along u and v."""
    a, b = Vector(a), Vector(b)
    x = (b - a).normalized()
    u = Vector(u)
    u = (u - x * u.dot(x)).normalized()
    y = Vector(v)
    y = (y - x * y.dot(x) - u * y.dot(u)).normalized()
    m = Matrix((x, u, y)).transposed().to_4x4()
    m.translation = (a + b) / 2
    L = (b - a).length
    with p.at(m):
        prof = [(0, 0), (w, 0), (w, t * .7), (w - t * .3, t), (t * 1.4, t), (t, t * 1.4), (t, w - t * .3), (t * .7, w), (0, w)]
        p.rings([[(-L / 2, q[0], q[1]) for q in prof], [(L / 2, q[0], q[1]) for q in prof]], mat, grain=(1, 0, 0))


def gusset(p, c, n, pts, t=.008, bolts=()):
    """A flat plate through points, normal n, with its bolts (nut one side, head the other)."""
    c, n = Vector(c), Vector(n).normalized()
    x = Vector((0, 0, 1)).cross(n).normalized()
    y = n.cross(x)
    ring_ = [(c + x * q[0] + y * q[1]) for q in pts]
    p.rings([[tuple(q - n * t / 2) for q in ring_], [tuple(q + n * t / 2) for q in ring_]], ZINC)
    for q in bolts:
        b = c + x * q[0] + y * q[1]
        p.bolt(b + n * t / 2, n, .015, "RF_Galv", .011)
        p.cyl(tuple(b + n * (t / 2 + .010)), tuple(b + n * (t / 2 + .026)), .008, "RF_Galv", 7, ch=0)
        p.bolt(b - n * t / 2, -n, .015, "RF_Galv", .010)


@piece
def PowerPylon():
    p = new("PowerPylon")
    ins = insulators("PowerPylon")
    # the four legs: half width by height
    prof = [(.34, .80), (2.55, .705), (4.65, .615), (6.60, .53), (8.40, .455), (10.10, .385), (11.55, .34), (12.85, .33), (14.15, .32), (15.45, .31), (16.75, .30), (17.75, .10)]

    def half(z):
        for (z0, w0), (z1, w1) in zip(prof, prof[1:]):
            if z <= z1:
                return w0 + (w1 - w0) * (z - z0) / (z1 - z0)
        return prof[-1][1]

    def corner(sx, sy, z):
        return Vector((sx * half(z), sy * half(z), z))
    corners = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
    for sx, sy in corners:
        # footing, base plate, four holding-down bolts with their nuts
        q = corner(sx, sy, prof[0][0])
        f = [(.23, -.05), (.23, .20), (.205, .225)]
        p.rings([[(q.x + e * a, q.y + g * a, z) for e, g in ((-1, -1), (1, -1), (1, 1), (-1, 1))] for a, z in [(.225, -.05), (.225, .215), (.20, .24)]], "PL_Concrete")
        p.box((q.x, q.y, .262), (.30, .30, .018), ZINC, .003)
        p.box((q.x, q.y, .247), (.33, .33, .014), "PL_Concrete", .004)
        for e, g in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            b = (q.x + e * .108, q.y + g * .108)
            p.cyl((*b, .25), (*b, .338), .011, "RF_Galv", 8)
            p.lathe([(.027, 0), (.027, .004)], "RF_Galv", 12, T(*b, .271))
            p.lathe([(.021, 0), (.021, .017)], "RF_Galv", 6, T(*b, .275) @ R(0, 0, p.rng.uniform(0, 60)))
            p.lathe([(.021, 0), (.021, .015)], "RF_Galv", 6, T(*b, .293) @ R(0, 0, p.rng.uniform(0, 60)))
        for e in (0, 1):                                            # stiffeners
            d = Vector((-sx, 0, 0)) if e == 0 else Vector((0, -sy, 0))
            p.box(tuple(q + d * .055 + Vector((0, 0, -.02))), (.09 if e == 0 else .008, .008 if e == 0 else .09, .11), ZINC, .001)
        with p.at(T(q.x, q.y, 0)):
            earth(p, .30, .06, 4, .05)
        # the leg, in three lengths with bolted joints
        w = .10
        joints = [prof[0][0] - .068, 6.60, 11.55, 17.70]
        for z0, z1, w in zip(joints, joints[1:], (.110, .095, .080)):
            zs = [z0] + [z for z, _ in prof if z0 + .01 < z < z1 - .01] + [z1]
            for za, zb in zip(zs, zs[1:]):
                a = corner(sx, sy, max(za, prof[0][0])) if za > prof[0][0] else Vector((sx * half(prof[0][0]), sy * half(prof[0][0]), za))
                angle(p, a, corner(sx, sy, zb), w, .010, ZINC, (-sx, 0, 0), (0, -sy, 0))
        for z in (6.60, 11.55):
            for e in (0, 1):
                n = Vector((sx, 0, 0)) if e else Vector((0, sy, 0))
                t = Vector((0, -sy, 0)) if e else Vector((-sx, 0, 0))
                c = corner(sx, sy, z) + t * .052 + n * .004
                m = Matrix.Identity(4)
                p.box(tuple(c), (.008 if e else .088, .088 if e else .008, .50), ZINC, .0015)
                for i in range(5):
                    for g in (-.022, .022):
                        b = c + t * g + Vector((0, 0, -.19 + i * .095))
                        p.bolt(b + n * .004, n, .0135, "RF_Galv", .010)
    # lattice: crossed braces on the four sides, a level frame at every other joint
    levels = [z for z, _ in prof[:-1]]
    for i, (z0, z1) in enumerate(zip(levels, levels[1:])):
        w = .058 if i < 5 else .048
        for f in range(4):
            (ax, ay), (bx, by) = corners[f], corners[(f + 1) % 4]
            n = Vector(((ax + bx) / 2, (ay + by) / 2, 0))
            a0, b0, a1, b1 = corner(ax, ay, z0), corner(bx, by, z0), corner(ax, ay, z1), corner(bx, by, z1)
            t = (b0 - a0).normalized()
            up = Vector((0, 0, 1))
            for (q0, q1, d) in ((a0 + t * .05 + up * .06, b1 - t * .05 - up * .06, .0), (b0 - t * .05 + up * .06, a1 + t * .05 - up * .06, -.013)):
                angle(p, tuple(q0 + n * (d - .004)), tuple(q1 + n * (d - .004)), w, .006, ZINC, t if d == 0 else -t, -n)
                for q in (q0, q1):
                    e = (q1 - q0).normalized() * (.03 if q is q0 else -.03)
                    for h in (0, .045):
                        s_ = q + e * (1 + h / .03) + n * .003
                        p.bolt(s_, n, .0125, "RF_Galv", .010)
            mid = (a0 + b1 + b0 + a1) / 4 + n * .004
            p.bolt(mid, n, .0135, "RF_Galv", .012)
            if i % 2 == 1 or i > 5:
                h = [corner(ax, ay, z0) + t * .012 + n * -.012, corner(bx, by, z0) - t * .012 + n * -.012]
                angle(p, h[0], h[1], w, .006, ZINC, (0, 0, -1), -n)
                for q, e in ((h[0], t), (h[1], -t)):
                    g = q + n * .012
                    gusset(p, g + e * .055 + up * .004, n, [(-.06, -.085), (.06, -.085), (.075, .0), (.06, .085), (-.06, .085), (-.075, 0)], .007,
                           [(-.03, -.05), (.03, -.05), (-.03, .05), (.03, .05)])
        if i in (3, 6):                                             # a diagonal across the inside keeps it square
            angle(p, corner(-1, -1, z0), corner(1, 1, z0), .05, .006, ZINC, (1, -1, 0), (0, 0, -1))
    # arms: two lower beams and two ties to the tip, a string of brown discs under it
    drop = .62
    for sx in (-1, 1):
        for z in sorted({q[2] for q in ins}):
            za = z + drop
            tip = Vector((sx * 2.30, 0, za))
            for sy in (-1, 1):
                a = corner(sx, sy, za)
                b = corner(sx, sy, za + .78)
                e = Vector((0, sy, 0))
                angle(p, a, tip + e * .035, .060, .006, ZINC, (0, 0, 1), -e)
                angle(p, b, tip + e * .035 + Vector((0, 0, .03)), .050, .006, ZINC, (0, 0, -1), -e)
                for q in (a, b):
                    gusset(p, q + Vector((sx * .055, sy * .004, 0)), e, [(-.075, -.06), (.075, -.06), (.095, .02), (.02, .085), (-.075, .06)], .007, [(-.04, -.03), (.0, -.03), (.045, -.02), (-.04, .03)])
                for f in (.33, .66):                                # webs between beam and tie
                    lo = a.lerp(tip, f)
                    hi = b.lerp(tip, f)
                    angle(p, lo, hi, .040, .005, ZINC, (sx, 0, 0), -e)
                    pa = a.lerp(tip, f - .33)
                    angle(p, pa + Vector((sx * .03, 0, .02)), hi, .036, .005, ZINC, (0, 0, 1), -e)
                    for q in (lo, hi):
                        p.bolt(q + e * .001 + Vector((sx * .015, 0, .015)), e, .0115, "RF_Galv", .009)
            for f in (.33, .66):
                y = half(za) * (1 - f)
                x = sx * (half(za) + (2.30 - half(za)) * f)
                angle(p, (x, -y, za + .004), (x, y, za + .004), .036, .005, ZINC, (0, 0, 1), (sx, 0, 0))
            p.box(tuple(tip + Vector((0, 0, .0))), (.13, .085, .010), ZINC, .002)
            for e in (-1, 1):
                p.bolt(tip + Vector((e * .045, 0, .005)), (0, 0, 1), .013, "RF_Galv", .011)
            string(p, tip, drop)
    # peak and its earth-wire horn
    c = Vector((0, 0, 17.75))
    p.box((0, 0, 17.72), (.26, .26, .012), ZINC, .002)
    p.cyl((0, 0, 17.72), (0, 0, 18.35), .020, "RF_Galv", 12, r2=.009)
    p.bolts([(sx * .085, sy * .085, 17.726) for sx, sy in corners], (0, 0, 1), .014)
    # the ladder up the back (the climber's side), standing off the lattice on brackets
    y = lambda z: half(z) + .16
    zs = [z for z, _ in prof if .3 < z < 16.8]
    for sx in (-1, 1):
        pts = [Vector((sx * .20, y(z), z)) for z in zs]
        for a, b in zip(pts, pts[1:]):
            angle(p, a, b, .042, .005, "RF_Galv", (0, 1, 0), (-sx, 0, 0))
        for z in zs[1:]:
            q = Vector((sx * .20, y(z), z))
            strap(p, q + Vector((0, .0, -.02)), Vector((sx * .20, half(z) - .012, z - .02)), .035, .005, ZINC, (1, 0, 0))
    z = .62
    while z < 16.6:
        p.cyl((-.202, y(z) + .016, z), (.202, y(z) + .016, z), .0105, "RF_Galv", 8, ch=0)
        z += .30
    for z in zs[2:-1:2]:
        angle(p, corner(-1, 1, z) + Vector((.0, -.004, -.02)), corner(1, 1, z) + Vector((0, -.004, -.02)), .05, .006, ZINC, (0, 0, -1), (0, -1, 0))
    # notice, number, and the earthing strap from a leg into the ground
    z = 2.30
    b = half(z) + .012
    p.box((0, -b, z), (.34, .004, .24), "RF_Steel", .001)
    p.box((0, -b - .003, z), (.32, .003, .22), ZINC, .001)
    p.sheet((0, -b - .0062, z + .005), (.17, .17), (0, 0), "PL_Parts", (.0815, 1 - .8965, .1125, 1 - .8705))
    for sx in (-1, 1):
        for sz in (-1, 1):
            p.bolt((sx * .135, -b - .004, z + sz * .09), (0, -1, 0), .008, "RF_Galv", .006)
        strap(p, (sx * .13, -b + .006, z + .09), (sx * (half(z) - .06), -b + .012, z + .09), .03, .004, ZINC)
    fitting(p, "transformer_02", T(half(1.45) - .02, -half(1.45) + .02, 1.45) @ S(1.3), lambda lo, hi: hi[1] < -.08 and lo[2] > -.065 and hi[2] < .068)
    p.tube([(-.76, -.80, .62), (-.86, -.86, .50), (-1.00, -.86, .26), (-1.02, -.90, .04), (-1.02, -.94, -.03)], .010, "PL_Copper", 7)
    p.box((-.765, -.795, .62), (.05, .02, .06), "PL_Copper", .002)
    return p


def string(p, tip, drop):
    """Five porcelain discs, cap and pin, and the clamp that carries the wire at the bottom."""
    x, y, z = tip
    p.tube([(x, y, z - .005), (x, y, z - .045)], .010, "RF_Galv", 8, cap=True)
    p.lathe([(.020, -.012), (.024, 0), (.020, .012)], "RF_Galv", 12, T(x, y, z - .045))
    n, step = 5, .092
    for i in range(n):
        zc = z - .075 - i * step
        turn = T(x + .002 * math.sin(i * 2.1), y, zc) @ R(p.rng.uniform(-1.2, 1.2), p.rng.uniform(-1.2, 1.2), 0)
        p.lathe([(.016, .022), (.034, .018), (.036, -.014), (.030, -.020)], ZINC, 16, turn)
        p.lathe([(.030, -.013), (.060, -.020), (.098, -.036), (.105, -.044), (.103, -.050), (.088, -.044), (.080, -.052), (.066, -.046), (.056, -.056), (.040, -.048),
                 (.014, -.050)], "PL_Glaze", 28, turn, cap=(False, True))
        p.cyl((x, y, zc - .072), (x, y, zc - .046), .009, "RF_Galv", 8, ch=0)
    zb = z - drop
    p.tube([(x, y, z - .075 - n * step + .02), (x, y, zb + .045)], .011, "RF_Galv", 8)
    for e in (-1, 1):
        p.box((x + e * .021, y, zb + .030), (.007, .050, .075), "RF_Galv", .002)
    p.cyl((x - .034, y, zb + .045), (x + .034, y, zb + .045), .008, "RF_Dark", 7)
    # the boat the wire lies in, along Y
    p.rings([[(x + q * w, y + yy, zb + zz + dz) for q, zz in ((-1, .012), (-.7, -.014), (.7, -.014), (1, .012), (.7, .012), (.45, -.004), (-.45, -.004), (-.7, .012))]
             for yy, w, dz in ((-.13, .017, -.012), (-.06, .021, 0), (.06, .021, 0), (.13, .017, -.012))], "RF_Galv")
    for yy in (-.035, .035):
        p.tube([(x - .024, y + yy, zb - .016), (x - .020, y + yy, zb + .020), (x + .020, y + yy, zb + .020), (x + .024, y + yy, zb - .016)], .0045, "RF_Galv", 6, bend=.012)


# ---- fittings the game sets where a wire ends
@piece
def WireBracket():
    """On a wall: origin where the wire is tied, the wall's face at y 0.24 behind it (kWireBracketOutM)."""
    p = new("WireBracket")
    w = .24
    p.box((0, w - .005, -.03), (.16, .010, .30), ZINC, .003)
    p.box((0, w - .006 + .001, -.03), (.19, .006, .33), "RF_Rubber", .002)
    for x in (-.055, .055):
        for z in (-.145, .085):
            p.lathe([(.017, 0), (.017, .003), (.012, .0035), (.012, .013)], "RF_Dark", 6 if z < 0 else 6, T(x, w - .010, z) @ R(90, 0, 0))
    p.ibeam((0, w - .01, -.075), (0, -.055, -.075), .05, .055, ZINC, .006, .007)
    strap(p, (0, w - .015, -.165), (0, .035, -.100), .032, .006, ZINC, (1, 0, 0))
    p.cyl((0, 0, -.11), (0, 0, -.03), .0085, "RF_Galv", 9)
    p.lathe([(.016, 0), (.016, .010)], "RF_Dark", 6, T(0, 0, -.115))
    pin(p, (0, 0, 0), 1.25)
    # its lead through the wall in a porcelain tube, with a drip loop
    p.tube([(.012, -.012, -.006), (.045, -.02, -.07), (.070, .045, -.155), (.066, .13, -.135), (.05, w - .03, -.085), (.05, w + .02, -.075)], .0070, "RF_Rubber", 7)
    p.lathe([(.022, 0), (.022, .02), (.016, .034), (.009, .036)], "PL_Glaze", 14, T(.05, w - .008, -.079) @ R(90, 0, 0))
    return p


@piece
def WireMastHead():
    """The top of a service mast: origin where the wire is tied, the pipe runs down from z -0.42."""
    p = new("WireMastHead")
    x = .085
    p.cyl((x, 0, -.42), (x, 0, .085), .030, "BS_Tube", 18)
    k = .0305 / .0765
    p.lathe([(.034, -.035), (.040, -.020), (.041, .030), (.030, .066), (.010, .078)], ZINC, 20, T(x, 0, .095))       # the hooded cap its leads come out of
    with p.at(T(x + .034, 0, .088) @ R(0, 55, 0)):
        p.lathe([(.030, -.02), (.034, .030), (.031, .038), (.024, .036)], ZINC, 16)
        p.lathe([(.024, .030), (.024, .037)], "RF_Rubber", 14)
    # clamp and spool the wire is tied to
    p.lathe([(.034, -.022), (.036, -.019), (.036, .019), (.034, .022)], ZINC, 18, T(x, 0, 0))
    for e in (-1, 1):
        p.box((x / 2 - .012, 0, e * .040), (.115, .032, .006), ZINC, .0015)
    p.box((x - .035, 0, 0), (.008, .032, .086), ZINC, .001)
    p.cyl((0, 0, -.058), (0, 0, .062), .0070, "RF_Galv", 9)
    p.lathe([(.014, 0), (.014, .009)], "RF_Dark", 6, T(0, 0, .046))
    p.lathe([(.014, 0), (.014, .009)], "RF_Dark", 6, T(0, 0, -.055))
    p.lathe([(.010, -.036), (.030, -.036), (.034, -.030), (.034, -.018), (.022, -.006), (.022, .006), (.034, .018), (.034, .030), (.030, .036), (.010, .036)], "PL_Glaze", 24, T(0, 0, 0))
    # drip loops
    for e in (-1, 1):
        p.tube([(-.004, e * .024, .002), (.02, e * .10, -.05), (.10, e * .125, -.115), (.165, e * .07, -.02), (.150, e * .014, .075), (x + .05, e * .010, .100)], .0065, "RF_Rubber", 7)
        with p.at(T(.0, e * .05, -.012) @ R(0, 0, 0)):
            p.box((0, 0, 0), (.018, .034, .022), "RF_Galv", .003)
            p.bolt((0, 0, .011), (0, 0, 1), .006, "RF_Dark", .006)
    return p


@piece
def WireMastPipe():
    """One metre of the mast's pipe, hung from its top (z 0 to -1), in line with WireMastHead."""
    p = new("WireMastPipe")
    x = .085
    n = 6
    p.rings([[(x + .030 * math.cos(2 * math.pi * k / 18), .030 * math.sin(2 * math.pi * k / 18), -1 + i / n) for k in range(18)] for i in range(n + 1)], "BS_Tube", grain=(0, 0, 1))
    return p


@piece
def WireMastFoot():
    """Where the mast stands on a roof or a machine: origin on the surface under the wire."""
    p = new("WireMastFoot")
    x = .085
    p.box((x, 0, .006), (.24, .24, .012), ZINC, .003)
    p.box((x, 0, .001), (.27, .27, .010), "RF_Rubber", .003)
    p.lathe([(.046, .012), (.044, .018), (.036, .024), (.036, .110), (.031, .114)], ZINC, 20, T(x, 0, 0), cap=(False, False))
    for a in range(4):
        c, s = math.cos(a * math.pi / 2), math.sin(a * math.pi / 2)
        with p.at(T(x, 0, 0) @ R(0, 0, 90 * a + 45)):
            p.prism([(.034, .012), (.105, .012), (.105, .022), (.036, .095)], .007, ZINC, ch=.001)
    for sx in (-1, 1):
        for sy in (-1, 1):
            b = (x + sx * .092, sy * .092)
            p.lathe([(.019, 0), (.019, .003)], "RF_Galv", 12, T(*b, .012))
            p.lathe([(.014, 0), (.014, .011)], "RF_Dark", 6, T(*b, .015) @ R(0, 0, p.rng.uniform(0, 60)))
    # the cable goes in beside it through a gland
    p.tube([(x + .034, .0, .30), (x + .05, .015, .20), (x + .10, .055, .10), (x + .17, .06, .055), (x + .19, .06, -.02)], .010, "RF_Rubber", 8)
    p.lathe([(.026, 0), (.026, .014), (.018, .030), (.012, .031)], "RF_Dark", 14, T(x + .19, .06, -.004))
    for z in (.20, .28):
        p.lathe([(.033, -.008), (.036, -.006), (.036, .006), (.033, .008)], "RF_Galv", 16, T(x, 0, z))
    return p


@piece
def WireGrip():
    """The rods wound round a wire where it is tied, along +X from the insulator (0.05 to 0.62): hides where it starts."""
    p = new("WireGrip")
    for k in range(6):
        pts = []
        L = .50 + .03 * (k % 3)
        for i in range(49):
            u = i / 48
            a = 2 * math.pi * (k / 6 + u * 4.2)
            r = .0098 + (.004 * (u > .985))
            pts.append((.055 + L * u, r * math.cos(a), r * math.sin(a)))
        p.tube(pts, .0036, "PL_Copper", 5, bend=0)
    p.tube([(.0, .0, .0), (.030, 0, -.001), (.075, 0, -.002)], .0066, "PL_Copper", 8)
    p.box((.105, 0, 0), (.040, .030, .030), "RF_Galv", .004)
    for e in (-1, 1):
        p.bolt((.105 + e * .010, 0, .015), (0, 0, 1), .0065, "RF_Dark", .008)
    return p


@piece
def WireTornEnd():
    """The frayed end of a torn wire: strands sprung apart, along +X."""
    p = new("WireTornEnd")
    p.tube([(-.10, 0, 0), (.0, 0, 0)], .0066, "PL_Copper", 9)
    for k in range(11):
        a = 2 * math.pi * k / 11 + p.rng.uniform(-.2, .2)
        L = p.rng.uniform(.05, .17)
        o = p.rng.uniform(.012, .055)
        r = .0050
        pts = [(-.02, r * math.cos(a), r * math.sin(a)), (.02, r * 1.1 * math.cos(a + .3), r * 1.1 * math.sin(a + .3)),
               (.02 + L * .5, (r + o * .35) * math.cos(a + .7), (r + o * .35) * math.sin(a + .7)), (.02 + L, (r + o) * math.cos(a + 1.1), (r + o) * math.sin(a + 1.1))]
        p.tube(pts, .0019, "PL_Copper", 5)
    return p
