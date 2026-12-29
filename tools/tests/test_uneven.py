"""The two sides of a face differ by the same rule in the tools and in the game: python tools/tests/test_uneven.py"""
import gzip
import json
import os
import re
import sys
import unittest

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tools", "makehuman"))
import mh_uneven  # noqa: E402

SIM = os.path.join(ROOT, "game", "Plugins", "ColonySim", "Source", "ColonySim")


def read(*path):
    with open(os.path.join(*path), encoding="utf-8") as f:
        return f.read()


class Uneven(unittest.TestCase):
    def test_same_ways_and_numbers_as_the_game(self):
        names = re.search(r"kUnevenNames\[kUnevenWays\] = \{([^}]*)\}", read(SIM, "Public", "ColonySim", "RaceFaces.h")).group(1)
        self.assertEqual(re.findall(r'"(\w+)"', names), list(mh_uneven.WAYS))
        code = read(SIM, "Private", "RaceFaces.cpp")
        self.assertEqual(float(re.search(r"kUnevenSpread = ([\d.]+)f", code).group(1)), mh_uneven.SPREAD)
        self.assertEqual(float(re.search(r"kUnevenMost = ([\d.]+)f", code).group(1)), mh_uneven.MOST)

    def test_every_way_has_its_file_and_its_shape(self):
        for base in json.loads(read(ROOT, "tools", "makehuman", "creator.json"))["bases"]:
            if any(m.startswith("Real") for m in base["morphs"]):
                self.assertEqual([m for m in base["morphs"] if m.startswith("Uneven")], ["Uneven" + w for w in mh_uneven.WAYS])
        for way in mh_uneven.WAYS:
            with gzip.open(os.path.join(ROOT, "assets", "mh_uneven", way.lower() + ".target.gz"), "rt") as f:
                rows = [r.split() for r in f if not r.startswith("#")]
            self.assertGreater(len(rows), 50)
            most = max(sum(float(x) ** 2 for x in r[1:]) ** 0.5 for r in rows) * 100      # decimetres to millimetres
            self.assertLessEqual(most, mh_uneven.WAYS[way][2] * 1.05)

    def test_the_rolls_the_games_own_test_expects(self):
        """LivingFaceTests.cpp "the two sides of a face" holds the same two people."""
        code = read(ROOT, "game", "Plugins", "ColonySim", "Tests", "LivingFaceTests.cpp")
        for seed in (7, 1234):
            want = [float(x) for x in re.search(r"uneven%d\[\] = \{([^}]*)\}" % seed, code).group(1).replace("f", "").split(",")]
            for a, b in zip(want, mh_uneven.roll(seed).values()):
                self.assertAlmostEqual(a, b, 3)


if __name__ == "__main__":
    unittest.main()
