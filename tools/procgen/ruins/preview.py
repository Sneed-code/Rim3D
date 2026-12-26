"""Blender 5.3 preview renderer for colony::ruins JSON output (Pass 2).

Features:
- Real Poly Haven 1K diffuse scans (box-projected, world-scaled) from out/textures_cache/
- Tight camera framing (~70% image fill) at 35 deg 3/4 oblique + top views
- Detailed stand-ins: window openings, standing gables, volumetric rubble cones, hanging slabs
  on rebar, broken stairs, multi-section crash hulls, snapped trees, barbed wire, sandbag courses,
  tropical palms/vines/roots lifting tilted flagstones, spent casings decals.

Usage:
    blender -b --python out/preview.py -- <in.json> <out.jpg> [--view oblique|top|low] [--size 1024] [--samples 28]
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
        raise SystemExit(
            "Usage: blender -b --python preview.py -- <in.json> <out.jpg> [--view oblique|top|low] [--size 1024] [--samples 28]"
        )
    cfg = {
        "input": argv[0],
        "output": argv[1],
        "view": "oblique",
        "size": 1024,
        "samples": 28,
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
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
TEX_CACHE_DIR = os.path.join(SCRIPT_DIR, "textures_cache")
TEX_MANIFEST_PATH = os.path.join(SCRIPT_DIR, "data", "ruin_textures.json")

DATA = json.load(open(CFG["input"], encoding="utf-8"))
TEX_MANIFEST = json.load(open(TEX_MANIFEST_PATH, encoding="utf-8")) if os.path.exists(TEX_MANIFEST_PATH) else {}

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

# ---------- Poly Haven 1K diffuse texture loader & cache ----------
IMG_CACHE = {}
MATS = {}

# Map each variantGroup to verified Poly Haven IDs present in textures_cache
GROUP_PH_FALLBACK = {
    "weathered_concrete": ["cracked_concrete_wall", "chipped_concrete", "dirty_concrete", "precast_concrete_wall", "concrete_moss"],
    "broken_plaster": ["damaged_plaster", "peeling_painted_wall", "rough_plaster_broken", "worn_cracked_plaster", "red_brick_plaster_patch_02"],
    "rusted_metal": ["rusty_corrugated_iron", "rust_coarse_01", "rusty_metal_02", "rusty_metal_sheet", "worn_corrugated_iron"],
    "scorched_paint": ["rusty_painted_metal", "green_metal_rust", "painted_metal_shutter", "blue_metal_plate", "burned_ground_01"],
    "mossy_stone": ["rabdentse_ruins_wall", "mossy_stone_wall", "old_stone_wall", "broken_wall", "mossy_sandstone"],
    "cracked_tiles": ["damaged_concrete_floor", "worn_tile_floor", "dirty_tiles", "seaworn_stone_tiles", "overgrown_concrete_pavers"],
    "rubble_ground": ["rubble", "concrete_debris", "brick_gravel", "damaged_concrete_floor_03"],
}


def resolve_ph_image(surface_variant="", surface_group="", ph_override="", seed_hash=0):
    candidates = []
    if ph_override:
        candidates.append(ph_override)
    layers = TEX_MANIFEST.get("layers", {})
    if surface_variant in layers:
        ld = layers[surface_variant]
        if ld.get("source") == "polyhaven":
            candidates.append(ld.get("id", ""))
    if surface_group in GROUP_PH_FALLBACK:
        arr = GROUP_PH_FALLBACK[surface_group]
        candidates.append(arr[seed_hash % len(arr)])
        candidates.extend(arr)
    for ph_id in candidates:
        if not ph_id:
            continue
        p = os.path.join(TEX_CACHE_DIR, f"{ph_id}_diff_1k.jpg")
        if os.path.exists(p):
            if ph_id not in IMG_CACHE:
                img = bpy.data.images.load(p, check_existing=True)
                img.colorspace_settings.name = "sRGB"
                IMG_CACHE[ph_id] = img
            return IMG_CACHE[ph_id], ph_id
    return None, ""


def get_solid_mat(name, rgba, roughness=0.82, metallic=0.0):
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


def get_scanned_mat(
    tag,
    surface_variant="",
    surface_group="",
    ph_override="",
    fallback_rgb=(0.48, 0.46, 0.42),
    tile_m=2.4,
    moss=0.0,
    soot=0.0,
    rust=0.0,
    wet=0.0,
    burnt=False,
    metallic=0.0,
    bump_strength=0.18,
    seed_hash=0,
):
    if burnt:
        soot = max(soot, 0.72)
    img, ph_id = resolve_ph_image(surface_variant, surface_group, ph_override, seed_hash)
    rough = max(0.24, 0.88 - wet * 0.34 - metallic * 0.26)
    key = (
        f"{tag}_{ph_id}_{int(tile_m*4)}_{int(moss*6)}_{int(soot*6)}_{int(rust*5)}_"
        f"{int(rough*8)}_{int(metallic*8)}"
    )
    if key in MATS:
        return MATS[key]

    m = bpy.data.materials.new(key)
    m.use_nodes = True
    nt = m.node_tree
    nodes = nt.nodes
    links = nt.links
    bsdf = nodes["Principled BSDF"]
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metallic

    if img is not None:
        tc = nodes.new("ShaderNodeTexCoord")
        mp = nodes.new("ShaderNodeMapping")
        inv = 1.0 / max(0.4, tile_m)
        mp.inputs["Scale"].default_value = (inv, inv, inv)
        tex = nodes.new("ShaderNodeTexImage")
        tex.image = img
        tex.projection = "BOX"
        tex.projection_blend = 0.25
        links.new(tc.outputs["Object"], mp.inputs["Vector"])
        links.new(mp.outputs["Vector"], tex.inputs["Vector"])

        cur_col = tex.outputs["Color"]

        # Blend weathering tints cleanly on top of real photo-scan diffuse!
        if moss > 0.08:
            mix_m = nodes.new("ShaderNodeMix")
            mix_m.data_type = "RGBA"
            mix_m.blend_type = "MIX"
            mix_m.inputs["Factor"].default_value = min(0.52, moss * 0.48)
            mix_m.inputs[7].default_value = (0.11, 0.24, 0.07, 1.0)
            links.new(cur_col, mix_m.inputs[6])
            cur_col = mix_m.outputs[2]
        if rust > 0.15:
            mix_r = nodes.new("ShaderNodeMix")
            mix_r.data_type = "RGBA"
            mix_r.blend_type = "MIX"
            mix_r.inputs["Factor"].default_value = min(0.45, rust * 0.42)
            mix_r.inputs[7].default_value = (0.36, 0.14, 0.06, 1.0)
            links.new(cur_col, mix_r.inputs[6])
            cur_col = mix_r.outputs[2]
        if soot > 0.08:
            mix_s = nodes.new("ShaderNodeMix")
            mix_s.data_type = "RGBA"
            mix_s.blend_type = "MIX"
            mix_s.inputs["Factor"].default_value = min(0.78, soot * 0.72)
            mix_s.inputs[7].default_value = (0.04, 0.04, 0.04, 1.0)
            links.new(cur_col, mix_s.inputs[6])
            cur_col = mix_s.outputs[2]

        links.new(cur_col, bsdf.inputs["Base Color"])
        (void_bump := bump_strength)
        del void_bump
    else:
        r, g, b = fallback_rgb
        if soot > 0.05:
            t = min(0.8, soot * 0.75)
            r, g, b = r * (1 - t) + 0.04 * t, g * (1 - t) + 0.04 * t, b * (1 - t) + 0.04 * t
        bsdf.inputs["Base Color"].default_value = (r, g, b, 1.0)

    MATS[key] = m
    return m


# ---------- Track exact 3D bounding box of placed site geometry for ~70% camera fill ----------
BBOX_MIN = Vector((1e9, 1e9, 1e9))
BBOX_MAX = Vector((-1e9, -1e9, -1e9))


def expand_bbox(x, y, z, pad_xy=0.5, pad_z=0.5):
    BBOX_MIN.x = min(BBOX_MIN.x, x - pad_xy)
    BBOX_MIN.y = min(BBOX_MIN.y, y - pad_xy)
    BBOX_MIN.z = min(BBOX_MIN.z, z)
    BBOX_MAX.x = max(BBOX_MAX.x, x + pad_xy)
    BBOX_MAX.y = max(BBOX_MAX.y, y + pad_xy)
    BBOX_MAX.z = max(BBOX_MAX.z, z + pad_z)


# ---------- Unit primitive mesh helpers ----------
def add_box(name, loc, size, rot_deg=(0, 0, 0), mat=None, center_z=False):
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    sx, sy, sz = max(0.02, size[0]), max(0.02, size[1]), max(0.01, size[2])
    z_shift = 0.0 if center_z else 0.5 * sz
    for v in bm.verts:
        v.co.x *= sx
        v.co.y *= sy
        v.co.z = v.co.z * sz + z_shift
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    ob.location = loc
    ob.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    if mat:
        ob.data.materials.append(mat)
    scene.collection.objects.link(ob)
    return ob


def add_cyl(name, loc, radius, height, rot_deg=(0, 0, 0), mat=None, verts=14, r_top=None):
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    rt = radius if r_top is None else r_top
    bmesh.ops.create_cone(
        bm, cap_ends=True, cap_tris=False, segments=verts, radius1=radius, radius2=rt, depth=height
    )
    for v in bm.verts:
        v.co.z += height * 0.5
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    ob.location = loc
    ob.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    if mat:
        ob.data.materials.append(mat)
    scene.collection.objects.link(ob)
    return ob


def add_gable_triangle(name, loc, span_x, thick_y, peak_z, yaw_deg, mat):
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    hx = span_x * 0.5
    hy = thick_y * 0.5
    # Slightly weathered triangular gable with small flat broken ridge cap
    v0 = bm.verts.new((-hx, -hy, 0.0))
    v1 = bm.verts.new((hx, -hy, 0.0))
    v2 = bm.verts.new((0.18, -hy, peak_z))
    v3 = bm.verts.new((-0.18, -hy, peak_z * 0.96))
    v4 = bm.verts.new((-hx, hy, 0.0))
    v5 = bm.verts.new((hx, hy, 0.0))
    v6 = bm.verts.new((0.18, hy, peak_z))
    v7 = bm.verts.new((-0.18, hy, peak_z * 0.96))
    bm.faces.new((v0, v1, v2, v3))
    bm.faces.new((v5, v4, v7, v6))
    bm.faces.new((v0, v4, v5, v1))
    bm.faces.new((v1, v5, v6, v2))
    bm.faces.new((v2, v6, v7, v3))
    bm.faces.new((v3, v7, v4, v0))
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    ob.location = loc
    ob.rotation_euler = Euler((0, 0, math.radians(yaw_deg)), "XYZ")
    ob.data.materials.append(mat)
    scene.collection.objects.link(ob)
    return ob


def add_rubble_cone(name, loc, sx, sy, sz, yaw_deg, mat):
    """Volumetric ~30 deg talus scree apron mound built from overlapping angular masonry talus lumps."""
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    r_base = 1.25 * max(sx, sy)
    h_cone = max(0.28, 0.72 * sz)
    # Broad low-angle talus apron with flattened irregular crown (no pointy witch-hat peak!)
    ret = bmesh.ops.create_cone(
        bm, cap_ends=True, cap_tris=False, segments=12, radius1=r_base, radius2=r_base * 0.42, depth=h_cone * 0.82
    )
    for i, v in enumerate(ret["verts"]):
        ang = math.atan2(v.co.y, v.co.x)
        wobble = 0.82 + 0.30 * math.sin(ang * 3.0 + i * 1.1)
        v.co.x *= wobble * (sx / max(sx, sy))
        v.co.y *= wobble * (sy / max(sx, sy))
        v.co.z = max(0.0, v.co.z + h_cone * 0.41)
    # Cluster of angular broken masonry blocks heaped over the crown and spilling down the scree slope
    for k in range(11):
        a = k * (2.0 * math.pi / 11.0) + 0.4 * (k % 3)
        ring = 0.22 if k < 3 else (0.58 if k < 7 else 0.92)
        dist = r_base * ring
        lx = math.cos(a) * dist * (sx / max(sx, sy))
        ly = math.sin(a) * dist * (sy / max(sx, sy))
        lz = max(0.06, h_cone * (1.0 - ring * 0.85) * 0.78)
        r_blk = (0.28 if k < 4 else 0.19) * (0.8 + 0.35 * (k % 3) * 0.5)
        sub = bmesh.ops.create_icosphere(bm, subdivisions=1, radius=r_blk)
        for v in sub["verts"]:
            v.co.x = v.co.x * 1.25 + lx
            v.co.y = v.co.y * 0.95 + ly
            v.co.z = max(0.0, v.co.z * 0.70 + lz)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    ob.location = loc
    ob.rotation_euler = Euler((0, 0, math.radians(yaw_deg)), "XYZ")
    ob.data.materials.append(mat)
    scene.collection.objects.link(ob)
    return ob


def add_rubble_pile(name, loc, sx, sy, sz, yaw_deg, mat):
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    lumps = [
        (0.0, 0.0, 0.26 * sz, 0.48 * sx, 0.42 * sy, 0.34 * sz),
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
    for i, (ox, oy, h, lean) in enumerate([(-0.15, 0.0, 0.50, 18), (0.0, 0.03, 0.58, -14), (0.15, -0.02, 0.44, 24)]):
        add_cyl(f"{name}_{i}", (loc[0] + ox, loc[1] + oy, loc[2]), 0.022, h, (pitch_deg + lean, roll_deg, yaw_deg), mat, verts=6)


def add_hanging_slab(name, loc, rot_deg, sx, sy, mat_slab, mat_rebar):
    parent = bpy.data.objects.new(name, None)
    parent.location = loc
    parent.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    scene.collection.objects.link(parent)
    slab = add_box(f"{name}_slab", (0.9 * sx, 0.0, -0.1), (2.2 * sx, 1.85 * sy, 0.24), (0, 0, 0), mat_slab, center_z=True)
    slab.parent = parent
    # Bent steel rebar rods visibly tethering the hanging slab to the broken upper edge
    for k, ry in enumerate((-0.65 * sy, -0.32 * sy, 0.0, 0.32 * sy, 0.65 * sy)):
        rod = add_cyl(f"{name}_reb_{k}", (-0.15, ry, 0.05), 0.025, 0.85, (0, 75, 0), mat_rebar, verts=6)
        rod.parent = parent
    return parent


def add_stairs(name, loc, yaw_deg, height_m, mat, broken=False):
    parent = bpy.data.objects.new(name, None)
    parent.location = loc
    parent.rotation_euler = Euler((0, 0, math.radians(yaw_deg)), "XYZ")
    scene.collection.objects.link(parent)
    steps = 8 if broken else 11
    for s in range(steps):
        z0 = (s / 11.0) * height_m
        y0 = -1.35 + s * 0.25
        h = (1.0 / 11.0) * height_m + 0.08
        step = add_box(f"{name}_st_{s}", (0.0, y0, z0), (1.05, 0.28, h), (0, 0, 0), mat)
        step.parent = parent
    return parent


def add_barbed_wire(name, loc, yaw_deg, length_m, mat_wire, mat_post):
    parent = bpy.data.objects.new(name, None)
    parent.location = loc
    parent.rotation_euler = Euler((0, 0, math.radians(yaw_deg)), "XYZ")
    scene.collection.objects.link(parent)
    # Crossed iron pickets at ends
    for ex in (-length_m * 0.45, length_m * 0.45):
        p1 = add_cyl(f"{name}_p1_{ex:.1f}", (ex, 0.0, 0.0), 0.03, 0.95, (20, 0, 0), mat_post, verts=6)
        p2 = add_cyl(f"{name}_p2_{ex:.1f}", (ex, 0.0, 0.0), 0.03, 0.95, (-20, 0, 0), mat_post, verts=6)
        p1.parent = parent
        p2.parent = parent
    # Concertina coils along length (pure bmesh, zero bpy.ops depsgraph stalls!)
    me = bpy.data.meshes.new(f"{name}_coils")
    bm = bmesh.new()
    coils = max(5, int(length_m * 3.0))
    maj_seg = 12
    min_seg = 5
    maj_r = 0.38
    min_r = 0.024
    for c in range(coils):
        cx = -length_m * 0.44 + (c / max(1, coils - 1)) * (length_m * 0.88)
        rings = []
        for i in range(maj_seg):
            th = (2.0 * math.pi * i) / maj_seg
            ct, st = math.cos(th), math.sin(th)
            ring = []
            for j in range(min_seg):
                ph = (2.0 * math.pi * j) / min_seg
                r = maj_r + min_r * math.cos(ph)
                vx = cx + min_r * math.sin(ph) + 0.05 * math.sin(th)
                vy = r * ct
                vz = 0.40 + r * st
                ring.append(bm.verts.new((vx, vy, vz)))
            rings.append(ring)
        for i in range(maj_seg):
            r0 = rings[i]
            r1 = rings[(i + 1) % maj_seg]
            for j in range(min_seg):
                jn = (j + 1) % min_seg
                bm.faces.new((r0[j], r1[j], r1[jn], r0[jn]))
    bm.to_mesh(me)
    bm.free()
    cob = bpy.data.objects.new(f"{name}_coils", me)
    cob.data.materials.append(mat_wire)
    scene.collection.objects.link(cob)
    cob.parent = parent
    return parent


def add_sandbag_course(name, loc, length_m, height_m, yaw_deg, mat):
    parent = bpy.data.objects.new(name, None)
    parent.location = loc
    parent.rotation_euler = Euler((0, 0, math.radians(yaw_deg)), "XYZ")
    scene.collection.objects.link(parent)
    rows = max(2, int(round(height_m / 0.24)))
    cols = max(1, int(round(length_m / 0.52)))
    for r in range(rows):
        for c in range(cols):
            bx = -length_m * 0.5 + (c + 0.5 + (0.25 if r % 2 else 0.0)) * (length_m / cols)
            if abs(bx) > length_m * 0.52:
                continue
            me = bpy.data.meshes.new(f"{name}_b_{r}_{c}")
            bm = bmesh.new()
            bmesh.ops.create_icosphere(bm, subdivisions=1, radius=1.0)
            for v in bm.verts:
                v.co.x *= 0.28
                v.co.y *= 0.20
                v.co.z *= 0.13
            bm.to_mesh(me)
            bm.free()
            ob = bpy.data.objects.new(f"{name}_b_{r}_{c}", me)
            ob.location = (bx, (r % 2 - 0.5) * 0.04, 0.12 + r * 0.21)
            ob.data.materials.append(mat)
            scene.collection.objects.link(ob)
            ob.parent = parent
    return parent


def add_tropical_palm(name, loc, height_m, yaw_deg, mat_trunk, mat_frond):
    parent = bpy.data.objects.new(name, None)
    parent.location = loc
    parent.rotation_euler = Euler((0, 0, math.radians(yaw_deg)), "XYZ")
    scene.collection.objects.link(parent)
    # Slightly curved segmented palm trunk
    segs = 4
    cur = Vector((0.0, 0.0, 0.0))
    for s in range(segs):
        seg_h = height_m / segs
        lean = 4.0 + s * 3.5
        r0 = 0.18 * (1.0 - 0.14 * s)
        r1 = 0.18 * (1.0 - 0.14 * (s + 1))
        tr = add_cyl(f"{name}_tr_{s}", cur, r0, seg_h + 0.06, (lean, 0, 0), mat_trunk, verts=8, r_top=r1)
        tr.parent = parent
        cur += Vector((0.0, -math.sin(math.radians(lean)) * seg_h, math.cos(math.radians(lean)) * seg_h))
    # 7 arching tropical palm fronds radiating from crown
    for f in range(7):
        az = f * (360.0 / 7.0)
        frond = add_box(
            f"{name}_fr_{f}",
            (cur.x, cur.y, cur.z),
            (height_m * 0.42, 0.42, 0.05),
            (0, 26 + (f % 2) * 12, az),
            mat_frond,
        )
        # Offset frond outward along its local X
        rad = math.radians(az)
        frond.location = (cur.x + math.cos(rad) * height_m * 0.18, cur.y + math.sin(rad) * height_m * 0.18, cur.z - 0.12)
        frond.parent = parent
    return parent


def add_tree(name, loc, def_name, mat_trunk, mat_leaf):
    if "Palm" in def_name:
        return add_tropical_palm(name, loc, 5.4, 25.0, mat_trunk, mat_leaf)
    h = 4.8
    add_cyl(f"{name}_trunk", loc, 0.24, h * 0.65, (4, -3, 0), mat_trunk, verts=10, r_top=0.14)
    # Layered organic canopy instead of single lollipop sphere
    for k, (ox, oy, oz, rad) in enumerate(
        [(0.0, 0.0, h * 0.68, 1.55), (0.75, 0.4, h * 0.62, 1.15), (-0.7, -0.35, h * 0.65, 1.2)]
    ):
        me = bpy.data.meshes.new(f"{name}_cr_{k}")
        bm = bmesh.new()
        bmesh.ops.create_icosphere(bm, subdivisions=2, radius=rad)
        for v in bm.verts:
            v.co.z *= 0.62
        bm.to_mesh(me)
        bm.free()
        ob = bpy.data.objects.new(f"{name}_cr_{k}", me)
        ob.location = (loc[0] + ox, loc[1] + oy, loc[2] + oz)
        ob.data.materials.append(mat_leaf)
        scene.collection.objects.link(ob)


def add_wreck_aircraft(name, kind, loc, rot_deg, scale, mat_hull, mat_dark):
    parent = bpy.data.objects.new(name, None)
    parent.location = loc
    parent.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    parent.scale = scale
    scene.collection.objects.link(parent)

    def child_box(sub, c_loc, size, c_rot=(0, 0, 0), mat=mat_hull):
        ob = add_box(f"{name}_{sub}", c_loc, size, c_rot, mat)
        ob.parent = parent

    def child_cyl(sub, c_loc, r, h, c_rot=(0, 0, 0), mat=mat_dark, rt=None):
        ob = add_cyl(f"{name}_{sub}", c_loc, r, h, c_rot, mat, verts=14, r_top=rt)
        ob.parent = parent

    if kind == "Wreck_Shuttle_VTOL":
        child_box("fuse", (0, 0, 0.1), (8.2, 3.2, 2.6))
        child_box("nose", (4.8, 0, 0.2), (2.4, 2.3, 1.85), (0, 14, 0), mat_dark)
        child_box("cockpit", (3.6, 0, 1.95), (1.8, 1.7, 0.55), (0, 18, 0), mat_dark)
        child_box("wingL", (-0.5, 2.9, 1.15), (3.2, 2.9, 0.34), (10, 0, -14))
        child_box("wingR", (-0.8, -2.5, 1.0), (2.4, 1.9, 0.34), (-14, 8, 16))  # broken shorter right wing
        child_box("ribA", (-4.1, 0, 0.3), (0.35, 3.0, 2.2), (0, -8, 0), mat_dark)
    elif kind == "Wreck_Gunship_Kestrel":
        child_box("fuse", (0, 0, 0.1), (9.2, 2.8, 2.3))
        child_box("nose", (5.0, 0, 0.2), (2.2, 2.0, 1.5), (0, 16, 0), mat_dark)
        child_box("boomL", (0.4, 4.1, 1.1), (2.5, 5.0, 0.42), (0, 0, -8))
        child_box("boomR", (0.4, -3.5, 1.0), (2.2, 3.6, 0.42), (6, 0, 12))
        child_cyl("ringL", (0.8, 4.5, 0.9), 1.35, 0.55, (0, 0, 0), mat_dark)
        child_cyl("ringR", (0.8, -3.8, 0.8), 1.25, 0.55, (14, 0, 0), mat_dark)
    elif kind == "Wreck_FuselageSection_Mid":
        # Torn open mid-fuselage ring showing interior ribs & floor deck
        child_box("deck", (0, 0, 0.0), (5.2, 3.3, 0.38), (0, 0, 0), mat_dark)
        child_box("wallL", (0, 1.55, 0.35), (5.0, 0.28, 1.95), (6, 0, 0), mat_hull)
        child_box("wallR", (-0.3, -1.55, 0.35), (4.2, 0.28, 1.55), (-12, 0, 0), mat_hull)
        for rx in (-2.0, -0.5, 1.0, 2.1):
            child_box(f"rib_{rx:.1f}", (rx, 0, 1.95), (0.24, 3.2, 0.30), (0, 0, 0), mat_dark)
    elif kind == "Wreck_ShipEngine_Section":
        # Charred thruster nacelle & tail fin
        child_box("body", (0, 0, 0.1), (3.8, 2.8, 2.2), (0, 0, 0), mat_hull)
        child_cyl("nozL", (-2.1, 0.75, 1.05), 0.75, 1.35, (0, 90, 0), mat_dark, rt=0.55)
        child_cyl("nozR", (-2.1, -0.75, 1.05), 0.75, 1.35, (0, 90, 0), mat_dark, rt=0.55)
        child_box("fin", (-0.6, 0, 2.2), (1.8, 0.28, 1.65), (0, -20, 0), mat_hull)
    else:  # Wreck_ShipHull_Section
        child_box("hull", (0, 0, 0.0), (8.2, 4.2, 2.5))
        for rx in (-2.8, -0.2, 2.4):
            child_box(f"rib_{rx:.1f}", (rx, 0, 2.35), (0.34, 4.4, 0.75), (0, 8, 0), mat_dark)
    return parent


def add_wreck_vehicle(name, kind, loc, rot_deg, mat_body, mat_tire):
    parent = bpy.data.objects.new(name, None)
    parent.location = loc
    parent.rotation_euler = Euler((math.radians(rot_deg[0]), math.radians(rot_deg[1]), math.radians(rot_deg[2])), "XYZ")
    scene.collection.objects.link(parent)
    if kind == "Wreck_Vehicle_Technical":
        L, W, H = 4.8, 1.95, 1.15
    elif kind == "Wreck_Vehicle_Buggy":
        L, W, H = 3.3, 1.85, 0.95
    else:
        L, W, H = 2.1, 1.15, 0.75
    b1 = add_box(f"{name}_chassis", (0, 0, 0.28), (L, W, H * 0.65), (0, 0, 0), mat_body)
    b1.parent = parent
    b2 = add_box(f"{name}_cab", (0.25, 0, 0.28 + H * 0.65), (L * 0.44, W * 0.86, H * 0.68), (0, 0, 0), mat_body)
    b2.parent = parent
    for wx in (-L * 0.34, L * 0.34):
        for wy in (-W * 0.5, W * 0.5):
            wh = add_cyl(f"{name}_w_{wx:.1f}_{wy:.1f}", (wx, wy, 0.34), 0.35, 0.24, (90, 0, 0), mat_tire, verts=12)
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


def add_wall_segment(name, loc, len_x, len_y, height_m, opening, sill_m, lintel_m, mat):
    """Render a solid wall or a wall with a legible open window cutout (sill + jambs + lintel)."""
    if opening != "window" or height_m <= sill_m + 0.30:
        add_box(name, loc, (len_x, len_y, height_m), (0, 0, 0), mat)
        return
    # Sill block below window
    add_box(f"{name}_sill", loc, (len_x, len_y, sill_m), (0, 0, 0), mat)
    top_w = min(height_m, lintel_m)
    win_h = max(0.25, top_w - sill_m)
    along_x = len_x >= len_y
    jamb_w = 0.22
    if along_x:
        add_box(f"{name}_jL", (loc[0] - 0.5 + jamb_w * 0.5, loc[1], loc[2] + sill_m), (jamb_w, len_y, win_h), (0, 0, 0), mat)
        add_box(f"{name}_jR", (loc[0] + 0.5 - jamb_w * 0.5, loc[1], loc[2] + sill_m), (jamb_w, len_y, win_h), (0, 0, 0), mat)
    else:
        add_box(f"{name}_jL", (loc[0], loc[1] - 0.5 + jamb_w * 0.5, loc[2] + sill_m), (len_x, jamb_w, win_h), (0, 0, 0), mat)
        add_box(f"{name}_jR", (loc[0], loc[1] + 0.5 - jamb_w * 0.5, loc[2] + sill_m), (len_x, jamb_w, win_h), (0, 0, 0), mat)
    if height_m > lintel_m + 0.05:
        add_box(f"{name}_lintel", (loc[0], loc[1], loc[2] + lintel_m), (len_x, len_y, height_m - lintel_m), (0, 0, 0), mat)


# ---------- Build deformed terrain mesh with real Poly Haven grass/mud/scorch scans ----------
terrain = DATA.get("terrain")
carve_map = {}
scorch_map = {}
for s in DATA["sites"]:
    for c in s.get("carves", []):
        key = (c["cx"], c["cy"])
        carve_map[key] = carve_map.get(key, 0.0) + c["deltaZ"]
        scorch_map[key] = max(scorch_map.get(key, 0.0), c.get("scorch", 0.0))
        expand_bbox(c["cx"] + 0.5, c["cy"] + 0.5, c["deltaZ"], pad_xy=0.8, pad_z=0.5)

mat_grass = get_scanned_mat("GroundGrass", ph_override="aerial_grass_rock", fallback_rgb=(0.12, 0.24, 0.07), tile_m=5.5, moss=0.72, bump_strength=0.14)
mat_dirt = get_scanned_mat("GroundDirt", ph_override="brown_mud_leaves_01", fallback_rgb=(0.24, 0.17, 0.11), tile_m=3.2, bump_strength=0.22)
mat_scorch = get_scanned_mat("GroundScorch", ph_override="burned_ground_01", fallback_rgb=(0.06, 0.05, 0.05), tile_m=2.5, soot=0.55, bump_strength=0.22)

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
    me.materials.append(mat_grass)
    me.materials.append(mat_dirt)
    me.materials.append(mat_scorch)
    for y in range(th):
        for x in range(tw):
            f = bm.faces.new((verts[y][x], verts[y][x + 1], verts[y + 1][x + 1], verts[y + 1][x]))
            sc = scorch_map.get((x, y), 0.0)
            dz = abs(carve_map.get((x, y), 0.0))
            if sc > 0.32:
                f.material_index = 2
            elif dz > 0.08:
                f.material_index = 1
            else:
                f.material_index = 0
            f.smooth = True
    bm.to_mesh(me)
    bm.free()
    tob = bpy.data.objects.new("Terrain", me)
    scene.collection.objects.link(tob)
    # Seamless 4-strip grass horizon apron OUTSIDE [0..tw] x [0..th] so deep carved trenches/craters are NEVER clipped!
    avg_h = sum(heights) / max(1, len(heights)) - 0.05
    apron = 140.0
    add_box("HorizonS", (tw * 0.5, -apron * 0.5, avg_h - 0.5), (tw + 2 * apron, apron, 0.5), (0, 0, 0), mat_grass)
    add_box("HorizonN", (tw * 0.5, th + apron * 0.5, avg_h - 0.5), (tw + 2 * apron, apron, 0.5), (0, 0, 0), mat_grass)
    add_box("HorizonW", (-apron * 0.5, th * 0.5, avg_h - 0.5), (apron, th, 0.5), (0, 0, 0), mat_grass)
    add_box("HorizonE", (tw + apron * 0.5, th * 0.5, avg_h - 0.5), (apron, th, 0.5), (0, 0, 0), mat_grass)
else:
    add_box("GroundBackdrop", (20.0, 20.0, -0.5), (300, 300, 0.5), (0, 0, 0), mat_grass)

# ---------- Shared scanned & foliage materials ----------
mat_trunk = get_scanned_mat("TreeTrunk", ph_override="bark_brown_02", fallback_rgb=(0.24, 0.16, 0.10), tile_m=1.4, bump_strength=0.25)
mat_wood_timber = get_scanned_mat("WoodTimber", ph_override="weathered_planks", fallback_rgb=(0.28, 0.18, 0.11), tile_m=1.8, soot=0.25, bump_strength=0.22)
mat_leaf = get_solid_mat("TreeLeaf", (0.09, 0.25, 0.06), roughness=0.68)
mat_palm_frond = get_solid_mat("PalmFrond", (0.12, 0.30, 0.07), roughness=0.62)
mat_moss = get_solid_mat("OvergrowthMoss", (0.10, 0.25, 0.06), roughness=0.88)
mat_fern = get_solid_mat("OvergrowthFern", (0.08, 0.29, 0.06), roughness=0.68)
mat_vine = get_solid_mat("OvergrowthVine", (0.07, 0.23, 0.05), roughness=0.72)
mat_root = get_scanned_mat("OvergrowthRoot", ph_override="bark_brown_02", fallback_rgb=(0.22, 0.15, 0.09), tile_m=1.2, moss=0.45)
mat_puddle = get_solid_mat("PuddleWater", (0.07, 0.13, 0.16), roughness=0.04, metallic=0.08)
mat_soot = get_scanned_mat("SootDecal", ph_override="burned_ground_01", fallback_rgb=(0.03, 0.03, 0.03), tile_m=2.0, soot=0.82)
mat_drift = get_scanned_mat("WindDrift", ph_override="mud_cracked_dry_03", fallback_rgb=(0.42, 0.34, 0.22), tile_m=2.0)
mat_rebar = get_scanned_mat("RustyRebar", ph_override="rust_coarse_01", fallback_rgb=(0.35, 0.13, 0.06), tile_m=0.8, rust=0.7, metallic=0.65)
mat_wire = get_scanned_mat("BarbedWire", ph_override="rust_coarse_01", fallback_rgb=(0.24, 0.14, 0.09), tile_m=0.8, rust=0.8, metallic=0.75)
mat_dark_metal = get_scanned_mat("DarkMetal", ph_override="rusty_metal_02", fallback_rgb=(0.11, 0.10, 0.10), tile_m=1.8, soot=0.65, metallic=0.55)
mat_brass = get_solid_mat("SpentCasingsBrass", (0.68, 0.52, 0.18), roughness=0.35, metallic=0.85)
mat_sandbag = get_scanned_mat("SandbagCloth", ph_override="rough_plaster_broken", fallback_rgb=(0.46, 0.40, 0.29), tile_m=1.5, moss=0.15, soot=0.18)

# ---------- Render all sites ----------
for s in DATA["sites"]:
    # Per-storey wall lookup for clean run alignment
    wall_cells_by_storey = {}
    for w in s["walls"]:
        st = w.get("storey", 0)
        wall_cells_by_storey.setdefault(st, set()).add((w["cx"], w["cy"]))

    # Floors (ground + UpperFloor + root-lifted tilted slabs!)
    for i, fl in enumerate(s["floors"]):
        st = fl.get("storey", 0)
        ph_ov = ""
        if fl["def"] == "WoodFloor":
            ph_ov = "weathered_planks"
        elif fl["def"] == "PackedDirt":
            ph_ov = "brown_mud_leaves_01"
        elif fl["def"] == "UpperFloor":
            ph_ov = "damaged_concrete_floor"
        mat = get_scanned_mat(
            "fl",
            surface_variant=fl.get("surfaceVariant", ""),
            surface_group=fl.get("surfaceGroup", "cracked_tiles"),
            ph_override=ph_ov,
            tile_m=2.4,
            moss=fl.get("moss", 0.0),
            soot=fl.get("soot", 0.0),
            wet=fl.get("wet", 0.0),
            seed_hash=i + s["id"] * 17,
        )
        inset = 0.98 if (fl["intact"] or st > 0) else 0.84
        thick = 0.18 if st > 0 else 0.05
        lift = fl.get("liftM", 0.0)
        rot = (fl.get("tiltPitchDeg", 0.0), fl.get("tiltRollDeg", 0.0), 0.0)
        z_pos = fl["z"] + lift - (0.16 if st > 0 else 0.01)
        add_box(f"s{s['id']}_fl_{i}", (fl["x"], fl["y"], z_pos), (inset, inset, thick), rot, mat)
        expand_bbox(fl["x"], fl["y"], fl["z"], pad_xy=0.6, pad_z=0.3)

    # Walls (all storeys + legible window cutouts + north-face moss tint!)
    for i, w in enumerate(s["walls"]):
        st = w.get("storey", 0)
        wset = wall_cells_by_storey.get(st, set())
        cx, cy = w["cx"], w["cy"]
        has_x = ((cx - 1, cy) in wset) or ((cx + 1, cy) in wset)
        has_y = ((cx, cy - 1) in wset) or ((cx, cy + 1) in wset)
        stuff = w.get("stuff", "")
        ph_ov = "weathered_planks" if stuff == "WoodLog" else ""
        metal = 0.55 if stuff == "Steel" else 0.0
        eff_moss = max(w.get("moss", 0.0), w.get("northMoss", 0.0) * 0.85)
        mat = get_scanned_mat(
            "w",
            surface_variant=w.get("surfaceVariant", ""),
            surface_group=w.get("surfaceGroup", "weathered_concrete"),
            ph_override=ph_ov,
            tile_m=2.4,
            moss=eff_moss,
            soot=w.get("soot", 0.0),
            wet=w.get("wet", 0.0),
            metallic=metal,
            bump_strength=0.22,
            seed_hash=s["id"] * 13 + st,
        )
        th = max(0.28, w.get("thicknessM", 0.25) * 1.25)
        opening = w.get("opening", "none")
        sill = w.get("openingSillM", 0.92)
        lintel = w.get("openingLintelM", 2.18)
        h_m = w["heightM"]
        if has_x and has_y:
            add_box(f"s{s['id']}_w_{i}a", (w["x"], w["y"], w["z"]), (1.0, th, h_m), (0, 0, 0), mat)
            add_box(f"s{s['id']}_w_{i}b", (w["x"], w["y"], w["z"] + 0.002), (th - 0.004, 1.0, h_m + 0.004), (0, 0, 0), mat)
        elif has_y and not has_x:
            add_wall_segment(f"s{s['id']}_w_{i}", (w["x"], w["y"], w["z"]), th, 1.0, h_m, opening, sill, lintel, mat)
        else:
            add_wall_segment(f"s{s['id']}_w_{i}", (w["x"], w["y"], w["z"]), 1.0, th, h_m, opening, sill, lintel, mat)
        expand_bbox(w["x"], w["y"], w["z"] + h_m, pad_xy=0.6, pad_z=0.5)

    # Roofs
    for i, r in enumerate(s["roofs"]):
        ph_ov = "rusty_corrugated_iron" if r.get("stuff") in ("WoodLog", "Steel") else ""
        mat = get_scanned_mat(
            "rf",
            surface_variant=r.get("surfaceVariant", ""),
            surface_group="weathered_concrete",
            ph_override=ph_ov,
            tile_m=2.4,
            moss=s["age01"] * 0.55,
            seed_hash=s["id"],
        )
        add_box(f"s{s['id']}_rf_{i}", (r["x"], r["y"], r["z"] - 0.14), (1.04, 1.04, 0.18), (r["sagDeg"], 0, 0), mat)
        expand_bbox(r["x"], r["y"], r["z"], pad_xy=0.6, pad_z=0.3)

    # Things
    for i, t in enumerate(s["things"]):
        dname = t["def"]
        if dname.startswith("Plant_Tree"):
            add_tree(f"s{s['id']}_tree_{i}", (t["x"], t["y"], t["z"]), dname, mat_trunk, mat_palm_frond if "Palm" in dname else mat_leaf)
            expand_bbox(t["x"], t["y"], t["z"] + 4.2, pad_xy=1.4, pad_z=0.8)
            continue
        burnt = t.get("damagedMaterial") == "burnt"
        sx, sy = t["size"][0], t["size"][1]
        if dname == "Stairs":
            mat_st = get_scanned_mat("stair", surface_group="weathered_concrete", moss=s["age01"] * 0.4, soot=0.2)
            add_stairs(f"s{s['id']}_st_{i}", (t["x"], t["y"], t["z"]), t["yawDeg"], 2.95, mat_st, broken=False)
        elif dname == "Column":
            mat = get_scanned_mat("col", surface_group="mossy_stone", moss=s["age01"] * 0.65, tile_m=1.8)
            add_cyl(f"s{s['id']}_col_{i}", (t["x"], t["y"], t["z"]), 0.34, 2.75, (0, 0, 0), mat, verts=14)
        elif dname == "Sandbags":
            add_sandbag_course(f"s{s['id']}_sb_{i}", (t["x"], t["y"], t["z"]), 1.0, 0.82, t["yawDeg"], mat_sandbag)
        elif dname == "Barricade":
            mat = get_scanned_mat("bar", surface_group="rusted_metal", rust=0.65, burnt=burnt, metallic=0.55)
            add_box(f"s{s['id']}_bar_{i}", (t["x"], t["y"], t["z"]), (0.96, 0.45, 0.85), (0, 0, t["yawDeg"]), mat)
        elif dname == "CryptosleepCasket":
            mat = get_solid_mat("CasketSteel", (0.58, 0.64, 0.68), roughness=0.35, metallic=0.65)
            add_box(f"s{s['id']}_cask_{i}", (t["x"], t["y"], t["z"]), (sx * 0.85, sy * 0.9, 1.05), (0, 0, t["yawDeg"]), mat)
        elif dname.startswith("Turret_"):
            mat = get_scanned_mat("tur", surface_group="scorched_paint", rust=0.55, burnt=burnt, metallic=0.6)
            add_cyl(f"s{s['id']}_tur_{i}", (t["x"], t["y"], t["z"]), 0.42 * sx, 0.85, (0, 0, t["yawDeg"]), mat, verts=12)
            add_cyl(f"s{s['id']}_tub_{i}", (t["x"], t["y"], t["z"] + 0.72), 0.10, 1.15 * sx, (0, 78, t["yawDeg"]), mat_dark_metal, verts=8)
        elif dname == "ShipChunk":
            mat = get_scanned_mat("sch", surface_group="scorched_paint", rust=0.55, burnt=True, metallic=0.6)
            add_box(f"s{s['id']}_sch_{i}", (t["x"], t["y"], t["z"]), (1.65, 1.45, 0.95), (10, -14, t["yawDeg"]), mat)
        else:
            mat = get_scanned_mat("thg", ph_override="weathered_planks", soot=0.25, burnt=burnt)
            add_box(f"s{s['id']}_thg_{i}", (t["x"], t["y"], t["z"]), (sx * 0.85, sy * 0.85, 0.88), (0, 0, t["yawDeg"]), mat)
        expand_bbox(t["x"], t["y"], t["z"] + 1.2, pad_xy=0.8, pad_z=0.5)

    # Props & Wrecks
    for i, p in enumerate(s["props"]):
        kind = p["kind"]
        grp = p["group"]
        loc = (p["x"], p["y"], p["z"])
        rot = (p["pitchDeg"], p["rollDeg"], p["yawDeg"])
        sc = p["scale"]
        burnt = p.get("damagedMaterial") == "burnt"

        if grp == "rebar":
            add_rebar_cluster(f"s{s['id']}_reb_{i}", loc, p["yawDeg"], p["pitchDeg"], p["rollDeg"], mat_rebar)
        elif kind == "Ruin_GableTriangle_A":
            mat_g = get_scanned_mat(
                "gab",
                surface_variant=p.get("surfaceVariant", ""),
                surface_group=s.get("primarySurfaceGroup", "broken_plaster"),
                moss=p["moss"],
                soot=p["soot"],
                seed_hash=s["id"] + 3,
            )
            add_gable_triangle(f"s{s['id']}_gab_{i}", loc, 4.0 * sc[0], 0.30, 1.65 * sc[2], p["yawDeg"], mat_g)
            expand_bbox(loc[0], loc[1], loc[2] + 1.65 * sc[2], pad_xy=1.5, pad_z=0.4)
        elif kind == "Ruin_HangingSlab_Rebar":
            mat_hs = get_scanned_mat("hslab", surface_variant=p.get("surfaceVariant", ""), surface_group="weathered_concrete", moss=p["moss"], soot=p["soot"])
            add_hanging_slab(f"s{s['id']}_hs_{i}", loc, rot, sc[0], sc[1], mat_hs, mat_rebar)
        elif kind in ("Ruin_BrokenStairs_A", "Ruin_BrokenStairs_B"):
            mat_bs = get_scanned_mat("bstair", surface_group="weathered_concrete", moss=p["moss"], soot=p["soot"])
            add_stairs(f"s{s['id']}_bst_{i}", loc, p["yawDeg"], 2.7 * sc[2], mat_bs, broken=True)
        elif grp == "rubble_cone":
            # Match rubble cone surface family cleanly (avoid salmon plaster on concrete tenements!)
            rc_grp = "weathered_concrete" if s.get("storeys", 1) >= 2 else s.get("primarySurfaceGroup", "rubble_ground")
            mat_rc = get_scanned_mat("rcone", surface_group=rc_grp, moss=p["moss"] * 0.8, soot=p["soot"], tile_m=1.6, seed_hash=s["id"] + (i % 2))
            add_rubble_cone(f"s{s['id']}_rcone_{i}", loc, 1.15 * sc[0], 1.05 * sc[1], 1.05 * sc[2], p["yawDeg"], mat_rc)
        elif grp == "puddle":
            add_cyl(f"s{s['id']}_pud_{i}", loc, 0.65 * sc[0], 0.015, (0, 0, p["yawDeg"]), mat_puddle, verts=20)
        elif grp == "soot_decal":
            add_cyl(f"s{s['id']}_soot_{i}", (loc[0], loc[1], loc[2] + 0.008), 1.05 * sc[0], 0.012, (0, 0, p["yawDeg"]), mat_soot, verts=18)
        elif grp == "wind_drift":
            add_rubble_pile(f"s{s['id']}_drft_{i}", loc, 1.2 * sc[0], 0.75 * sc[1], 0.30 * sc[2], p["yawDeg"], mat_drift)
        elif grp in ("rubble_concrete", "rubble_masonry", "rubble_floor"):
            mat = get_scanned_mat("rub", surface_variant=p.get("surfaceVariant", ""), surface_group="rubble_ground", moss=p["moss"], soot=p["soot"], tile_m=1.8, seed_hash=i)
            add_rubble_pile(f"s{s['id']}_rub_{i}", loc, 1.25 * sc[0], 1.05 * sc[1], 0.48 * sc[2], p["yawDeg"], mat)
        elif grp in ("wreck_aircraft", "wreck_ship"):
            mat = get_scanned_mat("hull", surface_variant=p.get("surfaceVariant", ""), surface_group="scorched_paint", moss=p["moss"], soot=p["soot"], rust=p["rust"], burnt=burnt, metallic=0.6, seed_hash=i)
            add_wreck_aircraft(f"s{s['id']}_air_{i}", kind, loc, rot, sc, mat, mat_dark_metal)
            expand_bbox(loc[0], loc[1], loc[2] + 2.8, pad_xy=4.0, pad_z=0.8)
        elif grp == "wreck_vehicle":
            mat = get_scanned_mat("veh", surface_variant=p.get("surfaceVariant", ""), surface_group="scorched_paint", moss=p["moss"], soot=p["soot"], rust=p["rust"], burnt=burnt, metallic=0.5, seed_hash=i)
            add_wreck_vehicle(f"s{s['id']}_veh_{i}", kind, loc, rot, mat, mat_dark_metal)
            expand_bbox(loc[0], loc[1], loc[2] + 1.8, pad_xy=2.5, pad_z=0.5)
        elif grp in ("wreck_mech_heavy", "wreck_mech_light"):
            mat = get_scanned_mat("mech", surface_variant=p.get("surfaceVariant", ""), surface_group="rusted_metal", moss=p["moss"], soot=p["soot"], rust=p["rust"], burnt=burnt, metallic=0.68, seed_hash=i)
            add_wreck_mech(f"s{s['id']}_mech_{i}", kind, loc, rot, mat, mat_dark_metal)
            expand_bbox(loc[0], loc[1], loc[2] + 2.2, pad_xy=2.2, pad_z=0.5)
        elif grp == "wreck_tree_damage":
            if kind == "Wreck_TreeDebris_A":
                add_box(f"s{s['id']}_tdeb_{i}", loc, (2.1 * sc[0], 0.42, 0.28), rot, mat_wood_timber)
            else:
                # Snapped / uprooted trunk with jagged broken top
                add_cyl(f"s{s['id']}_stree_{i}", loc, 0.22 * sc[0], 3.4 * sc[2], rot, mat_trunk, verts=8, r_top=0.10 * sc[0])
            expand_bbox(loc[0], loc[1], loc[2] + 2.0, pad_xy=1.2, pad_z=0.5)
        elif grp == "battlefield_wire":
            add_barbed_wire(f"s{s['id']}_wire_{i}", loc, p["yawDeg"], 2.4 * sc[0], mat_wire, mat_wood_timber)
        elif grp == "battlefield_decal":
            # Scattered gleaming brass spent casings clusters
            for c in range(5):
                ang = c * 1.25 + i
                ox = math.cos(ang) * 0.35 * sc[0]
                oy = math.sin(ang) * 0.35 * sc[1]
                add_cyl(f"s{s['id']}_cas_{i}_{c}", (loc[0] + ox, loc[1] + oy, loc[2] + 0.015), 0.032, 0.14, (90, 0, c * 47), mat_brass, verts=6)
        elif grp == "battlefield_prop":
            if "Sandbag" in kind:
                add_sandbag_course(f"s{s['id']}_sbp_{i}", loc, 1.75 * sc[0], 0.78 * sc[2], p["yawDeg"], mat_sandbag)
            elif "TrenchDirt" in kind:
                add_rubble_pile(f"s{s['id']}_tdc_{i}", loc, 1.5 * sc[0], 1.5 * sc[1], 0.55 * sc[2], p["yawDeg"], mat_dirt)
            else:
                add_box(f"s{s['id']}_crt_{i}", loc, (0.95 * sc[0], 0.65 * sc[1], 0.55 * sc[2]), rot, mat_wood_timber)
        elif grp == "overgrowth_sapling":
            add_tropical_palm(f"s{s['id']}_sap_{i}", loc, 2.8 * sc[2], p["yawDeg"], mat_trunk, mat_palm_frond)
            expand_bbox(loc[0], loc[1], loc[2] + 2.8 * sc[2], pad_xy=1.2, pad_z=0.5)
        elif grp == "overgrowth_moss":
            add_rubble_pile(f"s{s['id']}_moss_{i}", loc, 0.68 * sc[0], 0.62 * sc[1], 0.16 * sc[2], p["yawDeg"], mat_moss)
        elif grp == "overgrowth_fern":
            # Lush radiating tropical fern rosette
            for fr in range(5):
                az = p["yawDeg"] + fr * 72.0
                rad = math.radians(az)
                add_box(f"s{s['id']}_frn_{i}_{fr}", (loc[0] + math.cos(rad) * 0.25 * sc[0], loc[1] + math.sin(rad) * 0.25 * sc[0], loc[2] + 0.12), (0.65 * sc[0], 0.22 * sc[1], 0.04), (0, 22, az), mat_fern)
        elif grp == "overgrowth_vine":
            # Draped multi-strand tropical vines climbing/hanging on wall face
            for st_i, ox in enumerate((-0.26, 0.0, 0.26)):
                rad = math.radians(p["yawDeg"])
                vx = loc[0] + math.cos(rad) * ox * sc[0]
                vy = loc[1] + math.sin(rad) * ox * sc[0]
                add_box(f"s{s['id']}_vn_{i}_{st_i}", (vx, vy, loc[2]), (0.22 * sc[0], 0.10, (1.45 - 0.18 * abs(st_i - 1)) * sc[2]), rot, mat_vine)
        elif grp == "overgrowth_root":
            # Branching gnarled jungle roots lifting slabs
            for br, ang_off in enumerate((-28.0, 0.0, 26.0)):
                add_cyl(f"s{s['id']}_rt_{i}_{br}", (loc[0], loc[1], loc[2] + 0.12), 0.14 * sc[0], 1.9 * sc[0], (0, 82, p["yawDeg"] + ang_off), mat_root, verts=8, r_top=0.05)
        elif grp == "battlefield_crater":
            me = bpy.data.meshes.new(f"s{s['id']}_crim_{i}")
            bm = bmesh.new()
            maj_r = 1.85 * sc[0]
            min_r = 0.28
            maj_seg, min_seg = 18, 8
            rings = []
            for ri in range(maj_seg):
                th = (2.0 * math.pi * ri) / maj_seg
                ct, st = math.cos(th), math.sin(th)
                ring = []
                for rj in range(min_seg):
                    ph = (2.0 * math.pi * rj) / min_seg
                    rr = maj_r + min_r * math.cos(ph)
                    ring.append(bm.verts.new((rr * ct, rr * st, min_r * math.sin(ph) * 0.65)))
                rings.append(ring)
            for ri in range(maj_seg):
                r0, r1 = rings[ri], rings[(ri + 1) % maj_seg]
                for rj in range(min_seg):
                    rjn = (rj + 1) % min_seg
                    bm.faces.new((r0[rj], r1[rj], r1[rjn], r0[rjn]))
            bm.to_mesh(me)
            bm.free()
            ob = bpy.data.objects.new(f"s{s['id']}_crim_{i}", me)
            ob.location = (loc[0], loc[1], loc[2] + 0.10)
            ob.data.materials.append(mat_dirt)
            scene.collection.objects.link(ob)
        elif kind.startswith("Ind_RustyBarrel"):
            mat = get_scanned_mat("brl", surface_group="rusted_metal", rust=0.85, burnt=burnt, metallic=0.65)
            add_cyl(f"s{s['id']}_brl_{i}", loc, 0.30 * sc[0], 0.92 * sc[2], rot, mat, verts=14)
        elif kind == "Ind_ConcretePipe_A":
            mat = get_scanned_mat("pip", surface_group="weathered_concrete", moss=p["moss"])
            add_cyl(f"s{s['id']}_pip_{i}", (loc[0], loc[1], loc[2] + 0.45), 0.45, 2.0, (90, 0, p["yawDeg"]), mat, verts=16)
        elif grp == "roof_collapse":
            if "Timber" in kind or "Plank" in kind:
                # Slanted roof rafters / collapsed timber truss inside room
                parent = bpy.data.objects.new(f"s{s['id']}_truss_{i}", None)
                parent.location = loc
                parent.rotation_euler = Euler((math.radians(rot[0]), math.radians(rot[1]), math.radians(rot[2])), "XYZ")
                scene.collection.objects.link(parent)
                for r_off in (-0.45, 0.0, 0.45):
                    rafter = add_box(f"s{s['id']}_raf_{i}_{r_off:.2f}", (0.0, r_off * sc[1], 0.08), (2.2 * sc[0], 0.14, 0.14), (0, 0, 0), mat_wood_timber)
                    rafter.parent = parent
                batten = add_box(f"s{s['id']}_bat_{i}", (0.3 * sc[0], 0.0, 0.18), (0.14, 1.3 * sc[1], 0.08), (0, 0, 0), mat_wood_timber)
                batten.parent = parent
            else:
                mat = get_scanned_mat("rc", surface_variant=p.get("surfaceVariant", ""), surface_group="weathered_concrete", moss=p["moss"], soot=p["soot"], burnt=burnt)
                add_box(f"s{s['id']}_rc_{i}", loc, (1.9 * sc[0], 1.5 * sc[1], 0.22), rot, mat)
        elif grp in ("wreck_ship_debris", "rubble_metal"):
            ph_ov = "rusty_corrugated_iron" if "Corrugated" in kind else ""
            mat = get_scanned_mat("deb", surface_variant=p.get("surfaceVariant", ""), surface_group="rusted_metal", ph_override=ph_ov, rust=0.75, soot=p["soot"], burnt=burnt, metallic=0.6)
            sz_h = 0.09 if "Corrugated" in kind else 0.42 * sc[2]
            add_box(f"s{s['id']}_deb_{i}", loc, (1.6 * sc[0], 0.95 * sc[1], sz_h), rot, mat)
        else:
            mat = get_scanned_mat("prp", surface_variant=p.get("surfaceVariant", ""), surface_group="weathered_concrete", moss=p["moss"], soot=p["soot"], rust=p["rust"], burnt=burnt)
            add_box(f"s{s['id']}_prp_{i}", loc, (1.2 * sc[0], 0.8 * sc[1], 0.8 * sc[2]), rot, mat)
        if not p.get("isOverlay", False):
            expand_bbox(loc[0], loc[1], loc[2] + 0.8, pad_xy=0.8, pad_z=0.5)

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
    sky.sun_elevation = math.radians(34)
    sky.sun_rotation = math.radians(215)
except AttributeError:
    pass
world.node_tree.links.new(sky.outputs["Color"], world.node_tree.nodes["Background"].inputs["Color"])
world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.42

sun_data = bpy.data.lights.new("Sun", "SUN")
sun_data.energy = 3.8
sun_data.angle = math.radians(1.4)
sun = bpy.data.objects.new("Sun", sun_data)
sun.rotation_euler = Euler((math.radians(52), 0, math.radians(38)))
scene.collection.objects.link(sun)

# ---------- Tight Camera Framing (~70% fill of image, 35 deg 3/4 oblique + top view) ----------
if BBOX_MIN.x > 1e8:
    BBOX_MIN = Vector((0.0, 0.0, 0.0))
    BBOX_MAX = Vector((16.0, 16.0, 4.0))

center = (BBOX_MIN + BBOX_MAX) * 0.5
ext = BBOX_MAX - BBOX_MIN
# Effective bounding radius for framing
radius = 0.5 * math.sqrt(ext.x * ext.x + ext.y * ext.y + (ext.z * 1.15) ** 2)
radius = max(radius, 6.0)

cam_data = bpy.data.cameras.new("Cam")
cam_data.lens = 42.0  # ~46.4 deg horizontal/vertical FOV on 36mm square sensor
cam_data.sensor_width = 36.0
cam_data.clip_end = 1000.0
cam = bpy.data.objects.new("Cam", cam_data)
scene.collection.objects.link(cam)
scene.camera = cam

fov_rad = 2.0 * math.atan(0.5 * cam_data.sensor_width / cam_data.lens)
# Distance so site silhouette fills ~70% of viewport width/height cleanly
fill_target = 0.92
dist = (radius / math.tan(fov_rad * 0.5)) / fill_target

if CFG["view"] == "top":
    max_xy = max(ext.x, ext.y, 12.0)
    top_dist = ((max_xy * 0.5) / math.tan(fov_rad * 0.5)) / 0.84
    eye = Vector((center.x, center.y - 0.01, center.z + top_dist))
    look = Vector((center.x, center.y, center.z))
elif CFG["view"] == "low":
    elev = math.radians(20.0)
    az = math.radians(36.0)
    eye = center + Vector((math.cos(elev) * math.sin(az), -math.cos(elev) * math.cos(az), math.sin(elev))) * (dist * 0.92)
    look = Vector((center.x, center.y, center.z * 0.85))
else:  # 3/4 oblique at 35 deg elevation, tight ~70% framing!
    elev = math.radians(35.0)
    az = math.radians(36.0)
    eye = center + Vector((math.cos(elev) * math.sin(az), -math.cos(elev) * math.cos(az), math.sin(elev))) * dist
    look = Vector((center.x, center.y, center.z * 0.88))

cam.location = eye
cam.rotation_euler = (look - eye).to_track_quat("-Z", "Y").to_euler()

# ---------- Render ----------
scene.render.resolution_x = CFG["size"]
scene.render.resolution_y = CFG["size"]
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = CFG["samples"]
scene.cycles.use_adaptive_sampling = True
scene.cycles.adaptive_threshold = 0.04
scene.cycles.max_bounces = 3
scene.cycles.diffuse_bounces = 2
scene.cycles.glossy_bounces = 1
scene.cycles.transmission_bounces = 0
scene.cycles.volume_bounces = 0
scene.cycles.transparent_max_bounces = 2
scene.cycles.use_denoising = True
scene.render.image_settings.file_format = "JPEG"
scene.render.image_settings.quality = 92
scene.view_settings.view_transform = "AgX"
scene.view_settings.exposure = -1.9
out_path = os.path.abspath(CFG["output"])
os.makedirs(os.path.dirname(out_path), exist_ok=True)
scene.render.filepath = out_path
bpy.ops.render.render(write_still=True)
print("Rendered:", out_path)
