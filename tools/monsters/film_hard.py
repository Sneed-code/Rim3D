"""Films of the three that aren't flesh (docs/design/monster-making.md): the game's own bodies and pictures, moved by their own clips and the game's own
foot rule. The Clatter's way over the walls comes out of the sim (film_walls.cpp).

  python3 tools/monsters/film_hard.py <Clatter|ClatterBreak|WidowFig|WidowFigBreak|Tollgate|TollgateBreak> <body folder> <frames folder> [--walk file]
      [--size 960x540] [--samples 8] [--only 3,40]
  python3 tools/monsters/film_hard.py sound <frames folder> <out.mp4> <shot> <shot> ...

Each shot writes its pictures and Sounds.json (when, which cue, how far off) into <frames folder>/<shot>. Folders of scans and plants as in show.py."""
import argparse
import json
import math
import os
import random
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
FPS = 24
CUES = os.path.join(HERE, "../../game/Content/Rim3D/Sounds/cues")
WHO = lambda shot: shot.replace("Break", "")


# ---- sound --------------------------------------------------------------------------------------------------------

def sound(folder, out, shots):
    rate, at, tracks, r = 48000, 0.0, [], random.Random(4)

    def cue(name):
        d = os.path.join(CUES, name)
        f = os.path.join(d, r.choice(sorted(os.listdir(d))))
        x = subprocess.run(["ffmpeg", "-v", "error", "-i", f, "-ac", "1", "-ar", str(rate), "-f", "f32le", "-"], capture_output=True, check=True).stdout
        return np.frombuffer(x, np.float32)
    beds, lists = [], []
    for s in shots:
        d = os.path.join(folder, s)
        n = len([f for f in os.listdir(d) if f.endswith(".jpg")])
        got = json.load(open(d + "/Sounds.json"))
        for t, name, far, side in got["sounds"]:
            if t < n / FPS:
                tracks.append((at + t, name, 10 ** (got["gain"].get(name, 0) / 20) / max(1.0, far / 3), side))
        beds.append((at, n / FPS, got["bed"]))
        lists += [f"file '{os.path.abspath(d)}/{k:04d}.jpg'\nduration {1 / FPS:.6f}" for k in range(n)]
        at += n / FPS
    mix = np.zeros((int((at + 0.5) * rate), 2))
    for t, seconds, name in beds:
        x = np.resize(cue(name), int(seconds * rate)) * 0.35
        e = np.minimum(1, np.minimum(np.arange(len(x)), np.arange(len(x))[::-1]) / (rate * 0.15))
        i = int(t * rate)
        mix[i:i + len(x)] += (x * e)[:len(mix) - i, None]
    for t, name, loud, side in tracks:
        x, i = cue(name) * loud, max(0, int(t * rate))
        x = x[:len(mix) - i]
        mix[i:i + len(x)] += x[:, None] * (math.cos((side + 1) * math.pi / 4) * 1.3, math.sin((side + 1) * math.pi / 4) * 1.3)
    mix = np.tanh(mix * 1.1) * 0.9
    open(folder + "/list.txt", "w").write("\n".join(lists) + "\n")
    subprocess.run(["ffmpeg", "-y", "-v", "error", "-f", "f32le", "-ar", str(rate), "-ac", "2", "-i", "-", folder + "/sound.wav"], input=mix.astype(np.float32).tobytes(), check=True)
    subprocess.run(["ffmpeg", "-y", "-v", "error", "-f", "concat", "-safe", "0", "-i", folder + "/list.txt", "-i", folder + "/sound.wav", "-r", str(FPS), "-c:v", "libx264", "-crf", "19",
                    "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k", "-t", f"{at:.3f}", "-movflags", "+faststart", out], check=True)


if sys.argv[1] == "sound":
    sound(sys.argv[2], sys.argv[3], sys.argv[4:])
    sys.exit()

import bpy  # noqa: E402
from mathutils import Vector  # noqa: E402

import acts  # noqa: E402
import show  # noqa: E402
import show_hard as scenes  # noqa: E402
from rig import Act, Rig, Runner, rot  # noqa: E402

