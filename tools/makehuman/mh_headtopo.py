"""A real MetaHuman head mesh on our body (docs/design/makehuman.md, "MetaHuman-layout head"; sneed 2026-12-16: "yea, just
try it", after PR 664 put a MetaHuman's head shape on our own coarse head and the eyelids, lips and nostrils stayed a
little blocky close up).

The METAHUMAN MESH tick box shows the SAME PERSON on MetaHuman's head mesh. This makes a second body mesh per creator
base whose head has the MetaHuman's 24,049 points (Ada's on women, Taro's on men: about a hundred round each eye against
our dozen) in the shape of our own head, welded to our body at the neck:

  1. prep (system Python, numpy only): the MetaHuman's neutral head, its eye and teeth centres and its own face shapes
     come out of the DNA file into game/Saved/MakeHuman/_mhhead/<name>.npz (never in Git: MetaHuman data stays on the PC).
         python tools/makehuman/mh_headtopo.py prep --dna Ada.dna --out game/Saved/MakeHuman/_mhhead/ada.npz
  2. swap (in the creator base's own Blender build, mh_export.py "mh_head_topology", after the base's FBX is written):
     the body mesh gets the MetaHuman head in place of its own above the middle of the neck and is written again as
     <base>MH.fbx beside it, everything else the same. How:
     - our head wears the MetaHumanHead morph (mh_headmesh.py: our head in the MetaHuman's shape), only to find which
       point belongs where: lips land on lips and lids on lids. The MetaHuman head is lined up on it by eyes and teeth,
       then settled onto it surface to surface (settle_on). The landmarks alone are not enough: the eye asset's middle is
       not the eye's (the head stood 7 mm in front of the person's eyes and hair; sneed 2026-12-25);
     - our body is cut round the middle of the neck, the MetaHuman's a little higher; the gap between the two cut
       edges is closed with a band of triangles whose corners are both meshes' own edge points, so the head and body
       are one welded mesh (no gap, no step). Just above its cut the MetaHuman's neck lies wholly on ours;
     - every MetaHuman point takes from its spot on our head: the place on the person's OWN head (morph off), the skin
       weights, the place in our skin texture (so the scanned skin, pigment, wrinkles, markings, blood and the 4K
       switch all keep working with no seam at the neck), and every creator morph: face sliders, face units,
       expressions, the face rig. Points with no spot on our skin (folds of the ears, inside of the mouth and nostrils,
       the lids' lining) follow the ones round them;
     - the eyes, lashes, brows, teeth, hair, hats, horns and tusks therefore sit on it as on our own head. The
       MetaHumanHead morph is carried too, but the game leaves it at 0.

The numpy core (swap_arrays) runs in plain Python too (tools/tests/test_mh_headtopo.py and the cloud pictures).
"""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
POSES = os.path.join(REPO, "assets", "face_mocap", "mh_arkit_pose.json")
LANDMARKS = ("eye_l", "eye_r", "teeth_up", "teeth_lo")

# Centimetres on the MetaHuman (its own space: y up, z forward), measured level across our body. The MetaHuman is cut
# at CUT, just above where its shoulders' tops end (about 131: its mesh goes down to the collarbones) and just under its
# jaw (134); our body CUT_GAP lower. Our neck stays as it is: the MetaHuman's lies wholly on it at its cut, fading out over
# NECK_BLEND above, so the two edges meet on one smooth neck.
CUT = 14.0        # below the eyes (on Ada, about 133 cm up)
CUT_GAP = 1.0
NECK_BLEND = 3.0
NECK_RADIUS = 8.0  # the neck's widest from its middle, for a neck 6 across at the cut (scaled to the MetaHuman's)
SMALL_PATCH = 400  # fewer MetaHuman points than this hanging together on our skin landed on a wrong part of it
TRUST_NEAR, TRUST_FAR = 0.15, 0.45  # a MetaHuman point this near our skin has its spot there; this far, it follows its neighbours


def log_default(*a):
    print("[mh_headtopo]", *a, flush=True)


# ----------------------------------------------------------------------------------------------------------------------
# prep: the MetaHuman's head out of its DNA file


def prep(dna_path, out, poses_path=POSES, log=log_default):
    sys.path.insert(0, HERE)
    import mh_dna
    dna = mh_dna.Dna(dna_path, meshes=["head_lod0", "teeth_lod0", "eyeLeft_lod0", "eyeRight_lod0"])
    zero = np.zeros(len(dna.raw_names))
    head = dna.meshes["head_lod0_mesh"]
    rest = dna.pose_mesh_fast("head_lod0_mesh", zero)
    teeth = dna.meshes["teeth_lod0_mesh"]["pos"]
    mid = np.median(teeth[:, 1])
    marks = np.array([dna.meshes["eyeLeft_lod0_mesh"]["pos"].mean(0), dna.meshes["eyeRight_lod0_mesh"]["pos"].mean(0),
                      teeth[teeth[:, 1] > mid].mean(0), teeth[teeth[:, 1] <= mid].mean(0)])
    eye_radius = np.mean([np.linalg.norm(dna.meshes[k]["pos"] - dna.meshes[k]["pos"].mean(0), axis=1).mean()
                          for k in ("eyeLeft_lod0_mesh", "eyeRight_lod0_mesh")])
    native_names, native_ids, native_deltas = [], [], []
    with open(poses_path, encoding="utf-8") as f:
        poses = json.load(f)["poses"]
    index = dna.raw_index()
    sys.path.insert(0, os.path.join(HERE, ".."))
    from face_mocap import ARKIT
    for curve in ARKIT:
        key = curve[0].upper() + curve[1:]
        if key not in poses:
            continue
        raw = np.zeros(len(dna.raw_names))
        for name, value in poses[key].items():
            if "CTRL_expressions." + name in index:
                raw[index["CTRL_expressions." + name]] = value
        d = dna.pose_mesh_fast("head_lod0_mesh", raw) - rest
        moved = np.where(np.linalg.norm(d, axis=1) > 2e-3)[0]   # 0.02 mm
        native_names.append("Face_MH_" + curve)
        native_ids.append(moved.astype(np.int32))
        native_deltas.append(d[moved].astype(np.float32))
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    np.savez_compressed(out, pos=rest.astype(np.float32), polys_start=head["polys_start"].astype(np.int32),
                        polys_index=head["polys_index"].astype(np.int32), landmarks=marks.astype(np.float32),
                        eye_radius=np.float32(eye_radius), native_names=np.array(native_names),
                        native_counts=np.array([len(i) for i in native_ids], np.int32),
                        native_ids=np.concatenate(native_ids) if native_ids else np.zeros(0, np.int32),
                        native_deltas=np.concatenate(native_deltas) if native_deltas else np.zeros((0, 3), np.float32))
    log(f"prep {os.path.basename(dna_path)}: {len(rest)} points, {len(head['polys_start'])} faces, "
        f"{len(native_names)} face shapes -> {out}")
    return out


