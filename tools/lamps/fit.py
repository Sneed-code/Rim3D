#!/usr/bin/env python3
"""Swaps every flat glowing patch of a model for a real lamp from the kit (docs/design/lamps.md).

    python3 tools/lamps/fit.py <in.glb> <out.glb>            one model
    python3 tools/lamps/fit.py <folder> <out folder> [--jobs 4]  every model in it; those without lamps are left out

What find.py says is a lamp gets a lens with the lamp material (slot RimLamp) and the rim, collar or holder of its people's kit.
Everything else in the file stays byte for byte. Plain numpy: also runs inside Blender. Fitting a model twice changes nothing."""
import argparse
import os
import re
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import find as F
import glb as G

HERE = os.path.dirname(os.path.abspath(__file__))
SLOT = "RimLamp"
# the kinds of LampShader.hlsl
KINDS = {"headlight": 0, "flood": 1, "street": 2, "cells": 3, "opal": 4, "tube": 5, "signal": 6, "tail": 7, "bulb": 8}
TONES = list(F.RULES["tones"])
UP = np.array((0.0, 1.0, 0.0))
_kit = {}


def piece(name, lite):
    """A kit piece as (corners, normals, uv, triangles)."""
    key = name + ("_lite" if lite else "")
    if key not in _kit:
        with np.load(os.path.join(HERE, "kit.npz")) as z:
            _kit[key] = (z[key + ".v"] / 32767.0 * float(z[key + ".s"]), z[key + ".n"] / 127.0, z[key + ".uv"] / 65535.0, z[key + ".t"].reshape(-1, 3).astype(np.int64))
    return _kit[key]


def lens_uv(kind, tone, x, y):
    return np.stack([3.0 * KINDS[kind] + 3.0 + np.clip(x, -1, 1) * 0.999, 3.0 * TONES.index(tone) + 3.0 + np.clip(y, -1, 1) * 0.999], 1)


def style_of(model):
    r = F.named(F.RULES["styles"], model)
    return r["name"] if r else "colony"


def frame(w):
    """A lamp's own axes for its facing: columns x (out), y (left), z (up, as near to the world's as can be)."""
    z = UP - w * w[1]
    if np.linalg.norm(z) < 0.2:
        z = np.array((0.0, 0.0, -1.0)) - w * -w[2]
    z = z / np.linalg.norm(z)
    return np.stack([w, np.cross(z, w), z], 1)


class Build:
    """What a mesh gains: corners in the world, gathered per lamp."""

    def __init__(self):
        self.v, self.n, self.uv, self.t, self.of, self.count = [], [], [], [], [], 0

    def add(self, v, n, uv, t, of):
        self.v.append(v), self.n.append(n), self.uv.append(uv), self.t.append(t + self.count)
        self.of.append(np.full(len(v), of))
        self.count += len(v)

    def put(self, name, lite, at, axes, move, of):
        """A kit piece: `move` turns its corners into metres in the lamp's own axes."""
        v, n, uv, t = piece(name, lite)
        w = move(v)
        # normals follow a stretch the other way round
        k = np.maximum(np.ptp(w, axis=0), 1e-9) / np.maximum(np.ptp(v, axis=0), 1e-9)
        n = n / k * k.min()
        n = n / np.maximum(np.linalg.norm(n, axis=1), 1e-9)[:, None]
        self.add(at + w @ axes.T, n @ axes.T, uv, t, of)


def round_lens(b, s, kind, tone, at, axes, a, c, of):
    """A flat round pane, a (half width) by c (half height)."""
    ang = np.linspace(0, 2 * np.pi, 33)[:-1]
    y, z = np.r_[0, np.cos(ang)], np.r_[0, np.sin(ang)]
    v = at + np.outer(y * a, axes[:, 1]) + np.outer(z * c, axes[:, 2])
    i = np.arange(32)
    t = np.stack([np.zeros(32, int), i + 1, (i + 1) % 32 + 1], 1)
    b.add(v, np.repeat(axes[:, 0][None], 33, 0), lens_uv(kind, tone, y, z), t, of)


