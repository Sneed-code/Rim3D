"""The skin layers every humanoid race can use (tools/makehuman/skin_layers.py, assets/skin_layers): python tools/tests/test_skin_layers.py"""
import json
import os
import sys
import unittest

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
sys.path[:0] = [os.path.join(ROOT, "tools", "makehuman"), os.path.join(ROOT, "tools", "races", "folk")]
import people  # noqa: E402
import skin_layers as layers  # noqa: E402

AREA, H, W = (.70, .2566, .30, .52), 1280, 738        # the skin sheet, a quarter of its size


def base():
    n = np.zeros((H, W, 3), "f4")
    n[..., 0] = 1
    return np.full((H, W, 3), .5, "f4"), n, np.full((H, W), .5, "f4")


class SkinLayers(unittest.TestCase):
    def change(self, **sliders):
        b = base()
        kept = [a.copy() for a in b]
        out = layers.apply(*b, AREA, sliders)
        for a, k in zip(b, kept):
            self.assertTrue(np.array_equal(a, k), "the base skin was written to")
        return [o - a for o, a in zip(out, b)]

    def test_nothing_set_changes_nothing(self):
        for d in self.change(age=0, weathered=0, freckles=0, ruddy=0, scars={"brow_l": 0}):
            self.assertFalse(d.any())

    def test_every_slider_works_and_grows(self):
        one = [{k: 1} for k in layers.SLIDERS] + [{"scars": {s: 1}} for s in layers.SCAR_NAMES]
        for full in one:
            half = {k: {n: .5 for n in v} if k == "scars" else .5 for k, v in full.items()}
            a, b = (sum(float(np.abs(d).sum()) for d in self.change(**x)) for x in (half, full))
            self.assertGreater(a, 0, full)
            self.assertGreater(b, a * 1.1, full)

    def test_sides_and_edges(self):
        v = AREA[1] + (np.arange(H) + .5) / H * AREA[3]
        right, left = (np.abs(self.change(scars={f"cheek_{s}": 1})[0]).sum((1, 2)) for s in "rl")
        self.assertGreater(right[v > layers.MID].sum(), 0)
        self.assertEqual(right[v < layers.MID - .002].sum(), 0)
        self.assertEqual(left[v > layers.MID + .002].sum(), 0)
        c = np.abs(self.change(age=1, weathered=1, freckles=1, ruddy=1)[0])
        self.assertEqual(c[np.abs(v - layers.MID) > .101].sum(), 0, "the layers stop at the face")

    def test_unknown_names_stop(self):
        for bad in ({"wrinkles": 1}, {"scars": {"ear_l": 1}}):
            with self.assertRaises(ValueError):
                layers.checked(bad)

    def test_files_match_the_rules_and_the_people(self):
        with open(os.path.join(layers.OUT, "layers.json"), encoding="utf-8") as f:
            stored = json.load(f)
        self.assertEqual(stored["numbers"], json.loads(json.dumps(layers.NUM)), "skin_layers.py build was not run again")
        with open(os.path.join(ROOT, "assets", "folk", "people.json"), encoding="utf-8") as f:
            folk = json.load(f)
        for race in people.RACES:
            for p in folk[race]["people"]:
                self.assertEqual(p["layers"], layers.checked(people.LOOKS[p["name"]].get("layers", {})), "export.py was not run again")


if __name__ == "__main__":
    unittest.main()
