"""Goods wagons: quick looks (Blender / bpy; previews only).

    python3 -I tools/wagon/look.py <textures> <sources> <out.jpg> <width> <samples> <camera x y z> <aim x y z> <lens> <piece[@x,y,z]> ...
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import wagon  # noqa: E402,F401
import boatkit  # noqa: E402

sys.path.insert(0, os.path.join(HERE, "..", "oil"))
import look as oil_look  # noqa: E402
import bpy  # noqa: E402



@boatkit.piece("Track")
def track(p):
    """A bed, sleepers and rails for the preview only (rail tops at 0); the game lays its own."""
    for k in range(-25, 26):
        p.box((k * .62, p.rng.uniform(-.03, .03), -.21), (.25, 2.5, .15), "BO_Hewn", .012, rot=(0, 0, p.rng.uniform(-1.2, 1.2)))
    for s in (-1, 1):
        p.box((0, s * .755, -.015), (32, .07, .03), "RF_Steel", .004)
        p.box((0, s * .755, -.07), (32, .02, .09), "RF_Dark", .003)
        p.box((0, s * .755, -.125), (32, .14, .02), "RF_Dark", .003)


tex, src, out, width, samples = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), int(sys.argv[5])
cam_at, aim_at, lens = tuple(map(float, sys.argv[6:9])), tuple(map(float, sys.argv[9:12])), float(sys.argv[12])
sc, cam = oil_look.setup(tex, src, width, int(width * .62), samples, sun=(50, 0, 35))
me = bpy.data.meshes.new("Ground")
me.from_pydata([(-30, -30, 0), (30, -30, 0), (30, 30, 0), (-30, 30, 0)], [], [(0, 1, 2, 3)])
m = bpy.data.materials.new("Ground")
m.use_nodes = True
nt = m.node_tree
g, k = nt.nodes.new("ShaderNodeTexCoord"), nt.nodes.new("ShaderNodeMapping")
k.inputs["Scale"].default_value = (.4, .4, .4)
nt.links.new(g.outputs["Object"], k.inputs["Vector"])
for kind, to in (("diff", "Base Color"), ("rough", "Roughness")):
    t = nt.nodes.new("ShaderNodeTexImage")
    t.image = bpy.data.images.load(f"{src}/ph/brown_mud_leaves_01/{kind}.jpg")
    nt.links.new(k.outputs[0], t.inputs["Vector"])
    nt.links.new(t.outputs[0], nt.nodes["Principled BSDF"].inputs[to])
me.materials.append(m)
sc.collection.objects.link(bpy.data.objects.new("Ground", me))
for spec in sys.argv[13:]:
    name, _, at = spec.partition("@")
    p = boatkit.PIECES[name][0]()
    obs = p.build()
    d = tuple(map(float, at.split(","))) if at else (0, 0, 0)
    for o in (q for q in obs.values() if q.parent is None):           # its wheels hang on it
        o.location = tuple(a + b for a, b in zip(o.location, d))
    print(name, sum(len(f.vertices) - 2 for o in obs.values() for f in o.data.polygons), [tuple(round(v, 2) for v in q) for q in
          [[f(o.matrix_world.translation[i] + v.co[i] for o in obs.values() for v in o.data.vertices) for i in range(3)] for f in (min, max)]], flush=True)
oil_look.aim(cam, cam_at, aim_at, lens)
sc.render.filepath = out
bpy.ops.render.render(write_still=True)
