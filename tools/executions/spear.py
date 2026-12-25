"""The long spear execution, made from one whole filmed performance (project files Mocap/clean/SpearFinish: he sets a foot on a roll the size of a
body, raises the spear, drives it down with his whole weight, stays on it, draws it out). The body is the recording's: the standing foot
stays put and the hips and back move over it. Changed are only the raised foot, which lies as high as a back does and comes from beside the
body and goes back there, a second heave, and the shaft, turned about the upper hand to the spot it goes in at.

    python3 tools/executions/spear.py [--held] [--write]     builds clips/ExecSpear.npz (--held: ExecSpearHeld.npz), says how much was corrected; --write: its row in MotionClips.json

Metres of the clip's own man (1.5 m, hips at 0.80); he faces -y, his left is +x. The one on the ground lies along y, the head at +y: the foot is
between the shoulder blades, the spear beside the spine low under the ribs, on the far side, leaning in toward the chest."""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from man import *

SOURCE, NAME = "SpearFinish", "ExecSpear"
# (played at, recorded at). He stays on it for two seconds in the recording: here one. The way back to guard is the way up, backwards.
PACE = [(0., 2.72), (.70, 3.04), (1.25, 3.56), (1.42, 3.68), (1.78, 3.90), (2.20, 4.10), (3.00, 5.95), (3.35, 6.25), (3.80, 6.80), (4.15, 7.30)]
BACK, AGAIN = (3.90, 4.60), [(3.90, 3.10), (4.20, 3.04), (5.05, 2.72)]
FOOT_UP, FOOT_ON, FOOT_OFF, FOOT_DOWN = .06, .72, 4.12, 4.85
SET, IN, OUT, FREE = 1.54, 2.35, 3.25, 4.02   # the point comes down on the back; is all the way in; starts out; is out
HEAVE = [(0, 0.), (2.05, 0.), (2.45, 1.), (2.75, .55), (3.0, .75), (3.4, 0.), (5., 0.)]
SINK, BEND = .030, 5.      # of a heave: hips down (m), back (degrees)
SOLE = .185                # where the ankle's sole is over the ground on a back (0.22 m under one of 1.80)
# He begins and ends on the very feet he stands on with a spear in his hands (the game's stance), so that nobody shuffles first: the hips from the
# standing foot, the other foot from the hips.
HIPS, REAR = np.array([-.142, .175, 0.]), np.array([-.160, .155, 0.])
OVER = (.0, .85), (4.10, 5.0)      # the hips come over the standing foot, and go back
SPOT = np.array([.015, -.395, .165])  # where the spear goes in
BESIDE = -.10              # the spine lies this far from the point toward the killer (m): so the foot is between the shoulder blades and the spear goes in at the far side of the back
LENGTH = 1.36              # the point from the upper fist, of a man of 1.80 m
END = 5.05
CLOSER = [(0, 1.), (2.6, 1.), (3.35, .72), (4.2, .66), (4.75, 1.), (5.05, 1.)]      # the lower hand slides up the shaft for the pull: else that arm is straight and its wrist bent
SLANT = 18.                # a shaft lies this much aslant in a fist (degrees)
TREAD = .12, 1.            # how high the foot goes on its way, and how late
CLIP, WITH = "Motion_Exec_SpearLong", None      # WITH: how the back under the foot moves (victim.py)
# The long one (X held): the same performance, slower, against someone who fights it: he stands on them with the spear raised, leans in harder each
# time they push, and stays on the spear for the two seconds he did in the recording. Foot, hips and shaft ride on the back as it moves.
HELD = dict(NAME="ExecSpearHeld", CLIP="Motion_Exec_SpearHeld", END=8.65, PACE=[(0., 2.72), (.70, 3.04), (1.25, 3.30), (3.05, 3.44), (3.45, 3.56), (3.62, 3.68), (3.98, 3.90), (4.50, 4.10), (6.55, 5.95), (6.90, 6.25), (7.35, 6.80), (7.75, 7.30)],
            BACK=(7.50, 8.20), AGAIN=[(7.50, 3.10), (7.80, 3.04), (8.65, 2.72)], FOOT_ON=.86, TREAD=(.31, 1.8), FOOT_OFF=7.72, FOOT_DOWN=8.45, SET=3.74, IN=4.80, OUT=6.80, FREE=7.60, OVER=((.0, .85), (7.70, 8.60)),
            HEAVE=[(0, 0.), (.60, 0.), (.85, .5), (1.2, .1), (1.7, .5), (2.15, 1.25), (2.6, .35), (2.95, .6), (3.30, 1.1), (3.65, .2), (4.15, .2), (4.70, 1.2), (5.10, .6), (5.65, 1.1), (6.2, .7), (6.95, 0.), (9., 0.)],
            SINK=.045, BEND=9., CLOSER=[(0, 1.), (6.15, 1.), (6.90, .72), (7.75, .66), (8.3, 1.), (8.65, 1.)])


