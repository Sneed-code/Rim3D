"""Headless Blender 5.3 preview renderer for colony::caves JSON output.

Usage:
    blender -b --python preview.py -- <input.json> <out.jpg> [three_quarter|top|close]

Builds a fast merged bmesh of the tropical terrain, cutaway mountain rock massif (so interior caves,
cenotes, river/sea caves, mine adits, and quarry benches are clearly visible), water table surface,
waterfalls, skylight shafts, and distinct stand-in meshes for every cave & mine prop, lit by sun + sky
plus real point lights for mine lamps, hive glow pods, and skylights.
"""
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    if len(argv) < 2:
        raise SystemExit("Usage: blender -b --python preview.py -- <input.json> <out.jpg> [three_quarter|top|close]")
    return argv[0], argv[1], (argv[2] if len(argv) >= 3 else "three_quarter")


def make_mat(name, color, roughness=0.82, metallic=0.0, emission=0.0, alpha=1.0):
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (color[0], color[1], color[2], 1.0)
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    if emission > 0.0:
        bsdf.inputs["Emission Color"].default_value = (color[0], color[1], color[2], 1.0)
        bsdf.inputs["Emission Strength"].default_value = emission
    if alpha < 0.99:
        bsdf.inputs["Alpha"].default_value = alpha
    return m


def add_box(bm, mat_idx, xf, sx, sy, sz, z_base=0.0):
    m = xf @ Matrix.Translation((0.0, 0.0, z_base + sz * 0.5)) @ Matrix.Diagonal((sx, sy, sz, 1.0))
    ret = bmesh.ops.create_cube(bm, size=1.0, matrix=m)
    verts = set(ret["verts"])
    for f in bm.faces:
        if all(v in verts for v in f.verts):
            f.material_index = mat_idx


def add_cone(bm, mat_idx, xf, rx, ry, h, segs=10, inverted=False, z_base=0.0):
    r1 = 0.04 if inverted else 0.5
    r2 = 0.5 if inverted else 0.04
    m = xf @ Matrix.Translation((0.0, 0.0, z_base + h * 0.5)) @ Matrix.Diagonal((rx, ry, h, 1.0))
    ret = bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=segs, radius1=r1, radius2=r2, depth=1.0, matrix=m)
    verts = set(ret["verts"])
    for f in bm.faces:
        if all(v in verts for v in f.verts):
            f.material_index = mat_idx


def add_cyl(bm, mat_idx, xf, rx, ry, h, segs=10, z_base=0.0):
    m = xf @ Matrix.Translation((0.0, 0.0, z_base + h * 0.5)) @ Matrix.Diagonal((rx, ry, h, 1.0))
    ret = bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=segs, radius1=0.5, radius2=0.5, depth=1.0, matrix=m)
    verts = set(ret["verts"])
    for f in bm.faces:
        if all(v in verts for v in f.verts):
            f.material_index = mat_idx


def add_ico(bm, mat_idx, xf, sx, sy, sz, z_base=0.0):
    m = xf @ Matrix.Translation((0.0, 0.0, z_base + sz * 0.5)) @ Matrix.Diagonal((sx * 0.5, sy * 0.5, sz * 0.5, 1.0))
    ret = bmesh.ops.create_icosphere(bm, subdivisions=1, radius=1.0, matrix=m)
    verts = set(ret["verts"])
    for f in bm.faces:
        if all(v in verts for v in f.verts):
            f.material_index = mat_idx


