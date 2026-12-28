"""How the dead move (docs/design/undead.md). Nothing in them breathes or tires. They hold quite still, and then a joint goes, quick and exact, as if it had been
pulled by a string; what they wear comes after them by itself (swing.py). The lich: slow, upright, sure of it; its staff walks with it; its left hand is never at rest.
The wraith has no weight at all: it hangs, and is suddenly somewhere else."""
import math

import numpy as np

from rig import Act, rot

TAU = 2 * math.pi
key = jerk = None                                         # acts.py's, given by it
SIDES = (("L", 1), ("R", -1))


def bump(t, a, b, c, d):
    return key(t, (a, 0), (b, 1), (c, 1), (d, 0)) if a < t < d else 0.0


def unit(v):
    return v / max(np.linalg.norm(v), 1e-9)


def lay(rig, s, fingers, thumb):
    """How a hand lies whose fingers point one way and whose thumb is on the other side of it: each a direction (its left, behind it, up)."""
    h = lambda n: rig.head[rig.at[f"Arm{s}_{n}"]]
    f = unit(np.mean([h(f"F{q}a") for q in (1, 2, 3, 4)], 0) - h("Hand"))
    t = h("F1a") - h("F4a")
    t = unit(t - f * (t @ f))
    f2 = np.asarray(fingers, float)
    t2 = unit(np.asarray(thumb, float))
    f2 = unit(f2 - t2 * (f2 @ t2))                         # what it holds comes first
    return np.stack([f2, t2, np.cross(f2, t2)], 1) @ np.stack([f, t, np.cross(f, t)], 1).T


def hand(rig, s):
    return rig.head[rig.at[f"Arm{s}_Hand"]]


def spine(a, ahead=0.0, turn=0.0, lean=0.0):
    for b, k in (("Spine1", 0.25), ("Spine2", 0.35), ("Chest", 0.40)):
        a.turn(b, "X", ahead * k), a.turn(b, "Z", turn * k), a.turn(b, "Y", lean * k)


def head(a, up=0.0, turn=0.0, lean=0.0):
    for b, k in (("Neck", 0.45), ("Head", 0.55)):
        a.turn(b, "X", -up * k), a.turn(b, "Z", turn * k), a.turn(b, "Y", lean * k)


def fingers(a, s, *deg):
    """Each finger's own curl, thumb first."""
    rig = a.rig
    for q, d in enumerate(deg):
        for part, k in (("a", 1.0), ("b", 1.2)):
            i = rig.at[f"Arm{s}_F{q}{part}"]
            axis = next(x for b, c, x in rig.fingers["Arm" + s] if i in (b, c))
            a.R[i] = rot(axis, -d * k) @ a.R[i]


def play(t, *shut):
    """Fingers that go over something nobody sees, one after the other."""
    return [d + 11 * math.sin(TAU * t / 1.9 - 0.8 * q) + 6 * math.sin(TAU * t / 0.83 - 1.7 * q) for q, d in enumerate(shut)]


REST_R, REST_L = (-0.40, -0.36, 1.20), (0.36, -0.34, 1.26)    # its hands as it stands: the right one on the staff


def staff(a, spot, lean=(0.0, 0.0), much=1.0, face=0.0):
    """Its right hand holds the staff there; the staff leans so far ahead and to its left (degrees); `face`: the fist turned about it."""
    up = rot("Y", lean[1]) @ rot("X", lean[0]) @ np.array((0, 0, 1.0))
    a.own["ArmR"] = (much, np.asarray(spot, float), lay(a.rig, "R", rot("Z", face) @ np.array((0.45, -1.0, 0)), up), 1.0)


def free(a, spot, point, thumb, much=1.0):
    a.own["ArmL"] = (much, np.asarray(spot, float), lay(a.rig, "L", point, thumb), 0.0)


def lich_idle(rig, t):
    """It stands as if it had been stood there. The head goes to you all at once; the left hand counts."""
    a = Act(rig)
    R = 10.0
    slow = math.sin(TAU * t / 5)
    say = bump(t, 6.2, 6.4, 8.3, 8.6)                         # it says something, to nobody
    look = key(t, (0, 0), (1.9, 0), (2.05, 27), (4.4, 25), (4.52, -19), (6.1, -17), (6.35, 4), (9.0, 4), (9.15, 0), (R, 0))
    tip = key(t, (0, 0), (2.6, 0), (2.72, 15), (4.4, 14), (4.5, 0), (6.9, 0), (7.02, -9), (8.6, -8), (8.75, 0), (R, 0))
    a.body(left=0.010 * slow, up=-0.058 + 0.003 * slow, roll=0.5 * slow)
    spine(a, 1.0 + 0.8 * math.sin(TAU * t / 5 + 1), 0.10 * look, 0.4 * slow)
    head(a, up=2 - 6 * say + 1.2 * math.sin(TAU * t / 3.33), turn=look, lean=tip)
    a.turn("Jaw", "X", 2 + say * (8 + 7 * math.sin(TAU * t / 0.37) * math.sin(TAU * t / 1.0) + 3 * math.sin(TAU * t / 0.29)))
    staff(a, np.array(REST_R) + (0.004 * slow, 0, 0), (2 + 0.6 * slow, 3))
    q = key(t, (0, 0), (2.4, 0), (3.2, 1), (4.0, 1), (5.0, 0), (R, 0))          # turns its palm up and looks into it
    free(a, np.array(REST_L) + (0.03 * q + 0.008 * slow, -0.05 * q, 0.08 * q + 0.012 * math.sin(TAU * t / 2.5)), (0.10 - 0.3 * q, -1, -0.35 + 0.5 * q), (-1 + 1.9 * q, -0.2, 0.55 + 0.2 * q))
    fingers(a, "L", *play(t, 14, 24, 30, 36, 40))
    return a


def lich_go(rig, u, fast):
    """Walking it is a procession of one. In a hurry it lies on the air and comes on with everything it wears streaming after it."""
    a = Act(rig)
    p, slow = TAU * u, 1 - fast
    w, drop = math.sin(p - 0.2), math.cos(2 * p - 0.5)
    a.body(left=0.022 * w, up=-0.095 - 0.010 * drop * slow - 0.035 * fast + 0.022 * fast * math.sin(2 * p), roll=1.4 * w, yaw=-4 * math.cos(p) * (1 + fast), pitch=-17 * fast, ahead=0.05 * fast)
    spine(a, 2 + 9 * fast, 7 * math.cos(p - 0.2) * (1 + 0.5 * fast), -2.0 * w)
    head(a, up=1 + 24 * fast + 1.0 * drop, turn=-3.5 * math.cos(p - 0.2) * (1 + fast), lean=1.2 * w)
    a.turn("Jaw", "X", 2 + 13 * fast + 2 * fast * math.sin(2 * p))
    # the staff goes down with the left foot, stays where it was put, and is carried on to the next place
    q, duty = (u + 0.02) % 1.0, 0.42
    far = min(0.27, rig.rules["walk"] * getattr(rig, "round", 1.2) * duty / 2)
    if q < duty:
        y, z, lean = -0.44 - far + 2 * far * q / duty, 0.0, 9 - 20 * q / duty
    else:
        h = (q - duty) / (1 - duty)
        e = h * h * (3 - 2 * h)
        y, z, lean = -0.44 + far - 2 * far * e, 0.085 * math.sin(math.pi * h), -11 + 20 * e
    walk_ = np.array((-0.38, y, 1.185 + z)), lean
    run_ = np.array((-0.44, -0.20 - 0.05 * math.sin(p), 1.12 + 0.025 * drop)), 62.0 + 4 * math.sin(p)
    staff(a, walk_[0] * slow + run_[0] * fast, (walk_[1] * slow + run_[1] * fast, 3 - 6 * fast))
    s = math.cos(p - 0.5)
    free(a, np.array((0.34, -0.30 + 0.05 * s, 1.22 + 0.01 * drop)) * slow + np.array((0.52, 0.22 + 0.07 * s, 1.16 + 0.03 * drop)) * fast, np.array((0.10, -1, -0.35)) * slow + np.array((0.5, 0.75, -0.55)) * fast, np.array((-1, -0.2, 0.55)) * slow + np.array((0.2, -0.6, 0.9)) * fast)
    fingers(a, "L", *[k * slow + (8 + 5 * i) * fast for i, k in enumerate(play(2 * u, 14, 24, 30, 36, 40))])
    return a


