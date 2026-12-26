"""Blender (Cycles) street preview for shop fronts, signs and street paint (docs/design/shop-fronts.md).

    blender -b -P tools/signs/blender_street.py -- dressing.json BAKE_DIR SCANS_DIR OUT.png
            [--night|--day] [--shot lane|side|close] [--samples N] [--res WxH] [--hdri FILE]

dressing.json is `simrun --shopfronts` output with world-placed frontages (tools/signs/street_preview.py makes it);
BAKE_DIR is tools/signs/bake.py output; SCANS_DIR holds free Poly Haven scans as <id>/diff.jpg, nor.jpg, rough.jpg.
Builds simple shophouse blocks round the frontages (walls, windows, floor bands, AC units, shop interiors), the
fronts (shutters, glass, stalls, grilles, curtains, boards), awnings, every sign and every paint decal, a wet street
and overhead cables, then renders an eye-level shot. Everything textured with real scans; nothing is a flat block.
"""
import json
import math
import os
import random
import sys

import bpy
import bmesh
from mathutils import Euler, Matrix, Vector

argv = sys.argv[sys.argv.index("--") + 1:]
DRESS, BAKE, SCANS, OUT = argv[:4]
NIGHT = "--day" not in argv
SHOT = argv[argv.index("--shot") + 1] if "--shot" in argv else "lane"
SAMPLES = int(argv[argv.index("--samples") + 1]) if "--samples" in argv else 96
RES = argv[argv.index("--res") + 1] if "--res" in argv else "1600x900"
HDRI = argv[argv.index("--hdri") + 1] if "--hdri" in argv else ""
RW, RH = (int(v) for v in RES.split("x"))

data = json.load(open(DRESS))
bake = json.load(open(os.path.join(BAKE, "bake.json")))
SIGN_TEX = {(s["frontage"], s["index"]): s for s in bake["signs"]}
PAINT_TEX = {(p["frontage"], p["index"]): p for p in bake["paint"]}

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
COL = scene.collection


def safe(fid):
    return "".join(c if c.isalnum() else "_" for c in fid)


def hex_lin(h, default=(0.5, 0.5, 0.5)):
    if not h or len(h) != 7:
        return default + (1.0,)
    c = [int(h[i:i + 2], 16) / 255.0 for i in (1, 3, 5)]
    return tuple(((v + 0.055) / 1.055) ** 2.4 if v > 0.04045 else v / 12.92 for v in c) + (1.0,)


# --- meshes -----------------------------------------------------------------------------------------------------------

def mesh_obj(name, verts, faces, uvs=None, parent=None, mat=None):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    if uvs:
        uv = me.uv_layers.new()
        for poly in me.polygons:
            for li in poly.loop_indices:
                vi = me.loops[li].vertex_index
                uv.data[li].uv = uvs[vi]
    me.update()
    ob = bpy.data.objects.new(name, me)
    COL.objects.link(ob)
    if parent:
        ob.parent = parent
    if mat:
        ob.data.materials.append(mat)
    return ob


def box(name, x0, x1, y0, y1, z0, z1, parent=None, mat=None):
    v = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    f = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    return mesh_obj(name, v, f, parent=parent, mat=mat)


def quad(name, corners, parent=None, mat=None, flip_u=False):
    """A quad with 0..1 UVs; corners in order bottom-left, bottom-right, top-right, top-left (seen from the front)."""
    uvs = [(0, 0), (1, 0), (1, 1), (0, 1)]
    if flip_u:
        uvs = [(1, 0), (0, 0), (0, 1), (1, 1)]
    return mesh_obj(name, corners, [(0, 1, 2, 3)], uvs=uvs, parent=parent, mat=mat)


def front_quad(name, x, y, z, w, h, parent=None, mat=None, yaw=0.0, flip_u=False):
    """A w x h quad centred at (x, y, z), facing -Y (towards the street) before `yaw` (degrees, about its centre)."""
    c = math.cos(math.radians(yaw))
    s = math.sin(math.radians(yaw))

    def p(dx, dz):
        return (x + dx * c, y + dx * s, z + dz)
    return quad(name, [p(-w / 2, -h / 2), p(w / 2, -h / 2), p(w / 2, h / 2), p(-w / 2, h / 2)], parent, mat, flip_u)


# --- materials ----------------------------------------------------------------------------------------------------------

_mats = {}


