"""Real people's faces as shapes on our heads (docs/design/photoreal-people.md "Faces of real people").

Until now every person was one head bent by sliders, so they all looked related. USC ICT's FaceKit (MIT licence) holds what
light stage scans of some 200 real people have in common and how they differ: a middle face and 100 ways to differ from it,
the biggest first, each already scaled so that real people lie about -2 to 2 along it. This lays those differences on
MakeHuman's base mesh as MakeHuman target files, assets/people_faces/<nn>.target.gz: any mix of them, one number each,
is a face whose bones, nose, lids and jaw go together the way they do in people. The game keeps its own head mesh, so
the face controls, hair, clothes, teeth and mocap all still fit.

    git clone --depth 1 https://github.com/USC-ICT/ICT-FaceKit <folder>
    python tools/makehuman/people_faces.py --kit <folder> --base <MakeHuman's 3dobjs/base.npz> [--count 24]

How (once, here; not in the game):
1. The middle scan is lined up on our head by the eyes, nose, mouth and chin, and our head is wrapped onto it (non-rigid
   ICP) so every vertex finds its place on the scans.
2. Each difference is read at those places. What only moves, turns or sizes the whole head is taken out: height and the
   body builds do that.
3. It fades out over the skull above the hairline, behind the ears and down the neck, so hair, hats and collars sit as
   before. Eyes and teeth keep their shape and ride along with the lids and the jaw.
"""
import argparse
import gzip
import os

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(REPO, "assets", "people_faces")
KIT_FACE = 9409              # the kit's face vertices come first, then head and neck up to KIT_SKIN (its README)
KIT_SKIN = 11248
KIT_SKIN_FACES = 11144
KIT_EYES = ((21451, 23021), (23021, 24591))   # the person's left eyeball, the right one
KIT_LOWER_TEETH = (19247, 21451)
KIT_UPPER_TEETH = (17039, 19247)
# The kit's own marks: mouth corners, eye corners (outer and inner) left and right.
KIT_MARKS = {"mouth_l": 6213, "mouth_r": 5708, "eye_out_l": 3721, "eye_in_l": 3742, "eye_in_r": 1528, "eye_out_r": 1507}


def similarity(a, b):
    """Scale, rotation, translation taking points a onto b (Umeyama)."""
    ma, mb = a.mean(0), b.mean(0)
    u, s, vt = np.linalg.svd((b - mb).T @ (a - ma))
    d = np.eye(3)
    d[2, 2] = np.sign(np.linalg.det(u @ vt))
    r = u @ d @ vt
    k = (s * np.diag(d)).sum() / ((a - ma) ** 2).sum()
    return k, r, mb - k * r @ ma


def profile_marks(v, eyes):
    """The face's own marks down the middle, from its outline: nose root and tip, under the nose, the lips' fronts and the
    chin. v: skin vertices in cm, x to the person's left, y up, z ahead. eyes: the two eyeballs' middles."""
    eye_y, eye_z = eyes[:, 1].mean(), eyes[:, 2].mean()
    middle = np.flatnonzero((np.abs(v[:, 0]) < 0.25) & (v[:, 2] > eye_z) & (v[:, 1] < eye_y + 3) & (v[:, 1] > eye_y - 13))
    # The outline: at each height the point furthest ahead.
    heights = np.arange(eye_y - 12.5, eye_y + 2.6, 0.1)
    order = middle[np.argsort(v[middle, 1])]
    ahead = np.array([v[order[np.abs(v[order, 1] - h) < 0.35], 2].max(initial=-1e9) for h in heights])

    def pick(low, high, way):
        inside = (heights >= low) & (heights <= high) & (ahead > -1e8)
        h = heights[inside][np.argmax(way * ahead[inside])]
        near = middle[np.abs(v[middle, 1] - h) < 0.4]
        return near[np.argmax(v[near, 2] - 0.6 * np.abs(v[near, 1] - h) - 2 * np.abs(v[near, 0]))]

    tip = pick(eye_y - 6, eye_y - 1.5, 1)
    root = pick(eye_y - 1.0, eye_y + 1.5, -1)
    under = pick(v[tip, 1] - 2.6, v[tip, 1] - 0.6, -1)
    chin = pick(v[tip, 1] - 9.0, v[tip, 1] - 6.0, 1)
    return {"nose_tip": tip, "nose_root": root, "under_nose": under, "chin": chin}


