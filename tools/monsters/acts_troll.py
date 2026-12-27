"""What the troll does with its body (docs/design/troll.md): two tons on short legs. Its hips swing out over the foot it stands on, its arms come after,
its head stays where it was looking; in a hurry it goes down on its knuckles and gallops. As acts.py; what hangs on it swings by itself (swing.py)."""
import math

import numpy as np

from rig import Act, rot

TAU = 2 * math.pi
key = jerk = None                                         # acts.py's, given by it
SIDES = (("L", 1), ("R", -1))
# where in a round of steps its left foot comes down, walking and at a run: moves.py --phase finds it
DOWN = (0.0, 0.0)


def bump(t, a, b, c, d):
    return key(t, (a, 0), (b, 1), (c, 1), (d, 0)) if a < t < d else 0.0


def face(a, t, jaw=0.0, brow=0.0, blink=0.0, wide=0.0, sniff=0.0, look=(0.0, 0.0), tongue=0.0):
    """jaw: degrees open; brow: 1 a scowl, -1 raised; look: where its eyes go, degrees to its left and up."""
    at = a.rig.at
    a.turn("Jaw", "X", jaw)
    a.T[at["Brow"]] += np.array((0, -0.006, -0.012)) * brow
    for s in "LR":
        a.turn(f"Eye{s}", "Z", look[0]), a.turn(f"Eye{s}", "X", -look[1])
        a.turn(f"LidU{s}", "X", 40 * blink - 14 * wide + 7 * max(brow, 0) - 0.5 * look[1]), a.turn(f"LidD{s}", "X", -(16 * blink - 5 * wide + 7 * max(brow, 0)))
    a.turn("Nose", "X", -5 * sniff)
    a.turn("Tongue1", "X", tongue), a.turn("Tongue2", "X", 1.4 * tongue + 3 * math.sin(TAU * t / 1.3) * min(1, jaw / 15))


def ears(a, back=0.0, flick=0.0, side=0):
    """back: 1 laid flat with rage, -1 pricked."""
    for s, k in SIDES:
        q = flick if (side == 0 or side == k) else 0
        a.turn(f"Ear{s}a", "Z", k * (30 * back + 24 * q)), a.turn(f"Ear{s}a", "Y", k * (8 * back - 10 * q)), a.turn(f"Ear{s}b", "Z", k * (14 * back + 30 * q))


def blinks(t, round_, *at):
    return max((max(0.0, 1 - abs(((t - q + round_ / 2) % round_) - round_ / 2) / 0.11) for q in at), default=0.0) ** 0.7


def spine(a, ahead=0.0, turn=0.0, lean=0.0):
    """Bends through its back, each joint its share: degrees ahead, to its left about the upright, and over on its left."""
    for b, k in (("Spine1", 0.30), ("Spine2", 0.35), ("Chest", 0.35)):
        a.turn(b, "X", ahead * k), a.turn(b, "Z", turn * k), a.turn(b, "Y", lean * k)


def head(a, up=0.0, turn=0.0, lean=0.0):
    for b, k in (("Neck", 0.5), ("Head", 0.5)):
        a.turn(b, "X", -up * k), a.turn(b, "Z", turn * k), a.turn(b, "Y", lean * k)


def lungs(a, b, much=1.0):
    """One breath, b from -1 to 1: chest and shoulders up, the belly out ahead of them."""
    a.T[a.rig.at["Chest"]] += np.array((0, -0.010, 0.016)) * b * much
    a.turn("Belly", "X", -2.6 * b * much)
    a.T[a.rig.at["Belly"]] += np.array((0, -0.022, 0.0)) * b * much
    for s, k in SIDES:
        a.T[a.rig.at[f"Shoulder{s}"]] += np.array((k * 0.004, 0, 0.018)) * b * much


def hand(rig, s):
    return rig.head[rig.at[f"Arm{s}_Hand"]]


