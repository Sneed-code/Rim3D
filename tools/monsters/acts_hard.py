"""What the three hard ones do with their bodies (docs/design/monster-making.md): the Clatter, the Widow Fig, the Tollgate. As acts.py, but each piece
of them is stiff: china ticks from one hold to the next, wood creaks and comes round late, stone grinds and stops dead."""
import math

import numpy as np

from rig import Act, rot

TAU = 2 * math.pi
key = jerk = None                                         # acts.py's, given by it


def tilt(a, turn, about):
    """The whole of it turned as one stiff thing about a point."""
    mid = a.rig.head[0]
    t, s = a.extra
    a.extra = turn @ t, turn @ s + about - turn @ about - mid + turn @ mid
    return lambda p: turn @ (np.asarray(p) - about) + about


def foot(rig, leg):
    return rig.head[rig.at[leg + "_Hand"]]


# ---------------------------------------------------------------- the Clatter
TAIL = [f"Tail{i}" for i in range(9)]


def crest(a, up, t=0.0, shake=0.0):
    """The row of plates down its back: up like hackles, or shaken so they ring."""
    for i in range(9):
        a.turn(f"Crest{i}", "X", -13 * up + shake * 4 * math.sin(TAU * 14 * t + i * 1.9))
        if shake:
            a.turn(f"Crest{i}", "Y", shake * 4 * math.sin(TAU * 11 * t + i * 2.7))


def tail(a, side=0.0, up=0.0, wave=0.0, at=0.0):
    for i, n in enumerate(TAIL):
        k = (i + 1) / 9
        a.turn(n, "Z", side * (0.5 + k) + wave * k * math.sin(at - i * 0.62)), a.turn(n, "X", up * (1.2 - 0.6 * k))


def clatter_idle(rig, t):
    """It never settles: its head ticks from one thing to the next, a plate is put back straight, the tail finds a new place."""
    a = Act(rig)
    a.turn("Neck1", "Z", 15 * jerk(t, 0.75, 1, 8)), a.turn("Head", "Y", 13 * jerk(t, 0.50, 2, 12)), a.turn("Head", "X", 7 * jerk(t, 0.75, 3, 8))
    a.turn("Jaw", "X", 3 + 5 * max(0, jerk(t, 0.25, 6, 24)))
    tail(a, 3.5 * jerk(t, 1.0, 4, 6), 1.5 * jerk(t, 1.5, 5, 4), 3, TAU * t / 3)
    b = math.sin(TAU * t / 2)
    a.turn("Chest", "X", 0.8 * b), a.turn("Hips", "X", -0.8 * b)
    crest(a, 0.18 + 0.12 * jerk(t, 0.75, 7, 8))
    return a


def clatter_go(rig, u, fast):
    """Walking it picks its way like something on a shelf. Running it bounds: the back shuts and opens, the head stays level, the tail steers."""
    a = Act(rig)
    s, c = math.sin(TAU * u), math.cos(TAU * u)
    flex = 13 * fast * s + 1.5 * (1 - fast) * math.sin(2 * TAU * u)
    a.turn("Chest", "X", flex - 3 * fast), a.turn("Hips", "X", -flex)
    a.turn("Neck1", "X", -0.8 * flex + 8 * fast), a.turn("Head", "X", -0.2 * flex - 3 * fast)
    a.turn("Head", "Y", 5 * (1 - fast) * s), a.turn("Chest", "Z", 4 * (1 - fast) * s), a.turn("Hips", "Z", -5 * (1 - fast) * s)
    a.turn("Jaw", "X", 3 + 9 * fast)
    for i, n in enumerate(TAIL):
        a.turn(n, "X", -4.5 * fast + 5 * fast * math.sin(TAU * u - 0.7 * i)), a.turn(n, "Z", (1 - fast) * 4 * math.sin(TAU * u - 0.5 * i))
    a.body(up=-0.015 * fast + 0.018 * fast * c, pitch=2.5 * fast * c)
    for i in range(9):
        a.turn(f"Crest{i}", "X", 16 * fast + 4 * math.sin(TAU * 2 * u - i))
    return a


