#!/usr/bin/env python3
"""What people hold while they smoke, drink or take a drug (docs/design/smoking.md): modelled here, covered with the scanned
materials both games share (project files materials/textures).

  blender -b --factory-startup -P tools/smoking/props.py -- <materials/textures folder> <out folder> [Name ...]

Writes <out>/<Name>/<Name>.glb and preview_34.png, which tools/codex_prep.py reads like a Codex model. In the hand: the origin where
it is held, +X along it, +Z up. Where the lips and the lit end are stands in data/defs/Rules/WorkTools.json `motionTools`.
"""
import math
import os
import sys

import bpy
from mathutils import Vector, noise

TEX, OUT, *ONLY = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
SIZE = 512  # a picture covers a few centimetres
SRC = f"{OUT}/src"
os.makedirs(SRC, exist_ok=True)

# slot: (shared material, metres its picture covers on so small a thing, colour over it, metal, rough x, glows)
LOOKS = {
    "RollPaper": ("Plaster", .03, (1.0, .985, .94), 0, 1.0), "RollCard": ("Cardboard", .05, (1.0, .9, .78), 0, 1.0),
    "Ash": ("Plaster", .03, (.50, .49, .48), 0, 1.1), "Ember": ("Coal", .018, (1.3, .8, .6), 0, 1.0), "Char": ("Coal", .03, (.5, .45, .42), 0, 1.1),
    "Briar": ("Rosewood", .09, (1.25, .95, .8), 0, .6), "Vulcanite": ("Horn", .07, (.16, .13, .12), 0, .55), "Band": ("Brass", .06, (1, 1, 1), 1, 1.0),
    "BrownGlass": ("Glaze", .16, (.34, .17, .04), 0, .3), "Label": ("Paper", .07, (1.0, .93, .74), 0, 1.0), "LabelInk": ("Cloth", .05, (.34, .09, .06), 0, 1.0),
    "TeaGlaze": ("Pottery", .12, (1, 1, 1), 0, .7), "TeaDip": ("Glaze", .07, (.80, .86, .74), 0, .6), "TeaFoot": ("Clay", .08, (1, 1, 1), 0, 1.0), "Tea": ("Liquid", .1, (.42, .22, .07), 0, .5),
    "InjectSteel": ("SteelBrushed", .07, (1, 1, 1), 1, 1.0), "InjectGrip": ("Rubber", .05, (1, 1, 1), 0, 1.0), "InjectGlass": ("Glaze", .08, (.95, .42, .08), 0, .35),
    "HoseCord": ("Cloth", .035, (.42, .10, .09), 0, 1.0), "HoseThread": ("Cloth", .02, (.86, .66, .26), 0, .9),
    "CapsuleA": ("Porcelain", .03, (.72, .10, .07), 0, .8), "CapsuleB": ("Porcelain", .03, (1, .97, .9), 0, .8),
}


def material(slot):
    source, _, tint, metal, rough = LOOKS[slot]
    import numpy as np
    m = bpy.data.materials.new(slot)
    m.use_nodes = True
    n, k = m.node_tree.nodes, m.node_tree.links
    b = next(x for x in n if x.type == "BSDF_PRINCIPLED")

    def picture(kind, change, data):
        path = f"{SRC}/{slot}_{kind}.png"
        if not os.path.exists(path):
            i = bpy.data.images.load(f"{TEX}/T_KD_{source}_{kind}.jpg")
            i.scale(SIZE, SIZE)
            a = np.empty(SIZE * SIZE * 4, np.float32)
            i.pixels.foreach_get(a)
            a = a.reshape(-1, 4)
            change(a)
            o = bpy.data.images.new(f"{slot}_{kind}", SIZE, SIZE)
            o.pixels.foreach_set(np.clip(a, 0, 1).ravel())
            o.filepath_raw, o.file_format = path, "PNG"
            o.save()
        t = n.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(path)
        if data:
            t.image.colorspace_settings.name = "Non-Color"
        return t

    def coloured(a):
        a[:, :3] *= tint

    def gloss(a):
        a[:, 1] *= rough
        a[:, 2] = metal
    k.new(picture("BaseColor", coloured, False).outputs[0], b.inputs["Base Color"])
    orm = n.new("ShaderNodeSeparateColor")
    k.new(picture("ORM", gloss, True).outputs[0], orm.inputs[0])
    k.new(orm.outputs["Green"], b.inputs["Roughness"])
    k.new(orm.outputs["Blue"], b.inputs["Metallic"])
    nm = n.new("ShaderNodeNormalMap")
    k.new(picture("Normal", lambda a: None, True).outputs[0], nm.inputs["Color"])
    k.new(nm.outputs[0], b.inputs["Normal"])
    if slot == "Ember":
        e = picture("BaseColor", coloured, False)
        k.new(e.outputs[0], b.inputs["Emission Color"])
        b.inputs["Emission Strength"].default_value = 1.0
    return m


