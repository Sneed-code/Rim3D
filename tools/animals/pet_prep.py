"""Puts one shared dog-and-cat skeleton into the pets of assets/animal_art.json that have a `pet` block, and gives
them all the movements they need (docs/design/animal-ways.md "Dogs and cats").

Why: the best-looking free dogs and cats come with every kind of skeleton (52 to 839 bones) and few clips, while the
best free clips sit on a dog whose body we don't use. So every body gets the same 35 bones at its own joints (its skin
weights are gathered onto them), and any clip is carried over as "how far has this bone turned from standing", with the
paws then put back on the ground by bending the legs.

  - `joints` in tools/animals/pet_rigs.json says for each kind of source skeleton which of its bones is which joint
  - a clip in `clips` comes from a file and a name: {"rig": "feral", "from": "Sit_Idle"}. {"rig": "own"} plays the
    body's own clip. "frames", "slow", "pingpong" as in wild_prep.py. "then" adds hand-made movement on top (`petted`,
    `eat`, `swipe`), "turns" fixed turns {bone: [x, y, z] degrees}
  - every clip is written at 30 frames a second under the name of its role (Idle, Walk, Sit, Sleep, Petted ...)

  blender -b --factory-startup -P tools/animals/pet_prep.py -- [model ...]

Art step `animal-pet-prep` runs it for every model whose file is missing or older than its source.
"""
import json
import math
import os
import sys
import zipfile

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector
from mathutils.kdtree import KDTree

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
FPS = 30
SIDES = (".L", ".R")

# Bone, its parent. The names are those of the clips' own skeleton.
BONES = [("root", None), ("cog", "root"), ("pelvis", "cog"), ("spine01", "cog"), ("spine02", "spine01"), ("spine03", "spine02"),
         ("neck01", "spine03"), ("neck02", "neck01"), ("head", "neck02"), ("jaw", "head"), ("ear.L", "head"), ("ear.R", "head"),
         ("tail01", "pelvis"), ("tail02", "tail01"), ("tail03", "tail02"), ("tail04", "tail03"), ("tail05", "tail04")]
for _s in SIDES:
    BONES += [("scapula" + _s, "spine03"), ("upperarm" + _s, "scapula" + _s), ("forearm" + _s, "upperarm" + _s),
              ("hand" + _s, "forearm" + _s), ("frontpaw" + _s, "hand" + _s), ("thigh" + _s, "pelvis"), ("shin" + _s, "thigh" + _s),
              ("foot" + _s, "shin" + _s), ("hindpaw" + _s, "foot" + _s)]
NAMES = [b for b, _ in BONES]
PARENT = dict(BONES)
CHILDREN = {n: [c for c in NAMES if PARENT[c] == n] for n in NAMES}
LEGS = [("upperarm" + s, "forearm" + s, "hand" + s, "frontpaw" + s) for s in SIDES] + \
       [("thigh" + s, "shin" + s, "foot" + s, "hindpaw" + s) for s in SIDES]


def say(*words):
    print("pet_prep:", *words, flush=True)


def source_path(path):
    """A file, or a file inside a zip ("a.zip!Folder/b.glb"), unpacked beside it."""
    full = os.path.join(ROOT, path)
    if "!" not in path:
        return full
    pack, inner = full.split("!", 1)
    out = os.path.join(os.path.splitext(pack)[0], *inner.split("/"))
    if not os.path.exists(out) or os.path.getmtime(out) < os.path.getmtime(pack):
        with zipfile.ZipFile(pack) as z:
            data = z.read(inner)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        with open(out, "wb") as f:
            f.write(data)
    return out


