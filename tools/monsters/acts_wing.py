"""The Gutterfiend and the Slagheart (docs/design/gargoyles.md, elementals.md): one that flies and one that never touches the ground. As acts.py.

The Gutterfiend is a statue until it isn't: it holds a pose and is in the next one, with nothing in between that one could swear to. In the air it is
heavy: deep slow strokes, long glides, and it comes down feet first. `AIR` clips are flown: no ground under them."""
import math

import numpy as np

from flight import Once, Strokes
from rig import Act, rot

TAU = 2 * math.pi
key = jerk = None                                         # acts.py's, given by it
AIR = ("Fly", "Glide", "Hover", "Dive")


def V(*p):
    return np.array(p, float)


# ---------------------------------------------------------------- the Gutterfiend
def wings(a, open_=0.0, up=0.0, back=0.0, bend=0.0, only=None, twist=0.0):
    """Both wings: `open_` 1 spread flat to -1 folded behind it, `up` degrees raised from the shoulder, `back` swept, `bend` the outer half lifted."""
    for s, k in (("L", 1), ("R", -1)):
        if only and s != only:
            continue
        o, f = max(open_, 0), max(-open_, 0)
        W = f"Wing{s}_"
        a.turn(W + "1", "X", twist), a.turn(W + "1", "Y", k * (24 * o - up)), a.turn(W + "1", "Z", k * (-18 * o + 34 * f + back))
        a.turn(W + "2", "Y", k * (26 * o - bend)), a.turn(W + "2", "Z", k * (-14 * o + 12 * f))
        for i, q in enumerate("ABCD"):                    # its fingers: a fan that shuts against the first
            a.turn(f"{W}{q}1", "Y", k * ((-12 + 2 * i) * o + (18 + 0 * i) * f - (0.5 - 0.09 * i) * bend)), a.turn(f"{W}{q}1", "Z", k * ((-10 + 3 * i) * o + (46 - 9 * i) * f))
            a.turn(f"{W}{q}2", "Y", -k * 0.35 * bend)


def back(a, x=0.0, y=0.0, z=0.0):
    for b in ("Belly", "Chest"):
        a.turn(b, "X", x / 2), a.turn(b, "Y", y / 2), a.turn(b, "Z", z / 2)


def neck(a, x=0.0, y=0.0, z=0.0):
    for b in ("Neck", "Head"):
        a.turn(b, "X", x / 2), a.turn(b, "Y", y / 2), a.turn(b, "Z", z / 2)


def tail(a, x=0.0, z=0.0, wave=0.0, at=0.0):
    for i in range(4):
        k = (i + 1) / 4
        a.turn(f"Tail{i + 1}", "X", x * (0.6 + 0.4 * k)), a.turn(f"Tail{i + 1}", "Z", z * k + wave * k * math.sin(at - 0.8 * i))


def arm(a, s, x=0.0, y=0.0, fore=0.0):
    k = 1 if s == "L" else -1
    a.turn(f"Arm{s}_Upper", "X", -x), a.turn(f"Arm{s}_Upper", "Y", -k * y), a.turn(f"Arm{s}_Fore", "X", -fore)


def there(a, p):
    """Where a place on its body is once the whole of it is turned and moved."""
    mid = a.rig.head[0]
    t, s = a.extra
    return mid + s + t @ (np.asarray(p, float) - mid)


def legs(a, down, aft, out=0.05, lie=0.0, curl=0.3, much=1.0, lag=None):
    """Its feet hang from it: so far under the hips and behind them."""
    for s, k in (("L", 1), ("R", -1)):
        hip = a.rig.head[a.rig.at[f"{s}_Upper"]]
        d, f = (down, aft) if lag is None else (down + lag * k * 0.05, aft - lag * k * 0.07)
        a.own[s] = (much, there(a, hip + V(k * out, f, -d)), a.extra[0] @ rot("X", lie), curl)


def perch(a, k=1.0):
    """How it sits on a ledge."""
    a.body(up=-0.20 * k, pitch=-8 * k, ahead=-0.02 * k), back(a, 14 * k), neck(a, -20 * k), wings(a, -0.55 * k), tail(a, 0, 14 * k)
    for s in "LR":
        arm(a, s, 14 * k, 3 * k, 6 * k)


