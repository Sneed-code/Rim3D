"""
Builds the whole plant library: every recipe and every scanned plant, all ages, four detail levels.

  python3 -I tools/plants/build.py --atlas <atlas folder> --src <scan folders> --out <folder> [--only Name...]
writes meshes/SM_<Name>_<age>_<n>_LOD<0-3>.glb, textures/<atlas>_diff.png, _nor.jpg, _rough.jpg (only the ones used), and
data/defs/Rules/PlantModels.json: sizes, triangles and materials of every model.
"""
import argparse
import glob
import json
import os
import random
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import numpy as np  # noqa: E402

import kit  # noqa: E402
from recipes import RECIPES  # noqa: E402
from scans import LOW, SCANS, SOLIDS, WRAP  # noqa: E402

STILL = {"Snag", "FallenLog", "RootPlateStump", "BracketFungi", "ButtressFlange", "MangroveArch", "BreathingRoots", "LeafLitter", "BrownLitter", "FineLitter", *SOLIDS}  # no wind bends these
MAX_LOD0 = 120000  # triangles; a scan above this starts at its next detail level


def measure(b):
    v = b.arrays()[0]
    lo, hi = v.min(0), v.max(0)
    return {"top": round(float(hi[2]), 3), "bottom": round(float(lo[2]), 3), "radius": round(float(np.linalg.norm(v[:, :2], axis=1).max()), 3)}


def save(b, out, name, lod):
    b.glb(f"{out}/meshes/SM_{name}_LOD{lod}.glb")


def entry(name, builders):
    return {"mesh": "SM_" + name, **measure(builders[0]), "tris": [b.tris() for b in builders], "materials": [kit.mat_name(m) for m in builders[0].mats]}


def built(job):
    name, age, i, o = job
    kit.ATLAS = kit.Atlas(o.atlas)
    bs = []
    for lod in range(4):
        b = kit.Builder(lod)
        RECIPES[name]["fn"](b, random.Random(f"{name}{age}{i}"), age)
        save(b, o.out, f"{name}_{age}_{i}", lod)
        bs.append(b)
    return name, age, entry(f"{name}_{age}_{i}", bs)


def fbx(path, part=None, thin=1.0):
    """One scanned mesh as (points, normals, uv, triangles), Z up, foot at the origin, in metres."""
    import bpy
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    bpy.context.view_layer.update()
    obs = sorted((x for x in bpy.data.objects if x.type == "MESH"), key=lambda x: x.name)
    got = []
    for ob in obs if part is None else [obs[part % len(obs)]]:
        if thin < 1:
            m = ob.modifiers.new("thin", "DECIMATE")
            m.ratio = thin
        me = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
        me.calc_loop_triangles()
        n = len(me.loops)
        co, vi, no, uv = np.empty(len(me.vertices) * 3), np.empty(n, np.int32), np.empty(n * 3), np.empty(n * 2)
        me.vertices.foreach_get("co", co)
        me.loops.foreach_get("vertex_index", vi)
        me.corner_normals.foreach_get("vector", no)
        me.uv_layers.active.data.foreach_get("uv", uv)
        tri = np.empty(len(me.loop_triangles) * 3, np.int32)
        me.loop_triangles.foreach_get("loops", tri)
        M = np.array(ob.matrix_world)
        v = co.reshape(-1, 3)[vi] @ M[:3, :3].T + M[:3, 3]
        w = no.reshape(-1, 3) @ np.linalg.inv(M[:3, :3])
        w /= np.maximum(np.linalg.norm(w, axis=1, keepdims=True), 1e-9)
        # Share corners that are the same point, so the file is no bigger than it must be.
        key = np.round(np.concatenate([v * 1e4, w * 50, uv.reshape(-1, 2) * 8192], 1)).astype(np.int64)
        _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
        got.append((v[first], w[first], uv.reshape(-1, 2)[first], inv.reshape(-1)[tri].reshape(-1, 3)))
    return got


