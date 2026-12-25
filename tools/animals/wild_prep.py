"""Turns the real animal models of assets/animal_art.json that have a `prep` block into clean GLBs the AnimalArt
commandlet imports as they are (docs/design/animals.md "Prepared models").

Why: the free Sketchfab and Fab animals come in every shape: skeletons in centimetres under a 0.01 node, loose eyes and
stray plants, half a million triangles, one long clip, a walk but no idle. Each one gets the same treatment:

  - parts named in `drop` (by material) and the importer's helpers go; the rest is joined into one skinned mesh
  - it is thinned to `tris` triangles, its textures to 2048 px; parts named in `thin` (by material: triangles) come down first
    (an eye of 24,000 triangles); `mendMap` true puts right the triangles that thinning left across two scraps of the map
    and shades the thinned skin as the full one
  - it is turned to face the same way (`turn`, degrees), stood on the ground over its origin, and scaled to `lengthM`
    metres, nose to tail, with every node's scale at 1
  - `rebind` true makes its idle pose the bind pose, for a file whose own bind pose lies far off
  - each clip in `clips` is played and written again on the clean skeleton, by its role (Idle, Walk ...): a clip's name,
    or {"from": name, "frames": [first, last], "slow": times slower, "pingpong": true} for a piece of one
    A clip may also be made from another: "graze" {"neck": [bones, the head last], "to": 0.1} bows the neck until the
    muzzle is that share of the animal's height off the ground, "gait" {"legs": [[pivot, knee, foot, phase, more bones
    ...]], "swing": degrees, "lift": degrees, "seconds": a stride, "sprawl": true for a lizard, "wave": [spine bones]}
    walks a model that came without a walk. "fourbeat" {"legs": [[top bone, hoof, share of a stride ahead] ...], "calm": n}
    makes a horse's walk out of one stride of its trot: each leg keeps its own movement but steps at its own time (a trot
    lands two by two, a walk one by one), and the back's bounce is cut to `calm` of the trot's. Bones are named by the end
    of their name.
    "act" plays keys over the clip for what a file has no movement for (the T-rex's roar, sleep, flinch and death): see
    act(); the bones it moves are named once in the prep's "rig".
    "hold": bone keeps that bone over one spot (a leap that carries the body off), and with "ahead": [from, to] moves it
    that far forward in metres instead, by the clip's own way; "reverse": true plays it backwards. "slow" below 1 is faster;
    "bold": 1.3 moves the spine, neck and tail (`rig` "bold") that much further; "low": 0.4 makes a leap that much lower.
    {"parts": [clip, clip ...], "join": frames} plays several one after the other, flowing into each other.
  - a clip that carries the body forward is put back on the spot
  - `middle` names a bone of the back to centre it on, sideways
  - `round` 1 cuts every face of a coarse skin in four and rounds it
  - `maps` {material: {"color": file, "normal": file, "rough": n}} gives materials their pictures where the file lost them,
    and `texture` keeps bigger ones than 2048 px
  - `recolour` {"grey": 0..1, "gain": n, "tint": [r, g, b]} works on the colour map (the brown bear's into a polar bear)

It prints how far each walk and run clip carries the feet a second: put those in `walkCm` and `gallopCm`; and for a prep
with a "bite" ({"jaw": bone, "head": bone}) when the jaw shuts in each attack clip and how far ahead of the animal's
middle the mouth is then: put those in `strikeAt` and the def's `race.reach`.

  blender -b --factory-startup -P tools/animals/wild_prep.py -- [--check] [model ...]

Art step `animal-wild-prep` runs it for every model whose file is missing or older than its source.
"""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import barycentric_transform

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
FPS = 30


def say(*words):
    print("wild_prep:", *words, flush=True)


