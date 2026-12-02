"""Garments taking the skin's bone weights (tools/makehuman/mh_common.py follow_skin_weights), without Blender: only the
numpy mixing (skin_weight_mix)."""
import os
import sys
import types
import unittest

try:
    import numpy as np
except ImportError:
    np = None

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "makehuman"))
mhc = None
if np is not None:
    for name in ("bpy", "mathutils", "mathutils.bvhtree", "mathutils.kdtree"):
        sys.modules.setdefault(name, types.ModuleType(name))
    sys.modules["mathutils"].Matrix = sys.modules["mathutils"].Vector = object
    import mh_common as mhc  # noqa: E402


@unittest.skipIf(np is None, "needs numpy")
class GarmentSkinWeights(unittest.TestCase):
    def test_close_points_take_the_skins_weights(self):
        own = [[1.0, 0.0, 0.0]]
        skin = [[0.0, 0.6, 0.4]]
        out = mhc.skin_weight_mix(own, skin, [1.0])
        np.testing.assert_allclose(out[0], [0.0, 0.6, 0.4])

    def test_far_points_keep_their_own(self):
        out = mhc.skin_weight_mix([[0.7, 0.3, 0.0]], [[0.0, 0.0, 1.0]], [0.0])
        np.testing.assert_allclose(out[0], [0.7, 0.3, 0.0])

    def test_halfway_blends_and_rows_sum_to_one(self):
        out = mhc.skin_weight_mix([[2.0, 0.0]], [[0.0, 0.5]], [0.5])  # unnormalised inputs
        np.testing.assert_allclose(out[0], [0.5, 0.5])
        self.assertAlmostEqual(float(out.sum()), 1.0)

    def test_no_skin_found_keeps_own(self):
        out = mhc.skin_weight_mix([[0.25, 0.75]], [[0.0, 0.0]], [1.0])
        np.testing.assert_allclose(out[0], [0.25, 0.75])

    def test_at_most_eight_bones_and_no_crumbs(self):
        skin = np.full((1, 12), 1.0 / 12.0)
        skin[0, 0] = 0.5
        out = mhc.skin_weight_mix(np.zeros((1, 12)), skin, [1.0])
        self.assertLessEqual(int((out > 0).sum()), 8)
        self.assertAlmostEqual(float(out.sum()), 1.0)
        out = mhc.skin_weight_mix([[0.999, 0.001]], [[0.0, 0.0]], [0.0])
        np.testing.assert_allclose(out[0], [0.999, 0.001])  # own kept as is when not following
        out = mhc.skin_weight_mix([[0.0, 0.0]], [[0.998, 0.002]], [1.0])
        np.testing.assert_allclose(out[0], [1.0, 0.0])


if __name__ == "__main__":
    unittest.main()
