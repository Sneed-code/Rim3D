"""Clothes following the skin under them (tools/makehuman/mh_common.follow_skin_morphs), the numpy part without Blender."""
import os
import sys
import types
import unittest

try:
    import numpy as np
except ImportError:  # the CI runner's Python may have no numpy
    np = None

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "makehuman"))
mh = None
if np is not None:
    sys.modules.setdefault("bpy", types.ModuleType("bpy"))
    mathutils = sys.modules.setdefault("mathutils", types.ModuleType("mathutils"))
    mathutils.Matrix = object
    mathutils.Vector = getattr(mathutils, "Vector", object)
    import mh_common as mh  # noqa: E402


@unittest.skipIf(np is None, "needs numpy")
class GarmentFollow(unittest.TestCase):
    def test_point_keeps_its_spot_and_gap(self):
        tri = np.array([[[0, 0, 0], [1, 0, 0], [0, 1, 0]]], float)
        bary = np.array([[0.5, 0.25, 0.25]])
        offset = np.array([[0.0, 0.0, 0.02]])                 # 2 cm off the skin
        moved = tri + np.array([0.0, 0.0, -0.05])             # a thinner body: skin 5 cm in
        d = mh.skin_follow_deltas(tri, bary, offset, moved)
        np.testing.assert_allclose(d, [[0, 0, -0.05]], atol=1e-12)
        # The skin turned a quarter turn about x: the gap turns with it.
        rot = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], float)
        d = mh.skin_follow_deltas(tri, bary, offset, tri @ rot.T)
        spot = (bary[0] @ tri[0]) @ rot.T
        np.testing.assert_allclose(d[0] + bary[0] @ tri[0] + offset[0], spot + rot @ offset[0], atol=1e-12)

    def test_weight_fades_with_distance(self):
        w = mh.garment_follow_weight([0.0, 0.03, 0.05, 0.07, 0.2])
        self.assertEqual(w[0], 1.0)
        self.assertEqual(w[1], 1.0)
        self.assertTrue(0.0 < w[2] < 1.0)
        self.assertEqual(w[3], 0.0)
        self.assertEqual(w[4], 0.0)


if __name__ == "__main__":
    unittest.main()
