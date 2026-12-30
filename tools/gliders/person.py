"""A dressed person hanging from a glider's bar, for film.py: MakeHuman's CC0 body and clothes (tools/mocap/pair/setup.sh)."""
import os
import sys

import bpy
import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../mocap/pair"))
from body import BONES, body  # noqa: E402
from pose import I, frame, fk, skin  # noqa: E402
import rend  # noqa: E402

BAR = 0.25  # half the distance between the hands
KNUCKLES = np.array([0.0, 0.033, 0.026])  # over the bar's back edge; the bar runs along x at 0, about 4 cm thick


def turn(axis, degrees):
    x, y, z = np.array(axis, float) / np.linalg.norm(axis)
    a = np.radians(degrees)
    k = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
    return np.eye(3) + np.sin(a) * k + (1 - np.cos(a)) * k @ k


def hanging(b):
    """World turns of the bones and places of the joints: arms up to the bar by reach, legs trailing."""
    head = b["head"]
    d = [np.eye(3) for _ in BONES]
    lean = turn((1, 0, 0), 9)
    for n in ("pelvis", "spine_01", "spine_02", "spine_03"):
        d[I[n]] = lean
    d[I["neck_01"]], d[I["head"]] = turn((1, 0, 0), 2), turn((1, 0, 0), -4)
    for s, sign, thigh, calf in (("l", 1, 14, 44), ("r", -1, 3, 24)):
        d[I["thigh_" + s]] = turn((0, 1, 0), 3 * sign) @ turn((1, 0, 0), thigh)
        d[I["calf_" + s]] = turn((1, 0, 0), calf)
        d[I["foot_" + s]] = d[I["ball_" + s]] = turn((1, 0, 0), calf + 28)
        d[I["clavicle_" + s]] = lean @ turn((0, 1, 0), -24 * sign)
    x = fk(b, np.array(d), np.zeros(3))
    upper = np.linalg.norm(head[I["lowerarm_l"]] - head[I["upperarm_l"]])
    lower = np.linalg.norm(head[I["hand_l"]] - head[I["lowerarm_l"]])
    palm = np.linalg.norm(head[I["middle_01_l"]] - head[I["hand_l"]])
    up = np.array([0, -0.16, 1.0]) / np.hypot(1, 0.16)
    wrist = KNUCKLES - up * palm
    shoulder = x[I["upperarm_l"]]
    # hang low enough that the arms are nearly, not quite, straight
    side, back = BAR - shoulder[0], 0.07
    drop = np.sqrt(((upper + lower) * 0.955) ** 2 - side ** 2 - back ** 2)
    hip = np.array([0, wrist[1] + back - shoulder[1], wrist[2] - drop - shoulder[2]])
    x = fk(b, np.array(d), hip)
    for s, sign in (("l", 1), ("r", -1)):
        a, w = x[I["upperarm_" + s]], wrist + [BAR * sign, 0, 0]
        reach = w - a
        far = np.linalg.norm(reach)
        along = (upper ** 2 - lower ** 2 + far ** 2) / (2 * far)
        out = np.array([sign * 1.0, -0.35, 0])
        out -= reach * (out @ reach) / far ** 2
        out /= np.linalg.norm(out)
        elbow = a + reach / far * along + out * np.sqrt(max(0, upper ** 2 - along ** 2))
        rest = [head[I[n + s]] for n in ("upperarm_", "lowerarm_", "hand_")]
        # the elbow's hinge is across the arm: the back of the arm looks outwards when it is up
        behind = np.array([0, 1.0, 0])
        d[I["upperarm_" + s]] = frame(elbow - a, out, 0) @ frame(rest[1] - rest[0], behind, 0).T
        d[I["lowerarm_" + s]] = frame(w - elbow, out, 0) @ frame(rest[2] - rest[1], behind, 0).T
        knuckles = head[I["index_01_" + s]] - head[I["pinky_01_" + s]]
        hand = frame(up, np.array([-sign * 1.0, 0, 0]), 0) @ frame(head[I["middle_01_" + s]] - rest[2], knuckles, 0).T
        d[I["hand_" + s]] = hand
        across = np.array([-sign * 1.0, 0, 0])

        def point(bone, to):
            n = I[bone + "_" + s]
            after = bone[:-1] + str(int(bone[-1]) + 1) + "_" + s
            tip = head[I[after]] if after in I else b["tail"][n]
            d[n] = frame(np.array(to, float), across, 0) @ frame(tip - head[n], knuckles, 0).T

        # fingers over the bar, down its front and back under it; the thumb under the bar from behind
        for f in ("index", "middle", "ring", "pinky"):
            for j, bend in ((1, 42), (2, 110), (3, 188)):
                point(f"{f}_0{j}", turn((1, 0, 0), bend) @ [0, 0, 1])
        for j, to in ((1, (-0.75 * sign, -0.25, 0.75)), (2, (-0.45 * sign, -0.95, 0.12)), (3, (-0.1 * sign, -0.9, 0.35))):
            point(f"thumb_0{j}", to)
    return np.array(d), fk(b, np.array(d), hip)


def add(scene):
    rend.sc = scene
    b = body(h=0.97, clothes=("male_casualsuit01",), shoes="shoes01", hair="short04",
             skin="young_lightskinned_male_diffuse2.png",
             gender=0.95, muscle=0.62, weight=0.45, height=0.5, prop=0.75, cup=0.5)
    f = rend.Fig(b)
    d, x = hanging(b)
    f.set(d, x)
    return f
