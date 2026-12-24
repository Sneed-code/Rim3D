"""Films a dressed body's torn piece falling and its clothes settling (docs/design/cloth.md "Torn cloth"), beside the same piece with stiff
clothes. Everything is the game's own: torn by torn_piece.cpp, settled by `cloth --torn`; Blender only draws.

    blender -b -P tools/cloth/torn_film.py -- <torn_piece> <out folder> <stiff|soft|both> [first last step] [piece] [seed]"""
import json
import math
import os
import subprocess
import sys

import bpy
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "../mocap/pair")]
import people  # noqa: E402
from body import BONES  # noqa: E402
from cast import P  # noqa: E402

GROUND = os.environ.get("RIM3D_GROUND", "/tmp/ph")
FPS, FRAMES = 30, 130


def corners(part, share):
    """A part's corners split where its picture is, as torn_piece reads them."""
    f, uv = part["f"], part["uv"]
    rows = np.concatenate([np.stack([f[:, [0, 1, 2]], uv[:, [0, 1, 2]]], 2), np.stack([f[:, [0, 2, 3]], uv[:, [0, 2, 3]]], 2)[f[:, 3] != f[:, 0]]])
    keys, back = np.unique(rows.reshape(-1, 2), axis=0, return_inverse=True)
    v = part["v"]
    tri = rows[:, :, 0]
    n = np.cross(v[tri[:, 1]] - v[tri[:, 0]], v[tri[:, 2]] - v[tri[:, 0]])
    total = np.zeros_like(v)
    for k in range(3):
        for a in range(3):
            total[:, a] += np.bincount(tri[:, k], n[:, a], len(v))
    total /= np.maximum(np.linalg.norm(total, axis=1, keepdims=True), 1e-9)
    at = keys[:, 0]
    out = np.concatenate([v[at] * 100, total[at], share[at][:, None], part["tc"][keys[:, 1]]], 1).astype("f4")
    return np.concatenate([[len(out), len(rows)], out.ravel(), back.ravel().astype("f4")]).astype("f4")


def pieces(tool, body, seed, work):
    trunk = np.array([n.startswith(("spine", "pelvis", "clavicle", "breast")) or n in ("belly",) for n in BONES], "f4")
    skin = next(p for p in body["parts"] if p["name"] == "skin")
    worn = body["parts"][people.garments(body)[0]]
    head = body["head"]
    first = [head[BONES.index("pelvis")][2] * 100, head[BONES.index("neck_01")][2] * 100, body.get("h", 1.0)]
    np.concatenate([np.array(first, "f4")] + [corners(p, p["W"] @ trunk) for p in (skin, worn)]).astype("f4").tofile(work + ".in")
    subprocess.check_call([tool, work + ".in", work + ".pieces", str(seed)])
    f, at, out = np.fromfile(work + ".pieces", "f4"), 0, []
    for _ in range(5):
        one = []
        for _ in range(5):
            many, tris = int(f[at]), int(f[at + 1])
            at += 2
            points = f[at:at + many * 10].reshape(many, 10).copy()
            at += many * 10
            one.append((points, f[at:at + tris * 3].astype(int).reshape(tris, 3)))
            at += tris * 3
        many = int(f[at])
        out.append((one, f[at + 1:at + 1 + many * 3].reshape(many, 3) / 100))
        at += 1 + many * 3
    return out, worn, skin


def turn(axis, a):
    x, y, z = np.array(axis) / np.linalg.norm(axis)
    c, s, t = math.cos(a), math.sin(a), 1 - math.cos(a)
    return np.array([[t * x * x + c, t * x * y - s * z, t * x * z + s * y], [t * x * y + s * z, t * y * y + c, t * y * z - s * x], [t * x * z - s * y, t * y * z + s * x, t * z * z + c]])


def fall(low):
    """The piece's way: thrown up a little, over once, down on its back, a slap and a rock. `low(turn)`: how far it reaches below its middle."""
    lies = turn((0, 0, 1), 0.5) @ turn((1, 0, 0), -math.pi / 2)  # its front up
    hit, ways = 0.62, []
    for f in range(FRAMES):
        t = f / FPS
        if t < hit:
            a = 1 - t / hit
            r = lies @ turn((1, 0.25, 0.1), 4.4 * a)
            z = low(lies) + 9.81 / 2 * (hit * hit - t * t) - 1.35 * (hit - t) + 0.0
        else:
            s = t - hit
            rock = 0.16 * math.exp(-4.5 * s) * math.sin(13 * s)
            r = lies @ turn((0, 1, 0), rock)
            z = low(r) + max(0.0, 0.55 * s - 4.9 * s * s)
        ways.append((r, np.array([0.3 * min(t, hit + 0.15) - 0.23, 0.0, max(z, low(r) - 0.004)])))
    return ways


def mesh(name, points, tris, uv=None, colour=None):
    me = bpy.data.meshes.new(name)
    me.from_pydata(points, [], tris.tolist())
    me.polygons.foreach_set("use_smooth", [True] * len(tris))
    corner = tris.ravel()
    if uv is not None:
        me.uv_layers.new().data.foreach_set("uv", uv[corner].astype("f4").ravel())
    if colour is not None:
        layer = me.color_attributes.new("c", "FLOAT_COLOR", "POINT")
        layer.data.foreach_set("color", colour.astype("f4").ravel())
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def nodes(name):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    return m, m.node_tree, next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")


