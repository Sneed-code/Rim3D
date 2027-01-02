"""No race's head step moves the body (tools/makehuman/head_only.py): python tools/tests/test_head_only.py"""
import glob
import gzip
import os
import sys
import unittest
from unittest import mock

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools", "makehuman"))
import head_only  # noqa: E402
import mh_kin  # noqa: E402


def figure():
    """Points all over a standing body, metres, eyes at 1.45."""
    g = np.stack(np.meshgrid(np.linspace(-0.4, 0.4, 17), [-0.05, 0.05], np.linspace(0.0, 1.55, 63), indexing="ij"), -1)
    return g.reshape(-1, 3).astype(np.float32)


def kin_of(body, move=0.002):
    """A kin's file whose head step (and one face unit) wrongly moves every point."""
    every = np.arange(len(body))
    d = np.full(body.shape, move, dtype=np.float32)
    return {"body": body, "c": np.array([0.0, -0.05, 1.45]), "KinHead_i": every, "KinHead_d": d, "KinHands_i": every[:0], "KinHands_d": d[:0],
            "KinFeet_i": every[:0], "KinFeet_d": d[:0], "faces": np.array(["jawOpen"]), "Face_jawOpen_i": every, "Face_jawOpen_d": d}


class NoFace:
    """Stands in for mh_kin_faces.Face: its sliders move everything they are asked about."""
    def __init__(self, *_):
        pass

    def move(self, _slider, points):
        return np.full(points.shape, 0.002)


class HeadOnly(unittest.TestCase):
    def test_shape_files(self):
        body = set(head_only.body_numbers().tolist())
        self.assertEqual(len(body), 8688)
        files = [f for f in glob.glob(os.path.join(ROOT, "assets", "*", "*.target.gz")) if head_only.HEAD_FILE.search(f.replace(os.sep, "/"))]
        self.assertGreater(len(files), 70)
        for path in files:
            with gzip.open(path, "rt") as f:
                moved = {int(line.split()[0]) for line in f if line.strip() and line[0] != "#"}
            self.assertFalse(moved & body, "%s moves %d points of the body" % (os.path.basename(path), len(moved & body)))

    def test_every_head_of_the_creator_is_looked_at(self):
        """A race's head shape under a name the check doesn't know would go past it."""
        for path in glob.glob(os.path.join(ROOT, "assets", "mh_races", "*.target.gz")):
            part = os.path.basename(path).split(".")[0].split("_", 2)[2]
            self.assertTrue(part in ("body", "hands", "feet") or head_only.HEAD_FILE.search(path.replace(os.sep, "/")), path)

    def kin(self):
        body = figure()
        plain = {"Human.body": (body * 10).ravel()}      # the finished body's own units
        kin = kin_of(body)
        with mock.patch.object(mh_kin.mh_kin_faces, "Face", NoFace):
            return body, plain, kin, mh_kin.shapes(plain, kin, "panther", lambda *_: None)

    def test_kin(self):
        body, plain, kin, made = self.kin()
        self.assertEqual(mh_kin.body_moved(plain, kin, made), {})
        moved = np.abs(made["Head"]["Human.body"] - plain["Human.body"]).reshape(-1, 3).max(1) > 1e-3
        self.assertTrue(moved[body[:, 2] > 1.4].all())      # the head itself keeps its shape
        self.assertFalse(moved[body[:, 2] < 1.18].any())

    def test_the_thicker_neck_stays_as_drawn(self):
        """tools/kin/design.py widens an animal's neck on purpose, out to 16 cm beside the middle and down to its foot: nothing of that is cut."""
        eye = np.array([0.0, -0.05, 1.45])
        neck = np.stack(np.meshgrid(np.linspace(-0.16, 0.16, 33), [0.0], np.linspace(1.194, 1.34, 30), indexing="ij"), -1).reshape(-1, 3)
        self.assertTrue((head_only.held(neck, eye) > 0.999).all())
        self.assertTrue((head_only.held(np.array([[0.181, 0.0, 1.25], [-0.2, 0.0, 1.3], [0.0, 0.0, 1.18]]), eye) == 0).all())

    def test_the_check_sees_a_stray(self):
        _, plain, kin, made = self.kin()
        made["Head"]["Human.body"] = made["Head"]["Human.body"] + np.float32(0.01)
        self.assertIn("Head", mh_kin.body_moved(plain, kin, made))


if __name__ == "__main__":
    unittest.main()
