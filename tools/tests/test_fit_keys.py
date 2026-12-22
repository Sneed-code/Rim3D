"""Tests for tools/makehuman/fit_keys.py and its use in mh_garments.py / mh_stumps_fit.py (which creator bases the
garments-fit and stumps-fit art steps fit again), and for fit_trace.py where Blender is installed."""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "makehuman"))
sys.path.insert(0, str(ROOT / "tools"))
import fit_keys  # noqa: E402
import mh_garments  # noqa: E402
import update  # noqa: E402


class Keys(unittest.TestCase):
    def test_closure_follows_imports_inside_functions(self):
        files = fit_keys.closure(["tools/makehuman/mh_export.py"])
        for f in ("tools/makehuman/mh_export.py", "tools/makehuman/mh_common.py", "tools/makehuman/mh_limbs.py"):
            self.assertIn(f, files)
        self.assertNotIn("tools/makehuman/grow_hair.py", files)

    def test_key_follows_settings_and_files(self):
        with tempfile.TemporaryDirectory() as d:
            Path(d, "a.json").write_text("1")
            Path(d, "tools", "makehuman").mkdir(parents=True)
            for f in ("mh_garments.py", "fit_trace.py"):
                Path(d, "tools", "makehuman", f).write_text("x = 1\n")
            k, files = fit_keys.base_key("garments", {"cfg": 1}, ["a.json"], d)
            self.assertIn("a.json", files)
            self.assertIn("tools/makehuman/mh_garments.py", files)  # the step's own script, always
            self.assertEqual(k, fit_keys.base_key("garments", {"cfg": 1}, ["a.json"], d)[0])
            self.assertNotEqual(k, fit_keys.base_key("garments", {"cfg": 2}, ["a.json"], d)[0])
            self.assertNotEqual(k, fit_keys.base_key("stumps", {"cfg": 1}, ["a.json"], d)[0])
            Path(d, "a.json").write_text("2")
            self.assertNotEqual(k, fit_keys.base_key("garments", {"cfg": 1}, ["a.json"], d)[0])
            Path(d, "a.json").unlink()
            self.assertNotEqual(k, fit_keys.base_key("garments", {"cfg": 1}, ["a.json"], d)[0])

    def test_no_record_keys_on_more(self):
        _, files = fit_keys.base_key("stumps", {}, None)
        self.assertIn("tools/makehuman/mh_stumps_blender.py", files)
        self.assertIn("tools/makehuman/mh_common.py", files)
        self.assertIn("assets/mh_headmesh/" , " ".join(files))  # creator-bodies' data
        self.assertNotIn("tools/makehuman/creator.json", files)  # its part for the base is in the settings

    def test_outputs_keep_garments_and_stumps_apart(self):
        with tempfile.TemporaryDirectory() as d:
            for rel in ("Shirt/Shirt.fbx", "cover.png", "Stump_Arm_L/Stump_Arm_L.fbx", "fit_keys.json", "Stump_keys.json"):
                Path(d, rel).parent.mkdir(parents=True, exist_ok=True)
                Path(d, rel).write_text("x")
            self.assertEqual(fit_keys.outputs("garments", d), ["Shirt/Shirt.fbx", "cover.png"])
            self.assertEqual(fit_keys.outputs("stumps", d), ["Stump_Arm_L/Stump_Arm_L.fbx"])

    def test_adopt(self):
        with tempfile.TemporaryDirectory() as d:
            stamps = Path(d, "stamps.json")
            fit = {"done": "old", "when": "2026-12-22 14:00"}
            stamps.write_text(json.dumps({"garments-fit": fit, "creator-bodies": {"done": "b", "when": "2026-12-22 13:00"}}))
            self.assertTrue(fit_keys.may_adopt("garments", str(stamps), "old"))
            self.assertFalse(fit_keys.may_adopt("garments", str(stamps), "other"))
            self.assertFalse(fit_keys.may_adopt("stumps", str(stamps), "old"))
            stamps.write_text(json.dumps({"garments-fit": fit, "creator-bodies": {"done": "b", "when": "2026-12-22 14:30"}}))
            self.assertFalse(fit_keys.may_adopt("garments", str(stamps), "old"))  # bodies built again after the fit

    def test_legacy_fingerprint_leaves_out_the_new_inputs(self):
        for kind in ("garments", "stumps"):
            step = next(s for s in update.load_steps() if s["name"] == fit_keys.STEP[kind])
            for f in fit_keys.NEW_INPUTS[kind]:
                self.assertIn(f, step["inputs"])  # a change to them runs the step, which then checks its keys
            self.assertTrue(step.get("cacheWhole"))  # it may keep part of its output: the cache must hold all of it
            self.assertNotEqual(fit_keys.legacy_fingerprint(kind), update.fingerprint(step))


