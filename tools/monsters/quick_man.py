"""The person for size in quick.py's pictures, once: quick_man.py <folder>. Each part's corners and its picture, standing beside where a monster stands."""
import os
import sys

import bpy
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, HERE + "/../party_line"]
import town_set  # noqa: E402

bpy.ops.wm.read_factory_settings(use_empty=True)
root = town_set.man((1.75, 0.2, 0), 195, gear=False)
bpy.context.view_layer.update()
os.makedirs(sys.argv[1], exist_ok=True)
for o in root.children_recursive:
    if o.type != "MESH":
        continue
    e = o.evaluated_get(bpy.context.evaluated_depsgraph_get())
    me = e.to_mesh()
    me.calc_loop_triangles()
    F = np.array([t.loops for t in me.loop_triangles])
    P = np.array([v.co for v in me.vertices])[[q.vertex_index for q in me.loops]]
    M = np.array(o.matrix_world)
    im = next((n.image for n in o.data.materials[0].node_tree.nodes if n.type == "TEX_IMAGE" and n.image), None)
    if im is None:
        print("no picture", o.name)
        continue
    path = bpy.path.abspath(im.filepath)
    a = Image.open(path)
    if a.mode == "RGBA" and "hair" in o.name + path or "short" in o.name or "brow" in o.name:
        print("left out", o.name)                      # hair cards need see-through
        continue
    a = a.convert("RGB")
    a.thumbnail((1024, 1024))
    a = np.asarray(a.resize((1024, 1024)))
    if "suit" in o.name:                               # work clothes, not a bright blue
        a = (a.mean(2, keepdims=True) * 0.8 + a * 0.2).astype(np.uint8) // 2
    np.savez(f"{sys.argv[1]}/{o.name}.npz", P=P @ M[:3, :3].T + M[:3, 3], F=F, UV=np.array([q.uv for q in me.uv_layers.active.data]), picture=a)
    print(o.name, len(F), path)
