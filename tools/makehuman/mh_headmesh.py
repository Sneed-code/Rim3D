"""A MetaHuman's head, as a shape of our own MakeHuman head (docs/design/makehuman.md, "MetaHuman mesh"; sneed
2026-12-16: "in the make a pawn thing you'll have a option to use our current body and then a new one metahuman mesh
body so i can tick and compare").

The MetaHuman's neutral head (Ada for women, Taro for men, from Epic's MetaHuman DNA files) is wrapped onto MakeHuman's
base mesh the same way mh_faceshapes.py wraps its expressions: our head is lined up on MetaHuman's by the eye centres
and the teeth, wrapped onto its surface (non-rigid ICP), and every head vertex is placed on the MetaHuman surface at the
spot it landed on (lips on lips, lids on lids). Our head keeps its own vertices, so every slider, face shape, the face
rig, hair fitting, clothes, gore cuts and the anatomy below the neck keep working; only where the head's points sit
changes. The move fades out down the neck (FADE) so the body below is untouched.

    python tools/makehuman/mh_headmesh.py --dna Ada.dna --base base.obj --name ada [--out assets/mh_headmesh] [--sheet s.png]

Out, in assets/mh_headmesh:
  <name>.place   where each moved base mesh vertex goes, absolute, in MakeHuman's base mesh space (decimetres), with how
                 much of the move it takes (1 on the head, fading to 0 down the neck). mh_export.py turns it into a
                 target for each creator base at build time ("{mhmesh}/<name>"): it lines the placed head up on that
                 base's own eyes and teeth (so its height, age and build sliders still set where the head sits) and
                 moves the base's head there, so the MetaHuman shape replaces the base's own face rather than adding to
                 it.
  <name>.target  the same move as a plain MakeHuman target on the bare base mesh (for pictures and checks).

The eyelash helpers follow the lid they sit on, the hair helper the scalp under it; the eyes, teeth and tongue helpers
and the joint markers stay (the head is lined up on them).
"""
import argparse
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import mh_faceshapes  # noqa: E402

# Decimetres, base mesh height: the move is whole above NECK_FULL and fades out to nothing at NECK_NONE (the chin is at
# about 6.5, the bottom of the neck at about 5.9). A smooth step, so no ridge where it ends.
NECK_FULL = 6.35
NECK_NONE = 5.95
LANDMARK_GROUPS = ("helper-l-eye", "helper-r-eye", "helper-upper-teeth", "helper-lower-teeth")


def smoothstep(x):
    x = np.clip(x, 0.0, 1.0)
    return x * x * (3.0 - 2.0 * x)


def sphere(points):
    c = points.mean(0)
    return c, np.linalg.norm(points - c, axis=1).mean()


def lid_edge(P, centre, radius, front=0.5, window=8.0):
    """The eyelid's edge round an eye: the points in front of the eye (more than front x radius ahead of its centre, so
    not the socket lining behind the lids) that are nearer its forward axis than any other such point within window
    degrees round it (our head's lids are a dozen spokes of points, MetaHuman's a dense ring). Returns point indices."""
    rel = P - centre
    dist = np.linalg.norm(rel, axis=1)
    near = np.where((dist < 2.0 * radius) & (rel[:, 2] > front * radius))[0]
    rho = np.hypot(rel[near, 0], rel[near, 1])
    turn = np.degrees(np.arctan2(rel[near, 1], rel[near, 0]))
    apart = np.abs((turn[:, None] - turn[None, :] + 180.0) % 360.0 - 180.0)
    rivals = np.where(apart < window, rho[None, :], np.inf)
    keep = rho <= rivals.min(axis=1) + 1e-9
    return near[keep]


def edge_param(P, ids, inner_sign):
    """Each edge point's place along its lid: (upper?, 0 at the inner corner .. 1 at the outer one)."""
    x = P[ids, 0] * inner_sign
    inner, outer = ids[x.argmin()], ids[x.argmax()]
    a, b = P[inner], P[outer]
    t = np.clip(((P[ids] - a)[:, :2] @ (b - a)[:2]) / ((b - a)[:2] @ (b - a)[:2]), 0, 1)
    side = (P[ids, 1] - (a[1] + t * (b[1] - a[1]))) > 0
    return side, t


