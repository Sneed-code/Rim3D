#!/usr/bin/env python3
"""Where a biting animal's jaws are through a clip: the `track` of a `grab` block in data/defs/Things/Animals.json.

    blender -b --factory-startup -P tools/animals/grip_track.py -- <model.glb> <clip> <head bone> <jaw bone> \
        <upper x,y,z> <lower x,y,z> <close step> <open step>

`upper` and `lower` are the points between which the prey is held, in metres in each bone's own space: on the
middle line, about 0.4 m behind the front teeth of a T-rex, so the body hangs out on both sides and is seen.
Prints the flat list [step, metres in front, metres to the side, height, ...] in sim steps (30 a second), dense while the jaws
are shut, and the lowest point and the width of the gap while they hold, to check the numbers against the picture.
See docs/design/thrown-bodies.md "Another big animal".
"""
import sys

import bpy
from mathutils import Vector

STEPS_PER_SECOND = 30


def main() -> None:
    model, clip, head, jaw, upper, lower, shut, opened = sys.argv[sys.argv.index("--") + 1:]
    points = [Vector([float(v) for v in p.split(",")]) for p in (upper, lower)]
    first, last = int(shut), int(opened)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=model)
    scene = bpy.context.scene
    rig = next(o for o in scene.objects if o.type == "ARMATURE")
    for track in rig.animation_data.nla_tracks:
        track.mute = True
    action = next(a for a in bpy.data.actions if a.name == clip or a.name.startswith(clip + "_"))
    rig.animation_data.action = action
    if action.slots:
        rig.animation_data.action_slot = action.slots[0]
    length = (action.frame_range[1] - action.frame_range[0]) / scene.render.fps
    end = int(length * STEPS_PER_SECOND + 0.01)

    rows, gaps = [], []
    for step in range(end + 1):
        frame = action.frame_range[0] + step / STEPS_PER_SECOND * scene.render.fps
        scene.frame_set(int(frame), subframe=frame - int(frame))
        a, b = (rig.matrix_world @ rig.pose.bones[bone].matrix @ p for bone, p in zip((head, jaw), points))
        middle = (a + b) / 2
        rows.append([step, round(-middle.y, 2), round(middle.x, 2), round(middle.z, 2)])
        gaps.append((a - b).length)
    keep = set(range(0, first, 4)) | set(range(first, last + 1, 2)) | {end}
    print("TRACK", [v for step in sorted(keep) for v in rows[step]])
    held = range(first, min(last, end) + 1)
    print(f"HELD lowest {min(rows[i][3] for i in held):.2f} m, highest {max(rows[i][3] for i in held):.2f} m, "
          f"gap {min(gaps[i] for i in held):.2f} to {max(gaps[i] for i in held):.2f} m, clip {length:.2f} s")


main()
