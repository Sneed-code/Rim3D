"""Puts recorded swimming on the game's skeleton (docs/design/pools.md "The motions").

    python3 -I tools/swim/swim_clips.py <folder with the CMU FBX files> <a cleaned mocap FBX with the body's mesh> <out folder> [names]

The recordings are Carnegie Mellon's (mocap.cs.cmu.edu, free for any use, not to be sold as clips): swimmers of subjects 79,
80, 125 and 126, as FBX from huggingface.co/datasets/gbionics/cmu-fbx. Every take is one or more whole strokes that repeat,
the head towards -Y (the way the pawn faces), the hips over the origin at the height HIP. The game lifts it to the water.
Needs Blender as a Python module (bpy) or Blender's own Python.
"""
import json
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

FPS = 30
HIP = 0.9
BONES = {"Hips": "hip", "Spine": "abdomen", "Spine1": "chest", "Spine2": "chest", "Neck": "neck", "Head": "head"}
for side, s in (("Left", "l"), ("Right", "r")):
    BONES.update({side + "Shoulder": s + "Collar", side + "Arm": s + "Shldr", side + "ForeArm": s + "ForeArm", side + "Hand": s + "Hand",
                  side + "UpLeg": s + "Thigh", side + "Leg": s + "Shin", side + "Foot": s + "Foot"})
LIMBS = ("Arm", "ForeArm", "UpLeg", "Leg")
# take: the recording. pitch: the trunk's slope in degrees, head up. about: seconds one stroke may take. strokes: how many in the loop.
# legs: how much of the hanging of the legs is taken out (the swimmers lay on a bench, so their legs hung or were propped up).
# elbow: how much of the elbow's bend stays.
TAKES = {
    "SwimCrawl": dict(take="125_06", pitch=3, about=(1.0, 3.2), strokes=2, legs=0.9, elbow=1.0),
    "SwimBreast": dict(take="126_03", pitch=8, about=(1.0, 3.2), strokes=2, legs=0.9, elbow=0.6),
    "SwimBack": dict(take="126_01", pitch=6, about=(1.0, 3.2), strokes=2, legs=0.9, elbow=0.9),
    "SwimButterfly": dict(take="126_06", pitch=4, about=(1.0, 3.2), strokes=2, legs=0.9, elbow=0.7),
    "SwimTread": dict(take="126_03", pitch=80, about=(1.0, 3.2), strokes=2, legs=0.75, elbow=0.8, arms=55),
}
# Recorded for the game (docs/design/mocap-clips.md), from the folder of cleaned clips that the body comes from.
# tip: degrees the head goes down, so that the water comes to the ears (it was recorded lying on a floor).
OURS = {"SwimBackFloat": dict(clip="FloatOnBack", tip=6)}


def short(name):
    return name.split(":")[-1]


def load(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=path)
    return [o for o in bpy.data.objects if o not in before]


def rot(m):
    return np.array(m.to_3x3().normalized())


def swing(a, b):
    """The turn that takes direction a to b."""
    a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
    v = np.cross(a, b)
    k = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + k + k @ k / (1 + a @ b)


def about_x(deg):
    c, s = np.cos(np.radians(deg)), np.sin(np.radians(deg))
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])


def about_z(rad):
    c, s = np.cos(rad), np.sin(rad)
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])


def capture(path):
    """Every bone's turn away from the recording's own standing pose, and its hips' path."""
    new = load(path)
    arm = next(o for o in new if o.type == "ARMATURE")
    w = rot(arm.matrix_world)
    rest = {b.name: (w @ rot(b.matrix_local), w @ np.array(b.tail_local - b.head_local)) for b in arm.data.bones}
    first, last = (int(x) for x in arm.animation_data.action.frame_range)
    turns = {b: [] for b in set(BONES.values())}
    hips = []
    for f in range(first, last + 1):
        bpy.context.scene.frame_set(f)
        for b in turns:
            turns[b].append(w @ rot(arm.pose.bones[b].matrix) @ rest[b][0].T)
        hips.append(np.array(arm.matrix_world @ arm.pose.bones["hip"].head))
    for o in new:
        bpy.data.objects.remove(o)
    return {b: np.array(t) for b, t in turns.items()}, np.array(hips), {b: rest[b][1] for b in turns}


