"""Build menu icons rendered from simple models with scanned (Poly Haven, CC0) textures, in the look of the painted ones.

    blender -b -P tools/ui/render_build_icons.py -- <texture folder> <output folder> [icon ...]

The texture folder holds <asset>.jpg (1k diffuse) for every name in TEXTURES. docs/design/build-menu.md, "Icons".
"""
import math
import random
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

ARGS = sys.argv[sys.argv.index("--") + 1:]
TEX, OUT, ONLY = Path(ARGS[0]), Path(ARGS[1]), set(ARGS[2:])
TEXTURES = {"bark": "bark_brown_02", "planks": "weathered_planks", "wood": "wood_table_worn", "concrete": "concrete_floor_02",
            "asphalt": "asphalt_02", "gravel": "gravelly_sand", "grass": "leafy_grass", "earth": "brown_mud_leaves_01",
            "metal": "metal_plate", "plaster": "concrete_floor_worn_001", "pavers": "concrete_pavers"}
MATERIALS = {}


def material(name, texture=None, colour=(1, 1, 1), size=1.0, rough=0.8, metal=0.0, bump=0.35, gain=1.0, glass=False, blend=0.0):
    if name in MATERIALS:
        return MATERIALS[name]
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    shader = nodes["Principled BSDF"]
    shader.inputs["Roughness"].default_value = rough
    shader.inputs["Metallic"].default_value = metal
    if texture:
        coords = nodes.new("ShaderNodeTexCoord")
        mapping = nodes.new("ShaderNodeMapping")
        mapping.inputs["Scale"].default_value = (1 / size,) * 3
        image = nodes.new("ShaderNodeTexImage")
        image.image = bpy.data.images.load(str(TEX / (TEXTURES[texture] + ".jpg")), check_existing=True)
        image.projection, image.projection_blend = "BOX", 0.2
        links.new(coords.outputs["Object"], mapping.inputs[0])
        links.new(mapping.outputs[0], image.inputs[0])
        mix = nodes.new("ShaderNodeMix")
        mix.data_type, mix.blend_type = "RGBA", "MULTIPLY"
        mix.inputs[0].default_value = 1.0
        links.new(image.outputs[0], mix.inputs[6])
        mix.inputs[7].default_value = (*[c * gain for c in colour], 1)
        flat = nodes.new("ShaderNodeMix")  # towards one colour, for paint and the like that keep only some grain
        flat.data_type = "RGBA"
        flat.inputs[0].default_value = blend
        links.new(mix.outputs[2], flat.inputs[6])
        flat.inputs[7].default_value = (*colour, 1)
        links.new(flat.outputs[2], shader.inputs["Base Color"])
        node = nodes.new("ShaderNodeBump")
        node.inputs["Strength"].default_value = bump
        node.inputs["Distance"].default_value = 0.03
        links.new(image.outputs[0], node.inputs["Height"])
        links.new(node.outputs[0], shader.inputs["Normal"])
    else:
        shader.inputs["Base Color"].default_value = (*colour, 1)
    if glass:
        shader.inputs["Emission Color"].default_value = (*colour, 1)
        shader.inputs["Emission Strength"].default_value = 0.35
    MATERIALS[name] = mat
    return mat


def finish(obj, mat, bevel=0.02, segments=2):
    obj.data.materials.append(mat)
    if bevel:
        mod = obj.modifiers.new("bevel", "BEVEL")
        mod.width, mod.segments, mod.limit_method = bevel, segments, "ANGLE"
    for poly in obj.data.polygons:
        poly.use_smooth = True
    mod = obj.modifiers.new("wn", "WEIGHTED_NORMAL")
    mod.keep_sharp = True
    return obj


def box(at, size, mat, bevel=0.02, turn=(0, 0, 0)):
    bpy.ops.mesh.primitive_cube_add(size=1, location=at, rotation=turn)
    obj = bpy.context.object
    obj.scale = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(obj, mat, bevel)