def square_lens(b, kind, tone, at, axes, a, c, ny, nz, of, turn=False):
    """A flat pane cut in ny by nz lamps."""
    for i in range(ny):
        for j in range(nz):
            y = np.array((-1.0, 1.0, 1.0, -1.0))
            z = np.array((-1.0, -1.0, 1.0, 1.0))
            py, pz = ((i + 0.5 + y / 2) / ny * 2 - 1) * a, ((j + 0.5 + z / 2) / nz * 2 - 1) * c
            v = at + np.outer(py, axes[:, 1]) + np.outer(pz, axes[:, 2])
            uv = lens_uv(kind, tone, z, y) if turn else lens_uv(kind, tone, y, z)
            b.add(v, np.repeat(axes[:, 0][None], 4, 0), uv, np.array(((0, 1, 2), (0, 2, 3))), of)


def globe(at, axes, half, around=24, up=12):
    a, h = np.meshgrid(np.linspace(0, 2 * np.pi, around + 1), np.linspace(0, np.pi, up + 1))
    n = np.stack([np.sin(h) * np.cos(a), np.sin(h) * np.sin(a), np.cos(h)], -1).reshape(-1, 3)
    i, j = [q.ravel() for q in np.meshgrid(np.arange(around), np.arange(up))]
    p = j * (around + 1) + i
    t = np.concatenate([np.stack([p, p + around + 1, p + around + 2], 1), np.stack([p, p + around + 2, p + 1], 1)])
    if np.linalg.det(axes) < 0:
        t = t[:, ::-1]
    e = n / half
    return at + (n * half) @ axes.T, (e / np.linalg.norm(e, axis=1)[:, None]) @ axes.T, t


def fit_flat(b, s, kit, lite, bare, of):
    kind, tone, w = s["why"], s["tone"], np.array(s["w"])
    at, axes = np.array(s["at"]) + w * s["size"][2] * 0.5, frame(w)
    e1, e2 = s["size"][0] / 2, s["size"][1] / 2
    lying = abs(np.dot(np.array(s["u"]), axes[:, 1])) >= abs(np.dot(np.array(s["u"]), axes[:, 2]))
    long = np.array(s["u"]) if lying else np.array(s["v"])
    if s["shape"] not in ("disc", "drum"):  # square things keep their own turn
        y = long * (1 if np.dot(long, axes[:, 1]) >= 0 else -1)
        axes = np.stack([w, y, np.cross(w, y)], 1)
    a, c = (e1, e2) if lying else (e2, e1)
    small = min(e1, e2)
    if s["shape"] in ("disc", "drum"):
        rim = kit["small"] if kind in ("signal", "tail") and small < 0.05 else kit["disc"]
        a, c = a * 0.93, c * 0.93
        out = min(a, c) * 0.03
        whole = 1.05 if s.get("made") else 0.88  # held by the model's own ring, or by the kit's rim
        round_lens(b, s, kind, tone, at + w * out, axes, a * whole, c * whole, of)
        k = np.array((min(a, c), a, c)) / 0.1
        if rim and not bare:
            b.put(rim, lite, at + w * out * 0.4, axes, lambda v: v * k, of)
        if s["shape"] == "drum" and kit["drum"]:
            b.put(kit["drum"], lite or bare, at + w * out * 0.4, axes, lambda v: v * k, of)
        return
    a, c = a * 0.96, c * 0.96
    if kind == "strip" or s["shape"] == "strip":
        if small * 2 < 0.03:  # too thin for cells: a milky cover
            square_lens(b, "tube", tone, at + w * 0.001, axes, a, c, 1, 1, of, turn=a > c)
        else:
            n = int(np.clip(round(e1 / e2), 1, 24))
            square_lens(b, "cells", tone, at + w * 0.001, axes, a, c, n if a > c else 1, 1 if a > c else n, of)
        rim = kit["strip"]
    else:
        side = float(np.clip(small * 2, 0.02, 0.17))
        ny, nz = [int(np.clip(round(2 * q / side), 1, 8)) for q in (a, c)]
        one = kind if kind in ("headlight", "street", "signal", "tail") else "cells"
        square_lens(b, one, tone, at + w * 0.001, axes, a, c, ny, nz, of)
        rim = kit["rect"]
    if rim and not bare:
        k = min(small, 0.16) * 0.96 / 0.1

        def spread(v):
            v = v.copy()
            v[:, 0] = v[:, 0] * k
            for i, half in ((1, a), (2, c)):
                q = np.abs(v[:, i])
                v[:, i] = np.where(q < 0.062, v[:, i] * k, np.sign(v[:, i]) * (half - (0.1 - q) * k))
            return v
        b.put(rim, lite, at, axes, spread, of)


