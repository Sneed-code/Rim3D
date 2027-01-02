# Builds one MakeHuman character with MPFB in a headless Blender and exports it as FBX for Unreal.
#   blender.exe -b -noaudio --python mh_export.py -- <config.json>
# Config: {"out": "...fbx", "macro": {...}, "proxy": "...proxy", "skin": "...mhmat", "clothes": ["...mhclo"],
#          "rig": "game_engine_with_breast"}
import bpy, addon_utils, json, os, sys, traceback

addon_utils.enable("rigify", default_set=True)  # MPFB upgrades older sub-rigs (the ponytail's) with it
addon_utils.enable("bl_ext.user_default.mpfb", default_set=True)
from bl_ext.user_default.mpfb.services.humanservice import HumanService
from bl_ext.user_default.mpfb.services.targetservice import TargetService
from bl_ext.user_default.mpfb.services.exportservice import ExportService
from bl_ext.user_default.mpfb.services.objectservice import ObjectService

cfg_path = sys.argv[sys.argv.index("--") + 1]
cfg = json.load(open(cfg_path, encoding="utf-8"))
repo = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
if not os.path.isabs(cfg["out"]):
    cfg["out"] = os.path.join(repo, cfg["out"])
# {mh_user}: the MakeHuman user data folder (assets you made or downloaded); {mh_system}: MakeHuman's own install.
# Override with the MH_USER_DATA and MH_SYSTEM_DATA environment variables.
places = {
    "repo": repo,
    "mh_user": os.environ.get("MH_USER_DATA", os.path.expanduser("~/OneDrive/Documents/makehuman/v1py3/data")),
    "mh_system": os.environ.get("MH_SYSTEM_DATA", os.path.join(os.environ.get("LOCALAPPDATA", ""), "makehuman-community", "makehuman", "data")),
    "codex": os.environ.get("MH_CHARACTERS", os.path.expanduser("~/Documents/Codex/2026-10-25/dow/outputs")),
    # MPFB's own asset folder (hair, eyes, eyebrows, eyelashes, teeth, skins, clothes).
    "mpfb_targets": os.path.join(os.environ.get("APPDATA", ""), "Blender Foundation", "Blender", "5.2", "extensions", "user_default", "mpfb", "data", "targets"),
    "mpfb": os.environ.get("MPFB_DATA", os.path.join(os.environ.get("APPDATA", ""), "Blender Foundation", "Blender", "5.2", "extensions", ".user", "user_default", "mpfb", "data")),
    # MakeHuman's ARKit face units pack (faceunits01, CC0), fetched by faceunits.py into game/Saved (mh_creator.py).
    "faceunits": os.environ.get("FACEUNITS_DIR", os.path.join(repo, "game", "Saved", "MakeHuman", "_packs", "faceunits01")),
}
def place(path):
    return path.format(**places) if isinstance(path, str) else path
for key in ("proxy", "skin", "mhm"):
    if cfg.get(key):
        cfg[key] = place(cfg[key])
cfg["clothes"] = [place(c) for c in cfg.get("clothes", [])]
# Body parts: {"Hair": "...mhclo", "Eyebrows": ..., "Eyelashes": ..., "Eyes": ..., "Teeth": ...}; materials overrides
# by object or material name ({"eyes": {"color": "...png"}}) and colour tints ({"hair": [r, g, b]}).
cfg["parts"] = {k: place(v) for k, v in cfg.get("parts", {}).items()}
cfg["material_overrides"] = {k: {kk: place(vv) for kk, vv in v.items()} for k, v in cfg.get("material_overrides", {}).items()}

def log(*a):
    print("[mh_export]", *a, flush=True)


sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mh_common import (add_hair_bones, fit_garments, make_rule_garments, lengthen_tops, follow_skin_morphs, export_garments, bake_garment_cover, feather_hair_ends, add_cat_claws, add_cat_ears, flatten_human_ears, make_fur_textures, add_jewellery, write_body_areas, make_wrinkle_map, round_hair_ends, add_genital_bone, add_horns, add_morphs, add_soft_bones, add_body_soft_bones, add_twist_bones, follow_soft_bones, follow_skin_weights, add_tail, add_tusks, dump_vertices,  # noqa: E402
                       fuller_labia, innie_labia, labia_thick, add_labia_bones, grow_pubic_hair, lower_pubic_hair, make_pigment_mask, make_skin_normal, prepare_for_unreal,
                       write_materials)

