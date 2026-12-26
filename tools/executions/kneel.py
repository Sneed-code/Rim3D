"""The long executions with one hand on the weapon or none, staged as in the first film (sneed 2026-12-25), each for a kind of weapon:

    slash1   one-handed blade: a knee on the back, the head pulled up by the hair, the blade to and fro at the throat; the head is held up and tossed
    blunt1   club or mace: a knee on the back, a hand on the neck, one blow after the other on the side of the head
    axe1     one-handed axe: a foot on the back, three chops
    fists    bare hands: thrown over onto the back, a knee on the belly, a hand at the collar, punches

As in acts.py Kimodo makes the whole body's motion out of poses of recordings (axe1's chops are the recording itself); built() then puts the knee, the feet and
the hands exactly where they hold or hit something.

    python3 tools/executions/kneel.py NAME --keys | NAME [k=Try_..]     as acts.py

Metres of the clip's own man, the one on the ground as in acts.py: hips at the origin, the head at +x, his left at +y."""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from man import *
from drive import grip, palms
from spear import fist, fists
from acts import Z, about, at_key, behind, blade, lying, man, pose, rolled

KNEE, FOOT = np.array([.17, .03, .27]), np.array([.30, -.42, .05])      # the left knee on the back; where the right foot stands beside it
START = np.array([-.12, -.52, 0.])                                      # where they stand as it begins: behind, beside the hips
WAIT = "ProSwordAndShieldSwordAndShieldIdle"
ACTS = dict(
    slash1=dict(length=7.4, hit=4.75, die=4.75, reach=.40, grab=1.35, held=6.65, victim="front",
                says="A person kneels down with one knee on someone lying on the ground, pulls the head up by the hair with the left hand, saws with a knife in the right hand, stands up holding something in the left hand, looks at it and tosses it aside."),
    blunt1=dict(length=6.6, hit=4.75, die=4.75, reach=.50, grab=1.2, held=5.05, victim="front", blows=(1.85, 2.55, 3.15, 3.75, 4.75),
                says="A person kneels down with one knee on something, holds it down with the left hand and beats it again and again with a club in the right hand, then stands up."),
    fists=dict(length=8.0, hit=6.15, die=6.15, reach=.0, grab=.85, held=6.5, victim="back", blows=(3.05, 3.7, 4.25, 4.95, 6.15),
               says="A person kneels down with one knee on someone lying on their back, holds them by the collar with the left hand and punches down again and again with the right fist, then stands up."),
    axe1=dict(length=6.5, hit=4.46, die=4.46, reach=.50, grab=9., held=9., victim="front", blows=(1.80, 3.13, 4.46)))


def mirrored(m, R, hip):
    S = np.diag([-1., 1, 1]); out = R.copy(); swap = lambda n: n.replace("Left", "@").replace("Right", "Left").replace("@", "Right")
    for k, n in enumerate(m.names): j = m.i[swap(n)]; out[k] = S @ (R[j] @ m.R0[j].T) @ S @ m.R0[k]
    return m, out, hip * [-1, 1, 1]


def saw(t):
    """How far along the blade (m from the hand) the throat is: to and fro, each stroke a little longer than the last."""
    q = np.clip((t - 2.45) / 2.3, 0, 1); return .40 + .17 * np.sin(2 * np.pi * (4.5 * q ** 1.08)) * min(1., (t - 2.45) / .25 if t > 2.45 else 0.) * (1 if t < 4.75 else 0)


def lift(t): return float(ease(1.45, 2.15, t))                 # the head pulled up


def struck(a, t):
    """What each blow still moves: 1 as it lands, gone in a third of a second."""
    return sum(float(np.exp(-(t - b) / .13)) * min(1., (t - b) / .035) for b in a.get("blows", ()) if t > b)


