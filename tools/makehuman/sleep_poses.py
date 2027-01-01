# Twelve sleeping poses lying on the ground (sneed 2026-12-07: "it just stands! there needs to be a sleeping position (on
# the ground). have multiple sleeping positions (at least 12) and it picks one at random each day for each pawn").
# Mixamo's sleeping clips need an Adobe sign-in and are only three, so the poses are made here, on the game's shared
# clip rig (game/Saved/Mocap/MixamoNew/Rig.blend, written by mixamo_prep.py), as 4 s breathing loops: the body is laid
# on its back, front or a side, then each listed bone is aimed along a direction given in the body's own frame (right,
# forward = where the face looks, up = towards the head), parents first; bones not listed keep their rest pose under
# their parent. The hips are then lowered until the lowest bone is the pose's clearance above the floor. Each clip goes
# out as the armature alone, as mixamo_prep.py writes clips, to game/Saved/Mocap/Sleep/SleepNN.fbx and is listed (category
# Sleep) in game/Saved/Mocap/Mixamo/mixamo.json, so `MakeHumanArt -Clips -Only=Sleep01,...` imports them (art step
# sleep-poses). Kept out of MixamoNew: mixamo_extra.py would list them again as "Other".
#   blender.exe -b -noaudio --python tools/makehuman/sleep_poses.py -- game/Saved/Mocap/MixamoNew
import json
import math
import os
import sys

import bpy
from mathutils import Matrix, Quaternion, Vector

dst = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
rig_blend = os.path.join(dst, "Rig.blend")
out_dir = os.path.join(os.path.dirname(dst), "Sleep")
manifest_path = os.path.join(os.path.dirname(dst), "Mixamo", "mixamo.json")
RIG = "MixamoRig"
FPS = 30
LOOP = 120  # frames (4 s)


def V(r, f, u):
    return Vector((r, f, u)).normalized()


# The body's frame in the world for each way of lying, as columns (right, forward, up). The head points to +Y.
LIE = {
    "back": ((-1, 0, 0), (0, 0, 1), (0, 1, 0)),
    "front": ((1, 0, 0), (0, 0, -1), (0, 1, 0)),
    "left": ((0, 0, 1), (1, 0, 0), (0, 1, 0)),    # on its left side (the right side up)
    "right": ((0, 0, -1), (-1, 0, 0), (0, 1, 0)),  # on its right side
}


def mirror(spec):
    """Left bones to right and back, with the right axis flipped."""
    out = {}
    for name, d in spec.items():
        other = name.replace("Left", "#").replace("Right", "Left").replace("#", "Right")
        out[other] = Vector((-d.x, d.y, d.z))
    return out


def sym(spec):
    """A spec for the left side, copied mirrored to the right."""
    out = dict(spec)
    out.update(mirror(spec))
    return out


ARMS_SIDE = {"LeftArm": V(-0.35, 0, -1), "LeftForeArm": V(-0.25, 0.1, -1)}
LEGS_STRAIGHT = {"LeftUpLeg": V(-0.1, 0, -1), "LeftLeg": V(-0.1, -0.02, -1)}
CURL = {"Spine": V(0, 0.25, 1), "Spine1": V(0, 0.3, 1), "Spine2": V(0, 0.3, 1), "Neck": V(0, 0.45, 1)}


def on_side(thigh, calf, under=0.12):
    """Lying on the left side, asleep: nothing held up in the air (sneed 2026-12-24: the legs looked "just in a seated
    position"). The upper leg comes over in front and lies down on the bed from the knee on, the lower one lies under it, and
    the upper arm falls forward until its hand is on the bed. `thigh`: how far the upper thigh comes forward; `calf`: how far
    the knee folds; `under`: the same for the lower thigh."""
    s = dict(CURL)
    s.update({"RightUpLeg": V(-0.62 * math.hypot(thigh, 0.85), thigh, -0.85), "RightLeg": V(-0.03, -calf, -1),
              "LeftUpLeg": V(-0.06, under, -1), "LeftLeg": V(0.0, -calf * 0.8 - 0.1, -1),
              "RightArm": V(-0.42, 0.75, -0.45), "RightForeArm": V(-0.62, 0.7, 0.3),
              "LeftArm": V(0.08, 0.8, -0.1), "LeftForeArm": V(0.05, 0.45, 0.9)})
    return s


