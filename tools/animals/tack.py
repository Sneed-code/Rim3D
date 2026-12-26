"""Saddles, bridles and harness for the animals pawns ride (docs/design/riding.md "Tack").

    blender -b -P tools/animals/tack.py -- <model> [--body FILE] [--size 4096] [--out DIR] [--blend FILE] [--no-bake]

Builds the tack straight onto the animal's own body (rays find its skin), skins it to the animal's bones, bakes scanned
leather, cloth, rope and metal (ambientCG and Poly Haven, CC0) with wear into one set of maps, and writes
assets/raw/tack/<Model>_<piece>.glb, each on the animal's skeleton: `Tack` (saddle and bridle, with the maps they all
share), `Tack_ReinsHeld` (reins up in the rider's hands), `Tack_ReinsRest` (reins lying on the neck, both hands on a gun),
and `Tack_Mid` and `Tack_Far` (the saddle with fewer triangles).
What is worn and where is `tack` on the model's entry in assets/animal_art.json. Metres; the animal faces -Y, its left is +X.
"""
import json
import math
import os
import sys
import urllib.request
import zipfile

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
CACHE = os.path.join(ROOT, "assets", "raw", "tack_textures")
OUT = os.path.join(ROOT, "assets", "raw", "tack")

# name: (source, asset, picture size in metres, colour multiplier (r, g, b), roughness offset)
SURFACES = {
    "saddle": ("ph", "fabric_leather_02", 0.5, (0.42, 0.30, 0.24), 0.0),
    "dark": ("ph", "brown_leather", 0.4, (0.36, 0.27, 0.23), 0.02),
    "strap": ("acg", "Leather014", 0.45, (0.85, 0.52, 0.34), 0.0),
    "seat": ("acg", "Leather014", 0.5, (1.25, 0.95, 0.72), -0.08),
    "blanket": ("acg", "Fabric013", 0.17, (2.5, 2.0, 1.6), 0.1),
    "rug": ("acg", "Fabric013", 0.15, (1.75, 1.15, 0.80), 0.1),
    "rug2": ("acg", "Fabric013", 0.12, (1.05, 0.95, 0.95), 0.1),
    "cushion": ("acg", "Fabric013", 0.13, (1.9, 1.05, 0.75), 0.1),
    "tassel": ("ph", "hessian_230", 0.16, (0.62, 0.20, 0.15), 0.1),
    "felt": ("ph", "caban", 0.27, (0.9, 0.82, 0.72), 0.1),
    "canvas": ("ph", "hessian_230", 0.27, (0.72, 0.72, 0.62), 0.05),
    "cinch": ("ph", "hessian_230", 0.16, (1.15, 1.02, 0.85), 0.05),
    "rope": ("acg", "Rope001", 0.05, (1.0, 0.93, 0.8), 0.1),
    "wood": ("ph", "wooden_barrel", 1.3, (1.1, 0.95, 0.8), -0.1),
    "steel": ("acg", "Metal046A", 0.3, (0.9, 0.88, 0.84), 0.12),
    "brass": ("acg", "Metal048A", 0.3, (0.62, 0.55, 0.42), 0.15),
}
METALS = ("steel", "brass")


