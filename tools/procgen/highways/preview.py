"""Headless Blender 5.3 preview renderer for colony::highways JSON outputs.

Usage:
    blender -b --python preview.py -- <input.json> <output.jpg>
            [--view oblique|top|underdeck] [--size 1024] [--samples 32] [--dusk]

Renders colour-coded stand-in highway geometry (decks with lane stripes, box-girder soffits,
superelevation, jersey barriers, noise walls, gantries, single/hammerhead/portal/bent piers,
abutments, ramps landing on ground streets, and under-the-bridge night markets, shelters,
drainage downspouts, warm lanterns, and tropical vines) with sun + sky in Cycles.
"""
import hashlib
import json
import math
import os
import sys

import bpy
from mathutils import Euler, Matrix, Vector


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    if len(argv) < 2:
        raise SystemExit("Usage: blender -b --python preview.py -- <input.json> <out.jpg> [--view oblique|top|underdeck] [--size 1024] [--samples 32] [--dusk]")
    cfg = {
        "input": argv[0],
        "output": argv[1],
        "view": "oblique",
        "size": 1024,
        "samples": 32,
        "dusk": False,
    }
    i = 2
    while i < len(argv):
        a = argv[i]
        if a == "--view" and i + 1 < len(argv):
            cfg["view"] = argv[i + 1]
            i += 2
        elif a == "--size" and i + 1 < len(argv):
            cfg["size"] = int(argv[i + 1])
            i += 2
        elif a == "--samples" and i + 1 < len(argv):
            cfg["samples"] = int(argv[i + 1])
            i += 2
        elif a == "--dusk":
            cfg["dusk"] = True
            i += 1
        else:
            i += 1
    return cfg


CFG = parse_args()
DATA = json.load(open(CFG["input"], encoding="utf-8"))

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = CFG["samples"]
scene.cycles.use_denoising = True
scene.cycles.max_bounces = 4
scene.cycles.diffuse_bounces = 2
scene.cycles.glossy_bounces = 2
scene.render.resolution_x = CFG["size"]
scene.render.resolution_y = int(CFG["size"] * (1.0 if CFG["view"] == "top" else 0.75))
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = "JPEG"
scene.render.image_settings.quality = 92

scene.view_settings.view_transform = "AgX" if "AgX" in [e.identifier for e in scene.view_settings.bl_rna.properties["view_transform"].enum_items] else "Filmic"
scene.view_settings.exposure = 0.35 if CFG["dusk"] else -1.55

# --- Materials cache ---
MATS = {}


def stable_hash_float(text, salt=0):
    h = hashlib.md5(f"{text}:{salt}".encode("utf-8")).digest()
    return int.from_bytes(h[:4], "little") / 4294967295.0


def make_mat(name, rgba, rough=0.75, metallic=0.0, emission=None, emission_strength=0.0):
    if name in MATS:
        return MATS[name]
    m = bpy.data.materials.new(name)
    if m.node_tree is None:
        m.use_nodes = True
    bsdf = m.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (rgba[0], rgba[1], rgba[2], 1.0)
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metallic
    if emission is not None and emission_strength > 0.0:
        if "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = (emission[0], emission[1], emission[2], 1.0)
            bsdf.inputs["Emission Strength"].default_value = emission_strength
        elif "Emission" in bsdf.inputs:
            bsdf.inputs["Emission"].default_value = (emission[0], emission[1], emission[2], 1.0)
    MATS[name] = m
    return m


def variant_mat(base_name, base_rgb, layer_id, rough=0.78, metallic=0.0):
    key = f"{base_name}_{layer_id}"
    if key in MATS:
        return MATS[key]
    dv = (stable_hash_float(layer_id, 1) - 0.5) * 0.075
    dw = (stable_hash_float(layer_id, 2) - 0.5) * 0.035
    rgb = (
        max(0.02, min(0.95, base_rgb[0] + dv + dw)),
        max(0.02, min(0.95, base_rgb[1] + dv)),
        max(0.02, min(0.95, base_rgb[2] + dv - dw)),
    )
    return make_mat(key, rgb, rough=rough, metallic=metallic)


