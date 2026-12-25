"""The pool's moves on small to huge bodies, hands and feet put where the game puts them (PoolMoves.cpp), against the pool's
stone, wall and ladder: python3 check_moves.py [moves]. Says how deep skin goes into anything and how far a hand or foot is from
where it belongs, and fails over the limits. Needs tools/mocap/pair/setup.sh and the moves' .npz in $PAIR_WORK/clips."""
import json
import os
import sys
from multiprocessing import Pool

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE + "/../mocap/pair", HERE + "/../clipping"]
from cast import who                        # noqa: E402
from body import BONES                      # noqa: E402
from pose import Clip, I, Retarget, between, skin   # noqa: E402
from rule import KIDS, arms, fk2            # noqa: E402

CAST = ["smallwoman", "man", "bigman", "bigwoman", "giant", "giantobese", "obesewoman"]
MOVES = {m["defName"]: m for m in json.load(open(HERE + "/../../data/defs/PoolMoves/PoolMoves.json"))}
GROWN, NOSE, THICK, RAIL_R = 1.17, .035, .055, .0215       # as in PoolMoves.cpp and pieces.py
WRIST_RAIL, WRIST_STONE = .6, .4           # cosine of how far a wrist bends, round a rail and pushing off the stone
STONE, MISS, TURN = .035, .04, 60          # flesh presses in this far where it rests (more on a very heavy body); a hand may be off by this much, and turned by so many degrees


def contacts(move, t, k):
    """PoolMoves::at: the row for this moment, laid out for this body."""
    rows = np.array(move["contacts"]).reshape(-1, 28)
    f = min(max(t / move["every"], 0), len(rows) - 1)
    i = min(int(f), len(rows) - 2)
    c = rows[i] + (rows[i + 1] - rows[i]) * (f - i)
    s = 1.0 if move["ladder"] else k / GROWN
    return [(c[o], c[o + 1:o + 4] * s, c[o + 4:o + 7], c[o + 7:o + 10]) for o in (0, 10)], [(c[o], c[o + 1:o + 4] * s) for o in (20, 24)]


def hold(w, far, reach):
    """PoolMoves.cpp poolHold: a hand holds what it can reach, and lets go of it by and by past that."""
    x = min(max((far / reach - .97) / .15, 0), 1)
    return w * (1 - x * x * (3 - 2 * x))


def elbow(move, sign, fingers):
    """PoolMoves.cpp settle: which way the elbows go. At the ladder behind the hand, so the forearm comes the way the fingers go round
    the rail; behind the hands that push off the stone."""
    return np.array([sign * .6, 0, -.25]) - fingers if move["ladder"] else np.array([sign * .6, 1, .1])


def forearm(S, W, a, c, pole):
    """PoolMoves.cpp poolForearm: from the elbow to the wrist, for an arm from S that has to reach W."""
    way = W - S
    far = min(max(np.linalg.norm(way), abs(a - c) + .01), (a + c) * .999)
    way = way / np.linalg.norm(way)
    pole = pole - way * (pole @ way)
    pole = pole / max(np.linalg.norm(pole), 1e-6)
    cos = np.clip((a * a + far * far - c * c) / (2 * a * far), -1, 1)
    return way * far - (way * a * cos + pole * a * np.sqrt(1 - cos * cos))


def wrist(fingers, palm, arm, WRIST):
    """PoolMoves.cpp poolWrist: the hand turns from the arm no further than a wrist does."""
    arm = arm / np.linalg.norm(arm)
    c = arm @ fingers
    if c >= WRIST:
        return fingers, palm
    side = fingers - arm * c
    f = arm * WRIST + side / max(np.linalg.norm(side), 1e-6) * np.sqrt(1 - WRIST ** 2)
    q = palm - f * (palm @ f)
    return f, q / np.linalg.norm(q)


def bend_leg(b, D, X, side, goal, w, pole=None):
    """PoolLegs: thigh and shin turned so the ankle comes to its goal, the knee staying on its own side."""
    S, E, W = (X[I[f"{n}_{side}"]] for n in ("thigh", "calf", "foot"))
    goal = W * (1 - w) + goal * w
    a, c = np.linalg.norm(E - S), np.linalg.norm(W - E)
    way = goal - S
    far = np.clip(np.linalg.norm(way), abs(a - c) + .01, (a + c) * .998)
    way /= np.linalg.norm(way)
    pole = E - S if pole is None else np.array(pole, float)
    pole = pole - way * (pole @ way) + 1e-4 * np.array([0, -1, 0])
    pole /= np.linalg.norm(pole)
    cos = np.clip((a * a + far * far - c * c) / (2 * a * far), -1, 1)
    knee = S + way * a * cos + pole * a * np.sqrt(1 - cos * cos)
    end = S + way * far
    first = between(E - S, knee - S)
    second = between(first @ (W - E), end - knee) @ first
    D = D.copy()
    foot = KIDS[I["foot_" + side]]
    for n in KIDS[I["thigh_" + side]]:
        if n not in foot:
            D[n] = (second if n in KIDS[I["calf_" + side]] else first) @ D[n]
    return D, fk2(b, D, X)


