"""The long executions with one hand on the weapon or none, staged as in the first film (sneed 2026-12-25), each for a kind of weapon:

    slash1   one-handed blade: a knee on the back, the head pulled up by the hair, the blade to and fro at the throat; the head is held up and tossed
    blunt1   club or mace: a knee on the back, the other hand leaning on the shoulders, one blow after the other on the head
    axe1     one-handed axe: a foot on the back, three chops
    fists    bare hands: down on both knees beside them, thrown over onto the back, held down by the chest, punches with the whole back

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
import live, supple, weight
from acts import Z, about, at_key, behind, blade, lying, man, pose, rolled

KNEE, FOOT = np.array([.17, .03, .27]), np.array([.14, -.56, .05])      # the left knee on the back; where the right foot stands beside it
START = np.array([-.12, -.52, 0.])                                      # where they stand as it begins: behind, beside the hips
WAIT = "ProSwordAndShieldSwordAndShieldIdle"
ACTS = dict(
    slash1=dict(length=7.4, hit=4.75, die=4.75, reach=.40, grab=1.35, held=6.65, victim="front",
                says="A person kneels down with one knee on someone lying on the ground, pulls the head up by the hair with the left hand, saws with a knife in the right hand, stands up holding something in the left hand, looks at it and tosses it aside."),
    blunt1=dict(length=7.8, hit=5.8, die=5.8, reach=.50, grab=1.05, held=6.15, victim="front", blows=(2.05, 3.0, 4.05, 5.8), down=(.55, 1.0), up=(6.3, 6.9)),
    fists=dict(length=8.4, hit=5.9, die=5.9, reach=.0, grab=.85, held=6.35, victim="back", blows=(2.95, 3.85, 4.85, 5.9), down=(.3, .8), up=(7.1, 7.7)),
    axe1=dict(length=6.5, hit=4.46, die=4.46, reach=.50, grab=9., held=9., victim="front", blows=(1.80, 3.13, 4.46)))


# Acts whose killer is filmed (a dummy beating a sandbag, Grok 2026-12-27): (when it plays, the clip's own second), piece by piece; between two pieces it passes over in .3 s.
FILMED = dict(blunt1=("BagClub", [[(0., .05), (.95, 1.05), (1.25, 1.62), (2.05, 2.43), (2.2, 2.68), (2.4, 3.02), (3.0, 3.68), (3.15, 3.86), (3.32, 4.02), (4.05, 4.77), (4.25, 5.02), (4.55, 5.5), (5.8, 6.82), (6.1, 7.12)], [(5.95, 8.36), (6.3, 8.6), (7.8, 9.86)]]))


def filmed(name):
    """The filmed killer at the act's own pace, in its frame, the resting knee over its spot. The places of knee, foot and hands are build()'s."""
    clip, parts = FILMED[name]; m = Man(clip); n = int(ACTS[name]["length"] * FPS) + 1; q = Z(FACES[name]); Rs, H = [], []
    for f in range(n):
        t = f / FPS; R, h = m.at(paced(parts[0], min(t, parts[0][-1][0])))
        for a, b in zip(parts, parts[1:]):
            u = float(ease(b[0][0], b[0][0] + .3, t))
            if u > 0: R1, h1 = m.at(paced(b, max(t, b[0][0]))); R = np.array([halfway(x, y, u) for x, y in zip(R, R1)]); h = h * (1 - u) + h1 * u
        Rs.append(np.array([q @ r for r in R])); H.append(q @ h)
    m.R = np.array(Rs); m.P = np.array([m.fk(r, h) for r, h in zip(m.R, H)]); S = "Left"; a, b = (int(x * FPS) for x in (ACTS[name]["down"][1] + .2, ACTS[name]["up"][0] - .2)); to = knee_on(name) - m.P[a:b, m.i[S + "Leg"]].mean(0); m.P = m.P + to * [1, 1, 0]
    # A sandbag is narrower than a body: before he kneels and after, that foot stands beside them, and it steps over, not through.
    O = "Left" if S == "Right" else "Right"; down, up = ACTS[name]["down"], ACTS[name]["up"]; out = np.sign(m.P[0, m.i[O + "Foot"]][1]) * np.array([0, 1., 0])
    for f in range(n):
        t = f / FPS; k = float(ease(down[0] - .35, down[1] - .05, t)) * (1 - float(ease(up[0] + .1, up[1] + .25, t)))
        if k > .999: continue
        X = m.P[f]; r = m.R[f].copy(); foot = X[m.i[S + "Foot"]]; g = X[m.i[O + "Foot"]] - out * .17 + [.08, 0, 0]; g[2] = m.P[0, m.i[S + "Foot"]][2]; hip = X[m.i["Hips"]] + out * .13 * (1 - k); own = X[m.i[S + "Leg"]] - (X[m.i[S + "UpLeg"]] + foot) / 2
        m.limb(r, m.fk(r, hip), (S + "UpLeg", S + "Leg", S + "Foot"), foot * k + g * (1 - k) + [0, 0, .12 * np.sin(np.pi * k)], pole=unit(unit(own) + np.array([.8, 0, 0]) * (1 - k))); m.R[f] = r; m.P[f] = m.fk(r, hip)
    # The blows come down on this head: the striking arm is led there as a whole, not only as each one lands.
    hand, B = m.i["RightHand"], ACTS[name].get("blows", ()); reach = ACTS[name]["reach"] / 1.2; miss = []
    for b in B: _, spot, way = marks(name, b); miss.append(spot - (way * reach if way is not None else 0) - palms(m, m.P[int(round(b * FPS))], "Right"))
    for f in range(n) if B else ():
        t = f / FPS; w = float(ease(B[0] - .7, B[0] - .1, t)) * (1 - float(ease(B[-1] + .3, B[-1] + .9, t)))
        if w > 0: r = m.R[f].copy(); X = m.P[f]; m.limb(r, X, ("RightArm", "RightForeArm", "RightHand"), X[hand] + np.array([np.interp(t, B, c) for c in np.array(miss).T]) * w); m.R[f] = r; m.P[f] = m.fk(r, X[m.i["Hips"]])
    return smooth(m, 1.)


def saw(t):
    """How far along the blade (m from the hand) the throat is: to and fro, each stroke a little longer than the last."""
    q = np.clip((t - 2.45) / 2.3, 0, 1); return .40 + .17 * np.sin(2 * np.pi * (4.5 * q ** 1.08)) * min(1., (t - 2.45) / .25 if t > 2.45 else 0.) * (1 if t < 4.75 else 0)


def lift(t): return float(ease(1.45, 2.15, t))                 # the head pulled up


def struck(a, t):
    """What each blow still moves: 1 as it lands, gone in a third of a second."""
    return sum(float(np.exp(-(t - b) / .13)) * min(1., (t - b) / .035) for b in a.get("blows", ()) if t > b)


def hits(a): B = a.get("blows", ()); return [(b, 1.35 if i == len(B) - 1 else 1.) for i, b in enumerate(B)]


# Someone filmed face down under a weight (BagPinned): (played at, the clip's second), and how much of it a knee or a foot on the back lets through.
HELD_DOWN = dict(axe1=([(0., 1.0), (.8, 1.3), (1.6, 2.4), (2.6, 4.2), (3.13, 4.7), (3.9, 5.5), (4.46, 6.1), (4.8, 6.5)], .5))


def held_down(name, t, living=True):
    keys, let = HELD_DOWN[name]; m = man("BagPinned"); q = Z(90.); R, h = m.at(1.); u = let * float(ease(0., .8, t)) * living; _, L, _ = lying(0.); legs = [k for S in ("Left", "Right") for k in m.kids[m.i[S + "UpLeg"]]]; L = {k: q.T @ L[k] @ R[k].T for k in legs}      # the legs lie as wide apart as in the other acts: a shin goes between them
    if u > 0: R1, h1 = m.at(paced(keys, min(t, keys[-1][0]))); R = np.array([halfway(x, y, u) for x, y in zip(R, R1)]); h = h * (1 - u) + h1 * u
    for k in legs: R[k] = L[k] @ R[k]
    return m, np.array([q @ r for r in R]), q @ h - [0, 0, .04]


def victim(name, t, living=True):
    """The one on the ground: the struggle of the long spear's victim, and what this one does to them."""
    a = ACTS[name]
    if a["victim"] == "back": m, R, hip = supine(a, t, living)
    else:
        m, R, hip = held_down(name, t, living) if name in HELD_DOWN else lying(max(0., min(t * .55, 2.0) + .12 * np.sin(t * 2.1) if name == "slash1" else min(t * .5, 1.8) + .15 * np.sin(t * 2.3))); R = R.copy()
        if living: hip = live.straining(m, R, hip, t, hits(a), .55 if name == "slash1" else .7 * (1 - float(ease(a["die"] - .6, a["die"] - .1, t))))      # the last kick is over before the last blow, or a shin stays up in the air
        X = m.fk(R, hip); hands = {S: X[m.i[S + "Hand"]].copy() for S in ("Left", "Right")}
        up = lift(t) if name == "slash1" else 0.; hurt = struck(a, t); back = np.array([0, -1., 0])
        if up > 0:
            for b, d in (("Spine", 7), ("Spine1", 9), ("Spine2", 11), ("Neck", 22), ("Head", 24)): m.turn(R, b, about(back, d * up))
        if hurt > .01: m.turn(R, "Neck", about((0, 0, 1), 9 * hurt) @ about((1, 0, 0), 16 * hurt)); m.turn(R, "Spine2", about(back, -3 * hurt))
        X = m.fk(R, hip)
        for S, y in (("Left", 1), ("Right", -1)):      # the hands stay down, push, and one of them claws at the arm that holds the hair
            if name != "axe1" and S == "Right": u_ = up if name == "slash1" else float(ease(.9, 1.6, t)); hands[S] = hands[S] * (1 - u_) + np.array([.02, -.27 if name == "slash1" else -.21, .09]) * u_      # the near arm lies beside the body, out of the killer's way
            to = hands[S] + np.array([.10, .02 * y, 0]) * up * (S == "Left") + [.02 * np.sin(5.1 * t + y), .015 * np.sin(4.3 * t), 0]; m.limb(R, X, (S + "Arm", S + "ForeArm", S + "Hand"), to, pole=np.array([-.5, .8 * y, .35])); X = m.fk(R, hip)
    return m, R, hip


