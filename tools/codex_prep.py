"""Blender script: turn the Codex models (tools/codex_assets/) into game files for the GunArt commandlet.

Run from the repo root (Blender 5.x, no window):
  blender -b --factory-startup -P tools/codex_prep.py -- <Rim3D_Codex folder> [Name ...]
With no names it does every model listed in assets/codex_art.json ("prep"), or in the list given as -List=<file>.

For each model it reads <Rim3D_Codex>/<Name>/<Name>.glb and writes assets/raw/codex/<Name>/ (not in Git):
  <Name>_Game.fbx        the mesh, Blender metres; Unreal's FBX import makes it cm and turns Blender -Y into Unreal +Y
  T_<Slot>_BaseColor.png one set per material, the slot named <Name> (one material) or <Name>_<n>; also _Normal (OpenGL),
  T_<Slot>_ORM.png       _ORM (R occlusion, G roughness, B metallic) and _Emissive where the model has them
  <Name>_info.json       sizes, parts, sockets (empties) and material slots in Unreal's frame, cm (Y flipped)

Kinds ("kind" in the prep entry):
  building / item  everything joined into one object named <Name>; turned so the footprint lies in x/y with the height
                   in z (a model saved lying on its side is stood up), its footprint middle at x = y = 0 and its bottom
                   at z = 0. The front faces Blender -Y, which the import makes Unreal +Y: the sim's north, the way
                   building meshes face (docs/design/building-draw.md).
  gun              ("turn": "xz-swap" swaps X and Z about the grip, for bows; "z+90" for a model pointing to -Y) the origin is kept (the firing hand's palm on the grip), +X out of the muzzle; the named "parts" are
                   kept as their own objects and everything else is joined into "Body".
  creature         a rigged, animated creature (the Neon remnants and chitinids): the GLB is copied as it is to
                   assets/raw/codex/<Name>/<Name>.glb for the AnimalArt commandlet (assets/animal_art.json "imports");
                   with "drop" it is read into Blender, those objects deleted and the GLB written again.
  fx               a Codex effect: no model, its flipbook PNGs (T_<Name>_Flipbook.png and extras) copied to
                   assets/raw/codex/<Name>/ for the BlastArt commandlet.
"from": <Model> with "only": <prefix> makes this model out of the objects of another model's GLB whose names start with
the prefix, and "originAt": <object> puts that object's own origin at 0 (the toolkit's tools, two Codex files of 8 each).
"placeGroup" moves a suffix group of objects to a point (the left magnet gauntlet). "keepOrigin": true keeps a building or item's own origin (no centring). "drop" lists objects to leave out (a second copy, a stack).
"cutAbove": <z> leaves out what stands wholly over that height, for a second, lower model of the same piece.
"foot": <z> splits what lies wholly under that height off as the part <Name>_Foot (visual.footMesh, drawn on the ground only).
"dropIslands": [{"object": <prefix>, "belowY": m}] deletes the connected pieces of an object that reach below that Y (the jump pack's harness). Empties are recorded as sockets and not exported.

Moving parts (Neon models, docs/design/neon-assets.md): a building or item with "parts" keeps each named part as its own
object, <Name>_<Part>, exported to its own <Name>_<Part>_Game.fbx next to the body's <Name>_Game.fbx (the rest of the
model), all in the same frame, so a part drawn with no motion sits where it belongs. Every glTF action in the GLB is
sampled frame by frame and written as tracks of each part's motion away from that rest pose, in Unreal's frame (cm),
to <Name>_anims.json and to game/Content/Rim3D/Generated/PropAnims/<Name>.json (not in Git), which the game reads
(PropAnims.h). Guns get the tracks too (their parts stay in the one FBX as before). Actions that move no mesh (a
material that pulses) are listed with no parts.
"""
import json
import math
import os
import re
import struct
import shutil
import sys

import bpy
import mathutils

ROOT = os.getcwd()
OUT = os.path.join(ROOT, "assets", "raw", "codex")
CONFIG = os.path.join(ROOT, "assets", "codex_art.json")
ANIM_OUT = os.path.join(ROOT, "game", "Content", "Rim3D", "Generated", "PropAnims")
# Everything transform_all did to the model since import (stand up, centre), so animation deltas can follow it.
FRAME = [mathutils.Matrix.Identity(4)]
# (sharedSlots folder, slot) whose maps this run has written.
SHARED_WRITTEN = set()


def drop_islands(name, meshes, cut):
    """"dropIslands": [{"object": <prefix>, "belowY": m}]: every connected piece of the object (vertices welded by
    distance first) reaching below that Blender Y, in world space as imported, is deleted. The Neon jump pack's harness
    straps and waist belt (sneed 2026-12-07: "remove the harness ... it creates too many overlap issues with shirts")
    run forward of its back plate towards the wearer (-Y); the pack itself stays behind Y -0.02."""
    import bmesh
    import numpy as np
    for o in meshes:
        if not o.name.startswith(cut["object"]):
            continue
        bm = bmesh.new()
        bm.from_mesh(o.data)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
        bm.faces.ensure_lookup_table()
        island = {}
        count = 0
        for f in bm.faces:
            if f.index in island:
                continue
            island[f.index] = count
            stack = [f]
            while stack:
                a = stack.pop()
                for e in a.edges:
                    for b in e.link_faces:
                        if b.index not in island:
                            island[b.index] = count
                            stack.append(b)
            count += 1
        low = np.full(count, 1e9)
        mw = o.matrix_world
        for f in bm.faces:
            i = island[f.index]
            for v in f.verts:
                low[i] = min(low[i], (mw @ v.co)[1])
        gone = [f for f in bm.faces if low[island[f.index]] < cut["belowY"]]
        bmesh.ops.delete(bm, geom=gone, context="FACES")
        loose = [v for v in bm.verts if not v.link_faces]
        bmesh.ops.delete(bm, geom=loose, context="VERTS")
        bm.to_mesh(o.data)
        bm.free()
        o.data.update()
        print(f"CODEXPREP {name}: {o.name}: {int((low < cut['belowY']).sum())} of {count} pieces below Y {cut['belowY']} dropped ({len(gone)} faces)")


