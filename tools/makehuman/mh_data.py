"""MakeHuman's own data in the form mh_builds.py and mh_races.py read, made from MPFB2's public copy (all CC0), for machines
without a MakeHuman install:
    git clone --depth 1 https://github.com/makehumancommunity/mpfb2
    python tools/makehuman/mh_data.py <mpfb2>/src/mpfb/data <out folder>"""
import glob
import gzip
import json
import os
import sys

import numpy as np


def main(src, out):
    os.makedirs(os.path.join(out, "3dobjs"), exist_ok=True)
    os.makedirs(os.path.join(out, "rigs"), exist_ok=True)
    co, uv, groups, group, fv, ft = [], [], [], [], [], []
    with open(os.path.join(src, "3dobjs", "base.obj")) as f:
        for line in f:
            p = line.split()
            if not p:
                continue
            if p[0] == "v":
                co.append([float(x) for x in p[1:4]])
            elif p[0] == "vt":
                uv.append([float(x) for x in p[1:3]])
            elif p[0] == "g":
                if p[1] not in groups:
                    groups.append(p[1])
                now = groups.index(p[1])
            elif p[0] == "f":
                c = [x.split("/") for x in p[1:]]
                c = c + c[:1] * (4 - len(c))
                fv.append([int(x[0]) - 1 for x in c])
                ft.append([int(x[1]) - 1 for x in c])
                group.append(now)
    names = "".join(groups).encode()
    start = np.cumsum([0] + [len(g) for g in groups[:-1]])
    np.savez(os.path.join(out, "3dobjs", "base.npz"), coord=np.array(co, "f4"), texco=np.array(uv, "f4"),
             fvert=np.array(fv, "u4"), fuvs=np.array(ft, "u4"), group=np.array(group, "u4"),
             fgidx=start.astype("u4"), fgstr=np.frombuffer(names, "u1"))
    T = {}
    for path in glob.glob(os.path.join(src, "targets", "**", "*.target.gz"), recursive=True):
        name = "targets/" + os.path.relpath(path, os.path.join(src, "targets")).replace(os.sep, "/")[:-len(".target.gz")]
        with gzip.open(path, "rt") as f:
            rows = [r.split() for r in f if r.strip() and not r.startswith("#")]
        if rows:
            r = np.array(rows, dtype=np.float64)
            T[name + ".index"] = r[:, 0].astype("u4")
            T[name + ".vector"] = np.round(r[:, 1:4] * 1000).astype("i2")
    np.savez(os.path.join(out, "targets.npz"), **T)
    # Where each bone's head lies: the cube of helper points round the joint.
    cube = {g: sorted({v for f, k in zip(fv, group) if groups[k] == g for v in f}) for g in groups if g.startswith("joint-")}
    rig = json.load(open(os.path.join(src, "rigs", "standard", "rig.game_engine.json")))
    bones, joints = {}, {}
    for b, d in rig.items():
        h = d["head"]
        joints[b] = cube[h["cube_name"]] if h["strategy"] == "CUBE" else h["vertex_indices"] if "vertex_indices" in h else [h["vertex_index"]]
        bones[b] = {"head": b}
    json.dump({"bones": bones, "joints": joints}, open(os.path.join(out, "rigs", "game_engine.mhskel"), "w"))
    w = json.load(open(os.path.join(src, "rigs", "standard", "weights.default.json")))
    json.dump({"weights": w["weights"]}, open(os.path.join(out, "rigs", "default_weights.mhw"), "w"))
    print(len(co), "points,", len(T) // 2, "targets,", len(bones), "bones")


if __name__ == "__main__":
    main(*sys.argv[1:3])
