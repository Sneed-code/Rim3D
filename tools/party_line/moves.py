"""Makes the Guess's movements for the game and looks each one over, frame by frame (docs/design/party-line.md "How it moves").

  python3 tools/party_line/moves.py <folder with Body.npz>      writes Moves.npz beside it, and exits 1 if a clip is not clean

Close by, the game plants the feet itself with the same solver (LegPlant), over whatever ground there is; these clips give it
the body, the blows and the far-off walk."""
import os
import sys

import numpy as np

import acts
from stride import LEGS, Rig, Runner, alive, blend, ease, prowl, rot

FPS = 60
GUARD = 0.55                                              # how low it holds itself in a fight
WALK, RUN = 3.2, 11.0                                     # metres a second


def with_guard(rig, got, k):
    """An act over the fighting stance: the body low, the elbows high."""
    (R, T), (turn, shift), own = got
    S, _ = rig.rest()
    t2, s2 = prowl(rig, S, k)
    return (np.einsum("nij,njk->nik", R, S), T), (turn @ t2, shift + s2 + np.array((0, 0, -0.30 * k))), own


def act(rig, fn, seconds, guard=GUARD):
    out = []
    r = Runner(rig)
    for f in range(-40, round(seconds * FPS) + 1):
        pose, extra, own = with_guard(rig, fn(rig, max(f, 0) / FPS), guard)
        r.own = own if f >= 0 else {}
        G, J = r.step(1 / FPS, (0, 0, 0), 0.0, pose, extra, hold=True)
        if f >= 0:
            out.append((G, J, list(r.stands), 0.0))
    return out


def folded(rig, frames, start=5):
    """In dying its arms go straight from where they were to where they end, each in its own time: no elbow swings round."""
    under = {leg: [i for i, n in enumerate(rig.names) if n.startswith(leg)] for leg in LEGS + ("Fifth",)}
    G0, G1 = frames[start][0], frames[-1][0]
    for f in range(start + 1, len(frames)):
        G, J, stands, pace = frames[f]
        G, J = G.copy(), J.copy()
        t = f / FPS
        for k, leg in enumerate(LEGS):
            s = float(ease([[start / FPS, 0], [0.40 + 0.05 * k, 0.72], [0.72 + 0.10 * k, 1], [2.2, 1]], t))
            beat = max(0.0, np.sin(t * (17 + 2 * k) + k * 1.9)) ** 5 * max(0.0, 1 - abs(t - 1.15) / 0.55)
            for i in under[leg]:
                p = rig.parent[i]
                was = blend(G0[p].T @ G0[i], G1[p].T @ G1[i], s)
                if "_F" in rig.names[i] and rig.names[i][-1] in "ab":
                    way = rig.tail[i] - rig.head[i]
                    was = was @ rot(np.cross(way, (0, 0, 1)), -30 * beat)
                G[i], J[i] = G[p] @ was, J[p] + G[p] @ (rig.head[i] - rig.head[p])
        frames[f] = (G, J, [False] * 4, pace)
    # A limb it would fall on is swept aside along the ground instead: turned about its hip as far as that takes.
    from scipy.ndimage import gaussian_filter1d, maximum_filter1d
    for leg in ("Fifth",) + LEGS:
        hip = under[leg][0]

        def swept(f, deg):
            G, J = frames[f][0], frames[f][1]
            Q = rot(G[0] @ np.array((0, 1.0, 0)), deg)
            j, g = J[hip] + (J[under[leg]] - J[hip]) @ Q.T, Q @ G[under[leg]]
            ends = j + np.einsum("nij,nj->ni", g, (rig.tail - rig.head)[under[leg]])
            return g, j, min(j[1:, 2].min() - 0.05, ends[1:, 2].min() - 0.012)
        need = np.zeros(len(frames))
        for f in range(start + 1, len(frames)):
            need[f] = min((a for a in range(-180, 181, 4) if swept(f, a)[2] >= 0), key=abs, default=0)
        need = np.sign(need.sum()) * np.maximum(0, np.sign(need.sum()) * need)
        wide = gaussian_filter1d(np.sign(need.sum()) * maximum_filter1d(np.abs(need), 15), 1.6)
        wide[:start] = 0
        for f in range(start + 1, len(frames)):
            g, j, _ = swept(f, wide[f] * min(1, (f - start) / 3))
            frames[f][0][under[leg]], frames[f][1][under[leg]] = g, j

        def raised(f, deg):
            G, J = frames[f][0], frames[f][1]
            far = J[under[leg]][:4].mean(0) - J[hip]
            Q = rot(np.cross((far[0], far[1], 0), (0, 0, 1.0)), deg)
            j, g = J[hip] + (J[under[leg]] - J[hip]) @ Q.T, Q @ G[under[leg]]
            ends = j + np.einsum("nij,nj->ni", g, (rig.tail - rig.head)[under[leg]])
            return g, j, min(j[1:, 2].min(), ends[1:, 2].min()) - 0.012
        need = np.zeros(len(frames))
        for f in range(start + 1, len(frames)):
            need[f] = next((a for a in range(0, 120, 2) if raised(f, a)[2] >= 0), 0)
        wide = np.maximum(gaussian_filter1d(maximum_filter1d(need, 5), 1.3), need)
        for f in range(start + 1, len(frames)):
            g, j, _ = raised(f, wide[f])
            frames[f][0][under[leg]], frames[f][1][under[leg]] = g, j
    return frames


