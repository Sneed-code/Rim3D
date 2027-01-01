"""The left eye's front has the same texture places as the right one's (tools/makehuman/mh_eye_uv.py)."""
import os
import sys
import unittest

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "makehuman"))
import mh_eye_uv  # noqa: E402


def eyes():
    """Two flat grids of 8 x 8 faces, mirrored, on the texture's round piece."""
    g = np.stack(np.meshgrid(np.arange(9), np.arange(9)), -1).reshape(-1, 2)
    right = np.c_[-30 - g[:, 0], np.zeros(81), g[:, 1]] * 0.001
    points = np.r_[right, right * [-1, 1, 1]]
    face = np.array([[i + j * 9, i + 1 + j * 9, i + 10 + j * 9, i + 9 + j * 9] for j in range(8) for i in range(8)])
    corners = np.r_[face, face + 81].ravel()
    return points, corners, (mh_eye_uv.MIDDLE + (g[corners % 81] - 4) * 0.011)


class EyeUvTest(unittest.TestCase):
    def test_a_turned_face_is_put_right(self):
        points, corners, good = eyes()
        bad = good.copy()
        at = 64 * 4 + 27 * 4
        bad[at:at + 4] = np.roll(good[at:at + 4], 2, axis=0)
        new, wrong = mh_eye_uv.mended(points, corners, bad)
        self.assertEqual(wrong, 4)
        self.assertLess(np.abs(new - good).max(), 1e-6)

    def test_good_eyes_and_other_meshes_stay(self):
        points, corners, good = eyes()
        self.assertEqual(mh_eye_uv.mended(points, corners, good)[1], 0)
        self.assertEqual(mh_eye_uv.mended(points, corners, good * 0.3)[1], 0)


if __name__ == "__main__":
    unittest.main()