def add(tree, kind, **kw):
    n = tree.nodes.new(kind)
    for k, v in kw.items():
        setattr(n, k, v)
    return n


def pictured(name, part, blood=0.0):
    m, t, b = nodes(name)
    d, n = part["dir"], part["name"]
    file = part.get("tex") or next(d + q for q in (n + "_diffuse.png", n + ".png") if os.path.exists(d + q))
    image = add(t, "ShaderNodeTexImage", image=bpy.data.images.load(file, check_existing=True))
    colour = image.outputs[0]
    if blood:
        noise = add(t, "ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = 16
        noise.inputs["Detail"].default_value = 9
        ramp = add(t, "ShaderNodeValToRGB")
        ramp.color_ramp.elements[0].position, ramp.color_ramp.elements[1].position = 0.56, 0.60
        t.links.new(noise.outputs[0], ramp.inputs[0])
        mix = add(t, "ShaderNodeMix", data_type="RGBA")
        mix.inputs[7].default_value = (0.16, 0.006, 0.004, 1)
        t.links.new(ramp.outputs[0], mix.inputs[0])
        t.links.new(colour, mix.inputs[6])
        colour = mix.outputs[2]
    t.links.new(colour, b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.5 if blood else 0.88
    return m


def coloured(name, rough, coat=0.0, bump=0.0):
    m, t, b = nodes(name)
    a = add(t, "ShaderNodeVertexColor", layer_name="c")
    t.links.new(a.outputs[0], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = rough
    b.inputs["Coat Weight"].default_value = coat
    b.inputs["Coat Roughness"].default_value = 0.08
    if bump:
        noise = add(t, "ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = 90
        noise.inputs["Detail"].default_value = 8
        lift = add(t, "ShaderNodeBump")
        lift.inputs["Strength"].default_value = bump
        lift.inputs["Distance"].default_value = 0.004
        t.links.new(noise.outputs[0], lift.inputs["Height"])
        t.links.new(lift.outputs[0], b.inputs["Normal"])
    return m


def soaked():
    """The strip of blood in the cloth: how far in from its border (cm) sits in the colour's alpha."""
    m, t, b = nodes("soak")
    a = add(t, "ShaderNodeVertexColor", layer_name="c")
    noise = add(t, "ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 45
    noise.inputs["Detail"].default_value = 8
    where = add(t, "ShaderNodeTexCoord")
    t.links.new(where.outputs["UV"], noise.inputs[0])
    noise.inputs["Scale"].default_value = 0.7
    total = add(t, "ShaderNodeMath", operation="MULTIPLY_ADD")
    total.inputs[1].default_value = 3.0
    t.links.new(noise.outputs[0], total.inputs[0])
    t.links.new(a.outputs[1], total.inputs[2])
    ramp = add(t, "ShaderNodeMapRange")
    ramp.inputs[1].default_value, ramp.inputs[2].default_value = 1.35, 1.9
    t.links.new(total.outputs[0], ramp.inputs[0])
    t.links.new(ramp.outputs[0], b.inputs["Alpha"])
    b.inputs["Base Color"].default_value = (0.055, 0.0045, 0.006, 1)
    b.inputs["Roughness"].default_value = 0.45
    return m


def stage(width, height, samples):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.samples, sc.cycles.use_denoising, sc.cycles.max_bounces = samples, True, 2
    sc.render.use_persistent_data = True
    sc.cycles.denoising_prefilter, sc.cycles.denoising_quality = "FAST", "BALANCED"
    sc.cycles.use_adaptive_sampling, sc.cycles.debug_use_spatial_splits = False, False
    sc.cycles.debug_bvh_type = "DYNAMIC_BVH"
    sc.render.resolution_x, sc.render.resolution_y = width, height
    sc.render.image_settings.file_format, sc.render.image_settings.quality = "JPEG", 93
    sc.view_settings.view_transform, sc.view_settings.look = "AgX", "AgX - Medium High Contrast"
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    sc.world = world
    back = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
    sky = world.node_tree.nodes.new("ShaderNodeTexEnvironment")
    sky.image = bpy.data.images.load(GROUND + "/forest_slope_4k.hdr")
    world.node_tree.links.new(sky.outputs[0], back.inputs[0])
    back.inputs[1].default_value = 0.75
    sun = bpy.data.lights.new("sun", "SUN")
    sun.energy, sun.angle, sun.color = 3.0, 0.03, (1.0, 0.92, 0.8)
    ob = bpy.data.objects.new("sun", sun)
    ob.rotation_euler = (0.75, 0.25, 0.6)
    sc.collection.objects.link(ob)
    bpy.ops.mesh.primitive_plane_add(size=30)
    m, t, b = nodes("ground")
    where = add(t, "ShaderNodeTexCoord")
    size = add(t, "ShaderNodeMapping")
    size.inputs["Scale"].default_value = (0.5, 0.5, 0.5)
    t.links.new(where.outputs["Object"], size.inputs[0])
    for file, slot in (("diff", "Base Color"), ("rough", "Roughness"), ("nor_gl", "Normal")):
        n = add(t, "ShaderNodeTexImage", image=bpy.data.images.load(f"{GROUND}/brown_mud_leaves_01_{file}_2k.jpg"))
        t.links.new(size.outputs[0], n.inputs[0])
        if file != "diff":
            n.image.colorspace_settings.name = "Non-Color"
        out = n.outputs[0]
        if slot == "Normal":
            turned = add(t, "ShaderNodeNormalMap")
            t.links.new(out, turned.inputs[1])
            out = turned.outputs[0]
        t.links.new(out, b.inputs[slot])
    bpy.context.object.data.materials.append(m)
    return sc


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    tool, folder, which = args[:3]
    first, last, step = (int(x) for x in args[3:6]) if len(args) > 5 else (0, FRAMES - 1, 1)
    band = int(args[6]) if len(args) > 6 else 4
    seed = int(args[7]) if len(args) > 7 else 5
    os.makedirs(folder, exist_ok=True)
    work = f"{folder}/{which}_{first}_{band}_{seed}"
    man = P(1.0, 1.0, 0.5, 0.6, ["male_casualsuit04"], "shoes02", "short02", "young_lightskinned_male_diffuse.png")
    # (The dressed one has no skin where clothes hide it: that comes from the same man undressed.)
    whole = P(1.0, 1.0, 0.5, 0.6, [], None, "short02", "young_lightskinned_male_diffuse.png")
    man["parts"] = [next(p for p in whole["parts"] if p["name"] == "skin")] + [p for p in man["parts"] if p["name"] != "skin"]
    made, worn, skin = pieces(tool, man, seed, work)
    parts, edge = made[band]
    middle = parts[0][0][:, :3].mean(0) / 100
    at = [p[:, :3] / 100 - middle for p, _ in parts]
    hull = np.concatenate([at[0], at[2]])
    ways = fall(lambda r: -float(np.quantile((hull @ r.T)[:, 2], 0.02)))
    drawn = [1, 3, 4]
    follow = np.concatenate([at[k] for k in drawn])
    if which != "stiff":
        for name, v in (("cloth", at[1]), ("body", at[0]), ("edge", edge - middle), ("follow", follow),
                        ("way", np.array([np.concatenate([r.T.ravel(), o]) for r, o in ways]))):
            v.astype("f4").tofile(f"{work}.{name}")
        json.dump(dict(frames=FRAMES, fps=FPS, pieces=[dict({n: f"{work}.{n}" for n in ("cloth", "body", "edge", "follow", "way")}, up=[0, 0, 1], front=[0, -1, 0], fabric="shirting", seed=seed)]),
                  open(work + ".json", "w"))
        subprocess.check_call([people.TOOL, "--torn", work + ".json", work + ".moved"])
        if first > last:
            return
        moved = np.fromfile(work + ".moved", "f4").reshape(FRAMES, -1, 3)
    kinds = ["stiff", "soft"] if which == "both" else [which]
    sc = stage(960 if len(kinds) == 1 else 1280, 720, int(os.environ.get("SAMPLES", 24)))
    ends = np.cumsum([0] + [len(at[k]) for k in drawn])
    sets = []
    for n, kind in enumerate(kinds):
        off = np.array([(n - 0.5) * 0.78 if len(kinds) > 1 else 0.0, 0, 0])
        looks = [pictured("skin", skin, 1.0), pictured("cloth", worn), coloured("flesh", 0.35, 0.8, 0.7), soaked(), coloured("threads", 0.85)]
        obs = []
        for k, (p, tris) in enumerate(parts):
            colour = np.concatenate([p[:, 3:6], p[:, 9:10] if k == 3 else np.ones((len(p), 1))], 1)
            if k == 4:  # threads: bloody from the edge outward in patches
                colour[:, :3] = colour[:, :3] * 0.4 + np.array([0.06, 0.006, 0.006]) * 0.6
            ob = mesh(f"{kind}{k}", at[k], tris, p[:, 6:8], colour)
            ob.data.materials.append(looks[k])
            obs.append(ob)
        sets.append((kind, off, obs))
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    cam.data.lens = 74 if len(kinds) == 1 else 56
    cam.location = (0.35, -1.55, 0.95) if len(kinds) == 1 else (0.0, -2.1, 1.05)
    cam.rotation_euler = (Vector((0.0, 0.0, 0.17)) - cam.location).to_track_quat("-Z", "Y").to_euler()
    for f in range(first, last + 1, step):
        r, o = ways[f]
        for kind, off, obs in sets:
            for k, ob in enumerate(obs):
                v = at[k]
                if kind == "soft" and k in drawn:
                    a = drawn.index(k)
                    v = moved[f, ends[a]:ends[a + 1]]
                ob.data.vertices.foreach_set("co", (v @ r.T + o + off).astype("f4").ravel())
                ob.data.update()
        sc.render.filepath = f"{folder}/{which}_{f:04d}.jpg"
        bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main()
