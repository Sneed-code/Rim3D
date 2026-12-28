"""What the mindleeches do with their bodies (docs/design/dungeon-monsters.md). It walks as if it were carried: small steps nobody sees, no nod, the head
held level like a full bowl. Its hands are never idle, the feelers less so. Robe and sleeves swing by themselves (swing.py). As acts.py."""
import math

import numpy as np

from acts_den import follow, smooth, with_body
from rig import Act, blend, rot

TAU = 2 * math.pi
key = jerk = None                                         # acts.py's, given by it
SIDES = (("L", 1), ("R", -1))
LEECHES = ("Mindleech", "MindElder", "MindHusk")
MOUTH = np.array((0, -0.098, 1.722))                      # where its feelers come from
unit = lambda v: np.asarray(v, float) / np.linalg.norm(v)


def frame(way, back):
    """A hand: along its fingers, the back of it, across it."""
    w = unit(way)
    b = unit(np.asarray(back, float) - w * (np.asarray(back, float) @ w))
    return np.stack([w, b, np.cross(w, b)], 1)


def mirror(v, k):
    return np.asarray(v, float) * (k, 1, 1)


def made(rig, side):
    """How its hand lay when it was made: along its fingers, and its back."""
    i = rig.at[f"Arm{side}_Hand"]
    tips = rig.tips[f"Arm{side}"][:3].mean(0) - rig.head[i]
    kn = np.cross(rig.head[rig.at[f"Arm{side}_F2a"]] - rig.head[rig.at[f"Arm{side}_F0a"]], tips)
    return tips, kn if kn[2] > 0 else -kn


# A hand: where its wrist is, where its fingers point, where its back faces, how far it is shut. All for its left; the right is the mirror of it.
HAND = {
    "raised": ((0.455, -0.170, 1.395), (0.32, -0.42, 0.85), (0.30, 0.85, 0.25), 0.18),
    "offer": ((0.255, -0.180, 1.115), (-0.10, -0.97, 0.10), (0.35, 0.05, -0.93), 0.35),
    "steeple": ((0.105, -0.250, 1.300), (-0.38, -0.30, 0.87), (0.86, -0.25, 0.42), 0.15),
    "temple": ((0.215, -0.165, 1.745), (-0.30, -0.10, 0.95), (0.92, 0.10, 0.35), 0.30),
    "cast": ((0.330, -0.520, 1.520), (0.10, -0.55, 0.83), (-0.05, 0.83, 0.55), -0.35),
    "wide": ((0.560, -0.120, 1.560), (0.62, -0.30, 0.72), (0.05, 0.92, 0.35), -0.30),
    "reach": ((0.215, -0.590, 1.440), (-0.12, -0.99, 0.05), (0.35, 0.05, 0.93), -0.20),
    "seize": ((0.205, -0.560, 1.420), (-0.35, -0.80, -0.45), (0.55, -0.35, 0.75), 0.55),
    "pull": ((0.235, -0.330, 1.390), (-0.45, -0.75, -0.45), (0.65, -0.20, 0.72), 0.60),
    "guard": ((0.180, -0.330, 1.560), (-0.35, -0.25, 0.90), (0.40, -0.90, 0.05), -0.10),
    "low": ((0.360, -0.090, 1.010), (0.22, -0.45, -0.86), (0.80, -0.30, 0.45), 0.25),
    "back": ((0.420, 0.140, 1.330), (0.35, -0.10, 0.92), (0.40, 0.85, -0.10), 0.05),
    "claw": ((0.300, -0.520, 1.470), (-0.10, -0.90, 0.40), (0.55, 0.20, 0.80), 0.20),
    "torn": ((-0.080, -0.420, 1.080), (-0.55, -0.70, -0.45), (0.70, -0.60, 0.30), 0.40),
}


