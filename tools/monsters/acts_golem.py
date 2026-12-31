"""What golems, the walking tree and the three elementals do with their bodies (docs/design/golems.md). As acts.py. All of them are quick: a blow lands
within a third of a second, whatever it weighs. What differs is what they are made of. Stones follow one another and settle, a cask rolls on its hoops,
iron moves in strokes with a stop at each end, clay gives and stretches, ice lurches and holds, a tree's crown comes last, and the glass one is not
where it was."""
import math

import numpy as np

from rig import Act, rot

TAU = 2 * math.pi
key = jerk = None                                         # acts.py's, given by it
SPINE = {"Tor": ("Chest",), "Hogshead": ("Chest",), "Firebox": ("Chest",), "Slip": ("Belly", "Chest"), "OldGrowth": ("Trunk1", "Trunk2"), "Calving": ("Chest",), "Fulgurite": ("Belly", "Chest")}
HEAD = {"OldGrowth": "Crown"}


def spine(a, x=0.0, y=0.0, z=0.0):
    """Its back: x bent forward, y over to its left, z turned to its left, shared out over what it has of one."""
    bones = SPINE[a.rig.who]
    for b in bones:
        a.turn(b, "X", x / len(bones)), a.turn(b, "Y", y / len(bones)), a.turn(b, "Z", z / len(bones))


def head(a, x=0.0, y=0.0, z=0.0):
    b = HEAD.get(a.rig.who, "Head")
    a.turn(b, "X", x), a.turn(b, "Y", y), a.turn(b, "Z", z)


def hand(rig, side):
    return rig.head[rig.at[f"Arm{side}_Hand"]].copy()


def big(rig):
    """How big it is beside the Tor: places are given for that one."""
    return {"OldGrowth": 2.0, "Calving": 0.92}.get(rig.who) or hand(rig, "L")[2] / 0.98


def send(a, side, much, spot, lie=(0, 0, 0), grip=0.0):
    """An arm to a place; `lie`: how its hand is turned, x, y, z."""
    a.own["Arm" + side] = (much, spot, rot("Z", lie[2]) @ rot("Y", lie[1]) @ rot("X", lie[0]), grip)


def swing(a, side, x=0.0, y=0.0, fore=0.0):
    """An arm from the shoulder: x forward, y out, `fore` bent up at the elbow."""
    k = 1 if side == "L" else -1
    a.turn(f"Arm{side}_Upper", "X", -x), a.turn(f"Arm{side}_Upper", "Y", -k * y), a.turn(f"Arm{side}_Fore", "X", -fore)


def fingers(a, side, deg):
    for i in range(5):
        for q, k in (("a", 1.0), ("b", 0.8)):
            n = f"Arm{side}_F{i}{q}"
            if n in a.rig.at:
                j = a.rig.at[n]
                w = a.rig.head[a.rig.at[f"Arm{side}_Hand"]]
                axis = np.cross(a.rig.tail[j] - a.rig.head[j], w + (0, -0.02, -0.45) - a.rig.head[j])
                if np.linalg.norm(axis) > 1e-6:
                    a.turn(n, axis, deg * k)


def boughs(a, t, much=1.0, period=4.0, ahead=0.0, left=0.0):
    """The tree's crown: each bough on its own round, its tip behind it."""
    for i in range(9):
        ph = TAU * t / period + i * 2.1
        for part, amp, late in (("a", 1.8, 0.0), ("b", 3.4, 0.8)):
            a.turn(f"Bough{i}{part}", "X", much * amp * math.sin(ph - late) + ahead), a.turn(f"Bough{i}{part}", "Y", much * amp * math.sin(ph * 2 - late + i) + left)


# ---------------------------------------------------------------- standing about
def tor_idle(rig, t):
    """It leans from one leg to the other as a wall does, and every stone finds its bed again a moment after the one under it."""
    a = Act(rig)
    lag = lambda d: math.sin(TAU * (t - d) / 6)
    a.body(left=0.030 * lag(0), roll=0.8 * lag(0), up=0.006 * math.sin(TAU * t / 3))
    spine(a, 0.8 * math.sin(TAU * t / 3 - 0.6), 1.1 * lag(0.25), 1.4 * lag(0.4))
    head(a, 3 * jerk(t, 1.5, 3, 4), 0, 16 * jerk(t, 1.5, 1, 4))
    for s, k in (("L", 1), ("R", -1)):
        swing(a, s, 2.0 * lag(0.55), 1.0 * k * lag(0.5), 2.5 * lag(0.7))
    fingers(a, "R", 9 + 9 * jerk(t, 1.0, 6, 6))
    return a


