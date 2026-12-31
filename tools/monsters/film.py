"""The film of a monster on the move: the finished body, the game's own foot solver, the game's own sounds.

  python3 tools/monsters/film.py <PorchLight|Cradle|Undertow> <folder with Body.npz and T_*.png> plan
  ... still <shot> <seconds> <out.jpg> [WxH samples] | render <shot> <part> <parts> | cut <out.mp4> <who=folder> ...

`plan` works the movement out and looks every frame over for sliding feet, jumps and clipping (Film.npz). `render` draws only the part of
each picture that changes. Folders of the scenes: see show.py."""
import json
import math
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import acts  # noqa: E402
from moves import FPS, STIFF, give_way, look, off_the_ground  # noqa: E402
from rig import Act, Rig, blend, runner  # noqa: E402

STOPS = {"PorchLight": (12, 30, 0.45, 18), "Cradle": (8, 14, 0.35, 12), "Undertow": (6, 14, 0.25, 8),
         "Clatter": (22, 30, 0.6, 30), "WidowFig": (4, 6, 0.5, 5)}   # how hard it stops and sets off (m/s2), its turning
EACH, SIZE, SAMPLES = 2, (960, 540), 18                   # every second frame of the plan is drawn


def mixed(a, b, k):
    """Two acts laid over one another."""
    if k >= 1:
        return b
    out = Act(a.rig)
    out.R = np.array([blend(p, q, k) for p, q in zip(a.R, b.R)])
    out.T = a.T * (1 - k) + b.T * k
    out.extra = blend(a.extra[0], b.extra[0], k), a.extra[1] * (1 - k) + b.extra[1] * k
    out.lies = b.lies
    for n in {*a.own, *b.own}:
        p, q = a.own.get(n), b.own.get(n)
        if (p is None or p[0] <= 0) and (q is None or q[0] <= 0):
            continue
        if p is None or p[0] <= 0:
            out.own[n] = (q[0] * k, *q[1:])
        elif q is None or q[0] <= 0:
            out.own[n] = (p[0] * (1 - k), *p[1:])
        else:
            lie = q[2] if p[2] is None or q[2] is None else blend(p[2], q[2], k)
            out.own[n] = (p[0] * (1 - k) + q[0] * k, np.asarray(p[1]) * (1 - k) + np.asarray(q[1]) * k, lie, p[3] * (1 - k) + q[3] * k)
    return out


class Shot:
    """`ways`: from when on it goes where, how fast, facing what (degrees; None: the way it goes). `does`: from when on which of its clips.
    `eye`, `to`, `lens`: the picture. `lit`: from when on its lamp burns or not. `cries`: when it makes which of its cries.
    `lift`: the finished picture's dark parts this much brighter (a gamma)."""

    def __init__(self, seconds, start, ways, does, eye, to, lens, lit=(), cries=(), man=None, lift=1.0):
        self.seconds, self.start, self.ways, self.does, self.eye, self.to, self.lens = seconds, start, ways, does, eye, to, lens
        self.lit, self.cries, self.man, self.lift = lit, cries, man, lift


