"""The other long executions, staged as in the first film (sneed 2026-12-25: "can you do all the other execution varieties"), each for a kind of weapon:

    slash2   two-handed blade: hauled onto the knees by the collar, a step back, the sword goes up overhead and comes straight down on the bared neck
    axe2     two-handed axe: the same haul, one chop from overhead
    blunt2   two-handed hammer: heaved onto the back by the shoulder, the hammer comes down through the raised hands

The blow is always one whole recorded swing (nothing in it is bent), and everybody is placed so that it lands by itself. What comes before it is made by
Kimodo (kimodo.py) out of poses of other recordings: keys(). built() then joins the two, keeps the standing feet where they are, closes the hand on the
collar or shoulder it pulls, and lays the one on the ground on it.

    python3 tools/executions/acts.py NAME --keys       the poses, as a picture (acts_NAME.png in WORK)
    kimodo.py NAME_k NAME_v                            the killer's and the other one's motion; best tries over clips/Kimodo_<job>.npz
    python3 tools/executions/acts.py NAME              clips/Exec_<NAME>.npz and Exec_<NAME>Victim.npz

Metres of the clip's own man (1.5 m), one frame for both: the one on the ground lies with the hips at the origin and the head at +x."""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from man import *
from drive import grip, palms
from spear import fist, fists
import live, supple, weight

Z = lambda deg: about((0, 0, 1), deg)
SIDE = dict(left=0., right=180.)             # on which side of the one on the ground the killer stands: which way they face (they face -y as recorded)
_men = {}


def man(name): return _men.setdefault(name, Man(name))


def pose(clip, t, yaw=0., at=None, of=None, up=0.):
    """A moment of a recording, turned and set down: `at`: where `of` (a joint, a function of the joints; the hips if none) goes on the ground."""
    m = man(clip); R, hip = m.at(t); q = Z(yaw); R = np.array([q @ r for r in R]); hip = q @ hip + [0, 0, up]
    if at is not None: X = m.fk(R, hip); o = X[m.i[of]] if isinstance(of, str) else of(m, X) if of else hip; hip = hip + [at[0] - o[0], at[1] - o[1], 0]
    return m, R, hip


def behind(left, right, neck, low): return -unit(np.cross(left - right, neck - low))      # the way out of someone's back
def nape(m, X): g = lambda k: X[m.i[k]]; return g("Neck") * .75 + g("Spine2") * .25 + behind(g("LeftArm"), g("RightArm"), g("Neck"), g("Spine1")) * .065
def blade(m, X, s):   # a point of the weapon, metres from the upper hand; and the way it points
    a, b = X[m.i["RightHandIndex1"]], X[m.i["RightHandPinky1"]]; w = unit(a - b); return (a + b) / 2 + w * s / 1.2, w


# For each act: the recorded swing, when it begins, which second of it lands, how far along the weapon (m), whom Kimodo's sentences describe.
ACTS = dict(
    slash2=dict(swing="HammerSledgeSlam", begin=3.2, reach=.68, side="right", victim="knees", length=1.95,      # sneed 2026-12-28: straight up and straight down, never round to the side
                killer="A person bends down, grabs someone by the collar with the left hand and hauls them up onto their knees, then steps back with a sword in both hands."),
    axe2=dict(swing="HammerSledgeSlam", begin=3.2, reach=.72, side="right", victim="knees", length=1.95,
              killer="A person bends down, grabs someone by the collar with the left hand and hauls them up onto their knees, then steps back with an axe in both hands."),
    blunt2=dict(swing="HammerSledgeSlam", begin=3.3, reach=.78, side="left", victim="back", length=1.95,
                killer="A person bends down, grabs someone by the shoulder with the left hand and throws them over, then steps back with a hammer in both hands."))
GRAB, HELD = .85, dict(knees=2.15, back=1.55)      # the hand closes on the collar; lets go
PACE = dict(knees=[(0., 0.), (.85, .92), (1.25, 1.48), (1.65, 1.97), (2.1, 2.25), (3., 3.), (6., 6.)], back=[(0., 0.), (6., 6.)])      # Kimodo's one on the ground rises a little late for the hand that pulls
KNEEL = np.array([.10, 0.])                        # where the hips are, once on the knees
SAYS = dict(knees="A person lying face down on the ground is pulled up onto their knees, kneels and holds both hands together in front of the chest, begging and trembling.",
            back="A person lying face down is rolled over onto their back, then raises both hands in front of the face to protect themselves, trembling.")


