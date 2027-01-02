"""Wrists, one rule for every made clip (sneed 2026-12-29: "their hands go crazy and rotate around the wrist"): a hand bends on its forearm no further than a real one,
and turns on it no faster. man.keep() runs it, so no clip is saved without it; weight.py checks the result on the drawn bodies."""
import numpy as np

FREE, MOST, FAST, FLIP = 55., 72., 900., 125.      # up to here a bend stays as it is, and never past that (degrees); degrees/s; bent further than this the pose says nothing: from the moments round it


def wrist(m, R, S):
    """(how the wrist is bent against the forearm, a vector of degrees; how far the hand is rolled about the forearm's length)"""
    from man import unit, between
    f, h = m.i[S + "ForeArm"], m.i[S + "Hand"]; Q = (R[f] @ m.R0[f].T).T @ R[h] @ m.R0[h].T; u = unit(m.H0[h] - m.H0[f]); r = Q @ u; w = np.cross(u, r); s = np.linalg.norm(w); T = between(u, r).T @ Q; q = unit(np.cross(u, [0, 0, 1.]))
    return w / max(s, 1e-9) * np.degrees(np.arctan2(s, r @ u)), float(np.degrees(np.arctan2(np.cross(q, T @ q) @ u, q @ T @ q)))


def bent(m, R, S, bend, roll):
    """The hand as the wrist has it, on this forearm."""
    from man import about
    f, h = m.i[S + "ForeArm"], m.i[S + "Hand"]; a = np.linalg.norm(bend); D = R[f] @ m.R0[f].T @ (about(bend, a) if a > .01 else np.eye(3)) @ about(m.H0[h] - m.H0[f], roll) @ m.R0[h]; by = D @ R[h].T
    for k in m.kids[h]: R[k] = by @ R[k]


def eased(m, P, Rs, fps=30):
    from man import ortho
    Rs = np.array(Rs); n = len(Rs); worst = [0., 0.]
    for S in ("Left", "Right"):
        W = [wrist(m, R, S) for R in Rs]; b = np.array([w[0] for w in W]); r = np.array([w[1] for w in W]); a = np.linalg.norm(b, axis=1); sure = a < FLIP
        if not sure.any(): sure[:] = True
        k = np.arange(n); r = np.interp(k, k[sure], np.degrees(np.unwrap(np.radians(r[sure])))); b = np.stack([np.interp(k, k[sure], c[sure]) for c in b.T], 1); a = np.linalg.norm(b, axis=1); r -= 360 * np.round(np.median(r) / 360)
        to = np.where(a > FREE, FREE + (MOST - FREE) * np.tanh((a - FREE) / (MOST - FREE)), a) if a.max() > MOST + .5 else a; V = np.concatenate([b * (to / np.maximum(a, 1e-6))[:, None], r[:, None]], 1); first = V.copy()
        for wide in (1., 1.5, 2., 3., 4., 6., 8.):       # where it goes too fast it takes longer
            fast = np.linalg.norm(np.diff(V, axis=0), axis=1) * fps > FAST
            if not fast.any(): break
            on = np.zeros(n); on[:-1] += fast; on[1:] += fast; g = np.arange(-int(4 * wide), int(4 * wide) + 1); w = np.exp(-.5 * (g / wide) ** 2); w /= w.sum(); pad = len(g) // 2; blur = lambda c: np.convolve(np.pad(c, pad, "edge"), w, "valid")
            near = np.array([on[max(0, i - int(2 * wide) - 1):i + int(2 * wide) + 2].max() > 0 for i in range(n)], float); near = np.clip(blur(near) * 1.0, 0, 1)[:, None]; V = V * (1 - near) + np.stack([blur(c) for c in V.T], 1) * near
        for f in range(n):
            if np.linalg.norm(V[f] - np.append(W[f][0], W[f][1])) < .5: continue
            bent(m, Rs[f], S, V[f, :3], V[f, 3])
            for j in m.kids[m.i[S + "Hand"]]: Rs[f][j] = ortho(Rs[f][j])
    return np.array([m.fk(R, X[m.i["Hips"]]) for R, X in zip(Rs, P)]), Rs
