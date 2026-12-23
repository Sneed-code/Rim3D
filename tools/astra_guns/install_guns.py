"""Blender script, art step `astra-guns`: put the guns Astra remade (sneed 2026-12-15, docs/plans/gun-remake.md) where
codex_prep.py reads Codex guns, as rigid parts the game draws today.

  blender -b --factory-startup -P tools/astra_guns/install_guns.py -- <Rim3D_Codex folder> [Gun_X ...]

Astra's guns (<codex>/_backlog/<Gun>/<Gun>/<Gun>.glb, job finished = DONE.txt) are one skinned mesh on a rig, every
vertex fully on one bone, with clips for later reloads. The game draws guns as rigid parts (assets/guns.json "parts"),
so for each gun this script:
  - poses the rig at the first frame of its Fire clip (loaded, ready to fire; a part Astra keeps shrunk until a clip
    needs it, like a jammed casing, collapses and is left out) and bakes the mesh in that pose;
  - splits the mesh into one object per bone, named after the bone (codex_prep keeps the moving ones guns.json names
    and joins the rest into Body);
  - for a gun that reloads (assets/gun_reloads.json, docs/design/reloading.md) also writes RL_Core, the body without the
    parts a reload moves, and one RL_<Part>_P for each of those (a clip that is only there in a reload is baked in the
    pose the file names): the game draws these in place of Body while the gun is being reloaded;
  - turns the S_ and G_ points (bones or empties) into empties, which codex_prep records as sockets;
  - drops the loose spawn models (spare magazine, round, casing) and the rig, and writes
    <codex>/<Gun>/<Gun>.glb (textures embedded). The model there before is kept once as <codex>/<Gun>/_pre_astra/.
A gun whose job is not finished is skipped (the old model stays). Astra's own GLB, with rig and clips, stays in
_backlog for the reload work. Writes <codex>/<Gun>/astra_install.json (parts, points in Unreal cm) for checking.
"""
import json
import os
import re
import shutil
import sys

import bpy
import mathutils

GUNS = ["Gun_AssaultRifle", "Gun_Autopistol", "Gun_BoltActionRifle", "Gun_ChainShotgun", "Gun_ChargeLance",
        "Gun_ChargeRifle", "Gun_DoomsdayLauncher", "Gun_EMPLauncher", "Gun_GrenadeLauncher", "Gun_HeavyChargeBlaster",
        "Gun_HeavySMG", "Gun_HellcatRifle", "Gun_IncendiaryLauncher", "Gun_Incinerator", "Gun_LMG", "Gun_MachinePistol",
        "Gun_Minigun", "Gun_NeedleGun", "Gun_PulseLaser", "Gun_PumpShotgun", "Gun_Revolver", "Gun_SmokeLauncher",
        "Gun_SniperRifle", "Gun_TechShotgun", "Gun_ToxbombLauncher", "Gun_TripleRocketLauncher"]
# The moving parts the game animates today (assets/guns.json "parts"), as Astra bones: part -> bone names, the first
# one the part's pivot. Every gun with a Trigger bone gets a Trigger part; every other bone is joined into Body.
GROUPS = {
    "Gun_Autopistol": {"Magazine": ["Mag", "MagFollower", "MagSpring", "MagRound_"]},
    "Gun_AssaultRifle": {"Magazine": ["Mag", "MagFollower", "MagSpring", "MagRound_"]},
    "Gun_BoltActionRifle": {"Bolt": ["Bolt", "BoltHandle", "Striker", "Extractor"]},
    "Gun_PumpShotgun": {"Pump": ["Pump"]},
    "Gun_Minigun": {"Barrels": ["BarrelCluster"]},
}
RELOADS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "gun_reloads.json")
TINY = 0.0005  # metres: a part this small in every direction is shrunk away in the ready pose


def base(n):
    return re.sub(r"\.\d+$", "", n)


def unreal_cm(v):
    """Blender metres (X forward, Z up, right is -Y) -> the gun frame of guns.json, cm (+Y right)."""
    return [round(v.x * 100, 2), round(-v.y * 100, 2), round(v.z * 100, 2)]


