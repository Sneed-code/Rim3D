"""Before and after pictures of the ground's curve (docs/design/smooth-ground.md) from the game's own map:
    simrun --seed 42 --size 1000 --days 0 --home --lair-json lair.json
    blender -b -P tools/terrain_preview/smooth_ground.py -- lair.json TEXTURES OUT EYE_X,Y,UP LOOK_X,Y,UP [FIGURE.glb X,Y]
Points are metres from the lair's hole, UP is over the ground there. "before" is the ground's corners a metre apart joined by
straight lines, "after" Map::heightAt four points to a metre, as UTerrainSubsystem draws it near the camera. TEXTURES holds the
Poly Haven maps forest_leaves_02 and rocky_terrain_02 (_diff, _nor_gl, _rough, 2k jpg)."""
import json
import math
import os
import sys

import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:]
path, textures, out = args[:3]
eye, look = ([float(v) for v in a.split(",")] for a in args[3:5])
with open(path, encoding="utf-8") as f:
    data = json.load(f)
g = data["ground"]
ox, oy = (q + 0.5 - k for q, k in zip(data["hole"], (g["x"], g["y"])))
W, H, SIDE = g["w"], g["h"], g["w"] * 4 + 1
fine = lambda x, y: g["fine"][min(max(round(y * 4), 0), H * 4) * SIDE + min(max(round(x * 4), 0), W * 4)]

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene


def picture(nodes, name, colour):
    n = nodes.new("ShaderNodeTexImage")
    n.image = bpy.data.images.load(os.path.join(textures, name))
    n.image.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    if colour:
        n.projection, n.projection_blend = "BOX", 0.3
    return n


def soil():
    """Leaf litter on the level, stony ground where it is steep, as the terrain material mixes them."""
    m = bpy.data.materials.new("soil")
    m.use_nodes = True
    nodes, links = m.node_tree.nodes, m.node_tree.links
    shader = nodes["Principled BSDF"]
    where = nodes.new("ShaderNodeNewGeometry")
    scale = nodes.new("ShaderNodeVectorMath")
    scale.operation = "SCALE"
    scale.inputs["Scale"].default_value = 0.45
    links.new(where.outputs["Position"], scale.inputs[0])
    axes = nodes.new("ShaderNodeSeparateXYZ")
    links.new(where.outputs["Normal"], axes.inputs[0])
    steep = nodes.new("ShaderNodeMapRange")
    for k, v in (("From Min", 0.86), ("From Max", 0.66)):
        steep.inputs[k].default_value = v
    links.new(axes.outputs["Z"], steep.inputs["Value"])
    mixed = []
    for kind, colour in (("diff", True), ("rough", False), ("nor_gl", False)):
        pair = [picture(nodes, f"{t}_{kind}.jpg", colour) for t in ("forest_leaves_02", "rocky_terrain_02")]
        for p in pair:
            links.new(scale.outputs[0], p.inputs["Vector"])
        mix = nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        links.new(steep.outputs[0], mix.inputs["Factor"])
        links.new(pair[0].outputs[0], mix.inputs["A"])
        links.new(pair[1].outputs[0], mix.inputs["B"])
        mixed.append(mix.outputs["Result"])
    patches = nodes.new("ShaderNodeTexNoise")  # wide lighter and darker patches, so that the tiles don't show
    patches.inputs["Scale"].default_value, patches.inputs["Detail"].default_value = 0.35, 5
    tone = nodes.new("ShaderNodeMapRange")
    for k, v in (("From Min", 0.3), ("From Max", 0.7), ("To Min", 0.55), ("To Max", 1.5)):
        tone.inputs[k].default_value = v
    links.new(where.outputs["Position"], patches.inputs["Vector"])
    links.new(patches.outputs[0], tone.inputs["Value"])
    toned = nodes.new("ShaderNodeVectorMath")
    toned.operation = "SCALE"
    links.new(mixed[0], toned.inputs[0])
    links.new(tone.outputs[0], toned.inputs["Scale"])
    links.new(toned.outputs[0], shader.inputs["Base Color"])
    links.new(mixed[1], shader.inputs["Roughness"])
    bump = nodes.new("ShaderNodeNormalMap")
    bump.uv_map = "uv"
    links.new(mixed[2], bump.inputs["Color"])
    links.new(bump.outputs[0], shader.inputs["Normal"])
    return m


