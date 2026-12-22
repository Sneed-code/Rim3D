"""Turns finished suit pieces into the skinned models the game wears (docs/design/suit-body.md).

blender -b --factory-startup -P rig.py -- <out folder> <CreatorMale.fbx> <Male.npz> <where to> <suit> ...
For each suit (Guard, Breaker, ...) and each of its pieces it writes <where to>/<model name>/<model name>.fbx, _LOD1.fbx and _LOD2.fbx
(the 45, 18 and 6 % copies: the full one is for pictures), on the game's own skeleton with the suit's longer arms as its rest pose, in
centimetres. Thin suits carry the women's change of shape as the morph "Womens". The paint stays in the piece's .glb.
Every model is read back and its bones compared with the body's; a wrong one stops the run.
"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "makehuman")]
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix  # noqa: E402

import dress  # noqa: E402
import mh_common  # noqa: E402
import womens_fit  # noqa: E402

LODS = ("_LOD1", "_LOD2", "_LOD3")


def model_name(out, piece):
    return [x for x in os.listdir(os.path.join(out, piece)) if x.endswith(".glb") and "_LOD" not in x][0][:-4]


def binds(rig):
    """Every bone's rest place in the world, in metres."""
    m = rig.matrix_world
    k = 1 if m.to_scale().x * max(abs(b.head_local.z) for b in rig.data.bones) < 10 else .01
    out = {}
    for b in rig.data.bones:
        w = m @ b.matrix_local
        out[b.name] = (w.to_quaternion(), w.translation * k)
    return out


def build(piece, suit, lod, path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    rig, body = dress.load_body()
    for o in body.values():
        bpy.data.objects.remove(o)
    npz = dict(np.load(dress.J["npz"]))
    dress.stretch_points(npz)
    want = binds(rig)
    dress.J["sets"] = [piece]
    objs = dress.wear(rig, npz, None, lod)
    fits = suit in womens_fit.SUITS
    T = np.array(dress.TURN.to_3x3())
    back = np.array(rig.matrix_world)
    changed = 0
    for o in objs:
        n = o.name.split(".")[0]
        if not fits:
            continue
        o.shape_key_add(name="Basis")
        k = o.shape_key_add(name="Womens")
        if n in womens_fit.PARTS:
            v = np.empty(len(o.data.vertices) * 3)
            o.data.vertices.foreach_get("co", v)
            w = v.reshape(-1, 3) @ back[:3, :3].T + back[:3, 3]
            w = womens_fit.womens(w @ T) @ T.T
            k.data.foreach_set("co", ((w - back[:3, 3]) @ np.linalg.inv(back[:3, :3]).T).ravel())
            changed += 1
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    one = objs[0]
    bpy.context.view_layer.objects.active = one
    if len(objs) > 1:
        bpy.ops.object.join()
    if one.data.shape_keys and not changed:
        one.shape_key_clear()
    name = os.path.basename(path)[:-4]
    one.name = one.data.name = name
    slot = model_name(dress.J["out"], piece)
    for m in one.data.materials[1:]:
        if m != one.data.materials[0]:
            raise SystemExit(f"{piece}: more than one paint sheet")
    keep = one.data.materials[0]
    one.data.polygons.foreach_set("material_index", [0] * len(one.data.polygons))
    one.data.materials.clear()
    keep.name = slot
    one.data.materials.append(keep)
    # At most eight bones a point is Unreal's limit; four is what the game's clothes use.
    bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
    bpy.ops.object.vertex_group_normalize_all(group_select_mode="ALL", lock_active=False)
    mh_common.prepare_for_unreal(rig, [one])
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    one.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"ARMATURE", "MESH"}, apply_scale_options="FBX_SCALE_NONE",
                             add_leaf_bones=False, bake_anim=False, mesh_smooth_type="FACE", use_armature_deform_only=True, path_mode="STRIP",
                             embed_textures=False, axis_forward="-Y", axis_up="Z")
    return want, sum(len(p.vertices) - 2 for p in one.data.polygons), [list(c) for c in one.bound_box]


def read_back(path, want):
    """The written file's rest bones against the body's (with the suit's arms), and its points' weights."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    rig = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    mesh = next(o for o in bpy.data.objects if o.type == "MESH")
    got = binds(rig)
    far = max((got[b][1] - want[b][1]).length for b in got)
    turn = max(got[b][0].rotation_difference(want[b][0]).angle for b in got)
    turn = min(turn, abs(2 * np.pi - turn))
    w = np.array([sum(g.weight for g in v.groups) for v in mesh.data.vertices])
    dims = [round(d, 3) for d in mesh.dimensions]
    ok = far < .0005 and turn < .002 and w.min() > .98 and w.max() < 1.02 and .05 < max(dims) < 3
    print("RIG", os.path.basename(path), "bones", len(got), "off", round(far * 1000, 3), "mm", round(float(turn), 5), "rad; weights", round(float(w.min()), 3), round(float(w.max()), 3),
          "size", dims, "morphs", [k.name for k in mesh.data.shape_keys.key_blocks][1:] if mesh.data.shape_keys else [], "OK" if ok else "WRONG", flush=True)
    if not ok:
        raise SystemExit(1)


def main():
    out, body, npz, to, *suits = sys.argv[sys.argv.index("--") + 1:]
    dress.J.update(body=body, npz=npz, out=out)
    for suit in suits:
        worn = json.load(open(os.path.join(out, suit + "_torso", "parts.json")))["worn"]
        dress.LONG[0] = worn["long"]
        for piece in sorted(d for d in os.listdir(out) if re.match(suit + r"_(helmet\w*|torso|limbs|cloth)$", d)):
            name = model_name(out, piece)
            tris = []
            for i, lod in enumerate(LODS):
                path = os.path.join(to, name, name + (f"_LOD{i}" if i else "") + ".fbx")
                want, n, _ = build(piece, suit, lod, path)
                read_back(path, want)
                tris.append(n)
            json.dump({"piece": piece, "suit": suit, "worn": worn, "triangles": tris}, open(os.path.join(to, name, "suit.json"), "w"), indent=1)
            print("MODEL", name, tris, flush=True)


if __name__ == "__main__":
    main()