def other_side(m, R, hip):
    """Someone in the act's frame as in a mirror along the body: left is right."""
    S, M = np.diag([1., -1, 1]), np.diag([-1., 1, 1]); swap = lambda n: n.replace("Left", "@").replace("Right", "Left").replace("@", "Right"); D = [S @ (R[m.i[swap(n)]] @ m.R0[m.i[swap(n)]].T) @ M @ m.R0[k] for k, n in enumerate(m.names)]; return m, np.array(D), hip * [1, -1, 1]


def supine(a, t, living=True):
    """The one the fists beat. They kneel on the right side of the body, so that the punching hand is the one by the head: everything of supine_ from the other side."""
    return other_side(*supine_(a, t, living))


def supine_(a, t, living=True):
    """Heaved over, then on the back, both hands at the fist that holds them, the head thrown by each punch."""
    if t < a["grab"] - .1: return lying(min(t * .3, .25))
    m, R, hip = rolled(max(0., (t - a["grab"])) * 1.6); X = m.fk(R, hip); on = float(ease(1.45, 2.25, t)); hurt = struck(a, t); weak = float(ease(3.5, 6.1, t))
    if hurt > .01: m.turn(R, "Neck", about((0, 0, 1), -14 * hurt) @ about((1, 0, 0), -10 * hurt))
    up = float(ease(2.3, 2.7, t)) * (1 - .35 * weak)      # pulled up by the collar, knocked back by each punch
    if up > 0:
        for b, d in (("Spine", 6), ("Spine1", 8), ("Spine2", 8), ("Neck", -12), ("Head", -8)): m.turn(R, b, about((0, -1., 0), d * up * (1 - .4 * hurt)))
    alive = float(ease(1.3, 2.0, t)) if living else 0.
    if alive > 0: hip = live.straining(m, R, hip, t, hits(a), alive * 1.2, hurt=.09, pinned=.5)
    kick = live.heave(t)[0] * alive * (1 - .6 * weak); X = m.fk(R, hip); flat = float(ease(1.5, 2.3, t))
    if flat > 0:      # the legs stretch out and push at the ground
        for S, y, x in (("Left", -1, -.66 + .07 * (1 - weak) * np.sin(3.1 * t)), ("Right", 1, -.70 + .04 * (1 - weak) * np.sin(2.3 * t + 1))): f = X[m.i[S + "Foot"]]; own = unit(X[m.i[S + "Leg"]] - (X[m.i[S + "UpLeg"]] + f) / 2); m.limb(R, X, (S + "UpLeg", S + "Leg", S + "Foot"), f * (1 - flat) + (np.array([x, .13 * y, .06]) + np.array([.13, 0, .10]) * kick * max(0., np.sin(6.2 * t + (y > 0) * np.pi))) * flat, pole=own * (1 - flat) + unit(np.array([-.1, .25 * y, 1.])) * flat); X = m.fk(R, hip)
    tuck = float(ease(.55, .95, t)) * (1 - on)
    if tuck > 0:      # the arm on the side they kneel on is drawn in over the belly as the body comes round, or it would sweep through the knees
        side = X[m.i["LeftArm"]] - X[m.i["RightArm"]]; front = unit(np.cross(side, X[m.i["Neck"]] - X[m.i["Hips"]])); h, e, s = (X[m.i["Left" + b]] for b in ("Hand", "ForeArm", "Arm")); own = unit(e - (s + h) / 2)
        m.limb(R, X, ("LeftArm", "LeftForeArm", "LeftHand"), h * (1 - tuck) + (X[m.i["Spine1"]] + front * .17 + unit(side) * .02) * tuck, pole=own * (1 - tuck) + unit(unit(side) * .5 - front * .2 + unit(X[m.i["Hips"]] - X[m.i["Neck"]])) * tuck); X = m.fk(R, hip)
    if on > 0:
        at = X[m.i["Spine2"]] + np.array([.10, 0, .20])
        for S, y in (("Left", -1), ("Right", 1)):
            h = X[m.i[S + "Hand"]]; to = at + [-.09, .08 * y, -.02] + np.array([.02 * np.sin(6 * t + y), .02 * np.sin(5 * t), .02 * np.sin(7 * t)]); low = X[m.i[S + "Arm"]] + (np.array([-.24, -.06, .10]) if y > 0 else np.array([-.16, -.26, -.08]))
            to = h * (1 - on) + (to * (1 - weak) + low * weak) * on; own = unit(X[m.i[S + "ForeArm"]] - (X[m.i[S + "Arm"]] + h) / 2); m.limb(R, X, (S + "Arm", S + "ForeArm", S + "Hand"), to, pole=own * (1 - on) + unit(np.array([-.6, .8 * y, -.1])) * on * (1 - weak) + (np.array([-.1, .9, .2]) if y > 0 else np.array([.85, .5, .12])) * on * weak); X = m.fk(R, hip)
    return m, R, hip


