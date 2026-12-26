"""Pictures of the three where one would meet them, with a person for size: the Porch Light in the jungle at night, the Cradle in the
Party Line's town, the Undertow where the sea comes in.

  python3 tools/monsters/show.py <PorchLight|Cradle|Undertow> <shape.npz> <out.jpg> "eye" "look" lens WxH samples [--unlit]
Folders (environment): SCANS (t/, h/), KIT and SHEETS (tools/party_line/town_set.py), PLANTS (meshes/, textures/ of the jungle library)."""
import json
import math
import os
import random
import struct
import sys

import bpy
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
for d in ("../plants", "../party_line", "."):
    sys.path.insert(0, os.path.join(HERE, d))
import look  # noqa: E402
import render as plants  # noqa: E402
import town_set  # noqa: E402
from flesh import N  # noqa: E402
from town_set import link  # noqa: E402

SCANS, KIT, SHEETS, PLANTS = (os.environ.get(k, "/root/work/" + v) for k, v in (("SCANS", "scans"), ("KIT", "town"), ("SHEETS", "sheets"), ("PLANTS", "plants")))


def mesh(name, p, f, mat, marks=None):
    me = bpy.data.meshes.new(name)
    f = np.asarray(f)
    me.from_pydata(np.asarray(p).tolist(), [], [[i for i in q if i >= 0] for q in f.tolist()])
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    for k, v in (marks or {}).items():
        me.attributes.new(k, "FLOAT", "POINT").data.foreach_set("value", v.astype(np.float32))
    me.materials.append(mat)
    return link(name, me)


def creature(who, path, lit=1.0):
    g = np.load(path)
    root = link(who, None)
    skin = look.porch(lit) if who == "PorchLight" else look.SKIN[who]()
    mesh("skin", g["P"], g["F"], skin, {k: g[k] for k in g.files if k.startswith("M_")}).parent = root
    for k in g["kinds"]:
        mesh(str(k), g[f"H_{k}_P"], g[f"H_{k}_F"], look.hard(str(k))).parent = root
    return root


def ground(scan, tile, tint=(1, 1, 1), height=None, size=40, n=300, wet=None):
    """A scanned floor. `wet(node helper)`: how wet it is, 0 to 1."""
    u = np.linspace(-size, size, n)
    x, y = np.meshgrid(u, u)
    z = height(x, y) if height else x * 0
    q = np.arange(n * n).reshape(n, n)
    m = N("ground")
    s = m.new("ShaderNodeVectorMath", Vector=m.at)
    s.operation = "SCALE"
    s.inputs["Scale"].default_value = 1 / tile

    def tex(part, data):
        i = m.new("ShaderNodeTexImage", Vector=s.outputs[0])
        i.image = bpy.data.images.load(f"{SCANS}/t/{scan}_{part}.jpg")
        if data:
            i.image.colorspace_settings.name = "Non-Color"
        return i.outputs[0]
    w = wet(m) if wet else 0.0
    rough = m.new("ShaderNodeSeparateColor", Color=tex("arm", True)).outputs[1]
    base = m.mix(1.0, tex("Diffuse", False), tint, "MULTIPLY")
    m.set(Base_Color=m.mix(w, base, m.mix(1.0, base, (0.42, 0.40, 0.38), "MULTIPLY")), Roughness=m.math("MULTIPLY", rough, m.math("SUBTRACT", 1.0, m.math("MULTIPLY", w, 0.80))), Normal=m.new("ShaderNodeNormalMap", Color=tex("nor_gl", True), Strength=1.3).outputs[0])
    return mesh("ground", np.stack([x, y, z], -1).reshape(-1, 3), np.stack([q[:-1, :-1], q[:-1, 1:], q[1:, 1:], q[1:, :-1]], -1).reshape(-1, 4), m.m)


