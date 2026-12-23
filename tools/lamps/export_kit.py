"""Packs the painted kit's shapes for fit.py: blender -b --factory-startup -P tools/lamps/export_kit.py -- <LampKit.glb> <tools/lamps/kit.npz>

For every piece: v (corners, x forward, y left, z up, metres), n (normals), uv (as in a GLB) and t (triangles), whole and "lite"."""
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

here = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [here, os.path.join(here, "..", "robots")]
import heads
import kit

src, out = sys.argv[sys.argv.index("--") + 1:][:2]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
pack = {}
for make in heads.PIECES:
    o = bpy.data.objects[make.__name__]
    for lite in (0, 1):
        for m in list(o.modifiers):
            o.modifiers.remove(m)
        if lite:
            o.modifiers.new("d", "DECIMATE").ratio = 0.3
        e = o.evaluated_get(bpy.context.evaluated_depsgraph_get())
        me = e.to_mesh()
        me.calc_loop_triangles()
        n = len(me.loops)
        loop = np.empty(n, np.int32)
        me.loops.foreach_get("vertex_index", loop)
        co = np.empty(len(me.vertices) * 3, np.float32)
        me.vertices.foreach_get("co", co)
        nr = np.empty(n * 3, np.float32)
        me.corner_normals.foreach_get("vector", nr)
        uv = np.empty(n * 2, np.float32)
        me.uv_layers[0].data.foreach_get("uv", uv)
        tri = np.empty(len(me.loop_triangles) * 3, np.int32)
        me.loop_triangles.foreach_get("loops", tri)
        co, nr, uv = co.reshape(-1, 3)[loop], nr.reshape(-1, 3), uv.reshape(-1, 2)
        turn = np.array(kit.R("z", 90))[:3, :3]  # its nose is -y in Blender
        co, nr = co @ turn.T, nr @ turn.T
        uv = np.stack([uv[:, 0], 1 - uv[:, 1]], 1)
        size = float(np.abs(co).max())
        row = np.concatenate([np.round(co / size * 32767).astype(np.int16), np.round(nr * 127).astype(np.int16), np.round(uv * 65535).astype(np.uint16).view(np.int16)], 1)
        row, back = np.unique(row, axis=0, return_inverse=True)
        key = make.__name__ + ("_lite" if lite else "")
        pack[key + ".v"], pack[key + ".s"] = row[:, :3], np.float32(size)
        pack[key + ".n"], pack[key + ".uv"] = row[:, 3:6].astype(np.int8), row[:, 6:8].copy().view(np.uint16)
        pack[key + ".t"] = back.reshape(-1)[tri].reshape(-1, 3).astype(np.uint16)
        print(key, len(row), len(tri) // 3)
        e.to_mesh_clear()
np.savez_compressed(out, **pack)
print("kit", os.path.getsize(out))
