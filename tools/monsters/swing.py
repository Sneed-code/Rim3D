"""What hangs on a monster swings by itself (docs/design/monster-making.md "What swings"): bellies, ears, noses, manes, loincloths, robes, a skull on a string.
An act says where the bones go; this lets everything named in `rigs.json` "swing" come after it: a tip with weight on a spring, or on a string, that is
thrown by how the body moves, pulled down by its own weight, kept out of the legs, and never further from where it belongs than it can go.

  "swing": {"Belly": {"hz": 2.2, "damp": 0.22, "most": 14, "sag": 1}, "Cloth": {"hz": 0.5, "damp": 0.1, "most": 80, "hang": 1, "air": 2.5, "off": ["L_Upper"]}}

A name that begins with a star stands for how the name of a piece of cloth ends: "*_5", its hem.

hz, damp: its spring and how soon it is still (1: at once). most: degrees from where the body holds it. hang: how much of its weight pulls it straight down.
sag: how much it gives when the body tips over. air: drag. off: bones it doesn't go through, room: by how much, seams: its panels hold together sideways (a narrow robe; a wide torn cloak trembles with it). wave: how fast (m/s) the air itself goes to and fro along it, as deep water does with weed: for what floats and is never still. `ground` (swung): how high the floor is, one height or one for each frame."""
import re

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
    """Cloth hangs on chains ("Cloth03_2", "ClothRobe03_2": the second bone of the third chain) and is a sheet between them, not strings: which bone lies
    beside which, and which ring they make (-1: none, as a cape)."""
    at, out = {}, []
    for i in ids:
        k = re.fullmatch(r"(Cloth[A-Za-z]*)(\d+)_(\d+)", rig.names[i])
        if k:
            at.setdefault(k[1], {})[int(k[2]), int(k[3])] = i
    for ring, own in enumerate(at.values()):
        wide, top = max(a for a, _ in own) + 1, min(b for _, b in own)
        near = lambda a, b: np.linalg.norm(rig.head[own[a, top]] - rig.head[own[b, top]]) if (a, top) in own and (b, top) in own else 9.0
        closed = wide > 5 and near(0, wide - 1) < 3 * near(0, 1)
        gaps = [near(a, a + 1) for a in range(wide - 1)]
        wide_ = 2.5 * float(np.median(gaps)) if gaps else 0.0   # a flap before and one behind are two
        out += [(own[a, b], own[(a + 1) % wide, b], ring if closed else -1) for a, b in sorted(own) if (near(a, a + 1) < wide_ if a + 1 < wide else closed) and ((a + 1) % wide, b) in own]
    return out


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
    turns = max(5, int(np.ceil(5.0 * fps / one)) + 1) if round_ else 1      # until it swings the same each round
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
                offs.setdefault((lv, c), []).append((q, min(1.0, (far - 0.004) / (r + get(i, "room", 0.02)))))
    beside = sheets(rig, ids)
    seams = {}                                                 # how wide it is cut there: it gives a little, folds narrower, and no panel slips past the next
    webs = {}                                                  # and the cloth between two of its bones: at points across and along it
    for lv, idx in enumerate(levels):
        where = {i: q for q, i in enumerate(idx)}
        own = [(where[a], where[b], u, t, k) for a, b, k in beside if a in where for u in (0.0, 0.25, 0.5, 0.75) for t in (0.2, 0.4, 0.6, 0.8, 1.0)]
        if not own:
            continue
        two = np.array(sorted({(o[0], o[1]) for o in own}))
        two = two[[bool(get(idx[a], "seams", False)) for a, _ in two]]
        seams[lv] = (two[:, 0], two[:, 1], np.linalg.norm(rig.tail[idx[two[:, 0]]] - rig.tail[idx[two[:, 1]]], axis=1), np.maximum(np.bincount(two.ravel(), minlength=len(idx)), 1)[:, None])
        qa, qb = (np.array([o[k] for o in own]) for k in (0, 1))
        u, t = (np.array([o[k] for o in own]) for k in (2, 3))
        ring = np.array([o[4] for o in own])
        room = np.array([get(idx[o[0]], "room", 0.02) for o in own])
        put = lambda e: (e(idx[qa], t) * (1 - u)[:, None] + e(idx[qb], t) * u[:, None])
        lies = put(lambda i, w: rig.head[i] * (1 - w)[:, None] + rig.tail[i] * w[:, None])
        for b in sorted({b for i in idx for b in rules[i].get("off", ())}):
            c = rig.at[b]
            k = np.clip((lies - rig.head[c]) @ long[c] / size[c] ** 2, 0, 1)
            r = rig.size[c, 0] * (1 - k) + rig.size[c, 1] * k
            far = np.linalg.norm(lies - rig.head[c] - long[c] * k[:, None], axis=1)
            webs.setdefault(lv, []).append((c, qa, qb, u, t, np.minimum(1.0, (far - 0.004) / (r + room)), ring, room))
    state = [None] * len(levels)
    dt = 1 / fps / SUB
    out = []
    waves = [np.array([get(i, "wave") for i in idx]) for idx in levels]
    if any(q.any() for q in waves):                            # a round of it comes out even
        often = max(1, round(one / fps * (0.7 + 0.08 * pace))) / one if round_ else 0.7 / fps
        chain = np.array([int((re.search(r"(\d+)_\d+$", n) or [0, 0])[1]) for n in rig.names])
    before, last = None, []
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
                if waves[lv].any():
                    q = 2 * np.pi * often * (turn + u) - 0.9 * lv
                    acc += (air * waves[lv])[:, None] * np.stack([np.sin(q + 1.1 * chain[idx]), 0.8 * np.sin(2 * q + 0.7 * chain[idx] + 1), 0.35 * np.sin(q + 2.0 * chain[idx] + 2)], 1)
                acc += G0 * hang[:, None] + (G0 - np.einsum("nij,j->ni", base, G0)) * sag[:, None]
                v = v + acc * dt
                v *= np.minimum(1, 14 / np.maximum(np.linalg.norm(v, axis=1, keepdims=True), 1e-9))
                new = at + v * dt
                for (l2, c), who in offs.items():
                    if l2 != lv or still > 0.3 or lv in webs:
                        continue
                    q = np.array([a for a, _ in who])
                    a, ab = nowJ[c], nowG[c] @ long[c]
                    for _ in range(1):
                        t = np.clip((new[q] - a) @ ab / (size[c] ** 2), 0, 1)
                        d = new[q] - a - t[:, None] * ab
                        r = (rig.size[c, 0] * (1 - t) + rig.size[c, 1] * t + get(idx[q[0]], "room", 0.02)) * np.array([k for _, k in who])
                        m = np.linalg.norm(d, axis=1)
                        push = np.maximum(r - m, 0) / np.maximum(m, 1e-6)
                        new[q] += d * push[:, None]
                new += (goal - new) * 0.10 * still
                v *= 1 - 0.10 * still
                free = new
                way = new - root
                way *= (size[idx] / np.maximum(np.linalg.norm(way, axis=1), 1e-9))[:, None]
                cos = np.clip((way * want).sum(1) / size[idx] ** 2, -1, 1)
                ang, lim = np.arccos(cos), np.radians(most)
                soft = np.where(ang > lim * 0.6, lim * 0.6 + lim * 0.4 * np.tanh((ang - lim * 0.6) / (lim * 0.4)), ang)   # it doesn't knock against its end, it comes to it
                k = np.sin(soft) / np.maximum(np.sin(ang), 1e-6)
                side = way - want * cos[:, None]
                way = np.where((ang > lim * 0.6)[:, None], want * np.cos(soft)[:, None] + side * k[:, None], way)
                if lv in webs and still <= 0.3:
                    bare = new = root + way
                    for turn_ in range(8):
                        sa, sb, wide, many = seams[lv]
                        gap = new[sb] - new[sa]
                        l = np.linalg.norm(gap, axis=1)
                        gap *= (0.5 * (l - np.clip(l, 0.4 * wide, 1.12 * wide)) / np.maximum(l, 1e-6))[:, None]
                        by = np.zeros_like(new)
                        np.add.at(by, sa, gap), np.add.at(by, sb, -gap)
                        new += by * 1.5 / many
                        for c, qa, qb, u, t, share, ring, room in webs[lv]:
                            spot = (root[qa] * (1 - t)[:, None] + new[qa] * t[:, None]) * (1 - u)[:, None] + (root[qb] * (1 - t)[:, None] + new[qb] * t[:, None]) * u[:, None]
                            a, ab = nowJ[c], nowG[c] @ long[c]
                            k = np.clip((spot - a) @ ab / (size[c] ** 2), 0, 1)
                            d = spot - a - k[:, None] * ab
                            r = (rig.size[c, 0] * (1 - k) + rig.size[c, 1] * k + room) * share
                            m = np.linalg.norm(d, axis=1)
                            hit = m < r
                            push = d * ((r - m) / np.maximum(m, 1e-6))[:, None]
                            for one_ in np.unique(ring[ring >= 0]):   # a leg is inside its robe: one that has got through, however far, pushes it outward still
                                mine = ring == one_
                                out_ = (spot - new[np.unique(qa[mine])].mean(0)) * (1, 1, 0)
                                out_ /= np.maximum(np.linalg.norm(out_, axis=1, keepdims=True), 1e-6)
                                clear = (d * out_).sum(1)
                                beside_ = np.linalg.norm(d - out_ * clear[:, None], axis=1) < 0.8 * (r / share)
                                past = mine & beside_ & (clear < np.minimum(r, 0.012)) & (clear > -0.30)
                                push[past] = (out_ * (r - clear)[:, None])[past]
                                hit = hit | past
                            if not hit.any():
                                continue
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
                    free = free + new - bare                # the leg does that, not the link above it
                if low is not None:                        # what would be in the ground lies along it
                    z = np.clip(np.maximum(way[:, 2], low + 0.02 - root[:, 2]), -size[idx], size[idx] * 0.98)
                    sank = z > way[:, 2] + 1e-9
                    flat = np.linalg.norm(way[:, :2], axis=1)
                    side = way[:, :2] + 0.15 * want[:, :2] * (flat < 0.1 * size[idx])[:, None]      # one that stood on end falls the way it was made
                    flat = np.linalg.norm(side, axis=1)
                    away = np.where((flat > 1e-4)[:, None], side / np.maximum(flat, 1e-4)[:, None], np.array((-1.0, 0.0)))
                    way[sank] = np.concatenate([away * np.sqrt(np.maximum(size[idx] ** 2 - z ** 2, 0))[:, None], z[:, None]], 1)[sank]
                new = root + way
                gone = np.linalg.norm(new - at, axis=1)
                fast = gone > 16 * dt
                if fast.any():                             # nothing flicks from here to there
                    way = at + (new - at) * np.minimum(1, 16 * dt / np.maximum(gone, 1e-9))[:, None] - root
                    way *= (size[idx] / np.maximum(np.linalg.norm(way, axis=1), 1e-9))[:, None]
                    new = root + way
                if lv:                                     # a link that is held back holds back the one it hangs on, or a long chain whips itself into a frenzy
                    seat = np.searchsorted(levels[lv - 1], p)
                    many = np.bincount(seat, minlength=len(levels[lv - 1]))[seat][:, None]
                    np.add.at(state[lv - 1][1], seat, -0.92 * (new - free) / dt / many * (hz < 2)[:, None])      # (what is stiff, a feeler or an ear, holds itself)
                state[lv] = [new, (new - at) / dt, goal]
                nowG[idx] = np.einsum("nij,njk->nik", _turns(want, way), base)
                nowJ[idx] = root
        before = (G1, J1)
        if round_ and one * (turns - 2) <= turn < one * (turns - 1):
            last.append(nowG[ids].copy())
        if turn >= (one * (turns - 1) if round_ else lead):
            nowG = nowG.copy()
            if round_ and turn < one * turns:              # the end of a round runs into the end of the one before, which is where this one began
                k = np.clip((f / one - 0.55) / 0.45, 0, 1)
                nowG[ids] = nowG[ids] * (1 - k * k * (3 - 2 * k)) + last[f] * k * k * (3 - 2 * k)
            u_, _, vt = np.linalg.svd(nowG[ids])
            nowG[ids] = u_ @ vt
            G0_, J0_ = Gs[f], Js[f] + step * turn
            G1, J1 = nowG, J0_.copy()
            for idx in levels:
                p = par[idx]
                J1[idx] = J1[p] + np.einsum("nij,nj->ni", G1[p], np.einsum("nji,nj->ni", G0_[p], J0_[idx] - J0_[p]))
            rest = frames[f]
            out.append((G1, J1 - step * turn, *rest[2:]))
    if round_:
        out[-1] = out[0]
    return out
