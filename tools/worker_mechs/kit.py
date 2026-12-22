"""Modelling kit for the worker machines (tools/worker_mechs, docs/design/worker-mechs.md). Runs inside Blender. Grew out of
tools/robots/kit.py (the defense robots); kept apart so either set can change without the other.


Every machine is written in its own frame: x forward, y left, z up, metres, on the ground at the origin. A Model holds named
parts (each a rigid mesh with a pivot, hung on a parent); finish() turns the nose to Blender -Y, the way the game's
flying machines are prepped. Pieces are real geometry with real bevels: nothing here is faked in a texture.
"""
import math
import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

# Surfaces, by index: the paint step (paint.py) gives each one its scan and wear.
MATS = ["armour", "frame", "steel", "gun", "rubber", "polymer", "glass", "glow", "brass", "cable", "chrome", "carbon",
        "shell", "soot", "mesh", "fabric", "alloy", "lamp", "paint2", "bristle", "castiron", "eye"]
MI = {m: i for i, m in enumerate(MATS)}


def T(x=0, y=0, z=0):
    return Matrix.Translation((x, y, z))


def R(ax, deg):
    return Matrix.Rotation(math.radians(deg), 4, ax.upper())


def S(x, y, z):
    return Matrix.Diagonal((x, y, z, 1))


MIRROR = S(1, -1, 1)


class Part:
    def __init__(self, name, pivot=(0, 0, 0), parent=None, info=None):
        self.name, self.pivot, self.parent, self.info = name, Vector(pivot), parent, info or {}
        self.bm = bmesh.new()
        self.like = None  # (part, matrix): the same mesh and texture as another part, placed by the matrix
        self.uvfrom = None   # another part whose texture space this one shares (same mesh order)
        self.repeat = None   # (faces a unit, units, units with their own texture): the rest reuse those

    # ---- adding pieces ----
    def add(self, bm, m=None, mat="armour", smooth=True, sym=False):
        """Take a piece in (its own bmesh), placed by m. sym also adds its mirror image across the middle."""
        big = [f for f in bm.faces if len(f.verts) > 4]
        if big:
            bmesh.ops.triangulate(bm, faces=big)
        for f in bm.faces:
            f.smooth = smooth
            if f.material_index == 0:
                f.material_index = MI[mat] + 100
        me = bpy.data.meshes.new("t")
        bm.to_mesh(me)
        bm.free()
        for k in ([m or Matrix()] + ([MIRROR @ (m or Matrix())] if sym else [])):
            c = me.copy()
            c.transform(k)
            if k.determinant() < 0:
                c.flip_normals()
            self.bm.from_mesh(c)
            bpy.data.meshes.remove(c)
        bpy.data.meshes.remove(me)
        return self

    def box(self, size, at=(0, 0, 0), mat="armour", b=0.004, seg=2, rot=None, sym=False, taper=None):
        self.add(box(size, b, seg, taper), T(*at) @ (rot or Matrix()), mat, sym=sym)
        return self

    def prism(self, pts, depth, m=None, mat="armour", b=0.004, seg=2, sym=False):
        self.add(prism(pts, depth, b, seg), m, mat, sym=sym)
        return self

    def cyl(self, r, h, at=(0, 0, 0), ax="z", mat="steel", b=0.002, n=32, r2=None, sym=False, rot=None):
        self.add(cyl(r, h, b, n, r2), T(*at) @ (rot or Matrix()) @ AX[ax], mat, sym=sym)
        return self

    def lathe(self, prof, at=(0, 0, 0), ax="z", mat="steel", n=40, sym=False, rot=None):
        self.add(lathe(prof, n), T(*at) @ (rot or Matrix()) @ AX[ax], mat, sym=sym)
        return self

    def tube(self, pts, r, mat="cable", n=8, sym=False, sub=4, ribs=0):
        self.add(tube(pts, r, n, sub, ribs), None, mat, sym=sym)
        return self

    def bolts(self, pts, r=0.006, h=0.004, ax="z", mat="steel", sym=False, rot=None):
        for p in pts:
            self.bolt(T(*p) @ (rot or Matrix()) @ AX[ax], r, h, mat, sym)
        return self


    def bolt(self, m, r=0.006, h=0.004, mat="steel", sym=False, washer=True):
        """A chamfered hex head on a washer, z of m out: 40 triangles, no hidden underside."""
        self.add(lathe([(r, -h * 0.5), (r, h * 0.3), (r * 0.82, h * 0.5), (0, h * 0.5)], 6), m, mat, smooth=False, sym=sym)
        if washer:
            self.add(lathe([(r * 1.5, -h * 0.5), (r * 1.42, -h * 0.15), (r * 0.9, -h * 0.15)], 10), m, mat, sym=sym)
        return self