MAT_GROUND = make_mat("Ground", (0.19, 0.22, 0.16), rough=0.95)
MAT_STREET = make_mat("Street", (0.11, 0.12, 0.13), rough=0.65)
MAT_STRIPE = make_mat("Stripe", (0.86, 0.84, 0.76), rough=0.55)
MAT_BUILDING = make_mat("Building", (0.48, 0.45, 0.41), rough=0.88)
MAT_DOOR = make_mat("Door", (0.28, 0.18, 0.12), rough=0.75)
MAT_BARRIER = make_mat("Barrier", (0.52, 0.51, 0.48), rough=0.82)
MAT_NOISE = make_mat("NoiseWall", (0.36, 0.44, 0.47), rough=0.50, metallic=0.25)
MAT_STEEL = make_mat("Steel", (0.24, 0.25, 0.27), rough=0.45, metallic=0.72)
MAT_GANTRY_SIGN = make_mat("GantrySign", (0.06, 0.34, 0.19), rough=0.45)
MAT_GORE = make_mat("GoreYellow", (0.88, 0.65, 0.06), rough=0.45)
MAT_MAGLEV = make_mat("MaglevTrack", (0.64, 0.66, 0.70), rough=0.40, metallic=0.35)
MAT_MAG_GLOW = make_mat("MaglevGlow", (0.25, 0.72, 0.95), rough=0.3, emission=(0.25, 0.75, 1.0), emission_strength=3.5)
MAT_MARKET_AWNING = make_mat("MarketAwning", (0.68, 0.24, 0.16), rough=0.85)
MAT_MARKET_STALL = make_mat("MarketStall", (0.48, 0.31, 0.18), rough=0.80)
MAT_SHELTER = make_mat("Shelter", (0.32, 0.40, 0.46), rough=0.68, metallic=0.35)
MAT_MAINT = make_mat("Maint", (0.58, 0.42, 0.18), rough=0.72)
MAT_PIPE = make_mat("DrainPipe", (0.36, 0.26, 0.20), rough=0.58, metallic=0.65)
MAT_VINE = make_mat("TropicalVine", (0.11, 0.30, 0.10), rough=0.78)
MAT_CLEARANCE = make_mat("ClearanceSign", (0.90, 0.72, 0.08), rough=0.4)
MAT_LANTERN = make_mat("WarmLantern", (1.0, 0.65, 0.22), rough=0.25, emission=(1.0, 0.58, 0.16), emission_strength=14.0)
MAT_UNDERLIGHT = make_mat("UnderLight", (1.0, 0.80, 0.48), rough=0.2, emission=(1.0, 0.78, 0.45), emission_strength=10.0)
MAT_ROADLIGHT = make_mat("RoadLight", (0.95, 0.90, 0.78), rough=0.2, emission=(1.0, 0.92, 0.75), emission_strength=8.0)

# --- Unit mesh library (shared data blocks for fast scene assembly) ---
bpy.ops.mesh.primitive_cube_add(size=1.0, location=(0, 0, 0))
UNIT_CUBE = bpy.context.active_object.data
UNIT_CUBE.name = "UnitCube"
bpy.data.objects.remove(bpy.context.active_object, do_unlink=True)

bpy.ops.mesh.primitive_cylinder_add(vertices=12, radius=0.5, depth=1.0, location=(0, 0, 0))
UNIT_CYL = bpy.context.active_object.data
UNIT_CYL.name = "UnitCyl"
bpy.data.objects.remove(bpy.context.active_object, do_unlink=True)

COLL = bpy.data.collections.new("HighwayScene")
scene.collection.children.link(COLL)


def spawn_box(name, cx, cy, cz, sx, sy, sz, yaw_deg=0.0, pitch_deg=0.0, roll_deg=0.0, mat=None, mesh=None):
    obj = bpy.data.objects.new(name, mesh or UNIT_CUBE)
    obj.location = (cx, cy, cz)
    # Apply local pitch (-pitch for Z-up X-forward slope) and superelevation roll, then Z yaw.
    obj.rotation_mode = "XYZ"
    obj.rotation_euler = Euler((math.radians(roll_deg), math.radians(-pitch_deg), math.radians(yaw_deg)), "XYZ")
    obj.scale = (max(0.05, sx), max(0.05, sy), max(0.05, sz))
    if mat is not None:
        if len(obj.data.materials) == 0:
            obj.material_slots_override = None
        # Assign material per-object so shared UnitCube supports different materials!
        obj.data = (mesh or UNIT_CUBE).copy()
        obj.data.materials.clear()
        obj.data.materials.append(mat)
    COLL.objects.link(obj)
    return obj


