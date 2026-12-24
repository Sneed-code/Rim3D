"""The film of the Guess on the move: the game's own foot solver over real ground, sixty pictures a second.

  python3 tools/party_line/film.py <folder with Body.npz and T_Guess_*.png> <kit> <sheets> <scans> plan
  ... check | sheet <shot> <every> | render <shot> <part> <parts> | cut <out.mp4>

`plan` works the movement out (Film.npz), `check` looks at every frame for sliding feet, jumps and clipping, `sheet` draws small
pictures to look at, `render` the real ones (several parts side by side), `cut` puts them together at full and half speed."""
import math
import os
import subprocess
import sys

import bpy
import numpy as np
from mathutils import Vector

import acts
import town_set
from moves import look, with_guard
from stride import Rig, Runner, alive, blend, prowl

FOLDER, KIT, SHEETS, SCANS, JOB = sys.argv[1:6]
FPS = 60
town_set.use(KIT, SHEETS, SCANS)
RIG = Rig(FOLDER)
CRATES = [("TW_SupplyCrate", 0.05, -1.55, 90), ("TW_SupplyCrate", 0.0, -0.57, 86), ("TW_SupplyCrate", 0.06, 0.42, 93)]
DRUMS = (1.15, -1.0, 25)
LENS, SIZE = {"run": 27, "strike": 30}, (1280, 720)
EYES = {"run": ((-0.6, -8.6, 1.55), (-0.1, 0.0, 0.95)), "strike": ((-2.6, -7.2, 1.5), (-1.05, -0.6, 1.15))}


def heights(pieces, step=0.02):
    """How high what stands on the ground is, everywhere: a grid the feet feel."""
    from mathutils.bvhtree import BVHTree
    bpy.ops.wm.read_factory_settings(use_empty=True)
    town_set.SHEET.clear()
    for p in pieces:
        town_set.piece(p[0], p[1], p[2], 0, p[3])
    bpy.context.view_layer.update()
    pts, tris = [], []
    for o in bpy.data.objects:
        if o.type == "MESH":
            n = len(pts)
            pts += [o.matrix_world @ v.co for v in o.data.vertices]
            tris += [[n + i for i in f.vertices] for f in o.data.polygons]
    tree = BVHTree.FromPolygons(pts, tris)
    lo = np.array([min(p.x for p in pts), min(p.y for p in pts)]) - 0.1
    n = np.ceil((np.array([max(p.x for p in pts), max(p.y for p in pts)]) + 0.1 - lo) / step).astype(int)
    grid = np.zeros(n)
    for i in range(n[0]):
        for j in range(n[1]):
            hit = tree.ray_cast(Vector((lo[0] + i * step, lo[1] + j * step, 5)), Vector((0, 0, -1)))[0]
            grid[i, j] = max(0.0, hit.z) if hit else 0.0

    def at(x, y):
        a, b = int(round((x - lo[0]) / step)), int(round((y - lo[1]) / step))
        return float(grid[a, b]) if 0 <= a < n[0] and 0 <= b < n[1] else 0.0
    return at


class Mover:
    """Where it goes: as fast as it likes at once, turned to face its way."""

    def __init__(self, x, y, yaw):
        self.p, self.v, self.yaw, self.spin = np.array((x, y), float), np.zeros(2), yaw, 0.0

    def step(self, dt, to, pace, face, grip=95.0):
        gap = np.array(to, float) - self.p
        d = np.linalg.norm(gap)
        want = gap / max(d, 1e-6) * min(pace, math.sqrt(2 * grip * 0.8 * d), d / dt)
        dv = want - self.v
        n = np.linalg.norm(dv)
        self.v = self.v + dv * min(1, grip * dt / max(n, 1e-9))
        self.p = self.p + self.v * dt
        if face is None:
            face = math.atan2(self.v[1], self.v[0]) if np.linalg.norm(self.v) > 1 else self.yaw
        off = (face - self.yaw + math.pi) % (2 * math.pi) - math.pi
        w = 21.0                                              # it faces about in a sixth of a second
        for _ in range(4):
            self.spin += (off * w * w - 2 * 0.9 * w * self.spin) * dt / 4
            self.yaw += self.spin * dt / 4
            off -= self.spin * dt / 4


