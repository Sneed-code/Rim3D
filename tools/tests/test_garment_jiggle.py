"""Garments taking the skin's soft-bone weights (tools/makehuman/mh_common.py follow_soft_bones), without Blender: only
the numpy maths."""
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
class GarmentJiggle(unittest.TestCase):
    def test_share_fades_away_from_the_skin(self):
        s = mhc.jiggle_follow_share([0.0, 0.03, 0.055, 0.08, 0.2])
        self.assertAlmostEqual(s[0], 1.0)
        self.assertAlmostEqual(s[1], 1.0)
        self.assertTrue(0.0 < s[2] < 1.0)
        self.assertAlmostEqual(s[3], 0.0)
        self.assertAlmostEqual(s[4], 0.0)

    def test_mix_keeps_each_points_total(self):
        own = np.array([[0.6, 0.4], [1.0, 0.0], [0.5, 0.5]])
        soft = np.array([[0.5, 0.0], [0.0, 0.0], [0.3, 0.2]])
        share = np.array([1.0, 1.0, 0.5])
        o, a = mhc.jiggle_weight_mix(own, soft, share)
        np.testing.assert_allclose(o.sum(1) + a.sum(1), own.sum(1))
        np.testing.assert_allclose(a[0], [0.5, 0.0])
        np.testing.assert_allclose(o[0], [0.3, 0.2])
        np.testing.assert_allclose(a[1], [0.0, 0.0])
        np.testing.assert_allclose(a[2], [0.15, 0.1])

    def test_mix_is_capped(self):
        o, a = mhc.jiggle_weight_mix(np.array([[1.0]]), np.array([[0.8, 0.8]]), np.array([1.0]))
        self.assertAlmostEqual(float(a.sum()), 0.95)
        self.assertAlmostEqual(float(o.sum()), 0.05)


if __name__ == "__main__":
    unittest.main()
