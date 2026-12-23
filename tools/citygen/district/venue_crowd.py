"""Bodies for the big places (stadium, garrison forecourt): people.py's figures in other poses, and cheap copies of them.

    python3 venue_crowd.py --bodies .../MakeHuman --poses DIR --out DIR --part 0/3        full figures for pictures (P_*)
    python3 venue_crowd.py --fans --out DIR                                               VN_Fan_* from the seated ones, for the stands

A fan is one seated figure at about 2,200 triangles close by (a few hundred from the other stand) with a colour per face, so a full stand is a few thousand instances of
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
    ("cook", "F", "CookStove", 2), ("fight", "M", "BoxingGuard", 2), ("fight", "M", "HookPunch", 3), ("fight", "F", "CrossPunch", 3), ("fight", "M", "BodyBlock", 3),
    ("second", "F", "Cheering", 1), ("second", "M", "Cheering", 4), ("second", "M", "RelaxedIdle", 1)]
FANS = 12
SKIN = [(.42, .25, .16), (.3, .17, .1), (.2, .11, .065), (.13, .07, .045), (.36, .21, .13)]
DYES = [(.50, .45, .34), (.24, .055, .05), (.52, .50, .44), (.09, .17, .19), (.36, .20, .08), (.17, .19, .11), (.44, .40, .32), (.10, .09, .10), (.13, .16, .24), (.40, .34, .22)]
LOW = [(.16, .12, .08), (.09, .09, .1), (.24, .19, .13), (.12, .14, .17)]
HAIR = [(.02, .014, .01), (.01, .009, .008), (.05, .028, .015)]


CHAMPION = "P_cheer_M*.blend"


def cast(ob, want, paint=None):
    """A dressed figure as it is, thinned out but not melted into one skin: fingers, folds and hems stay. Lashes and teeth go.
    paint: colour by material name; it is kept per face."""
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
    for n in names:
        thin.materials.append(bpy.data.materials.get(n))
    lean = bpy.data.objects.new("cast", thin)
    bpy.context.scene.collection.objects.link(lean)
    dec = lean.modifiers.new("d", "DECIMATE")
    dec.ratio = min(1.0, want / count)
    bpy.context.view_layer.update()
    got = bpy.data.meshes.new_from_object(lean.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    got.validate()  # thinning can leave the same face twice
    row = {"v": [round(c, 3 if paint else 4) for v in got.vertices for c in v.co], "f": [list(p.vertices) for p in got.polygons]}
    if paint:
        cols = [tuple(round(c, 2) for c in paint(names[p.material_index])) for p in got.polygons]
        row["colours"] = sorted(set(cols))
        row["c"] = [row["colours"].index(c) for c in cols]
    return row


def shade(row):
    """Works out how much of the body closes it in (under the chin, between arm and side, folds of the lap): one number per corner, no cost."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    import weather
    v = [Vector(row["v"][i:i + 3]) for i in range(0, len(row["v"]), 3)]
    tree = BVHTree.FromPolygons(v, row["f"])
    total, count = [0.0] * len(v), [0] * len(v)
    for f in row["f"]:
        n = (v[f[1]] - v[f[0]]).cross(v[f[2]] - v[f[0]])
        if n.length < 1e-9:
            continue
        n.normalize()
        p = (v[f[0]] + v[f[1]] + v[f[2]]) / 3 + n * .004
        shut = sum(1.0 - h[3] / .35 for h in (tree.ray_cast(p, d, .35) for d in weather.rays(n)) if h[0] is not None) / 6
        for i in f:
            total[i] += 1.0 - .75 * min(1.0, shut * 1.3)
            count[i] += 1
    row["k"] = [round(t / max(1, c), 2) for t, c in zip(total, count)]
    return row


def fans(folder):
    import json
    kinds = [sorted(glob.glob(os.path.join(folder, "P_%s_*.blend" % k))) for k in ("sit", "clapsit", "cheersit")]
    names = [k[i] for i in range(4) for k in kinds if i < len(k)]  # as many quiet and clapping ones as ones with their arms up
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

        def paint(n, top=top, low=low, skin=skin, hair=hair, i=i):
            return (skin if "SKIN" in n else hair if "HAIR" in n else low if "Pants" in n else (.1, .07, .05) if "SANDAL" in n or "LEATHER" in n
                    else (.24, .17, .09) if "Hat" in n or "Cap" in n else (.09, .07, .06) if "EYE" in n else DYES[(i + 4) % len(DYES)] if "WRAP" in n else top)
        ob.vertex_groups.clear()
        out["VN_Fan%d" % i] = shade(cast(ob, 2200, paint))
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
        # The pit's fighters in the gear their kinds wear in the game (data/defs/PawnKinds, Arena*Fighter; Clothing.json and Apparel.json: cuts).
        people.GEAR = {("fight", "M", "BoxingGuard"): ["VikingTunic", "VikingPants"], ("fight", "M", "HookPunch"): ["TeeCrude", "PantsCargo", "TacticalVest"],
                       ("fight", "F", "CrossPunch"): ["VikingTunic", "VikingPants"], ("fight", "M", "BodyBlock"): ["TeeCrude", "PantsCargo", "TacticalVest"],
                       ("second", "F", "Cheering"): ["Tank", "PantsCargo"], ("second", "M", "Cheering"): ["ShirtUntucked", "PantsWool"], ("second", "M", "RelaxedIdle"): ["VikingTunic", "PantsWool"]}
        people.main()
