"""The last mending of a baked body. What hangs so low on a shin that it touches the ground goes with the foot, or it is driven into the ground whenever the shin leans:
  no two faces lie in one another, or they flicker; skin that grew together where two limbs only touch is cut there; and a leaf hangs on one bough, whole.
  ankles.py <who> <folder with Body.npz> ...         changes Body.npz; run it on every look of a monster, before moves.py and pack.py"""
import os
import sys

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from check_doubles import doubles  # noqa: E402
from rig import Rig  # noqa: E402

def apart(parents):
    """How many bones lie between any two."""
    up = [[i] for i in range(len(parents))]
    for q in up:
        while parents[q[-1]] >= 0:
            q.append(int(parents[q[-1]]))
    far = np.zeros((len(up), len(up)), int)
    for i, a in enumerate(up):
        for j, b in enumerate(up):
            meet = next(q for q in a if q in b)
            far[i, j] = a.index(meet) + b.index(meet)
    return far


def lids(d, one, F, cut):
    """Takes the faces in `cut` out, and closes what they leave open on either side with a flat lid."""
    kept, slot = F[~cut], d["slot"][~cut]
    goes = {(int(one[a]), int(one[b])) for t in F[cut] for a, b in zip(t, np.roll(t, -1))}
    after = {}                                              # a border edge of what stays, as its lid has to run it
    for t, k in zip(kept, slot):
        for a, b in zip(t, np.roll(t, -1)):
            if (int(one[b]), int(one[a])) in goes:
                after[int(one[b])] = (int(b), int(a), int(k))
    P, extra, faces, slots = d["P"], {k: [] for k in ("P", "UV", "I", "W")}, [], []
    while after:
        start = next(iter(after))
        rim, at = [], start
        while at in after:
            b, a, k = after.pop(at)
            rim.append((b, a, k))
            at = int(one[a])
        ends = [b for b, _, _ in rim] + ([rim[-1][1]] if at != start else [])
        if len(ends) < 3:
            continue
        new = len(P) + len(extra["P"])
        extra["P"].append(P[ends].mean(0))
        for k in ("UV", "I", "W"):                          # one pixel of paint is enough inside a crack
            extra[k].append(d[k][ends[0]])
        faces += [(b, a, new) for b, a, _ in rim]
        slots += [k for _, _, k in rim]
    for k, rows in extra.items():
        if rows:
            d[k] = np.concatenate([d[k], np.array(rows, d[k].dtype)])
    d["F"] = np.concatenate([kept, np.array(faces, F.dtype).reshape(-1, 3)])
    d["slot"] = np.concatenate([slot, np.array(slots, slot.dtype)])


def untied(d, whole=0.4, most=4):
    """Loose pieces up to `whole` metres long hang on one bone. Then nothing hangs on bones more than `most` apart: the lesser one lets go, and faces from one to the other are cut out and both sides closed."""
    F, I, W, far = d["F"], d["I"], d["W"], apart(d["parents"])
    one = np.unique(d["P"].round(5), axis=0, return_inverse=True)[1].reshape(-1)
    small = one[F[d["slot"] > 0]]
    of = connected_components(coo_matrix((np.ones(small.size), (small.ravel(), np.roll(small, 1, 1).ravel())), shape=(one.max() + 1,) * 2), directed=False)[1][one]
    on = np.zeros(len(I), bool)
    on[F[d["slot"] > 0].ravel()] = True
    order = np.flatnonzero(on)[np.argsort(of[on], kind="stable")]
    hung = 0
    for v in np.split(order, np.flatnonzero(np.diff(of[order])) + 1) if len(order) else ():
        if np.linalg.norm(np.ptp(d["P"][v], 0)) > whole:
            continue
        share = np.bincount(I[v].ravel(), W[v].ravel(), minlength=len(far))
        if (share > 0).sum() > 1:
            I[v], W[v], hung = 0, 0, hung + 1
            I[v, 0], W[v, 0] = share.argmax(), 1
    chief = I[np.arange(len(I)), W.argmax(1)]
    W[(np.take_along_axis(far[chief], I, 1) > most) & (W > 0)] = 0
    W /= W.sum(1, keepdims=True)
    cut = np.max([far[chief[F[:, k]], chief[F[:, (k + 1) % 3]]] for k in range(3)], 0) > most
    if cut.any():
        lids(d, one, F, cut)
    return hung, int(cut.sum())


for who, folder in zip(sys.argv[1::2], sys.argv[2::2]):
    rig, d = Rig(folder, who), dict(np.load(folder + "/Body.npz"))
    hung, cut = untied(d)
    I, W, moved = d["I"].copy(), d["W"].copy(), 0
    for leg in rig.legs:
        foot, shin = rig.at[leg + "_Hand"], rig.at[leg + "_Fore"]
        top = max(0.08, rig.head[foot, 2])
        share = np.clip((top - d["P"][:, 2]) / (top * 0.5), 0, 1)                 # all of it below half the ankle's height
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
    print(who, folder, moved, "corners now go with the feet;", hung, "small pieces hang whole;", cut, "faces between limbs cut;", round(sum(q[2] for q in found) * 1e4) if found else 0, "cm2 still lie double")
