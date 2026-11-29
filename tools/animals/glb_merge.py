"""Joins the skinned meshes of a glb into one mesh, for the animal imports in assets/animal_art.json that name a
`mergeFrom` file.

Why: Sketchfab's FBX conversions split some animals into several skinned meshes on one skin (the WildMesh bear: body,
head, eyes). Unreal imports each as its own skeletal mesh, and the game draws the extra ones on the body's pose, but
these files keep each part in a different unit, so the bear's head came out as a giant grey shape over the map and the
body headless. One mesh with one primitive per part imports as one skeletal mesh with a section per material.

Only the JSON chunk changes: every skinned mesh node on the first skin hands its primitives to the first one and drops
its mesh. The binary chunk is copied as it is.

`"fixBind": true` also rebuilds the broken inverse bind matrices of a file (the capybara): Sketchfab's conversion wrote
every joint no vertex uses (the pelvis, the IK and stretch bones, the bone ends) as a 100 times scale at the origin.
Unreal builds the skeleton's bind pose from those matrices, so the pelvis came in at a hundredth of its size, every
bone under it a hundred times too far out once a clip played: the capybara drew as tree-high pillars. Each such joint
gets the bind pose its parent's bind pose and its own rest transform give; the joints the skin uses keep theirs, so the
mesh is unchanged. Its morph targets go too (its material had no morph usage and drew as the default grey).

  python tools/animals/glb_merge.py            writes each `file` from its `mergeFrom` when missing or older
"""
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LIST = ROOT / "assets" / "animal_art.json"


def _mat_mul(a, b):
    return [[sum(a[r][k] * b[k][c] for k in range(4)) for c in range(4)] for r in range(4)]


def _mat_inverse(m):
    # Gauss-Jordan on a 4x4 (affine, well conditioned).
    a = [row[:] + [1.0 if r == c else 0.0 for c in range(4)] for r, row in enumerate(m)]
    for col in range(4):
        pivot = max(range(col, 4), key=lambda r: abs(a[r][col]))
        a[col], a[pivot] = a[pivot], a[col]
        div = a[col][col]
        a[col] = [v / div for v in a[col]]
        for r in range(4):
            if r != col and a[r][col] != 0.0:
                f = a[r][col]
                a[r] = [v - f * w for v, w in zip(a[r], a[col])]
    return [row[4:] for row in a]