def clatter_bite(rig, t):
    """In and out, twice as fast as anything ought to be: teeth shut at 0.17 s, a shake, 0.5 long."""
    a = Act(rig)
    lunge = key(t, (0, 0), (0.07, -0.55), (0.17, 1), (0.30, 0.75), (0.5, 0))
    shake = math.sin(TAU * 11 * (t - 0.17)) * key(t, (0, 0), (0.17, 0), (0.20, 1), (0.30, 0.8), (0.36, 0), (0.5, 0))
    a.body(ahead=0.11 * lunge, up=key(t, (0, 0), (0.07, -0.05), (0.17, -0.035), (0.5, 0)), pitch=key(t, (0, 0), (0.07, -5), (0.17, 4), (0.5, 0)))
    a.turn("Neck1", "X", key(t, (0, 0), (0.07, -20), (0.17, 17), (0.5, 0))), a.turn("Head", "X", key(t, (0, 0), (0.07, -14), (0.17, 4), (0.5, 0)))
    a.turn("Neck1", "Z", 14 * shake), a.turn("Head", "Y", 24 * shake), a.turn("Chest", "Z", -5 * shake)
    a.turn("Jaw", "X", key(t, (0, 3), (0.07, 34), (0.13, 42), (0.17, -3), (0.33, -3), (0.5, 3)))
    crest(a, max(0, lunge), t, 0.5 * abs(shake)), tail(a, -9 * shake, -4 * lunge)
    return a


def clatter_rake(rig, t):
    """Up on its hind feet and both hands down over whatever is there, one just after the other. The first lands at 0.17 s, 0.6 long."""
    a = Act(rig)
    a.body(ahead=key(t, (0, 0), (0.08, -0.05), (0.19, 0.09), (0.35, 0.07), (0.6, 0)), up=key(t, (0, 0), (0.09, -0.03), (0.19, -0.01), (0.35, -0.03), (0.6, 0)), pitch=key(t, (0, 0), (0.09, 25), (0.19, 15), (0.32, 9), (0.6, 0)))
    for leg, k, late in (("FrontL", 1, 0.0), ("FrontR", -1, 0.07)):
        h = foot(rig, leg)
        s = t - late
        m = key(t, (0, 0), (0.05, 1), (0.42, 1), (0.60, 0))
        spot = key(s, (-0.1, h), (0, h), (0.08, (k * 0.19, -0.37, 0.56)), (0.17, (k * 0.05, -0.53, 0.40)), (0.25, (-k * 0.02, -0.43, 0.16)), (0.42, h + (0, -0.06, 0.03)), (0.6, h))
        a.own[leg] = (m, spot, rot("X", key(s, (-0.1, 0), (0, 0), (0.08, -58), (0.17, 12), (0.26, 34), (0.45, 0), (0.6, 0))), key(s, (-0.1, 0), (0, 0), (0.08, -0.9), (0.19, 0.2), (0.27, 0.6), (0.6, 0)))
    a.turn("Neck1", "X", key(t, (0, 0), (0.09, -10), (0.2, 6), (0.6, 0))), a.turn("Jaw", "X", key(t, (0, 3), (0.1, 26), (0.3, 18), (0.6, 3)))
    crest(a, key(t, (0, 0), (0.1, 1), (0.6, 0))), tail(a, 0, key(t, (0, 0), (0.1, -6), (0.25, 3), (0.6, 0)))
    return a


def clatter_whip(rig, t):
    """It turns its back for a tenth of a second and the knife at the end of its tail comes round over its shoulder. Lands at 0.23 s, 0.65 long."""
    a = Act(rig)
    a.body(yaw=key(t, (0, 0), (0.09, -12), (0.23, 20), (0.36, 14), (0.65, 0)), up=key(t, (0, 0), (0.10, -0.06), (0.24, -0.06), (0.65, 0)), pitch=key(t, (0, 0), (0.12, -7), (0.23, -12), (0.65, 0)), ahead=key(t, (0, 0), (0.1, -0.04), (0.23, 0.06), (0.65, 0)))
    a.turn("Hips", "Z", key(t, (0, 0), (0.10, -10), (0.22, 20), (0.65, 0)))
    for i, n in enumerate(TAIL):                          # a wave goes out along it, so its end is the fastest thing there
        late = 0.010 * i
        a.turn(n, "X", (1.15 if i < 3 else 1.1) * key(t, (0, 0), (0.09 + late, 3), (0.17 + late, 19), (0.28 + late, 13), (0.62, 0)))
        a.turn(n, "Z", key(t, (0, 0), (0.09 + late, 9), (0.21 + late, -10), (0.32 + late, -5), (0.65, 0)))
    a.turn("Neck1", "Z", key(t, (0, 0), (0.1, 20), (0.23, -26), (0.65, 0))), a.turn("Head", "X", key(t, (0, 0), (0.2, -8), (0.65, 0)))
    crest(a, key(t, (0, 0), (0.12, -0.8), (0.4, -0.5), (0.65, 0)))
    return a


