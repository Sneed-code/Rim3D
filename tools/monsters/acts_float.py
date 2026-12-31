"""What a creature that hangs in the air does with its body (the Onlooker, docs/design/onlooker.md): one body, a jaw, a tongue, and stalks
that each have an eye and a mind of their own. As in acts.py each act is a function of time alone and gives an Act; the ones that go
round and round (Idle, Walk, Run) only use times that go into the round a whole number of times. Lengths in metres, angles in degrees."""
import math

import numpy as np

from rig import Act, between, blend, rot

TAU = 2 * math.pi
LIFT, LIFT_SMALL = 0.018, (0.70, 0.60, 0.33)            # metres; shares of the eye's size: the lid ahead and up, the ball back
key = jerk = None                                         # acts.py's own, given by it
AHEAD = np.array((0.0, -1.0, 0.0))


def stalks(rig):
    if not hasattr(rig, "stalks"):
        rig.stalks = sorted({n.split("_")[0] for n in rig.names if n.startswith("Stalk")})
        rig.eye_look = {str(n): v.astype(float) for n, v in zip(rig.d["eyes"], rig.d["eye_look"])}
        rig.eye_at = {str(n): v.astype(float) for n, v in zip(rig.d["eyes"], rig.d["eye_at"])}
        rig.eye_size = {str(n): float(v) for n, v in zip(rig.d["eyes"], rig.d["eye_size"])}
    return rig.stalks


def about(a, bone, pivot, axis, deg):
    """Turns a bone about a place that isn't its own joint."""
    i, R = a.rig.at[bone], rot(axis, deg)
    off = a.rig.head[i] - pivot
    a.T[i] = a.T[i] + R @ off - off
    a.R[i] = R @ a.R[i]


def pulse(t, *at, wide=0.15):
    """1 at each of these moments, 0 a little before and after: a blink."""
    x = min(abs(t - q) for q in at) / wide if at else 9.0
    return (1 - x * x) ** 2 if x < 1 else 0.0


def lids(a, shut=0.0, squint=0.0, wide=0.0, up=0.0):
    """The great eye's: shut 0 to 1, a scowl, torn open, and how far they go along with where it looks (degrees up)."""
    e = a.rig.eye_at["Eye"]
    about(a, "LidU", e, "X", 33 * shut + 10 * squint - 9 * wide - 0.45 * up * (1 - shut))
    about(a, "LidD", e, "X", -(24 * shut + 11 * squint - 6 * wide) - 0.25 * up * (1 - shut))
    for n, deg in (("LidU", 33 * shut + 10 * squint), ("LidD", 24 * shut + 11 * squint)):          # half-held skin draws in when it turns: it lifts as it slides over the ball
        a.T[a.rig.at[n]] += np.array((0, -1, 0)) * LIFT * deg / 33
    a.T[a.rig.at["Brow"]] += np.array((0, -0.030, -0.012)) * (shut * 0.7 + squint) + np.array((0, 0, 0.030)) * wide


def breath(a, t, beat, much=1.0):
    """Its whole body breathes: the gills open behind the cheeks, one after the other, and the jaw hangs a little lower."""
    for s, n in ((1, "L"), (-1, "R")):
        b = 0.5 + 0.5 * math.sin(TAU * t / beat - (0.5 if s < 0 else 0))
        a.T[a.rig.at[f"Gill{n}"]] += np.array((s * 0.034, 0.010, 0)) * b * much
    jaw(a, 1.2 * (0.5 + 0.5 * math.sin(TAU * t / beat - 0.7)) * much)


def jaw(a, deg):
    a.turn("Jaw", "X", deg)


def tongue(a, up=0.0, side=0.0, wave=0.0, t=0.0):
    for k in (1, 2, 3):
        a.turn(f"Tongue{k}", "X", -up * (0.6 + 0.4 * k) + wave * math.sin(t - 0.8 * k))
        a.turn(f"Tongue{k}", "Z", side * 0.5 * k)