def eye_corners(v, eyes):
    """Each eye's corners: where the lid's edge, the skin that lies on the front of the ball, ends to either side."""
    out = {}
    for side, eye in zip("lr", eyes):
        sign = 1 if side == "l" else -1
        away = np.linalg.norm(v - eye, axis=1)
        ahead = v[:, 2] - eye[2]
        lid = np.flatnonzero((away < np.percentile(away[np.argsort(away)[:60]], 60) + 0.12) & (ahead > 0.15))
        x = (v[lid, 0] - eye[0]) * sign
        out["eye_out_" + side] = lid[np.argmax(x)]
        out["eye_in_" + side] = lid[np.argmin(x)]
    return out


def mouth_corners(v, jaw):
    """The mouth's corners: the ends of the seam where points that touch part when the jaw opens (jaw: that move, cm)."""
    from scipy.spatial import cKDTree
    pairs = cKDTree(v).query_pairs(0.45, output_type="ndarray")
    seam = np.unique(pairs[np.linalg.norm(jaw[pairs[:, 0]] - jaw[pairs[:, 1]], axis=1) > 0.45])
    # Only its front: inside the mouth the cheeks part too.
    front = seam[v[seam, 2] > np.percentile(v[seam, 2], 55)]
    return {"mouth_l": front[np.argmax(v[front, 0])], "mouth_r": front[np.argmin(v[front, 0])]}


