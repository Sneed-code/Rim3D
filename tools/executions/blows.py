"""Standing blows made of whole recordings (sneed 2026-12-28: "just have the guy standing", "none of the arms have fluid movement"): one recorded swing after the other, each played
forward from drawing back to its follow-through, the next one taking over while the last still swings out. Nothing is played backwards and no arm is led by hand: they stand where the
weapon lands by itself, back and knees give what the target lies lower than in the recording, and the arm only makes up the last centimetres."""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from man import *
from drive import palms
from spear import fist, fists
from acts import Z, blade, man
import live


def mixed(A, B, u): return (np.array([halfway(x, y, u) for x, y in zip(A[0], B[0])]), A[1] * (1 - u) + B[1] * u) if 0 < u < 1 else B if u >= 1 else A


class Blows:
    """swings: (clip, the clip's second that lands, when it lands here, pace, seconds of the clip before it that play); over: how long one takes over from the last."""

    def __init__(s, swings, reach, length, over=.30):
        s.swings, s.reach, s.length, s.over = swings, reach, length, over; s.m = man(swings[0][0]); s.at = []; first = None
        for clip, hit, t, pace, lead in swings:      # all from the same stance, each turned on its feet so that they land in the same direction
            m = man(clip); X = m.fk(*m.at(hit)); feet = np.array([X[m.i[S + "Foot"]] for S in ("Left", "Right")]); mid = feet.mean(0) * [1, 1, 0]; tip = blade(m, X, reach)[0] - mid; way = np.degrees(np.arctan2(tip[1], tip[0]))
            if first is None: first = mid, way, feet
            q = Z(first[1] - way); o = first[0] - q @ mid; s.at.append((q, o, (first[2] - feet @ q.T - o) * [1, 1, 0]))

    def one(s, k, t):
        clip, hit, land, pace, lead = s.swings[k]; m = man(clip); q, o, step = s.at[k]; u = hit + (t - land) * pace; end = (len(m.P) - 1) / FPS; R, h = m.at(float(np.clip(u, 0, end - .01))); R = np.array([q @ r for r in R]); h = q @ h + o; X = m.fk(R, h)
        for S, d in zip(("Left", "Right"), step):
            if d @ d > 1e-6: m.limb(R, X, (S + "UpLeg", S + "Leg", S + "Foot"), X[m.i[S + "Foot"]] + d); X = m.fk(R, h)
        return R, h

    def pose(s, t):
        B = s.swings; begins = [b[2] - b[4] / b[3] for b in B]; out = s.one(0, max(t, begins[0]))
        for k in range(1, len(B)):
            if t > begins[k]: out = mixed(out, s.one(k, t), float(ease(begins[k], begins[k] + s.over, t)))
        return out


def low(b, t, before=.34, after=.62): return float(ease(b[2] - before, b[2] - .01, t)) * (1 - float(ease(b[2] + .06, b[2] + after, t)))


def play(s, yaw, shift, lean, sink, go):
    """(joints, turns) of the whole act; for each blow they bend (lean, degrees), sink (m) and shift their weight (go) to what they hit, back first and out of it slowly."""
    m = s.m; Q = Z(yaw); P, Rs = [], []; side = Q @ np.array([1., 0, 0])
    for f in range(int(s.length * FPS) + 1):
        t = f / FPS; R, h = s.pose(t); R = np.array([Q @ r for r in R]); h = Q @ h + shift; X = m.fk(R, h); feet = {S: X[m.i[S + "Foot"]].copy() for S in ("Left", "Right")}; W = np.array([low(b, t) for b in s.swings]); E = np.array([low(b, t + .05) for b in s.swings])
        h = h + E @ go - [0, 0, E @ sink]; m.turn(R, "Hips", about(side, E @ lean * .25))
        for b, u in (("Spine", .3), ("Spine1", .25), ("Spine2", .2)): m.turn(R, b, about(side, W @ lean * u))
        m.turn(R, "Neck", about(side, -W @ lean * .3))
        for S, to in feet.items(): X = m.fk(R, h); m.limb(R, X, (S + "UpLeg", S + "Leg", S + "Foot"), to)
        P.append(m.fk(R, h)); Rs.append(R)
    return np.array(P), Rs


def placed(s, spots, yaw, most=.13):
    """Turned to `yaw` and set down so that the blows land on their spots: level by where they stand and lean over, height by how far they bend. Says what the arm still has to make up."""
    m = s.m; n = len(s.swings); shift = np.zeros(3); lean, sink, go = np.full(n, 15.), np.zeros(n), np.zeros((n, 3)); hits = [int(round(b[2] * FPS)) for b in s.swings]; tips = lambda P: np.array([blade(m, P[f], s.reach)[0] for f in hits])
    for k in range(9):
        miss = np.array(spots) - tips(play(s, yaw, shift, lean, sink, go)[0]); shift = shift + miss.mean(0) * [1, 1, 0]; down = -miss[:, 2]
        lean, sink = np.clip(lean + down * 45, -14, 42), np.clip(sink + down * .35, 0, .22)
        if k > 2: go = go + (miss - miss.mean(0)) * [.8, .8, 0]; go *= np.minimum(1, most / np.maximum(np.linalg.norm(go, axis=1), 1e-6))[:, None]
    P, Rs = play(s, yaw, shift, lean, sink, go); return P, Rs, np.array(spots) - tips(P), (shift, lean, sink)


def landed(s, P, Rs, miss):
    """The last centimetres: the striking arm as a whole, over the fall of each blow."""
    m = s.m; closed = fists(); T = [b[2] for b in s.swings]
    for f, R in enumerate(Rs):
        t = f / FPS; by = sum(d * float(ease(b - .30, b - .02, t)) * (1 - float(ease(b + .05, b + .45, t))) for b, d in zip(T, miss))
        if np.linalg.norm(by) > .001: h = m.i["RightHand"]; m.limb(R, P[f], ("RightArm", "RightForeArm", "RightHand"), P[f][h] + by)
        fist(m, R, "Right", closed); P[f] = m.fk(R, P[f][m.i["Hips"]])
    return P, Rs
