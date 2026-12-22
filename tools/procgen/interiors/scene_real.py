"""Photo-real eye-level view inside a generated building (Blender 5.3 Cycles).

  CAM=x,y,eye,tx,ty,tz,lens blender -b --python scene_real.py -- <plan.json> <out.jpg> [spp] [width] [day|dusk]

Rooms, doors, windows, furniture, clutter, wear and lamps all come from colony::interiors' JSON; this file swaps in
scanned furniture and photo-scanned floors and walls. Pieces with no free scan (toilet, basin, fridge, counters) are
modelled here with bevelled edges. TOP=1 gives a roofless view from above. Preview only.
"""
import json
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "render"))
import assetlib as A

argv = sys.argv[sys.argv.index("--") + 1:]
SRC, OUT = argv[:2]
SPP = int(argv[2]) if len(argv) > 2 else 48
WIDTH = int(argv[3]) if len(argv) > 3 else 1280
TIME = argv[4] if len(argv) > 4 else "day"
TOP = os.environ.get("TOP") == "1"
P = json.load(open(SRC))
TEX = json.load(open(os.path.join(HERE, "data", "interior_textures.json")))
STATE = P["spec"]["state"]
LEVEL = int(os.environ.get("LEVEL", "0"))
ROWS = P["levels"][LEVEL]["rows"]
D, W = len(ROWS), len(ROWS[0])
H = 2.75
GAP = 0.375  # cell edge to plaster
WALLS = "#|WX "
A.reset()
R = random.Random(P["spec"]["seed"])


def cell(x, y):
    return ROWS[y][x] if 0 <= x < W and 0 <= y < D else " "


# ---- materials -------------------------------------------------------------------------------------------------
def scan_maps(layer):
    d = TEX["layers"][layer]
    if d["source"] == "polyhaven":
        return A.ph_tex_maps(d["id"]), d.get("tileMetres", 2.0)
    return A.maps_of(A.ms_dir(d["id"])), d.get("tileMetres", 2.0)


def surface(srf, wall):
    """Two scans blended by noise, tinted, with grime rising from the skirting (walls) or spread in patches (floors)."""
    key = json.dumps([srf["primaryLayer"], srf["secondaryLayer"], srf["tint"], wall])
    if key in A._mats:
        return A._mats[key]
    m = bpy.data.materials.new(srf["primaryLayer"])
    n = A.Nodes(m)
    pos = n.new("ShaderNodeNewGeometry").outputs["Position"]
    try:
        maps, tile = scan_maps(srf["primaryLayer"])
        assert "BaseColor" in maps
    except Exception as e:
        print("no scan", srf["primaryLayer"], repr(e), flush=True)
        maps, tile = scan_maps("wp_plaster_01" if wall else "fw_plank_01")
    uv = n.new("ShaderNodeUVMap").outputs[0]
    mp = n.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (1 / tile,) * 3
    n.link(uv, mp.inputs["Vector"])
    v = mp.outputs[0]
    col = n.tex(maps["BaseColor"], vec=v)
    if not wall:
        col = n.hsv(col, s=0.72, v=0.92)  # scans are lit cooler than a lamp-lit room
    if wall:
        t = srf["tint"]
        col = n.mix(0.55, col, n.mix(1.0, col, (min(1, t[0] * 1.05), min(1, t[1] * 1.05), min(1, t[2] * 1.05)), "MULTIPLY"))
    if srf["pool"].startswith("floor_carpet") or srf["primaryLayer"].startswith("fc_"):
        # carpet scans come in studio colours; people buy muted ones
        col = n.mix(0.85, col, n.mix(1.0, n.hsv(col, s=0.0, v=1.6), R.choice(((0.42, 0.36, 0.29), (0.30, 0.36, 0.34), (0.45, 0.30, 0.24), (0.36, 0.37, 0.42))), "MULTIPLY"))
    old = {"tidy": 0.0, "lived_in": 0.18, "abandoned": 0.75, "looted": 0.6}[STATE]
    grime = n.math("MULTIPLY", n.ramp(n.noise(1.1, 8, pos), 0.45, 0.72), old)
    if wall:
        sep = n.new("ShaderNodeSeparateXYZ")
        n.link(pos, sep.inputs[0])
        low = n.math("SUBTRACT", 1.0, n.ramp(n.math("ADD", sep.outputs[2], n.math("MULTIPLY", n.noise(2.0, 6, pos), 0.6)), 0.25, 1.1))
        grime = n.math("ADD", n.math("MULTIPLY", grime, 0.6), n.math("MULTIPLY", low, 0.25 + 0.5 * old), clamp=True)
    col = n.mix(grime, col, n.mix(1.0, col, (0.46, 0.39, 0.29), "MULTIPLY"))
    p = n.new("ShaderNodeBsdfPrincipled")
    n.link(col, p.inputs["Base Color"])
    if "Roughness" in maps:
        r = n.tex(maps["Roughness"], True, v)
        n.link(n.math("ADD", r, n.math("MULTIPLY", grime, 0.35), clamp=True), p.inputs["Roughness"])
    if "Normal" in maps:
        nm = n.new("ShaderNodeNormalMap")
        nm.inputs["Strength"].default_value = 0.8
        n.link(n.tex(maps["Normal"], True, v), nm.inputs["Color"])
        n.link(nm.outputs[0], p.inputs["Normal"])
    n.link(p.outputs[0], n.out.inputs[0])
    A._mats[key] = m
    return m


def plain(name, col, rough=0.5, metal=0.0, noise=0.0, emit=None):
    if name in A._mats:
        return A._mats[name]
    m = bpy.data.materials.new(name)
    n = A.Nodes(m)
    p = n.new("ShaderNodeBsdfPrincipled")
    p.inputs["Base Color"].default_value = (*col, 1)
    p.inputs["Roughness"].default_value = rough
    p.inputs["Metallic"].default_value = metal
    pos = n.new("ShaderNodeNewGeometry").outputs["Position"]
    dirt = {"tidy": 0.05, "lived_in": 0.2, "abandoned": 0.8, "looted": 0.6}[STATE] + noise
    f = n.math("MULTIPLY", n.ramp(n.noise(6, 8, pos), 0.42, 0.75), dirt)
    n.link(n.mix(f, col, tuple(c * 0.42 * k for c, k in zip(col, (1, 0.9, 0.75)))), p.inputs["Base Color"])
    n.link(n.math("ADD", rough, n.math("MULTIPLY", n.noise(18, 5, pos), 0.18), clamp=True), p.inputs["Roughness"])
    if emit:
        p.inputs["Emission Color"].default_value = (*emit[0], 1)
        p.inputs["Emission Strength"].default_value = emit[1]
    n.link(p.outputs[0], n.out.inputs[0])
    A._mats[name] = m
    return m


