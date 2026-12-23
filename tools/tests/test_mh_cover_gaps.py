"""Skin given back where a garment opens (tools/makehuman/mh_cover_gaps.py): the parts that need no Blender."""
import os
import sys
import unittest

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "makehuman"))
from mh_cover_gaps import at_seam, chosen, clear  # noqa: E402


class CoverGaps(unittest.TestCase):
    def test_only_what_helps_is_drawn_again(self):
        which = np.array([10, 11, 12, 13])
        rows = {
            "average": (which, np.array([0, 0, 0, 0]), np.array([0, 1, 0, 0])),
            "obese": (which, np.array([2, 5, 0, 1]), np.array([0, 0, 3, 1])),
        }
        # 11 would poke through on an ordinary body, 12 is never a gap, 13 would poke through as often as it helps.
        self.assertEqual(chosen(rows).tolist(), [10])

    def test_one_garments_bit_goes_inside_the_triangle_only(self):
        bits = np.full((128, 128), 0b101, dtype=np.uint32)
        uv = np.array([[[0.25, 0.25], [0.3125, 0.25], [0.25, 0.3125]]])
        clear(bits, uv, [0], 2)
        self.assertEqual(bits[33, 33], 0b001)
        self.assertEqual(bits[39, 39], 0b101)
        self.assertEqual(bits[30, 30], 0b101)
        clear(bits, uv[:, ::-1], [0], 0)    # wound the other way round
        self.assertEqual(bits[33, 33], 0)

    def test_a_sliver_at_a_seam_touches_nothing(self):
        bits = np.full((64, 64), 1, dtype=np.uint32)
        uv = np.array([[[0.1, 0.1], [0.12, 0.1], [0.9, 0.8]], [[0.5, 0.5], [0.56, 0.5], [0.5, 0.56]]])
        self.assertEqual([at_seam(t) for t in uv], [True, False])
        clear(bits, uv, [0], 0)
        self.assertTrue((bits == 1).all())
        clear(bits, uv, [1], 0)
        self.assertEqual(bits[33, 33], 0)


if __name__ == "__main__":
    unittest.main()
