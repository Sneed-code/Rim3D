"""Textured pictures of the floating rocks (docs/design/sky-rocks.md) in Blender's Cycles, from what the sim lays down.

  blender -b --factory-startup --python tools/sky_rocks/scene.py -- DUMP OUT --assets DIR --lib DIR VIEW [VIEW ...]
          [--size WxH] [--samples N] [--rocks ID,ID] [--sun ELEVATION,AZIMUTH] [--exposure E] [--no-land] [--person X,Y,Z]

DUMP holds rocks.json and r<id>.bin. DIR: kit.blend (the cliff scans, one mesh each and a _far copy), tex/<scan>/
{BaseColor,Normal,Roughness}.jpg, ph/*.hdr. The --lib folder holds the plant library's meshes/ and textures/. A VIEW is
name:x,y,z,lookx,looky,lookz,lens in map metres. Writes OUT/<name>.exr with colour and depth; haze.py lays the air and
the mist in and writes the picture. A preview only: the game builds its own from the same rules.
"""
import glob
import importlib.util
import json
import math
import os
import struct
import random
import sys
import tempfile

import bpy
import mathutils
import numpy as np
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
ARGV = sys.argv[sys.argv.index("--") + 1:]


def arg(name, default=None):
    return ARGV[ARGV.index(name) + 1] if name in ARGV else default


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


LAND, SUN = [], []
DUMP, OUT, ASSETS, LIB = ARGV[0], ARGV[1], arg("--assets"), arg("--lib")
sys.path.insert(0, os.path.join(ROOT, "tools", "plants"))
import render as plants  # noqa: E402

src = open(os.path.join(ROOT, "tools", "terrain_preview", "cliffs_textured.py")).read().rsplit("\nmain()", 1)[0]
C = {"__file__": os.path.join(ROOT, "tools", "terrain_preview", "cliffs_textured.py"), "__name__": "cliffs"}
exec(compile(src, "cliffs_textured.py", "exec"), C)  # its materials
Nodes = C["Nodes"]
DRESS = json.load(open(os.path.join(ROOT, "data/defs/Rules/SkyRocks.json")))[0]["dress"]
C["ROCKS"]["sky"] = (tuple(DRESS["look"]["color"]), DRESS["look"]["pull"])
NO_TIDE = -10000.0
FLIP = Matrix.Diagonal((1, -1, 1, 1))  # the game's world is the mirror of Blender's


def scene():
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    c = s.cycles
    c.device, c.samples, c.use_adaptive_sampling, c.adaptive_threshold = "CPU", int(arg("--samples", 32)), True, 0.05
    if arg("--textures"):  # an all-round picture sees everything at once: smaller scans keep it inside 15 GB
        s.render.use_simplify, c.texture_limit_render = True, arg("--textures")
    c.use_denoising, c.denoiser = True, "OPENIMAGEDENOISE"
    c.max_bounces, c.diffuse_bounces, c.glossy_bounces, c.transmission_bounces, c.transparent_max_bounces = 4, 2, 1, 2, 64
    c.caustics_reflective = c.caustics_refractive = False
    w, h = (int(v) for v in arg("--size", "1280x800").split("x"))
    s.render.resolution_x, s.render.resolution_y = w, h
    s.render.use_persistent_data = True
    s.render.image_settings.file_format = "OPEN_EXR_MULTILAYER" if False else "OPEN_EXR"
    s.view_layers[0].use_pass_z = True
    el, az = (math.radians(float(v)) for v in arg("--sun", "38,215").split(","))
    toward = Vector((math.cos(el) * math.sin(az), math.cos(el) * math.cos(az), math.sin(el)))  # Blender's world
    SUN[:] = [toward.x, -toward.y, toward.z]  # in the map's axes, for haze.py
    light = bpy.data.lights.new("Sun", "SUN")
    light.energy, light.angle, light.color = 4.2, 0.01, (1.0, 0.93, 0.82)
    o = bpy.data.objects.new("Sun", light)
    o.rotation_euler = toward.to_track_quat("Z", "Y").to_euler()
    s.collection.objects.link(o)
    world = s.world or bpy.data.worlds.new("W")
    s.world = world
    t = world.node_tree
    t.nodes.clear()
    N = t.nodes.new
    out, bg, env, mp, tc, clampm = (N(k) for k in ("ShaderNodeOutputWorld", "ShaderNodeBackground", "ShaderNodeTexEnvironment", "ShaderNodeMapping", "ShaderNodeTexCoord", "ShaderNodeMix"))
    env.image = bpy.data.images.load(glob.glob(os.path.join(ASSETS, "ph", "*.hdr"))[0])
    clampm.data_type, clampm.blend_type = "RGBA", "DARKEN"  # the lamp is the sun
    clampm.inputs[0].default_value = 1
    clampm.inputs[7].default_value = (1.6, 1.6, 1.6, 1)
    t.links.new(tc.outputs["Generated"], mp.inputs[0])
    mp.inputs["Rotation"].default_value = (0, 0, float(arg("--turn", 0.6)))
    t.links.new(mp.outputs[0], env.inputs[0])
    t.links.new(env.outputs[0], clampm.inputs[6])
    t.links.new(clampm.outputs[2], bg.inputs[0])
    bg.inputs[1].default_value = 1.0
    t.links.new(bg.outputs[0], out.inputs[0])
    return s


