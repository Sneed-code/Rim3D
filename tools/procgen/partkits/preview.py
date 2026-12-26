#!/usr/bin/env python3
"""Renders part-kit gun and vehicle variant JSON output from partkit_cli in Blender.

Usage:
    blender -b --python preview.py -- <in.json> <out.jpg> [--view hero|top] [--size 1024] [--samples 32]
"""
import json
import math
import os
import sys

import bpy
from mathutils import Euler, Vector


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    if len(argv) < 2:
        raise SystemExit("Usage: blender -b --python preview.py -- <in.json> <out.jpg> [--view hero|top] [--size 1024] [--samples 32]")
    cfg = {"in_json": argv[0], "out_img": argv[1], "view": "hero", "size": 1024, "samples": 32}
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


def make_pbr_material(name, base_rgb, metallic=0.2, roughness=0.5, wear=0.0, rust=0.0, mud=0.0, emissive=False, is_vehicle=False):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes["Principled BSDF"]

    if emissive:
        bsdf.inputs["Base Color"].default_value = (*base_rgb, 1.0)
        bsdf.inputs["Roughness"].default_value = 0.2
        if "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = (*base_rgb, 1.0)
            bsdf.inputs["Emission Strength"].default_value = 2.6
        return mat

    tex_coord = nt.nodes.new("ShaderNodeTexCoord")
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 4.5 if is_vehicle else 22.0
    noise.inputs["Detail"].default_value = 6.0
    noise.inputs["Roughness"].default_value = 0.65
    nt.links.new(tex_coord.outputs["Object"], noise.inputs["Vector"])

    # Mix base color with rust blotches based on noise and rust amount
    mix_rust = nt.nodes.new("ShaderNodeMix")
    mix_rust.data_type = "RGBA"
    mix_rust.inputs["A"].default_value = (*base_rgb, 1.0)
    mix_rust.inputs["B"].default_value = (0.34, 0.14, 0.06, 1.0)

    ramp = nt.nodes.new("ShaderNodeMapRange")
    ramp.clamp = True
    ramp.inputs["From Min"].default_value = max(0.05, 0.78 - rust * 0.65)
    ramp.inputs["From Max"].default_value = min(0.99, 0.95 - rust * 0.45)
    ramp.inputs["To Min"].default_value = 0.0
    ramp.inputs["To Max"].default_value = min(0.92, rust * 1.05)
    nt.links.new(noise.outputs["Fac"], ramp.inputs["Value"])
    nt.links.new(ramp.outputs["Result"], mix_rust.inputs["Factor"])

    color_out = mix_rust.outputs["Result"]

    # Layer tropical red-brown mud near the ground on vehicles
    if is_vehicle and mud > 0.05:
        geom = nt.nodes.new("ShaderNodeNewGeometry")
        sep = nt.nodes.new("ShaderNodeSeparateXYZ")
        nt.links.new(geom.outputs["Position"], sep.inputs["Vector"])

        mud_height = nt.nodes.new("ShaderNodeMapRange")
        mud_height.clamp = True
        mud_height.inputs["From Min"].default_value = 0.0
        mud_height.inputs["From Max"].default_value = 0.45 + mud * 0.85
        mud_height.inputs["To Min"].default_value = min(0.85, mud * 0.95)
        mud_height.inputs["To Max"].default_value = 0.0
        nt.links.new(sep.outputs["Z"], mud_height.inputs["Value"])

        mud_mul = nt.nodes.new("ShaderNodeMath")
        mud_mul.operation = "MULTIPLY"
        nt.links.new(mud_height.outputs["Result"], mud_mul.inputs[0])
        nt.links.new(noise.outputs["Fac"], mud_mul.inputs[1])

        mix_mud = nt.nodes.new("ShaderNodeMix")
        mix_mud.data_type = "RGBA"
        mix_mud.inputs["B"].default_value = (0.28, 0.15, 0.08, 1.0)
        nt.links.new(mud_mul.outputs["Value"], mix_mud.inputs["Factor"])
        nt.links.new(color_out, mix_mud.inputs["A"])
        color_out = mix_mud.outputs["Result"]

    nt.links.new(color_out, bsdf.inputs["Base Color"])
    bsdf.inputs["Metallic"].default_value = max(0.0, metallic * (1.0 - rust * 0.65 - mud * 0.5))
    bsdf.inputs["Roughness"].default_value = min(0.96, roughness + wear * 0.16 + rust * 0.28 + mud * 0.22)

    # Subtle bump from noise for metallic / painted grit
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.06 + wear * 0.08 + rust * 0.14
    bump.inputs["Distance"].default_value = 0.005 if not is_vehicle else 0.02
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])

    return mat


