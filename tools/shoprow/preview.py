"""Renders a shop row laid by the generator (simrun --shoprow row.json) in Blender, for judging seeds.

    blender -b -P tools/shoprow/preview.py -- --row row.json --out shot.png [--kit SR_1.glb SR_2.glb ...]
                                              [--view street|front|aerial|back|avenue|avenue_high|tower] [--ground none] [--size 1600x900] [--samples 48]

Every piece is drawn from the kit's GLBs when one holds an object of its mesh name (e.g. SR_Wall_B), its tint mask
coloured by the piece's tint; pieces the kit doesn't have yet are drawn as simple stand-in shapes in the right size,
so the generator can be judged before the art lands. docs/design/shop-row.md.
"""
import json
import math
import sys

import bpy
from mathutils import Vector


def args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    out = {"row": None, "out": "shot.png", "kit": [], "view": "street", "size": "1600x900", "samples": 48}
    key = None
    for a in argv:
        if a.startswith("--"):
            key = a[2:]
            if key == "kit":
                out["kit"] = []
            continue
        if key == "kit":
            out["kit"].append(a)
        elif key:
            out[key] = a
            key = None
    return out


A = args()
scene = bpy.context.scene
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
row = json.load(open(A["row"], encoding="utf-8"))

# ---------- materials ----------
MATS = {}


def mat(name, rgb, rough=0.85, metal=0.0, use_obj_colour=False):
    key = (name, use_obj_colour)
    if key in MATS:
        return MATS[key]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    if use_obj_colour:  # tinted render/paint: the object's colour (the piece's tint) times a little noise
        info = nt.nodes.new("ShaderNodeObjectInfo")
        noise = nt.nodes.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = 3.0
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        mix.blend_type = "MULTIPLY"
        mix.inputs["Factor"].default_value = 0.35
        nt.links.new(info.outputs["Color"], mix.inputs["A"])
        nt.links.new(noise.outputs["Color"], mix.inputs["B"])
        nt.links.new(mix.outputs["Result"], bsdf.inputs["Base Color"])
    else:
        bsdf.inputs["Base Color"].default_value = (*rgb, 1.0)
    MATS[key] = m
    return m


M_PAINT = lambda: mat("paint", (1, 1, 1), 0.9, 0, True)  # noqa: E731
M_TRIM = lambda: mat("trim", (1, 1, 1), 0.5, 0.3, True)  # noqa: E731
M_BLOCK = lambda: mat("block", (0.32, 0.31, 0.29), 0.95)  # noqa: E731
M_CONC = lambda: mat("concrete", (0.42, 0.40, 0.37), 0.9)  # noqa: E731
M_DARK = lambda: mat("dark", (0.03, 0.035, 0.04), 0.3)  # noqa: E731
M_GLASS = lambda: mat("glass", (0.05, 0.07, 0.08), 0.08, 0.6)  # noqa: E731
M_STEEL = lambda: mat("steel", (0.35, 0.36, 0.37), 0.45, 0.9)  # noqa: E731
M_ROOF = lambda: mat("roof", (0.07, 0.07, 0.07), 0.8)  # noqa: E731
M_PLASTIC = lambda: mat("plastic", (0.75, 0.74, 0.70), 0.5)  # noqa: E731
M_BLACK = lambda: mat("black", (0.02, 0.02, 0.02), 0.6)  # noqa: E731
M_PLANT = lambda: mat("plant", (0.05, 0.22, 0.05), 0.7)  # noqa: E731

# ---------- stand-in shapes, in the piece's own frame (front faces -Y) ----------
SHAPES = {}