def rod(a, b, radius, mat, bevel=0.01, sides=20, end=None):
    a, b = Vector(a), Vector(b)
    way = b - a
    bpy.ops.mesh.primitive_cylinder_add(vertices=sides, radius=radius, depth=way.length, location=(a + b) / 2,
                                        rotation=way.to_track_quat("Z", "Y").to_euler())
    obj = finish(bpy.context.object, mat, bevel)
    if end:
        obj.data.materials.append(end)
        for poly in obj.data.polygons:
            if abs(poly.normal.z) > 0.9:
                poly.material_index = 1
    return obj


def lump(at, radius, mat, seed, flat=0.7):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=radius, location=at)
    obj = bpy.context.object
    rng = random.Random(seed)
    for vertex in obj.data.vertices:
        vertex.co *= rng.uniform(0.82, 1.12)
        vertex.co.z *= flat
    obj.rotation_euler.z = rng.uniform(0, 6)
    obj.data.materials.append(mat)
    return obj


def slab(points, low, high, mat, bevel=0.015):
    """A flat piece with the outline `points` (x, y), from `low` to `high`."""
    n = len(points)
    mesh = bpy.data.meshes.new("slab")
    verts = [(x, y, low) for x, y in points] + [(x, y, high) for x, y in points]
    faces = [tuple(range(n - 1, -1, -1)), tuple(range(n, 2 * n))] + [(i, (i + 1) % n, (i + 1) % n + n, i + n) for i in range(n)]
    mesh.from_pydata(verts, [], faces)
    mesh.validate()
    obj = bpy.data.objects.new("slab", mesh)
    bpy.context.collection.objects.link(obj)
    return finish(obj, mat, bevel)


def tuft(at, seed, mat, height=0.22):
    rng = random.Random(seed)
    for _ in range(9):
        angle, lean = rng.uniform(0, 6.28), rng.uniform(0.02, 0.12)
        tip = (at[0] + math.cos(angle) * lean * 1.4, at[1] + math.sin(angle) * lean * 1.4, at[2] + height * rng.uniform(0.6, 1.1))
        bpy.ops.mesh.primitive_cone_add(vertices=4, radius1=0.028, radius2=0.002, depth=height)
        obj = bpy.context.object
        way = Vector(tip) - Vector(at)
        obj.location = Vector(at) + way / 2 + Vector((math.cos(angle), math.sin(angle), 0)) * 0.03
        obj.rotation_euler = way.to_track_quat("Z", "Y").to_euler()
        obj.data.materials.append(mat)


# ---- Materials ----
def bark(): return material("bark", "bark", (0.95, 0.66, 0.42), 0.9, bump=0.9, gain=1.9)
def cut(): return material("cut", "wood", (0.8, 0.52, 0.27), 0.5, gain=2.6, blend=0.3)
def plank(): return material("plank", "planks", (1.0, 0.62, 0.34), 1.3, bump=0.6, gain=2.3)
def steel(): return material("steel", "metal", (0.75, 0.78, 0.8), 0.9, rough=0.42, metal=0.55, gain=1.8, blend=0.25)
def dark(): return material("dark", "metal", (0.14, 0.15, 0.16), 0.9, rough=0.5, metal=0.4, blend=0.3)
def concrete(): return material("concrete", "concrete", (0.82, 0.88, 1.0), 1.6, gain=1.45, bump=0.5)
def asphalt(): return material("asphalt", "asphalt", (0.85, 0.88, 0.95), 0.9, gain=0.95, bump=0.7)
def gravel(): return material("gravel", "gravel", (1.0, 0.86, 0.66), 0.9, gain=1.7, bump=0.9)
def grass(): return material("grass", "grass", (0.62, 0.86, 0.4), 0.8, gain=1.5, bump=0.9)
def blades(): return material("blades", "grass", (0.24, 0.42, 0.1), 0.8, blend=0.7)
def earth(): return material("earth", "earth", (1.0, 0.75, 0.52), 0.9, gain=1.7, bump=0.9)
def kerb(): return material("kerb", "plaster", (0.85, 0.84, 0.8), 0.8, gain=1.0, blend=0.2)
def white(): return material("white", "plaster", (0.95, 0.94, 0.88), 0.5, gain=1.3, blend=0.45)
def yellow(): return material("yellow", "plaster", (1.0, 0.68, 0.1), 0.5, gain=1.3, blend=0.45)
def glass(): return material("glass", None, (0.05, 0.2, 0.26), rough=0.12, glass=True)
def shine(): return material("shine", None, (0.32, 0.55, 0.62), rough=0.2, glass=True)


