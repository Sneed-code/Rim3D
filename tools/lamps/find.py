#!/usr/bin/env python3
"""Finds every glowing patch on a model and says what lamp it is meant to be (docs/design/lamps.md).

    python3 tools/lamps/find.py <model.glb or folder> ... [--json out.json] [--jobs 4]

A patch is a connected group of triangles that glow (by the material's own light or its emissive picture). From its shape alone
comes: disc, rect, strip, dome, ball, tube or ring; from its name, size and colour what to do with it (rules.json)."""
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


def shape_of(p, tris, spot=False):
    """The patch's measures (`spot`: its name says it shines one way): middle, facing, the two axes across it, extents along the three (metres), area and its kind."""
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
        kind = "ring" if fill < 0.6 else "strip" if e1 / e2 > 4 else "disc" if e1 / e2 < 1.6 and fill < 0.88 else "rect"
    elif even > 0.35:
        kind = "ring" if fill < 0.5 else "strip" if e1 / e2 > 4 else "dome"
    else:
        # Seen from both sides it still is a flat lamp if it is thin: a closed disc or box counts its front and its back.
        broad = float(area[np.abs(n @ w) > 0.95 * 2 * area].sum()) / total  # what looks straight out or back
        thin = e3 / e2 < 0.35 or (e3 / e2 < 0.75 and broad > 0.45)
        fill = fill / 2 if thin else fill
        kind = "tube" if not thin and e1 / e2 > 2.6 else "ball" if not thin and e3 / e1 > 0.35 else \
            "ring" if fill < 0.55 else "strip" if e1 / e2 > 4 else "disc" if e1 / e2 < 1.6 and fill < 0.88 else "rect"
        if kind == "ball":  # a round lamp body lit all over: two flat ends as wide as each other
            axes, wide = np.stack([u, v, w]), np.array((e1, e2, e3))
            flat = [float(area[np.abs(n @ q) > 0.95 * 2 * area].sum()) / total for q in axes]
            even_across = [np.delete(wide, q).max() / np.delete(wide, q).min() < 1.15 for q in range(3)]
            k = max(range(3), key=lambda q: (even_across[q], round(flat[q], 2), -wide[q]))  # the axis that ends in flat, round faces
            ends, rest = flat[k], np.delete(wide, k)
            if (ends > 0.3 or spot) and rest.max() / rest.min() < 1.15:
                kind, w, u, v = "drum", axes[k], axes[(k + 1) % 3], axes[(k + 2) % 3]
                e1, e2, e3 = float(rest.max()), float(rest.min()), float(wide[k])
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
    if c[0] > 0.99 and c[2] < 0.12 and 0.14 < c[1] < 0.5:
        return "amber"  # an indicator, though its light is nearly red by numbers
    return min(tones, key=lambda t: float(np.abs(np.array(tones[t]) - c).sum()))


def housing(s, solid):
    """Which way the rest of the model lies from a patch: a unit vector, or None where nothing is near. `solid`: corners that don't glow."""
    if not len(solid):
        return None
    d = solid - np.array(s["at"])
    far = np.linalg.norm(d, axis=1)
    reach = max(s["size"][0], 0.03)
    near = (far < reach * 1.6) & (far > 1e-5)
    if not near.any():
        near = far < reach * 8
        if not near.any():
            return None
    pull = (d[near] / far[near, None] * np.exp(-far[near, None] / reach)).sum(0)
    size = np.linalg.norm(pull)
    return pull / size if size > 1e-6 else None


def faces_in(s, solid, box):
    """Whether a closed flat lamp's facing points into the model instead of out of it."""
    w, at = np.array(s["w"]), np.array(s["at"])
    lean = 0.0 if s["mount"] is None else float(np.dot(s["mount"], w))
    if abs(lean) > 0.5 or not len(solid):
        return lean > 0
    if abs(w[1]) < 0.7:  # at the very front, back or side of a thing: outwards, whatever bars stand before it
        k = int(np.argmax(np.abs(w)))
        far = (at[k] - (box[0][k] + box[1][k]) / 2) / max((box[1][k] - box[0][k]) / 2, 1e-6)
        if abs(far) > 0.6:
            return far * w[k] < 0
    d = solid - at
    column = (np.abs(d @ np.array(s["u"])) < s["size"][0] * 0.6) & (np.abs(d @ np.array(s["v"])) < s["size"][1] * 0.6)
    along = d[column] @ w
    along = along[np.abs(along) > s["size"][2] * 0.6]
    pull = float((np.sign(along) * np.exp(-np.abs(along) / max(s["size"][0], 0.03))).sum())
    return pull > 0 if abs(pull) > 1e-6 else lean > 0


