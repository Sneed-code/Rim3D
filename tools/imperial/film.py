"""Short film of the ship's guns, played from what the sim's rules really did (film_dump.cpp).

    python3 film.py <scene.blend made with scene.py --save> <dump.json> <out folder> [--first 0 --last 9999] [--still]

One still of the whole view, then only the part of the picture that moves is drawn again for each frame (24 a second).
Muzzle fire, smoke, sparks and shells are laid on in film_fx.py from the places written to fx.json.
"""
import argparse
import json
import math
import os
import random
import sys

import bpy  # noqa: I001
from bpy_extras.object_utils import world_to_camera_view as to_view
from mathutils import Euler, Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import scene  # noqa: E402
import ship  # noqa: E402

FPS, STEPS = 24, 30

a = argparse.ArgumentParser()
a.add_argument("blend")
a.add_argument("dump")
a.add_argument("out")
a.add_argument("--first", type=int, default=0)
a.add_argument("--last", type=int, default=9999)
a.add_argument("--still", action="store_true")
a.add_argument("--every", type=int, default=2, help="guns and lamp light move every so many frames; loose parts and effects on all")
a = a.parse_args()
os.makedirs(a.out, exist_ok=True)
bpy.ops.wm.open_mainfile(filepath=a.blend)
sc = bpy.context.scene
r = sc.render
r.use_persistent_data = True
r.image_settings.file_format, r.image_settings.color_mode = "PNG", "RGB"
r.image_settings.compression = 15
cam = sc.camera
D = json.load(open(a.dump))
W, H = r.resolution_x, r.resolution_y
_, mounts, _ = ship.layout()
MOUNT = {tag: (n, m) for n, m, _, _, tag in mounts}
SHAPE = {n: {p: (None, piv, par) for p, (k, piv, par) in f().items()} for n, f in ship.GUNS.items()}
bpy.context.view_layer.update()


def screen(p):
    v = to_view(sc, cam, Vector(p))
    return v.x * W, (1 - v.y) * H, v.z


def corners(o):
    return [o.matrix_world @ Vector(c) for c in o.bound_box]


rng = random.Random(5)
# parts that come off: when, which objects, how they tumble (only looks: the sim says when and which)
FALL, POSE = [], {}
for i, s in enumerate(D["steps"]):
    for h in s["hits"]:
        if h["broke"]:
            p = D["parts"][h["part"]]
            if h["part"] < len(D["guns"]):
                obs = [o for o in sc.objects if o.name.split("|")[0] == D["guns"][h["part"]]]
            else:
                obs = [o for o in sc.objects if o.type == "MESH" and (o.matrix_world.translation - Vector(p["at"])).length < .02 and o.name.split(".")[0] == p["piece"]]
            v = Vector(h["way"]) * 1.5 + Vector((6.5, rng.uniform(-1.5, 1.5), 4.0))      # thrown clear of the ship's side
            FALL.append(dict(step=i, part=h["part"], obs=obs, mid=Vector(p["middle"]), v=v, spin=Vector((rng.uniform(-1, 1), 1.6, rng.uniform(-1, 1))), base={}))
            print("comes off:", p["piece"], len(obs), "objects at", round(i / STEPS, 2), "s")
LIGHTS = []
for _ in range(4):
    ld = bpy.data.lights.new("flash", "POINT")
    ld.color, ld.energy, ld.shadow_soft_size = (1, .62, .28), 0, .6
    lo = bpy.data.objects.new("flash", ld)
    sc.collection.objects.link(lo)
    LIGHTS.append(lo)

n = int(len(D["steps"]) / STEPS * FPS)
FX = {"w": W, "h": H, "fps": FPS, "frames": []}
SEEN = {t for t, (_, m) in MOUNT.items() if any(o.name.startswith(t + "|") for o in sc.objects)}


