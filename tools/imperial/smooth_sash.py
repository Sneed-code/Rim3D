"""Soft shading on the thin sashes of finished suits: their folds were shaded as hard edges, triangle by triangle, and showed as blocks and teeth.

python3 smooth_sash.py <pieces folder> <old suits folder> <new suits folder> <model name> [...]          e.g. ConcordGuard_Torso
Only the shading direction of the crimson cloth on belt and harness changes: each point takes the mean of what faces the same way within
`REACH`. Shapes stay. All copies are done, and the skinned suits by the same texture places; every suit is read back and its bones, weights
and corners compared (suit_emblem.facts). Run after clean_cloth.py. parts.json gets "smooth_sash": 1.
"""
import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE]
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from scipy.spatial import cKDTree  # noqa: E402

import clean_cloth  # noqa: E402
from mathutils import Vector  # noqa: E402
from new_emblem import Glb  # noqa: E402
from suit_emblem import facts, load  # noqa: E402

REACH = .016                                                                            # metres
PARTS = ("Belt", "Harness")


def cloth_map(glb):
    """Which places of the paint sheet are sash."""
    a = clean_cloth.picture(glb, "_BaseColor")[1].astype(int)
    isle = clean_cloth.islands(glb, a.shape[0], PARTS)
    red = (a[..., 0] > 2.5 * a[..., 1]) & (a[..., 0] > 25)
    share = np.bincount(isle.ravel(), red.ravel()) / np.maximum(np.bincount(isle.ravel()), 1)
    return ((share > .6) & (np.arange(len(share)) > 0))[isle]


def on(cloth, uv):
    n = cloth.shape[0]
    p = np.clip((uv * n).astype(int), 0, n - 1)
    return cloth[p[:, 1], p[:, 0]]


def softer(P, N, reach):
    """The same directions, evened out among neighbours that face the same way (so the inside does not mix with the outside)."""
    _, one = np.unique(np.round(np.c_[P / reach * 1000, N * 50]).astype(np.int64), axis=0, return_index=True)            # copies of a corner count once
    p, d = P[one], N[one]
    pairs = cKDTree(P).sparse_distance_matrix(cKDTree(p), reach, output_type="coo_matrix")
    w = np.exp(-2 * (pairs.data / reach) ** 2) * np.maximum((N[pairs.row] * d[pairs.col]).sum(1) - .1, 0)
    out = np.stack([np.bincount(pairs.row, w * d[pairs.col, k], len(P)) for k in range(3)], 1) + N * 1e-3
    return out / np.linalg.norm(out, axis=1, keepdims=True)


def piece(glb, cloth):
    g = Glb(glb)
    for name, p, _ in g.placed():
        if name not in PARTS:
            continue
        at = p["attributes"]
        P, N, T = (g.get(at[k]).astype(float) for k in ("POSITION", "NORMAL", "TEXCOORD_0"))
        s = on(cloth, T)
        if s.any():
            N[s] = softer(P[s], N[s], REACH)
            g.put(at["NORMAL"], N)
    g.save(glb)


def suit(src, dst, cloth):
    rig, o = load(src)
    was, me = facts(rig, o), o.data
    size = (was["P"].max(0) - was["P"].min(0)).max()
    s = on(cloth, np.c_[was["uv"][:, 0], 1 - was["uv"][:, 1]])
    want = was["N"].copy()
    want[s] = softer(was["P"][was["vi"]][s], want[s], REACH * (1 if size < 10 else 100))
    N = want @ np.array(o.matrix_world)[:3, :3]
    N /= np.linalg.norm(N, axis=1, keepdims=True)
    me.normals_split_custom_set([Vector(v) for v in N])
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    o.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.fbx(filepath=dst, use_selection=True, object_types={"ARMATURE", "MESH"}, apply_scale_options="FBX_SCALE_NONE",
                             add_leaf_bones=False, bake_anim=False, mesh_smooth_type="FACE", use_armature_deform_only=True, path_mode="STRIP",
                             embed_textures=False, axis_forward="-Y", axis_up="Z")
    now = facts(*load(dst))
    bone = max(np.abs(now["bones"][b] - m).max() for b, m in was["bones"].items())
    a = np.c_[was["P"][was["vi"]] / size, was["uv"], want * .01]
    d, i = cKDTree(np.c_[now["P"][now["vi"]] / size, now["uv"], now["N"] * .01]).query(a)
    w = np.abs(now["W"][now["vi"][i]][:, [now["names"].index(q) for q in was["names"]]] - was["W"][was["vi"]]).max()
    good = set(now["bones"]) == set(was["bones"]) and bone < 2e-4 * size and np.quantile(d, .999) < 4e-4 and d.max() < 5e-3 and w < .02 \
        and len(now["tri"]) == len(was["tri"]) and set(now["keys"]) == set(was["keys"])
    print("SUIT", os.path.basename(dst), "sash corners", int(s.sum()), "off", round(float(d.max()), 6), "weights off", round(float(w), 4), "OK" if good else "WRONG", flush=True)
    if not good:
        raise SystemExit(1)


def main():
    pieces, so, sn, *names = sys.argv[1:]
    for name in names:
        info = json.load(open(f"{so}/{name}/suit.json"))
        f = f"{pieces}/{info['piece']}"
        note = json.load(open(f + "/parts.json"))
        if note.get("smooth_sash"):
            continue
        cloth = cloth_map(f"{f}/{name}.glb")
        for i in range(4):
            piece(f"{f}/{name}{f'_LOD{i}' if i else ''}.glb", cloth)
        for lod in ("", "_LOD1", "_LOD2"):
            suit(f"{so}/{name}/{name}{lod}.fbx", f"{sn}/{name}/{name}{lod}.fbx", cloth)
        shutil.copyfile(f"{so}/{name}/suit.json", f"{sn}/{name}/suit.json")
        note["smooth_sash"] = 1
        json.dump(note, open(f + "/parts.json", "w"), indent=1)


if __name__ == "__main__":
    main()