def under(s, pane):
    """Whether a pane of glass goes round the lamp: the model then has a cover and a holder of its own."""
    d = (pane - np.array(s["at"])) @ np.stack([s["u"], s["v"], s["w"]], 1)
    d = d[np.linalg.norm(d, axis=1) < s["size"][0] * 4]
    return len(d) > 0 and int((d > 0).any(0).sum() + (d < 0).any(0).sum()) >= 5 and bool((np.ptp(d, axis=0) > np.array(s["size"]) * 1.05).sum() >= 2)


def on_plate(s, walls):
    """Which way a ball looks that sits on or half in a plate: straight off the plate's face. None if there is no plate."""
    r, at = max(s["size"]) / 2, np.array(s["at"])
    best = (0.9 * r, None)  # it must cut into the plate; a lantern near a wall hangs or stands
    for a, e, f in walls:
        n = np.cross(e, f)
        area = np.linalg.norm(n, axis=1)
        broad = area > (1.5 * r) ** 2
        if not broad.any():
            continue
        a, e, f, n = a[broad], e[broad], f[broad], n[broad] / area[broad, None]
        off = ((at - a) * n).sum(1)
        p = at - off[:, None] * n - a  # the ball's middle dropped onto the triangle's plane, inside it?
        ee, ff, ef = (e * e).sum(1), (f * f).sum(1), (e * f).sum(1)
        pe, pf = (p * e).sum(1), (p * f).sum(1)
        det = ee * ff - ef * ef
        b, c = (ff * pe - ef * pf) / det, (ee * pf - ef * pe) / det
        off = np.where((b > -0.02) & (c > -0.02) & (b + c < 1.02), np.abs(off), np.inf)
        k = int(np.argmin(off))
        if off[k] < best[0]:
            best = (float(off[k]), n[k])
    return best[1]


def buried(s, walls):
    """How far a flat lamp must come out to stand clear of the plate it is sunk in; bars and grilles before it don't count."""
    u, v, w, at = (np.array(s[k]) for k in ("u", "v", "w", "at"))
    r = s["size"][0] / 2
    turn = [(0, 0)] + [(np.cos(a) * 0.7, np.sin(a) * 0.7) for a in np.arange(8) * np.pi / 4]
    hits = []
    for y, z in turn:
        o = at + u * y * r + v * z * s["size"][1] / 2 + w * (s["size"][2] / 2 + 1e-4)
        far = 0.0
        for a, e, f in walls:  # corner and two edges of each triangle
            n = np.cross(np.broadcast_to(w, f.shape), f)
            det = (e * n).sum(1)
            ok = np.abs(det) > 1e-12
            inv = 1 / np.where(ok, det, 1)
            t = o - a
            b = (t * n).sum(1) * inv
            q = np.cross(t, e)
            c = (q @ w) * inv
            d = (f * q).sum(1) * inv
            ok &= (b >= 0) & (c >= 0) & (b + c <= 1) & (d > 0) & (d < r * 2)
            if ok.any():
                far = max(far, float(d[ok].max()))
        hits.append(far)
    return max(hits) + 0.004 if sum(h > 0 for h in hits) >= 6 else 0.0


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
    if tone in ("green", "blue", "violet") and s["shape"] == "rect" and re.search(RULES["vehicles"], model):
        return "keep", "dashboard"
    kind = (r or {}).get("kind") or RULES["shapes"][s["shape"]]
    if kind == "keep":
        return "keep", "no lamp shape"
    if tone == "amber" and (kind == "opal" or re.search("lamp|lantern", model, re.I)):
        tone = "warm"  # a dull flame, not a warning light
    if (r or {}).get("tone"):
        tone = r["tone"]
    if re.search(RULES["vehicles"], model) and s["shape"] in ("disc", "rect") and e1 >= RULES["signalUnder"]:
        kind = {"red": "tail", "warm": "headlight", "white": "headlight"}.get(tone, kind)
    small = e1 < RULES["signalUnder"]
    if kind != "tail" and (s["shape"] == "disc" and (tone in RULES["signals"] or small) or s["shape"] == "rect" and small):
        kind = "signal"
    return "fit", kind, tone


