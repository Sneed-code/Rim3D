"""Draws a building that built.cpp wrote out (the game's own places, floors and roof triangles) in Blender.

    blender -b --factory-startup -P tools/presets/look/draw.py -- BUILT.json PIECES_DIR OUT.jpg --cam x,y,z --look x,y,z
        [--lens 35 --size 1600x900 --samples 32] [--no-roof] [--top 0] [--person x,y]

Camera places are from the building's middle: x east, y north, z above the ground. PIECES_DIR holds <Piece>.glb and has
textures/ beside it. --top leaves out every storey above that one. --person stands a 1.75 m figure there for size.
"""
import argparse
import json
import math
import os
import re
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
SLOTS = {2: ("FT_Teak", 0.7), 3: ("FT_Teak", 0.5), 4: ("Corrugated", 0.5), 5: ("Render", 0.5), 6: ("Steel", 0.7)}


def vec(t):
    return Vector([float(v) for v in t.split(",")])


def surface(name, files, metal=0.0, repeat=1.0):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    bsdf, uv, mp = nodes["Principled BSDF"], nodes.new("ShaderNodeUVMap"), nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (repeat, repeat, 1)
    links.new(uv.outputs[0], mp.inputs[0])
    bsdf.inputs["Metallic"].default_value, bsdf.inputs["Roughness"].default_value = metal, 0.7
    for kind, path in files.items():
        if not path or not os.path.exists(path):
            print("NO PICTURE", name, path)
            continue
        img = nodes.new("ShaderNodeTexImage")
        img.image = bpy.data.images.load(path)
        links.new(mp.outputs[0], img.inputs[0])
        if kind == "color":
            links.new(img.outputs[0], bsdf.inputs["Base Color"])
        else:
            img.image.colorspace_settings.name = "Non-Color"
            if kind == "normal":
                bump = nodes.new("ShaderNodeNormalMap")
                links.new(img.outputs[0], bump.inputs["Color"]), links.new(bump.outputs[0], bsdf.inputs["Normal"])
            else:
                links.new(img.outputs[0], bsdf.inputs["Roughness"])
    return mat


