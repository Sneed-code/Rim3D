#!/usr/bin/env python3
"""Finds every glowing patch on a model and says what lamp it is meant to be (docs/design/lamps.md).

    python3 tools/lamps/find.py <model.glb or folder> ... [--json out.json] [--jobs 4]

A patch is a connected group of triangles that glow (by the material's own light or its emissive picture). From its shape alone
comes: disc, rect, strip, dome, ball, tube, ring or odd; from its name, size and colour what to do with it (rules.json)."""
import argparse
import json
import os
import re
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import glb as G

RULES = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "rules.json")))


def glow_of(m):
    """(factor rgb times strength, emissive picture's image index or None, texcoord set) or None if the material is dark."""
    ext = m.get("extensions", {})
    k = ext.get("KHR_materials_emissive_strength", {}).get("emissiveStrength", 1.0)
    f = np.array(m.get("emissiveFactor", (0, 0, 0)), float)
    if f.max() <= 0:
        return None
    return f * k, m.get("emissiveTexture")


def islands(p, tris):
    """A group number for each triangle: groups that share a corner's place (within 0.1 mm)."""
    size = max(float(np.ptp(p, axis=0).max()), 1e-6)
    _, key = np.unique(np.round(p / max(1e-4, size * 1e-6)).astype(np.int64), axis=0, return_inverse=True)
    t = key.reshape(-1)[tris]
    up = np.arange(key.max() + 1)
    while True:
        low = up[t].min(1)
        new = up.copy()
        for c in range(3):
            np.minimum.at(new, t[:, c], low)
        new = new[new]
        if (new == up).all():
            break
        up = new
    return np.unique(up[t[:, 0]], return_inverse=True)[1].reshape(-1)


def shape_of(p, tris):
    """The patch's measures: middle, facing, the two axes across it, extents along the three (metres), area and its kind."""
    a, b, c = p[tris[:, 0]], p[tris[:, 1]], p[tris[:, 2]]
    n = np.cross(b - a, c - a)
    area = np.linalg.norm(n, axis=1) / 2
    total = max(float(area.sum()), 1e-12)
    face = n.sum(0) / 2 / total
    even = float(np.linalg.norm(face))
    pts = p[np.unique(tris)]
    mid = ((a + b + c) / 3 * area[:, None]).sum(0) / total
    if even > 0.35:
        w = face / even
        flat = pts - mid
        flat = flat - (flat @ w)[:, None] * w
        val, vec = np.linalg.eigh(flat.T @ flat)
        u = vec[:, 2]
        # Straight-sided things lie along their longest edge, round ones anyhow.
        u = best_turn(flat, u, np.cross(w, u))
        v = np.cross(w, u)
    else:
        val, vec = np.linalg.eigh(np.cov((pts - mid).T) if len(pts) > 2 else np.eye(3))
        u, v, w = vec[:, 2], vec[:, 1], vec[:, 0]
        if np.dot(np.cross(u, v), w) < 0:
            w = -w
    q = np.stack([(pts - mid) @ u, (pts - mid) @ v, (pts - mid) @ w], 1)
    lo, hi = q.min(0), q.max(0)
    ext = hi - lo
    mid = mid + ((lo + hi) / 2) @ np.stack([u, v, w])
    if ext[1] > ext[0]:
        u, v, ext = v, -u, ext[[1, 0, 2]]
    e1, e2, e3 = [max(float(x), 1e-6) for x in ext]
    fill = float((area * np.abs((n / np.maximum(area, 1e-12)[:, None] / 2) @ w)).sum()) / (e1 * e2)
    if even > 0.8:
        kind = "strip" if e1 / e2 > 4 else "ring" if fill < 0.6 else "disc" if e1 / e2 < 1.6 and fill < 0.88 else "rect"
    elif even > 0.35:
        kind = "strip" if e1 / e2 > 4 else "dome"
    else:
        kind = "tube" if e1 / e2 > 2.6 else "ball" if e3 / e1 > 0.35 else "slab"
    return dict(at=mid.tolist(), u=u.tolist(), v=v.tolist(), w=w.tolist(), size=[e1, e2, e3], area=total, even=round(even, 3),
                fill=round(fill, 3), shape=kind, tris=len(tris))


def best_turn(flat, u, v):
    """The turn about the facing that gives the smallest box."""
    ang = np.linspace(0, np.pi / 2, 46)[:-1]
    x, y = flat @ u, flat @ v
    box = [np.ptp(x * np.cos(t) + y * np.sin(t)) * np.ptp(y * np.cos(t) - x * np.sin(t)) for t in ang]
    t = ang[int(np.argmin(np.array(box) + np.arange(len(ang)) * 1e-9))]
    return u * np.cos(t) + v * np.sin(t)


def lit(g, prim, glow, cache, level):
    """(triangles' corner numbers, which glow, their mean light) of a primitive."""
    idx = g.read(prim["indices"]).reshape(-1, 3).astype(np.int64) if "indices" in prim else \
        np.arange(g.json["accessors"][prim["attributes"]["POSITION"]]["count"]).reshape(-1, 3)
    factor, tex = glow
    if tex is None:
        return idx, np.ones(len(idx), bool), np.repeat(factor[None], len(idx), 0)
    src = g.json["textures"][tex["index"]]
    src = src.get("source", src.get("extensions", {}).get("EXT_texture_webp", {}).get("source"))
    if src not in cache:
        data = g.image(src)
        cache[src] = G.pixels(data) if data else np.ones((1, 1, 3), np.float32)
    im = cache[src]
    uv = g.read(prim["attributes"]["TEXCOORD_%d" % tex.get("texCoord", 0)])[idx]
    move = tex.get("extensions", {}).get("KHR_texture_transform")
    if move:
        uv = uv * np.array(move.get("scale", (1, 1))) + np.array(move.get("offset", (0, 0)))
    c = uv.mean(1)
    seen = np.stack([_at(im, c)] + [_at(im, c * 0.4 + uv[:, k] * 0.6) for k in range(3)], 1)
    mean = seen.mean(1) ** 2.2 * factor
    return idx, (seen.max(2) > level).sum(1) >= 3, mean


