"""What each of the three does with its body (docs/design/monster-making.md): standing about, how it carries itself on the way, its blows,
its grab, being hit, showing itself, dying. Every act is a function of the seconds into it (or of the round of its steps) and gives an
Act; feet it doesn't name stay where they stand. Angles in degrees, places in metres in the body's own space (faces -Y, left +X)."""
import math

import numpy as np

from rig import Act, ease, rot

TAU = 2 * math.pi


def key(t, *ks):
    """A value between (time, value) keys."""
    v = ease([[a, b] for a, b in ks], t)
    return float(v) if np.ndim(v) == 0 else v


def jerk(t, beat, seed, rounds=12):
    """Still, then somewhere else at once: a value from -1 to 1 that jumps every `beat` seconds, and comes round after `rounds`."""
    n = math.floor(t / beat)
    s = min(1.0, (t / beat - n) * beat / 0.07)
    s = s * s * (3 - 2 * s)
    at = lambda k: (lambda x: x - math.floor(x))(math.sin((k % rounds) * 12.9898 + seed * 78.233) * 43758.5453) * 2 - 1
    return at(n - 1) * (1 - s) + at(n) * s


# ---------------------------------------------------------------- the Porch Light
NECK = ("Neck1", "Neck2", "Neck3", "Neck4", "Neck5", "Neck6")
LAMP = np.array((0.0, -1.10, 3.42))                       # its head, at rest
PALM_L, PALM_R = np.array((0.08, -0.40, 3.0)), np.array((-0.08, -0.40, 2.90))


def jaws(a, open_, spread=0.0, each=None):
    """The six jaws swing out like the ribs of an umbrella: 1 is as wide as they go."""
    for j in range(6):
        i = a.rig.at[f"Jaw{j}a"]
        o = a.rig.tail[i] - a.rig.head[a.rig.at["Head"]]
        o = np.array((o[0], o[1], 0.0)) / max(np.hypot(o[0], o[1]), 1e-6)
        axis = np.cross((0, 0, -1.0), o)
        k = open_ * (1 if each is None else each[j])
        a.turn(f"Jaw{j}a", axis, 62 * k)
        a.turn(f"Jaw{j}b", axis, 34 * k + 20 * spread)


def lamp_breath(a, t, round_=6.0, much=1.0):
    b = math.sin(TAU * t / round_ * 2)
    a.turn("Chest1", "X", 0.9 * b * much), a.turn("Chest2", "X", 0.7 * b * much)
    # It hangs in the wind that isn't there.
    a.turn("Neck5", "Y", 1.6 * math.sin(TAU * t / round_) * much), a.turn("Head", "Y", 3.2 * math.sin(TAU * t / round_ - 0.8) * much)
    a.turn("Head", "X", 2.2 * math.sin(TAU * t / round_ * 2 - 0.5) * much)
    jaws(a, 0.025 * (1 + math.sin(TAU * t / round_ * 3)) * much)


def porch_idle(rig, t):
    a = Act(rig)
    lamp_breath(a, t)
    a.turn("ArmL_Fore", "X", 2 * math.sin(TAU * t / 3)), a.turn("ArmR_Fore", "X", 2 * math.sin(TAU * t / 3 + 1))
    return a


def porch_go(rig, u, fast):
    """`u`: how far through a round of two steps. Walking, the lantern stays where it is while the body passes under it, then is put ahead, as
    a heron's head does. Running it is laid out in front, shut."""
    a = Act(rig)
    q = (u * 2) % 1.0
    bob = (0.5 - q / 0.72) if q < 0.72 else (-0.5 + (lambda s: s * s * (3 - 2 * s))((q - 0.72) / 0.28))
    slow = 1 - fast
    for n, s in zip(NECK, (-7, -6, -4, 4, 7, 6)):
        a.turn(n, "X", s * bob * slow * 1.2)
    for n, s in zip(NECK, (19, 14, 7, -14, -20, -20)):
        a.turn(n, "X", s * fast)
    a.turn("Head", "X", -16 * fast)
    a.turn("Chest1", "Z", 5 * math.sin(TAU * u)), a.turn("Chest2", "Z", -7 * math.sin(TAU * u))
    a.body(pitch=-3 * slow - 17 * fast, up=-0.05 * slow - 0.16 * fast)
    if fast:
        for s, k in (("L", 1), ("R", -1)):
            a.turn(f"Arm{s}_Upper", "X", 24 * fast + 10 * k * math.sin(TAU * u))
    return a


def porch_stab(rig, t):
    """The neck lets go like a sprung branch and the shut lantern goes in point first. Lands at 0.24 s, 0.95 long."""
    a = Act(rig)
    m = key(t, (0, 0), (0.10, 0.7), (0.17, 1), (0.42, 1), (0.95, 0))
    spot = key(t, (0, LAMP), (0.13, LAMP + (0.10, 0.62, 0.36)), (0.24, (0.0, -2.35, 1.62)), (0.31, (0.0, -2.42, 1.50)), (0.42, (0.02, -2.1, 1.95)), (0.95, LAMP))
    lie = key(t, (0, 0), (0.13, 26), (0.24, -64), (0.33, -58), (0.95, 0))
    a.own["Neck"] = (m, spot, rot("X", lie), 0)
    a.body(ahead=key(t, (0, 0), (0.12, -0.18), (0.25, 0.42), (0.45, 0.30), (0.95, 0)), up=key(t, (0, 0), (0.12, 0.03), (0.26, -0.34), (0.95, 0)), pitch=key(t, (0, 0), (0.12, 10), (0.25, -26), (0.45, -16), (0.95, 0)))
    a.turn("Chest2", "X", key(t, (0, 0), (0.12, -8), (0.25, 14), (0.95, 0)))
    for s in "LR":
        a.turn(f"Arm{s}_Upper", "X", key(t, (0, 0), (0.12, 14), (0.26, -26), (0.95, 0)))
    jaws(a, key(t, (0, 0.03), (0.24, 0), (0.30, 0.16), (0.42, 0.05), (0.95, 0.03)))
    return a