def lich_strike(rig, t):
    """The staff's head comes round and over like a flail, all from the hips. Lands at 0.38 s, 1.15 long."""
    a = Act(rig)
    h = np.array(REST_R)
    way = key(t, (0, 0), (0.22, 1), (0.39, -0.9), (0.52, -1.1), (0.78, -0.75), (1.15, 0))
    hips = key(t, (0, 0), (0.17, 1), (0.33, -0.8), (0.55, -0.9), (1.15, 0))
    spot = key(t, (0, h), (0.12, (-0.52, -0.25, 1.35)), (0.23, (-0.55, 0.06, 1.62)), (0.31, (-0.42, -0.42, 1.66)), (0.38, (-0.10, -0.62, 1.36)), (0.47, (0.18, -0.52, 1.18)), (0.78, (0.08, -0.46, 1.16)), (1.15, h))
    staff(a, spot, (key(t, (0, 2), (0.23, -42), (0.31, 22), (0.38, 74), (0.50, 86), (0.78, 58), (1.15, 2)), key(t, (0, 3), (0.23, -38), (0.31, -20), (0.38, 10), (0.50, 48), (0.78, 34), (1.15, 3))), face=key(t, (0, 0), (0.23, -40), (0.38, 10), (0.50, 55), (1.15, 0)))
    a.body(ahead=key(t, (0, 0), (0.2, -0.07), (0.38, 0.15), (0.6, 0.12), (1.15, 0)), up=key(t, (0, -0.058), (0.2, -0.05), (0.38, -0.10), (0.7, -0.06), (1.15, -0.058)), yaw=-14 * hips, pitch=key(t, (0, 0), (0.2, 3), (0.38, -8), (1.15, 0)))
    spine(a, key(t, (0, 1), (0.2, -7), (0.39, 17), (0.6, 13), (1.15, 1)), -34 * way, 5 * way)
    head(a, up=key(t, (0, 2), (0.2, 3), (0.39, 12), (1.15, 2)), turn=36 * way, lean=-5 * way)
    a.turn("Jaw", "X", key(t, (0, 2), (0.2, 6), (0.36, 24), (0.6, 14), (1.15, 2)))
    free(a, key(t, (0, REST_L), (0.22, (0.38, -0.52, 1.42)), (0.42, (0.62, 0.02, 1.30)), (0.78, (0.55, -0.08, 1.24)), (1.15, REST_L)), key(t, (0, (0.10, -1, -0.35)), (0.22, (0.1, -1, 0.4)), (0.42, (0.9, 0.2, -0.3)), (1.15, (0.10, -1, -0.35))), key(t, (0, (-1, -0.2, 0.55)), (0.42, (0, -0.8, 0.6)), (1.15, (-1, -0.2, 0.55))))
    fingers(a, "L", *key(t, (0, (14, 24, 30, 36, 40)), (0.25, (5, 8, 10, 14, 18)), (0.5, (20, 40, 45, 50, 52)), (1.15, (14, 24, 30, 36, 40))))
    return a


def lich_bolt(rig, t):
    """Its left hand draws something out of the air behind it, closes on it, and lets you have it. Leaves the hand at 0.52 s, 1.35 long."""
    a = Act(rig)
    way = key(t, (0, 0), (0.30, 1), (0.52, -1), (0.72, -1.08), (0.95, -0.7), (1.35, 0))
    spot = key(t, (0, REST_L), (0.14, (0.50, -0.20, 1.42)), (0.30, (0.44, 0.10, 1.74)), (0.40, (0.40, 0.02, 1.76)), (0.52, (0.12, -0.74, 1.66)), (0.70, (0.10, -0.76, 1.64)), (0.95, (0.22, -0.58, 1.48)), (1.35, REST_L))
    tremble = 0.006 * math.sin(TAU * 21 * t) * bump(t, 0.2, 0.32, 0.44, 0.5)
    free(a, spot + np.array((tremble, 0, tremble)), key(t, (0, (0.10, -1, -0.35)), (0.30, (0.15, 0.1, 1)), (0.42, (0.1, 0, 1)), (0.52, (0, -0.75, 0.66)), (0.72, (0, -0.55, 0.85)), (1.35, (0.10, -1, -0.35))), key(t, (0, (-1, -0.2, 0.55)), (0.30, (-1, 0.2, 0.1)), (0.52, (-1, 0, 0.1)), (0.8, (-1, 0, 0.2)), (1.35, (-1, -0.2, 0.55))))
    fingers(a, "L", *key(t, (0, (14, 24, 30, 36, 40)), (0.22, (4, 2, 2, 4, 8)), (0.42, (34, 52, 52, 52, 54)), (0.52, (-8, -6, -4, -6, -10)), (0.75, (-4, 0, 2, 4, 2)), (1.35, (14, 24, 30, 36, 40))))
    a.body(ahead=key(t, (0, 0), (0.3, -0.06), (0.52, 0.10), (0.75, 0.08), (1.35, 0)), up=key(t, (0, -0.058), (0.3, -0.066), (0.52, -0.105), (1.35, -0.058)), yaw=9 * way, pitch=key(t, (0, 0), (0.3, 3), (0.52, -4), (1.35, 0)))
    spine(a, key(t, (0, 1), (0.3, -9), (0.52, 9), (0.8, 7), (1.35, 1)), 30 * way, -4 * way)
    head(a, up=key(t, (0, 2), (0.3, -7), (0.52, 4), (1.35, 2)), turn=-36 * way, lean=key(t, (0, 0), (0.3, 9), (0.52, -4), (1.35, 0)))
    a.turn("Jaw", "X", key(t, (0, 2), (0.3, 4), (0.50, 27), (0.8, 18), (1.35, 2)))
    staff(a, key(t, (0, REST_R), (0.3, (-0.44, -0.40, 1.20)), (0.52, (-0.52, -0.10, 1.22)), (0.8, (-0.50, -0.14, 1.21)), (1.35, REST_R)), (key(t, (0, 2), (0.3, 8), (0.52, -12), (0.8, -9), (1.35, 2)), key(t, (0, 3), (0.52, -6), (1.35, 3))))
    return a


def lich_call(rig, t):
    """The great one: it lifts off its heels, everything on it lifts with it, the staff goes up in both hands and down into the ground. The blow at 1.45 s, 2.9 long."""
    a = Act(rig)
    up = key(t, (0, 0), (0.35, 0.15), (1.0, 0.9), (1.25, 1), (1.45, 0), (2.9, 0))
    down = key(t, (0, 0), (1.25, 0), (1.45, 1), (1.53, 0.9), (2.1, 0.85), (2.9, 0))
    shake = math.sin(TAU * 11 * t) * bump(t, 0.55, 0.9, 1.2, 1.35)
    spot = key(t, (0, REST_R), (0.5, (-0.26, -0.46, 1.42)), (1.0, (-0.12, -0.42, 1.80)), (1.25, (-0.10, -0.40, 1.88)), (1.45, (-0.12, -0.50, 1.19)), (2.1, (-0.12, -0.50, 1.185)), (2.9, REST_R)) + np.array((0.003, 0, 0.002)) * shake
    staff(a, spot, (key(t, (0, 2), (1.0, -5), (1.25, -7), (1.45, 0), (2.1, 0), (2.9, 2)), key(t, (0, 3), (1.0, 0), (2.1, 0), (2.9, 3))))
    left = key(t, (0, REST_L), (0.45, (0.55, -0.40, 1.50)), (0.95, (0.60, -0.16, 1.98)), (1.25, (0.58, -0.10, 2.02)), (1.45, (0.52, -0.42, 1.08)), (1.75, (0.56, -0.44, 1.30)), (2.2, (0.50, -0.46, 1.52)), (2.9, REST_L))
    free(a, left + np.array((0.004, 0.003, 0)) * shake, key(t, (0, (0.10, -1, -0.35)), (0.95, (0.35, -0.2, 1)), (1.25, (0.35, -0.1, 1)), (1.45, (0.3, -1, -0.2)), (2.2, (0.2, -0.6, 0.8)), (2.9, (0.10, -1, -0.35))), key(t, (0, (-1, -0.2, 0.55)), (0.95, (-0.6, -0.8, 0)), (1.45, (-1, -0.2, 0)), (1.8, (0.9, 0.2, 0.3)), (2.2, (0.9, 0.3, 0)), (2.9, (-1, -0.2, 0.55))))     # and then draws them up out of it
    fingers(a, "L", *key(t, (0, (14, 24, 30, 36, 40)), (0.95, (0, 6, 4, 8, 12)), (1.45, (-6, -4, -4, -4, -4)), (1.75, (10, 14, 16, 18, 20)), (2.2, (30, 42, 46, 50, 52)), (2.9, (14, 24, 30, 36, 40))))
    a.body(up=-0.058 + 0.012 * up - 0.10 * down, ahead=0.04 * down - 0.03 * up, pitch=3 * up - 6 * down)
    spine(a, 1 - 15 * up + 14 * down, 0, 0.6 * shake)
    head(a, up=2 + 17 * up + 3 * down, turn=key(t, (0, 0), (1.5, 0), (1.9, 9), (2.3, -7), (2.9, 0)), lean=1.5 * shake)
    a.turn("Jaw", "X", 2 + 24 * up + 8 * down + 5 * shake * up)
    return a