def marks(name, t):
    """Where the hands of the killer belong: what the left one holds, where the weapon meets them and which way it points."""
    a = ACTS[name]; m, R, hip = victim(name, t); X = m.fk(R, hip); g = lambda k: X[m.i[k]]; h = m.i["Head"]; H = R[h] @ m.R0[h].T; top, face = H @ [0, 0, 1.], H @ [0, -1., 0]
    if name == "slash1": return g("Head") + top * .11 - face * .075, g("Neck") * .45 + g("Head") * .55 + face * .065, unit(np.array([.10, 1., .10]))
    if name == "blunt1": return g("Neck") * .5 + g("Spine2") * .5 + [0, .02, .13], g("Head") + top * .06 + [0, -.02, .085], unit(np.array([.42, .86, -.12]))
    if name == "fists": return g("Spine2") * .55 + g("Neck") * .45 + [0, -.08, .12], g("Head") + top * .05 + face * .09 + [0, 0, .07], None
    return None, g("Neck") * .6 + g("Head") * .4 + [0, 0, .07], None


def kneeling(t, knee=KNEE, foot=FOOT, lean=20., turn=0., yaw=90., hips=(0, 0, 0)):
    """One knee on them, the other foot on the ground beside; the back leans and turns as the hands need."""
    m = man("LiftWounded"); R, hip = m.at(t)
    q = Z(yaw); R = np.array([q @ r for r in R]); hip = q @ hip; A, B = "Left", "Right"; X = m.fk(R, hip); hip = hip + knee - X[m.i[A + "Leg"]] + np.array(hips); X = m.fk(R, hip)
    ahead = q @ np.array([0, -1., 0]); shin = np.linalg.norm(m.H0[m.i[A + "Foot"]] - m.H0[m.i[A + "Leg"]]); down = knee - X[m.i[A + "UpLeg"]]; m.limb(R, X, (A + "UpLeg", A + "Leg", A + "Foot"), knee - ahead * shin * .985 + [0, 0, -.03 if knee[2] > .1 else .0], keep=False, pole=ahead); X = m.fk(R, hip); side = np.cross([0, 0, 1.], ahead)
    m.limb(R, X, (B + "UpLeg", B + "Leg", B + "Foot"), np.array(foot), pole=ahead * .55 - side * .8 + [0, 0, .3])
    for b, w in (("Spine", .4), ("Spine1", .35), ("Spine2", .25)): m.turn(R, b, about(side, lean * w) @ Z(turn * w))
    m.turn(R, "Neck", about(side, -lean * .3)); return m, R, hip


def with_hands(p, left=None, right=None, way=None, poles=None):
    m, R, hip = p; closed = fists(); poles = poles or dict(Right=np.array([-.5, -.8, .1]), Left=np.array([-.3, .9, .1]))
    if right is not None: grip(m, R, hip, {"Right": np.array(right)}, unit(np.array(way)), closed, poles)
    if left is not None: X = m.fk(R, hip); grip(m, R, hip, {"Left": np.array(left)}, unit(np.array([.1, -1., .1])), closed, poles)
    return m, R, hip