def resolve_role_style(role, pk, is_vehicle):
    if is_vehicle:
        prim = pk.get("primaryTint", [0.4, 0.45, 0.5])
        sec = pk.get("secondaryTint", [0.6, 0.58, 0.55])
        acc = pk.get("accentTint", [0.75, 0.45, 0.15])
        if role == "primary":
            return prim, 0.35, 0.42, False
        if role == "secondary":
            return sec, 0.45, 0.52, False
        if role == "accent":
            return acc, 0.55, 0.45, False
        if role == "furniture":
            return [0.42, 0.31, 0.20], 0.05, 0.72, False
        if role == "optic":
            return [0.10, 0.16, 0.22], 0.15, 0.12, False
        if role == "emissive":
            return [0.98, 0.90, 0.65], 0.0, 0.15, True
        if role == "metal":
            return [0.34, 0.36, 0.38], 0.80, 0.40, False
        return [0.11, 0.11, 0.12], 0.15, 0.76, False  # dark (tires, chassis)
    else:
        met = pk.get("metalTint", [0.22, 0.24, 0.26])
        fur = pk.get("furnitureTint", [0.42, 0.26, 0.15])
        acc = pk.get("accentTint", [0.55, 0.56, 0.58])
        if role == "metal":
            return met, 0.82, 0.38, False
        if role == "furniture":
            return fur, 0.05, 0.58, False
        if role == "accent":
            return acc, 0.72, 0.34, False
        if role == "optic":
            return [0.12, 0.16, 0.20], 0.45, 0.22, False
        if role == "emissive":
            return [0.28, 0.78, 0.98], 0.10, 0.18, True
        return [0.12, 0.12, 0.13], 0.40, 0.56, False  # dark


def add_primitive(shape_def, base_pos, offset_world, mat, is_vehicle, name):
    sh = shape_def["shape"]
    at = shape_def["at"]
    wx = base_pos[0] + at[0] + offset_world[0]
    wy = base_pos[1] + at[1] + offset_world[1]
    wz = base_pos[2] + at[2] + offset_world[2]

    if sh == "box":
        sx, sy, sz = shape_def["size"]
        bpy.ops.mesh.primitive_cube_add(size=1.0, location=(wx, wy, wz))
        obj = bpy.context.active_object
        obj.scale = (max(0.004, sx), max(0.004, sy), max(0.004, sz))
        bpy.ops.object.transform_apply(scale=True)
        bev = obj.modifiers.new("Bevel", "BEVEL")
        bev.width = min(sx, sy, sz) * (0.08 if is_vehicle else 0.12)
        bev.segments = 2
    elif sh == "cylinderX":
        r = max(0.003, shape_def["radius"])
        h = max(0.004, shape_def["height"])
        bpy.ops.mesh.primitive_cylinder_add(vertices=20, radius=r, depth=h, location=(wx, wy, wz), rotation=(0.0, math.pi * 0.5, 0.0))
        obj = bpy.context.active_object
    elif sh == "cylinderY":
        r = max(0.003, shape_def["radius"])
        h = max(0.004, shape_def["height"])
        bpy.ops.mesh.primitive_cylinder_add(vertices=24, radius=r, depth=h, location=(wx, wy, wz), rotation=(math.pi * 0.5, 0.0, 0.0))
        obj = bpy.context.active_object
    else:  # cylinder (Z)
        r = max(0.003, shape_def["radius"])
        h = max(0.004, shape_def["height"])
        bpy.ops.mesh.primitive_cylinder_add(vertices=20, radius=r, depth=h, location=(wx, wy, wz))
        obj = bpy.context.active_object

    obj.name = name
    obj.data.materials.append(mat)
    return obj