def clatter_leap(rig, t):
    """The time in the air, whatever that is, laid over one second: hind legs out straight behind it, then everything reaches for where it lands."""
    a = Act(rig)
    out, reach = key(t, (0, 0), (0.12, 1), (0.45, 1), (0.8, 0.15), (1.0, 0)), key(t, (0, 0), (0.2, 0.35), (0.6, 1), (0.88, 1), (1.0, 0.25))
    a.turn("Chest", "X", -10 * out + 10 * (1 - out) * reach), a.turn("Hips", "X", 14 * out - 16 * (1 - out) * reach)
    a.turn("Neck1", "X", 10 * out - 14 * reach), a.turn("Jaw", "X", 6 + 28 * reach)
    for leg, k in (("FrontL", 1), ("FrontR", -1)):
        h = foot(rig, leg)
        a.own[leg] = (key(t, (0, 0), (0.08, 1), (0.93, 1), (1.0, 0.2)), h + np.array((k * 0.03, -0.05, 0.10)) + reach * np.array((k * 0.02, -0.20, 0.17)), rot("X", -20 - 50 * reach), -0.9 * reach)
    for leg, k in (("BackL", 1), ("BackR", -1)):
        h = foot(rig, leg)
        spot = h + out * np.array((k * 0.01, 0.24, 0.13)) + (1 - out) * np.array((k * 0.03, -0.16, 0.12)) * key(t, (0, 0), (0.45, 0), (0.75, 1), (1, 0.6))
        a.own[leg] = (key(t, (0, 0), (0.05, 1), (0.93, 1), (1.0, 0.2)), spot, rot("X", 62 * out - 25 * (1 - out)), 0.3 * out - 0.5 * (1 - out))
    for i, n in enumerate(TAIL):
        a.turn(n, "X", key(t, (0, 0), (0.25, -9), (0.7, 5 + 1.2 * i), (1.0, 0)))
    crest(a, -0.6 * out + 0.9 * reach)
    return a


def clatter_hit(rig, t):
    a = Act(rig)
    k = key(t, (0, 0), (0.05, 1), (0.14, -0.35), (0.32, 0))
    a.body(ahead=-0.05 * k, up=-0.03 * abs(k), roll=11 * k, pitch=5 * k)
    a.turn("Neck1", "X", -16 * k), a.turn("Head", "Y", -26 * k), a.turn("Jaw", "X", 16 * max(k, 0)), crest(a, 0.7 * k, t, 0.8 * key(t, (0, 0), (0.05, 1), (0.32, 0))), tail(a, 6 * k, 5 * k)
    return a


def clatter_roar(rig, t):
    """No voice. It stands high on its toes and rattles every piece it has."""
    a = Act(rig)
    up = key(t, (0, 0), (0.25, 1), (1.15, 1), (1.5, 0))
    ring = key(t, (0, 0), (0.25, 0), (0.38, 1), (1.0, 0.8), (1.2, 0), (1.5, 0))
    a.body(up=0.022 * up, pitch=7 * up, roll=1.4 * ring * math.sin(TAU * 12 * t))
    a.turn("Neck1", "X", -12 * up), a.turn("Head", "X", 20 * up), a.turn("Jaw", "X", 40 * up + 4 * ring * math.sin(TAU * 13 * t)), a.turn("Head", "Y", 5 * ring * math.sin(TAU * 9 * t))
    crest(a, 1.1 * up, t, ring)
    for i, n in enumerate(TAIL):
        a.turn(n, "X", 5 * up), a.turn(n, "Z", ring * 6 * math.sin(TAU * 7 * t - i))
    return a