def hand(a, side, *keys, t=0.0, much=1.0, flow=0.0):
    """Between holds it knows, (time, name). `flow`: its fingers ripple and the wrist rolls, as if it felt its way through what you think."""
    rig, k = a.rig, 1 if side == "L" else -1
    was = frame(*made(rig, side))
    pts = [HAND[n] for _, n in keys]
    at = [q for q, _ in keys]
    ip = lambda c: np.asarray(key(t, *zip(at, [np.asarray(p[c], float) for p in pts])) if len(keys) > 1 else pts[0][c], float)
    w = TAU * t / 4 + (0 if k > 0 else 2.0)
    spot = mirror(ip(0), k) + flow * np.array((0.016 * math.sin(w), 0.014 * math.sin(2 * w + 1), 0.022 * math.sin(w + 0.8)))
    lie = frame(mirror(ip(1), k), mirror(ip(2), k)) @ was.T
    lie = rot("Z", flow * 9 * math.sin(w + 0.4)) @ rot("X", flow * 7 * math.sin(2 * w)) @ lie
    a.own[f"Arm{side}"] = (much, with_body(a, spot), a.extra[0] @ lie, float(ip(3)) + flow * 0.22 * math.sin(2 * w + 1.5))
    for q in range(3):                                    # one finger after another
        for j in "ab":
            n = f"Arm{side}_F{q}{j}"
            if n in rig.at:
                a.turn(n, "X", flow * 8 * math.sin(2 * w - 0.9 * q))


def spine(a, ahead=0.0, turn=0.0, lean=0.0):
    for b, k in (("Belly", 0.5), ("Chest", 0.5)):
        a.turn(b, "X", ahead * k), a.turn(b, "Z", turn * k), a.turn(b, "Y", lean * k)


def head(a, up=0.0, turn=0.0, lean=0.0):
    for b, k in (("Neck", 0.45), ("Head", 0.55)):
        a.turn(b, "X", -up * k), a.turn(b, "Z", turn * k), a.turn(b, "Y", lean * k)


def eyes(a, left=0.0, up=0.0):
    for s in "LR":
        a.turn(f"Eye{s}", "Z", left), a.turn(f"Eye{s}", "X", -up)


def breath(a, b, much=1.0):
    a.T[a.rig.at["Chest"]] += np.array((0, -0.004, 0.007)) * b * much
    for s, _ in SIDES:
        a.T[a.rig.at[f"Collar{s}"]] += np.array((0, 0, 0.005)) * b * much


def chains(rig):
    return [[f"Feeler{n}_{k}" for k in range(1, 8)] for n in range(1, 7) if f"Feeler{n}_1" in rig.at]


def feel(a, t, ahead=0.0, curl=0.0, spread=0.0, much=1.0, quick=0.25, shake=0.0):
    """Its feelers. ahead: lifted forwards from the root, degrees; curl: each joint further the same way; spread: out to the sides; `quick`: waves a second
    (in Idle a whole number of them must fit)."""
    all_, fan = chains(a.rig), a.rig.rules.get("fan", 0)     # how far apart they stand as it is made
    for n, c in enumerate(all_):
        q = (n + 0.5) / len(all_) * 2 - 1
        p, w = n * 2.1, TAU * quick * t
        a.turn(c[0], "X", -ahead * (1 - 0.15 * abs(q))), a.turn(c[0], "Y", (fan - spread) * q)
        for k, b in enumerate(c):
            grow = 0.45 + 0.16 * k
            a.turn(b, "X", -curl / 7 + much * 7.5 * grow * math.sin(w * (1 + n % 2) - 0.75 * k + p) + shake * 5 * math.sin(TAU * 9 * t + k * 1.7 + p))
            a.turn(b, "Y", -spread * q * 0.06 + much * 6.5 * grow * math.sin(w - 0.6 * k + p * 1.7) + shake * 4 * math.sin(TAU * 8 * t + k * 2.1 + p))