def fit_solid(b, s, kit, lite, bare, of, v, n, t):
    """A ball, dome or tube keeps its shape; its glass gets the lamp's own coordinates and a holder."""
    kind, tone = s["why"], s["tone"]
    at, size = np.array(s["at"]), s["size"]
    if s["shape"] == "tube":
        u = np.array(s["u"])
        side = np.cross(n, u)
        y = (v - at) @ u / (size[0] / 2)
        b.add(v, n, lens_uv("tube" if kind != "signal" else kind, tone, side @ np.array(s["v"]) * 0.9, y), t, of)
        r = size[1] / 2
        if kit["tube"] and not bare and size[1] / size[2] < 1.5 and size[0] > 0.12:
            for end in (-1, 1):
                x = -u * end
                axes = frame(x)
                b.put(kit["tube"], lite, at + u * end * size[0] / 2, axes, lambda q: q * (r * 1.06 / 0.1), of)
        return
    if s["shape"] == "dome":
        out = np.array(s["w"])
    else:
        out = -np.array(s["mount"]) if s.get("mount") else -UP
        # lamps hang, stand or stick out: straight along an axis if nearly so
        near = np.argmax(np.abs(out))
        if abs(out[near]) > 0.8:
            out = np.eye(3)[near] * np.sign(out[near])
    axes = frame(out)
    if s["shape"] == "ball" and (not bare or s.get("covered")) and (len(t) <= 120 or (1.4 < s["fill"] < 1.65 and len(t) < 700)):
        half = np.array(size) / 2
        if np.sort(half)[1] > 0.8 * half.max() and half.min() < 0.8 * half.max():
            half = np.full(3, half.prod() ** (1 / 3))  # no bulb is flat
        v, n, t = globe(at, np.stack([s["u"], s["v"], s["w"]], 1), half)  # a ball with corners becomes a round one
    d = v - at
    r = max(size) / 2
    if kind in ("signal", "tail", "headlight", "flood", "street"):
        uv = lens_uv(kind, tone, d @ axes[:, 1] / r, d @ axes[:, 2] / r)
    else:
        kind = "bulb" if kind == "bulb" or r < 0.07 else "opal"
        uv = lens_uv(kind, tone, (d @ axes[:, 1]) / r, (d @ out) / r)
    b.add(v, n, uv, t, of)
    if bare or r < 0.02:
        return
    if s["shape"] == "ball" and kit["ball"]:
        b.put("socket" if kind == "bulb" else kit["ball"], lite, at, axes, lambda q: q * (min(size[0], size[1]) / 2 / 0.1), of)
    elif s["shape"] == "dome" and kit["small"]:
        base = at - out * size[2] / 2
        b.put(kit["small"], lite, base, axes, lambda q: q * (size[1] / 2 / 0.1 * 0.97), of)


