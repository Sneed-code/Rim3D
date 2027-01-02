"""Tests for tools/check_defs.py: the reference checks, and that the real data files pass."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent


def run_checker(root, *extra):
    return subprocess.run([sys.executable, str(TOOLS / "check_defs.py"), str(root), *extra],
                          capture_output=True, text=True)


def write_defs(root, files):
    for rel, defs in files.items():
        path = Path(root) / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(defs), encoding="utf-8")


class ReferenceTests(unittest.TestCase):
    def test_repo_data_passes(self):
        result = run_checker(TOOLS.parent / "data" / "defs")
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_unknown_reference_fails(self):
        with tempfile.TemporaryDirectory() as root:
            write_defs(root, {
                "Skills/Skills.json": [{"defName": "Mining"}],
                "Backstories/Backstories.json": [{"defName": "Miner", "skillGains": {"Minnig": 3}}],
            })
            result = run_checker(root)
            self.assertEqual(result.returncode, 1)
            self.assertIn("unknown Skills def 'Minnig'", result.stdout)
            self.assertEqual(run_checker(root, "--no-references").returncode, 0)

    def test_blueprint_pieces_stay_off_the_build_menu(self):
        def check(kit_category, categories=10, blueprint_pieces=12):
            with tempfile.TemporaryDirectory() as folder:
                root = Path(folder) / "defs"
                menu = ["Structure"] + [f"C{i}" for i in range(categories - 1)]
                write_defs(root, {
                    "Rules/Rules.json": [{"defName": "ConstructionRules", "architectCategories": menu}],
                    "Things/Kit.json": [{"defName": "KitBase", "abstract": True, "designationCategory": "Kit"}] +
                                       [{"defName": f"Kit{i}", "parent": "KitBase"} for i in range(11)] +
                                       [{"defName": "Kit11", "parent": "KitBase", "designationCategory": kit_category}],
                    "../blueprints/Kit.json": {"parts": [{"def": f"Kit{i}"} for i in range(blueprint_pieces)]},
                })
                return run_checker(root)
        self.assertEqual(check("Kit").returncode, 0, check("Kit").stdout)
        self.assertIn("'Kit11' is in the kit of Kit.json but on the Build menu", check("Structure").stdout)
        self.assertIn("'Kit11' can't be built", check("Kit", blueprint_pieces=11).stdout)
        self.assertIn("11 architectCategories", check("Kit", categories=11).stdout)

    def test_a_spells_number_without_a_place_in_the_master_menu_fails(self):
        sys.path.insert(0, str(TOOLS))
        import check_defs
        menu = {"defName": "AbilityTuning", "rules": ["MeteorRules"], "names": {"range": {"label": "Range"}, "Hail/size": {"label": "Size"}}}
        rules = {"AbilityTuning": ("t.json", menu), "MeteorRules": ("m.json", {"range": 1}), "HailRules": ("h.json", {"range": 2})}
        hail = {"range": 5, "slot": 3, "requires": {"Meteor": 1}, "spell": {"size": [1, 2], "on": True}, "ours": ["everything"]}
        reads = 'for (id : defs.idsOfKind("Abilities")) {} defs.find("Rules", "MeteorRules");'
        def check(ability, source=reads):
            return check_defs.check_ability_menu({"Rules": rules, "Abilities": {"Hail": ("a.json", ability)}}, {"Hail.cpp": source})
        self.assertEqual(check(hail), [])
        self.assertIn("the number 'spell.bite'", check({**hail, "spell": {"bite": 3}})[0])
        self.assertIn("Rules 'HailRules', which isn't in the master menu", check(hail, reads + 'defs.find("Rules", "HailRules");')[0])

    def test_abstract_reference_fails(self):
        with tempfile.TemporaryDirectory() as root:
            write_defs(root, {
                "Things/Things.json": [
                    {"defName": "ItemBase", "abstract": True},
                    {"defName": "Plant_X", "plant": {"harvestedThingDef": "ItemBase"}},
                ],
            })
            result = run_checker(root)
            self.assertEqual(result.returncode, 1)
            self.assertIn("abstract Things def 'ItemBase'", result.stdout)

    def test_body_tree_is_walked(self):
        with tempfile.TemporaryDirectory() as root:
            write_defs(root, {
                "BodyParts/BodyParts.json": [{"defName": "Torso"}, {"defName": "Arm"}],
                "Bodies/Bodies.json": [{"defName": "Human", "corePart": {
                    "def": "Torso", "parts": [{"def": "Arm", "parts": [{"def": "Hnad"}]}]}}],
            })
            result = run_checker(root)
            self.assertEqual(result.returncode, 1)
            self.assertIn("unknown BodyParts def 'Hnad'", result.stdout)

    def test_missing_target_kind_is_not_checked(self):
        with tempfile.TemporaryDirectory() as root:
            write_defs(root, {"Things/Things.json": [{"defName": "Human", "race": {"body": "Human"}}]})
            self.assertEqual(run_checker(root).returncode, 0)

    def test_research_unlocks_must_match_prerequisites(self):
        base = {
            "Research/Research.json": [
                {"defName": "Smithing", "unlocks": {"Things": ["Smithy"]}},
                {"defName": "Machining", "prerequisites": ["Smithing"], "unlocks": {}},
            ],
            "Things/Things.json": [
                {"defName": "Smithy", "researchPrerequisite": "Smithing"},
                {"defName": "Table", "researchPrerequisite": "Machining"},
            ],
        }
        with tempfile.TemporaryDirectory() as root:
            write_defs(root, base)
            result = run_checker(root)
            self.assertEqual(result.returncode, 1)
            self.assertIn("'Table' needs 'Machining' but it is not in that project's unlocks", result.stdout)
        base["Research/Research.json"][1]["unlocks"] = {"Things": ["Table"]}
        base["Things/Things.json"][0]["researchPrerequisite"] = ["Smithing", "Gone"]
        with tempfile.TemporaryDirectory() as root:
            write_defs(root, base)
            self.assertIn("unknown Research def 'Gone'", run_checker(root).stdout)

    def test_research_prerequisite_is_inherited(self):
        with tempfile.TemporaryDirectory() as root:
            write_defs(root, {
                "Research/Research.json": [{"defName": "Smithing", "unlocks": {"Things": ["Smithy"]}}],
                "Things/Things.json": [
                    {"defName": "Base", "abstract": True, "researchPrerequisite": "Smithing"},
                    {"defName": "Smithy", "parent": "Base"},
                ],
            })
            self.assertEqual(run_checker(root).returncode, 0)

    def test_talks(self):
        def talk(line, technique):
            return {
                "Rules/TalkScenes.json": [{"defName": "TalkScenes", "moods": {"warm": {}}, "techniques": [technique]}],
                "Scenes/S.json": [{"defName": "S", "speakers": {"you": {}, "them": {}}, "talk": {"people": ["you", "them"], "lines": [line]}}],
            }
        for line, wrong in (
            ({"who": "them", "text": "Hello.", "mood": "warm", "to": "you", "shot": "over"}, None),
            ({"who": "them", "text": "Hello.", "shot": "near"}, None),
            ({"who": "you", "text": "Hello."}, "who never speaks"),
            ({"who": "nobody", "text": "Hello."}, "not in speakers"),
            ({"who": "them", "text": "Hello.", "answer": "grumpy"}, "moods"),
            ({"who": "them", "text": "Hello.", "shot": "sideways"}, "shot 'sideways'"),
        ):
            with self.subTest(line=line), tempfile.TemporaryDirectory() as root:
                write_defs(root, talk(line, {"name": "near", "moods": ["warm"], "when": ["last"]}))
                out = run_checker(root).stdout
                self.assertIn(wrong or "0 problem(s)", out)
        for technique, wrong in (({"name": "near", "when": ["sometimes"]}, "sometimes"), ({"name": "near", "moods": ["grumpy"]}, "grumpy"), ({"name": "near", "zoom": 1}, "zoom"), ({"name": "over"}, "its name")):
            with self.subTest(technique=technique), tempfile.TemporaryDirectory() as root:
                write_defs(root, talk({"who": "them", "text": "Hello."}, technique))
                self.assertIn(wrong, run_checker(root).stdout)


if __name__ == "__main__":
    unittest.main()
