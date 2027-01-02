"""The races' looks agree with each other (docs/design/races.md "The looks"): python tools/tests/test_races.py"""
import ast
import gzip
import json
import os
import re
import unittest

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
NUMBER = r"(-?\d+(?:\.\d+)?)f"


def read(*path):
    with open(os.path.join(ROOT, *path), encoding="utf-8") as f:
        return f.read()


def kinds():
    """RaceArt.h's rows: name -> (file, everything after the label as text)."""
    block = read("game", "Source", "Rim3D", "RaceArt.h").split("RaceKinds[] = {", 1)[1].split("\n};", 1)[0]
    rows = re.findall(r'\{TEXT\("(\w*)"\), TEXT\("(\w*)"\), TEXT\("[^"]+"\),(.*?), (true|false), (true|false)\}', block, re.S)
    return {name: (file, [float(n) for n in re.findall(NUMBER, rest)], tail == "true", fur == "true") for name, file, rest, tail, fur in rows}


class Races(unittest.TestCase):
    def setUp(self):
        self.kinds = kinds()
        self.bases = {b["name"]: b for b in json.loads(read("tools", "makehuman", "creator.json"))["bases"]}

    def test_order_never_changes(self):
        """A saved pawn's look holds the number."""
        self.assertEqual(list(self.kinds)[:8], ["", "Imp", "Orc", "Drow", "Delver", "Ash", "War", "Frost"])

    def test_the_skeleton_carries_what_the_shapes_leave_to_it(self):
        for at, base in enumerate(("CreatorFemale", "CreatorMale")):
            made = self.bases[base]["config"]["races"]
            self.assertEqual({"Race" + n for n in self.kinds if n}, set(made))
            for name, (_, numbers, _, _) in self.kinds.items():
                if name:
                    reach = numbers[8 + at * 5:13 + at * 5]    # after height, weight, muscle and frame, two each
                    want = [made["Race" + name][k] for k in ("arm", "armLength", "hand", "finger", "foot")]
                    self.assertEqual(reach, want, name + " " + base)

    def test_colours_are_the_sheets_own(self):
        tree = ast.parse(read("tools", "races", "skin.py"))
        node = next(n.value for n in tree.body if isinstance(n, ast.Assign) and getattr(n.targets[0], "id", "") == "COLOURS")
        colours = {ast.literal_eval(k): {w.arg: ast.literal_eval(w.value) for w in v.keywords} for k, v in zip(node.keys, node.values)}
        for name, (file, numbers, _, _) in self.kinds.items():
            if name:
                c = colours[file]
                got = numbers[18:]
                for k, part in enumerate(("skin", "dark", "pale", "blood")):
                    self.assertEqual(tuple(got[k * 4:k * 4 + 3]), c[part], name + " " + part)
                self.assertEqual(got[16:18], [c["relief"], c["rough"]], name)

    def test_every_shape_has_its_file(self):
        for base in self.bases.values():
            for name, targets in base["morphs"].items():
                if name.startswith("Race"):
                    files = [t for t in json.dumps(targets).split('"') if t.startswith("{races}")]
                    self.assertTrue(files, name)
                    for t in files:
                        with gzip.open(os.path.join(ROOT, "assets", "mh_races", t.replace("{races}/", "") + ".target.gz"), "rt") as f:
                            rows = [r.split() for r in f if not r.startswith("#")]
                        self.assertGreater(len(rows), 50)
                        self.assertEqual({len(r) for r in rows}, {4})

    def test_named_faces_are_the_head_shapes(self):
        """RaceFaces.json names the faces that mh_races.py makes, in its order."""
        faces = json.loads(read("data", "defs", "Rules", "RaceFaces.json"))[0]
        for name in self.kinds:
            for base, side in (("CreatorFemale", "women"), ("CreatorMale", "men")):
                named = faces.get(name, {}).get(side, {}).get("names", [])
                made = [m for m in self.bases[base]["morphs"] if name and m.startswith("Race%sFace" % name)]
                self.assertEqual(made, ["Race%sFace%d" % (name, i) for i in range(len(named))], name + " " + side)

    def test_every_race_has_its_sheet_and_its_pieces(self):
        steps = {s["name"]: s for s in json.loads(read("tools", "art_steps.json"))["steps"]}
        for name, (file, _, _, fur) in self.kinds.items():
            if not name:
                continue
            art = read("game", "Source", "Rim3D", "RaceArt.h")
            hide = name in re.findall(r"Race == Race(\w+)", art.split("RaceHasHide(int32 Race)", 1)[1].split("}", 1)[0])
            own = ["T_Race%s%s" % (name, x) for x in ("F", "M", "FRelief", "MRelief")] if hide else ["T_Race" + name]
            if "RaceHasFiends(int32 Race) { return Race == Race%s; }" % name in art:
                own += ["T_Race%sFiend%s" % (name, x) for x in ("F", "M", "FRelief", "MRelief")]
            for sheet in own + ["T_Race%sBefore" % name] + (["T_Race%sFur" % name, "T_Race%sCoat" % name] if fur else []):
                self.assertGreater(os.path.getsize(os.path.join(ROOT, "assets", "mh_races", sheet + ".png")), 100000)
            made = [m for m in steps["race-parts"]["makes"] if "_%s_" % file in m]
            grown = os.path.exists(os.path.join(ROOT, "assets", "mh_races", "parts_%s_f.npz" % file))
            self.assertEqual(len(made), 2 if grown else 0, name)

    def test_tusks_know_every_mans_face(self):
        """An orc's teeth have a shape for each of the men's faces, and one that breaks them off there (tools/races/parts.py)."""
        import numpy as np
        faces = len(json.loads(read("data", "defs", "Rules", "RaceFaces.json"))[0]["Orc"]["men"]["names"])
        with np.load(os.path.join(ROOT, "assets", "mh_races", "parts_orc_m.npz")) as d:
            want = {"Face%d" % i for i in range(faces)} | {"Chip%d%s" % (i, s) for i in range(faces) for s in ("Left", "Right")} | {"TuskLeft", "TuskRight"}
            self.assertEqual({k[5:] for k in d.files if k.startswith("move_")}, want)
            tusk = d["kind"] == 1
            self.assertTrue(tusk.any())
            for name in want:
                self.assertEqual(np.abs(d["move_" + name][~tusk]).max(), 0)
        with np.load(os.path.join(ROOT, "assets", "mh_races", "parts_orc_f.npz")) as d:
            self.assertFalse((d["kind"] == 1).any())

    def test_lids_shut_on_every_painted_face(self):
        for race in ("Orc", "Imp"):
            for base in self.bases.values():
                faces = [m for m in base["morphs"] if m.startswith("Race%sFace" % race)]
                self.assertEqual([m.replace("Face", "Blink") for m in faces], [m for m in base["morphs"] if m.startswith("Race%sBlink" % race)])

    def test_horns_know_every_impids_face(self):
        """An impid's horns, spurs and fangs have a shape for each face of their sex, and one that breaks a horn there (but no horn
        that is a stump already), and no shape moves the claws (tools/races/parts.py)."""
        import numpy as np
        rules = json.loads(read("data", "defs", "Rules", "RaceFaces.json"))[0]["Imp"]
        for sex, side in (("m", "men"), ("f", "women")):
            faces = len(rules[side]["names"])
            with np.load(os.path.join(ROOT, "assets", "mh_races", "parts_imp_%s.npz" % sex)) as d:
                made = {k[5:] for k in d.files if k.startswith("move_")}
                self.assertEqual({m for m in made if m.startswith("Face")}, {"Face%d" % i for i in range(faces)})
                chips = {m for m in made if m.startswith("Chip")}
                self.assertEqual(made - chips, {"Face%d" % i for i in range(faces)})
                self.assertGreaterEqual(len(chips), 2 * faces - 2)
                for name in made:
                    self.assertEqual(np.abs(d["move_" + name][d["kind"] == 2]).max(), 0, name)

    def test_lineages_name_races_that_exist(self):
        lineages = json.loads(read("data", "defs", "Lineages", "Lineages.json"))
        rows = lineages if isinstance(lineages, list) else lineages.get("defs", [])
        named = [d["visual"]["race"] for d in rows if "race" in d.get("visual", {})]
        self.assertEqual(sorted(named), sorted(n for n in self.kinds if n))
        for d in rows:                                           # hit boxes and eyes are as tall as the body that is drawn
            if "race" in d.get("visual", {}):
                drawn, human = self.kinds[d["visual"]["race"]][1], self.kinds[""][1]
                for at, size in enumerate(d["visual"]["size"]):
                    self.assertAlmostEqual(size, drawn[at] / human[at], 2, d["defName"])


