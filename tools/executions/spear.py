"""The long spear execution, made from one whole recorded performance (a man digging: foot up on the spade, his weight on the shaft, pulls it
free, back to guard). The body leads: feet and hips are the recording's, the drive is given more weight by the hips sinking and the back leaning
in, both feet staying put, and the arms ride on the back. Only then does the shaft turn, about the upper hand, to the spot it goes in at.

    python3 tools/executions/spear.py [--write]     builds clips/ExecSpear.npz, says how much was corrected; --write: its row in MotionClips.json

Metres of the clip's own man (1.5 m, hips at 0.80); he faces -y, his left is +x."""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from man import *

SOURCE, NAME = "DigSpade", "ExecSpear"
# (played at, recorded at): lifts the foot at his own pace, takes his time over the push, holds, pulls free.
PACE = [(0., .95), (.35, 1.27), (.80, 1.62), (1.00, 1.66), (1.75, 1.86), (2.75, 1.96), (3.10, 2.05), (3.55, 2.28), (4.05, 2.62)]
SET, IN, OUT, FREE = .98, 1.95, 2.72, 3.08   # the point rests on the back; is all the way in; starts out; is out
# How far he leans on it (1: all his weight), with a second heave, and the lean back that pulls it free.
LEAN = [(0, .0), (.55, .0), (.98, .10), (1.40, .66), (1.58, .60), (1.95, 1.), (2.30, .96), (2.72, 1.), (3.02, -.28), (3.50, -.05), (4.05, 0.)]
SINK, OVER, ASIDE, BEND, NOD = .085, .055, .0, 15., -9.   # hips down, forward (m); back and neck (degrees), at 1
STAND = [(0, 0.), (.5, .018), (3.2, .018), (4.05, 0.)]    # the standing knee is never locked
SOLE = .19          # top of a back lying down, where the foot rests: of this man (0.23 m under one of 1.80)
FOOT_ON, FOOT_OFF = .80, 3.02
SPOT = np.array([.135, -.300, .165])  # where the spear goes in: beside the foot, towards the head
def build():
    m = Man(SOURCE); n = int(round(PACE[-1][0] * FPS)) + 1; G = lambda X, k: X[m.i[k]]; out = []; said = dict(lower=0., upper=0., turned=0., foot=0., slide=0.)
    ways, seps = [], []
    stand = None; rest = None
    # First: the body alone.
    for f in range(n):
        t = f / FPS; R, hip = m.at(paced(PACE, t)); X = m.fk(R, hip)
        if stand is None: stand = (G(X, "LeftFoot").copy(), R[m.i["LeftFoot"]].copy())
        k = curve(LEAN, t); hip = hip + np.array([ASIDE * k, -OVER * k, -SINK * max(k, 0) - curve(STAND, t)])
        right = G(X, "RightFoot").copy(); toe = G(X, "RightToeBase").copy()
        for b, share in (("Hips", .25), ("Spine", .25), ("Spine1", .25), ("Spine2", .25), ("Neck", None)):
            deg = BEND * k * share if share else NOD * k; legs = {q: R[q].copy() for s in ("LeftUpLeg", "RightUpLeg") for q in m.kids[m.i[s]]}
            m.turn(R, b, about((1, 0, 0), deg))
            for q, r in legs.items(): R[q] = r
        X = m.fk(R, hip); on = ease(FOOT_ON - .42, FOOT_ON, t) * (1 - ease(FOOT_OFF, FOOT_OFF + .50, t)); out.append([t, R, hip, right, toe, on])
    # Where the raised foot comes down, and there it stays: flat on the back, the toes a little lower on the far side.
    q = out[int(FOOT_ON * FPS)]; spot = q[3].copy(); flat = np.load(f"{WORK}/clips/{SOURCE}.npz"); low = m.at(1.0)[0][m.i["RightFoot"]]; spot[2] = SOLE + .05; way = low
    for o in out:
        t, R, hip, right, toe, on = o; X = m.fk(R, hip)
        to = right * (1 - on) + spot * on + [0, 0, .05 * np.sin(np.pi * on) if 0 < on < 1 else 0]; said["foot"] = max(said["foot"], np.linalg.norm(to - right)); R[m.i["RightFoot"]] = ortho(R[m.i["RightFoot"]] * (1 - on) + way * on); R[m.i["RightToeBase"]] = ortho(R[m.i["RightToeBase"]] * (1 - on) + m.at(1.0)[0][m.i["RightToeBase"]] * on)
        m.limb(R, X, ("RightUpLeg", "RightLeg", "RightFoot"), to); R[m.i["LeftFoot"]] = stand[1]; m.limb(R, X, ("LeftUpLeg", "LeftLeg", "LeftFoot"), stand[0]); X = m.fk(R, hip); o += [X]
        g = lambda S: (G(X, S + "HandIndex1") + G(X, S + "HandPinky1")) / 2 * .75 + G(X, S + "Hand") * .25; o += [g("Right"), g("Left")]; ways.append(unit(o[8] - o[7])); seps.append(np.linalg.norm(o[8] - o[7]))
    # Then the shaft: through the upper hand to the spot, from the moment the point is set until it is out.
    held = seps[int(SET * FPS)]; line, clear = [], []
    for o, w, sep in zip(out, ways, seps):
        t = o[0]; on = ease(.45, SET, t) * (1 - ease(FREE, FREE + .5, t)); v = unit(w * (1 - on) + unit(SPOT - o[7]) * on); line.append(v); clear.append(sep * (1 - on) + held * on)
    P, Rs, reach = [], [], np.linalg.norm(SPOT - out[int(SET * FPS)][7]); depth = []
    for o, v, w, sep in zip(out, line, ways, clear):
        t, R, hip = o[:3]; X = o[6]; by = between(w, v); said["turned"] = max(said["turned"], np.degrees(np.arccos(np.clip(w @ v, -1, 1))))
        for S, to in (("Right", o[7]), ("Left", o[7] + v * sep)):
            h = m.i[S + "Hand"]; palm = o[7] if S == "Right" else o[8]
            for k in m.kids[h]: R[k] = by @ R[k]
            wrist = to + by @ (G(X, S + "Hand") - palm); d = m.limb(R, X, (S + "Arm", S + "ForeArm", S + "Hand"), wrist); said["upper" if S == "Right" else "lower"] = max(said["upper" if S == "Right" else "lower"], d)
        Rs.append(R.copy()); P.append(m.fk(R, hip)); depth.append(reach - np.linalg.norm(SPOT - o[7]) if SET <= t <= FREE else 0.)
    return m, np.array(P), np.array(Rs), said, dict(hand=np.array([o[7] for o in out]), way=np.array(line), reach=reach, depth=np.array(depth), foot=spot)


