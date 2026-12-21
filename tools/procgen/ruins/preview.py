"""Blender 5.3 preview renderer for colony::ruins JSON output.

Usage:
    blender -b --python out/preview.py -- <in.json> <out.jpg> [--view oblique|top|low] [--size 1024] [--samples 32]
"""

import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Euler, Vector


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else sys.argv[1:]
    if len(argv) < 2:
        raise SystemExit("Usage: blender -b --python preview.py -- <in.json> <out.jpg> [--view oblique|top|low] [--size 1024] [--samples 32]")
    cfg = {
        "input": argv[0],
        "output": argv[1],
        "view": "oblique",
        "size": 1024,
        "samples": 32,
    }
    i = 2
    while i < len(argv):
        if argv[i] == "--view" and i + 1 < len(argv):
            cfg["view"] = argv[i + 1]
            i += 2
        elif argv[i] == "--size" and i + 1 < len(argv):
            cfg["size"] = int(argv[i + 1])
            i += 2
        elif argv[i] == "--samples" and i + 1 < len(argv):
            cfg["samples"] = int(argv[i + 1])
            i += 2
        else:
            i += 1
    return cfg


CFG = parse_args()
DATA = json.load(open(CFG["input"], encoding="utf-8"))

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

# ---------- Material cache ----------
MATS = {}


def get_mat(name, rgba, roughness=0.82, metallic=0.0):
    if name in MATS:
        return MATS[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (rgba[0], rgba[1], rgba[2], 1.0)
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    MATS[name] = m
    return m


def surface_base_rgb(surface_group, stuff=""):
    if stuff == "WoodLog":
        return (0.36, 0.24, 0.14)
    if stuff == "BlocksMarble":
        return (0.76, 0.75, 0.72)
    if stuff == "BlocksSandstone":
        return (0.64, 0.53, 0.39)
    if stuff == "BlocksLimestone":
        return (0.62, 0.60, 0.54)
    if stuff == "BlocksSlate":
        return (0.28, 0.30, 0.33)
    if stuff == "Steel":
        return (0.38, 0.34, 0.31)
    lut = {
        "weathered_concrete": (0.48, 0.48, 0.46),
        "broken_plaster": (0.66, 0.58, 0.46),
        "rusted_metal": (0.44, 0.25, 0.16),
        "scorched_paint": (0.14, 0.13, 0.13),
        "mossy_stone": (0.44, 0.45, 0.39),
        "cracked_tiles": (0.46, 0.44, 0.40),
        "rubble_ground": (0.42, 0.39, 0.34),
    }
    return lut.get(surface_group, (0.50, 0.48, 0.44))


def weathered_mat(tag, base_rgb, moss=0.0, soot=0.0, rust=0.0, wet=0.0, burnt=False, metallic=0.0):
    r, g, b = base_rgb
    # Blend moss (earthy tropical green), rust (warm oxide), soot/burnt (charcoal)
    if moss > 0.05:
        t = min(0.55, moss * 0.55)
        r = r * (1.0 - t) + 0.16 * t
        g = g * (1.0 - t) + 0.30 * t
        b = b * (1.0 - t) + 0.11 * t
    if rust > 0.1:
        t = min(0.55, rust * 0.5)
        r = r * (1.0 - t) + 0.48 * t
        g = g * (1.0 - t) + 0.20 * t
        b = b * (1.0 - t) + 0.10 * t
    if burnt:
        soot = max(soot, 0.72)
    if soot > 0.05:
        t = min(0.82, soot * 0.8)
        r = r * (1.0 - t) + 0.05 * t
        g = g * (1.0 - t) + 0.05 * t
        b = b * (1.0 - t) + 0.05 * t
    rough = max(0.25, 0.88 - wet * 0.35 - metallic * 0.25)
    key = f"{tag}_{int(r*20)}_{int(g*20)}_{int(b*20)}_{int(rough*10)}_{int(metallic*10)}"
    return get_mat(key, (r, g, b), roughness=rough, metallic=metallic)


# ---------- Unit primitive mesh helpers ----------
def add_box(name, loc, size, rot_deg=(0, 0, 0), mat=None):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=(0, 0, 0.5))
    ob = bpy.context.active_object
    bpy.ops.object.transform_apply(location=True)
    ob.name = name
    ob.location = loc
    ob.scale = (max(0.02, size[0]), max(0.02, size[1]), max(0.01, size[2]))
    ob.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    if mat:
        ob.data.materials.append(mat)
    return ob


