"""Preview a coast (docs/design/coast-farms.md) in Blender, from simrun's --dress-json export.

  build/simrun --seed 42 --size 1024 --days 0 --coast 0 --dress-json coast.json --region 700,380,324,260
  blender -b --python tools/terrain_preview/coast_preview.py -- coast.json out.jpg [--props DIR] [--view low|high]

Ground coloured by terrain (sand, rough stone, soil, rock), water as a clear blue sheet at the water table with the
bed showing through, the dressing pieces as their Poly Haven models where DIR/<id>/<id>.gltf exists (else proxies).
"""
import json
import math
import os
import sys

import bpy
import mathutils

KIND_SOURCE = {"Coast_Rocks_03": "coast_rocks_03", "Coast_Rocks_05": "coast_rocks_05", "Coast_Shelf_A": "coast_land_rocks_02",
               "Coast_Shelf_B": "coast_land_rocks_03", "Coast_Shelf_C": "coast_land_rocks_04", "Sand_Rocks_A": "sand_rocks_small_01",
               "Lambis_Shell": "lambis_shell", "Washed_Crate": "wooden_crate_02"}
# Terrain enum: Water, Sand, Soil, Rock, RoughStone, Air, UpperFloor, ShallowWater, Marsh, Mud
COLOURS = {0: (0.3, 0.25, 0.16), 1: (0.48, 0.39, 0.24), 2: (0.07, 0.11, 0.035), 3: (0.14, 0.13, 0.12), 4: (0.2, 0.19, 0.17),
           7: (0.42, 0.35, 0.22), 8: (0.06, 0.08, 0.03), 9: (0.12, 0.09, 0.05)}


def material(name, colour, rough=0.8, alpha=1.0, transmission=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*colour, 1)
    b.inputs["Roughness"].default_value = rough
    if transmission:
        b.inputs["Transmission Weight"].default_value = transmission
        b.inputs["IOR"].default_value = 1.33
    return m


def ground_mesh(d):
    w, h, cells = d["w"], d["h"], d["cells"]
    verts, faces, cols = [], [], []
    for j in range(h):
        for i in range(w):
            c = cells[j * w + i]
            verts.append((i, j, c[1] if c[2] == 3 else c[0]))
    for j in range(h - 1):
        for i in range(w - 1):
            a = j * w + i
            faces.append((a, a + 1, a + w + 1, a + w))
            cols.append(COLOURS.get(cells[a][2], (0.3, 0.3, 0.3)))
    me = bpy.data.meshes.new("ground")
    me.from_pydata(verts, [], faces)
    attr = me.color_attributes.new("col", 'FLOAT_COLOR', 'FACE')
    for k, c in enumerate(cols):
        attr.data[k].color = (*c, 1)
    ob = bpy.data.objects.new("ground", me)
    bpy.context.scene.collection.objects.link(ob)
    m = bpy.data.materials.new("groundMat")
    m.use_nodes = True
    nt = m.node_tree
    attr_node = nt.nodes.new("ShaderNodeAttribute")
    attr_node.attribute_name = "col"
    nt.links.new(attr_node.outputs["Color"], nt.nodes["Principled BSDF"].inputs["Base Color"])
    nt.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.9
    me.materials.append(m)
    return ob


def load_models(folder, names):
    models = {}
    for kind, src in KIND_SOURCE.items():
        path = os.path.join(folder or "", src, f"{src}.gltf")
        if kind not in names or not folder or not os.path.exists(path):
            continue
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=path)
        objs = [o for o in bpy.data.objects if o not in before and o.type == 'MESH']
        for o in objs:
            o.data.transform(o.matrix_world)
            o.matrix_world = mathutils.Matrix()
        bpy.ops.object.select_all(action='DESELECT')
        for o in objs:
            o.select_set(True)
        bpy.context.view_layer.objects.active = objs[0]
        if len(objs) > 1:
            bpy.ops.object.join()
        ob = bpy.context.view_layer.objects.active
        # As codex_prep does: footprint middle at x = y = 0, bottom at z = 0.
        lo = [min(v.co[k] for v in ob.data.vertices) for k in range(3)]
        hi = [max(v.co[k] for v in ob.data.vertices) for k in range(3)]
        ob.data.transform(mathutils.Matrix.Translation((-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, -lo[2])))
        ob.hide_render = True
        ob.hide_viewport = True
        models[kind] = ob.data
    return models


