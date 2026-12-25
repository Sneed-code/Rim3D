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
    X = [m.fk(R, h) for R, h in zip(Rs, P)]; up = most([max([0.] + [LOW[k] - x[m.i[k]][2] for k in ("Hips", "Spine2", "Head")]) for x in X]) * share; P = [h + [0, 0, u] for h, u in zip(P, up)]; moved = 0.
    for S in ("Left", "Right"):
        for c, low in (((S + "Arm", S + "ForeArm", S + "Hand"), LOW["Hand"]), ((S + "UpLeg", S + "Leg", S + "Foot"), LOW["Foot"])):
            X = [m.fk(R, h) for R, h in zip(Rs, P)]; lift = most([max(0., low - x[m.i[c[2]]][2]) for x in X]); rise = most([max(0., LOW[c[1][len(S):]] - x[m.i[c[1]]][2]) for x in X])
            for R, h, x, u, k in zip(Rs, P, X, lift, rise):
                if u + k > 1e-3: moved = max(moved, m.limb(R, x, c, x[m.i[c[2]]] + [0, 0, u], pole=x[m.i[c[1]]] - x[m.i[c[0]]] + [0, 0, 2 * k]))
    return np.array([m.fk(R, h) for R, h in zip(Rs, P)]), moved


def build(name):
    clip, end, pace, (a, b) = MOVES[name]; m = mirrored(Man(SOURCE)); v, vP, vR, _ = victim.build(); last, lie = vR[0], vP[0][v.i["Hips"]]
    R, h = m.at(paced(pace, b)); Z = about((0, 0, 1), np.degrees(way(m, last) - way(m, R))); P, Rs = [], []; n = int(round(end * FPS)) + 1; goal = local(m, last); bent = local(m, m.at(paced(pace, a - .30))[0]); z1 = Z @ h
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
        R = world(m, M); hip = hip + lie * [1, 1, 0]; hip[2] = hip[2] * (1 - w) + lie[2] * w; Rs.append(R); P.append(hip)
    out, moved = grounded(m, Rs, P, 1 - ease(b - .3, b, np.arange(n) / FPS))
    return m, np.array(out), np.array(Rs), moved


if __name__ == "__main__":
    for name in MOVES:
        m, P, R, moved = build(name); keep(m, P, R, name)
        if "--write" in sys.argv: write(P, m, MOVES[name][0], name, 1., f"tools/executions/roll.py: the recorded roll-over {SOURCE} at the pace of a shove.", down=True)
        j = [i for i, k in enumerate(m.names) if not any(z in k for z in ("Hand", "Toe"))]; h = P[:, m.i["Hips"]]
        print(f"{name}: {len(P) / FPS:.2f} s; a limb moved at most {moved * 120:.0f} cm; lowest joint {P[:, j, 2].min() * 120:.0f} cm; hips from {np.round((h[0] - h[-1]) * 120).astype(int)} cm; end off victim.py's start by {np.linalg.norm(P[-1] - victim.build()[1][0], axis=1).max() * 120:.1f} cm"); print(hardest(m, P))
