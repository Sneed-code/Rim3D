"""The game's server rack and growth vat as they are found in old places (run by build.py)."""
import math
import random

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

RACK = {"Main": "ServerRack_0", "HexMesh": "ServerRack_1", "Glass": "ServerRack_2"}
VAT = {"Industrial": "GrowthVat_0", "Fluid": "GrowthVat_Glow", "Glass": "GrowthVat_1"}
# The shelves of the rack that hold one machine each: bottom and top, metres.
UNITS = [(0.383, 0.467), (0.472, 0.556), (0.561, 0.644), (0.649, 0.689), (0.694, 0.734), (0.738, 0.778), (1.005, 1.089), (1.094, 1.134), (1.138, 1.178), (1.183, 1.267),
         (1.272, 1.356), (1.361, 1.444), (1.628, 1.711)]


def uv_at(o, face):
    """The middle of a face's place on the texture: a cable drawn there takes that cable's colour."""
    p = o.data.polygons[face]
    uv = o.data.uv_layers.active.data
    return tuple(sum(uv[i].uv[k] for i in p.loop_indices) / p.loop_total for k in range(2))


def in_unit(pieces, z0, z1):
    return [f for f, lo, hi in pieces if len(f) != 144 and lo.z >= z0 - 0.006 and hi.z <= z1 + 0.006 and lo.x > -0.262 and hi.x < 0.262]


def join(name):
    bpy.ops.object.select_all(action="DESELECT")
    objects = [o for o in bpy.data.objects if o.type == "MESH"]
    for o in objects:
        o.select_set(True)
        if o.data.uv_layers.active:
            o.data.uv_layers.active.name = "UV0"
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    bpy.context.view_layer.objects.active.name = name


def hanging(b, body, pieces, r, how_many, front):
    """Patch cables pulled out of the switch, hanging to the floor in front of the machine."""
    cables = [f for f, lo, hi in pieces if len(f) == 144 and lo.y < -0.36]
    for i in range(how_many):
        u = uv_at(body, cables[i % len(cables)][60])
        p = b.Piece(body.data.materials[0])
        x = r.uniform(-0.19, 0.19)
        z = r.choice((0.86, 0.95, 1.14, 1.4))
        x1 = x + r.uniform(-0.12, 0.12)
        out = front - r.uniform(0.02, 0.07)
        pts = [Vector((x, -0.33, z)), Vector((x, -0.4, z + 0.01)), Vector((x, out, z - 0.09)), Vector(((x + x1) / 2, out - 0.01, z * 0.55)), Vector((x1, out, r.uniform(0.02, 0.35)))]
        if pts[-1].z < 0.15:
            pts[-1].z = 0.006
            pts += [Vector((x1 + r.uniform(-0.1, 0.1), out - 0.02, 0.006)), Vector((x1 + r.uniform(-0.2, 0.2), out + 0.03, 0.006))]
        b.tube(p, pts, r.choice((0.0035, 0.0035, 0.005)), lambda t, k, c=u: c)
        o = p.object(f"hang{i}")
        bmesh_weld(o)


def bmesh_weld(o):
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.00005)
    bm.to_mesh(o.data)
    bm.free()


def rack(b, name, gone, pulled, side_off, cables):
    r = random.Random(name)
    parts = b.load("ServerRack", RACK)
    body = parts["ServerRack_Body"]
    for n, o in parts.items():
        if n != "ServerRack_Body":
            bpy.data.objects.remove(o)
    pieces = b.islands(body)
    for z0, z1, by in pulled:
        for f in in_unit(pieces, z0, z1):
            b.shift_faces(body, f, (0, -by, 0))
    hanging(b, body, pieces, r, cables, -0.41)
    out = [i for k in gone for f in in_unit(pieces, *UNITS[k]) for i in f]
    if side_off:
        # The left side panel with its louvres.
        out += [i for f, lo, hi in pieces if hi.x < -0.297 and hi.y - lo.y > 0.4 and lo.z > 0.1 for i in f]
    b.remove_faces(body, sorted(set(out)))
    join(name)
    b.strip_images()
    b.export(name)


def dry_vat(b):
    parts = b.load("GrowthVat", VAT)
    body = parts["Body"]
    fluid = next(o for n, o in parts.items() if n.startswith("Fluid"))
    pieces = b.islands(body)
    base = max((p for p in pieces if p[2].z < 0.1), key=lambda p: len(p[0]))
    dark = uv_at(body, base[0][5])
    bpy.data.objects.remove(fluid)
    glass = next(i for i, m in enumerate(body.data.materials) if m.name == "GrowthVat_1")
    bm = bmesh.new()
    bm.from_mesh(body.data)
    w = body.matrix_world
    # A hole knocked through the front of the glass, as jagged as the triangles are small.
    for _ in range(4):
        near = [f for f in bm.faces if f.material_index == glass and (w @ f.calc_center_median()).y < -0.33 and max((w @ v.co).z for v in f.verts) > 0.75]
        edges = {e for f in near for e in f.edges if e.calc_length() > 0.035}
        if edges:
            bmesh.ops.subdivide_edges(bm, edges=list(edges), cuts=1, use_grid_fill=True)
            bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if f.material_index == glass and len(f.verts) > 4])
    hole = []
    for f in bm.faces:
        if f.material_index != glass:
            continue
        c = w @ f.calc_center_median()
        a = math.atan2(c.x, -(c.y + 0.285))
        d = math.hypot((a - 0.12) / 0.75, (c.z - 1.22) / 0.36)
        spokes = 0.22 * noise.noise(Vector((math.atan2(c.z - 1.22, a - 0.12) * 2.6, 3.0, 0))) + 0.1 * noise.noise(Vector((c.x * 14, c.z * 14, 1)))
        if c.y < -0.3 and d < 0.8 + spokes:
            hole.append(f)
    bmesh.ops.delete(bm, geom=hole, context="FACES")
    bm.to_mesh(body.data)
    bm.free()
    # What the liquid left: a crust on the bottom.
    p = b.Piece(body.data.materials[0])
    rings = []
    for k, rad in enumerate((0.0, 0.1, 0.2, 0.29, 0.33)):
        rings.append([Vector((rad * math.cos(q), rad * math.sin(q) - 0.285, 0.478 + (0.018 if k == 4 else 0.006) + 0.014 * noise.noise(Vector((rad * 14 * math.cos(q), rad * 14 * math.sin(q), 5)))))
                      for q in (2 * math.pi * i / 28 for i in range(28))])
    for lo, hi in zip(rings, rings[1:]):
        for i in range(28):
            j = (i + 1) % 28
            pts = [hi[i], hi[j], lo[j], lo[i]] if lo[i] != lo[j] else [hi[i], hi[j], lo[i]]
            p.face(pts, [dark] * len(pts), True)
    bmesh_weld(p.object("crust"))
    join("SX_VatDry")
    b.strip_images()
    b.export("SX_VatDry")


def machines(b):
    rack(b, "SX_RackOpen", [4, 9], [(0.472, 0.556, 0.05), (1.094, 1.134, 0.03), (1.361, 1.444, 0.06)], False, 7)
    rack(b, "SX_RackGutted", [0, 2, 3, 5, 6, 8, 9, 10, 12], [(1.361, 1.444, 0.04)], True, 11)
    dry_vat(b)
