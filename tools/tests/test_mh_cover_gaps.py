"""Skin given back where a garment opens (tools/makehuman/mh_cover_gaps.py): the parts that need no Blender."""
import os
import sys
import unittest

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "makehuman"))
from mh_cover_gaps import chosen, clear  # noqa: E402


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
        bits = np.full((16, 16), 0b101, dtype=np.uint32)
        uv = np.array([[[0.25, 0.25], [0.75, 0.25], [0.25, 0.75]]])
        clear(bits, uv, [0], 2)
        self.assertEqual(bits[5, 5], 0b001)
        self.assertEqual(bits[12, 12], 0b101)
        self.assertEqual(bits[1, 1], 0b101)
        clear(bits, uv[:, ::-1], [0], 0)    # wound the other way round
        self.assertEqual(bits[5, 5], 0)


if __name__ == "__main__":
    unittest.main()
