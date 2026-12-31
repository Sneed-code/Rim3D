"""From the two painted halves (tools/lab_grave/make.py) to the game's files: python3 core_export.py -- <folder with the GLBs>

ShipCore.glb       the housing with the core in it, shut, its arm hanging as in the scene's first frame: what stands in the wreck
ShipCoreEmpty.glb  the same after the scene: open, no core, no light in the eye
ShipCoreParts.glb  one object for each part the scene moves, each modelled where it belongs
and the measured shapes of the first two in data/defs/Solids/Solids.json."""
import json
import math
import os
import sys

import bpy
import bmesh  # (bpy first: it brings bmesh)
import numpy as np
from mathutils import Matrix, Vector
from scipy.spatial import ConvexHull

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
src = sys.argv[sys.argv.index("--") + 1]
B = lambda v: Vector((v[1], -v[0], v[2]))  # stage (x forward, y left) to Blender's (nose to -Y)
scene = json.load(open(os.path.join(ROOT, "data/defs/Scenes/ShipCore.json"), encoding="utf-8"))[0]
parts = {p["part"]: p for p in scene["actor"]["parts"]}


def load():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    found = {}
    for name in ("ShipCoreHousing", "ShipCoreParts"):
        old = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=f"{src}/painted/{name}/{name}.glb")
        bpy.context.view_layer.update()
        for o in [o for o in bpy.data.objects if o not in old and o.type == "MESH"]:
            o.data.transform(o.matrix_world)
            o.parent = None
            o.matrix_world = Matrix()
            part = o.name.split(".")[0].split("_")[-1]
            assert part in parts, o.name
            o.name = part
            found[part] = o
    for o in [o for o in bpy.data.objects if o.type != "MESH"]:
        bpy.data.objects.remove(o)
    assert set(found) == set(parts), sorted(found)
    return found


def write(name):
    os.makedirs(f"{src}/{name}", exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=f"{src}/{name}/{name}.glb", export_format="GLB", export_image_format="AUTO", export_yup=True)
    print("EXPORT", name, sorted(o.name for o in bpy.data.objects), os.path.getsize(f"{src}/{name}/{name}.glb") // 2 ** 20, "MB", flush=True)


def track(part, turn, last):
    """What the scene has this part at, in its first frame or its last: nothing jumps when one takes over from the other."""
    v = 0.0
    for shot in scene["shots"]:
        keys = shot["tracks"].get(f"pose:{part}:{turn}")
        if keys:
            v = keys[-1 if last else 0][1]
        if not last:
            break
    return math.radians(v)


def pose(part, last):
    p = parts[part]
    pitch, yaw, roll = (track(part, k, last) for k in ("pitch", "yaw", "roll"))
    at = B(p["pivot"])
    # as UFilmSubsystem::MoveParts: a nod is down and forwards, a turn to its left, a tilt to its left
    m = Matrix.Translation(at) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(pitch, 4, "X") @ Matrix.Rotation(roll, 4, "Y") @ Matrix.Translation(-at)
    return pose(p["parent"], last) @ m if p["parent"] else m


def hulls_of(found):
    P = np.array([v.co[:] for o in found.values() for v in o.data.vertices]) * (1, -1, 1)  # Blender's -y is the game's north
    W = 9.0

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
    # north is its front: the cabinet, its ducts, the well's foot and drum; the arm is thin and the cable lies flat on the deck
    return [hull([-W, -W, 0], [W, -.27, 2.2]), hull([-W, -W, 2.18], [W, -.27, W]), hull([-.42, -.17, 0], [.42, .67, .12], 20), hull([-.37, -.12, .10], [.37, .62, 1.02], 24)]


def solids(name, hulls):
    path = os.path.join(ROOT, "data/defs/Solids/Solids.json")
    lines = [ln for ln in open(path, encoding="utf-8").read().split("\n") if f'"defName":"{name}"' not in ln]
    at = next(i for i, ln in enumerate(lines) if '"defName":"' in ln and ln.split('"')[3] > name)
    lines.insert(at, "  " + json.dumps(dict(defName=name, source="mesh", hulls=hulls), separators=(",", ":")) + ",")
    json.loads("\n".join(lines))
    open(path, "w", encoding="utf-8").write("\n".join(lines))
    print("SOLIDS", name, [[round(f(h[i::3]), 2) for i in range(3) for f in (min, max)] for h in hulls])


load()
write("ShipCoreParts")

F = load()
for part, o in F.items():
    o.data.transform(pose(part, False))
solids("ShipCore", hulls_of(F))
write("ShipCore")

F = load()
bpy.data.objects.remove(F.pop("Core"))
bm = bmesh.new()  # the small light far inside its eye went with it
bm.from_mesh(F["Eye"].data)
eye = Vector(parts["Eye"]["pivot"])
gone = [f for f in bm.faces if all((B(eye + Vector((.1020, 0, 0))) - v.co).length < .0092 and -v.co.y > eye.x + .1016 for v in f.verts)]
assert len(gone) > 20, len(gone)
bmesh.ops.delete(bm, geom=gone, context="FACES")
bm.to_mesh(F["Eye"].data)
for part, o in F.items():
    o.data.transform(pose(part, True))
solids("ShipCoreEmpty", hulls_of(F))
write("ShipCoreEmpty")
