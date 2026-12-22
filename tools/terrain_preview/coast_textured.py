"""Textured preview of a coast or a settlement's fields (docs/design/coast-farms.md) in Blender Cycles, with the free
Poly Haven scans: sands, wet sand, reef mud, low-tide rocks, grass, forest floor, cliff rock, farm soil, planks.

  simrun ... --dress-json coast.json --region X,Y,W,H      (or --visit --visit-dress farm.json)
  blender -b --python tools/terrain_preview/coast_textured.py -- IN.json OUT.jpg --tex DIR --models DIR
          --cam X,Y,H --look X,Y,H [--lens MM] [--grass R]

DIR/<id>/diff.jpg, nor.jpg, rough.jpg are the 1k texture sets; models are DIR/<id>/<id>.gltf. Cam and look are in the
region's own metres, H over the water table. Ground cover is scattered within R metres of the camera.
"""
import json
import math
import os
import random
import sys

import bpy
import mathutils

SHORE_MODELS = {"Coast_Rocks_03": "coast_rocks_03", "Coast_Rocks_05": "coast_rocks_05", "Coast_Shelf_A": "coast_land_rocks_02",
                "Coast_Shelf_B": "coast_land_rocks_03", "Coast_Shelf_C": "coast_land_rocks_04", "Sand_Rocks_A": "sand_rocks_small_01",
                "Lambis_Shell": "lambis_shell", "Washed_Crate": "wooden_crate_02"}
CROP_MODELS = {"Plant_Corn": ("grass_medium_02", 2.2), "Plant_Rice": ("grass_bermuda_01", 1.6), "Plant_Haygrass": ("grass_medium_01", 1.2),
               "Plant_Potato": ("periwinkle_plant", 1.8), "Plant_Healroot": ("nettle_plant", 1.0), "Plant_Strawberry": ("weed_plant_02", 1.0),
               "Plant_Cotton": ("shrub_01", 0.6)}
# Wild plants: stand-in Poly Haven model and full-grown height in metres (grass is the random cover instead).
PLANT_MODELS = {"Plant_TreeOak": ("tree_small_02", 9.0), "Plant_TreePoplar": ("island_tree_02", 12.0),
                "Plant_Bush": ("shrub_02", 1.3), "Plant_Brambles": ("shrub_04", 0.9), "Plant_Berry": ("shrub_04", 1.0)}
PLANT_MODELS.update({"Plant_TreePalm": ("palm", 11.0), "Plant_TreeCecropia": ("island_tree_01", 13.0),
                     "Plant_TreeTeak": ("island_tree_02", 14.0)})
TREE_FALLBACK = ("island_tree_01", 10.0)


def palm_mesh(tex_dir):
    """A coconut palm built here (no free scanned palm exists): a leaning ringed trunk in scanned bark, 16 drooping
    fronds of leaflets. One unit tall; scaled to the plant's height when placed."""
    verts, faces, mats = [], [], []
    seg, ring = 14, 8
    def trunk_at(t):
        return (0.10 * t * t, 0.0, t * 0.92)
    for k in range(seg + 1):
        t = k / seg
        cx, cy, cz = trunk_at(t)
        r = 0.022 - 0.008 * t + (0.002 if k % 2 else 0.0)
        for a in range(ring):
            ang = 2 * math.pi * a / ring
            verts.append((cx + r * math.cos(ang), cy + r * math.sin(ang), cz))
    for k in range(seg):
        for a in range(ring):
            i0, i1 = k * ring + a, k * ring + (a + 1) % ring
            faces.append((i0, i1, i1 + ring, i0 + ring)); mats.append(0)
    tx, ty, tz = trunk_at(1.0)
    rnd = random.Random(11)
    for f in range(16):
        az = 2 * math.pi * f / 16 + rnd.uniform(-0.15, 0.15)
        up = rnd.uniform(0.15, 0.55)
        length = rnd.uniform(0.32, 0.42)
        dx, dy = math.cos(az), math.sin(az)
        sx, sy = -dy, dx
        n = 18
        spine = []
        for k in range(n + 1):
            u = k / n
            spine.append((tx + dx * length * u, ty + dy * length * u, tz + length * (up * u - 0.9 * u * u)))
        for k in range(1, n):
            u = k / n
            px, py, pz = spine[k]
            qx, qy, qz = spine[k + 1]
            leaf = 0.13 * length * (1.0 - 0.6 * u) * (0.6 + 0.4 * math.sin(math.pi * min(1.0, u * 1.3)))
            for side in (-1, 1):
                ox, oy = sx * side * leaf + dx * leaf * 0.35, sy * side * leaf + dy * leaf * 0.35
                b = len(verts)
                verts += [(px, py, pz), (qx, qy, qz), (qx + ox, qy + oy, qz - leaf * 0.45), (px + ox, py + oy, pz - leaf * 0.5)]
                faces.append((b, b + 1, b + 2, b + 3)); mats.append(1)
    me = bpy.data.meshes.new("palm")
    me.from_pydata(verts, [], faces)
    bark = textured("palmBark", tex_dir, "bark_brown_02", 0.6, (0.9, 0.85, 0.78))
    leaf = bpy.data.materials.new("palmLeaf")
    bsdf = leaf.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (0.11, 0.22, 0.05, 1)
    bsdf.inputs["Roughness"].default_value = 0.55
    me.materials.append(bark)
    me.materials.append(leaf)
    for poly, m in zip(me.polygons, mats):
        poly.material_index = m
    zs = [v[2] for v in verts]
    return me, max(zs) - min(zs)
