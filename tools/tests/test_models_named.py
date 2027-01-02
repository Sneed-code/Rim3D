"""Every animal and every door of data/defs/Things has a model on an art list, and every model an animal names is on it too.

PR 730's second test (2026-12-25): five town doors and an animal stood there undrawn. A def without a model is found here, a model file that
isn't on the PC by tools/pack_files.py, a model that can't be made by the art step itself (tools/codex_prep.py stops)."""

import glob
import json
import os
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
# Drawn by the game's own code from a kit, not from a model of their own.
DRAWN_BY_CODE = {"GlassDoor", "GlassDoubleDoor", "SS_DeckDoor", "IS_DeckDoor"}


def load():
    things = {}
    for f in sorted((ROOT / "data/defs/Things").glob("*.json")):
        d = json.loads(f.read_text(encoding="utf-8"))
        for t in d if isinstance(d, list) else [d]:
            things[t["defName"]] = t
    return things


def resolved(things, name, key):
    while name in things:
        if key in things[name]:
            return things[name][key]
        name = things[name].get("parent")
    return None


class ModelsNamedTest(unittest.TestCase):
    def setUp(self):
        self.things = load()
        self.real = [n for n, t in self.things.items() if not t.get("abstract")]

    def test_animals(self):
        art = json.loads((ROOT / "assets/animal_art.json").read_text(encoding="utf-8"))
        drawn = {d["def"]: d for d in art["defs"]}
        animals = [n for n in self.real if resolved(self.things, n, "category") == "Pawn" and n != "Human"]
        self.assertGreater(len(animals), 50)
        self.assertEqual([n for n in animals if n not in drawn], [], "animals without a model in assets/animal_art.json")
        have = set(art["models"]) | {i["model"] for i in art["imports"]}
        self.assertEqual([m for d in drawn.values() for m in (d.get("model"), d.get("femaleModel")) if m and m not in have], [],
                         "models that animals name and nothing imports")

    def test_codex_animals_are_made(self):
        """A creature under assets/raw/codex/ is made there by the art step codex-models, so it stands in its list too (Clatter, 12-26)."""
        art = json.loads((ROOT / "assets/animal_art.json").read_text(encoding="utf-8"))
        prep = json.loads((ROOT / "assets/codex_art.json").read_text(encoding="utf-8"))["prep"]
        files = [i["file"].split("/") for i in art["imports"] if i.get("file", "").startswith("assets/raw/codex/")]
        self.assertGreater(len(files), 5)
        self.assertEqual([p[3] for p in files if p[3] not in prep], [], "creatures that assets/codex_art.json never makes")

    def test_doors(self):
        lists = "".join(f.read_text(encoding="utf-8") for f in sorted((ROOT / "assets").glob("*.json")))
        doors = [n for n in self.real if resolved(self.things, n, "thingClass") == "Building_Door" and n not in DRAWN_BY_CODE]
        self.assertGreater(len(doors), 10)
        self.assertEqual([n for n in doors if f'"{(self.things[n].get("building") or {}).get("sameShapeAs", n)}"' not in lists], [], "doors without a model on an art list")

    def test_glass_is_never_nanite(self):
        """Nanite draws no glass: a kit piece with see-through parts must be off it. A merge had put the hospital's and hangar's 32 on it (12-31)."""
        art = {b.get("def"): b["art"] for b in json.loads((ROOT / "assets/codex_art.json").read_text(encoding="utf-8"))["buildings"]}
        glass = set()
        for f in sorted((ROOT / "tools/presets/pieces").glob("*.json")):
            stack = [json.loads(f.read_text(encoding="utf-8"))]
            while stack:
                o = stack.pop()
                if isinstance(o, dict):
                    glass |= {k for k, v in o.items() if isinstance(v, dict) and (v.get("seeThrough") or "FT_Glass" in (v.get("materials") or []))}
                    if o.get("name") and o.get("seeThrough"):
                        glass.add(o["name"])
                    stack += o.values()
                elif isinstance(o, list):
                    stack += o
        self.assertGreater(len(glass & set(art)), 40)
        self.assertEqual(sorted(n for n in glass & set(art) if art[n].get("nanite")), [], "see-through pieces that Nanite would draw solid")

    def test_every_preset_piece_is_on_the_pcs_list(self):
        """The hospital's second outside (84 models) kept the first one's sizes and names in assets/pc_files.txt: the PC would have
        called the old files right and then stopped at a model that isn't there."""
        with open(os.path.join(ROOT, "assets", "pc_files.txt"), encoding="utf-8") as f:
            listed = {line.split("\t")[1].rsplit("/", 1)[-1] for line in f if line.count("\t") == 2}
        for path in sorted(glob.glob(os.path.join(ROOT, "tools", "presets", "pieces", "*.json"))):
            if os.path.basename(path).startswith("FT_"):
                continue  # Astra's batches in Rim3D_Codex/_presets, on the PC since 12-15, all 198 seen there one by one on 12-31
            with open(path, encoding="utf-8") as f:
                rows = json.load(f)
            rows = rows.get("pieces", rows) if isinstance(rows, dict) else rows
            names = [r["name"] for r in rows] if isinstance(rows, list) else list(rows)
            self.assertEqual([n for n in names if n + ".glb" not in listed], [], os.path.basename(path))


if __name__ == "__main__":
    unittest.main()