def hog_idle(rig, t):
    """What is left in it goes round and round, and it follows with the belly."""
    a = Act(rig)
    s, c = math.sin(TAU * t / 3), math.cos(TAU * t / 3)
    a.body(left=0.045 * s, ahead=0.030 * c, roll=2.6 * s, pitch=1.6 * c)
    spine(a, -2.4 * math.cos(TAU * t / 3 - 0.7), 3.6 * math.sin(TAU * t / 3 - 0.7), 3 * math.sin(TAU * t / 6))
    head(a, 6 * jerk(t, 0.75, 5, 8), 14 * jerk(t, 1.0, 2, 6), 20 * jerk(t, 1.5, 4, 4))
    for q, k in (("L", 0.0), ("R", 1.6)):
        swing(a, q, 6 * math.sin(TAU * t / 3 - 1.2 - k), 2, 5 * math.sin(TAU * t / 3 - 1.7 - k))
    fingers(a, "R", 12 + 10 * math.sin(TAU * t / 1.5))
    return a


def iron_idle(rig, t):
    """The bellows. Everything else ticks as it cools: a turn of the head, a stop; a finger, a stop."""
    a = Act(rig)
    draw = 0.5 - 0.5 * math.cos(TAU * t / 2)
    a.body(up=-0.012 + 0.024 * draw)
    spine(a, 1.2 - 2.8 * draw, 0, 3 * jerk(t, 1.5, 8, 4))
    head(a, 5 * jerk(t, 1.0, 2, 6), 0, 24 * jerk(t, 0.75, 3, 8))
    for s, k in (("L", 3), ("R", 5)):
        swing(a, s, 1 + 2 * jerk(t, 1.0, k, 6), 1.5 * draw, 5 * jerk(t, 0.75, k + 4, 8))
    fingers(a, "R", 16 + 16 * jerk(t, 0.5, 9, 12))
    return a


def slip_idle(rig, t):
    """It sags, and pulls itself up again before it has sagged too far."""
    a = Act(rig)
    sag = 0.5 - 0.5 * math.cos(TAU * t / 6)
    pull = math.sin(TAU * t / 3 - 0.5)
    a.body(up=-0.045 * sag, roll=1.4 * math.sin(TAU * t / 6))
    a.turn("Belly", "X", 3.5 * sag), a.turn("Chest", "X", 2.0 * sag + 0.8 * pull), a.turn("Neck", "X", 5 * sag), a.turn("Neck", "Y", 5 * math.sin(TAU * t / 6 + 1))
    head(a, -4 * sag, 7 * math.sin(TAU * t / 6 + 0.6), 14 * jerk(t, 2.0, 4, 3))
    for q, k in (("L", 0.0), ("R", 1.9)):
        swing(a, q, 4 + 5 * math.sin(TAU * t / 6 - k), 2 * sag, 7 * math.sin(TAU * t / 3 - k))
        a.T[rig.at[f"Arm{q}_Hand"]] += np.array((0, 0, -0.05)) * sag          # and its hands are lower than they were
        fingers(a, q, 9 * math.sin(TAU * t / 3 - k))
    return a


def tree_idle(rig, t):
    """A tree, unless one looks at its hands."""
    a = Act(rig)
    b = math.sin(TAU * t / 6)
    boughs(a, t, 1.0, 6.0)
    a.body(roll=0.5 * b)
    a.turn("Trunk1", "Y", 0.8 * b), a.turn("Trunk2", "Y", 1.0 * math.sin(TAU * t / 6 - 0.9)), a.turn("Trunk2", "Z", 3 * math.sin(TAU * t / 6 + 0.4)), a.turn("Jaw", "X", 1.5 + 1.5 * math.sin(TAU * t / 3))
    for q, k in (("L", 0.0), ("R", 2.0)):
        swing(a, q, 3 * math.sin(TAU * t / 6 + k), 1.5 * math.sin(TAU * t / 3 + k), 4 * math.sin(TAU * t / 3 + k - 0.6))
        fingers(a, q, 7 * math.sin(TAU * t / 2 + k) + 7 * jerk(t, 0.5, 3 + k, 12))
    return a


def ice_idle(rig, t):
    """Held, and then it gives by a hand's breadth all at once, somewhere."""
    a = Act(rig)
    g = [jerk(t, 1.5, i, 4) for i in range(6)]
    a.body(left=0.018 * g[0], up=-0.012 * abs(g[1]), roll=0.8 * g[0])
    spine(a, 1.2 * g[2], 1.2 * g[3], 4 * g[4])
    head(a, 5 * jerk(t, 1.0, 7, 6), 4 * g[1], 15 * jerk(t, 1.5, 9, 4))
    for s, k in (("L", 11), ("R", 14)):
        swing(a, s, 3 * jerk(t, 1.5, k, 4), 1.5, 4 * jerk(t, 1.0, k + 1, 6)), fingers(a, s, 7 * jerk(t, 0.75, k + 2, 8))
    return a