def ensure(name, folder=None, log=log_default):
    """game/Saved/MakeHuman/_mhhead/<name>.npz, made from the MetaHuman's DNA file (Epic's public MetaHuman-DNA-Calibration
    repository; fetched into game/Saved/ScanSkin the first time, as scan_skin.py does) when missing or older than this
    script. name: "Ada", "Taro"."""
    folder = folder or os.path.join(REPO, "game", "Saved", "MakeHuman", "_mhhead")
    out = os.path.join(folder, name.lower() + ".npz")
    if os.path.exists(out) and os.path.getmtime(out) >= max(os.path.getmtime(__file__), os.path.getmtime(POSES)):
        return out
    dna = os.path.join(REPO, "game", "Saved", "ScanSkin", name + ".dna")
    if not os.path.exists(dna) or os.path.getsize(dna) < 1_000_000:
        import urllib.request
        os.makedirs(os.path.dirname(dna), exist_ok=True)
        url = f"https://raw.githubusercontent.com/EpicGames/MetaHuman-DNA-Calibration/main/data/dna_files/{name}.dna"
        log("fetching", url)
        urllib.request.urlretrieve(url, dna + ".part")
        os.replace(dna + ".part", dna)
    return prep(dna, out, log=log)


def load_head(path):
    z = np.load(path, allow_pickle=False)
    native = {}
    at = 0
    for name, count in zip(z["native_names"], z["native_counts"]):
        native[str(name)] = (z["native_ids"][at:at + count], z["native_deltas"][at:at + count])
        at += count
    return dict(pos=z["pos"].astype(np.float64), polys_start=z["polys_start"].astype(np.int64),
                polys_index=z["polys_index"].astype(np.int64), landmarks=z["landmarks"].astype(np.float64),
                eye_radius=float(z["eye_radius"]), native=native)


# ----------------------------------------------------------------------------------------------------------------------
# geometry helpers (numpy only; a k-d tree from scipy or Blender's mathutils)


def similarity(a, b):
    """Scale, rotation, translation taking points a onto b (Umeyama)."""
    ma, mb = a.mean(0), b.mean(0)
    A, B = a - ma, b - mb
    U, S, Vt = np.linalg.svd(B.T @ A)
    D = np.eye(3)
    D[2, 2] = np.sign(np.linalg.det(U @ Vt))
    R = U @ D @ Vt
    s = (S * np.diag(D)).sum() / (A ** 2).sum()
    return s, R, mb - s * R @ ma


def knn(points, queries, k):
    """Indices (len(queries), k) of the k nearest points to each query."""
    k = min(k, len(points))
    try:
        from scipy.spatial import cKDTree
        return cKDTree(points).query(queries, k=k)[1].reshape(len(queries), k)
    except ImportError:
        from mathutils.kdtree import KDTree
        tree = KDTree(len(points))
        for i, p in enumerate(points):
            tree.insert(p, i)
        tree.balance()
        return np.array([[i for _co, i, _d in tree.find_n(q, k)] for q in queries], dtype=np.int64).reshape(len(queries), k)


def closest_on_triangles(a, b, c, p):
    """Closest points to p on triangles abc (all (n,3)) and their barycentric weights (n,3) (Ericson's method)."""
    ab, ac, ap = b - a, c - a, p - a
    d1, d2 = np.einsum("ij,ij->i", ab, ap), np.einsum("ij,ij->i", ac, ap)
    bp = p - b
    d3, d4 = np.einsum("ij,ij->i", ab, bp), np.einsum("ij,ij->i", ac, bp)
    cp = p - c
    d5, d6 = np.einsum("ij,ij->i", ab, cp), np.einsum("ij,ij->i", ac, cp)
    va = d3 * d6 - d5 * d4
    vb = d5 * d2 - d1 * d6
    vc = d1 * d4 - d3 * d2
    n = len(p)
    bary = np.zeros((n, 3))
    done = np.zeros(n, bool)

    def put(mask, w):
        nonlocal done
        m = mask & ~done
        bary[m] = w[m] if w.ndim == 2 else w
        done |= m

    eps = 1e-30
    put((d1 <= 0) & (d2 <= 0), np.array([1.0, 0, 0]))
    put((d3 >= 0) & (d4 <= d3), np.array([0, 1.0, 0]))
    t = d1 / np.where(np.abs(d1 - d3) < eps, eps, d1 - d3)
    put((vc <= 0) & (d1 >= 0) & (d3 <= 0), np.stack([1 - t, t, 0 * t], 1))
    put((d6 >= 0) & (d5 <= d6), np.array([0, 0, 1.0]))
    t = d2 / np.where(np.abs(d2 - d6) < eps, eps, d2 - d6)
    put((vb <= 0) & (d2 >= 0) & (d6 <= 0), np.stack([1 - t, 0 * t, t], 1))
    den = (d4 - d3) + (d5 - d6)
    t = (d4 - d3) / np.where(np.abs(den) < eps, eps, den)
    put((va <= 0) & ((d4 - d3) >= 0) & ((d5 - d6) >= 0), np.stack([0 * t, 1 - t, t], 1))
    den = va + vb + vc
    den = np.where(np.abs(den) < eps, eps, den)
    v, w = vb / den, vc / den
    put(np.ones(n, bool), np.stack([1 - v - w, v, w], 1))
    q = a * bary[:, :1] + b * bary[:, 1:2] + c * bary[:, 2:3]
    return q, bary


def plane_bary(a, b, c, p):
    """Barycentric weights of p (n,3) in the planes of triangles abc, unclamped (p outside gives negative weights)."""
    v0, v1, v2 = b - a, c - a, p - a
    d00, d01, d11 = (v0 * v0).sum(1), (v0 * v1).sum(1), (v1 * v1).sum(1)
    d20, d21 = (v2 * v0).sum(1), (v2 * v1).sum(1)
    den = d00 * d11 - d01 * d01
    den = np.where(np.abs(den) < 1e-30, 1e-30, den)
    v = (d11 * d20 - d01 * d21) / den
    w = (d00 * d21 - d01 * d20) / den
    return np.stack([1 - v - w, v, w], 1)


