"""Turn a rigged bird into a handful of still poses (docs/design/birds.md): one wingbeat and a few ways of sitting.

Birds are drawn as instances of these poses, so a flock costs no animation at all. Every kind in assets/bird_art.json:

  file       the model as downloaded (GLB)
  mesh       the object that is the bird
  lengthM    beak to tail, sitting: everything is scaled to it
  tris       about how many triangles a pose keeps
  back, head the start of the names of a bone in the back and of the head: they say where the bird is and which way it faces
  wingbeat   the first and last frame (30 a second) of one wingbeat; the last looks like the first
  flyPoses   how many poses it is cut into
  sitFrames  frames where it sits: the first looks straight on, the others glance aside

Writes assets/raw/birds/SM_Bird_<name>_Fly<nn>.glb and _Sit<n>.glb, feet at the origin, facing Blender's -Y. Flying poses
have the same origin, where the feet would be, so that landing doesn't jump. Only Fly00 carries the material.

  blender -b --factory-startup -P tools/animals/bird_prep.py -- [--sheet picture.png] [name ...]
"""
import json
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "assets", "raw", "birds")
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []


def bone(arm, start):
    return next(b for b in arm.pose.bones if b.name.startswith(start))


def pose_mesh(src, arm, kind, frame, name, place=None):
    """The skinned mesh as it is at the frame, facing -Y, its back's bone at the origin (or put where `place` says)."""
    scene = bpy.context.scene
    scene.frame_set(int(frame), subframe=frame - int(frame))
    graph = bpy.context.evaluated_depsgraph_get()
    done = src.evaluated_get(graph)
    mesh = bpy.data.meshes.new_from_object(done, preserve_all_data_layers=True, depsgraph=graph)
    mesh.name = name
    mesh.transform(done.matrix_world)
    mesh.transform(place or upright(arm, kind))
    return mesh


def upright(arm, kind):
    """Turns the bird, as it stands at this frame, to face -Y with its back's bone at the origin."""
    back = arm.matrix_world @ bone(arm, kind["back"]).head
    ahead = arm.matrix_world @ bone(arm, kind["head"]).head - back
    return Matrix.Rotation(-math.atan2(ahead.x, -ahead.y), 4, "Z") @ Matrix.Translation(-back)


def prepare(kind):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = 30
    bpy.ops.import_scene.gltf(filepath=os.path.join(ROOT, kind["file"]))
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    src = next(o for o in bpy.data.objects if o.type == "MESH" and o.name == kind["mesh"])
    faces = sum(len(p.vertices) - 2 for p in src.data.polygons)
    if faces > kind["tris"]:
        # Before the skeleton moves it, so that every pose has the very same triangles.
        thin = src.modifiers.new("thin", "DECIMATE")
        thin.ratio = kind["tris"] / faces
        src.modifiers.move(src.modifiers.find("thin"), 0)
    name = "SM_Bird_" + kind["name"]
    # Sitting, only the head turns: all are placed as the first.
    bpy.context.scene.frame_set(kind["sitFrames"][0])
    place = upright(arm, kind)
    sits = [pose_mesh(src, arm, kind, f, f"{name}_Sit{i}", place) for i, f in enumerate(kind["sitFrames"])]
    first, last = kind["wingbeat"]
    count = kind["flyPoses"]
    flies = [pose_mesh(src, arm, kind, first + (last - first) * i / count, f"{name}_Fly{i:02d}") for i in range(count)]
    ys = [v.co.y for v in sits[0].vertices]
    scale = kind["lengthM"] / (max(ys) - min(ys))
    feet = min(v.co.z for v in sits[0].vertices)
    for mesh in sits + flies:
        low = min(v.co.z for v in mesh.vertices) if mesh in sits else feet
        mesh.transform(Matrix.Scale(scale, 4) @ Matrix.Translation(Vector((0, 0, -low))))
    objects = []
    for mesh in flies + sits:
        thing = bpy.data.objects.new(mesh.name, mesh)
        bpy.context.scene.collection.objects.link(thing)
        objects.append(thing)
    os.makedirs(OUT, exist_ok=True)
    for i, thing in enumerate(objects):
        bpy.ops.object.select_all(action="DESELECT")
        thing.select_set(True)
        bpy.context.view_layer.objects.active = thing
        bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, thing.name + ".glb"), export_format="GLB", use_selection=True,
                                  export_animations=False, export_skins=False, export_morph=False, export_yup=True,
                                  export_unused_textures=False, export_materials="EXPORT" if i == 0 else "PLACEHOLDER")
    span = max(v.co.x for v in flies[4].vertices) - min(v.co.x for v in flies[4].vertices)
    print(f"bird_prep: {kind['name']}: {len(flies)} flying and {len(sits)} sitting poses, {len(flies[0].polygons)} faces each, "
          f"{max(v.co.z for v in sits[0].vertices):.2f} m tall, wings {span:.2f} m", flush=True)
    return objects


def sheet(objects, picture):
    """All poses in rows, for a look."""
    scene = bpy.context.scene
    for o in bpy.data.objects:
        o.hide_render = o not in objects
    for i, o in enumerate(objects):
        o.location = ((i % 6) * 0.95, 0, -(i // 6) * 0.95)
        o.rotation_euler = (0, 0, math.radians(-50))
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = 6.0
    cam.location = (2.4, -10, -0.75)
    cam.rotation_euler = (math.pi / 2, 0, 0)
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 4
    sun.rotation_euler = (0.7, 0.3, 0)
    for o in (cam, sun):
        scene.collection.objects.link(o)
    scene.camera = cam
    world = bpy.data.worlds.new("sky")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.5, 0.58, 0.66, 1)
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 24
    scene.view_settings.view_transform = "Standard"
    scene.render.resolution_x, scene.render.resolution_y = 1600, 900
    scene.render.filepath = picture
    bpy.ops.render.render(write_still=True)


def main():
    args = list(ARGS)
    picture = None
    if "--sheet" in args:
        at = args.index("--sheet")
        picture = os.path.abspath(args[at + 1])
        del args[at:at + 2]
    with open(os.path.join(ROOT, "assets", "bird_art.json"), encoding="utf-8") as f:
        kinds = json.load(f)["birds"]
    for kind in kinds:
        if args and kind["name"] not in args:
            continue
        if not os.path.exists(os.path.join(ROOT, kind["file"])):
            sys.exit(f"bird_prep: {kind['file']} is missing ({kind['credit']})")
        objects = prepare(kind)
        if picture:
            sheet(objects, picture)


main()