def bolt_idle(rig, t):
    """It has no patience: every quarter of a second some of it is somewhere else, and the rest catches up."""
    a = Act(rig)
    q = lambda seed, beat=0.25, n=24: jerk(t, beat, seed, n)
    a.body(left=0.035 * q(1, 0.75, 8), ahead=0.03 * q(2, 0.5, 12), up=0.03 * q(3, 0.5, 12), yaw=5 * q(4, 0.75, 8))
    spine(a, 5 * q(5), 5 * q(6, 0.5, 12), 11 * q(7, 0.5, 12))
    head(a, 12 * q(8), 16 * q(9), 30 * q(10, 0.5, 12))
    for s, k in (("L", 20), ("R", 30)):
        swing(a, s, 14 + 12 * q(k, 0.5, 12), 5 + 5 * q(k + 1), 14 + 14 * q(k + 2)), fingers(a, s, 26 * q(k + 3))
    return a


# ---------------------------------------------------------------- on the way
def go(rig, u, fast):
    """`u`: how far through a round of two steps. What the arms and the back do against the legs, each in its own way."""
    a = Act(rig)
    w = rig.who
    s, c = math.sin(TAU * u), math.cos(TAU * u)
    slow = 1 - fast
    bob = math.sin(2 * TAU * u)
    k = big(rig)
    if w == "Tor":                                        # like a wall coming down a hill: laid forward, fists far behind and far ahead
        a.body(pitch=-3 * slow - 17 * fast, up=k * (-0.02 * slow - 0.10 * fast + 0.02 * bob), roll=3.2 * s * (0.6 + 0.4 * fast), yaw=4 * s)
        spine(a, 3 + 6 * fast + 2.0 * math.sin(2 * TAU * u - 0.8), -2.5 * math.sin(TAU * u - 0.4), -(9 + 5 * fast) * s), head(a, -2 - 14 * fast + 3 * math.sin(2 * TAU * u - 1.6), 0, (7 + 4 * fast) * s)
        for q, m in (("L", 1), ("R", -1)):
            swing(a, q, 4 + 14 * fast + m * (16 + 26 * fast) * math.sin(TAU * u - 0.35), 6 + 6 * fast, 8 + 20 * fast + 9 * m * math.sin(TAU * u - 0.9))
        fingers(a, "R", 20 * fast)
    elif w == "Hogshead":                                 # it rolls as much as it walks
        a.body(pitch=-2 * slow - 11 * fast, up=k * (-0.05 * fast + 0.03 * bob), roll=(6.5 - 1.5 * fast) * s, yaw=(9 + 3 * fast) * c, left=0.03 * s)
        spine(a, 2 + 6 * fast + 3 * math.sin(2 * TAU * u - 0.9), 5.5 * math.sin(TAU * u - 0.7), -9 * math.cos(TAU * u - 0.3)), head(a, -8 * fast + 6 * math.sin(2 * TAU * u - 1.4), -11 * math.sin(TAU * u - 1.0), 5 * c)
        for q, m in (("L", 1), ("R", -1)):
            swing(a, q, 6 + 6 * fast + m * (18 + 20 * fast) * math.sin(TAU * u - 0.5), 8 + 9 * fast + 5 * math.sin(2 * TAU * u - 0.6), 12 + 14 * fast + 13 * m * math.sin(TAU * u - 1.2))
        fingers(a, "R", 12)
    elif w == "Firebox":                                  # strokes: there, stop, back, stop
        n = math.tanh(3.2 * s) / math.tanh(3.2)
        a.body(pitch=-2 * slow - 10 * fast, up=k * (-0.05 * fast + 0.022 * abs(math.sin(TAU * u))), roll=1.6 * n, yaw=4 * n)
        spine(a, 3 + 7 * fast, 0, -(8 + 6 * fast) * n), head(a, -9 * fast, 0, (5 + 5 * fast) * n)
        for q, m in (("L", 1), ("R", -1)):
            swing(a, q, 4 + 6 * fast + m * (15 + 24 * fast) * n, 5 + 3 * fast, 20 + 38 * fast + 8 * m * n)
        fingers(a, "R", 24)
    elif w == "Slip":                                     # it throws itself ahead and the arms come after, as if they were wet rope
        a.body(pitch=-3 * slow - 15 * fast, up=k * (-0.03 * slow - 0.08 * fast + 0.03 * bob), roll=3.0 * s)
        a.turn("Belly", "X", 3 + 5 * fast + 5 * math.sin(2 * TAU * u - 0.9)), a.turn("Belly", "Z", -6 * s), a.turn("Belly", "Y", -4 * math.sin(TAU * u - 0.5)), a.turn("Chest", "X", 1 + 4 * fast + 4 * math.sin(2 * TAU * u - 1.7)), a.turn("Chest", "Z", -7 * math.sin(TAU * u - 0.5))
        a.turn("Neck", "X", -7 * fast + 6 * math.sin(2 * TAU * u - 2.3)), head(a, -6 * fast + 5 * math.sin(2 * TAU * u - 2.9), 7 * math.sin(TAU * u - 1.2), 0)
        for q, m in (("L", 1), ("R", -1)):
            swing(a, q, 4 - 30 * fast + m * (20 + 10 * fast) * math.sin(TAU * u - 0.6), 7 + 10 * fast, 6 + 10 * fast + 15 * m * math.sin(TAU * u - 1.6))
            a.T[rig.at[f"Arm{q}_Hand"]] += np.array((0, 0.0, -0.07)) * fast * (1 + math.sin(2 * TAU * u - 2.0)) / 2
            fingers(a, q, -8 + 14 * math.sin(TAU * u - 2.2) * m)
    elif w == "OldGrowth":                                # the roots walk; the trunk, the arms and the crown come after, in that order
        a.body(up=-0.10 * fast + 0.05 * bob, pitch=-(2 + 7 * fast), roll=(3.0 - 0.8 * fast) * s, yaw=5 * s)
        a.turn("Trunk1", "X", 2 + 5 * fast + 1.6 * math.sin(2 * TAU * u - 0.6)), a.turn("Trunk2", "X", 1 + 5 * fast + 2 * math.sin(2 * TAU * u - 1.3)), a.turn("Trunk1", "Y", -2.6 * s), a.turn("Trunk2", "Y", -2.4 * math.sin(TAU * u - 0.7)), a.turn("Trunk1", "Z", -6 * s), a.turn("Trunk2", "Z", -6 * math.sin(TAU * u - 0.5))
        boughs(a, u, 1.2 + 1.0 * fast, 1.0, ahead=-4 - 6 * fast + 3 * math.sin(2 * TAU * u - 2.2))
        for q, m in (("L", 1), ("R", -1)):
            swing(a, q, 2 + 10 * fast + m * (14 + 16 * fast) * math.sin(TAU * u - 0.5), 3 + 5 * fast, 5 + 14 * fast + 9 * m * math.sin(TAU * u - 1.3)), fingers(a, q, 5 + 10 * m * math.sin(TAU * u - 1.9))
        a.turn("Jaw", "X", 3 + 7 * fast)
    elif w == "Calving":                                  # it falls forward and catches itself, over and over; nothing in it bends that need not
        lurch = 0.5 + 0.5 * math.sin(2 * TAU * u)
        lurch = lurch * lurch
        a.body(pitch=-4 * slow - 14 * fast - 5 * lurch, up=k * (-0.05 * fast - 0.03 * lurch), roll=4.0 * s, yaw=7 * s)
        spine(a, 2 + 4 * fast - 3 * lurch, 0, -(10 + 4 * fast) * s), head(a, -6 - 12 * fast + 4 * lurch, 0, 6 * s)
        for q, m in (("L", 1), ("R", -1)):
            swing(a, q, 6 + 14 * fast + m * (13 + 18 * fast) * math.sin(TAU * u), 4 + 9 * fast, 8 + 30 * fast), fingers(a, q, -10 * fast)
    else:                                                 # the Fulgurite: legs that can't be counted, and above them it hardly moves, but for the jumps
        q_ = lambda seed, n=6: jerk(u, 1 / n, seed, n)
        a.body(pitch=-4 * slow - 26 * fast, up=k * (-0.02 - 0.12 * fast + 0.02 * q_(1)), left=0.04 * q_(2) * fast, roll=2 * s)
        spine(a, 4 + 6 * fast, 4 * q_(3), -8 * s + 6 * q_(4)), head(a, -6 - 22 * fast + 5 * q_(5), 9 * q_(6), 9 * q_(7))
        for q, m in (("L", 1), ("R", -1)):
            swing(a, q, 10 - 52 * fast + m * 20 * slow * s + 7 * q_(8 + m), 6 + 12 * fast + 4 * q_(12 + m), 14 + 10 * fast + 8 * q_(15 + m)), fingers(a, q, -14 * fast + 10 * q_(18 + m))
    return a


