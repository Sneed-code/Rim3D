"""
Runs the game's own wind (FolWindCode in FoliageMaterialsCommandlet.cpp, with PlantArtCommandlet's settings) over every built plant
and says which ones stand still, slide at the foot, tear their leaves off the twigs or jump.

  python3 -I tools/plants/wind_check.py --out <built library> [--strength 1.0] [--only Name...]
Keep `offset` and `settings` the same as the C++ when either changes.
"""
import argparse
import json
import math
import os
import struct
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
G = 7.0  # the gust's phase


def load(path):
    """All corners in centimetres, sim axes, with whether each is on a leaf."""
    d = open(path, "rb").read()
    n = struct.unpack("<I", d[12:16])[0]
    js, b = json.loads(d[20:20 + n]), d[28 + n:]
    pts, leaf = [], []
    for p in js["meshes"][0]["primitives"]:
        a = js["accessors"][p["attributes"]["POSITION"]]
        q = np.frombuffer(b, np.float32, a["count"] * 3, js["bufferViews"][a["bufferView"]]["byteOffset"]).reshape(-1, 3)
        pts.append(np.stack([q[:, 0], -q[:, 2], q[:, 1]], -1) * 100)
        leaf.append(np.full(len(q), js["materials"][p["material"]]["name"].startswith("leaf")))
    return np.concatenate(pts), np.concatenate(leaf)


def settings(height_cm, attach, still=False):
    """UPlantArtCommandlet's material numbers for a plant of this size."""
    H = 10 * 1.25 ** round(math.log(max(height_cm, 10) / 10) / math.log(1.25))
    tall = min(max((math.log(H) - math.log(80)) / (math.log(800) - math.log(80)), 0), 1)
    hangs, foot = attach == "CanopyHang", attach == "Ground" and not (still and NEW)
    flex = (0.3 + (0.025 - 0.3) * tall) * (1.6 if hangs else 1) if foot or hangs else 0
    return dict(H=H, flex=flex, branch=min(max((H - 100) / 250, 0), 1) if foot else 0, leaf=0.08 if still and NEW else 1.0, hang=float(hangs))


def offset(P, is_leaf, T, s, strength, gust=0.8, wave=0.004):
    """FolWindCode for a plant at the origin, wind along +X."""
    O = np.zeros(3)
    Hc = max(s["H"], 10.0)
    h = np.maximum((P[:, 2] - O[2]) * (1 - 2 * s["hang"]), 0)
    hn = np.clip(h / Hc, 0, 1)
    g = min(max(0.5 + 0.5 * math.sin(-T * 0.5 + G), 0), 1) ** 3
    push = strength * (1 + gust * g)
    f = 2.2 / math.sqrt(max(Hc / 100, 0.2))
    sway = 0.7 * math.sin(T * f) + 0.3 * math.sin(T * f * 2.37)
    bend = s["flex"] * Hc * hn * hn * push
    lean = np.stack([bend * (0.75 + 0.35 * sway), bend * 0.18 * math.sin(T * f * 0.83)], -1)
    d = np.linalg.norm(lean, axis=1)
    lim = 0.8 * h
    over = d > lim
    lean[over] *= (lim[over] / np.maximum(d[over], 1e-3))[:, None]
    d = np.minimum(d, lim)
    off = np.column_stack([lean, (2 * s["hang"] - 1) * d * d / np.maximum(2 * h, 1)])
    rn = np.clip(np.linalg.norm(P[:, :2], axis=1) / (0.35 * Hc), 0, 1)
    bw = s["branch"] * rn * np.sqrt(rn) * (0.3 + 0.7 * hn) * (np.clip(h / (0.06 * Hc), 0, 1) if NEW else 1)
    bp = P @ np.array([0.021, 0.017, 0.013])
    bob = 0.7 * np.sin(T * f * 2.6 + bp) + 0.3 * np.sin(T * f * 4.5 + bp * 1.3)
    ba = bw * min(push, 3) * (4 + 0.008 * Hc)
    off += np.column_stack([(0.5 * bob + 0.6) * ba, np.zeros(len(P)), bob * ba])
    lw = np.where(is_leaf, s["leaf"], 0) * np.maximum(hn * (1 - min(s["branch"], 1)), rn)
    lp = P @ np.array([0.37, 0.29, 0.41])
    la = lw * min(push, 3) * 1.1
    return off + np.column_stack([np.sin(T * 11 + lp), np.cos(T * 9 + lp * 1.3) * 0.6, np.sin(T * 13 + lp * 0.7)]) * la[:, None]