def victim(name, t):
    """The one on the ground: the struggle of the long spear's victim, and what this one does to them."""
    a = ACTS[name]
    if a["victim"] == "back": m, R, hip = supine(a, t)
    else:
        if name == "slash1": u = min(t * .55, 2.0) + .12 * np.sin(t * 2.1)
        else: u = min(t * .5, 1.8) + .15 * np.sin(t * 2.3)
        m, R, hip = lying(max(0., u)); X = m.fk(R, hip); hands = {S: X[m.i[S + "Hand"]].copy() for S in ("Left", "Right")}
        up = lift(t) if name == "slash1" else 0.; hurt = struck(a, t); back = np.array([0, -1., 0])
        if up > 0:
            for b, d in (("Spine", 7), ("Spine1", 9), ("Spine2", 11), ("Neck", 22), ("Head", 24)): m.turn(R, b, about(back, d * up))
        if hurt > .01: m.turn(R, "Neck", about((0, 0, 1), 9 * hurt) @ about((1, 0, 0), 16 * hurt)); m.turn(R, "Spine2", about(back, -3 * hurt))
        X = m.fk(R, hip)
        for S, y in (("Left", 1), ("Right", -1)):      # the hands stay down, push, and one of them claws at the arm that holds the hair
            to = hands[S] + np.array([.10, .02 * y, 0]) * up + [.02 * np.sin(5.1 * t + y), .015 * np.sin(4.3 * t), 0]; m.limb(R, X, (S + "Arm", S + "ForeArm", S + "Hand"), to, pole=np.array([-.5, .8 * y, .35])); X = m.fk(R, hip)
    return m, R, hip


def supine(a, t):
    """Heaved over, then on the back, both hands at the fist that holds them, the head thrown by each punch."""
    if t < a["grab"] - .1: return lying(min(t * .3, .25))
    m, R, hip = rolled(max(0., (t - a["grab"])) * 1.6); X = m.fk(R, hip); on = float(ease(1.9, 2.5, t)); hurt = struck(a, t); weak = float(ease(3.5, 6.1, t))
    if hurt > .01: m.turn(R, "Neck", about((0, 0, 1), -14 * hurt) @ about((1, 0, 0), -10 * hurt))
    X = m.fk(R, hip)
    if on > 0:
        at = X[m.i["Spine2"]] + np.array([.10, 0, .20])
        for S, y in (("Left", -1), ("Right", 1)):
            h = X[m.i[S + "Hand"]]; to = at + [-.05, .07 * y, .04] + np.array([.02 * np.sin(6 * t + y), .02 * np.sin(5 * t), .02 * np.sin(7 * t)]); low = X[m.i[S + "Arm"]] + np.array([-.16, .28 * y, -.08])
            to = h * (1 - on) + (to * (1 - weak) + low * weak) * on; m.limb(R, X, (S + "Arm", S + "ForeArm", S + "Hand"), to, pole=np.array([-.5, .8 * y, .2])); X = m.fk(R, hip)
    return m, R, hip


def marks(name, t):
    """Where the hands of the killer belong: what the left one holds, where the weapon meets them and which way it points."""
    a = ACTS[name]; m, R, hip = victim(name, t); X = m.fk(R, hip); g = lambda k: X[m.i[k]]; h = m.i["Head"]; H = R[h] @ m.R0[h].T; top, face = H @ [0, 0, 1.], H @ [0, -1., 0]
    if name == "slash1": return g("Head") + top * .11 - face * .075, g("Neck") * .45 + g("Head") * .55 + face * .065, unit(np.array([.10, 1., .10]))
    if name == "blunt1": return g("Neck") * .5 + g("Spine2") * .5 + [0, .02, .09], g("Head") + top * .06 + [0, -.02, .085], unit(np.array([.42, .86, -.12]))
    if name == "fists": return g("Spine2") * .55 + g("Neck") * .45 + [0, 0, .10], g("Head") + top * .05 + face * .09, None
    return None, g("Neck") * .6 + g("Head") * .4 + [0, 0, .07], None


def kneeling(t, knee=KNEE, foot=FOOT, lean=20., turn=0., yaw=90., mirror=False, hips=(0, 0, 0)):
    """One knee on them, the other foot on the ground beside; the back leans and turns as the hands need."""
    m = man("LiftWounded"); R, hip = m.at(t)
    if mirror: m, R, hip = mirrored(m, R, hip)
    q = Z(yaw); R = np.array([q @ r for r in R]); hip = q @ hip; A, B = ("Right", "Left") if mirror else ("Left", "Right"); X = m.fk(R, hip); hip = hip + knee - X[m.i[A + "Leg"]] + np.array(hips); X = m.fk(R, hip)
    ahead = q @ np.array([0, -1., 0]); shin = np.linalg.norm(m.H0[m.i[A + "Foot"]] - m.H0[m.i[A + "Leg"]]); down = knee - X[m.i[A + "UpLeg"]]; m.limb(R, X, (A + "UpLeg", A + "Leg", A + "Foot"), knee - ahead * shin * .985 + [0, 0, -.03], keep=False, pole=ahead); X = m.fk(R, hip)
    m.limb(R, X, (B + "UpLeg", B + "Leg", B + "Foot"), np.array(foot), pole=ahead + [0, 0, .3]); side = np.cross([0, 0, 1.], ahead)
    for b, w in (("Spine", .4), ("Spine1", .35), ("Spine2", .25)): m.turn(R, b, about(side, lean * w) @ Z(turn * w))
    m.turn(R, "Neck", about(side, -lean * .3)); return m, R, hip