def mouth(a, t, round_, much=1.0, hunts=0.0):
    """It is never still: the jaw works, sideways too, as if on something tough, the tongue feels along the teeth, the lips curl one side at a time, and the
    brow knots over it all. Every part has its own whole number of turns a round. `hunts`: wider, quicker and wetter."""
    w = TAU * t / round_
    q = max(1, round(round_ / 4))                          # turns a round, about four seconds each
    k = much * (1 + 0.6 * hunts)
    slow, quick = math.sin(w * q + 0.4), math.sin(w * (2 * q + 1) + 1.9)
    chew = max(0.0, math.sin(w * q * 4)) ** 2 * (0.5 + 0.5 * math.sin(w * q - 2.6))
    hangs = much * ((8.5 + 6.0 * slow + 3.0 * quick - 6.5 * chew) * (1 + 0.25 * hunts) + 4.0 * hunts)
    hangs = 1.5 * math.log1p(math.exp((hangs + 1.5) / 1.5)) - 1.5        # its teeth meet softly and no further
    jaw(a, hangs)
    room = min(1.0, max(0.1, (hangs - 1.5) / 7.0))          # the tongue only lifts where the teeth above leave it room
    a.turn("Jaw", "Z", k * (2.4 * math.sin(w * (q + 1) + 0.7) + 1.8 * math.sin(w * q * 4 + 1.5) * chew))
    a.turn("Jaw", "Y", k * 1.3 * math.sin(w * (2 * q - 1) + 2.0))
    lick = max(0.0, math.sin(w * q + 0.2)) ** 3
    for j in (1, 2, 3):                                    # a wave runs out along it, it rolls and bends as it goes
        p = 1.05 * j
        lift = 2.0 + 8.0 * lick * j / 2 + (4.0 + 2.2 * slow) * math.sin(w * (2 * q + 1) - p) + 2.0 * math.sin(w * (3 * q + 1) - 1.6 * p)
        a.turn(f"Tongue{j}", "X", -much * ((lift * room if lift > 0 else lift) - 4.5 * (1 - room)))
        a.turn(f"Tongue{j}", "Z", much * (0.3 + 0.7 * room) * (6.5 * math.sin(w * (q + 1) - 0.8 * p) + 3.0 * math.sin(w * (3 * q) - p)))
        a.turn(f"Tongue{j}", "Y", much * room * 5.0 * math.sin(w * (2 * q - 1) - p))
    at = a.rig.at
    curls = much * (0.57 - 0.07 * hunts)
    if "LipU" in at:
        up, sides = 0.5 + 0.5 * math.sin(w * (q + 1) + 2.4), [0.5 + 0.5 * math.sin(w * (2 * q - 1) + z) for z in (0.3, 3.9)]
        twitch = [max(0.0, math.sin(w * (5 * q + n) + z)) ** 6 for n, z in ((1, 0.0), (2, 2.2), (3, 4.0))]
        a.T[at["LipU"]] += np.array((0.006 * quick, -0.006, 0.020)) * (up * 0.8 + 0.5 * twitch[0]) * curls
        a.T[at["LipD"]] += np.array((0.007 * slow, -0.007, -0.017)) * (1 - 0.8 * up + 0.4 * twitch[1]) * curls
        for s_, n, c, z in ((1, "LipL", sides[0], twitch[1]), (-1, "LipR", sides[1], twitch[2])):
            a.T[at[n]] += np.array((s_ * 0.010, 0.004, 0.018)) * (c - 0.35 + 0.6 * z) * curls
    knot = math.sin(w * (q + 1) + 0.9) + 0.6 * math.sin(w * (3 * q + 1))
    a.T[at["Brow"]] += np.array((0.006 * quick, -0.007, 0.007 * knot + 0.007)) * k
    a.turn("Brow", "Y", 1.6 * much * math.sin(w * (2 * q - 1) + 0.5))


def sway(a, t, round_, much=1.0, back=0.0, reach=0.0):
    """Each stalk hangs in the air as weed hangs in water: at its own pace, the bend running out along it. `back`: they stream behind it; `reach`: they stretch forward."""
    rig = a.rig
    pace = max(1, round(round_ / 6))
    for k, n in enumerate(stalks(rig)):
        at = rig.eye_at[n + "_Eye"]
        n1, n2, n3 = pace * (1 + (k * 5) % 3), pace * (2 + (k * 7) % 4), pace * (4 + (k * 3) % 3) + k % 2             # whole turns a round
        amp = much * (0.8 + 0.35 * math.sin(k * 2.7))
        out = np.array((at[0], 0.15, at[2] - 1.13))
        axis = np.cross(AHEAD, out / np.linalg.norm(out))
        for j in range(1, 6):
            p = 0.75 * j + 1.7 * k
            a.turn(f"{n}_{j}", "Y", amp * (3.2 * math.sin(TAU * n1 * t / round_ - p) + 1.4 * math.sin(TAU * n2 * t / round_ - 1.3 * p)))
            a.turn(f"{n}_{j}", "X", amp * (2.6 * math.sin(TAU * n1 * t / round_ - p + 1.9) + 1.2 * math.sin(TAU * (n2 + 1) * t / round_ - p)))
            squirm = amp * (0.5 + 0.28 * j) * math.sin(TAU * n3 * t / round_ - 1.25 * j - 2.3 * k)      # and it writhes, more the further out
            a.turn(f"{n}_{j}", "Y" if k % 2 else "X", 2.4 * squirm)
            a.turn(f"{n}_{j}", out / np.linalg.norm(out), amp * 2.0 * math.sin(TAU * n1 * t / round_ - 0.6 * j + k))
            a.turn(f"{n}_{j}", axis, (back * (1.25 - 0.10 * j) - reach * 0.9) * (0.85 + 0.2 * math.sin(k * 1.9)))