def mixed(a, b, k):
    """Two acts laid over one another."""
    if k >= 1:
        return b
    (Ra, Ta), (ta, sa), oa = a
    (Rb, Tb), (tb, sb), ob = b
    R = np.array([blend(p, q, k) for p, q in zip(Ra, Rb)])
    return (R, Ta * (1 - k) + Tb * k), (blend(ta, tb, k), sa * (1 - k) + sb * k), acts.onto(oa, ob, k)


def shot_run(ground):
    """Out of a dead stop, over the crates, a stop, about, and away again."""
    m = Mover(-4.1, -0.35, math.radians(-20))
    legs = [(0.0, (-4.1, -0.35), 0, None), (0.75, (3.35, -0.75), 11, None), (1.95, (3.35, -0.75), 0, math.radians(-105)), (2.30, (1.9, -3.7), 11, None), (2.44, (-2.4, -3.0), 11, None),
            (3.45, (-2.4, -3.0), 0, math.radians(35)), (3.75, (-1.5, -3.6), 7, math.radians(60)), (4.12, (-2.2, 0.9), 10, None), (4.6, (-6.5, 1.4), 11, None)]
    return play(m, legs, 5.15, lambda t, g, pose: None, ground)


def shot_strike(ground):
    """Out of the run into the leap, and four blows before the drums have settled."""
    reach = 2.42
    face = 0.0
    stand = (DRUMS[0] - reach, DRUMS[1])
    away = (stand[0] - 1.35, stand[1] + 0.35)
    legs = [(0.0, (-9.5, DRUMS[1] + 0.5), 0, face), (0.25, (stand[0], stand[1]), 11, None), (0.74, stand, 12.0, face), (2.20, away, 9, face), (3.65, (-9.0, -2.6), 11, None)]
    g = lambda fn, k=0.55: (lambda t, c: with_guard(RIG, fn(t, c), k))
    parts = [(0.78, 0.0, g(lambda t, c: acts.leap(RIG, min(t, 0.30), 0.30, c), 0.8)), (1.06, 0.05, g(lambda t, c: acts.rake(RIG, t + 0.05, "R", c))), (1.32, 0.0, g(lambda t, c: acts.rake(RIG, t, "L", c))),
             (1.60, 0.0, g(lambda t, c: acts.bite(RIG, t, c))), (1.86, 0.0, g(lambda t, c: acts.rake(RIG, t, "R", c))), (2.20, 0.0, None), (2.56, 0.0, g(lambda t, c: acts.call(RIG, t * 1.35, c), 0.2)), (3.62, 0.0, None)]

    def doing(t, own, c):
        now = [i for i, p in enumerate(parts) if p[0] <= t]
        if not now:
            return None
        i = now[-1]
        fn = parts[i][2]
        a = fn(t - parts[i][0], c) if fn else own
        k = min(1, (t - parts[i][0]) / 0.075)
        if k < 1:
            was = parts[i - 1][2] if i else None
            b = was(t - parts[i - 1][0], c) if was else own
            a = mixed(b, a, k * k * (3 - 2 * k))
        if parts[0][0] <= t < parts[1][0]:                    # off the ground: a flat, long arc
            s = (t - parts[0][0]) / (parts[1][0] - parts[0][0])
            a = (a[0], (a[1][0], a[1][1] + np.array((0, 0, 0.42 * 4 * s * (1 - s)))), a[2])
        return a
    return play(Mover(-9.5, DRUMS[1] + 0.5, 0.0), legs, 4.25, doing, ground)


HITS = [(1.16, 1.0), (1.47, 1.1), (1.73, 0.6), (2.01, 1.2)]


def play(m, legs, seconds, doing, ground):
    r = Runner(RIG, ground)
    out = []
    fast = 0.0
    for f in range(-60, round(seconds * FPS)):
        t = f / FPS
        leg = legs[max(0, sum(q[0] <= t for q in legs) - 1)]
        if f >= 0:
            m.step(1 / FPS, leg[1], leg[2], leg[3])
        else:
            m.yaw = legs[0][3] if legs[0][3] is not None else m.yaw
        speed = np.linalg.norm(m.v)
        fast += (min(1, speed / 9) - fast) * 0.22
        R, T = alive(RIG, t + 3, 1 - 0.75 * fast)
        extra = prowl(RIG, R, 0.12 + 0.88 * fast)
        own = ((R, T), extra, {})
        a = doing(t, own, t + 3) or own
        r.own = a[2]
        G, J = r.step(1 / FPS, (*m.p, 0), m.yaw, a[0], a[1], hold=bool(a[2]) or speed < 0.1)
        if f >= 0:
            out.append((G, J, list(r.stands), 0.0))
    return out