def clatter_die(rig, t):
    """The legs go from under it all at once and it lands as a heap (the game breaks it there and then)."""
    a = Act(rig)
    a.lies = True
    s = key(t, (0, 0), (0.06, -0.12), (0.30, 1), (0.36, 0.93), (0.42, 1), (1.4, 1))
    a.body(up=-0.245 * s, roll=14 * s, pitch=-4 * s)
    for leg, (x, y, z) in {"FrontL": (0.17, -0.10, 0), "FrontR": (-0.12, -0.16, 0), "BackL": (0.15, 0.10, 0), "BackR": (-0.16, 0.02, 0)}.items():
        h = foot(rig, leg)
        a.own[leg] = (max(0, s), h + np.array((x, y, z)) * s, rot("Z", (30 if x > 0 else -30) * s), 0.1 * s)
    d = key(t, (0, 0), (0.12, 0), (0.42, 1), (0.50, 0.88), (0.58, 1), (1.4, 1))
    a.turn("Neck1", "X", 26 * d), a.turn("Head", "Y", 34 * d), a.turn("Head", "X", -14 * d), a.turn("Jaw", "X", 14 * d)
    for i, n in enumerate(TAIL):
        a.turn(n, "X", (-15 if 1 < i < 6 else -7) * d), a.turn(n, "Z", 8 * d)
    crest(a, 0.4 * d)
    return a


# ---------------------------------------------------------------- the Widow Fig
BOUGHS = 8


def wind(a, t, much=1.0, period=4.0, lean=(0.0, 0.0)):
    """Its crown: every bough on its own round, the tips behind the rest. `lean` ahead and to its left, for what the trunk does."""
    for i in range(BOUGHS):
        ph = TAU * t / period + i * 2.1
        for part, amp, late in (("a", 2.0, 0.0), ("b", 3.6, 0.8)):
            a.turn(f"Bough{i}{part}", "X", much * amp * math.sin(ph - late) + lean[0]), a.turn(f"Bough{i}{part}", "Y", much * amp * math.sin(ph * 2 - late + i) + lean[1])


def grasp(a, side, much):
    """The root fingers at the end of an arm: 1 shut, -1 spread."""
    for i in range(4):
        n = f"Arm{side}_F{i}"
        if n in a.rig.at:
            j = a.rig.at[n]
            way = a.rig.tail[j] - a.rig.head[j]
            in_ = a.rig.head[a.rig.at[f"Arm{side}_Hand"]] + 2.0 * (a.rig.tail[a.rig.at[f"Arm{side}_Hand"]] - a.rig.head[a.rig.at[f"Arm{side}_Hand"]]) - a.rig.head[j]
            axis = np.cross(way, in_)
            if np.linalg.norm(axis) > 1e-6:
                a.turn(n, axis, 42 * much)


def fig_idle(rig, t):
    a = Act(rig)
    b = math.sin(TAU * t / 6)
    wind(a, t, 1.0, 6.0)
    a.turn("Trunk1", "Y", 0.9 * b), a.turn("Trunk2", "Y", 1.1 * math.sin(TAU * t / 6 - 0.9)), a.turn("Trunk1", "X", 0.6 * math.sin(TAU * t / 3))
    for s, k in (("L", 0.0), ("R", 2.0)):                 # its arms hang and look for something with their ends
        for i, amp in ((1, 1.5), (2, 2.5), (3, 4.0), (4, 6.0)):
            a.turn(f"Arm{s}_{i}", "X", amp * math.sin(TAU * t / 3 + k - 0.5 * i)), a.turn(f"Arm{s}_{i}", "Y", 0.6 * amp * math.sin(TAU * t / 6 + k - 0.5 * i))
        grasp(a, s, 0.35 * math.sin(TAU * t / 2 + k))
    return a


def fig_go(rig, u, fast):
    """The roots do the walking and the rest comes after: trunk, then arms, then crown."""
    a = Act(rig)
    s = math.sin(TAU * u)
    a.body(up=-0.10 * fast + 0.03 * math.sin(TAU * 2 * u), pitch=-(2 + 7 * fast), roll=(2.4 - 0.8 * fast) * s)
    a.turn("Trunk1", "X", 2 + 6 * fast + 2 * math.sin(TAU * 2 * u)), a.turn("Trunk2", "X", 1 + 5 * fast + 2 * math.sin(TAU * 2 * u - 0.8)), a.turn("Trunk1", "Y", -2.4 * s), a.turn("Trunk2", "Y", -2 * math.sin(TAU * u - 0.7))
    wind(a, u, 1.1 + 0.9 * fast, 1.0, lean=(-3 - 5 * fast, 0))
    for q, k in (("L", 1), ("R", -1)):
        for i, amp in ((1, 5), (2, 6), (3, 7), (4, 8)):
            a.turn(f"Arm{q}_{i}", "X", k * amp * math.sin(TAU * u - 0.55 * i) * (0.6 + 0.3 * fast) - (9 if i < 3 else -2) * fast)
        grasp(a, q, 0.3 * fast)
    return a