def load(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = FPS
    if path.lower().endswith(".fbx"):
        bpy.ops.import_scene.fbx(filepath=path)
    else:
        bpy.ops.import_scene.gltf(filepath=path)
    for obj in bpy.context.scene.objects:
        if obj.animation_data:
            for track in obj.animation_data.nla_tracks:
                track.mute = True
    return max((o for o in bpy.context.scene.objects if o.type == "ARMATURE"), key=lambda o: len(o.data.bones))


def find(names, end):
    """A bone by its name, or by its name without the number Sketchfab puts behind it."""
    exact = [n for n in names if n == end]
    loose = exact or [n for n in names if n.rsplit("_", 1)[0] == end] or [n for n in names if n.startswith(end)]
    if not loose:
        raise SystemExit("no bone %r in %s" % (end, sorted(names)[:80]))
    return loose[0]


def joint_table(rig):
    """Joint -> bone name of the source skeleton; "?" in a name stands for the side (L/R or l/r)."""
    table = {}
    for joint, bone in rig["joints"].items():
        if "?" in bone or joint.endswith(".?"):
            for s in SIDES:
                side = s[1].lower() if rig.get("lower") else s[1]
                table[joint.replace("?", s[1])] = bone.replace("?", side)
        else:
            table[joint] = bone
    return table


def facing(points):
    """The turn about Z that makes the animal look along -Y."""
    ahead = points["neck01"] - points["pelvis"]
    return Matrix.Rotation(-math.pi / 2 - math.atan2(ahead.y, ahead.x), 4, "Z")


def solve(rest, turns, hips, paws=None):
    """Joint places from how far each bone has turned since standing. `paws` {leg index: place} bends the legs to them."""
    at = {"root": rest["root"].copy(), "cog": hips.copy()}
    turns = dict(turns)
    for n in NAMES[2:]:
        up = PARENT[n]
        at[n] = at[up] + turns[up] @ (rest[n] - rest[up])
    if paws:
        for i, (a, b, c, d) in enumerate(LEGS):
            if i not in paws:
                continue
            want = paws[i] - turns[c] @ (rest[d] - rest[c])  # where the wrist or hock must be
            l1, l2 = (rest[b] - rest[a]).length, (rest[c] - rest[b]).length
            line = want - at[a]
            far = line.length
            reach = min(max(far, abs(l1 - l2) * 1.02), (l1 + l2) * 0.998)
            line = line.normalized()
            # The knee stays on the side the clip has it.
            bend = (at[b] - at[a]) - line * (at[b] - at[a]).dot(line)
            if bend.length < 1e-6:
                bend = Vector((0, 1, 0))
            bend.normalize()
            x = (l1 * l1 - l2 * l2 + reach * reach) / (2 * reach)
            knee = at[a] + line * x + bend * math.sqrt(max(l1 * l1 - x * x, 0.0))
            ankle = at[a] + line * reach
            turns[a] = (turns[a] @ (rest[b] - rest[a])).rotation_difference(knee - at[a]) @ turns[a]
            turns[b] = (turns[b] @ (rest[c] - rest[b])).rotation_difference(ankle - knee) @ turns[b]
            at[b], at[c] = knee, ankle
            at[d] = ankle + turns[c] @ (rest[d] - rest[c])
    return at, turns


class Clips:
    """The movements of one source file: every joint's turn since standing, frame by frame, facing -Y."""

    def __init__(self, rig, path=None):
        self.rig = rig
        self.arm = load(source_path(path or rig["file"]))
        self.table = {j: find([b.name for b in self.arm.data.bones], b) for j, b in joint_table(rig).items()}
        rest = {j: self.arm.matrix_world @ self.arm.data.bones[b].matrix_local for j, b in self.table.items()}
        self.turn = facing({j: m.translation for j, m in rest.items()})
        stand = rig.get("stand")
        self.ref = {j: self.turn @ m for j, m in rest.items()}
        if stand:  # the clips' own way of standing, where the bind pose is not one
            self.ref = self.poses(stand, [0])[0]
        self.low = min(self.ref[d].translation.z for _, _, _, d in LEGS)
        self.tall = self.ref["pelvis"].translation.z - self.low

    def poses(self, name, frames=None, slow=1.0, pingpong=False):
        found = [a for a in bpy.data.actions if a.name.strip() == name.strip()] or \
                [a for a in bpy.data.actions if name in a.name]
        if not found:
            raise SystemExit("no clip %r; it has %s" % (name, sorted(a.name for a in bpy.data.actions)))
        action = min(found, key=lambda a: len(a.name))
        data = self.arm.animation_data
        data.action = action
        if data.action_slot is None and action.slots:
            data.action_slot = action.slots[0]
        first, last = action.frame_range
        if frames is not None and len(frames) == 1:
            times = [first + frames[0]]
        else:
            if frames:
                first, last = first + frames[0], first + frames[1]
            count = max(2, int(round((last - first) * slow)) + 1)
            times = [first + (last - first) * i / (count - 1) for i in range(count)]
            if pingpong:
                times = [first + (last - first) * (0.5 - 0.5 * math.cos(math.pi * i / (count - 1))) for i in range(2 * count - 1)]
        out = []
        for t in times:
            bpy.context.scene.frame_set(int(math.floor(t)), subframe=t - math.floor(t))
            world = self.arm.matrix_world
            out.append({j: self.turn @ world @ self.arm.pose.bones[b].matrix for j, b in self.table.items()})
        return out

    def turns(self, what):
        """For each frame: the turns, how the hips moved and where the paws went, in shares of the hip height."""
        frames = self.poses(what["from"], what.get("frames"), float(what.get("slow", 1.0)), what.get("pingpong", False))
        base = self.ref["pelvis"].translation
        usual = {}
        for n in what.get("level", []):  # carried as the body itself carries it: only the swing is taken from the clip
            q = [f[n].to_quaternion() @ self.ref[n].to_quaternion().inverted() for f in frames if n in f]
            if q:
                total = Quaternion((0, 0, 0, 0))
                for x in q:
                    total = Quaternion([a + b * (1 if x.dot(q[0]) >= 0 else -1) for a, b in zip(total, x)])
                usual[n] = total.normalized().inverted()
        away = Vector((0, 0, 0))
        if what.get("onSpot"):
            away = frames[-1]["pelvis"].translation - frames[0]["pelvis"].translation
            away.z = 0
        out = []
        for i, frame in enumerate(frames):
            back = away * (i / max(1, len(frames) - 1))
            if what.get("centre"):
                back = frames[0]["pelvis"].translation - base
                back.z = 0
            turn = {}
            for n in NAMES:
                j = n if n in self.table else None
                up = n
                while j is None and up:
                    up = PARENT[up]
                    j = up if up in self.table else None
                turn[n] = (frame[j].to_quaternion() @ self.ref[j].to_quaternion().inverted()) if j else Quaternion()
            for n, q in usual.items():
                turn[n] = turn[n] @ q
            if what.get("shut"):
                turn["jaw"] = turn["head"]
            turn["cog"] = turn["pelvis"] if "cog" not in self.table else turn["cog"]
            out.append({"turn": turn, "hips": (frame["pelvis"].translation - back - base) / self.tall,
                        "paws": [(frame[d].translation - back - self.ref[d].translation) / self.tall for _, _, _, d in LEGS]})
        return out


# ---- Hand-made movement on top of a clip: each gets a frame's turns and returns nothing. t runs 0..1 over the clip.

def add(frame, bone, x=0.0, y=0.0, z=0.0, whole=True):
    """Turns a bone, and all that hangs from it, in degrees about the world's axes (it faces -Y: +x nods down)."""
    spin = Matrix.Rotation(math.radians(z), 3, "Z") @ Matrix.Rotation(math.radians(y), 3, "Y") @ Matrix.Rotation(math.radians(x), 3, "X")
    spin = spin.to_quaternion()
    todo = [bone]
    while todo:
        n = todo.pop()
        frame["turn"][n] = spin @ frame["turn"][n]
        if whole:
            todo += CHILDREN[n]


def wave(t, times, ahead=0.0):
    return math.sin(2.0 * math.pi * (times * t + ahead))


def petted(frame, t, seconds, rules):
    """Being stroked: the head comes up into the hand and rolls, the ears go back, the tail wags (dog) or stands (cat)."""
    cat = rules.get("cat", False)
    slow = max(1, round(seconds / 2.4))
    push = 0.5 + 0.5 * wave(t, slow)
    add(frame, "neck01", x=-5 - 6 * push, z=7 * wave(t, slow, 0.2))
    add(frame, "head", x=-6 - 9 * push, y=(16 if cat else 11) * wave(t, slow, 0.25), z=6 * wave(t, slow, 0.4))
    for s, side in (("L", 1), ("R", -1)):
        add(frame, "ear." + s, x=-14 - 8 * push, y=side * 10)
    if cat:
        add(frame, "spine02", x=-5 * push)      # the back rises to the hand
        add(frame, "spine03", x=6 * push)
        lift = rules.get("tail", 55)
        for i, share in enumerate((0.55, 0.2, 0.12, 0.08, 0.05)):
            add(frame, "tail0%d" % (i + 1), x=lift * share, z=(3 + 3 * i) * wave(t, slow, -0.1 * i))
    else:
        wags = max(2, round(seconds * 2.6))
        for i in range(5):
            add(frame, "tail0%d" % (i + 1), x=rules.get("tail", 14) if i == 0 else 0, z=(17 - 2 * i) * wave(t, wags, -0.07 * i))
        add(frame, "pelvis", z=2.5 * wave(t, wags, 0.1))
        add(frame, "jaw", x=6 + 3 * wave(t, wags))


def bow(frame, down):
    add(frame, "cog", x=0.14 * down)  # the front of the body dips a little
    for bone, share in (("spine03", 0.12), ("neck01", 0.62), ("neck02", 0.15), ("head", -0.6)):
        add(frame, bone, x=down * share)


def eat(frame, t, seconds, rules):
    """Head down at the bowl: small bites and chewing."""
    bites = max(2, round(seconds * 2.2))
    chew = 0.5 + 0.5 * wave(t, bites)
    bow(frame, rules["bowed"])
    add(frame, "neck01", x=2.5 * wave(t, max(1, round(seconds / 1.5))))
    add(frame, "head", x=2 * wave(t, bites, 0.2), y=3 * wave(t, max(1, round(seconds / 3))))
    add(frame, "jaw", x=9 * chew)


def swipe(frame, t, seconds, rules):
    """A cat's strike: up on the back, right paw raised, hit down and forward twice."""
    def bump(a, b):
        return math.sin(math.pi * min(max((t - a) / (b - a), 0.0), 1.0))
    rear = bump(0.05, 0.95)
    add(frame, "spine01", x=-6 * rear)
    add(frame, "neck01", x=8 * rear)
    for i in range(1, 4):
        add(frame, "tail0%d" % i, x=9 * rear, z=8 * wave(t, 3, -0.1 * i))
    for s in ("L", "R"):
        add(frame, "ear." + s, x=-28 * rear)
    add(frame, "jaw", x=16 * rear)
    for leg, a, b in ((1, 0.15, 0.5), (0, 0.5, 0.85)):
        up = bump(a, b)
        reach = math.sin(math.pi * min(max((t - a) / (b - a), 0.0), 1.0) ** 1.8)
        frame["paws"][leg] = frame["paws"][leg] + Vector((0.12 * up * (1 if leg else -1), -0.55 * reach, 0.62 * up))
        add(frame, "hand" + SIDES[leg], x=-45 * up)


MADE = {"petted": petted, "eat": eat, "swipe": swipe}


def gather(body, arm, rig, table):
    """The body's own skin weights, on the shared bones: each source bone gives its share to the joint it belongs to."""
    joints = {b: j for j, b in table.items()}
    names = [b.name for b in arm.data.bones]
    owner = {}
    for end, joint in rig.get("also", {}).items():
        for s in ([".L", ".R"] if "?" in end else [""]):
            side = s[1:].lower() if rig.get("lower") else s[1:]
            for n in names:
                if n.startswith(end.replace("?", side)):
                    owner[n] = joint.replace("?", s[1:])
    heads = {j: arm.matrix_world @ arm.data.bones[b].head_local for j, b in table.items()}

    def owned(name):
        bone = arm.data.bones[name]
        while bone:
            if bone.name in owner:
                return owner[bone.name]
            if bone.name in joints:
                return joints[bone.name]
            bone = bone.parent
        here = arm.matrix_world @ arm.data.bones[name].head_local
        return min(heads, key=lambda j: (heads[j] - here).length)

    index = {g.index: owned(g.name) for g in body.vertex_groups if g.name in arm.data.bones}
    lost = {g.index for g in body.vertex_groups if g.name in arm.data.bones and any(g.name.startswith(x) for x in rig.get("ignore", []))}
    weights = np.zeros((len(body.data.vertices), len(NAMES)), dtype=np.float32)
    for v in body.data.vertices:
        for g in v.groups:
            if g.group in index and g.group not in lost:
                weights[v.index, NAMES.index(index[g.group])] += g.weight
    # Bits the maker left on no bone of the body (claws) move with the skin they touch.
    bare = np.nonzero(weights.sum(axis=1) < 0.05)[0]
    held = np.nonzero(weights.sum(axis=1) >= 0.05)[0]
    if len(bare) and len(held):
        tree = KDTree(len(held))
        for k in held:
            tree.insert(body.data.vertices[int(k)].co, int(k))
        tree.balance()
        for k in bare:
            weights[k] = weights[tree.find(body.data.vertices[int(k)].co)[1]]
    return weights


def recoat(rules):
    """Repaints the coat: from the old coat's range to other colours. `how` "saddle": from the black saddle to the tan (a
    shepherd's tan becomes a husky's white); "stripes": from a red cat's stripes to its cream, leaving eyes and nose."""
    how = rules["how"]
    before = {}
    for name, stops in rules["stops"].items():
        mats = [m for m in bpy.data.materials if m.name.split(".")[0] == name and m.node_tree]
        for mat in mats:
            for node in mat.node_tree.nodes:
                if node.type != "TEX_IMAGE" or not any(l.to_socket.name == "Base Color" for s in node.outputs for l in s.links):
                    continue
                image = node.image
                px = np.empty(len(image.pixels), dtype=np.float32)
                image.pixels.foreach_get(px)
                px = px.reshape(-1, 4)
                before[image.name] = px[:, :3].copy()
                rgb = px[:, :3].copy()
                warm = np.clip((rgb[:, 0] - rgb[:, 2]) * 2.4, 0.0, 1.0)  # tan is warm, the black saddle is not
                luma = rgb @ np.array([0.3, 0.59, 0.11], dtype=np.float32)
                keep = np.ones(len(rgb), dtype=np.float32)
                if how == "saddle":
                    share = np.clip(warm * 0.75 + luma * 0.9, 0.0, 1.0)
                else:
                    red = (rgb[:, 0] - rgb[:, 2]) / np.maximum(rgb[:, 0], 0.02)
                    low, high = np.percentile(luma, [4, 96])
                    share = np.clip((luma - low) / max(high - low, 0.02), 0.0, 1.0)
                    keep = np.clip((red - 0.12) / 0.1, 0.0, 1.0)
                at = np.array([s[0] for s in stops])
                new = np.stack([np.interp(share, at, [s[1][k] for s in stops]) for k in range(3)], axis=1)
                detail = np.clip(0.55 + 0.45 * luma / np.maximum(0.02, np.interp(share, at, [s[2] for s in stops])), 0.45, 1.25)
                if how == "stripes":
                    detail[:] = 1.0
                px[:, :3] = rgb * (1 - keep[:, None]) + np.clip(new * detail[:, None], 0.0, 1.0) * keep[:, None]
                image.pixels.foreach_set(px.ravel())
                image.update()
                image.pack()
    return before


def paint(body, rest, rules, before):
    """Paints the colour map where the animal is, not where the map is: each rule colours the skin inside a ball round a
    joint [joint, move x y z, radius, soft edge, colour, strength] (moves in shares of head-to-neck length). A colour of
    "own" brings back the colours from before the new coat, times a tint if one is given last (the eyes)."""
    size = (rest["head"] - rest["neck01"]).length
    mesh = body.data
    mesh.calc_loop_triangles()
    for slot, balls in rules.items():
        which = [i for i, m in enumerate(mesh.materials) if m and m.name.split(".")[0] == slot]
        for i in which:
            image = next(l.from_node.image for l in mesh.materials[i].node_tree.links
                         if l.to_socket.name == "Base Color" and l.from_node.type == "TEX_IMAGE")
            wide, high = image.size
            px = np.empty(wide * high * 4, dtype=np.float32)
            image.pixels.foreach_get(px)
            px = px.reshape(high, wide, 4)
            uv = mesh.uv_layers.active.data
            place = np.full((high, wide, 3), np.nan, dtype=np.float32)
            for tri in mesh.loop_triangles:
                if tri.material_index != i:
                    continue
                spots = np.array([mesh.vertices[v].co for v in tri.vertices])
                if min(np.linalg.norm(spots - np.array(rest[b[0]]), axis=1).min() for b in balls) > 3 * size:
                    continue
                corner = np.array([uv[l].uv for l in tri.loops]) * (wide, high)
                x0, y0 = np.floor(corner.min(axis=0) - 1).astype(int)
                x1, y1 = np.ceil(corner.max(axis=0) + 1).astype(int)
                gx, gy = np.meshgrid(np.arange(x0, x1 + 1), np.arange(y0, y1 + 1))
                a, b, c = corner
                area = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
                if abs(area) < 1e-9:
                    continue
                w1 = ((gx + 0.5 - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (gy + 0.5 - a[1])) / area
                w2 = ((b[0] - a[0]) * (gy + 0.5 - a[1]) - (gx + 0.5 - a[0]) * (b[1] - a[1])) / area
                edge = -1.0 / max(1.0, math.sqrt(abs(area)))  # a pixel over the edge, so no seam shows
                inside = (w1 >= edge) & (w2 >= edge) & (w1 + w2 <= 1 - edge)
                where = spots[0] + w1[inside][:, None] * (spots[1] - spots[0]) + w2[inside][:, None] * (spots[2] - spots[0])
                place[gy[inside] % high, gx[inside] % wide] = where
            have = ~np.isnan(place[:, :, 0])
            own = before[image.name].reshape(high, wide, 3)[have] if image.name in before else None
            for joint, x, y, z, radius, soft, colour, strength, *tint in balls:
                middle = np.array(rest[joint]) + np.array((x, y, z)) * size
                centre_x = middle[0] - x * size  # a move to the side counts for both sides
                far = np.linalg.norm(np.abs(place[have] - (centre_x, 0, 0)) * (1, 0, 0) + place[have] * (0, 1, 1)
                                     - (abs(x) * size, middle[1], middle[2]), axis=1) / size
                share = np.clip((radius - far) / soft + 0.5, 0.0, 1.0)[:, None] * strength
                old = px[have][:, :3]
                grain = 0.8 + 0.6 * np.clip(old.mean(axis=1, keepdims=True), 0, 0.5)
                new = own * np.array(tint[0] if tint else (1, 1, 1)) if colour == "own" else np.array(colour) * grain
                mixed = np.clip(old * (1 - share) + new * share, 0.0, 1.0)
                keep = px[have]
                keep[:, :3] = mixed
                px[have] = keep
            image.pixels.foreach_set(px.ravel())
            image.update()
            image.pack()


def smooth_low(values, width):
    """A running lowest-then-mean, so a lift never pops."""
    n = len(values)
    hard = [max(values[max(0, i - width):i + width + 1]) for i in range(n)]
    return [float(np.mean(hard[max(0, i - width):i + width + 1])) for i in range(n)]


def prepare(entry, rigs):
    pet, model = entry["pet"], entry["model"]
    rig = rigs[pet["rig"]]
    # Clips first: each source file is opened once.
    wanted = {}
    for role, what in pet["clips"].items():
        wanted.setdefault(what.get("rig", "own"), []).append(role)
    moves, pace = {}, {}
    for name, roles in wanted.items():
        clips = Clips(rig, pet["from"]) if name == "own" else Clips(rigs[name])
        for role in roles:
            moves[role] = clips.turns(pet["clips"][role])
            known = clips.rig.get("walkM", {}).get(pet["clips"][role]["from"])
            if known:  # the maker's own speed, for legs of this length
                pace[role] = known / clips.tall / float(pet["clips"][role].get("slow", 1.0))

    arm = load(source_path(pet["from"]))
    scene = bpy.context.scene
    drop = tuple(pet.get("drop", []))
    for obj in list(scene.objects):
        if obj.type in ("LIGHT", "CAMERA") or (obj.type == "MESH" and (obj.name.startswith("Icosphere") or not obj.vertex_groups)) or \
                (obj.type == "MESH" and drop and any(m and m.name.startswith(drop) for m in obj.data.materials)):
            bpy.data.objects.remove(obj)
    if arm.animation_data:
        arm.animation_data_clear()
    for action in list(bpy.data.actions):
        bpy.data.actions.remove(action)
    for bone in arm.pose.bones:
        bone.matrix_basis = Matrix.Identity(4)
    scene.frame_set(0)
    bpy.context.view_layer.update()
    table = {j: find([b.name for b in arm.data.bones], b) for j, b in joint_table(rig).items()}
    places = {j: arm.matrix_world @ arm.data.bones[b].head_local for j, b in table.items()}
    for j, b in joint_table({"joints": rig.get("at", {}), "lower": rig.get("lower")}).items():
        places[j] = arm.matrix_world @ arm.data.bones[find([x.name for x in arm.data.bones], b)].head_local
    turn = facing(places)
    eye_heads = {b.name: arm.matrix_world @ b.head_local for b in arm.data.bones if "eye" in b.name}

    bodies = [o for o in scene.objects if o.type == "MESH"]
    skins, meshes = [], []
    for obj in bodies:
        # As it stands in its bind pose: the armature does nothing there, so the vertices are where the world has them.
        world = obj.matrix_world.copy()
        if obj.data.users > 1:
            obj.data = obj.data.copy()
        if obj.data.shape_keys:
            obj.shape_key_clear()
        weights = gather(obj, arm, rig, table)
        obj.modifiers.clear()
        obj.parent = None
        obj.matrix_world = Matrix.Identity(4)
        obj.data.transform(turn @ world)
        obj.vertex_groups.clear()
        for name in NAMES:
            obj.vertex_groups.new(name=name)
        for v, k in zip(*np.nonzero(weights > 0.004)):
            obj.vertex_groups[int(k)].add([int(v)], float(weights[v, k]), "REPLACE")
        meshes.append(obj)
    for obj in list(scene.objects):
        if obj not in meshes:
            bpy.data.objects.remove(obj)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in meshes:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = max(meshes, key=lambda o: len(o.data.vertices))
    if len(meshes) > 1:
        bpy.ops.object.join()
    body = bpy.context.view_layer.objects.active
    body.name = body.data.name = model

    # Real size, over the origin, on the ground.
    co = np.empty(len(body.data.vertices) * 3, dtype=np.float32)
    body.data.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    rest = {j: (turn @ p.to_4d()).to_3d() for j, p in places.items()}
    floor = float(np.percentile(co[:, 2], 0.1))
    shoulder = rest["spine03"].z  # the skeleton's own height; the coat above it doesn't count
    back = co[(np.abs(co[:, 1] - rest.get("scapula.L", rest["upperarm.L"]).y) < 0.12 * (shoulder - floor)) & (np.abs(co[:, 0] - rest["spine03"].x) < 0.1 * (shoulder - floor))]
    withers = float(back[:, 2].max()) if len(back) else shoulder
    scale = float(pet["withersM"]) / (withers - floor)
    middle = Vector(((rest["thigh.L"].x + rest["thigh.R"].x) / 2, (rest["neck01"].y + rest["pelvis"].y) / 2, floor))
    fix = Matrix.Scale(scale, 4) @ Matrix.Translation(-middle)
    body.data.transform(fix)
    rest = {j: (fix @ p.to_4d()).to_3d() for j, p in rest.items()}
    # Joints the source skeleton doesn't have, and the same on both sides.
    if "eyes" in rig:  # places only, for painting: the eyes keep their own colours
        for s in SIDES:
            if "bone" in rig["eyes"]:
                bone = find([b for b in eye_heads], rig["eyes"]["bone"].replace("?", s[1:]))
                rest["eye" + s] = ((fix @ turn) @ eye_heads[bone].to_4d()).to_3d()
            else:
                slot = [i for i, m in enumerate(body.data.materials) if m and m.name.startswith(rig["eyes"]["material"])]
                spots = [body.data.vertices[v].co for q in body.data.polygons if q.material_index in slot for v in q.vertices]
                spots = [c for c in spots if (c.x > rest["neck01"].x) == (s == ".L")]
                rest["eye" + s] = sum(spots, Vector()) / len(spots)
    hip = rest["pelvis"].z
    for joint, where in rig.get("place", {}).items():
        for s in (SIDES if "?" in joint else ("",)):
            a, b, share = where[0].replace("?", s[1:]), where[1].replace("?", s[1:]), where[2]
            rest[joint.replace("?", s[1:])] = rest[a].lerp(rest[b], share) + Vector(where[3] if len(where) > 3 else (0, 0, 0)) * hip
    rest["root"] = Vector((0, 0, 0))
    rest["cog"] = rest["pelvis"].copy()
    for n in NAMES:
        if n not in rest:  # a joint this body has no skin for
            rest[n] = rest[PARENT[n]].copy()
    for j, move in pet.get("nudge", {}).items():
        rest[j] = rest[j] + Vector(move)

    body.data.vertices.foreach_get("co", co := np.empty(len(body.data.vertices) * 3, dtype=np.float32))
    co = co.reshape(-1, 3)
    for first, rule in rig.get("split", {}).items():
        for s in (SIDES if "?" in first else ("",)):
            one, two, a, b = [x.replace("?", s[1:]) for x in [first] + rule[:3]]
            line = np.array(rest[b] - rest[a])
            along = ((co - np.array(rest[a])) @ line) / float(line @ line)
            share = np.clip((along - rule[3]) / rule[4] + 0.5, 0.0, 1.0)
            from_group, to_group = body.vertex_groups[one], body.vertex_groups[two]
            for v in body.data.vertices:
                have = next((g.weight for g in v.groups if g.group == from_group.index), 0.0)
                if have > 0.0 and share[v.index] > 0.0:
                    was = next((g.weight for g in v.groups if g.group == to_group.index), 0.0)
                    to_group.add([v.index], was + have * float(share[v.index]), "REPLACE")
                    from_group.add([v.index], have * float(1.0 - share[v.index]), "REPLACE")

    tris = sum(len(p.vertices) - 2 for p in body.data.polygons)
    want = int(pet.get("tris", 30000))
    if tris > want * 1.05:
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.mesh.remove_doubles(threshold=max(body.dimensions) * 1e-5)
        bpy.ops.object.mode_set(mode="OBJECT")
        thin = body.modifiers.new("Thin", "DECIMATE")
        keep = pet.get("keepWhole")  # hair cards are left alone: thinning tears them
        if keep:
            group = body.vertex_groups.new(name="thinnable")
            slots = {i for i, m in enumerate(body.data.materials) if m and m.name.startswith(tuple(keep))}
            hold = {v for p in body.data.polygons if p.material_index in slots for v in p.vertices}
            group.add([v.index for v in body.data.vertices if v.index not in hold], 1.0, "REPLACE")
            thin.vertex_group = group.name
        thin.ratio = want / sum(len(p.vertices) - 2 for p in body.data.polygons)
        bpy.ops.object.modifier_apply(modifier=thin.name)
        if keep:
            body.vertex_groups.remove(body.vertex_groups["thinnable"])
        if body.data.has_custom_normals:
            bpy.ops.mesh.customdata_custom_splitnormals_clear()
        bpy.ops.object.shade_smooth()

    # The shared skeleton at this body's joints. Every bone points up and is as long as the next: only its place matters.
    data = bpy.data.armatures.new(model + "Rig")
    rigged = bpy.data.objects.new(model + "Rig", data)
    scene.collection.objects.link(rigged)
    bpy.context.view_layer.objects.active = rigged
    bpy.ops.object.mode_set(mode="EDIT")
    for n in NAMES:
        bone = data.edit_bones.new(n)
        bone.head = rest[n]
        bone.tail = rest[n] + Vector((0, 0, 0.05))
        bone.use_deform = True
        if PARENT[n]:
            bone.parent = data.edit_bones[PARENT[n]]
    bpy.ops.object.mode_set(mode="OBJECT")
    skin = body.modifiers.new("Skin", "ARMATURE")
    skin.object = rigged
    body.parent = rigged

    co = np.empty(len(body.data.vertices) * 3, dtype=np.float32)
    body.data.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3).astype(np.float64)
    order = {g.index: NAMES.index(g.name) for g in body.vertex_groups}
    w = np.zeros((len(co), len(NAMES)))
    for v in body.data.vertices:
        for g in v.groups:
            w[v.index, order[g.group]] += g.weight
    w /= np.maximum(w.sum(axis=1), 1e-9)[:, None]
    trunk = [NAMES.index(n) for n in NAMES if n.startswith(("pelvis", "spine", "neck", "head", "scapula", "thigh", "shin", "forearm", "upperarm"))]
    solid = np.nonzero(w[:, trunk].sum(axis=1) > 0.6)[0]
    solid = solid[::max(1, len(solid) // 2500)]
    tall = rest["pelvis"].z - min(rest[d].z for _, _, _, d in LEGS)

    def lowest(at, turns, skin=None):
        skin = solid if skin is None else skin
        z = np.zeros(len(skin))
        for k, n in enumerate(NAMES):
            pull = w[skin, k]
            if pull.max() > 0:
                m = np.array(turns[n].to_matrix())
                z += pull * ((co[skin] - np.array(rest[n])) @ m[2] + at[n].z)
        return float(np.percentile(z, 1.0))

    def skin_of(*bones):
        pull = w[:, [NAMES.index(n) for n in bones]].sum(axis=1)
        found = np.nonzero(pull > min(0.6, 0.7 * float(pull.max())))[0]
        return found[::max(1, len(found) // 900)]

    face = skin_of("head", "jaw")
    behind = skin_of("pelvis", "spine01", "thigh.L", "thigh.R", "shin.L", "shin.R")
    chest = skin_of("spine03", "scapula.L", "scapula.R", "upperarm.L", "upperarm.R")

    def bowl(frame, rules):
        """How far the neck must bow for the mouth to reach the food."""
        low, high = 0.0, 130.0
        for _ in range(16):
            down = (low + high) / 2
            trial = {"turn": dict(frame["turn"])}
            bow(trial, down)
            if lowest(*solve(rest, trial["turn"], rest["cog"]), face) > float(rules.get("to", 0.02)):
                low = down
            else:
                high = down
        return down

    rigged.animation_data_create()
    report, speeds = {}, {}
    for role, frames in moves.items():
        what = pet["clips"][role]
        seconds = (len(frames) - 1) / FPS
        if what.get("then") == "eat":
            what["bowed"] = bowl(frames[0], what)
        for i, frame in enumerate(frames):
            t = i / max(1, len(frames) - 1)
            for bone, xyz in what.get("turns", {}).items():
                add(frame, bone, *xyz)
            if "then" in what:
                MADE[what["then"]](frame, t, seconds, what)
        solved = []
        for frame in frames:
            hips = rest["cog"] + frame["hips"] * tall
            feet = {i: rest[LEGS[i][3]] + p * tall for i, p in enumerate(frame["paws"])}
            solved.append([hips, feet, frame["turn"]])
        # A lying or falling body rests on its own skin, whatever its build: raised out of the ground, or let down on it.
        ground = 0.004
        for turn_no in range(6 if what.get("down") else 3):
            gaps, tips = [], []
            for hips, feet, turns in solved:
                at, turned = solve(rest, turns, hips, None if what.get("limp") else feet)
                if what.get("down"):
                    # Both ends of the body come to rest, then the head.
                    rear, front = ground - lowest(at, turned, behind), ground - lowest(at, turned, chest)
                    span = max((at["spine03"] - at["pelvis"]).length, 0.05)
                    gaps.append(rear)
                    tips.append((math.degrees(math.atan2(rear - front, span)), ground - lowest(at, turned, face)))
                else:
                    gaps.append(ground - lowest(at, turned))
            if not what.get("down"):
                lift = smooth_low([max(0.0, g) for g in gaps], 3)
                for s, up in zip(solved, lift):
                    s[0] = s[0] + Vector((0, 0, up))
                continue
            for i, s in enumerate(solved):
                near = slice(max(0, i - 3), i + 4)
                s[0] = s[0] + Vector((0, 0, float(np.mean(gaps[near]))))
                frame = {"turn": s[2]}
                ahead = s[2]["cog"] @ (rest["spine03"] - rest["pelvis"])
                across = Vector((-ahead.y, ahead.x, 0)).normalized()  # tips the front up or down, wherever it points
                spin = Quaternion(across, math.radians(float(np.clip(np.mean([t[0] for t in tips[near]]), -12, 12))))
                for n in NAMES[1:]:
                    frame["turn"][n] = spin @ frame["turn"][n]
                deep = float(np.mean([t[1] for t in tips[near]]))
                if turn_no and deep > 0:
                    reach = max((rest["head"] - rest["neck01"]).length * 1.8, 0.03)
                    spin = Quaternion(across, -math.asin(min(0.5, deep / reach)))
                    for n in ("neck01", "neck02", "head", "jaw", "ear.L", "ear.R"):
                        frame["turn"][n] = spin @ frame["turn"][n]
        action = bpy.data.actions.new(role)
        action.use_fake_user = True
        rigged.animation_data.action = action
        feet_y = []
        for i, (hips, feet, turns) in enumerate(solved):
            at, turned = solve(rest, turns, hips, None if what.get("limp") else feet)
            feet_y.append([at[d][:] for _, _, _, d in LEGS])
            pose = {}
            for n in NAMES:
                m = turned[n].to_matrix().to_4x4() if n != "root" else Matrix.Identity(4)
                pose[n] = Matrix.Translation(at[n]) @ m @ Matrix.Translation(-rest[n])
            for n in NAMES:
                bone = rigged.pose.bones[n]
                local = data.bones[n].matrix_local
                up = PARENT[n]
                move = pose[up].inverted() @ pose[n] if up else pose[n]
                loc, rot, _ = (local.inverted() @ move @ local).decompose()
                bone.rotation_mode = "QUATERNION"
                if i > 0 and rot.dot(bone.rotation_quaternion) < 0.0:
                    rot.negate()
                bone.location, bone.rotation_quaternion = loc, rot
                bone.keyframe_insert("rotation_quaternion", frame=i)
                if n == "cog" or i in (0, len(solved) - 1) or loc.length > 1e-4:
                    bone.keyframe_insert("location", frame=i)
        rigged.animation_data.action = None
        track = rigged.animation_data.nla_tracks.new()
        track.name = role
        track.strips.new(role, 0, action).name = role
        track.mute = True
        report[role] = len(solved)
        if role in pace:
            speeds[role] = round(100 * pace[role] * tall)
        elif role in ("Walk", "Gallop"):
            points = np.array(feet_y)
            slide = []
            for f in range(4):
                z, y = points[:, f, 2], points[:, f, 1]
                low = z < z.min() + 0.2 * max(np.ptp(z), 1e-6)
                slide += [(y[k + 1] - y[k]) * FPS for k in range(len(y) - 1) if low[k] and low[k + 1] and y[k + 1] > y[k]]
            speeds[role] = round(100 * float(np.median(slide))) if slide else 0

    if "coat" in pet:
        before = recoat(pet["coat"])
        paint(body, rest, pet.get("paint", {}), before)
    for image in bpy.data.images:
        if max(image.size) > 2048:
            big = max(image.size)
            image.scale(max(1, image.size[0] * 2048 // big), max(1, image.size[1] * 2048 // big))
            image.pack()
    for mat in bpy.data.materials:
        for node in (mat.node_tree.nodes if mat.node_tree else []):
            if node.type != "BSDF_PRINCIPLED":
                continue
            node.inputs["Emission Strength"].default_value = 0.0
            for link in list(node.inputs["Metallic"].links):
                mat.node_tree.links.remove(link)
            node.inputs["Metallic"].default_value = 0.0
            see = node.inputs["Alpha"]
            if see.is_linked and mat.name.split(".")[0] not in pet.get("hair", []):
                for link in list(see.links):
                    mat.node_tree.links.remove(link)  # skin is solid; only hair cards have holes
                see.default_value = 1.0
    out = os.path.join(ROOT, entry["file"])
    os.makedirs(os.path.dirname(out), exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", export_animations=True, export_animation_mode="NLA_TRACKS",
                              export_force_sampling=True, export_frame_range=False, export_image_format="AUTO", export_image_quality=88)
    now = sum(len(p.vertices) - 2 for p in body.data.polygons)
    size = [round(float(np.ptp(co[:, k])), 2) for k in range(3)]
    say("MADE", json.dumps({"model": model, "tris": [tris, now], "size": size, "clips": report, "speedCm": speeds,
                            "mb": round(os.path.getsize(out) / 1e6, 1)}))


def main():
    with open(os.path.join(ROOT, "assets", "animal_art.json"), encoding="utf-8") as f:
        art = json.load(f)
    with open(os.path.join(ROOT, "tools", "animals", "pet_rigs.json"), encoding="utf-8") as f:
        rigs = json.load(f)
    names = [a for a in ARGS if not a.startswith("--")]
    failed = []
    for entry in art["imports"]:
        if "pet" not in entry or (names and entry["model"] not in names):
            continue
        source = os.path.join(ROOT, entry["pet"]["from"])
        out = os.path.join(ROOT, entry["file"])
        if not os.path.exists(source):
            say("MISSING", entry["model"], entry["pet"]["from"])
            failed.append(entry["model"])
            continue
        if not names and os.path.exists(out) and os.path.getmtime(out) > max(os.path.getmtime(source), os.path.getmtime(__file__)):
            continue
        prepare(entry, rigs)
    if failed:
        raise SystemExit("pet_prep: no source for " + ", ".join(failed))


main()