def build_scene(json_path, out_path, view_mode):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    data = json.load(open(json_path, encoding="utf-8"))

    w = data["width"]
    h = data["height"]
    water_table = data["waterTable"]
    terrain = data["terrain"]
    roof = data["roof"]
    zone = data["zone"]
    ground_h = data["groundHeight"]
    rock_h = data["rockHeight"]
    surface = data["surface"]

    # ---------- Material palette (rich tropical tones tuned for AgX -2.5 exposure) ----------
    mats = [
        make_mat("Soil", (0.09, 0.20, 0.05), 0.92),                  # 0 lush tropical jungle floor
        make_mat("Sand", (0.52, 0.42, 0.24), 0.90),                  # 1 warm sand / river bank
        make_mat("Mud", (0.14, 0.10, 0.06), 0.35),                   # 2 wet cave mud
        make_mat("CaveFloor_Limestone", (0.34, 0.31, 0.26), 0.78),   # 3 rough cave limestone floor
        make_mat("CaveFloor_Flowstone", (0.62, 0.54, 0.38), 0.32),   # 4 glossy travertine flowstone
        make_mat("CaveFloor_Basalt", (0.10, 0.12, 0.14), 0.46),      # 5 dark wet cave basalt
        make_mat("CaveFloor_Guano", (0.16, 0.12, 0.08), 0.86),       # 6 dark organic guano floor
        make_mat("MineFloor", (0.24, 0.20, 0.16), 0.84),             # 7 dusty mine drift floor
        make_mat("QuarryBench", (0.50, 0.46, 0.36), 0.85),           # 8 cut limestone quarry bench
        make_mat("QuarryRamp", (0.42, 0.34, 0.24), 0.88),            # 9 packed dirt quarry haul ramp
        make_mat("RockSide", (0.20, 0.19, 0.17), 0.88),              # 10 weathered limestone/slate cliff face
        make_mat("RockTopCut", (0.12, 0.15, 0.11), 0.92),            # 11 mossy mountain cutaway cap
        make_mat("WaterDeep", (0.02, 0.14, 0.19), 0.05, 0.0, 0.0, 0.92),     # 12 deep turquoise water
        make_mat("WaterShallow", (0.06, 0.30, 0.32), 0.06, 0.0, 0.0, 0.80),  # 13 shallow tropical water
        make_mat("Waterfall", (0.65, 0.88, 0.96), 0.10, 0.0, 0.8, 0.78),     # 14 waterfall sheet
        make_mat("SkylightBeam", (1.0, 0.94, 0.76), 0.5, 0.0, 1.8, 0.16),    # 15 sunbeam cone
    ]

    # ---------- 1. Floor & Cutaway Mountain Rock Mesh ----------
    bm_terr = bmesh.new()
    bm_water = bmesh.new()

    # CellTerrain enum: 0=Water, 1=Sand, 2=Soil, 3=Rock, 4=RoughStone, 7=ShallowWater, 8=Marsh, 9=Mud
    # CaveZone enum: 0=None, 1=NaturalTunnel, 2=Chamber, 3=Cenote, 4=RiverCave, 5=SeaCave, 6=Skylight, 7=MineAdit, 8=MineCollapse, 9=QuarryBench, 10=QuarryRamp
    def cell_mat(i):
        t = terrain[i]
        z = zone[i]
        s = surface[i]
        if t == 1:
            return 1
        if t == 9:
            return 2
        if t in (0, 7):
            return 2 if z != 0 else 1
        if z == 7 or z == 8:
            return 7
        if z == 9:
            return 8
        if z == 10:
            return 9
        if z != 0:
            if s == 2:
                return 4
            if s == 3:
                return 5
            if s == 4:
                return 6
            if s == 0:
                return 2
            return 3
        return 0

    cut_cap_h = 5.4 if view_mode != "close" else 8.5
    dirs = [(1, 0), (-1, 0), (0, 1), (0, -1)]

    for y in range(h):
        for x in range(w):
            i = y * w + x
            t = terrain[i]
            gz = ground_h[i]
            if t == 3:
                # Cutaway rock block: capped so tunnels, cenotes, mines & quarries read cleanly from above/3-4
                top_z = gz + min(rock_h[i], cut_cap_h)
                v0 = bm_terr.verts.new((x, y, top_z))
                v1 = bm_terr.verts.new((x + 1, y, top_z))
                v2 = bm_terr.verts.new((x + 1, y + 1, top_z))
                v3 = bm_terr.verts.new((x, y + 1, top_z))
                f_top = bm_terr.faces.new((v0, v1, v2, v3))
                f_top.material_index = 11

                # Exposed cliff / cave wall faces only where neighbour is non-Rock or shorter
                for dx, dy in dirs:
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < w and 0 <= ny < h:
                        ni = ny * w + nx
                        nt = terrain[ni]
                        nz = ground_h[ni] if nt != 3 else (ground_h[ni] + min(rock_h[ni], cut_cap_h))
                        if nz >= top_z - 0.05:
                            continue
                    else:
                        nz = gz - 1.0
                    if dx == 1:
                        c0, c1 = (x + 1, y), (x + 1, y + 1)
                    elif dx == -1:
                        c0, c1 = (x, y + 1), (x, y)
                    elif dy == 1:
                        c0, c1 = (x + 1, y + 1), (x, y + 1)
                    else:
                        c0, c1 = (x, y), (x + 1, y)
                    sv0 = bm_terr.verts.new((c0[0], c0[1], nz))
                    sv1 = bm_terr.verts.new((c1[0], c1[1], nz))
                    sv2 = bm_terr.verts.new((c1[0], c1[1], top_z))
                    sv3 = bm_terr.verts.new((c0[0], c0[1], top_z))
                    sf = bm_terr.faces.new((sv0, sv1, sv2, sv3))
                    sf.material_index = 10
            else:
                v0 = bm_terr.verts.new((x, y, gz))
                v1 = bm_terr.verts.new((x + 1, y, gz))
                v2 = bm_terr.verts.new((x + 1, y + 1, gz))
                v3 = bm_terr.verts.new((x, y + 1, gz))
                f = bm_terr.faces.new((v0, v1, v2, v3))
                f.material_index = cell_mat(i)

                # Vertical step skirts where adjacent non-rock cell is lower (quarry benches, cenote rims, river banks)
                for dx, dy in dirs:
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < w and 0 <= ny < h:
                        ni = ny * w + nx
                        if terrain[ni] != 3 and ground_h[ni] < gz - 0.12:
                            nz = ground_h[ni]
                            if dx == 1:
                                c0, c1 = (x + 1, y), (x + 1, y + 1)
                            elif dx == -1:
                                c0, c1 = (x, y + 1), (x, y)
                            elif dy == 1:
                                c0, c1 = (x + 1, y + 1), (x, y + 1)
                            else:
                                c0, c1 = (x, y), (x + 1, y)
                            sv0 = bm_terr.verts.new((c0[0], c0[1], nz))
                            sv1 = bm_terr.verts.new((c1[0], c1[1], nz))
                            sv2 = bm_terr.verts.new((c1[0], c1[1], gz))
                            sv3 = bm_terr.verts.new((c0[0], c0[1], gz))
                            sf = bm_terr.faces.new((sv0, sv1, sv2, sv3))
                            sf.material_index = 10

                if t in (0, 7):
                    wz = max(water_table, gz + 0.15)
                    wv0 = bm_water.verts.new((x, y, wz))
                    wv1 = bm_water.verts.new((x + 1, y, wz))
                    wv2 = bm_water.verts.new((x + 1, y + 1, wz))
                    wv3 = bm_water.verts.new((x, y + 1, wz))
                    wf = bm_water.faces.new((wv0, wv1, wv2, wv3))
                    wf.material_index = 0 if t == 0 else 1

    me_terr = bpy.data.meshes.new("TerrainAndRock")
    bm_terr.to_mesh(me_terr)
    bm_terr.free()
    for m in mats:
        me_terr.materials.append(m)
    ob_terr = bpy.data.objects.new("TerrainAndRock", me_terr)
    scene.collection.objects.link(ob_terr)

    me_water = bpy.data.meshes.new("WaterSurface")
    bm_water.to_mesh(me_water)
    bm_water.free()
    me_water.materials.append(mats[12])
    me_water.materials.append(mats[13])
    ob_water = bpy.data.objects.new("WaterSurface", me_water)
    scene.collection.objects.link(ob_water)

    # ---------- 2. Waterfalls ----------
    for idx_wf, wf in enumerate(data.get("waterfalls", [])):
        bm_wf = bmesh.new()
        lx, ly = wf["lipX"], wf["lipY"]
        px, py = wf["poolX"], wf["poolY"]
        gz_lip = ground_h[min(h - 1, max(0, int(ly))) * w + min(w - 1, max(0, int(lx)))] + min(
            rock_h[min(h - 1, max(0, int(ly))) * w + min(w - 1, max(0, int(lx)))], cut_cap_h)
        v0 = bm_wf.verts.new((lx - 1.2, ly, gz_lip))
        v1 = bm_wf.verts.new((lx + 1.2, ly, gz_lip))
        v2 = bm_wf.verts.new((px + 1.5, py, water_table))
        v3 = bm_wf.verts.new((px - 1.5, py, water_table))
        bm_wf.faces.new((v0, v1, v2, v3))
        me_wf = bpy.data.meshes.new(f"Waterfall_{idx_wf}")
        bm_wf.to_mesh(me_wf)
        bm_wf.free()
        me_wf.materials.append(mats[14])
        scene.collection.objects.link(bpy.data.objects.new(f"Waterfall_{idx_wf}", me_wf))

    # ---------- 3. Props merged into one bmesh with per-group materials ----------
    bm_props = bmesh.new()
    prop_mats = []
    prop_mat_map = {}

    def get_prop_mat_idx(p):
        key = (p["group"], bool(p["emitsLight"]), round(p["color"][0], 2), round(p["color"][1], 2), round(p["color"][2], 2))
        if key not in prop_mat_map:
            col = p["color"]
            emit = 6.0 if p["emitsLight"] else 0.0
            rough = 0.35 if p["group"] in ("flowstone", "crystal", "ore_glint") else (0.55 if p["group"] == "mine_rail" else 0.80)
            metal = 0.75 if p["group"] in ("mine_rail", "mine_cart", "ore_glint") else 0.0
            m = make_mat(f"Prop_{len(prop_mats)}_{p['group']}", col, rough, metal, emit)
            prop_mat_map[key] = len(prop_mats)
            prop_mats.append(m)
        return prop_mat_map[key]

    timber_wood_idx = len(prop_mats)
    prop_mats.append(make_mat("MineTimberBeam", (0.42, 0.28, 0.16), 0.84))
    rail_steel_idx = len(prop_mats)
    prop_mats.append(make_mat("MineRailSteel", (0.46, 0.26, 0.18), 0.50, 0.80))

    for p in data.get("pieces", []):
        mi = get_prop_mat_idx(p)
        sx, sy, sz = p["size"]
        xf = Matrix.Translation((p["x"], p["y"], p["z"])) @ Euler(
            (math.radians(p.get("lean", 0.0)), 0.0, math.radians(p.get("yaw", 0.0))), "XYZ").to_matrix().to_4x4()
        shape = p.get("shape", "box")

        if shape == "timber_set":
            # Two side posts + cap beam
            post_w = 0.24
            span = max(1.6, sx - post_w)
            add_box(bm_props, mi, xf @ Matrix.Translation((-span * 0.5, 0.0, 0.0)), post_w, post_w, sz)
            add_box(bm_props, mi, xf @ Matrix.Translation((span * 0.5, 0.0, 0.0)), post_w, post_w, sz)
            add_box(bm_props, mi, xf @ Matrix.Translation((0.0, 0.0, sz - 0.26)), sx, 0.28, 0.26)
        elif shape == "rail":
            # 3 timber sleepers + twin narrow-gauge steel rails
            for sl in (-0.48, 0.0, 0.48):
                add_box(bm_props, timber_wood_idx, xf @ Matrix.Translation((0.0, sl * sy, 0.0)), sx, 0.16, 0.07)
            for rx in (-0.30, 0.30):
                add_box(bm_props, rail_steel_idx, xf @ Matrix.Translation((rx, 0.0, 0.07)), 0.07, sy, 0.08)
        elif shape == "cart":
            # Wheels + iron hopper
            add_box(bm_props, rail_steel_idx, xf, sx * 0.85, sy * 0.85, sz * 0.25)
            add_box(bm_props, mi, xf, sx, sy, sz * 0.75, z_base=sz * 0.25)
        elif shape == "headframe":
            # Tall timber A-frame derrick over vertical shaft collar with cross-bracing
            add_box(bm_props, mi, xf, sx, sy, 0.45)  # collar cribbing
            for cx_s in (-1.35, 1.35):
                for cy_s in (-1.35, 1.35):
                    add_box(bm_props, mi, xf @ Matrix.Translation((cx_s, cy_s, 0.45)), 0.28, 0.28, sz - 0.8)
            # Horizontal girts at mid-height and top
            for hz in (sz * 0.42, sz * 0.72):
                add_box(bm_props, mi, xf @ Matrix.Translation((0.0, -1.35, hz)), 2.8, 0.18, 0.18)
                add_box(bm_props, mi, xf @ Matrix.Translation((0.0, 1.35, hz)), 2.8, 0.18, 0.18)
                add_box(bm_props, mi, xf @ Matrix.Translation((-1.35, 0.0, hz)), 0.18, 2.8, 0.18)
                add_box(bm_props, mi, xf @ Matrix.Translation((1.35, 0.0, hz)), 0.18, 2.8, 0.18)
            add_box(bm_props, mi, xf @ Matrix.Translation((0.0, 0.0, sz - 0.55)), sx * 0.88, 0.45, 0.45)
            add_cyl(bm_props, rail_steel_idx, xf @ Matrix.Translation((0.0, 0.0, sz - 1.15)), 1.3, 1.3, 0.30, segs=16)
        elif shape == "stalactite":
            add_cone(bm_props, mi, xf, sx, sy, sz, segs=8, inverted=True)
        elif shape == "cone":
            add_cone(bm_props, mi, xf, sx, sy, sz, segs=10, inverted=False)
        elif shape == "cylinder":
            add_cyl(bm_props, mi, xf, sx, sy, sz, segs=10)
        elif shape == "cylinder_x":
            add_cyl(bm_props, mi, xf @ Matrix.Rotation(math.pi * 0.5, 4, "Y"), sz, sy, sx, segs=10)
        elif shape == "disc":
            add_cyl(bm_props, mi, xf, sx, sy, max(0.06, sz), segs=12)
        elif shape in ("boulder", "sphere"):
            add_ico(bm_props, mi, xf, sx, sy, sz)
        elif shape == "crystal":
            add_cone(bm_props, mi, xf, sx, sy, sz, segs=6, inverted=False)
            add_cone(bm_props, mi, xf @ Matrix.Rotation(0.35, 4, "X"), sx * 0.7, sy * 0.7, sz * 0.8, segs=6, inverted=False)
        elif shape == "fern":
            add_box(bm_props, mi, xf @ Matrix.Rotation(0.4, 4, "Z"), sx, 0.12, sz)
            add_box(bm_props, mi, xf @ Matrix.Rotation(-0.4, 4, "Z"), 0.12, sy, sz)
        elif shape == "arch":
            add_box(bm_props, mi, xf @ Matrix.Translation((-sx * 0.4, 0.0, 0.0)), 0.28, sy, sz)
            add_box(bm_props, mi, xf @ Matrix.Translation((sx * 0.4, 0.0, 0.0)), 0.28, sy, sz)
            add_box(bm_props, mi, xf @ Matrix.Translation((0.0, 0.0, sz - 0.3)), sx, sy, 0.3)
        else:
            add_box(bm_props, mi, xf, sx, sy, sz)

    me_props = bpy.data.meshes.new("CaveAndMineProps")
    bm_props.to_mesh(me_props)
    bm_props.free()
    for m in prop_mats:
        me_props.materials.append(m)
    scene.collection.objects.link(bpy.data.objects.new("CaveAndMineProps", me_props))

    # ---------- 4. Lights & Skylight Sunbeam Cones ----------
    bm_beams = bmesh.new()
    for idx_l, l in enumerate(data.get("lights", [])):
        if l["kind"] == "SkylightShaft":
            xf = Matrix.Translation((l["x"], l["y"], l["z"] - 4.0))
            add_cone(bm_beams, 0, xf, l["radiusM"] * 0.85, l["radiusM"] * 0.85, 5.5, segs=14, inverted=False)
        ld = bpy.data.lights.new(f"Light_{idx_l}", "POINT")
        ld.color = tuple(l["color"])
        ld.energy = float(l["intensity"]) * 45.0
        ld.shadow_soft_size = 0.25
        lo = bpy.data.objects.new(f"Light_{idx_l}", ld)
        lo.location = (l["x"], l["y"], l["z"])
        scene.collection.objects.link(lo)

    if len(bm_beams.verts) > 0:
        me_beams = bpy.data.meshes.new("SkylightBeams")
        bm_beams.to_mesh(me_beams)
        bm_beams.free()
        me_beams.materials.append(mats[15])
        scene.collection.objects.link(bpy.data.objects.new("SkylightBeams", me_beams))
    else:
        bm_beams.free()

    # ---------- 4b. Surrounding tropical backdrop (4 outer strips around [0..w] x [0..h] so water stays uncovered) ----------
    bg_mat = make_mat("BackdropJungle", (0.06, 0.14, 0.035), 0.94)
    bg_z = 15.0
    pad = 220.0
    strips = [
        ((-pad * 0.5, h * 0.5, bg_z), (pad, h + pad * 2.0, 1.0)),
        ((w + pad * 0.5, h * 0.5, bg_z), (pad, h + pad * 2.0, 1.0)),
        ((w * 0.5, -pad * 0.5, bg_z), (w, pad, 1.0)),
        ((w * 0.5, h + pad * 0.5, bg_z), (w, pad, 1.0)),
    ]
    for loc, scl in strips:
        bpy.ops.mesh.primitive_plane_add(size=1.0, location=loc)
        p_ob = bpy.context.active_object
        p_ob.scale = scl
        p_ob.data.materials.append(bg_mat)

    # ---------- 5. World Sun + Sky ----------
    world = bpy.data.worlds.new("Sky")
    scene.world = world
    nt = world.node_tree
    sky = nt.nodes.new("ShaderNodeTexSky")
    if hasattr(sky, "sky_type"):
        sky.sky_type = "NISHITA" if "NISHITA" in [e.identifier for e in sky.bl_rna.properties["sky_type"].enum_items] else sky.sky_type
    try:
        sky.sun_elevation = math.radians(40)
        sky.sun_rotation = math.radians(215)
    except AttributeError:
        pass
    nt.links.new(sky.outputs["Color"], nt.nodes["Background"].inputs["Color"])
    nt.nodes["Background"].inputs["Strength"].default_value = 0.35

    sun_d = bpy.data.lights.new("Sun", "SUN")
    sun_d.energy = 3.2
    sun_d.angle = math.radians(1.5)
    sun_o = bpy.data.objects.new("Sun", sun_d)
    sun_o.rotation_euler = Euler((math.radians(50), 0.0, math.radians(35)))
    scene.collection.objects.link(sun_o)

    # ---------- 6. Camera ----------
    cam_d = bpy.data.cameras.new("Cam")
    cam_o = bpy.data.objects.new("Cam", cam_d)
    scene.collection.objects.link(cam_o)
    scene.camera = cam_o

    cx, cy, cz = w * 0.5, h * 0.52, 16.5
    if view_mode == "top":
        eye = Vector((cx, cy - 2.0, max(w, h) * 1.15 + 18.0))
        look = Vector((cx, cy, cz))
        cam_d.lens = 36
    elif view_mode == "close":
        # Focus directly on first mine entrance or cenote/quarry feature
        target = Vector((cx, cy, cz))
        ent_dir = Vector((0.0, -1.0, 0.0))
        for e in data.get("entrances", []):
            if "Mine" in e["kind"] or e["kind"] == "Quarry":
                target = Vector((e["portalX"] + 0.5, e["portalY"] + 0.5, 16.5))
                ent_dir = Vector((e["exteriorX"] - e["portalX"], e["exteriorY"] - e["portalY"], 0.0))
                if ent_dir.length > 0.01:
                    ent_dir.normalize()
                break
        side = Vector((-ent_dir.y, ent_dir.x, 0.0))
        eye = target + ent_dir * 22.0 + side * 13.0 + Vector((0.0, 0.0, 16.0))
        look = target - ent_dir * 6.0
        cam_d.lens = 32
    else:  # three_quarter
        eye = Vector((cx + w * 0.44, cy - h * 0.68, max(w, h) * 0.58 + 16.0))
        look = Vector((cx, cy, cz))
        cam_d.lens = 34

    cam_o.location = eye
    cam_o.rotation_euler = (look - eye).to_track_quat("-Z", "Y").to_euler()

    # ---------- 7. Render ----------
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 1024
    scene.render.resolution_y = 768
    scene.render.image_settings.file_format = "JPEG"
    scene.render.image_settings.quality = 90
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.exposure = -2.5
    scene.render.filepath = os.path.abspath(out_path)
    bpy.ops.render.render(write_still=True)
    print(f"Rendered {out_path} ({view_mode}, {len(data.get('pieces', []))} pieces, {len(data.get('lights', []))} lights)")


if __name__ == "__main__":
    j_path, o_path, mode = parse_args()
    build_scene(j_path, o_path, mode)