def paver(shade):
    return material(f"paver{shade}", "concrete", [(0.78, 0.82, 0.92), (0.64, 0.68, 0.78), (0.92, 0.9, 0.92), (0.72, 0.77, 0.9)][shade], 1.0, gain=1.25, bump=0.5)


# ---- The icons ----
def logwall():
    for i in range(5):
        z = 0.2 + i * 0.36
        lean = 0.05 * (-1) ** i
        rod((-1.35 + lean, 0, z), (1.35 + lean, 0, z), 0.19, bark(), 0.02, 24, cut())
        if i < 4:
            for x in (-1.02, 1.02):
                rod((x, -0.42, z + 0.18), (x, 0.42, z + 0.18), 0.17, bark(), 0.02, 24, cut())
    for x, s in ((-1.25, 1), (-0.6, 2), (0.5, 3), (1.2, 4)):
        tuft((x, -0.3, 0), s, blades(), 0.3)


def wallladder():
    for z in range(4):
        for x in range(2):
            off = 0.36 if z % 2 else 0
            box((-0.75 + x * 1.0 + off, 0.2, 0.28 + z * 0.56), (0.96, 0.3, 0.52), paver((z + x * 2) % 4), 0.05)
    for x in (-0.36, 0.36):
        rod((x, -0.22, 0.02), (x, -0.22, 2.55), 0.065, steel(), 0.01)
        for z in (0.4, 1.95):
            box((x, -0.06, z), (0.16, 0.26, 0.1), dark(), 0.02)
    for i in range(7):
        rod((-0.36, -0.22, 0.25 + i * 0.35), (0.36, -0.22, 0.25 + i * 0.35), 0.05, steel(), 0.005)


def pane(x0, x1, z0, z1, y=0.0):
    box(((x0 + x1) / 2, y, (z0 + z1) / 2), (x1 - x0, 0.04, z1 - z0), glass(), 0.0)
    w = min(x1 - x0, z1 - z0)
    for at, thick in ((0.3, 0.12), (0.52, 0.05)):
        cx, cz = x0 + (x1 - x0) * at, (z0 + z1) / 2
        t = w * thick
        slab([(-t, -w * 0.38), (t, -w * 0.38), (t + w * 0.22, w * 0.38), (-t + w * 0.22, w * 0.38)], 0, 0.006, shine(), 0).matrix_world = \
            Matrix.Translation((cx, y - 0.025, cz)) @ Matrix.Rotation(math.pi / 2, 4, "X")


def frame(x0, x1, z0, z1, thick, mat, y=0.0, deep=0.16):
    for x in (x0 + thick / 2, x1 - thick / 2):
        box((x, y, (z0 + z1) / 2), (thick, deep, z1 - z0), mat, 0.02)
    for z in (z0 + thick / 2, z1 - thick / 2):
        box(((x0 + x1) / 2, y, z), (x1 - x0 - thick * 1.6, deep, thick), mat, 0.02)


def base(width):
    box((0, 0, 0.13), (width, 0.34, 0.26), concrete(), 0.03)


def bolts(places, y=-0.1):
    for x, z in places:
        rod((x, y, z), (x, y - 0.03, z), 0.035, dark(), 0.005, 8)


def glasswall():
    base(2.3)
    frame(-1.1, 1.1, 0.26, 2.2, 0.13, steel())
    box((0, 0, 1.23), (0.09, 0.14, 1.8), steel(), 0.02)
    box((0, 0, 1.45), (2.0, 0.13, 0.08), steel(), 0.02)
    for x0, x1 in ((-0.98, -0.04), (0.04, 0.98)):
        pane(x0, x1, 0.38, 1.42)
        pane(x0, x1, 1.48, 2.08)
    bolts([(x, z) for x in (-1.035, 1.035) for z in (0.33, 1.45, 2.13)])
    tuft((-1.0, -0.25, 0), 3, blades(), 0.3)
    tuft((0.95, -0.25, 0), 5, blades(), 0.26)


