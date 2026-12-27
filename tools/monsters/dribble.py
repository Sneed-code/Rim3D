"""Where the dungeon monsters drool from (docs/design/drool.md): the tips of a mimic's teeth and of its tongue, a spider's fangs, a mindleech's feelers.
The drool itself is worked out while it moves (ColonySim/Drool.h), never modelled. slobber.py does the same for a head with lips.

  python3 tools/monsters/dribble.py <folder with Shape.npz and Body.npz>      writes Drool.json beside them"""
import json
import sys

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

FOLDER = sys.argv[1]
S, B = np.load(FOLDER + "/Shape.npz"), np.load(FOLDER + "/Body.npz")
NAMES = [str(n) for n in B["names"]]
HEAD, TAIL = B["head"].astype(float), B["tail"].astype(float)
OUT = []


def ours(p):
    return [round(float(q), 4) for q in (-p[1], p[0], p[2])]


def put(bone, p, wet, free):
    way = p * (1, 1, 0) - (0, 0.05, 0)
    OUT.append({"bone": NAMES[bone], "at": ours(p - HEAD[bone]), "wet": round(wet, 2), "free": free, "out": ours(way / np.linalg.norm(way))})
    return len(OUT) - 1


def teeth():
    """Each tooth: its bone, its tip (the thin end) and its length."""
    P, F, on = S["H_fang_P"].astype(float), S["H_fang_F"], S["H_fang_B"]
    a, b = np.concatenate([F[:, k] for k in range(9)]), np.concatenate([F[:, k + 1] for k in range(9)])
    ok = (a >= 0) & (b >= 0)
    many, lab = connected_components(coo_matrix((np.ones(ok.sum()), (a[ok], b[ok])), shape=(len(P),) * 2), False)
    for c in range(many):
        q = P[lab == c]
        if len(q) < 8:
            continue
        m = q.mean(0)
        t = (q - m) @ np.linalg.svd(q - m, full_matrices=False)[2][0]
        wide = [np.linalg.norm(q[e] - q[e].mean(0), axis=1).mean() for e in (t < np.percentile(t, 20), t > np.percentile(t, 80))]
        yield int(on[lab == c][0]), q[t.argmin() if wide[0] < wide[1] else t.argmax()], float(np.ptp(t))


tongue = [i for i, n in enumerate(NAMES) if n.startswith("Tongue")]
if "Lid" in NAMES:                                         # a mimic: its long front teeth and those under them, and the end of its tongue
    all_ = sorted(teeth(), key=lambda t: -t[2])
    ups, downs, had = [t for t in all_ if NAMES[t[0]].startswith("TeethU")], [t for t in all_ if NAMES[t[0]].startswith("TeethD")], {}
    for bone, tip, long in ups[:12]:
        i = put(bone, tip, min(1.0, long / 0.12), 0.5)     # it falls into the chest
        d = min(downs, key=lambda t: np.linalg.norm(t[1] - tip))
        if np.linalg.norm(d[1] - tip) < 0.18 or len(had) < 4:
            k = tuple(d[1])
            had.setdefault(k, None)
            if had[k] is None:
                had[k] = put(d[0], d[1], 0.0, 0.0)
            OUT[i]["with"] = had[k]
    for i in tongue[-3:]:
        put(i, TAIL[i] - (0, 0, 0.02), 1.0, 9.0)
for i, n in enumerate(NAMES):
    if n in ("FangL", "FangR"):
        put(i, TAIL[i], 0.8, 9.0)
    if n.startswith("Feeler") and f"{n[:-1]}{int(n[-1]) + 1}" not in NAMES:
        put(i, TAIL[i], 0.6, 9.0)
assert OUT, "no mouth"
json.dump({"places": OUT}, open(FOLDER + "/Drool.json", "w"), indent=1)
print(FOLDER.split("/")[-1], len(OUT), "places,", sum("with" in p for p in OUT), "with a thread to another tooth")
