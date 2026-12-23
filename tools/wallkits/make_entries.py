"""Adds the wall kits' pieces to assets/codex_art.json (docs/design/wall-kits.md).

  python tools/wallkits/make_entries.py <walls output folder> [Kit ...]

The folder is where run_walls.ps1 put the Neon and Astra runs (Rim3D_Codex/_walls): <Kit>/kit.json lists every piece
the kit's GLB holds. For each piece P of kit K this writes:
  prep "K_P":      {"kind": "building", "from": "K", "only": "P", "originAt": "P", "keepOrigin": true, "sharedSlots": ...}
                   codex_prep reads Rim3D_Codex/K/K.glb (install copies the GLB there), keeps that one object with its
                   origin (the centre of its nominal box) at 0, and writes the kit's two materials once, shared.
  buildings "K_P": the GunArt entry, /Game/Rim3D/Generated/Buildings/K_P/SM_K_P (UWallKitSubsystem loads that), Nanite on,
                   one simple box for physics.
Entries already there are replaced; other entries are left alone. Run it again after a kit is remade.
"""
import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ART = os.path.join(ROOT, "assets", "codex_art.json")
KITS = os.path.join(ROOT, "assets", "wall_kits.json")
SHARED = "WallKit_Textures"


def pieces_of(folder, kit):
    with open(os.path.join(folder, kit, "kit.json"), encoding="utf-8") as f:
        data = json.load(f)
    found = data.get("pieces", data if isinstance(data, list) else [])
    names = [p["name"] if isinstance(p, dict) else str(p) for p in found]
    # Blender's ".001" copies are not pieces.
    return sorted({re.sub(r"\.\d+$", "", n) for n in names})


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    folder = sys.argv[1]
    with open(KITS, encoding="utf-8") as f:
        kits = list(json.load(f)["kits"])
    wanted = sys.argv[2:] or kits
    with open(ART, encoding="utf-8") as f:
        art = json.load(f)
    added = 0
    for kit in wanted:
        if not os.path.exists(os.path.join(folder, kit, "kit.json")):
            print(f"{kit}: no kit.json, skipped")
            continue
        names = pieces_of(folder, kit)
        # A piece name that is the start of another's ("Log_A" and "Log_AB") would take both objects: refuse.
        for a in names:
            for b in names:
                if a != b and b.startswith(a):
                    print(f"{kit}: piece {a} is the start of {b}; rename one in the GLB")
                    return 1
        art["buildings"] = [b for b in art["buildings"] if not b.get("art", {}).get("name", "").startswith(kit + "_")]
        for piece in names:
            name = f"{kit}_{piece}"
            art["prep"][name] = {"kind": "building", "from": kit, "only": piece, "originAt": piece, "keepOrigin": True,
                                 "sharedSlots": SHARED}
            art["buildings"].append({
                "credit": "Codex Astra 6.3 (our own model)" if kit == "WallKit_Steel" else "Gemini Neon (our own model)",
                "art": {
                    "name": name,
                    "fbx": f"assets/raw/codex/{name}/{name}_Game.fbx",
                    "combine": True,
                    "slotTextureDir": f"assets/raw/codex/{SHARED}",
                    "sharedMaterialDir": "/Game/Rim3D/Generated/WallKits/Materials",
                    "normalOpenGL": True,
                    "nanite": True,
                    "boxCollision": True,
                },
            })
            added += 1
        print(f"{kit}: {len(names)} pieces")
    with open(ART, "w", encoding="utf-8", newline="\n") as f:
        json.dump(art, f, indent=1, ensure_ascii=False)  # the file's own layout (no newline at the end)
    print(f"{added} entries written to {ART}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