def plan():
    sets = {"run": CRATES, "strike": [("TW_OilDrums", *DRUMS)]}
    out = {}
    for name, fn in (("run", shot_run), ("strike", shot_strike)):
        floor = heights(sets[name])
        fr = fn(floor)
        look(RIG, name, fr, floor=floor)
        out[name + "_G"], out[name + "_J"] = np.array([f[0] for f in fr], np.float32), np.array([f[1] for f in fr], np.float32)
        tips = np.concatenate([(f[1] + np.einsum("nij,nj->ni", f[0], RIG.tail - RIG.head))[None] for f in fr])
        v = np.linalg.norm(np.diff(tips, axis=0), axis=2) * FPS
        print(f"  {name}: {len(fr) / FPS:.2f} s, its middle at up to {np.linalg.norm(np.diff(out[name + '_J'][:, 0], axis=0), axis=1).max() * FPS:.1f} m/s, a fingertip at up to {v.max():.0f}")
    np.savez_compressed(FOLDER + "/Film.npz", **out)


def rock(t):
    """How the drums take the blows, degrees."""
    a = 0.0
    for at, hard in HITS:
        s = t - at
        if s > 0:
            a += 5.2 * hard * math.sin(s * 21) * math.exp(-s * 5.5)
    return max(a, -2.0) if a < 0 else a


def picture(tag, what, data=False):
    im = bpy.data.images.load(f"{FOLDER}/T_Guess_{tag}_{what}.png")
    if data:
        im.colorspace_settings.name = "Non-Color"
    return im


