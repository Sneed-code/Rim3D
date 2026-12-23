"""Clean, rich cloth on finished suits (sneed, 12-23: cloth "can and should be clean there but with great detail"), without painting again.

python3 clean_cloth.py <out folder> <piece> ...
Takes the soil off the crimson of the undamaged sheets: one deep dye with a slight swing, the weave and folds kept, the scroll in
gold thread again, a row of stitches along every sewn-on trim. The damaged sheets keep their dirt: that is what a worn-out suit
looks like. The threads themselves come from the close-up sheet in the material (make_micro.py). Works on the pictures inside
<name>.glb; parts.json gets "clean_cloth": 1, so a second run does nothing.
"""
import glob
import io
import json
import os
import struct
import sys

import numpy as np
from grade import soft, swap_image
from PIL import Image, ImageDraw
from scipy import ndimage as nd
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

DYE = np.array((94, 15, 20), np.float32)                                               # sRGB, before folds and shade
THREAD = np.array((168, 128, 66), np.float32)


def picture(glb, ending):
    raw = open(glb, "rb").read()
    n = struct.unpack("<I", raw[12:16])[0]
    j = json.loads(raw[20:20 + n])
    im = [i for i in j["images"] if i["name"].endswith(ending)][0]
    v = j["bufferViews"][im["bufferView"]]
    at = 28 + n + v.get("byteOffset", 0)
    return im["name"], np.asarray(Image.open(io.BytesIO(raw[at:at + v["byteLength"]])).convert("RGB"))


def islands(glb, n, part=None):
    """Number of the UV island each pixel belongs to, 0 for none; only those of the named parts if any are."""
    raw = open(glb, "rb").read()
    m = struct.unpack("<I", raw[12:16])[0]
    j, blob = json.loads(raw[20:20 + m]), raw[28 + m:]

    def get(i, kind, width):
        q = j["accessors"][i]
        return np.frombuffer(blob, kind, q["count"] * width, j["bufferViews"][q["bufferView"]].get("byteOffset", 0) + q.get("byteOffset", 0)).reshape(-1, width)
    im, first = Image.new("I", (n, n)), 1
    draw = ImageDraw.Draw(im)
    use = [j["meshes"][q["mesh"]] for q in j["nodes"] if "mesh" in q and (not part or q["name"] in part)]
    for p in (p for q in use for p in q["primitives"]):
        uv = get(p["attributes"]["TEXCOORD_0"], "<f4", 2)
        tri = get(p["indices"], {5125: "<u4", 5123: "<u2"}[j["accessors"][p["indices"]]["componentType"]], 1).reshape(-1, 3).astype(np.int64)
        _, same = np.unique(np.round(uv * 16384).astype(np.int64) @ np.array((1, 1 << 20)), return_inverse=True)     # corners split only by their normal
        t = same.ravel()[tri]
        count, lab = connected_components(coo_matrix((np.ones(len(t) * 2), (t[:, [0, 1]].ravel(), t[:, [1, 2]].ravel())), shape=(t.max() + 1,) * 2), False)
        for q, k in zip(uv[tri] * n, lab[t[:, 0]]):
            draw.polygon([tuple(c) for c in q], fill=int(k) + first)
        first += count
    return np.asarray(im)


def even(a, w, s):
    """Mean of a around each pixel, counting only where w is."""
    return nd.gaussian_filter(a * w, s) / np.maximum(nd.gaussian_filter(w, s), 1e-3)