SHOTS = {
    "PorchLight": {
        "knock": Shot(4.3, (0, 0, -78), [(0, (0, 0), 0, -78)], [(0.0, "Idle"), (0.7, "Call"), (3.7, "Idle")], (-2.9, -7.0, 1.5), (0.45, -0.6, 1.95), 27, lit=[(0, 1), (3.95, 0.3), (4.02, 1), (4.10, 0)], cries=[(0.05, "Idle")], man=(1.7, -1.9, 150), lift=1.25),
        "run": Shot(4.9, (0, 7.5, -90), [(0, (0, 7.5), 0, -90), (0.15, (-0.2, -1.2), 7, None), (1.65, (-0.2, -1.2), 0, -100)], [(0.0, None), (1.42, "Attack"), (2.25, "AttackL"), (3.0, "Roar")], (-2.6, -8.3, 1.45), (-0.15, -0.6, 2.35), 23,
                    lit=[(0, 0), (3.12, 0.4), (3.40, 0.12), (4.72, 0.4)], cries=[(1.42, "Effort"), (2.27, "Effort")], lift=1.4),
    },
    "Cradle": {
        "run": Shot(6.9, (-9.5, 1.0, -10), [(0, (0.35, -1.0), 6.2, None), (1.45, (0.35, -1.0), 6.2, -128)],
                    [(0.0, None), (1.9, "Idle"), (2.7, "Attack"), (3.45, "AttackL"), (4.25, "Roar"), (6.25, "Idle")], (-1.5, -5.9, 1.45), (0.25, 0.0, 0.85), 26, cries=[(0.9, "Idle"), (2.73, "Effort"), (3.48, "Effort")], man=(2.75, 0.75, -60)),
    },
    "Undertow": {
        "run": Shot(5.6, (3.6, 2.6, -115), [(0, (3.6, 2.6), 0, -115), (1.2, (-0.5, -0.6), 5, None), (2.2, (-0.5, -0.6), 5, -108)], [(0.0, "Idle"), (1.2, None), (2.5, "Idle"), (2.9, "Attack"), (3.9, "Idle"), (4.1, "AttackBite"), (5.2, "Idle")], (-1.6, -5.9, 1.35), (0.55, 0.0, 0.8), 27,
                    cries=[(0.15, "Idle"), (2.9, "Effort"), (4.15, "Effort")], man=(2.9, -1.2, 160)),
        "death": Shot(3.6, (-0.5, -0.6, -108), [(0, (-0.5, -0.6), 0, -108)], [(0.0, "Idle"), (0.35, "Death")], (2.6, -5.6, 1.35), (-0.45, -0.7, 0.55), 30, cries=[(0.35, "Death")]),
    },
    # Those are planned here and filmed by film_hard.py.
    "Clatter": {
        "run": Shot(5.0, (-7, 1, 0), [(0, (-7, 1), 0, 0), (0.3, (0, 0), 9.5, None), (1.3, (0, 0), 9.5, -120), (2.6, (3, -3), 4, None)], [(0.0, "Idle"), (0.3, None), (1.6, "Idle"), (1.9, "Attack"), (2.6, None), (4.1, "AttackBite")], (0, -5, 1), (0, 0, 0.3), 27),
    },
    "WidowFig": {
        "run": Shot(9.0, (-9, 2, -10), [(0, (-9, 2), 0, -10), (0.4, (0, 0), 4.5, None), (3.2, (0, 0), 4.5, -110), (7.2, (1, -4), 1.3, None)], [(0.0, "Idle"), (0.4, None), (4.0, "Idle"), (5.4, "Attack"), (7.0, None)], (0, -9, 2), (0, 0, 2), 27),
    },
}