def add_cyl(name, loc, radius, height, rot_deg=(0, 0, 0), mat=None, verts=16):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=radius, depth=height, location=(0, 0, height * 0.5))
    ob = bpy.context.active_object
    bpy.ops.object.transform_apply(location=True)
    ob.name = name
    ob.location = loc
    ob.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    if mat:
        ob.data.materials.append(mat)
    return ob


def add_rubble_pile(name, loc, sx, sy, sz, yaw_deg, mat):
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    lumps = [
        (0.0, 0.0, 0.28 * sz, 0.45 * sx, 0.40 * sy, 0.34 * sz),
        (0.28 * sx, 0.16 * sy, 0.16 * sz, 0.28 * sx, 0.26 * sy, 0.22 * sz),
        (-0.26 * sx, 0.18 * sy, 0.15 * sz, 0.26 * sx, 0.22 * sy, 0.20 * sz),
        (0.14 * sx, -0.26 * sy, 0.14 * sz, 0.24 * sx, 0.24 * sy, 0.18 * sz),
        (-0.20 * sx, -0.22 * sy, 0.12 * sz, 0.22 * sx, 0.20 * sy, 0.16 * sz),
    ]
    for lx, ly, lz, rx, ry, rz in lumps:
        ret = bmesh.ops.create_icosphere(bm, subdivisions=1, radius=1.0)
        for v in ret["verts"]:
            v.co.x = v.co.x * rx + lx
            v.co.y = v.co.y * ry + ly
            v.co.z = max(0.0, v.co.z * rz + lz)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    ob.location = loc
    ob.rotation_euler = Euler((0, 0, math.radians(yaw_deg)), "XYZ")
    ob.data.materials.append(mat)
    scene.collection.objects.link(ob)
    return ob


def add_rebar_cluster(name, loc, yaw_deg, pitch_deg, roll_deg, mat):
    for i, (ox, oy, h, lean) in enumerate([(-0.14, 0.0, 0.48, 18), (0.0, 0.03, 0.55, -14), (0.14, -0.02, 0.42, 24)]):
        ob = add_cyl(f"{name}_{i}", (loc[0] + ox, loc[1] + oy, loc[2]), 0.018, h, (pitch_deg + lean, roll_deg, yaw_deg), mat, verts=6)
    return ob


