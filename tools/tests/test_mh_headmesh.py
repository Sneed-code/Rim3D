"""Tests for the MetaHuman head on our MakeHuman head (tools/makehuman/mh_headmesh.py, assets/mh_headmesh) and the
creator morph made from it. The wrap needs a MetaHuman DNA file (not in Git), so these check its output and how a build
lines it up.

Run: python3 -m unittest discover -s tools/tests
"""
import json
import sys
import unittest
from pathlib import Path

try:
    import numpy as np
except ImportError:  # the CI data job has plain Python
    np = None

TOOLS = Path(__file__).resolve().parent.parent
REPO = TOOLS.parent
sys.path.insert(0, str(TOOLS / "makehuman"))
sys.path.insert(0, str(TOOLS))

HEADS = REPO / "assets" / "mh_headmesh"
BASE_VERTS = 19158  # MakeHuman's base mesh (hm08)


class MhHeadMeshFilesTests(unittest.TestCase):
    def test_creator_morphs(self):
        spec = json.load(open(TOOLS / "makehuman" / "creator.json", encoding="utf-8"))
        want = {"CreatorFemale": "ada", "CreatorMale": "taro"}
        for base in spec["bases"]:
            self.assertEqual(base["morphs"].get("MetaHumanHead"), {"targets": {"{mhmesh}/" + want[base["name"]]: 1.0}})
            self.assertTrue((HEADS / (want[base["name"]] + ".place")).exists())


@unittest.skipIf(np is None, "needs numpy")
class MhHeadMeshTests(unittest.TestCase):
    def setUp(self):
        import mh_headmesh
        self.hm = mh_headmesh

    def test_place_files_are_sane(self):
        for path in HEADS.glob("*.place"):
            landmarks, ids, places, weights = self.hm.read_place(path)
            self.assertEqual(sorted(landmarks), sorted(self.hm.LANDMARK_GROUPS), path.name)
            self.assertTrue((ids >= 0).all() and (ids < BASE_VERTS).all(), path.name)
            self.assertEqual(len(set(ids.tolist())), len(ids), path.name)
            self.assertGreater(len(ids), 4000, path.name)  # the whole head and neck
            self.assertTrue(((weights > 0) & (weights <= 1)).all(), path.name)
            # Decimetres: the head, above the bottom of the neck, inside a person's head width.
            self.assertGreater(places[:, 1].min(), self.hm.NECK_NONE - 0.3, path.name)
            self.assertLess(np.abs(places[:, 0]).max(), 1.2, path.name)

    def test_place_on_follows_the_body(self):
        # A build in another frame (Blender's Z up, metres) and 4% bigger: the head lands the same, turned and scaled.
        path = next(HEADS.glob("*.place"))
        landmarks, ids, places, weights = self.hm.read_place(path)
        rng = np.random.default_rng(3)
        V = rng.normal(scale=0.3, size=(BASE_VERTS, 3)) + np.array([0, 6.5, 0.8])
        for _g, (mean, gids) in landmarks.items():
            V[gids] = mean + rng.normal(scale=0.01, size=(len(gids), 3))
            V[gids] += mean - V[gids].mean(0)
        R = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], float)
        current = (V @ R.T) * 0.104 + np.array([0.0, 0.0, 0.1])
        move, s, R2 = self.hm.place_on(current, path)
        self.assertAlmostEqual(s, 0.104, places=4)
        self.assertTrue(np.allclose(np.round(R2), R))
        full = weights > 0.999
        there = (current + move)[ids[full]]
        expected = (places[full] @ R.T) * 0.104 + np.array([0.0, 0.0, 0.1])
        self.assertLess(np.abs(there - expected).max(), 1e-3)

    def test_smoothstep(self):
        self.assertEqual(self.hm.smoothstep(np.array([-1.0, 0.0, 0.5, 1.0, 2.0])).tolist(), [0.0, 0.0, 0.5, 1.0, 1.0])


if __name__ == "__main__":
    unittest.main()
