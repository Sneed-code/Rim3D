"""What the dungeon monsters do with their bodies (docs/design/dungeon-monsters.md): the spiders, the mimic, the slimes. Said as in acts.py."""
import math

import numpy as np

from rig import Act, between, rot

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
        spot = np.array((mid[0], mid[1], 0)) + way / long * (long * (1 - fold) + ({"Huntsman": 0.66, "Widow": 0.66, "Pale": 0.64}[rig.who] - 0.07 * (k > 0)) * fold) + (0, 0, h[2] * 0.7 + 0.009 + 0.075 * fold)
        a.own[leg] = (key(t, (0, 0), (0.12, 0.0), (0.40, 1), (3.0, 1)), spot, rot(np.cross(way, (0, 0, 1.0)), -40 * fold), 0)
    fangs(a, key(t, (0, 0), (0.2, 0.9), (1.2, 0.95), (3.0, 0.9)), 0.3)
    for s, k in (("L", 1), ("R", -1)):
        a.turn(f"Palp{s}_0", "X", -30 * drop), a.turn(f"Palp{s}_2", "X", -25 * drop), a.turn(f"Palp{s}_0", "Z", -k * 7 * drop)
        a.turn(f"Jaw{s}", "X", {"Huntsman": -52, "Widow": -8, "Pale": -34}[rig.who] * drop)          # laid out in front, not stuck in the ground
    a.turn("Belly", "X", {"Huntsman": 4, "Widow": -2, "Pale": 10}[rig.who] * drop)
    return a


# ---------------------------------------------------------------- what bends along a line: tongue, feelers, whips
def smooth(knots, n=8):
    """A line through its knots, without corners."""
    p = np.vstack([2 * knots[0] - knots[1], knots, 2 * knots[-1] - knots[-2]])
    t = np.arange(n)[:, None] / n
    out = [0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3) for a, b, c, d in zip(p[:-3], p[1:-2], p[2:-1], p[3:])]
    return np.vstack([*out, knots[-1:]])


def follow(a, names, line, base=None):
    """Lays a chain of bones along a line in the resting body's space. `base`: how what it hangs on is turned (its own turn, if it hangs on the root)."""
    rig = a.rig
    b = [rig.at[n] for n in names]
    far = np.r_[0, np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))]
    at = np.r_[0, np.cumsum([np.linalg.norm((rig.head[q] if q is not None else rig.tail[b[-1]]) - rig.head[p]) for p, q in zip(b, b[1:] + [None])])]
    pts = np.stack([np.interp(at, far, line[:, k]) for k in range(3)], 1)
    over = np.maximum(at - far[-1], 0)[:, None]           # a line too short goes on as it ended
    pts += over * (line[-1] - line[-2]) / max(np.linalg.norm(line[-1] - line[-2]), 1e-9)
    G = np.eye(3) if base is None else base
    for k, i in enumerate(b):
        rest = (rig.head[b[k + 1]] if k + 1 < len(b) else rig.tail[i]) - rig.head[i]
        now = between(G @ rest, pts[k + 1] - pts[k]) @ G
        a.R[i] = G.T @ now
        G = now


# ---------------------------------------------------------------- the mimic
MIMIC_LEGS = ("LegFL", "LegFR", "LegBL", "LegBR")
WIDE_OPEN = 62.0                                          # how far its lid stands open as it was sculpted
BOX, RIM = 0.40, 0.86                                     # its floor and its rim, stood up
LICK = [f"Tongue{i}" for i in range(1, 12)]
LINES = {
    # out over the lip and hunting along the ground; coiled up inside; tasting its own teeth; drawn back to strike; struck; round somebody; hauled in
    "loll": [(0.02, 0.13, 0.62), (0.03, 0.0, 0.75), (0.05, -0.20, 0.925), (0.07, -0.43, 0.945), (0.13, -0.57, 0.85), (0.10, -0.67, 0.57), (-0.06, -0.72, 0.42), (-0.28, -0.77, 0.45), (-0.36, -0.78, 0.60), (-0.26, -0.77, 0.72)],
    "coil": [(0.02, 0.13, 0.62), (0.22, 0.08, 0.66), (0.33, -0.06, 0.66), (0.14, -0.17, 0.66), (-0.18, -0.17, 0.66), (-0.36, -0.03, 0.66), (-0.22, 0.13, 0.67), (0.06, 0.10, 0.71), (0.18, -0.03, 0.72), (-0.02, -0.06, 0.72)],
    "taste": [(0.02, 0.13, 0.62), (0.10, 0.03, 0.74), (0.20, -0.12, 0.93), (0.27, -0.27, 1.05), (0.14, -0.40, 1.08), (-0.08, -0.42, 1.05), (-0.28, -0.40, 1.02), (-0.42, -0.36, 1.05), (-0.48, -0.28, 1.14), (-0.42, -0.20, 1.18)],
    "back": [(0.02, 0.13, 0.62), (0.03, 0.02, 0.78), (0.06, -0.10, 0.98), (0.12, -0.24, 1.16), (0.10, -0.38, 1.34), (-0.06, -0.40, 1.52), (-0.24, -0.28, 1.62), (-0.36, -0.10, 1.68), (-0.34, 0.12, 1.72), (-0.22, 0.28, 1.72)],
    "strike": [(0.02, 0.13, 0.62), (0.02, 0.00, 0.78), (0.02, -0.20, 0.94), (0.01, -0.45, 1.02), (0.00, -0.70, 1.06), (0.00, -0.95, 1.07), (0.00, -1.20, 1.07), (0.00, -1.45, 1.06), (0.00, -1.70, 1.05), (0.00, -1.95, 1.03)],
    "wrap": [(0.02, 0.13, 0.62), (0.03, -0.02, 0.80), (0.08, -0.24, 0.96), (0.20, -0.52, 1.05), (0.33, -0.86, 1.08), (0.27, -1.16, 1.09), (0.02, -1.29, 1.10), (-0.25, -1.13, 1.11), (-0.27, -0.88, 1.13), (-0.03, -0.76, 1.16)],
    "haul": [(0.02, 0.13, 0.62), (0.10, 0.12, 0.76), (0.26, 0.06, 0.88), (0.34, -0.10, 0.96), (0.30, -0.30, 1.00), (0.10, -0.40, 1.02), (-0.14, -0.38, 1.03), (-0.30, -0.24, 1.04), (-0.27, -0.04, 1.06), (-0.10, 0.04, 1.08)],
}
LINES = {k: np.array(v, float) for k, v in LINES.items()}


