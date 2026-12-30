"""Makes each child's skin, clothes and hair one mesh with three materials (docs/design/town-children.md): Blender writes
them as three skinned meshes on one skin, and Unreal imports those as three (the PC, 2026-12-30: "3 meshes instead of one").
Safe to run again: a file that is one mesh already stays as it is.

  python tools/children/join_parts.py <folder with Child_<name>.glb>
"""
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "animals"))
import glb_merge  # noqa: E402


def read(path):
    data = path.read_bytes()
    size = struct.unpack_from("<I", data, 12)[0]
    return json.loads(data[20:20 + size]), data[20 + size:]


def join(path):
    gltf, _ = read(path)
    if len(gltf["meshes"]) == 1:
        return f"{path.name}: one mesh already"
    said = glb_merge.merge(path, path)
    gltf, rest = read(path)
    used = [node for node in gltf["nodes"] if "mesh" in node]
    if len(used) != 1:
        raise SystemExit(f"{path.name}: {len(used)} meshes are left")
    # The emptied meshes go too, or the importer may still make them.
    gltf["meshes"] = [gltf["meshes"][used[0]["mesh"]]]
    gltf["meshes"][0]["name"] = used[0]["name"] = path.stem.removeprefix("Child_")
    used[0]["mesh"] = 0
    text = json.dumps(gltf, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    path.write_bytes(struct.pack("<IIIII", 0x46546C67, 2, 20 + len(text) + len(rest), len(text), 0x4E4F534A) + text + rest)
    return said


if __name__ == "__main__":
    files = sorted(Path(sys.argv[1]).glob("Child_*.glb"))
    for file in files:
        print(join(file))
    sys.exit(0 if files else 1)
