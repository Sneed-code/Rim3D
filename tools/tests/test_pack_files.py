"""Tests for tools/pack_files.py: files a branch needs that aren't on the PC."""

import hashlib
import json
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
        given = "9\tassets/raw/codex/Gone/Gone_Game.fbx\ttools\n"  # its finished files are handed over instead
        self.assertEqual([n for n, _ in pack_files.models(prep, self.codex, given)], ["Boom", "Old"])

    def test_presets(self):
        words = {pack_files.PRESETS: {"pieces"}}
        self.assertEqual(pack_files.presets("FT_Bed/FT_Bed.glb", self.codex, words), [])  # no such folder at all
        self.put("Codex/_presets/FT_Base/pieces/FT_Bed.glb")
        self.assertEqual(pack_files.presets("FT_Bed/FT_Bed.glb", self.codex, words), [pack_files.PRESETS])
        self.assertEqual(pack_files.presets("FT_Bed/FT_Bed.glb", self.codex, {}), [])  # an older branch without that step
        self.assertEqual(pack_files.presets("FT_Gone/FT_Gone.glb", self.codex, words), [])

    def test_bare_sheets(self):
        def glb(name, doc):
            head = json.dumps(doc).encode()
            f = self.codex / name / f"{name}.glb"
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_bytes(b"glTF" + bytes(8) + len(head).to_bytes(4, "little") + b"JSON" + head)
        glb("Wall", {"materials": [{"name": "TN_Mud.001"}, {"name": "TN_Bark", "pbrMetallicRoughness": {"baseColorFactor": [0.8, 0.8, 0.8, 1]}},
                                   {"name": "TN_Lamp", "emissiveFactor": [1, 1, 1]}, {"name": "TN_Red", "pbrMetallicRoughness": {"baseColorFactor": [1, 0, 0, 1]}}]})
        glb("Own", {"materials": [{"name": "TN_Own", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}, {"name": "TN_Mud"}], "images": [{}]})
        glb("First", {"materials": [{"name": "TN_Tile", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}], "images": [{}]})
        glb("Second", {"materials": [{"name": "TN_Tile"}]})
        prep = {"Wall": {"sharedSlots": "TN"}, "First": {"sharedSlots": "TN"}, "Second": {"sharedSlots": "TN"}, "Own": {"sharedSlots": "TN"}, "Gone": {"sharedSlots": "TN"}, "Single": {}}
        self.put("Codex/TN/T_TN_Mud_BaseColor.png")
        self.assertEqual(pack_files.bareSheets(prep, self.codex), [("Wall", "TN/T_TN_Bark_BaseColor.png")])

    def test_raw_folders(self):
        self.put("Codex/Here/a.glb")
        self.put("assets/raw/kin/a.png")
        (self.root / "assets/raw/empty").mkdir()
        steps = [dict(name="a", raw=["{codex}/Here", "{codex}/Gone", "{codex}", "assets/raw/kin", "assets/raw/empty"]),
                 dict(name="b", makes=["assets/raw/birds/b.glb"]), dict(name="c", raw=["assets/raw/birds", "assets/raw/codex/B"]),
                 dict(name="own", cacheDirs=["assets/raw/cave"], run=[dict(blender=["assets/raw/cave/scans"])]),  # it fetches those itself
                 dict(name="d", run=[dict(commandlet="D", args=["-maps={codex}/Maps", "-nullrhi"])])]
        self.assertEqual(pack_files.rawFolders(steps, self.root, self.codex), [("a", "{codex}/Gone"), ("a", "assets/raw/empty"),
                                                                             ("d", "{codex}/Maps")])

    def test_named_files(self):
        self.put("assets/raw/pets/a.glb")
        steps = [dict(name="pets", inputs=["rigs.json", "x.py"], makes=["assets/raw/clean"]), dict(name="b", inputs=["b.json"])]
        text = {"rigs.json": '{"a": "assets/raw/pets/a.glb", "z": "assets/raw/pets/d.zip!In/A.glb", "out": "assets/raw/clean/a.glb", "t": "assets/raw/pets"}'}
        self.assertEqual(pack_files.namedFiles(steps, self.root, text.get), [("pets", "assets/raw/pets/d.zip")])

    def test_sums(self):
        self.put("p/a.bin", "a")
        self.put("p/b c.bin", "old")
        good = hashlib.sha256(b"a").hexdigest()
        self.put("l.sums", f"{good}  ./a.bin\n{good}  ./b c.bin\n{good}  ./d.bin\n")
        self.assertEqual([w for _, w in pack_files.sums(self.root / "l.sums", self.root / "p")], ["another version", "not there"])

    def test_listed(self):
        for f in ("Codex/A/A.glb", "Codex/Megascans/rock/set1/x_abc_4k.fbx", "copy/assets/raw/kin/k.glb", "play/game/Saved/Mocap/W/W.fbx",
                  "play/assets/raw/only_play.glb"):
            self.put(f, "12345")
        text = "\n".join(["# a comment", "5\t{codex}/A/A.glb\tp", "4\t{codex}/A/A.glb\told", "-\t{codex}/Megascans/*/*/*_abc_*.fbx\tm",
                          "-\t{codex}/Megascans/*/*/*_zzz_*.fbx\tgone", "5\tassets/raw/kin/k.glb\tp", "5\tgame/Saved/Mocap/W/W.fbx\tp",
                          "5\tassets/raw/only_play.glb\tplay"])
        bad = pack_files.listed(text, self.codex, [self.root / "copy", self.root / "play"])
        self.assertEqual([p for _, _, p in bad], ["old", "gone", "play"])

    def test_district(self):
        self.assertEqual(pack_files.district('{"files": {"kit/A.glb": [7, "sha"]}}'), "7\t{codex}/CityDistrict/kit/A.glb\tcity district pack\n")


if __name__ == "__main__":
    unittest.main()