def scan(name, tex, tile=1.0, val=1.0, tint=(1, 1, 1)):
    return A.solid_material(name, A.ph_tex_maps(tex), box=tile, val=val, tint=tint)


WOOD = {"poor": "wood_table_worn", "middle": "oak_veneer_01", "rich": "rosewood_veneer1"}[P["spec"]["wealth"]]
TRIM = plain("trim", (0.62, 0.60, 0.55) if P["spec"]["wealth"] != "poor" else (0.42, 0.40, 0.34), 0.45)
WHITE = plain("ceramic", (0.80, 0.80, 0.77), 0.12)
CHROME = plain("chrome", (0.6, 0.6, 0.6), 0.18, 1.0)
STEEL = plain("steel", (0.45, 0.46, 0.47), 0.32, 1.0)
DARK = plain("dark", (0.03, 0.03, 0.032), 0.35)


# ---- mesh helpers ----------------------------------------------------------------------------------------------
class Quads:
    def __init__(self, name, mat):
        self.v, self.uv, self.name, self.mat = [], [], name, mat

    def add(self, a, b, c, d, uva):
        self.v += [a, b, c, d]
        self.uv += uva

    def done(self):
        if not self.v:
            return None
        me = bpy.data.meshes.new(self.name)
        me.from_pydata(self.v, [], [(i, i + 1, i + 2, i + 3) for i in range(0, len(self.v), 4)])
        l = me.uv_layers.new(name="UVMap")
        l.data.foreach_set("uv", np.array(self.uv, dtype="f").reshape(-1))
        me.materials.append(self.mat)
        return A.place(me, (0, 0, 0), name=self.name)


def box(size, loc, mat, bevel=0.006, parent=None, rot=0.0, name="box"):
    x, y, z = (s / 2 for s in size)
    me = bpy.data.meshes.new(name)
    me.from_pydata([(-x, -y, -z), (x, -y, -z), (x, y, -z), (-x, y, -z), (-x, -y, z), (x, -y, z), (x, y, z), (-x, y, z)], [],
                   [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)])
    uv = me.uv_layers.new(name="UVMap")
    for poly in me.polygons:
        ax = max(range(3), key=lambda i: abs(poly.normal[i]))
        for li in poly.loop_indices:
            c = me.vertices[me.loops[li].vertex_index].co
            uv.data[li].uv = (c.y, c.z) if ax == 0 else (c.x, c.z) if ax == 1 else (c.x, c.y)
    me.materials.append(mat)
    o = A.place(me, loc, rot, name=name)
    if bevel:
        b = o.modifiers.new("b", "BEVEL")
        b.width, b.segments, b.limit_method = bevel, 2, "ANGLE"
    if parent:
        o.parent = parent
    return o


def lathe(profile, loc, mat, parent=None, segs=40, sx=1.0, sy=1.0):
    vs, fs = [], []
    for r, z in profile:
        for k in range(segs):
            a = 2 * math.pi * k / segs
            vs.append((math.cos(a) * r * sx, math.sin(a) * r * sy, z))
    for i in range(len(profile) - 1):
        for k in range(segs):
            q = (k + 1) % segs
            fs.append((i * segs + k, i * segs + q, (i + 1) * segs + q, (i + 1) * segs + k))
    me = bpy.data.meshes.new("lathe")
    me.from_pydata(vs, [], fs)
    for p in me.polygons:
        p.use_smooth = True
    me.materials.append(mat)
    o = A.place(me, loc)
    if parent:
        o.parent = parent
    return o


# ---- shell -----------------------------------------------------------------------------------------------------
rooms = {r["id"]: r for r in P["rooms"] if r["level"] == LEVEL}
owner = {}
for r in rooms.values():
    x0, y0, x1, y1 = r["bounds"]
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            if cell(x, y) in ".S":
                owner[(x, y)] = r["id"]
opens = {(o["cell"][0], o["cell"][1]): o for o in P["openings"] if o["level"] == LEVEL}
CEIL = plain("ceiling", (0.72, 0.70, 0.66), 0.85, noise=0.1)
outer = plain("outer", (0.5, 0.48, 0.44), 0.9)
DIRS = ((1, 0), (-1, 0), (0, 1), (0, -1))
for rid, r in rooms.items():
    fl = Quads("floor", surface(r["floorSurface"], False))
    wa = Quads("wall", surface(r["wallSurface"], True))
    ce = Quads("ceil", CEIL)
    # wet rooms are tiled to chest height with painted plaster above, like most real kitchens
    half_tiled = r["wallSurface"]["pool"] == "wall_wet" and P["spec"]["wealth"] != "rich"
    upper = Quads("upper", plain("wet_plaster", (0.66, 0.62, 0.53), 0.8, noise=0.12)) if half_tiled else None
    sk = []
    for (x, y), o in owner.items():
        if o != rid:
            continue
        ex = [0.5 if owner.get((x + dx, y + dy)) != rid else 0.0 for dx, dy in DIRS]
        a, b, c, d = x - ex[1], x + 1 + ex[0], y - ex[3], y + 1 + ex[2]
        fl.add((a, c, 0), (b, c, 0), (b, d, 0), (a, d, 0), [(a, c), (b, c), (b, d), (a, d)])
        if not TOP:
            ce.add((a, d, H), (b, d, H), (b, c, H), (a, c, H), [(0, 0)] * 4)
        for dx, dy in DIRS:
            t = (x + dx, y + dy)
            if owner.get(t) == rid:
                continue
            # a wall run seen from inside: u runs along the wall, extended into the corners
            along = (-dy, dx)
            lo = GAP if owner.get((x - along[0], y - along[1])) != rid else 0.0
            hi = GAP if owner.get((x + along[0], y + along[1])) != rid else 0.0
            base = Vector((x + 0.5 + dx * (0.5 + GAP), y + 0.5 + dy * (0.5 + GAP), 0))
            al = Vector((along[0], along[1], 0))

            def panel(u0, u1, z0, z1):
                if u1 - u0 < 1e-3 or z1 - z0 < 1e-3:
                    return
                p0, p1 = base + al * u0, base + al * u1
                s = (p0.x if along[0] else p0.y), (p1.x if along[0] else p1.y)
                tile_top = 1.5 if half_tiled else z1
                for q, lo_z, hi_z in ((wa, z0, min(z1, tile_top)), (upper, max(z0, tile_top), z1)):
                    if q is not None and hi_z - lo_z > 1e-3:
                        q.add((p1.x, p1.y, lo_z), (p0.x, p0.y, lo_z), (p0.x, p0.y, hi_z), (p1.x, p1.y, hi_z),
                              [(s[1], lo_z), (s[0], lo_z), (s[0], hi_z), (s[1], hi_z)])
                if z0 == 0 and z1 > 1.0:
                    sk.append((p0, p1))
            u0, u1 = -0.5 - lo, 0.5 + hi
            ch, op = cell(*t), opens.get(t)
            if op and not op["isWindow"]:
                if op.get("isArch"):
                    left = opens.get((t[0] - along[0], t[1] - along[1]), {}).get("isArch")
                    right = opens.get((t[0] + along[0], t[1] + along[1]), {}).get("isArch")
                    wl, wr = -0.5 if left else -0.42, 0.5 if right else 0.42
                    top = 2.3
                else:
                    wl, wr, top = -0.45, 0.45, 2.08
                panel(u0, wl, 0, H); panel(wr, u1, 0, H); panel(wl, wr, top, H)
            elif op and op["isWindow"]:
                panel(u0, -0.44, 0, H); panel(0.44, u1, 0, H); panel(-0.44, 0.44, 2.15, H); panel(-0.44, 0.44, 0, 0.92)
            elif ch == "X":
                z = 0.35 + 0.8 * R.random()
                panel(u0, u1, 0, z)
            else:
                panel(u0, u1, 0, H)
    fl.done(); wa.done(); ce.done()
    if upper is not None:
        upper.done()
    if r["roomType"] not in ("holding_cell", "warehouse_bay", "factory_floor"):
        tiled = r["wallSurface"]["pool"] == "wall_wet"
        for p0, p1 in sk:
            mid, L = (p0 + p1) / 2, (p1 - p0).length
            alongx = abs(p1.x - p0.x) > abs(p1.y - p0.y)
            c = Vector(((r["bounds"][0] + r["bounds"][2] + 1) / 2, (r["bounds"][1] + r["bounds"][3] + 1) / 2, 0))
            inn = Vector((0, 1 if c.y > mid.y else -1, 0)) if alongx else Vector((1 if c.x > mid.x else -1, 0, 0))
            q = mid + inn * 0.008
            box((L, 0.016, 0.09) if alongx else (0.016, L, 0.09), (q.x, q.y, 0.045), WHITE if tiled else TRIM, 0.003, name="skirt")
            if half_tiled:
                box((L, 0.02, 0.035) if alongx else (0.02, L, 0.035), (q.x, q.y, 1.51), WHITE, 0.006, name="tile_edge")

