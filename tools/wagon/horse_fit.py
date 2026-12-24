"""Fits what a horse wears to the horse the game draws, over whole clips (Blender / bpy, no Unreal).

    python3 -I tools/wagon/horse_fit.py measure <AkhalTekeCoat.glb>                 writes horse_outline.json beside this file
    python3 -I tools/wagon/horse_fit.py test <AkhalTekeCoat.glb> <pack folder>      depth and gap of PackLoad and Harness, every clip

Everything is seen from the piece, which follows the bone the saddle rides on (ASimAnimalActor::GetBackNow). The outline is the
furthest the coat reaches in any frame of standing, walking and trotting, so what is laid on it is never inside the horse.
x is ahead, z up, metres, at the size the model has.
"""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
BONE = "DEF-spine_02"
CLIPS = ("Idle", "Walk", "Trot")
FRAMES = 12
MIDDLE = 1.20                                       # the height the outline is measured round
XS = [round(-1.10 + .05 * i, 2) for i in range(33)]
ROUND = list(range(0, 181, 10))                     # 0 up, 90 the side, 180 down
CHEST_X, CHEST_Z = .20, (1.00, 1.05, 1.10, 1.15, 1.20)
CHEST = list(range(0, 91, 10))                      # 0 ahead, 90 the side


def load(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=path)
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    horse = max((o for o in bpy.data.objects if o.type == "MESH"), key=lambda o: len(o.data.vertices))
    return arm, horse


def frames(arm, horse):
    """The coat as the piece sees it, frame by frame: clip, frame, tree, corners."""
    coat = {i for i, m in enumerate(horse.data.materials) if "Coat" in m.name}
    rest = arm.matrix_world @ arm.data.bones[BONE].matrix_local
    for clip in CLIPS:
        act = bpy.data.actions[clip]
        arm.animation_data.action = act
        if getattr(act, "slots", None):
            arm.animation_data.action_slot = act.slots[0]
        first, last = act.frame_range
        for f in np.linspace(first, last, FRAMES, endpoint=False):
            bpy.context.scene.frame_set(int(f), subframe=float(f - int(f)))
            back = (arm.matrix_world @ arm.pose.bones[BONE].matrix @ rest.inverted()).inverted()
            e = horse.evaluated_get(bpy.context.evaluated_depsgraph_get())
            m = e.to_mesh()
            k = back @ e.matrix_world
            tree = BVHTree.FromPolygons([k @ v.co for v in m.vertices], [tuple(p.vertices) for p in m.polygons if p.material_index in coat])
            yield clip, float(f), tree


def measure(path):
    arm, horse = load(path)
    hi, lo = np.zeros((len(XS), len(ROUND))), np.full((len(XS), len(ROUND)), 9.0)
    ch, cl = np.zeros((len(CHEST_Z), len(CHEST))), np.full((len(CHEST_Z), len(CHEST)), 9.0)

    def reach(tree, c, d, far):
        h = tree.ray_cast(c + d * far, -d, far)[0]
        return (h - c).length if h else 0.0
    for _, _, tree in frames(arm, horse):
        for grid, low, rows, cols, at, way, far in (
                (hi, lo, XS, ROUND, lambda x: Vector((0, -x, MIDDLE)), lambda s, a: Vector((s * math.sin(a), 0, math.cos(a))), .7),
                (ch, cl, CHEST_Z, CHEST, lambda z: Vector((0, -CHEST_X, z)), lambda s, a: Vector((s * math.sin(a), -math.cos(a), 0)), .9)):
            for i, r in enumerate(rows):
                for j, a in enumerate(cols):
                    for s in (-1, 1):
                        q = reach(tree, at(r), way(s, math.radians(a)), far)
                        if q:
                            grid[i, j], low[i, j] = max(grid[i, j], q), min(low[i, j], q)
    print("chest, furthest and how much it moves (mm)")
    for i, z in enumerate(CHEST_Z):
        print(z, ["%d/%d" % (ch[i, j] * 1000, (ch[i, j] - cl[i, j]) * 1000) for j in range(len(CHEST))])
    out = {"middle": MIDDLE, "x": XS, "round": ROUND, "reach": np.round(hi, 3).tolist(),
           "chest_x": CHEST_X, "chest_z": CHEST_Z, "chest": CHEST, "chest_reach": np.round(ch, 3).tolist()}
    with open(os.path.join(HERE, "horse_outline.json"), "w") as f:
        f.write(json.dumps(out) + "\n")


def test(path, pack):
    arm, horse = load(path)
    from wagon import HALF  # the width the pieces are made for
    with open(os.path.join(HERE, "..", "..", "data", "defs", "Rules", "ConvoyRules.json")) as f:
        back, half = json.load(f)[0]["backs"]["Horse"]
    wide = half / HALF
    place = Matrix.Translation((0, 0, back)) @ Matrix.Rotation(math.radians(-90), 4, "Z") @ Matrix.Diagonal((wide ** .5, wide, wide ** .5, 1))
    found = {}
    pieces = {}
    for name in ("PackLoad", "Harness"):
        old = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=os.path.join(pack, name, name + ".glb"))
        pts = []
        for o in set(bpy.data.objects) - old:
            if o.type == "MESH":
                for q in o.data.polygons:
                    pts += [(o.matrix_world @ o.data.vertices[v].co, o.data.materials[q.material_index].name.split(".")[0]) for v in q.vertices]
        pieces[name] = pts[::max(1, len(pts) // 12000)]
    ways = [Vector(d).normalized() for d in ((.31, .2, 1), (1, .13, .27), (-.9, .3, .4))]

    def inside(tree, q):
        odd = 0
        for d in ways:
            n, at = 0, q
            while n < 40:
                h = tree.ray_cast(at, d)[0]
                if h is None:
                    break
                n, at = n + 1, h + d * 1e-5
            odd += n % 2
        return odd >= 2
    for clip, f, tree in frames(arm, horse):
        for name, pts in pieces.items():
            for p, mat in pts:
                q = place @ p
                d = tree.find_nearest(q)[3]
                if d < .30 and inside(tree, q):
                    d = -d
                w = found.setdefault((name, mat, clip), [9.0, None, 0, 0, 9.0])
                w[2] += 1
                if d < -.006:
                    w[3] += 1
                if d < w[0]:
                    w[0], w[1] = d, (tuple(round(c, 2) for c in p), round(f))
    for (name, mat, clip), w in sorted(found.items()):
        print(f"{name:9} {mat:12} {clip:5} nearest {w[0] * 1000:6.0f} mm at {w[1]}, share more than 6 mm inside {100 * w[3] / w[2]:.1f} %")
    bad = [k for k, w in found.items() if w[0] < -.012]
    print("OK" if not bad else f"INSIDE THE HORSE: {bad}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.path.insert(0, HERE)
    if sys.argv[1] == "measure":
        measure(sys.argv[2])
    else:
        sys.exit(test(sys.argv[2], sys.argv[3]))