AX = {"z": Matrix(), "x": R("y", 90), "y": R("x", -90), "-x": R("y", -90), "-y": R("x", 90), "-z": R("x", 180)}


def _bevel(bm, b, seg, ang=28):
    if b <= 0:
        return
    es = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(ang)]
    bmesh.ops.bevel(bm, geom=es, offset=b, offset_type="OFFSET", segments=seg, profile=0.6, affect="EDGES", clamp_overlap=True)


def box(size, b=0.004, seg=2, taper=None):
    """A bevelled box about its middle. taper (tx, ty): the top face scaled by those shares."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        if taper and v.co.z > 0:
            v.co.x *= taper[0]
            v.co.y *= taper[1]
        v.co = Vector((v.co.x * size[0], v.co.y * size[1], v.co.z * size[2]))
    _bevel(bm, min(b, min(size) * 0.45), seg)
    return bm


def prism(pts, depth, b=0.004, seg=2):
    """A closed outline in x/z, given depth along y about the middle, bevelled."""
    bm = bmesh.new()
    lo = [bm.verts.new((p[0], -depth / 2, p[1])) for p in pts]
    hi = [bm.verts.new((p[0], depth / 2, p[1])) for p in pts]
    bm.faces.new(lo)
    bm.faces.new(hi[::-1])
    n = len(pts)
    for i in range(n):
        bm.faces.new((lo[(i + 1) % n], lo[i], hi[i], hi[(i + 1) % n]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    _bevel(bm, b, seg)
    return bm


def cyl(r, h, b=0.002, n=32, r2=None):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=n, radius1=r, radius2=r if r2 is None else r2, depth=h)
    if b > 0:
        es = [e for e in bm.edges if len(e.link_faces) == 2 and any(len(f.verts) > 4 for f in e.link_faces)]
        bmesh.ops.bevel(bm, geom=es, offset=b, offset_type="OFFSET", segments=2, profile=0.6, affect="EDGES", clamp_overlap=True)
    return bm


def lathe(prof, n=40):
    """(radius, height) points turned about z; ends on the axis (r 0) close."""
    bm = bmesh.new()
    rings = []
    for r, z in prof:
        if r < 1e-6:
            rings.append([bm.verts.new((0, 0, z))])
        else:
            rings.append([bm.verts.new((r * math.cos(2 * math.pi * i / n), r * math.sin(2 * math.pi * i / n), z)) for i in range(n)])
    closed = prof[0] == prof[-1]
    if closed:
        for v in rings.pop():
            bm.verts.remove(v)
        rings.append(rings[0])
    for a, c in zip(rings, rings[1:]):
        for i in range(n):
            j = (i + 1) % n
            q = [a[i % len(a)], a[j % len(a)], c[j % len(c)], c[i % len(c)]]
            q = list(dict.fromkeys(q))
            if len(q) > 2:
                bm.faces.new(q)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def tube(pts, r, n=8, sub=4, ribs=0):
    """A round hose through the points (Catmull-Rom). ribs: a ridge every that many metres."""
    P = [Vector(p) for p in pts]
    P = [P[0] * 2 - P[1]] + P + [P[-1] * 2 - P[-2]]
    C = []
    for i in range(1, len(P) - 2):
        p0, p1, p2, p3 = P[i - 1:i + 3]
        for k in range(sub):
            t = k / sub
            C.append(0.5 * ((2 * p1) + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t ** 3))
    C.append(P[-2])
    if ribs:
        D, L = [], 0.0
        for a, c in zip(C, C[1:]):
            m = max(1, int((c - a).length / (ribs / 4)))
            D += [a.lerp(c, k / m) for k in range(m)]
        C = D + [C[-1]]
    bm = bmesh.new()
    up = Vector((0, 0, 1))
    rings = []
    for i, c in enumerate(C):
        d = (C[min(i + 1, len(C) - 1)] - C[max(i - 1, 0)]).normalized()
        s = d.cross(up)
        s = s.normalized() if s.length > 1e-3 else d.cross(Vector((1, 0, 0))).normalized()
        up = s.cross(d).normalized()
        q = r * (1.16 if ribs and i % 4 < 2 else 1.0)
        rings.append([bm.verts.new(c + q * (math.cos(2 * math.pi * k / n) * s + math.sin(2 * math.pi * k / n) * up)) for k in range(n)])
    for a, c in zip(rings, rings[1:]):
        for k in range(n):
            bm.faces.new((a[k], a[(k + 1) % n], c[(k + 1) % n], c[k]))
    bm.faces.new(rings[0][::-1])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def loft(secs, n=28, power=2.6, cap=0.6, sub=4):
    """A body along x through sections (x, half width, z low, z high[, corner power]): superellipses, smoothly joined."""
    secs = [tuple(s) + ((power,) if len(s) < 5 else ()) for s in secs]
    A = np.array(secs, float)
    P = np.vstack([2 * A[0] - A[1], A, 2 * A[-1] - A[-2]])
    out = []
    for i in range(1, len(P) - 2):
        for k in range(sub):
            t = k / sub
            p0, p1, p2, p3 = P[i - 1:i + 3]
            m1, m2 = [np.where((b - a) * (c - b) > 0, (c - a) / 2, 0) for a, b, c in ((p0, p1, p2), (p1, p2, p3))]
            h = lambda t: (2 * t ** 3 - 3 * t * t + 1, t ** 3 - 2 * t * t + t, -2 * t ** 3 + 3 * t * t, t ** 3 - t * t)
            a, b, c, d = h(t)
            q = a * p1 + b * m1 + c * p2 + d * m2
            q[0] = p1[0] + (p2[0] - p1[0]) * t
            out.append(q)
    out.append(P[-2])
    bm = bmesh.new()
    rings = []
    for x, w, lo, hi, pw in out:
        r = []
        for j in range(n):
            a = 2 * math.pi * (j + 0.5) / n
            c, s = math.cos(a), math.sin(a)
            r.append(bm.verts.new((x, w * math.copysign(abs(c) ** (2 / pw), c), (lo + hi) / 2 + (hi - lo) / 2 * math.copysign(abs(s) ** (2 / pw), s))))
        rings.append(r)
    for a, b in zip(rings, rings[1:]):
        for j in range(n):
            bm.faces.new((a[j], a[(j + 1) % n], b[(j + 1) % n], b[j]))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def blade(r0, r1, c0, c1, t0, t1, thick=0.10, n=14, m=9, sweep=0.0):
    """One fan blade along +x, lift along z: chord c0 to c1, twist t0 to t1 degrees, a real aerofoil section."""
    bm = bmesh.new()
    rings = []
    for i in range(n):
        s = i / (n - 1)
        r = r0 + (r1 - r0) * s
        c = (c0 + (c1 - c0) * s) * (1.0 if s < 0.9 else math.sqrt(max(0.05, 1 - ((s - 0.9) / 0.1) ** 2 * 0.95)))
        a = math.radians(t0 + (t1 - t0) * s ** 0.7)
        pts = []
        for j in range(2 * m):
            u = j / m if j < m else 2 - j / m
            x = 0.5 * (1 - math.cos(math.pi * u))
            y = 5 * thick * (0.2969 * math.sqrt(x) - 0.126 * x - 0.3516 * x * x + 0.2843 * x ** 3 - 0.1036 * x ** 4) * (1 if j < m else -1) + 0.16 * x * (1 - x)
            p, q = (x - 0.35) * c, y * c
            pts.append(bm.verts.new((r, p * math.cos(a) + q * math.sin(a) + sweep * s * s, -p * math.sin(a) + q * math.cos(a))))
        rings.append(pts)
    k = 2 * m
    for a, b in zip(rings, rings[1:]):
        for j in range(k):
            bm.faces.new((a[j], a[(j + 1) % k], b[(j + 1) % k], b[j]))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def cut(bm, cutters):
    """bm with the cutter bmeshes taken out (exact boolean). New faces keep the piece's surface."""
    def ob(b, n):
        me = bpy.data.meshes.new(n)
        b.to_mesh(me)
        b.free()
        o = bpy.data.objects.new(n, me)
        bpy.context.scene.collection.objects.link(o)
        return o
    a = ob(bm, "a")
    cs = []
    for i, c in enumerate(cutters):
        cs.append(ob(c, f"c{i}"))
        md = a.modifiers.new(f"b{i}", "BOOLEAN")
        md.object, md.operation, md.solver = cs[-1], "DIFFERENCE", "EXACT"
    ev = a.evaluated_get(bpy.context.evaluated_depsgraph_get())
    out = bmesh.new()
    out.from_mesh(ev.to_mesh())
    ev.to_mesh_clear()
    for o in [a] + cs:
        me = o.data
        bpy.data.objects.remove(o)
        bpy.data.meshes.remove(me)
    for f in out.faces:
        f.material_index = 0
    return out


