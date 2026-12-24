"""Boats and fishing gear: quick looks at single pieces (Blender / bpy; previews only).

    python3 -I tools/boats/look.py <textures> <sources> <out.jpg> <width> <samples> <piece> <camera x y z> <aim x y z> <lens> [...]

Every view is one picture beside the last; a person-sized box (0.45 x 0.3 x 1.75 m) stands where MAN=x,y,z says.
"""
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import boatkit  # noqa: E402
import hulls  # noqa: E402,F401
import gear  # noqa: E402,F401

sys.path.insert(0, os.path.join(HERE, "..", "oil"))
import look as oil_look  # noqa: E402  (tools/oil: the same sun, sky and camera)


def water(z=0.0, size=60):
    me = bpy.data.meshes.new("Sea")
    me.from_pydata([(-size, -size, z), (size, -size, z), (size, size, z), (-size, size, z)], [], [(0, 1, 2, 3)])
    m = bpy.data.materials.new("Sea")
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (.012, .055, .060, 1)
    b.inputs["Roughness"].default_value = .06
    n = nt.nodes.new("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value = 1.3
    n.inputs["Detail"].default_value = 6
    g = nt.nodes.new("ShaderNodeTexCoord")
    nt.links.new(g.outputs["Object"], n.inputs["Vector"])
    u = nt.nodes.new("ShaderNodeBump")
    u.inputs["Strength"].default_value = .35
    u.inputs["Distance"].default_value = .22
    nt.links.new(n.outputs[0], u.inputs["Height"])
    nt.links.new(u.outputs[0], b.inputs["Normal"])
    me.materials.append(m)
    o = bpy.data.objects.new("Sea", me)
    bpy.context.scene.collection.objects.link(o)
    return o


def ground(src, z=0.0, size=30):
    me = bpy.data.meshes.new("Ground")
    n = 60
    from mathutils import Vector, noise
    v = [(-size + 2 * size * i / n, -size + 2 * size * j / n) for j in range(n + 1) for i in range(n + 1)]
    v = [(a, b, z - .02 + .05 * min(1, max(0, (abs(a) + abs(b) - 5) / 8)) * noise.noise(Vector((a * .4, b * .4, 0)))) for a, b in v]
    me.from_pydata(v, [], [(j * (n + 1) + i, j * (n + 1) + i + 1, (j + 1) * (n + 1) + i + 1, (j + 1) * (n + 1) + i) for j in range(n) for i in range(n)])
    m = bpy.data.materials.new("Ground")
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    g = nt.nodes.new("ShaderNodeTexCoord")
    k = nt.nodes.new("ShaderNodeMapping")
    k.inputs["Scale"].default_value = (.4, .4, .4)
    nt.links.new(g.outputs["Object"], k.inputs["Vector"])
    for kind, to in (("diff", "Base Color"), ("rough", "Roughness")):
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(f"{src}/ph/brown_mud_leaves_01/{kind}.jpg")
        nt.links.new(k.outputs[0], t.inputs["Vector"])
        nt.links.new(t.outputs[0], b.inputs[to])
    me.materials.append(m)
    bpy.context.scene.collection.objects.link(bpy.data.objects.new("Ground", me))


def main():
    tex, src, out, width, samples = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), int(sys.argv[5])
    rest = sys.argv[6:]
    boatkit.PIECES and oil_look.kit.PIECES.update(boatkit.PIECES)
    sc, cam = oil_look.setup(tex, src, width, int(width * .66), samples, sun=(50, 0, 35))
    if os.environ.get("SEA", "1") == "1":
        water(float(os.environ.get("LEVEL", "0")))
    else:
        ground(src)
    shown = None
    pics = []
    for i in range(0, len(rest), 8):
        name = rest[i]
        x, y, z, ax, ay, az, lens = map(float, rest[i + 1:i + 8])
        if name != shown:
            if shown:
                for o in [o for o in bpy.data.objects if o.name.startswith(shown)]:
                    bpy.data.objects.remove(o)
            boatkit.PIECES[name][0]().build()
            shown = name
        oil_look.aim(cam, (x, y, z), (ax, ay, az), lens)
        sc.render.filepath = f"{out}.{i // 8}.jpg"
        bpy.ops.render.render(write_still=True)
        pics.append(sc.render.filepath)
    A = []
    for f in pics:
        im = bpy.data.images.load(f)
        a = np.empty(im.size[0] * im.size[1] * 4, np.float32)
        im.pixels.foreach_get(a)
        A.append(a.reshape(im.size[1], im.size[0], 4))
    cols = 2 if len(A) > 1 else 1
    while len(A) % cols:
        A.append(np.ones_like(A[0]))
    S = np.vstack([np.hstack(A[k:k + cols]) for k in range(0, len(A), cols)][::-1])
    im = bpy.data.images.new("Sheet", S.shape[1], S.shape[0])
    im.pixels.foreach_set(S.ravel())
    im.filepath_raw, im.file_format = out, "JPEG"
    im.save()


main()