def look(a, ways, sure=1.0, most=30.0):
    """Points the eyes: `ways` says for each eye where it looks, as (degrees to its left, degrees up) from straight ahead, or a place (3 numbers) in the
    body's own space. The stalk's end turns part of the way, the eye in it the rest, never further than `most`."""
    rig = a.rig
    stalks(rig)
    for name, to in ways.items():
        chain = [name.replace("_Eye", "_5"), name.replace("_Eye", "_Head")] if name != "Eye" else []
        for share, bone in [(0.40, b) for b in chain] + [(1.0, name)]:
            G, J = rig.world(a.R, a.T, np.eye(3), np.zeros(3))
            i, e = rig.at[bone], rig.at[name]
            if len(to) == 3:
                d = np.asarray(to, float) - J[e]
            else:
                y, p = math.radians(to[0]), math.radians(to[1])
                d = np.array((math.sin(y) * math.cos(p), -math.cos(y) * math.cos(p), math.sin(p)))
            d = d / np.linalg.norm(d)
            now = G[e] @ rig.eye_look[name]
            up_ = G[rig.parent[i]]
            Q = between(up_.T @ now, up_.T @ d)
            ang = math.degrees(math.acos(np.clip((np.trace(Q) - 1) / 2, -1, 1)))
            most_ = (most if name != "Eye" else 24.0) if bone == name else 38.0
            k = min(share * sure, most_ / max(ang, 1e-6))
            a.R[i] = blend(np.eye(3), Q, k) @ a.R[i]


def glances(rig, t, round_, seed=0, tight=1.0):
    """Every eye with a mind of its own: it holds still, then is somewhere else at once, each at its own beat."""
    out = {}
    for k, n in enumerate(stalks(rig)):
        beat = round_ / (5 + (k * 4 + seed) % 7)
        at = rig.eye_at[n + "_Eye"]
        home = (math.degrees(math.atan2(at[0], 2.4)), 16 * (at[2] - 1.2))
        r = round(round_ / beat)
        out[n + "_Eye"] = (home[0] + 34 * tight * jerk(t, beat, seed + 3 * k + 1, r), home[1] + 20 * tight * jerk(t, beat, seed + 3 * k + 2, r))
    return out


def blinks(a, t, round_, seed=0, hold=0.0):
    """The small eyes blink, never two together for long."""
    rig = a.rig
    for k, n in enumerate(stalks(rig)):
        s = max(hold, max(pulse(t, ((k * 0.377 + q * 0.5 + seed * 0.21) % 1.0) * (round_ - 0.4) + 0.2, wide=0.13) for q in (0, 1)))
        blink(a, n, s)


def blink(a, n, s):
    if s <= 0:
        return
    rig = a.rig
    lk = rig.eye_look[n + "_Eye"]
    side = np.cross(lk, (0, 0, 1.0))                      # turning about it takes the upper lid down over the eye
    about(a, n + "_Lid", rig.eye_at[n + "_Eye"], -side / np.linalg.norm(side), 91 * s)
    soon = s * (1.6 - 0.6 * s)
    over = np.cross(side, lk) / np.linalg.norm(side)      # up, as the eye has it: the crease above it would pinch the ball
    a.T[rig.at[n + "_Lid"]] += (lk * LIFT_SMALL[0] + over * LIFT_SMALL[1]) * rig.eye_size[n + "_Eye"] * soon
    a.T[rig.at[n + "_Eye"]] -= lk * LIFT_SMALL[2] * rig.eye_size[n + "_Eye"] * soon      # it sinks in to let the lid by, as a frog's does


