"""Nothing in a mouth goes through a tooth: every fang as the hull of its own points, and in every movement whatever comes into it: the tongue, the
teeth of the other jaw, and the lips where they move by themselves (docs/design/monster-making.md "A wet mouth").

  python3 tools/monsters/bites.py <who> <folder with Body.npz and Moves.npz> [every which frame]     exits 1 if something is deeper in than 4 mm"""
import sys

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import ConvexHull

from rig import Rig

MOST = 0.004
WHO, FOLDER = sys.argv[1:3]
STEP = int(sys.argv[3]) if len(sys.argv) > 3 else 3
rig, moves = Rig(FOLDER, WHO), np.load(FOLDER + "/Moves.npz")
P, F, slot, main = rig.P, rig.F, rig.d["slot"], rig.I[np.arange(len(rig.P)), rig.W.argmax(1)]
_, same = np.unique(np.round(P, 5), axis=0, return_inverse=True)
E = same.ravel()[F]
lab = connected_components(coo_matrix((np.ones(2 * len(E)), (np.r_[E[:, 0], E[:, 1]], np.r_[E[:, 1], E[:, 2]])), shape=(E.max() + 1,) * 2), False)[1][same.ravel()]
hinge = rig.d["hinge_at"]
hard = np.zeros(len(P), bool)
hard[np.unique(F[slot == 1])] = True
jaw, body = rig.at["Jaw"], rig.parent[rig.at["Jaw"]]
low, high = (0.55, 0.95) if rig.names[body] == "Body" else (hinge[2] - 0.30, hinge[2] + 0.25)   # a mouth in a body, or in a head
fangs = []
for c in np.unique(lab[hard]):
    v = np.nonzero(lab == c)[0]
    p = P[v]
    if len(v) < 12 or main[v[0]] not in (jaw, body) or p[:, 1].mean() > hinge[1] - 0.05 or not low < p[:, 2].mean() < high or np.ptp(p[:, 2]) > 0.25:
        continue
    fangs.append((c, int(main[v[0]]), v, ConvexHull(p).equations))
own = {n: (rig.W * np.isin(rig.I, [i for i, q in enumerate(rig.names) if q.startswith(n)])).sum(1) for n in ("Tongue", "Lip")}
soft = {"tongue": np.nonzero((own["Tongue"] > 0.5) & ~hard)[0], "lips": np.nonzero((own["Lip"] > 0.15) & ~hard)[0]}
for name, b in (("upper teeth", body), ("lower teeth", jaw)):
    soft[name] = np.concatenate([np.zeros(0, int)] + [v for _, q, v, _ in fangs if q == b])
soft = {k: v for k, v in soft.items() if len(v)}
print(len(fangs), "teeth;", {k: len(v) for k, v in soft.items()}, "points against them")


def deep(points, planes):
    return -(points @ planes[:, :3].T + planes[:, 3]).max(1)


rest = {k: np.max([deep(P[v], f[3]) for f in fangs if not k.endswith("teeth") or (f[1] == body) != (k[0] == "u")], 0) for k, v in soft.items()}
worst = {k: (-1.0, "", 0) for k in soft}
for clip in moves["names"]:
    clip = str(clip)
    Gs, Js = moves[f"{clip}_G"], moves[f"{clip}_J"]
    for f in range(0, len(Gs), STEP):
        for k, v in soft.items():
            now = rig.skin(Gs[f], Js[f], v)
            for c, bone, _, planes in fangs:
                if k.endswith("teeth") and (bone == body) == (k[0] == "u"):
                    continue
                q = (now - Js[f][bone]) @ Gs[f][bone] + rig.head[bone]
                d = deep(q, planes)
                if k == "lips":                             # they were made round the teeth: only what is new counts
                    d = np.where(rest[k] > 0, d - rest[k], d)
                if d.max() > worst[k][0]:
                    worst[k] = (float(d.max()), clip, f)
bad = 0
for k, (d, clip, f) in worst.items():
    bad += d > MOST
    print("BAD" if d > MOST else "ok ", f"{k:12s} deepest {d * 1000:6.1f} mm in a tooth, {clip} frame {f}")
sys.exit(bool(bad))