P = argparse.ArgumentParser()
P.add_argument("shot"), P.add_argument("body"), P.add_argument("out"), P.add_argument("--walk"), P.add_argument("--size", default="960x540")
P.add_argument("--samples", type=int, default=8), P.add_argument("--only", default="")
A = P.parse_args()
WHAT = WHO(A.shot)
bpy.ops.wm.read_factory_settings(use_empty=True)
S = bpy.context.scene
RIG = Rig(A.body, WHAT)
MOVES = np.load(A.body + "/Moves.npz")
ART = next(e for v in json.load(open(HERE + "/../../assets/animal_art.json")).values() if isinstance(v, list) for e in v if isinstance(e, dict) and e.get("model") == WHAT and "clips" in e)
SOUNDS = []
GAIN = {}


# ---- its body -----------------------------------------------------------------------------------------------------

def picture(tag, what, data):
    path = f"{A.body}/T_{WHAT}_{tag}_{what}.png"
    if not os.path.exists(path):
        return None
    im = bpy.data.images.load(path, check_existing=True)
    if data:
        im.colorspace_settings.name = "Non-Color"
    return im


def skin(tag):
    m = bpy.data.materials.new(tag)
    m.use_nodes = True
    t = m.node_tree
    b = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")

    def tex(what, data):
        im = picture(tag, what, data)
        if im is None:
            return None
        n = t.nodes.new("ShaderNodeTexImage")
        n.image = im
        return n.outputs[0]
    base, ao = tex("BaseColor", False), tex("AO", True)
    if base and ao:
        mix = t.nodes.new("ShaderNodeMix")
        mix.data_type, mix.blend_type = "RGBA", "MULTIPLY"
        mix.inputs[0].default_value = 0.6
        t.links.new(base, mix.inputs[6]), t.links.new(ao, mix.inputs[7])
        base = mix.outputs[2]
    if base:
        t.links.new(base, b.inputs["Base Color"])
    for what, into in (("Rough", "Roughness"), ("Metal", "Metallic")):
        x = tex(what, True)
        if x:
            t.links.new(x, b.inputs[into])
    x = tex("Normal", True)
    if x:
        n = t.nodes.new("ShaderNodeNormalMap")
        t.links.new(x, n.inputs["Color"]), t.links.new(n.outputs[0], b.inputs["Normal"])
    return m


MATS = None


class Body:
    def __init__(self):
        global MATS
        MATS = MATS or [skin("Skin"), skin("Hard")]
        self.me = bpy.data.meshes.new("body")
        self.me.from_pydata(RIG.P.tolist(), [], RIG.F.tolist())
        self.me.polygons.foreach_set("use_smooth", [True] * len(self.me.polygons))
        self.me.uv_layers.new(name="UV").data.foreach_set("uv", RIG.d["UV"][RIG.F.ravel()].astype(np.float32).ravel())
        for m in MATS:
            self.me.materials.append(m)
        self.me.polygons.foreach_set("material_index", RIG.d["slot"].astype(np.int32))
        self.o = show.link("body", self.me)

    def put(self, p):
        self.me.vertices.foreach_set("co", np.asarray(p, np.float32).ravel())
        self.me.update()


def clip(name, t):
    """A clip's pose at a moment, facing +x as the moves do."""
    G, J = MOVES[name + "_G"], MOVES[name + "_J"]
    f = min(max(t, 0) * 60, len(G) - 1)
    i, k = int(f), f - int(f)
    j = min(i + 1, len(G) - 1)
    return RIG.skin(G[i] * (1 - k) + G[j] * k, J[i] * (1 - k) + J[j] * k)


def turned(p, yaw, at=(0, 0, 0)):
    c, s = math.cos(yaw), math.sin(yaw)
    return p @ np.array(((c, s, 0), (-s, c, 0), (0, 0, 1))) + at


def heard(role, start, t0, t1, where, eye, every=None):
    """The sounds the art list has for a clip played from `start`, as long as it plays."""
    for q in ART["sounds"]:
        if q["role"] != role:
            continue
        t = q["t"]
        while t < t1 - start:
            if start + t >= t0:
                SOUNDS.append((round(start + t, 3), q["cue"], float(np.linalg.norm(np.asarray(where(start + t)) - eye)), 0.0))
            if every is None:
                break
            t += every


