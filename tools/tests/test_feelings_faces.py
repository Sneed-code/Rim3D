"""Every humanoid race can show every feeling (docs/design/looks-between-people.md "Every race"): python tools/tests/test_feelings_faces.py

There is no list of races to keep: the lineages, their genes, the kin and the feelings are all read from where the game reads them. Smoke phase
gaze_races looks at the finished models."""
import json
import os
import re
import unittest

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
# What a lineage or a gene may change about how a person is drawn. Each of these is laid on the one shared body, whose face stays. Something else (a
# body or a head of its own) must carry the Face_AK_ shapes: see to that first, then add its name here.
ON_THE_SHARED_BODY = {"race", "size", "kin", "catParts", "harpyParts", "wings", "horns", "beard", "bodyHair", "hairColor", "skinColor", "skinColorAmount",
                      "ours", "description"}


def read(*path):
    with open(os.path.join(ROOT, *path), encoding="utf-8") as f:
        return f.read()


def defs(kind):
    folder = os.path.join(ROOT, "data", "defs", kind)
    return {d["defName"]: d for f in sorted(os.listdir(folder)) if f.endswith(".json") for d in json.loads(read("data", "defs", kind, f))}


def feelings():
    """LookFeel's names, and the face shapes the game draws each with."""
    names = re.search(r"enum class LookFeel[^{]*\{(.*?)\}", read("game", "Plugins", "ColonySim", "Source", "ColonySim", "Public", "ColonySim", "BodyLife.h"), re.S).group(1)
    names = [n for n in re.findall(r"\b([A-Z]\w*)\b", re.sub(r"//.*", "", names)) if n != "Count"]
    code = read("game", "Source", "Rim3D", "PawnExpressions.h")
    tables = {t: re.findall(r'TEXT\("(\w+)"\)', body) for t, body in re.findall(r"FPawnArkitWeight (PawnFeel\w+)\[\] = \{(.*?)\};", code, re.S)}
    drawn = {feel: tables.get(table, []) for feel, table in re.findall(r"case colony::LookFeel::(\w+): return (\w+);", code)}
    return names, drawn


def strange(lineages, genes):
    """(lineage, what it draws) for everything the shared body doesn't explain."""
    out = []
    for name, lineage in lineages.items():
        for one in [lineage] + [genes[g] for g in lineage.get("genes", []) if g in genes]:
            out += [(name, key) for key in one.get("visual", {}) if key not in ON_THE_SHARED_BODY]
    return out


class FeelingsOnEveryFace(unittest.TestCase):
    def test_every_feeling_has_a_face(self):
        names, drawn = feelings()
        self.assertGreaterEqual(len(names), 8)
        for name in names:
            self.assertGreaterEqual(len(drawn.get(name, [])), 5, name)

    def test_the_shared_body_has_the_shapes(self):
        shapes = {c for curves in feelings()[1].values() for c in curves}
        for base in json.loads(read("tools", "makehuman", "creator.json"))["bases"]:
            for shape in sorted(shapes):
                self.assertIn("Face_AK_" + shape, base["morphs"], base["name"])
                self.assertIn("Face_MH_" + shape, base["morphs"], base["name"])

    def test_every_race_is_the_shared_body(self):
        lineages, genes = defs("Lineages"), defs("Genes")
        self.assertGreater(len(lineages), 10)
        self.assertEqual(strange(lineages, genes), [])

    def test_every_kin_is_in_the_game(self):
        known = set(re.findall(r'^\t\{TEXT\("(\w+)"\)', read("game", "Source", "Rim3D", "KinArt.h").split("Kins[] = {", 1)[1].split("\n};", 1)[0], re.M))
        for name, gene in defs("Genes").items():
            if "kin" in gene.get("visual", {}):
                self.assertIn(gene["visual"]["kin"], known, name)

    def test_a_race_with_a_body_of_its_own_is_caught(self):
        self.assertEqual(strange({"New": {"visual": {"body": "SK_New"}, "genes": ["Odd"]}}, {"Odd": {"visual": {"head": "SK_Odd"}}}), [("New", "body"), ("New", "head")])


if __name__ == "__main__":
    unittest.main()