def add_wreck_aircraft(name, kind, loc, rot_deg, mat_hull, mat_dark):
    parent = bpy.data.objects.new(name, None)
    parent.location = loc
    parent.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    scene.collection.objects.link(parent)

    def child_box(sub, c_loc, size, c_rot=(0, 0, 0), mat=mat_hull):
        ob = add_box(f"{name}_{sub}", c_loc, size, c_rot, mat)
        ob.parent = parent

    def child_cyl(sub, c_loc, r, h, c_rot=(0, 0, 0), mat=mat_dark):
        ob = add_cyl(f"{name}_{sub}", c_loc, r, h, c_rot, mat, verts=16)
        ob.parent = parent

    if kind == "Wreck_Shuttle_VTOL":
        child_box("fuse", (0, 0, 0.1), (9.6, 3.2, 2.8))
        child_box("nose", (5.2, 0, 0.2), (2.4, 2.2, 1.9), (0, 14, 0), mat_dark)
        child_box("wingL", (-0.5, 2.8, 1.2), (3.4, 2.8, 0.35), (8, 0, -12))
        child_box("wingR", (-0.5, -2.8, 1.2), (3.4, 2.8, 0.35), (-8, 0, 12))
        child_box("tail", (-4.4, 0, 2.4), (1.8, 0.35, 1.8), (0, -16, 0))
    elif kind == "Wreck_Gunship_Kestrel":
        child_box("fuse", (0, 0, 0.1), (10.5, 2.8, 2.4))
        child_box("boomL", (0.5, 4.2, 1.1), (2.6, 5.2, 0.45), (0, 0, -8))
        child_box("boomR", (0.5, -4.2, 1.1), (2.6, 5.2, 0.45), (0, 0, 8))
        child_cyl("ringL", (0.8, 4.6, 0.9), 1.4, 0.55, (0, 0, 0), mat_dark)
        child_cyl("ringR", (0.8, -4.6, 0.9), 1.4, 0.55, (0, 0, 0), mat_dark)
    else:  # Wreck_ShipHull_Section
        child_box("hull", (0, 0, 0.0), (8.6, 4.4, 2.8))
        child_box("rib1", (2.6, 0, 2.5), (0.35, 4.6, 0.8), (0, 10, 0), mat_dark)
        child_box("rib2", (-0.2, 0, 2.5), (0.35, 4.6, 0.9), (0, -8, 0), mat_dark)
        child_box("rib3", (-3.0, 0, 2.4), (0.35, 4.4, 0.7), (0, 14, 0), mat_dark)
    return parent


def add_wreck_vehicle(name, kind, loc, rot_deg, mat_body, mat_tire):
    parent = bpy.data.objects.new(name, None)
    parent.location = loc
    parent.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    scene.collection.objects.link(parent)
    if kind == "Wreck_Vehicle_Technical":
        L, W, H = 4.8, 1.9, 1.1
    elif kind == "Wreck_Vehicle_Buggy":
        L, W, H = 3.2, 1.8, 0.95
    else:
        L, W, H = 2.0, 1.1, 0.75
    b1 = add_box(f"{name}_chassis", (0, 0, 0.28), (L, W, H * 0.65), (0, 0, 0), mat_body)
    b1.parent = parent
    b2 = add_box(f"{name}_cab", (0.2, 0, 0.28 + H * 0.65), (L * 0.45, W * 0.88, H * 0.65), (0, 0, 0), mat_body)
    b2.parent = parent
    for wx in (-L * 0.34, L * 0.34):
        for wy in (-W * 0.5, W * 0.5):
            wh = add_cyl(f"{name}_w_{wx}_{wy}", (wx, wy, 0.32), 0.34, 0.24, (90, 0, 0), mat_tire, verts=12)
            wh.parent = parent
    return parent


def add_wreck_mech(name, kind, loc, rot_deg, mat_armor, mat_dark):
    parent = bpy.data.objects.new(name, None)
    parent.location = loc
    parent.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    scene.collection.objects.link(parent)
    heavy = kind in ("Wreck_Mech_Centroid", "Wreck_Mech_Juggernaut", "Wreck_Mech_Centurion")
    s = 1.35 if heavy else 0.85
    torso = add_box(f"{name}_torso", (0, 0, 0.2 * s), (2.1 * s, 1.5 * s, 1.35 * s), (0, 0, 0), mat_armor)
    torso.parent = parent
    head = add_cyl(f"{name}_head", (0.75 * s, 0, 0.85 * s), 0.55 * s, 0.65 * s, (0, 0, 0), mat_dark, verts=12)
    head.parent = parent
    for side in (-1, 1):
        arm = add_cyl(f"{name}_arm_{side}", (0.1 * s, side * 1.0 * s, 0.5 * s), 0.22 * s, 1.6 * s, (0, 75, side * 20), mat_dark, verts=8)
        arm.parent = parent
        leg = add_cyl(f"{name}_leg_{side}", (-0.65 * s, side * 0.7 * s, 0.1 * s), 0.26 * s, 1.5 * s, (0, -78, side * 15), mat_armor, verts=8)
        leg.parent = parent
    return parent