def gait(rig, speed, fast):
    """A loop: runs until its steps repeat, takes the frames of one round of them and lays the ends together."""
    fine = 4
    r = Runner(rig)
    seen, x = [], 0.0
    for f in range(FPS * fine * 5):
        t = f / FPS / fine
        x += speed / FPS / fine
        R, T = alive(rig, t, 0.0, 0.0)
        turn, shift = prowl(rig, R, fast)
        G, J = r.step(1 / FPS / fine, (x, 0, 0), 0.0, (R, T), (turn, shift))
        if t > 3:
            seen.append((G, J - (x, 0, 0), list(r.stands)))
    legs = [rig.at[f"{leg}_{p}"] for leg in LEGS for p in ("Mid", "Fore", "Hand")]
    J = np.array([q[1][legs] for q in seen])
    off, n, i = min((np.abs(J[a] - J[a + n]).max() + 0.02 * (n < 40), n, a) for n in range(16, 200, fine) for a in range(0, 160, 4))
    count = max(4, round(n / fine))
    print(f"  loop of {n / fine / FPS:.3f} s, its ends {off * 1000:.0f} mm apart")
    out = []
    for k in range(count + 1):                            # its length in whole frames is a hair off: the pace is told to the game
        a = i + k * n / count
        lo = int(a)
        G, Jk, st = seen[lo]
        part = k / count
        back = J_whole(seen, i, n)
        out.append((G, Jk - back * part, st, speed))
    out[-1] = out[0]
    return out, n / fine / FPS / (count / FPS) * speed


def J_whole(seen, i, n):
    return seen[i + n][1] - seen[i][1]


CAPS = [("Body", 0.13), ("Hind1", 0.115), ("Chest1", 0.15), ("Neck1", 0.06), ("Neck2", 0.055), ("Ear", 0.10)]
LIMB = {"Upper": 0.040, "Mid": 0.032, "Fore": 0.026, "Hand": 0.020}


def gap(a0, a1, b0, b1):
    """The least way between two bones."""
    s = np.linspace(0, 1, 9)[:, None]
    p, q = a0 + (a1 - a0) * s, b0 + (b1 - b0) * s
    return np.linalg.norm(p[:, None] - q[None], axis=2).min()