def tongue(a, t, *keys, wave=0.02, speed=1.0):
    """Between lines it knows: (time, line). It is never still: a wave runs down it, wider towards its tip."""
    line = key(t, *((at, LINES[name]) for at, name in keys)) if len(keys) > 1 else LINES[keys[0][1]]
    line = np.array(line, float)
    n = np.arange(len(line)) / (len(line) - 1)
    w = TAU * speed * t
    line = line + wave * n[:, None] * np.stack([np.sin(w - 5 * n), 0.5 * np.sin(2 * w - 4 * n + 1), 0.8 * np.sin(w * 1.0 - 6 * n + 2)], 1)
    follow(a, LICK, smooth(line))


def lid(a, open_, teeth=None):
    """`open_`: degrees. As it shuts, its teeth lie down into its mouth and its slivers slide back into the boards: shut, it is a chest."""
    a.turn("Lid", "X", WIDE_OPEN - open_)
    down = np.clip(1 - open_ / 26.0, 0, 1) if teeth is None else 1 - teeth
    down = down * down * (3 - 2 * down)
    if down <= 0:
        return
    c, s = math.cos(math.radians(WIDE_OPEN)), math.sin(math.radians(WIDE_OPEN))
    up, along = np.array((0, s, c)), np.array((0, c, -s))
    for n in "FI":
        a.turn(f"TeethD{n}", "X", -82 * down), a.turn(f"TeethU{n}", "X", 82 * down)
    for n, k in (("L", 1), ("R", -1)):
        a.turn(f"TeethD{n}", "Y", -k * 82 * down), a.turn(f"TeethU{n}", along, k * 82 * down)
    a.T[a.rig.at["SplintD"]] += (0, 0.004 * down, -0.080 * down)
    a.T[a.rig.at["SplintU"]] += up * 0.080 * down


def eyes(a, t, to=(0.0, 0.0), blink=0.0, wide=0.0):
    """Six eyes, each in its own time; `to`: where they all look, degrees left and up. `blink` 1: shut."""
    for i in range(6):
        d = a.rig.tail[a.rig.at[f"Eye{i}"]] - a.rig.head[a.rig.at[f"Eye{i}"]]
        side = np.cross((0, 0, 1.0), d)
        up = np.cross(d, side)
        a.turn(f"Eye{i}", up, to[0] + 9 * jerk(t, 0.75, i + 0.3, 8)), a.turn(f"Eye{i}", side, -to[1] + 6 * jerk(t, 0.75, i + 5.1, 8))
        own = max(0.0, 1 - abs(((t + i * 0.83) % 3.0) - 1.5) / 0.09)
        s = max(blink, own) - 0.35 * wide
        a.turn(f"Eye{i}_LidU", side, 40 * s), a.turn(f"Eye{i}_LidD", side, -26 * s)


def tucked(a, down, legs=None):
    """`down` 1: flat on its floor. `legs` 1: folded up inside it; on their way out they go down through that floor, never through its sides."""
    legs = down if legs is None else legs
    a.body(up=-0.398 * down)
    if legs <= 0:
        return
    floor = BOX + a.extra[1][2]
    for leg in MIMIC_LEGS:
        kx, ky = (1 if leg[4] == "L" else -1), (-1 if leg[3] == "F" else 1)
        a.turn(leg + "_1", "Z", kx * ky * 160 * key(legs, (0, 0), (0.45, 0.25), (1, 1)))
        inside = np.array((kx * (-0.26 if ky < 0 else -0.20), ky * (0.04 if kx > 0 else -0.07), floor + 0.20 + (0.05 if kx > 0 else -0.03)))
        below = np.array((kx * 0.40, ky * 0.22, max(0.09, floor - 0.24)))
        spot = key(legs, (0, foot(a.rig, leg)), (0.40, below), (0.62, below), (1, inside))
        a.own[leg] = (min(1.0, legs * 5), spot, rot("Z", kx * ky * 165 * key(legs, (0, 0), (0.6, 0), (1, 1))), 0.8 * min(1.0, legs * 2))


def mimic_lurk(rig, t):
    """A chest. That is all anybody sees."""
    a = Act(rig)
    lid(a, 0.0), tucked(a, 1.0), tongue(a, 0.0, (0, "coil"), wave=0), eyes(a, 0.0, blink=1.0)
    return a