# ---------------------------------------------------------------- blows. Places are the Tor's, times `big`
def hammer(rig, t, side="L", hit=0.30, long=0.95, out=0.0, in_=0.0):
    """One fist up beside the head and straight down through whatever is there."""
    a = Act(rig)
    k, b = (1 if side == "L" else -1), big(rig)
    o = "R" if side == "L" else "L"
    h = hand(rig, side)
    T = hit / 0.30
    m = key(t, (0, 0), (0.06 * T, 0.8), (0.12 * T, 1), (hit + 0.30, 1), (long, 0))
    spot = key(t, (0, h), (0.085 * T, V(k * 1.50, -0.80, 1.95) * b), (0.17 * T, V(k * (1.10 + 0.55 * out), -0.35, 3.25 - 0.55 * out) * b), (0.235 * T, V(k * (0.62 + 0.75 * out), -0.95 - 0.1 * out, 2.75 - 0.35 * out) * b), (hit, V(k * (0.22 + in_), -1.55, 1.15) * b), (hit + 0.05, V(k * (0.20 + in_), -1.52, 0.86) * b), (hit + 0.22, V(k * (0.26 + in_), -1.42, 0.95) * b), (long, h))
    send(a, side, m, spot, (key(t, (0, 0), (0.17 * T, -150), (hit, -52), (hit + 0.25, -35), (long, 0)), 0, 0), 0.5)
    e = lambda up_, down, rest=0.7: key(t, (0, 0), (0.18 * T, up_), (hit + 0.02, down), (hit + 0.22, down * rest), (long, 0))
    a.body(ahead=b * e(-0.12, 0.34), up=b * (e(0.0, -0.17) - 0.035 * m), pitch=e(5, -15), yaw=k * e(-12, 11), roll=k * e(-4, 3))
    spine(a, e(-9, 15), k * e(-4, 4), k * e(-15, 16)), head(a, e(8, -10), 0, -k * e(-14, 12))
    swing(a, o, e(18, -26), e(6, 12), e(10, 24)), fingers(a, o, e(10, -10))
    return a


