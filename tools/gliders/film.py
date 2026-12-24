"""Pictures of a glider's cloth through its life (docs/design/gliders.md section 7), from the game's own solver:

    build/cloth --sail Glider_Patched x.film
    blender -b --python tools/gliders/film.py -- <folder of GLBs> <sky.hdr> x.film <name> <out folder> <width> <height> <samples> <frame> [frame...]
        [--person] [--view near|side|far]

--person hangs a dressed person from the bar (person.py). The frame's model is moved as PawnGlider.cpp moves it.
"""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Euler, Vector

args = sys.argv[sys.argv.index("--") + 1:]
person = "--person" in args
if person:
    args.remove("--person")
view = None
if "--view" in args:
    view = args.pop(args.index("--view") + 1)
    args.remove("--view")
VIEWS = {  # where the camera is, what it looks at, its lens: whole thing, about 10 m, about 2 m
    "far": ((3.4, -5.2, -1.9), (0, 0, -0.45), 42),
    "side": ((4.6, -0.9, -0.9), (0, 0.1, -0.5), 42),
    "hands": ((0.75, -0.75, -0.02), (0.1, 0.02, -0.12), 34),
    "near": ((1.0, -1.6, -0.35), (0, 0.05, -0.38), 34),
}
folder, sky, film, name, out = args[:5]
wide, high, samples = map(int, args[5:8])
frames = [int(a) for a in args[8:]]
raw = np.fromfile(film, np.uint8)


class Reader:
    at = 0

    def take(self, kind, n):
        a = np.frombuffer(raw, kind, n, self.at)
        self.at += a.nbytes
        return a


r = Reader()
total, count, rows, columns = r.take(np.int32, 4)
source, aside = r.take(np.int32, count), r.take(np.float32, count)
shots = []
for _ in range(total):
    about = r.take(np.float32, 6)
    k = int(r.take(np.int32, 1)[0])
    shots.append((about, r.take(np.int32, k), r.take(np.float32, count * 3).reshape(-1, 3)))

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.render.engine = "CYCLES"
sc.cycles.samples, sc.cycles.use_denoising = samples, True
sc.render.resolution_x, sc.render.resolution_y = wide, high
sc.view_settings.view_transform = "AgX"
sc.view_settings.exposure = 0.6
w = sc.world = bpy.data.worlds.new("w")
w.use_nodes = True
env = w.node_tree.nodes.new("ShaderNodeTexEnvironment")
env.image = bpy.data.images.load(sky)
w.node_tree.links.new(env.outputs[0], w.node_tree.nodes["Background"].inputs[0])
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
sun.data.energy, sun.data.angle = 3.5, 0.01
sun.rotation_euler = (math.radians(38), math.radians(20), math.radians(-30))
sc.collection.objects.link(sun)
bpy.ops.import_scene.gltf(filepath=f"{folder}/{name}_Sail.glb")
sail = bpy.context.selected_objects[0]
mat = sail.data.materials[0]
bpy.data.objects.remove(sail)
nt = mat.node_tree
b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
tr = nt.nodes.new("ShaderNodeBsdfTranslucent")
nt.links.new(b.inputs["Base Color"].links[0].from_socket, tr.inputs[0])
mix = nt.nodes.new("ShaderNodeMixShader")
mix.inputs[0].default_value = 0.35
o = next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL")
nt.links.new(b.outputs[0], mix.inputs[1])
nt.links.new(tr.outputs[0], mix.inputs[2])
nt.links.new(mix.outputs[0], o.inputs[0])
bpy.ops.import_scene.gltf(filepath=f"{folder}/{name}_Frame.glb")
frame = bpy.context.selected_objects[0]
frame.rotation_mode = "XYZ"
rest = json.load(open(os.path.join(os.path.dirname(__file__), f"../../data/gliders/{name}.json")))
uv = np.array(rest["uv"], np.float32).reshape(-1, 2)
uv = uv[source] + (uv[np.minimum(source + columns, len(uv) - 1)] - uv[source]) * aside[:, None]
bpy.ops.mesh.primitive_plane_add(size=60, location=(0, 0, -1.9))
g = bpy.data.materials.new("ground")
g.use_nodes = True
g.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.13, 0.11, 0.07, 1)
near = os.path.join(os.path.dirname(sky), "ground.jpg")
if os.path.exists(near):
    n, k = g.node_tree.nodes, g.node_tree.links
    grow, pic, place = n.new("ShaderNodeMapping"), n.new("ShaderNodeTexImage"), n.new("ShaderNodeTexCoord")
    grow.inputs["Scale"].default_value = [1 / 7] * 3
    pic.image = bpy.data.images.load(near)
    k.new(place.outputs["Object"], grow.inputs[0])
    k.new(grow.outputs[0], pic.inputs[0])
    k.new(pic.outputs[0], n["Principled BSDF"].inputs["Base Color"])
