"""The carriage's armchairs stand where the sim seats people: carriage_kit.py and Trains.h / Trains.cpp hold the same numbers."""
import ast
import os
import re
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SIM = os.path.join(ROOT, "game", "Plugins", "ColonySim", "Source", "ColonySim")


def read(*path):
    with open(os.path.join(*path), encoding="utf-8") as f:
        return f.read()


def kit_numbers():
    out = {}
    for node in ast.parse(read(ROOT, "tools", "citygen", "district", "carriage_kit.py")).body:
        if isinstance(node, ast.Assign) and isinstance(node.targets[0], (ast.Tuple, ast.Name)):
            names = [t.id for t in getattr(node.targets[0], "elts", [node.targets[0]])]
            values = getattr(node.value, "elts", [node.value]) if len(names) > 1 else [node.value]
            for name, value in zip(names, values):
                try:
                    out[name] = ast.literal_eval(value)
                except ValueError:
                    pass
    return out


class Carriage(unittest.TestCase):
    def test_seats(self):
        kit, cpp = kit_numbers(), read(SIM, "Private", "Trains.cpp")
        number = lambda name: float(re.search(r"constexpr float %s = (-?[\d.]+)f;" % name, cpp).group(1))
        self.assertEqual(int(re.search(r"kSeatsACar = (\d+);", read(SIM, "Public", "ColonySim", "Trains.h")).group(1)), kit["BAYS"] * 4)
        self.assertAlmostEqual(number("kTrainBay0"), kit["BAY0"])
        self.assertAlmostEqual(number("kTrainBayM"), kit["BAY"])
        self.assertAlmostEqual(number("kTrainFacingM"), kit["FACING"])
        self.assertAlmostEqual(number("kTrainAisleM"), kit["SIDE"])
        self.assertAlmostEqual(number("kTrainSeatM"), kit["FLOOR"] + kit["SEAT_H"])


if __name__ == "__main__":
    unittest.main()