made, parts = {}, []


def tube(points, radii, sides, slot, caps=True, lump=0.0, wrinkle=None, start=0):
    """A round bar through the points. `lump`: how far its skin wanders, metres; `wrinkle(along 0..1, round 0..1)`: more of that."""
    size = LOOKS[slot][1]
    pts = [Vector(p) for p in points]
    along, verts, faces, uvs, side, was = 0.0, [], [], [], None, None
    for i, (p, r) in enumerate(zip(pts, radii)):
        d = pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]
        if d.length < 1e-9:
            d = Vector((1, 0, 0))
        d.normalize()
        side = (side - d * side.dot(d)).normalized() if side else d.cross(Vector((0, 1, 0)) if abs(d.y) < .9 else Vector((1, 0, 0))).normalized()
        up = side.cross(d)
        up = -up if was and up.dot(was) < 0 else up  # back inside a cup or a neck: the same way round
        was = up
        step = (p - pts[i - 1]).length if i else 0.0
        along += max(step, abs(r - radii[i - 1]) if i else 0.0)
        for s in range(sides + 1):
            a = 2 * math.pi * (s % sides) / sides
            out = side * math.cos(a) + up * math.sin(a)
            more = lump * noise.noise((p + out * r) * 230 + Vector((start, 0, 0))) if lump else 0.0
            more += wrinkle(i / max(1, len(pts) - 1), (s % sides) / sides) if wrinkle else 0.0
            verts.append(p + out * (r + more))
            uvs.append((s / sides * max(1, round(2 * math.pi * max(radii) / size * 2)) / 2 + start * .37, along / size + start * .21))
    n = sides + 1
    for i in range(len(pts) - 1):
        for s in range(sides):
            faces.append((i * n + s, i * n + s + 1, (i + 1) * n + s + 1, (i + 1) * n + s))
    flat = len(faces)
    if caps:
        for ring, turn in ((0, True), (len(pts) - 1, False)):
            loop = [ring * n + s for s in range(sides)]
            faces.append(tuple(reversed(loop)) if turn else tuple(loop))
    me = bpy.data.meshes.new("m")
    me.from_pydata(verts, [], faces)
    me.update()
    layer = me.uv_layers.new(name="UVMap")
    for poly in me.polygons:
        for li in poly.loop_indices:
            v = me.loops[li].vertex_index
            if poly.index < flat:
                layer.data[li].uv = uvs[v]
            else:  # a flat end has its own place, not the pulled-in edge of the side
                layer.data[li].uv = (verts[v].y / size + .5, verts[v].z / size + .5)
        poly.use_smooth = poly.index < flat
    if slot not in made:
        made[slot] = material(slot)
    me.materials.append(made[slot])
    o = bpy.data.objects.new("m", me)
    scene.collection.objects.link(o)
    parts.append(o)
    return o


