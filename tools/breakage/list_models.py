#!/usr/bin/env python3
"""Lists every building model that breaks realistically (docs/design/breakage.md), with the def's first guess at what it
is made of, for the BreakArt commandlet (-Export) and fracture.py.

  python tools/breakage/list_models.py [--out game/Saved/Breakable/models.json]

New buildings are picked up by themselves: any non-abstract Building def with visual.mesh (and each visual.stuffMesh)
is listed. A def can say what it is made of with visual.breakAs (a class in assets/breakage.json), which wins over the guess.
"""
import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import breakcore  # noqa: E402


def build_list(defs, config):
    models = []
    seen = set()
    for name, mesh, stuff in breakcore.building_models(defs):
        key = breakcore.mesh_name(mesh)
        if key in seen:
            continue  # two defs drawn with one model break the same way
        seen.add(key)
        prior = breakcore.prior_for(defs, name, config)
        visual = breakcore.resolve(defs, name, "visual") or {}
        forced = visual.get("breakAs")
        if forced:
            prior = {cls: (1.5 if cls == forced else 0.05) for cls in breakcore.CLASSES}
        models.append({"def": name, "mesh": mesh, "name": key, "stuff": stuff, "prior": prior, "default": breakcore.default_class(prior)})
    return models


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default=str(breakcore.ROOT / "game" / "Saved" / "Breakable" / "models.json"))
    args = parser.parse_args()
    config = breakcore.load_config()
    models = build_list(breakcore.load_defs(), config)
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    text = json.dumps({"models": models, "kits": config["kits"]}, indent=1)
    if not out.exists() or out.read_text(encoding="utf-8") != text:
        out.write_text(text, encoding="utf-8")
    print(f"{len(models)} building models break realistically; list in {out}")


if __name__ == "__main__":
    main()
