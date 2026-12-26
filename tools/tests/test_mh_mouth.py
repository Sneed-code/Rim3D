"""Tests for the mouth of MetaHuman's face shapes on our head (tools/makehuman/mh_mouth.py), on a made-up mouth.

Run: python3 -m unittest discover -s tools/tests
"""
import os
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

try:
    import numpy as np
except ImportError:  # the CI data job has plain Python
    np = None

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS / "makehuman"))


@unittest.skipIf(np is None, "needs numpy")
class MhMouthTests(unittest.TestCase):
    def setUp(self):
        import mh_mouth as M
        self.M = M
        rng = np.random.default_rng(5)
        row = lambda y: np.column_stack([rng.uniform(-.3, .3, 20), y + rng.uniform(-.05, .05, 20), rng.uniform(.8, 1.2, 20)])  # noqa: E731
        lip = np.column_stack([np.linspace(-.3, .3, 20), np.full(20, 6.4), np.full(20, 1.4)])
        # upper teeth, lower teeth, tongue, the lower lip's skin and the lining just behind it
        self.V = np.concatenate([row(6.7), row(6.5), row(6.45), lip, lip - [0, 0, .05]])
        self.part = [np.arange(20 * i, 20 * i + 20) for i in range(5)]
        up, low, tongue, skin, lining = self.part
        turn = 0.3
        R = np.array([[1, 0, 0], [0, np.cos(turn), -np.sin(turn)], [0, np.sin(turn), np.cos(turn)]])
        hinge = np.array([0, 7.0, 0.0])
        self.jaw = np.zeros_like(self.V)
        self.opened = (self.V - hinge) @ R.T + hinge - self.V
        for ids in (low, tongue, skin, lining):
            self.jaw[ids] = self.opened[ids]
        self.wrong = np.concatenate([low[:4], tongue[:4]])
        self.jaw[self.wrong] = 0.0            # took the upper jaw's place
        much = np.zeros(len(self.V))
        much[lining] = 1.0
        self.mouth = M.Mouth(self.V, up, low, tongue, skin, much, self.jaw)

    def test_jaw(self):
        up, low, tongue, _skin, _lining = self.part
        self.assertEqual(set(low) - set(self.mouth.lower_good), set(low[:4]))
        d = self.mouth.fix(self.jaw)
        self.assertTrue(np.allclose(d[up], 0.0))
        self.assertTrue(np.allclose(d[low], self.opened[low], atol=1e-9))
        self.assertGreater(np.linalg.norm(d[tongue], axis=1).min(), 0.05)

    def test_lining_follows_the_skin(self):
        _up, _low, _tongue, skin, lining = self.part
        d = np.zeros_like(self.V)
        d[skin] = [0.0, 0.0, -0.1]            # the lip pressed in, its lining left behind: it would come out through it
        out = self.mouth.fix(d)
        self.assertLess(np.abs(out[lining] - d[skin]).max(), 1e-6)
        self.assertTrue(np.allclose(out[skin], d[skin]))

    def test_teeth_are_not_stretched(self):
        """An upper tooth stays, a lower one goes down with its row, whatever the distance between the rows."""
        M = self.M
        with tempfile.TemporaryDirectory() as folder:
            fit = os.path.join(folder, "teeth.mhclo")
            Path(fit).write_text("y_scale 2 0 0.3\nverts 0\n0 1 0 0.5 0.5 0.0 0 -0.1 0\n2 3 2 0.5 0.5 0.0 0 0.1 0\n\nweights a\n0 1.0\n")
            target = os.path.join(folder, "jaw.target")
            Path(target).write_text("# jaw\n2 0 -0.2 0\n3 0 -0.2 0\n")
            smile = os.path.join(folder, "smile.target")
            Path(smile).write_text("9 0 0.1 0\n")
            rest = np.array([[0, 0, 1.50], [0, 0, 1.45]], np.float32)
            built = {"Teeth": rest + np.array([[0, 0, -.01], [0, 0, -.03]], np.float32), "Body": np.ones((3, 3), np.float32)}
            old = os.path.join(folder, "old.npz")
            np.savez(old, **{k: v.reshape(-1) for k, v in built.items()})
            teeth = SimpleNamespace(name="Teeth", data=SimpleNamespace(vertices=_Points(rest)))
            out = M.carry_teeth(teeth, fit, {"Jaw": old, "Smile": old}, {"Jaw": [target, 1.0], "Smile": [smile, 1.0]}, folder, log=lambda *a: None)
            self.assertEqual(out["Smile"], old)
            data = np.load(out["Jaw"])
            self.assertTrue(np.allclose(data["Teeth"].reshape(-1, 3), [[0, 0, 1.50], [0, 0, 1.43]], atol=1e-6))
            self.assertTrue(np.allclose(data["Body"], 1.0))


class _Points:
    def __init__(self, co):
        self.co = co

    def __len__(self):
        return len(self.co)

    def foreach_get(self, _what, out):
        out[:] = self.co.reshape(-1)


if __name__ == "__main__":
    unittest.main()
