"""Blender 5.3 preview renderer for colony::interiors JSON plans.

Usage:
    blender -b --python preview.py -- <plan.json> <out.jpg> [--view iso|top] [--level 0] [--size 1024] [--samples 32]

Renders clean architectural cutaway 3/4 views and orthographic top-down plans with recognizable
multi-part stand-in furniture meshes, stocked shelves, tabletop clutter, filth/debris overlays,
windows, doors, sun + sky, and warm interior lights.
"""
import json
import math
import os
import sys

import bpy
from mathutils import Euler, Vector


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    pos = []
    opts = {"view": "iso", "level": "0", "size": "1024", "samples": "32"}
    i = 0
    while i < len(argv):
        a = argv[i]
        if a.startswith("--") and i + 1 < len(argv):
            opts[a[2:]] = argv[i + 1]
            i += 2
        else:
            pos.append(a)
            i += 1
    if len(pos) < 2:
        raise SystemExit("Usage: blender -b --python preview.py -- <plan.json> <out.jpg> [--view iso|top] [--level 0]")
    opts["json"] = pos[0]
    opts["out"] = pos[1]
    return opts


OPTS = parse_args()
VIEW = OPTS["view"]
LEVEL = int(OPTS["level"])
SIZE = int(OPTS["size"])
SAMPLES = int(OPTS["samples"])

with open(OPTS["json"], "r", encoding="utf-8") as f:
    PLAN = json.load(f)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

# Render setup: Cycles CPU with fast denoising
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = SAMPLES
scene.cycles.max_bounces = 4
scene.cycles.diffuse_bounces = 2
scene.cycles.glossy_bounces = 2
scene.cycles.transparent_max_bounces = 4
scene.cycles.use_denoising = True
scene.render.resolution_x = SIZE
scene.render.resolution_y = SIZE if VIEW == "top" else int(SIZE * 0.78)
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = "JPEG"
scene.render.image_settings.quality = 92
scene.view_settings.view_transform = "AgX" if "AgX" in [i.identifier for i in scene.view_settings.bl_rna.properties["view_transform"].enum_items] else "Filmic"
scene.view_settings.exposure = 0.15

# Material cache
MATS = {}


def get_mat(name, rgba, rough=0.65, metallic=0.0, emission=0.0, alpha=1.0):
    key = (name, round(rgba[0], 3), round(rgba[1], 3), round(rgba[2], 3), round(rough, 2), round(metallic, 2), round(emission, 2))
    if key in MATS:
        return MATS[key]
    m = bpy.data.materials.new(name)
    bsdf = m.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (rgba[0], rgba[1], rgba[2], 1.0)
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metallic
    if emission > 0.0 and "Emission Strength" in bsdf.inputs:
        bsdf.inputs["Emission Color"].default_value = (rgba[0], rgba[1], rgba[2], 1.0)
        bsdf.inputs["Emission Strength"].default_value = emission
    if alpha < 0.99 and "Alpha" in bsdf.inputs:
        bsdf.inputs["Alpha"].default_value = alpha
    MATS[key] = m
    return m