def locate(tri_pos, points, normals=None, candidates=32, facing=0.2):
    """Where each point lands on a triangle soup tri_pos (T,3,3): (triangle index, barycentric, landing point). With
    normals, the nearest triangle facing within acos(facing) of the point's own normal among the `candidates` nearest
    by centre (the plain nearest when none faces its way): the underside of the upper lip lands on the upper lip."""
    centres = tri_pos.mean(1)
    near = knn(centres, points, candidates)
    n, k = near.shape
    flat = near.reshape(-1)
    rep = np.repeat(points, k, axis=0)
    q, bary = closest_on_triangles(tri_pos[flat, 0], tri_pos[flat, 1], tri_pos[flat, 2], rep)
    dist = np.linalg.norm(q - rep, axis=1).reshape(n, k)
    score = dist
    if normals is not None:
        fn = np.cross(tri_pos[flat, 1] - tri_pos[flat, 0], tri_pos[flat, 2] - tri_pos[flat, 0])
        fn /= np.linalg.norm(fn, axis=1, keepdims=True) + 1e-30
        agree = (fn * np.repeat(normals, k, axis=0)).sum(1).reshape(n, k) >= facing
        score = np.where(agree, dist, dist + 1e6)
    best = score.argmin(1)
    pick = np.arange(n) * k + best
    return near[np.arange(n), best], bary[pick], q[pick]


def vertex_normals(V, tris):
    fn = np.cross(V[tris[:, 1]] - V[tris[:, 0]], V[tris[:, 2]] - V[tris[:, 0]])
    vn = np.zeros_like(V)
    for k in range(3):
        np.add.at(vn, tris[:, k], fn)
    return vn / (np.linalg.norm(vn, axis=1, keepdims=True) + 1e-30)


def fan(polys_start, polys_total):
    """Triangles of polygons as (polygon, first corner offset, second, third) corner offsets into the loop arrays."""
    out_poly, out_c = [], []
    for k in range(1, int(polys_total.max()) - 1):
        sel = np.where(polys_total > k + 1)[0]
        out_poly.append(sel)
        out_c.append(np.stack([polys_start[sel], polys_start[sel] + k, polys_start[sel] + k + 1], 1))
    return np.concatenate(out_poly), np.concatenate(out_c)


def boundary_loop(face_start, face_total, face_verts, keep):
    """The longest closed loop of edges used by exactly one kept face, ordered (vertex indices)."""
    edges = {}
    for f in np.where(keep)[0]:
        vs = face_verts[face_start[f]:face_start[f] + face_total[f]]
        for i in range(len(vs)):
            a, b = int(vs[i]), int(vs[(i + 1) % len(vs)])
            key = (min(a, b), max(a, b))
            edges[key] = edges.get(key, 0) + 1
    nbr = {}
    for (a, b), n in edges.items():
        if n == 1:
            nbr.setdefault(a, []).append(b)
            nbr.setdefault(b, []).append(a)
    seen, loops = set(), []
    for start in nbr:
        if start in seen:
            continue
        loop, prev, cur = [start], None, start
        seen.add(start)
        while True:
            nxt = [v for v in nbr[cur] if v != prev and (v not in seen or (v == start and len(loop) > 2))]
            if not nxt or nxt[0] == start:
                break
            prev, cur = cur, nxt[0]
            loop.append(cur)
            seen.add(cur)
        loops.append(loop)
    return np.array(max(loops, key=len), dtype=np.int64), len(loops)


def head_region(face_start, face_total, face_verts, above, height):
    """The faces above a cut that hang together with the top of the head (sharing edges): not the shoulders' tops, which
    rise above a level cut beside the neck."""
    owner = {}
    adj = [[] for _ in range(len(face_start))]
    for f in np.where(above)[0]:
        vs = face_verts[face_start[f]:face_start[f] + face_total[f]]
        for i in range(len(vs)):
            a, b = int(vs[i]), int(vs[(i + 1) % len(vs)])
            key = (min(a, b), max(a, b))
            if key in owner:
                adj[f].append(owner[key])
                adj[owner[key]].append(f)
            else:
                owner[key] = f
    cand = np.where(above)[0]
    start = cand[np.argmax(height[cand])]
    seen = np.zeros(len(face_start), bool)
    seen[start] = True
    stack = [start]
    while stack:
        f = stack.pop()
        for g in adj[f]:
            if not seen[g]:
                seen[g] = True
                stack.append(g)
    return seen


def neck_loops(face_start, face_total, face_verts, X, height, low, high, axis_mid, up, radius):
    """Every closed edge loop round the neck between heights low and high (quads: across each point the edge opposite
    the one arrived by): [(vertices in order, set of edges)]. The mesh's edges by face come back too."""
    edge_faces, vert_edges = {}, {}
    for f in range(len(face_start)):
        vs = face_verts[face_start[f]:face_start[f] + face_total[f]]
        for i in range(len(vs)):
            a, b = int(vs[i]), int(vs[(i + 1) % len(vs)])
            key = (min(a, b), max(a, b))
            edge_faces.setdefault(key, []).append(f)
            vert_edges.setdefault(a, set()).add(key)
            vert_edges.setdefault(b, set()).add(key)
    radial = np.linalg.norm((X - axis_mid) - np.outer((X - axis_mid) @ up, up), axis=1)
    near = (height > low) & (height < high) & (radial < radius)
    e1 = np.cross(up, [1.0, 0.0, 0.0]) if abs(up[0]) < 0.9 else np.cross(up, [0.0, 1.0, 0.0])
    e1 /= np.linalg.norm(e1)
    e2 = np.cross(up, e1)
    loops, tried = [], set()
    for (a, b), fl in edge_faces.items():
        if not (near[a] and near[b]) or len(fl) != 2 or (a, b) in tried:
            continue
        loop, edges, prev, ok = [a, b], {(a, b)}, (a, b), False
        for _ in range(1000):
            cur = loop[-1]
            here = vert_edges.get(cur, set())
            if len(here) != 4:
                break
            used_faces = set(edge_faces[prev])
            nxt = [e for e in here if e != prev and not (set(edge_faces[e]) & used_faces)]
            if len(nxt) != 1:
                break
            e = nxt[0]
            v = e[0] if e[1] == cur else e[1]
            edges.add(e)
            if v == loop[0]:
                ok = True
                break
            if v in loop:
                break
            loop.append(v)
            prev = e
        tried |= edges
        L = np.array(loop)
        if not ok or len(L) < 12 or radial[L].max() > radius or not near[L].all():
            continue
        ang = np.arctan2((X[L] - axis_mid) @ e1, (X[L] - axis_mid) @ e2)
        if abs(np.unwrap(np.r_[ang, ang[0]])[-1] - ang[0]) < 5.0:   # must wind once round the neck
            continue
        loops.append((L, edges))
    return loops, edge_faces, (e1, e2)


