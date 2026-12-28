"""Puts the mouth right in MetaHuman's face shapes on our head (assets/mh_faceshapes, assets/mh_facerig; sneed 2026-12-25,
"the meta-human mesh just made the face and old asian eyeless face", while checking the other MetaHuman boxes).

mh_faceshapes.py and mh_facerig.py give each point of our head the move of the MetaHuman point it lies on. Our two heads
are not alike inside the mouth, so there some points took the wrong one's move:

- about a fifth of our lower teeth lay on the MetaHuman's UPPER teeth and stayed up when the jaw opened: the teeth were
  drawn out into white slabs;
- the lining behind our lower lip moved apart from the lip and came out through the skin under it: a red patch below the
  mouth in a wide smile.

Here every tooth row moves as one hard piece, by the points that lay right; the tongue's misplaced points follow the others;
and the lining moves with the skin in front of it. Run once over the shapes, wherever Blender is (its ray casting finds the
lining), after mh_faceshapes.py or mh_facerig.py wrote them:

    python3 tools/makehuman/mh_mouth.py --base <mpfb>/data/3dobjs/base.obj

And hard_teeth, for the creator's body build (mh_export.py "face_targets"): MakeHuman fits the teeth between the base mesh's
upper and lower row and scales their height by the distance between the rows, so with the jaw open every tooth grew up to
14 mm longer, in every set of face shapes. A face shape only carries them now."""
import argparse
import glob
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
MOUTH = np.array([0.0, 6.6, 1.3])   # the mouth's middle on MakeHuman's base mesh (decimetres, y up, z forward)
REACH = 1.2                         # the skin round it that the lining may follow
TOP = 6.95                          # above this it is the nose
JAW_NEAR = 0.05                     # a lining point follows skin that moves with the jaw about as it does (decimetres)


def load_base(path):
    """Points, and each group's points; the body's triangles."""
    V, groups, tris, group = [], {}, [], None
    with open(path, encoding="utf-8", errors="ignore") as f:
        for line in f:
            q = line.split()
            if not q:
                continue
            if q[0] == "v":
                V.append([float(x) for x in q[1:4]])
            elif q[0] == "g":
                group = q[1]
            elif q[0] == "f":
                ids = [int(c.split("/")[0]) - 1 for c in q[1:]]
                groups.setdefault(group, set()).update(ids)
                if group == "body":
                    tris += [[ids[0], ids[k], ids[k + 1]] for k in range(1, len(ids) - 1)]
    return np.array(V), {g: np.array(sorted(s)) for g, s in groups.items()}, np.array(tris)


def read_target(path, count):
    d = np.zeros((count, 3))
    head = ""
    with open(path, encoding="utf-8") as f:
        for line in f:
            if line.startswith("#"):
                head = line
            elif line.strip():
                q = line.split()
                d[int(q[0])] = [float(x) for x in q[1:4]]
    return d, head


def write_target(path, delta, head, eps=2e-4):
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(head)
        for i in np.where(np.linalg.norm(delta, axis=1) > eps)[0]:
            f.write(f"{i} {delta[i, 0]:.4f} {delta[i, 1]:.4f} {delta[i, 2]:.4f}\n")


def hard_move(rest, moved):
    """The turn and shift (no stretch) that takes rest nearest to moved."""
    a, b = rest.mean(0), moved.mean(0)
    u, _s, vt = np.linalg.svd((rest - a).T @ (moved - b))
    turn = vt.T @ np.diag([1.0, 1.0, np.sign(np.linalg.det(vt.T @ u.T))]) @ u.T
    return turn, b - turn @ a


def placed_right(rest, jaw):
    """Which points of a hard piece moved together when the jaw opened: the biggest set one turn and shift explains."""
    good = np.linalg.norm(jaw, axis=1) > 0.5 * np.linalg.norm(jaw, axis=1).max()
    for _ in range(20):
        turn, shift = hard_move(rest[good], (rest + jaw)[good])
        off = np.linalg.norm(rest @ turn.T + shift - rest - jaw, axis=1)
        new = off < 0.02
        if new.sum() < 4 or (new == good).all():
            break
        good = new
    return good


class Mouth:
    def __init__(self, V, upper, lower, tongue, skin, lining, jaw):
        """skin: the points outside the mouth a lining point may follow; lining: how far (0 to 1) each point of V is mouth
        lining; jaw: every point's move with the jaw open."""
        self.V, self.upper, self.lower, self.tongue = V, upper, lower, tongue
        self.lower_good = lower[placed_right(V[lower], jaw[lower])]
        size = np.linalg.norm(jaw, axis=1)
        stuck = size[tongue] < 0.02
        self.tongue_bad = tongue[stuck]
        near = lambda at, ids: ids[((V[at][:, None] - V[ids][None]) ** 2).sum(2).argmin(1)]  # noqa: E731
        self.tongue_from = near(self.tongue_bad, tongue[~stuck]) if stuck.any() and not stuck.all() else self.tongue_bad
        self.lining = np.where(lining > 0.0)[0]
        self.much = lining[self.lining][:, None]
        far2 = ((V[self.lining][:, None] - V[skin][None]) ** 2).sum(2)
        # lower lining follows the lower lip's skin, not the upper lip's, which may be just as near with the mouth shut
        other = ((jaw[self.lining][:, None] - jaw[skin][None]) ** 2).sum(2) / JAW_NEAR ** 2
        pull = np.exp(-other) / (far2 + 1e-4) ** 2
        at = np.argsort(-pull, axis=1)[:, :24]
        self.follow = skin[at]
        pull = np.take_along_axis(pull, at, 1) + 1e-30
        self.pull = pull / pull.sum(1, keepdims=True)

    def fix(self, d):
        out = d.copy()
        for row, by in ((self.upper, self.upper), (self.lower, self.lower_good)):
            turn, shift = hard_move(self.V[by], (self.V + d)[by])
            out[row] = self.V[row] @ turn.T + shift - self.V[row]
        out[self.tongue_bad] = d[self.tongue_from]
        out[self.lining] = d[self.lining] * (1.0 - self.much) + np.einsum("mk,mkj->mj", self.pull, d[self.follow]) * self.much
        return out


