#!/usr/bin/env python3
"""The outside of the hospital and the hangar (22, 23), laid over Astra's finished pieces without opening Blender.

    pip install shapely
    python3 tools/presets/outside.py FROM_DIR TO_DIR      # FROM_DIR: Astra's own GLBs, kept as they were; never the results

Everything that shows inside stays to the letter. Outside, the old skin comes off by part name and a new one goes on: brick on a concrete foot
downstairs, render with a band at every floor upstairs, brick under the windows, hoods and curtains instead of the fins, downpipes; the hangar gets
pale sheet, slate trim and painted bay numbers. Materials: outside_textures.py. Stains are COLOR_0 (the game multiplies it in), and each has a cause:
rain off a band, a sill or a rivet, splash at the ground. Walls come in halves of a 2 m pattern (A, then C), so a long wall never repeats every metre.
In a GLB: x along the wall, y up, +z outside; metres.
"""
import glob
import json
import os
import struct
import sys

import numpy as np

BRICK, RENDER, SHEET, SLATE, CLOTH, CAST, ZINC, IRON = ("FT_N_" + n for n in ("FaceBrick", "WornRender", "PaleSheet", "SlateSteel", "SlateCloth", "BoardCast", "Galvanised", "CastIron"))
LINEN, STEEL, MILKY = "FT_N_Linen", "FT_N_BareSteel", "FT_N_MilkySheet"
FACE = 0.13          # the wall's outer face
DTYPE = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}
WIDE = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


class Glb:
    def __init__(self, path):
        with open(path, "rb") as f:
            raw = f.read()
        n = struct.unpack("<I", raw[12:16])[0]
        self.doc, self.data = json.loads(raw[20:20 + n]), bytearray(raw[28 + n:])

    def read(self, i):
        a = self.doc["accessors"][i]
        v = self.doc["bufferViews"][a["bufferView"]]
        k = WIDE[a["type"]]
        return np.frombuffer(bytes(self.data), DTYPE[a["componentType"]], a["count"] * k, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, k)

    def write(self, a, kind, target):
        while len(self.data) % 4:
            self.data.append(0)
        d = self.doc
        code = {np.dtype(v): k for k, v in DTYPE.items()}[a.dtype]
        d["bufferViews"].append({"buffer": 0, "byteOffset": len(self.data), "byteLength": a.nbytes, "target": target})
        acc = {"bufferView": len(d["bufferViews"]) - 1, "componentType": code, "count": len(a), "type": kind}
        if kind == "VEC3":
            acc["min"], acc["max"] = [float(v) for v in a.min(0)], [float(v) for v in a.max(0)]
        self.data += a.tobytes()
        d["accessors"].append(acc)
        return len(d["accessors"]) - 1

    def material(self, name):
        d = self.doc
        for k, m in enumerate(d["materials"]):
            if m["name"] == name:
                return k
        tex = []
        for kind in ("Normal", "ORM", "BaseColor"):
            t = f"T_{name}_{kind}"
            d["images"].append({"name": t, "uri": f"../textures/{t}.png"})
            d["textures"].append({"sampler": 0, "source": len(d["images"]) - 1})
            tex.append({"index": len(d["textures"]) - 1})
        d["materials"].append({"doubleSided": True, "name": name, "normalTexture": tex[0], "occlusionTexture": tex[1],
                               "pbrMetallicRoughness": {"baseColorTexture": tex[2], "metallicRoughnessTexture": tex[1]}})
        return len(d["materials"]) - 1

    def nodes(self, *names):
        """Mesh nodes whose part name (after the piece's, before .001) is one of these."""
        return [o for o in self.doc["nodes"] if "mesh" in o and o["name"].split(".")[0].split("_")[-1] in names]

    def drop(self, *names):
        for o in self.nodes(*names):
            del o["mesh"]

    def swap(self, old, new, keep=()):
        for o in self.doc["nodes"]:
            if "mesh" in o and o["name"].split(".")[0].split("_")[-1] not in keep and "__Frame" not in o["name"]:
                for q in self.doc["meshes"][o["mesh"]]["primitives"]:
                    if self.doc["materials"][q["material"]]["name"] == old:
                        q["material"] = self.material(new)

    def add(self, name, mat, shape):
        p, n, t, c, f = shape
        d = self.doc
        prim = {"attributes": {"POSITION": self.write(p.astype(np.float32), "VEC3", 34962), "NORMAL": self.write(n.astype(np.float32), "VEC3", 34962),
                               "TEXCOORD_0": self.write(t.astype(np.float32), "VEC2", 34962), "COLOR_0": self.write(c.astype(np.float32), "VEC3", 34962)},
                "indices": self.write(f.astype(np.uint32).reshape(-1, 1), "SCALAR", 34963), "material": self.material(mat)}
        d["meshes"].append({"name": name, "primitives": [prim]})
        d["nodes"].append({"name": name, "mesh": len(d["meshes"]) - 1})
        d["scenes"][0]["nodes"].append(len(d["nodes"]) - 1)

    def save(self, path, piece, old):
        """Under its own piece name, without what nothing uses any more, white where a part has no tone of its own."""
        d = self.doc
        live = [k for k, o in enumerate(d["nodes"]) if "mesh" in o or o.get("children") or "__Frame" in o["name"] or not o.get("dropped")]
        live = [k for k in live if "mesh" in d["nodes"][k] or d["nodes"][k].get("children") or k not in self.gone]
        at = {k: n for n, k in enumerate(live)}
        nodes = []
        for k in live:
            o = dict(d["nodes"][k])
            o["name"] = o["name"].replace(old, piece)
            if "children" in o:
                o["children"] = [at[c] for c in o["children"] if c in at]
            nodes.append(o)
        out = Glb.__new__(Glb)
        out.data = bytearray()
        out.doc = {**d, "nodes": nodes, "meshes": [], "accessors": [], "bufferViews": [], "materials": [], "images": [], "textures": []}
        out.doc["scenes"] = [{**d["scenes"][0], "nodes": [at[c] for c in d["scenes"][0]["nodes"] if c in at]}]
        mats, tex, mesh = {}, {}, {}

        def texture(i):
            if i not in tex:
                t = d["textures"][i]
                out.doc["images"].append(d["images"][t["source"]])
                out.doc["textures"].append({**t, "source": len(out.doc["images"]) - 1})
                tex[i] = len(out.doc["textures"]) - 1
            return tex[i]

        def material(i):
            if i not in mats:
                m = json.loads(json.dumps(d["materials"][i]))
                for box in (m, m.get("pbrMetallicRoughness", {})):
                    for k, v in box.items():
                        if k.endswith("Texture"):
                            v["index"] = texture(v["index"])
                out.doc["materials"].append(m)
                mats[i] = len(out.doc["materials"]) - 1
            return mats[i]

        for o in nodes:
            if "mesh" not in o:
                continue
            if o["mesh"] not in mesh:
                m = d["meshes"][o["mesh"]]
                prims = []
                for q in m["primitives"]:
                    a = {k: out.write(self.read(v), self.doc["accessors"][v]["type"], 34962) for k, v in q["attributes"].items()}
                    if "COLOR_0" not in a:
                        a["COLOR_0"] = out.write(np.ones((d["accessors"][q["attributes"]["POSITION"]]["count"], 3), np.float32), "VEC3", 34962)
                    prims.append({**q, "attributes": a, "indices": out.write(self.read(q["indices"]), "SCALAR", 34963), "material": material(q["material"])})
                out.doc["meshes"].append({**m, "name": m["name"].replace(old, piece), "primitives": prims})
                mesh[o["mesh"]] = len(out.doc["meshes"]) - 1
            o["mesh"] = mesh[o["mesh"]]
        while len(out.data) % 4:
            out.data.append(0)
        out.doc["buffers"] = [{"byteLength": len(out.data)}]
        j = json.dumps(out.doc, separators=(",", ":")).encode()
        j += b" " * (-len(j) % 4)
        with open(path, "wb") as f:
            f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(j) + len(out.data)) + struct.pack("<I4s", len(j), b"JSON") + j
                    + struct.pack("<I4s", len(out.data), b"BIN\0") + bytes(out.data))
        return out


