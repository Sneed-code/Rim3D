"""What the dungeon monsters do with their bodies (docs/design/dungeon-monsters.md): the spiders. Said as in acts.py."""
import math

import numpy as np

from rig import Act, rot

key = jerk = None                                         # acts.py's own, handed over when it takes this in
TAU = 2 * math.pi
SPIDER_LEGS = [f"Leg{k}{s}" for k in (1, 2, 3, 4) for s in "LR"]
# How each kind carries itself: its size against the huntsman's, how quick, how high it stands up to threaten.
KIND = {"Huntsman": dict(size=1.0, rear=30, calm=1.0), "Widow": dict(size=0.98, rear=22, calm=0.7), "Pale": dict(size=1.05, rear=34, calm=1.25)}


def foot(rig, leg):
    return rig.head[rig.at[leg + "_Hand"]]


def with_body(a, p):
    """Where a spot of the resting body goes as the body turns and shifts."""
    turn, shift = a.extra
    mid = a.rig.head[0]
    return mid + shift + turn @ (np.asarray(p, float) - mid)


def feelers(a, t, period, much=1.0):
    """Its two feelers never rest: they pat, taste and wipe, each in its own time."""
    for s, k, late in (("L", 1, 0.0), ("R", -1, 2.1)):
        w = TAU * t / period + late
        a.turn(f"Palp{s}_0", "X", much * (7 * math.sin(2 * w) + 4 * math.sin(3 * w)))
        a.turn(f"Palp{s}_0", "Z", much * k * 6 * math.sin(w))
        a.turn(f"Palp{s}_3", "X", much * 13 * math.sin(3 * w + 0.6))
        a.turn(f"Palp{s}_4", "X", much * 18 * math.sin(3 * w + 1.4))


def fangs(a, open_, spread=0.0):
    """0 folded, 1 out and ready. The columns part a little as they open."""
    for s, k in (("L", 1), ("R", -1)):
        a.turn(f"Jaw{s}", "X", -26 * open_)
        a.turn(f"Jaw{s}", "Y", -k * (5 * open_ + 9 * spread))
        a.turn(f"Fang{s}", "X", -58 * open_)


def belly(a, t, period, much=1.0):
    a.turn("Belly", "X", much * 1.6 * math.sin(TAU * t / period))
    a.turn("Belly", "Z", much * 1.2 * math.sin(TAU * t / period * 2 + 1))


def lift(a, leg, much, up=0.0, ahead=0.0, out=0.0, lie=0.0):
    """One foot off the ground: raised, reached ahead, put outwards; `lie` tips its point up."""
    h = foot(a.rig, leg)
    side = 1 if leg.endswith("L") else -1
    a.own[leg] = (much, h + (side * out, -ahead, up), rot("X", -lie), 0)
    if leg[3] == "1":                                     # the feeler beside it makes room
        a.turn(f"Palp{leg[4]}_0", "Z", -side * 9 * much), a.turn(f"Palp{leg[4]}_1", "X", -9 * much)


def spider_idle(rig, t):
    """Quite still, as they are, but for the feelers; now and then one long leg goes up, feels about and is put down again."""
    a = Act(rig)
    feelers(a, t, 6.0, 0.8), belly(a, t, 3.0)
    fangs(a, 0.05 + 0.10 * max(0.0, math.sin(TAU * t / 3)) ** 3, 0.3 * max(0.0, math.sin(TAU * t / 2)) ** 4)
    a.body(up=0.010 * math.sin(TAU * t / 3), pitch=0.8 * math.sin(TAU * t / 6), yaw=1.2 * math.sin(TAU * t / 6 + 1))
    for leg, at in (("Leg1L", 0.8), ("Leg2R", 2.6), ("Leg1R", 4.1)):
        m = key(t, (0, 0), (at, 0), (at + 0.22, 1), (at + 0.95, 1), (at + 1.25, 0), (6.0, 0))
        if m > 0:
            tap = math.sin((t - at) * TAU * 1.7)
            lift(a, leg, m, 0.24 + 0.07 * tap, 0.13 + 0.06 * tap, -0.06, 12 + 10 * tap)
    return a


