"""Give a finished, moving GLB new paint without touching anything else in it: shape, skeleton, weights, clips and names stay.

    python3 repaint.py <module> <in.glb> <out.glb> <texture dir> [size]        (needs bpy, numpy, scipy, Pillow)

The module (tunneler_paint.py) hands the GLB to paint.py as if it were freshly modelled. paint.py lays it out flat again and
paints it; the new flat layout and the four sheets then go back into the file. Afterwards every kept number is compared.
"""
import io
import json
import os
import runpy
import struct
import sys
import tempfile
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SHEETS = ("BaseColor", "Normal", "ORM", "Emissive")


def put_back(glb, uv, folder, name, dst):
    """The GLB with corner uvs (triangles x 3 x 2, top left origin) and new sheets. Corners that now differ get a vertex each."""
    corner = glb.tri.reshape(-1)
    key = np.empty(len(corner), [("v", "i8"), ("u", "f4"), ("w", "f4")])
    key["v"], key["u"], key["w"] = corner, uv.reshape(-1, 2)[:, 0], uv.reshape(-1, 2)[:, 1]
    new, index = np.unique(key, return_inverse=True)
    g = json.loads(json.dumps(glb.g))
    prim = g["meshes"][0]["primitives"][0]
    swap = {}   # accessor -> its new numbers
    for k, i in prim["attributes"].items():
        swap[i] = np.stack([new["u"], new["w"]], 1).astype("<f4") if k == "TEXCOORD_0" else glb.read(i)[new["v"]]
    swap[prim["indices"]] = index.astype("<u4").reshape(-1, 1)
    out, views = bytearray(), []
    def add(b, old):
        out.extend(b"\0" * (-len(out) % 4))
        v = {k: x for k, x in old.items() if k not in ("byteOffset", "byteLength", "byteStride")}
        views.append(dict(v, byteOffset=len(out), byteLength=len(b)))
        out.extend(b)
        return len(views) - 1
    old = g["bufferViews"]
    for i, a in enumerate(g["accessors"]):
        v = swap[i] if i in swap else glb.read(i)
        a["bufferView"] = add(v.tobytes(), old[a["bufferView"]])
        a.pop("byteOffset", None)
        a["count"] = len(v)
        if i == prim["indices"]:
            a["componentType"] = 5125
    for im in g["images"]:
        tag = next(t for t in SHEETS if im["name"].endswith("_" + t))
        b = io.BytesIO()
        Image.open(f"{folder}/T_{name}_{tag}.png").convert("RGB").save(b, "JPEG", quality=94, subsampling=0)
        im.update(bufferView=add(b.getvalue(), old[im["bufferView"]]), mimeType="image/jpeg")
    g["bufferViews"], g["buffers"] = views, [{"byteLength": len(out) + -len(out) % 4}]
    out.extend(b"\0" * (-len(out) % 4))
    j = json.dumps(g, separators=(",", ":")).encode()
    j += b" " * (-len(j) % 4)
    with open(dst, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(j) + len(out)) + struct.pack("<I4s", len(j), b"JSON") + j + struct.pack("<I4s", len(out), b"BIN\0") + out)


def same(a, b):
    """Every corner of every triangle, bone and clip as it was? Returns what changed."""
    bad = []
    for k, i in a.prim["attributes"].items():
        if k != "TEXCOORD_0" and not np.array_equal(a.read(i)[a.tri], b.read(b.prim["attributes"][k])[b.tri]):
            bad.append(k)
    for part in ("nodes", "skins", "animations", "scenes", "meshes", "materials"):
        if a.g.get(part) != b.g.get(part):
            bad.append(part)
    skip = set(a.prim["attributes"].values()) | {a.prim["indices"]}
    bad += [f"numbers {i}" for i in range(len(a.g["accessors"])) if i not in skip and not np.array_equal(a.read(i), b.read(i))]
    return bad


def main():
    module, src, dst, scans = sys.argv[1:5]
    size = (sys.argv[5:] + ["4096"])[0]
    sys.path.insert(0, HERE)
    os.environ["TUNNELER_GLB"] = src
    folder = os.environ.get("REPAINT_DIR") or tempfile.mkdtemp()
    sys.argv = ["paint.py", "--", module, folder, scans, size]
    M = runpy.run_path(os.path.join(HERE, "paint.py"))["M"]
    uv = np.zeros((len(M.glb.tri), 3, 2), np.float32)
    for k, faces in M.groups.items():
        a = np.empty(len(faces) * 6, np.float32)
        M.obs[k].data.uv_layers[0].data.foreach_get("uv", a)
        uv[faces] = a.reshape(-1, 3, 2)
    uv[..., 1] = 1 - uv[..., 1]
    put_back(M.glb, uv, folder, M.name, dst)
    bad = same(M.glb, type(M.glb)(dst))
    print("REPAINT", "changed by mistake: " + ", ".join(bad) if bad else "ok, shape, bones and clips as they were", os.path.getsize(dst) // 1000000, "MB")
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
