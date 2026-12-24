"""Boats and fishing gear in one small harbour, at eye level and with people for size (Blender / bpy; previews only).

    python3 -I tools/boats/harbour.py <textures> <sources> <person.glb> <out folder> <width> <samples> [shot ...]
"""
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector, noise

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import boatkit  # noqa: E402
import hulls  # noqa: E402,F401
import gear  # noqa: E402,F401

sys.path.insert(0, os.path.join(HERE, "..", "oil"))
import look as oil_look  # noqa: E402

SHOTS = {  # camera, aim, lens
    "harbour": ((2.2, -6.2, 2.3), (6.8, 8.0, .9), 24),
    "jetty": ((4.6, 1.0, 2.35), (9.0, 8.0, 1.25), 28),
    "coaster": ((5.2, 6.0, 2.4), (9.5, 21.0, 2.3), 27),
    "slipway": ((-6.0, -6.6, 2.1), (-1.2, -1.6, .8), 28),
}


def height(x, y):
    h = .55 if y < -3 else .55 - .19 * (y + 3) if y < 6 else -1.16 - .22 * (y - 6)
    h += .10 * noise.noise(Vector((x * .35, y * .35, 0))) + .035 * noise.noise(Vector((x * 1.7, y * 1.7, 3)))
    return max(h, -4.5)


def shore(src):
    n, m = 260, 130
    v = [(-32 + 64 * i / n, -20 + 45 * j / m) for j in range(m + 1) for i in range(n + 1)]
    me = bpy.data.meshes.new("Shore")
    me.from_pydata([(x, y, height(x, y)) for x, y in v], [], [(j * (n + 1) + i, j * (n + 1) + i + 1, (j + 1) * (n + 1) + i + 1, (j + 1) * (n + 1) + i) for j in range(m) for i in range(n)])
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    mat = bpy.data.materials.new("Shore")
    mat.use_nodes = True
    nt = mat.node_tree
    b = nt.nodes["Principled BSDF"]
    g = nt.nodes.new("ShaderNodeTexCoord")
    k = nt.nodes.new("ShaderNodeMapping")
    k.inputs["Scale"].default_value = (.45, .45, .45)
    nt.links.new(g.outputs["Object"], k.inputs["Vector"])
    z = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(g.outputs["Object"], z.inputs[0])
    r = nt.nodes.new("ShaderNodeMapRange")
    r.inputs["From Min"].default_value, r.inputs["From Max"].default_value = .22, .5
    nt.links.new(z.outputs[2], r.inputs["Value"])
    wet = nt.nodes.new("ShaderNodeMapRange")
    wet.inputs["From Min"].default_value, wet.inputs["From Max"].default_value = .02, .2
    nt.links.new(z.outputs[2], wet.inputs["Value"])
    for kind, to in (("diff", "Base Color"), ("rough", "Roughness")):
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        nt.links.new(r.outputs[0], mix.inputs[0])
        for s, slot in (("brown_mud_leaves_01", 6), ("sparse_grass", 7)):
            t = nt.nodes.new("ShaderNodeTexImage")
            t.image = bpy.data.images.load(f"{src}/ph/{s}/{kind}.jpg")
            if kind != "diff":
                t.image.colorspace_settings.name = "Non-Color"
            nt.links.new(k.outputs[0], t.inputs["Vector"])
            nt.links.new(t.outputs[0], mix.inputs[slot])
        dark = nt.nodes.new("ShaderNodeMix")   # wet ground by the water: darker, shinier
        dark.data_type, dark.blend_type = "RGBA", "MULTIPLY"
        dark.inputs[0].default_value = 1
        band = nt.nodes.new("ShaderNodeMapRange")
        band.inputs["To Min"].default_value = .42 if kind == "diff" else .35
        nt.links.new(wet.outputs[0], band.inputs["Value"])
        nt.links.new(mix.outputs[2], dark.inputs[6])
        nt.links.new(band.outputs[0], dark.inputs[7])
        nt.links.new(dark.outputs[2], b.inputs[to])
    me.materials.append(mat)
    bpy.context.scene.collection.objects.link(bpy.data.objects.new("Shore", me))


