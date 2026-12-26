"""Lighter copies of finished pieces: blender -b --factory-startup -P lods.py -- <out folder> <piece> ...
Beside <name>.glb it writes <name>_LOD1..3.glb with 45, 18 and 6 % of the triangles: same parts, names and paint sheets (the pictures are not repeated)."""
import os
import sys
import bpy

A = sys.argv[sys.argv.index("--") + 1:]
for piece in A[1:]:
    f = os.path.join(A[0], piece)
    g = [x for x in os.listdir(f) if x.endswith(".glb") and "_LOD" not in x][0]
    got = []
    for i, k in enumerate((.45, .18, .06), 1):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.gltf(filepath=os.path.join(f, g))
        n = 0
        for o in [o for o in bpy.data.objects if o.type == "MESH"]:
            bpy.context.view_layer.objects.active = o
            m = o.modifiers.new("d", "DECIMATE")
            m.ratio = max(k, min(1, 60 / max(1, len(o.data.polygons))))  # small parts keep a shape
            m.use_collapse_triangulate = True
            bpy.ops.object.modifier_apply(modifier="d")
            n += len(o.data.polygons)
        bpy.ops.export_scene.gltf(filepath=os.path.join(f, f"{g[:-4]}_LOD{i}.glb"), export_format="GLB", export_materials="EXPORT", export_image_format="NONE", export_yup=True)
        got.append(n)
    print("LODS", piece, got, flush=True)