# Ground layers: texture id, metres per repeat.
LAYERS = [("sand", "coast_sand_01", 3.0), ("wet", "coast_sand_02", 3.0), ("reef", "coral_mud_01", 2.5), ("rocky", "low_tide_rocks", 3.0),
          ("grass", "aerial_grass_rock", 4.0), ("forest", "forrest_ground_01", 3.0), ("rock", "rock_face", 5.0), ("farm", "farm_soil", 2.5)]


def arg(argv, name, default=None):
    return argv[argv.index(name) + 1] if name in argv else default


def triple(text):
    return [float(v) for v in text.split(",")]


def image(path, colour):
    img = bpy.data.images.load(path, check_existing=True)
    img.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    return img


def tex_node(nt, path, colour, vector):
    n = nt.nodes.new("ShaderNodeTexImage")
    n.image = image(path, colour)
    n.projection = 'BOX'
    n.projection_blend = 0.25
    nt.links.new(vector, n.inputs["Vector"])
    return n


ROCK_SCANS = [("rock_face", 5.0), ("rock_wall_08", 4.0), ("rock_06", 3.0)]


def rock_layer(nt, tex_dir, table):
    """Rock as the game's rock material does it: several scans at different scales mixed by a slow world noise,
    broad light and dark patches, faint warped strata, and wet dark rock just over the water."""
    coord = nt.nodes.new("ShaderNodeTexCoord").outputs["Object"]
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 0.035
    noise.inputs["Detail"].default_value = 3.0
    nt.links.new(coord, noise.inputs["Vector"])
    col = rough = nor = None
    for k, (tid, scale) in enumerate(ROCK_SCANS):
        vec = mapping(nt, scale)
        dn, rn, nn = (tex_node(nt, f"{tex_dir}/{tid}/{m}.jpg", m == "diff", vec) for m in ("diff", "rough", "nor"))
        if col is None:
            col, rough, nor = dn.outputs["Color"], rn.outputs["Color"], nn.outputs["Color"]
            continue
        fac = nt.nodes.new("ShaderNodeMapRange")
        fac.inputs["From Min"].default_value = 0.38 + 0.1 * k
        fac.inputs["From Max"].default_value = 0.52 + 0.1 * k
        nt.links.new(noise.outputs["Fac"], fac.inputs["Value"])
        outs = []
        for prev, new in ((col, dn.outputs["Color"]), (rough, rn.outputs["Color"]), (nor, nn.outputs["Color"])):
            mx = nt.nodes.new("ShaderNodeMix")
            mx.data_type = 'RGBA'
            nt.links.new(fac.outputs["Result"], mx.inputs["Factor"])
            nt.links.new(prev, mx.inputs["A"])
            nt.links.new(new, mx.inputs["B"])
            outs.append(mx.outputs["Result"])
        col, rough, nor = outs
    # tone = (1 + 0.3 (noise - 0.5)) * (1 + 0.1 sin((z + 3 noise) * 2.5)) * (z < table + 0.9 ? 0.55 : 1), smoothed.
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(coord, sep.inputs["Vector"])
    def math_node(op, a, b):
        m = nt.nodes.new("ShaderNodeMath")
        m.operation = op
        for idx, v in enumerate((a, b)):
            if isinstance(v, (int, float)):
                m.inputs[idx].default_value = v
            else:
                nt.links.new(v, m.inputs[idx])
        return m.outputs[0]
    warp = math_node('MULTIPLY_ADD', noise.outputs["Fac"], 3.0)
    nt.links.new(sep.outputs["Z"], warp.node.inputs[2])
    band = math_node('SINE', math_node('MULTIPLY', warp, 2.5), 0.0)
    strata = math_node('MULTIPLY_ADD', band, 0.1)
    strata.node.inputs[2].default_value = 1.0
    patch = math_node('MULTIPLY_ADD', noise.outputs["Fac"], 0.3)
    patch.node.inputs[2].default_value = 0.85
    wetf = nt.nodes.new("ShaderNodeMapRange")
    wetf.inputs["From Min"].default_value = table + 0.4
    wetf.inputs["From Max"].default_value = table + 1.2
    wetf.inputs["To Min"].default_value = 0.5
    wetf.inputs["To Max"].default_value = 1.0
    nt.links.new(sep.outputs["Z"], wetf.inputs["Value"])
    tone = math_node('MULTIPLY', math_node('MULTIPLY', strata, patch), wetf.outputs["Result"])
    tinted = nt.nodes.new("ShaderNodeMix")
    tinted.data_type = 'RGBA'
    tinted.blend_type = 'MULTIPLY'
    tinted.inputs["Factor"].default_value = 1.0
    nt.links.new(col, tinted.inputs["A"])
    nt.links.new(tone, tinted.inputs["B"])
    wet_rough = nt.nodes.new("ShaderNodeMix")
    wet_rough.data_type = 'RGBA'
    wet_rough.blend_type = 'MULTIPLY'
    wet_rough.inputs["Factor"].default_value = 1.0
    nt.links.new(rough, wet_rough.inputs["A"])
    nt.links.new(wetf.outputs["Result"], wet_rough.inputs["B"])
    return tinted.outputs["Result"], wet_rough.outputs["Result"], nor