def eyelid_landmarks(tr, Vh, _head_ids):
    """Our eyelid edges onto the MetaHuman's, point by point along each lid (mh_faceshapes.Transfer's wrap_landmarks)."""
    mh = tr.placed["head_lod0_mesh"]
    src, tgt = [], []
    for helper, key in (("helper-l-eye", "eyeLeft_lod0_mesh"), ("helper-r-eye", "eyeRight_lod0_mesh")):
        c_mk, r_mk = sphere(tr.V[tr.helpers[helper]])
        c_mh, r_mh = sphere(tr.placed[key])
        ours = lid_edge(Vh, c_mk, r_mk)
        theirs = lid_edge(mh, c_mh, r_mh)
        inner_sign = -np.sign(c_mk[0])  # the inner corner is towards the nose (x = 0)
        o_up, o_t = edge_param(Vh, ours, -inner_sign)
        t_up, t_t = edge_param(mh, theirs, -inner_sign)
        for up in (True, False):
            mine, other = ours[o_up == up], theirs[t_up == up]
            mt, ot = o_t[o_up == up], t_t[t_up == up]
            order = np.argsort(ot)
            for i, t in zip(mine, mt):
                src.append(i)
                tgt.append([np.interp(t, ot[order], mh[other[order], k]) for k in range(3)])
    tr.lid_src = np.array(src, dtype=np.int64)
    tr.lid_tgt = np.array(tgt)
    return tr.lid_src, tr.lid_tgt


class HeadMesh(mh_faceshapes.Transfer):
    """mh_faceshapes' wrap with a wider head (down to the bottom of the neck) for the neutral shape, eyelid edges held
    to the MetaHuman's."""

    def __init__(self, dna_path, base_path, log=print):
        saved = mh_faceshapes.HEAD_ABOVE
        mh_faceshapes.HEAD_ABOVE = NECK_NONE
        try:
            super().__init__(dna_path, base_path, log=log, wrap_landmarks=eyelid_landmarks)
        finally:
            mh_faceshapes.HEAD_ABOVE = saved
        faces, bary = self.head_at
        target = self.placed["head_lod0_mesh"]
        self.on_mh = (target[faces] * bary[:, :, None]).sum(1)
        self.settle()
        self.tri_of = faces
        self.bary = bary
        y = self.V[self.head_ids, 1]
        self.weight = smoothstep((y - NECK_NONE) / (NECK_FULL - NECK_NONE))

    def settle(self, smooth=None, miss=None, rounds=4, socket=None):
        import os as _os
        smooth = float(_os.environ.get('HM_SMOOTH', 1.0)) if smooth is None else smooth
        miss = float(_os.environ.get('HM_MISS', 0.01)) if miss is None else miss
        socket = float(_os.environ.get('HM_SOCKET', 1.25)) if socket is None else socket
        """Where the plain landing spots can't be trusted, the head's own shape carried along instead. Our head is far
        coarser than MetaHuman's (a dozen points round each eye opening against a hundred), so points on folds land on
        the wrong side of them. Solved as one smooth field of moves over our head (a Laplacian term) pulled towards
        the landing spots by how much each is trusted:
        - eyelid edges: held to the MetaHuman's (the wrap's landmarks), strongly;
        - the eye sockets' lining and inner lids (facing the eyeball, hidden behind it): not trusted, carried along,
          then kept just outside the MetaHuman's eyeball;
        - the ears: not trusted (their folds can't be matched point to point), our own ear carried to where the head
          now is;
        - anything else whose landing spot strays more than miss (decimetres) from the smooth field: not trusted
          (folds of the nostrils, lip corners)."""
        import scipy.sparse as sp
        import scipy.sparse.linalg as spl
        V0 = self.V[self.head_ids]
        F = self.head_faces
        n = len(V0)
        rows = np.concatenate([F[:, 0], F[:, 1], F[:, 2], F[:, 1], F[:, 2], F[:, 0]])
        cols = np.concatenate([F[:, 1], F[:, 2], F[:, 0], F[:, 0], F[:, 1], F[:, 2]])
        A = sp.coo_matrix((np.ones(len(rows)), (rows, cols)), shape=(n, n)).tocsr()
        A.data[:] = 1.0
        L = sp.eye(n) - sp.diags(1.0 / np.asarray(A.sum(1)).ravel()) @ A
        LtL = (L.T @ L).tocsr()
        want = self.on_mh - V0
        base = np.ones(n)
        normals = self.trimesh.Trimesh(V0, F, process=False).vertex_normals
        self.eyes = []
        hidden = np.zeros(n, bool)
        for helper, key in (("helper-l-eye", "eyeLeft_lod0_mesh"), ("helper-r-eye", "eyeRight_lod0_mesh")):
            c_mk, r_mk = sphere(self.V[self.helpers[helper]])
            c_mh, r_mh = sphere(self.placed[key])
            self.eyes.append((helper, c_mk, r_mk, c_mh, r_mh))
            to_eye = c_mk - V0
            dist = np.linalg.norm(to_eye, axis=1)
            hidden |= (dist < socket * r_mk) & (np.einsum("ij,ij->i", normals, to_eye) > 0)
        base[hidden] = 0.0
        x = np.abs(V0[:, 0])
        tip = np.abs(V0[np.argsort(-x)[:20]]).mean(0)
        ear = np.linalg.norm(np.stack([x - tip[0], V0[:, 1] - tip[1], V0[:, 2] - tip[2]], 1), axis=1)
        base *= np.clip((ear - 0.3) / 0.12, 0.0, 1.0)
        held = getattr(self, "lid_src", np.zeros(0, np.int64))
        want[held] = self.lid_tgt - V0[held]
        base[held] = 10.0
        conf = base.copy()
        for _ in range(rounds):
            M = (sp.diags(conf) + smooth * LtL).tocsc()
            solve = spl.factorized(M)
            d = np.stack([solve(conf * want[:, k]) for k in range(3)], axis=1)
            stray = np.linalg.norm(d - want, axis=1) > miss
            conf = np.where(base > 1.0, base, base * np.where(stray, 0.02, 1.0))
        P = V0 + d
        # The hidden socket points onto the eyeball's surface (just outside it) and out of the opening: never nearer
        # the eye's forward axis than the MetaHuman's lid edge in their direction, so none shows between the lids.
        mh = self.placed["head_lod0_mesh"]
        for _helper, _c_mk, _r_mk, c_mh, r_mh in self.eyes:
            edge = lid_edge(mh, c_mh, r_mh)
            rel_e = mh[edge] - c_mh
            az_e = np.arctan2(rel_e[:, 1], rel_e[:, 0])
            pol_e = np.arctan2(np.hypot(rel_e[:, 0], rel_e[:, 1]), rel_e[:, 2])
            order = np.argsort(az_e)
            near_eye = hidden & (np.linalg.norm(P - c_mh, axis=1) < 2.0 * r_mh)
            rel = P[near_eye] - c_mh
            az = np.arctan2(rel[:, 1], rel[:, 0])
            pol = np.arctan2(np.hypot(rel[:, 0], rel[:, 1]), rel[:, 2])
            least = np.interp(az, az_e[order], pol_e[order], period=2 * np.pi) + 0.08
            pol = np.maximum(pol, least)
            dist = np.maximum(np.linalg.norm(rel, axis=1), 1.03 * r_mh)
            P[near_eye] = c_mh + np.stack([np.sin(pol) * np.cos(az), np.sin(pol) * np.sin(az), np.cos(pol)], 1) * dist[:, None]
        self.log(f"[mh_headmesh] settled: {int(hidden.sum())} hidden socket points, {int((base == 0).sum())} untrusted, "
                 f"{int(stray.sum())} stray landing spots, {len(held)} lid edge points held")
        self.on_mh = P

    def move(self):
        """Every base vertex's move (decimetres) onto the MetaHuman head, faded down the neck."""
        out = np.zeros_like(self.V)
        out[self.head_ids] = (self.on_mh - self.V[self.head_ids]) * self.weight[:, None]
        for ids, nearest in self.lash:
            out[ids] = out[self.head_ids[nearest]]
        # Our eyeballs are bigger than a MetaHuman's (radius about 1.5 cm against 1.26): shrunk to its size about their
        # own centres, so its lids close round them.
        for helper, c_mk, r_mk, _c_mh, r_mh in self.eyes:
            ids = self.helpers[helper]
            out[ids] = (self.V[ids] - c_mk) * (r_mh / r_mk - 1.0)
        hair = self.helpers.get("helper-hair", np.zeros(0, int))
        if len(hair):
            from scipy.spatial import cKDTree
            hair = hair[self.V[hair, 1] > NECK_NONE]  # the hair shell over the scalp; long hair's below the neck stays
            near = cKDTree(self.V[self.head_ids]).query(self.V[hair])[1]
            out[hair] = out[self.head_ids[near]]
        return out


