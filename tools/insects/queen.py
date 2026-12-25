"""Makes the queen of the insect lair (docs/design/insect-lair.md): the ravager's head, thorax, legs and scythes at nearly twice
the size, and in place of its abdomen a huge brood sac as a termite queen has: pale stretched skin in rings, small dark plates
riding on it, breathing holes along the sides and an egg on its way out. She has shed her wings.

The sac lies on the ground and stays where it lies: in every clip the front moves and the sac only gives and slowly squeezes.

blender -b -P tools/insects/queen.py -- <ravager.glb> <out.glb>
Then tools/insects/surface.py gives her the same shell as the others, and the sac its own skin (`*_Brood`)."""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector, noise

SRC, OUT = map(os.path.abspath, sys.argv[sys.argv.index("--") + 1:][:2])
SCALE = 1.9
RINGS = 9
AROUND, ALONG = 120, 300
START, END = 0.42, 5.55  # metres behind the middle of her body
BONES = [(0.46, 1.78), (2.30, 0.02), (3.90, 0.02), (5.50, 0.02)]  # (y, z): on the ground, so a swelling never sinks into it
CONTACT = Vector((0.0, 2.8, 0.0))  # where the sac holds the ground


def ease(a, b, x):
    t = min(1.0, max(0.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


def ring_at(t):
    """(which ring, how far through it), rings longest in the middle."""
    u = t + 0.045 * math.sin(2 * math.pi * t)
    r = min(RINGS - 1e-6, max(0.0, u * RINGS))
    return int(r), r - int(r)


def middle(t):
    """Half the width, and the height of the axis, before the sac is pressed on the ground."""
    grow = 0.40 + 1.02 * ease(0.10, 0.44, t)
    wide = grow * (1.0 - 0.86 * ease(0.62, 1.03, t) ** 1.5)
    high = 1.62 * (1 - ease(0.02, 0.42, t)) + 1.10 * ease(0.02, 0.42, t)
    return wide, high * (1 - 0.62 * ease(0.70, 1.0, t))


def skin(t, a, lumps=True):
    """A point of the sac: `t` along it, `a` round it from the top."""
    wide, high = middle(t)
    _, q = ring_at(t)
    y = START + (END - START) * t
    big = ease(0.08, 0.3, t)
    # Each ring bulges between two tight folds.
    fold = 1.0 - (0.03 + 0.085 * big) * (abs(2 * q - 1) ** 5) + 0.02 * big * math.sin(math.pi * q)
    x, z = math.sin(a), math.cos(a)
    p = Vector((x * 1.5, y * 1.1, z * 1.5))
    r = wide * fold
    r *= 1.0 + 0.045 * big * noise.noise(p) + 0.020 * big * noise.noise(p * 2.3)
    if lumps:
        # Eggs pressing against the skin, most on the sides; fine creases that run along the body near the folds.
        near = noise.voronoi(Vector((x * wide * 5.2, y * 5.2, z * wide * 5.2)))[0][0]
        r += 0.030 * big * max(0.0, 1.0 - near * 1.7) * ease(-0.2, 0.5, abs(x)) * (1 - 0.75 * ease(0.70, 0.95, t))
        crease = noise.noise(Vector((a * 14.0, y * 1.2, 3.0)))
        r += 0.016 * big * crease * abs(2 * q - 1) ** 2
    z = high + r * z * 0.95
    x = r * x
    # It is heavy: what would hang below the ground spreads to the sides.
    low = 0.30
    if z < low:
        press = (low - z) / low
        x *= 1.0 + 0.10 * min(1.0, press) * big
        z = low * math.exp(-press) if t > 0.0 else z
    return Vector((x, y, z))


def outward(t, a):
    d = 1e-3
    along = skin(min(1, t + d), a, False) - skin(max(0, t - d), a, False)
    round_ = skin(t, a + d, False) - skin(t, a - d, False)
    n = round_.cross(along).normalized()
    c = skin(t, a, False) - Vector((0, START + (END - START) * t, middle(t)[1]))
    return n if n.dot(c) > 0 else -n


class Shape:
    def __init__(self):
        self.v, self.f, self.m = [], [], []
        self.uv = {}  # vertex -> (how near a fold, how far up), for the sac's skin

    def grid(self, rows, mat, close=False, flip=False):
        base, w = len(self.v), len(rows[0])
        for r in rows:
            self.v += [tuple(p) for p in r]
        for i in range(len(rows) - 1):
            for j in range(w if close else w - 1):
                k = (j + 1) % w
                q = (base + i * w + j, base + i * w + k, base + (i + 1) * w + k, base + (i + 1) * w + j)
                self.f.append(q[::-1] if flip else q)
                self.m.append(mat)


def sac(shape):
    rows = [[skin(i / ALONG, 2 * math.pi * j / AROUND) for j in range(AROUND)] for i in range(ALONG + 1)]
    for i in range(ALONG + 1):
        for j in range(AROUND):
            q = ring_at(i / ALONG)[1]
            shape.uv[len(shape.v) + i * AROUND + j] = (abs(2 * q - 1), 0.5 + 0.5 * math.cos(2 * math.pi * j / AROUND))
    shape.grid(rows, "Brood", close=True)
    end = sum(rows[-1], Vector()) / AROUND  # both ends stay open: the thorax and the egg tube close them
    return end


def plate(shape, k):
    """A dark back plate on ring `k`: it was made for a slim insect, so on the swollen skin it is an island."""
    ts = [i / 2000 for i in range(2001) if ring_at(i / 2000)[0] == k]
    a0, a1 = ts[0], ts[-1]
    small = ease(0.10, 0.45, (a0 + a1) / 2) * (1 - ease(0.75, 1.0, (a0 + a1) / 2))
    half = math.radians(72 - 36 * small)
    lo, hi = a0 + (a1 - a0) * (0.16 + 0.05 * small), a0 + (a1 - a0) * (1.04 - 0.20 * small)
    n, m = 26, 48
    top, under = [], []
    for i in range(n + 1):
        u = i / n
        row, below = [], []
        for j in range(m + 1):
            s = 2 * j / m - 1
            reach = 1 - 0.20 * abs(s) ** 3
            wob = 0.05 * noise.noise(Vector((s * 3.0, k * 5.1, u * 2)))
            t = lo + (hi - lo) * (0.5 + (u - 0.5) * (reach + wob))
            a = half * s * (1 - 0.22 * (2 * u - 1) ** 4) * (1 + 0.05 * noise.noise(Vector((u * 4, k * 3.3, s))))
            p, out = skin(t, a, False), outward(t, a)
            keel = 0.050 * max(0.0, 1 - abs(s) * 9) * math.sin(math.pi * min(1, u * 1.05)) ** 0.6
            ribs = 0.012 * math.sin(s * 19 + k) * math.sin(math.pi * u) * (1 - abs(s))
            rim = min(1.0, min(u, 1 - u) * 9, (1 - abs(s)) * 9)
            lift = 0.045 + 0.055 * u ** 3
            row.append(p + out * (lift + (0.030 + keel + ribs) * math.sqrt(max(0.0, rim))))
            below.append(p - out * 0.10 if rim < 1e-6 and u < 0.9 else p + out * (lift - 0.02 - 0.06 * (1 - u)))
        top.append(row)
        under.append(below)
    shape.grid(top, "Chitin", flip=True)
    shape.grid(under, "Chitin")
    border = [(0, j) for j in range(m + 1)] + [(i, m) for i in range(1, n + 1)] + [(n, j) for j in range(m - 1, -1, -1)] + [(i, 0) for i in range(n - 1, 0, -1)]
    shape.grid([[top[i][j] for i, j in border], [under[i][j] for i, j in border]], "Chitin", close=True)
    # Blunt spines along the rear edge, the longest in the middle, leaning back.
    for s in (-0.62, -0.32, 0.0, 0.32, 0.62):
        j = round((s + 1) / 2 * m)
        at, out = top[n - 3][j], outward(hi, half * s)
        size = (0.17 - 0.12 * abs(s)) * (1.15 - 0.35 * small)
        lean = (out * 0.62 + Vector((0, 0.78, 0))).normalized()
        side = lean.cross(out).normalized()
        other = side.cross(lean)
        rows = []
        for i in range(7):
            u = i / 6
            r = size * 0.27 * (1 - u) ** 0.8 + 0.003
            c = at - out * 0.03 + lean * size * u + out * size * 0.22 * u * u
            rows.append([c + side * r * math.cos(b) * 1.2 + other * r * math.sin(b) for b in (2 * math.pi * q / 12 for q in range(12))])
        shape.grid(rows, "Chitin", close=True)


def breathing_hole(shape, k, way):
    ts = [i / 2000 for i in range(2001) if ring_at(i / 2000)[0] == k]
    t, a = ts[int(len(ts) * 0.52)], way * math.radians(82)
    p, out = skin(t, a), outward(t, a)
    side = out.cross(Vector((0, 1, 0))).normalized()
    up = side.cross(out)
    size = 0.10 * (0.6 + 0.5 * middle(t)[0])
    rows = []
    for r, h in ((1.35, -0.45), (1.25, 0.05), (1.05, 0.22), (0.78, 0.20), (0.58, 0.02), (0.42, -0.25), (0.05, -0.32)):
        rows.append([p + (side * math.cos(b) * 0.62 + up * math.sin(b)) * size * r * (1 + 0.06 * math.sin(3 * b + k)) + out * size * h for b in (2 * math.pi * q / 28 for q in range(28))])
    shape.grid(rows, "Chitin", close=True)


def tail(shape, end):
    """The egg tube: three dark flaps round a soft mouth, and an egg half out."""
    rows = []
    for y, r in ((-0.12, 0.17), (0.02, 0.175), (0.10, 0.155), (0.20, 0.15), (0.27, 0.165), (0.29, 0.145), (0.24, 0.115)):
        rows.append([end + Vector((math.sin(b) * r * (1 + 0.04 * math.sin(7 * b)), y, math.cos(b) * r * 0.9)) for b in (2 * math.pi * q / 40 for q in range(40))])
    shape.grid(rows, "Brood", close=True)
    egg = []
    for i in range(15):
        u = math.pi * (i + 0.02) / 14.04
        egg.append([end + Vector((math.sin(b) * 0.112 * math.sin(u), 0.29 - 0.17 * math.cos(u), math.cos(b) * 0.105 * math.sin(u))) for b in (2 * math.pi * q / 28 for q in range(28))])
    shape.grid(egg, "Brood", close=True)
    for way in (0.0, 1.9, -1.9):
        for sign, flip in ((1, True), (-1, False)):
            rows = []
            for i in range(11):
                u = i / 10
                half = 0.62 * (1 - u ** 2.4) + 0.02
                r = 0.182 + 0.03 * math.sin(math.pi * u) - 0.02 * u + 0.012 * sign
                rows.append([end + Vector((math.sin(way + half * s) * r, -0.10 + 0.36 * u, math.cos(way + half * s) * r * 0.9 + 0.01)) for s in np.linspace(-1, 1, 13)])
            shape.grid(rows, "Chitin", flip=flip)


def build(mesh, names):
    shape = Shape()
    end = sac(shape)
    for k in range(RINGS):
        plate(shape, k)
        if 1 <= k:
            for way in (-1, 1):
                breathing_hole(shape, k, way)
    tail(shape, end)
    me = bpy.data.meshes.new("sac")
    me.from_pydata(shape.v, [], shape.f)
    for m in mesh.data.materials:
        me.materials.append(m)
    me.polygons.foreach_set("material_index", [names[m] for m in shape.m])
    me.polygons.foreach_set("use_smooth", [True] * len(shape.f))
    layer = me.uv_layers.new(name=mesh.data.uv_layers.active.name)
    for loop in me.loops:
        layer.data[loop.index].uv = shape.uv.get(loop.vertex_index, (0.6, 0.5))
    o = bpy.data.objects.new("sac", me)
    bpy.context.scene.collection.objects.link(o)
    groups = {n: o.vertex_groups.new(name=n) for n in ("Thorax", "Abdomen1", "Abdomen2", "Abdomen3")}
    joints = [b[0] for b in BONES]
    for i, v in enumerate(shape.v):
        y = v[1]
        w = {"Thorax": 1 - ease(joints[0] - 0.15, joints[0] + 0.35, y)}
        late, last = ease(joints[1] - 0.7, joints[1] + 0.7, y), ease(joints[2] - 0.6, joints[2] + 0.6, y)
        rest = 1 - w["Thorax"]
        w["Abdomen1"], w["Abdomen2"], w["Abdomen3"] = rest * (1 - late), rest * late * (1 - last), rest * late * last
        for n, x in w.items():
            if x > 0.001:
                groups[n].add([i], x, "REPLACE")
    return o


def move(arm, actions, sac):
    """In each clip the sac keeps hold of the ground and gives to the front's movement; a slow squeeze runs down it."""
    scene = bpy.context.scene
    pose = arm.pose.bones
    first, second, third = (pose[f"Abdomen{i}"] for i in (1, 2, 3))
    rest = first.bone.matrix_local.copy()
    for act in actions:
        arm.animation_data.action = act
        if hasattr(arm.animation_data, "action_slot") and act.slots:
            arm.animation_data.action_slot = act.slots[0]
        a, b = (int(round(x)) for x in act.frame_range)
        dead = act.name.startswith("Death")
        heads = []
        for f in range(a, b + 1):
            scene.frame_set(f)
            thorax = pose["Thorax"].matrix @ pose["Thorax"].bone.matrix_local.inverted()
            heads.append(thorax @ rest.translation)
        loops = 1 if b - a < 60 else 2
        for bone in (first, second, third):
            for path in ("rotation_quaternion", "scale", "location"):
                for bag in curve_bags(act):
                    for c in [c for c in bag if c.data_path == f'pose.bones["{bone.name}"].{path}']:
                        bag.remove(c)
            bone.rotation_mode = "QUATERNION"
        for i, f in enumerate(range(a, b + 1)):
            scene.frame_set(f)
            share = (f - a) / max(1, b - a)
            fade = 1 - ease(0.0, 0.8, share) if dead else 1.0
            sink = 0.10 * ease(0.35, 1.0, share) if dead else 0.0
            wave = [0.020 * fade * math.sin(2 * math.pi * (loops * share - lag)) for lag in (0.0, 0.33)]
            squeeze = [(bone, (1 + s + (0.03 if dead else 0) * ease(0.35, 1, share) * (bone == second), 1.0, 1 + s - (sink if bone == second else 0)))
                       for bone, s in ((second, wave[0]), (third, wave[1] - wave[0]))]
            # Pressed down in front it rolls onto its new lowest point: the front lifts, the tail stays, nothing goes under.
            lift = 0.0
            for _ in range(8):
                hold = CONTACT + Vector((0, 0, lift))
                turn = (CONTACT - rest.translation).rotation_difference(hold - heads[i])
                first.matrix = Matrix.Translation(heads[i]) @ turn.to_matrix().to_4x4() @ rest.to_3x3().to_4x4()
                bpy.context.view_layer.update()
                pitch = math.atan2(lift, BONES[3][0] - BONES[1][0])
                lean = Matrix.Translation(hold) @ Matrix.Rotation(-pitch, 4, "X") @ Matrix.Translation(-CONTACT)
                for bone in (second, third):
                    bone.matrix = lean @ bone.bone.matrix_local
                    bpy.context.view_layer.update()
                for bone, s in squeeze:
                    bone.scale = s
                bpy.context.view_layer.update()
                shown = sac.evaluated_get(bpy.context.evaluated_depsgraph_get()).data
                co = np.empty(len(shown.vertices) * 3, np.float32)
                shown.vertices.foreach_get("co", co)
                low = float(co[2::3].min())
                if low > -0.004:
                    break
                lift += 0.01 - low
            for bone in (first, second, third):
                for path in ("rotation_quaternion", "location", "scale"):
                    bone.keyframe_insert(path, frame=f)


def curve_bags(act):
    if hasattr(act, "layers") and act.layers:
        return [bag.fcurves for layer in act.layers for strip in layer.strips for bag in strip.channelbags]
    return [act.fcurves]


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=SRC)
    for o in [o for o in bpy.data.objects if o.name.startswith("Icosphere")]:
        bpy.data.objects.remove(o)
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    mesh = next(o for o in bpy.data.objects if o.type == "MESH")
    actions = list(bpy.data.actions)
    for t in list(arm.animation_data.nla_tracks):
        arm.animation_data.nla_tracks.remove(t)
    arm.data.pose_position = "REST"
    # The front, larger. The clips move bones in metres, so those grow too.
    for v in mesh.data.vertices:
        v.co *= SCALE
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    for b in arm.data.edit_bones:
        b.use_connect = False
    for b in arm.data.edit_bones:
        roll = b.roll
        b.head, b.tail = b.head * SCALE, b.tail * SCALE
        b.roll = roll
    for i in range(3):
        b = arm.data.edit_bones[f"Abdomen{i + 1}"]
        b.head, b.tail = Vector((0, *BONES[i])), Vector((0, *BONES[i + 1]))
        b.align_roll(Vector((0, 0, 1)))
    bpy.ops.object.mode_set(mode="OBJECT")
    for act in actions:
        for bag in curve_bags(act):
            for c in bag:
                if c.data_path.endswith("location"):
                    for k in c.keyframe_points:
                        k.co.y *= SCALE
                        k.handle_left.y *= SCALE
                        k.handle_right.y *= SCALE
    # Off with the old abdomen and the wings.
    gone = {g.index for g in mesh.vertex_groups if g.name.startswith(("Abdomen", "Wing"))}
    drop = [v.index for v in mesh.data.vertices if v.groups and max(v.groups, key=lambda g: g.weight).group in gone]
    bpy.ops.object.select_all(action="DESELECT")
    mesh.select_set(True)
    bpy.context.view_layer.objects.active = mesh
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="DESELECT")
    bpy.ops.object.mode_set(mode="OBJECT")
    for i in drop:
        mesh.data.vertices[i].select = True
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.delete(type="VERT")
    bpy.ops.object.mode_set(mode="OBJECT")
    names = {}
    for i, m in enumerate(mesh.data.materials):
        kind = m.name.rsplit("_", 1)[-1]
        if kind == "Wing":  # its place is taken by the sac's skin (which stays a part of its own: surface.py joins them)
            m = bpy.data.materials.new("Chitinid_Queen_Brood")
            m.use_nodes = True
            mesh.data.materials[i] = m
            kind = "Brood"
        m.name = f"Chitinid_Queen_{kind}"
        names[kind] = i
    o = build(mesh, names)
    o.parent = arm
    lash = o.modifiers.new("Armature", "ARMATURE")
    lash.object = arm
    mesh.name = mesh.data.name = "Chitinid_Queen"
    arm.data.pose_position = "POSE"
    move(arm, actions, o)
    bpy.ops.export_scene.gltf(filepath=OUT, export_format="GLB", export_animation_mode="ACTIONS", export_yup=True, export_apply=False)
    print("QUEEN", os.path.getsize(OUT) // 1024, "KB", sum(len(p.vertices) - 2 for m in (mesh, o) for p in m.data.polygons), "tris")


main()
