"""Tests for tools/fastlane.py (the fast lane for number tweaks) and update.py's compile skip that uses it."""

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import fastlane  # noqa: E402
import update  # noqa: E402


class ClassifyTests(unittest.TestCase):
    def lane(self, *changes):
        return fastlane.classify(list(changes))[0]

    def test_number_files_and_docs_are_fast(self):
        self.assertEqual(self.lane(("modified", "data/defs/Rules/SoulsRules.json")), "fast")
        self.assertEqual(self.lane(("modified", "data/tuning.json"), ("added", "docs/status/abc.md"),
                                   ("modified", "BACKLOG.md")), "fast")

    def test_anything_else_is_normal(self):
        for changes in (
            [("modified", "data/defs/Rules/SoulsRules.json"), ("modified", "game/Source/Rim3D/X.cpp")],
            [("modified", "data/defs/Rules/SoulsRules.json"), ("modified", "tools/update.py")],
            [("modified", "data/defs/Rules/SoulsRules.json"), ("modified", "CLAUDE.md")],
            [("added", "data/defs/Things/New.json")],
            [("removed", "data/defs/Things/Old.json")],
            [("renamed", "data/defs/Things/B.json")],
            [("modified", "data/defs/SoundCues/Guns.json")],
            [("modified", "data/defs/Solids/Walls.json")],
            [("modified", "data/look.json")],
            [("modified", "data/defs/Things/sub/X.json")],
            [("added", "docs/status/abc.md")],
            [],
        ):
            self.assertEqual(self.lane(*changes), "normal", changes)

    def test_git_letters(self):
        got = fastlane.parseNameStatus("M\tdata/tuning.json\nR100\ta.json\tdata/defs/Things/B.json\nmodified\tdocs/x.md\n")
        self.assertEqual(got, [("modified", "data/tuning.json"), ("renamed", "data/defs/Things/B.json"),
                               ("modified", "docs/x.md")])

    def test_compile_needed(self):
        self.assertFalse(fastlane.compileNeeded(["data/defs/Rules/GaitRules.json", "docs/status/x.md", "BACKLOG.md"]))
        self.assertTrue(fastlane.compileNeeded(["data/tuning.json", "game/Source/Rim3D/X.cpp"]))
        self.assertTrue(fastlane.compileNeeded(["game/Rim3D.uproject"]))


class TestPickTests(unittest.TestCase):
    def test_changed_def_names(self):
        old = [{"defName": "A", "x": 1}, {"defName": "B", "x": 1}]
        new = [{"defName": "A", "x": 2}, {"defName": "B", "x": 1}]
        self.assertEqual(fastlane.changedNames("data/defs/Rules/MeleeRules.json", old, new), {"MeleeRules", "A"})
        told = {"defs": {"Things/Melee_Knife": {"tools.power": 0.5}, "Projectiles": {"projectile.speed": 3}}}
        tnew = {"defs": {"Things/Melee_Knife": {"tools.power": 0.6}, "Projectiles": {"projectile.speed": 3}}}
        self.assertEqual(fastlane.changedNames("data/tuning.json", told, tnew), {"tuning", "Things", "Melee_Knife"})

    def test_test_files_match_whole_words(self):
        with tempfile.TemporaryDirectory() as d:
            Path(d, "SoulsTests.cpp").write_text('defs.find("Rules", "SoulsRules");')
            Path(d, "OtherTests.cpp").write_text("SoulsRulesX y;")
            self.assertEqual(fastlane.testFiles({"SoulsRules"}, Path(d)), sorted(["DefsTests.cpp", "SoulsTests.cpp"]))


class BuildSkipTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name) / "repo"
        self.root.mkdir()
        self.stamp = Path(self.tmp.name) / "build.json"
        self.git("init", "-q")
        self.write("game/Source/A.cpp", "1")
        self.write("data/defs/Rules/R.json", "[]")
        self.commit()

    def tearDown(self):
        self.tmp.cleanup()

    def git(self, *a):
        subprocess.run(["git", "-c", "user.email=t@t", "-c", "user.name=t", *a], cwd=self.root, check=True,
                       capture_output=True)

    def write(self, rel, text):
        p = self.root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)

    def commit(self):
        self.git("add", "-A")
        self.git("commit", "-qm", "c")

    def test_skip_only_after_data_changes(self):
        self.assertIsNotNone(update.build_up_to_date(self.root, self.stamp))  # never built here
        update.save_build_stamp(self.root, self.stamp)
        self.assertIsNone(update.build_up_to_date(self.root, self.stamp))
        self.write("data/defs/Rules/R.json", "[1]")
        self.write("docs/status/x.md", "x")
        self.commit()
        self.assertIsNone(update.build_up_to_date(self.root, self.stamp))
        self.write("game/Source/A.cpp", "2")  # uncommitted code change counts too
        self.assertIsNotNone(update.build_up_to_date(self.root, self.stamp))
        self.commit()
        self.assertIsNotNone(update.build_up_to_date(self.root, self.stamp))

    def test_unknown_commit_builds(self):
        self.stamp.write_text(json.dumps({"sha": "0" * 40}))
        self.assertIsNotNone(update.build_up_to_date(self.root, self.stamp))


if __name__ == "__main__":
    unittest.main()
