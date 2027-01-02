"""The Blender half of show.py: clothes, boots, metal and strands (put_on), and the plain ground with daylight for several people (stage). Called by face_preview.draw."""
import os
import numpy as np


def put_on(job, mesh, node, held):
    import bpy
    d = np.load(job["scene"]); sc = bpy.context.scene

    def tex(nt, path, colour, place):
        t = node(nt, "TexImage"); t.image = bpy.data.images.load(path, check_existing=True); t.image.colorspace_settings.name = "sRGB" if colour else "Non-Color"; nt.links.new(place, t.inputs[0]); return t
    for c in job["cloth"]:
        k = c["name"]; o, nt, b = mesh(k, d[k + "_p"], d[k + "_f"], d[k + "_uv"]); o.modifiers.new("s", "SUBSURF").render_levels = c.get("sub", 1)
        uv = node(nt, "UVMap", uv_map="uv"); base = os.path.join(job["sheets"], "T_KD_%s_" % c["stuff"]); col, nor, orm = tex(nt, base + "BaseColor.jpg", True, uv.outputs[0]), tex(nt, base + "Normal.jpg", False, uv.outputs[0]), tex(nt, base + "ORM.jpg", False, uv.outputs[0])
        grey = node(nt, "RGBToBW"); nt.links.new(col.outputs[0], grey.inputs[0]); even = node(nt, "Math", operation="DIVIDE"); nt.links.new(grey.outputs[0], even.inputs[0]); even.inputs[1].default_value = c["mean"]
        co = node(nt, "TexCoord"); n1 = node(nt, "TexNoise"); n1.inputs["Scale"].default_value = 6; n1.inputs["Detail"].default_value = 4; nt.links.new(co.outputs["Object"], n1.inputs[0]); shade = node(nt, "MapRange"); nt.links.new(n1.outputs[0], shade.inputs[0]); shade.inputs[1].default_value, shade.inputs[2].default_value, shade.inputs[3].default_value, shade.inputs[4].default_value = .3, .7, .84, 1.14
        calm = node(nt, "Math", operation="POWER"); calm.inputs[1].default_value = c.get("contrast", .42); nt.links.new(even.outputs[0], calm.inputs[0]); mul = node(nt, "Math", operation="MULTIPLY"); nt.links.new(calm.outputs[0], mul.inputs[0]); nt.links.new(shade.outputs[0], mul.inputs[1]); dye = node(nt, "VectorMath", operation="SCALE"); nt.links.new(mul.outputs[0], dye.inputs["Scale"]); ca = node(nt, "VertexColor", layer_name="dye"); a = o.data.color_attributes.new("dye", "FLOAT_COLOR", "POINT"); a.data.foreach_set("color", np.c_[d[k + "_dye"], np.ones(len(d[k + "_p"]))].astype("f4").ravel()); nt.links.new(ca.outputs[0], dye.inputs[0]); nt.links.new(dye.outputs[0], b.inputs["Base Color"])
        split = node(nt, "SeparateColor"); nt.links.new(orm.outputs[0], split.inputs[0]); nt.links.new(split.outputs[1], b.inputs["Roughness"]); b.inputs["Metallic"].default_value = c.get("metal", 0); b.inputs["Sheen Weight"].default_value = c.get("sheen", .15); b.inputs["Specular IOR Level"].default_value = .35
        nm = node(nt, "NormalMap", uv_map="uv"); nm.inputs[0].default_value = c.get("bump", 1.0); nt.links.new(nor.outputs[0], nm.inputs[1]); fold = node(nt, "TexNoise"); fold.inputs["Scale"].default_value = c.get("folds", 9); fold.inputs["Detail"].default_value = 2; fold.inputs["Distortion"].default_value = .8; st = node(nt, "Mapping"); st.inputs["Scale"].default_value = (1, 1, .42); nt.links.new(co.outputs["Object"], st.inputs[0]); nt.links.new(st.outputs[0], fold.inputs[0]); bp = node(nt, "Bump"); bp.inputs["Strength"].default_value = 1; bp.inputs["Distance"].default_value = c.get("crease", .010); nt.links.new(fold.outputs[0], bp.inputs["Height"]); nt.links.new(nm.outputs[0], bp.inputs["Normal"]); nt.links.new(bp.outputs[0], b.inputs["Normal"])
        if c.get("thick"): m = o.modifiers.new("t", "SOLIDIFY"); m.thickness = c["thick"]; m.offset = -1
    for i in range(job.get("strands", 0)):
        H, r = d["strand%d_p" % i], d["strand%d_r" % i]; n = d["strand%d_n" % i]; cu = bpy.data.hair_curves.new("strands"); cu.add_curves(n.tolist()); cu.attributes["position"].data.foreach_set("vector", H.astype("f4").ravel()); a = cu.attributes.get("radius") or cu.attributes.new("radius", "FLOAT", "POINT"); a.data.foreach_set("value", r.astype("f4").ravel()); o = bpy.data.objects.new("strands", cu); sc.collection.objects.link(o)
        h = bpy.data.materials.new("strands"); h.use_nodes = True; nt = h.node_tree; nt.nodes.clear(); b, end = node(nt, "BsdfHairPrincipled"), node(nt, "OutputMaterial"); b.parametrization = "COLOR"; b.inputs["Color"].default_value = (*[min(x * job.get("strand_tone", [1] * 9)[i], .9) for x in job["beard_tone"]], 1); b.inputs["Roughness"].default_value, b.inputs["Radial Roughness"].default_value, b.inputs["IOR"].default_value = .36, .5, job["shine"]
        if "Random Color" in b.inputs: b.inputs["Random Color"].default_value = .4
        nt.links.new(b.outputs[0], end.inputs[0]); cu.materials.append(h)


def stage(job, s):
    import bpy
    from mathutils import Vector
    S = job["ground"]; me = bpy.data.meshes.new("g"); R = 30; me.from_pydata([(-R, -R, 0), (R, -R, 0), (R, R, 0), (-R, R, 0)], [], [(0, 1, 2, 3)]); o = bpy.data.objects.new("ground", me); s.collection.objects.link(o); o.is_shadow_catcher = "border" in job; m = bpy.data.materials.new("g"); m.use_nodes = True; nt = m.node_tree; b = nt.nodes["Principled BSDF"]; me.materials.append(m); co = nt.nodes.new("ShaderNodeTexCoord"); mp = nt.nodes.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = (S["tile"],) * 3; nt.links.new(co.outputs["Object"], mp.inputs[0])
    for name, socket, col in (("BaseColor", "Base Color", 1), ("ORM", "Roughness", 0)):
        t = nt.nodes.new("ShaderNodeTexImage"); t.image = bpy.data.images.load(os.path.join(job["sheets"], "T_KD_%s_%s.jpg" % (S["stuff"], name))); nt.links.new(mp.outputs[0], t.inputs[0]); t.image.colorspace_settings.name = "sRGB" if col else "Non-Color"
        if col: nt.links.new(t.outputs[0], b.inputs[socket])
        else: q = nt.nodes.new("ShaderNodeSeparateColor"); nt.links.new(t.outputs[0], q.inputs[0]); nt.links.new(q.outputs[1], b.inputs[socket])
    for way, power, angle, colour in S["suns"]:
        l = bpy.data.lights.new("sun", "SUN"); l.energy, l.angle, l.color = power, angle, colour; o = bpy.data.objects.new("sun", l); s.collection.objects.link(o); o.rotation_euler = Vector(way).to_track_quat("Z", "Y").to_euler()
