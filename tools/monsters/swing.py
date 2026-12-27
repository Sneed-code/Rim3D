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


def sheets(rig, ids):
    """Cloth hangs on chains ("Cloth03_2": the second bone of the third chain) and is a sheet between them, not strings: which bone lies beside which, by depth."""
    at = {}
    for i in ids:
        a, _, b = rig.names[i][5:].partition("_")
        if rig.names[i].startswith("Cloth") and a.isdigit() and b.isdigit():
            at[int(a), int(b)] = i
    wide = max((a for a, _ in at), default=-1) + 1
    near = lambda a, b: np.linalg.norm(rig.head[at[a, 1]] - rig.head[at[b, 1]])
    ring = wide > 3 and near(0, wide - 1) < 3 * near(0, 1)
    return [(at[a, b], at[(a + 1) % wide, b]) for a, b in sorted(at) if (a + 1 < wide or ring) and ((a + 1) % wide, b) in at], ring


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
    beside, ring = sheets(rig, ids)
    webs = {}                                                  # and the cloth between two of its bones: at points across and along it
    for lv, idx in enumerate(levels):
        where = {i: q for q, i in enumerate(idx)}
        own = [(where[a], where[b], u, t) for a, b in beside if a in where for u in (0.0, 0.25, 0.5, 0.75) for t in (0.4, 0.7, 1.0)]
        if not own:
            continue
        qa, qb = (np.array([o[k] for o in own]) for k in (0, 1))
        u, t = (np.array([o[k] for o in own]) for k in (2, 3))
        put = lambda e: (e(idx[qa], t) * (1 - u)[:, None] + e(idx[qb], t) * u[:, None])
        lies = put(lambda i, w: rig.head[i] * (1 - w)[:, None] + rig.tail[i] * w[:, None])
        for b in sorted({b for i in idx for b in rules[i].get("off", ())}):
            c = rig.at[b]
            k = np.clip((lies - rig.head[c]) @ long[c] / size[c] ** 2, 0, 1)
            r = rig.size[c, 0] * (1 - k) + rig.size[c, 1] * k
            far = np.linalg.norm(lies - rig.head[c] - long[c] * k[:, None], axis=1)
            webs.setdefault(lv, []).append((c, qa, qb, u, t, np.minimum(1.0, (far - 0.004) / (r + 0.02))))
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
                for (l2, c), who in offs.items():
                    if l2 != lv or still > 0.3 or lv in webs:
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
                for turn_ in range(3 if lv in webs and still <= 0.3 else 0):
                    for c, qa, qb, u, t, share in webs[lv]:
                        p = (root[qa] * (1 - t)[:, None] + new[qa] * t[:, None]) * (1 - u)[:, None] + (root[qb] * (1 - t)[:, None] + new[qb] * t[:, None]) * u[:, None]
                        a, ab = nowJ[c], nowG[c] @ long[c]
                        k = np.clip((p - a) @ ab / (size[c] ** 2), 0, 1)
                        d = p - a - k[:, None] * ab
                        r = (rig.size[c, 0] * (1 - k) + rig.size[c, 1] * k + 0.02) * share
                        m = np.linalg.norm(d, axis=1)
                        hit = m < r
                        if not hit.any():
                            continue
                        push = d * ((r - m) / np.maximum(m, 1e-6))[:, None]
                        if ring:                                # a leg that has got its middle past the cloth pushes it outward still, not in behind itself
                            mid = new[np.unique(qa)].mean(0)
                            out_ = (p - mid) * (1, 1, 0)
                            out_ /= np.maximum(np.linalg.norm(out_, axis=1, keepdims=True), 1e-6)
                            past = (d * out_).sum(1) < 0
                            push[past] = (out_ * r[:, None] - d)[past]
                        push *= np.minimum(1, 0.03 / np.maximum(np.linalg.norm(push, axis=1, keepdims=True), 1e-9))      # a kick, not a throw
                        by = np.zeros_like(new)
                        much = np.zeros(len(new))
                        for q, w in ((qa, t * (1 - u)), (qb, t * u)):
                            w = w / np.maximum((t * (1 - u)) ** 2 + (t * u) ** 2, 0.2) * hit
                            np.add.at(by, q, push * (w * w)[:, None])
                            np.add.at(much, q, w)
                        new += by / np.maximum(much, 1e-6)[:, None]
                    way = new - root                            # as long as it was
                    new = root + way * (size[idx] / np.maximum(np.linalg.norm(way, axis=1), 1e-9))[:, None]
                way = new - root
                way *= (size[idx] / np.maximum(np.linalg.norm(way, axis=1), 1e-9))[:, None]
                new = root + way
                if low is not None:                         # what comes to the ground lies down along it
                    deep_ = new[:, 2] < low + 0.02
                    if deep_.any():
                        dz = np.clip(low + 0.02 - root[deep_, 2], -0.98 * size[idx][deep_], 0.98 * size[idx][deep_])
                        flat = way[deep_, :2] + want[deep_, :2] + 1e-6
                        flat *= (np.sqrt(size[idx][deep_] ** 2 - dz ** 2) / np.linalg.norm(flat, axis=1))[:, None]
                        way[deep_] = np.concatenate([flat, dz[:, None]], 1)
                        new = root + way
                v = (new - at) / dt
                if lv in webs:                              # what a leg pushed doesn't fly on by itself
                    quick = np.linalg.norm(v - vg, axis=1, keepdims=True)
                    v = vg + (v - vg) * np.minimum(1, 6.0 / np.maximum(quick, 1e-6))
                state[lv] = [new, v, goal]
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
