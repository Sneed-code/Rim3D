"""The killers' moves (clips/<Name>.npz, written by sword.py and spear.py) as .fbx for Unreal's import, on the cleaned clips' own skeleton.

    blender -b -P tools/executions/tofbx.py -- <any cleaned clip's .fbx> <out folder> ExecSword ExecSpear"""
import os, sys
import bpy
import numpy as np
from mathutils import Matrix, Vector

CLIPS = os.environ.get("PAIR_WORK", "/root/work/pair") + "/clips"


def fbx(template, out, name):
    z = np.load(f"{CLIPS}/{name}.npz"); at = {str(b): i for i, b in enumerate(z["names"])}
    bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.fbx(filepath=template, use_anim=False)
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE"); arm.animation_data_clear(); arm.name = "Armature"
    sc = bpy.context.scene; sc.render.fps = 30; sc.frame_start, sc.frame_end = 0, len(z["R"]) - 1; Wi = arm.matrix_world.inverted(); wr = arm.matrix_world.to_3x3().normalized()
    bones = [b for b in arm.pose.bones if b.name.split(":")[-1] in at]; rest = {b.name: b.bone.matrix_local.to_3x3() for b in arm.pose.bones}; last = {}
    for b in arm.pose.bones: b.rotation_mode = "QUATERNION"
    arm.animation_data_create().action = bpy.data.actions.new(name)
    for q in range(len(z["R"])):
        done = {}
        for b in bones:
            i = at[b.name.split(":")[-1]]; pose = wr.inverted() @ Matrix(z["R"][q][i].tolist()); done[b.name] = pose; p = b.parent
            up = done.get(p.name, rest[p.name]) if p else None
            r = (rest[b.name].inverted() @ (rest[p.name] @ up.inverted() @ pose if p else pose)).to_quaternion()
            if b.name in last and r.dot(last[b.name]) < 0: r.negate()
            last[b.name] = r; b.rotation_quaternion = r; b.keyframe_insert("rotation_quaternion", frame=q)
            if not p: b.location = rest[b.name].inverted() @ (Wi @ Vector(z["P"][q][i].tolist()) - b.bone.head_local); b.keyframe_insert("location", frame=q)
    os.makedirs(f"{out}/{name}", exist_ok=True); bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.fbx(filepath=f"{out}/{name}/{name}.fbx", use_selection=True, object_types={"ARMATURE", "MESH"}, add_leaf_bones=False, bake_anim=True, bake_anim_use_all_bones=True,
                             bake_anim_use_nla_strips=False, bake_anim_use_all_actions=False, bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0)
    print("FBX", name, len(z["R"]), flush=True)


template, out, *names = sys.argv[sys.argv.index("--") + 1:]
for n in names: fbx(template, out, n)