class Split:
    """The body with each bone's part a piece of its own: a face goes with the bone most of it is on, so nothing is left strung between two."""

    def __init__(self, body):
        top = RIG.I[np.arange(len(RIG.P)), RIG.W.argmax(1)]
        of = np.array([Pieces.whole(i) for i in range(len(RIG.names))])[top][RIG.F]
        own = np.where(of[:, 1] == of[:, 2], of[:, 1], of[:, 0])
        key = RIG.F.astype(np.int64) * len(RIG.names) + own[:, None]
        got, back = np.unique(key.ravel(), return_inverse=True)
        self.v, self.of, self.slot = got // len(RIG.names), got % len(RIG.names), None
        f = back.reshape(-1, 3)
        body.o.hide_render = True
        self.me = bpy.data.meshes.new("pieces")
        self.me.from_pydata(RIG.P[self.v].tolist(), [], f.tolist())
        self.me.polygons.foreach_set("use_smooth", [True] * len(f))
        self.me.uv_layers.new(name="UV").data.foreach_set("uv", RIG.d["UV"][RIG.F.ravel()].astype(np.float32).ravel())
        for m in MATS:
            self.me.materials.append(m)
        self.me.polygons.foreach_set("material_index", RIG.d["slot"].astype(np.int32))
        show.link("pieces", self.me)

    def put(self, p):
        self.me.vertices.foreach_set("co", np.asarray(p, np.float32).ravel())
        self.me.update()


class Pieces:
    """What HardBreak does with a body: each bone's part goes its own way, stiff, and a handful of bits with it. Bits are pieces of it too."""

    def __init__(self, body, p, bones, least, most, up, seed, bits=0, floor=0.0, drift=(0, 0, 0), size=0.05):
        r = np.random.default_rng(seed)
        self.body, self.p, self.floor, self.parts = body, np.array(p, float), floor, []    # body: a Split, p: its points
        of = body.of
        middle = self.p.mean(0)
        for b in bones:
            v = np.nonzero(of == RIG.at[b])[0]
            if len(v) < 3:
                continue
            c = self.p[v].mean(0)
            out = (c - middle) / max(np.linalg.norm(c - middle), 1e-6)
            axis = r.normal(size=3)
            self.parts.append(dict(v=v, q=self.p[v] - c, c=c, s=out * r.uniform(least, most) + r.normal(size=3) * 0.17 * most + (0, 0, up * r.uniform(0.3, 1)) + np.asarray(drift, float), R=np.eye(3), w=axis / np.linalg.norm(axis) * r.uniform(2, 9), still=False))
        self.bits = []
        if bits:
            # bits: little slabs with sharp corners, of the same stuff
            for _ in range(bits):
                q = r.normal(size=(8, 3)) * size * r.uniform(0.3, 1.2) * (1, 1, 0.35)
                f = [(0, 1, 2), (0, 2, 3), (0, 3, 4), (0, 4, 1), (5, 2, 1), (5, 3, 2), (5, 4, 3), (5, 1, 4)]
                b = self.parts[r.integers(len(self.parts))] if self.parts else None
                near = b["v"][r.integers(len(b["v"]))] if b else r.integers(len(self.p))
                me = bpy.data.meshes.new("bit")
                me.from_pydata(q.tolist(), [], f)
                uv = RIG.d["UV"][body.v[near]]
                me.uv_layers.new(name="UV").data.foreach_set("uv", np.tile(uv, (24, 1)).astype(np.float32).ravel() + r.normal(size=48).astype(np.float32) * 0.004)
                me.materials.append(MATS[int(RIG.d["slot"][np.nonzero((RIG.F == body.v[near]).any(1))[0][0]])])
                o = show.link("bit", me)
                axis = r.normal(size=3)
                self.bits.append((o, dict(q=q, c=self.p[near].copy(), s=r.normal(size=3) * most * 0.8 + (0, 0, up * r.uniform(0.4, 1.3)) + np.asarray(drift, float), R=np.eye(3), w=axis * r.uniform(3, 14), still=False)))

    @staticmethod
    def whole(i):
        n = RIG.names[i]
        while "_F" in n and not n.endswith("_Fore"):
            i = int(RIG.parent[i])
            n = RIG.names[i]
        return i

    def step(self, dt):
        for a in self.parts + [b for _, b in self.bits]:
            if a["still"]:
                continue
            a["s"][2] -= 9.81 * dt
            a["c"] += a["s"] * dt
            w = np.linalg.norm(a["w"])
            if w > 1e-6:
                a["R"] = rot(a["w"] / w, math.degrees(w * dt)) @ a["R"]
            low = (a["q"] @ a["R"].T)[:, 2].min() + a["c"][2] - self.floor
            if low < 0:
                a["c"][2] -= low
                if a["s"][2] < 0:
                    a["s"] = a["s"] * (0.55, 0.55, -0.22)
                    a["w"] = a["w"] * 0.45
                if np.linalg.norm(a["s"]) < 0.35:
                    a["still"] = True

    def draw(self):
        for a in self.parts:
            self.p[a["v"]] = a["q"] @ a["R"].T + a["c"]
        self.body.put(self.p)
        for o, a in self.bits:
            o.data.vertices.foreach_set("co", (a["q"] @ a["R"].T + a["c"]).astype(np.float32).ravel())
            o.data.update()


