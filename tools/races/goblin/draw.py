"""Blender: draws what scene.py wrote (an npz of pieces and a json of views). python: blender -b -P draw.py -- job.json"""
import json
import math
import sys

import bpy
import numpy as np
from mathutils import Vector

J = json.load(open(sys.argv[sys.argv.index("--") + 1]))
bpy.ops.wm.read_factory_settings(use_empty=True)
S = bpy.context.scene


def nodes(name):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    return m, m.node_tree, m.node_tree.nodes["Principled BSDF"]


def picture(t, path, colour, tile=None):
    n = t.nodes.new("ShaderNodeTexImage")
    n.image = bpy.data.images.load(path, check_existing=True)
    n.image.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    if tile:
        uv, m = t.nodes.new("ShaderNodeUVMap"), t.nodes.new("ShaderNodeMapping")
        m.inputs["Scale"].default_value = (tile, tile, 1)
        t.links.new(uv.outputs[0], m.inputs[0])
        t.links.new(m.outputs[0], n.inputs[0])
    return n


def material(q):
    m, t, b = nodes(q["name"])
    L = t.links.new
    b.inputs["Roughness"].default_value = q.get("rough", 0.5)
    b.inputs["Specular IOR Level"].default_value = q.get("shine", 0.4)
    if "colour" in q:
        b.inputs["Base Color"].default_value = (*q["colour"], 1)
    if "picture" in q:
        c = picture(t, q["picture"], True)
        mul = t.nodes.new("ShaderNodeMix")
        mul.data_type, mul.blend_type = "RGBA", "MULTIPLY"
        mul.inputs[0].default_value = 1
        L(c.outputs[0], mul.inputs[6])
        mul.inputs[7].default_value = (*q.get("tint", (1, 1, 1)), 1)
        L(mul.outputs[2], b.inputs["Base Color"])
    if "vertex" in q:
        v = t.nodes.new("ShaderNodeVertexColor")
        v.layer_name = "col"
        L(v.outputs[0], b.inputs["Base Color"])
    if "roughpic" in q:
        L(picture(t, q["roughpic"], False).outputs[0], b.inputs["Roughness"])
    if "normal" in q:
        n, nm = picture(t, q["normal"], False), t.nodes.new("ShaderNodeNormalMap")
        cut, inv, join = t.nodes.new("ShaderNodeSeparateColor"), t.nodes.new("ShaderNodeMath"), t.nodes.new("ShaderNodeCombineColor")
        inv.operation = "SUBTRACT"
        inv.inputs[0].default_value = 1
        L(n.outputs[0], cut.inputs[0])
        L(cut.outputs[0], join.inputs[0])
        L(cut.outputs[1], inv.inputs[1])
        L(inv.outputs[0] if q.get("down", True) else cut.outputs[1], join.inputs[1])
        L(cut.outputs[2], join.inputs[2])
        L(join.outputs[0], nm.inputs[1])
        nm.inputs[0].default_value = q.get("bump", 1.0)
        L(nm.outputs[0], b.inputs["Normal"])
    if q.get("flesh"):
        b.inputs["Subsurface Weight"].default_value = q["flesh"]
        b.inputs["Subsurface Radius"].default_value = (1.0, 0.45, 0.25)
        b.inputs["Subsurface Scale"].default_value = q.get("deep", 0.006)
    if q.get("coat"):
        b.inputs["Coat Weight"].default_value = q["coat"]
        b.inputs["Coat Roughness"].default_value = 0.05
    if q.get("grain"):
        bn, no = t.nodes.new("ShaderNodeBump"), t.nodes.new("ShaderNodeTexNoise")
        no.inputs["Scale"].default_value = q["grain"]
        bn.inputs["Distance"].default_value = 0.0004
        L(no.outputs[0], bn.inputs["Height"])
        L(bn.outputs[0], b.inputs["Normal"])
    if q.get("kind") == "cornea":
        t.nodes.clear()
        N = t.nodes.new
        o, g, s, f = N("ShaderNodeOutputMaterial"), N("ShaderNodeBsdfTransparent"), N("ShaderNodeBsdfGlossy"), N("ShaderNodeFresnel")
        s.inputs["Roughness"].default_value = 0.04
        f.inputs["IOR"].default_value = 1.38
        x = N("ShaderNodeMixShader")
        L(f.outputs[0], x.inputs[0])
        L(g.outputs[0], x.inputs[1])
        L(s.outputs[0], x.inputs[2])
        L(x.outputs[0], o.inputs[0])
    if q.get("kind") == "pieces":
        v = t.nodes.new("ShaderNodeVertexColor")
        v.layer_name = "ag"
        cut = t.nodes.new("ShaderNodeSeparateColor")
        L(v.outputs[0], cut.inputs[0])
        L(cut.outputs[0], b.inputs["Alpha"])
        b.inputs["Roughness"].default_value = 0.1
    return m