def hug(a, spot, r, tight, wave):
    """Its feelers round somebody's head: `spot` in the body's space, `r` how thick it is; tight 0 only near it, 1 all the way round."""
    rig = a.rig
    G, J = rig.world(a.R, a.T, a.extra[0], a.extra[1] + rig.head[0] - a.extra[0] @ rig.head[0])
    all_ = chains(rig)
    base = G[rig.at["Head"]]
    for n, c in enumerate(all_):
        q = (n + 0.5) / len(all_) * 2 - 1
        root = J[rig.at[c[0]]]
        rise = 0.030 - 0.085 * abs(q) if len(all_) < 5 else 0.05 - 0.13 * abs(q)
        rad = r + 0.022 + 0.05 * (1 - tight)
        pts = [root, root * 0.55 + (spot + (0.7 * q * rad, rad * 0.95, rise)) * 0.45 + (0.02 * q, 0, 0.01)]
        side = 1 if q > 0 else -1
        for ang in np.linspace(38, 38 + 165, 7):
            g = math.radians(ang)
            pts.append(spot + (side * math.sin(g) * rad, math.cos(g) * rad, rise + 0.012 * math.sin(wave + 3 * g + n) - 0.03 * (ang / 200) * side * (n % 2 * 2 - 1)))
        was = [a.R[rig.at[b]].copy() for b in c]
        follow(a, c, smooth(np.array(pts)), base)
        for b, w in zip(c, was):
            a.R[rig.at[b]] = blend(w, a.R[rig.at[b]], tight if tight < 1 else 1.0)


def billow(a, out=0.0, back=0.0, t=0.0, wave=0.0):
    """Its skirts: thrown out all round, and blown back, degrees at the hem."""
    k = 0
    while f"Cloth{k:02}_1" in a.rig.at:
        g = TAU * k / 14
        way = np.array((math.sin(g), -math.cos(g), 0))
        for j in range(1, 6):
            v = (out * way + np.array((0, back, 0))) * (0.16, 0.24, 0.30, 0.30, -0.30)[j - 1]
            v = v + way * wave * math.sin(TAU * t - 0.9 * j + 3 * g)
            if np.linalg.norm(v) > 1e-6:
                i = a.rig.at[f"Cloth{k:02}_{j}"]
                a.R[i] = rot(np.cross((0, 0, -1.0), v), np.linalg.norm(v)) @ a.R[i]
        k += 1


def settle(a, much):
    """Its robe when it goes down: every fold falls until it lies on the ground and then along it."""
    rig = a.rig
    turn, shift = a.extra
    o = rig.head[0] + shift - turn @ rig.head[0]
    k = 0
    while f"Cloth{k:02}_1" in rig.at and much > 0:
        c = [f"Cloth{k:02}_{j}" for j in range(1, 6)]
        g = TAU * k / 14
        way = turn @ np.array((math.sin(g), -math.cos(g), 0))
        flat = 0.75 * way + turn @ np.array((0, 0, -1.0))
        flat = flat + turn @ np.array((1.0 if math.sin(g) >= -1e-6 else -1.0, 0, 0)) * max(0.0, math.cos(g)) * 1.6 * abs(turn[1, 2])     # what is under it goes out to the sides
        flat[2] = 0
        flat /= max(np.linalg.norm(flat), 1e-6)
        p = o + turn @ rig.head[rig.at[c[0]]]
        floor = 0.085 + 0.08 * max(0.0, way[2])
        pts = [p]
        for b in c:
            i = rig.at[b]
            long = np.linalg.norm(rig.tail[i] - rig.head[i])
            drop = min(max(p[2] - floor, -0.3 * long), 0.95 * long)
            p = p + flat * math.sqrt(long ** 2 - drop ** 2) - (0, 0, drop)
            pts.append(p)
        was = [a.R[rig.at[b]].copy() for b in c]
        follow(a, c, np.array(pts), turn)
        for b, w in zip(c, was):
            a.R[rig.at[b]] = blend(w, a.R[rig.at[b]], min(1.0, much))
        k += 1