def split_foot(body, name, below):
    """"foot": <z>: the faces wholly under that height leave the model as <Name>_Foot, a part of its own: a wall's band under
    the floor, which only the ground storey shows (upstairs it would stand in the wall below, face on face, and flicker)."""
    import bmesh
    foot = body.copy()
    foot.data = body.data.copy()
    bpy.context.scene.collection.objects.link(foot)
    counts = []
    for o, keep_low in ((body, False), (foot, True)):
        bm = bmesh.new()
        bm.from_mesh(o.data)
        gone = [f for f in bm.faces if all(v.co.z <= below for v in f.verts) != keep_low]
        counts.append(len(bm.faces) - len(gone))
        bmesh.ops.delete(bm, geom=gone, context="FACES")
        bm.to_mesh(o.data)
        bm.free()
        o.data.update()
    foot.name = foot.data.name = f"{name}_Foot"
    print(f"CODEXPREP {name}: foot below {below} split off, {counts[1]} faces, {counts[0]} stay")
    return foot


def cut_above(body, height):
    """"cutAbove": <z>: without what stands wholly over that height (a rail without its post), and without parts of its own."""
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(body.data)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if all(v.co.z >= height for v in f.verts)], context="FACES")
    bm.to_mesh(body.data)
    bm.free()
    body.data.update()


def world_points(objs, m=None):
    """Every vertex in world space (bound_box goes stale after mesh.transform), as an N x 3 array."""
    import numpy as np
    out = []
    for o in objs:
        co = np.empty(len(o.data.vertices) * 3, dtype=np.float64)
        o.data.vertices.foreach_get("co", co)
        co = co.reshape(-1, 3)
        w = np.array((m or mathutils.Matrix.Identity(4)) @ o.matrix_world)
        out.append(co @ w[:3, :3].T + w[:3, 3])
    return np.concatenate(out) if out else np.zeros((1, 3))


def world_bounds(objs):
    pts = world_points(objs)
    return mathutils.Vector(pts.min(axis=0)), mathutils.Vector(pts.max(axis=0))


def unreal_cm(v):
    """A Blender point (m) in Unreal's frame (cm, Y flipped)."""
    return [round(v.x * 100.0, 2), round(-v.y * 100.0, 2), round(v.z * 100.0, 2)]


def unreal_box(lo, hi):
    return {"min": [round(lo.x * 100, 2), round(-hi.y * 100, 2), round(lo.z * 100, 2)],
            "max": [round(hi.x * 100, 2), round(-lo.y * 100, 2), round(hi.z * 100, 2)]}


def apply_all(meshes):
    """Unparent every mesh keeping where it is and bake its transform into the mesh."""
    worlds = {o.name: o.matrix_world.copy() for o in meshes}  # all first: unparenting changes the children's
    for o in meshes:
        world = worlds[o.name]
        o.parent = None
        o.data = o.data.copy() if o.data.users > 1 else o.data
        o.data.transform(world)
        o.matrix_world = mathutils.Matrix.Identity(4)


def transform_all(meshes, empties, m):
    for o in meshes:
        o.data.transform(m)
    for e in empties:
        e["pos"] = m @ e["pos"]
    FRAME[0] = m @ FRAME[0]


def part_of(obj_name, parts):
    """The named part an object belongs to (its name starts with the part's name), or None."""
    return next((p for p in parts if obj_name.startswith(p)), None)


def min_scale(m):
    return min(abs(v) for v in m.to_scale())