def idle(rig, t):
    """It stands like something parked, weight on one leg and then on the other; something itches; something smells."""
    R = 10.0
    a = Act(rig)
    b = math.sin(TAU * t / 2.5)
    t = t % R
    w = key(t, (0, -0.4), (1.6, 1), (4.3, 0.8), (6.0, -1), (9.0, -0.8), (R, -0.4))
    a.body(left=0.055 * w, up=-0.02 - 0.012 * abs(w), roll=2.6 * w)
    spine(a, 1.5 + 1.2 * math.sin(TAU * t / 5), -3.0 * w, -4.5 * w)
    lungs(a, b)
    sn = bump(t, 6.3, 6.9, 8.0, 8.6)                         # it has smelt you
    scr = bump(t, 1.7, 2.3, 4.5, 5.2)
    puff = max(0.0, math.sin(TAU * t / 0.36)) * sn
    head(a, up=20 * sn + 1.5 * b - 9 * scr, turn=key(t, (0, 6), (1.2, 14), (2.2, -14), (4.6, -12), (6.4, 4), (7.0, -18), (7.7, 16), (8.6, 12), (R, 6)), lean=3 * w - 8 * scr)
    face(a, t, jaw=2.5 + 2.0 * b + 8 * bump(t, 2.3, 2.8, 3.9, 4.5) + 4 * sn, brow=0.3 * sn - 0.7 * scr, blink=blinks(t, R, 1.1, 1.32, 5.5, 9.2), sniff=2.2 * puff - 1.0 * sn, look=(jerk(t, 1.25, 3, 8) * 13, jerk(t, 2.5, 5, 4) * 6), tongue=-5 * scr)
    ears(a, -0.5 * sn, blinks(t, R, 3.3, 3.55, 8.9), 1), ears(a, 0, blinks(t, R, 5.9, 0.6), -1)
    for s, k in SIDES:
        a.turn(f"Arm{s}_Upper", "X", 2.0 * math.sin(TAU * t / 5 - 0.6 * k)), a.turn(f"Arm{s}_Upper", "Y", -k * 1.2 * b), a.turn(f"Arm{s}_Fore", "X", -3 - 2 * math.sin(TAU * t / 5 - 1.2 * k))
    rake = math.sin(TAU * (t - 2.3) / 0.42) * bump(t, 2.3, 2.5, 4.2, 4.5)       # its right hand goes up under the belly's side and rakes
    a.own["ArmR"] = (scr, np.array((-0.66, -0.60 - 0.03 * rake, 1.66 + 0.085 * rake)), rot("Z", 62) @ rot("X", -48), 0.25 + 0.25 * rake)
    return a