def write_place(path, hm, move, name):
    """Absolute places of every moved vertex in the base mesh's space, and the landmark groups to line them up by."""
    moved = np.where(np.linalg.norm(move, axis=1) > 1e-5)[0]
    weight = np.zeros(len(hm.V))
    weight[hm.head_ids] = hm.weight
    for ids, nearest in hm.lash:
        weight[ids] = hm.weight[nearest]
    hair = hm.helpers.get("helper-hair", np.zeros(0, int))
    weight[hair[hm.V[hair, 1] > NECK_NONE]] = 1.0
    for helper, *_ in hm.eyes:
        weight[hm.helpers[helper]] = 1.0
    moved = moved[weight[moved] > 1e-6]
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(f"# MetaHuman head ({name}) placed on MakeHuman's base mesh, made by tools/makehuman/mh_headmesh.py\n")
        for g in LANDMARK_GROUPS:
            ids = hm.helpers[g]
            f.write(f"landmark {g} {hm.V[ids].mean(0)[0]:.5f} {hm.V[ids].mean(0)[1]:.5f} {hm.V[ids].mean(0)[2]:.5f} "
                    + " ".join(str(i) for i in ids) + "\n")
        for i in moved:
            p = hm.V[i] + move[i] / weight[i]
            f.write(f"{i} {p[0]:.5f} {p[1]:.5f} {p[2]:.5f} {weight[i]:.4f}\n")
    return len(moved)