# Even faster: cache one mesh copy per (shape, material) so instancing stays super lightweight!
MAT_MESH_CACHE = {}


def get_mat_mesh(mat, cyl=False):
    key = (mat.name, cyl)
    if key not in MAT_MESH_CACHE:
        me = (UNIT_CYL if cyl else UNIT_CUBE).copy()
        me.materials.clear()
        me.materials.append(mat)
        MAT_MESH_CACHE[key] = me
    return MAT_MESH_CACHE[key]


def place_inst(name, cx, cy, cz, sx, sy, sz, yaw_deg, pitch_deg, roll_deg, mat, cyl=False):
    obj = bpy.data.objects.new(name, get_mat_mesh(mat, cyl=cyl))
    obj.location = (cx, cy, cz)
    obj.rotation_mode = "XYZ"
    obj.rotation_euler = Euler((math.radians(roll_deg), math.radians(-pitch_deg), math.radians(yaw_deg)), "XYZ")
    obj.scale = (max(0.04, sx), max(0.04, sy), max(0.04, sz))
    COLL.objects.link(obj)
    return obj


# --- Compute scene bounds from pieces ---
pieces = DATA.get("pieces", [])
if not pieces:
    raise SystemExit("No pieces in input JSON!")

xs = [p["x"] for p in pieces]
ys = [p["y"] for p in pieces]
zs = [p["z"] for p in pieces]
min_x, max_x = min(xs), max(xs)
min_y, max_y = min(ys), max(ys)
cx_all = 0.5 * (min_x + max_x)
cy_all = 0.5 * (min_y + max_y)
span_x = max(80.0, max_x - min_x)
span_y = max(80.0, max_y - min_y)
span_max = max(span_x, span_y)

# Ground plane (generous collar so edges stay clean in 3/4 oblique shots)
min_gz = min((p.get("groundZ", 0.0) for p in pieces), default=0.0)
g_half_x = 0.5 * span_x + 280.0
g_half_y = 0.5 * span_y + 280.0
place_inst("TerrainGround", cx_all, cy_all, min_gz - 0.35, 2.0 * g_half_x, 2.0 * g_half_y, 0.5, 0, 0, 0, MAT_GROUND)

# --- 1. Ground Streets (clipped cleanly to the rendered ground collar) ---
def clip_seg(x0, y0, x1, y1, bx0, by0, bx1, by1):
    dx, dy = x1 - x0, y1 - y0
    t0, t1 = 0.0, 1.0
    for p, q in ((-dx, x0 - bx0), (dx, bx1 - x0), (-dy, y0 - by0), (dy, by1 - y0)):
        if abs(p) < 1e-9:
            if q < 0:
                return None
        else:
            t = q / p
            if p < 0:
                if t > t1:
                    return None
                t0 = max(t0, t)
            else:
                if t < t0:
                    return None
                t1 = min(t1, t)
    return (x0 + t0 * dx, y0 + t0 * dy, x0 + t1 * dx, y0 + t1 * dy)

bx0, bx1 = cx_all - g_half_x + 12.0, cx_all + g_half_x - 12.0
by0, by1 = cy_all - g_half_y + 12.0, cy_all + g_half_y - 12.0
for idx, st in enumerate(DATA.get("streets", [])):
    pts = st.get("points", [])
    w = st.get("widthM", 12.0)
    for j in range(1, len(pts)):
        clipped = clip_seg(pts[j - 1][0], pts[j - 1][1], pts[j][0], pts[j][1], bx0, by0, bx1, by1)
        if clipped is None:
            continue
        x0, y0, x1, y1 = clipped
        seg_len = math.hypot(x1 - x0, y1 - y0)
        if seg_len < 1.0:
            continue
        mx, my = 0.5 * (x0 + x1), 0.5 * (y0 + y1)
        yaw = math.degrees(math.atan2(y1 - y0, x1 - x0))
        place_inst(f"Street_{idx}_{j}", mx, my, min_gz + 0.02, seg_len, w, 0.14, yaw, 0, 0, MAT_STREET)
        place_inst(f"StreetStripe_{idx}_{j}", mx, my, min_gz + 0.10, seg_len * 0.96, 0.25, 0.02, yaw, 0, 0, MAT_STRIPE)

