"""Textured pictures of finished machines at eye level (grew out of tools/robots/look.py): blender -b --factory-startup -P look.py -- <shots.json>

shots.json: {"tex": dir, "sky": hdr, "grain": dir or none, "shots": [{"out": png, "size": [w, h], "samples": n, "cam": [x, y, z], "at": [x, y, z], "lens": mm,
 "sun": [az, el], "machines": [{"blend"|"glb": file, "at": [x, y, z], "yaw": deg, "clip": name, "frame": n, "hide": [parts]}]}]}
Machine axes here are the kit's: x forward, y left, z up.
"""
import json
import math
import os
import sys
import bmesh
import bpy
from mathutils import Matrix, Vector, Euler
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import grain  # noqa: E402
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
    arm = next((o for o in new if o.type == "ARMATURE"), None)
    if arm:  # freeze the machine in a frame of a clip, without the parts it has lost
        body = next(o for o in new if o.type == "MESH" and o.parent == arm)
        for t in arm.animation_data.nla_tracks:
            t.mute = t.name != q.get("clip", "Idle")
        bpy.context.scene.frame_set(q.get("frame", 0))
        me = bpy.data.meshes.new_from_object(body.evaluated_get(bpy.context.evaluated_depsgraph_get()))
        lost = {g.index for g in body.vertex_groups if g.name in q.get("hide", [])}
        if lost:
            bm = bmesh.new()
            bm.from_mesh(me)
            dl = bm.verts.layers.deform.active
            bmesh.ops.delete(bm, geom=[v for v in bm.verts if any(k in lost for k in v[dl].keys())], context="VERTS")
            bm.to_mesh(me)
            bm.free()
        o = bpy.data.objects.new(f"b{i}", me)
        bpy.context.scene.collection.objects.link(o)
        for x in new:
            bpy.data.objects.remove(x)
        new = [o]
    e = bpy.data.objects.new(f"m{i}", None)
    bpy.context.scene.collection.objects.link(e)
    for o in new:
        if o.parent is None:
            o.parent = e
    e.matrix_world = Matrix.Translation(q.get("at", (0, 0, 0))) @ Matrix.Rotation(math.radians(q.get("yaw", 0)), 4, "Z") @ Matrix.Rotation(math.radians(-q.get("pitch", 0)), 4, "Y") @ Matrix.Rotation(math.radians(q.get("roll", 0)), 4, "X") @ turn.inverted()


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
    for m in list(bpy.data.materials):
        if m.name.startswith("Mech_") and m.use_nodes:
            m.node_tree.nodes["Principled BSDF"].inputs["Emission Strength"].default_value = S.get("glow", 1.0)
            if J.get("grain"):  # the folder tools/micro_surfaces.py --png wrote
                grain.lay(m, J["grain"])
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
