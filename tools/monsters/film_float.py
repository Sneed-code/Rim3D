"""The film of the Onlooker (docs/design/onlooker.md): the finished body on plain ground, its own movements, the rays drawn by the game's own
shader (tools/spellfx/preview.js), its fall by the game's own rule for loose things (limp.py's run of it), its own sounds.

  python3 tools/monsters/film_float.py <folder with Body.npz and T_*.png> <limp.out> frames <shot> <part> <parts> <out folder> [WxH samples]
  ... still <shot> <seconds> <out.jpg> [WxH samples]      one picture (near, eye, far and kinds are only that)
  ... rays <out folder>                                   lays the rays over the pictures that have some
  ... cut <out folder> <out.mp4> [shot ...]               all of it or those shots, with sound"""
import json
import math
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(1, os.path.join(HERE, "../party_line"))
import acts  # noqa: E402,F401  (gives acts_float its two helpers)
import acts_float as af  # noqa: E402
from drool import Wet  # noqa: E402
from rig import Rig, blend, runner  # noqa: E402

FPS, WHO = 24, "Onlooker"
FOLDER, LIMP, JOB = sys.argv[1:4]
SIZES = {"young": 0.60, "grown": 1.15, "old": 1.60}
MARK = np.array((0.10, -4.6, 1.02))                       # what it looks at, in its own space at size 1
LIGHT = [(1.0, 0.42, 0.13), (0.42, 0.72, 1.0), (0.62, 0.44, 1.0), (0.50, 1.0, 0.22)]
RIG = Rig(FOLDER, WHO)
PLACES = json.load(open(FOLDER + "/Drool.json"))["places"]
_aimed = af.aimed
af.aimed = lambda rig, t, at, sure, seed=0: _aimed(rig, t, MARK, sure, seed)


def ease(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3 - 2 * x)


def mixed(a, b, k):
    from rig import Act
    out = Act(a.rig)
    out.R = np.array([blend(p, q, k) for p, q in zip(a.R, b.R)])
    out.T = a.T * (1 - k) + b.T * k
    out.extra = blend(a.extra[0], b.extra[0], k), a.extra[1] * (1 - k) + b.extra[1] * k
    return out


def act(does, t, fast=None):
    """The clips one after another as the game blends them, 0.18 s."""
    def one(i):
        at, clip = does[i]
        if clip == "Go":
            return af.go(RIG, (t * 0.36) % 1.0, 1.0)
        fn, long = af.CLIPS[WHO][clip][:2]
        return fn(RIG, (t - at) % long if clip == "Idle" else min(max(0.0, t - at), long))
    i = max(0, sum(q[0] <= t for q in does) - 1)
    k = ease((t - does[i][0]) / 0.18)
    return one(i) if i == 0 or k >= 1 else mixed(one(i - 1), one(i), k)


def fallen():
    """Its fall, one (G, J) for every 24th of a second, from the way it stood in Idle's first moment."""
    said = open(LIMP).read().split("\n")
    part_of = json.load(open(LIMP + ".parts"))
    rows, on = {}, False
    for line in said:
        w = line.split()
        if not w:
            continue
        if w[0] == "take":
            on = w[1].endswith(".still")
        elif on:
            rows.setdefault(int(w[1]), {})[int(w[0].split(".")[1]) if "." in w[0] else 0] = [float(q) for q in w[2:9]]
    out = []
    for f in sorted(rows):
        G, J = np.empty((len(RIG.names), 3, 3)), np.empty((len(RIG.names), 3))
        for b, p in enumerate(part_of):
            x, y, z, a, b_, c, w = rows[f][p]
            G[b] = [[1 - 2 * (b_ * b_ + c * c), 2 * (a * b_ - c * w), 2 * (a * c + b_ * w)], [2 * (a * b_ + c * w), 1 - 2 * (a * a + c * c), 2 * (b_ * c - a * w)], [2 * (a * c - b_ * w), 2 * (b_ * c + a * w), 1 - 2 * (a * a + b_ * b_)]]
            J[b] = G[b] @ RIG.head[b] + (x, y, z)
        out.append((G, J))
    return out