def lying(t=0.): return pose("ExecSpearHeldVictim", t, 90.)


def rolled(t):
    """The recorded roll onto the front, backwards: heaved up by the near shoulder and over onto the back, away from the killer."""
    m = man("ExecRollBack"); R, hip = pose("ExecRollBack", max(0., (len(m.P) - 1) / FPS - t), 90.)[1:]; return m, R, hip


def knelt(t, rise, bow, turn=0.):
    """On the knees, facing +x: the thighs so many degrees up off the heels, the back bent forward so far."""
    m, R, hip = pose("KneelToPray", t, 90., KNEEL); X = m.fk(R, hip); T = about((0, 1, 0), rise); knee = (X[m.i["LeftLeg"]] + X[m.i["RightLeg"]]) / 2; hip = knee + T @ (hip - knee)
    for S in ("Left", "Right"): R[m.i[S + "UpLeg"]] = T @ R[m.i[S + "UpLeg"]]
    for b, u in (("Spine", .4), ("Spine1", .35), ("Spine2", .25)): m.turn(R, b, about((0, 1, 0), bow * u) @ Z(turn * u))
    if bow > 30: m.turn(R, "Neck", about((0, 1, 0), 12.))
    return m, R, hip


def victim_keys(a):
    if a["victim"] == "knees":
        return [(0, *lying(0.)), (.75, *lying(.25)), (2.0, *knelt(.95, 25., 5.)), (2.5, *knelt(.92, 12., 50.)), (3.4, *knelt(.95, 14., 62., 5.)), (4.3, *knelt(.93, 12., 60.))]      # the head pushed down: the neck lies bare
    out = [(0, *lying(0.))] + [(GRAB + u, *rolled(u * 1.6)) for u in (0., .25, .5, .75, .98)]
    for t, up in ((2.3, .30), (3.2, .33), (4.3, .30)):
        m, R, hip = rolled(9.); X = m.fk(R, hip); face = X[m.i["Head"]]
        for S, y in (("Left", 1), ("Right", -1)):   # facing up, the head at +x: his left is at -y
            to = face + [-.06, -.10 * y, up]; m.limb(R, X, (S + "Arm", S + "ForeArm", S + "Hand"), to, pole=np.array([-.5, -.8 * y, .1])); X = m.fk(R, hip)
            h = m.i[S + "Hand"]; way = unit(np.array([.1, .12 * y, 1.])); D = frame(way, np.array([.1, 0, 0.]) + [0, 0, .0]) @ frame(m.H0[m.i[S + "HandMiddle1"]] - m.H0[h], np.array([0, 0, -1.])).T   # palms up and out
            for c in m.kids[h]: R[c] = D @ R0(m)[c]
        out.append((t, m, R, hip))
    return out


def R0(m): return m.R0


def at_key(keys, t):
    """Where the joints are between two keys, straight across: near enough to stand by."""
    ts = [k[0] for k in keys]; i = int(np.clip(np.searchsorted(ts, t, "right") - 1, 0, len(ts) - 2)); u = np.clip((t - ts[i]) / (ts[i + 1] - ts[i]), 0, 1); X = [k[1].fk(k[2], k[3]) for k in keys[i:i + 2]]; return keys[i][1], X[0] * (1 - u) + X[1] * u


def held_at(a, m, X):
    """What the free hand holds: the collar at the nape, or the shoulder on the killer's side."""
    if a["victim"] == "knees": return nape(m, X)
    return X[m.i["LeftArm"]] + [0, 0, .05]


def target(a, m, X): return X[m.i["Neck"]] * .6 + X[m.i["Head"]] * .4 if a["victim"] == "knees" else X[m.i["Head"]] + [0, 0, .06]


def landing(a, m, X):
    """Where the swing has to begin, and its second that lands: the weapon passes the neck, or comes down on the head, `reach` from the hand."""
    to = target(a, m, X); c = man(a["swing"]); yaw = SIDE[a["side"]]; best = None
    for t in np.arange(.5, a["length"] - .2, 1 / 120):
        p, w = blade(c, c.fk(*c.at(t)), a["reach"]); v = (blade(c, c.fk(*c.at(t + 1 / 60)), a["reach"])[0] - p) * 60
        off = abs(p[2] - to[2]) if v[2] < -2 else 9.                                             # it comes down past that height
        if best is None or off < best[0]: best = off, t, p
    if best[0] > 1: t = best[1] = None
    _, t, p = best; q = Z(yaw) @ p; o = c.at(0.)[1]; return t, np.array([to[0] - q[0], to[1] - q[1]]), p[2] - to[2]


