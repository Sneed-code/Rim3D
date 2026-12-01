"""Tests for tools/makehuman/faceunits.py (ARKit face units for the creator bases) and the creator.json morphs made from them.

Run: python3 -m unittest discover -s tools/tests
"""
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS / "makehuman"))

import faceunits  # noqa: E402


def _touch(path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "wb").close()


class FaceUnitsTests(unittest.TestCase):
    def test_52_unique_units(self):
        self.assertEqual(len(faceunits.UNITS), 52)
        self.assertEqual(len(set(u.lower() for u in faceunits.UNITS)), 52)

    def test_matches_capture_channels(self):
        clips = json.load(open(TOOLS.parent / "assets" / "face_mocap" / "clips.json", encoding="utf-8"))
        self.assertEqual(sorted(clips["channels"]), sorted(faceunits.UNITS))

    def test_finds_any_layout(self):
        with tempfile.TemporaryDirectory() as d:
            _touch(os.path.join(d, "faceunits01", "targets", "jawOpen.target.gz"))
            _touch(os.path.join(d, "faceunits01", "mouthLeft.target"))
            _touch(os.path.join(d, "x", "faceunits01-cheekPuff.target"))
            _touch(os.path.join(d, "x", "readme.txt"))
            self.assertTrue(faceunits.find(d, "jawOpen").endswith("jawOpen.target.gz"))
            self.assertTrue(faceunits.find(d, "MOUTHLEFT").endswith("mouthLeft.target"))
            self.assertTrue(faceunits.find(d, "cheekPuff").endswith("faceunits01-cheekPuff.target"))
            self.assertIsNone(faceunits.find(d, "tongueOut"))
            # "mouthLeft" is not filed under "Left"-ending units by mistake, nor "eyeBlinkLeft" under "Left".
            self.assertIsNone(faceunits.find(d, "eyeBlinkLeft"))
            self.assertEqual(len(faceunits.missing(d)), 49)

    def test_creator_bases_have_every_unit(self):
        spec = json.load(open(TOOLS / "makehuman" / "creator.json", encoding="utf-8"))
        for base in spec["bases"]:
            for unit in faceunits.UNITS:
                morph = base["morphs"].get(faceunits.PREFIX + unit)
                self.assertEqual(morph, {"targets": {"{faceunits}/" + unit: 1.0}}, base["name"] + " " + unit)
            # No two morph names that Unreal (case-blind names) would take for one.
            names = [n.lower() for n in base["morphs"]]
            self.assertEqual(len(names), len(set(names)), base["name"])


if __name__ == "__main__":
    unittest.main()