def V(*p):
    return np.array(p, float)


def sweep(rig, t, side="R", hit=0.27, long=0.90):
    """The other arm flat across, chest high, open: it takes three people off their feet and hardly notices them."""
    a = Act(rig)
    k, b = (1 if side == "L" else -1), big(rig)
    o = "R" if side == "L" else "L"
    h = hand(rig, side)
    m = key(t, (0, 0), (0.06, 0.9), (0.10, 1), (hit + 0.30, 1), (long, 0))
    spot = key(t, (0, h), (hit * 0.52, V(k * 1.75, 0.10, 1.75) * b), (hit * 0.80, V(k * 1.30, -1.05, 1.42) * b), (hit, V(k * 0.35, -1.62, 1.28) * b), (hit + 0.07, V(-k * 0.55, -1.40, 1.30) * b), (hit + 0.17, V(-k * 0.72, -1.25, 1.42) * b), (hit + 0.34, V(k * 0.35, -1.55, 1.40) * b), (hit + 0.48, V(k * 1.15, -0.95, 1.15) * b), (long, h))
    turn = key(t, (0, 0), (hit * 0.52, 58), (hit, -8), (hit + 0.12, -62), (hit + 0.3, -45), (long, 0))
    send(a, side, m, spot, (-62 * m, 0, k * turn), key(t, (0, 0), (hit * 0.6, -0.8), (hit, -0.3), (hit + 0.1, 0.5), (long, 0)))
    w = key(t, (0, 0), (hit * 0.55, -1), (hit + 0.03, 0.75), (hit + 0.14, 1), (hit + 0.3, 0.7), (long, 0))
    a.body(ahead=b * key(t, (0, 0), (hit * 0.5, -0.08), (hit, 0.26), (hit + 0.25, 0.2), (long, 0)), up=-0.09 * b * m, pitch=-6 * m, yaw=k * -16 * w, roll=k * 4 * w)
    spine(a, 5 * m, 0, -k * 22 * w), head(a, -4 * m, 0, k * 24 * w)
    swing(a, o, 12 * w, 10 * m, 18 * m)
    return a


def slam(rig, t, hit=0.42, long=1.35, hop=0.0):
    """Both together, from as high as they go, into the ground in front of it. Everybody near it falls over."""
    a = Act(rig)
    b = big(rig)
    m = key(t, (0, 0), (0.08, 0.8), (0.14, 1), (hit + 0.42, 1), (long, 0))
    e = lambda up_, down, rest=0.75: key(t, (0, 0), (hit * 0.60, up_), (hit + 0.02, down), (hit + 0.30, down * rest), (long, 0))
    for q, k in (("L", 1), ("R", -1)):
        h = hand(rig, q)
        spot = key(t, (0, h), (hit * 0.33, V(k * 1.50, -0.85, 2.15) * b), (hit * 0.64, V(k * 0.72, -0.45, 3.45) * b), (hit * 0.84, V(k * 0.46, -1.20, 2.75) * b), (hit, V(k * 0.40, -1.42, 0.52) * b), (hit + 0.30, V(k * 0.42, -1.38, 0.50) * b), (hit + 0.55, V(k * 0.72, -1.00, 0.90) * b), (long, h))
        send(a, q, m, spot, (key(t, (0, 0), (hit * 0.64, -165), (hit, -30), (hit + 0.4, -15), (long, 0)), 0, 0), key(t, (0, 0), (hit * 0.6, 0.6), (hit, 0.7), (long, 0)))
    a.body(ahead=b * e(-0.16, 0.30), up=b * (e(0.0, -0.27) - 0.04 * m), pitch=e(6, -24))
    spine(a, e(-14, 20)), head(a, e(12, -18))
    return a


