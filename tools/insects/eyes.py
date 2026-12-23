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

SRC, OUT = sys.argv[sys.argv.index("--") + 1:][:2]
SIZE = 1024
RIM = 0.80  # the share of the round patch that is eye; the rest is the rim of shell round it
# Where the eye sits and how big, in lengths of the head: back from the feeler's root, up (and `out` to the side), half long, half wide, how far it bulges;
# the way it looks (out, ahead, up); which way it lies (ahead, up); `boss`: a boss of shell over a hole; the crown eyes' place (back from the feelers' roots) and size; its colour.
FACES = {
    "Chitinid_Ravager": dict(at=(0.185, 0.035), long=0.175, wide=0.120, bulge=0.085, looks=(0.86, 0.30, 0.42), lies=(1, -0.42), crown=0.18, small=0.026,
                             tint=(1.0, 1.0, 1.0)),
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


def scraps(mesh, arm, faces, points):
    """Flakes of flesh that came to lie on the outside of a shell."""
    shell = [p for p, f in zip(mesh.data.polygons, faces) if not f[2]]
    tree = BVHTree.FromPolygons(points, [p.vertices[:] for p in shell])
    out = []
    for i, (c, bone, soft) in enumerate(faces):
        if not soft or bone not in arm.data.bones:
            continue
        near, normal, _, d = tree.find_nearest(c, 0.03)
        if near is None:
            continue
        b = arm.data.bones[bone]
        a, z = arm.matrix_world @ b.head_local, arm.matrix_world @ b.tail_local
        t = max(0.0, min(1.0, (c - a).dot(z - a) / max(1e-9, (z - a).length_squared)))
        away = (c - a.lerp(z, t)).normalized()
        if normal.dot(away) > 0.35 and (c - near).dot(normal) > 0.0005:
            out.append(i)
    return out


def tuck(mesh, arm, faces, points):
    """Flesh whose corners stuck out through the shell over it is drawn in under it, seen from the bone it is on."""
    shell = {}
    for p, (_, bone, soft) in zip(mesh.data.polygons, faces):
        if not soft:
            shell.setdefault(bone, []).append(p.vertices[:])
    trees = {}
    back = mesh.matrix_world.inverted()
    moved = set()
    for p, (_, bone, soft) in zip(mesh.data.polygons, faces):
        if not soft or bone not in arm.data.bones or bone not in shell or not bone.startswith("Shoulder"):  # the closed balls only
            continue
        if bone not in trees:
            b = arm.data.bones[bone]
            trees[bone] = BVHTree.FromPolygons(points, shell[bone]), arm.matrix_world @ b.head_local, arm.matrix_world @ b.tail_local
        tree, a, z = trees[bone]
        for i in p.vertices:
            if i in moved:
                continue
            c = points[i]
            t = max(0.15, min(0.85, (c - a).dot(z - a) / max(1e-9, (z - a).length_squared)))
            mid = a.lerp(z, t)
            way = c - mid
            hit = tree.ray_cast(mid, way.normalized(), way.length * 1.08)
            if hit[0] is not None and way.length > 1e-5:
                points[i] = mid + way.normalized() * hit[3] * 0.90
                mesh.data.vertices[i].co = back @ points[i]
                moved.add(i)
    return len(moved)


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
    print("FLAKES", len(flakes), "TUCKED", tuck(mesh, arm, faces, points))
    gone += flakes
    skin = None
    if "neck" in face:
        skin = neck(mesh, faces, points, face["neck"])
        low, high = face["neck"][1][0] - 0.08, face["neck"][0][0]
        gone += [i for i, (c, bone, soft) in enumerate(faces) if soft and bone in ("Thorax", "Head") and low < c.y < high and abs(c.x) < 0.62]
    gone = sorted(set(gone))
    bm = bmesh.new()
    bm.from_mesh(mesh.data)
    bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.faces[i] for i in gone], context="FACES")
    bm.to_mesh(mesh.data)
    bm.free()
    me = bpy.data.meshes.new("eyes")
    eyes, eyed = len(patch.v), len(patch.f)
    if skin:
        patch.v += skin[0]
        patch.f += [[eyes + i for i in q] for q in skin[1]]
        patch.uv += skin[2]
    me.from_pydata([world.inverted() @ v for v in patch.v], [], patch.f)
    me.materials.append(material(name + "_Eyes", paint(face["wide"] / face["long"], face["tint"])))
    own = next(m for m in mesh.data.materials if m.name.endswith("_Chitin"))
    me.materials.append(own)
    if skin:
        me.materials.append(material(name + "_Neck", neck_picture()))
    layer = me.uv_layers.new(name=mesh.data.uv_layers.active.name)
    for poly in me.polygons:
        poly.use_smooth = True
        poly.material_index = 2 if poly.index >= eyed else 1 if poly.index in patch.shells else 0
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
    for i in range(eyes, len(me.vertices)):  # the neck bends between the body and the head
        o.vertex_groups["Head"].add([i], skin[3][i - eyes], "REPLACE")
        o.vertex_groups["Thorax"].add([i], 1 - skin[3][i - eyes], "REPLACE")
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