ground = bpy.context.object
ground.data.materials.append(g)
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
sc.collection.objects.link(cam)
sc.camera = cam
if person:
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import person as people
    people.add(sc)
    # hills far below, fading into the haze: ground.jpg beside the sky (Poly Haven's aerial_grass_rock)
    low = os.path.join(os.path.dirname(sky), "ground.jpg")
    if os.path.exists(low):
        bpy.ops.mesh.primitive_grid_add(x_subdivisions=300, y_subdivisions=300, size=5000, location=(0, 0, -150))
        land = bpy.context.object
        for size, tall in ((700, 190), (160, 45), (35, 9)):
            t = bpy.data.textures.new("hills", "CLOUDS")
            t.noise_scale, t.noise_depth = size, 2
            d = land.modifiers.new("hills", "DISPLACE")
            d.texture, d.strength, d.texture_coords = t, tall, "GLOBAL"
        bpy.ops.object.shade_smooth()
        m = bpy.data.materials.new("land")
        m.use_nodes = True
        land.data.materials.append(m)
        n, k = m.node_tree.nodes, m.node_tree.links
        place = n.new("ShaderNodeTexCoord")
        colours = []
        for metres in (45, 310):
            grow = n.new("ShaderNodeMapping")
            grow.inputs["Scale"].default_value = [1 / metres] * 3
            grow.inputs["Rotation"].default_value = (0, 0, metres)
            pic = n.new("ShaderNodeTexImage")
            pic.image = bpy.data.images.load(low, check_existing=True)
            k.new(place.outputs["Object"], grow.inputs[0])
            k.new(grow.outputs[0], pic.inputs[0])
            colours.append(pic.outputs[0])
        both = n.new("ShaderNodeMix")
        both.data_type = "RGBA"
        both.inputs[0].default_value = 0.5
        k.new(colours[0], both.inputs[6])
        k.new(colours[1], both.inputs[7])
        green = n.new("ShaderNodeMix")
        green.data_type, green.blend_type = "RGBA", "MULTIPLY"
        green.inputs[0].default_value, green.inputs[7].default_value = 1, (0.42, 0.62, 0.40, 1)
        k.new(both.outputs[2], green.inputs[6])
        k.new(green.outputs[2], n["Principled BSDF"].inputs["Base Color"])
        n["Principled BSDF"].inputs["Roughness"].default_value = 1
        far = n.new("ShaderNodeCameraData")
        fade = n.new("ShaderNodeMapRange")
        fade.interpolation_type = "SMOOTHSTEP"
        fade.inputs["From Min"].default_value, fade.inputs["From Max"].default_value = -300, 2300
        haze = n.new("ShaderNodeEmission")
        haze.inputs[0].default_value, haze.inputs[1].default_value = (0.36, 0.44, 0.56, 1), 0.6
        air = n.new("ShaderNodeMixShader")
        k.new(far.outputs["View Distance"], fade.inputs[0])
        k.new(fade.outputs[0], air.inputs[0])
        k.new(n["Principled BSDF"].outputs[0], air.inputs[1])
        k.new(haze.outputs[0], air.inputs[2])
        k.new(air.outputs[0], n["Material Output"].inputs[0])
big = name in ("Glider_Canopy", "Parachute_Round")
last = None
for f in frames:
    about, corners, points = shots[f]
    span, chord, tall, down, tip, phase = (float(a) for a in about)
    if last:
        bpy.data.objects.remove(last)
    me = bpy.data.meshes.new("sail")
    me.from_pydata((points - [0, 0, down]).tolist(), [], corners.reshape(-1, 3).tolist())
    layer = me.uv_layers.new()
    loops = np.zeros(len(me.loops), np.int32)
    me.loops.foreach_get("vertex_index", loops)
    layer.data.foreach_set("uv", uv[loops].ravel())
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    me.materials.append(mat)
    last = bpy.data.objects.new("sail", me)
    sc.collection.objects.link(last)
    frame.hide_render = big and phase >= 2
    frame.rotation_euler = Euler((math.radians(tip), 0, 0))
    frame.scale = (span, chord, tall)
    frame.location = (0, 0, -down)
    ground.hide_render = phase < 2
    sun.hide_render = phase >= 2  # the sky's own sun is enough, two would cast two shadows
    if big:
        eye, at, lens = Vector((8.5, -10, 0.6)), Vector((0, 0.4, 1.7)), 38
    elif phase < 2:  # from below
        eye, at, lens = Vector((2.6, -4.4, -1.5)), Vector((0, 0, 0.35)), 40
    else:
        eye, at, lens = Vector((3.0, -4.2, 0.3)), Vector((0, 0, -0.6)), 40
    if view:
        eye, at, lens = Vector(VIEWS[view][0]), Vector(VIEWS[view][1]), VIEWS[view][2]
    cam.location, cam.data.lens = eye, lens
    cam.data.clip_end = 6000
    cam.rotation_euler = (at - eye).to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = f"{out}/{name}_{f:03d}{"_" + view if view else ""}.png"
    bpy.ops.render.render(write_still=True)
