"""The picture sheet, one panel a run: python3 sheet.py -- <panel> <out.jpg> <models folder> <scans folder> <sky.hdr> <GrowthVat.glb> <places.txt> [samples]
Panels: vats, bench, cradles, grave, pyre, fire. places.txt is what the game's own rule lists (colony::insidePieces), one piece a line:
<building> <mesh> <x> <y> <z> <yaw>, from the building's middle. Everything stands as the game would place it, seen from eye height."""
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

panel, out, models, scans, hdr, vatfile, places = sys.argv[sys.argv.index("--") + 1:][:7]
spp = int((sys.argv[sys.argv.index("--") + 1:] + ["48"])[7])
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
kept = {}


def glb(path, at=(0, 0, 0), yaw=0.0):
    """A finished file at a place of the game's map: x east, y north, yaw as the game turns (the preview is its mirror, put right here)."""
    if path not in kept:
        old = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=path)
        kept[path] = [o for o in bpy.data.objects if o not in old]
        bpy.context.view_layer.update()
        obs = kept[path]
        home = {o: o.matrix_world.copy() for o in obs}
        for o in obs:
            o.parent = None
        for o in obs:
            o.matrix_world = home[o]
            o["home"] = [v for r in home[o] for v in r]
    else:
        new = []
        for o in kept[path]:
            c = o.copy()
            sc.collection.objects.link(c)
            new.append(c)
        obs = new
    m = Matrix.Translation((at[0], -at[1], at[2])) @ Matrix.Rotation(math.radians(-yaw), 4, "Z")
    for o in obs:
        h = list(o["home"])
        o.matrix_world = m @ Matrix([h[i:i + 4] for i in range(0, 16, 4)])
    return obs


def model(name, at=(0, 0, 0), yaw=0.0):
    return glb(f"{models}/{name}/{name}.glb", at, yaw)