def leaf(x0, x1, hinge):
    frame(x0, x1, 0.12, 2.1, 0.12, steel(), -0.03)
    box(((x0 + x1) / 2, -0.03, 0.42), (x1 - x0 - 0.2, 0.08, 0.5), steel(), 0.02)
    pane(x0 + 0.1, x1 - 0.1, 0.68, 2.0, -0.03)
    grip = x1 - 0.07 if hinge < 0 else x0 + 0.07
    rod((grip, -0.2, 0.85), (grip, -0.2, 1.35), 0.035, dark(), 0.005)
    for z in (0.9, 1.3):
        rod((grip, -0.2, z), (grip, -0.08, z), 0.025, dark(), 0.0)
    for z in (0.4, 1.8):
        box((x0 + 0.03 if hinge < 0 else x1 - 0.03, -0.14, z), (0.08, 0.06, 0.2), dark(), 0.01)


def glassdoor():
    box((0, 0, 0.06), (1.7, 0.5, 0.12), concrete(), 0.03)
    frame(-0.78, 0.78, 0.1, 2.3, 0.17, dark(), 0.02, 0.24)
    leaf(-0.6, 0.6, -1)


def glassdoubledoor():
    box((0, 0, 0.06), (2.5, 0.5, 0.12), concrete(), 0.03)
    frame(-1.2, 1.2, 0.1, 2.3, 0.17, dark(), 0.02, 0.24)
    leaf(-1.02, -0.01, -1)
    leaf(0.01, 1.02, 1)


def concretefloor():
    for x in (-0.5, 0.5):
        for y in (-0.5, 0.5):
            box((x, y, 0), (0.985, 0.985, 0.3), concrete(), 0.025)
            for dx in (-0.36, 0.36):
                for dy in (-0.36, 0.36):
                    rod((x + dx, y + dy, 0.13), (x + dx, y + dy, 0.153), 0.03, dark(), 0.0, 12)


def pavedtile():
    rng = random.Random(4)
    box((0, 0, -0.06), (1.98, 1.98, 0.2), dark(), 0.02)
    for row in range(6):
        y = -0.835 + row * 0.334
        x = -1.0
        edge = 0.33 if row % 2 else 0.0
        cells = ([0.334] if row % 2 else []) + [0.667] * (2 if row % 2 else 3) + ([0.334] if row % 2 else [])
        for size in cells:
            box((x + size / 2, y, 0.03 + rng.uniform(0, 0.018)), (size - 0.03, 0.305, 0.24), paver(rng.randrange(4)), 0.025)
            x += size


def ground(top, half=1.0):
    box((0, 0, -0.17), (2 * half, 2 * half, 0.2), earth(), 0.02)
    return box((0, 0, -0.04), (2 * half, 2 * half, 0.1), top, 0.02)


def strip(x0, x1, z, mat, bevel=0.006, y0=-1.0, y1=1.0):
    return box(((x0 + x1) / 2, (y0 + y1) / 2, z / 2), (x1 - x0, y1 - y0, abs(z) + 0.02), mat, bevel)


def road(half, pave):
    ground(grass() if half + pave < 0.98 else earth())
    strip(-half, half, 0.05, asphalt())
    if pave:
        for side in (-1, 1):
            strip(*sorted((side * half, side * (half + 0.06))), 0.13, kerb(), 0.012)
            for i in range(6):
                y0 = -1.0 + i / 3
                strip(*sorted((side * (half + 0.07), side * (half + pave))), 0.11, paver((i + (side > 0) * 2) % 4), 0.012, y0 + 0.008, y0 + 0.325)


