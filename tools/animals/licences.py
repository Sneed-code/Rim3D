#!/usr/bin/env python3
"""Which animal models may go in a game that is shared or sold, and which are for sneed's own play only.

Every model in assets/animal_art.json says its `licence` and whether it is `shareable`. Shareable means the finished
game may be given away or sold with it inside (often with the maker's name in the credits); the model file itself still
never goes in this public repository. Not shareable means a non-commercial licence: fine for sneed's private game, to be
swapped before anything is shared.

  python tools/animals/licences.py          the list, by animal
  python tools/animals/licences.py --check  only complain (used by tools/tests/test_animal_licences.py)
"""
import json
import sys
from pathlib import Path

LIST = Path(__file__).resolve().parent.parent.parent / "assets" / "animal_art.json"


def models(spec):
    """{model: (licence, shareable, credit)}"""
    out = {name: ("CC0", True, "Quaternius") for name in spec["models"]}
    for entry in spec["imports"]:
        out[entry["model"]] = (entry.get("licence"), entry.get("shareable"), entry["credit"])
    return out


def animals(spec):
    """[(animal, model, licence, shareable, credit)], one line for each model an animal can wear."""
    known = models(spec)
    rows = []
    for entry in spec["defs"]:
        for model in [entry["model"], entry.get("femaleModel"), *entry.get("variants", [])]:
            if model:
                rows.append((entry["def"], model, *known.get(model, (None, None, "?"))))
    return rows


def problems(spec):
    out = []
    for name, (licence, shareable, _) in models(spec).items():
        if not licence or not isinstance(shareable, bool):
            out.append(f"{name}: no licence or shareable tag")
        elif shareable and "NC" in licence:
            out.append(f"{name}: {licence} is non-commercial, so it is not shareable")
    out += [f"{animal}: its model {model} is not in the list" for animal, model, licence, _, _ in animals(spec) if licence is None]
    return out


def main():
    spec = json.loads(LIST.read_text(encoding="utf-8"))
    found = problems(spec)
    for line in found:
        print("PROBLEM", line)
    if "--check" not in sys.argv:
        rows = [r for r in animals(spec) if r[2] != "ours"]
        for title, want in (("For your own play only: swap before sharing or selling", False), ("Fine in a shared game", True)):
            part = [r for r in rows if r[3] is want]
            print(f"\n{title} ({len(part)})")
            for animal, model, licence, _, credit in part:
                print(f"  {animal:14} {model:18} {licence:32} {credit}")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
