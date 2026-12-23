"""Carries the ornate emblem from finished pieces (new_emblem.py) into the skinned suit models the game wears, without the body or a new rig.

python3 suit_emblem.py <old pieces folder> <new pieces folder> <old suits folder> <new suits folder> <model name> [...]

A suit model is its piece's lighter copy, dressed on the skeleton, so both have the same texture places. That finds the stand-in's triangles, and
shows how each part was moved. The emblem goes the same way, with its neighbours' bones and women's shape. Every model is read back: the bones, the
weights, the sizes and all that was there before must be the same.
"""
import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE]
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Vector  # noqa: E402
from scipy.spatial import cKDTree  # noqa: E402
from new_emblem import Glb  # noqa: E402

UP = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0.0]])                                      # the .glb's y up to z up


def parts(path):
    g = Glb(path)
    out = {}
    for n, p, m in g.placed():
        A = {k: g.get(i).astype(float) for k, i in p["attributes"].items()}
        P = (A["POSITION"] @ m[:3, :3].T + m[:3, 3]) @ UP.T
        uv = A["TEXCOORD_0"].copy()
        uv[:, 1] = 1 - uv[:, 1]
        out[n] = (P, uv, A["NORMAL"] @ m[:3, :3].T @ UP.T, g.get(p["indices"]).reshape(-1, 3).astype(int))
    return out


