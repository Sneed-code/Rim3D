#!/usr/bin/env python3
"""What an overseer holds in a session (docs/design/overseeing.md): a short plaited whip, a cane and a wooden paddle, modelled here
and covered with scanned CC0 textures (Poly Haven, ambientCG), as tools/fishing_rod.py does it.

  python tools/overseer_tools.py <Rim3D_Codex folder>

Writes <folder>/Tool_Whip, Tool_Cane and Tool_Paddle, each with its .glb and preview_34.png, which tools/codex_prep.py reads
like a Codex model. In the fist: the origin where the right hand holds it, +X out along it, +Z up.
"""
import io, json, subprocess, sys, urllib.request, zipfile
from pathlib import Path

UA = {"User-Agent": "Rim3D-asset-fetch"}
POLYHAVEN = {"cane": "bamboo_veneer", "wood": "dark_wood", "leather": "brown_leather"}
AMBIENTCG = {"brass": "Metal017"}
NAMES = ("Tool_Whip", "Tool_Cane", "Tool_Paddle")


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
                if (slot, ours) == ("cane", "color"):  # rattan, oiled and handled: browner than the fresh veneer
                    from PIL import Image
                    red, green, blue = Image.open(path).convert("RGB").split()
                    Image.merge("RGB", (red.point(lambda v: int(v * .74)), green.point(lambda v: int(v * .55)), blue.point(lambda v: int(v * .36)))).save(path, quality=94)
    for slot, name in AMBIENTCG.items():
        if (folder / f"{slot}_color.jpg").exists():
            continue
        pack = zipfile.ZipFile(io.BytesIO(get(f"https://ambientcg.com/get?file={name}_1K-JPG.zip")))
        for ours, theirs in (("normal", "NormalGL"), ("rough", "Roughness"), ("color", "Color")):
            (folder / f"{slot}_{ours}.jpg").write_bytes(pack.read(f"{name}_1K-JPG_{theirs}.jpg"))