def pose(b, r, move, f):
    D, X = r.at(f)
    X = X - np.array([0, 0, 1.2 * r.k - (.035 * max(0, b.get("girth", 0)) if move["defName"] == "PoolSitIn" else 0)])
    hands, feet = contacts(move, f / 30, r.k)
    asked = [np.array(h[2]) for h in hands]
         # from the stones' top at the wall, or at their nose
    ankle = b["head"][I["foot_l"]][2]
    missed = turned = 0
    for side, (w, at) in zip("lr", feet):
        if w > .001:
            D, X = bend_leg(b, D, X, side, at + [0, 0, ankle - .085 * (GROWN if move["ladder"] else r.k)], w, (0, -1, .15) if move["ladder"] else None)
    o = np.zeros(26)
    for s, (w, at, fingers, palm) in enumerate(hands):
        sign = 1 if s == 0 else -1
        S, E, W = (X[I[f"{n}_{'lr'[s]}"]] for n in ("upperarm", "lowerarm", "hand"))
        a, c = np.linalg.norm(E - S), np.linalg.norm(W - E)
        w = hold(w, np.linalg.norm(at - S), a + c)
        pole = elbow(move, sign, fingers)
        arm = forearm(S, at, a, c, pole)
        if move["ladder"]:
            fingers, palm = wrist(fingers, palm, arm, WRIST_RAIL)
        else:                                               # the heel of the hand comes up as far as the fingers have to dip
            fingers, palm = wrist(fingers, palm, arm, WRIST_STONE)
            at = at + [0, 0, .20 * r.k / GROWN * max(0, -fingers[2] - .1)]
        hands[s] = w, at, fingers, palm
        o[13 * s:13 * s + 13] = [w, *at, *fingers, *palm, *pole]
    D, X = arms(b, D, X, np.array([0, -1.0, 0]), np.array([-1.0, 0, 0]), o)
    for s, side in enumerate("lr"):
        if hands[s][0] > .98:
            missed = max(missed, np.linalg.norm(X[I["hand_" + side]] - hands[s][1]))
            way = X[I["middle_01_" + side]] - X[I["hand_" + side]]
            turned = max(turned, np.degrees(np.arccos(np.clip(way @ asked[s] / np.linalg.norm(way) / np.linalg.norm(asked[s]), -1, 1))))
    return D, X, missed, turned


def rails():
    a = np.linspace(0, np.pi, 24)
    y = np.concatenate([np.full(40, .17), .17 * np.cos(a) - .01 * (1 - np.cos(a)) / 2, np.full(20, -.19)])
    z = np.concatenate([np.linspace(-1.5, .6, 40), .60 + .19 * np.sin(a), np.linspace(.6, 0, 20)])
    return np.stack([y, z - .018], 1)


def fits(move, b):
    """PoolMoves.cpp poolLadderFits: half a metre between the rails is not for everybody. The others use the edge."""
    return not move["ladder"] or (b["h"] < 1.93 and b.get("girth", 0) < .7)


def run(job):
    name, who_ = job
    move, b = MOVES[name], who(who_)
    c = Clip(name)
    r = Retarget(b, c)
    line = rails()
    out = 1 if name == "PoolSitIn" else -1
    stone = rail = miss = turn = 0
    what = ["", "", ""]
    for f in range(0, c.L, 3):
        D, X, m, a = pose(b, r, move, f)
        if a > turn:
            turn, what[2] = a, f"{f / 30:.1f}s"
        miss = max(miss, m)
        for p, v in zip(b["parts"], skin(b, D, X)):
            W = p["W"][~((np.abs(p["v"]).max(1) < .1) & (p["W"][:, I["pelvis"]] > .5))]
            v = v[~((np.abs(p["v"]).max(1) < .1) & (p["W"][:, I["pelvis"]] > .5))]     # not the mark at the skeleton's root
            y, z = v[:, 1] * out + (0 if move["ladder"] else -NOSE), v[:, 2]
            deep = np.maximum(np.minimum(y, -z), np.minimum(y + NOSE, np.minimum(-z, z + THICK)))   # from its top, the wall's face or the stone's nose
            if deep.max() > stone:
                stone, at = deep.max(), deep.argmax()
                what[0] = f"{f / 30:.1f}s {BONES[W[at].argmax()]}"
            if move["ladder"]:
                bone = W.argmax(1)
                own = np.array([not any(x in q for x in ("arm", "hand", "thumb", "index", "middle", "ring", "pinky")) for q in BONES])[bone]
                close = np.linalg.norm(v[:, None, 1:] - line[None], axis=2).min(1) < RAIL_R
                deep = np.where(own & close, np.abs(v[:, 0]) - .25 + RAIL_R, 0)       # hands close round it, arms lie along it
                if deep.max() > rail:
                    rail, at = deep.max(), deep.argmax()
                    what[1] = f"{f / 30:.1f}s {BONES[bone[at]]}"
    return name, who_, stone, rail, miss, turn, what


if __name__ == "__main__":
    for k in CAST:
        who(k)
    jobs = [(m, k) for m in (sys.argv[1:] or MOVES) for k in CAST if fits(MOVES[m], who(k))]
    with Pool(4) as p:
        found = p.map(run, jobs, chunksize=1)
    bad = 0
    for name, k, stone, rail, miss, turn, what in found:
        fail = stone > STONE + .006 * max(0, who(k).get("girth", 0) - 1) or rail > STONE or miss > MISS or turn > TURN
        bad += fail
        print(f"{name:15}{k:12} into stone {100 * stone:4.1f} cm {what[0]:18} into rail {100 * rail:4.1f} cm {what[1]:18} hand off {100 * miss:4.1f} cm turned {turn:3.0f} at {what[2]:5} {'FAIL' if fail else ''}")
    print("pool moves:", "FAILED" if bad else "passed", len(found), "runs")
    sys.exit(bool(bad))
