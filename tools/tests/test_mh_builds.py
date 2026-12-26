"""The body builds' data agree with each other (docs/design/body-builds.md): python tools/tests/test_mh_builds.py"""
import gzip
import json
import os
import re
import sys
import unittest

import numpy as np

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tools", "makehuman"))
import mh_build_keys  # noqa: E402
import mh_muscle_map  # noqa: E402
import mh_muscles  # noqa: E402
import mh_smooth  # noqa: E402
import suit_builds  # noqa: E402

BUILDS = ["Obese", "FatBelly", "FatHips", "FatUpper", "Massive", "MuscleTorso", "MuscleArms", "MuscleLegs", "Petite", "BigBoned"]


def read(*path):
    with open(os.path.join(ROOT, *path), encoding="utf-8") as f:
        return f.read()


class Builds(unittest.TestCase):
    def setUp(self):
        self.bases = {b["name"]: b for b in json.loads(read("tools", "makehuman", "creator.json"))["bases"]}
        self.header = read("game", "Plugins", "ColonySim", "Source", "ColonySim", "Public", "ColonySim", "BodyBuild.h")

    def test_the_game_moves_the_joints_as_far_as_the_shapes_say(self):
        for sex, name in (("Male", "CreatorMale"), ("Female", "CreatorFemale")):
            block = re.search(r"kApart%s\{\{(.*?)\}\};" % sex, self.header, re.S).group(1)
            game = {m: [float(a), float(b)] for m, a, b in re.findall(r'\{"(\w+)", (-?[\d.]+)f, (-?[\d.]+)f\}', block)}
            self.assertEqual(game, self.bases[name]["config"]["builds"])

    def test_every_build_has_its_shape_and_the_game_knows_it(self):
        known = set(re.findall(r'\{"(\w+)", ', self.header))
        for base in self.bases.values():
            mine = [m for m in base["morphs"] if not re.match(r"Race|Real\d", m)]    # the races and the real faces came after
            self.assertEqual(mine[-len(BUILDS):], BUILDS)    # last: the older morphs keep their places
            for m in BUILDS:
                self.assertIn(m, known)
                files = [t for t in json.dumps(base["morphs"][m]).split('"') if t.startswith("{builds}")]
                self.assertTrue(files, m)
                for t in files:
                    path = os.path.join(ROOT, "assets", "mh_builds", t.replace("{builds}/", "") + ".target.gz")
                    with gzip.open(path, "rt") as f:
                        row = f.readline().split()
                    self.assertEqual(len(row), 4)

    def test_cloth_is_lifted_for_builds_the_bodies_have(self):
        for m in mh_build_keys.NEW + tuple(mh_build_keys.BUILD_KEYS):
            self.assertIn(m, self.bases["CreatorMale"]["morphs"])

    def test_a_fitting_keeps_its_shape(self):
        rng = np.random.default_rng(1)
        p = rng.random((40, 3)) * 0.1
        d = suit_builds.one_move(p, rng.random((40, 3)) * 0.02 + p * 0.1, np.ones(40))
        q = p + d
        a = np.linalg.norm(p[:, None] - p[None], axis=2)
        b = np.linalg.norm(q[:, None] - q[None], axis=2)
        ratio = (b[a > 0] / a[a > 0])
        self.assertLess(np.ptp(ratio), 1e-6)
        self.assertTrue(suit_builds.STRETCH[0] <= ratio.mean() <= suit_builds.STRETCH[1])

    def test_an_arm_is_told_from_the_trunk(self):
        self.assertEqual(suit_builds.part_of("lowerarm_twist_01_l"), (0, False))
        self.assertEqual(suit_builds.part_of("index_02_r"), (1, True))
        self.assertEqual(suit_builds.part_of("thigh_r")[0], 3)
        self.assertEqual(suit_builds.part_of("spine_03"), (4, False))

    def test_the_laid_out_muscles_are_the_list(self):
        figure = mh_muscles.Figure.load(mh_muscle_map.MUSCLES)
        self.assertEqual(set(figure.patches), set(mh_muscles.MUSCLES))
        for name in ("Biceps", "PecLower", "Lat", "CalfInner"):
            grid = figure.patches[name]
            middle = grid[mh_muscles.ALONG // 2, mh_muscles.ACROSS // 2][None]
            edge = grid[mh_muscles.ALONG // 2, 0][None]
            self.assertGreater(figure.one(name, middle)[0][0], 0.6, name)      # thick in the middle ...
            self.assertLess(figure.one(name, edge)[0][0], 0.2, name)           # ... and gone at its border

    def test_no_muscle_is_a_flat_map(self):
        n = 5
        g = np.stack(np.meshgrid(np.arange(n), np.arange(n), indexing="ij"), -1).reshape(-1, 2) / (n - 1)
        quads = [(i * n + j, i * n + n + j, i * n + j + 1) for i in range(n - 1) for j in range(n - 1)]
        quads += [(i * n + n + j, i * n + n + j + 1, i * n + j + 1) for i in range(n - 1) for j in range(n - 1)]
        t = np.array(quads)
        p = np.c_[g[:, 0], np.zeros(len(g)), g[:, 1]]
        out, mask, _ = mh_muscle_map.make_map(g[t], p[t], p[t], np.zeros(t.shape), None, 64)
        self.assertTrue(mask.mean() > 0.95)
        self.assertTrue(np.allclose(out, [0.5, 0.5, 1.0]))

    def test_a_rounder_edge_lies_on_the_curve(self):
        a = np.radians(30)
        p = np.array([[1.0, 0, 0], [np.cos(a), np.sin(a), 0]])
        mid = mh_smooth.curved_middles(p, p.copy(), np.array([[0, 1]]))[0]
        self.assertAlmostEqual(float(np.linalg.norm(mid)), 1.0, delta=0.002)     # on the circle, not on the chord
        flat = mh_smooth.curved_middles(p, np.tile([0.0, 0, 1], (2, 1)), np.array([[0, 1]]))[0]
        self.assertTrue(np.allclose(flat, p.mean(0)))


if __name__ == "__main__":
    unittest.main()
