"""Copies the Vanguard warsuit (sneed 2026-12-15, Codex Astra 6.3, tools/astra_suit) from its Astra folder into game
source files (art step vanguard-copy). No Blender needed: Astra wrote game-ready files (BRIEF.md).

  Vanguard.glb                 -> assets/raw/codex/Mech_Vanguard/Mech_Vanguard.glb (skinned suit, 74 clips, 4K maps;
                                  AnimalArt -List=assets/vanguard_art.json)
  Weapons/<W>.fbx, Textures    -> assets/raw/codex/Mech_Vanguard/Weapons/ with maps renamed T_<slot>_BaseColor/Normal/ORM/
                                  Emissive (GunArt "slotTextureDir"; each FBX's one material slot is named Sword, Rifle, ...)
  Wreck/Wreck_<P>.fbx, Textures -> assets/raw/codex/Mech_Vanguard/Wreck/ the same way (slot Char)
  Pawn/Pawn_<Clip>.fbx         -> game/Saved/Mocap/Pilot/, listed (category Pilot) in game/Saved/Mocap/Mixamo/mixamo.json, so
                                  MakeHumanArt -Clips -Only=Pawn_Enter,... makes Mixamo/Pilot/A_Pawn_<Clip> (the pilot
                                  climbing in, out, thrown out, sitting in; authored in the suit's frame)

RIM3D_VANGUARD overrides the source folder. Nothing there (another PC): succeeds if a copy is already in place.
"""
import json
import os
import shutil
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.environ.get("RIM3D_VANGUARD", os.path.join(os.path.expanduser("~"), "OneDrive", "Documents", "ChatGPT", "Models",
                                                       "Rim3D_Codex", "_suit", "Vanguard"))
OUT = os.path.join(ROOT, "assets", "raw", "codex", "Mech_Vanguard")
MOCAP = os.path.join(ROOT, "game", "Saved", "Mocap")
MAPS = {"BC": "BaseColor", "N": "Normal", "ORM": "ORM", "E": "Emissive"}
PAWN = ["Pawn_Enter", "Pawn_Exit", "Pawn_Eject", "Pawn_Pilot"]


def copy(src, dst):
    if os.path.exists(dst) and os.path.getsize(dst) == os.path.getsize(src) and os.path.getmtime(dst) >= os.path.getmtime(src):
        return 0
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copy2(src, dst)
    return 1


def copy_set(sub):
    """FBXs of one folder and their maps T_<slot>_<BC|N|ORM|E>.png as T_<slot>_<BaseColor|Normal|ORM|Emissive>.png."""
    n = 0
    folder = os.path.join(SRC, sub)
    for f in sorted(os.listdir(folder)):
        if f.lower().endswith(".fbx"):
            n += copy(os.path.join(folder, f), os.path.join(OUT, sub, f))
    tex = os.path.join(folder, "Textures")
    for f in sorted(os.listdir(tex)) if os.path.isdir(tex) else []:
        stem, ext = os.path.splitext(f)
        slot, _, kind = stem[2:].rpartition("_")
        if ext.lower() == ".png" and stem.startswith("T_") and kind in MAPS:
            n += copy(os.path.join(tex, f), os.path.join(OUT, sub, f"T_{slot}_{MAPS[kind]}.png"))
    return n


def main():
    have = os.path.exists(os.path.join(OUT, "Mech_Vanguard.glb"))
    if not os.path.exists(os.path.join(SRC, "Vanguard.glb")):
        print(f"vanguard-copy: {SRC} is not here; {'using the copy already in' if have else 'nothing in'} {OUT}")
        return 0 if have else 1
    n = copy(os.path.join(SRC, "Vanguard.glb"), os.path.join(OUT, "Mech_Vanguard.glb"))
    n += copy(os.path.join(SRC, "manifest.json"), os.path.join(OUT, "manifest.json"))
    n += copy_set("Weapons") + copy_set("Wreck")
    made = []
    for name in PAWN:
        src = os.path.join(SRC, "Pawn", name + ".fbx")
        if not os.path.exists(src):
            print("vanguard-copy: missing", src)
            return 1
        dst = os.path.join(MOCAP, "Pilot", name + ".fbx")
        n += copy(src, dst)
        made.append({"name": name, "category": "Pilot", "fbx": dst.replace("\\", "/")})
    manifest_path = os.path.join(MOCAP, "Mixamo", "mixamo.json")
    if not os.path.isfile(manifest_path):
        # A copy without the Mixamo clips (a PR test copy): the suit and its weapons still come in; the pilot sits in
        # the seat pose until the game folder's next update lists the clips (sneed's game has mixamo.json).
        print("vanguard-copy: no", manifest_path, "(no Mixamo clip set here); the pilot's four clips are copied but not listed")
        print(f"vanguard-copy: {n} file(s) copied to {OUT} and {os.path.join(MOCAP, 'Pilot')}")
        return 0
    with open(manifest_path, encoding="utf-8") as fh:
        manifest = json.load(fh)
    names = {m["name"] for m in made}
    manifest["clips"] = [c for c in manifest.get("clips", []) if c.get("name") not in names] + made
    with open(manifest_path, "w", encoding="utf-8") as fh:
        json.dump(manifest, fh, indent=1)
    print(f"vanguard-copy: {n} file(s) copied to {OUT} and {os.path.join(MOCAP, 'Pilot')}; {len(made)} pilot clips listed")
    return 0


sys.exit(main())