def smooth_step(x, low, high):
    t = np.clip((x - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


class Kit:
    """The scans: the middle face and how people differ from it (cm)."""

    def __init__(self, folder, count):
        model = os.path.join(folder, "FaceXModel")

        def points(name):
            with open(os.path.join(model, name)) as f:
                return np.array([line.split()[1:4] for line in f if line.startswith("v ")], dtype=float)

        self.rest = points("generic_neutral_mesh.obj")
        faces = []
        with open(os.path.join(model, "generic_neutral_mesh.obj")) as f:
            for line in f:
                if line.startswith("f "):
                    faces.append([int(t.split("/")[0]) - 1 for t in line.split()[1:]])
        self.tris = np.array([(q[0], q[k], q[k + 1]) for q in faces[:KIT_SKIN_FACES] for k in range(1, len(q) - 1)])
        self.ways = np.stack([points(f"identity{i:03d}.obj") for i in range(count)]) - self.rest
        self.eyes = np.array([self.rest[a:b].mean(0) for a, b in KIT_EYES])
        # Taken out of each way: moving, turning and sizing the whole head, as seen by its face.
        face = self.rest[:KIT_FACE]
        for i in range(count):
            k, r, t = similarity(face + self.ways[i, :KIT_FACE], face)
            self.ways[i] = (k * (r @ (self.rest + self.ways[i]).T)).T + t - self.rest


class Fit:
    """Our head laid on the scans. v: every vertex of ours (cm, x to the person's left, y up, z ahead), tris: its skin,
    eyes: the eyeballs' middles, jaw: every vertex's move as the jaw opens."""

    def __init__(self, kit, v, tris, eyes, jaw, log=print):
        import trimesh
        from scipy.spatial import cKDTree
        self.kit = kit
        used = np.unique(tris)
        head = np.zeros(len(v), bool)
        head[used[v[used, 1] > eyes[:, 1].mean() - 15]] = True
        skin = tris[head[tris].all(1)]
        self.ids = np.unique(skin)
        to_head = -np.ones(len(v), int)
        to_head[self.ids] = np.arange(len(self.ids))
        ours = v[self.ids]
        marks = {**profile_marks(ours, eyes), **eye_corners(ours, eyes), **mouth_corners(ours, jaw[self.ids])}
        theirs = {**profile_marks(kit.rest[:KIT_FACE], kit.eyes), **KIT_MARKS}
        names = sorted(marks)
        self.marks = {n: self.ids[marks[n]] for n in names}
        k, r, t = similarity(np.vstack([kit.rest[[theirs[n] for n in names]], kit.eyes]), np.vstack([ours[[marks[n] for n in names]], eyes]))
        self.scale, self.turn = k, r
        placed = (k * (r @ kit.rest.T)).T + t
        miss = np.linalg.norm(placed[[theirs[n] for n in names]] - ours[[marks[n] for n in names]], axis=1)
        log("lined up: scale %.3f, marks off by (cm) " % k + ", ".join(f"{n} {m:.2f}" for n, m in zip(names, miss)))
        source = trimesh.Trimesh(ours, to_head[skin], process=False)
        target = trimesh.Trimesh(placed[:KIT_SKIN], kit.tris[(kit.tris < KIT_SKIN).all(1)], process=False)
        wrapped = trimesh.registration.nricp_amberg(
            source, target, source_landmarks=np.array([marks[n] for n in names]), target_positions=placed[[theirs[n] for n in names]],
            steps=[[0.05, 3, 0.5, 8], [0.02, 3, 0.5, 8], [0.007, 3, 0.5, 8], [0.003, 3, 0.3, 6]], distance_threshold=0.1)
        normals = trimesh.Trimesh(wrapped, to_head[skin], process=False).vertex_normals
        # The nearest place on the scan whose skin faces the same way: the upper lip on the upper lip, not on the lower.
        near = cKDTree(target.triangles_center).query(wrapped, k=40)[1]
        spots = trimesh.triangles.closest_point(target.triangles[near.ravel()], np.repeat(wrapped, 40, axis=0)).reshape(len(wrapped), 40, 3)
        gap = np.linalg.norm(spots - wrapped[:, None], axis=2)
        best = (gap + 1e3 * (np.einsum("nkj,nj->nk", target.face_normals[near], normals) < 0.3)).argmin(1)
        rows = np.arange(len(wrapped))
        tri = near[rows, best]
        self.corners = target.faces[tri]
        self.weights = trimesh.triangles.points_to_barycentric(target.triangles[tri], spots[rows, best])
        self.wrapped, self.off = wrapped, gap[rows, best]
        log(f"wrapped {len(ours)} vertices; from the scan's skin: half within {np.median(self.off) * 10:.2f} mm, 95% within {np.percentile(self.off, 95) * 10:.2f} mm")
        # Where a face differs: all of it from the hairline to under the jaw, none of the skull, the ears' backs or the neck.
        eye_y, eye_z = eyes[:, 1].mean(), eyes[:, 2].mean()
        chin = ours[marks["chin"]]
        up = 1 - smooth_step(ours[:, 1], eye_y + 4.0, eye_y + 9.0)
        back = smooth_step(ours[:, 2], eye_z - 11.0, eye_z - 5.0)
        # Under the jaw it lets go along the neck: further down the further back.
        floor = chin[1] - 2.0 + 0.25 * np.clip(chin[2] - ours[:, 2], 0, 12)
        down = smooth_step(ours[:, 1], floor - 3.5, floor + 0.5)
        self.share = up * back * down
        lap = trimesh.graph.vertex_adjacency_graph(source)
        import networkx
        import scipy.sparse as sparse
        near_by = networkx.to_scipy_sparse_array(lap, nodelist=range(len(ours)), format="csr", dtype=float)
        self.average = sparse.diags(1 / np.maximum(np.asarray(near_by.sum(1)).ravel(), 1)) @ near_by
        self.tree = cKDTree(ours)
        self.count = len(v)

    def skin(self, way):
        """How far the skin (self.ids) moves for a way to differ (cm)."""
        move = (way[self.corners] * self.weights[:, :, None]).sum(1) * self.scale @ self.turn.T
        for _ in range(4):   # single stray points on the scans' lids and nostrils
            move = 0.5 * move + 0.5 * (self.average @ move)
        return move * self.share[:, None]

    def eye(self, way, side):
        a, b = KIT_EYES[side]
        return way[a:b].mean(0) * self.scale @ self.turn.T

    def teeth(self, way, upper):
        a, b = KIT_UPPER_TEETH if upper else KIT_LOWER_TEETH
        return way[a:b].mean(0) * self.scale @ self.turn.T


def base_mesh(path):
    """MakeHuman's base mesh: vertices, and each group's faces."""
    data = np.load(path)
    names, starts = data["fgstr"].tobytes(), list(data["fgidx"])
    names = [names[a:b].decode() for a, b in zip(starts, starts[1:] + [len(names)])]
    return data["coord"].astype(float), {n: data["fvert"][data["group"] == i].astype(int) for i, n in enumerate(names)}


def read_target(path, count):
    out = np.zeros((count, 3))
    with open(path, encoding="utf-8") as f:
        for line in f:
            if line[0] != "#" and line.strip():
                n, x, y, z = line.split()
                out[int(n)] = float(x), float(y), float(z)
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--kit", required=True)
    parser.add_argument("--base", required=True)
    parser.add_argument("--count", type=int, default=24)
    parser.add_argument("--out", default=OUT)
    args = parser.parse_args()
    kit = Kit(args.kit, args.count)
    v, groups = base_mesh(args.base)
    v = v * 10  # decimetres
    skin = groups["body"]
    tris = np.vstack([skin[:, [0, 1, 2]], skin[:, [0, 2, 3]]])
    tris = tris[(tris[:, 0] != tris[:, 1]) & (tris[:, 1] != tris[:, 2]) & (tris[:, 0] != tris[:, 2])]
    part = {n: np.unique(f) for n, f in groups.items()}
    eyes = np.array([v[part["helper-l-eye"]].mean(0), v[part["helper-r-eye"]].mean(0)])
    jaw = read_target(os.path.join(REPO, "assets", "mh_faceshapes", "jawOpen.target"), len(v)) * 10
    fit = Fit(kit, v, tris, eyes, jaw)
    os.makedirs(args.out, exist_ok=True)
    lashes = np.concatenate([ids for n, ids in part.items() if "eyelash" in n])
    lid = fit.tree.query(v[lashes])[1]
    for i, way in enumerate(kit.ways):
        move = np.zeros_like(v)
        skin_move = fit.skin(way)
        move[fit.ids] = skin_move
        move[lashes] = skin_move[lid]
        for side, name in enumerate(("helper-l-eye", "helper-r-eye")):
            move[part[name]] = fit.eye(way, side)
        move[part["helper-upper-teeth"]] = fit.teeth(way, True)
        move[np.concatenate([part["helper-lower-teeth"], part["helper-tongue"]])] = fit.teeth(way, False)
        moved = np.flatnonzero(np.linalg.norm(move, axis=1) > 0.004)
        text = "# How real people's faces differ, way %d, on MakeHuman's base mesh (tools/makehuman/people_faces.py)\n" % i
        text += "# From ICT-FaceKit, MIT licence, Copyright (c) 2020 USC Institute for Creative Technologies\n"
        text += "".join("%d %.4f %.4f %.4f\n" % (n, *(move[n] / 10)) for n in moved)
        path = os.path.join(args.out, f"{i:02d}.target.gz")
        with open(path, "wb") as f:   # no date in it: the same file every time
            with gzip.GzipFile(fileobj=f, mode="wb", mtime=0, filename="") as z:
                z.write(text.encode())
        print(f"{i:02d}: {len(moved)} vertices, most {np.linalg.norm(move, axis=1).max():.2f} cm")


if __name__ == "__main__":
    main()