def spider_go(rig, u, fast):
    """The body is carried dead level, like something on a tray; at a run it lies lower and the jaws come up."""
    a = Act(rig)
    a.body(up=0.025 + 0.03 * fast + 0.010 * math.sin(TAU * 4 * u), roll=1.4 * math.sin(TAU * u), yaw=1.6 * math.sin(TAU * u + 0.8), pitch=1.5 * fast)
    a.turn("Belly", "Z", 3.0 * math.sin(TAU * u - 0.7)), a.turn("Belly", "X", 1.2 * math.sin(TAU * 2 * u) - 3 * fast)
    feelers(a, u, 1.0, 0.55), fangs(a, 0.05 + 0.35 * fast)
    return a


def spider_bite(rig, t):
    """It throws its whole front forward and both fangs go in, downwards. Lands at 0.20 s, 0.75 long."""
    a = Act(rig)
    fangs(a, key(t, (0, 0), (0.12, 1.1), (0.18, 1.0), (0.22, -0.12), (0.34, 0.05), (0.75, 0)), key(t, (0, 0), (0.12, 0.6), (0.22, 0), (0.75, 0)))
    a.body(ahead=key(t, (0, 0), (0.10, -0.16), (0.20, 0.44), (0.30, 0.38), (0.75, 0)), up=key(t, (0, 0), (0.10, 0.10), (0.20, 0.10), (0.30, 0.05), (0.75, 0)), pitch=key(t, (0, 0), (0.10, 20), (0.21, -5), (0.36, -2), (0.75, 0)))
    a.turn("Belly", "X", key(t, (0, 0), (0.10, -9), (0.22, 11), (0.75, 0)))
    for leg in ("Leg1L", "Leg1R"):
        m = key(t, (0, 0), (0.07, 1), (0.36, 1), (0.60, 0))
        lift(a, leg, m, key(t, (0, 0), (0.10, 0.62), (0.21, 0.30), (0.36, 0.22), (0.75, 0)), key(t, (0, 0), (0.10, 0.10), (0.21, 0.36), (0.75, 0)), key(t, (0, 0), (0.10, 0.10), (0.21, -0.26), (0.75, 0)), key(t, (0, 0), (0.10, 45), (0.21, 5), (0.75, 0)))
    feelers(a, t, 0.75, 0.6)
    return a


def spider_rake(rig, t):
    """Both front legs go up and come down together like picks. Lands at 0.26 s, 0.90 long."""
    a = Act(rig)
    a.body(ahead=key(t, (0, 0), (0.15, -0.12), (0.27, 0.22), (0.9, 0)), up=key(t, (0, 0), (0.15, 0.12), (0.27, 0.03), (0.9, 0)), pitch=key(t, (0, 0), (0.15, 19), (0.27, -3), (0.9, 0)))
    for k, late in (("L", 0.0), ("R", 0.035)):
        q = max(0.0, t - late)
        m = key(q, (0, 0), (0.08, 1), (0.45, 1), (0.75, 0), (0.9, 0))
        lift(a, f"Leg1{k}", m, key(q, (0, 0), (0.15, 1.05), (0.26, 0.10), (0.36, 0.035), (0.55, 0.12), (0.9, 0)), key(q, (0, 0), (0.15, 0.0), (0.26, 0.46), (0.36, 0.40), (0.9, 0)),
             key(q, (0, 0), (0.15, 0.0), (0.26, -0.55), (0.9, 0)), key(q, (0, 0), (0.15, 70), (0.26, -8), (0.9, 0)))
    fangs(a, key(t, (0, 0), (0.15, 0.8), (0.4, 0.5), (0.9, 0))), feelers(a, t, 0.9, 0.5)
    a.turn("Belly", "X", key(t, (0, 0), (0.15, -7), (0.28, 7), (0.9, 0)))
    return a


