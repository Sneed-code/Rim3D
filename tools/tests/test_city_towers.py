"""The office and mega towers of the Lanterns (docs/design/city-layers.md): signs hang before the front, never in it, and offices stand behind real glass."""
import json
import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]


class CityTowers(unittest.TestCase):
    def setUp(self):
        self.pieces = json.loads((ROOT / "data/city/district_pieces.json").read_text())["pieces"]
        rules = json.loads((ROOT / "data/city/districts.json").read_text())
        self.towers = {k: b for k, b in rules["buildings"].items() if b.get("oneFront")}

    def test_signs_hang_before_the_front(self):
        for name, tower in self.towers.items():
            for i, ring in enumerate(tower["rings"][2:], 2):   # street and lobby have deep shop fronts with their own rule (CityDistrictTidy)
                far = max(-self.pieces[f]["box"][1] for f in [*ring["faces"], *ring.get("seams", [])])
                for sign in ring.get("signs", []):
                    if sign.get("top"):   # letters on the ledge above, set back from its edge
                        continue
                    self.assertGreaterEqual(sign["out"] + .02, far, "%s, ring %d: %s hangs in the wall" % (name, i, sign["what"]))

    def test_offices_are_behind_the_glass(self):
        for name in ("NC_CorpFlush", "NC_CorpMullion", "NC_CorpBand", "NC_CorpTwin", "NC_CorpPleat", "NC_CorpBrace", "NC_CorpBraceB", "NC_MegaGlass", "NC_MegaSlots"):
            self.assertIn("OFFICE", self.pieces[name]["slots"], name)

    def test_every_surface_of_a_piece_is_in_the_table(self):
        """A kind of material that export_kit.material_table does not listen for would be grey in the game, without a word."""
        table = json.loads((ROOT / "data/city/district_materials.json").read_text())
        own = [n for n, r in table.items() if isinstance(r, dict) and r["kind"] in ("road", "office_window")]
        self.assertEqual(sorted(own), ["ASPHALT", "OFFICE", "ROADPAINT"])
        lost = {s for n, p in self.pieces.items() if n.startswith(("NC_", "AV_")) for s in p["slots"]} - set(table) - {"FINISH"}
        self.assertFalse(lost)


if __name__ == "__main__":
    unittest.main()