if STATE in ("abandoned", "looted"):
    GLASS = None
door_w = scan("doorwood", WOOD, 1.2, 0.8)
for (x, y), op in opens.items():
    vert = op["yawDeg"] in (90, 270)  # wall runs along Y
    hub = bpy.data.objects.new("open", None)
    bpy.context.scene.collection.objects.link(hub)
    hub.location = (x + 0.5, y + 0.5, 0)
    hub.rotation_euler = (0, 0, math.pi / 2 if vert else 0)
    T = 0.27
    if op["isWindow"]:
        for s in (-1, 1):
            box((0.05, T, 1.28), (s * 0.44, 0, 1.535), TRIM, parent=hub)
            box((0.035, 0.05, 1.18), (s * 0.40, 0.04, 1.535), TRIM, parent=hub)
        for z in (0.915, 2.155):
            box((0.98, T + 0.06, 0.045), (0, 0, z), TRIM, parent=hub)
        box((0.03, 0.045, 1.2), (0, 0.04, 1.535), TRIM, parent=hub)
        box((0.84, 0.045, 0.03), (0, 0.04, 1.66), TRIM, parent=hub)
        continue
    if op.get("isArch"):
        ax = (0, 1) if vert else (1, 0)
        for s in (-1, 1):
            if not opens.get((x + ax[0] * s, y + ax[1] * s), {}).get("isArch"):
                box((0.04, T, 2.3), (s * 0.44, 0, 1.15), TRIM, parent=hub)
        box((1.0, T, 0.04), (0, 0, 2.32), TRIM, parent=hub)
        continue
    for s in (-1, 1):
        box((0.05, T + 0.03, 2.08), (s * 0.45, 0, 1.04), TRIM, parent=hub)
        for k in (-1, 1):
            box((0.075, 0.016, 2.14), (s * 0.485, k * (T / 2 + 0.006), 1.07), TRIM, 0.004, parent=hub)
    box((0.95, T + 0.03, 0.05), (0, 0, 2.08), TRIM, parent=hub)
    box((0.95, 0.3, 0.012), (0, 0, 0.006), door_w, 0.003, parent=hub)
    if not op["missingLeaf"]:
        hinge = bpy.data.objects.new("hinge", None)
        bpy.context.scene.collection.objects.link(hinge)
        hinge.parent = hub
        hinge.location = (-0.42, 0, 0)
        hinge.rotation_euler = (0, 0, 0 if op["isExterior"] else math.radians(R.choice((78, 86, -80, -88))))
        box((0.83, 0.04, 2.03), (0.42, 0, 1.03), door_w, 0.004, hinge)
        for z, h in ((0.55, 0.75), (1.45, 0.85)):
            for s in (-1, 1):
                box((0.58, 0.012, h), (0.42, s * 0.022, z), door_w, 0.012, hinge)
        for s in (-1, 1):
            box((0.12, 0.02, 0.02), (0.74, s * 0.055, 1.0), CHROME, 0.006, hinge)
            box((0.02, 0.05, 0.02), (0.79, s * 0.035, 1.0), CHROME, 0.004, hinge)

