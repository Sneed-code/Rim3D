"""Headless Blender 5.3 preview renderer for colony::caves Pass 2 JSON output.

Usage:
    blender -b --python preview.py -- <input.json> <out.jpg> [mode]

Modes:
    eroded_exterior    Full intact TerrainShape-eroded mountain range (cliff-foot entrances, waterfalls, quarry, vent collars)
    cutaway            Geological section cutaway: front/cave zone sliced at Z_cut to reveal glowing underground tunnels/mines while back mountain ridges rise to full eroded height
    top_cutaway        Overhead cutaway plan view slicing the entire roof above tunnel height so every tunnel, chamber, rail spur & spoil heap reads clearly
    mine_exterior      3/4 exterior view of cliff-foot mine portal, rail spur, volume-sized spoil heap, headframe & mountain-crest vent collar
    interior_tunnel    Eye-level inside a natural karst cave tunnel (rock-kit walls & corners, stalactites, wet limestone, dark fog)
    interior_chamber   Eye-level inside a cave chamber with stalactites, flowstone, cave pool & wet mist
    interior_skylight  Eye-level inside a dark cavern beneath a skylight shaft with volumetric sunbeam & lush ferns
    cenote_rim         Looking down from the eroded karst cenote rim into the turquoise water pool
    cenote_water       Eye-level from the cenote water surface looking up at overhanging rock, foliage, and tropical sky
    interior_mine      Eye-level inside a working mine adit (1.5 m timber sets, rails, switch spur, ore cart, warm 2400K lamps, mine dust fog)
    interior_collapse  Eye-level inside an abandoned mine facing the roof-fall rubble cone & snapped timbers
"""
import json
import math
import os
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector


TEX_DIR = Path(__file__).resolve().parent / "textures"


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    if len(argv) < 2:
        raise SystemExit("Usage: blender -b --python preview.py -- <input.json> <out.jpg> [mode]")
    return argv[0], argv[1], (argv[2] if len(argv) >= 3 else "cutaway")


def load_tex_image(filename):
    path = TEX_DIR / filename
    if not path.exists():
        return None
    if filename in bpy.data.images:
        return bpy.data.images[filename]
    return bpy.data.images.load(str(path), check_existing=True)


def make_pbr_mat(name, color, tex_file=None, tile_m=3.0, roughness=0.82, metallic=0.0,
                 emission=0.0, alpha=1.0, blend_mode="MIX", tint_strength=0.18, bump_strength=0.18):
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    m = bpy.data.materials.new(name)
    nt = m.node_tree
    nodes = nt.nodes
    links = nt.links
    bsdf = nodes["Principled BSDF"]
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    if alpha < 0.99:
        bsdf.inputs["Alpha"].default_value = alpha

    img = load_tex_image(tex_file) if tex_file else None
    if img is not None:
        tc = nodes.new("ShaderNodeTexCoord")
        mp = nodes.new("ShaderNodeMapping")
        inv = 1.0 / max(0.3, tile_m)
        mp.inputs["Scale"].default_value = (inv, inv, inv)
        tex = nodes.new("ShaderNodeTexImage")
        tex.image = img
        tex.projection = "BOX"
        tex.projection_blend = 0.25
        links.new(tc.outputs["Object"], mp.inputs["Vector"])
        links.new(mp.outputs["Vector"], tex.inputs["Vector"])

        if tint_strength > 0.01:
            mix = nodes.new("ShaderNodeMix")
            mix.data_type = "RGBA"
            mix.blend_type = blend_mode
            mix.inputs["Factor"].default_value = tint_strength
            mix.inputs[7].default_value = (color[0], color[1], color[2], 1.0)
            links.new(tex.outputs["Color"], mix.inputs[6])
            links.new(mix.outputs[2], bsdf.inputs["Base Color"])
        else:
            links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])

        if bump_strength > 0.01:
            bump = nodes.new("ShaderNodeBump")
            bump.inputs["Strength"].default_value = bump_strength
            bump.inputs["Distance"].default_value = 0.08
            links.new(tex.outputs["Color"], bump.inputs["Height"])
            links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    else:
        bsdf.inputs["Base Color"].default_value = (color[0], color[1], color[2], 1.0)

    if emission > 0.0:
        bsdf.inputs["Emission Color"].default_value = (color[0], color[1], color[2], 1.0)
        bsdf.inputs["Emission Strength"].default_value = emission
    return m


def add_box(bm, mat_idx, xf, sx, sy, sz, z_base=0.0):
    m = xf @ Matrix.Translation((0.0, 0.0, z_base + sz * 0.5)) @ Matrix.Diagonal((sx, sy, sz, 1.0))
    ret = bmesh.ops.create_cube(bm, size=1.0, matrix=m)
    verts = set(ret["verts"])
    for f in bm.faces:
        if all(v in verts for v in f.verts):
            f.material_index = mat_idx


def add_cone(bm, mat_idx, xf, rx, ry, h, segs=10, inverted=False, z_base=0.0):
    r1 = 0.05 if inverted else 0.5
    r2 = 0.5 if inverted else 0.05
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


def add_craggy_rock(bm, mat_idx, xf, sx, sy, sz, seed_val, z_base=0.0, subdiv=1):
    m = xf @ Matrix.Translation((0.0, 0.0, z_base + sz * 0.5)) @ Matrix.Diagonal((sx * 0.52, sy * 0.52, sz * 0.52, 1.0))
    ret = bmesh.ops.create_icosphere(bm, subdivisions=subdiv, radius=1.0, matrix=m)
    verts = set(ret["verts"])
    center = xf @ Vector((0.0, 0.0, z_base + sz * 0.5))
    for v in verts:
        d = v.co - center
        n = 0.80 + 0.34 * math.sin(v.co.x * 3.1 + seed_val) * math.cos(v.co.y * 2.7 - seed_val * 0.7)
        v.co = center + Vector((d.x * n, d.y * n, d.z * (0.90 + 0.14 * n)))
    for f in bm.faces:
        if all(v in verts for v in f.verts):
            f.material_index = mat_idx


def make_sunbeam_mat():
    m = bpy.data.materials.new("SkylightBeam")
    nt = m.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    mix = nt.nodes.new("ShaderNodeMixShader")
    tr = nt.nodes.new("ShaderNodeBsdfTransparent")
    em = nt.nodes.new("ShaderNodeEmission")
    em.inputs["Color"].default_value = (1.0, 0.95, 0.78, 1.0)
    em.inputs["Strength"].default_value = 3.2
    lw = nt.nodes.new("ShaderNodeLayerWeight")
    lw.inputs["Blend"].default_value = 0.45
    sub = nt.nodes.new("ShaderNodeMath")
    sub.operation = "SUBTRACT"
    sub.inputs[0].default_value = 1.0
    mul = nt.nodes.new("ShaderNodeMath")
    mul.operation = "MULTIPLY"
    mul.inputs[1].default_value = 0.06
    nt.links.new(lw.outputs["Facing"], sub.inputs[1])
    nt.links.new(sub.outputs[0], mul.inputs[0])
    nt.links.new(mul.outputs[0], mix.inputs["Fac"])
    nt.links.new(tr.outputs[0], mix.inputs[1])
    nt.links.new(em.outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], out.inputs["Surface"])
    return m