def build_variant(var_data, offset_world, is_vehicle, idx):
    pk = var_data.get("partKit", {})
    wear = float(pk.get("wear", 0.2))
    rust = float(pk.get("rust", 0.05))
    mud = float(pk.get("mud", 0.0))
    mat_cache = {}
    objs = []

    for a_idx, att in enumerate(var_data.get("visual", {}).get("kitAttachments", [])):
        pos = att["pos"]
        for s_idx, shape_def in enumerate(att.get("visualShapes", [])):
            role = shape_def.get("role", "metal")
            if role not in mat_cache:
                rgb, met, rgh, emi = resolve_role_style(role, pk, is_vehicle)
                mat_cache[role] = make_pbr_material(
                    f"M_{idx}_{role}", rgb, metallic=met, roughness=rgh,
                    wear=wear, rust=rust, mud=mud, emissive=emi, is_vehicle=is_vehicle
                )
            obj = add_primitive(shape_def, pos, offset_world, mat_cache[role], is_vehicle, f"V{idx}_{a_idx}_{s_idx}")
            objs.append(obj)

    # Render subtle decal stripes/patches flush on large vehicle hull panels
    if is_vehicle:
        acc_rgb = pk.get("accentTint", [0.85, 0.55, 0.15])
        stripe_mat = make_pbr_material(f"M_{idx}_DecalStripe", acc_rgb, metallic=0.1, roughness=0.45, wear=wear, rust=rust * 0.5, mud=0.0, is_vehicle=True)
        for d_idx, dec in enumerate(var_data.get("visual", {}).get("decals", [])[:2]):
            if dec.get("role") in ("stripe", "graffiti"):
                dp = dec["pos"]
                wx = dp[0] + offset_world[0]
                wy = dp[1] + offset_world[1] + (0.006 if dp[1] >= 0 else -0.006)
                wz = dp[2] + offset_world[2]
                bpy.ops.mesh.primitive_cube_add(size=1.0, location=(wx, wy, wz))
                patch = bpy.context.active_object
                patch.scale = (0.34, 0.012, 0.11)
                bpy.ops.object.transform_apply(scale=True)
                patch.data.materials.append(stripe_mat)
                objs.append(patch)

    return objs


def setup_world_and_lights(is_vehicle):
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.use_denoising = True
    try:
        scene.cycles.denoiser = "OPENIMAGEDENOISE"
    except Exception:
        pass
    scene.view_settings.exposure = -0.35 if is_vehicle else 0.0

    world = bpy.data.worlds.new("PartKitWorld")
    scene.world = world
    world.use_nodes = True
    nt = world.node_tree
    bg = nt.nodes["Background"]
    if is_vehicle:
        # Balanced tropical daylight sky (avoids Blender 5.3 MULTIPLE_SCATTERING blowout)
        sky = nt.nodes.new("ShaderNodeTexSky")
        for stype in ("HOSEK_WILKIE", "PREETHAM"):
            try:
                sky.sky_type = stype
                break
            except Exception:
                pass
        if hasattr(sky, "sun_direction"):
            sky.sun_direction = Vector((0.55, -0.58, 0.60)).normalized()
        nt.links.new(sky.outputs["Color"], bg.inputs["Color"])
        bg.inputs["Strength"].default_value = 0.28
    else:
        bg.inputs["Color"].default_value = (0.14, 0.16, 0.19, 1.0)
        bg.inputs["Strength"].default_value = 1.15

    # Key sun lamp
    bpy.ops.object.light_add(type="SUN", location=(6.0, -8.0, 10.0))
    sun = bpy.context.active_object
    sun.data.energy = 2.6 if is_vehicle else 2.6
    sun.data.angle = math.radians(2.0 if is_vehicle else 4.0)
    sun.rotation_euler = Euler((math.radians(52.0), math.radians(12.0), math.radians(32.0)), "XYZ")

    # Cool fill rim light
    bpy.ops.object.light_add(type="AREA", location=(-5.0, 6.0, 4.5))
    fill = bpy.context.active_object
    fill.data.energy = 80.0 if is_vehicle else 25.0
    fill.data.size = 5.0 if is_vehicle else 1.8
    fill.data.color = (0.72, 0.84, 1.0)
    fill.rotation_euler = Euler((math.radians(58.0), 0.0, math.radians(-140.0)), "XYZ")


