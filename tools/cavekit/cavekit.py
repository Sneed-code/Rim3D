"""Models the cave and mine pieces the cave generator lays out (docs/design/cave-kit.md): walls, ceilings, floors, dripstone,
timber sets, rails, carts. Every piece is made by rule from a seed and painted with photo-scanned rock, travertine, wood and
rust (CC0: Poly Haven, ambientCG; downloaded once). Metres, z up, bottom centre at the origin, front to -Y.

blender -b -P tools/cavekit/cavekit.py -- <out folder> <scan folder> [size=2048] [Name ...]   writes <out>/<Name>/<Name>.glb
blender -b -P tools/cavekit/cavekit.py -- <Rim3D_Codex> <scan folder> prep [Name ...]         then the game files too"""
import importlib.util
import io
import json
import math
import os
import random
import sys
import urllib.request
import zipfile

import bpy
import mathutils
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
V = mathutils.Vector

# --- Scans. name: (site, metres one tile covers)
SCANS = {"rock_boulder_dry": ("ph", 2.0), "rock_face_04": ("ph", 2.2), "rocks_ground_05": ("ph", 1.8), "rough_wood": ("ph", 1.0),
         "rusty_metal_04": ("ph", 1.2), "Rock030": ("acg", 1.6), "Travertine001": ("acg", 0.9), "Rust004": ("acg", 0.7)}
WHERE = {}


def get(url):
    ask = urllib.request.Request(url, headers={"User-Agent": "texture-fetch/1.0"})
    with urllib.request.urlopen(ask, timeout=120) as r:
        return r.read()


def scan_file(name, kind):
    """kind: color, height or rough. Fetched the first time."""
    folder = os.path.join(WHERE["scans"], name)
    path = os.path.join(folder, kind + ".jpg")
    if os.path.isfile(path):
        return path
    os.makedirs(folder, exist_ok=True)
    if SCANS[name][0] == "ph":
        short = {"color": "diff", "height": "disp", "rough": "rough"}[kind]
        data = get(f"https://dl.polyhaven.org/file/ph-assets/Textures/jpg/2k/{name}/{name}_{short}_2k.jpg")
        with open(path, "wb") as f:
            f.write(data)
    else:
        pack = zipfile.ZipFile(io.BytesIO(get(f"https://ambientcg.com/get?file={name}_2K-JPG.zip")))
        for short, k in (("Color", "color"), ("Displacement", "height"), ("Roughness", "rough")):
            with open(os.path.join(folder, k + ".jpg"), "wb") as f:
                f.write(pack.read(f"{name}_2K-JPG_{short}.jpg"))
    return path


# --- Noise on whole arrays.
def _hash(ix, iy, iz, seed):
    h = (ix.astype(np.int64) * 374761393 + iy.astype(np.int64) * 668265263 + iz.astype(np.int64) * 2147483647 + seed * 1274126177) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFFFF) / 0xFFFFFF


def noise(p, size, seed):
    """Smooth noise, -1..1, blobs of `size` metres."""
    q = p / size
    i = np.floor(q)
    f = q - i
    f = f * f * (3 - 2 * f)
    i = i.astype(np.int64)
    out = 0.0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = (f[:, 0] if dx else 1 - f[:, 0]) * (f[:, 1] if dy else 1 - f[:, 1]) * (f[:, 2] if dz else 1 - f[:, 2])
                out = out + w * _hash(i[:, 0] + dx, i[:, 1] + dy, i[:, 2] + dz, seed)
    return out * 2 - 1


def fbm(p, size, seed, octaves=4, ridged=False):
    out, amp, total = 0.0, 1.0, 0.0
    for o in range(octaves):
        n = noise(p, size / 2 ** o, seed + o * 17)
        out = out + amp * (1 - 2 * np.abs(n) if ridged else n)
        total += amp
        amp *= 0.5
    return out / total


def cells(p, size, seed):
    """Broken rock: distance to the nearest and second nearest scattered point, and a tilted plane of its own for each block."""
    q = p / size
    i = np.floor(q).astype(np.int64)
    best = np.full(len(p), 9.0)
    second = np.full(len(p), 9.0)
    face = np.zeros(len(p))
    other = np.zeros(len(p))
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dz in (-1, 0, 1):
                c = [i[:, 0] + dx, i[:, 1] + dy, i[:, 2] + dz]
                at = np.stack([c[k] + 0.1 + 0.8 * _hash(*c, seed + k) for k in range(3)], 1)
                away = q - at
                d = np.sqrt((away ** 2).sum(1))
                tilt = np.stack([_hash(*c, seed + 7 + k) - 0.5 for k in range(3)], 1)
                own = (_hash(*c, seed + 11) - 0.5) + (away * tilt).sum(1) * 1.6
                near = d < best
                next_ = ~near & (d < second)
                other = np.where(near, face, np.where(next_, own, other))
                second = np.where(near, best, np.minimum(second, d))
                face = np.where(near, own, face)
                best = np.where(near, d, best)
    t = np.clip((second - best) / 0.13, 0, 1)  # across a joint one block's face runs into the next: a slope, never a torn step
    return best, second - best, face * (0.5 + 0.5 * t) + other * (0.5 - 0.5 * t)