def scene(name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    town_set.SHEET.clear()
    s = bpy.context.scene
    town_set.street(clear=True)
    for i, piece in enumerate(["LR_WallTile_B", "LR_WallTile_W", "LR_WallTile_A", "LR_WallTar_B", "LR_WallTar_W", "LR_WallTar_A"] * 2):
        town_set.piece(piece, 7.4 + i, 4.6)                   # the houses next to it
        town_set.piece(piece, -7.6 - i, 4.2)
    town_set.piece("TW_LinePole", 6.7, 3.3, 0, 70)
    town_set.sky(150)
    for p in (CRATES if name == "run" else []):
        town_set.piece(p[0], p[1], p[2], 0, p[3])
    drums = None
    if name == "strike":
        drums = town_set.piece("TW_OilDrums", DRUMS[0], DRUMS[1], 0, DRUMS[2])
    town_set.man((1.75, 2.35, 0) if name == "run" else (-0.35, 1.75, 0), -12 if name == "run" else 8)
    me = bpy.data.meshes.new("Guess")
    me.from_pydata(RIG.P.tolist(), [], RIG.F.tolist())
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    me.uv_layers.new(name="UV").data.foreach_set("uv", RIG.d["UV"][RIG.F.ravel()].astype(np.float32).ravel())
    me.polygons.foreach_set("material_index", RIG.d["slot"])
    me.attributes.new("velocity", "FLOAT_VECTOR", "POINT")
    for tag in ("Skin", "Hard"):
        m = bpy.data.materials.new(tag)
        m.use_nodes = True
        t = m.node_tree
        p = next(x for x in t.nodes if x.type == "BSDF_PRINCIPLED")

        def tex(what, data=True):
            n = t.nodes.new("ShaderNodeTexImage")
            n.image = picture(tag, what, data)
            return n.outputs[0]
        t.links.new(tex("BaseColor", False), p.inputs["Base Color"])
        t.links.new(tex("Rough"), p.inputs["Roughness"])
        if tag == "Hard":
            t.links.new(tex("Metal"), p.inputs["Metallic"])
        else:
            p.inputs["Subsurface Weight"].default_value, p.inputs["Subsurface Scale"].default_value = 0.25, 0.010
            p.inputs["Subsurface Radius"].default_value = (1.0, 0.32, 0.17)
        nm = t.nodes.new("ShaderNodeNormalMap")
        t.links.new(tex("Normal"), nm.inputs["Color"])
        t.links.new(nm.outputs[0], p.inputs["Normal"])
        me.materials.append(m)
    o = town_set.link("Guess", me)
    cam = bpy.data.cameras.new("c")
    cam.lens = LENS[name]
    co = town_set.link("c", cam)
    eye, to = (Vector(v) for v in EYES[name])
    co.location, co.rotation_euler = eye, (to - eye).to_track_quat("-Z", "Y").to_euler()
    s.camera = co
    s.render.engine, s.cycles.use_denoising, s.render.fps = "CYCLES", True, FPS
    s.render.use_motion_blur, s.render.motion_blur_shutter = True, 0.5
    s.cycles.max_bounces, s.render.use_persistent_data = 5, True
    s.view_settings.view_transform, s.view_settings.look, s.view_settings.exposure = "AgX", "AgX - Medium High Contrast", 0.35
    s.render.image_settings.file_format, s.render.image_settings.quality = "JPEG", 96
    return s, o, co, drums


def frame_box(s, co, p, margin=0.045):
    """The part of the picture it and its shadow are in, 0 to 1."""
    from bpy_extras.object_utils import world_to_camera_view as see
    q = p[::60]
    low = q.copy()
    low[:, 2] = 0
    side = low + np.array((0.45, 0.35, 0)) * q[:, 2:3]
    xy = np.array([see(s, co, Vector(v)) for v in np.concatenate([q, low, side])])
    xy = xy[xy[:, 2] > 0.3]
    if not len(xy):
        return None
    a, b = np.clip(xy[:, :2].min(0) - margin, 0, 1), np.clip(xy[:, :2].max(0) + margin, 0, 1)
    return (a[0], b[0], a[1], b[1]) if (b - a).min() > 0.02 else None


def shoot(name, frames, folder, size, samples):
    """Draws these frames: once the empty place, then only the part of each picture the creature is in, laid over it."""
    from PIL import Image, ImageDraw, ImageFilter
    os.makedirs(folder, exist_ok=True)
    F = np.load(FOLDER + "/Film.npz")
    G, J = F[name + "_G"].astype(float), F[name + "_J"].astype(float)
    s, o, co, drums = scene(name)
    s.render.resolution_x, s.render.resolution_y = size
    o.hide_render = True
    empty = f"{folder}/empty_{os.getpid()}.jpg"
    s.cycles.samples, s.render.filepath = max(48, samples * 3), empty
    bpy.ops.render.render(write_still=True)
    back = Image.open(empty).convert("RGB")
    o.hide_render = False
    s.cycles.samples = samples
    rest = drums.rotation_euler.copy() if drums else None
    where = drums.location.copy() if drums else None
    for f in frames:
        p = RIG.skin(G[f], J[f])
        a, b = max(f - 1, 0), min(f + 1, len(G) - 1)
        v = (RIG.skin(G[b], J[b]) - RIG.skin(G[a], J[a])) * FPS / max(b - a, 1)
        o.data.vertices.foreach_set("co", p.astype(np.float32).ravel())
        o.data.attributes["velocity"].data.foreach_set("vector", v.astype(np.float32).ravel())
        o.data.update()
        box = frame_box(s, co, p)
        deg = rock(f / FPS) if drums else 0
        if drums:
            from mathutils import Matrix
            pivot = Vector((DRUMS[0] + (0.42 if deg > 0 else -0.42), DRUMS[1], 0))
            drums.matrix_world = Matrix.Translation(pivot) @ Matrix.Rotation(math.radians(deg), 4, "Y") @ Matrix.Translation(-pivot) @ (Matrix.Translation(where) @ rest.to_matrix().to_4x4())
            if abs(deg) > 0.02 and box:
                from bpy_extras.object_utils import world_to_camera_view as see
                xy = np.array([see(s, co, Vector((DRUMS[0] + x, DRUMS[1] + y, z)))[:2] for x in (-1, 1) for y in (-1, 1) for z in (0, 1.7)])
                box = (max(0, min(box[0], xy[:, 0].min())), min(1, max(box[1], xy[:, 0].max())), max(0, min(box[2], xy[:, 1].min())), min(1, max(box[3], xy[:, 1].max())))
        out = f"{folder}/{name}_{f:04d}.jpg"
        if box is None:
            back.save(out, quality=95)
            continue
        # Whole pixels, aimed at their middle: Blender cuts fractions off, and a part laid one pixel wrong shimmers in the film.
        px = [min(int(v * n), n) for v, n in zip(box, (size[0], size[0], size[1], size[1]))]
        s.render.use_border, s.render.use_crop_to_border = True, True
        s.render.border_min_x, s.render.border_max_x, s.render.border_min_y, s.render.border_max_y = (min((v + 0.5) / n, 1.0) for v, n in zip(px, (size[0], size[0], size[1], size[1])))
        s.render.filepath = f"{folder}/part_{os.getpid()}.jpg"
        bpy.ops.render.render(write_still=True)
        part = Image.open(s.render.filepath).convert("RGB")
        x, y = px[0], size[1] - px[3]
        edge = Image.new("L", part.size, 0)
        e = max(3, size[0] // 90)
        ImageDraw.Draw(edge).rectangle((0 if x <= 1 else e, 0 if y <= 1 else e, part.size[0] - (0 if x + part.size[0] >= size[0] - 1 else e), part.size[1] - (0 if y + part.size[1] >= size[1] - 1 else e)), fill=255)
        full = back.copy()
        full.paste(part, (x, y), edge.filter(ImageFilter.GaussianBlur(e / 2.5)))
        full.save(out, quality=95)
    return len(G)


def cut(out):
    """Full speed, then half: the same pictures, each shown twice as long."""
    lines = []
    count = {n: len(np.load(FOLDER + "/Film.npz")[n + "_G"]) for n in ("run", "strike")}
    for times in (1, 2):
        for n in ("run", "strike"):
            for f in range(count[n]):
                lines += [f"file '{FOLDER}/film/{n}_{f:04d}.jpg'"] * times
    with open(FOLDER + "/film/list.txt", "w") as h:
        h.write("\n".join(q + f"\nduration {1 / FPS:.6f}" for q in lines))
    full = sum(count.values()) / FPS
    text = lambda what, a, b: f"drawtext=text='{what}':x=40:y=h-64:fontsize=28:fontcolor=white@0.85:shadowcolor=black@0.7:shadowx=1:shadowy=1:enable='between(t,{a},{b})'"
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-r", str(FPS), "-f", "concat", "-safe", "0", "-i", FOLDER + "/film/list.txt", "-vf", text("full speed", 0, full) + "," + text("half speed", full, full * 3), "-r", str(FPS),
                    "-c:v", "libx264", "-crf", "18", "-preset", "slow", "-pix_fmt", "yuv420p", "-movflags", "+faststart", out], check=True)