def get_floor_mat(name, floor_def, rgba, grime):
    m = bpy.data.materials.new(name)
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    # Subtle procedural brick/plank/tile pattern so each floor material reads immediately
    brick = nt.nodes.new("ShaderNodeTexBrick")
    brick.offset = 0.5 if floor_def in ("WoodFloor", "Flagstone") else 0.0
    if floor_def == "WoodFloor":
        brick.inputs["Scale"].default_value = 3.5
        brick.inputs["Brick Width"].default_value = 1.8
        brick.inputs["Row Height"].default_value = 0.22
        brick.inputs["Mortar Size"].default_value = 0.012
        bsdf.inputs["Roughness"].default_value = 0.52 + grime * 0.25
    elif floor_def in ("StoneTile", "SterileTile", "Flagstone"):
        brick.inputs["Scale"].default_value = 2.0
        brick.inputs["Brick Width"].default_value = 0.5
        brick.inputs["Row Height"].default_value = 0.5
        brick.inputs["Mortar Size"].default_value = 0.016
        bsdf.inputs["Roughness"].default_value = 0.36 if floor_def == "SterileTile" else 0.48 + grime * 0.25
    elif floor_def == "Carpet":
        brick.inputs["Scale"].default_value = 12.0
        brick.inputs["Brick Width"].default_value = 0.4
        brick.inputs["Row Height"].default_value = 0.4
        brick.inputs["Mortar Size"].default_value = 0.03
        bsdf.inputs["Roughness"].default_value = 0.92
    else:
        brick.inputs["Scale"].default_value = 1.0
        brick.inputs["Brick Width"].default_value = 1.0
        brick.inputs["Row Height"].default_value = 1.0
        brick.inputs["Mortar Size"].default_value = 0.01
        bsdf.inputs["Roughness"].default_value = 0.72 + grime * 0.20

    c1 = (rgba[0], rgba[1], rgba[2], 1.0)
    c2 = (max(0.03, rgba[0] * 0.88), max(0.03, rgba[1] * 0.88), max(0.03, rgba[2] * 0.88), 1.0)
    mortar = (max(0.02, rgba[0] * 0.55), max(0.02, rgba[1] * 0.55), max(0.02, rgba[2] * 0.55), 1.0)
    brick.inputs["Color1"].default_value = c1
    brick.inputs["Color2"].default_value = c2
    brick.inputs["Mortar"].default_value = mortar
    nt.links.new(tc.outputs["Object"], brick.inputs["Vector"])
    nt.links.new(brick.outputs["Color"], bsdf.inputs["Base Color"])
    return m


def add_box(name, loc, size, mat, rot_z_deg=0.0, parent=None):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=(0.0, 0.0, 0.0))
    ob = bpy.context.active_object
    ob.name = name
    ob.scale = (size[0], size[1], size[2])
    ob.location = (loc[0], loc[1], loc[2] + size[2] * 0.5)
    ob.rotation_euler = Euler((0.0, 0.0, math.radians(rot_z_deg)), "XYZ")
    ob.data.materials.append(mat)
    if parent is not None:
        ob.parent = parent
    return ob


def add_cyl(name, loc, radius, height, mat, verts=16, parent=None):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=radius, depth=height, location=(0.0, 0.0, 0.0))
    ob = bpy.context.active_object
    ob.name = name
    ob.location = (loc[0], loc[1], loc[2] + height * 0.5)
    ob.data.materials.append(mat)
    if parent is not None:
        ob.parent = parent
    return ob


def make_root(name, x, y, z, yaw_deg):
    root = bpy.data.objects.new(name, None)
    bpy.context.collection.objects.link(root)
    root.location = (x, y, z)
    root.rotation_euler = Euler((0.0, 0.0, math.radians(yaw_deg)), "XYZ")
    return root


def floor_base_rgb(floor_def, tint, grime):
    base = {
        "WoodFloor": (0.52, 0.36, 0.22),
        "StoneTile": (0.72, 0.70, 0.65),
        "Carpet": (0.48, 0.26, 0.28),
        "SterileTile": (0.82, 0.88, 0.90),
        "SmoothedStone": (0.50, 0.52, 0.54),
        "Flagstone": (0.56, 0.53, 0.48),
        "PackedDirt": (0.40, 0.32, 0.24),
    }.get(floor_def, (0.60, 0.58, 0.54))
    g = 1.0 - grime * 0.30
    return (
        max(0.05, min(1.0, base[0] * (0.65 + 0.35 * tint[0]) * g)),
        max(0.05, min(1.0, base[1] * (0.65 + 0.35 * tint[1]) * g)),
        max(0.05, min(1.0, base[2] * (0.65 + 0.35 * tint[2]) * g)),
    )


spec = PLAN["spec"]
W = spec["width"]
D = spec["depth"]
STOREY_H = spec.get("storeyHeightM", 3.0)
Z0 = LEVEL * STOREY_H

# Studio ground plinth under the building (strictly below Z0 - 0.045 to avoid coplanar Z-fighting!)
ground_mat = get_mat("StudioGround", (0.24, 0.25, 0.26), rough=0.92)
add_box("StudioGround", (W * 0.5, D * 0.5, Z0 - 0.42), (W + 24.0, D + 24.0, 0.30), ground_mat)
plinth_mat = get_mat("Plinth", (0.36, 0.35, 0.33), rough=0.88)
add_box("Plinth", (W * 0.5, D * 0.5, Z0 - 0.165), (W + 0.4, D + 0.4, 0.12), plinth_mat)