def idle(rig, t):
    """Stone. Then its head is the other way. Then stone."""
    a = Act(rig)
    perch(a)
    late = max(0.0, t)
    neck(a, 6 * (jerk(late, 2.0, 3, 4) - jerk(0, 2.0, 3, 4)), 9 * (jerk(late, 2.0, 5, 4) - jerk(0, 2.0, 5, 4)), 32 * (jerk(late, 2.0, 1, 4) - jerk(0, 2.0, 1, 4)))
    b = jerk(late, 4.0, 7, 2) - jerk(0, 4.0, 7, 2)
    wings(a, 0.0, 5 * b), tail(a, 0, 14 * b)
    return a


def go(rig, u, fast):
    """Walking it stalks, stops half a step long, stalks. Running it goes in bounds, and its wings beat once in each to stay on its feet."""
    a = Act(rig)
    s, two = math.sin(TAU * u), math.sin(2 * TAU * u)
    slow = 1 - fast
    a.body(up=-0.12 - 0.05 * fast + 0.03 * two, pitch=-6 * slow - 20 * fast, roll=2.5 * s, yaw=5 * s)
    back(a, 10 + 5 * fast + 5 * fast * two, 0, -9 * s), neck(a, -14 - 22 * fast - 4 * fast * two, 0, 7 * s)
    wings(a, -0.5 * slow + 0.1 * fast, 4 * slow * s + fast * (10 + 20 * math.sin(2 * TAU * u + 0.6)), 8 * fast, fast * 14 * math.sin(2 * TAU * u - 0.4))
    tail(a, -6 * fast, 0, 9 + 6 * fast, TAU * u)
    for q, k in (("L", 1), ("R", -1)):
        arm(a, q, 14 + 10 * fast + k * (18 + 16 * fast) * math.sin(TAU * u - 0.3), 5, 14 + 22 * fast)
    a.turn("Jaw", "X", 10 * fast)
    return a


def claw(rig, t, side):
    """A hand full of chisels, from over the shoulder. Lands at 0.18 s, 0.62 long."""
    a = Act(rig)
    k = 1 if side == "L" else -1
    n, h = "Arm" + side, rig.head[rig.at[f"Arm{side}_Hand"]]
    m = key(t, (0, 0), (0.04, 0.9), (0.07, 1), (0.36, 1), (0.62, 0))
    spot = key(t, (0, h), (0.05, V(k * 0.80, -0.60, 1.35)), (0.10, V(k * 0.72, -0.35, 1.95)), (0.18, V(k * 0.10, -1.22, 1.45)), (0.24, V(-k * 0.20, -0.98, 1.02)), (0.36, V(k * 0.12, -0.80, 0.98)), (0.62, h))
    a.own[n] = (m, spot, rot("Z", k * key(t, (0, 0), (0.10, 25), (0.24, -40), (0.62, 0))) @ rot("X", key(t, (0, 0), (0.10, -120), (0.18, -62), (0.26, -20), (0.62, 0))), key(t, (0, 0), (0.10, -0.9), (0.18, -0.2), (0.25, 0.7), (0.62, 0)))
    w = key(t, (0, 0), (0.10, -1), (0.20, 1), (0.34, 0.6), (0.62, 0))
    a.body(ahead=key(t, (0, 0), (0.09, -0.08), (0.19, 0.36), (0.34, 0.26), (0.62, 0)), up=-0.12 * m, pitch=-10 * m, yaw=-k * 14 * w)
    back(a, 8 * m, 0, -k * 20 * w), neck(a, -14 * m, 0, k * 18 * w), wings(a, 0.35 * m, 16 * key(t, (0, 0), (0.09, 1), (0.22, -0.6), (0.62, 0))), tail(a, 0, k * 14 * w), a.turn("Jaw", "X", 22 * m)
    return a


def bite(rig, t):
    """The spout shoots out on that long neck. Lands at 0.17 s, 0.6 long."""
    a = Act(rig)
    e = lambda b, f: key(t, (0, 0), (0.08, b), (0.17, f), (0.30, 0.7 * f), (0.6, 0))
    shake = math.sin(TAU * 11 * (t - 0.17)) * key(t, (0, 0), (0.17, 0), (0.21, 1), (0.32, 0.6), (0.38, 0), (0.6, 0))
    a.body(ahead=e(-0.10, 0.42), up=e(-0.04, -0.20), pitch=e(6, -16)), back(a, e(-10, 16), 0, 5 * shake), neck(a, e(-34, 8), 16 * shake, 10 * shake)
    a.turn("Jaw", "X", key(t, (0, 0), (0.08, 26), (0.14, 38), (0.17, -2), (0.33, -2), (0.6, 0))), wings(a, 0.3 * max(0, e(0, 1)), e(14, 24)), tail(a, e(-6, 8))
    for q in "LR":
        arm(a, q, e(16, -34), e(4, 14), e(10, 12))
    return a


