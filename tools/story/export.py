"""From the two painted halves (tools/lab_grave/make.py) to the game's files: python3 export.py -- <folder with the GLBs>

OrdoHistoria.glb       everything, switched off, her head on her chest: what stands in the wreck
OrdoHistoriaParts.glb  the same standing up straight, one object for each part the scene moves, each modelled where it belongs
and her measured shape in data/defs/Solids/Solids.json."""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector
from scipy.spatial import ConvexHull

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hair  # noqa: E402

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
src = sys.argv[sys.argv.index("--") + 1]
B = lambda v: Vector((v[1], -v[0], v[2]))  # stage (x forward, y left) to Blender's (nose to -Y)
scene = json.load(open(os.path.join(ROOT, "tools/story/OrdoHistoria.scene.json"), encoding="utf-8"))[0]
parts = {p["part"]: p for p in scene["actor"]["parts"]}


def load():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    found = {}
    for name in ("OrdoFigure", "OrdoCabinet"):
        old = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=f"{src}/{name}/{name}.glb")
        bpy.context.view_layer.update()
        for o in [o for o in bpy.data.objects if o not in old and o.type == "MESH"]:
            o.data.transform(o.matrix_world)

            o.parent = None
            o.matrix_world = Matrix()

            found[(name, o.name.split(".")[0].split("_")[-1])] = o
    for o in [o for o in bpy.data.objects if o.type != "MESH"]:
        bpy.data.objects.remove(o)
    return found


def lay_hair(on):
    """Her hair is thousands of strands and has a small sheet of its own, so it never goes through the painter."""
    o = hair.build(src)
    for q in bpy.data.objects:  # the importer leaves everything selected
        q.select_set(q in (on, o))
    bpy.context.view_layer.objects.active = on
    bpy.ops.object.join()
    on.select_set(False)


def write(name):
    os.makedirs(f"{src}/{name}", exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=f"{src}/{name}/{name}.glb", export_format="GLB", export_image_format="AUTO", export_yup=True)
    print("EXPORT", name, sorted(o.name for o in bpy.data.objects), os.path.getsize(f"{src}/{name}/{name}.glb") // 2 ** 20, "MB", flush=True)


F = load()
print(sorted(F))
for (model, part), o in F.items():
    o.name = part if model == "OrdoFigure" else "Body_Cabinet"
    assert part in parts, part
lay_hair(F[("OrdoFigure", "Head")])
write("OrdoHistoriaParts")

F = load()
lay_hair(F[("OrdoFigure", "Head")])
first = {k: v for k, v in scene["shots"][0]["tracks"].items() if k.startswith("pose:")}


def pose(part):
    """Where the scene's first frame has this part, so that nothing jumps when its moving copy takes over."""
    p = parts[part]
    a = [math.radians(first.get(f"pose:{part}:{k}", [[0, 0]])[0][1]) for k in ("pitch", "yaw", "roll")]
    at = B(p["pivot"])
    m = Matrix.Translation(at) @ Matrix.Rotation(a[1], 4, "Z") @ Matrix.Rotation(a[0], 4, "X") @ Matrix.Translation(-at)
    return pose(p["parent"]) @ m if p["parent"] else m


for (model, part), o in F.items():
    if model == "OrdoFigure":
        o.data.transform(pose(part))
write("OrdoHistoria")

P = np.array([v.co[:] for o in F.values() for v in o.data.vertices]) * (1, -1, 1)  # Blender's -y is the game's north


def hull(lo, hi, most=14):
    q = P[np.all((P >= lo) & (P <= hi), 1)]
    v = q[ConvexHull(q).vertices]
    keep = [int(np.argmax(v[:, 2]))]
    d = np.linalg.norm(v - v[keep[0]], axis=1)
    while len(keep) < min(most, len(v)):
        keep.append(int(np.argmax(d)))
        d = np.minimum(d, np.linalg.norm(v - v[keep[-1]], axis=1))
    out = v[keep].round(2)
    ConvexHull(out)
    return [float(a) for a in out.reshape(-1)]


W = 9.0
# north is her front: the cabinet, its ducts, then she and the chair from the floor up
hulls = [hull([-W, -W, 0], [W, -.27, 2.2]), hull([-W, -W, 2.18], [W, -.27, W]), hull([-W, -.24, 0], [W, W, .20]), hull([-W, -.24, .15], [W, W, .50]),
         hull([-W, -.24, .45], [W, W, .72]), hull([-.35, -.20, .65], [.35, W, .90]), hull([-.35, -.20, .85], [.35, .30, 1.16]), hull([-.13, -.12, 1.10], [.13, .35, W])]
path = os.path.join(ROOT, "data/defs/Solids/Solids.json")
lines = [ln for ln in open(path, encoding="utf-8").read().split("\n") if '"defName":"OrdoHistoria"' not in ln]
at = next(i for i, ln in enumerate(lines) if '"defName":"' in ln and ln.split('"')[3] > "OrdoHistoria")
lines.insert(at, "  " + json.dumps(dict(defName="OrdoHistoria", source="mesh", hulls=hulls), separators=(",", ":")) + ",")
json.loads("\n".join(lines))
open(path, "w", encoding="utf-8").write("\n".join(lines))
print("SOLIDS", [[round(f(h[i::3]), 2) for i in range(3) for f in (min, max)] for h in hulls])