# Build room map & floor slabs per room
rooms_by_id = {r["id"]: r for r in PLAN["rooms"] if r["level"] == LEVEL}
level_data = None
for ld in PLAN["levels"]:
    if ld["level"] == LEVEL:
        level_data = ld
        break

if level_data is None:
    raise SystemExit(f"Level {LEVEL} not found in plan")

rows = level_data["rows"]

# Draw per-room textured floor slabs (top cleanly at Z0, well above plinth top at Z0 - 0.045!)
for r in rooms_by_id.values():
    x0, y0, x1, y1 = r["bounds"]
    fs = r["floorSurface"]
    rgb = floor_base_rgb(r["floorDef"], fs["tint"], fs["grime"])
    fmat = get_floor_mat(f"Floor_{r['id']}", r["floorDef"], rgb, fs["grime"])
    rw = (x1 - x0 + 1)
    rd = (y1 - y0 + 1)
    add_box(f"FloorRoom_{r['id']}", (x0 + rw * 0.5, y0 + rd * 0.5, Z0 - 0.04), (rw + 0.04, rd + 0.04, 0.04), fmat)

# Wall & opening materials
era = spec.get("era", "Reach")
wall_base = {
    "Concord": (0.90, 0.87, 0.79),
    "Lattice": (0.82, 0.80, 0.74),
    "Reach": (0.76, 0.77, 0.74),
    "Fray": (0.68, 0.62, 0.54),
}.get(era, (0.76, 0.76, 0.72))

outer_wall_mat = get_mat("OuterWall", wall_base, rough=0.82)
inner_wall_mat = get_mat("InnerWall", (wall_base[0] * 0.94, wall_base[1] * 0.94, wall_base[2] * 0.94), rough=0.80)
wall_cap_mat = get_mat("WallCap", (0.16, 0.17, 0.18), rough=0.90)
glass_mat = get_mat("WindowGlass", (0.58, 0.78, 0.88), rough=0.10, alpha=0.45)
frame_mat = get_mat("FrameDark", (0.20, 0.22, 0.24), rough=0.50, metallic=0.40)
door_mat = get_mat("DoorWood", (0.48, 0.30, 0.18), rough=0.60)
autodoor_mat = get_mat("DoorAuto", (0.58, 0.64, 0.68), rough=0.35, metallic=0.65)

openings_by_cell = {}
for op in PLAN["openings"]:
    if op["level"] == LEVEL:
        openings_by_cell[(op["cell"][0], op["cell"][1])] = op


def is_wall_char(c):
    return c in ("#", "|", "D", "W")