def lich_hit(rig, t):
    a = Act(rig)
    k = key(t, (0, 0), (0.06, 1), (0.17, -0.3), (0.28, 0.14), (0.45, 0))
    a.body(ahead=-0.05 * k, up=-0.058 - 0.02 * abs(k), pitch=2 * k, roll=2 * k)
    spine(a, 1 - 9 * k, 12 * k, 4 * k), head(a, up=2 - 6 * k, turn=22 * k, lean=-16 * k)
    a.turn("Jaw", "X", 2 + 20 * abs(k))
    staff(a, np.array(REST_R) + np.array((-0.02, 0.05, 0.02)) * k, (2 - 7 * k, 3 - 5 * k))
    free(a, np.array(REST_L) + np.array((0.07, 0.05, 0.07)) * k, (0.10, -1, -0.35 + 0.5 * k), (-1, -0.2, 0.55))
    fingers(a, "L", *[q - 20 * max(0.0, k) for q in (14, 24, 30, 36, 40)])
    return a


def lich_laugh(rig, t):
    """It has seen you, and it is glad: the head goes back, the jaw clacks, the shoulders go with it."""
    a = Act(rig)
    on = bump(t, 0.15, 0.55, 2.0, 2.6)
    clack = max(0.0, math.sin(TAU * 5.2 * t)) * bump(t, 0.45, 0.6, 1.9, 2.1)
    a.body(up=-0.058 + 0.012 * clack * on, pitch=3 * on, ahead=-0.03 * on)
    spine(a, 1 - 12 * on + 2.5 * clack, 6 * on, 0)
    head(a, up=2 + 21 * on - 5 * clack, turn=key(t, (0, 0), (0.6, -10), (1.3, 12), (1.9, -4), (2.6, 0)), lean=7 * on * math.sin(TAU * t / 1.6))
    a.turn("Jaw", "X", 2 + 9 * on + 19 * clack)
    for s, k in SIDES:
        a.turn(f"Shoulder{s}", "Y", -k * 4.5 * clack)
    staff(a, key(t, (0, REST_R), (0.55, (-0.50, -0.28, 1.20)), (2.0, (-0.50, -0.28, 1.20)), (2.6, REST_R)), (2 + 3 * on, 3 - 9 * on))
    free(a, key(t, (0, REST_L), (0.55, (0.58, -0.36, 1.42)), (2.0, (0.60, -0.34, 1.44)), (2.6, REST_L)), (0.10 + 0.5 * on, -1, -0.35 + 0.8 * on), (-1 + 1.9 * on, -0.2 + 0.3 * on, 0.55))
    fingers(a, "L", *[q * (1 - 0.6 * on) + 5 * clack for q in (14, 24, 30, 36, 40)])
    return a


def lich_die(rig, t):
    """What held it together lets go: it looks at its hand, the light goes, and it comes straight down inside its own robe, the skull last."""
    a = Act(rig)
    see = bump(t, 0.05, 0.35, 0.85, 1.15)
    f = lambda a_, b_: float(np.clip((t - a_) / (b_ - a_), 0, 1)) ** 2       # falls as things fall
    knees, trunk, skull = f(0.95, 1.38), f(1.05, 1.60), f(1.30, 1.72)
    rattle = 0.02 * bump(t, 1.60, 1.66, 1.68, 1.78) + 0.010 * bump(t, 1.80, 1.84, 1.86, 1.93)
    up = lambda k: rig.head[rig.at[k]][2]
    a.body(up=-0.058 - (up("Body") - 0.20) * knees + rattle, pitch=16 * trunk, roll=-22 * trunk, yaw=10 * trunk, ahead=-0.16 * trunk)
    spine(a, 1 + 6 * see - 6 * trunk, 14 * trunk, -48 * trunk)
    head(a, up=-13 * see - 8 * trunk - 6 * skull, turn=16 * see + 38 * skull, lean=8 * see - 34 * skull)
    a.turn("Jaw", "X", key(t, (0, 2), (0.4, 6), (0.95, 9), (1.2, 26), (1.72, 14), (3.0, 16)))
    for i, (s, k) in enumerate(SIDES):
        h = rig.head[rig.at[f"{s}_Hand"]]
        q = f(1.0 + 0.05 * i, 1.42 + 0.05 * i)
        a.own[s] = (min(1.0, 3 * q), h + np.array((k * 0.10, -0.34 + 0.16 * i, 0.02 + 0.17 * (1 - q))) * q, rot("Z", k * 34 * q), 0.1 * q)
    staff(a, key(t, (0, REST_R), (0.95, REST_R), (1.30, (-0.52, -0.40, 0.98)), (1.62, (-0.66, -0.06, 0.14)), (3.0, (-0.66, -0.06, 0.13))), (key(t, (0, 2), (0.9, 5), (1.1, 20), (1.2, 36), (1.32, 52), (1.62, 89), (1.70, 87), (1.78, 90), (3.0, 90)), key(t, (0, 3), (0.9, 0), (1.62, -4), (3.0, -4))))
    m = key(t, (0, 0), (0.95, 0), (1.25, 1), (3.0, 1))
    free(a, key(t, (0, REST_L), (0.35, (0.24, -0.42, 1.44)), (0.90, (0.23, -0.42, 1.43)), (1.25, (0.45, -0.44, 0.92)), (1.60, (0.50, 0.02, 0.12)), (3.0, (0.50, 0.02, 0.10))), key(t, (0, (0.10, -1, -0.35)), (0.35, (-0.3, -0.5, 0.8)), (0.9, (-0.3, -0.5, 0.8)), (1.5, (0.5, -1, -0.1)), (3.0, (0.5, -1, -0.05))), key(t, (0, (-1, -0.2, 0.55)), (0.35, (0.9, -0.2, 0.3)), (0.9, (0.9, -0.2, 0.3)), (1.5, (-1, -0.4, 0.2)), (3.0, (-1, -0.5, 0.1))))
    fingers(a, "L", *[q * (1 - see) + (6 + 4 * i) * see - 14 * m for i, q in enumerate((14, 24, 30, 36, 40))])
    a.lies = t > 1.2
    return a


# ---------------------------------------------------------------- the ones with weapons in their hands
# Each: how it holds what it has when nothing happens (its wrist, where the blade points, where the knuckles point), and its left hand: a board, the same shaft
# further along (`gap`, metres towards the point), or nothing. Places are for one of 1.70 and grow with it.
ARMED = {
    "Skeleton": {"rest": ((-0.36, -0.24, 0.98), (-0.12, -0.72, 0.62), (0.1, -0.7, -0.7)), "board": (0.17, -0.36, 1.12), "nerves": 1.0},
    "DeadGuard": {"rest": ((-0.30, -0.36, 0.935), (0.02, 0.03, 1.0), (0.4, -1, 0)), "gap": 0.40, "nerves": 0.6},
    "DeadKnight": {"rest": ((-0.03, -0.42, 1.025), (0.0, -0.05, -1.0), (0.0, -1, 0)), "gap": -0.15, "nerves": 0.25},
}


def size(rig):
    return rig.head[rig.at["Head"]][2] / 1.536


def armed(a, spot, blade, knuckles, left=1.0, gap=None, board=None, turned=(0.0, -1.0, 0.0), loose=None):
    """Both hands: the weapon in the right one; the left one on it too, behind its board, or `loose` somewhere (its wrist, fingers, thumb)."""
    rig = a.rig
    k, own = size(rig), ARMED[rig.who]
    spot, blade = np.asarray(spot, float) * k, unit(np.asarray(blade, float))
    a.own["ArmR"] = (1.0, spot, lay(rig, "R", knuckles, blade), 1.0)
    gap = own.get("gap") if gap is None else gap
    if loose is not None:
        a.own["ArmL"] = (left, np.asarray(loose[0], float) * k, lay(rig, "L", loose[1], loose[2]), 0.0)
        fingers(a, "L", 16, 26, 32, 36, 38)
    elif "board" in own:
        a.own["ArmL"] = (left, np.asarray(own["board"] if board is None else board, float) * k, lay(rig, "L", turned, (0.12, 0.0, 1.0)), 1.0)
    else:
        a.own["ArmL"] = (left, spot + blade * gap * k, lay(rig, "L", knuckles, blade), 1.0)


def dead_idle(rig, t):
    """Quite still, but nothing holds its bones up well: something slips, and is jerked back."""
    a = Act(rig)
    own, R = ARMED[rig.who], 8.0
    n = own["nerves"]
    slow = math.sin(TAU * t / 4)
    slip = key(t, (0, 0), (1.5, 0), (2.7, 1), (2.76, -0.25), (2.86, 0), (5.2, 0), (6.6, -0.8), (6.66, 0.2), (6.76, 0), (R, 0)) * n
    look = key(t, (0, 0), (0.9, 0), (1.0, -24), (3.4, -22), (3.5, 14), (5.9, 16), (6.0, 0), (R, 0))
    a.body(up=-0.05 - 0.012 * abs(slip), left=0.008 * slow + 0.012 * slip, roll=1.4 * slip)
    spine(a, 3 + 1.2 * slow, 0.12 * look, 5 * slip)
    head(a, up=1 - 3 * abs(slip), turn=look, lean=16 * slip + 5 * n)
    a.turn("Jaw", "X", 3 + 9 * abs(slip) + 6 * n * max(0.0, math.sin(TAU * 8 * t)) * bump(t, 3.5, 3.6, 4.0, 4.1))
    spot, blade, kn = own["rest"]
    planted = rig.who != "Skeleton"
    armed(a, np.array(spot) + (np.array((0.004 * slow, 0, 0.0)) if planted else np.array((0, 0.01 * slow, -0.03 * slip + 0.008 * slow))), np.array(blade) + (0 if planted else np.array((0, 0, -0.12 * slip))), kn, board=np.array(own.get("board", (0, 0, 0))) + (0, 0, -0.05 * abs(slip) + 0.006 * slow))
    if rig.who == "DeadGuard":
        a.own["ArmL"] = (0.0,) + a.own["ArmL"][1:]
        a.turn("ArmL_Upper", "Y", 14), a.turn("ArmL_Upper", "X", 3 * slow)
    return a


