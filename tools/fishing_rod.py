#!/usr/bin/env python3
"""Our own fishing rod (docs/design/mocap-clips.md "Things only a motion holds"): a cane rod with a cork grip, a brass reel,
line and float, modelled here and covered with scanned CC0 textures (Poly Haven, ambientCG).

  python tools/fishing_rod.py <Rim3D_Codex folder>

Writes <folder>/Tool_FishingRod/Tool_FishingRod.glb (+ preview_34.png), which tools/codex_prep.py reads like a Codex model.
In the fist: the origin where the right hand holds it, +X out along the rod to its tip (2.2 m), +Z up. The line hangs
straight down when the rod is held at 30 degrees (UWorkToolSubsystem tips it a little to lay the float on the water).
"""
import io, json, subprocess, sys, urllib.request, zipfile
from pathlib import Path

UA = {"User-Agent": "Rim3D-asset-fetch"}
POLYHAVEN = {"cane": "bamboo_veneer", "float": "wood_peeling_paint_weathered"}
AMBIENTCG = {"cork": "Cork002", "brass": "Metal017"}


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=180) as r:
        return r.read()


def textures(folder):
    for slot, name in POLYHAVEN.items():
        files = json.loads(get(f"https://api.polyhaven.com/files/{name}"))
        for ours, theirs in (("color", "Diffuse"), ("normal", "nor_gl"), ("rough", "Rough")):
            path = folder / f"{slot}_{ours}.jpg"
            if not path.exists():
                path.write_bytes(get(files[theirs]["1k"]["jpg"]["url"]))
    for slot, name in AMBIENTCG.items():
        if (folder / f"{slot}_color.jpg").exists():
            continue
        pack = zipfile.ZipFile(io.BytesIO(get(f"https://ambientcg.com/get?file={name}_1K-JPG.zip")))
        for ours, theirs in (("normal", "NormalGL"), ("rough", "Roughness"), ("color", "Color")):
            (folder / f"{slot}_{ours}.jpg").write_bytes(pack.read(f"{name}_1K-JPG_{theirs}.jpg"))