def turned(rows, slot, sides=28, caps=True, **more):
    return tube([(x, 0, 0) for x, _ in rows], [r for _, r in rows], sides, slot, caps, **more)


def fine(rows, step):
    """The same outline with a ring at least every `step` metres."""
    out = []
    for (x0, r0), (x1, r1) in zip(rows, rows[1:]):
        k = max(1, math.ceil(math.hypot(x1 - x0, r1 - r0) / step))
        out += [(x0 + (x1 - x0) * i / k, r0 + (r1 - r0) * i / k) for i in range(k)]
    return out + [rows[-1]]


def joint():
    # Rolled by hand: a card tip, a paper that widens, its glued edge in a spiral, creases; the lit end burnt back unevenly.
    bend = lambda x: Vector((x, .0012 * math.sin((x + .035) * 30), -.0016 * ((x + .035) / .085) ** 2))

    def creases(t, a):
        edge = (a - .18 * t) % 1.0
        glued = .00028 * max(0.0, 1.0 - edge / .07)
        return glued + .00022 * noise.noise(Vector((t * 9, math.cos(a * 6.283) * 2.2, math.sin(a * 6.283) * 2.2))) + .00012 * noise.noise(Vector((t * 60, a * 9, 3)))
    xs = [-.035 + .0775 * i / 60 for i in range(61)]
    tube([bend(x) for x in xs], [.0029 + .0020 * ((x + .035) / .085) for x in xs], 26, "RollPaper", wrinkle=creases)
    for turn in range(5):  # the card, rolled up in the end
        r = .0026 - .00048 * turn
        tube([bend(x) for x in (-.0353 - .0001 * turn, -.030)], [r, r], 20, "RollCard", start=turn)
    xs = [.0405 + .0035 * i / 8 for i in range(9)]
    tube([bend(x) for x in xs], [.0049 + .0001 * math.sin(i) for i in range(9)], 26, "Char", lump=.0006, start=2)
    xs = [.0432 + .0026 * i / 6 for i in range(7)]
    tube([bend(x) for x in xs], [.0047, .0049, .0048, .0049, .0047, .0045, .0040], 24, "Ember", lump=.0008, start=3)
    xs = [.0450 + .0068 * i / 12 for i in range(13)]
    tube([bend(x) for x in xs], [.0045 * (1 - (i / 12) ** 3 * .8) for i in range(13)], 24, "Ash", lump=.0011, start=4)


def pipe():
    # A bent briar: the bowl in the hand, a stem to the lips, a band between them.
    bowl = [(-.030, .0), (-.0295, .009), (-.026, .0145), (-.018, .0182), (-.006, .0193), (.008, .0186), (.016, .0172), (.0185, .0160), (.0192, .0140),
            (.0186, .0118), (.012, .0108), (.0, .0104)]
    up = lambda x, z: Vector((.018, 0, x + .002)) + Vector((z, 0, 0))
    rows = fine(bowl, .0025)
    tube([up(x, 0) for x, _ in rows], [max(.0002, r) for _, r in rows], 36, "Briar", lump=.00016)
    tube([up(x, 0) for x in (.0005, .004, .0075, .009)], [.0104, .0102, .008, .0015], 24, "Char", lump=.0012, start=1)
    tube([up(x, 0) for x in (.0068, .0088, .0098)], [.0075, .0058, .001], 20, "Ember", lump=.0012, start=2)

    def stem(t):  # from the bowl's foot forward along and up to the mouth
        a, b, c, d = Vector((.006, 0, -.020)), Vector((-.030, 0, -.026)), Vector((-.066, 0, .004)), Vector((-.118, 0, .020))
        s = 1 - t
        return a * s ** 3 + b * 3 * s * s * t + c * 3 * s * t * t + d * t ** 3
    ts = [i / 40 for i in range(41)]
    shank = [t for t in ts if t <= .42]
    tube([stem(t) for t in shank], [.0092 - .0022 * t / .42 for t in shank], 24, "Briar", lump=.00012, start=3)
    tube([stem(t) for t in (.40, .405, .425, .445, .45)], [.0070, .0078, .0079, .0078, .0068], 28, "Band")
    rest = [t for t in ts if t >= .44]
    o = tube([stem(t) for t in rest] + [stem(1) + Vector((-.0008, 0, .0002))], [.0066 - .0030 * (t - .44) / .56 + (.0009 if t > .97 else 0) for t in rest] + [.0030], 22, "Vulcanite", start=5)
    for v in o.data.vertices:  # flat where the teeth hold it
        near = max(0.0, min(1.0, (-.075 - v.co.x) / .035))
        v.co.y *= 1 + .75 * near


