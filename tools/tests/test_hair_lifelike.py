"""Tests for tools/makehuman/hair_lifelike.py: the parts that need no Blender."""
import json
import sys
import unittest
from pathlib import Path

try:
    import numpy as np
except ImportError:
    np = None

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "makehuman"))
if np is not None:
    import hair_lifelike as hl  # noqa: E402


@unittest.skipIf(np is None, "numpy not installed")
class Lifelike(unittest.TestCase):
    def test_near_guides_are_the_nearest_in_order(self):
        rng = np.random.default_rng(1)
        guides, roots = rng.random((200, 3)), rng.random((50, 3))
        idx, dist = hl.near_guides(roots, guides, 6, chunk=7)
        true = np.sort(np.linalg.norm(roots[:, None] - guides[None], axis=2), axis=1)[:, :6]
        np.testing.assert_allclose(dist, true, atol=2e-3)
        self.assertTrue((np.diff(dist, axis=1) >= 0).all())

    def test_thinner_hair_covers_as_much(self):
        n = 4000
        style = {"points": np.zeros((n, 5, 3)), "end": np.full(n, 4), "width": np.full(n, 7e-5), "idx": np.zeros((n, 6), int),
                 "weights": np.zeros((n, 6, 5)), "fly": np.zeros(n, bool), "stray": np.zeros(n, bool),
                 "baby": np.zeros((100, 14, 3)), "baby_width": np.full(100, 3e-5)}
        far = hl.thinner(style, 0.25, np.random.default_rng(2))
        self.assertEqual(len(far["points"]), 1000)
        self.assertEqual(len(far["baby"]), 25)
        self.assertAlmostEqual(float(far["width"][0]), 14e-5)
        self.assertEqual(len(style["points"]), n)

    def test_trial_style_does_not_touch_the_grown_styles(self):
        styles = json.loads((ROOT / "tools/makehuman/lifelike_styles.json").read_text())["styles"]
        grown = json.loads((ROOT / "tools/makehuman/hair_styles.json").read_text())["styles"]
        self.assertFalse(set(styles) & set(grown))


if __name__ == "__main__":
    unittest.main()