def add_tree(name, loc, def_name):
    mat_trunk = get_mat("TreeTrunk", (0.28, 0.20, 0.13), roughness=0.92)
    mat_leaf = get_mat("TreeLeaf", (0.11, 0.28, 0.08), roughness=0.72)
    h = 5.2 if "Palm" in def_name else 4.4
    add_cyl(f"{name}_trunk", loc, 0.22, h * 0.65, (4, -3, 0), mat_trunk, verts=10)
    me = bpy.data.meshes.new(f"{name}_crown")
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=2, radius=1.55)
    for v in bm.verts:
        v.co.z *= 0.65
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(f"{name}_crown", me)
    ob.location = (loc[0], loc[1], loc[2] + h * 0.68)
    ob.data.materials.append(mat_leaf)
    scene.collection.objects.link(ob)


# ---------- Build deformed terrain mesh ----------
terrain = DATA.get("terrain")
carve_map = {}
scorch_map = {}
for s in DATA["sites"]:
    for c in s.get("carves", []):
        key = (c["cx"], c["cy"])
        carve_map[key] = carve_map.get(key, 0.0) + c["deltaZ"]
        scorch_map[key] = max(scorch_map.get(key, 0.0), c.get("scorch", 0.0))

lo = Vector((1e9, 1e9, 1e9))
hi = Vector((-1e9, -1e9, -1e9))
for s in DATA["sites"]:
    lo.x = min(lo.x, s["originX"] - 4)
    lo.y = min(lo.y, s["originY"] - 4)
    hi.x = max(hi.x, s["originX"] + s["width"] + 4)
    hi.y = max(hi.y, s["originY"] + s["height"] + 4)

if terrain:
    tw = terrain["width"]
    th = terrain["height"]
    heights = terrain["heights"]
    me = bpy.data.meshes.new("TerrainMesh")
    bm = bmesh.new()
    verts = [[None] * (tw + 1) for _ in range(th + 1)]

    def sample_h(vx, vy):
        cx = max(0, min(tw - 1, vx))
        cy = max(0, min(th - 1, vy))
        z = heights[cy * tw + cx]
        # Average carve deltas around vertex
        dz = 0.0
        cnt = 0
        for dy in (-1, 0):
            for dx in (-1, 0):
                k = (vx + dx, vy + dy)
                if k in carve_map:
                    dz += carve_map[k]
                    cnt += 1
        if cnt:
            z += dz / cnt
        return z

    for y in range(th + 1):
        for x in range(tw + 1):
            verts[y][x] = bm.verts.new((float(x), float(y), sample_h(x, y)))
    bm.verts.ensure_lookup_table()
    mat_grass = get_mat("GroundGrass", (0.14, 0.22, 0.09), roughness=0.92)
    mat_dirt = get_mat("GroundDirt", (0.28, 0.22, 0.15), roughness=0.94)
    mat_scorch = get_mat("GroundScorch", (0.09, 0.08, 0.07), roughness=0.96)
    me.materials.append(mat_grass)
    me.materials.append(mat_dirt)
    me.materials.append(mat_scorch)
    for y in range(th):
        for x in range(tw):
            f = bm.faces.new((verts[y][x], verts[y][x + 1], verts[y + 1][x + 1], verts[y + 1][x]))
            sc = scorch_map.get((x, y), 0.0)
            dz = abs(carve_map.get((x, y), 0.0))
            if sc > 0.35:
                f.material_index = 2
            elif dz > 0.05:
                f.material_index = 1
            else:
                f.material_index = 0
            f.smooth = True
    bm.to_mesh(me)
    bm.free()
    tob = bpy.data.objects.new("Terrain", me)
    scene.collection.objects.link(tob)
    # Seamless grass horizon apron around terrain patch so no dark void cuts across oblique views
    min_h = min(heights) - 0.12
    add_box("HorizonGround", (tw * 0.5, th * 0.5, min_h - 0.5), (tw + 320.0, th + 320.0, 0.5), (0, 0, 0), mat_grass)