def spider_pounce(rig, t):
    """All of it leaves the ground and lands on whoever it was, fangs first. Lands at 0.34 s, 1.05 long."""
    a = Act(rig)
    up = key(t, (0, 0), (0.14, -0.06), (0.26, 0.42), (0.36, 0.08), (0.44, 0.02), (0.7, 0.0), (1.05, 0))
    ahead = key(t, (0, 0), (0.14, -0.20), (0.26, 0.20), (0.35, 0.50), (0.55, 0.42), (1.05, 0))
    a.body(ahead=ahead, up=up, pitch=key(t, (0, 0), (0.14, 2), (0.24, 21), (0.36, -4), (0.6, 0), (1.05, 0)))
    a.turn("JawL", "X", -8 * key(t, (0, 0), (0.3, 0), (0.42, 1), (1.05, 0))), a.turn("JawR", "X", -8 * key(t, (0, 0), (0.3, 0), (0.42, 1), (1.05, 0)))
    fly = key(t, (0, 0), (0.15, 0), (0.20, 1), (0.31, 1), (0.37, 0.0), (1.05, 0))
    for leg in SPIDER_LEGS:
        k = int(leg[3])
        if k == 1:                                        # the front two take hold
            m = key(t, (0, 0), (0.15, 0), (0.21, 1), (0.60, 1), (0.92, 0), (1.05, 0))
            lift(a, leg, m, key(t, (0, 0), (0.25, 0.85), (0.35, 0.30), (0.6, 0.22), (1.05, 0)), key(t, (0, 0), (0.25, 0.36), (0.35, 0.48), (1.05, 0)), key(t, (0, 0), (0.25, 0.04), (0.35, -0.50), (0.6, -0.46), (1.05, 0)), key(t, (0, 0), (0.25, 45), (0.35, 0), (1.05, 0)))
        elif fly > 0:
            lift(a, leg, fly, max(0.05, up + 0.16), ahead * 0.55 + (0.10 if k == 2 else -0.10), -0.10, 16 if k == 2 else -14)
    fangs(a, key(t, (0, 0), (0.22, 1.15), (0.33, 1.1), (0.37, -0.12), (0.6, 0.1), (1.05, 0)), key(t, (0, 0), (0.22, 0.6), (0.37, 0), (1.05, 0)))
    a.turn("Belly", "X", key(t, (0, 0), (0.14, 6), (0.26, -12), (0.40, 12), (0.7, 0), (1.05, 0))), feelers(a, t, 1.05, 0.5)
    return a