def side_of_loop(face_start, face_total, face_verts, height, edge_faces, barrier):
    """The faces reached from the highest face without crossing the loop's edges (the head's side)."""
    adj = [[] for _ in range(len(face_start))]
    for key, fl in edge_faces.items():
        if key in barrier:
            continue
        for i in range(len(fl)):
            for j in range(i + 1, len(fl)):
                adj[fl[i]].append(fl[j])
                adj[fl[j]].append(fl[i])
    centre_h = np.array([height[face_verts[face_start[f]:face_start[f] + face_total[f]]].mean() for f in range(len(face_start))])
    start = int(np.argmax(centre_h))
    seen = np.zeros(len(face_start), bool)
    seen[start] = True
    stack = [start]
    while stack:
        f = stack.pop()
        for g in adj[f]:
            if not seen[g]:
                seen[g] = True
                stack.append(g)
    return seen


def height_round(X, loop, height, axis_mid, basis, at):
    """A loop's height at angles `at` round the neck (interpolated along it)."""
    e1, e2 = basis
    ang = np.arctan2((X[loop] - axis_mid) @ e1, (X[loop] - axis_mid) @ e2)
    order = np.argsort(ang)
    return np.interp(at, ang[order], height[loop][order], period=2 * np.pi)


def smoothstep(x):
    x = np.clip(x, 0.0, 1.0)
    return x * x * (3.0 - 2.0 * x)


def settle_on(P, tris, S, stris, use, unit, log=log_default, rounds=60):
    """The MetaHuman's head turned, moved and scaled until it lies on our head wearing its shape (S), from its landmarks'
    first guess. The two lots of eye centres are averages over differently spread points, up to 8 mm apart: lined up by
    them alone the face stood in front of the eyeballs (sneed 2026-12-25: "eyeless") and of the hair."""
    use = np.where(use)[0][::4]
    n = vertex_normals(P, tris)[use]
    T, Q, last = S[stris], P.copy(), None
    for _ in range(rounds):
        _t, _b, q = locate(T, Q[use], n, candidates=12)
        d = np.linalg.norm(q - Q[use], axis=1) / unit
        near = d <= np.percentile(d, 75)
        a, R, t = similarity(Q[use][near], q[near])
        Q, n = (a * (R @ Q.T)).T + t, (R @ n.T).T
        mid = np.median(d)
        if last is not None and last - mid < 2e-4:
            break
        last = mid
    log(f"MetaHuman settled on our head wearing its shape: median {mid * 10:.2f} mm off, 95% within {np.percentile(d, 95) * 10:.1f} mm")
    return Q


def frontwards(R, up):
    """The way the face looks, level."""
    f = R @ np.array([0.0, 0.0, 1.0])
    f = f - (f @ up) * up
    return f / np.linalg.norm(f)


def rounded(X, N, corners, bary, much=0.75):
    """Points on triangles bulged between their corners as the normals say (Phong tessellation), so a dense mesh laid on
    our coarse one doesn't show its flat faces."""
    q = np.einsum("mk,mkj->mj", bary, X[corners])
    out = np.zeros_like(q)
    for k in range(3):
        c, n = X[corners[:, k]], N[corners[:, k]]
        out += bary[:, k:k + 1] * (q - ((q - c) * n).sum(1, keepdims=True) * n)
    return q * (1.0 - much) + out * much


def edges_between(tris, used):
    """The edges of triangles between used points, as places in `used` (every edge once)."""
    slot = -np.ones(max(int(used.max()), int(tris.max())) + 1, np.int64)
    slot[used] = np.arange(len(used))
    t = slot[tris]
    t = t[(t >= 0).all(1)]
    return np.unique(np.sort(np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]), axis=1), axis=0)


def open_sky(P, tris, used, ways=24):
    """How much of the outside each used point sees past the rest of the head (0 inside the mouth, about half on the
    cheek). Needs Blender's ray casting; without it (the unit tests) every point counts as outside."""
    try:
        from mathutils import Vector
        from mathutils.bvhtree import BVHTree
        BVHTree.FromPolygons   # other tests put an empty stand-in for Blender's modules here
    except (ImportError, AttributeError):
        return np.ones(len(used))
    i = np.arange(ways) + 0.5
    z, turn = 1.0 - 2.0 * i / ways, np.pi * (1.0 + 5.0 ** 0.5) * i
    way = np.stack([np.sqrt(1.0 - z * z) * np.cos(turn), np.sqrt(1.0 - z * z) * np.sin(turn), z], 1)
    size = np.ptp(P[used], axis=0).max()
    tree = BVHTree.FromPolygons(P.tolist(), tris.tolist())
    start = P[used] + vertex_normals(P, tris)[used] * size * 1e-3
    seen = np.zeros(len(used))
    for w in way:
        v = Vector(w)
        seen += [tree.ray_cast(Vector(p), v)[0] is None for p in start]
    return seen / ways


def patches(tris, used, X, uv):
    """The number of the patch each point is on: points hang together where their texture places are about as far apart
    as they are."""
    e = edges_between(tris, used)
    far, long = np.linalg.norm(uv[e[:, 0]] - uv[e[:, 1]], axis=1), np.linalg.norm(X[e[:, 0]] - X[e[:, 1]], axis=1)
    e = e[far <= 4.0 * np.median(far / np.maximum(long, 1e-9)) * long + 1e-4]
    label = np.arange(len(used))
    while True:   # the lowest number spreads along the edges
        low = np.minimum(label[e[:, 0]], label[e[:, 1]])
        new = label.copy()
        np.minimum.at(new, e[:, 0], low)
        np.minimum.at(new, e[:, 1], low)
        new = np.minimum(new, new[new])
        if (new == label).all():
            return np.unique(label, return_inverse=True)[1].reshape(-1)
        label = new


def borrow_spots(tris, used, lost, size, tri, bary, surface, X):
    """The lost points take a neighbour's triangle (the neighbour on the biggest patch first), at their own place in its
    plane, spreading inwards from the edge of each lost patch."""
    e = edges_between(tris, used)
    e = np.concatenate([e, e[:, ::-1]])
    tri, bary, lost, size = tri.copy(), bary.copy(), lost.copy(), size.astype(np.int64)
    while lost.any():
        reach = e[lost[e[:, 0]] & ~lost[e[:, 1]]]
        if not len(reach):
            break
        reach = reach[np.lexsort((-size[reach[:, 1]], reach[:, 0]))]
        who, at = np.unique(reach[:, 0], return_index=True)
        tri[who] = tri[reach[at, 1]]
        size[who] = size[reach[at, 1]]
        c = surface[tri[who]]
        _q, bary[who] = closest_on_triangles(c[:, 0], c[:, 1], c[:, 2], X[who])
        lost[who] = False
    return tri, bary