def mhmesh_target(basemesh, name, folder):
    """A MakeHuman target file moving this base mesh's head (as it is now, every shape key on) onto the MetaHuman head
    assets/mh_headmesh/<name>.place, lined up on this body's own eyes and teeth (mh_headmesh.place_on)."""
    import numpy as np
    import mh_headmesh
    me = basemesh.data
    n = len(me.vertices)
    co = np.empty(n * 3, dtype=np.float64)
    me.vertices.foreach_get("co", co)
    co = co.reshape(n, 3)
    if me.shape_keys:
        blocks = me.shape_keys.key_blocks
        keyed = {}
        for kb in blocks:
            a = np.empty(n * 3, dtype=np.float64)
            kb.data.foreach_get("co", a)
            keyed[kb.name] = a.reshape(n, 3)
        co = keyed[blocks[0].name].copy()
        for kb in list(blocks)[1:]:
            if not kb.mute and kb.value:
                co += kb.value * (keyed[kb.name] - keyed[kb.relative_key.name])
    move, s, R = mh_headmesh.place_on(co, os.path.join(repo, "assets", "mh_headmesh", name + ".place"))
    # Back into MakeHuman's own axes and units, as a target file holds them: R is the base mesh's turn (a quarter turn
    # between MakeHuman's Y up and Blender's Z up, give or take the head's own tilt) and s its scale (the units).
    axes = np.round(R)
    unit = 10.0 ** np.round(np.log10(s))
    mh = move @ axes / unit
    os.makedirs(folder, exist_ok=True)
    path = os.path.join(folder, "_mhmesh_" + name + ".target")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        for i in np.where(np.abs(mh).max(axis=1) > 1e-6)[0]:
            f.write(f"{i} {mh[i, 0]:.5f} {mh[i, 1]:.5f} {mh[i, 2]:.5f}\n")
    log("MetaHuman head", name, f"scale {s:.4f}", f"largest move {np.abs(mh).max():.4f}")
    return path


def mhbody_key(basemesh, rig, name, weight):
    """The MetaHuman body type <name> (mh_bodyform.py) as a shape key on the base mesh, made after the skeleton is fitted
    so the skeleton keeps this body's own joints and only the skin takes the MetaHuman's form."""
    import numpy as np
    import mh_bodyform
    body = mh_bodyform.load(mh_bodyform.ensure(name, log=log))
    me = basemesh.data
    n = len(me.vertices)
    co = np.empty(n * 3, dtype=np.float64)
    me.vertices.foreach_get("co", co)
    co = co.reshape(n, 3)
    if me.shape_keys:
        blocks = me.shape_keys.key_blocks
        basis = np.empty(n * 3, dtype=np.float64)
        blocks[0].data.foreach_get("co", basis)
        co = basis.reshape(n, 3).copy()
        for kb in list(blocks)[1:]:
            if not kb.mute and kb.value:
                a = np.empty(n * 3, dtype=np.float64)
                kb.data.foreach_get("co", a)
                b = np.empty(n * 3, dtype=np.float64)
                kb.relative_key.data.foreach_get("co", b)
                co += kb.value * (a - b).reshape(n, 3)
    to_mesh = basemesh.matrix_world.inverted() @ rig.matrix_world
    ours = {b.name: np.array(to_mesh @ b.head_local) for b in rig.data.bones}
    hips = (ours["thigh_l"] + ours["thigh_r"]) / 2
    up = ours["neck_01"] - hips
    axis = int(np.argmax(np.abs(up)))
    up = np.eye(3)[axis] * np.sign(up[axis])
    unit = 10.0 ** np.round(np.log10(np.linalg.norm(ours["neck_01"] - (ours["foot_l"] + ours["foot_r"]) / 2) / 130.0))
    fs = np.empty(len(me.polygons), dtype=np.int64)
    ft = np.empty(len(me.polygons), dtype=np.int64)
    lv = np.empty(len(me.loops), dtype=np.int64)
    me.polygons.foreach_get("loop_start", fs)
    me.polygons.foreach_get("loop_total", ft)
    me.loops.foreach_get("vertex_index", lv)
    # Skin: MakeHuman's "body" group (helper geometry, joint markers and the like follow their nearest skin point).
    use = np.zeros(n, bool)
    g = basemesh.vertex_groups.get("body")
    if g is not None:
        for v in me.vertices:
            for e in v.groups:
                if e.group == g.index and e.weight > 0.5:
                    use[v.index] = True
    else:
        use[:13380] = True
    keep = use[lv]
    whole = np.logical_and.reduceat(keep, fs) if len(fs) else np.zeros(0, bool)
    fs2, ft2 = fs[whole], ft[whole]
    lv2 = np.concatenate([lv[a:a + t] for a, t in zip(fs2, ft2)])
    fs2 = np.r_[0, np.cumsum(ft2)[:-1]]
    move = mh_bodyform.move(co, fs2, ft2, lv2, ours, body, up=up, unit=unit, use=use, log=log)
    if not me.shape_keys:
        basemesh.shape_key_add(name="Basis", from_mix=False)
    basis = np.empty(n * 3, dtype=np.float64)
    me.shape_keys.key_blocks[0].data.foreach_get("co", basis)
    kb = basemesh.shape_key_add(name="mhbody_" + name, from_mix=False)
    kb.data.foreach_set("co", (basis + move.ravel()).astype(np.float32))
    kb.value = weight
    log("MetaHuman body", name, f"weight {weight}", f"unit {unit}")


def export_smooth(body, out):
    """What is selected, with this body made finer (mh_smooth.py), as <out>_Smooth.fbx; the body itself stays as it was."""
    from mh_smooth import smooth_body
    whole = body.data
    body.data = whole.copy()
    smooth_body(body, log=log)
    out_smooth = os.path.splitext(out)[0] + "_Smooth.fbx"
    bpy.ops.export_scene.fbx(filepath=out_smooth, use_selection=True, object_types={"ARMATURE", "MESH"},
                             apply_scale_options="FBX_SCALE_NONE", add_leaf_bones=False, bake_anim=False,
                             mesh_smooth_type="FACE", use_armature_deform_only=True, path_mode="STRIP", embed_textures=False,
                             axis_forward="-Y", axis_up="Z")
    done, body.data = body.data, whole
    bpy.data.meshes.remove(done)
    log("done", out_smooth)