def mimic_spring(rig, t):
    """The lid flies up, and all at once it stands. 0.9 long."""
    a = Act(rig)
    lid(a, key(t, (0, 0), (0.06, 5), (0.20, 98), (0.34, 74), (0.60, 66), (0.9, WIDE_OPEN)))
    a.body(up=key(t, (0, 0), (0.07, 0), (0.20, 0.36), (0.30, 0.26), (0.42, -0.07), (0.60, 0.02), (0.9, 0)), pitch=key(t, (0, 0), (0.12, 0), (0.25, 13), (0.45, -5), (0.9, 0)))
    tucked(a, key(t, (0, 1), (0.08, 1), (0.24, 0), (0.9, 0)), key(t, (0, 1), (0.13, 1), (0.22, 0.5), (0.34, 0), (0.9, 0)))
    tongue(a, t, (0, "coil"), (0.12, "coil"), (0.30, "back"), (0.52, "strike"), (0.9, "loll"), wave=0.05 * min(1.0, t * 3))
    eyes(a, t, wide=1.0 if t > 0.1 else 0.0, blink=1.0 if t < 0.12 else 0.0)
    return a


def mimic_idle(rig, t):
    """It breathes through its lid; the tongue hunts about, comes up, tastes its own teeth and goes down again."""
    a = Act(rig)
    lid(a, WIDE_OPEN - 9 + 5 * math.sin(TAU * t / 3) + 1.5 * math.sin(TAU * t / 1.5), 1.0)
    tongue(a, t, (0, "loll"), (1.6, "loll"), (2.5, "taste"), (3.9, "taste"), (4.8, "loll"), (6.0, "loll"), wave=0.055, speed=1 / 2)
    a.body(up=0.012 * math.sin(TAU * t / 3), roll=1.2 * math.sin(TAU * t / 6), pitch=1.0 * math.sin(TAU * t / 3 + 1))
    eyes(a, t, (14 * math.sin(TAU * t / 6), 0))
    return a


def mimic_go(rig, u, fast):
    """It lollops: a box thrown from its back legs to its front ones, lid clapping."""
    a = Act(rig)
    w = TAU * u
    lid(a, 34 + 14 * math.sin(2 * w) - 6 * fast, 1.0)
    a.body(up=0.02 - 0.03 * fast + 0.035 * (1 + fast) * math.sin(2 * w), pitch=(3 + 4 * fast) * math.sin(2 * w + 1.2), roll=(4 - fast) * math.sin(w), yaw=3 * math.sin(w + 0.7))
    line = LINES["loll"] * (1 - 0.4 * fast) + LINES["taste"] * 0.4 * fast
    n = np.arange(len(line)) / (len(line) - 1)
    line = line + 0.10 * n[:, None] * np.stack([np.sin(w - 4 * n), 0.4 * np.sin(2 * w - 4 * n), 0.7 * np.sin(2 * w - 3 * n + 1)], 1)
    follow(a, LICK, smooth(line)), eyes(a, 0.0)
    return a


def mimic_chomp(rig, t):
    """The whole box is thrown forward open and shuts on whoever is there. Lands at 0.22 s, 0.85 long."""
    a = Act(rig)
    lid(a, key(t, (0, WIDE_OPEN), (0.13, 96), (0.18, 92), (0.225, 15), (0.29, 30), (0.36, 13), (0.50, 30), (0.85, WIDE_OPEN)), 1.0)
    a.body(ahead=key(t, (0, 0), (0.12, -0.16), (0.22, 0.27), (0.36, 0.22), (0.85, 0)), up=key(t, (0, 0), (0.12, 0.04), (0.22, 0.07), (0.36, 0.0), (0.85, 0)), pitch=key(t, (0, 0), (0.12, 15), (0.22, -15), (0.36, -8), (0.85, 0)))
    tongue(a, t, (0, "loll"), (0.12, "taste"), (0.20, "coil"), (0.45, "coil"), (0.85, "loll"), wave=0.03)
    eyes(a, t, wide=1.0)
    return a


def mimic_lash(rig, t):
    """The tongue goes back over its lid and comes round like a whip. Lands at 0.26 s, 0.95 long."""
    a = Act(rig)
    swing = key(t, (0, 0), (0.15, 0.25), (0.26, 0.0), (0.42, -0.62), (0.95, 0))
    lid(a, key(t, (0, WIDE_OPEN), (0.17, 88), (0.30, 70), (0.95, WIDE_OPEN)), 1.0)
    line = np.array(key(t, (0, LINES["loll"]), (0.12, LINES["back"]), (0.27, LINES["strike"]), (0.36, LINES["strike"]), (0.62, LINES["loll"] * 0.5 + LINES["strike"] * 0.5), (0.95, LINES["loll"])), float)
    n = np.arange(len(line)) / (len(line) - 1)
    line[:, 0] += 1.15 * swing * n ** 1.6
    line[:, 2] += 0.12 * np.sin(TAU * (t * 2.2 - n)) * n * key(t, (0, 0), (0.26, 1), (0.95, 0))
    follow(a, LICK, smooth(line))
    a.body(ahead=key(t, (0, 0), (0.16, -0.12), (0.27, 0.16), (0.95, 0)), yaw=10 * swing, pitch=key(t, (0, 0), (0.16, 8), (0.27, -6), (0.95, 0)), roll=-5 * swing)
    eyes(a, t, (20 * swing, 0), wide=1.0)
    return a