def rock_mesh(r):
    raw = open(f"{DUMP}/r{r['id']}.bin", "rb").read()
    nv, ni = r["nv"], r["ni"]
    v = np.frombuffer(raw, np.float32, nv * 3).copy()
    nor = np.frombuffer(raw, np.float32, nv * 3, nv * 12).copy()
    i = np.frombuffer(raw, np.uint32, ni, nv * 24).astype(np.int32).reshape(-1, 3)[:, [0, 2, 1]].ravel()
    v[1::3] *= -1
    nor[1::3] *= -1
    me = bpy.data.meshes.new("rock")
    me.vertices.add(nv)
    me.vertices.foreach_set("co", v)
    me.loops.add(ni)
    me.loops.foreach_set("vertex_index", i)
    me.polygons.add(ni // 3)
    me.polygons.foreach_set("loop_start", np.arange(0, ni, 3, dtype=np.int32))
    me.update(calc_edges=True)
    me.normals_split_custom_set_from_vertices(nor.reshape(-1, 3))
    return me


def rock_material(far=False):
    """The rock itself: a tiling cliff scan on all sides, soil, litter and moss where it lies flat."""
    n = Nodes("sky_rock")
    pos = n.new("ShaderNodeNewGeometry").outputs["Position"]

    def layer(tid, metres):
        vec = n.scaled(metres)
        far = n.new("ShaderNodeMapping")
        far.inputs["Scale"].default_value = (1 / (metres * 3.7),) * 3
        far.inputs["Rotation"].default_value = (0, 0, 0.9)
        n.link(pos, far.inputs["Vector"])
        c, r, m = (n.tex(f"{ASSETS}/tex/{tid}/{x}.jpg", x == "BaseColor", vec, True) for x in ("BaseColor", "Roughness", "Normal"))
        c = n.mix(n.ramp(n.noise(0.17, 3), 0.42, 0.6, 0.0, 0.65), c, n.tex(f"{ASSETS}/tex/{tid}/BaseColor.jpg", True, far.outputs["Vector"], True))
        return c, r, m

    rock = layer("xccibbi", 4.6)
    col, rough = C["rock_finish"](n, rock[0], rock[1], NO_TIDE, "sky", C["average"]("xccibbi"))
    if far:  # a giant's great streaks: water stains down the faces, pale new breaks, green where it stays damp
        def streak(wide, high, shift):
            vec = n.new("ShaderNodeMapping")
            vec.inputs["Scale"].default_value = (1 / wide, 1 / wide, 1 / high)
            vec.inputs["Location"].default_value = (shift, 0, 0)
            n.link(pos, vec.inputs["Vector"])
            return n.noise(1.0, 7, vec.outputs["Vector"])
        col = n.mix(n.ramp(streak(16.0, 120.0, 0.0), 0.5, 0.68, 0.0, 0.62), col, (0.045, 0.043, 0.038))
        col = n.mix(n.ramp(streak(26.0, 60.0, 9.0), 0.58, 0.72, 0.0, 0.5), col, (0.42, 0.36, 0.28))
        col = n.mix(n.ramp(streak(22.0, 85.0, 4.0), 0.5, 0.62, 0.0, 0.75), col, (0.045, 0.075, 0.018))
    jungle, leaf = layer("wdjkeed", 2.2), layer("vktfeilaw", 2.0)
    pick = n.ramp(n.noise(0.35, 5), 0.42, 0.58)
    soil = [n.mix(pick, jungle[k], leaf[k]) for k in range(3)]
    soil[0] = n.mix(n.math("MULTIPLY", n.ramp(n.noise(0.8, 6), 0.4, 0.62), 0.75), soil[0], n.mix(n.noise(4.0, 5), (0.028, 0.050, 0.010), (0.075, 0.105, 0.022)))
    up = n.new("ShaderNodeSeparateXYZ")
    n.link(n.new("ShaderNodeNewGeometry").outputs["Normal"], up.inputs[0])
    flat = n.ramp(n.math("ADD", up.outputs["Z"], n.math("MULTIPLY", n.math("SUBTRACT", n.noise(0.6, 6), 0.5), 0.5)), 0.5, 0.72)
    n.link(n.mix(flat, col, soil[0]), n.bsdf.inputs["Base Color"])
    n.link(n.mix(flat, rough, soil[1]), n.bsdf.inputs["Roughness"])
    nm = n.new("ShaderNodeNormalMap")
    n.link(n.mix(flat, rock[2], soil[2]), nm.inputs["Color"])
    n.link(nm.outputs[0], n.bsdf.inputs["Normal"])
    return n.mat


LATER = []


def link(me, matrix, name="p"):
    if name in ("plant", "canopy", "lawn", "scan"):  # by the ten thousand: after every mesh is read, as Blender slows with each
        LATER.append((me, matrix))
        return None
    o = bpy.data.objects.new(name, me)
    o.matrix_world = matrix
    bpy.context.scene.collection.objects.link(o)
    return o


def basis(at, x, y, z, sx, sy, sz):
    m = Matrix(((x[0] * sx, y[0] * sy, z[0] * sz, at[0]), (x[1] * sx, y[1] * sy, z[1] * sz, at[1]), (x[2] * sx, y[2] * sy, z[2] * sz, at[2]), (0, 0, 0, 1)))
    return FLIP @ m


MESHES = {}


def dress_plant(me, names):
    for k, name in enumerate(names):
        kind, tex = name.split("_", 1)
        tint = ""
        if not os.path.exists(f"{LIB}/textures/{tex}_diff.png"):
            tex, tint = tex.rsplit("_", 1)
        if k < len(me.materials):
            me.materials[k] = plants.material(f"{kind}:{tex}" + (f":{tint}" if tint else ""), f"{LIB}/textures")


def slots(key, names):
    """A plant mesh's materials in the order of its own file: the far ones leave some out."""
    path = f"{LIB}/meshes/{key}.glb"
    if not os.path.exists(path):
        return names
    with open(path, "rb") as f:
        n = struct.unpack("<5I", f.read(20))[3]
        g = json.loads(f.read(n))
    seen = []
    for part in g["meshes"][0]["primitives"]:
        name = g["materials"][part["material"]]["name"]
        if name not in seen:
            seen.append(name)
    return seen


def plant_mesh(species, age, model, lod, models):
    entry = models[species]["ages"][age][model]["mesh"]
    key = f"{entry}_LOD{lod}"
    if key in MESHES:
        return MESHES[key]
    kept = f"{ASSETS}/cache/{key}.blend"  # reading a GLB takes half a second, a .blend nothing
    if os.path.exists(kept):
        with bpy.data.libraries.load(kept) as (_, dst):
            dst.meshes = [key]
        me = dst.meshes[0]
        dress_plant(me, slots(key, models[species]["ages"][age][model]["materials"]))
        MESHES[key] = me
        return me
    path = f"{LIB}/meshes/{key}.glb"
    if not os.path.exists(path):
        if lod > 0:
            MESHES[key] = plant_mesh(species, age, model, lod - 1, models)
            return MESHES[key]
        raise SystemExit(f"no {path}")
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in before]
    bpy.context.view_layer.update()
    ob = next(o for o in new if o.type == "MESH")
    me = ob.data
    me.transform(ob.matrix_world)
    for o in new:
        bpy.data.objects.remove(o)
    me.name = key
    for k in range(len(me.materials)):
        me.materials[k] = None
    os.makedirs(os.path.dirname(kept), exist_ok=True)
    bpy.data.libraries.write(kept, {me})
    dress_plant(me, slots(key, models[species]["ages"][age][model]["materials"]))
    MESHES[key] = me
    return me


