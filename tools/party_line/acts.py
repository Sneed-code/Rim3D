"""What the Guess does with its body besides running: its blows, the leap, being hit, calling, dying. Each act is a function of the
seconds into it and gives (pose, extra, own) for stride.Runner; the feet it doesn't name stay where they stand.

A blow is over in half a second and starts from whatever the body was doing: no hand goes back to a guard first, the hand that
struck comes down as the next step."""
import math

import numpy as np

from stride import LEGS, alive, blend, ease, lips, reach_neck, rot

HOME = {}


def home(rig):
    if not HOME:
        for leg in LEGS:
            HOME[leg] = rig.head[rig.at[leg + "_Hand"]].copy()
    return HOME


def body(shift=(0, 0, 0), pitch=0.0, yaw=0.0, roll=0.0):
    """`shift`: ahead, to its left, up. Nose up, to its left, leaning on its left."""
    return rot("Z", yaw) @ rot("X", -pitch) @ rot("Y", roll), np.array((shift[1], -shift[0], shift[2]), float)


def rake(rig, t, side, clock=0.0, dt=1.0):
    """One long hand comes over the top and down through what stands before it. Lands at 0.15 s, 0.46 s long."""
    t = t / dt
    k = 1 if side == "L" else -1
    leg = "Front" + side
    h = home(rig)[leg]
    R, T = alive(rig, clock)
    path = ease([[0, h], [0.045, h + (k * 0.22, 0.10, 0.75)], [0.095, (k * 0.74, -0.42, 2.10)], [0.15, (k * 0.16, -1.86, 1.34)], [0.195, (-k * 0.34, -1.62, 0.66)], [0.27, (-k * 0.10, -1.22, 0.40)], [0.46, h]], t)
    much = float(ease([[0, 0], [0.05, 1], [0.30, 1], [0.46, 0]], t))
    # The palm leads: back over the wrist as it goes up, whipped through at the end.
    lie = float(ease([[0, 0], [0.095, -62], [0.15, 38], [0.20, 74], [0.30, 30], [0.46, 0]], t))
    turn = float(ease([[0, 0], [0.095, 30], [0.17, -34], [0.46, 0]], t)) * k
    grip = float(ease([[0, 0], [0.08, -0.7], [0.14, -0.35], [0.175, 1.15], [0.30, 0.7], [0.46, 0]], t))
    own = {leg: (much, path, rot("Z", turn) @ rot("X", lie), grip)}
    way = float(ease([[0, 0], [0.095, 1], [0.165, -1], [0.27, -0.55], [0.46, 0]], t))
    extra = body((float(ease([[0, 0], [0.085, -0.16], [0.16, 0.42], [0.25, 0.34], [0.46, 0]], t)), 0, float(ease([[0, 0], [0.09, 0.06], [0.17, -0.20], [0.46, 0]], t))),
                 float(ease([[0, 0], [0.09, 13], [0.165, -13], [0.46, 0]], t)), -way * 17 * k, way * 9 * k)
    a = rig.at
    R[a["Chest1"]] = rot("Z", -way * 9 * k) @ R[a["Chest1"]]
    R[a["Hind1"]] = rot("Z", way * 11 * k) @ R[a["Hind1"]]
    reach_neck(rig, R, float(ease([[0, 0], [0.09, -16], [0.17, 20], [0.46, 0]], t)), 0, way * 16 * k)
    if k > 0:                                             # the fifth arm gets out of its way
        R[a["Fifth_Upper"]] = rot("Z", -30 * much) @ R[a["Fifth_Upper"]]
    lips(rig, T, float(ease([[0, 0.1], [0.10, 0.55], [0.16, 0.05], [0.25, 0.5], [0.46, 0.1]], t)))
    return (R, T), extra, own


