"""Power line kit: its entries in assets/codex_art.json, one for each piece of kit.py (run again after adding a piece).

    python3 tools/powerlines/entries.py
"""
import json
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.join(HERE, "..", "..", "assets", "codex_art.json")
SHARED = "BS_Textures"


def names():
    with open(os.path.join(HERE, "kit.py"), encoding="utf-8") as f:
        return re.findall(r"^@piece\ndef (\w+)", f.read(), re.M)


def main():
    with open(ART, encoding="utf-8") as f:
        art = json.load(f)
    mine = names()
    art["buildings"] = [b for b in art["buildings"] if b.get("art", {}).get("name") not in mine]
    for name in mine:
        art["prep"][name] = {"kind": "building", "keepOrigin": True, "sharedSlots": SHARED, "lamps": False}
        art["buildings"].append({
            "credit": "Claude (our own model with Poly Haven's \"Modular Electricity Poles\" fittings; scanned surfaces from Poly Haven and ambientCG, CC0)",
            "art": {
                "name": name,
                "fbx": f"assets/raw/codex/{name}/{name}_Game.fbx",
                "combine": True,
                "slotTextureDir": f"assets/raw/codex/{SHARED}",
                "sharedMaterialDir": "/Game/Rim3D/Generated/BuildSite/Materials",
                "normalOpenGL": True,
                "nanite": True,
            },
        })
    with open(ART, "w", encoding="utf-8", newline="\n") as f:
        json.dump(art, f, indent=1, ensure_ascii=False)
    print(f"{len(mine)} entries written")


if __name__ == "__main__":
    main()