def scan_material(scan_id, tile=2.0, tint=None, rough_mul=1.0, wet=0.0, key=None):
    """A Principled material from a Poly Haven scan, box-projected in object space (metres), optional tint."""
    key = key or (scan_id, tile, tint, rough_mul, wet)
    if key in _mats:
        return _mats[key]
    m = bpy.data.materials.new(f"scan_{scan_id}_{len(_mats)}")
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (1 / tile, 1 / tile, 1 / tile)
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
    folder = os.path.join(SCANS, scan_id)

    def img(name, colour):
        path = os.path.join(folder, name)
        if not os.path.exists(path):
            return None
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(path, check_existing=True)
        n.image.colorspace_settings.name = "sRGB" if colour else "Non-Color"
        n.projection = "BOX"
        n.projection_blend = 0.2
        nt.links.new(mp.outputs["Vector"], n.inputs["Vector"])
        return n
    d = img("diff.jpg", True)
    if d:
        out = d.outputs["Color"]
        if tint:
            mix = nt.nodes.new("ShaderNodeMix")
            mix.data_type = "RGBA"
            mix.blend_type = "MULTIPLY"
            mix.inputs["Factor"].default_value = 0.85
            nt.links.new(out, mix.inputs[6])
            mix.inputs[7].default_value = tint
            out = mix.outputs[2]
        if wet > 0:
            dark = nt.nodes.new("ShaderNodeMix")
            dark.data_type = "RGBA"
            dark.blend_type = "MULTIPLY"
            dark.inputs["Factor"].default_value = wet * 0.5
            nt.links.new(out, dark.inputs[6])
            dark.inputs[7].default_value = (0.45, 0.45, 0.45, 1)
            out = dark.outputs[2]
        nt.links.new(out, bsdf.inputs["Base Color"])
    r = img("rough.jpg", False)
    if r:
        mth = nt.nodes.new("ShaderNodeMath")
        mth.operation = "MULTIPLY"
        mth.inputs[1].default_value = rough_mul * (1 - 0.75 * wet)
        nt.links.new(r.outputs["Color"], mth.inputs[0])
        nt.links.new(mth.outputs[0], bsdf.inputs["Roughness"])
    n = img("nor.jpg", False)
    if n:
        nm = nt.nodes.new("ShaderNodeNormalMap")
        nm.inputs["Strength"].default_value = 0.8
        nt.links.new(n.outputs["Color"], nm.inputs["Color"])
        nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    _mats[key] = m
    return m


def flat_material(name, colour, rough=0.6, metal=0.0, emit=None, strength=0.0, transmission=0.0, alpha=1.0):
    key = ("flat", name, colour, rough, metal, emit, strength, transmission, alpha)
    if key in _mats:
        return _mats[key]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = colour
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if transmission:
        b.inputs["Transmission Weight"].default_value = transmission
        b.inputs["IOR"].default_value = 1.45
    if emit:
        b.inputs["Emission Color"].default_value = emit
        b.inputs["Emission Strength"].default_value = strength
    if alpha < 1:
        b.inputs["Alpha"].default_value = alpha
    _mats[key] = m
    return m


def image_material(name, colour_png, emis_png=None, emit_colour=(1, 1, 1, 1), strength=0.0, rough=0.5, metal=0.0,
                   bump=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    t = nt.nodes.new("ShaderNodeTexImage")
    t.image = bpy.data.images.load(colour_png, check_existing=True)
    t.interpolation = "Cubic"
    nt.links.new(t.outputs["Color"], b.inputs["Base Color"])
    nt.links.new(t.outputs["Alpha"], b.inputs["Alpha"])
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if bump:
        bp = nt.nodes.new("ShaderNodeBump")
        bp.inputs["Strength"].default_value = bump
        bp.inputs["Distance"].default_value = 0.002
        nt.links.new(t.outputs["Alpha"], bp.inputs["Height"])
        nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])
    if strength > 0:
        if emis_png:
            e = nt.nodes.new("ShaderNodeTexImage")
            e.image = bpy.data.images.load(emis_png, check_existing=True)
            e.image.colorspace_settings.name = "Non-Color"
            mul = nt.nodes.new("ShaderNodeMix")
            mul.data_type = "RGBA"
            mul.blend_type = "MULTIPLY"
            mul.inputs["Factor"].default_value = 1.0
            nt.links.new(e.outputs["Color"], mul.inputs[6])
            nt.links.new(t.outputs["Color"], mul.inputs[7])
            nt.links.new(mul.outputs[2], b.inputs["Emission Color"])
        else:
            nt.links.new(t.outputs["Color"], b.inputs["Emission Color"])
        b.inputs["Emission Strength"].default_value = strength
    return m


# --- scene ------------------------------------------------------------------------------------------------------------

WALLS = ["painted_plaster_wall", "peeling_painted_wall", "blue_plaster_weathered", "damaged_plaster", "grey_plaster_02",
         "concrete_wall_004", "concrete_wall_008", "cracked_concrete_wall", "painted_worn_brick", "painted_brick",
         "painted_concrete_02", "patterned_clay_plaster"]
WALL_TINTS = [(1, 1, 1, 1), (0.98, 0.9, 0.78, 1), (0.85, 0.92, 0.95, 1), (0.95, 0.85, 0.8, 1), (0.88, 0.95, 0.86, 1),
              (0.92, 0.88, 0.95, 1), (1, 0.95, 0.85, 1), (0.8, 0.8, 0.8, 1)]
GOODS = [(0.85, 0.35, 0.1, 1), (0.9, 0.75, 0.15, 1), (0.25, 0.55, 0.2, 1), (0.8, 0.15, 0.15, 1), (0.55, 0.35, 0.2, 1),
         (0.9, 0.9, 0.85, 1), (0.2, 0.35, 0.6, 1)]
STOREY = 3.1
OPEN_TOP = 2.75

