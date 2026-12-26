# Checks a cleaned mocap clip for what the game never allows: pops (a joint that jumps in one frame) and sliding feet.
#   blender -b --python tools/mocap/clip_check.py -- <clip.fbx> [clip.fbx ...]
# Prints one line per clip: seconds, hips' lowest, highest and last height (m), the worst one-frame joint jump (degrees
# beyond the frames either side, with its joint and second) and how far each planted toe travels (cm, summed over the time it is planted).
import math
import sys

import bpy

FPS = 30


def clipCheck(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    for pb in arm.pose.bones:
        pb.rotation_mode = "QUATERNION"
    first, last = (int(round(x)) for x in arm.animation_data.action.frame_range)
    root = next(pb for pb in arm.pose.bones if pb.parent is None)
    body = [pb for pb in arm.pose.bones if not any(w in pb.name for w in ("Thumb", "Index", "Middle", "Ring", "Pinky", "_End", "Toe_"))]
    toes = [pb for pb in arm.pose.bones if pb.name.endswith(("LeftToeBase", "RightToeBase"))]
    hips, rots, feet = [], {pb.name: [] for pb in body}, {pb.name: [] for pb in toes}
    for f in range(first, last + 1):
        bpy.context.scene.frame_set(f)
        hips.append((arm.matrix_world @ root.head).z)
        for pb in body:
            rots[pb.name].append(pb.matrix_basis.to_quaternion())
        for pb in toes:
            feet[pb.name].append((arm.matrix_world @ pb.head).copy())
    worst = (0.0, "", 0.0)
    for name, qs in rots.items():
        steps = [math.degrees(a.rotation_difference(b).angle) for a, b in zip(qs, qs[1:])]
        steps = [min(s, 360.0 - s) for s in steps]
        for i in range(1, len(steps) - 1):
            jump = steps[i] - max(steps[i - 1], steps[i + 1])
            if jump > worst[0]:
                worst = (jump, name.split(":")[-1], i / FPS)
    slide = {}
    for name, pts in feet.items():
        low = min(p.z for p in pts)
        total = 0.0
        planted = 0
        for a, b in zip(pts, pts[1:]):
            if a.z < low + 0.03 and b.z < low + 0.03 and abs(a.z - b.z) < 0.004:
                planted += 1
                total += math.hypot(b.x - a.x, b.y - a.y) * 100.0
        slide["L" if "Left" in name else "R"] = f"{total:.0f} cm in {planted / FPS:.1f} s"
    n = len(hips)
    print(f"[clip_check] {bpy.path.basename(path)} {n / FPS:.1f}s hips min {min(hips):.2f} max {max(hips):.2f} last {hips[-1]:.2f}"
          f" | path {' '.join(f'{hips[int(i * (n - 1) / 9)]:.2f}' for i in range(10))}"
          f" | jump {worst[0]:.0f} deg {worst[1]} at {worst[2]:.1f}s | slide {slide}", flush=True)


for file in sys.argv[sys.argv.index("--") + 1:]:
    clipCheck(file)
