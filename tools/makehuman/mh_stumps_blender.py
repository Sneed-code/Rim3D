# Blender side of the stumps-fit art step (mh_stumps_fit.py): builds the body exactly as mh_export.py does, then adds its
# stump ends (mh_stumps.fit_stumps) and writes only them, as garments.
#   blender.exe -b -noaudio --python mh_stumps_blender.py -- <config.json>   (a garments_only config with no garments)
# mh_export.py runs unchanged; a few of its mh_common steps are wrapped so the stumps join in at the right moments: a
# variant build's vertex dump and the base build's morphs take them too (made once, on the finished body: soft and twist
# bones and all), and the export writes them in place of clothes. The clothes' cover is left alone (there are no
# clothes in this build: baking it would empty the real one).
import os
import runpy
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mh_common  # noqa: E402
from mh_stumps import fit_stumps  # noqa: E402

_state = {"stumps": None}


def _log(*a):
    print("[mh_export]", *a, flush=True)


def _rig_and_body():
    rig = next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
    best = None
    for o in bpy.data.objects:
        if o.type != "MESH" or o.name.startswith("G_") or o.parent != rig:
            continue
        groups = {g.name for g in o.vertex_groups}
        if not {"upperarm_l", "thigh_l", "neck_01"} <= groups:
            continue
        if any(k in o.name.lower() for k in ("hair", "pubic", "brow", "lash", "eye", "teeth", "tongue", "jewel", "tail", "ear")):
            continue
        if best is None or len(o.data.vertices) > len(best.data.vertices):
            best = o
    return rig, best


def _stumps(weights):
    if _state["stumps"] is None:
        rig, body = _rig_and_body()
        if rig is None or body is None:
            _log("stumps: no rig or body found")
            _state["stumps"] = []
        else:
            _log("stumps on", body.name, len(body.data.vertices), "vertices")
            _state["stumps"] = fit_stumps(rig, body, weights=weights, log=_log, check=weights)
    return _state["stumps"]


_dump, _add_morphs, _prepare, _export = mh_common.dump_vertices, mh_common.add_morphs, mh_common.prepare_for_unreal, mh_common.export_garments


def _dump_vertices(meshes, path, log=print):
    _dump(list(meshes) + _stumps(weights=False), path, log=log)


def _add_morphs_too(meshes, morphs, **kw):
    _add_morphs(list(meshes) + _stumps(weights=True), morphs, **kw)


def _prepare_too(rig, meshes):
    _prepare(rig, list(meshes) + [s for s in _stumps(weights=True) if s not in meshes])


def _export_stumps(rig, garments, out_dir, log=print):
    _export(rig, _stumps(weights=True), out_dir, log=log)


mh_common.dump_vertices = _dump_vertices
mh_common.add_morphs = _add_morphs_too
mh_common.prepare_for_unreal = _prepare_too
mh_common.export_garments = _export_stumps
mh_common.follow_skin_morphs = lambda *a, **k: None
mh_common.bake_garment_cover = lambda *a, **k: None

runpy.run_path(os.path.join(HERE, "mh_export.py"), run_name="__main__")