def dead_go(rig, u, fast):
    a = Act(rig)
    own, k = ARMED[rig.who], size(rig)
    n, p, slow = own["nerves"], TAU * u, 1 - fast
    w, drop = math.sin(p - 0.2), math.cos(2 * p - 0.5)
    jolt = max(0.0, math.cos(2 * p - 0.2)) ** 6                # each step goes through all of it: bone on bone
    a.body(left=0.026 * w, up=(-0.085 - 0.012 * drop - 0.012 * n * jolt + 0.02 * fast) * k, roll=2.2 * w, yaw=-6 * math.cos(p) * (1 + 0.6 * fast), pitch=-3 * slow - 15 * fast)
    spine(a, 5 + 3 * jolt * n + 9 * fast, 11 * math.cos(p - 0.2), -3.5 * w)
    head(a, up=4 - 5 * jolt * n + 20 * fast, turn=-6 * math.cos(p - 0.3), lean=(4 + 5 * w) * n)
    a.turn("Jaw", "X", 3 + 7 * jolt * n + 12 * fast)
    c = math.cos(p - 0.5)
    if rig.who == "Skeleton":
        spot = np.array((-0.36, -0.14 - 0.13 * c, 0.98 + 0.02 * drop)) * slow + np.array((-0.42, 0.10 - 0.10 * c, 1.12)) * fast
        armed(a, spot, np.array((-0.15, -0.75, 0.45 - 0.15 * c)) * slow + np.array((-0.35, 0.55, 0.62 - 0.2 * c)) * fast, np.array((0.1, -0.6, -0.8)) * slow + np.array((0.2, -0.8, 0.5)) * fast, board=np.array((0.24, -0.30 + 0.07 * c, 1.06 + 0.015 * drop)) * slow + np.array((0.15, -0.36, 1.18)) * fast, turned=np.array((0.35, -1, 0)) * slow + np.array((0, -1, 0.1)) * fast)
    elif rig.who == "DeadGuard":                              # the spear walks with it; running it is levelled
        q, duty = (u + 0.02) % 1.0, 0.42
        far = min(0.25, rig.rules["walk"] * getattr(rig, "round", 1.0) * duty / 2)
        h = (q - duty) / (1 - duty)
        e = h * h * (3 - 2 * h)
        y, z, lean = (-0.36 - far + 2 * far * q / duty, 0.0, 0.16 - 0.36 * q / duty) if q < duty else (-0.36 + far - 2 * far * e, 0.07 * math.sin(math.pi * h), -0.20 + 0.36 * e)
        spot = np.array((-0.32, y, 0.945 + z)) * slow + np.array((-0.27, 0.06 - 0.03 * c, 1.02 + 0.02 * drop)) * fast
        armed(a, spot, np.array((0.02, lean, 1.0)) * slow + np.array((0.12, -1.0, 0.10)) * fast, np.array((0.4, -1, 0)) * slow + np.array((0.5, 0.05, -0.8)) * fast, left=fast, gap=0.46)
        a.turn("ArmL_Upper", "X", (22 * c - 4) * slow), a.turn("ArmL_Upper", "Y", 14 * slow), a.turn("ArmL_Fore", "X", (10 * math.cos(p - 1.1) - 12) * slow)
    else:                                                     # its sword on its shoulder; running it drags behind, both hands on it
        spot = np.array((-0.27, -0.27, 1.17 + 0.012 * drop)) * slow + np.array((-0.36, -0.02, 0.93 + 0.02 * drop)) * fast
        armed(a, spot, np.array((-0.10, 0.80, 0.55)) * slow + np.array((-0.42, 0.88, -0.12 + 0.05 * w)) * fast, np.array((0.15, -0.6, 0.8)) * slow + np.array((-0.2, -0.3, -1)) * fast, loose=(np.array((0.33, -0.06 + 0.17 * c, 0.86)) * slow + np.array((0.34, -0.26 + 0.12 * c, 1.02)) * fast, (0.0, -0.45 - 0.3 * c, -1), (-0.6, -0.8, 0.2)))
    return a


def blow(rig, t, long, hit, hold, ahead=0.12, turn=35.0, sink=0.06, bend=14.0, side=1.0, step=0.30, lead="L", **left):
    """A cut or a thrust. `hold`: when, wrist, where the blade points, where the knuckles point. The hips go first, the back after them, the weapon last.
    turn: how far it winds up, `side` 1 from its right; `left`: board, turned, gap or loose, each a list of (when, what)."""
    a = Act(rig)
    own = ARMED[rig.who]
    spot, blade, kn = own["rest"]
    hold = [(0, spot, blade, kn), *hold, (long, spot, blade, kn)]
    wind, after = 0.60 * hit, hit + 0.10 * long
    way = side * key(t, (0, 0), (wind, 1), (hit, -0.75), (after, -1.0), (after + 0.22 * long, -0.75), (long, 0))
    hips = side * key(t, (0, 0), (wind * 0.8, 1), (hit * 0.88, -0.75), (after, -0.85), (long, 0))
    a.body(ahead=key(t, (0, 0), (wind, -0.4 * ahead), (hit, ahead), (after + 0.15 * long, 0.85 * ahead), (long, 0)), up=-0.05 - key(t, (0, 0), (wind, 0.2 * sink), (hit, sink), (after + 0.15 * long, 0.8 * sink), (long, 0)), yaw=-0.40 * turn * hips, pitch=key(t, (0, 0), (wind, 2.5), (hit, -7), (long, 0)))
    spine(a, 3 + key(t, (0, 0), (wind, -0.5 * bend), (hit, bend), (after, 1.1 * bend), (long, 0)), -turn * way, 0.12 * turn * way)
    head(a, up=1 + key(t, (0, 0), (wind, 0.3 * bend), (hit, 0.6 * bend), (long, 0)), turn=1.0 * turn * way + 0.35 * turn * hips, lean=5 * own["nerves"] - 0.1 * turn * way)
    a.turn("Jaw", "X", key(t, (0, 3), (wind, 8), (hit * 0.95, 26), (after, 12), (long, 3)))
    k_ = size(rig)                                            # one foot goes with it, and comes back when it is over
    foot = key(t, (0, 0), (wind, 0), (hit * 0.97, 1), (long - 0.42 * long * 0.8, 1), (long * 0.92, 0), (long, 0))
    up = 0.10 * bump(t, wind, (wind + hit) / 2, (wind + hit) / 2 + 0.01, hit * 0.97) + 0.05 * bump(t, long * 0.664, long * 0.78, long * 0.80, long * 0.92)
    if t < long * 0.95:
        for s, k in SIDES:
            q = 1 if s == lead else -0.35                     # the other one is already a little behind it
            a.own[s] = (1.0, rig.head[rig.at[f"{s}_Hand"]] + np.array((k * 0.03 * foot, -step * q * foot, up * (s == lead) + 0.02 * (s != lead) * bump(t, 0.02, wind * 0.5, wind * 0.6, wind))) * k_, rot("Z", k * (4 if s == lead else 24) * foot), 0.0)
    more = {k: key(t, *v) for k, v in left.items() if k in ("board", "turned", "gap", "left")}
    if "loose" in left:
        more["loose"] = tuple(key(t, *[(q[0], q[1 + i]) for q in left["loose"]]) for i in range(3))
    armed(a, *(key(t, *[(q[0], q[1 + i]) for q in hold]) for i in range(3)), **more)
    return a


B0 = (0.17, -0.36, 1.12)


def sk_chop(rig, t):
    return blow(rig, t, 0.90, 0.29, [(0.10, (-0.38, -0.05, 1.30), (-0.2, 0.2, 1), (0, -1, 0.1)), (0.19, (-0.27, 0.10, 1.56), (0.1, 0.85, 0.45), (0, -0.4, 1)), (0.29, (-0.12, -0.56, 1.24), (0.10, -1, 0.25), (0, -0.25, -1)), (0.38, (0.02, -0.44, 0.92), (0.35, -0.8, -0.5), (0, 0.4, -1)), (0.60, (-0.05, -0.40, 0.92), (0.2, -0.9, -0.2), (0, -0.1, -1))],
                ahead=0.16, turn=34, board=[(0, B0), (0.19, (0.10, -0.46, 1.20)), (0.32, (0.34, -0.10, 1.10)), (0.6, (0.30, -0.18, 1.10)), (0.9, B0)], turned=[(0, (0, -1, 0)), (0.32, (0.9, -0.6, 0)), (0.9, (0, -1, 0))])