# ---- furniture -------------------------------------------------------------------------------------------------
PICKS = {
    "Couch": ["sofa_02", "sofa_03", "Sofa_01"], "Armchair": ["modern_arm_chair_01", "mid_century_lounge_chair", "ArmChair_01"],
    "CoffeeTable": ["modern_coffee_table_01", "industrial_coffee_table", "CoffeeTable_01"], "Table1x2": ["WoodenTable_01", "dining_table"],
    "Table2x2": ["round_wooden_table_01"], "DiningChair": ["dining_chair_02", "painted_wooden_chair_01"], "Stool": ["wooden_stool_01", "metal_stool_01"],
    "BarStool": ["bar_chair_round_01"], "EndTable": ["painted_wooden_nightstand", "ClassicNightstand_01"], "Shelf": ["wooden_bookshelf_worn", "steel_frame_shelves_01"],
    "ShelfSmall": ["steel_frame_shelves_02", "worn_metal_rack"], "Bookcase": ["wooden_bookshelf_worn", "drawer_cabinet"],
    "Dresser": ["painted_wooden_cabinet", "vintage_cabinet_01"], "PottedPalm": ["potted_plant_01"], "PottedMonstera": ["potted_plant_02", "potted_plant_01"],
    "PaintingHangingC": ["hanging_picture_frame_01", "hanging_picture_frame_02"], "PaintingFancyA": ["fancy_picture_frame_01", "hanging_picture_frame_02"],
    "PaintingFancyB": ["fancy_picture_frame_01"], "WallClock": ["wall_clock"], "Clutter_DeskLamp": ["desk_lamp_arm_01"], "DeskComputer": ["metal_office_desk"], "Clutter_TrashBag": ["trashbag"],
    "Clutter_WoodenCrate": ["wooden_crate_01"], "Clutter_PlasticCrate": ["plastic_crate_01", "cardboard_box_01"], "Clutter_TeaSet": ["jug_01", "vintage_electric_kettle"],
    "SideTableRadio": ["painted_wooden_nightstand"], "Clutter_CashTill": ["CashRegister_01"], "ToolCabinet": ["drawer_cabinet"], "TC_Archive": ["drawer_cabinet"],
    "RoyalBed": ["GothicBed_01"],
}
SCATTER = {"Clutter_DishSet": [("tea_set_01", 0.16), ("brass_pan_01", 0.4)], "Clutter_Bottles": [("wine_bottles_01", 0.3)],
           "Clutter_BooksStack": [("decorative_book_set_01", 0.26)], "Clutter_NoodleBowls": [("tea_set_01", 0.16)]}
TURN = {"ClassicNightstand_01": 0}
FIXED = {"wall_clock": 1.0, "potted_plant_01": 1.1, "potted_plant_02": 1.0}


def one(name, **kw):
    ms = A.ph_model(name, split=False)
    return ms[0]


def worktop(root, w, d, mat, over=None):
    """Kitchen base unit: toe kick, doors with rails, drawers, handles and a stone top."""
    box((w, d - 0.05, 0.74), (0, 0.025, 0.47), mat, 0.003, root)
    box((w, d - 0.12, 0.1), (0, 0.06, 0.05), DARK, 0, root)
    top = scan("worktop", "marble_01" if P["spec"]["wealth"] == "rich" else "terrazzo_tiles" if P["spec"]["wealth"] == "middle" else "wood_table_worn", 1.1, 0.85)
    box((w, d + 0.03, 0.035), (0, -0.005, 0.868), top, 0.005, root)
    n = max(1, round(w / 0.5))
    for i in range(n):
        cw = w / n
        cx = -w / 2 + cw * (i + 0.5)
        box((cw - 0.008, 0.02, 0.15), (cx, -d / 2 + 0.018, 0.755), mat, 0.004, root)
        a = box((cw - 0.008, 0.02, 0.55), (cx, -d / 2 + 0.018, 0.395), mat, 0.004, root)
        box((cw - 0.13, 0.012, 0.43), (cx, -d / 2 + 0.006, 0.395), mat, 0.008, root)
        box((0.11, 0.018, 0.012), (cx, -d / 2 - 0.012, 0.755), CHROME, 0.004, root)
        box((0.012, 0.018, 0.11), (cx + (cw / 2 - 0.05) * (1 if i % 2 else -1), -d / 2 - 0.012, 0.56), CHROME, 0.004, root)


CAB = plain("cabinet", R.choice(((0.42, 0.47, 0.40), (0.56, 0.52, 0.44), (0.30, 0.37, 0.42), (0.62, 0.60, 0.55))), 0.42)


def cloth(name, tex, tile, tint=(1, 1, 1), val=1.0):
    m = A.solid_material(name, A.ph_tex_maps(tex), box=tile, val=val, tint=tint, sat=0.15)
    return m


def soft(size, loc, mat, parent, puff=0.035, seed=1, folds=0.012):
    """Cushion, mattress or duvet: a subdivided box, rounded and gently creased."""
    nx, ny = 26, 26
    x, y, z = size
    rng = np.random.default_rng(seed)
    ph = rng.uniform(0, 6.28, 8)
    vs, fs = [], []
    for s in (1, -1):
        for j in range(ny + 1):
            for i in range(nx + 1):
                u, v = i / nx * 2 - 1, j / ny * 2 - 1
                e = (1 - abs(u) ** 7) ** 0.5 * (1 - abs(v) ** 7) ** 0.5
                w = folds * (math.sin(u * 5 + ph[0] + v * 3) + 0.7 * math.sin(v * 8 + ph[1] - u * 4) + 0.5 * math.sin((u + v) * 13 + ph[2]))
                vs.append((u * x / 2, v * y / 2, s * (z / 2 * e) + (w * e if s > 0 else 0) + puff * e * s * 0.3))
    k = (nx + 1) * (ny + 1)
    for j in range(ny):
        for i in range(nx):
            a = j * (nx + 1) + i
            fs.append((a, a + 1, a + nx + 2, a + nx + 1))
            fs.append((k + a, k + a + nx + 1, k + a + nx + 2, k + a + 1))
    me = bpy.data.meshes.new("soft")
    me.from_pydata(vs, [], fs)
    for p in me.polygons:
        p.use_smooth = True
    me.materials.append(mat)
    o = A.place(me, loc)
    if parent:
        o.parent = parent
    return o