MODEL = r'''
import bpy, math, sys
from mathutils import Matrix, Vector
tex, out = sys.argv[sys.argv.index("--") + 1:]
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

MATS = {"cane": material("cane"), "wood": material("wood"), "leather": material("leather"), "brass": material("brass", 1.0)}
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

def plait(path, radius, strand, mat, count=4, turns=9.0, sides=6, uv=16.0):
    """Strands wound both ways round a path, over and under: `radius(t)` out from it, `strand(t)` thick."""
    steps = int(turns * 14)
    for s in range(count):
        way = 1 if s % 2 else -1
        pts, rs = [], []
        for i in range(steps + 1):
            t = i / steps; p = path(t); d = (path(min(1, t + .01)) - path(max(0, t - .01))).normalized()
            side = d.cross(Vector((0, 1, 0))).normalized(); up = side.cross(d)
            a = way * 2 * math.pi * turns * t + math.pi * 2 * s / count
            r = radius(t) + strand(t) * .55 * math.sin(a * 2 + s * math.pi / 2)
            pts.append(p + (side * math.cos(a) + up * math.sin(a)) * r); rs.append(strand(t))
        tube(pts, rs, sides, mat, uv)

def wrap(x0, x1, r, thick, mat, pitch):
    """A cord wound tight round a straight handle."""
    n = int((x1 - x0) / pitch * 14)
    tube([Vector((x0 + (x1 - x0) * i / n, math.cos(i * math.pi / 7) * r, math.sin(i * math.pi / 7) * r)) for i in range(n + 1)], [thick] * (n + 1), 6, mat, 16.0)

def turned(rows, mat, sides=22, uv=9.0):
    return tube([(x, 0, 0) for x, _ in rows], [r for _, r in rows], sides, mat, uv)

def nail(at, way, r=.0032):
    way = Vector(way).normalized(); p = Vector(at)
    tube([p, p + way * .0006, p + way * .0014, p + way * .0018], [r, r, r * .7, r * .15], 10, "brass", 20.0)

def whip():
    # A stiff plaited handle, its knob and keeper, a tapering thong that hangs forward, a split lash at the end.
    turned([(-.125, .004), (-.122, .012), (-.112, .0165), (-.1, .0158), (-.092, .012), (-.09, .0095)], "leather", 24)
    turned([(-.092, .0095), (.17, .0082)], "leather")
    wrap(-.088, .085, .0098, .0019, "leather", .0036)
    turned([(.084, .0095), (.086, .0128), (.098, .0128), (.1, .0095)], "brass")
    plait(lambda t: Vector((.1 + .09 * t, 0, 0)), lambda t: .0088, lambda t: .0026, "leather", 8, 2.2)
    turned([(.186, .008), (.19, .0118), (.2, .0112), (.206, .007)], "leather")
    def thong(t):
        x = .2 + .52 * t
        return Vector((x, .012 * math.sin(t * 5.2) * t, -.17 * t ** 2.1))
    pts = [thong(i / 30) for i in range(31)]
    tube(pts, [.0052 * (1 - .62 * i / 30) for i in range(31)], 10, "leather", 16.0)
    plait(thong, lambda t: .0052 * (1 - .62 * t), lambda t: .0021 * (1 - .5 * t), "leather", 6, 13.0)
    end = thong(1.0); d = (end - thong(.97)).normalized()
    wrap_pts = [end + d * (.012 * i / 40) + Vector((0, math.cos(i * .9), math.sin(i * .9))) * .003 for i in range(41)]
    tube(wrap_pts, [.0011] * 41, 6, "leather", 20.0)
    for s, y in ((1, .016), (-1, -.011)):
        tail_ = [end + d * (.13 * i / 10) + Vector((0, y * (i / 10) ** 1.6, -.045 * (i / 10) ** 2 * (1 if s > 0 else .8))) for i in range(11)]
        tube(tail_, [.0022 * (1 - .7 * i / 10) for i in range(11)], 6, "leather", 20.0)
    loop = [Vector((-.118 - .04 * math.sin(a), .013 * math.cos(a) * 1.4, -.012 - .02 * math.sin(a))) for a in (math.pi * i / 14 for i in range(15))]
    tube(loop, [.0022] * 15, 6, "leather", 20.0)

def cane():
    # Rattan: thicker at its knots, a leather grip bound with cord, a brass ferrule at each end.
    xs, rs = [], []
    knots = (-.02, .19, .37, .53, .68)
    for i in range(141):
        x = -.16 + .92 * i / 140
        near = min(abs(x - k) for k in knots)
        r = .0078 - .0022 * max(0, x) / .76 + .0013 * math.exp(-(near / .006) ** 2) - .0005 * math.exp(-((near - .011) / .005) ** 2)
        xs.append(Vector((x, .0045 * math.sin(max(0, x - .07) * 7.0), -.009 * math.sin(max(0, x - .07) * 4.2)))); rs.append(r)
    tube(xs, rs, 16, "cane", 5.0)
    turned([(-.13, .0088), (-.127, .0108), (.062, .0104), (.066, .0086)], "leather")
    wrap(-.128, -.106, .0112, .0013, "leather", .0024); wrap(.04, .064, .011, .0013, "leather", .0024)
    turned([(-.172, .003), (-.171, .0086), (-.166, .0102), (-.142, .0098), (-.14, .0084)], "brass")
    e = xs[-1]
    tube([e + Vector((dx, 0, 0)) for dx in (-.024, -.022, -.002, .003, .004)], [.0058, .007, .0068, .0052, .001], 16, "brass", 12.0)

def paddle():
    # One board: a round handle that widens into a flat blade with eased edges, holes, a bound grip and a hanging loop.
    outline = [(-.145, .011), (-.14, .0155), (-.12, .0165), (-.09, .0135), (-.02, .0128), (.05, .0135), (.085, .017), (.115, .029), (.145, .0385),
               (.19, .0425), (.27, .044), (.33, .043), (.36, .038), (.378, .028), (.386, .013)]
    fine = []
    for (x0, y0), (x1, y1) in zip(outline, outline[1:]):
        fine += [(x0 + (x1 - x0) * k / 4, y0 + (y1 - y0) * k / 4) for k in range(4)]
    fine.append(outline[-1])
    thick = lambda x: .0125 if x < .06 else max(.0062, .0125 - (x - .06) * .075)
    n = 28; verts, faces, uvs = [], [], []
    for x, w in fine:
        h = thick(x); box = min(1.0, max(0.0, (x - .05) / .08)); e = 1.0 - .72 * box  # round, then a board with rounded edges
        for s in range(n + 1):
            a = 2 * math.pi * s / n; c, d = math.cos(a), math.sin(a)
            verts.append(Vector((x, math.copysign(abs(c) ** e, c) * w, math.copysign(abs(d) ** e, d) * h)))
            uvs.append((x * 3, verts[-1].y * 5 + (.5 if d < 0 else 0)))
    k = n + 1
    for i in range(len(fine) - 1):
        for s in range(n):
            faces.append((i * k + s, i * k + s + 1, (i + 1) * k + s + 1, (i + 1) * k + s))
    faces.append(tuple(reversed(range(n)))); faces.append(tuple((len(fine) - 1) * k + s for s in range(n)))
    me = bpy.data.meshes.new("board"); me.from_pydata(verts, [], faces); me.update(); layer = me.uv_layers.new(name="UVMap")
    for loop in me.loops:
        layer.data[loop.index].uv = uvs[loop.vertex_index]
    for f in me.polygons:
        f.use_smooth = len(f.vertices) == 4
    me.materials.append(MATS["wood"])
    board = bpy.data.objects.new("board", me); scene.collection.objects.link(board)
    for hx, hy in ((.2, .0), (.245, .02), (.245, -.02), (.29, .0), (.33, .019), (.33, -.019), (-.128, 0)):
        bpy.ops.mesh.primitive_cylinder_add(vertices=20, radius=.0052 if hx > 0 else .0035, depth=.06, location=(hx, hy, 0))
        cut = bpy.context.object; cut.data.materials.append(MATS["wood"])
        m = board.modifiers.new("hole", "BOOLEAN"); m.operation = "DIFFERENCE"; m.object = cut; m.solver = "EXACT"
        bpy.context.view_layer.objects.active = board; bpy.ops.object.modifier_apply(modifier=m.name); bpy.data.objects.remove(cut)
    b = board.modifiers.new("edge", "BEVEL"); b.width = .0009; b.segments = 2; b.limit_method = "ANGLE"; b.angle_limit = .7
    bpy.context.view_layer.objects.active = board; bpy.ops.object.modifier_apply(modifier=b.name)
    parts.append(board)
    wrap(-.085, .045, .0148, .0021, "leather", .004)
    for y in (.0135, -.0135):
        nail((-.092, y * .1, .0128 if y > 0 else -.0128), (0, 0, 1 if y > 0 else -1))
        nail((.056, y * .1, .0126 if y > 0 else -.0126), (0, 0, 1 if y > 0 else -1))
    hang = [Vector((-.128 - .055 * math.sin(a), .004 * math.sin(a * 2), .014 * math.cos(a))) for a in (math.pi * i / 16 for i in range(17))]
    tube(hang, [.0017] * 17, 6, "leather", 20.0)

w = bpy.data.worlds.new("w"); w.use_nodes = True; scene.world = w
next(n for n in w.node_tree.nodes if n.type == "BACKGROUND").inputs[0].default_value = (.75, .78, .8, 1)
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN")); sun.data.energy = 3; sun.rotation_euler = (.7, .3, .5); scene.collection.objects.link(sun)
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); scene.collection.objects.link(cam); scene.camera = cam
scene.render.engine = "CYCLES"; scene.cycles.samples = 24; scene.cycles.use_denoising = True; scene.render.resolution_x, scene.render.resolution_y = 1100, 620
for name, make, middle in (("Tool_Whip", whip, .33), ("Tool_Cane", cane, .3), ("Tool_Paddle", paddle, .12)):
    parts.clear(); make()
    bpy.ops.object.select_all(action="DESELECT")
    for o in parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    tool = bpy.context.view_layer.objects.active; tool.name = tool.data.name = name
    print("TOOLSIZE", name, [round(v, 3) for v in tool.dimensions], len(tool.data.polygons), "faces")
    bpy.ops.export_scene.gltf(filepath=f"{out}/{name}/{name}.glb", export_format="GLB", use_selection=True)
    size = tool.dimensions.x
    for tag, at, look, lens in (("", (middle + .25 * size, -1.35 * size, .75 * size), (middle, 0, -.03 * size), 42), ("_near", (.02, -.3, .2), (.03, 0, 0), 42)):
        cam.location = at; cam.data.lens = lens; cam.rotation_euler = (Vector(look) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = f"{out}/{name}/preview_34{tag}.png"; bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(tool)
'''


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    folder = Path(sys.argv[1])
    if all((folder / name / f"{name}.glb").exists() for name in NAMES):
        print("skip the overseer's tools")
        return
    src = folder / NAMES[0] / "src"
    src.mkdir(parents=True, exist_ok=True)
    for name in NAMES:
        (folder / name).mkdir(exist_ok=True)
    textures(src)
    script = src / "model.py"
    script.write_text(MODEL)
    from polyhaven_models import blender_exe
    subprocess.run([blender_exe(), "-b", "--factory-startup", "-P", str(script), "--", str(src), str(folder)], check=True)


if __name__ == "__main__":
    main()