def standing(t=0., at=START, yaw=90., clip=WAIT): return pose(clip, t, yaw, at[:2])


CLUB = dict(Right=np.array([-1., -.2, .2]), Left=np.array([-.3, .9, .1]))


def swung_at(name, b, up):
    """The striking hand of a blow: drawn back (up=1) or landing (0)."""
    hold, to, way = marks(name, b)
    hand = to - way * ACTS[name]["reach"] / 1.2; back = unit(np.array([-.35, -.60, .75])); return hold, hand + np.array([-.14, -.34, .46]) * up, unit(way * (1 - up) + back * up)


def killer_keys(name):
    a = ACTS[name]; out = []; K = lambda t, p: out.append((t, *p)); low = np.array([-.05, -.62, .55]); easy = unit(np.array([.5, -.45, -.2]))
    if name == "slash1":
        K(0., standing()); hold, to, way = marks(name, 1.35); K(1.35, with_hands(kneeling(.3, lean=34.), hold, [.25, -.62, .42], [.9, .1, .35])); hold, to, way = marks(name, 1.85); K(1.85, with_hands(kneeling(.3, lean=28.), hold, [.45, -.60, .38], [.7, .7, .15]))
        for t in (2.3, 2.85, 3.4, 3.95, 4.5, 4.7): hold, to, way = marks(name, t); K(t, with_hands(kneeling(.3, lean=30. + 2 * np.sin(3 * t), turn=(saw(t) - .4) * -40), hold, to - way * saw(t) / 1.2, way))
        up = lambda s: standing(s, np.array([.10, -.40, 0])); legs = lambda p: planted_at(p, dict(Left=np.array([.22, -.29, .06]), Right=np.array([.02, -.62, .06])))
        K(5.65, with_hands(legs(up(.2)), [.50, -.28, .98], [.06, -.86, .52], [.55, -.3, -.5])); K(6.15, with_hands(legs(up(.4)), [.49, -.26, 1.0], [.05, -.86, .50], [.55, -.3, -.5]))
        K(6.45, with_hands(turned(legs(up(.4)), -16.), [.30, -.38, .72], [.0, -.86, .50], [.5, -.35, -.5])); K(6.72, with_hands(turned(legs(up(.4)), 14.), [.42, .18, .84], [.06, -.84, .50], [.55, -.3, -.5])); K(7.4, legs(up(.6)))
        return out

def held_first(a): m, R, hip = victim("fists", a["grab"]); X = m.fk(R, hip); return X[m.i["RightArm"]] + [0, 0, .05]


def planted_at(p, feet):
    m, R, hip = p; X = m.fk(R, hip)
    for S, to in feet.items(): m.limb(R, X, (S + "UpLeg", S + "Leg", S + "Foot"), to, pole=np.array([1., .15 if S == "Left" else -.15, .1])); X = m.fk(R, hip)
    return m, R, hip


def turned(p, deg):
    m, R, hip = p
    for b in ("Spine", "Spine1", "Spine2"): m.turn(R, b, Z(deg / 3))
    return m, R, hip


FACES = dict(slash1=90., blunt1=90.)      # which way they look as it begins
JOBS = {n + "_k": (f"Kimodo_{n}_k", ACTS[n]["says"], int(ACTS[n]["length"] * FPS) + 1, 61 + i) for i, n in enumerate(FACES) if n not in FILMED}


def poses(job):
    """What Kimodo gets: it wants them to face -y at the start with the hips over the origin."""
    n = job[:-2]; k = killer_keys(n); yaw = Z(-FACES[n]); o = k[0][3] * [1, 1, 0]; return [(round(t * FPS), m, np.array([yaw @ r for r in R]), yaw @ (hip - o)) for t, m, R, hip in k]


def whole(R):
    """Kimodo now and then leaves out one bone of one frame: it keeps the turn it had."""
    for f in range(len(R)): bad = ~np.isfinite(R[f]).all((1, 2)); R[f][bad] = R[f - 1 if f else 1][bad]
    return R


def back_in(name, made):
    m = Man(made); m.R = whole(m.R); m = smooth(m, 1.2); yaw = Z(-FACES[name]); o = killer_keys(name)[0][3] * [1, 1, 0]; m.R = np.array([[yaw.T @ b for b in f] for f in m.R]); m.P = m.P @ yaw + o; return m


# The one-handed axe's chop, as recorded, three times (blows.py): each swings out while the next one is already drawn back.
CHOP, STAND = "ProMeleeAxeStandingMeleeAttackDownward", np.array([.02, .02, .23])       # where the left foot stands on them
SHIFT = np.array([-.24, -.20, 0.])


def chops():
    """Bent down as far as each chop needs to land on the neck by itself; the arm is the recording's."""
    import blows
    B = ACTS["axe1"]["blows"]; s = blows.Blows([(CHOP, .90, B[0], 1., .80), (CHOP, .90, B[1], 1.08, .88), (CHOP, .90, B[2], .96, .88)], ACTS["axe1"]["reach"], ACTS["axe1"]["length"], .34); m = s.m; T = np.arange(int(ACTS["axe1"]["length"] * FPS) + 1) / FPS; posed = [s.pose(t) for t in T]; closed = fists(); lean, shift = np.full(3, 20.), SHIFT.copy(); go = np.zeros((3, 3)); spots = np.array([marks("axe1", b)[1] for b in B])
    for _ in range(10):
        P, Rs = chopped(m, posed, T, B, lean, shift, go, closed); miss = spots - [blade(m, P[int(round(b * FPS))], s.reach)[0] for b in B]; lean = np.clip(lean - miss[:, 2] * 45, -10, 45); shift = shift + miss.mean(0) * [1, 1, 0]; go = np.clip(go + (miss - miss.mean(0)) * [.7, .7, 0], -.10, .10)
    print("axe: off by", np.round(np.linalg.norm(miss, axis=1) * 120), "cm; bent", np.round(lean), "degrees"); return m, P, Rs