def hang(a, t, round_, much=1.0):
    """Nothing holds it up, and it shows: it sinks and rises and turns a little on itself."""
    a.body(up=0.045 * math.sin(TAU * t * 3 / round_) * much, left=0.030 * math.sin(TAU * t / round_) * much, pitch=2.0 * math.sin(TAU * t * 2 / round_ + 0.6) * much,
           roll=2.6 * math.sin(TAU * t / round_ + 1.1) * much, yaw=2.2 * math.sin(TAU * t * 2 / round_) * much)


def idle(rig, t):
    a, T = Act(rig), 12.0
    hang(a, t, T)
    breath(a, t, 3.0)
    mouth(a, t, T)
    sway(a, t, T, 1.45)
    e = (15 * jerk(t, 1.5, 5, 8), 7 * jerk(t, 1.5, 9, 8) - 2)
    ways = glances(rig, t, T)
    look(a, {"Eye": e, **ways})
    s = max(pulse(t, 4.4, 9.2, wide=0.22), 0.8 * pulse(t, 9.55, wide=0.16))
    lids(a, s, 0.20 + 0.20 * jerk(t, 1.5, 2, 8), 0, e[1])
    blinks(a, t, T)
    return a


def go(rig, u, fast):
    """Drifting, it leans into its way and looks all round; after somebody it goes nose down, jaw open, and everything that looks, looks ahead."""
    a, T = Act(rig), 6.0 if fast < 0.5 else 4.0
    t = u * T
    hang(a, t, T, 1 - 0.35 * fast)
    a.body(pitch=-5 - 11 * fast, up=0.05 * fast * math.sin(TAU * t / T * 4))
    breath(a, t, T / 2 if fast < 0.5 else T / 4, 1 + 0.4 * fast)
    mouth(a, t, T, 1.0, fast)
    jaw(a, fast * (4 + 4 * math.sin(TAU * 3 * t / T)))
    sway(a, t, T, 1.35 + 0.25 * fast, back=4.0 + 9.0 * fast)
    ways = glances(rig, t, T, 3, 1 - 0.65 * fast)
    if fast > 0.5:
        ways = {n: (w[0] * 0.5, w[1] * 0.5) for n, w in ways.items()}
    beat = T / 4
    e = ((13 - 8 * fast) * jerk(t, beat, 15, 4), 4 * jerk(t, beat, 4, 4) + 5 * fast)
    look(a, {"Eye": e, **ways})
    lids(a, pulse(t, T * 0.62, wide=0.2) * (1 - fast), 0.2 + 0.45 * fast, 0, e[1])
    blinks(a, t, T, 2)
    return a


def aimed(rig, t, at, sure, seed=0):
    """All its eyes on one place, as sure as that; what is left goes on looking about."""
    ways = glances(rig, t, 12.0, seed)
    out = {}
    for n, w in ways.items():
        d = np.asarray(at, float) - rig.eye_at[n]
        y, p = math.degrees(math.atan2(d[0], -d[1])), math.degrees(math.atan2(d[2], math.hypot(d[0], d[1])))
        out[n] = (w[0] * (1 - sure) + y * sure, w[1] * (1 - sure) + p * sure)
    return out


def alive(a, t, still=0.0, open_=0.0, hunts=0.0):
    """What goes on under any act that isn't a round: it starts and ends as Idle's first moment has it. `open_`: how far the act itself has the mouth."""
    rig = a.rig
    hang(a, t, 12.0, 1 - still)
    breath(a, t, 3.0)
    mouth(a, t, 12.0, 1 - 0.8 * max(open_, 0.0), hunts)
    sway(a, t, 12.0, 1.45)


def bite(rig, t, lean=1.0):
    """It draws back with its jaw hanging, then is there."""
    a = Act(rig)
    k = key(t, (0, 0), (0.17, -1), (0.30, 1), (0.42, 0.85), (0.95, 0))
    open_ = key(t, (0, 0), (0.18, 1), (0.255, 1.08), (0.315, -0.16), (0.40, 0.06), (0.95, 0))
    alive(a, t, 0, key(t, (0, 0), (0.12, 1.25), (0.42, 1.25), (0.8, 0)))
    a.body(ahead=0.42 * max(k, 0) * lean + 0.16 * min(k, 0), up=0.07 * min(k, 0) * -1 - 0.05 * max(k, 0), pitch=11 * -min(k, 0) - 15 * max(k, 0), roll=7 * lean * max(k, 0))
    jaw(a, 38 * max(open_, -0.2))
    tongue(a, 9 * max(open_, 0), 0, 3, TAU * t * 2)
    sway(a, 0, 12, 0, back=14 * max(k, 0), reach=6 * -min(k, 0))
    look(a, {"Eye": (0, -9 * abs(k)), **aimed(rig, t, (0, -1.6, 1.0), min(1, abs(k) * 1.4))})
    s = pulse(t, 0.31, wide=0.16)
    lids(a, 0.9 * s, 0.18 + 0.5 * abs(k), 0, -9 * abs(k))
    blinks(a, 0.02, 12, 0, 0.75 * s)
    return a