# Draw walls, windows, and doors with clean cutaway heights in iso view
for y in range(D):
    for x in range(W):
        ch = rows[y][x]
        if ch not in ("#", "|", "D", "W"):
            continue
        # Cutaway front (South y=0) and East (x=W-1) outer walls lower in iso view so interior is unobstructed!
        is_front_cut = (VIEW == "iso") and (y == 0 or x == W - 1)
        if VIEW == "top":
            wh = 1.45
        elif is_front_cut:
            wh = 0.58
        elif ch == "#":
            wh = 2.45
        else:
            wh = 2.15

        cx = x + 0.5
        cy = y + 0.5

        if ch in ("#", "|"):
            mat = outer_wall_mat if ch == "#" else inner_wall_mat
            # Check neighbors to draw crisp 0.28m walls joined cleanly
            w_l = x > 0 and is_wall_char(rows[y][x - 1])
            w_r = x + 1 < W and is_wall_char(rows[y][x + 1])
            w_d = y > 0 and is_wall_char(rows[y - 1][x])
            w_u = y + 1 < D and is_wall_char(rows[y + 1][x])
            thick = 0.28 if ch == "#" else 0.22
            sx = 1.0 if (w_l or w_r) else thick
            sy = 1.0 if (w_d or w_u) else thick
            if (w_l or w_r) and (w_d or w_u):
                # Corner / T-junction: draw clean non-coplanar joined pier + arms
                add_box(f"WallPier_{x}_{y}", (cx, cy, Z0), (thick + 0.01, thick + 0.01, wh), mat)
                add_box(f"CapPier_{x}_{y}", (cx, cy, Z0 + wh), (thick + 0.02, thick + 0.02, 0.044), wall_cap_mat)
                arm_len = (1.0 - thick) * 0.5
                if w_l:
                    add_box(f"WallL_{x}_{y}", (cx - thick * 0.5 - arm_len * 0.5, cy, Z0), (arm_len, thick, wh), mat)
                    add_box(f"CapL_{x}_{y}", (cx - thick * 0.5 - arm_len * 0.5, cy, Z0 + wh), (arm_len, thick, 0.04), wall_cap_mat)
                if w_r:
                    add_box(f"WallR_{x}_{y}", (cx + thick * 0.5 + arm_len * 0.5, cy, Z0), (arm_len, thick, wh), mat)
                    add_box(f"CapR_{x}_{y}", (cx + thick * 0.5 + arm_len * 0.5, cy, Z0 + wh), (arm_len, thick, 0.04), wall_cap_mat)
                if w_d:
                    add_box(f"WallD_{x}_{y}", (cx, cy - thick * 0.5 - arm_len * 0.5, Z0), (thick, arm_len, wh), mat)
                    add_box(f"CapD_{x}_{y}", (cx, cy - thick * 0.5 - arm_len * 0.5, Z0 + wh), (thick, arm_len, 0.04), wall_cap_mat)
                if w_u:
                    add_box(f"WallU_{x}_{y}", (cx, cy + thick * 0.5 + arm_len * 0.5, Z0), (thick, arm_len, wh), mat)
                    add_box(f"CapU_{x}_{y}", (cx, cy + thick * 0.5 + arm_len * 0.5, Z0 + wh), (thick, arm_len, 0.04), wall_cap_mat)
            else:
                add_box(f"Wall_{x}_{y}", (cx, cy, Z0), (sx, sy, wh), mat)
                add_box(f"Cap_{x}_{y}", (cx, cy, Z0 + wh), (sx, sy, 0.04), wall_cap_mat)

        elif ch == "W":
            # Window: lower sill + glass pane (if tall enough in cutaway)
            w_l = x > 0 and is_wall_char(rows[y][x - 1])
            w_r = x + 1 < W and is_wall_char(rows[y][x + 1])
            horiz = w_l or w_r
            sill_h = min(0.85, wh)
            sx = 1.0 if horiz else 0.28
            sy = 0.28 if horiz else 1.0
            add_box(f"WinSill_{x}_{y}", (cx, cy, Z0), (sx, sy, sill_h), outer_wall_mat)
            if wh > sill_h + 0.2:
                gh = wh - sill_h - 0.12
                gsx = 0.92 if horiz else 0.08
                gsy = 0.08 if horiz else 0.92
                add_box(f"WinGlass_{x}_{y}", (cx, cy, Z0 + sill_h), (gsx, gsy, gh), glass_mat)
                add_box(f"WinHead_{x}_{y}", (cx, cy, Z0 + sill_h + gh), (sx, sy, 0.12), frame_mat)

        elif ch == "D":
            op = openings_by_cell.get((x, y), {})
            w_l = x > 0 and is_wall_char(rows[y][x - 1])
            w_r = x + 1 < W and is_wall_char(rows[y][x + 1])
            horiz = w_l or w_r
            # Door jambs + threshold + slightly open leaf (unless missingLeaf)
            add_box(f"DoorThresh_{x}_{y}", (cx, cy, Z0), (1.0 if horiz else 0.24, 0.24 if horiz else 1.0, 0.03), frame_mat)
            if not op.get("missingLeaf", False):
                dmat = autodoor_mat if op.get("defName") in ("Autodoor", "GlassDoor") else door_mat
                dh = min(2.05, wh)
                if horiz:
                    add_box(f"DoorLeaf_{x}_{y}", (cx - 0.12, cy + 0.24, Z0 + 0.03), (0.82, 0.07, dh), dmat, rot_z_deg=35.0)
                else:
                    add_box(f"DoorLeaf_{x}_{y}", (cx + 0.24, cy - 0.12, Z0 + 0.03), (0.07, 0.82, dh), dmat, rot_z_deg=-35.0)