glass = flat_material("glass", (0.05, 0.07, 0.08, 1), rough=0.04, transmission=0.0, metal=0.0)
dark_glass = flat_material("darkglass", (0.02, 0.025, 0.03, 1), rough=0.05)
frame_mat = flat_material("frame", (0.08, 0.08, 0.085, 1), rough=0.4, metal=0.8)
steel = scan_material("metal_plate", 1.0)
wood = scan_material("wood_planks_grey", 1.5)
interior_warm = flat_material("interior", (0.8, 0.7, 0.55, 1), rough=0.8, emit=(1.0, 0.78, 0.5, 1), strength=2.0 if NIGHT else 0.6)
interior_dark = flat_material("interior_dark", (0.06, 0.05, 0.045, 1), rough=0.9)
win_lit = flat_material("win_lit", (0.05, 0.04, 0.03, 1), rough=0.1, emit=(1.0, 0.58, 0.28, 1), strength=0.22)
win_cool = flat_material("win_cool", (0.03, 0.04, 0.05, 1), rough=0.1, emit=(0.55, 0.75, 1.0, 1), strength=0.16)
ac_mat = scan_material("rusty_painted_metal", 0.8, tint=(0.9, 0.9, 0.88, 1))
cable_mat = flat_material("cable", (0.01, 0.01, 0.01, 1), rough=0.5)


def frontage_root(f):
    e = bpy.data.objects.new("F_" + f["id"], None)
    COL.objects.link(e)
    e.location = (f["x"], f["y"], f["z"])
    e.rotation_euler = (0, 0, math.radians(f["yawDeg"]))
    return e


def build_building(f, root, rnd):
    W, G, S = f["widthM"], max(2.8, f["groundStoreyM"]), f["storeys"]
    H = G + STOREY * (S - 1)
    wall = scan_material(rnd.choice(WALLS), 2.5, tint=rnd.choice(WALL_TINTS))
    # The block behind the facade, the upper facade and a parapet.
    shop = f["trade"] != ""
    # Shops keep their ground storey open to a 3.6 m deep room; the block sits above and behind it.
    box("body", 0, W, 0.02, 12, G if shop else 0, H + 0.6, root, wall)
    if shop:
        box("bodyback", 0, W, 3.6, 12, 0, G, root, wall)
    pier = min(0.45, W * 0.12) if shop else 0.0
    if shop:
        # Piers and the fascia band frame the shop opening; the fascia takes the shop's colour.
        box("pierL", 0, pier, -0.02, 3.6, 0, G, root, wall)
        box("pierR", W - pier, W, -0.02, 3.6, 0, G, root, wall)
        box("upperfloor", 0, W, 0.02, 3.6, OPEN_TOP, G, root, wall)
        fascia_tint = hex_lin(f["colours"][0]) if f["colours"] else (0.5, 0.5, 0.5, 1)
        fascia = scan_material("painted_concrete_02", 1.5, tint=fascia_tint)
        box("fascia", 0, W, -0.04, 0.2, OPEN_TOP, G, root, fascia)
    else:
        box("wallG", 0, W, -0.02, 0.2, 0, G, root, wall)
    # Floor bands, windows, sills and AC units on the upper storeys.
    band = scan_material("concrete_wall_004", 1.5, tint=(0.8, 0.8, 0.78, 1))
    for k in range(S):
        z = G + STOREY * k
        box(f"band{k}", -0.02, W + 0.02, -0.1, 0.02, z - 0.12, z + 0.06, root, band)
        if k == S - 1:
            break
        nwin = max(1, int(W / 2.3))
        pitch = W / nwin
        for i in range(nwin):
            cx = pitch * (i + 0.5)
            ww, wh = min(1.3, pitch * 0.62), 1.45
            z0 = z + 0.85
            box(f"win{k}_{i}", cx - ww / 2 - 0.06, cx + ww / 2 + 0.06, -0.05, 0.05, z0 - 0.06, z0 + wh + 0.06, root, frame_mat)
            lit = NIGHT and rnd.random() < 0.38
            m = (win_cool if rnd.random() < 0.25 else win_lit) if lit else dark_glass
            front_quad(f"pane{k}_{i}", cx, -0.055, z0 + wh / 2, ww, wh, root, m)
            if lit and rnd.random() < 0.5:  # a blind or curtain half down
                front_quad(f"blind{k}_{i}", cx, -0.06, z0 + wh * 0.8, ww, wh * 0.4, root,
                           flat_material("blind", rnd.choice(GOODS), rough=0.9))
            box(f"sill{k}_{i}", cx - ww / 2 - 0.1, cx + ww / 2 + 0.1, -0.16, 0.0, z0 - 0.1, z0 - 0.04, root, band)
            if rnd.random() < 0.35:
                side = 1 if rnd.random() < 0.5 else -1
                ax = cx + side * (ww / 2 + 0.45)
                if 0.4 < ax < W - 0.4:
                    box(f"ac{k}_{i}", ax - 0.4, ax + 0.4, -0.38, 0.0, z0 + 0.1, z0 + 0.65, root, ac_mat)
                    front_quad(f"acg{k}_{i}", ax + 0.1, -0.385, z0 + 0.38, 0.42, 0.42, root,
                               scan_material("rusty_metal_grid", 0.3))
    return pier, G, H