def add_stage(is_vehicle, bounds_min, bounds_max):
    cx = 0.5 * (bounds_min.x + bounds_max.x)
    cy = 0.5 * (bounds_min.y + bounds_max.y)
    span = max(bounds_max.x - bounds_min.x, bounds_max.y - bounds_min.y, 1.5)
    if is_vehicle:
        bpy.ops.mesh.primitive_plane_add(size=span * 6.0, location=(cx, cy, 0.0))
        ground = bpy.context.active_object
        gmat = make_pbr_material("M_Ground", [0.24, 0.19, 0.14], metallic=0.0, roughness=0.92, wear=0.3, rust=0.08, mud=0.0, is_vehicle=True)
        ground.data.materials.append(gmat)
    else:
        # Gunsmith workbench backdrop behind guns (+Y side) and bench deck underneath
        bpy.ops.mesh.primitive_plane_add(size=span * 3.5, location=(cx, cy + 0.35, 0.5 * (bounds_min.z + bounds_max.z)),
                                         rotation=(math.pi * 0.5, 0.0, 0.0))
        wall = bpy.context.active_object
        wmat = make_pbr_material("M_Wall", [0.18, 0.20, 0.22], metallic=0.05, roughness=0.82, wear=0.1, is_vehicle=False)
        wall.data.materials.append(wmat)

        bpy.ops.mesh.primitive_plane_add(size=span * 3.5, location=(cx, cy, bounds_min.z - 0.06))
        floor = bpy.context.active_object
        fmat = make_pbr_material("M_Bench", [0.22, 0.18, 0.14], metallic=0.05, roughness=0.72, wear=0.1, is_vehicle=False)
        floor.data.materials.append(fmat)


def frame_camera(bounds_min, bounds_max, is_vehicle, view_mode, aspect):
    center = 0.5 * (bounds_min + bounds_max)
    ext = bounds_max - bounds_min

    bpy.ops.object.camera_add()
    cam = bpy.context.active_object
    bpy.context.scene.camera = cam
    cam.data.sensor_width = 36.0
    cam.data.lens = 48.0 if is_vehicle else 52.0

    # Compute horizontal and vertical half-FOV tangents for guaranteed unclipped framing
    tan_h = (cam.data.sensor_width * 0.5) / cam.data.lens
    tan_v = tan_h / aspect

    if view_mode == "top":
        dist_x = (ext.x * 0.58) / tan_h
        dist_y = (ext.y * 0.58) / tan_v
        dist = max(dist_x, dist_y, 2.0) + ext.z * 0.6
        cam.location = (center.x, center.y - dist * 0.12, center.z + dist)
    elif is_vehicle:
        # 3/4 elevated view from front-right (+X, -Y, +Z)
        diag_h = math.hypot(ext.x * 0.72, ext.y * 0.85)
        dist = max((diag_h * 0.58) / tan_h, (ext.z * 0.85) / tan_v, 3.5) * 1.12
        cam.location = (center.x + dist * 0.54, center.y - dist * 0.76, center.z + dist * 0.36)
    else:
        # Slight 3/4 armory wall view so gun silhouettes, rail accessories, and 3D depth all read cleanly
        dist_x = (ext.x * 0.58) / tan_h
        dist_z = (ext.z * 0.62) / tan_v
        dist = max(dist_x, dist_z, 1.2)
        cam.location = (center.x + dist * 0.14, center.y - dist * 1.02, center.z + dist * 0.14)

    direction = center - cam.location
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()


