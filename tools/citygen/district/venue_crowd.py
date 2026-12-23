"""Bodies for the big places (stadium, garrison forecourt): people.py's figures in other poses, and cheap copies of them.

    python3 venue_crowd.py --bodies .../MakeHuman --poses DIR --out DIR --part 0/3        full figures for pictures (P_*)
    python3 venue_crowd.py --fans --out DIR                                               VN_Fan_* from the seated ones, for the stands

A fan is one seated figure at about 700 triangles with a colour per face, so a full stand is a few thousand instances of
twelve small models; they and the statue's body are kept in venue_figures.json, which the kit reads. The clothes' and skin's colours come from the same lists the pictures use.
"""
import glob
import os
import random
import sys

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import people  # noqa: E402

POSES = [("cheersit", "FM"[i % 2], "CheeringWhileSitting", i) for i in range(6)] + [("clapsit", "MF"[i % 2], "SittingClap", 1 + i) for i in range(4)] + [
    ("sit", "F", "SittingTalking", 1), ("sit", "M", "SittingTalking", 5), ("sit", "F", "SittingLaughing", 3), ("sit", "M", "SittingLaughing", 6)] + [
    ("cheer", "FM"[i % 2], "Cheering", 1 + i) for i in range(5)] + [("cheer", "M", "Waving", 3), ("cheer", "F", "Clapping", 2), ("cheer", "M", "Clapping", 5)] + [
    ("walk", "FM"[i % 2], ("CatwalkWalkForward", "ActionAdventureWalking")[i // 2 % 2], i % 8) for i in range(12)] + [
    ("chat", "F", "PairChitchat", 1), ("chat", "M", "PairChitchatPartner", 5), ("chat", "M", "StandingArguing", 2), ("stand", "M", "RelaxedIdle", 1), ("stand", "F", "RelaxedIdle", 5),
    ("stand", "F", "EatStanding", 3), ("browse", "F", "InspectWork", 1), ("browse", "M", "CommsConsole", 3), ("vendor", "F", "ButcherTable", 3), ("vendor", "M", "CommsConsole", 5),
    ("cook", "F", "CookStove", 2), ("fight", "M", "BoxingGuard", 2), ("fight", "M", "HookPunch", 3), ("fight", "F", "CrossPunch", 3), ("fight", "M", "BodyBlock", 3)]
FANS = 12
SKIN = [(.42, .25, .16), (.3, .17, .1), (.2, .11, .065), (.13, .07, .045), (.36, .21, .13)]
DYES = [(.50, .45, .34), (.24, .055, .05), (.52, .50, .44), (.09, .17, .19), (.36, .20, .08), (.17, .19, .11), (.44, .40, .32), (.10, .09, .10), (.13, .16, .24), (.40, .34, .22)]
LOW = [(.16, .12, .08), (.09, .09, .1), (.24, .19, .13), (.12, .14, .17)]
HAIR = [(.02, .014, .01), (.01, .009, .008), (.05, .028, .015)]


CHAMPION = "P_cheer_M*.blend"


def shell(ob, paint, voxel, want):
    """One closed skin round a dressed figure, brought down to `want` triangles, coloured from what lies nearest."""
    from mathutils.bvhtree import BVHTree
    src = ob.data
    tree = BVHTree.FromPolygons([v.co for v in src.vertices], [p.vertices for p in src.polygons])
    rm = ob.modifiers.new("r", "REMESH")
    rm.mode, rm.voxel_size = "VOXEL", voxel
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    me.calc_loop_triangles()
    lean = bpy.data.objects.new("lean", me)
    bpy.context.scene.collection.objects.link(lean)
    dec = lean.modifiers.new("d", "DECIMATE")
    dec.ratio = want / len(me.loop_triangles)
    bpy.context.view_layer.update()
    got = bpy.data.meshes.new_from_object(lean.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    row = {"v": [round(c, 3) for v in got.vertices for c in v.co], "f": [list(p.vertices) for p in got.polygons]}
    if paint:
        cols = [tuple(round(c, 2) for c in paint.data[p.loop_indices[0]].color[:3]) for p in src.polygons]
        table = sorted(set(cols))
        row["colours"] = table
        row["c"] = [table.index(cols[tree.find_nearest(p.center)[2]]) for p in got.polygons]
    return row


def cast(ob, want):
    """A dressed figure as it is, thinned out but not melted into one skin: fingers, folds and hems stay. Lashes and eyes go."""
    import bmesh
    names = [m.name for m in ob.data.materials]
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    print("CAST", names, len(bm.faces), flush=True)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if any(k in names[f.material_index] for k in ("LASH", "TEETH"))], context="FACES")
    bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=.0004)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    thin = bpy.data.meshes.new("cast")
    count = len(bm.faces)
    bm.to_mesh(thin)
    lean = bpy.data.objects.new("cast", thin)
    bpy.context.scene.collection.objects.link(lean)
    dec = lean.modifiers.new("d", "DECIMATE")
    dec.ratio = min(1.0, want / count)
    bpy.context.view_layer.update()
    got = bpy.data.meshes.new_from_object(lean.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    got.validate()  # thinning can leave the same face twice
    return {"v": [round(c, 4) for v in got.vertices for c in v.co], "f": [list(p.vertices) for p in got.polygons]}


def fans(folder):
    import json
    names = sorted(n for k in ("cheersit", "clapsit", "sit") for n in glob.glob(os.path.join(folder, "P_%s_*.blend" % k)))
    out = {}
    for i in range(FANS):
        path = names[i % len(names)]
        bpy.ops.wm.read_factory_settings(use_empty=True)
        with bpy.data.libraries.load(path) as (src, dst):
            dst.objects = src.objects[:1]
        ob = dst.objects[0]
        bpy.context.scene.collection.objects.link(ob)
        r = random.Random(i * 7 + 3)
        top, low, skin, hair = DYES[i % len(DYES)], r.choice(LOW), SKIN[i % len(SKIN)], r.choice(HAIR)
        at = ob.data.color_attributes.new("Paint", "FLOAT_COLOR", "CORNER")
        for p in ob.data.polygons:
            n = ob.data.materials[p.material_index].name
            c = (skin if "SKIN" in n else hair if "HAIR" in n or "LASH" in n else low if "Pants" in n else (.1, .07, .05) if "SANDAL" in n or "LEATHER" in n
                 else (.24, .17, .09) if "Hat" in n or "Cap" in n else (.5, .5, .5) if "EYE" in n or "TEETH" in n else DYES[(i + 4) % len(DYES)] if "WRAP" in n else top)
            for l in p.loop_indices:
                at.data[l].color = (*c, 1)
        for v in ob.data.uv_layers[:]:
            ob.data.uv_layers.remove(v)
        ob.data.color_attributes.active_color = at
        ob.data.materials.clear()
        ob.vertex_groups.clear()
        out["VN_Fan%d" % i] = shell(ob, at, .021, 720)
        print("FAN", i, os.path.basename(path), len(out["VN_Fan%d" % i]["f"]), flush=True)
    # The champion of the forecourt: one fighter's pose as a solid cast, no colours.
    bpy.ops.wm.read_factory_settings(use_empty=True)
    with bpy.data.libraries.load(sorted(glob.glob(os.path.join(folder, CHAMPION)))[0]) as (src, dst):
        dst.objects = src.objects[:1]
    ob = dst.objects[0]
    bpy.context.scene.collection.objects.link(ob)
    ob.vertex_groups.clear()
    out["Champion"] = cast(ob, 11000)
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "venue_figures.json"), "w") as f:
        json.dump(out, f, separators=(",", ":"))


if __name__ == "__main__":
    if "--fans" in sys.argv:
        fans(sys.argv[sys.argv.index("--out") + 1])
    else:
        people.POSES = POSES
        people.TOPS = {"F": ["Tank", "Tank", "TeeTucked", "Blouse"], "M": ["Tank", "TeeCrude", "ShirtUntucked", "ShirtUntucked", "TeeCrude"]}
        people.HATS = {"F": ["FishingHat"], "M": ["FlatCap"]}
        people.main()
