"""What hangs so low on a shin that it touches the ground goes with the foot, or it is driven into the ground whenever the shin leans:
  ankles.py <who> <folder with Body.npz> ...         changes Body.npz; run it on every look of a monster, before moves.py and pack.py"""
import sys

import numpy as np

from rig import Rig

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
    d["I"], d["W"], d["P"] = I, W, P
    np.savez(folder + "/Body.npz", **d)
    print(who, folder, moved, "corners now go with the feet")
