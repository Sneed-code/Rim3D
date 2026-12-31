"""Nothing rigid (sneed 2026-12-27: "executions better still rigid"). One rule for everybody in every execution, killer and killed, after the clip is put together:

    a blow comes from the hips     an arm that swings is carried by the trunk: the hips begin, the back follows, the arm comes last (LEAD, SHARE)
    weight                         the hips go with the swing, sink as it lands, and ride on whoever they kneel on
    a blow goes on                 what it hits and who strikes both give and swing back, the head after the chest
    nobody is ever quite still     breath, heavier the harder the work was, and the small sway of someone holding themselves up

Only what a motion lacks is added: a real recording whose trunk already carries its arms stays as it is (`lacks`). Feet stay where they stand, a knee on its spot, a
hand on what it holds or hits; everywhere else the hand rides along with the trunk, so it swings wider, but never lower than the clip had it (the weapon would sink into them). stiff() says in numbers how rigid a clip is."""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from man import *

SHARE, LEAD = dict(hips=.22, back=.42), dict(hips=.13, back=.06)      # how much of an arm's swing hips and back carry, how many seconds before the hand
SLOW, MOST = .45, 32.            # what is slower than this (s) is a pose and no swing; degrees the trunk adds at most
SHIFT = .16                      # the hips go this share of the way the hand goes
SINK, BOW, NOD, RING = .035, 7., 11., (2.1, .17)      # a blow: hips down (m), back and head forward (degrees), swings a second and fading (s)
WIND = dict(lift=26., turn=24.)      # an arm drawn back takes the trunk with it: so many degrees up and round, hips a third of it
STEADY = .6                      # the eyes stay on the work: the neck takes back so much of what the back turns
BACK = (("Spine", .30), ("Spine1", .35), ("Spine2", .35))


def even(x, s):
    """Evened out over s seconds (a Gaussian)."""
    w = max(1, int(3 * s * FPS)); k = np.exp(-.5 * (np.arange(-w, w + 1) / (s * FPS)) ** 2); k /= k.sum(); x = np.asarray(x, float); y = x.reshape(len(x), -1); return np.array([np.convolve(np.pad(c, w, "edge"), k, "valid") for c in y.T]).T.reshape(x.shape)


def sooner(x, s): t = np.arange(len(x)); return np.array([np.interp(t + s * FPS, t, c) for c in np.asarray(x).T]).T


def vec(q):
    """A turn as axis times radians."""
    w = np.arccos(np.clip((np.trace(q) - 1) / 2, -1, 1)); v = np.array([q[2, 1] - q[1, 2], q[0, 2] - q[2, 0], q[1, 0] - q[0, 1]]); return v * (.5 if w < 1e-4 else w / (2 * np.sin(w)))


def by(v): w = np.linalg.norm(v); return np.eye(3) if w < 1e-6 else about(v / w, np.degrees(w))
def capped(v, most): w = np.linalg.norm(v, axis=1)[:, None] + 1e-9; most = np.radians(most); return v / w * most * np.tanh(w / most)
def ring(T, blows, late=0., hz=RING[0], fade=RING[1]): u = T[:, None] - np.array([b[0] for b in blows])[None] - late; return ((u > 0) * np.sin(2 * np.pi * hz * u) * np.exp(-u / fade) * 1.7) @ np.array([b[1] for b in blows]) if len(blows) else np.zeros(len(T))


def swing(m, P, S): h = P[:, m.i[S + "Hand"]]; return h - even(h, SLOW), h - P[:, m.i["Spine"]]


def lacks(m, R, want):
    """How much of the swing the trunk doesn't carry by itself (0 to 1), moment by moment."""
    k = m.i["Spine2"]; C = R[:, k] @ m.R0[k].T; mean = even(C, SLOW); have = np.array([vec(c @ ortho(q).T) for c, q in zip(C, mean)]); top, low = even((have * want).sum(1), .5), even((want * want).sum(1), .5) + 1e-4; return np.clip(1 - top / low, 0, 1)


