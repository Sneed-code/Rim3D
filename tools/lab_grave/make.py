"""Paint one lab or grave model from photo scans and write its small GLB (docs/design/lab-grave-art.md).

  python3 make.py -- "<module>:<call>" <out folder> <scans folder> [sheet size] [scale]

Uses the worker machines' painter (tools/worker_mechs/paint.py) as it is. Two things it adds: small things are painted `scale`
times too big, so edge wear and corner dirt (set in metres for machines) come out in proportion; and the clear parts (M.clear)
stay out of the bake and get see-through materials of their own, <Name>_Glass and <Name>_Fluid (tools/codex_prep.py tells
them apart by those names and the GLB's alpha mode).
"""
import importlib
import json
import os
import runpy
import sys
import types

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from lab import S as SCALE, bpy, kit  # noqa: E402

spec, root, tex = sys.argv[sys.argv.index("--") + 1:][:3]
rest = sys.argv[sys.argv.index("--") + 4:] + ["2048", "1"][len(sys.argv[sys.argv.index("--") + 4:]):]
size, big = int(rest[0]), float(rest[1])
clear = {}
made = {}


def thin(p, cap):
    """Fewer triangles for a part that has more than it needs at arm's length, before it is unwrapped and painted."""
    n = sum(len(f.verts) - 2 for f in p.bm.faces)
    if n <= cap:
        return
    me = bpy.data.meshes.new("thin")
    p.bm.to_mesh(me)
    for m in kit.MATS + ["x"] * 101:  # the kit counts surfaces from 100 up, and a modifier drops numbers without a slot
        me.materials.append(None)
    o = bpy.data.objects.new("thin", me)
    bpy.context.scene.collection.objects.link(o)
    d = o.modifiers.new("d", "DECIMATE")
    d.ratio = cap / n
    done = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    p.bm.clear()
    p.bm.from_mesh(done)
    bpy.data.objects.remove(o)


def build():
    mod, call = spec.split(":", 1)
    M = eval("m." + call, {"m": importlib.import_module(mod)})
    grow = SCALE(big, big, big)
    for q in M.palette.values():
        if isinstance(q, dict) and big != 1:
            q["tile"], q["bump"] = q["tile"] * big, q.get("bump", .00015) * big
    M.lift *= big
    cap = 90000 if M.name.startswith("VatBody") or M.name.startswith("MechBody") else 45000 if M.name.startswith("Shroud") else getattr(M, "cap", 75000)
    whole = sum(len(p.bm.faces) for p in M.parts.values())
    for p in M.parts.values():
        thin(p, cap * len(p.bm.faces) / whole)
        p.bm.transform(grow)
        p.pivot = p.pivot * big
    for n, what in getattr(M, "clear", {}).items():
        p = M.parts.pop(n)
        for f in p.bm.faces:
            f.material_index = 0
            f.smooth = True
        me = bpy.data.meshes.new(n)
        p.bm.to_mesh(me)
        me.transform(kit.R("z", -90) @ kit.T(0, 0, M.lift))
        clear[n] = (what, me)
    made["M"] = M
    return M


job = types.ModuleType("job")
job.build = build
sys.modules["job"] = job
out = os.path.join(root, "work")
os.makedirs(out, exist_ok=True)
sys.argv = ["paint.py", "--", "job", out, tex, str(size)]
runpy.run_path(os.path.join(HERE, "..", "worker_mechs", "paint.py"), run_name="__main__")

# ---- the finished file ----
from PIL import Image  # noqa: E402

M = made["M"]
name = M.name
dst = os.path.join(root, name)
os.makedirs(dst, exist_ok=True)
notes = {}
for tag, q in (("BaseColor", 88), ("Normal", 90), ("ORM", 86), ("Emissive", 86)):
    png = f"{out}/T_{name}_{tag}.png"
    im = Image.open(png)
    a = np.asarray(im)
    notes[tag] = [round(float(v), 1) for v in a.reshape(-1, 3).mean(0)] + [round(float(a[..., 0].std()), 1)]
    im.save(f"{out}/T_{name}_{tag}.jpg", quality=q, subsampling=0 if tag == "Normal" else 1)