def sk_back(rig, t):
    """The board first, in your face, and then the blade from behind it."""
    return blow(rig, t, 1.05, 0.42, [(0.18, (-0.08, -0.20, 1.24), (0.9, 0.25, 0.35), (0.2, -1, 0)), (0.30, (0.10, -0.26, 1.26), (0.85, 0.55, 0.25), (0.6, -0.9, 0)), (0.42, (-0.24, -0.58, 1.20), (-0.05, -1, 0.05), (-1, 0, 0)), (0.52, (-0.50, -0.22, 1.16), (-0.95, -0.25, 0.1), (-0.4, 0.9, 0)), (0.72, (-0.46, -0.22, 1.10), (-0.7, -0.6, 0.2), (-0.5, 0.2, -0.4))],
                ahead=0.17, turn=30, side=-1, bend=9, board=[(0, B0), (0.10, (0.20, -0.24, 1.18)), (0.20, (0.13, -0.62, 1.30)), (0.28, (0.17, -0.55, 1.28)), (0.44, (0.32, -0.12, 1.12)), (0.75, (0.28, -0.22, 1.10)), (1.05, B0)], turned=[(0, (0, -1, 0)), (0.20, (-0.1, -1, 0.1)), (0.44, (0.8, -0.7, 0)), (1.05, (0, -1, 0))])


def sk_leap(rig, t):
    """It throws all of itself after the point."""
    a = blow(rig, t, 1.20, 0.40, [(0.24, (-0.34, 0.16, 1.18), (0.12, -1, 0.10), (0, -0.1, -1)), (0.40, (-0.10, -0.66, 1.26), (0.02, -1, 0.02), (0, -0.1, -1)), (0.52, (-0.10, -0.62, 1.20), (0.05, -1, -0.08), (0, -0.1, -1)), (0.80, (-0.26, -0.20, 1.02), (0, -1, 0.2), (0, -0.4, -1))],
             ahead=0.34, turn=44, sink=0.16, bend=19, board=[(0, B0), (0.24, (0.08, -0.46, 1.22)), (0.40, (0.42, 0.06, 1.20)), (0.6, (0.38, -0.04, 1.12)), (1.2, B0)], turned=[(0, (0, -1, 0)), (0.40, (1, 0.1, 0.2)), (1.2, (0, -1, 0))])
    return a


def gd_thrust(rig, t, high=0.0):
    z, out = 0.26 * high, -0.12 * high                         # (over somebody's board: higher, and clear of its own head)
    fall = -0.30 * high
    kn = (0.35, 0.05, -1)
    return blow(rig, t, 1.0, 0.33, [(0.12, (-0.30, -0.10, 1.10 + 0.6 * z), (0.08, -0.7, 0.7 - 0.6 * high), kn), (0.22, (-0.30, 0.22, 1.10 + z), (0.16, -1, 0.05 + fall * 0.4), kn), (0.33, (-0.10 + out, -0.42, 1.20 + 0.7 * z), (0.03, -1, 0.04 + fall), kn), (0.43, (-0.11 + out, -0.40, 1.18 + 0.6 * z), (0.03, -1, 0.02 + fall), kn), (0.62, (-0.32, -0.10, 1.06 + 0.4 * z), (0.12, -1, 0.10), kn), (0.80, (-0.29, -0.20, 1.0), (0.08, -0.6, 0.7), (0.4, -0.6, -0.4))],
                ahead=0.24, turn=30, sink=0.10, bend=10, gap=[(0, 0.40), (0.12, 0.48), (0.22, 0.52), (0.33, 0.30), (0.43, 0.30), (0.62, 0.42), (1.0, 0.40)], left=[(0, 0.0), (0.11, 1.0), (0.80, 1.0), (1.0, 0.0)])


def gd_sweep(rig, t):
    """The shaft round at knee height, all the length of it."""
    return blow(rig, t, 1.25, 0.44, [(0.14, (-0.34, -0.20, 1.12), (-0.5, -0.5, 0.6), (0.6, -0.5, -0.4)), (0.28, (-0.28, 0.06, 1.10), (-0.95, 0.25, 0.05), (0.2, -0.8, -0.3)), (0.44, (-0.14, -0.50, 0.98), (-0.12, -1, -0.32), (1, 0, 0)), (0.56, (0.04, -0.46, 1.00), (0.92, -0.45, -0.20), (0.4, 0.9, 0)), (0.80, (-0.04, -0.44, 1.0), (0.7, -0.6, 0.25), (0.6, 0.4, -0.2)), (1.02, (-0.24, -0.30, 0.95), (0.2, -0.4, 0.9), (0.7, -0.5, 0))],
                ahead=0.10, turn=48, sink=0.15, bend=12, gap=[(0, 0.40), (0.14, 0.40), (0.44, 0.34), (1.25, 0.40)], left=[(0, 0.0), (0.13, 1.0), (1.0, 1.0), (1.25, 0.0)])


def kn_cleave(rig, t):
    """From its shoulder down through whatever there is."""
    return blow(rig, t, 1.40, 0.50, [(0.16, (-0.22, -0.34, 1.20), (-0.5, -0.4, 0.6), (0.3, -1, 0)), (0.33, (-0.22, -0.14, 1.58), (-0.15, 0.80, 0.62), (0, -0.5, 1)), (0.43, (-0.12, -0.52, 1.46), (-0.12, -0.2, 1), (0.1, -1, 0)), (0.50, (-0.04, -0.66, 1.18), (0.05, -1, 0.02), (0.25, 0, -1)), (0.60, (0.02, -0.62, 0.94), (0.45, -0.75, -0.42), (0.4, 0.4, -1)), (0.88, (0.0, -0.58, 0.96), (0.3, -0.8, -0.35), (0.3, 0.2, -1)), (1.14, (0.0, -0.40, 1.02), (0.0, -0.6, -0.8), (0.0, -0.8, 0.3))],
                ahead=0.22, turn=40, sink=0.13, bend=22)


def kn_sweep(rig, t):
    """Flat, from the left, the whole of its reach: for more than one of you."""
    return blow(rig, t, 1.45, 0.50, [(0.18, (0.10, -0.32, 1.16), (0.6, -0.5, 0.5), (0.2, -1, 0)), (0.35, (0.16, -0.32, 1.26), (0.85, 0.50, 0.15), (0.6, -0.8, 0)), (0.50, (-0.08, -0.62, 1.16), (0.02, -1, -0.02), (-1, 0, 0)), (0.60, (-0.34, -0.46, 1.10), (-0.92, -0.40, -0.05), (-0.4, 0.9, 0)), (0.92, (-0.32, -0.42, 1.06), (-0.85, -0.40, -0.10), (-0.4, 0.7, -0.3)), (1.18, (-0.14, -0.36, 1.04), (-0.3, -0.5, -0.8), (-0.2, -0.9, 0.2))],
                ahead=0.17, turn=50, side=-1, sink=0.10, bend=9)


def kn_fell(rig, t):
    """Straight up, and straight down into the ground. The blow at 0.72 s."""
    a = blow(rig, t, 2.0, 0.72, [(0.25, (-0.10, -0.38, 1.35), (-0.1, -0.3, 0.95), (0, -1, 0)), (0.52, (-0.08, -0.36, 1.76), (0.0, 0.75, 0.62), (0, -0.4, 1)), (0.63, (-0.05, -0.70, 1.58), (0, -0.30, 1), (0, -1, 0)), (0.72, (-0.04, -0.68, 0.84), (0, -0.93, -0.36), (0, 0, -1)), (0.80, (-0.04, -0.67, 0.82), (0, -0.92, -0.37), (0, 0, -1)), (1.25, (-0.04, -0.64, 0.84), (0, -0.92, -0.37), (0, 0, -1)), (1.65, (-0.04, -0.44, 0.98), (0, -0.6, -0.8), (0, -0.6, 0.5))],
             ahead=0.30, turn=8, sink=0.24, bend=26)
    return a


