import os
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "makehuman"))
import update  # noqa: E402
import mh_creator  # noqa: E402


class Progress(unittest.TestCase):
    def test_build_progress(self):
        self.assertIsNone(update.build_progress("nothing"))
        self.assertEqual(update.build_progress("[1/800] a\n[120/800] b\n"), (120, 800))

    def test_quick_edit_off(self):
        self.assertEqual(update.quick_edit_off(0x01F7), 0x01B7 | 0x80)
        self.assertEqual(update.quick_edit_off(0x0040) & 0x40, 0)
        self.assertTrue(update.quick_edit_off(0) & 0x80)

    def test_line(self):
        self.assertEqual(update.progress_line(2, 12, ["garments-fit", "clips"], 245),
                         "Step 3 of 12 (16%), garments-fit + clips, 4:05")
        self.assertIn("compiling 120/800 (15%)", update.progress_line(0, 1, ["build"], 5, (120, 800)))
        self.assertEqual(update.progress_line(12, 12, [], 61), "Step 12 of 12 (100%), 1:01")


class Workers(unittest.TestCase):
    def setUp(self):
        os.environ.pop("RIM3D_BLENDER_WORKERS", None)

    def test_limits(self):
        w = mh_creator.worker_count
        self.assertEqual(w(50, cores=16, free_gb=64), 4)      # a quarter of the cores
        self.assertEqual(w(50, cores=16, free_gb=10), 2)      # RAM-bound: (10-4)/3
        self.assertEqual(w(50, cores=16, free_gb=5), 1)       # never below one
        self.assertEqual(w(2, cores=64, free_gb=999), 2)      # never more than the jobs

    def test_override(self):
        os.environ["RIM3D_BLENDER_WORKERS"] = "3"
        self.assertEqual(mh_creator.worker_count(10), 3)
        os.environ.pop("RIM3D_BLENDER_WORKERS")


if __name__ == "__main__":
    unittest.main()