def loosen(m, P, R, strikes=("Right",), blows=(), locks={}, on=None, knee=None, ride=None, stand=None, wind=None, plead=None, breath=(1., 2.5), seed=1, again=1):
    """The rule. strikes: the hands that swing; blows: (second, how hard); locks: hand -> how firmly it stays where the clip has it, moment by moment; on: how much of the rule counts;
    knee: (side, weight) kneeling on something; wind: how far the striking arm is drawn back (0 to 1), where the clip has only the arm do it; plead: how much they beg: rock, sob, shake the head; ride: how what they kneel or stand on moves (m); stand: (side, weight) a foot on it."""
    P, R = np.array(P, float), np.array(R, float); n = len(P); T = np.arange(n) / FPS; on = np.ones(n) if on is None else np.asarray(on); blows = list(blows); rng = np.random.default_rng(seed); ride = np.zeros((n, 3)) if ride is None else ride
    hips, back, go = np.zeros((n, 3)), np.zeros((n, 3)), ride.copy()
    for S in strikes:
        s, r = swing(m, P, S); s = even(s, .05); want = np.cross(r, s) / ((r * r).sum(1)[:, None] + .02) / len(strikes); gap = lacks(m, R, want * (SHARE["hips"] + SHARE["back"]))[:, None]
        hips += sooner(want * gap, LEAD["hips"]) * SHARE["hips"]; back += sooner(want * gap, LEAD["back"]) * SHARE["back"]; go += sooner(s * gap, LEAD["hips"]) * SHIFT / len(strikes) * [1, 1, .6]
    hips, back = capped(hips, MOST * .45), capped(back, MOST)
    # Breath and sway: never the same twice, heavier after work.
    work = even(sum((np.exp(-np.clip(T - b, 0, None) / 4.) * (T > b) * w for b, w in blows), np.zeros(n)), .3); rate = .32 + .22 * np.clip(work / 2, 0, 1); phase = np.cumsum(rate) / FPS * 2 * np.pi; air = np.sin(phase) * (breath[0] + breath[1] * np.clip(work / 2, 0, 1))
    wave = lambda a: sum(a / (i + 1) * np.sin(2 * np.pi * f * T + rng.uniform(0, 6.3)) for i, f in enumerate((.23, .41, .73))); sway = np.array([wave(1.) for _ in range(6)]).T
    go += sway[:, :3] * [.010, .010, .004]; hips += np.radians(sway[:, 3:] * 1.2)
    go[:, 2] -= SINK * ring(T, blows); jolt, nod = BOW * ring(T, blows, .02), NOD * ring(T, blows, .07); lag = even(sooner(back, -.07), .05); out, gone, far = [], [], np.zeros(n)
    drawn = [even(sooner(wind[:, None], l), .035)[:, 0] if wind is not None else np.zeros(n) for l in (LEAD['hips'], LEAD['back'])]; way = -1. if strikes[0] == 'Right' else 1.
    plead = np.zeros(n) if plead is None else plead; rock = plead * (5. * np.sin(2 * np.pi * .52 * T) + 2.5 * np.sin(2 * np.pi * .87 * T + 1)); sob = plead * 2.2 * np.clip(np.sin(2 * np.pi * 1.7 * T), 0, 1) ** 2 * (.6 + .4 * np.sin(1.9 * T)); shake = plead * 11. * np.sin(2 * np.pi * .9 * T + .5 * np.sin(1.3 * T)); turn_ = plead * 5. * np.sin(2 * np.pi * .37 * T + 2)
    feet = {S: P[:, m.i[S + "Foot"]] + (ride * stand[1][:, None] if stand and stand[0] == S else 0.) for S in ("Left", "Right")}
    for f in range(n):
        r = R[f].copy(); X = P[f]; w = on[f]; side = unit(X[m.i["LeftArm"]] - X[m.i["RightArm"]]); up = unit(X[m.i["Neck"]] - X[m.i["Hips"]]); fore = np.cross(side, up); side = unit(np.cross(up, fore)) * np.sign(1.)
        hip = X[m.i["Hips"]] + go[f] * w; m.turn(r, "Hips", about(up, WIND["turn"] * .33 * way * drawn[0][f] * w) @ about(side, -WIND["lift"] * .33 * drawn[0][f] * w) @ by(hips[f] * w))
        for b, u in BACK: m.turn(r, b, about(up, WIND["turn"] * .67 * way * drawn[1][f] * u * w) @ about(side, -WIND["lift"] * .67 * drawn[1][f] * u * w) @ by(back[f] * u * w) @ about(side, (jolt[f] - air[f] * .8 + rock[f] - sob[f]) * u * w) @ about(up, turn_[f] * u * w))
        m.turn(r, "Neck", about(up, -WIND["turn"] * .5 * way * drawn[1][f] * w) @ about(side, WIND["lift"] * .35 * drawn[1][f] * w) @ by(-lag[f] * STEADY * w * .5) @ about(side, (nod[f] * .5 + air[f] * .3) * w)); m.turn(r, "Head", about(up, shake[f] * w) @ about(side, sob[f] * 1.5 * w) @ by(-lag[f] * STEADY * w * .5) @ about(side, nod[f] * .5 * w))
        for _ in range(3):      # hips no further from a foot than the leg is long, and as far from the knee they rest on as the thigh is
            Y = m.fk(r, hip)
            if knee is not None and knee[1][f] > .01: S = knee[0]; at = X[m.i[S + "Leg"]] + ride[f]; v = Y[m.i[S + "UpLeg"]] - at; hip = hip + v * (np.linalg.norm(m.H0[m.i[S + "Leg"]] - m.H0[m.i[S + "UpLeg"]]) / np.linalg.norm(v) - 1) * knee[1][f]; Y = m.fk(r, hip)
            for S in feet:
                k = [m.i[S + b] for b in ("UpLeg", "Leg", "Foot")]; long = max((np.linalg.norm(m.H0[k[1]] - m.H0[k[0]]) + np.linalg.norm(m.H0[k[2]] - m.H0[k[1]])) * .985, np.linalg.norm(X[k[2]] - X[k[0]])); v = Y[k[0]] - feet[S][f]; d = np.linalg.norm(v)
                if d > long: hip = hip + v * (long / d - 1); Y = m.fk(r, hip)
        for S in feet:
            Y = m.fk(r, hip); kneels = knee is not None and knee[0] == S; w_ = knee[1][f] if kneels else 0.; own = X[m.i[S + "Leg"]] + ride[f] * w_ - (Y[m.i[S + "UpLeg"]] + X[m.i[S + "Foot"]]) / 2; m.limb(r, Y, (S + "UpLeg", S + "Leg", S + "Foot"), feet[S][f] + ride[f] * w_, pole=unit(own))
        for S in ("Left", "Right"):
            Y = m.fk(r, hip); a, b, c = (m.i[S + k] for k in ("Arm", "ForeArm", "Hand")); lock = float(np.clip(locks[S][f], 0, 1)) if S in locks else 0.; to = X[c] * lock + Y[c] * (1 - lock); to[2] = max(to[2], X[c][2] * w + to[2] * (1 - w)); own = Y[b] - (Y[a] + Y[c]) / 2
            if lock > .5: long = np.linalg.norm(m.H0[b] - m.H0[a]) + np.linalg.norm(m.H0[c] - m.H0[b]); far[f] = max(far[f], np.linalg.norm(to - Y[a]) / long - max(1.02, np.linalg.norm(X[c] - X[a]) / long + .02))
            if lock > .001 or to[2] > Y[c][2] + .001: m.limb(r, Y, (S + "Arm", S + "ForeArm", S + "Hand"), to, pole=unit(own)); q = halfway(r[c], R[f][c], lock) @ r[c].T; [r.__setitem__(k, q @ r[k]) for k in m.kids[c]]
        out.append(m.fk(r, hip)); gone.append(r)
    if wind is not None and again and far.max() > .01:      # a hand that holds on lets the trunk rear up only as far as its arm is long
        far = even(np.array([far[max(0, f - 5):f + 6].max() for f in range(n)]), .1); return loosen(m, P, R, strikes, blows, locks, on, knee, ride, stand, wind * np.clip(1 - 4. * far, .75, 1), plead, breath, seed, again - 1)
    return np.array(out), np.array(gone)