def scan(name, tile, tint=(1, 1, 1), bump=.4, rough=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    ln = nt.links.new
    b = nt.nodes["Principled BSDF"]
    tc, mp = nt.nodes.new("ShaderNodeTexCoord"), nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (1 / tile,) * 3
    ln(tc.outputs["Object"], mp.inputs[0])

    def tex(kind):
        t = nt.nodes.new("ShaderNodeTexImage")
        t.projection, t.projection_blend = "BOX", .2
        t.image = bpy.data.images.load(f"{scans}/{name}/{name}_2K-JPG_{kind}.jpg", check_existing=True)
        if kind != "Color":
            t.image.colorspace_settings.name = "Non-Color"
        ln(mp.outputs[0], t.inputs[0])
        return t
    mul = nt.nodes.new("ShaderNodeMix")
    mul.data_type, mul.blend_type = "RGBA", "MULTIPLY"
    mul.inputs[0].default_value = 1
    ln(tex("Color").outputs[0], mul.inputs[6])
    mul.inputs[7].default_value = (*tint, 1)
    ln(mul.outputs[2], b.inputs["Base Color"])
    ln(tex("Roughness").outputs[0], b.inputs["Roughness"])
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value, bp.inputs["Distance"].default_value = bump, .02
    ln(tex("Displacement").outputs[0], bp.inputs["Height"])
    ln(bp.outputs[0], b.inputs["Normal"])
    return m


def slab(size, at, mat):
    bpy.ops.mesh.primitive_cube_add(size=1, location=at)
    o = bpy.context.object
    o.data.transform(Matrix.Diagonal((*size, 1)))
    md = o.modifiers.new("b", "BEVEL")
    md.width, md.segments = min(.012, min(size) * .2), 2
    o.data.materials.append(mat)
    return o


def lamp(at, to, watts, size, color=(1, 1, 1)):
    d = bpy.data.lights.new("l", "AREA")
    d.energy, d.size, d.color = watts, size, color
    o = bpy.data.objects.new("l", d)
    sc.collection.objects.link(o)
    o.location = at
    o.rotation_euler = (Vector(to) - Vector(at)).to_track_quat("-Z", "Y").to_euler()


def sky(strength, turn=0):
    w = bpy.data.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    nt = w.node_tree
    e = nt.nodes.new("ShaderNodeTexEnvironment")
    e.image = bpy.data.images.load(hdr)
    tc, mp = nt.nodes.new("ShaderNodeTexCoord"), nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Rotation"].default_value = (0, 0, math.radians(turn))
    nt.links.new(tc.outputs["Generated"], mp.inputs[0])
    nt.links.new(mp.outputs[0], e.inputs[0])
    nt.links.new(e.outputs[0], nt.nodes["Background"].inputs[0])
    nt.nodes["Background"].inputs[1].default_value = strength


def camera(at, to, lens, w=1600, h=900):
    c = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    sc.collection.objects.link(c)
    sc.camera = c
    c.data.lens, c.data.clip_start = lens, .01
    c.location = at
    c.rotation_euler = (Vector(to) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
    sc.render.resolution_x, sc.render.resolution_y = w, h


def lay(building, at):
    for ln in open(places):
        b, mesh, x, y, z, yaw = ln.split()
        if b == building:
            model(mesh, (at[0] + float(x), at[1] + float(y), at[2] + float(z)), float(yaw))


def room(wide, deep):
    slab((wide, deep, .1), (0, 0, -.05), scan("Metal046B", 1.6, (1.1, 1.05, 1.0)))
    slab((wide, .2, 3.4), (0, deep / 2, 1.7), scan("Metal046B", 2.1, (1.5, 1.42, 1.3), .5))
    for k in range(int(wide / 1.2) + 1):  # ribs
        slab((.10, .14, 3.4), (-wide / 2 + 1.2 * k, deep / 2 - .15, 1.7), scan("Metal012", 1.0, (.16, .17, .18)))


def ground():
    bpy.ops.mesh.primitive_grid_add(size=60, x_subdivisions=200, y_subdivisions=200)
    o = bpy.context.object
    from mathutils import noise
    for v in o.data.vertices:
        r = max(0, v.co.xy.length - 3.2)
        v.co.z = -.004 + min(1, r / 6) * .45 * noise.noise(v.co * .22) - .03 * min(1, r)
    o.data.materials.append(scan("Ground103", 1.7, (1.0, .92, .80), .8))


if panel == "vats":
    room(9, 4.2)
    for k in range(4):
        x = -1.83 + 1.22 * k
        for o in glb(vatfile, (x, 0, 0)):
            if o.type != "MESH":
                continue
            for s in o.material_slots:
                b = s.material.node_tree.nodes.get("Principled BSDF")
                low = s.material.name.lower()
                if "fluid" in low or "liquid" in low or "glass" in low:  # as branch 80c2db draws them: seen through
                    s.material = s.material.copy()
                    b = s.material.node_tree.nodes["Principled BSDF"]
                    for ln in list(b.inputs["Alpha"].links) + list(b.inputs["Emission Color"].links) + list(b.inputs["Emission Strength"].links):
                        s.material.node_tree.links.remove(ln)
                    wet = "glass" not in low
                    b.inputs["Alpha"].default_value = .15 if wet else .08
                    b.inputs["Emission Strength"].default_value = 0
                    if not wet:
                        for ln in list(b.inputs["Base Color"].links):
                            s.material.node_tree.links.remove(ln)
                        b.inputs["Base Color"].default_value = (.03, .04, .04, 1)
        lay(f"vat{k + 1}", (x, 0, 0))
        lamp((x, .35, 2.02), (x, .285, 0), 9, .3, (1, .86, .70))
        lamp((x + .15, -1.5, 2.6), (x, 0, 1.0), 16, .5, (.80, .90, 1))
    lamp((0, -3, 3.2), (0, 1, 1), 130, 3, (.80, .88, 1))
    sky(.16)
    camera((-1.7, -4.3, 1.62), (-.12, 0, 1.06), 27)
elif panel == "bench":
    room(7, 3)
    slab((2.6, .8, .06), (0, 0, .87), scan("Metal046B", .7, (1.9, 1.85, 1.75), .4))
    for x in (-1.2, 1.2):
        slab((.08, .7, .84), (x, 0, .42), scan("Metal046B", .8))
    x = -.56
    for n, w, yaw in (("BroodIchor", .13, 160), ("SubcoreBasic", .17, 8), ("SubcoreStandard", .17, 20), ("SubcoreHigh", .16, -12), ("ResonantSeed", .23, 0), ("BinderLink", .20, 74)):
        x += w / 2 + .012
        model(n, (x, .02 * math.sin(x * 30), .90), yaw)
        x += w / 2 + .008
    for n, at, yaw in (("JuggernautSerum", (-.40, .19), 10), ("MetalbloodSerum", (-.29, .21), 0), ("MindNumbSerum", (-.18, .19), -14)):
        model(n, (*at, .90), yaw)
    lamp((-.8, -.9, 1.9), (0, 0, .9), 40, .5, (1, .93, .84))
    lamp((1.2, .3, 1.9), (.1, 0, .9), 30, .35, (.72, .84, 1))
    sky(.25)
    camera((.02, -1.16, 1.34), (.02, 0, .945), 35, 1600, 640)
elif panel == "cradles":
    room(8, 4)
    for k, n in enumerate(("MechBodyLight", "MechBodyMedium", "MechBodyHeavy")):
        model(n, (-.92 + .92 * k, 0, 0), (24, 6, -18)[k])
    lamp((-1.6, -1.8, 2.7), (0, 0, .2), 170, .9, (1, .92, .82))
    lamp((2.2, .9, 2.4), (.2, 0, .2), 130, .7, (.70, .82, 1))
    sky(.18)
    camera((.05, -2.45, 1.6), (0, .02, .20), 36, 1600, 760)
elif panel == "grave":
    ground()
    model("MassGrave", (-1.9, 0, 0))
    lay("pit", (-1.9, 0, 0))
    model("MassGrave", (2.0, .5, 0))
    lay("full", (2.0, .5, 0))
    sky(1.0, 180)
    camera((.1, 5.3, 1.75), (.05, 0, .42), 25)
else:
    ground()
    fire = panel == "fire"
    model("Pyre", (0, 0, 0), 24)
    c, s = math.cos(math.radians(24)), math.sin(math.radians(24))
    for ln in open(places):
        b, mesh, x, y, z, yaw = ln.split()
        x, y = float(x), float(y)
        if b == ("burning" if fire else "pyre"):
            model(mesh, (x * c - y * s, x * s + y * c, float(z)), float(yaw) + 24)
    if fire:
        d = bpy.data.lights.new("glow", "POINT")
        d.energy, d.color, d.shadow_soft_size = 60, (1, .42, .12), .5
        o = bpy.data.objects.new("glow", d)
        sc.collection.objects.link(o)
        o.location = (0, 0, 1.6)
    sky(.30 if fire else 1.0)
    camera((.9, -3.5, 1.70), (0, 0, .62), 34)
for m in bpy.data.materials:
    m.cycles.emission_sampling = "NONE"
sc.render.engine = "CYCLES"
sc.cycles.samples, sc.cycles.use_denoising, sc.cycles.max_bounces, sc.cycles.transparent_max_bounces = spp, True, 5, 24
sc.view_settings.view_transform = "AgX"
sc.view_settings.look = "AgX - Medium High Contrast"
sc.render.image_settings.file_format = "JPEG"
sc.render.image_settings.quality = 92
sc.render.filepath = out
if os.environ.get("LG_SMALL"):
    sc.render.resolution_percentage = int(os.environ["LG_SMALL"])
bpy.ops.render.render(write_still=True)
