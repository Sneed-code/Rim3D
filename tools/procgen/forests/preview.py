"""Blender 5.3 preview renderer for colony::forest CLI JSON output.

Usage:
    blender -b --python out/preview.py -- <forest.json> <out.jpg> [--view 34|top|closeup] [--size 1024] [--samples 32]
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
        raise SystemExit("Usage: blender -b --python preview.py -- <in.json> <out.jpg> [--view 34|top|closeup] [--size 1024] [--samples 32]")
    cfg = {
        "input": argv[0],
        "output": argv[1],
        "view": "34",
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
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
data = json.load(open(CFG["input"], encoding="utf-8"))
reg = data["region"]
W, H = int(reg["w"]), int(reg["h"])
elev = data["elevation"]
terr = data["terrain"]
stand = data["stand"]
floor_surf = data["floor"]
path_mask = data["path"]

# =============================================================================
# Materials
# =============================================================================
MATS = {}


def make_mat(name, rgba, rough=0.82, spec=0.25, subsurf=0.0):
    if name in MATS:
        return MATS[name]
    m = bpy.data.materials.new(name)
    bsdf = m.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (rgba[0], rgba[1], rgba[2], 1.0)
    bsdf.inputs["Roughness"].default_value = rough
    if "Specular IOR Level" in bsdf.inputs:
        bsdf.inputs["Specular IOR Level"].default_value = spec
    if subsurf > 0.0 and "Subsurface Weight" in bsdf.inputs:
        bsdf.inputs["Subsurface Weight"].default_value = subsurf
    MATS[name] = m
    return m


# Bark & wood materials
MAT_BARK_KAPOK = make_mat("BarkKapok", (0.28, 0.25, 0.20), 0.90)
MAT_BARK_TEAK = make_mat("BarkTeak", (0.18, 0.13, 0.08), 0.92)
MAT_BARK_CECROPIA = make_mat("BarkCecropia", (0.32, 0.29, 0.22), 0.88)
MAT_BARK_PALM = make_mat("BarkPalm", (0.26, 0.20, 0.13), 0.88)
MAT_BARK_MANGROVE = make_mat("BarkMangrove", (0.16, 0.12, 0.09), 0.78)
MAT_BARK_PINE = make_mat("BarkPine", (0.22, 0.12, 0.08), 0.92)
MAT_BARK_CLOUD = make_mat("BarkCloud", (0.16, 0.19, 0.11), 0.92)
MAT_BARK_BAMBOO = make_mat("BarkBamboo", (0.24, 0.34, 0.11), 0.55)
MAT_BARK_LOG = make_mat("BarkLog", (0.15, 0.12, 0.08), 0.90)
MAT_DRIFTWOOD = make_mat("Driftwood", (0.38, 0.34, 0.28), 0.90)

# Canopy & foliage materials (richer tonal separation across species & strata)
MAT_LEAF_KAPOK = make_mat("LeafKapok", (0.032, 0.135, 0.035), 0.66, subsurf=0.10)
MAT_LEAF_TEAK = make_mat("LeafTeak", (0.048, 0.165, 0.040), 0.66, subsurf=0.10)
MAT_LEAF_CECROPIA = make_mat("LeafCecropia", (0.115, 0.285, 0.068), 0.60, subsurf=0.15)
MAT_LEAF_PALM = make_mat("LeafPalm", (0.085, 0.245, 0.048), 0.56, subsurf=0.14)
MAT_LEAF_MANGROVE = make_mat("LeafMangrove", (0.042, 0.180, 0.060), 0.48, subsurf=0.08)
MAT_LEAF_WILLOW = make_mat("LeafWillow", (0.135, 0.285, 0.068), 0.64, subsurf=0.12)
MAT_LEAF_CLOUD = make_mat("LeafCloud", (0.042, 0.165, 0.085), 0.70, subsurf=0.08)
MAT_LEAF_PINE = make_mat("LeafPine", (0.024, 0.092, 0.038), 0.78)
MAT_LEAF_BAMBOO = make_mat("LeafBamboo", (0.19, 0.36, 0.065), 0.55, subsurf=0.16)
MAT_LEAF_FERN = make_mat("LeafFern", (0.085, 0.28, 0.055), 0.64, subsurf=0.18)
MAT_LEAF_ALOCASIA = make_mat("LeafAlocasia", (0.065, 0.24, 0.050), 0.48, subsurf=0.15)
MAT_LEAF_BUSH = make_mat("LeafBush", (0.075, 0.21, 0.055), 0.72)
MAT_LEAF_VINE = make_mat("LeafVine", (0.070, 0.20, 0.048), 0.72)
MAT_LEAF_REED = make_mat("LeafReed", (0.14, 0.26, 0.075), 0.74)
MAT_LEAF_GRASS = make_mat("LeafGrass", (0.17, 0.29, 0.065), 0.78)
MAT_LEAF_FLOWER = make_mat("LeafFlower", (0.65, 0.52, 0.06), 0.72)
MAT_MOSS = make_mat("Moss", (0.09, 0.24, 0.045), 0.90)
MAT_EPIPHYTE = make_mat("Epiphyte", (0.20, 0.36, 0.06), 0.55)
MAT_BROMELIAD = make_mat("Bromeliad", (0.48, 0.14, 0.07), 0.52)
MAT_FUNGI = make_mat("BracketFungi", (0.58, 0.44, 0.24), 0.72)
MAT_LICHEN = make_mat("Lichen", (0.36, 0.44, 0.30), 0.90)
MAT_LITTER = make_mat("LeafLitter", (0.20, 0.12, 0.055), 0.92)
MAT_ROCK_MOSSY = make_mat("RockMossy", (0.17, 0.21, 0.15), 0.88)

# Water material
MAT_WATER = bpy.data.materials.new("Water")
wbsdf = MAT_WATER.node_tree.nodes["Principled BSDF"]
wbsdf.inputs["Base Color"].default_value = (0.025, 0.085, 0.075, 1.0)
wbsdf.inputs["Roughness"].default_value = 0.06
if "Specular IOR Level" in wbsdf.inputs:
    wbsdf.inputs["Specular IOR Level"].default_value = 0.7

# =============================================================================
# Terrain Heightfield Mesh with Vertex Colours (Floor Surfaces + Paths + Sand/Mud/Rock)
# =============================================================================
# FloorSurface enum: 0=LitterDry, 1=LitterWet, 2=MudSwamp, 3=MossFloor, 4=RootsFloor, 5=PineNeedles
FLOOR_COLORS = {
    0: (0.16, 0.11, 0.055),  # forest_litter_dry (warm leaf litter)
    1: (0.09, 0.065, 0.038), # forest_litter_wet (dark jungle humus)
    2: (0.08, 0.062, 0.042), # forest_mud_swamp (dark wet mud)
    3: (0.065, 0.14, 0.045), # forest_moss_floor (mossy floor)
    4: (0.12, 0.082, 0.045), # forest_roots_floor (mahogany root-webbed soil)
    5: (0.21, 0.115, 0.048), # forest_pine_needles (warm russet pine needles)
}


def cell_ground_color(idx):
    t = terr[idx]
    st = stand[idx]
    fl = floor_surf[idx]
    if path_mask[idx] != 0:
        return (0.28, 0.20, 0.11, 1.0)  # clear swept dirt path
    if t == 1:  # Sand
        return (0.48, 0.40, 0.25, 1.0)
    if t == 3 or t == 4:  # Rock / RoughStone
        return (0.22, 0.22, 0.21, 1.0)
    if t == 0 or t == 5:  # Water / ShallowWater bed
        return (0.05, 0.07, 0.06, 1.0)
    if st == 0:  # Clearing -> sunlit meadow grass
        return (0.13, 0.21, 0.055, 1.0)
    c = FLOOR_COLORS.get(fl, (0.12, 0.10, 0.06))
    return (c[0], c[1], c[2], 1.0)


def build_terrain():
    bm = bmesh.new()
    verts = []
    for y in range(H):
        row = []
        for x in range(W):
            z = elev[y * W + x]
            v = bm.verts.new((x + 0.5, y + 0.5, z))
            row.append(v)
        verts.append(row)
    bm.verts.ensure_lookup_table()
    for y in range(H - 1):
        for x in range(W - 1):
            bm.faces.new((verts[y][x], verts[y][x + 1], verts[y + 1][x + 1], verts[y + 1][x]))
    me = bpy.data.meshes.new("TerrainMesh")
    bm.to_mesh(me)
    bm.free()

    # Vertex color attribute
    col_attr = me.color_attributes.new(name="Col", type="FLOAT_COLOR", domain="POINT")
    for y in range(H):
        for x in range(W):
            idx = y * W + x
            col_attr.data[idx].color = cell_ground_color(idx)

    for poly in me.polygons:
        poly.use_smooth = True

    mat = bpy.data.materials.new("TerrainMat")
    nt = mat.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    vcol = nt.nodes.new("ShaderNodeVertexColor")
    vcol.layer_name = "Col"
    nt.links.new(vcol.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.90
    me.materials.append(mat)

    ob = bpy.data.objects.new("Terrain", me)
    scene.collection.objects.link(ob)

    # Water plane where water/shallow water exists
    has_water = any(t in (0, 5) for t in terr)
    if has_water:
        water_z = max(elev[i] for i in range(len(terr)) if terr[i] in (0, 5))
        water_z = max(-0.15, min(0.35, water_z + 0.30))
        bpy.ops.mesh.primitive_plane_add(size=1.0, location=(W * 0.5, H * 0.5, water_z))
        wob = bpy.context.active_object
        wob.name = "WaterSurface"
        wob.scale = (W + 4.0, H + 4.0, 1.0)
        wob.data.materials.append(MAT_WATER)


build_terrain()

# =============================================================================
# Reusable Multi-Part Stand-In Meshes (bottom-centre origin, Z up)
# =============================================================================
MESH_CACHE = {}


def add_bm_cyl(bm, r1, r2, h, z0, segs=8, off=(0, 0, 0), tilt=(0, 0, 0)):
    mat = Matrix.Translation((off[0], off[1], z0 + h * 0.5)) @ Euler(tilt).to_matrix().to_4x4()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=segs, radius1=r1, radius2=r2, depth=h, matrix=mat)


def add_bm_ico(bm, rx, ry, rz, zc, subdiv=1, off=(0, 0, 0)):
    mat = Matrix.Translation((off[0], off[1], zc)) @ Matrix.Diagonal((rx, ry, rz, 1.0))
    bmesh.ops.create_icosphere(bm, subdivisions=subdiv, radius=1.0, matrix=mat)


def add_bm_box(bm, sx, sy, sz, loc=(0, 0, 0), rot=(0, 0, 0)):
    mat = (Matrix.Translation(loc) @ Euler(rot).to_matrix().to_4x4() @
           Matrix.Diagonal((sx, sy, sz, 1.0)))
    bmesh.ops.create_cube(bm, size=1.0, matrix=mat)


def finalize_bm(name, bm, mat_list, smooth=True):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for m in mat_list:
        me.materials.append(m)
    for poly in me.polygons:
        poly.use_smooth = smooth
    return me


def build_tree_mesh(def_name):
    if def_name in MESH_CACHE:
        return MESH_CACHE[def_name]
    bm = bmesh.new()
    tagged = set()

    def mark_faces(mat_idx):
        for f in bm.faces:
            if f not in tagged:
                f.material_index = mat_idx
                tagged.add(f)

    if def_name == "Plant_TreeKapok":
        # Massive emergent columnar trunk + flared base + 4 broad layered umbrella boughs
        add_bm_cyl(bm, 0.78, 0.52, 3.0, 0.0, segs=10)
        add_bm_cyl(bm, 0.52, 0.38, 8.8, 2.9, segs=10)
        mark_faces(0)
        add_bm_ico(bm, 5.2, 4.9, 2.1, 12.6, subdiv=2, off=(0.0, 0.0, 0.0))
        add_bm_ico(bm, 3.5, 3.3, 1.6, 13.8, subdiv=1, off=(2.2, 1.4, 0.0))
        add_bm_ico(bm, 3.4, 3.2, 1.6, 13.4, subdiv=1, off=(-2.1, -1.5, 0.0))
        add_bm_ico(bm, 3.0, 2.8, 1.5, 14.4, subdiv=1, off=(-1.2, 2.0, 0.0))
        mark_faces(1)
        me = finalize_bm(def_name, bm, [MAT_BARK_KAPOK, MAT_LEAF_KAPOK])

    elif def_name == "Plant_TreePalm":
        # Slender ringed curved trunk + 9 arching palm fronds
        add_bm_cyl(bm, 0.20, 0.14, 5.6, 0.0, segs=8)
        mark_faces(0)
        for k in range(9):
            ang = (k / 9.0) * math.tau
            pitch = math.radians(28 + (k % 3) * 14)
            loc = (math.cos(ang) * 1.15, math.sin(ang) * 1.15, 5.45 - (k % 3) * 0.18)
            add_bm_box(bm, 2.4, 0.38, 0.05, loc=loc, rot=(0.0, pitch, ang))
        mark_faces(1)
        me = finalize_bm(def_name, bm, [MAT_BARK_PALM, MAT_LEAF_PALM])

    elif def_name == "Plant_TreePine":
        # Conifer trunk + 4 tiered conical whorls
        add_bm_cyl(bm, 0.24, 0.12, 4.5, 0.0, segs=8)
        mark_faces(0)
        add_bm_cyl(bm, 1.85, 0.25, 2.6, 2.8, segs=9)
        add_bm_cyl(bm, 1.45, 0.20, 2.4, 4.4, segs=9)
        add_bm_cyl(bm, 1.05, 0.12, 2.2, 6.0, segs=9)
        add_bm_cyl(bm, 0.65, 0.02, 1.8, 7.4, segs=9)
        mark_faces(1)
        me = finalize_bm(def_name, bm, [MAT_BARK_PINE, MAT_LEAF_PINE])

    elif def_name == "Plant_Bamboo":
        # 4 slender leaning culms + feathery upper foliage clusters
        offs = [(0.0, 0.0, 0.0), (0.24, 0.15, 0.06), (-0.20, 0.18, -0.05), (0.12, -0.22, 0.04)]
        for ox, oy, t in offs:
            add_bm_cyl(bm, 0.065, 0.045, 5.6, 0.0, segs=6, off=(ox, oy, 0.0), tilt=(t, -t * 0.8, 0.0))
        mark_faces(0)
        add_bm_ico(bm, 0.85, 0.80, 1.15, 4.9, subdiv=1, off=(0.05, 0.05, 0.0))
        add_bm_ico(bm, 0.65, 0.60, 0.85, 5.8, subdiv=1, off=(-0.15, 0.12, 0.0))
        mark_faces(1)
        me = finalize_bm(def_name, bm, [MAT_BARK_BAMBOO, MAT_LEAF_BAMBOO])

    elif def_name == "Plant_TreeFern":
        # Fibrous dark stem + radial crown of 8 fern fronds
        add_bm_cyl(bm, 0.14, 0.10, 2.3, 0.0, segs=7)
        mark_faces(0)
        for k in range(8):
            ang = (k / 8.0) * math.tau
            loc = (math.cos(ang) * 0.72, math.sin(ang) * 0.72, 2.28)
            add_bm_box(bm, 1.40, 0.28, 0.04, loc=loc, rot=(0.0, math.radians(26), ang))
        mark_faces(1)
        me = finalize_bm(def_name, bm, [MAT_BARK_LOG, MAT_LEAF_FERN])

    elif def_name == "Plant_TreeMangrove":
        add_bm_cyl(bm, 0.24, 0.16, 2.6, 0.0, segs=8)
        mark_faces(0)
        add_bm_ico(bm, 2.2, 2.0, 1.35, 3.6, subdiv=2)
        add_bm_ico(bm, 1.4, 1.3, 1.0, 4.1, subdiv=1, off=(0.9, -0.6, 0.0))
        mark_faces(1)
        me = finalize_bm(def_name, bm, [MAT_BARK_MANGROVE, MAT_LEAF_MANGROVE])

    elif def_name == "Plant_TreeCloudLaurel":
        add_bm_cyl(bm, 0.34, 0.22, 3.2, 0.0, segs=8, tilt=(0.08, 0.04, 0.0))
        mark_faces(0)
        add_bm_ico(bm, 2.6, 2.4, 1.55, 4.4, subdiv=2)
        add_bm_ico(bm, 1.7, 1.5, 1.2, 5.1, subdiv=1, off=(-0.9, 0.8, 0.0))
        mark_faces(1)
        me = finalize_bm(def_name, bm, [MAT_BARK_CLOUD, MAT_LEAF_CLOUD])

    elif def_name == "Plant_TreeCecropia":
        # Open candelabra pioneer crown
        add_bm_cyl(bm, 0.21, 0.14, 4.8, 0.0, segs=8)
        mark_faces(0)
        add_bm_ico(bm, 2.2, 2.0, 1.15, 5.6, subdiv=1)
        add_bm_ico(bm, 1.3, 1.2, 0.9, 6.2, subdiv=1, off=(1.0, 0.6, 0.0))
        add_bm_ico(bm, 1.2, 1.1, 0.85, 6.0, subdiv=1, off=(-0.9, -0.7, 0.0))
        mark_faces(1)
        me = finalize_bm(def_name, bm, [MAT_BARK_CECROPIA, MAT_LEAF_CECROPIA])

    elif def_name == "Plant_TreeWillow":
        add_bm_cyl(bm, 0.28, 0.20, 3.4, 0.0, segs=8)
        mark_faces(0)
        add_bm_ico(bm, 2.8, 2.6, 2.0, 4.5, subdiv=2)
        add_bm_ico(bm, 1.6, 1.5, 1.8, 3.6, subdiv=1, off=(1.1, 0.5, 0.0))
        mark_faces(1)
        me = finalize_bm(def_name, bm, [MAT_BARK_TEAK, MAT_LEAF_WILLOW])

    else:
        # Teak / Oak / Poplar broadleaf canopy
        is_poplar = (def_name == "Plant_TreePoplar")
        add_bm_cyl(bm, 0.34 if not is_poplar else 0.19, 0.22 if not is_poplar else 0.12,
                   5.2 if not is_poplar else 3.4, 0.0, segs=8)
        mark_faces(0)
        if is_poplar:
            add_bm_ico(bm, 1.3, 1.2, 2.6, 5.4, subdiv=2)
        else:
            add_bm_ico(bm, 3.0, 2.8, 2.0, 6.4, subdiv=2)
            add_bm_ico(bm, 1.9, 1.8, 1.5, 7.2, subdiv=1, off=(1.2, -0.8, 0.0))
            add_bm_ico(bm, 1.8, 1.7, 1.4, 6.9, subdiv=1, off=(-1.1, 0.9, 0.0))
        mark_faces(1)
        me = finalize_bm(def_name, bm, [MAT_BARK_TEAK, MAT_LEAF_TEAK])

    MESH_CACHE[def_name] = me
    return me


def build_small_plant_mesh(def_name):
    key = "sp_" + def_name
    if key in MESH_CACHE:
        return MESH_CACHE[key]
    bm = bmesh.new()
    if def_name == "Plant_Alocasia":
        for k in range(5):
            ang = (k / 5.0) * math.tau
            add_bm_box(bm, 0.65, 0.36, 0.05, loc=(math.cos(ang) * 0.28, math.sin(ang) * 0.28, 0.65),
                       rot=(0.0, math.radians(-38), ang))
        me = finalize_bm(key, bm, [MAT_LEAF_ALOCASIA])
    elif def_name == "Plant_Fern":
        for k in range(6):
            ang = (k / 6.0) * math.tau
            add_bm_box(bm, 0.60, 0.16, 0.04, loc=(math.cos(ang) * 0.26, math.sin(ang) * 0.26, 0.26),
                       rot=(0.0, math.radians(-22), ang))
        me = finalize_bm(key, bm, [MAT_LEAF_FERN])
    elif def_name == "Plant_SwampReed":
        for k in range(5):
            ang = (k / 5.0) * math.tau
            add_bm_cyl(bm, 0.035, 0.01, 1.05, 0.0, segs=4, off=(math.cos(ang) * 0.12, math.sin(ang) * 0.12, 0.0),
                       tilt=(math.sin(ang) * 0.15, -math.cos(ang) * 0.15, 0.0))
        me = finalize_bm(key, bm, [MAT_LEAF_REED])
    elif def_name == "Plant_Moss":
        add_bm_ico(bm, 0.36, 0.32, 0.09, 0.05, subdiv=1)
        me = finalize_bm(key, bm, [MAT_MOSS])
    elif def_name == "Plant_Dandelion":
        add_bm_ico(bm, 0.14, 0.14, 0.16, 0.14, subdiv=1)
        me = finalize_bm(key, bm, [MAT_LEAF_FLOWER])
    elif def_name in ("Plant_Grass", "Plant_TallGrass"):
        h = 0.72 if def_name == "Plant_TallGrass" else 0.32
        add_bm_cyl(bm, 0.34, 0.08, h, 0.0, segs=5)
        me = finalize_bm(key, bm, [MAT_LEAF_GRASS])
    else:
        # Bush, Chokevine, Brambles, Berry, Healroot
        mat = MAT_LEAF_VINE if def_name == "Plant_Chokevine" else MAT_LEAF_BUSH
        add_bm_ico(bm, 0.56, 0.52, 0.44, 0.40, subdiv=1)
        add_bm_ico(bm, 0.36, 0.34, 0.32, 0.55, subdiv=1, off=(0.22, -0.16, 0.0))
        me = finalize_bm(key, bm, [mat])
    MESH_CACHE[key] = me
    return me


def build_prop_mesh(group, kind):
    key = f"pr_{group}_{'lichen' if 'Lichen' in kind else ('brom' if 'Bromeliad' in kind or 'Orchid' in kind else 'def')}"
    if key in MESH_CACHE:
        return MESH_CACHE[key]
    bm = bmesh.new()
    if group == "buttress_root":
        # Flared plank root wedge: unit 1x1x1 bottom-centred
        add_bm_box(bm, 0.35, 1.0, 0.75, loc=(0.0, 0.0, 0.375), rot=(math.radians(-18), 0.0, 0.0))
        me = finalize_bm(key, bm, [MAT_BARK_KAPOK])
    elif group == "mangrove_root":
        add_bm_cyl(bm, 0.14, 0.09, 1.0, 0.0, segs=6, tilt=(0.35, 0.0, 0.0))
        me = finalize_bm(key, bm, [MAT_BARK_MANGROVE])
    elif group == "fallen_log":
        # Horizontal cylinder along X, bottom at z=0
        mat = Matrix.Translation((0.0, 0.0, 0.5)) @ Euler((0.0, math.pi * 0.5, 0.0)).to_matrix().to_4x4()
        bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=10, radius1=0.5, radius2=0.42, depth=1.0, matrix=mat)
        me = finalize_bm(key, bm, [MAT_BARK_LOG])
    elif group == "tree_stump":
        add_bm_cyl(bm, 0.52, 0.38, 1.0, 0.0, segs=9)
        me = finalize_bm(key, bm, [MAT_BARK_LOG])
    elif group == "deadfall_branch":
        mat = Matrix.Translation((0.0, 0.0, 0.5)) @ Euler((0.0, math.pi * 0.5, 0.0)).to_matrix().to_4x4()
        bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=6, radius1=0.45, radius2=0.25, depth=1.0, matrix=mat)
        me = finalize_bm(key, bm, [MAT_BARK_TEAK])
    elif group == "liana_vine":
        add_bm_cyl(bm, 0.38, 0.32, 1.0, 0.0, segs=6)
        me = finalize_bm(key, bm, [MAT_LEAF_VINE])
    elif group == "epiphyte":
        add_bm_ico(bm, 0.5, 0.5, 0.45, 0.45, subdiv=1)
        mat = MAT_BROMELIAD if ("Bromeliad" in kind or "Orchid" in kind) else MAT_EPIPHYTE
        me = finalize_bm(key, bm, [mat])
    elif group == "bracket_fungi":
        if "Lichen" in kind:
            add_bm_cyl(bm, 0.35, 0.15, 1.0, 0.0, segs=6)
            me = finalize_bm(key, bm, [MAT_LICHEN])
        else:
            add_bm_cyl(bm, 0.5, 0.45, 0.35, 0.15, segs=8)
            add_bm_cyl(bm, 0.4, 0.35, 0.30, 0.55, segs=8, off=(0.12, 0.08, 0.0))
            me = finalize_bm(key, bm, [MAT_FUNGI])
    elif group == "trunk_moss":
        add_bm_ico(bm, 0.5, 0.5, 0.45, 0.42, subdiv=1)
        me = finalize_bm(key, bm, [MAT_MOSS])
    elif group == "leaf_litter_decal":
        add_bm_cyl(bm, 0.5, 0.5, 0.5, 0.25, segs=8)
        me = finalize_bm(key, bm, [MAT_LITTER])
    elif group == "understory_accent":
        add_bm_ico(bm, 0.5, 0.5, 0.48, 0.45, subdiv=1)
        me = finalize_bm(key, bm, [MAT_LEAF_FERN])
    elif group == "canopy_rock":
        add_bm_ico(bm, 0.52, 0.48, 0.48, 0.46, subdiv=1)
        me = finalize_bm(key, bm, [MAT_ROCK_MOSSY], smooth=False)
    elif group == "bamboo_debris":
        mat = Matrix.Translation((0.0, 0.0, 0.5)) @ Euler((0.0, math.pi * 0.5, 0.0)).to_matrix().to_4x4()
        bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=6, radius1=0.45, radius2=0.40, depth=1.0, matrix=mat)
        me = finalize_bm(key, bm, [MAT_BARK_BAMBOO])
    else:
        # coastal_drift
        add_bm_box(bm, 1.0, 0.45, 0.45, loc=(0.0, 0.0, 0.25))
        me = finalize_bm(key, bm, [MAT_DRIFTWOOD])
    MESH_CACHE[key] = me
    return me


# =============================================================================
# Spawn Instances (fast direct collection linking)
# =============================================================================
plants = data["plants"]
props = data["props"]

# For wide aerial/3/4 views, thin out tiny ground grass tufts slightly if > 12,000 so Cycles renders fast
is_closeup = (CFG["view"] == "closeup")
plant_count = 0
for idx, p in enumerate(plants):
    layer = p["layer"]
    if not is_closeup and layer == "Ground" and (idx % 3 != 0):
        continue
    is_tree_like = (p["tree"] == 1 or p["def"] == "Plant_TreeFern")
    if is_tree_like:
        me = build_tree_mesh(p["def"])
        ob = bpy.data.objects.new(p["def"], me)
        ob.location = (p["x"], p["y"], p["z"])
        ob.rotation_euler = (math.radians(p["lean"]), 0.0, math.radians(p["yaw"]))
        # Scale relative to nominal mesh height
        nom_h = 17.3 if p["def"] == "Plant_TreeKapok" else (
            5.6 if p["def"] == "Plant_TreePalm" else (
                9.2 if p["def"] == "Plant_TreePine" else (
                    5.8 if p["def"] == "Plant_Bamboo" else (
                        3.0 if p["def"] == "Plant_TreeFern" else 8.2))))
        actual_h = max(1.2, p["th"] + p["ch"])
        sc = actual_h / nom_h
        ob.scale = (sc, sc, sc)
    else:
        me = build_small_plant_mesh(p["def"])
        ob = bpy.data.objects.new(p["def"], me)
        ob.location = (p["x"], p["y"], p["z"])
        ob.rotation_euler = (math.radians(p["lean"]), 0.0, math.radians(p["yaw"]))
        sc = max(0.35, 0.4 + 0.7 * p["g"])
        ob.scale = (sc, sc, sc)
    scene.collection.objects.link(ob)
    plant_count += 1

prop_count = 0
for idx, pr in enumerate(props):
    grp = pr["group"]
    if not is_closeup and grp in ("leaf_litter_decal", "deadfall_branch") and (idx % 2 != 0):
        continue
    me = build_prop_mesh(grp, pr["kind"])
    ob = bpy.data.objects.new(pr["kind"], me)
    lift = 0.018 if grp == "leaf_litter_decal" else 0.0
    ob.location = (pr["x"], pr["y"], pr["z"] + lift)
    ob.rotation_euler = (math.radians(pr["lean"]), 0.0, math.radians(pr["yaw"]))
    ob.scale = (max(0.06, pr["sx"]), max(0.06, pr["sy"]), max(0.03, pr["sz"]))
    scene.collection.objects.link(ob)
    prop_count += 1

print(f"Scene built: {W}x{H}m, {plant_count} plants, {prop_count} props, {len(data['gaps'])} gaps")

# =============================================================================
# Lighting (Southern Tropics: sun in the North +Y!)
# =============================================================================
world = bpy.data.worlds.new("TropicalSky")
scene.world = world
nt = world.node_tree
sky = nt.nodes.new("ShaderNodeTexSky")
try:
    sky.sun_elevation = math.radians(42)
    sky.sun_rotation = math.radians(25)  # North-northeast sunny
    sky.air_density = 1.3
    sky.aerosol_density = 2.2
except AttributeError:
    pass
nt.links.new(sky.outputs["Color"], nt.nodes["Background"].inputs["Color"])
nt.nodes["Background"].inputs["Strength"].default_value = 0.45

sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
sun.data.energy = 3.6
sun.data.angle = math.radians(1.6)
sun.rotation_euler = Euler((math.radians(48), 0.0, math.radians(205)))
scene.collection.objects.link(sun)

# =============================================================================
# Camera Placement
# =============================================================================
cx, cy = W * 0.5, H * 0.5
mid_z = elev[(H // 2) * W + (W // 2)]
span = max(W, H)
cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam"))
scene.collection.objects.link(cam)
scene.camera = cam

view = CFG["view"]
if view == "top":
    eye = Vector((cx, cy - 0.1, mid_z + span * 1.18))
    look = Vector((cx, cy, mid_z))
    cam.data.lens = 36
elif view == "closeup":
    # Focus on the first treefall gap if present, else center forest floor
    if data["gaps"]:
        g = data["gaps"][0]
        gx, gy, gz = g["x"], g["y"], g["z"]
    else:
        gx, gy, gz = cx, cy, mid_z
    eye = Vector((gx - 11.5, gy - 11.5, gz + 5.2))
    look = Vector((gx, gy, gz + 1.4))
    cam.data.lens = 30
elif view == "ridge":
    # 3/4 view from east-northeast looking across both sunny north-facing pine ridge & shady south cloud-forest
    eye = Vector((cx + span * 0.65, cy + span * 0.55, mid_z + span * 0.42))
    look = Vector((cx - span * 0.05, cy - span * 0.05, mid_z + 2.5))
    cam.data.lens = 34
else:
    # 3/4 view looking from south-southwest toward north-northeast
    eye = Vector((cx - span * 0.58, cy - span * 0.72, mid_z + span * 0.44))
    look = Vector((cx, cy + span * 0.04, mid_z + 3.0))
    cam.data.lens = 34

cam.location = eye
cam.rotation_euler = (look - eye).to_track_quat("-Z", "Y").to_euler()
cam.data.clip_end = 2000.0

# =============================================================================
# Render Settings (1024 px, Cycles CPU 32 samples denoised, JPEG output)
# =============================================================================
sz = CFG["size"]
scene.render.resolution_x = sz
scene.render.resolution_y = sz if view == "top" else int(sz * 0.75)
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = CFG["samples"]
scene.cycles.use_denoising = True
scene.cycles.max_bounces = 4
scene.cycles.diffuse_bounces = 2
scene.cycles.glossy_bounces = 2
scene.cycles.transparent_max_bounces = 2
scene.view_settings.view_transform = "AgX"
scene.view_settings.exposure = -2.15
scene.render.image_settings.file_format = "JPEG"
scene.render.image_settings.quality = 92
scene.render.filepath = os.path.abspath(CFG["output"])
bpy.ops.render.render(write_still=True)
print("Wrote", CFG["output"])