def level(turns, pitch):
    """The way the head points turned to -Y, and the trunk pitched as a swimmer lies in the water."""
    trunk = turns["chest"][:, :, 2] + turns["abdomen"][:, :, 2] + turns["hip"][:, :, 2]
    mean = trunk.mean(0)
    yaw = -np.pi / 2 - np.arctan2(mean[1], mean[0])
    out = {b: about_z(yaw) @ t for b, t in turns.items()}
    up = np.degrees(np.arctan2(mean[2], np.hypot(mean[0], mean[1])))
    out = {b: about_x(up - pitch) @ t for b, t in out.items()}
    # Not leaning to one side either: the shoulders and hips lie level on average.
    along = np.array([0, -np.cos(np.radians(pitch)), np.sin(np.radians(pitch))])
    across = out["chest"][:, :, 0].mean(0) + out["hip"][:, :, 0].mean(0)
    across -= along * (across @ along)
    flat = np.array([np.sign(across[0]), 0.0, 0.0])
    roll = swing(across, flat)
    return {b: roll @ t for b, t in out.items()}, up


def part(r, k):
    """The turn r, only k of it."""
    axis, angle = Matrix(r.tolist()).to_quaternion().to_axis_angle()
    angle = (angle + np.pi) % (2 * np.pi) - np.pi
    return np.array(Matrix.Rotation(angle * k, 3, axis))


def fit(turns, dirs, spec):
    """Legs brought into the body's line, elbows straightened."""
    out = dict(turns)
    n = len(turns["hip"])
    line = -(turns["chest"][:, :, 2] + turns["abdomen"][:, :, 2] + turns["hip"][:, :, 2]).mean(0)
    line /= np.linalg.norm(line)
    for s in "lr":
        thigh = np.array([t @ dirs[s + "Thigh"] for t in out[s + "Thigh"]])
        shin = np.array([t @ dirs[s + "Shin"] for t in out[s + "Shin"]])
        reach = np.linalg.norm(thigh / np.linalg.norm(thigh[0]) + shin / np.linalg.norm(shin[0]), axis=1)
        straight = reach >= np.percentile(reach, 80)
        def inline(d):  # up or down into the line, as far out to the side as recorded
            d = d / np.linalg.norm(d)
            return part(swing(d, line * np.sqrt(1 - d[0] ** 2) + np.array([d[0], 0, 0])), spec["legs"])

        a = inline(thigh[straight].mean(0))
        b = inline(a @ shin[straight].mean(0))
        for bone, m in ((s + "Thigh", a), (s + "Shin", b @ a), (s + "Foot", b @ a)):
            out[bone] = m @ out[bone]
        bent = [out[s + "Shldr"][i].T @ out[s + "ForeArm"][i] for i in range(n)]
        fore = np.array([out[s + "Shldr"][i] @ part(bent[i], spec["elbow"]) for i in range(n)])
        out[s + "Hand"] = np.array([fore[i] @ out[s + "ForeArm"][i].T @ out[s + "Hand"][i] for i in range(n)])
        out[s + "ForeArm"] = fore
    for s in "lr":
        for bone in ("Shldr", "ForeArm", "Hand"):
            out[s + bone] = about_x(spec.get("arms", 0)) @ out[s + bone]
    return out


def features(turns):
    return np.concatenate([turns[b].reshape(len(turns[b]), 9) * w for b, w in
                           (("hip", 0.5), ("chest", 0.5), ("lShldr", 1), ("rShldr", 1), ("lForeArm", 1), ("rForeArm", 1), ("lThigh", 1), ("rThigh", 1),
                            ("lShin", 1), ("rShin", 1))], axis=1)


