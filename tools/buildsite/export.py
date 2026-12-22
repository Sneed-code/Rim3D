"""Building site kit: writes the game's source files (one GLB a piece and the shared textures).

    python3 -I tools/buildsite/export.py <this kit's textures> <robotics textures> <Rim3D_Codex folder>

<out>/BuildSite_<Name>/BuildSite_<Name>.glb, materials by name only; their maps go once to <out>/BS_Textures
(tools/codex_prep.py copies them). The entries in assets/codex_art.json: entries.py.
"""
import os
import shutil
import sys

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit  # noqa: E402


def main():
    own, shared, out = sys.argv[1:4]
    kit.rflib.TEX = None
    d = os.path.join(out, "BS_Textures")
    os.makedirs(d, exist_ok=True)
    for folder, names in ((own, kit.OWN), (shared, kit.SHARED)):
        for n in names:
            for k in ("BaseColor", "Normal", "ORM"):
                shutil.copyfile(f"{folder}/T_{n}_{k}.png", f"{d}/T_{n}_{k}.png")
    for name, make in kit.KIT.items():
        bpy.ops.wm.read_factory_settings(use_empty=True)
        ob = make().build()[""]
        full = "BuildSite_" + name
        os.makedirs(f"{out}/{full}", exist_ok=True)
        bpy.ops.export_scene.gltf(filepath=f"{out}/{full}/{full}.glb", export_format="GLB", export_yup=True, export_image_format="NONE",
                                  export_animations=False, export_tangents=False)
        print("PIECE", name, sum(len(f.vertices) - 2 for f in ob.data.polygons), [round(v, 2) for v in ob.dimensions],
              sorted(m.name for m in ob.data.materials), flush=True)


if __name__ == "__main__":
    main()
