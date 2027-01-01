"""Nobody hunches (sneed 2026-12-27: "why is the pawns shoulders hunched"). Many recorded stances pull the shoulders up to the ears, two-handed ones
most of all. One rule for every clip on every body: a shoulder may rise above where it hangs only as far as its own arm is raised (as real collarbones do);
what is more is taken away (and one that has sunk is lifted), and the arm reaches the same place from the lower shoulder, so that hands stay on their weapon.
Under a lifted shoulder an arm that just hangs at the side comes along. The same rule as the game's own (ShoulderHang.cpp): change both or neither.

    raised(H, D, X) -> [(how far the collarbone is up, how far it may be)] left, right, in degrees
    ease(H, D, X)   -> (D, X) with both shoulders let down"""
import numpy as np
from body import BONES, PAR
from pose import I, between

FREE, FULL = 6., 36.        # degrees up with the arm hanging, and with it straight up
LOW, HIGH = 30., 165.       # the arm's own angle from hanging where that begins and ends
SOFT = 4.                   # the limit is rounded by so much, or a shoulder would stop dead at it
DOWN = -5.                  # nor may one hang lower than this: some recordings let it sink into the ribs
KEPT = .1                   # of what is too much, so much stays: somebody tense looks a little tense
N = len(BONES)


def _within(b, a):
    while b >= 0 and b != a: b = PAR[b]
    return b == a


KIDS = {b: [k for k in range(N) if _within(k, b)] for d in "lr" for b in (I["clavicle_" + d], I["upperarm_" + d], I["lowerarm_" + d], I["hand_" + d])}
unit = lambda v: v / np.linalg.norm(v)
_s = lambda t: (lambda t: t * t * (3 - 2 * t))(np.clip(t, 0, 1))
up = lambda C, v: np.degrees(np.arcsin(np.clip(unit(v) @ C[:, 2], -1, 1)))


def _side(H, D, X, d):
    c, a, e = (I[n + d] for n in ("clavicle_", "upperarm_", "lowerarm_")); C = D[I["spine_03"]]; arm = up(C, X[e] - X[a]) + 90
    s = np.clip((arm - LOW) / (HIGH - LOW), 0, 1); return up(C, X[a] - X[c]) - up(np.eye(3), H[a] - H[c]), FREE + (FULL - FREE) * s


def raised(H, D, X): return [_side(H, D, X, d) for d in "lr"]


def ease(H, D, X):
    D, X = D.copy(), X.copy()
    for d in "lr":
        is_, may = _side(H, D, X, d); soft = lambda x: SOFT * np.log1p(np.exp(np.clip(x / SOFT, -30, 30))) * (1 - KEPT); over = soft(is_ - may) - soft(DOWN - is_)
        if abs(over) < .05: continue
        c, a, e, h = (I[n + d] for n in ("clavicle_", "upperarm_", "lowerarm_", "hand_")); C = D[I["spine_03"]]; v = X[a] - X[c]; flat = v - C[:, 2] * (v @ C[:, 2]); down = np.radians(up(C, v) - over)
        T = between(v, unit(flat) * np.cos(down) + C[:, 2] * np.sin(down)); hand, bend = X[h].copy(), X[e] - (X[a] + X[h]) / 2; hang = X[h] - X[a]; full = np.linalg.norm(X[e] - X[a]) + np.linalg.norm(X[h] - X[e]); free = _s((np.linalg.norm(hang) / full - .80) / .13) * _s((-unit(hang) @ C[:, 2] - .75) / .17) if over < 0 else 0; was = {k: D[k].copy() for k in KIDS[h]}; at = {k: X[k] - X[h] for k in KIDS[h]}
        D[c] = T @ D[c]; X[a] = X[c] + T @ v; hand += (T @ v - v) * free; l1, l2 = np.linalg.norm(X[e] - X[a] + (T @ v - v)), np.linalg.norm(X[h] - X[e]); go = hand - X[a]; far = min(np.linalg.norm(go), (l1 + l2) * .998); u = unit(go); w = bend - u * (bend @ u); w = unit(w) if np.linalg.norm(w) > 1e-4 else unit(np.cross(u, C[:, 0]))
        q = np.clip((l1 * l1 + far * far - l2 * l2) / (2 * l1 * far), -1, 1); elbow = X[a] + (u * q + w * np.sqrt(1 - q * q)) * l1; end = X[a] + u * far; x0, e0, at_ = X[a] - (T @ v - v), X[e].copy(), X[h].copy()
        T1, T2 = between(e0 - x0, elbow - X[a]), between(at_ - e0, end - elbow)
        for k in KIDS[a]:
            if k in was: D[k], X[k] = was[k], end + at[k]
            elif k in KIDS[e]: X[k] = elbow + T2 @ (X[k] - e0); D[k] = T2 @ D[k]
            elif k != a: X[k] = X[a] + T1 @ (X[k] - x0); D[k] = T1 @ D[k]
        D[a] = T1 @ D[a]
    return D, X
