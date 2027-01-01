"""MetaHuman's face shapes on our MakeHuman head (docs/design/faces-mocap.md, "MetaHuman face shapes"; sneed 2026-12-04:
"do the proof ... dont lose what we got"): each of ARKit's shapes as MetaHuman's own face rig makes it, copied onto
MakeHuman's base mesh as a MakeHuman target file, assets/mh_faceshapes/<curve>.target. creator.json builds a morph
Face_MH_<curve> from each (beside the faceunits Face_AK_<curve>); the game drives those instead when a person has
"MetaHuman face shapes" ticked. Our own head mesh stays: only how it moves changes, so it always fits the skull.

    python tools/makehuman/mh_faceshapes.py --dna Ada.dna --base base.obj [--out assets/mh_faceshapes] [--sheet sheet.png]

--dna: a MetaHuman DNA file, format 2.1 (Epic's MetaHuman-DNA-Calibration repository, data/dna_files/Ada.dna; MetaHuman
       licence: for use in Unreal Engine projects, which this is). Not in Git (73 MB).
--base: MakeHuman's base mesh, makehuman/data/3dobjs/base.obj (CC0; the MakeHuman repository on GitHub).

How (a "wrap" transfer, done once here, not in the game):
1. MetaHuman's rig is evaluated for each ARKit shape: the raw face controls MetaHuman's own ARKit mapping pose asset sets
   for it (assets/face_mocap/mh_arkit_pose.json, from the MetaHumanDump commandlet), through the rig's joints,
   corrective expressions and blend shapes (mh_dna.py), giving the moved head, teeth and eyes.
2. The MetaHuman head is lined up on ours by the eye centres and the teeth (scale and turn), then our head is wrapped
   onto MetaHuman's surface (non-rigid ICP, trimesh's nricp_amberg) so every one of our vertices finds its place on the
   MetaHuman face: lips on lips, lids on lids.
3. Each of our vertices takes the MetaHuman move at its place (barycentric), turned and scaled into our space. Our teeth,
   tongue and eye helper vertices take the move of the nearest point on MetaHuman's teeth and eyes; the eyelash helpers
   follow the lid they sit on; joint markers never move (the skeleton is fitted to the neutral face).
The result is a delta on the base mesh, so like any MakeHuman target it adds on top of every face's own shape morphs.
"""
import argparse
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, ".."))
import mh_dna  # noqa: E402
from face_mocap import ARKIT  # noqa: E402

POSES = os.path.join(REPO, "assets", "face_mocap", "mh_arkit_pose.json")
HEAD_ABOVE = 6.1   # MakeHuman base units (decimetres): the head and upper neck, what the wrap covers
FADE = (6.1, 6.4)  # the move fades in over the neck so the cut never shows


def load_base(path):
    verts, faces = [], []
    group = None
    for line in open(path, encoding="utf-8", errors="ignore"):
        if line.startswith("v "):
            verts.append([float(x) for x in line.split()[1:4]])
        elif line.startswith("g "):
            group = line.split()[1]
        elif line.startswith("f "):
            faces.append((group, [int(t.split("/")[0]) - 1 for t in line.split()[1:]]))
    V = np.array(verts)
    groups = {}
    for g, f in faces:
        groups.setdefault(g, []).append(f)
    return V, groups


def triangles(polys):
    out = []
    for f in polys:
        for k in range(1, len(f) - 1):
            out.append((f[0], f[k], f[k + 1]))
    return np.array(out, dtype=np.int64)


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


def raw_controls(dna, pose):
    raw = np.zeros(len(dna.raw_names))
    index = dna.raw_index()
    for name, value in pose.items():
        key = "CTRL_expressions." + name
        if key in index:
            raw[index[key]] = value
    return raw


