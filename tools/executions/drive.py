"""The killer's part in the long spear execution, staged as in the first film (sneed 2026-12-25: that one "did the right angle with the spear"): he stands
beside the hips of the one on the ground, facing the head, sets the left foot on the back, and drives the spear in low under the ribs on his own side, at
a slant, up through the chest. He stays on it with his weight, draws it out along itself and steps back.

keys(): the first film's legs and back at some moments, the arms put on the shaft anew (hers were broken). Kimodo (kimodo.py drive) makes one whole
move that passes through them. build(): the feet and the foot on the back, the fists round the shaft, the shaft to its spot as the back under it moves.

    python3 tools/executions/drive.py --keys       clips/DriveKeys.npz, what Kimodo gets
    python3 tools/executions/drive.py [--write]    clips/ExecSpearHeld.npz; says how much was corrected; --write: its row in MotionClips.json

Metres of the clip's own man (1.5 m); he faces -y, his left is +x. All places from the right foot, which never moves."""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from man import *
from spear import LENGTH, fist, fists
from wrists import wrist, bent

NAME, CLIP, MADE, STAGED = "ExecSpearHeld", "Motion_Exec_SpearHeld", "KimodoDrive", "FirstSpearLong"
END, SET, IN, OUT, FREE = 8.65, 3.74, 4.80, 6.60, 7.10            # the point touches the back; is all the way in; starts out; is out
FOOT_UP, FOOT_ON, FOOT_OFF, FOOT_DOWN = .10, .90, 7.55, 8.35
here = lambda ahead, left, up=0.: np.array([left, -ahead, up]) / 120   # centimetres of a man of 1.80 m
HEAD = -20.                                  # which way the one on the ground points, head first (degrees to his left)
_u, _n = (np.array([np.sin(np.radians(HEAD)), -np.cos(np.radians(HEAD)), 0.]), np.array([np.cos(np.radians(HEAD)), np.sin(np.radians(HEAD)), 0.]))   # along the back to the head; across it to his left
SPINE = here(63, 17)                         # where the foot is, on the small of the back: behind the wound, so that leg, arms and shaft never cross
SPOT = SPINE + (18 * _u - 13 * _n) / 120 + here(0, 0, 21)     # where the spear goes in: nearer the head than the foot, on his own side
GUARD = 75.                                  # in his guard he faces this much further right than for the thrust: both feet beside the body, not one on it
ACROSS = 54.                                 # the shaft comes from his right hip: degrees to the left of where he faces
SLANT = [(0, 67.), (1.1, 71.), (2.4, 78.), (OUT, 78.), (FREE, 74.), (END, 65.)]      # and downward: steep, or the shaft runs through his own shoulder as he leans on it
DEPTH = [(0, -10.), (1.1, -12.), (2.2, -36.), (2.9, -50.), (3.15, -50.), (SET, 0.), (3.95, 10.), (4.3, 14.), (IN, 23.), (5.45, 22.), (5.9, 30.), (OUT, 29.), (6.85, 18.), (FREE, -3.), (7.4, -9.), (END, -10.)]   # cm the point is in: lifted high, driven down, then leaned on twice, drawn out
GRIP = [(0, LENGTH), (.25, LENGTH), (1.1, 1.13), (7.2, 1.13), (8.5, LENGTH), (END, LENGTH)]      # from the upper fist to the point (m, of a man of 1.80 m)
APART = [(0, .36), (.3, .36), (1.2, .42), (7.4, .42), (END, .36)]            # between the fists: over a foot apart, or they can't push
# How a person drives a pole into the ground (sneed 2026-12-28: "think logically how it's done"): both thumbs toward the butt, the upper fist lifted over the head and the lower one
# before the chest; both arms come down together with the back behind them; then he hangs his weight on straight arms; and it is his legs and back that draw it out, the arms only
# bend at the end. In his guard the thumbs point to the point; the hands turn over with the shaft as it swings up and down again, or the wrists would have to: from when to when.
OVER = dict(Right=((.12, 1.20), (7.45, 8.52)), Left=((.05, 1.10), (7.35, 8.45)))
SIDEWAYS = 10.
RISE = [(0, 7.), (3.15, 9.), (SET, 5.), (IN, -2.), (5.4, 0.), (5.9, -5.), (OUT, -5.), (FREE, 6.), (END, 7.)]      # the first film bent him double: the hips so many centimetres higher; the left shoulder leads by so many degrees
LEAN = [(0, 8.), (1.2, 8.), (2.2, 1.), (3.1, -3.), (SET, 10.), (4.3, 17.), (IN, 21.), (5.4, 17.), (5.9, 22.), (OUT, 21.), (FREE, 8.), (END, 8.)]      # how far his back leans over the spear (degrees from upright): the weight he puts on it
KNEE = np.array([.45, -1., .3])              # the raised knee points outward, away from the shaft
POLE = {"Right": np.array([-.85, .1, -.6]), "Left": np.array([.75, -.15, -.7])}      # where his elbows point: out and down while the arms are up
PRESS = {"Right": np.array([-.6, .75, .1]), "Left": np.array([.8, .35, -.3])}      # out and back once he hangs on it, as in pushing oneself up off a wall
AT = [(.40, .55), (.90, .97), (1.7, 1.35), (2.4, 1.75), (3.2, 2.05), (3.74, 2.35), (4.3, 2.85), (4.8, 3.4), (5.9, 4.1), (6.6, 4.6), (6.9, 5.05), (7.3, 5.45), (7.75, 5.75)]     # (when, the first film's own second)


