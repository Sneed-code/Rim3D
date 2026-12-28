"""The temple's statues: scanned stone figures (Poly Haven, CC0) set on what the kit makes. A: whole. B: a head on a square shaft, as at a
crossroads. C: broken off above the hips, the break rough and pale. GT_Fern and GT_Moss for the garden under the eye come from there too."""
import math

import bpy
import bmesh
import numpy as np
from mathutils import Matrix, Vector, noise

from shapes import Kit

FOLDER = [""]  # where the scans lie: set by whoever makes the pieces


class Made:
    """Something with a mesh(), as a Kit has."""
    def __init__(self, fn):
        self.fn = fn

    def mesh(self):
        return self.fn()


def scan(name, tall):
    from scene import scanned
    return scanned(FOLDER[0], name, tall)


def together(name, parts):
    bm = bmesh.new()
    me = bpy.data.meshes.new(name)
    slots = []
    for mesh, m in parts:
        ids = []
        for mat in mesh.materials:
            if mat not in slots:
                slots.append(mat)
            ids.append(slots.index(mat))
        mesh = mesh.copy()
        mesh.transform(m)
        first = len(bm.faces)
        if mesh.uv_layers and mesh.uv_layers[0].name != "UVMap":
            mesh.uv_layers[0].name = "UVMap"
        bm.from_mesh(mesh)
        bm.faces.ensure_lookup_table()
        for f in bm.faces[first:]:
            f.material_index = ids[f.material_index]
    for mat in slots:
        me.materials.append(mat)
    bm.to_mesh(me)
    bm.free()
    return me


def statue_a():
    return together("GT_Statue_A", [(scan("gothic_statue", 2.5), Matrix())])


def statue_b():
    k = Kit("shaft", 5)
    k.box(-.34, -.32, 0, .34, .32, .14, "GT_Pale", .02, "b")
    k.box(-.25, -.23, .14, .25, .23, 1.62, "GT_Pale", .014, "bt")
    for s in (-1, 1):  # the stumps where a wreath hung
        k.box(s * .31 - .06, -.06, 1.34, s * .31 + .06, .06, 1.46, "GT_Pale", .012)
    k.box(-.30, -.28, 1.62, .30, .28, 1.70, "GT_Pale", .018, "")
    k.frame(-.17, .34, .17, 1.18, [(0, 0), (.012, .012), (.03, .014), (.04, -.006), (.05, -.008)], "GT_Pale", -.23)
    k.tube([(-.08, -.232, .96), (0, -.236, .99), (.08, -.232, .96)], .008, "GT_Bronze", 6)
    k.tube([(-.08, -.232, .955), (0, -.236, .925), (.08, -.232, .955)], .008, "GT_Bronze", 6)
    k.lathe([(.0, 0), (.022, .001), (.018, .012), (.0, .018)], "GT_Bronze", 14)
    k.move(len(k.v) - 14 * 4, lambda q: np.array((q[0], -.232 - q[2], .957 + q[1])))
    return together("GT_Statue_B", [(k.mesh(), Matrix()), (scan("marble_bust_01", .78), Matrix.Translation((0, 0, 1.695)))])


def statue_c():
    me = scan("gothic_statue", 2.5)
    bm = bmesh.new()
    bm.from_mesh(me)
    at, n = Vector((0, 0, 1.36)), Vector((.34, -.16, 1)).normalized()
    bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=at, plane_no=n, clear_outer=True)
    rim = np.array([v.co[:] for v in bm.verts if any(len(e.link_faces) == 1 for e in v.link_edges) and abs((v.co - at).dot(n)) < 1e-4])
    bm.to_mesh(me)
    bm.free()
    # The scan is a shell: each broken limb gets a rough core of its own that fills it to its outer edge.
    cores = Kit("core", 7)
    a = np.array(n.cross(Vector((0, 1, 0))).normalized())
    b = np.cross(np.array(n), a)
    for group in (rim[:, 0] < -.21, rim[:, 0] >= -.21):  # the lowered arm, the body
        p = rim[group]
        mid = (p.max(0) + p.min(0)) / 2
        u, v = (p - mid) @ a, (p - mid) @ b
        way, far, N = np.arctan2(v, u), np.hypot(u, v), 40
        out = np.array([max([r for w, r in zip(way, far) if abs((w - t + math.pi) % (2 * math.pi) - math.pi) < .16] or [far.mean()]) for t in np.arange(N) * 2 * math.pi / N])
        rows = []
        for share in (1.0, .97, .8, .6, .4, .2, .02):
            row = []
            for t, r in zip(np.arange(N) * 2 * math.pi / N, out):
                q = mid + (a * math.cos(t) + b * math.sin(t)) * r * share
                lift = -.05 if share == 1 else -.012 + .05 * min(1, 2.5 * (1 - share)) * float(noise.noise(Vector(q * 13))) + .02 * float(noise.noise(Vector(q * 37)))
                row.append(q + np.array(n) * lift)
            rows.append(row)
        cores.grid(rows, "GT_Grey", close_u=True)
    return together("GT_Statue_C", [(me, Matrix()), (cores.mesh(smooth=16), Matrix())])


def garden():
    """The earth and moss under the eye, with ferns on it."""
    from small import garden as earth
    rng = np.random.default_rng(3)
    fern, parts = scan("fern_02", 0), [(earth().mesh(), Matrix())]
    for _ in range(26):
        t, r = rng.uniform(-1.0, 1.0), rng.uniform(4.5, 6.0)
        parts.append((fern, Matrix.Translation((r * math.cos(t), r * math.sin(t), .30 * (1 - (r - 4.35) / 2.7))) @ Matrix.Rotation(rng.uniform(0, 6.28), 4, "Z") @ Matrix.Scale(rng.uniform(.5, 1.1), 4)))
    return together("GT_EyeGarden", parts)


PIECES = {"GT_EyeGarden": lambda: Made(garden), "GT_Statue_A": lambda: Made(statue_a), "GT_Statue_B": lambda: Made(statue_b), "GT_Statue_C": lambda: Made(statue_c)}