HEAVES = ((.35, .8, 1.), (1.25, 1.0, -.8), (2.35, .7, .9), (3.05, 1.1, -1.), (4.2, .9, .8), (5.2, 1.1, -.9), (6.3, .9, .8))      # when someone held down tries again, how long, which way they twist


def heave(t):
    """(how hard someone held down strains, which way they twist) at a moment: up fast, sinking back slowly, never twice alike."""
    e = [(np.sin(np.pi * np.clip((t - a) / d, 0, 1) ** .65) ** 1.5, s) for a, d, s in HEAVES]; return sum(x for x, _ in e), sum(x * s for x, s in e)


def straining(m, R, hip, t, blows=(), strength=1., hurt=.13, pinned=1.):
    """Someone on the ground at a moment, alive: they heave up under what holds them, hips one way and chest the other, the legs kick in turn, they breathe; a blow runs
    from the head down the back into hips and legs, each a little later. They weaken with every blow. The body's own axis is found from the pose, so it does for face up and face down."""
    T = np.array([t]); left = strength * float(np.prod([1 - hurt * float(ease(b, b + .5, t)) for b, _ in blows])) if len(blows) else strength; e, tw = heave(t); e, tw = e * left, tw * left; hit = lambda late: float(ring(T, blows, late)[0])
    X = m.fk(R, hip); g = lambda b: X[m.i[b]]; long = unit(g("Neck") - g("Hips")); side = unit(g("LeftArm") - g("RightArm")); down = np.cross(side, long)[2] < 0      # face down: the front of the chest looks at the ground
    arch = np.cross(long, [0, 0, 1.]); arch = unit(arch)      # turning about it lifts the head end
    m.turn(R, "Hips", about(long, 11. * tw) @ about(arch, -3. * e - 3. * hit(.10)))
    air = np.sin(2 * np.pi * .75 * t) * 1.4
    for b, u in BACK: m.turn(R, b, about(long, -17. * tw * u) @ about(arch, (7. * e * pinned + air - 6. * hit(.04)) * u))
    m.turn(R, "Neck", about(long, -8. * tw) @ about(arch, 7. * e - 8. * hit(0.))); m.turn(R, "Head", about([0, 0, 1.], 9. * tw) @ about(arch, 4. * e - 6. * hit(.02)))
    for S, sign, late in (("Left", 1., .0), ("Right", -1., .28)):      # the legs kick in turn, from the knee, the thigh with them
        k = max(0., np.sin(2 * np.pi * .95 * (t - late) + (0 if sign > 0 else np.pi))) ** 1.4 * (.25 * left + .75 * e) + .35 * abs(hit(.13)); X = m.fk(R, hip); u, l = unit(X[m.i[S + "Leg"]] - X[m.i[S + "UpLeg"]]), unit(X[m.i[S + "Foot"]] - X[m.i[S + "Leg"]])
        axis = np.cross(l, [0, 0, 1.]); axis = unit(axis) if np.linalg.norm(axis) > .05 else side; m.turn(R, S + "Leg", about(axis, 38. * k)); m.turn(R, S + "UpLeg", about(np.cross(u, [0, 0, 1.]) + 1e-6, 5. * k))
    return hip + np.array([.012 * tw, .02 * tw, .022 * e + .012 * hit(.10)])