# --- 2. Ground Buildings (context blocks) ---
for idx, b in enumerate(DATA.get("buildings", [])):
    bx, by = b["x"], b["y"]
    if abs(bx - cx_all) > span_max * 0.72 or abs(by - cy_all) > span_max * 0.72:
        continue
    bh = 10.0 + 18.0 * stable_hash_float(b["id"], 3)
    bmat = variant_mat("Bld", (0.46, 0.44, 0.40), b["id"], rough=0.86)
    place_inst(f"Bld_{idx}", bx, by, min_gz + 0.5 * bh, b["widthM"], b["depthM"], bh, b.get("yawDeg", 0.0), 0, 0, bmat)

# --- 3. Highway Structural Pieces ---
for p in pieces:
    kind = p["kind"]
    px, py, pz = p["x"], p["y"], p["z"]
    yaw = p.get("yawDeg", 0.0)
    pitch = p.get("pitchDeg", 0.0)
    roll = p.get("rollDeg", 0.0)
    lm = p.get("lengthM", 8.0)
    wm = p.get("widthM", 18.0)
    hm = p.get("heightM", 2.0)
    lid = p.get("primaryLayerId", "default")

    if kind in ("Deck", "Ramp", "ExpansionJoint"):
        # Asphalt deck top + concrete box girder soffit underneath + crisp centre/edge lane stripes!
        asph_rgb = (0.13, 0.14, 0.15) if kind != "ExpansionJoint" else (0.28, 0.27, 0.26)
        deck_mat = variant_mat("Asphalt", asph_rgb, lid, rough=0.72)
        conc_mat = variant_mat("ConcGirder", (0.47, 0.46, 0.43), lid, rough=0.85)
        slab_h = 0.35
        girder_h = max(0.6, hm - slab_h)
        # Overlap length slightly (1.08x) so curved bays weld cleanly with zero hairline cracks!
        place_inst(f"DeckTop_{p['index']}", px, py, pz - 0.5 * slab_h, lm * 1.08, wm, slab_h, yaw, pitch, roll, deck_mat)
        place_inst(f"DeckBox_{p['index']}", px, py, pz - slab_h - 0.5 * girder_h, lm * 1.04, wm * 0.78, girder_h, yaw, pitch, roll, conc_mat)
        if kind == "ExpansionJoint":
            place_inst(f"JointPlate_{p['index']}", px, py, pz + 0.03, 1.1, wm * 0.96, 0.08, yaw, pitch, roll, MAT_STEEL)
        else:
            # Dashed lane stripe
            if int(round(p.get("chainageM", 0.0))) % 16 == 0:
                place_inst(f"LaneStripe_{p['index']}", px, py, pz + 0.03, lm * 0.55, 0.24, 0.03, yaw, pitch, roll, MAT_STRIPE)
    elif kind in ("Pier", "MagPier"):
        pmat = variant_mat("PierConc", (0.50, 0.48, 0.45), lid, rough=0.88)
        place_inst(f"Pier_{p['index']}", px, py, pz + 0.5 * hm, lm, wm, hm, yaw, 0, 0, pmat, cyl=(p.get("pierKind") == "SingleColumn"))
    elif kind in ("HammerheadCap", "PortalBeam"):
        pmat = variant_mat("CapConc", (0.52, 0.50, 0.47), lid, rough=0.85)
        place_inst(f"Cap_{p['index']}", px, py, pz + 0.5 * hm, lm, wm, hm, yaw, 0, 0, pmat)
    elif kind == "Abutment":
        amat = variant_mat("AbutConc", (0.45, 0.43, 0.40), lid, rough=0.90)
        place_inst(f"Abut_{p['index']}", px, py, pz + 0.5 * hm, lm, wm, hm, yaw, 0, 0, amat)
    elif kind == "Barrier":
        place_inst(f"Bar_{p['index']}", px, py, pz + 0.5 * hm, lm * 1.06, wm, hm, yaw, pitch, roll, MAT_BARRIER)
    elif kind == "NoiseWall":
        place_inst(f"Noise_{p['index']}", px, py, pz + 0.5 * hm, lm * 1.04, wm, hm, yaw, pitch, roll, MAT_NOISE)
    elif kind == "Gantry":
        rad = math.radians(yaw)
        lx, ly = -math.sin(rad), math.cos(rad)
        half_w = 0.5 * wm
        for side in (-1.0, 1.0):
            place_inst(f"GantryLeg_{p['index']}_{side}", px + side * half_w * lx, py + side * half_w * ly,
                       pz + 0.5 * hm, 0.55, 0.55, hm, yaw, 0, 0, MAT_STEEL)
        place_inst(f"GantryBeam_{p['index']}", px, py, pz + hm - 0.8, 0.7, wm + 0.8, 0.7, yaw, 0, 0, MAT_STEEL)
        place_inst(f"GantryBoard_{p['index']}", px, py, pz + hm - 1.1, 0.3, wm * 0.55, 2.2, yaw, 0, 0, MAT_GANTRY_SIGN)
    elif kind == "TaperGore":
        place_inst(f"Gore_{p['index']}", px, py, pz + 0.5 * hm, lm, wm, hm, yaw, pitch, roll, MAT_GORE)
    elif kind == "MagTrack":
        place_inst(f"MagTrack_{p['index']}", px, py, pz - 0.5 * hm, lm * 1.06, wm * 0.5, hm, yaw, pitch, roll, MAT_MAGLEV)
        place_inst(f"MagRail_{p['index']}", px, py, pz + 0.05, lm * 1.06, wm * 0.2, 0.12, yaw, pitch, roll, MAT_MAG_GLOW)
    elif kind in ("MagPlatform", "MagCanopy"):
        m = MAT_SHELTER if kind == "MagCanopy" else MAT_BARRIER
        place_inst(f"{kind}_{p['index']}", px, py, pz + 0.5 * hm, lm, wm, hm, yaw, 0, 0, m)

