"""Takes painted warning stripes off a finished model (sneed: no safety colours on buildings): python3 unstripe.py <in.glb> <out.glb>

Works on the GLB's own texture sheets, nothing else in the file changes. A stripe patch is a narrow rectangle of the sheet where strong
yellow and near black take turns; it gets a piece of the same model's worn painted steel, in colour, bumps and shine alike.
PATCHES names the patches measured by eye, so nothing yellow by design (hoses, lights, screens) is touched. In sheet pixels at 2048."""
import io
import json
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

# model: ([x0, y0, x1, y1] of each striped patch, [x, y] of the worn steel to lay there)
PATCHES = {"GrowthVat": ([[1596, 1276, 1854, 1314], [0, 1792, 106, 1816], [832, 1796, 938, 1816]], [20, 172])}


def main(src, dst):
    raw = Path(src).read_bytes()
    n = struct.unpack("<I", raw[12:16])[0]
    doc, blob = json.loads(raw[20:20 + n]), raw[28 + n:]
    rects, (sx, sy) = PATCHES[Path(src).stem]
    new = {}
    for im in doc["images"]:
        v = doc["bufferViews"][im["bufferView"]]
        at = v.get("byteOffset", 0)
        pic = Image.open(io.BytesIO(blob[at:at + v["byteLength"]]))
        a = np.array(pic)
        assert a.shape[:2] == (2048, 2048), "the patches are measured on a 2048 sheet"
        for x0, y0, x1, y1 in rects:
            w, h = x1 - x0, y1 - y0
            if im["name"].endswith("BaseColor"):
                r, g, b = [a[y0:y1, x0:x1, k].astype(int) for k in range(3)]
                share = float(((r > 130) & (r - b > 70)).mean())
                assert share > .12, f"no stripes at {x0},{y0} ({share:.2f}): done already, or another sheet"
            a[y0:y1, x0:x1] = 0 if im["name"].endswith("Emissive") else a[sy:sy + h, sx:sx + w].copy()
        f = io.BytesIO()
        Image.fromarray(a).save(f, "PNG")
        new[im["bufferView"]] = f.getvalue()
    out = b""
    for i, v in enumerate(doc["bufferViews"]):
        at = v.get("byteOffset", 0)
        part = new.get(i, blob[at:at + v["byteLength"]])
        v["byteOffset"], v["byteLength"] = len(out), len(part)
        out += part + b"\0" * (-len(part) % 4)
    doc["buffers"][0]["byteLength"] = len(out)
    head = json.dumps(doc, separators=(",", ":")).encode()
    head += b" " * (-len(head) % 4)
    Path(dst).parent.mkdir(parents=True, exist_ok=True)
    Path(dst).write_bytes(struct.pack("<4sII", b"glTF", 2, 28 + len(head) + len(out)) + struct.pack("<I4s", len(head), b"JSON") + head + struct.pack("<I4s", len(out), b"BIN\0") + out)
    print(dst, len(rects), "striped patches repainted")


main(*sys.argv[1:3])