def with_hands(p, left=None, right=None, way=None, poles=None):
    m, R, hip = p; closed = fists(); poles = poles or dict(Right=np.array([-.5, -.8, .1]), Left=np.array([-.3, .9, .1]))
    if right is not None: grip(m, R, hip, {"Right": np.array(right)}, unit(np.array(way)), closed, poles)
    if left is not None: X = m.fk(R, hip); grip(m, R, hip, {"Left": np.array(left)}, unit(np.array([.1, -1., .1])), closed, poles)
    return m, R, hip


def standing(t=0., at=START, yaw=90., clip=WAIT): return pose(clip, t, yaw, at[:2])


def swung_at(name, b, up):
    """The striking hand of a blow: drawn back (up=1) or landing (0)."""
    hold, to, way = marks(name, b)
    if way is None: hand = to; return hold, hand + np.array([-.34, -.30, .52]) * up, np.array([.3, .5, .8])
    hand = to - way * ACTS[name]["reach"] / 1.2; back = unit(np.array([-.45, -.25, .85])); return hold, hand + np.array([-.24, -.10, .62]) * up, unit(way * (1 - up) + back * up)


def killer_keys(name):
    a = ACTS[name]; out = []; K = lambda t, p: out.append((t, *p)); low = np.array([-.05, -.62, .55]); easy = unit(np.array([.5, -.45, -.2]))
    if name == "slash1":
        K(0., standing()); hold, to, way = marks(name, 1.35); K(1.35, with_hands(kneeling(.3, lean=34.), hold, [.25, -.62, .42], [.9, .1, .35])); hold, to, way = marks(name, 1.85); K(1.85, with_hands(kneeling(.3, lean=28.), hold, [.45, -.60, .38], [.7, .7, .15]))
        for t in (2.3, 2.85, 3.4, 3.95, 4.5, 4.7): hold, to, way = marks(name, t); K(t, with_hands(kneeling(.3, lean=30. + 2 * np.sin(3 * t), turn=(saw(t) - .4) * -40), hold, to - way * saw(t) / 1.2, way))
        up = lambda s: standing(s, np.array([.12, -.02, 0])); legs = lambda p, wide=.31: planted_at(p, dict(Left=np.array([.10, wide, .06]), Right=np.array([.22, -.40, .06])))
        K(5.65, with_hands(legs(up(.2)), [.52, .10, .98], [.12, -.52, .52], [.55, -.3, -.5])); K(6.15, with_hands(legs(up(.4)), [.50, .12, 1.0], [.10, -.52, .50], [.55, -.3, -.5]))
        K(6.45, with_hands(turned(legs(up(.4)), -16.), [.30, -.02, .72], [.05, -.52, .50], [.5, -.35, -.5])); K(6.72, with_hands(turned(legs(up(.4)), 14.), [.38, .58, .82], [.12, -.50, .50], [.55, -.3, -.5])); K(7.4, legs(up(.6)))
        return out
    if name == "blunt1":
        K(0., standing())
        for i, b in enumerate(a["blows"]):
            big = 1. if i < 4 else 1.25; hold, h, w = swung_at(name, b, big); K(round(b - (.34 if i < 4 else .48), 2), with_hands(kneeling(.3, lean=16. - 6 * (big - 1), turn=-16. * big), hold, h, w)); hold, h, w = swung_at(name, b, 0.); K(b, with_hands(kneeling(.3, lean=34., turn=12.), hold, h, w))
        K(1.2, with_hands(kneeling(.3, lean=30.), marks(name, 1.2)[0], [.2, -.62, .55], [.6, -.1, .7])); out.sort(key=lambda k: k[0]); K(6.6, planted_at(standing(.5, np.array([.05, -.50, 0])), {})); return out
    if name == "fists":
        s = np.array([.42, .50, 0]); K(0., standing(0., s, 0., "BoxingGuard")); g = held_first(a); K(.85, with_hands(pose("HarvestPick", 1.5, 0., (g - np.array([.17, -.50, 0]))[:2]), g, None, None, dict(Left=np.array([.8, .2, -.4]), Right=np.array([-.8, .3, -.2]))))
        knee, foot = np.array([.16, -.18, .32]), np.array([.40, .22, .05]); kn = lambda lean, turn: kneeling(.3, knee, foot, lean, turn, 35., True); P = dict(Right=np.array([-.8, -.5, .1]), Left=np.array([.2, .9, .1]))
        for i, b in enumerate(a["blows"]): big = 1. if i < 4 else 1.2; hold, h, w = swung_at(name, b, big); K(round(b - (.30 if i < 4 else .5), 2), with_hands(kn(14., -22. * big), hold, h, w, P)); hold, h, w = swung_at(name, b, 0.); K(b, with_hands(kn(34., 14.), hold, h, w, P))
        K(8.0, standing(.4, np.array([.30, .42, 0]), 20., "BoxingGuard")); return out