def go(rig, u, fast):
    a = Act(rig)
    down = DOWN[0] * (1 - fast) + DOWN[1] * fast
    p = TAU * (u - down)                                     # 0: its left foot lands. Weight is over the left at a quarter round
    w, slow = math.sin(p), 1 - fast
    over = math.sin(p - 0.25)
    drop = math.cos(2 * p - 0.55)                            # lowest just after a foot has landed
    # ---- on two legs ----
    a.body(left=0.105 * over * slow, up=(-0.085 - 0.04 * drop) * slow, roll=6.5 * over * slow, yaw=-7 * math.cos(p) * slow, pitch=-3 * slow)
    spine(a, (6 + 2.5 * drop) * slow, 15 * math.cos(p - 0.2) * slow, -9.5 * over * slow)
    head(a, up=(5 + 3.0 * math.cos(2 * p - 1.2)) * slow, turn=-8 * math.cos(p - 0.2) * slow, lean=4.5 * over * slow)
    for s, k in SIDES:                                       # each arm goes with the other leg, late, the forearm later
        c = k * math.cos(p - 0.45)
        a.turn(f"Arm{s}_Upper", "X", (25 * c - 5) * slow), a.turn(f"Arm{s}_Upper", "Y", -k * (3 + 3 * abs(over)) * slow), a.turn(f"Arm{s}_Fore", "X", (15 * k * math.cos(p - 1.15) - 15) * slow), a.turn(f"Arm{s}_Hand", "X", 11 * k * math.cos(p - 1.8) * slow)
        a.turn(f"Shoulder{s}", "Y", k * 3 * drop * slow)
    # ---- on four: it throws itself on its fists and pulls the legs through under it ----
    if fast > 0:
        a.body(up=(-0.30 + 0.085 * math.sin(2 * p + 0.5)) * fast, ahead=0.10 * fast, pitch=(-33 + 5.5 * math.sin(2 * p - 0.4)) * fast, roll=3.0 * over * fast, yaw=-6 * math.cos(p) * fast)
        spine(a, (9 + 7 * math.sin(2 * p + 1.4)) * fast, 12 * math.cos(p) * fast, -4 * over * fast)
        head(a, up=(47 - 6 * math.sin(2 * p - 0.9)) * fast, turn=-5 * math.cos(p) * fast)
        for s, k in SIDES:
            q = (u - down + (0.5 if k > 0 else 0.0) - 0.04) % 1.0      # its fist lands with the other foot, a moment after it
            duty, reach = 0.40, rig.rules["run"] * ROUND * 0.40 / 2
            if q < duty:
                y, z = -1.62 - reach + 2 * reach * (q / duty), 0.0
            else:
                h = (q - duty) / (1 - duty)
                e = h * h * (3 - 2 * h)
                y, z = -1.62 + reach - 2 * reach * e, 0.46 * math.sin(math.pi * h) ** 0.8
            swing = math.sin(math.pi * max(0.0, (q - duty) / (1 - duty)))
            a.own[f"Arm{s}"] = (fast, np.array((k * (0.74 + 0.16 * swing), y, 0.315 + z)), rot("X", -14 + 44 * (q / duty if q < duty else 1 - (q - duty) / (1 - duty)) + 40 * swing), 0.95 - 0.5 * swing)
    lungs(a, math.cos(2 * p), 0.8 + 0.5 * fast)
    face(a, u * 2, jaw=4 + 2 * drop + (15 + 5 * math.sin(2 * p)) * fast, brow=0.4 + 0.6 * fast, look=(3 * math.sin(p), 0), tongue=-6 * fast)
    ears(a, 0.15 + 0.75 * fast)
    return a


ROUND = 0.65                                              # seconds one round of its gallop takes: moves.py says it


def swipe(rig, t, side):
    """An arm like a felled tree comes round, from behind its own shoulder to across the other knee. Lands at 0.36 s, 1.25 long."""
    a = Act(rig)
    k, n = (1, "ArmL") if side == "L" else (-1, "ArmR")
    o = "R" if side == "L" else "L"
    h = hand(rig, side)
    m = key(t, (0, 0), (0.10, 1), (0.82, 1), (1.25, 0))
    spot = key(t, (0, h), (0.12, (k * 1.55, 0.05, 1.45)), (0.24, (k * 1.75, 0.45, 2.10)), (0.31, (k * 1.55, -1.00, 1.60)), (0.36, (k * 0.62, -1.80, 1.12)), (0.42, (-k * 0.35, -1.62, 0.95)), (0.56, (-k * 0.62, -1.18, 1.10)), (0.80, (-k * 0.10, -1.15, 1.05)), (1.25, h))
    a.own[n] = (m, spot, rot("Z", k * key(t, (0, 0), (0.24, 75), (0.36, -10), (0.48, -75), (0.8, -40), (1.25, 0))) @ rot("X", key(t, (0, 0), (0.24, -40), (0.36, -62), (0.8, -35), (1.25, 0))), key(t, (0, 0), (0.24, -0.5), (0.36, 0.15), (0.5, 0.6), (1.25, 0)))
    way = k * key(t, (0, 0), (0.22, 1), (0.37, -0.85), (0.50, -1.1), (0.80, -0.7), (1.25, 0))
    hips = k * key(t, (0, 0), (0.17, 1), (0.31, -0.8), (0.50, -0.9), (1.25, 0))      # hips first, then the back, then the arm
    a.body(ahead=key(t, (0, 0), (0.18, -0.10), (0.36, 0.20), (0.6, 0.16), (1.25, 0)), left=-0.10 * way, up=key(t, (0, 0), (0.20, -0.05), (0.36, -0.14), (0.7, -0.08), (1.25, 0)), yaw=13 * hips, roll=-4 * way, pitch=key(t, (0, 0), (0.2, 2), (0.37, -7), (1.25, 0)))
    spine(a, key(t, (0, 0), (0.2, -4), (0.37, 16), (0.6, 13), (1.25, 0)), 42 * way, -7 * way)
    head(a, up=key(t, (0, 0), (0.2, 3), (0.37, 10), (1.25, 0)), turn=-34 * way)
    a.turn(f"Arm{o}_Upper", "X", key(t, (0, 0), (0.24, -20), (0.42, 32), (0.7, 20), (1.25, 0))), a.turn(f"Arm{o}_Upper", "Y", k * key(t, (0, 0), (0.24, 8), (0.42, 24), (1.25, 0))), a.turn(f"Arm{o}_Fore", "X", key(t, (0, 0), (0.42, -30), (1.25, 0)))
    face(a, t, jaw=key(t, (0, 0), (0.2, 8), (0.36, 24), (0.6, 14), (1.25, 0)), brow=key(t, (0, 0), (0.15, 1), (0.9, 1), (1.25, 0)))
    ears(a, key(t, (0, 0), (0.15, 0.9), (0.9, 0.8), (1.25, 0)))
    return a