def bottle():
    # A long-necked beer bottle, open: thick glass, the two halves' seam, a paper label a little askew.
    rows = [(-.0885, .0), (-.0865, .018), (-.0882, .025), (-.0872, .0292), (-.084, .0305), (.030, .0305), (.046, .0285), (.064, .0215), (.082, .0160), (.100, .0138), (.128, .0130),
            (.1295, .0146), (.1335, .0148), (.1348, .0136), (.1362, .0137), (.1375, .0148), (.1415, .0147), (.143, .0134), (.1425, .0104), (.135, .0093), (.10, .0095)]

    def seam(t, a):
        return .00035 * math.exp(-((min(a % .5, .5 - a % .5)) / .012) ** 2) + .00012 * noise.noise(Vector((t * 26, math.cos(a * 6.283) * 2, math.sin(a * 6.283) * 2)))
    rows = fine(rows, .004)
    turned([(x, max(.0002, r)) for x, r in rows], "BrownGlass", 56, wrinkle=seam, caps=False)

    def band(x0, x1, slot, out, start, r=.0305):
        xs = [x0 + (x1 - x0) * i / 14 for i in range(15)]
        edge = lambda i: out if 0 < i < 14 else .00002
        tube([(x, 0, 0) for x in xs], [r + edge(i) for i in range(15)], 56, slot, False, start=start,
             wrinkle=lambda t, a: .00012 * noise.noise(Vector((t * 7, math.cos(a * 6.283) * 3, math.sin(a * 6.283) * 3 + start))))
    band(-.060, .016, "Label", .00040, 1)
    band(-.0555, -.0505, "LabelInk", .00052, 2)
    band(.0065, .0115, "LabelInk", .00052, 3)
    band(-.032, -.010, "LabelInk", .00050, 4)
    band(.098, .116, "Label", .00045, 5, .0139)


def cup():
    # A cup without a handle, thrown on a wheel: turning marks, a glazed wall that sits on a bare foot, tea in it.
    rows = [(-.034, .0205), (-.0395, .0212), (-.040, .0222), (-.0392, .0232), (-.034, .0238)]
    turned(fine(rows, .002), "TeaFoot", 48, lump=.0002)
    turned([(-.0345, .0005), (-.0345, .0208)], "TeaFoot", 40, caps=False)
    wall = [(-.0345, .0234), (-.032, .0275), (-.024, .0318), (-.008, .0342), (.0115, .0352)]  # the rest is under the second glaze
    marks = lambda t, a: .00030 * math.sin(t * 95 + a * 6.283) + .0004 * noise.noise(Vector((t * 5, math.cos(a * 6.283) * 1.5, math.sin(a * 6.283) * 1.5)))
    turned(fine(wall, .0022), "TeaGlaze", 64, caps=False, wrinkle=marks)
    # Dipped a second time: a pale glaze over the rim, thick where it stopped running.
    dip = [(.0085, .0351), (.0088, .0360), (.0105, .0362), (.014, .0360), (.032, .0365), (.0385, .0367), (.0406, .0360), (.0410, .0347), (.0401, .0332), (.034, .0325), (.016, .0319)]
    turned(fine(dip, .0022), "TeaDip", 64, caps=False, wrinkle=lambda t, a: .00025 * math.sin(t * 60 + a * 6.283) + .00035 * noise.noise(Vector((t * 4, math.cos(a * 6.283) * 2.5, math.sin(a * 6.283) * 2.5 + 3))))
    turned([(.0215, .0326), (.0222, .031), (.0219, .018), (.0219, .0003)], "Tea", 48, caps=False, lump=.0002)