def chopped(m, posed, T, B, lean, shift, go, closed):
    P, Rs = [], []; Q = Z(90.)
    for t, (R, hip) in zip(T, posed):
        R = np.array([Q @ r for r in R]); hip = Q @ hip + shift; X = m.fk(R, hip); feet = {S: X[m.i[S + "Foot"]].copy() for S in ("Left", "Right")}; on = float(ease(.15, .80, t)) * (1 - float(ease(5.1, 5.9, t))); W = np.array([float(ease(b - .30, b, t)) * (1 - float(ease(b + .10, b + .60, t))) for b in B]); down = W.max()
        feet["Left"] += [-.05, -.22, 0]; hip = hip + np.array([.05 * on - .03 * (1 - on), .02 * on - .09 * (1 - on), .03 * on - .03 * down]) + W @ go; side = np.array([0, 1., 0])
        for b, w in (("Spine", .4), ("Spine1", .35), ("Spine2", .25)): m.turn(R, b, about(side, (6 * on + W @ lean) * w))
        m.turn(R, "Neck", about(side, -8 * down)); X = m.fk(R, hip); arc = np.array([0, 0, .10]) * (np.sin(np.pi * on) if 0 < on < 1 else 0)
        for S, to in (("Left", feet["Left"] * (1 - on) + STAND * on + arc), ("Right", feet["Right"])): m.limb(R, X, (S + "UpLeg", S + "Leg", S + "Foot"), to, pole=np.array([1., .1 + .75 * on if S == "Left" else -.25, .1])); X = m.fk(R, hip)
        fist(m, R, "Right", closed); P.append(m.fk(R, hip)); Rs.append(R)
    return np.array(P), Rs


LEANT = .955      # an arm that leans on someone keeps its elbow a little bent (145 degrees, as in the film): the back comes down to it, the arm is never stretched out to its end
OUT = dict(slash1=np.array([.55, -.8, .3]), blunt1=np.array([.1, -1., .3]))      # where the knee of the standing leg points: out of the arms' way


def knee_on(name): return KNEE + [-.11, 0, -.05] if name == "blunt1" else KNEE      # with the club on the small of the back: the hand leans well ahead of the knee, or the arm is folded up between them
def foot_kneeling(name): return FOOT + [-.21, -.02, 0] if name == "blunt1" else FOOT


def striking(name, t):
    """(where the striking hand is, which way the weapon points, how much of this counts) at a moment: up slowly, down fast, a moment on what it hit."""
    a = ACTS[name]
    if name == "slash1": hold, to, way = marks(name, t); return to - way * saw(t) / 1.2, way, float(ease(1.95, 2.35, t)) * (1 - float(ease(4.75, 5.05, t)))
    B = a["blows"]; i = int(np.searchsorted(B, t - .10)); w = float(ease(B[0] - .75, B[0] - .35, t)) * (1 - float(ease(B[-1] + .12, B[-1] + .5, t))); u, b, fall, big = drawn_back(a, t)
    h1, w1 = swung_at(name, min(t, b) if i < len(B) else b, 0.)[1:]; h2, w2 = swung_at(name, b, big)[1:]
    bow = np.array([-.05, -.10, .0]) * np.sin(np.pi * u); return h1 * (1 - u) + h2 * u + bow, unit(w1 * (1 - u) + w2 * u + 1e-6), w


def inside(p, q, thick, segs):
    """How deep (m) a rod p-q this thick is in the deepest of other rods (a, b, radius)."""
    k = np.linspace(0, 1, 7)[:, None]; A = p * (1 - k) + q * k; deep = 0.
    for a, b, r in segs: d = b - a; u = np.clip((A - a) @ d / (d @ d + 1e-9), 0, 1)[:, None]; deep = max(deep, thick + r - np.linalg.norm(A - a - u * d, axis=1).min())
    return deep


def drawn_back(a, t):
    """How far the striking arm is drawn back: up slowly, a moment at the top, down fast."""
    B = a["blows"]; i = min(int(np.searchsorted(B, t - .10)), len(B) - 1); b = B[i]; big = 1.22 if i == len(B) - 1 else 1.; fall = .25 if i == len(B) - 1 else .21
    if t >= b: return 0., b, fall, big
    return (1 - ((t - b + fall) / fall) ** 2.2 if t > b - fall else float(ease(B[i - 1] + .10 if i else b - 1.1, b - fall - .05, t))), b, fall, big


def landing(a, t, before=.13, after=.10):
    """A filmed arm is only led to its mark as it lands."""
    return max(float(ease(b - before, b - .02, t)) * (1 - float(ease(b + after, b + after + .2, t))) for b in a["blows"])


def ridden(name, T):
    """How the back under the knee or foot heaves: whoever is on it goes with it."""
    out = []
    for t in np.minimum(T, ACTS[name]["die"]): (m, R, h), (_, Q, g) = victim(name, t), victim(name, t, False); X, Y = m.fk(R, h), m.fk(Q, g); out.append((X[m.i["Spine1"]] - Y[m.i["Spine1"]]) * .6 + (X[m.i["Hips"]] - Y[m.i["Hips"]]) * .4)
    return live.even(np.array(out), .05)


def enliven(name, m, P, Rs, T, locks, knee=None, stand=None, film=False):
    """live.py for these acts: the striking hand is held to its mark only while it lands, and an arm that swings or saws takes the trunk with it."""
    a = ACTS[name]; B = hits(a); near = np.array([max([float(ease(b - .16, b - .03, t)) * (1 - float(ease(b + (.35 if b == B[-1][0] else .07), b + (.7 if b == B[-1][0] else .25), t))) for b, _ in B] or [0.]) for t in T]); ends = np.array([float(ease(0., .35, t)) for t in T]); wind = None
    if name == "slash1": near = np.array([striking(name, t)[2] for t in T]); wind = np.array([(saw(t) - .40) / .17 * .55 for t in T]) * near
    elif name != "axe1": wind = np.array([(lambda d: d[0] * d[3])(drawn_back(a, t)) for t in T]) * (.45 if film else 1.)
    hold = {S: np.maximum(q, 1 - ends) for S, q in {**locks, "Right": near}.items()}; on = knee or stand; return live.loosen(m, P, Rs, ("Right",), B, hold, ends, knee, ridden(name, T) * on[1][:, None], stand, wind)