# shot: seconds, clips, camera from and to and lens, how it moves (seconds -> place, facing), which eyes look when, its size
SHOTS = {
    "hang": dict(seconds=4.0, does=[(-2.6, "Idle")], eye=((2.0, -3.6, 1.55), (0.9, -3.9, 1.35)), to=(0.05, 0, 1.46), lens=33, cries=[(0.1, "Idle")]),
    "come": dict(seconds=2.6, does=[(0, "Go"), (1.75, "Attack")], eye=((-2.5, -3.4, 1.2), (-2.5, -3.4, 1.2)), to=(0.2, -0.6, 1.35), lens=30, way=((5.2, 3.6), (0.2, -0.3), 1.75, -112), cries=[(1.72, "Effort"), (2.06, "Bite")]),
    "gaze": dict(seconds=3.3, does=[(0, "Idle"), (0.35, "Gaze")], eye=((-5.8, -5.5, 1.8), (-5.5, -5.6, 1.75)), to=(0.0, -2.95, 1.45), lens=26, target=True, dim=0.42,
                 looks=[(0.35, 1.15, 1.85, "StalkB", 0), (0.62, 1.42, 2.1, "StalkH", 1), (1.5, 2.2, 2.75, "StalkC", 3)], cries=[]),
    "dies": dict(seconds=3.6, does=[(0, "Idle")], eye=((2.3, -3.9, 1.5), (1.9, -3.9, 1.3)), to=(0.0, -0.2, 1.42), follows=(0.95, 0.5, -0.55), lens=32, fall=0.45, cries=[(0.42, "Hurt"), (0.62, "Death")]),
    # its mouth: at rest, then after somebody
    "drool": dict(seconds=4.0, does=[(-3.0, "Idle")], eye=((1.05, -2.35, 1.12), (0.75, -2.45, 1.02)), to=(0.0, -0.40, 1.10), lens=32, wet=[(0, 0.5)], cries=[(0.1, "Idle")]),
    "hunt": dict(seconds=4.2, does=[(0, "Go"), (1.55, "Roar"), (3.25, "Attack")], eye=((-1.45, -3.1, 1.0), (-1.05, -2.9, 0.95)), to=(0.05, -0.45, 1.12), lens=26, way=((2.6, 3.4), (0.0, 0.0), 1.45, -96), wet=[(0, 1.0)],
                 cries=[(3.22, "Effort"), (3.56, "Bite")]),
    # single pictures: from close by, its eye, from afar, and its sizes and hides side by side
    "near": dict(still=True, seconds=4.0, does=[(0, "Gaze")], eye=((1.25, -2.35, 1.75),) * 2, to=(0.0, -0.35, 1.50), lens=32),
    "eye": dict(still=True, seconds=4.0, does=[(0, "Idle")], eye=((0.42, -1.75, 1.95),) * 2, to=(0.02, -0.55, 1.72), lens=60),
    "far": dict(still=True, seconds=4.0, does=[(0, "Idle")], eye=((5.0, -9.0, 1.7),) * 2, to=(0.0, 0.0, 1.35), lens=50),
    "kinds": dict(still=True, seconds=4.0, does=[(0, "Idle")], eye=((-0.75, -12.6, 1.75),) * 2, to=(-0.75, 0.0, 1.65), lens=35, man=(-1.75, -0.7),
                  others=[("bog", "young", -3.0, -0.2, -84), ("rust", "young", -4.55, -0.4, -80), ("ash", "young", -6.1, -0.2, -74), ("deep", "old", 3.45, 0.6, -98)]),
}


