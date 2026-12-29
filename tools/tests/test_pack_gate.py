"""Tests for tools/pack_gate.py: the lines a pack adds that want a look before its PC slot."""

import json
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import pack_gate  # noqa: E402


class PackGateTest(unittest.TestCase):
    def test_looks(self):
        rows = {"game/Source/Rim3D/A.h": [(4, "\tUPROPERTY()"), (5, "\tUTexture2D* Kept = nullptr;"), (9, "\tUTexture2D* Loose = nullptr;"),
                                          (12, "\tUStaticMesh* Piece(const FString& Name);")],
                "game/Source/Rim3D/SmokeTestA.cpp": [(3, "\tif (FPlatformTime::Seconds() > 2.0)")],
                "tools/a.py": [(1, 'P = "C:' + '\\\\Dev"')]}
        self.assertEqual([(p, at) for _, p, at, _ in pack_gate.looks(rows)],
                         [("game/Source/Rim3D/A.h", 9), ("game/Source/Rim3D/SmokeTestA.cpp", 3), ("tools/a.py", 1)])

    def test_changed_defs(self):
        old = '[{"defName": "Gun", "stats": {"range": 5}, "label": "gun"}, {"defName": "Same"}, {"defName": "Gone"}]'
        new = '[{"defName": "Gun", "stats": {"range": 6}, "label": "gun"}, {"defName": "Same"}, {"defName": "New"}]'
        self.assertEqual(pack_gate.changedDefs(old, new), {"Gun": ["stats.range"]})

    def test_longest_else_if(self):
        self.assertEqual(pack_gate.longestElseIf("if (a) { if (b) {} else if (c) {} } else if (d) {} else if (e) {} if (f) {}"), 3)

    def test_a_missing_fix_for_a_known_fail(self):
        fixes = [{"lesson": 29, "file": "a.ini", "has": "Updates=0"}, {"lesson": 39, "file": "s.cpp", "if": "joined", "has": "open land"}]
        self.assertEqual(pack_gate.missingFixes(fixes, {"a.ini": "Updates=0", "s.cpp": "no such world"}.get), [])
        self.assertEqual(pack_gate.missingFixes(fixes, {"a.ini": "", "s.cpp": "joined"}.get), fixes)

    def test_a_pass_from_before_the_new_models_does_not_count(self):
        """737, 2026-12-29: gunrange had passed with the old guns; the pack brought 26 new ones."""
        files = ["assets/guns.json", "docs/x.md"]
        for when, stale in (("2026-12-26 730", 1), ("2026-12-28 playtest trial", 1), ("2026-12-29 progress trial", 0)):
            record = {"passed": {"gunrange": when, "load": "2026-12-26 730"}}
            self.assertEqual(len(pack_gate.staleSmokes(["gunrange", "load"], record, files, "progress")), stale)
            self.assertEqual(pack_gate.staleSmokes(["gunrange"], record, ["docs/x.md"], "progress"), [])

    def test_a_smoke_that_never_passed_on_main_stops_the_pack(self):
        """733, 2026-12-26: `idle` (never passed) and `carry` (not since 12-18) were asked for as extras."""
        record = {"since": "2026-12-26", "passed": {"load": "2026-12-26 733", "sky": "2026-12-19 639", "carry": "2026-12-26 730"},
                  "failed": {"idle": "feet slide", "carry": "backs"}, "new": {"cyclone": "14 of 28 walls fall"}}
        main = {"load", "sky", "idle", "carry", "panels"}
        self.assertEqual(pack_gate.unprovenSmokes(["load", "cyclone"], record, main), [])
        self.assertEqual([n for n, _ in pack_gate.unprovenSmokes(["load", "idle", "carry", "sky", "panels", "pool"], record, main)],
                         ["idle", "carry", "sky", "panels", "pool"])
        with open(os.path.join(os.path.dirname(__file__), "..", "smoke_passes.json"), encoding="utf-8") as f:
            self.assertLessEqual({"since", "passed", "failed", "new"}, json.load(f).keys())

    def test_the_list_fits_this_branch(self):
        root = os.path.join(os.path.dirname(__file__), "..", "..")
        with open(os.path.join(root, "tools", "known_fixes.json"), encoding="utf-8") as f:
            fixes = json.load(f)

        def read(path):
            with open(os.path.join(root, path), encoding="utf-8") as f:
                return f.read()
        self.assertEqual(pack_gate.missingFixes(fixes, read), [])


if __name__ == "__main__":
    unittest.main()