def fig_lash(rig, t, side):
    """One arm goes back over its shoulder and comes round flat, chest high, all its length behind it. Lands at 0.30 s, 1.15 long."""
    a = Act(rig)
    k, n = (1, "ArmL") if side == "L" else (-1, "ArmR")
    h = rig.head[rig.at[n + "_Hand"]]
    m = key(t, (0, 0), (0.08, 1), (0.72, 1), (1.15, 0))
    spot = key(t, (0, h), (0.16, (k * 2.55, 0.05, 3.10)), (0.24, (k * 2.05, -1.75, 2.0)), (0.30, (k * 0.55, -2.70, 1.35)), (0.38, (-k * 0.95, -2.40, 1.20)), (0.52, (-k * 1.25, -1.75, 1.30)), (0.8, (k * 0.45, -1.7, 1.35)), (1.15, h))
    a.own[n] = (m, spot, rot("Z", k * key(t, (0, 0), (0.16, 70), (0.30, -20), (0.42, -95), (0.8, -20), (1.15, 0))), 0)
    way = key(t, (0, 0), (0.16, 1), (0.31, -1), (0.55, -0.7), (1.15, 0)) * k
    a.body(ahead=key(t, (0, 0), (0.16, -0.12), (0.30, 0.34), (0.6, 0.2), (1.15, 0)), yaw=9 * way, pitch=key(t, (0, 0), (0.16, 4), (0.30, -7), (1.15, 0)), roll=-3 * way)
    a.turn("Trunk1", "Z", 11 * way), a.turn("Trunk2", "Z", 15 * way), a.turn("Trunk1", "X", key(t, (0, 0), (0.16, -5), (0.30, 8), (1.15, 0)))
    wind(a, t, 0.8, 1.15, lean=(key(t, (0, 0), (0.18, 7), (0.36, -12), (0.60, 7), (1.15, 0)), 9 * way))
    grasp(a, side, key(t, (0, 0), (0.16, -0.7), (0.30, 0.2), (0.42, 0.9), (1.15, 0)))
    o = "R" if side == "L" else "L"
    a.turn(f"Arm{o}_1", "Y", key(t, (0, 0), (0.30, 14), (1.15, 0)) * k), a.turn(f"Arm{o}_3", "X", key(t, (0, 0), (0.36, -12), (1.15, 0)))
    return a


def fig_slam(rig, t):
    """Both arms up through its own leaves and down on one spot. Lands at 0.47 s, 1.5 long."""
    a = Act(rig)
    m = key(t, (0, 0), (0.10, 1), (1.0, 1), (1.5, 0))
    for s, k in (("L", 1), ("R", -1)):
        n = "Arm" + s
        h = rig.head[rig.at[n + "_Hand"]]
        spot = key(t, (0, h), (0.17, (k * 1.90, -1.2, 3.4)), (0.29, (k * 1.35, -1.75, 4.75)), (0.36, (k * 1.05, -2.65, 3.75)), (0.42, (k * 0.62, -2.95, 2.10)), (0.47, (k * 0.36, -2.72, 0.62)), (0.62, (k * 0.38, -2.68, 0.55)), (0.85, (k * 0.50, -2.45, 0.70)), (1.5, h))
        a.own[n] = (m, spot, rot("X", key(t, (0, 0), (0.31, -120), (0.47, -10), (0.9, 0), (1.5, 0))), 0)
        grasp(a, s, key(t, (0, 0), (0.3, 0.8), (0.47, 0.9), (0.8, 0.3), (1.5, 0)))
    a.body(ahead=key(t, (0, 0), (0.31, -0.22), (0.47, 0.42), (0.8, 0.32), (1.5, 0)), up=key(t, (0, 0), (0.31, 0.10), (0.48, -0.24), (0.8, -0.18), (1.5, 0)), pitch=key(t, (0, 0), (0.31, 8), (0.47, -16), (0.8, -11), (1.5, 0)))
    a.turn("Trunk1", "X", key(t, (0, 0), (0.31, -9), (0.47, 17), (0.8, 12), (1.5, 0))), a.turn("Trunk2", "X", key(t, (0, 0), (0.33, -8), (0.49, 16), (0.8, 10), (1.5, 0)))
    wind(a, t, 0.9, 1.5, lean=(key(t, (0, 0), (0.33, 12), (0.55, -17), (0.75, 9), (0.95, -4), (1.5, 0)), 0))
    return a


