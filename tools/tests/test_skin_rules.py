"""The skin rules' numbers agree between the drawing script and the shader, and nails land on the nail plates."""
import os
import re
import sys
import unittest

try:
    import cv2  # noqa: F401
    import numpy as np
    import scipy  # noqa: F401
except ImportError:  # the CI runner's Python may have none: nothing to test there
    np = None

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tools", "makehuman"))


@unittest.skipIf(np is None, "needs numpy, scipy and OpenCV")
class SkinRules(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import skin_rules
        cls.rules = skin_rules
        cls.mesh = skin_rules.Mesh()
        with open(os.path.join(ROOT, "game", "Source", "Rim3DEditor", "SkinRulesCommandlet.cpp"), encoding="utf-8") as f:
            cls.shader = f.read()

    def test_shader_has_the_same_areas_and_mirrors(self):
        areas = re.search(r"foot \? float4\(([^)]*)\) : float4\(([^)]*)\)", self.shader)
        for text, area in zip(areas.groups(), (self.rules.FOOT, self.rules.HAND)):
            u0, v0, u1, v1 = area
            np.testing.assert_allclose([float(x) for x in text.split(",")], [u0, v0, u1 - u0, v1 - v0], atol=1e-6)
        self.assertIn("at.x = %s - at.x" % self.rules.FOOT_MIRROR, self.shader)
        self.assertIn("at.x = %s - at.x" % self.rules.HAND_MIRROR, self.shader)

    def test_the_other_side_is_the_mirror(self):
        m = self.mesh
        for group, mirror in (("fingernails", self.rules.HAND_MIRROR), ("toenails", self.rules.FOOT_MIRROR)):
            uv = {}
            for quad, corners in zip(m.quads, m.quad_uvs):
                for p, t in zip(quad, corners):
                    uv[int(p)] = m.uv[t]
            points = [int(i) for i in m.groups[group]]
            left = [i for i in points if m.p[i, 0] > 0]
            right = np.array([i for i in points if m.p[i, 0] < 0])
            for i in left[::7]:
                j = right[np.abs(m.p[right] - m.p[i] * [-1, 1, 1]).sum(1).argmin()]
                self.assertAlmostEqual(uv[i][0], mirror - uv[int(j)][0], places=3)

    def test_the_lip_mask_sits_on_the_inner_edge_of_the_lips(self):
        r = self.rules
        lips = r.lip_edge(self.mesh, 1024)
        at = lambda u, v: lips[int(v * 1024), int(u * 1024)]
        self.assertGreater(at(0.9091, 0.5170), 0.95)      # the opening
        self.assertLess(at(0.8970, 0.5170), 0.35)         # the upper lip's outside
        self.assertEqual(at(0.8850, 0.5170), 0.0)         # the skin above it
        self.assertEqual(at(0.5, 0.5), -1.0)              # everywhere else it is body hair
        box = re.search(r"abs\(UV - float2\(([^)]*)\)\) < float2\(([^)]*)\)", self.shader)
        (cu, cv), (hu, hv) = ([float(x) for x in g.split(",")] for g in box.groups())
        np.testing.assert_allclose([cu - hu, cv - hv, cu + hu, cv + hv], r.MOUTH, atol=1e-6)

    def test_nails_are_painted_on_the_nail_plates_and_nowhere_near_the_wrist(self):
        for draw, group, joint in ((self.rules.draw_hand, "fingernails", "l-hand"), (self.rules.draw_foot, "toenails", "l-ankle")):
            s, out, palm, own = draw(self.mesh, 512)
            plates = self.mesh.components(group)
            self.assertEqual(len(plates), 5)
            for plate in plates:
                centre = self.mesh.p[plate].mean(0)
                near = s.hit & (np.linalg.norm(s.pos - centre, axis=2) < 0.2)
                self.assertGreater(out.nail[near].mean(), 0.9)
            at_joint = s.hit & (np.linalg.norm(s.pos - self.mesh.joint[joint], axis=2) < 3.0)
            self.assertEqual(float(out.nail[at_joint].max()), 0.0)


if __name__ == "__main__":
    unittest.main()