def fetch(url, path):
    if not os.path.exists(path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
        with urllib.request.urlopen(req, timeout=300) as r, open(path + ".part", "wb") as f:
            f.write(r.read())
        os.replace(path + ".part", path)
    return path


def surface_maps(name):
    """The scan's colour, normal and roughness pictures, downloaded once."""
    source, asset = SURFACES[name][:2]
    folder = os.path.join(CACHE, asset)
    if source == "ph":
        out = {}
        listing = json.load(open(fetch("https://api.polyhaven.com/files/" + asset, os.path.join(folder, "files.json"))))
        for key, role in ((next(k for k in ("Diffuse", "col_1", "col_01") if k in listing), "color"), ("nor_gl", "normal"), ("Rough", "rough")):
            out[role] = fetch(listing[key]["2k"]["jpg"]["url"], os.path.join(folder, asset + "_" + role + ".jpg"))
        return out
    res = "1K-JPG" if asset.startswith("Rope") else "2K-JPG"
    pack = fetch("https://ambientcg.com/get?file=%s_%s.zip" % (asset, res), os.path.join(folder, asset + ".zip"))
    out = {}
    with zipfile.ZipFile(pack) as z:
        for end, role in (("Color", "color"), ("NormalGL", "normal"), ("Roughness", "rough")):
            path = os.path.join(folder, asset + "_" + role + ".jpg")
            if not os.path.exists(path):
                with open(path, "wb") as f:
                    f.write(z.read("%s_%s_%s.jpg" % (asset, res, end)))
            out[role] = path
    return out


# ---- The animal -----------------------------------------------------------------------------------------------------

class Beast:
    """The animal as it stands (its Idle clip's first frame when `posed`), its skin to lay things on, and its bones."""

    def __init__(self, path, skip, posed):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        self.skip = skip
        if path.endswith(".json"):
            self.from_dump(path)
            return
        bpy.ops.import_scene.gltf(filepath=path)
        self.arm = [o for o in bpy.data.objects if o.type == "ARMATURE"][0]
        self.meshes = [o for o in bpy.data.objects if o.type == "MESH" and any(m.type == "ARMATURE" for m in o.modifiers)]
        for o in list(bpy.data.objects):
            if o.type == "MESH" and o not in self.meshes:
                bpy.data.objects.remove(o)
        if self.arm.animation_data:
            for t in self.arm.animation_data.nla_tracks:
                t.mute = True
            self.arm.animation_data.action = None
        if posed:
            act = [a for a in bpy.data.actions if posed in a.name][0]
            self.arm.animation_data.action = act
            if act.slots:
                self.arm.animation_data.action_slot = act.slots[0]
            bpy.context.scene.frame_set(int(act.frame_range[0]))
        else:
            for b in self.arm.pose.bones:
                b.matrix_basis = Matrix()
        bpy.context.view_layer.update()
        dg = bpy.context.evaluated_depsgraph_get()
        verts, faces, groups, furry = [], [], [], []
        for o in self.meshes:
            ev = o.evaluated_get(dg)
            m = ev.to_mesh()
            n = len(verts)
            verts += [o.matrix_world @ v.co for v in m.vertices]
            names = [g.name for g in o.vertex_groups]
            groups += [{names[g.group]: g.weight for g in v.groups if g.weight > 0.001} for v in o.data.vertices]
            for p in m.polygons:
                mat = o.data.materials[p.material_index].name if o.data.materials else ""
                hair = any(s.lower() in (mat + o.name).lower() for s in skip)
                (furry if hair else faces).append([n + i for i in p.vertices])
            ev.to_mesh_clear()
        self.furred = BVHTree.FromPolygons(verts, faces + furry)  # with its mane and wool
        used = sorted({i for f in faces for i in f})
        at = {v: i for i, v in enumerate(used)}
        self.verts = [verts[i] for i in used]
        self.faces = [[at[i] for i in f] for f in faces]
        self.groups = [groups[i] for i in used]
        self.tree = BVHTree.FromPolygons(self.verts, self.faces)
        # What a point on the animal does between the bind pose and now, per bone.
        w = self.arm.matrix_world
        self.moved = {b.name: w @ b.matrix @ self.arm.data.bones[b.name].matrix_local.inverted() @ w.inverted() for b in self.arm.pose.bones}

    def stances(self, clips, each=4):
        """The animal in `each` moments of each clip: its skin and what each bone does to a point laid on it standing still."""
        out = []
        data = self.arm.animation_data
        w = self.arm.matrix_world
        for act in [a for a in bpy.data.actions if any(a.name == c or a.name.startswith(c + "_") for c in clips)] if data else []:
            data.action = act
            if act.slots:
                data.action_slot = act.slots[0]
            first, last = act.frame_range
            for k in range(each):
                bpy.context.scene.frame_set(int(first + (last - first) * k / each))
                bpy.context.view_layer.update()
                dg = bpy.context.evaluated_depsgraph_get()
                verts, faces = [], []
                for o in self.meshes:
                    m = o.evaluated_get(dg).to_mesh()
                    n = len(verts)
                    verts += [o.matrix_world @ v.co for v in m.vertices]
                    faces += [[n + i for i in q.vertices] for q in m.polygons
                              if not any(x.lower() in ((o.data.materials[q.material_index].name if o.data.materials else "") + o.name).lower() for x in self.skip)]
                    o.evaluated_get(dg).to_mesh_clear()
                move = {b.name: w @ b.matrix @ self.arm.data.bones[b.name].matrix_local.inverted() @ w.inverted() for b in self.arm.pose.bones}
                out.append((BVHTree.FromPolygons(verts, faces), move))
        if data:
            data.action = None
            for b in self.arm.pose.bones:
                b.matrix_basis = Matrix()
            bpy.context.view_layer.update()
        print("TACK stances", len(out))
        return out

    def from_dump(self, path):
        """A pack's animal, written out by Unreal (-run=AnimalBody): places in metres, facing -Y, as it stands."""
        d = json.load(open(path, encoding="utf-8"))
        names = [b["name"] for b in d["bones"]]
        data = bpy.data.armatures.new("Armature")
        self.arm = bpy.data.objects.new("Armature", data)
        bpy.context.scene.collection.objects.link(self.arm)
        bpy.context.view_layer.objects.active = self.arm
        bpy.ops.object.mode_set(mode="EDIT")
        made = []
        for b in d["bones"]:
            e = data.edit_bones.new(b["name"])
            e.head = b["at"]
            e.tail = Vector(b["at"]) + Vector((0, 0, 0.05))
            e.parent = made[b["parent"]] if b["parent"] >= 0 else None
            made.append(e)
        bpy.ops.object.mode_set(mode="OBJECT")
        self.verts = [Vector(v) for v in d["verts"]]
        self.faces = d["faces"]
        self.groups = [{names[i]: w for i, w in v if w > 0.001} for v in d["weights"]]
        self.tree = self.furred = BVHTree.FromPolygons(self.verts, self.faces)
        self.moved = {n: Matrix() for n in names}
        me = bpy.data.meshes.new("Body")
        me.from_pydata([tuple(v) for v in self.verts], [], self.faces)
        body = bpy.data.objects.new("Body", me)
        bpy.context.scene.collection.objects.link(body)
        self.meshes = [body]

    def nearest(self, p):
        q, n, i, d = self.tree.find_nearest(p)
        return q, n, i, d

    def weights(self, p):
        """The skin's own weights at the nearest place on the animal."""
        q, _, i, _ = self.nearest(p)
        f = self.faces[i]
        near = [1.0 / (1e-4 + (self.verts[v] - q).length) for v in f]
        total = sum(near)
        out = {}
        for v, k in zip(f, near):
            for g, x in self.groups[v].items():
                out[g] = out.get(g, 0.0) + x * k / total
        out = dict(sorted(out.items(), key=lambda t: -t[1])[:4])
        s = sum(out.values()) or 1.0
        return {g: x / s for g, x in out.items()}

    def outside(self, p, gap):
        """p, moved out to at least `gap` off the skin."""
        q, n, _, d = self.nearest(p)
        side = (p - q).dot(n)
        if side < gap and d < 0.4:
            return q + n * gap
        return p


class Barrel:
    """The body as rings round a line along it: at(y, s, off) is the place `s` metres round from the top of the back
    (left +, right -) and `off` metres over the skin, on a smoothed skin."""

    N = 240

    def __init__(self, beast, y0, y1, axis, soft=3.0, dy=0.02, fur=False, reach=0.9):
        self.ys = np.arange(y0, y1 + dy, dy)
        self.axis = axis
        tree = beast.furred if fur else beast.tree
        ang = np.linspace(-math.pi, math.pi, self.N, endpoint=False)
        r = np.full((len(self.ys), self.N), np.nan)
        for i, y in enumerate(self.ys):
            c = Vector((axis[0], y, axis[1]))
            for j, a in enumerate(ang):
                d = Vector((math.sin(a), 0.0, math.cos(a)))
                # From outside in, past an arm of the leg: the first skin met going out from the middle.
                over = fur and math.cos(a) > -0.1  # its fur only counts on the back
                hit = None if over else beast.tree.ray_cast(c, d, 2.0)[0]
                far = (tree if over else beast.tree).ray_cast(c + d * reach, -d, reach)[0]
                p = far if hit is None or (far is not None and (far - c).length < (hit - c).length + 0.10) else hit
                if p is not None:
                    r[i, j] = (p - c).length
        for i in range(len(self.ys)):  # holes
            ok = ~np.isnan(r[i])
            if ok.any():
                r[i] = np.interp(np.arange(self.N), np.nonzero(ok)[0], r[i][ok], period=self.N)
        if fur:  # over the ends of the hair, not between them
            top = np.cos(ang) > 0.2
            for _ in range(2):
                wide = np.maximum(r, np.maximum(np.roll(r, 2, 1), np.roll(r, -2, 1)))
                wide = np.maximum(wide, np.maximum(np.vstack([r[:1], r[:-1]]), np.vstack([r[1:], r[-1:]])))
                r = np.where(top, wide, r)
        for _ in range(int(soft)):
            r = (np.roll(r, 1, 1) + 2 * r + np.roll(r, -1, 1)) / 4
            up = np.vstack([r[:1], r[:-1]])
            dn = np.vstack([r[1:], r[-1:]])
            r = (up + 2 * r + dn) / 4
        self.ang, self.r = ang, r

    def ring(self, y, off):
        t = np.clip((y - self.ys[0]) / (self.ys[1] - self.ys[0]), 0, len(self.ys) - 1.001)
        i = int(t)
        r = self.r[i] * (1 - t + i) + self.r[i + 1] * (t - i) + off
        x = self.axis[0] + r * np.sin(self.ang)
        z = self.axis[1] + r * np.cos(self.ang)
        mid = self.N // 2
        seg = np.hypot(np.diff(x), np.diff(z))
        s = np.concatenate([[0], np.cumsum(seg)])
        return s - s[mid], x, z

    def at(self, y, s, off=0.0):
        a, x, z = self.ring(y, off)
        return Vector((float(np.interp(s, a, x)), y, float(np.interp(s, a, z))))

    def half(self, y, z, side):
        """How far out the side of the body comes at that height."""
        _, x, h = self.ring(y, 0.0)
        out = [(q - self.axis[0]) * side for q, k in zip(x, h) if abs(k - z) < 0.04]
        return max(out + [0.0])

    def round_length(self, y, off=0.0):
        a, x, z = self.ring(y, off)
        return float(a[-1] - a[0] + math.hypot(x[0] - x[-1], z[0] - z[-1]))


# ---- Building ---------------------------------------------------------------------------------------------------------

class Build:
    """One mesh being made. Every vertex has metres along and across its piece (the scans' size), how far it is from the
    piece's edge, and its weights."""

    def __init__(self, beast, name):
        self.beast, self.name = beast, name
        self.v, self.f, self.mat, self.uv, self.edge, self.w, self.part = [], [], [], [], [], [], []
        self.pieces = 0

    def add(self, points, faces, uvs, mat, edge, weights):
        """`uvs`: per face corner; `edge`: metres per vertex; `weights`: a bone, 'skin', or a function of the point."""
        n = len(self.v)
        self.pieces += 1
        for i, p in enumerate(points):
            self.v.append(Vector(p))
            self.edge.append(edge[i] if edge is not None else 0.05)
            self.part.append(self.pieces)
            if weights == "skin":
                self.w.append(self.beast.weights(Vector(p)))
            elif callable(weights):
                self.w.append(weights(Vector(p), i))
            else:
                self.w.append({weights: 1.0})
        for f, u in zip(faces, uvs):
            self.f.append([n + i for i in f])
            self.uv.append(u)
            self.mat.append(mat)

    def sheet(self, grid, thick, mat, weights="skin", under=None, normals=None, round_edge=True, closed=False):
        """A piece of leather or cloth: `grid[i][j]` its outer face, `thick` metres through, its rim rolled a little."""
        g = np.array([[tuple(p) for p in row] for row in grid], float)
        nu, nv = g.shape[:2]
        if normals is None:
            du = np.gradient(g, axis=0)
            dv = np.gradient(g, axis=1)
            normals = np.cross(du, dv)
            normals /= np.maximum(1e-9, np.linalg.norm(normals, axis=2, keepdims=True))
        along = np.concatenate([np.zeros((1, nv)), np.cumsum(np.linalg.norm(np.diff(g, axis=0), axis=2), 0)])
        across = np.concatenate([np.zeros((nu, 1)), np.cumsum(np.linalg.norm(np.diff(g, axis=1), axis=2), 1)], 1)
        ends = np.minimum(along, along[-1:] - along) if not closed else np.full_like(along, 9.0)
        edge = np.minimum(ends, np.minimum(across, across[:, -1:] - across))
        if round_edge:
            drop = thick * 0.42 * np.clip(1 - edge / max(1e-4, thick * 1.3), 0, 1) ** 2
            top = g - normals * drop[..., None]
        else:
            top = g
        low = np.array([[tuple(p) for p in row] for row in under], float) if under is not None else g - normals * thick
        if round_edge and under is None:
            low = low + normals * (thick * 0.3 * np.clip(1 - edge / max(1e-4, thick * 1.3), 0, 1) ** 2)[..., None]
        pts = [Vector(p) for p in top.reshape(-1, 3)] + [Vector(p) for p in low.reshape(-1, 3)]
        n = nu * nv
        faces, uvs = [], []

        def uv(i, j):
            return (along[i, j], across[i, j])
        for i in range(nu - 1):
            for j in range(nv - 1):
                a, b, c, d = i * nv + j, (i + 1) * nv + j, (i + 1) * nv + j + 1, i * nv + j + 1
                q = [uv(i, j), uv(i + 1, j), uv(i + 1, j + 1), uv(i, j + 1)]
                faces.append([a, b, c, d])
                uvs.append(q)
                faces.append([n + d, n + c, n + b, n + a])
                uvs.append([q[3], q[2], q[1], q[0]])

        def rim(ij0, ij1, flip):
            a, b = ij0[0] * nv + ij0[1], ij1[0] * nv + ij1[1]
            q0, q1 = uv(*ij0), uv(*ij1)
            f = [a, b, n + b, n + a]
            u = [q0, q1, (q1[0] + thick, q1[1] + thick), (q0[0] + thick, q0[1] + thick)]
            faces.append(f[::-1] if flip else f)
            uvs.append(u[::-1] if flip else u)
        for i in range(nu - 1):
            rim((i, 0), (i + 1, 0), True)
            rim((i, nv - 1), (i + 1, nv - 1), False)
        if not closed:
            for j in range(nv - 1):
                rim((0, j), (0, j + 1), False)
                rim((nu - 1, j), (nu - 1, j + 1), True)
        low_edge = np.linalg.norm(g - low, axis=2) if under is not None else np.full((nu, nv), 0.03)
        e = list(edge.reshape(-1)) + list(np.maximum(0.004, low_edge).reshape(-1))
        self.add(pts, faces, uvs, mat, e, weights)
        return g, normals

    def strap(self, line, normals, width, thick, mat, weights="skin", closed=False, lift=0.0):
        """A strap along `line` lying flat on `normals`. Slightly domed, as a strap that has been used."""
        line = [Vector(p) for p in line]
        grid = []
        k = len(line)
        for i, p in enumerate(line):
            a = line[(i - 1) % k] if closed else line[max(0, i - 1)]
            b = line[(i + 1) % k] if closed else line[min(k - 1, i + 1)]
            t = (b - a).normalized()
            n = (normals[i] - t * normals[i].dot(t)).normalized()
            side = t.cross(n).normalized()
            row = []
            for j, s in enumerate((-1.0, -0.86, -0.4, 0.0, 0.4, 0.86, 1.0)):
                dome = thick * (0.25 * (1 - s * s) - (0.25 if abs(s) == 1 else 0))
                row.append(p + side * (s * width / 2) + n * (thick + lift + dome))
            grid.append(row)
        if closed:
            grid.append(grid[0])
        self.sheet(grid, thick, mat, weights, round_edge=False, closed=closed)

    def tube(self, line, radius, mat, weights="skin", sides=8, closed=False, caps=True):
        line = [Vector(p) for p in line]
        k = len(line)
        rad = radius if hasattr(radius, "__len__") else [radius] * k
        up = None
        pts, faces, uvs, edge = [], [], [], []
        run = 0.0
        runs = []
        for i, p in enumerate(line):
            a = line[(i - 1) % k] if closed else line[max(0, i - 1)]
            b = line[(i + 1) % k] if closed else line[min(k - 1, i + 1)]
            t = (b - a).normalized()
            if up is None:
                up = t.orthogonal().normalized()
            up = (up - t * up.dot(t)).normalized()
            side = t.cross(up)
            if i:
                run += (p - line[i - 1]).length
            runs.append(run)
            for j in range(sides):
                w = 2 * math.pi * j / sides
                pts.append(p + (up * math.cos(w) + side * math.sin(w)) * rad[i])
                edge.append(0.05)
        rings = k if closed else k - 1
        for i in range(rings):
            i2 = (i + 1) % k
            r0, r1 = runs[i], runs[i2] if i2 else runs[-1] + (line[0] - line[-1]).length
            for j in range(sides):
                j2 = (j + 1) % sides
                c0, c1 = 2 * math.pi * rad[i] * j / sides, 2 * math.pi * rad[i] * (j + 1) / sides
                faces.append([i * sides + j, i * sides + j2, i2 * sides + j2, i2 * sides + j])
                uvs.append([(r0, c0), (r0, c1), (r1, c1), (r1, c0)])
        if caps and not closed:
            faces.append([j for j in range(sides)][::-1])
            uvs.append([(rad[0] * math.cos(-j), rad[0] * math.sin(-j)) for j in range(sides)])
            e = (k - 1) * sides
            faces.append([e + j for j in range(sides)])
            uvs.append([(rad[-1] * math.cos(j), rad[-1] * math.sin(j)) for j in range(sides)])
        self.add(pts, faces, uvs, mat, edge, weights)

    def ring(self, at, normal, radius, wire, mat, weights, stretch=1.0, along=None, steps=16):
        """A metal ring (or, stretched along `along`, a buckle's frame) lying on `normal`."""
        n = normal.normalized()
        a = (along - n * along.dot(n)).normalized() if along is not None else n.orthogonal().normalized()
        b = n.cross(a)
        line = []
        for i in range(steps):
            w = 2 * math.pi * i / steps
            x, y = math.cos(w), math.sin(w)
            if stretch != 1.0:  # a frame with square corners
                k = 1.0 / max(abs(x), abs(y)) ** 0.75
                x, y = x * k, y * k
            line.append(at + a * (x * radius * stretch) + b * (y * radius))
        self.tube(line, wire, mat, weights, sides=6, closed=True)

    def buckle(self, at, normal, along, width, mat, weights):
        at = at + normal.normalized() * 0.006
        self.ring(at, normal, width * 0.62, 0.0022, mat, weights, stretch=0.85, along=along)
        t = (along - normal * along.dot(normal)).normalized()
        self.tube([at - t * width * 0.5, at + normal * 0.004, at + t * width * 0.55], 0.0018, mat, weights, sides=5)

    def stud(self, at, normal, radius, mat, weights):
        n = normal.normalized()
        self.tube([at - n * 0.001, at + n * radius * 0.35, at + n * radius * 0.6, at + n * radius * 0.7],
                  [radius, radius * 0.95, radius * 0.6, radius * 0.1], mat, weights, sides=8)

    def object(self, materials):
        me = bpy.data.meshes.new(self.name)
        me.from_pydata([tuple(p) for p in self.v], [], self.f)
        ob = bpy.data.objects.new(self.name, me)
        bpy.context.scene.collection.objects.link(ob)
        names = sorted(set(self.mat))
        for m in names:
            me.materials.append(materials[m])
        scan = me.uv_layers.new(name="Scan")
        edge = me.attributes.new("edge", "FLOAT", "POINT")
        edge.data.foreach_set("value", np.array(self.edge, "f"))
        part = me.attributes.new("part", "FLOAT", "POINT")
        part.data.foreach_set("value", np.array(self.part, "f"))
        for i, p in enumerate(me.polygons):
            p.material_index = names.index(self.mat[i])
            p.use_smooth = True
            for k, li in enumerate(p.loop_indices):
                scan.data[li].uv = self.uv[i][k]
        me.validate()
        bm = bmesh.new()  # cut edges stay crisp
        bm.from_mesh(me)
        for ed in bm.edges:
            ed.smooth = len(ed.link_faces) == 2 and ed.calc_face_angle(0.0) < math.radians(48)
        bm.to_mesh(me)
        bm.free()
        for bone in self.beast.arm.data.bones:
            ob.vertex_groups.new(name=bone.name)
        for i, w in enumerate(self.w):
            for g, x in w.items():
                ob.vertex_groups[g].add([i], x, "REPLACE")
        return ob


def smooth_line(points, step):
    """A Catmull-Rom curve through `points`, a point every `step` metres."""
    p = [Vector(q) for q in points]
    p = [p[0] * 2 - p[1]] + p + [p[-1] * 2 - p[-2]]
    out = []
    for i in range(1, len(p) - 2):
        n = max(1, int((p[i + 1] - p[i]).length / step))
        for k in range(n):
            t = k / n
            out.append(0.5 * ((2 * p[i]) + (p[i + 1] - p[i - 1]) * t + (2 * p[i - 1] - 5 * p[i] + 4 * p[i + 1] - p[i + 2]) * t * t +
                              (3 * p[i] - p[i - 1] - 3 * p[i + 1] + p[i + 2]) * t ** 3))
    out.append(p[-2])
    return out


def lay(beast, points, step=0.012, gap=0.002, passes=6, closed=False):
    """A line pulled tight over the skin near `points`: its places and the skin's normals there."""
    line = smooth_line(list(points) + ([points[0]] if closed else []), step)
    if closed:
        line = line[:-1]
    for turn in range(passes):
        # Down onto the skin first; then it may bridge a hollow, as a tight strap does.
        flat = []
        for p in line:
            q, n, _, d = beast.nearest(p)
            flat.append(q + n * gap if (p - q).dot(n) < gap or d < (0.25 if turn < 2 else 0.012) else p)
        line = flat
        k = len(line)
        soft = []
        for i, p in enumerate(line):
            if not closed and i in (0, k - 1):
                soft.append(p)
                continue
            soft.append((line[(i - 1) % k] + p * 2 + line[(i + 1) % k]) / 4)
        line = soft
    line = [beast.outside(p, gap) for p in line]
    normals = [beast.nearest(p)[1].copy() for p in line]
    for _ in range(4):
        k = len(normals)
        normals = [((normals[(i - 1) % k] if closed or i else normals[i]) + normals[i] * 2 + (normals[(i + 1) % k] if closed or i < k - 1 else normals[i])).normalized() for i in range(k)]
    return line, normals


def bump(x, at, wide):
    return math.exp(-((x - at) / wide) ** 2)


def ease(a, b, x):
    t = min(1.0, max(0.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


# ---- A stock saddle -----------------------------------------------------------------------------------------------------

def stock_saddle(beast, t, body, reins):
    """A working saddle as ranch hands use: a woven blanket over a felt pad, skirts, a deep seat between horn and cantle,
    fenders with wooden stirrups, a cinch, saddlebags and a bedroll."""
    b = Build(beast, "Tack")
    back = t["back"]          # the bone it sits on
    y0 = t["seatY"]           # the lowest spot of the seat
    c = body
    x0 = t["axis"][0]

    def trunk(p, i):
        """The skin's weights without the neck's: a blanket stays on the back when the head goes down."""
        w = {g: x for g, x in beast.weights(p).items() if not any(k in g.lower() for k in ("neck", "head"))}
        k = sum(w.values())
        return {g: x / k for g, x in w.items()} if k > 0.05 else {back: 1.0}
    # The pad and the blanket, hanging a little uneven.
    for name, front, rear, drop, off, thick, amp in (("felt", y0 - 0.345, y0 + 0.45, 0.50, 0.015, 0.014, 0.0), ("blanket", y0 - 0.375, y0 + 0.48, 0.585, 0.023, 0.006, 0.005)):
        grid = []
        for i in range(47):
            u = i / 46
            y = front + (rear - front) * u
            row = []
            for j in range(61):
                s = -1 + 2 * j / 60
                corner = 0.03 * max(0.0, abs(s) - 0.8) / 0.2 * (1 if u > 0.5 else -1) * abs(2 * u - 1)
                hang = max(0.0, abs(s) - 0.62)
                fold = amp * hang * 4 * (1 + math.sin(u * 31 + s * 3)) + amp * 0.4 * (1 + math.sin(u * 13 + s * 7))
                p = c.at(y - corner, s * (drop + 0.012 * math.sin(u * 5 + s)), off + fold)
                row.append(p)
            grid.append(row[::-1])
        b.sheet(grid, thick, name, trunk)
    base = 0.032
    # Skirts: rounded leather under the seat, both sides.
    for side in (1, -1):
        grid = []
        for i in range(33):
            u = -1 + 2 * i / 32
            row = []
            for j in range(15):
                w = j / 14
                round_ = (1 - max(0.0, abs(u) - 0.66) / 0.34 * 0.42 * w ** 2)
                y = y0 + 0.045 + 0.335 * u * round_ - 0.02 * w
                s = 0.05 + (0.30 - 0.055 * bump(u, 0.05, 0.25)) * w * (1 - 0.10 * max(0.0, abs(u) - 0.6))
                row.append(c.at(y, side * s, base + 0.012))
            grid.append(row if side < 0 else row[::-1])
        b.sheet(grid, 0.007, "saddle", back)
    # The seat: from the swell in front, down into the seat, up to the cantle.
    def height(v):
        return (0.052 + 0.082 * bump(v, 0.055, 0.075) + 0.112 * ease(0.70, 0.955, v) + 0.006 * bump(v, 0.3, 0.12))

    def half(v):
        return (0.205 - 0.055 * bump(v, 0.24, 0.10) + 0.020 * bump(v, 0.72, 0.14) - 0.012 * ease(0.9, 1.0, v))
    f, r = y0 - 0.235, y0 + 0.265
    seat = []
    for i in range(45):
        v = i / 44
        row = []
        for j in range(37):
            s = -1 + 2 * j / 36
            crown = (1 - abs(s) ** 2.6) ** (0.72 - 0.30 * ease(0.8, 1.0, v))
            y = f + (r - f) * v - 0.050 * ease(0.75, 1.0, v) * s * s + 0.020 * (1 - ease(0.0, 0.12, v)) * s * s * 2
            lift = base + 0.018 + height(v) * crown
            row.append(c.at(y, s * half(v), lift))
        seat.append(row[::-1])
    low = [[c.at((f + (r - f) * i / 44) - 0.050 * ease(0.75, 1.0, i / 44) * (-1 + 2 * j / 36) ** 2 + 0.020 * (1 - ease(0.0, 0.12, i / 44)) * (-1 + 2 * j / 36) ** 2 * 2,
                 (-1 + 2 * j / 36) * half(i / 44), base + 0.012) for j in range(37)][::-1] for i in range(45)]
    b.sheet(seat, 0.01, "saddle", back, under=low, round_edge=False)
    # A softer seat of lighter leather let into it, and the cantle's rolled binding.
    inlay = []
    for i in range(25):
        v = 0.24 + 0.66 * i / 24
        row = []
        for j in range(19):
            s = (-1 + 2 * j / 18) * (0.70 * math.sin(math.pi * (0.10 + 0.80 * i / 24)) ** 0.45)
            crown = (1 - abs(s) ** 2.6) ** (0.72 - 0.30 * ease(0.8, 1.0, v))
            y = f + (r - f) * v - 0.050 * ease(0.75, 1.0, v) * s * s
            row.append(c.at(y, s * half(v), base + 0.018 + height(v) * crown + 0.0055))
        inlay.append(row[::-1])
    b.sheet(inlay, 0.007, "seat", back)
    b.tube([seat[-1][j] + Vector((0, 0.002, 0.002)) for j in range(1, 36)], [0.0095 * (0.55 + 0.45 * math.sin(math.pi * j / 36)) for j in range(1, 36)], "dark", back, sides=8)
    b.tube([seat[0][j] + Vector((0, -0.001, 0.0)) for j in range(1, 36)], 0.0062, "dark", back, sides=6)
    # The horn, wrapped with rope where the lariat is dallied.
    foot = c.at(f + 0.035, 0.0, base + 0.115)
    lean = Vector((0, -0.30, 1.0)).normalized()
    b.tube([foot + lean * k for k in (0.0, 0.02, 0.045, 0.068, 0.076, 0.082, 0.088, 0.092)], [0.030, 0.021, 0.0175, 0.0185, 0.034, 0.0375, 0.034, 0.012], "dark", back, sides=18)
    coil = [foot + lean * (0.024 + 0.030 * k / 60) + (Vector((1, 0, 0)) * math.cos(k * 0.62) + lean.cross(Vector((1, 0, 0))) * math.sin(k * 0.62)) * 0.0215 for k in range(61)]
    b.tube(coil, 0.0034, "rope", back, sides=6)
    # Seat jockeys: the leather flap each side that covers the stirrup leather's top.
    for side in (1, -1):
        grid = []
        for i in range(19):
            u = -1 + 2 * i / 18
            row = []
            for j in range(9):
                w = j / 8
                y = y0 - 0.01 + 0.125 * u * (1 - 0.35 * w ** 2 * abs(u)) - 0.015 * w
                row.append(c.at(y, side * (0.135 + 0.105 * w * (1 - 0.35 * u * u)), base + 0.034 - 0.006 * w))
            grid.append(row if side < 0 else row[::-1])
        b.sheet(grid, 0.006, "saddle", back)
    # Fenders, stirrup leathers and stirrups. The foot goes in from behind: the stirrup's opening faces along the horse.
    tread = Vector(t["tread"])
    for side in (1, -1):
        top = c.at(y0 - 0.005, side * 0.19, base + 0.026)
        bend = c.at(y0 - 0.010, side * 0.36, base + 0.020)
        out = Vector((x0 + side * tread.x, tread.y, tread.z))
        hang = out + Vector((0, 0.0, 0.185))
        bend.x = x0 + side * max(abs(bend.x - x0), abs(hang.x - x0) - 0.012)
        line = smooth_line([top, bend, (bend + hang) / 2 + Vector((side * 0.006, 0, 0)), hang], 0.02)
        grid = []
        total = len(line) - 1
        for i, p in enumerate(line):
            u = i / total
            wide = 0.050 + 0.052 * bump(u, 0.42, 0.24) + 0.012 * (1 - u) - 0.026 * ease(0.72, 1.0, u)
            grid.append([p + Vector((side * 0.004 * (1 - q * q), q * wide, 0)) for q in np.linspace(-1, 1, 11)][:: side])
        b.sheet(grid, 0.006, "saddle", back)
        strap = [p + Vector((side * 0.003, 0, 0)) for p in line[int(total * 0.62):]] + [hang + Vector((side * 0.001, 0, -0.035))]
        b.strap(strap, [Vector((side, 0, 0))] * len(strap), 0.046, 0.005, "strap", back)
        mid = strap[len(strap) // 2]
        b.buckle(mid + Vector((side * 0.010, 0, 0)), Vector((side, 0, 0)), Vector((0, 0, 1)), 0.05, "brass", back)
        # A bent-wood stirrup, bound with iron, leather on the tread.
        loop = []
        for i in range(25):
            w = math.pi * (i / 24)
            loop.append(out + Vector((math.cos(w) * 0.066 * (1 - 0.18 * math.sin(w) ** 3), 0, 0.012 + 0.135 * math.sin(w) ** 0.72)))
        grid = []
        for i, p in enumerate(loop):
            w = 0.026 + 0.016 * (1 - math.sin(math.pi * i / 24)) ** 1.5
            grid.append([p + Vector((0, q * w, 0)) for q in np.linspace(-1, 1, 7)][::-1])
        b.sheet(grid, 0.011, "wood", back)
        grid = [[out + Vector((x, q, 0.012 + 0.003 * (1 - (q / 0.042) ** 2))) for q in np.linspace(-0.042, 0.042, 7)] for x in np.linspace(-0.068, 0.068, 9)]
        b.sheet(grid, 0.014, "wood", back)
        b.sheet([[p + Vector((0, 0, 0.004)) for p in row[1:-1]] for row in grid[1:-1]], 0.0035, "dark", back)
        for i in (1, 23):
            p, q = loop[i], loop[i + (1 if i == 1 else -1)]
            for y in (-0.018, 0.018):
                b.stud(p + Vector(((p.x - out.x) * 0.02, y, 0.012)), Vector((p.x - out.x, 0, 0.0)), 0.0055, "steel", back)
        b.tube([hang + Vector((-0.024, 0, -0.036)), hang + Vector((0.024, 0, -0.036))], 0.007, "steel", back, sides=8)
    # Rigging: a ring each side, the latigo down to the cinch, the cinch round the belly.
    gy = t["girthY"]
    whole = c.round_length(gy)
    low = 0.40 * whole / 2 * 1.02
    for side in (1, -1):
        ring_at = c.at(gy + 0.05, side * 0.27, base + 0.022)
        n = (ring_at - c.at(gy + 0.05, side * 0.27, 0)).normalized()
        b.ring(ring_at, n, 0.034, 0.0045, "steel", back)
        b.stud(c.at(gy + 0.085, side * 0.215, base + 0.022), n, 0.016, "brass", back)
        for k, dy in enumerate((-0.010, 0.012)):
            line, normals = [], []
            for i in range(25):
                u = i / 24
                s = 0.285 + (whole / 2 - low - 0.285) * u
                y = gy + 0.05 * (1 - ease(0, 0.8, u)) + dy
                p = c.at(y, side * s, 0.030 - 0.022 * ease(0.35, 0.8, u) + 0.004 * k)
                line.append(p)
                normals.append((p - c.at(y, side * s, -0.05)).normalized())
            blend = lambda p, i, z0=ring_at.z: mix({back: 1.0}, beast.weights(p), ease(z0 - 0.05, z0 - 0.30, p.z))
            b.strap(line, normals, 0.040, 0.0045, "strap", blend)
        p = c.at(gy, side * (whole / 2 - low), 0.012)
        b.ring(p, (p - c.at(gy, side * (whole / 2 - low), -0.05)).normalized(), 0.036, 0.0045, "steel", "skin")
    grid = []
    for i in range(49):
        s = (whole / 2 - low) * 1 + 2 * low * i / 48
        s = s if s <= whole / 2 else s - whole
        w = 0.030 + 0.030 * math.sin(math.pi * i / 48) ** 0.7
        row = []
        for q in np.linspace(-1, 1, 9):
            row.append(c.at(gy + q * w, s, 0.013))
        grid.append(row)
    b.sheet(grid, 0.011, "cinch", "skin")
    # The back cinch: one plain strap, not tight.
    ry = t["flankY"]
    whole2 = c.round_length(ry)
    line, normals = [], []
    for i in range(80):
        s = 0.24 + (whole2 - 0.48) * i / 79
        s2 = s if s <= whole2 / 2 else s - whole2
        under = math.sin(math.pi * i / 79)
        p = c.at(ry - 0.03 * under, s2, 0.034 - 0.022 * ease(0.1, 0.5, under) + 0.020 * bump(i / 79, 0.5, 0.18))
        line.append(p)
        normals.append((p - c.at(ry - 0.03 * under, s2, -0.05)).normalized())
    b.strap(line, normals, 0.042, 0.005, "strap", lambda p, i: mix({back: 1.0}, beast.weights(p), ease(*t.get("bellyZ", [1.28, 1.05]), p.z)))
    for i in (9, 70):
        b.buckle(line[i] + normals[i] * 0.006, normals[i], line[i + 1] - line[i - 1], 0.05, "brass", "skin")
    # Breast collar.
    ch = t["chest"]
    pts = [c.at(gy + 0.03, 0.285, base + 0.018)] + [Vector((x0 + p[0], p[1], p[2])) for p in ch] + [Vector((x0 - p[0], p[1], p[2])) for p in ch[::-1]] + [c.at(gy + 0.03, -0.285, base + 0.018)]
    line, normals = lay(beast, pts, 0.015, 0.006)
    line = [p + n * 0.036 * ease(y0 - 0.47, y0 - 0.36, p.y) for p, n in zip(line, normals)]  # over the blanket
    b.strap(line, normals, 0.044, 0.006, "saddle", "skin")
    mid = len(line) // 2
    b.ring(line[mid] + normals[mid] * 0.012, normals[mid], 0.026, 0.004, "steel", "skin")
    down = [Vector((x0, line[mid].y + 0.0, line[mid].z)), Vector((x0, t["brisket"][0], t["brisket"][1])), c.at(gy - 0.03, whole / 2 - 0.001, 0.02)]
    l2, n2 = lay(beast, down, 0.015, 0.006)
    b.strap(l2, n2, 0.030, 0.0045, "strap", "skin")
    for i in (6, len(line) - 7):
        b.buckle(line[i] + normals[i] * 0.007, normals[i], line[i + 1] - line[i - 1], 0.048, "brass", "skin")
    # Saddlebags over the skirts behind the seat, and a bedroll across the back.
    by = y0 + 0.385
    for side in (1, -1):
        for name, s0, s1, wide, deep, off in (("bag", 0.17, 0.42, 0.118, 0.066, base + 0.014),):
            grid = []
            for i in range(17):
                u = -1 + 2 * i / 16
                row = []
                for j in range(17):
                    w = -1 + 2 * j / 16
                    k = (1 - abs(u) ** 3.4) ** 0.42 * (1 - abs(w) ** 3.4) ** 0.42
                    row.append(c.at(by + 0.012 + u * wide * (1 + 0.06 * w), side * ((s0 + s1) / 2 + w * (s1 - s0) / 2), off + 0.004 + deep * k))
                grid.append(row if side < 0 else row[::-1])
            under = [[c.at(by + 0.012 + (-1 + 2 * i / 16) * wide, side * ((s0 + s1) / 2 + (-1 + 2 * j / 16) * (s1 - s0) / 2), off) for j in range(17)] for i in range(17)]
            under = [r_ if side < 0 else r_[::-1] for r_ in under]
            b.sheet(grid, 0.006, "dark", back, under=under, round_edge=False)
            flap = []
            for i in range(17):
                u = -1 + 2 * i / 16
                row = []
                for j in range(13):
                    w = j / 12
                    s = 0.09 + (s0 + 0.60 * (s1 - s0) - 0.09 - 0.035 * abs(u) ** 2.5) * w
                    ww = -1 + 2 * (s - s0) / (s1 - s0)
                    k = (1 - abs(u) ** 3.4) ** 0.42 * (1 - min(1.0, abs(min(0.0, ww))) ** 3.4) ** 0.42 if s > s0 else 0.0
                    row.append(c.at(by + 0.012 + u * (wide + 0.004), side * s, off + 0.012 + deep * k))
                flap.append(row if side < 0 else row[::-1])
            b.sheet(flap, 0.006, "saddle", back)
            for u in (-0.45, 0.45):
                line, normals = [], []
                for i in range(15):
                    s = s0 + 0.05 + (s1 - s0 - 0.035) * i / 14
                    ww = min(0.999, max(-0.999, -1 + 2 * (s - s0) / (s1 - s0)))
                    k = (1 - abs(u) ** 3.4) ** 0.42 * (1 - abs(ww) ** 3.4) ** 0.42
                    on = 0.017 if ww < 0.2 else 0.008
                    p = c.at(by + 0.012 + u * wide, side * s, off + on + deep * k)
                    line.append(p)
                    normals.append((p - c.at(by + 0.012 + u * wide, side * (s0 + s1) / 2, -0.10)).normalized())
                b.strap(line, normals, 0.022, 0.004, "strap", back)
                b.buckle(line[7] + normals[7] * 0.004, normals[7], line[8] - line[6], 0.026, "brass", back)
    roll_y = y0 + 0.365
    line, rad = [], []
    for i in range(41):
        u = -1 + 2 * i / 40
        p = c.at(roll_y, u * 0.33, base + 0.018 + 0.072 + 0.004 * math.sin(i * 1.7))
        line.append(p)
        rad.append(0.068 * (1 - 0.10 * bump(u, 0.52, 0.05) - 0.10 * bump(u, -0.52, 0.05)) + 0.002 * math.sin(i * 2.3))
    b.tube(line, rad, "canvas", back, sides=22)
    for k, end in ((0, -1), (40, 1)):  # the roll's spiral on its ends
        axis = (line[k] - line[k - end]).normalized()
        a = axis.orthogonal().normalized()
        e = axis.cross(a)
        spiral = [line[k] + axis * 0.002 + (a * math.cos(w) + e * math.sin(w)) * (0.008 + 0.052 * w / 22) for w in np.linspace(0, 22, 90)]
        b.tube(spiral, 0.0045, "canvas", back, sides=5)
    for u in (-0.52, 0.52):
        i = int((u + 1) * 20)
        axis = (line[i + 1] - line[i - 1]).normalized()
        a = axis.orthogonal().normalized()
        e = axis.cross(a)
        loop = [line[i] + (a * math.cos(w) + e * math.sin(w)) * (rad[i] + 0.001) for w in np.linspace(0, 2 * math.pi, 28, endpoint=False)]
        b.strap(loop, [(p - line[i]).normalized() for p in loop], 0.024, 0.004, "strap", back, closed=True)
        up = max(loop, key=lambda p: p.z - p.y * 0.4)
        b.buckle(up + (up - line[i]).normalized() * 0.006, up - line[i], axis.cross(up - line[i]), 0.028, "brass", back)
    # A lariat on the off side of the swell.
    coil_at = c.at(f + 0.03, -0.17, base + 0.075)
    n = (coil_at - c.at(f + 0.03, -0.17, -0.08)).normalized()
    a = Vector((0, 1, 0))
    e = n.cross(a).normalized()
    line = []
    for k in range(5 * 30):
        w = 2 * math.pi * k / 30
        turn = k // 30
        rr = 0.118 + 0.006 * math.sin(turn * 2.1) + 0.004 * math.sin(3 * w + turn)
        line.append(coil_at - e * 0.095 * (1 if (n.cross(a)).z > 0 else -1) + (a * math.cos(w) * rr * 0.92 + e * math.sin(w) * rr) + n * (0.009 * ((turn * 2) % 5) * 0.5 + 0.006 * math.sin(w * 2 + turn)))
    b.tube([c_out(beast, p, 0.05) for p in line], 0.0052, "rope", back, sides=7)
    return b


def c_out(beast, p, gap):
    return beast.outside(p, gap)


def mix(a, b, t):
    out = {k: v * (1 - t) for k, v in a.items()}
    for k, v in b.items():
        out[k] = out.get(k, 0.0) + v * t
    return {k: v for k, v in out.items() if v > 1e-4}


# ---- For the big ones: a rug, a girthed frame or pad, foot loops ----------------------------------------------------------

def trunk_weights(beast, back):
    keep = getattr(beast, "trunk", None)  # the bones down its middle, where it was measured

    def f(p, i=0):
        w = {g: x for g, x in beast.weights(p).items()
             if (g in keep if keep else not any(k in g.lower() for k in ("neck", "head", "leg", "sholder", "foot", "arm", "thigh")))}
        k = sum(w.values())
        return {g: x / k for g, x in w.items()} if k > 0.05 else {back: 1.0}
    return f


def drape(b, c, y0, y1, drop, off, thick, mat, weights, amp=0.006, nu=51, nv=71, skew=0.03):
    """Cloth laid over the back, hanging `drop` metres each side, a little uneven."""
    grid = []
    for i in range(nu):
        u = i / (nu - 1)
        row = []
        for j in range(nv):
            s = -1 + 2 * j / (nv - 1)
            hang = max(0.0, abs(s) - 0.5)
            fold = amp * hang * 4 * (1 + math.sin(u * 29 + s * 3)) + amp * 0.4 * (1 + math.sin(u * 13 + s * 7))
            y = y0 + (y1 - y0) * u + skew * hang * math.sin(s * 4 + 1)
            row.append(c.at(y, s * (drop + 0.018 * math.sin(u * 5 + s)), off + fold))
        grid.append(row[::-1])
    b.sheet(grid, thick, mat, weights)


def fringe(b, c, y0, y1, side, s, off, long, weights, step=0.022):
    """A row of knotted woollen tassels along a rug's hem."""
    n = int((y1 - y0) / step)
    for k in range(n):
        y = y0 + (y1 - y0) * (k + 0.5) / n
        top = c.at(y, side * s, off)
        sway = 0.006 * math.sin(k * 2.7)
        line = [top + Vector((0, 0, 0.004)), top + Vector((side * 0.002, sway * 0.4, -long * 0.35)), top + Vector((side * 0.001, sway, -long * (0.9 + 0.12 * math.sin(k * 5.1))))]
        b.tube(line, [0.0035, 0.0055, 0.0028], "tassel", weights, sides=5)


def girth(b, c, y, wide, thick, mat, weights, off=0.012, dip=0.0, start=0.0):
    """A strap or band right round the body at `y` (from `start` metres off the top each side)."""
    whole = c.round_length(y)
    line, normals = [], []
    n = max(40, int(whole / 0.025))
    span = whole - 2 * start
    for i in range(n):
        s = start + span * i / (n if start == 0 else n - 1)
        s = s if s <= whole / 2 else s - whole
        under = math.sin(math.pi * i / n)
        o = off(abs(s)) if callable(off) else off
        p = c.at(y + dip * under, s, o)
        line.append(p)
        normals.append((p - c.at(y + dip * under, s, o - 0.06)).normalized())
    b.strap(line, normals, wide, thick, mat, weights, closed=start == 0)
    return line, normals


def foot_loop(b, c, y, s0, tread, side, x0, weights, mat="strap", wood=True, over=None):
    """A stirrup on a long strap from the saddle's side (lying on all that is `over` the skin, where that is given)."""
    top = c.at(y, side * s0, 0.055)
    out = Vector((x0 + side * tread[0], tread[1], tread[2]))
    hang = out + Vector((0, 0, 0.19))
    pts = [top]
    for k in range(1, 8):
        z = top.z + (hang.z - top.z) * k / 8
        far = top.lerp(hang, k / 8)  # down the side of the body, clear of the rug, then straight
        pts.append(Vector((x0 + side * max(c.half(far.y, z, side) + 0.052, abs(far.x - x0)), far.y, z)))
    if over:
        pts = [c.at(y, side * q, over(q) + 0.014) for q in np.arange(s0, 2.0, 0.05)]
        pts = [p for p in pts if abs(p.x - x0) < abs(hang.x - x0) - 0.02 and p.z > hang.z + 0.02]
    pts.append(hang)
    line = smooth_line(pts, 0.02)
    n = [Vector((side, 0, 0.15)).normalized()] * len(line)
    if over:
        n = [((p - c.at(y, side * min(1.9, s0 + 0.02 * i), -0.4)).normalized()) for i, p in enumerate(line)]
    b.strap(line, n, 0.042, 0.005, mat, weights)
    b.buckle(line[len(line) // 2] + Vector((side * 0.012, 0, 0)), n[0], Vector((0, 0, 1)), 0.044, "brass", weights)
    loop = [out + Vector((math.cos(w) * 0.068, 0, 0.012 + 0.150 * math.sin(w) ** 0.75)) for w in np.linspace(0, math.pi, 25)]
    grid = [[p + Vector((0, q * (0.022 + 0.014 * (1 - math.sin(math.pi * i / 24)) ** 1.5), 0)) for q in np.linspace(-1, 1, 5)][::-1] for i, p in enumerate(loop)]
    b.sheet(grid, 0.009, "wood" if wood else "steel", weights)
    b.sheet([[out + Vector((x, q, 0.012)) for q in np.linspace(-0.04, 0.04, 7)] for x in np.linspace(-0.07, 0.07, 9)], 0.012, "wood" if wood else "steel", weights)


def bag(b, c, by, side, s0, s1, wide, back, off=0.052, fat=0.095, up=0.18):
    """A full woven bag on the animal's side, hung on two straps, tassels along its foot."""
    grid, under = [], []
    for i in range(21):
        u = -1 + 2 * i / 20
        row, low = [], []
        for j in range(21):
            w = -1 + 2 * j / 20
            k = (1 - abs(u) ** 4) ** 0.45 * (1 - abs(w) ** 3) ** 0.45 * (0.72 + 0.28 * w)
            s = side * ((s0 + s1) / 2 + w * (s1 - s0) / 2)
            row.append(c.at(by + u * wide * (1 + 0.05 * w), s, off + fat * k + 0.004 * math.sin(u * 9 + w * 5)))
            low.append(c.at(by + u * wide * (1 + 0.05 * w), s, off - 0.008))
        grid.append(row if side < 0 else row[::-1])
        under.append(low if side < 0 else low[::-1])
    b.sheet(grid, 0.006, "rug2", back, under=under, round_edge=False)
    fringe(b, c, by - wide * 0.9, by + wide * 0.9, side, s1 - 0.01, off + 0.014, 0.11, back, step=0.030)
    for u in (-0.55, 0.55):
        line = [c.at(by + u * wide, side * q, off + 0.048 + fat * 0.58 * bump(q, s0 + 0.16, 0.14)) for q in np.linspace(s0 - up, s0 + 0.20, 14)]
        b.strap(line, [(p - c.at(by + u * wide, side * s0, -0.05)).normalized() for p in line], 0.026, 0.004, "strap", back)


def measure(beast):
    """Where an animal's legs, back and tail are, for one nobody has measured by hand: (front legs y, hind legs y, middle
    of the body z, top of the back z, root of the tail)."""
    v = np.array([tuple(p) for p in beast.verts])
    feet = v[v[:, 2] < 0.12 * v[:, 2].max()]
    feet = feet[np.abs(feet[:, 0]) > 0.1]  # not the trunk
    cut = (feet[:, 1].min() + feet[:, 1].max()) / 2
    fore, hind = float(feet[feet[:, 1] < cut, 1].mean()), float(feet[feet[:, 1] >= cut, 1].mean())
    mid = (fore + hind) / 2
    top = beast.tree.ray_cast(Vector((0, mid, 9)), Vector((0, 0, -1)))[0].z
    low = beast.tree.ray_cast(Vector((0, mid, 0)), Vector((0, 0, 1)))[0].z
    tail = None
    for z in np.arange(top, low, -0.02):  # the first height at which something sticks out behind, down the middle
        hits = [beast.tree.ray_cast(Vector((x, 9, z)), Vector((0, -1, 0)))[0] for x in (0.0, 0.16, -0.16)]
        if all(hits) and hits[0].y - max(hits[1].y, hits[2].y) > 0.05 and min(hits[1].y, hits[2].y) > hind + 0.12 * (hind - fore):
            tail = hits[0]
            break
    bones = {q.name: beast.arm.matrix_world @ q.head_local for q in beast.arm.data.bones}
    span = hind - fore
    beast.trunk = {n for n, p in bones.items() if abs(p.x) < 0.08 and p.z > low and fore - 0.25 * span < p.y < hind + 0.15 * span}
    return fore, hind, (top + low) / 2, top, tail


def pad_saddle(beast, t, body, reins):
    """An elephant's: a rug, a thick stuffed pad roped on, a saddle on it with a grab bar, foot loops, a rope ladder up its
    left side, bags, and a rope to the root of the tail. Placed by the animal's own measures."""
    if "measure" in t:  # one that walks on two legs: where its shoulders and hips are, and the bones down its back
        fore, hind, mid, top = (t["measure"][k] for k in ("fore", "hind", "mid", "top"))
        tail = None
        beast.trunk = set(t["measure"]["trunk"])
    else:
        fore, hind, mid, top, tail = measure(beast)
    span = hind - fore
    c = Barrel(beast, fore - 0.4 * span, hind + 0.35 * span, (0.0, mid), t.get("soft", 9), reach=1.7)
    b = Build(beast, "Tack")
    y0, y1 = (fore + k * span for k in t.get("rug", (0.10, 0.82)))
    ground = t.get("ladder", 0.95 * top / 2.9)  # how low the ladder hangs
    seat_y = fore + t["seatAt"] * span
    at_seat = beast.weights(c.at(seat_y, 0.0))
    back = max({g: x for g, x in at_seat.items() if g in beast.trunk} or at_seat, key=at_seat.get)
    trunk = trunk_weights(beast, back)
    drop, half = t["drop"], t["pad"]
    print("TACK measures fore %.2f hind %.2f middle %.2f top %.2f tail %s back %s trunk %s" % (fore, hind, mid, top, tail and [round(q, 2) for q in tail], back, sorted(beast.trunk)))
    drape(b, c, y0 - 0.02, y1 + 0.04, drop - 0.10, 0.016, 0.012, "felt", trunk, amp=0.0)
    drape(b, c, y0 - 0.07, y1 + 0.09, drop, 0.030, 0.008, "rug", trunk, amp=0.012, nu=61, nv=91, skew=0.04)
    for side in (1, -1):
        fringe(b, c, y0 - 0.06, y1 + 0.08, side, drop - 0.005, 0.040, 0.10, trunk, step=0.028)
    # The pad: two layers of stuffed canvas, quilted with rope.
    thick = 0.085
    for off, wide, long, tall in ((0.040, half, 1.0, thick), (0.040 + thick * 0.9, half * 0.62, 0.90, 0.060)):
        ya, yb = (y0 + y1) / 2 - (y1 - y0) / 2 * long + 0.05, (y0 + y1) / 2 + (y1 - y0) / 2 * long - 0.05
        grid, under = [], []
        for i in range(57):
            u = -1 + 2 * i / 56
            row, low = [], []
            for j in range(57):
                s = -1 + 2 * j / 56
                k = (1 - abs(u) ** 8) ** 0.5 * (1 - abs(s) ** 8) ** 0.5
                quilt = 0.016 * (abs(math.cos(u * math.pi * 3)) ** 0.6 * abs(math.cos(s * math.pi * 2.5)) ** 0.6 - 0.6)
                y = (ya + yb) / 2 + u * (yb - ya) / 2
                row.append(c.at(y, s * wide, off + tall * k + quilt * k))
                low.append(c.at(y, s * wide, off - 0.004))
            grid.append(row[::-1])
            under.append(low[::-1])
        b.sheet(grid, 0.01, "canvas", trunk, under=under, round_edge=False)
    deck = 0.040 + thick * 0.9 + 0.060

    def over(s):  # off the skin, over all of that, `s` metres round from the top
        s = abs(s)
        return 0.016 + 0.034 * (1 - ease(drop - 0.02, drop + 0.10, s)) + (thick + 0.002) * (1 - ease(half - 0.03, half + 0.07, s)) + 0.055 * (1 - ease(half * 0.62 - 0.03, half * 0.62 + 0.06, s))
    for y in (fore + k * span for k in t.get("girths", (0.27, 0.66))):
        line, normals = girth(b, c, y, 0.095, 0.008, "cinch", trunk, over)
        for side in (1, -1):
            s = drop + 0.05
            p = c.at(y, side * s, over(s) + 0.012)
            n = (p - c.at(y, side * s, -0.1)).normalized()
            b.ring(p, n, 0.052, 0.007, "steel", trunk)
        for q in (-0.035, 0.035):
            girth(b, c, y + q, 0.022, 0.005, "strap", trunk, lambda s: over(s) + 0.008)
    # The saddle: a seat between two bolsters, a wooden bow at each end, a grab bar in front.
    sy0, sy1 = seat_y - 0.30, seat_y + 0.30
    tall = t["seatUp"]
    grid, under = [], []
    for i in range(33):
        u = -1 + 2 * i / 32
        row, low = [], []
        for j in range(33):
            s = -1 + 2 * j / 32
            k = (1 - abs(u) ** 6) ** 0.5 * (1 - abs(s) ** 6) ** 0.5
            y = (sy0 + sy1) / 2 + u * (sy1 - sy0) / 2
            wide = 0.205 + 0.055 * (u + 1) / 2
            base = c.at(y, 0.0, deck)
            rise = tall * k + 0.045 * k * abs(u) ** 2.2 - 0.05 * k * abs(s) ** 2
            row.append(base + Vector((s * wide * (1.12 - 0.12 * k), 0, rise)))
            low.append(Vector((s * wide * 1.12, y, min(base.z - 0.01, c.at(y, s * wide, deck - 0.02).z))))
        grid.append(row[::-1])
        under.append(low[::-1])
    b.sheet(grid, 0.008, "saddle", back, under=under, round_edge=False)
    grid = [[p + Vector((0, 0, 0.012)) for p in row[5:28]] for row in grid[4:29]]
    b.sheet(grid, 0.014, "cushion", back)
    for side in (1, -1):
        line = [c.at(sy0 - 0.03 + (sy1 - sy0 + 0.06) * k / 14, side * 0.335, deck - 0.01) for k in range(15)]
        b.tube(line, [0.058 * (1 - abs(k / 7 - 1) ** 6 * 0.6) for k in range(15)], "dark", back, sides=16)
        for y in (sy0 + 0.05, (sy0 + sy1) / 2, sy1 - 0.05):
            at = c.at(y, side * 0.335, deck - 0.01)
            turns = [at + Vector((math.sin(w) * 0.062, 0.010 * (w / 6.28 - 1), math.cos(w) * 0.062)) for w in np.linspace(0, 6.28 * 2, 40)]
            b.tube(turns, 0.0045, "rope", back, sides=6)
    for y, high, lean in ((sy0 - 0.03, tall + 0.20, -0.05), (sy1 + 0.03, tall + 0.10, 0.06)):
        foot = [c.at(y, q * 0.30, deck - 0.03) for q in (1, -1)]
        peak = c.at(y, 0.0, deck).z + high
        line = smooth_line([foot[0], Vector((0.24, y + lean * 0.5, (foot[0].z * 0.4 + peak * 0.6))), Vector((0.13, y + lean, peak)), Vector((-0.13, y + lean, peak)),
                            Vector((-0.24, y + lean * 0.5, (foot[1].z * 0.4 + peak * 0.6))), foot[1]], 0.025)
        b.tube(line, 0.021, "wood", back, sides=12)
        if y < seat_y:
            hold = [p for p in line if abs(p.x) < 0.14]
            turns = []
            for k in range(130):
                q = hold[0].lerp(hold[-1], k / 129)
                w = k * 0.8
                turns.append(q + Vector((0, math.sin(w) * 0.026, math.cos(w) * 0.026)))
            b.tube(turns, 0.0050, "rope", back, sides=6)
            grab = Vector((0.10, y + lean + 0.01, peak + 0.03))
        for q in foot:
            turns = [q + Vector((math.cos(w) * 0.030, math.sin(w) * 0.030, 0.012 + 0.034 * w / 30)) for w in np.linspace(0, 30, 90)]
            b.tube(turns, 0.0045, "rope", back, sides=6)
    # Loops for the rider's feet, against the pad's shoulders, and the ladder up the left side.
    fy = seat_y - 0.24
    tread = c.at(fy, t["footRound"], 0.17)
    for side in (1, -1):
        foot_loop(b, c, fy, 0.30, (tread.x, fy, tread.z), side, 0.0, back, over=over)
    ly = seat_y + 0.40
    ropes = []
    for q in (-0.15, 0.15):
        pts, far = [], 0.0
        for s in np.linspace(half * 0.35, half + 0.05, 8):
            pts.append(c.at(ly + q, s, over(s) + 0.022))
        far = pts[-1].x
        for z in np.arange(pts[-1].z - 0.10, ground, -0.07):
            far = max(far, c.half(ly + q, z, 1) + 0.085)
            pts.append(Vector((far, ly + q, z)))
        line = smooth_line(pts, 0.03)
        ropes.append(line)
        b.tube(line, 0.011, "rope", trunk, sides=8)
        b.tube([line[-1] + Vector((0, 0, 0.02)), line[-1] - Vector((0, 0, 0.02)), line[-1] - Vector((0, 0, 0.05))], [0.012, 0.02, 0.012], "rope", trunk, sides=8)
    for z in np.arange(ground * 1.074, c.at(ly, half, 0.1).z - 0.12, 0.30):
        ends = [min(line, key=lambda p: abs(p.z - z) + (0 if p.x > half * 0.6 else 1)) for line in ropes]
        lead = (ends[1] - ends[0]).normalized() * 0.045
        b.tube([ends[0] - lead, ends[0], ends[0].lerp(ends[1], 0.5), ends[1], ends[1] + lead], [0.015, 0.018, 0.0195, 0.018, 0.015], "wood", trunk, sides=10)
        for p in ends:
            turns = [p + Vector((math.cos(w) * 0.021, (w / 6.28 - 1.5) * 0.009, math.sin(w) * 0.021)) for w in np.linspace(0, 6.28 * 3, 45)]
            b.tube(turns, 0.0042, "rope", trunk, sides=5)
    # Bags behind the rider and a roll across the back of the pad.
    for side in (1, -1):
        bag(b, c, y1 - 0.20, side, half - 0.02, half + 0.40, 0.19, trunk, off=0.055, fat=0.13, up=0.34)
    roll = y1 - 0.17
    line = [c.at(roll, u * half * 0.75, over(u * half * 0.75) + 0.10 + 0.004 * math.sin(k * 1.7)) for k, u in enumerate(np.linspace(-1, 1, 45))]
    b.tube(line, [0.088 + 0.002 * math.sin(k * 2.3) for k in range(45)], "canvas", trunk, sides=22)
    for k in (9, 22, 35):
        axis = (line[k + 1] - line[k - 1]).normalized()
        a = axis.orthogonal().normalized()
        e = axis.cross(a)
        b.tube([line[k] + (a * math.cos(w) + e * math.sin(w)) * 0.092 + axis * (0.011 * (w / 6.28 - 1)) for w in np.linspace(0, 6.28 * 3, 80)], 0.0055, "rope", trunk, sides=6)
    if tail is not None:
        root = c.at(min(tail.y - 0.10, c.ys[-1] - 0.03), 0.0, 0.0)
        for side in (1, -1):
            pts = [c.at(y1 - 0.03, side * 0.30, over(0.30)), c.at(y1 + 0.10, side * 0.27, 0.05), c.at((y1 + root.y) / 2 + 0.03, side * 0.17, 0.02),
                   root + Vector((side * 0.09, 0, 0)), Vector((side * 0.085, tail.y - 0.03, tail.z - 0.02)), Vector((0.0, tail.y + 0.035, tail.z - 0.09))]
            line, normals = lay(beast, pts, 0.02, 0.016)
            line = [p + n * (over(0.30) - 0.016) * (1 - ease(y1 - 0.02, y1 + 0.12, p.y)) for p, n in zip(line, normals)]
            b.tube(line, 0.015, "rope", "skin", sides=8)
            b.tube(line[int(len(line) * 0.62):], 0.027, "dark", "skin", sides=10)
    # Where its rider sits, for the game: bones nothing hangs on.
    sit = c.at(seat_y, 0.0, deck)
    add = {"Rider_Seat": Vector((0, seat_y, sit.z + tall + 0.02)), "Rider_Foot": Vector((tread.x, fy, tread.z + 0.03)), "Rider_Hand": grab}
    bpy.context.view_layer.objects.active = beast.arm
    bpy.ops.object.mode_set(mode="EDIT")
    for name, at in add.items():
        e = beast.arm.data.edit_bones.new(name)
        e.head, e.tail = at, at + Vector((0, 0, 0.05))
        e.parent = beast.arm.data.edit_bones[back]
    bpy.ops.object.mode_set(mode="OBJECT")
    print("TACK rider", {n: [round(q, 2) for q in p] for n, p in add.items()})
    return b


def frame_saddle(beast, t, body, reins):
    """A camel's saddle: a rug over the hump, a wooden frame that straddles it, a stuffed seat, woven bags with tassels."""
    b = Build(beast, "Tack")
    back = t["back"]
    c = body
    x0 = t["axis"][0]
    trunk = trunk_weights(beast, back)
    fore, aft = t["arches"]
    mid = (fore + aft) / 2
    drape(b, c, fore - 0.17, aft + 0.17, 0.60, 0.018, 0.012, "felt", trunk, amp=0.0)
    drape(b, c, fore - 0.21, aft + 0.22, 0.72, 0.030, 0.007, "rug", trunk, amp=0.007)
    for side in (1, -1):
        fringe(b, c, fore - 0.20, aft + 0.21, side, 0.715, 0.036, 0.075, trunk)
    girth(b, c, fore + 0.02, 0.055, 0.006, "strap", trunk, lambda s: 0.044 - 0.034 * ease(0.66, 0.80, s), start=0.30)
    girth(b, c, aft - 0.02, 0.050, 0.006, "strap", trunk, lambda s: 0.044 - 0.034 * ease(0.66, 0.80, s), dip=-0.05, start=0.30)
    # The frame: two arches of worn wood with a post each, joined by bars along both sides and lashed with rope.
    for y, tall in ((fore, t["posts"][0]), (aft, t["posts"][1])):
        lean = -0.10 if y == fore else 0.10
        for side in (1, -1):
            line = [c.at(y + lean * 0.2 * (1 - k / 14), side * (0.46 - 0.44 * k / 14), 0.058 + 0.020 * bump(k / 14, 1.0, 0.35)) for k in range(15)]
            rad = [0.019 + 0.004 * math.sin(k * 0.8) for k in range(15)]
            b.tube(line, rad, "wood", back, sides=10)
        top = c.at(y, 0.0, 0.062)
        post = [top + Vector((0, lean * k * tall, k * tall)) for k in (-0.25, 0.0, 0.3, 0.6, 0.78, 0.86, 0.95, 1.03, 1.06)]
        b.tube(post, [0.026, 0.027, 0.022, 0.020, 0.018, 0.027, 0.031, 0.024, 0.006], "wood", back, sides=14)
        for k, z in enumerate((0.74, 0.80)):
            p = top + Vector((0, lean * z * tall, z * tall))
            b.ring(p, Vector((0, lean, 1)), 0.021, 0.0035, "brass", back)
        wrap = [top + Vector((math.cos(w) * 0.036, math.sin(w) * 0.034, -0.012 + 0.040 * w / 44)) for w in np.linspace(0, 44, 130)]
        b.tube(wrap, 0.0045, "rope", back, sides=6)
    for side in (1, -1):
        for s, rad in ((0.24, 0.016), (0.42, 0.018)):
            line = [c.at(fore - 0.09 + (aft - fore + 0.18) * k / 16, side * s, 0.088) for k in range(17)]
            low = max(p.z for p in line)
            b.tube(line, rad, "wood", back, sides=10)
            for y in (fore, aft):
                at = c.at(y, side * s, 0.074)
                n = (at - c.at(y, side * s, 0.0)).normalized()
                e = Vector((0, 1, 0))
                f = n.cross(e)
                turns = [at + (n * math.cos(w) * 0.036 + (e if k % 2 else f) * math.sin(w) * 0.034) + (f if k % 2 else e) * (0.006 * (k // 2 - 1)) for k in range(6) for w in np.linspace(0, 2 * math.pi, 14, endpoint=False)]
                b.tube(turns, 0.0038, "rope", back, sides=5)
    # The seat: a stuffed cushion between the posts, a sheepskin-soft rug over it, tied at the corners.
    for name, off, wide, tall, thick, mat in (("pad", 0.048, 0.215, 0.050, 0.004, "canvas"), ("cover", 0.054, 0.235, 0.052, 0.006, "cushion")):
        y0, y1 = fore + 0.045, aft - 0.045
        grid = []
        for i in range(29):
            u = -1 + 2 * i / 28
            row = []
            for j in range(29):
                s = -1 + 2 * j / 28
                k = (1 - abs(u) ** 4) ** 0.5 * (1 - abs(s) ** 4) ** 0.5
                tuft = 0.007 * math.cos(u * math.pi * 2.5) ** 2 * math.cos(s * math.pi * 1.5) ** 2
                rise = 0.020 * abs(u) ** 2.5
                row.append(c.at((y0 + y1) / 2 + u * (y1 - y0) / 2, s * wide, off + (tall + rise) * k - tuft * k))
            grid.append(row[::-1])
        under = [[c.at((y0 + y1) / 2 + (-1 + 2 * i / 28) * (y1 - y0) / 2, (-1 + 2 * j / 28) * wide, off - 0.006) for j in range(29)][::-1] for i in range(29)]
        b.sheet(grid, thick, mat, back, under=under, round_edge=False)
    # Woven bags hanging from the side bars behind the rider's legs, and a roll behind the rear post.
    by = aft - 0.02
    for side in (1, -1):
        bag(b, c, by, side, 0.40, 0.78, 0.165, back)
    line = [c.at(aft + 0.115, u * 0.36, 0.036 + 0.072 + 0.004 * math.sin(k * 1.7)) for k, u in enumerate(np.linspace(-1, 1, 37))]
    b.tube(line, [0.066 + 0.002 * math.sin(k * 2.3) for k in range(37)], "canvas", back, sides=20)
    for k in (8, 28):
        axis = (line[k + 1] - line[k - 1]).normalized()
        a = axis.orthogonal().normalized()
        e = axis.cross(a)
        turns = [line[k] + (a * math.cos(w) + e * math.sin(w)) * 0.071 + axis * (0.010 * (w / 6.28 - 1)) for w in np.linspace(0, 6.28 * 3, 70)]
        b.tube(turns, 0.0045, "rope", back, sides=6)
    for side in (1, -1):
        foot_loop(b, c, t["tread"][1], 0.36, t["tread"], side, x0, back)
    # A breast strap with tassels, so the frame can't slide back over the hump.
    if "chest" in t:
        pts = [c.at(fore - 0.02, 0.42, 0.05)] + [Vector((x0 + p[0], p[1], p[2])) for p in t["chest"]] + [Vector((x0 - p[0], p[1], p[2])) for p in t["chest"][::-1] if p[0] > 1e-4] + [c.at(fore - 0.02, -0.42, 0.05)]
        line, normals = lay(beast, pts, 0.018, 0.006)
        line = [p + n * 0.040 * ease(fore - 0.26, fore - 0.17, p.y) for p, n in zip(line, normals)]
        b.strap(line, normals, 0.050, 0.007, "rug2", "skin")
        for i in range(6, len(line) - 6, 5):
            p = line[i] + normals[i] * 0.008
            b.tube([p, p + Vector((0, 0, -0.045)) + normals[i] * 0.004, p + Vector((0, 0, -0.10)) + normals[i] * 0.002], [0.004, 0.008, 0.004], "tassel", "skin", sides=6)
    return b


# ---- Bridle and reins -----------------------------------------------------------------------------------------------------

def bridle(beast, b, t, reins=True):
    """A plain headstall with a brow band, a nose band, a throat latch and a bit; the reins are meshes of their own."""
    h = t["head"]
    bone = h["bone"]
    x0 = h["x"]
    corner = Vector(h["corner"])  # the left corner of the mouth, off the middle line

    def pt(p, side=1):
        return Vector((x0 + side * p[0], p[1], p[2]))
    cheek = [corner] + [Vector(p) for p in h["cheek"]]
    path = [pt(p) for p in cheek] + [pt(h["poll"])] + [pt(p, -1) for p in cheek[::-1]]
    lift = h.get("lift", 0.0)  # further off a skin that is all bumps
    line, normals = lay(beast, path, 0.010, 0.0035 + lift)
    w = h.get("strap", 0.020)
    b.strap(line, normals, w, 0.0042, "strap", bone)
    n = len(line)
    for i in (int(n * 0.17), int(n * 0.83)):
        b.buckle(line[i] + normals[i] * 0.005, normals[i], line[i + 1] - line[i - 1], w * 1.15, "brass", bone)
    for name, wide in (("nose", 1.25), ("brow", 1.05), ("throat", 0.8)):
        if name not in h:
            continue
        half = [Vector(p) for p in h[name]]
        both = [pt(p) for p in half]
        if name == "nose":
            ring = both + [pt(p, -1) for p in half[::-1] if abs(p.x) > 1e-4]
            l2, n2 = lay(beast, ring, 0.010, (0.0035 if name != "throat" else 0.01) + lift, closed=True)
            b.strap(l2, n2, w * wide, 0.0045, "strap", bone, closed=True)
        else:
            l2, n2 = lay(beast, both + [pt(p, -1) for p in half[::-1] if abs(p.x) > 1e-4], 0.010, (0.004 if name == "brow" else 0.012) + lift)
            b.strap(l2, n2, w * wide, 0.004, "strap", bone)
        if name == "brow":
            for i in (3, len(l2) - 4):
                b.stud(l2[i] + n2[i] * 0.006, n2[i], 0.017, "brass", bone)
    # The bit: a bar through the mouth, a ring and a shank each side. Without one the reins go to rings on the nose band.
    ends = []
    if "shank" not in h:
        for side in (1, -1):
            q, nn, _, _ = beast.nearest(pt(corner, side))
            b.ring(q + nn * 0.012, nn, h.get("ring", 0.022), 0.0036, "steel", bone)
            ends.append(q + nn * 0.016 + Vector((0, 0.01, -0.015)))
    for side in (1, -1) if "shank" in h else ():
        p = pt(corner, side)
        q, nn, _, _ = beast.nearest(p)
        at = q + Vector((side, 0, 0)) * 0.010
        b.ring(at, Vector((side, 0.15, 0)), h.get("ring", 0.030), 0.0038, "steel", bone)
        drop = Vector(h["shank"])
        b.tube(smooth_line([at + Vector((side * 0.004, 0, 0.028)), at + Vector((side * 0.006, 0, 0)), at + drop * 0.55 + Vector((side * 0.008, 0, 0)), at + drop + Vector((side * 0.004, 0, 0))], 0.01), 0.0042, "steel", bone, sides=8)
        end = at + drop + Vector((side * 0.004, 0, 0))
        b.ring(end + drop.normalized() * 0.010, Vector((side, 0, 0)), 0.012, 0.0026, "steel", bone)
        ends.append(end + drop.normalized() * 0.018)
    if "shank" in h:
        b.tube([pt(corner, 1), pt((0, corner.y - 0.01, corner.z + 0.012)), pt(corner, -1)], 0.007, "steel", bone, sides=8)
    if not reins:
        return []
    out = []
    back = t["back"]
    hand = Vector(t["hand"])  # metres off the middle, y, z: the left hand
    width = h.get("rein", 0.015)
    stances = beast.stances(t.get("reinClips", ["Idle", "Walk", "Trot", "Gallop"]))
    for name in ("Tack_ReinsHeld", "Tack_ReinsRest"):
        r = Build(beast, name)
        for k, side in enumerate((1, -1)):
            a = ends[k]
            if name.endswith("Held"):
                goal = Vector((t["axis"][0] + side * hand.x, hand.y, hand.z))
                sag = 0.035
                line = []
                for i in range(61):
                    u = i / 60
                    p = a.lerp(goal, u) - Vector((0, 0, sag * 4 * u * (1 - u)))
                    line.append(beast.outside(p, 0.012))
                for _ in range(8):
                    line = [line[0]] + [beast.outside((line[i - 1] + line[i] * 2 + line[i + 1]) / 4, 0.010) for i in range(1, 60)] + [line[-1]]
                # Held reins run straight from the bit to the hands however the neck is carried: wide enough to pass beside it
                # in every stance, not through it.
                wide = np.zeros(61)
                for tree, move in stances:
                    for i, p in enumerate(line):
                        q = (move[bone] @ p) * (1 - i / 60) + (move[back] @ p) * (i / 60)
                        far = tree.ray_cast(q + Vector((side * 0.5, 0, 0)), Vector((-side, 0, 0)), 0.5)[0]
                        if far is not None and 2 < i < 58:
                            wide[i] = max(wide[i], (far.x - q.x) * side + 0.010)
                wide = np.max([np.roll(wide, k) for k in range(-3, 4)], axis=0)
                for _ in range(12):
                    wide[1:-1] = (wide[:-2] + 2 * wide[1:-1] + wide[2:]) / 4
                    wide[0] = wide[-1] = 0
                print("TACK rein set out by up to %.3f m" % wide.max())
                line = [p + Vector((side * float(e), 0, 0)) for p, e in zip(line, wide)]
                tail = smooth_line([goal, goal + Vector((-side * 0.03, 0.05, -0.03)), Vector((t["axis"][0] + side * 0.05, hand.y + 0.10, hand.z - 0.16)),
                                    Vector((t["axis"][0] + side * 0.012, hand.y + 0.13, hand.z - 0.20))], 0.012)
                n_ = len(line)
                line = line + tail[1:]

                def weigh(p, i, n_=n_):
                    u = min(1.0, (i % (len(line) * 7)) // 7 / (n_ - 1))
                    return mix({bone: 1.0}, {back: 1.0}, u)
            else:
                rest = [Vector((t["axis"][0] + side * p[0], p[1], p[2])) for p in t["rest"]]
                raw = smooth_line([a] + rest, 0.014)
                line = [beast.outside(p, 0.010) for p in raw]
                for _ in range(6):
                    line = [line[0]] + [beast.outside((line[i - 1] + line[i] * 2 + line[i + 1]) / 4, 0.008) for i in range(1, len(line) - 1)] + [line[-1]]

                def weigh(p, i):
                    u = min(1.0, (i % (len(line) * 7)) // 7 / (len(line) - 1))
                    return mix({bone: 1.0}, beast.weights(p), ease(0.0, 0.45, u))
            normals = []
            for i, p in enumerate(line):
                q, nn, _, d = beast.nearest(p)
                normals.append((nn if d < 0.06 else Vector((side, 0, 0.2))).normalized())
            for _ in range(10):
                normals = [normals[0]] + [(normals[i - 1] + normals[i] * 2 + normals[i + 1]).normalized() for i in range(1, len(normals) - 1)] + [normals[-1]]
            r.strap(line, normals, width, 0.0038, h.get("reinOf", "strap"), weigh)
        out.append(r)
    return out


# ---- Looks ------------------------------------------------------------------------------------------------------------------

def material(name, bands):
    """The scan at its real size, with stitching, darkened and shiny wear, scuffed edges and dust: what gets baked."""
    source, asset, size, tint, rough_by = SURFACES[name]
    maps = surface_maps(name)
    m = bpy.data.materials.new("Tack_" + name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    N, L = nt.nodes.new, nt.links.new

    def math_(op, a, b=None, clamp=False):
        n = N("ShaderNodeMath")
        n.operation = op
        n.use_clamp = clamp
        for i, v in enumerate((a, b)):
            if v is None:
                continue
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                L(v, n.inputs[i])
        return n.outputs[0]

    def mixc(kind, fac, a, b):
        n = N("ShaderNodeMix")
        n.data_type = "RGBA"
        n.blend_type = kind
        for sock, v in ((n.inputs[0], fac), (n.inputs[6], a), (n.inputs[7], b)):
            if isinstance(v, (int, float)):
                sock.default_value = v
            elif isinstance(v, tuple):
                sock.default_value = (*v, 1.0)
            else:
                L(v, sock)
        return n.outputs[2]

    def ramp(v, a, b):
        n = N("ShaderNodeMapRange")
        n.interpolation_type = "SMOOTHSTEP"
        n.inputs[1].default_value, n.inputs[2].default_value = a, b
        L(v, n.inputs[0])
        return n.outputs[0]
    uv = N("ShaderNodeUVMap")
    uv.uv_map = "Scan"
    part = N("ShaderNodeAttribute")
    part.attribute_name = "part"
    shift = N("ShaderNodeCombineXYZ")
    L(math_("MULTIPLY", part.outputs["Fac"], 0.377), shift.inputs[0])
    L(math_("MULTIPLY", part.outputs["Fac"], 0.619), shift.inputs[1])
    mp = N("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (1 / size, 1 / size, 1)
    L(uv.outputs[0], mp.inputs["Vector"])
    L(shift.outputs[0], mp.inputs["Location"])
    tex = {}
    for role in ("color", "normal", "rough"):
        t = N("ShaderNodeTexImage")
        t.image = bpy.data.images.load(maps[role], check_existing=True)
        if role != "color":
            t.image.colorspace_settings.name = "Non-Color"
        L(mp.outputs[0], t.inputs[0])
        tex[role] = t.outputs[0]
    edge = N("ShaderNodeAttribute")
    edge.attribute_name = "edge"
    e = edge.outputs["Fac"]
    geo = N("ShaderNodeNewGeometry")
    coord = N("ShaderNodeTexCoord")
    big = N("ShaderNodeTexNoise")
    big.inputs["Scale"].default_value = 7.0
    big.inputs["Detail"].default_value = 6.0
    L(coord.outputs["Object"], big.inputs["Vector"])
    fine = N("ShaderNodeTexNoise")
    fine.inputs["Scale"].default_value = 55.0
    fine.inputs["Detail"].default_value = 8.0
    L(coord.outputs["Object"], fine.inputs["Vector"])
    ao = N("ShaderNodeAmbientOcclusion")
    ao.inputs["Distance"].default_value = 0.05
    ao.samples = 8
    scan = tex["color"]
    if name == "felt":  # an orange scan: only its light and dark are wanted
        hs = N("ShaderNodeHueSaturation")
        hs.inputs["Saturation"].default_value = 0.06
        L(scan, hs.inputs["Color"])
        scan = hs.outputs[0]
    colour = mixc("MULTIPLY", 1.0, scan, tint)
    rough = math_("ADD", tex["rough"], rough_by, True)
    height = None
    leather = name in ("saddle", "dark", "strap", "seat")
    cloth = name in ("blanket", "felt", "canvas", "cinch", "rope", "rug", "rug2", "cushion", "tassel")
    colour = mixc("MULTIPLY", 0.8, colour, mixc("MIX", ramp(big.outputs[0], 0.35, 0.65), (0.66, 0.62, 0.60), (1.16, 1.12, 1.08)))
    if name in ("blanket", "rug") and bands:
        # Woven bands across both ends and down the middle, faded.
        sep = N("ShaderNodeSeparateXYZ")
        L(coord.outputs["Object"], sep.inputs[0])
        y = sep.outputs[1]
        for at, wide, col in bands:
            d = math_("ABSOLUTE", math_("SUBTRACT", y, at))
            on = math_("LESS_THAN", d, wide)
            colour = mixc("MULTIPLY", math_("MULTIPLY", on, 0.92), colour, col)
    if name == "rug2":
        # Bands along the piece, as such bags are woven.
        su = N("ShaderNodeSeparateXYZ")
        L(uv.outputs[0], su.inputs[0])
        at = math_("FRACT", math_("DIVIDE", su.outputs[1], 0.115))
        for lo, hi, col in ((0.0, 0.22, (1.7, 0.62, 0.42)), (0.30, 0.36, (2.6, 2.3, 1.8)), (0.62, 0.68, (2.6, 2.3, 1.8)), (0.76, 0.84, (2.1, 1.35, 0.5))):
            on = math_("MULTIPLY", math_("GREATER_THAN", at, lo), math_("LESS_THAN", at, hi))
            colour = mixc("MULTIPLY", math_("MULTIPLY", on, 0.9), colour, col)
    if leather:
        # Dry, paler, scuffed at the edges and where it is rubbed; dark and shiny with handling in patches.
        scuff = math_("MULTIPLY", ramp(e, 0.0035 if name == "strap" else 0.010, 0.0), ramp(fine.outputs[0], 0.42, 0.64))
        rub = math_("MULTIPLY", ramp(geo.outputs["Pointiness"], 0.525, 0.60), ramp(fine.outputs[0], 0.35, 0.6))
        rub = math_("MULTIPLY", rub, ramp(e, 0.04, 0.012))
        wear = math_("MAXIMUM", scuff, rub, True)
        colour = mixc("MIX", math_("MULTIPLY", wear, 0.62), colour, (0.36, 0.235, 0.145))
        oily = math_("MULTIPLY", ramp(big.outputs[0], 0.52, 0.72), 0.55)
        colour = mixc("MULTIPLY", oily, colour, (0.52, 0.46, 0.42))
        rough = math_("SUBTRACT", rough, math_("MULTIPLY", oily, 0.30), True)
        rough = math_("ADD", rough, math_("MULTIPLY", wear, 0.22), True)
        # A row of stitches just in from the edge, and a pressed line inside it.
        inset = 0.0052 if name == "strap" else 0.0085
        sepuv = N("ShaderNodeSeparateXYZ")
        L(uv.outputs[0], sepuv.inputs[0])
        both = math_("ADD", sepuv.outputs[0], sepuv.outputs[1])
        dash = math_("LESS_THAN", math_("FRACT", math_("DIVIDE", both, 0.0085)), 0.66)
        band = math_("LESS_THAN", math_("ABSOLUTE", math_("SUBTRACT", e, inset)), 0.0011)
        stitch = math_("MULTIPLY", band, dash)
        groove = ramp(math_("ABSOLUTE", math_("SUBTRACT", e, inset)), 0.0024, 0.0008)
        crease = ramp(math_("ABSOLUTE", math_("SUBTRACT", e, inset + 0.006)), 0.0016, 0.0003)
        colour = mixc("MULTIPLY", math_("MAXIMUM", math_("MULTIPLY", groove, 0.55), math_("MULTIPLY", crease, 0.45)), colour, (0.25, 0.2, 0.18))
        colour = mixc("MIX", math_("MULTIPLY", stitch, 0.9), colour, (0.50, 0.41, 0.28))
        height = math_("SUBTRACT", math_("MULTIPLY", stitch, 1.6), math_("ADD", groove, math_("MULTIPLY", crease, 0.7)))
    if name in ("blanket", "felt", "rug", "rug2"):
        fray = math_("MULTIPLY", ramp(e, 0.018, 0.0), ramp(fine.outputs[0], 0.42, 0.6))
        colour = mixc("MIX", math_("MULTIPLY", fray, 0.45), colour, (0.42, 0.36, 0.29))
    if name in METALS:
        spots = math_("MULTIPLY", ramp(fine.outputs[0], 0.52, 0.68), ramp(ao.outputs["AO"], 0.95, 0.45))
        spots = math_("MAXIMUM", spots, math_("MULTIPLY", ramp(fine.outputs[0], 0.60, 0.72), 0.7))
        colour = mixc("MIX", spots, colour, (0.13, 0.062, 0.030) if name == "steel" else (0.10, 0.085, 0.045))
        rough = math_("ADD", rough, math_("MULTIPLY", spots, 0.4), True)
        metal = math_("SUBTRACT", 1.0, math_("MULTIPLY", spots, 0.85), True)
    else:
        metal = None
    # Dirt in the corners, dust and dried mud lower down.
    colour = mixc("MULTIPLY", math_("MULTIPLY", ramp(ao.outputs["AO"], 0.85, 0.35), 0.75), colour, (0.30, 0.26, 0.23))
    pos = N("ShaderNodeSeparateXYZ")
    L(coord.outputs["Object"], pos.inputs[0])
    low = ramp(pos.outputs[2], 1.30, 0.75)
    dust = math_("MULTIPLY", ramp(big.outputs[0], 0.42, 0.66), math_("ADD", 0.05 if name in ("strap", "dark") else 0.09 if not cloth else 0.15, math_("MULTIPLY", low, 0.22)))
    if name not in METALS:
        colour = mixc("MIX", dust, colour, (0.30, 0.235, 0.165))
        rough = math_("ADD", rough, math_("MULTIPLY", dust, 0.35), True)
    nm = N("ShaderNodeNormalMap")
    nm.uv_map = "Scan"
    nm.inputs["Strength"].default_value = 1.0 if not cloth else 1.4
    L(tex["normal"], nm.inputs["Color"])
    normal = nm.outputs[0]
    if height is not None:
        bp = N("ShaderNodeBump")
        bp.inputs["Strength"].default_value = 0.8
        bp.inputs["Distance"].default_value = 0.0009
        L(height, bp.inputs["Height"])
        L(normal, bp.inputs["Normal"])
        normal = bp.outputs[0]
    bsdf = N("ShaderNodeBsdfPrincipled")
    L(colour, bsdf.inputs["Base Color"])
    L(rough, bsdf.inputs["Roughness"])
    L(normal, bsdf.inputs["Normal"])
    if metal is not None:
        L(metal, bsdf.inputs["Metallic"])
    emit = N("ShaderNodeEmission")
    out = N("ShaderNodeOutputMaterial")
    L(bsdf.outputs[0], out.inputs[0])
    return m, {"color": colour, "rough": rough, "metal": metal, "bsdf": bsdf.outputs[0], "emit": emit, "out": out}


def bake(objects, mats, size, folder, name):
    """One set of maps for all the pieces."""
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    bpy.ops.object.select_all(action="DESELECT")
    for o in objects:
        lay_ = o.data.uv_layers.new(name="Atlas")
        o.data.uv_layers.active = lay_
        lay_.active_render = True
        o.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=0.0012, correct_aspect=False, scale_to_bounds=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    out = {}
    for role, samples in (("color", 12), ("orm", 12), ("normal", 4)):
        im = bpy.data.images.new("%s_%s" % (name, role), size, size, alpha=False)
        if role != "color":
            im.colorspace_settings.name = "Non-Color"
        for m, s in mats.values():
            nt = m.node_tree
            node = nt.nodes.get("Bake") or nt.nodes.new("ShaderNodeTexImage")
            node.name = "Bake"
            node.image = im
            nt.nodes.active = node
            if role == "normal":
                nt.links.new(s["bsdf"], s["out"].inputs[0])
                continue
            if role == "orm":
                c = nt.nodes.new("ShaderNodeCombineColor")
                c.inputs[0].default_value = 1.0
                nt.links.new(s["rough"], c.inputs[1])
                if s["metal"] is not None:
                    nt.links.new(s["metal"], c.inputs[2])
                src = c.outputs[0]
            else:
                src = s["color"]
            nt.links.new(src, s["emit"].inputs[0])
            nt.links.new(s["emit"].outputs[0], s["out"].inputs[0])
        sc.cycles.samples = samples
        bpy.ops.object.bake(type="NORMAL" if role == "normal" else "EMIT", margin=6, use_clear=True)
        path = os.path.join(folder, "%s_%s.png" % (name, role))
        im.filepath_raw = path
        im.file_format = "PNG"
        im.save()
        out[role] = im
        print("TACK baked", role, flush=True)
    fin = bpy.data.materials.new(name)
    fin.use_nodes = True
    nt = fin.node_tree
    p = nt.nodes["Principled BSDF"]
    uv = nt.nodes.new("ShaderNodeUVMap")
    uv.uv_map = "Atlas"
    tx = {}
    for role, im in out.items():
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = im
        nt.links.new(uv.outputs[0], t.inputs[0])
        tx[role] = t
    nt.links.new(tx["color"].outputs[0], p.inputs["Base Color"])
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(tx["orm"].outputs[0], sep.inputs[0])
    nt.links.new(sep.outputs[1], p.inputs["Roughness"])
    nt.links.new(sep.outputs[2], p.inputs["Metallic"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nm.uv_map = "Atlas"
    nt.links.new(tx["normal"].outputs[0], nm.inputs["Color"])
    nt.links.new(nm.outputs[0], p.inputs["Normal"])
    for o in objects:
        o.data.materials.clear()
        o.data.materials.append(fin)
        for poly in o.data.polygons:
            poly.material_index = 0
        o.data.uv_layers.remove(o.data.uv_layers["Scan"])
        for a in ("edge", "part"):
            o.data.attributes.remove(o.data.attributes[a])


def to_bind(beast, ob):
    """Back from the pose it was built on to the bind pose, so its bones put it where it was built."""
    names = [g.name for g in ob.vertex_groups]
    inv = ob.matrix_world.inverted()
    for v in ob.data.vertices:
        m = Matrix(((0,) * 4,) * 4)
        total = 0.0
        for g in v.groups:
            m += beast.moved[names[g.group]] * g.weight
            total += g.weight
        if total > 0:
            v.co = inv @ ((m * (1 / total)).inverted() @ (ob.matrix_world @ v.co))


def lighter(ob):
    """The same piece with fewer triangles, on the same maps, for further off: Tack_Mid and Tack_Far."""
    out = []
    for name, share in (("Tack_Mid", 0.22), ("Tack_Far", 0.05)):
        o = ob.copy()
        o.data = ob.data.copy()
        o.name = o.data.name = name
        bpy.context.scene.collection.objects.link(o)
        m = o.modifiers.new("Fewer", "DECIMATE")
        m.ratio = share
        bpy.context.view_layer.objects.active = o
        bpy.ops.object.modifier_apply(modifier=m.name)
        print("TACK", name, sum(len(p.vertices) - 2 for p in o.data.polygons), "triangles")
        out.append(o)
    return out


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    model = args[0]
    opt = {a: args[i + 1] for i, a in enumerate(args[:-1]) if a.startswith("--")}
    art = json.load(open(os.path.join(ROOT, "assets", "animal_art.json"), encoding="utf-8"))
    entry = [e for e in art["imports"] if e["model"] == model][0]
    t = entry["tack"]
    path = os.path.join(ROOT, opt.get("--body") or t.get("body") or entry["file"])
    beast = Beast(path, t.get("skip", []), t.get("pose"))
    body = Barrel(beast, t["span"][0], t["span"][1], t["axis"], t.get("soft", 4), fur=t.get("overHair", False)) if "span" in t else None
    kind = {"stock": stock_saddle, "frame": frame_saddle, "pad": pad_saddle}[t["kind"]]
    main_ = kind(beast, t, body, True)
    builds = [main_] + (bridle(beast, main_, t) if "head" in t else [])
    if t["kind"] == "stock":
        print("TACK back under the seat", [round(v, 3) for v in body.at(t["seatY"], 0.0, 0.0)])
    if t["kind"] == "frame":
        print("TACK seat top", [round(v, 3) for v in body.at(sum(t["arches"]) / 2, 0.0, 0.105)])
    names = sorted({m for b in builds for m in b.mat})
    bands = t.get("bands", [])
    mats = {n: material(n, [(a, w, tuple(c)) for a, w, c in bands]) for n in names}
    objects = [b.object({n: m[0] for n, m in mats.items()}) for b in builds]
    for o in objects:
        print("TACK", o.name, len(o.data.vertices), "vertices", sum(len(p.vertices) - 2 for p in o.data.polygons), "triangles")
    folder = opt.get("--out") or OUT
    os.makedirs(folder, exist_ok=True)
    if "--no-bake" not in args:
        bake(objects, mats, int(opt.get("--size", 4096)), CACHE, model + "_Tack")
    objects += lighter(objects[0])
    for o in objects:
        to_bind(beast, o)
        o.parent = beast.arm
        o.modifiers.new("Armature", "ARMATURE").object = beast.arm
    if "--blend" in opt:
        beast.arm.animation_data_create()
        bpy.ops.wm.save_as_mainfile(filepath=opt["--blend"])
    for o in beast.meshes:
        bpy.data.objects.remove(o)
    for a in list(bpy.data.actions):
        bpy.data.actions.remove(a)
    for b in beast.arm.pose.bones:
        b.matrix_basis = Matrix()
    # One file a piece, so the game's import never merges them; only the first one carries the pictures.
    for o in objects:
        first = o is objects[0]
        for q in bpy.data.objects:
            q.select_set(q is o or q is beast.arm)
        out = os.path.join(folder, "%s_%s.glb" % (model, o.name))
        bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", use_selection=True, export_animations=False, export_yup=True,
                                  export_tangents=False, export_materials="EXPORT" if first else "NONE",
                                  export_image_format="JPEG", export_image_quality=90)
        print("TACK wrote", out, os.path.getsize(out))


main()