def porch_swipe(rig, t):
    """A long sideways swing of the lantern, low, that takes people off their feet. Lands at 0.30 s, 1.0 long."""
    a = Act(rig)
    m = key(t, (0, 0), (0.12, 0.8), (0.20, 1), (0.52, 1), (1.0, 0))
    spot = key(t, (0, LAMP), (0.18, (1.35, -0.95, 2.75)), (0.30, (0.10, -2.15, 1.72)), (0.40, (-1.30, -1.45, 1.78)), (0.58, (-1.05, -0.9, 2.4)), (1.0, LAMP))
    way = key(t, (0, 0), (0.18, 48), (0.30, 12), (0.40, -52), (1.0, 0))
    a.own["Neck"] = (m, spot, rot("Z", way * 0.8) @ rot("X", key(t, (0, 0), (0.18, -20), (0.30, -50), (0.45, -34), (1.0, 0))), 0)
    a.body(ahead=key(t, (0, 0), (0.30, 0.22), (1.0, 0)), up=key(t, (0, 0), (0.30, -0.42), (0.5, -0.30), (1.0, 0)), pitch=key(t, (0, 0), (0.30, -18), (1.0, 0)), yaw=way * 0.42, roll=way * 0.10)
    a.turn("Chest1", "Z", way * 0.22)
    for s in "LR":
        a.turn(f"Arm{s}_Upper", "X", key(t, (0, 0), (0.30, -20), (1.0, 0)))
    return a


def porch_kick(rig, t):
    """One of those feet, straight out, toes spread. Lands at 0.27 s, 0.9 long."""
    a = Act(rig)
    h = rig.head[rig.at["R_Hand"]]
    m = key(t, (0, 0), (0.07, 1), (0.62, 1), (0.90, 0))
    spot = key(t, (0, h), (0.16, h + (0.05, -0.05, 1.05)), (0.27, (-0.12, -1.85, 1.32)), (0.34, (-0.12, -1.80, 1.20)), (0.55, h + (0, -0.35, 0.55)), (0.90, h))
    lie = key(t, (0, 0), (0.16, 30), (0.27, 84), (0.36, 70), (0.60, 20), (0.90, 0))
    a.own["R"] = (m, spot, rot("X", -lie), key(t, (0, 0), (0.16, 0.8), (0.27, -0.5), (0.36, 0.7), (0.9, 0)))
    a.body(left=key(t, (0, 0), (0.12, 0.22), (0.6, 0.20), (0.9, 0)), ahead=key(t, (0, 0), (0.14, -0.10), (0.28, 0.22), (0.9, 0)), up=key(t, (0, 0), (0.28, -0.12), (0.9, 0)), pitch=key(t, (0, 0), (0.14, -4), (0.28, 15), (0.45, 8), (0.9, 0)), roll=key(t, (0, 0), (0.2, 5), (0.6, 4), (0.9, 0)))
    for n in NECK[:3]:
        a.turn(n, "X", key(t, (0, 0), (0.16, 4), (0.28, -9), (0.9, 0)))
    return a


def porch_grab(rig, t):
    """The light goes out and the lantern opens over somebody. It shuts round them at 0.50 s, lifts them, shakes them, and lets go at 2.6."""
    a = Act(rig)
    m = key(t, (0, 0), (0.18, 1), (2.85, 1), (3.3, 0))
    shake = math.sin((t - 1.3) * TAU * 2.6) * key(t, (0, 0), (1.25, 0), (1.45, 1), (2.15, 1), (2.35, 0), (3.3, 0))
    spot = key(t, (0, LAMP), (0.22, LAMP + (0, 0.35, 0.55)), (0.34, (0.0, -1.10, 1.95)), (0.50, (0.0, -1.62, 1.44)), (0.66, (0.0, -1.60, 1.46)), (1.15, (0.0, -1.55, 3.55)), (2.2, (0.0, -1.45, 3.60)), (2.42, (0.35, -0.85, 3.65)), (2.62, (-0.25, -2.05, 3.05)), (3.3, LAMP))
    spot = spot + (0.42 * shake, 0, -0.10 * abs(shake))
    a.own["Neck"] = (m, spot, rot("Y", -34 * shake) @ rot("X", key(t, (0, 0), (0.22, 10), (0.34, -48), (0.50, -70), (0.66, -66), (1.2, 6), (2.2, 6), (2.42, 46), (2.62, -58), (3.3, 0))), 0)
    jaws(a, key(t, (0, 0.03), (0.12, 0.05), (0.30, 1.0), (0.46, 0.95), (0.56, 0.20), (2.50, 0.20), (2.60, 1.0), (2.85, 0.75), (3.3, 0.03)))
    a.body(ahead=key(t, (0, 0), (0.2, -0.12), (0.50, 0.34), (1.15, 0.0), (2.42, -0.15), (2.62, 0.20), (3.3, 0)), up=key(t, (0, 0), (0.5, -0.78), (0.68, -0.80), (1.15, 0.02), (3.3, 0)), pitch=key(t, (0, 0), (0.2, 8), (0.5, -30), (0.66, -30), (1.15, 7), (2.42, 12), (2.62, -10), (3.3, 0)), yaw=6 * shake)
    for s in "LR":
        a.turn(f"Arm{s}_Upper", "X", key(t, (0, 0), (0.5, -22), (1.2, 0), (3.3, 0)))
    return a