def ram(rig, t):
    """Its horns are not for show: it dips its crown and comes on, and swings them up through whoever is there."""
    a = Act(rig)
    alive(a, t)
    k = key(t, (0, 0), (0.18, -1), (0.32, 1), (0.46, 0.7), (1.0, 0))
    swing = key(t, (0, 0), (0.20, 1), (0.34, -0.55), (0.52, -0.2), (1.0, 0))
    a.body(ahead=0.46 * max(k, 0) + 0.18 * min(k, 0), up=-0.10 * max(swing, 0) + 0.10 * max(-swing, 0), pitch=-30 * swing, yaw=12 * k * (1 if k < 0 else -0.6), roll=-9 * swing)
    jaw(a, 11 * abs(k))
    tongue(a, -2 * abs(k))
    sway(a, 0, 12, 0, back=15 * key(t, (0, 0), (0.18, 1), (0.6, 1), (1.0, 0)))
    look(a, {"Eye": (0, 20 * swing), **aimed(rig, t, (0, -1.8, 1.0), min(1, abs(k) * 1.3))})
    lids(a, 0.85 * pulse(t, 0.31, wide=0.15), 0.18 + 0.5 * abs(k), 0, 12 * swing)
    return a


def gaze(rig, t):
    """It looks at somebody with everything it has: hangs still, tips back, the stalks rear and lean over it, and stay there while they burn."""
    a = Act(rig)
    up = key(t, (0, 0), (0.45, 1), (1.75, 1), (2.2, 0))
    alive(a, t, 0.7 * up, 0.25 * up)
    kick = pulse(t, 0.76, wide=0.10) + 0.6 * pulse(t, 1.16, wide=0.10)
    a.body(ahead=-0.10 * up - 0.05 * kick, up=0.10 * up, pitch=7 * up + 3 * kick)
    jaw(a, 9 * up + 4 * kick)
    tongue(a, -1 * up, 0, 2, TAU * t)
    sway(a, 0, 12, 0, reach=7.0 * up, back=9 * kick)
    look(a, {"Eye": (0, -7 * up), **aimed(rig, t, (0, -9.0, 0.9), up)})
    narrow = key(t, (0, 0), (0.30, 1), (0.70, 1.15), (0.80, 0), (1.75, 0), (2.2, 0))          # it squints while its eyes fill, and flies open as they burn
    burn = key(t, (0, 0), (0.70, 0), (0.82, 1), (1.75, 1), (2.2, 0))
    lids(a, 0.20 * narrow, 0.18 * (1 - up) + 0.55 * narrow, 0.9 * burn, -7 * up)
    for n in stalks(rig):
        blink(a, n, 0.42 * narrow)
    return a


def hit(rig, t):
    a = Act(rig)
    k = key(t, (0, 0), (0.07, 1), (0.20, 0.55), (0.45, 0))
    alive(a, t)
    a.body(ahead=-0.14 * k, up=-0.05 * k, pitch=13 * k, roll=-11 * k, yaw=8 * k)
    jaw(a, 10 * k)
    sway(a, 0, 12, 0, reach=9 * k)
    look(a, {"Eye": (0, -8 * k), **glances(rig, t, 12.0)})
    lids(a, 0.95 * key(t, (0, 0), (0.06, 1), (0.24, 0.9), (0.42, 0)), 0.18)
    blinks(a, 0.02, 12, 0, key(t, (0, 0), (0.06, 1), (0.22, 1), (0.42, 0)))
    return a