def strands(rows, name="roots"):
    """Every root as one tube mesh, sides by thickness."""
    co, uv, quads, base = [], [], [], 0
    for path in rows:
        p = np.array(path, "f")
        r = p[:, 3]
        p = p[:, :3] * (1, -1, 1)
        sides = 5 if r.max() < 0.05 else 8 if r.max() < 0.2 else 12
        t = np.gradient(p, axis=0)
        t /= np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-6)
        a = np.cross(t, np.where(np.abs(t[:, 2:]) > 0.9, (1.0, 0.0, 0.0), (0.0, 0.0, 1.0)))
        a /= np.maximum(np.linalg.norm(a, axis=1, keepdims=True), 1e-6)
        for k in range(1, len(a)):  # carried along, so the tube doesn't twist
            a[k] = a[k - 1] - t[k] * np.dot(a[k - 1], t[k])
            a[k] /= max(np.linalg.norm(a[k]), 1e-6)
        b = np.cross(t, a)
        ang = np.linspace(0, 2 * math.pi, sides + 1)
        lobes = 1 + 0.16 * np.sin(ang * 3 + 1.3) + 0.08 * np.sin(ang * 5)
        lobes[-1] = lobes[0]
        ring = p[:, None] + (a[:, None] * np.cos(ang)[None, :, None] + b[:, None] * np.sin(ang)[None, :, None]) * (r[:, None] * lobes)[..., None]
        co.append(ring.reshape(-1, 3))
        along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
        turns = max(1, round(2 * math.pi * float(r.mean()) / 0.5))
        uv.append(np.stack([np.tile(ang / (2 * math.pi) * turns, len(p)), np.repeat(along / 0.9, sides + 1)], -1))
        i = np.arange(len(p) - 1)[:, None] * (sides + 1) + np.arange(sides)[None] + base
        quads.append(np.stack([i, i + 1, i + sides + 2, i + sides + 1], -1).reshape(-1, 4))
        base += len(p) * (sides + 1)
    if not co:
        return
    co, uv, quads = np.concatenate(co).astype("f"), np.concatenate(uv).astype("f"), np.concatenate(quads).astype(np.int32)
    me = bpy.data.meshes.new(name)
    me.vertices.add(len(co))
    me.vertices.foreach_set("co", co.ravel())
    me.loops.add(quads.size)
    me.loops.foreach_set("vertex_index", quads.ravel())
    me.polygons.add(len(quads))
    me.polygons.foreach_set("loop_start", np.arange(0, quads.size, 4, dtype=np.int32))
    me.uv_layers.new(name="UVMap").data.foreach_set("uv", uv[quads.ravel()].ravel())
    me.update(calc_edges=True)
    me.polygons.foreach_set("use_smooth", np.ones(len(quads), bool))
    me.materials.append(root_material())
    link(me, Matrix(), name)


