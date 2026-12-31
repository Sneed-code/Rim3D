"""Makes a monster's movements for the game and looks each one over, frame by frame (docs/design/monster-making.md).

  python3 tools/monsters/moves.py <PorchLight|Cradle|Undertow> <folder with Body.npz> [clip ...]     writes Moves.npz, exits 1 if a clip isn't clean

Close by, the game plants the feet itself with the same solver (LegPlant), over whatever ground there is."""
import math
import os
import sys

import numpy as np
from scipy.ndimage import gaussian_filter1d, maximum_filter1d

import acts
import recorded
from rig import Act, Rig, Runner, blend, runner
from swing import sheets, swung
from weight import borne, heavy

FPS = 60
STIFF = ("Tor", "Firebox", "Hogshead", "Slip", "Gutterfiend", "OldGrowth", "Slagheart", "Calving", "Fulgurite")   # golems.md and its kin


AIR = ("Fly", "Glide", "Hover", "Dive")                    # flown: no ground under them (acts_wing.py)


def act(rig, fn, seconds, air=False, sits=False):
    done = heavy(rig, [fn(rig, f / FPS) for f in range(round(seconds * FPS) + 1)], 1 / FPS, round_=False)
    if "weight" in rig.rules and rig.legs and not (air or sits):                      # its weight may not swing it into the floor, nor a leg it has for itself
        of = np.array([next((k + 1 for k, leg in enumerate(rig.legs) if rig.names[i].startswith(leg)), 0) for i in rig.I[:, 0]])
        parts = [np.flatnonzero(of == k)[::3] for k in range(len(rig.legs) + 1)]
        for _ in range(2):
            seen = _played(rig, done, air)
            for k, part in enumerate(parts):
                up = np.maximum(0.0, 0.004 - np.array([rig.skin(G, J, part)[:, 2].min() for G, J, *_ in seen]))
                if up.max() < 0.006:
                    continue
                up = gaussian_filter1d(maximum_filter1d(up, 9), 2.5, mode="nearest")
                for a, u in zip(done, up):
                    if not k:
                        a.body(up=u)
                    elif rig.legs[k - 1] in a.own:
                        much, spot, *o = a.own[rig.legs[k - 1]]
                        a.own = {**a.own, rig.legs[k - 1]: (much, np.asarray(spot) + (0, 0, u), *o)}
        for _ in range(2):                                                  # nor higher than its legs are long
            down = np.array([q[4] for q in _played(rig, done, air)])
            if down.max() < 0.008:
                break
            for a, u in zip(done, gaussian_filter1d(maximum_filter1d(down, 9), 2.5, mode="nearest")):
                a.body(up=-1.15 * u)
    return _played(rig, done, air)


def _played(rig, done, air):
    out = []
    r = runner(rig, lambda x, y: -9.0) if air else runner(rig)
    for f in range(-240 if air else -30, len(done)):  # (in the air its legs take a while to find that there is nothing under them)
        a = done[max(f, 0)]
        G, J = r.step(1 / FPS, (0, 0, 0), 0.0, a, hold=True)
        if f >= 0:
            out.append((G, J + (0, 0, 9.0 * air), list(r.stands), 0.0, r.missed))
    return out