def is_point(n):
    return n.startswith("S_") or n.startswith("G_")


def pose_ready(arm):
    """First frame of Fire (else the rest pose). Returns the clip used."""
    fire = next((a for a in bpy.data.actions if base(a.name) == "Fire"), None)
    if arm.animation_data is None:
        arm.animation_data_create()
    if fire is None:
        arm.animation_data.action = None
        arm.data.pose_position = "REST"
        bpy.context.view_layer.update()
        return "rest"
    arm.data.pose_position = "POSE"
    arm.animation_data.action = fire
    try:
        if fire.slots:
            arm.animation_data.action_slot = fire.slots[0]
    except AttributeError:
        pass
    bpy.context.scene.frame_set(int(fire.frame_range[0]))
    bpy.context.view_layer.update()
    return "Fire"


def pose_at(arm, clip, seconds):
    """The rig `seconds` into a clip."""
    action = next(a for a in bpy.data.actions if base(a.name) == clip)
    arm.animation_data.action = action
    try:
        if action.slots:
            arm.animation_data.action_slot = action.slots[0]
    except AttributeError:
        pass
    fps = bpy.context.scene.render.fps / bpy.context.scene.render.fps_base
    frame = action.frame_range[0] + seconds * fps
    bpy.context.scene.frame_set(int(frame), subframe=frame - int(frame))
    bpy.context.view_layer.update()


def in_part(bones, name):
    return any(name == b or (b.endswith("_") and name.startswith(b)) for b in bones)


def copy_joined(objs, name):
    """Copies of the objects as one object of that name."""
    made = []
    for o in objs:
        c = o.copy()
        c.data = o.data.copy()
        bpy.context.scene.collection.objects.link(c)
        made.append(c)
    if len(made) > 1:
        bpy.ops.object.select_all(action="DESELECT")
        for o in made:
            o.select_set(True)
        bpy.context.view_layer.objects.active = made[0]
        bpy.ops.object.join()
    made[0].name = name
    made[0].data.name = name
    return made[0]


def split_by_bone(obj, bones, groups_from=None):
    """One new object per bone that owns faces (each face goes to its first vertex's strongest group)."""
    import bmesh
    groups = {g.index: g.name for g in (groups_from or obj).vertex_groups}
    owner = []
    for v in obj.data.vertices:
        best, w = None, -1.0
        for g in v.groups:
            if g.weight > w and groups.get(g.group) in bones:
                best, w = groups[g.group], g.weight
        owner.append(best or "Body")
    by = {}
    for p in obj.data.polygons:
        by.setdefault(owner[p.vertices[0]], []).append(p.index)
    made = []
    for bone, faces in by.items():
        bm = bmesh.new()
        bm.from_mesh(obj.data)
        keep = set(faces)
        bm.faces.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.index not in keep], context="FACES")
        loose = [v for v in bm.verts if not v.link_faces]
        bmesh.ops.delete(bm, geom=loose, context="VERTS")
        me = bpy.data.meshes.new(bone)
        bm.to_mesh(me)
        bm.free()
        me.validate(clean_customdata=False)
        for m in obj.data.materials:
            me.materials.append(m)
        o = bpy.data.objects.new(bone, me)
        bpy.context.scene.collection.objects.link(o)
        o.matrix_world = obj.matrix_world.copy()
        made.append(o)
    return made


def group_of(gun, bone):
    groups = {"Trigger": ["Trigger"], **GROUPS.get(gun, {})}
    for part, bones in groups.items():
        if any(bone == b or (b.endswith("_") and bone.startswith(b)) for b in bones):
            return part
    return "Body"