def shaft_at(t, ride=0.):
    """The upper fist and the way the shaft goes."""
    e, q = np.radians(curve(SLANT, t)), np.radians(ACROSS); v = np.array([np.sin(q) * np.cos(e), -np.cos(q) * np.cos(e), -np.sin(e)]); return SPOT + ride - v * (curve(GRIP, t) - curve(DEPTH, t) / 100) / 1.2, v


def palms(m, X, S): g = lambda k: X[m.i[S + k]]; return (g("HandIndex1") + g("HandPinky1")) / 2 * .75 + g("Hand") * .25


def grip(m, R, hip, hands, v, closed, pole=None):
    """Both fists closed round the shaft, thumbs toward the point as in any thrust: {side: place}. The elbow bends about its own axis, the hand
    goes on straight from the forearm and tilts only as far as the shaft needs. Hand and arm depend on each other, so a few rounds."""
    for S, to in hands.items():
        h, a = m.i[S + "Hand"], m.i[S + "ForeArm"]
        for _ in range(4):
            X = m.fk(R, hip); elbows(m, R, X, pole); D = R[a] @ m.R0[a].T @ m.R0[h]
            for k in m.kids[h]: R[k] = D @ m.R0[h].T @ m.R0[k]
            fist(m, R, S, closed); X = m.fk(R, hip); wrap = unit(X[m.i[S + "HandIndex1"]] - X[m.i[S + "HandPinky1"]]); off = np.degrees(np.arccos(np.clip(wrap @ v, -1, 1))); by = about(np.cross(wrap, v), max(0., off - 15.))
            for k in m.kids[h]: R[k] = by @ R[k]
            X = m.fk(R, hip); m.limb(R, X, (S + "Arm", S + "ForeArm", S + "Hand"), to + X[h] - palms(m, X, S), pole=pole and pole[S])
    # What is left of the turn at the wrist is shared with the forearm, as its two bones do.
    elbows(m, R, m.fk(R, hip), pole)
    for S in hands:
        h, a = m.i[S + "Hand"], m.i[S + "ForeArm"]; X = m.fk(R, hip); u = unit(X[h] - X[a]); Q = (R[h] @ m.R0[h].T) @ (R[a] @ m.R0[a].T).T; w = np.array([Q[2, 1] - Q[1, 2], Q[0, 2] - Q[2, 0], Q[1, 0] - Q[0, 1]]); R[a] = about(u, float(np.clip(np.degrees(2 * np.arctan2(w @ u, 1 + np.trace(Q))) * .5, -45, 45))) @ R[a]


def poles(t): u = float(ease(SET - .25, 4.4, t)) * (1 - float(ease(OUT + .1, FREE + .1, t))); return {S: unit(unit(POLE[S]) * (1 - u) + unit(PRESS[S]) * u) for S in POLE}


def turned_over(t): return {S: float(ease(*a, t)) * (1 - float(ease(*b, t))) for S, (a, b) in OVER.items()}