# --- Building meshes.
class Piece:
    """Parts in real metres; each face knows its material and its place on the scan (layer "scan")."""

    def __init__(self, name, seed):
        self.name, self.rng, self.seed = name, random.Random(seed), seed
        self.objs = []
        self.mats = {}

    def mat(self, kind):
        if kind not in self.mats:
            m = bpy.data.materials.new(kind)
            m.use_nodes = True
            self.mats[kind] = m
        return self.mats[kind]

    def add(self, verts, faces, kind, grain=None, smooth=False):
        """grain: a matrix from the part's own frame (length along z), so wood and iron run along the part."""
        me = bpy.data.meshes.new(self.name)
        me.from_pydata([tuple(v) for v in verts], [], faces)
        me.materials.append(self.mat(kind))
        layer = me.uv_layers.new(name="scan")
        inv = (grain or mathutils.Matrix()).inverted()
        off = (self.rng.random() * 7, self.rng.random() * 7)
        turn = inv.to_3x3()
        for p in me.polygons:
            p.use_smooth = smooth
            n = turn @ p.normal
            axis = max(range(3), key=lambda k: abs(n[k]))
            for li in p.loop_indices:
                c = inv @ me.vertices[me.loops[li].vertex_index].co
                uv = (c.y, c.z) if axis == 0 else (c.x, c.z) if axis == 1 else (c.x, c.y)
                layer.data[li].uv = (uv[0] + off[0], uv[1] + off[1])
        o = bpy.data.objects.new(self.name, me)
        bpy.context.scene.collection.objects.link(o)
        self.objs.append(o)
        return o

    def box(self, size, at, rot=(0, 0, 0), kind="wood", bevel=0.012, rough=0.0, cuts=0):
        """A part `size` (x, y, z) with z its length, worn edges, and `rough` metres of hewn unevenness."""
        m = mathutils.Matrix.Translation(at) @ mathutils.Euler([math.radians(a) for a in rot]).to_matrix().to_4x4()
        x, y, z = (s / 2 for s in size)
        b = min(bevel, x * 0.6, y * 0.6)
        ring = [(-x + b, -y), (x - b, -y), (x, -y + b), (x, y - b), (x - b, y), (-x + b, y), (-x, y - b), (-x, -y + b)]
        if cuts:  # extra points along the flat sides, for uneven faces
            more = []
            for i, a in enumerate(ring):
                c = ring[(i + 1) % 8]
                k = 4 if i % 2 == 0 else 1
                more += [(a[0] + (c[0] - a[0]) * t / k, a[1] + (c[1] - a[1]) * t / k) for t in range(k)]
            ring = more
        rows = [-z, -z + b] + [-z + b + (2 * z - 2 * b) * (i + 1) / (cuts + 1) for i in range(cuts)] + [z - b, z]
        rows = sorted(set(round(r, 5) for r in rows))
        vs = []
        for r in rows:
            shrink = 1 - (b / max(x, y)) if abs(abs(r) - z) < 1e-4 else 1
            vs += [(px * shrink, py * shrink, r) for px, py in ring]
        n = len(ring)
        fs = [(j * n + i, j * n + (i + 1) % n, (j + 1) * n + (i + 1) % n, (j + 1) * n + i) for j in range(len(rows) - 1) for i in range(n)]
        fs += [tuple(range(n))[::-1], tuple(range((len(rows) - 1) * n, len(rows) * n))]
        vs = np.array(vs)
        if rough:
            s = self.rng.randrange(9999)
            long = vs * np.array([1, 1, 0.25])
            vs[:, 0] += noise(long, 0.09, s) * rough * np.sign(vs[:, 0]) + noise(vs * [0, 0, 1], 0.8, s + 1) * rough * 1.5
            vs[:, 1] += noise(long, 0.09, s + 2) * rough * np.sign(vs[:, 1]) + noise(vs * [0, 0, 1], 0.8, s + 3) * rough * 1.5
        return self.add([m @ V(v) for v in vs], fs, kind, m)

    def rod(self, a, b, r, kind="iron", sides=10, r2=None):
        a, b = V(a), V(b)
        m = mathutils.Matrix.Translation(a) @ (b - a).to_track_quat("Z", "Y").to_matrix().to_4x4()
        long = (b - a).length
        r2 = r if r2 is None else r2
        vs = [m @ V((math.cos(i * math.tau / sides) * q, math.sin(i * math.tau / sides) * q, z)) for z, q in ((0, r), (long, r2)) for i in range(sides)]
        fs = [(i, (i + 1) % sides, sides + (i + 1) % sides, sides + i) for i in range(sides)] + [tuple(range(sides))[::-1], tuple(range(sides, 2 * sides))]
        return self.add(vs, fs, kind, m)

    def ring(self, at, axis, r, tube, kind="iron", n=28, k=8):
        q = V(axis).to_track_quat("Z", "Y").to_matrix().to_4x4()
        m = mathutils.Matrix.Translation(at) @ q
        vs, fs = [], []
        for i in range(n):
            a = i * math.tau / n
            for j in range(k):
                b = j * math.tau / k
                d = r + math.cos(b) * tube
                vs.append(m @ V((math.cos(a) * d, math.sin(a) * d, math.sin(b) * tube)))
                fs.append((i * k + j, ((i + 1) % n) * k + j, ((i + 1) % n) * k + (j + 1) % k, i * k + (j + 1) % k))
        return self.add(vs, fs, kind, smooth=True)

    def bolt(self, at, axis=(0, -1, 0), r=0.018):
        a = V(axis).normalized()
        self.rod(V(at) - a * 0.02, V(at) + a * 0.014, r, sides=6)

    def lathe(self, rows, kind="calcite", sides=40, at=(0, 0, 0), bend=None, flute=0.0):
        """rows: (z, radius). flute: how deep the drip channels down the sides are."""
        vs, fs = [], []
        s = self.rng.randrange(9999)
        z = np.array([r[0] for r in rows])
        for i, (h, r) in enumerate(rows):
            shift = bend(h) if bend else (0, 0)
            for j in range(sides):
                a = j * math.tau / sides
                ch = math.cos(a * 5 + s) * 0.5 + math.cos(a * 11 + s * 2) * 0.35 + math.cos(a * 17 + h * 2) * 0.15
                q = r * (1 + flute * ch)
                vs.append((at[0] + math.cos(a) * q + shift[0], at[1] + math.sin(a) * q + shift[1], at[2] + h))
                if i:
                    fs.append(((i - 1) * sides + j, (i - 1) * sides + (j + 1) % sides, i * sides + (j + 1) % sides, i * sides + j))
        up = z[-1] > z[0]
        first, last = tuple(range(sides)), tuple(range((len(rows) - 1) * sides, len(rows) * sides))
        if up:
            fs += [first[::-1], last]
        else:
            fs = [f[::-1] for f in fs] + [first, last[::-1]]
        return self.add(vs, fs, kind, smooth=True)

    def stone(self, at, size, kind="rock", squash=(1, 1, 0.7), voxel=None):
        """One broken stone: a ball cut flat by random planes, then roughened."""
        n = 3 if size > 0.22 else 2
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=n + (1 if size > 0.4 else 0), radius=1)
        o = bpy.context.object
        p = np.array([v.co for v in o.data.vertices])
        for _ in range(11):
            d = V((self.rng.gauss(0, 1), self.rng.gauss(0, 1), self.rng.gauss(0, 1))).normalized()
            cut = self.rng.uniform(0.52, 0.86)
            over = np.maximum(p @ np.array(d) - cut, 0)
            p -= over[:, None] * np.array(d) * 0.94
        p *= 1 + 0.05 * fbm(p, 0.6, self.rng.randrange(9999), 3)[:, None]
        rot = np.array(mathutils.Euler((self.rng.random() * 0.5, self.rng.random() * 0.5, self.rng.random() * 6.28)).to_matrix())
        p = (p * np.array(squash) * size) @ rot.T + np.array(at)
        fs = [tuple(f.vertices) for f in o.data.polygons]
        bpy.data.objects.remove(o)
        return self.add(p, fs, kind)

    def sheet(self, w, h, step, shape, kind="rock"):
        """A skin of rock: `shape` moves a flat grid (u across, v along; numpy arrays) to its place."""
        nx, ny = int(round(w / step)) + 1, int(round(h / step)) + 1
        u, v = np.meshgrid(np.linspace(-w / 2, w / 2, nx), np.linspace(0, h, ny))
        p = shape(u.ravel(), v.ravel())
        fs = [(j * nx + i, j * nx + i + 1, (j + 1) * nx + i + 1, (j + 1) * nx + i) for j in range(ny - 1) for i in range(nx - 1)]
        return self.add(p, fs, kind, smooth=True)

    def fuse(self, voxel, rough=0.0, size=0.3, only=None, kind="calcite"):
        """Melts parts into one skin (dripstone grown together)."""
        parts = only or self.objs
        rest = [o for o in self.objs if o not in parts]
        o = join(parts)
        m = o.modifiers.new("r", "REMESH")
        m.mode = "VOXEL"
        m.voxel_size = voxel
        s = o.modifiers.new("s", "SMOOTH")
        s.iterations = 3
        apply(o)
        me = o.data
        p = np.array([v.co for v in me.vertices])
        n = np.array([v.normal for v in me.vertices])
        if rough:
            p = p + n * (fbm(p, size, self.seed, 4) * rough)[:, None]
            me.vertices.foreach_set("co", p.ravel())
        me.materials.clear()
        me.materials.append(self.mat(kind))
        me.polygons.foreach_set("material_index", [0] * len(me.polygons))
        me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
        if "scan" not in me.uv_layers:
            me.uv_layers.new(name="scan")
        self.objs = rest + [o]
        return o


def apply(o):
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(o.evaluated_get(dg))
    o.modifiers.clear()
    o.data = me


def join(objs):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    return bpy.context.view_layer.objects.active


# --- The pieces.
def stal(k, height, radius, stems, up, ring=0.0, tip=0.012):
    """Dripstone. Each stem is its own cone; `up`: a stalagmite (rounded, stepped), else hanging (long and thin at the end)."""
    rng = k.rng
    for i in range(stems):
        first = i == 0
        h = height * (1 if first else rng.uniform(0.35, 0.72))
        r = radius * (0.74 if stems > 1 else 1) * (1 if first else rng.uniform(0.4, 0.66))
        a = rng.random() * math.tau
        off = 0 if first else (radius - r) * rng.uniform(0.7, 0.98)
        rows, n = [], 46
        phase = rng.random() * 9
        lean = (rng.uniform(-0.05, 0.05), rng.uniform(-0.05, 0.05))
        for j in range(n + 1):
            t = j / n
            if up:
                q = r * (0.98 * (1 - t) ** 0.42 * 0.62 + 0.38 * math.exp(-t * 11)) * (1 + ring * math.sin(t * h * 24 + phase + math.sin(t * h * 7)))
                if t > 0.93:
                    q = max(q * (1 - ((t - 0.93) / 0.07) ** 2 * 0.75), tip)
                rows.append((t * h, max(q, tip)))
            else:
                q = r * (0.50 * (1 - t) ** 1.25 + 0.50 * math.exp(-t * 9)) * (1 + ring * math.sin(t * h * 17 + phase)) + tip * (1 - 0.3 * t)
                rows.append((height - t * h, q))
        k.lathe(rows, at=(math.cos(a) * off, math.sin(a) * off, 0), flute=0.05 if up else 0.09,
                bend=lambda z, l=lean: (l[0] * math.sin(z * 2.2), l[1] * math.sin(z * 1.7)))


def rocky(p, seed, big, blocks=0.10, size=0.75):
    """How far broken limestone stands out, metres: big swells, beds broken along slanting joints, ledges, small knobs."""
    warp = np.stack([fbm(p + 9.1 * k, 0.8, seed + 60 + k, 3) for k in range(3)], 1)
    q = p + warp * 0.22
    q = q @ np.array(mathutils.Euler((0.22, 0.15, 0.3)).to_matrix())
    _, crack, face = cells(q * np.array([0.62, 0.8, 1.7]), size, seed)
    _, c2, f2 = cells(q * np.array([1, 1, 1.5]), size * 0.31, seed + 50)
    _, c3, f3 = cells(q * np.array([1.1, 1, 1.9]), size * 0.12, seed + 51)
    broken = np.clip(noise(p, 0.55, seed + 71) * 1.6 + 0.35, 0, 1)  # crumbled in patches, whole between them
    out = fbm(p, 1.6, seed, 3) * big * 1.3 + face * blocks * 1.25 + f2 * blocks * 0.42 + f3 * blocks * 0.24 * broken
    open_ = np.clip(noise(p, 0.7, seed + 70) + 0.25, 0, 1)  # only some joints have opened
    out -= np.exp(-(crack / 0.05) ** 2) * blocks * 0.40 * open_
    out += fbm(q, 0.34, seed + 9, 5, True) * 0.036 + fbm(p, 0.09, seed + 12, 3) * 0.010
    return out


def solution(p, seed, depth=0.09, size=0.42):
    """Rock dissolved by water: smooth hollows with sharp rims (scallops)."""
    near, crack, _ = cells(p, size, seed)
    return np.clip(near, 0, 0.75) ** 2 * depth * 1.7 + fbm(p, 1.4, seed + 3, 3) * 0.12 + fbm(p, 0.16, seed + 5, 3) * 0.010


def wall(k, style, wide=2.6):
    def shape(u, v):
        t = v / 4.0
        x = u * (1 + 0.05 * np.sin(t * 5 + k.seed))
        # Leans out overhead into the ceiling and flares at the floor; nothing sticks out at head and shoulder height.
        out = 0.10 + 0.62 * np.clip((t - 0.62) / 0.38, 0, 1) ** 1.8 + 0.16 * np.clip(1 - t / 0.10, 0, 1) ** 1.5
        p = np.stack([x + k.seed * 3.1, np.zeros_like(u), v], 1)
        if style == "blocks":
            out = out + rocky(p, k.seed, 0.09, 0.15, 0.85)
        elif style == "beds":  # layers of limestone, some eaten back
            bed = v + 0.16 * fbm(p, 1.5, k.seed, 3) + u * 0.07
            tops, z = [], -0.6
            while z < 4.8:
                tops.append(z)
                z += k.rng.choice((0.09, 0.14, 0.22, 0.36, 0.55)) * k.rng.uniform(0.8, 1.2)
            tops = np.array(tops)
            layer = np.clip(np.searchsorted(tops, bed) - 1, 0, len(tops) - 2)
            ledges = np.array([k.rng.uniform(-0.5, 0.5) for _ in tops])
            into = bed - tops[layer]
            gone = np.clip(noise(p * [1, 1, 0.3], 0.8, k.seed + 30) + 0.35, 0, 1)
            t = np.clip(into / 0.05, 0, 1)
            out = out + (ledges[layer] * t + ledges[np.maximum(layer - 1, 0)] * (1 - t)) * 0.20
            out = out - 0.05 * np.exp(-(into / 0.022) ** 2) * gone + rocky(p, k.seed, 0.09, 0.07, 0.6)
        else:
            out = out + solution(p, k.seed) - 0.07
        side = np.clip((np.abs(u) / (np.abs(u).max()) - 0.80) / 0.20, 0, 1)
        out = out - side ** 2 * 0.36  # the sides sink into the rock, so neighbours never show an edge
        return np.stack([x, 0.06 - out, v], 1)
    k.sheet(wide, 4.0, 0.024, shape)