def loop(turns, about, strokes):
    """The stroke's length, and the piece of the recording whose end meets its beginning best."""
    f = features(turns)
    n = len(f)
    lags = np.arange(int(about[0] * FPS), int(about[1] * FPS))
    err = np.array([np.mean(np.sum((f[lag:] - f[:-lag]) ** 2, axis=1)) for lag in lags])
    # The shortest lag that repeats nearly as well as any.
    good = [i for i in range(1, len(lags) - 1) if err[i] <= err[i - 1] and err[i] <= err[i + 1] and err[i] < err.min() * 1.35 + 0.05]
    stroke = int(lags[good[0]] if good else lags[err.argmin()])
    best = None
    v = np.gradient(f, axis=0)
    for length in range(strokes * stroke - 6, strokes * stroke + 7):
        for a in range(16, n - length - 10):
            e = np.sum((f[a] - f[a + length]) ** 2) + 4 * np.sum((v[a] - v[a + length]) ** 2)
            if best is None or e < best[0]:
                best = (e, a, length)
    return stroke, best


def tidy(r):
    u, _, v = np.linalg.svd(r)
    return u @ v


def closed(turns, a, length, blend=14):
    """The piece, its last frames led into what comes before its first."""
    out = {}
    for b, t in turns.items():
        piece = t[a:a + length + 1].copy()
        for i in range(blend):
            k = 0.5 - 0.5 * np.cos(np.pi * (i + 1) / blend)
            at = length - blend + 1 + i
            piece[at] = tidy(piece[at] * (1 - k) + t[a - blend + 1 + i] * k)
        out[b] = piece
    return out


def smooth(t, width=1.0):
    k = np.exp(-0.5 * (np.arange(-3, 4) / width) ** 2)
    k /= k.sum()
    pad = np.concatenate([t[:1]] * 3 + [t] + [t[-1:]] * 3)
    return np.array([tidy(np.tensordot(k, pad[i:i + 7], axes=(0, 0))) for i in range(len(t))])


def export(name, out):
    os.makedirs(os.path.join(out, name), exist_ok=True)
    path = os.path.join(out, name, name + ".fbx")
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, add_leaf_bones=False, bake_anim=True, bake_anim_use_all_actions=False,
                             bake_anim_use_nla_strips=False, bake_anim_simplify_factor=0.0, path_mode="STRIP")
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out, name, name + ".blend"))
    return path