class EyePieces(unittest.TestCase):
    """The wet line, the shadow and the corners round every eye (docs/design/eyes.md "Eye pieces")."""

    def test_everybody_has_them(self):
        for base in json.loads(read("tools", "makehuman", "creator.json"))["bases"]:
            if base["name"] in ("CreatorFemale", "CreatorMale"):
                self.assertIn("{repo}/assets/eye_pieces/eyelash_pieces.mhclo", base["config"]["clothes"])

    def test_they_hang_on_the_lids(self):
        lines = read("assets", "eye_pieces", "eyelash_pieces.mhclo").splitlines()
        rows = [[float(n) for n in line.split()] for line in lines[lines.index("verts 0") + 1:] if line.strip()]
        obj = read("assets", "eye_pieces", "eyelash_pieces.obj").splitlines()
        self.assertEqual(len(rows), sum(line.startswith("v ") for line in obj))
        rim = set(range(13352, 13380)) | set(range(6756, 6784))
        for r in rows:
            self.assertTrue({int(n) for n in r[:3]} <= rim)
            self.assertAlmostEqual(sum(r[3:6]), 1.0, 3)

    def test_the_game_draws_what_the_preview_draws(self):
        """Every colour of look() stands in the game's material too."""
        look = read("tools", "makehuman", "eye_pieces.py").split("def look(", 1)[1].split("\ndef ", 1)[0]
        game = read("game", "Source", "Rim3DEditor", "MakeHumanArtCommandlet.cpp").split("UMaterial* MhEyePiecesMaterial", 1)[1].split("\n\t}", 1)[0]
        mine = {tuple(float(n) for n in c) for c in re.findall(r"\[(0\.\d+), (0\.\d+), (0\.\d+)\]", look)}
        self.assertEqual(len(mine), 4)
        self.assertEqual(mine, {tuple(float(n) for n in c) for c in re.findall(r"float3\((0\.\d+), (0\.\d+), (0\.\d+)\)", game)})


