"""Adds the breacher's mining clip ("Mine") to Mech_Tunneler.glb. Everything else in the file is copied byte for byte.

    python3 -I tunneler_mine.py <Mech_Tunneler.glb> <out.glb>
    blender -b --factory-startup -P tunneler_mine.py -- <Rim3D_Codex folder>      (art step worker-mechs: in place)

It braces low, leans into the rock and bores with one claw while the other tears back and rakes: 2.4 s, a seamless loop, drills
turning all the while. Needs numpy only (Blender's Python has it). Running it on a file that already has the clip does nothing.
"""
import json
import math
import os
import shutil
import struct
import sys
import numpy as np

CLIP, SECONDS, FPS = "Mine", 2.4, 30


def q_mat(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def mat_q(m):
    k = np.array([[m[0, 0] - m[1, 1] - m[2, 2], 0, 0, 0], [m[0, 1] + m[1, 0], m[1, 1] - m[0, 0] - m[2, 2], 0, 0],
                  [m[0, 2] + m[2, 0], m[1, 2] + m[2, 1], m[2, 2] - m[0, 0] - m[1, 1], 0],
                  [m[2, 1] - m[1, 2], m[0, 2] - m[2, 0], m[1, 0] - m[0, 1], m[0, 0] + m[1, 1] + m[2, 2]]]) / 3
    return np.linalg.eigh(k)[1][:, -1]


def turn(axis, deg):
    a = np.asarray(axis, float)
    a = a / np.linalg.norm(a)
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    k = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    return np.eye(3) + s * k + (1 - c) * k @ k


def between(a, b):
    """The smallest turn that takes direction a to b."""
    a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
    ax = np.cross(a, b)
    n = np.linalg.norm(ax)
    return np.eye(3) if n < 1e-9 else turn(ax, math.degrees(math.atan2(n, float(a @ b))))


def main(src, dst):
    raw = open(src, "rb").read()
    n = struct.unpack("<I", raw[12:16])[0]
    g, body = json.loads(raw[20:20 + n]), bytearray(raw[28 + n:])
    if any(a["name"] == CLIP for a in g["animations"]):
        open(dst, "wb").write(raw)
        print("already has", CLIP)
        return
    N = g["nodes"]
    idx = {x["name"]: i for i, x in enumerate(N)}
    parent = {c: i for i, x in enumerate(N) for c in x.get("children", [])}
    idle = next(a for a in g["animations"] if a["name"] == "Idle")

    def first(sampler):
        acc = g["accessors"][idle["samplers"][sampler]["output"]]
        size = {"VEC3": 3, "VEC4": 4}[acc["type"]]
        off = g["bufferViews"][acc["bufferView"]].get("byteOffset", 0) + acc.get("byteOffset", 0)
        return np.frombuffer(bytes(body[off:off + 4 * size]), "<f4").astype(float)
    base = {c["target"]["node"]: {} for c in idle["channels"]}
    for c in idle["channels"]:
        base[c["target"]["node"]][c["target"]["path"]] = first(c["sampler"])
    order, seen = [], set()

    def visit(i):
        if i in parent and parent[i] not in seen:
            visit(parent[i])
        if i not in seen:
            seen.add(i)
            order.append(i)
    for i in base:
        visit(i)

    class Pose:
        """Local turns and places of every bone; world() walks down from the root."""
        def __init__(self):
            self.r = {i: q_mat(base[i]["rotation"]) if i in base else np.eye(3) for i in order}
            self.t = {i: np.array(base[i]["translation"] if i in base else N[i].get("translation", (0, 0, 0)), float) for i in order}

        def world(self, name):
            i, chain = idx[name], []
            while True:
                chain.append(i)
                if i not in parent:
                    break
                i = parent[i]
            r, t = np.eye(3), np.zeros(3)
            for i in chain[::-1]:
                t = t + r @ self.t[i]
                r = r @ self.r[i]
            return r, t

        def spin(self, name, m):
            """Turn a bone by m, given in the world's axes, about its own joint."""
            up = self.world(N[parent[idx[name]]]["name"])[0]
            self.r[idx[name]] = up.T @ m @ up @ self.r[idx[name]]

        def reach(self, a, b, c, target, pole):
            """Two bones a, b put the joint c on target, bending towards pole."""
            pa, pb, pc = (self.world(k)[1] for k in (a, b, c))
            l1, l2 = np.linalg.norm(pb - pa), np.linalg.norm(pc - pb)
            d = target - pa
            dist = min(np.linalg.norm(d), (l1 + l2) * .995)
            d = d / np.linalg.norm(d)
            p = pole - d * (pole @ d)
            p = p / np.linalg.norm(p)
            x = (l1 * l1 - l2 * l2 + dist * dist) / (2 * dist)
            elbow = pa + d * x + p * math.sqrt(max(0, l1 * l1 - x * x))
            self.spin(a, between(pb - pa, elbow - pa))
            pb, pc = self.world(b)[1], self.world(c)[1]
            self.spin(b, between(pc - pb, pa + d * dist - pb))
            return float(np.linalg.norm(target - self.world(c)[1]))

    rest = Pose()
    feet = {s: rest.world("Foot" + s) for s in "LR"}
    count = round(SECONDS * FPS) + 1
    keys = {i: {"rotation": [], "translation": []} for i in base}
    miss = 0
    side = {"L": 1, "R": -1}

    def ease(x):
        x = min(1, max(0, x))
        return x * x * (3 - 2 * x)

    def bore(u):
        """(push into the rock, how hard it grinds, rake outwards) of one claw through its cycle."""
        if u < .10:
            return -.15 + .55 * ease(u / .10), ease((u - .06) / .04), 0
        if u < .52:
            return .40 + .60 * ((u - .10) / .42) ** .8, 1, 0
        if u < .66:
            k = ease((u - .52) / .14)
            return 1 - .45 * k, 1 - .7 * k, k
        k = ease((u - .66) / .30)
        return .55 - .70 * k, .3 * (1 - k), 1 - k
    for f in range(count):
        u = (f / (count - 1)) % 1
        p = Pose()
        w = math.tau * u
        push = {"L": bore(u), "R": bore((u + .5) % 1)}
        swing = push["L"][0] - push["R"][0]
        shake = {s: push[s][1] * np.array([math.sin(18 * w + side[s]), math.sin(24 * w + 2 * side[s]), math.sin(21 * w)]) * .005 for s in "LR"}
        both = push["L"][1] + push["R"][1]
        p.t[idx["Pelvis"]] = p.t[idx["Pelvis"]] + p.world("Root")[0].T @ np.array([.045 * swing * .6, -.12 - .012 * math.cos(2 * w), .02 + .02 * math.cos(2 * w)])
        p.spin("Pelvis", turn((0, 1, 0), -7 * swing) @ turn((1, 0, 0), 7))
        p.spin("Spine1", turn((1, 0, 0), 5))
        p.spin("Spine2", turn((0, 1, 0), -5 * swing) @ turn((1, 0, 0), 5))
        p.spin("Chest", turn((0, 1, 0), -7 * swing) @ turn((1, 0, 0), 3 + .35 * both * math.sin(24 * w)) @ turn((0, 0, 1), 2.5 * swing))
        p.spin("Neck", turn((0, 1, 0), 12 * swing) @ turn((1, 0, 0), -9))
        p.spin("Head", turn((0, 1, 0), 9 * swing) @ turn((1, 0, 0), -4 + .5 * both * math.sin(24 * w + 1)))
        for s in "LR":
            k = side[s]
            r0, t0 = feet[s]
            spot = t0 + np.array([.10 * k, 0, .20 if s == "L" else -.22])
            miss = max(miss, p.reach("Thigh" + s, "Shin" + s, "Foot" + s, spot, np.array([.25 * k, 0, 1.0])))
            up = p.world("Shin" + s)[0]
            p.r[idx["Foot" + s]] = up.T @ turn((0, 1, 0), 14 * k) @ r0
            x, hard, rake = push[s]
            goal = np.array([k * (.49 + .30 * rake), 1.30 - .22 * rake + .10 * (1 - x), .50 + .30 * x]) + shake[s]
            miss = max(miss, p.reach("UpperArm" + s, "Forearm" + s, "Claw" + s, goal, np.array([1.0 * k, -.55, -.5])))
            r, t = p.world("Claw" + s)
            aim = np.array([k * (-.16 + .75 * rake), -.10 - .45 * rake + .12 * (1 - x), 1.0])
            p.spin("Claw" + s, between(r @ np.array([0, 1.0, 0]), aim))
            p.r[idx["Drill" + s]] = p.r[idx["Drill" + s]] @ turn((0, 1, 0), k * 360 * 9 * u)
        for i in keys:
            keys[i]["rotation"].append(mat_q(p.r[i]))
            keys[i]["translation"].append(p.t[i])

    def add(array, kind, **more):
        while len(body) % 4:
            body.append(0)
        data = np.asarray(array, "<f4").tobytes()
        g["bufferViews"].append({"buffer": 0, "byteOffset": len(body), "byteLength": len(data)})
        body.extend(data)
        g["accessors"].append({"bufferView": len(g["bufferViews"]) - 1, "componentType": 5126, "count": len(array), "type": kind, **more})
        return len(g["accessors"]) - 1
    times = add([f / FPS for f in range(count)], "SCALAR", min=[0.0], max=[(count - 1) / FPS])
    clip = {"name": CLIP, "samplers": [], "channels": []}
    jump = 0
    for i, k in keys.items():
        q = np.array(k["rotation"])
        for f in range(1, count):
            if q[f] @ q[f - 1] < 0:
                q[f] = -q[f]
        if "Drill" not in N[i]["name"]:
            jump = max(jump, max(math.degrees(2 * math.acos(min(1, abs(float(q[f] @ q[f - 1]))))) for f in range(1, count)))
        scale = np.tile(base[i].get("scale", np.ones(3)), (count, 1))
        for path, data, kind in (("translation", np.array(k["translation"]), "VEC3"), ("rotation", q, "VEC4"), ("scale", scale, "VEC3")):
            clip["samplers"].append({"input": times, "interpolation": "LINEAR", "output": add(data, kind)})
            clip["channels"].append({"sampler": len(clip["samplers"]) - 1, "target": {"node": i, "path": path}})
    g["animations"].append(clip)
    while len(body) % 4:
        body.append(0)
    g["buffers"][0]["byteLength"] = len(body)
    text = json.dumps(g, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    with open(dst, "wb") as out:
        out.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(body)) + struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(body), b"BIN\0") + body)
    print(json.dumps(dict(clip=CLIP, frames=count, reachMissMm=round(miss * 1000, 1), biggestStepDeg=round(jump, 1))))


def in_place(codex):
    """The breacher in the Codex folder gets its clip; the file as it was is kept once beside it."""
    glb = os.path.join(codex, "Mech_Tunneler", "Mech_Tunneler.glb")
    kept, new = glb[:-4] + "_before_mine.glb", glb[:-4] + "_new.glb"
    main(glb, new)
    if open(new, "rb").read() == open(glb, "rb").read():
        os.remove(new)
        return
    if not os.path.exists(kept):
        shutil.copy2(glb, kept)
    os.replace(new, glb)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    try:
        in_place(args[0]) if len(args) == 1 else main(args[0], args[1])
    except Exception as e:  # Blender would report success all the same
        print("TUNNELERMINE failed:", e)
        sys.stdout.flush()
        os._exit(1)