POSES = [
    # name, lying, clearance (m from the lowest bone to the floor), bones
    ("Sleep01", "back", 0.09, {**sym(ARMS_SIDE), **sym(LEGS_STRAIGHT)}),
    ("Sleep02", "back", 0.09, {**sym({"LeftArm": V(-0.3, 0.15, -1)}), "LeftForeArm": V(0.85, 0.5, 0.15),
                               "RightForeArm": V(-0.85, 0.5, 0.3), **sym(LEGS_STRAIGHT)}),
    ("Sleep03", "back", 0.09, {**sym({"LeftArm": V(-1, -0.05, 0.55), "LeftForeArm": V(0.8, -0.25, 0.5)}),
                               "LeftUpLeg": V(-0.05, 0, -1), "LeftLeg": V(0.05, 0, -1),
                               "RightUpLeg": V(0.12, 0, -1), "RightLeg": V(0.05, 0.02, -1)}),
    ("Sleep04", "back", 0.09, {**sym(ARMS_SIDE), "LeftUpLeg": V(-0.1, 0, -1), "LeftLeg": V(-0.1, 0, -1),
                               "RightUpLeg": V(0.12, 0.7, -0.7), "RightLeg": V(0.05, -0.65, -0.8)}),
    ("Sleep05", "left", 0.10, on_side(1.35, 0.55, 0.16)),
    ("Sleep06", "right", 0.10, mirror(on_side(1.1, 0.5, 0.08))),
    ("Sleep07", "left", 0.10, {**on_side(0.8, 0.35, 0.05), "Spine1": V(0, 0.1, 1), "Neck": V(0, 0.2, 1)}),
    ("Sleep08", "right", 0.10, {**mirror(on_side(0.75, 0.3, 0.02)), "LeftArm": V(0.1, 0.45, -0.9),
                                "LeftForeArm": V(1.0, 0.45, -0.4), "Spine1": V(0, 0.08, 1), "Neck": V(0, 0.15, 1)}),
    ("Sleep09", "front", 0.13, {**sym({"LeftArm": V(-1, 0, 0.35), "LeftForeArm": V(0.3, 0.1, 1),
                                       "LeftUpLeg": V(-0.15, 0, -1), "LeftLeg": V(-0.12, -0.05, -1)})}),
    ("Sleep10", "front", 0.13, {"LeftUpLeg": V(-0.7, 0, -0.7), "LeftLeg": V(-0.1, -0.1, -1),
                                "RightUpLeg": V(0.1, 0, -1), "RightLeg": V(0.08, -0.05, -1),
                                "LeftArm": V(-1, 0, 0.3), "LeftForeArm": V(0.3, 0.05, 1),
                                "RightArm": V(0.3, -0.1, -1), "RightForeArm": V(0.2, -0.2, -1)}),
    ("Sleep11", "back", 0.09, {**sym({"LeftArm": V(-1, 0, 0.3), "LeftForeArm": V(-1, 0.1, 0.55),
                                       "LeftUpLeg": V(-0.45, 0, -1), "LeftLeg": V(-0.4, 0, -1)})}),
    ("Sleep12", "left", 0.10, {**on_side(0.95, 0.6, 0.1), "LeftArm": V(-0.1, 0.3, 1), "LeftForeArm": V(0.1, 0.8, 0.35),
                               "Neck": V(0, 0.15, 1)}),
]


def find(arm, short):
    for pb in arm.pose.bones:
        if pb.name == short or pb.name.endswith(":" + short) or pb.name.endswith("_" + short):
            return pb
    return None


def bone_order(arm):
    out = []

    def walk(b):
        out.append(b)
        for c in b.children:
            walk(c)
    for b in arm.data.bones:
        if b.parent is None:
            walk(b)
    return out


def load_rig():
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    for action in list(bpy.data.actions):
        bpy.data.actions.remove(action)
    with bpy.data.libraries.load(rig_blend) as (data_from, data_to):
        data_to.objects = list(data_from.objects)
    rig = None
    for obj in data_to.objects:
        if obj is not None and obj.type == "ARMATURE":
            bpy.context.scene.collection.objects.link(obj)
            rig = obj
    rig.name = RIG
    if rig.animation_data:
        rig.animation_data.action = None
    for pb in rig.pose.bones:
        pb.rotation_mode = "QUATERNION"
        pb.matrix_basis = Matrix.Identity(4)
    bpy.context.view_layer.update()
    return rig