def evener(tris, used, trust, X, rounds=200, k=24):
    """A function evening out values on the used points (at X): each keeps its own as far as it is trusted (0 to 1), the
    rest from the trusted points round it. through=False: along the surface, so the inside of the upper lip opens with the
    upper lip. through=True: from the nearest ones in space, so the inside of the mouth or a nostril, which lies just
    behind the skin, moves with that skin and never comes out through it."""
    e = edges_between(tris, used)
    e = np.concatenate([e, e[:, ::-1]])
    free = np.where(trust < 0.999)[0]
    e = e[trust[e[:, 0]] < 0.999]
    e = e[np.argsort(e[:, 0], kind="stable")]
    count = np.bincount(e[:, 0], minlength=len(used))
    free = free[count[free] > 0]
    starts = np.r_[0, np.cumsum(count[free])[:-1]]
    if not len(free):
        return lambda x, through=False: x
    c = trust[free][:, None]
    sure = np.where(trust >= 0.95)[0]
    near = sure[knn(X[sure], X[free], k)]
    pull = 1.0 / (((X[near] - X[free][:, None]) ** 2).sum(2) + 1e-4)
    pull /= pull.sum(1, keepdims=True)

    def even(x, through=False):
        x = np.array(x, np.float64)
        own = x[free].copy()
        if through:
            x[free] = own = c * own + (1.0 - c) * np.einsum("mk,mkj->mj", pull, x[near])
        for _ in range(4 if through else rounds):
            x[free] = (0.5 if through else c) * own + (0.5 if through else 1.0 - c) * np.add.reduceat(x[e[:, 1]], starts, axis=0) / count[free][:, None]
        return x
    return even


# ----------------------------------------------------------------------------------------------------------------------
# the swap