def bump(t, a, b, c, d):
    return key(t, (a, 0), (b, 1), (c, 1), (d, 0)) if a < t < d else 0.0


# ---------------------------------------------------------------- what it does
def idle(rig, t):
    """It stands and listens to you think: a hand held up as if to turn a page nobody else sees, the head tilting after something, 8.0 round."""
    a = Act(rig)
    b = math.sin(TAU * t / 4)
    u = t % 8.0
    a.body(left=0.012 * math.sin(TAU * t / 8), up=0.004 * b - 0.004, roll=0.8 * math.sin(TAU * t / 8), yaw=1.5 * math.sin(TAU * t / 8 + 1))
    spine(a, 1.0 + 1.0 * b, key(u, (0, 0), (2.6, 5), (4.5, -6), (8.0, 0)))
    head(a, up=key(u, (0, 0), (2.0, -4), (3.4, 3), (5.4, -5), (8.0, 0)), turn=key(u, (0, 0), (1.2, 2), (2.3, 15), (4.0, 13), (4.9, -14), (6.7, -11), (8.0, 0)), lean=key(u, (0, 0), (2.5, -7), (4.0, -5), (5.2, 8), (6.8, 6), (8.0, 0)))
    eyes(a, jerk(u, 1.0, 2, 5) * 12, jerk(u, 1.7, 4, 9) * 6)
    breath(a, b)
    calm = bump(u, 4.6, 5.5, 6.9, 7.8)
    L = [(0, "raised"), (3.0, "raised"), (4.2, "steeple"), (6.6, "steeple"), (8.0, "raised")]
    R = [(0, "offer"), (3.1, "offer"), (4.3, "steeple"), (6.5, "steeple"), (8.0, "offer")]
    hand(a, "L", *L, t=u, flow=1 - 0.7 * calm), hand(a, "R", *R, t=u, flow=1 - 0.7 * calm)
    feel(a, t, ahead=4 + 6 * calm, curl=10 + 24 * calm, spread=4 * b, much=1.0, quick=0.25)
    return a


def go(rig, u, fast):
    a = Act(rig)
    p, slow = TAU * u, 1 - fast
    a.body(left=0.010 * math.sin(p), up=-0.045 + 0.004 * math.cos(2 * p) - 0.065 * fast, pitch=-2.0 - 9 * fast, roll=0.8 * math.sin(p), yaw=-2.0 * math.cos(p))
    spine(a, 2 + 7 * fast, 3.0 * math.cos(p) * (1 + fast))
    head(a, up=3 + 15 * fast, turn=-1.5 * math.cos(p), lean=1.0 * math.sin(p))
    eyes(a, 2 * math.sin(p))
    for s, k in SIDES:
        hand(a, s, (0, "raised" if k > 0 else "offer"), much=slow, t=0, flow=0) if slow > 0 else None
    if fast > 0:
        for s, _ in SIDES:                                # its hands go ahead of it
            hand(a, s, (0, "reach"), t=0)
    for s, k in SIDES:
        m, spot, lie, grip = a.own[f"Arm{s}"]
        a.own[f"Arm{s}"] = (m, spot + (0.006 * math.sin(p), 0.022 * k * math.cos(p - 0.4), 0.010 * math.cos(2 * p - 0.6 * k)), rot("X", 4 * k * math.sin(p)) @ lie, grip + 0.12 * math.sin(p - k))
    feel(a, u, ahead=2 + 26 * fast, curl=8 + 10 * fast, spread=6 * fast, much=0.8 + 0.4 * fast, quick=1.0)
    billow(a, out=5 * fast, back=9 * slow + 16 * fast)
    return a