PUNCH = [(.35, 0.), (.62, .22), (.95, .52), (1.45, .62), (2.0, .60), (2.62, 1.0), (2.95, 1.31), (3.18, 1.55), (3.62, 2.05), (3.85, 2.31), (4.1, 2.55)], [(4.1, 4.62), (4.55, 5.1), (4.85, 5.42), (5.1, 5.68), (5.58, 6.17), (5.9, 6.49), (6.3, 6.95), (6.6, 7.35), (7.3, 8.2)]      # BagFists: played at, the clip's second
RISE = [(7.15, 8.2), (8.4, 9.75)]      # BagClub: up again


AWAY, UPRIGHT = np.array([0, -.25, 0]), 16.      # a body is thicker than the sandbag was: they kneel further off and bend less low


def by_fists():
    """The filmed one on both knees beside them: (man, joints, turns). Bends over them, rolls them over, holds them down by the chest and punches with the whole back, sits back, gets up."""
    a = ACTS["fists"]; m, c = Man("BagFists"), Man("BagClub"); T = np.arange(int(a["length"] * FPS) + 1) / FPS; q = Z(180.); closed = fists(); Rs, H = [], []; mix = lambda A, B, u: np.array([halfway(x, y, u) for x, y in zip(A, B)])
    w = man("BoxingGuard"); first = w.at(0.); last = c.at(9.75); flat = np.array([1., 1, 0])
    for t in T:
        R, h = m.at(paced(PUNCH[0], float(np.clip(t, .35, 4.1)))); u = float(ease(3.95, 4.25, t))
        if u > 0: R1, h1 = m.at(paced(PUNCH[1], max(t, 4.1))); R, h = mix(R, R1, u), h * (1 - u) + h1 * u
        u = 1 - float(ease(.05, .6, t))
        if u > 0: R1, h1 = first; R, h = mix(R, R1, u), h * (1 - u) + (h1 * [0, 0, 1] + m.P[0, m.i["Hips"]] * flat + [0, .06, 0]) * u
        u = float(ease(7.15, 7.6, t))
        if u > 0: R1, h1 = c.at(paced(RISE, max(t, 7.15))); at = c.at(8.2)[1] * flat; R, h = mix(R, R1, u), h * (1 - u) + (h1 - at + m.at(8.2)[1] * flat) * u
        Rs.append(np.array([q @ r for r in R])); H.append(q @ h)
    m.R = np.array(Rs); m.P = np.array([m.fk(r, h) for r, h in zip(m.R, H)]); marked = [marks("fists", b)[1] for b in a["blows"]]; miss = np.array([to - palms(m, m.P[int(round(b * FPS))], "Right") for b, to in zip(a["blows"], marked)])
    m.P = m.P + miss.mean(0) * flat + AWAY; m = smooth(m, 1.); planted(m); P = []
    near = held_first(a)
    for f, t in enumerate(T):
        r, h = m.R[f].copy(), m.P[f, m.i["Hips"]].copy(); hold = float(ease(.5, .83, t)) * (1 - float(ease(.92, 1.17, t)) * (1 - float(ease(2.2, 2.6, t)))) * (1 - float(ease(a["held"], a["held"] + .4, t)))
        for S in ("Left", "Right"): fist(m, r, S, closed)
        less = UPRIGHT * float(ease(.4, .9, t)) * (1 - float(ease(7.0, 7.7, t))) + 22. * float(ease(5.95, 6.4, t)) * (1 - float(ease(6.5, 7.1, t))) - 30. * float(ease(.6, 1.05, t)) * (1 - float(ease(1.15, 1.75, t)))      # off the dead one sooner; the back behind the push that rolls them over
        for b, u in (("Spine", .4), ("Spine1", .35), ("Spine2", .25)): m.turn(r, b, about((1, 0, 0), less * u))
        land = float(ease(a["blows"][0] - .5, a["blows"][0] - .1, t)) * (1 - float(ease(a["blows"][-1] + .3, a["blows"][-1] + .8, t)))      # led to this head as a whole, exactly as it lands
        b = int(np.argmin([abs(t - x) for x in a["blows"]])); off = np.array([np.interp(t, a["blows"], x) for x in (miss - miss.mean(0) * flat - AWAY).T]) * land; X = m.fk(r, h); tight = landing(a, t); to = X[m.i["RightHand"]] + off
        if tight > 0: to = to * (1 - tight) + (X[m.i["RightHand"]] + marks("fists", min(t, a["blows"][b]))[1] - palms(m, X, "Right")) * tight
        if land > 0: m.limb(r, X, ("RightArm", "RightForeArm", "RightHand"), to)
        push = float(ease(.45, .83, t)) * (1 - float(ease(1.15, 1.5, t)))
        if push > .01: X = m.fk(r, h); m.limb(r, X, ("RightArm", "RightForeArm", "RightHand"), X[m.i["RightHand"]] + (near + [.03, -.02, .03] - palms(m, X, "Right")) * push)
        if hold > .01: u = float(ease(1.6, 2.2, t)); at = (near + [-.17, 0, .07]) * (1 - u) + marks("fists", min(t, a["die"]))[0] * u; X = m.fk(r, h); m.limb(r, X, ("LeftArm", "LeftForeArm", "LeftHand"), X[m.i["LeftHand"]] + (at - palms(m, X, "Left")) * hold)
        m.R[f] = r; P.append(m.fk(r, h))
    Rs = list(m.R); return m, np.array(calm(m, np.array(P), Rs, 1.6)), np.array(Rs)


