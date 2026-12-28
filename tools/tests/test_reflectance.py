"""Tests for tools/reflectance.py and the shade and texture numbers of data/look.json (docs/design/clean-shade.md)."""
import json
import math
import re
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

TOOLS = Path(__file__).resolve().parent.parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))
import reflectance  # noqa: E402

try:
    from PIL import Image
except ImportError:
    Image = None


class Rule(unittest.TestCase):
    def test_lists_hold(self):
        self.assertEqual(reflectance.check(), [])

    def test_gain(self):
        self.assertEqual(reflectance.gain_for([0.1, 0.1, 0.1]), 1.0)
        self.assertAlmostEqual(reflectance.gain_for([0.01, 0.01, 0.01]), 3.0, places=3)

    @unittest.skipUnless(Image, "needs Pillow")
    def test_a_dark_photo_is_brightened_once_and_keeps_its_contrast(self):
        with tempfile.TemporaryDirectory() as folder:
            means, photo = Path(folder) / "means.json", Path(folder) / "basalt_color.jpg"
            image = Image.new("RGB", (64, 64), (20, 20, 20))
            image.paste((40, 40, 40), (0, 0, 32, 64))
            image.save(photo, quality=95)
            light = lambda v: reflectance.linear(v / 255)
            mean = (light(20) + light(40)) / 2
            means.write_text(json.dumps({"polyhaven:basalt": [mean] * 3}))
            with mock.patch.object(reflectance, "MEANS", means):
                self.assertTrue(reflectance.lift(photo, {"source": "polyhaven", "id": "basalt"}))
                self.assertFalse(reflectance.lift(photo, {"source": "polyhaven", "id": "basalt"}))
            with Image.open(photo) as new:
                bright, dark = light(new.getpixel((8, 32))[0]), light(new.getpixel((56, 32))[0])
            self.assertAlmostEqual((bright + dark) / 2, reflectance.DARKEST, delta=0.002)
            self.assertAlmostEqual(bright / dark, light(40) / light(20), delta=0.3)


class Look(unittest.TestCase):
    levels = {q["name"]: q for q in json.loads((ROOT / "data" / "look.json").read_text(encoding="utf-8"))["quality"]["levels"]}

    def test_every_step_gives_textures_room(self):
        pools = [q["settings"]["r.Streaming.PoolSize"] for q in self.levels.values()]
        self.assertEqual(pools, sorted(pools))
        self.assertGreaterEqual(self.levels["High"]["settings"]["r.Streaming.PoolSize"], 2000)

    def test_high_and_epic_set_the_same_things(self):
        # What one step sets by hand stays set: the other must say its own number.
        self.assertEqual(set(self.levels["High"]["settings"]), set(self.levels["Epic"]["settings"]))

    def test_switching_back_puts_every_setting_back(self):
        for name, q in self.levels.items():
            self.assertEqual(set(q["settings"]), set(q["unreal"]), name)

    def test_the_grain_shader_lifts_only_black(self):
        text = (ROOT / "game" / "Source" / "Rim3DEditor" / "MicroSurfaceShader.hlsl").read_text(encoding="utf-8")
        toe = float(re.search(r"microDark \* microDark \+ ([\d.]+) \* \1", text).group(1))
        lift = lambda d: math.sqrt(d * d + toe * toe)
        self.assertLess(abs(lift(0.1) / 0.1 - 1), 0.02)
        self.assertGreater(lift(0.0), 0.01)
        self.assertEqual(text.count("return Base;"), 0)


if __name__ == "__main__":
    unittest.main()