def carried(m, R, hip, side=1):
    """The weapon in one hand, held away from both while the other hand is busy: out to the right and back, the point up."""
    X = m.fk(R, hip); s = X[m.i["RightArm"]]; r = unit((X[m.i["RightUpLeg"]] - X[m.i["LeftUpLeg"]]) * [1, 1, 0] + (s - X[m.i["LeftArm"]]) * [.3, .3, 0]); f = np.cross([0, 0, 1.], r); to = s + (r * .27 - f * .10 + [0, 0, -.30]); w = unit(r * .55 - f * .35 + [0, 0, .75])
    return to, w, unit(r * .6 - f * .8 + [0, 0, -.2])


def killer_keys(a, vk):
    yaw = SIDE[a["side"]]; closed = fists(); vm, X = at_key(vk, a["begin"] + .9); t_hit, start, over = landing(a, vm, X); out = []; reach = np.array([.17, -.50, 0.]); q = Z(yaw); away = q @ np.array([0, 1., 0])
    swing = lambda t: (lambda m, R, h: (m, np.array([q @ r for r in R]), q @ h + [*start, 0]))(man(a["swing"]), *man(a["swing"]).at(t))
    grab = {t: held_at(a, *at_key(vk, t)) for t in (GRAB, 1.2, 1.55, 1.95)}; first = grab[GRAB] - q @ reach + away * .22
    m, R, hip = swing(0.); out.append((0., m, R, hip * [0, 0, 1] + [*first[:2], 0]))
    for t, s in ((GRAB, 1.5), (1.2, 1.9), (1.55, 2.3), (1.95, 2.7)):
        g = grab[t]
        if a["victim"] == "back" and t > 1.5: g = grab[1.2] + [0, 0, .28] + away * (-.10)
        m, R, hip = pose("HarvestPick", s, yaw, (g - q @ reach)[:2]); to, w, pole = carried(m, R, hip); hold = {"Left": np.array(g)}
        if a["victim"] == "back" and t > 1.6: hold = {}
        grip(m, R, hip, {"Right": to}, w, closed, dict(Right=pole, Left=q @ np.array([.8, .2, -.4])))
        if hold: grip(m, R, hip, hold, unit(q @ np.array([-1., 0, 0])), closed, dict(Right=pole, Left=q @ np.array([.8, .4, -.2])))
        out.append((t, m, R, hip))
    out += [(a["begin"], *swing(0.)), (a["begin"] + .1, *swing(.1))]; return out, dict(hit=a["begin"] + t_hit, start=start, over=over * 120, q=q, swing=swing)


def keys(name): a = ACTS[name]; v = victim_keys(a); k, more = killer_keys(a, v); return k, v, more


JOBS = {n + s: (f"Kimodo_{n}{s}", a["killer"] if s == "_k" else SAYS[a["victim"]], int((a["begin"] + .17 if s == "_k" else a["begin"] + 1.4) * FPS), 41 + i) for i, (n, a) in enumerate(ACTS.items()) for s in ("_k", "_v")}


def poses(job):
    """What Kimodo gets (it wants the way they face at the start to be -y and the hips over the origin)."""
    n, s = job.rsplit("_", 1); k = keys(n)[0 if s == "k" else 1]; yaw, o = framed(n, s, k); return [(round(t * FPS), m, np.array([yaw @ r for r in R]), yaw @ (hip - o)) for t, m, R, hip in k]


def framed(n, s, k):
    """Kimodo's own frame: turned so that they face -y as they begin (someone lying: the head at -y)."""
    return (Z(-SIDE[ACTS[n]["side"]]) if s == "k" else Z(-90.)), k[0][3] * [1, 1, 0]


def back_in(name, s, made, k):
    """Kimodo's motion in our frame again."""
    m = smooth(Man(made) if s == "k" else untwisted(Man(made)), 1.5); yaw, o = framed(name, s, k); m.R = np.array([[yaw.T @ b for b in f] for f in m.R]); m.P = m.P @ yaw + o; return m


