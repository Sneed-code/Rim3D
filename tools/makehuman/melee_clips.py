"""Join prepared Mixamo takes on the shared rig. Indices start at the first key, at 30 Hz.
blender -b -t 4 -noaudio --python tools/makehuman/melee_clips.py -- game/Saved/Mocap/MixamoNew [--root paths.json]
"""
import argparse
import json
import math
from pathlib import Path
import sys

import bpy
from mathutils import Matrix, Quaternion

HIP = "mixamorig:Hips"
REFLECT = Matrix.Diagonal((-1.0, 1.0, 1.0))
# Fit of the FBX pelvis to the commandlet's metre paths for Club_Downward, TwoHand_Slash1 and SS_Attack3.
METRES = 1.1633


def take(folder, name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.fps = 30
    bpy.ops.import_scene.fbx(filepath=str(folder / (name + ".fbx")))
    rig = next(o for o in scene.objects if o.type == "ARMATURE")
    first, last = map(round, rig.animation_data.action.frame_range)
    frames = []
    for frame in range(first, last + 1):
        scene.frame_set(frame)
        frames.append((rig.pose.bones[HIP].head.copy(), {b.name: b.matrix.to_quaternion() for b in rig.pose.bones}))
    return frames


def mirror(frames, rest, arm_only=False):
    result = []
    for pos, rotations in frames:
        turns = rotations.copy()
        for name in rotations:
            if arm_only and not name.startswith(("mixamorig:LeftShoulder", "mixamorig:LeftArm", "mixamorig:LeftForeArm", "mixamorig:LeftHand")):
                continue
            other = name.replace("Right", "Left") if "Right" in name else name.replace("Left", "Right")
            delta = rotations[other].to_matrix() @ rest[other].transposed()
            turns[name] = (REFLECT @ delta @ REFLECT @ rest[name]).to_quaternion()
        result.append((pos if arm_only else REFLECT @ pos, turns))
    return result


def join(a, b, count, anchor=None, chest_space=False):
    """Line up the ground paths at the middle of the overlap and crossfade."""
    mid = count // 2
    offset = a[mid - count][0] - b[mid][0]
    if anchor:
        offset = anchor(a[-count]) - anchor(b[count - 1])
    offset.z = 0
    merged = a[:-count]
    for i, (p, turns) in enumerate(b):
        if i < count:
            q, prev = a[i - count]
            t = i / (count - 1)
            t = t * t * (3 - 2 * t)
            pose = {k: prev[k].slerp(r, t) for k, r in turns.items()}
            if chest_space:
                # As the torso unwinds, blend arms relative to the chest so
                # the elbows don't take a shortcut through the ribs.
                chest = "mixamorig:Spine2"
                for key in pose:
                    if any(part in key for part in ("Shoulder", "Arm", "Hand")):
                        local_a = prev[chest].inverted() @ prev[key]
                        local_b = turns[chest].inverted() @ turns[key]
                        pose[key] = pose[chest] @ local_a.slerp(local_b, t)
            merged.append((q.lerp(p + offset, t), pose))
        else:
            merged.append((p + offset, turns))
    return merged


def stretch(frames, steps):
    """Retime a fast transition without dropping the landing between samples."""
    result = []
    for i in range(steps):
        f = i * (len(frames) - 1) / steps
        j = int(f)
        p, a = frames[j]
        q, b = frames[j + 1]
        result.append((p.lerp(q, f - j), {k: r.slerp(b[k], f - j) for k, r in a.items()}))
    return result


def retime(frames, marks):
    """Play the take through `marks` (new frame, old frame) at an easy, never reversing pace (monotone cubic): slow into a
    thrust, quick through it, and a beat held at full stretch, inside the same length."""
    x, y = zip(*marks)
    d = [(y[i + 1] - y[i]) / (x[i + 1] - x[i]) for i in range(len(x) - 1)]
    m = [d[0]] + [2 * a * b / (a + b) if a * b > 0 else 0.0 for a, b in zip(d, d[1:])] + [d[-1]]
    out = []
    for f in range(x[-1] + 1):
        i = max(k for k in range(len(d)) if x[k] <= f)
        h = x[i + 1] - x[i]
        t = (f - x[i]) / h
        at = (y[i] * (1 + 2 * t) * (1 - t)**2 + m[i] * h * t * (1 - t)**2 + y[i + 1] * t * t * (3 - 2 * t) - m[i + 1] * h * t * t * (1 - t))
        j = min(int(at), len(frames) - 2)
        (p, a), (q, b) = frames[j], frames[j + 1]
        out.append((p.lerp(q, at - j), {k: r.slerp(b[k], at - j) for k, r in a.items()}))
    return out + frames[y[-1] + 1:]


def smooth(frames):
    # A one-frame radius rounds off changes of pace at the splices. Leave
    # the striking arms alone so a quick swing still passes through its mark.
    out = frames.copy()
    for i in range(1, len(frames) - 1):
        p, a = frames[i - 1]
        q, b = frames[i]
        r, c = frames[i + 1]
        rot = b.copy()
        for name in rot:
            if not any(part in name for part in ("Arm", "Hand", "Shoulder")):
                rot[name] = b[name].slerp(a[name].slerp(c[name], 0.5), 0.5)
        out[i] = (q.lerp(p.lerp(r, 0.5), 0.5), rot)
    return out


def plant(frames, bones, local):
    """Remove small ground drift from the weight-bearing foot. Don't pin a
    rolling heel, an airborne foot or a quick passing foot."""
    feet = []
    for pos, rotations in frames:
        pose = {}
        for b in bones:
            key = b.name
            if b.parent and not any(part in key for part in ("Leg", "Foot", "ToeBase")):
                continue
            m = rotations[key].to_matrix().to_4x4()
            m.translation = (pose[b.parent.name] @ local[key]).translation if b.parent else pos
            pose[key] = m
        feet.append([(pose["mixamorig:" + side + "Foot"].translation, pose["mixamorig:" + side + "ToeBase"].translation)
                     for side in ("Left", "Right")])
    drift = frames[0][0] * 0.0
    out = [frames[0]]
    for i, (pos, turns) in enumerate(frames[1:], 1):
        support = []
        for (a, t), (b, u) in zip(feet[i - 1], feet[i]):
            step = ((b - a) + (u - t)) * 0.5
            step.z = 0
            if max(a.z, b.z) < 0.092 and max(t.z, u.z) < 0.060 and max(abs(a.z - b.z), abs(t.z - u.z)) < 0.009 and step.length < 0.04:
                support.append(step)
        if support:
            drift += min(support, key=lambda v: v.length)
        out.append((pos - drift, turns))
    return out


def lift_passing_foot(frames, local):
    """A few recovery steps drag a flat shoe across the floor. When the
    opposite foot supports the weight, lift the moving shoe a few cm,
    preserving the knee plane, foot angle, lengths and original hip path."""
    legs = {}
    for side in ("Left", "Right"):
        names = ["mixamorig:" + side + part for part in ("UpLeg", "Leg", "Foot")]

        def points(pos, turns):
            chain = [pos]
            for parent, child in zip([HIP] + names, names):
                chain.append(chain[-1] + turns[parent] @ local[child].translation)
            return chain[1:]

        legs[side] = [points(*frame) for frame in frames]

    def speed(which, i):
        return (legs[which][i + 1][2] - legs[which][i - 1][2]).xy.length * 0.5

    for side, other in (("Left", "Right"), ("Right", "Left")):
        thigh, shin = ("mixamorig:" + side + part for part in ("UpLeg", "Leg"))
        lift = [0.0] * len(frames)
        for i in range(1, len(frames) - 1):
            if legs[other][i][2].z < 0.105 and speed(other, i) < 0.018:
                weight = min(1.0, max(0.0, (speed(side, i) - 0.012) / 0.033))
                lift[i] = weight * min(0.06, max(0.0, 0.135 - legs[side][i][2].z))
        for _ in range(2):
            lift = [0.0] + [(a + 2 * b + c) / 4 for a, b, c in zip(lift, lift[1:], lift[2:])] + [0.0]
        for i, dz in enumerate(lift):
            if dz < 0.0001:
                continue
            hip, knee, foot = legs[side][i]
            goal = foot.copy()
            goal.z += dz
            upper, lower = knee - hip, foot - knee
            line = (goal - hip).normalized()
            pole = upper - line * upper.dot(line)
            if pole.length < 0.001:
                continue
            d = (goal - hip).length
            along = (d * d + upper.length_squared - lower.length_squared) / (2 * d)
            new_knee = hip + line * along + pole.normalized() * max(0.0, upper.length_squared - along * along)**0.5
            turns = frames[i][1]
            turns[thigh] = upper.rotation_difference(new_knee - hip) @ turns[thigh]
            turns[shin] = lower.rotation_difference(goal - new_knee) @ turns[shin]


def soften_steps(frames, stop=None):
    """Filter just the leg turns on takes with abrupt changes in foot velocity."""
    result = []
    for (pos, turns), (_, soft) in zip(frames, smooth(smooth(frames))):
        result.append((pos, {k: soft[k] if "Leg" in k or "Foot" in k else r for k, r in turns.items()}))
    if stop is not None:
        # Slash2 has already landed by here. Preserve the foot roll back to guard.
        return result[:stop] + frames[stop:]
    return result


def cut_through(frames, local, keys):
    """The great sword's overhead was performed as a cut that stops in guard, the point still above the head. Put the
    trunk behind it: the waist and chest pitch over, both arms stay out as one piece (both hands stay on the grip,
    and end ahead of the thighs, not in them) and the knees give a little, over feet that stay where they were. `keys`: frame, degrees, metres the hips sink."""
    share = {"Spine": 0.35, "Spine1": 0.7, "Neck": 0.75, "Head": 0.45}
    out = []
    for i, (pos, turns) in enumerate(frames):
        a, b = next(((a, b) for a, b in zip(keys, keys[1:]) if a[0] <= i < b[0]), (None, None))
        if a is None:
            degrees, sink = keys[-1][1:] if i >= keys[-1][0] else (0.0, 0.0)
        else:
            t = (i - a[0]) / (b[0] - a[0])
            t = t * t * (3 - 2 * t)
            degrees, sink = a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t
        turns = turns.copy()
        for key in turns:
            part = key.split(":")[-1]
            if key == HIP or any(leg in part for leg in ("Leg", "Foot", "Toe", "Glute")):
                continue
            arm = any(piece in part for piece in ("Shoulder", "Arm", "Hand"))
            pitch = degrees * share.get(part, -0.1 if arm else 1.0)
            turns[key] = Quaternion((1, 0, 0), math.radians(pitch)) @ turns[key]
        low = pos.copy()
        low.z -= sink
        for side in ("Left", "Right"):
            thigh, shin, foot = ("mixamorig:" + side + part for part in ("UpLeg", "Leg", "Foot"))
            hip = turns[HIP] @ local[thigh].translation
            upper, lower = turns[thigh] @ local[shin].translation, turns[shin] @ local[foot].translation
            goal = pos + hip + upper + lower - (low + hip)
            line = goal.normalized()
            pole = (upper - line * upper.dot(line)).normalized()
            d = min(goal.length, (upper.length + lower.length) * 0.9995)
            along = (d * d + upper.length_squared - lower.length_squared) / (2 * d)
            knee = line * along + pole * max(0.0, upper.length_squared - along * along)**0.5
            turns[thigh] = upper.rotation_difference(knee) @ turns[thigh]
            turns[shin] = lower.rotation_difference(line * d - knee) @ turns[shin]
        out.append((low, turns))
    return out


def lead_edge(frames, rig, contacts):
    """Roll the wrist towards the travel of the edge at contact. Keep the
    blade axis and the arm fixed. Fade over six frames either side."""
    hand = "mixamorig:RightHand"
    bone = rig.data.bones[hand]
    inv = bone.matrix_local.inverted()

    def finger(name):
        return inv @ rig.data.bones[hand + name].head_local

    # Same axes as HoldDraw::BladeFrame, before its runtime clearance guards.
    axis = (finger("Index1") - finger("Pinky1")).normalized()
    fingers = finger("Middle1")
    fingers = (fingers - axis * fingers.dot(axis)).normalized()
    axis = (axis + fingers * 0.27).normalized()
    edge = (fingers - axis * fingers.dot(axis)).normalized()
    for hit in contacts:
        turn = frames[hit][1][hand]
        travel = frames[hit + 1][1][hand] @ axis - frames[hit - 1][1][hand] @ axis
        roll = math.atan2(travel.dot(turn @ axis.cross(edge)), travel.dot(turn @ edge))
        roll = max(-0.48, min(0.48, roll))
        for i in range(-5, 6):
            turns = frames[hit + i][1]
            correction = Quaternion(turns[hand] @ axis, roll * (0.5 + 0.5 * math.cos(math.pi * i / 6)))
            for key in turns:
                if key.startswith(hand):
                    turns[key] = correction @ turns[key]


def bake(rig, frames, dst, joined):
    scene = bpy.context.scene
    scene.frame_start, scene.frame_end = 1, len(frames)
    rig.animation_data_clear()
    rig.name = "MixamoRig"
    bones = list(rig.pose.bones)
    for bone in bones:
        bone.rotation_mode = "QUATERNION"
        bone.matrix_basis = Matrix.Identity(4)
    rest = {b.name: b.bone.matrix_local.copy() for b in bones}
    local = {b.name: (rest[b.parent.name].inverted() @ rest[b.name] if b.parent else rest[b.name]) for b in bones}
    if joined:
        frames = plant(smooth(smooth(frames)), bones, local)
    frames = [(pos, turns.copy()) for pos, turns in frames]
    lift_passing_foot(frames, local)
    contacts = {"SwordCuts": (53, 79), "LowSweep": (28,), "RisingCut": (23,)}
    if dst.stem in contacts:
        lead_edge(frames, rig, contacts[dst.stem])
    prev = {}
    root = []
    offset = -frames[0][0]
    offset.z = 0
    for frame, (pos, rotations) in enumerate(frames, 1):
        # Rebuild with the original bone lengths. Never interpolate joint positions independently.
        pose = {}
        for b in bones:
            key = b.name
            base = pose[b.parent.name] @ local[key] if b.parent else local[key]
            mat = rotations[key].to_matrix().to_4x4()
            mat.translation = base.translation if b.parent else pos + offset
            pose[key] = mat
            basis = base.inverted() @ mat
            rot = basis.to_quaternion()
            if key in prev:
                rot.make_compatible(prev[key])
            prev[key] = rot
            b.rotation_quaternion = rot
            b.keyframe_insert("rotation_quaternion", frame=frame)
            if key == HIP:
                b.location = basis.translation
                b.keyframe_insert("location", frame=frame)
        hip = pose[HIP].translation
        root.append([round(-hip.y * METRES, 4), round(-hip.x * METRES, 4), 0])
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    bpy.ops.export_scene.fbx(filepath=str(dst), use_selection=True, object_types={"ARMATURE"}, add_leaf_bones=False,
                             bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
                             bake_anim_simplify_factor=0.0)
    return root


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("rig_dir", type=Path)
    parser.add_argument("--root", type=Path)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    args.rig_dir = args.rig_dir.resolve()
    base = args.rig_dir.parent
    src, dst = base / "Mixamo", base / "Melee"
    manifest = src / "mixamo.json"
    library = json.loads(manifest.read_text(encoding="utf-8"))
    dst.mkdir(exist_ok=True)
    slash = take(src, "ProSwordAndShieldSwordAndShieldSlash")
    step = take(src, "ProSwordAndShieldSwordAndShieldSlash2")
    high = take(src, "GreatSwordGreatSwordSlash2")
    slam = take(src, "ProMeleeAxeStandingMeleeRunJumpAttack")

    recoveries = {
        "SwordStep": take(src, "GreatSwordGreatSwordSlash"),
        "SwordLanding": take(src, "GreatSwordGreatSwordJumpAttack"),
        "SpearStep": retime(take(src, "SpearStabLow"), ((0, 0), (22, 22), (30, 26), (34, 29), (38, 38), (42, 40), (54, 54))),
        "AxeCuts": take(src, "ProMeleeAxeStandingMeleeComboAttackVer2"),
        "BladeCuts": soften_steps(step, 78),
        "SwordCuts": high,
        "RisingCut": take(src, "GreatSwordGreatSwordSlash4"),
        "LowSweep": take(src, "GreatSwordGreatSwordSlash3"),
        "LowCut": soften_steps(take(src, "GreatSwordGreatSwordSlash5")),
        "RunCut": soften_steps(take(src, "ProSwordAndShieldSwordAndShieldAttack3")),
        "BladeSweep": soften_steps(take(src, "ProSwordAndShieldSwordAndShieldSlash3")),
        "ClubReturn": soften_steps(take(src, "ProMeleeAxeStandingMeleeAttackBackhand")),
        "ClubSweep": take(src, "ProMeleeAxeStandingMeleeAttackHorizontal"),
    }

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = 30
    with bpy.data.libraries.load(str(args.rig_dir / "Rig.blend")) as (data, objects):
        objects.objects = list(data.objects)
    rig = next(o for o in objects.objects if o and o.type == "ARMATURE")
    bpy.context.scene.collection.objects.link(rig)
    shared = rig.data.bones
    joints = {b.name: b.parent.matrix_local.inverted() @ b.matrix_local if b.parent else b.matrix_local for b in shared}
    recoveries["RisingCut"] = cut_through(recoveries["RisingCut"], joints,
                                          ((33, 0.0, 0.0), (43, 22.0, 0.03), (47, 24.0, 0.03), (54, 12.0, 0.01)))

    # The standalone overhead starts halfway through Slash4. Approach the
    # raised pose from the previous cut's guard, retaining the stepping legs.
    chop = recoveries["RisingCut"][29:]
    guard = recoveries["SwordStep"][-1]
    pickup = join([guard] * 10, chop, 10, chest_space=True)
    for (_, turns), (_, original) in zip(pickup[:10], chop):
        for key in turns:
            if key == HIP or any(part in key for part in ("Leg", "Foot", "Toe")):
                turns[key] = original[key]
    recoveries["GuardChop"] = [(p, r) for (p, _), (_, r) in zip(chop, pickup)]

    rest = {b.name: b.matrix_local.to_quaternion().to_matrix() for b in rig.data.bones}

    # A right cut and its left-handed counterpart, then the axe overhead.
    def left_ankle(frame):
        # The lead foot is still down as the off-hand winds up. Align the
        # two takes on that foot, not on the hips (a half-metre skate).
        pos, turns = frame
        ankle = rig.data.bones["mixamorig:LeftFoot"]
        while ankle.parent:
            parent = ankle.parent
            link = parent.matrix_local.inverted() @ ankle.matrix_local
            pos = pos + turns[parent.name] @ link.translation
            ankle = parent
        return pos

    cuts = join(step[:32], mirror(step[:34], rest), 9, left_ankle)
    # The same high diagonal in both hands, flowing into the axe follow-through.
    clap = mirror(slash[:19], rest, arm_only=True)
    # Take the weight on the feet before the axe descends. In the original
    # jump the feet stop in one frame. Ease through that landing and trim the
    # long crouch under the head before the standing recovery.
    down = stretch(slam[47:53], 10) + slam[52:57] + stretch(slam[57:78], 17) + slam[78:111]
    double = join(cuts, stretch(slam[46:50], 11) + down[4:], 10, chest_space=True)
    overhead = join(high[:24], stretch(slam[44:48], 6) + down, 10, chest_space=True)
    close = join(clap, down[4:], 6)

    def recover(frames, steps):
        # Keep the sweep and landing at full resolution. Only shorten the rise.
        return frames[:-48] + stretch(frames[-48:], steps) + frames[-1:]

    clips = {
        "DualString": recover(double, 32),
        "DualClap": recover(close, 30),
        "StepSlam": overhead,
        "AxeLeap": recover(stretch(slam[15:33], 25) + slam[32:44] + stretch(slam[44:48], 6) + down, 34),
    }
    clips.update(recoveries)
    paths = {}
    for name, frames in clips.items():
        paths[name] = bake(rig, frames, dst / (name + ".fbx"), name not in recoveries)
        print(name, len(frames), paths[name][-1], flush=True)
    if args.root:
        args.root.resolve().write_text(json.dumps(paths, indent=1), encoding="utf-8")
    library["clips"] = [c for c in library["clips"] if c["name"] not in clips]
    for name in clips:
        library["clips"].append({"name": name, "category": "Melee", "fbx": (dst / (name + ".fbx")).as_posix()})
    manifest.write_text(json.dumps(library, indent=1), encoding="utf-8")


main()
