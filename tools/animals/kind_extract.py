"""One animal model, as it stands in one frame of one of its clips, as plain arrays for kind.py.

  blender -b --factory-startup -P tools/animals/kind_extract.py -- <file.glb> <out.npz> [--clip NAME] [--frame N]

Some free models have a bind pose that is no pose at all, so the body is taken as it stands in a clip: that standing body
becomes the new bind pose. Writes the points, triangles, their places on the maker's maps, the maps themselves beside the
file, the bones' places and the skin's weights. World metres of the file, untouched otherwise.
"""
import json
import os
import sys

import bpy
import numpy as np

args = sys.argv[sys.argv.index("--") + 1:]
opt = {args[i]: args[i + 1] for i in range(2, len(args) - 1) if args[i].startswith("--")}
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=args[0])
scene = bpy.context.scene
for o in scene.objects:
    if o.animation_data:
        for track in o.animation_data.nla_tracks:
            track.mute = True
arms = [o for o in scene.objects if o.type == "ARMATURE"]
arm = max(arms, key=lambda o: len(o.data.bones)) if arms else None
if arm and "--clip" in opt:
    action = min((a for a in bpy.data.actions if opt["--clip"] in a.name), key=lambda a: len(a.name))
    arm.animation_data_create()
    arm.animation_data.action = action
    if arm.animation_data.action_slot is None and action.slots:
        arm.animation_data.action_slot = action.slots[0]
scene.frame_set(int(opt.get("--frame", 0)))
graph = bpy.context.evaluated_depsgraph_get()
bones = [b.name for b in arm.data.bones] if arm else []
V, F, UV, M, W, mats, N = [], [], [], [], [], [], []
base = 0
out = args[1][:-4]


def image_of(mat, socket):
    p = next((n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None) if mat and mat.node_tree else None
    if p is None or not p.inputs[socket].links:
        return None, [1, 1, 1, 1] if p is None else list(p.inputs[socket].default_value) if socket == "Base Color" else None
    todo, seen = [p.inputs[socket].links[0].from_node], set()
    while todo:
        n = todo.pop()
        if n.type == "TEX_IMAGE" and n.image:
            path = "%s_%s.png" % (out, bpy.path.clean_name(n.image.name))
            if not os.path.exists(path):
                n.image.filepath_raw = path
                n.image.file_format = "PNG"
                n.image.save()
            return os.path.basename(path), None
        if n.name in seen:
            continue
        seen.add(n.name)
        todo += [l.from_node for i in n.inputs for l in i.links]
    return None, None


for o in list(scene.objects):
    if o.type != "MESH" or o.name.startswith("Icosphere"):
        continue
    e = o.evaluated_get(graph)
    me = e.to_mesh()
    me.calc_loop_triangles()
    nv, nt = len(me.vertices), len(me.loop_triangles)
    if nt == 0 or len(me.uv_layers) == 0:
        print("SKIP", o.name, nt)
        continue
    co = np.empty(nv * 3, np.float64)
    me.vertices.foreach_get("co", co)
    m = np.array(e.matrix_world)
    co = co.reshape(-1, 3) @ m[:3, :3].T + m[:3, 3]
    tri = np.empty(nt * 3, np.int32)
    me.loop_triangles.foreach_get("vertices", tri)
    loops = np.empty(nt * 3, np.int32)
    me.loop_triangles.foreach_get("loops", loops)
    uv = np.empty(len(me.loops) * 2, np.float32)
    me.uv_layers[0].data.foreach_get("uv", uv)
    mi = np.empty(nt, np.int32)
    me.loop_triangles.foreach_get("material_index", mi)
    cn = np.empty(len(me.loops) * 3, np.float32)
    me.corner_normals.foreach_get("vector", cn)
    cn = cn.reshape(-1, 3)[loops] @ np.linalg.inv(m[:3, :3])
    slots = []
    for mat in (o.data.materials or [None]):
        name = mat.name if mat else "none"
        if name not in [x["name"] for x in mats]:
            colour, flat = image_of(mat, "Base Color")
            normal, _ = image_of(mat, "Normal")
            alpha, _ = image_of(mat, "Alpha")
            mats.append({"name": name, "colour": colour, "flat": flat, "normal": normal, "cut": alpha is not None})
        slots.append([x["name"] for x in mats].index(name))
    w = np.zeros((nv, max(1, len(bones))), np.float32)
    names = {g.index: bones.index(g.name) for g in o.vertex_groups if g.name in bones}
    for v in o.data.vertices:
        for g in v.groups:
            if g.group in names:
                w[v.index, names[g.group]] += g.weight
    V.append(co)
    F.append(tri.reshape(-1, 3) + base)
    UV.append(uv.reshape(-1, 2)[loops].reshape(-1, 3, 2))
    N.append(cn.reshape(-1, 3, 3))
    M.append(np.array(slots, np.int32)[mi])
    W.append(w)
    base += nv
    print("GOT", o.name, nv, nt, [mats[k]["name"] for k in slots])
heads = np.array([(arm.matrix_world @ arm.pose.bones[b].matrix).translation[:] for b in bones]) if arm else np.zeros((0, 3))
parents = np.array([bones.index(b.parent.name) if b.parent else -1 for b in arm.data.bones]) if arm else np.zeros(0)
np.savez_compressed(args[1], V=np.concatenate(V), F=np.concatenate(F), UV=np.concatenate(UV), N=np.concatenate(N).astype(np.float32), M=np.concatenate(M), W=np.concatenate(W),
                    J=heads, P=parents, bones=np.array(bones), mats=json.dumps(mats))
print("EXTRACTED", args[1], len(np.concatenate(V)), len(np.concatenate(F)), mats)