MODEL = r'''
import bpy, math, sys
from mathutils import Matrix, Vector
tex, glb, png = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

def material(slot, metal=0.0):
    m = bpy.data.materials.new(slot); m.use_nodes = True; n = m.node_tree.nodes; k = m.node_tree.links
    b = next(x for x in n if x.type == "BSDF_PRINCIPLED"); b.inputs["Metallic"].default_value = metal
    for kind, to in (("color", "Base Color"), ("rough", "Roughness"), ("normal", "Normal")):
        t = n.new("ShaderNodeTexImage"); t.image = bpy.data.images.load(f"{tex}/{slot}_{kind}.jpg")
        if kind != "color":
            t.image.colorspace_settings.name = "Non-Color"
        if kind == "normal":
            nm = n.new("ShaderNodeNormalMap"); k.new(t.outputs[0], nm.inputs["Color"]); k.new(nm.outputs[0], b.inputs[to])
        else:
            k.new(t.outputs[0], b.inputs[to])
    return m

MATS = {"cane": material("cane"), "cork": material("cork"), "brass": material("brass", 1.0), "float": material("float")}
parts = []

def tube(points, radii, sides, mat, uv=6.0, caps=True):
    """A round bar through the points; uv: texture repeats a metre."""
    verts, faces, uvs = [], [], []
    along = 0.0
    for i, (p, r) in enumerate(zip(points, radii)):
        p = Vector(p)
        d = (Vector(points[min(i + 1, len(points) - 1)]) - Vector(points[max(i - 1, 0)])).normalized()
        side = d.cross(Vector((0, 1, 0)) if abs(d.y) < 0.9 else Vector((1, 0, 0))).normalized()
        up = side.cross(d)
        along += (p - Vector(points[i - 1])).length if i else 0.0
        for s in range(sides + 1):
            a = 2 * math.pi * s / sides
            verts.append(p + (side * math.cos(a) + up * math.sin(a)) * r)
            uvs.append((s / sides * max(0.02, 2 * math.pi * max(radii) * uv), along * uv))
    n = sides + 1
    for i in range(len(points) - 1):
        for s in range(sides):
            faces.append((i * n + s, i * n + s + 1, (i + 1) * n + s + 1, (i + 1) * n + s))
    if caps:
        faces.append(tuple(reversed(range(sides)))); faces.append(tuple((len(points) - 1) * n + s for s in range(sides)))
    me = bpy.data.meshes.new("m"); me.from_pydata(verts, [], faces); me.update()
    layer = me.uv_layers.new(name="UVMap")
    for loop in me.loops:
        layer.data[loop.index].uv = uvs[loop.vertex_index]
    for f in me.polygons:
        f.use_smooth = len(f.vertices) == 4
    me.materials.append(MATS[mat])
    o = bpy.data.objects.new("m", me); scene.collection.objects.link(o); parts.append(o)
    return o

def ring(centre, radius, thick, axis, mat, start=0.0, end=2 * math.pi, steps=14):
    axis = Vector(axis).normalized(); a = axis.orthogonal().normalized(); b = axis.cross(a)
    pts = [Vector(centre) + (a * math.cos(t) + b * math.sin(t)) * radius for t in (start + (end - start) * i / steps for i in range(steps + 1))]
    return tube(pts, [thick] * len(pts), 6, mat, 20.0, end - start < 6.28)

def bend(x):
    return Vector((x, 0, -0.045 * max(0.0, (x - 0.3) / 1.9) ** 2.2))  # its own weight and the line's

# the grip: cork in rings, a butt cap, the fore grip past the reel
butt = [(-0.34, .013), (-0.335, .0155), (-0.27, .0145), (-0.15, .0125), (-0.05, .0128), (0.0, .0135), (0.05, .0125), (0.075, .0095)]
tube([(x, 0, 0) for x, _ in butt], [r for _, r in butt], 20, "cork", 9.0)
tube([(-0.352, 0, 0), (-0.35, 0, 0), (-0.336, 0, 0)], [.011, .0145, .0148], 20, "brass", 12.0)
tube([(0.074, 0, 0), (0.078, 0, 0), (0.17, 0, 0), (0.174, 0, 0)], [.0088, .0105, .0102, .0085], 18, "brass", 12.0)
fore = [(0.172, .0095), (0.18, .0118), (0.25, .0105), (0.275, .008)]
tube([(x, 0, 0) for x, _ in fore], [r for _, r in fore], 20, "cork", 9.0)
# the cane, thicker at its knots, and its ferrule
xs, rs = [], []
for i in range(41):
    x = 0.27 + 1.93 * i / 40
    r = .0068 + (.0014 - .0068) * ((x - 0.27) / 1.93) ** 0.8
    xs.append(bend(x)); rs.append(r * (1.16 if i % 7 == 4 else 1.0))
tube(xs, rs, 12, "cane", 5.0)
tube([bend(1.18), bend(1.19), bend(1.25), bend(1.26)], [.0045, .0058, .0056, .0043], 14, "brass", 12.0)
# the reel under the seat: foot, frame, spool, crank
tube([(0.10, 0, -0.008), (0.125, 0, -0.035)], [.005, .004], 10, "brass", 12.0)
tube([(0.15, 0, -0.008), (0.125, 0, -0.035)], [.005, .004], 10, "brass", 12.0)
for y in (-0.017, 0.017):
    tube([(0.125, y - .0015, -0.062), (0.125, y + .0015, -0.062)], [.031, .031], 28, "brass", 12.0)
    ring((0.125, y, -0.062), .031, .0022, (0, 1, 0), "brass", steps=28)
tube([(0.125, -0.016, -0.062), (0.125, 0.016, -0.062)], [.021, .021], 24, "float", 30.0)
tube([(0.125, 0.018, -0.062), (0.125, 0.026, -0.062)], [.006, .005], 12, "brass", 12.0)
tube([(0.125, 0.026, -0.062), (0.152, 0.028, -0.078)], [.0032, .0032], 8, "brass", 12.0)
tube([(0.152, 0.027, -0.078), (0.152, 0.034, -0.078), (0.152, 0.049, -0.078), (0.152, 0.051, -0.078)], [.004, .0068, .0062, .003], 14, "cork", 12.0)
# guides, each on its little foot under the cane, the line through them to the tip and down to the float
THREAD = 0.0007
eyes = []
for i, x in enumerate((0.55, 0.88, 1.15, 1.42, 1.67, 1.89, 2.07)):
    p = bend(x); r = .0085 - .0009 * i; c = p + Vector((0, 0, -(r + .007)))
    ring(c, r, .0009, (1, 0, 0), "brass"); eyes.append(c)
    for dx in (-.012, .012):
        tube([p + Vector((dx, 0, -.0035)), c + Vector((0, 0, r))], [.0011, .0009], 6, "brass", 12.0)
tip = bend(2.2); ring(tip + Vector((.004, 0, 0)), .0032, .0008, (0, 1, 0), "brass"); eyes.append(tip + Vector((.004, 0, -.003)))
line = [Vector((0.125, 0, -0.041))] + eyes
tube(line, [THREAD] * len(line), 5, "cane", 5.0)
a = math.radians(30); down = Vector((-math.sin(a), 0, -math.cos(a))); LINE = 2.4
fall = [eyes[-1] + down * (LINE * i / 6) for i in range(7)]
tube(fall, [THREAD] * 7, 5, "cane", 5.0)
f = fall[-1]
body = [(-.075, .0016), (-.03, .002), (-.028, .006), (-.012, .0125), (.004, .0135), (.02, .009), (.032, .003), (.06, .0014)]
tube([f + down * s for s, _ in body], [r for _, r in body], 16, "float", 9.0)

bpy.ops.object.select_all(action="DESELECT")
for o in parts:
    o.select_set(True)
bpy.context.view_layer.objects.active = parts[0]
bpy.ops.object.join()
rod = bpy.context.view_layer.objects.active; rod.name = rod.data.name = "Tool_FishingRod"
print("RODSIZE", [round(v, 3) for v in rod.dimensions], len(rod.data.polygons), "faces")
bpy.ops.export_scene.gltf(filepath=glb, export_format="GLB")

w = bpy.data.worlds.new("w"); w.use_nodes = True; scene.world = w
next(n for n in w.node_tree.nodes if n.type == "BACKGROUND").inputs[0].default_value = (.75, .78, .8, 1)
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN")); sun.data.energy = 3; sun.rotation_euler = (.7, .3, .5); scene.collection.objects.link(sun)
rod.matrix_world = Matrix.Rotation(-a, 4, "Y")
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); scene.collection.objects.link(cam); scene.camera = cam
scene.render.engine = "CYCLES"; scene.cycles.samples = 24; scene.cycles.use_denoising = True; scene.render.resolution_x, scene.render.resolution_y = 1100, 800
for name, at, look, lens in (("", (1.0, -4.6, .5), (.85, 0, 0), 45), ("_reel", (.05, -.75, .22), (.06, 0, .02), 50)):
    cam.location = at; cam.data.lens = lens; cam.rotation_euler = (Vector(look) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
    scene.render.filepath = png.replace(".png", name + ".png"); bpy.ops.render.render(write_still=True)
'''


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    folder = Path(sys.argv[1]) / "Tool_FishingRod"
    glb = folder / "Tool_FishingRod.glb"
    if glb.exists():
        print("skip Tool_FishingRod")
        return
    src = folder / "src"
    src.mkdir(parents=True, exist_ok=True)
    textures(src)
    script = src / "model.py"
    script.write_text(MODEL)
    from polyhaven_models import blender_exe
    subprocess.run([blender_exe(), "-b", "--factory-startup", "-P", str(script), "--", str(src), str(glb), str(folder / "preview_34.png")], check=True)


if __name__ == "__main__":
    main()
