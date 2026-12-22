"""Turn the Megascans cliff scans into game models: art step `cliff-scans-models` (docs/design/natural-cliffs.md).

  blender -b --factory-startup -P tools/cliffkit/scan_models.py -- <Rim3D_Codex folder> [--megascans DIR] [Name ...]

Reads <Rim3D_Codex>/Megascans/<group>/<asset>/*.fbx and its 4K maps (Fab, sneed's own licence; never in Git), cuts the
skirt of flat ground off, puts the origin where data/defs/Rules/CliffScans.json measured it, and writes
<Rim3D_Codex>/<Name>/<Name>.glb. Then runs tools/codex_prep.py on assets/cliff_scans_art.json, which the GunArt commandlet
imports from. A GLB newer than its scan is left alone.
"""
import glob
import importlib.util
import json
import os
import sys

import bpy
import mathutils

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def convert(scan, origin, root, out):
    found = glob.glob(os.path.join(root, "*", "*", f"*_{scan}_*.fbx"))
    if not found:
        print(f"CLIFFSCAN {scan}: no FBX under {root}")
        return False
    if os.path.exists(out) and os.path.getmtime(out) >= max(os.path.getmtime(found[0]), os.path.getmtime(__file__)):
        return True
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=found[0])
    ob = max((o for o in bpy.data.objects if o.type == "MESH"), key=lambda o: len(o.data.polygons))
    ob.parent = None
    ob.data.transform(ob.matrix_world)
    ob.matrix_world = mathutils.Matrix.Identity(4)
    MEASURE.cut_skirt(ob.data, wall=not os.path.basename(out).startswith("Talus_"))
    ob.data.transform(mathutils.Matrix.Translation([-v for v in origin]))
    for o in [o for o in bpy.data.objects if o != ob]:
        bpy.data.objects.remove(o)
    name = os.path.splitext(os.path.basename(out))[0]
    ob.name = ob.data.name = name
    mat = bpy.data.materials.new(name)
    if bpy.app.version < (5, 0, 0):
        mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    for kind in ("BaseColor", "Roughness", "Normal"):
        maps = glob.glob(os.path.join(os.path.dirname(found[0]), f"*_{kind}.jpg"))
        if not maps:
            print(f"CLIFFSCAN {scan}: no {kind} map")
            return False
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(maps[0])
        if kind == "BaseColor":
            nt.links.new(tex.outputs[0], bsdf.inputs["Base Color"])
            continue
        tex.image.colorspace_settings.name = "Non-Color"
        if kind == "Roughness":
            split = nt.nodes.new("ShaderNodeSeparateColor")
            nt.links.new(tex.outputs[0], split.inputs[0])
            nt.links.new(split.outputs[1], bsdf.inputs["Roughness"])
        else:
            bump = nt.nodes.new("ShaderNodeNormalMap")
            nt.links.new(tex.outputs[0], bump.inputs["Color"])
            nt.links.new(bump.outputs[0], bsdf.inputs["Normal"])
    ob.data.materials.clear()
    ob.data.materials.append(mat)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    ob.select_set(True)
    bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", use_selection=True, export_image_format="JPEG", export_jpeg_quality=95)
    print(f"CLIFFSCAN {name}: {len(ob.data.polygons)} faces -> {out}", flush=True)
    return True


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    codex = args.pop(0)
    root = os.path.join(codex, "Megascans")
    if "--megascans" in args:
        i = args.index("--megascans")
        root = args[i + 1]
        del args[i:i + 2]
    with open(os.path.join(ROOT, "data", "defs", "Rules", "CliffScans.json"), encoding="utf-8") as f:
        scans = json.load(f)[0]["scans"]
    names = args or list(scans)
    failed = [n for n in names if not convert(scans[n]["scan"], scans[n]["originM"], root, os.path.join(codex, n, n + ".glb"))]
    argv, sys.argv = sys.argv, [sys.argv[0]]  # loading codex_prep.py runs its main(): with no arguments it only prints its usage
    prep = load("cliff_codex_prep", os.path.join(ROOT, "tools", "codex_prep.py"))
    prep.CONFIG = os.path.join(ROOT, "assets", "cliff_scans_art.json")
    sys.argv = [argv[0], "--", codex, *names]
    prep.main()
    if failed:
        print("CLIFFSCAN failed:", ", ".join(failed))
        sys.exit(1)


MEASURE = load("cliff_measure", os.path.join(HERE, "measure_scans.py"))
main()
