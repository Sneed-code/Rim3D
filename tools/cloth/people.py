"""Dressed people for the cloth pictures (docs/design/cloth.md): the preview bodies of tools/mocap/pair, their clothes moved by the game's own
rule (`cloth --people`) and torn and worn by its own surface text (`cloth --damage`). Plain Python; tools/cloth/people_film.py draws it."""
import importlib.util
import json
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "../mocap/pair"))
from body import BONES, PAR  # noqa: E402

TOOL = os.environ.get("CLOTH_TOOL", os.path.join(HERE, "../../build/cloth"))
WORK = os.environ.get("CLOTH_WORK", "/tmp/cloth_people")
IX = {n: i for i, n in enumerate(BONES)}
ARMS, LEGS = ("upperarm", "lowerarm"), ("thigh", "calf")


BODY_POINTS = 13378  # MakeHuman's own body; past them its helpers


def clipping():
    """tools/clipping/rule.py (tools/mocap/pair has a rule.py of its own)."""
    if "clipping_rule" not in sys.modules:
        spec = importlib.util.spec_from_file_location("clipping_rule", os.path.join(HERE, "../clipping/rule.py"))
        sys.modules["clipping_rule"] = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(sys.modules["clipping_rule"])
    return sys.modules["clipping_rule"]


def garments(body):
    """Which of its parts are cloth (not shoes)."""
    return [i for i, p in enumerate(body["parts"]) if "/clothes/" in p.get("dir", "") and "shoes" not in p["name"]]


def rest(body):
    """The body as ClothWorn.h's WornBody."""
    head = body["head"]
    limbs = [[head[IX[a + s]].tolist(), head[IX[b + s]].tolist()] for a, b in (("upperarm_", "hand_"), ("thigh_", "foot_")) for s in "lr"]
    part = []
    for n in BONES:
        base, _, side = n.rpartition("_")
        off = "lr".find(side) if side else -1
        if base in ARMS:
            part.append(off)
        elif base in LEGS:
            part.append(2 + off)
        elif n.startswith(("spine", "pelvis", "clavicle", "breast")) or n in ("neck_01", "belly"):
            part.append(4)
        else:
            part.append(-1)
    toe = head[IX["ball_l"]] - head[IX["foot_l"]]
    front = np.array([0.0, np.sign(toe[1]), 0.0])
    return dict(hips=float(head[IX["pelvis"]][2]), front=front.tolist(), limbs=limbs, part=part)


def points(part):
    """A garment's points with their four strongest bones."""
    w = part["W"]
    best = np.argsort(-w, axis=1)[:, :4]
    share = np.take_along_axis(w, best, 1)
    return np.concatenate([part["v"], best, share], 1).astype("f4")


def ways(body, frames):
    """Every bone's way from the unworn place to the world, for each (D, X)."""
    out = np.zeros((len(frames), len(BONES), 12), "f4")
    for f, (turn, at) in enumerate(frames):
        out[f, :, :9] = np.transpose(turn, (0, 2, 1)).reshape(-1, 9)
        out[f, :, 9:] = at - np.einsum("nij,nj->ni", turn, body["head"])
    return out


def solid(body):
    """As the game measures it: the whole skin and none of what it wears (the preview's skin has no faces under clothes)."""
    bare = next(p for p in body["parts"] if p["name"] == "skin")
    return clipping().person(dict(body, parts=[dict(bare, f=np.arange(BODY_POINTS))]))