else:
    mat_grass = get_mat("GroundGrass", (0.14, 0.22, 0.09), roughness=0.92)
    add_box("GroundBackdrop", ((lo.x + hi.x) * 0.5, (lo.y + hi.y) * 0.5, -0.5), (hi.x - lo.x + 240, hi.y - lo.y + 240, 0.5), (0, 0, 0), mat_grass)

# ---------- Render all sites ----------
for s in DATA["sites"]:
    # Build lookup of wall cells so wall segments orient cleanly along runs
    wall_cells = {(w["cx"], w["cy"]) for w in s["walls"]}

    # Floors
    for i, fl in enumerate(s["floors"]):
        base = surface_base_rgb(fl["surfaceGroup"])
        if fl["def"] == "WoodFloor":
            base = (0.34, 0.24, 0.14)
        elif fl["def"] == "BrokenAsphalt":
            base = (0.22, 0.22, 0.23)
        elif fl["def"] == "PackedDirt":
            base = (0.30, 0.23, 0.16)
        mat = weathered_mat("fl", base, moss=fl["moss"], soot=fl["soot"], wet=fl["wet"])
        inset = 0.96 if fl["intact"] else 0.78
        add_box(f"s{s['id']}_fl_{i}", (fl["x"], fl["y"], fl["z"] - 0.01), (inset, inset, 0.04), (0, 0, 0), mat)

    # Walls
    for i, w in enumerate(s["walls"]):
        cx, cy = w["cx"], w["cy"]
        has_x = ((cx - 1, cy) in wall_cells) or ((cx + 1, cy) in wall_cells)
        has_y = ((cx, cy - 1) in wall_cells) or ((cx, cy + 1) in wall_cells)
        base = surface_base_rgb(w["surfaceGroup"], w.get("stuff", ""))
        metal = 0.55 if w.get("stuff") == "Steel" else 0.0
        mat = weathered_mat("w", base, moss=w["moss"], soot=w["soot"], wet=w["wet"], metallic=metal)
        th = max(0.28, w.get("thicknessM", 0.25) * 1.25)
        if has_x and has_y:
            # Corner / T-junction: stagger height/thickness slightly so Cycles has zero coplanar black artifacts
            add_box(f"s{s['id']}_w_{i}a", (w["x"], w["y"], w["z"]), (1.0, th, w["heightM"]), (0, 0, 0), mat)
            add_box(f"s{s['id']}_w_{i}b", (w["x"], w["y"], w["z"] + 0.002), (th - 0.004, 1.0, w["heightM"] + 0.004), (0, 0, 0), mat)
        elif has_y and not has_x:
            add_box(f"s{s['id']}_w_{i}", (w["x"], w["y"], w["z"]), (th, 1.0, w["heightM"]), (0, 0, 0), mat)
        else:
            add_box(f"s{s['id']}_w_{i}", (w["x"], w["y"], w["z"]), (1.0, th, w["heightM"]), (0, 0, 0), mat)

    # Roofs
    for i, r in enumerate(s["roofs"]):
        base = surface_base_rgb("broken_plaster", r.get("stuff", ""))
        mat = weathered_mat("rf", (base[0] * 0.85, base[1] * 0.82, base[2] * 0.78), moss=s["age01"] * 0.5)
        add_box(f"s{s['id']}_rf_{i}", (r["x"], r["y"], r["z"] - 0.12), (1.04, 1.04, 0.16), (r["sagDeg"], 0, 0), mat)

    # Things
    for i, t in enumerate(s["things"]):
        dname = t["def"]
        if dname.startswith("Plant_Tree"):
            add_tree(f"s{s['id']}_tree_{i}", (t["x"], t["y"], t["z"]), dname)
            continue
        burnt = t.get("damagedMaterial") == "burnt"
        sx, sy = t["size"][0], t["size"][1]
        if dname == "Column":
            mat = weathered_mat("col", surface_base_rgb("mossy_stone", t.get("stuff", "")), moss=s["age01"] * 0.6)
            add_cyl(f"s{s['id']}_col_{i}", (t["x"], t["y"], t["z"]), 0.34, 2.75, (0, 0, 0), mat, verts=14)
        elif dname in ("Sandbags", "Barricade"):
            rgb = (0.48, 0.43, 0.32) if dname == "Sandbags" else (0.34, 0.32, 0.30)
            mat = weathered_mat("bar", rgb, moss=0.15, soot=0.2, burnt=burnt)
            add_box(f"s{s['id']}_bar_{i}", (t["x"], t["y"], t["z"]), (0.95, 0.55, 0.82), (0, 0, t["yawDeg"]), mat)
        elif dname == "CryptosleepCasket":
            mat = get_mat("CasketSteel", (0.58, 0.64, 0.68), roughness=0.38, metallic=0.6)
            add_box(f"s{s['id']}_cask_{i}", (t["x"], t["y"], t["z"]), (sx * 0.85, sy * 0.9, 1.05), (0, 0, t["yawDeg"]), mat)
        elif dname.startswith("Turret_"):
            mat = weathered_mat("tur", (0.32, 0.34, 0.30), rust=0.5, burnt=burnt, metallic=0.5)
            add_cyl(f"s{s['id']}_tur_{i}", (t["x"], t["y"], t["z"]), 0.45 * sx, 1.25, (0, 0, t["yawDeg"]), mat, verts=12)
        elif dname == "ShipChunk":
            mat = weathered_mat("sch", (0.42, 0.44, 0.48), rust=0.5, burnt=True, metallic=0.55)
            add_box(f"s{s['id']}_sch_{i}", (t["x"], t["y"], t["z"]), (1.7, 1.5, 1.0), (8, -12, t["yawDeg"]), mat)
        else:
            mat = weathered_mat("thg", (0.42, 0.34, 0.26), rust=0.35, burnt=burnt)
            add_box(f"s{s['id']}_thg_{i}", (t["x"], t["y"], t["z"]), (sx * 0.85, sy * 0.85, 0.95), (0, 0, t["yawDeg"]), mat)

    # Props & Wrecks
    mat_puddle = get_mat("PuddleWater", (0.09, 0.16, 0.19), roughness=0.05, metallic=0.05)
    mat_soot = get_mat("SootDecal", (0.04, 0.04, 0.04), roughness=0.98)
    mat_drift = get_mat("WindDrift", (0.46, 0.38, 0.25), roughness=0.95)
    mat_rebar = get_mat("RustyRebar", (0.38, 0.16, 0.08), roughness=0.75, metallic=0.7)
    mat_dark_metal = get_mat("DarkMetal", (0.12, 0.11, 0.11), roughness=0.72, metallic=0.5)
    mat_moss = get_mat("OvergrowthMoss", (0.14, 0.30, 0.09), roughness=0.88)
    mat_fern = get_mat("OvergrowthFern", (0.12, 0.34, 0.08), roughness=0.72)
    mat_root = get_mat("OvergrowthRoot", (0.25, 0.18, 0.11), roughness=0.9)

    for i, p in enumerate(s["props"]):
        kind = p["kind"]
        grp = p["group"]
        loc = (p["x"], p["y"], p["z"])
        rot = (p["pitchDeg"], p["rollDeg"], p["yawDeg"])
        sc = p["scale"]
        burnt = p.get("damagedMaterial") == "burnt"

        if grp == "rebar":
            add_rebar_cluster(f"s{s['id']}_reb_{i}", loc, p["yawDeg"], p["pitchDeg"], p["rollDeg"], mat_rebar)
        elif grp == "puddle":
            add_cyl(f"s{s['id']}_pud_{i}", loc, 0.65 * sc[0], 0.015, (0, 0, p["yawDeg"]), mat_puddle, verts=20)
        elif grp == "soot_decal":
            add_cyl(f"s{s['id']}_soot_{i}", (loc[0], loc[1], loc[2] + 0.005), 0.95 * sc[0], 0.012, (0, 0, p["yawDeg"]), mat_soot, verts=18)
        elif grp == "wind_drift":
            add_rubble_pile(f"s{s['id']}_drft_{i}", loc, 1.2 * sc[0], 0.75 * sc[1], 0.32 * sc[2], p["yawDeg"], mat_drift)
        elif grp in ("rubble_concrete", "rubble_masonry", "rubble_floor"):
            mat = weathered_mat("rub", surface_base_rgb("rubble_ground"), moss=p["moss"], soot=p["soot"])
            add_rubble_pile(f"s{s['id']}_rub_{i}", loc, 1.3 * sc[0], 1.1 * sc[1], 0.52 * sc[2], p["yawDeg"], mat)
        elif grp in ("wreck_aircraft", "wreck_ship"):
            mat = weathered_mat("hull", (0.32, 0.35, 0.38), moss=p["moss"], soot=p["soot"], rust=p["rust"], burnt=burnt, metallic=0.55)
            add_wreck_aircraft(f"s{s['id']}_air_{i}", kind, loc, rot, mat, mat_dark_metal)
        elif grp == "wreck_vehicle":
            mat = weathered_mat("veh", (0.34, 0.28, 0.20), moss=p["moss"], soot=p["soot"], rust=p["rust"], burnt=burnt, metallic=0.45)
            add_wreck_vehicle(f"s{s['id']}_veh_{i}", kind, loc, rot, mat, mat_dark_metal)
        elif grp in ("wreck_mech_heavy", "wreck_mech_light"):
            mat = weathered_mat("mech", (0.58, 0.56, 0.52), moss=p["moss"], soot=p["soot"], rust=p["rust"], burnt=burnt, metallic=0.65)
            add_wreck_mech(f"s{s['id']}_mech_{i}", kind, loc, rot, mat, mat_dark_metal)
        elif grp == "overgrowth_moss":
            add_rubble_pile(f"s{s['id']}_moss_{i}", loc, 0.65 * sc[0], 0.6 * sc[1], 0.16 * sc[2], p["yawDeg"], mat_moss)
        elif grp == "overgrowth_fern":
            add_rubble_pile(f"s{s['id']}_fern_{i}", loc, 0.6 * sc[0], 0.6 * sc[1], 0.38 * sc[2], p["yawDeg"], mat_fern)
        elif grp == "overgrowth_vine":
            add_box(f"s{s['id']}_vine_{i}", loc, (0.9 * sc[0], 0.12, 1.3 * sc[2]), rot, mat_fern)
        elif grp == "overgrowth_root":
            add_box(f"s{s['id']}_root_{i}", loc, (2.0 * sc[0], 0.45 * sc[1], 0.35 * sc[2]), rot, mat_root)
        elif grp == "battlefield_crater":
            # Crater rim ring
            bpy.ops.mesh.primitive_torus_add(major_radius=1.7 * sc[0], minor_radius=0.25, location=(loc[0], loc[1], loc[2] + 0.12))
            ob = bpy.context.active_object
            ob.data.materials.append(weathered_mat("crim", (0.24, 0.19, 0.14), soot=0.55))
        elif kind.startswith("Ind_RustyBarrel"):
            mat = weathered_mat("brl", (0.48, 0.22, 0.12), rust=0.85, burnt=burnt, metallic=0.6)
            add_cyl(f"s{s['id']}_brl_{i}", loc, 0.30 * sc[0], 0.92 * sc[2], rot, mat, verts=14)
        elif kind == "Ind_ConcretePipe_A":
            mat = weathered_mat("pip", (0.50, 0.50, 0.48), moss=p["moss"])
            add_cyl(f"s{s['id']}_pip_{i}", (loc[0], loc[1], loc[2] + 0.45), 0.45, 2.0, (90, 0, p["yawDeg"]), mat, verts=16)
        elif grp == "roof_collapse":
            mat = weathered_mat("rc", surface_base_rgb("weathered_concrete"), moss=p["moss"], soot=p["soot"], burnt=burnt)
            add_box(f"s{s['id']}_rc_{i}", loc, (1.8 * sc[0], 1.4 * sc[1], 0.22), rot, mat)
        elif grp in ("wreck_ship_debris", "rubble_metal"):
            mat = weathered_mat("deb", (0.36, 0.32, 0.28), rust=0.75, soot=p["soot"], burnt=burnt, metallic=0.55)
            add_box(f"s{s['id']}_deb_{i}", loc, (1.4 * sc[0], 0.95 * sc[1], 0.42 * sc[2]), rot, mat)
        else:
            mat = weathered_mat("prp", (0.44, 0.38, 0.30), moss=p["moss"], soot=p["soot"], rust=p["rust"], burnt=burnt)
            add_box(f"s{s['id']}_prp_{i}", loc, (1.1 * sc[0], 0.75 * sc[1], 0.75 * sc[2]), rot, mat)