def _node_matrix(node):
    if "matrix" in node:
        m = node["matrix"]
        return [[m[c * 4 + r] for c in range(4)] for r in range(4)]
    tx, ty, tz = node.get("translation", [0.0, 0.0, 0.0])
    x, y, z, w = node.get("rotation", [0.0, 0.0, 0.0, 1.0])
    sx, sy, sz = node.get("scale", [1.0, 1.0, 1.0])
    rot = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
           [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
           [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
    scale = (sx, sy, sz)
    return [[rot[r][0] * scale[0], rot[r][1] * scale[1], rot[r][2] * scale[2], (tx, ty, tz)[r]] for r in range(3)] + [
        [0.0, 0.0, 0.0, 1.0]]


def _column_scale(m):
    return [sum(m[r][c] ** 2 for r in range(3)) ** 0.5 for c in range(3)]


def fix_bind(gltf, binary: bytearray) -> int:
    """Rebuilds the inverse bind matrix of every joint of skin 0 that no vertex uses and whose matrix scales (see the
    module note). Returns how many were rebuilt."""
    skin = gltf["skins"][0]
    joints = skin["joints"]
    acc = gltf["accessors"][skin["inverseBindMatrices"]]
    view = gltf["bufferViews"][acc["bufferView"]]
    base = view.get("byteOffset", 0) + acc.get("byteOffset", 0)

    def read_ibm(k):
        v = struct.unpack_from("<16f", binary, base + 64 * k)
        return [[v[c * 4 + r] for c in range(4)] for r in range(4)]

    def write_ibm(k, m):
        struct.pack_into("<16f", binary, base + 64 * k, *[m[r][c] for c in range(4) for r in range(4)])

    used = set()
    for mesh_node in gltf["nodes"]:
        if mesh_node.get("skin") != 0 or "mesh" not in mesh_node:
            continue
        for prim in gltf["meshes"][mesh_node["mesh"]]["primitives"]:
            attrs = prim["attributes"]
            for set_index in range(4):
                jn, wn = f"JOINTS_{set_index}", f"WEIGHTS_{set_index}"
                if jn not in attrs or wn not in attrs:
                    continue
                ja, wa = gltf["accessors"][attrs[jn]], gltf["accessors"][attrs[wn]]
                jfmt = {5121: "B", 5123: "H"}[ja["componentType"]]
                wfmt = {5126: "f", 5121: "B", 5123: "H"}[wa["componentType"]]
                jv, wv = gltf["bufferViews"][ja["bufferView"]], gltf["bufferViews"][wa["bufferView"]]
                jsize, wsize = struct.calcsize("<4" + jfmt), struct.calcsize("<4" + wfmt)
                jstride, wstride = jv.get("byteStride", jsize), wv.get("byteStride", wsize)
                joff = jv.get("byteOffset", 0) + ja.get("byteOffset", 0)
                woff = wv.get("byteOffset", 0) + wa.get("byteOffset", 0)
                for i in range(ja["count"]):
                    js = struct.unpack_from("<4" + jfmt, binary, joff + i * jstride)
                    ws = struct.unpack_from("<4" + wfmt, binary, woff + i * wstride)
                    used.update(j for j, w in zip(js, ws) if w > 0)

    parent = {}
    for index, node in enumerate(gltf["nodes"]):
        for child in node.get("children", []):
            parent[child] = index
    slot = {node: k for k, node in enumerate(joints)}
    bind = {}  # joint slot -> bind pose matrix (inverse of its inverse bind matrix)
    fixed = 0

    def bind_of(k):
        if k in bind:
            return bind[k]
        ibm = read_ibm(k)
        scale = _column_scale(ibm)
        if k in used or all(abs(s - 1.0) < 1e-3 for s in scale):
            bind[k] = _mat_inverse(ibm)
            return bind[k]
        node = joints[k]
        up = parent.get(node)
        local = _node_matrix(gltf["nodes"][node])
        parent_bind = bind_of(slot[up]) if up in slot else [[1.0 if r == c else 0.0 for c in range(4)] for r in range(4)]
        bind[k] = _mat_mul(parent_bind, local)
        write_ibm(k, _mat_inverse(bind[k]))
        nonlocal fixed
        fixed += 1
        return bind[k]

    for k in range(len(joints)):
        bind_of(k)
    return fixed


def merge(source: Path, target: Path, fix: bool = False) -> str:
    data = source.read_bytes()
    magic, version, _length = struct.unpack_from("<III", data, 0)
    if magic != 0x46546C67:
        return f"{source.name}: not a glb"
    json_len, json_type = struct.unpack_from("<II", data, 12)
    gltf = json.loads(data[20:20 + json_len].decode("utf-8"))
    rest = data[20 + json_len:]
    bin_len, bin_type = struct.unpack_from("<II", rest, 0)
    binary = bytearray(rest[8:8 + bin_len])

    skinned = [node for node in gltf.get("nodes", []) if "mesh" in node and node.get("skin") == 0]
    if len(skinned) < 2 and not fix:
        return f"{source.name}: {len(skinned)} skinned mesh, nothing to join"
    if not skinned:
        return f"{source.name}: no skinned mesh"
    rebuilt = fix_bind(gltf, binary) if fix else 0
    rest = struct.pack("<II", bin_len, bin_type) + bytes(binary) + rest[8 + bin_len:]
    first = gltf["meshes"][skinned[0]["mesh"]]
    for node in skinned[1:]:
        first["primitives"].extend(gltf["meshes"][node["mesh"]]["primitives"])
        del node["mesh"]
        del node["skin"]
    # Morph target weights no longer match the joined primitives.
    first.pop("weights", None)
    for primitive in first["primitives"]:
        primitive.pop("targets", None)

    text = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    text += b" " * ((4 - len(text) % 4) % 4)
    body = struct.pack("<II", len(text), json_type) + text + rest
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(struct.pack("<III", magic, version, 12 + len(body)) + body)
    return f"{source.name}: joined {len(skinned)} skinned meshes, rebuilt {rebuilt} bind poses, into {target.name}"


def main() -> int:
    entries = json.loads(LIST.read_text(encoding="utf-8")).get("imports", [])
    failed = 0
    for entry in entries:
        if "mergeFrom" not in entry:
            continue
        source, target = ROOT / entry["mergeFrom"], ROOT / entry["file"]
        if not source.exists():
            print(f"{entry['model']}: {source} is missing (download it again, assets/manifest.json)")
            failed += 1
            continue
        newest = max(source.stat().st_mtime, Path(__file__).stat().st_mtime)
        if target.exists() and target.stat().st_mtime >= newest:
            print(f"{entry['model']}: {target.name} is up to date")
            continue
        print(f"{entry['model']}: {merge(source, target, bool(entry.get('fixBind')))}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
