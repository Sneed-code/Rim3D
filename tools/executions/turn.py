"""The killer turns someone over with the foot and steps round to where the execution begins, as one move made by NVIDIA's Kimodo (kimodo.py) from
a sentence, the shove's own poses (shove.py) and the first pose of the execution. The hands keep the spear as the stance holds it. The way it turns
goes to whoever plays it (the third number of the root's path, degrees to the left), so that the next clip simply goes on.

    python3 tools/executions/turn.py     builds clips/ExecTurnBack.npz and clips/ExecTurnSide.npz"""
import json, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from man import *
from shove import spear_arms
from drive import SPOT, faced

MOVES = dict(ExecTurnBack="KimodoTurnBack", ExecTurnSide="KimodoTurnSide")
OVER = dict(ExecTurnSide=("Right", 1.8, 3.2, .30))      # this foot goes this much higher (m), from and until: it steps over a leg that lies there
ROUND = 1.30, 3.05     # when it turns; how far is in the made clip's own heading


def heading(m, R): d = R[m.i["Hips"]] @ m.R0[m.i["Hips"]].T @ np.array([0., -1., 0.]); return np.degrees(np.arctan2(d[0], -d[1]))


def build(name):
    """The clip, unturned; the hips' path (metres of the clip's man, he faces -y at the start) and the heading at each frame."""
    m, hold = smooth(Man(MOVES[name])), Man("ExecSpearHeld"); moved = planted(m); n = len(m.P); R, hips = m.R, m.P[:, m.i["Hips"]]; a, b = heading(m, R[0]), heading(m, R[-1]); full = (b - a + 180) % 360 - 180; way = np.array([full * float(ease(*ROUND, f / FPS)) for f in range(n)]); P, Rs = [], []
    for f in range(n):
        side, q, w, up = OVER.get(name, ("Left", 0., 1., 0.)); up *= np.sin(np.pi * np.clip((f / FPS - q) / (w - q), 0, 1)) ** 2
        if up > 1e-4: X = m.fk(R[f], hips[f]); m.limb(R[f], X, (side + "UpLeg", side + "Leg", side + "Foot"), X[m.i[side + "Foot"]] + [0, 0, up])
        r = R[f].copy(); u = float(ease(1.1, 2.6, f / FPS)); look(m, r, hips[f], np.array([0., -.72, .12]) * (1 - u) + (hips[-1] * [1, 1, 0] + about((0, 0, 1), full) @ (faced([SPOT], [])[0][0] - hold.P[0, 0] * [1, 1, 0])) * u); spear_arms(m, r, hold); r = np.array([about((0, 0, 1), -way[f]) @ x for x in r]); h = hips[f] * [0, 0, 1]; Rs.append(r); P.append(m.fk(r, h))
    return m, np.array(P), np.array(Rs), hips - hips[0] * [1, 1, 0], way, moved


if __name__ == "__main__":
    for name in MOVES:
        m, P, R, path, way, moved = build(name); keep(m, P, R, name); np.savez(f"{WORK}/clips/{name}_root.npz", path=path, way=way); full = np.array([(about((0, 0, 1), w) @ p.T).T + h * [1, 1, 0] for p, h, w in zip(P, path, way)]); feet = [np.linalg.norm(np.diff(full[:, m.i[k], :2], axis=0), axis=1)[full[1:, m.i[k], 2] < .065] for k in ("LeftFoot", "RightFoot")]
        print("%s: %.2f s, ends %.2f ahead %.2f left, turned %.0f degrees; a standing foot slides at most %.1f cm a frame, %.1f cm in all; feet moved %.0f cm at most" % (name, len(P) / FPS, -path[-1, 1], path[-1, 0], way[-1], max(f.max() for f in feet) * 120, sum(f.sum() for f in feet) * 120, moved * 120)); print(hardest(m, full))