def main():
    argv = sys.argv[sys.argv.index("--") + 1:]
    src, out = argv[0], argv[1]
    props = argv[argv.index("--props") + 1] if "--props" in argv else None
    view = argv[argv.index("--view") + 1] if "--view" in argv else "low"
    bpy.ops.wm.read_factory_settings(use_empty=True)
    d = json.load(open(src))
    ground_mesh(d)
    names = d["names"]
    models = load_models(props, set(names[p[0]] for p in d["pieces"]))
    proxy_rock = bpy.data.meshes.new("proxyRock")
    bm_ob = None
    import bmesh
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=1, radius=0.5)
    for v in bm.verts:
        v.co.z = max(0.0, v.co.z + 0.5) * 0.6
    bm.to_mesh(proxy_rock)
    wood = material("wood", (0.45, 0.36, 0.25))
    stone = material("stone", (0.45, 0.43, 0.4))
    proxy_rock.materials.append(stone)
    for p in d["pieces"]:
        kind = names[p[0]]
        x, y, z, yaw, sx, sy, sz = p[6] - d["x"], p[7] - d["y"], p[8], p[9], p[10], p[11], p[12]
        me = models.get(kind)
        if me is None:
            if kind.startswith("Driftwood"):
                me = bpy.data.meshes.get("proxyLog")
                if me is None:
                    bm = bmesh.new()
                    bmesh.ops.create_cube(bm, size=1.0)
                    bmesh.ops.scale(bm, vec=(1.2, 0.18, 0.18), verts=bm.verts)
                    bmesh.ops.translate(bm, vec=(0, 0, 0.09), verts=bm.verts)
                    me = bpy.data.meshes.new("proxyLog")
                    bm.to_mesh(me)
                    me.materials.append(wood)
                sx = sy = sz = sx * 0.5
            else:
                me = proxy_rock
                sx, sy, sz = sx * 0.2, sy * 0.2, sz * 0.2
        ob = bpy.data.objects.new(kind, me)
        ob.location = (x, y, z)
        ob.rotation_euler = (math.radians(p[13]), 0, math.radians(yaw))
        ob.scale = (-sx if p[1] & 1 else sx, sy, sz)
        bpy.context.scene.collection.objects.link(ob)
    # Water: a thin clear sheet at the table.
    bpy.ops.mesh.primitive_plane_add(size=1, location=(d["w"] / 2, d["h"] / 2, d["table"]))
    water = bpy.context.active_object
    water.scale = (d["w"], d["h"], 1)
    wm = bpy.data.materials.new("water")
    wm.use_nodes = True
    nt = wm.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.1, 0.45, 0.5, 1)
    b.inputs["Roughness"].default_value = 0.04
    b.inputs["Transmission Weight"].default_value = 0.92
    b.inputs["IOR"].default_value = 1.33
    water.data.materials.append(wm)
    # Sun, sky, camera.
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", 'SUN'))
    sun.data.energy = 2.6
    sun.rotation_euler = (math.radians(40), math.radians(15), math.radians(200))
    bpy.context.scene.collection.objects.link(sun)
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.55, 0.7, 0.9, 1)
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.45
    bpy.context.scene.world = world
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    bpy.context.scene.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    cx, cy = d["w"] * 0.5, d["h"] * 0.5
    if view == "high":
        cam.location = (cx - d["w"] * 0.55, cy, d["table"] + d["w"] * 0.6)
        target = mathutils.Vector((cx + d["w"] * 0.05, cy, d["table"]))
        cam.data.lens = 26
    else:
        cam.location = (cx - d["w"] * 0.25, cy - d["h"] * 0.45, d["table"] + 5)
        target = mathutils.Vector((cx + d["w"] * 0.05, cy, d["table"] - 1))
        cam.data.lens = 24
    cam.rotation_euler = (target - cam.location).to_track_quat('-Z', 'Y').to_euler()
    cam.data.clip_end = 3000
    s = bpy.context.scene
    s.render.engine = 'CYCLES'
    s.cycles.samples = 32
    s.cycles.use_denoising = True
    s.render.resolution_x, s.render.resolution_y = 1280, 720
    s.render.image_settings.file_format = 'JPEG'
    s.render.filepath = out
    bpy.ops.render.render(write_still=True)


main()