def loop(rig, speed, fast):
    """Runs until its steps repeat and takes one round of them. Twice: once to learn how long a round is, then with the body in time with it.
    One whose rules say `inStep` goes a third time, so that a round of its act begins as its first foot comes down; one with `weight` too (weight.py), for
    by then it is known which feet carry it when."""
    if not rig.legs:
        n = round(rig.rules["round"][int(fast)] * FPS)
        r = runner(rig)
        done = heavy(rig, [acts.GO[rig.who](rig, f / n, fast) for f in range(n)], 1 / FPS, round_=True)
        return [(*r.step(1 / FPS, (0, 0, 0), 0.0, done[f % n]), [], speed, 0.0) for f in range(n + 1)]
    own = recorded.of(rig).get("Run" if fast else "Walk")
    if own:
        n, r = round(own.long * FPS), runner(rig)
        print(f"  {own.what['from']} {own.take_at[0]:.2f} to {own.take_at[1]:.2f} s: a person at {own.person:.1f} m/s, steps {own.ahead:.2f} times as long for its legs, a round of {own.long:.2f} s", flush=True)
        out = []
        for f in range(-20, n + 1):
            G, J = r.step(1 / FPS, (0, 0, 0), 0.0, acts.going(rig, (f % n) / n, fast))
            out.append((G, J, list(r.stands), speed, r.missed))
        out = out[20:]
        on = [q[2] for q in out]                                           # (the moment it comes down or leaves is neither)
        return [(*q[:2], [all(on[(f + o) % n][k] for o in ((-2, -1, 0, 1, 2) if fast else (-1, 0, 1))) for k in range(len(q[2]))], *q[3:]) for f, q in enumerate(out)]
    fine, go = 4, acts.GO[rig.who]
    n, count, down, on = 0, 0, 0.0, None
    for again in (False, True, True)[:3 if rig.rules.get("inStep") or "weight" in rig.rules else 2]:
        shift, rig.round = round(down * n), n / fine / FPS
        r = Runner(rig)
        seen, x = [], 0.0
        whole, was = n if again else 1, True
        done = heavy(rig, [go(rig, ((f - shift) % whole) / whole, fast) for f in range(whole)], 1 / FPS / fine, round_=True) if again else [Act(rig)]
        if on is not None:
            for a, (ahead, left, up, pitch, roll) in zip(done, borne(rig, *on, 1 / FPS / fine, fast)):
                a.body(ahead=ahead, left=left, up=up, pitch=pitch, roll=roll)
        for f in range(FPS * fine * 9):
            x += speed / FPS / fine
            G, J = r.step(1 / FPS / fine, (x, 0, 0), 0.0, done[f % whole])
            if again and r.stands and r.stands[0] and not was:
                down = (f % whole) / whole
            was = not r.stands or r.stands[0]
            if f > FPS * fine * 5:
                seen.append((G, J - (x, 0, 0), list(r.stands), r.missed))
        if again and "weight" in rig.rules:                                    # by where each foot is in the round: (does it carry, where is it)
            hands = [rig.at[rig.limbs[leg][-1]] for leg in rig.legs]
            last = sorted(((FPS * fine * 5 + 1 + k) % whole, k) for k in range(len(seen) - whole, len(seen)))
            on = [seen[k][2] for _, k in last], np.stack([seen[k][1][hands] for _, k in last])[..., [1, 0, 2]] * (1, -1, 1)
        ends = [rig.at[b] for leg in rig.legs for b in rig.limbs[leg][1:]]
        J = np.array([q[1][ends] for q in seen])
        if again:
            i = min(range(0, 160, 2), key=lambda a: np.abs(J[a] - J[a + n]).max())
            off = np.abs(J[i] - J[i + n]).max()
        else:
            off, n, i = min((np.abs(J[a] - J[a + m]).max() + 0.0004 * m / fine, m, a) for m in range(60, 620, fine) for a in range(0, 160, 16))
    count = round(n / fine)
    print(f"  round of {n / fine / FPS:.3f} s, its ends {off * 1000:.0f} mm apart, {rig.legs[0]} comes down at {down:.2f} of it")
    back = seen[i + n][1] - seen[i][1]
    out = []
    for k in range(count + 1):
        G, Jk, st, miss = seen[i + round(k * n / count)]
        out.append((G, Jk - back * (k / count), st, speed, miss))
    out[-1] = out[0]
    return out


