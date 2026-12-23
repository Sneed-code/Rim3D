"""Cuts real motion capture into the short takes that are laid over the flight pose (docs/design/flight.md "The body").

    python3 tools/harpy/flight_clips.py <folder with the BVH files>     writes data/defs/FlightClips/FlightClips.json

The captures are CMU's (mocap.cs.cmu.edu, free for any use), as BVH: github.com/una-dinosauria/cmu-mocap, data/<subject>/.
A take holds, for each bone, how it is turned against its parent, away from how the pawn stands at rest: a rotation vector in
degrees, in the body's own frame (x to its left, y behind it, z up). Second 0 is the blow.
"""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(os.path.dirname(os.path.dirname(HERE)), "data", "defs", "FlightClips", "FlightClips.json")
RATE = 30
SOURCE = {"pelvis": "Hips", "spine_01": "LowerBack", "spine_02": "Spine", "spine_03": "Spine1", "neck_01": "Neck", "head": "Head",
          "clavicle_l": "LeftShoulder", "upperarm_l": "LeftArm", "lowerarm_l": "LeftForeArm", "hand_l": "LeftHand",
          "clavicle_r": "RightShoulder", "upperarm_r": "RightArm", "lowerarm_r": "RightForeArm", "hand_r": "RightHand",
          "thigh_l": "LeftUpLeg", "calf_l": "LeftLeg", "foot_l": "LeftFoot", "ball_l": "LeftToeBase",
          "thigh_r": "RightUpLeg", "calf_r": "RightLeg", "foot_r": "RightFoot", "ball_r": "RightToeBase"}
PARENT = {"spine_01": "pelvis", "spine_02": "spine_01", "spine_03": "spine_02", "neck_01": "spine_03", "head": "neck_01"}
for _s in ("_l", "_r"):
    PARENT.update({"clavicle" + _s: "spine_03", "upperarm" + _s: "clavicle" + _s, "lowerarm" + _s: "upperarm" + _s, "hand" + _s: "lowerarm" + _s,
                   "thigh" + _s: "pelvis", "calf" + _s: "thigh" + _s, "foot" + _s: "calf" + _s, "ball" + _s: "foot" + _s})
# Which way each limb bone points on the pawn at rest (left side; metres between its joints in the creator's bodies).
REST = {"upperarm": (0.1543, -0.0037, -0.1683), "lowerarm": (0.1074, -0.1309, -0.1177), "thigh": (0.0387, -0.0305, -0.3448), "calf": (0.0289, 0.0198, -0.3847)}
CHILD = {"upperarm": "lowerarm", "lowerarm": "hand", "thigh": "calf", "calf": "foot"}
# name: (what it is, the frames of its blow: which bones come from which capture, first second, last second)
LEFT_LEG = ["thigh_l", "calf_l", "foot_l", "ball_l"]
TAKES = {
    "Flight_Kick": ("A karate front kick with each leg (CMU 135_04): the feet in a talon strike or a grab", "135_04", 378, {"135_04": (585, LEFT_LEG)}, -0.6, 0.6),
    "Flight_Blow": ("A sword swung from behind and thrust home (CMU 02_08): the weapon hand and back in a sweeping blow", "02_08", 841, {}, -0.8, 0.7),
}


def about(axis, deg):
    c, s = np.cos(np.radians(deg)), np.sin(np.radians(deg))
    o = np.zeros(deg.shape + (3, 3))
    i = "XYZ".index(axis)
    j, k = (i + 1) % 3, (i + 2) % 3
    o[..., i, i], o[..., j, j], o[..., k, k], o[..., j, k], o[..., k, j] = 1, c, c, -s, s
    return o