def moved(bm, m):
    bmesh.ops.transform(bm, matrix=m, verts=bm.verts)
    return bm


class Model:
    def __init__(self, name):
        self.name, self.parts, self.lift = name, {}, 0.0

    def part(self, name, pivot=(0, 0, 0), parent=None, **info):
        p = self.parts[name] = Part(name, pivot, parent, info)
        return p

    def like(self, name, other, m, pivot, parent=None, **info):
        """Another copy of a part, placed by m, sharing its mesh and texture space."""
        p = self.parts[name] = Part(name, pivot, parent, info)
        p.like = (other, m)
        return p

    def finish(self):
        """Parts to objects (nose to -Y), every vertex in the machine's frame. Returns {name: object}."""
        turn = R("z", -90) @ T(0, 0, self.lift)
        obs = {}
        col = bpy.context.scene.collection
        mats = [bpy.data.materials.get(m) or bpy.data.materials.new(m) for m in MATS]
        for i, p in enumerate(self.parts.values()):
            if p.like:
                src = obs[p.like[0]]
                me = src.data.copy()
                me.transform(turn @ p.like[1] @ turn.inverted())
                if p.like[1].determinant() < 0:
                    me.flip_normals()
            else:
                me = bpy.data.meshes.new(p.name)
                for f in p.bm.faces:
                    f.material_index -= 100
                p.bm.to_mesh(me)
                p.bm.free()
                for m in mats:
                    me.materials.append(m)
                me.transform(turn)
            o = bpy.data.objects.new(p.name, me)
            col.objects.link(o)
            o.pass_index = i + 1
            if not p.like:
                me.set_sharp_from_angle(angle=math.radians(180 if getattr(self, "smooth", False) else 42))
                md = o.modifiers.new("wn", "WEIGHTED_NORMAL")
                md.keep_sharp = True
                bpy.context.view_layer.objects.active = o
                for q in bpy.context.selected_objects:
                    q.select_set(False)
                o.select_set(True)
                bpy.ops.object.modifier_apply(modifier="wn")
            obs[p.name] = o
        self.obs = obs
        return obs

    def tris(self):
        return sum(sum(len(f.vertices) - 2 for f in o.data.polygons) for o in self.obs.values())