def over(a, kind, u, t):
    """Its body goes and stands as a recorded person's does (recorded.py). What no person has is laid over that: feelers, a hem that billows, hands
    held up before it that only half swing with its steps, and a head that tilts after what you think."""
    p = TAU * u
    if kind == "Idle":
        b, calm = math.sin(TAU * t / 4), bump(t, 4.6, 5.5, 6.9, 7.8)
        head(a, up=key(t, (0, 0), (2.0, -4), (3.4, 3), (5.4, -5), (8.0, 0)), turn=key(t, (0, 0), (1.2, 2), (2.3, 15), (4.0, 13), (4.9, -14), (6.7, -11), (8.0, 0)), lean=key(t, (0, 0), (2.5, -7), (4.0, -5), (5.2, 8), (6.8, 6), (8.0, 0)))
        eyes(a, jerk(t, 1.0, 2, 5) * 12, jerk(t, 1.7, 4, 9) * 6), breath(a, b)
        hand(a, "L", (0, "raised"), (3.0, "raised"), (4.2, "steeple"), (6.6, "steeple"), (8.0, "raised"), t=t, flow=1 - 0.7 * calm)
        hand(a, "R", (0, "offer"), (3.1, "offer"), (4.3, "steeple"), (6.5, "steeple"), (8.0, "offer"), t=t, flow=1 - 0.7 * calm)
        feel(a, t, ahead=4 + 6 * calm, curl=10 + 24 * calm, spread=4 * b, much=1.0, quick=0.25)
        return a
    fast = float(kind == "Run")
    head(a, up=3 + 9 * fast), eyes(a, 2 * math.sin(p))
    much = a.rig.rules.get("holds", 0.7)                                   # how much its hands stay where it holds them, against how a person's swing
    for s, k in SIDES:
        hand(a, s, (0, "reach" if fast else "raised" if k > 0 else "offer"), much=much, t=0, flow=0)
        m, spot, lie, grip = a.own[f"Arm{s}"]
        a.own[f"Arm{s}"] = (m, spot + (0.010 * math.sin(p), 0.035 * k * math.cos(p - 0.4), 0.014 * math.cos(2 * p - 0.6 * k)), rot("X", 5 * k * math.sin(p)) @ lie, grip + 0.15 * math.sin(p - k))
    feel(a, u, ahead=2 + 26 * fast, curl=8 + 10 * fast, spread=6 * fast, much=0.9 + 0.4 * fast, quick=1.0)
    billow(a, out=5 * fast, back=9 + 7 * fast)
    return a


def rake(rig, t):
    """A long hand comes over and down across you. Lands at 0.34 s, 1.1 long."""
    a = Act(rig)
    way = key(t, (0, 0), (0.18, -1), (0.36, 1.0), (0.55, 0.85), (1.1, 0))
    a.body(ahead=key(t, (0, 0), (0.18, -0.06), (0.36, 0.16), (0.6, 0.13), (1.1, 0)), yaw=11 * way, up=-0.03 * max(0.0, way), pitch=-4 * max(0.0, way))
    spine(a, key(t, (0, 0), (0.18, -5), (0.37, 13), (0.6, 10), (1.1, 0)), 20 * way)
    head(a, up=6 * max(0.0, way), turn=-24 * way, lean=6 * way)
    hand(a, "R", (0, "offer"), (0.18, "back"), (0.29, "claw"), (0.38, "torn"), (0.58, "torn"), (1.1, "offer"), t=t)
    hand(a, "L", (0, "raised"), (0.2, "guard"), (0.5, "back"), (1.1, "raised"), t=t)
    feel(a, t, ahead=key(t, (0, 0), (0.2, 26), (0.36, 48), (0.6, 30), (1.1, 0)), curl=key(t, (0, 10), (0.2, 50), (0.36, 0), (0.6, 24), (1.1, 10)), spread=24 * bump(t, 0.05, 0.25, 0.5, 1.0), much=key(t, (0, 1), (0.3, 0.6), (1.1, 1)), quick=1 / 1.1)
    billow(a, out=6 * max(0.0, way), back=9 * max(0.0, way))
    eyes(a, -8 * way)
    return a