SURE = {}                       # how each wrist is with the thumb this way and that, with the shaft where it is held so: in between, a fist round it is no pose for an arm
BENDS, OPEN = 50., .6           # how far a wrist bends while the hand turns over; how far the fingers open for it


def grips(m, R, hip, hands, v, closed, pole, over):
    """grip() with each hand's thumb toward the point (0), toward the butt (1), or on its way from the one to the other. A hand turns over as a real one does (sneed 2026-12-29:
    "their hands go crazy and rotate around the wrist"): the fingers open, the forearm rolls, never past what an arm can do, the wrist hardly bends, and they close again."""
    for S, to in hands.items():
        u = over[S]; r = [R.copy() for _ in range(2)]; kids = m.kids[m.i[S + "Arm"]]; h = m.i[S + "Hand"]
        for k, way in enumerate((v, -v)):
            if (u < 1, u > 0)[k]: grip(m, r[k], hip, {S: to}, way, closed, pole)
        if not 0 < u < 1:
            for k in kids: R[k] = r[int(u >= 1)][k]
            SURE.setdefault((S, int(u >= 1)), wrist(m, R, S)); continue
        (b0, t0), (b1, t1) = (SURE.get((S, k)) or wrist(m, r[k], S) for k in (0, 1)); edge = float(np.sin(np.pi * u)); bend = b0 * (1 - u) + b1 * u; far = np.linalg.norm(bend); bend = bend * (1 - edge + edge * min(1., BENDS / max(far, 1e-6))); roll = t0 * (1 - u) + t1 * u
        for _ in range(4):
            bent(m, R, S, bend, roll); fist(m, R, S, closed)
            for k in m.kids[h]:
                if k != h: R[k] = halfway(R[k], R[h] @ m.R0[h].T @ m.R0[k], OPEN * edge)
            X = m.fk(R, hip); m.limb(R, X, (S + "Arm", S + "ForeArm", S + "Hand"), to + X[h] - palms(m, X, S), pole=pole and pole[S]); elbows(m, R, m.fk(R, hip), pole)
        bent(m, R, S, bend, roll)
        for k in kids: R[k] = ortho(R[k])


def guard():
    """How he stands with a spear: the feet and back of the stance, the arms of the first film's guard, the point low and ahead. (skeleton, turns, joints from the
    right foot), turned as he faces for the thrust."""
    m, a = Man("ExecSpear"), staged(); R = m.R[0].copy(); top = m.i["Spine2"]
    for S in ("Left", "Right"):
        for k in m.kids[m.i[S + "Shoulder"]]: R[k] = R[top] @ a.R[0][top].T @ a.R[0][k]
    hip = m.P[0][m.i["Hips"]]; X = m.fk(R, hip); p, q = palms(m, X, "Right"), palms(m, X, "Left"); v = unit(unit(q - p) + [0, 0, -.35]); grip(m, R, hip, {"Right": p, "Left": p + v * .36}, v, fists(), POLE)
    X = m.fk(R, hip); Z = about((0, 0, 1), -GUARD); look(m, R, hip, Z.T @ SPOT + X[m.i["RightFoot"]] * [1, 1, 0]); X = m.fk(R, hip); return m, np.array([Z @ r for r in R]), (X - X[m.i["RightFoot"]] * [1, 1, 0]) @ Z.T


def staged():
    """The first film's clip on the skeleton of the others."""
    a, m = Man(STAGED), Man("ExecSpear"); D = a.R @ np.swapaxes(a.R0, 1, 2)[None]; of = lambda k: a.i[k] if k in a.i else of(TREE.get(k) or "Hips")
    m.R = np.stack([D[:, of(n)] @ m.R0[k] for k, n in enumerate(m.names)], 1); hips = a.P[:, a.i["Hips"]] * (m.H0[m.i["Hips"]][2] / a.H0[a.i["Hips"]][2]); m.P = np.array([m.fk(r, h) for r, h in zip(m.R, hips)]); return m