def root_material():
    if "sky_root" in bpy.data.materials:
        return bpy.data.materials["sky_root"]
    n = Nodes("sky_root")
    t = f"{LIB}/textures/tfhjaeju"
    uv = n.new("ShaderNodeUVMap").outputs[0]
    col = n.tex(f"{t}_diff.png", True, uv)
    col = n.mix(1.0, col, n.mix(n.noise(0.4, 4), (0.55, 0.45, 0.34), (1.15, 1.0, 0.8)), "MULTIPLY")
    up = n.new("ShaderNodeSeparateXYZ")
    n.link(n.new("ShaderNodeNewGeometry").outputs["Normal"], up.inputs[0])
    moss = n.ramp(n.math("ADD", up.outputs["Z"], n.math("MULTIPLY", n.math("SUBTRACT", n.noise(1.6, 5), 0.5), 1.6)), 0.35, 0.8)
    col = n.mix(n.math("MULTIPLY", moss, 0.8), col, n.mix(n.noise(5.0, 4), (0.03, 0.05, 0.01), (0.09, 0.12, 0.03)))
    n.link(col, n.bsdf.inputs["Base Color"])
    n.link(n.tex(f"{t}_rough.jpg", False, uv), n.bsdf.inputs["Roughness"])
    nm = n.new("ShaderNodeNormalMap")
    n.link(n.tex(f"{t}_nor.jpg", False, uv), nm.inputs["Color"])
    n.link(nm.outputs[0], n.bsdf.inputs["Normal"])
    return n.mat


def rapids(path):
    """Where a stream's bed turns steep for good: from there it is white water."""
    k = len(path) - 1
    while k > 0 and path[k - 1][2] - path[k][2] > 0.3 * math.hypot(path[k][0] - path[k - 1][0], path[k][1] - path[k - 1][1]):
        k -= 1
    return k


FLOW = []  # how far the water has run, in metres: a film moves it on