# --- 4. Under-Deck Props (Night Market, Shelters, Maintenance, Drainage, Overgrowth, Signs) ---
market_bays_pts = []
for idx, pr in enumerate(DATA.get("props", [])):
    px, py, pz = pr["x"], pr["y"], pr["z"]
    sx, sy, sz = pr.get("sizeM", [1.0, 1.0, 1.0])
    yaw = pr.get("yawDeg", 0.0)
    cat = pr.get("category", "prop")
    pid = pr.get("propId", "")
    bay = pr.get("bayKind", "")

    if bay == "NightMarket":
        market_bays_pts.append((px, py, pz))

    if pid == "CT_P_LanternString":
        # Render realistic suspended cable + 7 warm glowing lanterns across the aisle!
        rad = math.radians(yaw)
        lx, ly = -math.sin(rad), math.cos(rad)
        span_l = max(4.0, sy)
        place_inst(f"LanternWire_{idx}", px, py, pz + 0.55, 0.05, span_l, 0.05, yaw, 0, 0, MAT_STEEL)
        for k in range(7):
            u = (k / 6.0) - 0.5
            sag = -0.35 * (1.0 - 4.0 * u * u)
            place_inst(f"LanternBulb_{idx}_{k}", px + u * span_l * lx, py + u * span_l * ly,
                       pz + 0.25 + sag, 0.34, 0.34, 0.44, yaw, 0, 0, MAT_LANTERN, cyl=True)
    elif pid in ("UR_Lantern", "PH_BarrelBrazier"):
        place_inst(f"Lantern_{idx}", px, py, pz + 0.5 * sz, max(0.32, sx), max(0.32, sy), max(0.32, sz), yaw, 0, 0, MAT_LANTERN, cyl=True)
    elif pid == "TC_UnderLight":
        place_inst(f"UnderLight_{idx}", px, py, pz, 1.4, 0.4, 0.18, yaw, 0, 0, MAT_UNDERLIGHT)
    elif cat == "market":
        if pid in ("TC_Awning", "UR_Fly"):
            # Render canopy + 4 thin corner support poles reaching cleanly to groundZ!
            gz = pr.get("groundZ", min_gz)
            place_inst(f"MktAwn_{idx}", px, py, pz + 0.12, sx, sy, 0.16, yaw, 6.0, 0, MAT_MARKET_AWNING)
            rad = math.radians(yaw)
            fx, fy = math.cos(rad), math.sin(rad)
            lx, ly = -fy, fx
            pole_h = max(0.5, pz - gz)
            for dx_s in (-0.45 * sx, 0.45 * sx):
                for dy_s in (-0.45 * sy, 0.45 * sy):
                    place_inst(f"MktPole_{idx}_{dx_s:.1f}_{dy_s:.1f}",
                               px + dx_s * fx + dy_s * lx, py + dx_s * fy + dy_s * ly,
                               gz + 0.5 * pole_h, 0.08, 0.08, pole_h, yaw, 0, 0, MAT_STEEL, cyl=True)
        else:
            place_inst(f"Mkt_{idx}", px, py, pz + 0.5 * sz, sx, sy, sz, yaw, 0, 0, MAT_MARKET_STALL)
    elif cat in ("shelter", "transit", "commercial", "checkpoint"):
        place_inst(f"Shl_{idx}", px, py, pz + 0.5 * sz, sx, sy, sz, yaw, 0, 0, MAT_SHELTER)
    elif cat == "drainage":
        place_inst(f"Drn_{idx}", px, py, pz + 0.5 * sz, sx, sy, sz, yaw, 0, 0, MAT_PIPE, cyl=True)
    elif cat == "overgrowth":
        place_inst(f"Vine_{idx}", px, py, pz + 0.5 * sz, sx, sy, sz, yaw, 0, 0, MAT_VINE, cyl=True)
    elif cat == "sign":
        place_inst(f"Sign_{idx}", px, py, pz + 0.5 * sz, sx, sy, sz, yaw, 0, 0, MAT_CLEARANCE)
    else:
        place_inst(f"Prop_{idx}", px, py, pz + 0.5 * sz, sx, sy, sz, yaw, 0, 0, MAT_MAINT)