def build_front(f, root, pier, G, rnd):
    W = f["widthM"]
    x0, x1 = pier, W - pier
    ow = x1 - x0
    front, open_, shutter = f["front"], f["open"], f["shutter"]
    mat_id = f["frontMaterial"] or "painted_metal_shutter"
    # The shop's inside: a lit room when open.
    room = interior_warm if open_ else interior_dark
    box("room_back", x0, x1, 3.5, 3.6, 0, OPEN_TOP, root, room)
    box("room_floor", x0, x1, 0.15, 3.6, -0.01, 0.0, root, scan_material("dirty_tiles", 1.0))
    box("room_ceiling", x0, x1, 0.15, 3.6, OPEN_TOP - 0.02, OPEN_TOP, root, room)
    if open_:
        light = bpy.data.lights.new("shoplight", "AREA")
        light.size = max(0.5, ow * 0.6)
        light.energy = 120 if NIGHT else 40
        light.color = (1.0, 0.82, 0.6)
        lo = bpy.data.objects.new("shoplight", light)
        COL.objects.link(lo)
        lo.parent = root
        lo.location = (W / 2, 1.2, OPEN_TOP - 0.1)
    # Shelves of goods in view.
    for i in range(int(ow / 0.9)):
        gx = x0 + 0.45 + i * 0.9
        box(f"shelf{i}", gx - 0.4, gx + 0.4, 2.9, 3.4, 0, 1.9, root, wood)
        for j in range(3):
            box(f"goods{i}_{j}", gx - 0.35, gx + 0.35, 2.95, 3.3, 0.35 + j * 0.6, 0.35 + j * 0.6 + rnd.uniform(0.15, 0.35), root,
                flat_material("goods", rnd.choice(GOODS), rough=0.7))
    y_front = 0.12
    if front in ("Vitrine", "StoneArcade", "FoldingTimber"):
        box("riser", x0, x1, y_front, y_front + 0.1, 0, 0.45, root, steel if front == "Vitrine" else wood)
        front_quad("glass", (x0 + x1) / 2, y_front, (0.45 + OPEN_TOP) / 2, ow, OPEN_TOP - 0.45, root, glass)
        nm = max(1, int(ow / 1.4))
        for i in range(nm + 1):
            mx = x0 + ow * i / nm
            box(f"mull{i}", mx - 0.03, mx + 0.03, y_front - 0.03, y_front + 0.03, 0, OPEN_TOP, root,
                wood if front == "FoldingTimber" else frame_mat)
        box("transom", x0, x1, y_front - 0.03, y_front + 0.03, OPEN_TOP - 0.45, OPEN_TOP - 0.4, root, frame_mat)
    if front in ("OpenStall", "CounterHatch"):
        cm = scan_material(mat_id, 1.2)
        box("counter", x0 + 0.1, x1 - 0.1, -0.55, 0.0, 0, 0.95, root, cm)
        box("countertop", x0 + 0.05, x1 - 0.05, -0.6, 0.02, 0.95, 1.0, root, steel)
        if front == "CounterHatch":
            box("hatchwall", x0, x1, y_front, y_front + 0.1, 0, 0.95, root, cm)
        if open_:
            for i in range(int((ow - 0.3) / 0.45)):
                gx = x0 + 0.3 + i * 0.45
                box(f"crate{i}", gx - 0.2, gx + 0.2, -0.5, -0.1, 1.0, 1.18, root, wood)
                box(f"fruit{i}", gx - 0.17, gx + 0.17, -0.47, -0.13, 1.12, 1.24, root,
                    flat_material("fruit", rnd.choice(GOODS), rough=0.45))
    if front == "CurtainDoorway":
        cmat = flat_material("curtain", hex_lin(f["colours"][3] if f["colours"] else "#884422"), rough=0.85)
        n = int(ow / 0.12)
        for i in range(n):
            if open_ and abs(i - n / 2) < n * 0.18:
                continue
            cx = x0 + (i + 0.5) * ow / n
            front_quad(f"strip{i}", cx, y_front + 0.02 * (i % 2), OPEN_TOP / 2 + 0.1, ow / n * 0.95, OPEN_TOP - 0.25, root, cmat)
    if front == "GrilleGate" and not open_:
        g = scan_material("rusty_metal_grid", 0.6)
        front_quad("grille", (x0 + x1) / 2, y_front - 0.05, OPEN_TOP / 2, ow, OPEN_TOP, root, g)
    if front == "BoardedUp":
        front_quad("boards", (x0 + x1) / 2, y_front, OPEN_TOP / 2, ow, OPEN_TOP, root, scan_material(mat_id, 1.4))
    # Roller shutters come down from the roll box under the fascia.
    if front in ("RollerShutter", "GarageBay", "OpenStall", "CounterHatch", "CurtainDoorway", "Vitrine") and shutter > 0.02:
        smat = scan_material("painted_metal_shutter" if front not in ("RollerShutter", "GarageBay") else mat_id, 1.6)
        sh = OPEN_TOP * shutter
        box("shutter", x0, x1, y_front - 0.02, y_front, OPEN_TOP - sh, OPEN_TOP, root, smat)
    if front in ("RollerShutter", "GarageBay"):
        box("rollbox", x0, x1, y_front - 0.2, y_front, OPEN_TOP - 0.25, OPEN_TOP, root, steel)
    return y_front