def finer_garments(rig, body, garments, out_dir, builds):
    """Each garment's own finer level, a copy of it, for the body's (export_smooth): they are drawn together near the camera, so snug
    cloth shows no corners the skin no longer has and no skin comes through. Call before prepare_for_unreal, with the cover made;
    the body is left finer."""
    from mh_build_keys import crotch, lift_in_poses
    from mh_build_poses import cover_bits
    from mh_smooth import Skin, smooth_body
    skin = Skin(body)
    # What a garment need not clear: skin the game hides under it, and the skin between the legs, which cloth doesn't show
    # (mh_build_keys.smooth_over_crotch).
    between = crotch(rig, skin.round(None)[0]) > 0
    cover = os.path.join(out_dir, "cover.png")
    bits = cover_bits(cover, skin.texture[:, None])
    with open(os.path.join(out_dir, "cover.json"), encoding="utf-8") as f:
        which = json.load(f)
    out = []
    for g in garments:
        name = g.get("rim3d_garment") or g.name
        fine = g.copy()
        fine.data = g.data.copy()
        bpy.context.scene.collection.objects.link(fine)
        leave = between | ((bits >> which[name]) & 1 > 0) if name in which else between
        smooth_body(fine, log=log, cloth=True, unit=1.0, skin=skin, leave=leave)
        out.append(fine)
    if builds:
        smooth_body(body, log=log, finer=skin.finer)
        bpy.context.view_layer.update()
        lift_in_poses(rig, body, out, builds, cover, log=log, finer=True)
    return out


def export_finer(rig, garments, finer, out_dir):
    """The copies finer_garments made, as <garment>_Smooth.fbx beside each garment's own file and under its name."""
    for g, fine in zip(garments, finer):
        name = g.get("rim3d_garment") or g.name
        label, g.name = g.name, g.name + "_far"
        fine.name = label
        bpy.ops.object.select_all(action="DESELECT")
        rig.select_set(True)
        fine.select_set(True)
        bpy.context.view_layer.objects.active = rig
        out = os.path.join(out_dir, name, name + "_Smooth.fbx")
        bpy.ops.export_scene.fbx(filepath=out, use_selection=True, object_types={"ARMATURE", "MESH"},
                                 apply_scale_options="FBX_SCALE_NONE", add_leaf_bones=False, bake_anim=False,
                                 mesh_smooth_type="FACE", use_armature_deform_only=True, path_mode="STRIP", embed_textures=False,
                                 axis_forward="-Y", axis_up="Z")
        log("done", out)