def ground(name, split, z, material):
    side = W * split + 1
    vs = [(x / split - ox, y / split - oy, z(x, y)) for y in range(H * split + 1) for x in range(side)]
    fs = []
    for y in range(H * split):
        for x in range(W * split):
            if g["rock"][(y // split) * W + x // split] >= 0.0:
                i = y * side + x
                fs += [(i, i + 1, i + side), (i + 1, i + side + 1, i + side)]  # the game's diagonal
    me = bpy.data.meshes.new(name)
    me.from_pydata(vs, [], fs)
    me.polygons.foreach_set("use_smooth", [True] * len(fs))
    uv = me.uv_layers.new(name="uv")
    for loop in me.loops:
        co = me.vertices[loop.vertex_index].co
        uv.data[loop.index].uv = (co.x * 0.45, co.y * 0.45)
    me.materials.append(material)
    o = bpy.data.objects.new(name, me)
    scene.collection.objects.link(o)
    return o


stuff = soil()
before = ground("before", 1, lambda x, y: g["z"][y * (W + 1) + x], stuff)
after = ground("after", 4, lambda x, y: g["fine"][y * SIDE + x], stuff)
dark = bpy.data.materials.new("dark")
dark.use_nodes = True
dark.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.02, 0.017, 0.014, 1)
lid = data["lid"]
lv = [(lid[k] - data["hole"][0] - 0.5, lid[k + 1] - data["hole"][1] - 0.5, lid[k + 2]) for k in range(0, len(lid), 3)]
me = bpy.data.meshes.new("lid")
me.from_pydata(lv, [], [(k, k + 1, k + 2) for k in range(0, len(lv), 3)])
me.materials.append(stuff)
scene.collection.objects.link(bpy.data.objects.new("lid", me))
if len(args) > 6:
    x, y = (float(v) for v in args[6].split(","))
    had = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=args[5])
    for o in set(bpy.data.objects) - had:
        if o.parent is None:
            o.location += Vector((x, y, fine(x + ox, y + oy)))

place = lambda p: Vector((p[0], p[1], fine(p[0] + ox, p[1] + oy) + p[2]))
camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
scene.collection.objects.link(camera)
scene.camera = camera
camera.data.lens = 28
camera.location = place(eye)
camera.rotation_euler = (place(look) - camera.location).to_track_quat("-Z", "Y").to_euler()
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
sun.data.energy, sun.data.angle, sun.data.color = 4.0, 0.01, (1.0, 0.93, 0.82)
sun.rotation_euler = (math.radians(58), 0, math.radians(float(os.environ.get("SUN", "115"))))
scene.collection.objects.link(sun)
scene.world = bpy.data.worlds.new("sky")
scene.world.use_nodes = True
scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.68, 0.85, 1)
scene.world.node_tree.nodes["Background"].inputs[1].default_value = 1.1
scene.render.engine = "CYCLES"
scene.cycles.samples = int(os.environ.get("SAMPLES", "24"))
scene.cycles.use_denoising = True
scene.view_settings.view_transform = "AgX"
scene.view_settings.look = "AgX - Punchy"
scene.view_settings.exposure = 0.7
scene.render.resolution_x, scene.render.resolution_y = 1280, 600
scene.render.image_settings.file_format = "JPEG"
for shown, hidden in ((before, after), (after, before)):
    shown.hide_render, hidden.hide_render = False, True
    scene.render.filepath = f"{out}_{shown.name}.jpg"
    bpy.ops.render.render(write_still=True)
