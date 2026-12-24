"""Building site kit: its entries in assets/codex_art.json, one for each piece of kit.py (run again after adding a piece).

    python3 tools/buildsite/entries.py
"""
import json
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.join(HERE, "..", "..", "assets", "codex_art.json")
STAGES = os.path.join(HERE, "..", "..", "game", "Plugins", "ColonySim", "Source", "ColonySim", "Private", "BuildStages.cpp")
SHARED = "BS_Textures"


def names():
    """The piece names the game asks for (pieceName in BuildStages.cpp)."""
    with open(STAGES, encoding="utf-8") as f:
        text = f.read()
    return re.findall(r'"([A-Z][A-Za-z]+)"', text[text.index("kStagesNames"):].split("};", 1)[0])


def main():
    with open(ART, encoding="utf-8") as f:
        art = json.load(f)
    art["buildings"] = [b for b in art["buildings"] if not b.get("art", {}).get("name", "").startswith("BuildSite_")]
    for old in [n for n in art["prep"] if n.startswith("BuildSite_")]:
        del art["prep"][old]
    for piece in names():
        name = "BuildSite_" + piece
        art["prep"][name] = {"kind": "building", "keepOrigin": True, "sharedSlots": SHARED}
        art["buildings"].append({
            "credit": "Claude (our own model; scanned surfaces from Poly Haven and ambientCG, CC0)",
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
        json.dump(art, f, indent=1, ensure_ascii=False)  # the file's own layout (no newline at the end)
    print(f"{len(names())} entries written")


if __name__ == "__main__":
    main()