def moment(shot, t, run, fall):
    s, size = SHOTS[shot], SIZES["grown"]
    at, yaw = np.zeros(2), -90.0
    if "way" in s:
        a, b, long, yaw = np.array(s["way"][0]), np.array(s["way"][1]), *s["way"][2:]
        k = min(t / long, 1.0)
        at = a + (b - a) * (1 - (1 - k) ** 1.6)
        run_yaw = math.degrees(math.atan2(*(b - a)[::-1]))
        yaw = run_yaw + ((yaw - run_yaw + 180) % 360 - 180) * ease((t - 0.9) / 0.9)
    if "fall" in s and t >= s["fall"]:
        G, J = fall[min(round((t - s["fall"]) * FPS), len(fall) - 1)]
        G0, J0 = runner(RIG).step(1 / FPS, (0, 0, 0), math.radians(yaw), act(s["does"], 0.0))       # limp.py lets it fall facing its own way: from here on it falls as it hung
        d = G0[0] @ fall[0][0][0].T
        turn = math.atan2(d[1, 0] - d[0, 1], d[0, 0] + d[1, 1])
        Q = np.array([(math.cos(turn), -math.sin(turn), 0), (math.sin(turn), math.cos(turn), 0), (0, 0, 1)])
        return Q @ G, ((J - fall[0][1][0]) @ Q.T + J0[0] * (1, 1, 0) + fall[0][1][0] * (0, 0, 1)) * size
    clip_t = t - s.get("fall", 0.0)
    G, J = run.step(1 / FPS, (0, 0, 0), math.radians(yaw), act(s["does"], clip_t if "fall" in s else t))
    return G, J * size + (*at, 0)


def drooled(shot, times, run, fall):
    """The drool as it is at each of these moments: worked out from the shot's first moment on, after half a minute of hanging there."""
    s, size, out = SHOTS[shot], SIZES["grown"], {}
    wet, still = Wet(RIG, PLACES, size, 5), runner(RIG)
    G, J = moment(shot, 0.0, run, fall)
    want = {round(t * FPS) for t in times}

    def much(t):
        return 0.0 if "fall" in s and t >= s["fall"] else next(w for at, w in s.get("wet", [(0, 0.5)])[::-1] if t >= at)
    for f in range(-60 * 24, 0):                                      # it breathes and chews where it is
        a = act([(0, "Idle")], (f / 60) % 12.0) if f < -60 else None
        g, j = still.step(1 / 60, (0, 0, 0), 0.0, a) if a else (G, J)
        if a:                                                         # turned to face as it will, at the place it will be
            k = G[0] @ g[0].T
            g, j = k @ g, (j - j[0]) @ k.T * size + J[0]
        wet.step(1 / 60, g, j, much(0.0))
    wet.spots = [q for q in wet.spots if "way" not in s]
    for f in range(0, max(want) + 1):
        for sub in ((1, 2, 3) if f else (3,)):
            G, J = moment(shot, (f - 1 + sub / 3) / FPS, run, fall)
            wet.step(1 / FPS / 3, G, J, much(f / FPS))
        if f in want:
            out[f] = (*wet.mesh(), [(wet.now - q[0], *q[1:]) for q in wet.spots], wet.count())
    return out


def spittle():
    """Clear, a little milky, wet."""
    import bpy
    m = bpy.data.materials.new("spittle")
    p = next(x for x in m.node_tree.nodes if x.type == "BSDF_PRINCIPLED")
    p.inputs["Base Color"].default_value = (0.86, 0.88, 0.80, 1)
    p.inputs["Roughness"].default_value, p.inputs["IOR"].default_value = 0.04, 1.36
    p.inputs["Transmission Weight"].default_value = 0.80
    return m


def wetted(P, F, spots, mat, damp):
    """The drool and what it has wetted, as meshes for one picture."""
    import bpy
    made = []

    def add(name, p, f, m):
        me = bpy.data.meshes.new(name)
        me.from_pydata(np.asarray(p).tolist(), [], [tuple(int(c) for c in q) for q in f])
        me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
        me.materials.append(m)
        o = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(o)
        made.append(o)
    if len(P):
        add("drool", P, F, mat)
    for i, (age, x, y, _, r) in enumerate(spots):
        w = r * 4.2 * min(1.0, 0.45 + age * 3)
        turn = np.linspace(0, 2 * math.pi, 24, endpoint=False)
        edge = w * (1 + 0.16 * np.sin(3 * turn + 900 * x) + 0.10 * np.sin(5 * turn + 700 * y) + 0.07 * np.sin(9 * turn + i))
        ring = [np.c_[x + k * edge * np.cos(turn), y + k * edge * np.sin(turn), np.full(24, z)] for k, z in ((1.0, 0.0012), (0.6, 0.0022))]
        f = [(k, (k + 1) % 24, 24 + (k + 1) % 24, 24 + k) for k in range(24)] + [tuple(range(24, 48))]
        add("damp", np.concatenate(ring), f, damp)
    return made