def plan(who, folder):
    rig = Rig(folder, who)
    brake, push, turns, snap = STOPS[who]
    moves, clips = np.load(folder + "/Moves.npz"), acts.clips(rig)
    goes = "Walk" in rig.rules.get("moves", {})
    out, good = {}, True
    for name, s in SHOTS[who].items():
        r = runner(rig)
        p, v, yaw, spin, u, fast = np.array(s.start[:2], float), np.zeros(2), math.radians(s.start[2]), 0.0, 0.0, 0.0
        frames, moved = [], []
        round_ = {k: (len(moves[k + "_J"]) - 1) / FPS for k in ("Walk", "Run")}
        most, was = math.radians(rig.rules["carry"]["turnDeg"]), None
        for f in range(-60, round(s.seconds * FPS) + 1):
            t = f / FPS
            _, to, pace, face = s.ways[max(0, sum(w[0] <= t for w in s.ways) - 1)]
            if f >= 0:
                gap = np.array(to, float) - p
                d = np.linalg.norm(gap)
                want = gap / max(d, 1e-6) * min(pace, math.sqrt(2 * brake * d), d * FPS)
                dv = want - v
                v = v + dv * min(1, push / FPS / max(np.linalg.norm(dv), 1e-9))
                p = p + v / FPS
            speed = float(np.linalg.norm(v))
            aim = math.radians(face) if face is not None else math.atan2(v[1], v[0]) if speed > 0.6 else yaw
            off = (aim - yaw + math.pi) % (2 * math.pi) - math.pi
            spin += float(np.clip(np.clip(off * 7, -most * turns, most * turns) - spin, -snap / FPS, snap / FPS))
            yaw += spin / FPS
            fast += (min(1.0, speed / rig.rules["run"]) - fast) * 0.12
            if goes:                                           # recorded steps are as long as they are: it takes as many as the way needs
                u += speed / FPS / (rig.rules["run"] * round_["Run"] * fast + rig.rules["walk"] * round_["Walk"] * (1 - fast))
            else:
                u += (1 / FPS) / (round_["Run"] * fast + round_["Walk"] * (1 - fast)) if speed > 0.1 else 0
            own = mixed(clips["Idle"][0](rig, t + 60), acts.going(rig, u % 1.0, fast), min(1.0, fast * 2.5))
            i = max(0, sum(q[0] <= t for q in s.does) - 1)

            def doing(i, t):
                at, clip = s.does[i]
                return clips[clip][0](rig, min(max(0.0, t - at), clips[clip][1] if clip != "Idle" else 1e9)) if clip else own
            a, k = doing(i, t), min(1.0, max(0.0, t - s.does[i][0]) / 0.16)
            if i and k < 1:
                a = mixed(doing(i - 1, t), a, k * k * (3 - 2 * k))
            G, J = r.step(1 / FPS, (*p, 0), yaw, a, hold=speed < 0.1 and s.does[i][1] not in (None, "Idle"))
            if f >= 0:
                frames.append((G, J, list(r.stands), 0.0, r.missed))
        frames = give_way(rig, frames, False)
        if who in STIFF:
            frames = off_the_ground(rig, frames)
        good &= look(rig, name, frames)
        out[name + "_G"], out[name + "_J"] = (np.array([q[n] for q in frames], np.float32) for n in (0, 1))
        out[name + "_S"] = np.array([q[2] for q in frames])
    np.savez(folder + "/Film.npz", **out)
    return good


def body(rig, who, folder):
    import bpy
    from town_set import link
    me = bpy.data.meshes.new(who)
    me.from_pydata(rig.P.tolist(), [], rig.F.tolist())
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    me.uv_layers.new(name="UV").data.foreach_set("uv", rig.d["UV"][rig.F.ravel()].astype(np.float32).ravel())
    me.polygons.foreach_set("material_index", rig.d["slot"])
    me.attributes.new("velocity", "FLOAT_VECTOR", "POINT")
    glow = None
    for tag in ("Skin", "Hard"):
        m = bpy.data.materials.new(tag)
        m.use_nodes = True
        t = m.node_tree
        p = next(x for x in t.nodes if x.type == "BSDF_PRINCIPLED")

        def tex(what, data=True):
            file = f"{folder}/T_{who}_{tag}_{what}.png"
            if not os.path.exists(file):
                return None
            n = t.nodes.new("ShaderNodeTexImage")
            n.image = bpy.data.images.load(file)
            if data:
                n.image.colorspace_settings.name = "Non-Color"
            return n.outputs[0]
        for what, slot in (("BaseColor", "Base Color"), ("Rough", "Roughness"), ("Metal", "Metallic"), ("Glow", "Emission Color")):
            o = tex(what, what not in ("BaseColor", "Glow"))
            if o:
                t.links.new(o, p.inputs[slot])
                glow = p.inputs["Emission Strength"] if what == "Glow" else glow
        if tag == "Skin":
            p.inputs["Subsurface Weight"].default_value, p.inputs["Subsurface Scale"].default_value = 0.2, 0.010
            p.inputs["Subsurface Radius"].default_value = (1.0, 0.32, 0.17)
        n = t.nodes.new("ShaderNodeNormalMap")
        t.links.new(tex("Normal"), n.inputs["Color"])
        t.links.new(n.outputs[0], p.inputs["Normal"])
        me.materials.append(m)
    return link(who, me), glow


