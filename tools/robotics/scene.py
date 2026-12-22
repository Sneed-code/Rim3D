"""Robotics facility kit: puts the whole building together from layout.json and renders previews (Blender / bpy).

    python3 -I tools/robotics/scene.py <textures> <sources> build <out.blend>
    python3 -I tools/robotics/scene.py <textures> <sources> shot <in.blend> <out folder> <width> <samples> <view> [...]
"""
import json
import math
import os
import random
import sys

import bpy
from mathutils import Matrix, Vector, noise as mnoise

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rflib  # noqa: E402
import props  # noqa: E402,F401
import shell  # noqa: E402

VIEWS = {   # camera, target, lens, what is hidden
    "front": ((-9.5, -17.5, 1.75), (-0.2, -2.0, 1.9), 24, ""), "doors": ((1.0, -13.5, 1.7), (3.0, 3.0, 1.55), 26, ""),
    "rear": ((15.5, 15.0, 1.75), (2.0, 5.0, 2.0), 24, ""), "concept": ((-13.5, -23.0, 12.5), (0.2, 1.4, 1.0), 32, "cut"),
    "hall": ((-4.35, -0.35, 1.72), (3.4, 3.6, 1.25), 17, ""), "hall2": ((9.6, 1.55, 1.75), (-1.5, 4.6, 1.45), 18, ""),
    "cell": ((0.2, -0.3, 1.65), (2.0, 3.8, 1.0), 22, ""), "racks": ((1.4, 5.3, 1.65), (4.2, 7.6, 1.2), 20, ""),
    "control": ((-7.7, -1.7, 1.65), (-9.0, 5.5, 1.1), 17, ""), "test": ((5.0, 0.6, 1.65), (9.0, -0.6, 1.25), 20, ""),
    "work": ((-0.1, -1.0, 1.7), (-3.9, 2.6, 1.05), 19, ""), "bay": ((6.6, 1.5, 1.6), (9.5, 4.1, 0.7), 26, ""),
    "arm": ((1.55, 0.9, 1.45), (3.2, 3.8, 1.05), 38, ""),
}


def model(src, name):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=f"{src}/models/{name}/{name}.gltf")
    new = [o for o in bpy.data.objects if o not in before]
    c = bpy.data.collections.new(name)
    lo = Vector((9e9,) * 3)
    hi = -lo
    for o in new:
        for u in list(o.users_collection):
            u.objects.unlink(o)
        c.objects.link(o)
        if o.type == "MESH":
            for b in o.bound_box:
                q = o.matrix_world @ Vector(b)
                lo, hi = Vector(map(min, lo, q)), Vector(map(max, hi, q))
    print(name, len(new), tuple(round(x, 2) for x in hi - lo), flush=True)
    return c, new, hi - lo