def blast(rig, t):
    """It takes its head between its hands, draws everything in, and lets go of a thought that isn't yours. Lands at 0.62 s, 1.7 long."""
    a = Act(rig)
    draw, out = bump(t, 0.0, 0.34, 0.50, 0.62), key(t, (0, 0), (0.50, 0), (0.62, 1), (1.05, 0.85), (1.7, 0))
    shake = math.sin(TAU * 11 * t) * key(t, (0, 0), (0.30, 0.25), (0.55, 0.5), (0.65, 1), (1.05, 0.7), (1.35, 0), (1.7, 0))
    a.body(ahead=-0.05 * draw + 0.13 * out, up=-0.05 * draw - 0.02 * out, pitch=2 * draw - 4 * out, roll=0.5 * shake)
    spine(a, -7 * draw + 11 * out)
    head(a, up=-16 * draw + 13 * out + 0.8 * shake, turn=1.2 * shake)
    for s, _ in SIDES:
        hand(a, s, (0, "raised" if s == "L" else "offer"), (0.32, "temple"), (0.50, "temple"), (0.63, "cast"), (1.05, "cast"), (1.7, "raised" if s == "L" else "offer"), t=t)
    feel(a, t, ahead=-6 * draw + 66 * out, curl=120 * draw * 0.7 + 34 * out, spread=56 * out, much=1 - 0.7 * max(draw, out), quick=1 / 1.7, shake=abs(shake) * 0.8 if out > 0.1 else 0.25 * draw)
    billow(a, out=-3 * draw + 13 * out, back=16 * out)
    breath(a, 2 * draw - out)
    eyes(a, 0, 3 * out)
    return a


def lash(rig, t):
    """It leans over you and all its feelers strike at once. Lands at 0.36 s, 1.0 long."""
    a = Act(rig)
    back, hit_ = bump(t, 0, 0.18, 0.24, 0.34), key(t, (0, 0), (0.24, 0), (0.36, 1), (0.50, 0.9), (1.0, 0))
    a.body(ahead=-0.08 * back + 0.20 * hit_, up=-0.015 * back - 0.05 * hit_, pitch=3 * back - 7 * hit_)
    spine(a, -8 * back + 17 * hit_)
    head(a, up=13 * back + 9 * hit_)
    hand(a, "L", (0, "raised"), (0.2, "wide"), (0.42, "back"), (1.0, "raised"), t=t), hand(a, "R", (0, "offer"), (0.2, "wide"), (0.42, "back"), (1.0, "offer"), t=t)
    feel(a, t, ahead=26 * back + 74 * hit_, curl=105 * back - 26 * hit_ + 10 * (1 - max(back, hit_)), spread=34 * back + 6 * hit_, much=1 - 0.8 * max(back, hit_), quick=1.0)
    billow(a, back=15 * hit_)
    return a


HOLD_AT = {"Mindleech": (0.0, -0.43, 1.665), "MindElder": (0.0, -0.47, 1.665), "MindHusk": (0.0, -0.36, 1.68)}
SKULL = 0.092