# ---------- Lighting: Tropical sun + sky ----------
world = bpy.data.worlds.new("SkyWorld")
scene.world = world
world.use_nodes = True
sky = world.node_tree.nodes.new("ShaderNodeTexSky")
sky_types = [e.identifier for e in sky.bl_rna.properties["sky_type"].enum_items]
if "MULTIPLE_SCATTERING" in sky_types:
    sky.sky_type = "MULTIPLE_SCATTERING"
elif "NISHITA" in sky_types:
    sky.sky_type = "NISHITA"
try:
    sky.sun_elevation = math.radians(36)
    sky.sun_rotation = math.radians(220)
except AttributeError:
    pass
world.node_tree.links.new(sky.outputs["Color"], world.node_tree.nodes["Background"].inputs["Color"])
world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.35

sun_data = bpy.data.lights.new("Sun", "SUN")
sun_data.energy = 3.4
sun_data.angle = math.radians(1.5)
sun = bpy.data.objects.new("Sun", sun_data)
sun.rotation_euler = Euler((math.radians(52), 0, math.radians(40)))
scene.collection.objects.link(sun)

# ---------- Camera ----------
cx = (lo.x + hi.x) * 0.5
cy = (lo.y + hi.y) * 0.5
span = max(hi.x - lo.x, hi.y - lo.y, 16.0)
cam_data = bpy.data.cameras.new("Cam")
cam = bpy.data.objects.new("Cam", cam_data)
scene.collection.objects.link(cam)
scene.camera = cam