def find(path, level=0.3, name=None):
    g = G.Glb(path)
    name = name or os.path.splitext(os.path.basename(path))[0]
    mats = g.json.get("materials", [])
    cache, out, solid, plates, panes, glass, done = {}, [], [], [], [], [], set()
    for ni, world in g.worlds():
        node = g.json["nodes"][ni]
        if "mesh" not in node:
            continue
        again = node["mesh"] in done  # the same mesh standing in several places is fitted once
        done.add(node["mesh"])
        if "skin" in node:
            world = np.eye(4)
        for pi, prim in enumerate(g.json["meshes"][node["mesh"]]["primitives"]):
            m = mats[prim["material"]] if "material" in prim else {}
            glow = glow_of(m)
            word = named(RULES["slots"], m.get("name"))
            if glow is None and word and word.get("dark"):
                glow = (np.array(word.get("colour", (1, 0.8, 0.6))), None)
            if prim.get("mode", 4) != 4:
                continue
            p = g.read(prim["attributes"]["POSITION"]).astype(float) @ world[:3, :3].T + world[:3, 3]
            if glow is None:
                if m.get("alphaMode") != "BLEND" and "KHR_materials_transmission" not in m.get("extensions", {}) and not re.search(RULES["panes"], m.get("name", "")):
                    solid.append(p)
                    plates.append((p, g.read(prim["indices"]).reshape(-1, 3).astype(np.int64) if "indices" in prim else np.arange(len(p)).reshape(-1, 3)))
                else:
                    if not again and re.search(RULES["lampPanes"], m.get("name", "")):
                        idx = g.read(prim["indices"]).reshape(-1, 3).astype(np.int64)
                        isl = islands(p, idx)
                        order = np.argsort(isl, kind="stable")
                        for mine in np.split(order, np.flatnonzero(np.diff(isl[order])) + 1):
                            wide = np.ptp(p[idx[mine]].reshape(-1, 3), axis=0).max()
                            if 0.06 < wide < 0.6:
                                glass.append(dict(shape_of(p, idx[mine]), node=ni, prim=pi, slot=m.get("name"), part=node.get("name"), rgb=[1, 1, 1], faces=mine.tolist()))
                    panes.append(p)  # a lamp does not hang on its own cover glass
                continue
            idx, on, light = lit(g, prim, glow, cache, level)
            solid.append(p[np.unique(idx[~on])] if (~on).any() else p[:0])
            if again or not on.any():
                continue
            tris, light = idx[on], light[on]
            which = np.flatnonzero(on)
            isl = islands(p, tris)
            for k in range(isl.max() + 1):
                mine = isl == k
                s = shape_of(p, tris[mine], bool(word) and word.get("kind") in ("headlight", "flood", "street"))
                rgb = light[mine].mean(0)
                action, why, *tone = decide(name, m.get("name"), node.get("name"), s, rgb)
                out.append(dict(s, node=ni, prim=pi, slot=m.get("name"), part=node.get("name"), rgb=[round(float(x), 3) for x in rgb],
                                tone=tone[0] if tone else tone_of(rgb), action=action, why=why, faces=which[mine].tolist()))
    solid = np.concatenate(solid) if solid else np.zeros((0, 3))
    # A lamp modelled with a bowl, a glowing bulb and round glass before it: the glass becomes the kit's lens, so that it knows day and night.
    for q in glass:
        e1, e2, e3 = q["size"]
        if q["shape"] not in ("disc", "dome", "rect") or e1 / e2 > 1.12 or e3 > e1 * 0.4:
            continue
        for s in out:
            back = np.array(s["at"]) - np.array(q["at"])
            if s["action"] == "fit" and s["size"][0] < e1 * 0.5 and np.linalg.norm(back) < e1 and np.linalg.norm(back - np.dot(back, q["w"]) * np.array(q["w"])) < e1 * 0.1:
                s["action"], s["why"] = "drop", "bulb behind the kit's glass"
                if np.dot(back, q["w"]) > 0:
                    q["u"], q["w"] = [-x for x in q["u"]], [-x for x in q["w"]]
                out.append(dict(q, shape="disc", tone=s["tone"], action="fit", why="headlight", made=True))
                break
    box = (solid.min(0), solid.max(0)) if len(solid) else None
    for s in out:
        if s["action"] != "fit":
            continue
        if s.get("made"):
            s["mount"] = [-x for x in s["w"]]
            continue
        h = housing(s, solid)
        s["mount"] = None if h is None else h.tolist()
        s["covered"] = any(under(s, p) for p in panes)
        if s["shape"] == "drum":
            if s["w"][1] > 0 if abs(s["w"][1]) > 0.7 else faces_in(s, solid, box):
                s["w"], s["u"] = [-x for x in s["w"]], [-x for x in s["u"]]
        elif s["even"] <= 0.35 and s["shape"] in ("disc", "rect", "strip", "ring") and faces_in(s, solid, box):
            s["u"], s["w"] = [-x for x in s["u"]], [-x for x in s["w"]]  # closed lamps look away from what they hang on
        if s["shape"] in ("disc", "rect", "drum", "ball") and plates:
            near = []
            for p, idx in plates:
                a, b = p[idx].min(1), p[idx].max(1)
                hit = ((a < np.array(s["at"]) + s["size"][0] * 1.5) & (b > np.array(s["at"]) - s["size"][0] * 1.5)).all(1)
                if hit.any():
                    c = p[idx[hit]]
                    near.append((c[:, 0], c[:, 1] - c[:, 0], c[:, 2] - c[:, 0]))
            if s["shape"] == "ball":
                off = on_plate(s, near)
                if off is not None:
                    s["mount"] = (-off).tolist()
                continue
            out_by = buried(s, near)
            s["at"] = (np.array(s["at"]) + np.array(s["w"]) * out_by).tolist()
            s["out"] = round(out_by, 4)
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
