"""Someone on their back or on their side is rolled onto their front, ready for the execution (victim.py plays on from the last frame). One real
recorded roll-over (CMU mocap 111_21), at the pace of a shove with the foot: slow until the weight tips over, then it falls by itself. The recorded
man (mirrored here) stopped just past his side; from there the body settles into the first frame of victim.py, no joint turning further than it has to.

    python3 tools/executions/roll.py [--write]     builds clips/ExecRollBack.npz and clips/ExecRollSide.npz; --write: their rows in MotionClips.json

Metres of the clip's own man (1.5 m). At the END he lies as victim.py begins, on the spot and with the head at -y; he rolls toward +x."""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from man import *
import victim

SOURCE = "cmu_111_21"
# name: clip row, end, (played at, recorded at), when it settles onto the front, from and to
MOVES = dict(ExecRollBack=("Motion_Exec_RollBack", 1.60, [(0., 7.75), (.30, 8.30), (.62, 9.05), (.92, 9.85), (1.20, 10.40), (1.60, 10.45)], (.66, 1.45)),
             ExecRollSide=("Motion_Exec_RollSide", 1.15, [(0., 9.45), (.25, 9.62), (.55, 10.05), (.80, 10.40), (1.15, 10.45)], (.22, 1.0)))
LOW = dict(Hand=.028, Foot=.045, ForeArm=.04, Leg=.055, Arm=.06, Hips=.075, Spine2=.09, Head=.05)   # how low a joint's middle can lie


def local(m, R):
    L = R.copy()
    for k in m.order:
        if m.par[k] >= 0: L[k] = R[m.par[k]].T @ R[k]
    return L


def world(m, L):
    R = L.copy()
    for k in m.order:
        if m.par[k] >= 0: R[k] = R[m.par[k]] @ L[k]
    return R


def lerp(A, B, w):
    """Each turn part of the way to another, the short way round."""
    out = []
    for a, b in zip(A, B):
        d = a.T @ b; c = np.clip((np.trace(d) - 1) / 2, -1, 1); ax = np.array([d[2, 1] - d[1, 2], d[0, 2] - d[2, 0], d[1, 0] - d[0, 1]]); out.append(a @ about(ax, np.degrees(np.arccos(c)) * w) if np.linalg.norm(ax) > 1e-6 else a)
    return np.array(out)


def mirrored(m):
    """The same man the other way round: he rolls over his right side, away from the killer, and lands with the upper leg drawn up, as victim.py begins."""
    F = np.diag([-1., 1., 1.]); o = [m.i[n.replace("Left", "#").replace("Right", "Left").replace("#", "Right")] for n in m.names]; D = m.R @ np.swapaxes(m.R0, 1, 2)[None]
    m.R = (F @ D[:, o] @ F) @ m.R0[None]; m.P = m.P[:, o] @ F; return m


def way(m, R): d = R[m.i["Hips"]] @ m.R0[m.i["Hips"]].T @ (m.H0[m.i["Neck"]] - m.H0[m.i["Hips"]]); return np.arctan2(d[1], d[0])


def grounded(m, Rs, P, share=1.):
    """Nobody lies in the ground: the body is lifted onto it, then hands and feet, elbows and knees. As much as is needed, softly in and out."""
    n = len(Rs); soft = np.exp(-.5 * (np.arange(-6, 7) / 2.5) ** 2); soft /= soft.sum(); most = lambda x: np.convolve(np.pad([max(x[max(0, i - 3):i + 4]) for i in range(len(x))], 6, "edge"), soft, "valid")
    X = [m.fk(R, h) for R, h in zip(Rs, P)]; up = most([max([0.] + [LOW[k] - x[m.i[k]][2] for k in ("Hips", "Spine2", "Head")] + [LOW["Arm"] - x[m.i[S + "Arm"]][2] for S in ("Left", "Right")]) for x in X]) * share; P = [h + [0, 0, u] for h, u in zip(P, up)]; moved = 0.
    for S in ("Left", "Right"):
        for c, low in (((S + "Arm", S + "ForeArm", S + "Hand"), LOW["Hand"]), ((S + "UpLeg", S + "Leg", S + "Foot"), LOW["Foot"])):
            X = [m.fk(R, h) for R, h in zip(Rs, P)]; lift = most([max(0., low - x[m.i[c[2]]][2]) for x in X]); rise = most([max(0., LOW[c[1][len(S):]] - x[m.i[c[1]]][2]) for x in X])
            for R, h, x, u, k in zip(Rs, P, X, lift, rise):
                if u + k > 1e-3: moved = max(moved, m.limb(R, x, c, x[m.i[c[2]]] + [0, 0, u], pole=x[m.i[c[1]]] - x[m.i[c[0]]] + [0, 0, 2 * k]))
    return np.array([m.fk(R, h) for R, h in zip(Rs, P)]), moved