def install(codex, gun):
    job = os.path.join(codex, "_backlog", gun)
    glb = os.path.join(job, gun, f"{gun}.glb")
    if not os.path.exists(os.path.join(job, "DONE.txt")) or not os.path.exists(glb):
        print(f"ASTRAGUNS {gun}: not finished, old model kept")
        return True
    dst_dir = os.path.join(codex, gun)
    dst = os.path.join(dst_dir, f"{gun}.glb")
    note = os.path.join(dst_dir, "astra_install.json")
    with open(RELOADS, encoding="utf-8") as f:
        reload_parts = json.load(f)["guns"].get(gun, {})
    if os.path.exists(note) and os.path.exists(dst):
        with open(note) as f:
            had = json.load(f)
            if had.get("from_mtime") == int(os.path.getmtime(glb)) and had.get("reload_parts", {}) == reload_parts.get("parts", {}):
                print(f"ASTRAGUNS {gun}: up to date")
                return True
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=glb)
    bpy.context.view_layer.update()
    arms = [o for o in bpy.context.scene.objects if o.type == "ARMATURE"]
    if len(arms) != 1:
        print(f"ASTRAGUNS {gun}: {len(arms)} rigs, expected 1; old model kept")
        return False
    arm = arms[0]
    clip = pose_ready(arm)
    bone_names = {b.name for b in arm.data.bones}
    points = {}
    for pb in arm.pose.bones:
        if is_point(pb.name):
            points[pb.name] = (arm.matrix_world @ pb.head).copy()
    for o in bpy.context.scene.objects:
        if o.type == "EMPTY" and is_point(base(o.name)):
            points[base(o.name)] = o.matrix_world.translation.copy()
    pivots = {pb.name: (arm.matrix_world @ pb.head).copy() for pb in arm.pose.bones if not is_point(pb.name)}
    skinned = [o for o in bpy.context.scene.objects if o.type == "MESH" and any(m.type == "ARMATURE" for m in o.modifiers)]
    rigid = [o for o in bpy.context.scene.objects if o.type == "MESH" and o.parent == arm and o.parent_type == "BONE"]
    if not skinned and not rigid:
        print(f"ASTRAGUNS {gun}: no mesh on the rig; old model kept")
        return False
    # The parts that are not there in the ready pose, baked where a clip shows them.
    posed = {}
    for part, at in reload_parts.get("pose", {}).items():
        pose_at(arm, at["clip"], at["at"])
        deps = bpy.context.evaluated_depsgraph_get()
        for o in skinned:
            baked = bpy.data.meshes.new_from_object(o.evaluated_get(deps), preserve_all_data_layers=True, depsgraph=deps)
            whole = bpy.data.objects.new("posed", baked)
            whole.matrix_world = o.matrix_world.copy()
            for piece in split_by_bone(whole, {b.name for b in arm.data.bones}, o):
                if in_part(reload_parts["parts"][part], base(piece.name)):
                    piece.data.transform(piece.matrix_world)
                    piece.matrix_world = mathutils.Matrix.Identity(4)
                    posed.setdefault(part, []).append(piece)
                else:
                    bpy.data.objects.remove(piece, do_unlink=True)
            bpy.data.objects.remove(whole, do_unlink=True)
    if posed:
        pose_ready(arm)
    held = {o for objs in posed.values() for o in objs}
    parts = []
    deps = bpy.context.evaluated_depsgraph_get()
    for o in skinned:
        baked = bpy.data.meshes.new_from_object(o.evaluated_get(deps), preserve_all_data_layers=True, depsgraph=deps)
        o.modifiers.clear()
        o.data = baked
        mw = o.matrix_world.copy()
        o.parent = None
        o.matrix_world = mw
        parts += split_by_bone(o, bone_names)
        bpy.data.objects.remove(o, do_unlink=True)
    for o in rigid:
        mw = o.matrix_world.copy()
        name = o.parent_bone
        o.parent = None
        o.matrix_world = mw
        o.name = name
        parts.append(o)
    for o in list(bpy.context.scene.objects):
        if o not in parts and o not in held:
            bpy.data.objects.remove(o, do_unlink=True)
    kept, gone = [], []
    for o in parts:
        o.data.transform(o.matrix_world)
        o.matrix_world = mathutils.Matrix.Identity(4)
        if not o.data.vertices:
            gone.append(o.name)
            bpy.data.objects.remove(o, do_unlink=True)
            continue
        xs = [v.co for v in o.data.vertices]
        size = max(max(c[i] for c in xs) - min(c[i] for c in xs) for i in range(3))
        if size < TINY:
            gone.append(base(o.name))
            bpy.data.objects.remove(o, do_unlink=True)
        else:
            kept.append(o)
    # The reload's own models: the core and each part it moves.
    final, reload_info = [], {}
    if reload_parts:
        moving = {}
        for o in kept:
            part = next((p for p, bones in reload_parts["parts"].items() if in_part(bones, base(o.name))), None)
            if part:
                moving[base(o.name)] = part
        by_part = dict(posed)
        for o in kept:
            if base(o.name) in moving and moving[base(o.name)] not in posed:
                by_part.setdefault(moving[base(o.name)], []).append(o)
        still = [o for o in kept if base(o.name) not in moving and group_of(gun, base(o.name)) == "Body"]
        for part, objs in [("RL_Core", still)] + [(f"RL_{p}_P", o) for p, o in by_part.items()]:
            made = copy_joined(objs, part)
            final.append(made)
            reload_info[part] = sum(len(p.vertices) - 2 for p in made.data.polygons)
        for part in set(reload_parts["parts"]) - set(by_part):
            print(f"ASTRAGUNS {gun}: no mesh for the reload's {part}")
            return False
        for o in held:
            bpy.data.objects.remove(o, do_unlink=True)
    # One object per game part (Body, Trigger and the gun's GROUPS), each bone's mesh joined into its part.
    names = {}
    for o in kept:
        names.setdefault(group_of(gun, base(o.name)), []).append(o)
    part_info = {}
    for n, objs in names.items():
        lead = {"Trigger": ["Trigger"], **GROUPS.get(gun, {})}.get(n, ["Root"])[0]
        bones = sorted(base(o.name) for o in objs)
        if len(objs) > 1:
            bpy.ops.object.select_all(action="DESELECT")
            for o in objs:
                o.select_set(True)
            bpy.context.view_layer.objects.active = objs[0]
            bpy.ops.object.join()
        objs[0].name = n
        objs[0].data.name = n
        final.append(objs[0])
        part_info[n] = {"pivotCm": unreal_cm(pivots[lead]) if lead in pivots else [0.0, 0.0, 0.0],
                        "bones": bones,
                        "tris": sum(len(p.vertices) - 2 for p in objs[0].data.polygons)}
    for n, p in points.items():
        e = bpy.data.objects.new(n, None)
        e.location = p
        bpy.context.scene.collection.objects.link(e)
    os.makedirs(dst_dir, exist_ok=True)
    backup = os.path.join(dst_dir, "_pre_astra", f"{gun}.glb")
    if os.path.exists(dst) and not os.path.exists(backup) and not os.path.exists(note):
        os.makedirs(os.path.dirname(backup), exist_ok=True)
        shutil.copy2(dst, backup)
        print(f"ASTRAGUNS {gun}: old model kept as {backup}")
    bpy.ops.export_scene.gltf(filepath=dst, export_format="GLB", export_animations=False, export_skins=False,
                              export_apply=True)
    info = {
        "from": os.path.relpath(glb, codex), "from_mtime": int(os.path.getmtime(glb)), "pose": clip,
        "parts": part_info, "reload_parts": reload_parts.get("parts", {}), "reload_tris": reload_info,
        "shrunk": sorted(set(gone)), "points": {n: unreal_cm(p) for n, p in sorted(points.items())},
    }
    with open(note, "w") as f:
        json.dump(info, f, indent=1)
    print(f"ASTRAGUNS {gun}: {len(final)} parts, {len(points)} points, {len(set(gone))} shrunk away ({clip} pose) -> {dst}")
    return True


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if not args:
        print("usage: blender -b --factory-startup -P tools/astra_guns/install_guns.py -- <Rim3D_Codex folder> [Gun ...]")
        sys.exit(2)
    codex, names = args[0], args[1:] or GUNS
    bad = [g for g in names if not install(codex, g)]
    if bad:
        print(f"ASTRAGUNS failed: {', '.join(bad)}")
        sys.exit(1)
    print(f"ASTRAGUNS done: {len(names)}")


main()