def spider_grab(rig, t):
    """The four front legs shut round somebody at 0.45 s and pull them up under the fangs; it bites, and bites again; at 2.5 it drops them."""
    a = Act(rig)
    chew = key(t, (0, 0), (0.7, 0), (0.82, 1), (0.95, 0.1), (1.35, 0.1), (1.5, 1), (1.62, 0.1), (2.0, 0.1), (2.12, 1), (2.24, 0.1), (3.1, 0))
    a.body(ahead=key(t, (0, 0), (0.18, -0.16), (0.45, 0.42), (0.85, 0.10), (2.4, 0.05), (2.55, 0.18), (3.1, 0)), up=key(t, (0, 0), (0.18, 0.12), (0.45, 0.10), (0.85, 0.32), (2.4, 0.32), (3.1, 0)) - 0.03 * chew,
           pitch=key(t, (0, 0), (0.18, 22), (0.45, 6), (0.85, 24), (2.4, 24), (2.6, 8), (3.1, 0)) - 7 * chew, yaw=5 * math.sin(max(0.0, t - 0.8) * TAU * 1.4) * key(t, (0, 0), (0.9, 1), (2.2, 1), (2.5, 0), (3.1, 0)))
    m = key(t, (0, 0), (0.10, 1), (2.60, 1), (3.0, 0), (3.1, 0))
    for leg, up, ahead, wide in (("Leg1L", 0.62, 0.02, 0.33), ("Leg1R", 0.70, 0.0, 0.33), ("Leg2L", 0.24, 0.02, 0.36), ("Leg2R", 0.20, 0.0, 0.36)):
        k = 1 if leg.endswith("L") else -1
        h = foot(rig, leg)
        hold = np.array((k * wide, -1.02 - ahead, up + 0.14))
        up_ = np.array((k * (wide + (0.12 if rig.who == "Pale" else 0.07)), -0.98 - ahead, up + 0.36))
        work = 0.030 * math.sin(t * TAU * 1.9 + up * 9) * key(t, (0, 0), (0.7, 0), (0.9, 1), (2.3, 1), (2.5, 0), (3.1, 0))
        spot = key(t, (0, h), (0.20, h + (k * 0.12, -0.05, 0.80 if leg[3] == "1" else 0.45)), (0.45, hold), (0.85, up_), (2.4, up_), (2.55, hold + (k * 0.35, -0.10, 0.0)), (3.1, h)) + (0, 0, work)
        if leg[3] == "1":
            a.turn(f"Palp{leg[4]}_0", "Z", -k * 11 * m), a.turn(f"Palp{leg[4]}_2", "X", 10 * m)
        a.own[leg] = (m, spot, rot("Z", k * key(t, (0, 0), (0.2, 0), (0.45, -38), (2.4, -38), (2.6, 0), (3.1, 0))) @ rot("X", key(t, (0, 0), (0.2, -50), (0.45, -10), (2.4, -10), (3.1, 0))), 0)
    fangs(a, key(t, (0, 0), (0.3, 1.0), (0.7, 1.1), (2.3, 1.1), (2.8, 0.2), (3.1, 0)) * (1 - 1.05 * chew), 0.12 * (1 - chew) * key(t, (0, 0), (0.4, 1), (2.4, 1), (2.8, 0), (3.1, 0)))
    a.turn("Belly", "X", key(t, (0, 0), (0.4, 6), (0.9, -8), (2.4, -8), (3.1, 0)) + 3 * chew), feelers(a, t, 1.55, 0.7)
    return a


def spider_hit(rig, t):
    a = Act(rig)
    k = key(t, (0, 0), (0.06, 1), (0.18, -0.3), (0.40, 0))
    a.body(ahead=-0.12 * k, up=-0.07 * k, pitch=6 * k, roll=7 * k)
    a.turn("Belly", "X", -8 * k), a.turn("Belly", "Z", 7 * k)
    lift(a, "Leg1L", max(0.0, k), 0.34, -0.05, 0.05, 30), lift(a, "Leg2R", max(0.0, k), 0.20, -0.08, 0.0, 15)
    fangs(a, 0.7 * max(0.0, k)), feelers(a, t, 0.4, 0.5)
    return a


def spider_roar(rig, t):
    """It stands up on its back four and shows what it has: front legs wide, fangs out, and it shivers so its bristles hiss."""
    a = Act(rig)
    up = key(t, (0, 0), (0.32, 1.06), (0.45, 1), (1.65, 1), (2.2, 0))
    shiver = math.sin(t * TAU * 11) * key(t, (0, 0), (0.45, 0), (0.58, 1), (1.5, 0.8), (1.7, 0), (2.2, 0))
    a.body(ahead=-0.20 * up, up=0.30 * up, pitch=KIND[rig.who]["rear"] * up, yaw=0.7 * shiver)
    wave = TAU * t / 1.1
    for leg, high, wide, back in (("Leg1L", 1.35, 0.22, 0.05), ("Leg1R", 1.35, 0.22, 0.05), ("Leg2L", 0.95, 0.12, -0.15), ("Leg2R", 0.95, 0.12, -0.15)):
        k = 1 if leg.endswith("L") else -1
        lift(a, leg, min(1.0, up), high + 0.05 * math.sin(wave + k + high) + 0.012 * shiver, -back, wide + 0.05 * math.sin(wave * 0.5 + k), 95 if leg[3] == "1" else 60)
    fangs(a, 1.15 * up, 0.9 * up + 0.1 * shiver)
    a.turn("Belly", "X", 13 * up + 1.2 * shiver), feelers(a, t, 1.1, 0.4 + 0.4 * up)
    for s in "LR":
        a.turn(f"Palp{s}_0", "Z", (15 if s == "L" else -15) * up), a.turn(f"Palp{s}_2", "X", 14 * up)
    return a


