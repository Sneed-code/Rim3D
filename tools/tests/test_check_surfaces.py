"""Tests for tools/check_surfaces.py: the lists hold together, a plain model is caught, and one with grain passes."""
import io
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))
import check_surfaces  # noqa: E402

try:
    import numpy as np
    from PIL import Image
except ImportError:  # GitHub's plain Python: only the lists are tested there
    np = None


def png(pixels):
    out = io.BytesIO()
    Image.fromarray(np.uint8(np.clip(pixels, 0, 255))).save(out, "PNG")
    return out.getvalue()


def square(path, metres, pictures):
    """A GLB of one flat square with a colour, a bump and a gloss picture."""
    m = metres
    blobs = [np.array([[0, 0, 0], [m, 0, 0], [m, m, 0], [0, m, 0]], "<f4").tobytes(), np.array([[0, 0], [1, 0], [1, 1], [0, 1]], "<f4").tobytes(),
             np.array([0, 1, 2, 0, 2, 3], "<u2").tobytes(), *pictures]
    views, data = [], b""
    for b in blobs:
        data += b"\0" * (-len(data) % 4)
        views.append({"buffer": 0, "byteOffset": len(data), "byteLength": len(b)})
        data += b
    count = len(pictures)
    material = {"name": "M", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}
    if count > 1:
        material["normalTexture"] = {"index": 1}
        material["pbrMetallicRoughness"]["metallicRoughnessTexture"] = {"index": 2}
    doc = json.dumps({
        "nodes": [{"mesh": 0}], "materials": [material], "bufferViews": views, "buffers": [{"byteLength": len(data)}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "TEXCOORD_0": 1}, "indices": 2, "material": 0}]}],
        "accessors": [{"bufferView": i, "componentType": c, "count": n, "type": t} for i, c, n, t in ((0, 5126, 4, "VEC3"), (1, 5126, 4, "VEC2"), (2, 5123, 6, "SCALAR"))],
        "textures": [{"source": i} for i in range(count)], "images": [{"bufferView": 3 + i, "mimeType": "image/png"} for i in range(count)]}).encode()
    doc += b" " * (-len(doc) % 4)
    path.write_bytes(struct.pack("<4sII", b"glTF", 2, 28 + len(doc) + len(data)) + struct.pack("<I4s", len(doc), b"JSON") + doc + struct.pack("<I4s", len(data), b"BIN\0") + data)


class Lists(unittest.TestCase):
    def test_lists_and_materials_agree(self):
        self.assertEqual(check_surfaces.check_code(), [])


@unittest.skipUnless(np, "needs numpy and Pillow")
class Models(unittest.TestCase):
    def fails(self, metres, pictures):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "Thing.glb"
            square(path, metres, pictures)
            return check_surfaces.measure(path)["fails"]

    def setUp(self):
        self.noise = np.random.default_rng(1).normal(0, 1, (512, 512, 3)).repeat(2, 0).repeat(2, 1)
        self.flat = png(np.full((1024, 1024, 3), 128.0))

    def test_one_flat_colour_is_caught(self):
        self.assertEqual(self.fails(1.0, [self.flat, self.flat, self.flat]), ["big"])

    def test_grain_passes(self):
        # Broad patches as well as fine noise: what a real scan has at both sizes that are measured.
        patches = np.kron(np.random.default_rng(2).normal(0, 12, (64, 64)), np.ones((16, 16)))[..., None]
        self.assertEqual(self.fails(1.0, [png(110 + patches + 5 * self.noise), png(np.array([128, 128, 255]) + 8 * self.noise), self.flat]), [])

    def test_blacker_than_soot_is_caught(self):
        patches = np.kron(np.random.default_rng(2).normal(0, 4, (64, 64)), np.ones((16, 16)))[..., None]
        bumps = png(np.array([128, 128, 255]) + 8 * self.noise)
        paint = png(np.full((1024, 1024, 3), (255.0, 128.0, 0.0)))
        metal = png(np.full((1024, 1024, 3), (255.0, 128.0, 255.0)))
        self.assertEqual(self.fails(1.0, [png(18 + patches.repeat(3, 2)), bumps, paint]), ["dark"])
        self.assertEqual(self.fails(1.0, [png(18 + patches.repeat(3, 2)), bumps, metal]), [])  # bare metal throws light on by its shine

    def test_missing_bumps_and_too_few_pixels_are_caught(self):
        self.assertEqual(self.fails(20.0, [png(110 + 30 * self.noise)]), ["nomap", "blurred"])


if __name__ == "__main__":
    unittest.main()
