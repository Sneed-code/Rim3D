"""Tests for tools/pack_files.py: files a branch needs that aren't on the PC."""

import hashlib
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import pack_files  # noqa: E402


class PackFilesTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.codex = self.root / "Codex"

    def put(self, rel, text="x"):
        f = self.root / rel
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text(text)

    def test_models(self):
        for f in ("A/A.glb", "Set/Set.glb", "Fx/T_Fx_Flipbook.png", "Old/Old.glb"):
            self.put("Codex/" + f)
        prep = {"A": dict(kind="gun"), "Tool": {"kind": "item", "from": "Set"}, "Fx": dict(kind="fx"), "Gone": dict(kind="item"),
                "Boom": dict(kind="fx"), "Old": dict(kind="item", file="Old_New.glb")}
        self.assertEqual([n for n, _ in pack_files.models(prep, self.codex)], ["Boom", "Gone", "Old"])

    def test_raw_folders(self):
        self.put("Codex/Here/a.glb")
        self.put("assets/raw/kin/a.png")
        (self.root / "assets/raw/empty").mkdir()
        steps = [dict(name="a", raw=["{codex}/Here", "{codex}/Gone", "{codex}", "assets/raw/kin", "assets/raw/empty"]),
                 dict(name="b", makes=["assets/raw/birds/b.glb"]), dict(name="c", raw=["assets/raw/birds", "assets/raw/codex/B"]),
                 dict(name="d", run=[dict(commandlet="D", args=["-maps={codex}/Maps", "-nullrhi"])])]
        self.assertEqual(pack_files.rawFolders(steps, self.root, self.codex), [("a", "{codex}/Gone"), ("a", "assets/raw/empty"),
                                                                             ("d", "{codex}/Maps")])

    def test_sums(self):
        self.put("p/a.bin", "a")
        self.put("p/b c.bin", "old")
        good = hashlib.sha256(b"a").hexdigest()
        self.put("l.sums", f"{good}  ./a.bin\n{good}  ./b c.bin\n{good}  ./d.bin\n")
        self.assertEqual([w for _, w in pack_files.sums(self.root / "l.sums", self.root / "p")], ["another version", "not there"])


if __name__ == "__main__":
    unittest.main()
