"""Puts a building together in Blender from its layout and the finished pieces, for one look before the game has it.

    blender -b --factory-startup -P tools/presets/assemble.py -- LAYOUT.json PIECES_DIR OUT.jpg
        [--cam x,y,z --look x,y,z --lens 35 --size 1600x900 --samples 48] [--hide PIECE,...] [--no-level 1]
        [--cut "x0,y0,x1,y1"] [--store "Guns=a.glb,b.glb;Melee=c.glb"] [--share 0.6]

Pieces without a model are left out and listed. --cut leaves out walls and doors whose middle lies in that box, --store
puts models in the racks' slots by the game's own rule (StorePose.cpp), filling `share` of them.
"""
import argparse
import json
import math
import os
import random
import sys

import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from kit import KIT  # noqa: E402

SIDES = {"stand": (2, 1, 0), "hang": (2, 0, 1), "show": (0, 2, 1), "lie": (0, 1, 2)}


def vec(t):
    return Vector([float(v) for v in t.split(",")])


def load(path, keep=lambda name: True):
    """A model's kept meshes as (mesh, matrix), and its empties as {name: (place, size)}."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    bpy.context.view_layer.update()
    new = [o for o in bpy.data.objects if o not in before]
    meshes = [(o.data, o.matrix_world.copy()) for o in new if o.type == "MESH" and keep(o)]
    for data, _ in meshes:
        tint(data)
    for o in new:
        bpy.data.objects.remove(o)
    return meshes


def frame_of(o):
    while o:
        if "__Frame" in o.name:
            return True
        o = o.parent
    return False


def leaf_of(o):
    while o:
        if "_Leaf" in o.name:
            return True
        o = o.parent
    return False


def tint(mesh, done={}):
    """The pieces carry moss, rain and paint tone as vertex colour: the picture multiplies it in, as the game does."""
    if not mesh.color_attributes and not any(m and m.name.startswith("FT_N_Glass") for m in mesh.materials):
        return
    for mat in mesh.materials:
        if mat and mat.name.startswith("FT_N_Glass") and "clear" not in mat:   # as the game's own glass: clear, with a reflection
            nodes, links = mat.node_tree.nodes, mat.node_tree.links
            out = next(n for n in nodes if n.type == "OUTPUT_MATERIAL")
            mix, see, shine, edge = (nodes.new("ShaderNode" + k) for k in ("MixShader", "BsdfTransparent", "BsdfGlossy", "Fresnel"))
            see.inputs[0].default_value, shine.inputs["Roughness"].default_value, edge.inputs[0].default_value = (0.86, 0.91, 0.89, 1), 0.04, 1.9
            links.new(edge.outputs[0], mix.inputs[0]), links.new(see.outputs[0], mix.inputs[1]), links.new(shine.outputs[0], mix.inputs[2])
            links.new(mix.outputs[0], out.inputs["Surface"])
            mat["clear"] = 1
    if not mesh.color_attributes:
        return
    layer = mesh.color_attributes[0].name
    for k, mat in enumerate(mesh.materials):
        if mat is None or "clear" in mat:
            continue
        if (mat.name, layer) not in done:
            m = mat.copy()
            nodes, links = m.node_tree.nodes, m.node_tree.links
            if not any(n.type == "VERTEX_COLOR" for n in nodes):
                into = next(n for n in nodes if n.type == "BSDF_PRINCIPLED").inputs["Base Color"]
                mix, col = nodes.new("ShaderNodeMix"), nodes.new("ShaderNodeVertexColor")
                mix.data_type, mix.blend_type, col.layer_name = "RGBA", "MULTIPLY", layer
                mix.inputs[0].default_value = 1.0
                if into.links:
                    links.new(into.links[0].from_socket, mix.inputs[6])
                else:
                    mix.inputs[6].default_value = into.default_value
                links.new(col.outputs[0], mix.inputs[7]), links.new(mix.outputs[2], into)
            done[(mat.name, layer)] = m
        mesh.materials[k] = done[(mat.name, layer)]


def figure(x, y, z):
    """A plain grey person of 1.8 m, for size only."""
    mat = bpy.data.materials.new("Figure")
    mat.use_nodes = True
    mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.12, 0.14, 0.17, 1)
    for px, pz, sx, sy, sz in ((0, 1.68, 0.09, 0.1, 0.12), (0, 1.27, 0.19, 0.12, 0.3), (0, 0.98, 0.16, 0.12, 0.14), (-0.1, 0.5, 0.08, 0.09, 0.48),
                               (0.1, 0.5, 0.08, 0.09, 0.48), (-0.25, 1.13, 0.05, 0.06, 0.36), (0.25, 1.13, 0.05, 0.06, 0.36), (-0.1, 0.04, 0.05, 0.13, 0.04), (0.1, 0.04, 0.05, 0.13, 0.04)):
        bpy.ops.mesh.primitive_uv_sphere_add(segments=24, ring_count=16, location=(x + px, y, z + pz))
        bpy.context.object.scale = (sx, sy, sz)
        bpy.context.object.data.materials.append(mat)
        bpy.ops.object.shade_smooth()


def box_of(meshes):
    pts = [m @ v.co for d, m in meshes for v in d.vertices]
    return [min(p[a] for p in pts) for a in range(3)], [max(p[a] for p in pts) for a in range(3)]


def pose_matrix(pose, low, high, room):
    side = [high[a] - low[a] for a in range(3)]
    order = sorted(range(3), key=lambda a: -side[a])
    goes = [0, 1, 2]
    for k, a in enumerate(order):
        goes[a] = SIDES[pose][k]
    even = goes[1] == (goes[0] + 1) % 3
    sign = [-1.0 if (not even and a == order[2]) else 1.0 for a in range(3)]
    scale = min([1.0] + [room[goes[a]] / side[a] for a in range(3)])
    m = Matrix.Identity(4)
    for a in range(3):
        for s in range(3):
            m[s][a] = sign[a] * scale if s == goes[a] else 0.0
    for a in range(3):
        m[goes[a]][3] = -(low[a] + high[a]) / 2 * scale * sign[a] + (side[a] / 2 * scale if goes[a] == 2 else 0.0)
    return m


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("layout"), ap.add_argument("pieces"), ap.add_argument("out")
    ap.add_argument("--cam", default="0,-26,14"), ap.add_argument("--look", default="0,0,1"), ap.add_argument("--lens", type=float, default=35)
    ap.add_argument("--size", default="1600x900"), ap.add_argument("--samples", type=int, default=48)
    ap.add_argument("--hide", default=""), ap.add_argument("--no-level", type=int, default=99)
    ap.add_argument("--cut", default=""), ap.add_argument("--store", default=""), ap.add_argument("--share", type=float, default=0.6)
    ap.add_argument("--person", action="append", default=[], help="x,y,z of a grey 1.8 m figure"), ap.add_argument("--open", default="", help="doors whose leaf is left out")
    ap.add_argument("--exposure", type=float, default=0.0, help="stops brighter: 0.6 is plain midday")
    a = ap.parse_args(sys.argv[sys.argv.index("--") + 1:])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    layout = json.load(open(a.layout))
    hide = set(a.hide.split(","))
    cut = [float(v) for v in a.cut.split(",")] if a.cut else None
    dice = random.Random(7)
    sockets = {}
    for f in sorted(os.listdir(os.path.dirname(a.pieces.rstrip("/")))):
        if f.startswith("pieces_") and f.endswith(".json"):
            doc = json.load(open(os.path.join(os.path.dirname(a.pieces.rstrip("/")), f)))
            for e in doc if isinstance(doc, list) else doc.get("pieces", []):
                sockets[e["name"]] = e.get("sockets", [])
    stock = {}
    for group in filter(None, a.store.split(";")):
        name, files = group.split("=")
        turned = Matrix.Rotation(math.pi / 2, 4, "Z")  # weapon files point at -Y; in the game the muzzle is at +X
        sets = [[(d, turned @ m) for d, m in load(p, lambda o: not frame_of(o))] for p in files.split(",")]
        stock[name] = [(m, *box_of(m)) for m in sets]
    models, missing = {}, {}

    groups = {}

    def put(meshes, place, key=None):
        """One collection per piece, stood wherever the plan has it: thousands of pieces stay quick."""
        if key is not None:
            if key not in groups:
                groups[key] = bpy.data.collections.new(key)
                for data, m in meshes:
                    o = bpy.data.objects.new("p", data)
                    o.matrix_world = m
                    groups[key].objects.link(o)
            o = bpy.data.objects.new(key, None)
            o.instance_type, o.instance_collection, o.matrix_world = "COLLECTION", groups[key], place
            scene.collection.objects.link(o)
            return
        for data, m in meshes:
            o = bpy.data.objects.new("p", data)
            o.matrix_world = place @ m
            scene.collection.objects.link(o)

    for e in layout["instances"]:
        n, b = e["piece"], e["blender"]
        if n in hide or e["level"] >= a.no_level:
            continue
        if cut and e["kind"] in ("wall", "door", "fence") and cut[0] <= b["x"] <= cut[2] and cut[1] <= b["y"] <= cut[3]:
            continue
        path = os.path.join(a.pieces, n + ".glb")
        if n not in models:
            leaf = n in a.open.split(",")
            models[n] = load(path, lambda o: not frame_of(o) and not (leaf and leaf_of(o))) if os.path.exists(path) else None
        if models[n] is None:
            missing[n] = missing.get(n, 0) + 1
            continue
        ground = -0.5 if e["kind"] == "fence" or n.startswith(("FT_K_Berm", "FT_K_Wing", "FT_K_SlipApron")) else 0.0
        place = Matrix.Translation((b["x"], b["y"], b["z"] + ground)) @ Matrix.Rotation(math.radians(b["rotZ"]), 4, "Z")
        if KIT[n].get("wall"):
            place = place @ Matrix.Translation((0, KIT[n].get("backY", 0.875) - box_of(models[n])[1][1], 0))
        put(models[n], place, n)
        st = KIT[n].get("storage") or {}
        have = [x for g in st.get("stores", []) for x in stock.get(g, [])]
        for s in sockets.get(n, []) if have and st.get("pose") else []:
            if dice.random() < a.share:
                meshes, low, high = dice.choice(have)
                put(meshes, place @ Matrix.Translation(s["at"]) @ pose_matrix(st["pose"], low, high, s["size"]))
    print("NO MODEL:", missing)

    # The building's own floor and plain ground.
    def slab(name, color, x0, y0, x1, y1, z):
        bpy.ops.mesh.primitive_plane_add(size=1, location=((x0 + x1) / 2, (y0 + y1) / 2, z))
        o = bpy.context.object
        o.scale = (x1 - x0, y1 - y0, 1)
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        nodes, links = mat.node_tree.nodes, mat.node_tree.links
        bsdf = nodes["Principled BSDF"]
        bsdf.inputs["Roughness"].default_value = 0.85
        tex = os.path.join(os.path.dirname(a.pieces.rstrip("/")), "textures", "T_FT_N_Concrete_BaseColor.png")
        if name == "Floor" and os.path.exists(tex):
            img, co, mp = nodes.new("ShaderNodeTexImage"), nodes.new("ShaderNodeTexCoord"), nodes.new("ShaderNodeMapping")
            img.image = bpy.data.images.load(tex)
            mp.inputs["Scale"].default_value = (0.5, 0.5, 0.5)
            hsv = nodes.new("ShaderNodeHueSaturation")
            hsv.inputs["Value"].default_value = 0.6
            links.new(co.outputs["Object"], mp.inputs[0]), links.new(mp.outputs[0], img.inputs[0])
            links.new(img.outputs[0], hsv.inputs["Color"]), links.new(hsv.outputs[0], bsdf.inputs["Base Color"])
            o.scale = (1, 1, 1)
            o.data.transform(Matrix.Diagonal((x1 - x0, y1 - y0, 1, 1)))
        else:
            bsdf.inputs["Base Color"].default_value = (*color, 1)
        o.data.materials.append(mat)
    w, d = layout["cellsX"], layout["cellsY"]
    cells = layout["plinth"]
    own = layout.get("own")   # walls of its own on the bare ground: floors are laid on the terrain, nothing stands on a plinth
    if own:
        cells = layout["terrain"]
        rows = {}
        for c in cells:
            rows.setdefault((c["j"], c["floor"]), []).append(c["i"])
        tone = {"SterileTile": (0.5, 0.52, 0.5), "WoodFloor": (0.2, 0.12, 0.07)}
        for (j, floor), xs in sorted(rows.items()):
            xs.sort()
            start = 0
            for k in range(1, len(xs) + 1):
                if k == len(xs) or xs[k] != xs[k - 1] + 1:
                    slab("Floor" if floor not in tone else floor, tone.get(floor, (0.3, 0.3, 0.3)), xs[start] - w / 2, j - d / 2, xs[k - 1] + 1 - w / 2, j + 1 - d / 2, 0.004)
                    start = k
    elif cells:
        xs, ys = [c["i"] for c in cells], [c["j"] for c in cells]
        slab("Floor", (0.3, 0.3, 0.3), min(xs) - w / 2, min(ys) - d / 2, max(xs) + 1 - w / 2, max(ys) + 1 - d / 2, 0.002)
    slab("Ground", (0.16, 0.15, 0.14), -200, -200, 200, 200, 0.0 if own else -0.5)
    for p in a.person:
        figure(*vec(p))
    world = bpy.data.worlds.new("Sky")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.62, 0.7, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.6
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy, sun.data.angle, sun.data.color = 4.5, 0.01, (1.0, 0.93, 0.82)
    sun.rotation_euler = (math.radians(42), math.radians(8), math.radians(-28))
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
    scene.view_settings.exposure = a.exposure
    scene.render.image_settings.file_format = "JPEG"
    scene.render.filepath = os.path.abspath(a.out)
    bpy.ops.render.render(write_still=True)


main()