def mimic_slam(rig, t):
    """It jumps, shut, and comes down on them with all its boards and iron. Lands at 0.38 s, 1.1 long."""
    a = Act(rig)
    up = key(t, (0, 0), (0.15, -0.14), (0.28, 0.62), (0.39, 0.04), (0.47, -0.08), (0.62, 0.02), (1.1, 0))
    ahead = key(t, (0, 0), (0.15, -0.12), (0.28, 0.16), (0.38, 0.28), (0.6, 0.22), (1.1, 0))
    lid(a, key(t, (0, WIDE_OPEN), (0.13, 40), (0.20, 24), (0.40, 24), (0.50, 52), (0.62, 40), (1.1, WIDE_OPEN)), 1.0)
    a.body(ahead=ahead, up=up, pitch=key(t, (0, 0), (0.15, -5), (0.27, 24), (0.38, -12), (0.55, 3), (1.1, 0)))
    fly = key(t, (0, 0), (0.17, 0), (0.22, 1), (0.35, 1), (0.42, 0), (1.1, 0))
    if fly > 0:
        for leg in MIMIC_LEGS:
            k = 1 if leg[4] == "L" else -1
            h = foot(rig, leg)
            a.own[leg] = (fly, h + (-0.05 * k, -0.6 * ahead, max(0.03, up + 0.10)), rot("X", 14 if leg[3] == "F" else -22), 0.4)
    tongue(a, t, (0, "loll"), (0.14, "coil"), (0.55, "coil"), (0.80, "taste"), (1.1, "loll"), wave=0.03), eyes(a, t, wide=1.0)
    return a


def mimic_grab(rig, t):
    """The tongue goes round somebody at 0.40 s and hauls them in; from 1.0 it chews, three times, and at 2.75 it spits out what is left."""
    a = Act(rig)
    bite = sum(max(0.0, 1 - abs(t - at) / 0.17) ** 1.5 for at in (1.22, 1.68, 2.14))
    lid(a, key(t, (0, WIDE_OPEN), (0.22, 86), (0.9, 98), (1.05, 84), (2.4, 80), (2.62, 70), (2.76, 104), (3.4, WIDE_OPEN)) - 34 * bite, 1.0)
    tongue(a, t, (0, "loll"), (0.18, "back"), (0.32, "strike"), (0.44, "wrap"), (0.62, "wrap"), (1.02, "haul"), (2.55, "haul"), (2.75, "strike"), (3.4, "loll"), wave=0.035)
    a.body(ahead=key(t, (0, 0), (0.2, -0.12), (0.4, 0.14), (0.65, -0.05), (1.0, -0.17), (1.2, -0.06), (2.55, -0.12), (2.76, 0.16), (3.4, 0)), up=key(t, (0, 0), (0.6, -0.05), (1.0, 0.03), (3.4, 0)) - 0.05 * bite,
           pitch=key(t, (0, 0), (0.4, -4), (0.7, 4), (1.0, 13), (2.5, 9), (2.76, -9), (3.4, 0)) - 9 * bite, yaw=6 * math.sin(max(0.0, t - 1.0) * TAU * 1.1) * key(t, (0, 0), (1.0, 0), (1.2, 1), (2.3, 1), (2.55, 0), (3.4, 0)))
    eyes(a, t, blink=min(1.0, bite) * 0.9)
    return a


def mimic_hit(rig, t):
    a = Act(rig)
    k = key(t, (0, 0), (0.06, 1), (0.18, -0.3), (0.42, 0))
    a.body(ahead=-0.13 * k, up=-0.05 * k, pitch=8 * k, roll=6 * k)
    lid(a, WIDE_OPEN + key(t, (0, 0), (0.07, -34), (0.17, 16), (0.42, 0)), 1.0)
    line = LINES["loll"] + np.linspace(0, 1, 10)[:, None] ** 1.3 * np.array((0.22, -0.10, 0.16)) * k
    follow(a, LICK, smooth(line)), eyes(a, t, blink=max(0.0, k))
    return a


def mimic_roar(rig, t):
    """Everything it has: lid right back, tongue straight up and shaking, all its eyes wide."""
    a = Act(rig)
    up = key(t, (0, 0), (0.34, 1.05), (0.48, 1), (1.6, 1), (2.2, 0))
    shiver = math.sin(t * TAU * 12) * key(t, (0, 0), (0.42, 0), (0.55, 1), (1.45, 0.8), (1.65, 0), (2.2, 0))
    lid(a, WIDE_OPEN + 44 * up + 2.0 * shiver, 1.0)
    stand = LINES["back"] * 0.75 + LINES["strike"] * 0.25 + np.linspace(0, 1, 10)[:, None] * (0.25, -0.05, 0.10)
    n = np.linspace(0, 1, 10)
    line = LINES["loll"] * (1 - min(1, up)) + stand * min(1, up) + 0.09 * up * n[:, None] * np.stack([np.sin(TAU * (t * 2.4 - n)), 0 * n, 0.5 * np.sin(TAU * (t * 2.4 - n) + 1)], 1)
    follow(a, LICK, smooth(line))
    a.body(up=0.12 * up, pitch=11 * up + 0.8 * shiver, ahead=-0.08 * up, yaw=0.8 * shiver)
    eyes(a, t, (0, -10 * up), wide=up)
    return a


