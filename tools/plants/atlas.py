#!/usr/bin/env python3
"""Prepares the scanned plant atlases for the plant library (docs/design/plants.md).

  python tools/plants/atlas.py --src <Megascans plant folders> --out <work folder>

Every atlas becomes <id>_diff.png (colour, opacity in the alpha), <id>_nor.jpg and <id>_rough.jpg at 2K. Quixel's "3D
plant" JPGs store opacity at a third of full (white is 83) and colour far too dark, so both are put right here: a
material that tests opacity against 0.33 would otherwise draw nothing. Then each scanned leaf, frond, twig or flower is
found in the opacity mask and measured: where its stalk is, which way it points and how wide it is along its length.
kit.leaf() bends those pieces into 3D, cut close to the leaf so the graphics card wastes little on empty corners.
pieces.json holds the measurements; piece_fixes.json has the by-eye corrections (_p_<id>.jpg shows the result).
"""
import argparse
import glob
import json
import os
import shutil
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

Image.MAX_IMAGE_PIXELS = None
SIZE = 2048
ROWS = 24  # width samples along each piece
FIXES = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "piece_fixes.json")))
FOLIAGE_LEVEL = 92.0  # mean brightness (0-255) a healthy leaf scan is brought up to


def matte(v):
    """Scanned leaves come out as glossy as wet plastic: whole crowns glared white in the sun. Waxy leaves still shine."""
    return int(72 + 0.6 * v)


def asset_id(folder):
    return next(p for p in reversed(os.path.basename(folder.rstrip("/")).lower().split("_")) if p not in ("high", "4k", "2k", "mid"))


def find(folder, kind):
    hits = [f for f in glob.glob(os.path.join(folder, f"*_{kind}.jpg")) if "Billboard" not in f]
    return hits[0] if hits else None


def lift(rgb, gain):
    """Brighter in the darks, white stays white."""
    x = np.arange(256, dtype=np.float32)
    return np.clip(gain * x / (1 + (gain - 1) * x / 255), 0, 255).astype(np.uint8)[rgb]


def hand_piece(mask, spec):
    """A piece placed by hand: measured along the line from its stalk to its tip."""
    jx, jy, tx, ty, half, back = spec
    small = mask[::2, ::2]
    S = small.shape[0]
    j, tip = np.array([jx, 1 - jy]), np.array([tx, 1 - ty])
    full = np.linalg.norm(tip - j)
    ax = (tip - j) / full
    side = np.array([-ax[1], ax[0]])
    lab, n = ndimage.label(small, np.ones((3, 3)))
    ys, xs = np.nonzero(small)
    who = lab[ys, xs]
    p = np.stack([(xs + 0.5) / S, 1 - (ys + 0.5) / S], 1) - j
    t, s = p @ ax, p @ side
    k = (np.abs(s) < half) & (t > -back * full) & (t < full * 1.03)
    # A neighbour's edge that pokes into the frame is not ours.
    ours = np.bincount(who[k], minlength=n + 1) > 0.6 * np.bincount(who, minlength=n + 1)
    k &= ours[who]
    t, s = t[k], s[k]
    lo, hi = float(t.min()), float(t.max())
    b = np.clip(((t - lo) / (hi - lo) * ROWS).astype(int), 0, ROWS - 1)
    a0 = [float(s[b == r].min()) if (b == r).any() else 0.0 for r in range(ROWS)]
    a1 = [float(s[b == r].max()) if (b == r).any() else 0.0 for r in range(ROWS)]
    r5 = lambda v: [round(float(q), 5) for q in v]
    return {"base": r5(j + ax * lo), "axis": r5(ax), "side": r5(side), "len": round(hi - lo, 5), "joint": round(max(0.0, -lo / (hi - lo)), 4),
            "lo": r5(np.array(a0) - 1 / S), "hi": r5(np.array(a1) + 1 / S), "area": round(len(t) / S / S, 5)}


