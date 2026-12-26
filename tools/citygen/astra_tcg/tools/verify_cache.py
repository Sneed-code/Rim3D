"""Re-open the cooked representations and compare them to the supplied GLB contracts."""

import bpy, json, os
import numpy as np
from pathlib import Path

catalog = json.load(open("data/cities/modules.json"))
for name, meta in sorted(catalog.items()):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    with bpy.data.libraries.load(os.path.abspath("build/modules/" + name + ".blend")) as (src, dst):
        dst.meshes = [name, name + ".far"]
    high, far = dst.meshes
    assert len(high.polygons) == meta["tris"] and 0 < len(far.polygons) < len(high.polygons)
    for mesh in dst.meshes:
        assert mesh.uv_layers and len(mesh.materials) > 0
        normals = np.empty(len(mesh.vertices) * 3, np.float32)
        mesh.vertices.foreach_get("normal", normals)
        assert np.isfinite(normals).all() and np.max(abs(normals)) > 0.5
    co = np.empty(len(high.vertices) * 3, np.float32)
    high.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    bounds = meta["bounds"]
    if type(bounds) == dict:
        bounds = [bounds["min"], bounds["max"]]
    error = np.max(abs(np.array([co.min(axis=0), co.max(axis=0)]) - bounds))
    assert error < 0.005, (name, error)
    for im in bpy.data.images:
        if im.filepath:
            assert Path(bpy.path.abspath(im.filepath)).exists(), im.filepath
    print("Verified", name, meta["tris"], len(far.polygons), round(error, 7), flush=True)
