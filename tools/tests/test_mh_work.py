"""tools/makehuman/mh_work.py: a slow sum is taken again only for exactly the same numbers and code."""
import os
import sys
import tempfile
import unittest

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "makehuman"))
import mh_work as W  # noqa: E402

FILES = ("mh_work.py",)


class Sums(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        os.environ["RIM3D_SHAPES"] = self.dir.name
        W.begin("Woman_garments")
        self.addCleanup(self.dir.cleanup)
        self.addCleanup(os.environ.pop, "RIM3D_SHAPES", None)
        self.addCleanup(lambda: W._on.update(folder=None))

    def one(self, k, answer, label="Coat"):
        ran = []
        with W.Box("lifts", label) as box:
            got = box.get(k, lambda: ran.append(1) or answer)
        return got, bool(ran)

    def test_the_same_to_the_last_digit(self):
        a = {"x": np.array([[0.0, 0, 0], [1 / 3, -0.0, 0], [-0.0, 0, 0], [0, 0, 1e-300]]), "n": np.arange(5), "e": np.zeros((0, 3)),
             "f": np.array([0.1, 0.0], np.float32)}
        self.assertEqual(self.one("k", a)[1], True)
        got, ran = self.one("k", a)
        self.assertFalse(ran)
        for n in a:
            self.assertEqual((got[n].dtype, got[n].shape, got[n].tobytes()), (a[n].dtype, a[n].shape, a[n].tobytes()))

    def test_one_digit_or_another_kind_is_another_sum(self):
        x = np.arange(6.0)
        y = x.copy()
        y[3] = np.nextafter(y[3], 9)
        keys = {W.key(FILES, *p) for p in ((x,), (y,), (x.reshape(2, 3),), (x.astype(np.float32),), (x, x), ([x, x],), ([x], [x]),
                                           (x, {"a": 1}), (x, {"a": 2}), (x, None))}
        self.assertEqual(len(keys), 10)
        self.assertEqual(W.key(FILES, x), W.key(FILES, x.copy()))
        self.assertEqual(W.key(FILES, np.bool_(True), {"a": np.int64(3)}), W.key(FILES, True, {"a": 3}))

    def test_changed_code_is_another_sum(self):
        was = W.key(FILES, 1)
        self.assertNotEqual(was, W.key(("mh_work.py", "mh_smooth.py"), 1))

    def test_damaged_is_worked_out_again(self):
        self.one("k", {"x": np.ones(50)})
        path = os.path.join(self.dir.name, "sums", "Woman_garments", "lifts", "Coat.npz")
        data = bytearray(open(path, "rb").read())
        data[len(data) // 3] ^= 255
        open(path, "wb").write(data)
        got, ran = self.one("k", {"x": np.ones(50)})
        self.assertTrue((got["x"] == 1).all())
        open(path, "wb").write(b"no zip")
        self.assertTrue(self.one("k", {"x": np.ones(50)})[1])
        self.assertFalse(self.one("k", {"x": np.ones(50)})[1])

    def test_old_sums_stay_a_few_runs_then_go(self):
        self.one("first", {"x": np.ones(3)})
        for i in range(W.RUNS_KEPT - 1):
            self.one("n%d" % i, {"x": np.ones(3)})
        self.assertFalse(self.one("first", {})[1])
        for i in range(W.RUNS_KEPT):
            self.one("m%d" % i, {"x": np.ones(3)})
        self.assertTrue(self.one("first", {"x": np.ones(3)})[1])

    def test_off(self):
        os.environ["RIM3D_SHAPES"] = "off"
        W.begin("Woman_garments")
        self.assertTrue(self.one("k", {"x": np.ones(3)})[1])
        self.assertTrue(self.one("k", {"x": np.ones(3)})[1])


if __name__ == "__main__":
    unittest.main()