def porch_hit(rig, t):
    a = Act(rig)
    k = key(t, (0, 0), (0.07, 1), (0.20, -0.35), (0.45, 0))
    a.body(ahead=-0.12 * k, pitch=7 * k, yaw=5 * k)
    for n in NECK:
        a.turn(n, "X", -7 * k), a.turn(n, "Y", 4 * k)
    a.turn("Head", "Y", -22 * k), jaws(a, 0.32 * max(k, 0) + 0.02)
    return a


def porch_roar(rig, t):
    """It stands up to its whole height, opens as far as it goes, and shudders."""
    a = Act(rig)
    up = key(t, (0, 0), (0.45, 1), (1.75, 1), (2.3, 0))
    shiver = math.sin(t * TAU * 13) * key(t, (0, 0), (0.5, 0), (0.62, 1), (1.6, 0.8), (1.85, 0), (2.3, 0))
    a.own["Neck"] = (up, LAMP + (0.03 * shiver, -0.55, 0.62), rot("X", -74 + 3 * shiver), 0)
    jaws(a, 0.03 + 1.12 * key(t, (0, 0), (0.30, 0.05), (0.62, 1), (1.7, 1), (1.9, 0.0), (2.3, 0)), each=[1 + 0.10 * math.sin(t * TAU * 11 + j * 2) * (up > 0.9) for j in range(6)])
    a.body(up=0.05 * up, pitch=6 * up, yaw=0.8 * shiver)
    for s, k in (("L", 1), ("R", -1)):
        a.turn(f"Arm{s}_Upper", "Z", 34 * k * up), a.turn(f"Arm{s}_Upper", "X", -30 * up), a.turn(f"Arm{s}_Fore", "X", -26 * up)
    return a


def porch_knock(rig, t):
    """Three knocks on its own breastbone, politely, and it listens."""
    a = Act(rig)
    lamp_breath(a, t, 3.0, key(t, (0, 1), (0.4, 0.2), (2.4, 0.2), (3.0, 1)))
    k = sum(max(0.0, 1 - abs(t - at) / 0.13) ** 2 for at in (0.62, 0.92, 1.22))
    much = key(t, (0, 0), (0.30, 1), (1.45, 1), (2.0, 0))
    a.own["ArmR"] = (much, PALM_R + (0.045, -0.155 + 0.125 * k, 0.04), rot("X", 20 - 34 * k), 0.75)
    a.turn("Chest2", "X", -1.6 * k)
    for n in NECK[3:]:
        a.turn(n, "Z", key(t, (0, 0), (1.5, 0), (1.75, 7), (2.5, 7), (3.0, 0)))
    a.turn("Head", "Y", key(t, (0, 0), (1.5, 0), (1.75, 14), (2.5, 14), (3.0, 0)))
    return a


def porch_die(rig, t):
    """The knees go outwards like a stand's, the trunk drops between them and the lantern comes down last, and opens."""
    a = Act(rig)
    a.lies = True
    s = key(t, (0, 0), (0.25, 0.08), (1.15, 1), (3.0, 1))
    late = key(t, (0, 0), (0.45, 0), (1.45, 1), (1.62, 0.95), (1.8, 1), (3.0, 1))
    a.body(up=-1.83 * s, ahead=0.30 * s, pitch=-30 * s + 6 * key(t, (0, 0), (0.18, 1), (0.5, 0), (3, 0)), roll=12 * s)
    for leg, k in (("L", 1), ("R", -1)):
        h = rig.head[rig.at[leg + "_Hand"]]
        a.own[leg] = (s, h + (k * 0.75 * s, (-0.45 if k > 0 else 0.35) * s, 0.04 * s), rot("Z", k * 34 * s), 0.05 * s)
    a.own["Neck"] = (late, (0.55 * late, -1.55, 0.44 * late + 3.0 * (1 - late)), rot("Y", -40 * late) @ rot("X", -70 * late), 0)
    jaws(a, 0.03 + key(t, (0, 0), (0.3, 0.25), (0.8, 0.05), (1.45, 0.1), (1.7, 0.62), (2.4, 0.50), (3.0, 0.52)), each=(1, 0.7, 1.1, 0.6, 0.9, 0.8))
    for q, k in (("L", 1), ("R", -1)):
        a.turn(f"Arm{q}_Upper", "X", -42 * late), a.turn(f"Arm{q}_Upper", "Z", 24 * k * late), a.turn(f"Arm{q}_Fore", "X", 18 * late)
    return a


# ---------------------------------------------------------------- the Cradle
RIBS = 9


def ribs(a, open_, shut=0.0):
    """`open_`: a number, or one for each pair from the front. 1 lays them right out; `shut` closes their finger ends over one another."""
    for i in range(RIBS):
        k = open_[i] if np.ndim(open_) else open_
        k = min(k, (0.50, 0.16)[i - RIBS + 2]) if i >= RIBS - 2 else k               # the shoulders are in the way of the front two
        for s, side in ((1, "L"), (-1, "R")):
            a.turn(f"Rib{side}{i}a", "Y", s * 58 * k), a.turn(f"Rib{side}{i}b", "Y", s * 20 * k), a.turn(f"Rib{side}{i}c", "Y", s * (18 * k - 30 * shut))


def ripple(t, period, much, at=0.0):
    return [at + much * max(0.0, math.sin(TAU * (t / period - i / RIBS * 0.8))) ** 3 for i in range(RIBS)]