def bite(rig, t, clock=0.0):
    """The neck throws the ear out, open, and it shuts on what it hears. Lands at 0.13 s, 0.42 s long."""
    R, T = alive(rig, clock)
    out = float(ease([[0, 0], [0.065, -34], [0.13, 66], [0.17, 70], [0.25, 40], [0.42, 0]], t))
    reach_neck(rig, R, out, 0, float(ease([[0, 0], [0.15, 0], [0.19, 14], [0.23, -13], [0.28, 7], [0.42, 0]], t)), 1.22)
    R[rig.at["Ear"]] = rot("Y", float(ease([[0, 0], [0.13, -18], [0.19, 24], [0.24, -20], [0.42, 0]], t))) @ R[rig.at["Ear"]]
    lips(rig, T, float(ease([[0, 0.1], [0.07, 0.8], [0.115, 1.25], [0.14, -0.45], [0.24, -0.35], [0.42, 0.1]], t)), float(ease([[0, 0], [0.11, 1], [0.14, 0.4], [0.42, 0]], t)))
    extra = body((float(ease([[0, 0], [0.06, -0.14], [0.13, 0.44], [0.20, 0.40], [0.42, 0]], t)), 0, float(ease([[0, 0], [0.06, -0.08], [0.13, 0.03], [0.42, 0]], t))),
                 float(ease([[0, 0], [0.06, 9], [0.13, -15], [0.42, 0]], t)))
    # The fifth arm swings the receiver out of the way.
    much = float(ease([[0, 0], [0.09, 1], [0.24, 1], [0.42, 0]], t))
    R[rig.at["Fifth_Upper"]] = rot("Z", 58 * much) @ R[rig.at["Fifth_Upper"]]
    return (R, T), extra, {}


def leap(rig, t, long, clock=0.0):
    """In the air: `long` seconds from the push of its hind hands to its front hands on the prey."""
    s = t / long
    h = home(rig)
    R, T = alive(rig, clock)
    own = {}
    for k, side in ((1, "L"), (-1, "R")):
        a = ease([[0, h["Front" + side]], [0.25, (k * 0.80, -0.75, 1.70)], [0.62, (k * 0.66, -1.75, 2.05)], [1, (k * 0.26, -1.92, 1.30)]], s)
        own["Front" + side] = (float(ease([[0, 0], [0.22, 1]], s)), a, rot("Z", -12 * k) @ rot("X", float(ease([[0, 0], [0.5, -58], [1, 22]], s))), float(ease([[0, 0], [0.4, -0.9], [0.9, -0.6], [1, 0.6]], s)))
        b = ease([[0, h["Back" + side] + (0, 0.35, 0.02)], [0.45, (k * 0.52, 1.75, 0.95)], [0.75, (k * 0.72, 1.05, 0.95)], [1, h["Back" + side] + (0, -0.40, 0.05)]], s)
        own["Back" + side] = (1.0, b, rot("X", float(ease([[0, 10], [0.45, 95], [0.8, 40], [1, 0]], s))), float(ease([[0, 0], [0.4, 0.8], [0.8, -0.8], [1, 0]], s)))
    reach_neck(rig, R, float(ease([[0, 0], [0.4, 30], [1, 12]], s)), 0)
    lips(rig, T, float(ease([[0, 0.2], [0.6, 1.1], [1, 0.9]], s)))
    return (R, T), body((0, 0, 0), float(ease([[0, 5], [0.3, 13], [0.75, -4], [1, -10]], s))), own


def hit(rig, t, clock=0.0, side=1):
    """Struck: the whole body snaps away and is back before you have lowered your arm. 0.32 s."""
    R, T = alive(rig, clock)
    k = float(ease([[0, 0], [0.035, 1], [0.09, 0.8], [0.17, -0.22], [0.32, 0]], t))
    reach_neck(rig, R, -36 * k, 0, 22 * k * side)
    R[rig.at["Chest1"]] = rot("Z", 12 * k * side) @ R[rig.at["Chest1"]]
    R[rig.at["Hind1"]] = rot("Z", -13 * k * side) @ R[rig.at["Hind1"]]
    lips(rig, T, 0.1 + 0.8 * max(k, 0))
    return (R, T), body((-0.24 * k, 0.12 * k * side, -0.15 * k), 8 * k, 9 * k * side, -8 * k * side), {}


