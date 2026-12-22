"""Robotics facility kit: the small modelling library the piece builders use (runs inside Blender / bpy).

A Piece is a set of named objects ("Body" plus moving parts). Shapes are added in metres in the piece's own frame:
origin at the footprint's middle on the floor, front towards -Y. Every hard edge gets a real chamfer whose faces use the
paint's "Edge" texture set (paint rubbed through), so wear sits on corners without a per-object bake.
"""
import math
import random

import bpy  # noqa: I001  (bmesh exists only once bpy is loaded)
import bmesh
import numpy as np
from mathutils import Euler, Matrix, Vector

# material -> (metres per repeat in u, in v, mode). stand: v is the height (0..3 m); roof: v runs down the slope.
MATS = {
    "RF_WallExt": (4, 3, "stand"), "RF_WallInt": (4, 3, "stand"), "RF_Concrete": (4, 4, "box"), "RF_Floor": (4, 4, "box"),
    "RF_Roof": (4, 7, "roof"), "RF_Teak": (1, 1, "grain"), "RF_Mark": (2, 2, "box"),
    "RF_Sage": (3, 3, "stand"), "RF_SageEdge": (3, 3, "stand"), "RF_Cream": (3, 3, "stand"), "RF_CreamEdge": (3, 3, "stand"),
    "RF_Graphite": (3, 3, "stand"), "RF_GraphiteEdge": (3, 3, "stand"), "RF_Olive": (3, 3, "stand"), "RF_OliveEdge": (3, 3, "stand"),
    "RF_Galv": (2, 2, "box"), "RF_Steel": (2, 2, "grain"), "RF_Dark": (2, 2, "box"), "RF_Rubber": (2, 2, "box"),
    "RF_Plastic": (2, 2, "box"), "RF_Copper": (2, 2, "grain"),
    "RF_Glass": (1, 1, "box"), "RF_Frost": (1, 1, "box"), "RF_Lens": (1, 1, "box"), "RF_Light": (1, 1, "box"), "RF_LedGreen": (1, 1, "box"), "RF_LedRed": (1, 1, "box"),
    "RF_StopRed": (1, 1, "box"), "RF_Hot": (1, 1, "box"), "RF_Cell": (2, 2, "box"), "RF_Fabric": (0.5, 0.5, "box"),
    "RF_Screens": (1, 1, "given"), "RF_Labels": (1, 1, "given"),
}
EDGE = {"RF_Sage": "RF_SageEdge", "RF_Cream": "RF_CreamEdge", "RF_Graphite": "RF_GraphiteEdge", "RF_Olive": "RF_OliveEdge"}


def T(x=0, y=0, z=0):
    return Matrix.Translation((x, y, z))


def R(x=0, y=0, z=0):
    return Euler((math.radians(x), math.radians(y), math.radians(z))).to_matrix().to_4x4()


class Obj:
    def __init__(self, name, pivot=(0, 0, 0), parent=None):
        self.name, self.pivot, self.parent = name, Vector(pivot), parent
        self.v, self.f, self.m, self.uv, self.frame = [], [], [], [], []


