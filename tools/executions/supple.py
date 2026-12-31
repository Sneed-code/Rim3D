"""Fluid arms (sneed 2026-12-28: "none of the arms on the executions have fluid movement like some other stuff i have seen in game"). One rule for every arm of every execution, after
the clip is put together. Measured against the recorded swings in the game (armlife.py) ours stood still up to a third of the time and collarbone and wrist hardly took part, because
an arm that is led to a place moves as one stiff rod. So each part of the arm has weight of its own:

    the shoulder goes along      the collarbone lifts and turns with the upper arm, a quarter of the way (COLLAR)
    nothing stops dead           elbow, hand and weapon lag behind when the arm sets off and swing out when it stops, each on its own spring (WEIGHT)
    nothing is quite still       a hand that waits drifts and its elbow works, also while it holds something (DRIFT)

A hand stays exactly where it holds, hits or leans (locks), and the second hand on a haft goes with the first."""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from man import *
from live import by, even, vec

COLLAR = .24
WEIGHT = dict(hand=(2.0, .42, .11), elbow=(2.4, .38, .09), wrist=(2.7, .36, 30.))      # swings a second, how fast it dies down, how far at most (m, m, degrees)
DRIFT = dict(hand=.014, elbow=.035, wrist=4.)


def swung_out(a, hz, damp, most):
    """What a weight on a spring lags behind and swings past the point that carries it; a: that point's acceleration, frame by frame."""
    w, n, d, v, out = 2 * np.pi * hz, 6, np.zeros(3), np.zeros(3), []
    for x in a:
        for _ in range(n): v = v + (-w * w * d - 2 * damp * w * v - x) / FPS / n; d = d + v / FPS / n
        out.append(d.copy())
    out = np.array(out); far = np.linalg.norm(out, axis=1)[:, None] + 1e-9; return out / far * most * np.tanh(far / most)


def push(x): return np.gradient(np.gradient(even(x, .025), axis=0), axis=0) * FPS * FPS


def spin(Q):
    """The turning of a bone in the world: its angular acceleration (radians)."""
    w = np.array([vec(b @ a.T) for a, b in zip(Q[:-1], Q[1:])] + [np.zeros(3)]) * FPS; return np.gradient(even(w, .025), axis=0) * FPS


def drift(n, rng, size): T = np.arange(n) / FPS; return np.array([sum(np.sin(2 * np.pi * f * T + rng.uniform(0, 6.3)) / (i + 1.2) for i, f in enumerate((.31, .57, .93))) for _ in range(3)]).T * size * .6


def between_stances(T, ends=.5): return np.array([float(ease(0, .25, t)) * (1 - float(ease(T[-1] - ends, T[-1] - .03, t))) for t in T])      # `on` for an act: begins and ends exactly on the stance's own pose


def supple(m, P, R, locks={}, haft=None, on=None, seed=3, much=1., still={}):
    """(joints, turns). locks: hand -> how firmly it stays where it is, frame by frame; haft: how much the left hand rides along with the right one; on: how much of the rule counts;
    still: hand -> how firmly it also keeps its turn (without it: as `locks`)."""
    P, R = np.array(P, float), np.array(R, float); n = len(P); on = np.ones(n) if on is None else np.asarray(on, float); rng = np.random.default_rng(seed); go, turn, bend, collar = {}, {}, {}, {}; C = R[:, m.i["Spine2"]] @ m.R0[m.i["Spine2"]].T
    for S in ("Left", "Right"):
        a, b, c = (m.i[S + k] for k in ("Arm", "ForeArm", "Hand")); free = (1 - np.clip(locks.get(S, np.zeros(n)), 0, 1)) * on * much; loose = (1 - np.clip(still.get(S, locks.get(S, np.zeros(n))), 0, 1)) * on * much
        go[S] = (swung_out(push(P[:, c]), *WEIGHT["hand"]) + drift(n, rng, DRIFT["hand"])) * free[:, None]; bend[S] = (swung_out(push(P[:, b]), *WEIGHT["elbow"]) + drift(n, rng, DRIFT["elbow"])) * on[:, None] * much
        z, d, most = WEIGHT["wrist"]; turn[S] = (swung_out(spin(R[:, c] @ m.R0[c].T), z, d, np.radians(most)) + np.radians(drift(n, rng, DRIFT["wrist"]))) * loose[:, None]
        u = np.array([unit(q.T @ (x[b] - x[a])) for q, x in zip(C, P)]); mean = unit(u.mean(0)); collar[S] = even(np.array([vec(between(mean, x)) if x @ mean > -.9 else np.zeros(3) for x in u]), .05) * COLLAR * on[:, None] * much
    Ps, Rs = [], []
    for f in range(n):
        r = R[f].copy(); hip = P[f, m.i["Hips"]]
        for S in ("Right", "Left"):
            a, b, c = (m.i[S + k] for k in ("Arm", "ForeArm", "Hand")); X = m.fk(r, hip); to = P[f, c] + go[S][f]; hand = by(turn[S][f]); u = unit(P[f, c] - P[f, a]); out = P[f, b] - P[f, a]; out = out - u * (out @ u); d = bend[S][f] - u * (bend[S][f] @ u); size = np.linalg.norm(d) + 1e-9; most = .6 * np.linalg.norm(out)      # an arm held nearly straight has no elbow to swing: it would flick round
            if S == "Left" and haft is not None and haft[f] > .001:
                q = m.i["RightHand"]; T = r[q] @ R[f, q].T; to = to * (1 - haft[f]) + (X[q] + T @ (P[f, c] - P[f, q])) * haft[f]; hand = halfway(hand, T, float(haft[f]))
            m.turn(r, S + "Shoulder", C[f] @ by(collar[S][f]) @ C[f].T); X = m.fk(r, hip); s = X[a]; m.limb(r, X, (S + "Arm", S + "ForeArm", S + "Hand"), to, pole=out + d * min(1., most / size))
            for k in m.kids[c]: r[k] = hand @ R[f, k]
        Ps.append(m.fk(r, hip)); Rs.append(r)
    return np.array(Ps), np.array(Rs)