# --- 5. Real Local Lights (for dusk / under-deck night market glow, capped to keep renders fast!) ---
lights = DATA.get("lights", [])
max_real_lights = 36 if (CFG["dusk"] or CFG["view"] == "underdeck") else 12
step_l = max(1, len(lights) // max(1, max_real_lights))
for idx in range(0, len(lights), step_l):
    l = lights[idx]
    ch = l.get("channel", "highway")
    ld = bpy.data.lights.new(f"Lgt_{idx}", type="POINT")
    if ch == "market":
        ld.color = (1.0, 0.62, 0.24)
        ld.energy = 2600.0 if CFG["dusk"] else 600.0
    elif ch == "underdeck":
        ld.color = (1.0, 0.80, 0.50)
        ld.energy = 3200.0 if CFG["dusk"] else 800.0
    elif ch == "maglev":
        ld.color = (0.55, 0.82, 1.0)
        ld.energy = 1800.0
    else:
        ld.color = (1.0, 0.88, 0.72)
        ld.energy = 4500.0 if CFG["dusk"] else 400.0
    ld.shadow_soft_size = 0.8
    lo = bpy.data.objects.new(f"LgtObj_{idx}", ld)
    lo.location = (l["x"], l["y"], l["z"])
    COLL.objects.link(lo)

# --- 6. World Sky + Sun ---
world = bpy.data.worlds.new("World")
scene.world = world
if world.node_tree is None:
    world.use_nodes = True
wn = world.node_tree.nodes
wl = world.node_tree.links
wn.clear()
bg = wn.new("ShaderNodeBackground")
sky = wn.new("ShaderNodeTexSky")
if hasattr(sky, "sky_type"):
    valid_sky = [e.identifier for e in sky.bl_rna.properties["sky_type"].enum_items]
    for pref in ("MULTIPLE_SCATTERING", "NISHITA", "SINGLE_SCATTERING", "HOSEK_WILKIE"):
        if pref in valid_sky:
            sky.sky_type = pref
            break
if hasattr(sky, "sun_elevation"):
    sky.sun_elevation = math.radians(4.5 if CFG["dusk"] else 34.0)
if hasattr(sky, "sun_rotation"):
    sky.sun_rotation = math.radians(132.0)
bg.inputs["Strength"].default_value = 0.035 if CFG["dusk"] else 0.085
out_w = wn.new("ShaderNodeOutputWorld")
wl.new(sky.outputs["Color"], bg.inputs["Color"])
wl.new(bg.outputs["Background"], out_w.inputs["Surface"])

# --- 7. Camera Framing ---
cam_data = bpy.data.cameras.new("Camera")
cam_obj = bpy.data.objects.new("Camera", cam_data)
COLL.objects.link(cam_obj)
scene.camera = cam_obj


def aim_camera(loc, target, lens=34.0):
    cam_obj.location = Vector(loc)
    direction = Vector(target) - Vector(loc)
    cam_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    cam_data.lens = lens
    cam_data.clip_end = 5000.0


if CFG["view"] == "top":
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = span_max * 1.12
    cam_obj.location = (cx_all, cy_all, max(zs) + 320.0)
    cam_obj.rotation_euler = Euler((0.0, 0.0, 0.0), "XYZ")
    cam_data.clip_end = 5000.0
elif CFG["view"] == "underdeck" and market_bays_pts:
    # Close-up hero shot looking right down the open central pedestrian aisle of an under-the-bridge night market!
    lantern_pts = [(pr["x"], pr["y"], pr.get("groundZ", min_gz), pr.get("yawDeg", 0.0))
                   for pr in DATA.get("props", []) if pr.get("propId") == "CT_P_LanternString"]
    pier_xy = [(p["x"], p["y"]) for p in pieces if p["kind"] in ("Pier", "Abutment", "MagPier")]
    if lantern_pts:
        lx, ly, lz, lyaw = lantern_pts[len(lantern_pts) // 2]
        rad = math.radians(lyaw)
        fwd = Vector((math.cos(rad), math.sin(rad), 0.0))
        left = Vector((-math.sin(rad), math.cos(rad), 0.0))
        # Pick an aisle camera position guaranteed clear of every pier!
        cam_pos = Vector((lx, ly, lz + 2.4)) - fwd * 9.0 + left * 2.2
        for back_d in (8.5, 6.5, 11.0, 5.0):
            for side_d in (1.2, -1.2, 2.4, -2.4, 0.0):
                cand = Vector((lx, ly, lz + 2.3)) - fwd * back_d + left * side_d
                if all(math.hypot(cand.x - px, cand.y - py) > 4.2 for px, py in pier_xy):
                    cam_pos = cand
                    break
            else:
                continue
            break
        tgt = Vector((lx, ly, lz + 2.8)) + fwd * 8.0
        aim_camera(cam_pos, tgt, lens=24.0)
    else:
        mx, my, mz = market_bays_pts[len(market_bays_pts) // 2]
        aim_camera((mx - 10.0, my - 2.0, mz + 2.5), (mx + 10.0, my, mz + 3.0), lens=24.0)
else:
    # 3/4 oblique aerial hero view!
    dist = span_max * 0.82
    cam_pos = (cx_all - dist * 0.68, cy_all - dist * 0.72, max(zs) + dist * 0.44)
    tgt = (cx_all, cy_all, min_gz + 8.0)
    aim_camera(cam_pos, tgt, lens=35.0)

os.makedirs(os.path.dirname(os.path.abspath(CFG["output"])), exist_ok=True)
scene.render.filepath = CFG["output"]
bpy.ops.render.render(write_still=True)
print(f"Rendered {CFG['output']} ({CFG['view']}, {len(pieces)} pieces, {len(DATA.get('props', []))} props)")