def buffet(rig, t):
    """Both wings, half a ton of stone each, shut in front of it. Lands at 0.30 s, 1.0 long."""
    a = Act(rig)
    o = key(t, (0, 0), (0.16, 1), (0.34, 0.8), (0.55, 0.5), (1.0, 0))
    f = key(t, (0, 0), (0.17, 22), (0.30, -58), (0.38, -66), (0.6, -20), (1.0, 0))
    wings(a, o, key(t, (0, 0), (0.17, 26), (0.32, -4), (1.0, 0)), f, key(t, (0, 0), (0.19, 22), (0.31, -10), (0.38, -18), (1.0, 0)))
    e = lambda b, g: key(t, (0, 0), (0.17, b), (0.31, g), (0.5, 0.6 * g), (1.0, 0))
    a.body(ahead=e(-0.10, 0.22), up=e(-0.05, -0.14), pitch=e(5, -11)), back(a, e(-14, 16)), neck(a, e(10, -14)), tail(a, e(-8, 10)), a.turn("Jaw", "X", e(6, 26))
    for q in "LR":
        arm(a, q, e(-10, 14), e(12, 4), 10)
    return a


def hit(rig, t):
    a = Act(rig)
    k = key(t, (0, 0), (0.05, 1), (0.16, -0.3), (0.38, 0))
    a.body(ahead=-0.06 * k, up=-0.03 * abs(k), pitch=5 * k, yaw=8 * k), back(a, -8 * k, 5 * k), neck(a, -14 * k, 18 * k), wings(a, 0.4 * max(k, 0), 16 * k), tail(a, 0, 14 * k)
    return a


def roar(rig, t):
    """It opens to its whole width, and what comes out of the mouth first is three hundred years of leaves and rain water."""
    a = Act(rig)
    m = key(t, (0, 0), (0.42, 1), (1.5, 1), (2.0, 0))
    s = m * math.sin(TAU * 12 * t)
    wings(a, m, 16 * m + 0.7 * s, 0, 8 * m), a.body(up=-0.05 * m, pitch=6 * m), back(a, -12 * m), neck(a, key(t, (0, 0), (0.35, -26), (0.8, 14), (1.5, 10), (2.0, 0)), 2.5 * s), a.turn("Jaw", "X", 34 * m + s), tail(a, -8 * m, 0, 8 * m, TAU * t * 2)
    for q in "LR":
        arm(a, q, 6 * m, 30 * m, 26 * m)
    return a


FLIGHTS = {
    # Four strokes, no two alike, then it lets itself be carried for the length of one.
    "TakeOff": lambda: Once(0.95, lambda q: key(q, (0, 2), (0.24, 56), (0.52, -34), (0.74, 30), (0.95, 57)), lambda q: key(q, (0, 0), (0.24, -6), (0.36, 24), (0.55, 0), (0.75, -6), (0.95, 0)), plane=22),
    "Land": lambda: Once(1.45, lambda q: key(q, (0, 57), (0.17, -6), (0.34, 46), (0.52, 0), (0.66, 26), (0.95, 8), (1.45, 0)), lambda q: key(q, (0, 0), (0.10, 10), (0.25, -4), (0.44, 10), (0.56, 26), (0.72, 0), (1.45, 0)), plane=22),
    "Fly": lambda: Strokes(((0.74, 43), (0.70, 46), (0.76, 40), (0.84, 33), (1.06, 7)), lift=15, plane=16, shut=0.62, heavy=0.8, seed=4),
    "Hover": lambda: Strokes(((0.62, 42), (0.60, 45), (0.64, 40)), lift=15, plane=34, shut=0.55, heavy=0.8, seed=8),
    "Glide": lambda: Strokes(((1.6, 3.0), (1.1, 5.5), (1.3, 2.5)), lift=13, plane=4, shut=0.0, seed=15),
    "Dive": lambda: Once(1.0, lambda q: key(q, (0, 16), (0.12, 10), (0.36, 48), (0.52, 6), (0.74, 38), (0.92, 14), (1.0, 18)), lambda q: key(q, (0, -5), (0.16, -5), (0.32, 22), (0.55, 9), (0.8, 12), (1.0, 0))),
}
_flights = {}


