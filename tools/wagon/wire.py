#!/usr/bin/env python3
"""Goods wagons, their loads and the goods car: puts the models into the game's art list (docs/design/convoys.md "Models").

    python3 tools/wagon/wire.py <Rim3D_Codex folder with WG_facts.json>

Writes their entries in assets/codex_art.json and assets/manifest.json. Run it again after export_wagon.py.
"""
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CREDIT = "Claude (our own model; scanned surfaces from Poly Haven and ambientCG, CC0)"
TITLE = "Goods wagons, their loads and the open goods car (our own models)"


def load(path):
    with open(os.path.join(ROOT, path)) as f:
        return json.load(f)


def main():
    with open(os.path.join(sys.argv[1], "WG_facts.json")) as f:
        facts = json.load(f)
    art = load("assets/codex_art.json")
    art["buildings"] = [b for b in art["buildings"] if b.get("def") not in facts]
    shared = {"combine": True, "slotTextureDir": "assets/raw/codex/WG_Textures", "sharedMaterialDir": "/Game/Rim3D/Generated/Wagons/Materials", "normalOpenGL": True, "nanite": True}
    for n in facts:
        parts = facts[n]["parts"]
        art["prep"][n] = {"kind": "building", "turn": "none", "keepOrigin": True, "sharedSlots": "WG_Textures", **({"parts": parts} if parts else {})}
        for q in [""] + ["_" + q for q in parts]:
            art["buildings"].append({"def": n, "credit": CREDIT, "art": {"name": n + q, "fbx": f"assets/raw/codex/{n}/{n}{q}_Game.fbx", **shared}})
    with open(os.path.join(ROOT, "assets/codex_art.json"), "w") as f:
        f.write(json.dumps(art, indent=1))

    m = load("assets/manifest.json")
    m["assets"] = [a for a in m["assets"] if a["name"] != TITLE]
    m["assets"].append({"name": TITLE, "source": "tools/wagon/ (wagon.py, make_textures.py) with the boats' and the robotics facility's shared surfaces; from Poly Haven and ambientCG scans",
                        "licence": "ours; the scans CC0", "version": "2026-12-24", "installedTo": "Rim3D_Codex/<TradeWagon, GoodsCar, TruckTrailer, PackLoad, Harness, Cargo_*, WG_Textures>, then the codex-models and codex-art steps",
                        "usedFor": "docs/design/convoys.md", "reinstall": "unpack project files dprq3q/wagons-pack.tar.gz into Rim3D_Codex, or run the scripts again"})
    with open(os.path.join(ROOT, "assets/manifest.json"), "w") as f:
        f.write(json.dumps(m, indent=2, ensure_ascii=False) + "\n")
    print(len(facts), "models")


if __name__ == "__main__":
    main()