def solids(rig):
    """Each bone as five balls, and which pairs of bones have no business in one another."""
    keep = [i for i, n in enumerate(rig.names) if not ("_F" in n and n[-1] in "ab" and "_Fore" not in n) and not n.startswith(("Bell", "Bulb", "Mouth", "Lid", "Lip", "Brow", "Gill", "Eye", "Tongue", "Teeth", "Splint", "Net", "Bit", "Cloth", "Hang", "Mane", "Hair", "Ear", "Nose", "Belly", "Feeler")) and not n.endswith(("_Lid", "_Eye"))]
    t = np.linspace(0.1, 0.9, 5)
    rad = (rig.size[keep, 0, None] * (1 - t) + rig.size[keep, 1, None] * t)
    at = rig.head[keep, None] * (1 - t[None, :, None]) + rig.tail[keep, None] * t[None, :, None]
    m = len(keep)
    d = np.linalg.norm(at.reshape(-1, 3)[:, None] - at.reshape(-1, 3)[None], axis=2) - (rad.reshape(-1)[:, None] + rad.reshape(-1)[None])
    gap = d.reshape(m, 5, m, 5).min((1, 3))
    apart = np.triu(gap > 0.004, 1)

    def way(i):
        out = [i]
        while rig.parent[out[-1]] >= 0:
            out.append(int(rig.parent[out[-1]]))
        return out
    for a in range(m):
        for b in range(a + 1, m):
            wa, wb = way(keep[a]), way(keep[b])
            c = next(x for x in wa if x in wb)
            if wa.index(c) + wb.index(c) <= 2:
                apart[a, b] = False
    return keep, t, rad.reshape(-1), apart


