"""Tests for the Astra install art steps (tools/astra_polish/install_polish.py, tools/astra_guns/install_sounds.py)."""
import importlib.util
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def load(rel):
    spec = importlib.util.spec_from_file_location(Path(rel).stem, ROOT / rel)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


polish = load("tools/astra_polish/install_polish.py")
sounds = load("tools/astra_guns/install_sounds.py")


class PolishTest(unittest.TestCase):
    def test_waits_for_every_part_then_keeps_the_old_model(self):
        with tempfile.TemporaryDirectory() as tmp:
            codex = Path(tmp)
            job = codex / "_polish" / "WallKit_Slate"
            job.mkdir(parents=True)
            (job / "BRIEF_P1.md").write_text("x")
            (job / "BRIEF_P2.md").write_text("x")
            (job / "DONE_P1.txt").write_text("x")
            (job / "WallKit_Slate.glb").write_bytes(b"new model")
            old = codex / "WallKit_Slate" / "WallKit_Slate.glb"
            old.parent.mkdir()
            old.write_bytes(b"old")
            self.assertIn("not finished", polish.install(codex, "WallKit_Slate"))
            self.assertEqual(old.read_bytes(), b"old")
            (job / "DONE_P2.txt").write_text("x")
            self.assertIn("installed", polish.install(codex, "WallKit_Slate"))
            self.assertEqual(old.read_bytes(), b"new model")
            self.assertEqual((codex / "WallKit_Slate" / "_pre_polish" / "WallKit_Slate.glb").read_bytes(), b"old")
            self.assertEqual(polish.install(codex, "WallKit_Slate"), "up to date")

    def test_unsplit_job_uses_done(self):
        with tempfile.TemporaryDirectory() as tmp:
            job = Path(tmp) / "Job"
            job.mkdir()
            self.assertFalse(polish.finished(job))
            (job / "DONE.txt").write_text("x")
            self.assertTrue(polish.finished(job))


class SoundsTest(unittest.TestCase):
    def test_cues_get_the_prefix_and_numbered_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            codex, out = Path(tmp) / "codex", Path(tmp) / "out"
            job = codex / "_backlog" / "Guns_Sounds_A"
            (job / "Shot_Revolver").mkdir(parents=True)
            (job / "scripts").mkdir()
            (job / "DONE.txt").write_text("x")
            for i in (1, 2):
                (job / "Shot_Revolver" / f"Shot_Revolver_0{i}.wav").write_bytes(b"RIFF%d" % i)
            newer = codex / "_backlog" / "Weapon_Sounds_2"
            (newer / "AG_Shot_Revolver").mkdir(parents=True)
            (newer / "AG_Shot_Revolver" / "AG_Shot_Revolver_01.wav").write_bytes(b"RIFF9")
            os.utime(newer / "AG_Shot_Revolver" / "AG_Shot_Revolver_01.wav", (1.8e9, 1.8e9))
            old_out, old_argv = sounds.OUT, sys.argv
            sounds.OUT = out
            sys.argv = ["x", str(codex)]
            try:
                self.assertEqual(sounds.main(), 0)  # the newer set is not finished yet
                self.assertEqual((out / "AG_Shot_Revolver" / "1.wav").read_bytes(), b"RIFF1")
                self.assertEqual((out / "AG_Shot_Revolver" / "2.wav").read_bytes(), b"RIFF2")
                (newer / "DONE.txt").write_text("x")
                self.assertEqual(sounds.main(), 0)
            finally:
                sounds.OUT, sys.argv = old_out, old_argv
            self.assertEqual(sorted(os.listdir(out)), ["AG_Shot_Revolver"])
            self.assertEqual(os.listdir(out / "AG_Shot_Revolver"), ["1.wav"])  # the newer set's one file, no old one left
            self.assertEqual((out / "AG_Shot_Revolver" / "1.wav").read_bytes(), b"RIFF9")

    def test_the_step_watches_every_set(self):
        """A set the script installs but tools/art_steps.json doesn't watch: its sounds arrive on the PC and the step isn't run again."""
        steps = json.loads((sounds.ROOT / "tools/art_steps.json").read_text(encoding="utf-8"))["steps"]
        watched = {raw.split("/")[-1] for step in steps if step["name"] == "astra-gun-sounds" for raw in step["raw"]}
        self.assertEqual(set(sounds.SETS) - watched, set())

    def test_every_sound_set_is_in_the_list_of_files_the_pc_needs(self):
        """The wave's and the flurry's sounds weren't (12-31): the PC would have gone without them and nothing had said so."""
        listed = open(os.path.join(ROOT, "assets", "pc_files.txt"), encoding="utf-8").read()
        old = {"Guns_Sounds_A", "Guns_Sounds_B", "Guns_Sounds_Shared"}  # on the PC since before there was a list
        self.assertEqual({one for one in sounds.SETS if f"_backlog/{one}/" not in listed} - old, set())


class SharedByEveryBody(unittest.TestCase):
    def test_a_later_body_finds_what_the_first_one_made(self):
        """Each body is a run of its own: FindObject alone sees nothing of the run before, and making the asset again fails."""
        code = (sounds.ROOT / "game/Source/Rim3DEditor/MakeHumanArtCommandlet.cpp").read_text(encoding="utf-8")
        self.assertNotIn("Existing = FindObject<", code)


if __name__ == "__main__":
    unittest.main()
