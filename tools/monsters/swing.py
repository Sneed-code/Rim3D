"""What hangs on a monster swings by itself (docs/design/monster-making.md "What swings"): bellies, ears, noses, manes, loincloths, robes, a skull on a string.
An act says where the bones go; this lets everything named in `rigs.json` "swing" come after it: a tip with weight on a spring, or on a string, that is
thrown by how the body moves, pulled down by its own weight, kept out of the legs, and never further from where it belongs than it can go.

  "swing": {"Belly": {"hz": 2.2, "damp": 0.22, "most": 14, "sag": 1}, "Cloth": {"hz": 0.5, "damp": 0.1, "most": 80, "hang": 1, "air": 2.5, "off": ["L_Upper"]}}

A name that begins with a star stands for how the name of a piece of cloth ends: "*_5", its hem.

hz, damp: its spring and how soon it is still (1: at once). most: degrees from where the body holds it. hang: how much of its weight pulls it straight down.
sag: how much it gives when the body tips over. air: drag. off: bones it doesn't go through. `ground` (swung): how high the floor is, one height or one for each frame."""
import numpy as np

G0, SUB = np.array((0, 0, -9.81)), 6


def _turns(a, b):
    """For each row the shortest turn from direction a to b."""
    a, b = (q / np.maximum(np.linalg.norm(q, axis=1, keepdims=True), 1e-9) for q in (a, b))
    v, c = np.cross(a, b), np.clip((a * b).sum(1), -0.999, 1)
    k = np.zeros((len(a), 3, 3))
    k[:, 0, 1], k[:, 0, 2], k[:, 1, 0], k[:, 1, 2], k[:, 2, 0], k[:, 2, 1] = -v[:, 2], v[:, 1], v[:, 2], -v[:, 0], -v[:, 1], v[:, 0]
    return np.eye(3) + k + k @ k / (1 + c)[:, None, None]


def _rules(rig):
    own = rig.rules.get("swing", {})
    found = {}
    for i, n in enumerate(rig.names):
        k = next((k for k in own if k[0] == "*" and n.startswith("Cloth") and n.endswith(k[1:])), None) or max((k for k in own if n.startswith(k)), key=len, default=None)
        if k:
            found[i] = own[k]
    return found