def swap_arrays(body, head, mhh_key="MetaHumanHead", log=log_default, cut=CUT, gap=CUT_GAP, blend=NECK_BLEND, up=(0.0, 0.0, 1.0)):
    """body: dict V (n,3), face_start, face_total, loop_vert, loop_uv (L,2), W (n,G) skin weights, keys {name: (n,3)
    deltas}, landmarks (4,3) in LANDMARKS order (our eye centres and upper and lower teeth centres, as the body is with
    every key off). head: load_head(). up: our body's up (Blender's z): the cuts are level across the neck, whatever
    way the head is tilted. mhh_key: the key that gives our head the MetaHuman's shape, used to match the two. Returns the
    welded body, its head in the body's own shape (same keys and weight groups), and a report."""
    V = body["V"].astype(np.float64)
    keys = body["keys"]
    fs, ft, lv, luv = body["face_start"], body["face_total"], body["loop_vert"], body["loop_uv"]
    s, R, t = similarity(head["landmarks"], body["landmarks"])
    lined = np.linalg.norm((s * (R @ head["landmarks"].T)).T + t - body["landmarks"], axis=1)
    log(f"MetaHuman lined up: scale {s:.4f}, landmarks off by {lined.max() / s:.2f} cm at most")
    up = np.asarray(up, np.float64) / np.linalg.norm(up)
    P = (s * (R @ head["pos"].T)).T + t
    hfs, hpi = head["polys_start"], head["polys_index"]
    hft = np.diff(np.r_[hfs, len(hpi)])
    # Our body wearing the MetaHuman's shape (the MetaHumanHead morph at 1): only here, to find which point of its head
    # is which point of ours. The game never turns that morph on (sneed 2026-12-25: the box made the person a stranger).
    mhh = keys.get(mhh_key)
    S = V + (mhh if mhh is not None else 0.0)
    level = lambda X: (X - t) @ up / s  # noqa: E731 - height in MetaHuman centimetres
    hS = level(S)
    eyes_at = level(body["landmarks"][:2]).mean()
    cut = eyes_at - cut
    # Our body's faces as triangles, with their loop (corner) indices for texture places.
    btri_face, btri_loops = fan(fs, ft)
    btri = lv[btri_loops]
    hP_tris = hpi[fan(hfs, hft)[1]]
    if mhh is not None:
        P = settle_on(P, hP_tris, S, btri[hS[btri].min(1) > eyes_at - 16.0], (level(P) > eyes_at - 9.0), s, log)
    hP = level(P)
    # Both cuts along an edge loop of each mesh's own (clean rings round the neck, tilted as the neck's own rings are):
    # the MetaHuman's ring whose middle is nearest cut, and ours the nearest ring wholly under it all the way round (so
    # the band between them never folds over).
    axis_mid = P[np.abs(hP - cut) < 1.0].mean(0)
    # How far out the neck goes (a man's is thicker): well past the MetaHuman's neck at its cut, short of the shoulders.
    at_cut = P[np.abs(hP - cut) < 1.0] - axis_mid
    neck_out = NECK_RADIUS / 6.0 * np.median(np.linalg.norm(at_cut - np.outer(at_cut @ up, up), axis=1))
    rings_b, ef_b, basis = neck_loops(hfs, hft, hpi, P, hP, cut - 6.0, cut + 6.0, axis_mid, up, neck_out)
    if not rings_b:
        raise RuntimeError(f"no edge loop round the MetaHuman's neck near {cut}")
    rings_a, ef_a, _basis = neck_loops(fs, ft, lv, S, hS, cut - 14.0, cut + 6.0, axis_mid, up, neck_out)
    at = np.linspace(-np.pi, np.pi, 72, endpoint=False)
    best = None
    for Lb, eb in rings_b:
        if abs(hP[Lb].mean() - cut) > 2.0:
            continue
        hb = height_round(P, Lb, hP, axis_mid, basis, at)
        for La, ea in rings_a:
            g = hb - height_round(S, La, hS, axis_mid, basis, at)
            # wholly under it all the way round, then the narrowest widest gap
            if os.environ.get("MHHEAD_DEBUG"):
                log(f"  pair: MetaHuman ring at {hP[Lb].mean():.1f}, ours at {hS[La].mean():.1f}: gap {g.min():.1f} to {g.max():.1f}")
            if g.min() >= gap * 0.4 and (best is None or g.max() < best[0]):
                best = (g.max(), Lb, eb, La, ea, g)
    if best is None:
        raise RuntimeError("no edge loop round our neck under one of the MetaHuman's")
    _m, loop_b, edges_b, loop_a, edges_a, ring_gap = best
    keep_head = side_of_loop(hfs, hft, hpi, hP, ef_b, edges_b)
    keep_body = ~side_of_loop(fs, ft, lv, hS, ef_a, edges_a)
    log(f"cut rings: MetaHuman {len(loop_b)} points at {hP[loop_b].mean():.1f} cm, ours {len(loop_a)} points, "
        f"{ring_gap.min():.1f} to {ring_gap.max():.1f} cm under it")
    na = nb = 1
    span = lambda X, loop: np.ptp(level(X[loop]))  # noqa: E731
    log(f"cut: our body keeps {keep_body.sum()} of {len(fs)} faces (edge {len(loop_a)} points, {na} loops), "
        f"MetaHuman {keep_head.sum()} of {len(hfs)} (edge {len(loop_b)} points, {nb} loops); edge heights span {span(S, loop_a):.1f} and {span(P, loop_b):.1f} cm")
    nP = vertex_normals(P, hP_tris)
    nS, nV = vertex_normals(S, btri), vertex_normals(V, btri)
    # Our head and neck (with the morph on) as the surface the MetaHuman lands on.
    near_head = level(S[btri].mean(1)) > cut - gap - 6.0
    surf_ids = np.where(near_head)[0]
    surf = S[btri[surf_ids]]
    # Every kept MetaHuman point's spot on our head.
    used = np.unique(hpi[np.concatenate([np.arange(hfs[f], hfs[f] + hft[f]) for f in np.where(keep_head)[0]])])
    # The MetaHuman's crease over each eye is pressed flat first: our lids have a crease of their own in another place, and
    # two of them rucked up in a blink.
    ahead, marks = frontwards(R, up), body["landmarks"]
    across = lambda c: (lambda d: d - np.outer(d @ ahead, ahead))((P[used] - c) / s)  # noqa: E731 - seen from the front
    over_eyes = np.zeros(len(used))
    for eye in marks[:2]:
        d = across(eye)
        near = 1.0 - smoothstep((np.linalg.norm(d, axis=1) - 2.2) / 0.8)
        # above the lid's rim, which comes down towards the corners of the eye
        beside = np.linalg.norm(d - np.outer(d @ up, up), axis=1)
        over_eyes = np.maximum(over_eyes, near * smoothstep((d @ up - 0.6 + 0.25 * beside ** 2) / 0.1))
    in_front = smoothstep((P[used] - marks[2]) @ ahead / s)
    off = np.linalg.norm(locate(surf, P[used], None)[2] - P[used], axis=1) / s
    crease = (over_eyes * in_front > 0.0) & ((off > 0.05) | (nP[used] @ ahead < 0.1))
    nb = edges_between(hP_tris, used)
    for _ in range(2):   # and the skin going into it
        hit = crease[nb].any(1)
        crease[nb[hit].ravel()] = True
    crease &= over_eyes * in_front > 0.0
    P = P.copy()
    P[used] = evener(hP_tris, used, 1.0 - crease, P[used] / s)(P[used])
    nP = vertex_normals(P, hP_tris)
    log(f"MetaHuman's crease over the eyes: {int(crease.sum())} points pressed flat")
    tri_local, bary, landing = locate(surf, P[used], nP[used])
    tri = surf_ids[tri_local]
    miss = np.linalg.norm(landing - P[used], axis=1) / s
    log(f"MetaHuman points on our head: median {np.median(miss) * 10:.1f} mm away, 95% within "
        f"{np.percentile(miss, 95) * 10:.1f} mm, furthest {miss.max():.1f} cm")
    interp = lambda A: np.einsum("mk,mkj->mj", bary, A[corners])  # noqa: E731
    # How far each spot is to be believed: wholly where the MetaHuman's point lies on our skin, not where it doesn't (the
    # folds of the ears and nostrils, the lids' lining, the inside of the mouth: ours are other folds). Those points
    # follow the believed ones round them, so an ear stays an ear on every slider.
    trust = 1.0 - smoothstep((miss - TRUST_NEAR) / (TRUST_FAR - TRUST_NEAR))
    # ...nor what lies inside (the mouth, the nostrils, behind the lids): ours is another shape there, and it came out
    # through the skin beside the nose.
    trust *= smoothstep((open_sky(P, hP_tris, used) - 0.02) / 0.08)
    # ...nor a few points that landed on another part of our skin than all those round them (an outer lid on the lid's
    # lining, a nostril's rim inside it): they showed as red specks.
    uv_at = np.einsum("mk,mkj->mj", bary, luv[btri_loops[tri]])
    patch = patches(hP_tris, used, P[used] / s, uv_at)
    small = np.bincount(patch)[patch] < SMALL_PATCH
    trust[small] = 0.0
    tri, bary = borrow_spots(hP_tris, used, small, np.bincount(patch)[patch], tri, bary, S[btri], P[used])
    corners = btri[tri]                       # (m,3) our vertex indices
    even = evener(hP_tris, used, trust, P[used] / s)
    log(f"MetaHuman points not on our skin (ears, nostrils, lids' lining, mouth): {int((trust < 0.5).sum())} of {len(used)}, following the ones round them")
    # The new mesh: our kept body points, then the kept MetaHuman points.
    body_used = np.unique(lv[np.concatenate([np.arange(fs[f], fs[f] + ft[f]) for f in np.where(keep_body)[0]])])
    bmap = -np.ones(len(V), np.int64)
    bmap[body_used] = np.arange(len(body_used))
    hmap = -np.ones(len(P), np.int64)
    hmap[used] = len(body_used) + np.arange(len(used))
    out = {}
    # The person's own head on the MetaHuman's layout: every point at its spot on OUR head (rounded between our coarse
    # points), with what the MetaHuman's finer mesh adds there; at the cut wholly on our neck, so it closes smoothly.
    spot_S, spot_V = rounded(S, nS, corners, bary), rounded(V, nV, corners, bary)
    at_edge = height_round(P, loop_b, hP, axis_mid, basis, np.arctan2((P[used] - axis_mid) @ basis[0], (P[used] - axis_mid) @ basis[1]))
    neck = 1.0 - smoothstep((hP[used] - at_edge) / blend)
    move = even(spot_V - spot_S, through=True)
    # Round the nose and over the upper lids the person's own folds, not the MetaHuman's besides them (two creases beside
    # each nostril, and a second lid crease that rucked up in a blink). The lids' rims stay the MetaHuman's.
    ours = 1.0 - smoothstep((np.linalg.norm(across(marks[:2].mean(0) * 0.4 + marks[2] * 0.6), axis=1) - 2.0) / 0.8)
    ours = np.maximum(ours, over_eyes)
    # Wholly onto our skin, the bottoms of the folds too (they are the points not believed above), but not what lies
    # inside the nostrils or lines the lids: that faces back or is far from our skin.
    outside = smoothstep((nP[used] @ ahead + 0.25) / 0.3) * (1.0 - smoothstep((miss - 0.25) / 0.25)) * ~small
    flat = (ours * in_front * outside)[:, None]
    move = move * (1.0 - flat) + (spot_V - P[used]) * flat
    own = (P[used] + move) * (1.0 - neck)[:, None] + spot_V * neck[:, None]
    out["V"] = np.concatenate([V[body_used], own])
    out["W"] = np.concatenate([body["W"][body_used], interp(body["W"])])
    # Morphs: carried from our head at each point's spot, the face shapes (Face_MH_) too: ours are MetaHuman's already
    # fitted to this face and its eyeballs; the MetaHuman's own close other lids over smaller eyes.
    out_keys = {}
    for name, d in keys.items():
        out_keys[name] = np.concatenate([d[body_used], even(interp(d), through=not name.startswith("Face_"))]).astype(np.float32)
    out["keys"] = out_keys
    # Faces: our kept ones, the MetaHuman's kept ones, and the band between the two edges.
    new_ft, new_lv, new_luv = [], [], []
    kb = np.where(keep_body)[0]
    loops_b = np.concatenate([np.arange(fs[f], fs[f] + ft[f]) for f in kb])
    new_ft.append(ft[kb])
    new_lv.append(bmap[lv[loops_b]])
    new_luv.append(luv[loops_b])
    # MetaHuman faces' texture places: each corner's place on our skin texture. Where that tears a face across a seam of
    # our texture (its corners landed either side of it), every corner from one of the corners' triangles instead (one on
    # the side the face's middle is on), extended past its edges, so no face is stretched across the texture.
    kh = np.where(keep_head)[0]
    loops_h = np.concatenate([np.arange(hfs[f], hfs[f] + hft[f]) for f in kh])
    corner_v = hpi[loops_h]
    slot = np.searchsorted(used, corner_v)
    uv_at = np.einsum("mk,mkj->mj", bary, luv[btri_loops[tri]])
    uv_corner = uv_at[slot]
    first = np.r_[0, np.cumsum(hft[kh])[:-1]]
    face_of_corner = np.repeat(np.arange(len(kh)), hft[kh])
    size = np.bincount(patch)[patch]
    centre = np.add.reduceat(P[corner_v], first) / hft[kh][:, None]
    ctri_local, _cb, _cq = locate(surf, centre, None)
    mid_uv = luv[btri_loops[surf_ids[ctri_local]]].mean(1)
    lead = np.zeros(len(kh), np.int64)
    for f in range(len(kh)):
        c = slot[first[f]:first[f] + hft[kh[f]]]
        # the corner on the same side of the seam as the face's middle, by the bigger patch if that is on neither
        off = np.linalg.norm(uv_at[c] - mid_uv[f], axis=1)
        c = c[off < 0.03] if (off < 0.03).any() else c
        lead[f] = tri[c[np.argmax(size[c])]]
    ctri = lead[face_of_corner]
    a_, b_, c_ = (S[btri[ctri, k]] for k in range(3))
    w = plane_bary(a_, b_, c_, P[corner_v])
    uv_flat = np.einsum("mk,mkj->mj", w, luv[btri_loops[ctri]])
    torn = np.zeros(len(kh), bool)
    np.logical_or.at(torn, face_of_corner, np.abs(uv_flat - uv_corner).max(1) > 0.02)
    uv_corner[torn[face_of_corner]] = uv_flat[torn[face_of_corner]]
    log(f"texture: {int(small.sum())} points in small patches took their neighbours' places, {int(torn.sum())} faces over a seam of ours one triangle's")
    new_ft.append(hft[kh])
    new_lv.append(hmap[corner_v])
    new_luv.append(uv_corner)
    # The band: a zipper between our edge (a) and the MetaHuman's (b), both walked the same way round the neck.
    axis_c = S[loop_a].mean(0)
    side = np.cross(up, ahead)

    def angle(X):
        r = X - axis_c
        return np.arctan2(r @ side, r @ ahead)

    def ordered(loop, X):
        ang = np.unwrap(angle(X[loop]))
        if ang[-1] < ang[0]:
            loop = loop[::-1]
            ang = np.unwrap(angle(X[loop]))
        return loop, ang

    PA = S                      # our edge and the MetaHuman's, both on our head wearing its shape
    la, aa = ordered(loop_a, PA)
    lb, ab = ordered(loop_b, P)
    # Start both at the front (angle nearest 0) and go once round.
    la = np.roll(la, -int(np.argmin(np.abs(np.angle(np.exp(1j * aa))))))
    lb = np.roll(lb, -int(np.argmin(np.abs(np.angle(np.exp(1j * ab))))))
    aa = np.unwrap(angle(PA[la]))
    ab = np.unwrap(angle(P[lb]))
    aa -= 2 * np.pi * np.round(aa[0] / (2 * np.pi))
    ab -= 2 * np.pi * np.round(ab[0] / (2 * np.pi))
    aa = np.r_[aa, aa[0] + 2 * np.pi]
    ab = np.r_[ab, ab[0] + 2 * np.pi]
    la_c, lb_c = np.r_[la, la[0]], np.r_[lb, lb[0]]
    tris = []
    i = j = 0
    while i < len(la) or j < len(lb):
        if j >= len(lb) or (i < len(la) and aa[i + 1] <= ab[j + 1]):
            tris.append((("a", la_c[i]), ("a", la_c[i + 1]), ("b", lb_c[j])))
            i += 1
        else:
            tris.append((("a", la_c[i]), ("b", lb_c[j + 1]), ("b", lb_c[j])))
            j += 1
    # Each band triangle's corners: their new indices, places and texture places (from the one triangle of ours under
    # the band triangle's middle, so the band never crosses a texture seam stretched).
    pos_of = lambda c: PA[c[1]] if c[0] == "a" else P[c[1]]  # noqa: E731
    idx_of = lambda c: bmap[c[1]] if c[0] == "a" else hmap[c[1]]  # noqa: E731
    band_P = np.array([[pos_of(c) for c in tr] for tr in tris])
    # Face outwards (away from the neck's middle).
    nrm = np.cross(band_P[:, 1] - band_P[:, 0], band_P[:, 2] - band_P[:, 0])
    outward = ((band_P.mean(1) - axis_c) - np.outer((band_P.mean(1) - axis_c) @ up, up))
    # One way round for the whole band (thin triangles' own normals are noisy): the way most of them face out.
    flip = np.full(len(tris), bool(((nrm * outward).sum(1) < 0).mean() > 0.5))
    ctri_local, _cb, _cq = locate(surf, band_P.mean(1), None)
    ctri = surf_ids[ctri_local]
    band_lv, band_uv = [], []
    for k, tr in enumerate(tris):
        order = [0, 2, 1] if flip[k] else [0, 1, 2]
        a, b, c = (np.repeat(S[btri[ctri[k], m]][None], 3, 0) for m in range(3))
        w = plane_bary(a, b, c, band_P[k][order])
        band_uv.append(w @ luv[btri_loops[ctri[k]]])
        band_lv.append([idx_of(tr[o]) for o in order])
    new_ft.append(np.full(len(tris), 3))
    new_lv.append(np.array(band_lv, np.int64).reshape(-1))
    new_luv.append(np.concatenate(band_uv))
    out["face_total"] = np.concatenate(new_ft).astype(np.int64)
    out["face_start"] = np.r_[0, np.cumsum(out["face_total"])[:-1]].astype(np.int64)
    out["loop_vert"] = np.concatenate(new_lv).astype(np.int64)
    out["loop_uv"] = np.concatenate(new_luv).astype(np.float32)
    assert (out["loop_vert"] >= 0).all()
    report = dict(points=len(out["V"]), faces=len(out["face_total"]), band=len(tris), flipped=int(flip.sum()),
                  head_points=len(used), body_points=len(body_used), scale=s, edge_a=len(la), edge_b=len(lb),
                  head_index=hmap, body_index=bmap, landing_cm=miss)
    log(f"welded: {len(body_used)} of our points + {len(used)} MetaHuman points, band of {len(tris)} triangles "
        f"({int(flip.sum())} turned outwards)")
    return out, report


