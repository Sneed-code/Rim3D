"""MetaHuman body form: a morph that gives one of our MakeHuman bodies a MetaHuman body type's shape, on our own skeleton.

The METAHUMAN MESH tick box (look mhMesh) already puts a MetaHuman head on the body (mh_headmesh.py, mh_headtopo.py).
This adds the body: creator morph "MetaHumanBody" ("{mhbody}/f_med_nrw" in creator.json, made in mh_export.py right
after the skeleton is fitted, so the skeleton stays the base's own and only the skin moves).

The shapes are the engine's 18 fixed MetaHuman body types (MetaHuman Creator plugin,
Engine/Plugins/MetaHuman/MetaHumanCharacter/Content/Optional/Body/FixedCompatibility/<name>.dna, DNA 2.5). Nothing of
them goes into Git: `ensure` reads the DNA on the PC into game/Saved/MakeHuman/_mhbody/<name>.npz.

How (`move`):
  1. The MetaHuman body is lined up on our skeleton by the trunk and leg joints (scale, turn, move).
  2. It is put on our skeleton bone by bone: each bone of its turned onto ours and stretched to our bone's length (not
     its thickness), every point following its bones by its own skin weights. So the MetaHuman's arms come down at our
     arms' angle and its joints sit on ours: the morph changes shape, not proportions, and animates with our rig.
  3. Every point of our body lands on that surface (the nearest spot facing its own way), and the move there is smoothed
     over our mesh so our own fine detail (anatomy, nipples, navel, knuckles) rides on the new form instead of being
     pressed flat onto the MetaHuman's smooth skin.
  4. It fades out up the neck (the MetaHuman head is welded there) and nothing moves above it.

    python tools/makehuman/mh_bodyform.py ensure f_med_nrw
"""
import os
import sys

import numpy as np

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

# Our joints the MetaHuman's are lined up on before the bone by bone fit (arms left out: they hang at another angle).
TRUNK = ["pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "thigh_l", "thigh_r", "calf_l", "calf_r",
         "foot_l", "foot_r", "clavicle_l", "clavicle_r"]
# Each bone's far end, as our skeleton and the MetaHuman's both have it (MetaHuman's spine_04/05, metacarpals and twist
# bones follow the bone above them).
NEXT = {"pelvis": "spine_01", "spine_01": "spine_02", "spine_02": "spine_03", "spine_03": "neck_01", "neck_01": "head",
        "thigh": "calf", "calf": "foot", "foot": "ball", "clavicle": "upperarm", "upperarm": "lowerarm",
        "lowerarm": "hand", "hand": "middle_01"}
