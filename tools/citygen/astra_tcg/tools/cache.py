"""Build one library per kit module for selective append. Never save to the source."""

import bpy, json, struct, os, glob, hashlib
from mathutils import Matrix
import numpy as np
from pathlib import Path

D = bpy.data
root = Path("build/modules").resolve()
root.mkdir(exist_ok=True)
tex = root / "textures"
tex.mkdir(exist_ok=True)


def import_one(path):
    # Externalise identical embedded PNGs once. Detach unused alternate-state
    # geometry before the glTF importer allocates its vertex and corner layers.
    with open(path, "rb") as f:
        f.seek(12)
        j = json.loads(f.read(struct.unpack("<II", f.read(8))[0]))
        f.seek(8, 1)
        start = f.tell()
        for n in j["nodes"]:
            if "__" in n["name"]:
                n.pop("mesh", None)
        for im in j["images"]:
            v = j["bufferViews"][im.pop("bufferView")]
            f.seek(start + v.get("byteOffset", 0))
            raw = f.read(v["byteLength"])
            ext = ".jpg" if im["mimeType"] == "image/jpeg" else ".png"
            p = tex / (im["name"] + "_" + hashlib.sha1(raw).hexdigest()[:10] + ext)
            if not p.exists():
                p.write_bytes(raw)
            im["uri"] = "textures/" + p.name
        size = max(
            v.get("byteOffset", 0) + v["byteLength"]
            for v in j["bufferViews"]
            if "target" in v or v["byteLength"] < 3000000
        )
        size = max(
            size,
            max(
                j["bufferViews"][a["bufferView"]].get("byteOffset", 0)
                + j["bufferViews"][a["bufferView"]]["byteLength"]
                for a in j["accessors"]
                if "bufferView" in a
            ),
        )
        f.seek(start)
        (root / "part.bin").write_bytes(f.read(size))
        j["buffers"][0].update(uri="part.bin", byteLength=size)
        (root / "part.gltf").write_text(json.dumps(j))
    bpy.ops.import_scene.gltf(filepath=str(root / "part.gltf"), import_pack_images=False, merge_vertices=False)


def read(seq, key, count, dtype=np.float32):
    a = np.empty((len(seq), count), dtype)
    seq.foreach_get(key, a.ravel())
    return a


def cluster(mesh):
    # Quantize in metres. Preserve material indices and original loop UVs
    # and corner colours on surviving triangles, including UV chart seams.
    xyz = read(mesh.vertices, "co", 3)
    tri = read(mesh.loops, "vertex_index", 1, np.int32).reshape(-1, 3)
    edge = max(np.ptp(xyz, axis=0))
    pitch = edge / 135
    for i in range(7):
        cells = np.rint(xyz / pitch).astype(np.int64) @ np.array([1, 100000, 10000000000])
        _, idx, inv = np.unique(cells, return_index=True, return_inverse=True)
        t = inv.ravel()[tri]
        a, b, c = t.T
        keep = (a != b) & (a != c) & (b != c)
        if keep.sum() < 8500:
            break
        pitch *= 1.6
    out = D.meshes.new(mesh.name + ".far")
    out.from_pydata(xyz[idx].tolist(), [], t[keep].tolist())
    for m in mesh.materials:
        out.materials.append(m)
    out.polygons.foreach_set("material_index", read(mesh.polygons, "material_index", 1, np.int32)[keep].ravel())
    for uv in mesh.uv_layers:
        u = out.uv_layers.new(name=uv.name)
        u.data.foreach_set("uv", read(uv.data, "uv", 2).reshape(-1, 6)[keep].ravel())
    for col in mesh.color_attributes:
        cc = out.color_attributes.new(name=col.name, type=col.data_type, domain=col.domain)
        data = read(col.data, "color", 4)
        cc.data.foreach_set(
            "color", (data[idx] if col.domain == "POINT" else data.reshape(-1, 12)[keep]).ravel()
        )
    out.update()
    return out


for desc in json.load(open("data/cities/modules.json")).values():
    path = Path(desc["source"])
    name = path.stem
    dst = root / (name + ".blend")
    if dst.exists() and (name != "TC_Cooling" or dst.stat().st_mtime >= path.stat().st_mtime):
        continue
    bpy.ops.wm.read_factory_settings(use_empty=True)
    import_one(path)
    keep = [o for o in D.objects if o.type == "MESH" and "__" not in o.name]
    ob = D.objects[name]
    for o in D.objects:
        o.select_set(o in keep)
    bpy.context.view_layer.objects.active = ob
    if len(keep) > 1:
        bpy.ops.object.join()
    mat = ob.matrix_world.copy()
    ob.parent = None
    ob.data.transform(mat)
    ob.matrix_world = Matrix.Identity(4)
    mesh = ob.data
    mesh.name = name
    far = cluster(mesh)
    print("CACHED", name, len(mesh.polygons), len(far.polygons), len(mesh.materials), flush=True)
    D.libraries.write(str(dst), {mesh, far}, path_remap="RELATIVE_ALL", fake_user=True)
for file in ["part.gltf", "part.bin"]:
    (root / file).unlink(missing_ok=True)