def scene(who, shot):
    import bpy
    import show
    import town_set
    from mathutils import Vector
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    show.PLANT.clear()
    if who == "PorchLight":
        gone = [(*(np.array(shot.start[:2]) * k + np.array((-0.2, -1.2)) * (1 - k)), 1.25) for k in np.linspace(0, 1, 9)] if shot.start[1] else []
        show.jungle(shot.eye, gone, 7.0)
        show.sky("satara_night_no_lamps", 0.9, 130, (0.50, 0.70, 1.0))
        show.light("SUN", (6, 5, 9), (0, 0, 1), 0.9, (0.55, 0.70, 1.0), 0.02)
        for at, power in (((-6.5, -2.0, 5.5), 420), ((5.0, 3.5, 6.0), 520), ((-4.0, -8.5, 4.5), 110)):    # the moon, where the leaves let it in
            show.light("POINT", at, (0, 0, 0), power, (0.50, 0.68, 1.0), 0.5)
        s.view_settings.exposure = 1.2
    elif who == "Cradle":
        town_set.SHEET.clear()
        town_set.use(show.KIT, show.SHEETS, show.SCANS)
        town_set.street(clear=True)
        for i, piece in enumerate(["LR_WallTile_B", "LR_WallTile_W", "LR_WallTile_A", "LR_WallTar_B", "LR_WallTar_W", "LR_WallTar_A"] * 2):
            town_set.piece(piece, 7.4 + i, 4.6)
            town_set.piece(piece, -7.6 - i, 4.2)
        town_set.sky(200)
        s.view_settings.exposure = 0.2
    else:
        show.beach()
        show.sky("kloppenheim_02_puresky", 0.40, 100, (0.70, 0.84, 1.0))
        show.light("SUN", (-5, -3, 6), (0, 0, 0), 1.1, (0.78, 0.86, 1.0), 0.02)
        show.light("SUN", (4, 7, 5), (0, 0, 0), 0.45, (0.78, 0.86, 1.0), 0.6)
        s.view_settings.exposure = 0.7
    if shot.man:
        town_set.man((*shot.man[:2], 0), shot.man[2], gear=who == "Cradle")
    cam = bpy.data.cameras.new("c")
    cam.lens = shot.lens
    c = show.link("c", cam)
    eye, to = Vector(shot.eye), Vector(shot.to)
    c.location, c.rotation_euler, s.camera = eye, (to - eye).to_track_quat("-Z", "Y").to_euler(), c
    r = s.render
    r.engine, s.cycles.use_denoising, s.cycles.transparent_max_bounces = "CYCLES", True, 10
    s.cycles.use_adaptive_sampling, s.cycles.adaptive_threshold, s.cycles.max_bounces = True, 0.06, 4
    s.cycles.caustics_reflective = s.cycles.caustics_refractive = False
    r.use_persistent_data, r.fps, r.use_motion_blur, r.motion_blur_shutter = True, FPS // EACH, True, 0.4
    r.use_simplify, s.cycles.texture_limit_render = True, "2048"
    s.view_settings.view_transform, s.view_settings.look = "AgX", "AgX - Medium High Contrast"
    r.image_settings.file_format, r.image_settings.quality = "JPEG", 96
    bpy.context.view_layer.update()
    return s, c


def frame_box(s, co, p, sun, margin=0.03):
    """The part of the picture it and its shadow are in, 0 to 1."""
    from bpy_extras.object_utils import world_to_camera_view as see
    from mathutils import Vector
    q = p[::60]
    low = q * (1, 1, 0) + np.array((*sun, 0)) * q[:, 2:3]
    xy = np.array([see(s, co, Vector(v)) for v in np.concatenate([q, q * (1, 1, 0), low])])
    xy = xy[xy[:, 2] > 0.3]
    if not len(xy):
        return None
    a, b = np.clip(xy[:, :2].min(0) - margin, 0, 1), np.clip(xy[:, :2].max(0) + margin, 0, 1)
    return (a[0], b[0], a[1], b[1]) if (b - a).min() > 0.02 else None