def keys():
    m = staged(); still, R0, X0 = guard(); closed = fists(); P, Rs = [], []; p0, q0 = palms(still, X0, "Right"), palms(still, X0, "Left"); top = m.i["Spine2"]
    for f in range(int(round(END * FPS)) + 1):
        t = f / FPS; R, hip = m.at(paced(AT, np.clip(t, AT[0][0], AT[-1][0]))); X = m.fk(R, hip); hip = hip - X[m.i["RightFoot"]] * [1, 1, 0]; w = min(float(ease(0., .55, t)), 1 - float(ease(7.75, END, t)))
        R = np.array([halfway(p, q, w) for p, q in zip(R0, R)]); hip = X0[still.i["Hips"]] * (1 - w) + (hip + here(-11, 0, curve(RISE, t))) * w; e = np.radians(curve(LEAN, t)); goal = np.array([-.10 * np.sin(e), -np.sin(e), np.cos(e)])
        for b, u in (("Spine", .4), ("Spine1", .6), ("Spine2", 1.)):
            X = m.fk(R, hip); up = unit(X[m.i["Neck"]] - X[m.i[b]]); m.turn(R, b, halfway(np.eye(3), between(up, goal), u * w) @ about((0, 0, 1), -SIDEWAYS / 3 * w))
        X = m.fk(R, hip); on = float(ease(.35, .9, t)) * (1 - float(ease(7.6, 8.1, t))); m.limb(R, X, ("LeftUpLeg", "LeftLeg", "LeftFoot"), X[m.i["LeftFoot"]] * (1 - on) + (SPINE + here(-6, 0, 28)) * on, pole=unit(X[m.i["LeftLeg"]] - (X[m.i["LeftUpLeg"]] + X[m.i["LeftFoot"]]) / 2) * (1 - on) + unit(KNEE) * on); m.limb(R, m.fk(R, hip), ("RightUpLeg", "RightLeg", "RightFoot"), X0[still.i["RightFoot"]])
        a, v = shaft_at(t); s = float(ease(.3, 1.1, t)) * (1 - float(ease(7.6, 8.5, t))); a = p0 * (1 - s) + a * s; v = unit(unit(q0 - p0) * (1 - s) + v * s); C = R[top] @ R0[top].T
        for S in ("Left", "Right"):
            for k in m.kids[m.i[S + "Shoulder"]]: R[k] = C @ R0[k]
        grips(m, R, hip, {"Right": a, "Left": a + v * curve(APART, t)}, v, closed, poles(t), turned_over(t)); P.append(m.fk(R, hip)); Rs.append(R)
    return m, np.array(P), np.array(Rs)


def round_him(m, X, a, on):
    """The upper fist on its way between hip and chest: round his flank and belly, not through them."""
    g = lambda n: X[m.i[n]]; side = unit((g("RightUpLeg") - g("LeftUpLeg")) * [1, 1, 0]); ahead = np.cross((0, 0, 1), side); c = a - (g("Hips") * .5 + g("Spine2") * .5); s, f = c @ side, c @ ahead; r = np.hypot(s, f)
    lack = max(0., .22 - r) * on * float(1 - ease(.02, .16, g("Hips")[2] - a[2])) * float(1 - ease(.0, .12, a[2] - g("Neck")[2]))
    way = side * max(s, .03) + ahead * f; return a + unit(way) * lack


def faced(P, Rs, by=GUARD):
    """As the game has it: he faces -y in his guard."""
    Z = about((0, 0, 1), by); return np.asarray(P) @ Z.T, np.array([[Z @ r for r in R] for R in Rs])


def build():
    """The killer's part. Where the front hand would fall short of the shaft he leans in from the back, and the same is tried again."""
    lean = None
    for k in range(6): *out, short = built(lean, k == 5); lean = short if lean is None else lean + short
    return out