def load(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    rig = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    me = next(o for o in bpy.data.objects if o.type == "MESH")
    return rig, me


def facts(rig, o):
    """What must not change: bones, sizes, and every corner (texture place, point, normal, weights)."""
    me = o.data
    w = np.array(o.matrix_world)
    P = np.empty(len(me.vertices) * 3)
    me.vertices.foreach_get("co", P)
    P = P.reshape(-1, 3) @ w[:3, :3].T + w[:3, 3]
    uv = np.empty(len(me.loops) * 2)
    me.uv_layers[0].data.foreach_get("uv", uv)
    vi = np.empty(len(me.loops), int)
    me.loops.foreach_get("vertex_index", vi)
    N = np.empty(len(me.loops) * 3)
    me.corner_normals.foreach_get("vector", N)
    N = N.reshape(-1, 3) @ w[:3, :3].T
    N /= np.linalg.norm(N, axis=1, keepdims=True) + 1e-12
    names = [g.name for g in o.vertex_groups]
    W = np.zeros((len(P), len(names)))
    for v in me.vertices:
        for g in v.groups:
            W[v.index, g.group] = g.weight
    keys = {}
    if me.shape_keys:
        base = np.empty(len(P) * 3)
        me.shape_keys.key_blocks[0].data.foreach_get("co", base)
        for k in me.shape_keys.key_blocks[1:]:
            q = np.empty(len(P) * 3)
            k.data.foreach_get("co", q)
            keys[k.name] = (q - base).reshape(-1, 3) @ w[:3, :3].T
    bones = {b.name: np.array(rig.matrix_world @ b.matrix_local) for b in rig.data.bones}
    tri = np.array([p.vertices[:] for p in me.polygons])
    at = np.array([p.loop_start for p in me.polygons])
    return dict(P=P, uv=uv.reshape(-1, 2), vi=vi, N=N, names=names, W=W, keys=keys, bones=bones, tri=tri, at=at)


def rows(P, uv):
    return [x.tobytes() for x in np.round(np.c_[P * 1e5, uv * 1e6]).astype(np.int64)]


def one(piece_old, piece_new, src, dst):
    old, new = parts(piece_old), parts(piece_new)
    rig, o = load(src)
    was = facts(rig, o)
    corners = was["uv"][was["at"][:, None] + np.arange(3)]
    size = was["P"].max(0) - was["P"].min(0)
    gone = np.zeros(len(was["tri"]), bool)
    add = []
    want = 0
    for n in old:
        P0, U0, _, F0 = old[n]
        P1, U1, N1, F1 = new[n]
        a, b = set(rows(P0, U0)), rows(P1, U1)
        more = np.array([x not in a for x in b])
        if not more.any():
            continue
        lost = np.array([x not in set_b for x in rows(P0, U0)] if (set_b := set(b)) else [])
        cut = lost[F0].all(1)
        want += int(cut.sum())
        # this part's corners in the suit, by texture place
        t = cKDTree(was["uv"])
        d, l = t.query(U0)
        ok = d < 3e-5
        assert ok.mean() > .98, (n, ok.mean())
        P2 = was["P"][was["vi"][l]]
        out = cKDTree(U0[lost])
        k = out.query(corners.reshape(-1, 2))[0].reshape(-1, 3) < 3e-5
        gone |= k.all(1)
        fm = np.flatnonzero(more[F1].all(1))
        X, idx = P1[more], np.full(len(P1), -1)
        idx[more] = np.arange(more.sum())
        T = idx[F1[fm]]
        # each emblem by itself: how did the place it stands on move?
        from scipy.sparse import coo_matrix
        from scipy.sparse.csgraph import connected_components
        e = np.concatenate([T[:, :2], T[:, 1:]])
        c = connected_components(coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), (len(X), len(X))), directed=False)[1]
        # loose bits of one emblem belong together: group by nearness
        mids = np.array([X[c == i].mean(0) for i in range(c.max() + 1)])
        far = cKDTree(mids)
        group = connected_components(coo_matrix(far.sparse_distance_matrix(far, .12).tocsr() + coo_matrix(np.eye(len(mids)))), directed=False)[1][c]
        Y, NN, WW = np.empty_like(X), np.empty_like(X), np.empty((len(X), was["W"].shape[1]))
        KK = {q: np.empty_like(X) for q in was["keys"]}
        for g in range(group.max() + 1):
            s = group == g
            mid = X[s].mean(0)
            r = np.linalg.norm(X[s] - mid, axis=1).max()
            near = ok & (np.linalg.norm(P0 - mid, axis=1) < max(1.6 * r, .04))
            A, B = P0[near], P2[near]
            ca, cb = A.mean(0), B.mean(0)
            u, z, vt = np.linalg.svd((A - ca).T @ (B - cb))
            D = np.diag([1, 1, np.sign(np.linalg.det(vt.T @ u.T))])
            R = vt.T @ D @ u.T
            k = (z * np.diag(D)).sum() / ((A - ca) ** 2).sum()
            miss = np.linalg.norm((A - ca) @ R.T * k + cb - B, axis=1)
            Y[s] = (X[s] - ca) @ R.T * k + cb
            NN[s] = N1[more][s] @ R.T
            print(f"   {n}: {near.sum()} points, size x{k:.4f}, off by {np.median(miss) * 1000:.2f} mm, at most {miss.max() * 1000:.2f}", flush=True)
            if np.median(miss) > .002:
                raise SystemExit(f"{src} {n}: the place does not fit")
            stay = near & ~lost
            stay = stay if stay.sum() > 8 else near
            q, j = cKDTree(P0[stay]).query(X[s], k=4)
            w = 1 / (q + .002)
            w /= w.sum(1, keepdims=True)
            v = was["vi"][l][stay][j]
            WW[s] = (was["W"][v] * w[..., None]).sum(1)
            for name, dk in was["keys"].items():
                KK[name][s] = (dk[v] * w[..., None]).sum(1)
        add.append((Y, T, U1[more], NN, WW, KK))
    if abs(gone.sum() - want) > max(2, .02 * want):
        raise SystemExit(f"{src}: {gone.sum()} triangles of the stand-in found, {want} expected")
    # out with the stand-in, in with the emblem
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.faces[i] for i in np.flatnonzero(gone)], context="FACES")
    bm.to_mesh(o.data)
    bm.free()
    inv = np.array(o.matrix_world.inverted())
    objs = [o]
    for Y, T, U, NN, WW, KK in add:
        me = bpy.data.meshes.new("e")
        L = Y @ inv[:3, :3].T + inv[:3, 3]
        me.from_pydata(L.tolist(), [], T.tolist())
        me.uv_layers.new(name=o.data.uv_layers[0].name)
        me.uv_layers[0].data.foreach_set("uv", U[T].ravel())
        me.materials.append(o.data.materials[0])
        me.polygons.foreach_set("use_smooth", [True] * len(T))
        q = NN @ inv[:3, :3].T
        q /= np.linalg.norm(q, axis=1, keepdims=True)
        me.normals_split_custom_set([Vector(v) for v in q[T].reshape(-1, 3)])
        e = bpy.data.objects.new("e", me)
        bpy.context.scene.collection.objects.link(e)
        e.matrix_world = o.matrix_world.copy()
        for j, name in enumerate(was["names"]):
            i = np.flatnonzero(WW[:, j] > 1e-3)
            if len(i):
                g = e.vertex_groups.new(name=name)
                for v in i.tolist():
                    g.add([v], float(WW[v, j]), "REPLACE")
        if KK:
            e.shape_key_add(name="Basis")
            for name, dk in KK.items():
                e.shape_key_add(name=name).data.foreach_set("co", (L + dk @ inv[:3, :3].T).ravel())
        objs.append(e)
    bpy.ops.object.select_all(action="DESELECT")
    for q in objs:
        q.select_set(True)
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.join()
    bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
    bpy.ops.object.vertex_group_normalize_all(group_select_mode="ALL", lock_active=False)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    o.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.fbx(filepath=dst, use_selection=True, object_types={"ARMATURE", "MESH"}, apply_scale_options="FBX_SCALE_NONE",
                             add_leaf_bones=False, bake_anim=False, mesh_smooth_type="FACE", use_armature_deform_only=True, path_mode="STRIP",
                             embed_textures=False, axis_forward="-Y", axis_up="Z")
    # read back
    rig, o = load(dst)
    now = facts(rig, o)
    assert set(now["bones"]) == set(was["bones"]), "bones"
    bone = max(np.abs(now["bones"][b] - m).max() for b, m in was["bones"].items())
    t = cKDTree(np.c_[was["P"][was["vi"]] / size.max(), was["uv"], was["N"] * .01])
    kept = np.isin(np.arange(len(was["uv"])), (was["at"][~gone][:, None] + np.arange(3)).ravel())
    q = np.c_[now["P"][now["vi"]] / size.max(), now["uv"], now["N"] * .01]
    back = cKDTree(q).query(t.data[kept])[0]
    ws = now["W"].sum(1)
    n_add = sum(len(a[1]) for a in add)
    grown = np.abs((now["P"].max(0) - now["P"].min(0)) - size).max() / size.max()
    good = bone < 2e-4 * max(1, np.abs(was["P"]).max()) and np.quantile(back, .999) < 4e-4 and back.max() < 5e-3 and ws.min() > .98 and ws.max() < 1.02 and grown < .03 \
        and len(now["tri"]) == len(was["tri"]) - gone.sum() + n_add and set(now["keys"]) == set(was["keys"])
    print("SUIT", os.path.basename(dst), "bones off", round(float(bone), 6), "corners off", round(float(np.quantile(back, .999)), 6), round(float(back.max()), 6), "weights", round(float(ws.min()), 3), round(float(ws.max()), 3),
          "triangles", len(was["tri"]), "-", int(gone.sum()), "+", n_add, "morphs", list(now["keys"]), "OK" if good else "WRONG", flush=True)
    if not good:
        raise SystemExit(1)
    return len(now["tri"])


def main():
    po, pn, so, sn, *names = sys.argv[1:]
    for name in names:
        info = json.load(open(f"{so}/{name}/suit.json"))
        piece = info["piece"]
        if not os.path.isdir(f"{pn}/{piece}"):
            print("NONE", name)
            continue
        for i in range(3):
            lod = f"_LOD{i}" if i else ""
            info["triangles"][i] = one(f"{po}/{piece}/{name}_LOD{i + 1}.glb", f"{pn}/{piece}/{name}_LOD{i + 1}.glb", f"{so}/{name}/{name}{lod}.fbx", f"{sn}/{name}/{name}{lod}.fbx")
        for f in os.listdir(f"{so}/{name}"):
            if not os.path.exists(f"{sn}/{name}/{f}"):
                shutil.copyfile(f"{so}/{name}/{f}", f"{sn}/{name}/{f}")
        json.dump(info, open(f"{sn}/{name}/suit.json", "w"), indent=1)


if __name__ == "__main__":
    main()
