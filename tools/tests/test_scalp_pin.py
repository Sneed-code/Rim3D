"""Face units never move the hair-covered scalp (tools/makehuman/scalp_follow.pin, sneed 2026-12-10: "surprised ... the
skull deforms and shows baldness"), on a sphere head with eyes in front."""
import os
import sys
import unittest

try:
    import numpy as np
except ImportError:  # the CI runner's Python may have no numpy
    np = None

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "makehuman"))


@unittest.skipIf(np is None, "needs numpy")
class ScalpPin(unittest.TestCase):
    def setUp(self):
        import scalp_follow
        self.sf = scalp_follow
        rng = np.random.default_rng(3)
        # A body 1.7 m tall along z: a column (the body) and a 9 cm sphere head on top, the face towards -y.
        body = np.c_[rng.uniform(-0.15, 0.15, 3000), rng.uniform(-0.1, 0.1, 3000), rng.uniform(0.0, 1.5, 3000)]
        d = rng.normal(size=(4000, 3))
        d /= np.linalg.norm(d, axis=1)[:, None]
        head = np.array([0.0, 0.0, 1.61]) + d * 0.09
        self.base = np.r_[body, head]
        eyes = np.array([[0.03, -0.085, 1.62], [-0.03, -0.085, 1.62]])
        self.frame = scalp_follow.Frame(self.base, eyes)

    def test_brow_raise_leaves_scalp_and_keeps_brows(self):
        # A brow raise that lifts the whole front of the head 4 mm (as the faceunits' and MetaHuman's do).
        front = (self.base[:, 1] < -0.02) & (self.base[:, 2] > 1.58)
        moved = self.base.copy()
        moved[front, 2] += 0.004
        out, worst = self.sf.pin(self.frame, {"body": self.base}, {"body": moved}, "body")
        new = out["body"]
        scalp = self.frame.scalp(self.base)
        self.assertGreater(scalp.sum(), 50)
        self.assertGreater(worst, 0.003)
        self.assertLess(np.abs(new[scalp] - self.base[scalp]).max(), 0.0012)  # the hairline edge may keep a little
        brows = front & (self.base[:, 2] < 1.625) & (self.base[:, 2] > 1.615)
        self.assertTrue(brows.any())
        self.assertGreater(np.abs(new[brows] - self.base[brows]).max(), 0.0035)  # the face still moves
        # Below the head (the body) nothing changes either way.
        self.assertEqual(np.abs(new[:3000] - moved[:3000]).max(), 0.0)

    def test_face_units_are_pinned_in_npz_step(self):
        import tempfile
        work = tempfile.mkdtemp()
        base_path = os.path.join(work, "_base.npz")
        np.savez(base_path, Body=self.base.reshape(-1).astype(np.float32))
        moved = self.base.copy()
        moved[self.base[:, 2] > 1.66, 2] += 0.004   # the crown
        face_path = os.path.join(work, "Face_AK_browInnerUp.npz")
        np.savez(face_path, Body=moved.reshape(-1).astype(np.float32))
        out = self.sf.follow_npz(base_path, {"Face_AK_browInnerUp": face_path}, os.path.join(work, "_scalp"), log=lambda *a: None)
        self.assertNotEqual(out["Face_AK_browInnerUp"], face_path)
        new = np.load(out["Face_AK_browInnerUp"])["Body"].reshape(-1, 3)
        scalp = self.frame.scalp(self.base)
        self.assertLess(np.abs(new[scalp] - self.base[scalp]).max(), 0.0012)


if __name__ == "__main__":
    unittest.main()
