"""Models for the `cloth` tool (docs/design/cloth.md): a GLB in, the tool's own plain file out, and that file back in.

    python3 tools/cloth/model.py <model.glb> <out>
"""
import json
import struct
import sys

import numpy as np

TYPES = {5126: "f4", 5125: "u4", 5123: "u2", 5121: "u1"}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
POINT = 18  # floats: place 3, normal 3, picture 2, cloth 6, colour 4


def read_glb(path):
    """[(slot, points as rows of POINT floats, corners)], metres, z up, axes as the game's importer has them."""
    data = open(path, "rb").read()
    size = struct.unpack("<I", data[12:16])[0]
    root = json.loads(data[20:20 + size])
    raw = data[28 + size:]

    def values(index):
        a = root["accessors"][index]
        view = root["bufferViews"][a["bufferView"]]
        kind = np.dtype("<" + TYPES[a["componentType"]])
        width = WIDTH[a["type"]]
        start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        step = view.get("byteStride", kind.itemsize * width)
        rows = np.ndarray((a["count"], width), kind, raw, start, (step, kind.itemsize))
        out = rows.astype(np.float32)
        return out / np.iinfo(kind).max if a.get("normalized") else out

    parts = []
    for mesh in root["meshes"]:
        for p in mesh["primitives"]:
            at = p["attributes"]
            place = values(at["POSITION"])
            points = np.zeros((len(place), POINT), np.float32)
            points[:, 0:3] = np.c_[place[:, 0], -place[:, 2], place[:, 1]]
            if "NORMAL" in at:
                n = values(at["NORMAL"])
                points[:, 3:6] = np.c_[n[:, 0], -n[:, 2], n[:, 1]]
            if "TEXCOORD_0" in at:
                points[:, 6:8] = values(at["TEXCOORD_0"])
            points[:, 14:18] = 1.0
            if "COLOR_0" in at:
                points[:, 14:17] = values(at["COLOR_0"])[:, :3]
            view = root["accessors"][p["indices"]]
            corners = np.frombuffer(raw, "<" + TYPES[view["componentType"]], view["count"],
                                    root["bufferViews"][view["bufferView"]].get("byteOffset", 0) + view.get("byteOffset", 0))
            parts.append((root["materials"][p["material"]]["name"], points, corners.astype(np.int32)))
    return parts


def write(path, parts):
    with open(path, "wb") as f:
        f.write(struct.pack("<i", len(parts)))
        for slot, points, corners in parts:
            name = slot.encode()
            f.write(struct.pack("<i", len(name)) + name + struct.pack("<i", len(points)) + points.astype("<f4").tobytes())
            f.write(struct.pack("<i", len(corners)) + corners.astype("<i4").tobytes())


def read(path):
    data = open(path, "rb").read()
    at = 4
    parts = []

    def number():
        nonlocal at
        at += 4
        return struct.unpack("<i", data[at - 4:at])[0]

    for _ in range(struct.unpack("<i", data[:4])[0]):
        size = number()
        slot = data[at:at + size].decode()
        at += size
        count = number()
        points = np.frombuffer(data, "<f4", count * POINT, at).reshape(-1, POINT).copy()
        at += count * POINT * 4
        count = number()
        corners = np.frombuffer(data, "<i4", count, at).copy()
        at += count * 4
        parts.append((slot, points, corners))
    return parts


if __name__ == "__main__":
    write(sys.argv[2], read_glb(sys.argv[1]))
