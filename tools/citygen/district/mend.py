"""No two faces of a piece lie in one another (tools/check_doubles.py): such faces flicker in the game and come out black in pictures."""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
import check_doubles  # noqa: E402

STEP = 0.0012  # metres a face comes out of the one it lies in


def mend(mesh):
    """What was drawn twice goes; of two faces that only overlap, the one drawn later comes out by a millimetre."""
    for _ in range(6):
        v = np.array(mesh.v, np.float64)
        tris, whose = [], []
        for k, f in enumerate(mesh.f):
            for i in range(1, len(f) - 1):
                tris.append((f[0], f[i], f[i + 1]))
                whose.append(k)
        if not tris:
            return
        tris = v[np.array(tris)]
        twice, out = set(), {}
        for i, j, _area in check_doubles.doubles(tris):
            a, b = sorted((whose[i], whose[j]))
            if a == b:
                continue
            pa, pb = v[list(mesh.f[a])], v[list(mesh.f[b])]
            if len(pa) == len(pb) and all(np.abs(pa - p).max(axis=1).min() < 5e-5 for p in pb):
                twice.add(b)
                continue
            t = tris[i] if whose[i] == b else tris[j]
            n = np.cross(t[1] - t[0], t[2] - t[0])
            out[b] = n / np.linalg.norm(n)
        if not twice and not out:
            return
        moved = {}
        for k, n in out.items():
            for q in mesh.f[k]:
                if not any(abs(n @ o) > .99 for o in moved.setdefault(q, [])):
                    moved[q].append(n)
        for q, ways in moved.items():
            mesh.v[q] = tuple(v[q] + STEP * sum(ways))
        if twice:
            keep = [k for k in range(len(mesh.f)) if k not in twice]
            for name in ("f", "m", "c", "uv", "smooth"):
                old = getattr(mesh, name)
                setattr(mesh, name, [old[k] for k in keep])
