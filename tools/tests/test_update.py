"""Tests for tools/update.py: the art step list is valid and the planner runs only what changed."""

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import update  # noqa: E402

STEPS = [
    {"name": "fit", "run": [{"python": ["fit.py"]}]},
    {"name": "bodies", "after": ["fit"], "run": [{"commandlet": "MakeHumanArt"}]},
    {"name": "garments", "after": ["fit"], "coveredBy": ["bodies"], "run": [{"commandlet": "MakeHumanArt", "args": ["-Garments"]}]},
    {"name": "hair", "needs": ["blender"], "run": [{"blender": ["x"]}]},
    {"name": "blood", "after": ["bodies"], "run": [{"commandlet": "BloodArt"}]},
]
PRINTS = {s["name"]: s["name"] + "-v1" for s in STEPS}


def done(prints):
    return {name: {"done": fp} for name, fp in prints.items()}


def decisions(stamps, prints=PRINTS, forced=(), have=lambda n: True, root=Path(".")):
    return {s["name"]: d for s, d, _ in update.plan(STEPS, stamps, prints, set(forced), have, root)}


class ArtStepsFile(unittest.TestCase):
    def test_real_list_is_valid(self):
        steps = update.load_steps()
        self.assertGreater(len(steps), 20)
        names = [s["name"] for s in steps]
        # The steps PC builds needed by hand on 2026-11-21 are all there.
        for needed in ("hair-grow", "hair-grooms", "garments-fit", "makehuman-garments", "blood-art", "wet-look", "blast-art", "sounds", "gun-art", "codex-models", "creator-bodies"):
            self.assertIn(needed, names)
        # WetLook goes over every material, so it comes last; BuildLook makes twins of what it left.
        self.assertEqual(names[-2:], ["wet-look", "build-look"])

    def test_steps_that_read_every_building_come_after_all_who_make_one(self):
        # PR 730, 2026-12-26: from zero, breakables ran before the ships' steps and four of its models were not there yet.
        sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "breakage"))
        import breakcore
        steps = {s["name"]: s for s in update.load_steps()}
        folders = {mesh.split(".")[0].rsplit("/", 1)[0].replace("/Game/", "game/Content/", 1) for _, mesh, _ in breakcore.building_models(breakcore.load_defs())}
        for name in ("solid-shapes", "breakables"):
            before, todo = set(), [name]
            while todo:
                for earlier in steps[todo.pop()].get("after", []):
                    if earlier not in before:
                        before.add(earlier)
                        todo.append(earlier)
            for folder in sorted(folders):
                makers = {n for n, s in steps.items() if any((folder + "/").startswith(m.rstrip("/") + "/") for m in s.get("makes", []))}
                self.assertFalse(makers - before, f"{name} reads models of {folder}: put {sorted(makers - before)} in its \"after\"")

    def test_every_commandlet_exists(self):
        for step in update.load_steps():
            for command in step["run"]:
                if "commandlet" in command:
                    sources = update.commandlet_sources(command["commandlet"])
                    self.assertTrue(any(source.endswith(f"/{command['commandlet']}Commandlet.cpp") for source in sources), step["name"])

    def test_check_steps_catches_mistakes(self):
        self.assertTrue(update.check_steps([{"name": "a", "after": ["b"], "run": [{"python": []}]}, {"name": "b", "run": [{"python": []}]}]))
        self.assertTrue(update.check_steps([{"name": "a", "run": [{"python": [], "blender": []}]}]))
        self.assertTrue(update.check_steps([{"name": "a", "run": []}]))
        self.assertFalse(update.check_steps(STEPS))


class Planner(unittest.TestCase):
    def test_first_run_runs_everything(self):
        d = decisions({})
        self.assertEqual(d["fit"], "run")
        self.assertEqual(d["bodies"], "run")
        self.assertEqual(d["garments"], "covered")  # the full MakeHumanArt run makes the garments too
        self.assertEqual(d["blood"], "run")

    def test_nothing_changed_runs_nothing(self):
        self.assertEqual(set(decisions(done(PRINTS)).values()), {"skip"})

    def test_a_change_runs_the_step_and_what_comes_after(self):
        prints = dict(PRINTS, fit="fit-v2")
        d = decisions(done(PRINTS), prints)
        self.assertEqual(d["fit"], "run")
        self.assertEqual(d["bodies"], "run")
        self.assertEqual(d["blood"], "run")  # after bodies, which runs after fit
        self.assertEqual(d["hair"], "skip")

    def test_what_a_stopped_update_left_is_still_due(self):
        """An update stopped for the night after "bodies"; the next one called "blood" up to date (PC, 2026-12-29)."""
        stamps = done(PRINTS)
        old = update.fingerprint
        self.addCleanup(setattr, update, "fingerprint", old)
        update.fingerprint = lambda step: PRINTS[step["name"]]
        step = {s["name"]: s for s in STEPS}
        update.stamp_done(stamps, step["bodies"], STEPS)
        d = decisions(stamps)
        self.assertEqual((d["bodies"], d["blood"], d["hair"]), ("skip", "run", "skip"))
        update.stamp_done(stamps, step["blood"], STEPS)
        self.assertEqual(decisions(stamps)["blood"], "skip")

    def test_garments_alone(self):
        prints = dict(PRINTS, garments="garments-v2")
        d = decisions(done(PRINTS), prints)
        self.assertEqual(d["garments"], "run")
        self.assertEqual(d["bodies"], "skip")

    def test_missing_need_waits(self):
        d = decisions({}, have=lambda n: n != "blender")
        self.assertEqual(d["hair"], "wait")

    def test_forced(self):
        self.assertEqual(decisions(done(PRINTS), forced=["blood"])["blood"], "run")

    def test_failed_on_same_inputs_is_not_retried(self):
        stamps = done(PRINTS)
        stamps["blood"] = {"failed": "blood-v1", "failedBy": update.OWN_TAG}
        self.assertEqual(decisions(stamps)["blood"], "failed")
        stamps["blood"]["failedBy"] = "an older update.py"
        self.assertEqual(decisions(stamps)["blood"], "run")
        self.assertEqual(decisions(stamps, forced=["blood"])["blood"], "run")
        self.assertEqual(decisions(stamps, dict(PRINTS, blood="blood-v2"))["blood"], "run")

    def test_missing_output_runs(self):
        steps = [{"name": "a", "makes": ["nothing/here"], "run": [{"python": []}]}]
        with tempfile.TemporaryDirectory() as tmp:
            out = update.plan(steps, {"a": {"done": "x"}}, {"a": "x"}, set(), lambda n: True, Path(tmp))
            self.assertEqual(out[0][1], "run")
            (Path(tmp) / "nothing" / "here").mkdir(parents=True)
            out = update.plan(steps, {"a": {"done": "x"}}, {"a": "x"}, set(), lambda n: True, Path(tmp))
            self.assertEqual(out[0][1], "skip")


