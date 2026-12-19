"""Copies sneed's Goliath mech files (Codex Astra 6.3, D:\\AI2\\Models\\PilotMech\\Warden_Sprint) into assets/raw/goliath
(not in Git) for tools/goliath_prep.py (art step goliath-copy). Only the files the game uses: the skinned FBX, the wreck,
the eight maps. RIM3D_GOLIATH overrides the source folder. Nothing to copy (another PC): says so and succeeds if a copy
is already there."""
import os
import shutil
import sys

SRC = os.environ.get("RIM3D_GOLIATH", r"D:\AI2\Models\PilotMech\Warden_Sprint")
DST = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "raw", "goliath")
FILES = ["Warden_Motion.fbx", "PilotMech_Wreck.fbx", "README.md"] + [
    os.path.join("Textures", f"T_PilotMech_{s}_{m}.png") for s in ("Armor", "Systems") for m in ("BC", "N", "ORM", "E")]


def main():
    if not os.path.isdir(SRC):
        have = os.path.exists(os.path.join(DST, "Warden_Motion.fbx"))
        print(f"goliath-copy: {SRC} is not here; {'using the copy already in' if have else 'nothing in'} {DST}")
        return 0 if have else 1
    copied = 0
    for rel in FILES:
        src = os.path.join(SRC, rel)
        dst = os.path.join(DST, rel)
        if not os.path.exists(src):
            print("goliath-copy: missing", src)
            return 1
        if os.path.exists(dst) and os.path.getsize(dst) == os.path.getsize(src) and os.path.getmtime(dst) >= os.path.getmtime(src):
            continue
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copy2(src, dst)
        copied += 1
    print(f"goliath-copy: {copied} file(s) copied to {DST}")
    return 0


sys.exit(main())
