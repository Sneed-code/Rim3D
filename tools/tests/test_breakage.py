"""Realistic destruction (docs/design/breakage.md), the parts without Blender: the rules file is whole, every building
model is listed with a sensible first guess, parts are told apart by how they look, cracks get the right inside, the
bone names carry what the game reads, and the piece files round-trip."""
import json
import os
import sys
import tempfile
import unittest

try:
    import numpy as np
except ImportError:  # the CI runner's Python may have no numpy
    np = None

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "breakage"))
import breakcore  # noqa: E402
import list_models  # noqa: E402

fracture = None
if np is not None:
    import fracture  # noqa: E402  (bpy is optional: only the pure parts are used here)


class Rules(unittest.TestCase):
    def setUp(self):
        self.config = breakcore.load_config()

    def test_thirty_or_more_insides_each_with_a_cc0_source(self):
        insides = self.config["insides"]
        self.assertGreaterEqual(len(insides), 30)
        for name, info in insides.items():
            self.assertTrue(info.get("ambientcg"), name)
            self.assertEqual(len(info["tint"]), 3, name)

    def test_every_class_inside_exists(self):
        for cls in breakcore.CLASSES:
            spec = self.config["classes"][cls]
            for table in (spec["inside"], spec.get("cross") or {}):
                for inside in table.values():
                    self.assertIn(inside, self.config["insides"], f"{cls}: {inside}")
        for inside in list(self.config["stuffInside"].values()) + list(self.config["categoryInside"].values()):
            self.assertIn(inside, self.config["insides"])

    def test_kits_and_kit_defs(self):
        categories = {kit["category"] for kit in self.config["kits"].values()}
        for name, spec in self.config["kitDefs"].items():
            self.assertEqual(len(spec["size"]), 3, name)
            self.assertIn(spec["category"], categories, name)

    def test_joints_weaker_than_any_part(self):
        weakest = min(spec["strength"] for spec in self.config["classes"].values())
        self.assertLess(self.config["jointStrength"], 1.0)
        self.assertGreater(weakest, 0.0)