# Trunk bones are short and sit differently on the two skeletons (the MetaHuman's pelvis bone is 2 cm long, ours 7):
# fitted one by one they would shear the body apart, so the whole trunk (collarbones too) takes one fit.
STILL = {"pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "clavicle_l", "clavicle_r"}
FINGERS = ["thumb", "index", "middle", "ring", "pinky"]
NECK_FADE = 8.0     # cm under our neck_01 joint where the morph is whole; none at the joint and above
BULGE = 7.0         # cm: how far round a breast or buttock tip our points slide with it
SMOOTH = 15         # smoothing passes over the move (each about one edge, so ~3 cm on a 1 cm mesh)
WEIGHTS = 8         # skin weights kept per MetaHuman point


def log_default(*a):
    print("[mh_bodyform]", *a, flush=True)


def engine_dna(name):
    """Where the engine keeps the body type <name>.dna (UE_ROOT, or where tools/update.py looks for the engine)."""
    roots = [os.environ.get("UE_ROOT", "")]
    try:  # tools/update.py's DEFAULT_ENGINE, read as text (importing it inside Blender would run its setup)
        import re
        with open(os.path.join(REPO, "tools", "update.py"), encoding="utf-8") as f:
            m = re.search(r'^DEFAULT_ENGINE = r"([^"]+)"', f.read(), re.M)
        if m:
            roots.append(m.group(1))
    except OSError:
        pass
    roots += [r"C:\Program Files\Epic Games\UE_5.8", r"C:\Program Files\Epic Games\UE_5.9"]
    for root in [r for r in roots if r]:
        p = os.path.join(root, "Engine", "Plugins", "MetaHuman", "MetaHumanCharacter", "Content", "Optional", "Body",
                         "FixedCompatibility", name + ".dna")
        if os.path.exists(p):
            return p
    return None


def prep(dna_path, out):
    """The body type's full-detail mesh, its skin weights and joints into out (.npz)."""
    import mh_dna
    d = mh_dna.Dna(dna_path, meshes=["combined_lod0"])
    m = d.meshes[[k for k in d.meshes if k.startswith("combined_lod0")][0]]
    n = len(m["pos"])
    idx = np.zeros((n, WEIGHTS), np.int32)
    wts = np.zeros((n, WEIGHTS), np.float32)
    for v, (w, j) in enumerate(m["skin"]):
        w = np.asarray(w, np.float64)
        j = np.asarray(j, np.int64)
        o = np.argsort(-w)[:WEIGHTS]
        idx[v, :len(o)] = j[o]
        wts[v, :len(o)] = w[o] / max(w[o].sum(), 1e-9)
    W = d.world()
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    np.savez_compressed(out, pos=m["pos"].astype(np.float32), tris=m["tris"].astype(np.int32), skin_idx=idx,
                        skin_w=wts, joints=np.array(d.joint_names), joint_pos=W[:, :3, 3].astype(np.float64),
                        parent=np.asarray(d.parent, np.int32))
    return out


def ensure(name, folder=None, log=log_default):
    """game/Saved/MakeHuman/_mhbody/<name>.npz from the engine's DNA (made again when this script is newer)."""
    folder = folder or os.path.join(REPO, "game", "Saved", "MakeHuman", "_mhbody")
    out = os.path.join(folder, name + ".npz")
    if os.path.exists(out) and os.path.getmtime(out) >= os.path.getmtime(os.path.abspath(__file__)):
        return out
    dna = engine_dna(name)
    if not dna:
        raise SystemExit(f"[mh_bodyform] no {name}.dna: the engine's MetaHuman Creator plugin (FixedCompatibility) "
                         "was not found (set UE_ROOT)")
    log("reading", dna)
    return prep(dna, out)


def load(path):
    d = np.load(path)
    return {k: d[k] for k in d.files}


def _rot_between(u, v):
    """The smallest turn taking direction u onto v."""
    u = u / np.linalg.norm(u)
    v = v / np.linalg.norm(v)
    c = float(np.dot(u, v))
    ax = np.cross(u, v)
    s = np.linalg.norm(ax)
    if s < 1e-9:
        return np.eye(3) if c > 0 else -np.eye(3)
    ax /= s
    K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
    return np.eye(3) + s * K + (1 - c) * (K @ K)


def _next_of(name):
    """The joint at the far end of bone <name> (same on both skeletons), or None."""
    side = ""
    base = name
    if name.endswith("_l") or name.endswith("_r"):
        base, side = name[:-2], name[-2:]
    if base in NEXT:
        return NEXT[base] + side
    for f in FINGERS:
        if base == f + "_01":
            return f + "_02" + side
        if base == f + "_02":
            return f + "_03" + side
    return None


def retarget(body, ours, up=(0.0, 0.0, 1.0), trunk_points=None, log=log_default):
    """The MetaHuman body's points put on our skeleton (ours: {joint name: position}, our axes and units; up: our up;
    trunk_points: our skin, to centre the trunk on)."""
    up = np.asarray(up, np.float64) / np.linalg.norm(up)
    names = [str(n) for n in body["joints"]]
    J = body["joint_pos"]
    parent = body["parent"]
    common = [n for n in TRUNK if n in ours and n in names]
    import mh_headtopo
    s, R, t = mh_headtopo.similarity(np.array([J[names.index(n)] for n in common]), np.array([ours[n] for n in common]))
    Jm = (s * (R @ J.T)).T + t
    P = (s * (R @ body["pos"].astype(np.float64).T)).T + t
    off = np.linalg.norm(np.array([Jm[names.index(n)] for n in common]) - np.array([ours[n] for n in common]), axis=1)
    log(f"MetaHuman body lined up on {len(common)} joints: scale {s:.4f}, off by {off.mean():.1f} on average")
    # The trunk, as one: moved onto our hips (between the thigh joints) and stretched up or down so its neck meets ours.
    hip_m = (Jm[names.index("thigh_l")] + Jm[names.index("thigh_r")]) / 2
    hip_o = (ours["thigh_l"] + ours["thigh_r"]) / 2
    ratio = float((ours["neck_01"] - hip_o) @ up) / float((Jm[names.index("neck_01")] - hip_m) @ up)
    At = np.eye(3) + (ratio - 1.0) * np.outer(up, up)
    bt = hip_o - At @ hip_m
    # ...and forward or back so the two trunks' middles meet: the skeletons sit at different depths in their bodies
    # (ours nearer the middle), and the morph should change the shape, not slide the body off its spine.
    if trunk_points is not None:
        tall = float((ours["neck_01"] - hip_o) @ up)
        side = ours["upperarm_l"] - hip_o
        side = side - (side @ up) * up
        half = 0.7 * np.linalg.norm(side)
        side /= np.linalg.norm(side)

        def middle(X):
            h = (X - hip_o) @ up / tall
            Xs = X[(h > 0.15) & (h < 0.85) & (np.abs((X - hip_o) @ side) < half)]  # not the arms
            m = Xs.mean(0)
            return m - (m @ up) * up
        Pt = (At @ P.T).T + bt
        shift = middle(trunk_points) - middle(Pt)
        shift -= (shift @ side) * side  # front to back only: both are even left to right
        bt = bt + shift
        log(f"trunk moved {np.linalg.norm(shift):.2f} to meet ours")
    log(f"trunk stretched {ratio:.3f} up the body")
    # One fit per MetaHuman joint: x -> ours[j] + Rj Sj (x - Jm[j]), Sj stretching along the bone only.
    nj = len(names)
    A = np.zeros((nj, 3, 3))
    b = np.zeros((nj, 3))
    have = np.zeros(nj, bool)
    for j, n in enumerate(names):
        nx = _next_of(n)
        if n in ours and nx and nx in ours and nx in names:
            u = Jm[names.index(nx)] - Jm[j]
            v = ours[nx] - ours[n]
            if n in STILL:
                A[j], b[j] = At, bt
                have[j] = True
                continue
            else:
                uh = u / np.linalg.norm(u)
                S = np.eye(3) + (np.linalg.norm(v) / np.linalg.norm(u) - 1.0) * np.outer(uh, uh)
                A[j] = _rot_between(u, v) @ S
            b[j] = ours[n] - A[j] @ Jm[j]
            have[j] = True
        elif n in ours and n in names:
            have[j] = False  # an end joint (head, ball, finger tips): its parent's fit, moved onto our joint below
    order = []
    seen = np.zeros(nj, bool)

    def visit(j):
        if seen[j]:
            return
        p = parent[j]
        if p != j:
            visit(p)
        seen[j] = True
        order.append(j)
    for j in range(nj):
        visit(j)
    for j in order:
        if have[j]:
            continue
        p = parent[j]
        if p == j:
            A[j] = np.eye(3)
            b[j] = np.zeros(3)
            continue
        A[j], b[j] = A[p], b[p]
        n = names[j]
        if n in ours:  # an end joint: its parent's turn, sitting on our own joint
            b[j] = ours[n] - A[j] @ Jm[j]
    mapped = int(have.sum())
    log(f"bones fitted to ours: {mapped}")
    idx, w = body["skin_idx"], body["skin_w"].astype(np.float64)
    out = np.zeros_like(P)
    for k in range(idx.shape[1]):
        jk = idx[:, k]
        out += w[:, k, None] * (np.einsum("nab,nb->na", A[jk], P) + b[jk])
    return out


def _adjacency(n, faces_start, faces_total, loop_vert):
    """Neighbour pairs (i, j) along every face edge."""
    a, c = [], []
    for k in range(int(faces_total.max())):
        sel = faces_total > k
        st = faces_start[sel]
        ft = faces_total[sel]
        a.append(loop_vert[st + k])
        c.append(loop_vert[st + (k + 1) % ft])
    a = np.concatenate(a)
    c = np.concatenate(c)
    e = np.unique(np.sort(np.stack([a, c], 1), axis=1), axis=0)
    return e


def smooth(field, edges, n, passes, keep=None):
    """Plain averaging over mesh neighbours; rows marked in keep stay as they are."""
    f = field.copy()
    deg = np.bincount(edges.ravel(), minlength=n).astype(np.float64)
    deg[deg == 0] = 1.0
    for _ in range(passes):
        acc = np.zeros_like(f)
        np.add.at(acc, edges[:, 0], f[edges[:, 1]])
        np.add.at(acc, edges[:, 1], f[edges[:, 0]])
        avg = acc / deg[:, None]
        nf = 0.5 * f + 0.5 * avg
        if keep is not None:
            nf[keep] = f[keep]
        f = nf
    return f


def _bulges(V, P, ours, up, unit):
    """(ours, MetaHuman's) tip of each breast (most forward point of the chest, each side) and buttock (most backward
    point round the hips, each side)."""
    hip = (ours["thigh_l"] + ours["thigh_r"]) / 2
    neck = ours["neck_01"]
    side_axis = ours["thigh_l"] - ours["thigh_r"]
    side_axis = side_axis - (side_axis @ up) * up
    side_axis /= np.linalg.norm(side_axis)
    fwd = np.cross(up, side_axis)
    if "ball_l" in ours and (ours["ball_l"] - ours["foot_l"]) @ fwd < 0:  # forward is where the toes point
        fwd = -fwd
    pairs = []
    tall = (neck - hip) @ up
    for sgn in (1.0, -1.0):
        for lo, hi, toward in ((0.5, 0.85, fwd), (-0.15, 0.3, -fwd)):
            def tip(X):
                h = (X - hip) @ up / tall
                x = (X - hip) @ side_axis * sgn / unit
                sel = (h > lo) & (h < hi) & (x > 3.0) & (x < 16.0)
                if not sel.any():
                    return None
                Xs = X[sel]
                return Xs[np.argmax(Xs @ toward)]
            a, b = tip(V), tip(P)
            if a is not None and b is not None:
                pairs.append((a, b))
    return pairs


def move(V, faces_start, faces_total, loop_vert, ours, body, up=(0.0, 0.0, 1.0), unit=1.0, use=None, log=log_default):
    """The morph: a move for every point V (our body, its faces as runs of loop_vert) onto the MetaHuman body form.
    ours: our skeleton {joint: position} in V's space; unit: V's units per centimetre (1 for cm, 0.01 for metres);
    use: which points are skin (the rest, e.g. MakeHuman's helper geometry, follow their nearest skin point)."""
    import mh_headtopo as H
    V = np.asarray(V, np.float64)
    n = len(V)
    use = np.ones(n, bool) if use is None else np.asarray(use, bool)
    up = np.asarray(up, np.float64) / np.linalg.norm(up)
    P = retarget(body, ours, up=up, trunk_points=V[use], log=log)
    T = body["tris"]
    tri_pos = P[T]
    # our triangles (skin only) for the normals
    tris = []
    for k in range(1, int(faces_total.max()) - 1):
        sel = faces_total > k + 1
        st = faces_start[sel]
        tris.append(np.stack([loop_vert[st], loop_vert[st + k], loop_vert[st + k + 1]], 1))
    tris = np.concatenate(tris)
    tris = tris[use[tris].all(1)]
    sk = np.where(use)[0]
    # Breasts and buttocks sit higher or lower on the two bodies: our points there first slide (smoothly) towards the
    # MetaHuman's, so ours land on its breast rather than under it.
    pairs = _bulges(V[sk], P, ours, up, unit)
    Vw = V.copy()
    for src, dst in pairs:
        r2 = ((Vw - src) ** 2).sum(1) / (BULGE * unit) ** 2
        Vw += np.exp(-0.5 * r2)[:, None] * (dst - src)
    log("bulges lined up: " + ", ".join(f"{np.linalg.norm(d - s_) / unit:.1f}" for s_, d in pairs) + " cm")
    N = H.vertex_normals(Vw, tris)
    _tri, _bary, land = H.locate(tri_pos, Vw[sk], N[sk], candidates=24, facing=0.3)
    d = np.zeros_like(V)
    d[sk] = land - V[sk]
    far = np.linalg.norm(d[sk], axis=1)
    log(f"landing: median {np.median(far) / unit:.2f} cm, 95% {np.percentile(far, 95) / unit:.2f} cm, "
        f"furthest {far.max() / unit:.2f} cm")
    edges = _adjacency(n, faces_start, faces_total, loop_vert)
    edges = edges[use[edges].all(1)]
    # Fade up the neck: whole NECK_FADE under our neck_01 joint, nothing from the joint up.
    h = (V - ours["neck_01"]) @ up / unit
    fade = H.smoothstep(-h / NECK_FADE)
    d = smooth(d, edges, n, SMOOTH) * fade[:, None]
    # helpers (not skin): their nearest skin point's move
    if (~use).any():
        near = H.knn(V[sk], V[~use], 4)
        d[~use] = d[sk][near].mean(1)
    big = np.linalg.norm(d, axis=1) / unit
    log(f"body form: {int((big > 0.01).sum())} points move, most {big.max():.2f} cm, mean {big[use].mean():.2f} cm")
    return d


def main(argv=None):
    import argparse
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("prep", help="DNA -> npz")
    p.add_argument("--dna", required=True)
    p.add_argument("--out", required=True)
    e = sub.add_parser("ensure", help="game/Saved/MakeHuman/_mhbody/<name>.npz from the engine's DNA")
    e.add_argument("name")
    a = ap.parse_args(argv)
    if a.cmd == "prep":
        print(prep(a.dna, a.out))
    else:
        print(ensure(a.name))
    return 0


if __name__ == "__main__":
    sys.exit(main())