def mesh_of(name, verts, uvs, faces, mat):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    layer = me.uv_layers.new(name="UV")
    for loop in me.loops:
        layer.data[loop.index].uv = uvs[loop.vertex_index]
    me.materials.append(mat)
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    return o


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("built"), ap.add_argument("pieces"), ap.add_argument("out")
    ap.add_argument("--cam", required=True), ap.add_argument("--look", required=True), ap.add_argument("--lens", type=float, default=35)
    ap.add_argument("--size", default="1600x900"), ap.add_argument("--samples", type=int, default=32)
    ap.add_argument("--no-roof", action="store_true"), ap.add_argument("--top", type=int, default=9), ap.add_argument("--person", default="")
    a = ap.parse_args(sys.argv[sys.argv.index("--") + 1:])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    doc = json.load(open(a.built))
    prep = json.load(open(os.path.join(ROOT, "assets", "codex_art.json")))["prep"]
    pictures = os.path.join(os.path.dirname(os.path.abspath(a.pieces.rstrip("/"))), "textures")
    spots = [t["at"] for t in doc["things"]]
    midx, midy = [(min(s[k] for s in spots) + max(s[k] for s in spots)) / 2 for k in (0, 1)]
    zero = min(s[2] for s in spots)

    def here(x, y, z):  # the game's y grows south
        return Vector((x - midx, midy - y, z - zero))

    models, missing = {}, {}

    def model(name):
        if name in models:
            return models[name]
        path = os.path.join(a.pieces, name + ".glb")
        models[name] = None
        if os.path.exists(path):
            before = set(bpy.data.objects)
            bpy.ops.import_scene.gltf(filepath=path)
            bpy.context.view_layer.update()
            new = [o for o in bpy.data.objects if o not in before]
            found = []
            for o in new:
                up = o
                while up and not re.search(r"__(Frame|C\d+)", up.name):  # the frame as built and the pieces it breaks into
                    up = up.parent
                if o.type == "MESH" and not up:
                    found.append((o.data, o.matrix_world.copy()))
            for o in new:
                bpy.data.objects.remove(o)
            mount = prep.get(name, {}).get("mount")
            if mount and found:
                pts = [m @ Vector(c) for d, m in found for c in [v.co for v in d.vertices]]
                low, high = [min(p[k] for p in pts) for k in range(3)], [max(p[k] for p in pts) for k in range(3)]
                dy = mount["backY"] - high[1] if "backY" in mount else -(low[1] + high[1]) / 2
                dz = 0.0 if mount.get("keepZ") else mount["topZ"] - high[2] if "topZ" in mount else mount.get("bottomZ", 0.0) - low[2]
                move = Matrix.Translation((-(low[0] + high[0]) / 2, dy, dz))
                found = [(d, move @ m) for d, m in found]
            models[name] = found
        return models[name]

    def upstairs(name):
        """The model without its band under the floor, which the game draws on the ground storey only (visual.footMesh)."""
        key = name + " upstairs"
        if key not in models:
            models[key] = models[name]
            if models[name] and "foot" in prep.get(name, {}):
                models[key] = []
                for data, m in models[name]:
                    bm = bmesh.new()
                    bm.from_mesh(data)
                    bmesh.ops.delete(bm, geom=[f for f in bm.faces if all((m @ v.co).z <= prep[name]["foot"] for v in f.verts)], context="FACES")
                    cut = data.copy()
                    bm.to_mesh(cut)
                    bm.free()
                    models[key].append((cut, m))
        return models[key]

    def put(name, place, level=0):
        name = name.removesuffix("_Flat")  # on a flat roof the same model
        got = model(name)
        if got and level:
            got = upstairs(name)
        if got is None:
            missing[name] = missing.get(name, 0) + 1
            return
        for data, m in got:
            o = bpy.data.objects.new("p", data)
            o.matrix_world = place @ m
            scene.collection.objects.link(o)

    for t in doc["things"]:
        if t["level"] > a.top or t["def"] == "FT_Roof" or (a.no_roof and t["def"].startswith("FT_RF_")):
            continue
        lean = Vector((-t["lean"][0], t["lean"][1], 1)).normalized()
        tilt = Vector((0, 0, 1)).rotation_difference(lean).to_matrix().to_4x4()
        put(t["def"], Matrix.Translation(here(*t["at"])) @ tilt @ Matrix.Rotation(-math.radians(t["yaw"]), 4, "Z"), t["level"])
    for u in doc["uppers"]:
        if u["level"] <= a.top and u["def"] != "UpperFloor":
            put(u["def"], Matrix.Translation(here(u["at"][0] + 0.5, u["at"][1] + 0.5, u["at"][2])))
    print("NO MODEL:", missing)

    floors = {}
    for f in doc["floors"]:
        floors.setdefault(f["def"], []).append(f["at"])
    for name, cells in floors.items():
        base = os.path.join(ROOT, "assets", "textures", "floors", name.lower())
        mat = surface(name, {"color": base + "_color.jpg", "normal": base + "_normal.jpg", "rough": base + "_rough.jpg"}, 0.0, 0.25)
        verts, uvs, faces = [], [], []
        for x, y, z in cells:
            n = len(verts)
            for dx, dy in ((0, 0), (0, 1), (1, 1), (1, 0)):
                verts.append(here(x + dx, y + dy, z + 0.004)), uvs.append((x + dx, -(y + dy)))
            faces.append((n, n + 1, n + 2, n + 3))
        mesh_of(name, verts, uvs, faces, mat)

    mats = {}
    for r in doc["roofs"]:
        if a.no_roof or r["level"] > a.top + 1:
            continue
        name, repeat = SLOTS.get(r["slot"], ("Steel", 0.7))
        if name not in mats:
            pick = [f for f in sorted(os.listdir(pictures)) if name.lower() in f.lower() and f.endswith("_BaseColor.png")]
            stem = os.path.join(pictures, pick[0][:-len("_BaseColor.png")]) if pick else ""
            print("ROOF PICTURE", name, stem)
            mats[name] = surface("Roof" + name, {"color": stem + "_BaseColor.png", "normal": stem + "_Normal.png"}, 0.0, repeat)
        v = r["v"]
        verts = [here(v[i], v[i + 1], v[i + 2]) for i in range(0, len(v), 5)]
        uvs = [(v[i + 3], v[i + 4]) for i in range(0, len(v), 5)]
        mesh_of("roof", verts, uvs, [tuple(r["i"][i:i + 3]) for i in range(0, len(r["i"]), 3)], mats[name])

    # Plain ground, on the sim's own heights, a little under the floors.
    w, h = doc["ground"][0], doc["ground"][1]
    g = doc["ground"][2:]
    ground = bpy.data.materials.new("Ground")
    ground.use_nodes = True
    ground.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.2, 0.185, 0.165, 1)
    ground.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.95
    verts = [here(x, y, g[y * w + x] - 0.03) for y in range(h) for x in range(w)]
    faces = [(y * w + x, (y + 1) * w + x, (y + 1) * w + x + 1, y * w + x + 1) for y in range(h - 1) for x in range(w - 1)]
    mesh_of("Ground", verts, [(0, 0)] * len(verts), faces, ground)
    edge = sorted(p.z for p in verts)[len(verts) // 2]
    mesh_of("Far", [Vector((x, y, edge - 0.05)) for x, y in ((-300, -300), (300, -300), (300, 300), (-300, 300))], [(0, 0)] * 4, [(0, 1, 2, 3)], ground)

    if a.person:
        px, py = [float(v) for v in a.person.split(",")]
        foot = min(verts, key=lambda p: (p.x - px) ** 2 + (p.y - py) ** 2).z
        for z, size in ((0.45, (0.16, 0.12, 0.45)), (1.12, (0.23, 0.14, 0.33)), (1.6, (0.1, 0.11, 0.14))):
            bpy.ops.mesh.primitive_uv_sphere_add(segments=24, ring_count=16, location=(px, py, foot + z))
            bpy.context.object.scale = size
            bpy.ops.object.shade_smooth()

    world = bpy.data.worlds.new("Sky")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.62, 0.7, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.8
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy, sun.data.angle = 3.2, 0.03
    sun.rotation_euler = (math.radians(48), 0, math.radians(-38))
    scene.collection.objects.link(sun)
    cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam"))
    cam.data.lens = a.lens
    cam.location = vec(a.cam)
    cam.rotation_euler = (vec(a.look) - vec(a.cam)).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(cam)
    scene.camera = cam
    scene.render.engine = "CYCLES"
    scene.cycles.samples, scene.cycles.use_denoising = a.samples, True
    scene.render.resolution_x, scene.render.resolution_y = [int(v) for v in a.size.split("x")]
    scene.view_settings.view_transform = "AgX"
    scene.render.image_settings.file_format = "JPEG"
    scene.render.filepath = os.path.abspath(a.out)
    bpy.ops.render.render(write_still=True)


main()