def pillar(k):
    """Rounds off a corner of rock that sticks out into the cave: a rough half column, its back in the rock."""
    def shape(u, v):
        t = v / 4.0
        a = u / 0.62  # round the column, radians
        p = np.stack([np.sin(a) * 0.62 + 40, -np.cos(a) * 0.62, v], 1)
        r = 0.42 + 0.50 * np.clip((t - 0.62) / 0.38, 0, 1) ** 1.8 + 0.18 * np.clip(1 - t / 0.10, 0, 1) ** 1.5 + rocky(p, k.seed, 0.07, 0.11, 0.75)
        return np.stack([np.sin(a) * r, 0.30 - np.cos(a) * r, v], 1)
    k.sheet(2.5, 4.0, 0.024, shape)


def ceiling(k, style):
    size, drop = 3.4, 0.62

    def shape(u, v):
        w = v - size / 2
        far = np.sqrt(u ** 2 + w ** 2) / (size / 2)
        wob = 1 + 0.16 * noise(np.stack([u, w, 0 * u], 1), 0.9, k.seed)
        p = np.stack([u + k.seed * 2.3, w, 0 * u], 1)
        hang = 0.36 * np.clip(1.06 - (far * wob) ** 2.4, -2, 1)
        if style == "blocks":
            hang = hang + rocky(p, k.seed, 0.10, 0.16, 0.8)
        elif style == "domes":
            hang = hang + solution(p, k.seed, 0.26, 0.85) - 0.12
        else:  # a long crack with nubs of dripstone along it
            line = np.abs(w - 0.35 * np.sin(u * 1.4 + k.seed))
            hang = hang + rocky(p, k.seed, 0.09, 0.07, 0.6) - 0.10 * np.exp(-(line / 0.05) ** 2) + 0.07 * np.exp(-((line - 0.13) / 0.07) ** 2)
            hang = hang + 0.10 * np.exp(-(line / 0.16) ** 2) * np.clip(noise(p, 0.13, k.seed + 4), 0, 1) ** 1.5 * 2
        return np.stack([u, w, drop - np.maximum(hang, -0.25)], 1)
    o = k.sheet(size, size, 0.028, shape)
    for f in o.data.polygons:
        f.flip()


def straws(k):
    """Soda straws: thin hollow tubes of calcite in rows along a crack."""
    line = [(-0.55 + 1.1 * i / 26, 0.09 * math.sin(i * 0.5)) for i in range(27)]
    for x, y in line:
        if k.rng.random() < 0.15:
            continue
        for _ in range(k.rng.choice((1, 1, 2))):
            h = 0.06 + 0.44 * k.rng.random() ** 2.2
            q = V((x + k.rng.gauss(0, 0.03), y + k.rng.gauss(0, 0.05), 0))
            r = k.rng.uniform(0.004, 0.0065)
            k.lathe([(0.55, r * 3.2), (0.53, r * 1.8), (0.50, r * 1.1), (0.55 - h * 0.5, r), (0.55 - h, r * 0.9), (0.545 - h, r * 0.3)], sides=8, at=(q.x, q.y, 0))


def floor(k, style):
    size = 3.2
    lay = lambda u, v: None

    def height(p):
        far = np.sqrt(p[:, 0] ** 2 + p[:, 1] ** 2) / (size / 2)
        edge = np.clip((1 - far * (1 + 0.14 * noise(p, 0.7, k.seed))) / 0.3, 0, 1)
        h = 0.035 + 0.022 * fbm(p, 0.6, k.seed, 4)
        if style == "slab":
            _, crack, face = cells(p, 0.62, k.seed)
            h = 0.034 + face * 0.028 - np.clip(1 - crack / 0.09, 0, 1) * 0.03 + 0.008 * fbm(p, 0.12, k.seed, 3)
        return edge * h - (1 - edge) * 0.10

    def shape(u, v):
        p = np.stack([u, v - size / 2, 0 * u], 1)
        p[:, 2] = height(p * [1, 1, 0])
        return p
    k.sheet(size, size, 0.045, shape, "gravel" if style == "gravel" else "rock")
    for i in range(130 if style == "gravel" else 60):
        a, d = k.rng.random() * math.tau, size * 0.45 * math.sqrt(k.rng.random())
        r = 0.014 + 0.05 * k.rng.random() ** 3
        at = np.array([[math.cos(a) * d, math.sin(a) * d, 0.0]])
        k.stone((at[0, 0], at[0, 1], float(height(at)[0]) + r * 0.1), r, "rock")


def footing(k, big):
    """What has crumbled off a wall and lies along its foot: a bank of silt, blocks against the rock, smaller stones further out."""
    wide, deep = 2.4, 0.95

    def height(p):  # y 0 is the wall, the front (-Y) the cave
        out = -p[:, 1] / deep
        end = np.clip((1 - np.abs(p[:, 0]) / (wide / 2)) / 0.3, 0, 1)
        lie = (0.17 if big else 0.10) * np.clip(1 - out * (1.05 + 0.5 * noise(p * [1, 0, 0], 0.5, k.seed)), 0, 1) ** 1.6
        return (lie + 0.02 * fbm(p, 0.25, k.seed, 4) + 0.008) * np.minimum(1, end * 1.6) - (1 - np.minimum(1, end * 4) * np.clip((1.02 - out) / 0.2, 0, 1)) * 0.07

    def shape(u, v):
        p = np.stack([u, 0.10 - v, 0 * u], 1)
        p[:, 2] = height(p * [1, 1, 0])
        return p
    k.sheet(wide, deep + 0.10, 0.03, shape, "gravel")
    for f in k.objs[-1].data.polygons:
        f.flip()
    for i in range(170):
        x = k.rng.uniform(-1, 1) * wide * 0.47
        out = k.rng.random() ** 1.7
        r = (0.012 + (0.17 if big else 0.09) * k.rng.random() ** 5) * (1.15 - out * 0.7)
        if i < (7 if big else 4):
            r, out = k.rng.uniform(0.10, 0.21) * (1 if big else 0.7), k.rng.uniform(0.0, 0.3)
        at = np.array([[x, -out * deep * 0.95, 0.0]])
        k.stone((x, at[0, 1], max(0.0, float(height(at)[0])) + r * 0.25), r, "rock", (1, k.rng.uniform(0.65, 1), k.rng.uniform(0.45, 0.85)))


def pebbles(k, n, spread, big):
    """Loose stones on the open floor, in two or three clumps, with grit between them."""
    knots = [(k.rng.uniform(-1, 1) * spread * 0.5, k.rng.uniform(-1, 1) * spread * 0.5, k.rng.uniform(0.18, 0.42) * spread) for _ in range(3)]
    for i in range(n):
        x, y, s = knots[min(2, int(3 * k.rng.random() ** 1.5))]
        x, y = x + k.rng.gauss(0, s), y + k.rng.gauss(0, s)
        far = math.hypot(x, y)
        if far > spread:
            x, y = x * spread / far * 0.9, y * spread / far * 0.9
        r = 0.008 + big * k.rng.random() ** 4.5
        k.stone((x, y, r * 0.22), r, "rock", (1, k.rng.uniform(0.6, 1), k.rng.uniform(0.4, 0.8)))


def rimstone(k):
    """Rimstone dams: shallow terraces of calcite holding water, stepping down to the front."""
    def shape(u, v):
        w = v - 1.2
        p = np.stack([u, w, 0 * u], 1)
        slope = np.clip((w + 1.2) / 2.4, 0, 1)
        step = slope * 5 + 1.1 * noise(p, 0.8, k.seed) + 0.30 * noise(p, 0.23, k.seed + 1)
        lvl = np.floor(step)
        into = step - lvl
        t = np.clip(into / 0.22, 0, 1)
        h = 0.05 * (lvl + t * t * (3 - 2 * t)) + 0.035 * np.exp(-((into - 0.24) / 0.09) ** 2) + 0.004 * noise(p, 0.05, k.seed + 2)
        far = np.clip((1 - np.sqrt((u / 1.2) ** 2 + (w / 1.2) ** 2) * (1 + 0.1 * noise(p, 0.5, k.seed))) / 0.2, 0, 1)
        return np.stack([u, w, h * far - (1 - far) * 0.12], 1)
    k.sheet(2.4, 2.4, 0.02, shape, "calcite")


def breakdown(k, n, spread, big):
    """Blocks fallen from the ceiling, the biggest first, leaning on one another."""
    done = []
    for i in range(n):
        r = big * (1 if i == 0 else k.rng.uniform(0.2, 0.62))
        for _ in range(20):
            a, d = k.rng.random() * math.tau, 0 if i == 0 else k.rng.uniform(0.5, 1) * spread
            x, y = math.cos(a) * d, math.sin(a) * d
            if all(math.hypot(x - q[0], y - q[1]) > (r + q[2]) * 0.62 for q in done):
                break
        done.append((x, y, r))
        k.stone((x, y, r * 0.34), r, "rock", (1, k.rng.uniform(0.6, 0.95), k.rng.uniform(0.45, 0.72)))
    for i in range(n * 5):
        a, d = k.rng.random() * math.tau, spread * k.rng.uniform(0.5, 1.45)
        r = 0.02 + 0.07 * k.rng.random() ** 2
        k.stone((math.cos(a) * d, math.sin(a) * d, r * 0.3), r, "rock")