assert min(notes["Normal"][:2]) > 100 and notes["Normal"][2] > 200, f"bad normal map {notes}"
assert notes["BaseColor"][3] > 4 and notes["Normal"][3] > 1 and max(notes["BaseColor"][:3]) > 8, f"a flat colour map {notes}"
for im in list(bpy.data.images):
    p = bpy.path.abspath(im.filepath)
    if p.endswith(".png") and f"T_{name}_" in p:
        im.filepath = p[:-3] + "jpg"
        im.reload()
objs = [o for o in bpy.data.objects if o.type == "MESH"]


def cloud(n):
    """A liquid is never one even colour: threads of thicker stuff hang in it."""
    rgb, _ = M.fluid
    g = np.random.default_rng(len(name))
    f = np.zeros((256, 256))
    for o in range(1, 6):
        k = np.fft.irfft2(np.fft.rfft2(g.normal(size=(256, 256))) * np.exp(-(np.add.outer(np.fft.fftfreq(256) ** 2, np.fft.rfftfreq(256) ** 2)) * 4 ** (6 - o) * 40), (256, 256))
        f += k / k.std() * .6 ** o
    f = np.clip(1 + .30 * f, .25, 2.0)[..., None]
    p = f"{out}/T_{n}_BaseColor.png"
    Image.fromarray((np.clip(np.array(rgb) * f, 0, 255)).astype(np.uint8)).save(p)
    return p


for n, (what, me) in clear.items():
    o = bpy.data.objects.new(n, me)
    bpy.context.scene.collection.objects.link(o)
    me.uv_layers.new(name="UVMap")
    co = np.array([v.co[:] for v in me.vertices])
    lo, hi = co.min(0), co.max(0)
    uv = me.uv_layers[0].data
    for l in me.loops:
        c = (co[l.vertex_index] - lo) / (hi - lo).max()
        uv[l.index].uv = (float(c[0] * .5 + c[1] * .5), float(c[2]))
    m = bpy.data.materials.new(f"{name}_{'Glass' if what == 'glass' else 'Fluid'}")
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    m.surface_render_method = "BLENDED"
    if what == "glass":
        b.inputs["Base Color"].default_value = (.05, .06, .058, 1)
        b.inputs["Roughness"].default_value, b.inputs["Alpha"].default_value = .06, .12
    else:
        metal = getattr(M, "metal_fluid", False)
        t = m.node_tree.nodes.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(cloud(f"{name}_Fluid"))
        m.node_tree.links.new(t.outputs[0], b.inputs["Base Color"])
        b.inputs["Roughness"].default_value, b.inputs["Metallic"].default_value = (.16, 1) if metal else (.10, 0)
        b.inputs["Alpha"].default_value = .97 if metal else .85
        if M.fluid[1] > 0:
            m.node_tree.links.new(t.outputs[0], b.inputs["Emission Color"])
            b.inputs["Emission Strength"].default_value = M.fluid[1]
    me.materials.clear()
    me.materials.append(m)
    objs.append(o)
if getattr(M, "turn", 0):  # degrees, after painting: the grain of the wood is laid by the model's own axes
    for o in objs:
        o.data.transform(kit.R("z", M.turn))
if big != 1:
    for o in objs:
        o.data.transform(SCALE(1 / big, 1 / big, 1 / big))
        o.location /= big
for o in bpy.data.objects:
    o.select_set(o in objs)
bpy.context.view_layer.update()
P = [o.matrix_world @ v.co for o in objs for v in o.data.vertices]
lo, hi = [[round(f(p[i] for p in P), 4) for i in range(3)] for f in (min, max)]
bpy.ops.export_scene.gltf(filepath=f"{dst}/{name}.glb", export_format="GLB", use_selection=True, export_image_format="AUTO", export_animations=False, export_yup=True)
tris = sum(len(p.vertices) - 2 for o in objs for p in o.data.polygons)
json.dump(dict(name=name, tris=tris, min=lo, max=hi, clear=sorted(clear), maps=notes, credit="Claude (own model); scans ambientCG CC0" + ("; body under the cloth MakeHuman CC0" if name.startswith("Shroud") else "")),
          open(f"{dst}/manifest.json", "w"), indent=1)
print("MADE", name, tris, "tris", lo, hi, f"{os.path.getsize(f'{dst}/{name}.glb') / 1e6:.1f} MB", notes, flush=True)