SUN = {"PorchLight": (-0.75, -0.62), "Cradle": (0.45, 0.35), "Undertow": (0.83, 0.5)}


def shoot(who, folder, name, frames, out, size=SIZE, samples=SAMPLES):
    import bpy
    import show
    from PIL import Image, ImageDraw, ImageFilter
    os.makedirs(out, exist_ok=True)
    shot, rig = SHOTS[who][name], Rig(folder, who)
    F = np.load(folder + "/Film.npz")
    G, J = F[name + "_G"].astype(float), F[name + "_J"].astype(float)
    s, co = scene(who, shot)
    o, glow = body(rig, who, folder)
    r = s.render
    r.resolution_x, r.resolution_y = size
    lamps = [show.light("POINT", (0, 0, 0), (0, 0, -1), 17, (1.0, 0.50, 0.17), 0.10) for _ in range(6)] if who == "PorchLight" else []
    empty = f"{out}/empty_{name}_{os.getpid()}.jpg"
    backs = []
    for f in frames:
        t, file = f / FPS, f"{out}/{name}_{f:04d}.jpg"
        if os.path.exists(file):
            continue
        lit = [k for at, k in shot.lit if at <= t][-1] if shot.lit else 0
        for i, q in enumerate(lamps):
            a = i * math.pi / 3
            q.location = J[f][rig.at["Head"]] + G[f][rig.at["Head"]] @ (rig.d["head_at"] - rig.head[rig.at["Head"]] + np.array((0.26 * math.cos(a), 0.26 * math.sin(a), -0.30)))
            q.data.energy, q.hide_render = 34 * lit * min(1.0, lit * 2.5), lit <= 0
        if glow:
            glow.default_value = 9.0 * lit * lit
        p = rig.skin(G[f], J[f])
        a, b = max(f - 1, 0), min(f + 1, len(G) - 1)
        v = (rig.skin(G[b], J[b]) - rig.skin(G[a], J[a])) * FPS / max(b - a, 1)
        o.data.vertices.foreach_set("co", p.astype(np.float32).ravel())
        o.data.attributes["velocity"].data.foreach_set("vector", v.astype(np.float32).ravel())
        o.data.update()
        box = frame_box(s, co, p, SUN[who])
        lamp = J[f][rig.at["Head"]] if lit else np.zeros(3)
        back = next((q for at, k, q in backs if k == lit and np.linalg.norm(at - lamp) < 0.22), None)
        if back is None:                                   # the place without it, once for every place its lamp burns
            o.hide_render, s.cycles.samples, r.filepath, r.use_border = True, samples * 2, empty, False
            bpy.ops.render.render(write_still=True)
            back, o.hide_render = Image.open(empty).convert("RGB"), False
            backs.append((lamp, lit, back))
        if box is None:
            back.save(file, quality=95)
            continue
        s.cycles.samples = samples if who != "PorchLight" else samples * 5 // 9   # leaves are slow, and the dark forgives
        px = [min(int(q * n), n) for q, n in zip(box, (size[0], size[0], size[1], size[1]))]
        r.use_border, r.use_crop_to_border = True, True
        r.border_min_x, r.border_max_x, r.border_min_y, r.border_max_y = (min((q + 0.5) / n, 1.0) for q, n in zip(px, (size[0], size[0], size[1], size[1])))
        r.filepath = f"{out}/part_{os.getpid()}.jpg"
        bpy.ops.render.render(write_still=True)
        part = Image.open(r.filepath).convert("RGB")
        x, y = px[0], size[1] - px[3]
        edge, e = Image.new("L", part.size, 0), max(3, size[0] // 90)
        ImageDraw.Draw(edge).rectangle((0 if x <= 1 else e, 0 if y <= 1 else e, part.size[0] - (0 if x + part.size[0] >= size[0] - 1 else e), part.size[1] - (0 if y + part.size[1] >= size[1] - 1 else e)), fill=255)
        full = back.copy()
        full.paste(part, (x, y), edge.filter(ImageFilter.GaussianBlur(e / 2.5)))
        full.save(file, quality=95)


def cut(out, folders):
    """The pictures one after another, with the sounds the game plays at those moments."""
    import glob
    import soundfile as sf
    from PIL import Image
    root = os.path.join(HERE, "../..")
    imports = {i["model"]: i for i in json.load(open(root + "/assets/animal_art.json"))["imports"]}
    rate, lines, events, at = 48000, [], [], 0.0
    for who, folder in folders:
        art = imports["PartyCradle" if who == "Cradle" else who]
        for name, s in SHOTS[who].items():
            F = np.load(folder + "/Film.npz")
            stands = F[name + "_S"]
            count = len(range(0, len(stands), EACH))
            for f in range(0, len(stands), EACH):
                file = f"{folder}/film/{name}_{f:04d}.jpg"
                if s.lift != 1:
                    bright = file.replace(".jpg", ".bright.jpg")
                    Image.open(file).point([round(255 * (i / 255) ** (1 / s.lift)) for i in range(256)] * 3).save(bright, quality=95)
                    file = bright
                lines.append(f"file '{file}'\nduration {EACH / FPS:.6f}")
            events += [(at + t, f"{who}_{cry}", 1.0) for t, cry in s.cries]
            for i, (t0, clip) in enumerate(s.does):
                end = s.does[i + 1][0] if i + 1 < len(s.does) else s.seconds
                events += [(at + t0 + q["t"], q["cue"], 1.0) for q in art["sounds"] if q["role"] == clip and t0 + q["t"] < end]
            for f in range(1, len(stands)):
                events += [(at + f / FPS, f"{who}_Step", 0.6) for k in np.nonzero(stands[f] & ~stands[f - 1])[0]]
            at += count * EACH / FPS
    track, turn = np.zeros((int((at + 0.2) * rate), 2), np.float32), {}
    for t, cue, loud in events:
        takes = sorted(glob.glob(f"{root}/game/Content/Rim3D/Sounds/cues/{cue}/*.wav"))
        assert takes, cue
        turn[cue] = turn.get(cue, -1) + 1
        d, sr = sf.read(takes[turn[cue] % len(takes)], dtype="float32", always_2d=True)
        d = d.mean(1)
        n = round(len(d) * rate / sr)
        d = np.interp(np.arange(n) * sr / rate, np.arange(len(d)), d)[:max(0, len(track) - int(t * rate))]
        track[int(t * rate):int(t * rate) + len(d)] += (d * loud)[:, None]
    track *= 0.9 / max(0.9, np.abs(track).max())
    sf.write(out + ".wav", track, rate)
    open(out + ".txt", "w").write("\n".join(lines))
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "concat", "-safe", "0", "-i", out + ".txt", "-i", out + ".wav", "-r", str(FPS // EACH), "-c:v", "libx264", "-crf", "18", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k", "-shortest", "-movflags", "+faststart", out], check=True)
    os.remove(out + ".txt"), os.remove(out + ".wav")


if __name__ == "__main__":
    if sys.argv[1] == "cut":
        cut(sys.argv[2], [q.split("=") for q in sys.argv[3:]])
        sys.exit()
    WHO, FOLDER, JOB, *REST = sys.argv[1:]
    if JOB == "plan":
        sys.exit(0 if plan(WHO, FOLDER) else 1)
    if JOB == "still":
        import shutil
        f = round(float(REST[1]) * FPS)
        SMALL = tuple(map(int, REST[3].split("x"))) if len(REST) > 3 else SIZE
        TMP = f"/tmp/still_{os.getpid()}"
        shoot(WHO, FOLDER, REST[0], [f], TMP, SMALL, int(REST[4]) if len(REST) > 4 else SAMPLES)
        shutil.copy(f"{TMP}/{REST[0]}_{f:04d}.jpg", REST[2])
    if JOB == "render":
        NAME, PART, PARTS = REST[0], int(REST[1]), int(REST[2])
        ALL = list(range(0, len(np.load(FOLDER + "/Film.npz")[NAME + "_G"]), EACH))
        shoot(WHO, FOLDER, NAME, ALL[PART::PARTS], FOLDER + "/film")