def drapery(k):
    """A curtain of flowstone against a wall: organ pipes above, folded sheets below."""
    for i in range(9):
        x = -0.56 + 1.12 * i / 8 + k.rng.uniform(-0.04, 0.04)
        long = k.rng.uniform(2.1, 3.15)
        r = k.rng.uniform(0.09, 0.17)
        rows = [(3.2 - long * t / 30, r * (0.55 + 0.45 * math.sin(min(t / 30 * 1.9, 1.57)) if t < 24 else max(0.06, 1 - ((t - 24) / 6) ** 2))) for t in range(31)]
        k.lathe(rows, at=(x, 0.12 + k.rng.uniform(-0.05, 0.04), 0), sides=24, flute=0.05)
    for i in range(12):
        x = -0.58 + 1.16 * i / 11
        k.lathe([(3.2 - (2.4 - 1.3 * abs(x)) * t / 10, 0.10 * (1 - 0.35 * t / 10)) for t in range(11)], at=(x, 0.15, 0), sides=16)
    for i in range(7):
        x = -0.5 + 1.0 * i / 6 + k.rng.uniform(-0.06, 0.06)
        k.lathe([(0.9 * (1 - (t / 12)) ** 1.6, 0.07 + 0.28 * (t / 12) ** 1.8) for t in range(13)][::-1], at=(x, 0.12, 0), sides=24)
    o = k.fuse(0.022, 0.018, 0.25)
    p = np.array([v.co for v in o.data.vertices])
    p[:, 1] += 0.035 * np.sin(p[:, 0] * 26 + 2.2 * noise(p * [1, 0, 1], 0.6, 3)) * np.clip((2.6 - p[:, 2]) / 1.2, 0, 1)
    p[:, 1] = np.minimum(p[:, 1], 0.21)
    o.data.vertices.foreach_set("co", p.ravel())


def guano(k):
    def shape(u, v):
        w = v - 0.55
        far = np.sqrt((u / 0.6) ** 2 + (w / 0.55) ** 2)
        p = np.stack([u, w, 0 * u], 1)
        h = 0.22 * np.exp(-(far * 1.5) ** 2) * (1 + 0.35 * noise(p, 0.2, 5)) + 0.014 * fbm(p, 0.07, 4, 4, True) - 0.03 * np.clip(far - 0.75, 0, 1) * 4
        return np.stack([u, w, h], 1)
    k.sheet(1.2, 1.1, 0.014, shape, "soil")
    for i in range(80):
        a, d = k.rng.random() * math.tau, 0.62 * math.sqrt(k.rng.random())
        k.stone((math.cos(a) * d, math.sin(a) * d * 0.9, 0.22 * math.exp(-(d / 0.6 * 1.5) ** 2) - 0.004), k.rng.uniform(0.006, 0.02), "soil")


def crystal(k, at, way, long, r, kind="crystal"):
    way = V(way).normalized()
    m = mathutils.Matrix.Translation(at) @ way.to_track_quat("Z", "Y").to_matrix().to_4x4()
    q = [k.rng.uniform(0.8, 1.15) for _ in range(6)]
    ring = [V((math.cos(i * math.pi / 3) * r * q[i], math.sin(i * math.pi / 3) * r * q[i], 0)) for i in range(6)]
    tip = V((r * k.rng.uniform(-0.3, 0.3), r * k.rng.uniform(-0.3, 0.3), long))
    vs = [m @ V((p.x * 0.8, p.y * 0.8, -0.03)) for p in ring] + [m @ V((p.x, p.y, long * k.rng.uniform(0.70, 0.84))) for p in ring] + [m @ tip]
    fs = [(i, (i + 1) % 6, 6 + (i + 1) % 6, 6 + i) for i in range(6)] + [(6 + i, 6 + (i + 1) % 6, 12) for i in range(6)]
    k.add(vs, fs, kind, m)


def ore(k):
    def shape(u, v):
        w = v - 0.26
        far = np.sqrt(u ** 2 + w ** 2) / 0.26
        p = np.stack([u, 0 * u, w], 1)
        _, crack, face = cells(p, 0.11, 8)
        out = 0.075 * np.clip(1.1 - far ** 2, -1, 1) + face * 0.035 - np.clip(1 - crack / 0.12, 0, 1) * 0.012
        return np.stack([u, 0.06 - out, w + 0.26], 1)
    k.sheet(0.52, 0.52, 0.009, shape, "rock")
    for i in range(46):
        x = k.rng.uniform(-0.19, 0.19)
        z = 0.26 + x * 0.55 + k.rng.gauss(0, 0.035)
        s = k.rng.uniform(0.010, 0.03)
        k.box((s, s, s * k.rng.uniform(0.7, 1.5)), (x, -0.045 + abs(x) * 0.13, z), [k.rng.uniform(0, 90) for _ in range(3)], "ore", 0.001)


def beam(k, a, b, w, d, kind="wood", rough=0.006):
    a, b = V(a), V(b)
    e = (b - a).to_track_quat("Z", "Y").to_euler()
    return k.box((w, d, (b - a).length), (a + b) / 2, [math.degrees(x) for x in e], kind, 0.018, rough, max(6, int((b - a).length * 9)))


def timber(k, broken):
    lean = 0.10 if broken else 0
    top = 3.28 if not broken else 3.0
    beam(k, (-1.18 - lean, 0, 0), (-1.02 + lean, 0.02, top), 0.24, 0.26)
    beam(k, (1.18, 0.05 * lean, 0), (1.02 + lean, 0, top), 0.25, 0.24)
    if broken:  # the cap has split in the middle and hangs
        beam(k, (-1.4, 0, 3.16), (0.10, 0.03, 2.72), 0.25, 0.28)
        beam(k, (1.4, 0, 3.12), (0.02, -0.05, 2.80), 0.25, 0.27)
        for i in range(16):
            x = 0.06 + k.rng.uniform(-0.05, 0.05)
            a = V((x, k.rng.uniform(-0.12, 0.12), 2.76 + k.rng.uniform(-0.1, 0.1)))
            k.rod(a, a + V((k.rng.choice((-1, 1)) * k.rng.uniform(0.12, 0.34), k.rng.uniform(-0.04, 0.04), k.rng.uniform(-0.12, 0.05))), 0.014, "wood", 5, 0.002)
    else:
        beam(k, (-1.4, 0, 3.41), (1.4, 0, 3.41), 0.26, 0.28)
    for s in ((-1, 1) if not broken else (-1,)):
        beam(k, (s * 1.05, 0, 2.5), (s * 0.5, 0, 3.27 - 0.25 * lean * 10 * 0.3), 0.13, 0.14)
        for z in (2.62, 3.12):
            k.bolt((s * (1.05 - (z - 2.5) * 0.7), -0.075, z), r=0.02)
    for i in range(7 if not broken else 4):  # lagging boards over the cap
        x = -1.15 + 2.3 * i / 6 + k.rng.uniform(-0.05, 0.05)
        k.box((0.24, 0.05, 0.42 if not broken else 0.52), (x, 0, 3.565 if not broken else 3.27 - 0.42 * (1 - abs(x) / 1.4)), (90, 0, k.rng.uniform(-6, 6)), "wood", 0.006, 0.004, 5)
    for s in (-1, 1):  # wedges, iron dogs, a footing stone
        k.box((0.05, 0.12, 0.26), (s * 1.0, 0, top - 0.02), (0, 80 * s, 0), "wood", 0.004, 0.002, 2)
        k.rod((s * 1.05, -0.145, top - 0.22), (s * 1.12, -0.155, top + 0.10), 0.012)
        k.bolt((s * 1.05, -0.14, top - 0.22))
        k.bolt((s * 1.12, -0.145, top + 0.10))
        for _ in range(7):
            k.stone((s * 1.17 + k.rng.uniform(-0.22, 0.22), k.rng.uniform(-0.18, 0.18), 0.02), k.rng.uniform(0.03, 0.09), "rock")


def rail(k, path, gauge=0.6):
    """Two rails along a path (points in the plan), I-shaped, with a worn bright head."""
    shape = [(-0.032, 0), (0.032, 0), (0.032, 0.007), (0.006, 0.014), (0.006, 0.044), (0.017, 0.05), (0.017, 0.064), (-0.017, 0.064), (-0.017, 0.05), (-0.006, 0.044), (-0.006, 0.014), (-0.032, 0.007)]
    for s in (-1, 1):
        vs, fs = [], []
        for i, p in enumerate(path):
            a, b = path[max(i - 1, 0)], path[min(i + 1, len(path) - 1)]
            d = V((b[0] - a[0], b[1] - a[1], 0)).normalized()
            n = V((d.y, -d.x, 0))
            for x, z in shape:
                vs.append(V((p[0], p[1], 0.055 + z)) + n * (s * gauge / 2 + x))
        m = len(shape)
        for i in range(len(path) - 1):
            fs += [(i * m + j, i * m + (j + 1) % m, (i + 1) * m + (j + 1) % m, (i + 1) * m + j) for j in range(m)]
        fs += [tuple(range(m))[::-1], tuple(range((len(path) - 1) * m, len(path) * m))]
        fs = [f[::-1] for f in fs]
        k.add(vs, fs, "rail")