def aloft(rig, clip, t, prone, down=0.62, aft=0.30, lie=48, open_=1.0, arms=-20.0, fore=34.0, legs_=1.0):
    """It hangs from its wings: `prone` degrees forward, its feet so far under and behind its hips. All else is flight.py's."""
    if clip not in _flights:
        _flights[clip] = FLIGHTS[clip]()
    q = _flights[clip].at(t)
    a = Act(rig)
    a.body(pitch=-prone + 0.8 * q["pitch"], up=0.55 + q["heave"], ahead=q["surge"], roll=q["roll"], yaw=q["yaw"])
    back(a, 4 - q["back"], 0.4 * q["roll"], 0.5 * q["yaw"])
    neck(a, -0.72 * prone - 0.8 * q["pitch"] + q["back"], -0.9 * q["roll"], q["look"] - q["yaw"])
    for i in range(1, 5):
        a.turn(f"Tail{i}", "X", 0.45 * q[f"tail{i}"]), a.turn(f"Tail{i}", "Z", 5 * q[f"side{i}"])
    for s, k in (("L", 1), ("R", -1)):
        up = q["up" + s] + k * 0.9 * q["roll"]                  # it steers with them
        flap(a, s, open_, up, q["fore" + s], q["mid" + s], q["tip" + s], q["end" + s], q["shut" + s], q["twist" + s])
        arm(a, s, arms + 1.1 * q["arm" + s], 5 + 0.3 * q["arm" + s], fore + 1.2 * q["elbow" + s])
        swing = 13 * math.tanh(q["leg" + s] / 13)
        hip = a.rig.head[a.rig.at[f"{s}_Upper"]]
        d, f = down + 0.006 * swing, aft - 0.012 * swing - 0.02 * k
        a.own[s] = (legs_, there(a, hip + V(-k * 0.02, f, -d)), a.extra[0] @ rot("X", lie + 1.4 * swing), hanging(k, swing))
    return a


def hanging(k, swing=0.0):
    """Toes with nothing under them: they hang curled down, each a little differently, and give as the leg swings."""
    return np.array((6.2, 7.6, 5.2)) + k * np.array((0.7, -0.6, 0.9)) - 0.10 * swing


BALL = 0.085                                              # how high the joints of its toes are when it stands


def planted(a, s, k, heel=0.0, ahead=0.0, up=0.0, toes=0.0, out=0.0):
    """A foot on the ground, its heel lifted by so many degrees over its toes. `toes`: how each lies (0: flat, less: spread up, more: shut)."""
    h = a.rig.head[a.rig.at[f"{s}_Hand"]]
    ball = np.mean([a.rig.head[a.rig.at[f"{s}_F{i}a"]] for i in range(3)], 0)
    H = rot("X", heel)
    return k, ball + V((1 if s == "L" else -1) * out, -ahead, up) + H @ (h - ball), H, toes


def laid(p, q, k):
    """Between two ways a leg can be, as `own` has them."""
    from rig import blend
    k = min(1.0, max(0.0, k))
    return 1.0, np.asarray(p[1]) * (1 - k) + np.asarray(q[1]) * k, blend(p[2], q[2], k), np.asarray(p[3]) * (1 - k) + np.asarray(q[3]) * k


FLOWN = 0.14                                               # how much higher than it stands it hangs in the air, metres: what fly and hover come to


