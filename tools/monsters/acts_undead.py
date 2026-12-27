"""How the dead move (docs/design/undead.md). Nothing in them breathes or tires. They hold quite still, and then a joint goes, quick and exact, as if it had been
pulled by a string; what they wear comes after them by itself (swing.py). The lich: slow, upright, sure of it; its staff walks with it; its left hand is never at rest."""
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
        a.own[s] = (min(1.0, 3 * q), h + np.array((k * 0.10, -0.34 + 0.16 * i, 0.02)) * q, rot("Z", k * 34 * q), 0.1 * q)
    staff(a, key(t, (0, REST_R), (0.95, REST_R), (1.30, (-0.52, -0.40, 0.98)), (1.62, (-0.66, -0.06, 0.09)), (3.0, (-0.66, -0.06, 0.08))), (key(t, (0, 2), (0.9, 5), (1.2, 26), (1.32, 44), (1.62, 89), (1.70, 87), (1.78, 90), (3.0, 90)), key(t, (0, 3), (0.9, 0), (1.62, -4), (3.0, -4))))
    m = key(t, (0, 0), (0.95, 0), (1.25, 1), (3.0, 1))
    free(a, key(t, (0, REST_L), (0.35, (0.24, -0.42, 1.44)), (0.90, (0.23, -0.42, 1.43)), (1.25, (0.45, -0.44, 0.92)), (1.60, (0.50, 0.02, 0.12)), (3.0, (0.50, 0.02, 0.10))), key(t, (0, (0.10, -1, -0.35)), (0.35, (-0.3, -0.5, 0.8)), (0.9, (-0.3, -0.5, 0.8)), (1.5, (0.5, -1, -0.1)), (3.0, (0.5, -1, -0.05))), key(t, (0, (-1, -0.2, 0.55)), (0.35, (0.9, -0.2, 0.3)), (0.9, (0.9, -0.2, 0.3)), (1.5, (-1, -0.4, 0.2)), (3.0, (-1, -0.5, 0.1))))
    fingers(a, "L", *[q * (1 - see) + (6 + 4 * i) * see - 14 * m for i, q in enumerate((14, 24, 30, 36, 40))])
    a.lies = t > 1.2
    return a


CLIPS = {"Lich": {"Idle": (lich_idle, 10.0), "Attack": (lich_strike, 1.15, 0.38), "AttackL": (lich_bolt, 1.35, 0.52), "AttackBite": (lich_call, 2.9, 1.45), "Hit": (lich_hit, 0.45), "Roar": (lich_laugh, 2.6), "Death": (lich_die, 3.0)}}
GO = {"Lich": lich_go}