def held_first(a): m, R, hip = victim("fists", a["grab"]); X = m.fk(R, hip); return X[m.i["LeftArm"]] + [0, 0, .05]


def planted_at(p, feet):
    m, R, hip = p; X = m.fk(R, hip)
    for S, to in feet.items(): m.limb(R, X, (S + "UpLeg", S + "Leg", S + "Foot"), to, pole=np.array([1., .15 if S == "Left" else -.15, .1])); X = m.fk(R, hip)
    return m, R, hip


def turned(p, deg):
    m, R, hip = p
    for b in ("Spine", "Spine1", "Spine2"): m.turn(R, b, Z(deg / 3))
    return m, R, hip


FACES = dict(slash1=90., blunt1=90., fists=0.)      # which way they look as it begins
JOBS = {n + "_k": (f"Kimodo_{n}_k", ACTS[n]["says"], int(ACTS[n]["length"] * FPS) + 1, 61 + i) for i, n in enumerate(FACES)}


def poses(job):
    """What Kimodo gets: it wants them to face -y at the start with the hips over the origin."""
    n = job[:-2]; k = killer_keys(n); yaw = Z(-FACES[n]); o = k[0][3] * [1, 1, 0]; return [(round(t * FPS), m, np.array([yaw @ r for r in R]), yaw @ (hip - o)) for t, m, R, hip in k]


def back_in(name, made):
    m = smooth(Man(made), 1.2); yaw = Z(-FACES[name]); o = killer_keys(name)[0][3] * [1, 1, 0]; m.R = np.array([[yaw.T @ b for b in f] for f in m.R]); m.P = m.P @ yaw + o; return m


# The one-handed axe's chop, as recorded; between the chops it is lifted the way it came, slower.
CHOP, STAND = "ProMeleeAxeStandingMeleeAttackDownward", np.array([.02, .02, .23])       # where the left foot stands on them
PLAYED = [(0., 0.), (.80, 0.), (1.28, .40), (1.80, .90), (1.92, .905), (2.05, .905), (2.66, .46), (3.13, .90), (3.25, .905), (3.38, .905), (3.97, .42), (4.46, .90), (4.60, .91), (4.85, .95), (5.75, 1.75), (6.5, 2.3)]
SHIFT = np.array([-.24, -.20, 0.])


def played(t):
    """What moment of the chop plays: straight on as it falls, softly in and out as it is lifted."""
    i = int(np.clip(np.searchsorted([p[0] for p in PLAYED], t, "right") - 1, 0, len(PLAYED) - 2)); (a, x), (b, y) = PLAYED[i:i + 2]; return x + (y - x) * ((lambda u: u * u * (3 - 2 * u))((t - a) / (b - a)) if y < x else np.clip((t - a) / (b - a), 0, 1))