NEW = True


def check(job):
    name, attach, e, still, o = job
    global NEW
    NEW = not o.before
    P, leaf = load(f"{o.out}/meshes/{e['mesh']}_LOD0.glb")
    s = settings((e["top"] - e["bottom"] if attach == "CanopyHang" else e["top"]) * 100, attach, still)
    pick = np.random.default_rng(1).permutation(len(P))[:2500]
    P, leaf = P[pick], leaf[pick]
    times = np.arange(0, 12, 0.1)
    D = np.stack([offset(P, leaf, t, s, o.strength) for t in times])
    size = np.linalg.norm(D, axis=2)
    swing = np.linalg.norm(D.max(0) - D.min(0), axis=1)
    step = np.linalg.norm(np.diff(D, axis=0), axis=2).max()
    H = max(s["H"], 10)
    if attach == "CanopyHang":
        held = (P[:, 2] > -0.015 * H) & (~leaf if (~leaf).any() else True)
    else:
        held = (np.abs(P[:, 2]) < 0.015 * H) & (~leaf | (np.linalg.norm(P[:, :2], axis=1) < 0.1 * H))
    # A leaf and the wood nearest it move alike but for the leaf's own flutter.
    tear = 0.0
    if leaf.any() and (~leaf).any():
        from scipy.spatial import cKDTree
        dist, i = cKDTree(P[~leaf]).query(P[leaf])
        near = dist < 4
        if near.any():
            tear = float(np.linalg.norm(D[:, leaf][:, near] - D[:, ~leaf][:, i[near]], axis=2).max())
    return dict(kind=name, mesh=e["mesh"], attach=attach, leafy=bool(leaf.any()), still=still, swing=float(np.percentile(swing, 95)), most=float(size.max()), held=float(size[:, held].max()) if held.any() else 0.0,
                step=float(step), tear=tear)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--strength", type=float, default=1.0)
    ap.add_argument("--only", nargs="*")
    ap.add_argument("--before", action="store_true", help="the wind as it was before roots were held and litter lay still")
    ap.add_argument("--json")
    ap.add_argument("--models", default=os.path.join(HERE, "../../data/defs/Rules/PlantModels.json"))
    o = ap.parse_args()
    lib = json.load(open(o.models))[0]["species"]
    jobs = [(n, s["attach"], e, "still" in s, o) for n, s in lib.items() if not o.only or n in o.only for a in s["ages"].values() for e in a]
    with ProcessPoolExecutor(3) as ex:
        res = list(ex.map(check, jobs, chunksize=16))
    if o.json:
        json.dump(res, open(o.json, "w"))
    faults = {
        "stands still (under 3 mm)": [r for r in res if r["leafy"] and not r["still"] and r["swing"] < 0.3],
        "slides where it is held (over 1 cm)": [r for r in res if r["held"] > 1.0],
        "leaves leave the wood (over 8 cm)": [r for r in res if r["tear"] > 8],
        "jumps (over 40 cm in a tenth of a second)": [r for r in res if r["step"] > 40],
    }
    print(len(res), "models,", sum(r["leafy"] for r in res), "with leaves, wind", o.strength)
    for what, bad in faults.items():
        print(f"  {what}: {len(bad)}", sorted({r["kind"] for r in bad})[:14])
    sys.exit(any(faults.values()))


if __name__ == "__main__":
    main()