def takeoff(rig, t):
    """It sinks onto its legs with its wings going up; they come down as its legs throw it off. Its heels go first and the middle toes last, and as soon as
    there is nothing under them they hang. Its feet leave at 0.40 s (pack.py tells the game)."""
    a = aloft(rig, "TakeOff", t, key(t, (0, 8), (0.26, 24), (0.42, -4), (0.95, 12)), open_=key(t, (0, -0.55), (0.24, 1), (0.95, 1)), arms=key(t, (0, 14), (0.26, 30), (0.42, -34), (0.95, -20)), fore=key(t, (0, 6), (0.95, 34)))
    turn, at = a.extra
    a.extra = turn, V(at[0], -key(t, (0, -0.02), (0.26, -0.02), (0.42, 0.10), (0.95, 0)), key(t, (0, -0.20), (0.26, -0.40), (0.41, 0.07), (0.55, 0.13), (0.95, FLOWN)) + (at[2] - 0.55) * key(t, (0, 0), (0.6, 0), (0.95, 1)))
    air = aloft(rig, "Hover", max(0.0, t - 0.95), 12, 0.70, -0.06).own
    for s, k, late in (("L", 1, 0.0), ("R", -1, 0.03)):
        q = t - late
        leaves = np.array([key(q, (0, 0), (0.27 + d, 0), (0.41 + d, -6.5)) for d in (0.0, 0.035, 0.015)])     # flat while the heel goes up: bent back against it
        a.own[s] = laid(planted(a, s, 1, key(q, (0, 0), (0.24, 0), (0.41, 46)), 0, key(q, (0, 0), (0.40, 0), (0.52, 0.10)), leaves), (1, there(a, a.rig.head[a.rig.at[f"{s}_Upper"]] + V(-k * 0.02, -0.06, -0.70)), a.extra[0] @ rot("X", 48), hanging(k)), key(q, (0, 0), (0.39, 0), (0.70, 1)))
        a.own[s] = laid(a.own[s], air[s], key(t, (0, 0), (0.70, 0), (0.95, 1)))
        a.down[s] = q < 0.27
    return a


TOUCH = 0.50


def land(rig, t):
    """It leans back into the brake with its legs reaching for the ground. The claws touch first, the heel still up; then the toes lie down one after another,
    the heel comes down, its knees give, its wings follow it down and shut, and it stands. Touches at `TOUCH`."""
    q = t - TOUCH
    a = aloft(rig, "Land", t, key(t, (0, 12), (0.28, -14), (0.50, -10), (0.70, 20), (1.05, 12), (1.45, 8)), open_=key(t, (0, 1), (0.62, 1), (1.30, -0.55)), arms=key(t, (0, -20), (0.35, 24), (0.62, -16), (0.90, 22), (1.45, 14)), fore=key(t, (0, 34), (0.5, 16), (1.45, 6)))
    turn, at = a.extra
    a.extra = turn, V(at[0], -key(t, (0, 0), (0.3, -0.06), (0.68, 0.06), (1.45, -0.02)), key(t, (0, FLOWN), (0.40, 0.08), (0.50, 0.0), (0.70, -0.38), (0.98, -0.24), (1.45, -0.20)) + (at[2] - 0.55) * key(t, (0, 1), (0.35, 0), (1.45, 0)))
    m = key(t, (0, 0), (0.7, 0), (1.45, 1))
    neck(a, 26 * key(t, (0, 0), (0.3, 1), (0.6, 0), (1.45, 0)) - 14 * m), back(a, 8 * m)
    air = aloft(rig, "Hover", 0.0, 12, 0.70, -0.06).own
    for s, k, late in (("L", 1, 0.0), ("R", -1, 0.05)):
        q = t - TOUCH - late
        lies = np.array([key(q, (-0.35, 6), (-0.10, 0.5), (0.0, -2.5), (0.04 + d, -5), (0.20 + d, 0.0), (0.9, 0)) for d in (0.05, 0.0, 0.09)])       # the middle one first
        ground = planted(a, s, 1, key(q, (-0.3, 60), (0.0, 38), (0.20, 0), (0.9, 0)), 0.0, key(q, (-0.4, 0.05), (0, 0), (0.9, 0)), lies)
        a.own[s] = laid(air[s], ground, key(t, (0, 0), (0.05, 0), (TOUCH + late - 0.03, 1)))
        a.down[s] = q > 0.2
    return a


