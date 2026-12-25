"""Write the towns' models into the art list the game's update reads (assets/codex_art.json), from the finished kit:
python3 tools/towns/list_art.py <kit folder>

The pieces that carry the sheets' pictures come first, since the others only name them. Run it again after adding a piece."""
import json
import os
import re
import struct
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
LIST = os.path.join(ROOT, "assets", "codex_art.json")
OURS = re.compile(r"(?:(?:TR|PR|CR|LR|RT|TP|TW)_|Apparel_Line)\w+")


def pictures(path):
    with open(path, "rb") as f:
        f.seek(12)
        size = struct.unpack("<I", f.read(4))[0]
        f.seek(20)
        return len(json.loads(f.read(size)).get("images", []))


kit = sys.argv[1]
names = sorted((n for n in os.listdir(kit) if OURS.fullmatch(n)), key=lambda n: (pictures(os.path.join(kit, n, n + ".glb")) == 0, n))
prep = {n: {"kind": "building", "keepOrigin": True, "sharedSlots": "TN_Textures"} for n in names}
art = [{"def": n, "credit": "Claude (our own model); textures: Poly Haven scans (CC0)",
        "art": {"name": n, "fbx": f"assets/raw/codex/{n}/{n}_Game.fbx", "combine": True, "slotTextureDir": "assets/raw/codex/TN_Textures",
                "sharedMaterialDir": "/Game/Rim3D/Generated/Towns/Materials", "normalOpenGL": True, "nanite": True}} for n in names]

for n in names:  # a door is two models: what swings, and what stands
    if n.startswith("TW_D_"):
        prep[n]["parts"] = [f"{n}_Leaf", f"{n}__Frame"]
        a = next(a for a in art if a["def"] == n)["art"]
        a["partFbx"] = [f"assets/raw/codex/{n}/{n}_Leaf_Game.fbx", f"assets/raw/codex/{n}/{n}__Frame_Game.fbx"]
        a["partBoxCollision"] = True


def block(value, deep):
    return "\n".join(" " * deep + ln for ln in json.dumps(value, indent=1).split("\n"))


text = open(LIST, encoding="utf-8").read()
old = json.loads(text)
if any(OURS.fullmatch(n) for n in old["prep"]):  # take the last listing out, line by line, so the rest of the file stays as it is
    text = re.sub(r',\n  "(?:(?:TR|PR|CR|LR|RT|TP|TW)_|Apparel_Line)\w+": \{[^}]*\}', "", text)
    text = re.sub(r',\n  \{\n   "def": "(?:(?:TR|PR|CR|LR|RT|TP|TW)_|Apparel_Line)\w+",(?:\n(?!  \}).*)*\n  \}', "", text)
at = text.index('\n },\n "buildings"')
text = text[:at] + "".join(f',\n  "{n}": ' + block(p, 2).lstrip() for n, p in prep.items()) + text[at:]
end = text.rindex("\n ]")
text = text[:end] + "".join(",\n" + block(a, 2) for a in art) + text[end:]
new = json.loads(text)
assert len(new["prep"]) == len([n for n in old["prep"] if not OURS.fullmatch(n)]) + len(names)
open(LIST, "w", encoding="utf-8").write(text)
print(len(names), "pieces,", sum(1 for n in names if pictures(os.path.join(kit, n, n + ".glb"))), "carry pictures")