def read(path):
    """Every joint's turn and place in every frame, z up."""
    head, motion = open(path, encoding="utf-8").read().split("MOTION")
    joints, stack = [], []
    for line in head.split("\n"):
        w = line.split()
        if not w:
            continue
        if w[0] in ("ROOT", "JOINT", "End"):
            joints.append(dict(name=None if w[0] == "End" else w[1], parent=stack[-1] if stack else None, ch=[]))
            stack.append(len(joints) - 1)
        elif w[0] == "OFFSET":
            joints[stack[-1]]["off"] = np.array(w[1:], float)
        elif w[0] == "CHANNELS":
            joints[stack[-1]]["ch"] = w[2:]
        elif w[0] == "}":
            stack.pop()
    data = np.array([[float(x) for x in line.split()] for line in motion.strip().split("\n")[2:]])
    up = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], float)
    turns, places, c = [], [], 0
    for j in joints:
        r, t = np.tile(np.eye(3), (len(data), 1, 1)), np.tile(j["off"], (len(data), 1))
        for ch in j["ch"]:
            if "pos" in ch:
                t[:, "XYZ".index(ch[0])] += data[:, c]
            else:
                r = r @ about(ch[0], data[:, c])
            c += 1
        if j["parent"] is not None:
            t = places[j["parent"]] + np.einsum("fij,fj->fi", turns[j["parent"]], t)
            r = turns[j["parent"]] @ r
        turns.append(r)
        places.append(t)
    at = {j["name"]: i for i, j in enumerate(joints) if j["name"]}
    return {b: up @ turns[at[n]] @ up.T for b, n in SOURCE.items()}, {b: places[at[n]] @ up.T for b, n in SOURCE.items()}


def swing(a, b):
    a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
    v = np.cross(a, b)
    k = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + k + k @ k / (1 + a @ b)


def across(p, f):
    x = p["thigh_l"][f] - p["thigh_r"][f]
    return np.degrees(np.arctan2(x[1], x[0]))


def turned(path, blow, first, last):
    """Each bone's turn against its parent from the pawn at rest, over the take's frames."""
    r, p = read(path)
    frames = np.clip(blow + np.round(np.arange(round(first * RATE), round(last * RATE) + 1) * 120 / RATE).astype(int), 1, len(p["pelvis"]) - 1)
    # The first frame is the capture's own rest pose, arms out.
    square0, square = about("Z", np.array(-across(p, 0))), about("Z", np.array(-across(p, blow)))
    world = {}
    for b in SOURCE:
        d = square @ r[b][frames] @ r[b][0].T @ square0.T
        kind, side = b[:-2], b[-2:]
        if kind in REST:
            mine = np.array(REST[kind]) * (1 if side == "_l" else -1, 1, 1)
            d = d @ swing(mine, square0 @ (p[CHILD[kind] + side][0] - p[b][0]))
        world[b] = d
    return {b: d if b not in PARENT else np.swapaxes(world[PARENT[b]], 1, 2) @ d for b, d in world.items()}


def vectors(m):
    """Rotation vectors in degrees, no jumps from one frame to the next."""
    out = []
    for r in m:
        a = np.arccos(np.clip((np.trace(r) - 1) / 2, -1, 1))
        v = np.array([r[2, 1] - r[1, 2], r[0, 2] - r[2, 0], r[1, 0] - r[0, 1]])
        n = np.linalg.norm(v)
        v = v / n * np.degrees(a) if n > 1e-9 else np.zeros(3)
        if out and n > 1e-9:
            full = v / np.linalg.norm(v) * 360 if np.linalg.norm(v) > 1e-9 else v
            v = min((v, v - full, v + full), key=lambda q: np.linalg.norm(q - out[-1]))
        out.append(v)
    return np.array(out)


def main(folder):
    defs = []
    for name, (what, main_take, blow, others, first, last) in TAKES.items():
        bones = turned(os.path.join(folder, main_take + ".bvh"), blow, first, last)
        for take, (at, which) in others.items():
            more = turned(os.path.join(folder, take + ".bvh"), at, first, last)
            bones.update({b: more[b] for b in which})
        defs.append({"defName": name, "description": what, "rate": RATE, "from": first,
                     "bones": {b: [round(float(x), 1) for x in vectors(m).ravel()] for b, m in bones.items()}})
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("[\n")
        for i, d in enumerate(defs):
            f.write("  {\n    " + ",\n    ".join(f"{json.dumps(k)}: {json.dumps(d[k])}" for k in ("defName", "description", "rate", "from")) + ',\n    "bones": {\n')
            f.write(",\n".join(f"      {json.dumps(b)}: {json.dumps(v)}" for b, v in d["bones"].items()))
            f.write("\n    }\n  }" + ("," if i + 1 < len(defs) else "") + "\n")
        f.write("]\n")
    print("flight clips:", ", ".join(f"{d['defName']} {len(d['bones']['pelvis']) // 3} frames" for d in defs))


if __name__ == "__main__":
    main(sys.argv[1])