if CFG["view"] == "top":
    eye = Vector((cx, cy - 0.01, span * 1.15))
    look = Vector((cx, cy, 0.0))
    cam_data.lens = 38
elif CFG["view"] == "low":
    eye = Vector((cx + span * 0.58, cy - span * 0.65, max(4.5, span * 0.24)))
    look = Vector((cx, cy, 1.2))
    cam_data.lens = 32
else:  # oblique 3/4 view
    eye = Vector((cx + span * 0.68, cy - span * 0.88, span * 0.58))
    look = Vector((cx, cy, 0.5))
    cam_data.lens = 36

cam.location = eye
cam.rotation_euler = (look - eye).to_track_quat("-Z", "Y").to_euler()

# ---------- Render ----------
scene.render.resolution_x = CFG["size"]
scene.render.resolution_y = CFG["size"]
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = CFG["samples"]
scene.cycles.use_denoising = True
scene.render.image_settings.file_format = "JPEG"
scene.render.image_settings.quality = 92
scene.view_settings.view_transform = "AgX"
scene.view_settings.exposure = -2.2
out_path = os.path.abspath(CFG["output"])
os.makedirs(os.path.dirname(out_path), exist_ok=True)
scene.render.filepath = out_path
bpy.ops.render.render(write_still=True)
print("Rendered:", out_path)
