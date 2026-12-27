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
SLOTS = {2: ("roof_timber", 0.7), 3: ("roof_timber", 0.5), 4: ("Corrugated", 0.5), 5: ("Render", 0.5), 6: ("Steel", 0.7)}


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
            elif kind == "orm":
                parts = nodes.new("ShaderNodeSeparateColor")
                links.new(img.outputs[0], parts.inputs[0])
                links.new(parts.outputs[1], bsdf.inputs["Roughness"]), links.new(parts.outputs[2], bsdf.inputs["Metallic"])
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
    with open(os.path.join(ROOT, "data", "defs", "Things", "FrontierTropical.json")) as f:
        defs = {d["defName"]: d for d in json.load(f)}

    def model(name):
        if name in models:
            return models[name]
        path = os.path.join(a.pieces, name.replace("RailLow", "Rail") + ".glb")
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
            if "cutAbove" in prep.get(name, {}):
                for data, m in found:
                    bm = bmesh.new()
                    bm.from_mesh(data)
                    bmesh.ops.delete(bm, geom=[f for f in bm.faces if all((m @ v.co).z >= prep[name]["cutAbove"] for v in f.verts)], context="FACES")
                    bm.to_mesh(data)
                    bm.free()
            mount = prep.get(name, {}).get("mount")
            if mount and found:
                pts = [m @ Vector(c) for d, m in found for c in [v.co for v in d.vertices]]
                low, high = [min(p[k] for p in pts) for k in range(3)], [max(p[k] for p in pts) for k in range(3)]
                dy = mount["backY"] - high[1] if "backY" in mount else -(low[1] + high[1]) / 2
                dz = 0.0 if mount.get("keepZ") else mount["topZ"] - high[2] if "topZ" in mount else mount.get("bottomZ", 0.0) - low[2]
                move = Matrix.Translation((-(low[0] + high[0]) / 2, dy, dz))
                found = [(d, move @ m) for d, m in found]
            models[name] = found
            for data, _ in found:
                for mat in data.materials:
                    if mat and mat.name.startswith("FT_Glass"):     # plain window glass (install_pieces.picture)
                        mat.node_tree.links.clear()
                        glass = mat.node_tree.nodes.new("ShaderNodeBsdfPrincipled")
                        for k, v in (("Base Color", (0.42, 0.45, 0.45, 1)), ("Roughness", 0.06), ("Alpha", 0.3)):
                            glass.inputs[k].default_value = v
                        end = next(n for n in mat.node_tree.nodes if n.type == "OUTPUT_MATERIAL")
                        mat.node_tree.links.new(glass.outputs[0], end.inputs[0])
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

    laid = {}

    def finish(slot, data):
        """The mesh's material, or what the def's finish lays in its place (visual.finish: tools/presets/finishes.py)."""
        base = re.sub(r"\.\d+$", "", data.name)
        path = slot.get(base)
        if not path:
            return data
        made = path.rsplit(".", 1)[-1].removeprefix("MI_")
        if made not in laid:
            stem = os.path.join(pictures, "T_" + made)
            laid[made] = surface(made, {"color": stem + "_BaseColor.png", "normal": stem + "_Normal.png", "orm": stem + "_ORM.png"})
        return laid[made]

    def put(name, place, level=0):
        look = defs.get(name, {}).get("visual", {}).get("finish")
        whole, name = name, defs[name]["parent"] if look is not None else name
        if "_RailLow" in defs.get(whole, {}).get("visual", {}).get("mesh", ""):
            name = "FT_W_RailLow"
        name = name.removesuffix("_Flat")  # on a flat roof the same model
        got = model(name)
        if got and level:
            got = upstairs(name)
        if got and look:
            key = (whole, bool(level))
            if key not in models:
                models[key] = []
                for data, m in got:
                    data = data.copy()
                    for i, mat in enumerate(data.materials):
                        if mat:
                            data.materials[i] = finish(look, mat)
                    models[key].append((data, m))
            got = models[key]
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

    # The roof's sheet and gables follow the walls under it, as in the game.
    walls = [defs[t["def"]]["visual"] for t in doc["things"] if "roofSheet" in defs.get(t["def"], {}).get("visual", {})]
    sheet = walls[0]["roofSheet"] if walls else ""
    side = next((v["finish"]["FT_Render"].rsplit(".", 1)[-1].replace("MI_", "T_") for v in walls if "FT_Render" in v["finish"]), "")
    mats = {}
    for r in doc["roofs"]:
        if a.no_roof or r["level"] > a.top + 1:
            continue
        name, repeat = SLOTS.get(r["slot"], ("Steel", 0.7))
        if r["slot"] in (2, 3) or r["slot"] == 4 and sheet:
            name, repeat = (sheet, 0.5) if r["slot"] == 4 else SLOTS[r["slot"]]
            if name not in mats:
                stem = os.path.join(pictures, name)
                mats[name] = surface(name, {"color": stem + "_color.jpg", "normal": stem + "_normal.jpg", "rough": stem + "_rough.jpg"}, 0.0, repeat)
        elif r["slot"] == 5 and side:
            name, repeat = side, 0.25
            if name not in mats:
                stem = os.path.join(pictures, name)
                mats[name] = surface(name, {"color": stem + "_BaseColor.png", "normal": stem + "_Normal.png", "orm": stem + "_ORM.png"}, 0.0, repeat)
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
        cloth = bpy.data.materials.new("Cloth")
        cloth.use_nodes = True
        cloth.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.09, 0.08, 0.07, 1)
        cloth.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.9
        foot = min(verts, key=lambda p: (p.x - px) ** 2 + (p.y - py) ** 2).z
        for x0, z0, x1, z1, thick in ((-0.09, 0.0, -0.09, 0.82, 0.075), (0.09, 0.0, 0.09, 0.82, 0.075), (0.0, 0.85, 0.0, 1.38, 0.15), (-0.17, 1.38, 0.17, 1.38, 0.075),
                                      (-0.24, 1.36, -0.29, 0.8, 0.048), (0.24, 1.36, 0.29, 0.8, 0.048), (0.0, 1.4, 0.0, 1.53, 0.055), (0.0, 1.6, 0.0, 1.66, 0.095)):
            one, two = Vector((px + x0, py, foot + z0)), Vector((px + x1, py, foot + z1))      # a limb: a rod with round ends
            for at in (one, two):
                bpy.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=10, radius=thick, location=at)
                bpy.context.object.data.materials.append(cloth)
            bpy.ops.mesh.primitive_cylinder_add(vertices=16, radius=thick, depth=(two - one).length, location=(one + two) / 2,
                                                rotation=(two - one).to_track_quat("Z", "Y").to_euler())
            bpy.context.object.data.materials.append(cloth)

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