def tucked(much):
    """The front ribs drawn in, out of the way of its shoulders."""
    return [-much * max(0.0, (i - RIBS + 4) / 3) * 0.34 for i in range(RIBS)]


def cradle_idle(rig, t):
    a = Act(rig)
    b = math.sin(TAU * t / 4)
    a.turn("Front", "X", 0.8 * b), a.turn("Hind", "X", -0.8 * b)
    ribs(a, ripple(t, 4.0, 0.16, 0.02))
    a.turn("Jaw", "X", 3 + 3 * math.sin(TAU * t / 2))
    for s, k in (("L", 1), ("R", -1)):                    # it rocks what isn't there
        a.turn(f"Arm{s}_Upper", "X", 3 * math.sin(TAU * t / 4 + (0 if k > 0 else 0.7)))
        a.turn(f"Arm{s}_Hand", "X", 7 * math.sin(TAU * t / 2 + k))
    a.body(roll=1.3 * math.sin(TAU * t / 4))
    return a


def cradle_go(rig, u, fast):
    """The trunk is carried dead level: there may be somebody in it."""
    a = Act(rig)
    ribs(a, ripple(u, 1.0, 0.05 * (1 - fast)), 0.4 * fast)
    for s, k in (("L", 1), ("R", -1)):
        a.turn(f"Arm{s}_Upper", "X", -14 * fast + (5 - 2 * fast) * k * math.sin(TAU * u))
        a.turn(f"Arm{s}_Mid", "X", 20 * fast)
        a.turn(f"Arm{s}_Hand", "X", 14 * fast)
    a.turn("Jaw", "X", 2 - 9 * fast)
    a.body(up=-0.03 * fast)
    return a


def cradle_slap(rig, t, side):
    """The flat of one long hand, from the side. Lands at 0.22 s, 0.8 long."""
    a = Act(rig)
    k, n = (1, "ArmL") if side == "L" else (-1, "ArmR")
    h = rig.head[rig.at[n + "_Hand"]]
    m = key(t, (0, 0), (0.06, 1), (0.45, 1), (0.80, 0))
    spot = key(t, (0, h), (0.12, (k * 1.05, -1.25, 1.55)), (0.22, (k * 0.10, -1.95, 1.18)), (0.30, (-k * 0.55, -1.62, 0.95)), (0.50, (-k * 0.10, -1.6, 0.85)), (0.80, h))
    a.own[n] = (m, spot, rot("Z", k * key(t, (0, 0), (0.12, 40), (0.22, -36), (0.32, -78), (0.8, 0))) @ rot("X", key(t, (0, 0), (0.12, -58), (0.22, -48), (0.8, 0))), key(t, (0, 0), (0.12, -0.6), (0.22, -0.3), (0.32, 0.5), (0.8, 0)))
    way = key(t, (0, 0), (0.12, 1), (0.24, -1), (0.8, 0)) * k
    a.body(ahead=key(t, (0, 0), (0.12, -0.10), (0.24, 0.26), (0.8, 0)), yaw=way * 9, roll=-way * 4)
    a.turn("Front", "Z", way * 6), ribs(a, tucked(key(t, (0, 0), (0.06, 1), (0.5, 1), (0.8, 0))))
    return a


def cradle_ram(rig, t):
    """Both hands and all its weight. Lands at 0.27 s, 0.95 long; whoever it was is on the ground."""
    a = Act(rig)
    m = key(t, (0, 0), (0.08, 1), (0.50, 1), (0.95, 0))
    for s, k in (("L", 1), ("R", -1)):
        h = rig.head[rig.at[f"Arm{s}_Hand"]]
        a.own["Arm" + s] = (m, key(t, (0, h), (0.16, (k * 0.36, -1.12, 1.20)), (0.27, (k * 0.24, -2.05, 1.32)), (0.42, (k * 0.26, -1.95, 1.18)), (0.95, h)), rot("X", key(t, (0, 0), (0.16, -80), (0.27, -92), (0.45, -60), (0.95, 0))), key(t, (0, 0), (0.18, -0.7), (0.45, -0.2), (0.95, 0)))
    a.body(ahead=key(t, (0, 0), (0.15, -0.20), (0.28, 0.28), (0.45, 0.22), (0.95, 0)), up=key(t, (0, 0), (0.15, -0.06), (0.28, 0.05), (0.95, 0)), pitch=key(t, (0, 0), (0.15, -5), (0.28, 7), (0.95, 0)))
    ribs(a, tucked(key(t, (0, 0), (0.08, 1), (0.6, 1), (0.95, 0))))
    return a