def chops():
    m = man(CHOP); T = np.arange(int(ACTS["axe1"]["length"] * FPS) + 1) / FPS; g = np.exp(-.5 * (np.arange(-5, 6) / 1.3) ** 2); q = np.convolve(np.pad(np.array([played(t) for t in T]), 5, "edge"), g / g.sum(), "valid"); P, Rs = [], []; Q = Z(90.)
    for t, u in zip(T, q):
        R, hip = m.at(u); R = np.array([Q @ r for r in R]); hip = Q @ hip + SHIFT; X = m.fk(R, hip); feet = {S: X[m.i[S + "Foot"]].copy() for S in ("Left", "Right")}; on = float(ease(.15, .80, t)) * (1 - float(ease(5.1, 5.9, t))); down = max(float(ease(b - .30, b, t)) * (1 - float(ease(b + .16, b + .60, t))) for b in ACTS["axe1"]["blows"])
        feet["Left"] += [-.05, -.22, 0]; hip = hip + np.array([.05 * on - .03 * (1 - on), .02 * on - .09 * (1 - on), .03 * on - .03 * down]); side = np.array([0, 1., 0])
        for b, w in (("Spine", .4), ("Spine1", .35), ("Spine2", .25)): m.turn(R, b, about(side, (6 * on + 30 * down) * w))
        m.turn(R, "Neck", about(side, -8 * down)); X = m.fk(R, hip); arc = np.array([0, 0, .10]) * (np.sin(np.pi * on) if 0 < on < 1 else 0)
        for S, to in (("Left", feet["Left"] * (1 - on) + STAND * on + arc), ("Right", feet["Right"])): m.limb(R, X, (S + "UpLeg", S + "Leg", S + "Foot"), to, pole=np.array([1., .1 + .75 * on if S == "Left" else -.25, .1])); X = m.fk(R, hip)
        closed = fists(); fist(m, R, "Right", closed); P.append(m.fk(R, hip)); Rs.append(R)
    return m, np.array(P), Rs


def striking(name, t):
    """(where the striking hand is, which way the weapon points, how much of this counts) at a moment: up slowly, down fast, a moment on what it hit."""
    a = ACTS[name]
    if name == "slash1": hold, to, way = marks(name, t); return to - way * saw(t) / 1.2, way, float(ease(1.95, 2.35, t)) * (1 - float(ease(4.75, 5.05, t)))
    B = a["blows"]; i = int(np.searchsorted(B, t - .10)); w = float(ease(B[0] - .75, B[0] - .35, t)) * (1 - float(ease(B[-1] + .12, B[-1] + .5, t))); b = B[min(i, len(B) - 1)]; big = 1.22 if i >= len(B) - 1 else 1.; fall = (.30 if i < len(B) - 1 else .36)
    if t >= b: u = 0.
    elif t > b - fall: u = 1 - ((t - b + fall) / fall) ** 2.2
    else: u = float(ease(B[i - 1] + .10 if i else b - 1.1, b - fall, t))
    h1, w1 = swung_at(name, min(t, b) if i < len(B) else b, 0.)[1:]; h2, w2 = swung_at(name, b, big)[1:]; bow = np.array([-.05, -.10, .0]) * np.sin(np.pi * u); return h1 * (1 - u) + h2 * u + bow, unit(w1 * (1 - u) + w2 * u + 1e-6), w