def fixture(pr, root, sx, sy, sz, r):
    """Pieces with no free scan. Front is -Y, back is +Y, size in metres. Returns False if unknown."""
    if pr in ("KitchenCounter", "FT_P_Sink", "ButcherTable", "ElectricStove", "FueledStove"):
        d = 0.62
        root.location += Vector((math.sin(-root.rotation_euler.z) * -0, 0, 0))
        back = (sy - d) / 2
        hub = bpy.data.objects.new("k", None)
        bpy.context.scene.collection.objects.link(hub)
        hub.parent, hub.location = root, (0, back, 0)
        w = sx + 0.08
        if pr in ("ElectricStove", "FueledStove"):
            sw = 0.62
            side = (w - sw) / 2
            for s in (-1, 1):
                h2 = bpy.data.objects.new("k2", None)
                bpy.context.scene.collection.objects.link(h2)
                h2.parent, h2.location = hub, (s * (sw + side) / 2, 0, 0)
                worktop(h2, side - 0.005, d, CAB)
            o = A.place(one("electric_stove"), (0, 0, 0))
            dm = A.dims(o.data)
            o.scale = (0.60 / dm.x * 1.0,) * 2 + (0.9 / dm.z,)
            o.parent = hub
            box((0.6, 0.34, 0.06), (0, 0.12, 1.62), STEEL, 0.006, hub)
            box((0.24, 0.22, 1.05), (0, 0.18, 2.18), STEEL, 0.004, hub)
            pot = A.place(one(r.choice(("pot_enamel_01", "brass_pot_01"))), (-0.13, 0.08, 0.905), r.uniform(0, 360), 0.85)
            pot.parent = hub
        else:
            worktop(hub, w, d, CAB)
            if pr == "FT_P_Sink":
                box((0.62, 0.42, 0.012), (0, -0.01, 0.889), STEEL, 0.004, hub)
                box((0.52, 0.32, 0.006), (0, -0.02, 0.897), DARK, 0.002, hub)
                box((0.03, 0.03, 0.24), (0, 0.22, 1.0), CHROME, 0.012, hub)
                box((0.025, 0.2, 0.025), (0, 0.13, 1.12), CHROME, 0.011, hub)
            else:
                nm = r.choice(("wooden_cutting_board", "vintage_microwave", "jug_01", "long_life_food", "vintage_electric_kettle"))
                try:
                    o = A.place(one(nm), (r.uniform(-0.15, 0.15), 0.08, 0.886), r.uniform(-14, 14), 0.5 if nm == "vintage_microwave" else 0.9)
                    if nm == "wooden_cutting_board":
                        dm = A.dims(o.data)
                        o.scale = (0.36 / max(dm),) * 3
                    o.parent = hub
                except Exception as e:
                    print("skip", nm, e)
        return True
    if pr == "KitchenWallCabinet":
        box((0.98, 0.32, 0.7), (0, -0.16, 0.36), CAB, 0.003, root)
        for s in (-1, 1):
            box((0.475, 0.02, 0.68), (s * 0.245, -0.33, 0.36), CAB, 0.004, root)
            box((0.36, 0.012, 0.56), (s * 0.245, -0.343, 0.36), CAB, 0.008, root)
            box((0.012, 0.018, 0.1), (s * 0.04, -0.36, 0.12), CHROME, 0.004, root)
        return True
    if pr == "FT_P_Fridge":
        en = plain("enamel", r.choice(((0.72, 0.72, 0.70), (0.45, 0.55, 0.52), (0.70, 0.64, 0.50))), 0.22)
        box((0.68, 0.60, 1.72), (0, 0.13, 0.9), en, 0.03, root)
        box((0.67, 0.06, 1.14), (0, -0.20, 0.62), en, 0.025, root)
        box((0.67, 0.06, 0.52), (0, -0.20, 1.48), en, 0.025, root)
        box((0.025, 0.04, 0.38), (-0.27, -0.25, 0.95), CHROME, 0.01, root)
        box((0.025, 0.04, 0.24), (-0.27, -0.25, 1.40), CHROME, 0.01, root)
        return True
    if pr == "FT_P_Toilet":
        lathe([(0.0, 0.0), (0.13, 0.0), (0.125, 0.06), (0.10, 0.16), (0.12, 0.26), (0.185, 0.36), (0.20, 0.40), (0.195, 0.415), (0.15, 0.415), (0.13, 0.34), (0.0, 0.26)], (0, -0.10, 0), WHITE, root, sy=1.28)
        lathe([(0.0, 0.0), (0.2, 0.0), (0.205, 0.012), (0.2, 0.026), (0.0, 0.03)], (0, -0.09, 0.42), WHITE, root, sy=1.25)
        box((0.40, 0.19, 0.36), (0, 0.34, 0.62), WHITE, 0.02, root)
        box((0.43, 0.215, 0.035), (0, 0.335, 0.815), WHITE, 0.012, root)
        box((0.22, 0.24, 0.40), (0, 0.24, 0.2), WHITE, 0.03, root)
        lathe([(0.0, 0.0), (0.022, 0.0), (0.02, 0.012), (0.0, 0.014)], (0, 0.335, 0.832), CHROME, root, 20)
        return True
    if pr == "FT_P_Basin":
        lathe([(0.0, 0.0), (0.11, 0.0), (0.085, 0.08), (0.075, 0.5), (0.09, 0.66), (0.0, 0.66)], (0, 0.24, 0), WHITE, root)
        lathe([(0.10, 0.62), (0.22, 0.72), (0.275, 0.82), (0.28, 0.845), (0.262, 0.85), (0.235, 0.80), (0.12, 0.74), (0.0, 0.735)], (0, 0.18, 0), WHITE, root, sy=0.84)
        box((0.52, 0.10, 0.05), (0, 0.38, 0.83), WHITE, 0.015, root)
        box((0.03, 0.03, 0.13), (0, 0.35, 0.91), CHROME, 0.012, root)
        box((0.022, 0.13, 0.022), (0, 0.29, 0.965), CHROME, 0.01, root)
        return True
    if pr == "FT_P_Shower":
        box((0.90, 0.90, 0.10), (0, 0, 0.05), WHITE, 0.02, root)
        box((0.022, 0.022, 1.15), (0, 0.43, 1.45), CHROME, 0.008, root)
        lathe([(0.0, 0.03), (0.02, 0.03), (0.09, 0.008), (0.09, 0.0), (0.0, 0.0)], (0, 0.30, 2.0), CHROME, root, 24)
        box((0.02, 0.16, 0.02), (0, 0.36, 2.03), CHROME, 0.008, root)
        box((0.16, 0.05, 0.05), (0, 0.43, 1.05), CHROME, 0.015, root)
        g = bpy.data.materials.get("shglass") or bpy.data.materials.new("shglass")
        if not g.use_nodes or "GL" not in g:
            n = A.Nodes(g)
            t, gl, mx = n.new("ShaderNodeBsdfTransparent"), n.new("ShaderNodeBsdfGlossy"), n.new("ShaderNodeMixShader")
            t.inputs[0].default_value = (0.86, 0.93, 0.91, 1)
            gl.inputs["Roughness"].default_value = 0.02
            mx.inputs[0].default_value = 0.12
            n.link(t.outputs[0], mx.inputs[1]); n.link(gl.outputs[0], mx.inputs[2]); n.link(mx.outputs[0], n.out.inputs[0])
            g["GL"] = 1
        box((0.90, 0.008, 1.9), (0, -0.44, 1.05), g, 0, root)
        box((0.92, 0.025, 0.025), (0, -0.44, 2.0), CHROME, 0.004, root)
        return True
    if pr == "WallMirror":
        glass = plain("mirror", (0.85, 0.87, 0.87), 0.02, 1.0)
        A._mats["mirror"].node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.02
        for l in list(A._mats["mirror"].node_tree.links):
            if l.to_socket.name == "Roughness" or (l.to_socket.name == "Base Color" and STATE == "tidy"):
                A._mats["mirror"].node_tree.links.remove(l)
        box((0.52, 0.02, 0.72), (0, -0.012, 0.36), door_w, 0.006, root)
        box((0.46, 0.006, 0.66), (0, -0.026, 0.36), glass, 0, root)
        return True
    if pr in ("Bed", "DoubleBed", "CT_P_Mattress", "HospitalBed", "RoyalBed"):
        w, l = sx + 0.02, sy + 0.12
        fr = scan("bedwood", WOOD, 0.9, 0.7)
        low = 0.0 if pr == "CT_P_Mattress" else 0.30
        if low:
            for s in (-1, 1):
                box((0.035, l - 0.05, 0.16), (s * (w / 2 - 0.02), 0, 0.27), fr, 0.006, root)
                for e in (-1, 1):
                    box((0.06, 0.06, 0.34), (s * (w / 2 - 0.03), e * (l / 2 - 0.05), 0.17), fr, 0.006, root)
            box((w, 0.045, 0.72), (0, l / 2 - 0.03, 0.62), fr, 0.012, root)
            box((w, 0.04, 0.22), (0, -l / 2 + 0.03, 0.28), fr, 0.01, root)
        soft((w - 0.06, l - 0.12, 0.20), (0, 0, low + 0.12), cloth("sheet", "rough_linen", 0.6, (0.95, 0.93, 0.88), 1.25), root, seed=r.randrange(99))
        tint = r.choice(((0.45, 0.55, 0.62), (0.62, 0.42, 0.32), (0.55, 0.58, 0.42), (0.75, 0.68, 0.55)))
        messy = STATE in ("abandoned", "looted")
        duv = soft((w + 0.10, l * 0.66, 0.13), (0.05 if messy else 0, -l * 0.15, low + 0.245), cloth(f"duvet{tint}", "waffle_pique_cotton", 0.5, tint, 1.0), root, 0.06, r.randrange(99), 0.022 if messy else 0.013)
        duv.rotation_euler.z = math.radians(r.uniform(6, 16)) if messy else 0
        n = 2 if w > 1.4 else 1
        for i in range(n):
            pl = soft((0.62, 0.40, 0.15), ((i - (n - 1) / 2) * 0.78, l / 2 - 0.30, low + 0.30), cloth("sheet", "rough_linen", 0.6), root, 0.05, i + 5, 0.01)
            pl.rotation_euler = (math.radians(14), 0, math.radians(r.uniform(-7, 7) * (4 if messy else 1)))
        return True
    if pr == "Curtains":
        fab = cloth("curtain", "rough_linen", 0.5, r.choice(((0.75, 0.62, 0.48), (0.50, 0.58, 0.50), (0.80, 0.76, 0.66))))
        for s in (-1, 1):
            vs, fs = [], []
            n = 60
            wd = 0.24 if STATE != "looted" else r.uniform(0.14, 0.3)
            for i in range(n + 1):
                u = i / n
                for k, z in enumerate((1.28, 0.2, -0.95)):
                    vs.append((s * (0.56 - u * wd), -0.09 + 0.035 * math.sin(u * 34 + s) * (0.6 + 0.25 * k), z))
            for i in range(n):
                for k in (0, 1):
                    a = i * 3 + k
                    fs.append((a, a + 3, a + 4, a + 1))
            me = bpy.data.meshes.new("curt")
            me.from_pydata(vs, [], fs)
            for p in me.polygons:
                p.use_smooth = True
            me.materials.append(fab)
            o = A.place(me, (0, 0, 0))
            o.parent = root
        box((1.3, 0.022, 0.022), (0, -0.09, 1.3), DARK, 0.008, root)
        return True
    if pr in ("FlatscreenTelevision", "TubeTelevision"):
        o = A.place(one("modern_wooden_cabinet"), (0, 0.05, 0), 0, 0.72 if sx > 1.2 else 0.36)
        o.parent = root
        t = A.place(one("Television_01"), (0, 0.05, 0.68 * (0.72 if sx > 1.2 else 0.36)), 0, 1.15)
        t.parent = root
        return True
    if pr in ("RugWoven", "RugRound", "RugRunner", "RugLarge"):
        tex, colour = r.choice(RUGS)
        maps = dict(A.ph_tex_maps(tex), BaseColor=f"/work/ph/t/{tex}/{colour}.jpg")
        m = A.solid_material(f"rug_{tex}_{colour}", maps, box=0.9, val=0.75, sat=0.75)
        if pr == "RugRound":
            lathe([(0.0, 0.0), (sx / 2, 0.0), (sx / 2, 0.012), (0.0, 0.014)], (0, 0, 0), m, root, 64)
        else:
            box((sx, sy, 0.012), (0, 0, 0.006), m, 0.004, root)
        return True
    if pr in ("CeilingLamp", "Chandelier"):
        o = A.place(one("modern_ceiling_lamp_01" if pr == "CeilingLamp" else "hanging_industrial_lamp"), (0, 0, 0))
        dm = A.dims(o.data)
        k = 0.62 / dm.z
        o.scale = (k,) * 3
        o.parent = root
        root.location.z = H - 0.62
        return True
    if pr == "WallLamp":
        box((0.09, 0.03, 0.14), (0, -0.015, 0.07), CHROME, 0.006, root)
        lathe([(0.05, 0.22), (0.085, 0.04)], (0, -0.11, 0), cloth("shade", "rough_linen", 0.4, (1, 0.92, 0.75), 1.2), root, 32)
        return True
    if pr in ("StandingLamp", "TorchLamp"):
        lathe([(0.0, 0.0), (0.15, 0.0), (0.15, 0.02), (0.014, 0.035), (0.012, 1.42), (0.0, 1.42)], (0, 0.1, 0), DARK, root, 24)
        lathe([(0.12, 1.62), (0.20, 1.34)], (0, 0.1, 0), cloth("shade", "rough_linen", 0.4, (1, 0.92, 0.75), 1.2), root, 40)
        return True
    if pr in ("Clutter_PaperFiles", "Clutter_BrokenTiles"):
        paper = plain("paper", (0.74, 0.71, 0.62), 0.9)
        if pr == "Clutter_BrokenTiles":
            for me in r.sample(A.ms_model("uczkfjdva"), 1):
                o = A.place(me, (0, 0, 0), r.uniform(0, 360), 0.9)
                o.parent = root
            return True
        for i in range(9):
            o = box((0.21, 0.297, 0.0015), (r.gauss(0, 0.28), r.gauss(0, 0.28), 0.004 + i * 0.0016), paper, 0, root, r.uniform(0, 360))
        return True
    return False