def dashes(x, mat, count=3, width=0.05, length=0.36):
    for i in range(count):
        y = -1 + (i + 0.5) * 2 / count
        strip(x - width / 2, x + width / 2, 0.063, mat, 0.0, y - length / 2, y + length / 2)


def edge_tufts(places):
    for i, (x, y) in enumerate(places):
        tuft((x, y, 0.0), i + 11, blades(), 0.2)


def road_track():
    ground(grass())
    strip(-0.5, 0.5, 0.03, gravel())
    for x in (-0.27, 0.27):
        strip(x - 0.09, x + 0.09, 0.038, earth(), 0.0)
    rng = random.Random(2)
    for i in range(16):
        lump((rng.choice((-1, 1)) * rng.uniform(0.44, 0.56), rng.uniform(-0.95, 0.95), 0.03), rng.uniform(0.03, 0.06), paver(i % 4), i)
    edge_tufts([(-0.8, -0.7), (-0.75, 0.3), (0.8, -0.3), (0.85, 0.65), (-0.85, 0.85), (0.0, 0.3), (0.02, -0.5)])


def road_street():
    road(0.42, 0.34)
    edge_tufts([(-0.9, -0.5), (-0.9, 0.5), (0.9, -0.1), (0.9, 0.8)])


def road_road():
    road(0.62, 0.36)
    dashes(0, white())
    for x in (-0.55, 0.55):
        strip(x - 0.018, x + 0.018, 0.063, white(), 0.0)


def road_avenue():
    road(0.82, 0.17)
    for x in (-0.035, 0.035):
        strip(x - 0.014, x + 0.014, 0.063, yellow(), 0.0)
    for x in (-0.42, 0.42):
        dashes(x, white(), 4, 0.04, 0.26)
    for x in (-0.76, 0.76):
        strip(x - 0.014, x + 0.014, 0.063, white(), 0.0)


def road_footpath():
    ground(grass())
    rng = random.Random(8)
    for row in range(9):
        for col in range(2 if row % 2 else 3):
            widths = [0.44, 0.44] if row % 2 else [0.21, 0.44, 0.21]
            x = -0.45 + sum(widths[:col]) + 0.01 * col
            y = -1 + row * 0.2222
            strip(x + 0.008, x + widths[col] - 0.008, 0.05 + rng.uniform(0, 0.02), paver(rng.randrange(4)), 0.012, y + 0.01, y + 0.212)
    edge_tufts([(-0.7, -0.7), (-0.75, 0.2), (0.7, -0.35), (0.72, 0.6), (-0.6, 0.8), (0.85, 0.1), (0.8, -0.85)])


def road_crossing():
    road(0.72, 0.26)
    for i in range(6):
        x = -0.6 + i * 0.24
        strip(x - 0.065, x + 0.065, 0.064, white(), 0.0, -0.5, 0.5)


def cone(at):
    orange = material("orange", "plaster", (1.0, 0.27, 0.04), 0.5, gain=1.2, blend=0.4)
    box((at[0], at[1], at[2] + 0.025), (0.36, 0.36, 0.05), orange, 0.012)
    for z, r0, r1, mat in ((0.05, 0.14, 0.108, orange), (0.2, 0.108, 0.076, white()), (0.35, 0.076, 0.03, orange)):
        bpy.ops.mesh.primitive_cone_add(vertices=24, radius1=r0, radius2=r1, depth=0.152, location=(at[0], at[1], at[2] + z + 0.075))
        finish(bpy.context.object, mat, 0)


def ragged(cx, cy, r, seed, n=13, squash=1.0):
    rng = random.Random(seed)
    return [(cx + math.cos(i * 6.283 / n) * r * rng.uniform(0.78, 1.15), cy + math.sin(i * 6.283 / n) * r * squash * rng.uniform(0.78, 1.15)) for i in range(n)]


