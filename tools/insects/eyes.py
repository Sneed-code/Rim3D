"""Gives a hive insect real compound eyes, three small eyes on its crown, and a face that is never quite still.

blender -b -P tools/insects/eyes.py -- <painted.glb> <out.glb>

Looked at: real wasps, ants and scorpionflies. Their eyes are big ovals behind the feelers, set in a raised rim of shell; hundreds of
small facets in a honeycomb under one smooth gloss, darker bands running along them, and a dark spot that seems to look at you.
Runs after surface.py, on the finished model: the body's own textures stay as they are.
"""
import math
import os
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Quaternion, Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import barycentric_transform, intersect_point_tri

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from solid import floors, solid  # noqa: E402

SRC, OUT = map(os.path.abspath, sys.argv[sys.argv.index("--") + 1:][:2])
SIZE = 1024
RIM = 0.80  # the share of the round patch that is eye; the rest is the rim of shell round it
# Where the eye sits and how big, in lengths of the head: back from the feeler's root, up (and `out` to the side), half long, half wide, how far it bulges;
# the way it looks (out, ahead, up); which way it lies (ahead, up); `boss`: a boss of shell over a hole; the crown eyes' place (back from the feelers' roots) and size; `solid`: its plates are thickened and its open limb ends closed; its colour.
FACES = {
    "Chitinid_Ravager": dict(at=(0.185, 0.035), long=0.175, wide=0.120, bulge=0.085, looks=(0.86, 0.30, 0.42), lies=(1, -0.42), crown=0.18, small=0.026,
                             solid=True, tint=(1.0, 1.0, 1.0)),
    "Chitinid_Warrior": dict(at=(0.16, 0.20), out=0.42, long=0.190, wide=0.125, bulge=0.085, looks=(0.62, 0.55, 0.55), lies=(1, -0.30), crown=-0.03, small=0.026, boss=(0.35, 0.55, 0.29, 0.21), brow=(-0.1, 0.10),
                             tint=(0.62, 0.50, 0.55)),
    "Chitinid_Razorwing": dict(at=(0.42, 0.10), long=0.44, wide=0.25, bulge=0.17, looks=(0.95, 0.25, 0.15), lies=(0.25, -1), crown=0.10, small=0.050,
                               tint=(0.62, 1.10, 0.75)),
}
# The queen lowers her head from under a hood, so one sees in: from, to (metres along the body), how high its middle is there.
FACES["Chitinid_Queen"] = dict(FACES["Chitinid_Ravager"], neck=((-0.62, 1.72), (-1.27, 1.55)))


def picture(name, data, plain=False):
    img = bpy.data.images.new(name, SIZE, SIZE, alpha=False, float_buffer=False)
    if plain:
        img.colorspace_settings.name = "Non-Color"
    px = np.ones((SIZE, SIZE, 4), np.float32)
    px[:, :, :3] = np.clip(data, 0, 1)
    img.pixels.foreach_set(px.ravel())
    img.pack()
    return img


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def grain(rng, cells):
    """Soft noise, -1 to 1, `cells` lumps across."""
    g = rng.uniform(-1, 1, (cells + 1, cells + 1)).astype(np.float32)
    t = np.linspace(0, cells, SIZE, endpoint=False)
    i = t.astype(int)
    f = t - i
    f = (f * f * (3 - 2 * f)).astype(np.float32)
    top = g[i][:, i] * (1 - f) + g[i][:, i + 1] * f
    low = g[i + 1][:, i] * (1 - f) + g[i + 1][:, i + 1] * f
    return top * (1 - f[:, None]) + low * f[:, None]