# Shapes: (points, normals, uv, tone, triangles) ------------------------------------------------------------------------
def join(*shapes):
    base, out = 0, [[], [], [], [], []]
    for s in shapes:
        for k in range(4):
            out[k].append(s[k])
        out[4].append(s[4] + base)
        base += len(s[0])
    return tuple(np.concatenate(v) for v in out)


def faces(quads, shift=(0.0, 0.0), tone=(1, 1, 1)):
    """Flat quads, each with its own normal and its own part of the picture at real size (2 m)."""
    p, n, t, f = [], [], [], []
    for q in quads:
        q = np.asarray(q, float)
        nn = np.cross(q[1] - q[0], q[2] - q[0])
        nn /= np.linalg.norm(nn)
        a = int(np.argmax(np.abs(nn)))
        u = q[:, 2 if a == 0 else 0]
        v = q[:, 2] if a == 1 else q[:, 1]
        base = len(p) * 4
        p.append(q), n.append(np.tile(nn, (4, 1))), t.append(np.stack([(u + shift[0]) / 2, -(v + shift[1]) / 2], 1))
        f.append(np.array([[0, 1, 2], [0, 2, 3]]) + base)
    p = np.concatenate(p)
    return p, np.concatenate(n), np.concatenate(t), np.tile(np.float32(tone), (len(p), 1)), np.concatenate(f)


def box(x0, x1, y0, y1, z0, z1, b=0.006, ends=True, **kw):
    """A box with broken edges. ends=False: open runs on into the next cell (no bevel, no cap at x0 and x1)."""
    e = b if ends else 0.0
    ring = [(y0, z0 + b), (y0, z1 - b), (y0 + b, z1), (y1 - b, z1), (y1, z1 - b), (y1, z0 + b), (y1 - b, z0), (y0 + b, z0)]
    q = []
    for k in range(8):
        (ya, za), (yb, zb) = ring[k], ring[(k + 1) % 8]
        q.append([(x0 + e, ya, za), (x1 - e, ya, za), (x1 - e, yb, zb), (x0 + e, yb, zb)])
    q = [r[::-1] if np.dot(np.cross(np.subtract(r[1], r[0]), np.subtract(r[2], r[0])), np.subtract(np.mean(r, 0), ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))) < 0 else r for r in q]
    if ends:
        for x, s in ((x0, -1), (x1, 1)):
            c = [(x, y0 + b, z0 + b), (x, y1 - b, z0 + b), (x, y1 - b, z1 - b), (x, y0 + b, z1 - b)]
            q.append(c if s > 0 else c[::-1])
            inner = [(x, y0 + b, z1 - b), (x, y1 - b, z1 - b), (x, y1 - b, z0 + b), (x, y0 + b, z0 + b)]
            i2 = [(x - s * b, y0 + b, z1), (x - s * b, y1 - b, z1), (x - s * b, y1, z1 - b), (x - s * b, y1, z0 + b), (x - s * b, y1 - b, z0), (x - s * b, y0 + b, z0),
                  (x - s * b, y0, z0 + b), (x - s * b, y0, z1 - b)]
            for k in range(4):
                r = [i2[2 * k], i2[2 * k + 1], inner[(k + 1) % 4], inner[k]]
                q.append(r if s < 0 else r[::-1])
    return faces(q, **kw)


def pipe(path, r, sides=20, tone=(1, 1, 1)):
    """A round pipe along points; softly shaded."""
    path = np.asarray(path, float)
    p, n, t = [], [], []
    run = 0.0
    for k, c in enumerate(path):
        d = path[min(k + 1, len(path) - 1)] - path[max(k - 1, 0)]
        d /= np.linalg.norm(d)
        a = np.cross(d, (1.0, 0, 0) if abs(d[0]) < 0.9 else (0, 1.0, 0))
        a /= np.linalg.norm(a)
        b = np.cross(d, a)
        run += np.linalg.norm(c - path[k - 1]) if k else 0
        w = np.linspace(0, 2 * np.pi, sides + 1)[:, None]
        nn = np.cos(w) * a + np.sin(w) * b
        p.append(c + nn * r), n.append(nn), t.append(np.stack([w[:, 0] * r / 2, np.full(sides + 1, run / 2)], 1))
    f = []
    for k in range(len(path) - 1):
        for s in range(sides):
            i = k * (sides + 1) + s
            f += [[i, i + 1, i + sides + 2], [i, i + sides + 2, i + sides + 1]]
    p = np.concatenate(p)
    return p, np.concatenate(n), np.concatenate(t), np.tile(np.float32(tone), (len(p), 1)), np.array(f)


def turned(s, how):
    """The shape turned so that +z becomes -x (the second arm of a corner)."""
    if how == 0:
        return s
    m = np.array([[0, 0, -1.0], [0, 1, 0], [1, 0, 0]])
    return (s[0] @ m.T, s[1] @ m.T, *s[2:])