def smash(rig, t):
    """Up on its toes with both fists over its head, and then all of it comes down. Lands at 0.50 s, 1.7 long."""
    a = Act(rig)
    m = key(t, (0, 0), (0.12, 1), (1.05, 1), (1.7, 0))
    for s, k in SIDES:
        h = hand(rig, s)
        spot = key(t, (0, h), (0.14, (k * 0.80, -1.00, 1.55)), (0.26, (k * 0.55, -0.95, 3.05)), (0.36, (k * 0.32, -0.25, 3.75)), (0.42, (k * 0.28, -1.10, 3.45)), (0.47, (k * 0.25, -1.95, 1.70)), (0.50, (k * 0.24, -1.80, 0.42)), (0.60, (k * 0.25, -1.76, 0.40)), (0.95, (k * 0.45, -1.45, 0.55)), (1.7, h))
        a.own["Arm" + s] = (m, spot, rot("Z", -k * key(t, (0, 0), (0.3, 25), (0.95, 20), (1.7, 0))) @ rot("X", key(t, (0, 0), (0.24, -95), (0.37, -190), (0.44, -120), (0.50, -28), (0.95, -20), (1.7, 0))), key(t, (0, 0), (0.25, 0.95), (0.75, 0.95), (1.7, 0)))
        a.turn(f"Shoulder{s}", "Y", -k * key(t, (0, 0), (0.34, 24), (0.50, -8), (1.7, 0)))
    a.body(ahead=key(t, (0, 0), (0.16, -0.06), (0.36, -0.18), (0.50, 0.24), (0.9, 0.20), (1.7, 0)), up=key(t, (0, 0), (0.15, -0.16), (0.36, 0.07), (0.51, -0.36), (0.60, -0.31), (0.9, -0.27), (1.7, 0)), pitch=key(t, (0, 0), (0.15, -4), (0.36, 9), (0.51, -26), (0.9, -21), (1.7, 0)))
    spine(a, key(t, (0, 0), (0.15, 8), (0.37, -26), (0.51, 36), (0.60, 31), (0.9, 26), (1.7, 0)))
    head(a, up=key(t, (0, 0), (0.15, -6), (0.36, 4), (0.51, 40), (0.9, 34), (1.7, 0)))
    face(a, t, jaw=key(t, (0, 0), (0.30, 30), (0.45, 34), (0.55, 8), (1.0, 14), (1.7, 0)), brow=key(t, (0, 0), (0.2, 1), (1.1, 1), (1.7, 0)), wide=key(t, (0, 0), (0.3, 0.8), (0.5, 0), (1.7, 0)))
    ears(a, key(t, (0, 0), (0.25, 1), (1.0, 0.7), (1.7, 0)))
    return a