def built(lean, lively=False):
    import victim
    made = smooth(Man(MADE), 1.5); m, R0, P0 = guard(); closed = fists(); vm, vP, *_ = victim.build(); n = int(round(END * FPS)) + 1; Z = about((0, 0, 1), -GUARD); H = about((0, 0, 1), HEAD)
    ride = {b: (lambda q: (q[0], q[1] @ H.T))(victim.moved(vP, vm, b)) for b in ("Spine2", "Spine")}; rides = lambda t, b: np.array([np.interp(t, ride[b][0], c, 0., 0.) for c in ride[b][1].T])
    wide = np.exp(-.5 * (np.arange(-15, 16) / 6) ** 2); wide /= wide.sum(); lean = np.zeros(n) if lean is None else np.convolve(np.pad([lean[max(0, f - 6):f + 7].max() for f in range(n)], 15, "edge"), wide, "valid"); short = np.zeros(n)
    said = dict(right=0., left=0., foot=0.); P, Rs, depth = [], [], []
    toe = P0[m.i["LeftToeBase"]] - P0[m.i["LeftFoot"]]; tread = {b: about((0, 0, 1), np.degrees(np.arctan2(.10, 1.) + np.arctan2(-toe[0], -toe[1]))) @ R0[m.i[b]] for b in ("LeftFoot", "LeftToeBase")}
    out = {S: unit(P0[m.i[S + "ForeArm"]] - (P0[m.i[S + "Arm"]] + P0[m.i[S + "Hand"]]) / 2) for S in POLE}
    for f in range(n):
        t = f / FPS; R, hip = made.at(min(t, (len(made.P) - 1) / FPS)); R = np.array([Z @ r for r in R]); hip = Z @ (hip - made.P[0][made.i["RightFoot"]] * [1, 1, 0]); own = min(float(ease(.0, .35, t)), 1 - float(ease(END - .4, END - .05, t)))
        R = np.array([halfway(p, q, own) for p, q in zip(R0, R)]) if own < 1 else R; hip = P0[m.i["Hips"]] * (1 - own) + hip * own + here(-6, 0, 0) * float(ease(2.9, 4.3, t)) * (1 - float(ease(OUT, FREE, t))); on = float(ease(FOOT_UP, FOOT_ON, t)) * (1 - float(ease(FOOT_OFF, FOOT_DOWN, t)))
        X = m.fk(R, hip); there = SPINE + here(-6, 0, 28) + rides(t, "Spine"); foot = P0[m.i["LeftFoot"]] * (1 - on) + there * on + here(0, -4, 16) * np.sin(np.pi * on) ** 1.5
        if on > .98: said["foot"] = max(said["foot"], np.linalg.norm(foot - X[m.i["LeftFoot"]]))
        for b in ("RightFoot", "RightToeBase"): R[m.i[b]] = R0[m.i[b]]
        for b in tread: R[m.i[b]] = halfway(R0[m.i[b]], tread[b], on)
        m.limb(R, X, ("RightUpLeg", "RightLeg", "RightFoot"), P0[m.i["RightFoot"]]); m.limb(R, X, ("LeftUpLeg", "LeftLeg", "LeftFoot"), foot)
        # Then the arms: his own swing until the shaft is taken to its line.
        X = m.fk(R, hip); a, v = shaft_at(t, rides(t, "Spine") * float(ease(SET - .15, SET + .15, t)) * (1 - float(ease(FREE, FREE + .3, t)))); on = float(ease(.1, 1.45, t)) * (1 - float(ease(7.3, 8.5, t))); p, q = palms(m, X, "Right"), palms(m, X, "Left"); w = unit(unit(q - p) * (1 - on) + v * on + here(0, 80, 0) * np.sin(np.pi * on)); a = p * (1 - on) + a * on + here(20, -22, 5) * np.sin(np.pi * on) + here(0, 0, 24) * float(ease(.2, .5, t)) * (1 - float(ease(.6, 1.2, t)))      # the butt goes round the right shoulder, not through it
        a = round_him(m, X, a, float(ease(.0, .25, t)) * (1 - float(ease(END - .3, END, t))))
        b = a + w * (np.linalg.norm(q - p) * (1 - on) + curve(APART, t) * on)
        if lean[f] > 0:
            for k in ("Spine", "Spine1", "Spine2"): X = m.fk(R, hip); m.turn(R, k, about(np.cross(X[m.i["LeftArm"]] - X[m.i["Spine"]], b - X[m.i["LeftArm"]]), np.degrees(lean[f] * .3 / .45) / 3) @ about((0, 0, 1), -35. * (1 - np.exp(-np.degrees(lean[f] * .8 / .17) / 35.)) / 3))      # the left shoulder comes forward first, then the back
        if on > .98: said["right"] = max(said["right"], np.linalg.norm(a - p)); said["left"] = max(said["left"], np.linalg.norm(b - q))
        look(m, R, hip, SPOT + rides(t, "Spine"))
        grips(m, R, hip, {"Right": a, "Left": b}, w, closed, {S: unit(out[S] * (1 - on) + poles(t)[S] * on) for S in POLE}, turned_over(t)); X = m.fk(R, hip); short[f] = np.linalg.norm(b - palms(m, X, "Left")); P.append(X); Rs.append(R); depth.append(100 * curve(GRIP, t) - 120 * np.linalg.norm(SPOT + rides(t, "Spine") - palms(m, X, "Right")))
    P = calm(m, P, Rs)
    if lively:      # live.py: he works at it with his weight and breath; both fists stay on the shaft, the shaft on its line
        import live
        firm = np.ones(n); T = np.arange(n) / FPS; ends = np.array([min(float(ease(.1, .6, t)), 1 - float(ease(END - .6, END - .1, t))) for t in T]); P, Rs = live.loosen(m, P, Rs, ("Right", "Left"), [(SET, .8), (IN, .6), (5.9, .5), (OUT + .15, -.5)], dict(Left=firm, Right=firm), ends, wind=np.array([.55 * float(ease(2.6, 3.4, t)) * (1 - float(ease(3.5, 3.95, t))) + .35 * float(ease(5.1, 5.6, t)) * (1 - float(ease(5.65, 5.95, t))) + .6 * float(ease(OUT, FREE, t)) * (1 - float(ease(FREE + .1, FREE + .7, t))) for t in T]), breath=(1.8, 2.)); Rs = list(Rs); P = calm(m, P, Rs, 1.5)
        import supple      # and his shoulders and elbows work at it; before and after, the spear swings with him
        on = np.array([float(ease(.55, 1.2, t)) * (1 - float(ease(FREE + .1, FREE + .7, t))) for t in T]); on = np.maximum(on, 1 - ends); P, Rs = supple.supple(m, P, Rs, dict(Left=on, Right=on), np.ones(n), np.array([float(ease(0, .3, t)) * (1 - float(ease(END - .3, END, t))) for t in T]))
    P, Rs = faced(P, Rs); print("front hand short by at most %.0f cm" % (short.max() * 120)); return m, P, Rs, said, np.array(depth), short


