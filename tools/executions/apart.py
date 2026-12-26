"""Does the killer go through themselves? Arms, legs, trunk, head and the weapon as rods, as thick as this body's own skin is there, every frame: how much
air is left between any two that aren't neighbours, and between the killer and the one on the ground. sneed saw an arm come round the killer's own front leg with
the shaft squeezed in between (2026-12-26); the older check only looked at the other body.

    from apart import Rods, gaps        gaps(rods, X, weapon) -> {(part, part): centimetres of air, below 0 inside each other}"""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from blow import *

LIMBS = {f"{a}_{d}": (f"{a}_{d}", f"{b}_{d}") for a, b in (("upperarm", "lowerarm"), ("lowerarm", "hand"), ("hand", "middle_02"), ("thigh", "calf"), ("calf", "foot"), ("foot", "ball")) for d in "lr"}
ROD = LIMBS | dict(belly=("pelvis", "spine_02"), chest=("spine_02", "neck_01"), head=("neck_01", "head"))
NEAR = {frozenset(p) for d in "lr" for p in ((f"upperarm_{d}", f"lowerarm_{d}"), (f"lowerarm_{d}", f"hand_{d}"), (f"upperarm_{d}", "chest"), (f"thigh_{d}", "belly"), (f"thigh_{d}", f"calf_{d}"), (f"calf_{d}", f"foot_{d}"), (f"upperarm_{d}", "belly"), (f"upperarm_{d}", "head"))} | {frozenset(p) for p in (("belly", "chest"), ("chest", "head"), ("thigh_l", "thigh_r"), ("hand_l", "hand_r"))}
SAMPLES = np.linspace(0, 1, 9)[:, None]


class Rods:
    """How thick each part of a body is: the middle distance of its skin from its bone, a little less, for skin that touches gives way."""

    def __init__(s, b, give=.85):
        H, v, on = b["head"], np.concatenate([p["v"] for p in b["parts"]]).astype(float), np.concatenate([p["W"] for p in b["parts"]]).argmax(1); s.r = {}
        for n, (a, c) in ROD.items():
            p, q = H[I[a]], H[I[c]]; bones = [I[a]] + ([I["spine_01"]] if n == "belly" else [I["spine_03"]] if n == "chest" else []); w = v[np.isin(on, bones)]
            if n == "head": w = v[on == I["head"]]; q = p + (q - p) * 1.6
            u = np.clip((w - p) @ (q - p) / ((q - p) @ (q - p)), 0, 1)[:, None]; s.r[n] = float(np.median(np.linalg.norm(w - p - u * (q - p), axis=1))) * give

    def at(s, X): return {n: ((X[I[a]], X[I[c]] if n != "head" else X[I[a]] + (X[I[c]] - X[I[a]]) * 1.6), s.r[n]) for n, (a, c) in ROD.items()}


def apart(a, b):
    """The least distance between two pieces of line."""
    (p, q), (u, v) = a, b; A = p + (q - p) * SAMPLES; d = v - u; w = np.clip((A - u) @ d / max(d @ d, 1e-9), 0, 1)[:, None]; k = np.linalg.norm(A - u - w * d, axis=1).argmin(); B = u + w[k] * d
    e = q - p; t = np.clip((B - p) @ e / max(e @ e, 1e-9), 0, 1); return np.linalg.norm(p + t * e - B)


def gaps(rods, X, weapon=None, others=None, held="lr"):
    """weapon: (its butt, its point, how thick); it may touch the hands that hold it and their forearms near the wrist. others: the other body's rods at its joints."""
    mine = rods.at(X); names = list(mine); out = {}
    for i, a in enumerate(names):
        for b in names[i + 1:]:
            if frozenset((a, b)) not in NEAR: out[a, b] = 100 * (apart(mine[a][0], mine[b][0]) - mine[a][1] - mine[b][1])
    parts = dict(mine)
    if weapon is not None:
        w = (weapon[:2], weapon[2]); parts["weapon"] = w
        for a in names:
            if not any(a == f"{k}_{d}" for k in ("hand", "lowerarm") for d in held): out["weapon", a] = 100 * (apart(w[0], mine[a][0]) - w[1] - mine[a][1])
    for n, (l, r) in (others or {}).items():
        for a, (m, q) in parts.items(): out[a, "their " + n] = 100 * (apart(m, l) - q - r)
    return out


def worst(rows, below=-1.):
    """rows: (seconds, gaps). The least air of each pair that gets under `below`."""
    low = {}
    for t, g in rows:
        for k, v in g.items():
            if v < below: q = low.setdefault(k, [v, t, t, t]); q[3] = t; q[:2] = [v, t] if v < q[0] else q[:2]
    return low