def fig_hit(rig, t):
    a = Act(rig)
    k = key(t, (0, 0), (0.08, 1), (0.24, -0.4), (0.40, 0.15), (0.55, 0))
    a.body(ahead=-0.05 * k, pitch=2 * k), a.turn("Trunk1", "X", -5 * k), a.turn("Trunk2", "X", -6 * k), a.turn("Trunk2", "Y", 4 * k)
    wind(a, t, 1.0, 0.55, lean=(10 * k, 5 * k))
    for s in "LR":
        a.turn(f"Arm{s}_1", "X", -9 * k), a.turn(f"Arm{s}_3", "X", 12 * k)
    return a


def fig_roar(rig, t):
    """It pulls itself up out of the ground, straightens everything it has bent for a hundred years, and sheds leaves."""
    a = Act(rig)
    up = key(t, (0, 0), (0.70, 1), (1.7, 1), (2.4, 0))
    shake = math.sin(TAU * 6 * t) * key(t, (0, 0), (0.6, 0), (0.8, 1), (1.4, 0.8), (1.8, 0), (2.4, 0))
    a.body(up=key(t, (0, 0), (0.18, -0.10), (0.70, 0.16), (1.7, 0.14), (2.4, 0)), roll=1.2 * shake)
    a.turn("Trunk1", "X", -5 * up), a.turn("Trunk2", "X", -8 * up), a.turn("Trunk2", "Z", 5 * shake), a.turn("Trunk1", "Z", 3 * shake)
    wind(a, t, 1.0, 1.2, lean=(-4 * up + 5 * shake, 6 * shake))
    for s, k in (("L", 1), ("R", -1)):
        h = rig.head[rig.at[f"Arm{s}_Hand"]]
        a.own["Arm" + s] = (up, np.array((k * 2.35, -1.15, 4.05 + 0.10 * k * shake)), rot("X", -100), 0)
        grasp(a, s, -0.9 * up)
    return a


def fig_die(rig, t):
    """What held it up lets go strand by strand: the front roots first, then it comes over on its arms and lies there."""
    a = Act(rig)
    f, s = key(t, (0, 0), (0.35, 0.12), (1.15, 1), (1.26, 0.96), (1.4, 1), (3.0, 1)), key(t, (0, 0), (0.8, 0.25), (1.35, 1), (3.0, 1))
    a.body(up=-0.34 * f, pitch=-27 * f, ahead=0.05 * f, roll=5 * f)
    a.turn("Trunk1", "X", 15 * f), a.turn("Trunk2", "X", 13 * f)
    for i, leg in enumerate(rig.legs):
        h = foot(rig, leg)
        out = np.array((h[0], h[1], 0)) / np.hypot(h[0], h[1])
        k = key(t, (0, 0), (0.15 + 0.05 * i, 0), (1.05 + 0.05 * i, 1), (3.0, 1))
        a.own[leg] = (k, h + out * 0.26 * k, rot("Z", (14 if i % 2 else -14) * k), 0)
    for q, k in (("L", 1), ("R", -1)):
        h = rig.head[rig.at[f"Arm{q}_Hand"]]
        a.own["Arm" + q] = (f, key(t, (0, h), (1.10, (k * 1.55, -2.65, 0.20)), (3.0, (k * 1.62, -2.75, 0.20))), rot("X", -50 * f), 0)
    wind(a, t, 0.5 * key(t, (0, 1), (1.6, 1), (2.6, 0), (3, 0)), 1.5, lean=(key(t, (0, 0), (1.0, 9), (1.3, -22), (1.6, -14), (3.0, -15)), 0))
    return a


# ---------------------------------------------------------------- the Tollgate
def doors(a, left, right=None, ring=0.0):
    """Degrees each is open, to the front. `ring`: how far the rings swing off them."""
    right = left if right is None else right
    a.body(up=-0.03)                                      # its joints a little unlocked, or nothing of it could give
    a.turn("DoorL", "Z", left), a.turn("DoorR", "Z", -right)
    a.turn("RingL", "X", ring), a.turn("RingR", "X", ring)