def box_into(verts, faces, x0, x1, y0, y1, z0, z1):
    b = len(verts)
    verts += [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    faces += [(b, b + 3, b + 2, b + 1), (b + 4, b + 5, b + 6, b + 7), (b, b + 1, b + 5, b + 4), (b + 1, b + 2, b + 6, b + 5),
              (b + 2, b + 3, b + 7, b + 6), (b + 3, b, b + 4, b + 7)]


def shape(name, parts):
    """parts: list of (material getter, [boxes]); returns a mesh with one material slot per group."""
    if name in SHAPES:
        return SHAPES[name]
    me = bpy.data.meshes.new("proxy_" + name)
    verts, faces, mats = [], [], []
    for mi, (getter, boxes) in enumerate(parts):
        for bx in boxes:
            n0 = len(faces)
            box_into(verts, faces, *bx)
            mats += [mi] * (len(faces) - n0)
    me.from_pydata(verts, [], faces)
    for getter, _ in parts:
        me.materials.append(getter())
    for i, p in enumerate(me.polygons):
        p.material_index = mats[i]
    me.update()
    SHAPES[name] = me
    return me


H = 0.125
WALL = (-0.5, 0.5, -H, H, 0, 3)


def wall_with_hole(x0, x1, z0, z1):
    return [(-0.5, x0, -H, H, 0, 3), (x1, 0.5, -H, H, 0, 3), (x0, x1, -H, H, 0, z0), (x0, x1, -H, H, z1, 3)]


def proxy(mesh, part):
    v = mesh.rsplit("_", 1)[-1] if mesh.count("_") >= 2 else "A"
    if part in ("Wall", "Plinth"):
        return shape(mesh, [(M_PAINT, [WALL]), (M_CONC, [(-0.5, 0.5, -H - 0.03, -H, 2.85, 3.0)])] +
                     ([(M_BLOCK, [(-0.35, 0.1, -H - 0.005, -H, 0.8, 1.7)])] if v == "B" else []))
    if part == "Window":
        if v == "C":
            return shape(mesh, [(M_PAINT, wall_with_hole(-0.375, 0.375, 0.9, 2.25)), (M_BLOCK, [(-0.375, 0.375, -0.08, H, 0.9, 2.25)])])
        return shape(mesh, [(M_PAINT, wall_with_hole(-0.375, 0.375, 0.9, 2.25)), (M_GLASS, [(-0.375, 0.375, -0.02, 0.0, 0.9, 2.25)]),
                            (M_STEEL, [(-0.4, 0.4, -0.06, -0.02, 2.22, 2.27), (-0.4, 0.4, -0.06, -0.02, 0.88, 0.93)]),
                            (M_CONC, [(-0.5, 0.5, -H - 0.03, -H, 2.85, 3.0)])])
    if part in ("Corner", "ParapetCorner"):
        top = 3 if part == "Corner" else 1.0
        return shape(mesh, [(M_PAINT, [(-0.25, 0.25, -0.25, 0.25, 0, top), (0.25, 0.5, -H, H, 0, top), (-H, H, 0.25, 0.5, 0, top)]),
                            (M_CONC, [(-0.28, 0.28, -0.28, 0.28, top - 0.12, top + (0.05 if top < 2 else 0))])])
    if part == "PartyWall":
        return shape(mesh, [(M_BLOCK, [WALL])])
    if part == "Shop":
        box = (M_STEEL, [(-0.5, 0.5, -0.32, -0.05, 2.45, 2.85), (-0.5, -0.46, -0.2, -0.05, 0, 2.45), (0.46, 0.5, -0.2, -0.05, 0, 2.45)])
        back = (M_DARK, [(-0.5, 0.5, 0.4, 0.5, 0, 2.45)])
        top = (M_PAINT, [(-0.5, 0.5, -H, H, 2.45, 3.0)])
        if v == "B":
            return shape(mesh, [box, top, (M_TRIM, [(-0.46, 0.46, -0.16, -0.12, 0.0, 2.45)])])
        if v == "C":
            return shape(mesh, [box, top, back, (M_CONC, [(-0.5, 0.5, -0.3, 0.2, 0.0, 0.9)])])
        return shape(mesh, [box, top, back, (M_GLASS, [(-0.46, 0.46, -0.1, -0.08, 0.4, 2.4)]), (M_CONC, [(-0.5, 0.5, -0.12, 0.0, 0.0, 0.4)])])
    if part in ("Door_Stair", "Door_Back"):
        w = 0.45
        return shape(mesh, [(M_PAINT, wall_with_hole(-w, w, 0.0, 2.2)), (M_DARK, [(-w, w, 0.0, H, 0, 2.2)]),
                            (M_TRIM, [(-w, w, -0.06, -0.03, 0.0, 2.1)] if part == "Door_Back" else
                             [(-w + i * 0.15, -w + i * 0.15 + 0.03, -0.06, -0.03, 0, 2.1) for i in range(7)])])
    if part == "SignBand":
        return shape(mesh, [(M_TRIM, [(-0.5, 0.5, -0.1, 0.0, 0.0, 0.6)])])
    if part == "Slab":
        return shape(mesh, [(M_CONC, [(-0.5, 0.5, -0.5, 0.5, -0.2, 0)])])
    if part == "Roof":
        return shape(mesh, [(M_ROOF, [(-0.5, 0.5, -0.5, 0.5, 0.0, 0.03)])])
    if part == "Parapet":
        return shape(mesh, [(M_PAINT, [(-0.5, 0.5, -H, H, 0, 0.92)]), (M_CONC, [(-0.5, 0.5, -H - 0.04, H + 0.04, 0.92, 1.0)])])
    if part == "RoofHut":
        return shape(mesh, [(M_PAINT, [(-1, 1, -1.5, 1.5, 0, 2.4)]), (M_STEEL, [(-1.1, 1.1, -1.6, 1.6, 2.4, 2.47)]),
                            (M_TRIM, [(-0.45, 0.45, -1.52, -1.5, 0, 2.0)])])
    if part == "WaterTank":
        return shape(mesh, [(M_STEEL, [(-0.6, -0.55, -0.6, -0.55, 0, 1.5), (0.55, 0.6, -0.6, -0.55, 0, 1.5), (-0.6, -0.55, 0.55, 0.6, 0, 1.5),
                                       (0.55, 0.6, 0.55, 0.6, 0, 1.5), (-0.65, 0.65, -0.65, 0.65, 1.45, 1.5)]),
                            (M_BLACK, [(-0.7, 0.7, -0.7, 0.7, 1.5, 3.0)])])
    if part == "Aerial":
        return shape(mesh, [(M_STEEL, [(-0.02, 0.02, -0.02, 0.02, 0, 2.6), (-0.5, 0.5, -0.01, 0.01, 2.2, 2.23), (-0.35, 0.35, -0.01, 0.01, 2.5, 2.52)]),
                            (M_CONC, [(-0.25, 0.25, -0.25, 0.25, 0, 0.15)])])
    if part == "Gutter":
        return shape(mesh, [(M_PLASTIC, [(-0.5, 0.5, -0.15, 0.0, -0.12, 0.0)])])
    if part == "GutterOutlet":
        return shape(mesh, [(M_TRIM, [(-0.15, 0.15, -0.25, 0.0, -0.3, 0.0)])])
    if part == "Downpipe":
        return shape(mesh, [(M_TRIM, [(-0.05, 0.05, -0.13, -0.03, 0, 3.0)])])
    if part == "DownpipeShoe":
        return shape(mesh, [(M_TRIM, [(-0.05, 0.05, -0.13, -0.03, 0.1, 1.0), (-0.05, 0.05, -0.3, -0.03, 0.05, 0.15)])])
    if part == "Sill":
        if v == "B":
            return shape(mesh, [(M_TRIM, [(-0.45, 0.45, -0.3, -0.02, -0.25, -0.05)]), (M_PLANT, [(-0.4, 0.4, -0.28, -0.05, -0.05, 0.15)])])
        return shape(mesh, [(M_CONC, [(-0.45, 0.45, -0.08, 0.0, -0.07, 0.0)])])
    if part == "Grille":
        d = -0.4 if v == "B" else -0.12
        bars = [(-0.4 + i * 0.1, -0.4 + i * 0.1 + 0.015, d, d + 0.015, 0, 1.35) for i in range(9)]
        frame = [(-0.42, 0.42, d, 0.0, 1.33, 1.36), (-0.42, 0.42, d, 0.0, -0.01, 0.02)]
        return shape(mesh, [(M_TRIM, bars + frame)])
    if part == "Balcony":
        rail = [(-0.5, 0.5, -0.9, -0.86, 1.05, 1.1)] + [(-0.5 + i * 0.12, -0.5 + i * 0.12 + 0.02, -0.9, -0.88, 0, 1.05) for i in range(9)]
        parts = [(M_CONC, [(-0.5, 0.5, -0.9, 0.0, -0.15, 0.0)]), (M_TRIM, rail)]
        if v == "B":
            parts.append((M_TRIM, [(-0.5 + i * 0.12, -0.5 + i * 0.12 + 0.015, -0.9, -0.885, 1.1, 2.4) for i in range(9)] +
                          [(-0.5, 0.5, -0.92, 0.0, 2.4, 2.45)]))
        return shape(mesh, parts)
    if part == "AC":
        return shape(mesh, [(M_PLASTIC, [(-0.4, 0.4, -0.33, -0.03, 0.0, 0.55)]), (M_DARK, [(-0.3, 0.1, -0.335, -0.33, 0.07, 0.48)]),
                            (M_STEEL, [(-0.35, -0.32, -0.35, 0.0, -0.03, 0.0), (0.32, 0.35, -0.35, 0.0, -0.03, 0.0)])])
    if part == "AC_Window":
        return shape(mesh, [(M_PLASTIC, [(-0.3, 0.3, -0.25, 0.25, 0.0, 0.42)])])
    if part == "Blade":
        return shape(mesh, [(M_TRIM, [(-0.04, 0.04, -0.95, -0.15, 0.0, 1.1)]), (M_STEEL, [(-0.02, 0.02, -0.95, 0.0, 1.1, 1.14)])])
    if part == "CableRun":
        return shape(mesh, [(M_BLACK, [(-0.5, 0.5, -0.04, 0.0, -0.05, 0.03)])])
    if part == "CableDrop":
        return shape(mesh, [(M_BLACK, [(-0.04, 0.04, -0.15, -0.07, 0.5, 3.2)]), (M_PLASTIC, [(-0.15, 0.15, -0.15, -0.02, 1.4, 1.75)])])
    if part == "PipeRun":
        return shape(mesh, [(M_PLASTIC, [(-0.5, 0.5, -0.07, -0.02, 0.0, 0.04)]), (M_STEEL, [(-0.5, 0.5, -0.12, -0.08, 0.06, 0.1)])])
    if part == "MeterBank":
        return shape(mesh, [(M_STEEL, [(-0.45, 0.45, -0.25, 0.0, 0.0, 1.2)])])
    if part == "Bin":
        if v == "B":
            return shape(mesh, [(M_STEEL, [(-0.65, 0.65, -0.5, 0.5, 0.15, 1.3)])])
        return shape(mesh, [(M_PAINT, [(-0.3, 0.3, -0.36, 0.36, 0.0, 1.05)])])
    if part == "BagPile":
        return shape(mesh, [(M_BLACK, [(-0.5, 0.0, -0.4, 0.1, 0, 0.5), (-0.1, 0.45, -0.3, 0.3, 0, 0.45), (-0.3, 0.2, 0.0, 0.4, 0.3, 0.7)])])
    if part == "Crates":
        return shape(mesh, [(M_PAINT, [(-0.3, 0.3, -0.2, 0.2, 0, 0.3), (-0.3, 0.3, -0.2, 0.2, 0.31, 0.61), (0.32, 0.9, -0.2, 0.2, 0, 0.3)])])
    if part == "GasCage":
        return shape(mesh, [(M_STEEL, [(-0.5, 0.5, -0.25, 0.25, 0, 1.3)])])
    if part == "Bollard":
        return shape(mesh, [(M_PAINT, [(-0.06, 0.06, -0.06, 0.06, 0, 0.9)])])
    if part == "PotGroup":
        return shape(mesh, [(M_CONC, [(-0.45, -0.15, -0.2, 0.1, 0, 0.35), (0.0, 0.3, -0.25, 0.05, 0, 0.3)]),
                            (M_PLANT, [(-0.5, -0.1, -0.25, 0.15, 0.35, 0.9), (-0.05, 0.35, -0.3, 0.1, 0.3, 1.3)])])
    if part == "Scooter":
        return shape(mesh, [(M_PAINT, [(-0.9, 0.9, -0.15, 0.15, 0.25, 0.75)]), (M_BLACK, [(-0.8, -0.5, -0.05, 0.05, 0, 0.45), (0.5, 0.8, -0.05, 0.05, 0, 0.45)])])
    return None


def size_proxy(mesh, size):
    """A box of the piece's bounding size (bottom-centred), for pieces of other kits (the street JSON gives "size")."""
    sx, sy, sz = (max(0.02, float(v)) for v in size)
    return shape(f"{mesh}_{sx:.2f}_{sy:.2f}_{sz:.2f}", [(M_PAINT, [(-sx / 2, sx / 2, -sy / 2, sy / 2, 0, sz)])])


# ---------- the kit's own meshes ----------
KIT = {}
if A["kit"]:
    hold = bpy.data.collections.new("kit")
    for path in A["kit"]:
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=path)
        for ob in set(bpy.data.objects) - before:
            for c in ob.users_collection:
                c.objects.unlink(ob)
            hold.objects.link(ob)
            if ob.type == "MESH" and "__" not in ob.name and ob.parent is None:
                KIT[ob.name.split(".")[0]] = ob  # one mesh per piece (SR_ kits)
        # Pieces built as a hierarchy (an empty with its parts, UR_ kits): one collection each, drawn as instances.
        for root in [o for o in set(bpy.data.objects) - before if o.parent is None and o.type == "EMPTY"]:
            base = root.name.split(".")[0]
            if "__" in base:
                continue
            parts = []

            def walk(o):
                for c in o.children:
                    n = c.name.split(".")[0]
                    if "__Breakage" in n or "__C" in n.split("__")[-1][:2] or n.endswith("__Frame") or "Gutted" in n:
                        continue
                    if c.type == "MESH":
                        parts.append(c)
                    walk(c)
            walk(root)
            if not parts:
                continue
            coll = bpy.data.collections.new("kit_" + base)
            for o in parts:
                mw = o.matrix_world.copy()
                o.parent = None
                o.matrix_world = mw
                for c in list(o.users_collection):
                    c.objects.unlink(o)
                coll.objects.link(o)
            KIT[base] = coll
    # Masks (T_<Material>_Mask.png beside each GLB in textures/: R tint, G grime): base colour times the piece's
    # colour where R is white, darkened toward grime where G is white by the building's grime (object colour alpha).
    import os
    dirs = [os.path.join(os.path.dirname(os.path.abspath(p)), "textures") for p in A["kit"]]
    for m in bpy.data.materials:
        if not m.use_nodes or not m.name.startswith("SR_"):
            continue
        nt = m.node_tree
        bsdf = next((n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"), None)
        path = next((os.path.join(d, f"T_{m.name.split('.')[0]}_Mask.png") for d in dirs
                     if os.path.exists(os.path.join(d, f"T_{m.name.split('.')[0]}_Mask.png"))), None)
        if not bsdf or not path or not bsdf.inputs["Base Color"].links:
            continue
        src = bsdf.inputs["Base Color"].links[0].from_socket
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(path, check_existing=True)
        tex.image.colorspace_settings.name = "Non-Color"
        uv = nt.nodes.new("ShaderNodeUVMap")
        uv.uv_map = m.get("uv0", "UVMap")
        nt.links.new(uv.outputs["UV"], tex.inputs["Vector"])
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(tex.outputs["Color"], sep.inputs["Color"])
        info = nt.nodes.new("ShaderNodeObjectInfo")
        tint = nt.nodes.new("ShaderNodeMix")
        tint.data_type = "RGBA"
        tint.blend_type = "MULTIPLY"
        nt.links.new(sep.outputs[0], tint.inputs["Factor"])
        nt.links.new(src, tint.inputs["A"])
        nt.links.new(info.outputs["Color"], tint.inputs["B"])
        grime = nt.nodes.new("ShaderNodeMath")
        grime.operation = "MULTIPLY"
        nt.links.new(sep.outputs[1], grime.inputs[0])
        nt.links.new(info.outputs["Alpha"], grime.inputs[1])
        dirt = nt.nodes.new("ShaderNodeMix")
        dirt.data_type = "RGBA"
        dirt.blend_type = "MULTIPLY"
        dirt.inputs["B"].default_value = (0.35, 0.30, 0.24, 1.0)
        nt.links.new(grime.outputs[0], dirt.inputs["Factor"])
        nt.links.new(tint.outputs["Result"], dirt.inputs["A"])
        nt.links.new(dirt.outputs["Result"], bsdf.inputs["Base Color"])


def kit_object(mesh):
    """The kit object for a mesh name; glTF importers turn the file's Y-up back to Blender Z-up, front -Y."""
    return KIT.get(mesh)


# ---------- lay the row ----------
col = bpy.data.collections.new("row")
scene.collection.children.link(col)
real = stand = 0
lo = Vector((1e9, 1e9, 1e9))
hi = Vector((-1e9, -1e9, -1e9))
for b in row["buildings"]:
    for p in b["pieces"]:
        if p["hp"] <= 0:
            continue
        src = kit_object(p["mesh"])
        if isinstance(src, bpy.types.Collection):
            ob = bpy.data.objects.new(p["mesh"], None)
            ob.instance_type = "COLLECTION"
            ob.instance_collection = src
            real += 1
        elif src is not None:
            ob = bpy.data.objects.new(p["mesh"], src.data)
            real += 1
        else:
            me = proxy(p["mesh"], p["part"][3:]) if p["part"].startswith("SR_") else None
            if me is None:
                me = size_proxy(p["mesh"], p.get("size", (0.6, 0.6, 0.6)))
            ob = bpy.data.objects.new(p["mesh"], me)
            stand += 1
        # The sim's y runs into the building from the street; Blender's scene keeps it (street at y < 0).
        ob.location = (p["x"], p["y"], p["z"])
        ob.rotation_euler = (0, 0, math.radians(p["yaw"]))
        t = p["tint"]
        if src is not None:  # the material's masks do the dirt; the tint mask's paint is white-ish, so lift the colour
            ob.color = (min(1.0, t[0] * 1.6), min(1.0, t[1] * 1.6), min(1.0, t[2] * 1.6), b["grime"])
        else:
            g = 1.0 - 0.35 * b["grime"]
            ob.color = (t[0] * g, t[1] * g, t[2] * g, 1.0)
        col.objects.link(ob)
        lo = Vector(map(min, lo, ob.location))
        hi = Vector(map(max, hi, ob.location))
print(f"preview: {real} kit pieces, {stand} stand-ins")

# Street: pavement, kerb, road, the far side's kerb (left out with --ground none: the row brings its own street).
length = hi.x - lo.x + 2
GROUND = A.get("ground", "yes") != "none"
gm = bpy.data.meshes.new("ground")
verts, faces = [], []
box_into(verts, faces, lo.x - 20, hi.x + 20, -3.0, hi.y + 4, -0.2, 0.0)
box_into(verts, faces, lo.x - 20, hi.x + 20, -10.0, -3.0, -0.35, -0.15)
box_into(verts, faces, lo.x - 20, hi.x + 20, -14.0, -10.0, -0.2, 0.0)
gm.from_pydata(verts, [], faces)
gm.materials.append(mat("pavement", (0.30, 0.29, 0.27), 0.9))
gm.materials.append(mat("asphalt", (0.06, 0.06, 0.06), 0.85))
for i, poly in enumerate(gm.polygons):
    poly.material_index = 1 if 6 <= i < 12 else 0
gob = bpy.data.objects.new("ground", gm)
if GROUND:
    scene.collection.objects.link(gob)
else:  # a plain ground far round the street's own pieces, so the block doesn't float
    fm = bpy.data.meshes.new("far")
    fv, ff = [], []
    box_into(fv, ff, lo.x - 400, hi.x + 400, lo.y - 400, hi.y + 400, -0.6, -0.35)
    fm.from_pydata(fv, [], ff)
    fm.materials.append(mat("far", (0.16, 0.15, 0.13), 0.95))
    scene.collection.objects.link(bpy.data.objects.new("far", fm))

# Light: tropical afternoon sun and sky.
world = bpy.data.worlds.new("w")
scene.world = world
world.use_nodes = True
sky = world.node_tree.nodes.new("ShaderNodeTexSky")
try:
    sky.sky_type = "NISHITA"
except TypeError:
    pass
sky.sun_elevation = math.radians(38)
if hasattr(sky, "sun_disc"):
    sky.sun_disc = False  # the sun lamp below is the sun
sky.sun_rotation = math.radians(210)
world.node_tree.links.new(sky.outputs["Color"], world.node_tree.nodes["Background"].inputs["Color"])
world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.25
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
sun.data.energy = 3.2
sun.data.angle = math.radians(1.5)
sun.rotation_euler = Vector((0.45, 0.75, -0.6)).to_track_quat("-Z", "Y").to_euler()  # from the street side, afternoon
scene.collection.objects.link(sun)

# Camera.
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
scene.collection.objects.link(cam)
scene.camera = cam
mid = (lo + hi) / 2
view = A["view"]
if view == "aerial":
    cam.data.lens = 28
    cam.location = (lo.x - 6, -length * 0.55, hi.z + length * 0.35)
    target = Vector((mid.x, mid.y * 0.6, hi.z * 0.4))
elif view == "back":
    cam.data.lens = 24
    cam.location = (hi.x + 4, hi.y + 18, 8)
    target = Vector((mid.x, mid.y, hi.z * 0.45))
elif view == "avenue":  # down the middle of a street whose centreline is y = 0
    cam.data.lens = 20
    cam.location = (lo.x + 4, -1.5, 1.7)
    target = Vector((lo.x + length * 0.6, 0.0, 9.0))
elif view == "avenue_high":  # the whole block from high above one corner
    cam.data.lens = 30
    cam.location = (lo.x - 70, -120, 95)
    target = Vector((mid.x, 4.0, hi.z * 0.32))
elif view == "tower":  # the tallest building, from across the street
    tall = max(row["buildings"], key=lambda bb: max((pp["z"] for pp in bb["pieces"]), default=0))
    tx = sum(pp["x"] for pp in tall["pieces"]) / len(tall["pieces"])
    ty = sum(pp["y"] for pp in tall["pieces"]) / len(tall["pieces"])
    side = -1.0 if ty > 0 else 1.0
    cam.data.lens = 18
    cam.location = (tx - 30, side * 4.5, 1.7)  # on the far lane of the road
    target = Vector((tx, ty, 32.0))
elif view == "front":  # the whole row from across the street
    cam.data.lens = 26
    cam.location = (mid.x - length * 0.12, -max(24.0, length * 0.62), 5.0)
    target = Vector((mid.x, 2.0, hi.z * 0.42))
else:  # a person on the pavement looking down the row
    cam.data.lens = 18
    cam.location = (lo.x + 1.5, -7.5, 1.7)
    target = Vector((mid.x + length * 0.05, 3.0, hi.z * 0.38))
cam.rotation_euler = (target - Vector(cam.location)).to_track_quat("-Z", "Y").to_euler()

w, h = (int(v) for v in A["size"].split("x"))
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = int(A["samples"])
scene.cycles.use_denoising = True
scene.render.resolution_x = w
scene.render.resolution_y = h
scene.render.film_transparent = False
scene.view_settings.view_transform = "AgX"
scene.view_settings.look = "AgX - Medium High Contrast"
scene.view_settings.exposure = -0.3
scene.render.filepath = A["out"]
bpy.ops.render.render(write_still=True)
print("wrote", A["out"])