def build(name, made_k=None, made_v=None):
    """(the killer's man, joints, turns), (the other one's), what else: both parts whole, on the clip's own man."""
    a = ACTS[name]; k, v, more = keys(name); K, V = back_in(name, "k", made_k or f"Kimodo_{name}_k", k), back_in(name, "v", made_v or f"Kimodo_{name}_v", v); end = a["begin"] + a["length"]; n = int(round(end * FPS)) + 1; closed = fists(); late = .28 if name == "slash2" else 0.      # a long blade stays up at the side until he has stepped back, or it sweeps across the one on the knees
    # The one on the ground.
    vP, vR = laid_down(V, int(round((more["hit"] + .15) * FPS)) + 1, v, PACE[a["victim"]])
    vP, vR = weight.settle(V, vP, vR, [(GRAB - .05, HELD[a["victim"]])])
    if a["victim"] == "knees": vP, vR = knees_down(V, vP, vR)
    # The killer: Kimodo's motion, then the recorded swing, one into the other over a tenth of a second.
    R, P = [], []; b = a["begin"]
    for f in range(n):
        t = f / FPS; u = float(ease(b - .05, b + .10, t))
        if u < 1: r, h = K.at(min(t, (len(K.P) - 1) / FPS))
        if u > 0:
            _, r1, h1 = more["swing"](t - b)
            r, h = (r1, h1) if u >= 1 else (np.array([halfway(p, q, u) for p, q in zip(r, r1)]), h * (1 - u) + h1 * u)
        R.append(r); P.append(K.fk(r, h))
    K.R, K.P = np.array(R), np.array(P); slid = planted(K); swing_P = K.P.copy()
    # Hands: the left one on the haft or on the collar, the right one closed.
    _, r0, h0 = more["swing"](0.); X = K.fk(r0, h0); rh, lh = K.i["RightHand"], K.i["LeftHand"]; Q = r0[rh] @ K.R0[rh].T; rel, turn = Q.T @ (X[lh] - X[rh]), Q.T @ r0[lh] @ K.R0[lh].T; held = HELD[a["victim"]]; off, gap = 0., {}
    e = int((b + .1) * FPS); R_, P_ = K.R[:e].copy(), K.P[:e].copy(); go = np.zeros((e, 3)); bend = np.zeros((e, 3)); wide = np.exp(-.5 * (np.arange(-12, 13) / 4.5) ** 2); wide /= wide.sum(); even = lambda x: np.array([np.convolve(np.pad(c, 12, "edge"), wide, "valid") for c in x.T]).T
    for turn_ in range(6):      # where the arm is too short for the collar the hips come nearer and the back leans to it, and the same is tried again
        need = np.zeros((e, 3))
        for f in range(e):
            t = f / FPS; r = R_[f].copy(); hip = P_[f, K.i["Hips"]] + go[f]; feet = {S: P_[f, K.i[S + "Foot"]] for S in ("Left", "Right")}; far = np.linalg.norm(bend[f])
            if far > 1e-4:
                for c in ("Spine", "Spine1", "Spine2"): K.turn(r, c, about(bend[f], np.degrees(far) / 3))
            for S in feet: K.limb(r, K.fk(r, hip), (S + "UpLeg", S + "Leg", S + "Foot"), feet[S])
            fist(K, r, "Right", closed); fist(K, r, "Left", closed); X = K.fk(r, hip); aside = float(ease(.30, .80, t)) * (1 - float(ease(b - 1.2 + late, b - .75 + late, t)))
            if aside > 0: to, w, pole = carried(K, r, hip); p, v = palms(K, X, "Right"), blade(K, X, 0.)[1]; grip(K, r, hip, {"Right": p * (1 - aside) + to * aside}, unit(v * (1 - aside) + w * aside), closed, dict(Right=pole, Left=unit(X[K.i["LeftForeArm"]] - (X[K.i["LeftArm"]] + X[lh]) / 2))); X = K.fk(r, hip)
            haft = max(1 - float(ease(.0, .45, t)), float(ease(b - 1.0 + late * 1.5, b - .35 + late * .8, t))); hold = float(ease(GRAB - .40, GRAB - .02, t)) * (1 - float(ease(held, held + .35, t)))
            if haft > 0:
                Q = r[rh] @ K.R0[rh].T; to = X[lh] * (1 - haft) + (X[rh] + Q @ rel) * haft; by = halfway(r[lh] @ K.R0[lh].T, Q @ turn, haft) @ (r[lh] @ K.R0[lh].T).T
                for c in K.kids[lh]: r[c] = by @ r[c]
                round_ = np.sin(np.pi * haft) * (t > 1.) * (late > 0); left = unit((X[K.i["LeftArm"]] - X[K.i["RightArm"]]) * [1, 1, 0]); front = np.cross(left, [0, 0, 1.]); own = unit(X[K.i["LeftForeArm"]] - (X[K.i["LeftArm"]] + X[lh]) / 2)      # back to the handle in front of the belly, not through it
                K.limb(r, X, ("LeftArm", "LeftForeArm", "LeftHand"), to + front * .17 * round_, pole=own * (1 - round_) + unit(left + front * .4 - [0, 0, .5]) * round_)
            if hold > 0:
                to = held_at(a, V, vP[min(f, len(vP) - 1)]); pm = palms(K, X, "Left"); K.limb(r, X, ("LeftArm", "LeftForeArm", "LeftHand"), X[lh] + (to - pm) * hold); need[f] = (to - palms(K, K.fk(r, hip), "Left")) * hold; gap[round(t, 1)] = round(np.linalg.norm(need[f]) * 120)
            K.R[f] = r; K.P[f] = K.fk(r, hip)
        if turn_ == 5: break
        off = np.linalg.norm(need, axis=1).max(); step = even(need * 1.1); go += step * [.45, .45, .25]
        for f in range(e): arm = K.P[f, K.i["LeftArm"]] - K.P[f, K.i["Spine"]]; bend[f] += np.cross(arm, step[f]) / (arm @ arm) * .6
    q = [r.copy() for r in K.R[:e]]; C = calm(K, K.P[:e], q); w = np.clip((e - 1 - np.arange(e)) / 6, 0, 1)
    for f in range(e): K.R[f] = np.array([halfway(x, y, w[f]) for x, y in zip(K.R[f], q[f])]) if w[f] < 1 else q[f]; K.P[f] = K.fk(K.R[f], K.P[f, K.i["Hips"]])
    # Nothing rigid (live.py): both hands go with the trunk but where they pull or land; the one on the knees breathes, trembles and sways.
    T = np.arange(n) / FPS; hit = more["hit"]; firm = np.array([max(float(ease(hit - .25, hit - .08, t)) * (1 - float(ease(hit + .10, hit + .35, t))), 1 - float(ease(0, .3, t))) for t in T]); hold = np.array([float(ease(GRAB - .40, GRAB - .02, t)) * (1 - float(ease(held, held + .35, t))) for t in T])
    K.P, K.R = live.loosen(K, K.P, K.R, ("Right",), [(hit, 1.2)], dict(Right=firm, Left=np.maximum(firm, hold))); tv = np.arange(len(vP)) / FPS
    vP, vR = live.loosen(V, vP, vR, ("Left", "Right"), [(GRAB + .15, .7)], {}, np.array([float(ease(0, .5, t)) for t in tv]), breath=(3.2, 0.), seed=2, plead=np.array([float(ease(1.7, 2.4, t)) * (1. if a["victim"] == "knees" else .7) for t in tv]))
    vP, vR = weight.settle(V, vP, vR, [(GRAB - .05, held)]); vP = np.array(calm(V, vP, vR, 1.6))
    if a["swing"] == "HammerSledgeSlam":      # on its way up the recorded hammer passes so close that the left forearm goes through the chest: both hands go round it
        for f in range(n):
            by = float(ease(b + .02, b + .17, f / FPS)) * (1 - float(ease(b + .32, b + .52, f / FPS)))
            if by > .01:
                X = K.P[f]; left, tall = unit(X[K.i["LeftArm"]] - X[K.i["RightArm"]]), unit(X[K.i["Neck"]] - X[K.i["Hips"]]); front = unit(np.cross(left, tall)); hip = X[K.i["Hips"]].copy()
                for S, out in (("Left", left), ("Right", -left)):      # the elbow outside, not through the ribs
                    X = K.fk(K.R[f], hip); own = unit(X[K.i[S + "ForeArm"]] - (X[K.i[S + "Arm"]] + X[K.i[S + "Hand"]]) / 2); K.limb(K.R[f], X, (S + "Arm", S + "ForeArm", S + "Hand"), X[K.i[S + "Hand"]] + front * .13 * by, pole=own * (1 - by) + unit(out + front * .5 - tall * .4) * by)
                K.P[f] = K.fk(K.R[f], hip)
    if late:      # on its way back to the handle the free hand goes round the belly
        ahead = np.zeros((n, 2)); T_ = np.arange(n) / FPS; on = np.array([float(ease(2.1, 2.35, t)) * (1 - float(ease(b - .15, b + .1, t))) for t in T_]); fronts = []
        for f in range(n):
            X = K.P[f]; left = unit((X[K.i["LeftArm"]] - X[K.i["RightArm"]]) * [1, 1, 0]); front = np.cross(left, [0, 0, 1.]); fronts.append((left, front if front @ (X[K.i["LeftToeBase"]] - X[K.i["LeftFoot"]]) > 0 else -front))
            for j, k in enumerate((lh, rh)): d = X[k] - X[K.i["Spine1"]]; ahead[f, j] = max(0., .23 - d @ fronts[-1][1]) * (1 - float(ease(.16, .30, abs(d @ left)))) * on[f]
        ahead = even(np.array([ahead[max(0, f - 3):f + 4].max(0) for f in range(n)]))
        for f in range(n):
            for j, S in enumerate(("Left", "Right")):
                if ahead[f, j] > .002: X = K.fk(K.R[f], K.P[f, K.i["Hips"]]); left, front = fronts[f]; u = min(1., ahead[f, j] / .08); own = unit(X[K.i[S + "ForeArm"]] - (X[K.i[S + "Arm"]] + X[K.i[S + "Hand"]]) / 2); K.limb(K.R[f], X, (S + "Arm", S + "ForeArm", S + "Hand"), X[K.i[S + "Hand"]] + front * ahead[f, j], pole=own * (1 - u) + unit((left if j == 0 else -left) - [0, 0, .5]) * u)
            K.P[f] = K.fk(K.R[f], K.P[f, K.i["Hips"]])
    if name == "slash2":      # the hammer is lifted past the right shoulder; the sword goes up in front of the face, in the line in which it comes down
        for f in range(n):
            by = float(ease(b + .04, b + .20, f / FPS)) * (1 - float(ease(b + .50, b + .72, f / FPS)))
            if by > .01:
                X = K.P[f]; left = unit((X[K.i["LeftArm"]] - X[K.i["RightArm"]]) * [1, 1, 0]); off_ = ((X[rh] + X[lh]) / 2 - (X[K.i["LeftArm"]] + X[K.i["RightArm"]]) / 2) @ left; hip = X[K.i["Hips"]].copy(); front = unit(np.cross(left, [0, 0, 1.])); w = blade(K, X, 0.)[1]; tilt = halfway(np.eye(3), between(unit(w), unit(w - left * (w @ left) * .8)), by); at = (X[rh] + X[lh]) / 2; goal = at - left * off_ * .8 * by + front * .05 * by; ends_ = {S: goal + tilt @ (X[K.i[S + "Hand"]] - at) for S in ("Left", "Right")}
                for S in ends_: K.limb(K.R[f], K.fk(K.R[f], hip), (S + "Arm", S + "ForeArm", S + "Hand"), ends_[S])
                for S in ends_:
                    for c in K.kids[K.i[S + "Hand"]]: K.R[f][c] = tilt @ K.R[f][c]
                K.P[f] = K.fk(K.R[f], hip)
    r = [x.copy() for x in K.R]; K.P = np.array(calm(K, K.P, r, 1.4)); K.R = np.array(r)      # the recorded swing flicks an elbow over
    for f in range(n):      # the recorded swings have open fingers, as from any video
        for S in ("Left", "Right"): fist(K, K.R[f], S, closed)
        K.P[f] = K.fk(K.R[f], K.P[f, K.i["Hips"]])
    # Fluid arms (supple.py): both hands and the weapon swing out together, but for the moment it lands and what the left one pulls.
    near = np.array([max(float(ease(hit - .16, hit - .03, t)) * (1 - float(ease(hit + .04, hit + .25, t))), 1 - float(ease(0, .25, t))) for t in T]); haft = np.array([max(1 - float(ease(.0, .45, t)), float(ease(b - 1.0 + late * 1.5, b - .35 + late * .8, t))) for t in T])
    K.P, K.R = supple.supple(K, K.P, K.R, dict(Right=near, Left=np.maximum(near, hold)), haft, supple.between_stances(T)); leans = {S: np.array([1 - float(ease(.07, .16, p[V.i[S + "Hand"]][2])) for p in vP]) for S in ("Left", "Right")}; vP, vR = supple.supple(V, vP, vR, leans, seed=4, much=.8)
    return (K, K.P, K.R), (V, vP, vR), more | dict(slid=slid * 120, hand=off * 120, gap=gap, act=a)