def load(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = FPS
    kind = path.lower().rsplit(".", 1)[-1]
    if kind == "blend":
        bpy.ops.wm.open_mainfile(filepath=path)
        bpy.context.scene.render.fps = FPS
    elif kind == "fbx":
        bpy.ops.import_scene.fbx(filepath=path)
    else:
        bpy.ops.import_scene.gltf(filepath=path)


def skinned(obj):
    return obj.type == "MESH" and any(m.type == "ARMATURE" for m in obj.modifiers)


def clear_tracks():
    for obj in bpy.context.scene.objects:
        if obj.animation_data:
            for track in obj.animation_data.nla_tracks:
                track.mute = True


def play(name):
    """Puts the clip on every object it moves; returns its first and last frame."""
    actions = [a for a in bpy.data.actions if a.name.split("|")[-1].strip() == name]
    if not actions:
        actions = [a for a in bpy.data.actions if a.name.endswith(name)]
    if not actions:
        raise SystemExit("no clip %r; it has %s" % (name, sorted(a.name for a in bpy.data.actions)))
    # A clip that comes twice, for the bones and for the skin's shape keys: the bones' one.
    action = min(actions, key=lambda a: (not any(k.target_id_type == "OBJECT" for k in a.slots), len(a.name)))
    for obj in bpy.context.scene.objects:
        data = obj.animation_data
        if data is None:
            continue
        slot = None
        for track in data.nla_tracks:
            for strip in track.strips:
                if strip.action == action:
                    slot = strip.action_slot
        if slot is not None:
            data.action = action
            data.action_slot = slot
        elif len(data.nla_tracks) == 0 and obj.type == "ARMATURE":
            data.action = action
            if data.action_slot is None and action.slots:
                data.action_slot = action.slots[0]
        elif len(data.nla_tracks):
            data.action = None
    first, last = action.frame_range
    return first, last


def world_poses(arm, times):
    """Each bone's matrix in the world at each time (frames)."""
    scene = bpy.context.scene
    out = []
    for t in times:
        scene.frame_set(int(math.floor(t)), subframe=t - math.floor(t))
        graph = bpy.context.evaluated_depsgraph_get()
        eva = arm.evaluated_get(graph)
        world = eva.matrix_world.copy()
        out.append([world @ bone.matrix for bone in eva.pose.bones])
    return out


def recolour(rules):
    done = set()
    for mat in bpy.data.materials:
        if mat.node_tree is None:
            continue
        for node in mat.node_tree.nodes:
            if node.type != "TEX_IMAGE" or node.image is None or node.image.name in done:
                continue
            if not any(link.to_socket.name == "Base Color" for sock in node.outputs for link in sock.links):
                continue
            image = node.image
            px = np.empty(len(image.pixels), dtype=np.float32)
            image.pixels.foreach_get(px)
            px = px.reshape(-1, 4)
            luma = px[:, :3] @ np.array([0.3, 0.59, 0.11], dtype=np.float32)
            grey = float(rules.get("grey", 0.0))
            rgb = px[:, :3] * (1.0 - grey) + luma[:, None] * grey
            # A lift that keeps the darkest places (nose, eyes, claws) dark.
            floor = float(rules.get("floor", 0.0))
            keep = np.clip((luma - floor) / 0.06, 0.0, 1.0)[:, None]
            lifted = np.power(np.clip(rgb, 0.0, 1.0), float(rules.get("gamma", 1.0))) * float(rules.get("gain", 1.0))
            lifted *= np.array(rules.get("tint", [1, 1, 1]), dtype=np.float32)
            px[:, :3] = np.clip(px[:, :3] * (1.0 - keep) + lifted * keep, 0.0, 1.0)
            image.pixels.foreach_set(px.ravel())
            image.update()
            image.pack()
            done.add(image.name)
    say("recoloured", sorted(done))


def light_materials():
    """A model saved as "unlit" (the anteater) takes no light in the game and stands there black: a normal lit material with its picture."""
    for mat in bpy.data.materials:
        tree = mat.node_tree
        if tree is None or any(n.type == "BSDF_PRINCIPLED" for n in tree.nodes):
            continue
        picture = next((n for n in tree.nodes if n.type == "TEX_IMAGE" and n.image), None)
        end = next((n for n in tree.nodes if n.type == "OUTPUT_MATERIAL"), None)
        if end is None:
            continue
        skin = tree.nodes.new("ShaderNodeBsdfPrincipled")
        skin.inputs["Roughness"].default_value = 0.7
        if picture is not None:
            tree.links.new(picture.outputs["Color"], skin.inputs["Base Color"])
        tree.links.new(skin.outputs["BSDF"], end.inputs["Surface"])
        for node in [n for n in tree.nodes if n not in (skin, picture, end) and n.type not in ("MAPPING", "UVMAP", "TEX_COORD")]:
            tree.nodes.remove(node)
        say("LIT", mat.name, picture.image.name if picture is not None else "no picture")


def tidy_materials(most=2048):
    for image in bpy.data.images:
        if max(image.size) > most:
            big = max(image.size)
            image.scale(max(1, image.size[0] * most // big), max(1, image.size[1] * most // big))
            image.pack()
    for mat in bpy.data.materials:
        if mat.node_tree is None:
            continue
        for node in mat.node_tree.nodes:
            if node.type != "BSDF_PRINCIPLED":
                continue
            strength = node.inputs.get("Emission Strength")
            if strength is not None:
                strength.default_value = 0.0
            metal = node.inputs.get("Metallic")
            if metal is not None:
                for link in list(metal.links):
                    mat.node_tree.links.remove(link)
                metal.default_value = 0.0  # no animal is made of metal
            rough = node.inputs.get("Roughness")
            if rough is not None and not rough.is_linked and rough.default_value < 0.3:
                rough.default_value = 0.7


def foot_speed(poses, ground, size, rate):
    """Metres a second the lowest bones slide back while they are on the ground (an in-place walk's own speed)."""
    points = np.array([[m.translation[:] for m in frame] for frame in poses])  # frames x bones x 3
    if len(points) < 3:
        return 0.0
    low = points[:, :, 2].min(axis=0)
    moves = np.ptp(points[:, :, 1], axis=0)
    feet = [b for b in range(points.shape[1]) if low[b] < ground + 0.12 * size[2] and moves[b] > 0.04 * size[1]]
    speeds = []
    for b in feet:
        z = points[:, b, 2]
        y = points[:, b, 1]
        down = z < z.min() + 0.25 * max(np.ptp(z), 1e-6)
        for i in range(len(y) - 1):
            if down[i] and down[i + 1] and y[i + 1] > y[i]:  # it faces -Y, so a planted foot slides to +Y
                speeds.append((y[i + 1] - y[i]) * rate)
    return float(np.median(speeds)) if speeds else 0.0


def turned(pose, names, pivot, axis, degrees):
    """Turns these bones about a point of the world."""
    move = Matrix.Translation(pivot) @ Matrix.Rotation(math.radians(degrees), 4, axis) @ Matrix.Translation(-pivot)
    for n in names:
        pose[n] = move @ pose[n]


class Rig:
    """The bones by the end of their names, and who hangs from whom."""

    def __init__(self, arm):
        self.names = [b.name for b in arm.data.bones]
        self.up = {b.name: (b.parent.name if b.parent else None) for b in arm.data.bones}
        self.under = {b.name: [b.name] + [c.name for c in b.children_recursive] for b in arm.data.bones}

    def bone(self, end):
        found = [n for n in self.names if n == end] or [n for n in self.names if n.endswith(end)]
        if len(found) != 1:
            raise SystemExit("%d bones end in %r: %s" % (len(found), end, self.names))
        return found[0]


def graze(rig, frames, rules, tall):
    """Bows the neck until the muzzle is near the ground, with a slow nibble."""
    neck = [rig.bone(n) for n in rules["neck"]]
    head = neck[-1]
    share = rules.get("share", [1.0] * len(neck))  # how much of the bow each joint takes
    share = [x / sum(share) for x in share]
    muzzle = rules.get("muzzle", 0.0)  # metres from the head joint to the mouth, along the way it faces
    out = []
    angle = None
    for i, frame in enumerate(frames):
        def bowed(degrees):
            pose = {n: m.copy() for n, m in frame.items()}
            for n, part in zip(neck, share):
                turned(pose, rig.under[n], pose[n].translation.copy(), "X", degrees * part)
            return pose

        def mouth(degrees):
            pose = bowed(degrees)
            ahead = Matrix.Rotation(math.radians(degrees), 3, "X") @ Vector((0.0, -muzzle, -0.35 * muzzle))
            return pose[head].translation.z + ahead.z

        if angle is None:
            low, high = 0.0, float(rules.get("most", 150.0))
            for _ in range(24):
                angle = (low + high) / 2
                if mouth(angle) > float(rules.get("to", 0.06)) * tall:
                    low = angle
                else:
                    high = angle
        nibble = 0.05 * angle * math.sin(2.0 * math.pi * i / len(frames) * round(len(frames) / FPS))
        out.append(bowed(angle + nibble))
    return out


def eased(keys, t):
    """The value at t seconds of [[seconds, value] ...], easing from each key to the next."""
    if t <= keys[0][0]:
        return float(keys[0][1])
    for (t0, v0), (t1, v1) in zip(keys, keys[1:]):
        if t <= t1:
            x = (t - t0) / max(1e-6, t1 - t0)
            return v0 + (v1 - v0) * x * x * (3.0 - 2.0 * x)
    return float(keys[-1][1])


def aimed(pose, names, pivot, was, now):
    """Turns these bones about a point so that what lay towards `was` lies towards `now`."""
    turn = (was - pivot).rotation_difference(now - pivot).to_matrix().to_4x4()
    move = Matrix.Translation(pivot) @ turn @ Matrix.Translation(-pivot)
    for n in names:
        pose[n] = move @ pose[n]


def crouched(rig, pose, legs, drop, lean, fore=0.0):
    """Lowers the body by `drop` metres, and carries it `fore` metres forward, with its feet where they are: the shank of the
    foot goes flat, the knee forward."""
    feet = {}
    for leg in legs:
        thigh, shin, shank = (rig.bone(n) for n in leg[:3])
        toes = [rig.bone(n) for n in leg[3:]]
        kept = {n: pose[n].copy() for toe in toes for n in rig.under[toe]}
        feet[thigh] = (shin, shank, toes, kept, pose[shank].translation.copy())
    for n in pose:
        pose[n] = Matrix.Translation((0.0, -fore, -drop)) @ pose[n]
    for thigh, (shin, shank, toes, kept, ankle) in feet.items():
        toe = kept[toes[0]].translation.copy()
        length = (ankle - toe).length
        flat = Vector((ankle.x - toe.x, abs(ankle.y - toe.y) + 0.6 * length, 0.0)).normalized()
        up = ((ankle - toe).normalized().lerp(flat, lean)).normalized()
        ankle = toe + up * length
        hip = pose[thigh].translation.copy()
        a = (pose[shin].translation - hip).length
        b = (pose[shank].translation - pose[shin].translation).length
        way = ankle - hip
        far = min(way.length, 0.999 * (a + b))
        along = way.normalized()
        out = Vector((0.25 if hip.x > 0 else -0.25, -1.0, 0.15))
        out = (out - along * out.dot(along)).normalized()
        part = (a * a - b * b + far * far) / (2.0 * far)
        knee = hip + along * part + out * math.sqrt(max(0.0, a * a - part * part))
        aimed(pose, rig.under[thigh], hip, pose[shin].translation.copy(), knee)
        aimed(pose, rig.under[shin], pose[shin].translation.copy(), pose[shank].translation.copy(), ankle)
        at = pose[shank].translation.copy()
        aimed(pose, rig.under[shank], at, at + (pose[toes[0]].translation - at), toe)
        for n, m in kept.items():
            pose[n] = m


def act(rig, frames, rules, parts, rate):
    """Plays keys over a clip: {"seconds": n, "keys": {what: [[seconds, value] ...]}}, "moving": true to let the clip run on
    beneath (else it stands in its first frame). What: "drop" metres the body sinks onto its folding legs, "fore" metres it leans forward over its feet, "neck" degrees
    it bows (below 0 up), "turn" degrees the head goes to its left, "jaw" degrees it opens, "tail" degrees the tail droops,
    "curl" degrees it bends to its left, "roll" degrees the body falls onto its right side, "lift" metres up after all that,
    "shake" degrees the head and jaw tremble, "arms" degrees both arms swing forward and up (`rig` "arms"), "nod" degrees the head alone bows (below 0 up), "tilt" degrees it
    lies over on its left cheek (about its own muzzle, spread along the neck): how jaws close on someone who stands."""
    count = int(round(float(rules["seconds"]) * rate))
    keys = rules["keys"]
    neck = [rig.bone(n) for n in parts["neck"]]
    share = [x / sum(parts["neckShare"]) for x in parts["neckShare"]]
    tail = [rig.bone(n) for n in parts["tail"]]
    jaw = rig.bone(parts["jaw"])
    deepest = float(parts["deepest"])  # metres down at which the shanks lie flat
    out = []
    for i in range(count + 1):
        t = i / rate
        at = {k: eased(v, t) for k, v in keys.items()}
        pose = {n: m.copy() for n, m in frames[i % len(frames) if rules.get("moving") else 0].items()}
        shake = at.get("shake", 0.0)
        if at.get("drop", 0.0) > 0.0 or at.get("fore", 0.0):
            drop = max(0.0, at.get("drop", 0.0))
            crouched(rig, pose, parts["legs"], drop, min(1.0, drop / deepest), at.get("fore", 0.0))
        for k, n in enumerate(neck):
            here = pose[n].translation.copy()
            turned(pose, rig.under[n], here, "X", share[k] * (at.get("neck", 0.0) + 0.5 * shake * math.sin(2.0 * math.pi * 7.0 * t)))
            turned(pose, rig.under[n], here, "Z", share[k] * (at.get("turn", 0.0) + shake * math.sin(2.0 * math.pi * 4.6 * t)))
        if at.get("nod", 0.0):
            turned(pose, rig.under[neck[-1]], pose[neck[-1]].translation.copy(), "X", at["nod"])
        if at.get("tilt", 0.0):
            head = neck[-1]
            stood = frames[0][head].to_3x3().normalized()
            muzzle = (pose[head].to_3x3().normalized() @ stood.inverted()) @ Vector((0.0, -1.0, 0.0))
            each = 1.0 / sum(k + 1 for k in range(len(neck)))
            for k, n in enumerate(neck):  # most of it near the head
                turned(pose, rig.under[n], pose[n].translation.copy(), muzzle, (k + 1) * each * at["tilt"])
        for n in tail:
            here = pose[n].translation.copy()
            turned(pose, rig.under[n], here, "X", -at.get("tail", 0.0) / len(tail))
            turned(pose, rig.under[n], here, "Z", -at.get("curl", 0.0) / len(tail))
        side = pose[jaw].to_3x3().col[0].normalized() if parts.get("jawAxis", "X") == "X" else pose[jaw].to_3x3().col[2].normalized()
        opened = at.get("jaw", 0.0) + shake * math.sin(2.0 * math.pi * 9.0 * t)
        turned(pose, rig.under[jaw], pose[jaw].translation.copy(), side, float(parts.get("jawTurn", 1.0)) * opened)
        for n in parts.get("arms", []) if at.get("arms", 0.0) else []:
            n = rig.bone(n)
            turned(pose, rig.under[n], pose[n].translation.copy(), "X", -at["arms"])
        if at.get("roll", 0.0):
            turned(pose, list(pose), Vector((-float(parts["halfWide"]), 0.0, 0.0)), "Y", -at["roll"])
        if at.get("lift", 0.0):
            for n in pose:
                pose[n] = Matrix.Translation((0.0, 0.0, at["lift"])) @ pose[n]
        out.append(pose)
    return out


def bolder(rig, frames, parts, share, home):
    """The spine, neck and tail move `share` times as far from the first standing pose as the clip has them; the legs stay."""
    more = {rig.bone(n) for n in parts["bold"]}
    out = []
    for frame in frames:
        pose = {}
        for n in rig.names:
            up = rig.up[n]
            here = frame[up].inverted() @ frame[n] if up else frame[n]
            if n in more:
                stood = home[up].inverted() @ home[n] if up else home[n]
                at, turned_by, size = here.decompose()
                rest = stood.decompose()[1]
                way = rest.inverted() @ turned_by
                if way.w < 0.0:
                    way.negate()
                axis, angle = way.to_axis_angle()
                here = Matrix.LocRotScale(at, rest @ Quaternion(axis, angle * share), size)
            pose[n] = pose[up] @ here if up else here
        out.append(pose)
    return out


def lower(rig, frames, parts, share, home):
    """A leap only `share` as high: its feet's height over the ground is cut, the pose stays."""
    toes = [rig.bone(n) for leg in parts["legs"] for n in leg[3:]]
    ground = min(home[n].translation.z for n in toes)
    out = []
    for frame in frames:
        clear = max(0.0, min(frame[n].translation.z for n in toes) - ground - 0.04)
        down = Matrix.Translation((0.0, 0.0, -(1.0 - share) * clear))
        out.append({n: down @ m for n, m in frame.items()})
    return out


def held(rig, frames, bone, ahead, home):
    """Keeps a bone over one spot (its place in `home`), or moves it from ahead[0] to ahead[1] metres forward of there by
    the clip's own way."""
    bone = rig.bone(bone)
    home = home[bone].translation
    start = frames[0][bone].translation.copy()
    total = start.y - frames[-1][bone].translation.y  # it faces -Y
    out = []
    for i, frame in enumerate(frames):
        here = frame[bone].translation
        share = i / (len(frames) - 1) if abs(total) < 0.3 else (start.y - here.y) / total
        back = Matrix.Translation((home.x - here.x, home.y - here.y - (ahead[0] + (ahead[1] - ahead[0]) * share), 0.0))
        out.append({n: back @ m for n, m in frame.items()})
    return out


def joined(rig, runs, over):
    """Runs of poses one after the other, the last `over` frames of each flowing into the next."""
    order = rig.names
    out = runs[0]
    for run in runs[1:]:
        for k in range(over):
            t = (k + 1) / (over + 1)
            t = t * t * (3.0 - 2.0 * t)
            a, b = out[len(out) - over + k], run[k]
            mixed = {}
            for n in order:
                up = rig.up[n]
                la = a[up].inverted() @ a[n] if up else a[n]
                lb = b[up].inverted() @ b[n] if up else b[n]
                here = la.lerp(lb, t)
                mixed[n] = mixed[up] @ here if up else here
            out[len(out) - over + k] = mixed
        out = out + run[over:]
    return out


def bites(poses, rule, rig, rate):
    """When the jaw shuts hardest after being open (seconds), and where the mouth is then: metres ahead and up."""
    jaw, head = rig.bone(rule["jaw"]), rig.bone(rule["head"])
    # How far the jaw has turned on the head from where it is shut in the first frame.
    shut = (poses[0][head].inverted() @ poses[0][jaw]).to_quaternion()
    gape = [math.degrees((p[head].inverted() @ p[jaw]).to_quaternion().rotation_difference(shut).angle) for p in poses]
    ahead = [-p[jaw].translation.y for p in poses]
    return {"gape": [round(g) for g in gape], "ahead": [round(a, 2) for a in ahead], "up": [round(p[jaw].translation.z, 2) for p in poses], "rate": rate}


def gait(rig, base, rules):
    """A walk cycle for a model that has none: each leg swings about its hip and folds as it comes forward."""
    count = int(round(float(rules["seconds"]) * FPS))
    swing, lift = float(rules["swing"]), float(rules["lift"])
    planted = float(rules.get("planted", 0.62))
    sprawl = bool(rules.get("sprawl"))
    legs = [[rig.bone(leg[0]), rig.bone(leg[1]), rig.bone(leg[2]), float(leg[3]), [rig.bone(n) for n in leg[4:]]] for leg in rules["legs"]]
    wave = [rig.bone(n) for n in rules.get("wave", [])]
    reach = float(np.mean([(base[hip].translation - base[foot].translation).length for hip, _, foot, _, _ in legs]))

    def lean(leg):
        d = base[leg[2]].translation - base[leg[0]].translation
        return math.degrees(math.atan2(d.y, abs(d.x) if sprawl else -d.z))

    frames = []
    for i in range(count + 1):
        pose = {n: m.copy() for n, m in base.items()}
        t = i / count
        for k, n in enumerate(wave):
            turned(pose, rig.under[n], pose[n].translation.copy(), "Z",
                   float(rules.get("bend", 6.0)) * math.sin(2.0 * math.pi * (t - 0.12 * k)))
        for k, leg in enumerate(legs):
            hip, knee, foot, phase, more = leg
            p = (t + phase) % 1.0
            if p < planted:
                angle, up = -swing + 2.0 * swing * p / planted, 0.0
            else:
                f = (p - planted) / (1.0 - planted)
                angle, up = swing * math.cos(math.pi * f), lift * math.sin(math.pi * f)
            # A model caught in mid stride: both legs of a pair swing about the middle of the two.
            other = legs[k ^ 1]
            angle += (lean(leg) + lean(other)) / 2 - lean(leg)
            moved = rig.under[hip] + [n for m in more for n in rig.under[m] if n not in rig.under[hip]]
            at = pose[hip].translation.copy()
            if sprawl:
                side = 1.0 if base[foot].translation.x > base[hip].translation.x else -1.0
                turned(pose, moved, at, "Z", side * angle)
                turned(pose, moved, at, "Y", -side * up)
            else:
                turned(pose, moved, at, "X", angle)
                bent = rig.under[knee] + [n for m in more for n in rig.under[m] if n not in rig.under[knee]]
                turned(pose, bent, pose[knee].translation.copy(), "X", up)
        frames.append(pose)
    speed = 2.0 * reach * math.sin(math.radians(swing)) / (planted * count / FPS)
    return frames, speed


def fourbeat(rig, frames, rules):
    """A walk from one stride of a trot (its last frame repeats its first): the same legs, stepping one after another."""
    calm = float(rules.get("calm", 0.35))
    count = len(frames) - 1
    legs = [(rig.bone(top), rig.bone(hoof), float(ahead)) for top, hoof, ahead in rules["legs"]]
    in_leg = {n for top, _, _ in legs for n in rig.under[top]}
    trunk = [n for n in rig.names if n not in in_leg]
    steady = {}
    for n in trunk:
        place = sum((f[n].translation for f in frames[:count]), Vector((0.0, 0.0, 0.0))) / count
        first = frames[0][n].to_quaternion()
        total = np.zeros(4)
        for f in frames[:count]:
            q = f[n].to_quaternion()
            total += np.array(q if q.dot(first) >= 0.0 else -q)
        steady[n] = (place, Quaternion(total / np.linalg.norm(total)))

    def sample(at):
        at = (at % 1.0) * count
        i = int(math.floor(at)) % count
        return frames[i], frames[i + 1], at - math.floor(at)

    def between(a, b, t):
        return Matrix.LocRotScale(a.translation.lerp(b.translation, t), a.to_quaternion().slerp(b.to_quaternion(), t), a.to_scale())

    out = []
    for i in range(count + 1):
        t = i / count
        pose = {}
        a, b, f = sample(t)
        for n in trunk:
            place, way = steady[n]
            now = between(a[n], b[n], f)
            pose[n] = Matrix.LocRotScale(place.lerp(now.translation, calm), way.slerp(now.to_quaternion(), calm), now.to_scale())
        for top, hoof, ahead in legs:
            a, b, f = sample(t + ahead)
            up = rig.up[top]
            moved = pose[up].translation - between(a[up], b[up], f).translation
            high = between(a[top], b[top], f).translation.z
            low = between(a[hoof], b[hoof], f).translation.z
            for n in rig.under[top]:
                m = between(a[n], b[n], f)
                # The hip goes with the calmer back, the hoof stays where the trot put it, the joints between share it out.
                share = min(1.0, max(0.0, (m.translation.z - low) / max(high - low, 1e-6)))
                pose[n] = Matrix.Translation(moved * share) @ m
        out.append(pose)
    return out


def skin_colours(mesh):
    """The colour map of each material slot as rows of pixels, or None."""
    maps = []
    for mat in mesh.materials:
        found = None
        for node in (mat.node_tree.nodes if mat and mat.node_tree else []):
            if node.type == "TEX_IMAGE" and node.image and any(link.to_socket.name == "Base Color" for sock in node.outputs for link in sock.links):
                image = node.image
                px = np.empty(len(image.pixels), dtype=np.float32)
                image.pixels.foreach_get(px)
                found = px.reshape(image.size[1], image.size[0], -1)[:, :, :3]
        maps.append(found)
    return maps


class Original:
    """The skin before thinning, to see which of the thinned triangles took their colour from the wrong scrap of the map."""

    def __init__(self, mesh):
        mesh.calc_loop_triangles()
        uv = mesh.uv_layers.active.data
        self.points = [v.co.copy() for v in mesh.vertices]
        self.tris = [tuple(t.vertices) for t in mesh.loop_triangles]
        self.uvs = [tuple(Vector((*uv[i].uv, 0.0)) for i in t.loops) for t in mesh.loop_triangles]
        self.maps = skin_colours(mesh)
        self.slot = [t.material_index for t in mesh.loop_triangles]
        self.tree = BVHTree.FromPolygons(self.points, self.tris)

    def colour(self, slot, uv):
        px = self.maps[slot]
        h, w = px.shape[:2]
        return px[min(h - 1, max(0, int((uv[1] % 1.0) * h))), min(w - 1, max(0, int((uv[0] % 1.0) * w)))]

    def mend(self, mesh, most=0.16):
        """A map cut into thousands of scraps leaves some thinned triangles across two of them (a black hole in a neck):
        those take their place on the map from the skin that was there."""
        uv = mesh.uv_layers.active.data
        mended = 0
        for face in mesh.polygons:
            if len(face.vertices) != 3 or self.maps[face.material_index] is None:
                continue
            corners = [mesh.vertices[v].co for v in face.vertices]
            here = [Vector((*uv[i].uv, 0.0)) for i in face.loop_indices]
            wrong = 0.0
            for a, b, c in ((1, 1, 1), (4, 1, 1), (1, 4, 1), (1, 1, 4)):
                n = a + b + c
                _, _, near, _ = self.tree.find_nearest((corners[0] * a + corners[1] * b + corners[2] * c) / n)
                if near is None or self.slot[near] != face.material_index:
                    continue
                spot = barycentric_transform((corners[0] * a + corners[1] * b + corners[2] * c) / n, *[self.points[v] for v in self.tris[near]], *self.uvs[near])
                gap = np.abs(self.colour(face.material_index, spot) - self.colour(face.material_index, (here[0] * a + here[1] * b + here[2] * c) / n))
                wrong = max(wrong, float(gap.max()))
            if wrong < most:
                continue
            _, _, near, _ = self.tree.find_nearest((corners[0] + corners[1] + corners[2]) / 3)
            if near is None or self.slot[near] != face.material_index:
                continue
            middle = sum(self.uvs[near], Vector((0.0, 0.0, 0.0))) / 3
            for i, old in zip(face.loop_indices, self.uvs[near]):
                uv[i].uv = (middle.lerp(old, 0.8))[:2]
            mended += 1
        return mended


def made_file(entry):
    """The file this writes: the entry's own, or the one its coat is made from (tools/animals/coat.py)."""
    return os.path.join(ROOT, entry.get("coat", {}).get("from") or entry["file"])


def put_maps(maps):
    """Plain materials with the pictures named in `maps`, by material: {"Body_Mat": {"color": file, "normal": file, "rough": n}}."""
    for start, what in maps.items():
        for mat in [m for m in bpy.data.materials if m.name.startswith(start)]:
            mat.use_nodes = True
            tree = mat.node_tree
            tree.nodes.clear()
            skin = tree.nodes.new("ShaderNodeBsdfPrincipled")
            tree.links.new(skin.outputs[0], tree.nodes.new("ShaderNodeOutputMaterial").inputs[0])
            skin.inputs["Roughness"].default_value = float(what.get("rough", 0.7))
            skin.inputs["Metallic"].default_value = 0.0
            for role, socket in (("color", "Base Color"), ("normal", "Normal")):
                if role not in what:
                    continue
                picture = tree.nodes.new("ShaderNodeTexImage")
                picture.image = bpy.data.images.load(os.path.join(ROOT, what[role]), check_existing=True)
                out = picture.outputs[0]
                if role == "normal":
                    picture.image.colorspace_settings.name = "Non-Color"
                    bend = tree.nodes.new("ShaderNodeNormalMap")
                    tree.links.new(out, bend.inputs["Color"])
                    out = bend.outputs[0]
                tree.links.new(out, skin.inputs[socket])


def prepare(entry):
    prep = entry["prep"]
    model = entry["model"]
    source = os.path.join(ROOT, prep["from"])
    out = made_file(entry)
    load(source)
    put_maps(prep.get("maps", {}))
    scene = bpy.context.scene
    clear_tracks()
    drop = tuple(prep.get("drop", []))
    for obj in list(scene.objects):
        if obj.type in ("LIGHT", "CAMERA") or (obj.type == "MESH" and obj.name.startswith("Icosphere")):
            bpy.data.objects.remove(obj)
        elif obj.type == "MESH" and drop and any(m and m.name.startswith(drop) for m in obj.data.materials):
            bpy.data.objects.remove(obj)
    arm = max((o for o in scene.objects if o.type == "ARMATURE"), key=lambda o: len(o.data.bones))
    for bone in arm.pose.bones:
        bone.custom_shape = None
    # Loose parts carried by a bone (eyes) become part of the skin, weighted to that bone.
    for obj in [o for o in scene.objects if o.type == "MESH" and not skinned(o)]:
        up = obj
        while up is not None and not (up.parent == arm and up.parent_type == "BONE"):
            up = up.parent
        if up is None:
            say(model, "leaves out the loose part", obj.name)
            bpy.data.objects.remove(obj)
            continue
        if obj.data.users > 1:
            obj.data = obj.data.copy()
        obj.vertex_groups.clear()
        obj.vertex_groups.new(name=up.parent_bone).add(list(range(len(obj.data.vertices))), 1.0, "REPLACE")

    # Every clip as the world sees it, before anything is moved.
    clips = {}
    wanted = []
    for role, what in prep["clips"].items():
        what = {"from": what} if isinstance(what, str) else what
        wanted += [((role, k), part) for k, part in enumerate(what.get("parts", [what]))]
    for role, what in wanted:
        what = {"from": what} if isinstance(what, str) else what
        first, last = play(what["from"])
        if "frames" in what:
            first, last = first + what["frames"][0], first + what["frames"][1]
        slow = float(what.get("slow", 1.0))
        count = max(2, int(round((last - first) * slow)) + 1)
        times = [first + (last - first) * i / (count - 1) for i in range(count)]
        if what.get("pingpong"):
            # There and back, easing at both ends, so it loops as a breath.
            times = [first + (last - first) * (0.5 - 0.5 * math.cos(2.0 * math.pi * i / (2 * count - 2))) for i in range(2 * count - 1)]
        if what.get("reverse"):
            times.reverse()
        clips[role] = world_poses(arm, times)
    names = [b.name for b in arm.pose.bones]

    # The bind pose, in the world: the mesh as its vertices are, the bones as the armature has them.
    for obj in scene.objects:
        if obj.animation_data:
            obj.animation_data_clear()
    for action in list(bpy.data.actions):
        bpy.data.actions.remove(action)  # the new clips take their names
    for bone in arm.pose.bones:
        bone.matrix_basis = Matrix.Identity(4)
    scene.frame_set(0)
    bpy.context.view_layer.update()
    old_world = arm.matrix_world.copy()
    old_rest = {b.name: b.matrix_local.copy() for b in arm.data.bones}
    meshes = [o for o in scene.objects if o.type == "MESH"]
    worlds = {o.name: o.matrix_world.copy() for o in meshes + [arm]}
    for obj in meshes + [arm]:
        obj.parent = None
    for obj in meshes + [arm]:
        obj.matrix_world = worlds[obj.name]
        if obj.type == "MESH" and obj.data.shape_keys:
            # As it is drawn, not as it was sculpted (the anole breathes with a shape key).
            obj.shape_key_add(name="Mixed", from_mix=True)
            mixed = np.empty(len(obj.data.vertices) * 3, dtype=np.float32)
            obj.data.shape_keys.key_blocks["Mixed"].data.foreach_get("co", mixed)
            obj.shape_key_clear()
            obj.data.vertices.foreach_set("co", mixed)
        if obj.data.users > 1:
            obj.data = obj.data.copy()
    for obj in list(scene.objects):
        if obj != arm and obj not in meshes:
            bpy.data.objects.remove(obj)
    for start, most in prep.get("thin", {}).items():
        for obj in meshes:
            count = sum(len(p.vertices) - 2 for p in obj.data.polygons)
            if count > most and any(m and m.name.startswith(start) for m in obj.data.materials):
                for mod in list(obj.modifiers):
                    obj.modifiers.remove(mod)
                bpy.context.view_layer.objects.active = obj
                part = obj.modifiers.new("Part", "DECIMATE")
                part.ratio = most / count
                bpy.ops.object.modifier_apply(modifier=part.name)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in meshes + [arm]:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    if len(meshes) > 1:
        arm.select_set(False)
        bpy.context.view_layer.objects.active = max(meshes, key=lambda o: len(o.data.vertices))
        bpy.ops.object.join()
    body = next(o for o in scene.objects if o.type == "MESH")
    body.name = body.data.name = model
    arm.name = arm.data.name = model + "Rig"
    for mod in list(body.modifiers):
        body.modifiers.remove(mod)
    tris = sum(len(p.vertices) - 2 for p in body.data.polygons)
    want = int(prep.get("tris", 30000))
    bpy.ops.object.select_all(action="DESELECT")
    body.select_set(True)
    bpy.context.view_layer.objects.active = body
    if tris > want * 1.05:
        before = Original(body.data) if prep.get("mendMap") else None
        full = None
        if before is not None:
            full = body.copy()
            full.data = body.data.copy()
            scene.collection.objects.link(full)
        # Split seams are welded first, or thinning would tear the skin open along them.
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.mesh.remove_doubles(threshold=max(body.dimensions) * 1e-5)
        bpy.ops.object.mode_set(mode="OBJECT")
        thin = body.modifiers.new("Thin", "DECIMATE")
        thin.ratio = min(1.0, want / sum(len(p.vertices) - 2 for p in body.data.polygons))
        bpy.ops.object.modifier_apply(modifier=thin.name)
        if prep.get("mendMap"):
            bpy.ops.object.mode_set(mode="EDIT")
            bpy.ops.mesh.select_all(action="SELECT")
            bpy.ops.mesh.dissolve_degenerate(threshold=max(body.dimensions) * 1e-4)
            bpy.ops.mesh.quads_convert_to_tris()
            bpy.ops.object.mode_set(mode="OBJECT")
        if before is not None:
            say(model, "triangles whose colour was mended:", before.mend(body.data))
        if body.data.has_custom_normals:
            bpy.ops.mesh.customdata_custom_splitnormals_clear()
        bpy.ops.object.shade_smooth()
        if full is not None:
            # Light falls on it as on the full skin: a triangle folded by the thinning would else show as a black spot.
            shade = body.modifiers.new("Shade", "DATA_TRANSFER")
            shade.object = full
            shade.use_loop_data = True
            shade.data_types_loops = {"CUSTOM_NORMAL"}
            shade.loop_mapping = "POLYINTERP_NEAREST"
            bpy.ops.object.modifier_apply(modifier=shade.name)
            bpy.data.objects.remove(full)
            normals = [n.vector.copy() for n in body.data.corner_normals]
            for face in body.data.polygons:
                for i in face.loop_indices:
                    if normals[i].dot(face.normal) < 0.3:
                        normals[i] = face.normal.copy()
            body.data.normals_split_custom_set(normals)
    if prep.get("round"):
        # A coarse skin shows its corners against the sky: every face cut in four and rounded, weights and map with it.
        part = body.modifiers.new("Round", "SUBSURF")
        part.levels = part.render_levels = int(prep["round"])
        bpy.ops.object.modifier_apply(modifier=part.name)
        if body.data.has_custom_normals:
            bpy.ops.mesh.customdata_custom_splitnormals_clear()
        bpy.ops.object.shade_smooth()
    unbind = {n: (old_world @ old_rest[n]).inverted() for n in names}

    # What each clip does to the skin, then the size, the turn and the place, from how it stands in its idle.
    def drives(frame):
        return {n: frame[i] @ unbind[n] for i, n in enumerate(names)}
    coords = np.empty(len(body.data.vertices) * 3, dtype=np.float32)
    body.data.vertices.foreach_get("co", coords)
    coords = coords.reshape(-1, 3)
    groups = {g.index: g.name for g in body.vertex_groups}

    def posed(frame):
        moves = {n: np.array(m) for n, m in drives(frame).items()}
        points = np.zeros((len(coords), 3))
        total = np.zeros(len(coords))
        by = {}
        for v in body.data.vertices:
            for g in v.groups:
                by.setdefault(groups.get(g.group), []).append((v.index, g.weight))
        for n, pulls in by.items():
            if n in moves:
                idx = np.array([i for i, _ in pulls])
                w = np.array([x for _, x in pulls])
                points[idx] += w[:, None] * (coords[idx] @ moves[n][:3, :3].T + moves[n][:3, 3])
                total[idx] += w
        loose = total < 1e-6
        points[~loose] /= total[~loose][:, None]
        points[loose] = coords[loose]
        return points

    turn = Matrix.Rotation(math.radians(float(prep.get("turn", 0.0))), 4, "Z")
    stand = posed(clips[("Idle", 0)][0]) @ np.array(turn)[:3, :3].T
    low, high = stand.min(axis=0), stand.max(axis=0)
    size = high - low
    scale = float(prep["lengthM"]) / max(size[0], size[1])
    middle = Vector(((low[0] + high[0]) / 2, (low[1] + high[1]) / 2, np.percentile(stand[:, 2], 0.3)))
    if "middle" in prep:  # a bone that lies on its middle line, for one whose legs or tail lean to a side
        middle.x = (turn @ old_world @ old_rest[prep["middle"]]).translation.x
    fix = Matrix.Scale(scale, 4) @ Matrix.Translation(-middle) @ turn

    # The bind pose is moved the same way, and every clip follows it.
    if prep.get("rebind"):
        # The file's own bind pose is nowhere near the animal (the camel's is 160 m up): it stands in its idle instead.
        still = clips[("Idle", 0)][0]
        body.data.vertices.foreach_set("co", posed(still).astype(np.float32).ravel())
        body.data.update()
        if body.data.has_custom_normals:
            bpy.context.view_layer.objects.active = body
            bpy.ops.mesh.customdata_custom_splitnormals_clear()
        bpy.ops.object.select_all(action="DESELECT")
        arm.select_set(True)
        bpy.context.view_layer.objects.active = arm
        bpy.ops.object.mode_set(mode="EDIT")
        for i, n in enumerate(names):
            at, turned_by, _ = still[i].decompose()
            arm.data.edit_bones[n].matrix = Matrix.Translation(at) @ turned_by.to_matrix().to_4x4()
        bpy.ops.object.mode_set(mode="OBJECT")
        unbind = {n: still[i].inverted_safe() for i, n in enumerate(names)}
    body.data.transform(fix)
    arm.data.transform(fix)
    fixed_rest = {b.name: b.matrix_local.copy() for b in arm.data.bones}
    report = {}
    rig = Rig(arm)
    parents = {b.name: (b.parent.name if b.parent else None) for b in arm.data.bones}
    order = [b.name for b in arm.data.bones]  # parents come first
    arm.animation_data_create()
    unfix = fix.inverted()
    stands = drives(clips[("Idle", 0)][0])
    home = {n: (fix @ stands[n] @ unfix) @ fixed_rest[n] for n in names}
    rate = bpy.context.scene.render.fps  # a file's own (24 in an FBX): its clips keep their frames
    for role, whole in prep["clips"].items():
        whole = {"from": whole} if isinstance(whole, str) else whole
        runs = []
        made = None
        for k, what in enumerate(whole.get("parts", [whole])):
            what = {"from": what} if isinstance(what, str) else what
            poses = []
            for frame in clips[(role, k)]:
                d = drives(frame)
                poses.append({n: (fix @ d[n] @ unfix) @ fixed_rest[n] for n in names})
            if "graze" in what:
                poses = graze(rig, poses, what["graze"], size[2] * scale)
            if "gait" in what:
                poses, made = gait(rig, poses[0], what["gait"])
            if "fourbeat" in what:
                poses = fourbeat(rig, poses, what["fourbeat"])
            if "bold" in what:
                poses = bolder(rig, poses, prep["rig"], float(what["bold"]), home)
            if "low" in what:
                poses = lower(rig, poses, prep["rig"], float(what["low"]), home)
            if "act" in what:
                poses = act(rig, poses, what["act"], prep["rig"], rate)
            if "hold" in what:
                poses = held(rig, poses, what["hold"], what.get("ahead", [0.0, 0.0]), home)
            runs.append(poses)
        poses = joined(rig, runs, int(whole.get("join", 5)))
        if "bite" in prep and role.startswith("Attack"):
            say(model, role, json.dumps(bites(poses, prep["bite"], rig, rate)))
        # A clip that walks off is put back on the spot: a steady share of the way taken from each frame.
        first = np.mean([poses[0][n].translation[:2] for n in names], axis=0)
        last = np.mean([poses[-1][n].translation[:2] for n in names], axis=0)
        away = last - first
        travelled = 0.0
        if role in ("Walk", "Trot", "Gallop") and np.hypot(*away) > 0.12 * float(prep["lengthM"]):
            travelled = float(np.hypot(*away)) / ((len(poses) - 1) / rate)
            for i, pose in enumerate(poses):
                back = Matrix.Translation((-away[0] * i / (len(poses) - 1), -away[1] * i / (len(poses) - 1), 0.0))
                for n in names:
                    pose[n] = back @ pose[n]
        if role in ("Walk", "Trot", "Gallop"):
            speed = made or travelled or foot_speed([[p[n] for n in names] for p in poses], 0.0, size * scale, rate)
            report[role] = round(speed * 100)
        action = bpy.data.actions.new(role)
        action.use_fake_user = True
        arm.animation_data.action = action
        for i, pose in enumerate(poses):
            for n in order:
                up = parents[n]
                rest = fixed_rest[up].inverted() @ fixed_rest[n] if up else fixed_rest[n]
                here = pose[up].inverted() @ pose[n] if up else pose[n]
                bone = arm.pose.bones[n]
                loc, rot, scl = (rest.inverted() @ here).decompose()
                bone.rotation_mode = "QUATERNION"
                if i > 0 and rot.dot(bone.rotation_quaternion) < 0.0:
                    rot.negate()
                bone.location, bone.rotation_quaternion, bone.scale = loc, rot, scl
                bone.keyframe_insert("location", frame=i)
                bone.keyframe_insert("rotation_quaternion", frame=i)
                if max(abs(s - 1.0) for s in scl) > 0.001 or i == 0:
                    bone.keyframe_insert("scale", frame=i)
        arm.animation_data.action = None
        track = arm.animation_data.nla_tracks.new()
        track.name = role
        track.strips.new(role, 0, action).name = role
        track.mute = True

    skin = body.modifiers.new("Skin", "ARMATURE")
    skin.object = arm
    body.parent = arm
    if "recolour" in prep:
        recolour(prep["recolour"])
    light_materials()
    tidy_materials(int(prep.get("texture", 2048)))
    os.makedirs(os.path.dirname(out), exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", export_animations=True, export_animation_mode="NLA_TRACKS",
                              export_force_sampling=True, export_frame_range=False, export_image_format="JPEG", export_image_quality=88)
    now = sum(len(p.vertices) - 2 for p in body.data.polygons)
    say("MADE", json.dumps({"model": model, "tris": [tris, now], "bones": len(names), "scaled": round(scale, 3), "size": [round(float(v * scale), 2) for v in size],
                            "clips": {"%s.%d" % r: len(f) for r, f in clips.items()}, "speedCm": report, "mb": round(os.path.getsize(out) / 1e6, 1)}))


def main():
    with open(os.path.join(ROOT, "assets", "animal_art.json"), encoding="utf-8") as f:
        art = json.load(f)
    names = [a for a in ARGS if not a.startswith("--")]
    failed = []
    for entry in art["imports"]:
        if "prep" not in entry or (names and entry["model"] not in names):
            continue
        source = os.path.join(ROOT, entry["prep"]["from"])
        out = made_file(entry)
        if not os.path.exists(source):
            say("MISSING", entry["model"], entry["prep"]["from"])
            failed.append(entry["model"])
            continue
        if not names and os.path.exists(out) and os.path.getmtime(out) > max(os.path.getmtime(source), os.path.getmtime(__file__)):
            continue
        prepare(entry)
    if failed:
        raise SystemExit("wild_prep: no source for " + ", ".join(failed))


main()
