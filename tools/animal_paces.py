#!/usr/bin/env python3
"""Which movement each large animal shows at its stroll and on its way, and how fast that clip plays (docs/design/big-animals.md
"Checks"). A rate the game can't play (walk 0.2 to 6.5, trot 0.5 to 2, run 0.4 to 3) means sliding feet. No Unreal needed.

  python3 tools/animal_paces.py [least kg, default 60]
"""
import json
import math
import sys
from pathlib import Path

TOP = Path(__file__).resolve().parent.parent
STEPS_PER_SECOND = 30


def main() -> int:
    least = float(sys.argv[1]) if len(sys.argv) > 1 else 60.0
    defs = {}
    for file in sorted((TOP / "data/defs/Things").glob("*.json")):
        data = json.loads(file.read_text(encoding="utf-8"))
        for d in data if isinstance(data, list) else data.get("defs", []):
            defs[d["defName"]] = d

    def get(d, *keys):
        while d is not None:
            value = d
            for key in keys:
                value = value.get(key) if isinstance(value, dict) else None
            if value is not None:
                return value
            d = defs.get(d.get("parent"))
        return None

    rules = json.loads((TOP / "data/defs/Rules/AnimalRules.json").read_text(encoding="utf-8"))
    rules = rules[0] if isinstance(rules, list) else rules.get("defs", [rules])[0]
    art = json.loads((TOP / "assets/animal_art.json").read_text(encoding="utf-8"))
    models = {m["model"]: m for m in art["imports"]}
    bad = 0
    print(f"{'animal':14} {'kg':>5} {'stroll':>7} {'way':>5}  stroll shows   on its way shows")
    for entry in sorted(art["defs"], key=lambda e: -(get(defs.get(e["def"]), "race", "massKg") or 0)):
        d = defs.get(entry["def"])
        kg = get(d, "race", "massKg") or 0
        if kg < least:
            continue
        model = models.get(entry["model"], {})
        leg = 0.15 * kg ** 0.31
        top = (get(d, "stats", "moveSpeed") or 0) * STEPS_PER_SECOND
        froude = lambda f: math.sqrt(f * 9.81 * leg)
        way = top * rules["wanderSpeed"]
        if kg >= rules["neverTrotKg"]:
            way = min(way, froude(rules["tripFroude"]))
        size = get(d, "race", "baseBodySize") or 1.0
        stroll = froude(rules["calmFroude"]) if kg >= rules["turnSlowKg"] else rules["strollPace"] * STEPS_PER_SECOND * min(1.3, max(0.75, size ** 0.2))
        stroll = min(stroll, way)

        def shows(speed):
            nonlocal bad
            cm = speed * 100 / entry.get("scale", 1.0)
            if speed * 100 > max(model.get("gallopFrom", 280), 0.45 * model.get("gallopCm", 0)) and model.get("gallopCm"):
                name, rate, low, high = "run", cm / model["gallopCm"], 0.4, 3.0
            elif model.get("trotFrom") and speed * 100 > model["trotFrom"]:
                name, rate, low, high = "trot", cm / model["trotCm"], 0.5, 2.0
            else:
                name, rate, low, high = "walk", cm / model.get("heavyWalk", model).get("walkCm", 100), 0.2, 6.5
            slides = not low <= rate <= high
            bad += slides
            return f"{name} x{rate:.2f}{' SLIDES' if slides else ''}"

        print(f"{entry['def']:14} {kg:5.0f} {stroll:7.2f} {way:5.2f}  {shows(stroll):13}  {shows(way)}")
    print(f"{bad} pace(s) with sliding feet")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