def main():
    cfg = parse_args()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    data = json.load(open(cfg["in_json"], encoding="utf-8"))
    guns = data.get("guns", [])
    vehicles = data.get("vehicles", [])
    is_vehicle = len(vehicles) > 0 and len(guns) == 0

    all_objs = []
    if is_vehicle:
        # Arrange vehicles side-by-side along Y with generous clearance
        spacing = 3.8 if len(vehicles) <= 3 else 4.2
        # Check widest vehicle
        max_len = 2.0
        for v in vehicles:
            for att in v.get("visual", {}).get("kitAttachments", []):
                for b in att.get("worldClearanceBoxes", []):
                    max_len = max(max_len, b["max"][1] - b["min"][1])
        spacing = max(3.6, max_len * 2.2)
        for i, v in enumerate(vehicles):
            oy = (i - 0.5 * (len(vehicles) - 1)) * spacing
            ox = (i % 2) * 0.45
            all_objs.extend(build_variant(v, (ox, oy, 0.0), True, i))
    else:
        # Arrange guns in a clean 2-column x 3-row armory wall grid (X horizontal, Z vertical)
        cols = 2 if len(guns) > 2 else max(1, len(guns))
        rows = math.ceil(len(guns) / cols)
        col_gap = 1.50
        row_gap = 0.46
        for i, g in enumerate(guns):
            r = i // cols
            c = i % cols
            ox = (c - 0.5 * (cols - 1)) * col_gap
            oz = (rows - 1 - r) * row_gap + 0.28
            all_objs.extend(build_variant(g, (ox, 0.0, oz), False, i))

    # Compute exact scene bounding box
    bmin = Vector((1e9, 1e9, 1e9))
    bmax = Vector((-1e9, -1e9, -1e9))
    bpy.context.view_layer.update()
    for obj in all_objs:
        for corner in obj.bound_box:
            wc = obj.matrix_world @ Vector(corner)
            bmin.x = min(bmin.x, wc.x)
            bmin.y = min(bmin.y, wc.y)
            bmin.z = min(bmin.z, wc.z)
            bmax.x = max(bmax.x, wc.x)
            bmax.y = max(bmax.y, wc.y)
            bmax.z = max(bmax.z, wc.z)

    scene = bpy.context.scene
    res_x = cfg["size"]
    res_y = int(cfg["size"] * 0.72) if not is_vehicle else int(cfg["size"] * 0.68)
    aspect = float(res_x) / float(res_y)

    setup_world_and_lights(is_vehicle)
    add_stage(is_vehicle, bmin, bmax)
    frame_camera(bmin, bmax, is_vehicle, cfg["view"], aspect)

    scene.cycles.samples = cfg["samples"]
    scene.render.resolution_x = res_x
    scene.render.resolution_y = res_y
    scene.render.image_settings.file_format = "JPEG"
    scene.render.image_settings.quality = 92
    os.makedirs(os.path.dirname(os.path.abspath(cfg["out_img"])), exist_ok=True)
    scene.render.filepath = os.path.abspath(cfg["out_img"])
    bpy.ops.render.render(write_still=True)
    print(f"Rendered {cfg['out_img']} ({scene.render.resolution_x}x{scene.render.resolution_y}, {cfg['samples']} samples)")


if __name__ == "__main__":
    main()
