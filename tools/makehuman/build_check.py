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
# The sliders at their ends: what the game's sliders set the morphs to (ColonySim/BodyBuild.h).
BODIES = {
    "average": {},
    "petite": {"Petite": 1.0, "Thin": 0.6},
    "heavy": {"Heavy": 1.0},
    "obese": {"Obese": 1.0},
    "obese belly": {"Obese": 1.0, "FatBelly": 1.0, "FatHips": -0.6, "FatUpper": -0.3},
    "obese hips": {"Obese": 1.0, "FatHips": 1.0, "FatBelly": -0.6, "FatUpper": -0.3},
    "obese upper": {"Obese": 1.0, "FatUpper": 1.0, "FatHips": -0.6},
    "muscular": {"Muscular": 1.0},
    "massive": {"Massive": 1.0, "BigBoned": 0.5},
    "massive arms": {"Massive": 1.0, "MuscleArms": 1.0, "MuscleTorso": 1.0, "MuscleLegs": -0.5},
    "massive and obese": {"Massive": 0.85, "Obese": 0.75},
}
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


class Fit:
    def __init__(self, path):
        import numpy as np
        self.d = np.load(path)
        self.d = {k: self.d[k] for k in self.d.files}
        self.meta = json.loads(self.d["meta"].tobytes().decode())
        self.builds = next(b["config"]["builds"] for b in json.load(open(os.path.join(HERE, "creator.json"), encoding="utf-8"))["bases"]
                           if os.path.basename(path).startswith(b["name"]))

    def posed(self, tag, morphs, pose):
        """The mesh's points with these morph weights in this pose, as the game draws them (the joints moved too)."""
        import numpy as np
        p = self.d[tag + "/base"].astype(np.float64)
        weights = dict(morphs)
        if tag != "body":
            more = 0.8 * min(1.0, max(morphs.get("Obese", 0), morphs.get("Massive", 0)))   # clothBend in BodyBuild.h
            weights.update({k: v * (1.0 + more) for k, v in self.meta["poses"][pose].items()})
        for name, w in weights.items():
            k = self.d.get(tag + "/key/" + name)
            if k is not None and w:
                p = p + k * w
        m = self.d["pose/" + pose].copy()
        arm = sum(self.builds[n][0] * w for n, w in morphs.items() if n in self.builds)
        leg = sum(self.builds[n][1] * w for n, w in morphs.items() if n in self.builds)
        bones, parents = self.meta["bones"], self.meta["parents"]
        for first, move in (("upperarm_", arm), ("thigh_", leg)):
            for side in "lr":
                top = first + side
                i = bones.index(top)
                sign = 1.0 if self.d["heads"][i][0] > 0 else -1.0
                carry = m[bones.index(parents[top])][:3, :3] @ np.array([sign * move, 0.0, 0.0])
                for j, b in enumerate(bones):
                    q = b
                    while q and q != top:
                        q = parents[q]
                    if q:
                        m[j][:3, 3] += carry
        ids, w = self.d[tag + "/bones"], self.d[tag + "/weights"]
        h = np.concatenate([p, np.ones((len(p), 1))], axis=1)
        out = np.zeros_like(p)
        for i in range(4):
            out += np.einsum("nij,nj->ni", m[ids[:, i]][:, :3, :], h) * w[:, i, None]
        return out


def tri_normals(p, t):
    import numpy as np
    n = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])
    a = np.linalg.norm(n, axis=1)
    return n / np.maximum(a, 1e-12)[:, None], a * 0.5


def crotch_hidden(garment, bits):
    """Trousers also cut away the skin between the legs (MakeHumanCrotchCoverBit)."""
    return (bits >> 31) & 1 if any(w in garment for w in ("Pants", "Jeans", "Trousers")) else bits * 0


def cover_bits(folder, name, uv):
    """The cover texture's bits at each body triangle's middle (what the game's skin material reads)."""
    import bpy
    import numpy as np
    im = bpy.data.images.load(os.path.join(folder, name + "_garments", "cover.png"))
    im.colorspace_settings.name = "Non-Color"
    im.alpha_mode = "CHANNEL_PACKED"
    w, h = im.size
    px = np.empty(w * h * 4, dtype=np.float32)
    im.pixels.foreach_get(px)
    px = np.round(px.reshape(h, w, 4) * 255).astype(np.uint32)
    c = uv.mean(axis=1)
    p = px[np.clip((c[:, 1] * h).astype(int), 0, h - 1), np.clip((c[:, 0] * w).astype(int), 0, w - 1)]
    return p[:, 0] | (p[:, 1] << 8) | (p[:, 2] << 16) | (p[:, 3] << 24)


def measure(path, report=None):
    """For every garment, body and pose: the area (cm2) of drawn skin that lies outside the cloth over it, and of hidden skin
    with no cloth over it any more (a hole)."""
    import numpy as np
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    f = Fit(path)
    folder, name = os.path.split(os.path.splitext(path)[0])
    bits = cover_bits(folder, name, f.d["body/tri_uv"])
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
            for g in f.meta["garments"]:
                gp = f.posed("g/" + g, morphs, pose)
                gt = f.d["g/" + g + "/tris"].astype(np.int64)
                gn, _ = tri_normals(gp, gt)
                tree = BVHTree.FromPolygons(gp.tolist(), gt.tolist(), all_triangles=True)
                near = under[g]
                bit = f.meta["cover"].get(g)
                hidden = (bits[near] >> bit) & 1 if bit is not None else np.zeros(len(near), dtype=np.uint32)
                hidden = hidden | crotch_hidden(g, bits[near])
                through = hole = 0.0
                deepest = 0.0
                for i, hid in zip(near, hidden):
                    q, m = Vector(mid[i]), Vector(n[i])
                    if hid:
                        hit = tree.ray_cast(q - m * 0.035, m, 0.20)
                        if hit[0] is None:
                            hole += area[i]
                        continue
                    hit = tree.ray_cast(q - m * 0.0007, -m, 0.02)   # cloth just under drawn skin, facing the same way
                    if hit[0] is not None and float(np.dot(gn[hit[2]], n[i])) > 0.5:
                        above = tree.ray_cast(q + m * 0.0003, m, 0.02)
                        if above[0] is None:     # (cloth over it as well: seen from outside it is covered)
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