def injector():
    # Go-juice and serums: a steel frame round a glass charge, a rubber grip, a thumb plunger; the needle points down out of the fist (-X).
    turned([(-.040, .0092), (-.0395, .0098), (.030, .0098), (.031, .0092)], "InjectGlass", 32)
    for i in range(4):
        a = math.pi / 2 * i + .4
        tube([(x, math.cos(a) * .0112, math.sin(a) * .0112) for x in (-.046, -.045, .037, .038)], [.0012, .0016, .0016, .0012], 10, "InjectSteel", start=i)
    turned(fine([(-.061, .0030), (-.060, .0042), (-.052, .0060), (-.050, .0118), (-.0485, .0132), (-.0415, .0132), (-.040, .0122), (-.040, .008)], .003), "InjectSteel", 36)
    turned(fine([(.029, .008), (.029, .0122), (.0305, .0132), (.040, .0132), (.0415, .0124), (.0425, .0075)], .003), "InjectSteel", 36)
    for i in range(7):
        x = -.020 + .0062 * i
        turned([(x, .0099), (x + .0008, .0122), (x + .0034, .0122), (x + .0042, .0099)], "InjectGrip", 30, caps=False, start=i)
    turned([(.041, .0038), (.060, .0038), (.0605, .0110), (.0615, .0122), (.0640, .0122), (.0655, .0112), (.0660, .0060)], "InjectSteel", 32)
    turned([(-.060, .0022), (-.066, .0019), (-.067, .0008), (-.094, .0007), (-.0975, .00012)], "InjectSteel", 14)
    for y in (-1, 1):  # finger wings
        tube([(-.044 + .078, y * .0125, 0), (.0345, y * .018, 0), (.0345, y * .0235, 0), (.0345, y * .0250, 0)], [.0024, .0030, .0032, .0012], 14, "InjectGrip", start=y + 3)


def pill():
    ball = [(math.sin(a), math.cos(a)) for a in (math.pi / 2 * i / 10 for i in range(11))]
    turned([(-.0006 - .0016, .0031)] + [(-.0045 - .0031 * s, max(.00005, .0031 * c)) for s, c in ball], "CapsuleB", 26, caps=False)
    turned([(-.0024, .00315), (-.0022, .00335), (.0045, .00335)] + [(.0045 + .00335 * s, max(.00005, .00335 * c)) for s, c in ball[1:]], "CapsuleA", 26, caps=False)


def straw():
    # A strip of paper rolled up tight: open at both ends, the loose edge standing off a little.
    def rolled(t, a):
        return .00045 * max(0.0, 1 - ((a - .1 * t) % 1.0) / .10) + .00012 * noise.noise(Vector((t * 12, math.cos(a * 6.283) * 2, math.sin(a * 6.283) * 2)))
    xs = [-.040 + .080 * i / 44 for i in range(45)]
    tube([(x, 0, .0006 * math.sin(x * 40)) for x in xs] + [(x, 0, .0006 * math.sin(x * 40)) for x in reversed(xs)], [.0034] * 45 + [.0027] * 45, 24, "RollPaper", False, wrinkle=rolled)


