"""Writes the glass house pre-made blueprints (docs/design/glass-houses.md) into data/blueprints/.

    python tools/glasshouse/make_blueprint.py

Each is a ring of glass house walls with a glass double door in the middle of the south side and an irrigation unit
outside the east wall and its own lamps, in the plain blueprint format (version 1, docs/design/blueprints.md). Pieces only: villages and
towns can place the same files.
"""
import json
import os

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "data", "blueprints")


def glass_house(name, width, depth, irrigators=1):
    """`width` x `depth` cells of walls (outside size); the irrigators stand 1 cell east of the east wall."""
    parts = []
    door_x = width // 2 - 1  # the double door's west cell
    for y in range(depth):
        for x in range(width):
            if not (x in (0, width - 1) or y in (0, depth - 1)):
                continue
            if y == 0 and x in (door_x, door_x + 1):
                continue
            parts.append({"def": "GlassWall", "x": x, "y": y, "rot": "N", "sizeX": 1, "sizeY": 1})
    parts.append({"def": "GlassDoubleDoor", "x": door_x, "y": 0, "rot": "N", "sizeX": 2, "sizeY": 1})
    for i in range(irrigators):
        # Standing on its side along the wall (East: 1 wide, 2 long), its outlet toward the wall.
        parts.append({"def": "Irrigator", "x": width + 1, "y": 1 + 3 * i, "rot": "E", "sizeX": 1, "sizeY": 2})
    # Standing lamps for the night: a hanging one could not be planned before there is a roof (sneed 2026-12-25: premade buildings have their own).
    lamps = [(width // 2 - 1, depth // 2)] if width <= 12 else [(width // 4, depth // 2), (width - 1 - width // 4, depth // 2)]
    for x, y in lamps:
        parts.append({"def": "StandingLamp", "x": x, "y": y, "rot": "N", "sizeX": 1, "sizeY": 1})
    return {"format": "rim3d-blueprint", "version": 1, "name": name, "sizeX": width + 2, "sizeY": depth, "parts": parts}


def main():
    os.makedirs(OUT, exist_ok=True)
    for stem, bp in (("GlassHouse", glass_house("Glass house", 12, 7)),
                     ("GlassHouseLarge", glass_house("Large glass house", 18, 10, irrigators=2))):
        with open(os.path.join(OUT, stem + ".json"), "w", encoding="utf-8", newline="\n") as f:
            json.dump(bp, f, indent=1)
            f.write("\n")
        print(stem, len(bp["parts"]), "parts")


if __name__ == "__main__":
    main()
