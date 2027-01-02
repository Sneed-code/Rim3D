"""How alive are the arms? (sneed 2026-12-28: "none of the arms on the executions have fluid movement".) For each arm of a clip: how far the collarbone, the upper arm (on the
chest), the elbow and the wrist move (degrees, 5th to 95th percentile of the turn against their mean), how much of the time each stands still (under 12 degrees a second), and
how unevenly the hand goes along its way (jerk against a smooth reach: 1 is ideal, a recording has 3 to 12).

    python3 tools/executions/armlife.py CLIP [CLIP ...] [--from 1.0 --to 5.0]"""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from man import *
from live import even, vec


def turns(m, R, a, b):
    """The turn of bone b against bone a, frame by frame."""
    A, B = R[:, m.i[a]] @ m.R0[m.i[a]].T, R[:, m.i[b]] @ m.R0[m.i[b]].T; return np.einsum("fji,fjk->fik", A, B)


def measure(m, P, R, S):
    out = {}
    for name, a, b in (("collar", "Spine2", S + "Shoulder"), ("upper", "Spine2", S + "Arm"), ("elbow", S + "Arm", S + "ForeArm"), ("wrist", S + "ForeArm", S + "Hand")):
        Q = turns(m, R, a, b); mean = ortho(Q.mean(0)); v = np.degrees([vec(mean.T @ q) for q in Q]); rate = np.degrees([np.linalg.norm(vec(x.T @ y)) for x, y in zip(Q, Q[1:])]) * FPS
        far = np.linalg.norm(np.percentile(v, 95, axis=0) - np.percentile(v, 5, axis=0)); out[name] = far, 100 * np.mean(rate < 12), np.percentile(rate, 90)
    return out


if __name__ == "__main__":
    av = sys.argv[1:]; lim = {k: float(av[av.index(k) + 1]) for k in ("--from", "--to") if k in av}; names = [x for i, x in enumerate(av) if not x.startswith("--") and not (i and av[i - 1].startswith("--"))]
    print("%-34s" % "range / % still / fast deg/s", *("%-16s" % (S[0] + " " + b) for S in ("Right", "Left") for b in ("collar", "upper", "elbow", "wrist")))
    for n in names:
        m = Man(n); a, b = int(lim.get("--from", 0) * FPS), int(lim.get("--to", 1e3) * FPS); P, R = m.P[a:b], m.R[a:b]
        print("%-34s" % n[-34:], *("%3.0f/%3.0f/%4.0f    " % x for S in ("Right", "Left") for x in measure(m, P, R, S).values()))