def sample_actions(parts, sub=1):
    """Every action, sampled each frame: {action: {"seconds", "fps", "frames": {part: [Matrix world, ...]}}}, the rest
    matrices {part: Matrix} and the bake matrices {part: Matrix} (the pose the part's mesh is baked in: the rest pose,
    or for a part that rests shrunk to nothing, like a spark or a light that pops up, its biggest pose in any action).
    Run straight after the import, before anything is joined or removed: a part's motion can come from an animated parent
    (an empty at its pivot). sub: samples a frame ("animSubframes"; a fast spin about an axis far from the model's origin
    needs more, since the game blends place and turn apart). Leaves every object at its rest pose, except shrunk parts, which are set to their bake pose."""
    scene = bpy.context.scene
    objs = list(scene.objects)
    saved = {}
    for o in objs:
        saved[o.name] = (o.location.copy(), o.rotation_mode, o.rotation_quaternion.copy(), o.rotation_euler.copy(),
                         o.scale.copy())
    tracked = {}
    members = {}
    for o in objs:
        p = part_of(o.name, parts) if o.type == "MESH" else None
        if p:
            members.setdefault(p, []).append(o)
            if p not in tracked or o.name == p:
                tracked[p] = o

    def reset():
        for o in objs:
            ad = o.animation_data
            if ad:
                ad.action = None
                ad.use_nla = False
            loc, mode, quat, eul, scl = saved[o.name]
            o.location = loc
            o.rotation_mode = mode
            o.rotation_quaternion = quat
            o.rotation_euler = eul
            o.scale = scl

    fps = scene.render.fps / (scene.render.fps_base or 1.0)
    out = {}
    for act in list(bpy.data.actions):
        reset()
        users = []
        for o in objs:
            slot = None
            if hasattr(act, "slots"):
                slot = next((s for s in act.slots if s.identifier[2:] == o.name), None)
                if slot is None:
                    continue
            elif not any(fc.data_path for fc in act.fcurves):
                continue
            if not o.animation_data:
                o.animation_data_create()
            o.animation_data.action = act
            if slot is not None:
                o.animation_data.action_slot = slot
            users.append(o.name)
        if not users:
            continue
        start, end = int(math.floor(act.frame_range[0])), int(math.ceil(act.frame_range[1]))
        frames = {p: [] for p in tracked}
        every = {o.name: [] for ms in members.values() for o in ms}
        for f in range(start * sub, end * sub + 1):
            scene.frame_set(f // sub, subframe=(f % sub) / sub)
            for p, o in tracked.items():
                frames[p].append(o.matrix_world.copy())
            for ms in members.values():
                for o in ms:
                    every[o.name].append(o.matrix_world.copy())
        out[act.name] = {"seconds": (end - start) / fps, "fps": fps * sub, "frames": frames, "users": users, "every": every}
    reset()
    scene.frame_set(scene.frame_start)
    bpy.context.view_layer.update()
    rest = {p: o.matrix_world.copy() for p, o in tracked.items()}
    bake = dict(rest)
    for p, o in tracked.items():
        if min_scale(rest[p]) >= 0.05:
            continue
        best = None
        for name, a in out.items():
            for i, m in enumerate(a["frames"][p]):
                if best is None or min_scale(m) > best[0]:
                    best = (min_scale(m), name, i)
        if best is None or best[0] < 0.05:
            print(f"CODEXPREP part {p} is shrunk to nothing in every pose; left out")
            continue
        _, name, i = best
        bake[p] = out[name]["frames"][p][i].copy()
        for m in members[p]:
            m.matrix_world = out[name]["every"][m.name][i]
        print(f"CODEXPREP part {p} rests shrunk (scale {min_scale(rest[p]):.3f}): baked as in {name} frame {i}, hidden at rest")
    bpy.context.view_layer.update()
    return out, rest, bake


def to_unreal(m):
    """A Blender-frame transform (m) as one in Unreal's frame (cm, Y flipped): S M S, translation x 100."""
    s = mathutils.Matrix.Diagonal((1.0, -1.0, 1.0, 1.0))
    u = s @ m @ s
    u.translation = u.translation * 100.0
    return u


def unreal_key(d):
    loc, rot, scl = d.decompose()
    return {"loc": [round(v, 3) for v in loc], "rot": [round(rot.x, 5), round(rot.y, 5), round(rot.z, 5), round(rot.w, 5)],
            "scale": [round(v, 4) for v in scl]}


def rest_poses(rest, bake):
    """Each part's pose when no action plays, as a motion away from its baked mesh (identity unless it rests shrunk)."""
    frame, inv = FRAME[0], FRAME[0].inverted()
    return {p: unreal_key(to_unreal(frame @ (rest[p] @ bake[p].inverted()) @ inv)) for p in rest}


def anim_tracks(sampled, bake, rest):
    """Per action, per part it moves: times and the part's motion away from its baked mesh (delta = now x bake^-1, in
    the model's final frame, then Unreal's), as location cm, rotation quaternion [x, y, z, w] and scale. A part that stays
    at its rest pose all through the action gets no track (so a spark hidden at rest is not forced hidden by every other
    action). Samples a straight blend of their neighbours can rebuild are dropped."""
    frame, inv = FRAME[0], FRAME[0].inverted()
    anims = {}
    for name, a in sampled.items():
        parts = {}
        for p, mats in a["frames"].items():
            r_inv = bake[p].inverted()
            at_rest = to_unreal(frame @ (rest[p] @ r_inv) @ inv).decompose()
            keys = []
            for i, m in enumerate(mats):
                d = to_unreal(frame @ (m @ r_inv) @ inv)
                loc, rot, scl = d.decompose()
                keys.append((i / a["fps"], loc, rot, scl))
            moves = any(((k[1] - at_rest[0]).length > 0.05 or k[2].rotation_difference(at_rest[1]).angle > math.radians(0.1)
                         or (k[3] - at_rest[2]).length > 1e-3) for k in keys)
            if not moves:
                continue
            kept = [keys[0]]
            for i in range(1, len(keys) - 1):
                prev, nxt = kept[-1], keys[i + 1]
                u = (keys[i][0] - prev[0]) / max(nxt[0] - prev[0], 1e-6)
                lerp_loc = prev[1].lerp(nxt[1], u)
                q = prev[2].slerp(nxt[2], u)
                ok = ((lerp_loc - keys[i][1]).length < 0.02 and q.rotation_difference(keys[i][2]).angle < math.radians(0.05)
                      and (prev[3].lerp(nxt[3], u) - keys[i][3]).length < 1e-3
                      and prev[2].rotation_difference(nxt[2]).angle < math.radians(90))
                if not ok:
                    kept.append(keys[i])
            kept.append(keys[-1])
            parts[p] = {
                "t": [round(k[0], 4) for k in kept],
                "loc": [[round(v, 3) for v in k[1]] for k in kept],
                "rot": [[round(k[2].x, 5), round(k[2].y, 5), round(k[2].z, 5), round(k[2].w, 5)] for k in kept],
                "scale": [[round(v, 4) for v in k[3]] for k in kept],
            }
        anims[name] = {"seconds": round(a["seconds"], 4), "parts": parts}
    return anims


def describe_track(tr):
    """One line on how far a part goes: the biggest turn (degrees, about which Unreal axis) and shift (cm)."""
    best_angle, best_axis = 0.0, (0, 0, 0)
    for r in tr["rot"]:
        q = mathutils.Quaternion((r[3], r[0], r[1], r[2]))
        if q.angle > best_angle:
            best_angle, best_axis = q.angle, tuple(round(v, 2) for v in q.axis)
    shift = max(mathutils.Vector(l).length for l in tr["loc"])
    scale = max(max(abs(v - 1.0) for v in s) for s in tr["scale"])
    return f"turn {math.degrees(best_angle):.0f} deg about {best_axis}, shift {shift:.1f} cm, scale {scale:+.2f}, {len(tr['t'])} keys"


def stand_up(meshes, empties, size, force=None):
    """Pick the turn (none, or 90 degrees about X either way) that makes the bounds best match the expected size.
    force ("none", "x-90" or "x+90", the prep entry's "turn") skips the guess, for a model whose height and depth are
    about the same (the hi-tech research bench: 2.0 m tall, 2.2 m deep, so it came in lying on its back)."""
    turns = (("none", mathutils.Matrix.Identity(4)),
             ("x-90", mathutils.Matrix.Rotation(math.radians(-90), 4, "X")),
             ("x+90", mathutils.Matrix.Rotation(math.radians(90), 4, "X")))
    if force:
        rot = dict(turns)[force]
        if force != "none":
            transform_all(meshes, empties, rot)
        return force
    if not size:
        return "none"
    want = mathutils.Vector(size)
    best, best_err = None, 1e9
    for label, rot in turns:
        pts = world_points(meshes, rot)
        ext = list(pts.max(axis=0) - pts.min(axis=0))
        # Footprint may be either way round in x/y; the height must match.
        err = abs(ext[2] - want.z) * 2 + min(abs(ext[0] - want.x) + abs(ext[1] - want.y),
                                               abs(ext[0] - want.y) + abs(ext[1] - want.x))
        if err < best_err - 1e-3:
            best, best_err = (label, rot), err
    if best[0] != "none":
        transform_all(meshes, empties, best[1])
        # x-90 (tried first, so it wins a tie) is the usual case: a model written Z-up into glTF, which is Y-up, comes in
        # with its top towards -Y; turning -90 degrees about X gives back exactly the model as made, front at -Y.
    return best[0]


def show_all():
    """Put every imported object in the view layer. A GLB with more than one glTF scene (the Astra kits: "Intact" and
    "Fracture", the chunks in the second) comes in with the other scenes' objects in collections left out of the view
    layer, and an object there can't be selected or joined (Blender 5.3: "not in View Layer")."""
    layer = bpy.context.view_layer

    def walk(lc):
        lc.exclude = False
        lc.hide_viewport = False
        for c in lc.children:
            walk(c)

    for lc in layer.layer_collection.children:
        walk(lc)
    for c in bpy.data.collections:
        c.hide_viewport = False
        c.hide_select = False
    layer.update()
    for o in bpy.context.scene.objects:
        if layer.objects.get(o.name) is None and bpy.context.scene.collection.objects.get(o.name) is None:
            bpy.context.scene.collection.objects.link(o)
        o.hide_viewport = False
        o.hide_select = False
    layer.update()
    for o in bpy.context.scene.objects:
        if layer.objects.get(o.name) is not None:
            o.hide_set(False)


def join(objs, name):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    j = bpy.context.view_layer.objects.active
    j.name = name
    j.data.name = name
    return j


def image_of(socket):
    """The image feeding a shader input (through normal map / separate colour nodes), or None."""
    seen = set()
    stack = [socket]
    while stack:
        s = stack.pop()
        for link in s.links:
            n = link.from_node
            if n in seen:
                continue
            seen.add(n)
            if n.type == "TEX_IMAGE" and n.image:
                return n.image
            stack.extend(i for i in n.inputs if i.is_linked)
    return None


def pixels(img, size=None):
    import numpy as np
    if size and (img.size[0], img.size[1]) != size:
        img = img.copy()
        img.scale(size[0], size[1])
    a = np.empty(img.size[0] * img.size[1] * 4, dtype=np.float32)
    img.pixels.foreach_get(a)
    return a.reshape(img.size[1], img.size[0], 4)


def save_png(arr, path, colorspace, alpha=False):
    import numpy as np
    h, w = arr.shape[:2]
    img = bpy.data.images.new(os.path.basename(path), w, h, alpha=alpha, float_buffer=False)
    if alpha:
        img.alpha_mode = "CHANNEL_PACKED"  # the colour is kept as it is where it is see-through
    img.colorspace_settings.name = colorspace
    img.pixels.foreach_set(np.ascontiguousarray(arr, dtype=np.float32).ravel())
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)


