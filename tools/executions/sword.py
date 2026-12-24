"""The longsword's blow with living legs (sneed: "the long sword leg is a bit stiff"). The arms, back and feet are the recording's
(SwordCuts, first cut). The hips sink as he winds up, rise with the blade, and drop into the blow, so both knees give; then, where the
recording would step wide with straight legs, the trailing foot comes round to a stand and he stays down over the body, breathing.

    python3 tools/executions/sword.py [--write]     builds clips/ExecSword.npz; --write: its row in MotionClips.json"""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from man import *

SOURCE, NAME = "SwordCuts", "ExecSword"
PACE = [(0., 0.), (.90, .90), (1.02, 1.00), (1.35, 1.045), (2.10, 1.075)]
SINK = [(0, 0.), (.38, .055), (.66, .012), (.92, .050), (1.12, .085), (1.55, .078), (2.10, .066)]
STEP = (1.06, 1.42)                          # the trailing foot
STAND = np.array([-.25, .10, 0])             # where it stands, from the leading one: right of it, a little behind


def build():
    m = Man(SOURCE); P, Rs, far = [], [], 0.; n = int(round(PACE[-1][0] * FPS)) + 1; feet = None
    for f in range(n):
        t = f / FPS; R, hip = m.at(paced(PACE, t)); X = m.fk(R, hip); L, Q = (X[m.i[s + "Foot"]].copy() for s in ("Left", "Right")); u = ease(*STEP, t)
        if t < STEP[0]: feet = (L, Q, R[m.i["RightFoot"]].copy(), R[m.i["RightToeBase"]].copy(), R[m.i["LeftFoot"]].copy())
        else:
            L = feet[0]; to = L + STAND; flat, q0 = m.at(0.); to[2] = m.fk(flat, q0)[m.i["RightFoot"]][2]; Q = feet[1] * (1 - u) + to * u + [0, 0, .05 * np.sin(np.pi * u)]; far = np.linalg.norm(to - feet[1])
            R[m.i["LeftFoot"]] = feet[4]
            for b, k in (("RightFoot", 2), ("RightToeBase", 3)): R[m.i[b]] = ortho(feet[k] * (1 - u) + flat[m.i[b]] * u)
        settle = ease(1.02, 1.6, t); hip = hip + [-.05 * settle, .0, -curve(SINK, t)]; keep_ = {q: R[q].copy() for S in ("Left", "Right") for q in m.kids[m.i[S + "Foot"]]}
        X = m.fk(R, hip)
        for S, to in (("Left", L), ("Right", Q)):
            m.limb(R, X, (S + "UpLeg", S + "Leg", S + "Foot"), to)
        for q, r in keep_.items(): R[q] = r
        P.append(m.fk(R, hip)); Rs.append(R.copy())
    return m, np.array(P), np.array(Rs), far


if __name__ == "__main__":
    m, P, R, far = build(); keep(m, P, R, NAME)
    if "--write" in sys.argv: write(P, m, "Motion_Exec_Sword", NAME, .95, f"tools/executions/sword.py: the first cut of {SOURCE} with living legs.")
    print(f"{len(P) / FPS:.2f} s; the trailing foot steps {far * 120:.0f} cm"); print(hardest(m, P)); print(knees(m, P))
