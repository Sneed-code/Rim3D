"""The Goliath piloted mech (sneed 2026-12-13, Codex Astra 6.3) into game files, in Blender (art step goliath-prep).

Blender: blender -b --factory-startup -P tools/goliath_prep.py -- <source folder> <out folder>
  source: sneed's Warden_Sprint folder (D:\\AI2\\Models\\PilotMech\\Warden_Sprint), copied to assets/raw/goliath
  out:    assets/raw/codex/Mech_Goliath (not in Git)

Writes:
  Mech_Goliath.glb   the skinned mech (LOD0, 116 bones) with all 44 clips named by their takes (Walk_Fwd, Pilot_Enter, ...)
                     and its three materials (armour, systems, tinted canopy) from the 8K maps cut to 4K. The AnimalArt
                     commandlet imports it (-List=assets/goliath_art.json) into /Game/Rim3D/Generated/Animals/Mech_Goliath.
  Wreck/Wreck_<Piece>_Game.fbx and T_GoliathWreck<Set>_<Map>.png
                     the eight burnt wreck pieces, each in the shared frame, on the charred maps (base colour times
                     0.134, 0.101, 0.084 as the model's README asks); GunArt imports them (-List=assets/goliath_art.json).
  Mech_Goliath_info.json   what was written: the mesh height, the clips, the pieces.
"""
import json
import os
import sys

import bpy

TEX = 4096       # the 8K maps cut to this for the game (VRAM)
WRECK_TEX = 2048
CHAR = (0.134, 0.101, 0.084)


def args():
    a = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if len(a) < 2:
        print("usage: blender -b -P tools/goliath_prep.py -- <source> <out>")
        sys.exit(2)
    return os.path.abspath(a[0]), os.path.abspath(a[1])


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def cut_image(src, dst, size, tint=None, srgb=True):
    """Loads an 8K map, scales it to `size` and saves it as PNG (tinted for the wreck)."""
    import numpy as np
    img = bpy.data.images.load(src)
    img.colorspace_settings.name = "sRGB" if srgb else "Non-Color"
    if img.size[0] != size:
        img.scale(size, size)
    if tint is not None:
        a = np.empty(size * size * 4, dtype=np.float32)
        img.pixels.foreach_get(a)
        a = a.reshape(-1, 4)
        # Tint in linear light: the pixels of an sRGB image read back as sRGB values here, so go linear and back.
        lin = np.where(a[:, :3] <= 0.04045, a[:, :3] / 12.92, ((a[:, :3] + 0.055) / 1.055) ** 2.4)
        lin *= np.array(tint, dtype=np.float32)
        a[:, :3] = np.where(lin <= 0.0031308, lin * 12.92, 1.055 * np.power(np.maximum(lin, 0.0), 1.0 / 2.4) - 0.055)
        img.pixels.foreach_set(a.ravel())
    img.filepath_raw = dst
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)
    print("goliath: wrote", dst)


def fcurve_sets(act):
    """An action's F-curve collections: Blender 4.4+ keeps them in layers, strips and channel bags."""
    layers = getattr(act, "layers", None)
    if layers:
        for layer in layers:
            for strip in layer.strips:
                for bag in getattr(strip, "channelbags", []):
                    yield bag.fcurves
    elif hasattr(act, "fcurves"):
        yield act.fcurves


def which_set(mat_name):
    n = mat_name.lower()
    return "Armor" if "armor" in n or "armour" in n else "Systems"


def build_material(name, maps, canopy=False):
    """A glTF-ready Principled material from cut maps: BC, N (OpenGL), ORM (G rough, B metal), E."""
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")

    def tex(path, srgb):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(path, check_existing=True)
        n.image.colorspace_settings.name = "sRGB" if srgb else "Non-Color"
        return n

    bc = tex(maps["BC"], True)
    nt.links.new(bc.outputs["Color"], bsdf.inputs["Base Color"])
    orm = tex(maps["ORM"], False)
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(orm.outputs["Color"], sep.inputs["Color"])
    nt.links.new(sep.outputs[1], bsdf.inputs["Roughness"])
    nt.links.new(sep.outputs[2], bsdf.inputs["Metallic"])
    nm = tex(maps["N"], False)
    nmap = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(nm.outputs["Color"], nmap.inputs["Color"])
    nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])
    if maps.get("E") and not canopy:
        em = tex(maps["E"], True)
        key = "Emission Color" if "Emission Color" in bsdf.inputs else "Emission"
        nt.links.new(em.outputs["Color"], bsdf.inputs[key])
        if "Emission Strength" in bsdf.inputs:
            bsdf.inputs["Emission Strength"].default_value = 1.0
    if canopy:
        bsdf.inputs["Alpha"].default_value = 0.76
        mat.blend_method = "BLEND" if hasattr(mat, "blend_method") else mat.blend_method
        if hasattr(mat, "surface_render_method"):
            mat.surface_render_method = "BLENDED"
    return mat