class Fingerprints(unittest.TestCase):
    def test_raw_files_change_the_fingerprint(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "raw").mkdir()
            step = {"name": "a", "raw": ["raw"], "run": [{"python": []}]}
            empty = update.fingerprint(step, root)
            (root / "raw" / "gun.fbx").write_bytes(b"1234")
            one = update.fingerprint(step, root)
            self.assertNotEqual(empty, one)
            self.assertEqual(one, update.fingerprint(step, root))

    def test_outside_folder_placeholder(self):
        with tempfile.TemporaryDirectory() as repo, tempfile.TemporaryDirectory() as codex:
            old = update.PLACES["codex"]
            update.PLACES["codex"] = codex
            self.addCleanup(update.PLACES.__setitem__, "codex", old)
            step = {"name": "a", "raw": ["{codex}"], "run": [{"blender": ["--", "{codex}"]}]}
            before = update.fingerprint(step, Path(repo))
            (Path(codex) / "Mortar").mkdir()
            (Path(codex) / "Mortar" / "Mortar.glb").write_bytes(b"glb")
            self.assertNotEqual(before, update.fingerprint(step, Path(repo)))
            self.assertEqual(update.command_line(step["run"][0], "", "blender")[-1], codex)
            self.assertEqual(update.command_line(step["run"][0], "", "blender")[1:3], ["--python-exit-code", "1"])  # a crash is a fail
            self.assertEqual(update.command_line({"blender": ["--python-exit-code", "3"]}, "", "blender"), ["blender", "--python-exit-code", "3"])

    def _codex(self):
        repo, codex = tempfile.TemporaryDirectory(), tempfile.TemporaryDirectory()
        self.addCleanup(repo.cleanup)
        self.addCleanup(codex.cleanup)
        old = update.PLACES["codex"]
        update.PLACES["codex"] = codex.name
        self.addCleanup(update.PLACES.__setitem__, "codex", old)
        r, c = Path(repo.name), Path(codex.name)
        (r / "assets").mkdir()
        (r / "assets" / "art.json").write_text(
            '{"prep": {"Mortar": {"kind": "item"}, "Wrench": {"kind": "item", "from": "Toolkit"}}}', encoding="utf-8")
        for d in ("Mortar", "Toolkit", "_backlog", "Megascans"):
            (c / d).mkdir()
            (c / d / "a.bin").write_bytes(b"1")
        step = {"name": "a", "raw": ["{codex}"], "rawSubdirsFrom": {"file": "assets/art.json", "key": "prep"},
                "run": [{"blender": ["--", "{codex}"]}]}
        return r, c, step

    def test_raw_subdirs_ignore_folders_the_step_never_reads(self):
        repo, codex, step = self._codex()
        before = update.fingerprint(step, repo)
        (codex / "_backlog" / "job").mkdir()
        (codex / "_backlog" / "job" / "new.glb").write_bytes(b"x")
        (codex / "Megascans" / "rock.png").write_bytes(b"xy")
        (codex / "NotListed").mkdir()
        (codex / "NotListed" / "NotListed.glb").write_bytes(b"x")
        self.assertEqual(before, update.fingerprint(step, repo))
        # and the step's cache key (copies of the repo share art by it) stays the same too
        self.assertEqual(update.cache_key(step, [step], root=repo), update.cache_key(step, [step], root=repo))

    def test_raw_subdirs_still_see_the_models_they_read(self):
        repo, codex, step = self._codex()
        before = update.fingerprint(step, repo)
        (codex / "Mortar" / "Mortar.glb").write_bytes(b"glb")
        after_model = update.fingerprint(step, repo)
        self.assertNotEqual(before, after_model)
        (codex / "Toolkit" / "Toolkit.glb").write_bytes(b"glb")  # read through a "from"
        self.assertNotEqual(after_model, update.fingerprint(step, repo))

    def test_raw_subdirs_follow_the_table(self):
        repo, codex, step = self._codex()
        (codex / "Lamp").mkdir()
        (codex / "Lamp" / "Lamp.glb").write_bytes(b"x")
        before = update.fingerprint(step, repo)
        (repo / "assets" / "art.json").write_text('{"prep": {"Mortar": {}, "Lamp": {}}}', encoding="utf-8")
        self.assertNotEqual(before, update.fingerprint(step, repo))

    def test_raw_subdirs_unreadable_table_lists_everything(self):
        repo, codex, step = self._codex()
        (repo / "assets" / "art.json").write_text("not json", encoding="utf-8")
        before = update.fingerprint(step, repo)
        (codex / "_backlog" / "new.glb").write_bytes(b"x")
        self.assertNotEqual(before, update.fingerprint(step, repo))  # can't tell what it reads: rerun, never skip

    def test_real_codex_models_step_reads_only_its_models(self):
        import json
        root = Path(__file__).resolve().parents[2]
        steps = json.loads((root / "tools" / "art_steps.json").read_text(encoding="utf-8"))["steps"]
        step = next(s for s in steps if s["name"] == "codex-models")
        names = update.raw_subdirs(step, root)
        self.assertIsNotNone(names)
        self.assertGreater(len(names), 100)
        self.assertFalse([n for n in names if n.startswith("_") or n == "Megascans"])

    def test_codex_models_follows_only_its_own_table(self):
        """The sky pack changed only "buildings" in codex_art.json, and every model was made again (27 minutes, PC 2026-12-30)."""
        import json
        import re
        root = Path(__file__).resolve().parents[2]
        step = dict(next(s for s in update.load_steps() if s["name"] == "codex-models"), raw=[])
        name, art = "assets/codex_art.json", json.loads((root / "assets" / "codex_art.json").read_text(encoding="utf-8"))
        old = update.git_blobs
        self.addCleanup(setattr, update, "git_blobs", old)
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / name
            path.parent.mkdir()

            def mark(text):
                path.write_text(text, encoding="utf-8")
                update.git_blobs = lambda patterns, root=None: {name: str(hash(text)), "tools/codex_prep.py": "1"}
                return update.fingerprint(step, Path(folder))
            before = mark(json.dumps(art))
            self.assertEqual(before, mark(json.dumps(dict(art, buildings={}), indent=2)))
            first = next(iter(art["prep"]))
            self.assertNotEqual(before, mark(json.dumps(dict(art, prep=dict(art["prep"], **{first: dict(art["prep"][first], drop=["X"])})))))
            self.assertNotEqual(before, mark(json.dumps(dict(art, prep=dict(reversed(art["prep"].items()))))))
            self.assertNotEqual(mark("not json"), mark("not json either"))  # can't tell: the whole file counts
        # The proof that nothing else of the file is read: the script opens it once and takes "prep"; the lamps never open it.
        script = (root / "tools" / "codex_prep.py").read_text(encoding="utf-8")
        self.assertEqual(re.findall(r"json\.load\(f\)(.*)", script), ['["prep"]'], "codex_prep.py reads more: take inputsPart out")
        self.assertEqual(len(re.findall(r"\bCONFIG\b", script)), 2, "codex_prep.py uses codex_art.json elsewhere: take inputsPart out")
        for lamp in (root / "tools" / "lamps").glob("*.py"):
            self.assertNotIn("codex_art", lamp.read_text(encoding="utf-8"), lamp.name)

    def test_raw_subdirs_see_a_kits_shared_maps(self):
        repo, codex, step = self._codex()
        (repo / "assets" / "art.json").write_text('{"prep": {"Mortar": {"sharedSlots": "Kit_Textures"}}}', encoding="utf-8")
        (codex / "Kit_Textures").mkdir()
        before = update.fingerprint(step, repo)
        (codex / "Kit_Textures" / "T_Steel_ORM.png").write_bytes(b"x")
        self.assertNotEqual(before, update.fingerprint(step, repo))

    def test_raw_skip_leaves_out_what_another_step_brings_in(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            base = root / "game/Saved/MakeHuman"
            for rel in ("Ann/Ann.fbx", "Ann/Garments/Hat/Hat.fbx", "Ann/Garments/cover.png"):
                (base / rel).parent.mkdir(parents=True, exist_ok=True)
                (base / rel).write_text("1")
            step = {"name": "bodies", "raw": ["game/Saved/MakeHuman"], "rawSkip": ["*/Garments/*"], "run": []}
            before = update.fingerprint(step, root, [], {})
            (base / "Ann/Garments/Hat/Hat.fbx").write_text("a new cut")
            (base / "Ann/Garments/cover.png").write_text("a new cover")
            self.assertEqual(update.fingerprint(step, root, [], {}), before)
            (base / "Ann/Ann.fbx").write_text("a new body")
            self.assertNotEqual(update.fingerprint(step, root, [], {}), before)

    def test_raw_named_in_sees_only_the_folders_its_list_names(self):
        repo, _, _ = self._codex()
        for d in ("Mine", "Other"):
            (repo / "assets" / "raw" / "codex" / d).mkdir(parents=True)
        (repo / "assets" / "raw" / "own").mkdir()
        (repo / "assets" / "animals.json").write_text('{"file": "assets/raw/codex/Mine/Mine.glb"}', encoding="utf-8")
        step = {"name": "a", "raw": ["assets/raw/codex", "assets/raw/own"], "rawNamedIn": {"assets/raw/codex": "assets/animals.json"}, "run": []}
        before = update.fingerprint(step, repo)
        (repo / "assets" / "raw" / "codex" / "Other" / "a.fbx").write_bytes(b"x")
        self.assertEqual(before, update.fingerprint(step, repo))
        (repo / "assets" / "raw" / "codex" / "Mine" / "Mine.glb").write_bytes(b"x")
        mine = update.fingerprint(step, repo)
        self.assertNotEqual(before, mine)
        (repo / "assets" / "raw" / "own" / "sub").mkdir()
        (repo / "assets" / "raw" / "own" / "sub" / "b.fbx").write_bytes(b"x")  # the step's other folders are listed whole
        self.assertNotEqual(mine, update.fingerprint(step, repo))
        (repo / "assets" / "animals.json").unlink()
        gone = update.fingerprint(step, repo)
        (repo / "assets" / "raw" / "codex" / "Other" / "c.fbx").write_bytes(b"x")
        self.assertNotEqual(gone, update.fingerprint(step, repo))  # can't tell what it reads: rerun, never skip

    def test_nobody_lists_a_shared_folder_whole(self):
        """assets/raw/codex and {codex} hold everybody's models: a step that lists one whole runs again after any other step (or a
        new pack's files) wrote there. And what a step says it reads must hold every folder its own list names."""
        import json
        import re
        root = Path(__file__).resolve().parents[2]
        steps = json.loads((root / "tools" / "art_steps.json").read_text(encoding="utf-8"))["steps"]
        for step in steps:
            for folder in ("assets/raw/codex", "{codex}"):
                if folder not in step.get("raw", []):
                    continue
                names = (update.raw_named(step, folder, root) or set()) | (update.raw_subdirs(step, root) or set())
                self.assertTrue(names, f"{step['name']} lists all of {folder}: say what it reads (rawSubdirsFrom or rawNamedIn)")
                if folder != "{codex}" and "rawSubdirsFrom" in step:
                    text = (root / step["rawSubdirsFrom"]["file"]).read_text(encoding="utf-8")
                    named = {n for n in re.findall(r'assets/raw/codex/([^/"]+)/', text) if not n.startswith("<")}
                    self.assertEqual(set(), named - names, step["name"])

    def test_cache_skip_from_a_list_that_cannot_be_read_keeps_nothing(self):
        repo, _, _ = self._codex()
        step = {"name": "a", "cacheDirs": ["out"], "cacheSkipFrom": ["assets/art.json"]}
        self.assertIn("out/Mortar/*", update.cache_skips(step, repo))
        (repo / "assets" / "art.json").write_text("not json", encoding="utf-8")
        self.assertEqual(update.cache_skips(step, repo), ["*"])

    def test_codex_models_cache_leaves_out_what_other_steps_write(self):
        """codex-models keeps two whole folders; every other step that uses codex_prep writes there too, so its models
        must be left out (cacheSkipFrom; a restored copy would put old ones back), and none of codex-models' own may be."""
        import fnmatch
        import json
        root = Path(__file__).resolve().parents[2]
        steps = json.loads((root / "tools" / "art_steps.json").read_text(encoding="utf-8"))["steps"]
        mine = next(s for s in steps if s["name"] == "codex-models")
        skips = update.cache_skips(mine, root)
        self.assertNotIn("*", skips)
        own_folder = {"power-models"}  # borrows codex_prep's helpers, writes to assets/raw/power

        def skipped(path):
            return any(fnmatch.fnmatchcase(path, g) for g in skips)

        def outputs(table):
            for name, entry in table.items():
                yield f"assets/raw/codex/{name}/{name}_Game.fbx"
                yield f"game/Content/Rim3D/Generated/PropAnims/{name}.json"
                if entry.get("sharedSlots"):
                    yield f"assets/raw/codex/{entry['sharedSlots']}/T_A_ORM.png"

        def prep(path):
            return json.loads((root / path).read_text(encoding="utf-8")).get("prep", {})

        for path in outputs(prep("assets/codex_art.json")):
            self.assertFalse(skipped(path), f"{path} would be missing from the cache")
        for step in steps:
            if step is mine or step["name"] in own_folder or "tools/codex_prep.py" not in step.get("inputs", []):
                continue
            lists = [p for p in step["inputs"] if p.startswith("assets/") and p.endswith(".json")]
            self.assertTrue(lists, f"{step['name']} uses codex_prep without its own list")
            for path in (p for one in lists for p in outputs(prep(one))):
                self.assertTrue(skipped(path), f"{step['name']}: {path} is not in codex-models' cacheSkipFrom")

    def test_command_changes_the_fingerprint(self):
        a = update.fingerprint({"name": "a", "run": [{"python": ["x.py"]}]})
        b = update.fingerprint({"name": "a", "run": [{"python": ["x.py", "--cut"]}]})
        self.assertNotEqual(a, b)

    def test_git_inputs_change_with_the_file(self):
        a = update.fingerprint({"name": "a", "inputs": ["assets/guns.json"], "run": [{"python": []}]})
        b = update.fingerprint({"name": "a", "inputs": ["assets/guns.json", "assets/shuttle.json"], "run": [{"python": []}]})
        self.assertNotEqual(a, b)


class Running(unittest.TestCase):
    """update.run_steps with the commands faked: what gets stamped."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.version = {"bodies": "after-blender"}
        for name, fake in (("STATE_DIR", Path(self.tmp.name)), ("save_stamps", lambda stamps: None),
                           ("fingerprint", lambda step, *a, **k: self.version.get(step["name"], step["name"] + "-v1"))):
            old = getattr(update, name)
            setattr(update, name, fake)
            self.addCleanup(setattr, update, name, old)

    def run_with(self, code):
        update.run_logged = lambda cmd, log, cwd=None: code
        steps = [{"name": "bodies", "run": [{"python": ["x.py"]}]}]
        stamps = {}
        decisions = [(steps[0], "run", "its inputs changed")]
        return update.run_steps(steps, stamps, {"bodies": "before-blender"}, decisions, "", "", [], set()), stamps

    def test_done_is_stamped_with_the_fingerprint_after_earlier_steps(self):
        old = update.run_logged
        self.addCleanup(setattr, update, "run_logged", old)
        code, stamps = self.run_with(0)
        self.assertEqual(code, 0)
        # Not the fingerprint from the start of the update: Blender wrote into its raw folder since (2026-11-26 rerun).
        self.assertEqual(stamps["bodies"]["done"], "after-blender")

    def test_interrupted_step_is_not_stamped(self):
        old = update.run_logged
        self.addCleanup(setattr, update, "run_logged", old)
        for interrupted in (0xC000013A, 130):
            with self.assertRaises(KeyboardInterrupt):
                self.run_with(interrupted)

    def test_failed_step_is_stamped_failed(self):
        old = update.run_logged
        self.addCleanup(setattr, update, "run_logged", old)
        code, stamps = self.run_with(1)
        self.assertEqual(code, 1)
        self.assertEqual(stamps["bodies"], {"failed": "after-blender", "failedBy": update.OWN_TAG})

    def test_creator_bodies_are_outputs(self):
        step = next(s for s in update.load_steps() if s["name"] == "makehuman-bodies")
        self.assertIn("game/Content/Rim3D/Generated/MakeHuman/SK_MH_CreatorFemale.uasset", step["makes"])
        self.assertIn("game/Content/Rim3D/Generated/MakeHuman/SK_MH_CreatorMale.uasset", step["makes"])

    def test_new_garments_do_not_bring_the_kin_in_again(self):
        """The town pack fitted garments anew and changed nothing of the kin, yet kin-art (58 minutes) and race-art (6) ran
        after makehuman-garments (PC, 2026-12-30). They read the bodies and their own parts, never a garment."""
        steps = update.load_steps()
        prints = {s["name"]: s["name"] for s in steps}
        stamps = done(prints)
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for made in {m for s in steps for m in s.get("makes", [])}:
                (root / made).mkdir(parents=True, exist_ok=True)
            for changed, again in (("garments-fit", False), ("makehuman-garments", False), ("makehuman-bodies", True), ("creator-bodies", True), ("kin-parts", True)):
                ran = {s["name"] for s, d, _ in update.plan(steps, dict(stamps, **{changed: {"done": "old"}}), prints, (), lambda n: True, root) if d == "run"}
                self.assertEqual("kin-art" in ran, again, changed)
                self.assertEqual("race-art" in ran, again, changed)
                self.assertIn("wet-look", ran, changed)
        waits = update.step_deps(steps)
        for name in ("kin-art", "race-art"):
            self.assertIn("makehuman-garments", waits[name])  # the order stays as it was

    def test_plants_do_not_follow_their_shared_material(self):
        """plant-art (12 to 14 minutes) hangs its materials under foliage-materials' master by name and copies nothing from it.
        It still waits its turn."""
        steps = update.load_steps()
        prints = {s["name"]: s["name"] for s in steps}
        waits = update.step_deps(steps)
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for made in {m for s in steps for m in s.get("makes", [])}:
                (root / made).mkdir(parents=True, exist_ok=True)
            ran = {s["name"] for s, d, _ in update.plan(steps, dict(done(prints), **{"foliage-materials": {"done": "old"}}), prints, (), lambda n: True, root) if d == "run"}
        self.assertNotIn("plant-art", ran)
        self.assertIn("wire-art", ran)  # reads the wind's settings by id
        self.assertIn("foliage-materials", waits["plant-art"])
        # plant-art only sets named values on instances: a fixed switch would have to be made again with the master.
        plants = (Path(update.__file__).resolve().parent.parent / "game/Source/Rim3DEditor/PlantArtCommandlet.cpp").read_text(encoding="utf-8")
        self.assertNotIn("StaticSwitch", plants)
        self.assertEqual(plants.count("Materials.Master"), 2, "PlantArt uses the master in a new way: put foliage-materials back in after")

    def test_a_run_for_every_body(self):
        """One Unreal run for all bodies took 104 GB and died (PC, 2026-12-29): one each, nobody left out, only the first starts clean."""
        characters = json.loads((Path(update.__file__).resolve().parent.parent / "assets" / "makehuman.json").read_text(encoding="utf-8"))["characters"]
        steps = {s["name"]: s for s in update.load_steps()}
        for name, wanted in (("makehuman-bodies", [c["name"] for c in characters]), ("makehuman-garments", [c["name"] for c in characters if "variantOf" not in c])):
            runs = [r["args"] for r in steps[name]["run"] if r.get("commandlet") == "MakeHumanArt"]
            named = [b for args in runs for a in args if a.startswith("-Body=") for b in a[6:].split(",")]
            self.assertEqual(sorted(named), sorted(wanted), name)
            self.assertEqual(["-StartClean" in args for args in runs], [True] + [False] * (len(runs) - 1), name)
            self.assertTrue(all(sum("Creator" in b for b in a[6:].split(",")) <= 1 for args in runs for a in args if a.startswith("-Body=")), name)


class MadeNothing(unittest.TestCase):
    """A step that ends well but made nothing fails (2026-12-21: makehuman-clips emptied the clips in every test copy)."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        for name, fake in (("STATE_DIR", self.root / "state"), ("save_stamps", lambda stamps: None), ("ROOT", self.root),
                           ("run_logged", lambda cmd, log, cwd=None: 0)):
            old = getattr(update, name)
            setattr(update, name, fake)
            self.addCleanup(setattr, update, name, old)

    def run_step(self, makes):
        steps = [{"name": "clips", "makes": makes, "run": [{"python": ["x.py"]}]}]
        stamps, failed = {}, []
        code = update.run_steps(steps, stamps, {"clips": "v1"}, [(steps[0], "run", "x")], "", "", failed, set())
        return code, stamps, failed

    def test_empty_folder_fails(self):
        (self.root / "Anims").mkdir()
        code, stamps, failed = self.run_step(["Anims"])
        self.assertEqual(failed, ["clips"])
        self.assertNotIn("done", stamps.get("clips", {}))

    def test_missing_file_fails(self):
        code, stamps, failed = self.run_step(["Anims/A.uasset"])
        self.assertEqual(failed, ["clips"])

    def test_made_it_passes(self):
        (self.root / "Anims").mkdir()
        (self.root / "Anims" / "A.uasset").write_bytes(b"x")
        code, stamps, failed = self.run_step(["Anims", "Anims/A.uasset"])
        self.assertEqual((code, failed), (0, []))
        self.assertIn("done", stamps["clips"])