def falls(j):
    """The falling water: one sheet that breaks into strands and spray as it drops, two layers of it, and its stream."""
    for index, f in enumerate(j["falls"]):
        drop, time = f["drop"], math.sqrt(2 * f["drop"] / 9.81)
        for layer, spread in enumerate((1.0, 1.45, 1.9)):
            rows, cols = 90, 16
            co, at = [], []
            # First down the steep end of its bed, over the brow, then free.
            bed, down = f["path"][rapids(f["path"]):], 0.0
            for k in range(len(bed) - 1):
                (ax, ay, az), (bx, by, bz) = bed[k], bed[k + 1]
                along = math.hypot(bx - ax, by - ay) or 1.0
                tx, ty = (bx - ax) / along, (by - ay) / along
                for c in range(cols + 1):
                    side = (c / cols - 0.5) * f["w"] * (0.95 + 0.12 * layer)
                    lift = 0.12 + 0.1 * layer + 0.12 * math.sin(2.7 * side + 1.9 * k)
                    co.append((ax - ty * side + tx * lift, -(ay + tx * side + ty * lift), az + lift * 0.6))
                    at.append((side, down, abs(c / cols - 0.5) * 2, 0.0))
                down += math.dist(bed[k], bed[k + 1])
            before = len(co) // (cols + 1)
            for r in range(rows + 1):
                s = r / rows
                out = 0.15 + 0.12 * layer + (f["out"] + 1.6) * min(1.0, (time * s / 1.1)) ** 0.8
                for c in range(cols + 1):
                    u = c / cols - 0.5
                    side = u * f["w"] * spread * (1 + (0.5 + 0.6 * layer) * s)
                    ripple = 0.18 * math.sin(3 * side + 5 * layer + 9 * s) * (0.3 + s)
                    co.append((f["x"] + f["nx"] * (out + ripple) - f["ny"] * side, -(f["y"] + f["ny"] * (out + ripple) + f["nx"] * side), f["z"] + 0.1 - drop * s ** 1.7))
                    at.append((side, down + drop * s ** 1.7, abs(u) * 2, s))
            rows += before
            me = bpy.data.meshes.new("fall")
            me.from_pydata(co, [], [(r * (cols + 1) + c, r * (cols + 1) + c + 1, (r + 1) * (cols + 1) + c + 1, (r + 1) * (cols + 1) + c) for r in range(rows) for c in range(cols)])
            me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), bool))
            for k, name in enumerate(("fall_x", "fall_down", "fall_edge", "fall_s")):
                me.attributes.new(name, "FLOAT", "POINT").data.foreach_set("value", np.array([v[k] for v in at], "f"))
            n = Nodes("fall")
            vec = n.new("ShaderNodeCombineXYZ")
            n.link(n.math("MULTIPLY", n.attr("fall_x"), 2.6 + layer), vec.inputs[0])
            run = n.new("ShaderNodeValue")
            FLOW.append(run.outputs[0])
            n.link(n.math("MULTIPLY", n.math("SUBTRACT", n.attr("fall_down"), run.outputs[0]), 0.16), vec.inputs[1])
            n.link(3.7 * layer + 11.0 * index, vec.inputs[2])
            streak = n.noise(1.0, 9, vec.outputs[0])
            thin = n.math("ADD", 0.30 + 0.09 * layer, n.math("ADD", n.math("MULTIPLY", n.math("POWER", n.attr("fall_edge"), 3.0), 0.25), n.math("MULTIPLY", n.attr("fall_s"), 0.16)))
            alpha = n.math("MULTIPLY", n.ramp(n.math("SUBTRACT", streak, thin), -0.05, 0.2), n.ramp(n.attr("fall_s"), 0.55, 1.0, 0.95 - 0.2 * layer, 0.12))
            n.link((0.86, 0.91, 0.93), n.bsdf.inputs["Base Color"])
            n.link(0.5, n.bsdf.inputs["Roughness"])
            n.link(alpha, n.bsdf.inputs["Alpha"])
            n.link((0.75, 0.86, 0.95), n.bsdf.inputs["Emission Color"])
            n.bsdf.inputs["Emission Strength"].default_value = 0.18
            me.materials.append(n.mat)
            link(me, Matrix(), "fall")
        # The stream on the top, a hand over its bed.
        path = np.array(f["path"][:rapids(f["path"]) + 1], "f")
        if len(path) > 1:
            t = np.gradient(path[:, :2], axis=0)
            t /= np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-6)
            half = f["w"] * 0.85
            left = np.stack([path[:, 0] - t[:, 1] * half, -(path[:, 1] + t[:, 0] * half), path[:, 2] + 0.12], -1)
            right = np.stack([path[:, 0] + t[:, 1] * half, -(path[:, 1] - t[:, 0] * half), path[:, 2] + 0.12], -1)
            me = bpy.data.meshes.new("stream")
            m = len(path)
            me.from_pydata(np.concatenate([left, right]).tolist(), [], [(k, k + 1, m + k + 1, m + k) for k in range(m - 1)])
            n = Nodes("stream")
            n.link((0.03, 0.05, 0.045), n.bsdf.inputs["Base Color"])
            n.link(0.06, n.bsdf.inputs["Roughness"])
            bump = n.new("ShaderNodeBump")
            bump.inputs["Strength"].default_value = 0.25
            n.link(n.noise(3.0, 5), bump.inputs["Height"])
            n.link(bump.outputs[0], n.bsdf.inputs["Normal"])
            me.materials.append(n.mat)
            link(me, Matrix(), "stream")