class Transfer:
    def __init__(self, dna_path, base_path, log=print, wrap_landmarks=None):
        """wrap_landmarks: optional (self, head vertices, head_ids) -> (indices into head vertices, their places on the
        MetaHuman), points the wrap must take (mh_headmesh.py's eyelid edges)."""
        import trimesh
        self.trimesh = trimesh
        self.log = log
        self.dna = mh_dna.Dna(dna_path, meshes=["head_lod0", "teeth_lod0", "eyeLeft_lod0", "eyeRight_lod0"])
        self.V, groups = load_base(base_path)
        self.body_tris = triangles(groups["body"])
        helper = lambda g: np.unique(np.concatenate([np.array(f) for f in groups.get(g, [])])) if g in groups else np.zeros(0, int)
        self.helpers = {g: helper(g) for g in groups if g.startswith("helper-")}
        # Line MetaHuman (centimetres) up on MakeHuman (decimetres) by the eye centres and the teeth.
        m = self.dna.meshes
        src = np.array([m["eyeLeft_lod0_mesh"]["pos"].mean(0), m["eyeRight_lod0_mesh"]["pos"].mean(0), m["teeth_lod0_mesh"]["pos"].mean(0)]) * 0.1
        dst = np.array([self.V[self.helpers["helper-l-eye"]].mean(0), self.V[self.helpers["helper-r-eye"]].mean(0),
                        self.V[np.concatenate([self.helpers["helper-upper-teeth"], self.helpers["helper-lower-teeth"]])].mean(0)])
        self.s, self.R, self.t = similarity(src, dst)
        log(f"[mh_faceshapes] MetaHuman lined up: scale {self.s:.4f}, turn {np.degrees(np.arccos(np.clip((np.trace(self.R) - 1) / 2, -1, 1))):.2f} deg")
        self.zero = np.zeros(len(self.dna.raw_names))
        self.rest = {k: self.dna.pose_mesh(k, self.zero) for k in m}
        self.placed = {k: self.to_mk(self.rest[k]) for k in m}
        # Wrap our head onto MetaHuman's.
        used = np.unique(self.body_tris)
        head = np.zeros(len(self.V), bool)
        head[used[self.V[used, 1] > HEAD_ABOVE]] = True
        ft = self.body_tris[head[self.body_tris].all(1)]
        self.head_ids = np.unique(ft)
        remap = -np.ones(len(self.V), int)
        remap[self.head_ids] = np.arange(len(self.head_ids))
        source = trimesh.Trimesh(self.V[self.head_ids], remap[ft], process=False)
        target = trimesh.Trimesh(self.placed["head_lod0_mesh"], m["head_lod0_mesh"]["tris"], process=False)
        marks = {}
        if wrap_landmarks is not None:
            src_ids, tgt = wrap_landmarks(self, self.V[self.head_ids], self.head_ids)
            marks = dict(source_landmarks=np.asarray(src_ids), target_positions=np.asarray(tgt))
        wrapped = trimesh.registration.nricp_amberg(source, target, steps=[[0.02, 3, 0.5, 10], [0.007, 3, 0.5, 10], [0.002, 3, 0.5, 10]],
                                                    distance_threshold=0.15, **marks)
        # Normals on the wrapped head (our own triangles, at their wrapped places), so each vertex lands on MetaHuman's
        # surface facing the same way: the underside of our upper lip on MetaHuman's upper lip, not the lower one it
        # touches (sneed 2026-12-10: with the mouth open the lips stayed joined by a web of skin, inner lip vertices
        # having taken a blend of both lips' moves).
        wrapped_normals = trimesh.Trimesh(wrapped, remap[ft], process=False).vertex_normals
        self.wrapped = wrapped
        self.head_faces = remap[ft]
        self.head_at = self.locate(target, wrapped, wrapped_normals)
        log(f"[mh_faceshapes] wrapped {len(self.head_ids)} head vertices, furthest move {np.linalg.norm(wrapped - self.V[self.head_ids], axis=1).max() * 10:.1f} cm")
        # Helpers: teeth and tongue on MetaHuman's teeth, eyes on its eyes, eyelashes on the lid (nearest head vertex).
        self.helper_at = []
        teeth = trimesh.Trimesh(self.placed["teeth_lod0_mesh"], m["teeth_lod0_mesh"]["tris"], process=False)
        for g, mesh in (("helper-upper-teeth", teeth), ("helper-lower-teeth", teeth), ("helper-tongue", teeth)):
            ids = self.helpers.get(g, np.zeros(0, int))
            if len(ids):
                self.helper_at.append(("teeth_lod0_mesh", ids, self.locate(mesh, self.V[ids])))
        for g, key in (("helper-l-eye", "eyeLeft_lod0_mesh"), ("helper-r-eye", "eyeRight_lod0_mesh")):
            ids = self.helpers.get(g, np.zeros(0, int))
            eye = trimesh.Trimesh(self.placed[key], m[key]["tris"], process=False)
            if len(ids):
                self.helper_at.append((key, ids, self.locate(eye, self.V[ids])))
        from scipy.spatial import cKDTree
        tree = cKDTree(self.V[self.head_ids])
        self.lash = []
        for g, ids in self.helpers.items():
            if "eyelash" in g and len(ids):
                self.lash.append((ids, tree.query(self.V[ids])[1]))
        y = self.V[self.head_ids, 1]
        self.fade = np.clip((y - FADE[0]) / (FADE[1] - FADE[0]), 0.0, 1.0)

    def to_mk(self, cm):
        return (self.s * (self.R @ (cm * 0.1).T)).T + self.t

    def locate(self, mesh, points, normals=None, candidates=48, facing=0.3):
        """Where each point lands on mesh: (the triangle's vertices, barycentric weights). With normals, the nearest point
        on a triangle facing within acos(facing) of the point's own normal (among the `candidates` triangles nearest to
        it; the plain nearest when none of them faces its way)."""
        if normals is None:
            cp, _dist, tri = self.trimesh.proximity.closest_point(mesh, points)
        else:
            from scipy.spatial import cKDTree
            k = min(candidates, len(mesh.faces))
            _d, near = cKDTree(mesh.triangles_center).query(points, k=k)
            n = len(points)
            flat = near.reshape(-1)
            cps = self.trimesh.triangles.closest_point(mesh.triangles[flat], np.repeat(points, k, axis=0)).reshape(n, k, 3)
            dist = np.linalg.norm(cps - points[:, None, :], axis=2)
            agree = np.einsum("nkj,nj->nk", mesh.face_normals[near], normals) >= facing
            score = np.where(agree, dist, dist + 1e3)
            best = score.argmin(axis=1)
            tri = near[np.arange(n), best]
            cp = cps[np.arange(n), best]
        bary = self.trimesh.triangles.points_to_barycentric(mesh.triangles[tri], cp)
        return mesh.faces[tri], bary

    def delta(self, pose):
        """The move of every base mesh vertex (decimetres) for one pose (raw control values by name)."""
        return self.delta_x(self.dna.inputs(raw_controls(self.dna, pose)))

    def delta_x(self, x):
        """The same for RigLogic's input vector x (raw controls then corrective expressions, mh_dna.Dna.inputs)."""
        out = np.zeros_like(self.V)
        moved = {k: self.dna.pose_mesh_x(k, x) for k in self.rest}
        dl = {k: (moved[k] - self.rest[k]) * 0.1 * self.s @ self.R.T for k in moved}
        faces, bary = self.head_at
        out[self.head_ids] = (dl["head_lod0_mesh"][faces] * bary[:, :, None]).sum(1) * self.fade[:, None]
        for key, ids, (f, b) in self.helper_at:
            out[ids] = (dl[key][f] * b[:, :, None]).sum(1)
        for ids, nearest in self.lash:
            out[ids] = out[self.head_ids[nearest]]
        return out