def grab(rig, t):
    """It takes you by the middle, has a look, roars in your face and throws you away. Shuts at 0.40 s, lets go at 2.30, 3.1 long."""
    a = Act(rig)
    h = hand(rig, "R")
    m = key(t, (0, 0), (0.10, 1), (2.6, 1), (3.1, 0))
    q = bump(t, 1.15, 1.3, 1.75, 1.9) * math.sin(TAU * 5.5 * t)
    spot = key(t, (0, h), (0.18, (-1.15, -0.45, 1.25)), (0.32, (-0.62, -1.72, 1.15)), (0.42, (-0.42, -1.72, 1.12)), (0.75, (-0.62, -1.55, 1.95)), (1.05, (-0.36, -1.58, 2.42)), (1.80, (-0.38, -1.60, 2.40)), (2.10, (-1.45, 0.25, 2.55)), (2.22, (-1.30, -0.75, 3.05)), (2.30, (-0.70, -1.75, 2.45)), (2.42, (0.10, -1.65, 1.35)), (2.6, (0.05, -1.35, 1.10)), (3.1, h)) + np.array((0.05, 0.03, 0.02)) * q
    a.own["ArmR"] = (m, spot, rot("Z", key(t, (0, 0), (0.18, -20), (0.42, 15), (1.05, 40), (1.8, 40), (2.10, -50), (2.30, 10), (2.45, 60), (3.1, 0))) @ rot("X", key(t, (0, 0), (0.18, -20), (0.36, -80), (1.05, -88), (1.8, -88), (2.1, -150), (2.3, -90), (2.45, -50), (3.1, 0))), key(t, (0, 0), (0.30, -0.8), (0.42, 0.62), (2.24, 0.62), (2.34, -0.7), (2.7, 0), (3.1, 0)))
    a.body(ahead=key(t, (0, 0), (0.18, -0.06), (0.40, 0.20), (0.9, 0), (1.8, 0), (2.1, -0.14), (2.32, 0.22), (3.1, 0)), up=key(t, (0, 0), (0.38, -0.20), (0.9, 0.0), (1.8, 0.0), (2.1, -0.06), (2.34, -0.14), (3.1, 0)), yaw=key(t, (0, 0), (0.18, -6), (0.40, 9), (0.95, 2), (1.8, 2), (2.08, -15), (2.34, 17), (3.1, 0)), pitch=key(t, (0, 0), (0.4, -8), (0.95, 1), (1.8, 1), (2.1, 4), (2.34, -9), (3.1, 0)))
    spine(a, key(t, (0, 0), (0.4, 19), (0.95, -3), (1.25, -7), (1.45, 5), (1.8, 3), (2.1, -8), (2.34, 22), (3.1, 0)), key(t, (0, 0), (0.18, -18), (0.4, 22), (0.95, 6), (1.8, 6), (2.08, -42), (2.34, 40), (2.6, 34), (3.1, 0)))
    head(a, up=key(t, (0, 0), (0.4, 8), (0.95, -2), (1.22, 14), (1.42, -8), (1.8, -4), (2.34, 14), (3.1, 0)), turn=key(t, (0, 0), (0.4, -14), (0.95, -10), (1.8, -10), (2.08, 26), (2.34, -30), (3.1, 0)) + 2.5 * q, lean=key(t, (0, 0), (0.7, 0), (0.95, 13), (1.2, -4), (1.8, 0), (3.1, 0)))
    face(a, t, jaw=key(t, (0, 0), (0.3, 14), (0.6, 4), (1.05, 6), (1.25, 42), (1.75, 40), (1.95, 8), (2.3, 26), (2.7, 8), (3.1, 0)) + 2 * q, brow=key(t, (0, 0), (0.25, 1), (0.8, -1), (1.05, -0.8), (1.2, 1), (2.6, 1), (3.1, 0)), sniff=max(0.0, math.sin(TAU * t / 0.2)) * bump(t, 0.65, 0.75, 1.0, 1.1) * 2, tongue=-10 * bump(t, 1.1, 1.25, 1.75, 1.9), wide=bump(t, 0.6, 0.8, 1.7, 1.9))
    ears(a, key(t, (0, 0), (0.7, -0.6), (1.05, -0.5), (1.2, 1), (2.6, 0.8), (3.1, 0)))
    a.turn("ArmL_Upper", "Y", key(t, (0, 0), (0.4, 14), (1.25, 24), (1.8, 20), (2.1, 34), (2.4, 10), (3.1, 0))), a.turn("ArmL_Upper", "X", key(t, (0, 0), (0.4, 22), (1.25, 12), (2.1, -26), (2.4, 28), (3.1, 0))), a.turn("ArmL_Fore", "X", key(t, (0, 0), (0.4, -26), (1.25, -44), (2.1, -14), (2.4, -34), (3.1, 0)))
    return a


