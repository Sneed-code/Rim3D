"""The game's pew, bed, dresser and end table as they are found in old places (run by build.py).

Their wood is swapped, part by part, for one shared weathered board (the sheet SX_OldWood of atlas.py, in metres, its grain
along each part and a different piece of it on each), their linen for a stained one (SX_OldLinen); knobs, hinges and what lies on
them keep the model's own texture. A few parts are gone, slipped or hanging."""
import math
import random

import bpy
from mathutils import Matrix, Vector

WOOD_METRES = 1.1
LINEN_METRES = 1.6


def colours(o):
    """For each face, the model's own colour in its middle (0 to 1, as painted) and how metallic it is."""
    pics = {}
    for m in o.data.materials:
        base = metal = None
        for n in m.node_tree.nodes:
            if n.type == "TEX_IMAGE" and n.image:
                small = n.image.copy()
                small.scale(256, 256)
                px = list(small.pixels)
                if "BaseColor" in n.image.name:
                    base = px
                elif "ORM" in n.image.name:
                    metal = px
        pics[m.name] = (base, metal)
    uv = o.data.uv_layers.active.data
    out = []
    for p in o.data.polygons:
        base, metal = pics[o.data.materials[p.material_index].name]
        u = sum(uv[i].uv[0] for i in p.loop_indices) / p.loop_total
        v = sum(uv[i].uv[1] for i in p.loop_indices) / p.loop_total
        k = (min(255, max(0, int((v % 1) * 256))) * 256 + min(255, max(0, int((u % 1) * 256)))) * 4
        out.append((tuple(base[k:k + 3]) if base else (0.5, 0.5, 0.5), metal[k + 2] if metal else 0.0))
    return out


def lay(o, faces, lo, hi, metres, r, slot):
    """Box-projected UVs in metres, v along the part's longest side (the scans' grain runs up the picture)."""
    size = hi - lo
    long = max(range(3), key=lambda k: size[k])
    shift = Vector((r.random(), r.random()))
    flip = r.choice((-1, 1))
    uv = o.data.uv_layers.active.data
    w = o.matrix_world
    turn = w.to_3x3()
    for f in faces:
        p = o.data.polygons[f]
        n = turn @ p.normal
        side = max(range(3), key=lambda k: abs(n[k]))
        rest = [k for k in range(3) if k != side]
        along = long if long in rest else rest[0]
        across = next(k for k in rest if k != along)
        for i in p.loop_indices:
            q = w @ o.data.vertices[o.data.loops[i].vertex_index].co
            # The depth goes in too, so that a board's edge does not repeat its face.
            uv[i].uv = (shift[0] + (q[across] + 0.37 * side) / metres, shift[1] + flip * q[along] / metres)
        p.material_index = slot


def old(b, source, name, gone, slipped, linen=False):
    """gone: how many of the small loose boards are missing; slipped: how many hang at an angle."""
    r = random.Random(name)
    b.load(source, {"": f"SX_{source}Paint"})
    if len([o for o in bpy.data.objects if o.type == "MESH"]) > 1:
        bpy.ops.object.select_all(action="DESELECT")
        for o in [o for o in bpy.data.objects if o.type == "MESH"]:
            o.select_set(True)
            bpy.context.view_layer.objects.active = o
        bpy.ops.object.join()
    o = next(o for o in bpy.data.objects if o.type == "MESH")
    o.data.uv_layers.active.name = "UV0"
    paint = colours(o)
    for i in {n.image for n in o.data.materials[0].node_tree.nodes if n.type == "TEX_IMAGE" and n.image}:
        i.scale(1024, 1024)  # only small things keep it
    o.data.materials.append(b.sheet_material("SX_OldWood"))
    wood = len(o.data.materials) - 1
    if linen:
        o.data.materials.append(b.sheet_material("SX_OldLinen"))
    boards = []
    for faces, lo, hi in b.islands(o):
        c = [sum(paint[f][0][k] for f in faces) / len(faces) for k in range(3)]
        if sum(paint[f][1] for f in faces) / len(faces) > 0.4:
            continue  # metal
        size = hi - lo
        soft = linen and len(faces) > 900  # the bedding is modelled far finer than the frame
        if soft and c[0] > c[1]:
            lay(o, faces, lo, hi, LINEN_METRES, r, wood + 1)
            continue
        if soft or c[1] > c[0] * 1.02 or max(c) < 0.12:
            continue  # blankets, books and what else lies on it keep their own
        lay(o, faces, lo, hi, WOOD_METRES, r, wood)
        dims = sorted(size)
        if len(faces) < 200 and 0.25 < dims[2] < 0.5 and dims[1] < 0.2 and dims[0] < 0.13 and lo.z > 0.4:
            boards.append((faces, lo, hi))
    r.shuffle(boards)
    back = o.matrix_world.to_3x3().inverted()
    for faces, lo, hi in boards[gone:gone + slipped]:
        foot = Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z))
        size = hi - lo
        thin = min(range(3), key=lambda k: size[k])
        axis = Vector([1.0 if k == thin else 0.0 for k in range(3)])
        spin = Matrix.Translation(foot) @ Matrix.Rotation(math.radians(r.choice((-1, 1)) * r.uniform(6, 15)), 4, axis) @ Matrix.Translation(-foot)
        for i in {v for f in faces for v in o.data.polygons[f].vertices}:
            q = o.matrix_world @ o.data.vertices[i].co
            o.data.vertices[i].co += back @ (spin @ q - q)
    print("OLD", name, "boards", len(boards), "wood", sum(p.material_index == wood for p in o.data.polygons), "of", len(o.data.polygons))
    b.remove_faces(o, sorted(f for faces, _, _ in boards[:gone] for f in faces))
    o.name = name
    b.export(name)


def furniture(b):
    old(b, "Pew", "SX_PewOld", 2, 2)       # brings the wood's pictures for the others: first in codex_art.json
    old(b, "Bed", "SX_BedOld", 0, 0, True)  # brings the linen's
    old(b, "Dresser", "SX_DresserOld", 0, 0)
    old(b, "EndTable", "SX_EndTableOld", 0, 0)