def mimic_die(rig, t):
    """Its legs go from under it one by one, the box drops on its corner and rocks flat, the lid falls back and the tongue runs out over the edge."""
    a = Act(rig)
    a.lies = True
    s = key(t, (0, 0), (0.18, 0.05), (0.62, 1), (0.72, 0.93), (0.82, 1), (3.0, 1))
    rock = key(t, (0, 0), (0.30, 1), (0.62, 0.55), (0.80, -0.22), (0.98, 0.10), (1.15, 0), (3.0, 0))
    a.body(up=-0.392 * s + 0.09 * abs(rock) * s, roll=11 * rock, pitch=5 * rock, yaw=6 * s)
    lid(a, key(t, (0, WIDE_OPEN), (0.2, 80), (0.62, 40), (0.85, 96), (1.05, 108), (1.2, 104), (3.0, 105)), 1.0)
    for i, leg in enumerate(MIMIC_LEGS):
        kx, ky = (1 if leg[4] == "L" else -1), (-1 if leg[3] == "F" else 1)
        h, at = foot(rig, leg), (0.45, 0.70, 0.95, 0.60)[i]
        m = key(t, (0, 0), (0.10, 0), (at, 1), (3.0, 1))
        a.own[leg] = (m, h + (kx * 0.10 * m, ky * (0.10 + 0.05 * (i % 3)) * m, -0.015 * m), rot("Z", kx * ky * -24 * m), 0.35 * m)
    out = np.array([(0.02, 0.13, 0.62), (0.03, 0.0, 0.75), (0.05, -0.20, 0.925), (0.07, -0.42, 0.945), (0.09, -0.53, 0.86), (0.10, -0.57, 0.66), (0.08, -0.64, 0.49), (0.0, -0.86, 0.445), (-0.14, -1.08, 0.44), (-0.32, -1.20, 0.44)])
    m = key(t, (0, 0), (0.5, 0.2), (1.35, 1), (3.0, 1))
    n = np.linspace(0, 1, 10)
    follow(a, LICK, smooth(LINES["loll"] * (1 - m) + out * m + (1 - m) * 0.06 * n[:, None] * np.sin(TAU * (t * 2 - n))[:, None]))
    eyes(a, 0.0, (0, -14 * m), blink=0.55 * m)
    return a


MIMIC = {"Idle": (mimic_idle, 6.0), "Lurk": (mimic_lurk, 0.5), "Spring": (mimic_spring, 0.9), "Attack": (mimic_chomp, 0.85, 0.22), "AttackL": (mimic_lash, 0.95, 0.26), "AttackBite": (mimic_slam, 1.1, 0.38), "AttackGrab": (mimic_grab, 3.4), "Hit": (mimic_hit, 0.42), "Roar": (mimic_roar, 2.2), "Death": (mimic_die, 3.0)}

SPIDER = {"Idle": (spider_idle, 6.0), "Attack": (spider_bite, 0.75, 0.20), "AttackL": (spider_rake, 0.90, 0.26), "AttackBite": (spider_pounce, 1.05, 0.34), "AttackGrab": (spider_grab, 3.1), "Hit": (spider_hit, 0.40), "Roar": (spider_roar, 2.2), "Death": (spider_die, 3.0)}
# ---------------------------------------------------------------- the slimes
TALL = {"SlimeCube": 2.05, "SlimeOoze": 1.25, "SlimeTar": 1.70}
SOFT = {"SlimeCube": 0.75, "SlimeOoze": 1.15, "SlimeTar": 1.0}    # how much each gives


class Jelly:
    """Shapes a slime at one moment: every place in it is somewhere else (`moves`: functions of a place at rest, one after another). What hangs in it
    follows late and turns as it goes, and never leaves it."""

    def __init__(self, a, t, still=1.0):
        self.a, self.t, self.moves, self.still = a, t, [], still
        self.h, self.s = TALL[a.rig.who], SOFT[a.rig.who]

    def __call__(self, fn):
        self.moves.append(fn)

    def swell(self, up):
        """Taller by this share, and as much thinner: it never grows."""
        k = 1 / math.sqrt(1 + up)
        self(lambda p: (p[0] * k, p[1] * k, p[2] * (1 + up)))

    def lean(self, ahead, left=0.0, curve=1.5):
        """Its top goes over by so many metres; its foot stays."""
        def go(p):
            q = max(0.0, p[2] / self.h) ** curve
            return p[0] + left * q, p[1] - ahead * q, p[2] - 0.22 * (ahead * ahead + left * left) * q
        self(go)

    def wave(self, much, w, long=2.2):
        """What runs through it after every push."""
        def go(p):
            q = p[2] / self.h
            f = math.sin(w - long * p[1] - 1.3 * p[2])
            g = math.sin(w * 1.0 - long * p[0] + 1.1 - 1.7 * p[2])
            return p[0] + much * 0.7 * g * (0.2 + q), p[1] + much * f * (0.2 + q), p[2] + much * 0.6 * f * q
        self(go)

    def push(self, at, by, wide):
        """One part of it comes out, drawing the rest a little along."""
        at, by = np.array(at, float), np.array(by, float)

        def go(p):
            return p + by * math.exp(-(((p - at) / wide) ** 2).sum())
        self(go)

    def place(self, p):
        p = np.asarray(p, float)
        for m in self.moves:
            p = np.asarray(m(p), float)
        return p

    def done(self, roll=0.0, sink=0.0):
        """`sink` 1: what hung in it lies on the floor."""
        a, rig = self.a, self.a.rig
        a.loose = min(1.0, 2.5 * sink)
        for i, n in enumerate(rig.names):
            if n.startswith("Net"):
                a.T[i] = self.place(rig.head[i]) - rig.head[i]
                a.T[i][2] = max(a.T[i][2], -rig.head[i][2])
            elif n.startswith("Bit"):
                k = sum(ord(c) * (q + 3) for q, c in enumerate(n))
                w = TAU * self.t / 6
                off = 0.014 * self.still * np.array((math.sin(w + k), math.sin(w + k * 1.7), math.sin(w * 2 + k * 2.3)))
                spot = self.place(rig.head[i]) + off
                spot[2] = max(spot[2], min(rig.head[i][2], 0.45))
                spot[2] = spot[2] * (1 - sink) + (0.07 + 0.02 * (k % 4)) * sink
                a.T[i] = spot - rig.head[i]
                a.R[i] = rot("Z", 2.4 * self.still * math.sin(w + k * 0.7) + roll * (((k % 7) - 3) / 3)) @ rot("X", 3.0 * self.still * math.sin(w + k) + (roll * 0.6 + 10 * sink) * (((k % 5) - 2) / 2)) @ a.R[i]
                if sink:
                    long = a.R[i] @ (rig.tail[i] - rig.head[i])
                    flat = np.array((long[0] + 1e-4, long[1], 0.0))
                    a.R[i] = rot(np.cross(long, flat), min(1.0, 2.2 * sink) * math.degrees(math.acos(np.clip(np.linalg.norm(flat) / np.linalg.norm(long), -1, 1)))) @ a.R[i]
                own = rig.P[rig.I[:, 0] == i]
                low = a.T[i][2] + rig.head[i][2] + ((own - rig.head[i]) @ a.R[i].T)[:, 2].min(initial=0.0)
                a.T[i][2] += max(0.0, 0.006 - low)         # no end of it goes through the floor
            elif n.startswith("Whip") and n.endswith("_1"):
                a.T[i] = self.place(rig.head[i]) - rig.head[i]
                a.T[i][2] = max(a.T[i][2], 0.235 - rig.head[i][2])
        return a


