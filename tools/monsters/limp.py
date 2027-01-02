"""How a monster lies when it is dead: its own model let go of by the game's own rule for loose things (tools/loose/film_sim.cpp:
readLimbs, addJointed), standing still and at a run. Prints what bends, and fails if it does not come down, does not come to rest,
sinks into the ground or stands on a limb. One plain clay sheet to look at, no scene, no Blender. docs/design/monster-making.md "Dead".

  limp.py <film_sim> <work folder> <out.jpg> <model.glb>:<kg>[:<kind>] ... [-v]

What each bone is as a joint: `rig.carry.limp` of the model's entry in assets/animal_art.json."""
import json
import os
import struct
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw

SIM, WORK, OUT = sys.argv[1:4] if __name__ == "__main__" else (None, None, None)
HERE = os.path.dirname(os.path.abspath(__file__))
FPS, SECONDS, MOST = 24, 8.0, 40
KIND = {5120: "i1", 5121: "u1", 5122: "<i2", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
WIDE = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def matrix(t, q, s):
    x, y, z, w = q
    m = np.eye(4)
    m[:3, :3] = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                          [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]) * np.asarray(s)
    m[:3, 3] = t
    return m


def quat(m):
    q = np.array([1 + m[0, 0] - m[1, 1] - m[2, 2], 1 - m[0, 0] + m[1, 1] - m[2, 2], 1 - m[0, 0] - m[1, 1] + m[2, 2], 1 + m[0, 0] + m[1, 1] + m[2, 2]])
    k = int(q.argmax())
    o = {3: (m[2, 1] - m[1, 2], m[0, 2] - m[2, 0], m[1, 0] - m[0, 1], q[3]), 0: (q[0], m[0, 1] + m[1, 0], m[0, 2] + m[2, 0], m[2, 1] - m[1, 2]),
         1: (m[0, 1] + m[1, 0], q[1], m[1, 2] + m[2, 1], m[0, 2] - m[2, 0]), 2: (m[0, 2] + m[2, 0], m[1, 2] + m[2, 1], q[2], m[1, 0] - m[0, 1])}[k]
    return np.array(o) / np.linalg.norm(o)


# glTF is y up; the rule is z up.
UP = np.array([[1, 0, 0, 0], [0, 0, -1, 0], [0, 1, 0, 0], [0, 0, 0, 1]], float)


class Model:
    """A skinned GLB: its bones as made, its skin, and any of its clips."""

    def __init__(self, path):
        data = open(path, "rb").read()
        size = struct.unpack("<I", data[12:16])[0]
        self.g, self.bin = json.loads(data[20:20 + size]), memoryview(data)[28 + size:]
        g = self.g
        self.up = {c: i for i, n in enumerate(g["nodes"]) for c in n.get("children", [])}
        skin = g["skins"][0]
        joints = skin["joints"]
        depth = {j: 0 for j in joints}
        for j in joints:
            k = j
            while k in self.up:
                k = self.up[k]
                depth[j] += 1
        order = sorted(range(len(joints)), key=lambda i: depth[joints[i]])
        self.joints = [joints[i] for i in order]
        back = np.argsort(order)
        inverse = self.read(skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1)[order].astype(float)
        self.inverse = inverse @ np.linalg.inv(UP)
        self.names = [g["nodes"][j]["name"] for j in self.joints]
        self.parents = [self.joints.index(self.up[j]) if self.up.get(j) in self.joints else -1 for j in self.joints]
        self.at = np.linalg.inv(self.inverse)[:, :3, 3]
        P, W, F, n = [], [], [], 0
        for node in g["nodes"]:
            for p in g["meshes"][node["mesh"]]["primitives"] if "mesh" in node and "skin" in node else []:
                a = p["attributes"]
                v = self.read(a["POSITION"]).astype(float) @ UP[:3, :3].T
                i, w = back[self.read(a["JOINTS_0"]).astype(int)], self.read(a["WEIGHTS_0"]).astype(float)
                full = np.zeros((len(v), len(joints)))
                np.add.at(full, (np.arange(len(v))[:, None], i), w)
                P.append(v), W.append(full / np.maximum(full.sum(1, keepdims=True), 1e-9)), F.append(self.read(p["indices"]).reshape(-1, 3).astype(int) + n)
                n += len(v)
        self.P, self.W, self.F = map(np.concatenate, (P, W, F))

    def read(self, i):
        a = self.g["accessors"][i]
        v = self.g["bufferViews"][a["bufferView"]]
        kind, wide = np.dtype(KIND[a["componentType"]]), WIDE[a["type"]]
        start, step = v.get("byteOffset", 0) + a.get("byteOffset", 0), v.get("byteStride") or kind.itemsize * wide
        raw = np.lib.stride_tricks.as_strided(np.frombuffer(self.bin, "u1", count=(a["count"] - 1) * step + kind.itemsize * wide, offset=start), (a["count"], kind.itemsize * wide), (step, 1))
        return np.ascontiguousarray(raw).view(kind).reshape(a["count"], wide)

    def pose(self, clip, share):
        """What moves each bone's skin at `share` of a clip."""
        put = {i: [n.get("translation", (0, 0, 0)), n.get("rotation", (0, 0, 0, 1)), n.get("scale", (1, 1, 1))] for i, n in enumerate(self.g["nodes"])}
        found = next(a for a in self.g["animations"] if a["name"].split("|")[-1].endswith(clip))
        for c in found["channels"]:
            s = found["samplers"][c["sampler"]]
            t, v = self.read(s["input"])[:, 0], self.read(s["output"])
            put[c["target"]["node"]][("translation", "rotation", "scale").index(c["target"]["path"])] = v[int(np.abs(t - share * t[-1]).argmin())].astype(float)
        done = {}

        def world(i):
            if i not in done:
                done[i] = (world(self.up[i]) if i in self.up else UP) @ matrix(*put[i])
            return done[i]
        return np.array([world(j) for j in self.joints]) @ self.inverse


