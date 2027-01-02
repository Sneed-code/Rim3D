"""Every piece of the city must say how it breaks (docs/design/city-breaking.md)."""
import pathlib
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]


class CityBreaking(unittest.TestCase):
    def test_every_piece_has_a_kind(self):
        done = subprocess.run([sys.executable, str(ROOT / "tools/citygen/district/breaking_check.py")],
                              capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(done.returncode, 0, done.stdout[-2000:] + done.stderr[-2000:])


if __name__ == "__main__":
    unittest.main()
