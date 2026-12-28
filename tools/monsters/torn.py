"""Cloth that grew onto cloth where two things only touch (a sleeve on the robe beside it) is pulled into long strips when they part. Finds what any move stretches too far, cuts it, and closes both sides.

  python3 tools/monsters/torn.py <folder with Body.npz and Moves.npz> [--most 2.6] [--look]      after body.py and the moves, before apart.py and pack.py; changes Body.npz. The moves stay good.

`--look` only says what it would cut."""
import collections
import re
import sys

import numpy as np

FOLDER = sys.argv[1]
MOST = float(sys.argv[sys.argv.index("--most") + 1]) if "--most" in sys.argv else 2.6
LONG = 0.05                                                      # metres; shorter ones nobody sees


def stretched(d, moves):
    """For every face: how many times its own length its worst edge gets in any move, of those that get longer than LONG."""
    P, F, I, W = d["P"].astype(np.float32), d["F"], d["I"], d["W"].astype(np.float32)
    v = np.unique(F)
    v = v[(W[v] > 0.01).sum(1) > 0]
    back = np.zeros(len(P), int)
    back[v] = np.arange(len(v))
    skin = np.arange(len(F))
    f = back[F[skin]]
    E = np.sort(np.concatenate([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 0]]]), axis=1)
    E, of = np.unique(E, axis=0, return_inverse=True)
    of = of.reshape(3, -1)
    first = np.linalg.norm(P[v][E[:, 0]] - P[v][E[:, 1]], axis=1)
    worst = np.zeros(len(E), np.float32)
    # Only edges whose ends hang on different bones can stretch.
    for clip in moves["names"]:
        G, J = moves[f"{clip}_G"].astype(np.float32), moves[f"{clip}_J"].astype(np.float32)
        for t in range(0, len(G), 3):
            X = np.zeros((len(v), 3), np.float32)
            for k in range(4):
                b = I[v, k]
                X += W[v, k, None] * (np.einsum("nij,nj->ni", G[t][b], P[v] - d["head"][b].astype(np.float32)) + J[t][b])
            now = np.linalg.norm(X[E[:, 0]] - X[E[:, 1]], axis=1)
            worst = np.maximum(worst, np.where(now > LONG, now / np.maximum(first, 0.004), 0))
    out = np.zeros(len(F), np.float32)
    out[skin] = worst[of].max(0)
    return out


def garments(d):
    """For every face: whether its corners belong to things that are worn apart (a sleeve and the robe, a robe and the leg in it)."""
    names = [str(n) for n in d["names"]]
    what = [re.sub(r"\d+(_\d+)?$", "", n) if n.startswith(("Cloth", "Hang")) else "body" for n in names]
    kinds = sorted(set(what))
    share = np.zeros((len(d["P"]), len(kinds)), np.float32)
    of = np.array([kinds.index(q) for q in what])
    for k in range(4):
        np.add.at(share, (np.arange(len(share)), of[d["I"][:, k]]), d["W"][:, k])
    g = share.argmax(1)[d["F"]]
    return (g[:, 0] != g[:, 1]) | (g[:, 1] != g[:, 2]), np.array(kinds)[g]


def lids(d, one, F, cut):
    """Takes the faces in `cut` out, and closes what they leave open on either side with a flat lid. (From ankles.py of the golems.)"""
    kept, slot = F[~cut], d["slot"][~cut]
    goes = {(int(one[a]), int(one[b])) for t in F[cut] for a, b in zip(t, np.roll(t, -1))}
    after = {}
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
        # (it hangs with the bones most of its rim hangs on; a lid from one thing to the other would be a strip again)
        chief = d["I"][ends, d["W"][ends].argmax(1)]
        at_one = int(np.flatnonzero(chief == np.bincount(chief).argmax())[0])
        new = len(P) + len(extra["P"])
        extra["P"].append(P[ends].mean(0))
        for k in ("UV", "I", "W"):
            extra[k].append(d[k][ends[at_one]])
        faces += [(b, a, new) for b, a, _ in rim]
        slots += [k for _, _, k in rim]
    for k, rows in extra.items():
        if rows:
            d[k] = np.concatenate([d[k], np.array(rows, d[k].dtype)])
    d["F"] = np.concatenate([kept, np.array(faces, F.dtype).reshape(-1, 3)])
    d["slot"] = np.concatenate([slot, np.array(slots, slot.dtype)])


d, moves = dict(np.load(FOLDER + "/Body.npz")), np.load(FOLDER + "/Moves.npz")
for turn in range(4):                                            # (a lid may stretch in its turn)
    far = stretched(d, moves)
    mixed, kinds = garments(d)
    cut = (far > MOST) & mixed | (far > MOST * 3)
    if "--look" in sys.argv:
        print("of two things:", int(((far > MOST) & mixed).sum()), "| within one, over 2.6, 4, 8, 16 times:", [int((far[~mixed] > q).sum()) for q in (2.6, 4, 8, 16)],
              collections.Counter("+".join(sorted(set(k))) for k in kinds[(far > MOST) & mixed]).most_common(6))
    c = d["P"][d["F"][cut]].mean(1) if cut.any() else np.zeros((0, 3))
    names = [str(n) for n in d["names"]]
    chief = [names[i] for i in d["I"][d["F"][cut][:, 0], d["W"][d["F"][cut][:, 0]].argmax(1)]] if cut.any() else []
    print("faces over", MOST, "times:", int(cut.sum()), "of", len(cut), "worst", round(float(far.max()), 1), sorted(((n, chief.count(n)) for n in set(chief)), key=lambda q: -q[1])[:8])
    if not cut.any() or "--look" in sys.argv:
        break
    one = np.unique(d["P"].round(5), axis=0, return_inverse=True)[1].reshape(-1)
    if turn < 3:
        lids(d, one, d["F"], cut)
    else:                                                        # what still stretches is a lid: a crack a finger wide stays open
        d["F"], d["slot"] = d["F"][~cut], d["slot"][~cut]
if "--look" not in sys.argv:
    np.savez_compressed(FOLDER + "/Body.npz", **d)