def pose(f, move=True):
    """Sets the scene to film frame f. Returns the boxes that may have changed (guns, loose parts) and the effects of this moment."""
    t = f / FPS * STEPS
    i, k = min(int(t), len(D["steps"]) - 1), t - int(t)
    s0, s1 = D["steps"][i]["pose"], D["steps"][min(i + 1, len(D["steps"]) - 1)]["pose"]
    off = {F["part"]: F for F in FALL if t >= F["step"]}
    boxes, loose = [], []
    for g, tag in enumerate(D["guns"]):
        if tag not in SEEN or g in off or not move:
            continue
        q = [u + (v - u) * k for u, v in zip(s0[g], s1[g])]
        if POSE.get(tag) and max(abs(u - v) for u, v in zip(q, POSE[tag])) < .02:
            continue
        POSE[tag] = q
        kind, m = MOUNT[tag]
        w = scene.gun_places(SHAPE[kind], m, q[0], q[1], q[2:])
        P = []
        for p, mw in w.items():
            o = sc.objects.get(f"{tag}|{p}")
            if o:
                o.matrix_world = mw
                P += [mw @ Vector(c) for c in o.bound_box] if p else []
        boxes.append(P)
    for F in FALL:
        if t < F["step"]:
            continue
        dt = (t - F["step"]) / STEPS
        if not F["base"]:
            F["base"] = {o.name: o.matrix_world.copy() for o in F["obs"]}
        go = F["v"] * dt + Vector((0, 0, -4.905 * dt * dt))
        M = Matrix.Translation(F["mid"] + go) @ Euler(F["spin"] * dt).to_matrix().to_4x4() @ Matrix.Translation(-F["mid"])
        P = []
        for o in F["obs"]:
            o.matrix_world = M @ F["base"][o.name]
            P += [o.matrix_world @ Vector(c) for c in o.bound_box]
        loose.append(P)
        loose.append([F["base"][o.name] @ Vector(c) for o in F["obs"] for c in o.bound_box])
        F["now"] = F["mid"] + go
    fx = {"flash": [], "hit": [], "spark": [], "fall": []}
    for lo in LIGHTS if move else ():
        lo.data.energy = 0
    lit = 0
    for j in range(max(0, i - 75), i + 1):
        for s in D["steps"][j]["shots"]:
            age = (t - j) / STEPS
            x0, y0, z0 = screen(s["from"])
            x1, y1, _ = screen(Vector(s["from"]) + Vector(s["way"]) * 2)
            speed = s["speed"] * STEPS
            A, B = Vector(s["from"]) + Vector(s["way"]) * speed * age, Vector(s["from"]) + Vector(s["way"]) * speed * max(0, age - .035)
            fx["flash"].append(dict(kind=s["kind"], age=age, at=(x0, y0, z0), to=(x1, y1), seed=j * 100 + s["gun"], a=screen(A), b=screen(B)))
            if move and age < .12 and lit < 4 and z0 > 0:
                big = 30 if s["kind"] == "IS_TurretHeavy" else 5
                LIGHTS[lit].location = Vector(s["from"]) + Vector(s["way"]) * 1.0
                LIGHTS[lit].data.energy = 9000 * big / 5 * (1 - age / .12)
                rad = 7 if big < 10 else 16
                boxes.append([Vector(s["from"]) + Vector((x, y, z)) * rad for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)])
                lit += 1
        for h in D["steps"][j]["hits"]:
            fx["hit"].append(dict(age=(t - j) / STEPS, at=screen(h["at"]), seed=j, broke=h["broke"]))
    for F in FALL:
        if t >= F["step"]:
            fx["fall"].append(dict(age=(t - F["step"]) / STEPS, stump=screen(F["mid"]), now=screen(F["now"]), seed=F["step"]))
    return boxes, loose, fx


def frame_boxes(boxes):
    """Picture rectangles round what may have changed, those that touch made one."""
    out = []
    for P in boxes:
        q = [screen(p) for p in P]
        if not q or min(c[2] for c in q) < 1:
            continue
        b = [max(0, math.floor(min(c[0] for c in q) - 8)), max(0, math.floor(min(c[1] for c in q) - 8)), min(W, math.ceil(max(c[0] for c in q) + 8)), min(H, math.ceil(max(c[1] for c in q) + 8))]
        if b[2] - b[0] > 12 and b[3] - b[1] > 12:
            out.append(b)
    i = 0
    while i < len(out):
        for j in range(len(out)):
            p, q = out[i], out[j]
            if j != i:
                u = [min(p[0], q[0]), min(p[1], q[1]), max(p[2], q[2]), max(p[3], q[3])]
                size = lambda k: (k[2] - k[0]) * (k[3] - k[1])                         # noqa: E731
                if size(u) <= (size(p) + size(q)) * 1.15 + 1500:                        # one drawing is no dearer than two
                    out[min(i, j)] = u
                    out.pop(max(i, j))
                    i = -1
                    break
        i += 1
    return out


if a.still:                                                                             # the view with nothing that moves in it missing: frame 0
    pose(0)
    r.filepath = f"{a.out}/still.png"
    bpy.ops.render.render(write_still=True)
prev, was = [], []
for f in range(n):
    move = f % a.every == 0
    boxes, loose, fx = pose(f, move)
    B = frame_boxes(boxes + loose + was + (prev if move else []))                       # what moved out of a place shows there too
    prev, was = boxes if move else prev, loose
    fx["boxes"] = B
    FX["frames"].append(fx)
    if a.first <= f < a.last and not a.still:
        r.use_border = r.use_crop_to_border = True
        for k, b in enumerate(B):
            r.border_min_x, r.border_max_x, r.border_min_y, r.border_max_y = b[0] / W, b[2] / W, 1 - b[3] / H, 1 - b[1] / H
            r.filepath = f"{a.out}/f{f:04d}_{k}.png"
            bpy.ops.render.render(write_still=True)
json.dump(FX, open(f"{a.out}/fx.json", "w"))
A = [sum((b[2] - b[0]) * (b[3] - b[1]) for b in q["boxes"]) / W / H for q in FX["frames"]]
print("frames", n, "share of the picture drawn each frame", round(sum(A) / len(A), 2))