def build_materials():
    """All core materials backed by real downloaded 1K Poly Haven diffuse scans (out/textures/)."""
    return [
        # 0: Lush tropical jungle soil (forrest_ground_01 scan multiplied by jungle chlorophyll tint)
        make_pbr_mat("Soil", (0.28, 0.52, 0.16), "forrest_ground_01_diff_1k.jpg", 7.0, 0.92, 0.0, 0.0, 1.0, "MULTIPLY", 0.92, 0.18),
        # 1: Warm tropical river/coast sand
        make_pbr_mat("Sand", (0.85, 0.78, 0.62), "coast_sand_01_diff_1k.jpg", 4.5, 0.90, 0.0, 0.0, 1.0, "MULTIPLY", 0.30, 0.14),
        # 2: Wet dark cave mud
        make_pbr_mat("CaveMud", (0.72, 0.68, 0.62), "brown_mud_03_diff_1k.jpg", 2.4, 0.34, 0.0, 0.0, 1.0, "MULTIPLY", 0.35, 0.24),
        # 3: Wet karst limestone floor/wall
        make_pbr_mat("WetLimestone", (0.76, 0.74, 0.70), "rock_face_03_diff_1k.jpg", 3.5, 0.62, 0.0, 0.0, 1.0, "MULTIPLY", 0.28, 0.30),
        # 4: Glossy banded travertine flowstone
        make_pbr_mat("Flowstone", (0.95, 0.90, 0.80), "marble_cliff_01_diff_1k.jpg", 3.0, 0.24, 0.0, 0.0, 1.0, "MULTIPLY", 0.18, 0.22),
        # 5: Dark wet volcanic/cave basalt
        make_pbr_mat("CaveBasalt", (0.65, 0.68, 0.72), "seaside_rock_diff_1k.jpg", 3.2, 0.42, 0.0, 0.0, 1.0, "MULTIPLY", 0.35, 0.28),
        # 6: Organic dark guano floor
        make_pbr_mat("Guano", (0.65, 0.58, 0.48), "burned_ground_01_diff_1k.jpg", 2.5, 0.88, 0.0, 0.0, 1.0, "MULTIPLY", 0.40, 0.22),
        # 7: Dusty mine drift floor
        make_pbr_mat("MineFloor", (0.78, 0.74, 0.68), "brown_mud_rocks_01_diff_1k.jpg", 2.8, 0.78, 0.0, 0.0, 1.0, "MULTIPLY", 0.25, 0.22),
        # 8: Cut limestone quarry bench
        make_pbr_mat("QuarryBench", (0.92, 0.88, 0.78), "rocks_ground_01_diff_1k.jpg", 3.6, 0.84, 0.0, 0.0, 1.0, "MULTIPLY", 0.18, 0.26),
        # 9: Crushed-rock mine spoil heap / quarry ramp
        make_pbr_mat("SpoilRubble", (0.82, 0.78, 0.72), "rocks_ground_09_diff_1k.jpg", 2.8, 0.86, 0.0, 0.0, 1.0, "MULTIPLY", 0.22, 0.34),
        # 10: Eroded limestone/slate cliff face
        make_pbr_mat("CliffWall", (0.70, 0.68, 0.65), "rock_wall_04_diff_1k.jpg", 4.5, 0.82, 0.0, 0.0, 1.0, "MULTIPLY", 0.35, 0.34),
        # 11: Mossy tropical mountain slopes/ridges (rock_pitted_mossy multiplied by dark olive-slate)
        make_pbr_mat("MountainSummit", (0.28, 0.42, 0.22), "rock_pitted_mossy_diff_1k.jpg", 9.0, 0.88, 0.0, 0.0, 1.0, "MULTIPLY", 0.88, 0.28),
        # 12: Clean dark charcoal geological section-cut cap so glowing caves & pools POP
        make_pbr_mat("CutSectionCap", (0.09, 0.10, 0.12), "dark_rock_diff_1k.jpg", 4.0, 0.88, 0.0, 0.0, 1.0, "MULTIPLY", 0.55, 0.14),
        # 13: Deep turquoise water
        make_pbr_mat("WaterDeep", (0.02, 0.22, 0.28), None, 3.0, 0.04, 0.0, 0.0, 0.92, "MIX", 0.0, 0.0),
        # 14: Shallow crystal tropical water
        make_pbr_mat("WaterShallow", (0.06, 0.38, 0.40), None, 3.0, 0.06, 0.0, 0.0, 0.80, "MIX", 0.0, 0.0),
        # 15: Waterfall foam sheet
        make_pbr_mat("Waterfall", (0.72, 0.92, 0.98), None, 3.0, 0.10, 0.0, 0.9, 0.82, "MIX", 0.0, 0.0),
        # 16: Soft volumetric skylight sunbeam cone (Transparent + Emission mix)
        make_sunbeam_mat(),
        # 17: Craggy dark cave ceiling
        make_pbr_mat("CaveCeiling", (0.48, 0.46, 0.44), "rock_wall_04_diff_1k.jpg", 3.6, 0.86, 0.0, 0.0, 1.0, "MULTIPLY", 0.55, 0.36),
    ]


