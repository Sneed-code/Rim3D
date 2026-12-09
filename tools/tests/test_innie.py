"""The creator's innie vulva (tools/makehuman/mh_common.innie_positions), the numpy part without Blender: on a made-up
vulva (outer lips on an arc round the crotch, cleft walls and a protruding inner lip between them) the inner lip sinks
under the closed lips, the outer lips close in, and skin away from the slit stays put."""
import math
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
    for name in ("Matrix", "Vector"):
        if not hasattr(mathutils, name):
            setattr(mathutils, name, object)
    import mh_common as mh  # noqa: E402

CENTRE = (-0.03, 0.79)   # y, z of the arc's middle
R = 0.07                 # the outer lips' distance from it


def point(x, deg, r):
    a = math.radians(deg)
    return [x, CENTRE[0] + r * math.cos(a), CENTRE[1] + r * math.sin(a)], [0.0, math.cos(a), math.sin(a)]


@unittest.skipIf(np is None, "needs numpy")
class Innie(unittest.TestCase):
    def make(self):
        pts, nrm, kind = [], [], []
        for deg in range(-160, -60, 2):
            for x in (-0.03, -0.016, -0.012, -0.009, 0.009, 0.012, 0.016, 0.03):   # outer lips and thighs
                p, n = point(x, deg, R)
                pts.append(p), nrm.append(n), kind.append("lip" if abs(x) < 0.02 else "far")
            if -134 <= deg <= -80:
                for x in (-0.004, 0.004):                                            # the cleft's walls
                    p, _ = point(x, deg, R - 0.004)
                    pts.append(p), nrm.append([-math.copysign(1.0, x), 0.0, 0.0]), kind.append("wall")
                p, n = point(0.001, deg, R + 0.002)                                 # an inner lip standing out
                pts.append(p), nrm.append(n), kind.append("inner")
        return np.array(pts), np.array(nrm), kind

    def test_inner_lip_sinks_lips_close_far_stays(self):
        P, N, kind = self.make()
        out, span = mh.innie_positions(P, N, 0.0, 0.715)
        self.assertIsNotNone(out)
        self.assertAlmostEqual(span[0], -134.0, delta=1.0)
        self.assertAlmostEqual(span[1], -80.0, delta=1.0)
        r = np.linalg.norm(out[:, 1:] - np.array(CENTRE), axis=1)
        for i, k in enumerate(kind):
            deg = math.degrees(math.atan2(P[i, 2] - CENTRE[1], P[i, 1] - CENTRE[0]))
            if k == "inner" and -120 < deg < -90:
                self.assertLess(r[i], R - 0.001)                    # under the closed lips
            if k == "lip" and abs(P[i, 0]) < 0.01 and -120 < deg < -90:
                self.assertLess(abs(out[i, 0]), 0.5 * abs(P[i, 0]))  # closed in towards the middle
            if k == "far" or deg < -165 or deg > -70:
                np.testing.assert_allclose(out[i], P[i], atol=1e-9)

    def test_no_cleft_no_change(self):
        P, N, kind = self.make()
        keep = [i for i, k in enumerate(kind) if k != "wall"]
        out, span = mh.innie_positions(P[keep], N[keep], 0.0, 0.715)
        self.assertIsNone(out)

    def test_large_innie_stays_closed(self):
        # The genital size at its largest (8 mm along the normals) before the innie: the cleft's walls face across it
        # and used to cross over, so the innie folded them open (sneed 2026-12-09). Now nothing crosses the middle line
        # and the slit still closes.
        P, N, kind = self.make()
        W = np.where(np.abs(P[:, 0]) < 0.03, 1.0, 0.0)
        D = mh.fuller_offsets(P, N, W, 0.0, 0.008)
        big = P + D
        for i, k in enumerate(kind):
            if P[i, 0] != 0.0 and big[i, 0] != 0.0:
                self.assertEqual(math.copysign(1.0, P[i, 0]), math.copysign(1.0, big[i, 0]))
        out, _ = mh.innie_positions(big, N, 0.0, 0.715)
        self.assertIsNotNone(out)
        for i, k in enumerate(kind):
            deg = math.degrees(math.atan2(P[i, 2] - CENTRE[1], P[i, 1] - CENTRE[0]))
            if k in ("wall", "inner") and -120 < deg < -90:
                self.assertLess(abs(out[i, 0]), 0.002)   # the slit's sides meet: no opening

    def test_slimmer_never_crosses(self):
        P, N, kind = self.make()
        W = np.ones(len(P))
        D = mh.fuller_offsets(P, N, W, 0.0, -0.01)
        moved = P + D
        for i in range(len(P)):
            if P[i, 0] != 0.0:
                self.assertGreater(moved[i, 0] * P[i, 0], 0.0)


if __name__ == "__main__":
    unittest.main()