def looks(shot, t, G, J):
    """The eyes at it now: where from, where to, kind, how full, how much of a line. As UGazeRaySubsystem has them."""
    out, size = [], SIZES["grown"]
    for begins, burns, ends, stalk, kind in SHOTS[shot].get("looks", ()):
        if not begins <= t < ends + 0.14:
            continue
        i = RIG.at[stalk + "_Eye"]
        eye = J[i] + G[i] @ (0, -0.04, 0) * size
        fills = max(0.12, min(1.0, (t - begins) / (burns - begins)) ** 1.7) if t < burns else 1.0
        off = 1.0 if t < ends else 1 - (t - ends) / 0.14
        out.append((eye, MARK * size + (0.10 * (kind - 1), 0.0, 0.16 * (1 - kind) + 0.12 * math.sin(2 * t)), kind, fills * off, min(1.0, max(0.0, (t - burns) / 0.05)) * off))
    return out


def body(name, coat=""):
    """The game's own mesh and sheets. coat: another hide, its colours only."""
    import bpy
    me = bpy.data.meshes.new(name)
    me.from_pydata(RIG.P.tolist(), [], RIG.F.tolist())
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    me.uv_layers.new(name="UV").data.foreach_set("uv", RIG.d["UV"][RIG.F.ravel()].astype(np.float32).ravel())
    me.polygons.foreach_set("material_index", RIG.d["slot"])
    for tag in ("Skin", "Hard"):
        m = bpy.data.materials.new(tag)
        t = m.node_tree
        p = next(x for x in t.nodes if x.type == "BSDF_PRINCIPLED")

        def tex(what):
            other = f"{FOLDER}/T_{WHO}_{coat}_{tag}_{what}.png"
            n = t.nodes.new("ShaderNodeTexImage")
            n.image = bpy.data.images.load(other if coat and os.path.exists(other) else f"{FOLDER}/T_{WHO}_{tag}_{what}.png", check_existing=True)
            if what != "BaseColor":
                n.image.colorspace_settings.name = "Non-Color"
            return n.outputs[0]
        t.links.new(tex("BaseColor"), p.inputs["Base Color"])
        t.links.new(tex("Rough"), p.inputs["Roughness"])
        if tag == "Skin":
            p.inputs["Subsurface Weight"].default_value, p.inputs["Subsurface Scale"].default_value = 0.2, 0.010
            p.inputs["Subsurface Radius"].default_value = (1.0, 0.32, 0.17)
        n = t.nodes.new("ShaderNodeNormalMap")
        t.links.new(tex("Normal"), n.inputs["Color"])
        t.links.new(n.outputs[0], p.inputs["Normal"])
        me.materials.append(m)
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    return o


def pose(o, G, J, size):
    p = sum(RIG.W[:, k, None] * (J[RIG.I[:, k]] + np.einsum("nij,nj->ni", G[RIG.I[:, k]], RIG.P - RIG.head[RIG.I[:, k]]) * size) for k in range(4))
    o.data.vertices.foreach_set("co", p.astype(np.float32).ravel())
    o.data.update()