def cradle_grab(rig, t):
    """The two hands go round somebody at 0.55 s, lift them over the chin, lay them down at 1.5, and the ribs shut over them from the back
    forward. It keeps them: the act ends with its load aboard."""
    a = Act(rig)
    m = key(t, (0, 0), (0.15, 1), (1.92, 1), (2.45, 0))
    for s, k in (("L", 1), ("R", -1)):
        h = rig.head[rig.at[f"Arm{s}_Hand"]]
        a.own["Arm" + s] = (m, key(t, (0, h), (0.28, (k * 0.62, -1.75, 0.95)), (0.55, (k * 0.27, -1.98, 0.92)), (0.68, (k * 0.27, -1.95, 0.98)), (1.02, (k * 0.30, -1.52, 1.72)), (1.32, (k * 0.30, -1.14, 1.72)), (1.50, (k * 0.31, -1.10, 1.56)), (1.70, (k * 0.52, -1.42, 1.52)), (1.96, (k * 0.60, -1.52, 1.30)), (2.45, h)),
                             rot("Z", k * key(t, (0, 0), (0.28, 30), (0.55, -52), (1.5, -48), (1.72, 0), (2.2, 0))) @ rot("X", key(t, (0, 0), (0.28, -64), (0.55, -70), (1.02, -62), (1.5, -16), (2.2, 0))), key(t, (0, 0), (0.28, -0.6), (0.55, 0.45), (1.48, 0.45), (1.64, -0.5), (2.2, 0)))
    wide = [key(t, (0, 0), (0.45, 0.2), (0.95, 1.0), (1.50 + 0.022 * i, 1.0), (1.70 + 0.028 * i, 0.0), (2.6, 0)) for i in range(RIBS)]
    ribs(a, wide, key(t, (0, 0), (1.85, 0), (2.2, 0.4), (2.6, 0.4)))
    a.turn("Jaw", "X", key(t, (0, 0), (0.5, 16), (1.0, 20), (1.55, 14), (2.0, -9), (2.6, -9)))
    a.body(ahead=key(t, (0, 0), (0.28, -0.05), (0.55, 0.25), (1.1, 0.0), (2.6, 0)), pitch=key(t, (0, 0), (0.55, -7), (1.1, 4), (1.6, 0), (2.6, 0)), up=key(t, (0, 0), (0.55, -0.10), (1.1, 0.03), (1.55, -0.03), (2.6, 0)))
    return a


def cradle_hit(rig, t):
    a = Act(rig)
    k = key(t, (0, 0), (0.06, 1), (0.18, -0.3), (0.40, 0))
    a.body(ahead=-0.10 * k, pitch=4 * k, roll=6 * k)
    ribs(a, [0.30 * max(0, k) * (0.6 + 0.4 * math.sin(i * 2.2)) for i in range(RIBS)])
    a.turn("Jaw", "X", 14 * k)
    for s in "LR":
        a.turn(f"Arm{s}_Upper", "X", -16 * k)
    return a


def cradle_roar(rig, t):
    """Every rib right out, all its bells at once, and shut again one after another."""
    a = Act(rig)
    ribs(a, [key(t, (0, 0), (0.18 + 0.02 * i, 0.05), (0.42 + 0.02 * i, 1.0), (1.15 + 0.05 * i, 0.92), (1.27 + 0.05 * i, -0.03), (2.0, 0)) + 0.05 * math.sin(t * TAU * 9 + i) * key(t, (0, 0), (0.45, 0), (0.6, 1), (1.1, 1), (1.3, 0), (2, 0)) for i in range(RIBS)])
    up = key(t, (0, 0), (0.45, 1), (1.3, 1), (2.0, 0))
    a.body(pitch=9 * up, up=0.05 * up, ahead=-0.10 * up)
    a.turn("Jaw", "X", 24 * up)
    for s, k in (("L", 1), ("R", -1)):
        h = rig.head[rig.at[f"Arm{s}_Hand"]]
        a.own["Arm" + s] = (up, h + (k * 0.55, -0.32, 0.85), rot("Z", k * 26) @ rot("X", -84), -0.8)
    return a


def cradle_die(rig, t):
    """It goes down on its front knees first, as carefully as it can, then the rest of it; the ribs come open."""
    a = Act(rig)
    a.lies = True
    f, b = key(t, (0, 0), (0.15, 0.05), (0.75, 1), (2.6, 1)), key(t, (0, 0), (0.45, 0.04), (1.20, 1), (2.6, 1))
    a.body(up=-0.21 * f - 0.25 * b, pitch=-12 * f + 13 * b, roll=5 * b, ahead=0.12 * f)
    for i, (leg, s) in enumerate((("Front", f), ("Mid", 0.5 * (f + b)), ("Back", b))):
        for q, k in (("L", 1), ("R", -1)):
            h = rig.head[rig.at[f"{leg}{q}_Hand"]]
            a.own[leg + q] = (s, h + (k * (0.30 + 0.05 * i) * s, (-0.16 + 0.12 * i) * s, 0), rot("Z", k * (24 + 10 * i) * s), 0.1 * s)
    for q, k in (("L", 1), ("R", -1)):
        a.own["Arm" + q] = (f, (k * (0.42 + 0.1 * (k > 0)), -1.52, 0.115), rot("Z", -k * 22) @ rot("X", -84), 0.1)
    ribs(a, [key(t, (0, 0), (0.2, 0.25), (0.6, 0.05), (1.15 + 0.03 * i, 0.10), (1.55 + 0.06 * i, (0.62 if i > 2 else 0.4) + 0.12 * math.sin(i * 2.4)), (2.6, (0.56 if i > 2 else 0.36) + 0.12 * math.sin(i * 2.4))) for i in range(RIBS)])
    a.turn("Jaw", "X", 5 * f)
    return a


# ---------------------------------------------------------------- the Undertow
UPS = 9


def sway(a, t, period, much=1.0, lean=(0.0, 0.0), high=0.0, seed=0.0):
    """The raised arms go like weed in a swell that isn't there: a wave runs across them. `lean`: ahead and to its left, in degrees.
    `high`: straighter up."""
    for n in range(UPS):
        h = a.rig.head[a.rig.at[f"Up{n}_Upper"]]
        ph = TAU * (t / period) - 3.6 * h[1] - 2.0 * h[0] + seed
        for part, amp, late in (("Upper", 9, 0.0), ("Fore", 13, 0.9), ("Hand", 20, 1.7)):
            a.turn(f"Up{n}_{part}", "X", much * amp * math.sin(ph - late) + lean[0] * (1.0 if part == "Upper" else 0.55))
            a.turn(f"Up{n}_{part}", "Y", much * 0.6 * amp * math.sin(ph * 2 - late + n) + lean[1] * (1.0 if part == "Upper" else 0.55))
        if high:
            out = np.array((h[0], h[1], 0)) + (1e-4, 0, 0)
            a.turn(f"Up{n}_Fore", np.cross(out, (0, 0, 1.0)), 9 * high)