def write_target(path, delta, eps=2e-4):
    moved = np.where(np.linalg.norm(delta, axis=1) > eps)[0]
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# MetaHuman face shape on MakeHuman's base mesh, made by tools/makehuman/mh_faceshapes.py from MetaHuman's face rig\n")
        for i in moved:
            f.write(f"{i} {delta[i, 0]:.4f} {delta[i, 1]:.4f} {delta[i, 2]:.4f}\n")
    return len(moved)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dna", required=True)
    ap.add_argument("--base", required=True)
    ap.add_argument("--out", default=os.path.join(REPO, "assets", "mh_faceshapes"))
    ap.add_argument("--sheet", help="also draw a contact sheet of every shape on our head (needs matplotlib)")
    args = ap.parse_args(argv)
    with open(POSES, encoding="utf-8") as f:
        poses = json.load(f)["poses"]
    tr = Transfer(args.dna, args.base)
    os.makedirs(args.out, exist_ok=True)
    made = {}
    for curve in ARKIT:
        key = curve[0].upper() + curve[1:]
        if key not in poses:
            print(f"[mh_faceshapes] {curve}: MetaHuman's mapping has no pose; the faceunits shape stays")
            continue
        d = tr.delta(poses[key])
        if curve.startswith("eyeBlink"):
            # The eyeball gives way 0.9 mm as the lids shut, as a real one does: else it comes through the lids of big eyes.
            d[tr.helpers["helper-l-eye" if curve.endswith("Left") else "helper-r-eye"], 2] -= 0.009
        n = write_target(os.path.join(args.out, curve + ".target"), d)
        made[curve] = d
        print(f"[mh_faceshapes] {curve}: {n} vertices, largest move {np.linalg.norm(d, axis=1).max() * 10:.2f} cm")
    if args.sheet:
        sheet(tr, made, args.sheet)
    print(f"[mh_faceshapes] {len(made)} shapes -> {args.out}")
    return 0


def sheet(tr, made, path):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.collections import PolyCollection
    T = tr.body_tris[np.isin(tr.body_tris, tr.head_ids).all(1)]
    names = list(made)
    cols = 9
    rows = (len(names) + cols - 1) // cols
    fig, axs = plt.subplots(rows, cols, figsize=(cols * 2.2, rows * 2.6))
    for ax in axs.ravel():
        ax.axis("off")
    light = np.array([0.3, 0.5, 0.8]) / np.linalg.norm([0.3, 0.5, 0.8])
    for ax, name in zip(axs.ravel(), names):
        P = tr.V + made[name]
        tri = P[T]
        n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
        n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
        keep = n[:, 2] > 0
        order = np.argsort(P[T][:, :, 2].mean(1))
        order = order[keep[order]]
        shade = (np.clip(n[order] @ light, 0, 1) * 0.75 + 0.25)[:, None] * np.array([0.86, 0.7, 0.6])
        ax.add_collection(PolyCollection(P[T[order]][:, :, :2], facecolors=shade, edgecolors="none"))
        ax.set_xlim(-0.75, 0.75)
        ax.set_ylim(6.2, 7.9)
        ax.set_aspect("equal")
        ax.set_title(name, fontsize=8)
    plt.tight_layout()
    plt.savefig(path, dpi=70)


if __name__ == "__main__":
    sys.exit(main())