# Stains -----------------------------------------------------------------------------------------------------------------
DICE = np.random.default_rng(2223)
WAVES = [(int(a), int(b), c, d) for a, b, c, d in zip(DICE.integers(1, 7, 14), DICE.integers(1, 9, 14), DICE.random(14) * 6.28, DICE.random(14) * 6.28)]
RUNS = [(x, w, s, n) for x, w, s, n in zip(DICE.random(26) * 2, 0.012 + DICE.random(26) ** 2 * 0.06, 0.25 + 0.75 * DICE.random(26), 0.25 + DICE.random(26) ** 2 * 1.9)]


def slow(u, y):
    """-1 to 1, slow, and the same again after 2 m."""
    t = sum(np.sin(np.pi * a * u + c + 1.3 * np.sin(np.pi * b * y / 1.5 + d)) / (1 + a) for a, b, c, d in WAVES)
    return t / 2.6


def runs(u, y, top, strength=1.0, seed=0, length=1.0):
    """How wet each point gets from rain that runs down from an edge at height top."""
    t = np.zeros_like(u)
    down = top - y
    for x, w, s, n in RUNS:
        x = (x + seed * 0.37) % 2
        off = np.abs((u - x + 1) % 2 - 1) + 0.0
        t = np.maximum(t, s * np.exp(-(off / (w * (1 + 0.35 * np.clip(down, 0, 2)))) ** 2) * np.clip(1 - down / (n * length), 0, 1) ** 0.7)
    return np.where(down >= -0.001, t * strength, 0)


def mix(tone, to, k):
    return tone * (1 - k[..., None]) + tone * np.float32(to) * k[..., None]


DIRT, RUST, MOSS, DUST = (0.52, 0.49, 0.44), (0.62, 0.42, 0.29), (0.55, 0.62, 0.40), (0.80, 0.72, 0.60)