def move(people, fps=30, name="scene", **scene):
    """people: [(body, [(D, X), ...])]. Gives for each person {part: (frames x points x 3 of how far each point moves, frames x points of how
    high its wrinkles stand)}, and says the cost. A part's "watch" is a finer set of its points to ask for instead (people_film.fine)."""
    Solid = clipping().Solid
    os.makedirs(WORK, exist_ok=True)
    said, sizes = [], []
    for k, (body, frames) in enumerate(people):
        tubes_ = solid(body)
        tubes = np.array([tubes_.tubes(Solid.pose(d, x)) for d, x in frames], "f4")
        ways(body, frames).tofile(f"{WORK}/{name}_{k}.ways")
        tubes.tofile(f"{WORK}/{name}_{k}.tubes")
        worn = []
        for i in garments(body):
            p = body["parts"][i]
            points(p).tofile(f"{WORK}/{name}_{k}_{i}.points")
            watch = p.get("watch", p["v"]).astype("f4")
            watch.tofile(f"{WORK}/{name}_{k}_{i}.watch")
            worn.append(dict(name=p["name"], points=f"{WORK}/{name}_{k}_{i}.points", watch=f"{WORK}/{name}_{k}_{i}.watch", tear=p.get("tear", 1), **({"fabric": p["fabric"]} if "fabric" in p else {})))
            sizes.append((k, i, len(watch)))
        said.append(dict(bones=f"{WORK}/{name}_{k}.ways", tubes=f"{WORK}/{name}_{k}.tubes", body=rest(body), garments=worn))
    count = len(people[0][1])
    json.dump(dict(frames=count, fps=fps, people=said, **scene), open(f"{WORK}/{name}.json", "w"))
    subprocess.check_call([TOOL, "--people", f"{WORK}/{name}.json", f"{WORK}/{name}.bin"])
    all_ = np.fromfile(f"{WORK}/{name}.bin", "f4").reshape(count, -1)
    out, base = [{} for _ in people], 0
    for k, i, size in sizes:
        out[k][i] = all_[:, base:base + 3 * size].reshape(count, size, 3), all_[:, base + 3 * size:base + 4 * size]
        base += 4 * size
    return out


def rest_map(part, size):
    """The unworn place of every pixel of a garment's picture (x 999: none)."""
    out = np.full((size, size, 3), 999.0, "f4")
    f, uv = part["f"], part["tc"]
    tri = [(q[[0, 1, 2]], t[[0, 1, 2]]) for q, t in zip(f, part["uv"])] + [(q[[0, 2, 3]], t[[0, 2, 3]]) for q, t in zip(f, part["uv"]) if q[3] != q[0]]
    for q, t in tri:
        a = uv[t] * size
        lo, hi = np.floor(a.min(0) - 1.5).astype(int), np.ceil(a.max(0) + 1.5).astype(int)
        lo, hi = np.maximum(lo, 0), np.minimum(hi, size)
        if (hi <= lo).any():
            continue
        x, y = np.meshgrid(np.arange(lo[0], hi[0]) + 0.5, np.arange(lo[1], hi[1]) + 0.5)
        d = np.linalg.det(np.stack([a[1] - a[0], a[2] - a[0]]))
        if abs(d) < 1e-9:
            continue
        u = ((x - a[0, 0]) * (a[2, 1] - a[0, 1]) - (y - a[0, 1]) * (a[2, 0] - a[0, 0])) / d
        v = ((a[1, 0] - a[0, 0]) * (y - a[0, 1]) - (a[1, 1] - a[0, 1]) * (x - a[0, 0])) / d
        e = 1.5 / max(np.sqrt(abs(d)), 1.0)
        on = (u > -e) & (v > -e) & (u + v < 1 + e)
        p = part["v"][q[0]] + u[on][:, None] * (part["v"][q[1]] - part["v"][q[0]]) + v[on][:, None] * (part["v"][q[2]] - part["v"][q[0]])
        at = out[lo[1]:hi[1], lo[0]:hi[0]]
        at[on] = p
    return out


def damage(body, i, picture, marks, wear=0.0, seed=1, tear=1, name="damage"):
    """picture: rows bottom first, x 3 bytes. marks: [kind, place, size, seed(, x, y, z)]. Gives the picture torn and worn."""
    size = picture.shape[0]
    part = body["parts"][i]
    key = f"{WORK}/{part['name']}_{size}.rest"
    os.makedirs(WORK, exist_ok=True)
    rest_map(part, size).tofile(key)
    base = (np.arange(256, dtype="f4") / 255.0) ** 2.2
    base[picture].tofile(f"{WORK}/{name}.base")
    points(part).tofile(f"{WORK}/{name}.points")
    json.dump(dict(rest=key, base=f"{WORK}/{name}.base", points=f"{WORK}/{name}.points", body=rest(body), marks=marks, wear=wear, seed=seed, tear=tear, pixel=0.0006),
              open(f"{WORK}/{name}.json", "w"))
    subprocess.check_call([TOOL, "--damage", f"{WORK}/{name}.json", f"{WORK}/{name}.out"])
    made = np.fromfile(f"{WORK}/{name}.out", "f4").reshape(picture.shape)
    return (np.clip(made, 0, 1) ** (1 / 2.2) * 255 + 0.5).astype("u1")