FINGER, TOES, WRIST = .022, .022, 80.      # how low a finger's joint lies, and the ball of a foot in its shoe; how far a wrist bends


def laid(m, Rs, X):
    """Hands and feet lie ON the ground. grounded() keeps the wrists and ankles up, but the fingers of a hand that leans on it still pointed down
    into it: the hand folds up at the wrist until they lie flat, no further than a wrist goes, and what is left the arm makes up. Feet the same."""
    n = len(Rs); P = [x[m.i["Hips"]] for x in X]; soft = np.exp(-.5 * (np.arange(-6, 7) / 2.5) ** 2); soft /= soft.sum(); ease_in = lambda x: np.convolve(np.pad(x, 6, "edge"), soft, "valid"); most = lambda x: ease_in(np.array([max(x[max(0, i - 3):i + 4]) for i in range(len(x))]))
    for S in ("Left", "Right"):
        for end, arm, low, far in ((S + "Hand", (S + "Arm", S + "ForeArm", S + "Hand"), FINGER, WRIST), (S + "Foot", (S + "UpLeg", S + "Leg", S + "Foot"), TOES, 60.)):
            h = m.i[end]; tips = [k for k in m.kids[h] if k != h]; foot = end.endswith("Foot"); a = m.i[arm[1]]
            for _ in range(2):
                X = [m.fk(R, q) for R, q in zip(Rs, P)]; by, axes = [], []
                for R, x in zip(Rs, X):
                    D = R[h] @ m.R0[h].T; way = unit(m.H0[m.i[S + "ToeBase"]] - m.H0[h]) if foot else unit(m.H0[m.i[S + "HandMiddle1"]] - m.H0[h]); back = np.array([0, 0, 1.]); back = unit(back - way * (back @ way)); ax = D @ np.cross(way, back); up = 1. if (D @ back)[2] > -.15 else -1.
                    q = next((g for g in range(0, 100, 2) if min((about(ax, up * g) @ (x[k] - x[h]))[2] for k in tips) + max(x[h][2], LOW[end[len(S):]]) >= low), 0) if min(x[k][2] for k in tips) < low else 0; by.append(up * q); axes.append(ax)
                for R, ax, g in zip(Rs, axes, ease_in(np.array(by, float))):
                    if abs(g) < .3: continue
                    D, H = R[a] @ m.R0[a].T, R[h] @ m.R0[h].T; turn = within(D, about(ax, g) @ H, far) @ H.T
                    for c in m.kids[h]: R[c] = turn @ R[c]
            X = [m.fk(R, q) for R, q in zip(Rs, P)]
            for R, x, u in zip(Rs, X, most([max(0., low - min(x[k][2] for k in tips), LOW[end[len(S):]] - .004 - x[h][2]) for x in X])):
                if u > 1e-3: m.limb(R, x, arm, x[h] + [0, 0, u], pole=x[a] - x[m.i[arm[0]]] + [0, 0, u])
    return np.array([m.fk(R, q) for R, q in zip(Rs, P)])


OVERHEAD, TURNED, STRAIGHT = np.array([-.62, -.30, .72]), -10., 45.      # the arm he rolls over, half way, from the chest (his right, front, up); how far turned about itself and bent


def swing_arm(m, R, A, B, u):
    """The arm he rolls over goes up beside the head, or it would be under him, and comes out on the other side. Its place, its turn about itself and the
    bend of the elbow each go straight from the first pose through that to the last: turned bone by bone the short way an arm is wrung."""
    D = lambda Q, b: Q[m.i[b]] @ m.R0[m.i[b]].T; k = ("RightArm", "RightForeArm", "RightHand"); C = D(R, "Spine2"); a0 = unit(m.H0[m.i[k[1]]] - m.H0[m.i[k[0]]]); l0 = unit(m.H0[m.i[k[2]]] - m.H0[m.i[k[1]]]); axis = unit(np.cross(a0, [0, -1., 0]))
    R[m.i["RightShoulder"]] = C @ halfway(D(A, "Spine2").T @ D(A, "RightShoulder"), D(B, "Spine2").T @ D(B, "RightShoulder"), u) @ m.R0[m.i["RightShoulder"]]
    def lies(Q):
        X = m.fk(Q, np.zeros(3)); S = D(Q, "Spine2").T; v, w = (S @ unit(X[m.i[b]] - X[m.i[a]]) for a, b in (k[:2], k[1:])); P = between(a0, v); n = unit(np.cross(v, w)); h = P @ axis
        return v, np.degrees(np.arctan2(np.cross(h, n) @ v, h @ n)), np.degrees(np.arccos(np.clip(v @ w, -1, 1)))
    a, b = lies(A), lies(B); w = (1 - u) * (1 - 2 * u), 4 * u * (1 - u), u * (2 * u - 1); v = unit(a[0] * w[0] + unit(OVERHEAD) * w[1] + b[0] * w[2]); turned = a[1] * w[0] + TURNED * w[1] + b[1] * w[2]; bend = max(5., a[2] * w[0] + STRAIGHT * w[1] + b[2] * w[2])
    U = C @ about(v, turned) @ between(a0, v); h = U @ axis; R[m.i[k[0]]] = U @ m.R0[m.i[k[0]]]; R[m.i[k[1]]] = frame(about(h, bend) @ C @ v, h) @ frame(l0, axis).T @ m.R0[m.i[k[1]]]
    hand = D(R, k[1]) @ within(np.eye(3), halfway(D(A, k[1]).T @ D(A, k[2]), D(B, k[1]).T @ D(B, k[2]), u), 65.)
    for c in m.kids[m.i[k[2]]]: R[c] = hand @ D(B, k[2]).T @ B[c]