def pieces(mask, flip):
    small = mask[::2, ::2]
    small = ndimage.binary_opening(ndimage.binary_closing(small, iterations=2))
    lab, n = ndimage.label(small, np.ones((3, 3)))
    out = []
    S = small.shape[0]
    for i, sl in enumerate(ndimage.find_objects(lab)):
        ys, xs = np.nonzero(lab[sl] == i + 1)
        if len(ys) < S * S * 0.0006:
            continue
        x = (xs + sl[1].start).astype(np.float64)
        y = (S - 1 - (ys + sl[0].start)).astype(np.float64)  # v up
        c = np.array([x.mean(), y.mean()])
        p = np.stack([x, y], 1) - c
        w, v = np.linalg.eigh(p.T @ p)
        ax = v[:, 1]
        out.append((c, ax, p, len(ys)))
    out.sort(key=lambda o: (-round(o[0][1] / S * 6), o[0][0]))
    res = []
    for k, (c, ax, p, area) in enumerate(out):
        t = p @ ax
        s = p @ np.array([-ax[1], ax[0]])

        def profile(t, s):
            lo, hi = t.min(), t.max()
            b = np.clip(((t - lo) / (hi - lo) * ROWS).astype(int), 0, ROWS - 1)
            a0 = np.array([s[b == r].min() if (b == r).any() else 0 for r in range(ROWS)])
            a1 = np.array([s[b == r].max() if (b == r).any() else 0 for r in range(ROWS)])
            return lo, hi, a0, a1

        lo, hi, a0, a1 = profile(t, s)
        wd = a1 - a0
        thin = wd < wd.max() * 0.16
        head = np.argmin(thin) if not thin.all() else 0
        tail = np.argmin(thin[::-1]) if not thin.all() else 0
        # The stalk is the longer thin end; without one, the end the leaf is widest near.
        base_low = head > tail if head != tail else np.argmax(wd) < ROWS / 2
        if flip == "all" or (isinstance(flip, list) and k in flip):
            base_low = not base_low
        if not base_low:
            ax = -ax
            t, s = -t, -s
            lo, hi, a0, a1 = profile(t, s)
        side = np.array([-ax[1], ax[0]])
        res.append({
            "base": [round(float(q), 5) for q in (c + ax * lo) / S], "axis": [round(float(q), 5) for q in ax],
            "side": [round(float(q), 5) for q in side], "len": round(float((hi - lo) / S), 5),
            "lo": [round(float(q / S), 5) for q in a0 - 1], "hi": [round(float(q / S), 5) for q in a1 + 1],
            "area": round(area / S / S, 5)})
    return res