def palm(X, side):
    from pose import I
    return (X[I["index_01_" + side]] + X[I["pinky_01_" + side]]) / 2 * .75 + X[I["hand_" + side]] * .25


def shaft(X): return unit(palm(X, "l") - palm(X, "r"))   # the game's Pole grip: through both fists


def place(out, before, lies, length=1.1, skin=.20, head=8.):
    """The one on the ground under a killer's drawn frames (stage.py, facing +x): the head to the killer's left, the spot low under the ribs at the
    near side of the back where the point comes down. Returns seconds of the contact, the turn, the place, the middle of it all."""
    from pose import I
    from stage import FPS as F
    tip = lambda o: palm(o["X"], "r") + shaft(o["X"]) * length
    hit = next(i for i in range(int((before + SET - .25) * F), len(out)) if tip(out[i])[2] < skin); D, X = lies(hit / F - before); at = tip(out[hit])
    up = X[I["neck_01"]] - X[I["pelvis"]]; q = np.radians(90. + head) - np.arctan2(up[1], up[0]); c, s = np.cos(q), np.sin(q); Rz = np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]]); Y = X @ Rz.T
    ribs = Y[I["spine_01"]] * .45 + Y[I["spine_02"]] * .55; near = np.array([np.cos(np.radians(180. + head)), np.sin(np.radians(180. + head)), 0]); go = at * [1, 1, 0] - (ribs + near * .10) * [1, 1, 0]
    foot = out[hit]["X"]; b = Y + go; print("raised foot: ankle %s ball %s; pelvis %s, low spine %s, chest %s" % tuple(np.round(v, 2) for v in (foot[I["foot_r"]], foot[I["ball_r"]], b[I["pelvis"]], b[I["spine_01"]], b[I["spine_03"]]))); print("point %s, shaft %s" % (np.round(at, 2), np.round(shaft(out[hit]["X"]), 2)))
    return hit / F - before, Rz, go, (at + out[hit]["X"][I["pelvis"]] * [1, 1, 0]) / 2 + [0, 0, .55]


if __name__ == "__main__":
    m, P, R, said, c = build(); keep(m, P, R, NAME)
    if "--write" in sys.argv: write(P, m, "Motion_Exec_SpearLong", NAME, SET, f"tools/executions/spear.py: the whole {SOURCE} recording, given more weight.")
    print(f"{len(P) / FPS:.2f} s; corrected at most: upper hand {said['upper'] * 120:.0f} cm, lower hand {said['lower'] * 120:.0f} cm, shaft {said['turned']:.0f} degrees, raised foot {said['foot'] * 120:.0f} cm (of a 1.80 m man)")
    print(f"goes in {c['depth'].max() * 120:.0f} cm; point {c['reach'] * 1.2:.2f} m from the upper hand"); print(hardest(m, P)); print(knees(m, P))