def paint(wide_share, tint):
    """The eye seen from in front, as one round patch: u along it, v across. Colour, roughness and bumps."""
    rng = np.random.default_rng(7)
    v, u = np.mgrid[0:SIZE, 0:SIZE].astype(np.float32) / SIZE * 2 - 1
    r = np.hypot(u, v)
    eye = 1 - smooth(RIM - 0.012, RIM + 0.012, r)
    # The honeycomb: the nearest middle of two interlaced grids. True shape, so the short side holds fewer.
    pitch = 0.0235
    x, y = u / pitch, v * wide_share / pitch
    tall = math.sqrt(3)
    ax, ay = x - np.round(x), y - np.round(y / tall) * tall
    bx, by = x - np.floor(x) - 0.5, y - (np.floor(y / tall) + 0.5) * tall
    near = ax * ax + ay * ay < bx * bx + by * by
    dx, dy = np.where(near, ax, bx), np.where(near, ay, by)
    cx, cy = np.where(near, np.round(x), np.floor(x) + 0.5), np.where(near, np.round(y / tall) * tall, (np.floor(y / tall) + 0.5) * tall)
    edge = np.maximum(np.abs(dx), np.abs(dx) * 0.5 + np.abs(dy) * tall / 2) * 2  # 0 in the middle of a facet, 1 at its seam
    own = np.modf(np.abs(np.sin(cx * 12.9898 + cy * 78.233) * 43758.547))[0].astype(np.float32)
    seam = smooth(0.80, 0.97, edge)
    soft, fine, dust = grain(rng, 6), grain(rng, 40), grain(rng, 220)
    # Dark brown glass, warmer towards the lower edge, with bands along it, and the spot that looks at you.
    band = 0.5 + 0.5 * np.sin((v * 7.5 + 0.35 * u * u + 0.10 * soft) * 2.4)
    warm = np.clip(0.34 + 0.46 * band - 0.40 * v + 0.10 * soft + 0.16 * (own - 0.5), 0, 1)[..., None]
    colour = np.array((0.030, 0.012, 0.008), np.float32) * (1 - warm) + np.array((0.27, 0.078, 0.020), np.float32) * np.array(tint, np.float32) * warm
    spots = np.exp(-(((u - 0.20) / 0.17) ** 2 + ((v - 0.05) / 0.20) ** 2) ** 2)
    for k in range(6):
        t = math.radians(60 * k + 12)
        spots = np.maximum(spots, 0.55 * np.exp(-(((u - 0.20 - 0.40 * math.cos(t)) / 0.075) ** 2 + ((v - 0.05 - 0.46 * math.sin(t)) / 0.09) ** 2)))
    colour = colour * (1 - 0.88 * spots[..., None]) * (1 - 0.55 * seam[..., None]) * (1 - 0.55 * smooth(RIM - 0.10, RIM, r)[..., None])
    # The rim: shell, worn pale along its lip, creased across, pitted where hairs stood.
    angle = np.arctan2(v, u)
    crease = np.sin(angle * 46 + 5 * soft + 3 * fine) * (0.5 + 0.5 * grain(rng, 14))
    pits = smooth(0.55, 0.8, grain(rng, 90))
    lip = np.exp(-(((r - (RIM + 0.07)) / 0.035) ** 2))
    shell = np.array((0.080, 0.062, 0.048), np.float32) * (1 + 0.28 * soft + 0.25 * fine + 0.22 * dust + 0.16 * crease)[..., None]
    shell = shell * (1 + 0.95 * (lip * (0.7 + 0.3 * fine)))[..., None] * (1 - 0.5 * pits)[..., None]
    shell = shell * (1 - 0.75 * np.exp(-(((r - RIM - 0.012) / 0.016) ** 2)))[..., None]  # the dark groove the eye sits in
    base = colour * eye[..., None] + shell * (1 - eye[..., None])
    rough = (0.07 + 0.04 * own + 0.20 * seam + 0.04 * (dust + 1)) * eye + (0.50 + 0.12 * fine + 0.10 * dust - 0.14 * lip) * (1 - eye)
    height = (0.0042 * (1 - edge ** 2.2)) * eye + (0.0028 * crease + 0.0030 * fine + 0.0022 * dust - 0.007 * pits) * (1 - eye)
    gy, gx = np.gradient(height, 2 / SIZE)
    n = np.dstack([-gx, -gy, np.ones_like(gx)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    srgb = np.where(base <= 0.0031308, base * 12.92, 1.055 * np.clip(base, 1e-6, None) ** (1 / 2.4) - 0.055)
    return srgb, np.dstack([1 - 0.55 * np.exp(-(((r - RIM - 0.012) / 0.02) ** 2)), rough, np.zeros_like(rough)]), n * 0.5 + 0.5


def material(name, pictures):
    base, orm, normal = pictures
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    t = m.node_tree
    b = t.nodes["Principled BSDF"]

    def tex(img):
        n = t.nodes.new("ShaderNodeTexImage")
        n.image = img
        return n.outputs["Color"]
    t.links.new(tex(picture(name + "_base", base)), b.inputs["Base Color"])
    split = t.nodes.new("ShaderNodeSeparateColor")
    t.links.new(tex(picture(name + "_orm", orm, True)), split.inputs[0])
    t.links.new(split.outputs[1], b.inputs["Roughness"])
    t.links.new(split.outputs[2], b.inputs["Metallic"])
    bump = t.nodes.new("ShaderNodeNormalMap")
    t.links.new(tex(picture(name + "_normal", normal, True)), bump.inputs["Color"])
    t.links.new(bump.outputs[0], b.inputs["Normal"])
    return m


class Patch:
    """The round patches of all the eyes, one mesh."""

    def __init__(self):
        self.v, self.f, self.uv, self.under = [], [], [], []
        self.shells = set()  # the faces that wear the body's own shell

    def dome(self, tree, centre, looks, along, long, wide, bulge, shell=None, rings=26, sides=72):
        """An eye bulging out of the head at `centre`: the head's own shape under its edge, lifted by the dome."""
        out = looks.normalized()
        along = (along - out * along.dot(out)).normalized()
        across = out.cross(along)
        if across.z < 0:
            across = -across
        far = long * 6

        def ground(a, b):
            hit = tree.ray_cast(centre + along * a + across * b + out * far, -out)
            return None if hit[0] is None else far - hit[3]
        # A smooth bed under it: the head's shape just outside the patch, so an old bump under the eye doesn't show through.
        rows, seen = [], []
        for k in range(48):
            t = 2 * math.pi * k / 48
            for q in (1.0, 1.12):
                a, b = long * q * math.cos(t), wide * q * math.sin(t)
                g = ground(a, b)
                if g is not None and abs(g) < long * 0.9:
                    rows.append((1, a, b, a * a, a * b, b * b))
                    seen.append(g)
        rows, seen = np.array(rows), np.array(seen)
        keep = np.ones(len(seen), bool)
        for _ in range(3):  # horns and gaps left out
            fit = np.linalg.lstsq(rows[keep], seen[keep], rcond=None)[0]
            off = np.abs(rows @ fit - seen)
            keep = off < max(1e-4, 2.0 * np.median(off[keep]))

        def bed(a, b):
            return float(np.dot(fit, (1, a, b, a * a, a * b, b * b)))

        def covered(p):
            q = p - centre
            a, b, h = q.dot(along), q.dot(across), q.dot(out)
            return (a / long) ** 2 + (b / wide) ** 2 < 0.94 ** 2 and -bulge * 0.6 < h - bed(a, b) < bulge * 4
        self.under.append(covered)
        first = len(self.f)
        start = len(self.v)
        spread = [i / rings for i in range(rings + 1)]
        for r in spread:
            for k in range(sides if r > 0 else 1):
                t = 2 * math.pi * k / sides
                u, w = r * math.cos(t), r * math.sin(t)
                a, b = long * u, wide * w * (1 + 0.10 * u)  # a little fuller to the front
                if shell:  # a plain boss of shell, no eye in it
                    h = bulge * (math.sqrt(max(0.0, 1 - r ** 2.4)) + 0.05 * r * math.cos(9 * t) * math.sin(math.pi * r))
                elif r <= RIM:
                    h = bulge * (0.22 + 0.78 * math.sqrt(max(0.0, 1 - (r / RIM) ** 2)) ** 0.9)
                    if r > RIM - 0.045:
                        h = bulge * 0.16
                else:
                    q = (r - RIM) / (1 - RIM)
                    h = bulge * (0.16 + 0.30 * math.sin(math.pi * min(1.0, q * 1.35)) if q < 0.74 else 0.16 * (1 - (q - 0.74) / 0.26) - 0.02)
                level = bed(a, b)
                if r > 0.93:  # the outer edge goes into the shell that is really there
                    g = ground(a, b)
                    g = level if g is None or abs(g - level) > bulge else g
                    share = min(1.0, (r - 0.93) / 0.07)
                    level = level * (1 - share) + min(level, g) * share - share * bulge * 0.10
                self.v.append(centre + along * a + across * b + out * (level + h))
                if shell:
                    self.uv.append(shell(a, b))
                else:
                    self.uv.append((0.5 + 0.5 * u, 0.5 + 0.5 * w))
        flip = along.cross(across).dot(out) < 0
        for i in range(rings):
            for k in range(sides):
                n = (k + 1) % sides
                if i == 0:
                    f = [start, start + 1 + k, start + 1 + n]
                else:
                    p, q = start + 1 + (i - 1) * sides, start + 1 + i * sides
                    f = [p + k, q + k, q + n, p + n]
                self.f.append(f[::-1] if flip else f)
        if shell:
            self.shells.update(range(first, len(self.f)))


def limb(mesh, arm):
    """Every face's place, its bone (the heaviest of its first corner), and whether it is flesh."""
    names = {g.index: g.name for g in mesh.vertex_groups}
    flesh = {i for i, m in enumerate(mesh.data.materials) if m.name.endswith("_Soft")}
    own = [names[max(v.groups, key=lambda g: g.weight).group] if v.groups else "" for v in mesh.data.vertices]
    return [(mesh.matrix_world @ p.center, own[p.vertices[0]], p.material_index in flesh) for p in mesh.data.polygons]


WAYS = [Vector((x, y, z)) * 0.6 for x in (-1, 0, 1) for y in (-1, 0, 1) for z in (-1, 0, 1)]


def scraps(mesh, arm, faces, points):
    """Flakes of flesh that came to lie on the outside of a shell."""
    shell = [p for p, f in zip(mesh.data.polygons, faces) if not f[2]]
    tree = BVHTree.FromPolygons(points, [p.vertices[:] for p in shell])
    out = []
    for i, (c, bone, soft) in enumerate(faces):
        if not soft or bone not in arm.data.bones:
            continue
        near, normal, _, d = tree.find_nearest(c, 0.03)
        b = arm.data.bones[bone]
        a, z = arm.matrix_world @ b.head_local, arm.matrix_world @ b.tail_local
        t = max(0.0, min(1.0, (c - a).dot(z - a) / max(1e-9, (z - a).length_squared)))
        away = (c - a.lerp(z, t)).normalized()
        if near is None or bone in ("Thorax", "Head"):  # a slab that lies open on the back
            free = sum(tree.ray_cast(c + away * 0.004, (away + w).normalized())[0] is None for w in WAYS)
            if away.z > 0 and free > len(WAYS) * 0.55:
                out.append(i)
                continue
        if near is None:
            continue
        if normal.dot(away) > 0.35 and (c - near).dot(normal) > 0.0005:
            out.append(i)
    return out


def neck_picture():
    """Skin between the plates: dark, damp folds, paler where they are stretched, with fine creases along."""
    rng = np.random.default_rng(11)
    v, u = np.mgrid[0:SIZE, 0:SIZE].astype(np.float32) / SIZE
    soft, fine, dust = grain(rng, 8), grain(rng, 60), grain(rng, 240)
    fold = 0.5 + 0.5 * np.cos(2 * math.pi * NECK_FOLDS * (v + 0.004 * soft))
    crease = np.sin(2 * math.pi * 70 * u + 3 * soft + 2 * fine) * (0.5 + 0.5 * grain(rng, 20))
    pits = smooth(0.5, 0.8, grain(rng, 110))
    tone = (0.30 + 0.75 * fold + 0.16 * soft + 0.18 * fine + 0.12 * dust + 0.12 * crease) * (1 - 0.35 * pits)
    base = np.array((0.105, 0.062, 0.042), np.float32) * np.clip(tone, 0.08, None)[..., None]
    height = 0.004 * crease + 0.004 * fine + 0.0025 * dust - 0.006 * pits
    gy, gx = np.gradient(height, 2 / SIZE)
    n = np.dstack([-gx, -gy, np.ones_like(gx)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    srgb = np.where(base <= 0.0031308, base * 12.92, 1.055 * np.clip(base, 1e-6, None) ** (1 / 2.4) - 0.055)
    return srgb, np.dstack([0.35 + 0.65 * fold, 0.42 + 0.10 * fine + 0.08 * dust + 0.10 * fold, np.zeros_like(fold)]), n * 0.5 + 0.5


NECK_FOLDS = 9


def neck(mesh, faces, points, ends, rings=109, sides=96):
    """A folded sleeve of skin from inside the hood to inside the back of the head: it always stays under the hood's shell.
    Gives its points, faces, pictures' places, and how far along each point is (0 on the body, 1 on the head)."""
    trees = {}
    for bone in ("Thorax", "Head"):
        trees[bone] = BVHTree.FromPolygons(points, [p.vertices[:] for p, f in zip(mesh.data.polygons, faces) if f[1] == bone and not f[2]])
    a, b = (Vector((0, y, z)) for y, z in ends)
    room = np.full((rings, sides), np.nan)
    for i in range(rings):
        mid = a.lerp(b, i / (rings - 1))
        for k in range(sides):
            t = 2 * math.pi * k / sides
            way = Vector((math.cos(t), 0, math.sin(t)))
            hits = [h[3] for h in (tree.ray_cast(mid, way) for tree in trees.values()) if h[0] is not None]
            if hits:
                room[i, k] = min(hits)
    start, end = np.nanmedian(room[:6], axis=0), np.nanmedian(room[-6:], axis=0)
    for q in (start, end):
        q[np.isnan(q)] = np.nanmedian(q)

    def round_off(q):
        for _ in range(30):
            q = (np.roll(q, 1) + q * 2 + np.roll(q, -1)) / 4
        return q
    start, end = round_off(start) * 0.93, round_off(end) * 0.93
    v, f, uv, along = [], [], [], []
    for i in range(rings):
        s = i / (rings - 1)
        mid = a.lerp(b, s)
        share = s * s * (3 - 2 * s)
        ripple = 0.024 * (math.cos(2 * math.pi * NECK_FOLDS * s) - 1)
        for k in range(sides + 1):
            t = 2 * math.pi * (k % sides) / sides
            r = start[k % sides] * (1 - share) + end[k % sides] * share + ripple
            near = room[max(0, i - 3):i + 4, [(k + q) % sides for q in (-2, -1, 0, 1, 2)]]
            if not np.isnan(near).all():
                r = min(r, float(np.nanmin(near)) - 0.012 + ripple * 0.5)
            v.append(mid + Vector((math.cos(t), 0, math.sin(t))) * r)
            uv.append((k / sides, s))
            along.append(share)
    w = sides + 1
    for i in range(rings - 1):
        for k in range(sides):
            q = i * w + k
            f.append((q, q + 1, q + w + 1, q + w))
    middle = a.lerp(b, 0.5)
    q = f[len(f) // 2]
    if (v[q[1]] - v[q[0]]).cross(v[q[2]] - v[q[0]]).dot(v[q[0]] - middle) < 0:
        f = [q[::-1] for q in f]
    return v, f, uv, along


def follow(arm, first):
    """A chain of bones from its first to its last, and its corners."""
    chain = [arm.data.bones[first]]
    while len(chain[-1].children) == 1:
        chain.append(chain[-1].children[0])
    return chain, [arm.matrix_world @ b.head_local for b in chain] + [arm.matrix_world @ chain[-1].tail_local]


def sweep(centres, radii, sides):
    """Points of a tube round a line of centres; radii: one row a centre, a column a side. Its frame never twists."""
    way = np.gradient(centres, axis=0)
    way /= np.linalg.norm(way, axis=1)[:, None] + 1e-9
    side, across = turns(way)
    t = np.arange(sides) * 2 * math.pi / sides
    return centres[:, None] + (np.cos(t)[None, :, None] * side[:, None] + np.sin(t)[None, :, None] * across[:, None]) * radii[:, :, None]


def turns(way):
    """Two directions across a line at every point of it, carried along without a twist."""
    side = np.empty_like(way)
    now = np.cross(way[0], (0.31, 0.17, 0.93))
    for i, w in enumerate(way):
        now = now - w * now.dot(w)
        now = now / (np.linalg.norm(now) + 1e-9)
        side[i] = now
    return side, np.cross(way, side)


def tube_faces(rows, sides, first=0):
    return [(first + i * (sides + 1) + k, first + i * (sides + 1) + k + 1, first + (i + 1) * (sides + 1) + k + 1, first + (i + 1) * (sides + 1) + k)
            for i in range(rows - 1) for k in range(sides)]


def legs(mesh, arm, faces, points, length):
    """The limb inside every leg's shells: one skin from the body to the claw, tight and dark, folded where it bends. It stays under the
    shells, so an open joint shows a leg and not a hollow. Gives points, faces, uv and weights, and the flesh lumps it replaces."""
    v, f, uv, weights, gone = [], [], [], [], []
    sides = 14
    kinds = [b.name for b in arm.data.bones if b.name.startswith(("Coxa", "Shoulder"))]
    for first in kinds:
        chain, corners = follow(arm, first)
        names = [b.name for b in chain]
        mine = {n: i for i, n in enumerate(names)}
        shell = [(p.vertices[:], q[1]) for p, q in zip(mesh.data.polygons, faces) if q[1] in mine and not q[2]]
        ends = {}
        for verts, bone in shell:
            ends.setdefault(bone, set()).update(verts)
        gone += [i for i, q in enumerate(faces) if q[1] in mine and q[2]]
        if not shell:
            continue
        tree = BVHTree.FromPolygons(points, [q[0] for q in shell])
        c = np.array([list(q) for q in corners])
        c[0] += (c[0] - c[1]) * 0.35  # it comes out of the body
        # The last piece ends in the shell it is in: the claw itself is shell.
        last = np.array([list(points[i]) for i in ends.get(names[-1], [])] or [list(corners[-1])])
        axis = (c[-1] - c[-2]) / np.linalg.norm(c[-1] - c[-2])
        reach = np.percentile((last - c[-2]) @ axis, 97)
        c[-1] = c[-2] + axis * max(0.02 * length, min(np.linalg.norm(c[-1] - c[-2]) * 0.3, reach * 0.4))
        long = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(c, axis=0), axis=1))])
        n = 72
        t = np.linspace(0, long[-1], n)
        line = np.stack([np.interp(t, long, c[:, a]) for a in range(3)], 1)
        bone = np.clip(np.searchsorted(long, t, "right") - 1, 0, len(names) - 1)
        # The middle of the shell round every station.
        mid = line.copy()
        step = 0.013 * long[-1]
        sets = {b: np.array([list(points[i]) for i in q]) for b, q in ends.items()}
        for i in range(n):
            q = sets.get(names[bone[i]])
            if q is None:
                continue
            a, b = c[bone[i]], c[bone[i] + 1]
            d = (b - a) / np.linalg.norm(b - a)
            near = q[np.abs((q - line[i]) @ d) < step]
            if len(near) >= 8:
                lo, hi = np.percentile(near, (15, 85), axis=0)
                off = (lo + hi) / 2 - line[i]
                mid[i] = line[i] + off - d * off.dot(d)
        for _ in range(8):
            mid[1:-1] = (mid[:-2] + 2 * mid[1:-1] + mid[2:]) / 4
        way = np.gradient(mid, axis=0)
        way /= np.linalg.norm(way, axis=1)[:, None] + 1e-9
        side, across = turns(way)
        room = np.full((n, sides), np.nan)
        for i in range(n):
            for k in range(sides):
                a = 2 * math.pi * k / sides
                hit = tree.ray_cast(Vector(mid[i]), Vector(side[i] * math.cos(a) + across[i] * math.sin(a)), 0.4 * length)
                if hit[0] is not None:
                    room[i, k] = hit[3]
        typical = np.array([np.nanmedian(r) if np.isfinite(r).sum() >= sides // 3 else np.nan for r in room])
        if not np.isfinite(typical).any():
            continue
        at = np.arange(n)
        typical = np.interp(at, at[np.isfinite(typical)], typical[np.isfinite(typical)])
        full = np.minimum(np.where(np.isfinite(room), room, typical[:, None]), typical[:, None] * 1.25)
        for _ in range(4):
            full = np.minimum(full, (np.roll(full, 1, 1) + 2 * full + np.roll(full, -1, 1)) / 4)
        least = full.copy()
        for q in (1, 2):  # under every shell a little before and after too
            least[q:] = np.minimum(least[q:], full[:-q])
            least[:-q] = np.minimum(least[:-q], full[q:])
        r = least * 0.86
        for _ in range(3):
            r[1:-1] = np.minimum(least[1:-1] * 0.90, (r[:-2] + 2 * r[1:-1] + r[2:]) / 4)
        joint = np.min(np.abs(t[:, None] - long[None, 1:-1]), axis=1) if len(long) > 2 else np.full(n, 9.0)
        # Finer rows for the folds.
        fold = 0.013 * long[-1]
        run, now = [0.0], 0.0
        while now < long[-1]:
            now += fold / 4 if np.abs(long[1:-1] - now).min(initial=9.0) < 3.2 * fold else fold * 2
            run.append(min(now, long[-1]))
        run = np.array(run)
        m = len(run)
        s = np.interp(run, t, at)
        fine = np.stack([np.interp(s, at, mid[:, a]) for a in range(3)], 1)
        rr = np.stack([np.interp(s, at, r[:, k]) for k in range(sides)], 1)
        folds = (1 - smooth(1.6 * fold, 3.2 * fold, np.interp(s, at, joint))) * (0.5 - 0.5 * np.cos(2 * math.pi * run / fold))
        rr = rr * (1 - 0.13 * folds)[:, None]
        rr[-1] *= 0.05
        body = sweep(fine, rr, sides)
        start = len(v)
        for i in range(m):
            q = run[i]
            w = {}
            for j, b in enumerate(names):
                lo, hi = long[j], long[j + 1]
                soft = 1.8 * fold
                share = (smooth(lo - soft, lo + soft, q) if j else 1.0) * (1 - smooth(hi - soft, hi + soft, q) if j + 1 < len(names) else 1.0)
                if share > 0.004:
                    w[b] = float(share)
            total = sum(w.values())
            up = q / (9 * fold)  # nine folds to a sheet
            up = 1 - abs(up % 2 - 1)
            for k in range(sides + 1):
                v.append(Vector(body[i, k % sides]))
                uv.append((k / sides, up))
                weights.append({b: x / total for b, x in w.items()})
        quads = tube_faces(m, sides, start)
        q = quads[len(quads) // 2]
        if (v[q[1]] - v[q[0]]).cross(v[q[2]] - v[q[0]]).dot(v[q[0]] - Vector(fine[m // 2])) < 0:
            quads = [q[::-1] for q in quads]
        f += quads
    return v, f, uv, weights, gone


def feelers(mesh, arm, faces, points, length, face):
    """Feelers as real ones are: a long first joint, an elbow, then many short rings getting thinner, with fine hairs. They replace the
    strings of beads."""
    v, f, uv, weights = [], [], [], []
    gone = [i for i, q in enumerate(faces) if q[1].startswith("Antenna")]
    sides = 14
    for hand in ("L", "R"):
        chain, corners = follow(arm, feeler(arm, hand))
        names = {b.name for b in chain}
        old = np.array([list(points[i]) for p, q in zip(mesh.data.polygons, faces) if q[1] in names for i in p.vertices])
        a, b = np.array(list(corners[0])), np.array(list(corners[-1]))
        d = (b - a) / np.linalg.norm(b - a)
        long = max(np.linalg.norm(b - a), float(((old - a) @ d).max())) * face.get("feel", 1.25)
        out = 1 if a[0] > 0 else -1
        # Up and out to the elbow, then forward and gently down.
        lift = np.array((0.20 * out, -0.05, 0.42))
        first = d + lift
        first /= np.linalg.norm(first)
        elbow = a + first * long * 0.34
        then = d + np.array((0.10 * out, -0.35, -0.10))
        then /= np.linalg.norm(then)
        tip = elbow + then * long * 0.72 + np.array((0, 0, -0.16 * long))
        t = np.linspace(0, 1, 160)
        bow = elbow + then * long * 0.40 + np.array((0, 0, 0.05 * long))
        knots = np.array([a - first * 0.03 * length, a + first * long * 0.17, elbow, (elbow + bow) / 2 + np.array((0, 0, 0.012 * long)), bow, tip])
        run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(knots, axis=0), axis=1))])
        line = np.stack([np.interp(t * run[-1], run, knots[:, q]) for q in range(3)], 1)
        for _ in range(26):
            line[1:-1] = (line[:-2] + 2 * line[1:-1] + line[2:]) / 4
        thick = face.get("thick", 0.030) * length
        elbow_at = run[2] / run[-1]
        r = thick * np.where(t < elbow_at, 0.95 + 0.25 * np.exp(-(t / 0.04) ** 2) + 0.12 * smooth(0.6 * elbow_at, elbow_at, t), 0.92 * (1 - 0.80 * ((t - elbow_at) / (1 - elbow_at)) ** 0.8))
        rings = 24
        along = np.clip((t - elbow_at) / (1 - elbow_at), 0, 1)
        saw = (along * rings) % 1
        r = r * np.where(t < elbow_at, 1.0, 0.86 + 0.16 * np.sin(math.pi * saw) ** 0.5)  # a waist between two rings
        r = r * (1 - 0.32 * np.exp(-((t - elbow_at) / 0.012) ** 2))
        r[-1] *= 0.1
        body = sweep(line, np.repeat(r[:, None], sides, 1), sides)
        start = len(v)

        def held(q):
            if len(chain) == 1:
                return {chain[0].name: 1.0}
            x = float(smooth(0.40, 0.55, q))
            return {chain[0].name: 1 - x, chain[1].name: x}
        for i in range(len(t)):
            for k in range(sides + 1):
                v.append(Vector(body[i, k % sides]))
                uv.append((k / sides, 0.5 * t[i] / elbow_at if t[i] < elbow_at else 0.5 + 0.5 * along[i]))
                weights.append(held(t[i]))
        quads = tube_faces(len(t), sides, start)
        q = quads[len(quads) // 2]
        if (v[q[1]] - v[q[0]]).cross(v[q[2]] - v[q[0]]).dot(v[q[0]] - Vector(line[len(t) // 2])) < 0:
            quads = [q[::-1] for q in quads]
        f += quads
        rng = np.random.default_rng(5)
        way = np.gradient(line, axis=0)
        way /= np.linalg.norm(way, axis=1)[:, None]
        for _ in range(190):  # fine hairs, slanting to the tip
            i = int(rng.integers(6, len(t) - 3))
            k = int(rng.integers(sides))
            root = body[i, k]
            off = (root - line[i]) / (np.linalg.norm(root - line[i]) + 1e-9)
            hair = off * 0.8 + way[i] * 0.7 + rng.normal(0, 0.12, 3)
            hair *= thick * rng.uniform(0.55, 1.1) / np.linalg.norm(hair)
            wide = np.cross(hair, way[i])
            wide *= thick * 0.045 / (np.linalg.norm(wide) + 1e-9)
            j = len(v)
            for q in (root - wide - off * thick * 0.05, root + wide - off * thick * 0.05, root + hair):
                v.append(Vector(q))
                uv.append((0.5, 0.02))
                weights.append(held(t[i]))
            f += [(j, j + 1, j + 2), (j + 2, j + 1, j)]
    return v, f, uv, weights, gone


def feeler_picture(tint):
    """Dark horn: smooth on the first joint, then rings with a pale thin seam between two and fine pits."""
    rng = np.random.default_rng(23)
    v, u = np.mgrid[0:SIZE, 0:SIZE].astype(np.float32) / SIZE
    soft, fine, dust = grain(rng, 7), grain(rng, 50), grain(rng, 230)
    ring = np.clip((v - 0.5) * 2, 0, 1) * 24
    saw = ring % 1
    seam = np.where(v > 0.5, np.exp(-(np.minimum(saw, 1 - saw) / 0.10) ** 2), 0)
    pits = smooth(0.45, 0.8, grain(rng, 150))
    dark, pale = np.array((0.050, 0.026, 0.018), np.float32) * np.array(tint, np.float32), np.array((0.30, 0.15, 0.075), np.float32)
    base = dark * (1 + 0.35 * soft + 0.35 * fine + 0.25 * dust)[..., None] * (1 - 0.5 * pits)[..., None]
    base = base * (1 - 0.65 * seam[..., None]) + pale * 0.65 * seam[..., None] * (1 + 0.2 * fine)[..., None]
    height = 0.004 * fine + 0.003 * dust - 0.007 * pits - 0.006 * seam
    gy, gx = np.gradient(height, 2 / SIZE)
    n = np.dstack([-gx, -gy, np.ones_like(gx)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    base = np.clip(base, 0, 1)
    srgb = np.where(base <= 0.0031308, base * 12.92, 1.055 * np.clip(base, 1e-6, None) ** (1 / 2.4) - 0.055)
    return srgb, np.dstack([1 - 0.35 * seam, 0.32 + 0.06 * fine + 0.05 * dust + 0.25 * pits + 0.15 * seam, np.zeros_like(seam)]), n * 0.5 + 0.5


def feeler(arm, side):
    """The feeler's first bone: some have one, some two."""
    return next(b for b in ("Antenna" + side, "Antenna" + side + "1") if b in arm.data.bones)


def restless(arm, action):
    """Quick flicks of the feelers and short glances of the head on top of the idle clip, as real insects do. Loops as before."""
    ad = arm.animation_data or arm.animation_data_create()
    for t in ad.nla_tracks:
        t.mute = True
    ad.action = action
    ad.action_slot = action.slots[0]
    first, last = (int(round(q)) for q in action.frame_range)
    span = last - first
    # (bone, share of the clip, frames it takes, axis, degrees)
    flicks = [("AntennaL", 0.10, 7, "X", 17), ("AntennaR", 0.15, 6, "X", -14), ("AntennaR", 0.34, 8, "Z", 18), ("AntennaL", 0.47, 6, "Z", -15),
              ("AntennaL", 0.70, 7, "X", -16), ("AntennaR", 0.74, 7, "X", 18), ("AntennaL", 0.88, 5, "Z", 12)]
    glances = [(0.28, 0.42, 7.0, -3.0), (0.60, 0.80, -6.0, 4.0)]  # from, to, turned, tilted
    flicks = [(feeler(arm, name[-1]), *rest) for name, *rest in flicks]
    bones = ["Head", feeler(arm, "L"), feeler(arm, "R")]
    held = {}
    for f in range(first, last + 1):
        bpy.context.scene.frame_set(f)
        for b in bones:
            held[b, f] = arm.pose.bones[b].matrix_basis.to_quaternion()
    axes = {"X": Vector((1, 0, 0)), "Y": Vector((0, 1, 0)), "Z": Vector((0, 0, 1))}
    for b in bones:
        bone = arm.pose.bones[b]
        bone.rotation_mode = "QUATERNION"
        before = None
        for f in range(first, last + 1):
            t = (f - first) / span
            q = held[b, f].copy()
            if b == "Head":
                for t0, t1, turn, tilt in glances:
                    share = float(smooth(t0, t0 + 0.035, t) * (1 - smooth(t1, t1 + 0.045, t)))
                    # In the head's own space: its length is the bone's Y.
                    q = q @ Quaternion(axes["Z"], math.radians(turn * share)) @ Quaternion(axes["Y"], math.radians(tilt * share))
            for name, at, takes, axis, degrees in flicks:
                if name == b:
                    x = (t - at) * span / takes
                    if 0 < x < 2.4:
                        q = q @ Quaternion(axes[axis], math.radians(degrees * math.sin(math.pi * min(1.0, x ** 0.6 / 2.4 ** 0.6))))
            if before is not None and before.dot(q) < 0:
                q.negate()
            before = q
            bone.rotation_quaternion = q
            bone.keyframe_insert("rotation_quaternion", frame=f)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=SRC)
    for o in [o for o in bpy.data.objects if o.name.startswith("Icosphere")]:
        bpy.data.objects.remove(o)
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    mesh = max((o for o in bpy.data.objects if o.type == "MESH"), key=lambda o: len(o.data.polygons))
    name = os.path.splitext(os.path.basename(OUT))[0]
    face = FACES[name]
    arm.data.pose_position = "REST"
    bpy.context.view_layer.update()
    world = mesh.matrix_world
    index = mesh.vertex_groups["Head"].index
    head = [any(g.group == index and g.weight > 0.6 for g in v.groups) for v in mesh.data.vertices]
    points = [world @ v.co for v in mesh.data.vertices]
    tree = BVHTree.FromPolygons(points, [p.vertices[:] for p in mesh.data.polygons if all(head[i] for i in p.vertices)])
    ys = np.percentile([p.y for p, h in zip(points, head) if h], (1, 99))
    length = ys[1] - ys[0]
    root = arm.matrix_world @ arm.data.bones[feeler(arm, "L")].head_local
    patch = Patch()
    slope = Vector((0, -face["lies"][0], face["lies"][1]))
    for side in (1, -1):
        looks = Vector((face["looks"][0] * side, -face["looks"][1], face["looks"][2])).normalized()
        aim = Vector((face.get("out", 0) * length * side, root.y + face["at"][0] * length, root.z + face["at"][1] * length))
        hit = tree.ray_cast(aim + looks * length * 2, -looks)
        patch.dome(tree, hit[0], looks, slope, face["long"] * length, face["wide"] * length, face["bulge"] * length)
    if "boss" in face:  # a hole in the crown with flesh coming out of it, closed by a boss of shell
        back, up, long, wide = (q * length for q in face["boss"])
        looks = Vector((0, -0.55, 1)).normalized()
        place = Vector((0, root.y + back, root.z + up))
        # It wears the shell of the brow under it: the body's own picture, taken from there.
        layer = mesh.data.uv_layers.active.data
        brow = Vector((0, root.y + face["brow"][0] * length, root.z + face["brow"][1] * length))
        faces = [p for p in mesh.data.polygons if all(head[i] for i in p.vertices)]
        front = Vector((0, -1, 0.6)).normalized()

        def worn(a, b):
            hit = tree.ray_cast(brow + Vector((a * 0.8, 0, b * 0.8)) + front * length, -front)
            p = faces[hit[2]]
            for i in range(1, len(p.vertices) - 1):
                corners = [points[p.vertices[k]] for k in (0, i, i + 1)]
                w = [q if q > 0 else 0.0 for q in barycentric_transform(hit[0], *corners, Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)))]
                uv = [layer[p.loop_start + k].uv for k in (0, i, i + 1)]
                if i == len(p.vertices) - 2 or intersect_point_tri(hit[0], *corners):
                    total = sum(w) or 1.0
                    return tuple(sum(q * v[n] for q, v in zip(w, uv)) / total for n in (0, 1))
        patch.dome(tree, place, looks, Vector((1, 0, 0)), long, wide, wide * 0.36, shell=worn)
    r = face["small"] * length
    for x, y in ((0, 0), (1.7, 2.3), (-1.7, 2.3)):
        place = Vector((x * r, root.y + face["crown"] * length + y * r, points[0].z + 9 * length))
        hit = tree.ray_cast(place, Vector((0, 0, -1)))
        patch.dome(tree, hit[0], hit[1] if hit[1].z > 0 else -hit[1], slope, r * 1.35, r * 1.35, r * 0.9, rings=16, sides=36)
    # Nothing of the head comes up through an eye: spikes, hairs and flesh under it go.
    gone = [p.index for p in mesh.data.polygons if head[p.vertices[0]] and any(all(c(points[i]) for i in p.vertices) for c in patch.under)]
    faces = limb(mesh, arm)
    flakes = scraps(mesh, arm, faces, points)
    gone += flakes
    added = []  # (points, faces, uv, what each point hangs on, its material)
    if "neck" in face:
        skin = neck(mesh, faces, points, face["neck"])
        added.append((*skin[:3], [{"Head": w, "Thorax": 1 - w} for w in skin[3]], "_Neck"))
        low, high = face["neck"][1][0] - 0.08, face["neck"][0][0]
        gone += [i for i, (c, bone, soft) in enumerate(faces) if soft and bone in ("Thorax", "Head") and low < c.y < high and abs(c.x) < 0.62]
    inner = legs(mesh, arm, faces, points, length)
    added.append((*inner[:4], "_Neck"))
    horns = feelers(mesh, arm, faces, points, length, face)
    added.append((*horns[:4], "_Feeler"))
    gone += inner[4] + horns[4]
    print("FLAKES", len(flakes), "LEGS", len(inner[1]), "FEELERS", len(horns[1]))
    if face.get("solid"):
        floor = floors(mesh)
        print("FLOORS", len(floor))
        gone = [i for i in gone if i not in floor]
    gone = sorted(set(gone))
    bm = bmesh.new()
    bm.from_mesh(mesh.data)
    bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.faces[i] for i in gone], context="FACES")
    bm.to_mesh(mesh.data)
    bm.free()
    if face.get("solid"):
        solid(mesh, arm)
    me = bpy.data.meshes.new("eyes")
    eyes, eyed = len(patch.v), len(patch.f)
    slots = ["", "", "_Neck", "_Feeler"]
    slot, hangs = [], []
    for v, f, uv, on, kind in added:
        first = len(patch.v)
        patch.v += v
        patch.f += [[first + i for i in q] for q in f]
        patch.uv += uv
        hangs += on
        slot += [slots.index(kind)] * len(f)
    me.from_pydata([world.inverted() @ v for v in patch.v], [], patch.f)
    me.materials.append(material(name + "_Eyes", paint(face["wide"] / face["long"], face["tint"])))
    own = next(m for m in mesh.data.materials if m.name.endswith("_Chitin"))
    me.materials.append(own)
    me.materials.append(material(name + "_Neck", neck_picture()))
    me.materials.append(material(name + "_Feeler", feeler_picture(face["tint"])))
    layer = me.uv_layers.new(name=mesh.data.uv_layers.active.name)
    for poly in me.polygons:
        poly.use_smooth = True
        poly.material_index = slot[poly.index - eyed] if poly.index >= eyed else 1 if poly.index in patch.shells else 0
        for li in poly.loop_indices:
            layer.data[li].uv = patch.uv[me.loops[li].vertex_index]
    for kind in mesh.data.color_attributes:  # the body's tints: without them the new parts come out black
        seen = np.empty(len(kind.data) * 4, np.float32)
        kind.data.foreach_get("color", seen)
        mine = me.color_attributes.new(kind.name, kind.data_type, kind.domain)
        mine.data.foreach_set("color", np.tile(np.median(seen.reshape(-1, 4), axis=0), len(mine.data)).astype(np.float32))
    o = bpy.data.objects.new("eyes", me)
    bpy.context.scene.collection.objects.link(o)
    o.matrix_world = world.copy()
    for g in mesh.vertex_groups:
        o.vertex_groups.new(name=g.name)
    o.vertex_groups["Head"].add(list(range(eyes)), 1.0, "REPLACE")
    for i, on in enumerate(hangs):
        for bone, w in on.items():
            if w > 0:
                o.vertex_groups[bone].add([eyes + i], w, "REPLACE")
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    mesh.select_set(True)
    bpy.context.view_layer.objects.active = mesh
    bpy.ops.object.join()
    arm.data.pose_position = "POSE"
    restless(arm, next(a for a in bpy.data.actions if a.name.startswith("Idle")))
    bpy.ops.export_scene.gltf(filepath=OUT, export_format="GLB", export_animation_mode="ACTIONS", export_image_format="AUTO", export_yup=True, export_apply=False)
    print("EYES", name, os.path.getsize(OUT) // 1024, "KB", len(patch.f), "faces")


main()