def call(rig, t, clock=0.0):
    """It has found someone: up on its hind hands, front hands wide, and it holds the receiver out to you. 1.5 s."""
    R, T = alive(rig, clock, 0.0)
    k = float(ease([[0, 0], [0.13, 1.12], [0.22, 1], [1.22, 1], [1.38, 0], [1.5, 0]], t))
    h = home(rig)
    own = {}
    shake = lambda q: math.sin(t * 71 + q) * 0.5 + math.sin(t * 113 + 2 * q) * 0.5
    for s, side in ((1, "L"), (-1, "R")):
        own["Front" + side] = (min(1.0, max(0.0, k * 1.6)), h["Front" + side] + (np.array((s * 1.12, -0.42, 2.02 if s > 0 else 1.75)) - h["Front" + side]) * k + 0.012 * np.array((shake(s), shake(3), shake(s + 5))) * k,
                               rot("Y", -34 * s * k) @ rot("X", -72 * k), -0.9 * k + 0.12 * shake(s * 4) * k)
    reach_neck(rig, R, 24 * k, 26 * k)
    R[rig.at["Ear"]] = rot("Y", 2.6 * shake(9) * k) @ R[rig.at["Ear"]]
    R[rig.at["Fifth_Upper"]] = rot("Z", 30 * k) @ rot("X", 24 * k) @ R[rig.at["Fifth_Upper"]]
    R[rig.at["Fifth_Mid"]] = rot("X", 58 * k) @ R[rig.at["Fifth_Mid"]]
    R[rig.at["Fifth_Fore"]] = rot("X", 30 * k) @ R[rig.at["Fifth_Fore"]]
    lips(rig, T, 0.1 + (0.95 + 0.2 * shake(2)) * k)
    return (R, T), body((-0.18 * k, 0, 0.16 * k), 27 * k), own


def die(rig, t, clock=0.0):
    """Every string let go at once: it drops on its side and its arms draw in as a spider's do; fingers go on for a while. 2.2 s."""
    R, T = alive(rig, 0.0, 0.0, 0.0)
    h = home(rig)
    down = float(ease([[0, 0], [0.11, 0.03], [0.38, 1], [0.45, 0.965], [0.51, 1], [2.2, 1]], t))
    roll = float(ease([[0, 0], [0.12, -7], [0.47, 80], [0.55, 73], [0.65, 76], [2.2, 76]], t))
    fold = float(ease([[0, 0], [0.04, 0], [0.42, 1], [2.2, 1]], t))
    own = {}
    ends = {"FrontL": (0.02, -0.72, 1.02), "FrontR": (-0.58, -0.62, 1.20), "BackL": (0.02, 0.50, 0.92), "BackR": (-0.66, 0.42, 1.30)}      # against its belly
    for i, leg in enumerate(LEGS):
        late = float(ease([[0, 0], [0.14 + 0.04 * i, 0.0], [0.60 + 0.10 * i, 1], [2.2, 1]], t))
        beat = max(0.0, math.sin(t * (17 + 2 * i) + i * 1.9)) ** 5 * max(0.0, 1 - abs(t - 1.15) / 0.55)
        way = np.array((-0.30, 0.10 if "Back" in leg else -0.25, 0.10)) * 4 * late * (1 - late)
        own[leg] = (float(ease([[0, 0], [0.08 + 0.04 * i, 0], [0.30 + 0.05 * i, 1]], t)), h[leg] * (1 - late) + np.array(ends[leg]) * late + way + (-0.05 * beat, 0, 0),
                    rot("X", (70 if "Front" in leg else -40) * late), 1.25 * late + 0.5 * beat - 0.5 * float(ease([[0, 0], [0.12, 1], [0.3, 0]], t)))
    reach_neck(rig, R, 34 * down, 10 * down, -16 * down, 0.35)
    R[rig.at["Neck1"]] = rot("Y", 10 * down) @ R[rig.at["Neck1"]]
    lips(rig, T, float(ease([[0, 0.1], [0.12, 1.1], [0.5, 0.7], [2.2, 0.45]], t)))
    # What is on the side it falls on folds under its belly, not into the ground.
    for b, d in (("FrontL_Upper", 92), ("BackL_Upper", 92), ("Fifth_Upper", 92), ("Fifth_Mid", -150), ("FrontR_Upper", -35), ("BackR_Upper", -35)):
        R[rig.at[b]] = rot("Y", d * fold) @ R[rig.at[b]]
    return (R, T), body((0.05 * down, 0.06 * down, -1.268 * down), -14 * down, 6 * down, roll), own


def onto(own, own2, k):
    """Between two sets of hands a blow has taken."""
    out = {}
    for leg in set(own) | set(own2):
        a, b = own.get(leg), own2.get(leg)
        if a is None or b is None:
            m, p, h, g = a or b
            out[leg] = (m * ((1 - k) if b is None else k), p, h, g)
        else:
            out[leg] = (a[0] * (1 - k) + b[0] * k, a[1] * (1 - k) + b[1] * k, blend(a[2], b[2], k), a[3] * (1 - k) + b[3] * k)
    return out