class Lashes(unittest.TestCase):
    """The lashes of single hairs that lifelike people wear (docs/design/eyes.md "The lifelike eye")."""

    def test_both_bodies_have_them_and_the_game_knows_their_slot(self):
        for base in json.loads(read("tools", "makehuman", "creator.json"))["bases"]:
            if base["name"] in ("CreatorFemale", "CreatorMale"):
                self.assertIn("{repo}/assets/eye_lashes/eyelash_life.mhclo", base["config"]["clothes"])
        self.assertIn('MakeHumanLashLifeSlot = TEXT("eyelash_life")', read("game", "Source", "Rim3D", "MetaHumanEyes.h"))
        self.assertIn("SlotName.Contains(MakeHumanLashLifeSlot)", read("game", "Source", "Rim3D", "PawnActor.cpp"))     # hidden until a look shows them

    def test_they_hang_on_the_lids(self):
        lines = read("assets", "eye_lashes", "eyelash_life.mhclo").splitlines()
        rows = [[float(n) for n in line.split()] for line in lines[lines.index("verts 0") + 1:] if line.strip()]
        self.assertEqual(len(rows), sum(line.startswith("v ") for line in read("assets", "eye_lashes", "eyelash_life.obj").splitlines()))
        rim = set(range(13352, 13380)) | set(range(6756, 6784))
        for r in rows:
            self.assertTrue({int(n) for n in r[:3]} <= rim)
            self.assertAlmostEqual(sum(r[3:6]), 1.0, 3)


if __name__ == "__main__":
    unittest.main()
