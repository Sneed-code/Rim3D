"""Pictures of the gliders to judge them by: blender -b --python tools/gliders/look.py -- <folder of GLBs> <sky.hdr or -> <out.png> <view> [name...]

Views: fly (the whole thing from below, 10 m), near (2 m off, at the hands), packed (on the ground), far.
"""
import math
import sys

import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:]
folder, sky, out, view = args[:4]
name = args[4]
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.samples = 24
scene.cycles.use_denoising = True
scene.render.resolution_x, scene.render.resolution_y = 1100, 800
scene.view_settings.view_transform = "AgX"
world = bpy.data.worlds.new("w")
scene.world = world
world.use_nodes = True
bg = world.node_tree.nodes["Background"]
if sky != "-":
    env = world.node_tree.nodes.new("ShaderNodeTexEnvironment")
    env.image = bpy.data.images.load(sky)
    world.node_tree.links.new(env.outputs[0], bg.inputs[0])
else:
    bg.inputs[0].default_value = (0.35, 0.5, 0.75, 1)
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
sun.data.energy, sun.data.angle = 3.5, 0.01
sun.rotation_euler = (math.radians(38), math.radians(20), math.radians(-30))
scene.collection.objects.link(sun)
for part in (("",) if view == "packed" else ("_Sail", "_Frame")):
    bpy.ops.import_scene.gltf(filepath=f"{folder}/{name}{part}.glb")
if view != "packed":  # daylight comes through cloth
    for mat in bpy.data.materials:
        if mat.name.split(".")[0] in ("GL_ClothSail", "GL_ScrapSail", "GL_DeltaSail", "GL_WingCanopy", "GL_RoundCanopy"):
            nt = mat.node_tree
            b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
            tr = nt.nodes.new("ShaderNodeBsdfTranslucent")
            link = b.inputs["Base Color"].links
            if link:
                nt.links.new(link[0].from_socket, tr.inputs[0])
            mix = nt.nodes.new("ShaderNodeMixShader")
            mix.inputs[0].default_value = 0.35
            o = next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL")
            nt.links.new(b.outputs[0], mix.inputs[1])
            nt.links.new(tr.outputs[0], mix.inputs[2])
            nt.links.new(mix.outputs[0], o.inputs[0])
high = {"Glider_Cloth": 0.4, "Glider_Patched": 0.4, "Glider_Delta": 0.4, "Glider_Canopy": 2.0, "Parachute_Round": 3.0}[name]
if view == "fly":
    d = {"Glider_Cloth": 5.6, "Glider_Patched": 5.6, "Glider_Delta": 8.5}.get(name, 11.0)
    at, eye = Vector((0, 0, high * 0.85)), Vector((d * 0.42, -d * 0.75, high * 0.85 - d * 0.42))
    lens = 42
elif view == "near":
    at, eye = Vector((0.05, 0, 0.16 if high < 1 else 0.3)), Vector((0.95, -1.5, -0.35))
    lens = 40
elif view == "top":
    at, eye = Vector((0, 0, high * 1.1)), Vector((-4.5, 5, high * 1.1 + 5.5))
    lens = 38
else:
    at, eye = Vector((0, 0, 0.1)), Vector((0.55, -1.15, 0.7))
    lens = 42
    bpy.ops.mesh.primitive_plane_add(size=20)
    g = bpy.data.materials.new("ground")
    g.use_nodes = True
    g.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.16, 0.14, 0.11, 1)
    bpy.context.object.data.materials.append(g)
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
cam.data.lens = lens
cam.location = eye
cam.rotation_euler = (at - eye).to_track_quat("-Z", "Y").to_euler()
scene.collection.objects.link(cam)
scene.camera = cam
scene.render.filepath = out
bpy.ops.render.render(write_still=True)