def _at(im, uv):
    h, w = im.shape[:2]
    uv = np.nan_to_num(uv)
    return im[((uv[:, 1] % 1.0) * h).astype(int) % h, ((uv[:, 0] % 1.0) * w).astype(int) % w]


def named(rows, *names):
    """The first rule whose pattern is in one of the names."""
    for r in rows:
        if any(re.search(r["match"], n or "", re.I) for n in names):
            return r
    return None


def tone_of(rgb):
    """The nearest of the lamp material's colours."""
    c = np.array(rgb, float)
    c = c / max(c.max(), 1e-6)
    tones = RULES["tones"]
    return min(tones, key=lambda t: float(np.abs(np.array(tones[t]) - c).sum()))


def decide(model, slot, node, s, rgb):
    """What becomes of the patch: (action, lamp kind or reason). Actions: fit, keep, tiny."""
    r = named(RULES["models"], model)
    if r:
        return r["action"], r["why"]
    r = named(RULES["slots"], slot, node)
    if r and r["action"] != "fit":
        return r["action"], r["why"]
    e1, e2, _ = s["size"]
    if e1 < RULES["smallest"]:
        return "tiny", "under %d mm" % round(RULES["smallest"] * 1000)
    if e1 > RULES["largest"][s["shape"]]:
        return "keep", "too large for a lamp"
    tone = tone_of(rgb)
    kind = (r or {}).get("kind") or RULES["shapes"][s["shape"]]
    if kind == "keep":
        return "keep", "no lamp shape"
    if s["shape"] == "disc" and (tone in RULES["signals"] or e1 < RULES["signalUnder"]):
        kind = "signal"
    return "fit", kind


def find(path, level=0.3):
    g = G.Glb(path)
    name = os.path.splitext(os.path.basename(path))[0]
    mats = g.json.get("materials", [])
    cache, out = {}, []
    for ni, world in g.worlds():
        node = g.json["nodes"][ni]
        if "mesh" not in node:
            continue
        if "skin" in node:
            world = np.eye(4)
        for pi, prim in enumerate(g.json["meshes"][node["mesh"]]["primitives"]):
            m = mats[prim["material"]] if "material" in prim else {}
            glow = glow_of(m)
            word = named(RULES["slots"], m.get("name"))
            if glow is None and word and word.get("dark"):
                glow = (np.array(word.get("colour", (1, 0.8, 0.6))), None)
            if glow is None or prim.get("mode", 4) != 4:
                continue
            idx, on, light = lit(g, prim, glow, cache, level)
            if not on.any():
                continue
            p = g.read(prim["attributes"]["POSITION"]).astype(float) @ world[:3, :3].T + world[:3, 3]
            tris, light = idx[on], light[on]
            which = np.flatnonzero(on)
            isl = islands(p, tris)
            for k in range(isl.max() + 1):
                mine = isl == k
                s = shape_of(p, tris[mine])
                rgb = light[mine].mean(0)
                action, why = decide(name, m.get("name"), node.get("name"), s, rgb)
                out.append(dict(s, node=ni, prim=pi, slot=m.get("name"), part=node.get("name"), rgb=[round(float(x), 3) for x in rgb],
                                tone=tone_of(rgb), action=action, why=why, faces=which[mine].tolist()))
    return out


def _one(path):
    try:
        return path, find(path), None
    except Exception as e:
        return path, [], "%s: %s" % (type(e).__name__, e)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("paths", nargs="+")
    ap.add_argument("--json")
    ap.add_argument("--jobs", type=int, default=4)
    ap.add_argument("--all", action="store_true", help="also print what is kept")
    a = ap.parse_args()
    files = []
    for p in a.paths:
        files += [p] if os.path.isfile(p) else sorted(os.path.join(d, f) for d, _, fs in os.walk(p) for f in fs if f.endswith(".glb"))
    files = [f for f in files if not re.search(r"_LOD[1-9]\.glb$", f)]
    rows = {}
    with ProcessPoolExecutor(a.jobs) as pool:
        for path, found, error in pool.map(_one, files):
            if error:
                print("ERROR", path, error)
            if found:
                rows[path] = found
            count = {}
            for f in found:
                if f["action"] == "fit" or a.all:
                    key = (f["action"], f["why"], f["shape"], f["tone"])
                    count.setdefault(key, []).append(f["size"][0])
            if count:
                print(os.path.basename(path)[:-4], "; ".join("%d %s%s (%s, %s, %.0f-%.0f mm)" % (
                    len(v), "" if k[0] == "fit" else k[0] + " ", k[1], k[2], k[3], min(v) * 1000, max(v) * 1000) for k, v in count.items()))
    print("%d models, %d with something that glows, %d with lamps to fit" % (
        len(files), len(rows), sum(any(f["action"] == "fit" for f in v) for v in rows.values())))
    if a.json:
        for v in rows.values():
            for f in v:
                f.pop("faces")
        json.dump(rows, open(a.json, "w"))


if __name__ == "__main__":
    main()