ARM = {                                                   # where the tar's left arm lies, shoulder to hand; its right is the mirror of it
    "rest": [(0.27, -0.01, 1.25), (0.40, -0.02, 1.27), (0.70, -0.14, 1.02), (0.86, -0.40, 0.70), (0.84, -0.70, 0.36), (0.78, -0.94, 0.13)],
    "up": [(0.27, -0.01, 1.25), (0.50, 0.02, 1.38), (0.84, 0.04, 1.60), (1.00, -0.04, 1.96), (0.94, -0.20, 2.28), (0.80, -0.44, 2.44)],
    "wide": [(0.27, -0.01, 1.25), (0.52, 0.00, 1.36), (0.92, -0.06, 1.42), (1.28, -0.22, 1.34), (1.52, -0.46, 1.20), (1.62, -0.72, 1.12)],
    "back": [(0.27, -0.01, 1.25), (0.50, 0.10, 1.32), (0.86, 0.30, 1.32), (1.14, 0.44, 1.12), (1.34, 0.46, 0.84), (1.46, 0.36, 0.60)],
    "hit": [(0.27, -0.01, 1.25), (0.40, -0.20, 1.24), (0.46, -0.58, 1.14), (0.44, -0.94, 1.00), (0.40, -1.30, 0.86), (0.36, -1.62, 0.70)],
    "across": [(0.27, -0.01, 1.25), (0.42, -0.26, 1.24), (0.38, -0.66, 1.16), (0.12, -0.96, 1.06), (-0.24, -1.14, 0.96), (-0.56, -1.14, 0.86)],
    "slam": [(0.27, -0.01, 1.25), (0.42, -0.22, 1.22), (0.50, -0.60, 1.02), (0.48, -0.96, 0.70), (0.42, -1.26, 0.42), (0.38, -1.50, 0.24)],
    "hold": [(0.27, -0.01, 1.25), (0.46, -0.16, 1.24), (0.60, -0.48, 1.14), (0.56, -0.86, 1.00), (0.30, -1.14, 0.92), (0.10, -1.20, 0.90)],
    "pull": [(0.27, -0.01, 1.25), (0.52, -0.04, 1.20), (0.74, -0.26, 1.02), (0.68, -0.60, 0.88), (0.42, -0.70, 0.86), (0.20, -0.62, 0.90)],
}
ARM = {k: np.array(v, float) for k, v in ARM.items()}


def arms(a, j, t, left, right=None, wave=0.03, speed=0.33):
    """The tar's arms, each between lines it knows: [(time, line)]. Its shoulders go where the heap takes them."""
    if "Whip1_1" not in a.rig.at:
        return
    for n, k, keys in ((1, 1, left), (2, -1, right or left)):
        line = np.array(key(t, *((at, ARM[w] if isinstance(w, str) else w) for at, w in keys)) if len(keys) > 1 else ARM[keys[0][1]], float) * (k, 1, 1)
        q = np.linspace(0, 1, 6)
        w = TAU * speed * t + (0.0 if k > 0 else 1.7)
        line = line + wave * q[:, None] * np.stack([np.sin(w - 4 * q), 0.8 * np.sin(w * 1.0 - 5 * q + 1), 0.7 * np.sin(2 * w - 4 * q)], 1)
        i = a.rig.at[f"Whip{n}_1"]
        root = j.place(a.rig.head[i])
        root[2] = max(root[2], 0.235)
        line = line + (root - line[0]) * (1 - q[:, None] * 0.55)
        line[1:, 2] = np.maximum(line[1:, 2], 0.215)
        follow(a, [f"Whip{n}_{m}" for m in range(1, 7)], smooth(line))


def slime_idle(rig, t):
    a = Act(rig)
    j = Jelly(a, t)
    j.swell(0.022 * j.s * math.sin(TAU * t / 3))
    j.wave(0.030 * j.s, TAU * t / 3), j.lean(0.05 * math.sin(TAU * t / 6), 0.05 * math.sin(TAU * t / 6 + 1.6))
    arms(a, j, t, [(0, "rest")], wave=0.05)
    return j.done()