def dead_hit(rig, t):
    a = Act(rig)
    own = ARMED[rig.who]
    n = 0.5 + 0.5 * own["nerves"]
    k = key(t, (0, 0), (0.05, 1), (0.15, -0.35), (0.24, 0.18), (0.40, 0)) * n
    a.body(ahead=-0.08 * k, up=-0.05 - 0.03 * abs(k), pitch=4 * k, roll=3 * k, yaw=8 * k)
    spine(a, 3 - 13 * k, 18 * k, 6 * k), head(a, up=1 - 8 * k, turn=34 * k, lean=5 * own["nerves"] - 24 * k)
    a.turn("Jaw", "X", 3 + 24 * abs(k))
    spot, blade, kn = own["rest"]
    firm = 0.25 if rig.who != "Skeleton" else 1.0
    armed(a, np.array(spot) + np.array((-0.10, 0.10, 0.06)) * k * firm, np.array(blade) + np.array((-0.3, 0.2, 0.2)) * k * firm, kn, board=np.array(own.get("board", (0, 0, 0))) + np.array((0.12, 0.10, 0.05)) * k)
    if rig.who == "DeadGuard":
        a.own["ArmL"] = (0.0,) + a.own["ArmL"][1:]
        a.turn("ArmL_Upper", "Y", 14 - 26 * k), a.turn("ArmL_Fore", "X", -22 * abs(k))
    return a


def dead_roar(rig, t):
    """None of them has any breath. One beats on its board, one on the ground with its spear, one lifts its sword and points it at you; and every jaw clacks."""
    a = Act(rig)
    who, own = rig.who, ARMED[rig.who]
    on = bump(t, 0.1, 0.4, 1.7, 2.2)
    beat = max(0.0, math.sin(TAU * 2.6 * (t - 0.3))) ** 1.5 * bump(t, 0.3, 0.5, 1.5, 1.7)
    clack = max(0.0, math.sin(TAU * 7 * t)) * bump(t, 0.4, 0.5, 1.6, 1.8)
    a.body(up=-0.05 - 0.05 * on + 0.02 * beat, ahead=0.05 * on, pitch=-4 * on)
    spine(a, 3 + 9 * on - 4 * beat, 8 * on * math.sin(TAU * t / 1.4), 0)
    head(a, up=1 + 13 * on + 4 * clack, turn=12 * on * math.sin(TAU * t / 1.1), lean=5 * own["nerves"] + 9 * on * math.sin(TAU * t / 0.7))
    a.turn("Jaw", "X", 3 + 9 * on + 20 * clack)
    spot, blade, kn = (np.array(q, float) for q in own["rest"])
    mix = lambda x, y: x * (1 - on) + np.array(y, float) * on
    if who == "Skeleton":
        armed(a, mix(spot, (-0.20, -0.30 - 0.05 * beat, 1.20)), mix(blade, (0.70, -0.62 + 0.35 * (1 - beat), 0.35)), mix(kn, (0.5, 0.7, -0.4)), board=mix(np.array(B0), (0.28, -0.34, 1.16)))
    elif who == "DeadGuard":
        armed(a, spot + (0, 0, 0.13 * beat), blade, kn)
        a.own["ArmL"] = (0.0,) + a.own["ArmL"][1:]
        a.turn("ArmL_Upper", "Y", 14 - 30 * on), a.turn("ArmL_Fore", "X", -40 * on)
    else:
        out = bump(t, 0.35, 0.8, 1.6, 2.1)
        up = bump(t, 0.05, 0.35, 0.45, 0.8)
        s1 = spot * (1 - out) + np.array((-0.28, -0.52, 1.36)) * out + np.array((-0.22, 0.05, 0.22)) * up
        armed(a, s1, unit(blade * (1 - out) * (1 - up) + np.array((-0.9, -0.3, 0.5)) * up + np.array((0.10, -1, 0.05 + 0.02 * clack)) * out), unit(kn * (1 - out) + np.array((0.1, 0.0, -1)) * out), left=1 - max(out, up))
        a.turn("ArmL_Upper", "Y", 14 * on), a.turn("ArmL_Fore", "X", -14 * on)
    return a


def dead_die(rig, t):
    """The strings are cut. It comes down in a heap, what it held with it."""
    a = Act(rig)
    k_ = size(rig)
    late = 0.35 if rig.who == "DeadKnight" else 0.0
    f = lambda a_, b_: float(np.clip((t - late - a_) / (b_ - a_), 0, 1)) ** 2
    reel = key(t, (0, 0), (0.12, 1), (0.40 + late, 0.6), (0.7 + late, 0), (2.6, 0))
    knees, trunk, skull = f(0.18, 0.60), f(0.26, 0.86), f(0.45, 0.95)
    rattle = 0.024 * bump(t - late, 0.86, 0.91, 0.93, 1.02) + 0.010 * bump(t - late, 1.04, 1.08, 1.10, 1.17)
    z = rig.head[rig.at["Body"]][2]
    a.body(up=-0.05 - (z - 0.17 * k_) * knees + rattle, pitch=4 * reel + 16 * trunk, roll=3 * reel - 24 * trunk, yaw=6 * reel + 10 * trunk, ahead=-0.05 * reel - 0.16 * trunk)
    spine(a, 3 - 10 * reel - 6 * trunk, 14 * reel + 14 * trunk, -48 * trunk)
    head(a, up=-9 * reel - 8 * trunk - 6 * skull, turn=-22 * reel + 38 * skull, lean=12 * reel - 34 * skull)
    a.turn("Jaw", "X", key(t, (0, 3), (0.12, 22), (0.5 + late, 12), (0.95 + late, 25), (1.1 + late, 14), (2.6, 15)))
    for i, (s, k) in enumerate(SIDES):
        h = rig.head[rig.at[f"{s}_Hand"]]
        q = f(0.22 + 0.05 * i, 0.66 + 0.05 * i)
        a.own[s] = (min(1.0, 3 * q), h + np.array((k * 0.10, -0.30 + 0.16 * i, 0.02 + 0.17 * (1 - q))) * q * k_, rot("Z", k * 34 * q), 0.1 * q)
    spot, blade, kn = (np.array(q, float) for q in ARMED[rig.who]["rest"])
    T = late
    down = (-0.58, -0.05, 0.075)
    armed(a, key(t, (0, spot), (0.15 + T, spot + (-0.03, 0.02, 0.03)), (0.52 + T, (-0.45, -0.22, 0.66)), (0.88 + T, down), (2.6, down)), key(t, (0, blade), (0.15 + T, blade), (0.55 + T, (-0.4, -0.9, 0.35)), (0.90 + T, (-0.35, -1, 0.0)), (0.96 + T, (-0.35, -1, 0.05)), (1.03 + T, (-0.35, -1, 0.0)), (2.6, (-0.35, -1, 0.0))), key(t, (0, kn), (0.15 + T, kn), (0.7 + T, (1, -0.3, 0)), (2.6, (1, -0.35, 0))),
          **({"board": key(t, (0, B0), (0.15, B0), (0.6, (0.42, -0.20, 0.45)), (0.92, (0.50, 0.02, 0.18)), (2.6, (0.50, 0.02, 0.17))), "turned": key(t, (0, (0, -1, 0)), (0.6, (0.5, -0.5, -0.6)), (0.92, (0.2, -0.1, -1)), (2.6, (0.2, -0.1, -1)))} if rig.who == "Skeleton" else
             {"left": key(t, (0, 0.0 if rig.who == "DeadGuard" else 1.0), (0.2 + T, 0.3), (0.35 + T, 1), (2.6, 1)), "loose": (key(t, (0, spot + (0.05, 0, 0.1)), (0.2 + T, (0.28, -0.36, 1.05)), (0.9 + T, (0.48, 0.02, 0.10)), (2.6, (0.48, 0.02, 0.09))), key(t, (0, (0.2, -1, -0.2)), (0.9 + T, (0.5, -1, -0.05)), (2.6, (0.5, -1, -0.05))), (-1, -0.4, 0.2))}))
    a.lies = t > 0.5 + late
    return a


# ---- the wraith ----
WR = np.array((0.33, -0.36, 1.36))                           # where its hands hang as it waits: before it, limp at the wrist
LIMP, IN = np.array((0.05, -0.62, -0.78)), np.array((-1, -0.25, 0.15))
MIRROR = np.array((-1, 1, 1.0))


def claws(a, s, spot, point=LIMP, thumb=IN, *deg, along=1.0):
    """One hand: where, which way its fingers point, where its thumb is (all as for the left one), and how far each finger is shut. `along`: the place goes with the body."""
    k = 1 if s == "L" else MIRROR
    a.own["Arm" + s] = (1.0, np.asarray(spot, float) * k + a.extra[1] * along, lay(a.rig, s, np.asarray(point, float) * k, np.asarray(thumb, float) * k), 0.0)
    fingers(a, s, *deg)


HANG, OPEN = (10, 14, 18, 22, 26), (-12, -16, -10, -12, -18)
HOOK = (26, 34, 34, 34, 34)


def drift(t, long):
    """It is never still and never does the same twice, but comes round."""
    w = TAU / long
    return 0.030 * math.sin(2 * w * t) + 0.012 * math.sin(3 * w * t + 1), 0.045 * math.sin(3 * w * t + 0.6) + 0.018 * math.sin(5 * w * t)