def road_repair():
    road(0.72, 0.26)
    slab(ragged(-0.1, 0.42, 0.36, 5), 0.0, 0.068, gravel(), 0.0)
    slab(ragged(-0.1, 0.42, 0.28, 6), 0.0, 0.074, earth(), 0.0)
    fresh = material("fresh", "asphalt", (0.3, 0.32, 0.36), 0.7, gain=0.8, bump=0.6)
    slab([(-0.42, -0.72), (0.42, -0.72), (0.42, -0.1), (-0.42, -0.1)], 0.0, 0.085, fresh, 0.012)
    for i, (x, y) in enumerate(((-0.4, 0.62), (0.18, 0.62), (0.2, 0.25), (-0.35, 0.18), (-0.05, 0.75))):
        lump((x, y, 0.09), 0.06, asphalt(), i + 3)
    cone((0.5, 0.05, 0.06))
    cone((-0.52, -0.02, 0.06))


def road_remove():
    ground(earth())
    # The far half still lies; the near half is broken up.
    line = [(-0.72, 1.0), (-0.72, 0.1), (-0.5, -0.02), (-0.3, 0.14), (-0.08, -0.08), (0.16, 0.12), (0.36, -0.05), (0.55, 0.1), (0.72, 0.0), (0.72, 1.0)]
    slab(line, 0.0, 0.16, asphalt(), 0.012)
    strip(-0.025, 0.025, 0.156, white(), 0.0, 0.3, 0.8)
    rng = random.Random(9)
    for i, (x, y, t) in enumerate(((-0.45, -0.32, 0.35), (0.05, -0.42, -0.3), (0.5, -0.3, 0.3), (-0.62, -0.75, -0.2), (0.62, -0.75, 0.25))):
        piece = slab(ragged(0, 0, 0.19, i + 20, 7), 0.0, 0.1, asphalt(), 0.012)
        piece.location = (x, y, 0.06)
        piece.rotation_euler = (t, rng.uniform(-0.25, 0.25), rng.uniform(0, 3))
    for i in range(14):
        lump((rng.uniform(-0.85, 0.85), rng.uniform(-0.9, -0.1), 0.03), rng.uniform(0.025, 0.055), paver(i % 4), i)
    # A pickaxe lying across it.
    a, b = Vector((-0.62, -0.62, 0.3)), Vector((0.5, 0.3, 0.52))
    rod(a, b, 0.05, plank(), 0.01, 16)
    way = (b - a).normalized()
    side = way.cross(Vector((0, 0, 1))).normalized()
    head = b - way * 0.1
    top, bottom = [], []
    for i in range(-8, 9):
        t = i / 8
        middle = head + side * t * 0.6 - way * (t * t) * 0.2
        half = 0.075 * (1.0 - abs(t) ** 1.5) + 0.008
        top.append(middle + way * half)
        bottom.append(middle - way * half)
    outline = top + bottom[::-1]
    up = side.cross(way).normalized()
    up = up if up.z > 0 else -up
    n = len(outline)
    mesh = bpy.data.meshes.new("head")
    mesh.from_pydata([p - up * 0.05 for p in outline] + [p + up * 0.05 for p in outline], [],
                     [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))] + [(i, i + n, (i + 1) % n + n, (i + 1) % n) for i in range(n)])
    pick = bpy.data.objects.new("head", mesh)
    bpy.context.collection.objects.link(pick)
    finish(pick, steel(), 0.012)