def see_through(glb):
    """What each material of a GLB that is not solid is, by its name: "Glass" (alphaMode BLEND), "Cutout" (MASK), "Fluid"
    (BLEND and named for a liquid) or "Decal" (BLEND on the sheet SX_Stains). Blender's importer keeps no such mark."""
    with open(glb, "rb") as f:
        head = f.read(20)
        doc = json.loads(f.read(struct.unpack("<I", head[12:16])[0]))
    out = {}
    for m in doc.get("materials", []):
        mode, name = m.get("alphaMode", "OPAQUE"), m.get("name", "")
        if mode == "MASK":
            out[name] = "Cutout"
        elif mode == "BLEND":
            low = name.lower()
            out[name] = "Decal" if name == "SX_Stains" else "Fluid" if "fluid" in low or "liquid" in low else "Glass"
    return out


def base_alphas(glb):
    """The opacity each material of a GLB is given (its base colour factor's fourth number), by its name."""
    with open(glb, "rb") as f:
        head = f.read(20)
        doc = json.loads(f.read(struct.unpack("<I", head[12:16])[0]))
    return {m.get("name", ""): m.get("pbrMetallicRoughness", {}).get("baseColorFactor", [1, 1, 1, 1])[3] for m in doc.get("materials", [])}


def fill_tint(meshes):
    """Every mesh gets one vertex colour layer named "Tint", white where the model had none: Blender's join would
    otherwise fill the missing ones with black."""
    import numpy as np
    for o in meshes:
        layers = o.data.color_attributes
        old = layers.active_color or (layers[0] if len(layers) else None)
        corners = len(o.data.loops)
        col = np.ones(corners * 4, dtype=np.float32)
        if old is not None:
            raw = np.empty(len(old.data) * 4, dtype=np.float32)
            old.data.foreach_get("color", raw)
            if old.domain == "POINT":
                at = np.empty(corners, dtype=np.int32)
                o.data.loops.foreach_get("vertex_index", at)
                raw = raw.reshape(-1, 4)[at].ravel()
            col = raw
        for layer in list(layers):
            layers.remove(layer)
        new = layers.new(name="Tint", type="FLOAT_COLOR", domain="CORNER")
        new.data.foreach_set("color", col)
        layers.active_color = new
        layers.render_color_index = 0


def with_lamps(name, glb):
    """The model with its glowing patches swapped for lamps from the kit, or the file as it came if it has none."""
    import tempfile
    folder = os.path.join(os.path.dirname(os.path.abspath(__file__)), "lamps")
    if folder not in sys.path:
        sys.path.append(folder)
    import fit
    out = os.path.join(tempfile.gettempdir(), "rim3d_lamps", f"{name}.glb")
    try:
        lamps = fit.fit(glb, out, name)
    except (ValueError, KeyError, IndexError) as e:
        print(f"CODEXPREP {name}: lamps left as they are ({type(e).__name__}: {e})")
        return glb
    if lamps:
        print(f"CODEXPREP {name}: {lamps} lamp(s) from the kit")
        return out
    return glb


