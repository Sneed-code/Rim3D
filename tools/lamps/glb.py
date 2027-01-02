"""Reading and writing GLB files with numpy alone, so it runs in plain Python and inside Blender (docs/design/lamps.md)."""
import io
import json
import os
import struct
from urllib.parse import unquote

import numpy as np

KINDS = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


class Glb:
    """A GLB in memory: `json` is its document, accessors are read as arrays, new ones are appended."""

    def __init__(self, path):
        with open(path, "rb") as f:
            data = f.read()
        self.folder = os.path.dirname(os.path.abspath(path))
        if data[:4] != b"glTF":
            raise ValueError("not a GLB: " + str(path))
        n = struct.unpack_from("<I", data, 12)[0]
        self.json = json.loads(data[20:20 + n])
        at = 20 + n
        self.bin = bytearray(data[at + 8:at + 8 + struct.unpack_from("<I", data, at)[0]]) if at < len(data) else bytearray()

    def read(self, i):
        """Accessor i as (count, width), numbers scaled to floats where the file says so."""
        a = self.json["accessors"][i]
        kind, wide = np.dtype(KINDS[a["componentType"]]), WIDTH[a["type"]]
        if "bufferView" not in a:
            out = np.zeros((a["count"], wide), kind)
        else:
            v = self.json["bufferViews"][a["bufferView"]]
            if "EXT_meshopt_compression" in v.get("extensions", {}):
                raise ValueError("compressed buffers")
            start = v.get("byteOffset", 0) + a.get("byteOffset", 0)
            step = v.get("byteStride", kind.itemsize * wide)
            out = np.ndarray((a["count"], wide), kind, self.bin, start, (step, kind.itemsize)).copy()
        if a.get("normalized"):
            out = np.maximum(out / float(np.iinfo(kind).max), -1.0).astype(np.float32)
        return out

    def add(self, array, target=34962):
        """Append an array as a new accessor; its index."""
        array = np.ascontiguousarray(array)
        if array.ndim == 1:
            array = array[:, None]
        code = {np.dtype(v): k for k, v in KINDS.items()}[array.dtype]
        while len(self.bin) % 4:
            self.bin.append(0)
        views = self.json.setdefault("bufferViews", [])
        views.append({"buffer": 0, "byteOffset": len(self.bin), "byteLength": array.nbytes, "target": target})
        self.bin += array.tobytes()
        row = {"bufferView": len(views) - 1, "componentType": code, "count": len(array),
               "type": {1: "SCALAR", 2: "VEC2", 3: "VEC3", 4: "VEC4"}[array.shape[1]]}
        if target == 34962:
            row["min"], row["max"] = [float(x) for x in array.min(0)], [float(x) for x in array.max(0)]
        self.json["accessors"].append(row)
        return len(self.json["accessors"]) - 1

    def image(self, i):
        """The bytes of image i, or None if it isn't inside the file."""
        v = self.json["images"][i].get("bufferView")
        if v is None:
            return None
        v = self.json["bufferViews"][v]
        return bytes(self.bin[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]])

    def take_in(self):
        """Pictures that lie beside the file come into it: written elsewhere, it would stand without them (the cruise missile launcher,
        made again on the PC without one of its ten pictures, 2027-01-02)."""
        for image in self.json.get("images", []):
            uri = image.get("uri", "")
            if not uri or uri.startswith("data:"):
                continue
            file = os.path.join(self.folder, unquote(uri))
            if not os.path.isfile(file):
                raise ValueError("picture missing beside the model: " + uri)
            with open(file, "rb") as f:
                data = f.read()
            while len(self.bin) % 4:
                self.bin.append(0)
            views = self.json.setdefault("bufferViews", [])
            views.append({"buffer": 0, "byteOffset": len(self.bin), "byteLength": len(data)})
            self.bin += data
            del image["uri"]
            image.update(bufferView=len(views) - 1, mimeType="image/jpeg" if uri.lower().endswith((".jpg", ".jpeg")) else "image/png")
            image.setdefault("name", os.path.splitext(os.path.basename(unquote(uri)))[0])

    def write(self, path):
        while len(self.bin) % 4:
            self.bin.append(0)
        self.json.setdefault("buffers", [{}])[0]["byteLength"] = len(self.bin)
        text = json.dumps(self.json, separators=(",", ":")).encode()
        text += b" " * (-len(text) % 4)
        with open(path, "wb") as f:
            f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(self.bin)))
            f.write(struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(self.bin), b"BIN\0") + self.bin)

    def worlds(self):
        """[(node index, 4x4 world matrix)] of every node, parents first."""
        nodes = self.json.get("nodes", [])
        child = {c for n in nodes for c in n.get("children", [])}
        out, stack = [], [(i, np.eye(4)) for i in range(len(nodes)) if i not in child]
        while stack:
            i, above = stack.pop()
            here = above @ local(nodes[i])
            out.append((i, here))
            stack += [(c, here) for c in nodes[i].get("children", [])]
        return out


def local(node):
    if "matrix" in node:
        return np.array(node["matrix"], float).reshape(4, 4).T
    x, y, z, w = node.get("rotation", (0, 0, 0, 1))
    m = np.eye(4)
    m[:3, :3] = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                          [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                          [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]) * np.array(node.get("scale", (1, 1, 1)))
    m[:3, 3] = node.get("translation", (0, 0, 0))
    return m


def pixels(data, most=1024):
    """A picture's bytes as (height, width, 3) floats 0..1, as stored, no larger than `most`. PIL, or Blender where there is no PIL."""
    try:
        from PIL import Image
    except ImportError:
        return _blender_pixels(data, most)
    Image.MAX_IMAGE_PIXELS = None
    im = Image.open(io.BytesIO(data))
    im.draft("RGB", (most, most))
    im = im.convert("RGB")
    if max(im.size) > most:
        im = im.reduce(max(1, max(im.size) // most))
    return np.asarray(im, np.float32) / 255.0


def _blender_pixels(data, most):
    import os
    import tempfile

    import bpy
    fd, path = tempfile.mkstemp(suffix=".png" if data[:4] == b"\x89PNG" else ".jpg")
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(data)
        im = bpy.data.images.load(path)
        im.colorspace_settings.name = "Non-Color"
        w, h = im.size
        k = max(1, max(w, h) // most)
        flat = np.empty(w * h * 4, np.float32)
        im.pixels.foreach_get(flat)
        bpy.data.images.remove(im)
    finally:
        os.unlink(path)
    return flat.reshape(h, w, 4)[::-1][::k, ::k, :3].copy()
