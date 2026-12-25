"""Every animal model says its licence, so the private-use ones can be found and swapped in one go."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tools" / "animals"))
import licences  # noqa: E402


class AnimalLicences(unittest.TestCase):
    def setUp(self):
        self.spec = json.loads(licences.LIST.read_text(encoding="utf-8"))

    def test_every_model_is_tagged(self):
        self.assertEqual(licences.problems(self.spec), [])

    def test_a_missing_or_wrong_tag_is_found(self):
        self.spec["imports"][0].pop("licence")
        self.spec["imports"][1].update(licence="CC BY-NC 4.0", shareable=True)
        found = licences.problems(self.spec)
        for name in (self.spec["imports"][0]["model"], self.spec["imports"][1]["model"]):
            self.assertTrue([p for p in found if p.startswith(name + ": ")], found)
        # The animals that wear the untagged model are named too, nothing else is.
        first = self.spec["imports"][0]["model"]
        wearers = [w for w in licences.animals(self.spec) if w[1] == first]
        self.assertEqual(len(found), 2 + len(wearers), found)

    def test_prepared_models_have_what_the_game_needs(self):
        for entry in self.spec["imports"]:
            if "prep" in entry:
                self.assertEqual(set(entry["clips"]), set(entry["prep"]["clips"]), entry["model"])
                self.assertLessEqual({"Idle", "Walk"}, set(entry["clips"]), entry["model"])
                self.assertGreater(entry["walkCm"], 0, entry["model"])
                self.assertGreater(entry["gallopCm"], 0, entry["model"])


if __name__ == "__main__":
    unittest.main()