def place(out, before, lies, skin=.2):
    """The one on the ground under the drawn frames of the killer (stage.py, facing +x, his left +y): the head HEAD + GUARD to his left, the spot low under the ribs on
    his side where the point comes down. Returns the seconds of the contact, the turn, the place, the middle of it all."""
    from spear import palm, shaft
    from pose import I
    from stage import FPS as F
    X = lies(FOOT_ON)[1]; up = X[I["neck_01"]] - X[I["pelvis"]]; to = np.radians(HEAD + GUARD); q = to - np.arctan2(up[1], up[0]); c, s = np.cos(q), np.sin(q); Rz = np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]]); Y = lies(SET)[1] @ Rz.T; hit = int((before + SET) * F)
    at = palm(out[hit]["X"], "r") + shaft(out[hit]["X"]) * curve(GRIP, SET); ribs = Y[I["spine_02"]] * .4 + Y[I["spine_03"]] * .6; go = (at - ribs + .11 * np.array([-np.sin(to), np.cos(to), 0])) * [1, 1, 0]
    return SET, Rz, go, (at + out[hit]["X"][I["pelvis"]] * [1, 1, 0]) / 2 + [0, 0, .55]


if __name__ == "__main__":
    if "--keys" in sys.argv: m, P, R = keys(); keep(m, *faced(P, R), "DriveKeys"); print(hardest(m, P)); sys.exit()
    m, P, R, said, depth = build(); keep(m, P, R, NAME)
    if "--write" in sys.argv: write(P, m, CLIP, NAME, SET, "tools/executions/drive.py: the first film's staging, the body by Kimodo.")
    print(f"{len(P) / FPS:.2f} s; corrected at most: right hand {said['right'] * 120:.0f} cm, left hand {said['left'] * 120:.0f} cm, the foot on the back {said['foot'] * 120:.0f} cm (of a 1.80 m man)")
    print(" ".join(f"{t:.1f}:{depth[int(t * FPS)]:.0f}" for t in np.arange(1., 7.8, .3)), "cm deep (below 0: over the back)"); print(hardest(m, P)); print(knees(m, P))
