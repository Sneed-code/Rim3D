"""The elves' and dwarves' files (tools/races/folk): python tools/tests/test_folk.py"""
import gzip
import json
import os
import re
import sys
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
sys.path[:0] = [os.path.join(ROOT, "tools", "makehuman"), os.path.join(ROOT, "tools", "races", "folk")]
import head_only  # noqa: E402
import people  # noqa: E402

FOLK = os.path.join(ROOT, "assets", "folk")


class Folk(unittest.TestCase):
    def test_heads_leave_the_body_alone(self):
        body, seen = set(head_only.body_numbers().tolist()), 0
        for name in os.listdir(FOLK):
            if not re.fullmatch(r"[fm]_(elf|dwarf)_(head|ears|face\d)\.target\.gz", name):
                continue
            with gzip.open(os.path.join(FOLK, name), "rt") as f:
                moved = {int(line.split()[0]) for line in f if line.strip() and line[0] != "#"}
            self.assertFalse(moved & body, name)
            seen += 1
        self.assertEqual(seen, 2 * (1 + 1 + 4) + 2 * (1 + 4))

    def test_everybody_is_whole_and_grown(self):
        with open(os.path.join(FOLK, "people.json"), encoding="utf-8") as f:
            stored = json.load(f)
        faces = set()
        for race, numbers in people.RACES.items():
            self.assertEqual(len(stored[race]["people"]), 8)
            for person in stored[race]["people"]:
                look = people.LOOKS[person["name"]]
                self.assertEqual(list(look["skin"]), person["skin"], "export.py was not run again")
                self.assertTrue(look["wear"])
                faces.add(person["name"])
                if race == "dwarf":
                    self.assertGreaterEqual(person["age"], 0.25, person["name"])
                    self.assertEqual(bool(person["beard"]), person["sex"] == "m")
            self.assertEqual(stored[race]["height"], numbers["height"])
        self.assertEqual(len(faces), 16)


if __name__ == "__main__":
    unittest.main()