def one(args):
    folder, out = args
    aid = asset_id(folder)
    bc, op, nm, ro = (find(folder, k) for k in ("BaseColor", "Opacity", "Normal", "Roughness"))
    if not bc:
        return None
    rgb = np.asarray(Image.open(bc).convert("RGB").resize((SIZE, SIZE), Image.LANCZOS))
    info = {"folder": os.path.basename(folder.rstrip("/")), "pieces": [], "gain": 1.0, "cut": bool(op)}
    if op:
        a = np.asarray(Image.open(op).convert("L").resize((SIZE, SIZE), Image.LANCZOS))
        top = int(np.percentile(a, 99.9))
        packed = top < 200
        a = np.clip(a.astype(np.float32) * 255 / max(top, 1), 0, 255).astype(np.uint8)
        m = a > 128
        level = float(rgb[m].max(axis=1).mean()) if m.any() else 100.0
        gain = min(max(FOLIAGE_LEVEL / max(level, 1), 1.0), 4.0 if packed else 1.8)
        # The gain curve flattens brights, so solve for the level it really gives.
        for _ in range(6):
            got = float(lift(rgb[m][::97], gain).max(axis=1).mean()) if m.any() else FOLIAGE_LEVEL
            if got < FOLIAGE_LEVEL and gain < (6.0 if packed else 2.2):
                gain *= min(1.3, FOLIAGE_LEVEL / got)
        rgb = lift(rgb, gain) if gain > 1.02 else rgb
        info["gain"] = round(gain, 2)
        cut = FIXES["cut"].get(aid)
        info["pieces"] = [hand_piece(m, c) for c in cut] if cut else pieces(m, FIXES["flip"].get(aid))
        im = Image.fromarray(np.dstack([rgb, a]))
    else:
        im = Image.fromarray(rgb)
    im.save(f"{out}/{aid}_diff.png", compress_level=1)
    if nm:
        Image.open(nm).convert("RGB").resize((SIZE, SIZE), Image.LANCZOS).save(f"{out}/{aid}_nor.jpg", quality=93)
    if ro:
        rough = Image.open(ro).convert("L").resize((SIZE, SIZE), Image.LANCZOS)
        if op:
            rough = rough.point(matte)
        rough.save(f"{out}/{aid}_rough.jpg", quality=90)
    if op and info["pieces"]:
        T = 512
        t = im.resize((T, T))
        bg = Image.new("RGB", (T, T), (120, 60, 130))
        bg.paste(t.convert("RGB"), (0, 0), t.getchannel("A"))
        d = ImageDraw.Draw(bg)
        for k, p in enumerate(info["pieces"]):
            q = lambda f, e: ((p["base"][0] + p["axis"][0] * p["len"] * f + p["side"][0] * e) * T,
                              (1 - p["base"][1] - p["axis"][1] * p["len"] * f - p["side"][1] * e) * T)
            x, y = q(p.get("joint", 0), 0)
            d.ellipse((x - 5, y - 5, x + 5, y + 5), fill=(255, 0, 0))
            d.line((*q(0, 0), *q(1, 0)), fill=(255, 255, 255))
            n = len(p["lo"])
            d.line([q((i + 0.5) / n, p["lo"][i]) for i in range(n)] + [q((i + 0.5) / n, p["hi"][i]) for i in reversed(range(n))], fill=(90, 220, 255))
            d.text(q(0.5, 0), str(k), fill=(255, 255, 0))
        d.text((4, 2), info["folder"][:50], fill=(255, 255, 255))
        bg.save(f"{out}/_p_{aid}.jpg", quality=88)
    return aid, info


def finished(args):
    """Measures a sheet an earlier run already evened out (a library's textures folder), for when its raw scan is gone."""
    aid, folder, out = args
    for s in ("diff.png", "nor.jpg", "rough.jpg"):
        if not os.path.exists(f"{out}/{aid}_{s}"):
            shutil.copy2(f"{folder}/{aid}_{s}", f"{out}/{aid}_{s}")
    im = Image.open(f"{folder}/{aid}_diff.png")
    if im.mode != "RGBA":
        return aid, {"folder": "finished", "pieces": [], "gain": 1.0, "cut": False}
    m = np.asarray(im.getchannel("A")) > 128
    cut = FIXES["cut"].get(aid)
    return aid, {"folder": "finished", "pieces": [hand_piece(m, c) for c in cut] if cut else pieces(m, FIXES["flip"].get(aid)), "gain": 1.0, "cut": True}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", required=True)
    ap.add_argument("--finished", help="a built library's textures folder: sheets missing from --src are measured from there")
    ap.add_argument("--out", required=True)
    ap.add_argument("--only", nargs="*", default=[])
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    folders = [f for f in sorted(glob.glob(a.src + "/*/")) if not a.only or asset_id(f) in a.only]
    db_path = f"{a.out}/pieces.json"
    db = json.load(open(db_path)) if os.path.exists(db_path) else {}
    with ProcessPoolExecutor(4) as ex:
        for r in ex.map(one, [(f, a.out) for f in folders]):
            if r:
                db[r[0]] = r[1]
        if a.finished:
            have = sorted({os.path.basename(f)[: -len("_diff.png")] for f in glob.glob(a.finished + "/*_diff.png")} - set(db))
            for r in ex.map(finished, [(n, a.finished, a.out) for n in have]):
                db[r[0]] = r[1]
    json.dump(db, open(db_path, "w"), indent=0)
    print(len(db), "atlases,", sum(len(v["pieces"]) for v in db.values()), "pieces")


if __name__ == "__main__":
    main()
