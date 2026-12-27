"""Shapes for the great temple's kit: every part is a handful of rings and sheets with its own cut-out of a tiling scan, in real metres.

A piece stands in its own frame: x along the wall (or across), z up, its front looks to -y. `Kit` gathers faces with a slot name and flat
coordinates in metres; `Kit.mesh()` makes the Blender mesh. `bend` and `dome` lay a flat piece round a circle or on the inside of a sphere.
"""
import math
import random

import numpy as np

import bpy  # noqa: E402  (bmesh only exists once bpy is loaded)
import bmesh

from apart import apart

TILE = 4.0  # metres one repeat of a sheet covers


class Kit:
    def __init__(self, name, seed=0):
        self.name = name
        self.rng = random.Random(name + str(seed))
        self.v, self.f, self.uv, self.slot, self.slots = [], [], [], [], []

    def mat(self, slot):
        if slot not in self.slots:
            self.slots.append(slot)
        return self.slots.index(slot)

    def shift(self):
        return self.rng.uniform(0, 7), self.rng.uniform(0, 7)

    def grid(self, pts, slot, uv=None, close_u=False, close_v=False, flip=False, shift=None):
        """pts: rows of points (n, m, 3); uv in metres, or measured along the sheet."""
        p = np.asarray(pts, float)
        n, m = p.shape[:2]
        if uv is None:
            du = np.linalg.norm(np.diff(p, axis=1), axis=2).max(0) if m > 1 else np.zeros(0)
            dv = np.linalg.norm(np.diff(p, axis=0), axis=2).max(1) if n > 1 else np.zeros(0)
            U, V = np.concatenate([[0], np.cumsum(du)]), np.concatenate([[0], np.cumsum(dv)])
            uv = np.stack(np.broadcast_arrays(U[None, :], V[:, None]), -1)
        su, sv = shift or self.shift()
        base, k = len(self.v), self.mat(slot)
        self.v += [tuple(q) for q in p.reshape(-1, 3)]
        for i in range(n - 1 + close_v):
            for j in range(m - 1 + close_u):
                i1, j1 = (i + 1) % n, (j + 1) % m
                ids = [(i, j), (i, j1), (i1, j1), (i1, j)]
                t = [uv[a][b] for a, b in ids]
                if close_u and j == m - 1:
                    w = uv[i][-1][0] + (uv[i][-1][0] - uv[i][-2][0])
                    t[1], t[2] = (w, t[0][1]), (w, t[3][1])
                q = [base + a * m + b for a, b in ids]
                t = [((x[0] + su) / TILE, (x[1] + sv) / TILE) for x in t]
                if flip:
                    q, t = q[::-1], t[::-1]
                if len({self.v[a] for a in q}) < 3:
                    continue
                self.f.append(q), self.uv.append(t), self.slot.append(k)

    def poly(self, pts, slot, normal, shift=None):
        """One flat face, laid with the scan along its own two directions."""
        nrm = np.asarray(normal, float)
        nrm = nrm / (np.linalg.norm(nrm) or 1)
        a = np.cross([0, 0, 1], nrm) if abs(nrm[2]) < .9 else np.array([1., 0, 0])
        a /= np.linalg.norm(a)
        b = np.cross(nrm, a)
        su, sv = shift or self.shift()
        base = len(self.v)
        pts = [np.asarray(q, float) for q in pts]
        c = sum((np.cross(pts[i] - pts[0], pts[(i + 1) % len(pts)] - pts[0]) for i in range(len(pts))), np.zeros(3))
        if c.dot(nrm) < 0:
            pts = pts[::-1]
        self.v += [tuple(q) for q in pts]
        self.f.append(list(range(base, base + len(pts))))
        self.uv.append([((q.dot(a) + su) / TILE, (q.dot(b) + sv) / TILE) for q in pts])
        self.slot.append(self.mat(slot))

    def box(self, x0, y0, z0, x1, y1, z1, slot, bevel=.012, skip=""):
        """A block with its edges taken off; skip names sides nobody sees: any of l r f k b t."""
        s = self.shift()
        e = min(bevel, (x1 - x0) / 3, (y1 - y0) / 3, (z1 - z0) / 3)
        X, Y, Z = (x0, x0 + e, x1 - e, x1), (y0, y0 + e, y1 - e, y1), (z0, z0 + e, z1 - e, z1)
        sides = {"f": ([(X[1], Y[0], Z[1]), (X[2], Y[0], Z[1]), (X[2], Y[0], Z[2]), (X[1], Y[0], Z[2])], (0, -1, 0)),
                 "k": ([(X[1], Y[3], Z[1]), (X[2], Y[3], Z[1]), (X[2], Y[3], Z[2]), (X[1], Y[3], Z[2])], (0, 1, 0)),
                 "l": ([(X[0], Y[1], Z[1]), (X[0], Y[2], Z[1]), (X[0], Y[2], Z[2]), (X[0], Y[1], Z[2])], (-1, 0, 0)),
                 "r": ([(X[3], Y[1], Z[1]), (X[3], Y[2], Z[1]), (X[3], Y[2], Z[2]), (X[3], Y[1], Z[2])], (1, 0, 0)),
                 "b": ([(X[1], Y[1], Z[0]), (X[2], Y[1], Z[0]), (X[2], Y[2], Z[0]), (X[1], Y[2], Z[0])], (0, 0, -1)),
                 "t": ([(X[1], Y[1], Z[3]), (X[2], Y[1], Z[3]), (X[2], Y[2], Z[3]), (X[1], Y[2], Z[3])], (0, 0, 1))}
        for k, (q, n) in sides.items():
            if k not in skip:
                self.poly(q, slot, n, s)
        for i, j in ((0, 1), (3, 2)):  # the twelve taken-off edges
            for k, l in ((0, 1), (3, 2)):
                sx, sy = (-1 if i == 0 else 1), (-1 if k == 0 else 1)
                self.poly([(X[i], Y[l], Z[1]), (X[j], Y[k], Z[1]), (X[j], Y[k], Z[2]), (X[i], Y[l], Z[2])], slot, np.array((sx, sy, 0)) / 1.4142, s)
                self.poly([(X[i], Y[1], Z[l]), (X[i], Y[2], Z[l]), (X[j], Y[2], Z[k]), (X[j], Y[1], Z[k])], slot, np.array((sx, 0, sy)) / 1.4142, s)
                self.poly([(X[1], Y[i], Z[l]), (X[2], Y[i], Z[l]), (X[2], Y[j], Z[k]), (X[1], Y[j], Z[k])], slot, np.array((0, sx, sy)) / 1.4142, s)

    def run(self, prof, x0, x1, slot, n=1, ends=True, back=None):
        """A moulding along x: prof = [(out, z)], out counted towards the room (-y), from the bottom up. Its ends reach back to `back`."""
        xs = np.linspace(x0, x1, n + 1)
        s = self.shift()
        self.grid([[(x, -o, z) for x in xs] for o, z in prof], slot, shift=s)
        if ends:
            back = min(o for o, _ in prof) if back is None else back
            for x, nx in ((x0, -1), (x1, 1)):
                self.poly([(x, -back, prof[0][1])] + [(x, -o, z) for o, z in prof] + [(x, -back, prof[-1][1])], slot, (nx, 0, 0), s)

    def frame(self, x0, z0, x1, z1, prof, slot, y=0.0):
        """A picture frame moulding on the wall plane y: prof = [(inwards, out)]."""
        s = self.shift()
        rows = []
        for a, o in prof:
            rows.append([(x0 + a, y - o, z0 + a), (x1 - a, y - o, z0 + a), (x1 - a, y - o, z1 - a), (x0 + a, y - o, z1 - a)])
        rows = np.array(rows, float)
        L = [0, x1 - x0, x1 - x0 + z1 - z0, 2 * (x1 - x0) + z1 - z0]
        D = np.concatenate([[0], np.cumsum([math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(prof, prof[1:])])])
        for k in range(4):
            j = (k + 1) % 4
            ln = np.linalg.norm(rows[0][j] - rows[0][k])
            self.grid(rows[:, [k, j]], slot, uv=[[(L[k], d), (L[k] + ln, d)] for d in D], shift=s)

    def lathe(self, prof, slot, seg=48, at=(0, 0, 0), wobble=None, arc=None):
        """prof = [(radius, z)] from the bottom up; wobble(angle, z, r) changes the radius (flutes)."""
        a = np.linspace(0, 2 * math.pi, seg, endpoint=False) if arc is None else np.linspace(arc[0], arc[1], seg)
        rows = []
        for r, z in prof:
            rr = np.array([r if wobble is None else wobble(t, z, r) for t in a])
            rows.append(np.stack([at[0] + rr * np.cos(a), at[1] + rr * np.sin(a), np.full(len(a), at[2] + z)], -1))
        R = max(r for r, _ in prof)
        D = np.concatenate([[0], np.cumsum([math.hypot(b[0] - q[0], b[1] - q[1]) for q, b in zip(prof, prof[1:])])])
        self.grid(rows, slot, uv=[[(R * t, d) for t in a] for d in D], close_u=arc is None)

    def tube(self, path, r, slot, seg=8):
        path = np.asarray(path, float)
        rows, up = [], np.array([0, 0, 1.0])
        for i, p in enumerate(path):
            t = path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]
            t /= np.linalg.norm(t) + 1e-9
            if i == 0:
                s = np.cross(t, up if abs(t[2]) < .95 else np.array([1., 0, 0]))
            else:
                s = s - t * s.dot(t)  # carried along from ring to ring, so that the skin never twists
            s /= np.linalg.norm(s) + 1e-9
            u = np.cross(s, t)
            rad = r[i] if hasattr(r, "__len__") else r
            rows.append([p + rad * (math.cos(k * 2 * math.pi / seg) * s + math.sin(k * 2 * math.pi / seg) * u) for k in range(seg)])
        self.grid(rows, slot, close_u=True, flip=True)

    def move(self, start, fn):
        """Changes every point made since `start` (len(kit.v) then)."""
        self.v[start:] = [tuple(fn(np.array(q))) for q in self.v[start:]]

    def bend(self, R, start=0):
        """Round a circle of radius R about (0, -R): x becomes arc length on the wall line, the front looks at the middle."""
        def f(q):
            a, r = q[0] / R, R + q[1]
            return r * math.sin(a), r * math.cos(a) - R, q[2]
        self.v[start:] = [f(q) for q in self.v[start:]]

    def join(self, other, m=None):
        base = len(self.v)
        m = np.eye(4) if m is None else np.asarray(m, float)
        self.v += [tuple((m @ np.array([*q, 1.0]))[:3]) for q in other.v]
        flip = np.linalg.det(m[:3, :3]) < 0
        ids = [self.mat(s) for s in other.slots]
        for f, u, s in zip(other.f, other.uv, other.slot):
            f = [base + i for i in f]
            self.f.append(f[::-1] if flip else f), self.uv.append(u[::-1] if flip else u), self.slot.append(ids[s])

    def mesh(self, smooth=38):
        me = bpy.data.meshes.new(self.name)
        me.from_pydata(self.v, [], self.f)
        for s in self.slots:
            me.materials.append(bpy.data.materials.get(s) or bpy.data.materials.new(s))
        me.polygons.foreach_set("material_index", self.slot)
        lay = me.uv_layers.new(name="UVMap")
        flat = [c for face in self.uv for q in face for c in q]
        if len(flat) == 2 * len(me.loops):
            lay.data.foreach_set("uv", flat)
        else:
            raise ValueError(self.name + ": a face twice or with a point twice")
        bm = bmesh.new()
        bm.from_mesh(me)
        apart(bm)  # while every sheet still has corners of its own
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
        bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-5)
        for f in bm.faces:
            f.smooth = True
        lim = math.radians(smooth)
        for e in bm.edges:
            if len(e.link_faces) != 2 or e.link_faces[0].material_index != e.link_faces[1].material_index or e.calc_face_angle(0) > lim:
                e.smooth = False
        bm.to_mesh(me)
        bm.free()
        return me


def turn(yaw, x=0, y=0, z=0, s=1.0):
    a = math.radians(yaw)
    c, n = math.cos(a) * s, math.sin(a) * s
    return np.array([[c, -n, 0, x], [n, c, 0, y], [0, 0, s, z], [0, 0, 0, 1]], float)