# Multi-part stand-in furniture builders (origin bottom-centre, facing -Y at yaw=0)
white_mat = get_mat("Linen", (0.90, 0.89, 0.86), rough=0.85)
dark_wood = get_mat("DarkWood", (0.34, 0.22, 0.14), rough=0.62)
steel_mat = get_mat("SteelFrame", (0.34, 0.36, 0.39), rough=0.40, metallic=0.75)
brass_mat = get_mat("Brass", (0.82, 0.66, 0.24), rough=0.30, metallic=0.85)
leaf_mat = get_mat("PlantLeaf", (0.16, 0.44, 0.18), rough=0.65)
stock_colors = [
    (0.76, 0.56, 0.32), (0.32, 0.54, 0.68), (0.72, 0.34, 0.28),
    (0.46, 0.62, 0.36), (0.82, 0.78, 0.48), (0.64, 0.44, 0.58)
]

for p in PLAN["pieces"]:
    if p["level"] != LEVEL:
        continue
    mount = p["mount"]
    # Skip ceiling lamps in top view and keep them unobtrusive in iso view
    if mount == "ceiling":
        if VIEW == "iso":
            pos = p["position"]
            # Warm interior point light slightly below ceiling height!
            ldata = bpy.data.lights.new(f"RoomLight_{p['id']}", type="POINT")
            ldata.energy = 110.0 if p["propId"] == "Chandelier" else 75.0
            ldata.color = (1.0, 0.90, 0.74) if p["propId"] == "Chandelier" else (1.0, 0.95, 0.88)
            ldata.shadow_soft_size = 0.35
            lob = bpy.data.objects.new(f"RoomLight_{p['id']}", ldata)
            lob.location = (pos[0], pos[1], Z0 + 2.35)
            bpy.context.collection.objects.link(lob)
        continue

    px, py, pz = p["position"]
    # Unrotate sizeM back to local frame (since InteriorGen swapped sizeM.x/y for yaw 90/270)
    yaw = p["yawDeg"]
    q = int(round(yaw)) % 360
    smx, smy, smz = p["sizeM"]
    if q in (90, 270) and mount == "floor":
        lx, ly, lz = smy, smx, smz
    else:
        lx, ly, lz = smx, smy, smz

    tint = p["tint"]
    g = 1.0 - p.get("grime", 0.2) * 0.28
    rgb = (tint[0] * g, tint[1] * g, tint[2] * g)
    main_mat = get_mat(f"Prop_{p['propId']}", rgb, rough=0.62)
    shape = p.get("shape", "box")
    root = make_root(f"Piece_{p['id']}_{p['propId']}", px, py, pz, yaw)

    if shape == "bed" or shape == "bunk":
        # Frame + mattress + blanket + pillow(s) at +Y headboard!
        add_box("Frame", (0, 0, 0), (lx, ly, 0.24), dark_wood, parent=root)
        add_box("Headboard", (0, ly * 0.45, 0.24), (lx, 0.08, 0.56), dark_wood, parent=root)
        add_box("Mattress", (0, 0, 0.24), (lx * 0.94, ly * 0.92, 0.22), white_mat, parent=root)
        add_box("Blanket", (0, -ly * 0.14, 0.46), (lx * 0.95, ly * 0.62, 0.07), main_mat, parent=root)
        add_box("Pillow", (0, ly * 0.28, 0.46), (lx * 0.72, 0.32, 0.12), white_mat, parent=root)
        if shape == "bunk":
            for sx in (-lx * 0.44, lx * 0.44):
                for sy in (-ly * 0.44, ly * 0.44):
                    add_box("Post", (sx, sy, 0), (0.07, 0.07, lz), steel_mat, parent=root)
            add_box("TopFrame", (0, 0, 1.15), (lx, ly, 0.16), steel_mat, parent=root)
            add_box("TopBlanket", (0, -ly * 0.10, 1.31), (lx * 0.92, ly * 0.70, 0.14), main_mat, parent=root)

    elif shape in ("table", "desk"):
        add_box("Top", (0, 0, lz - 0.07), (lx, ly, 0.07), main_mat, parent=root)
        for sx in (-lx * 0.42, lx * 0.42):
            for sy in (-ly * 0.42, ly * 0.42):
                add_box("Leg", (sx, sy, 0), (0.07, 0.07, lz - 0.07), dark_wood, parent=root)
        if shape == "desk":
            add_box("Monitor", (0, ly * 0.20, lz), (0.46, 0.06, 0.34), frame_mat, parent=root)

    elif shape == "counter":
        if p["propId"] == "CT_P_NoodleBar":
            # Open-front noodle stall: serving counter + 4 canopy corner posts + overhead fascia hood
            add_box("Body", (0, 0, 0), (lx, ly * 0.86, 0.90), main_mat, parent=root)
            add_box("CounterTop", (0, 0, 0.90), (lx * 1.02, ly * 0.94, 0.08), dark_wood, parent=root)
            for sx in (-lx * 0.45, lx * 0.45):
                for sy in (-ly * 0.40, ly * 0.40):
                    add_box("Post", (sx, sy, 0.98), (0.07, 0.07, lz - 1.25), steel_mat, parent=root)
            add_box("Canopy", (0, 0, lz - 0.28), (lx * 1.04, ly * 0.96, 0.26), main_mat, parent=root)
        else:
            add_box("Body", (0, 0, 0), (lx, ly * 0.86, lz - 0.08), main_mat, parent=root)
            add_box("CounterTop", (0, 0, lz - 0.08), (lx * 1.02, ly * 0.96, 0.08), dark_wood, parent=root)

    elif shape in ("chair", "armchair"):
        seat_h = 0.44
        add_box("Seat", (0, 0, seat_h - 0.06), (lx * 0.62, ly * 0.62, 0.07), main_mat, parent=root)
        add_box("Back", (0, ly * 0.26, seat_h), (lx * 0.62, 0.08, lz - seat_h), main_mat, parent=root)
        for sx in (-lx * 0.24, lx * 0.24):
            for sy in (-ly * 0.24, ly * 0.24):
                add_box("Leg", (sx, sy, 0), (0.05, 0.05, seat_h - 0.06), dark_wood, parent=root)
        if shape == "armchair":
            add_box("ArmL", (-lx * 0.30, 0, seat_h - 0.02), (0.10, ly * 0.58, 0.24), main_mat, parent=root)
            add_box("ArmR", (lx * 0.30, 0, seat_h - 0.02), (0.10, ly * 0.58, 0.24), main_mat, parent=root)

    elif shape == "stool":
        add_cyl("StoolLeg", (0, 0, 0), 0.06, lz - 0.06, steel_mat, verts=12, parent=root)
        add_cyl("StoolTop", (0, 0, lz - 0.06), 0.22, 0.06, main_mat, verts=16, parent=root)

    elif shape == "sofa":
        add_box("Base", (0, 0, 0.06), (lx, ly * 0.86, 0.38), main_mat, parent=root)
        add_box("Back", (0, ly * 0.32, 0.44), (lx, 0.22, 0.44), main_mat, parent=root)
        add_box("ArmL", (-lx * 0.44, 0, 0.34), (0.18, ly * 0.84, 0.30), main_mat, parent=root)
        add_box("ArmR", (lx * 0.44, 0, 0.34), (0.18, ly * 0.84, 0.30), main_mat, parent=root)

    elif shape == "bench" and p.get("category") == "seating":
        add_box("Seat", (0, -0.05, 0.42), (lx, ly * 0.62, 0.08), main_mat, parent=root)
        add_box("Back", (0, ly * 0.26, 0.48), (lx, 0.08, lz - 0.50), main_mat, parent=root)
        add_box("LegL", (-lx * 0.42, 0, 0), (0.08, ly * 0.54, 0.42), dark_wood, parent=root)
        add_box("LegR", (lx * 0.42, 0, 0), (0.08, ly * 0.54, 0.42), dark_wood, parent=root)

    elif shape in ("bench", "machine"):
        if p.get("category") in ("kitchen", "workshop", "lab"):
            # Sturdy workbench / stove / sink with solid worktop, under-frame, and upper equipment
            add_box("BaseCab", (0, 0, 0), (lx * 0.94, ly * 0.82, 0.78), main_mat, parent=root)
            add_box("WorkTop", (0, 0, 0.78), (lx * 0.98, ly * 0.88, 0.08), steel_mat, parent=root)
            if lz > 0.96:
                add_box("ToolRig", (0, ly * 0.14, 0.86), (lx * 0.52, ly * 0.36, lz - 0.86), steel_mat, parent=root)
        else:
            add_box("MachineBase", (0, 0, 0), (lx * 0.92, ly * 0.84, lz * 0.72), main_mat, parent=root)
            add_box("MachineTop", (0, ly * 0.12, lz * 0.72), (lx * 0.70, ly * 0.48, lz * 0.28), steel_mat, parent=root)

    elif shape in ("shelf", "cabinet"):
        if shape == "cabinet":
            add_box("CabBody", (0, 0, 0), (lx, ly * 0.80, lz), main_mat, parent=root)
        else:
            # Open rack with uprights, shelves, and visible stored item boxes!
            add_box("SideL", (-lx * 0.46, 0, 0), (0.06, ly * 0.78, lz), steel_mat, parent=root)
            add_box("SideR", (lx * 0.46, 0, 0), (0.06, ly * 0.78, lz), steel_mat, parent=root)
            tiers = 3
            for t in range(tiers):
                tz = 0.22 + t * ((lz - 0.35) / tiers)
                add_box(f"Tier_{t}", (0, 0, tz), (lx * 0.94, ly * 0.76, 0.04), main_mat, parent=root)
            # Draw actual stored items sitting on the shelves!
            items = p.get("storedItems", [])
            for si, st in enumerate(items[:6]):
                tier = si % tiers
                col_i = si // tiers
                tz = 0.26 + tier * ((lz - 0.35) / tiers)
                sx_off = -lx * 0.28 + (col_i * 0.45 + (si % 2) * 0.14) * (lx * 0.5)
                sx_off = max(-lx * 0.36, min(lx * 0.36, sx_off))
                smat = get_mat(f"Stock_{si % len(stock_colors)}", stock_colors[si % len(stock_colors)], rough=0.70)
                add_box(f"Item_{si}", (sx_off, 0, tz), (0.28, 0.28, 0.24), smat, parent=root)

    elif shape == "plant":
        add_cyl("Pot", (0, 0, 0), min(lx, ly) * 0.28, 0.38, get_mat("Terracotta", (0.62, 0.36, 0.24), 0.78), parent=root)
        add_cyl("Foliage", (0, 0, 0.36), min(lx, ly) * 0.42, lz - 0.36, leaf_mat, verts=8, parent=root)

    elif shape == "toilet":
        add_box("Tank", (0, 0.24, 0.35), (0.42, 0.20, 0.42), white_mat, parent=root)
        add_cyl("Bowl", (0, -0.04, 0), 0.22, 0.42, white_mat, parent=root)

    elif shape == "basin":
        add_box("Pedestal", (0, 0.16, 0), (0.24, 0.24, 0.76), white_mat, parent=root)
        add_box("SinkTop", (0, 0.12, 0.76), (0.56, 0.42, 0.12), white_mat, parent=root)

    elif shape == "shower":
        add_box("Tray", (0, 0, 0), (lx, ly, 0.08), white_mat, parent=root)
        add_box("GlassWall", (0, -ly * 0.45, 0.08), (lx, 0.04, 1.85), glass_mat, parent=root)

    elif shape == "rug":
        add_box("Rug", (0, 0, 0), (lx, ly, 0.025), main_mat, parent=root)

    elif shape == "rug_round":
        add_cyl("RugRound", (0, 0, 0), min(lx, ly) * 0.48, 0.025, main_mat, verts=28, parent=root)

    elif shape == "wall_frame" or shape == "wall_lamp":
        # Hide wall-mounted pieces attached to front (y=0) or east (x=W-1) cutaway dwarf walls in iso view
        if VIEW == "iso" and ((py < 1.3 and int(round(yaw)) % 360 == 180) or (px > W - 1.3 and int(round(yaw)) % 360 == 270)):
            bpy.data.objects.remove(root, do_unlink=True)
            continue
        root.rotation_euler = Euler((0.0, 0.0, 0.0), "XYZ")
        add_box("Frame", (0, 0, 0), (smx, smy, smz), main_mat, parent=root)

    elif shape == "stairs":
        steps = 8
        for s in range(steps):
            sh = (s + 1) * (lz / steps)
            sy = -ly * 0.5 + (s + 0.5) * (ly / steps)
            add_box(f"Step_{s}", (0, sy, 0), (lx, ly / steps + 0.02, sh), main_mat, parent=root)

    elif shape == "cylinder":
        add_cyl("Cyl", (0, 0, 0), min(lx, ly) * 0.40, lz, main_mat, verts=20, parent=root)

    elif shape == "sculpture":
        add_box("Plinth", (0, 0, 0), (lx * 0.65, ly * 0.65, 0.55), get_mat("StonePlinth", (0.76, 0.74, 0.70), 0.75), parent=root)
        add_cyl("Statue", (0, 0, 0.55), min(lx, ly) * 0.28, lz - 0.55, brass_mat, verts=12, parent=root)

    elif shape == "podium":
        add_box("Podium", (0, 0, 0), (lx * 0.65, ly * 0.65, lz), main_mat, parent=root)

    elif shape == "lamp":
        add_cyl("LampBase", (0, 0, 0), 0.14, lz * 0.78, steel_mat, verts=12, parent=root)
        add_cyl("LampShade", (0, 0, lz * 0.78), 0.22, lz * 0.22, get_mat("LampGlow", (1.0, 0.88, 0.62), 0.3, emission=3.0), verts=14, parent=root)

    elif shape == "clutter_small":
        add_box("ClutterA", (0, 0, 0), (lx * 0.75, ly * 0.75, lz), main_mat, parent=root)
        add_cyl("ClutterB", (0.09, -0.06, 0), 0.05, lz * 1.15, white_mat, verts=10, parent=root)

    elif shape == "debris":
        add_box("DebrisA", (0, 0, 0), (lx, ly * 0.8, lz), main_mat, rot_z_deg=22.0, parent=root)
        add_box("DebrisB", (0.14, 0.10, 0), (lx * 0.6, ly * 0.6, lz * 0.75), dark_wood, rot_z_deg=-35.0, parent=root)

    else:
        add_box("Box", (0, 0, 0), (lx, ly, lz), main_mat, parent=root)


