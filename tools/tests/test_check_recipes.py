"""Tests for tools/check_recipes.py: the real content is honest, and each kind of fault is caught when it is put back."""
import copy
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_check_sources import load  # noqa: E402
import check_recipes  # noqa: E402  (test_check_sources puts tools/ on the path)


class RecipeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.real = load()

    def after(self, kind, name, **changes):
        """What the check says once some fields of one def are changed (None takes the field away)."""
        kinds = dict(self.real)
        kinds[kind] = copy.deepcopy(kinds[kind])
        entry = kinds[kind][name][1]
        for key, value in changes.items():
            entry.pop(key, None)
            if value is not None:
                entry[key] = value
        return [line for line in check_recipes.problems(kinds) if f"'{name}'" in line]

    def test_real_content_is_honest(self):
        self.assertEqual(check_recipes.problems(self.real), [])

    def test_research_that_hides_what_the_bench_needs(self):
        self.assertIn("Fabrication", self.after("Recipes", "MakeMarineArmor", researchPrerequisite="MarineArmor")[0])

    def test_things_that_do_nothing(self):
        self.assertIn("nothing uses it", self.after("Things", "Neurotrainer", use=None)[0])
        self.assertIn("no kind", self.after("Things", "ToolCabinet", facility={"workSpeed": 0.06})[0])
        self.assertIn("read by nothing", self.after("Things", "Apparel_Gunlink", equippedStatOffsets={"charm": 1})[0])

    def test_shelved_things_stay_hidden(self):
        self.assertIn("build menu", self.after("Things", "LiftEngine", designationCategory="Ship")[0])
        self.assertIn("gives, sells or makes", self.after("Things", "PsychicShockLance", shelved="why")[0])
        self.assertIn("after the shelved", self.after("Research", "OrbitalTech", prerequisites=["LiftTechBasic"])[0])

    def test_modern_things_need_research(self):
        self.assertIn("needs no research", self.after("Things", "SumpPump", researchPrerequisite=None)[0])

    def test_products_are_worth_their_materials(self):
        value = self.real["Things"]["Shell_HighExplosive"][1]["stats"]
        kinds = dict(self.real)
        kinds["Things"] = {**kinds["Things"], "Shell_HighExplosive": ("x", {**self.real["Things"]["Shell_HighExplosive"][1], "stats": {**value, "marketValue": 5}})}
        self.assertTrue(any("MakeShell_HighExplosive" in line for line in check_recipes.problems(kinds)))

    def test_rimworlds_own_work_is_made_game_seconds(self):
        stats = self.real["Things"]["GrowthVat"][1]["stats"]
        self.assertIn("never made game seconds", self.after("Things", "GrowthVat", stats={**stats, "workToBuild": 8000})[0])


if __name__ == "__main__":
    unittest.main()
