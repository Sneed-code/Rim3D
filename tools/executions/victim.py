"""The other one's part in the long spear execution (drive.py), from one whole recorded performance (CMU mocap 140_01: someone lying on
their front draws the hands in under the shoulders and pushes up off the floor). It is played at the pace of the scene: they come to, are trodden
flat, push up twice and are pressed down again, tense as the spear goes in, claw at the ground with one arm and then the other, and go slack.
The back leads. Each arm goes its own way through the same recording once the chest is down, and the hands stay on the ground.

    python3 tools/executions/victim.py [--write]     builds clips/ExecSpearHeldVictim.npz; --write: its row in MotionClips.json

Metres of the clip's own man (1.5 m); he lies along y, the head at -y, the way a crawling pawn is drawn. All times are the killer's."""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from man import *

SOURCE, NAME, CLIP = "cmu_140_01", "ExecSpearHeldVictim", "Motion_Exec_SpearHeldVictim"
FROM, END = .50, 8.0                 # it begins this far into the killer's clip; dead (and limp, by the game's physics) before the end
# (played at, recorded at): 1.0 the arms lie out ahead, 1.55 the hands are under the shoulders, 1.95 the chest is up by a hand's breadth.
BACK = [(.50, 1.15), (.90, 1.48), (1.10, 1.57), (1.62, 1.98), (2.08, 2.0), (2.45, 1.62), (2.60, 1.66), (3.02, 1.90), (3.28, 1.90), (3.62, 1.56), (4.20, 1.50), (5.00, 1.35), (8.0, 1.30)]
LEFT = BACK[:10] + [(4.25, 1.55), (4.95, 1.02), (5.15, 1.0), (5.60, 1.27), (5.85, 1.27), (6.35, 1.08), (6.9, .95), (8.0, .9)]
RIGHT = BACK[:10] + [(4.65, 1.55), (4.90, 1.50), (5.55, 1.03), (5.70, 1.03), (6.20, 1.25), (6.80, 1.22), (7.3, 1.15), (8.0, 1.12)]
# Degrees on top of the recording, from the hips up through the back: arching; and leaning over to one side and the other.
ARCH = [(0, 0), (.72, 0), (.80, -2.), (1.0, 0), (3.76, 0), (4.04, 28.), (4.35, 25.), (4.62, 26.), (5.05, 5.), (5.5, 7.), (5.9, 2.), (6.70, 2.), (6.95, 8.), (7.4, 0), (8., 0)]
LEAN = [(0, 0), (1.0, 0), (1.45, 6.), (1.95, -4.), (2.4, 0), (2.9, -6.), (3.3, 3.), (3.7, 0), (4.1, 4.), (4.9, -5.), (5.5, 5.), (6.2, -2.), (6.9, 0), (8., 0)]
FACE = [(0, 48.), (.72, 40.), (1.4, 12.), (2.1, 14.), (2.5, 34.), (3.0, 12.), (3.6, 30.), (4.0, 6.), (4.6, 8.), (5.1, 28.), (5.6, 20.), (6.3, 42.), (8., 50.)]   # the cheek to the ground when it is down
KICK = {"Right": [(0, 0), (.9, 0), (1.25, 24.), (1.7, 4.), (2.7, 4.), (3.0, 18.), (3.5, 2.), (3.8, 2.), (4.1, 30.), (4.7, 14.), (5.1, 26.), (5.6, 4.), (6.1, 10.), (6.8, 0), (8., 0)],
        "Left": [(0, 0), (1.3, 0), (1.75, 26.), (2.2, 5.), (3.3, 5.), (3.9, 6.), (4.3, 34.), (4.65, 10.), (5.5, 10.), (5.85, 22.), (6.5, 2.), (8., 0)]}   # the shins come up
TREMBLE = [(0, 0), (1.5, 0), (1.7, 1.), (2.1, 1.), (2.3, 0), (2.9, 0), (3.05, .8), (3.3, .8), (3.5, 0), (3.85, 0), (4.05, 1.), (4.7, .8), (5.2, 0), (8., 0)]
LIFT, PALM, ANKLE = .035, .028, .055     # the recorded man lay in the floor by so much; a wrist, an ankle over the ground


MADE = "KimodoStruggle"            # the same part made by NVIDIA's Kimodo from a sentence and a few of the poses of recorded() (kimodo.py): livelier, both legs kick
LIMP = 6.2                         # of it, in its own seconds: from here he lies as he is


def build():
    """Kimodo's struggle, laid on the ground. recorded() is what it was made from."""
    from roll import grounded, laid
    m = smooth(untwisted(Man(MADE)), 1.5); n = int(round((END - FROM) * FPS)) + 1; Z = np.eye(3); P, Rs = [], []; o = m.P[0, 0] * [1, 1, 0]
    for f in range(n):
        t = f / FPS; t = t if t < LIMP - .5 else LIMP - .5 + .5 * (1 - np.exp(-(t - LIMP + .5) / .5)); R, hip = m.at(t); Rs.append(R); P.append((hip - o) * [.35, .35, 1])   # pinned: he gets nowhere
    X, moved = grounded(m, Rs, P); X = laid(m, Rs, slack(m, Rs, X)); return m, X, np.array(Rs), dict(hand=moved)