def grab(rig, t):
    """Both hands take you by the shoulders (0.36 s) and draw you in; the feelers feel their way round your head, one after the other, and tighten. It drinks
    until 2.75, lets what is left of you drop, and stands a while tasting it. 3.8 long."""
    a = Act(rig)
    go_, near = key(t, (0, 0), (0.12, -0.3), (0.36, 1), (0.95, 0.35), (2.75, 0.35), (3.1, 0.1), (3.8, 0)), key(t, (0, 0), (0.36, 0), (0.95, 1), (2.70, 1), (2.95, 0), (3.8, 0))
    gulp = bump(t, 1.15, 1.4, 2.4, 2.7) * math.sin(TAU * 1.6 * (t - 1.15))
    a.body(ahead=0.17 * go_, up=-0.035 * near + 0.004 * gulp, pitch=-3 * go_)
    spine(a, 9 * go_ + 6 * near + 1.2 * gulp - 6 * bump(t, 2.7, 3.0, 3.2, 3.7))
    head(a, up=6 * go_ - 6 * near + 2.2 * gulp + 16 * bump(t, 2.72, 3.05, 3.25, 3.75), lean=5 * near * math.sin(TAU * 0.4 * t), turn=3 * near * math.sin(TAU * 0.55 * t))
    for s, _ in SIDES:
        rest = "raised" if s == "L" else "offer"
        hand(a, s, (0, rest), (0.16, "wide"), (0.34, "reach"), (0.44, "seize"), (0.95, "pull"), (2.68, "pull"), (2.88, "wide"), (3.2, "wide"), (3.8, rest), t=t)
    feel(a, t, ahead=key(t, (0, 0), (0.36, 40), (0.70, 62), (2.8, 40), (3.05, 12), (3.8, 0)), curl=key(t, (0, 10), (0.36, 40), (0.65, 20), (2.8, 30), (3.05, 80), (3.8, 10)), spread=key(t, (0, 0), (0.4, 30), (0.7, 42), (2.8, 20), (3.8, 0)), much=1.0 - 0.4 * near, quick=1.0)
    tight = key(t, (0, 0), (0.66, 0), (1.12, 1), (2.62, 1), (2.86, 0), (3.8, 0))
    if tight > 0.001:
        hug(a, np.array(HOLD_AT[rig.who]), SKULL - 0.004 * gulp, tight, TAU * 1.6 * t)
    breath(a, 1.5 * gulp)
    eyes(a, 0, -8 * near)
    return a


def hit(rig, t):
    a = Act(rig)
    k = key(t, (0, 0), (0.07, 1), (0.20, -0.30), (0.34, 0.12), (0.5, 0))
    a.body(ahead=-0.06 * k, pitch=2.5 * k, roll=2 * k, yaw=5 * k)
    spine(a, -9 * k, 9 * k), head(a, up=9 * k, turn=15 * k, lean=-10 * k)
    hand(a, "L", (0, "raised"), (0.08, "guard"), (0.22, "guard"), (0.5, "raised"), t=t), hand(a, "R", (0, "offer"), (0.10, "guard"), (0.20, "guard"), (0.5, "offer"), t=t)
    feel(a, t, ahead=22 * abs(k), curl=10 + 65 * max(0.0, k), spread=26 * abs(k), much=1.0, quick=2.0, shake=0.5 * abs(k))
    return a


def roar(rig, t):
    """It says nothing aloud. It opens its arms, its feelers stand out like the rays of a sun, and everybody hears it. 2.6 long."""
    a = Act(rig)
    fill, out = bump(t, 0.0, 0.5, 0.65, 0.95), bump(t, 0.60, 1.0, 1.9, 2.5)
    q = math.sin(TAU * 9 * t) * out
    a.body(ahead=-0.03 * fill + 0.05 * out, up=-0.05 * fill - 0.010 * out, pitch=1.5 * out)
    spine(a, 9 * fill - 9 * out), head(a, up=-15 * fill + 9 * out + 0.8 * q, turn=6 * out * math.sin(TAU * 0.8 * t))
    for s in "LR":
        rest = "raised" if s == "L" else "offer"
        hand(a, s, (0, rest), (0.5, "steeple"), (0.66, "steeple"), (1.0, "wide"), (1.9, "wide"), (2.6, rest), t=t)
    feel(a, t, ahead=8 * fill + 72 * out, curl=70 * fill + 28 * out + 10 * (1 - max(fill, out)), spread=72 * out, much=1.0, quick=2 / 2.6, shake=0.55 * out)
    billow(a, out=16 * out, back=5 * out, t=t * 1.5, wave=2.5 * out)
    breath(a, 2 * fill - out), eyes(a, 0, 5 * out)
    return a