def sky(hdr, power, turn=0.0, tint=(1, 1, 1)):
    town_set.SCANS = None
    town_set.sky(turn)
    t = bpy.context.scene.world.node_tree
    bg = next(n for n in t.nodes if n.type == "BACKGROUND")
    e, m, c, k = (t.nodes.new("ShaderNode" + a) for a in ("TexEnvironment", "Mapping", "TexCoord", "Mix"))
    e.image = bpy.data.images.load(f"{SCANS}/h/{hdr}.hdr")
    m.inputs["Rotation"].default_value = (0, 0, math.radians(turn))
    k.data_type, k.blend_type = "RGBA", "MULTIPLY"
    k.inputs[0].default_value, k.inputs[7].default_value = 1, (*tint, 1)
    for a, b in ((c.outputs["Generated"], m.inputs[0]), (m.outputs[0], e.inputs[0]), (e.outputs[0], k.inputs[6]), (k.outputs[2], bg.inputs[0])):
        t.links.new(a, b)
    bg.inputs[1].default_value = power


def light(kind, at, to, power, color, size):
    d = bpy.data.lights.new(kind, kind)
    d.energy, d.color = power, color
    if kind == "SUN":
        d.angle = size
    else:
        d.shadow_soft_size = size
    o = link(kind, d)
    o.location = at
    o.rotation_euler = (Vector(to) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
    return o


PLANT = {}


def plant(name, x, y, z=0.0, yaw=0.0, scale=1.0, lod=0):
    """One of the game's own plants."""
    if (name, lod) not in PLANT:
        import kit
        d = open(f"{PLANTS}/meshes/SM_{name}_LOD{lod}.glb", "rb").read()
        n = struct.unpack("<I", d[12:16])[0]
        js, b = json.loads(d[20:20 + n]), d[28 + n:]

        def read(i):
            q = js["accessors"][i]
            c = {"VEC3": 3, "VEC2": 2, "SCALAR": 1}[q["type"]]
            return np.frombuffer(b, np.uint32 if q["componentType"] == 5125 else np.float32, q["count"] * c, js["bufferViews"][q["bufferView"]]["byteOffset"]).reshape(-1, c)
        parts, mats, o = [], [], 0
        for p in js["meshes"][0]["primitives"]:
            v, w, t = (read(p["attributes"][k]) for k in ("POSITION", "NORMAL", "TEXCOORD_0"))
            f = read(p["indices"]).reshape(-1, 3).astype(int) + o
            parts.append((np.stack([v[:, 0], -v[:, 2], v[:, 1]], -1), np.stack([w[:, 0], -w[:, 2], w[:, 1]], -1), np.stack([t[:, 0], 1 - t[:, 1]], -1), f, np.full(len(f), len(mats))))
            kind, rest = js["materials"][p["material"]]["name"].split("_", 1)
            for tint in kit.TINTS:
                if rest.endswith("_" + tint):
                    rest = rest[:-len(tint) - 1] + ":" + tint
                    break
            if not os.path.exists(f"{PLANTS}/textures/{rest.split(':')[0]}_diff.png"):
                spare = "s_narrow" if kind == "leaf" else next(q[:-9] for q in sorted(os.listdir(f"{PLANTS}/textures")) if q == "bark_brown_02_diff.png")
                print("no picture for", rest, "- took", spare)
                rest = spare
            mats.append(kind + ":" + rest)
            o += len(v)

        class Got:
            def arrays(self):
                return tuple(np.concatenate([p[i] for p in parts]) for i in range(5))
        got = Got()
        got.mats = mats
        PLANT[name, lod] = plants.mesh(got, f"{PLANTS}/textures", name)
    return plants.place(PLANT[name, lod], x, y, z, yaw, scale, name)


def jungle(at_eye, clear=(), wide=0.0):
    """`wide`: so far before the eye there is nothing but the floor. `clear`: more places nothing grows, x, y and how far round."""
    r = random.Random(5)

    def z(x, y):
        return 0.10 * np.sin(x * 0.7 + 1) * np.cos(y * 0.5) + 0.05 * np.sin(x * 1.9 + y * 1.3)
    ground("brown_mud_leaves_01", 2.2, (0.75, 0.74, 0.70), lambda x, y: z(x, y) * np.clip(np.hypot(x - 0.5, y + 0.5) / 3 - 0.4, 0, 1), wet=lambda m: m.ramp(m.noise(0.9, 5, 0.6), (0.46, 0.0), (0.60, 0.9)))
    kept = [(0, 0, 1.3), (1.5, -1.6, 0.8), *clear]
    e = Vector(at_eye)

    def free(x, y, room):
        a = Vector((e.x, e.y))                                                       # nothing between the eye and the two
        d = -a.normalized()
        p = Vector((x, y)) - a
        along = p.dot(d)
        return all(math.dist((x, y), q[:2]) > q[2] + room for q in kept) and not (-1 < along < a.length + 0.6 and abs(p.x * d.y - p.y * d.x) < 0.75 + along * 0.17 + room * 0.4 or wide and -1 < along < wide and abs(p.x * d.y - p.y * d.x) < 1.2 + along * 0.75)
    trees = ["Kapok_grown_0", "CanopyHardwood_old_1", "StranglerFig_grown_1", "RainTree_grown_1", "CanopyHardwood_grown_1", "Cecropia_grown_0"]
    low = ["ThicketShrub_grown_0", "ShrubRoundleaf_grown_1", "UnderstoreySapling_grown_1", "UnderstoreySapling_young_0", "ThicketShrub_old_0"]
    have = {f[3:-9] for f in os.listdir(f"{PLANTS}/meshes")}
    trees, low = [t for t in trees if t in have], [t for t in low if t in have]
    floor = [t for t in ("SeedlingCarpet_old_1", "SeedlingCarpet_grown_0", "MeadowHerbs_grown_1", "SeedlingCarpet_young_1") if t in have]
    for names, count, far, room, lo, hi in ((trees, 22, 24, 1.2, 0.75, 1.15), (low, 70, 14, 0.7, 0.7, 1.2), (floor, 420, 9, 0.0, 0.6, 1.3)):
        for _ in range(count):
            a, d = r.uniform(0, 6.283), far * math.sqrt(r.uniform(0.02, 1))
            x, y = math.cos(a) * d, math.sin(a) * d
            if names is floor:
                if math.dist((x, y), e[:2]) < 1.1 or min(math.dist((x, y), k[:2]) for k in kept) < 0.45:
                    continue
            elif not free(x, y, room) or math.dist((x, y), e[:2]) < 2.2:
                continue
            away = math.dist((x, y), e[:2])
            plant(r.choice(names), x, y, -0.03, r.uniform(0, 6.283), r.uniform(lo, hi), 0 if away < 5 else 1 if away < 11 else 2)
            if room:
                kept.append((x, y, room * 0.6))


def beach():
    def shore(x, y):
        return y - 0.6 - 0.5 * np.sin(x * 0.35 + 0.6) - 0.16 * np.sin(x * 1.1)
    ground("coast_sand_01", 2.6, (0.86, 0.82, 0.76), lambda x, y: np.where(np.hypot(x, y) < 2.6, 0, 0) - 0.045 * np.clip(shore(x, y), -0.2, 40) * np.clip(shore(x, y) + 0.2, 0, 1) + 0.012 * np.sin(y * 2.2 + 0.6 * np.sin(x)) * np.clip(np.hypot(x, y) / 2.8 - 1, 0, 1), 60, 500,
           wet=lambda m: m.ramp(m.math("ADD", m.math("MULTIPLY", m.new("ShaderNodeSeparateXYZ", Vector=m.at).outputs[1], 0.16), m.math("MULTIPLY", m.noise(0.7, 5, 0.6), 0.6)), (0.05, 0.0), (0.30, 1.0)))
    n = 700
    x, y = np.meshgrid(np.linspace(-45, 45, n), np.linspace(-2, 70, n))
    w = shore(x, y)
    swell = 0.10 * np.sin(y * 0.9 + 0.5 * np.sin(x * 0.2)) * np.clip(w / 8, 0, 1) + 0.10 * np.exp(-((w - 3.4 - 0.4 * np.sin(x * 0.5)) / 0.45) ** 2)
    z = -0.028 + swell - 0.05 * np.clip(-w, 0, 1)
    q = np.arange(n * n).reshape(n, n)
    m = N("water")
    foam_at = np.exp(-((w - 0.62) / 0.16) ** 2) * 0.9 + np.exp(-((w - 3.15 - 0.4 * np.sin(x * 0.5)) / 0.42) ** 2) + 0.35 * np.exp(-((w - 1.7) / 0.7) ** 2)
    foam = m.math("GREATER_THAN", m.math("MULTIPLY", m.attr("foam"), m.math("ADD", 0.35, m.noise(3.0, 4, 0.7))), m.math("ADD", 0.12, m.math("MULTIPLY", m.cells(13), 1.7)))
    bump = m.bump(m.noise(3.2, 6, 0.62), 0.05, 0.5, m.bump(m.noise(26, 4, 0.6), 0.004, 0.5))
    m.set(Base_Color=m.mix(foam, (0.75, 0.82, 0.80), (0.86, 0.87, 0.84)), Roughness=m.math("ADD", 0.04, m.math("MULTIPLY", foam, 0.6)), Normal=bump, IOR=1.33, Transmission_Weight=m.math("SUBTRACT", 1.0, foam))
    mesh("water", np.stack([x, y, z], -1).reshape(-1, 3), np.stack([q[:-1, :-1], q[:-1, 1:], q[1:, 1:], q[1:, :-1]], -1).reshape(-1, 4), m.m, {"foam": foam_at.ravel()})
    deep = bpy.data.materials.new("deep")
    deep.use_nodes = True
    b = next(k for k in deep.node_tree.nodes if k.type == "BSDF_PRINCIPLED")
    b.inputs["Base Color"].default_value = (0.02, 0.05, 0.05, 1)
    mesh("deep", np.array([(-60, 9, -0.6), (60, 9, -0.6), (60, 75, -0.6), (-60, 75, -0.6)], float), np.array([(0, 1, 2, 3)]), deep)


def main():
    who, shape, out, eye, to = sys.argv[1:6]
    eye, to = eval(eye), eval(to)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    lit = "--unlit" not in sys.argv
    exposure = 0.0
    if who == "PorchLight":
        jungle(eye)
        root = creature(who, shape, 1.0 if lit else 0.0)
        if lit:
            for k in range(6):                                                        # round the lantern: the panes let it through in the game
                a = k * math.pi / 3
                light("POINT", tuple(np.load(shape)["head_at"] + np.array((0.26 * math.cos(a), 0.26 * math.sin(a), -0.30))), (0, 0, 0), 17, (1.0, 0.50, 0.17), 0.10)
        town_set.man((1.5, -1.6, 0), 150, gear=False)
        sky("satara_night_no_lamps", 0.9, 130, (0.50, 0.70, 1.0))
        light("SUN", (6, 5, 9), (0, 0, 1), 0.35, (0.55, 0.70, 1.0), 0.02)
        exposure = 1.1
    elif who == "Cradle":
        town_set.use(KIT, SHEETS, SCANS)
        town_set.street()
        root = creature(who, shape)
        town_set.man((1.55, -0.35, 0), -30)
        town_set.sky(200)
    else:
        beach()
        root = creature(who, shape)
        town_set.man((2.35, -1.75, 0), 160, gear=False)
        sky("kloppenheim_02_puresky", 0.40, 100, (0.70, 0.84, 1.0))
        light("SUN", (-5, -3, 6), (0, 0, 0), 1.1, (0.78, 0.86, 1.0), 0.02)            # the moon
        light("SUN", (4, 7, 5), (0, 0, 0), 0.45, (0.78, 0.86, 1.0), 0.6)
        exposure = 0.7
    root.rotation_euler = (0, 0, 0)
    cam = bpy.data.cameras.new("c")
    c = link("c", cam)
    cam.lens = float(sys.argv[6])
    eye, to = Vector(eye), Vector(to)
    c.location, c.rotation_euler, s.camera = eye, (to - eye).to_track_quat("-Z", "Y").to_euler(), c
    r = s.render
    r.engine, s.cycles.samples, s.cycles.use_denoising, s.cycles.transparent_max_bounces = "CYCLES", int(sys.argv[8]), True, 20
    s.cycles.use_adaptive_sampling, s.cycles.adaptive_threshold, s.cycles.max_bounces = True, 0.04, 6
    s.cycles.caustics_reflective = s.cycles.caustics_refractive = False
    r.use_simplify, s.cycles.texture_limit_render = True, "2048"
    r.resolution_x, r.resolution_y = map(int, sys.argv[7].split("x"))
    s.view_settings.view_transform, s.view_settings.look, s.view_settings.exposure = "AgX", "AgX - Medium High Contrast", exposure
    r.image_settings.file_format, r.image_settings.quality, r.filepath = "JPEG", 93, out
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main()