def flap(a, s, o, up, fore, mid, tip, end, shut, twist):
    """One wing: `o` how open (1 spread, below 0 folded), then what flight.py worked out. Shut, its elbow and its wrist fold and the fan of its fingers closes."""
    k, W = 1 if s == "L" else -1, f"Wing{s}_"
    f, o = max(-o, 0), max(o, 0)
    a.turn(W + "1", "X", twist), a.turn(W + "1", "Y", k * (24 * o - up - 8 * shut)), a.turn(W + "1", "Z", k * (-18 * o + 34 * f - fore + 16 * shut))
    a.turn(W + "2", "X", 0.5 * twist), a.turn(W + "2", "Y", k * (26 * o - mid + 30 * shut)), a.turn(W + "2", "Z", k * (-14 * o + 12 * f - 22 * shut))
    for i, q in enumerate("ABCD"):
        late = tip * (1 - 0.25 * i) + end * 0.25 * i           # the hindmost comes last
        a.turn(f"{W}{q}1", "Y", k * ((-12 + 2 * i) * o + 18 * f - (0.62 - 0.08 * i) * late + (6 - 7 * i) * shut - 0.45 * i / 3 * max(0.0, 12 - up))), a.turn(f"{W}{q}1", "Z", k * ((-10 + 3 * i) * o + (46 - 9 * i) * f + (34 - 7 * i) * shut))
        a.turn(f"{W}{q}2", "Y", -k * 0.55 * end)


def fly(rig, t):
    return aloft(rig, "Fly", t, 56, lie=56)


def hover(rig, t):
    return aloft(rig, "Hover", t, 12, 0.70, -0.06)


def glide(rig, t):
    return aloft(rig, "Glide", t, 64, 0.60, 0.36, lie=60)


def dive(rig, t):
    """Down the last of it: wings half shut, then flung open, and the feet swing through under it."""
    f = key(t, (0, 0), (0.10, 0), (0.46, 1), (1.0, 1))
    a = aloft(rig, "Dive", t, 62 - 74 * f, 0.62 - 0.10 * f, 0.34 - 0.84 * f, 48 - 70 * f, -0.35 + 1.35 * key(t, (0, 0), (0.08, 0), (0.34, 1), (1.0, 1)), -24 + 76 * f, 30 - 12 * f)
    a.turn("Jaw", "X", 30 * f)
    return a


def leap(rig, t):
    """Off its ledge at somebody: a crouch, one stroke, and it comes down on them with all it has. The game lets it last as long as the way is."""
    a = Act(rig)
    air = key(t, (0, 0), (0.13, 0), (0.24, 1), (0.74, 1), (0.88, 0.2), (1.0, 0))
    down = key(t, (0, 0), (0.5, 0), (0.78, 1), (1.0, 0.2))
    a.body(up=key(t, (0, 0), (0.08, -0.20), (0.15, 0.04), (0.22, 0.16), (0.8, 0.14), (0.9, -0.24), (1.1, 0)), pitch=key(t, (0, 0), (0.09, -14), (0.3, -34), (0.75, 4), (0.9, -14), (1.1, 0)))
    wings(a, key(t, (0, 0), (0.12, 1), (0.85, 1), (1.1, 0)), key(t, (0, 0), (0.12, 30), (0.28, -8), (0.5, 14), (0.75, 40), (0.92, -20), (1.1, 0)), 0, key(t, (0, 0), (0.16, 26), (0.32, -10), (0.75, 20), (1.1, 0)))
    back(a, 8 * air), neck(a, -26 * air), tail(a, -12 * air), a.turn("Jaw", "X", 30 * down)
    for q in "LR":
        arm(a, q, -26 * air + 78 * down, 12 * down, 20 * air)
    if air > 0:
        legs(a, 0.72 - 0.10 * down, 0.34 - 0.62 * down, 0.08, lie=36 * (1 - down) - 10 * down, curl=0.3 - 0.9 * down, much=air)
    return a


def fall(rig, t):
    """It is a statue again, in mid step, and statues fall over."""
    a = Act(rig)
    a.lies = True
    o = key(t, (0, 0), (0.18, 0.04), (0.62, 1), (0.69, 0.965), (0.76, 1), (1.6, 1))
    a.body(up=-0.52 * o, pitch=-24 * o, roll=5 * o, ahead=0.06 * o), back(a, 22 * o), neck(a, 14 * o, 14 * o), wings(a, 0.25 * o, -14 * o, 0, -10 * o), tail(a, 7 * o)
    for s, k in (("L", 1), ("R", -1)):
        h = rig.head[rig.at[f"{s}_Hand"]]
        a.own[s] = (o, h + V(k * 0.10, 0.22, 0.0) * o, rot("Z", 14 * k * o), 0)
        w = rig.head[rig.at[f"Arm{s}_Hand"]]
        a.own["Arm" + s] = (o, w * (1 - o) + V(k * 0.62, -1.0, 0.33) * o, rot("X", -46 * o), 0)
    return a


