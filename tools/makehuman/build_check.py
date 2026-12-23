# Do the clothes fit every build? (docs/design/body-builds.md) Fits every garment to a creator body with the body build
# sliders, the way mh_garments.py does for the game, then dresses the most extreme bodies in every garment in several poses
# and measures the skin that shows through the cloth. Nothing of the game's own files is touched.
#   python tools/makehuman/build_check.py fit CreatorMale <work folder>      (Blender: MH_* paths as for mh_garments.py)
#   blender -b --python tools/makehuman/build_check.py -- measure <work folder>/CreatorMale.npz [report.json]
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from mh_build_poses import BODIES, Fit, cover_bits, crotch_hidden, seen, tri_normals  # noqa: E402
from mh_cover_gaps import looks_inside  # noqa: E402
SKIP = ("Pubic", "Genital", "Face_", "No")


def fit(base_name, work, only=()):
    import copy
    import mh_garments as g
    creator = json.load(open(os.path.join(HERE, "creator.json"), encoding="utf-8"))
    spec = json.load(open(os.path.join(g.REPO, "assets", "makehuman_garments.json"), encoding="utf-8"))
    base = next(b for b in creator["bases"] if b["name"] == base_name)
    os.makedirs(work, exist_ok=True)
    cfg = copy.deepcopy(base["config"])
    for key in g.BODY_ONLY:
        cfg.pop(key, None)
    for key in ("hairs", "clothes", "horns", "tail", "tusks", "cat", "jewellery", "hair_bones"):   # nothing the cloth lies on
        cfg.pop(key, None)
    places = os.environ.get("MH_USER_DATA", "")
    wanted = [x for x in g.garments_for(base_name, spec) if not only or x["name"] in only]
    cfg["garments"] = [x for x in wanted if not places or os.path.exists(x["mhclo"].replace("{mh_user}", places))]
    for x in wanted:
        if x not in cfg["garments"]:
            print("not on this machine, left out:", x["name"])
    cfg.update(skin_normal=False, garments_only=True, garments_out=os.path.join(work, base_name + "_garments"),
               out=os.path.join(work, base_name, "_base.fbx"), dump_fit=os.path.join(work, base_name + ".npz"))
    names = {m for b in BODIES.values() for m in b}
    todo, morphs = [], {}
    for m in base["morphs"]:
        if m not in names:
            continue
        v = g.merge(cfg, base["morphs"][m])
        v.update(out=os.path.join(work, base_name, m, m + ".fbx"), garments_out=os.path.join(work, base_name, m, "Garments"),
                 dump_vertices=os.path.join(work, base_name + "_" + m + ".npz"))
        morphs[m] = v["dump_vertices"]
        if not (os.environ.get("MH_CREATOR_REUSE") and os.path.exists(v["dump_vertices"])):
            todo.append((v, work, base_name + "_" + m))
    if todo:
        g.run_many(todo)
    cfg["morphs"] = morphs
    g.run(cfg, work, base_name)


def load(path):
    import numpy as np
    d = np.load(path)
    builds = next(b["config"]["builds"] for b in json.load(open(os.path.join(HERE, "creator.json"), encoding="utf-8"))["bases"]
                  if os.path.basename(path).startswith(b["name"]))
    return Fit({k: d[k] for k in d.files}, builds)


