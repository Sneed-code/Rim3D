"""tools/ability_defaults.py puts the master menu's numbers into the def files and touches nothing else."""

import json
import pathlib
import shutil
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import ability_defaults  # noqa: E402


class LockIn(unittest.TestCase):
    def setUp(self):
        self.dir = pathlib.Path(tempfile.mkdtemp())
        for kind in ("Abilities", "Rules"):
            shutil.copytree(ROOT / "data/defs" / kind, self.dir / kind)

    def tearDown(self):
        shutil.rmtree(self.dir)

    def get(self, kind, name, defs=None):
        for file in ((defs or self.dir) / kind).glob("*.json"):
            for one in json.loads(file.read_text(encoding="utf-8")):
                if one["defName"] == name:
                    return one
        self.fail(name)

    def test_numbers_go_where_the_old_ones_stood(self):
        wanted = ability_defaults.read("# mine\nAbilities/Dash/range = 7.5\nRules/MartialRules/focusMost.value = 140\n")
        done, left = ability_defaults.lock_in(wanted, self.dir)
        self.assertEqual(left, [])
        self.assertEqual(len(done), 2)
        self.assertEqual(self.get("Abilities", "Dash")["range"], 7.5)
        self.assertEqual(self.get("Rules", "MartialRules")["focusMost"]["value"], 140)
        for kind, name in (("Abilities", "Dash"), ("Rules", "MartialRules")):
            new, old = self.get(kind, name), self.get(kind, name, ROOT / "data/defs")
            new.pop("range", None), old.pop("range", None), new.pop("focusMost", None), old.pop("focusMost", None)
            self.assertEqual(new, old)

    def test_an_ability_without_a_wait_of_its_own_gets_one(self):
        done, left = ability_defaults.lock_in({"Abilities/Singularity/cooldown": 7.0, "Abilities/Dash/cooldown": 9.0, "Abilities/Whirlwind/cooldown": 8.0}, self.dir)
        self.assertEqual((len(done), left), (3, []))
        for name, wait in (("Singularity", 7), ("Dash", 9), ("Whirlwind", 8)):
            self.assertEqual(self.get("Abilities", name)["cooldown"], wait)
        self.assertIn("cooldown", self.get("Abilities", "Singularity")["source"])

    def test_every_number_in_these_files_is_found_where_it_stands(self):
        for file in (self.dir / "Abilities").glob("*.json"):
            text = file.read_text(encoding="utf-8")
            data = json.loads(text)
            for path, (a, b) in ability_defaults.spans(text).items():
                value = data
                for key in path:
                    value = value[int(key)] if isinstance(value, list) else value[key]
                self.assertEqual(json.loads(text[a:b]), value)

    def test_what_is_gone_is_told(self):
        done, left = ability_defaults.lock_in({"Abilities/NoSuch/range": 1.0}, self.dir)
        self.assertEqual((done, left), ([], ["Abilities/NoSuch/range"]))


if __name__ == "__main__":
    unittest.main()