def look(rig, name, frames, loop=False, floor=lambda x, y: 0.0, dt=1 / FPS, tell=True):
    """Slid feet, jumps, sunk skin and limbs through one another: the worst of each, and where."""
    hands = {leg: np.nonzero((rig.W[:, 0] > 0.97) & np.isin(rig.I[:, 0], [i for i, n in enumerate(rig.names) if n == leg + "_Hand" or n.startswith(leg + "_F") and n[-1] in "ab"]))[0][::5] for leg in LEGS}
    slid = sunk = jump = clip = (0.0, "")
    old = None
    speed = {}
    for f, (G, J, stands, pace) in enumerate(frames):
        p = rig.skin(G, J)
        deep = (np.array([floor(x, y) for x, y in p[::7, :2]]) - p[::7, 2]).max() if floor(0.123, 0.456) or tell is None else -p[:, 2].min()
        worst = int(np.argmin(p[:, 2]))
        if deep > sunk[0]:
            sunk = (deep, f"{rig.names[rig.I[worst, 0]]} frame {f}")
        tails = J + np.einsum("nij,nj->ni", G, rig.tail - rig.head)
        if old is not None:
            for i, leg in enumerate(LEGS):
                if stands[i] and old[1][i]:
                    d = np.linalg.norm(p[hands[leg]] + np.array((pace * dt, 0, 0)) - old[0][hands[leg]], axis=1).max()
                    if d > slid[0]:
                        slid = (d, f"{leg} frame {f}")
            v = np.linalg.norm(J - old[2] + np.array((pace * dt, 0, 0)), axis=1) / dt
            for i in np.nonzero(v > 80)[0]:
                if v[i] > jump[0]:
                    jump = (v[i], f"{rig.names[i]} frame {f}")
        old = (p, stands, J)
        parts = [(leg, k, J[rig.at[f"{leg}_{k}"]], tails[rig.at[f"{leg}_{k}"]], w) for leg in LEGS + ("Fifth",) for k, w in LIMB.items()]
        for leg, k, a, b, w in parts:
            w = w * (0.62 if leg == "Fifth" else 1)
            for n, rad in CAPS:
                if k == "Upper" and (n in ("Body", "Hind1", "Chest1") or leg == "Fifth") or leg == "Fifth" and n in ("Chest1", "Neck1"):
                    continue
                d = w + rad - gap(a, b, J[rig.at[n]], tails[rig.at[n]])
                if d > clip[0]:
                    clip = (d, f"{leg}_{k} in {n} frame {f}")
            for leg2, k2, a2, b2, w2 in parts:
                if leg2 > leg and not (k == k2 == "Upper"):
                    d = w + w2 * (0.62 if leg2 == "Fifth" else 1) - gap(a, b, a2, b2)
                    if d > clip[0]:
                        clip = (d, f"{leg}_{k} in {leg2}_{k2} frame {f}")
    good = slid[0] < 0.004 and sunk[0] < 0.012 and jump[0] == 0 and clip[0] < 0.012
    print(f"{'ok  ' if good else 'BAD '}{name:12} {len(frames):4} frames  slid {slid[0] * 1000:.1f} mm {slid[1]}  sunk {sunk[0] * 1000:.0f} mm {sunk[1]}  jump {jump[0]:.0f} m/s {jump[1]}  clip {clip[0] * 1000:.0f} mm {clip[1]}")
    return good


def clips(rig):
    out = {}
    calm = lambda rig, t: (alive(rig, t, 1.0), (np.eye(3), np.zeros(3)), {})
    out["Idle"] = act(rig, calm, 4.44, 0.0), 0.0
    out["Walk"] = gait(rig, WALK, 0.35)
    out["Run"] = gait(rig, RUN, 1.0)
    out["Attack"] = act(rig, lambda g, t: acts.rake(g, t, "R"), 0.46), 0.0
    out["AttackL"] = act(rig, lambda g, t: acts.rake(g, t, "L"), 0.46), 0.0
    out["AttackBite"] = act(rig, acts.bite, 0.42), 0.0
    out["Charge"] = act(rig, lambda g, t: acts.leap(g, t, 0.45), 0.45, 0.8), 0.0
    out["Hit"] = act(rig, acts.hit, 0.32), 0.0
    out["Roar"] = act(rig, acts.call, 1.5), 0.0
    out["Death"] = folded(rig, act(rig, acts.die, 2.2, 0.0)), 0.0
    return out


if __name__ == "__main__":
    RIG = Rig(sys.argv[1])
    ALL = clips(RIG)
    GOOD = [look(RIG, k, v) for k, (v, _) in ALL.items()]
    np.savez_compressed(os.path.join(sys.argv[1], "Moves.npz"), names=list(ALL), paces=[p for _, p in ALL.values()],
                        **{k + "_G": np.array([f[0] for f in v], np.float32) for k, (v, _) in ALL.items()}, **{k + "_J": np.array([f[1] for f in v], np.float32) for k, (v, _) in ALL.items()})
    sys.exit(0 if all(GOOD) else 1)