def ram(rig, t, hit=0.24, long=0.85):
    """Not with its hands: it throws the whole barrel at them."""
    a = Act(rig)
    b = big(rig)
    e = lambda back, on, rest=0.6: key(t, (0, 0), (0.12, back), (hit, on), (hit + 0.16, on * rest), (long, 0))
    a.body(ahead=b * e(-0.18, 0.46), up=b * e(-0.10, -0.20), pitch=e(-7, 7, 0.3), roll=e(-6, 7), yaw=e(-10, 14))
    spine(a, e(12, -20, 0.4), 0, e(-8, 10)), head(a, e(10, 14, -0.6), e(12, -18), 0)
    for q, k in (("L", 1), ("R", -1)):
        swing(a, q, e(24, -52), e(8, 26), e(14, 20)), fingers(a, q, e(10, -16))
    return a


def spear(rig, t, side="R", hit=0.20, long=0.75, far=1.95, out=0.0):
    """Straight in, point first, and out again."""
    a = Act(rig)
    k, b = (1 if side == "L" else -1), big(rig)
    o = "R" if side == "L" else "L"
    h = hand(rig, side)
    m = key(t, (0, 0), (0.05, 0.9), (0.09, 1), (hit + 0.16, 1), (long, 0))
    spot = key(t, (0, h), (hit * 0.55, V(k * (0.95 + out), 0.35 - 0.6 * out, 1.85) * b), (hit, V(k * 0.10, -far, 1.42) * b), (hit + 0.07, V(k * 0.10, -far * 0.97, 1.36) * b), (hit + 0.2, V(k * 0.45, -0.9, 1.45) * b), (long, h))
    send(a, side, m, spot, (key(t, (0, 0), (hit * 0.55, -70), (hit, -88), (hit + 0.2, -60), (long, 0)), 0, 0), 0.0)
    w = key(t, (0, 0), (hit * 0.55, -1), (hit, 1), (hit + 0.15, 0.6), (long, 0))
    a.body(ahead=b * key(t, (0, 0), (hit * 0.5, -0.14), (hit, 0.44), (hit + 0.15, 0.30), (long, 0)), up=-0.12 * b * m, pitch=-9 * w, yaw=-k * 16 * w)
    spine(a, 7 * w, 0, -k * 20 * w), head(a, -6 * w, 0, k * 22 * w)
    swing(a, o, -20 * w, 8 * m, 14 * m)
    return a


def stamp(rig, t, hit=0.34, long=1.15):
    """A root as big as a cart comes up and goes down on somebody."""
    a = Act(rig)
    h = rig.head[rig.at["R_Hand"]]
    m = key(t, (0, 0), (0.06, 1), (hit + 0.30, 1), (long, 0))
    spot = key(t, (0, h), (hit * 0.62, h + (0.10, -0.75, 1.35)), (hit, h + (0.12, -0.85, 0.05)), (hit + 0.22, h + (0.12, -0.85, 0.02)), (hit + 0.5, h + (0.05, -0.5, 0.45)), (long, h))
    a.own["R"] = (m, spot, rot("X", key(t, (0, 0), (hit * 0.62, 12), (hit, 0), (long, 0))), key(t, (0, 0), (hit * 0.6, 0.6), (hit, -0.2), (long, 0)))
    e = lambda up_, down: key(t, (0, 0), (hit * 0.62, up_), (hit + 0.02, down), (hit + 0.25, down * 0.7), (long, 0))
    a.body(left=key(t, (0, 0), (0.12, 0.34), (hit, 0.10), (long, 0)), ahead=e(-0.18, 0.30), up=e(-0.10, -0.42), pitch=e(4, -7), roll=e(6, -3))
    a.turn("Trunk1", "X", e(-7, 9)), a.turn("Trunk2", "X", e(-7, 11)), boughs(a, t, 1.0, long, ahead=key(t, (0, 0), (hit * 0.7, 8), (hit + 0.12, -16), (hit + 0.3, 9), (hit + 0.5, -4), (long, 0)))
    for q, k in (("L", 1), ("R", -1)):
        swing(a, q, e(14, -16), e(16, 6), e(16, 8))
    return a


def dressed(blow):
    """The tree's crown and mouth go with whatever the rest of it does."""
    def act(rig, t):
        a = blow(rig, t)
        long, hit = 1.3, 0.36
        boughs(a, t, 1.0, long, ahead=key(t, (0, 0), (hit * 0.6, 9), (hit + 0.10, -17), (hit + 0.28, 10), (hit + 0.5, -4), (long, 0)))
        a.turn("Jaw", "X", key(t, (0, 0), (hit * 0.7, 14), (hit + 0.3, 8), (long, 0)))
        return a
    return act


def stretched(blow, side, hit):
    """Clay gives: the arm that strikes is longer than it was, just then."""
    def act(rig, t):
        a = blow(rig, t)
        k = key(t, (0, 0), (hit * 0.6, -0.25), (hit, 1), (hit + 0.14, 0.4), (hit + 0.5, 0))
        for q in side:
            for bone in ("Fore", "Hand"):
                i = rig.at[f"Arm{q}_{bone}"]
                a.T[i] += (rig.head[i] - rig.head[rig.parent[i]]) * 0.28 * k
        return a
    return act