def stiff(m, P, R):
    """(typical and top speed of the hips m/s, of their turning, of the waist, of the head on the chest degrees/s, how much of the time the trunk stands dead still %)"""
    D = lambda b: R[:, m.i[b]] @ m.R0[m.i[b]].T; rel = lambda a, b: np.einsum("fji,fjk->fik", D(a), D(b)); rate = lambda q: np.degrees(np.arccos(np.clip((np.einsum("fji,fji->f", q[1:], q[:-1]) - 1) / 2, -1, 1))) * FPS
    v = np.linalg.norm(np.diff(P[:, m.i["Hips"]], axis=0), axis=1) * FPS; q = lambda x: tuple(np.percentile(x, (50, 95))); c = rate(D("Spine2")); return q(v), q(rate(D("Hips"))), q(rate(rel("Hips", "Spine2"))), q(rate(rel("Spine2", "Head"))), 100 * np.mean((v < .06) & (c < 12))


if __name__ == "__main__":
    for x in sys.argv[1:]: m = Man(x); s = stiff(m, m.P, m.R); print("%-28s hips %.2f %.2f m/s, turning %3.0f %3.0f | waist %3.0f %3.0f | head %3.0f %3.0f deg/s | dead still %2.0f%%" % (x, *s[0], *s[1], *s[2], *s[3], s[4]))