def mesh(q, D):
    k = q["key"]
    size, corner = D[k + "_size"], D[k + "_corner"]
    faces = [list(dict.fromkeys(f.tolist())) for f in np.split(corner, np.cumsum(size)[:-1])]
    me = bpy.data.meshes.new(k)
    me.from_pydata(D[k + "_p"].astype(float).tolist(), [], faces)
    me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), bool))
    if k + "_uv" in D.files:
        me.uv_layers.new(name="uv").data.foreach_set("uv", D[k + "_uv"].astype("f4").ravel())
    for name in ("col", "ag"):
        if f"{k}_{name}" in D.files:
            c = D[f"{k}_{name}"]
            me.color_attributes.new(name, "FLOAT_COLOR", "POINT").data.foreach_set("color", np.c_[c, np.ones((len(c), 4 - c.shape[1]))].astype("f4").ravel())
    o = bpy.data.objects.new(k, me)
    S.collection.objects.link(o)
    me.materials.append(material(q))
    if q.get("sub"):
        s = o.modifiers.new("s", "SUBSURF")
        s.levels = s.render_levels = q["sub"]
        s.boundary_smooth = "PRESERVE_CORNERS"
    if q.get("thick"):
        s = o.modifiers.new("t", "SOLIDIFY")
        s.thickness, s.offset = q["thick"], 1
    if q.get("kind") in ("pieces", "cornea"):
        o.visible_shadow = False


def hair(q, D):
    k = q["key"]
    size, p = D[k + "_size"], D[k + "_p"]
    c = bpy.data.hair_curves.new(k)
    c.add_curves(size.tolist())
    c.attributes["position"].data.foreach_set("vector", p.astype("f4").ravel())
    r = c.attributes.get("radius") or c.attributes.new("radius", "FLOAT", "POINT")
    r.data.foreach_set("value", D[k + "_r"].astype("f4"))
    o = bpy.data.objects.new(k, c)
    S.collection.objects.link(o)
    m = bpy.data.materials.new(k)
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    h, out = t.nodes.new("ShaderNodeBsdfHairPrincipled"), t.nodes.new("ShaderNodeOutputMaterial")
    h.parametrization = "COLOR"
    h.inputs["Color"].default_value = (*q["colour"], 1)
    h.inputs["Roughness"].default_value, h.inputs["Radial Roughness"].default_value = 0.4, 0.5
    t.links.new(h.outputs[0], out.inputs[0])
    c.materials.append(m)


D = np.load(J["data"])
for q in J["things"]:
    (hair if q.get("kind") == "hair" else mesh)(q, D)
if J.get("ground"):
    me = bpy.data.meshes.new("ground")
    # a floor that bends up into a wall: no edge behind anybody's head
    bend = [(-12.0, 0.0)] + [(1.2 + 1.5 * math.sin(a), 1.5 - 1.5 * math.cos(a)) for a in (k * math.pi / 32 for k in range(17))] + [(2.7, 9.0)]
    me.from_pydata([(x, y, z) for x in (-12, 12) for y, z in bend], [], [(k, k + len(bend), k + len(bend) + 1, k + 1) for k in range(len(bend) - 1)])
    me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), bool))
    o = bpy.data.objects.new("ground", me)
    S.collection.objects.link(o)
    me.materials.append(material(dict(name="ground", colour=(0.20, 0.20, 0.21), rough=0.9)))
w = bpy.data.worlds.new("w")
S.world, w.use_nodes = w, True
w.node_tree.nodes["Background"].inputs[0].default_value = (0.36, 0.38, 0.42, 1)
w.node_tree.nodes["Background"].inputs[1].default_value = J.get("sky", 0.55)
r = S.render
r.engine, S.cycles.samples, S.cycles.use_denoising = "CYCLES", J.get("samples", 24), True
S.cycles_curves.shape, S.cycles_curves.subdivisions = "RIBBONS", 1
S.cycles.max_bounces, S.cycles.transparent_max_bounces = 6, 12
S.view_settings.view_transform = J.get("curve", "AgX")
r.image_settings.file_format = "PNG"
for v in J["views"]:
    yaw, pitch = math.radians(v["yaw"]), math.radians(v.get("pitch", 3))
    d = Vector((math.sin(yaw) * math.cos(pitch), -math.cos(yaw) * math.cos(pitch), math.sin(pitch)))
    at, far = Vector(v["at"]), v.get("far", 3.0)
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    S.collection.objects.link(cam)
    S.camera = cam
    cam.location = at + d * far
    cam.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
    wide, px = v["wide"], v["px"]
    cam.data.sensor_fit, cam.data.sensor_width = "HORIZONTAL", 36
    cam.data.lens = 36 * far / wide
    cam.data.clip_start = 0.02
    right = Vector((0, 0, 1)).cross(d).normalized()
    lamps, k = [], v.get("reach", wide)
    for x, y, z, power, size, colour in ((-0.9, 1.0, 0.9, 30, 0.5, (1, 0.96, 0.9)), (1.1, 0.35, 0.8, 7, 1.1, (0.8, 0.9, 1)), (0.8, 0.8, -1.1, 26, 0.5, (0.9, 0.95, 1))):
        q = bpy.data.lights.new("l", "AREA")
        q.energy, q.size, q.color = power * k * k * J.get("light", 1), size * k, colour
        o = bpy.data.objects.new("l", q)
        S.collection.objects.link(o)
        way = (right * x + Vector((0, 0, 1)) * y + d * z) * k * 1.2
        o.location = at + way
        o.rotation_euler = way.to_track_quat("Z", "Y").to_euler()
        lamps.append(o)
    r.resolution_x, r.resolution_y, r.filepath = px[0], px[1], v["out"]
    bpy.ops.render.render(write_still=True)
    for o in lamps:
        bpy.data.objects.remove(o)
print("DRAWN")