def moved(m, M):
    h = np.concatenate([m.P, np.ones((len(m.P), 1))], 1)
    out = np.zeros((len(h), 3))
    for b in range(len(M)):
        on = np.flatnonzero(m.W[:, b] > 0)
        out[on] += m.W[on, b, None] * (h[on] @ M[b, :3].T)
    return out


def clay(m, v, side, width, middle, tall):
    """A plain grey picture from `side` degrees, drawn as dots: enough to see how it lies."""
    px = 300
    k = px / width
    a, b = np.radians(side), np.radians(12)
    right, ahead = np.array([np.cos(a), np.sin(a), 0]), np.array([-np.sin(a) * np.cos(b), np.cos(a) * np.cos(b), -np.sin(b)])
    above = np.cross(right, ahead)
    tri = v[m.F]
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    area = np.linalg.norm(n, axis=1)
    many = np.minimum(np.ceil(area * k * k * 1.2).astype(int) + 1, 60)
    of = np.repeat(np.arange(len(tri)), many)
    r = np.random.default_rng(1).random((len(of), 2))
    r = np.where(r.sum(1, keepdims=True) > 1, 1 - r, r)
    p = tri[of, 0] + r[:, :1] * (tri[of, 1] - tri[of, 0]) + r[:, 1:] * (tri[of, 2] - tri[of, 0]) - np.array([middle[0], middle[1], tall * 0.42])
    n = (n / np.maximum(area, 1e-12)[:, None])[of]
    light = 0.30 + 0.70 * np.abs(n @ (np.array([0.35, -0.45, 0.82]) @ np.stack([right, -ahead * [1, 1, 0], [0, 0, 1]])))
    h = int(px * tall * 1.15 / width) + 24
    x, y, z = (p @ right * k + px / 2).astype(int), (h / 2 - p @ above * k).astype(int), p @ ahead
    ok = (x >= 0) & (x < px) & (y >= 0) & (y < h)
    pic = np.full((h, px), 0.93)
    floor = int(h / 2 + tall * 0.42 * k * np.cos(b))
    pic[max(0, min(h, floor)):] = 0.82
    order = np.argsort(-z[ok])
    pic[y[ok][order], x[ok][order]] = light[ok][order]
    return Image.fromarray((np.clip(pic, 0, 1) * 235).astype(np.uint8))