try:
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)

    if cfg.get("mhm"):
        # A MakeHuman save file: everything it lists (sliders, proxy, skin, eyes, hair, materials), our skeleton.
        settings = HumanService.get_default_deserialization_settings()
        settings.update({"subdiv_levels": 0, "override_rig": cfg.get("rig", "game_engine_with_breast"), "override_skin_model": "GAMEENGINE",
                         "clothes_deep_search": True, "bodypart_deep_search": True})
        basemesh = HumanService.deserialize_from_mhm(place(cfg["mhm"]), settings)
        rig = ObjectService.find_object_of_type_amongst_nearest_relatives(basemesh, "Skeleton")
        proxy = ObjectService.find_object_of_type_amongst_nearest_relatives(basemesh, "Proxymeshes")
        log("from", cfg["mhm"], "rig", rig.name, len(rig.data.bones), "proxy", proxy.name if proxy else None)
        for line in open(place(cfg["mhm"]), encoding="utf-8", errors="ignore"):
            if line.startswith("skinMaterial "):
                cfg["skin_texture_from"] = line.split(None, 1)[1].strip()
    else:
        basemesh = None
    if basemesh is None:
        macro = TargetService.get_default_macro_info_dict()
        for k, v in cfg.get("macro", {}).items():
            if k == "race":
                macro["race"].update(v)
            else:
                macro[k] = v
        basemesh = HumanService.create_human(macro_detail_dict=macro, scale=0.1)
        log("basemesh", basemesh.name, len(basemesh.data.vertices))
        # Detail targets (MakeHuman's modelling sliders by name, e.g. "l-ear-shape-pointed"), before the skeleton is
        # fitted to the shape.
        # "{mhmesh}/ada" (mh_headmesh.py): a MetaHuman's head in place of this body's own, lined up on its eyes and teeth
        # once every other target is on, so it replaces the face rather than adding to it.
        later = [(n, w) for n, w in cfg.get("targets", {}).items() if n.startswith("{mhmesh}/")]
        # "{mhbody}/f_med_nrw" (mh_bodyform.py): a MetaHuman body type's form, once the skeleton is fitted.
        bodies = [(n, w) for n, w in cfg.get("targets", {}).items() if n.startswith("{mhbody}/")]
        for name, weight in [(n, w) for n, w in cfg.get("targets", {}).items() if not n.startswith(("{mhmesh}/", "{mhbody}/"))]:
            # "folder/name" picks one file under MPFB's targets (the face units come in a set per race).
            # "{faceunits}/jawOpen": one of the ARKit face units (faceunits.py finds it, whatever the pack's layout).
            if name.startswith("{faceunits}/"):
                import faceunits
                path = faceunits.find(places["faceunits"], name.split("/", 1)[1])
            # "{mhfaces}/jawOpen": MetaHuman's version of an ARKit shape on the base mesh (mh_faceshapes.py, in Git).
            elif name.startswith("{mhfaces}/"):
                path = os.path.join(repo, "assets", "mh_faceshapes", name.split("/", 1)[1] + ".target")
            # "{mhrig}/raw_jawOpen": one control or corrective of MetaHuman's whole face rig (mh_facerig.py, in Git).
            elif name.startswith("{mhrig}/"):
                path = os.path.join(repo, "assets", "mh_facerig", name.split("/", 1)[1] + ".target")
            # "{builds}/m_massive": a body build MakeHuman has no slider for (mh_builds.py, in Git).
            elif name.startswith("{builds}/"):
                path = os.path.join(repo, "assets", "mh_builds", name.split("/", 1)[1] + ".target.gz")
            # "{races}/m_orc_head": a race's head, ears, body, hands or feet (mh_races.py, in Git).
            elif name.startswith("{races}/"):
                path = os.path.join(repo, "assets", "mh_races", name.split("/", 1)[1] + ".target.gz")
            # "{people}/00": one way real people's faces differ (people_faces.py, in Git).
            elif name.startswith("{people}/"):
                path = os.path.join(repo, "assets", "people_faces", name.split("/", 1)[1] + ".target.gz")
            # "{uneven}/jaw": one way in which the two sides of a face differ (mh_uneven.py, in Git).
            elif name.startswith("{uneven}/"):
                path = os.path.join(repo, "assets", "mh_uneven", name.split("/", 1)[1] + ".target.gz")
            elif "/" in name:
                path = os.path.join(places["mpfb_targets"], name + ".target.gz")
            else:
                path = TargetService.target_full_path(name)
            if path and os.path.exists(path):
                TargetService.load_target(basemesh, path, weight=weight, name=name.replace("{", "").replace("}", "").replace("/", "_"))
            else:
                log("no such target", name)
        for name, weight in later:
            path = mhmesh_target(basemesh, name.split("/", 1)[1], os.path.dirname(cfg["out"]))
            TargetService.load_target(basemesh, path, weight=weight, name="mhmesh_" + name.split("/", 1)[1])
        if cfg.get("targets"):
            log("targets", len(cfg["targets"]))

        rig = HumanService.add_builtin_rig(basemesh, cfg.get("rig", "game_engine_with_breast"))
        log("rig", rig.name, len(rig.data.bones))
        for name, weight in bodies:
            mhbody_key(basemesh, rig, name.split("/", 1)[1], weight)

        proxy = None
        if cfg.get("proxy"):
            proxy = HumanService.add_mhclo_asset(cfg["proxy"], basemesh, asset_type="Proxymeshes", subdiv_levels=0)
            log("proxy", proxy.name, len(proxy.data.vertices))

        if cfg.get("skin"):
            HumanService.set_character_skin(cfg["skin"], basemesh, bodyproxy=proxy, skin_type="GAMEENGINE")
            cfg["skin_texture_from"] = cfg["skin"]

    # The skin's colour map goes beside the FBX as skin.png (the MakeHumanArt commandlet reads it there).
    if cfg.get("skin_texture_from"):
        import shutil
        for line in open(cfg["skin_texture_from"], encoding="utf-8", errors="ignore"):
            if line.strip().startswith("diffuseTexture"):
                tex = line.split(None, 1)[1].strip()
                if not os.path.isabs(tex):
                    tex = os.path.join(os.path.dirname(cfg["skin_texture_from"]), tex)
                os.makedirs(os.path.dirname(cfg["out"]), exist_ok=True)
                shutil.copyfile(tex, os.path.join(os.path.dirname(cfg["out"]), "skin.png"))
                log("skin texture", tex)
                break
        # MakeHuman skins are colour only: a normal map from the colour map's fine detail (pores, creases).
        skin_png = os.path.join(os.path.dirname(cfg["out"]), "skin.png")
        if cfg.get("skin_normal", True) and os.path.exists(skin_png):
            make_skin_normal(skin_png, os.path.join(os.path.dirname(cfg["out"]), "skin_normal.png"),
                             strength=cfg.get("skin_normal_strength", 6.0), log=log)

    for kind, path in cfg["parts"].items():
        part = HumanService.add_mhclo_asset(path, basemesh, asset_type=kind, subdiv_levels=0, material_type="GAMEENGINE")
        log("part", kind, part.name, len(part.data.vertices))

    # More scalp hair styles (the creator shows one of them): added like clothes, each its own mesh and material.
    for path in [place(h) for h in cfg.get("hairs", [])]:
        h = HumanService.add_mhclo_asset(path, basemesh, asset_type="Clothes", subdiv_levels=0, material_type="GAMEENGINE")
        log("hair style", h.name, len(h.data.vertices))
    for path in cfg.get("clothes", []):
        c = HumanService.add_mhclo_asset(path, basemesh, asset_type="Clothes", subdiv_levels=0, material_type="GAMEENGINE")
        log("clothes", c.name, len(c.data.vertices))
    # Garments the game puts on and takes off (docs/design/clothes-draw.md "MakeHuman bodies"): fitted to this body like
    # clothes, so every creator variant build moves them with its slider, but each is written as an FBX of its own and
    # the body under it stays whole (MakeHuman would cut the skin a garment covers away).
    garments = fit_garments(basemesh, proxy, cfg.get("garments", []), place, log=log)

    # Sub-rigs (the ponytail's bones) are separate armatures: joined into the main skeleton, so the game has one.
    subrigs = [o for o in bpy.data.objects if o.type == "ARMATURE" and o != rig]
    if subrigs:
        for mesh in [o for o in bpy.data.objects if o.type == "MESH"]:
            for m in mesh.modifiers:
                if m.type == "ARMATURE" and m.object in subrigs:
                    m.object = rig
        bpy.ops.object.mode_set(mode="OBJECT") if bpy.context.object and bpy.context.object.mode != "OBJECT" else None
        bpy.ops.object.select_all(action="DESELECT")
        for o in subrigs + [rig]:
            o.hide_set(False)
            o.select_set(True)
        bpy.context.view_layer.objects.active = rig
        with bpy.context.temp_override(active_object=rig, selected_editable_objects=subrigs + [rig], selected_objects=subrigs + [rig]):
            bpy.ops.object.join()
        # A sub-rig's own root hangs from the head (hair) so the skeleton keeps one root.
        main_root = rig.data.bones[0].name
        with bpy.context.temp_override(active_object=rig, object=rig, selected_objects=[rig], selected_editable_objects=[rig]):
            bpy.ops.object.mode_set(mode="EDIT")
            head = rig.data.edit_bones.get("head")
            for bone in rig.data.edit_bones:
                if bone.parent is None and bone.name != main_root and head is not None:
                    bone.use_connect = False
                    bone.parent = head
                    log("sub-rig root", bone.name, "now under head")
            bpy.ops.object.mode_set(mode="OBJECT")
        log("joined sub-rigs into", rig.name, "now", len(rig.data.bones), "bones")

    # Bake the macro shape into the meshes, drop helper geometry and subdivision.
    ExportService.bake_modifiers_remove_helpers(basemesh, bake_masks=True, bake_subdiv=False, remove_helpers=True, also_proxy=True)

    for obj in [o for o in bpy.data.objects if o.type == "MESH"]:
        if obj.data.shape_keys:
            # Mix the shape keys into the mesh: the export is one fixed character.
            obj.shape_key_add(name="__mix", from_mix=True)
            keys = obj.data.shape_keys.key_blocks
            mix = [k.co.copy() for k in keys["__mix"].data] if hasattr(keys["__mix"].data[0], "co") else None
            for i, v in enumerate(obj.data.vertices):
                v.co = keys["__mix"].data[i].co
            bpy.context.view_layer.objects.active = obj
            obj.shape_key_clear()
        for m in list(obj.modifiers):
            if m.type not in ("ARMATURE",):
                obj.modifiers.remove(m)

    body = proxy if proxy else basemesh
    # The Beast-Strain's head: no human ears (the creator's CatHead morph).
    if cfg.get("flatten_ears"):
        flatten_human_ears(rig, body, log=log)
    # The harpy's: the person's own ears drawn out into long points (the creator's HarpyEars morph).
    if cfg.get("long_ears"):
        from mh_long_ears import draw_out_ears
        draw_out_ears(rig, body, log=log, **cfg["long_ears"])
    # Soft tissue bones for jiggle (buttocks; the skeleton has the breast bones) and natural pubic hair.
    if cfg.get("soft_bones", True):
        add_soft_bones(rig, body, log=log)
    if cfg.get("body_soft_bones", True):
        add_body_soft_bones(rig, body, log=log)
    # Twist bones along the upper arms and forearms, so a turned wrist or rolled arm twists the skin evenly along the
    # limb instead of at one joint ("twist_bones": false to leave them out).
    if cfg.get("twist_bones", True):
        add_twist_bones(rig, [body] + list(garments or []), log=log)
    garments = list(garments or []) + make_rule_garments(rig, body, cfg.get("garments", []), log=log)
    # Garments were fitted before the soft bones existed: they take the skin's soft-bone weights, so they jiggle with it.
    if garments:
        lengthen_tops(body, garments, log=log)
        follow_soft_bones(rig, body, garments, log=log)
        follow_skin_weights(rig, body, garments, log=log)
    # Artificial limbs (docs/design/artificial-limbs.md): the Codex models put on this body's own bones, both sides, as
    # garments of their own (a variant build fits them too, for their morphs).
    limbs = []
    if cfg.get("limbs"):
        from mh_limbs import fit_limbs
        limbs = fit_limbs(rig, body, cfg["limbs"], cfg.get("limb_ref_json", ""), cfg.get("limb_ref_glb", ""),
                          weights=not cfg.get("dump_vertices"), log=log)
    if cfg.get("genital_bone"):
        add_genital_bone(rig, body, log=log)
    if cfg.get("labia"):
        fuller_labia(rig, body, amount=cfg["labia"], log=log)  # the creator's genital size on a woman
    if cfg.get("labia_innie"):
        innie_labia(rig, body, amount=cfg["labia_innie"], log=log)  # the creator's innie vulva (inner lips tucked)
    if cfg.get("labia_thick"):
        labia_thick(rig, body, amount=cfg["labia_thick"], log=log)  # the creator's thicker outer lips
    if cfg.get("labia_bones"):
        add_labia_bones(rig, body, log=log)  # the outer lips jiggle (on the base's own shape, before any morph build's)
    for o in [o for o in bpy.data.objects if o.type == "MESH" and "pubic" in o.name.lower()]:
        lower_pubic_hair(o, body, top_share=cfg.get("pubic_top_share", 0.6), above_crotch=cfg.get("pubic_above_crotch", 0.025),
                         width=cfg.get("pubic_width", 1.0), depth=cfg.get("pubic_depth", 0.0), log=log)
    # Long scalp hair: ends in a soft U instead of a straight cut ("round_hair_ends": false to keep it).
    if cfg.get("round_hair_ends", True):
        for o in [o for o in bpy.data.objects if o.type == "MESH" and "long0" in o.name.lower()]:
            round_hair_ends(o, rig, log=log)
    # Long scalp hair swings on bones of its own ("hair_bones": true; the creator's long, bob and braid styles).
    if cfg.get("hair_bones"):
        add_hair_bones(rig, [o for o in bpy.data.objects if o.type == "MESH" and any(k in o.name.lower() for k in ("long0", "bob0", "braid0"))], log=log)
    # Pubic hair grown out of the skin ("pubic_grow": {"female", "count", "style", "length", "width"}) in place of
    # MakeHuman's flat pubic hair card; "pubic_layout" keeps the same hairs across the creator's variants.
    if cfg.get("pubic_grow"):
        for o in [o for o in bpy.data.objects if o.type == "MESH" and "natural_pubic_hair" in o.name.lower()]:
            bpy.data.objects.remove(o, do_unlink=True)
        grow_pubic_hair(rig, body, layout_path=cfg.get("pubic_layout"), log=log, **cfg["pubic_grow"])
        cfg["material_overrides"]["PubicHair"] = {"pubic": True}  # the creator's pubic hair material (density, coverage)
    # Non-human parts made for the body they go on: horns ({"length", "radius", "curl", "color"}) and a tail
    # ({"length", "radius", "bones"}).
    skin_meshes = [body]
    if cfg.get("horns"):
        add_horns(rig, body, log=log, **cfg["horns"])
    if cfg.get("jewellery"):
        add_jewellery(rig, body, female=cfg["jewellery"] == "female", log=log)
    if cfg.get("tusks"):
        add_tusks(rig, body, log=log, **cfg["tusks"])
    if cfg.get("tail"):
        tail = add_tail(rig, body, log=log, **cfg["tail"])
        if tail:
            skin_meshes.append(tail)
            body_mat = next((s.material for s in body.material_slots if s.material), None)
            if body_mat:
                tail.data.materials.append(body_mat)  # the body's own skin
    # Beast-Strain, cat ({"ears": {...}, "claws": {...}, "tail": {...}}): ears on top of the head, claws, a furred tail on
    # the tail bones. The creator shows them (their materials CatFur, CatEarInner, CatClaw) only on the cat kind.
    if cfg.get("cat"):
        cat = cfg["cat"]
        add_cat_ears(rig, body, log=log, **cat.get("ears", {}))
        add_cat_claws(rig, body, log=log, **cat.get("claws", {}))
        cat_tail = add_tail(rig, body, name="CatTail", log=log, **cat.get("tail", {"length": 0.8, "radius": 0.022, "taper": 0.3}))
        if cat_tail:
            cat_tail.data.materials.append(bpy.data.materials.get("CatFur"))

    # With a body proxy the basemesh itself is not exported.
    export = [rig] + [o for o in bpy.data.objects if o.type == "MESH" and (o != basemesh or proxy is None)]
    # The character creator (tools/makehuman/mh_creator.py): a variant build only writes its vertices; the base build
    # takes them as morphs.
    if cfg.get("dump_vertices"):
        dump_vertices([o for o in export if o != rig], cfg["dump_vertices"], log=log)
        sys.exit(0)
    if cfg.get("morphs"):
        # The character's left: one-sided morphs (mh_creator "side") keep their change on one side of the middle line.
        thigh = rig.data.bones.get("thigh_l")
        left_sign = 1.0 if thigh is None or thigh.head_local.x >= 0 else -1.0
        if cfg.get("face_targets") and cfg.get("parts", {}).get("Teeth"):
            import mh_mouth
            stem_teeth = os.path.splitext(os.path.basename(cfg["parts"]["Teeth"]))[0].lower()
            teeth = next(o for o in export if o != rig and stem_teeth in o.name.lower())
            cfg["morphs"] = mh_mouth.carry_teeth(teeth, cfg["parts"]["Teeth"], cfg["morphs"], cfg["face_targets"], cfg["work"], log=log)
        add_morphs([o for o in export if o != rig], cfg["morphs"], left_sign=left_sign, log=log)
        if cfg.get("builds"):
            from mh_build_keys import joints_carry
            joints_carry(rig, [o for o in export if o != rig], cfg["builds"], left_sign=left_sign, log=log)
        if cfg.get("races"):
            from mh_build_keys import races_carry
            races_carry(rig, [o for o in export if o != rig], cfg["races"], log=log)
    # tools/makehuman/mh_garments.py: only the garments are written (the body's own export stays as mh_creator made it).
    if cfg.get("garments_only"):
        garments_out = cfg.get("garments_out") or os.path.join(os.path.dirname(cfg["out"]), "Garments")
        if limbs:
            from mh_limbs import add_own_keys
            add_own_keys(limbs, log=log)
        follow_skin_morphs(body, garments, log=log)  # (a limb's morphs are its own fits to each variant body: add_morphs)
        if cfg.get("builds"):
            from mh_build_keys import lift_off_skin
            lift_off_skin(body, garments, log=log, female=cfg["macro"].get("gender", 0.0) < 0.5)
        import mh_work
        if not cfg.get("dump_fit"):     # (the check measures afresh)
            mh_work.begin("_".join(os.path.normpath(garments_out).split(os.sep)[-2:]))     # CreatorFemale_Garments
        # Corrective morphs that keep the cloth outside the skin at bent joints (mh_bend_shapes.py; the game weights
        # them from the pawn's joints, GarmentBends.h).
        if cfg.get("bend_shapes", True) and garments and not (cfg.get("dump_fit") and os.environ.get("BUILD_CHECK_QUICK")):
            from mh_bend_shapes import add_bend_shapes
            add_bend_shapes(rig, body, garments, log=log)
        bake_garment_cover(body, garments, os.path.join(garments_out, "cover.png"), rig=rig, limbs=bool(limbs), log=log)
        if cfg.get("builds") and not (cfg.get("dump_fit") and os.environ.get("BUILD_CHECK_RAW")):   # (raw: to see what it does)
            from mh_build_keys import lift_in_poses
            lift_in_poses(rig, body, garments, cfg["builds"], os.path.join(garments_out, "cover.png"), log=log)
        if cfg.get("dump_fit"):   # build_check.py measures the fit instead of exporting it
            from mh_build_keys import dump_fit
            dump_fit(rig, body, garments, os.path.join(garments_out, "cover.png"), cfg["dump_fit"], log=log)
            sys.exit(0)
        finer = []
        if cfg.get("smooth_outline") and cfg.get("morphs") and garments:
            finer = finer_garments(rig, body, garments, garments_out, cfg.get("builds"))
        prepare_for_unreal(rig, garments + limbs + finer)
        export_garments(rig, garments + limbs, garments_out, log=log)
        export_finer(rig, garments, finer, garments_out)
        log(mh_work.said())
        if limbs:
            from mh_limbs import write_limb_materials
            for limb in limbs:
                write_limb_materials(limb, os.path.join(garments_out, limb["rim3d_garment"]), log=log)
        sys.exit(0)
    # The builds (docs/design/body-builds.md): the body's own shapes for the suits of armour, and the muscles' fine lines for
    # the skin (muscle_normal.png, picked up by the MakeHumanArt import).
    if cfg.get("builds") and cfg.get("morphs"):
        from mh_build_keys import BODY_FILE, dump_body
        from mh_muscle_map import bake_muscles
        os.makedirs(os.path.dirname(cfg["out"]), exist_ok=True)
        dump_body(rig, body, os.path.join(os.path.dirname(cfg["out"]), BODY_FILE), log=log)
        bake_muscles(basemesh, body, os.path.join(os.path.dirname(cfg["out"]), "muscle_normal.png"), log=log)
    # Where markings go on this body (areas.json, for the creator).
    if cfg.get("body_areas"):
        os.makedirs(os.path.dirname(cfg["out"]), exist_ok=True)
        write_body_areas(rig, body, os.path.join(os.path.dirname(cfg["out"]), "areas.json"), log=log)
    # Wrinkles from the face units ("wrinkles": {group: [morph names]}; RGBA, one group a channel).
    wrinkles = None
    if cfg.get("wrinkles") and cfg.get("morphs"):
        os.makedirs(os.path.dirname(cfg["out"]), exist_ok=True)
        wrinkles = make_wrinkle_map(body, cfg["morphs"], cfg["wrinkles"], os.path.join(os.path.dirname(cfg["out"]), "wrinkles.png"), log=log)
    # The areolae and genitals as a mask for the skin's pigment ("pigment_mask": "female" or "male").
    pigment = None
    if cfg.get("pigment_mask"):
        os.makedirs(os.path.dirname(cfg["out"]), exist_ok=True)
        pigment = make_pigment_mask(rig, body, os.path.join(os.path.dirname(cfg["out"]), "pigment.png"),
                                    female=cfg["pigment_mask"] == "female", log=log)
    bpy.ops.object.select_all(action="DESELECT")
    for o in export:
        o.hide_set(False)
        o.hide_viewport = False
        o.select_set(True)
    bpy.context.view_layer.objects.active = rig
    prepare_for_unreal(rig, [o for o in export if o != rig])
    bpy.ops.object.select_all(action="DESELECT")
    for o in export:
        o.select_set(True)
    log("exporting", [o.name for o in export])
    os.makedirs(os.path.dirname(cfg["out"]), exist_ok=True)
    manifest = write_materials([o for o in export if o != rig and o not in garments], os.path.dirname(cfg["out"]), skin_meshes=skin_meshes,
                               tints=cfg.get("tints", {}), overrides=cfg["material_overrides"])
    # Long hair: the strands end at different lengths instead of one straight cut ("feather_hair_ends": false to keep it).
    if cfg.get("feather_hair_ends", True):
        changed = False
        for entry in manifest.values():
            if "long0" in entry.get("blender", "").lower() and entry.get("color") and os.path.exists(entry["color"]):
                base_name = os.path.splitext(os.path.basename(entry["color"]))[0]
                entry["color"] = feather_hair_ends(entry["color"], os.path.join(os.path.dirname(cfg["out"]), base_name + "_ends.png"), log=log)
                changed = True
        if changed:
            with open(os.path.join(os.path.dirname(cfg["out"]), "materials.json"), "w", encoding="utf-8") as f:
                json.dump(manifest, f, indent=1)
    if cfg.get("cat") and not cfg.get("dump_vertices"):
        fur, fur_normal = make_fur_textures(os.path.dirname(cfg["out"]), log=log)
        for entry in manifest.values():
            if entry.get("blender") == "CatFur":
                entry.update({"color": fur, "normal": fur_normal, "tint": [1.0, 1.0, 1.0]})
        with open(os.path.join(os.path.dirname(cfg["out"]), "materials.json"), "w", encoding="utf-8") as f:
            json.dump(manifest, f, indent=1)
    skin_normal = os.path.join(os.path.dirname(cfg["out"]), "skin_normal.png")
    if (os.path.exists(skin_normal) and cfg.get("skin_normal", True)) or pigment or wrinkles:
        for entry in manifest.values():
            if entry.get("skin") and "normal" not in entry and os.path.exists(skin_normal) and cfg.get("skin_normal", True):
                entry["normal"] = skin_normal
            if entry.get("skin") and pigment:
                entry["pigment"] = pigment
            if entry.get("skin") and wrinkles:
                entry["wrinkles"] = wrinkles
        with open(os.path.join(os.path.dirname(cfg["out"]), "materials.json"), "w", encoding="utf-8") as f:
            json.dump(manifest, f, indent=1)
    for g in garments:
        g.select_set(False)
    import mh_eye_uv
    for o in export:
        if o.type == "MESH" and ("-poly" in o.name.lower() or "eyes" in o.name.lower()):
            mh_eye_uv.mend(o, log=log)
    bpy.ops.export_scene.fbx(filepath=cfg["out"], use_selection=True, object_types={"ARMATURE", "MESH"},
                             apply_scale_options="FBX_SCALE_NONE", add_leaf_bones=False, bake_anim=False,
                             mesh_smooth_type="FACE", use_armature_deform_only=True, path_mode="COPY", embed_textures=False,
                             axis_forward="-Y", axis_up="Z")
    log("done", cfg["out"])
    # The same body with a rounder outline for near the camera ("smooth_outline", mh_smooth.py): written beside this one.
    if cfg.get("smooth_outline") and cfg.get("morphs"):
        export_smooth(body, cfg["out"])
    if garments:
        export_garments(rig, garments, cfg.get("garments_out") or os.path.join(os.path.dirname(cfg["out"]), "Garments"), log=log)
    # The same character with a real MetaHuman head mesh welded on at the neck ("mh_head_topology": the prepared head,
    # tools/makehuman/mh_headtopo.py; mh_creator.py sets it): only the body changes, written as <name>MH/<name>MH.fbx
    # beside this one for the creator's METAHUMAN MESH tick box.
    if cfg.get("mh_head_topology") and cfg.get("morphs") and body.data.shape_keys and "MetaHumanHead" in body.data.shape_keys.key_blocks:
        import shutil
        import mh_headtopo
        stem = lambda part: os.path.splitext(os.path.basename(cfg["parts"].get(part, "")))[0].lower()  # noqa: E731
        meshes = [o for o in export if o != rig and o.type == "MESH"]
        eyes = next(o for o in meshes if stem("Eyes") and stem("Eyes") in o.name.lower())
        teeth = next(o for o in meshes if stem("Teeth") and stem("Teeth") in o.name.lower())
        mh_headtopo.swap_blender(body, eyes, teeth, cfg["mh_head_topology"], log=log)
        name = os.path.splitext(os.path.basename(cfg["out"]))[0] + "MH"
        out_mh = os.path.join(os.path.dirname(os.path.dirname(cfg["out"])), name, name + ".fbx")
        os.makedirs(os.path.dirname(out_mh), exist_ok=True)
        shutil.copyfile(os.path.join(os.path.dirname(cfg["out"]), "materials.json"), os.path.join(os.path.dirname(out_mh), "materials.json"))
        bpy.ops.object.select_all(action="DESELECT")
        for o in export:
            if o not in garments:
                o.select_set(True)
        bpy.ops.export_scene.fbx(filepath=out_mh, use_selection=True, object_types={"ARMATURE", "MESH"},
                                 apply_scale_options="FBX_SCALE_NONE", add_leaf_bones=False, bake_anim=False,
                                 mesh_smooth_type="FACE", use_armature_deform_only=True, path_mode="COPY", embed_textures=False,
                                 axis_forward="-Y", axis_up="Z")
        log("done", out_mh)
        if cfg.get("smooth_outline"):
            export_smooth(body, out_mh)
    elif cfg.get("mh_head_topology"):
        log("MetaHuman head mesh skipped: no MetaHumanHead morph on the body")
    if cfg.get("save_blend"):
        bpy.ops.wm.save_as_mainfile(filepath=cfg["save_blend"])
except Exception:
    traceback.print_exc()
    sys.exit(1)