# ----------------------------------------------------------------------------------------------------------------------
# Blender side (mh_export.py)


def _mesh_arrays(obj):
    me = obj.data
    n = len(me.vertices)
    co = np.empty(n * 3, np.float64)
    me.vertices.foreach_get("co", co)
    return co.reshape(n, 3)


def landmarks_from(eyes_obj, teeth_obj):
    """Our eye centres (left eye is +x, the character's left) and upper and lower teeth centres, every key off."""
    E = _mesh_arrays(eyes_obj)
    T = _mesh_arrays(teeth_obj)
    up_axis = 2  # Blender: z up
    mid = np.median(T[:, up_axis])
    return np.array([E[E[:, 0] > 0].mean(0), E[E[:, 0] < 0].mean(0), T[T[:, up_axis] > mid].mean(0), T[T[:, up_axis] <= mid].mean(0)])


def body_arrays(obj):
    me = obj.data
    V = _mesh_arrays(obj)
    n = len(V)
    fs = np.empty(len(me.polygons), np.int64)
    me.polygons.foreach_get("loop_start", fs)
    ft = np.empty(len(me.polygons), np.int64)
    me.polygons.foreach_get("loop_total", ft)
    lv = np.empty(len(me.loops), np.int64)
    me.loops.foreach_get("vertex_index", lv)
    uv = np.empty(len(me.loops) * 2, np.float64)
    me.uv_layers[0].data.foreach_get("uv", uv)
    keys = {}
    if me.shape_keys:
        blocks = me.shape_keys.key_blocks
        basis = np.empty(n * 3, np.float64)
        blocks[0].data.foreach_get("co", basis)
        basis = basis.reshape(n, 3)
        for kb in list(blocks)[1:]:
            a = np.empty(n * 3, np.float64)
            kb.data.foreach_get("co", a)
            keys[kb.name] = a.reshape(n, 3) - basis
    groups = [g.name for g in obj.vertex_groups]
    W = np.zeros((n, len(groups)), np.float32)
    for v in me.vertices:
        for g in v.groups:
            W[v.index, g.group] = g.weight
    return dict(V=V, face_start=fs, face_total=ft, loop_vert=lv, loop_uv=uv.reshape(-1, 2), keys=keys, W=W, groups=groups)


