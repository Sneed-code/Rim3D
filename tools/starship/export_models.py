"""The starship as game models: every piece, room, gun part, dock piece and carried part as GLB, and data/ships/starship.json.

    python3 tools/starship/export_models.py <out folder> [--only SS_Nose,SS_Crane] [--part 0/3]     then: ... <out folder> --join

Same shape as the imperial cruiser's (tools/imperial/export_models.py), so one commandlet and one drawing code serve both. New
here: each piece carries the `section` of the build it belongs to, and `scaffold` lists what stands in the dock before the plating is on.
"""
import argparse
import glob
import importlib.util
import json
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import hull  # noqa: E402
import props  # noqa: E402
import rooms  # noqa: E402

sys.path.insert(1, os.path.join(HERE, "..", "imperial"))


def imperial(name):
    spec = importlib.util.spec_from_file_location("imperial_" + name, os.path.join(HERE, "..", "imperial", name + ".py"))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


own = sys.modules.pop("scene", None)
sys.path.insert(0, os.path.join(HERE, "..", "imperial"))                                # its export_models means its own `scene`
E = imperial("export_models")
sys.path.pop(0)

FAR = 6000
# Where each engine burns: middle of the bell's mouth, its radius in metres, how strong.
FIRES = hull.fires


def sources():
    out = {n: (lambda f=f: f().mesh()) for n, f in {**hull.PIECES, **props.PROPS}.items()}
    for f in hull.GUNS.values():
        for k, _, _ in f().values():
            if k.f:
                out[k.name] = k.mesh
    out.update({n: (lambda f=f: f().mesh()) for n, f in rooms.ROOMS.items()})
    out.update({n: k.mesh for n, (k, _) in rooms.door_parts().items()})
    return out


def far(out):
    """The whole ship as one light model."""
    import bmesh
    pieces, guns = hull.layout()
    bm, mats, made = bmesh.new(), [], {}

    def lay(key, make, m):
        if key not in made:
            me = make()
            made[key] = E.thin(me, max(40, E.tris(me) * .08), .5)
        q = made[key].copy()
        q.transform(m)
        if m.determinant() < 0:
            q.flip_normals()
        n0 = len(bm.faces)
        bm.from_mesh(q)
        bm.faces.ensure_lookup_table()
        for s in q.materials:
            if s not in mats:
                mats.append(s)
        idx = [mats.index(s) for s in q.materials]
        for f in bm.faces[n0:]:
            f.material_index = idx[f.material_index]

    for n, m, _ in pieces:
        lay(n, lambda n=n: hull.PIECES[n]().mesh(), m)
    for g, m, *_ in guns:
        parts = hull.GUNS[g]()
        for p, w in E.scene.gun_places(parts, m).items():
            if parts[p][0].f:
                lay((g, p), parts[p][0].mesh, w)
    me = bpy.data.meshes.new("SS_ShipFar")
    bm.to_mesh(me)
    bm.free()
    for s in mats:
        me.materials.append(s)
    got = []
    for n, want in enumerate((FAR * 4, FAR, FAR // 5)):
        q = E.thin(me, want, (0, .8, 2.0)[n])
        got.append(E.tris(q))
        E.write(q, "SS_ShipFar", f"{out}/SS_ShipFar_LOD{n}.glb")
    print("SS_ShipFar", got, flush=True)
    return dict(triangles=got)


def main():
    a = argparse.ArgumentParser()
    a.add_argument("out")
    a.add_argument("--only", default="")
    a.add_argument("--part", default="0/1")
    a.add_argument("--join", action="store_true")
    a = a.parse_args()
    os.makedirs(a.out, exist_ok=True)
    if a.join:
        got = {}
        for f in sorted(glob.glob(f"{a.out}/ship.*.part.json")):
            got.update(json.load(open(f)))
        pieces, guns = hull.layout()
        parts = {g: {q: dict(model=k.name if k.f else None, pivot=[round(v, 3) for v in piv], on=par) for q, (k, piv, par) in f().items()} for g, f in hull.GUNS.items()}
        doc = dict(models=got, fire=[dict(at=[round(v, 3) for v in p], radius=r, power=w, way=way) for p, r, w, way in FIRES()], rooms={},
                   pieces=[dict(model=n, at=E.rows(m), section=s) for n, m, s in pieces],
                   scaffold=[dict(model="SS_Keel", at=E.rows(hull.T()), section="frame"), dict(model="SS_Frame", at=E.rows(hull.T()), section="frame")],
                   guns=[dict(gun=g, name=t, at=E.rows(m)) for g, m, _, _, t in guns], gunParts=parts,
                   stumps=[dict(lost=n, at=E.rows(m)) for n, m in hull.stumps()])
        path = os.path.join(HERE, "..", "..", "data", "ships", "starship.json")
        with open(path, "w", newline="\n") as f:
            json.dump(doc, f, separators=(",", ":"))
            f.write("\n")
        print("models", len(got), "pieces", len(pieces), "guns", len(guns), "triangles up close", sum(got[n]["triangles"][0] for n, _, _ in pieces))
        return
    bpy.ops.wm.read_factory_settings(use_empty=True)
    i, n = (int(v) for v in a.part.split("/"))
    src = sources()
    names = (a.only.split(",") if a.only else sorted(src) + ["SS_ShipFar"])[i::n]
    json.dump({q: far(a.out) if q == "SS_ShipFar" else E.one(q, src[q](), a.out) for q in names}, open(f"{a.out}/ship.{i}.part.json", "w"))


if __name__ == "__main__":
    main()
