#!/usr/bin/env python3
"""Turns the ready-made pieces a scene uses (scanned Poly Haven props, highway, shop row and street kits) into game models.

    python3 export_borrowed.py --library DIR [DIR ...] --names SR_AC_A,wooden_crate_02,... --out DIR [--part 0/2]
    python3 export_borrowed.py --out DIR --join

Same detail levels and measured solid shapes as export_kit.py, but these keep their own pictures: textures/ holds them, and
borrowed.json says which piece uses which slot and which slot uses which picture. The district art step reads that file.
None of the output goes in Git (it is made again from the libraries)."""
import argparse
import glob
import json
import os
import sys

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_kit  # noqa: E402

EXTENSION = {"JPEG": "jpg", "PNG": "png", "TARGA": "tga", "TIFF": "tif", "OPEN_EXR": "exr"}


def find(folders):
    where = {}
    for folder in folders:
        for path in sorted(glob.glob(os.path.join(folder, "*.blend"))):
            with bpy.data.libraries.load(path) as (src, _):
                for n in src.objects:
                    where.setdefault(n, (path, n))
                if len(src.objects) == 1:
                    where[os.path.splitext(os.path.basename(path))[0]] = (path, src.objects[0])
    return where


def picture(image, folder):
    name = "".join(c if c.isalnum() or c in "_-" else "_" for c in image.name.rsplit(".", 1)[0])
    name += "." + EXTENSION.get(image.file_format, "png")
    path = os.path.join(folder, name)
    if not os.path.exists(path):
        if image.packed_file:
            with open(path, "wb") as f:
                f.write(image.packed_file.data)
        else:
            image.save(filepath=path)
    return name


def look(material, folder):
    """Which picture is what, told by its name; the numbers from the shader."""
    row = {"metal": False}
    if not material.node_tree:
        return row
    for n in material.node_tree.nodes:
        if n.bl_idname == "ShaderNodeBsdfPrincipled":
            row["alpha"] = bool(n.inputs["Alpha"].links)
            row["glass"] = n.inputs["Transmission Weight"].default_value > .5
            row["colour"] = [round(c, 3) for c in n.inputs["Base Color"].default_value[:3]]
            row["rough"] = round(n.inputs["Roughness"].default_value, 3)
            row["glow"] = round(n.inputs["Emission Strength"].default_value, 2)
        if n.bl_idname != "ShaderNodeTexImage" or not n.image:
            continue
        name = n.image.name.lower()
        kind = ("emissive" if "emissi" in name else "nor" if "_nor" in name else "orm" if "rough" in name or "_orm" in name or "_arm" in name
                else "" if "spec" in name else "diff")
        if kind and kind not in row:
            row[kind] = picture(n.image, folder)
            if kind == "orm":
                row["metal"] = "metal" in name or "_orm" in name or "_arm" in name
    return row


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--library", nargs="+", default=[])
    ap.add_argument("--names", default="")
    ap.add_argument("--out", required=True)
    ap.add_argument("--part", default="0/1")
    ap.add_argument("--join", action="store_true")
    a = ap.parse_args()
    folder = os.path.join(a.out, "textures")
    os.makedirs(folder, exist_ok=True)
    if a.join:
        out = {"pieces": {}, "materials": {}}
        for f in sorted(glob.glob(os.path.join(a.out, "borrowed.*.json"))):
            d = json.load(open(f))
            out["pieces"].update(d["pieces"])
            out["materials"].update(d["materials"])
        with open(os.path.join(a.out, "borrowed.json"), "w") as f:
            json.dump(out, f, separators=(",", ":"), sort_keys=True)
        print("pieces", len(out["pieces"]), "materials", len(out["materials"]))
        return
    where = find(a.library)
    part, parts = (int(v) for v in a.part.split("/"))
    out = {"pieces": {}, "materials": {}}
    for name in sorted(a.names.split(","))[part::parts]:
        if name not in where:
            print("MISSING", name)
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        path, real = where[name]
        with bpy.data.libraries.load(path) as (_, dst):
            dst.objects = [real]
        ob = dst.objects[0]
        ob.parent = None
        bpy.context.scene.collection.objects.link(ob)
        ob.data.transform(ob.matrix_basis)
        ob.matrix_basis.identity()
        ob.data.calc_loop_triangles()
        slots = []
        for m in ob.data.materials:
            slot = m.name if m.name.startswith(("SR_", "UR_", "TC_", "CT_")) else "%s_%s" % (name, m.name)
            m.name = slot = slot.replace(".", "_").replace("@", "_")
            slots.append(slot)
            if slot not in out["materials"]:
                out["materials"][slot] = look(m, folder)
        tris = []
        for i, share in enumerate(export_kit.LEVELS):
            low = export_kit.level(ob, share)
            low.data.calc_loop_triangles()
            tris.append(len(low.data.loop_triangles))
            export_kit.export(low, os.path.join(a.out, "%s_LOD%d.glb" % (name, i)))
            bpy.data.objects.remove(low)
        clear = any(out["materials"][s].get("alpha") or out["materials"][s].get("glass") for s in slots)
        out["pieces"][name] = {"box": [round(c, 2) for c in export_kit.box([tuple(v.co) for v in ob.data.vertices])], "tris": tris, "slots": slots,
                               "nanite": not clear and tris[0] > 300, "solid": export_kit.solids(ob.data)}
        print("PIECE", name, tris, len(out["pieces"][name]["solid"]), flush=True)
    with open(os.path.join(a.out, "borrowed.%d.json" % part), "w") as f:
        json.dump(out, f)


if __name__ == "__main__":
    main()
