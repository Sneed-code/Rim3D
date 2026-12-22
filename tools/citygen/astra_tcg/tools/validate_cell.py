"""Validate the exported metre-space part ranges and material payload before delivery."""

import json, struct, io
from pathlib import Path
from PIL import Image
import numpy as np

m = json.load(open("pieces.json"))[0]
path = Path("pieces", m["name"] + ".glb")
s = path.read_bytes()
magic, version, length, n, kind = struct.unpack_from("<4sIIII", s)
assert magic == b"glTF" and version == 2 and length == len(s) and kind == 0x4E4F534A
j = json.loads(s[20 : 20 + n])
buf = memoryview(s)[28 + n :]


def view(i):
    d = j["bufferViews"][i]
    return buf[d["byteOffset"] : d["byteOffset"] + d["byteLength"]]


def attr(i):
    d = j["accessors"][i]
    a = np.frombuffer(view(d["bufferView"]), "<u4" if d["componentType"] == 5125 else "<f4")
    return a.reshape(d["count"], -1)


for im in j["images"]:
    img = Image.open(io.BytesIO(view(im["bufferView"])))
    assert img.size == (2048, 2048)
    img.verify()
assert j["nodes"][0].get("translation", [0, 0, 0]) == m["pivot"]
assert len(j["images"]) == 7
wet_ids = {material["extras"]["wet"] for material in j["materials"]}
assert len(wet_ids) == 1
mask = j["images"][j["textures"][wet_ids.pop()]["source"]]
assert bytes(view(mask["bufferView"])) == Path("textures/T_Cooling_WetMask.png").read_bytes()
assert m["sockets"][0]["name"] == "Mist" and m["sockets"][0]["axis"] == [0, 0, 1]
bounds = []
total = 0
for index, primitive in enumerate(j["meshes"][0]["primitives"]):
    a = {k: attr(i) for k, i in primitive["attributes"].items()}
    co = a["POSITION"]
    uv = a["TEXCOORD_0"]
    normal = a["NORMAL"]
    wet = a["COLOR_1"][:, 2]
    f = attr(primitive["indices"]).reshape(-1, 3)
    assert all(np.isfinite(t).all() for t in a.values())
    assert np.max(abs(np.linalg.norm(normal, axis=1) - 1)) < 1e-5
    assert wet.min() == 0 and wet.max() == 1
    bounds.extend([co.min(axis=0), co.max(axis=0)])
    triangles = co[f]
    cross = np.cross(triangles[:, 1] - triangles[:, 0], triangles[:, 2] - triangles[:, 0])
    assert np.all(np.linalg.norm(cross, axis=1) > 1e-10)
    u = uv[f[:, 1]] - uv[f[:, 0]]
    v = uv[f[:, 2]] - uv[f[:, 0]]
    assert np.all(abs(u[:, 0] * v[:, 1] - u[:, 1] * v[:, 0]) > 1e-10)
    dot = np.sum(cross * normal[f[:, 0]], axis=1)
    assert (dot > 0).all(), (index, np.sum(dot <= 0))
    offset = 0
    for p in m["parts"]:
        if p["primitive"] != index:
            continue
        assert p["first"] == offset and p["count"] > 0
        offset += p["count"]
    assert offset == len(f)
    total += len(f)
    print(j["materials"][index]["name"], len(f), "triangles")
assert total == m["tris"]
bounds = np.asarray(bounds)[:, [0, 2, 1]] * [1, -1, 1]
minimum, maximum = bounds.min(axis=0), bounds.max(axis=0)
np.testing.assert_allclose([minimum, maximum], m["bounds"], atol=1e-5)
np.testing.assert_allclose(maximum - minimum, m["size"], atol=1e-5)
assert minimum[2] < m["sockets"][0]["at"][2] < maximum[2]
print(
    "Validated",
    len(m["parts"]),
    "ranges, surface UVs, geometric winding, normals, exposure and",
    len(j["images"]),
    "maps",
)