def seat(parts, attach):
    allv = np.concatenate([p[0] for p in parts])
    lo, hi = allv.min(0), allv.max(0)
    foot = allv[allv[:, 2] < lo[2] + 0.06 * (hi[2] - lo[2]) + 1e-6]
    c = foot.mean(0) if hi[2] - lo[2] > 0.25 * max(hi[:2] - lo[:2]) else (lo + hi) / 2
    return np.array([c[0], lo[1] if attach == "TrunkSide" else c[1], lo[2]])


def as_builder(parts, shift, mat, lod, wrap=0.0):
    b = kit.Builder(lod)
    for v, n, uv, f in parts:
        v = v - shift
        if wrap:
            a, d = v[:, 0] / wrap, v[:, 1] + wrap
            c, q = np.cos(a), np.sin(a)
            v = np.stack([q * d, c * d - wrap, v[:, 2]], -1)
            n = np.stack([n[:, 0] * c + n[:, 1] * q, n[:, 1] * c - n[:, 0] * q, n[:, 2]], -1)
        b.add(v, uv, f, mat, n)
    return b


def scanned(job):
    name, (sid, attach, ages), o = job
    folder = glob.glob(f"{o.src}/*_{sid}_*")[0]
    out = []
    if name in SOLIDS:
        path = glob.glob(folder + "/*.fbx")[0]
        n = 6 if name == "LogMushrooms" else 1
        for i in range(n if n == 1 else 3):
            bs = []
            for lod, thin in enumerate((1.0, 0.35, 0.10, 0.03)):
                if n == 1:
                    parts = fbx(path, None, thin)
                    shift = seat(parts, attach) if lod == 0 else shift
                    b = as_builder(parts, shift, "bark:" + sid, lod)
                else:  # single caps gathered into a cluster
                    r, b = random.Random(f"{name}{i}"), kit.Builder(lod)
                    caps = [fbx(path, k, thin)[0] for k in range(n)]
                    for _ in range(7 + 4 * i):
                        v, w, uv, f = caps[r.randrange(n)]
                        s, a, d = r.uniform(0.6, 1.3), r.uniform(0, 6.28), 0.14 * r.random() ** 0.7
                        c, q = np.cos(a), np.sin(a)
                        Z = np.array([[c, -q, 0], [q, c, 0], [0, 0, 1]])
                        base = np.array([*(v.min(0)[:2] + v.max(0)[:2]) / 2, v.min(0)[2] + 0.004])
                        at = r.uniform(0, 6.28)
                        b.add((v - base) @ Z.T * s + [d * np.cos(at), d * np.sin(at), 0], uv, f, "bark:" + sid, w @ Z.T)
                save(b, o.out, f"{name}_{ages}_{i}", lod)
                bs.append(b)
            out.append((name, ages, entry(f"{name}_{ages}_{i}", bs)))
        return out
    variants = {}
    for p in glob.glob(folder + "/*_LOD[0-3].fbx"):
        variants.setdefault(p.rsplit("_", 2)[1], {})[int(p[-5])] = p
    models = []
    for var in sorted(variants):
        lods = variants[var]
        meshes = {k: fbx(lods[k]) for k in sorted(lods)}
        count = lambda ps: sum(len(p[3]) for p in ps)
        order = [k for k in sorted(meshes) if count(meshes[k]) <= MAX_LOD0] or [max(meshes)]
        meshes = [meshes[order[min(i, len(order) - 1)]] for i in range(4)]
        if len(meshes[0][0][0]) < 20:
            continue
        shift = seat(meshes[0], attach)
        tall = np.concatenate([p[0] for p in meshes[0]])[:, 2].max() - shift[2]
        if tall <= LOW.get(name, 1e9):
            models.append((tall, meshes, shift))
    models.sort(key=lambda m: m[0])
    n = len(models)
    pick = {"young": models[: max(1, n // 3)], "grown": models[n // 3: max(n // 3 + 1, n - n // 4)], "old": models[-max(1, n // 4):]}
    pick["dying"], pick["dead"] = pick["grown"][-2:], pick["grown"][:2] if ages != "dead" else models
    for age in ages.split():
        tint = ":" + age if age in ("dying", "dead") and ages != "dead" else ""
        for i, (_, meshes, shift) in enumerate(pick[age]):
            bs = [as_builder(m, shift, f"leaf:{sid}{tint}", k, WRAP.get(name, 0)) for k, m in enumerate(meshes)]
            for k, b in enumerate(bs):
                save(b, o.out, f"{name}_{age}_{i}", k)
            out.append((name, age, entry(f"{name}_{age}_{i}", bs)))
    return out


def main():
    from concurrent.futures import ProcessPoolExecutor
    ap = argparse.ArgumentParser()
    for a in ("--atlas", "--src", "--out"):
        ap.add_argument(a, required=True)
    ap.add_argument("--only", nargs="*")
    ap.add_argument("--models", default=os.path.join(HERE, "../../data/defs/Rules/PlantModels.json"))
    o = ap.parse_args()
    os.makedirs(o.out + "/meshes", exist_ok=True)
    os.makedirs(o.out + "/textures", exist_ok=True)
    want = lambda n: not o.only or n in o.only
    res = []
    with ProcessPoolExecutor(4) as ex:
        a = [ex.submit(built, (n, age, i, o)) for n, s in RECIPES.items() if want(n) for age in s["ages"] for i in range(s["variants"])]
        c = [ex.submit(scanned, (n, s, o)) for n, s in {**SCANS, **SOLIDS}.items() if want(n)]
        for f in a:
            res.append(f.result())
        for f in c:
            res += f.result()
    lib = json.load(open(o.models))[0] if o.only and os.path.exists(o.models) else {"species": {}}
    for name, _, _ in res:
        info = RECIPES[name]["attach"] if name in RECIPES else {**SCANS, **SOLIDS}[name][1]
        lib["species"][name] = {"attach": info, "ages": {}}
    for name, age, e in res:
        lib["species"][name]["ages"].setdefault(age, []).append(e)
    used = sorted({m.split("_", 1)[1] for s in lib["species"].values() for v in s["ages"].values() for e in v for m in e["materials"]})
    tex = sorted({t[: -len(k) - 1] if (k := t.rsplit("_", 1)[-1]) in kit.TINTS else t for t in used})
    for t in tex:
        for s in ("diff.png", "nor.jpg", "rough.jpg"):
            shutil.copy2(f"{o.atlas}/{t}_{s}", f"{o.out}/textures/{t}_{s}")
    lib["textures"] = tex
    lib["tints"] = {k: {"amount": a, "colour": list(col)} for k, (a, col) in kit.TINTS.items()}
    # One model per line keeps the file readable and its diffs small.
    with open(o.models, "w") as f:
        f.write('[\n {\n  "defName": "PlantModels",\n  "source": "ours: made by tools/plants/build.py, never by hand. Sizes in metres at natural scale; triangles per detail level.",\n  "tints": ' + json.dumps(lib["tints"]) + ',\n  "textures": ' + json.dumps(tex) + ',\n  "species": {\n')
        rows = []
        for n in sorted(lib["species"]):
            s = lib["species"][n]
            ages = ",\n".join(f'        "{a}": [\n' + ",\n".join("          " + json.dumps(e) for e in v) + "]" for a, v in s["ages"].items())
            rows.append(f'    "{n}": {{"attach": "{s["attach"]}",{' "still": true,' if n in STILL else ''} "ages": {{\n{ages}}}}}')
        f.write(",\n".join(rows) + "\n  }\n }\n]\n")
    m = sum(len(v) for s in lib["species"].values() for v in s["ages"].values())
    print(len(lib["species"]), "species,", m, "models,", len(tex), "texture sets")


if __name__ == "__main__":
    main()