# ---------------------------------------------------------------- the Slagheart. No feet: whatever it does, its arms and plates come after
def crust(a, t, much=1.0):
    """The fire under it breathes, and the plates ride on that."""
    b = math.sin(TAU * t)
    a.turn("Belly", "X", much * 2.0 * b), a.turn("Chest", "X", -much * 2.6 * math.sin(TAU * t - 0.7)), a.turn("Belly", "Z", much * 3 * math.sin(TAU * t / 2)), a.turn("Chest", "Z", -much * 3 * math.sin(TAU * t / 2 - 0.6))
    for i, n in enumerate(("Belly", "Chest", "Head")):
        a.T[a.rig.at[n]] += V(0, 0, 0.014 * much * math.sin(TAU * t - 0.9 * i))


def claws(a, s, deg):
    for i in range(5):
        for q in "ab":
            a.turn(f"Arm{s}_F{i}{q}", "X", deg * (1 if i < 4 else -1))


def slag_idle(rig, t):
    a = Act(rig)
    crust(a, t / 2), a.body(up=0.05 * math.sin(TAU * t / 3), left=0.05 * math.sin(TAU * t / 6), roll=1.6 * math.sin(TAU * t / 6 + 0.8))
    a.turn("Head", "Z", 20 * jerk(t, 1.0, 2, 6)), a.turn("Head", "X", 7 * jerk(t, 0.75, 4, 8))
    for s, k in (("L", 0.0), ("R", 1.7)):
        arm(a, s, 6 * math.sin(TAU * t / 3 - k), 5 + 4 * math.sin(TAU * t / 3 - 1 - k), 12 + 9 * math.sin(TAU * t / 3 - 0.8 - k)), claws(a, s, 9 * math.sin(TAU * t / 1.5 - k))
    return a


def slag_go(rig, u, fast):
    """As a flame goes over dry grass: leaning into it, the tail of it behind."""
    a = Act(rig)
    crust(a, u * 3, 1.0)
    a.body(pitch=-(8 + 24 * fast), up=0.05 * math.sin(TAU * u * 2) - 0.10 * fast, left=0.10 * math.sin(TAU * u), roll=-6 * math.cos(TAU * u))
    a.turn("Body", "X", -(4 + 14 * fast)), a.turn("Head", "X", -(4 + 22 * fast)), a.turn("Head", "Z", 6 * math.sin(TAU * u * 2))
    for s, k in (("L", 0.0), ("R", 2.0)):
        arm(a, s, -(8 + 34 * fast) + 9 * math.sin(TAU * u * 2 - k), 8 + 12 * fast, 8 + 8 * math.sin(TAU * u * 2 - 1 - k)), claws(a, s, -10 * fast + 6 * math.sin(TAU * u * 3 - k))
    return a


def slag_rake(rig, t, side):
    """An arm like a poker, round and down. Lands at 0.24 s, 0.8 long."""
    a = Act(rig)
    k = 1 if side == "L" else -1
    e = lambda b, f, r=0.5: key(t, (0, 0), (0.12, b), (0.24, f), (0.38, r * f), (0.8, 0))
    crust(a, t * 2)
    a.body(ahead=e(-0.14, 0.62), up=e(0.10, -0.12), pitch=e(8, -14), yaw=-k * e(-22, 24)), a.turn("Chest", "Z", -k * e(-24, 26)), a.turn("Head", "Z", k * e(-26, 28))
    a.turn(f"Arm{side}_Upper", "X", -key(t, (0, 0), (0.12, 128), (0.24, 66), (0.34, 22), (0.8, 0))), a.turn(f"Arm{side}_Upper", "Z", -k * key(t, (0, 0), (0.12, -14), (0.24, 16), (0.34, 34), (0.8, 0)))
    a.turn(f"Arm{side}_Fore", "X", -key(t, (0, 0), (0.12, 40), (0.24, -30), (0.34, -10), (0.8, 0))), claws(a, side, e(-24, 14))
    arm(a, "R" if side == "L" else "L", e(20, -30), 12 * e(0, 1), 16)
    return a