def write(name, body, turns, dirs, bob, out):
    """Onto the game's skeleton, beside its mesh, as every clip needs."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    things = load(body)
    arm = next(o for o in things if o.type == "ARMATURE")
    scene = bpy.context.scene
    scene.render.fps = FPS
    arm.animation_data_clear()
    for a in list(bpy.data.actions):
        bpy.data.actions.remove(a)
    arm.animation_data_create()
    arm.animation_data.action = bpy.data.actions.new(name)
    w = rot(arm.matrix_world)
    scale = arm.matrix_world.to_scale()[0]
    rest = {b.name: rot(b.matrix_local) for b in arm.data.bones}
    n = len(next(iter(turns.values())))
    want = {}
    for b in arm.data.bones:
        key = short(b.name)
        if key not in BONES:
            continue
        kind = key.replace("Left", "").replace("Right", "")
        turn = np.eye(3)
        if kind in LIMBS:
            turn = swing(w @ np.array(b.tail_local - b.head_local), dirs[BONES[key]])
        want[b.name] = [t @ turn @ w @ rest[b.name] for t in turns[BONES[key]]]
    for pose in arm.pose.bones:
        pose.rotation_mode = "QUATERNION"
    order = [b for b in arm.data.bones]  # parents first
    last = {}
    for f in range(n):
        world = {}
        for b in order:
            parent = world[b.parent.name] if b.parent else w
            local_rest = rest[b.parent.name].T @ rest[b.name] if b.parent else rest[b.name]
            at_rest = parent @ local_rest
            world[b.name] = want[b.name][f] if b.name in want else at_rest
            if b.name not in want and f > 0:
                continue
            basis = Matrix((at_rest.T @ world[b.name]).tolist()).to_quaternion()
            if b.name in last and basis.dot(last[b.name]) < 0:
                basis.negate()
            last[b.name] = basis
            pose = arm.pose.bones[b.name]
            pose.rotation_quaternion = basis
            pose.keyframe_insert("rotation_quaternion", frame=f)
            if short(b.name) == "Hips":
                place = Vector((0, 0, HIP + float(bob[f])))
                local = arm.matrix_world.inverted() @ place
                pose.location = b.matrix_local.inverted() @ local
                pose.keyframe_insert("location", frame=f)
    scene.frame_start, scene.frame_end = 0, n - 1
    return export(name, out), scale


def laid(name, path, tip, out):
    """A cleaned clip of our own that already lies in the water (head towards +Y, low over the floor), turned and lifted to where
    the strokes lie."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    arm = next(o for o in load(path) if o.type == "ARMATURE")
    scene = bpy.context.scene
    scene.render.fps = FPS
    first, last = (int(round(x)) for x in arm.animation_data.action.frame_range)
    hips = next(b for b in arm.pose.bones if short(b.name) == "Hips")
    hips.rotation_mode = "QUATERNION"
    was = []
    for f in range(first, last + 1):
        scene.frame_set(f)
        was.append(arm.matrix_world @ hips.matrix)
    mid = sum((m.translation for m in was), Vector()) / len(was)
    lift = Matrix.Translation((0, 0, HIP)) @ Matrix.Rotation(np.radians(tip), 4, "X") @ Matrix.Rotation(np.pi, 4, "Z") @ Matrix.Translation(-mid)
    before = None
    for f, m in enumerate(was, first):
        scene.frame_set(f)
        hips.matrix = arm.matrix_world.inverted() @ lift @ m
        if before and hips.rotation_quaternion.dot(before) < 0:
            hips.rotation_quaternion.negate()
        before = hips.rotation_quaternion.copy()
        hips.keyframe_insert("rotation_quaternion", frame=f)
        hips.keyframe_insert("location", frame=f)
    scene.frame_start, scene.frame_end = first, last
    export(name, out)
    return dict(seconds=round((last - first) / FPS, 3), take=os.path.basename(path))


def main():
    folder, body, out = sys.argv[1:4]
    report = {}
    for name in sys.argv[4:] or [*TAKES, *OURS]:
        if name in OURS:
            clip, clean = OURS[name]["clip"], os.path.dirname(os.path.dirname(os.path.abspath(body)))
            report[name] = laid(name, os.path.join(clean, clip, clip + ".fbx"), OURS[name]["tip"], out)
            print(name, report[name], flush=True)
            continue
        spec = TAKES[name]
        bpy.ops.wm.read_factory_settings(use_empty=True)
        turns, hips, dirs = capture(os.path.join(folder, spec["take"] + ".fbx"))
        turns, up = level(turns, spec["pitch"])
        turns = {b: smooth(t) for b, t in turns.items()}
        stroke, (err, a, length) = loop(turns, spec["about"], spec["strokes"])
        cut, _ = level(closed(turns, a, length), spec["pitch"])  # the swimmer turned round during the recording
        cut = fit(cut, dirs, spec)
        # The recording's own rise and fall of the hips, in metres (its unit is 1/0.45 inch), its slow drift taken out.
        z = hips[a:a + length + 1, 2] * 0.0254 * 0.45 * 2.22
        bob = z - np.linspace(z[0], z[-1], len(z))
        bob = np.clip(bob - bob.mean(), -0.06, 0.06) * 0.6
        path, _ = write(name, body, cut, dirs, bob, out)
        report[name] = dict(seconds=round(length / FPS, 3), stroke=round(stroke / FPS, 2), start=round(a / FPS, 2), seam=round(float(err), 3), pitched=round(float(up), 1), take=spec["take"])
        print(name, report[name], flush=True)
    json.dump(report, open(os.path.join(out, "swim_report.json"), "w"), indent=1)


main()
