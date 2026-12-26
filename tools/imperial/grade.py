"""One tone pass over finished paint sheets (sneed's pictures: the ivory is grey and dirty, the crimson and gold are deep), without painting again.

python3 grade.py <out folder> <piece> ...
Works on T_*_BaseColor.png and its _Damaged copy, then puts the new sheet back inside <name>.glb. parts.json gets "graded": 1, so a second run does nothing.
"""
import glob
import json
import os
import struct
import sys

import numpy as np
from PIL import Image


def soft(a, lo, hi):
    t = np.clip((a - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def blotches(size, seed):
    """Old stains: three sizes of soft noise, 0 to 1."""
    r = np.random.default_rng(seed)
    out = np.zeros((size, size), np.float32)
    for n, k in ((22, .5), (70, .3), (260, .2)):
        i = Image.fromarray((r.random((n, n)) * 255).astype("uint8")).resize((size, size), Image.BICUBIC)
        out += np.asarray(i, np.float32) * (k / 255)
    return soft(out, .47, .68)


def grade(base, orm, seed):
    """base and orm: uint8 pictures of one size. Returns the new base."""
    n = base.shape[0]
    stain = blotches(n, seed)
    out = np.empty_like(base)
    for y in range(0, n, 512):  # in strips: a 4K sheet as floats is large
        a = base[y:y + 512].astype(np.float32) / 255
        o = orm[y:y + 512].astype(np.float32) / 255
        hi, lo = a.max(2), a.min(2)
        d = hi - lo + 1e-6
        sat = d / (hi + 1e-6)
        r, g, b = a[..., 0], a[..., 1], a[..., 2]
        hue = np.where(hi == r, ((g - b) / d) % 6, np.where(hi == g, (b - r) / d + 2, (r - g) / d + 4)) * 60
        warm = soft(hue, 16, 26) * (1 - soft(hue, 58, 68))
        metal = soft(o[..., 2], .25, .6)
        ivory = warm * (1 - metal) * soft(hi, .30, .46) * (1 - soft(sat, .42, .55))
        red = np.maximum(1 - soft(hue, 9, 17), soft(hue, 338, 348)) * soft(sat, .35, .5) * (1 - metal)
        gold = metal * warm * soft(sat, .28, .42)
        grey = a.mean(2, keepdims=True)
        rough = .55 + .9 * np.abs(o[..., 1] - .5)  # the scan's own grain breaks the stains' edges
        st = np.clip(stain[y:y + 512] * rough + .5 * (1 - soft(o[..., 0], .35, .85)), 0, 1)

        def mix(img, w, k_sat, k_val, brown):
            t = (grey + (img - grey) * k_sat) * k_val
            t = t * (1 - (st * brown)[..., None] * np.array((.42, .50, .60), np.float32))
            return img + (t - img) * w[..., None]
        a = mix(a, ivory, .50, .93, .72)
        a = mix(a, red, .90, .78, .60)
        a = mix(a, gold, .92, 1.0, .40)
        out[y:y + 512] = np.clip(a * 255 + .5, 0, 255).astype(np.uint8)
    return out


def swap_image(glb, name, png):
    """Puts new PNG bytes in place of the picture called name inside a GLB."""
    raw = open(glb, "rb").read()
    n = struct.unpack("<I", raw[12:16])[0]
    j = json.loads(raw[20:20 + n])
    m = struct.unpack("<I", raw[20 + n:24 + n])[0]
    blob = raw[28 + n:28 + n + m]
    im = [i for i in j["images"] if i.get("name", "") == name]
    if not im:
        raise SystemExit(f"{glb}: no picture {name} in {[i.get('name') for i in j['images']]}")
    im[0]["mimeType"] = "image/png"
    parts, at = [], 0
    for i, v in enumerate(j["bufferViews"]):
        d = png if i == im[0]["bufferView"] else blob[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]]
        v["byteOffset"], v["byteLength"] = at, len(d)
        d += b"\0" * (-len(d) % 4)
        parts.append(d)
        at += len(d)
    j["buffers"][0]["byteLength"] = at
    head = json.dumps(j, separators=(",", ":")).encode()
    head += b" " * (-len(head) % 4)
    with open(glb + ".new", "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(head) + 8 + at))
        f.write(struct.pack("<I4s", len(head), b"JSON") + head + struct.pack("<I4s", at, b"BIN\0"))
        for d in parts:
            f.write(d)
    os.replace(glb + ".new", glb)


def main():
    root = sys.argv[1]
    for k, piece in enumerate(sys.argv[2:]):
        f = os.path.join(root, piece)
        pj = os.path.join(f, "parts.json")
        info = json.load(open(pj))
        if info.get("graded"):
            continue
        base = [x for x in glob.glob(f + "/T_*_BaseColor.png")][0]
        for path in (base, base[:-4] + "_Damaged.png"):
            if not os.path.exists(path):
                continue
            i = Image.open(path).convert("RGB")
            o = path.replace("BaseColor", "ORM")
            o = Image.open(o if os.path.exists(o) else base.replace("BaseColor", "ORM")).convert("RGB").resize(i.size)
            seed = sum(map(ord, piece))
            Image.fromarray(grade(np.asarray(i), np.asarray(o), seed)).save(path + ".new", "PNG", compress_level=4)
            os.replace(path + ".new", path)
        glb = [x for x in glob.glob(f + "/*.glb") if "_LOD" not in x][0]
        swap_image(glb, os.path.basename(base)[:-4], open(base, "rb").read())
        info["graded"] = 1
        json.dump(info, open(pj + ".new", "w"), indent=1)
        os.replace(pj + ".new", pj)
        print("GRADED", piece, flush=True)


if __name__ == "__main__":
    main()
