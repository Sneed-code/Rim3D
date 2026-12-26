"""The game's own tone curves (tools/look, data/looks/*.cube, look.json "toneCurves")."""
import json
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "look"))
import make_curves as mc  # noqa: E402
import ue_film as ue  # noqa: E402


class ToneCurves(unittest.TestCase):
    def test_tables_are_the_ones_the_tool_makes(self):
        for look in mc.LOOKS:
            rows = [r for r in (mc.OUT / f"{look}.cube").read_text().splitlines() if r[:1].isdigit()]
            self.assertTrue(np.allclose(np.array([r.split() for r in rows], float), mc.table(look), atol=2e-4), look)

    def test_look_json_has_the_shaper_the_tables_are_made_for(self):
        s = json.loads((ROOT / "data/look.json").read_text(encoding="utf-8"))["toneCurves"]["shaper"]
        want = {"slope": "slope", "toe": "toe", "shoulder": "shoulder", "blackClip": "black", "whiteClip": "white"}
        self.assertEqual(s, {k: mc.SHAPER[v] for k, v in want.items()})

    def test_greys_stay_grey_rise_and_keep_mid_grey(self):
        g = np.repeat((0.18 * 2.0 ** np.arange(-8, 6.01, 0.25))[:, None], 3, 1)
        for look in mc.LOOKS:
            out = mc.through_game(mc.table(look), g)
            self.assertTrue((np.diff(out[:, 1]) >= -1e-4).all(), look)
            self.assertLess(np.ptp(out, axis=1).max(), {"natural": 0.02, "film": 0.09}[look], look)  # film is warm on purpose
            mid = mc.through_game(mc.table(look), np.full((1, 3), 0.18))[0, 1]
            self.assertAlmostEqual(mid, 0.461, delta=0.015, msg=look)

    def test_shade_is_more_open_than_unreals(self):
        shade = np.full((1, 3), 0.18 / 8)
        for look in mc.LOOKS:
            self.assertGreater(mc.through_game(mc.table(look), shade)[0, 1], 1.3 * ue.to_srgb(ue.film(shade))[0, 1], look)

    def test_the_game_gets_the_curve_that_was_drawn(self):
        for look in mc.LOOKS:
            mean, most, _ = mc.errors(look)
            self.assertLess(mean, 3, look)
            self.assertLess(most, 10, look)


if __name__ == "__main__":
    unittest.main()
