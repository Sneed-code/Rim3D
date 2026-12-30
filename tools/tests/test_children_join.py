"""tools/children/join_parts.py: three skinned meshes on one skin become one mesh with three materials."""
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "children"))
import join_parts  # noqa: E402


class JoinParts(unittest.TestCase):
    def test_one_mesh_three_materials(self):
        gltf = {"asset": {"version": "2.0"}, "skins": [{"joints": [3]}],
                "nodes": [{"mesh": i, "skin": 0} for i in range(3)] + [{"name": "Hips"}],
                "meshes": [{"name": str(i), "primitives": [{"attributes": {}, "material": i}]} for i in range(3)]}
        text = json.dumps(gltf).encode()
        text += b" " * (-len(text) % 4)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "Child_Ann.glb"
            path.write_bytes(struct.pack("<IIIII", 0x46546C67, 2, 32 + len(text), len(text), 0x4E4F534A) + text + struct.pack("<II", 4, 0x004E4942) + b"abcd")
            join_parts.join(path)
            made, rest = join_parts.read(path)
            self.assertEqual([[p["material"] for p in m["primitives"]] for m in made["meshes"]], [[0, 1, 2]])
            self.assertEqual([n.get("mesh") for n in made["nodes"]], [0, None, None, None])
            self.assertEqual((rest[8:], struct.unpack_from("<I", path.read_bytes(), 8)[0]), (b"abcd", path.stat().st_size))
            before = path.read_bytes()
            join_parts.join(path)
            self.assertEqual(path.read_bytes(), before)


if __name__ == "__main__":
    unittest.main()