def removeceilingtool():
    # A room's corner seen from outside: the ceiling's planks half taken away, the beams bare.
    for i in range(4):
        for z in range(2):
            box((-0.9 + i * 0.6, 0.93, 0.16 + z * 0.3), (0.58, 0.18, 0.29), paver((i + z) % 4), 0.03)
            box((0.93, -0.9 + i * 0.6, 0.16 + z * 0.3), (0.18, 0.58, 0.29), paver((i + z + 1) % 4), 0.03)
            box((-0.93, -0.9 + i * 0.6, 0.16 + z * 0.3), (0.18, 0.58, 0.29), paver((i + z + 2) % 4), 0.03)
            box((-0.9 + i * 0.6, -0.93, 0.16 + z * 0.3), (0.58, 0.18, 0.29), paver((i + z + 3) % 4), 0.03)
    box((0, 0, 0.0), (1.8, 1.8, 0.06), dark(), 0)
    for i in range(4):
        rod((-1.02, -0.72 + i * 0.48, 0.66), (1.02, -0.72 + i * 0.48, 0.66), 0.065, bark(), 0.01, 12, cut())
    for i in range(4):
        long = (2.0, 2.0, 1.72, 1.3)[i]
        box((-0.86 + i * 0.27, 1.0 - long / 2, 0.76), (0.25, long, 0.06), plank(), 0.012)
    red = material("red", "plaster", (0.9, 0.1, 0.05), 0.5, gain=1.2, blend=0.5)
    arrow = [(-0.09, 0), (0.09, 0), (0.09, 0.34), (0.24, 0.34), (0, 0.64), (-0.24, 0.34), (-0.09, 0.34)]
    board = box((0.52, -0.62, 0.84), (0.25, 0.95, 0.06), plank(), 0.012, (0.25, 0.1, 0.45))
    board.location.z += 0.05


VIEWS = {"front": (-90, 9), "side": (-62, 14), "iso": (-45, 40)}
ICONS = {
    "build_logwall": (logwall, "side"), "build_wallladder": (wallladder, "side"), "build_glasswall": (glasswall, "front"),
    "build_glassdoor": (glassdoor, "front"), "build_glassdoubledoor": (glassdoubledoor, "front"),
    "build_concrete": (concretefloor, "iso"), "build_pavedtile": (pavedtile, "iso"), "build_removeceilingtool": (removeceilingtool, "iso"),
    "road_track": (road_track, "iso"), "road_street": (road_street, "iso"), "road_road": (road_road, "iso"),
    "road_avenue": (road_avenue, "iso"), "road_footpath": (road_footpath, "iso"), "road_crossing": (road_crossing, "iso"),
    "road_repair": (road_repair, "iso"), "road_remove": (road_remove, "iso"),
}


def render(name, make, view):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    MATERIALS.clear()
    make()
    bpy.context.view_layer.update()
    scene = bpy.context.scene
    turn, up = (math.radians(a) for a in VIEWS[view])
    way = Vector((math.cos(turn) * math.cos(up), math.sin(turn) * math.cos(up), math.sin(up)))
    look = (-way).to_track_quat("-Z", "Y")
    right, over = look @ Vector((1, 0, 0)), look @ Vector((0, 1, 0))
    corners = []
    deps = bpy.context.evaluated_depsgraph_get()
    for obj in scene.objects:
        if obj.type == "MESH":
            shown = obj.evaluated_get(deps)
            corners += [obj.matrix_world @ v.co for v in shown.data.vertices]
    xs, ys = [c.dot(right) for c in corners], [c.dot(over) for c in corners]
    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    scene.collection.objects.link(camera)
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = max(max(xs) - min(xs), max(ys) - min(ys)) * 1.09
    camera.rotation_euler = look.to_euler()
    camera.location = right * (max(xs) + min(xs)) / 2 + over * (max(ys) + min(ys)) / 2 + way * 20
    scene.camera = camera
    for energy, angle, size in ((4.2, (math.radians(42), math.radians(-28), turn + math.pi / 2), 0.05), (1.3, (math.radians(60), math.radians(40), turn + math.pi / 2), 0.4)):
        light = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
        light.data.energy, light.data.angle, light.rotation_euler = energy, size, angle
        scene.collection.objects.link(light)
    world = bpy.data.worlds.new("world")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.75, 0.85, 1, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.55
    scene.world = world
    scene.render.engine = "CYCLES"
    scene.cycles.samples, scene.cycles.use_denoising, scene.cycles.max_bounces = 24, True, 3
    scene.render.film_transparent = True
    scene.render.resolution_x = scene.render.resolution_y = 480
    scene.view_settings.view_transform = "Standard"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.filepath = str(OUT / f"{name}.png")
    bpy.ops.render.render(write_still=True)


OUT.mkdir(parents=True, exist_ok=True)
for icon, (make_it, seen_from) in ICONS.items():
    if not ONLY or icon in ONLY:
        render(icon, make_it, seen_from)