def land(size, level, models):
    """A stand-in for the map under the rocks: karst hills under jungle. In the game this is the map itself."""
    rng = np.random.default_rng(3)
    n = 420
    g = np.linspace(-1, 1, n)
    g = np.sign(g) * np.abs(g) ** 2.2 * 9000
    x, y = np.meshgrid(g + size / 2, g + size / 2)

    def height(x, y):
        rough = 1 + 0.16 * np.sin(x / 61 + 2 * np.sin(y / 83)) * np.sin(y / 47 + 1.7 * np.sin(x / 71)) + 0.09 * np.sin(x / 23 + y / 31) * np.sin(y / 19 - x / 37)
        z = 6 * np.sin(x / 97) * np.cos(y / 83) + 3 * np.sin(x / 31 + y / 47)
        d = np.hypot(x - size / 2, y - size / 2)
        for k in range(150):
            a, r = hill[k, 0] * 2 * math.pi, 380 + 7000 * hill[k, 1] ** 1.4
            cx, cy, w, h = size / 2 + r * math.cos(a), size / 2 + r * math.sin(a), 60 + 170 * hill[k, 2], (40 + 190 * hill[k, 3]) * min(1.0, 0.25 + r / 2600)
            z = np.maximum(z, h * np.exp(-(((x - cx) ** 2 + (y - cy) ** 2) / w ** 2 * rough) ** 1.6) * rough + z * 0.3)
        return level + z * np.clip(d / 500, 0.25, 1)

    hill = rng.random((150, 4))
    LAND[:] = [height]
    z = height(x, y)
    me = bpy.data.meshes.new("land")
    idx = np.arange(n * n).reshape(n, n)
    me.from_pydata(np.stack([x, -y, z], -1).reshape(-1, 3).tolist(), [], np.stack([idx[:-1, :-1], idx[:-1, 1:], idx[1:, 1:], idx[1:, :-1]], -1).reshape(-1, 4).tolist())
    me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), bool))
    m = Nodes("land")
    crowns = m.new("ShaderNodeTexVoronoi")
    crowns.inputs["Scale"].default_value = 0.085
    m.link(m.new("ShaderNodeNewGeometry").outputs["Position"], crowns.inputs["Vector"])
    m.link(m.mix(m.noise(0.05, 6), (0.008, 0.017, 0.005), (0.026, 0.044, 0.011)), m.bsdf.inputs["Base Color"])
    m.link(0.85, m.bsdf.inputs["Roughness"])
    bump = m.new("ShaderNodeBump")
    bump.inputs["Distance"].default_value = 7.0
    m.link(m.math("SUBTRACT", 1.0, crowns.outputs[0]), bump.inputs["Height"])
    m.link(bump.outputs[0], m.bsdf.inputs["Normal"])
    me.materials.append(m.mat)
    link(me, Matrix(), "land")
    kinds = [("CanopyHardwood", "grown", 0), ("CanopyHardwood", "grown", 1), ("StranglerFig", "grown", 0), ("RainTree", "old", 0), ("CloudLaurel", "old", 0), ("CanopyHardwood", "grown", 2)]
    low = [("UnderstoreySapling", "old", 0), ("UnderstoreySapling", "old", 1), ("CloudLaurel", "grown", 1), ("TreeFern", "old", 0), ("Cecropia", "grown", 0), ("FeatherPalm", "grown", 0)]
    count = 74000
    r = np.where(np.arange(count) < 46000, rng.random(count) ** 0.62 * 1000, 1000 + 3200 * rng.random(count) ** 0.8)
    a = rng.random(count) * 2 * math.pi
    px, py = size / 2 + r * np.cos(a), size / 2 + r * np.sin(a)
    pz = height(px, py)
    open_ = [float(v) for v in arg("--lawn", "1e9,1e9,0").split(",")]
    for k in range(count):
        if math.hypot(px[k] - open_[0], py[k] - open_[1]) < 38:
            continue
        s, age, v = (low if k % 5 < 3 else kinds)[int(rng.integers(6))]
        link(plant_mesh(s, age, v, 3, models), Matrix.LocRotScale((px[k], -py[k], pz[k] - 1), mathutils.Euler((0, 0, rng.random() * 6.28)), (max(1.0, r[k] / 1150) * (0.8 + 0.6 * rng.random()),) * 3), "canopy")