RUGS = [(f"fabric_pattern_0{a}", f"col{b}") for a in (5, 7) for b in range(3)]
MSC = {"Clutter_Rubble": "tfcnacapa", "Clutter_CreepingVine": "uchmfdyia", "Clutter_FernSprout": "vmkpdbeia", "Clutter_IvyMat": "xfcnebhqx", "Clutter_LeafDrift": "rbtnz",
       "Clutter_Pallet": "vh1icei"}
fails = {}
TABLETOP = []
for p in P["pieces"]:
    if p["level"] != LEVEL:
        continue
    r = random.Random(p["id"] * 7919 + P["spec"]["seed"])
    pr = p["propId"]
    if TOP and pr in ("CeilingLamp", "Chandelier"):
        continue
    x, y, z = (a + b for a, b in zip(p["position"], p["drawOffset"]))
    z -= LEVEL * P["spec"]["storeyHeightM"]
    sx, sy, sz = p["sizeM"]
    if round(p["yawDeg"] / 90) % 2:
        sx, sy = sy, sx
    root = bpy.data.objects.new(pr, None)
    bpy.context.scene.collection.objects.link(root)
    root.location = (x, y, z)
    # generator yaw turns the front from -Y toward +X, same way Blender's does
    root.rotation_euler = (0, 0, math.radians(p["yawDeg"]))
    try:
        if p["mount"] == "wall":  # hung pieces give the yaw of their wall
            root.location.z = z
        if pr in MSC:
            ms = A.ms_model(MSC[pr])
            o = A.place(ms[r.randrange(len(ms))], (0, 0, 0), 0, 1.0 if pr != "Clutter_Rubble" else r.uniform(0.7, 1.2))
            o.parent = root
        elif pr in SCATTER:
            nm, size = SCATTER[pr][r.randrange(len(SCATTER[pr]))]
            parts = A.ph_model(nm)
            flat = p["mount"] == "floor"
            for i in range(r.randrange(3, 7)):
                me = parts[r.randrange(len(parts))]
                k = size / max(A.dims(me))
                o = A.place(me, (r.gauss(0, 0.16 if not flat else 0.3), r.gauss(0, 0.1 if not flat else 0.3), 0), r.uniform(0, 360), k)
                if flat and r.random() < 0.7:
                    d3 = A.dims(me)  # knocked over: the thinnest side ends up facing up
                    thin = min(range(3), key=lambda a: d3[a])
                    if thin == 0:
                        o.rotation_euler.y = math.pi / 2
                    elif thin == 1:
                        o.rotation_euler.x = math.pi / 2
                    if thin < 2:
                        o.location.z = d3[thin] * k / 2
                o.parent = root
        elif pr in PICKS and not (pr == "RoyalBed"):
            opts = PICKS[pr]
            style = random.Random(p["roomId"] * 31 + P["spec"]["seed"]).randrange(len(opts))
            nm = opts[style if pr in ("DiningChair", "Armchair") else r.randrange(len(opts))]
            me = one(nm)
            dm = A.dims(me)
            k = min(1.12, sx / dm.x * 1.02, max(0.8, sy / dm.y * 1.25)) if nm not in FIXED else FIXED[nm]
            if p["mount"] == "tabletop":
                k = min(1.0, 0.3 / max(dm))
            o = A.place(me, (0, 0, 0), 0, k)
            back = 0.0 if p["mount"] == "tabletop" or sy < 0.3 or not any(p["drawOffset"]) else (sy - dm.y * k) / 2
            o.location.y = back
            if p["mount"] == "wall":
                o.location = (0, -dm.y * k / 2 - 0.004, 0)
            o.parent = root
            if p["ransacked"] and nm in ("painted_wooden_cabinet", "drawer_cabinet", "vintage_cabinet_01", "steel_frame_shelves_01"):
                for i in range(2):
                    dr = A.place(one("vintage_wooden_drawer_01"), (r.uniform(-0.4, 0.4), -0.75 - 0.4 * i, 0.0), r.uniform(-50, 50), 0.35)
                    dr.parent = root
            if pr in ("Bookcase", "Shelf") and nm == "wooden_bookshelf_worn" and not p["ransacked"]:
                bk = A.ph_model("decorative_book_set_01")
                for lv in range(4):
                    u = -0.5 * dm.x * k + 0.12
                    while u < 0.5 * dm.x * k - 0.14:
                        me2 = bk[r.randrange(len(bk))]
                        d2 = A.dims(me2)
                        kk = 0.27 / max(d2.z, d2.y, 0.05) if d2.z > 0.12 else 0.9
                        if u + d2.x * kk > 0.5 * dm.x * k - 0.1:
                            break
                        if r.random() < 0.8:
                            b = A.place(me2, (u + d2.x * kk / 2, back, (0.44 + lv * 0.365) * k), 0, kk)
                            b.parent = root
                        u += d2.x * kk + (0.003 if r.random() < 0.85 else 0.12)
        elif not fixture(pr, root, sx, sy, sz, r):
            fails[pr] = fails.get(pr, 0) + 1
            box((sx * 0.94, sy * 0.9, sz), (0, 0, sz / 2), door_w, 0.01, root)
        if p["mount"] == "tabletop":
            TABLETOP.append((root, z))
        if p["toppled"]:
            root.rotation_euler = (math.radians(88 if p["tiltDeg"] > 0 else -88), 0, math.radians(p["yawDeg"] + r.uniform(-35, 35)))
            root.location.z += 0.32 * min(1, sy)
    except Exception as e:
        print("PIECE", pr, repr(e), flush=True)