def measure(path, report=None):
    """For every garment, body and pose: the area (cm2) of drawn skin that lies outside the cloth over it, and of hidden skin
    with no cloth over it any more (a hole); both only where they can be seen from outside."""
    import numpy as np
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    f = load(path)
    folder, name = os.path.split(os.path.splitext(path)[0])
    bits = cover_bits(os.path.join(folder, name + "_garments", "cover.png"), f.d["body/tri_uv"])
    tris = f.d["body/tris"].astype(np.int64)
    # Only skin that lies under the garment on the average body counts: a big belly resting on the trousers' thighs, or an
    # arm against a shirt's flank, is flesh against cloth, not skin through it.
    rest = f.posed("body", {}, "rest")
    rest_n, _ = tri_normals(rest, tris)
    rest_mid = rest[tris].mean(axis=1)
    under = {}
    for g in f.meta["garments"]:
        gp = f.d["g/" + g + "/base"]
        tree = BVHTree.FromPolygons(gp.tolist(), f.d["g/" + g + "/tris"].tolist(), all_triangles=True)
        lo, hi = gp.min(0) - 0.03, gp.max(0) + 0.03
        found = [i for i in np.where(((rest_mid > lo) & (rest_mid < hi)).all(axis=1))[0]
                 if tree.ray_cast(Vector(rest_mid[i] - rest_n[i] * 0.012), Vector(rest_n[i]), 0.06)[0] is not None]
        under[g] = np.array(found, dtype=np.int64)
    rows = {}
    part = os.environ.get("BUILD_CHECK_BODIES")     # "obese,massive": some of them, for runs side by side
    for body_name, morphs in BODIES.items():
        if part and body_name not in part.split(","):
            continue
        for pose in f.meta["poses"]:
            p = f.posed("body", morphs, pose)
            n, area = tri_normals(p, tris)
            mid = p[tris].mean(axis=1)
            flesh = BVHTree.FromPolygons(p.tolist(), tris.tolist(), all_triangles=True)
            for g in f.meta["garments"]:
                gp = f.posed("g/" + g, morphs, pose)
                gt = f.d["g/" + g + "/tris"].astype(np.int64)
                gn, _ = tri_normals(gp, gt)
                tree = BVHTree.FromPolygons(gp.tolist(), gt.tolist(), all_triangles=True)
                near = under[g]
                bit = f.meta["cover"].get(g)
                hidden = (bits[near] >> bit) & 1 if bit is not None else np.zeros(len(near), dtype=np.uint32)
                hidden = hidden | crotch_hidden(g, bits[near])
                there = np.ones(len(tris), dtype=bool)
                there[near[hidden != 0]] = False
                drawn = BVHTree.FromPolygons(p.tolist(), tris[there].tolist(), all_triangles=True)
                through = hole = 0.0
                deepest = 0.0
                for i, hid in zip(near, hidden):
                    q, m = Vector(mid[i]), Vector(n[i])
                    if hid:
                        hit = tree.ray_cast(q - m * 0.035, m, 0.20)
                        if hit[0] is None and looks_inside(tree, gn, drawn, n[there], flesh, q, m):
                            hole += area[i]
                        continue
                    hit = tree.ray_cast(q - m * 0.0007, -m, 0.02)   # cloth just under drawn skin, facing the same way
                    if hit[0] is not None and float(np.dot(gn[hit[2]], n[i])) > 0.5:
                        above = tree.ray_cast(q + m * 0.0003, m, 0.02)
                        if above[0] is None and seen(q, m, (tree, flesh)):   # (cloth over it too: covered)
                            through += area[i]
                            deepest = max(deepest, hit[3])
                rows[g, body_name, pose] = (through * 1e4, hole * 1e4, deepest * 1e3)
        print(name, body_name, "skin through cloth, cm2:",
              {g: round(float(max(rows[g, body_name, q][0] for q in f.meta["poses"])), 1) for g in f.meta["garments"]
               if max(rows[g, body_name, q][0] for q in f.meta["poses"]) > 2.0}, flush=True)
        print(name, body_name, "holes, cm2:",
              {g: round(float(max(rows[g, body_name, q][1] for q in f.meta["poses"])), 1) for g in f.meta["garments"]
               if max(rows[g, body_name, q][1] for q in f.meta["poses"]) > 2.0}, flush=True)
    if report:
        json.dump([dict(garment=g, body=b, pose=q, through_cm2=round(v[0], 2), hole_cm2=round(v[1], 2), deepest_mm=round(v[2], 1))
                   for (g, b, q), v in rows.items()], open(report, "w", encoding="utf-8"), indent=0)
    return rows


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    if args[0] == "fit":
        fit(args[1], args[2], args[3:])
    else:
        measure(args[1], args[2] if len(args) > 2 else None)