def build_awning(f, root):
    if not f["awning"] or f["awning"] == "None" or f["awningDropM"] <= 0:
        return
    W = f["widthM"]
    d, drop = f["awningDepthM"], f["awningDropM"]
    pier = min(0.45, W * 0.12)
    x0, x1 = pier - 0.1, W - pier + 0.1
    top, edge = OPEN_TOP, OPEN_TOP - drop
    am = f["awningMaterial"]
    col = hex_lin(f["awningColour"])
    if am == "glass":
        mat = flat_material("canopyglass", (0.6, 0.7, 0.75, 1), rough=0.05)
    elif am in ("fabric", "plastic") or am in ("denim_fabric", "fabric_pattern_05"):
        mat = bpy.data.materials.new("awning")
        mat.use_nodes = True
        nt = mat.node_tree
        b = nt.nodes["Principled BSDF"]
        b.inputs["Roughness"].default_value = 0.85 if am != "plastic" else 0.45
        b.inputs["Base Color"].default_value = col
        if f["awningStripe"]:
            # Stripes across the awning (along its UV u).
            tc = nt.nodes.new("ShaderNodeTexCoord")
            wave = nt.nodes.new("ShaderNodeTexWave")
            wave.wave_profile = "SAW"
            wave.inputs["Scale"].default_value = max(3, W * 1.6)
            wave.inputs["Distortion"].default_value = 0
            ramp = nt.nodes.new("ShaderNodeValToRGB")
            ramp.color_ramp.interpolation = "CONSTANT"
            ramp.color_ramp.elements[0].color = col
            ramp.color_ramp.elements[1].position = 0.5
            ramp.color_ramp.elements[1].color = hex_lin(f["awningStripe"])
            nt.links.new(tc.outputs["UV"], wave.inputs["Vector"])
            nt.links.new(wave.outputs["Fac"], ramp.inputs["Fac"])
            nt.links.new(ramp.outputs["Color"], b.inputs["Base Color"])
        if am != "plastic":
            b.inputs["Sheen Weight"].default_value = 0.3
        # Fabric weave bump from the scan.
        nimg = os.path.join(SCANS, "denim_fabric", "nor.jpg")
        if os.path.exists(nimg):
            tc2 = nt.nodes.new("ShaderNodeTexCoord")
            mp = nt.nodes.new("ShaderNodeMapping")
            mp.inputs["Scale"].default_value = (3, 3, 3)
            t = nt.nodes.new("ShaderNodeTexImage")
            t.image = bpy.data.images.load(nimg, check_existing=True)
            t.image.colorspace_settings.name = "Non-Color"
            t.projection = "BOX"
            nm = nt.nodes.new("ShaderNodeNormalMap")
            nm.inputs["Strength"].default_value = 0.5
            nt.links.new(tc2.outputs["Object"], mp.inputs["Vector"])
            nt.links.new(mp.outputs["Vector"], t.inputs["Vector"])
            nt.links.new(t.outputs["Color"], nm.inputs["Color"])
            nt.links.new(nm.outputs["Normal"], b.inputs["Normal"])
    else:
        mat = scan_material(am, 1.2, tint=(0.95, 0.95, 0.95, 1))
    quad("awning", [(x0, 0, top), (x1, 0, top), (x1, -d, edge), (x0, -d, edge)][::-1], root, mat)
    quad("awning_under", [(x0, 0, top - 0.01), (x1, 0, top - 0.01), (x1, -d, edge - 0.01), (x0, -d, edge - 0.01)], root, mat)
    if f["awning"] in ("FabricStriped", "FabricPlain", "Scalloped", "Canvas"):
        val = 0.25
        quad("valance", [(x0, -d, edge - val), (x1, -d, edge - val), (x1, -d, edge), (x0, -d, edge)], root, mat)
    # Frame arms.
    for x in (x0 + 0.05, x1 - 0.05):
        box("arm", x - 0.02, x + 0.02, -d, 0, edge - 0.02, edge + 0.02, root, frame_mat)