def pick_camera(data, view_mode):
    """Choose a clean, unobstructed camera pose for each cutaway, exterior, or eye-level interior view."""
    w = data["width"]
    h = data["height"]
    terrain = data["terrain"]
    roof = data["roof"]
    zone = data["zone"]
    ground_h = data["groundHeight"]
    rock_h = data["rockHeight"]
    water_table = data["waterTable"]
    features = data.get("features", [])
    entrances = data.get("entrances", [])
    pieces = data.get("pieces", [])

    def gz_at(fx, fy):
        gx = max(0, min(w - 1, int(fx)))
        gy = max(0, min(h - 1, int(fy)))
        return ground_h[gy * w + gx]

    def is_open(fx, fy):
        gx = int(fx)
        gy = int(fy)
        if gx < 1 or gy < 1 or gx >= w - 1 or gy >= h - 1:
            return False
        return terrain[gy * w + gx] != 3

    def clear_ray(p0, p1, steps=20):
        for s in range(1, steps):
            t = s / float(steps)
            px = p0[0] + (p1[0] - p0[0]) * t
            py = p0[1] + (p1[1] - p0[1]) * t
            if not is_open(px, py):
                return False
        return True

    cx, cy = w * 0.5, h * 0.52

    if view_mode == "top_cutaway":
        return Vector((cx, cy - 2.0, max(w, h) * 1.10 + 22.0)), Vector((cx, cy, 16.5)), 36, False

    if view_mode == "eroded_exterior":
        return Vector((cx + w * 0.48, cy - h * 0.78, max(w, h) * 0.54 + 22.0)), Vector((cx, cy + 4.0, 22.0)), 34, False

    if view_mode == "cutaway":
        return Vector((cx + w * 0.42, cy - h * 0.72, max(w, h) * 0.56 + 20.0)), Vector((cx, cy + 2.0, 17.0)), 34, False

    if view_mode == "mine_exterior":
        # Frame a mine entrance with rail spur, volume-sized spoil heap, headframe & crest vent collar behind!
        mines = [e for e in entrances if "Mine" in e["kind"]]
        best_e = mines[0] if mines else None
        if best_e:
            px, py = best_e["portalX"] + 0.5, best_e["portalY"] + 0.5
            ex, ey = best_e["exteriorX"] + 0.5, best_e["exteriorY"] + 0.5
            d = Vector((ex - px, ey - py, 0.0))
            if d.length < 0.01:
                d = Vector((0.0, -1.0, 0.0))
            d.normalize()
            side = Vector((-d.y, d.x, 0.0))
            gz = gz_at(ex, ey)
            eye = Vector((px, py, gz)) + d * 28.0 + side * 16.0 + Vector((0.0, 0.0, 18.0))
            look = Vector((px, py, gz + 4.0)) - d * 4.0
            return eye, look, 32, False
        return Vector((cx + 35, cy - 55, 42)), Vector((cx, cy, 18)), 34, False

    if view_mode == "cenote_rim":
        # Pick the cenote with the cleanest low-to-medium rim so the circular turquoise pool fills the frame!
        cens = [f for f in features if f["kind"] == "Cenote"]
        if cens:
            def cen_rim_h(c):
                gx, gy = max(0, min(w - 1, int(c["centerX"]))), max(0, min(h - 1, int(c["centerY"])))
                return rock_h[gy * w + gx]
            cen = min(cens, key=cen_rim_h)
            fx, fy, rad = cen["centerX"], cen["centerY"], max(4.5, cen["radiusM"])
            # Stand just inside the upper open rim edge looking cleanly down at 50 deg across the turquoise pool
            best_eye = None
            for ang_deg in range(0, 360, 15):
                a = math.radians(ang_deg)
                rx = fx + math.cos(a) * (rad * 0.72)
                ry = fy + math.sin(a) * (rad * 0.72)
                if is_open(rx, ry):
                    # Check rim height just outside this edge
                    ox = max(0, min(w - 1, int(fx + math.cos(a) * (rad + 1.5))))
                    oy = max(0, min(h - 1, int(fy + math.sin(a) * (rad + 1.5))))
                    rh_here = rock_h[oy * w + ox]
                    eye_z = water_table + max(7.5, min(14.0, rh_here * 0.55))
                    if best_eye is None or rh_here < best_eye[0]:
                        best_eye = (rh_here, Vector((rx, ry, eye_z)))
            eye = best_eye[1] if best_eye else Vector((fx + rad * 0.7, fy - rad * 0.7, water_table + 10.5))
            look = Vector((fx - (eye.x - fx) * 0.25, fy - (eye.y - fy) * 0.25, water_table + 0.1))
            return eye, look, 22, False

    if view_mode == "cenote_water":
        cens = [f for f in features if f["kind"] == "Cenote"]
        if cens:
            def cen_rim_h(c):
                gx, gy = max(0, min(w - 1, int(c["centerX"]))), max(0, min(h - 1, int(c["centerY"])))
                return rock_h[gy * w + gx]
            cen = min(cens, key=cen_rim_h)
            fx, fy, rad = cen["centerX"], cen["centerY"], max(4.5, cen["radiusM"])
            eye = Vector((fx - rad * 0.42, fy - rad * 0.36, water_table + 0.95))
            look = Vector((fx + rad * 0.35, fy + rad * 0.35, water_table + 7.2))
            return eye, look, 20, False

    if view_mode == "interior_mine":
        mines = [e for e in entrances if e["kind"] == "MineWorking"] or [e for e in entrances if "Mine" in e["kind"]]
        if mines:
            e = mines[0]
            px, py = e["portalX"] + 0.5, e["portalY"] + 0.5
            ex, ey = e["exteriorX"] + 0.5, e["exteriorY"] + 0.5
            in_dir = Vector((px - ex, py - ey, 0.0)).normalized()
            side = Vector((-in_dir.y, in_dir.x, 0.0))
            gz = gz_at(px, py)
            eye = Vector((px, py, gz + 1.65)) + in_dir * 2.4 + side * 0.35
            look = Vector((px, py, gz + 1.60)) + in_dir * 16.0 - side * 0.15
            return eye, look, 25, True

    if view_mode == "interior_collapse":
        cone = next((p for p in pieces if p["kind"] == "Mine_Collapse_RubbleCone"), None)
        mines = [e for e in entrances if e["kind"] == "MineAbandoned"]
        if cone and mines:
            e = min(mines, key=lambda en: math.hypot(en["portalX"] - cone["x"], en["portalY"] - cone["y"]))
            px, py = e["portalX"] + 0.5, e["portalY"] + 0.5
            ex, ey = e["exteriorX"] + 0.5, e["exteriorY"] + 0.5
            in_dir = Vector((px - ex, py - ey, 0.0)).normalized()
            side = Vector((-in_dir.y, in_dir.x, 0.0))
            gz = gz_at(cone["x"], cone["y"])
            eye = Vector((cone["x"], cone["y"], gz + 1.55)) - in_dir * 4.6 + side * 0.35
            look = Vector((cone["x"], cone["y"], gz + 1.35))
            return eye, look, 25, True

    if view_mode == "interior_skylight":
        sk = next((f for f in features if f["kind"] == "Skylight"), None)
        if sk:
            sx, sy = sk["centerX"], sk["centerY"]
            gz = gz_at(sx, sy)
            for dist in (5.0, 4.2, 5.8, 3.6, 6.5):
                for ang_deg in range(0, 360, 15):
                    a = math.radians(ang_deg)
                    ex = sx + math.cos(a) * dist
                    ey = sy + math.sin(a) * dist
                    gx, gy = int(ex), int(ey)
                    if not is_open(ex, ey) or roof[gy * w + gx] != 2:
                        continue
                    if clear_ray((ex, ey), (sx, sy)):
                        return Vector((ex, ey, gz + 1.45)), Vector((sx, sy, gz + 2.0)), 24, True
            return Vector((sx - 3.5, sy - 2.0, gz + 1.4)), Vector((sx, sy, gz + 2.0)), 24, True

    if view_mode == "interior_chamber":
        pools = [p for p in pieces if p["group"] == "cave_pool"]
        best_shot = None
        for pl in pools:
            px, py = pl["x"], pl["y"]
            richness = sum(1 for q in pieces if q["group"] in ("stalactite", "stalagmite", "flowstone", "hive_light", "crystal")
                           and math.hypot(q["x"] - px, q["y"] - py) < 6.5)
            gz = gz_at(px, py)
            for dist in (4.8, 4.0, 5.6, 3.5):
                for ang_deg in range(0, 360, 20):
                    a = math.radians(ang_deg)
                    ex = px + math.cos(a) * dist
                    ey = py + math.sin(a) * dist
                    gx, gy = int(ex), int(ey)
                    if not is_open(ex, ey) or roof[gy * w + gx] != 2:
                        continue
                    if clear_ray((ex, ey), (px, py)):
                        score = richness + dist * 0.5
                        if best_shot is None or score > best_shot[0]:
                            best_shot = (score, Vector((ex, ey, gz + 1.55)), Vector((px, py, gz + 1.40)))
                        break
        if best_shot:
            return best_shot[1], best_shot[2], 24, True

    # Default / interior_tunnel: eye-level looking down a winding rock-kit natural cave corridor
    best_tun = None
    for y in range(6, h - 6, 2):
        for x in range(6, w - 6, 2):
            i = y * w + x
            if zone[i] != 1 or roof[i] != 2 or terrain[i] == 3:
                continue
            for ang_deg in range(0, 360, 20):
                a = math.radians(ang_deg)
                dx, dy = math.cos(a), math.sin(a)
                clear_len = 0.0
                for step in range(1, 14):
                    tx = x + 0.5 + dx * step
                    ty = y + 0.5 + dy * step
                    if not is_open(tx, ty):
                        break
                    clear_len = float(step)
                if clear_len >= 7.0:
                    lx = x + 0.5 + dx * (clear_len * 0.65)
                    ly = y + 0.5 + dy * (clear_len * 0.65)
                    decor = sum(1 for p in pieces if p["group"] in ("stalactite", "flowstone", "tunnel_wall", "ore_glint", "crystal")
                                and math.hypot(p["x"] - lx, p["y"] - ly) < 5.5)
                    score = clear_len * 2.0 + decor * 0.35
                    if best_tun is None or score > best_tun[0]:
                        gz = ground_h[i]
                        best_tun = (score, Vector((x + 0.5, y + 0.5, gz + 1.55)),
                                    Vector((x + 0.5 + dx * clear_len, y + 0.5 + dy * clear_len, gz + 1.60)))
    if best_tun:
        return best_tun[1], best_tun[2], 24, True
    return Vector((cx, cy, 18.0)), Vector((cx + 8.0, cy, 18.0)), 26, True