def fit(path, out, name=None):
    """Writes the fitted model; how many lamps it got (0: nothing written). `name`: the model's, if not its file's."""
    name = name or os.path.splitext(os.path.basename(path))[0]
    lod = re.search(r"_LOD([1-9])$", name)
    lod = int(lod[1]) if lod else 0
    g = G.Glb(path)
    mats = g.json.setdefault("materials", [])
    if any(m.get("name") == SLOT for m in mats):
        return 0
    todo = [s for s in F.find(path, name=name) if s["action"] in ("fit", "drop")]
    if not any(s["action"] == "fit" for s in todo):
        return 0
    kit = F.RULES["kits"][style_of(name)]
    worlds, slot, done = dict(g.worlds()), len(mats), 0
    mats.append({"name": SLOT, "pbrMetallicRoughness": {"baseColorFactor": [0.4, 0.4, 0.4, 1], "metallicFactor": 0.3, "roughnessFactor": 0.4}})
    by_mesh = {}
    for s in todo:
        by_mesh.setdefault((g.json["nodes"][s["node"]]["mesh"], s["node"]), []).append(s)
    for (mesh, node), lamps in by_mesh.items():
        prims = g.json["meshes"][mesh]["primitives"]
        if any(p.get("targets") for p in prims):
            continue  # a mesh that changes shape: its lamps stay as they are
        world = np.eye(4) if "skin" in g.json["nodes"][node] else worlds[node]
        turn = np.linalg.inv(world[:3, :3])
        b, bones, gone = Build(), [], {}
        for of, s in enumerate(lamps):
            prim = prims[s["prim"]]
            idx = g.read(prim["indices"]).reshape(-1, 3).astype(np.int64) if "indices" in prim else \
                np.arange(g.json["accessors"][prim["attributes"]["POSITION"]]["count"]).reshape(-1, 3)
            mine = idx[s["faces"]]
            gone.setdefault(s["prim"], []).append(s["faces"])
            used, t = np.unique(mine, return_inverse=True)
            if "JOINTS_0" in prim["attributes"]:
                bones.append([g.read(prim["attributes"][a])[used[0]] for a in ("JOINTS_0", "WEIGHTS_0")])
            if s["action"] == "drop":
                continue
            many = lod == 1 or len(todo) > 5 or max(s["size"]) < 0.16
            if s["shape"] in ("disc", "rect", "strip", "drum"):
                fit_flat(b, s, kit, many, lod > 1 or s.get("made", False), of)
            else:
                v = g.read(prim["attributes"]["POSITION"])[used].astype(float) @ world[:3, :3].T + world[:3, 3]
                n = g.read(prim["attributes"]["NORMAL"])[used].astype(float) @ turn if "NORMAL" in prim["attributes"] else v - np.array(s["at"])
                n = n / np.maximum(np.linalg.norm(n, axis=1), 1e-9)[:, None]
                fit_solid(b, s, kit, many, lod > 1 or s.get("covered", False), of, v, n, t.reshape(-1, 3))
            done += 1
        for pi, faces in gone.items():
            prim = prims[pi]
            idx = g.read(prim["indices"]).reshape(-1, 3) if "indices" in prim else \
                np.arange(g.json["accessors"][prim["attributes"]["POSITION"]]["count"], dtype=np.uint32).reshape(-1, 3)
            keep = np.ones(len(idx), bool)
            keep[np.concatenate(faces)] = False
            if keep.any():
                prim["indices"] = g.add(idx[keep].reshape(-1), 34963)
            else:
                prim["empty"] = True
        if not b.count:
            g.json["meshes"][mesh]["primitives"] = [p for p in prims if not p.pop("empty", False)]
            continue
        v = (np.concatenate(b.v) - world[:3, 3]) @ turn.T
        n = np.concatenate(b.n) @ world[:3, :3]
        n = n / np.maximum(np.linalg.norm(n, axis=1), 1e-9)[:, None]
        t = np.concatenate(b.t)
        if np.linalg.det(world[:3, :3]) < 0:
            t = t[:, ::-1]
        kind = np.uint16 if len(v) < 65536 else np.uint32
        row = {"attributes": {"POSITION": g.add(v.astype(np.float32)), "NORMAL": g.add(n.astype(np.float32)),
                              "TEXCOORD_0": g.add(np.concatenate(b.uv).astype(np.float32))},
               "indices": g.add(t.reshape(-1).astype(kind), 34963), "material": slot}
        if bones:
            of = np.concatenate(b.of)
            row["attributes"]["JOINTS_0"] = g.add(np.array([x[0] for x in bones])[of].astype(np.uint16))
            row["attributes"]["WEIGHTS_0"] = g.add(np.array([x[1] for x in bones])[of].astype(np.float32))
        prims.append(row)
        g.json["meshes"][mesh]["primitives"] = [p for p in prims if not p.pop("empty", False)]
    if not done:
        return 0
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    g.take_in()
    g.write(out)
    return done


def _one(job):
    try:
        return job[0], fit(*job), None
    except Exception as e:
        return job[0], 0, "%s: %s" % (type(e).__name__, e)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("source")
    ap.add_argument("out")
    ap.add_argument("--jobs", type=int, default=4)
    a = ap.parse_args()
    if os.path.isfile(a.source):
        jobs = [(a.source, a.out)]
    else:
        jobs = [(os.path.join(d, f), os.path.join(a.out, os.path.relpath(os.path.join(d, f), a.source)))
                for d, _, fs in os.walk(a.source) for f in sorted(fs) if f.endswith(".glb")]
    models = lamps = bad = 0
    with ProcessPoolExecutor(a.jobs) as pool:
        for path, n, error in pool.map(_one, jobs):
            bad += error is not None
            models += n > 0
            lamps += n
            if n or error:
                print(os.path.basename(path), error or "%d lamps" % n)
    print("%d of %d models fitted, %d lamps, %d errors" % (models, len(jobs), lamps, bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