def build_sign(f, root, i, s):
    tex = SIGN_TEX.get((safe(f["id"]), i))
    if not tex:
        return
    lit = s["lit"]
    light = s["light"]
    strength = 0.0
    if lit:
        strength = {"neon": 14, "backlit": 2.2, "led": 9, "bulbs": 14, "halo": 3, "lantern": 3}.get(light, 0)
        if not NIGHT:
            strength *= 0.35
        if s["flicker"] > 0.7:
            strength *= 0.45
    x, z, out, w, h, d = s["x"], s["z"], s["out"], s["w"], s["h"], s["d"]
    if s["style"] == "PaperLanterns":
        glyphs = tex.get("glyphs", [])
        n = len(glyphs)
        pitch = 0.62
        x_start = x - pitch * (n - 1) / 2
        for gi, g in enumerate(glyphs):
            m = image_material("lantern", os.path.join(BAKE, g), None, strength=strength * 0.6, rough=0.8)
            bpy.ops.mesh.primitive_uv_sphere_add(segments=24, ring_count=12, radius=1.0)
            ob = bpy.context.active_object
            ob.scale = (w / 2, w / 2, h / 2)
            ob.rotation_euler = (0, 0, math.radians(-90))
            ob.location = (x_start + gi * pitch, -out, z)
            ob.parent = root
            ob.data.materials.append(m)
            bpy.ops.object.shade_smooth()
        # The cord they hang from.
        box("cord", x_start - 0.3, x_start + pitch * (n - 1) + 0.3, -out - 0.005, -out + 0.005, z + h / 2 + 0.05,
            z + h / 2 + 0.06, root, cable_mat)
        return
    cpath = os.path.join(BAKE, tex["colour"])
    epath = os.path.join(BAKE, tex["emission"]) if tex.get("emission") else None
    metal = 0.85 if s["style"] == "BrassPlaque" else 0.0
    rough = 0.3 if s["style"] in ("BrassPlaque", "FasciaLightbox", "BladeLightbox") else 0.6
    mat = image_material(f"sign_{s['style']}", cpath, epath, strength=strength, rough=rough, metal=metal,
                         bump=0.3 if s["background"] in ("palette", "paint", "scrap") else 0.0)
    yaw = s["yawDeg"]
    has_board = bool(s["bg"]) and s["background"] not in ("none",)
    if abs(yaw - 90) < 1:
        # Sticking out of the wall: a box with the face on both sides and a bracket to the wall.
        cx, cy = x, -out
        if has_board or s["style"] in ("BladeLightbox", "BladeEnamel"):
            box("signbox", cx - d / 2, cx + d / 2, cy - w / 2, cy + w / 2, z - h / 2, z + h / 2, root,
                frame_mat if light != "backlit" else flat_material("lightbox_side", (0.1, 0.1, 0.1, 1), 0.3, 0.6))
        # Face seen from +X (looking down the street one way) and from -X.
        # Seen from +X the viewer's right is +Y; seen from -X it is -Y. Both faces read the right way round.
        quad("signA", [(cx + d / 2 + 0.003, cy - w / 2, z - h / 2), (cx + d / 2 + 0.003, cy + w / 2, z - h / 2),
                       (cx + d / 2 + 0.003, cy + w / 2, z + h / 2), (cx + d / 2 + 0.003, cy - w / 2, z + h / 2)], root, mat)
        quad("signB", [(cx - d / 2 - 0.003, cy + w / 2, z - h / 2), (cx - d / 2 - 0.003, cy - w / 2, z - h / 2),
                       (cx - d / 2 - 0.003, cy - w / 2, z + h / 2), (cx - d / 2 - 0.003, cy + w / 2, z + h / 2)], root, mat)
        top = z + h / 2
        if s["mount"] == "hanging":
            box("arm", cx - 0.02, cx + 0.02, cy - w / 2 - 0.1, 0.0, top + 0.25, top + 0.29, root, frame_mat)
            for yy in (cy - w / 2 + 0.08, cy + w / 2 - 0.08):
                box("chain", cx - 0.008, cx + 0.008, yy - 0.008, yy + 0.008, top, top + 0.25, root, frame_mat)
        else:
            for zz in (z - h / 2 + 0.15, z + h / 2 - 0.15):
                box("bracket", cx - 0.015, cx + 0.015, cy + w / 2, 0.0, zz - 0.02, zz + 0.02, root, frame_mat)
    elif s["mount"] == "ground":
        # A-frame board on the pavement.
        lean = 0.18
        yy = -out
        quad("aframe", [(x - w / 2, yy - lean, 0), (x + w / 2, yy - lean, 0), (x + w / 2, yy, h), (x - w / 2, yy, h)], root, mat)
        quad("aframe_b", [(x + w / 2, yy + lean, 0), (x - w / 2, yy + lean, 0), (x - w / 2, yy, h), (x + w / 2, yy, h)], root, wood)
    else:
        y = -out - (d / 2 if has_board else 0) - 0.004
        if s["mount"] == "awning":
            # Printed on the valance.
            y = -out - 0.006
        if s["mount"] == "window":
            y = 0.12 - 0.004
        if has_board and d > 0.015:
            box("board", x - w / 2, x + w / 2, y + 0.004, -out + d / 2, z - h / 2, z + h / 2, root,
                frame_mat if light in ("backlit", "led", "bulbs") else wood)
        front_quad("sign", x, y, z, w, h, root, mat)
    if lit and light in ("backlit", "neon", "bulbs", "led") and NIGHT:
        # A coloured spill of light on the street and the wall.
        lt = bpy.data.lights.new("signspill", "POINT")
        lt.energy = 25 * (w * h) ** 0.5 * (0.5 if s["flicker"] > 0.7 else 1.0)
        lt.color = tuple(min(1.0, c * 1.4 + 0.15) for c in hex_lin(s["fg"] if light == "neon" else (s["bg"] or s["fg"]))[:3])
        lt.shadow_soft_size = 0.3
        lo = bpy.data.objects.new("signspill", lt)
        COL.objects.link(lo)
        lo.parent = root
        lo.location = (x, -out - 0.6, z)
    if lit and light == "spot":
        lt = bpy.data.lights.new("signspot", "SPOT")
        lt.energy = 60
        lt.color = (1, 0.85, 0.65)
        lt.spot_size = math.radians(70)
        lo = bpy.data.objects.new("signspot", lt)
        COL.objects.link(lo)
        lo.parent = root
        lo.location = (x, -out - 0.5, z + s["h"] / 2 + 0.4)
        lo.rotation_euler = (math.radians(-160), 0, 0)