def gasp(a, t, period, much=1.0):
    """Never all of its mouths at once."""
    for i in range(6):
        k = max(0.0, math.sin(TAU * (t / period + i / 6))) ** 4 * much
        j = a.rig.at[f"Mouth{i}"]
        way = a.rig.tail[j] - a.rig.head[j]
        a.T[j] = a.T[j] + way / np.linalg.norm(way) * 0.034 * k


def tow_idle(rig, t):
    a = Act(rig)
    sway(a, t, 5.0), gasp(a, t, 2.5)
    a.body(up=0.028 * math.sin(TAU * t / 5), roll=1.6 * math.sin(TAU * t / 5 + 1), pitch=1.6 * math.sin(TAU * t / 5))
    return a


def tow_go(rig, u, fast):
    """It pours itself along: the heap rolls over its own hands and the arms on it trail."""
    a = Act(rig)
    sway(a, u, 1.0, 0.75 + 0.2 * fast, lean=(-17 * fast, 0))
    gasp(a, u, 1.0, 0.7)
    a.body(up=0.03 * math.sin(TAU * 2 * u) - 0.03 * fast, pitch=-5 * fast + 2.5 * math.sin(TAU * 2 * u + 1), roll=3 * math.sin(TAU * u))
    return a


def tow_lash(rig, t, side):
    """One chain is flung out low along the ground, takes hold of an ankle and is hauled in. Lands at 0.26 s, 1.0 long."""
    a = Act(rig)
    k, n = (1, "FrontL") if side == "L" else (-1, "FrontR")
    h = rig.head[rig.at[n + "_Hand"]]
    m = key(t, (0, 0), (0.05, 1), (0.72, 1), (1.0, 0))
    spot = key(t, (0, h), (0.13, (k * 1.35, -1.25, 0.95)), (0.26, (k * 0.16, -2.28, 0.34)), (0.36, (k * 0.05, -2.18, 0.26)), (0.62, (k * 0.62, -1.35, 0.36)), (1.0, h))
    a.own[n] = (m, spot, rot("Z", k * key(t, (0, 0), (0.13, 30), (0.26, -30), (0.62, -8), (1.0, 0))) @ rot("X", key(t, (0, 0), (0.13, 26), (0.26, -34), (0.62, 8), (1.0, 0))), key(t, (0, 0), (0.13, -0.8), (0.25, -0.5), (0.33, 1.0), (0.64, 0.9), (0.8, 0), (1.0, 0)))
    pull = key(t, (0, 0), (0.13, -0.7), (0.27, 1), (0.62, -0.6), (1.0, 0))
    a.body(ahead=0.30 * pull, up=key(t, (0, 0), (0.13, 0.08), (0.30, -0.10), (1.0, 0)), yaw=-k * 12 * pull, pitch=-7 * pull)
    sway(a, t, 1.0, 0.5, lean=(-26 * pull, 0)), gasp(a, t, 0.5)
    return a


def tow_slap(rig, t):
    """All the raised arms come over and down together on what is in front of it. Lands at 0.36 s, 1.15 long."""
    a = Act(rig)
    lean = key(t, (0, 0), (0.20, -30), (0.36, 62), (0.46, 56), (0.75, 28), (1.15, 0))
    sway(a, t, 1.15, 0.2, lean=(lean, 0), high=key(t, (0, 0), (0.2, 1.0), (0.36, 1.4), (0.7, 0.4), (1.15, 0)))
    a.body(ahead=key(t, (0, 0), (0.20, -0.30), (0.36, 0.36), (0.55, 0.28), (1.15, 0)), up=key(t, (0, 0), (0.20, 0.12), (0.36, 0.02), (1.15, 0)), pitch=key(t, (0, 0), (0.20, 17), (0.36, -24), (0.6, -12), (1.15, 0)))
    gasp(a, t, 0.58)
    return a


def tow_grab(rig, t):
    """The front hand shuts on somebody at 0.45 s and brings them in, under the raised arms, which close over them; at 2.45 it lets go."""
    a = Act(rig)
    n, h = "FrontR", rig.head[rig.at["FrontR_Hand"]]
    m = key(t, (0, 0), (0.08, 1), (2.75, 1), (3.1, 0))
    dunk = math.sin(max(0.0, t - 1.15) * TAU * 1.6) * key(t, (0, 0), (1.15, 0), (1.35, 1), (2.0, 1), (2.15, 0), (3.1, 0))
    spot = key(t, (0, h), (0.20, (-1.35, -1.55, 0.95)), (0.45, (-0.10, -2.25, 0.62)), (0.58, (-0.06, -2.22, 0.62)), (1.05, (-0.30, -1.50, 0.80)), (2.05, (-0.30, -1.50, 0.80)), (2.24, (-0.62, -1.45, 0.95)), (2.45, (0.20, -1.95, 1.25)), (3.1, h)) + (0, 0, 0.26 * dunk)
    a.own[n] = (m, spot, rot("Z", key(t, (0, 0), (0.2, -26), (0.45, 24), (1.05, 10), (2.24, -30), (2.45, 30), (3.1, 0))) @ rot("X", key(t, (0, 0), (0.2, 20), (0.45, -46), (1.05, -22), (2.45, -50), (3.1, 0))), key(t, (0, 0), (0.2, -0.9), (0.42, -0.6), (0.52, 0.85), (2.38, 0.85), (2.47, -0.7), (3.1, 0)))
    over = key(t, (0, 0), (0.2, -10), (0.45, 6), (1.05, 26), (2.05, 30), (2.3, -14), (3.1, 0))
    sway(a, t, 3.1 / 4, 0.55, lean=(over, 0))
    a.body(ahead=key(t, (0, 0), (0.2, -0.15), (0.45, 0.32), (1.05, -0.08), (2.24, -0.15), (2.45, 0.22), (3.1, 0)), up=key(t, (0, 0), (0.45, -0.05), (1.05, 0.10), (3.1, 0)) + 0.03 * dunk, pitch=key(t, (0, 0), (0.45, -8), (1.05, 5), (2.45, -6), (3.1, 0)))
    gasp(a, t, 0.62, 1.3)
    return a