def far_shore():
    n, m = 900, 40
    vs = [(-260 + 520 * i / n, 190 + 60 * j / m + 14 * noise.noise(Vector((i * .0167, 0, 0))),
           (-5 if j == 0 else 0) + (2 + 13 * j / m) * max(.15, .75 + .7 * noise.noise(Vector((i * .0117, j * .035, 5)))) + 1.5 * noise.noise(Vector((i * .55, j * .7, 9))) + 1.2 * noise.noise(Vector((i * 1.4, j * 1.7, 4)))) for j in range(m + 1) for i in range(n + 1)]
    me = bpy.data.meshes.new("Far")
    me.from_pydata(vs, [], [(j * (n + 1) + i, j * (n + 1) + i + 1, (j + 1) * (n + 1) + i + 1, (j + 1) * (n + 1) + i) for j in range(m) for i in range(n)])
    mat = bpy.data.materials.new("Far")
    mat.use_nodes = True
    nt = mat.node_tree
    t = nt.nodes.new("ShaderNodeTexNoise")
    t.inputs["Scale"].default_value, t.inputs["Detail"].default_value = .5, 8
    r = nt.nodes.new("ShaderNodeValToRGB")
    r.color_ramp.elements[0].color, r.color_ramp.elements[1].color = (.035, .055, .05, 1), (.10, .13, .12, 1)
    g = nt.nodes.new("ShaderNodeTexCoord")
    nt.links.new(g.outputs["Object"], t.inputs["Vector"])
    nt.links.new(t.outputs[0], r.inputs[0])
    nt.links.new(r.outputs[0], nt.nodes["Principled BSDF"].inputs["Base Color"])
    nt.nodes["Principled BSDF"].inputs["Roughness"].default_value = 1
    me.materials.append(mat)
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    bpy.context.scene.collection.objects.link(bpy.data.objects.new("Far", me))


def people(path, spots):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in before]
    bpy.context.scene.frame_set(8)
    dg = bpy.context.evaluated_depsgraph_get()
    parts = [(bpy.data.meshes.new_from_object(o.evaluated_get(dg)), o.matrix_world.copy()) for o in new if o.type == "MESH" and o.visible_get()]
    pts = [M @ v.co for me, M in parts for v in me.vertices]
    lo, hi = min(p.z for p in pts), max(p.z for p in pts)
    s = 1.78 / (hi - lo)
    cx, cy = (sum(p[i] for p in pts) / len(pts) for i in (0, 1))
    for o in new:
        bpy.data.objects.remove(o)
    for x, y, z, yaw in spots:
        W = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(yaw), 4, "Z") @ Matrix.Scale(s, 4) @ Matrix.Translation((-cx, -cy, -lo))
        for me, M in parts:
            o = bpy.data.objects.new("Person", me)
            o.matrix_world = W @ M
            bpy.context.scene.collection.objects.link(o)


def main():
    tex, src, person, out, width, samples = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4], int(sys.argv[5]), int(sys.argv[6])
    oil_look.kit.PIECES.update(boatkit.PIECES)
    sc, cam = oil_look.setup(tex, src, width, int(width * .5625), samples, sun=(56, 0, 38))
    import importlib.util as iu
    spec = iu.spec_from_file_location("boat_look", os.path.join(HERE, "look.py"))
    text = open(spec.origin).read().rsplit("\nmain()", 1)[0]
    ns = {"__file__": spec.origin}
    exec(compile(text, spec.origin, "exec"), ns)
    ns["water"](0, 400)
    shore(src)
    far_shore()
    put = oil_look.place
    for i in range(10):
        put("Jetty", 7, -.5 + i, 180 * (i % 2), .62)
    put("Boat_Fishing", 9.35, 6.2, 92, 0)
    put("Boat_Dugout", 5.75, 5.2, 84, 0)
    put("Boat_Cargo", 11, 23, 172, 0)
    put("Slipway", -1.5, -2.2, 0, .27)
    put("Boat_Dugout", 1.9, .9, 118, .28)
    put("FishNet", -.6, 5.6, 6, height(-.6, 5.6))
    put("FishTrap", 4.0, 5.6, 20, height(4.0, 5.6) + .02)
    put("FishTrap", 2.4, 6.6, 75, height(2.4, 6.6) + .02)
    people(person, [(6.85, 5.4, .62, 200), (.9, -4.2, height(.9, -4.2), 250)])
    for name in sys.argv[7:] or SHOTS:
        at, to, lens = SHOTS[name]
        oil_look.aim(cam, at, to, lens)
        sc.render.filepath = os.path.join(out, name + ".jpg")
        bpy.ops.render.render(write_still=True)


main()
