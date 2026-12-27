"""The last mending of a baked body. What hangs so low on a shin that it touches the ground goes with the foot, or it is driven into the ground whenever the shin leans:
  and no two faces lie in one another, or they flicker.
  ankles.py <who> <folder with Body.npz> ...         changes Body.npz; run it on every look of a monster, before moves.py and pack.py"""
import os
import sys

import numpy as np

sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from check_doubles import doubles  # noqa: E402
from rig import Rig  # noqa: E402

for who, folder in zip(sys.argv[1::2], sys.argv[2::2]):
    rig, d = Rig(folder, who), dict(np.load(folder + "/Body.npz"))
    I, W, moved = d["I"].copy(), d["W"].copy(), 0
    for leg in rig.legs:
        foot, shin = rig.at[leg + "_Hand"], rig.at[leg + "_Fore"]
        top = max(0.08, rig.head[foot, 2])
        share = np.clip((top - rig.P[:, 2]) / (top * 0.5), 0, 1)                 # all of it below half the ankle's height
        share = share * share * (3 - 2 * share)
        for v in np.nonzero((share > 0) & ((I == shin) & (W > 0)).any(1))[0]:
            k = int(np.nonzero((I[v] == shin) & (W[v] > 0))[0][0])
            give = W[v, k] * share[v]
            to = np.nonzero((I[v] == foot) & (W[v] > 0))[0]
            to = int(to[0]) if len(to) else int(W[v].argmin())
            if to == k or W[v, to] > 0 and I[v, to] != foot:
                continue
            I[v, to] = foot
            W[v, to] += give
            W[v, k] -= give
            moved += 1
        order = np.argsort(-W, 1)
        I, W = np.take_along_axis(I, order, 1), np.take_along_axis(W, order, 1)
    P = d["P"].copy()
    P[:, 2] = np.maximum(P[:, 2], 0.0)                       # and nothing of it stands in the ground
    F, one = d["F"], np.unique(P.round(5), axis=0, return_inverse=True)[1].reshape(-1)
    for turn in range(8):
        found = [q for q in doubles(P[F].astype(np.float64)) if q[2] > 1e-5]
        if not found:
            break
        push = np.zeros((one.max() + 1, 3))
        for i, j, _ in found:
            k = j if d["slot"][j] >= d["slot"][i] else i      # the small thing comes out, not what it grows on
            n = np.cross(P[F[k, 1]] - P[F[k, 0]], P[F[k, 2]] - P[F[k, 0]])
            push[one[F[k]]] = n / max(np.linalg.norm(n), 1e-12) * 0.0016
        P = (P + push[one]).astype(d["P"].dtype)
    d["I"], d["W"], d["P"] = I, W, P
    np.savez(folder + "/Body.npz", **d)
    print(who, folder, moved, "corners now go with the feet;", round(sum(q[2] for q in found) * 1e4) if found else 0, "cm2 still lie double")