def slime_go(rig, u, fast):
    """It pours: the top goes ahead, the front swells and comes down, the back is drawn after it."""
    a = Act(rig)
    w = TAU * u * (2 if fast else 1)
    j = Jelly(a, u * 6)
    j.swell(0.075 * j.s * math.sin(w) * (1 + 0.5 * fast))
    j.lean((0.16 + 0.16 * fast) * j.s * (0.55 + math.sin(w - 0.9)), 0.05 * math.sin(TAU * u))
    j.push((0, -1.0, 0.15), (0, -0.20 * (0.5 + 0.5 * math.sin(w - 2.0)), 0.07 * (1 + math.sin(w - 0.6))), (1.2, 0.8, 0.5))
    j.push((0, 1.1, 0.15), (0, -0.16 * (0.5 + 0.5 * math.sin(w + 0.6)), 0), (1.2, 0.7, 0.6))
    j.wave(0.030 * j.s, w)
    if "Whip1_1" in rig.at:                               # hand over hand
        reach = lambda q: ARM["rest"] + (0.5 + 0.5 * math.sin(TAU * q)) * (ARM["slam"] - ARM["rest"]) * 0.75 + max(0.0, math.cos(TAU * q)) * np.linspace(0, 1, 6)[:, None] * (0.04, 0, 0.34)
        arms(a, j, u, [(0, reach(u)), (1, reach(u))], [(0, reach(u + 0.5)), (1, reach(u + 0.5))], wave=0.03, speed=1.0)
    return j.done(roll=4 * math.sin(w))


def slime_slam(rig, t):
    """It draws itself up and back and then all of it falls forward. Lands at 0.42 s, 1.2 long."""
    a = Act(rig)
    j = Jelly(a, t)
    j.swell(key(t, (0, 0), (0.24, 0.22), (0.42, -0.24), (0.55, -0.12), (0.72, 0.05), (0.90, -0.02), (1.2, 0)))
    j.lean(key(t, (0, 0), (0.24, -0.34), (0.42, 0.95), (0.58, 0.72), (1.2, 0)))
    j.push((0, -1.1, 0.2), (0, key(t, (0, 0), (0.24, 0.10), (0.44, -0.42), (0.7, -0.22), (1.2, 0)), 0), (1.3, 0.8, 0.7))
    j.wave(key(t, (0, 0), (0.40, 0), (0.50, 0.09), (1.2, 0)) * j.s, TAU * t * 3)
    arms(a, j, t, [(0, "rest"), (0.24, "up"), (0.42, "slam"), (0.62, "slam"), (1.2, "rest")])
    return j.done(roll=key(t, (0, 0), (0.42, 24), (1.2, 0)))


def slime_lash(rig, t, side=1):
    """One thick arm of it shoots out and is drawn in again. Lands at 0.30 s, 1.0 long."""
    a = Act(rig)
    j = Jelly(a, t)
    out = key(t, (0, 0), (0.16, -0.22), (0.30, 1.0), (0.42, 0.92), (0.75, 0.15), (1.0, 0))
    if "Whip1_1" in rig.at:
        swing, other = [(0, "rest"), (0.16, "back"), (0.30, "hit"), (0.42, "across"), (1.0, "rest")], [(0, "rest"), (0.20, "back"), (1.0, "rest")]
        arms(a, j, t, swing if side > 0 else other, other if side > 0 else swing)
        out *= 0.25
    y = {"SlimeCube": -1.10, "SlimeOoze": -1.0, "SlimeTar": -0.6}[rig.who]
    z = {"SlimeCube": 0.95, "SlimeOoze": 0.60, "SlimeTar": 1.0}[rig.who]
    j.push((0.30 * side, y, z), (-0.18 * side * max(0, out), -1.05 * out, 0.10 * out), (0.85, 0.75, 0.62))
    j.swell(-0.06 * out), j.lean(0.10 * out)
    j.wave(key(t, (0, 0), (0.34, 0.0), (0.45, 0.06), (1.0, 0)) * j.s, TAU * t * 3)
    return j.done(roll=10 * out)


def slime_hop(rig, t):
    """It squats, and jumps, whole, on top of somebody. Lands at 0.46 s, 1.3 long."""
    a = Act(rig)
    j = Jelly(a, t)
    up = key(t, (0, 0), (0.20, 0), (0.34, 0.42), (0.46, 0), (1.3, 0))
    j.swell(key(t, (0, 0), (0.18, -0.26), (0.32, 0.26), (0.46, -0.10), (0.54, -0.30), (0.70, 0.12), (0.88, -0.05), (1.04, 0.02), (1.3, 0)))
    j.lean(key(t, (0, 0), (0.18, -0.12), (0.32, 0.30), (0.50, 0.12), (1.3, 0)))
    j.wave(key(t, (0, 0), (0.46, 0), (0.56, 0.10), (1.3, 0)) * j.s, TAU * t * 2.6)
    ahead = key(t, (0, 0), (0.20, 0), (0.46, 0.55), (0.7, 0.48), (1.3, 0))
    arms(a, j, t, [(0, "rest"), (0.07, ARM["rest"] * 0.6 + ARM["back"] * 0.4), (0.18, "back"), (0.34, "up"), (0.47, "slam"), (0.7, "slam"), (1.3, "rest")])
    a.body(up=up, ahead=ahead)
    return j.done(roll=key(t, (0, 0), (0.46, 0), (0.56, 26), (1.3, 0)))