# Filth piles (Dirt, Ash, Blood) for lived-in / abandoned / looted visibility
filth_colors = {
    "Dirt": (0.14, 0.10, 0.06),
    "Ash": (0.09, 0.09, 0.10),
    "Blood": (0.24, 0.02, 0.02),
}
for fi, fl in enumerate(PLAN.get("filth", [])):
    if fl["level"] != LEVEL:
        continue
    fx, fy = fl["cell"]
    fmat = get_mat(f"Filth_{fl['defName']}", filth_colors.get(fl["defName"], (0.12, 0.09, 0.06)), rough=0.95)
    rad = 0.18 + 0.05 * fl.get("thickness", 1)
    add_cyl(f"FilthA_{fi}", (fx + 0.46, fy + 0.52, Z0 + 0.006), rad, 0.006, fmat, verts=9)
    add_cyl(f"FilthB_{fi}", (fx + 0.58, fy + 0.42, Z0 + 0.009), rad * 0.72, 0.006, fmat, verts=7)

# World lighting: warm tropical sky + angled sun
world = bpy.data.worlds.new("InteriorWorld")
scene.world = world
bg = world.node_tree.nodes["Background"]
bg.inputs["Color"].default_value = (0.68, 0.78, 0.90, 1.0)
bg.inputs["Strength"].default_value = 0.65