def stuttered(blow, hit):
    """Lightning isn't seen on its way: it is drawn back, and then it has already happened."""
    def act(rig, t):
        s = t if t > hit else hit * (0.62 * (t / hit) ** 0.6 if t < hit * 0.66 else 0.483 + 0.517 * min(1, (t / hit - 0.66) / 0.34))
        a = blow(rig, s)
        spine(a, 2 * jerk(t, 0.06, 3, 40), 0, 4 * jerk(t, 0.06, 5, 40)), head(a, 5 * jerk(t, 0.05, 7, 40), 7 * jerk(t, 0.05, 9, 40))
        return a
    return act


# ---------------------------------------------------------------- hit, shown, ended
def hit(rig, t, long=0.42, much=1.0):
    a = Act(rig)
    b = big(rig)
    k = much * key(t, (0, 0), (0.05, 1), (0.17, -0.30), (0.28, 0.10), (long, 0))
    l = much * key(t, (0, 0), (0.08, 0), (0.13, 1), (0.26, -0.35), (long, 0))
    a.body(ahead=-0.07 * b * k, up=-0.03 * b * abs(k), pitch=4 * k, yaw=6 * k, roll=3 * k)
    spine(a, -7 * k, 3 * k, 9 * k), head(a, -12 * l, 9 * l, -10 * l)
    swing(a, "L", -12 * l, 6 * k, 14 * l), swing(a, "R", 16 * l, 8 * k, 18 * l)
    if rig.who == "OldGrowth":
        boughs(a, t, 1.0, long, ahead=10 * l, left=5 * l)
    return a


def beat(rig, t):
    """Stone on stone: it knocks its fists together over its head twice, and one hears it a mile off."""
    a = Act(rig)
    b = big(rig)
    up = key(t, (0, 0), (0.30, 1), (1.35, 1), (1.9, 0))
    clap = key(t, (0, 0), (0.42, 0), (0.52, 1), (0.66, 0), (0.86, 0), (0.96, 1), (1.10, 0.2), (1.9, 0))
    for q, k in (("L", 1), ("R", -1)):
        send(a, q, up, V(k * (0.98 - 0.60 * clap), -0.62, 2.95 - 0.10 * clap) * b, (-150 * up, 0, 0), 0.8 * up)
    a.body(up=b * (-0.03 * up - 0.06 * clap), pitch=5 * up - 3 * clap), spine(a, -10 * up + 5 * clap, 0, 0), head(a, -10 * up + 6 * clap, 2 * clap * math.sin(TAU * 14 * t), 0)
    return a


def spread(rig, t, shake=11.0, tall=0.06):
    """As wide and as high as it goes, head back, and all of it shakes."""
    a = Act(rig)
    b = big(rig)
    up = key(t, (0, 0), (0.20, -0.10), (0.52, 1), (1.40, 1), (2.0, 0))
    m = max(0, up)
    ring = m * key(t, (0, 0), (0.45, 0), (0.6, 1), (1.3, 0.8), (1.5, 0), (2.0, 0))
    s = math.sin(TAU * shake * t)
    for q, k in (("L", 1), ("R", -1)):
        swing(a, q, 26 * up, 34 * m, 30 * up + 3 * ring * s), fingers(a, q, -20 * m)
    a.body(up=-0.03 * b * abs(up), pitch=4 * up, roll=0.9 * ring * s), spine(a, -13 * up, 0, 2.0 * ring * math.sin(TAU * shake * 0.7 * t)), head(a, -16 * up, 3 * ring * s, 0)
    if rig.who == "OldGrowth":
        boughs(a, t, 1.0, 2.0, ahead=-5 * up + 5 * ring * s, left=6 * ring * math.sin(TAU * shake * 0.8 * t)), a.turn("Jaw", "X", 20 * m)
    if rig.who == "Slip":
        a.turn("Jaw", "X", 31 * m)
    return a


def fall(rig, t):
    """Its knees go. The game takes over at once: each stuff comes apart in its own way (race.madeOf)."""
    a = Act(rig)
    b = big(rig)
    leg = float(rig.head[rig.at["L_Upper"]][2])
    s = key(t, (0, 0), (0.10, -0.06), (0.52, 1), (0.60, 0.93), (0.70, 1), (2.0, 1))
    o = key(t, (0, 0), (0.30, 0.10), (0.95, 1), (1.05, 0.95), (1.16, 1), (2.0, 1))
    a.lies = True
    low = 0.66 if rig.who == "Hogshead" else 0.44         # its maul is a barrel
    a.body(up=-(0.42 if "L_Mid" not in rig.at else 0.30) * leg * s, ahead=0.05 * b * o, pitch=-16 * o, roll=6 * o)
    spine(a, 30 * o, 3 * o, 5 * o), head(a, 16 * o, 10 * o, 0)
    for q, k in (("L", 1), ("R", -1)):
        h = rig.head[rig.at[f"{q}_Hand"]]
        a.own[q] = (max(0, s), h + V(k * 0.16, 0.10, 0) * b * s, rot("Z", 16 * k * s), 0)
        w = hand(rig, q)
        send(a, q, o, key(t, (0, w), (0.95, V(k * 1.12, -0.95, low) * b), (2.0, V(k * 1.14, -0.96, low - 0.02) * b)), (-55 * o, 0, 14 * k * o), 0.0)
    if rig.who == "OldGrowth":
        boughs(a, t, 0.4 * (1 - o), 2.0, ahead=-9 * o)
    return a