def read_place(path):
    """(landmarks {group: (mean, ids)}, ids, places, weights) from a .place file."""
    landmarks, ids, places, weights = {}, [], [], []
    for line in open(path, encoding="utf-8"):
        if line.startswith("#") or not line.strip():
            continue
        parts = line.split()
        if parts[0] == "landmark":
            landmarks[parts[1]] = (np.array([float(x) for x in parts[2:5]]), np.array([int(x) for x in parts[5:]]))
        else:
            ids.append(int(parts[0]))
            places.append([float(x) for x in parts[1:4]])
            weights.append(float(parts[4]))
    return landmarks, np.array(ids, dtype=np.int64), np.array(places), np.array(weights)


def place_on(current, place_file):
    """The move (in current's own space and units) that puts a built base's head where the .place file says, lined up
    on that base's own eyes and teeth. current: every base mesh vertex as the base is now (any axes, any units)."""
    landmarks, ids, places, weights = read_place(place_file)
    src = np.array([landmarks[g][0] for g in LANDMARK_GROUPS])
    dst = np.array([current[landmarks[g][1]].mean(0) for g in LANDMARK_GROUPS])
    s, R, t = mh_faceshapes.similarity(src, dst)
    there = (s * (R @ places.T)).T + t
    move = np.zeros_like(current)
    move[ids] = (there - current[ids]) * weights[:, None]
    return move, s, R


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dna", required=True)
    ap.add_argument("--base", required=True)
    ap.add_argument("--name", required=True, help="ada, taro, ...: the file names (mh_export's {mhmesh}/<name>)")
    ap.add_argument("--out", default=os.path.join(REPO, "assets", "mh_headmesh"))
    ap.add_argument("--sheet", help="also draw our head, our head as the MetaHuman, and the MetaHuman (needs matplotlib)")
    args = ap.parse_args(argv)
    hm = HeadMesh(args.dna, args.base)
    move = hm.move()
    os.makedirs(args.out, exist_ok=True)
    n = write_place(os.path.join(args.out, args.name + ".place"), hm, move, args.name)
    mh_faceshapes.write_target(os.path.join(args.out, args.name + ".target"), move, eps=1e-5)
    d = np.linalg.norm(move, axis=1)
    print(f"[mh_headmesh] {args.name}: {n} vertices moved, largest {d.max() * 10:.2f} cm, mean on the head "
          f"{d[hm.head_ids][hm.weight > 0.99].mean() * 10:.2f} cm")
    if args.sheet:
        sheet(hm, move, args.sheet, args.name)
    return 0


def _draw(ax, P, T, view, title):
    from matplotlib.collections import PolyCollection
    if view == "side":
        P = P[:, [2, 1, 0]] * np.array([1, 1, -1])
    tri = P[T]
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
    keep = n[:, 2] > 0
    order = np.argsort(tri[:, :, 2].mean(1))
    order = order[keep[order]]
    light = np.array([0.3, 0.5, 0.8]) / np.linalg.norm([0.3, 0.5, 0.8])
    shade = (np.clip(n[order] @ light, 0, 1) * 0.75 + 0.25)[:, None] * np.array([0.86, 0.7, 0.6])
    ax.add_collection(PolyCollection(tri[order][:, :, :2], facecolors=shade, edgecolors="none"))
    c = P[np.unique(T)].mean(0)
    ax.set_xlim(c[0] - 0.9, c[0] + 0.9)
    ax.set_ylim(5.6, 8.0)
    ax.set_aspect("equal")
    ax.axis("off")
    ax.set_title(title, fontsize=9)


def sheet(hm, move, path, name):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    T = hm.body_tris[np.isin(hm.body_tris, hm.head_ids).all(1)]
    mh = hm.placed["head_lod0_mesh"]
    mhT = hm.dna.meshes["head_lod0_mesh"]["tris"]
    fig, axs = plt.subplots(2, 3, figsize=(10, 8))
    for r, view in enumerate(("front", "side")):
        _draw(axs[r, 0], hm.V, T, view, f"MakeHuman head ({view})")
        _draw(axs[r, 1], hm.V + move, T, view, f"our head as {name} ({view})")
        _draw(axs[r, 2], mh, mhT, view, f"{name} itself ({view})")
    plt.tight_layout()
    plt.savefig(path, dpi=90)


if __name__ == "__main__":
    sys.exit(main())