print("boxes", fails, flush=True)

# tabletop things sit on the real scanned surface, not on the rules' nominal table height
bpy.context.view_layer.update()
dg = bpy.context.evaluated_depsgraph_get()
tops = [(o, z0) for o, z0 in TABLETOP]
for o, _ in tops:
    for c in [o] + list(o.children_recursive):
        c.hide_viewport = True
dg.update()
for o, z0 in tops:
    hit, at, nrm, *_ = bpy.context.scene.ray_cast(dg, Vector((o.location.x, o.location.y, z0 + 0.45)), Vector((0, 0, -1)), distance=0.95)
    if hit and nrm.z > 0.7:
        o.location.z = at.z + 0.002
    else:
        o.location.z = -50
for o, _ in tops:
    for c in [o] + list(o.children_recursive):
        c.hide_viewport = False

# ---- damp stains and dust on the floor of dead buildings ---------------------------------------------------------
# ---- light -----------------------------------------------------------------------------------------------------
sun_dir = (0.42, 0.62, -0.62) if TIME == "day" else (0.8, 0.5, -0.2)
s = A.setup_render(WIDTH, WIDTH * 9 // 16, SPP, "kloofendal_48d_partly_cloudy_puresky" if TIME == "day" else "belfast_sunset_puresky", 2.2 if TIME == "day" else 0.5)
A.sun(sun_dir, 8.0 if TIME == "day" else 0.6, 0.8)
# a jungle garden outside, so windows look onto something
gm = A.solid_material("yard", A.maps_of(A.ms_dir("wdjkeed")), box=2.0)
g = Quads("yard", gm)
g.add((-40, -40, -0.35), (W + 40, -40, -0.35), (W + 40, D + 40, -0.35), (-40, D + 40, -0.35), [(0, 0)] * 4)
g.done()
if not TOP:
    green = A.ms_model("tjejafeia") + A.ms_model("shqke") + A.ms_model("sesmj")
    big = A.ph_model("tree_small_02", split=False) + A.ph_model("jacaranda_tree", split=False)
    for i in range(150):
        side = R.randrange(4)
        t, q = R.uniform(-4, max(W, D) + 4), R.uniform(2.6, 12)
        x, y = ((t, -q), (t, D + q), (-q, t), (W + q, t))[side]
        if side == 0 and q < 3:
            continue
        A.place(R.choice(green), (x, y, -0.35), R.uniform(0, 360), R.uniform(1.3, 2.8))
    for i in range(16):
        a, q = i / 16 * 2 * math.pi, max(W, D) / 2 + R.uniform(15, 24)
        A.place(R.choice(big), (W / 2 + math.cos(a) * q, D / 2 + math.sin(a) * q, -0.4), R.uniform(0, 360), R.uniform(0.9, 1.5))


def kelvin(k):
    t = k / 100
    r_ = 255 if t <= 66 else 329.7 * (t - 60) ** -0.1332
    g_ = 99.47 * math.log(t) - 161.1 if t <= 66 else 288.1 * (t - 60) ** -0.0755
    b_ = 255 if t >= 66 else 0 if t <= 19 else 138.5 * math.log(t - 10) - 305
    return [max(0.0, min(1.0, v / 255)) ** 2.2 for v in (r_, g_, b_)]


for l in P["lights"]:
    if l["level"] != LEVEL or not l["lit"] or TOP:
        continue
    ld = bpy.data.lights.new("lamp", "POINT")
    ld.color = [0.45 * c + 0.55 for c in kelvin(l["kelvin"])]  # the camera's white balance sits near the lamps
    ld.energy = l["lumens"] / 683 * (22 if TIME == "day" else 40)  # watts of a 1/12-efficient lamp, close to the listed lumens in Cycles units
    ld.shadow_soft_size = 0.11
    o = bpy.data.objects.new("lamp", ld)
    o.location = (l["position"][0], l["position"][1], min(l["position"][2] - LEVEL * P["spec"]["storeyHeightM"], H - 0.62 - 0.12))
    s.collection.objects.link(o)
# window portals: soft sky light through every opening
for (x, y), op in opens.items():
    if op["isWindow"] and not TOP:
        ld = bpy.data.lights.new("portal", "AREA")
        ld.shape, ld.size, ld.size_y = "RECTANGLE", 0.86, 1.2
        ld.cycles.is_portal = True
        o = bpy.data.objects.new("portal", ld)
        r_ = rooms.get(op["roomA"])
        c = Vector(((r_["bounds"][0] + r_["bounds"][2] + 1) / 2, (r_["bounds"][1] + r_["bounds"][3] + 1) / 2, 1.5))
        vert = op["yawDeg"] in (90, 270)
        inn = Vector((1 if c.x > x + 0.5 else -1, 0, 0)) if vert else Vector((0, 1 if c.y > y + 0.5 else -1, 0))
        o.location = Vector((x + 0.5, y + 0.5, 1.53)) - inn * 0.14
        o.rotation_euler = inn.to_track_quat("-Z", "Z").to_euler()
        s.collection.objects.link(o)


def pick_camera(kind, eye=1.45, lens=20):
    """Stand where a photographer would: in a free corner, seeing the most furnished floor with nothing in the way."""
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    room = next(r for r in rooms.values() if r["roomType"].startswith(kind))
    pts = [(p["position"][0], p["position"][1]) for p in P["pieces"]
           if p["level"] == LEVEL and p["roomId"] == room["id"] and p["mount"] == "floor" and not p["propId"].startswith("Clutter")]
    best = (-1, None)
    for (x, y), o in owner.items():
        if o != room["id"]:
            continue
        for ox, oy in ((0.05, 0.05), (0.95, 0.05), (0.05, 0.95), (0.95, 0.95), (0.5, 0.5)):
            e = Vector((x + ox, y + oy, eye))
            if s.ray_cast(dg, e, Vector((0, 0, -1)), distance=eye - 0.25)[0]:
                continue
            for a in range(0, 360, 15):
                near, far = 9.0, 0.0
                for k in range(-4, 5):
                    for pitch in (-0.35, -0.12, 0.08):
                        t = math.radians(a + k * 10)
                        hit, at, *_ = s.ray_cast(dg, e, Vector((math.cos(t), math.sin(t), pitch)).normalized(), distance=12)
                        dist = (at - e).length if hit else 1.0
                        near, far = min(near, dist), far + min(dist, 7)
                seen = 0
                for px, py in pts:
                    d = Vector((px - e.x, py - e.y))
                    ang = abs((math.degrees(math.atan2(d.y, d.x)) - a + 180) % 360 - 180)
                    seen += (ang < 36 and d.length > 1.4)
                v = far / 27 + 1.1 * seen - 6 * max(0, 1.7 - near)
                if v > best[0]:
                    best = (v, (e.x, e.y, eye, e.x + math.cos(math.radians(a)) * 4, e.y + math.sin(math.radians(a)) * 4, eye - 0.5, lens))
    print("CAM", ",".join(f"{v:.2f}" for v in best[1]), flush=True)
    return best[1]


if TOP:
    cam = A.camera((W / 2, D / 2 - 5.5, 19), (W / 2, D / 2 - 0.3, 0), 35)
else:
    want = os.environ["CAM"]
    if want.startswith("auto:"):
        c = pick_camera(want[5:])
    else:
        c = [float(v) for v in want.split(",")]
    A.camera(c[:3], c[3:6], c[6])
A.auto_expose(float(os.environ.get("BRIGHT", "0.36")), tries=5)
A.render(OUT)