def tow_hit(rig, t):
    a = Act(rig)
    k = key(t, (0, 0), (0.06, 1), (0.2, -0.3), (0.42, 0))
    a.body(ahead=-0.13 * k, up=-0.05 * k, roll=7 * k, pitch=6 * k)
    sway(a, 0.0, 1.0, k * 0.9, lean=(26 * k, 12 * k)), gasp(a, t, 0.42, max(0, k))
    return a


def tow_roar(rig, t):
    """Every arm straight up, hands wide, and all six mouths take one breath."""
    a = Act(rig)
    up = key(t, (0, 0), (0.55, 1), (1.6, 1), (2.2, 0))
    sway(a, t, 0.55, 0.35 * up, high=1.5 * up)
    a.body(up=0.20 * up, pitch=5 * up)
    for i in range(6):
        j = rig.at[f"Mouth{i}"]
        way = rig.tail[j] - rig.head[j]
        a.T[j] = a.T[j] + way / np.linalg.norm(way) * 0.045 * up
    return a


def tow_die(rig, t):
    """It lets go of itself: the heap comes down, the arms fall outward one after another."""
    a = Act(rig)
    a.lies = True
    s = key(t, (0, 0), (0.2, -0.10), (0.75, 1), (0.88, 0.94), (1.0, 1), (2.8, 1))
    a.body(up=-0.215 * s, roll=4 * s, pitch=-3 * s)
    for n in range(UPS):
        h = rig.tail[rig.at[f"Up{n}_Fore"]] - rig.head[rig.at[f"Up{n}_Upper"]]
        out = np.array((h[0], h[1], 0.0))
        axis = np.cross((0, 0, 1.0), out)
        at = 0.30 + 0.07 * ((n * 4) % 9)
        lie = math.degrees(math.atan2(np.hypot(h[0], h[1]), h[2]))
        k = key(t, (0, 0), (0.22, -0.12), (at, 0.0), (at + 0.62, 1), (at + 0.74, 0.95), (at + 0.86, 1), (2.9, 1))
        a.turn(f"Up{n}_Upper", axis, (66 - lie) * k), a.turn(f"Up{n}_Fore", axis, 9 * k), a.turn(f"Up{n}_Hand", axis, 8 * k)
    for i, leg in enumerate(rig.legs):
        h = rig.head[rig.at[leg + "_Hand"]]
        k = key(t, (0, 0), (0.25 + 0.04 * i, 0), (0.95 + 0.05 * i, 1), (2.8, 1))
        out = np.array((h[0], h[1], 0)) / np.hypot(h[0], h[1])
        a.own[leg] = (k, h + out * 0.13 * k + np.cross((0, 0, 1.0), out) * 0.22 * (1 if i % 2 else -1) * k + (0, 0, -0.02 * k), rot("Z", (18 if i % 2 else -18) * k), 0.1 * k)
    gasp(a, t, 1.1, key(t, (0, 1), (1.6, 0.8), (2.4, 0), (2.8, 0)))
    return a


# name: act, seconds, where the blow lands
CLIPS = {
    "PorchLight": {"Idle": (porch_idle, 6.0), "Attack": (porch_stab, 0.95, 0.24), "AttackL": (porch_swipe, 1.0, 0.30), "AttackBite": (porch_kick, 0.90, 0.27), "AttackGrab": (porch_grab, 3.3), "Hit": (porch_hit, 0.45),
                   "Roar": (porch_roar, 2.3), "Call": (porch_knock, 3.0), "Death": (porch_die, 3.0)},
    "Cradle": {"Idle": (cradle_idle, 4.0), "Attack": (lambda r, t: cradle_slap(r, t, "R"), 0.80, 0.22), "AttackL": (lambda r, t: cradle_slap(r, t, "L"), 0.80, 0.22), "AttackBite": (cradle_ram, 0.95, 0.27), "AttackGrab": (cradle_grab, 2.6),
               "Hit": (cradle_hit, 0.40), "Roar": (cradle_roar, 2.0), "Death": (cradle_die, 2.6)},
    "Undertow": {"Idle": (tow_idle, 5.0), "Attack": (lambda r, t: tow_lash(r, t, "R"), 1.0, 0.26), "AttackL": (lambda r, t: tow_lash(r, t, "L"), 1.0, 0.26), "AttackBite": (tow_slap, 1.15, 0.36), "AttackGrab": (tow_grab, 3.1), "Hit": (tow_hit, 0.42),
                 "Roar": (tow_roar, 2.2), "Death": (tow_die, 2.8)},
}
GO = {"PorchLight": porch_go, "Cradle": cradle_go, "Undertow": tow_go}

import acts_den  # noqa: E402
import acts_float  # noqa: E402
import acts_golem  # noqa: E402
import acts_hard  # noqa: E402
import acts_wing  # noqa: E402
import acts_leech  # noqa: E402
import acts_troll  # noqa: E402
import acts_undead  # noqa: E402