def surroundings(src):
    rnd = random.Random(5)
    sc = bpy.context.scene
    coll = bpy.data.collections.new("World")
    sc.collection.children.link(coll)
    # ground: damp earth and leaves, gently uneven outside the building
    N, S = 120, 120.0
    v = []
    for a in range(N + 1):
        for b in range(N + 1):
            x, y = -S / 2 + S * a / N, -S / 2 + S * b / N
            d = max(0, max(abs(x) - 12.5, abs(y) - 10.0))
            z = -0.012 + 0.30 * min(1, d / 14) * (math.sin(x * .21 + 1) * math.cos(y * .17) + .4 * math.sin(x * .6 + y * .5))
            v.append((x, y, z))
    f = [(a * (N + 1) + b, (a + 1) * (N + 1) + b, (a + 1) * (N + 1) + b + 1, a * (N + 1) + b + 1) for a in range(N) for b in range(N)]
    me = bpy.data.meshes.new("Ground")
    me.from_pydata(v, [], f)
    uv = me.uv_layers.new()
    for l in me.loops:
        p = me.vertices[l.vertex_index].co
        uv.data[l.index].uv = (p.x / 2.5, p.y / 2.5)
    for p in me.polygons:
        p.use_smooth = True
    m = bpy.data.materials.new("Ground")
    m.use_nodes = True
    nt = m.node_tree
    bs = nt.nodes["Principled BSDF"]

    def img(a, k, nc=False):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(f"{src}/ph/{a}/{k}.jpg", check_existing=True)
        if nc:
            n.image.colorspace_settings.name = "Non-Color"
        return n
    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 0.35
    noise.inputs["Detail"].default_value = 8
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    nt.links.new(geo.outputs["Position"], noise.inputs["Vector"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position, ramp.color_ramp.elements[1].position = 0.42, 0.58
    nt.links.new(noise.outputs["Fac"], ramp.inputs[0])
    nt.links.new(ramp.outputs[0], mix.inputs["Factor"])
    nt.links.new(img("sparse_grass", "diff").outputs[0], mix.inputs["A"])
    nt.links.new(img("leafy_grass", "diff").outputs[0], mix.inputs["B"])
    hsv = nt.nodes.new("ShaderNodeHueSaturation")
    hsv.inputs["Value"].default_value = 0.75
    hsv.inputs["Hue"].default_value = 0.545
    hsv.inputs["Saturation"].default_value = 1.0
    nt.links.new(mix.outputs["Result"], hsv.inputs["Color"])
    nt.links.new(hsv.outputs[0], bs.inputs["Base Color"])
    nt.links.new(img("brown_mud_leaves_01", "rough", True).outputs[0], bs.inputs["Roughness"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(img("brown_mud_leaves_01", "nor", True).outputs[0], nm.inputs["Color"])
    nt.links.new(nm.outputs[0], bs.inputs["Normal"])
    me.materials.append(m)
    coll.objects.link(bpy.data.objects.new("Ground", me))

    def scatter(name, n, ring, size, keep=lambda x, y: True, minscale=.55):
        c, new, dim = model(src, name)
        tops = [o for o in new if o.type == "MESH"]
        for k in range(n):
            for _ in range(60):
                x, y = rnd.uniform(-ring[1], ring[1]), rnd.uniform(-ring[1], ring[1])
                d = max(abs(x) - 11.5, abs(y) - 9.0)
                if ring[0] < d < ring[1] and keep(x, y):
                    break
            else:
                continue
            o = tops[k % len(tops)]
            q = bpy.data.objects.new(name, o.data)
            s = size / max(o.dimensions) * rnd.uniform(minscale, 1.25)
            b = o.matrix_world.copy()
            b.translation = (0, 0, 0)
            q.matrix_world = Matrix.Translation((x, y, -0.03)) @ Matrix.Rotation(rnd.uniform(0, 6.28), 4, "Z") @ Matrix.Scale(s, 4) @ b
            coll.objects.link(q)
    way = lambda x, y: max(0.0, min(1.0, min(max((abs(x - 2.5 + 0.12 * y) - 3.0) / 3.5, (-19 - y) / 3), (abs(x + 8.2 - 0.25 * math.sin(y)) - 1.0) / 1.6 if y < -4 else 1)))
    patch = lambda x, y: mnoise.noise(Vector((x * .35, y * .35, 3))) * .7 + mnoise.noise(Vector((x * 1.3, y * 1.3, 9))) * .45
    path = lambda x, y: way(x, y) > rnd.random() * 0.8 and patch(x, y) > rnd.uniform(-0.55, 0.12)
    far = lambda x, y: way(x, y) >= 1 and not (y < -9 and abs(x + 5) < 11 and y > -26) and not (x > 10 and y > 4 and x < 22)
    scatter("grass_medium_01", 15000, (0.10, 14), 0.30, path)
    scatter("grass_medium_01", 2500, (10, 28), 0.9)
    scatter("fern_02", 240, (3.0, 20), 1.1, far)
    scatter("calathea_orbifolia_01", 110, (2.5, 14), 1.0, far)
    scatter("anthurium_botany_01", 90, (2.5, 14), 1.1, far)
    scatter("shrub_02", 170, (5, 26), 2.2, far)
    scatter("island_tree_01", 60, (9, 30), 11, lambda x, y: y > 11 or abs(x) > 24)
    scatter("island_tree_02", 60, (8, 30), 10, lambda x, y: y > 11 or abs(x) > 24)


def build(tex, src, out):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    rflib.TEX = tex
    sc = bpy.context.scene
    with open(os.path.join(HERE, "layout.json")) as f:
        layout = json.load(f)
    lib = {}
    tris = 0
    hidden = bpy.data.collections.new("Lib")
    house = bpy.data.collections.new("House")
    sc.collection.children.link(house)
    for n, e in enumerate(layout["instances"]):
        name = e["piece"]
        if name not in lib:
            p = shell.PIECES[name][0]()
            lib[name] = (p, p.build(hidden))
        p, obs = lib[name]
        b = e["blender"]
        M = Matrix.Translation((b["x"], b["y"], b["z"])) @ Matrix.Rotation(math.radians(b["rotZ"]), 4, "Z")
        for key, ob in obs.items():
            q = bpy.data.objects.new(f"{name}.{n}.{key}", ob.data)
            leaf = key == "Leaf"
            q.matrix_world = M @ Matrix.Translation(Vector(p.objs[key].pivot))
            if name in ("RF_D_Main", "RF_D_Inner") and key == "Leaf" and e["i"] in (3, 5):
                q.matrix_world = q.matrix_world @ Matrix.Rotation(math.radians(-70 if name == "RF_D_Main" else 0), 4, "Z")
            if name == "RF_D_Bay" and leaf:
                H = Matrix.Translation((0, *shell.BAY_HINGE))
                q.matrix_world = M @ H @ Matrix.Rotation(math.radians(90), 4, "X") @ H.inverted()
            q["cell"] = (e["i"], e["j"], e["level"])
            q["kind"] = e["kind"]
            house.objects.link(q)
            tris += sum(len(f.vertices) - 2 for f in ob.data.polygons) if key == "" else 0
        for c, power, size, rot, col in p.lights:
            li = bpy.data.lights.new("L", "AREA")
            li.energy, li.size, li.color = power, max(size, .05), col
            if size > .3:
                li.shape, li.size, li.size_y = "RECTANGLE", size, 0.10
            q = bpy.data.objects.new("L", li)
            q.matrix_world = M @ Matrix.Translation(c) @ rflib.R(*rot)
            q["cell"] = (e["i"], e["j"], e["level"])
            li.color = (1.0, 0.80, 0.58)
            q["kind"] = "light"
            house.objects.link(q)
    # The game's Concrete floor under the building.
    p = rflib.Piece("Slab")
    p.box((0, 3.0, -0.05), (23.4, 12.4, 0.10), "RF_Floor", 0.0)
    for q in ((-7.0, -5.0, 3.0, 4.0),):
        p.box((q[0] - 1.0, q[1], -0.045), (q[2], q[3], 0.10), "RF_Concrete", 0.01)
    p.build(house)
    print("house triangles drawn", tris, flush=True)
    surroundings(src)
    w = bpy.data.worlds.new("Sky")
    sc.world = w
    w.use_nodes = True
    nt = w.node_tree
    env = nt.nodes.new("ShaderNodeTexEnvironment")
    env.image = bpy.data.images.load(f"{src}/hdr/citrus_orchard_road_puresky.hdr")
    mp = nt.nodes.new("ShaderNodeMapping")
    co = nt.nodes.new("ShaderNodeTexCoord")
    mp.inputs["Rotation"].default_value[2] = math.radians(200)
    nt.links.new(co.outputs["Generated"], mp.inputs[0])
    nt.links.new(mp.outputs[0], env.inputs[0])
    nt.links.new(env.outputs[0], nt.nodes["Background"].inputs[0])
    nt.nodes["Background"].inputs[1].default_value = 0.9
    su = bpy.data.lights.new("Sun", "SUN")
    su.energy, su.angle, su.color = 6.0, math.radians(0.9), (1.0, 0.86, 0.68)
    q = bpy.data.objects.new("Sun", su)
    q.rotation_euler = (math.radians(50), 0, math.radians(-38))
    sc.collection.objects.link(q)
    bpy.ops.wm.save_as_mainfile(filepath=out)


def shots(blend, out, width, samples, views):
    bpy.ops.wm.open_mainfile(filepath=blend)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    c = sc.cycles
    c.device, c.samples, c.use_denoising, c.denoiser = "CPU", samples, True, "OPENIMAGEDENOISE"
    c.use_adaptive_sampling, c.adaptive_threshold = True, 0.03
    c.max_bounces, c.diffuse_bounces, c.glossy_bounces, c.transmission_bounces = 7, 4, 3, 6
    c.caustics_reflective = c.caustics_refractive = False
    c.sample_clamp_indirect = 4
    c.use_light_tree = True
    sc.render.resolution_x, sc.render.resolution_y = width, int(width * 9 / 16)
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - Medium High Contrast"
    sc.render.image_settings.file_format = "JPEG"
    sc.render.image_settings.quality = 93
    sc.render.use_persistent_data = True
    cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    for v in views:
        at, to, lens, cut = VIEWS[v]
        inside = v not in ("front", "doors", "rear", "concept")
        sc.view_settings.exposure = 0.7 if inside else -0.35
        for o in bpy.data.collections["House"].objects:
            hide = False
            if cut and "cell" in o:
                i, j, lv = o["cell"]
                hide = (lv == 1 and j < 12 and i < 18 and o["kind"] != "roofprop") or (lv == 1 and o["kind"] == "roofprop" and i < 18 and j < 12 and i != 11 and i != 15 and i != 8) or \
                    (lv == 0 and j == 6 and i < 17 and o["kind"] in ("wall", "door", "light"))
            o.hide_render = hide
        cam.location = at
        cam.rotation_euler = (Vector(to) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
        cam.data.lens = lens
        cam.data.clip_start = 0.05
        sc.render.filepath = f"{out}/{v}.jpg"
        bpy.ops.render.render(write_still=True)
        print("SHOT", v, flush=True)


if __name__ == "__main__":
    tex, src, mode = sys.argv[1:4]
    if mode == "build":
        build(tex, src, sys.argv[4])
    else:
        shots(sys.argv[4], sys.argv[5], int(sys.argv[6]), int(sys.argv[7]), sys.argv[8:])