def picture(shot, times, out, size, samples):
    import bpy
    import look
    import show_onlooker as show
    from mathutils import Vector
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = SHOTS[shot]
    o = body(WHO)
    show.stage(s.get("dim", 1.0))
    if s.get("target"):
        stone = look.N("stone")
        stone.set(Base_Color=stone.ramp(stone.noise(5, 9, 0.7), (0.3, (0.16, 0.155, 0.15)), (0.7, (0.30, 0.29, 0.27))), Roughness=0.85, Normal=stone.bump(stone.noise(14, 9, 0.7), 0.03, 0.6))
        bpy.ops.mesh.primitive_cube_add(size=1, location=(*(MARK[:2] * SIZES["grown"] + (0, -0.21)), 1.0))
        slab = bpy.context.object
        slab.scale = (1.5, 0.45, 2.0)
        bpy.ops.object.transform_apply(scale=True)
        for kind, much in (("SUBSURF", 6), ("DISPLACE", 0.10)):
            m = slab.modifiers.new(kind, kind)
            if kind == "SUBSURF":
                m.levels = m.render_levels = much
                m.subdivision_type = "SIMPLE"
            else:
                m.texture, m.strength = bpy.data.textures.new("rock", "CLOUDS"), much
                m.texture.noise_scale, m.texture.noise_depth = 0.35, 6
        slab.data.materials.append(stone.m)
        bpy.ops.object.shade_smooth()
    show.setup(size, samples)
    c = bpy.context.scene.cycles
    c.max_bounces, c.denoising_prefilter = 3, "FAST"
    lamps = []
    for _ in range(4):
        d = bpy.data.lights.new("ray", "POINT")
        d.shadow_soft_size = 0.05
        q = bpy.data.objects.new("ray", d)
        bpy.context.scene.collection.objects.link(q)
        lamps.append(q)
    for i, (coat, big, x, y, yaw) in enumerate(s.get("others", ())):
        G, J = runner(RIG).step(1 / FPS, (0, 0, 0), math.radians(yaw), act([(0, "Idle")], 1.7 * i + 2.0))
        pose(body(f"other{i}", coat), G, J * SIZES[big] + (x, y, 0), SIZES[big])
    if "others" in s:
        show.person(*s["man"])
    fall = fallen() if "fall" in s else None
    run = runner(RIG)
    os.makedirs(out, exist_ok=True)
    slaver, clear = drooled(shot, times, runner(RIG), fall) if "others" not in s else {}, spittle()
    damp = bpy.data.materials.new("damp")
    q = next(x for x in damp.node_tree.nodes if x.type == "BSDF_PRINCIPLED")
    q.inputs["Base Color"].default_value, q.inputs["Roughness"].default_value = (0.045, 0.044, 0.042, 1), 0.12
    wets = []
    for t in times:
        f = round(t * FPS)
        file = f"{out}/{shot}_{f:04d}.jpg"
        if os.path.exists(file):
            continue
        G, J = moment(shot, t, run, fall)
        size_ = SIZES["grown"]
        pose(o, G, J, size_)
        for q in wets:
            bpy.data.meshes.remove(q.data)
        wets = wetted(*slaver[f][:3], clear, damp) if f in slaver else []
        k = ease(t / s["seconds"])
        eye = Vector(np.array(s["eye"][0]) * (1 - k) + np.array(s["eye"][1]) * k)
        show.camera(eye, tuple(np.array(s["to"]) + np.array(s.get("follows", (0, 0, 0))) * ease((t - s.get("fall", 0)) / 1.3)), s["lens"])
        rays = looks(shot, t, G, J)
        for q in lamps:
            q.hide_render = True
        n = 0
        for a, b, kind, fills, shows in rays:
            back = (a - b) / np.linalg.norm(a - b)
            for spot, power in ((a - back * 0.10, 5 * fills + 16 * shows), (b + back * 0.20, 85 * shows)):
                if power > 0.05 and n < len(lamps):
                    lamps[n].hide_render, lamps[n].location, lamps[n].data.color, lamps[n].data.energy = False, spot, LIGHT[kind], power * (0.9 + 0.1 * math.sin(97 * t + kind))
                    n += 1
        bpy.context.scene.render.filepath = file
        bpy.ops.render.render(write_still=True)
        if rays:
            w, h = map(int, size.split("x"))
            json.dump({"w": w, "h": h, "cam": list(eye), "look": list(s["to"]), "lens": s["lens"], "t": t, "back": [0, 0, 0],
                       "rays": [{"from": a.tolist(), "to": b.tolist(), "kind": kind, "wide": 0.15 * size_ * 0.86, "fills": fills, "shows": shows} for a, b, kind, fills, shows in rays]}, open(file[:-4] + ".json", "w"))
        print(file, flush=True)