def skin(x0, x1, y0, y1, shift, stain, relief=None, dx=0.04, dy=0.05, z=FACE, dv=0.0):
    """A wall face as a fine grid: relief(u, y) moves it in, stain(u, y) colours it. u = place in the 2 m pattern."""
    def cuts(a, b, d, extra=()):
        v = np.linspace(a, b, max(2, int(round((b - a) / d)) + 1))
        return np.unique(np.round(np.concatenate([v, [e for e in extra if a < e < b]]), 5))
    lines = [g + e for g in GROOVES for e in (-0.012, -0.007, 0.007, 0.012)] if relief else []
    xs, ys = cuts(x0, x1, dx), cuts(y0, y1, dy, lines)
    X, Y = np.meshgrid(xs, ys)
    u = X + 0.5 + shift
    Z = np.full_like(X, z) - (relief(u, Y) if relief else 0)
    p = np.stack([X, Y, Z], -1)
    gy = np.gradient(Z, ys, axis=0) if len(ys) > 2 else np.zeros_like(Z)
    n = np.stack([np.zeros_like(Z), -gy, np.ones_like(Z)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    h, w = X.shape
    i = np.arange(h * w).reshape(h, w)
    a, b, c, d = i[:-1, :-1].ravel(), i[:-1, 1:].ravel(), i[1:, 1:].ravel(), i[1:, :-1].ravel()
    return (p.reshape(-1, 3), n.reshape(-1, 3), np.stack([u / 2, -(Y + dv) / 2], -1).reshape(-1, 2), np.clip(stain(u, Y), 0, 1).reshape(-1, 3),
            np.concatenate([np.stack([a, b, c], 1), np.stack([a, c, d], 1)]))


GROOVES = (0.70, 1.65, 2.60)   # shadow joints of the render: sill, middle and head of the windows
BAND = 2.74                    # the band at every floor


def groove(u, y):
    g = np.zeros_like(y)
    for at in GROOVES:
        g = np.maximum(g, 0.012 * np.clip((0.012 - np.abs(y - at)) / 0.005, 0, 1))
    return g


def stain_render(seed, foot=True):
    def f(u, y):
        t = np.ones((*u.shape, 3)) * (0.95 + 0.055 * slow(u, y))[..., None]
        t = mix(t, DIRT, 0.55 * runs(u, y, BAND, 1, seed))
        for g in GROOVES:                                     # dust and wet sit in the joints and just under them
            t = mix(t, DIRT, 0.55 * np.clip(1 - np.abs(y - g) / 0.013, 0, 1) + 0.22 * runs(u, y, g, 1, seed + 3, 0.3))
        return mix(t, DUST, 0.42 * np.clip(1 - y / (0.30 + 0.10 * slow(u, y * 0 + 1)), 0, 1))   # what splashes up from the band below
    return f


def stain_brick(seed, top, foot=None):
    def f(u, y):
        t = np.ones((*u.shape, 3)) * (0.93 + 0.07 * slow(u, y + 2))[..., None]
        t = mix(t, (0.60, 0.57, 0.53), 0.6 * runs(u, y, top, 1, seed, 0.8))
        white = np.clip(slow(u + 0.6, y * 1.4) - 0.35, 0, 1) * np.clip(1 - np.abs(y - 1.0) / 0.7, 0, 1) if foot else 0 * u
        t = t + 0.10 * white[..., None]
        return mix(t, (0.62, 0.60, 0.52), 0.6 * np.clip(1 - (y - foot) / (0.28 + 0.12 * slow(u, y * 0)), 0, 1)) if foot else t
    return f


def stain_foot(seed):
    def f(u, y):
        t = np.ones((*u.shape, 3)) * (np.float32([0.90, 0.93, 0.93]) * (0.95 + 0.06 * slow(u, y))[..., None])
        t = mix(t, DIRT, 0.6 * np.clip(1 - y / (0.26 + 0.10 * slow(u, y * 0)), 0, 1))
        return mix(t, MOSS, 0.75 * np.clip(1 - y / (0.13 + 0.10 * slow(u + 0.7, y * 0)), 0, 1))
    return f


def stain_band(seed):
    return lambda u, y: mix(np.ones((*u.shape, 3)) * np.float32([0.93, 0.95, 0.94]) * (0.96 + 0.05 * slow(u, y))[..., None], DIRT, 0.7 * runs(u, y, 2.99, 1, seed + 5, 0.35))


# The hospital's walls ------------------------------------------------------------------------------------------------------
def upper(g, x0, x1, shift, seed, how=0, tag=""):
    """Render with joints from the floor line to the band, the band itself, and the wall's body behind."""
    add = lambda n, m, s: g.add(g.name + "_" + n + tag, m, turned(s, how))
    add("Body", RENDER, box(x0, x1, 0.052, 2.74, -0.10, FACE - 0.014, ends=False))
    add("RenderCoat", RENDER, skin(x0, x1, 0.052, 2.74, shift, stain_render(seed), groove))
    band(add, x0, x1, shift, seed)


def band(add, x0, x1, shift, seed):
    add("BandBody", CAST, box(x0, x1, BAND, 3.0, -0.10, 0.183, b=0.012, ends=False))
    add("BandFace", CAST, skin(x0, x1, BAND + 0.012, 2.988, shift, stain_band(seed), z=0.1845, dv=0.31))
    add("BandDrip", ZINC, box(x0, x1, 2.725, BAND - 0.001, 0.150, 0.166, b=0.003, ends=False))


def brick(g, x0, x1, y0, y1, shift, seed, how=0, tag="", foot=None, top=None):
    add = lambda n, m, s: g.add(g.name + "_" + n + tag, m, turned(s, how))
    add("BrickBody", BRICK, box(x0, x1, y0, y1, -0.10, FACE - 0.006, ends=False, shift=(0.5 + shift, 0)))
    add("BrickFace", BRICK, skin(x0, x1, y0, y1, shift, stain_brick(seed, top or y1, foot)))


def ground(g, x0, x1, shift, seed, how=0, tag="", to=2.70):
    """Concrete foot and brick up to the string course."""
    add = lambda n, m, s: g.add(g.name + "_" + n + tag, m, turned(s, how))
    add("FootBody", CAST, box(x0, x1, 0.0, 0.44, -0.10, 0.168, b=0.014, ends=False))
    add("FootFace", CAST, skin(x0, x1, 0.0, 0.424, shift, stain_foot(seed), z=0.1695))
    brick(g, x0, x1, 0.441, to, shift, seed, how, tag, foot=0.44, top=to)


def downpipe(g, x, low):
    """Zinc pipe in front of the bands, on straps; at the ground it kicks out over a shoe."""
    z = 0.315
    path = [(x, 3.0, z), (x, 0.0, z)] if not low else [(x, 3.0, z), (x, 0.30, z), (x, 0.22, z + 0.008), (x, 0.16, z + 0.035), (x, 0.11, z + 0.085), (x, 0.085, z + 0.13)]
    g.add(g.name + "_Leader", ZINC, pipe(path, 0.047))
    for k, y in enumerate((0.55, 1.55, 2.60)):
        g.add(f"{g.name}_PipeStrap.{k}", SLATE, join(pipe([(x, y - 0.018, z), (x, y + 0.018, z)], 0.0525), box(x - 0.012, x + 0.012, y - 0.012, y + 0.012, FACE + 0.001, z - 0.05, b=0.002),
                                                     box(x - 0.045, x + 0.045, y - 0.03, y + 0.03, FACE + 0.001, FACE + 0.008, b=0.002)))
        g.add(f"{g.name}_PipeScrew.{k}", STEEL, join(*(box(x + s * 0.032 - 0.006, x + s * 0.032 + 0.006, y - 0.006, y + 0.006, FACE + 0.0085, FACE + 0.013, b=0.002) for s in (-1, 1))))
    g.add(g.name + "_PipeCollar", ZINC, join(*(pipe([(x, a, z), (x, a + 0.05, z)], 0.0545) for a in ((0.92, 2.90) if low else (2.90,)))))


def sill(g, hood):
    """Under the pane a cast sill that throws the rain clear; over it a cast hood on the sunny side."""
    cast = (0.93, 0.95, 0.94)
    g.add(g.name + "_CastSill", CAST, box(-0.5, 0.5, 0.585, 0.658, -0.09, 0.225, b=0.01, ends=False, tone=cast))
    if hood:
        g.add(g.name + "_Hood", CAST, join(box(-0.5, 0.5, 2.625, 2.70, -0.09, 0.47, b=0.012, ends=False, tone=cast), box(-0.5, 0.5, 2.60, 2.6245, 0.425, 0.455, b=0.005, ends=False, tone=cast)))
        g.add(g.name + "_HoodCap", ZINC, join(box(-0.5, 0.5, 2.7005, 2.706, 0.19, 0.478, b=0.002, ends=False), box(-0.5, 0.5, 2.672, 2.7055, 0.4705, 0.478, b=0.002, ends=False)))


def curtain(g, x0, x1, seed):
    """An undyed cloth drawn to one side: real folds, a hem, hanging from a rail."""
    w = np.linspace(0, 1, 90)
    ys = np.linspace(0.80, 2.555, 26)
    W, Y = np.meshgrid(w, ys)
    folds = 4 if x1 - x0 < 0.35 else 5
    d = (2.555 - Y) / 1.75
    X = x0 + (x1 - x0) * W + 0.008 * np.sin(2 * np.pi * folds * W + seed) * d
    Z = -0.095 + 0.021 * (0.75 + 0.35 * d) * np.sin(2 * np.pi * folds * W + 0.5 * np.sin(5 * W + seed) + 0.5 * d)
    p = np.stack([X, Y, Z], -1)
    n = np.cross(np.gradient(p, axis=1), np.gradient(p, axis=0))
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    h, k = X.shape
    i = np.arange(h * k).reshape(h, k)
    a, b, c, e = i[:-1, :-1].ravel(), i[:-1, 1:].ravel(), i[1:, 1:].ravel(), i[1:, :-1].ravel()
    tone = np.ones((h, k, 3)) * (0.97 + 0.03 * np.clip((Z + 0.095) / 0.021, -1, 1))[..., None]
    g.add(g.name + "_Curtain", LINEN, (p.reshape(-1, 3), n.reshape(-1, 3), np.stack([W * 0.7, -Y / 2], -1).reshape(-1, 2), tone.reshape(-1, 3),
                                      np.concatenate([np.stack([a, b, c], 1), np.stack([a, c, e], 1)])))
    g.add(g.name + "_CurtainRail", STEEL, pipe([(-0.468, 2.575, -0.095), (0.468, 2.575, -0.095)], 0.009, 12))


def service(g):
    """Where the cables come out: a meter cabinet, its conduits and a tap."""
    x = 0.12
    g.add(g.name + "_Cabinet", SLATE, join(box(x - 0.21, x + 0.21, 0.95, 1.60, FACE + 0.001, 0.29, b=0.008), box(x - 0.195, x + 0.195, 0.965, 1.585, 0.2905, 0.302, b=0.004),
                                           box(x - 0.235, x + 0.235, 1.601, 1.622, FACE + 0.001, 0.325, b=0.004)))
    g.add(g.name + "_CabinetLock", STEEL, join(box(x + 0.145, x + 0.17, 1.22, 1.33, 0.3025, 0.318, b=0.003), *(box(x - 0.192, x - 0.172, y, y + 0.07, 0.3025, 0.312, b=0.003) for y in (1.05, 1.43))))
    g.add(g.name + "_Conduit", ZINC, join(*(pipe([(x + s, 0.02, 0.193 + (0.01 if s else 0)), (x + s, 0.44, 0.193 + (0.01 if s else 0)), (x + s, 0.50, 0.17), (x + s, 0.949, 0.17)], 0.0125, 12) for s in (-0.12, -0.075, 0.03)),
                                          pipe([(x - 0.1, 1.623, 0.165), (x - 0.1, 2.69, 0.165)], 0.0125, 12)))
    g.add(g.name + "_ConduitClip", STEEL, join(*(box(x + a - 0.03, x + a + 0.03, y - 0.009, y + 0.009, FACE + 0.001, 0.19, b=0.003) for a, y in ((-0.12, 0.72), (-0.075, 0.76), (0.03, 0.72), (-0.1, 1.95), (-0.1, 2.45)))))
    g.add(g.name + "_Tap", "FT_N_Brass", join(pipe([(-0.33, 0.70, FACE + 0.001), (-0.33, 0.70, 0.22), (-0.33, 0.685, 0.245), (-0.33, 0.655, 0.25)], 0.011, 12), box(-0.365, -0.295, 0.735, 0.747, 0.19, 0.205, b=0.003),
                                              pipe([(-0.33, 0.70, 0.197), (-0.33, 0.737, 0.197)], 0.006, 8)))


OUTER_H = ("FloatCoat", "Render", "RainReveal", "Reveal", "Drip")
OLD_FINS = ("Ferrule", "Return", "Shoe", "Teak", "WeatheredEnd", "Web")


def floor_line(g, x0, x1, how=0, tag=""):
    """The shadow joint over the band below: zinc in a slot."""
    g.add(g.name + "_FloorJoint" + tag, ZINC, turned(box(x0, x1, 0.0, 0.0515, -0.10, 0.112, b=0.003, ends=False), how))


def h_wall(g, shift, seed, pipe_at=None):
    g.drop(*OUTER_H)
    floor_line(g, -0.5, 0.5)
    upper(g, -0.5, 0.5, shift, seed)
    if pipe_at is not None:
        downpipe(g, pipe_at, False)


def h_base(g, shift, seed, pipe_at=None):
    g.drop("FormCast", "Chase", "Bead", "Leader", "SlipJoint", "StandOff", "Tab")
    ground(g, -0.5, 0.5, shift, seed)
    if pipe_at is not None:
        downpipe(g, pipe_at, True)


def h_window(g, shift, seed, hood, fin, side=0):
    g.drop(*OUTER_H, *(OLD_FINS if fin else ()))
    if fin:                               # the fins' nuts and washers went with them; the frame's studs stay
        g.drop("Nut", "Washer", "Pin")
    floor_line(g, -0.5, 0.5)
    brick(g, -0.5, 0.5, 0.052, 0.584, shift, seed, top=0.584)
    g.add(g.name + "_Lintel", RENDER, join(box(-0.5, 0.5, 2.60, 2.74, -0.10, FACE - 0.004, ends=False), skin(-0.5, 0.5, 2.60, 2.74, shift, lambda u, y: np.ones((*u.shape, 3)) * 0.93)))
    band(lambda n, m, s: g.add(g.name + "_" + n, m, s), -0.5, 0.5, shift, seed)
    sill(g, hood)
    if side:
        curtain(g, *((-0.465, -0.14) if side < 0 else (0.10, 0.465)), seed)


def h_window_base(g, shift, seed):
    g.drop("FormCast", "Lintel")
    g.add(g.name + "_FootBody", CAST, box(-0.5, 0.5, 0.0, 0.44, -0.10, 0.168, b=0.014, ends=False))
    g.add(g.name + "_FootFace", CAST, skin(-0.5, 0.5, 0.0, 0.424, shift, stain_foot(seed), z=0.1695))
    brick(g, -0.5, 0.5, 0.441, 0.584, shift, seed, foot=0.44)
    sill(g, False)
    g.add(g.name + "_CastLintel", CAST, join(box(-0.5, 0.5, 2.60, 2.70, -0.10, 0.150, b=0.01, ends=False, tone=(0.93, 0.95, 0.94))))


# The hangar ----------------------------------------------------------------------------------------------------------------
def cut(shape, axis, at):
    """The same surface with its triangles split along planes, so that tone can change there."""
    p, n, t, f = shape
    tri = np.concatenate([p, n, t], 1)[f]
    for c in at:
        d = tri[:, :, axis] - c
        hit = (d.min(1) < -1e-5) & (d.max(1) > 1e-5)
        keep, out = [tri[~hit]], []
        for v, e in zip(tri[hit], d[hit]):
            s = np.where(np.abs(e) < 1e-5, 0, np.sign(e))
            for side in (-1, 1):
                poly = []
                for k in range(3):
                    a, b = k, (k + 1) % 3
                    if s[a] * side >= 0:
                        poly.append(v[a])
                    if s[a] * s[b] < 0:
                        w = e[a] / (e[a] - e[b])
                        poly.append(v[a] + (v[b] - v[a]) * w)
                out += [np.stack([poly[0], poly[k], poly[k + 1]]) for k in range(1, len(poly) - 1)]
        tri = np.concatenate(keep + ([np.stack(out)] if out else []))
    v = tri.reshape(-1, 8)
    u, back = np.unique(np.round(v, 5), axis=0, return_inverse=True)
    return u[:, :3], u[:, 3:6], u[:, 6:], back.reshape(-1, 3)


STRIPE = (2.38, 2.86)


def sheet_tone(g, shift, seed, top):
    """Rain and rust on every sheet of this piece, and the painted band under the eaves."""
    for o in list(g.doc["nodes"]):
        part = o["name"].split(".")[0].split("_")[-1]
        if "mesh" not in o or part not in ("TrapezoidalSheet", "CornerCover", "Press"):
            continue
        prims = []
        for q in g.doc["meshes"][o["mesh"]]["primitives"]:
            a = q["attributes"]
            p, n, t = (g.read(a[k]).astype(float) for k in ("POSITION", "NORMAL", "TEXCOORD_0"))
            move = np.array(o.get("translation", [0, 0, 0]), float)
            f = g.read(q["indices"]).reshape(-1, 3).astype(int)
            low, high = p[:, 1].min() + move[1], p[:, 1].max() + move[1]
            at = [y for y in np.arange(0.12, 3.0, 0.24) if low < y < high] + [y for y in STRIPE if top and low < y < high]
            if part == "TrapezoidalSheet" and not o.get("rotation"):
                p, n, t, f = cut((p, n, t, f), 1, np.array(at) - move[1])
            q0 = p + move if not o.get("rotation") else p
            u = np.where(np.abs(n[:, 0]) > 2, q0[:, 2], q0[:, 0] - q0[:, 2] * (part != "TrapezoidalSheet" or g.corner)) + 0.5 + shift
            y = q0[:, 1]
            t = t + np.array([shift / 2, 0.0])
            tone = np.ones((len(p), 3)) * (0.95 + 0.06 * slow(u, y))[:, None]
            tone = mix(tone, (0.66, 0.64, 0.60), 0.45 * runs(u, y, 3.0, 1, seed + (0 if top else 2), 1.3))
            for line in ((0.77, 2.27) if top else (0.93, 2.27)):
                tone = mix(tone, RUST, 0.09 * runs(u, y, line, 1, seed + int(line * 10), 0.7))
            if not top:
                tone = mix(tone, DUST, 0.45 * np.clip(1 - (y - 0.6) / (0.35 + 0.15 * slow(u, y * 0)), 0, 1))
            if top:                      # the band is painted, so its edge is sharp: the cut ran along it
                inside = (y > STRIPE[0] - 1e-4) & (y < STRIPE[1] + 1e-4)
                tri_y = y[f].mean(1)
                stripe = (tri_y > STRIPE[0]) & (tri_y < STRIPE[1])
                p, n, t, tone, f = split(p, n, t, tone, f, stripe, inside)
            prims.append({**q, "attributes": {"POSITION": g.write(p.astype(np.float32), "VEC3", 34962), "NORMAL": g.write(n.astype(np.float32), "VEC3", 34962),
                                             "TEXCOORD_0": g.write(t.astype(np.float32), "VEC2", 34962), "COLOR_0": g.write(np.clip(tone, 0, 1).astype(np.float32), "VEC3", 34962)},
                          "indices": g.write(f.astype(np.uint32).reshape(-1, 1), "SCALAR", 34963)})
        g.doc["meshes"].append({"name": o["name"], "primitives": prims})
        o["mesh"] = len(g.doc["meshes"]) - 1


def split(p, n, t, tone, f, stripe, _):
    """Triangles in the painted band get corners of their own, in slate."""
    a, ia = np.unique(f[~stripe], return_inverse=True)
    b, ib = np.unique(f[stripe], return_inverse=True)
    paint = tone[b] * np.float32([0.36, 0.42, 0.47])
    return (np.concatenate([p[a], p[b]]), np.concatenate([n[a], n[b]]), np.concatenate([t[a], t[b]]), np.concatenate([tone[a], paint]),
            np.concatenate([ia.reshape(-1, 3), ib.reshape(-1, 3) + len(a)]))


def a_shell(g, shift=0, seed=0, top=False):
    g.swap("FT_N_GreenSteel", SLATE)
    g.swap("FT_N_HallSteel", SHEET)
    g.swap("FT_N_EvenCloth", CLOTH)
    sheet_tone(g, shift, seed, top)
    for o in g.nodes("Plinth"):      # the concrete is darker than the sheet over it, and wet and green at the ground
        for q in g.doc["meshes"][o["mesh"]]["primitives"]:
            p, n, t = (g.read(q["attributes"][k]).astype(float) for k in ("POSITION", "NORMAL", "TEXCOORD_0"))
            move = np.array(o.get("translation", [0, 0, 0]), float)
            p, n, t, f = cut((p, n, t, g.read(q["indices"]).reshape(-1, 3).astype(int)), 1, np.arange(0.06, 0.6, 0.06) - move[1])
            p, n, t, f = cut((p, n, t, f), 0, np.arange(-0.45, 0.5, 0.05) - move[0])
            q0 = p + move
            q["attributes"]["COLOR_0"] = None
            q["attributes"].update({"POSITION": g.write(p.astype(np.float32), "VEC3", 34962), "NORMAL": g.write(n.astype(np.float32), "VEC3", 34962), "TEXCOORD_0": g.write(t.astype(np.float32), "VEC2", 34962),
                                    "COLOR_0": g.write((stain_foot(seed)(q0[:, 0] + 0.5 + shift, q0[:, 1]) * 0.74).clip(0, 1).astype(np.float32), "VEC3", 34962)})
            q["indices"] = g.write(f.astype(np.uint32).reshape(-1, 1), "SCALAR", 34963)


def dusty(g):
    """What the wheels and the rain throw at the foot of the door, the same at both edges of a cell: fourteen stand side by side."""
    for o in g.nodes("Curtain"):
        for q in g.doc["meshes"][o["mesh"]]["primitives"]:
            p = g.read(q["attributes"]["POSITION"]).astype(float)
            y = p[:, 1] - p[:, 1].min()
            k = np.clip(1 - y / (0.75 + 0.12 * np.cos(2 * np.pi * p[:, 0]) + 0.08 * np.cos(6 * np.pi * p[:, 0])), 0, 1)
            tone = 0.82 + 0.10 * np.cos(2 * np.pi * y / 0.72)[:, None] * np.ones(3)
            q["attributes"]["COLOR_0"] = g.write(np.clip(tone * (1 - k[:, None]) + np.float32([1.0, 0.86, 0.70]) * k[:, None], 0, 1).astype(np.float32), "VEC3", 34962)


def number(g, digit, source):
    """A figure painted on the folded sheet: cut from the sheet's own surface, a hair in front of it, thin where the paint has worn."""
    from shapely.geometry import LineString, Polygon
    from shapely.ops import unary_union
    if digit == 1:
        line = [LineString([(0.10, -0.95), (0.10, 0.95)]), LineString([(0.10, 0.95), (-0.32, 0.55)]), LineString([(-0.34, -0.95), (0.54, -0.95)])]
    else:
        arc = [(0.42 * np.cos(a), 0.53 + 0.42 * np.sin(a)) for a in np.linspace(np.radians(168), np.radians(-32), 40)]
        line = [LineString(arc + [(-0.44, -0.95)]), LineString([(-0.44, -0.95), (0.50, -0.95)])]
    shape = unary_union([s.buffer(0.145, cap_style=3, join_style=2) for s in line])
    y0 = 4.35                                       # its middle: the upper wall, over the heads
    src = next(o for o in source.nodes("TrapezoidalSheet"))
    q = source.doc["meshes"][src["mesh"]]["primitives"][0]
    p = source.read(q["attributes"]["POSITION"]).astype(float) + np.array(src.get("translation", [0, 0, 0]), float)
    f = source.read(q["indices"]).reshape(-1, 3)
    nn = source.read(q["attributes"]["NORMAL"])
    P, N, T, C, F = [], [], [], [], []
    front = [t for t in f if nn[t][:, 2].mean() > 0.2 and np.ptp(p[t][:, 1]) > 1]
    for cell in (-1, 0, 1):
        for t in front:
            v = p[t] + (cell, 0, 0)
            tri = Polygon([(a, (b - 1.5) * 100) for a, b, _ in v]).buffer(0)
            xa, xb = v[:, 0].min(), v[:, 0].max()
            if xb - xa < 1e-5 or tri.is_empty:
                continue
            # the sheet runs straight up, so its depth and slope depend on x alone
            k0, k1 = v[:, 0].argmin(), v[:, 0].argmax()
            strip = Polygon([(xa, -2), (xb, -2), (xb, 2), (xa, 2)]).intersection(shape)
            key = (round(xa, 4), round(xb, 4))
            if strip.is_empty or key in seen_strips.setdefault(digit, set()):
                continue
            seen_strips[digit].add(key)
            for part in getattr(strip, "geoms", [strip]):
                if part.geom_type != "Polygon" or part.area < 1e-6:
                    continue
                ring = np.array(part.exterior.coords)[:-1]
                if part.exterior.is_ccw is False:
                    ring = ring[::-1]
                # monotone in y between two uprights: rows across, so that wear can vary down the figure
                left = sorted(b for a, b in ring if abs(a - xa) < 1e-6)
                right = sorted(b for a, b in ring if abs(a - xb) < 1e-6)
                if len(left) < 1 or len(right) < 1:
                    continue
                rows = max(2, int(max(left[-1] - left[0], right[-1] - right[0]) / 0.05) + 1)
                s = np.linspace(0, 1, rows)
                L, R = left[0] + (left[-1] - left[0]) * s, right[0] + (right[-1] - right[0]) * s
                za, zb = v[k0, 2], v[k1, 2]
                normal = np.array([za - zb, 0, xb - xa])
                normal /= np.linalg.norm(normal)
                base = len(P)
                for yy, x, z in [(a, xa, za) for a in L] + [(b, xb, zb) for b in R]:
                    lap = min((x + 0.5) % 1, 1 - (x + 0.5) % 1) < 0.024                 # two sheets lie over one another here
                    P.append(np.array([x, yy + y0, z]) + normal * (0.0062 if lap else 0.0016)), N.append(normal), T.append((x / 2, -yy / 2))
                    wear = 0.92 + 0.10 * slow(np.array(x), np.array(yy)) - 0.25 * runs(np.array(x + 0.4), np.array(yy), 1.1, 1, 4, 1.2)
                    C.append(np.float32([0.95, 0.97, 1.0]) * float(np.clip(wear, 0, 1)))
                for r in range(rows - 1):
                    F += [[base + r, base + rows + r, base + rows + r + 1], [base + r, base + rows + r + 1, base + r + 1]]
    g.add(g.name + "_Paint", SLATE, (np.array(P), np.array(N), np.array(T), np.array(C), np.array(F)))
    g.add(g.name + "__Frame", SLATE, (np.array(P), np.array(N), np.array(T), np.array(C) * 0.7, np.array(F)))   # half built: the first coat


seen_strips = {}
JOBS = {   # piece: (Astra's piece it is made from, what happens to it)
    "FT_H_Wall_A": ("FT_H_Wall_A", lambda g: h_wall(g, 0, 0)), "FT_H_Wall_C": ("FT_H_Wall_A", lambda g: h_wall(g, 1, 0)),
    "FT_H_Wall_B": ("FT_H_Wall_B", lambda g: h_wall(g, 0, 7, -0.33)),
    "FT_H_Base_A": ("FT_H_Base_A", lambda g: h_base(g, 0, 1)), "FT_H_Base_C": ("FT_H_Base_A", lambda g: h_base(g, 1, 1)),
    "FT_H_Base_B": ("FT_H_Base_B", lambda g: h_base(g, 0, 8, -0.33)), "FT_H_Base_D": ("FT_H_Base_A", lambda g: (h_base(g, 1, 5), service(g))),
    "FT_H_Window": ("FT_H_Window", lambda g: h_window(g, 0, 2, False, False)),
    "FT_H_WindowFin": ("FT_H_WindowFin", lambda g: h_window(g, 0, 2, True, True, -1)), "FT_H_WindowFin_C": ("FT_H_Window", lambda g: h_window(g, 1, 2, True, False)),
    "FT_H_WindowBase": ("FT_H_WindowBase", lambda g: h_window_base(g, 0, 3)),
    "FT_H_Corner": ("FT_H_Corner", lambda g: (g.drop(*OUTER_H), [(floor_line(g, a, b, h, t), upper(g, a, b, 0, 4 + h, h, t)) for a, b, h, t in ((0.2505, 0.5, 0, ".0"), (-0.5, -0.2505, 1, ".1"))])),
    "FT_H_Tee": ("FT_H_Tee", lambda g: (g.drop(*OUTER_H), [(floor_line(g, a, b, 0, t), upper(g, a, b, 0, 4, 0, t)) for a, b, t in ((-0.5, -0.2505, ".0"), (0.2505, 0.5, ".1"))])),
    "FT_H_CornerBase": ("FT_H_CornerBase", lambda g: (pier_only(g), [ground(g, a, b, 0, 4 + h, h, t) for a, b, h, t in ((0.2505, 0.5, 0, ".0"), (-0.5, -0.2505, 1, ".1"))])),
    "FT_H_TeeBase": ("FT_H_TeeBase", lambda g: (pier_only(g), [ground(g, a, b, 0, 4, 0, t) for a, b, t in ((-0.5, -0.2505, ".0"), (0.2505, 0.5, ".1"))])),
    "FT_A_Wall_A": ("FT_A_Wall_A", lambda g: a_shell(g, 0, 1)), "FT_A_Wall_C": ("FT_A_Wall_A", lambda g: a_shell(g, 1, 1)), "FT_A_Wall_B": ("FT_A_Wall_B", lambda g: a_shell(g, 0, 6)),
    "FT_A_Top_A": ("FT_A_Top_A", lambda g: a_shell(g, 0, 2, True)), "FT_A_Top_C": ("FT_A_Top_A", lambda g: a_shell(g, 1, 2, True)), "FT_A_Top_B": ("FT_A_Top_B", lambda g: a_shell(g, 0, 7, True)),
    "FT_A_TopLight": ("FT_A_TopLight", lambda g: (clear_pane(g), a_shell(g, 0, 3, True))), "FT_A_Corner": ("FT_A_Corner", lambda g: a_shell(g, 0, 4)), "FT_A_CornerTop": ("FT_A_CornerTop", lambda g: a_shell(g, 0, 5, True)),
    "FT_A_Tee": ("FT_A_Tee", lambda g: a_shell(g, 0, 1)), "FT_A_TeeTop": ("FT_A_TeeTop", lambda g: a_shell(g, 0, 2, True)), "FT_A_Door": ("FT_A_Door", lambda g: a_shell(g, 0, 5)),
}
PLAIN = {   # only the paint changes
    "FT_N_GreenSteel": ("FT_H_DoorGlass", "FT_H_DoorBay", "FT_H_Canopy", "FT_H_Parapet", "FT_H_ParapetCorner", "FT_H_RoofPlant", "FT_A_BigDoor", "FT_A_BigDoorHead", "FT_A_Roof", "FT_A_RoofEdge",
                        "FT_A_RoofCorner", "FT_A_RoofTruss", "FT_A_RoofSky", "FT_A_RoofLamp", "FT_A_Windsock"),
}


def clear_pane(g):
    """One plain pane a cell: the wire in the glass and the two bars across it go, they read as a prison from the ground."""
    g.drop("Warp", "Weft", "Glass")
    g.add(g.name + "_Glass", "FT_N_Glass", box(-0.472, 0.472, 0.952, 2.448, 0.019, 0.031, b=0.002))
    for o in g.nodes("Mullion", "Cover", "Gasket", "Seal", "Bead", "Rivet"):
        p = np.concatenate([g.read(q["attributes"]["POSITION"]) for q in g.doc["meshes"][o["mesh"]]["primitives"]]) + np.array(o.get("translation", [0, 0, 0]))
        lo, hi = p.min(0), p.max(0)
        if max(abs(lo[0]), abs(hi[0])) < 0.30 and lo[1] > 0.88 and hi[1] < 2.53 and (hi[1] - lo[1] > 1 or "Rivet" in o["name"]):
            del o["mesh"]


def pier_only(g):
    """Of the ground floor's three castings only the pier stays."""
    for o in g.nodes("FormCast"):
        lo, hi = [], []
        for q in g.doc["meshes"][o["mesh"]]["primitives"]:
            a = g.doc["accessors"][q["attributes"]["POSITION"]]
            lo.append(a["min"][1]), hi.append(a["max"][1])
        if max(hi) - min(lo) < 2.9:
            del o["mesh"]


def entry(piece, old, base, glb):
    """The piece's line for make_preset.py: Astra's, with what the new outside changed. Bounds in Blender's axes, the front at -Y."""
    lo, hi, tris = np.full(3, 9.0), np.full(3, -9.0), 0
    frame = piece + "__Frame"
    for o in glb.doc["nodes"]:
        if "mesh" not in o or o["name"].startswith(frame):
            continue
        for q in glb.doc["meshes"][o["mesh"]]["primitives"]:
            a = glb.doc["accessors"][q["attributes"]["POSITION"]]
            tris += glb.doc["accessors"][q["indices"]]["count"] // 3
            if not o.get("rotation") and not o.get("children"):
                s, t = np.array(o.get("scale", [1, 1, 1])), np.array(o.get("translation", [0, 0, 0]))
                lo, hi = np.minimum(lo, np.array(a["min"]) * s + t), np.maximum(hi, np.array(a["max"]) * s + t)
    new = json.loads(json.dumps(old).replace(base, piece))
    if any(o["name"].startswith(frame) for o in glb.doc["nodes"]):
        new["frame"] = frame
    else:
        new.pop("frame", None)
    if piece in JOBS or "Number" in piece or piece == "FT_H_Sign":
        new["bounds"] = [[round(float(v), 4) for v in (lo[0], -hi[2], lo[1])], [round(float(v), 4) for v in (hi[0], -lo[2], hi[1])]]
    return {**new, "tris": tris, "materials": [m["name"] for m in glb.doc["materials"]]}


def main():
    src, out = sys.argv[1:3]
    if os.path.realpath(src) == os.path.realpath(out):
        sys.exit("the results may not go over Astra's own pieces: they are the start of the next run")
    lists, was = {}, {}
    for p in sorted(glob.glob(os.path.join(os.path.dirname(os.path.abspath(src)), "pieces_*.json")), key=lambda p: (p.endswith("FIX.json"), p)):
        if not p.endswith("OUTSIDE.json"):
            with open(p) as f:
                doc = json.load(f)
            was.update({e["name"]: e for e in (doc if isinstance(doc, list) else doc["pieces"])})
    todo = {**JOBS, **{p: (p, None) for ps in PLAIN.values() for p in ps}, "FT_H_Sign": ("FT_H_Sign", None), "FT_A_Number1": ("FT_A_Top_A", 1), "FT_A_Number2": ("FT_A_Top_A", 2)}
    for piece, (base, how) in todo.items():
        g = Glb(os.path.join(src, base + ".glb"))
        g.name, g.corner, g.gone = piece, "Corner" in piece, set()
        for o in g.doc["nodes"]:
            o["name"] = o["name"].replace(base, piece)
        had = {k for k, o in enumerate(g.doc["nodes"]) if "mesh" in o}
        if piece.startswith("FT_A_Number"):
            flat = Glb(os.path.join(src, base + ".glb"))
            for k in had:
                if "__Frame" not in g.doc["nodes"][k]["name"]:
                    del g.doc["nodes"][k]["mesh"]
            for k in had:
                g.doc["nodes"][k].pop("mesh", None)
            number(g, how, flat)
        elif piece == "FT_H_Sign":      # bigger, between the top windows, clear of the canopies and of the pier behind it
            for k in g.doc["scenes"][0]["nodes"]:
                o = g.doc["nodes"][k]
                t = o.get("translation", [0, 0, 0])
                o["translation"] = [t[0] * 1.4 + 0.6, (t[1] - 2.35) * 1.4 + 7.45, t[2] * 1.4 + 0.07]
                s = o.get("scale", [1, 1, 1])
                o["scale"] = [v * 1.4 for v in s]
            g.drop("Opal")               # the cross is one block of milk glass, white by day too
            for o in g.nodes("Glass"):
                for q in g.doc["meshes"][o["mesh"]]["primitives"]:
                    q["material"] = g.material(MILKY)
        elif how is None:
            g.swap("FT_N_GreenSteel", SLATE)
            g.swap("FT_N_HallSteel", SHEET)
            g.swap("FT_N_EvenCloth", MILKY if piece == "FT_A_BigDoorHead" else CLOTH)   # the upper half of a door lets daylight in
            if piece == "FT_A_BigDoor":
                dusty(g)
        else:
            how(g)
            if piece.startswith("FT_H"):
                g.swap("FT_N_GreenSteel", SLATE)
        g.gone = {k for k in had if "mesh" not in g.doc["nodes"][k]}
        r = g.save(os.path.join(out, piece + ".glb"), piece, piece)
        lists[piece] = entry(piece, was[base], base, r)
    with open(os.path.join(os.path.dirname(os.path.abspath(out)), "pieces_OUTSIDE.json"), "w") as f:   # collect_pieces.py takes these over the older lists
        json.dump(list(lists.values()), f, indent=1)
    print(len(lists), "pieces")


main()
