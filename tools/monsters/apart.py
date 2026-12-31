"""Thin things that ended up in one plane (two rags of a hem lying in each other flicker in the game: tools/check_doubles.py) are moved apart by two millimetres.

  python3 tools/monsters/apart.py <folder with Body.npz>      after body.py, before pack.py; changes Body.npz"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from check_doubles import LIMIT, doubles  # noqa: E402

path = sys.argv[1] + "/Body.npz"
B = dict(np.load(path))
for turn in range(6):
    P, F = B["P"].astype(float), B["F"]
    found = doubles(P[F])
    print("lying double:", round(sum(q[2] for q in found) * 1e4, 1), "cm2")
    if sum(q[2] for q in found) < LIMIT:
        break
    _, same = np.unique(np.round(P, 5), axis=0, return_inverse=True)      # (points that are one, split by the sheets' seams, stay together)
    same = same.ravel()
    push = np.zeros((same.max() + 1, 3))
    for i, _, _ in found:
        a, b, c = P[F[i]]
        n = np.cross(b - a, c - a)
        push[same[F[i]]] = 0.002 * n / np.linalg.norm(n)
    B["P"] = (P + push[same]).astype(np.float32)
np.savez_compressed(path, **B)