def die(rig, t):
    """What held it upright was never its legs. The head goes back, everything under it folds, straight down into its own robe, and then it tips over forwards.
    The feelers are the last to know. 3.4 long."""
    a = Act(rig)
    fold = key(t, (0, 0), (0.22, 0.02), (0.80, 0.97), (0.92, 1), (3.4, 1))
    fall = key(t, (0, 0), (0.86, 0), (1.10, 0.10), (1.58, 1), (1.68, 0.965), (1.80, 1), (3.4, 1))
    a.body(up=-0.585 * fold - 0.215 * fall, ahead=0.02 * fold + 0.34 * fall, pitch=6 * bump(t, 0, 0.15, 0.35, 0.8) - 6 * fold - 68 * fall, roll=5 * fall, yaw=-6 * fall)
    spine(a, 10 * fold * (1 - fall) - 8 * fall, 6 * fall)
    head(a, up=key(t, (0, 0), (0.18, 26), (0.55, 16), (0.95, -22), (1.2, -14), (1.6, 24), (3.4, 22)), turn=key(t, (0, 0), (0.5, 12), (1.1, -8), (1.6, 34), (3.4, 36)), lean=12 * fold * (1 - fall))
    for i, (s, k) in enumerate(SIDES):
        h = rig.head[rig.at[f"Leg{s}_Hand"]]
        back = np.array((k * (0.15 + 0.05 * fall), 0.44 + 0.06 * fall, 0.105))
        q = key(t, (0, 0), (0.20 + 0.06 * i, 0), (0.76 + 0.06 * i, 1), (3.4, 1))
        a.own[f"Leg{s}"] = (q, h * (1 - q) + back * q, rot("X", 74 * q), 0.0)
        hand(a, s, (0, "raised" if k > 0 else "offer"), (0.25, "wide"), (0.75, "low"), (3.4, "low"), t=t)
        m, spot, lie, grip = a.own[f"Arm{s}"]
        down = key(t, (0, 0), (0.95 + 0.06 * i, 0), (1.55 + 0.05 * i, 1), (3.4, 1))
        out = np.array((k * (0.44 + 0.10 * i), -0.60 - 0.34 * i, 0.055))
        flat = frame((k * 0.25, -0.95, -0.05), (0, -0.05, 1.0)) @ frame(*made(rig, s)).T
        a.own[f"Arm{s}"] = (1.0, spot * (1 - down) + out * down + (0, 0, 0.12 * math.sin(math.pi * down)), blend(lie, flat, down), grip * (1 - down) + 0.35 * down)
    late = key(t, (0, 1), (1.6, 1.0), (2.4, 0.4), (3.1, 0), (3.4, 0))
    feel(a, t, ahead=key(t, (0, 0), (0.2, 34), (0.8, 10), (1.6, 52), (3.4, 46)), curl=key(t, (0, 10), (0.2, 60), (0.9, 5), (1.6, 40), (2.6, 14), (3.4, 14)), spread=key(t, (0, 0), (0.2, 40), (0.9, 0), (1.6, 60), (3.4, 60)), much=late * 1.2, quick=0.9)
    billow(a, out=22 * bump(t, 0.15, 0.55, 0.75, 1.1))
    settle(a, key(t, (0, 0), (0.10, 0), (0.42, 1), (3.4, 1)))
    eyes(a, 0, key(t, (0, 0), (0.3, 16), (1.2, 22), (3.4, 20)))
    a.lies = t > 1.45
    return a


ACTS = {"Idle": (idle, 8.0), "Attack": (rake, 1.1, 0.34), "AttackL": (blast, 1.7, 0.62), "AttackBite": (lash, 1.0, 0.36), "AttackGrab": (grab, 3.8), "Hit": (hit, 0.5), "Roar": (roar, 2.6), "Death": (die, 3.4)}
CLIPS = {k: ACTS for k in LEECHES}
GO = {k: go for k in LEECHES}
OVER = {k: over for k in LEECHES}