for more in (acts_hard, acts_float, acts_golem, acts_wing, acts_den, acts_leech, acts_troll, acts_undead):
    more.key, more.jerk = key, jerk
    CLIPS.update(more.CLIPS)
    GO.update(more.GO)


class Stand:
    """How one that was made up here stands about, for what people did for it (recorded.py) to begin and end in."""

    def __init__(self, rig):
        self.rig = rig

    def act(self, t, act):
        a = CLIPS[self.rig.who]["Idle"][0](self.rig, t)
        for s in (s for s in "LR" if f"{s}_Hand" in self.rig.at):
            a.own.setdefault(s, (1.0, self.rig.head[self.rig.at[f"{s}_Hand"]], np.eye(3), 0.0))
            a.down.setdefault(s, True)
        return a


OVER = dict(acts_leech.OVER)


def over(rig, a, kind, u, t):
    """What it has that no person has (feelers), and the way it holds itself, on top of what a person did: OVER[who](a, kind, share of the round, seconds)."""
    return OVER[rig.who](a, kind, u, t) if rig.who in OVER else a


def clips(rig):
    """Every clip of a body: (what it does at a time, seconds, when it strikes). What people did for it (recorded.py) goes before what was made up here."""
    import recorded
    out = dict(CLIPS[rig.who])
    idle = recorded.of(rig).get("Idle") or Stand(rig)
    if "Idle" in recorded.of(rig):
        idle = Dressed(rig, idle, out["Idle"][0])
    for k, m in recorded.of(rig).items():
        if not m.goes:
            if rig.who in OVER:                                    # (its own is laid over by its own rule)
                out[k] = (lambda r, t, k=k, m=m: over(r, m.act(t % m.long, Act), k, t % m.long / m.long, t) if m.what["again"] else m.once(t, Act, idle), m.long, *([m.what["land"]] if "land" in m.what else []))
                continue
            own = out.get(k)

            def does(r, t, m=m, own=own):
                if m.what["again"]:
                    return idle.act(t % m.long, Act)
                a = m.once(t, Act, idle)
                # (its own act may strike at another moment and take another time)
                at = own and np.interp(t, *zip((0, 0), *([(m.what["land"], own[2])] if "land" in m.what and len(own) > 2 else []), (m.long, own[1])))
                return dressed(a, own[0](r, at), m) if own else a
            out[k] = (does, m.long, *([m.what["land"]] if "land" in m.what else []))
    return out


class Dressed:
    """A recorded way of standing with what is its own over it; rounds of its own act and of the recording need not be as long."""

    def __init__(self, rig, idle, own):
        self.idle, self.own, self.feet, self.body, self.round = idle, own, getattr(idle, "feet", {}), getattr(idle, "body", None), CLIPS[rig.who]["Idle"][1]

    def act(self, t, Act_):
        a = self.idle.act(t, Act_)
        long = getattr(self.idle, "long", self.round)
        return dressed(a, self.own(a.rig, t / long * max(1, round(long / self.round)) * self.round), self.idle)


def dressed(a, own, m):
    """A recorded act with what no recording has from the body's own act: its face, ears, fingers, the limbs it `keeps` (recorded.py)."""
    rig, keeps = a.rig, m.what.get("keeps", ()) if hasattr(m, "what") else ()
    if not hasattr(m, "names"):
        return a
    keeps = keeps if isinstance(keeps, dict) else {k: "chest" for k in keeps}
    legs, done = tuple(leg + "_" for leg in rig.legs), set(m.names)
    for i, n in enumerate(rig.names):
        kept = n.startswith(tuple(keeps)) if keeps else False
        if kept or n not in done and not n.startswith(legs) and not (n.startswith("Arm") and n.endswith(("_Upper", "_Fore", "_Hand"))):
            a.R[i], a.T[i] = own.R[i], own.T[i]
    if keeps:
        chest = rig.at["Chest"]

        def where(q):
            B, s = q.extra
            G, J = rig.world(q.R, q.T, B, rig.head[0] + s - B @ rig.head[0])
            return G[chest], J[chest]
        (G, J), (G0, J0) = where(a), where(own)
        D = G @ G0.T
        for k, how in keeps.items():
            if k in own.own:
                much, spot, lie, grip = own.own[k]
                a.own[k] = (much, spot, lie, grip) if how == "ground" else (much, J + D @ (np.asarray(spot) - J0), None if lie is None else D @ lie, grip)
    return a


def going(rig, u, fast):
    """On its way: `u` of a round of two steps, `fast` from its walk to its run."""
    import recorded
    from film import mixed
    m = recorded.of(rig)
    if "Walk" not in m or "Run" not in m:                      # (one of the two may be its own)
        if fast in (0, 1) and ("Run" if fast else "Walk") in m:
            k = "Run" if fast else "Walk"
            return dressed(m[k].act(u % 1.0 * m[k].long, Act), GO[rig.who](rig, u % 1.0, fast), m[k])
        return GO[rig.who](rig, u, fast)

    one = lambda k: over(rig, m[k].act(u % 1.0 * m[k].long, Act), k, u % 1.0, u % 1.0 * m[k].long) if rig.who in OVER else dressed(m[k].act(u % 1.0 * m[k].long, Act), GO[rig.who](rig, u % 1.0, float(k == "Run")), m[k]) if rig.who in GO else m[k].act(u % 1.0 * m[k].long, Act)
    return one("Run" if fast else "Walk") if fast in (0, 1) else mixed(one("Walk"), one("Run"), fast)
