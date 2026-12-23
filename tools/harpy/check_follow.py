"""Checks that a harpy is still the pawn (docs/design/harpies.md): changes the pawn's own sliders and measures whether the
harpy's parts went along, exactly as the art step and the game do it (fit on every body, then blend the morphs).

    blender -b --python tools/harpy/check_follow.py -- <Creator body .fbx or .blend> <folder with HarpyLeg_Worn.glb> <limb_reference .blend/.fbx>

Fails (exit 1) if the leg leaves the skin at the scale line, or a wing's root comes out of the back.
"""
import json
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "makehuman")]
import mh_limbs  # noqa: E402
import wings  # noqa: E402
from mathutils import Vector  # noqa: E402

WING_ROOT = np.array([0.055, 0.075, 1.215])     # the game's own (HarpyArt.h HarpyWingRootCm), at the rest pose, on the woman
MIXES = [{}, {"Heavy": 1}, {"Thin": 1}, {"Muscular": 1}, {"Soft": 1}, {"Older": 1}, {"BreastsLarge": 1}, {"BreastsSmall": 1},
         {"ShapeCalvesHi": 1}, {"ShapeCalvesLo": 1}, {"ShapeThighsHi": 1}, {"ShapeShouldersHi": 1}, {"ShapeChestHi": 1}, {"EthAfrican": 1}, {"EthAsian": 1},
         {"MetaHumanBody": 1}, {"Heavy": 0.7, "BreastsLarge": 1, "Older": 0.6, "ShapeCalvesHi": 1}, {"Thin": 0.8, "Muscular": 0.5, "ShapeCalvesLo": 0.6}]


def load(path):
    if path.endswith(".blend"):
        bpy.ops.wm.open_mainfile(filepath=path)
    else:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=path)
    body = max((o for o in bpy.data.objects if o.type == "MESH" and "body" in o.name.lower()), key=lambda o: len(o.data.vertices))
    return body, next(o for o in bpy.data.objects if o.type == "ARMATURE")


def keys_of(body):
    n = len(body.data.vertices) * 3
    out = {}
    for k in body.data.shape_keys.key_blocks:
        co = np.empty(n, "f4")
        k.data.foreach_get("co", co)
        out[k.name] = co.reshape(-1, 3).astype(float)
    return out


def main(body_path, folder, ref_path):
    # The reference body artificial limbs are made on, as the glb mh_limbs reads.
    ref, _ = load(ref_path)
    ref.shape_key_clear()
    for m in list(ref.modifiers):
        ref.modifiers.remove(m)
    ref.data.transform(ref.matrix_world)
    ref.parent = None
    ref.matrix_world.identity()
    ref.name = "Ref_body"
    bpy.ops.object.select_all(action="DESELECT")
    ref.select_set(True)
    ref_glb = os.path.join(bpy.app.tempdir, "ref.glb")
    bpy.ops.export_scene.gltf(filepath=ref_glb, use_selection=True, export_format="GLB", export_animations=False, export_skins=False, export_materials="NONE")
    body, rig = load(body_path)
    keys = keys_of(body)
    base = keys["Basis"]
    body.shape_key_clear()
    ref_json = os.path.join(HERE, "..", "makehuman", "limb_reference.json")
    spec = [{"name": "Limb_HarpyLeg", "glb": os.path.join(folder, "HarpyLeg_Worn.glb"), "slot": "leg"}]
    quiet = lambda *a: None

    def fit(points):
        body.data.vertices.foreach_set("co", points.astype("f4").ravel())
        body.data.update()
        bpy.context.view_layer.update()
        objs = mh_limbs.fit_limbs(rig, body, spec, ref_json, ref_glb, weights=False, log=quiet)
        out = [mh_limbs._world_points(o) for o in objs]
        own = {k: v for o in objs for k, v in mh_limbs._OWN_KEYS[o.name].items()}
        for o in objs:
            bpy.data.objects.remove(o)
        return out, own

    first, own = fit(base)
    # The wings sit on the back's own skin: they move by what each slider does to the skin round their root (the game
    # reads the same from the body's morphs, HarpyArt commandlet).
    world = np.array(body.matrix_world)
    placed = base @ world[:3, :3].T + world[:3, 3]
    seat = np.argsort(np.linalg.norm(placed - WING_ROOT, axis=1))[:24]
    # One fit per slider, as the art step makes the leg's morphs.
    used = sorted({k for mix in MIXES for k in mix if k in keys})
    moved = {k: [a - b for a, b in zip(fit(keys[k])[0], first)] for k in used}
    bones = mh_limbs._rest_bones(rig)
    ankle, knee = bones["calf_l"][1][2], bones["calf_l"][0][2]
    bad, rows = 0, []
    for mix in MIXES:
        if any(k not in keys for k in mix):
            continue
        skin = base + sum((keys[k] - base) * v for k, v in mix.items())
        legs = [f + sum(moved[k][i] * v for k, v in mix.items()) for i, f in enumerate(first)]
        body.data.vertices.foreach_set("co", skin.astype("f4").ravel())
        body.data.update()
        tree = mh_limbs._bvh(mh_limbs._world_points(body), mh_limbs._triangles(body))
        # Round the shin at the usual scale line: the tendons' distance off the skin, against the plain body's.
        z = ankle + 0.62 * (knee - ankle)
        off = []
        for f, leg in zip(first, legs):
            band = np.abs(f[:, 2] - z) < 0.02
            off.append(mh_limbs._signed_offsets(tree, leg[band])[2])
        off = np.concatenate(off) * 1000
        # The wing's root: how deep its first ring sits in the back.
        arm = wings.arm_mesh()
        ring = wings.skin(arm["p"], arm["idx"], arm["w"], wings.bones("spread"), wings.bones("folded"))[:14] + WING_ROOT
        ring = ring + ((skin - base)[seat] @ world[:3, :3].T).mean(0)
        deep = -np.median(mh_limbs._signed_offsets(tree, ring)[2]) * 1000
        rows.append((mix, np.percentile(off, 5), np.median(off), np.percentile(off, 95), deep))
    plain = rows[0]
    for mix, lo, mid, hi, deep in rows:
        ok = abs(mid - plain[2]) < 2.0 and hi < plain[3] + 3.0
        ok_wing = abs(deep - plain[4]) < 8
        bad += not (ok and ok_wing)
        print("FOLLOW", "ok  " if ok and ok_wing else "BAD ", f"leg off the skin {lo:5.1f} {mid:5.1f} {hi:5.1f} mm, wing root {deep:6.1f} mm into the back", json.dumps(mix))
    print("FOLLOW own sliders:", {k: round(float(np.linalg.norm(v, axis=1).max()) * 100, 1) for k, v in own.items()}, "cm")
    print("FOLLOW", "all bodies follow" if not bad else f"{bad} bodies do not follow")
    sys.stdout.flush()
    os._exit(1 if bad else 0)


if __name__ == "__main__":
    main(*sys.argv[sys.argv.index("--") + 1:][:3])