def rest_frame(rig):
    def head(n):
        return rig.data.bones[find(rig, n).name].head_local
    up = (head("Head") - head("Hips")).normalized()
    right = (head("RightArm") - head("LeftArm"))
    right = (right - up * right.dot(up)).normalized()
    fwd = up.cross(right).normalized()
    return Matrix((right, fwd, up)).transposed()  # columns right, forward, up


def pose(rig, lying, clearance, spec):
    for pb in rig.pose.bones:
        pb.matrix_basis = Matrix.Identity(4)
    bpy.context.view_layer.update()
    body = rest_frame(rig)
    world = Matrix(LIE[lying]).transposed()
    turn = world @ body.inverted()          # rest body frame -> lying body frame
    body_to_world = world                   # a body-frame direction -> the world
    hips = find(rig, "Hips")
    m = (turn.to_4x4() @ hips.bone.matrix_local)
    m.translation = Vector((0, 0, 1.0))
    hips.matrix = m
    bpy.context.view_layer.update()
    wanted = {}
    for short, d in spec.items():
        pb = find(rig, short)
        if pb is not None:
            wanted[pb.name] = body_to_world @ d
    for b in bone_order(rig):
        if b.name not in wanted:
            continue
        pb = rig.pose.bones[b.name]
        cur = pb.matrix.copy()
        y = cur.to_3x3().col[1].normalized()
        q = y.rotation_difference(wanted[b.name].normalized())
        new = (q.to_matrix() @ cur.to_3x3()).to_4x4()
        new.translation = cur.translation
        pb.matrix = new
        bpy.context.view_layer.update()
    low = min(min(pb.head.z, pb.tail.z) for pb in rig.pose.bones)
    m = hips.matrix.copy()
    m.translation.z -= low - clearance
    hips.matrix = m
    bpy.context.view_layer.update()


def key_loop(rig):
    scene = bpy.context.scene
    scene.render.fps = FPS
    scene.frame_start, scene.frame_end = 1, LOOP + 1
    rig.animation_data_create()
    rig.animation_data.action = bpy.data.actions.new(rig.name + "_sleep")
    rest = {pb.name: pb.matrix_basis.copy() for pb in rig.pose.bones}
    breath = {"Spine1": 1.2, "Spine2": 1.8, "Neck": -0.8}  # degrees about each bone's own X at the top of a breath
    for frame, share in ((1, 0.0), (LOOP // 2 + 1, 1.0), (LOOP + 1, 0.0)):
        for pb in rig.pose.bones:
            pb.matrix_basis = rest[pb.name]
        for short, deg in breath.items():
            pb = find(rig, short)
            if pb is not None:
                pb.rotation_quaternion = pb.rotation_quaternion @ Quaternion((1, 0, 0), math.radians(deg * share))
        for pb in rig.pose.bones:
            pb.keyframe_insert("location", frame=frame)
            pb.keyframe_insert("rotation_quaternion", frame=frame)


def export(path):
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"ARMATURE"}, add_leaf_bones=False,
                             bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False)


if not os.path.isfile(rig_blend):
    print(f"[sleep_poses] no {rig_blend} (run the art step mixamo-motions first); nothing done", flush=True)
    sys.exit(0)
if not os.path.isfile(manifest_path):
    print(f"[sleep_poses] no {manifest_path} (run mixamo_prep.py first); nothing done", flush=True)
    sys.exit(0)
os.makedirs(out_dir, exist_ok=True)
with open(manifest_path, encoding="utf-8") as fh:
    manifest = json.load(fh)
clips = [c for c in manifest.setdefault("clips", []) if not str(c.get("name", "")).startswith("Sleep")]
for name, lying, clearance, spec in POSES:
    rig = load_rig()
    pose(rig, lying, clearance, spec)
    key_loop(rig)
    out = os.path.join(out_dir, name + ".fbx")
    export(out)
    clips.append({"name": name, "category": "Sleep", "fbx": out.replace("\\", "/")})
    print("[sleep_poses]", name, lying, "->", out, flush=True)
manifest["clips"] = clips
with open(manifest_path, "w", encoding="utf-8") as fh:
    json.dump(manifest, fh, indent=1)
print("[sleep_poses]", len(POSES), "sleeping poses", flush=True)