sun_data = bpy.data.lights.new("Sun", type="SUN")
sun_data.energy = 3.2
sun_data.color = (1.0, 0.94, 0.84)
sun_data.angle = math.radians(2.5)
sun_ob = bpy.data.objects.new("Sun", sun_data)
sun_ob.rotation_euler = Euler((math.radians(48.0), math.radians(15.0), math.radians(38.0)), "XYZ")
bpy.context.collection.objects.link(sun_ob)

# Camera framing
cam_data = bpy.data.cameras.new("Cam")
cam_ob = bpy.data.objects.new("Cam", cam_data)
bpy.context.collection.objects.link(cam_ob)
scene.camera = cam_ob

cx, cy = W * 0.5, D * 0.5
span = max(W, D)

if VIEW == "top":
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = span * 1.16
    cam_ob.location = (cx, cy, Z0 + 22.0)
    cam_ob.rotation_euler = Euler((0.0, 0.0, 0.0), "XYZ")
else:
    cam_data.type = "PERSP"
    cam_data.lens = 42.0
    dist = span * 1.32
    cam_ob.location = (cx + dist * 0.68, cy - dist * 0.84, Z0 + dist * 0.86)
    target = Vector((cx, cy, Z0 + 0.65))
    direction = target - cam_ob.location
    cam_ob.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()

os.makedirs(os.path.dirname(os.path.abspath(OPTS["out"])), exist_ok=True)
scene.render.filepath = OPTS["out"]
bpy.ops.render.render(write_still=True)
print(f"Rendered {OPTS['out']} ({VIEW}, level={LEVEL}, {scene.render.resolution_x}x{scene.render.resolution_y})")