class KeepOrFit(unittest.TestCase):
    """mh_garments.keep_or_fit: fits once, then only when the key changes or a file is missing."""

    def setUp(self):
        self.d = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.d, True)
        self.fits = 0
        for name, fake in (("base_key", lambda kind, settings, read, root=None: (json.dumps(settings), [])),
                           ("legacy_fingerprint", lambda kind, root=None: "old")):
            old = getattr(fit_keys, name)
            setattr(fit_keys, name, fake)
            self.addCleanup(setattr, fit_keys, name, old)
        old_repo = mh_garments.REPO
        mh_garments.REPO = str(self.d)
        self.addCleanup(setattr, mh_garments, "REPO", old_repo)

    def fit(self):
        self.fits += 1
        (self.d / "Shirt").mkdir(exist_ok=True)
        (self.d / "Shirt" / "Shirt.fbx").write_text(str(self.fits))
        return ["tools/makehuman/mh_export.py"]

    def go(self, settings, every=False):
        return mh_garments.keep_or_fit("garments", "CreatorFemale", str(self.d), settings, self.fit, every)

    def test_fit_once_then_only_on_change(self):
        self.assertTrue(self.go({"a": 1}))
        self.assertFalse(self.go({"a": 1}))
        self.assertEqual(self.fits, 1)
        keys = json.loads((self.d / "fit_keys.json").read_text())
        self.assertEqual(keys["CreatorFemale"]["files"], ["Shirt/Shirt.fbx"])
        self.assertEqual(keys["CreatorFemale"]["read"], ["tools/makehuman/mh_export.py"])
        self.assertTrue(self.go({"a": 2}))
        (self.d / "Shirt" / "Shirt.fbx").unlink()
        self.assertTrue(self.go({"a": 2}))  # a missing file
        self.assertTrue(self.go({"a": 2}, every=True))
        self.assertEqual(self.fits, 4)

    def test_a_failed_fit_writes_no_key(self):
        def broken():
            raise SystemExit("CreatorFemale failed")
        with self.assertRaises(SystemExit):
            mh_garments.keep_or_fit("garments", "CreatorFemale", str(self.d), {"a": 1}, broken)
        self.assertFalse((self.d / "fit_keys.json").exists())

    def test_adopts_the_fit_already_here_once(self):
        (self.d / "Shirt").mkdir()
        (self.d / "Shirt" / "Shirt.fbx").write_text("made before keys")
        stamps = self.d / "game" / "Saved" / "ArtSteps" / "stamps.json"
        stamps.parent.mkdir(parents=True)
        stamps.write_text(json.dumps({"garments-fit": {"done": "other", "when": "2026-12-22 14:00"},
                                      "creator-bodies": {"done": "b", "when": "2026-12-22 13:00"}}))
        self.assertTrue(self.go({"a": 1}))  # another fingerprint: fitted
        (self.d / "fit_keys.json").unlink()
        stamps.write_text(json.dumps({"garments-fit": {"done": "old", "when": "2026-12-22 14:00"},
                                      "creator-bodies": {"done": "b", "when": "2026-12-22 13:00"}}))
        self.assertFalse(self.go({"a": 1}))  # kept
        self.assertEqual(self.fits, 1)
        self.assertFalse(self.go({"a": 1}))
        self.assertTrue(self.go({"a": 3}))


@unittest.skipUnless(shutil.which("blender"), "needs Blender")
class Trace(unittest.TestCase):
    def test_trace_lists_the_repo_files_read(self):
        with tempfile.TemporaryDirectory() as d:
            script = Path(d, "s.py")
            script.write_text(
                "import json, sys\n"
                f"sys.path.insert(0, {str(ROOT / 'tools' / 'makehuman')!r})\n"
                "import hair_keys\n"
                "cfg = json.load(open(sys.argv[sys.argv.index('--') + 1]))\n"
                f"json.load(open({str(ROOT / 'assets' / 'makehuman_limbs.json')!r}))\n"
                "sys.exit(cfg['code'])\n")
            cfg = Path(d, "c.json")
            for code in (0, 3):
                cfg.write_text(json.dumps({"code": code}))
                out = Path(d, f"read{code}.json")
                r = subprocess.run(["blender", "-b", "-noaudio", "--python", str(ROOT / "tools/makehuman/fit_trace.py"), "--",
                                    str(cfg), str(script), str(out)], capture_output=True, text=True)
                self.assertEqual(r.returncode, code, r.stdout[-2000:] + r.stderr[-2000:])
            self.assertEqual(json.loads(Path(d, "read0.json").read_text()),
                             ["assets/makehuman_limbs.json", "tools/makehuman/fit_trace.py", "tools/makehuman/hair_keys.py"])
            self.assertFalse(Path(d, "read3.json").exists())  # a failed run records nothing


if __name__ == "__main__":
    unittest.main()