def clean(base, orm, seed, isle, only):
    a, o = base.astype(np.float32), orm.astype(np.float32) / 255
    hi, lo = a.max(2), a.min(2)
    # crimson and the brown soil on it: no metal, dull, and not the grey of plate
    cloth = (o[..., 2] < .2) & (o[..., 1] > .6) & ((hi - lo) / (hi + 1) > .30) & (hi < 170)
    grey = ((hi - lo) / (hi + 1) < .20) & (hi > 70) & (o[..., 2] < .2)                      # painted plate under the same soil: all of it stays
    cloth = nd.binary_opening(cloth, iterations=1) & (np.bincount(isle.ravel(), grey.ravel()) / np.maximum(np.bincount(isle.ravel()), 1) < .12)[isle]
    if only:                                                                            # a sash among plates: islands that are mostly crimson and dull
        red = (a[..., 0] > 1.9 * a[..., 1]) & (o[..., 1] > .6) & (o[..., 2] < .2)
        whole = ((np.bincount(isle.ravel(), red.ravel()) / np.maximum(np.bincount(isle.ravel()), 1) > .30) & (np.arange(isle.max() + 1) > 0))[isle]
        cloth = nd.binary_dilation(whole, iterations=3)                                  # all of it: the painter left blocks of soil and shade where its layers lie close
        o[..., 2] = np.where(cloth, 0, o[..., 2])
    w = cloth.astype(np.float32)
    lum = a @ np.array((.3, .59, .11), np.float32)
    red = a[..., 0] - a[..., 1]                                                         # the fold's light and shade without the soil's own colour
    fine = np.clip(lum / np.maximum(even(lum, w, 5), 4), .7, 1.35)
    fold = np.clip(red / np.maximum(even(red, w, 60), 4), .8, 1.2)
    slow = nd.zoom(np.random.default_rng(seed).standard_normal((14, 14)), base.shape[0] / 14, order=3)[:base.shape[0], :base.shape[1]].astype(np.float32)
    if only:                                                                            # small and coarse on its sheet: one even shade, or every small island shows as a block or tooth; the folds are real shapes
        o[..., 0] = np.where(cloth, .8, o[..., 0])
        fine = 1 + .05 * nd.gaussian_filter(np.random.default_rng(seed).standard_normal(w.shape), 2).astype(np.float32) * 7
        fold = np.ones_like(fine)
    c = DYE * (fine ** .8 * fold ** .25 * (1 + .045 * np.clip(slow, -2, 2)))[..., None]
    c = c * (.62 + .38 * soft(o[..., 0], .1, .7))[..., None]                            # deep in the folds it stays dark
    # the scroll: narrow lines the painter left dark in the shade channel
    mark = soft(nd.grey_closing(o[..., 0], size=(19, 19)) - o[..., 0], .22, .42) * w * (not only)
    c += (THREAD * (fine ** 1.5)[..., None] - c) * mark[..., None]
    # stitches beside the sewn-on trims (gold metal); their row runs along the trim, whichever way that lies
    trim = nd.binary_opening((o[..., 2] > .2) & (o[..., 2] < .6) & (o[..., 1] > .4), iterations=4)
    d = nd.distance_transform_edt(~trim)
    gy, gx = np.gradient(nd.gaussian_filter(d, 2))
    yy, xx = np.mgrid[:d.shape[0], :d.shape[1]]
    along = np.where(np.abs(gx) > np.abs(gy), yy + xx * .4, xx + yy * .4)
    st = soft(1.6 - np.abs(d - 7), 0, 1.2) * ((along % 9) < 6) * w * (not only)
    c *= (1 - .35 * soft(3.5 - np.abs(d - 7), 0, 3) * w * (not only))[..., None]                       # the cloth is drawn in there
    c += (THREAD * .95 - c) * (st * .9)[..., None]
    k = nd.gaussian_filter(w, .7)[..., None]
    out = a + (c - a) * k
    r = o.copy()
    r[..., 0] = np.maximum(r[..., 0], mark * .85)
    r[..., 1] = np.where(cloth, np.clip(.80 - .22 * mark - .15 * st, 0, 1), r[..., 1])
    r = np.clip(r * 255 + .5, 0, 255).astype(np.uint8)
    return np.clip(out + .5, 0, 255).astype(np.uint8), r, float(cloth.mean())


def main():
    root = sys.argv[1]
    for piece in sys.argv[2:]:
        f = os.path.join(root, piece)
        pj = os.path.join(f, "parts.json")
        info = json.load(open(pj))
        if info.get("clean_cloth"):
            continue
        glb = [x for x in glob.glob(f + "/*.glb") if "_LOD" not in x][0]
        (bn, b), (on, o) = picture(glb, "_BaseColor"), picture(glb, "_ORM")
        only = None if piece.endswith("_cloth") else ("Belt", "Harness")                               # on the armour itself only the sash is cloth
        b, o, share = clean(b, o, sum(map(ord, piece)), islands(glb, b.shape[0], only), only)
        for name, p in ((bn, b), (on, o)):
            buf = io.BytesIO()
            Image.fromarray(p).save(buf, "PNG", compress_level=6)
            swap_image(glb, name, buf.getvalue())
        info["clean_cloth"] = 1
        json.dump(info, open(pj, "w"), indent=1)
        print("CLEAN CLOTH", piece, round(share, 4), flush=True)


if __name__ == "__main__":
    main()