def build(name, made=None):
    """((the killer's man, joints, turns), (the other one's))."""
    a = ACTS[name]; n = int(a["length"] * FPS) + 1; closed = fists(); nv = int(round((a["die"] + .2) * FPS)) + 1; V = [victim(name, f / FPS) for f in range(nv)]; vm = V[0][0]; vR = [v[1] for v in V]; vP = np.array([vm.fk(v[1], v[2]) for v in V]); vP = np.array(calm(vm, vP, vR, 1.6))
    if name == "axe1": m, P, R = chops(); P = np.array(calm(m, P, R, 1.6)); return (m, P, np.array(R)), (vm, vP, np.array(vR)), 0.
    m = back_in(name, made or f"Kimodo_{name}_k"); slid = planted(m); R0_, H = m.R.copy(), m.P[:, m.i["Hips"]].copy(); n = min(n, len(R0_)); bend = np.zeros((n, 3)); g = np.exp(-.5 * (np.arange(-12, 13) / 4.) ** 2); g /= g.sum(); even = lambda x: np.array([np.convolve(np.pad(c, 12, "edge"), g, "valid") for c in x.T]).T; mirror = name == "fists"; A, B = ("Right", "Left") if mirror else ("Left", "Right"); T = np.arange(n) / FPS
    down = (2.35, 2.75) if mirror else (1.0, 1.4); up = a["hit"] + .15, a["hit"] + .6; kneels = np.array([float(ease(*down, t)) * (1 - float(ease(*up, t))) for t in T]); knee = np.array([.16, -.18, .32]) if mirror else KNEE
    foot = np.array([m.P[f, m.i[B + "Foot"]] for f in range(n)]); add = even(np.array([(knee - m.P[f, m.i[A + "Leg"]]) * kneels[f] for f in range(n)])); left = [marks(name, min(t, a["die"]))[0] for t in T]; Rs, P = None, None
    if mirror: left = [held_first(a) if t < a["grab"] else (lambda w, q: q * (1 - w) + l * w)(float(ease(1.9, 2.4, t)), (lambda v: v[0].fk(v[1], v[2])[v[0].i["LeftArm"]] + [0, 0, .05])(victim(name, t))) for t, l in zip(T, left)]
    hold = np.array([float(ease(a["grab"] - .35, a["grab"] - .02, t)) * (1 - float(ease((a["hit"] if name == "slash1" else a["held"]), (a["hit"] if name == "slash1" else a["held"]) + .35, t))) for t in T])
    if mirror: hold = hold * np.array([1 - float(ease(1.65, 1.9, t)) * (1 - float(ease(2.3, 2.7, t))) for t in T])
    for go in range(5):
        Rs, P, need = [], [], np.zeros((n, 3))
        for f, t in enumerate(T):
            r = R0_[f].copy(); hip = H[f] + add[f]; far = np.linalg.norm(bend[f])
            if far > 1e-4:
                for c in ("Spine", "Spine1", "Spine2"): m.turn(r, c, about(bend[f], np.degrees(far) / 3))
            X = m.fk(r, hip); m.limb(r, X, (B + "UpLeg", B + "Leg", B + "Foot"), foot[f]); X = m.fk(r, hip)
            fist(m, r, "Right", closed); fist(m, r, "Left", closed); to, way, w = striking(name, t)
            if w > .01:
                X = m.fk(r, hip); p = palms(m, X, "Right"); now = unit(X[m.i["RightHandIndex1"]] - X[m.i["RightHandPinky1"]]); poles = dict(Right=np.array([-.6, -.8, .1]), Left=None)
                if name == "fists": m.limb(r, X, ("RightArm", "RightForeArm", "RightHand"), X[m.i["RightHand"]] + (to - p) * w, pole=unit(X[m.i["RightForeArm"]] - (X[m.i["RightArm"]] + X[m.i["RightHand"]]) / 2) * (1 - w) + unit(np.array([-.7, -.6, .25])) * w); X = m.fk(r, hip); a_, h_ = m.i["RightForeArm"], m.i["RightHand"]; D = halfway(np.eye(3), r[a_] @ m.R0[a_].T @ (r[h_] @ m.R0[h_].T).T, w); r[m.kids[h_]] = np.array([D @ r[k] for k in m.kids[h_]])
                else: el = unit(X[m.i["RightForeArm"]] - (X[m.i["RightArm"]] + X[m.i["RightHand"]]) / 2) * (1 - w) + unit(poles["Right"]) * w; grip(m, r, hip, {"Right": p * (1 - w) + to * w}, unit(now * (1 - w) + way * w), closed, dict(Right=el, Left=el))
            if hold[f] > .01:
                X = m.fk(r, hip); pm = palms(m, X, "Left"); m.limb(r, X, ("LeftArm", "LeftForeArm", "LeftHand"), X[m.i["LeftHand"]] + (left[f] - pm) * hold[f]); need[f] = (left[f] - palms(m, m.fk(r, hip), "Left")) * hold[f]
            Rs.append(r); P.append(m.fk(r, hip))
        if go == 4: break
        step = even(need)
        for f in range(n): arm = P[f][m.i["LeftArm"]] - P[f][m.i["Spine"]]; bend[f] += np.cross(arm, step[f]) / (arm @ arm) * .9
    P = np.array(calm(m, np.array(P), Rs, 1.6)); return (m, P, np.array(Rs)), (vm, vP, np.array(vR)), max(np.linalg.norm(need, axis=1)) * 120


if __name__ == "__main__":
    name = sys.argv[1]
    if "--keys" in sys.argv:
        sys.path.insert(0, "/tmp/e2"); import strip2
        cols = []
        for t, m, R, hip in killer_keys(name): X = m.fk(R, hip); vm, vR, vh = victim(name, t); cols.append(("%.2f" % t, [(m, X, "k", strip2.weapon(m, X, ACTS[name]["reach"] * 1.5) if ACTS[name]["reach"] else None), (vm, vm.fk(vR, vh), "v", None)]))
        strip2.frames(f"/tmp/e2/a_{name}.png", cols, None, 210)
    else:
        made = next((x[2:] for x in sys.argv if x.startswith("k=")), None); (K, P, R), (V, vP, vR), short = build(name, made); keep(K, P, R, "Exec_" + name); keep(V, vP, vR, "Exec_" + name + "Victim"); print("%s: %.1f s, the left hand at most %.0f cm short" % (name, len(P) / FPS, short)); print("killer", hardest(K, P)); print("victim", hardest(V, vP))
