"""mh_hair_import.py: reading the MetaHuman grooms' strands and picking the groom head's cranium (numpy only)."""
import os
import struct
import sys
import tempfile
import unittest

try:
    import numpy as np
except ImportError:  # the CI runner's Python may have no numpy: nothing to test there
    np = None

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "makehuman"))
mhi = None
if np is not None:
    import mh_hair_import as mhi  # noqa: E402


def write_strands(path, strands):
    counts = [len(s) for s in strands]
    pts = np.concatenate(strands).astype("<f4")
    with open(path, "wb") as f:
        f.write(b"RHS1" + struct.pack("<ii", len(counts), len(pts)))
        f.write(np.array(counts, dtype="<i4").tobytes())
        f.write(pts.tobytes())


def strand(x, y):
    return np.array([[x, y, 160.0 - k] for k in range(5)])


@unittest.skipIf(np is None, "needs numpy")
class MetaHumanHairImportTest(unittest.TestCase):
    def test_reads_every_strand_in_metres_blender_axes(self):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "a.strands")
            write_strands(path, [strand(x, 1.0) for x in range(40)])
            counts, pts = mhi.load_strands(path)
            self.assertEqual(len(counts), 40)
            self.assertEqual(int(counts.sum()), 200)
            np.testing.assert_allclose(pts[5], [0.01, -0.01, 1.60], atol=1e-6)  # second root: cm -> m, y flipped

    def test_refuses_an_export_whose_strands_are_copies_of_one(self):
        # The old export read every curve from offset 0 (sneed 2026-12-02: "bald with tiny whispers").
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "b.strands")
            write_strands(path, [strand(3.0, 1.0) for _ in range(100)])
            with self.assertRaises(ValueError):
                mhi.load_strands(path)

    def test_crown_by_depth_ignores_a_misplaced_head_joint(self):
        rng = np.random.default_rng(1)
        v = rng.normal(size=(4000, 3))
        v = v / np.linalg.norm(v, axis=1)[:, None] * 0.08 + [0.0, 0.0, 1.5]  # a skull, top at 1.58
        by_depth = mhi.crown(v, head_z=1.55, depth=0.06)
        by_joint = mhi.crown(v, head_z=1.55)
        self.assertAlmostEqual(by_depth[:, 2].min(), 1.52, delta=0.005)
        self.assertGreater(len(by_depth), 2 * len(by_joint))
        _, r = mhi.fit_sphere(by_depth)
        self.assertAlmostEqual(r, 0.08, delta=0.002)


if __name__ == "__main__":
    unittest.main()