def gate_idle(rig, t):
    """It waits as only stone can. Now and then a door comes open a hand's width, as if somebody were looking out, and shuts."""
    a = Act(rig)
    look = key(t, (0, 0), (1.0, 0), (1.5, 9), (2.4, 10), (2.62, 0), (6.0, 0))
    other = key(t, (0, 0), (3.6, 0), (4.0, 6), (4.6, 6), (4.75, 0), (6.0, 0))
    doors(a, look, other, 5 * math.sin(TAU * t) * key(t, (0, 0), (2.6, 0), (2.7, 1), (3.6, 0.1), (4.7, 0.1), (4.8, 1), (5.8, 0), (6.0, 0)))
    a.body(roll=0.35 * math.sin(TAU * t / 6))
    return a


def gate_go(rig, u, fast):
    """All its weight goes over one post while the other swings, as anybody walks a wardrobe across a room. The doors stay shut until it has somebody."""
    a = Act(rig)
    s = math.sin(TAU * u)
    a.body(roll=1.5 * s, left=0.095 * s, yaw=(1.4 + 0.6 * fast) * math.cos(TAU * u), up=-0.05 - 0.02 * fast + 0.02 * math.cos(2 * TAU * u), pitch=-(1 + 4 * fast))
    doors(a, 7 + 3 * fast + 6 * math.sin(TAU * u - 0.5), 7 + 3 * fast - 6 * math.sin(TAU * u - 0.5), 12 * math.sin(2 * TAU * u))
    a.turn("Crown", "Y", -0.8 * s)
    return a


def gate_clap(rig, t):
    """Both doors come open, it leans over somebody, and shuts. They meet at 0.40 s, 1.4 long."""
    a = Act(rig)
    d = key(t, (0, 0), (0.24, 85), (0.29, 83), (0.40, 16), (0.44, 21), (0.60, 18), (1.0, 30), (1.4, 0))
    doors(a, d, d, key(t, (0, 0), (0.24, -30), (0.42, 40), (0.6, -14), (0.8, 6), (1.4, 0)))
    a.body(ahead=key(t, (0, 0), (0.18, -0.16), (0.38, 0.58), (0.7, 0.50), (1.4, 0)), pitch=key(t, (0, 0), (0.18, 4), (0.39, -11), (0.7, -9), (1.4, 0)), up=key(t, (0, 0), (0.39, -0.14), (0.7, -0.12), (1.4, 0)))
    return a


def gate_swat(rig, t):
    """One door, thrown open in somebody's face. Lands at 0.30 s, 1.1 long."""
    a = Act(rig)
    doors(a, key(t, (0, 0), (0.12, -7), (0.30, 80), (0.36, 87), (0.55, 80), (0.9, 8), (1.1, 0)), key(t, (0, 0), (0.12, 0), (0.30, 9), (0.7, 3), (1.1, 0)), key(t, (0, 0), (0.2, 28), (0.36, -40), (0.6, 14), (1.1, 0)))
    a.body(yaw=key(t, (0, 0), (0.13, 4), (0.30, -6), (0.55, -4), (1.1, 0)), ahead=key(t, (0, 0), (0.13, -0.08), (0.30, 0.26), (0.6, 0.20), (1.1, 0)), pitch=key(t, (0, 0), (0.30, -4), (1.1, 0)), up=key(t, (0, 0), (0.13, -0.08), (0.30, -0.15), (0.6, -0.12), (1.1, 0)))
    return a


def gate_stamp(rig, t):
    """A post comes up off the ground, paw and all, and goes down on something. Lands at 0.33 s, 1.2 long."""
    a = Act(rig)
    h = foot(rig, "R")
    m = key(t, (0, 0), (0.05, 1), (0.70, 1), (1.2, 0))
    spot = key(t, (0, h), (0.20, h + (-0.06, -0.55, 0.72)), (0.26, h + (-0.05, -0.80, 0.58)), (0.33, h + (-0.02, -0.90, 0.0)), (0.62, h + (-0.02, -0.90, 0.0)), (0.9, h + (-0.04, -0.45, 0.16)), (1.2, h))
    a.own["R"] = (m, spot, rot("X", key(t, (0, 0), (0.20, -24), (0.33, 0), (1.2, 0))), key(t, (0, 0), (0.2, -0.6), (0.31, 0), (1.2, 0)))
    a.body(left=key(t, (0, 0), (0.16, 0.03), (0.7, 0.02), (1.2, 0)), roll=key(t, (0, 0), (0.18, 1.5), (0.33, 0), (0.5, 1), (1.2, 0)), ahead=key(t, (0, 0), (0.20, -0.10), (0.33, 0.34), (0.7, 0.30), (1.2, 0)), pitch=key(t, (0, 0), (0.20, 4), (0.33, -7), (0.7, -5), (1.2, 0)), up=key(t, (0, 0), (0.33, -0.13), (0.7, -0.10), (1.2, 0)))
    d = key(t, (0, 0), (0.24, 0), (0.36, 9), (0.6, 4), (1.2, 0))
    doors(a, d, d * 0.7, key(t, (0, 0), (0.33, -16), (0.45, 22), (0.7, -8), (1.2, 0)))
    return a