def build(name):
    clip, end, pace, (a, b) = MOVES[name]; m = mirrored(Man(SOURCE)); v, vP, vR, _ = victim.build(); last, lie = vR[0], vP[0][v.i["Hips"]]
    R, h = m.at(paced(pace, b)); Z = about((0, 0, 1), np.degrees(way(m, last) - way(m, R))); P, Rs = [], []; n = int(round(end * FPS)) + 1; goal = local(m, last); start = m.at(pace[0][1])[0]; bent = local(m, m.at(paced(pace, a - .30))[0]); z1 = Z @ h
    for f in range(n):
        t = f / FPS; R, hip = m.at(paced(pace, t)); R = np.array([Z @ r for r in R]); hip = Z @ hip - z1 * [1, 1, 0]; w = float(ease(a, b, t))
        # the chest and hips keep rolling the same way round; the limbs settle a little after them
        L = local(m, R); M = lerp(L, goal, float(ease(a + .06, b + .1, t))); r = m.i["Hips"]; M[r] = lerp(L[[r]], goal[[r]], w)[0]
        for k in ("Spine", "Spine1", "Spine2"): M[m.i[k]] = lerp(L[[m.i[k]]], goal[[m.i[k]]], w)[0]
        early = local(m, m.at(max(8.62, paced(pace, t)))[0])   # the arm on the killer's side lies over the chest, not where they stand
        if t < a:
            for k in m.kids[m.i["LeftShoulder"]]: M[k] = early[k]
        under = float(ease(a - .30, b - .1, t))   # the leg he rolls over trails: it is straight before the weight is on it
        for k in m.kids[m.i["RightUpLeg"]]: M[k] = lerp((bent if under > 0 else L)[[k]], goal[[k]], under)[0]
        R = world(m, M); swing_arm(m, R, np.array([Z @ r for r in start]), last, float(ease(0., b, t))); hip = hip + lie * [1, 1, 0]; hip[2] = hip[2] * (1 - w) + lie[2] * w; Rs.append(R); P.append(hip)
    out, moved = grounded(m, Rs, P, 1 - ease(b - .3, b, np.arange(n) / FPS))
    for f, R in enumerate(Rs):
        for S in ("Left", "Right"):      # and no wrist, now that the arms lie on the ground
            h, a = m.i[S + "Hand"], m.i[S + "ForeArm"]; D, H = R[a] @ m.R0[a].T, R[h] @ m.R0[h].T; by = within(D, H, 80.) @ H.T
            for c in m.kids[h]: R[c] = by @ R[c]
        out[f] = m.fk(R, out[f][m.i["Hips"]])
    out = laid(m, Rs, out); return m, np.array(out), np.array(Rs), moved


if __name__ == "__main__":
    for name in MOVES:
        m, P, R, moved = build(name); keep(m, P, R, name)
        if "--write" in sys.argv: write(P, m, MOVES[name][0], name, 1., f"tools/executions/roll.py: the recorded roll-over {SOURCE} at the pace of a shove.", down=True)
        j = [i for i, k in enumerate(m.names) if not any(z in k for z in ("Hand", "Toe"))]; h = P[:, m.i["Hips"]]
        print(f"{name}: {len(P) / FPS:.2f} s; a limb moved at most {moved * 120:.0f} cm; lowest joint {P[:, j, 2].min() * 120:.0f} cm; hips from {np.round((h[0] - h[-1]) * 120).astype(int)} cm; end off victim.py's start by {np.linalg.norm(P[-1] - victim.build()[1][0], axis=1).max() * 120:.1f} cm"); print(hardest(m, P))