def roar(rig, t):
    """It has seen you: every eye finds you, one by one, then its mouth opens as far as it goes and it shakes."""
    a = Act(rig)
    k = key(t, (0, 0), (0.30, -0.35), (0.62, 1), (1.65, 0.94), (2.4, 0))
    m = max(k, 0)
    alive(a, t, 0.5 * m, m)
    shake = m * math.sin(TAU * 13 * t)
    a.body(ahead=0.12 * k, up=0.12 * m, pitch=15 * m + 9 * min(k, 0), roll=0.7 * shake)
    jaw(a, 42 * m + 0.9 * shake)
    tongue(a, 13 * m, 5 * m * math.sin(TAU * 2.2 * t), 6 * m, TAU * 3 * t)
    sway(a, 0, 12, 0, reach=10 * m + 1.2 * shake)
    ways = glances(rig, t, 12.0)
    for i, n in enumerate(list(ways)):
        sure = key(t, (0, 0), (0.05 + 0.05 * i, 0), (0.12 + 0.05 * i, 1), (2.0, 1), (2.35, 0))
        ways[n] = aimed(rig, t, (0, -5, 1.0), sure)[n]
    look(a, {"Eye": (0, -14 * m), **ways})
    for s, n in ((1, "L"), (-1, "R")):
        a.T[rig.at[f"Gill{n}"]] += np.array((s * 0.03, 0.01, 0)) * m
    lids(a, 0, 0.18 * (1 - m), m, -14 * m)
    return a


def call(rig, t):
    """It wonders about something: the great eye narrows, tilts, and one stalk after another bends over to see it too."""
    a = Act(rig)
    k = key(t, (0, 0), (0.5, 1), (2.5, 1), (3.2, 0))
    alive(a, t, 0.4 * k, 0.4 * k)
    a.body(ahead=0.10 * k, roll=15 * k * math.sin(TAU * t / 6.4 + 0.3), pitch=-7 * k)
    jaw(a, 5 * k * (1.4 + math.sin(TAU * 4 * t)))
    tongue(a, 1 * k, 5 * k * math.sin(TAU * t / 1.6), 3, TAU * t)
    ways = {}
    for i, n in enumerate(stalks(rig)):
        sure = key(t, (0, 0), (0.25 + 0.13 * i, 0), (0.40 + 0.13 * i, 1), (2.45, 1), (3.0, 0))
        ways[n + "_Eye"] = aimed(rig, t, (0.25, -1.7, 0.55), sure)[n + "_Eye"]
    sway(a, 0, 12, 0, reach=8 * k)
    look(a, {"Eye": (7 * k, -12 * k), **ways})
    lids(a, pulse(t, 1.3, wide=0.2), 0.18 + 0.55 * k, 0, -12 * k)
    blinks(a, t, 12)
    return a


def die(rig, t):
    """Whatever held it up lets go. It comes down on its jaw, rocks over and lies there; the eyes roll up, the stalks fall as they like."""
    a = Act(rig)
    k = key(t, (0, 0), (0.55, 1))
    alive(a, min(t, 0.6), k, 1.25 * k)
    roll = key(t, (0, 0), (0.30, 7), (0.56, 16), (0.90, 50), (1.18, 58), (1.45, 54), (1.75, 55), (3.4, 55))
    a.body(pitch=key(t, (0, 0), (0.25, 6), (0.58, -9), (1.0, 7), (1.4, 5), (3.4, 5)), roll=roll, yaw=key(t, (0, 0), (0.6, -6), (1.4, 14), (3.4, 14)))
    a.falls = (t, 0.0)
    a.lies = True
    a.limp = key(t, (0, 0), (0.45, 0.45), (0.80, 1.0), (3.4, 1.0))
    jaw(a, key(t, (0, 0), (0.25, 13), (0.60, 2), (0.80, 15), (1.3, 12), (3.4, 12)))
    tongue(a, 0, key(t, (0, 0), (0.7, 0), (1.3, 17), (3.4, 17)), 0)
    ways = {n: (w[0] * (1 - k), w[1] * (1 - k)) for n, w in glances(rig, min(t, 0.6), 12.0).items()}
    if t < 0.6:
        look(a, ways, 1 - k)
    a.turn("Eye", "X", -17 * key(t, (0, 0), (0.3, 0), (0.9, 1), (3.4, 1)))
    lids(a, key(t, (0, 0), (0.30, 0), (0.42, 0.9), (0.62, 0.45), (3.4, 0.52)), 0.18)
    for i, n in enumerate(stalks(rig)):
        blink(a, n, (0.35, 0.7, 0.15, 0.85, 0.5)[i % 5] * k)
    return a


CLIPS = {"Onlooker": {"Idle": (idle, 12.0), "Attack": (bite, 0.95, 0.31), "AttackL": (ram, 1.0, 0.31), "Gaze": (gaze, 2.2), "Hit": (hit, 0.45), "Roar": (roar, 2.4), "Call": (call, 3.2), "Death": (die, 3.4)}}
GO = {"Onlooker": go}