def hose():
    # What is held of the water pipe: a horn tip, a turned grip with brass at both ends, the cord-bound hose going in below.
    turned(fine([(.0385, .0062), (.044, .0066), (.070, .0049), (.098, .0044), (.108, .0058), (.1125, .0060), (.1150, .0048), (.1153, .0024), (.108, .0022)], .002), "Vulcanite", 26, caps=False, lump=.00008)
    turned([(.0345, .0074), (.0350, .0088), (.0362, .0091), (.0374, .0086), (.0384, .0092), (.0396, .0090), (.0402, .0070)], "Band", 30)
    grip = [(-.046, .0078), (-.044, .0096), (-.036, .0104), (-.032, .0090), (-.029, .0103), (-.010, .0118), (.006, .0113), (.020, .0094), (.026, .0089), (.029, .0101), (.032, .0098), (.035, .0078)]
    turned(fine(grip, .0016), "Briar", 32, lump=.00012, start=2)
    turned([(-.0530, .0082), (-.0524, .0100), (-.0505, .0103), (-.0490, .0095), (-.0475, .0103), (-.0455, .0100), (-.0450, .0080)], "Band", 30, start=1)
    bound(-.078, -.0505, 7)


def bound(x0, x1, turns):
    """A piece of hose bound round with cord, a gold thread between the turns."""
    k = 14 * turns
    ridge = lambda t, a: .0011 * abs(math.sin(math.pi * (t * turns + a)))
    xs = [x0 + (x1 - x0) * i / k for i in range(k + 1)]
    tube([(x, 0, 0) for x in xs], [.0084] * (k + 1), 22, "HoseCord", wrinkle=ridge, lump=.0002)
    n = 20 * turns
    spin = lambda i: (x0 + (x1 - x0) * i / n, .0087 * math.cos(-2 * math.pi * i / 20), .0087 * math.sin(-2 * math.pi * i / 20))
    tube([spin(i) for i in range(n + 1)], [.0009] * (n + 1), 6, "HoseThread", lump=.0001)


def link():
    bound(-.0205, .0205, 10)


TOOLS = {"Tool_Hose": hose, "Tool_HoseLink": link, "Tool_Joint": joint, "Tool_Pipe": pipe, "Tool_BeerBottle": bottle, "Tool_TeaCup": cup, "Tool_Injector": injector, "Tool_Pill": pill, "Tool_Straw": straw}


def stage():
    w = bpy.data.worlds.new("w")
    w.use_nodes = True
    scene.world = w
    next(n for n in w.node_tree.nodes if n.type == "BACKGROUND").inputs[0].default_value = (.5, .54, .6, 1)
    for at, power, size in (((.5, -.6, .9), 9, .35), ((-.6, -.3, .4), 3, .5)):
        l = bpy.data.objects.new("l", bpy.data.lights.new("l", "AREA"))
        l.data.energy, l.data.size, l.location = power, size, at
        l.rotation_euler = (-Vector(at)).to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(l)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.data.clip_start = .005
    scene.render.engine = "CYCLES"
    scene.cycles.samples, scene.cycles.use_denoising = 32, False
    scene.render.resolution_x, scene.render.resolution_y = 900, 600
    return cam


cam = stage()
for name, make in TOOLS.items():
    if ONLY and name not in ONLY:
        continue
    parts.clear()
    make()
    bpy.ops.object.select_all(action="DESELECT")
    for o in parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    tool = bpy.context.view_layer.objects.active
    tool.name = tool.data.name = name
    os.makedirs(f"{OUT}/{name}", exist_ok=True)
    box = [Vector(c) for c in tool.bound_box]
    low, high = (Vector(f(c[i] for c in box) for i in range(3)) for f in (min, max))
    print("TOOLSIZE", name, [round(v, 4) for v in low], [round(v, 4) for v in high], len(tool.data.polygons), "faces")
    bpy.ops.export_scene.gltf(filepath=f"{OUT}/{name}/{name}.glb", export_format="GLB", use_selection=True, export_image_format="JPEG", export_jpeg_quality=90)
    far, mid = max(high - low), (low + high) / 2
    far = max(far, (high - low).length * .82)
    cam.location = mid + Vector((.55, -1.5, .85)) * far * 1.12
    cam.data.lens = 50
    cam.rotation_euler = (mid - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.render.filepath = f"{OUT}/{name}/preview_34.png"
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(tool)