def spider_die(rig, t):
    """The pressure leaves its legs: it drops where it stands, tips over, and they draw in round it one after another, with a twitch or two left in them."""
    a = Act(rig)
    a.lies = True
    drop = key(t, (0, 0), (0.12, -0.10), (0.42, 1.0), (0.52, 0.93), (0.62, 1), (3.0, 1))
    tip = key(t, (0, 0), (0.25, 0), (0.75, 1.06), (0.95, 1), (3.0, 1))
    low = {"Huntsman": 0.235, "Widow": 0.24, "Pale": 0.50}[rig.who]
    a.body(up=-low * drop, roll=15 * tip, yaw=9 * tip, pitch=-3 * drop)
    twitch = sum(max(0.0, 1 - abs(t - at) / 0.07) for at in (1.75, 1.92, 2.25))
    mid = rig.head[0]
    for i, leg in enumerate(SPIDER_LEGS):
        h = foot(rig, leg)
        at = 0.55 + 0.10 * ((i * 5) % 8)
        fold = key(t, (0, 0), (0.15, 0.0), (0.45, -0.10), (at, 0.0), (at + 0.9, 1), (3.0, 1)) - 0.12 * twitch * (i % 3 == 0)
        way = np.array((h[0] - mid[0], h[1] - mid[1], 0))
        long = np.linalg.norm(way)
        k = 1 if leg.endswith("L") else -1
        spot = np.array((mid[0], mid[1], 0)) + way / long * (long * (1 - fold) + ({"Huntsman": 0.66, "Widow": 0.66, "Pale": 0.64}[rig.who] - 0.07 * (k > 0)) * fold) + (0, 0, h[2] * 0.7 + 0.075 * fold)
        a.own[leg] = (key(t, (0, 0), (0.12, 0.0), (0.40, 1), (3.0, 1)), spot, rot(np.cross(way, (0, 0, 1.0)), -40 * fold), 0)
    fangs(a, key(t, (0, 0), (0.2, 0.9), (1.2, 0.95), (3.0, 0.9)), 0.3)
    for s, k in (("L", 1), ("R", -1)):
        a.turn(f"Palp{s}_0", "X", -30 * drop), a.turn(f"Palp{s}_2", "X", -25 * drop), a.turn(f"Palp{s}_0", "Z", -k * 7 * drop)
        a.turn(f"Jaw{s}", "X", {"Huntsman": -52, "Widow": -8, "Pale": -34}[rig.who] * drop)          # laid out in front, not stuck in the ground
    a.turn("Belly", "X", {"Huntsman": 4, "Widow": -2, "Pale": 10}[rig.who] * drop)
    return a


SPIDER = {"Idle": (spider_idle, 6.0), "Attack": (spider_bite, 0.75, 0.20), "AttackL": (spider_rake, 0.90, 0.26), "AttackBite": (spider_pounce, 1.05, 0.34), "AttackGrab": (spider_grab, 3.1), "Hit": (spider_hit, 0.40), "Roar": (spider_roar, 2.2), "Death": (spider_die, 3.0)}
CLIPS = {k: SPIDER for k in KIND}
GO = {k: spider_go for k in KIND}
