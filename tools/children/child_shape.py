"""The shape of a town child from MakeHuman's free data (mpfb2, CC0), as plain arrays (docs/design/town-children.md).

There is no child's body in here, at any step: `load` leaves out everything between the neck, the arms and the shins the moment
the file is read, before any shape is worked out, and gives back head, neck, arms, hands and shins only. What is worn is made
from MakeHuman's plain helper suit (`helper-tights`), a featureless stand-in, and is part of the one mesh: nothing comes off.
Only MakeHuman's "baby" and "child" shapes are used, never "young"."""
import gzip
import json
import os

import numpy as np

# What of the skin is ever looked at: these bones' parts, and only from this share of the bone's weight on.
SHOWN = ("head", "neck_01", "upperarm", "lowerarm", "hand", "index", "middle", "ring", "pinky", "thumb", "calf")
NEVER = ("spine", "pelvis", "thigh", "clavicle", "foot", "ball")
SUIT = (15328, 18002)
EYES = ("helper-l-eye", "helper-r-eye")
LASHES = ("helper-l-eyelashes-1", "helper-r-eyelashes-1", "helper-l-eyelashes-2", "helper-r-eyelashes-2")


def turn(v):
    """MakeHuman's decimetres (y up, facing +z) to metres, z up, facing -y."""
    return np.stack([v[..., 0], -v[..., 2], v[..., 1]], -1) * 0.1


def load(data):
    """Points, uvs, the faces by part {part: [(points, uvs), ...]}, the joints' points, the weights and which points are used.
    The body part has only what is SHOWN."""
    weights = json.load(open(os.path.join(data, "rigs/standard/weights.game_engine.json")))["weights"]
    points, uvs, groups, name = [], [], {}, None
    for line in open(os.path.join(data, "3dobjs/base.obj")):
        w = line.split()
        if not w:
            continue
        if w[0] == "v":
            points.append([float(x) for x in w[1:4]])
        elif w[0] == "vt":
            uvs.append([float(x) for x in w[1:3]])
        elif w[0] == "g":
            name = w[1]
        elif w[0] == "f" and (name in EYES + LASHES + ("body", "helper-tights") or name.startswith("joint-")):
            ids = [[int(i) - 1 for i in t.split("/")[:2]] for t in w[1:]]
            groups.setdefault(name, []).append(([i[0] for i in ids], [i[1] for i in ids]))
    count = len(points)
    shown, never = np.zeros(count), np.zeros(count)
    for bone, rows in weights.items():
        into = shown if bone.startswith(SHOWN) else never if bone.startswith(NEVER) else None
        if into is not None:
            for i, w in rows:
                into[i] += w * (2.5 if bone == "neck_01" else 1.0)  # a little further down, under the collar
    ok = shown > never
    groups["body"] = [f for f in groups["body"] if all(ok[i] for i in f[0])]
    # The points of what was left out go too: nothing after this line knows they were there.
    kept = np.zeros(count, bool)
    for faces in groups.values():
        for ids, _ in faces:
            kept[ids] = True
    points = np.array(points)
    points[~kept] = 0.0
    joints = {g[6:]: sorted({i for f in faces for i in f[0]}) for g, faces in groups.items() if g.startswith("joint-")}
    parts = {g: faces for g, faces in groups.items() if not g.startswith("joint-")}
    return points, np.array(uvs), parts, joints, weights, kept


def target(data, name, count):
    out = np.zeros((count, 3))
    path = os.path.join(data, "targets", name + ".target.gz")
    for line in gzip.open(path, "rt"):
        w = line.split()
        if len(w) == 4 and w[0][0] != "#":
            out[int(w[0])] = [float(x) for x in w[1:]]
    return out


def shape(data, points, kept, who):
    """The points of a child of `years` (4 to 10): MakeHuman's own ages, between its one-year-old and its ten-year-old."""
    years = who["years"]
    assert 4 <= years <= 10
    child = (years - 1) / 9.0
    sex = "female" if who["girl"] else "male"
    n = len(points)
    out = points.copy()
    for age, a in (("baby", 1 - child), ("child", child)):
        for race, r in who["race"].items():
            out += a * r * target(data, f"macrodetails/{race}-{sex}-{age}", n)
        for weight, w in (("averageweight", 1 - abs(who["build"])), ("maxweight" if who["build"] > 0 else "minweight", abs(who["build"]))):
            if w > 0:
                out += a * w * target(data, f"macrodetails/universal-{sex}-{age}-averagemuscle-{weight}", n)
    for name, w in who.get("face", {}).items():
        out += w * target(data, name, n)
    out[~kept] = 0.0
    return out