def gate_hit(rig, t):
    a = Act(rig)
    k = key(t, (0, 0), (0.05, 1), (0.16, -0.25), (0.35, 0))
    a.body(ahead=-0.03 * k, pitch=1.0 * k, up=-0.05 * abs(k)), doors(a, 10 * max(k, 0), 5 * max(k, 0), 22 * k)
    return a


def gate_roar(rig, t):
    """It knocks: both rings, three times, then the doors open all the way, and there is nothing behind them but the road."""
    a = Act(rig)
    k = sum(max(0.0, 1 - abs(t - at) / 0.14) for at in (0.30, 0.62, 0.94))
    d = key(t, (0, 0), (1.15, 0), (1.55, 87), (1.62, 82), (1.95, 84), (2.18, 0), (2.4, 0))
    doors(a, d, d, -52 * k + key(t, (0, 0), (2.15, 0), (2.22, 30), (2.4, 0)))
    a.body(pitch=key(t, (0, 0), (1.2, 0), (1.55, 2.5), (1.95, 2), (2.18, -2), (2.4, 0)), up=key(t, (0, 0), (1.2, 0), (1.5, -0.05), (2.0, -0.05), (2.4, 0)))
    return a


def gate_die(rig, t):
    """It goes over backward, all of a piece, the way a wall does (the game takes it apart on the way down)."""
    a = Act(rig)
    lean = key(t, (0, 0), (0.30, 0), (0.62, 3), (0.95, 18), (1.22, 48), (1.42, 87.5), (1.52, 84.5), (1.62, 87.5), (2.8, 87.5))
    go = tilt(a, rot("X", -lean), np.array((0.0, 0.62, 0.0)))
    m = key(t, (0, 0), (0.12, 1), (2.8, 1))
    for leg in rig.legs:
        a.own[leg] = (m, go(foot(rig, leg)), rot("X", -lean), 0)
    doors(a, key(t, (0, 0), (0.6, 5), (1.2, 30), (1.42, 2), (1.55, 14), (1.75, 0), (2.8, 0)), key(t, (0, 0), (0.6, 9), (1.2, 44), (1.46, 3), (1.6, 18), (1.84, 0), (2.8, 0)), 0)
    return a


# name: act, seconds, where the blow lands. `Leap` is stretched over the time a leap takes.
CLIPS = {
    "Clatter": {"Idle": (clatter_idle, 6.0), "Attack": (clatter_bite, 0.5, 0.17), "AttackL": (clatter_rake, 0.6, 0.17), "AttackBite": (clatter_whip, 0.65, 0.23), "Leap": (clatter_leap, 1.0), "Hit": (clatter_hit, 0.32), "Roar": (clatter_roar, 1.5),
                "Death": (clatter_die, 1.4)},
    "WidowFig": {"Idle": (fig_idle, 6.0), "Attack": (lambda r, t: fig_lash(r, t, "L"), 1.15, 0.30), "AttackL": (lambda r, t: fig_lash(r, t, "R"), 1.15, 0.30), "AttackBite": (fig_slam, 1.5, 0.47), "Hit": (fig_hit, 0.55), "Roar": (fig_roar, 2.4), "Death": (fig_die, 3.0)},
    "Tollgate": {"Idle": (gate_idle, 6.0), "Attack": (gate_clap, 1.4, 0.40), "AttackL": (gate_swat, 1.1, 0.30), "AttackBite": (gate_stamp, 1.2, 0.33), "Hit": (gate_hit, 0.35), "Roar": (gate_roar, 2.4), "Death": (gate_die, 2.8)},
}
GO = {"Clatter": clatter_go, "WidowFig": fig_go, "Tollgate": gate_go}
