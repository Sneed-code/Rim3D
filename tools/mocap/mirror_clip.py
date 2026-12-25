# The same mocap clip done from the other side: left and right swapped (docs/design/riding.md "Getting on and off").
#   blender -b --python tools/mocap/mirror_clip.py -- <in.fbx> <out.fbx>
# Reads a game-ready clip (Mixamo skeleton, faces -Y; tools/mocap/clip_clean.py of the mocap branch) and writes one like it.
# Every bone gets its opposite's turn away from the rest pose, reflected in the plane between left and right.
import os
import sys

import bpy
from mathutils import Matrix

FLIP = Matrix.Diagonal((-1.0, 1.0, 1.0))


def other(name):
    if "Left" in name:
        return name.replace("Left", "Right")
    return name.replace("Right", "Left")


def main():
    src, dst = sys.argv[sys.argv.index("--") + 1:][:2]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=src)
    scene = bpy.context.scene
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    first, last = (int(round(f)) for f in arm.animation_data.action.frame_range)
    world = arm.matrix_world.copy()
    turn = world.to_3x3().normalized()
    rest = {b.name: turn @ b.matrix_local.to_3x3() for b in arm.data.bones}
    root = next(b for b in arm.data.bones if b.parent is None)
    order = []

    def walk(b):
        order.append(b.name)
        for c in b.children:
            walk(c)
    walk(root)
    frames = []
    for f in range(first, last + 1):
        scene.frame_set(f)
        now = {pb.name: turn @ pb.matrix.to_3x3().normalized() for pb in arm.pose.bones}
        at = world @ arm.pose.bones[root.name].head
        frames.append((now, at))
    out = []
    for now, at in frames:
        basis, posed = {}, {}
        for n in order:
            o = other(n) if other(n) in rest else n
            posed[n] = FLIP @ (now[o] @ rest[o].inverted()) @ FLIP @ rest[n]
            up = arm.data.bones[n].parent
            free = rest[n] if up is None else posed[up.name] @ rest[up.name].inverted() @ rest[n]
            basis[n] = (free.inverted() @ posed[n]).to_quaternion()
        spot = FLIP @ at
        out.append((basis, (world @ root.matrix_local).inverted() @ spot))
    arm.animation_data_clear()
    arm.animation_data_create().action = bpy.data.actions.new(os.path.splitext(os.path.basename(dst))[0])
    before = {}
    for i, (basis, move) in enumerate(out):
        for n in order:
            pb = arm.pose.bones[n]
            pb.rotation_mode = "QUATERNION"
            q = basis[n]
            if n in before and before[n].dot(q) < 0.0:
                q = -q
            before[n] = q
            pb.rotation_quaternion = q
            pb.location = move if n == root.name else (0.0, 0.0, 0.0)
            pb.keyframe_insert("rotation_quaternion", frame=1 + i)
            pb.keyframe_insert("location", frame=1 + i)
    scene.render.fps = 30
    scene.frame_start, scene.frame_end = 1, len(out)
    os.makedirs(os.path.dirname(os.path.abspath(dst)), exist_ok=True)
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.fbx(filepath=dst, use_selection=True, object_types={"ARMATURE", "MESH"}, add_leaf_bones=False,
                             bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
                             bake_anim_simplify_factor=0.0, mesh_smooth_type="FACE")
    print("[mirror_clip] wrote", dst, len(out), "frames", flush=True)


main()
