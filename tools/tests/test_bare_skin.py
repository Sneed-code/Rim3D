"""The groin of the furred kin's women is bare by the men's rule (tools/kin/bare_skin.py): python tools/tests/test_bare_skin.py"""
import json
import os
import sys
import unittest

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools", "kin"))
import bare_skin  # noqa: E402


def skin(far=0.0):
    """A flat piece of skin 40 cm wide, a point every 5 mm; the sliders move a patch in its middle but for a fold down the centre."""
    n = 81
    x, z = np.meshgrid(np.linspace(-0.2, 0.2, n), np.linspace(0.6, 1.0, n), indexing="ij")
    points = np.stack([x, np.zeros_like(x), z], -1).reshape(-1, 3)
    r = np.hypot(points[:, 0], points[:, 2] - 0.8)
    push = np.clip(1 - r / 0.03, 0, 1) * (np.abs(points[:, 0]) > 0.004)
    if far:
        push[np.argmin(points[:, 0])] = far
    return points, r, {k: np.c_[np.zeros(len(r)), -push * 0.008, np.zeros(len(r))] for k in bare_skin.SLIDERS}


class BareSkin(unittest.TestCase):
    def test_bare_where_the_sliders_move_and_in_the_folds(self):
        points, r, moves = skin()
        bare = bare_skin.bare(points, moves)
        self.assertTrue((bare[r < 0.018] > 0.95).all())
        self.assertTrue((bare[r > 0.031] == 0).all())       # no wider than what the sliders move

    def test_stops_on_a_wrong_place_or_a_missing_slider(self):
        points, _, moves = skin(far=1.0)
        with self.assertRaises(SystemExit):
            bare_skin.bare(points, moves)
        points, _, moves = skin()
        del moves["GenitalInnie"]
        with self.assertRaises(SystemExit):
            bare_skin.bare(points, moves)

    def test_sheet_and_colour(self):
        two = np.array([[[0.1, 0.9], [0.18, 0.9], [0.1, 0.82]], [[0.1, 0.5], [0.9, 0.5], [0.1, 0.1]]])      # the second is stretched across the sheet
        mask, on = bare_skin.sheet(200, two, np.ones((2, 3)))
        self.assertEqual(mask[23, 23], 1)       # first row on top
        self.assertEqual(mask[100:].max(), 0)
        self.assertFalse(on[100:].any())
        fur = np.full((200, 200, 4), 100, dtype=np.uint8)
        out = bare_skin.bared(fur, mask)
        self.assertEqual(out[23, 23].tolist(), [100, 100, 255, 255])        # bare, in the kin's own colour; the hairs' direction as it was
        self.assertTrue((out[100:] == fur[100:]).all())

    def test_the_game_gets_the_bared_sheets(self):
        with open(os.path.join(ROOT, "tools", "art_steps.json"), encoding="utf-8") as f:
            steps = {s["name"]: s for s in json.load(f)["steps"]}
        self.assertIn("kin-bare", steps["kin-art"]["after"])
        self.assertEqual({os.path.basename(p) for p in steps["kin-bare"]["makes"]}, {"T_Kin%sFur_CreatorFemale.png" % k.capitalize() for k in bare_skin.KINS})


if __name__ == "__main__":
    unittest.main()
