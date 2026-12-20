"""Glass house art from Codex Astra (docs/design/glass-houses.md "Art"): add the assets/codex_art.json entries for the
pieces the game uses as models, and say which GLBs to copy into sneed's Rim3D_Codex folder.

    python tools/glasshouse/make_entries.py            # writes the entries (idempotent)

The PC copy (done by the thread with folder access): Rim3D_Codex/_glass/<Run>/pieces/<Piece>.glb ->
Rim3D_Codex/GH_<Piece>/GH_<Piece>.glb, then the codex-models and codex-art art steps make
/Game/Rim3D/Generated/Buildings/GH_<Piece>/SM_GH_<Piece>.

Used now: the irrigation unit (the Irrigator def's visual.mesh) and the twelve shards (UGlassHouseSubsystem throws them
when a pane breaks). Frame bars, posts and doors stay procedural or box parts until the subsystem places them.
"""
import json
import os

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CONFIG = os.path.join(ROOT, "assets", "codex_art.json")
CREDIT = "Codex (our own model, GPT 6.3 Astra)"

# (piece, run, def or None, extra prep keys)
PIECES = [("Irrigator", "GH_Break", "Irrigator", {})] + [
    (f"Shard_{i:02d}", "GH_Break", None, {}) for i in range(1, 13)]


def entries():
    for piece, run, def_name, extra in PIECES:
        name = f"GH_{piece}"
        prep = {"kind": "building", "turn": "none", "keepOrigin": True, "drop": [f"{piece}__C"]}
        if def_name:
            prep["def"] = def_name
        prep.update(extra)
        build = {"credit": CREDIT, "art": {"name": name, "fbx": f"assets/raw/codex/{name}/{name}_Game.fbx", "combine": True,
                                           "slotTextureDir": f"assets/raw/codex/{name}", "normalOpenGL": True}}
        if def_name:
            build = {"def": def_name, **build}
        else:
            build = {"title": True, **build}  # not a def's model: made all the same, looked up by its path
        yield name, run, piece, prep, build


def main():
    with open(CONFIG, encoding="utf-8") as f:
        data = json.load(f)
    names = set()
    for name, run, piece, prep, build in entries():
        data["prep"][name] = prep
        names.add(name)
        data["buildings"] = [b for b in data["buildings"] if b.get("art", {}).get("name") != name]
        data["buildings"].append(build)
        print(f"{run}/pieces/{piece}.glb -> Rim3D_Codex/{name}/{name}.glb")
    with open(CONFIG, "w", encoding="utf-8") as f:
        f.write(json.dumps(data, indent=1))
    print(f"{len(names)} entries in {CONFIG}")


if __name__ == "__main__":
    main()