def build_scene(json_path, out_path, view_mode):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    data = json.load(open(json_path, encoding="utf-8"))

    w = data["width"]
    h = data["height"]
    water_table = data["waterTable"]
    ceil_h = data.get("ceilingHeightM", 4.0)
    terrain = data["terrain"]
    roof = data["roof"]
    zone = data["zone"]
    ground_h = data["groundHeight"]
    rock_h = data["rockHeight"]
    surface = data["surface"]

    mats = build_materials()
    is_cutaway = view_mode in ("cutaway", "top_cutaway")
    cam_eye, cam_look, cam_lens, is_interior = pick_camera(data, view_mode)

    # Geological section cutaway rule:
    # - top_cutaway: slice entire mountain above tunnel height so full underground layout reads cleanly
    # - cutaway: slice front ~64% horizontally at Z_cut so ALL front caves/cenotes/mines/quarry read clearly,
    #   while the northern ~36% eroded tropical mountain ridge & peaks rise dramatically behind the cut!
    section_y_cut = int(h * 0.65) if view_mode == "cutaway" else (h + 10)

    def is_cell_cut(x, y):
        if not is_cutaway:
            return False
        if view_mode == "top_cutaway":
            return True
        return y < section_y_cut

    def cell_rock_top(x, y):
        i = y * w + x
        if is_cell_cut(x, y):
            return ground_h[i] + min(rock_h[i], 4.2)
        return ground_h[i] + rock_h[i]

    def has_mountain_mass(x, y):
        i = y * w + x
        if terrain[i] == 3:
            return True
        # Over intact (non-cut) Thick-roofed caves, the mountain summit continues seamlessly overhead!
        if not is_cell_cut(x, y) and roof[i] == 2 and zone[i] != 0:
            return True
        return False

    def cell_floor_mat(i):
        t = terrain[i]
        z = zone[i]
        s = surface[i]
        if t == 1:
            return 1
        if t == 9:
            return 2
        if t == 4 and z == 0:
            return 9  # exterior mine spoil heap rubble
        if t in (0, 7):
            return 2 if z != 0 else 1
        if z in (7, 8, 9):
            return 7
        if z == 10:
            return 8
        if z == 11:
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

    # ---------- 1A. Smooth Shared-Vertex Mountain Summit Mesh (zero gaps, silky smooth ridges!) ----------
    bm_summit = bmesh.new()
    summit_z = {}
    summit_v_intact = {}
    summit_v_cut = {}

    for py in range(h + 1):
        for px in range(w + 1):
            vals_intact = []
            vals_cut = []
            for dy in (-1, 0):
                for dx in (-1, 0):
                    cx_c, cy_c = px + dx, py + dy
                    if 0 <= cx_c < w and 0 <= cy_c < h and has_mountain_mass(cx_c, cy_c):
                        if is_cell_cut(cx_c, cy_c):
                            vals_cut.append(cell_rock_top(cx_c, cy_c))
                        else:
                            vals_intact.append(cell_rock_top(cx_c, cy_c))
            if vals_intact:
                zi = sum(vals_intact) / len(vals_intact)
                summit_z[(px, py, False)] = zi
                summit_v_intact[(px, py)] = bm_summit.verts.new((px, py, zi))
            if vals_cut:
                zc = sum(vals_cut) / len(vals_cut)
                summit_z[(px, py, True)] = zc
                summit_v_cut[(px, py)] = bm_summit.verts.new((px, py, zc))

    for y in range(h):
        for x in range(w):
            if not has_mountain_mass(x, y):
                continue
            cut_flag = is_cell_cut(x, y)
            vmap = summit_v_cut if cut_flag else summit_v_intact
            f = bm_summit.faces.new((vmap[(x, y)], vmap[(x + 1, y)], vmap[(x + 1, y + 1)], vmap[(x, y + 1)]))
            f.material_index = 12 if cut_flag else 11

    me_summit = bpy.data.meshes.new("MountainSummit")
    bm_summit.to_mesh(me_summit)
    bm_summit.free()
    for m in mats:
        me_summit.materials.append(m)
    for poly in me_summit.polygons:
        poly.use_smooth = (poly.material_index == 11)
    scene.collection.objects.link(bpy.data.objects.new("MountainSummit", me_summit))

    # ---------- 1B. Ground Floor, Cliffs, Section-Cut Walls, Cave Ceilings & Water ----------
    bm_terr = bmesh.new()
    bm_water = bmesh.new()
    dirs = [(1, 0), (-1, 0), (0, 1), (0, -1)]

    # Shared ground vertices for smooth foothills & spoil heaps
    g_vert = {}
    for py in range(h + 1):
        for px in range(w + 1):
            zs = []
            for dy in (-1, 0):
                for dx in (-1, 0):
                    cx_c, cy_c = px + dx, py + dy
                    if 0 <= cx_c < w and 0 <= cy_c < h and terrain[cy_c * w + cx_c] != 3:
                        zs.append(ground_h[cy_c * w + cx_c])
            if zs:
                # Only average if heights are continuous (no cliff drop)
                if max(zs) - min(zs) < 1.35:
                    g_vert[(px, py)] = bm_terr.verts.new((px, py, sum(zs) / len(zs)))

    for y in range(h):
        for x in range(w):
            i = y * w + x
            t = terrain[i]
            gz = ground_h[i]
            is_carved = (zone[i] != 0 and t != 3)
            cut_flag = is_cell_cut(x, y)

            if t != 3:
                # Floor quad
                pts_k = [(x, y), (x + 1, y), (x + 1, y + 1), (x, y + 1)]
                if all(k in g_vert for k in pts_k):
                    vs = [g_vert[k] for k in pts_k]
                else:
                    vs = [bm_terr.verts.new((px, py, gz)) for px, py in pts_k]
                try:
                    f = bm_terr.faces.new(vs)
                    f.material_index = cell_floor_mat(i)
                except ValueError:
                    pass

                # Step skirts (quarry benches, cenote drops, river banks)
                for dx, dy in dirs:
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < w and 0 <= ny < h:
                        ni = ny * w + nx
                        if terrain[ni] != 3 and ground_h[ni] < gz - 0.35:
                            nz = ground_h[ni]
                            if dx == 1: c0, c1 = (x + 1, y), (x + 1, y + 1)
                            elif dx == -1: c0, c1 = (x, y + 1), (x, y)
                            elif dy == 1: c0, c1 = (x + 1, y + 1), (x, y + 1)
                            else: c0, c1 = (x, y), (x + 1, y)
                            sv0 = bm_terr.verts.new((c0[0], c0[1], nz))
                            sv1 = bm_terr.verts.new((c1[0], c1[1], nz))
                            sv2 = bm_terr.verts.new((c1[0], c1[1], gz))
                            sv3 = bm_terr.verts.new((c0[0], c0[1], gz))
                            sf = bm_terr.faces.new((sv0, sv1, sv2, sv3))
                            sf.material_index = 10

                # Water plane
                if t in (0, 7):
                    wz = max(water_table, gz + 0.14) if zone[i] != 2 else (gz + 0.14)
                    wv0 = bm_water.verts.new((x, y, wz))
                    wv1 = bm_water.verts.new((x + 1, y, wz))
                    wv2 = bm_water.verts.new((x + 1, y + 1, wz))
                    wv3 = bm_water.verts.new((x, y + 1, wz))
                    wf = bm_water.faces.new((wv0, wv1, wv2, wv3))
                    wf.material_index = 0 if t == 0 else 1

                # Interior vaulted cave ceiling (when NOT cut away and cell has Roof::Thick)
                if not cut_flag and roof[i] == 2 and is_carved:
                    c_verts = []
                    for ox, oy in ((0, 0), (0, 1), (1, 1), (1, 0)):  # downward normal
                        px, py = x + ox, y + oy
                        arch = 0.22 * math.sin(px * 1.4 + py * 1.1) + 0.10 * math.cos(px * 2.9 - py * 2.3)
                        near_wall = False
                        for wdy in (-1, 0):
                            for wdx in (-1, 0):
                                wx_c, wy_c = px + wdx, py + wdy
                                if 0 <= wx_c < w and 0 <= wy_c < h and terrain[wy_c * w + wx_c] == 3:
                                    near_wall = True
                        vault_drop = -0.28 if near_wall else 0.16
                        c_verts.append(bm_terr.verts.new((px, py, gz + ceil_h + vault_drop + arch)))
                    fc = bm_terr.faces.new(c_verts)
                    fc.material_index = 17

            # Vertical cliff walls, sealed cave tunnel walls & geological section-cut face
            if has_mountain_mass(x, y):
                top_z = cell_rock_top(x, y)
                for dx, dy in dirs:
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < w and 0 <= ny < h:
                        ni = ny * w + nx
                        n_mass = has_mountain_mass(nx, ny)
                        n_cut = is_cell_cut(nx, ny)
                        # Case 1: solid rock bordering carved tunnel/chamber/mine -> ALWAYS seal the tunnel wall!
                        if t == 3 and terrain[ni] != 3:
                            nz_bot = ground_h[ni]
                            z_wall_top = (ground_h[ni] + ceil_h + 0.5) if (n_mass and cut_flag == n_cut) else top_z
                        elif n_mass:
                            ntop = cell_rock_top(nx, ny)
                            if cut_flag == n_cut:
                                continue  # seamless shared summit connects same-side cells
                            if ntop >= top_z - 0.10:
                                continue
                            nz_bot = ntop
                            z_wall_top = top_z
                        else:
                            nz_bot = ground_h[ni] if terrain[ni] != 3 else (ground_h[ni] + ceil_h)
                            if not cut_flag and t != 3:
                                nz_bot = gz + ceil_h
                            z_wall_top = top_z
                    else:
                        nz_bot = gz - 1.5
                        z_wall_top = top_z

                    if dx == 1: c0, c1 = (x + 1, y), (x + 1, y + 1)
                    elif dx == -1: c0, c1 = (x, y + 1), (x, y)
                    elif dy == 1: c0, c1 = (x + 1, y + 1), (x, y + 1)
                    else: c0, c1 = (x, y), (x + 1, y)
                    if t == 3 and 0 <= nx < w and 0 <= ny < h and terrain[ny * w + nx] != 3 and has_mountain_mass(nx, ny) and cut_flag == is_cell_cut(nx, ny):
                        z_top0 = z_wall_top
                        z_top1 = z_wall_top
                    else:
                        z_top0 = summit_z.get((c0[0], c0[1], cut_flag), z_wall_top)
                        z_top1 = summit_z.get((c1[0], c1[1], cut_flag), z_wall_top)
                    if max(z_top0, z_top1) <= nz_bot + 0.08:
                        continue
                    sv0 = bm_terr.verts.new((c0[0], c0[1], nz_bot))
                    sv1 = bm_terr.verts.new((c1[0], c1[1], nz_bot))
                    sv2 = bm_terr.verts.new((c1[0], c1[1], z_top1))
                    sv3 = bm_terr.verts.new((c0[0], c0[1], z_top0))
                    sf = bm_terr.faces.new((sv0, sv1, sv2, sv3))
                    is_section_wall = (0 <= nx < w and 0 <= ny < h and cut_flag != is_cell_cut(nx, ny))
                    sf.material_index = 12 if is_section_wall else 10

    bmesh.ops.recalc_face_normals(bm_terr, faces=bm_terr.faces)
    me_terr = bpy.data.meshes.new("TerrainAndWalls")
    bm_terr.to_mesh(me_terr)
    bm_terr.free()
    for m in mats:
        me_terr.materials.append(m)
    for poly in me_terr.polygons:
        if poly.material_index in (0, 1, 17):
            poly.use_smooth = True
    scene.collection.objects.link(bpy.data.objects.new("TerrainAndWalls", me_terr))

    me_water = bpy.data.meshes.new("WaterSurface")
    bm_water.to_mesh(me_water)
    bm_water.free()
    me_water.materials.append(mats[13])
    me_water.materials.append(mats[14])
    scene.collection.objects.link(bpy.data.objects.new("WaterSurface", me_water))

    # ---------- 2. Waterfalls ----------
    for idx_wf, wf in enumerate(data.get("waterfalls", [])):
        bm_wf = bmesh.new()
        lx, ly = wf["lipX"], wf["lipY"]
        px, py = wf["poolX"], wf["poolY"]
        gx_l = min(w - 1, max(0, int(lx)))
        gy_l = min(h - 1, max(0, int(ly)))
        gz_lip = cell_rock_top(gx_l, gy_l)
        v0 = bm_wf.verts.new((lx - 1.3, ly, gz_lip))
        v1 = bm_wf.verts.new((lx + 1.3, ly, gz_lip))
        v2 = bm_wf.verts.new((px + 1.6, py, water_table))
        v3 = bm_wf.verts.new((px - 1.6, py, water_table))
        bm_wf.faces.new((v0, v1, v2, v3))
        me_wf = bpy.data.meshes.new(f"Waterfall_{idx_wf}")
        bm_wf.to_mesh(me_wf)
        bm_wf.free()
        me_wf.materials.append(mats[15])
        scene.collection.objects.link(bpy.data.objects.new(f"Waterfall_{idx_wf}", me_wf))

    # ---------- 3. Props (real Poly Haven diffuse textures + rich craggy shapes) ----------
    bm_props = bmesh.new()
    prop_mats = []
    prop_mat_map = {}

    group_tex = {
        "tunnel_wall": ("rock_face_03_diff_1k.jpg", 3.2, 0.78, 0.0, 0.25),
        "tunnel_corner": ("rock_wall_04_diff_1k.jpg", 3.0, 0.76, 0.0, 0.28),
        "tunnel_foot": ("rocks_ground_09_diff_1k.jpg", 2.5, 0.82, 0.0, 0.25),
        "tunnel_lip": ("rock_pitted_mossy_diff_1k.jpg", 3.0, 0.82, 0.0, 0.25),
        "stalactite": ("marble_cliff_01_diff_1k.jpg", 2.2, 0.26, 0.0, 0.20),
        "stalagmite": ("marble_rock_01_diff_1k.jpg", 2.2, 0.30, 0.0, 0.20),
        "flowstone": ("marble_cliff_01_diff_1k.jpg", 2.6, 0.24, 0.0, 0.22),
        "wet_wall": ("seaside_rock_diff_1k.jpg", 3.0, 0.34, 0.0, 0.26),
        "cave_rubble": ("rocks_ground_09_diff_1k.jpg", 2.4, 0.86, 0.0, 0.26),
        "spoil_heap": ("rocks_ground_09_diff_1k.jpg", 2.6, 0.88, 0.0, 0.34),
        "spoil_chunk": ("rocks_ground_01_diff_1k.jpg", 2.0, 0.84, 0.0, 0.25),
        "quarry_wall": ("rocks_ground_01_diff_1k.jpg", 3.4, 0.86, 0.0, 0.30),
        "mine_collapse": ("rocks_ground_09_diff_1k.jpg", 2.4, 0.88, 0.0, 0.32),
        "mine_timber": ("rough_wood_diff_1k.jpg", 2.4, 0.84, 0.0, 0.24),
        "mine_vent": ("weathered_brown_planks_diff_1k.jpg", 2.2, 0.82, 0.0, 0.24),
        "mine_headframe": ("weathered_brown_planks_diff_1k.jpg", 2.8, 0.82, 0.0, 0.22),
        "mine_rail": ("rusty_metal_02_diff_1k.jpg", 1.8, 0.45, 0.80, 0.20),
        "mine_cart": ("rusty_metal_diff_1k.jpg", 1.8, 0.48, 0.78, 0.20),
        "guano": ("burned_ground_01_diff_1k.jpg", 2.0, 0.90, 0.0, 0.22),
    }

    def get_prop_mat_idx(p):
        grp = p["group"]
        emits = bool(p["emitsLight"])
        key = (grp, emits, round(p["color"][0], 2), round(p["color"][1], 2), round(p["color"][2], 2))
        if key not in prop_mat_map:
            col = p["color"]
            emit = (20.0 if is_interior else 8.0) if emits else 0.0
            if grp in group_tex and not emits:
                tf, tm, rg, mt, bp = group_tex[grp]
                m = make_pbr_mat(f"Prop_{len(prop_mats)}_{grp}", col, tf, tm, rg, mt, 0.0, 1.0, "MIX", 0.14, bp)
            else:
                rg = 0.28 if grp in ("crystal", "ore_glint") else 0.78
                mt = 0.78 if grp in ("ore_glint",) else 0.0
                m = make_pbr_mat(f"Prop_{len(prop_mats)}_{grp}", col, None, 2.0, rg, mt, emit, 1.0, "MIX", 0.0, 0.0)
            prop_mat_map[key] = len(prop_mats)
            prop_mats.append(m)
        return prop_mat_map[key]

    timber_wood_idx = len(prop_mats)
    prop_mats.append(make_pbr_mat("MineTimberBeam", (0.40, 0.27, 0.16), "rough_wood_diff_1k.jpg", 2.0, 0.84, 0.0, 0.0, 1.0, "MIX", 0.15, 0.22))
    rail_steel_idx = len(prop_mats)
    prop_mats.append(make_pbr_mat("MineRailSteel", (0.44, 0.26, 0.16), "rusty_metal_02_diff_1k.jpg", 1.6, 0.46, 0.82, 0.0, 1.0, "MIX", 0.15, 0.20))
    ore_heap_idx = len(prop_mats)
    prop_mats.append(make_pbr_mat("OreHeapDark", (0.18, 0.17, 0.16), "dark_rock_diff_1k.jpg", 1.8, 0.72, 0.35, 0.0, 1.0, "MIX", 0.18, 0.28))

    for idx_p, p in enumerate(data.get("pieces", [])):
        if p.get("anchor") == "rock_top":
            gx = max(0, min(w - 1, int(p["x"])))
            gy = max(0, min(h - 1, int(p["y"])))
            if is_cell_cut(gx, gy):
                continue
        mi = get_prop_mat_idx(p)
        sx, sy, sz = p["size"]
        xf = Matrix.Translation((p["x"], p["y"], p["z"])) @ Euler(
            (math.radians(p.get("lean", 0.0)), 0.0, math.radians(p.get("yaw", 0.0))), "XYZ").to_matrix().to_4x4()
        shape = p.get("shape", "box")
        sd = (idx_p * 1.37) % 17.0

        if shape == "cliff_face":
            add_craggy_rock(bm_props, mi, xf, sx * 1.15, sy * 1.35, sz * 1.02, sd, subdiv=1)
        elif shape == "cliff_corner":
            add_craggy_rock(bm_props, mi, xf, sx * 1.05, sy * 1.05, sz * 1.02, sd + 3.1, subdiv=1)
        elif shape in ("cliff_foot", "cliff_lip"):
            add_craggy_rock(bm_props, mi, xf, sx * 1.1, sy * 1.1, sz * 1.05, sd + 5.7, subdiv=1)
        elif p["group"] == "spoil_heap":
            # Multi-boulder craggy rubble crest atop the graded spoil heap (never a smooth white cone!)
            add_craggy_rock(bm_props, mi, xf, sx * 0.95, sy * 0.95, sz * 0.72, sd, subdiv=1)
            for kr in range(4):
                a = kr * 1.57 + sd
                add_craggy_rock(bm_props, mi, xf @ Matrix.Translation((math.cos(a) * sx * 0.32, math.sin(a) * sy * 0.32, 0.0)),
                                sx * 0.48, sy * 0.48, sz * 0.45, sd + kr)
        elif shape == "timber_set":
            post_w = 0.24
            span = max(1.8, sx - post_w)
            add_box(bm_props, mi, xf @ Matrix.Translation((-span * 0.5, 0.0, 0.0)), post_w, post_w, sz)
            add_box(bm_props, mi, xf @ Matrix.Translation((span * 0.5, 0.0, 0.0)), post_w, post_w, sz)
            add_box(bm_props, mi, xf @ Matrix.Translation((0.0, 0.0, sz - 0.28)), sx + 0.1, 0.30, 0.28)
            for side_s in (-1.0, 1.0):
                kb = xf @ Matrix.Translation((side_s * (span * 0.5 - 0.35), 0.0, sz - 0.65)) @ Matrix.Rotation(side_s * 0.72, 4, "Y")
                add_box(bm_props, mi, kb, 0.14, 0.16, 0.75)
            for lx in (-0.85, 0.0, 0.85):
                add_box(bm_props, timber_wood_idx, xf @ Matrix.Translation((lx, 0.0, sz - 0.02)), 0.45, 0.95, 0.08)
        elif shape == "rail":
            for sl in (-0.42, 0.0, 0.42):
                add_box(bm_props, timber_wood_idx, xf @ Matrix.Translation((0.0, sl * sy, 0.0)), sx, 0.16, 0.07)
            for rx in (-0.30, 0.30):
                add_box(bm_props, rail_steel_idx, xf @ Matrix.Translation((rx, 0.0, 0.07)), 0.07, sy, 0.09)
        elif shape == "rail_switch":
            for sl in (-0.42, -0.14, 0.14, 0.42):
                add_box(bm_props, timber_wood_idx, xf @ Matrix.Translation((0.0, sl * sy, 0.0)), sx * 1.1, 0.16, 0.07)
            for rx in (-0.30, 0.30):
                add_box(bm_props, rail_steel_idx, xf @ Matrix.Translation((rx, 0.0, 0.07)), 0.07, sy, 0.09)
            div_xf = xf @ Matrix.Translation((0.28, 0.15, 0.0)) @ Matrix.Rotation(math.radians(32.0), 4, "Z")
            for rx in (-0.30, 0.30):
                add_box(bm_props, rail_steel_idx, div_xf @ Matrix.Translation((rx, 0.0, 0.07)), 0.07, sy * 0.85, 0.09)
            add_box(bm_props, rail_steel_idx, xf @ Matrix.Translation((0.75, 0.0, 0.0)), 0.10, 0.10, 0.65)
        elif shape == "cart":
            add_box(bm_props, rail_steel_idx, xf, sx * 0.86, sy * 0.88, sz * 0.20, z_base=0.10)
            for wx_s in (-sx * 0.36, sx * 0.36):
                for wy_s in (-sy * 0.32, sy * 0.32):
                    add_cyl(bm_props, rail_steel_idx, xf @ Matrix.Translation((wx_s, wy_s, 0.16)) @ Matrix.Rotation(math.pi * 0.5, 4, "Y"), 0.28, 0.28, 0.09, segs=10)
            add_box(bm_props, mi, xf, sx, sy, sz * 0.68, z_base=sz * 0.26)
            add_craggy_rock(bm_props, ore_heap_idx, xf, sx * 0.82, sy * 0.85, sz * 0.42, sd, z_base=sz * 0.72)
        elif shape == "rubble_cone":
            add_cone(bm_props, mi, xf, sx * 1.15, sy * 1.15, sz, segs=10, inverted=False)
            for k_r in range(6):
                ang = k_r * (math.pi * 2.0 / 6.0) + sd
                rr = sx * 0.36
                add_craggy_rock(bm_props, mi, xf @ Matrix.Translation((math.cos(ang) * rr, math.sin(ang) * rr, 0.0)),
                                0.85, 0.78, 0.70, sd + k_r)
            add_box(bm_props, timber_wood_idx, xf @ Matrix.Translation((-0.45, -0.35, sz * 0.45)) @ Euler((0.45, -0.65, 0.3), "XYZ").to_matrix().to_4x4(), 0.22, 0.22, 2.2)
            add_box(bm_props, timber_wood_idx, xf @ Matrix.Translation((0.50, -0.25, sz * 0.55)) @ Euler((-0.55, 0.50, -0.2), "XYZ").to_matrix().to_4x4(), 0.20, 0.20, 1.9)
        elif shape == "vent_collar":
            add_box(bm_props, mi, xf, sx, sy, sz * 0.75)
            add_box(bm_props, timber_wood_idx, xf, sx * 1.12, sy * 1.12, 0.22, z_base=sz * 0.72)
            for gx_s in (-0.7, -0.35, 0.0, 0.35, 0.7):
                add_box(bm_props, rail_steel_idx, xf @ Matrix.Translation((gx_s, 0.0, sz * 0.76)), 0.08, sy * 0.85, 0.14)
        elif shape == "headframe":
            add_box(bm_props, mi, xf, sx, sy, 0.45)
            for cx_s in (-1.35, 1.35):
                for cy_s in (-1.35, 1.35):
                    add_box(bm_props, mi, xf @ Matrix.Translation((cx_s, cy_s, 0.45)), 0.28, 0.28, sz - 0.8)
            for hz in (sz * 0.42, sz * 0.72):
                add_box(bm_props, mi, xf @ Matrix.Translation((0.0, -1.35, hz)), 2.8, 0.18, 0.18)
                add_box(bm_props, mi, xf @ Matrix.Translation((0.0, 1.35, hz)), 2.8, 0.18, 0.18)
                add_box(bm_props, mi, xf @ Matrix.Translation((-1.35, 0.0, hz)), 0.18, 2.8, 0.18)
                add_box(bm_props, mi, xf @ Matrix.Translation((1.35, 0.0, hz)), 0.18, 2.8, 0.18)
            add_box(bm_props, mi, xf @ Matrix.Translation((0.0, 0.0, sz - 0.55)), sx * 0.88, 0.45, 0.45)
            add_cyl(bm_props, rail_steel_idx, xf @ Matrix.Translation((0.0, 0.0, sz - 1.15)), 1.3, 1.3, 0.30, segs=16)
        elif shape == "stalactite":
            add_cone(bm_props, mi, xf, sx, sy, sz, segs=9, inverted=True)
            add_cone(bm_props, mi, xf @ Matrix.Translation((sx * 0.22, -sy * 0.15, sz * 0.25)), sx * 0.55, sy * 0.55, sz * 0.72, segs=7, inverted=True)
        elif shape == "cone":
            add_cone(bm_props, mi, xf, sx, sy, sz, segs=10, inverted=False)
        elif shape == "cylinder":
            add_cyl(bm_props, mi, xf, sx, sy, sz, segs=10)
        elif shape == "cylinder_x":
            add_cyl(bm_props, mi, xf @ Matrix.Rotation(math.pi * 0.5, 4, "Y"), sz, sy, sx, segs=10)
        elif shape == "disc":
            add_cyl(bm_props, mi, xf, sx, sy, max(0.06, sz), segs=12)
        elif shape in ("boulder", "sphere"):
            add_craggy_rock(bm_props, mi, xf, sx, sy, sz, sd, subdiv=1)
        elif shape == "crystal":
            add_cone(bm_props, mi, xf, sx, sy, sz, segs=6, inverted=False)
            add_cone(bm_props, mi, xf @ Matrix.Rotation(0.35, 4, "X"), sx * 0.7, sy * 0.7, sz * 0.8, segs=6, inverted=False)
            add_cone(bm_props, mi, xf @ Matrix.Rotation(-0.32, 4, "Y"), sx * 0.65, sy * 0.65, sz * 0.75, segs=6, inverted=False)
        elif shape == "fern":
            for fa in (0.0, 0.65, -0.65, 1.35):
                add_box(bm_props, mi, xf @ Matrix.Rotation(fa, 4, "Z") @ Matrix.Rotation(0.35, 4, "X"), sx * 0.9, 0.10, sz * 0.85)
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

    # ---------- 4. Lights, Skylight Sunbeams & Fast Volumetric Cave Fog ----------
    bm_beams = bmesh.new()
    for idx_l, l in enumerate(data.get("lights", [])):
        if l["kind"] == "SkylightShaft":
            xf = Matrix.Translation((l["x"], l["y"], l["z"] - ceil_h))
            add_cone(bm_beams, 0, xf, l["radiusM"] * 0.95, l["radiusM"] * 0.95, ceil_h + 3.0, segs=16, inverted=False)
            sd_l = bpy.data.lights.new(f"ShaftSpot_{idx_l}", "SPOT")
            sd_l.color = tuple(l["color"])
            sd_l.energy = float(l["intensity"]) * (650.0 if is_interior else 160.0)
            sd_l.spot_size = math.radians(52.0)
            sd_l.spot_blend = 0.55
            sd_l.shadow_soft_size = 0.40
            so = bpy.data.objects.new(f"ShaftSpot_{idx_l}", sd_l)
            so.location = (l["x"], l["y"], l["z"] + 2.2)
            so.rotation_euler = Euler((0.0, 0.0, 0.0))
            scene.collection.objects.link(so)
        else:
            ld = bpy.data.lights.new(f"Light_{idx_l}", "POINT")
            ld.color = tuple(l["color"])
            ld.energy = float(l["intensity"]) * (155.0 if is_interior else 75.0)
            ld.shadow_soft_size = 0.22
            lo = bpy.data.objects.new(f"Light_{idx_l}", ld)
            lo.location = (l["x"], l["y"], l["z"])
            scene.collection.objects.link(lo)

    if is_interior and view_mode in ("interior_tunnel", "interior_chamber", "interior_collapse"):
        # Explorer warm headlamp near camera so dark natural passages & collapsed mines read crisply against dark fog
        hl = bpy.data.lights.new("ExplorerLamp", "POINT")
        hl.color = (1.0, 0.76, 0.46) if view_mode == "interior_collapse" else (0.96, 0.86, 0.72)
        hl.energy = 145.0 if view_mode == "interior_tunnel" else (120.0 if view_mode == "interior_chamber" else 220.0)
        hl.shadow_soft_size = 0.28
        hlo = bpy.data.objects.new("ExplorerLamp", hl)
        hlo.location = cam_eye + (cam_look - cam_eye).normalized() * 0.8 + Vector((0.35, 0.0, 0.35))
        scene.collection.objects.link(hlo)

    if view_mode in ("cenote_rim", "cenote_water"):
        # Overhead tropical sun bounce + turquoise water caustic fill inside the deep karst cenote well
        cen_l = bpy.data.lights.new("CenoteSkyFill", "AREA")
        cen_l.color = (0.72, 0.96, 1.0)
        cen_l.energy = 2600.0
        cen_l.size = 7.0
        cen_o = bpy.data.objects.new("CenoteSkyFill", cen_l)
        cen_o.location = (cam_look.x, cam_look.y, water_table + 12.0)
        scene.collection.objects.link(cen_o)
        w_l = bpy.data.lights.new("CenoteWaterBounce", "POINT")
        w_l.color = (0.18, 0.78, 0.74)
        w_l.energy = 420.0
        w_l.shadow_soft_size = 1.5
        w_o = bpy.data.objects.new("CenoteWaterBounce", w_l)
        w_o.location = (cam_look.x, cam_look.y, water_table + 1.6)
        scene.collection.objects.link(w_o)

    if len(bm_beams.verts) > 0:
        me_beams = bpy.data.meshes.new("SkylightBeams")
        bm_beams.to_mesh(me_beams)
        bm_beams.free()
        me_beams.materials.append(mats[16])
        scene.collection.objects.link(bpy.data.objects.new("SkylightBeams", me_beams))
    else:
        bm_beams.free()

    # Native Cycles Mist Pass + Fog Glow bloom (matches CaveRules.json fog volumes, noise-free & 6x faster!)
    if is_interior:
        fog_col = (0.025, 0.035, 0.048)
        mist_depth = 18.0
        fog_strength = 0.78
        if view_mode in ("interior_mine", "interior_collapse"):
            fog_col = (0.11, 0.085, 0.055)
            mist_depth = 22.0
            fog_strength = 0.72
        elif view_mode == "interior_chamber":
            fog_col = (0.07, 0.12, 0.13)
            mist_depth = 17.0
            fog_strength = 0.72
        elif view_mode == "interior_skylight":
            fog_col = (0.09, 0.13, 0.12)
            mist_depth = 20.0
            fog_strength = 0.68

        scene.view_layers[0].use_pass_mist = True
        scene.render.compositor_device = "CPU"
        ng = bpy.data.node_groups.new("CaveFogComp", "CompositorNodeTree")
        scene.compositing_node_group = ng
        ng.interface.new_socket(name="Image", in_out="OUTPUT", socket_type="NodeSocketColor")
        rl = ng.nodes.new("CompositorNodeRLayers")
        mul_m = ng.nodes.new("ShaderNodeMath")
        mul_m.operation = "MULTIPLY"
        mul_m.inputs[1].default_value = fog_strength
        mix_f = ng.nodes.new("ShaderNodeMix")
        mix_f.data_type = "RGBA"
        mix_f.inputs[7].default_value = (*fog_col, 1.0)
        gl = ng.nodes.new("CompositorNodeGlare")
        gl.inputs["Type"].default_value = "Fog Glow"
        gl.inputs["Threshold"].default_value = 0.9
        gl.inputs["Strength"].default_value = 0.65
        gl.inputs["Size"].default_value = 0.65
        out_c = ng.nodes.new("NodeGroupOutput")
        ng.links.new(rl.outputs["Mist"], mul_m.inputs[0])
        ng.links.new(mul_m.outputs[0], mix_f.inputs["Factor"])
        ng.links.new(rl.outputs["Image"], mix_f.inputs[6])
        ng.links.new(mix_f.outputs[2], gl.inputs["Image"])
        ng.links.new(gl.outputs["Image"], out_c.inputs["Image"])
    else:
        mist_depth = 24.0

    # ---------- 4b. Surrounding tropical jungle horizon (4 outer strips) ----------
    bg_mat = make_pbr_mat("BackdropJungle", (0.22, 0.44, 0.12), "forrest_ground_01_diff_1k.jpg", 14.0, 0.94, 0.0, 0.0, 1.0, "MULTIPLY", 0.92, 0.10)
    bg_z = 15.0
    pad = 240.0
    for loc, scl in [
        ((-pad * 0.5, h * 0.5, bg_z), (pad, h + pad * 2.0, 1.0)),
        ((w + pad * 0.5, h * 0.5, bg_z), (pad, h + pad * 2.0, 1.0)),
        ((w * 0.5, -pad * 0.5, bg_z), (w, pad, 1.0)),
        ((w * 0.5, h + pad * 0.5, bg_z), (w, pad, 1.0)),
    ]:
        bpy.ops.mesh.primitive_plane_add(size=1.0, location=loc)
        p_ob = bpy.context.active_object
        p_ob.scale = scl
        p_ob.data.materials.append(bg_mat)

    # ---------- 5. World Sun + Sky + Mist Settings ----------
    world = bpy.data.worlds.new("Sky")
    scene.world = world
    world.mist_settings.start = 1.8
    world.mist_settings.depth = mist_depth
    world.mist_settings.falloff = "QUADRATIC"
    nt = world.node_tree
    sky = nt.nodes.new("ShaderNodeTexSky")
    if hasattr(sky, "sky_type"):
        sky.sky_type = "NISHITA" if "NISHITA" in [e.identifier for e in sky.bl_rna.properties["sky_type"].enum_items] else sky.sky_type
    try:
        sky.sun_elevation = math.radians(48 if view_mode == "interior_skylight" else 36)
        sky.sun_rotation = math.radians(215)
    except AttributeError:
        pass
    nt.links.new(sky.outputs["Color"], nt.nodes["Background"].inputs["Color"])
    nt.nodes["Background"].inputs["Strength"].default_value = 0.04 if is_interior else 0.40

    sun_d = bpy.data.lights.new("Sun", "SUN")
    sun_d.energy = 4.2 if view_mode in ("interior_skylight", "cenote_rim", "cenote_water") else 3.4
    sun_d.angle = math.radians(1.4)
    sun_o = bpy.data.objects.new("Sun", sun_d)
    sun_o.rotation_euler = Euler((math.radians(14 if view_mode in ("interior_skylight", "cenote_rim", "cenote_water") else 48), 0.0, math.radians(38)))
    scene.collection.objects.link(sun_o)

    # ---------- 6. Camera ----------
    cam_d = bpy.data.cameras.new("Cam")
    cam_d.lens = cam_lens
    cam_d.clip_start = 0.1
    cam_d.clip_end = 1000.0
    cam_o = bpy.data.objects.new("Cam", cam_d)
    cam_o.location = cam_eye
    cam_o.rotation_euler = (cam_look - cam_eye).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(cam_o)
    scene.camera = cam_o

    # ---------- 7. Fast High-Quality Cycles Render ----------
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 20
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.08
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 2
    scene.cycles.volume_bounces = 0
    scene.render.threads_mode = "FIXED"
    scene.render.threads = 2
    scene.render.resolution_x = 1024
    scene.render.resolution_y = 768
    scene.render.image_settings.file_format = "JPEG"
    scene.render.image_settings.quality = 92
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.exposure = -0.35 if is_interior else (-0.85 if view_mode in ("cenote_rim", "cenote_water") else -2.0)
    scene.render.filepath = os.path.abspath(out_path)
    bpy.ops.render.render(write_still=True)
    print(f"Rendered {out_path} ({view_mode}, eye={tuple(round(v, 1) for v in cam_eye)}, "
          f"look={tuple(round(v, 1) for v in cam_look)}, pieces={len(data.get('pieces', []))}, lights={len(data.get('lights', []))})")


if __name__ == "__main__":
    j_path, o_path, mode = parse_args()
    build_scene(j_path, o_path, mode)
