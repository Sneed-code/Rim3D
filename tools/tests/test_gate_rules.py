"""Tests for tools/gate_rules.py: every rule is really held, an answer covers only the lines it was given for, and a proof is looked at."""

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import gate_rules  # noqa: E402

HUB = 'if (TestName == TEXT("walls"))\n{\n}\nelse if (TestName == TEXT("hud"))\n{\n}\n'
ART = json.dumps({"steps": [{"name": "codex-models", "cacheSkipFrom": [], "run": []}]})


class GateRulesTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.addCleanup(os.chdir, os.getcwd())
        self.root = Path(tmp.name)
        os.chdir(self.root)
        self.git("init", "-q", "-b", "main")
        self.main = self.put({"game/Source/Rim3D/SmokeTest.cpp": HUB, "tools/art_steps.json": ART, "CLAUDE.md": "x\n",
                              "tools/prline/backlog.py": "VERSION = 3\n", "game/Source/Rim3D/Old.cpp": "void UOld::Tick()\n{\n\tint A = 1;\n\n\n\n\tint B = 2;\n}\n",
                              "data/defs/Things/A.json": '[{"defName": "Sheep", "hp": 1}]'})
        self.git("update-ref", "refs/remotes/origin/main", self.main)
        self.git("checkout", "-q", "-b", "claude/project-thread-mks6fz-x")
        self.put({"docs/status/mks6fz-x.md": "**Smokes to add by hand:** `walls hud`.\n"})

    def git(self, *a):
        return subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com", *a], check=True, capture_output=True, text=True).stdout.strip()

    def put(self, files):
        for path, text in files.items():
            Path(path).parent.mkdir(parents=True, exist_ok=True)
            Path(path).write_text(text)
        self.git("add", "-A")
        self.git("commit", "-q", "--allow-empty", "-m", "x")
        return self.git("rev-parse", "HEAD")

    def gate(self, fetch=lambda path: None):
        return gate_rules.Gate("origin/main", "claude/project-thread-mks6fz-x", fetch=fetch)

    def test_the_table_promises_only_what_is_there(self):
        self.assertEqual(gate_rules.brokenTable(lambda p: (ROOT / p).read_text(encoding="utf-8", errors="replace") if (ROOT / p).exists() else ""), [])
        self.assertTrue(gate_rules.brokenTable(lambda p: ""))
        names = [r[0] for r in gate_rules.RULES]
        self.assertEqual(len(names), len(set(names)))
        self.assertEqual(set(self.gate().asks()), {r[0] for r in gate_rules.RULES if r[2] == "answer"})

    def test_an_answer_covers_only_the_lines_it_was_given_for(self):
        fix = self.put({"game/Source/Rim3D/SmokeTestNew.cpp": "\tconst double T = FPlatformTime::Seconds();\n"})

        def clock():
            return next(f for r, f, _ in self.gate().answers() if r == "clock")
        self.assertIn("no answer", clock())
        want = gate_rules.digest(self.gate().asks()["clock"])

        def answer(**kw):
            a = dict(digest=want, answer="It only writes the time to the log, nothing is judged by it.", proof=f"commit:{fix[:9]}")
            self.put({"docs/gate/mks6fz-x.json": json.dumps({"clock": {**a, **kw}})})
            return clock()
        self.assertEqual(answer(), "")
        self.assertIn("must say", answer(answer="ok"))
        self.assertIn("isn't in this pack", answer(proof=f"commit:{self.main[:9]}"))
        self.assertIn("isn't in this pack", answer(proof="commit:0123456789"))
        self.assertIn("a proof is", answer(proof="I looked"))
        self.assertEqual(answer(), "")
        self.put({"game/Source/Rim3D/SmokeTestNew.cpp": "\tconst double T = FPlatformTime::Seconds();\n\tconst double U = FPlatformTime::Seconds();\n"})
        self.assertIn("other lines", clock())

    def test_a_compile_log_counts_only_for_this_code(self):
        sha = self.put({"game/Source/Rim3D/Old.cpp": "// new\n"})

        def compiled(proof):
            gate = self.gate()
            self.put({"docs/gate/mks6fz-x.json": json.dumps({"compiled": dict(digest=gate_rules.digest(gate.asks()["compiled"]), proof=proof,
                                                                             answer="Compiled in the spare copy on the PC, log attached.")})})
            return next(f for r, f, _ in self.gate().answers() if r == "compiled")
        self.assertIn("needs a log", compiled(f"commit:{sha}"))
        self.assertIn("no log", compiled("log:docs/gate/logs/none.txt"))
        self.put({"docs/gate/logs/c.txt": f"commit {sha}\nResult: Failed\n"})
        self.assertIn("doesn't say", compiled("log:docs/gate/logs/c.txt"))
        self.put({"docs/gate/logs/c.txt": f"commit {sha}\nResult: Succeeded\n"})
        self.assertEqual(compiled("log:docs/gate/logs/c.txt"), "")
        self.put({"game/Source/Rim3D/Old.cpp": "// newer\n"})
        self.assertIn("no commit where", compiled("log:docs/gate/logs/c.txt"))

    def test_the_online_run_must_be_for_this_code(self):
        sha = self.put({"game/Source/Rim3D/Old.cpp": "// new\n"})

        def runs(*shas):
            return self.gate(lambda path: {"workflow_runs": [{"head_sha": s} for s in shas]}).check_online_run()
        self.assertEqual(runs(sha), [])
        self.assertTrue(runs(self.main) and runs())
        self.assertIn("didn't answer", self.gate().check_online_run()[0])
        self.put({"docs/gate/mks6fz-x.json": "{}"})
        self.assertEqual(runs(sha), [])  # only notes since
        self.put({"tools/x.py": "1\n"})
        self.assertTrue(runs(sha))

    def test_on_a_pr_the_run_is_its_own_and_a_fix_needs_no_new_compile(self):
        old = self.put({"game/Source/Rim3D/Old.cpp": "// new\n"})
        self.put({"docs/gate/logs/c.txt": f"commit {old}\nResult: Succeeded\n"})
        self.put({"game/Source/Rim3D/Old.cpp": "// the fix\n"})

        def gate(body, who="OWNER"):
            said = [{"body": body, "author_association": who}]
            return gate_rules.Gate("origin/main", "claude/project-thread-mks6fz-x", pr=7, fetch=lambda path: said if path.startswith("issues/7/") else None)
        failed = f"**PC test failed** ({old[:8]}): walls"
        self.assertEqual(gate(failed).check_online_run(), [])
        self.assertEqual(gate(failed).proofFault("compiled", "log:docs/gate/logs/c.txt"), "")
        for other in (gate("a comment"), gate(failed, "NONE"), gate("**PC test failed** (0123456789): x"), self.gate()):
            self.assertIn("no commit where", other.proofFault("compiled", "log:docs/gate/logs/c.txt"))

    def test_a_merge_both_sides_and_a_dropped_line(self):
        def body(a, b):
            return f"void UOld::Tick()\n{{\n\tint A = {a};\n\n\n\n\tint B = {b};\n}}\n"
        self.git("checkout", "-q", "-b", "side", "origin/main")
        self.put({"game/Source/Rim3D/Old.cpp": body(1, "TheOtherSideHasThisLongCall(2)")})
        self.git("checkout", "-q", "claude/project-thread-mks6fz-x")
        self.put({"game/Source/Rim3D/Old.cpp": body(5, 2)})
        self.git("merge", "-q", "--no-ff", "--no-edit", "side")
        asks = self.gate().asks()
        self.assertEqual((asks["both-sides"], asks["lost-lines"]), (["game/Source/Rim3D/Old.cpp: UOld::Tick"], []))
        self.git("reset", "-q", "--hard", "HEAD^1")
        self.git("merge", "-q", "-s", "ours", "--no-edit", "side")
        self.assertEqual(self.gate().asks()["lost-lines"], ["game/Source/Rim3D/Old.cpp: int B = TheOtherSideHasThisLongCall(2);"])

    def test_the_checks_find_their_fault(self):
        gate = self.gate()
        quiet = ("on_main", "bodies", "filled_texture", "cache_list", "loose_commandlet", "unlit", "closing", "panel_drawn", "note", "note_names", "line_file", "quiet")
        self.assertEqual({n: f for n in quiet if (f := getattr(gate, "check_" + n)())}, {})
        self.put({
            "game/Source/Rim3D/Map.h": "class UMap\n{\npublic:\n\tvoid Deinitialize() override;\n\tvoid Draw(int A);\nprivate:\n\tbool bBuilt = false;\n};\n",
            "game/Source/Rim3D/Map.cpp": "void UMap::Deinitialize()\n{\n\tChunks.Empty();\n}\nvoid UMap::Panel()\n{\n\tImGui::Begin(\"x\");\n}\n",
            "game/Source/Rim3DEditor/FogArtCommandlet.cpp": "void F()\n{\n\tif (A)\n\t{\n\t}\n\tT->UpdateSourceFromFunction(X);\n\tT->SRGB = false;\n}\n",
            "tools/fog_prep.py": "import_scene.gltf('a.glb')\n", "tools/run.ps1": "Start-Process notepad\nStart-Process x -WindowStyle Hidden\n",
            "tools/art_steps.json": json.dumps({"steps": [{"name": "codex-models", "run": []}, {"name": "n", "run": [{"blender": ["tools/codex_prep.py", "-List=assets/n.json"]}]}]}),
            "assets/n.json": "[]", "tools/prline/backlog.py": "VERSION = 3\n# mine\n", "STATUS.md": "x", "CLAUDE.md": "x\n" * 150,
            "docs/status/mks6fz-x.md": "**Smokes to add by hand:** `walls sites`.\n"})
        self.git("update-ref", "refs/remotes/origin/main", self.git("commit-tree", "-m", "y", "-p", self.main, f"{self.main}^{{tree}}"))
        gate = self.gate()
        self.assertEqual({n: len(getattr(gate, "check_" + n)()) for n in quiet}, {**dict.fromkeys(quiet, 1), "note": 2})

    def test_number_changes_name_their_tests(self):
        self.put({"data/defs/Things/A.json": '[{"defName": "Sheep", "hp": 2}]', "game/Source/Rim3D/SmokeTestAnimals.cpp": 'Spawn("Sheep");\n'})
        self.assertEqual(self.gate().asks()["old-rule"], ["Sheep (hp): Animals"])

    def test_the_notes_line_names_the_smokes(self):
        self.assertEqual(self.gate().notedSmokes(), ["walls", "hud"])
        self.put({"docs/status/mks6fz-x.md": '- Smokes by hand: `animals "battle -BattleMinutes=1"`.\n'})
        self.assertEqual(self.gate().notedSmokes(), ["animals", "battle -BattleMinutes=1"])
        self.put({"docs/status/mks6fz-x.md": "Smokes to add by hand: `none`\n"})
        self.assertEqual(self.gate().notedSmokes(), [])
        self.put({"docs/status/mks6fz-x.md": "nothing\n"})
        self.assertIsNone(self.gate().notedSmokes())

    def test_the_verdict(self):
        said = []
        self.assertGreater(gate_rules.check("origin/main", "claude/project-thread-mks6fz-x", fetch=lambda p: None, say=said.append), 0)
        self.assertIn("NO PR YET", said[-1])


if __name__ == "__main__":
    unittest.main()