def slime_grab(rig, t):
    """Its front opens like a mouth, flows round somebody at 0.55 s and shuts behind them. They hang inside; at 2.9 it squeezes them out. 3.6 long."""
    a = Act(rig)
    j = Jelly(a, t)
    hollow = key(t, (0, 0), (0.30, 0.55), (0.55, 0.30), (0.85, -0.12), (1.1, 0), (2.7, 0), (2.92, -0.55), (3.2, 0), (3.6, 0))
    over = key(t, (0, 0), (0.30, 0.10), (0.55, 0.75), (0.90, 0.35), (1.25, 0), (2.7, -0.10), (2.92, 0.25), (3.6, 0))
    y, z = {"SlimeCube": (-1.15, 0.95), "SlimeOoze": (-0.95, 0.55), "SlimeTar": (-0.75, 0.75)}[rig.who]
    j.push((0, y, z), (0, hollow, 0), (0.75, 0.70, 0.75))
    j.push((0, -1.0, TALL[rig.who]), (0, -0.70 * over, -0.10 * over), (1.4, 0.9, 0.55))
    for s in (-1, 1):
        j.push((1.05 * s, -1.0, 0.7), (-0.30 * s * over, -0.55 * over, 0), (0.55, 0.8, 1.2))
    j.push((0, -1.1, 0.0), (0, -0.60 * over, 0), (1.2, 0.8, 0.4))
    churn = key(t, (0, 0), (0.9, 0), (1.3, 1), (2.6, 1), (2.9, 0), (3.6, 0))
    j.swell(0.05 * churn * math.sin(TAU * t * 1.25) + key(t, (0, 0), (2.6, 0), (2.8, 0.12), (2.95, -0.14), (3.2, 0.03), (3.6, 0)))
    j.wave((0.020 + 0.045 * churn) * j.s * key(t, (0, 0), (0.3, 1), (3.2, 1), (3.6, 0)), TAU * t * 1.25)
    arms(a, j, t, [(0, "rest"), (0.30, "wide"), (0.55, "hold"), (0.95, "pull"), (2.6, "pull"), (2.92, "slam"), (3.6, "rest")])
    return j.done(roll=18 * churn * math.sin(TAU * t * 0.625))


def slime_hit(rig, t):
    a = Act(rig)
    j = Jelly(a, t)
    k = key(t, (0, 0), (0.07, 1), (0.20, -0.45), (0.34, 0.2), (0.5, 0))
    y = {"SlimeCube": -1.10, "SlimeOoze": -1.0, "SlimeTar": -0.6}[rig.who]
    j.push((0.1, y, 0.55 * TALL[rig.who]), (0, 0.36 * k, 0), (0.7, 0.7, 0.7)), j.swell(-0.07 * k), j.lean(-0.16 * k)
    j.wave(0.05 * j.s * key(t, (0, 0), (0.1, 1), (0.5, 0)), TAU * t * 4)
    arms(a, j, t, [(0, "rest"), (0.08, ARM["rest"] * 0.6 + ARM["wide"] * 0.4), (0.5, "rest")])
    return j.done(roll=16 * k)


def slime_roar(rig, t):
    """It has no voice: it draws itself up as high as it goes and shudders from the foot to the top."""
    a = Act(rig)
    j = Jelly(a, t)
    up = key(t, (0, 0), (0.12, -0.10), (0.50, 1.08), (0.65, 1), (1.6, 1), (2.0, -0.18), (2.2, 0.05), (2.4, 0))
    j.swell(0.30 * up), j.lean(-0.12 * up)
    j.push((0, -0.4, TALL[rig.who]), (0, -0.10 * up, 0.12 * up), (0.7, 0.8, 0.6))
    j.wave(0.055 * j.s * key(t, (0, 0), (0.45, 0.2), (0.7, 1), (1.6, 1), (2.4, 0)), TAU * t * 5, 3.0)
    arms(a, j, t, [(0, "rest"), (0.5, "wide"), (0.9, ARM["wide"] * 0.6 + ARM["up"] * 0.4), (1.6, "wide"), (2.0, "slam"), (2.4, "rest")], wave=0.06, speed=2.0)
    return j.done(roll=8 * math.sin(TAU * t * 2.5) * max(0.0, up))


def slime_die(rig, t):
    """What held it together lets go: it sags, spreads and runs flat, and what it carried sinks to the floor and lies there. 3.2 long."""
    a = Act(rig)
    j = Jelly(a, t, still=key(t, (0, 1), (1.2, 0), (3.2, 0)))
    gone = key(t, (0, 0), (0.18, -0.06), (0.55, 0.45), (0.75, 0.42), (1.6, 0.93), (2.4, 1), (3.2, 1))
    j.lean(0.10 * min(1.0, 2 * gone), 0.16 * min(1.0, 2 * gone))

    def flat(p):
        far = 1 + (0.42 + 0.12 * math.sin(3 * math.atan2(p[1], p[0]) + 1)) * gone * (1.0 - 0.35 * p[2] / j.h)
        return p[0] * far, p[1] * far, p[2] * (1 - gone * (0.945 - 0.05 * (np.hypot(p[0], p[1]) < 0.5)))
    j(flat)
    j.wave(0.05 * j.s * key(t, (0, 0), (0.4, 1), (1.3, 0.2), (1.8, 0), (3.2, 0)), TAU * t * 2)
    lie = np.array([(0.27, -0.01, 0.20), (0.60, -0.04, 0.17), (0.96, -0.20, 0.18), (1.22, -0.48, 0.19), (1.34, -0.82, 0.20), (1.34, -1.16, 0.21)])
    arms(a, j, t, [(0, "rest"), (0.4, ARM["rest"]), (1.4, lie), (3.2, lie)], wave=0.03 * (1 - min(1.0, t / 1.4)))
    return j.done(sink=key(t, (0, 0), (0.6, 0.05), (1.7, 1), (3.2, 1)))


SLIME = {"Idle": (slime_idle, 6.0), "Attack": (slime_slam, 1.2, 0.42), "AttackL": (slime_lash, 1.0, 0.30), "AttackBite": (slime_hop, 1.3, 0.46), "AttackGrab": (slime_grab, 3.6), "Hit": (slime_hit, 0.5), "Roar": (slime_roar, 2.4), "Death": (slime_die, 3.2)}

CLIPS = {**{k: SPIDER for k in KIND}, **{k: MIMIC for k in ("MimicChest", "MimicCrate")}, **{k: SLIME for k in TALL}}
GO = {**{k: spider_go for k in KIND}, **{k: mimic_go for k in ("MimicChest", "MimicCrate")}, **{k: slime_go for k in TALL}}