def write_textures(mat, slot, folder, look=None, alpha=None):
    """T_<slot>_BaseColor / _Normal / _ORM / _Emissive from a glTF-imported material. Returns the files written.
    With a look (see_through) the opacity goes into BaseColor's alpha and the look into T_<slot>_Look.txt for GunArt.
    "alpha" is the opacity to use when vertex colours feed the same input (tinted models)."""
    import numpy as np
    bsdf = next((n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None) if mat and mat.use_nodes else None
    files = {}
    if not bsdf:
        return files
    base = image_of(bsdf.inputs["Base Color"])
    normal = image_of(bsdf.inputs["Normal"])
    rough = image_of(bsdf.inputs["Roughness"])
    metal = image_of(bsdf.inputs["Metallic"])
    emit = image_of(bsdf.inputs["Emission Color"]) if "Emission Color" in bsdf.inputs else None
    occl = None
    for n in mat.node_tree.nodes:  # the glTF importer keeps occlusion in a "glTF Material Output"/"glTF Settings" group
        if n.type == "GROUP" and n.node_tree and "glTF" in n.node_tree.name and "Occlusion" in n.inputs:
            occl = image_of(n.inputs["Occlusion"])
    stem = os.path.join(folder, f"T_{slot}_")
    if base:
        arr = pixels(base)
    else:
        arr = np.tile(np.array(list(bsdf.inputs["Base Color"].default_value), dtype=np.float32), (4, 4, 1))
    if os.path.exists(stem + "Look.txt"):
        os.remove(stem + "Look.txt")
    if look:
        opacity = bsdf.inputs["Alpha"]
        if alpha is not None:
            arr = arr.copy()
            arr[..., 3] = alpha
        elif not opacity.is_linked:
            arr[..., 3] = opacity.default_value
        with open(stem + "Look.txt", "w") as f:
            f.write(look)
        files["look"] = stem + "Look.txt"
    save_png(arr, stem + "BaseColor.png", "sRGB", alpha=bool(look))
    files["baseColor"] = stem + "BaseColor.png"
    if normal:
        save_png(pixels(normal), stem + "Normal.png", "Non-Color")
        files["normal"] = stem + "Normal.png"
    ref = rough or metal or occl
    if ref:
        size = (ref.size[0], ref.size[1])
        h, w = size[1], size[0]
        orm = np.ones((h, w, 4), dtype=np.float32)
        orm[..., 1] = pixels(rough, size)[..., 1] if rough else bsdf.inputs["Roughness"].default_value
        orm[..., 2] = pixels(metal, size)[..., 2] if metal else bsdf.inputs["Metallic"].default_value
        orm[..., 0] = pixels(occl, size)[..., 0] if occl else 1.0
        save_png(orm, stem + "ORM.png", "Non-Color")
        files["orm"] = stem + "ORM.png"
    if emit:
        save_png(pixels(emit), stem + "Emissive.png", "sRGB")
        files["emissive"] = stem + "Emissive.png"
    return files


def pivots_by_part(pivots, part):
    """The rest origin of a part's own object (the exact name, else the first that starts with it)."""
    if part in pivots:
        return {part: pivots[part]}
    hit = next((k for k in pivots if k.startswith(part)), None)
    return {part: pivots[hit]} if hit else {}


def prep(src_root, name, entry):
    if entry["kind"] == "fx":
        # A Codex effect (batch 19): flipbook pictures, no model. The PNGs are copied as they are for the BlastArt
        # commandlet, which makes them into additive sprite materials (docs/design/blast-draw.md).
        src = os.path.join(src_root, name)
        pngs = [f for f in os.listdir(src) if f.lower().endswith(".png")] if os.path.isdir(src) else []
        if not any(f.endswith("_Flipbook.png") for f in pngs):
            print(f"CODEXPREP {name}: no T_{name}_Flipbook.png in {src}")
            return False
        out = os.path.join(OUT, name)
        os.makedirs(out, exist_ok=True)
        for f in pngs:
            shutil.copyfile(os.path.join(src, f), os.path.join(out, f))
        print(f"CODEXPREP {name}: effect, {len(pngs)} picture(s) copied -> {out}")
        return True
    bpy.ops.wm.read_factory_settings(use_empty=True)
    # "from": the model is one object of another model's file (the toolkit's tool sets, batch 21): read
    # <from>/<from>.glb, keep only the objects (and empties) whose name starts with "only", and with "originAt" move
    # that object's own origin (the brief's grip) to 0.
    src_name = entry.get("from", name)
    glb = os.path.join(src_root, src_name, f"{src_name}.glb")
    # "file": a repainted copy kept beside the first one (tools/lab_grave/unstripe.py); until it is there the first one is used.
    if entry.get("file"):
        newer = os.path.join(src_root, src_name, entry["file"])
        if os.path.exists(newer):
            glb = newer
        else:
            print(f"CODEXPREP {name}: no {entry['file']} yet, using {src_name}.glb")
    if not os.path.exists(glb):
        print(f"CODEXPREP {name}: no {glb}")
        return False
    kind = entry["kind"]
    # Flat glowing discs and balls become real lamps (tools/lamps, docs/design/lamps.md); "lamps": false leaves a model as it is.
    if entry.get("lamps", True):
        glb = with_lamps(name, glb)
    if kind == "creature":
        out = os.path.join(OUT, name)
        os.makedirs(out, exist_ok=True)
        drop = entry.get("drop", [])
        if not drop:
            shutil.copyfile(glb, os.path.join(out, f"{name}.glb"))
            print(f"CODEXPREP {name}: creature, GLB copied -> {out}")
            return True
        # A stray object left in the file (the Neon mechs' 1 m "Icosphere", batch 16): imported, deleted, written again
        # with the exporter's defaults (armature, skin and every action kept).
        bpy.ops.import_scene.gltf(filepath=glb)
        gone = [o for o in bpy.context.scene.objects if any(o.name.startswith(d) for d in drop)]
        for o in gone:
            bpy.data.objects.remove(o, do_unlink=True)
        bpy.ops.export_scene.gltf(filepath=os.path.join(out, f"{name}.glb"), export_format="GLB")
        print(f"CODEXPREP {name}: creature, {len(gone)} stray object(s) dropped, GLB written -> {out}")
        return True
    bpy.ops.import_scene.gltf(filepath=glb)
    show_all()
    bpy.context.view_layer.update()  # matrix_world is stale until then
    FRAME[0] = mathutils.Matrix.Identity(4)
    # "copyFiles": files beside the GLB copied as they are (a robot's damaged and burnt maps, GunArt "extraTextures").
    if entry.get("copyFiles"):
        import glob as globs
        os.makedirs(os.path.join(OUT, name), exist_ok=True)
        for pattern in entry["copyFiles"]:
            for f in globs.glob(os.path.join(src_root, src_name, pattern)):
                shutil.copyfile(f, os.path.join(OUT, name, os.path.basename(f)))
    parts = entry.get("parts", [])
    sampled, rest, bake = sample_actions(parts, int(entry.get("animSubframes", 1))) if parts else ({}, {}, {})
    drop = set(entry.get("drop", []))
    only = entry.get("only")
    keep = (lambda n: n.startswith(only)) if only else (lambda n: True)
    origin_at = None
    if entry.get("originAt"):
        hit = [o for o in bpy.context.scene.objects if re.sub(r"\.\d+$", "", o.name) == entry["originAt"]]
        if hit:
            origin_at = hit[0].matrix_world.translation.copy()
        else:
            print(f"CODEXPREP {name}: no object {entry['originAt']} for originAt, origin kept")
    empties = [{"name": o.name, "pos": o.matrix_world.translation.copy()} for o in bpy.context.scene.objects if o.type == "EMPTY" and keep(o.name)]
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH" and keep(o.name) and not any(o.name.startswith(d) for d in drop)]
    if not meshes:
        print(f"CODEXPREP {name}: no mesh in {glb}" + (f" starting with {only}" if only else ""))
        return False
    for o in list(bpy.context.scene.objects):
        if o not in meshes:
            bpy.data.objects.remove(o, do_unlink=True)
    # "tinted": the model's vertex colours count (GunArt "vertexTint"), and each see-through material becomes this piece's own.
    tinted = bool(entry.get("tinted"))
    pivots = {o.name: o.matrix_world.translation.copy() for o in meshes}  # each object's own origin, before baking
    # "placeGroup": {"suffix": "_L", "anchor": "Gauntlet_L", "at": [x, y, z]} moves every object and empty whose name
    # (without Blender's .001) ends with the suffix so the anchor object's origin lands on `at` (Blender metres). The
    # magnet gauntlets' brief put the left hand on the wrong side; this puts its palm 0.34 m to the right hand's left.
    group = entry.get("placeGroup")
    if group:
        base = lambda n: re.sub(r"\.\d+$", "", n)
        anchor = [o for o in meshes if base(o.name) == group["anchor"]]
        if anchor:
            shift = mathutils.Vector(group["at"]) - pivots[anchor[0].name]
            for o in meshes:
                if base(o.name).endswith(group["suffix"]):
                    o.matrix_world = mathutils.Matrix.Translation(shift) @ o.matrix_world
                    pivots[o.name] = o.matrix_world.translation.copy()
            for e in empties:
                if base(e["name"]).endswith(group["suffix"]):
                    e["pos"] = e["pos"] + shift
            print(f"CODEXPREP {name}: moved the {group['suffix']} objects by {tuple(round(v, 3) for v in shift)}")
        else:
            print(f"CODEXPREP {name}: no {group['anchor']} for placeGroup, left as made")
    for cut in entry.get("dropIslands", []):
        drop_islands(name, meshes, cut)
    apply_all(meshes)
    if tinted:
        fill_tint(meshes)
    if origin_at is not None:
        transform_all(meshes, empties, mathutils.Matrix.Translation(-origin_at))
    # "align": parts posed open in the model (a break-open barrel) are turned about their own origin, in the gun's
    # side plane, until their long axis runs along +X again.
    import numpy as np
    for o in meshes:
        if not any(o.name.startswith(a) for a in entry.get("align", [])):
            continue
        pts = world_points([o])
        c = pts - pts.mean(axis=0)
        axis = np.linalg.svd(c, full_matrices=False)[2][0]
        if axis[0] < 0:
            axis = -axis
        angle = math.atan2(axis[2], axis[0])
        piv = pivots[o.name]
        o.data.transform(mathutils.Matrix.Translation(piv) @ mathutils.Matrix.Rotation(angle, 4, "Y") @ mathutils.Matrix.Translation(-piv))
        print(f"CODEXPREP {name}: {o.name} turned {math.degrees(angle):.1f} degrees about its pivot {tuple(round(v, 3) for v in piv)}")
    turn = "none"
    if kind == "gun" and entry.get("turn") == "xz-swap":
        # Bows are made upright (limbs along Z, arrow along +X) but the bow hand frame wants the limbs along X and the
        # arrow along Z: half a turn about the X/Z diagonal swaps the two, top limb staying at +X, about the grip.
        transform_all(meshes, empties, mathutils.Matrix.Rotation(math.pi, 4, mathutils.Vector((1, 0, 1)).normalized()))
        turn = "xz-swap"
    if kind == "gun" and entry.get("turn") == "z+90":
        # Models whose muzzle or point faces Blender -Y, as the buildings' fronts do (the Concord's arms).
        transform_all(meshes, empties, mathutils.Matrix.Rotation(math.radians(90), 4, "Z"))
        turn = "z+90"
    if kind in ("building", "item"):
        turn = stand_up(meshes, empties, entry.get("size"), entry.get("turn"))
        # "centerOn": the footprint is the bounds of the objects whose name starts with it (a turret's base), so an
        # overhanging barrel doesn't move the model off its cells.
        base = [o for o in meshes if entry.get("centerOn") and o.name.startswith(entry["centerOn"])]
        lo, hi = world_bounds(base or meshes)
        lo.z = world_bounds(meshes)[0].z
        # "keepOrigin": the model's own origin is kept (the title screen's ship interior, placed by the camera's spot in
        # its brief, and the floating wreckage, turning about its centre of mass).
        mount = entry.get("mount")
        if mount:
            # "mount" (batch 22): wall-mounted things and ceiling lights. "scale" first (about the middle of the bottom),
            # then x centred, the back (Blender +Y, the wall side) moved to "backY" (0.75: the face of a 0.5 m wall in the
            # cell behind) if given, else y centred, and the height: "keepZ" keeps the model's own, "bottomZ" or "topZ"
            # puts its lowest or highest point there (a ceiling light's top under a 3 m ceiling).
            s = float(mount.get("scale", 1.0))
            if s != 1.0:
                transform_all(meshes, empties, mathutils.Matrix.Translation(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z)) @
                              mathutils.Matrix.Scale(s, 4) @ mathutils.Matrix.Translation((-(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2, -lo.z)))
                lo, hi = world_bounds(meshes)
            ty = (mount["backY"] - hi.y) if "backY" in mount else -(lo.y + hi.y) / 2
            if mount.get("keepZ"):
                tz = 0.0
            elif "topZ" in mount:
                tz = mount["topZ"] - hi.z
            else:
                tz = mount.get("bottomZ", 0.0) - lo.z
            transform_all(meshes, empties, mathutils.Matrix.Translation((-(lo.x + hi.x) / 2, ty, tz)))
            print(f"CODEXPREP {name}: mounted ({mount})")
        elif not entry.get("keepOrigin"):
            transform_all(meshes, empties, mathutils.Matrix.Translation((-(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2, -lo.z)))
        squeeze = entry.get("wallSqueeze")
        if squeeze:
            # "wallSqueeze" {"from": 0.25, "to": 0.125}: a wall fitting modelled for a wall of half thickness "from" set into
            # a thinner one (hgbzry: 25 cm walls). Inside the wall (|y| <= from) y is scaled to fit; what stands out on
            # either face (the indoor unit, the line set) keeps its shape and moves in to the new face.
            a, b = float(squeeze["from"]), float(squeeze["to"])
            for o in meshes:
                for v in o.data.vertices:
                    y = v.co.y
                    v.co.y = y * b / a if abs(y) <= a else y - math.copysign(a - b, y)
                o.data.update()
            print(f"CODEXPREP {name}: wall squeezed {a} -> {b}")
        kept = []
        for part in parts:
            # Longest part name first: a door's "<Piece>_Leaf" must not take its own chunks "<Piece>_Leaf__C01".. too.
            objs = [o for o in meshes if part_of(o.name, sorted(parts, key=len, reverse=True)) == part]
            if objs:
                # A part named with the model's own name in front (the workshop kit's "<Piece>__C01" chunks) keeps it.
                kept.append(join(objs, part if part.startswith(name) else f"{name}_{part}"))
                meshes = [o for o in meshes if o not in objs]
            else:
                print(f"CODEXPREP {name}: no object for part {part}")
        frame = next((o for o in kept if o.name == f"{name}__Frame"), None)
        if not meshes and frame:
            # A door of only a frame and a leaf (the faction towns' TW_D_): what stands when it is built is its frame.
            body = frame.copy()
            body.data = frame.data.copy()
            bpy.context.scene.collection.objects.link(body)
            meshes = [body]
        # "centreParts": turning parts (visual.rotor) are saved about their own origin; the def says where that is.
        for o in kept:
            if o.name in entry.get("centreParts", []):
                for at in pivots_by_part(pivots, o.name).values():
                    o.data.transform(mathutils.Matrix.Translation(-(FRAME[0] @ at)))
        kept.insert(0, join(meshes, name))
        if "foot" in entry:
            kept.append(split_foot(kept[0], name, float(entry["foot"])))
        if "cutAbove" in entry:
            cut_above(kept[0], float(entry["cutAbove"]))
            kept = kept[:1]
    else:
        kept = []
        for part in parts:
            objs = [o for o in meshes if o.name.startswith(part)]
            if objs:
                kept.append(join(objs, part))
                meshes = [o for o in meshes if o not in objs]
            else:
                print(f"CODEXPREP {name}: no object for part {part}")
        if meshes:
            kept.insert(0, join(meshes, "Body"))
    bpy.context.view_layer.update()

    # One material slot name per material: <Name> or <Name>_<n>, so the GunArt slotTextureDir finds T_<slot>_*.png.
    folder = os.path.join(OUT, name)
    os.makedirs(folder, exist_ok=True)
    if tinted:
        # The importer splits a material into "X" and "X.001" where only some of its faces have vertex colours: one again.
        first = {}
        for o in kept:
            for s in o.material_slots:
                if s.material:
                    s.material = first.setdefault(re.sub(r"\.\d+$", "", s.material.name), s.material)
    mats = []
    for o in kept:
        for s in o.material_slots:
            if s.material and s.material not in mats:
                mats.append(s.material)
    slots = {}
    # The lamps' own slot (tools/lamps/fit.py) keeps its name and has no maps here: every lamp shares M_RimLamp.
    lamps = [m for m in mats if re.sub(r"\.\d+$", "", m.name) == "RimLamp"]
    mats = [m for m in mats if m not in lamps]
    for m in lamps:
        slots["RimLamp"] = {"from": "RimLamp", "maps": []}
        m.name = "RimLamp"
    # "sharedSlots": <folder> (the vehicle workshop kit): every material keeps its own name as its slot and its maps are
    # written once to assets/raw/codex/<folder>/, shared by all pieces that use it (GunArt "sharedMaterialDir").
    shared = entry.get("sharedSlots")
    # Glass, mesh doors and liquids (docs/design/prop-surfaces.md). The big kits' shared glass stays as it is: only a
    # shared folder whose entry says "seeThrough" (the SX_ litter) has looks.
    looks = see_through(glb) if kind in ("building", "item") and (not shared or tinted or entry.get("seeThrough")) else {}
    alphas = base_alphas(glb) if tinted else {}
    for i, m in enumerate(mats):
        look = looks.get(m.name) or looks.get(re.sub(r"\.\d+$", "", m.name))
        if shared:
            made = re.sub(r"\.\d+$", "", m.name)
            # The same glass is clear in one piece and smoked in another, so a tinted piece's see-through ones are its own.
            slot = f"{name}_{made}" if tinted and look else made
            shared_dir = os.path.join(OUT, shared)
            os.makedirs(shared_dir, exist_ok=True)
            # Written by the first piece of this run that uses the material (not "the file exists": a redone kit,
            # tools/astra_polish, keeps its material names, so files from an earlier run would hide its new maps).
            done = slot == made and (shared, slot) in SHARED_WRITTEN
            # A kit whose GLBs carry only material names (the robotics facility) has its maps in <src>/<folder>/ beside them.
            given = [f for f in sorted(os.listdir(os.path.join(src_root, shared))) if re.fullmatch(rf"T_{re.escape(slot)}_(BaseColor|Normal|ORM|Emissive)\.png", f)] \
                if os.path.isdir(os.path.join(src_root, shared)) else []
            if given:
                for f in given:
                    a, b = os.path.join(src_root, shared, f), os.path.join(shared_dir, f)
                    if not os.path.exists(b) or os.path.getsize(a) != os.path.getsize(b) or os.path.getmtime(a) > os.path.getmtime(b):
                        shutil.copyfile(a, b)
                files = [f[len(f"T_{slot}_"):-4] for f in given]
                if look:        # its opacity is the given picture's alpha
                    with open(os.path.join(shared_dir, f"T_{slot}_Look.txt"), "w") as f:
                        f.write(look)
            else:
                files = [] if done else write_textures(m, slot, shared_dir, look, alphas.get(made))
            SHARED_WRITTEN.add((shared, slot))
            slots[slot] = {"from": m.name, "maps": sorted(files), "shared": shared}
            m.name = slot
            continue
        slot = name if len(mats) == 1 else f"{name}_{i}"
        # A projectile's light (batch 17): a material named <Name>_Glow keeps that name, so GunArt gives it M_GunGlow.
        if len(mats) > 1 and re.sub(r"\.\d+$", "", m.name).lower().endswith("_glow") and f"{name}_Glow" not in slots:
            slot = f"{name}_Glow"
        files = write_textures(m, slot, folder, look)
        slots[slot] = {"from": m.name, "maps": sorted(files)}
        m.name = slot
    lo, hi = world_bounds(kept)
    info = {
        "name": name, "kind": kind, "turned": turn,
        "boundsCm": unreal_box(lo, hi),
        "sizeM": [round(hi.x - lo.x, 3), round(hi.y - lo.y, 3), round(hi.z - lo.z, 3)],
        "parts": {o.name: {"boundsCm": unreal_box(*world_bounds([o])), "tris": sum(len(p.vertices) - 2 for p in o.data.polygons)} for o in kept},
        "sockets": {e["name"]: unreal_cm(e["pos"]) for e in empties},
        "slots": slots,
    }
    for p in parts:
        key = f"{name}_{p}" if kind in ("building", "item") else p
        if key in info["parts"] and p in pivots_by_part(pivots, p):
            info["parts"][key]["pivotCm"] = unreal_cm(FRAME[0] @ pivots_by_part(pivots, p)[p])
    anims = anim_tracks(sampled, bake, rest) if sampled else {}
    if anims:
        info["anims"] = {a: {"seconds": v["seconds"], "parts": sorted(v["parts"])} for a, v in anims.items()}
        doc = {"name": name, "note": "Made by tools/codex_prep.py from the GLB's glTF actions: each part's motion away from its baked mesh, Unreal frame, cm. 'rest': the pose when nothing plays (scale 0: hidden).",
               "rest": rest_poses(rest, bake), "anims": anims}
        for path in (os.path.join(folder, f"{name}_anims.json"), os.path.join(ANIM_OUT, f"{name}.json")):
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "w") as f:
                json.dump(doc, f, separators=(",", ":"))
        for a, v in anims.items():
            if not v["parts"]:
                print(f"CODEXPREP {name}: action {a} ({v['seconds']} s) moves no mesh (a material change?)")
            for p, tr in v["parts"].items():
                print(f"CODEXPREP {name}: action {a} ({v['seconds']} s) {p}: {describe_track(tr)}")
    with open(os.path.join(folder, f"{name}_info.json"), "w") as f:
        json.dump(info, f, indent=1)
    colours = {"colors_type": "LINEAR"} if tinted else {}  # the shader multiplies by the numbers as they are

    def export(objs, path):
        bpy.ops.object.select_all(action="DESELECT")
        for o in objs:
            o.select_set(True)
        bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"MESH"}, mesh_smooth_type="FACE",
                                 add_leaf_bones=False, bake_anim=False, path_mode="STRIP", use_tspace=True, **colours)
    out = os.path.join(folder, f"{name}_Game.fbx")
    if kind in ("building", "item") and len(kept) > 1:
        export(kept[:1], out)  # the body; each moving part to its own file, in the same frame
        for o in kept[1:]:
            export([o], os.path.join(folder, f"{o.name}_Game.fbx"))
    elif kind == "gun" and entry.get("splitParts") and len(kept) > 1:
        # The bows: Unreal's FBX import joined the String and Arrow into the body (2026-12-02), so each part goes to its
        # own <Name>_<part>_Game.fbx (guns.json "partFbx"), all in the same frame.
        export(kept[:1], out)
        for o in kept[1:]:
            export([o], os.path.join(folder, f"{name}_{o.name}_Game.fbx"))
    else:
        export(kept, out)
    print(f"CODEXPREP {name}: {kind}, turned {turn}, {info['sizeM']} m, parts {list(info['parts'])}, slots {list(slots)} -> {out}")
    return True


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if not args:
        print("usage: blender -b --factory-startup -P tools/codex_prep.py -- <Rim3D_Codex folder> [Name ...]")
        return
    config = next((os.path.join(ROOT, a[6:]) for a in args if a.startswith("-List=")), CONFIG)
    args = [a for a in args if not a.startswith("-List=")]
    src, names = args[0], args[1:]
    with open(config) as f:
        table = json.load(f)["prep"]
    ok = 0
    failed = []
    for name in names or list(table):
        # One model that can't be read must not stop the ones after it (12-20: one kit piece stopped the other 600).
        try:
            ok += 1 if prep(src, name, table[name]) else 0
        except Exception as e:  # noqa: BLE001 (Blender raises RuntimeError and others)
            print(f"CODEXPREP {name}: FAILED: {type(e).__name__}: {e}")
            if not os.path.exists(os.path.join(OUT, name, f"{name}_Game.fbx")):  # else the one made before stays in use
                failed.append(name)
    print(f"CODEXPREP done: {ok} of {len(names or table)}")
    if failed:
        # The art step stops here and says so, not a game test an hour later (PR 730: five town doors without a model).
        print(f"CODEXPREP ERROR: {len(failed)} models could not be made: {', '.join(failed)}")
        sys.stdout.flush()
        os._exit(1)


main()
