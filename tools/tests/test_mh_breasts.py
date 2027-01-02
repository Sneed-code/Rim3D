"""The largest breasts (tools/makehuman/mh_breasts.py, docs/design/body-builds.md "Breasts"): python tools/tests/test_mh_breasts.py
With MH_DATA=<MakeHuman data folder> the shape is worked out again and judged too (a quarter of a minute)."""
import gzip
import json
import os
import re
import sys
import unittest

import numpy as np

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tools", "makehuman"))
import mh_breasts  # noqa: E402
import mh_build_keys  # noqa: E402


def read(*path):
    with open(os.path.join(ROOT, *path), encoding="utf-8") as f:
        return f.read()


class Breasts(unittest.TestCase):
    def test_it_is_the_last_shape_and_only_the_womens(self):
        woman, man = (next(b["morphs"] for b in json.loads(read("tools", "makehuman", "creator.json"))["bases"] if b["name"] == n)
                      for n in ("CreatorFemale", "CreatorMale"))
        self.assertEqual(list(woman)[-1], "BreastsFull")     # older shapes keep their places
        self.assertEqual(woman["BreastsFull"]["targets"], {"{builds}/f_breasts_full": 1.0})
        self.assertNotIn("macro", woman["BreastsFull"])      # it goes on top of BreastsLarge, so it is the rest of the way only
        self.assertNotIn("BreastsFull", man)

    def test_the_game_turns_the_slider_into_both_shapes(self):
        code = read("game", "Source", "Rim3D", "SmokeTestCreator.cpp")
        self.assertIn('Set(TEXT("BreastsFull"), P.bFemale ? P.Breasts - 1.0f : 0.0f);', code)
        self.assertTrue(re.search(r'P\.Breasts = P\.bFemale \? FMath::Clamp\(0\.4f \* Gauss\(\), -0\.9f, 0\.9f\)', code))   # random people: as before

    def test_the_file_moves_both_sides_alike_and_nothing_far(self):
        with gzip.open(mh_breasts.OUT, "rt") as f:
            rows = np.array([[float(x) for x in line.split()] for line in f if line[:1].isdigit()])
        move = rows[:, 1:] / 10       # metres
        far = np.linalg.norm(move, axis=1)
        self.assertTrue(0.06 < far.max() < 0.09, far.max())
        self.assertLess(abs(move[:, 0].sum()), 0.002 * len(move))
        self.assertEqual(len(np.unique(rows[:, 0])), len(rows))

    def test_only_clothes_over_the_chest_get_the_extra_pass(self):
        still, moved = np.zeros((5, 3)), np.zeros((5, 3))
        moved[2, 1] = -0.03
        self.assertFalse(mh_build_keys.over_chest(still + 0.002))
        self.assertTrue(mh_build_keys.over_chest(moved))
        self.assertFalse(set(mh_build_keys.CHEST_LIFTS) & set(mh_build_keys.BUILD_KEYS))     # no suit of armour bends by them

    @unittest.skipUnless(os.environ.get("MH_DATA"), "no MakeHuman data here")
    def test_the_shape_is_round_even_and_hangs(self):
        n = mh_breasts.numbers(*mh_breasts.make(mh_breasts.builds.Human(os.environ["MH_DATA"])))
        low, _, high = n["spread"]
        self.assertLess(high / low, 1.6)             # the skin is spread evenly: no cone, no ring of stretched faces
        wide, deep, tall = n["wide_deep_high_cm"]
        self.assertLess(max(wide, deep, tall) / min(wide, deep, tall), 1.35)     # round
        self.assertGreater(n["lowest_cm"], 3)        # hangs


if __name__ == "__main__":
    unittest.main()