# Which scan each surface is, how it is tinted (sRGB 0-255), how rough, how big a tile is (metres). The Remnant family look:
# worn bone paint over dark wet steel; every surface is a photo scan, never a flat colour (sneed 2026-12-22).
PALETTE = {
    "armour": dict(scan="PaintedMetal009", tile=0.55, tint=(160, 152, 134), detail=0.62, rough=0.50, rvar=0.8, paint=1, bump=0.00016),
    "paint2": dict(scan="PaintedMetal004", tile=0.5, tint=(70, 76, 78), detail=0.7, rough=0.52, rvar=0.7, paint=1, bump=0.00014),
    "frame": dict(scan="Metal046B", tile=0.45, tint=(52, 52, 51), detail=0.9, rough=0.46, rvar=0.8, metal=1, bump=0.00012),
    "steel": dict(scan="Metal032", tile=0.35, tint=(126, 122, 115), detail=0.9, rough=0.38, metal=1, bump=0.00007),
    "gun": dict(scan="Metal012", tile=0.3, tint=(62, 61, 61), detail=0.9, rough=0.40, metal=1, bump=0.00006),
    "castiron": dict(scan="Rust006", tile=0.5, tint=(58, 54, 50), detail=0.9, rough=0.68, metal=0.7, bump=0.0004),
    "rubber": dict(scan="Rubber004", tile=0.3, tint=(36, 35, 34), detail=0.8, rough=0.84, bump=0.0002),
    "polymer": dict(scan="Plastic013A", tile=0.25, tint=(33, 34, 35), detail=0.6, rough=0.56, bump=0.00008),
    "glass": dict(scan="Metal032", tile=1.0, tint=(9, 8, 9), detail=0.1, rough=0.05, rvar=0.05, bump=0.0),
    "glow": dict(scan="Metal032", tile=1.0, tint=(210, 170, 110), detail=0.1, rough=0.3, rvar=0.1, bump=0.0, emit=(255, 190, 110)),
    "eye": dict(scan="Metal032", tile=1.0, tint=(150, 14, 8), detail=0.1, rough=0.10, rvar=0.05, bump=0.0, emit=(255, 28, 12)),
    "brass": dict(scan="Metal032", tile=0.3, tint=(176, 136, 72), detail=0.8, rough=0.32, metal=1, bump=0.00003),
    "cable": dict(scan="Rubber001", tile=0.2, tint=(30, 30, 31), detail=0.6, rough=0.66, bump=0.0001),
    "chrome": dict(scan="Metal032", tile=0.5, tint=(205, 204, 200), detail=0.3, rough=0.13, rvar=0.2, metal=1, bump=0.0),
    "carbon": dict(scan="Fabric062", tile=0.12, tint=(26, 27, 29), detail=0.9, rough=0.34, rvar=0.3, bump=0.00008),
    "shell": dict(scan="Plastic013A", tile=0.5, tint=(150, 148, 140), detail=0.5, rough=0.45, paint=1, bump=0.00006),
    "soot": dict(scan="Rust004", tile=0.4, tint=(44, 38, 34), detail=0.8, rough=0.82, metal=0.5, bump=0.0002),
    "mesh": dict(scan="Metal012", tile=0.2, tint=(60, 60, 60), detail=0.7, rough=0.5, metal=1),
    "fabric": dict(scan="Fabric062", tile=0.18, tint=(92, 86, 68), detail=0.8, rough=0.93, bump=0.0004),
    "bristle": dict(scan="Fabric062", tile=0.1, tint=(92, 74, 50), detail=0.9, rough=0.88, bump=0.0),
    "alloy": dict(scan="Metal049A", tile=0.5, tint=(150, 150, 148), detail=0.7, rough=0.34, metal=1, bump=0.00006),
    "lamp": dict(scan="Metal032", tile=1.0, tint=(196, 196, 186), detail=0.05, rough=0.10, rvar=0.05, bump=0.0, emit=(120, 116, 100)),
    "stencil": (52, 50, 46),
    "soil": (60, 51, 40),
}