class PlayFolderOnly(unittest.TestCase):
    def setUp(self):
        self.play = tempfile.TemporaryDirectory()
        self.copy = tempfile.TemporaryDirectory()
        self.addCleanup(self.play.cleanup)
        self.addCleanup(self.copy.cleanup)
        self.p, self.c = Path(self.play.name), Path(self.copy.name)
        (self.p / "game/Saved/Mocap/Kick").mkdir(parents=True)
        (self.p / "game/Saved/Mocap/Kick/Kick.fbx").write_bytes(b"play")
        (self.p / "game/Saved/Mocap/Mixamo").mkdir(parents=True)
        (self.p / "game/Saved/Mocap/Mixamo/mixamo.json").write_bytes(b"{}")

    def test_copy_gets_the_missing_files(self):
        n = update.seed_play_only(["game/Saved/Mocap"], self.c, self.p)
        self.assertEqual(n, 2)
        self.assertEqual((self.c / "game/Saved/Mocap/Kick/Kick.fbx").read_bytes(), b"play")
        self.assertEqual(update.seed_play_only(["game/Saved/Mocap"], self.c, self.p), 0)

    def test_files_here_are_never_overwritten(self):
        (self.c / "game/Saved/Mocap/Mixamo").mkdir(parents=True)
        (self.c / "game/Saved/Mocap/Mixamo/mixamo.json").write_bytes(b"remade here")
        update.seed_play_only(["game/Saved/Mocap"], self.c, self.p)
        self.assertEqual((self.c / "game/Saved/Mocap/Mixamo/mixamo.json").read_bytes(), b"remade here")

    def test_play_folder_itself_is_left_alone(self):
        old = update.PLAY_FOLDER
        update.PLAY_FOLDER = str(self.c)
        self.addCleanup(setattr, update, "PLAY_FOLDER", old)
        self.assertEqual(update.seed_play_only(["game/Saved/Mocap"], self.c, self.p), 0)

    def test_no_game_folder_copies_nothing(self):
        self.assertEqual(update.seed_play_only(["game/Saved/Mocap"], self.c, self.p / "nope"), 0)

    def test_clip_lists_point_at_this_folder(self):
        m = self.c / "game/Saved/Mocap/Mixamo"
        m.mkdir(parents=True)
        (m / "mixamo.json").write_text('{"skeleton": "C:/Dev/Rim3D-bodies/game/Saved/Mocap/Mixamo/Rig.fbx", "clips": ['
                                       '{"fbx": "C:\\\\Dev\\\\Rim3D\\\\game\\\\Saved\\\\Mocap\\\\Sleep\\\\S1.fbx"}, '
                                       '{"fbx": "game/Saved/Mocap/Kick/Kick.fbx"}, {"fbx": "C:/Other/x.fbx"}]}', encoding="utf-8")
        self.assertEqual(update.relative_play_only(["game/Saved/Mocap"], self.c), 1)
        import json
        j = json.loads((m / "mixamo.json").read_text(encoding="utf-8"))
        self.assertEqual(j["skeleton"], "game/Saved/Mocap/Mixamo/Rig.fbx")
        self.assertEqual([c["fbx"] for c in j["clips"]],
                         ["game/Saved/Mocap/Sleep/S1.fbx", "game/Saved/Mocap/Kick/Kick.fbx", "C:/Other/x.fbx"])
        self.assertTrue((m / "mixamo.json.before-relative").exists())
        self.assertEqual(update.relative_play_only(["game/Saved/Mocap"], self.c), 0)  # once is enough

    def test_real_list_names_the_mocap(self):
        self.assertIn("game/Saved/Mocap", update.load_play_only())