def lawn(at, models):
    """Grass and ferns on the stand-in ground round a point (x, y, the clear radius in the middle), for a view at eye level."""
    rng = np.random.default_rng(11)
    ground = LAND[0]
    kinds = [("MatGrass", 4), ("TuftGrass", 4), ("MatGrass", 4), ("TuftGrass", 4), ("SwordFern", 2), ("ShieldFern", 4), ("ShrubRoundleaf", 2)]
    for k in range(26000):
        r, a = at[2] + 75 * rng.random() ** 1.7, rng.random() * 2 * math.pi
        x, y = at[0] + r * math.cos(a), at[1] + r * math.sin(a)
        s, n = kinds[int(rng.integers(4 if r < 14 or rng.random() < 0.8 else 7))]
        lod = 0 if r < 9 else 1 if r < 22 else 2
        z = float(ground(np.array([x]), np.array([y]))[0])
        link(plant_mesh(s, "grown", int(rng.integers(n)), lod, models), Matrix.LocRotScale((x, -y, z - 0.02), mathutils.Euler((0, 0, rng.random() * 6.28)), (0.7 + 0.8 * rng.random(),) * 3), "lawn")


def person(at):
    """A plain figure 1.75 m tall, for size only."""
    bpy.ops.mesh.primitive_capsule_add if hasattr(bpy.ops.mesh, "primitive_capsule_add") else None
    n = Nodes("person")
    n.link((0.25, 0.12, 0.08), n.bsdf.inputs["Base Color"])
    x, y, z = at
    for dx, dz, sx, sz in ((-0.11, 0.42, 0.09, 0.45), (0.11, 0.42, 0.09, 0.45), (0, 1.12, 0.2, 0.36), (0, 1.62, 0.1, 0.13), (-0.27, 1.05, 0.055, 0.36), (0.27, 1.05, 0.055, 0.36)):
        bpy.ops.mesh.primitive_uv_sphere_add(segments=20, ring_count=12, location=(x + dx, -y, z + dz))
        bpy.context.object.scale = (sx, sx * 0.75, sz)
        bpy.context.object.data.materials.append(n.mat)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    plants.CACHE.clear()
    s = scene()
    j = json.load(open(f"{DUMP}/rocks.json"))
    models = json.load(open(os.path.join(ROOT, "data/defs/Rules/PlantModels.json")))[0]["species"]
    views = [(a.split(":")[0], [float(v) for v in a.split(":")[1].split(",")]) for a in ARGV[2:] if ":" in a and "," in a]
    if arg("--film"):  # NAME:FRAMES: a flight through all the views, smooth, one picture a frame
        name, frames = arg("--film").split(":")
        keys = np.array([v + [30.0] * (7 - len(v)) for _, v in views])
        keys = np.concatenate([2 * keys[:1] - keys[1:2], keys, 2 * keys[-1:] - keys[-2:-1]])
        views = []
        for f in range(int(frames)):
            t = f / (int(frames) - 1) * (len(keys) - 3)
            k = min(int(t), len(keys) - 4)
            t -= k
            a, b, c, d = keys[k:k + 4]
            views.append((f"{name}{f:04d}", list(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))))
        s.render.use_persistent_data = True
    eyes = np.array([v[:3] for _, v in views], "f")
    only = set(int(v) for v in arg("--rocks").split(",")) if arg("--rocks") else None
    scans = json.load(open(os.path.join(ROOT, "data/defs/Rules/CliffScans.json")))[0]["scans"]
    names = j["scanNames"]
    with bpy.data.libraries.load(f"{ASSETS}/kit.blend") as (src_, dst):
        dst.meshes = [m for m in src_.meshes if m.replace("_far", "") in names]
    kit = {m.name: m for m in dst.meshes}
    for name in names:
        mat = C["scan_material"](scans[name]["scan"], NO_TIDE, "sky")
        for me in (kit[name], kit[name + "_far"]):
            me.materials.clear()
            me.materials.append(mat)
            me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), bool))
    skin, giant = rock_material(), rock_material(True)
    roots = []
    counts = [0, 0]
    for r in j["rocks"]:
        if only is not None and r["id"] not in only:
            continue
        me = rock_mesh(r)
        me.materials.append(giant if r["kind"] == 3 else skin)
        link(me, Matrix(), "rock")
    for key, d in j["dress"].items():
        if only is not None and (len(only) < 2 if key == "roots" else int(key) not in only):
            continue
        for p in d["scans"]:
            at, out, up = Vector(p[3:6]), Vector(p[6:9]), Vector(p[9:12])
            y = -out
            x = y.cross(up)
            near = np.linalg.norm(eyes - np.array(p[3:6], "f"), axis=1).min()
            name = names[p[0]]
            link(kit[name if near < 160 else name + "_far"], basis(at, x, y, up, *p[12:15]), "scan")
            counts[0] += 1
        for p in d["plants"]:
            near = np.linalg.norm(eyes - np.array(p[3:6], "f"), axis=1).min()
            group = p[2]
            size = 30 if group <= 1 else 12 if group <= 3 or group == 9 else 4
            if near > 170 * size and group > 1:
                continue
            seen = near / (1.5 if 4 <= group <= 6 else size)
            lod = 0 if seen < 8 else 1 if seen < 22 else 2 if seen < 60 else 3
            species, age = j["plantNames"][p[0]]
            at, out, up = Vector(p[3:6]), Vector(p[6:9]), Vector(p[9:12])
            y = (out - up * out.dot(up)).normalized()
            link(plant_mesh(species, age, p[1], lod, models), basis(at, y.cross(up), y, up, *p[12:15]), "plant")
            counts[1] += 1
        roots += d["strands"]
    strands(roots)
    j["falls"] = [f for f in j["falls"] if only is None or f["rock"] in only]
    falls(j)
    if "--no-land" not in ARGV:
        land(j["size"], 17.0, models)
    if arg("--lawn"):
        lawn([float(v) for v in arg("--lawn").split(",")], models)
    for name, v in views:
        if name.startswith("pano"):  # its height is over the ground, and it looks level
            v[2] += float(LAND[0](np.array([v[0]]), np.array([v[1]]))[0])
            v[5] = v[2]
    if arg("--person"):
        person([float(v) for v in arg("--person").split(",")])
    world = s.collection.objects
    for k, (me, matrix) in enumerate(LATER):
        o = bpy.data.objects.new(f"i{k}", me)
        o.matrix_world = matrix
        world.link(o)
    print("SCENE scans", counts[0], "plants", counts[1], "roots", len(roots), "meshes", len(MESHES), flush=True)
    if arg("--save"):  # the dressed rocks as a file for another scene, their pictures inside; never for the public repo
        most = int(arg("--save-px", 1024))
        bpy.data.orphans_purge(do_recursive=True)
        bpy.data.images.remove(s.world.node_tree.nodes["Environment Texture"].image)
        s.world = None
        scratch = tempfile.mkdtemp()
        for k, image in enumerate(list(bpy.data.images)):
            if not image.size[0]:
                continue
            clear = image.filepath.lower().endswith(".png") and "_diff" in image.filepath  # a leaf's cut-out is in its colour
            if image.size[0] > most:
                image.scale(most, max(1, image.size[1] * most // image.size[0]))
            image.filepath_raw = f"{scratch}/{k}.{'png' if clear else 'jpg'}"
            image.file_format = "PNG" if clear else "JPEG"
            image.save(quality=88)
            image.source = "FILE"
            image.pack()
        bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(arg("--save")), compress=True)
        return
    cam = bpy.data.cameras.new("C")
    cam.clip_start, cam.clip_end = 0.05, 40000
    o = bpy.data.objects.new("C", cam)
    s.collection.objects.link(o)
    s.camera = o
    os.makedirs(OUT, exist_ok=True)
    s.render.image_settings.media_type = "MULTI_LAYER_IMAGE" if hasattr(s.render.image_settings, "media_type") else s.render.image_settings.file_format
    s.render.image_settings.file_format = "OPEN_EXR_MULTILAYER"
    s.render.image_settings.color_depth = "32"
    for shot, (name, v) in enumerate(views):
        for run in FLOW:
            run.default_value = shot * 0.4 if arg("--film") else 0.0
        if arg("--film") and os.path.exists(f"{OUT}/{name}.json"):
            continue  # already flown
        o.location = (v[0], -v[1], v[2])
        o.rotation_euler = (Vector((v[3], -v[4], v[5])) - o.location).to_track_quat("-Z", "Y").to_euler()
        cam.lens = v[6] if len(v) > 6 else 30
        if name.startswith("pano"):  # all round, the look in the middle
            cam.type = "PANO"
            cam.panorama_type = "EQUIRECTANGULAR"
        s.render.filepath = f"{OUT}/{name}.exr"
        bpy.ops.render.render(write_still=True)
        json.dump({"eye": v[:3], "look": v[3:6], "lens": cam.lens, "size": [s.render.resolution_x, s.render.resolution_y], "sun": SUN}, open(f"{OUT}/{name}.json", "w"))
        print("SHOT", name, flush=True)


main()