def sleeper(k, at, yaw, long=1.05):
    m = mathutils.Matrix.Translation((at[0], at[1], 0.02)) @ mathutils.Euler((0, 0, math.radians(yaw))).to_matrix().to_4x4()
    k.box((0.075, 0.17 * k.rng.uniform(0.9, 1.1), long), m.translation, (0, 90, yaw), "wood", 0.012, 0.006, 8)
    for s in (-1, 1):
        for t in (-0.045, 0.045):
            k.box((0.024, 0.024, 0.02), m @ V((s * 0.3 + t, t * 0.6, 0.066)), (0, 0, yaw), "iron", 0.003)


def ballast(k, w, h, n, keep=lambda x, y: True):
    for _ in range(n):
        x, y = k.rng.uniform(-w / 2, w / 2), k.rng.uniform(-h / 2, h / 2)
        if keep(x, y):
            k.stone((x, y, 0.004), k.rng.uniform(0.014, 0.036), "rock")


def bend_path(r, x0, y0, a0, a1, n=14):
    return [(x0 + math.cos(math.radians(a0 + (a1 - a0) * i / n)) * r, y0 + math.sin(math.radians(a0 + (a1 - a0) * i / n)) * r) for i in range(n + 1)]


def rails(k, kind):
    if kind == "straight":
        rail(k, [(0, -0.75), (0, 0), (0, 0.75)])
        for y in (-0.5, 0, 0.5):
            sleeper(k, (k.rng.uniform(-0.02, 0.02), y), k.rng.uniform(-3, 3))
        ballast(k, 0.95, 1.45, 110)
    elif kind == "curve":
        c = (-0.725, -0.725)
        path = bend_path(0.725, *c, 0, 90)
        rail(k, path)
        for a in (12, 45, 78):
            sleeper(k, (c[0] + math.cos(math.radians(a)) * 0.725, c[1] + math.sin(math.radians(a)) * 0.725), a, 0.95)
        ballast(k, 1.4, 1.4, 130, lambda x, y: 0.3 < math.hypot(x - c[0], y - c[1]) < 1.15)
    elif kind == "switch":
        rail(k, [(-0.2, -0.92), (-0.2, 0.92)])
        rail(k, [(-0.2 + 0.62 * (i / 14) ** 2, -0.92 + 1.84 * i / 14) for i in range(15)])
        for i, y in enumerate((-0.78, -0.4, -0.02, 0.36, 0.74)):
            sleeper(k, (-0.2 + 0.05 * i, y), 0, 1.0 + 0.10 * i)
        k.box((0.16, 0.16, 0.10), (-0.70, -0.62, 0.10), kind="iron")
        k.rod((-0.70, -0.62, 0.12), (-0.77, -0.62, 0.72), 0.014)
        k.stone((-0.775, -0.62, 0.75), 0.035, "iron", (1, 1, 1))
        k.rod((-0.70, -0.62, 0.10), (0.1, -0.62, 0.075), 0.011)
        ballast(k, 1.5, 1.8, 130)
    else:
        rail(k, [(0, -0.325), (0, 0.02)])
        sleeper(k, (0, -0.2), 0)
        for x in (-0.3, 0.3):
            beam(k, (x, 0.10, 0), (x, 0.10, 0.40), 0.14, 0.14)
            beam(k, (x, 0.32, 0.02), (x, 0.13, 0.33), 0.09, 0.10)
            k.box((0.05, 0.008, 0.36), (x, 0.025, 0.22), kind="iron", bevel=0.002)
        beam(k, (-0.56, 0.02, 0.30), (0.56, 0.02, 0.30), 0.18, 0.14)
        for x in (-0.3, 0.3):
            k.bolt((x, -0.055, 0.30), r=0.022)
        ballast(k, 1.0, 0.6, 40)


def cart(k, off):
    bent = 0.05 if off else 0
    lo, hi, y0, y1 = 0.27, 0.43, 0.46, 0.60
    bottom = [V((-lo, -y0, 0.40)), V((lo, -y0, 0.40)), V((lo, y0, 0.40)), V((-lo, y0, 0.40))]
    top = [V((-hi - bent, -y1, 0.92)), V((hi, -y1 - bent, 0.92 - bent)), V((hi, y1, 0.92)), V((-hi, y1, 0.92))]

    def plate(q, out, dent):
        n = 14
        c = sum(q, V()) / 4
        nrm = (q[1] - q[0]).cross(q[3] - q[0]).normalized()
        pts = [[q[0].lerp(q[1], i / n).lerp(q[3].lerp(q[2], i / n), j / n) for i in range(n + 1)] for j in range(n + 1)]
        flat = np.array([p for r in pts for p in r])
        push = noise(flat, 0.22, k.seed + len(k.objs)) * dent
        a = [V(p) + nrm * h for p, h in zip(flat, push)]
        b = [p - nrm * 0.012 for p in a]
        m = n + 1
        fs = [(j * m + i, j * m + i + 1, (j + 1) * m + i + 1, (j + 1) * m + i) for j in range(n) for i in range(n)]
        fs = fs + [tuple(x + m * m for x in f[::-1]) for f in fs]
        for i in range(n):
            for e0, e1 in ((i, i + 1), (n * m + i + 1, n * m + i), ((i + 1) * m, i * m), (i * m + n, (i + 1) * m + n)):
                fs.append((e0, e0 + m * m, e1 + m * m, e1))
        k.add(a + b, fs, "iron")
    for i in range(4):
        j = (i + 1) % 4
        plate([bottom[i], bottom[j], top[j], top[i]], 1, 0.02 if off else 0.007)
        k.rod(top[i], top[j], 0.018)
        k.box((0.035, 0.035, (top[i] - bottom[i]).length), (top[i] + bottom[i]) / 2, [math.degrees(x) for x in (top[i] - bottom[i]).to_track_quat("Z", "Y").to_euler()], "iron", 0.004)
        for t in range(1, 8):
            for h in (0.06, 0.94):
                p = bottom[i].lerp(bottom[j], t / 8).lerp(top[i].lerp(top[j], t / 8), h)
                n = (bottom[j] - bottom[i]).cross(top[i] - bottom[i]).normalized()
                k.rod(p, p + n * 0.012, 0.011, sides=6)
    plate([bottom[3], bottom[2], bottom[1], bottom[0]], 1, 0.004)
    for x in (-0.21, 0.21):
        k.box((0.07, 0.09, 1.28), (x, 0, 0.33), (90, 0, 0), "iron", 0.006)
    for y in (-0.40, 0.40):
        k.rod((-0.36, y, 0.16), (0.36, y, 0.16), 0.022)
        for x in (-0.30, 0.30):
            s = 1 if x > 0 else -1
            k.rod((x - 0.022, y, 0.16), (x + 0.022, y, 0.16), 0.14, sides=26)
            k.rod((x - s * 0.030, y, 0.16), (x - s * 0.018, y, 0.16), 0.165, sides=26)
            k.rod((x + s * 0.02, y, 0.16), (x + s * 0.05, y, 0.16), 0.045)
            k.box((0.09, 0.11, 0.16), (x * 0.72, y, 0.24), kind="iron", bevel=0.01)
    for s in (-1, 1):
        k.box((0.16, 0.05, 0.10), (0, s * 0.655, 0.33), kind="iron")
        k.ring((0, s * 0.69, 0.31), (1, 0, 0), 0.035, 0.009, n=16, k=6)
    if not off:
        for i in range(70):
            x, y = k.rng.uniform(-0.36, 0.36), k.rng.uniform(-0.52, 0.52)
            z = 0.80 + 0.17 * (1 - (x / 0.42) ** 2) * (1 - (y / 0.6) ** 2)
            k.stone((x, y, z), k.rng.uniform(0.05, 0.11), "rock")
    if off:
        turn = mathutils.Matrix.Translation((0.02, 0, 0.0)) @ mathutils.Euler((math.radians(6), math.radians(24), math.radians(9))).to_matrix().to_4x4()
        for o in k.objs:
            o.data.transform(turn)
        low = min(v.co.z for o in k.objs for v in o.data.vertices)
        for o in k.objs:
            o.data.transform(mathutils.Matrix.Translation((0, 0, -low - 0.02)))
        for i in range(34):
            k.stone((0.36 + abs(k.rng.gauss(0, 0.14)), k.rng.gauss(0, 0.26), k.rng.uniform(0.0, 0.10)), k.rng.uniform(0.03, 0.10), "rock")


def rubble(k):
    top, foot = 2.5, 1.12
    side = lambda z: foot * (1 - (z / top)) ** 0.72 + 0.04
    k.lathe([(top * t / 16, side(top * t / 16) * 0.86) for t in range(17)], "gravel", 26, flute=0.10)
    for i in range(230):
        z = top * (i / 230) ** 1.35
        a = k.rng.random() * math.tau
        d = side(z) * k.rng.uniform(0.80, 0.98)
        size = 0.36 if i % 13 == 0 else k.rng.uniform(0.07, 0.20)
        k.stone((math.cos(a) * min(d, 1.2 - size * 0.8), math.sin(a) * min(d, 1.2 - size * 0.8), z + size * 0.1), size, "rock", (1, 0.85, 0.6))
    for i in range(70):
        a, d = k.rng.random() * math.tau, 1.0 + 0.2 * k.rng.random()
        k.stone((math.cos(a) * d, math.sin(a) * d, 0.02), k.rng.uniform(0.02, 0.07), "rock")
    for a, b, w in (((-0.9, -0.6, 0.2), (0.3, -0.75, 1.9), 0.2), ((0.8, -0.3, 0.6), (0.1, 0.3, 2.6), 0.18), ((-0.4, -0.95, 0.35), (0.95, -0.55, 0.9), 0.16)):
        beam(k, a, b, w, w)
        for _ in range(8):
            q = V(b) + V([k.rng.uniform(-w, w) * 0.35 for _ in range(3)])
            k.rod(q, q + (V(b) - V(a)).normalized() * k.rng.uniform(0.08, 0.26), 0.02, "wood", 5, 0.002)


