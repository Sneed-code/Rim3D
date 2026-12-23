"""The imperial ship as game models: every piece, gun part and room as GLB, and the whole ship far away in three detail levels.

    python3 export_models.py <out folder> [--only bow,IS_TurretHeavy_Yaw] [--part 0/3]     then once: python3 export_models.py <out folder> --join

Slots are named by material (IS_White ...); the sheets of make_sheets.py and make_detail.py go on them. The second and third UV
layers (Plate, PlateSize) place the shared plate detail, which the art commandlet reads.
Nanite picks the detail of the pieces by itself, so they are written once, at their finest. ship.json lists each piece with its
triangles and size, and where every copy stands (4 x 3 numbers, metres, front to -Y); a mirrored copy has a negative side.
"""
import argparse
import glob
import json
import os
import sys

import bpy  # noqa: I001
import bmesh

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import inside  # noqa: E402
import scene  # noqa: E402
import ship  # noqa: E402

FAR = 9000                                                                              # triangles of the whole ship seen from the city


def sources():
    """name -> mesh maker"""
    out = {"IS_" + n: (lambda n=n: ship.PIECES[n]().mesh()) for n in ship.PIECES}
    for g, f in ship.GUNS.items():
        for p, (k, _, _) in f().items():
            if k.f:
                out[k.name] = k.mesh
    for r, f in inside.ROOMS.items():
        out[f"IS_Room_{r}"] = lambda f=f: f().mesh()
    for n, f in inside.passages.PIECES.items():                                         # what joins the rooms (deck_plan.py says where)
        out[n] = lambda f=f: f().mesh()
    return out


def thin(me, want, tiny):
    """A copy without parts smaller than `tiny` metres, then reduced to about `want` triangles."""
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    if tiny:
        seen, drop = set(), []
        for v in bm.verts:
            if v in seen:
                continue
            stack, part = [v], []
            seen.add(v)
            while stack:
                q = stack.pop()
                part.append(q)
                for e in q.link_edges:
                    o = e.other_vert(q)
                    if o not in seen:
                        seen.add(o)
                        stack.append(o)
            if max(max(q.co[i] for q in part) - min(q.co[i] for q in part) for i in range(3)) < tiny:
                drop += part
        if len(drop) < .9 * len(bm.verts):
            bmesh.ops.delete(bm, geom=drop, context="VERTS")
    left = len(bm.faces)
    out = me.copy()
    bm.to_mesh(out)
    bm.free()
    if want and left > want * 1.05 and left > 60:
        o = bpy.data.objects.new("thin", out)
        bpy.context.scene.collection.objects.link(o)
        d = o.modifiers.new("d", "DECIMATE")
        d.ratio = max(.005, want / left)
        out = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
        bpy.data.objects.remove(o)
    return out


def tris(me):
    me.calc_loop_triangles()
    return len(me.loop_triangles)


def write(me, name, path):
    me.validate()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    bpy.context.view_layer.update()
    for q in bpy.context.view_layer.objects:
        q.select_set(q is o)
    bpy.context.view_layer.objects.active = o
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True, export_materials="EXPORT",                                 # PLACEHOLDER drops the slots' names
                              export_vertex_color="ACTIVE", export_all_vertex_colors=True)
    bpy.data.objects.remove(o)


def rows(m):
    return [round(v, 4) for r in m[:3] for v in r]


def one(name, me, out):
    size = [max(v.co[i] for v in me.vertices) - min(v.co[i] for v in me.vertices) for i in range(3)]
    got = [tris(me)]
    write(me, name, f"{out}/{name}_LOD0.glb")
    print(name, got, flush=True)
    return dict(triangles=got, size=[round(v, 2) for v in size])


