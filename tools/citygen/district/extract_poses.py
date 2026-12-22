"""Poses for people.py: eight frames of each cleaned mocap clip as JSON (rest and world matrices of the clip skeleton).

    python3 -I extract_poses.py CLIPS_DIR OUT_DIR PairChitchat InspectWork ...
"""
import json
import os
import sys

import bpy

BONES = ["Hips", "Spine", "Spine1", "Spine2", "Neck", "Head"]
for side in ("Left", "Right"):
    BONES += [side + b for b in ("Shoulder", "Arm", "ForeArm", "Hand", "UpLeg", "Leg", "Foot", "ToeBase")]
    BONES += ["%sHand%s%d" % (side, f, i) for f in ("Index", "Middle", "Ring", "Pinky", "Thumb") for i in (1, 2, 3)]


def flat(m):
    return [round(v, 5) for row in m for v in row]


def main():
    clips, out_dir, *names = sys.argv[1:]
    for name in names:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=os.path.join(clips, name, name + ".fbx"), use_custom_props=False)
        rig = next(o for o in bpy.data.objects if o.type == "ARMATURE")
        action = rig.animation_data.action if rig.animation_data else None
        first, last = action.frame_range if action else (2, 100)
        out = {"rest": {b: flat(rig.matrix_world @ rig.data.bones["mixamorig:" + b].matrix_local) for b in BONES}, "frames": {}}
        for i in range(8):
            f = int(first + (last - first) * (i + .5) / 8)
            bpy.context.scene.frame_set(f)
            out["frames"][f] = {b: flat(rig.matrix_world @ rig.pose.bones["mixamorig:" + b].matrix) for b in BONES}
        with open(os.path.join(out_dir, name + ".json"), "w") as fh:
            json.dump(out, fh)


main()