def hung_clear(m, P, R, T, begin, end):
    """Whatever hangs from the left fist (the head, held by the hair) stays off the own legs and hips: the hand goes further out to the side and forward, early and softly."""
    n = len(P); out = np.zeros(n); on = (T >= begin) & (T <= end); R = np.array(R); g = np.exp(-.5 * (np.arange(-10, 11) / 4.) ** 2); g /= g.sum(); arm = ("LeftArm", "LeftForeArm", "LeftHand"); full = np.array([float(ease(begin - .05, begin + .3, t)) * (1 - float(ease(end + .1, end + .5, t))) for t in T])
    def posed(f, by_):
        r = R[f].copy(); X = m.fk(r, P[f, m.i["Hips"]]); side = X[m.i["LeftUpLeg"]] - X[m.i["RightUpLeg"]]; side = unit(side * [1, 1, 0]); ahead = np.cross(side, [0, 0, 1.]); ahead = ahead * np.sign(ahead @ (X[m.i["LeftToeBase"]] - X[m.i["LeftFoot"]]) + 1e-9)
        if by_ > .001: m.limb(r, X, arm, X[m.i["LeftHand"]] + unit(side * .8 + ahead * .5 + [0, 0, .35]) * by_); X = m.fk(r, P[f, m.i["Hips"]])
        return r, X
    for _ in range(5):
        deep = np.zeros(n)
        for f in np.where(on)[0]:
            X = posed(f, out[f])[1]; J = lambda k: X[m.i[k]]; h = palms(m, X, "Left"); deep[f] = max(0., inside(h - [0, 0, .06], h - [0, 0, .28], .12, [(J("LeftUpLeg"), J("LeftLeg"), .095), (J("RightUpLeg"), J("RightLeg"), .095), (J("Hips"), J("Spine1"), .16)]))
        if deep.max() < .005: break
        wide = np.array([deep[max(0, f - 8):f + 9].max() for f in range(n)]); out = np.minimum(out + np.convolve(np.pad(wide, 10, "edge"), g, "valid") * full * 1.15, .4)
    made = [posed(f, out[f]) for f in range(n)]; print("what hangs from the hand: %.0f cm out of the way of the own legs, %.1f cm left" % (out.max() * 100, deep.max() * 100)); return np.array([x[1] for x in made]), np.array([x[0] for x in made])


def build(name, made=None):
    """((the killer's man, joints, turns), (the other one's)): made(), with fluid arms (supple.py)."""
    (m, P, R), (V, vP, vR), short = made_(name, made); a = ACTS[name]; T = np.arange(len(P)) / FPS; near = lambda T, B, a_, b_, c, d: np.max([[float(ease(b - a_, b - b_, t)) * (1 - float(ease(b + c, b + d, t))) for t in T] for b in B], axis=0); ends = np.array([1 - float(ease(0, .25, t)) for t in T])
    left = a["hit"] if name == "slash1" else a["held"]; hold = np.array([float(ease(a["grab"] - .35, a["grab"] - .02, t)) * (1 - float(ease(left, left + .35, t))) for t in T])
    hits_ = np.array([striking(name, t)[2] for t in T]) if name == "slash1" else near(T, a["blows"], .14, .02, .03, .22); P, R = supple.supple(m, P, R, dict(Right=np.maximum(hits_, ends), Left=np.maximum(hold, ends)), on=supple.between_stances(T))
    if name == "slash1": P, R = hung_clear(m, P, R, T, a["hit"] + .2, a["held"])
    leans = {S: np.array([1 - float(ease(.07, .16, p[V.i[S + "Hand"]][2])) for p in vP]) for S in ("Left", "Right")}      # a hand on the ground stays there
    vP, vR = supple.supple(V, vP, vR, leans, seed=4, much=.8); return (m, P, R), (V, vP, vR), short


HELD_UP = dict(slash1=[(1.45, 4.8)], fists=[(.75, 1.5)])      # by the hair, by the arm: from when to when the killer carries the chest


