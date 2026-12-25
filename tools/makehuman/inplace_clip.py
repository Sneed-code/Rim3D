# Makes a feet-planted copy of a prepared Mixamo clip (sneed 2026-12-14: "one of the 3rd combos makes me shuffle forward
# instead of punch"): Mixamo's Lead Jab steps 45 cm forward into the punch and back out of it, and in the game that read
# as a shuffle, not a punch. The copy keeps the arms, the chest and the head as the clip has them (each spine bone turned
# so the chest faces exactly where it did), and holds the hips and the legs where they stand at the hold moment, so the
# feet stay planted and the body does not travel. Run by Blender (art step `mixamo-inplace`):
#   blender -b -noaudio --python tools/makehuman/inplace_clip.py -- <in.fbx> <out.fbx> [hold seconds, default 0.1]
import os
import sys

import bpy

argv = sys.argv[sys.argv.index("--") + 1:]
src, dst = argv[0], argv[1]
hold_seconds = float(argv[2]) if len(argv) > 2 else 0.1

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=os.path.abspath(src))
arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
scene = bpy.context.scene
action = arm.animation_data.action
first, last = (int(round(f)) for f in action.frame_range)
fps = scene.render.fps / scene.render.fps_base
hold = first + int(round(hold_seconds * fps))


def bone(suffix):
    for b in arm.pose.bones:
        if b.name.lower().endswith(suffix.lower()):
            return b
    return None


hips = bone("Hips")
spine = bone("Spine")
legs = [b for b in (bone(n) for n in ("LeftUpLeg", "LeftLeg", "LeftFoot", "LeftToeBase", "RightUpLeg", "RightLeg", "RightFoot",
                                      "RightToeBase")) if b is not None]
if hips is None or spine is None:
    sys.exit(f"inplace_clip: no Hips or Spine bone in {src}")
for b in [hips, spine] + legs:
    b.rotation_mode = "QUATERNION"

# The hold moment's hips and legs (their own channels), and every frame's spine in the armature's space.
scene.frame_set(hold)
held = {b.name: (b.location.copy(), b.rotation_quaternion.copy()) for b in [hips] + legs}
spine_space = {}
for f in range(first, last + 1):
    scene.frame_set(f)
    spine_space[f] = spine.matrix.copy()

for f in range(first, last + 1):
    scene.frame_set(f)
    for b in [hips] + legs:
        loc, rot = held[b.name]
        b.location = loc
        b.rotation_quaternion = rot
        b.keyframe_insert("location", frame=f)
        b.keyframe_insert("rotation_quaternion", frame=f)
    bpy.context.view_layer.update()
    # The chest as it was: the spine's turn in the armature's space kept, its place following the held hips.
    m = spine_space[f].copy()
    m.translation = spine.matrix.translation
    spine.matrix = m
    bpy.context.view_layer.update()
    spine.keyframe_insert("rotation_quaternion", frame=f)
    spine.keyframe_insert("location", frame=f)

# Only the clip's own frames (the scene's default end, 250, would bake a long still tail onto it).
scene.frame_start = first
scene.frame_end = last
# As mixamo_prep.py exports (the armature not named "Armature": Unreal drops a top node of that name).
for obj in bpy.data.objects:
    if obj.type == "ARMATURE":
        obj.name = "MixamoRig"
bpy.ops.object.select_all(action="SELECT")
os.makedirs(os.path.dirname(os.path.abspath(dst)), exist_ok=True)
bpy.ops.export_scene.fbx(filepath=os.path.abspath(dst), use_selection=True, object_types={"ARMATURE", "MESH"}, add_leaf_bones=False,
                         bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False, mesh_smooth_type="FACE")
print(f"inplace_clip: {src} -> {dst}, hips and legs held at {hold_seconds:.2f} s, frames {first}-{last}")