class Piece:
    def __init__(self, name, size=(1, 1), u0=0.0, seed=None):
        self.name, self.size, self.u0 = name, size, u0
        self.objs = {"": Obj("")}
        self.cur = self.objs[""]
        self.M = Matrix.Identity(4)
        self.rng = random.Random(seed if seed is not None else name)
        self.is_frame = False
        self.solids = []            # collision hulls: lists of points (piece frame)
        self.anims = {}             # clip name -> {part: [(second, Matrix-delta kind...)]}
        self.lights = []

    # ---- objects and transforms
    def part(self, name, pivot=None, parent=None):
        """Switch to (or start) a moving part. pivot in the current transform's frame."""
        if name not in self.objs:
            self.objs[name] = Obj(name, self.M @ Vector(pivot or (0, 0, 0)), parent)
        self.cur = self.objs[name]
        return self

    def body(self):
        self.cur = self.objs[""]
        return self

    def at(self, m):
        return _At(self, m)

    def structure(self):
        return _Frame(self)

    # ---- raw faces
    def add(self, verts, faces, mats, uvs=None, grain=None):
        o = self.cur
        base = len(o.v)
        pts = [self.M @ Vector(v) for v in verts]
        o.v.extend(pts)
        flip = self.M.to_3x3().determinant() < 0
        off = (self.rng.random(), self.rng.random())
        axis = None
        if grain is not None:
            axis = (self.M.to_3x3() @ Vector(grain)).normalized()
        for k, f in enumerate(faces):
            mat = mats if isinstance(mats, str) else mats[k]
            idx = list(f)[::-1] if flip else list(f)
            o.f.append([base + i for i in idx])
            o.m.append(mat)
            o.frame.append(self.is_frame)
            if uvs is not None and uvs[k] is not None:
                u = list(uvs[k])[::-1] if flip else list(uvs[k])
                o.uv.append(u)
                continue
            o.uv.append(self.project([pts[i] for i in idx], mat, off, axis))

    def project(self, P, mat, off, axis):
        su, sv, mode = MATS[mat]
        n = Vector((0, 0, 0))
        for i in range(len(P)):
            a, b = P[i], P[(i + 1) % len(P)]
            n += Vector(((a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y)))
        n = n.normalized() if n.length > 1e-12 else Vector((0, 0, 1))
        if mode == "roof":
            return [((p.x + self.u0) / su, (p.y + self.roof_y) / math.cos(math.radians(20)) / sv) for p in P]
        if mode == "grain" and axis is not None:
            t = n.cross(axis)
            t = t.normalized() if t.length > 1e-3 else n.orthogonal().normalized()
            if abs(n.dot(axis)) > 0.8:                                  # end grain: turn the picture small
                axis = n.orthogonal().normalized()
                t = n.cross(axis)
            return [(p.dot(axis) / su + off[0], p.dot(t) / sv + off[1]) for p in P]
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        if mode == "stand":
            z0 = self.z_base
            if az > 0.75:
                return [((p.x + self.u0 + off[0] * self.scatter) / su, 0.5 + p.y * 0.8 / 7.0) for p in P]
            if ay >= ax:
                return [((p.x + self.u0 + off[0] * self.scatter) / su, min(0.999, max(0.001, (p.z + z0) / sv))) for p in P]
            return [((p.y + self.u0 + 1.7 + off[0] * self.scatter) / su, min(0.999, max(0.001, (p.z + z0) / sv))) for p in P]
        if az >= ax and az >= ay:
            return [((p.x + self.u0) / su, (p.y + self.v0) / sv) for p in P]
        if ay >= ax:
            return [((p.x + self.u0) / su, p.z / sv) for p in P]
        return [((p.y + self.v0) / su, p.z / sv) for p in P]

    roof_y = 0.0
    z_base = 0.0
    v0 = 0.0
    scatter = 3.0

    # ---- shapes
    def box(self, c, s, mat, ch=0.004, edge=None, rot=None, solid=False):
        """Chamfered box: centre c, size s."""
        m = T(*c) @ (R(*rot) if rot else Matrix.Identity(4))
        hx, hy, hz = s[0] / 2, s[1] / 2, s[2] / 2
        ch = min(ch, hx * 0.45, hy * 0.45, hz * 0.45)
        edge = edge or EDGE.get(mat, mat)
        long = max(range(3), key=lambda i: s[i])
        grain = [0, 0, 0]
        grain[long] = 1
        with self.at(m):
            if ch <= 0.0006:
                v = [(x, y, z) for z in (-hz, hz) for y in (-hy, hy) for x in (-hx, hx)]
                f = [(0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)]
                self.add(v, f, mat, grain=grain)
            else:
                v, idx = [], {}
                for sx in (-1, 1):
                    for sy in (-1, 1):
                        for sz in (-1, 1):
                            for a in range(3):
                                p = [sx * (hx - ch), sy * (hy - ch), sz * (hz - ch)]
                                p[a] = (sx * hx, sy * hy, sz * hz)[a]
                                idx[(sx, sy, sz, a)] = len(v)
                                v.append(tuple(p))
                f, mm = [], []
                for a in range(3):
                    b, c_ = (a + 1) % 3, (a + 2) % 3
                    for s_ in (-1, 1):
                        q = []
                        for sb, sc in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                            k = [0, 0, 0]
                            k[a], k[b], k[c_] = s_, sb, sc
                            q.append(idx[(*k, a)])
                        f.append(tuple(q if s_ > 0 else q[::-1]))
                        mm.append(mat)
                    for sb in (-1, 1):                       # edges along axis a
                        for sc in (-1, 1):
                            q = []
                            for s_, w in ((-1, b), (1, b), (1, c_), (-1, c_)):
                                k = [0, 0, 0]
                                k[a], k[b], k[c_] = s_, sb, sc
                                q.append(idx[(*k, w)])
                            f.append(tuple(q if sb * sc < 0 else q[::-1]))
                            mm.append(edge)
                for sx in (-1, 1):
                    for sy in (-1, 1):
                        for sz in (-1, 1):
                            q = [idx[(sx, sy, sz, a)] for a in range(3)]
                            f.append(tuple(q if sx * sy * sz > 0 else q[::-1]))
                            mm.append(edge)
                self.add(v, f, mm, grain=grain)
            if solid:
                self.hull([(x, y, z) for z in (-hz, hz) for y in (-hy, hy) for x in (-hx, hx)])
        return self

    def hull(self, pts):
        self.solids.append([tuple(self.M @ Vector(p)) for p in pts])

    def rings(self, rings, mat, cap=(True, True), uvs=None, closed=False, grain=None):
        """Loft through closed rings of equal vertex count."""
        n = len(rings[0])
        v = [p for r in rings for p in r]
        f, mm = [], []
        ms = mat if isinstance(mat, (list, tuple)) else [mat] * len(rings)
        for i in range(len(rings) - (0 if closed else 1)):
            j = (i + 1) % len(rings)
            for k in range(n):
                f.append((i * n + k, i * n + (k + 1) % n, j * n + (k + 1) % n, j * n + k))
                mm.append(ms[i])
        if not closed:
            if cap[0]:
                f.append(tuple(range(n))[::-1])
                mm.append(ms[0])
            if cap[1]:
                f.append(tuple((len(rings) - 1) * n + k for k in range(n)))
                mm.append(ms[-1])
        self.add(v, f, mm, grain=grain)

    def cyl(self, a, b, r, mat, seg=20, r2=None, ch=0.003, cap=(True, True), edge=None):
        """Cylinder or cone from a to b with chamfered rims."""
        a, b = Vector(a), Vector(b)
        d = b - a
        L = d.length
        r2 = r if r2 is None else r2
        q = d.to_track_quat("Z", "Y").to_matrix().to_4x4()
        ch = min(ch, L * 0.3, max(r, r2) * 0.4)
        edge = edge or EDGE.get(mat, mat)
        prof = [(max(r - ch, 1e-4), 0), (r, ch), (r2, L - ch), (max(r2 - ch, 1e-4), L)] if ch > 0 else [(r, 0), (r2, L)]
        rs = [[(rr * math.cos(2 * math.pi * k / seg), rr * math.sin(2 * math.pi * k / seg), z) for k in range(seg)] for rr, z in prof]
        with self.at(T(*a) @ q):
            self.rings(rs, [edge, mat, edge, mat] if ch > 0 else mat, cap, grain=(0, 0, 1))
        return self

    def lathe(self, prof, mat, seg=28, m=None, cap=(True, True), edge=None):
        """Profile [(r, z[, material])...] turned about Z."""
        rs, ms = [], []
        for p in prof:
            rs.append([(max(p[0], 1e-4) * math.cos(2 * math.pi * k / seg), max(p[0], 1e-4) * math.sin(2 * math.pi * k / seg), p[1]) for k in range(seg)])
            ms.append(p[2] if len(p) > 2 else mat)
        with self.at(m or Matrix.Identity(4)):
            self.rings(rs, ms, cap)
        return self

    def tube(self, pts, r, mat, seg=8, bend=None, cap=True):
        """Pipe or cable through the points; bend: radius rounding the corners (pipes), None: a smooth curve (cables)."""
        P = [Vector(p) for p in pts]
        path = []
        if bend is None and len(P) > 2:
            n = 7
            Q = [P[0] * 2 - P[1]] + P + [P[-1] * 2 - P[-2]]
            for i in range(1, len(Q) - 2):
                p0, p1, p2, p3 = Q[i - 1:i + 3]
                for k in range(n):
                    t = k / n
                    path.append(0.5 * ((2 * p1) + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t ** 3))
            path.append(P[-1])
        elif bend:
            path.append(P[0])
            for i in range(1, len(P) - 1):
                a, b = (P[i - 1] - P[i]), (P[i + 1] - P[i])
                k = min(bend, a.length * 0.45, b.length * 0.45)
                p0, p2 = P[i] + a.normalized() * k, P[i] + b.normalized() * k
                for s in range(7):
                    t = s / 6
                    path.append(p0 * (1 - t) ** 2 + P[i] * 2 * t * (1 - t) + p2 * t * t)
            path.append(P[-1])
        else:
            path = P
        rs = []
        up = None
        for i, p in enumerate(path):
            d = (path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized()
            up = d.orthogonal().normalized() if up is None else (up - d * up.dot(d)).normalized()
            s = d.cross(up)
            rs.append([tuple(p + (up * math.cos(2 * math.pi * k / seg) + s * math.sin(2 * math.pi * k / seg)) * r) for k in range(seg)])
        self.rings(rs, mat, (cap, cap))
        return self

    def prism(self, prof, depth, mat, m=None, ch=0.004, edge=None, holes=None):
        """Profile [(x, z)] anticlockwise, extruded along Y (centred), with chamfered rims."""
        n = len(prof)
        edge = edge or EDGE.get(mat, mat)
        P = [Vector((x, z)) for x, z in prof]
        area = sum(P[i].x * P[(i + 1) % n].y - P[(i + 1) % n].x * P[i].y for i in range(n))
        if area < 0:
            P = P[::-1]
        ins = []
        for i in range(n):
            a, b, c = P[i - 1], P[i], P[(i + 1) % n]
            e1, e2 = (b - a).normalized(), (c - b).normalized()
            n1, n2 = Vector((-e1.y, e1.x)), Vector((-e2.y, e2.x))
            h = (n1 + n2)
            h = h / max(0.35, h.length_squared / 2)
            ins.append(b + h * ch)
        h = depth / 2
        rs = [[(p.x, -h, p.y) for p in ins], [(p.x, -h + ch, p.y) for p in P], [(p.x, h - ch, p.y) for p in P], [(p.x, h, p.y) for p in ins]]
        xs = [p.x for p in P]
        zs = [p.y for p in P]
        with self.at(m or Matrix.Identity(4)):
            self.rings([r[::-1] for r in rs], [edge, mat, edge, mat], grain=(1, 0, 0) if max(xs) - min(xs) > max(zs) - min(zs) else (0, 0, 1))
        return self

    def sheet(self, c, s, normal, mat, rect):
        """A flat picture (screen, label): centre, (width, height), facing 'normal' (degrees about Z, tilt back), atlas rect."""
        yaw, tilt = normal
        w, h = s[0] / 2, s[1] / 2
        u0, v0, u1, v1 = rect
        with self.at(T(*c) @ R(0, 0, yaw) @ R(-tilt, 0, 0)):
            self.add([(-w, 0, -h), (w, 0, -h), (w, 0, h), (-w, 0, h)], [(0, 1, 2, 3)], mat, [[(u0, v0), (u1, v0), (u1, v1), (u0, v1)]])
        return self

    def bolt(self, c, n, r=0.008, mat="RF_Galv", h=None):
        c, n = Vector(c), Vector(n).normalized()
        self.cyl(c - n * 0.001, c + n * (h or r * 0.7), r, mat, 6, ch=0.0)
        return self

    def bolts(self, pts, n, r=0.008, mat="RF_Galv"):
        for p in pts:
            self.bolt(p, n, r, mat)
        return self

    def ibeam(self, a, b, w, d, mat, tw=0.010, tf=0.014, up=(0, 0, 1)):
        """I section from a to b: flange width w, depth d."""
        a, b = Vector(a), Vector(b)
        x = (b - a).normalized()
        z = Vector(up)
        z = (z - x * z.dot(x)).normalized()
        y = z.cross(x)
        m = Matrix((x, y, z)).transposed().to_4x4()
        m.translation = (a + b) / 2
        L = (b - a).length
        with self.at(m):
            self.box((0, 0, 0), (L, tw, d - 2 * tf), mat, 0)
            self.box((0, 0, d / 2 - tf / 2), (L, w, tf), mat, 0.003)
            self.box((0, 0, -d / 2 + tf / 2), (L, w, tf), mat, 0.003)
        return self

    def light(self, c, power, size, rot=(0, 0, 0), col=(1, .86, .68)):
        self.lights.append((tuple(self.M @ Vector(c)), power, size, rot, col))

    # ---- to Blender
    def split_glass(self):
        """The body's panes become a part of their own ("Glass"): the game draws those see-through (visual.glassMesh)."""
        o = self.objs[""]
        idx = [i for i, m in enumerate(o.m) if m == "RF_Glass"]
        if not idx or "Glass" in self.objs:
            return
        g = self.objs["Glass"] = Obj("Glass")
        g.v = o.v
        for name in ("f", "m", "uv", "frame"):
            src = getattr(o, name)
            setattr(g, name, [src[i] for i in idx])
            gone = set(idx)
            setattr(o, name, [q for i, q in enumerate(src) if i not in gone])

    def build(self, coll=None, frame_only=False):
        out = {}
        self.split_glass()
        for key, o in self.objs.items():
            if not o.f and key:
                continue
            keep = [i for i in range(len(o.f)) if not frame_only or o.frame[i]]
            name = self.name + ("__Frame" if frame_only else ("_" + key if key else ""))
            if frame_only and key:
                continue
            me = bpy.data.meshes.new(name)
            used = sorted({i for k in keep for i in o.f[k]})
            remap = {i: n for n, i in enumerate(used)}
            me.from_pydata([o.v[i] - o.pivot for i in used], [], [[remap[i] for i in o.f[k]] for k in keep])
            mats = []
            for k in keep:
                if o.m[k] not in mats:
                    mats.append(o.m[k])
            for m in mats:
                me.materials.append(material(m))
            look = {m: i for i, m in enumerate(mats)}
            me.polygons.foreach_set("material_index", [look[o.m[k]] for k in keep])
            uvl = me.uv_layers.new(name="UVMap")
            uvl.data.foreach_set("uv", [c for k in keep for p in o.uv[k] for c in p])
            me.polygons.foreach_set("use_smooth", [True] * len(keep))
            me.validate()
            ob = bpy.data.objects.new(name, me)
            (coll or bpy.context.scene.collection).objects.link(ob)
            weld_normals(ob)
            ob.location = o.pivot
            out[key] = ob
        for key, ob in out.items():
            par = self.objs[key].parent if key else None
            if key:
                p = out.get(par or "")
                if p:
                    ob.parent = p
                    ob.matrix_parent_inverse = Matrix.Translation(p_world(out, self.objs, par or "")).inverted()
        return out


def p_world(out, objs, key):
    return objs[key].pivot


class _At:
    def __init__(self, p, m):
        self.p, self.m = p, m

    def __enter__(self):
        self.old = self.p.M
        self.p.M = self.old @ self.m
        return self.p

    def __exit__(self, *a):
        self.p.M = self.old


class _Frame:
    def __init__(self, p):
        self.p = p

    def __enter__(self):
        self.old = self.p.is_frame
        self.p.is_frame = True

    def __exit__(self, *a):
        self.p.is_frame = self.old


def weld_normals(ob, angle=48):
    """Face-weighted normals, split at sharp edges: flat faces stay flat, chamfers and rounds catch the light softly."""
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    lim = math.radians(angle)
    for e in bm.edges:
        e.smooth = len(e.link_faces) == 2 and e.calc_face_angle(3.0) < lim
    bm.to_mesh(me)
    bm.free()
    n = len(me.polygons)
    if not n:
        return
    area = np.empty(n)
    me.polygons.foreach_get("area", area)
    nor = np.empty(n * 3)
    me.polygons.foreach_get("normal", nor)
    nor = nor.reshape(-1, 3)
    # Fans of faces round each vertex, cut at sharp edges, get one area-weighted normal.
    bm = bmesh.new()
    bm.from_mesh(me)
    loops = [None] * len(me.loops)
    start = np.empty(n, np.int64)
    me.polygons.foreach_get("loop_start", start)
    for v in bm.verts:
        left = {l.face.index: l for l in v.link_loops}
        while left:
            fi, l = left.popitem()
            fan, stack = [l], [l]
            while stack:
                c = stack.pop()
                for e in (c.edge, c.link_loop_prev.edge):
                    if e.smooth:
                        for f in e.link_faces:
                            if f.index in left:
                                nl = left.pop(f.index)
                                fan.append(nl)
                                stack.append(nl)
            s = np.zeros(3)
            for q in fan:
                s += nor[q.face.index] * area[q.face.index]
            s /= max(1e-12, np.linalg.norm(s))
            for q in fan:
                loops[q.index] = s
    bm.free()
    me.normals_split_custom_set([tuple(x) if x is not None else (0, 0, 1) for x in loops])


TEX = ""


# Materials of one colour (linear): export.py writes their little textures for the game.
GLOW = {"RF_Light": ((1, .90, .76), 9.0), "RF_LedGreen": ((.35, 1, .55), 5.0), "RF_LedRed": ((1, .12, .08), 5.0), "RF_Hot": ((1, .62, .30), 40.0)}
FLAT = {"RF_StopRed": ((.30, .025, .02), .35), "RF_Cell": ((.012, .020, .045), .10), "RF_Frost": ((.46, .55, .53), .30),
        "RF_Lens": ((.010, .012, .018), .05)}


def material(name):
    m = bpy.data.materials.get(name)
    if m:
        return m
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    if name == "RF_Glass":
        b.inputs["Base Color"].default_value = (0.90, 0.95, 0.93, 1)
        b.inputs["Roughness"].default_value = 0.03
        b.inputs["Transmission Weight"].default_value = 1.0
        b.inputs["IOR"].default_value = 1.45
        return m
    if name in GLOW:
        c, s = GLOW[name]
        b.inputs["Base Color"].default_value = (*c, 1)
        b.inputs["Emission Color"].default_value = (*c, 1)
        b.inputs["Emission Strength"].default_value = s
        return m

    if not TEX:                 # the exporter: only the name matters
        return m
    if name in FLAT:
        b.inputs["Base Color"].default_value = (*FLAT[name][0], 1)
        b.inputs["Roughness"].default_value = FLAT[name][1]
        return m

    def tex(kind, nc):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(f"{TEX}/T_{name}_{kind}.png", check_existing=True)
        if nc:
            n.image.colorspace_settings.name = "Non-Color"
        return n
    c = tex("BaseColor", False)
    nt.links.new(c.outputs[0], b.inputs["Base Color"])
    if name == "RF_Screens":
        nt.links.new(c.outputs[0], b.inputs["Emission Color"])
        b.inputs["Emission Strength"].default_value = 1.6
        b.inputs["Roughness"].default_value = 0.12
        return m
    if name == "RF_Labels":
        b.inputs["Roughness"].default_value = 0.5
        return m
    o = tex("ORM", True)
    s = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(o.outputs[0], s.inputs[0])
    nt.links.new(s.outputs[1], b.inputs["Roughness"])
    nt.links.new(s.outputs[2], b.inputs["Metallic"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(tex("Normal", True).outputs[0], nm.inputs["Color"])
    nt.links.new(nm.outputs[0], b.inputs["Normal"])
    return m