def build_paint(f, root, i, p, y_front):
    tex = PAINT_TEX.get((safe(f["id"]), i))
    if not tex:
        return
    surf = p["surface"]
    y = -0.025 - 0.0015 * i
    if surf in ("shutter",):
        y = y_front - 0.025 - 0.0015 * i
    if surf == "glass":
        y = y_front - 0.006 - 0.0005 * i
    if surf == "pier":
        y = -0.025 - 0.0015 * i
    kind = p["kind"]
    rough = 0.85 if kind in ("PasteUp", "Notice", "Buff") else (0.35 if kind == "Stickers" else 0.55)
    mat = image_material("paint_" + kind, os.path.join(BAKE, tex["file"]), rough=rough,
                         bump=0.4 if kind in ("PasteUp", "Notice", "Stickers") else 0.1)
    ob = front_quad("paint_" + kind, p["x"], y, p["z"], p["w"], p["h"], root, mat)
    # Tilt about the decal's centre in the wall plane.
    if abs(p["rotDeg"]) > 0.1:
        me = ob.data
        cx, cz = p["x"], p["z"]
        a = math.radians(p["rotDeg"])
        for v in me.vertices:
            dx, dz = v.co.x - cx, v.co.z - cz
            v.co.x = cx + dx * math.cos(a) - dz * math.sin(a)
            v.co.z = cz + dx * math.sin(a) + dz * math.cos(a)


def build_street(xmin, xmax, half):
    """Pavements, kerbs and a wet carriageway between the two rows of facades (y = -half .. +half)."""
    pave_w = 2.2
    road = scan_material("asphalt_02", 3.0, wet=0.8 if NIGHT else 0.25, rough_mul=0.9)
    pave = scan_material("concrete_pavement_02", 2.0, wet=0.6 if NIGHT else 0.2)
    pave2 = scan_material("brick_pavement_02", 1.6, wet=0.6 if NIGHT else 0.2)
    kerb = scan_material("concrete_wall_004", 1.0, tint=(0.85, 0.85, 0.82, 1))
    box("road", xmin, xmax, -half + pave_w, half - pave_w, -0.2, 0.0, None, road)
    box("paveN", xmin, xmax, half - pave_w, half, -0.2, 0.15, None, pave)
    box("paveS", xmin, xmax, -half, -half + pave_w, -0.2, 0.15, None, pave2)
    box("kerbN", xmin, xmax, half - pave_w - 0.02, half - pave_w + 0.15, -0.2, 0.16, None, kerb)
    box("kerbS", xmin, xmax, -half + pave_w - 0.15, -half + pave_w + 0.02, -0.2, 0.16, None, kerb)
    # Puddles: a thin glossy dark layer in patches on the road.
    if NIGHT:
        pm = bpy.data.materials.new("puddles")
        pm.use_nodes = True
        nt = pm.node_tree
        b = nt.nodes["Principled BSDF"]
        b.inputs["Base Color"].default_value = (0.01, 0.012, 0.014, 1)
        b.inputs["Roughness"].default_value = 0.02
        noise = nt.nodes.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = 0.9
        noise.inputs["Detail"].default_value = 6
        ramp = nt.nodes.new("ShaderNodeValToRGB")
        ramp.color_ramp.elements[0].position = 0.63
        ramp.color_ramp.elements[1].position = 0.66
        tc = nt.nodes.new("ShaderNodeTexCoord")
        nt.links.new(tc.outputs["Object"], noise.inputs["Vector"])
        nt.links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
        fade = nt.nodes.new("ShaderNodeMath")
        fade.operation = "MULTIPLY"
        fade.inputs[1].default_value = 0.55
        nt.links.new(ramp.outputs["Color"], fade.inputs[0])
        nt.links.new(fade.outputs[0], b.inputs["Alpha"])
        box("puddles", xmin, xmax, -half + pave_w, half - pave_w, 0.0, 0.004, None, pm)


def build_cables(xmin, xmax, half, rnd):
    for _ in range(int((xmax - xmin) / 6)):
        x0 = rnd.uniform(xmin, xmax)
        x1 = x0 + rnd.uniform(-4, 4)
        z0, z1 = rnd.uniform(5.2, 9.5), rnd.uniform(5.2, 9.5)
        sag = rnd.uniform(0.4, 1.4)
        pts = []
        for k in range(13):
            t = k / 12
            pts.append((x0 + (x1 - x0) * t, -half + 2 * half * t, z0 + (z1 - z0) * t - sag * 4 * t * (1 - t)))
        cu = bpy.data.curves.new("cable", "CURVE")
        cu.dimensions = "3D"
        cu.bevel_depth = 0.012
        sp = cu.splines.new("POLY")
        sp.points.add(len(pts) - 1)
        for p, c in zip(sp.points, pts):
            p.co = (c[0], c[1], c[2], 1)
        ob = bpy.data.objects.new("cable", cu)
        ob.data.materials.append(cable_mat)
        COL.objects.link(ob)
    # Strings of plain lanterns across the lane, like the night market.
    if NIGHT:
        lantern_cols = [(1.0, 0.25, 0.1, 1), (1.0, 0.55, 0.25, 1), (0.9, 0.15, 0.08, 1)]
        for k in range(int((xmax - xmin) / 9)):
            x = xmin + 4 + k * 9 + rnd.uniform(-1.5, 1.5)
            z = rnd.uniform(5.0, 6.5)
            for j in range(9):
                t = (j + 0.5) / 9
                y = -half + 2 * half * t
                zz = z - 0.8 * 4 * t * (1 - t)
                bpy.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=8, radius=0.2, location=(x, y, zz))
                ob = bpy.context.active_object
                ob.scale = (1, 1, 1.25)
                col = rnd.choice(lantern_cols)
                ob.data.materials.append(flat_material("lantern_plain", col, 0.8, emit=col, strength=2.5))