def slag_embrace(rig, t):
    """It goes through you. Lands at 0.32 s, 1.1 long."""
    a = Act(rig)
    e = lambda b, f, r=0.6: key(t, (0, 0), (0.17, b), (0.32, f), (0.52, r * f), (1.1, 0))
    crust(a, t * 2, 1.4)
    a.body(ahead=e(-0.26, 1.15), up=e(0.22, -0.16), pitch=e(14, -22)), a.turn("Chest", "X", e(-14, 12)), a.turn("Head", "X", e(-10, -10))
    for s, k in (("L", 1), ("R", -1)):
        a.turn(f"Arm{s}_Upper", "X", -e(40, 66)), a.turn(f"Arm{s}_Upper", "Z", -k * key(t, (0, 0), (0.17, -52), (0.32, 4), (0.42, 20), (1.1, 0))), a.turn(f"Arm{s}_Fore", "X", -e(24, 10)), claws(a, s, e(-26, 18))
    return a


def slag_hit(rig, t):
    a = Act(rig)
    k = key(t, (0, 0), (0.05, 1), (0.20, -0.35), (0.45, 0))
    crust(a, t * 2, 1.5), a.body(ahead=-0.22 * k, up=0.05 * k, pitch=9 * k, yaw=10 * k), a.turn("Chest", "X", -12 * k), a.turn("Head", "X", -14 * k), a.turn("Head", "Y", 16 * k)
    for i, n in enumerate(("Belly", "Chest", "Head")):
        a.T[rig.at[n]] += V(0.03 * (-1) ** i, 0.02, 0.05) * max(k, 0)
    for s in "LR":
        arm(a, s, 18 * k, 16 * k, 14 * k)
    return a


def slag_roar(rig, t):
    """The draught takes it: everything it is made of stands off from the middle, and the fire shows."""
    a = Act(rig)
    m = key(t, (0, 0), (0.20, -0.2), (0.50, 1), (1.4, 1), (2.0, 0))
    o = max(m, 0)
    s = o * math.sin(TAU * 13 * t)
    crust(a, t * 2, 1 + o), a.body(up=0.26 * m, pitch=8 * m, roll=s), a.turn("Chest", "X", -12 * m), a.turn("Head", "X", -20 * m + 2 * s)
    for i, n in enumerate(("Belly", "Chest", "Head")):
        a.T[rig.at[n]] += V(0, 0, 0.055 + 0.01 * i) * o
    for q, k in (("L", 1), ("R", -1)):
        a.T[rig.at[f"Arm{q}_Upper"]] += V(k * 0.08, 0, 0.04) * o
        arm(a, q, 34 * m, 48 * o, 20 * o), claws(a, q, -22 * o)
    return a


def slag_die(rig, t):
    """The fire goes out of it from the bottom up, and slag weighs what slag weighs."""
    a = Act(rig)
    a.falls, a.lies = (max(0.0, t - 0.25), 0.0), True
    o = key(t, (0, 0), (0.25, 0.1), (0.75, 1), (2.0, 1))
    a.body(pitch=-26 * o, roll=9 * o), a.turn("Chest", "X", 22 * o), a.turn("Head", "X", 20 * o), a.turn("Head", "Y", 14 * o)
    for s in "LR":
        arm(a, s, -20 * o, 26 * o, -8 * o)
    return a


CLIPS = {
    "Gutterfiend": {"Idle": (idle, 8.0), "Attack": (lambda r, t: claw(r, t, "R"), 0.62, 0.18), "AttackL": (lambda r, t: claw(r, t, "L"), 0.62, 0.18), "AttackBite": (bite, 0.60, 0.17), "AttackWings": (buffet, 1.0, 0.30), "Hit": (hit, 0.38), "Roar": (roar, 2.0),
                    "Charge": (leap, 1.1), "Fly": (fly, 4.1), "Glide": (glide, 4.0), "Hover": (hover, 1.86), "Dive": (dive, 1.0), "TakeOff": (takeoff, 0.95), "Land": (land, 1.45), "Death": (fall, 1.6)},
    "Slagheart": {"Idle": (slag_idle, 6.0), "Attack": (lambda r, t: slag_rake(r, t, "R"), 0.8, 0.24), "AttackL": (lambda r, t: slag_rake(r, t, "L"), 0.8, 0.24), "AttackBite": (slag_embrace, 1.1, 0.32), "Hit": (slag_hit, 0.45), "Roar": (slag_roar, 2.0), "Death": (slag_die, 2.0)},
}
GO = {"Gutterfiend": go, "Slagheart": slag_go}
