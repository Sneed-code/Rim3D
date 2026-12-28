"""Knees and thighs under a robe. body.py leaves out the skin that nobody sees, but a dead one kicks its legs out from under the hem, and then a shin
flies about with nothing above it. Puts them back on a finished body, after the form it was sculpted in (Bare.npz), painted with a piece of its own skin.

  python3 tools/monsters/thighs.py <folder with Body.npz, Bare.npz> [how thin the knee and thigh are, 0.75 where a running knee pokes through the robe]"""
import os
import sys

import numpy as np
from scipy import ndimage

AROUND, EACH, FOLDS, N = 24, 4, 4, 1024                          # corners of a ring, rings between two folds of the paint, folds, pixels of the map it looks for skin on


def patch(d):
    """The biggest square of whole skin on its sheet: (u, v of its middle, half its side)."""
    F, uv = d["F"][d["slot"] == 0], d["UV"].astype(float)
    full = np.zeros((N, N), bool)
    s = np.stack(np.meshgrid(np.linspace(0, 1, 24), np.linspace(0, 1, 24)), -1).reshape(-1, 2)
    s = s[s.sum(1) <= 1]
    for a, b in s:
        q = ((uv[F[:, 0]] * (1 - a - b) + uv[F[:, 1]] * a + uv[F[:, 2]] * b) % 1.0 * N).astype(int) % N
        full[q[:, 1], q[:, 0]] = True
    far = ndimage.distance_transform_cdt(ndimage.binary_closing(full), metric="chessboard")
    y, x = np.unravel_index(far.argmax(), far.shape)
    return (x + 0.5) / N, (y + 0.5) / N, (far[y, x] - 3) / N


def thigh(bare, d, side, thin=1.0, low=0.332, high=0.80):
    """Rings from inside the shin's open top to the hip."""
    names = [str(n) for n in d["names"]]
    up, fore = names.index(f"Leg{side}_Upper"), names.index(f"Leg{side}_Fore")
    P = bare["P"][(bare["P"][:, 0] > 0) == (d["head"][up][0] > 0)]
    rings, turn = [], np.linspace(0, 2 * np.pi, AROUND + 1)
    for z in np.linspace(low, high, EACH * FOLDS + 1):
        q = P[np.abs(P[:, 2] - z) < 0.006]
        q = q[np.abs(q[:, 0] - np.sign(q[0, 0]) * 0.1) < 0.085]                      # (its hands hang beside them higher up)
        q = q[np.abs(q[:, 1]) < 0.10]
        mid = (q[:, :2].min(0) + q[:, :2].max(0)) / 2
        a, r = np.arctan2(q[:, 1] - mid[1], q[:, 0] - mid[0]), np.linalg.norm(q[:, :2] - mid, axis=1)
        gap = np.abs((a[:, None] - turn[None] + np.pi) % (2 * np.pi) - np.pi)
        w = np.exp(-(gap / 0.16) ** 2)
        rings.append(np.c_[mid + np.stack([np.cos(turn), np.sin(turn)], 1) * ((w * r[:, None]).sum(0) / w.sum(0) * np.interp(z, (low, low + 0.05, low + 0.15), (0.985, 0.95, 0.95 * thin)))[:, None], np.full(len(turn), z)])
    rings = np.array(rings)
    rings[..., :2] = ndimage.gaussian_filter1d(rings[..., :2], 1.0, axis=0, mode="nearest")
    u, v, half = patch(d)
    fold = lambda t: 1 - np.abs(t % 2 - 1)
    s, t = np.meshgrid(turn / np.pi, np.arange(EACH * FOLDS + 1) / EACH)
    uv = np.stack([u + (fold(s) * 2 - 1) * half, v + (fold(t) * 2 - 1) * half], -1)
    row = AROUND + 1
    F = [(i * row + k, i * row + k + 1, (i + 1) * row + k + 1) for i in range(EACH * FOLDS) for k in range(AROUND)] + [(i * row + k, (i + 1) * row + k + 1, (i + 1) * row + k) for i in range(EACH * FOLDS) for k in range(AROUND)]
    knee = d["head"][fore][2]
    share = np.clip((rings[..., 2].ravel() - knee) / 0.12 + 0.5, 0, 1)
    share = share * share * (3 - 2 * share)
    I, W = np.zeros((share.size, d["I"].shape[1]), d["I"].dtype), np.zeros((share.size, d["W"].shape[1]), d["W"].dtype)
    I[:, 0], I[:, 1] = np.where(share > 0.5, up, fore), np.where(share > 0.5, fore, up)
    W[:, 0], W[:, 1] = np.maximum(share, 1 - share), np.minimum(share, 1 - share)
    return rings.reshape(-1, 3), uv.reshape(-1, 2), np.array(F), I, W


if __name__ == "__main__":
    file = os.path.join(sys.argv[1], "Body.npz")
    d = dict(np.load(file, allow_pickle=True))
    if "thighs" in d:
        sys.exit("it has them")
    bare = np.load(os.path.join(sys.argv[1], "Bare.npz"), allow_pickle=True)
    P, F, UV, slot, I, W = [d["P"]], [d["F"]], [d["UV"]], [d["slot"]], [d["I"]], [d["W"]]
    at = len(d["P"])
    for side in "LR":
        p, uv, f, i, w = thigh(bare, d, side, float(sys.argv[2]) if len(sys.argv) > 2 else 1.0)
        P.append(p), UV.append(uv), F.append(f + at), slot.append(np.zeros(len(f), int)), I.append(i), W.append(w)
        at += len(p)
    for key, parts in (("P", P), ("UV", UV), ("F", F), ("slot", slot), ("I", I), ("W", W)):
        d[key] = np.concatenate(parts).astype(d[key].dtype)
    np.savez_compressed(file, **d, thighs=np.array(1))
    print(f"{len(d['P']) - len(P[0])} points, skin piece {patch(d)[2] * 2:.3f} of the sheet")