def slack(m, Rs, X):
    """Whoever dies lets go: the arms sink to the ground and the hands lie on it, palm down."""
    out = []
    for f, (R, x) in enumerate(zip(Rs, X)):
        w = float(ease(LIMP - .35, LIMP + .45, f / FPS)); hip = x[m.i["Hips"]]
        for S in ("Left", "Right") if w > 0 else ():
            h, a, u = (m.i[S + k] for k in ("Hand", "ForeArm", "Arm")); x = m.fk(R, hip); low = max(0., x[h][2] - PALM); elbow = max(0., x[a][2] - .05); out_ = x[a] - (x[u] + x[h]) / 2; keep_ = R.copy()
            for part in np.arange(1., -.01, -.1):   # as far down as the elbow lies on the ground
                R[:] = keep_; m.limb(R, x, (S + "Arm", S + "ForeArm", S + "Hand"), x[h] - [0, 0, low * w], pole=out_ - [0, 0, elbow * w * part])
                if m.fk(R, hip)[a][2] > .045: break
            x = m.fk(R, hip); way = unit(m.H0[m.i[S + "HandMiddle1"]] - m.H0[h]); back = unit(np.array([0, 0, 1.]) - way * way[2]); H = R[h] @ m.R0[h].T; to = unit((x[h] - x[a]) * [1, 1, 0]) - [0, 0, .22]; flat = frame(unit(to), np.array([0, 0, 1.])) @ frame(way, back).T; by = halfway(H, flat, w) @ H.T
            for c in m.kids[h]: R[c] = by @ R[c]
        out.append(m.fk(R, hip))
    return out


def recorded():
    m = Man(SOURCE); n = int(round((END - FROM) * FPS)) + 1; Z = about((0, 0, 1), -90); P, Rs, said = [], [], dict(hand=0.); o = m.at(1.5)[1] * [1, 1, 0]
    pose = lambda s: (lambda R, h: (np.array([Z @ r for r in R]), Z @ (h - o) + [0, 0, LIFT]))(*m.at(s))
    for f in range(n):
        t = FROM + f / FPS; R, hip = pose(paced(BACK, t)); top = m.i["Spine2"]; to = {}
        a, l = curve(ARCH, t), curve(LEAN, t); shake = curve(TREMBLE, t) * (.55 * np.sin(2 * np.pi * 8.3 * t) + .35 * np.sin(2 * np.pi * 11.7 * t + 1)); 
        for S, keys in (("Left", LEFT), ("Right", RIGHT)):
            q, h = pose(paced(keys, t)); X = m.fk(q, h); to[S] = X[m.i[S + "Hand"]].copy()
            for k in m.kids[m.i[S + "Shoulder"]]: R[k] = R[top] @ q[top].T @ q[k]
        for b, w in (("Spine", .30), ("Spine1", .35), ("Spine2", .35)): m.turn(R, b, about((0, 1, 0), l * w) @ about((0, 0, 1), .5 * l * w) @ about((-1, 0, 0), (a + shake) * w))
        m.turn(R, "Neck", about((-1, 0, 0), .5 * a)); m.turn(R, "Head", about((0, 1, 0), curve(FACE, t)) @ about((-1, 0, 0), .25 * a + 2 * shake))
        for S in KICK:   # the shins lie on the ground (his were off it) but for a kick
            X = m.fk(R, hip); shin = X[m.i[S + "Foot"]] - X[m.i[S + "Leg"]]; l = np.linalg.norm(shin); down = np.degrees(np.arcsin(np.clip((ANKLE - X[m.i[S + "Leg"]][2]) / l, -1, 1)) - np.arcsin(shin[2] / l))
            m.turn(R, S + "Leg", about(np.cross(shin, (0, 0, 1)), down + curve(KICK[S], t)))
        X = m.fk(R, hip)
        for S in to:
            g = to[S]; g[2] = max(g[2] + 0., PALM); near = lambda b: X[m.i[S + b]]
            pole = None
            if near("ForeArm")[2] < .05: pole = near("ForeArm") - near("Arm") + [0, 0, .08]
            said["hand"] = max(said["hand"], m.limb(R, X, (S + "Arm", S + "ForeArm", S + "Hand"), g, pole=pole)); X = m.fk(R, hip)
        P.append(X); Rs.append(R.copy())
    return m, np.array(P), np.array(Rs), said


def moved(P, m, bone="Spine2"):
    """How far a part of the back is from where it lies flat, for the killer's foot and spear: (seconds of the killer's clip, x, y, z) as the killer is
    drawn with the head straight ahead of them."""
    q = P[:, m.i[bone]]; rest = np.array([*q[int((.80 - FROM) * FPS)][:2], q[:, 2].min()]); d = q - rest; t = FROM + np.arange(len(q)) / FPS; w = np.exp(-.5 * (np.arange(-6, 7) / 2.) ** 2); w /= w.sum()
    return t, np.array([np.convolve(np.pad(c, 6, "edge"), w, "valid") for c in d.T]).T


if __name__ == "__main__":
    m, P, R, said = recorded() if "--recorded" in sys.argv else build(); keep(m, P, R, "VictimRecorded" if "--recorded" in sys.argv else NAME)      # recorded: what kimodo.py takes its poses from
    if "--write" in sys.argv: write(P, m, CLIP, NAME, 1., f"tools/executions/victim.py: the whole {SOURCE} recording at the pace of the scene.", down=True)
    print(f"{len(P) / FPS:.2f} s; a hand moved at most {said['hand'] * 120:.0f} cm; lowest joint {P[:, [i for i, k in enumerate(m.names) if not any(z in k for z in ('Hand', 'Toe'))], 2].min() * 120:.0f} cm"); print(hardest(m, P)); t, d = moved(P, m)
    for i in range(0, len(t), 6): print(f"{t[i]:.1f}:{np.round(d[i] * 120).astype(int)}", end=" ")
    print()