def build_lamps(xmin, xmax, half):
    """Wall lamps every 12 m on both sides, warm sodium-coloured, like old city lanes."""
    lamp_glass = flat_material("lampglass", (1, 0.8, 0.5, 1), 0.3, emit=(1.0, 0.62, 0.3, 1), strength=25 if NIGHT else 0)
    for side, y in ((1, half), (-1, -half)):
        x = xmin + (6 if side > 0 else 12)
        while x < xmax:
            yy = y - side * 0.05
            box("lamparm", x - 0.03, x + 0.03, min(yy, yy - side * 0.7), max(yy, yy - side * 0.7), 4.6, 4.66, None, frame_mat)
            box("lamphead", x - 0.18, x + 0.18, min(yy - side * 0.5, yy - side * 0.85), max(yy - side * 0.5, yy - side * 0.85),
                4.42, 4.6, None, frame_mat)
            box("lampglass", x - 0.15, x + 0.15, min(yy - side * 0.53, yy - side * 0.82), max(yy - side * 0.53, yy - side * 0.82),
                4.38, 4.42, None, lamp_glass)
            if NIGHT:
                lt = bpy.data.lights.new("lamp", "POINT")
                lt.energy = 260
                lt.color = (1.0, 0.66, 0.36)
                lt.shadow_soft_size = 0.15
                lo = bpy.data.objects.new("lamp", lt)
                COL.objects.link(lo)
                lo.location = (x, yy - side * 0.68, 4.3)
            x += 12


def main():
    rnd = random.Random(7)
    xs = []
    half = 0
    for f in data["frontages"]:
        root = frontage_root(f)
        r2 = random.Random(f["id"])
        pier, G, H = build_building(f, root, r2)
        y_front = 0.12
        if f["trade"]:
            y_front = build_front(f, root, pier, G, r2)
            build_awning(f, root)
        for i, s in enumerate(f["signs"]):
            build_sign(f, root, i, s)
        for i, p in enumerate(f["paint"]):
            build_paint(f, root, i, p, y_front)
        xs += [f["x"], f["x"] + f["widthM"] * math.cos(math.radians(f["yawDeg"]))]
        half = max(half, abs(f["y"]))
    xmin, xmax = min(xs) - 2, max(xs) + 2
    build_street(xmin - 40, xmax + 40, half)
    build_cables(xmin, xmax, half, rnd)
    build_lamps(xmin, xmax, half)
    # Close the far ends with plain blocks so the lane does not open onto nothing.
    endwall = scan_material("concrete_wall_008", 3.0, tint=(0.8, 0.78, 0.75, 1))
    box("endE", xmax + 30, xmax + 32, -half - 10, half + 10, 0, 28, None, endwall)
    box("endW", xmin - 32, xmin - 30, -half - 10, half + 10, 0, 22, None, endwall)

    # World light.
    world = bpy.data.worlds.new("w")
    scene.world = world
    world.use_nodes = True
    nt = world.node_tree
    bg = nt.nodes["Background"]
    if HDRI and os.path.exists(HDRI):
        env = nt.nodes.new("ShaderNodeTexEnvironment")
        env.image = bpy.data.images.load(HDRI)
        nt.links.new(env.outputs["Color"], bg.inputs["Color"])
        bg.inputs["Strength"].default_value = 0.6 if NIGHT else 1.0
    else:
        bg.inputs["Color"].default_value = (0.02, 0.03, 0.06, 1) if NIGHT else (0.6, 0.7, 0.85, 1)
    if not NIGHT:
        sun = bpy.data.lights.new("sun", "SUN")
        sun.energy = 3.5
        sun.angle = math.radians(2)
        so = bpy.data.objects.new("sun", sun)
        COL.objects.link(so)
        so.rotation_euler = (math.radians(38), math.radians(10), math.radians(160))
    else:
        moon = bpy.data.lights.new("moon", "SUN")
        moon.energy = 0.05
        moon.color = (0.6, 0.7, 1.0)
        mo = bpy.data.objects.new("moon", moon)
        COL.objects.link(mo)
        mo.rotation_euler = (math.radians(50), 0, math.radians(30))

    cam = bpy.data.cameras.new("cam")
    co = bpy.data.objects.new("cam", cam)
    COL.objects.link(co)
    scene.camera = co
    mid = (xmin + xmax) / 2
    if SHOT == "lane":
        cam.lens = 24
        co.location = (xmin + 3, -0.6, 1.65)
        co.rotation_euler = Euler((math.radians(88), 0, math.radians(-90 + 6)), "XYZ")
    elif SHOT == "side":
        cam.lens = 28
        co.location = (mid - 8, -half + 2.6, 1.65)
        co.rotation_euler = Euler((math.radians(88), 0, math.radians(-90 + 58)), "XYZ")
    else:  # close: a few shops on the north side, square on
        cam.lens = 24
        co.location = (mid, -half + 1.6, 1.7)
        co.rotation_euler = Euler((math.radians(95), 0, 0), "XYZ")
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = SAMPLES
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 6
    scene.cycles.light_sampling_threshold = 0.01
    scene.render.resolution_x, scene.render.resolution_y = RW, RH
    scene.render.image_settings.file_format = "PNG"
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Medium High Contrast"
    scene.view_settings.exposure = 0.6 if NIGHT else 0.0
    scene.render.filepath = OUT
    bpy.ops.render.render(write_still=True)


main()
