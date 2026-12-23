"""The Concord's emblem as ready-made pieces for the city: IS_Emblem (cut out), IS_Medal (on its disc), IS_EmblemCloth (woven).

    python3 emblem_pieces.py --emblem DIR --out LIBRARY/blend

DIR is project files bhmdtz/emblem, made by tools/imperial/emblem.py: the one drawing for everything imperial
(docs/design/imperial-style.md, "Emblems"). Nobody draws it again; this only stands it upright, facing -Y, ring radius 1 m, and
gives it its own three pictures. export_borrowed.py then takes it into the game with the other ready-made pieces."""
import argparse
import os

import bpy
from mathutils import Matrix

ap = argparse.ArgumentParser()
ap.add_argument("--emblem", required=True)
ap.add_argument("--out", required=True)
a = ap.parse_args()
for name in ("IS_Emblem", "IS_Medal", "IS_EmblemCloth"):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(a.emblem, name + "_LOD0.glb"))
    ob = next(o for o in bpy.data.objects if o.type == "MESH")
    ob.data.transform(Matrix.Rotation(1.5707963, 4, "X") @ ob.matrix_world)
    ob.matrix_world = Matrix()
    ob.name = ob.data.name = name
    m = ob.data.materials[0]
    m.name = name
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    new, link = t.nodes.new, t.links.new
    p, out, uv = new("ShaderNodeBsdfPrincipled"), new("ShaderNodeOutputMaterial"), new("ShaderNodeUVMap")
    link(p.outputs[0], out.inputs[0])

    def picture(kind):
        n = new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(os.path.join(a.emblem, "%s_%s.jpg" % (name, kind)))
        n.image.colorspace_settings.name = "sRGB" if kind == "col" else "Non-Color"
        n.image.pack()
        link(uv.outputs[0], n.inputs[0])
        return n.outputs[0]
    link(picture("col"), p.inputs["Base Color"])
    s, bend = new("ShaderNodeSeparateColor"), new("ShaderNodeNormalMap")
    link(picture("orm"), s.inputs[0])
    link(s.outputs[1], p.inputs["Roughness"])
    link(s.outputs[2], p.inputs["Metallic"])
    link(picture("nor"), bend.inputs["Color"])
    link(bend.outputs[0], p.inputs["Normal"])
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(a.out, name + ".blend"))
    print(name, [round(c, 2) for c in ob.dimensions])