def wraith_idle(rig, t):
    """It hangs there as cloth hangs in deep water. Then the hood is turned to you, and nobody saw it turn."""
    a = Act(rig)
    R = 9.0
    x, z = drift(t, R)
    s = lambda n, o=0.0: math.sin(TAU * n * t / R + o)
    look = key(t, (0, 0), (2.4, 4), (2.5, 31), (4.6, 28), (4.72, -22), (6.9, -20), (7.3, 0), (R, 0))
    tip = key(t, (0, 0), (2.45, 0), (2.55, 17), (4.6, 15), (4.75, -8), (6.8, -6), (7.4, 0), (R, 0))
    a.body(left=2.2 * x, up=1.5 * z, ahead=0.03 * s(2, 2), roll=5.0 * s(2, 0.5), pitch=-4 + 4.5 * s(3, 1), yaw=0.15 * look + 5 * s(2, 1.6))
    for i, b in enumerate(("Spine1", "Spine2", "Chest")):   # it goes through it like a wave through weed
        a.turn(b, "X", 3 + 3.2 * s(3, -0.6 * i)), a.turn(b, "Z", 0.05 * look - 2.5 * s(2, 1.0 - 0.6 * i)), a.turn(b, "Y", 2.6 * s(2, 1.2 - 0.6 * i))
    head(a, up=6 + 2 * s(3, 2), turn=0.85 * look, lean=tip)
    q = key(t, (0, 0), (5.0, 0), (5.7, 1), (6.4, 1), (7.4, 0), (R, 0))      # one hand comes up and feels for you
    claws(a, "L", WR + (0.05 * s(2), 0.05 * s(3, 1), 0.05 * s(3, -1.2)), LIMP + (0, 0, 0.12 * s(3, 2)), IN, *play(t * R / 9.5 * 1.0, *HANG))
    claws(a, "R", WR + (0.05 * s(2, 2) - 0.12 * q, 0.05 * s(3, 3) - 0.22 * q, 0.05 * s(3, 0.8) + 0.20 * q), LIMP + (0, -0.4 * q, 0.95 * q + 0.12 * s(3)), IN, *(np.array(play(t * R / 9.5 + 3, *HANG)) * (1 - 0.8 * q)))
    if t > R - 0.5 or t < 0.0:                                # its fingers' play doesn't come round by itself: they are brought back
        k = (t - R + 0.5) / 0.5
        k = k * k * (3 - 2 * k)
        for s_ in "LR":
            for f in range(5):
                for part in "ab":
                    i = rig.at[f"Arm{s_}_F{f}{part}"]
                    b = Act(rig)
                    fingers(b, s_, *(play(0.0, *HANG) if s_ == "L" else play(3.0, *HANG)))
                    u, _, v = np.linalg.svd(a.R[i] * (1 - k) + b.R[i] * k)
                    a.R[i] = u @ v
    return a


def wraith_go(rig, u, fast):
    """Slow, it is carried along upright. Fast, it lies on the air with both hands out before it, and there is a great deal of cloth behind it."""
    a = Act(rig)
    p, slow = TAU * u, 1 - fast
    s, c = math.sin(p), math.cos(p)
    c2, s2 = math.cos(2 * p), math.sin(2 * p)
    # it swims: each stroke goes through it from the hips to the hood a little later and a little smaller, and the hood, which looks at you, hardly moves
    a.body(left=(0.13 * slow + 0.16 * fast) * s, up=(0.085 * slow + 0.07 * fast) * s2 - 0.34 * fast, ahead=0.05 * slow * c2, pitch=-(11 + 8 * s2) * slow - (56 + 7 * s2) * fast, roll=(9 * slow + 17 * fast) * c, yaw=-(9 * slow + 7 * fast) * c)
    for i, (b, k) in enumerate((("Spine1", 0.8), ("Spine2", 1.0), ("Chest", 1.0))):
        late = 0.55 * (i + 1)
        a.turn(b, "X", (3 + 1.3 * fast) + k * (6.0 * slow + 5.0 * fast) * math.sin(2 * p - late))
        a.turn(b, "Z", k * (4.5 * slow + 5.0 * fast) * math.cos(p - late))
        a.turn(b, "Y", -k * (3.5 * slow + 5.0 * fast) * math.cos(p - late))
    head(a, up=(10 - 7 * math.sin(2 * p - 1.9)) * slow + (44 - 5 * math.sin(2 * p - 1.9)) * fast, turn=-6 * math.cos(p - 1.9), lean=(5 * slow + 3 * fast) * math.sin(p - 0.6))
    for k, sd in ((1, "L"), (-1, "R")):
        w = math.sin(p + (0 if k > 0 else 2.2))
        v = math.cos(p + (0 if k > 0 else 2.2))                # one hand after the other is drawn through the air
        claws(a, sd, (WR + (0.03 + 0.05 * v, -0.05 - 0.11 * w, 0.01 + 0.08 * v)) * slow + np.array((0.24 + 0.07 * v, -0.93 - 0.13 * w, 1.17 + 0.09 * v)) * fast,
              (LIMP + (0, 0, 0.35 * v)) * slow + np.array((-0.05, -1, 0.2 + 0.4 * v)) * fast, IN * slow + np.array((-1, 0, -0.25)) * fast,
              *[d * slow + e * fast + 8 * math.sin(p - 0.7 * q + k) for q, (d, e) in enumerate(zip(HANG, (2, 4, 6, 8, 10)))], along=0)
    return a


def wraith_rake(rig, t, s):
    """One hand goes up and back, and comes down through you. Lands at 0.26 s, 0.95 long."""
    a = Act(rig)
    k = 1 if s == "L" else -1
    o = "R" if s == "L" else "L"
    way = key(t, (0, 0), (0.15, 1), (0.27, -1), (0.42, -1.15), (0.62, -0.7), (0.95, 0))
    a.body(ahead=key(t, (0, 0), (0.14, -0.14), (0.27, 0.42), (0.45, 0.46), (0.95, 0)), up=key(t, (0, 0), (0.14, 0.12), (0.28, -0.10), (0.5, -0.08), (0.95, 0)), pitch=key(t, (0, -4), (0.14, 9), (0.28, -26), (0.5, -20), (0.95, -4)), yaw=k * 22 * way, roll=-k * 8 * way)
    spine(a, key(t, (0, 9), (0.14, -4), (0.28, 20), (0.95, 9)), k * 30 * way, -k * 5 * way)
    head(a, up=key(t, (0, 6), (0.14, 2), (0.28, 26), (0.95, 6)), turn=-k * 40 * way, lean=key(t, (0, 0), (0.14, k * 14), (0.3, -k * 8), (0.95, 0)))
    claws(a, s, key(t, (0, WR), (0.08, (0.50, -0.10, 1.62)), (0.16, (0.46, 0.12, 2.06)), (0.21, (0.34, -0.42, 2.12)), (0.27, (0.02, -0.74, 1.62)), (0.36, (-0.22, -0.62, 1.20)), (0.55, (-0.08, -0.56, 1.24)), (0.75, (0.16, -0.44, 1.32)), (0.95, WR)),
          key(t, (0, LIMP), (0.16, (0.2, 0.2, 1)), (0.22, (0, -0.6, 0.8)), (0.28, (-0.35, -0.9, -0.4)), (0.38, (-0.5, -0.2, -0.9)), (0.95, LIMP)), key(t, (0, IN), (0.16, (-1, 0.1, 0.2)), (0.28, (-0.9, 0.1, 0.5)), (0.38, (-0.6, -0.8, 0.4)), (0.95, IN)),
          *key(t, (0, HANG), (0.14, OPEN), (0.24, (4, 12, 12, 12, 12)), (0.34, (34, 46, 46, 46, 46)), (0.6, HOOK), (0.95, HANG)))
    claws(a, o, key(t, (0, WR), (0.15, (0.42, -0.50, 1.40)), (0.30, (0.58, 0.08, 1.38)), (0.55, (0.52, 0.0, 1.36)), (0.95, WR)), key(t, (0, LIMP), (0.3, (0.5, -0.3, -0.7)), (0.95, LIMP)), IN, *key(t, (0, HANG), (0.25, OPEN), (0.95, HANG)))
    return a


