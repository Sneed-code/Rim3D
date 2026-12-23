"""Makes the harpy's game-ready wings (docs/design/harpies.md): run in Blender, in the cloud.

    blender -b --python tools/harpy/build_wings.py -- <out folder>

Writes HarpyWings.fbx (both wings on one skeleton, spread, with their sliders as morphs), HarpyWings_LOD1..3.fbx, and
HarpyWings_Fold.fbx: one clip that is the whole range of the wings, spread at 0 s, folded at 1 s, pulled in tight at 2 s. The game
never plays it: it sets the time, so any fold in between is a number.
"""
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import wings as W  # noqa: E402

LODS = (1.0, 0.5, 0.2, 0.06)
FPS = 30
SLIDERS = {"HarpyFeathersLong": {"featherLength": 1.25}, "HarpyFeathersShort": {"featherLength": 0.72}, "HarpyFeathersFull": {"fullness": 1.30},
           "HarpyFeathersSlim": {"fullness": 0.72}}
SIDES = (("l", 1), ("r", -1))
APART = 0.055           # each wing's root from the middle of the back, metres (the game puts the middle on the skin)
FLIP = np.diag([-1.0, 1.0, 1.0])


def frames(pose):
    """Every bone's 4x4 in centimetres, both sides: {name: matrix}."""
    out = {"wings": np.eye(4)}
    heads, turns = W.bones(pose)
    for s, k in SIDES:
        for i, n in enumerate(W.BONES):
            m = np.eye(4)
            # Mirrored: the bone's sideways axis turns over too, so it stays a turn and not a reflection.
            m[:3, :3] = turns[i] if k > 0 else FLIP @ turns[i] @ FLIP
            m[:3, 3] = (heads[i] + (APART, 0, 0)) * (k, 1, 1) * 100
            out[f"{n}_{s}"] = m
    return out


def parent_of(name):
    if name == "wings":
        return None
    p = W.PARENT[W.BONES.index(name[:-2])]
    return "wings" if p < 0 else W.BONES[p] + name[-2:]


def skeleton():
    a = bpy.data.armatures.new("HarpyWings")
    rig = bpy.data.objects.new("HarpyWings", a)
    bpy.context.scene.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="EDIT")
    for n, m in frames("spread").items():
        b = a.edit_bones.new(n)
        b.head = m[:3, 3]
        b.tail = m[:3, 3] + m[:3, 1] * 8
        b.align_roll(m[:3, 2])
        if parent_of(n):
            b.parent = a.edit_bones[parent_of(n)]
    bpy.ops.object.mode_set(mode="OBJECT")
    return rig


def material(name):
    return bpy.data.materials.get(name) or bpy.data.materials.new(name)


def mesh(rig, detail, sliders):
    """Both wings, feathers and arms, as one mesh on the skeleton."""
    parts = [(W.wing({"detail": detail}), 0), (W.arm_mesh(None, 14 if detail > 0.4 else 7), 1)]
    P, Q, UV, C, MAT, IDX, WGT, side_of = [], [], [], [], [], [], [], []
    n = 0
    for s, (_, k) in enumerate(SIDES):
        for d, slot in parts:
            m = len(d["p"])
            P.append((d["p"] + (APART, 0, 0)) * (k, 1, 1) * 100)
            Q.append(d["quads"][:, ::k] + n)
            UV.append(d.get("uv", np.zeros((m, 2))))
            col = np.stack([d.get("rand", np.full(m, 0.5)), np.clip(d.get("down", np.zeros(m)), 0, 1), d.get("kind", np.zeros(m)), np.ones(m)], 1)
            C.append(col)
            MAT.append(np.full(len(d["quads"]), slot))
            IDX.append(d["idx"])
            WGT.append(d["w"])
            side_of.append(np.full(m, s))
            n += m
    P, Q, UV, C, side_of = (np.concatenate(x) for x in (P, Q, UV, C, side_of))
    me = bpy.data.meshes.new("HarpyWings")
    me.from_pydata(P.tolist(), [], Q.tolist())
    me.polygons.foreach_set("use_smooth", np.ones(len(Q), bool))
    me.materials.append(material("HarpyFeather"))
    me.materials.append(material("HarpyArm"))
    me.polygons.foreach_set("material_index", np.concatenate(MAT))
    me.uv_layers.new(name="UVMap").data.foreach_set("uv", UV[Q.ravel()].astype("f4").ravel())
    me.color_attributes.new("Feather", "BYTE_COLOR", "CORNER").data.foreach_set("color_srgb", C[Q.ravel()].astype("f4").ravel())
    o = bpy.data.objects.new("HarpyWingsMesh", me)
    bpy.context.scene.collection.objects.link(o)
    o.parent = rig
    o.modifiers.new("Armature", "ARMATURE").object = rig
    total = {}
    at = 0
    for idx, w in zip(IDX, WGT):
        for c in range(idx.shape[1]):
            for b in np.unique(idx[:, c]):
                pick = (idx[:, c] == b) & (w[:, c] > 0)
                name = W.BONES[b] + "_" + SIDES[side_of[at]][0]
                np.add.at(total.setdefault(name, np.zeros(n)), at + np.nonzero(pick)[0], w[pick, c])
        at += len(idx)
    for name, w in total.items():
        g = o.vertex_groups.new(name=name)
        q = np.round(w * 128).astype(int)
        for level in np.unique(q[q > 0]):
            g.add(np.nonzero(q == level)[0].tolist(), level / 128, "REPLACE")
    if sliders:
        o.shape_key_add(name="Basis", from_mix=False)
        for name, change in SLIDERS.items():
            moved = P.copy()
            at = 0
            for _, k in SIDES:
                a = W.wing({"detail": detail, **change})["p"]
                assert len(a) == len(parts[0][0]["p"]), name
                moved[at:at + len(a)] = (a + (APART, 0, 0)) * (k, 1, 1) * 100
                at += len(a) + len(parts[1][0]["p"])
            o.shape_key_add(name=name, from_mix=False).data.foreach_set("co", moved.astype("f4").ravel())
    return o