def hit(rig, t):
    a = Act(rig)
    k = key(t, (0, 0), (0.07, 1), (0.20, -0.25), (0.34, 0.12), (0.5, 0))
    a.body(ahead=-0.07 * k, up=-0.03 * abs(k), pitch=2.5 * k, roll=2 * k)
    spine(a, -7 * k, 9 * k, 3 * k), head(a, up=-7 * k, turn=16 * k, lean=-9 * k)
    face(a, t, jaw=16 * abs(k), brow=k, blink=max(0.0, k)), ears(a, 0.8 * max(0.0, k))
    for s, q in SIDES:
        a.turn(f"Arm{s}_Upper", "X", -14 * k), a.turn(f"Arm{s}_Upper", "Y", -q * 8 * k), a.turn(f"Arm{s}_Fore", "X", -12 * k)
    return a


def roar(rig, t):
    """It fills itself, beats the ground twice, and lets it out with its arms wide."""
    a = Act(rig)
    fill, out = bump(t, 0.05, 0.55, 0.95, 1.15), bump(t, 1.05, 1.25, 2.25, 2.8)
    b1, b2 = (key(t, (0, 0), (q - 0.20, 0), (q - 0.09, 1), (q, 0), (q + 0.01, 0), (3, 0)) for q in (0.62, 0.92))
    down = bump(t, 0.12, 0.40, 0.96, 1.22)
    shake = math.sin(TAU * 7 * t) * out
    for (s, k), lift in zip(SIDES, (b1, b2)):
        h = hand(rig, s)
        low = np.array((k * 0.62, -1.30, 0.57 + 0.75 * lift))
        wide = np.array((k * 2.10, -0.20, 1.85 + 0.03 * k * shake))
        much = max(down, out)
        a.own["Arm" + s] = (much, (low * down + wide * out) / max(down + out, 1e-6), rot("Z", k * (12 * down + 40 * out)) @ rot("X", -20 * down - 48 * out), 0.95 * down - 0.55 * out)
        a.turn(f"Shoulder{s}", "Y", -k * 9 * out)
    a.body(ahead=0.10 * down + 0.05 * out, up=-0.24 * down - 0.09 * out, pitch=-17 * down - 1 * out, roll=0.9 * shake)
    spine(a, 26 * down - 8 * bump(t, 1.0, 1.18, 1.30, 1.6) + 6 * out, 0, 1.5 * shake)
    head(a, up=20 * down + 15 * out + 1.4 * shake, turn=key(t, (0, 0), (1.2, 0), (1.5, 13), (2.0, -13), (2.5, 0), (3.0, 0)), lean=2.0 * shake)
    lungs(a, 2.2 * fill - 1.2 * out)
    face(a, t, jaw=8 * down + 47 * out + 1.5 * shake, brow=1.0 * max(down, out), wide=0.7 * out, tongue=-13 * out + 3 * shake)
    ears(a, 0.9 * max(down, out), 0.25 * shake)
    return a