if JOB == "plan":
    plan()
elif JOB == "sheet":
    from PIL import Image
    NAME, EVERY = sys.argv[6], int(sys.argv[7])
    A0, A1 = (int(sys.argv[8]), int(sys.argv[9])) if len(sys.argv) > 9 else (0, len(np.load(FOLDER + "/Film.npz")[NAME + "_G"]))
    WANT = list(range(A0, A1, EVERY))
    shoot(NAME, WANT, FOLDER + "/draft", (480, 270), 6)
    ALL = [Image.open(f"{FOLDER}/draft/{NAME}_{f:04d}.jpg") for f in WANT]
    SHEET = Image.new("RGB", (480 * 4, 270 * -(-len(ALL) // 4)))
    for I, Q in enumerate(ALL):
        SHEET.paste(Q, (I % 4 * 480, I // 4 * 270))
    SHEET.save(f"{FOLDER}/sheet_{NAME}.jpg", quality=88)
elif JOB == "render":
    NAME, PART, PARTS = sys.argv[6], int(sys.argv[7]), int(sys.argv[8])
    COUNT = len(np.load(FOLDER + "/Film.npz")[NAME + "_G"])
    shoot(NAME, [f for f in sorted(range(COUNT), key=lambda q: (q % 8, q)) if f % PARTS == PART and not os.path.exists(f"{FOLDER}/film/{NAME}_{f:04d}.jpg")], FOLDER + "/film", SIZE, 14)  # 28 looks the same, and takes twice as long
elif JOB == "cut":
    cut(sys.argv[6])