CLEAR, APART = [(6.4, .40), (7.0, -.12), (8.0, -.12), (8.5, .60)], .27   # of the made one: how deep the point may still be (m), how near the fists come
MADE = "KimodoDrive"       # the long one's body: made by NVIDIA's Kimodo from a sentence and eight poses of the recorded one (kimodo.py); --recorded leaves it out and is what it is made from


def fists():
    """The recording's fingers are open, as from any video: closed round a grip as in the longsword's recording, each finger about its own hand."""
    m = Man("SwordCuts"); out = {}
    for S in ("Right", "Left"):
        curl = np.linalg.norm(m.P[:, m.i[S + "HandMiddle3"]] - m.P[:, m.i[S + "Hand"]], axis=1); f = int(curl[:120].argmin()); h = m.i[S + "Hand"]
        for k in m.kids[h]:
            if k != h: out[m.names[k]] = m.R[f, h].T @ m.R[f, k]
    return out


def fist(m, R, S, closed):
    h = m.i[S + "Hand"]
    for k in m.kids[h]:
        if m.names[k] in closed: R[k] = R[h] @ closed[m.names[k]]


def build():
    m = Man(SOURCE); n = int(round(END * FPS)) + 1; G = lambda X, k: X[m.i[k]]; said = dict(lower=0., upper=0., turned=0., foot=0., fist=0.); out = []
    stood = m.fk(*m.at(3.3)); foot = m.at(4.6)[0]; flat = m.at(2.6)[0]
    spot = G(stood, "RightFoot").copy(); spot[2] = SOLE + .03; planted = G(stood, "LeftFoot").copy(), m.at(3.3)[0]
    start = planted[0] * [1, 1, 0] + HIPS; ground = start + REAR + [0, 0, G(m.fk(*m.at(2.6)), "RightFoot")[2]]
    made, own = (smooth(Man(MADE), 1.5), Man("HeldRecorded")) if WITH and MADE else (None, None); shift = (start * [1, 1, 0] - made.P[0, 0] * [1, 1, 0]) if made else 0
    ride = (lambda t, k: np.array([np.interp(t, WITH[k][0], c, 0., 0.) for c in WITH[k][1].T])) if WITH else (lambda t, k: np.zeros(3))
    for f in range(n):
        t = f / FPS; R, hip = made.at(t) if made else m.at(paced(PACE, min(t, PACE[-1][0]))); u = 0. if made else ease(*BACK, t)
        if u > 0: R2, h2 = m.at(paced(AGAIN, max(t, BACK[0]))); R = np.array([ortho(a * (1 - u) + b * u) for a, b in zip(R, R2)]); hip = hip * (1 - u) + h2 * u
        k = 0. if made else curve(HEAVE, t); away = 1 - ease(*OVER[0], t) + ease(*OVER[1], t); hip = (hip + shift if made else hip * [1 - away, 1 - away, 1] + start * away) - [0, 0, SINK * k] + ride(t, 'Spine2') * [.35, .35, .30] * (1 - away)
        for b, share in (("Spine", .3), ("Spine1", .35), ("Spine2", .35)): m.turn(R, b, about((1, 0, 0), BEND * k * share))
        if made:   # Kimodo knows no grip: the hands sit on the forearms as the recorded ones did
            for S in ("Left", "Right"):
                q = own.R[min(f, len(own.R) - 1)]; a = m.i[S + "ForeArm"]
                for b in m.kids[m.i[S + "Hand"]]: R[b] = R[a] @ q[a].T @ q[b]
        X = m.fk(R, hip); on = ease(FOOT_UP, FOOT_ON, t) * (1 - ease(FOOT_OFF, FOOT_DOWN, t)); on = float(on)
        to = ground * (1 - on) + (spot + ride(t, 'Spine2')) * on + [0, 0, TREAD[0] * np.sin(np.pi * on ** TREAD[1])]
        if .5 < on: said["foot"] = max(said["foot"], np.linalg.norm(to - G(X, "RightFoot")))
        for b in ("RightFoot", "RightToeBase"): R[m.i[b]] = ortho(flat[m.i[b]] * (1 - on) + foot[m.i[b]] * on)
        for b in ("LeftFoot", "LeftToeBase"): R[m.i[b]] = planted[1][m.i[b]]
        m.limb(R, X, ("RightUpLeg", "RightLeg", "RightFoot"), to); m.limb(R, X, ("LeftUpLeg", "LeftLeg", "LeftFoot"), planted[0]); X = m.fk(R, hip)
        g = lambda S: (G(X, S + "HandIndex1") + G(X, S + "HandPinky1")) / 2 * .75 + G(X, S + "Hand") * .25; out.append((t, R, hip, X, g("Right"), g("Left")))
    # Then the shaft: through the upper hand to the spot, once the foot is up until it is out. The hands slide on it as they did.
    P, Rs, ways, hands, closed = [], [], [], [], fists()
    turns = []  # of each frame: the shaft, and for each hand the turn that lays the shaft in the fist, and how far the fist then goes round the shaft to ease the wrist
    for t, R, hip, X, a, b in out:
        w = unit(b - a); on = ease(.55, 1.2, t) * (1 - ease(FREE - .3 * bool(made), FREE + .55, t)); into = SPOT + ride(t, 'Spine') * ease(SET - .1, SET + .2, t); v = unit(w * (1 - on) + unit(into - a) * on); by = between(w, v); said["turned"] = max(said["turned"], np.degrees(np.arccos(np.clip(w @ v, -1, 1)))); row = [v]
        for S in ("Right", "Left"):
            wrap = by @ unit(G(X, S + "HandPinky1") - G(X, S + "HandIndex1")); off = np.degrees(np.arccos(np.clip(wrap @ v, -1, 1))); said["fist"] = max(said["fist"], off - SLANT); lay = about(np.cross(wrap, v), max(0., off - SLANT)) @ by
            arm = unit(G(X, S + "Hand") - G(X, S + "ForeArm")); hand = lay @ unit(G(X, S + "HandMiddle1") - G(X, S + "Hand")); bend = lambda q: np.degrees(np.arccos(np.clip(about(v, q) @ hand @ arm, -1, 1)))
            row += [lay, min(range(-60, 61, 2), key=lambda q: max(0, bend(q) - 25) + .25 * abs(q))]
        turns.append(row)
    soft = np.exp(-.5 * (np.arange(-12, 13) / 4.) ** 2); soft /= soft.sum(); ease_of = {k: np.convolve(np.pad([r[k] for r in turns], 12, "edge"), soft, "valid") for k in (2, 4)}
    # Drawn out along itself: where Kimodo's pull stops short, both hands go on up the shaft's line until the point is clear of the back.
    up = np.array([max(0., LENGTH / 1.2 - np.linalg.norm(SPOT + ride(t, 'Spine') - a) - np.interp(t, *zip(*CLEAR))) if made and CLEAR[0][0] < t < CLEAR[-1][0] else 0. for t, _, _, _, a, _ in out]); up = np.convolve(np.pad(up, 12, "edge"), soft, "valid")
    for f, ((t, R, hip, X, a, b), row) in enumerate(zip(out, turns)):
        v = row[0]; old, a = a, a - v * up[f]; apart = np.linalg.norm(b - old); apart = max(apart, APART) if made else apart * curve(CLOSER, t)
        for S, to, palm, k in (("Right", a, old, 1), ("Left", a + v * apart, b, 3)):
            by = about(v, ease_of[k + 1][f]) @ row[k]; fist(m, R, S, closed)
            for q in m.kids[m.i[S + "Hand"]]: R[q] = by @ R[q]
            d = m.limb(R, X, (S + "Arm", S + "ForeArm", S + "Hand"), to + by @ (G(X, S + "Hand") - palm)); said["upper" if S == "Right" else "lower"] = max(said["upper" if S == "Right" else "lower"], d)
        Rs.append(R.copy()); P.append(m.fk(R, hip)); ways.append(v); hands.append(a.copy())
    depth = np.array([LENGTH / 1.2 - np.linalg.norm(SPOT - a) for a in hands]); return m, np.array(P), np.array(Rs), said, depth