def give_way(rig, frames, round_):
    """What may give way (raised arms, ribs) leans about its root, a little before and after, so that nothing passes through it."""
    if not rig.soft:
        return frames
    keep, t, rad, apart = solids(rig)
    apart = apart | apart.T
    G, J = np.array([f[0] for f in frames]), np.array([f[1] for f in frames])
    m, count = len(keep), len(frames)
    under = [[i] + rig.all_below(i) for i in rig.soft]
    of = np.full(m, -1)
    for k, u in enumerate(under):
        of[[keep.index(b) for b in u if b in keep]] = k
    apart &= ~((of[:, None] == of[None]) & (of[:, None] >= 0)) & ((of[:, None] >= 0) | (of[None] >= 0))
    pairs = np.array([(a, b) for a, b in zip(*np.nonzero(apart)) if of[a] >= 0])
    r = rad.reshape(m, 5)
    lean = np.zeros((count, len(under), 3))
    bell = np.exp(-0.5 * (np.arange(-9, 10) / 3.0) ** 2)
    bell /= bell.sum()

    def leaned():
        g, j = G.copy(), J.copy()
        for k, u in enumerate(under):
            a = np.linalg.norm(lean[:, k], axis=1)
            n = lean[:, k] / np.maximum(a, 1e-9)[:, None]
            K = np.zeros((count, 3, 3))
            K[:, 0, 1], K[:, 0, 2], K[:, 1, 2] = -n[:, 2], n[:, 1], -n[:, 0]
            K -= K.transpose(0, 2, 1)
            R = np.eye(3) + np.sin(a)[:, None, None] * K + (1 - np.cos(a))[:, None, None] * K @ K
            root = J[:, u[0]][:, None]
            j[:, u] = root + np.einsum("fij,fnj->fni", R, J[:, u] - root)
            g[:, u] = np.einsum("fij,fnjk->fnik", R, G[:, u])
        return g, j
    for turn in range(60):
        g, j = leaned()
        ends = j[:, keep] + np.einsum("fnij,nj->fni", g[:, keep], (rig.tail - rig.head)[keep])
        p = j[:, keep][:, :, None] * (1 - t[None, None, :, None]) + ends[:, :, None] * t[None, None, :, None]
        push, most = np.zeros_like(lean), np.zeros((count, len(under)))
        for a, b in pairs:
            d = p[:, a][:, :, None] - p[:, b][:, None]
            far = np.linalg.norm(d, axis=3)
            deep = (r[a][:, None] + r[b][None] + 0.006 - far).reshape(count, 25)
            w = deep.argmax(1)
            at = np.arange(count)
            hit = deep[at, w] > 0
            if not hit.any():
                continue
            k = of[a]
            arm = p[at, a, w // 5] - J[:, under[k][0]]
            axis = np.cross(arm, d.reshape(count, 25, 3)[at, w] / np.maximum(far.reshape(count, 25)[at, w], 1e-6)[:, None])
            by = axis / np.maximum((axis ** 2).sum(1), 0.02)[:, None] * np.maximum(deep[at, w], 0)[:, None] * (0.6 if of[b] >= 0 else 1.0)
            better = hit & (deep[at, w] > most[:, k])
            push[better, k] = push[better, k] * 0.5 + by[better]
            most[better, k] = deep[at, w][better]
        if most.max() < 0.014:
            break
        big = np.linalg.norm(push, axis=2, keepdims=True)
        lean += push * np.minimum(1, 0.15 / np.maximum(big, 1e-9)) * 1.4
        for k in range(len(under)):
            for x in range(3):
                line = lean[:-1, k, x] if round_ else lean[:, k, x]
                line = np.convolve(np.pad(line, 9, "wrap" if round_ else "edge"), bell, "valid")
                lean[:, k, x] = np.append(line, line[0]) if round_ else line
    g, j = leaned()
    return [(g[f], j[f], *frames[f][2:]) for f in range(count)]


def off_the_ground(rig, frames):
    """Those of stone and the like: an arm that would go into the ground lifts about its shoulder, and what is still under comes up as a whole."""
    skin = np.arange(0, len(rig.P), 2)
    own = rig.I[skin, 0]
    arms = [rig.at[chain[0]] for name, chain in rig.limbs.items() if name not in rig.legs and name != "Neck"]
    under = [[i] + rig.all_below(i) for i in arms]
    G, J = np.array([f[0] for f in frames]), np.array([f[1] for f in frames])
    count = len(frames)

    def soft(x):                                            # early and late enough, and never less than it needs
        w = np.max([np.pad(x, 5, "edge")[k:k + count] for k in range(11)], 0)
        return np.convolve(np.pad(w, 5, "edge"), np.hanning(13)[1:-1] / 6.0, "valid")
    low = np.array([[-np.min(rig.skin(G[f], J[f], skin[np.isin(own, u)])[:, 2], initial=1.0) for u in under] for f in range(count)]).reshape(count, len(under))
    for k, u in enumerate(under):
        if low[:, k].max() < 0.005:
            continue
        for _ in range(3):
            by = np.zeros(count)
            axes = np.zeros((count, 3))
            for f in range(count):
                p = rig.skin(G[f], J[f], skin[np.isin(own, u)])
                q = p[p[:, 2].argmin()] - J[f, u[0]]
                axes[f] = np.cross(q, (0, 0, 1))
                flat = np.linalg.norm(axes[f])
                by[f] = min(0.5, max(0.0, 0.002 - p[:, 2].min()) / max(flat, 0.15))
                axes[f] /= max(flat, 1e-6)
            by = soft(by)
            for f in np.nonzero(by > 1e-5)[0]:
                x, y, z = axes[f]
                K = np.array(((0, -z, y), (z, 0, -x), (-y, x, 0)))
                R = np.eye(3) + math.sin(by[f]) * K + (1 - math.cos(by[f])) * K @ K
                J[f, u], G[f, u] = J[f, u[0]] + (J[f, u] - J[f, u[0]]) @ R.T, R @ G[f, u]
    deep = np.array([-min(0.0, rig.skin(G[f], J[f], skin)[:, 2].min()) for f in range(count)])
    if deep.max() > 0.012:
        J[:, :, 2] += soft(np.maximum(0, deep - 0.003))[:, None]
    return [(G[f], J[f], *frames[f][2:]) for f in range(count)]


def fixed(rig):
    """Nails, claws and teeth: their points that sit in the skin at rest, and the skin each sits in."""
    from scipy.spatial import cKDTree
    hard, skin = (np.unique(rig.F[rig.d["slot"] == k]) for k in (1, 0))
    far, at = cKDTree(rig.P[skin]).query(rig.P[hard])
    a, b = rig.I[hard, 0], rig.I[skin[at], 0]
    kin = (a == b) | (rig.parent[a] == b) | (rig.parent[b] == a)   # not a tooth beside an arm that lies there
    kin &= (a == b) | (a != rig.at.get("Jaw", -1))              # nor a tusk's side that only touches a lip
    kin &= (a != rig.at.get("Jaw", -1)) | (rig.W[skin[at], 0] > 0.95)
    held = np.nonzero((far < 0.004) & kin & np.isin(a, [i for i, n in enumerate(rig.names) if "_F" in n and "_Fore" not in n or n.startswith("Jaw")]))[0]
    return hard[held], skin[at[held]]


class Robe:
    """Legs under a robe: how far any of them has come out through it."""

    def __init__(self, rig):
        first = np.array(rig.names)[rig.I[:, 0]]
        round_ = {rig.names[i] for a, b, ring in sheets(rig, range(len(rig.names))) if ring >= 0 for i in (a, b)}
        cloth = np.isin(first, list(round_))
        self.legs = np.nonzero(np.isin(first, [leg + part for leg in rig.legs for part in ("_Upper", "_Fore")]))[0]
        self.on = bool(cloth.any() and len(self.legs)) and not rig.rules.get("open")      # (a loincloth hides no thigh)
        if not self.on:
            return
        N = np.zeros_like(rig.P)
        for k in range(3):
            np.add.at(N, rig.F[:, k], np.cross(rig.P[rig.F[:, 1]] - rig.P[rig.F[:, 0]], rig.P[rig.F[:, 2]] - rig.P[rig.F[:, 0]]))
        self.N = N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
        away = (rig.P - rig.head[0]) * (1, 1, 0)
        away /= np.maximum(np.linalg.norm(away, axis=1, keepdims=True), 1e-9)
        self.cloth = np.nonzero(cloth & ((self.N * away).sum(1) > 0.4))[0][::2]
        self.legs = self.legs[::max(1, len(self.legs) // 1500)]
        self.rig = rig

    def out(self, G, J):
        from scipy.spatial import cKDTree
        q, p = self.rig.skin(G, J, self.cloth), self.rig.skin(G, J, self.legs)
        n = np.einsum("nij,nj->ni", G[self.rig.I[self.cloth, 0]], self.N[self.cloth])
        far, at = cKDTree(q).query(p, k=6)
        deep = ((p[:, None] - q[at]) * n[at]).sum(2).min(1)                 # outside of all the cloth that is near
        deep[(p[:, 2] < q[at[:, 0], 2] - 0.005) | (far[:, 0] > 0.15)] = 0   # what comes out under its hem may
        i = int(deep.argmax())
        return max(0.0, float(deep[i])), self.rig.names[self.rig.I[self.legs[i], 0]]


def mended(rig, frames, round_):
    """A shin that shows through a robe for a frame or two: the robe hangs there as between the clean frames before and after."""
    robe = Robe(rig)
    if not robe.on:
        return frames
    n = len(frames) - 1 if round_ else len(frames)
    bad = np.array([robe.out(*q[:2])[0] > 0.006 for q in frames[:n]])
    if not bad.any() or bad.mean() > 0.4:
        return frames
    ids = [i for i, q in enumerate(rig.names) if q.startswith("Cloth")]
    par = np.asarray(rig.parent)
    local = [np.einsum("nji,njk->nik", q[0][par[ids]], q[0][ids]) for q in frames[:n]]
    good, out = np.flatnonzero(~bad), list(frames[:n])
    for f in np.flatnonzero(bad):
        off = (good - f) % n if round_ else good - f
        after = good[np.where(off > 0, off, 10 ** 6).argmin()] if (off > 0).any() else good[-1]
        back = (f - good) % n if round_ else f - good
        before = good[np.where(back > 0, back, 10 ** 6).argmin()] if (back > 0).any() else good[0]
        x, y = (f - before) % n, (after - f) % n
        if x + y > 12:
            continue
        L = [blend(p, q, x / (x + y)) for p, q in zip(local[before], local[after])]
        G, J = out[f][0].copy(), out[f][1].copy()
        for i, l in zip(ids, L):                                           # (a bone's parent comes before it)
            p = par[i]
            J[i] = J[p] + G[p] @ (out[f][0][p].T @ (out[f][1][i] - out[f][1][p]))
            G[i] = G[p] @ l
        if robe.out(G, J)[0] < robe.out(*out[f][:2])[0]:
            out[f] = (G, J, *out[f][2:])
    return out + [out[0]] if round_ else out


def look(rig, name, frames):
    robe, bare = Robe(rig), (0.0, "")
    nail, bed = fixed(rig)
    loose = (0.0, "")
    keep, t, rad, apart = solids(rig)
    hands = {}
    for leg in rig.legs:
        own = [i for i, n in enumerate(rig.names) if n == leg + "_Hand" or n.startswith(leg + "_F") and n[-1] in "ab" and "Fore" not in n]
        hands[leg] = np.nonzero((rig.W[:, 0] > 0.97) & np.isin(rig.I[:, 0], own))[0][::7]
    worn = np.array([n.startswith(("Cloth", "Hang", "Mane", "Hair")) for n in rig.names])      # what it wears may drag along the ground and fly
    slid = sunk = jump = clip = miss = (0.0, "")
    old = None
    pair = rad[:, None] + rad[None]
    skin = np.nonzero(np.arange(len(rig.P)) % 3 == 0)[0]
    limb = np.array([i for i, n in enumerate(rig.names) if n.endswith(("_Fore", "_Hand")) and rig.parent[i] >= 0], int)      # (no arm gets longer as it reaches)
    long, torn = np.linalg.norm(rig.head[limb] - rig.head[rig.parent[limb]], axis=1) if len(limb) else None, (0.0, "")
    for f, (G, J, stands, pace, missed) in enumerate(frames):
        if len(limb):
            off = np.abs(np.linalg.norm(J[limb] - J[rig.parent[limb]], axis=1) - long)
            if off.max() > torn[0]:
                torn = (off.max(), f"{rig.names[limb[off.argmax()]]} frame {f}")
        p = rig.skin(G, J, skin)
        if f % 4 == 0 and len(nail):
            off = np.linalg.norm(rig.skin(G, J, nail) - rig.skin(G, J, bed), axis=1)
            i = int(off.argmax())
            if off[i] > loose[0]:
                loose = (off[i], f"{rig.names[rig.I[nail[i], 0]]} frame {f}")
        p[worn[rig.I[skin, 0]], 2] += 9.0 if name == "Death" and "hem" in rig.rules else 0.20 if "hem" in rig.rules else 0.08
        low = int(np.argmin(p[:, 2]))
        if -p[low, 2] > sunk[0]:
            sunk = (-p[low, 2], f"{rig.names[rig.I[skin[low], 0]]} frame {f}")
        if missed > miss[0] and not (name == "Death" and f > 30 or name == "Spring"):
            miss = (missed, f"frame {f}")
        feet = {leg: rig.skin(G, J, hands[leg]) for leg in rig.legs}
        if old is not None:
            for i, leg in enumerate(rig.legs):
                if stands and stands[i] and old[1][i]:
                    d = np.linalg.norm(feet[leg] + np.array((pace / FPS, 0, 0)) - old[0][leg], axis=1) if len(feet[leg]) else np.zeros(1)
                    d = d.min() if name in recorded.of(rig) else d.max()     # (a person's foot rolls over its toes)
                    if d > slid[0]:
                        slid = (d, f"{leg} frame {f}")
            v = np.linalg.norm(J - old[2] + np.array((pace / FPS, 0, 0)), axis=1) * FPS
            v[worn] *= 0.8
            i = int(v.argmax())
            if v[i] > jump[0]:
                jump = (v[i], f"{rig.names[i]} frame {f}")
        old = (feet, stands, J)
        if robe.on and f % 3 == 0 and name != "Death":      # (a robed body falls by the game's own rule: limp.py)
            deep, of = robe.out(G, J)
            if deep > bare[0]:
                bare = (deep, f"{of} frame {f}")
        tails = J + np.einsum("nij,nj->ni", G, rig.tail - rig.head)
        at = (J[keep, None] * (1 - t[None, :, None]) + tails[keep, None] * t[None, :, None]).reshape(-1, 3)
        q = np.sqrt(np.maximum(0, (at ** 2).sum(1)[:, None] + (at ** 2).sum(1)[None] - 2 * at @ at.T))
        deep = np.where(apart, (pair - q).reshape(len(keep), 5, len(keep), 5).max((1, 3)), 0)
        w = np.unravel_index(deep.argmax(), deep.shape)
        if deep[w] > clip[0]:
            clip = (deep[w], f"{rig.names[keep[w[0]]]} in {rig.names[keep[w[1]]]} frame {f}")
    if name in AIR:
        slid = sunk = miss = (0.0, "")
    if name != "Death":
        sunk = (max(0.0, sunk[0] - rig.rules.get("hover", 0.0)), sunk[1])   # the game hangs it that much higher
    if name in rig.rules.get("sits", ()):                  # flat on its floor: what is under that is out of sight
        sunk = (0.0, sunk[1])
    if name in rig.rules.get("hides", ()):                 # and what is folded up inside it
        clip = (0.0, clip[1])
    good = slid[0] < (0.010 if name == "Run" else 0.006) * max(1.0, rig.P[:, 2].max() / 3.5) and sunk[0] < 0.014 and jump[0] < rig.rules.get("fastest", 45) and clip[0] < rig.rules.get("thin", 0.022) and miss[0] < 0.03 and loose[0] < 0.025 and torn[0] < 0.006 and bare[0] < 0.014
    print(f"{'ok  ' if good else 'BAD '}{name:11}{len(frames):4} slid {slid[0] * 1000:.0f} {slid[1]} | sunk {sunk[0] * 1000:.0f} {sunk[1]} | fastest {jump[0]:.0f} m/s {jump[1]} | clip {clip[0] * 1000:.0f} {clip[1]} | short {miss[0] * 1000:.0f} {miss[1]} | loose {loose[0] * 1000:.0f} {loose[1]} | stretched {torn[0] * 1000:.0f} {torn[1]} | through its robe {bare[0] * 1000:.0f} {bare[1]}", flush=True)
    return good


def one(k):
    if k in ("Walk", "Run"):
        pace, fast = RIG.rules[k.lower()], float(k == "Run")
        v = swung(RIG, give_way(RIG, loop(RIG, pace, fast), True), pace, round_=True, ground=LOW)
        v = mended(RIG, v, True)
    else:
        pace, v = 0.0, give_way(RIG, act(RIG, *acts.clips(RIG)[k][:2], k in AIR, k in RIG.rules.get("sits", ())), False)
        if RIG.who in STIFF and k not in AIR:
            v = off_the_ground(RIG, v)
        down = np.clip((np.arange(len(v)) / FPS - 0.12) / 0.45, 0, 1) if RIG.rules.get("drags") and k == "Death" else None      # it goes down on what hangs on it
        v = swung(RIG, v, round_=k == "Idle", ground=LOW if down is None else LOW + 0.055 * down, calm=down)
        v = v if k == "Death" else mended(RIG, v, False)
    return k, look(RIG, k, v), pace, np.array([f[0] for f in v], np.float32), np.array([f[1] for f in v], np.float32)


if __name__ == "__main__":
    from multiprocessing import get_context
    RIG = Rig(sys.argv[2], sys.argv[1])
    LOW = RIG.rules.get("hem", 0.0 if RIG.rules.get("drags") else None)      # what hangs so low that it lies on the ground
    PATH, ONLY = os.path.join(sys.argv[2], "Moves.npz"), sys.argv[3:]
    with get_context("fork").Pool(min(4, os.cpu_count() or 1)) as pool:
        ALL = pool.map(one, [k for k in (*acts.clips(RIG), "Walk", "Run") if not ONLY or k in ONLY], 1)
    HAD = dict(np.load(PATH)) if ONLY and os.path.exists(PATH) else {}
    PACES = dict(zip((str(n) for n in HAD.get("names", [])), HAD.get("paces", [])))
    for k, _, pace, G_, J_ in ALL:
        PACES[k], HAD[k + "_G"], HAD[k + "_J"] = pace, G_, J_
    HAD.update(names=list(PACES), paces=list(PACES.values()))
    np.savez(PATH, **HAD)
    sys.exit(0 if all(q[1] for q in ALL) else 1)
