"""Textured pictures of finished machines at eye level: blender -b --factory-startup -P look.py -- <shots.json>

shots.json: {"tex": dir, "sky": hdr, "shots": [{"out": png, "size": [w, h], "samples": n, "cam": [x, y, z], "at": [x, y, z], "lens": mm,
 "sun": [az, el], "machines": [{"blend"|"glb": file, "at": [x, y, z], "yaw": deg, "pitch":, "roll":, "look": "Damaged"|"Burnt", "hide": [parts], "turn": {part: [axis, deg]}, "move": {part: [x, y, z]}}]}]}
Machine axes here are the kit's: x forward, y left, z up.
"""
import json
import math
import os
import sys
import bpy
from mathutils import Matrix, Vector, Euler
J = json.load(open(sys.argv[sys.argv.index("--") + 1]))
TEX = J["tex"]


def node_image(nt, path, data):
    t = nt.nodes.new("ShaderNodeTexImage")
    t.image = bpy.data.images.load(path, check_existing=True)
    if data:
        t.image.colorspace_settings.name = "Non-Color"
    return t


def ground(asset, tile):
    bpy.ops.mesh.primitive_grid_add(size=60, x_subdivisions=2, y_subdivisions=2)
    o = bpy.context.object
    m = bpy.data.materials.new("ground")
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    mp = nt.nodes.new("ShaderNodeMapping")
    tc = nt.nodes.new("ShaderNodeTexCoord")
    nt.links.new(tc.outputs["Object"], mp.inputs[0])
    mp.inputs["Scale"].default_value = (1 / tile,) * 3
    f = f"{TEX}/{asset}/{asset}_2K-JPG_"
    c, r, n = node_image(nt, f + "Color.jpg", 0), node_image(nt, f + "Roughness.jpg", 1), node_image(nt, f + "NormalGL.jpg", 1)
    for t in (c, r, n):
        nt.links.new(mp.outputs[0], t.inputs[0])
    nt.links.new(c.outputs[0], b.inputs["Base Color"])
    nt.links.new(r.outputs[0], b.inputs["Roughness"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(n.outputs[0], nm.inputs["Color"])
    nt.links.new(nm.outputs[0], b.inputs["Normal"])
    o.data.materials.append(m)


def machine(q, i):
    before = set(bpy.data.objects)
    if "blend" in q:
        with bpy.data.libraries.load(q["blend"]) as (a, b):
            b.objects = a.objects
        for o in b.objects:
            bpy.context.scene.collection.objects.link(o)
    else:
        bpy.ops.import_scene.gltf(filepath=q["glb"])
    new = [o for o in bpy.data.objects if o not in before]
    by = {o.name.split(".")[0]: o for o in new}
    turn = Matrix.Rotation(math.radians(-90), 4, "Z")  # kit frame to Blender's
    for n, o in by.items():
        if n in q.get("hide", []) or (n[:5] == "Track" and n[-1] != str(q.get("phase", 0))):
            o.hide_render = True
    for n, (ax, deg) in q.get("turn", {}).items():
        o = by[n]
        k = turn.to_3x3() @ Vector({"x": (1, 0, 0), "y": (0, 1, 0), "z": (0, 0, 1)}[ax] if isinstance(ax, str) else ax)
        p = o.matrix_basis.to_translation()
        o.matrix_basis = Matrix.Translation(p) @ Matrix.Rotation(math.radians(deg), 4, k) @ Matrix.Translation(-p) @ o.matrix_basis
    for n, d in q.get("move", {}).items():
        by[n].matrix_basis = Matrix.Translation(turn @ Vector(d)) @ by[n].matrix_basis
    e = bpy.data.objects.new(f"m{i}", None)
    bpy.context.scene.collection.objects.link(e)
    for o in new:
        if o.parent is None:
            o.parent = e
    e.matrix_world = Matrix.Translation(q.get("at", (0, 0, 0))) @ Matrix.Rotation(math.radians(q.get("yaw", 0)), 4, "Z") @ Matrix.Rotation(math.radians(-q.get("pitch", 0)), 4, "Y") @ Matrix.Rotation(math.radians(q.get("roll", 0)), 4, "X") @ turn.inverted()
    if q.get("look"):
        for o in new:
            for s in o.material_slots:
                for t in s.material.node_tree.nodes:
                    if t.type == "TEX_IMAGE":
                        f = bpy.path.abspath(t.image.filepath)
                        g = f.replace(".png", f"_{q['look']}.png")
                        if os.path.exists(g):
                            cs = t.image.colorspace_settings.name
                            t.image = bpy.data.images.load(g)
                            t.image.colorspace_settings.name = cs
                        elif "Emissive" in f and q["look"] == "Burnt":
                            for l in list(t.outputs[0].links):
                                l.to_socket.default_value = (0, 0, 0, 1)
                                s.material.node_tree.links.remove(l)


def box(at, size, col=(.2, .19, .17)):
    pass


for S in J["shots"]:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    w = bpy.data.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    nt = w.node_tree
    env = nt.nodes.new("ShaderNodeTexEnvironment")
    env.image = bpy.data.images.load(S.get("sky", J["sky"]))
    mp = nt.nodes.new("ShaderNodeMapping")
    tc = nt.nodes.new("ShaderNodeTexCoord")
    nt.links.new(tc.outputs["Generated"], mp.inputs[0])
    mp.inputs["Rotation"].default_value[2] = math.radians(S.get("skyturn", 0))
    nt.links.new(mp.outputs[0], env.inputs[0])
    nt.links.new(env.outputs[0], nt.nodes["Background"].inputs[0])
    nt.nodes["Background"].inputs[1].default_value = S.get("skypower", 1.0)
    if S.get("sun"):
        s = bpy.data.objects.new("s", bpy.data.lights.new("s", "SUN"))
        s.data.energy = S.get("sunpower", 3.0)
        s.data.angle = 0.02
        s.data.color = (1, 0.94, 0.85)
        az, el = [math.radians(v) for v in S["sun"]]
        s.rotation_euler = Vector((math.cos(az) * math.cos(el), math.sin(az) * math.cos(el), math.sin(el))).to_track_quat("Z", "Y").to_euler()
        sc.collection.objects.link(s)
    if S.get("ground", "Ground054"):
        ground(S.get("ground", "Ground054"), 2.2)
    for i, q in enumerate(S["machines"]):
        machine(q, i)
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    cam.data.lens = S.get("lens", 50)
    cam.location = S["cam"]
    cam.rotation_euler = (Vector(S["at"]) - cam.location).to_track_quat("-Z", "Y").to_euler()
    cam.data.dof.use_dof = "fstop" in S
    if "fstop" in S:
        cam.data.dof.focus_distance = (Vector(S["at"]) - cam.location).length
        cam.data.dof.aperture_fstop = S["fstop"]
    sc.render.engine = "CYCLES"
    sc.cycles.samples = S.get("samples", 48)
    sc.cycles.use_denoising = True
    sc.cycles.max_bounces = 6
    sc.render.resolution_x, sc.render.resolution_y = S.get("size", [1280, 800])
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - Medium High Contrast"
    sc.view_settings.exposure = S.get("exposure", 0)
    sc.render.image_settings.file_format = "JPEG" if S["out"].endswith("jpg") else "PNG"
    sc.render.image_settings.quality = 93
    sc.render.filepath = S["out"]
    bpy.ops.render.render(write_still=True)
    print("SHOT", S["out"], flush=True)