def headframe(k):
    H = 6.9
    for sx in (-1, 1):
        for sy in (-1, 1):
            beam(k, (sx * 1.9, sy * 1.9, 0), (sx * 0.62, sy * 0.62, H), 0.24, 0.24)
    lvl = lambda z: 1.9 - 1.28 * z / H
    for z in (1.5, 3.3, 5.0, 6.5):
        r = lvl(z)
        for s in (-1, 1):
            beam(k, (-r - 0.12, s * (r + 0.02), z), (r + 0.12, s * (r + 0.02), z), 0.17, 0.17)
            beam(k, (s * (r + 0.02), -r - 0.12, z + 0.17), (s * (r + 0.02), r + 0.12, z + 0.17), 0.17, 0.17)
    for z0, z1 in ((0.1, 1.5), (1.6, 3.3), (3.4, 5.0), (5.1, 6.5)):
        a, b = lvl(z0), lvl(z1)
        for s in (-1, 1):
            f = 1 if (z0 // 1.6) % 2 else -1
            beam(k, (-a * f, s * (a + 0.10), z0), (b * f, s * (b + 0.10), z1), 0.11, 0.09)
            beam(k, (s * (a + 0.10), a * f, z0), (s * (b + 0.10), -b * f, z1), 0.11, 0.09)
    for s in (-1, 1):
        beam(k, (s * 0.24, -0.95, H + 0.08), (s * 0.24, 0.95, H + 0.08), 0.18, 0.22)
        beam(k, (s * 0.24, 0, H + 0.1), (s * 0.24, 0, H + 0.5), 0.14, 0.16)
    k.ring((0, 0, H + 0.30), (1, 0, 0), 0.50, 0.035, n=44)
    k.ring((0, 0, H + 0.30), (1, 0, 0), 0.10, 0.04)
    for i in range(8):
        a = i * math.pi / 4
        k.rod((0, math.cos(a) * 0.1, H + 0.30 + math.sin(a) * 0.1), (0, math.cos(a) * 0.49, H + 0.30 + math.sin(a) * 0.49), 0.018)
    k.rod((-0.36, 0, H + 0.30), (0.36, 0, H + 0.30), 0.035)
    k.rod((0, -0.5, H + 0.30), (0, -0.5, 0.3), 0.011)
    k.rod((0, 0.5, H + 0.36), (0, 2.05, 0.3), 0.011)
    for i in range(3):  # the shaft's collar
        z = 0.12 + 0.22 * i
        for s in (-1, 1):
            beam(k, (-1.25, s * 1.05, z), (1.25, s * 1.05, z), 0.20, 0.20)
            beam(k, (s * 1.05, -1.25, z + 0.10), (s * 1.05, 1.25, z + 0.10), 0.20, 0.20)
    for i in range(9):
        if 2 < i < 6:
            continue
        k.box((0.22, 0.05, 1.95), (-0.94 + 0.235 * i, 0, 0.72), (90, 0, 0), "wood", 0.006, 0.004, 8)
    for z in np.arange(0.5, 6.6, 0.32):
        r = lvl(z)
        k.rod((r - 0.55, -r - 0.17, z), (r - 0.12, -r - 0.17, z), 0.016, "wood", 8)
    for s in (-0.55, -0.12):
        k.rod((lvl(0) + s, -lvl(0) - 0.16, 0), (lvl(6.7) + s, -lvl(6.7) - 0.16, 6.7), 0.028, "wood", 8)


def vent(k):
    for i in range(9):
        z = 0.10 + 0.19 * i
        for s in (-1, 1):
            if i % 2:
                beam(k, (-1.18, s * 0.92, z), (1.18, s * 0.92, z), 0.19, 0.20)
            else:
                beam(k, (s * 0.92, -1.18, z), (s * 0.92, 1.18, z), 0.19, 0.20)
    for x in np.linspace(-0.8, 0.8, 9):
        k.box((0.035, 0.06, 1.95), (x, 0, 1.76), (90, 0, 0), "iron", 0.004)
    for y in (-0.6, 0, 0.6):
        k.box((0.03, 0.06, 1.95), (0, y, 1.73), (0, 90, 0), "iron", 0.004)
    k.box((1.5, 1.5, 0.05), (0, 0, 0.05), kind="dark")
    for i in range(50):
        a = k.rng.random() * math.tau
        k.stone((math.cos(a) * 1.1, math.sin(a) * 1.1, 0.02), k.rng.uniform(0.04, 0.13), "rock")


def lantern(k):
    k.rod((0, 0, 0.36), (0, 0, 0.42), 0.006)
    for i in range(3):
        k.ring((0, 0, 0.39 - i * 0.022), (i % 2, 1 - i % 2, 0), 0.013, 0.003, n=12, k=5)
    k.ring((0, 0, 0.32), (0, 1, 0), 0.035, 0.004, "brass", 18, 6)
    k.lathe([(0.24, 0.085), (0.255, 0.08), (0.285, 0.045), (0.31, 0.022), (0.32, 0.012)], "brass", 24)
    k.lathe([(0.0, 0.09), (0.015, 0.095), (0.055, 0.092), (0.07, 0.07), (0.08, 0.05)], "brass", 24)
    k.lathe([(0.075, 0.045), (0.10, 0.062), (0.16, 0.068), (0.22, 0.055), (0.245, 0.045)], "glow", 24)
    for i in range(6):
        a = i * math.pi / 3
        k.rod((math.cos(a) * 0.082, math.sin(a) * 0.082, 0.06), (math.cos(a) * 0.078, math.sin(a) * 0.078, 0.25), 0.0045, "iron", 6)
    for z in (0.12, 0.19):
        k.ring((0, 0, z), (0, 0, 1), 0.083, 0.004, n=24, k=5)


# name: (seed, bake size as a share of `size`, maker, melt parts together at this voxel size or 0, skin roughness)
KIT = {
    "Cave_Wall_A": (3, 1, lambda k: wall(k, "blocks"), 0, 0), "Cave_Wall_B": (5, 1, lambda k: wall(k, "beds"), 0, 0), "Cave_Wall_C": (8, 1, lambda k: wall(k, "water"), 0, 0),
    "Cave_Wall_Corner": (22, 1, pillar, 0, 0),
    "Cave_Ceiling_A": (13, 1, lambda k: ceiling(k, "blocks"), 0, 0), "Cave_Ceiling_B": (21, 1, lambda k: ceiling(k, "domes"), 0, 0), "Cave_Ceiling_C": (34, 1, lambda k: ceiling(k, "crack"), 0, 0),
    "Cave_Floor_A": (6, 1, lambda k: floor(k, "slab"), 0, 0), "Cave_Floor_B": (9, 1, lambda k: floor(k, "gravel"), 0, 0),
    "Cave_Foot_A": (17, 1, lambda k: footing(k, True), 0, 0), "Cave_Foot_B": (18, 1, lambda k: footing(k, False), 0, 0),
    "Cave_Pebbles_A": (19, .5, lambda k: pebbles(k, 150, 0.85, 0.075), 0, 0), "Cave_Pebbles_B": (20, .5, lambda k: pebbles(k, 90, 0.60, 0.13), 0, 0),
    "Cave_Rimstone": (4, 1, rimstone, 0, 0), "Cave_Straws": (12, .5, straws, 0, 0),
    "Cave_Breakdown_A": (15, 1, lambda k: breakdown(k, 7, 0.62, 0.62), 0, 0), "Cave_Breakdown_B": (16, .5, lambda k: breakdown(k, 6, 0.40, 0.34), 0, 0),
    "Cave_Stalactite_S": (1, .5, lambda k: stal(k, 0.75, 0.14, 2, False, 0.05), 0.0065, 0.004), "Cave_Stalactite_M": (2, .5, lambda k: stal(k, 1.35, 0.24, 4, False, 0.05), 0.011, 0.008), "Cave_Stalactite_L": (3, 1, lambda k: stal(k, 2.05, 0.39, 9, False, 0.05), 0.015, 0.013),
    "Cave_Stalagmite_S": (4, .5, lambda k: stal(k, 0.70, 0.17, 2, True, 0.07), 0.009, 0.005), "Cave_Stalagmite_M": (5, .5, lambda k: stal(k, 1.45, 0.28, 3, True, 0.08), 0.013, 0.010), "Cave_Stalagmite_L": (6, 1, lambda k: stal(k, 2.25, 0.42, 5, True, 0.08), 0.019, 0.016),
    "Cave_Flowstone_Column": (7, 1, None, 0.022, 0.020), "Cave_Flowstone_Drapery": (8, 1, drapery, 0, 0),
    "Cave_Guano_Mound": (9, .5, guano, 0, 0), "Cave_Ore_Glint": (10, .5, ore, 0, 0), "Cave_Crystal_Cluster": (11, .5, None, 0, 0),
    "Mine_TimberSet_Intact": (31, 1, lambda k: timber(k, False), 0, 0), "Mine_TimberSet_Damaged": (32, 1, lambda k: timber(k, True), 0, 0),
    "Mine_Rail_Straight": (33, .5, lambda k: rails(k, "straight"), 0, 0), "Mine_Rail_Curve": (34, .5, lambda k: rails(k, "curve"), 0, 0), "Mine_Rail_Switch": (35, 1, lambda k: rails(k, "switch"), 0, 0), "Mine_Rail_End": (36, .5, lambda k: rails(k, "end"), 0, 0),
    "Mine_Cart_Intact": (37, 1, lambda k: cart(k, False), 0, 0), "Mine_Cart_Derailed": (38, 1, lambda k: cart(k, True), 0, 0), "Mine_Collapse_RubbleCone": (39, 1, rubble, 0, 0),
    "Mine_Headframe": (40, 1, headframe, 0, 0), "Mine_VentShaft_Collar": (41, 1, vent, 0, 0), "Mine_Lantern_Hanging": (42, .25, lantern, 0, 0),
}


def column(k):
    stal(k, 2.3, 0.44, 5, True, 0.08)
    for o in list(k.objs):
        pass
    n = len(k.objs)
    stal(k, 2.6, 0.42, 6, False, 0.05)
    for o in k.objs[n:]:
        o.data.transform(mathutils.Matrix.Translation((0, 0, 1.4)))
    k.lathe([(4.0 * t / 30, 0.17 + 0.06 * math.cos(t / 30 * math.tau)) for t in range(31)], sides=30, flute=0.10)


def quartz(k):
    k.stone((0, 0, 0.03), 0.17, "rock", (1, 1, 0.4))
    crystal(k, (0, 0, 0.02), (0.05, 0, 1), 0.60, 0.055)
    for i in range(17):
        a = i * 2.4
        out = 0.25 + 0.75 * i / 17
        crystal(k, (math.cos(a) * 0.09 * out, math.sin(a) * 0.09 * out, 0.03), (math.cos(a) * out, math.sin(a) * out, 0.95), k.rng.uniform(0.16, 0.42) * (1.1 - 0.5 * i / 17), k.rng.uniform(0.018, 0.04))


KIT["Cave_Flowstone_Column"] = (7, 1, column, 0.022, 0.020)
KIT["Cave_Crystal_Cluster"] = (11, .5, quartz, 0, 0)


# --- Painting.
def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def paint(m, kind, N, big):
    n = N(m)
    bsdf = next(x for x in n.n if x.type == "BSDF_PRINCIPLED")
    where = n.add("ShaderNodeTexCoord").outputs["Object"]
    geo = n.add("ShaderNodeNewGeometry")
    flat = n.add("ShaderNodeUVMap", uv_map="scan").outputs[0]
    boxed = kind not in ("wood", "iron", "rail", "brass", "ore")

    def scan(name, what, turn=0.0, scale=1.0):
        img = bpy.data.images.load(scan_file(name, what), check_existing=True)
        img.colorspace_settings.name = "sRGB" if what == "color" else "Non-Color"
        tex = n.add("ShaderNodeTexImage", image=img, projection="BOX" if boxed else "FLAT", projection_blend=0.3 if boxed else 0.0)
        mp = n.add("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (scale / SCANS[name][1],) * 3
        mp.inputs["Rotation"].default_value = (0, 0, turn)
        n.link(where if boxed else flat, mp.inputs[0])
        n.link(mp.outputs[0], tex.inputs[0])
        return tex.outputs[0]

    def cloud(size, detail=6.0, rough=0.6):
        x = n.add("ShaderNodeTexNoise", Scale=1.0 / size, Detail=detail, Roughness=rough)
        n.link(where, x.inputs["Vector"])
        return x.outputs[0]
    ao = n.add("ShaderNodeAmbientOcclusion", samples=8)
    ao.inputs["Distance"].default_value = 0.30 if big > 1.5 else 0.12
    hollow = n.ramp(ao.outputs["AO"], 0.2, 0.9, 1.0, 0.0)
    nz = n.add("ShaderNodeSeparateXYZ")
    n.link(geo.outputs["Normal"], nz.inputs[0])
    up = n.ramp(nz.outputs[2], 0.25, 0.85)
    metal, depth, glow = 0.0, 0.02, None
    if kind == "rock":
        base = n.mix(0.32, scan("rock_boulder_dry", "color"), (0.30, 0.275, 0.24))
        other = n.mix(1.0, scan("Rock030", "color", 0.6), (2.0, 1.95, 1.85), "MULTIPLY")
        patch = n.ramp(cloud(0.9, 7), 0.44, 0.58)
        base = n.mix(patch, base, other)
        base = n.mix(1.0, base, n.mix(n.ramp(scan("rock_boulder_dry", "height"), 0.25, 0.75), (0.62, 0.60, 0.58), (1.18, 1.16, 1.12)), "MULTIPLY")
        base = n.mix(n.math("MULTIPLY", n.ramp(cloud(0.5, 9, 0.7), 0.55, 0.72), 0.42), base, (0.36, 0.22, 0.115))  # iron stains
        streak = n.add("ShaderNodeMapping")
        streak.inputs["Scale"].default_value = (7.0, 7.0, 0.55)
        n.link(where, streak.inputs[0])
        run = n.add("ShaderNodeTexNoise", Scale=1.0, Detail=5.0)
        n.link(streak.outputs[0], run.inputs["Vector"])
        base = n.mix(n.math("MULTIPLY", n.ramp(run.outputs[0], 0.55, 0.70), 0.5), base, (0.075, 0.066, 0.058))  # seep marks
        base = n.mix(n.math("MULTIPLY", up, 0.45), base, (0.20, 0.155, 0.11))  # silt lies on what faces up
        base = n.mix(n.math("MULTIPLY", hollow, 0.72), base, (0.055, 0.045, 0.036))
        # Thin pale skins of lime where water has run a long time, broken up by the rock's own grain.
        film = n.math("MULTIPLY", n.ramp(run.outputs[0], 0.30, 0.42, 1.0, 0.0), n.ramp(cloud(0.7, 8, 0.65), 0.50, 0.62))
        film = n.math("MULTIPLY", film, n.ramp(scan("Rock030", "height", 0.6), 0.25, 0.7, 0.25, 0.85))
        base = n.mix(film, base, (0.50, 0.44, 0.35))
        # Damp: dark and shining, in patches on walls and in the low places of floors.
        damp = n.math("MULTIPLY", n.ramp(cloud(1.1, 7, 0.6), 0.50, 0.60), n.ramp(cloud(0.10, 5), 0.30, 0.55, 0.45, 1.0))
        base = n.mix(n.math("MULTIPLY", damp, 0.50), base, n.mix(1.0, base, (0.42, 0.39, 0.36), "MULTIPLY"))
        rough = n.math("ADD", n.ramp(scan("Rock030", "rough"), 0.2, 0.9, 0.55, 0.90), n.math("MULTIPLY", n.ramp(run.outputs[0], 0.5, 0.72), -0.30), clamp=True)
        rough = n.math("ADD", rough, n.math("MULTIPLY", damp, -0.42), clamp=True)
        height = n.math("ADD", n.math("MULTIPLY", scan("rock_boulder_dry", "height"), 1.2), n.math("MULTIPLY", scan("Rock030", "height", 0.6), 0.7))
        height = n.math("ADD", height, n.math("MULTIPLY", cloud(0.02, 8, 0.7), 0.55))
        depth = 0.028
    elif kind == "gravel" or kind == "soil":
        base = n.mix(1.0, scan("rocks_ground_05", "color"), (0.62, 0.56, 0.50) if kind == "gravel" else (0.20, 0.145, 0.10), "MULTIPLY")
        base = n.mix(n.math("MULTIPLY", hollow, 0.6), base, (0.05, 0.04, 0.03))
        base = n.mix(n.ramp(cloud(0.4), 0.45, 0.6, 0, 0.55), base, (0.11, 0.085, 0.062))
        rough = n.ramp(cloud(0.5), 0.40, 0.60, 0.42, 0.92)
        height = n.math("ADD", n.math("MULTIPLY", scan("rocks_ground_05", "height"), 1.6), n.math("MULTIPLY", cloud(0.012, 8, 0.75), 0.6))
    elif kind == "calcite":
        base = n.mix(0.62, scan("Travertine001", "color"), (0.50, 0.44, 0.35))
        base = n.mix(n.ramp(cloud(0.35, 7), 0.40, 0.62, 0, 0.7), base, (0.36, 0.24, 0.13))
        base = n.mix(n.ramp(cloud(0.22, 8, 0.7), 0.54, 0.68, 0, 0.6), base, (0.66, 0.62, 0.54))
        base = n.mix(n.ramp(cloud(0.8, 7), 0.50, 0.64, 0, 0.6), base, (0.19, 0.165, 0.135))
        base = n.mix(n.math("MULTIPLY", hollow, 0.75), base, (0.10, 0.065, 0.038))
        rough = n.ramp(cloud(0.14, 7), 0.36, 0.64, 0.12, 0.46)
        ringed = n.add("ShaderNodeTexWave", bands_direction="Z", Scale=3.1, Distortion=11.0, Detail=5.0)
        n.link(where, ringed.inputs["Vector"])
        height = n.math("ADD", n.math("MULTIPLY", ringed.outputs[1], 0.22), n.math("MULTIPLY", cloud(0.03, 9, 0.7), 1.1))
        depth = 0.010
    elif kind == "wood":
        base = n.mix(1.0, scan("rough_wood", "color"), (0.66, 0.56, 0.46), "MULTIPLY")
        base = n.mix(n.ramp(cloud(0.5, 7), 0.44, 0.64, 0, 0.6), base, (0.07, 0.052, 0.038))
        base = n.mix(n.math("MULTIPLY", n.ramp(cloud(0.12, 8), 0.58, 0.70), 0.45), base, (0.10, 0.125, 0.06))
        base = n.mix(n.math("MULTIPLY", hollow, 0.7), base, (0.03, 0.024, 0.018))
        rough = n.ramp(scan("rough_wood", "rough"), 0.2, 0.9, 0.60, 0.95)
        height = n.math("MULTIPLY", scan("rough_wood", "height"), 1.8)
        depth = 0.012
    elif kind in ("iron", "rail"):
        base = n.mix(n.ramp(cloud(0.25, 8), 0.40, 0.60), n.mix(1.0, scan("rusty_metal_04", "color"), (0.62, 0.58, 0.55), "MULTIPLY"), n.mix(1.0, scan("Rust004", "color"), (1.5, 1.35, 1.25), "MULTIPLY"))
        rough = n.ramp(scan("Rust004", "rough"), 0.2, 0.9, 0.55, 0.92)
        metal = 0.25
        if kind == "rail":  # the head is worn bright by wheels
            z = n.add("ShaderNodeSeparateXYZ")
            n.link(where, z.inputs[0])
            head = n.math("MULTIPLY", n.ramp(z.outputs[2], 0.112, 0.118), n.ramp(cloud(0.3, 7), 0.35, 0.6, 1.0, 0.25))
            base = n.mix(head, base, (0.36, 0.33, 0.30))
            rough = n.math("ADD", rough, n.math("MULTIPLY", head, -0.38))
            metal = n.math("ADD", 0.2, n.math("MULTIPLY", head, 0.7))
        base = n.mix(n.math("MULTIPLY", hollow, 0.6), base, (0.045, 0.028, 0.018))
        height = n.math("ADD", scan("Rust004", "height"), n.math("MULTIPLY", cloud(0.01, 6), 0.6))
        depth = 0.004
    elif kind == "brass":
        base = n.mix(n.ramp(cloud(0.05, 8), 0.42, 0.62), (0.50, 0.33, 0.13), (0.10, 0.075, 0.045))
        rough, metal, height, depth = n.ramp(cloud(0.04, 8), 0.4, 0.6, 0.28, 0.6), 0.85, cloud(0.01), 0.002
    elif kind == "ore":  # near white: the game tints it with the ore's colour
        base = n.mix(n.ramp(cloud(0.03, 6), 0.4, 0.6), (0.72, 0.70, 0.67), (0.42, 0.40, 0.38))
        rough, metal, height, depth = n.ramp(cloud(0.02, 6), 0.4, 0.6, 0.18, 0.42), 0.7, cloud(0.006), 0.001
    elif kind == "crystal":
        z = n.add("ShaderNodeSeparateXYZ")
        n.link(where, z.inputs[0])
        base = n.mix(n.ramp(z.outputs[2], 0.02, 0.32), (0.34, 0.30, 0.27), n.mix(n.ramp(cloud(0.06, 6), 0.4, 0.62), (0.66, 0.65, 0.64), (0.40, 0.39, 0.39)))
        rough, height, depth = n.ramp(cloud(0.05, 6), 0.4, 0.62, 0.06, 0.26), cloud(0.03, 5), 0.002
    elif kind == "glow":
        base, rough, height, depth = n.mix(0.0, (1.0, 0.56, 0.20), (1.0, 0.56, 0.20)), n.math("ADD", 0.25, 0.0), cloud(0.05), 0.0005
        glow = base
    else:
        base, rough, height = n.mix(0.0, (0.004, 0.004, 0.004), (0, 0, 0)), n.math("ADD", 0.95, 0.0), cloud(0.1)
    bump = n.add("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 1.0
    bump.inputs["Distance"].default_value = depth
    n.link(height, bump.inputs["Height"])
    n.link(bump.outputs[0], bsdf.inputs["Normal"])
    return {"base": base, "rough": rough, "ao": ao.outputs["AO"], "metal": metal, "bsdf": bsdf, "glow": glow}


def bake(o, made, size, name):
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    s.cycles.samples = 2
    s.cycles.use_denoising = False
    s.render.bake.margin = 8
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    sheets = {}
    for what in ("base", "orm", "normal") + (("glow",) if any(x["glow"] for x in made.values()) else ()):
        img = sheets[what] = bpy.data.images.new(f"{name}_{what}", size, size, alpha=False)
        img.colorspace_settings.name = "sRGB" if what in ("base", "glow") else "Non-Color"
        for m, k in made.items():
            t = m.node_tree
            node = t.nodes.new("ShaderNodeTexImage")
            node.image = img
            t.nodes.active = node
            out = next(x for x in t.nodes if x.type == "OUTPUT_MATERIAL" and x.is_active_output)
            if what == "normal":
                t.links.new(k["bsdf"].outputs[0], out.inputs[0])
                continue
            emit = t.nodes.new("ShaderNodeEmission")
            if what == "orm":
                c = t.nodes.new("ShaderNodeCombineColor")
                t.links.new(k["ao"], c.inputs[0])
                t.links.new(k["rough"], c.inputs[1])
                if isinstance(k["metal"], float):
                    c.inputs[2].default_value = k["metal"]
                else:
                    t.links.new(k["metal"], c.inputs[2])
                t.links.new(c.outputs[0], emit.inputs[0])
            elif what == "base" or k["glow"]:
                t.links.new(k["glow"] if what == "glow" else k["base"], emit.inputs[0])
            else:
                emit.inputs[0].default_value = (0, 0, 0, 1)
            t.links.new(emit.outputs[0], out.inputs[0])
        bpy.ops.object.bake(type="NORMAL" if what == "normal" else "EMIT", use_clear=True)
    return sheets


def make(name, size, out, surface):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.world = bpy.data.worlds.new("w")
    seed, share, how, voxel, rough = KIT[name]
    k = Piece(name, seed)
    how(k)
    if voxel:
        k.fuse(voxel, rough, 0.22)
    o = join(k.objs)
    o.name = o.data.name = name
    o.data.uv_layers.new(name="bake")
    o.data.uv_layers.active = o.data.uv_layers["bake"]
    o.data.uv_layers["bake"].active_render = True
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    if name.startswith(("Cave_Wall", "Cave_Ceiling", "Cave_Rimstone", "Cave_Guano")):  # one skin: laid out flat as it was made
        me = o.data
        axis = 2 if name.startswith("Cave_Wall") else 1
        co = np.array([v.co for v in me.vertices])
        lo, hi = co.min(0), co.max(0)
        if name == "Cave_Guano_Mound":
            bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.uv.smart_project(angle_limit=1.15, island_margin=0.002); bpy.ops.object.mode_set(mode="OBJECT")
        else:
            idx = np.empty(len(me.loops), int)
            me.loops.foreach_get("vertex_index", idx)
            if name == "Cave_Wall_Corner":  # unrolled round its column
                co[:, 0] = np.arctan2(co[:, 0], 0.30 - co[:, 1])
                lo, hi = co.min(0), co.max(0)
            uv = np.stack([(co[idx, 0] - lo[0]) / (hi[0] - lo[0]), (co[idx, axis] - lo[axis]) / (hi[axis] - lo[axis])], 1) * 0.99 + 0.005
            me.uv_layers["bake"].data.foreach_set("uv", uv.ravel().astype(np.float32))
    else:
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(angle_limit=1.15, island_margin=0.0015)
        bpy.ops.object.mode_set(mode="OBJECT")
    big = max(o.dimensions)
    made = {m: paint(m, m.name.split(".")[0], surface, big) for m in o.data.materials if m}
    sheets = bake(o, made, int(size * share), name)
    mean = np.array(sheets["base"].pixels[:]).reshape(-1, 4)
    mean = mean[mean[:, :3].sum(1) > 0.01][:, :3].mean(0)
    keep = bpy.data.materials.new(name)
    keep.use_nodes = True
    finish(keep, sheets)
    o.data.materials.clear()
    o.data.materials.append(keep)
    o.data.polygons.foreach_set("material_index", [0] * len(o.data.polygons))
    o.data.uv_layers.remove(o.data.uv_layers["scan"])
    path = os.path.join(out, name, name + ".glb")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_image_format="JPEG", export_jpeg_quality=90, export_yup=True)
    co = np.array([v.co for v in o.data.vertices])
    print("CAVEKIT", name, "size", np.round(co.max(0) - co.min(0), 2).tolist(), "low", np.round(co.min(0), 2).tolist(), len(o.data.polygons), "faces",
          os.path.getsize(path) // 1024, "KB mean", [round(float(srgb(x)), 3) for x in mean], flush=True)


def srgb(c):  # the sheet's stored value to linear light
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def finish(m, sheets):
    t = m.node_tree
    b = next(x for x in t.nodes if x.type == "BSDF_PRINCIPLED")
    pic = {}
    for k, i in sheets.items():
        i.pack()
        pic[k] = t.nodes.new("ShaderNodeTexImage")
        pic[k].image = i
    t.links.new(pic["base"].outputs[0], b.inputs["Base Color"])
    sep = t.nodes.new("ShaderNodeSeparateColor")
    t.links.new(pic["orm"].outputs[0], sep.inputs[0])
    t.links.new(sep.outputs[1], b.inputs["Roughness"])
    t.links.new(sep.outputs[2], b.inputs["Metallic"])
    nm = t.nodes.new("ShaderNodeNormalMap")
    t.links.new(pic["normal"].outputs[0], nm.inputs["Color"])
    t.links.new(nm.outputs[0], b.inputs["Normal"])
    if "glow" in pic:
        t.links.new(pic["glow"].outputs[0], b.inputs["Emission Color"])
        b.inputs["Emission Strength"].default_value = 4.0


def nodes_class():
    """The shader shorthand of tools/insects/surface.py, without running that script."""
    with open(os.path.join(ROOT, "tools", "insects", "surface.py"), encoding="utf-8") as f:
        text = f.read()
    part = text[text.index("class Nodes:"):text.index("def fetch(")]
    room = {"bpy": bpy}
    exec(compile(part, "surface.Nodes", "exec"), room)
    return room["Nodes"]


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    out, WHERE["scans"] = (os.path.abspath(a) for a in args[:2])
    opt = dict(a.split("=") for a in args if "=" in a)
    names = [a for a in args[2:] if "=" not in a and a != "prep"] or list(KIT)
    surface = nodes_class()
    for name in names:
        done = os.path.join(out, name, name + ".glb")
        if "prep" in args and os.path.isfile(done) and os.path.getmtime(done) > os.path.getmtime(__file__):
            continue
        make(name, int(opt.get("size", 2048)), out, surface)
    if "prep" in args:
        argv, sys.argv = sys.argv, [sys.argv[0]]  # loading codex_prep.py runs its main(): with no arguments it only prints its usage
        prep = load("cave_codex_prep", os.path.join(ROOT, "tools", "codex_prep.py"))
        prep.CONFIG = os.path.join(ROOT, "assets", "cave_kit_art.json")
        sys.argv = [argv[0], "--", out, *names]
        prep.main()


if __name__ == "__main__":
    main()
