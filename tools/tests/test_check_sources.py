"""Tests for tools/check_sources.py: the real content has no dead end, and taking a source away is caught."""
import copy
import json
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))
import check_sources  # noqa: E402


def load():
    root = TOOLS.parent / "data" / "defs"
    kinds = {}
    for path in sorted(root.rglob("*.json")):
        for entry in json.loads(path.read_text(encoding="utf-8")):
            kinds.setdefault(path.relative_to(root).parts[0], {})[entry["defName"]] = (path.name, entry)
    return kinds


class SourceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.real = load()

    def named(self, kinds, exceptions=None):
        return {line.split("'")[1] for line in check_sources.dead_ends(kinds, exceptions)}

    def without_stock(self, *things):
        """The real defs with no trader selling `things`."""
        kinds = dict(self.real)
        kinds["TraderKinds"] = copy.deepcopy(kinds["TraderKinds"])
        for _, trader in kinds["TraderKinds"].values():
            trader["stock"] = [line for line in trader.get("stock", []) if line["thing"] not in things]
        return kinds

    def test_real_content_has_no_dead_end(self):
        self.assertEqual(check_sources.dead_ends(self.real), [])

    def test_a_lost_ingredient_takes_what_is_made_of_it_along(self):
        missing = self.named(self.without_stock("Neutroamine"))
        self.assertLessEqual({"MakeGoJuice", "MakeMedicine"}, missing)
        self.assertNotIn("Neutroamine", missing)  # some lies in ruins, which is no supply
        self.assertNotIn("MedicineIndustrial", missing)  # still sold

    def test_a_bench_that_needs_its_own_product_is_a_dead_end(self):
        # Before 2026-12-22: the fabrication bench costs advanced components, which only it makes.
        missing = self.named(self.without_stock("ComponentSpacer"))
        self.assertLessEqual({"MakeComponentSpacer", "FabricationBench"}, missing)

    def test_the_shard_has_two_sources(self):
        kinds = self.without_stock("SleeperShard")
        self.assertEqual(self.named(kinds), set())
        kinds["Quests"] = {name: quest for name, quest in kinds["Quests"].items() if name != "SleeperShardCourier"}
        self.assertLessEqual({"Starship_Computer"}, self.named(kinds))

    def test_shelved_things_need_no_source_but_the_rest_do(self):
        kinds = dict(self.real)
        kinds["Things"] = copy.deepcopy(kinds["Things"])
        self.assertNotIn("LiftEngine", self.named(kinds))
        del kinds["Things"]["LiftEngine"][1]["shelved"]
        self.assertIn("LiftEngine", self.named(kinds))

    def test_exceptions_must_be_needed(self):
        exceptions = {**check_sources.EXCEPTIONS, "Steel": "no", "Nonsense": "no"}
        self.assertEqual(self.named(self.real, exceptions), {"Steel", "Nonsense"})


if __name__ == "__main__":
    unittest.main()