def palm(X, side):
    from pose import I
    return (X[I["index_01_" + side]] + X[I["pinky_01_" + side]]) / 2 * .75 + X[I["hand_" + side]] * .25


def shaft(X): return unit(palm(X, "l") - palm(X, "r"))   # the game's Pole grip: through both fists


def place(out, before, lies, length=LENGTH, skin=.20):
    """The one on the ground under a killer's drawn frames (stage.py, facing +x): the head behind the killer, the spot low under the ribs beside
    the spine where the point comes down. Returns seconds of the contact, the turn, the place, the middle of it all."""
    from pose import I
    from stage import FPS as F
    tip = lambda o: palm(o["X"], "r") + shaft(o["X"]) * length
    hit = next(i for i in range(int((before + SET - .15) * F), len(out)) if tip(out[i])[2] < skin); X = lies(FOOT_ON)[1]; at = tip(out[hit])
    up = X[I["neck_01"]] - X[I["pelvis"]]; q = np.pi - np.arctan2(up[1], up[0]); c, s = np.cos(q), np.sin(q); Rz = np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]]); Y = X @ Rz.T
    ribs = Y[I["spine_01"]] * .45 + Y[I["spine_02"]] * .55; go = (at - ribs - np.array([0, BESIDE, 0])) * [1, 1, 0]
    foot = out[hit]["X"]; b = Y + go; print("raised foot: ankle %s ball %s; pelvis %s, low spine %s, chest %s, neck %s" % tuple(np.round(v, 2) for v in (foot[I["foot_r"]], foot[I["ball_r"]], b[I["pelvis"]], b[I["spine_01"]], b[I["spine_03"]], b[I["neck_01"]]))); print("HIT %.2f point %s, shaft %s" % (hit / F - before, np.round(at, 2), np.round(shaft(out[hit]["X"]), 2)))
    return hit / F - before, Rz, go, (at + out[hit]["X"][I["pelvis"]] * [1, 1, 0]) / 2 + [0, 0, .55]


if __name__ == "__main__":
    if "--held" in sys.argv:
        import victim
        globals().update(HELD)
        if "--recorded" in sys.argv: MADE, NAME = None, "HeldRecorded"
        vm, vP, *_ = victim.build() if MADE else victim.recorded(); WITH = {b: victim.moved(vP, vm, b) for b in ("Spine2", "Spine")}
    m, P, R, said, depth = build(); keep(m, P, R, NAME)
    if "--write" in sys.argv: write(P, m, CLIP, NAME, SET, f"tools/executions/spear.py: the whole {SOURCE} recording.")
    print(f"{len(P) / FPS:.2f} s; corrected at most: upper hand {said['upper'] * 120:.0f} cm, lower hand {said['lower'] * 120:.0f} cm, shaft {said['turned']:.0f} degrees, raised foot {said['foot'] * 120:.0f} cm, fist round the shaft {said['fist']:.0f} degrees (of a 1.80 m man)")
    for t in np.arange(.6, FOOT_DOWN - .5, .2): print(f"{t:.1f}:{depth[int(t * FPS)] * 120:.0f}", end=" ")
    print(f"cm deep (below 0: over the back)"); print(hardest(m, P)); print(knees(m, P))
