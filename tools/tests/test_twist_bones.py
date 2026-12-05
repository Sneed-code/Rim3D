"""Twist bone weights (tools/makehuman/mh_common.py add_twist_bones), without Blender: only the hat shares along a limb."""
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
class TwistBones(unittest.TestCase):
    def forearm(self, t):
        hats = [h for name, limb, _, _, h in mhc.TWIST_BONES if limb.startswith("lowerarm")]
        twists = [float(mhc.twist_shares(t, c, w)) for c, w in hats]
        return 1.0 - sum(twists), twists

    def test_forearm_shares_sum_to_one_and_ease_along(self):
        for t in np.linspace(-0.2, 1.2, 29):
            keep, twists = self.forearm(t)
            self.assertGreaterEqual(keep, -1e-9)
            self.assertAlmostEqual(keep + sum(twists), 1.0)
        # The roll each point gets (0 for the forearm bone, 0.5 and 1 for the twist bones) rises evenly with t.
        roll = [self.forearm(t)[1][0] * 0.5 + self.forearm(t)[1][1] for t in np.linspace(0.0, 1.0, 11)]
        np.testing.assert_allclose(roll, np.linspace(0.0, 1.0, 11), atol=1e-9)

    def test_upper_arm_twist_only_near_the_shoulder(self):
        c, w = [h for name, limb, _, _, h in mhc.TWIST_BONES if limb.startswith("upperarm")][0]
        self.assertAlmostEqual(float(mhc.twist_shares(-0.1, c, w)), 1.0)
        self.assertAlmostEqual(float(mhc.twist_shares(0.25, c, w)), 0.5)
        self.assertAlmostEqual(float(mhc.twist_shares(0.6, c, w)), 0.0)


if __name__ == "__main__":
    unittest.main()