def mapping(nt, scale):
    coord = nt.nodes.new("ShaderNodeTexCoord")
    m = nt.nodes.new("ShaderNodeMapping")
    m.inputs["Scale"].default_value = (1 / scale, 1 / scale, 1 / scale)
    nt.links.new(coord.outputs["Object"], m.inputs["Vector"])
    return m.outputs["Vector"]


def textured(name, tex_dir, tex_id, scale, tint=(1, 1, 1)):
    m = bpy.data.materials.new(name)
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    vec = mapping(nt, scale)
    d = tex_node(nt, f"{tex_dir}/{tex_id}/diff.jpg", True, vec)
    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = 'RGBA'
    mix.blend_type = 'MULTIPLY'
    mix.inputs["Factor"].default_value = 1.0
    nt.links.new(d.outputs["Color"], mix.inputs["A"])
    mix.inputs["B"].default_value = (*tint, 1)
    nt.links.new(mix.outputs["Result"], b.inputs["Base Color"])
    r = tex_node(nt, f"{tex_dir}/{tex_id}/rough.jpg", False, vec)
    nt.links.new(r.outputs["Color"], b.inputs["Roughness"])
    n = tex_node(nt, f"{tex_dir}/{tex_id}/nor.jpg", False, vec)
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(n.outputs["Color"], nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], b.inputs["Normal"])
    return m