HAMMER, SWEEP = (hammer, 0.95, 0.30), (sweep, 0.90, 0.27)
tree_hammer = dressed(lambda r, t: hammer(r, t, "L", 0.36, 1.25, out=1.0))
CLIPS = {
    "Tor": {"Idle": (tor_idle, 6.0), "Attack": HAMMER, "AttackL": SWEEP, "AttackBite": (slam, 1.35, 0.42), "Hit": (hit, 0.42), "Roar": (beat, 1.9), "Death": (fall, 2.0)},
    "Hogshead": {"Idle": (hog_idle, 6.0), "Attack": HAMMER, "AttackL": SWEEP, "AttackBite": (ram, 0.85, 0.24), "Hit": (lambda r, t: hit(r, t, 0.5, 1.3), 0.5), "Roar": (spread, 2.0), "Death": (fall, 2.0)},
    "Firebox": {"Idle": (iron_idle, 6.0), "Attack": HAMMER, "AttackL": (lambda r, t: spear(r, t, "R", 0.22, 0.8, 1.75), 0.8, 0.22), "AttackBite": (slam, 1.35, 0.42), "Hit": (lambda r, t: hit(r, t, 0.36, 0.6), 0.36), "Roar": (spread, 2.0), "Death": (fall, 2.0)},
    "Slip": {"Idle": (slip_idle, 6.0), "Attack": (stretched(lambda r, t: hammer(r, t, in_=0.30), "L", 0.30), 0.95, 0.30), "AttackL": (stretched(sweep, "R", 0.27), 0.90, 0.27), "AttackBite": (stretched(slam, "LR", 0.42), 1.35, 0.42), "Hit": (lambda r, t: hit(r, t, 0.6, 1.5), 0.6), "Roar": (spread, 2.0), "Death": (fall, 2.0)},
    "OldGrowth": {"Idle": (tree_idle, 6.0), "Attack": (tree_hammer, 1.25, 0.36), "AttackL": (dressed(lambda r, t: sweep(r, t, "R", 0.34, 1.2)), 1.2, 0.34), "AttackBite": (stamp, 1.15, 0.34), "Hit": (lambda r, t: hit(r, t, 0.55, 0.6), 0.55), "Roar": (lambda r, t: spread(r, t, 6.0, 0.08), 2.0), "Death": (fall, 2.0)},
    "Calving": {"Idle": (ice_idle, 6.0), "Attack": (lambda r, t: hammer(r, t, in_=0.22), 0.95, 0.30), "AttackL": SWEEP, "AttackBite": (lambda r, t: spear(r, t, "L", 0.22, 0.8, 1.9, 0.45), 0.8, 0.22), "Hit": (lambda r, t: hit(r, t, 0.36, 0.7), 0.36), "Roar": (spread, 2.0), "Death": (fall, 2.0)},
    "Fulgurite": {"Idle": (bolt_idle, 6.0), "Attack": (stuttered(lambda r, t: spear(r, t, "R", 0.16, 0.6, 1.75), 0.16), 0.6, 0.16), "AttackL": (stuttered(lambda r, t: spear(r, t, "L", 0.16, 0.6, 1.75), 0.16), 0.6, 0.16), "AttackBite": (stuttered(lambda r, t: slam(r, t, 0.30, 1.0), 0.30), 1.0, 0.30),
                  "Hit": (lambda r, t: hit(r, t, 0.3, 1.2), 0.3), "Roar": (lambda r, t: spread(r, t, 17.0), 2.0), "Death": (fall, 2.0)},
}
SLACK = {"Tor": 0.18, "Slip": 0.22, "Firebox": 0.19, "Hogshead": 0.23, "OldGrowth": 0.26}


def bent(fn):
    """Legs that stand all but straight can't reach a foot left behind when it brakes or sets off: between a walk and a run its knees bend that much more (m)."""
    def way(rig, u, fast):
        a = fn(rig, u, fast)
        a.extra = a.extra[0], a.extra[1] - np.array((0, 0, SLACK.get(rig.who, 0.0) * (0.2 + 3.2 * fast * (1 - fast))))
        return a
    return way


GO = {w: bent(go) for w in CLIPS}