def swung(rig, frames, pace=0.0, fps=60, round_=False, ground=None, calm=None):
    """The same frames with all of that swinging. `round_`: they are one round of something that goes on and on. `calm`: for each frame how much the act
    itself says how all this lies (1: it only comes a little late), for what has gone down."""
    rules = _rules(rig)
    if not rules:
        return frames
    ids = np.array(sorted(rules))
    deep = np.zeros(len(rig.names), int)
    for i in ids:
        deep[i] = deep[rig.parent[i]] + 1 if rig.parent[i] in rules else 0
    levels = [ids[deep[ids] == k] for k in range(deep.max() + 1)]
    par = np.asarray(rig.parent)
    get = lambda i, k, d=0.0: float(rules[i].get(k, d))
    n = len(frames)
    Gs, Js = np.array([f[0] for f in frames], float), np.array([f[1] for f in frames], float)
    one = n - 1 if round_ else n
    turns = max(4, int(np.ceil(5.0 * fps / one)) + 1) if round_ else 1      # until it swings the same each round
    lead = 0 if round_ else fps                                # it hangs still before anything happens
    order = [f % one for f in range(one * turns)] + [0] if round_ else [0] * lead + list(range(n))
    step = np.array((pace / fps, 0, 0))
    long = rig.tail - rig.head
    size = np.linalg.norm(long, axis=1)
    offs = {}
    for lv, idx in enumerate(levels):                          # which bones each keeps out of, and how near it lies to them when it is made
        for q, i in enumerate(idx):
            for b in rules[i].get("off", ()):
                c = rig.at[b]
                t = np.clip(((rig.tail[i] - rig.head[c]) @ long[c]) / (size[c] ** 2), 0, 1)
                r = rig.size[c, 0] * (1 - t) + rig.size[c, 1] * t
                far = np.linalg.norm(rig.tail[i] - rig.head[c] - long[c] * t)
                offs.setdefault((lv, c), []).append((q, min(1.0, (far - 0.004) / (r + 0.02))))
    state = [None] * len(levels)
    dt = 1 / fps / SUB
    out = []
    before = None
    for turn, f in enumerate(order):
        G1, J1 = Gs[f].copy(), Js[f] + step * turn
        if before is None:
            before = (G1, J1)
        Ga, Ja = before
        low = None if ground is None else ground[f] if np.ndim(ground) else ground
        still = 0.0 if calm is None else calm[f]
        for s in range(1, SUB + 1):
            u = s / SUB
            J, G = Ja * (1 - u) + J1 * u, Ga * (1 - u) + G1 * u      # near enough within a sixtieth of a second
            nowG, nowJ = G.copy(), J.copy()
            for lv, idx in enumerate(levels):
                p = par[idx]
                rel = np.einsum("nji,njk->nik", G[p], G[idx])
                base = np.einsum("nij,njk->nik", nowG[p], rel)
                root = nowJ[p] + np.einsum("nij,nj->ni", nowG[p], np.einsum("nji,nj->ni", G[p], J[idx] - J[p]))
                want = np.einsum("nij,nj->ni", base, long[idx])
                goal = root + want
                hz, damp, most, hang, sag, air = (np.array([get(i, k, d) for i in idx]) for k, d in (("hz", 2), ("damp", 0.2), ("most", 30), ("hang", 0), ("sag", 0), ("air", 0)))
                if state[lv] is None:
                    state[lv] = [goal.copy(), np.zeros_like(goal), goal.copy()]
                at, v, old = state[lv]
                w = 2 * np.pi * hz
                vg = (goal - old) / dt
                acc = (goal - at) * (w ** 2)[:, None] - (v - vg) * (2 * damp * w)[:, None] - v * air[:, None]
                acc += G0 * hang[:, None] + (G0 - np.einsum("nij,j->ni", base, G0)) * sag[:, None]
                v = v + acc * dt
                new = at + v * dt
                for (l2, c), who in offs.items():
                    if l2 != lv or still > 0.3:
                        continue
                    q = np.array([a for a, _ in who])
                    a, ab = nowJ[c], nowG[c] @ long[c]
                    for _ in range(1):
                        t = np.clip((new[q] - a) @ ab / (size[c] ** 2), 0, 1)
                        d = new[q] - a - t[:, None] * ab
                        r = (rig.size[c, 0] * (1 - t) + rig.size[c, 1] * t + 0.02) * np.array([k for _, k in who])
                        m = np.linalg.norm(d, axis=1)
                        push = np.maximum(r - m, 0) / np.maximum(m, 1e-6)
                        new[q] += d * push[:, None]
                new += (goal - new) * 0.10 * still
                v *= 1 - 0.10 * still
                if low is not None:
                    new[:, 2] = np.maximum(new[:, 2], low + 0.02)
                way = new - root
                way *= (size[idx] / np.maximum(np.linalg.norm(way, axis=1), 1e-9))[:, None]
                cos = np.clip((way * want).sum(1) / size[idx] ** 2, -1, 1)
                ang, lim = np.arccos(cos), np.radians(most)
                soft = np.where(ang > lim * 0.6, lim * 0.6 + lim * 0.4 * np.tanh((ang - lim * 0.6) / (lim * 0.4)), ang)   # it doesn't knock against its end, it comes to it
                k = np.sin(soft) / np.maximum(np.sin(ang), 1e-6)
                side = way - want * cos[:, None]
                way = np.where((ang > lim * 0.6)[:, None], want * np.cos(soft)[:, None] + side * k[:, None], way)
                new = root + way
                if low is not None:                         # what comes to the ground lies down along it
                    deep_ = new[:, 2] < low + 0.02
                    if deep_.any():
                        dz = np.clip(low + 0.02 - root[deep_, 2], -0.98 * size[idx][deep_], 0.98 * size[idx][deep_])
                        flat = way[deep_, :2] + want[deep_, :2] + 1e-6
                        flat *= (np.sqrt(size[idx][deep_] ** 2 - dz ** 2) / np.linalg.norm(flat, axis=1))[:, None]
                        way[deep_] = np.concatenate([flat, dz[:, None]], 1)
                        new = root + way
                state[lv] = [new, (new - at) / dt, goal]
                nowG[idx] = np.einsum("nij,njk->nik", _turns(want, way), base)
                nowJ[idx] = root
        before = (G1, J1)
        if turn >= (one * (turns - 2) if round_ else lead):
            nowG = nowG.copy()
            u_, _, vt = np.linalg.svd(nowG[ids])
            G1[ids], J1 = u_ @ vt, J1.copy()
            J1[ids] = nowJ[ids]
            rest = frames[f]
            out.append((G1, J1 - step * turn, *rest[2:]))
    if round_:                                                 # cloth never swings twice quite the same: towards its end this round becomes the one before it, which this one follows on
        was, now = out[:one], out[one:]
        out = []
        for k, (b, q) in enumerate(zip(now, was + [now[0]])):
            w = np.clip((k / one - 0.45) / 0.55, 0, 1)
            w = w * w * (3 - 2 * w)
            u_, _, vt = np.linalg.svd(b[0][ids] * (1 - w) + q[0][ids] * w)
            G, J = b[0].copy(), b[1].copy()
            G[ids], J[ids] = u_ @ vt, b[1][ids] * (1 - w) + q[1][ids] * w
            out.append((G, J, *b[2:]))
        out[-1] = out[0]
    return out
