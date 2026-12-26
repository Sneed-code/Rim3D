"""Factory-empty round trip of the new GLB. Run with -- A, B, or C."""

import bpy, sys, os, json, resource
from mathutils import Vector
from pathlib import Path
from math import *

phase = sys.argv[-1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=os.path.abspath("pieces/TC_Cooling.glb"), merge_vertices=False)
cell = bpy.data.objects["TC_Cooling"]
meta = json.load(open("pieces.json"))[0]
assert (cell.matrix_world.translation - Vector(meta["pivot"])).length < 1e-5
assert len(cell.data.polygons) == meta["tris"] and len(cell.data.materials) == 2
assert cell.data.uv_layers and len(cell.data.color_attributes) == 2
assert len([i for i in bpy.data.images if i.size[0] == 2048]) >= 6
for mat in cell.data.materials:
    t = mat.node_tree
    bs = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")
    assert all(bs.inputs[k].links for k in ["Base Color", "Normal", "Roughness", "Metallic"])
print("Re-imported cooling cell", cell.dimensions, len(cell.data.vertices), len(cell.data.polygons), flush=True)
S = bpy.context.scene
S.render.engine = "CYCLES"
S.cycles.device = "CPU"
S.cycles.max_bounces = 3
S.cycles.samples = 8 if phase == "C" else 6
S.cycles.use_denoising = True
S.render.use_persistent_data = True
S.view_settings.view_transform = "AgX"
S.view_settings.look = "AgX - Medium High Contrast"
S.render.image_settings.file_format = "PNG"
bpy.ops.mesh.primitive_plane_add(size=350, location=(0, 0, -0.002))
base = bpy.data.materials.new("Raised slab")
base.use_nodes = True
t = base.node_tree
bs = t.nodes.get("Principled BSDF")
tex = t.nodes.new("ShaderNodeTexImage")
tex.image = bpy.data.images.load("/work/scans/polyhaven/concrete_panels/concrete_panels_diff_2k.jpg")
uv = t.nodes.new("ShaderNodeVectorMath")
uv.operation = "SCALE"
uv.inputs["Scale"].default_value = 0.5
t.links.new(t.nodes.new("ShaderNodeTexCoord").outputs["Object"], uv.inputs[0])
t.links.new(uv.outputs[0], tex.inputs[0])
t.links.new(tex.outputs[0], bs.inputs[0])
bpy.context.object.data.materials.append(base)
bpy.ops.object.camera_add()
cam = S.camera = bpy.context.object
cam.data.clip_end = 3000
bpy.ops.object.light_add(type="SUN")
sun = bpy.context.object
world = S.world = bpy.data.worlds.new("Haze")
world.use_nodes = True
sky = world.node_tree.nodes.get("Background")


def render(view, pos, target, lens, size, lighting):
    cam.location = pos
    cam.rotation_euler = (Vector(target) - cam.location).to_track_quat("-Z", "Y").to_euler()
    cam.data.lens = lens
    S.render.resolution_x = size
    S.render.resolution_y = round(size * 9 / 16)
    power, tint, angle, ambient, dir = {
        "day": (5, (1, 0.9, 0.76), 0.018, (0.48, 0.65, 0.98), (-0.45, -0.6, 1.7)),
        "soft": (0.58, (1, 0.95, 0.91), 0.7, (0.77, 0.84, 0.93), (-1, -1, 0.8)),
        "dusk": (5, (1, 0.46, 0.18), 0.04, (0.16, 0.25, 0.49), (-1, -0.27, 0.19)),
    }[lighting]
    sun.data.energy = power
    sun.data.angle = angle
    sun.data.color = tint
    sun.rotation_euler = (-Vector(dir)).to_track_quat("-Z", "Y").to_euler()
    sky.inputs[0].default_value = (*ambient, 1)
    path = Path(
        "inspection" if phase == "C" else "build", view + "_" + (lighting if phase == "C" else phase) + ".png"
    )
    S.render.filepath = str(path.resolve())
    if not path.exists():
        bpy.ops.render.render(write_still=True)


for light in (["day", "soft", "dusk"] if phase == "C" else ["day" if phase == "A" else "soft"]):
    render("cell", (19, -36, 17), (0, 0, 15.7), 18, 800 if phase == "C" else 640, light)
if phase == "C":
    render("intake", (-1.5, -15.84, 1.75), (1.1, -9.24, 2.63), 43, 1600, "day")
    render("lip", (-3.1, -10.65, 33.55), (-0.82, -6.14, 32.18), 46, 1600, "dusk")
print("Peak KiB", resource.getrusage(resource.RUSAGE_SELF).ru_maxrss)