def made_(name, made=None):
    """Both parts as recorded and put together, before the arms get their weight."""
    a = ACTS[name]; n = int(a["length"] * FPS) + 1; closed = fists(); nv = int(round((a["die"] + .2) * FPS)) + 1; V = [victim(name, f / FPS) for f in range(nv)]; vm = V[0][0]; vR = [v[1] for v in V]; vP = np.array([vm.fk(v[1], v[2]) for v in V]); vP = np.array(calm(vm, vP, vR, 1.6)); vP, vR = weight.settle(vm, vP, vR, HELD_UP.get(name, ())); vP = np.array(calm(vm, vP, vR, 1.6))
    if name == "axe1": m, P, R = chops(); T = np.arange(len(P)) / FPS; P, R = enliven(name, m, P, R, T, {}, None, ("Left", np.array([float(ease(.6, .85, t)) * (1 - float(ease(5.1, 5.4, t))) for t in T]))); R = list(R); P = np.array(calm(m, P, R, 1.6)); return (m, P, np.array(R)), (vm, vP, np.array(vR)), 0.
    if name == "fists": m, P, R = by_fists(); return (m, P, R), (vm, vP, np.array(vR)), 0.
    film = name in FILMED; m = filmed(name) if film else back_in(name, made or f"Kimodo_{name}_k"); slid = planted(m); R0_, H = m.R.copy(), m.P[:, m.i["Hips"]].copy(); n = min(n, len(R0_)); bend = np.zeros((n, 3)); g = np.exp(-.5 * (np.arange(-12, 13) / 4.) ** 2); g /= g.sum(); even = lambda x: np.array([np.convolve(np.pad(c, 12, "edge"), g, "valid") for c in x.T]).T; A, B = "Left", "Right"; T = np.arange(n) / FPS
    down = a.get("down", (1.0, 1.4)); up = a.get("up", (a["hit"] + .15, a["hit"] + .6)); kneels = np.array([float(ease(*down, t)) * (1 - float(ease(*up, t))) for t in T]); knee = knee_on(name)
    foot = np.array([m.P[f, m.i[B + "Foot"]] for f in range(n)]); aside = foot_kneeling(name); foot = foot + even((aside - foot) * kneels[:, None]); add = even(np.array([(knee - m.P[f, m.i[A + "Leg"]]) * kneels[f] for f in range(n)])); left = [marks(name, min(t, a["die"]))[0] for t in T]; Rs, P = None, None
    hold = np.array([float(ease(a["grab"] - .35, a["grab"] - .02, t)) * (1 - float(ease((a["hit"] if name == "slash1" else a["held"]), (a["hit"] if name == "slash1" else a["held"]) + .35, t))) for t in T])
    straight = sum(np.linalg.norm(m.H0[m.i["Left" + p]] - m.H0[m.i["Left" + q]]) for p, q in (("Arm", "ForeArm"), ("ForeArm", "Hand")))
    clear, over = np.zeros(n), np.zeros(n); off = {S: np.zeros(n) for S in ('Left', 'Right')}; wider = lambda x: even(np.array([x[max(0, f - 6):f + 7].max() for f in range(n)])[:, None])[:, 0]      # the weapon arm out of the own leg's way, the kneeling leg over theirs
    for go in range(6):
        Rs, P, need = [], [], np.zeros((n, 3)); deep, high = np.zeros(n), np.zeros(n); touch = {S: np.zeros(n) for S in off}
        for f, t in enumerate(T):
            r = R0_[f].copy(); hip = H[f] + add[f]; far = np.linalg.norm(bend[f])
            if far > 1e-4:
                for c in ("Spine", "Spine1", "Spine2"): m.turn(r, c, about(bend[f], np.degrees(far) / 3))
            X = m.fk(r, hip)
            if over[f] > .002: m.limb(r, X, (A + "UpLeg", A + "Leg", A + "Foot"), X[m.i[A + "Foot"]] + [0, 0, over[f]]); X = m.fk(r, hip)
            own = unit(X[m.i[B + "Leg"]] - (X[m.i[B + "UpLeg"]] + X[m.i[B + "Foot"]]) / 2); m.limb(r, X, (B + "UpLeg", B + "Leg", B + "Foot"), foot[f], pole=own * (1 - kneels[f]) + unit(OUT[name]) * kneels[f]); X = m.fk(r, hip)
            fist(m, r, "Right", closed); fist(m, r, "Left", closed); to, way, w = striking(name, t); w = landing(a, t) if film else w
            for S, free in (("Left", 1 - hold[f]), ("Right", 1 - w)):      # an idle hand keeps off the one on the ground
                if off[S][f] > .002: X = m.fk(r, hip); m.limb(r, X, (S + "Arm", S + "ForeArm", S + "Hand"), X[m.i[S + "Hand"]] + unit(np.array([0, -.35, 1.])) * off[S][f] * free)
            if clear[f] > .002: X = m.fk(r, hip); m.limb(r, X, ("RightArm", "RightForeArm", "RightHand"), X[m.i["RightHand"]] + unit(np.array([.25, -.9, .45])) * clear[f] * (1 - w))
            if w > .01:
                X = m.fk(r, hip); p = palms(m, X, "Right"); now = unit(X[m.i["RightHandIndex1"]] - X[m.i["RightHandPinky1"]]); poles = dict(Right=np.array([-.6, -.8, .1]) if name == 'slash1' else np.array([-1., -.2, .2]), Left=None)
                el = unit(X[m.i["RightForeArm"]] - (X[m.i["RightArm"]] + X[m.i["RightHand"]]) / 2) * (1 - w) + unit(poles["Right"]) * w; grip(m, r, hip, {"Right": p * (1 - w) + to * w}, unit(now * (1 - w) + way * w), closed, dict(Right=el, Left=el))
            if hold[f] > .01:
                X = m.fk(r, hip); pm = palms(m, X, "Left"); m.limb(r, X, ("LeftArm", "LeftForeArm", "LeftHand"), X[m.i["LeftHand"]] + (left[f] - pm) * hold[f]); X = m.fk(r, hip); need[f] = (left[f] - palms(m, X, "Left")) * hold[f]
                if film: v = X[m.i["LeftHand"]] - X[m.i["LeftArm"]]; need[f] += unit(v) * max(0., np.linalg.norm(v) - LEANT * straight) * hold[f]
            X = m.fk(r, hip); Rs.append(r); P.append(X); J = lambda k: X[m.i[k]]; own = [(J(S + "UpLeg"), J(S + "Leg"), .075) for S in ("Left", "Right")] + [(J(S + "Leg"), J(S + "Foot"), .05) for S in ("Left", "Right")]; h = palms(m, X, "Right"); across = unit(J("RightHandIndex1") - J("RightHandPinky1"))
            deep[f] = max(inside(J("RightForeArm"), J("RightHand"), .045, own), inside(h, h + across * a["reach"] * 1.4, .015, own) if a["reach"] else 0.) * (w < .5)
            Y = lambda k: vP[min(f, nv - 1)][vm.i[k]]; theirs = [(Y("Hips"), Y("Spine2"), .13)] + [(Y(S + "UpLeg"), Y(S + "Leg"), .07) for S in ("Left", "Right")]; low = J(A + "Leg") * .6 + J(A + "Foot") * .4; arms = [(Y(q + "Arm"), Y(q + "ForeArm"), .05) for q in off]
            for S in off: touch[S][f] = max(inside(J(S + "ForeArm"), J(S + "Hand"), .05, theirs[:1] + [(Y("Spine2"), Y("Head"), .11)] + arms + (own if film and S == "Left" else [])), 0) * ((hold[f] if S == "Left" else w) < .5)
            high[f] = max(inside(low, J(A + "Foot"), .045, theirs), inside(J(A + "Foot"), J(A + "ToeBase"), .045, theirs))
        if go == 5: break
        for S in off: off[S] = np.minimum(off[S] + wider(touch[S]) * 1.1, .25)
        clear, over = np.minimum(clear + wider(np.maximum(deep, 0)), .3), np.minimum(over + wider(np.maximum(high, 0)) * 1.1, np.array([.4 - .27 * film * float(ease(up[0] - .25, up[0] + .2, t)) for t in T]))
        step = even(need)
        for f in range(n): arm = P[f][m.i["LeftArm"]] - P[f][m.i["Spine"]]; bend[f] += np.cross(arm, step[f]) / (arm @ arm) * .9
    P, Rs = enliven(name, m, P, Rs, T, dict(Left=hold), (A, kneels), film=film); Rs = list(Rs)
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