# ---- where, and from where one looks ------------------------------------------------------------------------------

def street(half, high, length):
    """The street of film_walls.cpp: two rows of houses, flat walls as the game's are."""
    tints = ((0.95, 0.80, 0.68), (0.80, 0.78, 0.74), (1.0, 0.88, 0.70), (0.72, 0.66, 0.62), (0.90, 0.70, 0.58))
    bricks = [scenes.scan("castle_brick_07", 1.9 + 0.15 * i, c) for i, c in enumerate(tints)]
    stone, tile, wood = scenes.scan("cobblestone_floor_08", 2.2, (0.62, 0.60, 0.58), wet=0.85), scenes.scan("clay_roof_tiles_02", 2.0, (0.9, 0.72, 0.6)), scenes.made_of.old_wood()
    glass = bpy.data.materials.new("glass")
    glass.use_nodes = True
    b = next(n for n in glass.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    b.inputs["Base Color"].default_value, b.inputs["Roughness"].default_value = (0.012, 0.016, 0.02, 1), 0.07
    r = random.Random(12)
    scenes.slab((-12, -10, -0.2), (12, length, 0.0), stone)
    for side in (-1, 1):
        y, k = -10.0, 0 if side < 0 else 2
        while y < length:                                 # houses, each its own height, width and brick
            y1, top = min(length, y + r.uniform(5.0, 8.5)), high + r.uniform(0.3, 2.2)
            a, b = sorted((side * half, side * (half + 4)))
            scenes.slab((a, y, 0), (b, y1, top), bricks[k % 5])
            e = sorted((side * (half - 0.16), side * (half + 4)))
            scenes.slab((e[0], y - 0.05, top), (e[1], y1 + 0.05, top + 0.09), tile)
            f = lambda d: sorted((side * (half + 0.2), side * (half - d)))
            scenes.slab((f(0.03)[0], y, 0), (f(0.03)[1], y1, 0.38), bricks[(k + 3) % 5])
            at, door = y + 0.9, r.randrange(3)
            for n in range(3):                            # a door and windows, all but flush: feet go over them
                w = 0.95 if n == door else 0.8
                if at + w > y1 - 0.4:
                    break
                lo, hi = (0.0, 2.1) if n == door else (1.05, 2.3)
                scenes.slab((f(0.035)[0], at - 0.09, lo), (f(0.035)[1], at + w + 0.09, hi + 0.09), wood)
                if n == door:
                    for q in range(5):
                        scenes.slab((f(0.045)[0], at + q * w / 5 + 0.006, 0.03), (f(0.045)[1], at + (q + 1) * w / 5 - 0.006, hi), wood)
                else:
                    for q in range(4):
                        scenes.slab((f(0.040)[0], at + (q % 2) * w / 2 + 0.02, lo + (q // 2) * 0.62 + 0.02), (f(0.040)[1], at + (q % 2 + 1) * w / 2 - 0.02, lo + (q // 2 + 1) * 0.62 - 0.02), glass)
                    scenes.slab((f(0.07)[0], at - 0.14, lo - 0.10), (f(0.07)[1], at + w + 0.14, lo - 0.03), stone)
                at += w + r.uniform(0.7, 1.6)
            y, k = y1, k + 1
    for x, y, c in ((-1.72, 5.4, 0.42), (-1.70, 5.95, 0.50), (-1.75, 5.6, 0.30), (1.70, 9.2, 0.55), (1.72, 15.6, 0.45), (-1.7, 18.5, 0.5)):
        z = 0.42 if (x, y) == (-1.75, 5.6) else 0.0
        scenes.slab((x - c / 2, y - c / 2, z), (x + c / 2, y + c / 2, z + c), wood)
    scenes.slab((-9, length, 0), (9, length + 1, high + 1.5), bricks[1])
    show.sky("satara_night_no_lamps", 0.7, 100, (0.55, 0.72, 1.0))
    show.light("SUN", (3, 6, 9), (0, 0, 0), 0.7, (0.60, 0.74, 1.0), 0.02)
    glow = bpy.data.materials.new("lamp")
    glow.use_nodes = True
    b = next(n for n in glow.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    b.inputs["Emission Color"].default_value, b.inputs["Emission Strength"].default_value = (1.0, 0.62, 0.30, 1), 9
    iron = wood
    for x, y, p in ((half, -1.9, 110), (-half, 3.2, 130), (half, 12.0, 150), (-half, 22.0, 150), (half, 33.0, 150)):
        s = 1 if x < 0 else -1
        scenes.slab((min(x, x + s * 0.45), y - 0.02, high - 0.14), (max(x, x + s * 0.45), y + 0.02, high - 0.10), iron)
        scenes.slab((x + s * 0.37 - 0.06, y - 0.06, high - 0.36), (x + s * 0.37 + 0.06, y + 0.06, high - 0.16), glow)
        show.light("POINT", (x + s * 0.5, y, high - 0.45), (0, 0, 0), p, (1.0, 0.60, 0.28), 0.08)
    return 0.9


class Eye:
    def __init__(self, lens):
        self.c = bpy.data.cameras.new("eye")
        self.o = show.link("eye", self.c)
        self.c.lens, self.c.clip_start = lens, 0.03
        S.camera = self.o

    def look(self, at, to, shake=0.0, t=0.0):
        at, to = Vector(at), Vector(to)
        to += Vector((math.sin(t * 5.1), math.cos(t * 4.3), math.sin(t * 6.7))) * 0.012 * (to - at).length / 4 + Vector((math.sin(t * 61), math.cos(t * 53), math.sin(t * 71))) * shake
        self.o.location, self.o.rotation_euler = at, (to - at).to_track_quat("-Z", "Y").to_euler()


def draw(folder, frame, count):
    S.render.filepath = f"{folder}/{frame:04d}.jpg"
    bpy.ops.render.render(write_still=True)
    print(frame, "of", count, flush=True)


def setup(exposure):
    r = S.render
    r.engine, S.cycles.samples, S.cycles.use_denoising, S.cycles.transparent_max_bounces = "CYCLES", A.samples, True, 6
    S.cycles.use_adaptive_sampling, S.cycles.adaptive_threshold, S.cycles.max_bounces = True, 0.08, 2
    S.cycles.caustics_reflective = S.cycles.caustics_refractive = False
    r.use_simplify, S.cycles.texture_limit_render, r.use_persistent_data = True, "4096", True
    r.resolution_x, r.resolution_y = map(int, A.size.split("x"))
    S.view_settings.view_transform, S.view_settings.look, S.view_settings.exposure = "AgX", "AgX - Medium High Contrast", exposure
    r.image_settings.file_format, r.image_settings.quality = "JPEG", 92


# ---- the shots: `frame(k)` puts everything where it is; every frame is run, `only` some are drawn --------------------

class OnWalls:
    """One of the pack, on the way the sim gave it: the foot rule runs in a flat space of its own that is turned onto whatever it runs on."""

    def __init__(self, rows):
        self.body, self.run, self.rows = Body(), Runner(RIG), rows
        self.at, self.yaw, self.u, self.was, self.leap = np.zeros(3), 0.0, 0.0, None, 0.0
        self.stands = [False] * len(RIG.legs)
        self.new, self.leapt = [], False

    def row(self, t):
        f = min(max(t, 0) * 30, len(self.rows) - 1.001)
        i, k = int(f), f - int(f)
        a, b = self.rows[i], self.rows[i + 1]
        q = a * (1 - k) + b * k
        n = q[8:11] / max(np.linalg.norm(q[8:11]), 1e-6)
        h = q[11:14] - n * (q[11:14] @ n)
        return a, q[5:8], n, h / max(np.linalg.norm(h), 1e-6)

    def step(self, t, dt):
        a, at, n, h = self.row(t)
        if self.was is not None:
            d = at - self.was[0]
            side = np.cross(self.was[1], self.was[2])
            turn = math.atan2(h @ side, h @ self.was[2]) if abs(h @ self.was[1]) < 0.9 else 0.0
            self.yaw += turn
            way = np.linalg.norm(d)
            self.at = self.at + np.array((math.cos(self.yaw), math.sin(self.yaw), 0)) * way
            self.u = (self.u + way / (9.5 * 16 / 60)) % 1
        self.was = (at, n, h)
        fast = 1.0
        G, J = self.run.step(dt, tuple(self.at), self.yaw, acts.GO[WHAT](RIG, self.u, fast))
        flying = a[2] == 2
        self.new = [i for i, (x, y) in enumerate(zip(self.stands, self.run.stands)) if y and not x and not flying]
        self.leapt = flying and a[3] <= 1 and self.leap < 0.5
        self.stands = list(self.run.stands)
        self.leap += ((1.0 if flying else 0.0) - self.leap) * min(1, dt * 14)
        flat = RIG.skin(G, J) - self.at
        c, s = math.cos(-self.yaw), math.sin(-self.yaw)
        flat = flat @ np.array(((c, s, 0), (-s, c, 0), (0, 0, 1)))
        if self.leap > 0.01:
            k = (a[3] + (t * 30 - int(t * 30))) / max(a[4], 1) if flying else 1.0
            flat = flat * (1 - self.leap) + clip("Leap", min(k, 1)) * self.leap
        self.place = at
        self.body.put(flat @ np.stack([h, np.cross(n, h), n]) + at)


def walk(path, origin):
    rows = np.loadtxt(path)
    out = []
    for i in range(int(rows[:, 0].max()) + 1):
        q = rows[rows[:, 0] == i].copy()
        q[:, 5] -= origin[0]
        q[:, 6] = origin[1] - q[:, 6]                     # the street runs away from the eye; mirrored like the game's own maps
        q[:, 9], q[:, 12] = -q[:, 9], -q[:, 12]
        out.append(q)
    return out


def clatter_run():
    """They come down a street at whoever is looking."""
    exposure = street(2.0, 3.0, 44)
    pack = [OnWalls(q) for q in walk(A.walk, (61.0, 72.5))]
    first = next(i for i, r in enumerate(pack[0].rows) if r[2] == 1) / 30 + 1.0
    end = next(i for i, r in enumerate(pack[0].rows) if r[14] > 0) / 30
    eye, at = Eye(27), np.array((-0.55, -3.3, 1.75))
    scenes.person((0.5, 0.0, 0), 175)
    SOUNDS.append((0.05, "Clatter_Rattle", 9.0, 0.2)), SOUNDS.append((1.0, "Clatter_Rattle", 14.0, -0.3))
    state = {"to": np.array((0.0, 9.0, 1.3)), "t": 0.0}
    for m in pack:
        m.t0 = first

    def frame(k):
        t = k / FPS
        while state["t"] < t + 1e-6:
            for m in pack:
                m.step(first + state["t"], 1 / 72)
                far = float(np.linalg.norm(m.place - at))
                side = float(np.clip(m.place[0] / 2.2, -1, 1))
                if m.new:
                    SOUNDS.append((round(state["t"], 3), "Clatter_Step", far, side))
                if m.leapt:
                    SOUNDS.append((round(state["t"], 3), "Clatter_Leap", far, side))
            state["t"] += 1 / 72
        near = min(pack, key=lambda m: np.linalg.norm(m.place - at))
        u = 0.0 if near.place[1] > 6 else 0.8
        aim = (near.place * 0.25 + np.array((0.4, 0.0, 1.35)) * 0.75) * u + np.array((0.1, 8.0, 1.5)) * (1 - u)
        state["to"] += (aim - state["to"]) * 0.16
        eye.look(at, state["to"], 0, t)
    return exposure, round((end - first) * FPS) + 1, frame, "Amb_Tropical_Night"


def clatter_break():
    """One on a wall from close by, until somebody hits it."""
    exposure = street(2.0, 3.0, 44)
    rows = walk(A.walk, (61.0, 72.5))[0]
    on = [i for i, r in enumerate(rows) if r[2] == 1 and abs(r[10]) < 0.2]
    start = on[0] / 30 - 0.1
    m, eye = OnWalls(rows), Eye(34)
    there = m.row(start + 1.15)[1]
    for d in (-3.0, 0.8):
        show.light("POINT", (there[0] * 0.1, there[1] - d, 2.9), (0, 0, 0), 120, (1.0, 0.66, 0.38), 0.25)
    state, last = {"t": 0.0, "bits": None}, 1.15

    def frame(k):
        t = k / FPS
        while state["t"] < t + 1e-6:
            if state["t"] < last:
                m.step(start + state["t"], 1 / 72)
                for _ in m.new:
                    SOUNDS.append((round(state["t"], 3), "Clatter_Step", 3.0, 0.0))
            else:
                if state["bits"] is None:
                    p = np.empty(len(RIG.P) * 3, np.float32)
                    m.body.me.vertices.foreach_get("co", p)
                    whole = [n for i, n in enumerate(RIG.names) if Pieces.whole(i) == i]
                    split = Split(m.body)
                    state["bits"] = Pieces(split, p.reshape(-1, 3)[split.v], whole, 0.7, 2.4, 1.6, 5, 90, drift=m.was[2] * 1.8 + m.was[1] * 1.1, size=0.03)
                    SOUNDS.append((last, "IS_Shot_Light", 5.0, 0.4)), SOUNDS.append((last, "Hit_China", 2.0, 0.0)), SOUNDS.append((last + 0.12, "Clatter_Death", 2.0, 0.0))
                state["bits"].step(1 / 72)
            state["t"] += 1 / 72
        if state["bits"]:
            state["bits"].draw()
        c = m.place
        if "eye" not in state:
            state["eye"] = np.array((0.0, c[1] - 1.6, 1.35))
            state["to"] = c.copy()
        if state["bits"] is None:
            state["eye"] += (np.array((-0.9 * np.sign(c[0]), c[1] - 1.5, 1.35)) - state["eye"]) * 0.35
            state["to"] += (c - state["to"]) * 0.6
        else:
            state["to"] += (np.array((c[0] * 0.6, c[1] - 1.0, 0.45)) - state["to"]) * 0.13
        eye.look(state["eye"], state["to"], 0, t)
    return exposure, round((last + 2.1) * FPS), frame, "Amb_Tropical_Night"


def stands_up(scene, plan, eye_at, lens, height, bed):
    """One that lies in wait: plan is [(clip, seconds, metres a second)], the first a still one."""
    eye, at = Eye(lens), np.array(eye_at, float)
    exposure = scene(at)
    body, total = Body(), sum(q[1] for q in plan)
    rows, t0, x = [], 0.0, 0.0
    for name, seconds, speed in plan:
        rows.append((name, t0, seconds, speed, x))
        t0, x = t0 + seconds, x + seconds * speed
    walked = lambda t: next(x + (t - s) * v for _, s, d, v, x in reversed(rows) if t >= s)
    for name, s, d, v, _ in rows:
        role = {"Run": "Gallop"}.get(name, name)
        if v or name not in ("Still",):
            heard(role, s, s, s + d, lambda t: np.array((0, -walked(min(t, total)), 1.5)), at, (len(MOVES[name + "_G"]) - 1) / 60 if v else None)

    def pose(name, t):
        if name == "Still":
            return clip("Idle", 0)
        return clip(name, t % ((len(MOVES[name + "_G"]) - 1) / 60) if name in ("Walk", "Run", "Idle") else t)

    def frame(k):
        t = k / FPS
        i = max(j for j, r in enumerate(rows) if t >= r[1] - 1e-6)
        name, s, d, v, _ = rows[i]
        p = pose(name, t - s)
        if i and t - s < 0.25:                            # the game's own blend between two clips
            b = rows[i - 1]
            u = (t - s) / 0.25
            p = p * u + pose(b[0], b[2] + (t - s) if b[0] != "Still" else 0) * (1 - u)
        body.put(turned(p, -math.pi / 2, (0, -walked(t), 0)))
        near = -walked(t)
        eye.look(at, (0, near * 0.85, height * (1 if at[1] - near < -4 else 0.9)), 0.012 if name in ("Attack", "AttackBite", "Run") else 0, t)
    return exposure, round(total * FPS), frame, bed


def falls(scene, eye_at, lens, breaks, seconds, height, bed, lead=0.35):
    """Its end: the clip, and what comes off it when."""
    eye, at = Eye(lens), np.array(eye_at, float)
    exposure = scene(at)
    body, state = Body(), {"t": 0.0, "bits": [], "gone": set()}
    heard("Death", lead, 0, lead + seconds, lambda t: np.zeros(3), at)
    SOUNDS.append((lead, f"{WHAT}_Death", 5.0, 0.0)), SOUNDS.append((lead - 0.03, {"WidowFig": "Hit_Wood", "Tollgate": "Hit_Stone"}[WHAT], 3.0, 0.0))

    def frame(k):
        t = k / FPS
        p = turned(clip("Death", t - lead) if t >= lead else clip("Idle", t), -math.pi / 2)
        if t >= lead and state.get("split") is None:
            state["split"] = Split(body)
        if state.get("split"):
            p = p[state["split"].v]
        for when, which, least, most, up, bits, size in breaks:
            if t - lead >= when and (when, "done") not in state["gone"]:
                state["gone"].add((when, "done"))
                bones = [n for i, n in enumerate(RIG.names) if Pieces.whole(i) == i and which(n) and n not in state["gone"]]
                state["gone"].update(bones)
                state["bits"].append(Pieces(state["split"], p, bones, least, most, up, 7 + len(state["bits"]), bits, size=size))
        for b in state["bits"]:
            for _ in range(3):
                b.step(1 / 72)
        for b in state["bits"]:
            for a in b.parts:
                p[a["v"]] = a["q"] @ a["R"].T + a["c"]
        for b in state["bits"]:
            b.p = p
            b.parts_, b.parts = b.parts, []
            b.draw()
            b.parts = b.parts_
        if not state["bits"]:
            (state.get("split") or body).put(p)
        eye.look(at, (0, 0, height * max(0.35, 1 - 0.6 * max(0, t - lead) / 1.4)), 0.05 if any(0 <= t - lead - b[0] < 0.25 for b in breaks) else 0, t)
    return exposure, round((lead + seconds) * FPS), frame, bed


CLEARING = lambda eye: scenes.track(None, eye, open_=True, alone=True)
TRACK = lambda eye: scenes.track(None, eye, alone=True)
SHOTS = {
    "Clatter": clatter_run,
    "ClatterBreak": clatter_break,
    "WidowFig": lambda: stands_up(CLEARING, [("Still", 1.0, 0), ("Roar", 2.2, 0), ("Run", 0.9, 4.5), ("Attack", 0.95, 0)], (0.7, -8.4, 1.6), 26, 2.3, "Amb_Tropical_Day"),
    "WidowFigBreak": lambda: falls(CLEARING, (3.6, -5.6, 1.6), 24, [(1.15, lambda n: n.startswith(("Bough", "Arm")), 0.8, 2.6, 1.6, 90, 0.07)], 2.9, 2.2, "Amb_Tropical_Day"),
    "Tollgate": lambda: stands_up(TRACK, [("Still", 0.8, 0), ("Roar", 2.35, 0), ("Walk", 1.45, 1.6), ("Attack", 1.1, 0)], (0.35, -6.3, 1.6), 24, 1.95, "Amb_WindTrees"),
    "TollgateBreak": lambda: falls(TRACK, (3.4, -5.9, 1.6), 24, [(0.95, lambda n: n.startswith(("Door", "Leaf", "Ring")), 0.6, 1.8, 1.2, 30, 0.06), (1.42, lambda n: True, 0.6, 2.4, 1.4, 120, 0.10)], 2.7, 1.9, "Amb_WindTrees"),
}


def main():
    folder = os.path.join(A.out, A.shot)
    os.makedirs(folder, exist_ok=True)
    exposure, count, frame, bed = SHOTS[A.shot]()
    setup(exposure)
    only = [int(k) for k in A.only.split(",")] if A.only else None
    for k in range(count):
        frame(k)
        if only is None or k in only:
            draw(folder, k, count)
    json.dump({"bed": bed, "gain": GAIN, "sounds": sorted(SOUNDS)}, open(folder + "/Sounds.json", "w"))


main()