def script(m, name, kg, kind):
    most = m.W.argmax(1)
    art = next(e for e in json.load(open(HERE + "/../../assets/animal_art.json"))["imports"] if e.get("model") == name)
    limp = art["rig"]["carry"].get("limp", [])
    lines = [f"bones {name} {len(m.names)} {MOST}"]
    for i, b in enumerate(m.names):
        p = m.P[most == i]
        p = p[::max(1, len(p) // 300)]
        b = next((kind_ for part, kind_ in limp if part in b), b)
        lines += [f"{b} {m.parents[i]} %.5f %.5f %.5f {len(p)}" % tuple(m.at[i])] + ["%.5f %.5f %.5f" % tuple(q) for q in p]
    starts = {"still": (m.pose("Idle", 0.0), (0, 0, 0)), "running": (m.pose("Run", 0.3), None), "lying": (m.pose("Death", 1.0), (0, 0, 0))}
    front = m.at[[i for i, b in enumerate(m.names) if "Head" in b or b in ("Front", "Crown") or b.startswith("Front")]].mean(0) - m.at[0]
    ahead = np.array([0, -1.0 if front[1] <= 0 else 1.0])
    for how, (M, v) in starts.items():
        v = (*(ahead * 4.5), 0) if v is None else v
        lines += [f"take {name}.{how} {SECONDS} {FPS}", f"posed {name}"] + ["%.6f %.6f %.6f %.6f %.6f %.6f %.6f" % (*q[:3, 3], *quat(q[:3, :3])) for q in M]
        lines += [f"put it {name} {kind} {kg} 0 0 0 0 0 0 1", "fling it 0 %f %f %f 0 0 0" % tuple(v)]
        if how == "still":
            tall = np.ptp(m.P[:, 2])
            lines.append("knock it 0 %f %f 0 0 0 %f" % (*(-ahead * kg * 0.6), tall * 0.35))  # it falls away from whoever it faced
    return lines, starts


def main():
    bad, rows = [], []
    todo = []
    for one in [a for a in sys.argv[4:] if a != "-v"]:
        path, kg, kind = (one.split(":") + [""])[:3]
        name = os.path.basename(path).split(".")[0]
        m = Model(path)
        lines, starts = script(m, name, float(kg), kind or "flesh")
        open(f"{WORK}/{name}.txt", "w").write("\n".join(lines) + "\n")
        todo.append((name, m, starts, subprocess.Popen([SIM, HERE + "/../../data", f"{WORK}/{name}.txt", f"{WORK}/{name}.out"], stdout=subprocess.PIPE, text=True)))
    for name, m, starts, run in todo:
        said = run.communicate()[0]
        print(said.replace(name + " partOf", "partOf", 1).split("\n", 1)[1].rstrip() if "-v" in sys.argv else f"{name}: {said.count('  part ')} parts")
        part_of = np.array([int(q) for q in next(l for l in said.split("\n") if " partOf " in l).split(" partOf ")[1].split()])
        json.dump(part_of.tolist(), open(f"{WORK}/{name}.out.parts", "w"))   # film_float.py draws from it
        json.dump(list(m.names), open(f"{WORK}/{name}.out.names", "w"))          # the packed body's own order of bones: not the rig's where it wears a robe
        frames, how, worn = {}, None, {}
        for l in open(f"{WORK}/{name}.out"):
            w = l.split()
            if w[0] == "take":
                how = w[1].split(".")[1]
            elif w[0] == "worn":
                worn.setdefault(how, {}).setdefault(int(w[1]), {})[int(w[2])] = (matrix([float(q) for q in w[3:6]], [float(q) for q in w[6:10]], (1, 1, 1)), w[-1] == "1")
            else:
                part = int(w[0].split(".")[1]) if "." in w[0] else 0
                frames.setdefault(how, {}).setdefault(int(w[1]), {})[part] = (matrix([float(q) for q in w[2:5]], [float(q) for q in w[5:9]], (1, 1, 1)), w[-1] == "1")
        cloth = np.isin(m.W.argmax(1), list(next(iter(next(iter(worn.values())).values())))) if worn else np.zeros(len(m.P), bool)
        for how, f in frames.items():
            last = max(f)
            at = lambda i: moved(m, np.array([worn[how][i][b][0] if b in worn.get(how, {}).get(i, {}) else f[i][p][0] for b, p in enumerate(part_of)]))
            begin, end = moved(m, starts[how][0]), at(last)
            tall, lies = np.percentile(begin[:, 2], 99.8), np.percentile(end[:, 2], 99.8)
            rests = next((i for i in sorted(f) if all(q[1] for q in [*f[i].values(), *worn.get(how, {}).get(i, {}).values()])), None)
            under = -np.percentile(end[~cloth, 2], 0.5)  # (a fold of its robe may lie in the ground: that is only cut off by it)
            stood, body = begin[:, 2].mean(), end[:, 2].mean()
            shakes = {p: np.abs(f[last][p][0] - f[last - 1][p][0])[:3].max() * 100 for p in f[last]}
            shake = max(shakes.values())
            if shake > 0.1:
                print("  trembles:", *(m.names[int(np.argmax(part_of == p))] for p, by in shakes.items() if by > 0.1))
            print(f"  {how:8s} {tall:.2f} m tall, lies {lies:.2f} m high, its middle at {body:.2f} from {stood:.2f}, moves {shake:.1f} cm at the end, still after {'never' if rests is None else '%.1f s' % (rests / FPS)}, {under * 100:.0f} cm in the ground")
            bad += [f"{name} {how}: {why}" for why, is_so in (("never comes to rest", rests is None), ("stays up", how != "lying" and (body > 0.6 * stood or lies > 0.8 * tall)), ("sinks in", under > (0.14 if worn else 0.08))) if is_so]
            if how == "lying":
                continue
            wide = max(np.ptp(begin[:, :2], 0).max(), tall) * 1.25
            row = [clay(m, begin, 60, wide, begin.mean(0), tall)] + [clay(m, (v := at(min(last, int(s * FPS)))), 60, wide, v.mean(0), tall) for s in (0.4, 0.9, 1.6)]
            row += [clay(m, end, s, wide, end.mean(0), tall) for s in (60, 150)]
            strip = Image.new("L", (sum(p.width for p in row), row[0].height + 14), 255)
            for i, p in enumerate(row):
                strip.paste(p, (i * p.width, 14))
            ImageDraw.Draw(strip).text((4, 1), f"{name}, {how}: as it dies, 0.4 s, 0.9 s, 1.6 s, at rest from two sides", fill=0)
            rows.append(strip)
    sheet = Image.new("L", (max(r.width for r in rows), sum(r.height for r in rows)), 255)
    y = 0
    for r in rows:
        sheet.paste(r, (0, y))
        y += r.height
    sheet.save(OUT, quality=88)
    print("\n".join("WRONG " + b for b in bad) or "all well")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
