"""Tests for MetaHuman's face shapes on the MakeHuman head (tools/makehuman/mh_faceshapes.py, assets/mh_faceshapes) and the
creator.json morphs made from them. The transfer itself needs a MetaHuman DNA file (not in Git), so these check its
output and the pieces that need no DNA.

Run: python3 -m unittest discover -s tools/tests
"""
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

try:
    import numpy as np
except ImportError:  # the CI data job has plain Python: only the checks that need no numpy run there
    np = None

TOOLS = Path(__file__).resolve().parent.parent
REPO = TOOLS.parent
sys.path.insert(0, str(TOOLS / "makehuman"))
sys.path.insert(0, str(TOOLS))

from face_mocap import ARKIT  # noqa: E402

mh_faceshapes = None
if np is not None:
    import mh_faceshapes  # noqa: E402

SHAPES = REPO / "assets" / "mh_faceshapes"
BASE_VERTS = 19158  # MakeHuman's base mesh (hm08)


def read_target(path):
    rows = [l.split() for l in open(path, encoding="utf-8") if l.strip() and not l.startswith("#")]
    return np.array([int(r[0]) for r in rows]), np.array([[float(x) for x in r[1:4]] for r in rows])


class MhFaceShapesFilesTests(unittest.TestCase):
    def test_every_arkit_shape_but_mouth_close(self):
        have = sorted(p.name[:-len(".target")] for p in SHAPES.glob("*.target"))
        self.assertEqual(have, sorted(a for a in ARKIT if a != "mouthClose"))

    def test_creator_morphs(self):
        spec = json.load(open(TOOLS / "makehuman" / "creator.json", encoding="utf-8"))
        for base in spec["bases"]:
            mh = {k: v for k, v in base["morphs"].items() if k.startswith("Face_MH_")}
            self.assertEqual(len(mh), len(list(SHAPES.glob("*.target"))), base["name"])
            for name, change in mh.items():
                curve = name[len("Face_MH_"):]
                self.assertEqual(change, {"targets": {"{mhfaces}/" + curve: 1.0}})
                self.assertTrue((SHAPES / (curve + ".target")).exists(), name)
                self.assertIn("Face_AK_" + curve, base["morphs"], name)


@unittest.skipIf(np is None, "needs numpy")
class MhFaceShapesTests(unittest.TestCase):

    def test_targets_are_sane(self):
        for path in SHAPES.glob("*.target"):
            idx, d = read_target(path)
            self.assertGreater(len(idx), 50, path.name)
            self.assertTrue((idx >= 0).all() and (idx < BASE_VERTS).all(), path.name)
            self.assertEqual(len(set(idx.tolist())), len(idx), path.name)
            move = np.linalg.norm(d, axis=1).max()
            # Decimetres: a face shape moves something by 2 mm to 4 cm, never more.
            self.assertGreater(move, 0.02, path.name)
            self.assertLess(move, 0.4, path.name)

    def test_sides_mirror(self):
        # MetaHuman's left and right shapes are near mirror images: the transfer keeps them so on our symmetric base.
        for left in [a for a in ARKIT if a.endswith("Left")]:
            right = left[:-4] + "Right"
            if not (SHAPES / (left + ".target")).exists():
                continue
            _, dl = read_target(SHAPES / (left + ".target"))
            _, dr = read_target(SHAPES / (right + ".target"))
            a, b = np.linalg.norm(dl, axis=1).max(), np.linalg.norm(dr, axis=1).max()
            self.assertLess(abs(a - b) / max(a, b), 0.35, left)

    def test_similarity_recovers_transform(self):
        rng = np.random.default_rng(1)
        a = rng.normal(size=(6, 3))
        th = 0.3
        R = np.array([[np.cos(th), -np.sin(th), 0], [np.sin(th), np.cos(th), 0], [0, 0, 1]])
        b = (1.7 * (R @ a.T)).T + np.array([1.0, -2.0, 0.5])
        s, R2, t = mh_faceshapes.similarity(a, b)
        self.assertAlmostEqual(s, 1.7, places=6)
        self.assertTrue(np.allclose(R2, R, atol=1e-6))
        self.assertTrue(np.allclose(t, [1.0, -2.0, 0.5], atol=1e-6))

    def test_write_target_skips_still_vertices(self):
        d = np.zeros((10, 3))
        d[3] = [0.1, 0.0, 0.0]
        d[7] = [0.0, 0.0, 0.0001]
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "x.target")
            self.assertEqual(mh_faceshapes.write_target(path, d), 1)
            idx, dl = read_target(path)
            self.assertEqual(idx.tolist(), [3])
            self.assertAlmostEqual(dl[0, 0], 0.1)


if __name__ == "__main__":
    unittest.main()