def lay(out):
    """The rays' own light over the pictures: they only add."""
    import glob
    from PIL import Image, ImageChops
    jobs = []
    for q in sorted(glob.glob(out + "/*_[0-9][0-9][0-9][0-9].json")):
        if os.path.exists(q[:-5] + ".rays.jpg"):
            continue
        jobs.append({**json.load(open(q)), "out": q[:-5] + ".ray.jpg"})
    if jobs:
        json.dump(jobs, open(out + "/jobs", "w"))
        subprocess.run(["node", os.path.join(HERE, "../spellfx/preview.js"), out + "/jobs"], check=True, stdout=subprocess.DEVNULL)
    for j in jobs:
        ImageChops.screen(Image.open(j["out"][:-8] + ".jpg").convert("RGB"), Image.open(j["out"]).convert("RGB")).save(j["out"][:-8] + ".rays.jpg", quality=94)


def cut(folder, out, *only):
    import glob
    import soundfile as sf
    root = os.path.join(HERE, "../..")
    art = next(i for i in json.load(open(root + "/assets/animal_art.json"))["imports"] if i["model"] == WHO)
    rate, lines, heard, at = 48000, [], [], 0.0
    for name, s in SHOTS.items():
        if s.get("still") or name not in (only or name):
            continue
        count = round(s["seconds"] * FPS)
        for f in range(count):
            file = f"{folder}/{name}_{f:04d}.jpg"
            laid = file[:-4] + ".rays.jpg"
            lines.append(f"file '{os.path.abspath(laid if os.path.exists(laid) else file)}'\nduration {1 / FPS:.6f}")
        heard += [(at + t, f"{WHO}_{cry}", 1.0) for t, cry in s["cries"]]
        heard += [(at + t0 + q["t"], q["cue"], 1.0) for t0, clip in s["does"] for q in art["sounds"] if q["role"] == clip and clip not in ("Idle", "Attack")]
        for begins, burns, _, _, kind in s.get("looks", ()):
            heard += [(at + begins, "Gaze_Aim", 0.8), (at + burns, "Gaze_" + ("Burn", "Cold", "Shove", "Rot")[kind], 1.0), (at + burns + 0.05, "Gaze_Hit", 0.8)]
        at += count / FPS
    track, turn = np.zeros((int((at + 0.2) * rate), 2), np.float32), {}
    for t, name, loud in heard:
        takes = sorted(glob.glob(f"{root}/game/Content/Rim3D/Sounds/cues/{name}/*.wav"))
        assert takes, name
        turn[name] = turn.get(name, -1) + 1
        d, sr = sf.read(takes[turn[name] % len(takes)], dtype="float32", always_2d=True)
        d = d.mean(1)
        d = np.interp(np.arange(round(len(d) * rate / sr)) * sr / rate, np.arange(len(d)), d)[:max(0, len(track) - int(t * rate))]
        track[int(t * rate):int(t * rate) + len(d)] += (d * loud)[:, None]
    track *= 0.9 / max(0.9, np.abs(track).max())
    sf.write(out + ".wav", track, rate)
    open(out + ".txt", "w").write("\n".join(lines))
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "concat", "-safe", "0", "-i", out + ".txt", "-i", out + ".wav", "-r", str(FPS), "-c:v", "libx264", "-crf", "18", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k", "-shortest", "-movflags", "+faststart", out], check=True)
    os.remove(out + ".txt"), os.remove(out + ".wav")


if JOB == "frames":
    NAME, PART, PARTS, OUT, *MORE = sys.argv[4:]
    picture(NAME, [f / FPS for f in range(round(SHOTS[NAME]["seconds"] * FPS))][int(PART)::int(PARTS)], OUT, MORE[0] if MORE else "960x540", int(MORE[1]) if len(MORE) > 1 else 20)
elif JOB == "still":
    NAME, WHEN, OUT, *MORE = sys.argv[4:]
    FOR = OUT + ".d"
    picture(NAME, [round(float(WHEN) * FPS) / FPS], FOR, MORE[0] if MORE else "960x540", int(MORE[1]) if len(MORE) > 1 else 20)
    lay(FOR)
    DONE = sorted(os.listdir(FOR), key=lambda q: (".rays." in q, "ray" not in q))[-1]
    os.replace(f"{FOR}/{DONE}", OUT)
    subprocess.run(["rm", "-r", FOR], check=True)
elif JOB == "rays":
    lay(sys.argv[4])
elif JOB == "cut":
    cut(*sys.argv[4:])