class ZenBusy(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.log = Path(self.tmp.name) / "a.log"
        self.slept = []
        old = update.run_logged
        self.addCleanup(setattr, update, "run_logged", old)
        update._LAST_UNREAL_END[0] = 0.0

    def fake(self, outcomes):
        def run(cmd, log, cwd=None):
            code, text = outcomes.pop(0)
            Path(log).write_text(text)
            return code
        update.run_logged = run

    def test_busy_cache_is_tried_again(self):
        busy = "Assertion failed: !m_IsReadOnly [File:D:/x/ZenServerState.cpp] [Line: 344]"
        self.fake([(3, busy), (0, "ok")])
        self.assertEqual(update.run_unreal_logged(["x"], self.log, sleep=self.slept.append), 0)
        self.assertIn(update.ZEN_WAIT_S, self.slept)

    def test_gives_up_after_the_retries(self):
        busy = "!m_IsReadOnly ZenServerState.cpp"
        self.fake([(3, busy)] * (update.ZEN_RETRIES + 1))
        self.assertEqual(update.run_unreal_logged(["x"], self.log, sleep=self.slept.append), 3)

    def test_other_failures_are_not_retried(self):
        self.fake([(1, "Error: real problem"), (0, "ok")])
        self.assertEqual(update.run_unreal_logged(["x"], self.log, sleep=self.slept.append), 1)
        self.assertEqual(self.slept, [])

    def test_next_unreal_step_waits_for_the_gap(self):
        self.fake([(0, "ok"), (0, "ok")])
        update.run_unreal_logged(["x"], self.log, sleep=self.slept.append)
        update.run_unreal_logged(["x"], self.log, sleep=self.slept.append)
        self.assertEqual(len(self.slept), 1)
        self.assertGreater(self.slept[0], update.UNREAL_GAP_S - 5)


class SideBySide(unittest.TestCase):
    """Independent art steps run at once (2026-12-05); Unreal steps one at a time in list order; RAM kept free."""

    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        for name, value in (("STATE_DIR", Path(self.dir.name)), ("STAMPS_FILE", Path(self.dir.name) / "stamps.json"),
                            ("fingerprint", lambda step, *a, **k: step["name"] + "-fp"),
                            ("free_ram_gb", lambda: 64.0), ("UNREAL_GAP_S", 0)):  # the gap: ZenBusy tests
            old = getattr(update, name)
            setattr(update, name, value)
            self.addCleanup(setattr, update, name, old)
        self.lock = __import__("threading").Lock()
        self.events = []
        self.fail = set()

    def fake_run(self, cmd, log, cwd=None):
        name = Path(log).stem.split("-")[0] if not Path(log).stem.startswith("mixamo") else Path(log).stem
        with self.lock:
            self.events.append(("start", name))
        __import__("time").sleep(0.3)
        with self.lock:
            self.events.append(("end", name))
        return 1 if name in self.fail else 0

    def run_all(self, steps, jobs=4, forced=None):
        old = update.run_logged
        update.run_logged = self.fake_run
        self.addCleanup(setattr, update, "run_logged", old)
        decisions = [(s, "run", "first run here") for s in steps]
        if forced:
            decisions = forced
        stamps, failed, ran = {}, [], set()
        code = update.run_steps(steps, stamps, {}, decisions, "", "", failed, ran, jobs)
        return code, stamps, ran

    def test_owed_step_runs_by_itself(self):
        """A step owed a run from a paused update waited for ever: no step before it ran today (PC, 2026-12-31)."""
        steps = [{"name": "a", "run": [{"python": ["a.py"]}]}, {"name": "b", "after": ["a"], "run": [{"python": ["b.py"]}]}]
        old = update.run_logged
        update.run_logged = self.fake_run
        self.addCleanup(setattr, update, "run_logged", old)
        why = "after a, which ran in an update that stopped before this step"
        for first, fails, expect in (("skip", set(), {"b"}), ("run", {"a"}, set())):
            self.fail = fails
            ran, stamps = set(), {"b": {"done": "b-fp", "owed": ["a"]}}
            update.run_steps(steps, stamps, {}, [(steps[0], first, "x"), (steps[1], "run", why)], "", "", [], ran, 1)
            self.assertEqual(ran, expect)

    def peak(self, names=None):
        live, top = set(), 0
        for kind, name in self.events:
            if names and name not in names:
                continue
            live.add(name) if kind == "start" else live.discard(name)
            top = max(top, len(live))
        return top

    def order(self, kind):
        return [n for k, n in self.events if k == kind]

    def test_blender_steps_run_at_once(self):
        steps = [{"name": n, "run": [{"blender": ["x"]}]} for n in ("a", "b", "c", "d", "e")]
        code, stamps, _ = self.run_all(steps, jobs=3)
        self.assertEqual(code, 0)
        self.assertEqual(self.peak(), 3)
        self.assertEqual(set(stamps), {"a", "b", "c", "d", "e"})
        self.assertEqual(stamps["a"]["done"], "a-fp")

    def test_one_job_is_one_at_a_time(self):
        steps = [{"name": n, "run": [{"python": ["x"]}]} for n in ("a", "b", "c")]
        self.run_all(steps, jobs=1)
        self.assertEqual(self.peak(), 1)

    def test_unreal_steps_keep_order_one_at_a_time(self):
        steps = [{"name": n, "run": [{"commandlet": "X"}]} for n in ("u1", "u2", "u3")]
        steps.insert(1, {"name": "b", "run": [{"blender": ["x"]}]})
        self.run_all(steps)
        self.assertEqual(self.peak({"u1", "u2", "u3"}), 1)
        self.assertEqual([n for n in self.order("start") if n.startswith("u")], ["u1", "u2", "u3"])
        self.assertEqual(self.peak(), 2)  # the Blender step runs beside an Unreal one

    def test_after_waits_for_the_earlier_step(self):
        steps = [{"name": "bake", "run": [{"blender": ["x"]}]},
                 {"name": "other", "run": [{"blender": ["x"]}]},
                 {"name": "import", "after": ["bake"], "run": [{"python": ["x"]}]}]
        self.run_all(steps)
        self.assertLess(self.events.index(("end", "bake")), self.events.index(("start", "import")))

    def test_raw_folder_made_by_an_earlier_step_waits(self):
        steps = [{"name": "bake", "makes": ["assets/raw/x/A.glb"], "run": [{"blender": ["x"]}]},
                 {"name": "use", "raw": ["assets/raw/x"], "run": [{"python": ["x"]}]}]
        self.assertEqual(update.step_deps(steps)["use"], {"bake"})

    def test_after_a_failure_the_after_only_step_waits(self):
        steps = [{"name": "bake", "run": [{"blender": ["x"]}]},
                 {"name": "import", "after": ["bake"], "run": [{"python": ["x"]}]}]
        self.fail = {"bake"}
        decisions = [(steps[0], "run", "its inputs changed"), (steps[1], "run", "after bake")]
        code, stamps, ran = self.run_all(steps, forced=decisions)
        self.assertEqual(code, 1)
        self.assertNotIn(("start", "import"), self.events)
        self.assertEqual(stamps, {"bake": {"failed": "bake-fp", "failedBy": update.OWN_TAG}})

    def test_low_ram_runs_one_at_a_time(self):
        update.free_ram_gb = lambda: 6.0  # 6 GB free, 4 kept: no room for a second 3 GB Blender
        steps = [{"name": n, "run": [{"blender": ["x"]}]} for n in ("a", "b", "c")]
        code, stamps, _ = self.run_all(steps)
        self.assertEqual(code, 0)
        self.assertEqual(self.peak(), 1)
        self.assertEqual(len(stamps), 3)

    def test_covered_step_is_stamped_by_the_one_that_covers_it(self):
        steps = [{"name": "bodies", "run": [{"commandlet": "MakeHumanArt"}]},
                 {"name": "garments", "coveredBy": ["bodies"], "run": [{"commandlet": "MakeHumanArt"}]}]
        decisions = [(steps[0], "run", "its inputs changed"), (steps[1], "covered", "done by bodies")]
        code, stamps, _ = self.run_all(steps, forced=decisions)
        self.assertEqual(self.order("start"), ["bodies"])
        self.assertEqual(set(stamps), {"bodies", "garments"})

    def test_real_list_dependencies(self):
        steps = update.load_steps()
        deps = update.step_deps(steps)
        self.assertIn("creator-bodies", deps["hair-grow"])
        self.assertIn("title-art", deps["title-planet"])
        # only the quick installs first (machines, workers, guns, polished redos, pre-made buildings)
        self.assertEqual(deps["codex-models"], {"preset-pieces", "astra-mechs", "worker-mechs", "astra-guns", "astra-polish"})
        self.assertEqual(deps["cobra-bake"], set())
        unreal = [s["name"] for s in steps if update.uses_unreal(s)]
        for before, after in zip(unreal, unreal[1:]):
            self.assertIn(before, deps[after])

    def test_build_jobs_capped_by_free_ram(self):
        self.assertIn("-MaxParallelActions=6", update.build_command("E", 6))
        self.assertEqual(update.ram_actions(28), 4)  # (28 - 4 kept) / 6 GB a job
        self.assertEqual(update.ram_actions(5), 1)
        self.assertEqual(update.ram_actions(300), 12)
        self.assertIsNone(update.ram_actions(None))  # RAM unreadable: no cap, the build governor paces it


class ConsolePythonTest(unittest.TestCase):
    def test_pythonw_becomes_python_with_a_hidden_console(self):
        with tempfile.TemporaryDirectory() as tmp:
            for n in ("python.exe", "pythonw.exe"):
                (Path(tmp) / n).write_text("")
            self.assertEqual(update.consolePython(Path(tmp) / "pythonw.exe"), str(Path(tmp) / "python.exe"))
            self.assertEqual(update.consolePython(Path(tmp) / "python.exe"), str(Path(tmp) / "python.exe"))
            os.remove(Path(tmp) / "python.exe")
            self.assertEqual(update.consolePython(Path(tmp) / "pythonw.exe"), str(Path(tmp) / "pythonw.exe"))


class ArtCacheWhole(unittest.TestCase):
    """A step that rebuilds only the part of its output that changed (hair-grow) caches all of it."""

    def test_a_part_rebuilding_step_keeps_all_its_files(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root, cache = Path(tmp.name) / "repo", Path(tmp.name) / "cache"
        out = root / "out" / "hair"
        out.mkdir(parents=True)
        (out / "old.abc").write_text("grown earlier", encoding="utf-8")
        before = update.cache_listing({"cacheDirs": ["out/hair"]}, root)
        (out / "new.abc").write_text("grown now", encoding="utf-8")
        part = {"name": "p", "cacheDirs": ["out/hair"]}
        self.assertEqual(update.cache_store(part, "k", before, root, cache), 1)
        self.assertEqual(update.cache_store(dict(part, name="w", cacheWhole=True), "k", before, root, cache), 2)
        hair = next(s for s in update.load_steps() if s["name"] == "hair-grow")
        self.assertTrue(hair.get("cacheWhole"))  # it grows only the styles that changed


if __name__ == "__main__":
    unittest.main()


class UpdateLock(unittest.TestCase):
    """A second update waits for one that is running (it holds update.lock) instead of letting the game start mid-bake."""

    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.saved = update.LOCK_FILE
        update.LOCK_FILE = Path(self.dir.name) / "update.lock"

    def tearDown(self):
        update.LOCK_FILE = self.saved
        self.dir.cleanup()

    def test_no_lock_no_holder(self):
        self.assertEqual(update.update_holder(), 0)

    def test_own_lock_is_not_another(self):
        update.LOCK_FILE.write_text(f"{os.getpid()} now\n", encoding="utf-8")
        self.assertEqual(update.update_holder(), 0)

    def test_live_other_process_holds(self):
        parent = os.getppid()
        update.LOCK_FILE.write_text(f"{parent} now\n", encoding="utf-8")
        saved = update.is_updater
        update.is_updater = lambda pid: True
        try:
            self.assertEqual(update.update_holder(), parent)
        finally:
            update.is_updater = saved

    def test_live_non_updater_is_stale(self):
        update.LOCK_FILE.write_text(f"{os.getppid()} now\n", encoding="utf-8")
        saved = update.is_updater
        update.is_updater = lambda pid: False
        try:
            self.assertEqual(update.update_holder(), 0)
        finally:
            update.is_updater = saved

    def test_old_lock_is_stale(self):
        update.LOCK_FILE.write_text(f"{os.getppid()} now\n", encoding="utf-8")
        old = __import__("time").time() - update.STALE_LOCK_SECONDS - 60
        os.utime(update.LOCK_FILE, (old, old))
        saved = update.is_updater
        update.is_updater = lambda pid: True
        try:
            self.assertEqual(update.update_holder(), 0)
        finally:
            update.is_updater = saved

    def test_take_and_release(self):
        saved_dir = update.STATE_DIR
        update.STATE_DIR = Path(self.dir.name)
        try:
            update.take_lock()
            self.assertEqual(int(update.LOCK_FILE.read_text(encoding="utf-8").split()[0]), os.getpid())
            update.release_lock()
            self.assertFalse(update.LOCK_FILE.exists())
        finally:
            update.STATE_DIR = saved_dir

    def test_take_over_stale_lock(self):
        saved_dir = update.STATE_DIR
        update.STATE_DIR = Path(self.dir.name)
        try:
            update.LOCK_FILE.write_text("999999999 then\n", encoding="utf-8")
            update.take_lock()
            self.assertEqual(int(update.LOCK_FILE.read_text(encoding="utf-8").split()[0]), os.getpid())
            update.release_lock()
        finally:
            update.STATE_DIR = saved_dir

    def test_release_leaves_anothers_lock(self):
        update.LOCK_FILE.write_text("999999999 then\n", encoding="utf-8")
        update.release_lock()
        self.assertTrue(update.LOCK_FILE.exists())

    def test_stale_lock_ignored(self):
        update.LOCK_FILE.write_text("999999999 then\n", encoding="utf-8")
        self.assertEqual(update.update_holder(), 0)
        update.LOCK_FILE.write_text("garbage\n", encoding="utf-8")
        self.assertEqual(update.update_holder(), 0)


class PlayFolderOnMain(unittest.TestCase):
    """The game folder is put back on main (changes stashed, branch kept); test copies on other branches are left alone."""

    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.repo = Path(self.dir.name) / "Rim3D"
        self.repo.mkdir()
        g = lambda *a: subprocess.run(["git", "-C", str(self.repo)] + list(a), check=True, capture_output=True)
        self.g = g
        g("init", "-q", "-b", "main")
        g("config", "user.email", "t@t")
        g("config", "user.name", "t")
        (self.repo / "a.txt").write_text("main\n", encoding="utf-8")
        g("add", "a.txt")
        g("commit", "-q", "-m", "first")
        g("checkout", "-q", "-b", "claude/test")
        (self.repo / "a.txt").write_text("local edit\n", encoding="utf-8")
        self.saved = (update.ROOT, update.PLAY_FOLDER)
        update.ROOT = self.repo

    def tearDown(self):
        update.ROOT, update.PLAY_FOLDER = self.saved
        self.dir.cleanup()

    def test_play_folder_goes_back_to_main(self):
        update.PLAY_FOLDER = str(self.repo)
        update.pull()  # the pull itself fails (no origin); the switch is what counts
        self.assertEqual(update.current_branch(), "main")
        self.assertEqual((self.repo / "a.txt").read_text(encoding="utf-8"), "main\n")
        stash = self.g("stash", "list").stdout.decode()
        self.assertIn("changes left on claude/test", stash)
        self.assertIn("claude/test", self.g("branch").stdout.decode())

    def test_test_copy_stays_on_its_branch(self):
        update.PLAY_FOLDER = str(Path(self.dir.name) / "elsewhere")
        self.assertTrue(update.pull())
        self.assertEqual(update.current_branch(), "claude/test")
        self.assertEqual((self.repo / "a.txt").read_text(encoding="utf-8"), "local edit\n")

    def test_main_flag_switches_any_copy(self):
        update.PLAY_FOLDER = str(Path(self.dir.name) / "elsewhere")
        update.pull(force_main=True)
        self.assertEqual(update.current_branch(), "main")


class NewerSelf(unittest.TestCase):
    """PR 730's game update (2026-12-26) pulled a newer update.py and went on with the old one: four art steps failed."""

    def test_a_pull_that_brings_a_newer_update_py_goes_on_with_it(self):
        import importlib.util
        old = (Path(update.__file__)).read_text(encoding="utf-8")
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp) / "tools" / "update.py"
            file.parent.mkdir()
            file.write_text(old, encoding="utf-8")
            spec = importlib.util.spec_from_file_location("update_before_pull", file)
            running = importlib.util.module_from_spec(spec)
            sys.modules[spec.name] = running
            spec.loader.exec_module(running)
            running.game_running = lambda: False
            running.update = running.build_up_to_date = lambda *a: self.fail("the old update.py went on")
            newer = old.replace('if __name__ == "__main__":', "def update(args):\n    return (41, args.no_pull, args.offline, game_running())\n\n\n"
                                "def build_up_to_date():\n    return None\n\n\nif __name__ == \"__main__\":")

            def pull(force_main=False):
                file.write_text(newer, encoding="utf-8")
                return True

            running.pull = pull
            self.assertEqual(running.main(["--offline"]), (41, True, True, False))
            self.assertFalse(running.LOCK_FILE.exists())

    def test_the_same_update_py_just_goes_on(self):
        self.assertIsNone(update.newer_self())


class ArtCache(unittest.TestCase):
    """A step with cacheDirs keeps what it wrote; the same key later copies it back instead of running."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name) / "repo"
        self.cache = Path(self.tmp.name) / "cache"
        self.root.mkdir()
        self.calls = []
        for name, fake in (("STATE_DIR", Path(self.tmp.name) / "state"), ("save_stamps", lambda stamps: None),
                           ("ROOT", self.root), ("ART_CACHE", self.cache),
                           ("fingerprint", lambda step, *a, **k: step["name"] + "-v1"),
                           ("run_logged", self.fake_run)):
            old = getattr(update, name)
            setattr(update, name, fake)
            self.addCleanup(setattr, update, name, old)

    def fake_run(self, cmd, log, cwd=None):
        self.calls.append(cmd)
        out = self.root / "out" / "hair"
        out.mkdir(parents=True, exist_ok=True)
        (out / "groom.abc").write_text("strands", encoding="utf-8")
        return 0

    def run_once(self):
        steps = [{"name": "hair", "cacheDirs": ["out/hair"], "makes": ["out/hair/groom.abc"],
                  "run": [{"python": ["grow.py"]}]}]
        stamps = {}
        code = update.run_steps(steps, stamps, {"hair": "hair-v1"}, [(steps[0], "run", "first run here")], "", "",
                                [], set())
        return code, stamps

    def test_cached_materials_point_at_this_folder(self):
        f = Path(self.tmp.name) / "materials.json"
        f.write_text('{"a": "C:\\\\Dev\\\\Rim3D-pr631\\\\game/Saved/MakeHuman/x.png", "b": "fur.png"}', encoding="utf-8")
        update.cache_relocate(f, "D:\\Games\\Rim3D")
        self.assertEqual(f.read_text(encoding="utf-8"),
                         '{"a": "D:\\\\Games\\\\Rim3D\\\\game/Saved/MakeHuman/x.png", "b": "fur.png"}')

    def test_second_run_is_copied_from_the_cache(self):
        self.assertEqual(self.run_once()[0], 0)
        self.assertEqual(len(self.calls), 1)
        (self.root / "out" / "hair" / "groom.abc").unlink()  # a fresh copy (the warm test copy) has no output
        code, stamps = self.run_once()
        self.assertEqual(code, 0)
        self.assertEqual(len(self.calls), 1)  # not run again
        self.assertEqual((self.root / "out" / "hair" / "groom.abc").read_text(encoding="utf-8"), "strands")
        self.assertEqual(stamps["hair"]["done"], "hair-v1")

    def test_two_steps_share_a_folder(self):
        # garments-fit and stumps-fit both write into <Base>/Garments: each caches only its own files, a seeded entry
        # never carries the other's, an old entry that does is not copied back over them, and they still run side by side.
        g = self.root / "out" / "Garments"
        for rel, text in (("shirt/shirt.fbx", "shirt"), ("Stump_Arm/Stump_Arm.fbx", "stump")):
            (g / rel).parent.mkdir(parents=True, exist_ok=True)
            (g / rel).write_text(text, encoding="utf-8")
        run = [{"python": ["fit.py"]}]
        garments = {"name": "garments", "cacheDirs": ["out/Garments"], "cacheSkip": ["out/*/Stump_*"], "run": run}
        stumps = {"name": "stumps", "cacheDirs": ["out/Garments/Stump_*"], "run": run}
        bodies = {"name": "bodies", "cacheDirs": ["out"], "cacheSkip": ["out/Garments/*"], "run": run}
        self.assertEqual(sorted(update.cache_listing(garments, self.root)), ["out/Garments/shirt/shirt.fbx"])
        self.assertEqual(sorted(update.cache_listing(stumps, self.root)), ["out/Garments/Stump_Arm/Stump_Arm.fbx"])
        self.assertEqual(update.cache_listing(bodies, self.root), {})
        self.assertEqual(update.step_deps([bodies, garments, stumps]), {"bodies": set(), "garments": set(), "stumps": set()})
        update.cache_store(garments, "k", {}, self.root, self.cache)
        update.cache_store(stumps, "k", {}, self.root, self.cache)
        (g / "Stump_Arm" / "Stump_Arm.fbx").write_text("new stump", encoding="utf-8")
        (g / "shirt" / "shirt.fbx").write_text("new shirt", encoding="utf-8")
        self.assertTrue(update.cache_restore(garments, "k", self.root, self.cache))
        self.assertEqual((g / "shirt" / "shirt.fbx").read_text(encoding="utf-8"), "shirt")
        self.assertEqual((g / "Stump_Arm" / "Stump_Arm.fbx").read_text(encoding="utf-8"), "new stump")
        # an entry stored before cacheSkip existed (it holds the stump too): the stump is not copied back
        update.cache_store(dict(garments, cacheSkip=[]), "old", {}, self.root, self.cache)
        (g / "Stump_Arm" / "Stump_Arm.fbx").write_text("newest stump", encoding="utf-8")
        self.assertTrue(update.cache_restore(garments, "old", self.root, self.cache))
        self.assertEqual((g / "Stump_Arm" / "Stump_Arm.fbx").read_text(encoding="utf-8"), "newest stump")
        # an entry with nothing under one of the step's folders is partial: the step runs instead
        self.assertFalse(update.cache_restore(dict(garments, cacheDirs=["out/Garments", "out/Other"]), "k", self.root,
                                              self.cache))

    def test_key_follows_the_steps_before(self):
        steps = [{"name": "bodies", "run": [{"python": ["b.py"]}]},
                 {"name": "hair", "after": ["bodies"], "raw": ["out/bodies"], "run": [{"python": ["h.py"]}]}]
        k1 = update.cache_key(steps[1], steps)
        update.fingerprint = lambda step, *a, **k: step["name"] + ("-v2" if step["name"] == "bodies" else "-v1")
        self.assertNotEqual(k1, update.cache_key(steps[1], steps))


class QueueAware(unittest.TestCase):
    """update.py run by the PC queue: side-lane jobs wait for the build lane; a main known to fail is refused."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.q = Path(self.tmp.name)
        (self.q / "running").mkdir()
        (self.q / "logs").mkdir()
        self.env = dict(os.environ)
        os.environ["PCQUEUE_DIR"] = str(self.q)
        os.environ["PCQUEUE_JOB"] = "me"
        self.lock = update.LOCK_FILE
        update.LOCK_FILE = self.q / "update.lock"

    def tearDown(self):
        os.environ.clear()
        os.environ.update(self.env)
        update.LOCK_FILE = self.lock
        self.tmp.cleanup()

    def test_side_update_waits_for_build_lane(self):
        import json
        (self.q / "running" / "me.json").write_text(json.dumps({"id": "me", "lane": "side"}))
        (self.q / "running" / "b.json").write_text(json.dumps({"id": "b", "batch": "b-batch"}))
        self.assertEqual(update.build_lane_job(), "b")
        looks = []

        def fake_sleep(s):
            looks.append(s)
            if len(looks) == 3:
                (self.q / "running" / "b.json").unlink()
        old_dir = update.STATE_DIR
        update.STATE_DIR = self.q
        try:
            waited = update.take_lock_after_build_lane(sleep=fake_sleep)
        finally:
            update.STATE_DIR = old_dir
        self.assertEqual(waited, 90)
        self.assertTrue(update.LOCK_FILE.exists())
        update.release_lock()
        self.assertIn("waiting for the PC queue's build lane", (self.q / "logs" / "me.log").read_text())

    def test_main_known_bad(self):
        import json
        self.assertIsNone(update.main_known_bad())
        (self.q / "main-health.json").write_text(json.dumps({"last": {"sha": "a" * 40, "ok": True}}))
        self.assertIsNone(update.main_known_bad())


class NightPause(unittest.TestCase):
    """The PC queue's night pause: only queue jobs (PCQUEUE_PAUSE_AT set) pause, and only inside the window."""

    def setUp(self):
        self.old = {k: os.environ.get(k) for k in ("PCQUEUE_PAUSE_AT", "PCQUEUE_RESUME_AT")}

    def tearDown(self):
        for k, v in self.old.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v

    def at(self, hh, mm):
        import time
        return time.struct_time((2026, 12, 18, hh, mm, 0, 4, 352, 0))

    def test_window(self):
        os.environ.pop("PCQUEUE_PAUSE_AT", None)
        self.assertFalse(update.pause_due(self.at(23, 0)))  # update-and-play: never pauses
        os.environ.update(PCQUEUE_PAUSE_AT="22:45", PCQUEUE_RESUME_AT="09:00")
        self.assertFalse(update.pause_due(self.at(22, 44)))
        self.assertTrue(update.pause_due(self.at(22, 45)))
        self.assertTrue(update.pause_due(self.at(3, 0)))
        self.assertFalse(update.pause_due(self.at(9, 0)))
        self.assertEqual(update.PAUSE_EXIT, 75)


class RunsSideBySide(unittest.TestCase):
    """A step's runs side by side ("runsSideBySide": hair-grow's two bases) when RAM has room, else one by one."""

    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.free = 64.0
        for name, value in (("STATE_DIR", Path(self.dir.name)), ("STAMPS_FILE", Path(self.dir.name) / "stamps.json"),
                            ("fingerprint", lambda step, *a, **k: step["name"] + "-fp"),
                            ("free_ram_gb", lambda: self.free), ("run_logged", self.fake_run)):
            old = getattr(update, name)
            setattr(update, name, value)
            self.addCleanup(setattr, update, name, old)
        self.env = os.environ.pop("RIM3D_SIDE_BY_SIDE", None)
        self.addCleanup(lambda: os.environ.update({"RIM3D_SIDE_BY_SIDE": self.env}) if self.env else
                        os.environ.pop("RIM3D_SIDE_BY_SIDE", None))
        self.lock = __import__("threading").Lock()
        self.live, self.top, self.fail = 0, 0, set()

    def fake_run(self, cmd, log, cwd=None):
        with self.lock:
            self.live += 1
            self.top = max(self.top, self.live)
        __import__("time").sleep(0.3)
        with self.lock:
            self.live -= 1
        return 1 if Path(log).stem in self.fail else 0

    def run_hair(self):
        step = {"name": "hair", "runsSideBySide": True, "run": [{"blender": ["f"]}, {"blender": ["m"]}]}
        stamps = {}
        code = update.run_steps([step], stamps, {}, [(step, "run", "first run here")], "", "", [], set(), 4)
        return code, stamps

    def test_side_by_side_with_room(self):
        self.assertEqual(self.run_hair()[0], 0)
        self.assertEqual(self.top, 2)

    def test_one_by_one_when_ram_is_low_or_switched_off(self):
        self.free = update.RAM_RESERVE_GB + 2 * update.SIDE_BY_SIDE_GB - 0.5
        self.assertEqual(self.run_hair()[0], 0)
        self.assertEqual(self.top, 1)
        self.free = 64.0
        os.environ["RIM3D_SIDE_BY_SIDE"] = "off"
        self.assertEqual(self.run_hair()[0], 0)
        self.assertEqual(self.top, 1)

    def test_a_failed_run_fails_the_step(self):
        self.fail = {"hair-2"}
        code, stamps = self.run_hair()
        self.assertNotEqual(code, 0)
        self.assertNotIn("done", stamps.get("hair", {}))
        self.assertEqual(self.top, 2)

    def test_hair_grow_runs_its_bases_side_by_side(self):
        hair = next(s for s in update.load_steps() if s["name"] == "hair-grow")
        self.assertTrue(hair.get("runsSideBySide"))
        self.assertEqual(len(hair["run"]), 2)
