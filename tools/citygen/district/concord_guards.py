"""The Concord city guard in the preview pictures: the finished armour of tools/imperial, posed at the square's railing.

    python3 concord_guards.py --imperial tools/imperial --shots guard_shots.json --models concord --npz Male.npz --bodies .../MakeHuman --out DIR

Pictures only: in the game the guards are living pawns who wear this armour. dress.py does the posing (tools/imperial, janissary
job); this adds a second, easier pose and joins each figure to one piece, P_guard_M90 and P_guard_M91.
"""
import argparse
import copy
import json
import os
import sys
import tempfile

import bpy
from mathutils import Matrix

ap = argparse.ArgumentParser()
for k in ("imperial", "shots", "models", "npz", "bodies", "out"):
    ap.add_argument("--" + k, required=True)
a = ap.parse_args()

setup = json.load(open(a.shots))
ready = setup["shots"][0]["figures"][0]
setup.update(body=os.path.join(a.bodies, "CreatorMale", "CreatorMale.fbx"), npz=a.npz, out=a.models, shots=[])
# On watch: the carbine hangs low across the body, the head turned to the crowd.
easy = copy.deepcopy(ready)
easy["hold"].update(at=[.25, -.11, 1.05], dir=[.30, .74, -.58])

with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as f:
    json.dump(setup, f)
sys.path.insert(0, a.imperial)
sys.argv = ["dress", "--", f.name]
import dress  # noqa: E402  (runs its empty list of shots)

dress.J.update(setup)

dress.skin_material = lambda: bpy.data.materials.new("hidden")  # nothing of the body shows
dress.face_material = lambda o, name, tint: None
calm = dress.poses


def watching(name):
    d = calm(name)
    d["head"] = dress.rot("z", TURN) @ dress.rot("y", 4)
    return d


dress.poses = watching
for name, figure, TURN in (("P_guard_M90", ready, 10), ("P_guard_M91", easy, -28)):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    dress.figure(copy.deepcopy(figure))
    bpy.context.view_layer.update()
    parts = []
    for o in list(bpy.data.objects):
        if o.type != "MESH" or o.hide_render or "Human" in o.name:
            continue
        o.data.transform(o.matrix_world)
        o.matrix_world = Matrix()
        for u in o.data.uv_layers[:1]:
            u.name = "UVMap"
        o.vertex_groups.clear()
        parts.append(o)
    low = min(v.co.z for o in parts for v in o.data.vertices)
    for o in parts:
        o.data.transform(Matrix.Translation((0, 0, -low)))
    with bpy.context.temp_override(active_object=parts[0], object=parts[0], selected_editable_objects=parts, selected_objects=parts):
        bpy.ops.object.join()
    o = parts[0]
    o.name = name
    for m in o.data.materials:  # own names, so that the scene's materials don't take their place
        m.name = "CG_" + m.name
    bpy.data.libraries.write(os.path.join(a.out, name + ".blend"), {o}, fake_user=True)
    print("FIGURE", name, len(o.data.polygons), [round(v, 2) for v in o.dimensions], [m.name for m in o.data.materials], flush=True)
os.unlink(f.name)