def wraith_seize(rig, t):
    """It opens like a door, is suddenly there, and shuts on you with both hands. Lands at 0.44 s, 1.5 long."""
    a = Act(rig)
    a.body(ahead=key(t, (0, 0), (0.28, -0.30), (0.44, 0.80), (0.75, 0.86), (1.5, 0)), up=key(t, (0, 0), (0.28, 0.26), (0.44, -0.06), (0.75, -0.02), (1.5, 0)), pitch=key(t, (0, -4), (0.28, 16), (0.44, -34), (0.75, -24), (1.5, -4)), roll=key(t, (0, 0), (0.7, 0), (0.8, 5), (0.9, -5), (1.0, 3), (1.5, 0)))
    spine(a, key(t, (0, 9), (0.28, -12), (0.45, 20), (0.75, 16), (1.5, 9)))
    head(a, up=key(t, (0, 6), (0.28, -8), (0.45, 32), (0.75, 22), (1.5, 6)), lean=key(t, (0, 0), (0.28, 10), (0.45, -4), (0.62, -4), (0.70, 18), (1.0, 14), (1.5, 0)))
    pull = key(t, (0, 0), (0.46, 0), (0.78, 1), (1.0, 1), (1.5, 0))
    for k, s in ((1, "L"), (-1, "R")):
        claws(a, s, key(t, (0, WR), (0.14, (0.60, -0.15, 1.60)), (0.29, (0.66, 0.10, 1.98)), (0.37, (0.50, -0.44, 1.92)), (0.44, (0.16, -0.76, 1.60)), (0.60, (0.13, -0.68, 1.52)), (0.80, (0.17, -0.44, 1.40)), (1.0, (0.19, -0.44, 1.40)), (1.5, WR)) + np.array((0, 0, 0.012 * k * math.sin(TAU * 9 * t))) * pull,
              key(t, (0, LIMP), (0.28, (0.5, 0, 0.9)), (0.44, (-0.15, -1, 0.1)), (0.80, (-0.2, -0.9, 0.3)), (1.5, LIMP)), key(t, (0, IN), (0.28, (-0.8, -0.5, 0.3)), (0.44, (-0.5, 0, 0.9)), (0.8, (-0.5, 0, 0.9)), (1.5, IN)),
              *key(t, (0, HANG), (0.26, OPEN), (0.40, (-4, -2, 0, -2, -6)), (0.50, (30, 44, 46, 46, 44)), (0.95, (32, 48, 50, 50, 48)), (1.5, HANG)))
    return a


def wraith_hit(rig, t):
    """The blow goes into cloth. It folds round it and is blown back; what there is of it comes together again."""
    a = Act(rig)
    q = key(t, (0, 0), (0.07, 1), (0.20, 0.8), (0.5, 0))
    a.body(ahead=-0.24 * q, up=0.05 * q, pitch=-4 - 10 * q, yaw=-16 * q, roll=7 * q)
    spine(a, 9 + 22 * q, -18 * q, 6 * q)
    head(a, up=6 + 14 * q, turn=20 * q, lean=-22 * q)
    for k, s in ((1, "L"), (-1, "R")):
        claws(a, s, WR + np.array((0.12, -0.22 + 0.08 * k, 0.10)) * q, LIMP + (0.2 * q, -0.3 * q, 0.4 * q), IN, *(np.array(HANG) * (1 - q) + np.array(OPEN) * q))
    return a


def wraith_wail(rig, t):
    """It goes up, is opened by it from end to end, and everything it wears stands away from it. 2.4 long."""
    a = Act(rig)
    q = key(t, (0, 0), (0.25, -0.35), (0.55, 1), (1.7, 0.94), (2.4, 0))
    up = max(q, 0)
    shake = 0.010 * up * math.sin(TAU * 13 * t)
    a.body(left=shake, up=0.30 * q, pitch=-4 + 18 * q, ahead=-0.05 * q)
    spine(a, 9 - 27 * q, 0, 60 * shake)
    head(a, up=6 + 20 * q, lean=5 * up * math.sin(TAU * 1.6 * t), turn=170 * shake)
    for k, s in ((1, "L"), (-1, "R")):
        w = math.sin(TAU * 1.3 * t + k)
        claws(a, s, WR + (np.array((0.68, 0.02, 1.72 + 0.03 * w)) - WR) * up + np.array((-0.14, 0.06, 0.02)) * max(-q, 0) * 2, LIMP * (1 - up) + np.array((0.75, -0.25, 0.65)) * up, IN * (1 - up) + np.array((-0.3, -0.9, 0.3)) * up,
              *(np.array(HANG) * (1 - up) + np.array(OPEN) * up + 6 * up * np.sin(TAU * 3 * t + np.arange(5))))
    return a


def after(does, long):
    """The same act with its trunk late, bone by bone, as something without bones is late; its hands land when they landed."""
    def late(rig, t):
        a, k = does(rig, t), min(1.0, max(0.0, (long - t) / 0.2))
        for b, d in (("Spine2", 0.025), ("Chest", 0.045), ("Neck", 0.07), ("Head", 0.09)):
            a.R[rig.at[b]] = does(rig, max(t - d * k, 0.0)).R[rig.at[b]]
        return a
    return late


def wraith_die(rig, t):
    """It is pulled up by the scruff, as if whatever wore it were leaving, and then nobody is wearing it. Cloth comes down slower than bone."""
    a = Act(rig)
    q = key(t, (0, 0), (0.30, 1), (0.55, 1.1), (0.8, 0.6), (1.2, 0), (3.0, 0))
    f = float(np.clip((t - 0.55) / 0.62, 0, 1)) ** 2
    g = float(np.clip((t - 0.70) / 0.62, 0, 1)) ** 2
    pant = 0.012 * bump(t, 1.18, 1.23, 1.25, 1.36)
    a.body(up=0.20 * q - 1.05 * f - 0.08 * float(np.clip((t - 1.15) / 0.18, 0, 1)) + pant, ahead=-0.10 * q - 0.42 * g, pitch=-4 + 10 * q - 74 * g, roll=9 * q - 14 * g, yaw=-14 * q + 12 * g)
    spine(a, 9 - 20 * q - 12 * g, 14 * q, -16 * g)
    head(a, up=6 + 16 * q + 24 * g, turn=-16 * q + 24 * g, lean=8 * q - 14 * g)
    for k, s in ((1, "L"), (-1, "R")):
        h = float(np.clip((t - 0.48 - 0.05 * (k < 0)) / 0.50, 0, 1)) ** 2
        up = min(1.0, max(q, 0))
        spot = (WR + (np.array((0.52, -0.26, 1.72)) - WR) * up) * (1 - h) + np.array((0.46, -1.14 + 0.13 * k, 0.095)) * h
        claws(a, s, spot, (LIMP + (0.3 * up, 0, 1.1 * up)) * (1 - h) + np.array((0.45, -1, -0.03)) * h, IN * (1 - h) + np.array((-1, -0.45, 0.0)) * h, *(np.array(HANG) * (1 - up) + np.array(OPEN) * up * (1 - h) + np.array((6, 8, 10, 12, 14)) * h), along=0)
    return a


def dead_lurk(rig, t):
    """A heap of bones and old iron, as it fell down the last time."""
    return dead_die(rig, 2.6)


def dead_rise(rig, t):
    """What fell down goes back up the way it came: bones first, then the weight on them. Something has it by the strings. 1.7 long, two metres off you."""
    late = 0.35 if rig.who == "DeadKnight" else 0.0
    a = dead_die(rig, key(t, (0, 2.6), (0.16, 1.02 + late), (0.42, 0.88 + late), (0.95, 0.58 + late), (1.30, 0.38 + 0.5 * late), (1.70, 0)))
    shake = bump(t, 0.05, 0.15, 1.1, 1.5)
    head(a, lean=5 * shake * math.sin(TAU * 9 * t), turn=6 * shake * math.sin(TAU * 7 * t + 1))
    a.lies = t < 0.7
    return a


COMMON = {"Lurk": (dead_lurk, 0.1), "Spring": (dead_rise, 1.7), "Idle": (dead_idle, 8.0), "Hit": (dead_hit, 0.40), "Roar": (dead_roar, 2.2), "Death": (dead_die, 2.6)}
CLIPS = {"Skeleton": {**COMMON, "Attack": (sk_chop, 0.90, 0.29), "AttackL": (sk_back, 1.05, 0.42), "AttackBite": (sk_leap, 1.20, 0.40)},
         "DeadGuard": {**COMMON, "Attack": (gd_thrust, 1.0, 0.33), "AttackL": (gd_sweep, 1.25, 0.44), "AttackBite": (lambda r, t: gd_thrust(r, t, 1.0), 1.0, 0.33)},
         "DeadKnight": {**COMMON, "Attack": (kn_cleave, 1.40, 0.50), "AttackL": (kn_sweep, 1.45, 0.50), "AttackBite": (kn_fell, 2.0, 0.72)},
         "Lich": {"Idle": (lich_idle, 10.0), "Attack": (lich_strike, 1.15, 0.38), "AttackL": (lich_bolt, 1.35, 0.52), "Gaze": (lich_bolt, 1.35), "Raise": (lich_call, 2.9), "Hit": (lich_hit, 0.45), "Roar": (lich_laugh, 2.6), "Death": (lich_die, 3.0)},
         "Wraith": {"Idle": (wraith_idle, 9.0), "Attack": (after(lambda r, t: wraith_rake(r, t, "R"), 0.95), 0.95, 0.27), "AttackL": (after(lambda r, t: wraith_rake(r, t, "L"), 0.95), 0.95, 0.27), "AttackBite": (after(wraith_seize, 1.5), 1.5, 0.44), "Hit": (after(wraith_hit, 0.5), 0.5),
                    "Roar": (after(wraith_wail, 2.4), 2.4), "Death": (wraith_die, 3.0)}}
GO = {"Lich": lich_go, "Wraith": wraith_go, "Skeleton": dead_go, "DeadGuard": dead_go, "DeadKnight": dead_go}