def fold(rig):
    """Keys every bone from spread to folded to tight."""
    scene = bpy.context.scene
    scene.render.fps, scene.frame_start, scene.frame_end = FPS, 0, 2 * FPS
    rest = {b.name: np.array(b.matrix_local) for b in rig.data.bones}
    for f in range(0, 2 * FPS + 1, 2):
        t = f / FPS
        now = frames(W.between("spread", "folded", t) if t <= 1 else W.between("folded", "tight", t - 1))
        for n in rest:
            p = parent_of(n)
            r = rest[n] if p is None else np.linalg.inv(rest[p]) @ rest[n]
            q = now[n] if p is None else np.linalg.inv(now[p]) @ now[n]
            b = rig.pose.bones[n]
            b.rotation_mode = "QUATERNION"
            basis = Matrix((np.linalg.inv(r) @ q).tolist())
            b.location, b.rotation_quaternion = basis.to_translation(), basis.to_quaternion()
            b.keyframe_insert("location", frame=f)
            b.keyframe_insert("rotation_quaternion", frame=f)


def export(path, objs, anim=False):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    # As the garments (tools/makehuman/mh_common.py export_garments): centimetres already, Unreal's own axes.
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"ARMATURE", "MESH"}, apply_scale_options="FBX_SCALE_NONE",
                             add_leaf_bones=False, bake_anim=anim, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
                             bake_anim_simplify_factor=0.0, mesh_smooth_type="FACE", path_mode="STRIP", colors_type="LINEAR", axis_forward="-Y", axis_up="Z")


def main(out):
    os.makedirs(out, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = "METRIC"
    bpy.context.scene.unit_settings.scale_length = 0.01
    rig = skeleton()
    for i, detail in enumerate(LODS):
        o = mesh(rig, detail, i < 2)
        export(os.path.join(out, "HarpyWings.fbx" if i == 0 else f"HarpyWings_LOD{i}.fbx"), [rig, o])
        print("wings LOD", i, len(o.data.vertices), "points", 2 * len(o.data.polygons), "triangles")
        bpy.data.objects.remove(o)
    fold(rig)
    export(os.path.join(out, "HarpyWings_Fold.fbx"), [rig], anim=True)
    # The skeleton must move the feathers exactly as wings.py does: measured on the clip just made.
    scene, wing = bpy.context.scene, W.wing({"detail": 0.2})
    worst = 0.0
    for t, pose in ((0, "spread"), (FPS, "folded"), (2 * FPS, "tight")):
        scene.frame_set(t)
        want = W.skin(wing["p"], wing["idx"], wing["w"], W.bones("spread"), W.bones(pose))
        for s, k in SIDES:
            got = np.zeros_like(want)
            p = np.c_[(wing["p"] + (APART, 0, 0)) * (k, 1, 1) * 100, np.ones(len(want))]
            for c in range(wing["idx"].shape[1]):
                m = np.array([np.array(rig.pose.bones[f"{b}_{s}"].matrix @ rig.data.bones[f"{b}_{s}"].matrix_local.inverted()) for b in W.BONES])
                got += wing["w"][:, c:c + 1] * np.einsum("nij,nj->ni", m[wing["idx"][:, c]], p)[:, :3]
            worst = max(worst, float(np.abs(got - (want + (APART, 0, 0)) * (k, 1, 1) * 100).max()))
    print("wings: the clip matches the design to", round(worst, 4), "cm")
    if worst > 0.05:
        sys.stdout.flush()
        os._exit(1)


if __name__ == "__main__":
    main(sys.argv[sys.argv.index("--") + 1])