def read_fit(path):
    """An .mhclo file's fit: each point's three base mesh points and their weights (its offsets don't move with a face)."""
    ids, weights, on = [], [], False
    with open(path, encoding="utf-8", errors="ignore") as f:
        for line in f:
            q = line.split()
            if q and q[0] == "verts":
                on = True
            elif on and q and q[0].isdigit():
                a = [float(x) for x in q]
                ids.append([int(x) for x in a[:3]] if len(a) >= 6 else [int(a[0])] * 3)
                weights.append(a[3:6] if len(a) >= 6 else [1.0, 0.0, 0.0])
            elif on and q and not q[0].startswith("#"):
                break
    return np.array(ids), np.array(weights)


def hard_teeth(rest, fit, delta):
    """The teeth (build space, rest n x 3) carried by a face target's delta on the base mesh (decimetres), not scaled."""
    from linear_morphs import TO_BUILD
    ids, weights = fit
    return rest + np.einsum("nk,nkj->nj", weights, delta[ids]) @ TO_BUILD.T


def carry_teeth(teeth, fit_path, morphs, targets, folder, log=print):
    """The base build's morphs (name -> vertices file) with the teeth of every face shape in targets ({name: [target file,
    weight]}) carried instead of stretched, as new files in folder. teeth: the Blender object."""
    from linear_morphs import read_target as dense
    n = len(teeth.data.vertices)
    rest = np.empty(n * 3, dtype=np.float32)
    teeth.data.vertices.foreach_get("co", rest)
    fit = read_fit(fit_path)
    if len(fit[0]) != n:
        raise RuntimeError(f"{fit_path} fits {len(fit[0])} points, the teeth have {n}")
    out, most = dict(morphs), 0.0
    for name, (path, weight) in targets.items():
        if name not in morphs or not isinstance(morphs[name], str):
            continue
        delta = dense(path) * weight
        if not np.abs(delta[np.unique(fit[0])]).max() > 0.0:
            continue
        data = dict(np.load(morphs[name]))
        if teeth.name not in data or data[teeth.name].size != n * 3:
            continue
        new = hard_teeth(rest.reshape(n, 3).astype(np.float64), fit, delta).astype(np.float32).reshape(-1)
        most = max(most, float(np.abs(new - data[teeth.name]).max()))
        data[teeth.name] = new
        out[name] = os.path.join(folder, name + "_teeth.npz")
        np.savez(out[name], **data)
    log(f"teeth carried, not stretched, in {sum(out[k] is not morphs[k] for k in morphs)} face shapes (by up to {most * 1000.0:.1f} mm)")
    return out


def mouth_of(base, shapes):
    import mh_headtopo
    V, groups, tris = load_base(base)
    jaw, _head = read_target(os.path.join(shapes, "jawOpen.target"), len(V))
    used = np.unique(tris)
    sky = np.ones(len(V))
    sky[used] = mh_headtopo.open_sky(V, tris, used, 96)
    if sky.min() == 1.0:
        raise RuntimeError("needs Blender's mathutils to find the mouth's lining")
    near = np.zeros(len(V), bool)
    near[used] = (np.linalg.norm(V[used] - MOUTH, axis=1) < REACH) & (V[used, 1] < TOP)
    lining = np.where(near, 1.0 - mh_headtopo.smoothstep((sky - 0.04) / 0.1), 0.0)
    return Mouth(V, groups["helper-upper-teeth"], groups["helper-lower-teeth"], groups["helper-tongue"],
                 np.where(near & (sky > 0.2))[0], lining, jaw)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--base", required=True, help="MakeHuman's base.obj")
    ap.add_argument("--shapes", default=os.path.join(REPO, "assets", "mh_faceshapes"))
    ap.add_argument("--rig", default=os.path.join(REPO, "assets", "mh_facerig"))
    args = ap.parse_args(argv)
    sys.path.insert(0, HERE)
    mouth = mouth_of(args.base, args.shapes)
    print(f"[mh_mouth] lower teeth: {len(mouth.lower_good)} of {len(mouth.lower)} points lay right; tongue: "
          f"{len(mouth.tongue_bad)} of {len(mouth.tongue)} did not; lining: {len(mouth.lining)} points")
    paths = sorted(glob.glob(os.path.join(args.shapes, "*.target")) + glob.glob(os.path.join(args.rig, "*.target")))
    for path in paths:
        d, head = read_target(path, len(mouth.V))
        write_target(path, mouth.fix(d), head)
    print(f"[mh_mouth] {len(paths)} shapes")


if __name__ == "__main__":
    main()