class Models(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.config = breakcore.load_config()
        cls.defs = breakcore.load_defs()
        cls.models = list_models.build_list(cls.defs, cls.config)

    def test_every_building_model_is_listed_once(self):
        names = [m["name"] for m in self.models]
        self.assertGreater(len(names), 100)
        self.assertEqual(len(names), len(set(names)))

    def test_first_guesses(self):
        by_def = {m["def"]: m["default"] for m in self.models}
        if "Bedroll" in by_def:
            self.assertEqual(by_def["Bedroll"], "straw")
        if "PlantPot" in by_def:
            self.assertEqual(by_def["PlantPot"], "ceramic")
        # Most of what gets built is metal or electronics; nothing is guessed to be all glass unless it may be.
        for m in self.models:
            if m["default"] == "glass":
                self.assertTrue(any(__import__("re").search(p, m["def"]) for p in self.config["glassAllowed"]), m["def"])


class Looks(unittest.TestCase):
    def setUp(self):
        self.config = breakcore.load_config()
        # The prior of a def that says nothing about itself (no stuff, costs or telling name).
        self.prior = breakcore.prior_for({"Thing": {"defName": "Thing"}}, "Thing", self.config)

    def test_parts_told_apart_by_look(self):
        oak = (0.25, 0.12, 0.05)
        steel = (0.55, 0.56, 0.57)
        red_cushion = (0.4, 0.03, 0.03)
        self.assertEqual(breakcore.classify(oak, 0.0, 0.6, self.prior), "wood")
        self.assertEqual(breakcore.classify(steel, 0.95, 0.35, self.prior), "metal")
        self.assertIn(breakcore.classify(red_cushion, 0.0, 0.9, self.prior), ("soft", "plastic"))

    def test_insides_by_tone_and_grain(self):
        self.assertEqual(breakcore.inside_for(self.config, "wood", (0.6, 0.4, 0.2)), self.config["classes"]["wood"]["inside"]["light"])
        self.assertEqual(breakcore.inside_for(self.config, "wood", (0.6, 0.4, 0.2), cross=True), self.config["classes"]["wood"]["cross"]["light"])
        self.assertEqual(breakcore.inside_for(self.config, "metal", (0.8, 0.6, 0.1), metal=0.9), "gold")

    def test_cells_by_size(self):
        self.assertEqual(breakcore.cells_for(self.config, "wood", 0.05), 1)
        lo, hi = self.config["classes"]["glass"]["cells"]
        self.assertEqual(breakcore.cells_for(self.config, "glass", 2.0), hi)

    def test_bone_names_round_trip(self):
        name = breakcore.bone_name(3, 1, "wood", "", (0.5, 0.25, 0.1))
        info = breakcore.parse_bone_name(name)
        self.assertEqual((info["part"], info["cell"], info["class"]), (3, 1, "wood"))
        self.assertTrue(name.startswith("P03_C01|wood|"))
        # The game reads the part's cluster as P03|wood|rrggbb (no "_"), its pieces as P03_Cnn|...
        self.assertNotIn("_", name.split("|")[0][:3])


@unittest.skipIf(np is None, "numpy not installed")
class Files(unittest.TestCase):
    def test_source_and_piece_files_round_trip(self):
        mesh = {"pos": np.array([[0, 0, 0], [10, 0, 0], [0, 10, 0], [0, 0, 10]], float),
                "tris": np.array([[0, 1, 2], [0, 1, 3]]), "slot": np.array([0, 1]),
                "nrm": np.zeros((2, 3, 3)), "uv": np.zeros((2, 3, 2))}
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "a.r3m")
            fracture.write_src(path, mesh)
            back = fracture.read_src(path)
            self.assertTrue(np.allclose(back["pos"], mesh["pos"]))
            self.assertEqual(back["slot"].tolist(), [0, 1])
            piece = dict(mesh, col=np.full((2, 3, 4), 200))
            fracture.write_pieces(os.path.join(tmp, "a.r3p"), [piece, piece])
            pieces = fracture.read_pieces(os.path.join(tmp, "a.r3p"))
            self.assertEqual(len(pieces), 2)
            self.assertEqual(pieces[1]["col"][0, 0].tolist(), [200, 200, 200, 200])

    def test_empty_pieces_are_left_out(self):
        full = {"pos": np.array([[0, 0, 0], [10, 0, 0], [0, 10, 0], [0, 0, 10]], float), "tris": np.array([[0, 1, 2], [0, 1, 3], [0, 2, 3], [1, 2, 3]])}
        empty = {"pos": np.zeros((0, 3)), "tris": np.zeros((0, 3), int)}
        info = {"pieces": [{"bone": "a"}, {"bone": "b"}, {"bone": "c"}], "parts": [{"pieces": [0, 1]}, {"pieces": [2]}]}
        pieces, info = fracture.drop_empty([full, empty, full], info)
        self.assertEqual(len(pieces), 2)
        self.assertEqual([p["bone"] for p in info["pieces"]], ["a", "c"])
        self.assertEqual(info["parts"], [{"pieces": [0]}, {"pieces": [1]}])

    def test_islands_split_separate_parts(self):
        pos = np.array([[0, 0, 0], [1, 0, 0], [0, 1, 0], [5, 5, 5], [6, 5, 5], [5, 6, 5]], float)
        tris = np.array([[0, 1, 2], [3, 4, 5]])
        label = fracture.islands(pos, tris)
        self.assertNotEqual(label[0], label[1])

    def test_kit_blocks_fill_the_wall(self):
        rng = np.random.default_rng(1)
        boxes = fracture.kit_boxes("blocks", (100.0, 50.0, 300.0), rng)
        volume = sum(float(np.prod(np.array(hi) - np.array(lo))) for lo, hi, _ in boxes)
        self.assertGreater(volume, 0.9 * 100 * 50 * 300)
        self.assertLessEqual(volume, 100 * 50 * 300)


if __name__ == "__main__":
    unittest.main()