def laid_down(V, n, v, pace):
    """The one on the ground, on it and not in it; it begins exactly as the turn before ends."""
    from roll import grounded, laid
    Rs, P = [], []; m0, R0_, h0 = v[0][1:]
    for f in range(n):
        t = f / FPS; r, h = V.at(min(paced(pace, t), (len(V.P) - 1) / FPS)); u = float(ease(0., .4, t)); r = np.array([halfway(p, q, u) for p, q in zip(R0_, r)]) if u < 1 else r; Rs.append(r); P.append(h0 * (1 - u) + h * u)
    X, _ = grounded(V, Rs, P); X = laid(V, Rs, X); X = calm(V, X, Rs, 2.); return np.array(X), np.array(Rs)


def knees_down(V, P, Rs, low=.058):
    """Who kneels has the knees on the ground (Kimodo leaves them a hand above it): the shins sink about the ankles, the rest of the body comes down with them."""
    g = lambda X, n: X[V.i[n]]; P, Rs = np.array(P), np.array(Rs); SS = ("Left", "Right"); to = np.zeros((len(P), 2, 3)); on = np.zeros(len(P))
    for f, X in enumerate(P):
        on[f] = float(ease(.22, .34, g(X, "Hips")[2])) * (1 - float(ease(.16, .30, max(g(X, S + "Leg")[2] for S in SS))))
        for j, S in enumerate(SS): k, a = g(X, S + "Leg"), g(X, S + "Foot"); d = k - a; z = low - a[2]; flat = np.sqrt(max(1e-6, d @ d - z * z)); to[f, j] = a + unit(d * [1, 1, 0]) * flat + [0, 0, z] - k
    wide = np.exp(-.5 * (np.arange(-12, 13) / 5.) ** 2); wide /= wide.sum(); by = to * on[:, None, None]; by = np.stack([np.convolve(np.pad(c, 12, "edge"), wide, "valid") for c in by.reshape(len(P), 6).T], 1).reshape(len(P), 2, 3)
    for f, X in enumerate(P):
        hip = g(X, "Hips") + by[f].mean(0); feet = {S: g(X, S + "Foot").copy() for S in SS}; knees = {S: g(X, S + "Leg") + by[f, j] for j, S in enumerate(SS)}
        if np.abs(by[f]).max() < 1e-3: continue
        for S in SS: Y = V.fk(Rs[f], hip); V.limb(Rs[f], Y, (S + "UpLeg", S + "Leg", S + "Foot"), feet[S], pole=unit(knees[S] - (g(Y, S + "UpLeg") + feet[S]) / 2))
        P[f] = V.fk(Rs[f], hip)
    return P, Rs


if __name__ == "__main__":
    name = sys.argv[1]
    if "--keys" in sys.argv:
        sys.path.insert(0, "/tmp/e2")
        from strip2 import sheet
        k, v, more = keys(name); print(name, "lands at %.2f s, starts %s, %.0f cm over the spot" % (more["hit"], np.round(more["start"], 2), more["over"])); sheet(f"/tmp/e2/a_{name}.png", k, v, more, ACTS[name]); sys.exit()
    pick = lambda s: next((x.split("=")[1] for x in sys.argv if x.startswith(s + "=")), None); (K, P, R), (V, vP, vR), more = build(name, pick("k"), pick("v")); keep(K, P, R, "Exec_" + name); keep(V, vP, vR, "Exec_" + name + "Victim")
    print("%s: %.1f s, lands at %.2f; a standing foot moved at most %.0f cm, the hand on the collar %.0f cm" % (name, len(P) / FPS, more["hit"], more["slid"], more["hand"])); print("killer", hardest(K, P)); print("victim", hardest(V, vP))