def ground(d, tex_dir, crops):
    w, h, cells, table = d["w"], d["h"], d["cells"], d["table"]
    crop_cells = {(c[1] - d["x"], c[2] - d["y"]) for c in crops}
    # Per cell layer weights, then averaged into the vertices (soft edges).
    def layer_of(i, j):
        c = cells[j * w + i]
        t = c[2]
        depth = table - c[0]
        if (i, j) in crop_cells:
            return "farm"
        if t == 3:
            return "rock"
        if t == 4:
            return "rocky"
        if t in (0, 7, 8):
            return "reef" if 0.05 < depth < 1.0 and t == 7 and c[0] < table - 0.2 else "wet"
        if t == 1:
            return "wet" if c[0] < table + 0.25 else "sand"
        if t == 9:
            return "wet"
        return "forest" if (c[6] if len(c) > 6 else 0) > 120 else "grass"
    names = [l[0] for l in LAYERS]
    lay = [[names.index(layer_of(i, j)) for i in range(w)] for j in range(h)]
    verts, faces = [], []
    for j in range(h):
        for i in range(w):
            c = cells[j * w + i]
            verts.append((i, j, c[1] if c[2] == 3 else c[0]))
    for j in range(h - 1):
        for i in range(w - 1):
            a = j * w + i
            faces.append((a, a + 1, a + w + 1, a + w))
    me = bpy.data.meshes.new("ground")
    me.from_pydata(verts, [], faces)
    me.shade_smooth() if hasattr(me, "shade_smooth") else None
    # Weights in three colour attributes, RGB only (8 layers; alpha is not read back reliably).
    wa = me.color_attributes.new("wa", 'FLOAT_COLOR', 'POINT')
    wb = me.color_attributes.new("wb", 'FLOAT_COLOR', 'POINT')
    wc = me.color_attributes.new("wc", 'FLOAT_COLOR', 'POINT')
    for j in range(h):
        for i in range(w):
            acc = [0.0] * 8
            n = 0
            for dj in (-1, 0, 1):
                for di in (-1, 0, 1):
                    jj, ii = j + dj, i + di
                    if 0 <= jj < h and 0 <= ii < w:
                        acc[lay[jj][ii]] += 1
                        n += 1
            acc = [a / n for a in acc]
            k = j * w + i
            wa.data[k].color = (acc[0], acc[1], acc[2], 1.0)
            wb.data[k].color = (acc[3], acc[4], acc[5], 1.0)
            wc.data[k].color = (acc[6], acc[7], 0.0, 1.0)
    ob = bpy.data.objects.new("ground", me)
    bpy.context.scene.collection.objects.link(ob)
    # The sim's rock is a height field of 1 m columns; the game hides that under the rock kit. Here it is rounded
    # and roughened instead (rock cells and their rim only).
    group = ob.vertex_groups.new(name="rock")
    rock_idx = [j * w + i for j in range(h) for i in range(w)
                if any(cells[min(max(j + dj, 0), h - 1) * w + min(max(i + di, 0), w - 1)][2] == 3 for dj in (-1, 0, 1) for di in (-1, 0, 1))]
    group.add(rock_idx, 1.0, 'REPLACE')
    if rock_idx:
        sm = ob.modifiers.new("smooth", 'SMOOTH')
        sm.factor = 0.9
        sm.iterations = 24
        sm.vertex_group = "rock"
        tx = bpy.data.textures.new("rockNoise", 'CLOUDS')
        tx.noise_scale = 3.0
        dp = ob.modifiers.new("rough", 'DISPLACE')
        dp.texture = tx
        dp.strength = 1.6
        dp.texture_coords = 'GLOBAL'
        dp.vertex_group = "rock"
        dp.direction = 'NORMAL'
        # Larger lumps and ledges, so the 1 m columns don't read as ribs.
        tx2 = bpy.data.textures.new("rockLumps", 'VORONOI')
        tx2.noise_scale = 7.0
        dp2 = ob.modifiers.new("lumps", 'DISPLACE')
        dp2.texture = tx2
        dp2.strength = 2.2
        dp2.mid_level = 0.3
        dp2.texture_coords = 'GLOBAL'
        dp2.vertex_group = "rock"
        dp2.direction = 'NORMAL'
    m = bpy.data.materials.new("groundMat")
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    attrs = []
    for name in ("wa", "wb", "wc"):
        a = nt.nodes.new("ShaderNodeAttribute")
        a.attribute_name = name
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(a.outputs["Color"], sep.inputs["Color"])
        attrs += [sep.outputs["Red"], sep.outputs["Green"], sep.outputs["Blue"]]
    # A noise to break the soft edges up.
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 0.35
    col = rough = nor = None
    for k, (name, tid, scale) in enumerate(LAYERS):
        if name == "rock":
            outs3 = rock_layer(nt, tex_dir, table)
        else:
            vec = mapping(nt, scale)
            outs3 = tuple(tex_node(nt, f"{tex_dir}/{tid}/{m}.jpg", m == "diff", vec).outputs["Color"] for m in ("diff", "rough", "nor"))
        if col is None:
            col, rough, nor = outs3
            continue
        # Sharpen the weight with the noise: factor = clamp((w - 0.5 + 0.6 * (noise - 0.5)) * 3 + 0.5).
        mth = nt.nodes.new("ShaderNodeMath")
        mth.operation = 'MULTIPLY_ADD'
        mth.inputs[1].default_value = 0.6
        sub = nt.nodes.new("ShaderNodeMath")
        sub.operation = 'SUBTRACT'
        nt.links.new(noise.outputs["Fac"], sub.inputs[0])
        sub.inputs[1].default_value = 0.5
        nt.links.new(sub.outputs[0], mth.inputs[0])
        nt.links.new(attrs[k], mth.inputs[2])
        fac = nt.nodes.new("ShaderNodeMapRange")
        fac.inputs["From Min"].default_value = 0.25
        fac.inputs["From Max"].default_value = 0.6
        nt.links.new(mth.outputs[0], fac.inputs["Value"])
        outs = []
        for prev, new, kind in ((col, outs3[0], 'RGBA'), (rough, outs3[1], 'RGBA'), (nor, outs3[2], 'RGBA')):
            mx = nt.nodes.new("ShaderNodeMix")
            mx.data_type = kind
            nt.links.new(fac.outputs["Result"], mx.inputs["Factor"])
            nt.links.new(prev, mx.inputs["A"])
            nt.links.new(new, mx.inputs["B"])
            outs.append(mx.outputs["Result"])
        col, rough, nor = outs
    nt.links.new(col, b.inputs["Base Color"])
    nt.links.new(rough, b.inputs["Roughness"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(nor, nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], b.inputs["Normal"])
    me.materials.append(m)
    for p in me.polygons:
        p.use_smooth = True
    return ob


def load_model(folder, src):
    path = os.path.join(folder, src, f"{src}.gltf")
    if not os.path.exists(path):
        return None
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    objs = [o for o in bpy.data.objects if o not in before and o.type == 'MESH']
    for o in objs:
        o.data.transform(o.matrix_world)
        o.matrix_world = mathutils.Matrix()
    bpy.ops.object.select_all(action='DESELECT')
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    vs = ob.data.vertices
    lo = [min(v.co[k] for v in vs) for k in range(3)]
    hi = [max(v.co[k] for v in vs) for k in range(3)]
    ob.data.transform(mathutils.Matrix.Translation((-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, -lo[2])))
    for o in [x for x in bpy.data.objects if x not in before]:
        o.hide_render = True
    return ob.data, hi[2] - lo[2]


def place(me, name, loc, yaw, scale):
    ob = bpy.data.objects.new(name, me)
    ob.location = loc
    ob.rotation_euler = (0, 0, yaw)
    ob.scale = scale
    bpy.context.scene.collection.objects.link(ob)
    return ob


def ground_at(d, x, y):
    w, h = d["w"], d["h"]
    i = min(max(int(x), 0), w - 1)
    j = min(max(int(y), 0), h - 1)
    c = d["cells"][j * w + i]
    return c[1] if c[2] == 3 else c[0], c[2]


def main():
    argv = sys.argv[sys.argv.index("--") + 1:]
    src, out = argv[0], argv[1]
    tex_dir, models_dir = arg(argv, "--tex"), arg(argv, "--models")
    cam_p, look_p = triple(arg(argv, "--cam")), triple(arg(argv, "--look"))
    grass_r = float(arg(argv, "--grass", "70"))
    bpy.ops.wm.read_factory_settings(use_empty=True)
    d = json.load(open(src))
    table = d["table"]
    # Sown fields only: wild plants of the same kinds (healroot, wild crops) stand alone in the meadow and are left out.
    every = d.get("crops", [])
    at = {(c[1], c[2]) for c in every}
    crops = [c for c in every if sum((c[1] + di, c[2] + dj) in at for di in (-1, 0, 1) for dj in (-1, 0, 1)) >= 4]
    ground(d, tex_dir, crops)
    rnd = random.Random(5)
    # Dressing pieces: shore models; driftwood as bleached logs.
    names = d["names"]
    shore = {}
    for kind, s in SHORE_MODELS.items():
        got = load_model(models_dir, s)
        if got:
            shore[kind] = got[0]
    wood = textured("driftwood", tex_dir, "brown_planks_05", 1.5, (0.75, 0.7, 0.62))
    log = None
    for p in d["pieces"]:
        kind = names[p[0]]
        x, y, z, yaw, sx, sy, sz = p[6] - d["x"], p[7] - d["y"], p[8], math.radians(p[9]), p[10], p[11], p[12]
        if kind in shore:
            place(shore[kind], kind, (x, y, z), yaw, (-sx if p[1] & 1 else sx, sy, sz))
        elif kind.startswith("Driftwood"):
            if log is None:
                bpy.ops.mesh.primitive_cylinder_add(vertices=10, radius=0.09, depth=1.4, rotation=(0, math.pi / 2, 0))
                lo = bpy.context.active_object
                lo.data.transform(mathutils.Matrix.Translation((0, 0, 0.0)))
                lo.data.materials.append(wood)
                log = lo.data
                bpy.data.objects.remove(lo)
            place(log, kind, (x, y, z + 0.08 * sz), yaw, (sx * 0.6, sx * 0.6, sx * 0.6))
    # Ground cover near the camera: grass and ferns on grass and forest cells.
    busy = {(c[1] - d["x"], c[2] - d["y"]) for c in crops} | {(f[1] - d["x"], f[2] - d["y"]) for f in d.get("fences", [])}
    cover = [load_model(models_dir, s) for s in ("grass_medium_01", "grass_medium_02", "fern_02", "shrub_01")]
    cover = [c for c in cover if c]
    for j in range(d["h"]):
        for i in range(d["w"]):
            if math.hypot(i - cam_p[0], j - cam_p[1]) > grass_r:
                continue
            g, t = ground_at(d, i, j)
            if t != 2 or g < table + 0.6 or (i, j) in busy:
                continue
            for _ in range(2):
                if rnd.random() < 0.55 and cover:
                    me = cover[0][0] if rnd.random() < 0.45 else cover[1][0] if rnd.random() < 0.6 else rnd.choice(cover)[0]
                    x, y = i + rnd.random(), j + rnd.random()
                    s = rnd.uniform(0.7, 1.3)
                    place(me, "cover", (x, y, ground_at(d, x, y)[0] - 0.03), rnd.uniform(0, 6.28), (s, s, s))
    # Crops in their fields, scaled by growth.
    crop_models = {}
    for c in crops:
        model, size = CROP_MODELS.get(c[0], ("grass_medium_01", 1.0))
        if model not in crop_models:
            crop_models[model] = load_model(models_dir, model)
        got = crop_models[model]
        if not got or math.hypot(c[1] - d["x"] - cam_p[0], c[2] - d["y"] - cam_p[1]) > grass_r * 1.6:
            continue
        me, height = got
        s = size * (0.35 + 0.65 * c[3])
        for k in range(2):
            x, y = c[1] - d["x"] + 0.25 + 0.5 * k, c[2] - d["y"] + 0.5 + rnd.uniform(-0.1, 0.1)
            place(me, c[0], (x, y, ground_at(d, x, y)[0] - 0.02), rnd.uniform(0, 6.28), (s, s, s))
    # Wild trees and bushes: trees out to 300 m, bushes within the cover radius.
    plant_models = {}
    for c in d.get("plants", []):
        name = c[0]
        if name in PLANT_MODELS:
            model, full = PLANT_MODELS[name]
        elif name.startswith("Plant_Tree"):
            model, full = TREE_FALLBACK
        else:
            continue
        x, y = c[1] - d["x"] + 0.5, c[2] - d["y"] + 0.5
        far = math.hypot(x - cam_p[0], y - cam_p[1])
        if far > (300 if full > 3 else grass_r * 1.5):
            continue
        if model not in plant_models:
            plant_models[model] = palm_mesh(tex_dir) if model == "palm" else load_model(models_dir, model)
        got = plant_models[model]
        if not got:
            continue
        me, height = got
        s = full * (0.3 + 0.7 * c[3]) / max(height, 0.01)
        place(me, name, (x, y, ground_at(d, x, y)[0] - 0.05), rnd.uniform(0, 6.28), (s, s, s))
    # Fences (posts and rails) and walls, in planks.
    planks = textured("planks", tex_dir, "brown_planks_05", 2.0)
    stone = textured("wall", tex_dir, "cliff_side", 3.0, (0.85, 0.82, 0.78))
    fence_cells = {(f[1], f[2]) for f in d.get("fences", [])}
    def box_mesh(name, mat):
        bpy.ops.mesh.primitive_cube_add(size=1)
        o = bpy.context.active_object
        o.data.materials.append(mat)
        me = o.data
        me.name = name
        bpy.data.objects.remove(o)
        return me
    cube_wall, cube_wood = box_mesh("wallBox", stone), box_mesh("woodBox", planks)
    for f in d.get("fences", []):
        x, y = f[1] - d["x"] + 0.5, f[2] - d["y"] + 0.5
        g = ground_at(d, x, y)[0]
        if f[0] in ("Wall", "Door"):
            if f[0] == "Wall":
                place(cube_wall, "wall", (x, y, g + 1.5), 0, (1, 1, 3))
            else:
                place(cube_wall, "lintel", (x, y, g + 2.6), 0, (1, 1, 0.8))
        else:
            place(cube_wood, "post", (x, y, g + 0.55), 0, (0.12, 0.12, 1.1))
            along_x = (f[1] - 1, f[2]) in fence_cells or (f[1] + 1, f[2]) in fence_cells
            for hgt in (0.45, 0.9):
                place(cube_wood, "rail", (x, y, g + hgt), 0, (1.0, 0.05, 0.1) if along_x else (0.05, 1.0, 0.1))
    # Fence rails run along the row or the column: turn each by its neighbours (cheap: both ways where both have fence).
    # Water: a box from deep under the sea to the table, clear with a turquoise absorption.
    # It runs far out past the region on the sea side (+X) and along the shore, so the sea meets the sky.
    bpy.ops.mesh.primitive_cube_add(size=1, location=(d["w"] / 2 + 1500, d["h"] / 2, table - 6))
    water = bpy.context.active_object
    water.scale = (d["w"] + 3000, d["h"] + 3000, 12)
    wm = bpy.data.materials.new("water")
    nt = wm.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (1, 1, 1, 1)
    b.inputs["Roughness"].default_value = 0.03
    b.inputs["Transmission Weight"].default_value = 1.0
    b.inputs["IOR"].default_value = 1.333
    wave = nt.nodes.new("ShaderNodeTexNoise")
    wave.inputs["Scale"].default_value = 1.2
    wave.inputs["Detail"].default_value = 6
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.18
    nt.links.new(wave.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], b.inputs["Normal"])
    vol = nt.nodes.new("ShaderNodeVolumeAbsorption")
    vol.inputs["Color"].default_value = (0.2, 0.78, 0.76, 1)
    vol.inputs["Density"].default_value = 0.4
    nt.links.new(vol.outputs[0], nt.nodes["Material Output"].inputs["Volume"])
    water.data.materials.append(wm)
    # Sky and sun.
    world = bpy.data.worlds.new("w")
    bpy.context.scene.world = world
    sky = world.node_tree.nodes.new("ShaderNodeTexSky")
    try:
        sky.sky_type = 'NISHITA'
    except TypeError:
        pass
    sky.sun_elevation = math.radians(38)
    sky.sun_rotation = math.radians(200)
    world.node_tree.links.new(sky.outputs["Color"], world.node_tree.nodes["Background"].inputs["Color"])
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.35
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", 'SUN'))
    sun.data.energy = 3.2
    sun.data.angle = math.radians(1.5)
    sun.rotation_euler = (math.radians(52), 0, math.radians(200))
    bpy.context.scene.collection.objects.link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    bpy.context.scene.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    cam.location = (cam_p[0], cam_p[1], table + cam_p[2])
    target = mathutils.Vector((look_p[0], look_p[1], table + look_p[2]))
    cam.rotation_euler = (target - cam.location).to_track_quat('-Z', 'Y').to_euler()
    cam.data.lens = float(arg(argv, "--lens", "24"))
    cam.data.clip_end = 5000
    s = bpy.context.scene
    s.render.engine = 'CYCLES'
    s.cycles.samples = int(arg(argv, "--samples", "48"))
    s.cycles.use_denoising = True
    s.cycles.max_bounces = 6
    s.view_settings.view_transform = 'AgX'
    s.view_settings.exposure = float(arg(argv, "--exposure", "-1.3"))
    s.render.resolution_x, s.render.resolution_y = 1280, 720
    s.render.image_settings.file_format = 'JPEG'
    s.render.filepath = out
    bpy.ops.render.render(write_still=True)


main()
