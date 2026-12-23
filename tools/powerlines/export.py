"""Power line kit: writes the game's source files (one GLB a piece and its own textures).

    blender -b --factory-startup -P tools/powerlines/export.py -- <textures> <sources> <Rim3D_Codex folder>

<out>/<Name>/<Name>.glb, materials by name only; the kit's own maps go to <out>/BS_Textures beside the building site
kit's (tools/buildsite), which it shares the rest with. Entries in assets/codex_art.json: entries.py. Solid shapes: solids.py.
"""
import os
import shutil
import sys

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit  # noqa: E402


def main():
    tex, src, out = sys.argv[sys.argv.index("--") + 1:][:3]
    kit.rflib.TEX, kit.SRC = "", src
    d = os.path.join(out, "BS_Textures")
    os.makedirs(d, exist_ok=True)
    for n in kit.OWN:
        for k in ("BaseColor", "Normal", "ORM"):
            shutil.copyfile(f"{tex}/T_{n}_{k}.png", f"{d}/T_{n}_{k}.png")
    for name, make in kit.KIT.items():
        bpy.ops.wm.read_factory_settings(use_empty=True)
        ob = make().build()[""]
        os.makedirs(f"{out}/{name}", exist_ok=True)
        bpy.ops.export_scene.gltf(filepath=f"{out}/{name}/{name}.glb", export_format="GLB", export_yup=True, export_materials="EXPORT",
                                  export_image_format="NONE", export_animations=False, export_tangents=False)
        used = sorted(m.name for m in ob.data.materials)
        assert set(used) <= set(kit.OWN + kit.SHARED), used
        print("PIECE", name, sum(len(f.vertices) - 2 for f in ob.data.polygons), [round(v, 2) for v in ob.dimensions], used, flush=True)


if __name__ == "__main__":
    main()