def far(out):
    """The whole ship as one light model, guns level."""
    inside.orn.PLAIN.append(1)
    pieces, guns, _ = ship.layout()
    bm = bmesh.new()
    mats, thinned = [], {}

    def lay(key, me, m):
        if key not in thinned:
            thinned[key] = thin(me, max(40, tris(me) * .06), .9)
        q = thinned[key].copy()
        q.transform(m)
        if m.determinant() < 0:
            q.flip_normals()
        n0 = len(bm.faces)
        bm.from_mesh(q)
        bm.faces.ensure_lookup_table()
        idx = []
        for s in q.materials:
            if s not in mats:
                mats.append(s)
            idx.append(mats.index(s))
        for f in bm.faces[n0:]:
            f.material_index = idx[f.material_index]

    for n, m in pieces:
        if n != "fighter":
            lay(n, scene.piece(n)[0], m)
    for g, m, _, _, _ in guns:
        parts = {p: (k, piv, par) for p, (k, piv, par) in ship.GUNS[g]().items()}
        for p, w in scene.gun_places(parts, m).items():
            if parts[p][0].f:
                lay((g, p), parts[p][0].mesh(), w)
    me = bpy.data.meshes.new("IS_ShipFar")
    bm.to_mesh(me)
    bm.free()
    for s in mats:
        me.materials.append(s)
    got = []
    for n, want in enumerate((FAR * 4, FAR, FAR // 5)):
        q = thin(me, want, (0, 2.0, 4.5)[n])                                             # small loose parts go first
        got.append(tris(q))
        write(q, "IS_ShipFar", f"{out}/IS_ShipFar_LOD{n}.glb")
    inside.orn.PLAIN.clear()
    print("IS_ShipFar", got, flush=True)
    return dict(triangles=got)


def rooms():
    """The lamps of each room: place, size, way it shines, watts of the preview, colour."""
    out = {}
    for r, f in inside.ROOMS.items():
        inside.LAMPS.clear()
        f()
        out[r] = dict(model=f"IS_Room_{r}", lamps=[dict(at=[round(v, 2) for v in p], size=[round(x, 2), round(y, 2)], way=[round(v, 3) for v in d], watts=round(w, 1), colour=list(c))
                                                 for p, x, y, d, w, c in inside.LAMPS])
    return out


def main():
    p = argparse.ArgumentParser()
    p.add_argument("out")
    p.add_argument("--only", default="")
    p.add_argument("--part", default="0/1")
    p.add_argument("--join", action="store_true")
    a = p.parse_args()
    os.makedirs(a.out, exist_ok=True)
    if a.join:
        got = {}
        for f in sorted(glob.glob(f"{a.out}/ship.*.part.json")):
            got.update(json.load(open(f)))
        pieces, guns, _ = ship.layout()
        G = {g: {q: dict(model=k.name if k.f else None, pivot=[round(v, 3) for v in piv], on=par) for q, (k, piv, par) in f().items()} for g, f in ship.GUNS.items()}
        json.dump(dict(models=got, fire=[dict(at=[round(v, 3) for v in p], radius=r, power=w) for p, r, w in ship.fires()], fighterFire=dict(at=[1.95, 4.6, .1], radius=.42, power=1.6), rooms=rooms(), pieces=[dict(model="IS_" + n, at=rows(m)) for n, m in pieces if n != "fighter"],
                       guns=[dict(gun=g, name=t, at=rows(m)) for g, m, _, _, t in guns], gunParts=G), open(f"{a.out}/ship.json", "w"), separators=(",", ":"))
        near = sum(got["IS_" + n]["triangles"][0] for n, _ in pieces if n != "fighter")
        print("models", len(got), "placed pieces", len(pieces), "guns", len(guns), "triangles of the pieces up close", near)
        return
    bpy.ops.wm.read_factory_settings(use_empty=True)
    i, n = (int(v) for v in a.part.split("/"))
    src = sources()
    names = [q for q in (a.only.split(",") if a.only else sorted(src) + ["IS_ShipFar"])][i::n]
    done = {q: far(a.out) if q == "IS_ShipFar" else one(q, src[q](), a.out) for q in names}
    json.dump(done, open(f"{a.out}/ship.{i}.part.json", "w"))


if __name__ == "__main__":
    main()