def die(rig, t):
    """The head goes first, then the knees; it sits a moment on its heels with nobody at home, and comes over on its face."""
    a = Act(rig)
    kneel = key(t, (0, 0), (0.25, 0.05), (0.85, 1), (3.4, 1))
    fall = key(t, (0, 0), (1.10, 0), (1.45, 0.13), (1.86, 1), (1.96, 0.972), (2.08, 1), (3.4, 1))
    loll = key(t, (0, 0), (0.2, 1), (0.6, 0.7), (1.0, 1), (3.4, 1))
    a.body(up=-0.60 * kneel + 0.10 * fall, ahead=0.16 * kneel + 0.42 * fall, pitch=5 * bump(t, 0.1, 0.3, 0.6, 0.9) - 8 * kneel - 70 * fall, roll=key(t, (0, 0), (0.4, 4), (0.9, -3), (1.86, 5), (3.4, 5)))
    spine(a, 8 * kneel - 6 * fall, key(t, (0, 0), (0.5, 9), (1.1, -6), (1.86, 8), (3.4, 8)), 3 * kneel)
    head(a, up=-20 * loll * (1 - fall) + 38 * fall, turn=key(t, (0, 0), (0.4, -14), (1.1, 12), (1.86, 40), (3.4, 42)), lean=9 * loll * (1 - fall))
    for i, (s, k) in enumerate(SIDES):
        h = rig.head[rig.at[f"{s}_Hand"]]
        back = np.array((k * (0.50 + 0.06 * fall), 0.66 + 0.30 * fall, 0.20))
        q = key(t, (0, 0), (0.30 + 0.12 * i, 0), (0.82 + 0.10 * i, 1), (3.4, 1))
        a.own[s] = (q, h * (1 - q) + back * q, rot("X", 78 * q + 6 * fall), 0.2 * q)
        g = hand(rig, s)
        a.own["Arm" + s] = (key(t, (0, 0), (0.45, 0), (0.8, 1), (3.4, 1)), key(t, (0, g), (0.45, g), (0.9, (k * 1.08, -0.55, 0.98)), (1.3, (k * 1.15, -0.75, 1.0)), (1.86, (k * (1.05 + 0.12 * i), -1.75 + 0.35 * i, 0.16)), (3.4, (k * (1.05 + 0.12 * i), -1.80 + 0.35 * i, 0.15))), rot("Z", k * 14) @ rot("X", -70), 0.35)
        a.turn(f"Arm{s}_Upper", "X", -16 * bump(t, 0.05, 0.25, 0.5, 0.9) + 8 * kneel), a.turn(f"Arm{s}_Fore", "X", -14 * kneel * (1 - fall))
    face(a, t, jaw=key(t, (0, 0), (0.3, 24), (0.9, 12), (1.86, 5), (3.4, 8)), brow=key(t, (0, 0), (0.2, 1), (0.8, -0.8), (3.4, -0.3)), blink=key(t, (0, 0), (0.15, 0.8), (0.4, 0.1), (1.2, 0.35), (2.0, 0.8), (2.6, 0.62), (3.4, 0.62)), look=(0, 14 * kneel))
    ears(a, key(t, (0, 0), (0.3, 0.8), (1.2, 0.3), (3.4, 0.35)))
    a.lies = t > 1.7
    return a


CLIPS = {"Troll": {"Idle": (idle, 10.0), "Attack": (lambda r, t: swipe(r, t, "R"), 1.25, 0.36), "AttackL": (lambda r, t: swipe(r, t, "L"), 1.25, 0.36), "AttackBite": (smash, 1.7, 0.50), "AttackGrab": (grab, 3.1), "Hit": (hit, 0.5), "Roar": (roar, 3.0), "Death": (die, 3.4)}}
GO = {"Troll": go}