def write_body(obj, out, key_order, groups, log=log_default):
    """Replaces obj's mesh data with the swapped arrays (its material, shape keys in key_order, weights)."""
    import bpy
    me_old = obj.data
    me = bpy.data.meshes.new(me_old.name + "_mhhead")
    n = len(out["V"])
    me.vertices.add(n)
    me.vertices.foreach_set("co", out["V"].astype(np.float32).ravel())
    me.loops.add(len(out["loop_vert"]))
    me.loops.foreach_set("vertex_index", out["loop_vert"].astype(np.int32))
    me.polygons.add(len(out["face_start"]))
    me.polygons.foreach_set("loop_start", out["face_start"].astype(np.int32))
    me.polygons.foreach_set("loop_total", out["face_total"].astype(np.int32))
    me.update(calc_edges=True)
    me.validate(clean_customdata=False)
    uvl = me.uv_layers.new(name=me_old.uv_layers[0].name)
    uvl.data.foreach_set("uv", out["loop_uv"].astype(np.float32).ravel())
    for m in me_old.materials:
        me.materials.append(m)
    me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), bool))
    obj.data = me
    obj.shape_key_add(name="Basis", from_mix=False)
    for name in key_order:
        kb = obj.shape_key_add(name=name, from_mix=False)
        kb.data.foreach_set("co", (out["V"] + out["keys"][name]).astype(np.float32).ravel())
        kb.value = 0.0
    # The weight groups' names live on the mesh: made again on the new one, in the same order.
    for name in groups:
        if obj.vertex_groups.get(name) is None:
            obj.vertex_groups.new(name=name)
    for gi, name in enumerate(groups):
        g = obj.vertex_groups[name]
        col = out["W"][:, gi]
        nz = np.where(col > 1e-6)[0]
        for i in nz:
            g.add([int(i)], float(col[i]), "REPLACE")
    bpy.data.meshes.remove(me_old)
    log(f"body {obj.name}: {n} points, {len(me.polygons)} faces, {len(key_order)} morphs")


def swap_blender(body_obj, eyes_obj, teeth_obj, head_npz, log=log_default):
    """mh_export.py: the body object gets the MetaHuman head (in place). Returns the report."""
    head = load_head(head_npz)
    data = body_arrays(body_obj)
    data["landmarks"] = landmarks_from(eyes_obj, teeth_obj)
    key_order = [kb.name for kb in list(body_obj.data.shape_keys.key_blocks)[1:]] if body_obj.data.shape_keys else []
    out, report = swap_arrays(data, head, log=log)
    write_body(body_obj, out, key_order, data["groups"], log=log)
    return report


def main(argv=None):
    import argparse
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("prep", help="the MetaHuman's head out of its DNA file")
    p.add_argument("--dna", required=True)
    p.add_argument("--out", required=True)
    e = sub.add_parser("ensure", help="prep game/Saved/MakeHuman/_mhhead/<name>.npz if missing (fetching the DNA)")
    e.add_argument("name")
    args = ap.parse_args(argv)
    if args.cmd == "prep":
        prep(args.dna, args.out)
    elif args.cmd == "ensure":
        ensure(args.name)
    return 0


if __name__ == "__main__":
    sys.path.insert(0, HERE)
    sys.exit(main())