def prep_mech(src, out, info):
    clear()
    cut = os.path.join(out, "maps")
    os.makedirs(cut, exist_ok=True)
    maps = {}
    for s in ("Armor", "Systems"):
        maps[s] = {}
        for m in ("BC", "N", "ORM", "E"):
            path = os.path.join(src, "Textures", f"T_PilotMech_{s}_{m}.png")
            if not os.path.exists(path):
                continue
            dst = os.path.join(cut, f"T_Goliath_{s}_{m}.png")
            if not os.path.exists(dst) or os.path.getmtime(dst) < os.path.getmtime(path):
                cut_image(path, dst, TEX, srgb=m in ("BC", "E"))
            maps[s][m] = dst
    bpy.ops.import_scene.fbx(filepath=os.path.join(src, "Warden_Motion.fbx"), use_anim=True, ignore_leaf_bones=False,
                             automatic_bone_orientation=False, use_custom_normals=True)
    arm = next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
    if arm is None:
        print("goliath: ERROR no armature in Warden_Motion.fbx")
        sys.exit(1)
    # The intact model's three slots onto our materials.
    made = {}
    for o in bpy.data.objects:
        if o.type != "MESH":
            continue
        for slot in o.material_slots:
            old = slot.material.name if slot.material else "M_Systems"
            canopy = "canopy" in old.lower()
            key = "Canopy" if canopy else which_set(old)
            if key not in made:
                made[key] = build_material(f"M_Goliath_{key}", maps["Systems" if canopy else key], canopy=canopy)
            slot.material = made[key]
    # Clips by their take names alone ("Armature|Walk_Fwd" -> "Walk_Fwd"), all kept for the export. The Root bone's
    # travel and turn come out of every clip: the sim moves and turns the mech, the clips only move its legs in place.
    clips = []
    stripped = 0
    for act in bpy.data.actions:
        act.name = act.name.split("|")[-1]
        act.use_fake_user = True
        clips.append(act.name)
        for curves in fcurve_sets(act):
            for fc in [fc for fc in curves if fc.data_path.startswith('pose.bones["Root"]')]:
                curves.remove(fc)
                stripped += 1
    info["rootCurvesStripped"] = stripped
    if arm.animation_data is None:
        arm.animation_data_create()
    idle = bpy.data.actions.get("Idle")
    if idle is not None:
        arm.animation_data.action = idle
    bpy.context.view_layer.update()
    zs = [(o.matrix_world @ v.co).z for o in bpy.data.objects if o.type == "MESH" for i, v in enumerate(o.data.vertices) if i % 25 == 0]  # Blender 5.3: no slice steps
    info["heightM"] = round(max(zs) - min(zs), 3) if zs else 0
    info["clips"] = sorted(clips)
    glb = os.path.join(out, "Mech_Goliath.glb")
    bpy.ops.export_scene.gltf(filepath=glb, export_format="GLB", export_animations=True, export_animation_mode="ACTIONS",
                              export_force_sampling=True, export_frame_range=False, export_yup=True, export_apply=False,
                              export_skins=True, export_def_bones=False, export_image_format="AUTO")
    print("goliath: wrote", glb, "height", info["heightM"], "m,", len(clips), "clips")


def prep_wreck(src, out, info):
    clear()
    folder = os.path.join(out, "Wreck")
    os.makedirs(folder, exist_ok=True)
    for s in ("Armor", "Systems"):
        slot = f"GoliathWreck{s}"
        for m, name, srgb in (("BC", "BaseColor", True), ("N", "Normal", False), ("ORM", "ORM", False)):
            path = os.path.join(src, "Textures", f"T_PilotMech_{s}_{m}.png")
            dst = os.path.join(folder, f"T_{slot}_{name}.png")
            if os.path.exists(path) and (not os.path.exists(dst) or os.path.getmtime(dst) < os.path.getmtime(path)):
                cut_image(path, dst, WRECK_TEX, tint=CHAR if m == "BC" else None, srgb=srgb)
    bpy.ops.import_scene.fbx(filepath=os.path.join(src, "PilotMech_Wreck.fbx"), use_anim=False)
    slots = {}
    for s in ("Armor", "Systems"):
        slots[s] = bpy.data.materials.new(f"GoliathWreck{s}")
    pieces = []
    for o in [o for o in bpy.data.objects if o.type == "MESH"]:
        for slot in o.material_slots:
            slot.material = slots[which_set(slot.material.name if slot.material else "Systems")]
        name = o.name.split(".")[0]
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        path = os.path.join(folder, f"{name}_Game.fbx")
        bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"MESH"}, mesh_smooth_type="FACE",
                                 add_leaf_bones=False, bake_anim=False, path_mode="STRIP", use_tspace=True)
        lo = [o.matrix_world @ v.co for v in o.data.vertices]
        c = [sum(p[i] for p in lo) / max(1, len(lo)) for i in range(3)]
        pieces.append({"name": name, "centreM": [round(x, 3) for x in c]})
        print("goliath: wrote", path)
    info["wreck"] = pieces


def main():
    src, out = args()
    os.makedirs(out, exist_ok=True)
    info = {"source": src}
    prep_mech(src, out, info)
    prep_wreck(src, out, info)
    with open(os.path.join(out, "Mech_Goliath_info.json"), "w") as f:
        json.dump(info, f, indent=1)
    print("goliath: done")


main()
